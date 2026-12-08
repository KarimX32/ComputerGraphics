// Builds the renderable world from shared map data: merged per-material geometry with
// world-space UVs, props, decor, water, sky, lights, fog and weather.
import * as GL from '../gl/index.js';
import { material, materialScale, isPerFace, flat } from './textures.js';
import { skyMaterial, waterMaterial, ledMaterial } from './shaders.js';
import { propMesh } from './PropFactory.js';
import { Kit, vcMaterial } from './modelkit.js';
import { buildMapDetail } from './MapDetail.js';
import { buildMapShapes } from './MapShapes.js';

/** Append a box with world-space UVs to arrays. */
function pushBox(arr, b, scale, perFace, skipBottom) {
  const [x0, y0, z0] = b.min, [x1, y1, z1] = b.max;
  const faces = [
    // normal, 4 corners (ccw from outside), uv axes
    { n: [1, 0, 0], v: [[x1, y0, z1], [x1, y0, z0], [x1, y1, z0], [x1, y1, z1]], uv: (p) => [-p[2], p[1]], w: z1 - z0, h: y1 - y0 },
    { n: [-1, 0, 0], v: [[x0, y0, z0], [x0, y0, z1], [x0, y1, z1], [x0, y1, z0]], uv: (p) => [p[2], p[1]], w: z1 - z0, h: y1 - y0 },
    { n: [0, 1, 0], v: [[x0, y1, z1], [x1, y1, z1], [x1, y1, z0], [x0, y1, z0]], uv: (p) => [p[0], -p[2]], w: x1 - x0, h: z1 - z0 },
    { n: [0, -1, 0], v: [[x0, y0, z0], [x1, y0, z0], [x1, y0, z1], [x0, y0, z1]], uv: (p) => [p[0], p[2]], w: x1 - x0, h: z1 - z0 },
    { n: [0, 0, 1], v: [[x0, y0, z1], [x1, y0, z1], [x1, y1, z1], [x0, y1, z1]], uv: (p) => [p[0], p[1]], w: x1 - x0, h: y1 - y0 },
    { n: [0, 0, -1], v: [[x1, y0, z0], [x0, y0, z0], [x0, y1, z0], [x1, y1, z0]], uv: (p) => [-p[0], p[1]], w: x1 - x0, h: y1 - y0 },
  ];
  const perUV = [[0, 0], [1, 0], [1, 1], [0, 1]];
  for (let f = 0; f < 6; f++) {
    if (f === 3 && skipBottom) continue;
    const F = faces[f];
    const base = arr.pos.length / 3;
    for (let i = 0; i < 4; i++) {
      const p = F.v[i];
      arr.pos.push(p[0], p[1], p[2]);
      arr.nor.push(F.n[0], F.n[1], F.n[2]);
      if (perFace) arr.uv.push(perUV[i][0], perUV[i][1]);
      else {
        const [u, v] = F.uv(p);
        arr.uv.push(u / scale, v / scale);
      }
    }
    arr.idx.push(base, base + 1, base + 2, base, base + 2, base + 3);
  }
}

function buildGeometry(arr) {
  const g = new GL.BufferGeometry();
  g.setAttribute('position', new GL.Float32BufferAttribute(arr.pos, 3));
  g.setAttribute('normal', new GL.Float32BufferAttribute(arr.nor, 3));
  g.setAttribute('uv', new GL.Float32BufferAttribute(arr.uv, 2));
  g.setIndex(arr.idx);
  g.computeBoundingSphere();
  return g;
}

export class MapView {
  constructor(renderer, data, settings) {
    this.renderer = renderer;
    this.data = data;
    this.settings = settings;
    this.root = new GL.Group();
    this.animated = []; // { update(t, dt) }
    this.flicker = [];
    this.gates = new Map();
    this.propMeshes = [];
    this.screens = [];
    this.build();
  }

