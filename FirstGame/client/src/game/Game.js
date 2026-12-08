// Client-side match: prediction + reconciliation for the local player, interpolation for
// everyone else, viewmodel, effects, positional audio, HUD and per-mode presentation.
import * as GL from '../gl/index.js';
import { TICK_RATE, DT, INTERP_DELAY, BTN, TEAM, TEAM_COLORS, TEAM_NAMES, GRAVITY } from '../../../shared/constants.js';
import { PF } from '../../../shared/protocol.js';
import { loadMap, freshWorld, MAP_INFO } from '../../../shared/maps/index.js';
import { stepPlayer, activeWeapon } from '../../../shared/sim/player.js';
import { pelletDirs, recoilFor, currentSpread } from '../../../shared/sim/weapons.js';
import { hitboxes, rayHitboxes } from '../../../shared/sim/hitbox.js';
import { eyeHeight } from '../../../shared/physics/movement.js';
import { viewDir, lerpAngle, clamp } from '../../../shared/math.js';
import { WEAPONS } from '../../../shared/data/weapons.js';
import { SIGHTS, MUZZLES } from '../../../shared/data/attachments.js';
import { CHARACTERS } from '../../../shared/data/characters.js';
import { GADGETS, throwSpeedFor, throwPower } from '../../../shared/data/gadgets.js';
import { MODES } from '../../../shared/data/modes.js';
import { PROPS } from '../../../shared/data/props.js';
import { MapView } from '../engine/MapBuilder.js';
import { Effects } from '../engine/Effects.js';
import { Avatar } from '../engine/CharacterFactory.js';
import { propMesh } from '../engine/PropFactory.js';
import { Viewmodel } from './Viewmodel.js';
import { reloadStyle, RELOAD_CUES, CYCLE_CUES } from './reloadStyles.js';
import { esc, fmtTime } from '../ui/dom.js';
import { icon } from '../ui/icons.js';

const tmpV = new GL.Vector3();
const tmpV2 = new GL.Vector3();
const tmpBoxes = [];
const bulletFilter = (b) => b.mat !== 'invis';
const HIT_RED = 0xff3355;

function hfovToV(h, aspect = 16 / 9) {
  return (2 * Math.atan(Math.tan((h * Math.PI) / 360) / aspect) * 180) / Math.PI;
}

function surfaceOf(mat = '') {
  if (/sand|adobe|dirt|plaster/.test(mat)) return 'sand';
  if (/snow|ice/.test(mat)) return 'snow';
  if (/metal|corrug|container|grate|steel|panel|hazard/.test(mat)) return 'metal';
  if (/wood|plank|crate|roof|books|dark/.test(mat)) return 'wood';
  if (/grass|hedge/.test(mat)) return 'grass';
  if (/tile|concrete|asphalt|cobble|brick|rock|stone|wallpaper|carpet|led/.test(mat)) return 'tile';
  return 'default';
}

function teamColor(team) { return TEAM_COLORS[team] ?? TEAM_COLORS[2]; }

export class Game {
  /**
   * app: { renderer, audio, conn, settings, input, hud, onLeave, openSettings }
   * init: server 'match' message
   */
  constructor(app, init) {
    this.app = app;
    const { renderer, settings } = app;
    this.r = renderer;
    this.audio = app.audio;
    this.conn = app.conn;
    this.settings = settings;
    this.input = app.input;
    this.hud = app.hud;
    this.you = init.you;
    this.modeId = init.mode;
    this.modeDef = MODES[init.mode];
    this.mapId = init.mapId;
    this.modeSettings = init.settings || {};
    this.teamMode = init.teamMode;
    this.info = new Map();
    for (const p of init.players) this.info.set(p.id, { ...p });

    renderer.clearScene();
    const { data } = loadMap(this.mapId);
    this.mapData = data;
    this.world = freshWorld(this.mapId);
    this.mapView = new MapView(renderer, data, settings);
    this.effects = new Effects(renderer.scene, renderer.camera, settings);
    this.effects.myId = this.you;
    const myInfo = this.info.get(this.you);
    this.viewmodel = new Viewmodel(renderer.vmScene, myInfo?.char);
    // reload / pump / bolt sounds follow the animation, so they stop if the reload is cancelled
    this.viewmodel.onCue = (name, vol) => this.audio.play(name, { vol: vol * 0.85, jitter: 0.04 });

    this.remotes = new Map(); // id -> remote state
    this.sim = null;
    this.pending = [];
    this.seq = 0;
    this.yaw = 0;
    this.pitch = 0;
    this.slot = 0;
    this.acc = 0;
    this.clock = init.tick;
    this.hasSnap = false;
    this.gateBits = 15;
    this.me = { hp: 100, max: 100, dead: true, respawn: -1, prot: 0, coins: 0, cloak: 0 };
    this.myNet = null;
    this.hudState = {};
    this.sb = new Map();
    this.prevPos = new GL.Vector3();
    this.curPos = new GL.Vector3();
    this.corr = new GL.Vector3();
    this.eyeH = 1.6;
    // recoil: an aim offset (moves where bullets go, eased in over a few ms and recovered
    // after the spray) + a purely visual camera punch spring
    // recoil "aim punch": angle offset (p, y) driven by per-shot velocity impulses (vp, vy)
    this.rc = { p: 0, y: 0, vp: 0, vy: 0, last: -1, interval: 0.1, rec: 9, rp: 0, rv: 0 };
    this.punch = 0;
    this.shake = 0;
    this.flashT = 0;
    this.damageT = 0;
    this.stepDist = 0;
    this.wasGround = true;
    this.lastVy = 0;
    this.deathAt = 0;
    this.killer = null;
    this.specId = 0;
    this.chatOpen = false;
    this.scoreOpen = false;
    this.paused = false;
    this.time = 0;
    this.fpsAcc = 0; this.fpsN = 0;
    this.barriers = new Set();
    this.xbarrels = new Set();
    this.doorState = [];
    this.gateClosed = null;
    this.lastPhase = null;
    this.mouseD = [0, 0];
    this.lastLeft = false;
    this.screensT = 0;
    this.tgtCount = 0;
    this.myLight = null;
    this.rope = null;

    this.buildMinimap();
    this.applyFov();

    // audio occlusion: walls between listener and sound muffle it
    this.audio.occlusion = (pos) => !this.world.los(this.camPos(), { x: pos.x, y: pos.y + 0.2, z: pos.z }, bulletFilter);

    const c = this.conn;
    this.offs = [
      c.on('s', (m) => this.onSnapshot(m)),
      c.on('roles', (m) => this.onRoles(m)),
      c.on('sb', (m) => { for (const r of m.rows) this.sb.set(r[0], r); }),
      c.on('chat', (m) => this.hud.chatLine(m)),
    ];

    this.hud.show(true);
    this.hud.buildCrosshair();
    this.setupChat();
    this.input.enabled = true;
    this.input.onLockChange = (locked) => this.onLockChange(locked);
    this.hud.showBanner(this.modeDef.name.toUpperCase(), MAP_INFO[this.mapId]?.name || '', '#fff', 3);
    this.conn.send({ t: 'loaded' });
  }

  camPos() { return this.r.camera.position; }

  isProp() { return !!(this.myNet && (this.myNet[6] & PF.PROP)); }

  myRole() { return this.info.get(this.you)?.role || this.hudState.role || null; }

  myTeam() { return this.info.get(this.you)?.team ?? TEAM.NONE; }

  applyFov() {
    const cam = this.r.camera;
    this.baseVFov = hfovToV(this.settings.fov);
    cam.fov = this.baseVFov;
    cam.updateProjectionMatrix();
  }

  // ================================================================== network
  onRoles(m) {
    for (const [id, role, team] of m.roles) {
      const p = this.info.get(id);
      if (!p) continue;
      p.role = role;
      if (p.team !== team) {
        p.team = team;
        const r = this.remotes.get(id);
        if (r) { r.avatar.dispose(); r.avatar = null; }
      }
    }
    const role = this.myRole();
    if (role === 'seeker') this.hud.showBanner('YOU ARE THE SEEKER', 'Wait in the cage… then find them all', '#f43f5e', 4);
    else if (role === 'hider') this.hud.showBanner('HIDE!', 'Find a spot before the seeker is released', '#22d3ee', 4);
    else if (role === 'prop') this.hud.showBanner('YOU ARE A PROP', 'Look at an object and press F to become it', '#a78bfa', 4);
    else if (role === 'hunter') this.hud.showBanner('YOU ARE A HUNTER', 'Wait for the props to hide…', '#fb923c', 4);
  }

