// Visual detail pass for every map (client only, never affects collision):
//  - backdrop: ground / sea out to the horizon plus distant scenery (dunes & mesas, mountains & forest,
//    city skyline & ships, dead woods & graveyard) so the arena never floats in empty sky
//  - architecture dressing derived from the map's boxes: base trims, wall copings, framed windows
//    (shutters by day, lit panes at night), wooden roof beams, wall-mounted units
//  - ground scatter: rocks, shrubs, debris, tufts and soft dirt/stain decals that break up tiling
// Everything is merged into a handful of vertex-coloured meshes (a few draw calls in total).
import * as GL from '../gl/index.js';
import { Kit, vcMaterial } from './modelkit.js';
import { material, materialScale } from './textures.js';
import { mulberry32, hashString } from '../../../shared/rng.js';

const WALL_COLORS = {
  adobe: 0xd8b48a, plaster: 0xe8dcc6, brick: 0x8a3b2b, concrete: 0x9ca3af, stone: 0x9d968a,
  stonewall: 0x6f6a62, manor: 0x4a3b38, woodwall: 0x7c5532, metal: 0x7d8a96, iron: 0x2b2b30,
};
const shade = (hex, k) => {
  const c = new GL.Color(hex);
  return c.multiplyScalar(k).getHex();
};

