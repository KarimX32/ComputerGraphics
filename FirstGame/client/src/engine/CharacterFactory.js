// Blocky low-poly characters with procedural animation (walk/run, crouch, slide, jump, aim,
// reload, extraction kneel, whistle bob, death fall) and shader overlays (cloak, x-ray, shield).
import * as GL from '../gl/index.js';
import { Kit, vcMaterial } from './modelkit.js';
import { CHARACTERS } from '../../../shared/data/characters.js';
import { TEAM_COLORS } from '../../../shared/constants.js';
import { cloakMaterial, xrayMaterial, shieldMaterial } from './shaders.js';
import { weaponModel } from './WeaponFactory.js';

const SKIN_DARK = (c) => new GL.Color(c).multiplyScalar(0.85).getHex();

function partMesh(build, mat) {
  const k = new Kit();
  build(k);
  const m = new GL.Mesh(k.geometry(), mat || vcMaterial());
  m.castShadow = true;
  return m;
}

export class Avatar {
  constructor(charId, team, opts = {}) {
    this.charId = CHARACTERS[charId] ? charId : 'blitz';
    this.team = team;
    this.def = CHARACTERS[this.charId];
    this.root = new GL.Group();
    this.model = new GL.Group();
    this.root.add(this.model);
    this.meshes = [];
    this.t = Math.random() * 10;
    this.walk = 0;
    this.deadT = 0;
    this.weaponId = null;
    this.build(opts);
  }