  onSnapshot(msg) {
    // --- clock: track the server tick smoothly
    if (!this.hasSnap || Math.abs(this.clock - msg.k) > 20) this.clock = msg.k;
    else this.clock += (msg.k - this.clock) * 0.08;
    this.hasSnap = true;
    this.hudState = msg.m || {};

    // --- players
    const seen = new Set();
    for (const p of msg.p) {
      const id = p[0];
      if (id === this.you) { this.myNet = p; continue; }
      seen.add(id);
      let r = this.remotes.get(id);
      if (!r) {
        r = { id, buf: [], avatar: null, prop: null, propType: null, lastPos: null, stepDist: 0, deadT: 0, fireT: 0, whistleT: 0, light: null, rope: null, cut: 0 };
        this.remotes.set(id, r);
      }
      r.buf.push({ k: msg.k, x: p[1], y: p[2], z: p[3], yaw: p[4], pitch: p[5], f: p[6], hp: p[7], w: p[8], prop: p[9], team: p[10], grap: p[11] });
      if (r.buf.length > 40) r.buf.shift();
    }
    for (const [id, r] of this.remotes) if (!seen.has(id)) this.removeRemote(id, r);

    // --- entities + client-side dynamic colliders (barriers)
    this.effects.syncEntities(msg.e, null, this.myTeam(), this.teamMode);
    const bars = new Set();
    for (const e of msg.e) {
      if (e[1] !== 'barrier') continue;
      bars.add(e[0]);
      if (!this.barriers.has(e[0])) {
        const [, , x, y, z, axis] = e;
        const hw = 1.5, th = 0.15, h = 2.2;
        const box = axis ? { min: [x - th, y, z - hw], max: [x + th, y + h, z + hw] } : { min: [x - hw, y, z - th], max: [x + hw, y + h, z + th] };
        box.mat = 'barrier'; box.solid = true; box.barrier = true; box.team = e[7]; box.owner = e[8];
        this.world.setDynamic('bar' + e[0], box);
      }
    }
    for (const id of this.barriers) if (!bars.has(id)) this.world.setDynamic('bar' + id, null);
    this.barriers = bars;

    // --- interactive map objects: doors (collision + swing) and explosive barrels (collision)
    const xbs = new Set();
    for (const e of msg.e) {
      if (e[1] === 'door') {
        const i = e[5], open = e[6] === 1;
        if (this.doorState[i] !== open) {
          this.doorState[i] = open;
          const d = this.mapData.doors[i];
          this.world.setDynamic('door' + i, open ? null : { min: d.min, max: d.max, mat: d.mat, solid: true });
          this.mapView.setDoor(i, open);
        }
      } else if (e[1] === 'xbarrel') {
        xbs.add(e[0]);
        if (!this.xbarrels.has(e[0])) {
          const [, , x, y, z] = e, r = 0.33;
          this.world.setDynamic('xb' + e[0], { min: [x - r, y, z - r], max: [x + r, y + 0.95, z + r], mat: 'metal', solid: true });
        }
      }
    }
    for (const id of this.xbarrels) if (!xbs.has(id)) this.world.setDynamic('xb' + id, null);
    this.xbarrels = xbs;

    // --- Hide & Seek cage gate
    if (this.modeId === 'hideseek') {
      const closed = this.hudState.gate === 1;
      if (closed !== this.gateClosed) {
        this.gateClosed = closed;
        for (const g of this.mapData.gates) {
          this.world.setDynamic('gate_' + g.id, closed ? { min: g.min, max: g.max, mat: g.mat, solid: true } : null);
          this.mapView.setGate(g.id, closed);
        }
      }
    } else if (this.gateClosed === null) {
      this.gateClosed = false;
      for (const g of this.mapData.gates) this.mapView.setGate(g.id, false);
    }

    // --- events
    for (const ev of msg.ev) this.onEvent(ev, msg.k);

    // --- local player state + reconciliation
    const me = msg.me;
    if (!me) return;
    if (me.dead) {
      if (!this.me.dead) this.onLocalDeath();
      this.me.dead = true;
      this.me.respawn = me.respawn;
      return;
    }
    this.me.hp = me.hp; this.me.max = me.max; this.me.prot = me.prot; this.me.coins = me.coins; this.me.cloak = me.cloak;
    this.gateBits = me.g ?? 15;
    if (this.me.dead || !this.sim) {
      // (re)spawned: adopt the authoritative state
      this.me.dead = false;
      this.sim = me.sim;
      this.pending = this.pending.filter((c) => c.seq > msg.a);
      this.curPos.set(this.sim.m.x, this.sim.m.y, this.sim.m.z);
      this.prevPos.copy(this.curPos);
      this.corr.set(0, 0, 0);
      this.slot = this.sim.slot;
      this.hud.death(null);
      return;
    }
    const ox = this.sim.m.x, oy = this.sim.m.y, oz = this.sim.m.z;
    const keepSlot = this.slot;
    this.sim = me.sim;
    this.pending = this.pending.filter((c) => c.seq > msg.a);
    const opts = this.stepOpts([]);
    for (const c of this.pending) { opts.events = []; stepPlayer(this.sim, c, opts); }
    this.slot = keepSlot;
    const dx = ox - this.sim.m.x, dy = oy - this.sim.m.y, dz = oz - this.sim.m.z;
    if (dx * dx + dy * dy + dz * dz > 9) this.corr.set(0, 0, 0);
    else this.corr.add(tmpV.set(dx, dy, dz));
    this.curPos.set(this.sim.m.x, this.sim.m.y, this.sim.m.z);
  }

  stepOpts(events) {
    const g = this.gateBits;
    return {
      world: this.world, playerId: this.you, events,
      frozen: !!(g & 1), canFire: !!(g & 2), canAbility: !!(g & 4), canGadget: !!(g & 8),
    };
  }

  removeRemote(id, r) {
    r.avatar?.dispose();
    if (r.prop) this.r.scene.remove(r.prop);
    if (r.light) this.r.scene.remove(r.light);
    if (r.rope) { this.r.scene.remove(r.rope); r.rope.geometry.dispose(); }
    this.remotes.delete(id);
  }

  playerName(id) { return this.info.get(id)?.name || '???'; }

  playerTag(id) {
    const p = this.info.get(id);
    if (!p) return null;
    const color = this.teamMode ? teamColor(p.team) : id === this.you ? '#fde047' : '#e5e7eb';
    return { name: p.name, color };
  }

  remotePos(id) {
    const r = this.remotes.get(id);
    if (r?.cur) return r.cur;
    if (id === this.you && this.sim) return this.sim.m;
    return null;
  }

  // ================================================================== events
  onEvent(ev, tick) {
    const a = this.audio;
    const pos = ev.x !== undefined ? { x: ev.x, y: ev.y, z: ev.z } : null;
    switch (ev.k) {
      case 'spawn': {
        if (ev.id === this.you) {
          this.yaw = ev.yaw || 0; this.pitch = 0; this.slot = 0; this.resetRecoil();
          this.killer = null;
        } else {
          const r = this.remotes.get(ev.id);
          if (r) { r.cut = tick; r.deadT = 0; }
        }
        break;
      }
      case 'shot': this.remoteShot(ev); break;
      case 'hit': {
        this.hud.hitmarker(ev.hs, ev.kill);
        a.play(ev.kill ? 'kill' : ev.hs ? 'headshot' : 'hit', { ui: true, vol: 0.7 });
        if (ev.p) a.play('yelp', { ui: true, vol: 0.5 });
        break;
      }
      case 'hurt': {
        this.damageT = Math.min(1, this.damageT + 0.35 + ev.dmg / 60);
        a.play('hurt', { ui: true, vol: 0.6, jitter: 0.1 });
        if (ev.fx !== null && ev.fx !== undefined) {
          const cp = this.camPos();
          const dx = ev.fx - cp.x, dz = ev.fz - cp.z;
          const fx = -Math.sin(this.yaw), fz = -Math.cos(this.yaw);
          const rx = Math.cos(this.yaw), rz = -Math.sin(this.yaw);
          const sx = dx * rx + dz * rz, sy = dx * fx + dz * fz;
          const l = Math.hypot(sx, sy) || 1;
          this.r.post.uniforms.uDamageDir.value.set(sx / l, sy / l);
          this.hud.damageDir(Math.atan2(sx, sy));
        }
        break;
      }
      case 'kill': this.onKill(ev); break;
      case 'reload': this.remoteReload(ev); break;
      case 'shell': a.play('shell', { pos, range: 16 }); break;
      case 'dry': a.play('dry', { pos, range: 10 }); break;
      case 'switch': { const p = this.remotePos(ev.id); if (p) a.play('swap', { pos: p, range: 10, vol: 0.5 }); const r = this.remotes.get(ev.id); if (r) r.lastSwitch = this.time; break; }
      case 'throw': { const p = this.remotePos(ev.id); if (p) a.play('throw', { pos: p, range: 20 }); break; }
      case 'melee': { const p = this.remotePos(ev.id); if (p) a.play('throw', { pos: p, range: 12, rate: 1.4 }); const r = this.remotes.get(ev.id); if (r) r.fireT = 0.25; break; }
      case 'ab': this.onAbility(ev); break;
      case 'uncloak': { const p = this.remotePos(ev.id); if (p) a.play('cloak', { pos: p, rate: 0.7, range: 20 }); break; }
      case 'sfx': this.onSfx(ev, pos); break;
      case 'boom': {
        tmpV.set(ev.x, ev.y, ev.z);
        this.effects.explosion(tmpV, ev.r);
        a.play('explosion', { pos, range: 80 });
        const d = tmpV.distanceTo(this.camPos());
        this.shake = Math.max(this.shake, clamp(1.2 - d / (ev.r * 4), 0, 1));
        break;
      }
      case 'flash': tmpV.set(ev.x, ev.y, ev.z); this.effects.flashBang(tmpV); a.play('flashbang', { pos, range: 70 }); break;
      case 'stun': this.flashT = Math.max(this.flashT, ev.amt); a.earRing(ev.amt); break;
      case 'phase': this.onPhase(ev); break;
      case 'roundstart': break;
      case 'round': {
        const mine = this.teamMode && ev.w === this.myTeam();
        const title = ev.w === -1 ? 'ROUND DRAW' : `${TEAM_NAMES[ev.w]} WINS THE ROUND`;
        this.hud.showBanner(title, `${ev.msg || ''}  ·  ${ev.sc[0]} – ${ev.sc[1]}${ev.target && ev.target > 4 ? '  ·  OVERTIME: first to ' + ev.target : ''}`, ev.w >= 0 ? teamColor(ev.w) : '#fff', 3.5);
        a.ui(mine ? 'win' : ev.w === -1 ? 'tick' : 'lose');
        break;
      }
      case 'end': {
        let title = 'MATCH OVER', win = false;
        if (this.modeId === 'hideseek') { title = ev.w === TEAM.A ? 'SEEKER WINS' : 'HIDERS WIN'; win = (this.myRole() === 'seeker') === (ev.w === TEAM.A); }
        else if (this.teamMode) { title = ev.w === -1 ? 'DRAW' : `${TEAM_NAMES[ev.w]} WINS`; win = ev.w === this.myTeam(); }
        else if (ev.w) { title = ev.w === this.you ? 'VICTORY' : `${this.playerName(ev.w)} WINS`; win = ev.w === this.you; }
        this.hud.showBanner(title, ev.msg || '', win ? '#4ade80' : '#f87171', 4);
        a.ui(win ? 'win' : 'lose');
        break;
      }
      case 'vault':
        a.play('beep', { pos, range: 60, rate: 0.6 });
        if (ev.first) this.hud.showBanner('RELIC VAULTS', 'Vaults keep appearing — hold E to extract. Untouched coins vanish after 30s', '#fbbf24', 3);
        break;
      case 'coinGone': tmpV.set(ev.x, ev.y + 0.5, ev.z); this.effects.coinBurst(tmpV); a.play('beep', { pos, range: 25, rate: 0.4 }); break;
      case 'sudden': a.ui('lose'); this.hud.showBanner('SUDDEN DEATH', 'Scores are tied — the next relic extracted wins!', '#fbbf24', 3.5); break;
      case 'drop': a.play('coin', { pos, range: 30, rate: 0.7 }); break;
      case 'extract': { const p = this.remotePos(ev.id); if (p) a.play('extract', { pos: p, range: 25 }); break; }
      case 'coin': {
        tmpV.set(ev.x, ev.y + 0.5, ev.z);
        this.effects.coinBurst(tmpV);
        a.play('coin', { pos, range: 30 });
        if (ev.id === this.you) this.hud.pop(`+1 RELIC (${ev.n})`, '#fbbf24');
        break;
      }
      case 'hold': {
        if (ev.team >= 0) this.hud.showBanner(`${TEAM_NAMES[ev.team]} HOLDS THE RELICS`, '10 second countdown!', teamColor(ev.team), 2.5);
        else this.hud.showBanner('COUNTDOWN STOPPED', '', '#fff', 1.5);
        a.ui(ev.team === this.myTeam() ? 'go' : 'count');
        break;
      }
      case 'tgt': {
        tmpV.set(ev.x, ev.y, ev.z);
        const mine = ev.by === this.you;
        this.effects.ring(tmpV, ev.pts < 0 ? 0xff3355 : ev.pts > 1 ? 0xfde047 : 0x22d3ee, 2.5, 0.4);
        this.effects.spark(tmpV, null, ev.pts < 0 ? 0xff3355 : 0x67e8f9, 14, 4);
        if (mine) { this.hud.pop(`${ev.pts > 0 ? '+' : ''}${ev.pts}`, ev.pts < 0 ? '#f87171' : ev.pts > 1 ? '#fde047' : '#67e8f9'); a.play(ev.pts < 0 ? 'tgtBad' : 'tgt', { ui: true, vol: 0.6 }); }
        break;
      }
      case 'found': this.hud.chatLine({ s: 1, text: `${this.playerName(ev.id)} was found${ev.by ? ' by ' + this.playerName(ev.by) : ''}!` }); break;
      case 'morph': tmpV.set(ev.x, ev.y + 0.5, ev.z); this.effects.spark(tmpV, null, 0xa78bfa, 18, 3); a.play('cloak', { pos, range: 15, rate: 1.4 }); break;
      case 'whistle': {
        a.play('whistle' + (ev.n || 0), { pos, range: 55 });
        const r = this.remotes.get(ev.id); if (r) r.whistleT = 0.8;
        if (ev.id === this.you) this.hud.pop('♪', '#a78bfa');
        break;
      }
      case 'yelp': a.play('yelp', { pos, range: 40 }); break;
    }
  }

