// Transient + entity visuals: tracers, muzzle flashes, impacts/decals, explosions, smoke
// volumes, barriers, claymores, heal orbs, pulse rings, projectiles, relic coins, targets.
import * as GL from '../gl/index.js';
import { beamMaterial, smokeMaterial, barrierMaterial, glowMaterial, coinMaterial, targetMaterial } from './shaders.js';
import { Kit, vcMaterial } from './modelkit.js';
import { flat } from './textures.js';
import { TEAM_COLORS } from '../../../shared/constants.js';

const UP = new GL.Vector3(0, 1, 0);
const tmpV = new GL.Vector3();
const tmpV2 = new GL.Vector3();
const tmpQ = new GL.Quaternion();

/** Camera-facing ribbon between two points. */
class Beam {
  constructor(color, width, life, core = 1) {
    this.mat = beamMaterial(color, core);
    this.mesh = new GL.Mesh(Beam.geo, this.mat);
    this.mesh.frustumCulled = false;
    this.width = width;
    this.life = life;
    this.t = 0;
    this.a = new GL.Vector3();
    this.b = new GL.Vector3();
  }

  set(a, b) { this.a.copy(a); this.b.copy(b); this.t = 0; }

  update(dt, cam) {
    this.t += dt;
    const k = 1 - this.t / this.life;
    this.mat.uniforms.uFade.value = Math.max(0, k);
    const axis = tmpV.subVectors(this.b, this.a);
    const len = axis.length();
    if (len < 1e-4) return k > 0;
    axis.divideScalar(len);
    const mid = tmpV2.addVectors(this.a, this.b).multiplyScalar(0.5);
    const toCam = new GL.Vector3().subVectors(cam.position, mid);
    const side = new GL.Vector3().crossVectors(axis, toCam).normalize();
    const normal = new GL.Vector3().crossVectors(side, axis).normalize();
    const m = new GL.Matrix4().makeBasis(axis, side, normal);
    this.mesh.quaternion.setFromRotationMatrix(m);
    this.mesh.position.copy(mid);
    this.mesh.scale.set(len, this.width, 1);
    return k > 0;
  }
}
Beam.geo = new GL.PlaneGeometry(1, 1);

export class Effects {
  constructor(scene, camera, settings) {
    this.scene = scene;
    this.camera = camera;
    this.settings = settings;
    this.group = new GL.Group();
    scene.add(this.group);
    this.beams = [];
    this.particles = [];
    this.timed = []; // { obj, t, life, update }
    this.ents = new Map(); // entity id -> visual
    this.time = 0;

    // decals
    this.decalGeo = new GL.PlaneGeometry(0.12, 0.12);
    this.decalMat = new GL.MeshBasicMaterial({ color: 0x111111, transparent: true, opacity: 0.85, depthWrite: false, polygonOffset: true, polygonOffsetFactor: -4 });
    this.decals = [];

    // sparks (pooled points)
    const N = 400;
    this.sparkPos = new Float32Array(N * 3);
    this.sparkVel = new Float32Array(N * 3);
    this.sparkLife = new Float32Array(N);
    this.sparkCol = new Float32Array(N * 3);
    const sg = new GL.BufferGeometry();
    sg.setAttribute('position', new GL.BufferAttribute(this.sparkPos, 3));
    sg.setAttribute('color', new GL.BufferAttribute(this.sparkCol, 3));
    this.sparks = new GL.Points(sg, new GL.PointsMaterial({ size: 0.06, vertexColors: true, transparent: true, depthWrite: false, blending: GL.AdditiveBlending }));
    this.sparks.frustumCulled = false;
    this.group.add(this.sparks);
    this.sparkIdx = 0;

    // shared flash light
    this.flashLight = new GL.PointLight(0xffc070, 0, 10, 2);
    this.group.add(this.flashLight);
    this.flashT = 0;

    this.glowGeo = new GL.PlaneGeometry(1, 1);
  }

