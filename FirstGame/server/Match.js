// Authoritative match simulation: inputs, movement, combat, gadgets, abilities, snapshots.
import {
  TICK_RATE, DT, SNAPSHOT_EVERY, MAX_REWIND, HISTORY_TICKS, SPAWN_PROTECTION, REGEN_DELAY, REGEN_RATE, TEAM, KILL_Y, BTN, GRAVITY,
} from '../shared/constants.js';
import { freshWorld, loadMap } from '../shared/maps/index.js';
import { createPlayerSim, stepPlayer, activeWeapon } from '../shared/sim/player.js';
import { damageFor, pelletDirs } from '../shared/sim/weapons.js';
import { hitboxes, rayHitboxes } from '../shared/sim/hitbox.js';
import { eyeHeight, playerHeight } from '../shared/physics/movement.js';
import { WEAPONS } from '../shared/data/weapons.js';
import { MUZZLES } from '../shared/data/attachments.js';
import { GADGETS, throwSpeedFor } from '../shared/data/gadgets.js';
import { CHARACTERS } from '../shared/data/characters.js';
import { MODES, isTeamMode } from '../shared/data/modes.js';
import { viewDir, dist3 } from '../shared/math.js';
import { PF } from '../shared/protocol.js';
import { createMode } from './modes/index.js';
import { BotBrain } from './bots/BotBrain.js';
import { navFor } from './bots/NavGraph.js';

const SHOT_RANGE = 300;
const tmpBoxes = [];

export class Match {
  constructor(room, modeId, settings, mapId, members) {
    this.room = room;
    this.modeId = modeId;
    this.modeDef = MODES[modeId];
    this.settings = settings;
    this.mapId = mapId;
    this.map = loadMap(mapId).data;
    this.world = freshWorld(mapId);
    this.teamMode = isTeamMode(modeId, settings);
    this.tick = 0;
    this.time = 0;
    this.started = false;
    this.finished = false;
    this.players = new Map();
    this.ents = new Map();
    this.nextEnt = 1;
    this.events = [];
    this.history = [];
    this.killfeed = [];
    this.botSounds = []; // recent noises bots can hear: { x, y, z, id, t, r }
    for (const m of members) this.addPlayer(m);
    if (members.some((m) => m.bot)) navFor(mapId); // build the bots' nav graph during loading
    this.mode = createMode(modeId, this);
  }

  // ======================================================== players
  addPlayer(m) {
    const P = {
      id: m.id, member: m, name: m.name, team: m.team, char: m.char || 'blitz', loadout: m.loadout,
      sim: null, hp: 100, maxHp: 100, alive: false, protectT: 0, respawnAt: 0,
      queue: [], lastSeq: 0, tokens: 6, rt: 0, yaw: 0, pitch: 0,
      stats: { k: 0, d: 0, a: 0, dmg: 0, hs: 0, score: 0 },
      dmgBy: new Map(), cloakT: 0, revealT: 0, revealTeam: -1, prop: null, coins: 0, extract: null,
      light: false, role: null, spectator: false, lastHurt: 0, outOfMatch: false,
    };
    this.players.set(m.id, P);
    return P;
  }

  addSpectator(m) {
    const P = this.addPlayer(m);
    P.spectator = true;
    P.outOfMatch = true;
    if (m.connected) m.client.send(this.initMessage(m));
  }

  removePlayer(id) {
    const P = this.players.get(id);
    if (!P) return;
    if (P.alive && !P.outOfMatch) this.mode.onLeave?.(P);
    this.players.delete(id);
    this.world.setDynamic('prop' + id, null);
  }

  onReconnect(m) {
    const P = this.players.get(m.id);
    if (!P) return;
    P.member = m;
    P.queue.length = 0;
    P.lastSeq = 0; // the client restarts its command sequence with a fresh Game
    m.client.send(this.initMessage(m));
  }

  onLoadoutChange(m) {
    const P = this.players.get(m.id);
    if (!P) return;
    P.loadout = m.loadout;
    if (this.mode.allowLoadoutSwap?.(P)) this.respawn(P, this.mode.spawnPoint(P), { keepPos: true });
  }

  initMessage(m) {
    return {
      t: 'match', mapId: this.mapId, mode: this.modeId, settings: this.settings, you: m.id, tick: this.tick,
      teamMode: this.teamMode,
      players: [...this.players.values()].map((P) => this.playerInfo(P)),
    };
  }

  playerInfo(P) {
    return { id: P.id, name: P.name, team: P.team, char: P.char, lo: P.loadout, role: P.role, spectator: P.spectator };
  }

  isEnemy(a, b) {
    if (!a || !b || a === b) return false;
    if (!this.teamMode) return true;
    return a.team !== b.team;
  }

  /** (Re)spawns a player with a fresh simulation state. */
  respawn(P, sp, opts = {}) {
    const kit = this.mode.kit(P);
    const prev = P.sim;
    P.sim = createPlayerSim(P.char, kit, sp.x, sp.y, sp.z);
    if (opts.keepPos && prev) {
      P.sim.m.x = prev.m.x; P.sim.m.y = prev.m.y; P.sim.m.z = prev.m.z;
    }
    P.yaw = sp.yaw || 0;
    P.maxHp = this.mode.maxHp?.(P) ?? CHARACTERS[P.char].hp;
    P.hp = P.maxHp;
    P.alive = true;
    P.protectT = opts.protect === false ? 0 : (opts.protect ?? SPAWN_PROTECTION);
    P.dmgBy.clear();
    P.cloakT = 0;
    P.revealT = 0;
    P.extract = null;
    P.respawnAt = 0;
    if (!opts.keepProp) this.setProp(P, null);
    this.emit({ k: 'spawn', id: P.id, x: sp.x, y: sp.y, z: sp.z, yaw: sp.yaw || 0 });
  }

  setProp(P, prop) {
    P.prop = prop;
    if (!P.sim) return;
    if (prop) {
      P.sim.m.hw = prop.hw;
      P.sim.m.sh = prop.h;
    } else {
      P.sim.m.hw = 0.3;
      P.sim.m.sh = 1.8;
    }
  }