  onSfx(ev, pos) {
    const a = this.audio;
    switch (ev.s) {
      case 'clayplace': a.play('thunk', { pos, range: 12, vol: 0.5, rate: 1.6 }); break;
      case 'clayarm': a.play('beep', { pos, range: 14 }); break;
      case 'smoke': a.play('smoke', { pos, range: 35 }); break;
      case 'pulse': a.play('pulse', { pos, range: 40 }); tmpV.set(ev.x, ev.y, ev.z); this.effects.ring(tmpV, 0x5eead4, 15, 1.2); break;
      case 'bounce': a.play('bounce', { pos, range: 14 }); break;
      case 'barrierhit': a.play('barrierHit', { pos, range: 25, jitter: 0.2 }); tmpV.set(ev.x, ev.y, ev.z); this.effects.barrierHit(tmpV); break;
      case 'barrierbreak': a.play('shatter', { pos, range: 40 }); break;
      case 'tgthit': a.play('tgt', { pos, range: 40, vol: 0.4 }); break;
      case 'gate': a.play('gate', { pos, range: 80 }); break;
      case 'pad': a.play('pad', { pos, range: 35 }); break;
      case 'dooropen': a.play('door', { pos, range: 22, rate: 1.05 }); break;
      case 'doorclose': a.play('door', { pos, range: 22, rate: 0.85 }); break;
      case 'barrelhit': a.play('clang', { pos, range: 30, jitter: 0.15 }); break;
      case 'deny': a.ui('deny'); break;
    }
  }

  onAbility(ev) {
    const a = this.audio;
    const mine = ev.id === this.you;
    const p = ev.x !== undefined ? { x: ev.x, y: ev.y, z: ev.z } : this.remotePos(ev.id);
    switch (ev.a) {
      case 'dash': if (!mine) a.play('dash', { pos: p, range: 25 }); break;
      case 'grapple': if (!mine) a.play('grapple', { pos: this.remotePos(ev.id), range: 30 }); break;
      case 'cloak': if (mine) a.ui('cloak'); else a.play('cloak', { pos: p, range: 12 }); break;
      case 'barrier': a.play('barrier', { pos: p, range: 30 }); break;
      case 'pulse': a.play('slug', { pos: this.remotePos(ev.id) || p, range: 25, rate: 1.6, vol: 0.5 }); break;
      case 'mend': a.play('heal', { pos: p, range: 25 }); break;
      case 'slug': a.play('slug', { pos: this.remotePos(ev.id) || p, range: 40 }); break;
    }
  }

  onPhase(ev) {
    const ph = ev.ph;
    const a = this.audio;
    const hs = this.hudState;
    this.lastPhase = ph;
    if (this.modeId === 'showdown') {
      if (ph === 'freeze') { this.hud.showBanner(`ROUND ${(hs.r || 0) + 1}`, 'Get ready — loadout swaps allowed', '#fff', 2.5); a.ui('count'); }
      if (ph === 'live') { this.hud.showBanner('FIGHT!', '', '#22d3ee', 1.2); a.ui('go'); }
    } else if (this.modeId === 'range') {
      if (ph === 'count') a.ui('count');
      if (ph === 'live') { this.hud.showBanner('SHOOT!', 'First hit takes the target', '#ec4899', 1.4); a.ui('go'); }
    } else if (this.modeId === 'hideseek' || this.modeId === 'prophunt') {
      if (ph === 'seek') {
        const role = this.myRole();
        const seeker = role === 'seeker' || role === 'hunter';
        this.hud.showBanner(seeker ? 'GO FIND THEM' : 'THEY ARE COMING', seeker ? 'Hunt them all down' : 'Stay hidden', seeker ? '#f43f5e' : '#22d3ee', 2.5);
        a.ui('go');
      }
      if (ph === 'hide' && this.modeId === 'prophunt') this.onRoles({ roles: [] });
    }
  }

  onKill(ev) {
    const A = ev.a ? this.playerTag(ev.a) : null;
    const V = this.playerTag(ev.v);
    this.hud.killfeed(A, V, ev.w, ev.hs, ev.bs, ev.a === this.you || ev.v === this.you);
    if (ev.a === this.you && ev.v !== this.you) {
      this.hud.pop(ev.hs ? 'HEADSHOT' : 'ELIMINATED', ev.hs ? '#fde047' : '#f87171');
    }
    if (ev.v === this.you) {
      this.killer = ev.a && ev.a !== this.you ? ev.a : null;
      this.killWeapon = ev.w;
    }
    const r = this.remotes.get(ev.v);
    if (r) r.deadT = 0.001;
  }

  onLocalDeath() {
    this.deathAt = this.time;
    this.deathPos = this.camPos().clone();
    this.specId = 0;
    this.pending = [];
    this.audio.ui('lose');
  }

  // ================================================================== local sim events
  onLocalEvent(ev) {
    const a = this.audio;
    const ws = this.sim ? activeWeapon(this.sim) : null;
    switch (ev.type) {
      case 'shot': {
        const w = WEAPONS[ev.w];
        const muz = MUZZLES[ws?.muzzle || 'none'];
        a.play((muz.flash ? 'gun_' : 'gunS_') + ev.w, { vol: 0.75, jitter: 0.04 });
        const strength = w.pellets > 1 ? 1.6 : w.fire === 'bolt' ? 2 : 0.6 + w.damage / 80;
        this.viewmodel.fire(strength);
        // spent brass bouncing on the floor now and then
        if (w.id !== 'laser' && Math.random() < 0.3) setTimeout(() => a.play('brass', { vol: 0.18, jitter: 0.2 }), 380 + Math.random() * 120);
        if (ws) this.addRecoil(ws, w, ev.heat || 0);
        // tracers + impacts (visual only; the server decides damage)
        const from = this.viewmodel.muzzleWorld(this.r.camera, new GL.Vector3());
        if (muz.flash && w.id !== 'laser') this.effects.muzzleFlash(from, w.pellets > 1 ? 1.3 : 1);
        for (const d of pelletDirs(ev)) {
          const end = this.traceVisual({ x: ev.ox, y: ev.oy, z: ev.oz }, d);
          if (w.id === 'laser') this.effects.laser(from, end.p);
          else if (Math.random() < (w.pellets > 1 ? 0.35 : 0.8)) this.effects.tracer(from, end.p);
          if (end.hit === 'world') this.effects.impact(end.p, end.n, end.surface);
          else if (end.hit === 'player') this.effects.impact(end.p, null, 'blood');
        }
        break;
      }
      case 'melee': this.viewmodel.melee(); a.play('throw', { rate: 1.5, vol: 0.6 }); break;
      case 'reload': break; // the viewmodel plays each step's sound as the animation reaches it
      case 'shell': a.play('shell', { vol: 0.7 }); break;
      case 'dry': a.play('dry'); break;
      case 'switch': a.play('swap', { vol: 0.6 }); break;
      case 'gadget': a.play('throw', { vol: 0.8 }); break;
      case 'ability':
        if (ev.id === 'dash') { a.play('dash'); this.punch -= 0.02; }
        else if (ev.id === 'grapple') a.play('grapple');
        break;
      case 'abilityFail': a.ui('deny'); break;
    }
  }

  /** Client-side visual trace: world + interpolated remote hitboxes. */
  traceVisual(o, d) {
    const wh = this.world.raycast(o.x, o.y, o.z, d.x, d.y, d.z, 200, bulletFilter);
    let t = wh ? wh.t : 200;
    let hit = wh ? 'world' : 'none';
    for (const r of this.remotes.values()) {
      if (!r.cur || !(r.cur.f & PF.ALIVE)) continue;
      const c = r.cur;
      hitboxes({ x: c.x, y: c.y, z: c.z, crouch: !!(c.f & PF.CROUCH), sh: c.prop ? (PROPS[c.prop[0]]?.size[1] || 1) : 1.8, hw: c.prop ? 0.4 : 0.3, prop: !!c.prop }, tmpBoxes);
      const h = rayHitboxes(o, d, tmpBoxes, t);
      if (h) { t = h.t; hit = 'player'; }
    }
    const p = new GL.Vector3(o.x + d.x * t, o.y + d.y * t, o.z + d.z * t);
    const n = wh && hit === 'world' ? new GL.Vector3(wh.nx, wh.ny, wh.nz) : null;
    return { p, n, hit, surface: wh ? surfaceOf(wh.box?.mat) : 'default' };
  }

  remoteShot(ev) {
    const w = WEAPONS[ev.w];
    if (!w) return;
    const r = this.remotes.get(ev.id);
    const o = tmpV2.set(ev.o[0], ev.o[1], ev.o[2]);
    let from = o.clone();
    if (r?.avatar?.gunMount?.children[0]) {
      const g = r.avatar.gunMount.children[0];
      g.updateMatrixWorld(true);
      if (g.userData.muzzle) g.userData.muzzle.getWorldPosition(from);
    }
    if (r) r.fireT = 0.12;
    this.audio.play((ev.sup ? 'gunS_' : 'gun_') + ev.w, { pos: o, range: ev.sup ? 22 : 70, jitter: 0.05 });
    if (!ev.sup && w.id !== 'laser') this.effects.muzzleFlash(from, 0.9, true);
    for (const e of ev.e) {
      tmpV.set(e[0], e[1], e[2]);
      if (w.id === 'laser') this.effects.laser(from, tmpV);
      else this.effects.tracer(from, tmpV, 0xffe7a0, 0.03, 0.08);
      this.effects.spark(tmpV, null, 0xffd27a, 3, 2.5);
    }
    if (r) r.lastShot = this.time;
    // pump / bolt guns: rack sounds after the shot
    const cyc = CYCLE_CUES[w.fire];
    if (cyc) {
      const total = (60 / w.rpm) * 0.9;
      for (const [q, name] of cyc) setTimeout(() => { const p = this.remotePos(ev.id); if (p) this.audio.play(name, { pos: p, range: 16, vol: 0.8 }); }, q * total * 1000);
    }
  }

