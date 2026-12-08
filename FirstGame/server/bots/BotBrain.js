// Server-side AI player. Each tick it produces the same input command a real client would send
// ({buttons, yaw, pitch, slot}), so bots obey exactly the same movement, weapon and mode rules.
import { BTN, TEAM, DT } from '../../shared/constants.js';
import { WEAPONS } from '../../shared/data/weapons.js';
import { activeWeapon } from '../../shared/sim/player.js';
import { recoilFor } from '../../shared/sim/weapons.js';
import { GADGETS, CHARGE_TIME, throwSpeedFor } from '../../shared/data/gadgets.js';
import { eyeHeight } from '../../shared/physics/movement.js';
import { PROPS } from '../../shared/data/props.js';
import { navFor, JUMP_UP } from './NavGraph.js';

// comp: how much of their own recoil they pull down; cps: max clicks per second with semi-autos;
// burstAt: beyond this range automatic weapons are fired in short bursts; jit: aim shake that never settles
export const DIFFICULTY = {
  easy: { react: 0.75, err: 0.15, settle: 1.6, turn: 4, cone: 5, head: 0.03, fov: 1.6, range: 32, strafe: 0.25, notice: 0.04, decoy: 0.25, ability: 0.2, comp: 0.2, cps: 2.5, burstAt: 7, jit: 0.04 },
  normal: { react: 0.5, err: 0.1, settle: 2.4, turn: 6, cone: 3.6, head: 0.08, fov: 1.9, range: 42, strafe: 0.5, notice: 0.08, decoy: 0.1, ability: 0.5, comp: 0.4, cps: 3.5, burstAt: 11, jit: 0.032 },
  hard: { react: 0.26, err: 0.05, settle: 4.5, turn: 12, cone: 2, head: 0.3, fov: 2.3, range: 70, strafe: 0.9, notice: 0.16, decoy: 0.02, ability: 1, comp: 0.8, cps: 6, burstAt: 20, jit: 0.01 },
};

const BOT_NAMES = ['Vex', 'Cinder', 'Moth', 'Rivet', 'Sable', 'Juno', 'Ozzy', 'Pike', 'Quill', 'Rune', 'Tamsin', 'Wren', 'Zed', 'Ember', 'Flint', 'Grit', 'Hex', 'Ivo', 'Koda', 'Lux'];
export function botName(taken) {
  const free = BOT_NAMES.filter((n) => !taken.has('BOT ' + n));
  const n = free.length ? free[Math.floor(Math.random() * free.length)] : 'Unit' + Math.floor(Math.random() * 99);
  return 'BOT ' + n;
}

const DEBUG = typeof process !== 'undefined' ? process.env.BOTDEBUG : null;
const seeFilter = (b) => b.mat !== 'invis' && b.mat !== 'glass';
const wrap = (a) => { while (a > Math.PI) a -= Math.PI * 2; while (a < -Math.PI) a += Math.PI * 2; return a; };
const clamp = (v, a, b) => (v < a ? a : v > b ? b : v);
const rand = (a, b) => a + Math.random() * (b - a);

export class BotBrain {
  constructor(match, P, difficulty = 'normal') {
    this.match = match;
    this.P = P;
    this.D = DIFFICULTY[difficulty] || DIFFICULTY.normal;
    this.nav = navFor(match.mapId);
    this.seq = 0;
    this.yaw = P.yaw || 0;
    this.pitch = 0;
    this.slot = 0;
    this.path = null;
    this.pathIdx = 0;
    this.goal = null;
    this.goalNode = null;
    this.repathAt = 0;
    this.target = null; // { Q, firstSeen, visible, lastSeen }
    this.lastKnown = null; // { x, y, z, t }
    this.errY = 0; this.errP = 0;
    this.rcP = 0; this.rcY = 0; this.lastShots = P.sim?.shotCount || 0; this.lastShotAt = 0; this.nextClick = 0;
    this.strafe = 1; this.strafeUntil = 0;
    this.fireHeld = false; this.burstUntil = 0; this.pauseUntil = 0;
    this.prevButtons = 0;
    this.stuckT = 0; this.lastPos = null; this.lastPosAt = 0;
    this.nextThink = 0;
    this.huntAt = 0;
    this.gadgetT = 0; this.gadgetHold = 0; this.gadgetAim = null;
    this.reloadPress = false;
    this.soundsRead = 0;
    this.lookAt = null;
    this.lookAround = 0;
    this.st = {}; // per-mode scratch
    this.wasAlive = false;
  }

  get time() { return this.match.time; }

  /** Builds this tick's command. */
  think() {
    const P = this.P;
    const cmd = { seq: ++this.seq, buttons: 0, yaw: this.yaw, pitch: this.pitch, slot: this.slot, rt: this.match.tick };
    if (!P.alive || !P.sim || P.outOfMatch) {
      this.wasAlive = false;
      this.path = null; this.target = null; this.goal = null;
      return cmd;
    }
    if (!this.wasAlive) { // fresh spawn
      this.wasAlive = true;
      this.yaw = P.yaw; this.pitch = 0;
      this.slot = 0;
      this.st.spawnT = this.time;
    }
    const m = P.sim.m;
    const gate = this.match.mode.gate(P);
    this.out = { move: null, buttons: 0, look: null, fire: false, ads: false, crouch: false, walk: false };

    // --- perception (10 Hz)
    if (this.time >= this.nextThink) {
      this.nextThink = this.time + 0.1;
      this.perceive(gate);
    }

    // --- mode objective decides where to go / what to do
    const modeId = this.match.modeId;
    if (modeId === 'range') this.doRange(gate);
    else if (modeId === 'hideseek') this.doHideSeek(gate);
    else if (modeId === 'prophunt') this.doPropHunt(gate);
    else if (modeId === 'relic') this.doRelic(gate);
    else this.doHunt(gate);

    // --- combat (aim/fire/abilities) when we have a target and may shoot
    if (this.target && gate.canFire !== false && P.sim.weapons.length) this.combat(gate);
    else this.handleWeaponIdle();

    // --- aim: smoothly turn toward the look point (unless the mode drives the view itself)
    if (!this.out.skipAim) this.updateAim();

    // --- movement buttons from the desired move direction
    let b = this.out.buttons;
    if (this.out.move && !gate.frozen) b |= this.moveButtons(this.out.move);
    if (this.out.crouch) b |= BTN.CROUCH;
    // sprint between fights (not while hunting a visible target, aiming or sneaking as a prop)
    else if (this.out.move && !this.target?.visible && !this.out.fire && !this.out.ads && !this.out.walk && !this.P.prop && !this.st.holdStill) b |= BTN.SPRINT;
    if (this.out.fire) b |= BTN.FIRE;
    if (this.out.ads) b |= BTN.ADS;
    b |= this.gadgetButtons(gate);
    // closed door in the way: tap E to open it (needs a release in between, like jump)
    if (this.out.move && !(b & BTN.INTERACT) && !(this.prevButtons & BTN.INTERACT)) {
      for (const e of this.match.ents.values()) {
        if (e.kind === 'door' && !e.open && Math.hypot(e.x - m.x, e.z - m.z) < 1.25 && Math.abs(e.y - m.y) < 1.5) { b |= BTN.INTERACT; break; }
      }
    }
    // jump needs a release in between
    if ((b & BTN.JUMP) && (this.prevButtons & BTN.JUMP)) b &= ~BTN.JUMP;
    this.prevButtons = b;

    this.trackStuck(m);
    if (DEBUG && P.char === DEBUG && this.seq % 60 === 0) this.debug(b);
    cmd.buttons = b;
    this.botRecoil();
    cmd.yaw = this.yaw + this.rcY;
    cmd.pitch = clamp(this.pitch + this.rcP, -1.5, 1.5);
    cmd.slot = this.slot;
    return cmd;
  }