  // ======================================================== messages
  onMessage(m, msg) {
    const P = this.players.get(m.id);
    if (!P) return;
    if (msg.t === 'in' && Array.isArray(msg.c)) {
      for (const c of msg.c) {
        if (!Array.isArray(c) || c.length < 6) continue;
        const seq = c[0] | 0;
        if (seq <= P.lastSeq) continue;
        P.queue.push({ seq, buttons: c[1] | 0, yaw: +c[2] || 0, pitch: Math.max(-1.56, Math.min(1.56, +c[3] || 0)), slot: c[4] | 0, rt: +c[5] || 0 });
      }
      if (P.queue.length > 40) P.queue.splice(0, P.queue.length - 40);
    } else if (this.mode.onMessage) {
      this.mode.onMessage(P, msg);
    }
  }

  // ======================================================== lifecycle
  begin() {
    this.started = true;
    this.spawnMapObjects();
    this.mode.start();
  }

  end() {
    this.finished = true;
  }

  // ======================================================== interactive map objects
  spawnMapObjects() {
    this.barrelQueue = [];
    (this.map.doors || []).forEach((d, i) => {
      const e = this.spawnEnt({ kind: 'door', i, x: (d.min[0] + d.max[0]) / 2, y: d.min[1], z: (d.min[2] + d.max[2]) / 2, open: !!d.open, cd: 0 });
      this.setDoorCollision(e);
    });
    for (const b of this.map.barrels || []) this.spawnBarrel(b);
  }

  setDoorCollision(e) {
    const d = this.map.doors[e.i];
    this.world.setDynamic('door' + e.i, e.open ? null : { min: d.min, max: d.max, mat: d.mat, solid: true, door: e.i });
  }

  /** E pressed: open/close the door the player is facing. */
  useDoor(P) {
    const m = P.sim.m;
    const eye = { x: m.x, y: m.y + eyeHeight(m), z: m.z };
    const look = viewDir(P.yaw, P.pitch);
    let best = null, bd = 2.6;
    for (const e of this.ents.values()) {
      if (e.kind !== 'door') continue;
      const c = { x: e.x, y: e.y + 1.1, z: e.z };
      const d = dist3(eye, c);
      if (d > bd) continue;
      const dot = ((c.x - eye.x) * look.x + (c.y - eye.y) * look.y + (c.z - eye.z) * look.z) / (d || 1);
      if (dot < 0.25 && d > 1.1) continue;
      bd = d; best = e;
    }
    if (!best || this.time < best.cd) return;
    if (best.open) {
      // don't slam a door shut on someone standing in the doorway
      const dd = this.map.doors[best.i];
      for (const Q of this.players.values()) {
        if (!Q.alive || !Q.sim) continue;
        const q = Q.sim.m;
        if (q.x + q.hw > dd.min[0] - 0.05 && q.x - q.hw < dd.max[0] + 0.05 && q.z + q.hw > dd.min[2] - 0.05 && q.z - q.hw < dd.max[2] + 0.05 && q.y < dd.max[1] && q.y + 1.8 > dd.min[1]) return;
      }
    }
    best.open = !best.open;
    best.cd = this.time + 0.35;
    this.setDoorCollision(best);
    this.emit({ k: 'sfx', s: best.open ? 'dooropen' : 'doorclose', x: best.x, y: best.y + 1, z: best.z });
  }

  spawnBarrel(home) {
    const e = this.spawnEnt({ kind: 'xbarrel', x: home.x, y: home.y, z: home.z, hp: 35, home });
    const r = 0.33;
    this.world.setDynamic('xb' + e.id, { min: [e.x - r, e.y, e.z - r], max: [e.x + r, e.y + 0.95, e.z + r], mat: 'metal', solid: true, xb: e.id });
  }

  hitBarrel(id, amount, by) {
    const e = this.ents.get(id);
    if (!e || e.kind !== 'xbarrel') return;
    e.hp -= amount;
    e.lastBy = by;
    if (e.hp <= 0) this.explodeBarrel(e, by);
    else this.emit({ k: 'sfx', s: 'barrelhit', x: e.x, y: e.y + 0.6, z: e.z });
  }

  explodeBarrel(e, by) {
    if (!this.ents.has(e.id)) return;
    this.removeEnt(e);
    this.barrelQueue.push({ home: e.home, at: this.time + 40 });
    this.explosion({ x: e.x, y: e.y + 0.5, z: e.z }, by || null, 95, 1.4, 5.5, 0.5, 'barrel', 9);
  }

  results() {
    const r = this.mode.results();
    const list = [...this.players.values()].filter((P) => !P.outOfMatch).map((P) => ({
      id: P.id, name: P.name, team: P.team, char: P.char, role: P.role,
      k: P.stats.k, d: P.stats.d, a: P.stats.a, dmg: Math.round(P.stats.dmg), hs: P.stats.hs, score: P.stats.score,
    }));
    const mvp = [...list].sort((a, b) => (b.score - a.score) || (b.k - a.k) || (b.dmg - a.dmg))[0];
    return { mode: this.modeId, mapId: this.mapId, teamMode: this.teamMode, players: list, mvp: mvp?.id || 0, ...r };
  }

  dispose() {
    this.players.clear();
    this.ents.clear();
  }

  // ======================================================== tick
  update() {
    if (!this.started || this.finished) return;
    this.tick++;
    this.time += DT;

    // bots decide their input for this tick the same way a client would send it
    this.pathBudget = 2; // A* searches allowed this tick (shared by all bots)
    for (const P of this.players.values()) {
      const bot = P.member.bot;
      if (!bot || P.outOfMatch) continue;
      if (!P.brain) P.brain = new BotBrain(this, P, bot.difficulty);
      try {
        const c = P.brain.think();
        P.queue.push(c);
      } catch (err) {
        if (!P.brainError) { P.brainError = true; console.error('bot error', P.name, err); }
      }
    }
    if (this.botSounds.length && this.botSounds[0].t < this.time - 2) this.botSounds = this.botSounds.filter((s) => s.t > this.time - 2);
    for (const P of this.players.values()) this.processPlayer(P);
    this.updateEntities();
    this.mode.update(DT);
    this.recordHistory();

    if (this.tick % SNAPSHOT_EVERY === 0) this.sendSnapshots();
    if (this.tick % TICK_RATE === 0) this.sendScoreboard();
  }

  processPlayer(P) {
    P.tokens = Math.min(P.tokens + 1, 8);
    if (P.protectT > 0) P.protectT = Math.max(0, P.protectT - DT);
    // out-of-combat health regeneration (modes can switch it off)
    if (P.alive && P.hp < P.maxHp && this.mode.regen !== false
      && this.time - Math.max(P.lastHurt || 0, P.lastFire || 0) >= REGEN_DELAY) {
      P.hp = Math.min(P.maxHp, P.hp + REGEN_RATE * DT);
    }
    if (P.cloakT > 0) P.cloakT = Math.max(0, P.cloakT - DT);
    if (P.revealT > 0) P.revealT = Math.max(0, P.revealT - DT);

    let n = 0;
    while (P.queue.length && P.tokens >= 1 && n < 4) {
      const cmd = P.queue.shift();
      P.tokens--;
      n++;
      this.processCmd(P, cmd);
    }
  }