  /** Another player's reload: the same step-by-step sounds as yours, from where they stand. */
  remoteReload(ev) {
    const w = WEAPONS[ev.w];
    if (!w) return;
    const cues = RELOAD_CUES[reloadStyle(w)] || [];
    const started = this.time;
    for (const [p, name, vol, emptyOnly] of cues) {
      if (emptyOnly && !ev.e) continue;
      setTimeout(() => {
        const r = this.remotes.get(ev.id);
        // they switched weapons, died or left: the reload was cancelled
        if (!r || r.lastSwitch > started || r.deadT > 0) return;
        const pos = this.remotePos(ev.id);
        if (pos) this.audio.play(name, { pos, range: 18, vol: vol * 0.9 });
      }, p * w.reload * 1000);
    }
  }

  // ================================================================== input / commands
  onLockChange(locked) {
    if (locked) { this.paused = false; this.hud.pause(false); return; }
    if (this.chatOpen || this.leaving) return;
    this.paused = true;
    this.hud.pause(true, `
      <div class="pz-card">
        <div class="pz-title">PAUSED</div>
        <div class="pz-sub">${esc(this.modeDef.name)} · ${esc(MAP_INFO[this.mapId]?.name || '')}</div>
        <button class="btn primary" data-act="resume">Resume</button>
        <button class="btn" data-act="settings">${icon('gear')} Settings</button>
        <button class="btn danger" data-act="leave">${icon('leave')} Leave match</button>
        <div class="pz-hint">The match keeps running while paused.</div>
      </div>`);
    this.hud.root.querySelector('#h-pause').onclick = (e) => {
      const act = e.target.closest('[data-act]')?.dataset.act;
      if (act === 'resume') this.input.lock();
      if (act === 'settings') this.app.openSettings?.(() => { this.hud.buildCrosshair(); this.applyFov(); this.r.applyQuality(); });
      if (act === 'leave') { this.leaving = true; this.app.onLeave?.(); }
    };
  }

  setupChat() {
    const inp = this.hud.chatInput;
    inp.onkeydown = (e) => {
      e.stopPropagation();
      if (e.key === 'Enter') {
        const text = inp.value.trim();
        if (text) this.conn.send({ t: 'chat', text });
        inp.value = '';
        this.closeChat();
      } else if (e.key === 'Escape') this.closeChat();
    };
  }

  openChat() {
    this.chatOpen = true;
    this.input.keys.clear();
    this.hud.root.querySelector('#h-chat').classList.add('open');
    setTimeout(() => this.hud.chatInput.focus(), 0);
  }

  closeChat() {
    this.chatOpen = false;
    this.hud.root.querySelector('#h-chat').classList.remove('open');
    this.hud.chatInput.blur();
    this.input.lock();
  }

  handleInputFrame(dt) {
    const inp = this.input;
    const [mdx, mdy] = inp.consumeMouse();
    this.mouseD = [mdx, mdy];
    if (this.chatOpen) return;
    if (inp.pressed('chat')) { this.openChat(); return; }
    this.scoreOpen = inp.down('scoreboard');

    // look
    const ws = this.sim ? activeWeapon(this.sim) : null;
    const adsT = this.sim?.adsT || 0;
    const zoom = this.currentZoom(ws, adsT);
    const sens = 0.0022 * this.settings.sens * (adsT > 0.5 ? this.settings.adsSens / Math.max(1, zoom * 0.75) : 1);
    if (inp.locked && !this.me.dead) {
      const dYaw = -mdx * sens, dPitch = -mdy * sens;
      this.yaw += dYaw;
      this.pitch = clamp(this.pitch + dPitch, -1.55, 1.55);
      this.compensateRecoil(dYaw, dPitch);
    }
    this.updateRecoil(dt, ws);

    // weapon slots
    if (this.sim && !this.me.dead) {
      const n = this.sim.weapons.length;
      if (inp.pressed('primary') && n > 0) this.slot = 0;
      if (inp.pressed('secondary') && n > 1) this.slot = 1;
      if (inp.pressed('melee') && n > 2) this.slot = 2;
      const wh = inp.consumeWheel();
      if (wh && n > 1) this.slot = (this.slot + (wh > 0 ? 1 : -1) + n) % n;
    }

    // spectator cycling
    if (this.me.dead && inp.mouse.left && !this.lastLeft) this.cycleSpectate(1);
    this.lastLeft = inp.mouse.left;
  }

  // ------------------------------------------------------------------ recoil
  aimYaw() { return this.yaw + this.rc.y; }
  aimPitch() { return clamp(this.pitch + this.rc.p, -1.55, 1.55); }

  resetRecoil() {
    Object.assign(this.rc, { p: 0, y: 0, vp: 0, vy: 0, last: -1, rp: 0, rv: 0 });
  }

  /**
   * Recoil model (after Source/CS "aim punch"): every shot adds an angular *velocity* impulse, so the
   * kick glides up over ~50 ms instead of teleporting. While firing the punch barely decays (the
   * spray climbs along the gun's fixed pattern); once you stop, it eases home with an exponential
   * term plus a linear tail, so it comes back quickly and smoothly without overshooting.
   * The camera shows exactly the aim, so bullets always go where the crosshair is.
   */
  addRecoil(ws, w, heat) {
    const rc = this.rc;
    const base = recoilFor(ws);
    if (!base.v && !base.h) return;
    const adsK = 1 - (this.sim.adsT || 0) * 0.2;
    const n = Math.round(heat);
    // fixed per-gun pattern: straight up for the first shots, then a slow left/right sway
    const dir = (w.id.charCodeAt(0) + w.id.charCodeAt(1) * 3) % 2 ? 1 : -1;
    const sway = n < 3 ? 0 : dir * Math.sin((n - 3) * 0.42) * Math.min(1, (n - 2) / 3);
    const cap = w.kickMax * 7; // past this the spray stops climbing and only sways
    const up = base.v * adsK * (rc.p >= cap ? 0.12 : 1);
    rc.vp += up * KICK_VEL;
    rc.vy += sway * base.h * adsK * KICK_VEL;
    rc.last = performance.now() / 1000;
    rc.interval = 60 / (w.rpm || 600);
    rc.rec = w.recover || 0.15;
    // tiny roll for punch: it never moves the crosshair
    const big = w.pellets > 1 || w.fire === 'bolt';
    rc.rv += (n % 2 ? -1 : 1) * base.v * (big ? 5 : 2);
  }

  /** Pulling the mouse against the recoil "spends" it, so recovery never drags past the target. */
  compensateRecoil(dYaw, dPitch) {
    const rc = this.rc;
    if (dPitch < 0 && rc.p > 0) {
      const a = Math.min(rc.p, -dPitch);
      rc.p -= a;
      if (rc.vp > 0) rc.vp *= 1 - a / (a + rc.p + 1e-4) * 0.5;
      this.pitch += a;
    }
    if (rc.y !== 0 && Math.sign(dYaw) === -Math.sign(rc.y)) {
      const a = Math.min(Math.abs(rc.y), Math.abs(dYaw)) * Math.sign(rc.y);
      rc.y -= a;
      this.yaw += a;
    }
  }

  updateRecoil(dt, ws) {
    const rc = this.rc;
    if (!ws) { rc.p = rc.y = rc.vp = rc.vy = 0; }
    const now = performance.now() / 1000;
    // 0 while the trigger is down, ramping smoothly to 1 within ~0.1 s after the last shot
    const since = now - rc.last - rc.interval;
    const x = Math.max(0, Math.min(1, since / 0.1));
    const rec = x * x * (3 - 2 * x);
    const expK = 0.6 + rec * 8.5; // 1/s
    const linK = rec * rc.rec; // rad/s
    let t = Math.min(dt, 0.1);
    while (t > 0) {
      const h = Math.min(t, 1 / 240);
      // integrate kick velocity (frame-rate independent)
      rc.p += rc.vp * h; rc.y += rc.vy * h;
      const vd = Math.exp(-KICK_VEL * h);
      rc.vp *= vd; rc.vy *= vd;
      // decay toward zero: exponential + linear tail
      const e = Math.exp(-expK * h);
      rc.p *= e; rc.y *= e;
      rc.p = Math.sign(rc.p) * Math.max(0, Math.abs(rc.p) - linK * h);
      rc.y = Math.sign(rc.y) * Math.max(0, Math.abs(rc.y) - linK * 0.7 * h);
      // camera roll spring
      rc.rv += (-260 * rc.rp - 22 * rc.rv) * h; rc.rp += rc.rv * h;
      t -= h;
    }
  }

  currentZoom(ws, adsT) {
    if (!ws) return 1;
    const w = WEAPONS[ws.id];
    const s = SIGHTS[ws.sight] || SIGHTS.iron;
    const z = s.id === 'iron' ? (w.adsZoom || 1.1) : s.zoom;
    return 1 + (z - 1) * adsT;
  }

  tickLocal() {
    const inp = this.input;
    const buttons = this.chatOpen || this.paused ? 0 : inp.buttons(this.isProp());
    inp.consumeLatch(); // a quick click fires for exactly one tick
    const aimYaw = this.aimYaw(), aimPitch = this.aimPitch();
    const cmd = { seq: ++this.seq, buttons, yaw: aimYaw, pitch: aimPitch, slot: this.slot };
    const rt = Math.round(this.clock - INTERP_DELAY * TICK_RATE);
    this.conn.send({ t: 'in', c: [[cmd.seq, buttons, +aimYaw.toFixed(4), +aimPitch.toFixed(4), this.slot, rt]] });
    if (!this.sim || this.me.dead) return;

    const m = this.sim.m;
    this.prevPos.set(m.x, m.y, m.z);
    const wasCooking = this.sim.gadget?.cooking;
    const vyBefore = m.vy, padBefore = m.padN, zipBefore = m.zip;
    const events = [];
    stepPlayer(this.sim, cmd, this.stepOpts(events));
    this.pending.push(cmd);
    if (this.pending.length > 120) this.pending.shift();
    this.curPos.set(m.x, m.y, m.z);
    for (const ev of events) this.onLocalEvent(ev);
    if (!wasCooking && this.sim.gadget?.cooking) this.audio.play('pin', { vol: 0.6 });

    // movement audio
    const hs = Math.hypot(m.vx, m.vz);
    if (m.ground && !this.wasGround && vyBefore < -5) {
      this.audio.play('land', { vol: Math.min(1, -vyBefore / 12) });
      this.viewmodel.onLand(Math.min(1, -vyBefore / 14));
    }
    if (m.padN !== padBefore) { this.audio.play('pad', { vol: 0.8 }); this.shake = Math.max(this.shake, 0.25); }
    else if (!m.ground && this.wasGround && m.vy > 3) this.audio.play('jump', { vol: 0.4 });
    if (m.zip && !zipBefore) this.zipSound = this.audio.play('zip', { vol: 0.5 });
    this.wasGround = m.ground;
    if (m.ground && hs > 2.5 && !m.crouch && !this.isProp()) {
      this.stepDist += hs * DT;
      if (this.stepDist > 2.3) {
        this.stepDist = 0;
        this.audio.play(`step_${surfaceOf(m.gmat)}_${(Math.random() * 3) | 0}`, { vol: 0.35, jitter: 0.1 });
      }
    }
  }