  // ------------------------------------------------------------- tracers / flashes
  tracer(a, b, color = 0xffe7a0, width = 0.035, life = 0.09) {
    const beam = new Beam(color, width, life, 0.9);
    beam.set(a, b);
    this.group.add(beam.mesh);
    this.beams.push(beam);
  }

  laser(a, b, color = 0xff2bd6) {
    const beam = new Beam(color, 0.08, 0.16, 1.2);
    beam.set(a, b);
    this.group.add(beam.mesh);
    this.beams.push(beam);
  }

  muzzleFlash(pos, scale = 1, light = true) {
    const m = new GL.Mesh(this.glowGeo, glowMaterial(0xffb347));
    m.position.copy(pos);
    m.scale.setScalar(0.45 * scale);
    m.renderOrder = 10;
    this.group.add(m);
    this.timed.push({ obj: m, t: 0, life: 0.05, update: (e, k) => { e.obj.quaternion.copy(this.camera.quaternion); e.obj.material.uniforms.uAlpha.value = k; } });
    if (light) {
      this.flashLight.position.copy(pos);
      this.flashLight.intensity = 12 * scale;
      this.flashT = 0.05;
    }
  }

  spark(pos, normal, color = 0xffd27a, n = 8, speed = 3) {
    const c = new GL.Color(color);
    for (let i = 0; i < n; i++) {
      const j = this.sparkIdx;
      this.sparkIdx = (this.sparkIdx + 1) % this.sparkLife.length;
      this.sparkPos[j * 3] = pos.x; this.sparkPos[j * 3 + 1] = pos.y; this.sparkPos[j * 3 + 2] = pos.z;
      const v = new GL.Vector3(Math.random() - 0.5, Math.random() - 0.5, Math.random() - 0.5).normalize().multiplyScalar(0.6);
      if (normal) v.add(normal);
      v.normalize().multiplyScalar(speed * (0.4 + Math.random()));
      this.sparkVel[j * 3] = v.x; this.sparkVel[j * 3 + 1] = v.y; this.sparkVel[j * 3 + 2] = v.z;
      this.sparkLife[j] = 0.25 + Math.random() * 0.3;
      this.sparkCol[j * 3] = c.r; this.sparkCol[j * 3 + 1] = c.g; this.sparkCol[j * 3 + 2] = c.b;
    }
  }

  impact(pos, normal, surface = 'default') {
    const col = surface === 'blood' ? 0xff2a2a : surface === 'wood' ? 0xc49a6c : surface === 'snow' ? 0xffffff : 0xffd27a;
    this.spark(pos, normal, col, surface === 'blood' ? 10 : 6, surface === 'blood' ? 2 : 3.5);
    if (normal && surface !== 'blood') this.decal(pos, normal);
  }

  decal(pos, normal) {
    let d;
    if (this.decals.length > 80) d = this.decals.shift();
    else { d = new GL.Mesh(this.decalGeo, this.decalMat); this.group.add(d); }
    d.position.copy(pos).addScaledVector(normal, 0.01);
    d.quaternion.setFromUnitVectors(new GL.Vector3(0, 0, 1), normal);
    d.rotation.z += Math.random() * 6;
    this.decals.push(d);
  }

  explosion(pos, radius = 4, color = 0xff8a2a) {
    const fire = new GL.Mesh(new GL.SphereGeometry(1, 16, 12), glowMaterial(color));
    fire.material.depthWrite = false;
    const core = new GL.Mesh(new GL.SphereGeometry(1, 14, 10), new GL.MeshBasicMaterial({ color: 0xffe2a0, transparent: true }));
    fire.position.copy(pos); core.position.copy(pos);
    this.group.add(fire, core);
    this.timed.push({
      obj: fire, t: 0, life: 0.55,
      update: (e, k) => {
        const s = radius * (0.35 + (1 - k) * 0.75);
        fire.scale.setScalar(s * 1.2);
        fire.quaternion.copy(this.camera.quaternion);
        fire.material.uniforms.uAlpha.value = k;
        core.scale.setScalar(s * 0.5 * k);
        core.material.opacity = k;
      },
      done: () => { this.group.remove(core); core.geometry.dispose(); core.material.dispose(); },
    });
    this.spark(pos, UP, 0xffa040, 40, 9);
    this.spark(pos, UP, 0x555555, 20, 4);
    this.flashLight.position.copy(pos);
    this.flashLight.intensity = 60;
    this.flashLight.distance = radius * 4;
    this.flashT = 0.15;
  }