  build() {
    const { data } = this;
    const theme = data.theme;
    const scene = this.renderer.scene;
    scene.add(this.root);

    // ---- static geometry merged per material
    const byMat = new Map();
    for (const b of data.boxes) {
      if (b.vis === false || b.mat === 'invis' || b.mat === 'prop') continue;
      if (!byMat.has(b.mat)) byMat.set(b.mat, { pos: [], nor: [], uv: [], idx: [] });
      pushBox(byMat.get(b.mat), b, materialScale(b.mat), isPerFace(b.mat), b.min[1] <= -0.9);
    }
    for (const [mat, arr] of byMat) {
      const mesh = new GL.Mesh(buildGeometry(arr), material(mat));
      const transparent = mat === 'glass' || mat === 'glassroof';
      mesh.castShadow = !transparent;
      mesh.receiveShadow = true;
      mesh.matrixAutoUpdate = false;
      mesh.updateMatrix();
      if (transparent) mesh.renderOrder = 2;
      this.root.add(mesh);
    }

    // ---- props
    data.props.forEach((p, i) => {
      const m = propMesh(p.type);
      m.position.set(p.x, p.y, p.z);
      m.rotation.y = p.rot || 0;
      m.scale.setScalar(p.scale || 1);
      m.userData.propIndex = i;
      m.matrixAutoUpdate = false;
      m.updateMatrix();
      this.root.add(m);
      this.propMeshes.push(m);
    });

    // ---- decor
    for (const d of data.decor) if (d.kind !== 'solid') this.decor(d);
    buildMapShapes(this, data.decor.filter((d) => d.kind === 'solid'));

    // ---- water
    for (const w of data.water) {
      // the sea runs out to the horizon (the backdrop puts ships and a lighthouse on it)
      const geo = new GL.PlaneGeometry(w.x1 - w.x0 + 400, w.z1 - w.z0 + 600, 160, 160);
      geo.rotateX(-Math.PI / 2);
      const mat = waterMaterial(theme);
      const mesh = new GL.Mesh(geo, mat);
      mesh.position.set((w.x0 + w.x1) / 2 + 200, w.y, (w.z0 + w.z1) / 2);
      this.root.add(mesh);
      this.animated.push({ update: (t) => { mat.uniforms.uTime.value = t; mat.uniforms.uCam.value.copy(this.renderer.camera.position); } });
    }

    // ---- surroundings, architectural trim and ground clutter (visual only)
    buildMapDetail(this);

    // ---- interactive objects: doors, jump pads, ziplines
    this.doors = (data.doors || []).map((d) => this.buildDoor(d));
    for (const p of data.pads || []) this.buildPad(p);
    for (const z of data.zips || []) this.buildZip(z);

    // ---- gates (dynamic doors)
    for (const g of data.gates || []) {
      const geo = new GL.BoxGeometry(g.max[0] - g.min[0], g.max[1] - g.min[1], g.max[2] - g.min[2]);
      const k = new Kit();
      const h = g.max[1] - g.min[1];
      const len = Math.max(g.max[0] - g.min[0], g.max[2] - g.min[2]);
      const alongZ = g.max[2] - g.min[2] > g.max[0] - g.min[0];
      for (let i = 0; i <= 6; i++) {
        const o = -len / 2 + (len / 6) * i;
        k.box(0.06, h, 0.06, alongZ ? 0 : o, 0, alongZ ? o : 0, 0x2b2b30);
      }
      k.box(alongZ ? 0.08 : len, 0.08, alongZ ? len : 0.08, 0, h / 2 - 0.1, 0, 0x2b2b30);
      k.box(alongZ ? 0.08 : len, 0.08, alongZ ? len : 0.08, 0, -h / 2 + 0.2, 0, 0x2b2b30);
      geo.dispose();
      const mesh = new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.7, rough: 0.4 }));
      mesh.position.set((g.min[0] + g.max[0]) / 2, (g.min[1] + g.max[1]) / 2, (g.min[2] + g.max[2]) / 2);
      mesh.visible = false;
      this.root.add(mesh);
      this.gates.set(g.id, mesh);
    }

    // ---- sky
    const sky = new GL.Mesh(new GL.SphereGeometry(300, 32, 16), skyMaterial(theme));
    sky.frustumCulled = false;
    sky.renderOrder = -10;
    this.root.add(sky);
    this.sky = sky;
    this.animated.push({ update: (t) => { sky.material.uniforms.uTime.value = t; sky.position.copy(this.renderer.camera.position); } });

    // ---- lights
    const hemi = new GL.HemisphereLight(theme.ambient, theme.hemiGround, theme.ambientIntensity);
    this.root.add(hemi);
    const sun = new GL.DirectionalLight(theme.sunColor, theme.sunIntensity);
    const sd = new GL.Vector3(...theme.sunDir).normalize();
    sun.position.copy(sd.multiplyScalar(60));
    sun.target.position.set(0, 0, 0);
    sun.castShadow = this.settings.quality !== 'low';
    const half = (data.size || 70) / 2 + 6;
    sun.shadow.camera.left = -half; sun.shadow.camera.right = half;
    sun.shadow.camera.top = half; sun.shadow.camera.bottom = -half;
    sun.shadow.camera.near = 1; sun.shadow.camera.far = 160;
    const ss = this.settings.quality === 'high' ? 2048 : 1024;
    sun.shadow.mapSize.set(ss, ss);
    sun.shadow.bias = -0.0004;
    sun.shadow.normalBias = 0.04;
    this.root.add(sun, sun.target);

    // every point light costs every pixel of every lit surface: keep only the most important ones
    const maxLights = this.settings.quality === 'low' ? 3 : this.settings.quality === 'medium' ? 8 : 13;
    data.lights.slice(0, maxLights).forEach((L) => {
      const pl = new GL.PointLight(L.color, L.intensity * 6, L.distance, 1.6);
      pl.position.set(L.x, L.y, L.z);
      this.root.add(pl);
      const bulb = new GL.Mesh(new GL.SphereGeometry(0.08, 8, 6), flat(L.color, { emissive: L.color }));
      bulb.position.copy(pl.position);
      this.root.add(bulb);
      if (L.flicker) this.flicker.push({ light: pl, base: pl.intensity, seed: Math.random() * 100, bulb });
    });

    // ---- fog
    scene.fog = new GL.Fog(theme.fog, theme.fogNear, theme.fogFar);

    // ---- weather
    if (theme.snow) this.makeSnow();
    if (theme.moon) this.makeFireflies();
  }

  decor(d) {
    const root = this.root;
    switch (d.kind) {
      case 'tree': {
        const k = new Kit();
        if (d.type === 'palm') {
          const segs = 6;
          for (let i = 0; i < segs; i++) {
            const t = i / segs;
            k.cyl(0.16 - t * 0.05, 0.2 - t * 0.05, d.h / segs + 0.05, Math.sin(t * 1.2) * 0.6, (d.h / segs) * (i + 0.5), 0, i % 2 ? 0x8b6b45 : 0x7a5c3a, 7, 0, 0, -0.12);
          }
          const tx = Math.sin(1.2) * 0.6;
          for (let i = 0; i < 7; i++) {
            const a = (i / 7) * Math.PI * 2;
            k.box(2.6, 0.06, 0.55, tx + Math.cos(a) * 1.2, d.h - 0.2, Math.sin(a) * 1.2, i % 2 ? 0x2f7d32 : 0x3d9140, 0, -a, -0.45);
          }
          k.sphere(0.3, tx, d.h, 0, 0x5b4030, 6, 5);
        } else if (d.type === 'pine') {
          k.cyl(0.18, 0.25, d.h * 0.4, 0, d.h * 0.2, 0, 0x5b4030, 7);
          for (let i = 0; i < 4; i++) {
            const y = d.h * 0.3 + i * d.h * 0.17;
            k.cone(1.7 - i * 0.35, d.h * 0.32, 0, y + d.h * 0.12, 0, i % 2 ? 0x1f4d2b : 0x2a5f36, 9);
            k.cone(1.55 - i * 0.35, 0.25, 0, y + d.h * 0.2, 0, 0xf1f5f9, 9);
          }
        } else {
          // dead tree
          k.cyl(0.18, 0.3, d.h * 0.7, 0, d.h * 0.35, 0, 0x3b2f2a, 7);
          for (let i = 0; i < 5; i++) {
            const a = i * 1.3;
            k.cyl(0.04, 0.09, d.h * 0.4, Math.cos(a) * 0.5, d.h * (0.6 + (i % 3) * 0.1), Math.sin(a) * 0.5, 0x3b2f2a, 5, Math.sin(a) * 0.8, 0, Math.cos(a) * 0.8);
          }
        }
        const m = new GL.Mesh(k.geometry(), vcMaterial());
        m.position.set(d.x, d.y || 0, d.z);
        m.castShadow = true;
        root.add(m);
        break;
      }
      case 'awning': {
        const geo = new GL.PlaneGeometry(d.w, d.d, 8, 2);
        const pos = geo.attributes.position;
        for (let i = 0; i < pos.count; i++) pos.setZ(i, Math.sin((pos.getX(i) / d.w) * Math.PI * 8) * 0.04);
        geo.computeVertexNormals();
        const stripe = new GL.MeshStandardMaterial({ color: d.color, side: GL.DoubleSide, roughness: 1 });
        stripe.userData.owned = true;
        const m = new GL.Mesh(geo, stripe);
        m.rotation.x = -Math.PI / 2 + 0.25 * d.tilt;
        m.position.set(d.x, d.y, d.z);
        m.castShadow = true;
        root.add(m);
        break;
      }
      case 'ladder': {
        const k = new Kit();
        const off = 0.1;
        for (const s of [-0.3, 0.3]) k.box(0.06, d.h + 0.6, 0.06, s, (d.h + 0.6) / 2, 0, 0x6b7280);
        for (let y = 0.3; y < d.h + 0.5; y += 0.35) k.box(0.6, 0.04, 0.04, 0, y, 0, 0x9ca3af);
        const m = new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.6, rough: 0.5 }));
        m.position.set(d.x, d.y, d.z);
        m.rotation.y = d.face === 'px' || d.face === 'nx' ? Math.PI / 2 : 0;
        void off;
        m.castShadow = true;
        root.add(m);
        break;
      }
      case 'antenna': {
        const k = new Kit();
        k.cyl(0.05, 0.08, d.h, 0, d.h / 2, 0, 0xd1d5db, 6);
        for (let i = 1; i < 4; i++) k.box(1.2 - i * 0.25, 0.04, 0.04, 0, d.h * (0.4 + i * 0.15), 0, 0xd1d5db);
        k.sphere(0.12, 0, d.h, 0, 0xef4444, 8, 6);
        const m = new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.5 }));
        m.position.set(d.x, d.y, d.z);
        root.add(m);
        const blink = new GL.PointLight(0xff2020, 2, 8);
        blink.position.set(d.x, d.y + d.h, d.z);
        root.add(blink);
        this.animated.push({ update: (t) => { blink.intensity = Math.sin(t * 3) > 0.6 ? 4 : 0; } });
        break;
      }
      case 'craneArm': {
        const k = new Kit();
        k.box(1.2, 1.0, 26, 0, 0.5, 0, 0xf59e0b);
        k.box(14, 0.8, 1.0, 7, 0.4, 0, 0xf59e0b);
        k.box(2, 1.6, 2, 13, 1.2, 0, 0x374151);
        k.cyl(0.03, 0.03, 6, 13, -2.6, 0, 0x111827, 4);
        k.box(1.4, 0.4, 0.8, 13, -5.6, 0, 0xfacc15);
        const m = new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.4 }));
        m.position.set(d.x, d.y, d.z);
        m.castShadow = true;
        root.add(m);
        break;
      }
      case 'pilings': {
        const k = new Kit();
        for (let x = d.x0; x <= d.x1 + 0.01; x += 2) {
          for (const z of [d.z0, d.z1]) k.cyl(0.14, 0.16, d.y + 3, x, (d.y - 3) / 2, z, 0x5b4030, 7);
        }
        root.add(new GL.Mesh(k.geometry(), vcMaterial()));
        break;
      }
      case 'ledwall': {
        const segs = 48;
        const geo = new GL.CylinderGeometry(d.r, d.r, d.y1 - d.y0, segs, 1, true, Math.PI + d.a0, d.a1 - d.a0);
        // cylinder theta starts at +z; we want the arc facing the booths (toward +z from -z side)
        const mat = ledMaterial();
        const m = new GL.Mesh(geo, mat);
        m.position.set(d.cx, (d.y0 + d.y1) / 2, d.cz);
        m.rotation.y = 0;
        root.add(m);
        this.animated.push({ update: (t) => { mat.uniforms.uTime.value = t; } });
        // frame
        const frame = new GL.Mesh(new GL.TorusGeometry(0.1, 0.1, 4, 4), flat(0x22d3ee, { emissive: 0x22d3ee }));
        frame.visible = false;
        root.add(frame);
        break;
      }
      case 'neonstrip': {
        const m = new GL.Mesh(new GL.BoxGeometry(d.x1 - d.x0, 0.06, 0.06), flat(d.color, { emissive: d.color }));
        m.position.set((d.x0 + d.x1) / 2, d.y, d.z);
        root.add(m);
        break;
      }
      case 'screen': {
        const canvas = document.createElement('canvas');
        canvas.width = 512; canvas.height = 288;
        const tex = new GL.CanvasTexture(canvas);
        tex.colorSpace = GL.SRGBColorSpace;
        const mat = new GL.MeshBasicMaterial({ map: tex });
        mat.userData.owned = true;
        const m = new GL.Mesh(new GL.PlaneGeometry(d.w, d.h), mat);
        m.position.set(d.x, d.y, d.z);
        m.rotation.y = d.ry || 0;
        root.add(m);
        this.screens.push({ label: d.label, canvas, tex });
        break;
      }
      case 'boothnum': {
        const canvas = document.createElement('canvas');
        canvas.width = 128; canvas.height = 64;
        const ctx = canvas.getContext('2d');
        ctx.fillStyle = '#0b0716'; ctx.fillRect(0, 0, 128, 64);
        ctx.fillStyle = '#ec4899'; ctx.font = 'bold 44px system-ui'; ctx.textAlign = 'center'; ctx.textBaseline = 'middle';
        ctx.fillText(String(d.n), 64, 34);
        const tex = new GL.CanvasTexture(canvas);
        tex.colorSpace = GL.SRGBColorSpace;
        const mat = new GL.MeshBasicMaterial({ map: tex });
        mat.userData.owned = true;
        const m = new GL.Mesh(new GL.PlaneGeometry(0.6, 0.3), mat);
        m.position.set(d.x, d.y, d.z - 0.02);
        m.rotation.y = Math.PI;
        root.add(m);
        break;
      }
    }
  }

  makeSnow() {
    const n = this.settings.quality === 'low' ? 1500 : 4000;
    const pos = new Float32Array(n * 3);
    for (let i = 0; i < n; i++) {
      pos[i * 3] = (Math.random() - 0.5) * 70;
      pos[i * 3 + 1] = Math.random() * 25;
      pos[i * 3 + 2] = (Math.random() - 0.5) * 70;
    }
    const geo = new GL.BufferGeometry();
    geo.setAttribute('position', new GL.BufferAttribute(pos, 3));
    const mat = new GL.PointsMaterial({ color: 0xffffff, size: 0.09, transparent: true, opacity: 0.85, depthWrite: false });
    mat.userData.owned = true;
    const pts = new GL.Points(geo, mat);
    pts.frustumCulled = false;
    this.root.add(pts);
    this.animated.push({
      update: (t, dt) => {
        const a = geo.attributes.position.array;
        for (let i = 0; i < n; i++) {
          a[i * 3 + 1] -= dt * (1.2 + (i % 7) * 0.12);
          a[i * 3] += Math.sin(t * 0.7 + i) * dt * 0.3;
          if (a[i * 3 + 1] < 0) a[i * 3 + 1] += 25;
        }
        geo.attributes.position.needsUpdate = true;
      },
    });
  }

  makeFireflies() {
    const n = 120;
    const pos = new Float32Array(n * 3);
    const seeds = new Float32Array(n);
    for (let i = 0; i < n; i++) {
      pos[i * 3] = (Math.random() - 0.5) * 60;
      pos[i * 3 + 1] = 0.5 + Math.random() * 3;
      pos[i * 3 + 2] = Math.random() * 30;
      seeds[i] = Math.random() * 100;
    }
    const base = pos.slice();
    const geo = new GL.BufferGeometry();
    geo.setAttribute('position', new GL.BufferAttribute(pos, 3));
    const mat = new GL.PointsMaterial({ color: 0xd9f99d, size: 0.07, transparent: true, opacity: 0.9, depthWrite: false, blending: GL.AdditiveBlending });
    mat.userData.owned = true;
    const pts = new GL.Points(geo, mat);
    pts.frustumCulled = false;
    this.root.add(pts);
    this.animated.push({
      update: (t) => {
        for (let i = 0; i < n; i++) {
          const s = seeds[i];
          pos[i * 3] = base[i * 3] + Math.sin(t * 0.4 + s) * 1.5;
          pos[i * 3 + 1] = base[i * 3 + 1] + Math.sin(t * 0.9 + s * 2) * 0.4;
          pos[i * 3 + 2] = base[i * 3 + 2] + Math.cos(t * 0.3 + s) * 1.5;
        }
        geo.attributes.position.needsUpdate = true;
        mat.opacity = 0.6 + Math.sin(t * 2) * 0.3;
      },
    });
  }

  buildDoor(d) {
    const alongX = d.axis === 'x';
    const w = alongX ? d.max[0] - d.min[0] : d.max[2] - d.min[2];
    const h = d.max[1] - d.min[1];
    const k = new Kit();
    const metal = d.mat === 'metal';
    const body = metal ? 0x52606d : 0x7a4f2c, trim = metal ? 0x334155 : 0x5a3a20;
    // door leaf built along +x from the hinge, then rotated into place by the pivot
    k.box(w, h, 0.08, w / 2, h / 2, 0, body);
    for (let i = 0; i < 4; i++) k.box(w - 0.16, 0.05, 0.1, w / 2, 0.25 + i * (h - 0.5) / 3, 0, trim); // rails
    k.box(0.07, h, 0.1, 0.04, h / 2, 0, trim);
    k.box(0.07, h, 0.1, w - 0.04, h / 2, 0, trim);
    k.box(w * 0.55, h * 0.3, 0.09, w / 2, h * 0.66, 0, metal ? 0x64748b : 0x8b5a33); // panel
    for (const s of [-1, 1]) k.sphere(0.045, w - 0.13, 1.0, s * 0.07, 0xd4a017, 8, 6); // handles
    const mesh = new GL.Mesh(k.geometry(), vcMaterial({ metal: metal ? 0.6 : 0, rough: 0.7 }));
    mesh.castShadow = true; mesh.receiveShadow = true;
    const pivot = new GL.Group();
    pivot.add(mesh);
    if (alongX) pivot.position.set(d.min[0], d.min[1], (d.min[2] + d.max[2]) / 2);
    else { pivot.position.set((d.min[0] + d.max[0]) / 2, d.min[1], d.max[2]); pivot.rotation.y = Math.PI / 2; }
    this.root.add(pivot);
    const base = pivot.rotation.y;
    const st = { pivot, base, open: !!d.open, ang: d.open ? 1 : 0 };
    pivot.rotation.y = base + st.ang * 1.75;
    this.animated.push({ update: (t, dt) => {
      const target = st.open ? 1 : 0;
      if (st.ang === target) return;
      st.ang += Math.sign(target - st.ang) * Math.min(Math.abs(target - st.ang), (dt || 0.016) * 4.5);
      const e = st.ang * st.ang * (3 - 2 * st.ang);
      pivot.rotation.y = base + e * 1.75;
    } });
    return st;
  }

  setDoor(i, open) { if (this.doors?.[i]) this.doors[i].open = open; }

  buildPad(p) {
    const k = new Kit();
    k.cyl(p.r + 0.12, p.r + 0.2, 0.12, 0, 0.04, 0, 0x1f2937, 24);
    k.torus(p.r, 0.06, 0, 0.11, 0, 0x475569, Math.PI / 2, 0, 0, 24);
    const base = new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.7, rough: 0.35 }));
    base.position.set(p.x, p.y, p.z);
    base.receiveShadow = true;
    this.root.add(base);
    // glowing core + chevrons pointing where it throws you
    const color = 0x22d3ee;
    const glowMat = new GL.MeshBasicMaterial({ color, transparent: true, opacity: 0.6, blending: GL.AdditiveBlending, depthWrite: false });
    glowMat.userData.owned = true;
    const core = new GL.Mesh(new GL.CircleGeometry(p.r * 0.92, 32), glowMat);
    core.rotation.x = -Math.PI / 2;
    core.position.set(p.x, p.y + 0.125, p.z);
    this.root.add(core);
    const dir = Math.atan2(p.v[0], p.v[2]);
    const chev = new Kit();
    for (let i = 0; i < 3; i++) {
      chev.box(0.42, 0.01, 0.09, -0.15, 0, -0.3 + i * 0.28, 0xffffff, 0, 0.7, 0);
      chev.box(0.42, 0.01, 0.09, 0.15, 0, -0.3 + i * 0.28, 0xffffff, 0, -0.7, 0);
    }
    const chevMat = new GL.MeshBasicMaterial({ color: 0xecfeff, transparent: true, opacity: 0.9, depthWrite: false });
    chevMat.userData.owned = true;
    const chevMesh = new GL.Mesh(chev.geometry(), chevMat);
    chevMesh.position.set(p.x, p.y + 0.14, p.z);
    chevMesh.rotation.y = Math.hypot(p.v[0], p.v[2]) > 0.5 ? dir : 0;
    this.root.add(chevMesh);
    // rising light column
    const colGeo = new GL.CylinderGeometry(p.r * 0.8, p.r * 0.9, 2.2, 20, 1, true);
    colGeo.translate(0, 1.1, 0);
    const colMat = new GL.MeshBasicMaterial({ color, transparent: true, opacity: 0.12, blending: GL.AdditiveBlending, depthWrite: false, side: GL.DoubleSide });
    colMat.userData.owned = true;
    const col = new GL.Mesh(colGeo, colMat);
    col.position.set(p.x, p.y + 0.1, p.z);
    this.root.add(col);
    const seed = p.x * 0.37 + p.z * 0.11;
    this.animated.push({ update: (t) => {
      const ph = (t * 1.6 + seed) % 1;
      glowMat.opacity = 0.45 + Math.sin(t * 5 + seed) * 0.15;
      chevMat.opacity = 0.55 + Math.sin(t * 7 + seed) * 0.35;
      col.scale.set(1, 0.4 + ph * 0.8, 1);
      colMat.opacity = 0.16 * (1 - ph);
    } });
  }

  buildZip(z) {
    const a = new GL.Vector3(...z.a), b = new GL.Vector3(...z.b);
    const len = a.distanceTo(b);
    const geo = new GL.CylinderGeometry(0.025, 0.025, len, 6, 1);
    geo.rotateX(Math.PI / 2);
    const cable = new GL.Mesh(geo, vcMaterial({ metal: 0.8, rough: 0.3 }));
    geo.setAttribute('color', new GL.Float32BufferAttribute(new Array(geo.attributes.position.count * 3).fill(0.15), 3));
    cable.position.copy(a).add(b).multiplyScalar(0.5);
    cable.lookAt(b);
    cable.castShadow = true;
    this.root.add(cable);
    // anchor heads with a yellow handle marker so the start is easy to spot
    const k = new Kit();
    for (const p of [z.a, z.b]) {
      k.box(0.5, 0.35, 0.5, p[0], p[1] + 0.05, p[2], 0x374151);
      k.cyl(0.14, 0.14, 0.12, p[0], p[1] - 0.05, p[2], 0xfacc15, 12, Math.PI / 2);
      k.box(0.08, 0.5, 0.08, p[0], p[1] - 0.35, p[2], 0x111827);
      k.box(0.45, 0.06, 0.06, p[0], p[1] - 0.6, p[2], 0xfacc15);
    }
    const heads = new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.5, rough: 0.5 }));
    heads.castShadow = true;
    this.root.add(heads);
  }

  setGate(id, closed) {
    const g = this.gates.get(id);
    if (g) g.visible = closed;
  }

  update(t, dt) {
    for (const a of this.animated) a.update(t, dt);
    for (const f of this.flicker) {
      const n = Math.sin(t * 13 + f.seed) * Math.sin(t * 7.3 + f.seed * 2) * Math.sin(t * 3.1 + f.seed);
      const off = n > 0.55 ? 0.15 : 1;
      f.light.intensity = f.base * off * (0.85 + Math.sin(t * 20 + f.seed) * 0.08);
      f.bulb.visible = off > 0.5;
    }
  }

  dispose() {
    this.renderer.scene.remove(this.root);
    this.root.traverse((o) => {
      if (o.geometry && !o.geometry.userData?.shared) o.geometry.dispose();
      if (o.material?.userData?.owned) o.material.dispose();
      if (o.material && o.material.isShaderMaterial) o.material.dispose();
    });
  }
}