  /** Bots feel the same recoil as players and only pull part of it down. */
  botRecoil() {
    const P = this.P, sim = P.sim;
    const n = (sim.shotCount || 0) - this.lastShots;
    this.lastShots = sim.shotCount || 0;
    const ws = activeWeapon(sim);
    if (n > 0 && ws) {
      const r = recoilFor(ws), w = WEAPONS[ws.id];
      const keep = 1 - this.D.comp;
      for (let i = 0; i < n; i++) {
        if (this.rcP < w.kickMax * 7) this.rcP += r.v * keep;
        this.rcY += (Math.random() * 2 - 1) * r.h * (0.6 + keep);
      }
      this.lastShotAt = this.time;
    } else if (this.time - this.lastShotAt > 0.12) {
      const k = Math.exp(-DT * 9);
      this.rcP *= k; this.rcY *= k;
    }
  }

  debug(b) {
    const P = this.P, m = P.sim.m, ws = activeWeapon(P.sim);
    const T = this.target;
    console.log(`[${this.time.toFixed(1)}] ${P.name} hp ${P.hp | 0} pos ${m.x.toFixed(1)},${m.y.toFixed(1)},${m.z.toFixed(1)} w ${ws?.id} ${ws?.ammo}/${ws?.reserve} rl ${(ws?.reloadT || 0).toFixed(1)} slot ${this.slot}`
      + (this.match.modeId === 'relic' ? ` coins ${P.coins} ex ${P.extract ? P.extract.t.toFixed(2) : '-'} relic ${this.st.relicDbg || '-'}` : '')
      + ` tgt ${T ? T.Q.name + (T.visible ? ' VIS' : ' hidden') + ' d' + Math.hypot(T.Q.sim.m.x - m.x, T.Q.sim.m.z - m.z).toFixed(1) : '-'} btn ${b} stuck ${this.stuckT.toFixed(1)} path ${this.path ? this.pathIdx + '/' + this.path.length : '-'}`);
  }

  // ================================================================ perception
  eye(Q) {
    const m = Q.sim.m;
    return { x: m.x, y: m.y + eyeHeight(m), z: m.z };
  }

  aimPoint(Q, head) {
    const m = Q.sim.m;
    if (Q.prop) return { x: m.x, y: m.y + m.sh * 0.5, z: m.z };
    const top = m.crouch ? 1.5 : 1.95;
    return { x: m.x, y: m.y + (head ? top - 0.2 : top * 0.6), z: m.z };
  }

  smokeBlocks(a, b) {
    for (const e of this.match.ents.values()) {
      if (e.kind !== 'smoke') continue;
      const age = this.time - e.born;
      if (age < 0.8) continue;
      const r = (e.r || 4.5) * 0.85;
      const dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
      const L2 = dx * dx + dy * dy + dz * dz;
      let t = ((e.x - a.x) * dx + (e.y + 1 - a.y) * dy + (e.z - a.z) * dz) / (L2 || 1);
      t = clamp(t, 0, 1);
      const px = a.x + dx * t - e.x, py = a.y + dy * t - (e.y + 1), pz = a.z + dz * t - e.z;
      if (px * px + py * py + pz * pz < r * r) return true;
    }
    return false;
  }

  /** Can this bot see player Q right now? */
  canSee(Q, wide = false) {
    const P = this.P;
    if (!Q.alive || !Q.sim || Q.outOfMatch) return false;
    const me = this.eye(P);
    const tp = this.aimPoint(Q, false);
    const dx = tp.x - me.x, dy = tp.y - me.y, dz = tp.z - me.z;
    const dist = Math.hypot(dx, dy, dz);
    // Echo's pulse reveal works through walls for the whole team
    if (Q.revealT > 0 && (Q.revealTeam === P.team || Q.revealBy === P.id)) return dist < 60;
    let range = this.D.range;
    if (this.match.mapId === 'manor') range = Math.min(range, P.light ? 30 : 16); // it's dark in there
    if (dist > range) return false;
    if (Q.cloakT > 0 && dist > (Math.hypot(Q.sim.m.vx, Q.sim.m.vz) > 1 ? 9 : 4)) return false;
    if (!wide && dist > 2.5) {
      const fyaw = Math.atan2(-dx, -dz);
      if (Math.abs(wrap(fyaw - this.yaw)) > this.D.fov / 2) return false;
    }
    if (this.smokeBlocks(me, tp)) return false;
    const w = this.match.world;
    if (w.los(me, tp, seeFilter)) return true;
    const head = this.aimPoint(Q, true);
    return w.los(me, head, seeFilter);
  }

  enemies() {
    const out = [];
    for (const Q of this.match.players.values()) {
      if (Q === this.P || !Q.alive || Q.outOfMatch || !Q.sim) continue;
      if (!this.match.isEnemy(this.P, Q)) continue;
      out.push(Q);
    }
    return out;
  }

  /** Is Q someone this bot is allowed to shoot at in the current mode? */
  hostile(Q) {
    const modeId = this.match.modeId;
    if (modeId === 'range') return false;
    if (modeId === 'hideseek') return this.P.role === 'seeker' && Q.role === 'hider';
    if (modeId === 'prophunt') return this.P.role === 'hunter' && Q.role === 'prop';
    return true;
  }