  processCmd(P, cmd) {
    P.lastSeq = cmd.seq;
    P.rt = cmd.rt;
    P.yaw = cmd.yaw;
    P.pitch = cmd.pitch;
    if (!P.alive || !P.sim || P.outOfMatch) return;

    const gate = this.mode.gate(P);
    const prevButtons = P.sim.prevButtons;
    const events = [];
    stepPlayer(P.sim, cmd, {
      world: this.world, playerId: P.id, events,
      frozen: gate.frozen, canFire: gate.canFire, canAbility: gate.canAbility, canGadget: gate.canGadget,
    });

    for (const ev of events) this.handleSimEvent(P, ev);
    const use = !!(cmd.buttons & BTN.INTERACT);
    if (use && !P.useHeld && !P.sim.m.zip) this.useDoor(P);
    P.useHeld = use;
    if (P.padSim === P.sim && P.sim.m.padN !== P.padN) this.emit({ k: 'sfx', s: 'pad', x: P.sim.m.x, y: P.sim.m.y, z: P.sim.m.z }, { except: P.id });
    P.padSim = P.sim; P.padN = P.sim.m.padN;
    this.mode.onCommand?.(P, cmd, prevButtons);

    // void / water
    const m = P.sim.m;
    if (m.y < KILL_Y) this.kill(P, null, { w: 'void' });
    else {
      for (const z of this.map.killZones) {
        if (m.x > z.min[0] && m.x < z.max[0] && m.y < z.max[1] && m.y > z.min[1] && m.z > z.min[2] && m.z < z.max[2]) {
          this.kill(P, null, { w: 'water' });
          break;
        }
      }
    }
  }

  handleSimEvent(P, ev) {
    switch (ev.type) {
      case 'shot':
        P.protectT = 0;
        if (P.cloakT > 0) { P.cloakT = 0; this.emit({ k: 'uncloak', id: P.id }); }
        this.resolveShot(P, ev);
        break;
      case 'melee':
        P.protectT = 0;
        if (P.cloakT > 0) { P.cloakT = 0; this.emit({ k: 'uncloak', id: P.id }); }
        this.resolveMelee(P, ev);
        break;
      case 'reload':
      case 'shell':
      case 'dry':
        this.emit({ k: ev.type, id: P.id, w: ev.w, e: ev.e ? 1 : 0, x: P.sim.m.x, y: P.sim.m.y, z: P.sim.m.z }, { except: P.id });
        break;
      case 'switch':
        this.emit({ k: 'switch', id: P.id }, { except: P.id });
        break;
      case 'gadget':
        this.throwGadget(P, ev);
        break;
      case 'ability':
        this.useAbility(P, ev);
        break;
    }
  }

  // ======================================================== lag compensation
  recordHistory() {
    const snap = { tick: this.tick, p: new Map() };
    for (const P of this.players.values()) {
      if (!P.alive || !P.sim) continue;
      const m = P.sim.m;
      snap.p.set(P.id, { x: m.x, y: m.y, z: m.z, crouch: m.crouch, sh: m.sh, hw: m.hw, prop: !!P.prop });
    }
    this.history.push(snap);
    if (this.history.length > HISTORY_TICKS) this.history.shift();
  }

  /** Positions of players as the shooter saw them (render tick rt), clamped to MAX_REWIND. */
  rewound(rt) {
    const minTick = this.tick - MAX_REWIND * TICK_RATE;
    const t = Math.max(minTick, Math.min(this.tick, rt || this.tick));
    const h = this.history;
    if (!h.length) return null;
    let a = h[0], b = h[h.length - 1];
    for (let i = h.length - 1; i >= 0; i--) {
      if (h[i].tick <= t) { a = h[i]; b = h[Math.min(h.length - 1, i + 1)]; break; }
    }
    const f = b.tick === a.tick ? 0 : (t - a.tick) / (b.tick - a.tick);
    const out = new Map();
    for (const [id, pa] of a.p) {
      const pb = b.p.get(id) || pa;
      out.set(id, {
        x: pa.x + (pb.x - pa.x) * f, y: pa.y + (pb.y - pa.y) * f, z: pa.z + (pb.z - pa.z) * f,
        crouch: f < 0.5 ? pa.crouch : pb.crouch, sh: pa.sh, hw: pa.hw, prop: pa.prop,
      });
    }
    return out;
  }

  // ======================================================== combat
  bulletFilter(P) {
    return (b) => {
      if (b.mat === 'invis') return false;
      if (b.barrier && !this.isEnemyTeam(P, b.team, b.owner)) return false;
      return true;
    };
  }

  isEnemyTeam(P, team, ownerId) {
    if (!this.teamMode) return ownerId !== P.id;
    return team !== P.team;
  }

  /** Traces one ray against world, players (rewound), claymores and mode targets. */
  trace(P, o, d, range, rewound) {
    const filter = this.bulletFilter(P);
    const wh = this.world.raycast(o.x, o.y, o.z, d.x, d.y, d.z, range, filter);
    let best = { t: wh ? wh.t : range, kind: wh ? 'world' : 'none', box: wh?.box, n: wh ? [wh.nx, wh.ny, wh.nz] : null };
    for (const Q of this.players.values()) {
      if (Q === P || !Q.alive || !Q.sim) continue;
      const pos = rewound?.get(Q.id) || { x: Q.sim.m.x, y: Q.sim.m.y, z: Q.sim.m.z, crouch: Q.sim.m.crouch, sh: Q.sim.m.sh, hw: Q.sim.m.hw, prop: !!Q.prop };
      hitboxes(pos, tmpBoxes);
      const hit = rayHitboxes(o, d, tmpBoxes, best.t);
      if (hit) best = { t: hit.t, kind: 'player', target: Q, zone: hit.zone };
    }
    for (const e of this.ents.values()) {
      if (e.kind !== 'clay') continue;
      const t = raySphere(o, d, e, 0.4);
      if (t >= 0 && t < best.t) best = { t, kind: 'clay', ent: e };
    }
    if (this.mode.rayTargets) {
      const mt = this.mode.rayTargets(o, d, best.t);
      if (mt) best = { t: mt.t, kind: 'target', ent: mt.ent };
    }
    return best;
  }

