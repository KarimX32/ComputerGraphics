// BoomGL engine — procedural mesh generators. Each builds position / normal / uv arrays
// (and an index) on the CPU. Conventions: Y up, front faces wound counter-clockwise,
// cylinders start at +Z and sweep toward +X, planes face +Z.
import { Vector2, Vector3 } from './math.js';
import { BufferGeometry, BufferAttribute, Float32BufferAttribute } from './core.js';

function finish(g, pos, nor, uv, idx) {
  g.setAttribute('position', new Float32BufferAttribute(pos, 3));
  g.setAttribute('normal', new Float32BufferAttribute(nor, 3));
  g.setAttribute('uv', new Float32BufferAttribute(uv, 2));
  if (idx) g.setIndex(idx);
  return g;
}

// ------------------------------------------------------------------ box
export class BoxGeometry extends BufferGeometry {
  constructor(width = 1, height = 1, depth = 1, ws = 1, hs = 1, ds = 1) {
    super();
    ws = Math.floor(ws); hs = Math.floor(hs); ds = Math.floor(ds);
    const pos = [], nor = [], uv = [], idx = [];
    let n = 0;
    const vec = { x: 0, y: 0, z: 0 };
    // one grid per face: u/v are the in-plane axes, w the axis the face looks along
    const plane = (u, v, w, udir, vdir, W, H, D, gx, gy) => {
      const sw = W / gx, sh = H / gy;
      let count = 0;
      for (let iy = 0; iy <= gy; iy++) {
        const y = iy * sh - H / 2;
        for (let ix = 0; ix <= gx; ix++) {
          const x = ix * sw - W / 2;
          vec[u] = x * udir; vec[v] = y * vdir; vec[w] = D / 2;
          pos.push(vec.x, vec.y, vec.z);
          vec[u] = 0; vec[v] = 0; vec[w] = D > 0 ? 1 : -1;
          nor.push(vec.x, vec.y, vec.z);
          uv.push(ix / gx, 1 - iy / gy);
          count++;
        }
      }
      for (let iy = 0; iy < gy; iy++) {
        for (let ix = 0; ix < gx; ix++) {
          const a = n + ix + (gx + 1) * iy, b = n + ix + (gx + 1) * (iy + 1);
          const c = n + ix + 1 + (gx + 1) * (iy + 1), d = n + ix + 1 + (gx + 1) * iy;
          idx.push(a, b, d, b, c, d);
        }
      }
      n += count;
    };
    plane('z', 'y', 'x', -1, -1, depth, height, width, ds, hs);
    plane('z', 'y', 'x', 1, -1, depth, height, -width, ds, hs);
    plane('x', 'z', 'y', 1, 1, width, depth, height, ws, ds);
    plane('x', 'z', 'y', 1, -1, width, depth, -height, ws, ds);
    plane('x', 'y', 'z', 1, -1, width, height, depth, ws, hs);
    plane('x', 'y', 'z', -1, -1, width, height, -depth, ws, hs);
    finish(this, pos, nor, uv, idx);
  }
}

// ------------------------------------------------------------------ plane (XY, facing +Z)
export class PlaneGeometry extends BufferGeometry {
  constructor(width = 1, height = 1, ws = 1, hs = 1) {
    super();
    const gx = Math.floor(ws), gy = Math.floor(hs);
    const pos = [], nor = [], uv = [], idx = [];
    for (let iy = 0; iy <= gy; iy++) {
      const y = (iy * height) / gy - height / 2;
      for (let ix = 0; ix <= gx; ix++) {
        const x = (ix * width) / gx - width / 2;
        pos.push(x, -y, 0); nor.push(0, 0, 1); uv.push(ix / gx, 1 - iy / gy);
      }
    }
    for (let iy = 0; iy < gy; iy++) {
      for (let ix = 0; ix < gx; ix++) {
        const a = ix + (gx + 1) * iy, b = ix + (gx + 1) * (iy + 1), c = ix + 1 + (gx + 1) * (iy + 1), d = ix + 1 + (gx + 1) * iy;
        idx.push(a, b, d, b, c, d);
      }
    }
    finish(this, pos, nor, uv, idx);
  }
}

