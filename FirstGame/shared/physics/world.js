// Static + dynamic collision world made of axis-aligned boxes with a uniform XZ grid broadphase.
// Box format: { min:[x,y,z], max:[x,y,z], mat:string, id:number, solid:true, prop?:propIndex }

const CELL = 4;

export function rayAABB(ox, oy, oz, idx, idy, idz, min, max, maxT) {
  let tmin = 0, tmax = maxT, nAxis = -1, nSign = 0;
  // X
  let t1 = (min[0] - ox) * idx, t2 = (max[0] - ox) * idx;
  let s = -1;
  if (t1 > t2) { const t = t1; t1 = t2; t2 = t; s = 1; }
  if (t1 > tmin) { tmin = t1; nAxis = 0; nSign = s; }
  if (t2 < tmax) tmax = t2;
  if (tmin > tmax) return -1;
  // Y
  t1 = (min[1] - oy) * idy; t2 = (max[1] - oy) * idy; s = -1;
  if (t1 > t2) { const t = t1; t1 = t2; t2 = t; s = 1; }
  if (t1 > tmin) { tmin = t1; nAxis = 1; nSign = s; }
  if (t2 < tmax) tmax = t2;
  if (tmin > tmax) return -1;
  // Z
  t1 = (min[2] - oz) * idz; t2 = (max[2] - oz) * idz; s = -1;
  if (t1 > t2) { const t = t1; t1 = t2; t2 = t; s = 1; }
  if (t1 > tmin) { tmin = t1; nAxis = 2; nSign = s; }
  if (t2 < tmax) tmax = t2;
  if (tmin > tmax) return -1;
  rayAABB.axis = nAxis;
  rayAABB.sign = nSign;
  return tmin;
}
rayAABB.axis = -1;
rayAABB.sign = 0;

const inv = (v) => (v === 0 ? 1e12 : 1 / v);

export class CollisionWorld {
  constructor(boxes = [], ladders = [], extras = {}) {
    this.boxes = [];
    this.pads = extras.pads || [];
    this.zips = extras.zips || [];
    this.grid = new Map();
    this.ladders = ladders;
    this.dynamic = new Map(); // id -> box (barriers, disguised props etc.)
    this._stamp = 0;
    for (const b of boxes) this.add(b);
  }

  key(ix, iz) { return ix * 73856093 ^ iz * 19349663; }

  add(b) {
    b._s = 0;
    b.id = b.id ?? this.boxes.length;
    this.boxes.push(b);
    const x0 = Math.floor(b.min[0] / CELL), x1 = Math.floor(b.max[0] / CELL);
    const z0 = Math.floor(b.min[2] / CELL), z1 = Math.floor(b.max[2] / CELL);
    for (let x = x0; x <= x1; x++) {
      for (let z = z0; z <= z1; z++) {
        const k = this.key(x, z);
        let c = this.grid.get(k);
        if (!c) this.grid.set(k, (c = []));
        c.push(b);
      }
    }
  }

  setDynamic(id, box) {
    if (box) this.dynamic.set(id, box);
    else this.dynamic.delete(id);
  }

  /** Collect boxes overlapping an AABB. */
  query(minx, miny, minz, maxx, maxy, maxz, out = []) {
    out.length = 0;
    const stamp = ++this._stamp;
    const x0 = Math.floor(minx / CELL), x1 = Math.floor(maxx / CELL);
    const z0 = Math.floor(minz / CELL), z1 = Math.floor(maxz / CELL);
    for (let x = x0; x <= x1; x++) {
      for (let z = z0; z <= z1; z++) {
        const c = this.grid.get(this.key(x, z));
        if (!c) continue;
        for (let i = 0; i < c.length; i++) {
          const b = c[i];
          if (b._s === stamp) continue;
          b._s = stamp;
          if (b.max[0] > minx && b.min[0] < maxx && b.max[1] > miny && b.min[1] < maxy && b.max[2] > minz && b.min[2] < maxz) out.push(b);
        }
      }
    }
    for (const b of this.dynamic.values()) {
      if (b.max[0] > minx && b.min[0] < maxx && b.max[1] > miny && b.min[1] < maxy && b.max[2] > minz && b.min[2] < maxz) out.push(b);
    }
    return out;
  }

  /** True if the AABB overlaps nothing. */
  free(minx, miny, minz, maxx, maxy, maxz) {
    return this.query(minx, miny, minz, maxx, maxy, maxz, this._tmp || (this._tmp = [])).length === 0;
  }

  /**
   * Raycast against all boxes. Walks the grid cells along the ray (2D DDA in XZ).
   * Returns { t, box, nx, ny, nz } or null.
   */
  raycast(ox, oy, oz, dx, dy, dz, maxT, filter = null) {
    const idx = inv(dx), idy = inv(dy), idz = inv(dz);
    let best = maxT, bestBox = null, bAxis = -1, bSign = 0;
    const stamp = ++this._stamp;

    const test = (b) => {
      if (b._s === stamp) return;
      b._s = stamp;
      if (filter && !filter(b)) return;
      const t = rayAABB(ox, oy, oz, idx, idy, idz, b.min, b.max, best);
      if (t >= 0 && t < best) { best = t; bestBox = b; bAxis = rayAABB.axis; bSign = rayAABB.sign; }
    };

    // DDA over XZ cells
    let cx = Math.floor(ox / CELL), cz = Math.floor(oz / CELL);
    const stepX = dx > 0 ? 1 : -1, stepZ = dz > 0 ? 1 : -1;
    const tDeltaX = Math.abs(CELL * idx), tDeltaZ = Math.abs(CELL * idz);
    let tMaxX = dx === 0 ? 1e12 : ((dx > 0 ? (cx + 1) * CELL - ox : ox - cx * CELL) * Math.abs(idx));
    let tMaxZ = dz === 0 ? 1e12 : ((dz > 0 ? (cz + 1) * CELL - oz : oz - cz * CELL) * Math.abs(idz));
    let tCell = 0;
    for (let i = 0; i < 256; i++) {
      const c = this.grid.get(this.key(cx, cz));
      if (c) for (let j = 0; j < c.length; j++) test(c[j]);
      if (tCell > best) break;
      if (tMaxX < tMaxZ) { tCell = tMaxX; tMaxX += tDeltaX; cx += stepX; }
      else { tCell = tMaxZ; tMaxZ += tDeltaZ; cz += stepZ; }
      if (tCell > best) break;
    }
    for (const b of this.dynamic.values()) test(b);

    if (!bestBox) return null;
    const n = [0, 0, 0];
    if (bAxis >= 0) n[bAxis] = bSign;
    return { t: best, box: bestBox, nx: n[0], ny: n[1], nz: n[2] };
  }

  /** Is there a clear line between two points? */
  los(a, b, filter = null) {
    const dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const len = Math.sqrt(dx * dx + dy * dy + dz * dz);
    if (len < 1e-4) return true;
    return !this.raycast(a.x, a.y, a.z, dx / len, dy / len, dz / len, len, filter);
  }

  inLadder(minx, miny, minz, maxx, maxy, maxz) {
    for (const l of this.ladders) {
      if (l.max[0] > minx && l.min[0] < maxx && l.max[1] > miny && l.min[1] < maxy && l.max[2] > minz && l.min[2] < maxz) return l;
    }
    return null;
  }
}