  resolveShot(P, ev) {
    P.lastFire = this.time;
    const ws = activeWeapon(P.sim);
    const w = WEAPONS[ev.w];
    const o = { x: ev.ox, y: ev.oy, z: ev.oz };
    const dirs = pelletDirs(ev);
    const rewound = this.rewound(P.rt);
    const dmgPer = new Map();
    const ends = [];
    let decoy = false, hitAny = false;
    for (const d of dirs) {
      const h = this.trace(P, o, d, SHOT_RANGE, rewound);
      ends.push([+(o.x + d.x * h.t).toFixed(2), +(o.y + d.y * h.t).toFixed(2), +(o.z + d.z * h.t).toFixed(2)]);
      if (h.kind === 'player') {
        const dist = h.t;
        const amount = damageFor(ws, h.zone, dist);
        const cur = dmgPer.get(h.target) || { amount: 0, head: false };
        cur.amount += amount;
        cur.head = cur.head || h.zone === 0;
        dmgPer.set(h.target, cur);
        hitAny = true;
      } else if (h.kind === 'clay') {
        this.explodeClaymore(h.ent, P);
      } else if (h.kind === 'target') {
        this.mode.onTargetHit?.(P, h.ent);
      } else if (h.kind === 'world' && h.box) {
        if (h.box.xb) this.hitBarrel(h.box.xb, damageFor(ws, 1, h.t), P);
        if (h.box.barrier) this.damageBarrier(h.box.barrier, damageFor(ws, 1, h.t));
        if (h.box.prop !== undefined) decoy = true;
      }
    }
    const muzzle = MUZZLES[ws?.muzzle || 'none'];
    this.emit({
      k: 'shot', id: P.id, w: ev.w, o: [+o.x.toFixed(2), +o.y.toFixed(2), +o.z.toFixed(2)], e: ends,
      sup: muzzle && !muzzle.flash ? 1 : 0,
    }, { except: P.id });
    for (const [Q, info] of dmgPer) {
      this.damage(Q, info.amount, P, { w: ev.w, head: info.head, from: o, kind: 'bullet' });
    }
    if (decoy && !hitAny) this.mode.onDecoyShot?.(P);
  }

  resolveMelee(P, ev) {
    P.lastFire = this.time;
    const w = WEAPONS[ev.w];
    const o = { x: ev.ox, y: ev.oy, z: ev.oz };
    const d = viewDir(ev.yaw, ev.pitch);
    const rewound = this.rewound(P.rt);
    this.emit({ k: 'melee', id: P.id }, { except: P.id });
    // a slightly fat melee: test a few rays
    const offs = [[0, 0], [0.12, 0], [-0.12, 0], [0, 0.1], [0, -0.15]];
    for (const [dx, dy] of offs) {
      const dd = viewDir(ev.yaw - dx, ev.pitch + dy);
      const h = this.trace(P, o, dd, w.range, rewound);
      if (h.kind === 'player') {
        const Q = h.target;
        // backstab: attacker looking roughly the same way as the victim
        const qd = viewDir(Q.yaw, 0);
        const back = qd.x * d.x + qd.z * d.z > 0.55;
        this.damage(Q, back ? w.backstab : w.damage, P, { w: ev.w, head: false, from: o, kind: 'melee', backstab: back });
        return;
      }
      if (h.kind === 'clay') { this.explodeClaymore(h.ent, P); return; }
      if (h.kind === 'world' && h.box?.prop !== undefined && dx === 0 && dy === 0) { this.mode.onDecoyShot?.(P); return; }
    }
  }

  /**
   * Applies damage. info: { w, head, from, kind, self, ignoreProtect }
   * Returns damage actually dealt.
   */
  damage(Q, amount, attacker, info = {}) {
    if (!Q.alive || amount <= 0) return 0;
    if (Q.protectT > 0 && !info.ignoreProtect) return 0;
    const self = attacker === Q;
    if (attacker && !self && !this.isEnemy(attacker, Q)) return 0;
    amount = this.mode.modifyDamage(Q, amount, attacker, info);
    if (amount <= 0) return 0;
    amount = Math.min(amount, Q.hp);
    Q.hp -= amount;
    Q.lastHurt = this.time;
    Q.lastHurtAt = this.time;
    Q.lastHurtBy = attacker ? attacker.id : 0;
    Q.extract = null;
    if (attacker && !self) {
      attacker.stats.dmg += amount;
      const rec = Q.dmgBy.get(attacker.id) || { dmg: 0, t: 0 };
      rec.dmg += amount; rec.t = this.time;
      Q.dmgBy.set(attacker.id, rec);
      this.emit({ k: 'hit', id: Q.id, dmg: Math.round(amount), hs: info.head ? 1 : 0, kill: Q.hp <= 0 ? 1 : 0, p: Q.prop ? 1 : 0 }, { to: attacker.id });
    }
    const from = info.from || (attacker?.sim ? attacker.sim.m : null);
    this.emit({ k: 'hurt', dmg: Math.round(amount), fx: from ? +from.x.toFixed(1) : null, fz: from ? +from.z.toFixed(1) : null }, { to: Q.id });
    this.mode.onHurt?.(Q, amount, attacker, info);
    if (Q.hp <= 0) this.kill(Q, attacker, info);
    return amount;
  }

  kill(Q, attacker, info = {}) {
    if (!Q.alive) return;
    Q.alive = false;
    Q.hp = 0;
    Q.stats.d++;
    Q.cloakT = 0;
    Q.extract = null;
    const self = !attacker || attacker === Q;
    if (!self) {
      attacker.stats.k++;
      if (info.head) attacker.stats.hs++;
    }
    for (const [aid, rec] of Q.dmgBy) {
      if (attacker && aid === attacker.id) continue;
      if (this.time - rec.t < 10 && rec.dmg >= 20) {
        const A = this.players.get(aid);
        if (A) A.stats.a++;
      }
    }
    const pos = Q.sim ? { x: Q.sim.m.x, y: Q.sim.m.y, z: Q.sim.m.z } : { x: 0, y: 0, z: 0 };
    const entry = { k: 'kill', a: self ? 0 : attacker.id, v: Q.id, w: info.w || 'void', hs: info.head ? 1 : 0, bs: info.backstab ? 1 : 0, x: pos.x, y: pos.y, z: pos.z };
    this.emit(entry);
    this.mode.onKill(Q, self ? null : attacker, info, pos);
  }