export function buildMapDetail(view) {
  const data = view.data, theme = data.theme, root = view.root;
  const rnd = mulberry32(hashString(data.id || 'map'));
  const r = (a, b) => a + rnd() * (b - a);
  const pick = (arr) => arr[Math.floor(rnd() * arr.length) % arr.length];
  const half = (data.size || 70) / 2;
  const night = !!theme.dark;
  const style = data.id === 'dusthaven' ? 'desert' : data.id === 'harborline' ? 'harbor' : data.id === 'frostpeak' ? 'snow' : data.id === 'manor' ? 'manor' : 'indoor';

  const solid = data.boxes.filter((b) => b.vis !== false && b.mat !== 'invis' && b.mat !== 'prop');
  const blockers = data.boxes.filter((b) => b.solid !== false && b.mat !== 'invis');
  const insideAny = (x, y, z, pad = 0) => {
    for (const b of blockers) {
      if (x > b.min[0] - pad && x < b.max[0] + pad && y > b.min[1] - pad && y < b.max[1] + pad && z > b.min[2] - pad && z < b.max[2] + pad) return true;
    }
    return false;
  };

  const dress = new Kit(); // lit, vertex coloured
  const glow = new Kit(); // unlit emissive bits (lit windows, beacons)
  let dressN = 0, glowN = 0;

  // =========================================================== architecture dressing
  if (style !== 'indoor') {
    for (const b of solid) {
      const base = WALL_COLORS[b.mat];
      if (base === undefined) continue;
      const [x0, y0, z0] = b.min, [x1, y1, z1] = b.max;
      const h = y1 - y0, sx = x1 - x0, sz = z1 - z0;
      if (h < 1.6) continue;
      const thin = Math.min(sx, sz);
      const faces = [
        { n: [1, 0], c: [x1, (z0 + z1) / 2], len: sz, along: 'z' },
        { n: [-1, 0], c: [x0, (z0 + z1) / 2], len: sz, along: 'z' },
        { n: [0, 1], c: [(x0 + x1) / 2, z1], len: sx, along: 'x' },
        { n: [0, -1], c: [(x0 + x1) / 2, z0], len: sx, along: 'x' },
      ];
      const trim = shade(base, 0.62);
      for (const f of faces) {
        if (f.len < 0.5) continue;
        const ox = f.c[0] + f.n[0] * 0.6, oz = f.c[1] + f.n[1] * 0.6;
        // only dress faces that are open to the air
        if (insideAny(ox, y0 + 1.2, oz)) continue;
        const along = (t) => (f.along === 'x' ? [f.c[0] + t, f.c[1]] : [f.c[0], f.c[1] + t]);
        const bw = f.along === 'x' ? f.len : 0.06, bd = f.along === 'x' ? 0.06 : f.len;
        // base trim
        if (!insideAny(ox, y0 + 0.15, oz)) {
          dress.box(bw, 0.3, bd, f.c[0] + f.n[0] * 0.02, y0 + 0.15, f.c[1] + f.n[1] * 0.02, trim); dressN++;
        }
        // windows on thin walls (house walls, not thick perimeter walls)
        if (thin <= 0.55 && f.len >= 2.2 && h >= 2.6 && b.mat !== 'iron' && b.mat !== 'metal') {
          for (let fy = y0 + 1.0; fy + 1.25 <= y1 - 0.35; fy += 3.0) {
            const count = Math.min(5, Math.floor((f.len - 0.6) / 2.6));
            for (let i = 0; i < count; i++) {
              if (rnd() < 0.2) continue;
              const t = -f.len / 2 + (f.len / count) * (i + 0.5);
              const [wx, wz] = along(t);
              window_(dress, glow, style, night, wx, fy, wz, f.n, f.along, rnd);
              dressN++; glowN++;
            }
          }
        }
        // adobe roof beams (vigas)
        if (style === 'desert' && b.mat === 'adobe' && h >= 3 && thin <= 0.55 && f.len > 1.5) {
          for (let t = -f.len / 2 + 0.5; t < f.len / 2 - 0.3; t += 1.1) {
            const [vx, vz] = along(t);
            const L = 0.45;
            dress.box(f.along === 'x' ? 0.13 : L, 0.13, f.along === 'x' ? L : 0.13, vx + f.n[0] * L / 2, y1 - 0.35, vz + f.n[1] * L / 2, 0x6b4a2b);
            dressN++;
          }
        }
        // wall-mounted AC units / boxes on concrete & brick
        if ((b.mat === 'concrete' || b.mat === 'brick' || b.mat === 'plaster') && f.len > 3 && h > 3 && rnd() < 0.3 && style !== 'desert') {
          const [ax, az] = along(r(-f.len / 2 + 0.8, f.len / 2 - 0.8));
          const ay = r(y0 + 2.2, Math.max(y0 + 2.3, y1 - 0.8));
          dress.box(f.along === 'x' ? 0.8 : 0.45, 0.55, f.along === 'x' ? 0.45 : 0.8, ax + f.n[0] * 0.23, ay, az + f.n[1] * 0.23, 0xd1d5db);
          dress.box(f.along === 'x' ? 0.5 : 0.04, 0.4, f.along === 'x' ? 0.04 : 0.5, ax + f.n[0] * 0.47, ay, az + f.n[1] * 0.47, 0x4b5563);
          dressN += 2;
        }
      }
      // coping on free-standing walls whose top is open
      if (thin <= 0.9 && !insideAny((x0 + x1) / 2, y1 + 0.1, (z0 + z1) / 2) && h < 8) {
        dress.box(sx + 0.1, 0.08, sz + 0.1, (x0 + x1) / 2, y1 + 0.04, (z0 + z1) / 2, shade(base, 0.8)); dressN++;
      }
    }
  }

  // =========================================================== ground scatter + decals
  const groundAt = (x, z) => {
    let top = -Infinity, mat = null;
    for (const b of solid) {
      if (x < b.min[0] || x > b.max[0] || z < b.min[2] || z > b.max[2]) continue;
      if (b.max[1] <= 0.6 && b.max[1] > top) { top = b.max[1]; mat = b.mat; }
    }
    if (top === -Infinity) return null;
    if (insideAny(x, top + 0.6, z, 0.35)) return null; // something stands here
    for (const w of data.water || []) if (x > w.x0 && x < w.x1 && z > w.z0 && z < w.z1) return null;
    for (const pd of data.pads || []) if (Math.hypot(x - pd.x, z - pd.z) < pd.r + 0.6) return null;
    return { y: top, mat };
  };
  const decals = [];
  if (style !== 'indoor') {
    const N = Math.round((half * 2) ** 2 / 9);
    for (let i = 0; i < N; i++) {
      const x = r(-half + 1, half - 1), z = r(-half + 1, half - 1);
      const g = groundAt(x, z);
      if (!g) continue;
      scatter(dress, style, x, g.y, z, g.mat, rnd);
      dressN++;
    }
    const D = Math.round((half * 2) ** 2 / 45);
    for (let i = 0; i < D; i++) {
      const x = r(-half + 2, half - 2), z = r(-half + 2, half - 2);
      const g = groundAt(x, z);
      if (g) decals.push({ x, y: g.y + 0.012 + i * 0.00002, z, s: r(1.2, 4.5), rot: r(0, Math.PI), dark: rnd() < 0.75 });
    }
  }

  // =========================================================== backdrop
  const far = new Kit();
  let farN = 0;
  if (style === 'desert') farN += desertBackdrop(far, glow, half, r, pick, view);
  else if (style === 'harbor') farN += harborBackdrop(far, glow, half, r, pick);
  else if (style === 'snow') farN += snowBackdrop(far, half, r, pick);
  else if (style === 'manor') farN += manorBackdrop(far, glow, half, r, pick);
  if (style !== 'indoor') horizonGround(view, theme, half);

  // =========================================================== meshes
  if (dressN) {
    const m = new GL.Mesh(dress.geometry(), vcMaterial({ rough: 0.9 }));
    m.castShadow = true; m.receiveShadow = true;
    root.add(m);
  } else dress.parts = [];
  if (farN) {
    const m = new GL.Mesh(far.geometry(), vcMaterial({ rough: 1 }));
    m.receiveShadow = false;
    root.add(m);
  } else far.parts = [];
  if (glow.parts.length) {
    const mat = new GL.MeshBasicMaterial({ vertexColors: true, fog: true });
    mat.userData.owned = true;
    root.add(new GL.Mesh(glow.geometry(), mat));
  }
  if (decals.length) root.add(decalMesh(decals, style));
}