  cycleSpectate(dir) {
    const list = [...this.remotes.values()].filter((r) => r.cur && (r.cur.f & PF.ALIVE) && (!this.teamMode || this.modeId === 'hideseek' || r.cur.team === this.myTeam() || this.myRole() === 'prop'));
    if (!list.length) { this.specId = 0; return; }
    const i = list.findIndex((r) => r.id === this.specId);
    this.specId = list[(i + dir + list.length) % list.length].id;
  }

  // ================================================================== per-frame
  frame(dt) {
    dt = Math.min(dt, 0.1);
    this.time += dt;
    this.handleInputFrame(dt);

    this.acc += dt;
    let n = 0;
    while (this.acc >= DT && n < 6) { this.tickLocal(); this.acc -= DT; n++; }
    if (n === 6) this.acc = 0;
    this.clock += dt * TICK_RATE;

    const renderTick = this.clock - INTERP_DELAY * TICK_RATE;
    this.updateRemotes(renderTick, dt);
    this.updateCamera(dt);
    this.updateViewmodel(dt);
    this.updateThrowArc();
    this.effects.update(dt);
    this.mapView.update(this.time, dt);
    this.updateHud(dt);
    this.updateScreens(dt);

    const cam = this.r.camera;
    this.audio.setListener(cam.position, this.yaw);
    const post = this.r.post.uniforms;
    this.flashT = Math.max(0, this.flashT - dt);
    this.damageT = Math.max(0, this.damageT - dt * 1.6);
    post.uFlash.value = Math.min(1, this.flashT * 1.1);
    post.uDamage.value = this.damageT;
    const hpf = this.me.dead ? 0 : this.me.hp / (this.me.max || 100);
    post.uLowHp.value = !this.me.dead && hpf < 0.35 ? (1 - hpf / 0.35) : 0;
    post.uAberration.value = Math.min(1, this.damageT * 0.8 + this.flashT * 0.4);
    const black = this.blackScreen();
    post.uBlack.value += ((black ? 1 : 0) - post.uBlack.value) * Math.min(1, dt * 4);

    const drawVM = this.viewmodel.root.visible;
    this.r.render(this.time, drawVM);
    this.input.endFrame();

    this.fpsAcc += dt; this.fpsN++;
    if (this.fpsAcc > 0.5) {
      if (this.settings.showFps) {
        const info = this.r.info();
        this.hud.fps(`${Math.round(this.fpsN / this.fpsAcc)} FPS · ${Math.round(this.conn.rtt * 1000)} ms · ${info.render.calls} draws`);
      } else this.hud.fps('');
      this.fpsAcc = 0; this.fpsN = 0;
    }
  }

  blackScreen() {
    const hs = this.hudState;
    const role = this.myRole();
    if (hs.ph === 'hide' && (role === 'seeker' || role === 'hunter') && !this.me.dead) return true;
    return false;
  }

  sample(r, tick) {
    let buf = r.buf;
    if (r.cut) {
      const i = buf.findIndex((s) => s.k >= r.cut);
      if (i > 0) buf.splice(0, i);
      r.cut = 0;
    }
    if (!buf.length) return null;
    if (tick <= buf[0].k) return { ...buf[0] };
    const last = buf[buf.length - 1];
    if (tick >= last.k) return { ...last };
    for (let i = buf.length - 2; i >= 0; i--) {
      const a = buf[i], b = buf[i + 1];
      if (a.k <= tick) {
        const f = (tick - a.k) / Math.max(1, b.k - a.k);
        const teleport = Math.abs(b.x - a.x) + Math.abs(b.z - a.z) > 6;
        const s = { ...(f < 0.5 ? a : b) };
        if (!teleport) {
          s.x = a.x + (b.x - a.x) * f; s.y = a.y + (b.y - a.y) * f; s.z = a.z + (b.z - a.z) * f;
          s.yaw = lerpAngle(a.yaw, b.yaw, f);
          s.pitch = a.pitch + (b.pitch - a.pitch) * f;
        }
        return s;
      }
    }
    return { ...buf[0] };
  }

  updateRemotes(tick, dt) {
    const myTeam = this.myTeam();
    const scene = this.r.scene;
    for (const r of this.remotes.values()) {
      const s = this.sample(r, tick);
      if (!s) continue;
      const info = this.info.get(r.id);
      const prev = r.cur;
      r.cur = s;
      const alive = !!(s.f & PF.ALIVE);
      if (!r.avatar) {
        r.avatar = new Avatar(info?.char || 'blitz', this.teamMode ? s.team : (this.modeId === 'hideseek' ? (info?.role === 'seeker' ? TEAM.B : TEAM.A) : TEAM.NONE));
        scene.add(r.avatar.root);
      }
      const av = r.avatar;
      av.root.position.set(s.x, s.y, s.z);
      av.root.rotation.y = s.yaw;
      const speed = prev && dt > 0 ? Math.hypot(s.x - prev.x, s.z - prev.z) / dt : 0;
      r.speed = (r.speed || 0) * 0.7 + Math.min(12, speed) * 0.3;
      if (r.fireT > 0) r.fireT -= dt;
      if (r.whistleT > 0) r.whistleT -= dt;
      const enemy = this.teamMode ? s.team !== myTeam : true;

      // death: fall over, then disappear
      if (!alive) r.deadT = (r.deadT || 0) + dt; else r.deadT = 0;
      const isProp = !!(s.f & PF.PROP) && s.prop;
      av.root.visible = !isProp && (alive || r.deadT < 3);

      // props
      if (isProp) {
        if (r.propType !== s.prop[0]) {
          if (r.prop) scene.remove(r.prop);
          r.prop = propMesh(s.prop[0]);
          r.propType = s.prop[0];
          scene.add(r.prop);
        }
        r.prop.visible = alive;
        r.prop.position.set(s.x, s.y, s.z);
        r.prop.rotation.y = s.prop[1];
        r.prop.scale.setScalar(s.prop[2] || 1);
      } else if (r.prop) { scene.remove(r.prop); r.prop = null; r.propType = null; }

      if (av.root.visible) {
        av.setWeapon(alive ? (s.w || null) : null);
        const cloak = !!(s.f & PF.CLOAK);
        if (cloak !== !!av.cloaked) av.setCloak(cloak, enemy ? 0.08 : 0.45);
        av.setXray(alive && !!(s.f & PF.REVEALED), HIT_RED);
        av.setShield(alive && !!(s.f & PF.PROTECT), teamColor(this.teamMode ? s.team : 2));
        av.update({
          speed: r.speed, crouch: !!(s.f & PF.CROUCH), ground: !!(s.f & PF.GROUND), slide: !!(s.f & PF.SLIDE), pitch: s.pitch,
          reload: !!(s.f & PF.RELOAD), extract: !!(s.f & PF.EXTRACT), cook: !!(s.f & PF.COOK), dead: !alive, grapple: !!s.grap,
          firing: r.fireT > 0, whistle: r.whistleT > 0,
        }, dt);
      }

      // remote footsteps
      if (alive && (s.f & PF.GROUND) && !(s.f & PF.CROUCH) && !(s.f & PF.CLOAK) && !isProp && r.speed > 2.5) {
        r.stepDist += r.speed * dt;
        if (r.stepDist > 2.4) {
          r.stepDist = 0;
          const g = this.world.raycast(s.x, s.y + 0.2, s.z, 0, -1, 0, 0.6, bulletFilter);
          this.audio.play(`step_${surfaceOf(g?.box?.mat)}_${(Math.random() * 3) | 0}`, { pos: s, range: 26, vol: 0.8 });
        }
      }

      // flashlights (Hide & Seek)
      const lit = alive && !!(s.f & PF.LIGHT);
      if (lit && !r.light) {
        r.light = info?.role === 'seeker' ? new GL.SpotLight(0xfff2d0, 40, 30, 0.45, 0.4, 1.5) : new GL.PointLight(0xffc46b, 4, 7, 1.8);
        if (r.light.isSpotLight) { r.light.target = new GL.Object3D(); scene.add(r.light.target); }
        scene.add(r.light);
      }
      if (r.light) {
        r.light.visible = lit;
        r.light.position.set(s.x, s.y + 1.5, s.z);
        if (r.light.isSpotLight) {
          const d = viewDir(s.yaw, s.pitch);
          r.light.target.position.set(s.x + d.x * 5, s.y + 1.5 + d.y * 5, s.z + d.z * 5);
        }
      }

      // grapple rope
      if (s.grap && alive) {
        if (!r.rope) {
          r.rope = new GL.Line(new GL.BufferGeometry().setFromPoints([new GL.Vector3(), new GL.Vector3()]), new GL.LineBasicMaterial({ color: 0xfacc15 }));
          r.rope.frustumCulled = false;
          scene.add(r.rope);
        }
        const p = r.rope.geometry.attributes.position;
        p.setXYZ(0, s.x, s.y + 1.4, s.z); p.setXYZ(1, s.grap[0], s.grap[1], s.grap[2]); p.needsUpdate = true;
        r.rope.visible = true;
      } else if (r.rope) r.rope.visible = false;
    }
  }