  // ======================================================== gadgets
  throwGadget(P, ev) {
    const def = GADGETS[ev.g];
    const m = P.sim.m;
    const ey = m.y + eyeHeight(m);
    const d = viewDir(ev.yaw, ev.pitch);
    if (ev.g === 'claymore') {
      // place on the ground in front of the player
      const px = m.x - Math.sin(ev.yaw) * 1.2;
      const pz = m.z - Math.cos(ev.yaw) * 1.2;
      const down = this.world.raycast(px, ey, pz, 0, -1, 0, 4, (b) => b.mat !== 'invis');
      const blocked = this.world.raycast(m.x, ey - 0.6, m.z, px - m.x, 0, pz - m.z, 1.25, (b) => b.mat !== 'invis');
      const gx = blocked ? m.x : px, gz = blocked ? m.z : pz;
      const gy = down && !blocked ? ey - down.t : m.y;
      this.spawnEnt({ kind: 'clay', x: gx, y: gy, z: gz, yaw: ev.yaw, owner: P.id, team: P.team, armAt: this.time + def.armTime, armed: false });
      this.emit({ k: 'sfx', s: 'clayplace', x: gx, y: gy, z: gz });
      return;
    }
    const sp = throwSpeedFor(def, ev.cook);
    const fuseLeft = ev.g === 'grenade' ? Math.max(0.05, def.fuse - ev.cook) : def.fuse;
    this.spawnEnt({
      kind: ev.g === 'grenade' ? 'gren' : ev.g === 'smoke' ? 'smokeP' : 'stunP',
      x: m.x + d.x * 0.5, y: ey - 0.1 + d.y * 0.5, z: m.z + d.z * 0.5,
      vx: d.x * sp + m.vx * 0.35, vy: d.y * sp + 2.5 + Math.max(0, m.vy) * 0.3, vz: d.z * sp + m.vz * 0.35,
      owner: P.id, team: P.team, fuse: fuseLeft, bounce: def.bounce, g: ev.g, grav: GRAVITY,
    });
    this.emit({ k: 'throw', id: P.id, g: ev.g }, { except: P.id });
  }

  // ======================================================== abilities
  useAbility(P, ev) {
    const m = P.sim.m;
    const c = CHARACTERS[P.char];
    const def = c.ability;
    const ey = m.y + eyeHeight(m);
    const d = viewDir(ev.yaw ?? P.yaw, ev.pitch ?? P.pitch);
    switch (ev.id) {
      case 'dash':
        this.emit({ k: 'ab', id: P.id, a: 'dash', x: m.x, y: m.y, z: m.z });
        break;
      case 'grapple':
        this.emit({ k: 'ab', id: P.id, a: 'grapple', x: ev.x, y: ev.y, z: ev.z });
        break;
      case 'cloak':
        P.cloakT = def.duration;
        this.emit({ k: 'ab', id: P.id, a: 'cloak' });
        break;
      case 'barrier': {
        // snap to the axis facing the player's view
        const axisX = Math.abs(d.x) > Math.abs(d.z); // looking along X -> wall spans Z
        const fx = m.x + d.x * 2.2, fz = m.z + d.z * 2.2;
        const down = this.world.raycast(fx, m.y + 1.5, fz, 0, -1, 0, 4, (b) => b.mat !== 'invis' && !b.barrier);
        const by = down ? m.y + 1.5 - down.t : m.y;
        const hw = 1.5, th = 0.15, h = 2.2;
        const box = axisX
          ? { min: [fx - th, by, fz - hw], max: [fx + th, by + h, fz + hw] }
          : { min: [fx - hw, by, fz - th], max: [fx + hw, by + h, fz + th] };
        // don't trap anyone inside: shrink placement if overlapping a player
        const ent = this.spawnEnt({ kind: 'barrier', x: fx, y: by, z: fz, axis: axisX ? 1 : 0, hp: def.hp, maxHp: def.hp, owner: P.id, team: P.team, dieAt: this.time + def.duration });
        box.mat = 'barrier';
        box.barrier = ent;
        box.team = P.team;
        box.owner = P.id;
        box.solid = true;
        ent.box = box;
        this.world.setDynamic('bar' + ent.id, box);
        this.emit({ k: 'ab', id: P.id, a: 'barrier', x: fx, y: by, z: fz });
        break;
      }
      case 'pulse':
        this.spawnEnt({
          kind: 'dart', x: m.x + d.x * 0.6, y: ey + d.y * 0.6, z: m.z + d.z * 0.6,
          vx: d.x * 38, vy: d.y * 38, vz: d.z * 38, owner: P.id, team: P.team, grav: 6, fuse: 4, stick: true,
        });
        this.emit({ k: 'ab', id: P.id, a: 'pulse' });
        break;
      case 'mend': {
        const fx = m.x + d.x * 1.5, fz = m.z + d.z * 1.5;
        const down = this.world.raycast(fx, m.y + 1.2, fz, 0, -1, 0, 5, (b) => b.mat !== 'invis');
        const gy = down ? m.y + 1.2 - down.t : m.y;
        this.spawnEnt({ kind: 'orb', x: fx, y: gy + 0.6, z: fz, owner: P.id, team: P.team, dieAt: this.time + def.duration, r: def.radius, hps: def.hps });
        this.emit({ k: 'ab', id: P.id, a: 'mend', x: fx, y: gy, z: fz });
        break;
      }
      case 'slug':
        this.spawnEnt({
          kind: 'slug', x: m.x + d.x * 0.6, y: ey - 0.15 + d.y * 0.6, z: m.z + d.z * 0.6,
          vx: d.x * def.speed, vy: d.y * def.speed, vz: d.z * def.speed, owner: P.id, team: P.team, grav: 3, fuse: 3,
        });
        this.emit({ k: 'ab', id: P.id, a: 'slug' });
        break;
    }
  }

  // ======================================================== entities
  spawnEnt(e) {
    e.id = this.nextEnt++;
    e.born = this.time;
    this.ents.set(e.id, e);
    return e;
  }

  removeEnt(e) {
    this.ents.delete(e.id);
    if (e.kind === 'xbarrel') this.world.setDynamic('xb' + e.id, null);
    if (e.kind === 'barrier') this.world.setDynamic('bar' + e.id, null);
  }