// ------------------------------------------------------------------ sphere (latitude/longitude grid)
export class SphereGeometry extends BufferGeometry {
  constructor(radius = 1, ws = 32, hs = 16, phiStart = 0, phiLength = Math.PI * 2, thetaStart = 0, thetaLength = Math.PI) {
    super();
    ws = Math.max(3, Math.floor(ws)); hs = Math.max(2, Math.floor(hs));
    const thetaEnd = Math.min(thetaStart + thetaLength, Math.PI);
    const pos = [], nor = [], uv = [], idx = [], grid = [];
    let index = 0;
    for (let iy = 0; iy <= hs; iy++) {
      const row = [], v = iy / hs;
      let uOff = 0;
      if (iy === 0 && thetaStart === 0) uOff = 0.5 / ws;
      else if (iy === hs && thetaEnd === Math.PI) uOff = -0.5 / ws;
      for (let ix = 0; ix <= ws; ix++) {
        const u = ix / ws;
        const st = Math.sin(thetaStart + v * thetaLength);
        const x = -radius * Math.cos(phiStart + u * phiLength) * st;
        const y = radius * Math.cos(thetaStart + v * thetaLength);
        const z = radius * Math.sin(phiStart + u * phiLength) * st;
        pos.push(x, y, z);
        const l = Math.hypot(x, y, z) || 1;
        nor.push(x / l, y / l, z / l);
        uv.push(u + uOff, 1 - v);
        row.push(index++);
      }
      grid.push(row);
    }
    for (let iy = 0; iy < hs; iy++) {
      for (let ix = 0; ix < ws; ix++) {
        const a = grid[iy][ix + 1], b = grid[iy][ix], c = grid[iy + 1][ix], d = grid[iy + 1][ix + 1];
        if (iy !== 0 || thetaStart > 0) idx.push(a, b, d);
        if (iy !== hs - 1 || thetaEnd < Math.PI) idx.push(b, c, d);
      }
    }
    finish(this, pos, nor, uv, idx);
  }
}

// ------------------------------------------------------------------ cylinder / cone
export class CylinderGeometry extends BufferGeometry {
  constructor(radiusTop = 1, radiusBottom = 1, height = 1, radialSegments = 32, heightSegments = 1, openEnded = false, thetaStart = 0, thetaLength = Math.PI * 2) {
    super();
    const rs = Math.floor(radialSegments), hsg = Math.floor(heightSegments), half = height / 2;
    const pos = [], nor = [], uv = [], idx = [];
    let index = 0;
    // side wall
    const grid = [];
    const slope = (radiusBottom - radiusTop) / height;
    for (let y = 0; y <= hsg; y++) {
      const row = [], v = y / hsg, r = v * (radiusBottom - radiusTop) + radiusTop;
      for (let x = 0; x <= rs; x++) {
        const u = x / rs, th = u * thetaLength + thetaStart, s = Math.sin(th), c = Math.cos(th);
        pos.push(r * s, -v * height + half, r * c);
        const l = Math.hypot(s, slope, c);
        nor.push(s / l, slope / l, c / l);
        uv.push(u, 1 - v);
        row.push(index++);
      }
      grid.push(row);
    }
    for (let x = 0; x < rs; x++) {
      for (let y = 0; y < hsg; y++) {
        const a = grid[y][x], b = grid[y + 1][x], c = grid[y + 1][x + 1], d = grid[y][x + 1];
        if (radiusTop > 0 || y !== 0) idx.push(a, b, d);
        if (radiusBottom > 0 || y !== hsg - 1) idx.push(b, c, d);
      }
    }
    // end caps: a fan around a centre vertex per segment (so each wedge gets its own uv centre)
    const cap = (top) => {
      const r = top ? radiusTop : radiusBottom, sign = top ? 1 : -1;
      const c0 = index;
      for (let x = 1; x <= rs; x++) { pos.push(0, half * sign, 0); nor.push(0, sign, 0); uv.push(0.5, 0.5); index++; }
      const e0 = index;
      for (let x = 0; x <= rs; x++) {
        const th = (x / rs) * thetaLength + thetaStart, s = Math.sin(th), c = Math.cos(th);
        pos.push(r * s, half * sign, r * c); nor.push(0, sign, 0); uv.push(c * 0.5 + 0.5, s * 0.5 * sign + 0.5);
        index++;
      }
      for (let x = 0; x < rs; x++) {
        const c = c0 + x, i = e0 + x;
        if (top) idx.push(i, i + 1, c); else idx.push(i + 1, i, c);
      }
    };
    if (!openEnded) { if (radiusTop > 0) cap(true); if (radiusBottom > 0) cap(false); }
    finish(this, pos, nor, uv, idx);
  }
}