  updateCamera(dt) {
    const cam = this.r.camera;
    const alpha = clamp(this.acc / DT, 0, 1);
    this.corr.multiplyScalar(Math.exp(-dt * 14));
    this.shake = Math.max(0, this.shake - dt * 2.5);
    this.punch *= Math.exp(-dt * 12);
    const shakeX = (Math.random() - 0.5) * this.shake * 0.05, shakeY = (Math.random() - 0.5) * this.shake * 0.05;

    if (this.me.dead || !this.sim) {
      this.updateDeadCamera(dt);
      return;
    }
    const m = this.sim.m;
    const x = this.prevPos.x + (this.curPos.x - this.prevPos.x) * alpha + this.corr.x;
    const y = this.prevPos.y + (this.curPos.y - this.prevPos.y) * alpha + this.corr.y;
    const z = this.prevPos.z + (this.curPos.z - this.prevPos.z) * alpha + this.corr.z;
    this.eyeH += (eyeHeight(m) - this.eyeH) * Math.min(1, dt * 14);

    if (this.isProp()) {
      // third person orbit around the disguised prop
      const net = this.myNet;
      const type = net[9]?.[0];
      const h = (PROPS[type]?.size[1] || 1) * (net[9]?.[2] || 1);
      const target = tmpV.set(x, y + h * 0.7 + 0.5, z);
      const d = viewDir(this.yaw, this.pitch);
      let dist = 4 + h;
      const hit = this.world.raycast(target.x, target.y, target.z, -d.x, -d.y, -d.z, dist, (b) => bulletFilter(b) && b.prop === undefined);
      if (hit) dist = Math.max(0.6, hit.t - 0.3);
      cam.position.set(target.x - d.x * dist, target.y - d.y * dist, target.z - d.z * dist);
      cam.rotation.set(this.pitch, this.yaw, 0);
      this.updateLocalProp(x, y, z, net);
    } else {
      if (this.localProp) this.localProp.visible = false;
      cam.position.set(x, y + this.eyeH, z);
      let roll = 0;
      if (m.slide > 0) roll = 0.06;
      this.camRoll = (this.camRoll || 0) + (roll - (this.camRoll || 0)) * Math.min(1, dt * 8);
      cam.rotation.set(this.aimPitch() + this.punch + shakeY, this.aimYaw() + shakeX, this.camRoll + this.rc.rp);
    }

    // FOV with ADS zoom
    const ws = activeWeapon(this.sim);
    const adsT = this.sim.adsT || 0;
    const zoom = this.currentZoom(ws, adsT);
    const slideBoost = m.slide > 0 || m.dashT > 0 ? 1.06 : m.sprint ? 1.045 : 1;
    const target = (2 * Math.atan(Math.tan((this.baseVFov * Math.PI) / 360) / zoom) * 180) / Math.PI * slideBoost;
    if (Math.abs(cam.fov - target) > 0.01) { cam.fov += (target - cam.fov) * Math.min(1, dt * 18); cam.updateProjectionMatrix(); }
    const scope = ws && SIGHTS[ws.sight]?.overlay === 'scope' && adsT > 0.85;
    this.r.post.uniforms.uScope.value = scope ? 1 : 0;
    this.r.post.uniforms.uAds.value = adsT;

    // local flashlight (Hide & Seek)
    const lit = this.myNet && (this.myNet[6] & PF.LIGHT);
    if (lit && !this.myLight) {
      const seeker = this.myRole() === 'seeker';
      this.myLight = seeker ? new GL.SpotLight(0xfff2d0, 45, 32, 0.5, 0.45, 1.5) : new GL.PointLight(0xffc46b, 5, 8, 1.8);
      if (this.myLight.isSpotLight) { this.myLight.target = new GL.Object3D(); this.r.scene.add(this.myLight.target); }
      this.r.scene.add(this.myLight);
    }
    if (this.myLight) {
      this.myLight.visible = !!lit;
      this.myLight.position.copy(cam.position).y -= 0.15;
      if (this.myLight.isSpotLight) {
        const d = viewDir(this.yaw, this.pitch);
        this.myLight.target.position.set(cam.position.x + d.x * 6, cam.position.y + d.y * 6, cam.position.z + d.z * 6);
      }
    }

    // own grapple rope
    if (m.grap) {
      if (!this.rope) {
        this.rope = new GL.Line(new GL.BufferGeometry().setFromPoints([new GL.Vector3(), new GL.Vector3()]), new GL.LineBasicMaterial({ color: 0xfacc15 }));
        this.rope.frustumCulled = false;
        this.r.scene.add(this.rope);
      }
      const p = this.rope.geometry.attributes.position;
      const d = viewDir(this.yaw, 0);
      p.setXYZ(0, cam.position.x + d.z * 0.25 + d.x * 0.3, cam.position.y - 0.3, cam.position.z - d.x * 0.25 + d.z * 0.3);
      p.setXYZ(1, m.gx, m.gy, m.gz);
      p.needsUpdate = true;
      this.rope.visible = true;
    } else if (this.rope) this.rope.visible = false;
  }

  updateLocalProp(x, y, z, net) {
    const type = net[9]?.[0];
    if (!type) return;
    if (this.localPropType !== type) {
      if (this.localProp) this.r.scene.remove(this.localProp);
      this.localProp = propMesh(type);
      this.localPropType = type;
      this.r.scene.add(this.localProp);
    }
    this.localProp.visible = true;
    this.localProp.position.set(x, y, z);
    this.localProp.rotation.y = this.hudState.locked ? net[9][1] : this.yaw;
    this.localProp.scale.setScalar(net[9][2] || 1);
  }

  updateDeadCamera(dt) {
    const cam = this.r.camera;
    if (this.localProp) this.localProp.visible = false;
    if (this.myLight) this.myLight.visible = false;
    if (this.rope) this.rope.visible = false;
    this.r.post.uniforms.uScope.value = 0;
    this.r.post.uniforms.uAds.value = 0;
    const sinceDeath = this.time - this.deathAt;
    const killerR = this.killer ? this.remotes.get(this.killer) : null;
    if (this.deathPos && sinceDeath < 2.5 && killerR?.cur) {
      // death cam: look at whoever got you
      const k = killerR.cur;
      cam.position.lerp(tmpV.set(this.deathPos.x, this.deathPos.y + 0.6, this.deathPos.z), Math.min(1, dt * 3));
      const dx = k.x - cam.position.x, dy = k.y + 1.4 - cam.position.y, dz = k.z - cam.position.z;
      const yaw = Math.atan2(-dx, -dz), pitch = Math.atan2(dy, Math.hypot(dx, dz));
      cam.rotation.set(pitch, yaw, 0);
      return;
    }
    // spectate a living player (third person)
    let r = this.specId ? this.remotes.get(this.specId) : null;
    if (!r || !r.cur || !(r.cur.f & PF.ALIVE)) { this.cycleSpectate(1); r = this.specId ? this.remotes.get(this.specId) : null; }
    if (r?.cur) {
      const s = r.cur;
      const d = viewDir(s.yaw, s.pitch * 0.6);
      const target = tmpV.set(s.x, s.y + 1.6, s.z);
      let dist = 3.2;
      const hit = this.world.raycast(target.x, target.y, target.z, -d.x, -d.y, -d.z, dist, bulletFilter);
      if (hit) dist = Math.max(0.4, hit.t - 0.25);
      cam.position.lerp(tmpV2.set(target.x - d.x * dist, target.y - d.y * dist + 0.3, target.z - d.z * dist), Math.min(1, dt * 10));
      cam.lookAt(target);
    } else if (this.deathPos) {
      // nobody to watch: slow orbit above the death spot
      const a = this.time * 0.2;
      cam.position.set(this.deathPos.x + Math.sin(a) * 8, this.deathPos.y + 6, this.deathPos.z + Math.cos(a) * 8);
      cam.lookAt(this.deathPos);
    }
    const target = this.baseVFov;
    if (Math.abs(cam.fov - target) > 0.01) { cam.fov = target; cam.updateProjectionMatrix(); }
  }

  /** Dotted arc showing where a held grenade / smoke / stun will land at the current power. */
  updateThrowArc() {
    const g = !this.me.dead && this.sim?.gadget;
    const show = g && g.cooking && g.id !== 'claymore';
    if (!this.arc) {
      const geo = new GL.BufferGeometry();
      geo.setAttribute('position', new GL.BufferAttribute(new Float32Array(3 * 120), 3));
      this.arc = new GL.Line(geo, new GL.LineDashedMaterial({ color: 0xffffff, dashSize: 0.25, gapSize: 0.18, transparent: true, opacity: 0.85, depthTest: false }));
      this.arc.frustumCulled = false;
      this.arc.renderOrder = 10;
      this.arcEnd = new GL.Mesh(new GL.RingGeometry(0.35, 0.5, 24), new GL.MeshBasicMaterial({ color: 0xffffff, transparent: true, opacity: 0.8, depthTest: false, side: GL.DoubleSide }));
      this.arcEnd.renderOrder = 10;
      this.r.scene.add(this.arc, this.arcEnd);
    }
    this.arc.visible = this.arcEnd.visible = !!show;
    if (!show) return;
    const def = GADGETS[g.id];
    const m = this.sim.m;
    const d = viewDir(this.aimYaw(), this.aimPitch());
    const sp = throwSpeedFor(def, g.cook);
    // same launch as the server (Match.throwGadget)
    let x = m.x + d.x * 0.5, y = m.y + eyeHeight(m) - 0.1 + d.y * 0.5, z = m.z + d.z * 0.5;
    let vx = d.x * sp + m.vx * 0.35, vy = d.y * sp + 2.5 + Math.max(0, m.vy) * 0.3, vz = d.z * sp + m.vz * 0.35;
    const pos = this.arc.geometry.attributes.position;
    let n = 0, hit = null;
    const h = 1 / 30;
    for (; n < 120; n++) {
      pos.setXYZ(n, x, y, z);
      const nx = x + vx * h, ny = y + vy * h, nz = z + vz * h;
      const dx = nx - x, dy = ny - y, dz = nz - z, len = Math.hypot(dx, dy, dz);
      const wh = len > 0 && this.world.raycast(x, y, z, dx / len, dy / len, dz / len, len, bulletFilter);
      if (wh) { hit = { x: x + dx / len * wh.t, y: y + dy / len * wh.t, z: z + dz / len * wh.t, n: [wh.nx, wh.ny, wh.nz] }; n++; pos.setXYZ(n, hit.x, hit.y, hit.z); n++; break; }
      x = nx; y = ny; z = nz; vy -= GRAVITY * h;
    }
    pos.needsUpdate = true;
    this.arc.geometry.setDrawRange(0, n);
    this.arc.computeLineDistances();
    const col = g.id === 'smoke' ? 0xd1d5db : g.id === 'stun' ? 0x93c5fd : 0xfca5a5;
    this.arc.material.color.setHex(col); this.arcEnd.material.color.setHex(col);
    this.arcEnd.visible = !!hit;
    if (hit) {
      this.arcEnd.position.set(hit.x + hit.n[0] * 0.03, hit.y + hit.n[1] * 0.03, hit.z + hit.n[2] * 0.03);
      this.arcEnd.lookAt(hit.x + hit.n[0], hit.y + hit.n[1], hit.z + hit.n[2]);
    }
  }

  updateViewmodel(dt) {
    const sim = this.sim;
    const ws = sim && !this.me.dead ? activeWeapon(sim) : null;
    this.viewmodel.setChar(this.info.get(this.you)?.char);
    this.viewmodel.setWeapon(ws);
    const scope = ws && SIGHTS[ws.sight]?.overlay === 'scope' && (sim.adsT || 0) > 0.85;
    const m = sim?.m;
    this.viewmodel.update({
      dt, adsT: sim?.adsT || 0, speed: m ? Math.hypot(m.vx, m.vz) : 0, ground: m?.ground, mdx: this.mouseD[0], mdy: this.mouseD[1], ws,
      slide: m?.slide > 0, sprint: !!m?.sprint, bob: this.settings.viewBob, hidden: this.me.dead || this.isProp() || scope || (this.me.cloak > 0 && false),
    });
  }