  updateEntities() {
    // explosive barrels come back a while after they blow (once nobody stands on the spot)
    if (this.barrelQueue?.length) {
      for (let i = this.barrelQueue.length - 1; i >= 0; i--) {
        const q = this.barrelQueue[i];
        if (this.time < q.at) continue;
        const blocked = [...this.players.values()].some((Q) => Q.alive && Q.sim && Math.hypot(Q.sim.m.x - q.home.x, Q.sim.m.z - q.home.z) < 1.2);
        if (blocked) { q.at = this.time + 2; continue; }
        this.barrelQueue.splice(i, 1);
        this.spawnBarrel(q.home);
      }
    }
    for (const e of [...this.ents.values()]) {
      switch (e.kind) {
        case 'gren': case 'smokeP': case 'stunP': case 'slug': case 'dart':
          this.stepProjectile(e);
          break;
        case 'smoke':
          if (this.time >= e.dieAt) this.removeEnt(e);
          break;
        case 'barrier':
          if (this.time >= e.dieAt || e.hp <= 0) {
            this.emit({ k: 'sfx', s: 'barrierbreak', x: e.x, y: e.y + 1, z: e.z });
            this.removeEnt(e);
          }
          break;
        case 'clay':
          this.stepClaymore(e);
          break;
        case 'orb':
          this.stepOrb(e);
          break;
        case 'pulse':
          if (this.time >= e.dieAt) this.removeEnt(e);
          break;
        default:
          this.mode.stepEnt?.(e);
      }
    }
  }

  stepProjectile(e) {
    e.fuse -= DT;
    e.vy -= (e.grav ?? GRAVITY) * DT;
    if (!e.stuck) {
      const sp = Math.hypot(e.vx, e.vy, e.vz);
      if (sp > 1e-4) {
        const step = sp * DT;
        const dx = e.vx / sp, dy = e.vy / sp, dz = e.vz / sp;
        const filter = (b) => b.mat !== 'invis' && !(b.barrier && e.kind !== 'slug' && b.team === e.team && this.teamMode);
        const hit = this.world.raycast(e.x, e.y, e.z, dx, dy, dz, step + 0.08, filter);
        // direct player hit for slug / dart
        let phit = null;
        if (e.kind === 'slug' || e.kind === 'dart') {
          for (const Q of this.players.values()) {
            if (!Q.alive || Q.id === e.owner || !Q.sim) continue;
            hitboxes({ x: Q.sim.m.x, y: Q.sim.m.y, z: Q.sim.m.z, crouch: Q.sim.m.crouch, sh: Q.sim.m.sh, hw: Q.sim.m.hw, prop: !!Q.prop }, tmpBoxes);
            const h = rayHitboxes({ x: e.x, y: e.y, z: e.z }, { x: dx, y: dy, z: dz }, tmpBoxes, hit ? hit.t : step + 0.08);
            if (h && (!phit || h.t < phit.t)) phit = { t: h.t, Q };
          }
        }
        if (phit) {
          e.x += dx * phit.t; e.y += dy * phit.t; e.z += dz * phit.t;
          return this.detonate(e, phit.Q);
        }
        if (hit) {
          e.x += dx * Math.max(0, hit.t - 0.06); e.y += dy * Math.max(0, hit.t - 0.06); e.z += dz * Math.max(0, hit.t - 0.06);
          if (hit.box.barrier && e.kind !== 'slug') this.damageBarrier(hit.box.barrier, 15);
          if (e.kind === 'slug') return this.detonate(e);
          if (e.stick) {
            e.stuck = true;
            return this.detonate(e);
          }
          // bounce
          const n = [hit.nx, hit.ny, hit.nz];
          const vn = e.vx * n[0] + e.vy * n[1] + e.vz * n[2];
          e.vx = (e.vx - 2 * vn * n[0]) * e.bounce;
          e.vy = (e.vy - 2 * vn * n[1]) * e.bounce;
          e.vz = (e.vz - 2 * vn * n[2]) * e.bounce;
          if (n[1] > 0.5) { e.vx *= 0.75; e.vz *= 0.75; if (Math.abs(e.vy) < 1.2) e.vy = 0; }
          if (sp > 3) this.emit({ k: 'sfx', s: 'bounce', x: e.x, y: e.y, z: e.z });
        } else {
          e.x += e.vx * DT; e.y += e.vy * DT; e.z += e.vz * DT;
        }
      }
    }
    // smoke pops once it settles (or fuse runs out)
    if (e.kind === 'smokeP' && (e.fuse <= 0 || (Math.hypot(e.vx, e.vy, e.vz) < 0.5 && this.time - e.born > 0.4))) return this.detonate(e);
    if (e.fuse <= 0) this.detonate(e);
    if (e.y < KILL_Y) this.removeEnt(e);
  }

  detonate(e, directHit = null) {
    this.removeEnt(e);
    const owner = this.players.get(e.owner) || null;
    switch (e.kind) {
      case 'gren': {
        const def = GADGETS.grenade;
        this.explosion(e, owner, def.damage, def.innerRadius, def.radius, def.selfMult, 'grenade', 0);
        break;
      }
      case 'slug': {
        const def = CHARACTERS.rook.ability;
        this.explosion(e, owner, def.damage, 0.8, def.radius, 0, 'slug', def.knock, def.selfDamage);
        break;
      }
      case 'smokeP': {
        const def = GADGETS.smoke;
        this.spawnEnt({ kind: 'smoke', x: e.x, y: e.y, z: e.z, r: def.radius, dieAt: this.time + def.duration, team: e.team });
        this.emit({ k: 'sfx', s: 'smoke', x: e.x, y: e.y, z: e.z });
        break;
      }
      case 'stunP':
        this.stunBlast(e, owner);
        break;
      case 'dart': {
        const def = CHARACTERS.echo.ability;
        this.spawnEnt({ kind: 'pulse', x: e.x, y: e.y, z: e.z, team: e.team, owner: e.owner, dieAt: this.time + def.duration, r: def.radius });
        this.emit({ k: 'sfx', s: 'pulse', x: e.x, y: e.y, z: e.z });
        for (const Q of this.players.values()) {
          if (!Q.alive || !Q.sim) continue;
          if (owner && !this.isEnemy(owner, Q)) continue;
          if (dist3(Q.sim.m, e) <= def.radius) {
            Q.revealT = def.duration;
            Q.revealTeam = owner ? owner.team : -1;
            Q.revealBy = e.owner;
          }
        }
        break;
      }
    }
    void directHit;
  }