// ------------------------------------------------------------------ windows
function window_(k, glow, style, night, x, y, z, n, along, rnd) {
  const W = style === 'desert' ? 0.85 : 1.0, H = style === 'desert' ? 1.05 : 1.3;
  const out = (d) => [x + n[0] * d, z + n[1] * d];
  const wide = (w, h, d, px, py, pz, col) => k.box(along === 'x' ? w : d, h, along === 'x' ? d : w, px, py, pz, col);
  const frame = style === 'snow' ? 0xf8fafc : style === 'manor' ? 0x2a211d : style === 'harbor' ? 0x374151 : 0x7a5230;
  const cy = y + H / 2;
  // pane
  const lit = (night && rnd() < 0.45) || (style === 'harbor' && rnd() < 0.25);
  const [gx, gz] = out(0.012);
  if (lit) {
    const col = night ? (rnd() < 0.7 ? 0xffc46b : 0xaab8ff) : 0xffd9a0;
    glow.box(along === 'x' ? W - 0.1 : 0.01, H - 0.1, along === 'x' ? 0.01 : W - 0.1, gx, cy, gz, col);
  } else wide(W - 0.1, H - 0.1, 0.012, gx, cy, gz, style === 'snow' ? 0x31475e : 0x1c2430);
  // frame + cross bars + sill
  const [fx, fz] = out(0.035);
  const t = (a, b) => (along === 'x' ? [fx + a, fz] : [fx, fz + a]);
  let p = t(0); wide(W, 0.07, 0.07, p[0], y + H - 0.035, p[1], frame);
  wide(W, 0.07, 0.07, p[0], y + 0.035, p[1], frame);
  p = t(-W / 2 + 0.035); wide(0.07, H, 0.07, p[0], cy, p[1], frame);
  p = t(W / 2 - 0.035); wide(0.07, H, 0.07, p[0], cy, p[1], frame);
  p = t(0); wide(0.04, H, 0.05, p[0], cy, p[1], frame);
  wide(W, 0.04, 0.05, p[0], cy, p[1], frame);
  const [sx, sz] = out(0.09);
  wide(W + 0.16, 0.06, 0.16, sx, y - 0.02, sz, style === 'snow' ? 0xffffff : 0x8b8378);
  if (style === 'snow') wide(W + 0.1, 0.05, 0.14, sx, y + 0.03, sz, 0xffffff); // snow on the sill
  // shutters (desert) / planter box
  if (style === 'desert') {
    const sc = [0x1e6f8a, 0x2f7d4f, 0x9a3b2a, 0x3b5fa8][Math.floor(rnd() * 4)];
    for (const s of [-1, 1]) {
      const q = (along === 'x' ? [sx + s * (W / 2 + 0.24), sz] : [sx, sz + s * (W / 2 + 0.24)]);
      const [qx, qz] = [q[0] - n[0] * 0.05, q[1] - n[1] * 0.05];
      wide(0.42, H, 0.04, qx, cy, qz, sc);
      for (let j = 1; j < 5; j++) wide(0.38, 0.02, 0.05, qx, y + (H / 5) * j, qz, shade(sc, 0.7));
    }
  }
  if (rnd() < 0.25 && style !== 'harbor') {
    const [bx, bz] = out(0.2);
    wide(W - 0.1, 0.18, 0.22, bx, y - 0.14, bz, 0x6b4a2b);
    for (let j = 0; j < 4; j++) {
      const off = -W / 2 + 0.15 + j * (W - 0.3) / 3;
      const q = along === 'x' ? [bx + off, bz] : [bx, bz + off];
      k.sphere(0.1, q[0], y + 0.02, q[1], style === 'manor' ? 0x3f2a4f : [0xd9465f, 0xf59e0b, 0x22a06b][j % 3], 6, 4);
    }
  }
}