  perceive(gate) {
    const P = this.P;
    // hearing: gunfire, whistles, explosions
    const sounds = this.match.botSounds || [];
    for (const s of sounds) {
      if (s.t <= this.soundsRead || s.id === P.id) continue;
      const Q = this.match.players.get(s.id);
      if (Q && !this.match.isEnemy(P, Q)) continue;
      const d = Math.hypot(s.x - P.sim.m.x, s.z - P.sim.m.z);
      if (d < s.r) this.hear(s);
    }
    this.soundsRead = this.time;

    // got shot: we know roughly where from
    if (P.lastHurtAt && this.time - P.lastHurtAt < 0.15) {
      const A = this.match.players.get(P.lastHurtBy);
      if (A && A !== P && A.sim && this.hostile(A)) {
        this.lastKnown = { x: A.sim.m.x, y: A.sim.m.y, z: A.sim.m.z, t: this.time };
        if (!this.target) this.lookAt = { ...this.lastKnown, y: this.lastKnown.y + 1.4 };
      }
    }

    // vision
    let best = null, bestScore = Infinity;
    for (const Q of this.enemies()) {
      if (!this.hostile(Q)) continue;
      if (this.match.modeId === 'prophunt' && !this.propSuspect(Q)) continue;
      const cur = this.target && this.target.Q === Q;
      if (!this.canSee(Q, cur)) continue;
      const d = Math.hypot(Q.sim.m.x - P.sim.m.x, Q.sim.m.z - P.sim.m.z);
      const score = d - (cur ? 6 : 0) + (Q.protectT > 0 ? 20 : 0);
      if (score < bestScore) { bestScore = score; best = Q; }
    }
    if (best) {
      if (!this.target || this.target.Q !== best) {
        const d = Math.hypot(best.sim.m.x - P.sim.m.x, best.sim.m.z - P.sim.m.z);
        this.target = { Q: best, firstSeen: this.time, visible: true, lastSeen: this.time, head: Math.random() < this.D.head };
        const errK = 1 + Math.min(1.5, d / 30);
        this.errY = rand(-1, 1) * this.D.err * errK;
        this.errP = rand(-0.6, 0.6) * this.D.err * errK;
      } else {
        this.target.visible = true;
        this.target.lastSeen = this.time;
      }
      const m = best.sim.m;
      this.lastKnown = { x: m.x, y: m.y, z: m.z, t: this.time };
    } else if (this.target) {
      this.target.visible = false;
      if (!this.target.Q.alive || this.time - this.target.lastSeen > 1.2) this.target = null;
    }
  }

  hear(s) {
    if (this.target?.visible) return;
    this.lastKnown = { x: s.x, y: s.y, z: s.z, t: this.time, heard: true };
    if (!this.target) this.lookAt = { x: s.x, y: s.y + 1, z: s.z };
  }

  // ================================================================ movement
  /** Sets this tick's move direction along a path to goal (x,y,z). Returns true when arrived. */
  goTo(goal, arrive = 0.7) {
    const P = this.P, m = P.sim.m;
    if (!goal) return true;
    const dHere = Math.hypot(goal.x - m.x, goal.z - m.z);
    if (dHere < arrive && Math.abs(goal.y - m.y) < 1.2) { this.path = null; return true; }
    const moved = !this.goal || Math.hypot(goal.x - this.goal.x, goal.y - this.goal.y, goal.z - this.goal.z) > 1.5;
    if (moved) this.goal = { x: goal.x, y: goal.y, z: goal.z };
    if (moved) this.goalDirty = true;
    // path searches are rate limited per bot and budgeted per tick across all bots
    const want = this.goalDirty || !this.path || this.time >= this.repathAt;
    if (want && this.time >= (this.nextPathAt || 0) && this.match.pathBudget > 0) {
      this.match.pathBudget--;
      this.nextPathAt = this.time + 0.6;
      this.goalDirty = false;
      goal = this.goal;
      const a = this.nav.nearest(m);
      const b = this.nav.nearest(goal, 6);
      this.path = a && b ? this.nav.path(a, b) : null;
      this.pathIdx = 0;
      this.repathAt = this.time + (moved ? 2.5 : 4);
      if (!this.path) this.repathAt = this.time + 2;
    }
    if (!this.path) {
      // no route (yet): walk straight at it
      this.out.move = { x: goal.x - m.x, z: goal.z - m.z };
      return false;
    }
    const path = this.path;
    // advance waypoints
    while (this.pathIdx < path.length) {
      const wp = path[this.pathIdx];
      const hd = Math.hypot(wp.x - m.x, wp.z - m.z);
      if (hd < 0.45 && m.y > wp.y - 0.5) this.pathIdx++;
      else break;
    }
    // skip ahead along straight, level runs (grid paths zig-zag)
    if (this.seq % 4 === 0) {
      for (let k = Math.min(path.length - 1, this.pathIdx + 8); k > this.pathIdx; k--) {
        const wp = path[k];
        if (Math.abs(wp.y - m.y) > 0.3) continue;
        let flat = true;
        for (let q = this.pathIdx; q <= k; q++) if (Math.abs(path[q].y - m.y) > 0.3) { flat = false; break; }
        if (!flat) continue;
        const w = this.match.world;
        const y = m.y + 0.6;
        if (w.los({ x: m.x, y, z: m.z }, { x: wp.x, y: wp.y + 0.6, z: wp.z }) && w.los({ x: m.x, y: y + 0.9, z: m.z }, { x: wp.x, y: wp.y + 1.5, z: wp.z })) {
          this.pathIdx = k;
          break;
        }
      }
    }
    if (this.pathIdx >= path.length) {
      this.out.move = { x: goal.x - m.x, z: goal.z - m.z };
      return dHere < arrive * 2;
    }
    const wp = path[this.pathIdx];
    this.out.move = { x: wp.x - m.x, z: wp.z - m.z };
    const rise = wp.y - m.y;
    if (m.onLadder) {
      // facing doesn't matter on a ladder: forward climbs
      this.out.move = { x: wp.x - m.x || -Math.sin(this.yaw) * 0.01, z: wp.z - m.z || -Math.cos(this.yaw) * 0.01 };
      this.out.forceForward = rise > 0.2;
    } else if (rise > JUMP_UP && m.ground && Math.hypot(wp.x - m.x, wp.z - m.z) < 1.3) {
      this.out.buttons |= BTN.JUMP;
    }
    return false;
  }

  moveButtons(dir) {
    const L = Math.hypot(dir.x, dir.z);
    if (L < 0.05 && !this.out.forceForward) return 0;
    const dx = dir.x / (L || 1), dz = dir.z / (L || 1);
    const sy = Math.sin(this.yaw), cy = Math.cos(this.yaw);
    const f = dx * -sy + dz * -cy; // forward = (-sin, -cos)
    const r = dx * cy + dz * -sy; // right = (cos, -sin)
    let b = 0;
    if (f > 0.38 || this.out.forceForward) b |= BTN.FWD;
    else if (f < -0.38) b |= BTN.BACK;
    if (r > 0.38) b |= BTN.RIGHT;
    else if (r < -0.38) b |= BTN.LEFT;
    this.out.forceForward = false;
    return b;
  }

