// Curved / sloped map shapes (smooth ramps, columns, domes, arches, pitched roofs, spires).
// Each shape is a real mesh with world-space texture coordinates so it tiles exactly like the
// box geometry next to it; all shapes of one material are merged into a single draw call.
import * as GL from '../gl/index.js';
import { mergeGeometries } from '../gl/index.js';
import { material, materialScale } from './textures.js';

function wedgeGeo(d) {
  // sloped top through the middle of the collision step tops, vertical back, two sides
  const L = d.run, W = d.w / 2, y0 = d.lip, y1 = d.rise + d.lip;
  // local frame: ramp climbs along +z from z=0 to z=L, spans x in [-W, W], bottom at y=0
  const P = {
    a: [-W, 0, 0], b: [W, 0, 0], c: [W, 0, L], e: [-W, 0, L],
    ta: [-W, y0, 0], tb: [W, y0, 0], tc: [W, y1, L], te: [-W, y1, L],
  };
  const tris = [
    [P.ta, P.te, P.tc], [P.ta, P.tc, P.tb], // top
    [P.e, P.c, P.tc], [P.e, P.tc, P.te], // back (high end)
    [P.a, P.e, P.te], [P.a, P.te, P.ta], // left side
    [P.b, P.tb, P.tc], [P.b, P.tc, P.c], // right side
    [P.a, P.ta, P.tb], [P.a, P.tb, P.b], // front lip
  ];
  const pos = [];
  for (const t of tris) for (const v of t) pos.push(...v);
  const g = new GL.BufferGeometry();
  g.setAttribute('position', new GL.Float32BufferAttribute(pos, 3));
  const rot = { pz: 0, nz: Math.PI, px: Math.PI / 2, nx: -Math.PI / 2 }[d.dir] || 0;
  g.rotateY(rot);
  g.translate(d.x, d.y, d.z);
  return g;
}

function archGeo(d) {
  const w = d.w, H = d.h, r = w / 2;
  const s = new GL.Shape();
  s.moveTo(-r, 0); s.lineTo(-r, H); s.lineTo(r, H); s.lineTo(r, 0);
  const N = 18;
  for (let i = 1; i < N; i++) { const a = (i / N) * Math.PI; s.lineTo(Math.cos(a) * r, Math.sin(a) * r); }
  s.lineTo(-r, 0);
  const g = new GL.ExtrudeGeometry(s, { depth: d.d, bevelEnabled: false, curveSegments: 1 });
  g.translate(0, 0, -d.d / 2);
  if (d.axis === 'z') g.rotateY(Math.PI / 2);
  g.translate(d.x, d.y, d.z);
  return g;
}

function prismGeo(d) {
  // ridge along z in local space: triangle across x, extruded along z
  const span = d.axis === 'x' ? d.d : d.w, len = d.axis === 'x' ? d.w : d.d;
  const s = new GL.Shape();
  const ov = 0.35; // eaves overhang
  s.moveTo(-span / 2 - ov, -0.12); s.lineTo(span / 2 + ov, -0.12); s.lineTo(0, d.h); s.lineTo(-span / 2 - ov, -0.12);
  const g = new GL.ExtrudeGeometry(s, { depth: len + 0.5, bevelEnabled: false });
  g.translate(0, 0, -(len + 0.5) / 2);
  if (d.axis === 'x') g.rotateY(Math.PI / 2);
  g.translate(d.x, d.y, d.z);
  return g;
}

function shapeGeo(d) {
  switch (d.shape) {
    case 'wedge': return wedgeGeo(d);
    case 'cyl': { const g = new GL.CylinderGeometry(d.rt, d.rb, d.h, d.seg, 1); g.translate(d.x, d.y + d.h / 2, d.z); return g; }
    case 'dome': { const g = new GL.SphereGeometry(d.r, 20, 8, 0, Math.PI * 2, 0, Math.PI / 2); g.scale(1, d.sy, 1); g.translate(d.x, d.y, d.z); return g; }
    case 'cone': { const g = new GL.ConeGeometry(d.r, d.h, d.seg, 1); g.translate(d.x, d.y + d.h / 2, d.z); return g; }
    case 'arch': return archGeo(d);
    case 'prism': return prismGeo(d);
  }
  return null;
}

/** World-space UVs: round shapes wrap around their axis, flat faces project onto their plane. */
function worldUV(g, d, scale) {
  const p = g.attributes.position, n = g.attributes.normal;
  const uv = new Float32Array(p.count * 2);
  const round = d.shape === 'cyl' || d.shape === 'dome' || d.shape === 'cone';
  for (let i = 0; i < p.count; i++) {
    const x = p.getX(i), y = p.getY(i), z = p.getZ(i);
    const nx = Math.abs(n.getX(i)), ny = Math.abs(n.getY(i)), nz = Math.abs(n.getZ(i));
    let u, v;
    if (round && ny < 0.75) {
      const a = Math.atan2(z - d.z, x - d.x);
      u = (a * (d.r || d.rb || 1)) / scale; v = y / scale;
    } else if (ny >= nx && ny >= nz) { u = x / scale; v = -z / scale; }
    else if (nx >= nz) { u = -z / scale; v = y / scale; }
    else { u = x / scale; v = y / scale; }
    uv[i * 2] = u; uv[i * 2 + 1] = v;
  }
  g.setAttribute('uv', new GL.BufferAttribute(uv, 2));
}

export function buildMapShapes(view, list) {
  const byMat = new Map();
  for (const d of list) {
    let g = shapeGeo(d);
    if (!g) continue;
    if (g.index) g = g.toNonIndexed();
    g.deleteAttribute('uv');
    g.computeVertexNormals();
    worldUV(g, d, materialScale(d.mat));
    if (!byMat.has(d.mat)) byMat.set(d.mat, []);
    byMat.get(d.mat).push(g);
  }
  for (const [mat, geos] of byMat) {
    const merged = mergeGeometries(geos, false);
    for (const g of geos) g.dispose();
    const mesh = new GL.Mesh(merged, material(mat));
    mesh.castShadow = true;
    mesh.receiveShadow = true;
    mesh.matrixAutoUpdate = false;
    mesh.updateMatrix();
    view.root.add(mesh);
  }
}
