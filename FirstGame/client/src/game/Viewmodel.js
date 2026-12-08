// First-person viewmodel: procedural gun + arms with bob, sway, ADS, recoil kick, staged reload
// animations (one per gun type, with sound cues), bolt / slide blowback, ejected brass, equip and
// melee animations. Lives in the renderer's separate viewmodel scene.
import * as GL from '../gl/index.js';
import { weaponModel, viewArms, casingModel } from '../engine/WeaponFactory.js';
import { WEAPONS } from '../../../shared/data/weapons.js';
import { CHARACTERS } from '../../../shared/data/characters.js';
import { disposeTree } from '../engine/Renderer.js';
import { reloadStyle, RELOAD_CUES, CYCLE_CUES } from './reloadStyles.js';

const HIP = new GL.Vector3(0.19, -0.2, -0.46);
const PISTOL_HIP = new GL.Vector3(0.16, -0.17, -0.42);
const KNIFE_HIP = new GL.Vector3(0.2, -0.2, -0.38);
const BRASS_MAX = 16;

const clamp01 = (v) => (v < 0 ? 0 : v > 1 ? 1 : v);
/** smoothstep of p over [a, b] */
const ss = (a, b, p) => { const t = clamp01((p - a) / (b - a)); return t * t * (3 - 2 * t); };
/** rises over [a,b], holds, falls over [c,d] */
const win = (p, a, b, c, d) => ss(a, b, p) * (1 - ss(c, d, p));
const lerp = (a, b, t) => a + (b - a) * t;
const _v = new GL.Vector3();

export class Viewmodel {
  constructor(scene, charId) {
    this.scene = scene;
    this.root = new GL.Group();
    this.sway = new GL.Group();
    this.root.add(this.sway);
    scene.add(this.root);
    this.gun = null;
    this.key = '';
    this.look = (CHARACTERS[charId] || CHARACTERS.blitz).look;
    this.kick = 0;
    this.kickRot = 0;
    this.blow = 0; // bolt / slide blowback after a shot
    this.equip = 1;
    this.swing = 0;
    this.walk = 0;
    this.swayX = 0;
    this.swayY = 0;
    this.land = 0;
    this.visible = true;
    this.sprintT = 0;
    this.rl = null; // current reload: { id, style, empty, fired:Set, lastT, cycle }
    this.shellPose = 0; // per-shell reload posture blend
    this.cyc = null; // pump / bolt cycle tracking
    this.onCue = null; // (soundName, volume) => void
    // ejected brass lives in the root (not the swaying gun) so it flies off on its own
    this.brass = [];
    this.brassI = 0;
  }

  setChar(charId) {
    const look = (CHARACTERS[charId] || CHARACTERS.blitz).look;
    if (look !== this.look) { this.look = look; this.key = ''; }
  }

  /** ws: weapon state from the sim (or null for unarmed). */
  setWeapon(ws) {
    const key = ws ? `${ws.id}|${ws.sight}|${ws.muzzle}` : 'none';
    if (key === this.key) return;
    const sameGun = ws && this.key.split('|')[0] === ws.id;
    this.key = key;
    if (this.gun) { this.sway.remove(this.gun); disposeTree(this.gun); this.gun = null; }
    this.rl = null;
    this.cyc = null;
    if (!ws) return;
    const w = WEAPONS[ws.id];
    const g = weaponModel(ws.id, { sight: ws.sight, muzzle: ws.muzzle });
    const arms = viewArms(this.look);
    const kind = w.model.kind;
    if (kind === 'knife') {
      arms.right.position.set(0, 0, 0.02);
      g.add(arms.right);
    } else if (kind === 'pistol' || kind === 'revolver' || kind === 'machinepistol') {
      arms.right.position.set(0, -0.02, 0.03);
      arms.left.position.set(-0.035, -0.045, 0.04);
      arms.left.rotation.y = 0.35;
      g.add(arms.right, arms.left);
    } else {
      arms.right.position.set(0, -0.02, 0.02);
      arms.left.position.set(-0.02, -0.035, -(w.model.len || 0.7) * 0.42);
      arms.left.rotation.y = 0.18;
      g.add(arms.right, arms.left);
    }
    const ud = g.userData;
    ud.armL = kind === 'knife' ? null : arms.left;
    ud.armLRest = arms.left.position.clone();
    ud.armLRot = arms.left.rotation.clone();
    // a spare round held in the left hand for shell-by-shell and break-action reloads
    if (w.reloadPerShell || kind === 'sawedoff' || kind === 'revolver') {
      const sh = casingModel(kind !== 'revolver');
      sh.rotation.x = Math.PI / 2;
      sh.position.set(0, 0.05, -0.02);
      sh.visible = false;
      arms.left.add(sh);
      ud.handShell = sh;
    }
    g.traverse((o) => { if (o.isMesh) { o.frustumCulled = false; } });
    this.gun = g;
    this.kind = kind;
    this.style = reloadStyle(w);
    this.sway.add(g);
    if (!sameGun) this.equip = 1;
  }