// ------------------------------------------------------------------ ground scatter items
function scatter(k, style, x, y, z, mat, rnd) {
  const r = (a, b) => a + rnd() * (b - a);
  const rot = r(0, Math.PI);
  const roll = rnd();
  if (style === 'desert') {
    if (mat === 'cobble' || mat === 'tiles') {
      if (roll < 0.5) k.box(r(0.1, 0.25), 0.05, r(0.1, 0.25), x, y + 0.025, z, 0xa8916c, 0, rot, 0); // loose stone
      else k.box(r(0.15, 0.3), 0.03, r(0.15, 0.3), x, y + 0.015, z, 0x8b6f4e, 0, rot, 0); // pottery shard
    } else if (roll < 0.45) {
      const s = r(0.12, 0.38);
      k.sphere(s, x, y + s * 0.3, z, rnd() < 0.5 ? 0xa0805a : 0x8c6d4b, 6, 4, 1, 0.6, r(0.8, 1.3)); // rock
    } else if (roll < 0.8) {
      for (let i = 0; i < 4; i++) k.cone(0.05, r(0.25, 0.5), x + r(-0.15, 0.15), y + 0.15, z + r(-0.15, 0.15), rnd() < 0.5 ? 0x8a8a3c : 0x6f7a33, 4, r(-0.5, 0.5), 0, r(-0.5, 0.5)); // dry grass
    } else k.sphere(0.22, x, y + 0.2, z, 0x9a7a4a, 5, 4, 1, 0.85, 1); // tumbleweed
  } else if (style === 'snow') {
    if (roll < 0.4) {
      const s = r(0.15, 0.45);
      k.sphere(s, x, y + s * 0.25, z, 0x6b7280, 6, 4, 1, 0.55, 1.2);
      k.sphere(s * 0.85, x, y + s * 0.45, z, 0xf8fafc, 6, 4, 1, 0.35, 1.1);
    } else if (roll < 0.85) k.sphere(r(0.3, 0.8), x, y, z, 0xf1f5f9, 8, 4, 1, 0.28, r(0.8, 1.5)); // snow drift
    else for (let i = 0; i < 3; i++) k.cone(0.03, r(0.2, 0.35), x + r(-0.1, 0.1), y + 0.1, z + r(-0.1, 0.1), 0x5b6b3a, 4); // grass poking through
  } else if (style === 'harbor') {
    if (roll < 0.3) k.box(r(0.2, 0.5), 0.02, r(0.05, 0.15), x, y + 0.01, z, 0x2b2b2b, 0, rot, 0); // debris
    else if (roll < 0.5) k.cyl(0.035, 0.035, 0.12, x, y + 0.06, z, pick3(rnd, 0xb91c1c, 0x1d4ed8, 0x4d7c0f), 6, Math.PI / 2, rot, 0); // can
    else if (roll < 0.7) k.box(0.3, 0.2, 0.25, x, y + 0.1, z, 0xa8835a, 0, rot, 0); // cardboard box
    else if (roll < 0.85) { k.cyl(0.32, 0.32, 0.22, x, y + 0.11, z, 0x18181b, 10); k.cyl(0.18, 0.18, 0.23, x, y + 0.11, z, 0x3f3f46, 10); } // tyre
    else k.box(r(0.3, 0.6), 0.04, 0.08, x, y + 0.02, z, 0x7c5a3a, 0, rot, 0); // plank
  } else if (style === 'manor') {
    if (roll < 0.5) for (let i = 0; i < 5; i++) k.cone(0.04, r(0.2, 0.42), x + r(-0.2, 0.2), y + 0.12, z + r(-0.2, 0.2), rnd() < 0.5 ? 0x24402a : 0x2f5233, 4, r(-0.4, 0.4), 0, r(-0.4, 0.4)); // tall grass
    else if (roll < 0.7) { k.cyl(0.03, 0.04, 0.12, x, y + 0.06, z, 0xe7e5e4, 5); k.sphere(0.09, x, y + 0.13, z, rnd() < 0.5 ? 0x7f1d1d : 0x92400e, 7, 4, 1, 0.5, 1); } // mushroom
    else if (roll < 0.9) k.box(r(0.1, 0.2), 0.01, r(0.08, 0.15), x, y + 0.005, z, pick3(rnd, 0x7c2d12, 0x92400e, 0x713f12), 0, rot, 0); // leaf
    else k.sphere(0.2, x, y + 0.12, z, 0x4b5563, 6, 4, 1, 0.6, 1.2); // stone
  }
}
const pick3 = (rnd, a, b, c) => [a, b, c][Math.floor(rnd() * 3) % 3];