export class ConeGeometry extends CylinderGeometry {
  constructor(radius = 1, height = 1, radialSegments = 32, heightSegments = 1, openEnded = false, thetaStart = 0, thetaLength = Math.PI * 2) {
    super(0, radius, height, radialSegments, heightSegments, openEnded, thetaStart, thetaLength);
  }
}

// ------------------------------------------------------------------ flat discs (XY, facing +Z)
export class CircleGeometry extends BufferGeometry {
  constructor(radius = 1, segments = 32, thetaStart = 0, thetaLength = Math.PI * 2) {
    super();
    segments = Math.max(3, segments);
    const pos = [0, 0, 0], nor = [0, 0, 1], uv = [0.5, 0.5], idx = [];
    for (let s = 0; s <= segments; s++) {
      const a = thetaStart + (s / segments) * thetaLength;
      const x = radius * Math.cos(a), y = radius * Math.sin(a);
      pos.push(x, y, 0); nor.push(0, 0, 1); uv.push((x / radius + 1) / 2, (y / radius + 1) / 2);
    }
    for (let i = 1; i <= segments; i++) idx.push(i, i + 1, 0);
    finish(this, pos, nor, uv, idx);
  }
}

export class RingGeometry extends BufferGeometry {
  constructor(inner = 0.5, outer = 1, thetaSegments = 32, phiSegments = 1, thetaStart = 0, thetaLength = Math.PI * 2) {
    super();
    thetaSegments = Math.max(3, thetaSegments); phiSegments = Math.max(1, phiSegments);
    const pos = [], nor = [], uv = [], idx = [];
    let r = inner;
    const step = (outer - inner) / phiSegments;
    for (let j = 0; j <= phiSegments; j++) {
      for (let i = 0; i <= thetaSegments; i++) {
        const a = thetaStart + (i / thetaSegments) * thetaLength;
        const x = r * Math.cos(a), y = r * Math.sin(a);
        pos.push(x, y, 0); nor.push(0, 0, 1); uv.push((x / outer + 1) / 2, (y / outer + 1) / 2);
      }
      r += step;
    }
    for (let j = 0; j < phiSegments; j++) {
      const lvl = j * (thetaSegments + 1);
      for (let i = 0; i < thetaSegments; i++) {
        const a = i + lvl, b = a + thetaSegments + 1, c = a + thetaSegments + 2, d = a + 1;
        idx.push(a, b, d, b, c, d);
      }
    }
    finish(this, pos, nor, uv, idx);
  }
}

// ------------------------------------------------------------------ torus (ring in the XY plane)
export class TorusGeometry extends BufferGeometry {
  constructor(radius = 1, tube = 0.4, radialSegments = 12, tubularSegments = 48, arc = Math.PI * 2) {
    super();
    const pos = [], nor = [], uv = [], idx = [];
    for (let j = 0; j <= radialSegments; j++) {
      for (let i = 0; i <= tubularSegments; i++) {
        const u = (i / tubularSegments) * arc, v = (j / radialSegments) * Math.PI * 2;
        const x = (radius + tube * Math.cos(v)) * Math.cos(u), y = (radius + tube * Math.cos(v)) * Math.sin(u), z = tube * Math.sin(v);
        pos.push(x, y, z);
        const nx = x - radius * Math.cos(u), ny = y - radius * Math.sin(u), l = Math.hypot(nx, ny, z) || 1;
        nor.push(nx / l, ny / l, z / l);
        uv.push(i / tubularSegments, j / radialSegments);
      }
    }
    for (let j = 1; j <= radialSegments; j++) {
      for (let i = 1; i <= tubularSegments; i++) {
        const a = (tubularSegments + 1) * j + i - 1, b = (tubularSegments + 1) * (j - 1) + i - 1;
        const c = (tubularSegments + 1) * (j - 1) + i, d = (tubularSegments + 1) * j + i;
        idx.push(a, b, d, b, c, d);
      }
    }
    finish(this, pos, nor, uv, idx);
  }
}