  fire(strength = 1) {
    this.kick = Math.min(1.4, this.kick + 0.5 * strength);
    this.kickRot = Math.min(1.4, this.kickRot + 0.5 * strength);
    this.blow = 1;
    const w = this.gun && WEAPONS[this.gun.userData.id];
    // pump and bolt guns eject on the cycle instead
    if (w && w.fire !== 'pump' && w.fire !== 'bolt') this.eject(1, w.pellets > 1);
  }

  melee() { this.swing = 1; }

  onLand(v) { this.land = Math.min(1, this.land + v); }

  muzzleWorld(camera, out) {
    if (!this.gun) return out.copy(camera.position);
    this.root.updateMatrixWorld(true);
    this.gun.userData.muzzle.getWorldPosition(out);
    // viewmodel camera sits at the origin with identity rotation -> map into the world camera frame
    return camera.localToWorld(out);
  }

  // ------------------------------------------------------------------ ejected brass
  /** n casings from the ejection port (or the breech / cylinder for reloads). */
  eject(n, shotgun = false, from = 'port', drop = false) {
    if (!this.gun) return;
    const src = this.gun.userData[from] || this.gun.userData.port || this.gun.userData.cyl;
    if (!src) return;
    this.root.updateMatrixWorld(true);
    src.getWorldPosition(_v);
    this.root.worldToLocal(_v);
    for (let i = 0; i < n; i++) {
      let b = this.brass[this.brassI];
      if (!b || b.shotgun !== shotgun) {
        if (b) { this.root.remove(b.mesh); b.mesh.geometry.dispose(); }
        b = { mesh: casingModel(shotgun), shotgun, v: new GL.Vector3(), spin: new GL.Vector3(), life: 0 };
        b.mesh.frustumCulled = false;
        this.root.add(b.mesh);
        this.brass[this.brassI] = b;
      }
      this.brassI = (this.brassI + 1) % BRASS_MAX;
      b.mesh.position.copy(_v);
      b.mesh.position.x += (Math.random() - 0.5) * 0.01;
      b.mesh.rotation.set(Math.random() * 3, Math.random() * 3, Math.PI / 2);
      if (drop) b.v.set((Math.random() - 0.5) * 0.3, -0.4 - Math.random() * 0.3, 0.15 + Math.random() * 0.2);
      else b.v.set(1.1 + Math.random() * 0.6, 1.0 + Math.random() * 0.6, 0.25 + Math.random() * 0.3);
      b.spin.set((Math.random() - 0.5) * 30, (Math.random() - 0.5) * 20, (Math.random() - 0.5) * 30);
      b.life = 0.7;
      b.mesh.visible = true;
    }
  }

  updateBrass(dt) {
    for (const b of this.brass) {
      if (!b || b.life <= 0) continue;
      b.life -= dt;
      if (b.life <= 0) { b.mesh.visible = false; continue; }
      b.v.y -= 7.5 * dt;
      b.mesh.position.addScaledVector(b.v, dt);
      b.mesh.rotation.x += b.spin.x * dt;
      b.mesh.rotation.y += b.spin.y * dt;
      b.mesh.rotation.z += b.spin.z * dt;
    }
  }

  cue(name, vol = 1) { if (this.onCue) this.onCue(name, vol); }