  explosion(c, owner, dmg, inner, radius, selfMult, weapon, knock = 0, selfFlat = 0) {
    this.emit({ k: 'boom', x: c.x, y: c.y, z: c.z, r: radius, w: weapon });
    for (const Q of this.players.values()) {
      if (!Q.alive || !Q.sim) continue;
      const m = Q.sim.m;
      const center = { x: m.x, y: m.y + playerHeight(m) * 0.5, z: m.z };
      const dist = dist3(center, c);
      if (dist > radius) continue;
      if (!this.world.los({ x: c.x, y: c.y + 0.15, z: c.z }, center, (b) => b.mat !== 'invis' && b.mat !== 'glass')) {
        if (!this.world.los({ x: c.x, y: c.y + 0.15, z: c.z }, { x: m.x, y: m.y + 0.3, z: m.z }, (b) => b.mat !== 'invis')) continue;
      }
      const self = owner === Q;
      let amount = dist <= inner ? dmg : dmg * (1 - (dist - inner) / (radius - inner));
      if (self) amount = selfFlat || amount * selfMult;
      if (knock > 0 && (self || !owner || this.isEnemy(owner, Q))) {
        const dx = center.x - c.x, dy = center.y - c.y + 0.6, dz = center.z - c.z;
        const l = Math.hypot(dx, dy, dz) || 1;
        const f = knock * (1 - Math.min(1, dist / radius) * 0.5);
        m.vx += (dx / l) * f; m.vy = Math.max(m.vy, 0) + (dy / l) * f * 0.9 + 2; m.vz += (dz / l) * f;
        m.ground = false;
        m.slide = 0;
      }
      if (amount > 0) this.damage(Q, amount, owner || Q, { w: weapon, from: c, kind: 'explosion', head: false });
    }
    // chain claymores and explosive barrels
    for (const e of [...this.ents.values()]) {
      if (e.kind === 'clay' && dist3(e, c) < radius * 0.6) this.explodeClaymore(e, owner);
      else if (e.kind === 'xbarrel' && dist3({ x: e.x, y: e.y + 0.5, z: e.z }, c) < radius * 0.75) this.explodeBarrel(e, owner);
    }
  }

  stunBlast(e, owner) {
    const def = GADGETS.stun;
    this.emit({ k: 'flash', x: e.x, y: e.y, z: e.z });
    for (const Q of this.players.values()) {
      if (!Q.alive || !Q.sim) continue;
      const m = Q.sim.m;
      const eye = { x: m.x, y: m.y + eyeHeight(m), z: m.z };
      const dist = dist3(eye, e);
      if (dist > def.radius) continue;
      if (!this.world.los({ x: e.x, y: e.y + 0.2, z: e.z }, eye, (b) => b.mat !== 'invis' && b.mat !== 'glass')) continue;
      if (owner && owner !== Q && !this.isEnemy(owner, Q) && dist > 4) continue; // teammates only get stunned point-blank
      const vd = viewDir(Q.yaw, Q.pitch);
      const tx = (e.x - eye.x) / (dist || 1), ty = (e.y - eye.y) / (dist || 1), tz = (e.z - eye.z) / (dist || 1);
      const facing = vd.x * tx + vd.y * ty + vd.z * tz; // -1 .. 1
      const faceF = facing > 0.3 ? 1 : facing > -0.2 ? 0.55 : 0.22;
      const distF = 1 - (dist / def.radius) * 0.7;
      const blind = Math.max(0.4, def.maxBlind * faceF * distF);
      m.slowT = Math.max(m.slowT, def.slowTime);
      this.emit({ k: 'stun', amt: +blind.toFixed(2), x: e.x, y: e.y, z: e.z }, { to: Q.id });
    }
  }

  stepClaymore(e) {
    const def = GADGETS.claymore;
    if (!e.armed && this.time >= e.armAt) { e.armed = true; this.emit({ k: 'sfx', s: 'clayarm', x: e.x, y: e.y, z: e.z }); }
    if (!this.players.has(e.owner) && this.time - e.born > 2) return this.removeEnt(e);
    if (!e.armed) return;
    const fwd = viewDir(e.yaw, 0);
    for (const Q of this.players.values()) {
      if (!Q.alive || !Q.sim) continue;
      const owner = this.players.get(e.owner);
      if (owner === Q || (owner && !this.isEnemy(owner, Q))) continue;
      const m = Q.sim.m;
      const dx = m.x - e.x, dz = m.z - e.z;
      const d = Math.hypot(dx, dz);
      if (d > def.triggerRange || Math.abs(m.y - e.y) > 2) continue;
      const cos = (dx * fwd.x + dz * fwd.z) / (d || 1);
      if (cos < Math.cos(def.cone / 2) && d > 0.6) continue;
      if (!this.world.los({ x: e.x, y: e.y + 0.3, z: e.z }, { x: m.x, y: m.y + 0.5, z: m.z }, (b) => b.mat !== 'invis')) continue;
      return this.explodeClaymore(e, owner);
    }
  }

  explodeClaymore(e, by) {
    if (!this.ents.has(e.id)) return;
    this.removeEnt(e);
    const def = GADGETS.claymore;
    const owner = this.players.get(e.owner) || by || null;
    this.emit({ k: 'boom', x: e.x, y: e.y + 0.2, z: e.z, r: def.radius, w: 'claymore' });
    const fwd = viewDir(e.yaw, 0);
    for (const Q of this.players.values()) {
      if (!Q.alive || !Q.sim) continue;
      const m = Q.sim.m;
      const dx = m.x - e.x, dz = m.z - e.z;
      const d = Math.hypot(dx, dz);
      if (d > def.radius || Math.abs(m.y - e.y) > 2.5) continue;
      const cos = (dx * fwd.x + dz * fwd.z) / (d || 1);
      const inCone = cos >= Math.cos(def.cone / 2 + 0.25) || d < 1;
      if (!inCone) continue;
      if (!this.world.los({ x: e.x, y: e.y + 0.3, z: e.z }, { x: m.x, y: m.y + 0.8, z: m.z }, (b) => b.mat !== 'invis')) continue;
      const amount = def.damage * (1 - Math.max(0, d - 1.5) / (def.radius - 1.5) * 0.6);
      this.damage(Q, amount, owner || Q, { w: 'claymore', from: e, kind: 'explosion' });
    }
  }

  damageBarrier(e, amount) {
    e.hp -= amount;
    this.emit({ k: 'sfx', s: 'barrierhit', x: e.x, y: e.y + 1.1, z: e.z });
  }