  trackStuck(m) {
    if (!this.lastPos || this.time - this.lastPosAt > 0.6) {
      const wantMove = !!this.out.move && Math.hypot(this.out.move.x, this.out.move.z) > 0.3;
      if (this.lastPos && wantMove) {
        const d = Math.hypot(m.x - this.lastPos.x, m.z - this.lastPos.z);
        if (d < 0.25) this.stuckT += this.time - this.lastPosAt;
        else this.stuckT = 0;
      } else this.stuckT = 0;
      this.lastPos = { x: m.x, z: m.z };
      this.lastPosAt = this.time;
    }
    if (this.stuckT > 0.6) this.stuckJump = true;
    if (this.stuckT > 2.2) {
      // give up on this route for now: drop the path and pick a detour
      this.stuckT = 0;
      this.path = null;
      this.repathAt = 0;
      this.st.detour = this.nav.nearest({ x: m.x + rand(-6, 6), y: m.y, z: m.z + rand(-6, 6) }, 8);
      this.st.detourUntil = this.time + 1.5;
    }
  }

  /** Wander to random places on the map. */
  roam(filter) {
    const m = this.P.sim.m;
    if (!this.st.roam || this.time > this.st.roamUntil || Math.hypot(this.st.roam.x - m.x, this.st.roam.z - m.z) < 1.5) {
      this.st.roam = this.nav.randomNode(filter);
      this.st.roamUntil = this.time + 25;
    }
    this.goTo(this.st.roam);
  }

  /** Pre-move hook: detours and stuck-jumps override the objective briefly. */
  steer(goal, arrive) {
    if (this.st.detour && this.time < this.st.detourUntil) {
      this.goTo(this.st.detour, 0.8);
      this.applyStuckJump();
      return false;
    }
    const r = this.goTo(goal, arrive);
    this.applyStuckJump();
    return r;
  }

  applyStuckJump() {
    if (this.stuckJump) {
      this.stuckJump = false;
      this.out.buttons |= BTN.JUMP;
    }
  }

  // ================================================================ aiming & combat
  updateAim() {
    const P = this.P;
    const me = this.eye(P);
    let tYaw = this.yaw, tPitch = this.pitch;
    let turn = this.D.turn;
    if (this.target && this.target.Q.alive && this.target.Q.sim && (this.target.visible || this.time - this.target.lastSeen < 0.5)) {
      const tp = this.aimPoint(this.target.Q, this.target.head);
      // lead a little for moving targets
      const q = this.target.Q.sim.m;
      const dist = Math.hypot(tp.x - me.x, tp.z - me.z);
      const lead = Math.min(0.15, dist / 300);
      tp.x += q.vx * lead; tp.z += q.vz * lead;
      tYaw = Math.atan2(-(tp.x - me.x), -(tp.z - me.z));
      tPitch = Math.atan2(tp.y - me.y, Math.hypot(tp.x - me.x, tp.z - me.z));
      // human-ish error that settles while tracking, plus a little wobble
      const k = Math.exp(-this.D.settle * DT);
      this.errY *= k; this.errP *= k;
      const wob = this.D.jit;
      tYaw += this.errY + (Math.sin(this.time * 4.3 + P.id) * 0.6 + Math.sin(this.time * 9.7 + P.id * 3) * 0.4) * wob;
      tPitch += this.errP + (Math.sin(this.time * 3.7 + P.id * 2) * 0.6 + Math.sin(this.time * 8.9 + P.id) * 0.4) * wob * 0.7;
    } else if (this.out.look) {
      const l = this.out.look;
      tYaw = Math.atan2(-(l.x - me.x), -(l.z - me.z));
      tPitch = Math.atan2(l.y - me.y, Math.hypot(l.x - me.x, l.z - me.z));
      turn *= 0.7;
    } else if (this.lookAt && this.time - (this.lastKnown?.t || 0) < 3) {
      const l = this.lookAt;
      tYaw = Math.atan2(-(l.x - me.x), -(l.z - me.z));
      tPitch = clamp(Math.atan2(l.y - me.y, Math.hypot(l.x - me.x, l.z - me.z)), -0.5, 0.5);
      turn *= 0.8;
    } else if (this.out.move && Math.hypot(this.out.move.x, this.out.move.z) > 0.2) {
      tYaw = Math.atan2(-this.out.move.x, -this.out.move.z);
      tPitch = 0;
      turn *= 0.6;
    } else {
      // idle: glance around now and then
      if (this.time > this.lookAround) {
        this.lookAround = this.time + rand(1.5, 4);
        this.st.idleYaw = this.yaw + rand(-1.4, 1.4);
      }
      if (this.st.idleYaw !== undefined) tYaw = this.st.idleYaw;
      tPitch = 0;
      turn *= 0.35;
    }
    const dy = wrap(tYaw - this.yaw), dp = tPitch - this.pitch;
    const maxStep = turn * DT;
    // proportional approach with a turn-rate cap: snappy for small corrections, limited for flicks
    this.yaw = wrap(this.yaw + clamp(dy * 0.45, -maxStep, maxStep));
    this.pitch = clamp(this.pitch + clamp(dp * 0.45, -maxStep, maxStep), -1.5, 1.5);
  }

  /** Angle between where we're looking and where the target actually is. */
  aimError(tp) {
    const me = this.eye(this.P);
    const yaw = Math.atan2(-(tp.x - me.x), -(tp.z - me.z));
    const pitch = Math.atan2(tp.y - me.y, Math.hypot(tp.x - me.x, tp.z - me.z));
    return Math.hypot(wrap(yaw - this.yaw), pitch - this.pitch);
  }