  // ================================================================== HUD
  updateHud(dt) {
    const hud = this.hud;
    const sim = this.sim;
    const alive = !this.me.dead && sim;
    const ws = alive ? activeWeapon(sim) : null;
    const hs = this.hudState;

    // crosshair
    if (ws && !this.isProp()) {
      const m = sim.m;
      const spread = currentSpread(ws, sim.adsT, Math.hypot(m.vx, m.vz), m.ground || m.onLadder);
      const px = (Math.tan(spread) / Math.tan((this.r.camera.fov * Math.PI) / 360)) * (window.innerHeight / 2);
      hud.crosshair(sim.adsT < 0.5 && WEAPONS[ws.id].fire !== 'melee' || WEAPONS[ws.id].fire === 'melee', Math.min(80, px));
    } else hud.crosshair(alive && !this.isProp() && this.modeId !== 'hideseek', 0);

    if (alive) {
      hud.health(this.me.hp, this.me.max, this.me.prot);
      hud.weapon(ws, sim.weapons, sim.slot);
      const ab = sim.ab;
      const abDef = CHARACTERS[sim.char]?.ability;
      if (ab?.id) {
        const frac = ab.charges >= ab.max ? 1 : 1 - Math.max(0, ab.cd) / ab.cdMax;
        hud.skill('#h-ability', ab.id, ab.charges > 0, ab.charges > 0 ? 1 : frac, ab.max > 1 ? ab.charges : (ab.charges > 0 ? 1 : 0), !(this.gateBits & 4), `${abDef?.name}: ${abDef?.desc || ''}`);
      } else hud.skill('#h-ability', null);
      const g = sim.gadget;
      if (g) {
        const fuse = GADGETS[g.id].fuse || 3;
        // while held: the ring fills with throw power (grenades: it drains with the fuse once fully charged)
        const ring = g.cooking ? (g.id === 'grenade' && throwPower(g.cook) >= 1 ? 1 - Math.min(1, g.cook / fuse) : throwPower(g.cook)) : g.count > 0 ? 1 : 0;
        hud.skill('#h-gadget', g.id, g.count > 0, ring, g.count, !(this.gateBits & 8), GADGETS[g.id].name);
      } else hud.skill('#h-gadget', null);
      hud.death(null);
    } else {
      hud.weapon(null, [], 0);
      hud.skill('#h-ability', null);
      hud.skill('#h-gadget', null);
      hud.health(0, 100, 0);
      this.updateDeathPanel();
    }

    let extra = '';
    if (this.modeId === 'relic') extra = `<span class="h-coins">${icon('coin')} ${this.me.coins || 0}</span>`;
    if (this.me.cloak > 0) extra += `<span class="h-tag cloak">CLOAKED ${this.me.cloak.toFixed(1)}s</span>`;
    hud.extra(alive ? extra : '');

    hud.modeBar(this.modeBarHtml(hs));
    this.updateHints(hs, alive);

    // black screen text
    if (this.blackScreen()) hud.black(true, this.myRole() === 'seeker' ? 'THE HIDERS ARE HIDING' : 'THE PROPS ARE HIDING', fmtTime(hs.t || 0));
    else hud.black(false);

    // scoreboard
    hud.scoreboard(this.scoreOpen, this.scoreOpen ? this.scoreData() : null);
    this.updateNameplates();
    this.drawMinimap();
  }

  updateDeathPanel() {
    const hud = this.hud;
    const me = this.me;
    const info = this.info.get(this.you);
    let html = '';
    if (info?.spectator) html = `<div class="d-title">SPECTATING</div><div class="d-sub">You joined mid-match. Click to switch player.</div>`;
    else {
      const killer = this.killer ? this.playerTag(this.killer) : null;
      const wn = WEAPONS[this.killWeapon]?.name || '';
      html = `<div class="d-title">${this.modeId === 'hideseek' ? 'YOU WERE FOUND' : 'ELIMINATED'}</div>`;
      if (killer) html += `<div class="d-sub">by <b style="color:${killer.color}">${esc(killer.name)}</b>${wn ? ' · ' + esc(wn) : ''}</div>`;
      if (me.respawn > 0) html += `<div class="d-respawn">Respawning in <b>${me.respawn.toFixed(1)}</b></div>`;
      else html += `<div class="d-sub">Waiting for the round to end…</div>`;
    }
    const spec = this.specId ? this.playerTag(this.specId) : null;
    if (spec && this.time - this.deathAt > 2.5) html += `<div class="d-spec">Watching <b style="color:${spec.color}">${esc(spec.name)}</b> · click to switch</div>`;
    hud.death(html);
  }

  modeBarHtml(hs) {
    const t = fmtTime(hs.t || 0);
    const A = TEAM_COLORS[0], B = TEAM_COLORS[1];
    switch (this.modeId) {
      case 'showdown': {
        const sc = hs.sc || [0, 0], al = hs.al || [0, 0];
        const dots = (n, c) => Array.from({ length: n }, () => `<i style="background:${c}"></i>`).join('');
        return `<div class="mb-team" style="--tc:${A}"><span class="mb-dots">${dots(al[0], A)}</span><b>${sc[0]}</b></div>
          <div class="mb-mid"><div class="mb-time ${hs.ph === 'freeze' ? 'freeze' : ''}">${hs.ph === 'freeze' ? 'READY ' : ''}${t}</div><div class="mb-sub">ROUND ${hs.r || 1} · FIRST TO ${hs.tg || 4}</div></div>
          <div class="mb-team" style="--tc:${B}"><b>${sc[1]}</b><span class="mb-dots">${dots(al[1], B)}</span></div>`;
      }
      case 'relic': {
        const co = hs.co || [0, 0];
        const hold = hs.hold >= 0 ? `<div class="mb-hold" style="color:${teamColor(hs.hold)}">${TEAM_NAMES[hs.hold]} WINS IN ${Math.ceil(hs.hl)}</div>` : '';
        return `<div class="mb-team" style="--tc:${A}">${icon('coin')}<b>${co[0]}</b></div>
          <div class="mb-mid"><div class="mb-time ${hs.sd ? 'freeze' : ''}">${hs.sd ? 'SUDDEN DEATH' : t}</div><div class="mb-sub">${hs.sd ? 'NEXT RELIC WINS' : `${(hs.vs || []).length} VAULTS · MOST RELICS WINS`}</div>${hold}</div>
          <div class="mb-team" style="--tc:${B}"><b>${co[1]}</b>${icon('coin')}</div>`;
      }
      case 'ffa': {
        const lead = hs.lead ? `${esc(this.playerName(hs.lead[0]))} · ${hs.lead[1]}` : '—';
        return `<div class="mb-mid"><div class="mb-time">${t}</div><div class="mb-sub">#${hs.rank || '-'} OF ${hs.of || '-'} · LEADER ${lead}</div></div>`;
      }
      case 'range': {
        const team = hs.ts ? `<div class="mb-team" style="--tc:${A}"><b>${hs.ts[0]}</b></div>` : '';
        const teamB = hs.ts ? `<div class="mb-team" style="--tc:${B}"><b>${hs.ts[1]}</b></div>` : '';
        return `${team}<div class="mb-mid"><div class="mb-time">${hs.ph === 'count' ? 'GET READY ' + Math.ceil(hs.t) : t}</div><div class="mb-sub">YOUR SCORE <b>${hs.my || 0}</b></div></div>${teamB}`;
      }
      case 'hideseek': {
        const ph = hs.ph === 'hide' ? 'HIDING' : hs.ph === 'seek' ? 'SEEKING' : '';
        return `<div class="mb-mid"><div class="mb-time">${ph} ${t}</div><div class="mb-sub">${hs.left ?? '-'} / ${hs.tot ?? '-'} HIDERS LEFT · YOU ARE ${(hs.role || '').toUpperCase()}</div></div>`;
      }
      case 'prophunt': {
        const pts = hs.pts || [0, 0];
        const ph = hs.ph === 'hide' ? 'HIDING' : hs.ph === 'seek' ? 'HUNTING' : 'ROUND OVER';
        return `<div class="mb-team" style="--tc:${A}"><b>${pts[0]}</b></div>
          <div class="mb-mid"><div class="mb-time">${ph} ${t}</div><div class="mb-sub">ROUND ${hs.r || 1}/2 · ${hs.left ?? '-'} OF ${hs.tot ?? '-'} PROPS LEFT · ${(hs.role || '').toUpperCase()}</div></div>
          <div class="mb-team" style="--tc:${B}"><b>${pts[1]}</b></div>`;
      }
    }
    return '';
  }

  updateHints(hs, alive) {
    const hud = this.hud;
    let hint = '';
    let prog = 0;
    const keyE = esc(this.settings.binds.interact.replace('Key', ''));
    const keyF = esc(this.settings.binds.transform.replace('Key', ''));
    if (alive && this.modeId === 'relic') {
      prog = hs.ex || 0;
      if (!prog) {
        const m = this.sim.m;
        for (const v of this.effects.ents.values()) {
          if (v.kind !== 'vault' && v.kind !== 'relic') continue;
          const p = v.obj.position;
          if ((p.x - m.x) ** 2 + (p.y - m.y) ** 2 + (p.z - m.z) ** 2 < 2.4 * 2.4) { hint = `Hold <kbd>${keyE}</kbd> to extract`; break; }
        }
      }
    }
    // interactive map objects: zipline / door prompts
    if (alive && !hint && this.sim) {
      const m = this.sim.m;
      if (m.zip) hint = `<kbd>Space</kbd> jump off · <kbd>${esc(this.settings.binds.crouch.replace('Key', ''))}</kbd> drop`;
      else {
        for (const Z of this.mapData.zips || []) {
          const dx = Z.b[0] - Z.a[0], dy = Z.b[1] - Z.a[1], dz = Z.b[2] - Z.a[2];
          const L2 = dx * dx + dy * dy + dz * dz, hy = m.y + 2.05;
          const t = Math.max(0, Math.min(1, ((m.x - Z.a[0]) * dx + (hy - Z.a[1]) * dy + (m.z - Z.a[2]) * dz) / L2));
          if (Math.hypot(Z.a[0] + dx * t - m.x, Z.a[1] + dy * t - hy, Z.a[2] + dz * t - m.z) < 1.35) { hint = `Press <kbd>${keyE}</kbd> to ride the zipline`; break; }
        }
        if (!hint) {
          const cp = this.camPos(), d = viewDir(this.yaw, this.pitch);
          (this.mapData.doors || []).forEach((door, i) => {
            if (hint) return;
            const cx = (door.min[0] + door.max[0]) / 2, cy = door.min[1] + 1.1, cz = (door.min[2] + door.max[2]) / 2;
            const dist = Math.hypot(cx - cp.x, cy - cp.y, cz - cp.z);
            if (dist > 2.4) return;
            const dot = ((cx - cp.x) * d.x + (cy - cp.y) * d.y + (cz - cp.z) * d.z) / dist;
            if (dot > 0.25 || dist < 1.1) hint = `Press <kbd>${keyE}</kbd> to ${this.doorState[i] ? 'close' : 'open'} the door`;
          });
        }
      }
    }
    if (alive && this.modeId === 'prophunt' && this.myRole() === 'prop') {
      const cp = this.camPos();
      const d = viewDir(this.yaw, this.pitch);
      const h = this.world.raycast(cp.x, cp.y, cp.z, d.x, d.y, d.z, 10, bulletFilter);
      if (h?.box?.prop !== undefined) {
        const p = this.mapData.props[h.box.prop];
        hint = `<kbd>${keyF}</kbd> become ${esc(PROPS[p?.type]?.name || 'prop')}`;
      } else if (this.isProp()) hint = `<kbd>R</kbd> ${hs.locked ? 'unlock' : 'lock'} rotation · <kbd>${esc(this.settings.binds.whistle.replace('Key', ''))}</kbd> whistle${hs.wcd > 0 ? ` (${hs.wcd.toFixed(1)}s)` : ''}`;
      else hint = `Look at an object and press <kbd>${keyF}</kbd>`;
    }
    if (alive && this.modeId === 'hideseek' && this.myRole() === 'hider') hint = `<kbd>${keyF}</kbd> toggle your light`;
    hud.hint(hint);
    hud.progress(prog);
  }