  flashBang(pos) {
    const m = new GL.Mesh(this.glowGeo, glowMaterial(0xffffff));
    m.position.copy(pos);
    this.group.add(m);
    this.timed.push({ obj: m, t: 0, life: 0.35, update: (e, k) => { m.scale.setScalar(6 * (1.2 - k)); m.quaternion.copy(this.camera.quaternion); m.material.uniforms.uAlpha.value = k; } });
    this.flashLight.position.copy(pos);
    this.flashLight.color.set(0xffffff);
    this.flashLight.intensity = 80;
    this.flashLight.distance = 20;
    this.flashT = 0.2;
  }

  ring(pos, color, maxR = 15, life = 0.9) {
    const geo = new GL.RingGeometry(0.9, 1, 48);
    geo.rotateX(-Math.PI / 2);
    const mat = new GL.MeshBasicMaterial({ color, transparent: true, side: GL.DoubleSide, depthWrite: false, blending: GL.AdditiveBlending });
    const m = new GL.Mesh(geo, mat);
    m.position.copy(pos);
    this.group.add(m);
    this.timed.push({ obj: m, t: 0, life, update: (e, k) => { m.scale.setScalar(maxR * (1 - k) + 0.2); mat.opacity = k; }, dispose: true });
  }

  coinBurst(pos) {
    this.spark(pos, UP, 0xffd54a, 24, 4);
    this.ring(pos, 0xffd54a, 2.5, 0.5);
  }

  // ------------------------------------------------------------- entity visuals
  syncEntities(list, players, myTeam, teamMode) {
    const seen = new Set();
    for (const e of list) {
      const [id, kind, x, y, z] = e;
      seen.add(id);
      let v = this.ents.get(id);
      if (!v) {
        v = this.createEnt(kind, e, myTeam, teamMode);
        if (!v) continue;
        v.kind = kind;
        v.target = new GL.Vector3(x, y, z);
        v.obj.position.set(x, y, z);
        this.group.add(v.obj);
        this.ents.set(id, v);
      }
      v.target.set(x, y, z);
      v.data = e;
    }
    for (const [id, v] of this.ents) {
      if (!seen.has(id)) {
        v.remove?.();
        this.group.remove(v.obj);
        v.dispose?.();
        this.ents.delete(id);
      }
    }
  }