// ------------------------------------------------------------------ icosphere
export class IcosahedronGeometry extends BufferGeometry {
  constructor(radius = 1, detail = 0) {
    super();
    const t = (1 + Math.sqrt(5)) / 2;
    const V = [-1, t, 0, 1, t, 0, -1, -t, 0, 1, -t, 0, 0, -1, t, 0, 1, t, 0, -1, -t, 0, 1, -t, t, 0, -1, t, 0, 1, -t, 0, -1, -t, 0, 1];
    const F = [0, 11, 5, 0, 5, 1, 0, 1, 7, 0, 7, 10, 0, 10, 11, 1, 5, 9, 5, 11, 4, 11, 10, 2, 10, 7, 6, 7, 1, 8, 3, 9, 4, 3, 4, 2, 3, 2, 6, 3, 6, 8, 3, 8, 9, 4, 9, 5, 2, 4, 11, 6, 2, 10, 8, 6, 7, 9, 8, 1];
    const out = [];
    const vert = (i) => new Vector3(V[i * 3], V[i * 3 + 1], V[i * 3 + 2]);
    const cols = detail + 1;
    for (let f = 0; f < F.length; f += 3) {
      const a = vert(F[f]), b = vert(F[f + 1]), c = vert(F[f + 2]);
      // subdivide the triangle into a grid of (detail+1)^2 smaller ones
      const v = [];
      for (let i = 0; i <= cols; i++) {
        v[i] = [];
        const aj = a.clone().lerp(c, i / cols), bj = b.clone().lerp(c, i / cols), rows = cols - i;
        for (let j = 0; j <= rows; j++) v[i][j] = j === 0 && i === cols ? aj : aj.clone().lerp(bj, j / rows);
      }
      for (let i = 0; i < cols; i++) {
        for (let j = 0; j < 2 * (cols - i) - 1; j++) {
          const k = Math.floor(j / 2);
          if (j % 2 === 0) out.push(v[i][k + 1], v[i + 1][k], v[i][k]);
          else out.push(v[i][k + 1], v[i + 1][k + 1], v[i + 1][k]);
        }
      }
    }
    const pos = [], nor = [], uv = [];
    for (const p of out) {
      const n = p.clone().normalize();
      pos.push(n.x * radius, n.y * radius, n.z * radius);
      nor.push(n.x, n.y, n.z);
      uv.push(Math.atan2(n.z, -n.x) / (2 * Math.PI) + 0.5, Math.atan2(-n.y, Math.hypot(n.x, n.z)) / Math.PI + 0.5);
    }
    finish(this, pos, nor, uv, null);
    if (detail === 0) this.computeVertexNormals(); // faceted
  }
}

// ------------------------------------------------------------------ capsule (lathed profile around Y)
export class CapsuleGeometry extends BufferGeometry {
  constructor(radius = 1, length = 1, capSegments = 4, radialSegments = 8) {
    super();
    // profile from the bottom pole to the top pole: [x, y, nx, ny]
    const prof = [];
    for (let i = 0; i <= capSegments; i++) {
      const a = -Math.PI / 2 + (i / capSegments) * (Math.PI / 2);
      prof.push([Math.cos(a) * radius, -length / 2 + Math.sin(a) * radius, Math.cos(a), Math.sin(a)]);
    }
    for (let i = 0; i <= capSegments; i++) {
      const a = (i / capSegments) * (Math.PI / 2);
      prof.push([Math.cos(a) * radius, length / 2 + Math.sin(a) * radius, Math.cos(a), Math.sin(a)]);
    }
    const pos = [], nor = [], uv = [], idx = [];
    const total = length + Math.PI * radius;
    for (let j = 0; j < prof.length; j++) {
      const [px, py, nx, ny] = prof[j];
      for (let i = 0; i <= radialSegments; i++) {
        const phi = (i / radialSegments) * Math.PI * 2, s = Math.sin(phi), c = Math.cos(phi);
        pos.push(px * s, py, px * c);
        nor.push(nx * s, ny, nx * c);
        uv.push(i / radialSegments, (py + length / 2 + radius) / total);
      }
    }
    const w = radialSegments + 1;
    for (let j = 0; j < prof.length - 1; j++) {
      for (let i = 0; i < radialSegments; i++) {
        const a = j * w + i, b = a + 1, c = a + w, d = c + 1;
        idx.push(a, b, d, a, d, c);
      }
    }
    finish(this, pos, nor, uv, idx);
  }
}

// ------------------------------------------------------------------ 2D shapes + extrusion
export class Shape {
  constructor() { this.points = []; }
  moveTo(x, y) { this.points.length = 0; this.points.push(new Vector2(x, y)); return this; }
  lineTo(x, y) { this.points.push(new Vector2(x, y)); return this; }
  getPoints() { return this.points.map((p) => p.clone()); }
}