  combat(gate) {
    const P = this.P, T = this.target, Q = T.Q;
    const m = P.sim.m, q = Q.sim.m;
    const dist = Math.hypot(q.x - m.x, q.y - m.y, q.z - m.z);
    this.pickWeapon(dist);
    const ws = activeWeapon(P.sim);
    if (!ws) return;
    const w = WEAPONS[ws.id];

    // --- positioning: keep a comfortable range, strafe while shooting
    if (this.match.modeId !== 'range' && !this.st.holdStill && !this.out.keepMove) {
      const shotgun = w.pellets > 1;
      const want = w.fire === 'melee' ? 1.2 : shotgun ? 4.5 : w.fire === 'bolt' ? 28 : (w.falloff?.[0] || 25) * 0.55;
      const rushAt = shotgun || w.fire === 'melee' ? want + 1.5 : want + 6;
      const toQ = { x: q.x - m.x, z: q.z - m.z };
      const side = { x: -toQ.z * this.strafe, z: toQ.x * this.strafe };
      const sl = Math.hypot(side.x, side.z) || 1;
      if (!T.visible) {
        this.steer({ x: q.x, y: q.y, z: q.z }, 1.5);
      } else if (dist > rushAt) {
        if (Math.abs(q.y - m.y) < 1.2) { this.out.move = { x: toQ.x, z: toQ.z }; this.applyStuckJump(); }
        else this.steer({ x: q.x, y: q.y, z: q.z }, want);
        if (this.out.move && Math.random() < this.D.strafe) {
          this.out.move.x += side.x / sl * 0.6; this.out.move.z += side.z / sl * 0.6;
        }
      } else {
        let mx = 0, mz = 0;
        if (dist < want - 4 && w.pellets <= 1 && w.fire !== 'melee') { mx -= toQ.x; mz -= toQ.z; }
        if (Math.random() < this.D.strafe) { mx += side.x / sl * 1.5; mz += side.z / sl * 1.5; }
        this.out.move = { x: mx, z: mz };
      }
      if (this.time > this.strafeUntil) {
        this.strafeUntil = this.time + rand(0.35, 1.1);
        this.strafe = Math.random() < 0.5 ? -1 : 1;
        // hard bots like to crouch-peek
        this.st.crouchPeek = Math.random() < this.D.strafe * 0.25 && w.pellets <= 1;
      }
      if (this.st.crouchPeek && T.visible) this.out.crouch = true;
    }

    // --- reload when empty
    if (ws.ammo <= 0 && WEAPONS[ws.id].mag > 0) {
      this.pressReload(ws);
      return;
    }
    if (!T.visible) return;
    if (this.time - T.firstSeen > this.D.react) this.useAbilityInFight(dist, w);
    // aim down sights at range (not shotguns/knife)
    if (w.pellets <= 1 && w.fire !== 'melee' && (dist > 11 || w.fire === 'bolt')) this.out.ads = true;

    // --- trigger
    if (this.time - T.firstSeen < this.D.react) return;
    if (gate.canFire === false) return;
    const tp = this.aimPoint(Q, T.head);
    const size = Q.prop ? Math.max(0.25, Q.sim.m.hw) : 0.32;
    const cone = Math.atan2(size, Math.max(1, dist)) * this.D.cone + 0.004;
    const onTarget = this.aimError(tp) < cone;
    if (w.fire === 'melee' && dist > 2.2) return;
    // don't waste shotgun shells beyond their effective range
    if (w.pellets > 1 && w.falloff && dist > w.falloff[0] + (w.falloff[1] - w.falloff[0]) * 0.55) return;
    if (w.fire === 'bolt' && P.sim.adsT < 0.9) return;
    if (!onTarget) { this.fireHeld = false; return; }
    if (w.fire === 'auto') {
      // tap/burst at range, spray up close
      if (dist > this.D.burstAt) {
        if (this.time < this.pauseUntil) return;
        if (!this.fireHeld) this.burstUntil = this.time + rand(0.18, 0.4);
        if (this.time > this.burstUntil) { this.pauseUntil = this.time + rand(0.15, 0.3); this.fireHeld = false; return; }
      }
      this.fireHeld = true;
      this.out.fire = true;
    } else {
      // semi / burst / pump / bolt / melee: click at a human pace
      if (this.fireHeld) { this.fireHeld = false; return; }
      if (this.time < this.nextClick) return;
      this.nextClick = this.time + (1 / this.D.cps) * rand(0.85, 1.25);
      this.fireHeld = true;
      this.out.fire = true;
    }
  }

  pickWeapon(dist) {
    const sim = this.P.sim;
    const ammoOf = (ws) => ws ? ws.ammo + (ws.reserve || 0) + (WEAPONS[ws.id].mag <= 0 || WEAPONS[ws.id].infinite ? 999 : 0) : 0;
    const prim = sim.weapons[0], sec = sim.weapons[1];
    let want = 0;
    if (prim && ammoOf(prim) <= 0) want = sec && ammoOf(sec) > 0 ? 1 : 2;
    // switching beats reloading in a close fight
    else if (prim && prim.ammo <= 0 && prim.reloadT > 0 && dist < 10 && sec && sec.ammo > 0) want = 1;
    if (!sim.weapons[want]) want = 0;
    this.slot = want;
  }

  pressReload(ws) {
    if (ws.reloadT > 0) return;
    this.reloadPress = !this.reloadPress;
    if (this.reloadPress) this.out.buttons |= BTN.RELOAD;
  }

  handleWeaponIdle() {
    const sim = this.P.sim;
    this.fireHeld = false;
    if (!sim.weapons.length) return;
    if (this.slot !== 0 && sim.weapons[0] && sim.weapons[0].ammo + (sim.weapons[0].reserve || 0) > 0) this.slot = 0;
    const ws = activeWeapon(sim);
    if (!ws) return;
    const w = WEAPONS[ws.id];
    if (w.mag > 0 && !w.infinite && ws.ammo < w.mag * 0.55 && ws.reserve > 0 && (!this.lastKnown || this.time - this.lastKnown.t > 1.5)) this.pressReload(ws);
  }

  // ================================================================ abilities & gadgets
  abilityReady() {
    const ab = this.P.sim.ab;
    return ab.id && ab.charges > 0 && this.match.mode.gate(this.P).canAbility !== false;
  }

  pressAbility() {
    if (this.st.abilityAt && this.time - this.st.abilityAt < 0.6) return;
    this.st.abilityAt = this.time;
    this.out.buttons |= BTN.ABILITY;
  }

  /** Per-second chance, scaled by difficulty. */
  chance(perSec) { return Math.random() < perSec * DT * this.D.ability; }

  useAbilityInFight(dist, w) {
    if (!this.abilityReady()) return;
    const P = this.P, id = P.sim.ab.id;
    const hpFrac = P.hp / P.maxHp;
    const closeGap = w.pellets > 1 && dist > 6 && dist < 16;
    if (id === 'dash' && ((closeGap && this.chance(1.5)) || (dist < 10 && this.chance(0.8)) || (hpFrac < 0.35 && this.chance(1.5)))) {
      this.out.move = hpFrac < 0.35 ? { x: P.sim.m.x - this.target.Q.sim.m.x, z: P.sim.m.z - this.target.Q.sim.m.z } : this.out.move;
      this.pressAbility();
    } else if (id === 'barrier' && dist > 7 && hpFrac < 0.75 && this.chance(0.6)) this.pressAbility();
    else if (id === 'mend' && hpFrac < 0.6 && this.chance(1.2)) this.pressAbility();
    else if (id === 'slug' && dist > 6 && dist < 32 && this.chance(0.5)) this.pressAbility();
  }