  createEnt(kind, e, myTeam, teamMode) {
    const friendly = (team) => (teamMode ? team === myTeam : false);
    switch (kind) {
      case 'gren': case 'smokeP': case 'stunP': {
        const k = new Kit();
        if (kind === 'gren') { k.sphere(0.09, 0, 0, 0, 0x3f6212, 8, 6); k.box(0.04, 0.05, 0.03, 0, 0.09, 0, 0x9ca3af); }
        else if (kind === 'smokeP') { k.cyl(0.06, 0.06, 0.2, 0, 0, 0, 0x9ca3af, 8); k.cyl(0.062, 0.062, 0.04, 0, 0.06, 0, 0x16a34a, 8); }
        else { k.cyl(0.055, 0.055, 0.18, 0, 0, 0, 0xe5e7eb, 8); k.cyl(0.057, 0.057, 0.03, 0, 0, 0, 0x2563eb, 8); }
        const obj = new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.4 }));
        return { obj, spin: true, lerp: 25 };
      }
      case 'slug': case 'dart': {
        const g = new GL.Group();
        const core = new GL.Mesh(new GL.SphereGeometry(kind === 'slug' ? 0.12 : 0.06, 8, 6), flat(kind === 'slug' ? 0xfbbf24 : 0x5eead4, { emissive: kind === 'slug' ? 0xf59e0b : 0x14b8a6 }));
        const glow = new GL.Mesh(this.glowGeo, glowMaterial(kind === 'slug' ? 0xffa030 : 0x2dd4bf));
        glow.scale.setScalar(kind === 'slug' ? 0.9 : 0.5);
        g.add(core, glow);
        return { obj: g, lerp: 30, face: glow };
      }
      case 'smoke': {
        const r = e[7] || 4.5;
        const mat = smokeMaterial();
        mat.uniforms.uRadius.value = r;
        const obj = new GL.Mesh(new GL.SphereGeometry(r, 24, 16), mat);
        obj.renderOrder = 20;
        return {
          obj, mat, smoke: true, r,
          update: (v, dt, t) => {
            const age = v.data[5], dur = v.data[6];
            const fade = Math.min(1, age / 0.8) * Math.min(1, (dur - age) / 1.5);
            mat.uniforms.uFade.value = Math.max(0, fade);
            mat.uniforms.uTime.value = t;
            mat.uniforms.uCenter.value.copy(obj.position);
            mat.uniforms.uCam.value.copy(this.camera.position);
            const s = 0.6 + 0.4 * Math.min(1, age / 1.2);
            obj.scale.setScalar(s);
            mat.uniforms.uRadius.value = r * s;
          },
          dispose: () => { obj.geometry.dispose(); mat.dispose(); },
        };
      }
      case 'barrier': {
        const axis = e[5];
        const color = TEAM_COLORS[teamMode ? e[7] : (e[8] === this.myId ? 0 : 1)] || '#38bdf8';
        const mat = barrierMaterial(color);
        const obj = new GL.Mesh(new GL.PlaneGeometry(3, 2.2), mat);
        obj.geometry.translate(0, 1.1, 0);
        if (axis === 1) obj.rotation.y = Math.PI / 2;
        const born = this.time;
        return {
          obj, mat, lerp: 0,
          update: (v, dt, t) => {
            mat.uniforms.uTime.value = t;
            mat.uniforms.uHp.value = v.data[6];
            mat.uniforms.uSpawn.value = Math.min(1.1, (t - born) * 3);
            if (mat.uniforms.uHit.value > 0) mat.uniforms.uHit.value = Math.max(0, mat.uniforms.uHit.value - dt * 2.5);
          },
          hit: () => { mat.uniforms.uHit.value = 1; mat.uniforms.uHitPos.value.set(0.3 + Math.random() * 0.4, 0.3 + Math.random() * 0.4); },
          dispose: () => { obj.geometry.dispose(); mat.dispose(); },
        };
      }
      case 'clay': {
        const g = new GL.Group();
        const k = new Kit();
        k.box(0.3, 0.18, 0.06, 0, 0.14, 0, 0x4d5a2a);
        k.box(0.02, 0.1, 0.02, -0.1, 0.03, 0.02, 0x1f2937, 0.3);
        k.box(0.02, 0.1, 0.02, 0.1, 0.03, 0.02, 0x1f2937, 0.3);
        k.box(0.2, 0.03, 0.01, 0, 0.2, -0.031, 0x111827);
        const body = new GL.Mesh(k.geometry(), vcMaterial());
        g.add(body);
        g.rotation.y = e[5];
        const mine = friendly(e[7]) || e[8] === this.myId;
        const laserCol = mine ? 0x22d3ee : 0xff2020;
        const lasers = [];
        for (const a of [-0.45, 0, 0.45]) {
          const geo = new GL.CylinderGeometry(0.006, 0.006, 3, 4);
          geo.rotateX(Math.PI / 2);
          geo.translate(0, 0.15, -1.5);
          const l = new GL.Mesh(geo, new GL.MeshBasicMaterial({ color: laserCol, transparent: true, opacity: 0.5, blending: GL.AdditiveBlending, depthWrite: false }));
          l.rotation.y = a;
          g.add(l);
          lasers.push(l);
        }
        const led = new GL.Mesh(new GL.SphereGeometry(0.02, 6, 4), new GL.MeshBasicMaterial({ color: 0xff0000 }));
        led.position.set(0.1, 0.24, -0.03);
        g.add(led);
        return {
          obj: g, lerp: 0,
          update: (v, dt, t) => {
            const armed = v.data[6];
            for (const l of lasers) { l.visible = !!armed; l.material.opacity = 0.35 + Math.sin(t * 8) * 0.15; }
            led.visible = armed ? Math.sin(t * 10) > 0 : true;
          },
          dispose: () => { for (const l of lasers) { l.geometry.dispose(); l.material.dispose(); } },
        };
      }
      case 'orb': {
        const g = new GL.Group();
        const core = new GL.Mesh(new GL.IcosahedronGeometry(0.22, 1), flat(0xf9a8d4, { emissive: 0xec4899 }));
        const glow = new GL.Mesh(this.glowGeo, glowMaterial(0xff7ad9));
        glow.scale.setScalar(1.4);
        const r = e[7] || 5;
        const ringGeo = new GL.RingGeometry(r - 0.08, r, 64);
        ringGeo.rotateX(-Math.PI / 2);
        const ring = new GL.Mesh(ringGeo, new GL.MeshBasicMaterial({ color: 0xff7ad9, transparent: true, opacity: 0.5, side: GL.DoubleSide, depthWrite: false }));
        ring.position.y = -0.55;
        g.add(core, glow, ring);
        const light = new GL.PointLight(0xff7ad9, 4, 6);
        g.add(light);
        return {
          obj: g, lerp: 0,
          update: (v, dt, t) => {
            core.rotation.y += dt * 2; core.rotation.x += dt;
            core.position.y = Math.sin(t * 3) * 0.08;
            glow.quaternion.copy(this.camera.quaternion);
            ring.material.opacity = 0.3 + Math.sin(t * 4) * 0.15;
          },
          dispose: () => { ringGeo.dispose(); ring.material.dispose(); core.geometry.dispose(); },
        };
      }
      case 'pulse': {
        this.ring(new GL.Vector3(e[2], e[3], e[4]), 0x2dd4bf, e[6] || 15, 1.1);
        const obj = new GL.Mesh(new GL.SphereGeometry(0.08, 8, 6), flat(0x5eead4, { emissive: 0x14b8a6 }));
        return { obj, lerp: 0, dispose: () => obj.geometry.dispose() };
      }
      case 'door': return null; // drawn and animated by the map view
      case 'xbarrel': {
        const k = new Kit();
        k.cyl(0.31, 0.31, 0.9, 0, 0.45, 0, 0xb91c1c, 16);
        for (const y of [0.18, 0.72]) k.cyl(0.325, 0.325, 0.05, 0, y, 0, 0x7f1d1d, 16);
        k.cyl(0.322, 0.322, 0.16, 0, 0.45, 0, 0xfacc15, 16); // hazard band
        for (let i = 0; i < 6; i++) k.box(0.05, 0.17, 0.03, Math.cos(i * 1.047) * 0.322, 0.45, Math.sin(i * 1.047) * 0.322, 0x111111, 0, -i * 1.047 + Math.PI / 2, 0.6);
        k.cyl(0.29, 0.29, 0.02, 0, 0.91, 0, 0x991b1b, 16);
        k.cyl(0.05, 0.05, 0.05, 0.14, 0.93, 0.05, 0x374151, 8);
        const obj = new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.4, rough: 0.5 }));
        obj.castShadow = true; obj.receiveShadow = true;
        return { obj, lerp: 0, dispose: () => obj.geometry.dispose() };
      }
      case 'vault': case 'relic': {
        const g = new GL.Group();
        if (kind === 'vault') {
          const k = new Kit();
          k.cyl(0.45, 0.55, 0.5, 0, 0.25, 0, 0x78716c, 8);
          k.cyl(0.38, 0.45, 0.12, 0, 0.56, 0, 0x57534e, 8);
          for (let i = 0; i < 4; i++) k.box(0.08, 0.3, 0.08, Math.cos(i * Math.PI / 2) * 0.46, 0.25, Math.sin(i * Math.PI / 2) * 0.46, 0xa8a29e);
          const base = new GL.Mesh(k.geometry(), vcMaterial());
          base.castShadow = true;
          g.add(base);
        }
        const coin = new GL.Mesh(new GL.CylinderGeometry(0.22, 0.22, 0.05, 20), coinMaterial());
        coin.rotation.x = Math.PI / 2;
        const holder = new GL.Group();
        holder.add(coin);
        holder.position.y = kind === 'vault' ? 1.0 : 0.35;
        g.add(holder);
        const glow = new GL.Mesh(this.glowGeo, glowMaterial(0xffc83a));
        glow.scale.setScalar(kind === 'vault' ? 1.6 : 0.9);
        holder.add(glow);
        const beamGeo = new GL.CylinderGeometry(0.05, 0.25, 30, 8, 1, true);
        beamGeo.translate(0, 15, 0);
        const beam = new GL.Mesh(beamGeo, new GL.MeshBasicMaterial({ color: 0xffd54a, transparent: true, opacity: 0.18, blending: GL.AdditiveBlending, depthWrite: false, side: GL.DoubleSide }));
        if (kind === 'vault') g.add(beam);
        // progress ring
        const ringGeo = new GL.RingGeometry(0.55, 0.68, 40, 1, 0, Math.PI * 2);
        ringGeo.rotateX(-Math.PI / 2);
        const ring = new GL.Mesh(ringGeo, new GL.MeshBasicMaterial({ color: 0x22d3ee, transparent: true, opacity: 0.9, side: GL.DoubleSide, depthWrite: false }));
        ring.position.y = 0.05;
        g.add(ring);
        const light = new GL.PointLight(0xffc83a, kind === 'vault' ? 5 : 2, 5);
        light.position.y = 1;
        g.add(light);
        return {
          obj: g, lerp: 0,
          update: (v, dt, t) => {
            holder.rotation.y += dt * 2.2;
            holder.position.y = (kind === 'vault' ? 1.0 : 0.35) + Math.sin(t * 2.5 + v.data[0]) * 0.08;
            coin.material.uniforms.uTime.value = t;
            glow.quaternion.copy(this.camera.quaternion);
            glow.quaternion.premultiply(tmpQ.copy(holder.quaternion).invert());
            const prog = v.data[5] || 0;
            // about to vanish: blink faster and faster over the last 5 seconds
            const ttl = v.data[6] ?? 99;
            holder.visible = ttl > 5 || prog > 0 || Math.sin(t * (6 + (5 - ttl) * 3)) > -0.3;
            ring.visible = prog > 0;
            ring.scale.setScalar(0.6 + prog * 0.6);
            ring.material.opacity = 0.4 + prog * 0.6;
            beam.material.opacity = 0.12 + Math.sin(t * 3) * 0.05;
          },
          dispose: () => { coin.geometry.dispose(); coin.material.dispose(); beamGeo.dispose(); ringGeo.dispose(); },
        };
      }
      case 'target': {
        const mat = targetMaterial();
        const size = e[6];
        const geo = new GL.PlaneGeometry(2, 2);
        const obj = new GL.Mesh(geo, mat);
        mat.uniforms.uShape.value = e[5];
        mat.uniforms.uKind.value = e[7];
        const born = this.time;
        let hitAt = 0;
        return {
          obj, lerp: 20,
          update: (v, dt, t) => {
            const state = v.data[8];
            obj.rotation.y = -v.data[9];
            const shape = v.data[5];
            const sx = shape === 0 ? size : size * 1.15, sy = shape === 0 ? size : size * 0.75;
            const pop = Math.min(1, (t - born) * 6);
            const elastic = pop < 1 ? Math.sin(pop * Math.PI * 0.5) * (1 + Math.sin(pop * 9) * 0.2 * (1 - pop)) : 1;
            obj.scale.set(sx * elastic, sy * elastic, 1);
            mat.uniforms.uPop.value = 1 - pop;
            mat.uniforms.uTime.value = t;
            if (state === 1 || state === 2) {
              if (!hitAt) hitAt = t;
              mat.uniforms.uFlash.value = Math.max(0, 1 - (t - hitAt) * 6);
              mat.uniforms.uDissolve.value = Math.min(1, (t - hitAt) * 3);
            } else if (state === 3) {
              obj.scale.multiplyScalar(Math.max(0.01, 1 - (t - (v.fadeT ||= t)) * 4));
            }
          },
          dispose: () => { geo.dispose(); mat.dispose(); },
        };
      }
      default:
        return null;
    }
  }

  barrierHit(pos) {
    let best = null, bd = 3;
    for (const v of this.ents.values()) {
      if (v.kind !== 'barrier') continue;
      const d = v.obj.position.distanceTo(pos);
      if (d < bd) { bd = d; best = v; }
    }
    best?.hit?.();
  }

  /** Visible smoke spheres for line-of-sight checks (nameplates, x-ray). */
  smokeBlocks(a, b) {
    for (const v of this.ents.values()) {
      if (!v.smoke || (v.data && v.data[5] < 0.6)) continue;
      const c = v.obj.position;
      const r = v.mat.uniforms.uRadius.value * 0.85;
      // segment-sphere test
      const ab = tmpV.subVectors(b, a);
      const len2 = ab.lengthSq();
      const t = Math.max(0, Math.min(1, tmpV2.subVectors(c, a).dot(ab) / (len2 || 1)));
      const px = a.x + ab.x * t, py = a.y + ab.y * t, pz = a.z + ab.z * t;
      if ((px - c.x) ** 2 + (py - c.y) ** 2 + (pz - c.z) ** 2 < r * r) return true;
    }
    return false;
  }

  update(dt) {
    this.time += dt;
    const t = this.time;
    const cam = this.camera;
    for (let i = this.beams.length - 1; i >= 0; i--) {
      const b = this.beams[i];
      if (!b.update(dt, cam)) { this.group.remove(b.mesh); b.mat.dispose(); this.beams.splice(i, 1); }
    }
    for (let i = this.timed.length - 1; i >= 0; i--) {
      const e = this.timed[i];
      e.t += dt;
      const k = Math.max(0, 1 - e.t / e.life);
      e.update(e, k);
      if (e.t >= e.life) {
        this.group.remove(e.obj);
        e.done?.();
        if (e.obj.material?.dispose) e.obj.material.dispose();
        if (e.dispose || e.obj.geometry !== this.glowGeo) e.obj.geometry?.dispose?.();
        this.timed.splice(i, 1);
      }
    }
    // sparks
    const P = this.sparkPos, V = this.sparkVel, L = this.sparkLife;
    for (let i = 0; i < L.length; i++) {
      if (L[i] <= 0) { P[i * 3 + 1] = -9999; continue; }
      L[i] -= dt;
      V[i * 3 + 1] -= 12 * dt;
      P[i * 3] += V[i * 3] * dt; P[i * 3 + 1] += V[i * 3 + 1] * dt; P[i * 3 + 2] += V[i * 3 + 2] * dt;
    }
    this.sparks.geometry.attributes.position.needsUpdate = true;
    if (this.flashT > 0) {
      this.flashT -= dt;
      if (this.flashT <= 0) { this.flashLight.intensity = 0; this.flashLight.color.set(0xffc070); this.flashLight.distance = 10; }
    }
    // entities
    for (const v of this.ents.values()) {
      if (v.lerp) v.obj.position.lerp(v.target, Math.min(1, dt * v.lerp));
      else v.obj.position.copy(v.target);
      if (v.spin) { v.obj.rotation.x += dt * 8; v.obj.rotation.z += dt * 5; }
      if (v.face) v.face.quaternion.copy(cam.quaternion);
      v.update?.(v, dt, t);
    }
  }

  clear() {
    for (const v of this.ents.values()) { this.group.remove(v.obj); v.dispose?.(); }
    this.ents.clear();
    for (const b of this.beams) { this.group.remove(b.mesh); b.mat.dispose(); }
    this.beams = [];
    for (const e of this.timed) this.group.remove(e.obj);
    this.timed = [];
    for (const d of this.decals) this.group.remove(d);
    this.decals = [];
  }

  dispose() {
    this.clear();
    this.scene.remove(this.group);
  }
}