// ------------------------------------------------------------------ decals
let blobTex = null;
function decalMesh(list, style) {
  if (!blobTex) {
    const c = document.createElement('canvas');
    c.width = c.height = 128;
    const g = c.getContext('2d');
    const img = g.createImageData(128, 128);
    for (let y = 0; y < 128; y++) for (let x = 0; x < 128; x++) {
      const dx = (x - 64) / 64, dy = (y - 64) / 64;
      const d = Math.sqrt(dx * dx + dy * dy);
      const n = Math.sin(x * 0.31) * Math.sin(y * 0.27) * 0.15 + Math.sin(x * 0.11 + y * 0.07) * 0.2 + (Math.random() - 0.5) * 0.25;
      const a = Math.max(0, Math.min(1, (1 - d) * 1.6 + n - 0.2));
      const i = (y * 128 + x) * 4;
      img.data[i] = img.data[i + 1] = img.data[i + 2] = 255;
      img.data[i + 3] = Math.round(a * a * 255);
    }
    g.putImageData(img, 0, 0);
    blobTex = new GL.CanvasTexture(c);
  }
  const pos = [], uv = [], col = [], idx = [];
  const dark = { desert: 0x7a5a36, snow: 0xb8c6d4, harbor: 0x101010, manor: 0x1a2416 }[style] || 0x333333;
  const light = { desert: 0xf3dfb5, snow: 0xffffff, harbor: 0x4a4a48, manor: 0x3a4a2c }[style] || 0x666666;
  for (const d of list) {
    const c = new GL.Color(d.dark ? dark : light);
    const cs = Math.cos(d.rot) * d.s, sn = Math.sin(d.rot) * d.s;
    const base = pos.length / 3;
    for (const [u, v] of [[-1, -1], [1, -1], [1, 1], [-1, 1]]) {
      pos.push(d.x + u * cs - v * sn, d.y, d.z + u * sn + v * cs);
      uv.push((u + 1) / 2, (v + 1) / 2);
      col.push(c.r, c.g, c.b);
    }
    idx.push(base, base + 2, base + 1, base, base + 3, base + 2);
  }
  const geo = new GL.BufferGeometry();
  geo.setAttribute('position', new GL.Float32BufferAttribute(pos, 3));
  geo.setAttribute('uv', new GL.Float32BufferAttribute(uv, 2));
  geo.setAttribute('color', new GL.Float32BufferAttribute(col, 3));
  geo.setIndex(idx);
  geo.computeVertexNormals();
  const mat = new GL.MeshStandardMaterial({ vertexColors: true, alphaMap: blobTex, transparent: true, opacity: style === 'harbor' ? 0.55 : 0.4, depthWrite: false, roughness: 1, polygonOffset: true, polygonOffsetFactor: -2 });
  mat.userData.owned = true;
  const m = new GL.Mesh(geo, mat);
  m.receiveShadow = true;
  m.renderOrder = 1;
  return m;
}

// ------------------------------------------------------------------ horizon ground
function horizonGround(view, theme, half) {
  const ground = theme.ground || 'sand';
  const water = view.data.water?.[0];
  const x1 = water ? water.x0 + 0.5 : 600;
  const geo = new GL.PlaneGeometry(x1 + 600, 1200, 1, 1);
  geo.rotateX(-Math.PI / 2);
  geo.translate((x1 - 600) / 2, 0, 0);
  const s = materialScale(ground);
  const p = geo.attributes.position, uv = geo.attributes.uv;
  for (let i = 0; i < p.count; i++) uv.setXY(i, p.getX(i) / s, -p.getZ(i) / s);
  const m = new GL.Mesh(geo, material(ground));
  m.position.y = -0.04;
  m.receiveShadow = true;
  view.root.add(m);
  void half;
}