  // ------------------------------------------------------------------ reload tracking + cues
  trackReload(ws, w) {
    if (!ws || !w || !(ws.reloadT > 0)) { this.rl = null; return -1; }
    const rl = this.rl;
    if (!rl || rl.id !== ws.id) {
      this.rl = { id: ws.id, style: reloadStyle(w), empty: ws.ammo <= 0, fired: new Set(), lastT: ws.reloadT, cycle: 0 };
    } else if (ws.reloadT > rl.lastT + 0.05) {
      // a new shell cycle (per-shell reload) or a fresh reload
      if (w.reloadPerShell) { rl.fired = new Set(); rl.cycle++; } else this.rl = { id: ws.id, style: reloadStyle(w), empty: ws.ammo <= 0, fired: new Set(), lastT: ws.reloadT, cycle: 0 };
    }
    const r = this.rl;
    r.lastT = ws.reloadT;
    const p = clamp01(1 - ws.reloadT / w.reload);
    const cues = RELOAD_CUES[r.style] || [];
    for (let i = 0; i < cues.length; i++) {
      const c = cues[i];
      if (r.fired.has(i) || p < c[0]) continue;
      r.fired.add(i);
      if (c[3] && !r.empty) continue;
      this.cue(c[1], c[2]);
      if (c[1] === 'ejectShells') this.eject(r.style === 'revolver' ? 6 : 2, r.style === 'breakopen', r.style === 'revolver' ? 'cyl' : 'breech', true);
      if (c[1] === 'rackBack' || c[1] === 'boltBack') { /* chamber was empty: nothing to eject */ }
    }
    return p;
  }

  /** Pump / bolt cycle after each shot: animation progress q (0..1) + sound cues, or -1. */
  trackCycle(ws, w) {
    if (!ws || !w || (w.fire !== 'pump' && w.fire !== 'bolt')) { this.cyc = null; return -1; }
    const total = (60 / w.rpm) * 0.9;
    if (!(ws.pump > 0)) { this.cyc = null; return -1; }
    if (!this.cyc || ws.pump > this.cyc.last + 0.03) this.cyc = { fired: new Set(), last: ws.pump };
    this.cyc.last = ws.pump;
    const q = clamp01(1 - ws.pump / total);
    const cues = CYCLE_CUES[w.fire];
    for (let i = 0; i < cues.length; i++) {
      if (this.cyc.fired.has(i) || q < cues[i][0]) continue;
      this.cyc.fired.add(i);
      this.cue(cues[i][1], 0.85);
      if (cues[i][1] === 'pumpBack') this.eject(1, true);
      if (cues[i][1] === 'boltBack') this.eject(1, false);
    }
    return q;
  }