  build() {
    const L = this.def.look;
    const teamCol = TEAM_COLORS[this.team] || '#e5e7eb';
    const add = (parent, mesh) => { parent.add(mesh); this.meshes.push(mesh); return mesh; };

    // ---- pelvis pivot
    this.hips = new GL.Group();
    this.hips.position.y = 0.92;
    this.model.add(this.hips);

    // torso (spine pivot so we can lean / crouch)
    this.spine = new GL.Group();
    this.hips.add(this.spine);
    add(this.spine, partMesh((k) => {
      k.boxB(0.5, 0.58, 0.28, 0, 0, 0, L.body);
      k.boxB(0.52, 0.12, 0.3, 0, -0.02, 0, L.body2); // belt
      k.box(0.08, 0.08, 0.02, 0, 0.04, 0.152, 0xd4d4d8); // buckle
      k.boxB(0.36, 0.26, 0.04, 0, 0.22, -0.155, L.body2); // chest plate (front is -z)
      k.box(0.1, 0.06, 0.32, -0.27, 0.48, 0, teamCol); // team shoulder strips
      k.box(0.1, 0.06, 0.32, 0.27, 0.48, 0, teamCol);
      if (L.acc === 'helmet') { k.box(0.2, 0.14, 0.36, -0.3, 0.5, 0, L.body2); k.box(0.2, 0.14, 0.36, 0.3, 0.5, 0, L.body2); }
      if (L.acc === 'hood') { k.boxB(0.34, 0.42, 0.16, 0, 0.1, 0.22, 0x1f2937); k.cyl(0.015, 0.015, 0.6, 0.12, 0.75, 0.25, 0x9ca3af, 4); k.sphere(0.04, 0.12, 1.05, 0.25, L.accent, 6, 4); }
      if (L.acc === 'tube') { k.cyl(0.09, 0.09, 0.8, 0.22, 0.52, 0.08, 0x3f3f1f, 8, 0.3, 0, 0); k.cyl(0.1, 0.1, 0.06, 0.22, 0.9, -0.05, L.accent, 8, 0.3, 0, 0); }
      if (L.acc === 'scarf') { k.boxB(0.44, 0.12, 0.34, 0, 0.5, 0, L.accent); }
      if (L.acc === 'halo') { k.boxB(0.3, 0.06, 0.04, 0, 0.32, -0.16, 0xffffff); k.boxB(0.06, 0.2, 0.04, 0, 0.25, -0.16, 0xffffff); }
    }));

    // ---- head
    this.head = new GL.Group();
    this.head.position.y = 0.6;
    this.spine.add(this.head);
    add(this.head, partMesh((k) => {
      k.boxB(0.12, 0.08, 0.12, 0, 0, 0, SKIN_DARK(L.skin)); // neck
      k.boxB(0.3, 0.3, 0.3, 0, 0.07, 0, L.skin);
      // eyes (front = -z)
      k.box(0.05, 0.04, 0.01, -0.07, 0.24, -0.151, 0x111827);
      k.box(0.05, 0.04, 0.01, 0.07, 0.24, -0.151, 0x111827);
      switch (L.acc) {
        case 'visor':
          k.box(0.32, 0.08, 0.05, 0, 0.24, -0.14, L.accent);
          k.boxB(0.32, 0.08, 0.32, 0, 0.35, 0, L.body2);
          break;
        case 'helmet':
          k.boxB(0.36, 0.22, 0.36, 0, 0.24, 0.0, L.body2);
          k.box(0.34, 0.16, 0.03, 0, 0.21, -0.18, L.accent);
          break;
        case 'hood':
          k.boxB(0.36, 0.3, 0.36, 0, 0.12, 0.03, L.body);
          k.box(0.3, 0.06, 0.06, 0, 0.42, -0.14, L.body);
          k.box(0.26, 0.04, 0.02, 0, 0.24, -0.16, L.accent);
          break;
        case 'mask':
          k.boxB(0.32, 0.32, 0.32, 0, 0.06, 0, 0x0f0f17);
          k.box(0.22, 0.03, 0.02, 0, 0.24, -0.165, L.accent);
          k.box(0.06, 0.18, 0.02, 0, 0.12, -0.165, 0x312e81);
          break;
        case 'tube':
          k.box(0.34, 0.08, 0.06, 0, 0.24, -0.14, 0x111827);
          k.box(0.08, 0.06, 0.02, -0.07, 0.24, -0.175, L.accent);
          k.box(0.08, 0.06, 0.02, 0.07, 0.24, -0.175, L.accent);
          k.boxB(0.32, 0.1, 0.32, 0, 0.36, 0, L.body);
          break;
        case 'scarf':
          k.boxB(0.33, 0.1, 0.33, 0, 0.35, 0, L.body2);
          k.box(0.3, 0.06, 0.05, 0, 0.36, -0.17, 0x93c5fd);
          k.box(0.12, 0.38, 0.04, 0.1, -0.12, 0.2, L.accent, 0.3, 0, 0.1);
          break;
        case 'halo':
          k.boxB(0.32, 0.12, 0.32, 0, 0.32, 0, 0xfce7f3);
          k.box(0.08, 0.08, 0.02, 0, 0.36, -0.165, 0xef4444);
          k.box(0.02, 0.08, 0.02, 0, 0.36, -0.17, 0xffffff);
          break;
      }
    }));
    if (L.acc === 'halo') {
      this.drone = partMesh((k) => {
        k.torus(0.2, 0.025, 0, 0, 0, L.accent, Math.PI / 2, 0, 0, 20);
        k.sphere(0.06, 0, 0, 0, 0xffffff, 8, 6);
      }, vcMaterial({ emissive: 0x3a1030 }));
      this.drone.position.set(0, 0.7, 0);
      this.head.add(this.drone);
      this.meshes.push(this.drone);
    }

    // ---- arms (shoulder pivots)
    const arm = (side) => {
      const sh = new GL.Group();
      sh.position.set(side * 0.33, 0.5, 0);
      this.spine.add(sh);
      add(sh, partMesh((k) => {
        k.boxB(0.14, 0.32, 0.14, 0, -0.32, 0, L.body);
      }));
      const elbow = new GL.Group();
      elbow.position.y = -0.32;
      sh.add(elbow);
      add(elbow, partMesh((k) => {
        k.boxB(0.12, 0.28, 0.12, 0, -0.28, 0, L.acc === 'mask' ? 0x111827 : L.body2);
        k.boxB(0.12, 0.1, 0.12, 0, -0.38, 0, L.skin); // hand
      }));
      return { sh, elbow };
    };
    this.armR = arm(1);
    this.armL = arm(-1);

    // gun in right hand
    this.gunMount = new GL.Group();
    this.gunMount.position.set(0, -0.36, -0.04);
    this.armR.elbow.add(this.gunMount);

    // ---- legs (hip pivots)
    const leg = (side) => {
      const hip = new GL.Group();
      hip.position.set(side * 0.13, 0, 0);
      this.hips.add(hip);
      add(hip, partMesh((k) => { k.boxB(0.18, 0.46, 0.2, 0, -0.46, 0, L.body2); }));
      const knee = new GL.Group();
      knee.position.y = -0.46;
      hip.add(knee);
      add(knee, partMesh((k) => {
        k.boxB(0.16, 0.42, 0.18, 0, -0.42, 0, L.body2);
        k.boxB(0.18, 0.1, 0.28, 0, -0.46, -0.04, 0x1f2937); // boot
      }));
      return { hip, knee };
    };
    this.legR = leg(1);
    this.legL = leg(-1);

    this.baseMats = this.meshes.map((m) => m.material);
  }