  stepOrb(e) {
    if (this.time >= e.dieAt) return this.removeEnt(e);
    const owner = this.players.get(e.owner);
    for (const Q of this.players.values()) {
      if (!Q.alive || !Q.sim) continue;
      if (this.teamMode ? Q.team !== e.team : Q.id !== e.owner) continue;
      if (dist3(Q.sim.m, { x: e.x, y: e.y - 0.6, z: e.z }) > e.r) continue;
      if (Q.hp < Q.maxHp) {
        const before = Q.hp;
        Q.hp = Math.min(Q.maxHp, Q.hp + e.hps * DT);
        if (owner && owner !== Q) owner.stats.score += (Q.hp - before) * 0.05;
      }
    }
  }

  // ======================================================== events + snapshots
  /** opts: { to: playerId } | { except: playerId } | { team } */
  emit(ev, opts = null) {
    if (ev.k === 'shot' && ev.o) this.botSounds.push({ x: ev.o[0], y: ev.o[1], z: ev.o[2], id: ev.id, t: this.time, r: ev.sup ? 15 : 45 });
    else if (ev.k === 'whistle') this.botSounds.push({ x: ev.x, y: ev.y, z: ev.z, id: ev.id, t: this.time, r: 32 });
    if (opts) Object.assign(ev, { _to: opts.to, _ex: opts.except, _team: opts.team });
    this.events.push(ev);
  }

  sendScoreboard() {
    const rows = [...this.players.values()].filter((P) => !P.outOfMatch).map((P) => [
      P.id, P.stats.k, P.stats.d, P.stats.a, P.stats.score, P.member.bot ? -1 : Math.round((P.member.client?.rtt || 0) * 1000), P.member.connected ? 1 : 0, Math.round(P.stats.dmg),
    ]);
    this.room.broadcast({ t: 'sb', rows });
  }

  netPlayer(P, viewer) {
    if (!P.sim) return [P.id, 0, -100, 0, 0, 0, 0, 0, '', null];
    const m = P.sim.m;
    let f = 0;
    if (P.alive) f |= PF.ALIVE;
    if (m.crouch) f |= PF.CROUCH;
    if (m.ground) f |= PF.GROUND;
    if (P.sim.adsT > 0.5) f |= PF.ADS;
    if (P.protectT > 0) f |= PF.PROTECT;
    if (P.cloakT > 0) f |= PF.CLOAK;
    const ws = activeWeapon(P.sim);
    if (ws && ws.reloadT > 0) f |= PF.RELOAD;
    if (P.revealT > 0 && viewer && (P.revealTeam === viewer.team || P.revealBy === viewer.id) && this.isEnemy(viewer, P)) f |= PF.REVEALED;
    if (P.prop) f |= PF.PROP;
    if (P.extract) f |= PF.EXTRACT;
    if (m.grap) f |= PF.GRAPPLE;
    if (m.slide > 0) f |= PF.SLIDE;
    if (P.light) f |= PF.LIGHT;
    if (P.sim.gadget?.cooking) f |= PF.COOK;
    return [
      P.id, +m.x.toFixed(3), +m.y.toFixed(3), +m.z.toFixed(3), +P.yaw.toFixed(3), +P.pitch.toFixed(3), f,
      Math.ceil(P.hp), ws ? ws.id : '', P.prop ? [P.prop.type, +P.prop.rot.toFixed(2), P.prop.scale || 1] : null, P.team, m.grap ? [m.gx, m.gy, m.gz] : null,
    ];
  }

  netEnt(e) {
    const base = [e.id, e.kind, +e.x.toFixed(2), +e.y.toFixed(2), +e.z.toFixed(2)];
    switch (e.kind) {
      case 'barrier': return base.concat([e.axis, +(e.hp / e.maxHp).toFixed(2), e.team, e.owner]);
      case 'clay': return base.concat([+e.yaw.toFixed(2), e.armed ? 1 : 0, e.team, e.owner]);
      case 'smoke': return base.concat([+(this.time - e.born).toFixed(2), +(e.dieAt - e.born).toFixed(2), e.r]);
      case 'orb': return base.concat([e.team, +(e.dieAt - this.time).toFixed(2), e.r]);
      case 'pulse': return base.concat([e.team, e.r]);
      case 'door': return base.concat([e.i, e.open ? 1 : 0]);
      case 'xbarrel': return base;
      default:
        return this.mode.netEnt ? this.mode.netEnt(e, base) : base;
    }
  }

  sendSnapshots() {
    const ents = [];
    for (const e of this.ents.values()) ents.push(this.netEnt(e));
    const events = this.events;
    this.events = [];
    for (const P of this.players.values()) {
      const m = P.member;
      if (!m.connected || m.bot) continue;
      const evs = [];
      for (const ev of events) {
        if (ev._to !== undefined && ev._to !== P.id) continue;
        if (ev._ex !== undefined && ev._ex === P.id) continue;
        if (ev._team !== undefined && ev._team !== P.team) continue;
        const { _to, _ex, _team, ...clean } = ev;
        evs.push(clean);
      }
      const players = [];
      for (const Q of this.players.values()) if (!Q.outOfMatch) players.push(this.netPlayer(Q, P));
      const msg = {
        t: 's', k: this.tick, a: P.lastSeq,
        p: players, e: ents, ev: evs, m: this.mode.hud(P),
      };
      if (P.sim && P.alive) {
        const g = this.mode.gate(P);
        msg.me = { sim: P.sim, hp: Math.ceil(P.hp), max: P.maxHp, prot: +P.protectT.toFixed(2), coins: P.coins, cloak: +P.cloakT.toFixed(2), g: (g.frozen ? 1 : 0) | (g.canFire === false ? 0 : 2) | (g.canAbility === false ? 0 : 4) | (g.canGadget === false ? 0 : 8) };
      } else {
        msg.me = { dead: 1, respawn: P.respawnAt ? +(P.respawnAt - this.time).toFixed(1) : -1 };
      }
      m.client.send(msg);
    }
  }
}

function raySphere(o, d, c, r) {
  const ox = o.x - c.x, oy = o.y - (c.y + 0.15), oz = o.z - c.z;
  const b = ox * d.x + oy * d.y + oz * d.z;
  const cc = ox * ox + oy * oy + oz * oz - r * r;
  const h = b * b - cc;
  if (h < 0) return -1;
  const t = -b - Math.sqrt(h);
  return t >= 0 ? t : -1;
}

export { BTN };