  /** Abilities that make sense outside a fight. */
  useAbilityRoaming() {
    if (!this.abilityReady() || this.target) return;
    const P = this.P, id = P.sim.ab.id;
    if (id === 'mend' && P.hp < P.maxHp * 0.7 && this.chance(1)) this.pressAbility();
    else if (id === 'pulse' && this.lastKnown && this.time - this.lastKnown.t < 6 && this.chance(0.4)) {
      this.out.look = { x: this.lastKnown.x, y: this.lastKnown.y + 3, z: this.lastKnown.z };
      this.pressAbility();
    } else if (id === 'cloak' && this.lastKnown && this.time - this.lastKnown.t < 8 && this.chance(0.2)) this.pressAbility();
  }

  gadgetButtons(gate) {
    const P = this.P, g = P.sim.gadget;
    if (!g || gate.canGadget === false) return 0;
    if (g.cooking) {
      // keep holding until our planned cook time, aiming up a little for the arc
      if (this.gadgetAim) { this.yaw = this.gadgetAim.yaw; this.pitch = this.gadgetAim.pitch; }
      if (g.cook < this.gadgetHold) return BTN.GADGET;
      this.gadgetAim = null;
      return 0;
    }
    if (g.count <= 0 || this.time < this.gadgetT) return 0;
    const T = this.target;
    const me = P.sim.m;
    let go = false, aim = null;
    if ((g.id === 'grenade' || g.id === 'stun') && T && T.visible) {
      const q = T.Q.sim.m;
      const d = Math.hypot(q.x - me.x, q.z - me.z);
      if (d > 7 && d < 24 && this.chance(0.25)) {
        go = true;
        const yaw = Math.atan2(-(q.x - me.x), -(q.z - me.z));
        const pitch = 0.32;
        aim = { yaw, pitch };
        // pick how long to hold so the throw lands near the target (flat-ground estimate)
        let best = CHARGE_TIME, be = Infinity;
        for (let k = 0; k <= 20; k++) {
          const hold = (k / 20) * CHARGE_TIME;
          const sp = throwSpeedFor(GADGETS[g.id], hold);
          const vx = Math.cos(pitch) * sp, vy = Math.sin(pitch) * sp + 2.5;
          const range = vx * (vy + Math.sqrt(vy * vy + 2 * 21 * 1.5)) / 21;
          const err = Math.abs(range * 0.85 - d); // bounces/rolls a bit further
          if (err < be) { be = err; best = hold; }
        }
        this.gadgetHold = Math.max(best, g.id === 'grenade' ? rand(0.3, 0.9) : 0.05) * rand(0.9, 1.1);
      }
    } else if (g.id === 'smoke' && T && P.hp < P.maxHp * 0.45 && this.chance(0.8)) {
      go = true; aim = { yaw: this.yaw, pitch: -1.2 }; this.gadgetHold = 0.1;
    } else if (g.id === 'claymore' && !T && this.out.move && this.chance(0.03)) {
      go = true; aim = { yaw: this.yaw + Math.PI, pitch: -0.7 }; this.gadgetHold = 0.05;
    }
    if (!go) return 0;
    this.gadgetT = this.time + rand(6, 14);
    this.gadgetAim = aim;
    this.yaw = aim.yaw; this.pitch = aim.pitch;
    return BTN.GADGET;
  }

  // ================================================================ modes
  /** Showdown / FFA: find and fight enemies. */
  doHunt(gate) {
    if (gate.frozen) { this.out.move = null; return; }
    const P = this.P;
    if (this.target?.visible) return; // combat() handles movement
    this.useAbilityRoaming();
    const lk = this.lastKnown;
    if (lk && this.time - lk.t < 7) {
      if (this.steer(lk, 1.5)) this.lastKnown = null;
      return;
    }
    // no info: head toward where the fighting probably is (a blurred real position) or roam
    if (this.time > this.huntAt || !this.st.huntGoal) {
      this.huntAt = this.time + rand(4, 8);
      const foes = this.enemies().filter((Q) => this.hostile(Q));
      if (foes.length && Math.random() < 0.35 + this.D.strafe * 0.4) {
        const Q = foes[Math.floor(Math.random() * foes.length)];
        const blur = 14 - this.D.strafe * 6;
        this.st.huntGoal = this.nav.nearest({ x: Q.sim.m.x + rand(-blur, blur), y: Q.sim.m.y, z: Q.sim.m.z + rand(-blur, blur) }, 10) || this.nav.randomNode();
      } else this.st.huntGoal = this.nav.randomNode();
    }
    if (this.steer(this.st.huntGoal, 1.5)) this.huntAt = 0;
    if (this.match.teamMode) this.spreadFromTeam();
    void P;
  }

  /** Small push away from teammates so squads don't walk single file inside each other. */
  spreadFromTeam() {
    const P = this.P, m = P.sim.m;
    if (!this.out.move) return;
    for (const Q of this.match.players.values()) {
      if (Q === P || !Q.alive || !Q.sim || this.match.isEnemy(P, Q)) continue;
      const dx = m.x - Q.sim.m.x, dz = m.z - Q.sim.m.z;
      const d = Math.hypot(dx, dz);
      if (d < 1.6 && d > 0.01) { this.out.move.x += dx / d * 0.8; this.out.move.z += dz / d * 0.8; }
    }
  }

  doRelic(gate) {
    if (gate.frozen) return;
    const P = this.P, m = P.sim.m, mode = this.match.mode;
    const mine = mode.teamCoins(P.team), theirs = mode.teamCoins(P.team === TEAM.A ? TEAM.B : TEAM.A);
    // carriers on a winning team play it safe
    const safe = P.coins >= 2 && mine >= 6 && mine > theirs;
    // keep extracting if we're nearly done, even under fire
    if (P.extract && P.extract.t > 0.75) { this.out.buttons |= BTN.INTERACT; this.out.move = null; this.st.holdStill = true; return; }
    this.st.holdStill = false;
    // close fights take priority; far-away enemies get shot at on the way, not chased
    const hurt = P.lastHurtAt && this.time - P.lastHurtAt < 1.5;
    if (this.target?.visible) {
      const td = Math.hypot(this.target.Q.sim.m.x - m.x, this.target.Q.sim.m.z - m.z);
      if (td < 18 || (hurt && td < 30)) return;
      this.out.keepMove = true;
    }
    this.useAbilityRoaming();
    if (safe) {
      const home = mode.spawnList(P)[0];
      if (this.steer(home, 2.5)) this.out.move = null;
      return;
    }
    let best = null, bd = Infinity;
    for (const e of this.match.ents.values()) {
      if (e.kind !== 'vault' && e.kind !== 'relic') continue;
      const d = Math.hypot(e.x - m.x, e.y - m.y, e.z - m.z) + (e.kind === 'vault' ? 4 : 0);
      if (d < bd) { bd = d; best = e; }
    }
    if (!best) { this.doHunt(gate); return; }
    const hd = Math.hypot(best.x - m.x, best.z - m.z);
    if (DEBUG) this.st.relicDbg = `${best.kind}@${best.x.toFixed(1)},${best.y.toFixed(1)},${best.z.toFixed(1)} hd${hd.toFixed(1)}`;
    if (hd < 1.15 && Math.abs(best.y - m.y) < 1.2) {
      // in reach: stand still and hold E
      this.out.move = null;
      this.out.look = { x: best.x, y: best.y + 0.3, z: best.z };
      if (Math.hypot(m.vx, m.vz) < 1.4) this.out.buttons |= BTN.INTERACT;
      this.st.holdStill = true;
      return;
    }
    this.steer({ x: best.x, y: best.y, z: best.z }, 0.9);
  }