// ------------------------------------------------------------------ backdrops
function ring(half, rMin, rMax, r) {
  for (let k = 0; k < 40; k++) {
    const a = r(0, Math.PI * 2), d = r(rMin, rMax);
    const x = Math.cos(a) * d, z = Math.sin(a) * d;
    if (Math.abs(x) > half + 4 || Math.abs(z) > half + 4) return [x, z, a];
  }
  return [half + rMin, 0, 0];
}

function desertBackdrop(k, glow, half, r, pick, view) {
  let n = 0;
  // outskirts: a ring of adobe houses beyond the walls
  for (let i = 0; i < 46; i++) {
    const [x, z] = ring(half, half + 8, half + 38, r);
    const w = r(4, 9), d = r(4, 9), h = r(3, 7.5);
    const col = pick([0xd8b48a, 0xcfa67a, 0xe2c39a, 0xc79a6c]);
    const ry = pick([0, Math.PI / 2]) + r(-0.05, 0.05);
    k.boxB(w, h, d, x, 0, z, col, ry);
    k.boxB(w + 0.3, 0.3, d + 0.3, x, h, z, shade(col, 0.85), ry);
    for (let j = 0; j < 3; j++) k.box(0.7, 0.9, 0.05, x + r(-w / 3, w / 3), r(1, h - 1), z + d / 2 + 0.03, 0x3a2a1c, 0, ry, 0);
    if (r(0, 1) < 0.3) k.cyl(0.6, 1.2, r(1.5, 3), x + r(-1, 1), h + 1, z + r(-1, 1), 0xe8d0a8, 8); // dome / tower
    n++;
  }
  // minaret landmark
  k.cyl(1.1, 1.4, 22, -half - 16, 11, -half - 10, 0xe2c39a, 10);
  k.cyl(1.6, 1.6, 0.8, -half - 16, 18, -half - 10, 0xc79a6c, 10);
  k.cone(1.3, 3.5, -half - 16, 23.7, -half - 10, 0x2f7d6b, 10);
  // dunes and mesas
  for (let i = 0; i < 26; i++) {
    const [x, z] = ring(half, 70, 120, r);
    const s = r(12, 28);
    k.sphere(s, x, -s * 0.55, z, pick([0xe0c08e, 0xd6b37f, 0xe8cc98]), 12, 6, 1, 0.9, r(0.6, 1.4));
    n++;
  }
  // terraced mesas: stacked, shrinking, slightly offset tiers with darker strata bands
  for (let i = 0; i < 8; i++) {
    const [x, z] = ring(half, 105, 135, r);
    const rad = r(14, 28), col = pick([0xb5714a, 0xa8613c, 0xc27f55]);
    let y = 0, rr = rad, ox = 0, oz = 0;
    const tiers = 2 + Math.floor(r(0, 2.99));
    for (let t = 0; t < tiers; t++) {
      const h = r(5, 10);
      k.cyl(rr * 0.9, rr, h, x + ox, y + h / 2, z + oz, t % 2 ? col : shade(col, 0.88), 7, 0, r(0, 3), 0);
      k.cyl(rr * 0.91, rr * 0.91, 0.6, x + ox, y + h * 0.6, z + oz, shade(col, 0.7), 7);
      y += h; rr *= r(0.55, 0.75); ox += r(-2, 2); oz += r(-2, 2);
    }
    n++;
  }
  // palms outside the walls
  for (let i = 0; i < 14; i++) {
    const [x, z] = ring(half, half + 3, half + 16, r);
    view.decor({ kind: 'tree', type: 'palm', x, y: 0, z, h: r(4.5, 7) });
  }
  void glow;
  return n;
}