const area2 = (pts) => {
  let a = 0;
  for (let p = pts.length - 1, q = 0; q < pts.length; p = q++) a += pts[p].x * pts[q].y - pts[q].x * pts[p].y;
  return a / 2;
};

/** Ear-clipping triangulation of a simple counter-clockwise polygon. Returns index triples. */
export function triangulate(pts) {
  const n = pts.length;
  if (n < 3) return [];
  const V = Array.from({ length: n }, (_, i) => i);
  const tris = [];
  const cross = (a, b, c) => (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
  const inside = (p, a, b, c) => cross(a, b, p) >= 0 && cross(b, c, p) >= 0 && cross(c, a, p) >= 0;
  let guard = 0;
  while (V.length > 3 && guard++ < n * n) {
    let clipped = false;
    for (let i = 0; i < V.length; i++) {
      const i0 = V[(i + V.length - 1) % V.length], i1 = V[i], i2 = V[(i + 1) % V.length];
      const a = pts[i0], b = pts[i1], c = pts[i2];
      if (cross(a, b, c) <= 1e-12) continue; // reflex or degenerate corner
      let ear = true;
      for (const j of V) {
        if (j === i0 || j === i1 || j === i2) continue;
        if (inside(pts[j], a, b, c)) { ear = false; break; }
      }
      if (!ear) continue;
      tris.push(i0, i1, i2);
      V.splice(i, 1);
      clipped = true;
      break;
    }
    if (!clipped) break; // self-intersecting input: stop rather than loop forever
  }
  if (V.length === 3) tris.push(V[0], V[1], V[2]);
  return tris;
}

/** Shape in XY extruded from z=0 to z=depth, with both caps (no bevel). Triangle soup. */
export class ExtrudeGeometry extends BufferGeometry {
  constructor(shape, opts = {}) {
    super();
    const depth = opts.depth ?? 1;
    let pts = shape.getPoints();
    if (pts.length > 1 && pts[0].equals(pts[pts.length - 1])) pts.pop();
    if (area2(pts) < 0) pts.reverse(); // work counter-clockwise
    const tris = triangulate(pts);
    const pos = [], nor = [], uv = [];
    const push = (p, z, nx, ny, nz) => { pos.push(p.x, p.y, z); nor.push(nx, ny, nz); uv.push(p.x, p.y); };
    for (let i = 0; i < tris.length; i += 3) {
      const a = pts[tris[i]], b = pts[tris[i + 1]], c = pts[tris[i + 2]];
      push(a, depth, 0, 0, 1); push(b, depth, 0, 0, 1); push(c, depth, 0, 0, 1); // front cap
      push(a, 0, 0, 0, -1); push(c, 0, 0, 0, -1); push(b, 0, 0, 0, -1); // back cap, reversed
    }
    for (let i = 0; i < pts.length; i++) {
      const p = pts[i], q = pts[(i + 1) % pts.length];
      const dx = q.x - p.x, dy = q.y - p.y, l = Math.hypot(dx, dy) || 1, nx = dy / l, ny = -dx / l;
      push(p, 0, nx, ny, 0); push(q, 0, nx, ny, 0); push(q, depth, nx, ny, 0);
      push(p, 0, nx, ny, 0); push(q, depth, nx, ny, 0); push(p, depth, nx, ny, 0);
    }
    finish(this, pos, nor, uv, null);
  }
}

// ------------------------------------------------------------------ merging
/** Concatenate geometries that share the same attribute names into one buffer. */
export function mergeGeometries(list) {
  if (!list.length) return new BufferGeometry();
  const indexed = list.every((g) => g.index);
  if (!indexed) list = list.map((g) => (g.index ? g.toNonIndexed() : g));
  const names = Object.keys(list[0].attributes).filter((n) => list.every((g) => g.attributes[n]));
  const out = new BufferGeometry();
  for (const name of names) {
    const first = list[0].attributes[name];
    let len = 0;
    for (const g of list) len += g.attributes[name].array.length;
    const arr = new first.array.constructor(len);
    let off = 0;
    for (const g of list) { arr.set(g.attributes[name].array, off); off += g.attributes[name].array.length; }
    out.setAttribute(name, new BufferAttribute(arr, first.itemSize, first.normalized));
  }
  if (indexed) {
    const idx = [];
    let base = 0;
    for (const g of list) {
      for (const i of g.index.array) idx.push(i + base);
      base += g.attributes.position.count;
    }
    out.setIndex(idx);
  }
  return out;
}