  doRange(gate) {
    const P = this.P, mode = this.match.mode;
    this.out.move = null;
    this.st.holdStill = true;
    // the range drives the view itself: between targets, drift back to the middle of the wall
    this.out.skipAim = true;
    this.target = null;
    const me = this.eye(P);
    const settle = () => {
      const step = this.D.turn * 0.3 * DT;
      const wall = Math.atan2(-(0 - me.x), -(-21 - me.z));
      this.yaw = wrap(this.yaw + clamp(wrap(wall - this.yaw) * 0.1, -step, step));
      this.pitch += clamp((0.12 - this.pitch) * 0.1, -step, step);
    };
    if (mode.phase !== 'live' || gate.canFire === false) { settle(); return; }
    // keep the current target while it's alive, else pick the closest to the crosshair
    let t = this.st.rangeT && this.match.ents.get(this.st.rangeT.id) === this.st.rangeT && this.st.rangeT.state === 0 ? this.st.rangeT : null;
    if (!t) {
      let best = null, be = Infinity;
      for (const e of this.match.ents.values()) {
        if (e.kind !== 'target' || e.state !== 0) continue;
        if (e.tk === 2 && Math.random() > this.D.decoy) continue; // most bots skip red decoys
        const claimed = e.botBy && e.botBy !== P.id && this.time - e.botAt < 1.5;
        const err = this.aimError(e) + (e.tk === 1 ? -0.2 : 0) + (claimed ? 4 : 0);
        if (err < be) { be = err; best = e; }
      }
      if (best) {
        t = best;
        best.botBy = P.id; best.botAt = this.time;
        this.st.rangeT = best;
        this.st.rangeSeen = this.time;
        this.st.rangeReact = this.D.react * rand(0.75, 1.35);
        this.errY = rand(-1, 1) * this.D.err * 0.7;
        this.errP = rand(-1, 1) * this.D.err * 0.5;
      } else this.st.rangeT = null;
    }
    if (!t) { settle(); return; }
    if (t.botBy === P.id) t.botAt = this.time;
    const k = Math.exp(-this.D.settle * 1.3 * DT);
    this.errY *= k; this.errP *= k;
    const yaw = Math.atan2(-(t.x - me.x), -(t.z - me.z)) + this.errY;
    const pitch = Math.atan2(t.y - me.y, Math.hypot(t.x - me.x, t.z - me.z)) + this.errP;
    const maxStep = this.D.turn * 0.8 * DT;
    this.yaw = wrap(this.yaw + clamp(wrap(yaw - this.yaw) * 0.4, -maxStep, maxStep));
    this.pitch = clamp(this.pitch + clamp((pitch - this.pitch) * 0.4, -maxStep, maxStep), -1.4, 1.4);
    this.out.look = null;
    const dist = Math.hypot(t.x - me.x, t.y - me.y, t.z - me.z);
    const cone = Math.atan2(t.size * 0.75, dist) * Math.min(1.4, this.D.cone);
    if (DEBUG && P.char === DEBUG && this.seq % 30 === 0) console.log(`[${this.time.toFixed(1)}] ${P.name} at ${P.sim.m.x.toFixed(1)},${P.sim.m.z.toFixed(1)} tgt ${t.id}@${t.x.toFixed(1)},${t.y.toFixed(1)},${t.z.toFixed(1)} err ${this.aimError(t).toFixed(3)} cone ${cone.toFixed(3)} react ${(this.time - this.st.rangeSeen).toFixed(2)} yaw ${this.yaw.toFixed(2)} pitch ${this.pitch.toFixed(2)}`);
    if (this.time - this.st.rangeSeen > this.st.rangeReact && this.aimError(t) < cone) {
      this.st.rf = !this.st.rf; // semi-auto: click, release, click
      this.out.fire = this.st.rf;
    }
  }

  doHideSeek(gate) {
    const P = this.P, m = P.sim.m, mode = this.match.mode;
    if (P.role === 'seeker') {
      if (mode.phase === 'hide') { this.out.move = null; return; }
      if (this.target?.visible) return;
      const lk = this.lastKnown;
      if (lk && this.time - lk.t < 10) { if (this.steer(lk, 1.2)) this.lastKnown = null; return; }
      this.searchRoam();
      return;
    }
    // hider
    const seeker = this.match.players.get(mode.seekerId);
    const sm = seeker?.sim?.m;
    if (!this.st.spot) this.st.spot = this.pickHideSpot(sm, 14);
    if (sm && mode.phase === 'seek') {
      const d = Math.hypot(sm.x - m.x, sm.z - m.z);
      const seen = seeker.alive && d < 12 && this.canSeeFrom(seeker, P);
      if (seen && !this.st.fleeing) {
        this.st.fleeing = true;
        this.st.spot = this.pickHideSpot(sm, 18);
        if (this.abilityReady()) this.pressAbility();
      }
    }
    const arrived = this.steer(this.st.spot, 0.6);
    if (arrived) {
      this.st.fleeing = false;
      this.out.move = null;
      this.out.crouch = true;
      if (sm) this.out.look = { x: sm.x, y: sm.y + 1.5, z: sm.z };
    }
  }

  /** Does Q (with its own facing) see P? Used by hiders/props to decide to run. */
  canSeeFrom(Q, P) {
    if (!Q.sim || !P.sim) return false;
    const a = this.eye(Q), b = this.aimPoint(P, false);
    const yaw = Math.atan2(-(b.x - a.x), -(b.z - a.z));
    if (Math.abs(wrap(yaw - Q.yaw)) > 0.7) return false;
    return this.match.world.los(a, b, seeFilter);
  }