  /**
   * st: { adsT, speed, ground, dt, mdx, mdy, ws, crouch, slide, bob, hidden }
   */
  update(st) {
    const dt = st.dt;
    this.updateBrass(dt);
    this.root.visible = !st.hidden && !!this.gun;
    if (!this.gun) return;
    const ud = this.gun.userData;
    const ads = st.adsT;
    const kind = this.kind;
    const ws = st.ws;
    const w = ws ? WEAPONS[ws.id] : null;

    // --- base position: hip -> ADS
    const hip = kind === 'knife' ? KNIFE_HIP : (kind === 'pistol' || kind === 'revolver' || kind === 'machinepistol') ? PISTOL_HIP : HIP;
    const adsX = 0, adsY = -(ud.aimY || 0.07), adsZ = kind === 'pistol' || kind === 'revolver' ? -0.3 : -0.26;
    const e = ads * ads * (3 - 2 * ads);
    let x = hip.x + (adsX - hip.x) * e;
    let y = hip.y + (adsY - hip.y) * e;
    let z = hip.z + (adsZ - hip.z) * e;
    let rx = 0, ry = 0, rz = 0;

    // --- walk bob
    const moving = st.ground && st.speed > 0.5;
    this.walk += dt * (moving ? 4 + st.speed * 1.1 : 0);
    const bobAmt = (st.bob ? 1 : 0.35) * (1 - e * 0.85) * Math.min(1, st.speed / 5);
    x += Math.sin(this.walk) * 0.012 * bobAmt;
    y += -Math.abs(Math.cos(this.walk)) * 0.012 * bobAmt;
    rz += Math.sin(this.walk) * 0.02 * bobAmt;
    // idle breathing
    y += Math.sin(performance.now() / 900) * 0.002 * (1 - e);

    // --- mouse sway (lags behind camera motion)
    const k = 1 - Math.exp(-dt * 10);
    this.swayX += (Math.max(-30, Math.min(30, st.mdx)) * 0.0012 - this.swayX) * k;
    this.swayY += (Math.max(-30, Math.min(30, st.mdy)) * 0.0012 - this.swayY) * k;
    const swayMul = 1 - e * 0.8;
    ry += this.swayX * swayMul;
    rx += this.swayY * swayMul;
    x -= this.swayX * 0.04 * swayMul;

    // --- sprint: gun tucked down and across the body
    const reloading = !!(ws && ws.reloadT > 0);
    this.sprintT += ((st.sprint && ads < 0.1 && !reloading ? 1 : 0) - this.sprintT) * (1 - Math.exp(-dt * 10));
    const sp = this.sprintT * this.sprintT * (3 - 2 * this.sprintT);
    ry += 0.55 * sp; rx -= 0.3 * sp; rz += 0.15 * sp; x -= 0.06 * sp; y -= 0.05 * sp;
    x += Math.sin(this.walk) * 0.02 * sp; y -= Math.abs(Math.cos(this.walk)) * 0.02 * sp;

    // --- slide tilt / crouch
    if (st.slide) { rz += 0.25; x -= 0.03; }
    if (!st.ground) y += 0.015;

    // --- landing dip
    this.land = Math.max(0, this.land - dt * 4);
    y -= Math.sin(this.land * Math.PI) * 0.04;

    // --- recoil kick
    // snappy exponential return reads smoother than a linear slide
    this.kick *= Math.exp(-dt * 16);
    this.kickRot *= Math.exp(-dt * 12);
    this.blow *= Math.exp(-dt * 38);
    // hip: the gun jumps back and tips up; aimed: it slides straight back so the sight stays on target
    z += this.kick * (0.045 - e * 0.025);
    rx += this.kickRot * (0.075 - e * 0.07);
    y += this.kick * 0.006 * (1 - e);

    // --- reset animated parts to rest, then pose them
    const R = ud.rest;
    if (ud.mag && ud.magRest) { ud.mag.position.copy(ud.magRest); ud.mag.rotation.set(0, 0, 0); ud.mag.visible = true; }
    for (const n of ['bolt', 'slide', 'cover', 'barrels', 'pump']) if (ud[n] && R[n]) { ud[n].position.copy(R[n].p); ud[n].rotation.copy(R[n].r); }
    if (ud.cyl && R.cyl) ud.cyl.position.copy(R.cyl.p);
    let hand = null; // left hand target (gun space) + blend weight
    let handW = 0;
    if (ud.handShell) ud.handShell.visible = false;

    // blowback: bolt carrier / slide snap back on each shot
    if (ud.bolt && w && w.fire !== 'bolt') ud.bolt.position.z += this.blow * 0.035;
    if (ud.slide) {
      const locked = ws && w && ws.ammo <= 0 && w.mag > 0 && !reloading;
      ud.slide.position.z += Math.max(this.blow * 0.04, locked ? 0.04 : 0);
    }

    // --- pump / bolt cycle after a shot
    const q = this.trackCycle(ws, w);
    if (q >= 0 && w.fire === 'pump' && ud.pump) {
      const back = ss(0.22, 0.4, q) * (1 - ss(0.48, 0.66, q));
      ud.pump.position.z += back * 0.1;
      if (ud.armL) { hand = ud.armLRest.clone(); hand.z += back * 0.1; handW = 1; }
      rx += back * 0.03; z += back * 0.012;
    }
    if (q >= 0 && w.fire === 'bolt' && ud.bolt) {
      const up = ss(0.1, 0.2, q) * (1 - ss(0.58, 0.68, q));
      const bk = ss(0.22, 0.34, q) * (1 - ss(0.45, 0.56, q));
      ud.bolt.rotation.z = up * 1.15;
      ud.bolt.position.z += bk * 0.09;
      const t = win(q, 0.05, 0.18, 0.62, 0.8);
      rz += t * 0.22; rx += t * 0.06; y -= t * 0.02; x -= t * 0.02;
    }

    // --- reload
    const p = this.trackReload(ws, w);
    if (p >= 0 && this.rl && this.style !== 'shell') {
      const o = this.reloadPose(this.rl.style, p, this.rl.empty, ud);
      x += o.x; y += o.y; z += o.z; rx += o.rx; ry += o.ry; rz += o.rz;
      if (o.hand) { hand = o.hand; handW = 1; }
    }
    // per-shell reload: hold the gun rolled over and feed shells into the loading port
    this.shellPose += ((p >= 0 && this.style === 'shell' ? 1 : 0) - this.shellPose) * (1 - Math.exp(-dt * 9));
    if (this.shellPose > 0.001) {
      const sp2 = this.shellPose;
      rz += sp2 * 0.55; rx += sp2 * 0.2; ry += sp2 * 0.3; y += sp2 * 0.1; x -= sp2 * 0.07; z += sp2 * 0.05;
      if (p >= 0 && ud.armL) {
        // fetch (down + back) -> push up into the port -> back out for the next one
        const port = new GL.Vector3(-0.005, -0.06, -0.08);
        const fetch = new GL.Vector3(-0.06, -0.24, 0.02);
        const toPort = ss(0.2, 0.62, p);
        const out = ss(0.78, 1, p);
        hand = fetch.clone().lerp(port, toPort).lerp(fetch, out * 0.6);
        hand.y += Math.sin(Math.min(1, p / 0.2) * Math.PI) * -0.02;
        handW = sp2;
        if (ud.handShell) ud.handShell.visible = p < 0.68;
        rz += Math.sin(clamp01((p - 0.6) / 0.15) * Math.PI) * 0.04; // shell click jolt
      }
    }

    // --- left hand placement
    if (ud.armL) {
      const L = ud.armL;
      if (hand && handW > 0) {
        L.position.copy(ud.armLRest).lerp(hand, handW);
        L.rotation.set(ud.armLRot.x + 0.5 * handW, ud.armLRot.y * (1 - handW * 0.6), ud.armLRot.z);
      } else {
        L.position.copy(ud.armLRest);
        L.rotation.copy(ud.armLRot);
      }
    }

    // --- equip raise
    this.equip = Math.max(0, this.equip - dt * 3.2);
    const eq = this.equip * this.equip;
    y -= eq * 0.3;
    rx -= eq * 0.9;

    // --- knife swing
    if (this.swing > 0) {
      this.swing = Math.max(0, this.swing - dt * 3.5);
      const s = Math.sin((1 - this.swing) * Math.PI);
      ry += s * 0.9;
      rx -= s * 0.5;
      x -= s * 0.12;
      z -= s * 0.1;
    }

    this.sway.position.set(x, y, z);
    this.sway.rotation.set(rx, ry, rz);
  }