  setWeapon(id) {
    if (id === this.weaponId) return;
    this.weaponId = id;
    this.gunMount.clear();
    if (!id) return;
    const g = weaponModel(id, { third: true });
    g.rotation.x = -Math.PI / 2;
    g.scale.setScalar(0.9);
    g.traverse((o) => { if (o.isMesh) o.castShadow = true; });
    this.gunMount.add(g);
  }

  setCloak(on, alpha = 1) {
    if (on && !this.cloakMat) this.cloakMat = cloakMaterial();
    this.cloaked = on;
    this.meshes.forEach((m, i) => { m.material = on ? this.cloakMat : this.baseMats[i]; m.castShadow = !on; });
    this.gunMount.visible = !on;
    if (on) this.cloakMat.uniforms.uAlpha.value = alpha;
  }

  setXray(on, color) {
    if (on && !this.xray) {
      this.xrayMat = xrayMaterial(color);
      this.xray = [];
      for (const m of this.meshes) {
        const o = new GL.Mesh(m.geometry, this.xrayMat);
        o.renderOrder = 50;
        o.frustumCulled = false;
        m.add(o);
        this.xray.push(o);
      }
    }
    if (this.xray) for (const o of this.xray) o.visible = on;
  }

  setShield(on, color) {
    if (on && !this.shield) {
      this.shieldMat = shieldMaterial(color);
      this.shield = new GL.Mesh(new GL.CapsuleGeometry(0.55, 1.0, 4, 12), this.shieldMat);
      this.shield.position.y = 0.95;
      this.root.add(this.shield);
    }
    if (this.shield) this.shield.visible = on;
  }