  /** A hiding place far from the seeker that few places can see into. */
  pickHideSpot(from, minDist) {
    const nav = this.nav;
    let best = null, bs = -Infinity;
    const probes = [];
    for (let i = 0; i < 18; i++) probes.push(nav.randomNode());
    for (let k = 0; k < 40; k++) {
      const n = nav.randomNode();
      if (from && Math.hypot(n.x - from.x, n.z - from.z) < minDist) continue;
      let seenBy = 0;
      const eye = { x: n.x, y: n.y + 1.0, z: n.z };
      for (const p of probes) {
        if (Math.hypot(p.x - n.x, p.z - n.z) > 22) continue;
        if (this.match.world.los(eye, { x: p.x, y: p.y + 1.6, z: p.z }, seeFilter)) seenBy++;
      }
      const roof = this.match.world.raycast(n.x, n.y + 0.5, n.z, 0, 1, 0, 3.5, seeFilter) ? 1.5 : 0;
      const score = -seenBy * 2 + roof + Math.random() * 2;
      if (score > bs) { bs = score; best = n; }
    }
    return best || nav.randomNode();
  }

  /** Sweep the map, preferring places not visited recently. */
  searchRoam() {
    const m = this.P.sim.m;
    const vis = this.st.visited || (this.st.visited = new Map());
    const key = (x, z) => `${Math.floor(x / 6)},${Math.floor(z / 6)}`;
    vis.set(key(m.x, m.z), this.time);
    if (!this.st.search || Math.hypot(this.st.search.x - m.x, this.st.search.z - m.z) < 1.5 || this.time > this.st.searchUntil) {
      let best = null, bs = -Infinity;
      for (let k = 0; k < 14; k++) {
        const n = this.nav.randomNode();
        const last = vis.get(key(n.x, n.z)) || -999;
        const score = (this.time - last) - Math.hypot(n.x - m.x, n.z - m.z) * 0.6 + Math.random() * 8;
        if (score > bs) { bs = score; best = n; }
      }
      this.st.search = best;
      this.st.searchUntil = this.time + 20;
    }
    this.steer(this.st.search, 1.2);
  }

  // ---- prop hunt
  /** Hunters only shoot props they've noticed (moving, whistling nearby, or a lucky spot). */
  propSuspect(Q) {
    if (!Q.prop) return true; // undisguised prop: obvious
    const s = this.st.suspects || (this.st.suspects = new Map());
    if (s.get(Q.id) > this.time) return true;
    const m = this.P.sim.m, q = Q.sim.m;
    const d = Math.hypot(q.x - m.x, q.z - m.z);
    if (d > 20) return false;
    const moving = Math.hypot(q.vx, q.vz) > 0.5;
    const heardNear = this.lastKnown?.heard && this.time - this.lastKnown.t < 8 && Math.hypot(this.lastKnown.x - q.x, this.lastKnown.z - q.z) < 6;
    let p = this.D.notice * 0.1 * (d < 8 ? 2 : 1) * (heardNear ? 4 : 1);
    if (moving) p = 1;
    if (Math.random() < p && this.canSee(Q, true)) { s.set(Q.id, this.time + 12); return true; }
    return false;
  }

  doPropHunt(gate) {
    const P = this.P, m = P.sim.m, mode = this.match.mode;
    if (P.role === 'hunter') {
      if (gate.frozen) { this.out.move = null; return; }
      if (this.target?.visible) return;
      this.useAbilityRoaming();
      const lk = this.lastKnown;
      if (lk && this.time - lk.t < 10) { if (this.steer(lk, 2)) this.lastKnown = null; return; }
      this.searchRoam();
      return;
    }
    // prop: during hiding, find an object, become it, settle somewhere near
    const st = this.st;
    if (st.propRound !== mode.round) { st.propRound = mode.round; st.disguise = null; st.settle = null; st.tries = 0; st.locked = false; }
    if (!P.prop) {
      if (!st.disguise || this.time > st.disguiseUntil) {
        const props = this.match.map.props;
        const cands = [];
        for (let i = 0; i < 20; i++) {
          const i2 = Math.floor(Math.random() * props.length);
          const p = props[i2];
          if (!p || !PROPS[p.type]) continue;
          const n = this.nav.nearest({ x: p.x + 1.4, y: p.y, z: p.z }, 6);
          if (n && this.nav.inMain(n)) cands.push({ p, n, d: Math.hypot(p.x - m.x, p.z - m.z) });
        }
        cands.sort((a, b) => a.d - b.d);
        const c = cands[Math.floor(Math.random() * Math.min(3, cands.length))];
        st.disguise = c || null;
        st.disguiseUntil = this.time + 15;
      }
      if (!st.disguise) { this.roam(); return; }
      const { p, n } = st.disguise;
      const arrived = this.steer(n, 0.7);
      const size = PROPS[p.type].size;
      this.out.look = { x: p.x, y: p.y + size[1] * (p.scale || 1) * 0.5, z: p.z };
      const dist = Math.hypot(p.x - m.x, p.z - m.z);
      if ((arrived || dist < 2.5) && this.aimError(this.out.look) < 0.12) {
        this.out.move = null;
        st.tf = !st.tf;
        if (st.tf) this.out.buttons |= BTN.TRANSFORM;
        if (++st.tries > 90) { st.disguise = null; st.tries = 0; }
      }
      return;
    }
    // disguised: step a little away from the original, match its rotation, lock and freeze
    if (!st.settle) {
      const o = st.disguise?.p;
      const spot = o ? this.nav.nearest({ x: o.x + rand(-3, 3), y: o.y, z: o.z + rand(-3, 3) }, 6) : null;
      st.settle = spot || this.nav.nearest(m);
      st.rot = o?.rot || 0;
    }
    const hit = P.lastHurtAt && this.time - P.lastHurtAt < 0.5;
    if (hit && !st.fleeing) {
      st.fleeing = true;
      st.settle = this.nav.randomNode((n) => Math.hypot(n.x - m.x, n.z - m.z) > 12);
      if (P.prop.locked) { this.out.buttons |= BTN.LOCKROT; st.locked = false; }
    }
    const arrived = this.steer(st.settle, 0.5);
    if (arrived) {
      st.fleeing = false;
      this.out.move = null;
      if (!P.prop.locked) {
        this.yaw = st.rot;
        this.out.skipAim = true;
        if (!st.lockToggle) { this.out.buttons |= BTN.LOCKROT; st.lockToggle = true; }
        else st.lockToggle = false;
      }
      if (mode.phase === 'seek' && this.time > (st.whistleAt || 0)) {
        st.whistleAt = this.time + rand(25, 60);
        if (st.whistleAt && Math.random() < 0.7) this.out.buttons |= BTN.WHISTLE;
      }
    }
  }
}