  scoreData() {
    const rows = [];
    const ids = new Set([this.you, ...this.remotes.keys(), ...this.sb.keys()]);
    for (const id of ids) {
      const p = this.info.get(id);
      if (!p || p.spectator) continue;
      const sb = this.sb.get(id) || [id, 0, 0, 0, 0, 0, 1, 0];
      const r = this.remotes.get(id);
      const dead = id === this.you ? this.me.dead : r?.cur ? !(r.cur.f & PF.ALIVE) : false;
      rows.push({
        id, name: p.name, char: p.char, team: r?.cur?.team ?? p.team, role: p.role && ['seeker', 'hider', 'prop', 'hunter'].includes(p.role) ? p.role : '',
        k: sb[1], d: sb[2], a: sb[3], score: sb[4], ping: sb[5], connected: sb[6], dmg: sb[7], dead, color: this.teamMode ? teamColor(p.team) : '#e5e7eb',
      });
    }
    rows.sort((a, b) => (b.score - a.score) || (b.k - a.k) || (a.d - b.d));
    const hs = this.hudState;
    const teamScores = this.modeId === 'showdown' ? hs.sc : this.modeId === 'relic' ? hs.co : this.modeId === 'prophunt' ? hs.pts : this.modeId === 'range' ? hs.ts : null;
    return { rows, teamMode: this.teamMode, myId: this.you, title: this.modeDef.name.toUpperCase(), sub: ` · ${MAP_INFO[this.mapId]?.name || ''}`, teamScores };
  }

  updateNameplates() {
    const list = [];
    if (this.teamMode && this.modeId !== 'prophunt' || this.modeId === 'prophunt') {
      const cam = this.r.camera;
      const myTeam = this.myTeam();
      const w = window.innerWidth, h = window.innerHeight;
      for (const r of this.remotes.values()) {
        const s = r.cur;
        if (!s || !(s.f & PF.ALIVE)) continue;
        const friendly = this.teamMode && s.team === myTeam;
        const revealed = !!(s.f & PF.REVEALED);
        if (!friendly && !revealed) continue;
        if ((s.f & PF.PROP) && !friendly) continue;
        tmpV.set(s.x, s.y + ((s.f & PF.PROP) ? 1.4 : 2.05), s.z);
        const dist = tmpV.distanceTo(cam.position);
        tmpV2.copy(tmpV).project(cam);
        if (tmpV2.z > 1 || tmpV2.z < -1) continue;
        if (!friendly && this.effects.smokeBlocks(cam.position, tmpV)) continue;
        const p = this.info.get(r.id);
        list.push({
          id: r.id, name: p?.name || '', color: revealed && !friendly ? '#ff3355' : teamColor(s.team), hp: friendly ? s.hp : undefined,
          x: (tmpV2.x * 0.5 + 0.5) * w, y: (-tmpV2.y * 0.5 + 0.5) * h, alpha: clamp(1.4 - dist / 60, 0.35, 1),
        });
      }
    }
    this.hud.nameplates(list);
  }

  // ================================================================== minimap
  buildMinimap() {
    const size = this.mapData.size || 70;
    this.mmHalf = size / 2 + 2;
    const c = document.createElement('canvas');
    c.width = c.height = 400;
    const g = c.getContext('2d');
    g.fillStyle = 'rgba(10,14,24,0.85)';
    g.fillRect(0, 0, 400, 400);
    const sc = 400 / (this.mmHalf * 2);
    const boxes = this.mapData.boxes.filter((b) => b.vis !== false && b.solid && b.max[1] > 0.4 && b.mat !== 'invis');
    boxes.sort((a, b) => a.max[1] - b.max[1]);
    for (const b of boxes) {
      const hgt = clamp(b.max[1] / 12, 0, 1);
      const l = 28 + hgt * 50;
      g.fillStyle = `hsl(220, 14%, ${l}%)`;
      g.fillRect((b.min[0] + this.mmHalf) * sc, (b.min[2] + this.mmHalf) * sc, (b.max[0] - b.min[0]) * sc, (b.max[2] - b.min[2]) * sc);
    }
    for (const wz of this.mapData.killZones || []) {
      g.fillStyle = 'rgba(30,90,160,0.6)';
      g.fillRect((wz.min[0] + this.mmHalf) * sc, (wz.min[2] + this.mmHalf) * sc, (wz.max[0] - wz.min[0]) * sc, (wz.max[2] - wz.min[2]) * sc);
    }
    this.mmBase = c;
  }

  drawMinimap() {
    const cv = this.hud.minimap;
    const g = cv.getContext('2d');
    const W = cv.width;
    const half = this.mmHalf;
    const sc = W / (half * 2);
    g.clearRect(0, 0, W, W);
    g.drawImage(this.mmBase, 0, 0, W, W);
    const toX = (x) => (x + half) * sc, toY = (z) => (z + half) * sc;
    const myTeam = this.myTeam();
    const role = this.myRole();
    // objectives
    if (this.modeId === 'relic') {
      g.fillStyle = '#fbbf24';
      for (const [vx, , vz] of this.hudState.vs || []) {
        g.beginPath(); g.arc(toX(vx), toY(vz), 5 + Math.sin(this.time * 6) * 1.5, 0, Math.PI * 2); g.fill();
      }
    }
    for (const v of this.effects.ents.values()) {
      if (v.kind === 'relic') { g.fillStyle = '#fde68a'; g.fillRect(toX(v.obj.position.x) - 2, toY(v.obj.position.z) - 2, 4, 4); }
    }
    for (const r of this.remotes.values()) {
      const s = r.cur;
      if (!s || !(s.f & PF.ALIVE)) continue;
      const friendly = this.teamMode && s.team === myTeam;
      const loud = r.lastShot && this.time - r.lastShot < 1.2;
      if (!friendly && !(s.f & PF.REVEALED) && !loud) continue;
      if (!friendly && (role === 'hider' || role === 'prop')) continue;
      if (!friendly && this.modeId === 'prophunt' && (s.f & PF.PROP)) continue;
      g.fillStyle = friendly ? teamColor(s.team) : '#ff3355';
      g.beginPath(); g.arc(toX(s.x), toY(s.z), 3.5, 0, Math.PI * 2); g.fill();
    }
    // me
    const p = this.me.dead || !this.sim ? null : this.curPos;
    if (p) {
      g.save();
      g.translate(toX(p.x), toY(p.z));
      g.rotate(-this.yaw);
      g.fillStyle = '#fde047';
      g.beginPath(); g.moveTo(0, -7); g.lineTo(4.5, 5); g.lineTo(0, 2.5); g.lineTo(-4.5, 5); g.closePath(); g.fill();
      g.restore();
    }
  }

  // ================================================================== Target Range screens
  updateScreens(dt) {
    if (!this.mapView.screens.length) return;
    this.screensT -= dt;
    if (this.screensT > 0) return;
    this.screensT = 0.4;
    const hs = this.hudState;
    const rows = (hs.sc || []).slice().sort((a, b) => b[1] - a[1]).slice(0, 6);
    for (const s of this.mapView.screens) {
      const g = s.canvas.getContext('2d');
      const W = s.canvas.width, H = s.canvas.height;
      g.fillStyle = '#05060d';
      g.fillRect(0, 0, W, H);
      g.fillStyle = '#ec4899';
      g.font = 'bold 34px system-ui, sans-serif';
      g.fillText(s.label || 'TARGET RANGE', 20, 46);
      g.fillStyle = '#67e8f9';
      g.font = 'bold 40px ui-monospace, monospace';
      g.fillText(fmtTime(hs.t || 0), W - 150, 48);
      g.font = '26px system-ui, sans-serif';
      if (hs.ts) {
        g.fillStyle = TEAM_COLORS[0]; g.fillText(`ALPHA ${hs.ts[0]}`, 20, 90);
        g.fillStyle = TEAM_COLORS[1]; g.fillText(`BRAVO ${hs.ts[1]}`, 260, 90);
      }
      rows.forEach(([id, score], i) => {
        const y = (hs.ts ? 130 : 96) + i * 30;
        g.fillStyle = id === this.you ? '#fde047' : '#e5e7eb';
        g.fillText(`${i + 1}. ${this.playerName(id)}`, 20, y);
        g.fillText(String(score), W - 80, y);
      });
      s.tex.needsUpdate = true;
    }
  }

  // ================================================================== teardown
  dispose() {
    for (const off of this.offs) off();
    this.input.onLockChange = null;
    this.audio.occlusion = null;
    for (const [id, r] of this.remotes) this.removeRemote(id, r);
    this.effects.dispose();
    this.mapView.dispose();
    this.viewmodel.dispose();
    if (this.localProp) this.r.scene.remove(this.localProp);
    if (this.myLight) this.r.scene.remove(this.myLight);
    if (this.rope) this.r.scene.remove(this.rope);
    this.r.clearScene();
    const post = this.r.post.uniforms;
    post.uBlack.value = 0; post.uScope.value = 0; post.uFlash.value = 0; post.uDamage.value = 0; post.uLowHp.value = 0; post.uAds.value = 0;
    this.hud.show(false);
    this.hud.nameplates([]);
    this.hud.pause(false);
    this.hud.scoreboard(false);
  }
}

export { BTN };
const KICK_VEL = 22; // 1/s: how fast each shot's kick plays out (displacement per shot = impulse / KICK_VEL)