  /**
   * Gun offset + part poses + left-hand target for a magazine-style reload at progress p.
   * Every timeline starts and ends at the rest pose, so it blends in and out by itself.
   */
  reloadPose(style, p, empty, ud) {
    const o = { x: 0, y: 0, z: 0, rx: 0, ry: 0, rz: 0, hand: null };
    const mag = ud.mag, mr = ud.magRest;
    const top = this.gun && WEAPONS[ud.id]?.model.mag === 'top';
    const sgn = top ? 1 : -1; // top-loaded mags come off upwards
    const restHand = ud.armLRest;
    const atMag = (dy) => (mr ? new GL.Vector3(mr.x - 0.025, mr.y + (top ? 0.16 : -0.09) + dy, mr.z + (top ? 0.08 : 0.02)) : restHand.clone());
    const away = top ? atMag(0.25).add(new GL.Vector3(-0.14, 0, -0.06)) : atMag(-0.45).add(new GL.Vector3(-0.08, 0, 0.12));
    const between = (a, b, t) => a.clone().lerp(b, t);
    // long guns: lift and cant the gun toward the middle of the screen so the magwell is in view
    const present = (T) => { o.x -= 0.075 * T; o.y += 0.09 * T; o.z += 0.06 * T; o.rx += 0.28 * T; o.ry += 0.35 * T; o.rz -= 0.45 * T; };

    /** standard mag swap between [t0, t1]; returns the mag offset (neg = out) */
    const magSwap = (t0, t1, d = 0.34) => {
      const span = t1 - t0;
      const a = t0, b = t0 + span * 0.3, c = t0 + span * 0.55, dd = t0 + span * 0.85;
      let off = 0, vis = true;
      if (p >= a && p < b) { const t = ss(a, b, p); off = d * t * t; } // old mag drops out
      else if (p >= b && p < c) { off = d; vis = false; } // hand fetching a fresh one
      else if (p >= c && p < dd) off = lerp(d, 0.04, ss(c, dd, p)); // new mag rises to the well
      else if (p >= dd && p < t1) off = lerp(0.04, 0, ss(dd, t1, p)); // ...and seats
      if (mag) {
        mag.position.y += sgn * off;
        mag.position.z += off * (top ? 0.3 : 0.12);
        mag.rotation.x = (top ? 0.4 : -0.35) * off;
        mag.visible = vis;
      }
      // hand: to the mag, down with it, away for a fresh one, back up with it
      let h;
      if (p < a - 0.06) h = between(restHand, atMag(0), ss(a - 0.12, a - 0.06, p));
      else if (p < b) h = atMag(sgn * off);
      else if (p < c) h = between(atMag(sgn * d), away, Math.sin(clamp01((p - b) / (c - b)) * Math.PI));
      else h = atMag(sgn * off);
      // top-loaded mags: the hand would swing into the camera, so it stays on the handguard
      return { off, h: top ? restHand.clone() : h };
    };

    switch (style) {
      case 'rifle': case 'lmg': {
        const lmg = style === 'lmg';
        const T = win(p, 0, 0.12, 0.88, 1);
        present(T);
        if (lmg && ud.cover) ud.cover.rotation.x = -1.05 * win(p, 0.04, 0.1, 0.78, 0.81);
        const [t0, t1] = lmg ? [0.14, 0.62] : [0.1, 0.64];
        const s = magSwap(t0, t1);
        o.hand = s.h;
        // seat the new mag with a little upward jolt
        const seat = Math.sin(clamp01((p - (t1 - 0.04)) / 0.06) * Math.PI);
        o.y += seat * 0.012; o.rx += seat * 0.03;
        let tEnd = t1, from = atMag(0);
        if (lmg) {
          // lay the belt over the feed tray, then slam the cover shut
          const coverTop = new GL.Vector3(-0.02, 0.2, -0.12);
          if (p >= t1 && p < 0.82) o.hand = between(atMag(0), coverTop, ss(t1, t1 + 0.08, p));
          o.y -= Math.sin(clamp01((p - 0.79) / 0.05) * Math.PI) * 0.015;
          tEnd = 0.82; from = coverTop;
        }
        const chHandle = ud.bolt ? new GL.Vector3(-0.06, ud.bolt.position.y - 0.04, ud.bolt.position.z + 0.08) : restHand;
        if (empty) {
          // empty gun: pull the charging handle to chamber a round
          const pull0 = lmg ? 0.84 : 0.74, pull1 = pull0 + 0.045, rel = pull0 + 0.085;
          const back = ss(pull0, pull1, p) * (1 - ss(rel, rel + 0.02, p));
          if (ud.bolt) ud.bolt.position.z += back * 0.075;
          if (p >= tEnd && p < pull0) o.hand = between(from, chHandle, ss(tEnd, pull0, p));
          else if (p >= pull0 && p < rel + 0.02) { o.hand = chHandle.clone(); o.hand.z += ss(pull0, pull1, p) * 0.075; }
          else if (p >= rel + 0.02) { const c2 = chHandle.clone(); c2.z += 0.075; o.hand = between(c2, restHand, ss(rel + 0.02, 1, p)); }
          o.rz += win(p, pull0 - 0.04, pull0, rel, rel + 0.06) * 0.12;
        } else if (p >= tEnd) {
          o.hand = between(from, restHand, ss(tEnd + 0.02, 0.92, p));
        }
        break;
      }
      case 'bolt': {
        const T = win(p, 0, 0.1, 0.9, 1);
        present(T);
        if (ud.bolt) {
          ud.bolt.rotation.z = 1.15 * win(p, 0.04, 0.09, 0.85, 0.89);
          ud.bolt.position.z += 0.09 * win(p, 0.1, 0.15, 0.77, 0.81);
        }
        const s = magSwap(0.22, 0.66, 0.3);
        o.hand = p < 0.68 ? s.h : between(atMag(0), restHand, ss(0.68, 0.9, p));
        break;
      }
      case 'pistol': {
        const T = win(p, 0, 0.1, 0.88, 1);
        o.x -= 0.05 * T; o.y += 0.08 * T; o.z += 0.02 * T; o.rx += 0.15 * T; o.ry += 0.3 * T; o.rz -= 0.35 * T;
        const s = magSwap(0.08, 0.6, 0.3);
        o.hand = s.h;
        if (ud.slide && empty) ud.slide.position.z += 0.04 * (1 - ss(0.79, 0.81, p));
        if (p >= 0.6) {
          // the hand goes back to the grip; on an empty gun the thumb drops the slide (snap + kick)
          o.hand = between(atMag(0), restHand, ss(0.62, 0.78, p));
          if (empty) o.rx += Math.sin(clamp01((p - 0.79) / 0.06) * Math.PI) * 0.06;
        }
        break;
      }
      case 'revolver': {
        const T = win(p, 0, 0.1, 0.88, 1);
        o.x -= 0.05 * T; o.y += 0.08 * T; o.z += 0.03 * T; o.rx += 0.3 * T; o.ry += 0.3 * T; o.rz -= 0.2 * T;
        const open = win(p, 0.06, 0.12, 0.82, 0.85);
        if (ud.cyl) {
          ud.cyl.position.x -= open * 0.05;
          ud.cyl.position.y -= open * 0.012;
          ud.cyl.rotation.z += open > 0.5 ? 0.05 : 0;
        }
        // flick to dump the empties, then load from below
        const flick = Math.sin(clamp01((p - 0.2) / 0.08) * Math.PI);
        o.rx += flick * 0.18;
        const cylPos = new GL.Vector3(-0.07, 0.0, -0.06);
        const low = new GL.Vector3(-0.12, -0.3, 0.1);
        if (p < 0.3) o.hand = between(restHand, cylPos, ss(0.04, 0.14, p) * 0.6);
        else if (p < 0.45) o.hand = between(cylPos, low, ss(0.3, 0.4, p));
        else if (p < 0.62) o.hand = between(low, cylPos, ss(0.45, 0.6, p));
        else o.hand = between(cylPos, restHand, ss(0.82, 0.96, p));
        if (ud.handShell) ud.handShell.visible = p > 0.4 && p < 0.62;
        const snap = Math.sin(clamp01((p - 0.83) / 0.05) * Math.PI);
        o.rz += snap * 0.1;
        break;
      }
      case 'breakopen': {
        const T = win(p, 0, 0.08, 0.9, 1);
        o.x -= 0.07 * T; o.y += 0.09 * T; o.z += 0.05 * T; o.rx += 0.15 * T; o.ry += 0.35 * T; o.rz -= 0.3 * T;
        const open = win(p, 0.06, 0.12, 0.82, 0.85);
        if (ud.barrels) ud.barrels.rotation.x = -0.6 * open;
        // snap shut by flicking the gun up
        const snap = Math.sin(clamp01((p - 0.8) / 0.08) * Math.PI);
        o.rx += snap * 0.12;
        const breech = new GL.Vector3(-0.03, 0.04, -0.12);
        const low = new GL.Vector3(-0.1, -0.28, 0.05);
        if (p < 0.25) o.hand = between(restHand, restHand.clone().add(new GL.Vector3(0, -0.04, 0)), ss(0.06, 0.12, p));
        else if (p < 0.4) o.hand = between(restHand, low, ss(0.25, 0.36, p));
        else if (p < 0.68) { o.hand = between(low, breech, ss(0.4, 0.5, p)); o.hand.y -= Math.sin(clamp01((p - 0.5) / 0.13) * Math.PI) * 0.03; }
        else o.hand = between(breech, restHand, ss(0.7, 0.82, p));
        if (ud.handShell) ud.handShell.visible = p > 0.36 && p < 0.66;
        break;
      }
    }
    return o;
  }

  dispose() {
    for (const b of this.brass) if (b) b.mesh.geometry.dispose();
    if (this.gun) disposeTree(this.gun);
    this.scene.remove(this.root);
  }
}