function harborBackdrop(k, glow, half, r, pick) {
  let n = 0;
  // industrial land side (west) and along the north/south ends
  for (let i = 0; i < 40; i++) {
    let x, z;
    do { [x, z] = ring(half, half + 6, half + 45, r); } while (x > 20);
    const w = r(8, 20), d = r(8, 18), h = r(5, 14);
    const col = pick([0x6b7280, 0x7c6f64, 0x4b5563, 0x8a5a44, 0x52606d]);
    k.boxB(w, h, d, x, 0, z, col);
    k.boxB(w + 0.4, 0.4, d + 0.4, x, h, z, shade(col, 0.75));
    for (let j = 0; j < 6; j++) {
      const gx = x + r(-w / 2 + 1, w / 2 - 1), gy = r(1.5, h - 1);
      if (r(0, 1) < 0.5) glow.box(1.2, 0.7, 0.05, gx, gy, z + d / 2 + 0.05, 0xffc47a);
      else k.box(1.2, 0.7, 0.05, gx, gy, z + d / 2 + 0.04, 0x1f2937);
    }
    if (r(0, 1) < 0.25) { k.cyl(0.6, 0.8, h + 10, x + w / 3, (h + 10) / 2, z, 0x9ca3af, 8); glow.sphere(0.35, x + w / 3, h + 10.3, z, 0xff3b30, 6, 4); }
    n++;
  }
  // city skyline far inland
  for (let i = 0; i < 34; i++) {
    const x = r(-150, -95), z = r(-110, 110);
    const w = r(8, 16), h = r(20, 65);
    k.boxB(w, h, w, x, 0, z, pick([0x2f3542, 0x384152, 0x293241]));
    for (let j = 0; j < 10; j++) glow.box(w * 0.7, 0.5, 0.1, x, r(3, h - 2), z + w / 2 + 0.06, pick([0xffd28a, 0xfff1c1, 0x9ecbff]));
    glow.sphere(0.5, x, h + 0.6, z, 0xff3b30, 6, 4);
  }
  // ships at sea (east)
  for (let i = 0; i < 6; i++) {
    const x = r(55, 140), z = r(-120, 120), L = r(30, 60), Wd = L * 0.16;
    const hull = pick([0x7f1d1d, 0x1e3a8a, 0x1f2937, 0x14532d]);
    k.boxB(Wd, 3.5, L, x, -1, z, hull);
    k.boxB(Wd * 0.9, 0.4, L * 0.95, x, 2.5, z, 0x9ca3af);
    for (let c = 0; c < 6; c++) {
      for (let s = 0; s < 2; s++) k.boxB(Wd * 0.8, 2.4, L * 0.11, x, 2.9 + s * 2.45, z - L * 0.35 + c * L * 0.12, pick([0xb3261e, 0x1d4ed8, 0x15803d, 0xd4a017, 0xea580c]));
    }
    k.boxB(Wd * 0.8, 7, L * 0.1, x, 2.9, z + L * 0.42, 0xe5e7eb);
    glow.box(Wd * 0.7, 0.5, 0.1, x, 8.5, z + L * 0.36, 0xfff1c1);
    n++;
  }
  // lighthouse on a rock
  k.sphere(9, 95, -4, -70, 0x3f3f46, 10, 6, 1, 0.6, 1);
  k.cyl(2, 3, 18, 95, 10, -70, 0xf8fafc, 12);
  k.cyl(2.05, 2.55, 3, 95, 6, -70, 0xb91c1c, 12);
  k.cyl(2.05, 2.15, 3, 95, 14, -70, 0xb91c1c, 12);
  glow.cyl(1.3, 1.3, 2, 95, 20, -70, 0xfff3c4, 10);
  k.cone(2.2, 2.5, 95, 22.3, -70, 0x111827, 12);
  // dock cranes beyond the north and south bounds
  for (const zz of [-half - 18, half + 18]) {
    for (const xx of [8, 22]) {
      k.box(1, 26, 1, xx - 3, 13, zz - 3, 0xf59e0b); k.box(1, 26, 1, xx + 3, 13, zz - 3, 0xf59e0b);
      k.box(1, 26, 1, xx - 3, 13, zz + 3, 0xf59e0b); k.box(1, 26, 1, xx + 3, 13, zz + 3, 0xf59e0b);
      k.box(40, 1.6, 2, xx + 12, 26, zz, 0xf59e0b);
      k.box(4, 3, 4, xx, 28, zz, 0x374151);
      glow.sphere(0.3, xx + 31, 27, zz, 0xff3b30, 6, 4);
    }
  }
  return n;
}