  /**
   * s: { speed, crouch, ground, slide, pitch, ads, reload, extract, cook, dead, vy, grapple, firing, whistle }
   */
  update(s, dt) {
    this.t += dt;
    const t = this.t;
    if (this.shieldMat) this.shieldMat.uniforms.uTime.value = t;
    if (this.xrayMat) this.xrayMat.uniforms.uTime.value = t;
    if (this.cloakMat) { this.cloakMat.uniforms.uTime.value = t; this.cloakMat.uniforms.uMove.value = Math.min(1, s.speed / 5); }
    if (this.drone) { this.drone.rotation.y += dt * 2.5; this.drone.position.y = 0.7 + Math.sin(t * 2.4) * 0.05; }

    if (s.dead) {
      this.deadT = Math.min(1, this.deadT + dt * 2.2);
      const e = 1 - Math.pow(1 - this.deadT, 3);
      this.model.rotation.x = e * (Math.PI / 2) * 0.95;
      this.model.position.y = -e * 0.15;
      this.armL.sh.rotation.x = -e * 2.4;
      this.armR.sh.rotation.x = -e * 2.2;
      return;
    }
    this.deadT = 0;
    this.model.rotation.x = 0;
    this.model.position.y = 0;

    const moving = s.speed > 0.4 && s.ground;
    const run = Math.min(1, s.speed / 6);
    this.walk += dt * (moving ? 5 + run * 6 : 0);
    const sw = moving ? Math.sin(this.walk) : 0;
    const crouch = s.crouch ? 1 : 0;
    const kneel = s.extract ? 1 : 0;

    // legs (positive hip rotation = thigh forward, negative knee = shin back)
    const legAmp = 0.75 * run + 0.25;
    let hipL = sw * legAmp, hipR = -sw * legAmp;
    let kneeL = -Math.max(0, -Math.cos(this.walk)) * 0.9 * run, kneeR = -Math.max(0, Math.cos(this.walk)) * 0.9 * run;
    let hipsY = 0.92, spineX = 0;
    if (crouch) { hipL += 1.25; hipR += 1.25; kneeL -= 1.9; kneeR -= 1.9; hipsY = 0.48; spineX = -0.06; } // head stays over the hitbox
    if (kneel) { hipL = 1.5; hipR = 0.2; kneeL = -1.6; kneeR = -1.9; hipsY = 0.48; spineX = -0.35; }
    if (s.slide) { hipL = 1.2; hipR = 1.4; kneeL = -0.2; kneeR = -0.6; hipsY = 0.42; spineX = 0.45; }
    if (!s.ground && !s.slide) { hipL = 0.6; hipR = -0.25; kneeL = -1.0; kneeR = -0.3; }
    if (s.grapple) { hipL = 0.3; hipR = -0.2; kneeL = -0.6; kneeR = -0.2; }
    const k = Math.min(1, dt * 14);
    const lerp = (a, b) => a + (b - a) * k;
    this.legL.hip.rotation.x = lerp(this.legL.hip.rotation.x, hipL);
    this.legR.hip.rotation.x = lerp(this.legR.hip.rotation.x, hipR);
    this.legL.knee.rotation.x = lerp(this.legL.knee.rotation.x, kneeL);
    this.legR.knee.rotation.x = lerp(this.legR.knee.rotation.x, kneeR);
    this.hips.position.y = lerp(this.hips.position.y, hipsY + (moving ? Math.abs(Math.sin(this.walk)) * 0.05 : 0));
    this.spine.rotation.x = lerp(this.spine.rotation.x, spineX);

    // head + arms follow aim pitch (positive shoulder rotation = arm forward)
    const pitch = s.pitch || 0;
    this.head.rotation.x = pitch * 0.6 + (s.whistle ? Math.sin(t * 18) * 0.15 : 0);
    const hasGun = !!this.weaponId;
    let shR = hasGun ? Math.PI / 2 + pitch : sw * 0.6;
    let shL = hasGun ? Math.PI / 2 + pitch - 0.1 : -sw * 0.6;
    let elR = hasGun ? 0 : 0.3, elL = hasGun ? 0.35 : 0.3;
    if (s.reload) { shL = 0.9 + Math.sin(t * 8) * 0.25; elL = 1.1; }
    if (s.cook) { shL = 2.6; elL = 0.6; }
    if (kneel) { shR = 0.9 + Math.sin(t * 22) * 0.15; elR = 0.9; shL = 0.8; elL = 0.6; }
    if (s.grapple) { shL = 3.0; elL = 0; }
    this.armR.sh.rotation.x = lerp(this.armR.sh.rotation.x, shR);
    this.armL.sh.rotation.x = lerp(this.armL.sh.rotation.x, shL);
    this.armL.sh.rotation.z = hasGun ? -0.35 : 0.08;
    this.armR.sh.rotation.z = hasGun ? 0.05 : -0.08;
    this.armR.elbow.rotation.x = lerp(this.armR.elbow.rotation.x, elR);
    this.armL.elbow.rotation.x = lerp(this.armL.elbow.rotation.x, elL);
    if (s.firing) this.armR.sh.rotation.x -= 0.08;
  }

  dispose() {
    this.root.parent?.remove(this.root);
    this.meshes.forEach((m) => m.geometry.dispose());
    this.cloakMat?.dispose();
    this.xrayMat?.dispose();
    this.shieldMat?.dispose();
    this.shield?.geometry.dispose();
  }
}

/** A standalone avatar for menus (character select preview). */
export function previewAvatar(charId, team = 0, weaponId = null) {
  const a = new Avatar(charId, team);
  if (weaponId) a.setWeapon(weaponId);
  return a;
}
