// Tiny helper to compose low-poly models out of primitives into ONE vertex-coloured geometry
// (one draw call per model).
import * as GL from '../gl/index.js';
import { mergeGeometries } from '../gl/index.js';

const _m = new GL.Matrix4();
const _q = new GL.Quaternion();
const _e = new GL.Euler();
const _s = new GL.Vector3();
const _p = new GL.Vector3();

export class Kit {
  constructor() { this.parts = []; }

  _add(geo, color, x, y, z, rx = 0, ry = 0, rz = 0, sx = 1, sy = 1, sz = 1) {
    const g = geo.index ? geo.toNonIndexed() : geo;
    _e.set(rx, ry, rz);
    _q.setFromEuler(_e);
    _m.compose(_p.set(x, y, z), _q, _s.set(sx, sy, sz));
    g.applyMatrix4(_m);
    const c = new GL.Color(color);
    const n = g.attributes.position.count;
    const col = new Float32Array(n * 3);
    for (let i = 0; i < n; i++) { col[i * 3] = c.r; col[i * 3 + 1] = c.g; col[i * 3 + 2] = c.b; }
    g.setAttribute('color', new GL.BufferAttribute(col, 3));
    if (!g.attributes.uv) g.setAttribute('uv', new GL.BufferAttribute(new Float32Array(n * 2), 2));
    this.parts.push(g);
    return this;
  }

  /** box with centre (x,y,z) */
  box(w, h, d, x, y, z, color, rx = 0, ry = 0, rz = 0) {
    return this._add(new GL.BoxGeometry(w, h, d), color, x, y, z, rx, ry, rz);
  }

  /** box sitting on y (bottom at y) */
  boxB(w, h, d, x, y, z, color, ry = 0) {
    return this.box(w, h, d, x, y + h / 2, z, color, 0, ry, 0);
  }

  cyl(rTop, rBot, h, x, y, z, color, seg = 10, rx = 0, ry = 0, rz = 0) {
    return this._add(new GL.CylinderGeometry(rTop, rBot, h, seg), color, x, y, z, rx, ry, rz);
  }

  sphere(r, x, y, z, color, ws = 10, hs = 8, sx = 1, sy = 1, sz = 1) {
    return this._add(new GL.SphereGeometry(r, ws, hs), color, x, y, z, 0, 0, 0, sx, sy, sz);
  }

  cone(r, h, x, y, z, color, seg = 10, rx = 0, ry = 0, rz = 0) {
    return this._add(new GL.ConeGeometry(r, h, seg), color, x, y, z, rx, ry, rz);
  }

  torus(r, t, x, y, z, color, rx = 0, ry = 0, rz = 0, seg = 16) {
    return this._add(new GL.TorusGeometry(r, t, 6, seg), color, x, y, z, rx, ry, rz);
  }

  geometry() {
    const g = mergeGeometries(this.parts, false);
    g.computeBoundingBox();
    g.computeBoundingSphere();
    for (const p of this.parts) p.dispose();
    this.parts = [];
    return g;
  }
}

const vcMats = new Map();
/** Shared vertex-colour material. */
export function vcMaterial(opts = {}) {
  const key = JSON.stringify(opts);
  if (vcMats.has(key)) return vcMats.get(key);
  const m = new GL.MeshStandardMaterial({ vertexColors: true, roughness: opts.rough ?? 0.75, metalness: opts.metal ?? 0.05, flatShading: opts.flat ?? true, emissive: opts.emissive ?? 0 });
  vcMats.set(key, m);
  return m;
}