function snowBackdrop(k, half, r, pick) {
  let n = 0;
  // mountain range
  for (let i = 0; i < 22; i++) {
    const [x, z] = ring(half, 85, 125, r);
    const rad = r(25, 50), h = r(35, 75);
    const rock = pick([0x5b6573, 0x4b5563, 0x667085]);
    k.cone(rad, h, x, h / 2 - 2, z, rock, 9, 0, r(0, 3), 0);
    k.cone(rad * 0.45, h * 0.45, x, h - h * 0.225 - 2 + 0.3, z, 0xf8fafc, 9, 0, r(0, 3), 0);
    n++;
  }
  // forest ring of snowy pines
  for (let i = 0; i < 150; i++) {
    const [x, z] = ring(half, half + 2, half + 30, r);
    const h = r(5, 11);
    k.cyl(0.18, 0.28, h * 0.35, x, h * 0.17, z, 0x4a3426, 6);
    for (let j = 0; j < 3; j++) {
      const y = h * 0.28 + j * h * 0.22;
      k.cone(h * (0.24 - j * 0.05), h * 0.36, x, y + h * 0.15, z, j % 2 ? 0x1f4d2b : 0x24583a, 7);
      k.cone(h * (0.2 - j * 0.05), h * 0.08, x, y + h * 0.3, z, 0xf1f5f9, 7);
    }
    n++;
  }
  // snow banks hugging the map edge
  for (let i = 0; i < 40; i++) {
    const [x, z] = ring(half, half + 0.5, half + 4, r);
    k.sphere(r(2, 4.5), x, -0.6, z, 0xf8fafc, 10, 5, 1, 0.6, 1.4);
  }
  return n;
}

function manorBackdrop(k, glow, half, r, pick) {
  let n = 0;
  // dead woods
  for (let i = 0; i < 110; i++) {
    const [x, z] = ring(half, half + 2, half + 26, r);
    const h = r(5, 10), col = pick([0x2a2320, 0x221c19, 0x30261f]);
    k.cyl(0.15, 0.3, h, x, h / 2, z, col, 6);
    for (let j = 0; j < 4; j++) {
      const a = r(0, Math.PI * 2), y = h * r(0.45, 0.9), L = r(1.2, 2.6);
      k.cyl(0.03, 0.08, L, x + Math.cos(a) * L * 0.4, y + L * 0.3, z + Math.sin(a) * L * 0.4, col, 4, Math.sin(a) * 0.9, 0, -Math.cos(a) * 0.9);
    }
    n++;
  }
  // graveyard just outside the grounds
  for (let i = 0; i < 40; i++) {
    const [x, z] = ring(half, half + 2, half + 9, r);
    if (r(0, 1) < 0.6) {
      k.boxB(0.6, r(0.7, 1.1), 0.16, x, 0, z, 0x6b6b6b, r(-0.2, 0.2));
    } else {
      k.boxB(0.12, 1.3, 0.12, x, 0, z, 0x5b5b5b);
      k.box(0.6, 0.12, 0.12, x, 0.95, z, 0x5b5b5b);
    }
  }
  // iron fence along the boundary
  for (const s of [-1, 1]) {
    for (let t = -half; t <= half; t += 0.5) {
      k.boxB(0.05, 1.8, 0.05, t, 0, s * (half + 0.6), 0x111114);
      k.boxB(0.05, 1.8, 0.05, s * (half + 0.6), 0, t, 0x111114);
    }
    k.box(half * 2, 0.06, 0.06, 0, 1.6, s * (half + 0.6), 0x111114);
    k.box(0.06, 0.06, half * 2, s * (half + 0.6), 1.6, 0, 0x111114);
  }
  // hills and a distant chapel with a lit window
  for (let i = 0; i < 12; i++) {
    const [x, z] = ring(half, 50, 75, r);
    k.sphere(r(14, 26), x, -8, z, 0x0f1a14, 10, 6, 1, 0.7, 1);
  }
  const cx = -half - 22, cz = -half - 14;
  k.boxB(8, 7, 14, cx, 0, cz, 0x2b2b30);
  k.boxB(3.5, 16, 3.5, cx, 0, cz + 7, 0x26262b);
  k.cone(2.8, 6, cx, 19, cz + 7, 0x1a1a1e, 4, 0, Math.PI / 4, 0);
  glow.box(0.8, 1.6, 0.1, cx, 11, cz + 8.8, 0xffb35c);
  glow.box(1.2, 2.2, 0.1, cx + 2.5, 3.5, cz + 7.06, 0xffa040);
  return n;
}
