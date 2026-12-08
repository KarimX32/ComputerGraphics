// Tiny map-building DSL. Produces plain data consumed by both the server (collision)
// and the client (meshes, minimap). Everything is axis-aligned boxes; ramps are
// approximated by thin stacked steps so the same box collider works everywhere.
import { propBox } from '../data/props.js';

export class MapBuilder {
  constructor(meta) {
    this.meta = meta;
    this.boxes = []; // { min, max, mat, solid, vis, color? }
    this.ladders = [];
    this.props = []; // { type, x, y, z, rot, scale }
    this.lights = [];
    this.spawns = { A: [], B: [], FFA: [] };
    this.coinPoints = [];
    this.killZones = [];
    this.decor = []; // non-colliding visuals { kind, ... }
    this.water = [];
    this.gates = []; // dynamic doors (e.g. Hide & Seek seeker cage)
    this.pads = []; // jump pads { min, max, v:[vx,vy,vz] }
    this.zips = []; // ziplines { a:[x,y,z], b:[x,y,z] } (cable points; riders hang below)
    this.doors = []; // E-toggled doors { min, max, axis, hinge, mat, open }
    this.barrels = []; // explosive barrels { x, y, z }
  }

  /**
   * Jump pad centred at (x, y, z) on a floor of height y. Launch velocity either given directly
   * (opts.v) or solved so the jumper lands on the point opts.to = [x, y, z] (apex opts.arc above the higher end).
   */
  pad(x, y, z, opts = {}) {
    const r = opts.r || 0.75;
    let v = opts.v;
    if (!v && opts.to) {
      const G = 21; // shared/constants GRAVITY
      const [tx, ty, tz] = opts.to;
      const apex = Math.max(y, ty) + (opts.arc ?? 2.2) - y;
      const vy = Math.sqrt(2 * G * apex);
      const tUp = vy / G, tDown = Math.sqrt(2 * Math.max(0.05, apex - (ty - y)) / G);
      const T = tUp + tDown;
      v = [(tx - x) / T, vy, (tz - z) / T];
    }
    this.pads.push({ min: [x - r, y - 0.2, z - r], max: [x + r, y + 0.25, z + r], v: v || [0, 12, 0], x, y, z, r, to: opts.to || null });
    this.box(x, y, z, r * 2 + 0.2, 0.08, r * 2 + 0.2, 'darkmetal');
  }

  /** Zipline between two cable anchor points (anchors should sit ~2.6 m above a floor). */
  zip(a, b) {
    this.zips.push({ a, b });
    for (const p of [a, b]) {
      this.box(p[0], p[1] - 3.2, p[2], 0.22, 3.6, 0.22, 'darkmetal', { solid: false });
    }
  }

  /** Hinged door filling a gap. axis 'x' = the door spans along x. */
  door(x, y, z, w, h = 2.25, axis = 'x', opts = {}) {
    const t = 0.1;
    const min = axis === 'x' ? [x - w / 2, y, z - t / 2] : [x - t / 2, y, z - w / 2];
    const max = axis === 'x' ? [x + w / 2, y + h, z + t / 2] : [x + t / 2, y + h, z + w / 2];
    this.doors.push({ min, max, axis, hinge: opts.hinge || -1, mat: opts.mat || 'wood', open: !!opts.open });
  }

  /** Explosive barrel (server entity, respawns). */
  xbarrel(x, y, z) { this.barrels.push({ x, y, z }); }

  /** Box by centre-bottom and size. */
  box(x, y, z, w, h, d, mat = 'concrete', opts = {}) {
    const b = {
      min: [x - w / 2, y, z - d / 2], max: [x + w / 2, y + h, z + d / 2], mat,
      solid: opts.solid !== false, vis: opts.vis !== false, color: opts.color, tag: opts.tag,
    };
    this.boxes.push(b);
    return b;
  }

  /** Box from min/max corners. */
  boxMM(x0, y0, z0, x1, y1, z1, mat = 'concrete', opts = {}) {
    return this.box((x0 + x1) / 2, y0, (z0 + z1) / 2, Math.abs(x1 - x0), y1 - y0, Math.abs(z1 - z0), mat, opts);
  }

  /** Staircase along +x/-x/+z/-z ('px','nx','pz','nz'). Starts at (x,y,z) foot centre. */
  stairs(x, y, z, width, rise, run, dir = 'pz', mat = 'wood', steps = 0) {
    const n = steps || Math.max(2, Math.round(rise / 0.3));
    const sh = rise / n, sr = run / n;
    for (let i = 0; i < n; i++) {
      const top = y + sh * (i + 1);
      const off = sr * i + sr / 2;
      if (dir === 'pz') this.box(x, y, z + off, width, top - y, sr, mat);
      else if (dir === 'nz') this.box(x, y, z - off, width, top - y, sr, mat);
      else if (dir === 'px') this.box(x + off, y, z, sr, top - y, width, mat);
      else this.box(x - off, y, z, sr, top - y, width, mat);
    }
  }

  /**
   * Smooth ramp: collision is many thin invisible steps (each below STEP_HEIGHT), the visual is one
   * clean sloped wedge through the middle of the step tops.
   */
  ramp(x, y, z, width, rise, run, dir = 'pz', mat = 'concrete') {
    const n = Math.max(4, Math.ceil(rise / 0.12));
    const sh = rise / n, sr = run / n;
    for (let i = 0; i < n; i++) {
      const top = y + sh * (i + 1), off = sr * i + sr / 2;
      const o = { vis: false };
      if (dir === 'pz') this.box(x, y, z + off, width, top - y, sr, mat, o);
      else if (dir === 'nz') this.box(x, y, z - off, width, top - y, sr, mat, o);
      else if (dir === 'px') this.box(x + off, y, z, sr, top - y, width, mat, o);
      else this.box(x - off, y, z, sr, top - y, width, mat, o);
    }
    this.decor.push({ kind: 'solid', shape: 'wedge', mat, x, y, z, w: width, rise, run, dir, lip: sh / 2 });
  }

  // ---------------------------------------------------------------- curved / sloped shapes
  // Visuals are real curved meshes (textured like everything else); collision is boxes.

  /** Round column / tower / tank (rt = top radius). Collision: an inscribed box. */
  cylinder(x, y, z, r, h, mat = 'stone', opts = {}) {
    this.decor.push({ kind: 'solid', shape: 'cyl', mat, x, y, z, rb: r, rt: opts.rt ?? r, h, seg: opts.seg || 16 });
    if (opts.solid !== false) {
      const k = Math.min(r, opts.rt ?? r) * 1.62;
      this.box(x, y, z, k, h, k, mat, { vis: false });
    }
  }

  /** Dome (half sphere, sy squashes/stretches it). Collision: a box inside the lower part. */
  dome(x, y, z, r, mat = 'plaster', opts = {}) {
    const sy = opts.sy ?? 1;
    this.decor.push({ kind: 'solid', shape: 'dome', mat, x, y, z, r, sy });
    if (opts.solid !== false) this.box(x, y, z, r * 1.35, r * sy * 0.7, r * 1.35, mat, { vis: false });
  }

  /** Cone / spire (visual only). */
  spire(x, y, z, r, h, mat = 'roof', seg = 8) {
    this.decor.push({ kind: 'solid', shape: 'cone', mat, x, y, z, r, h, seg });
  }

  /**
   * Archway: opening w wide, round arch springing at height hs. axis 'x' = the arch wall runs along x
   * (you walk through it along z). Pillars are pt wide, wall depth d.
   */
  arch(x, y, z, w, hs, d, axis = 'x', mat = 'adobe', opts = {}) {
    const pt = opts.pt ?? 0.9, crown = opts.crown ?? 0.6;
    const top = y + hs + w / 2 + crown;
    const ax = axis === 'x';
    for (const s of [-1, 1]) {
      const c = s * (w / 2 + pt / 2);
      if (ax) this.box(x + c, y, z, pt, top - y, d, mat);
      else this.box(x, y, z + c, d, top - y, pt, mat);
    }
    // collision above the opening (a little lower than the visual crown keeps heads clear)
    const ly = y + hs + (w / 2) * 0.78;
    if (ax) this.box(x, ly, z, w, top - ly, d, mat, { vis: false });
    else this.box(x, ly, z, d, top - ly, w, mat, { vis: false });
    this.decor.push({ kind: 'solid', shape: 'arch', mat, x, y: y + hs, z, w, h: top - (y + hs), d, axis });
    return top;
  }

  /** Pitched (gable) roof on top of a building; ridge runs along axis. Collision: a low core box. */
  gable(x, y, z, w, d, h, axis = 'x', mat = 'roof', opts = {}) {
    this.decor.push({ kind: 'solid', shape: 'prism', mat, x, y, z, w, d, h, axis });
    if (opts.solid !== false) this.box(x, y, z, axis === 'x' ? w : w * 0.5, h * 0.5, axis === 'x' ? d * 0.5 : d, mat, { vis: false });
  }

  ladder(x, y, z, h, face = 'pz') {
    // climb volume + a thin visual
    const w = 0.8, d = 0.5;
    let cx = x, cz = z;
    this.ladders.push({ min: [cx - w / 2, y, cz - d / 2], max: [cx + w / 2, y + h + 0.6, cz + d / 2] });
    this.decor.push({ kind: 'ladder', x, y, z, h, face });
  }

  wallX(x0, x1, z, y, h, t = 0.3, mat = 'brick') { return this.boxMM(x0, y, z - t / 2, x1, y + h, z + t / 2, mat); }
  wallZ(z0, z1, x, y, h, t = 0.3, mat = 'brick') { return this.boxMM(x - t / 2, y, z0, x + t / 2, y + h, z1, mat); }

  /**
   * Building with walls, door gaps, optional flat walkable roof.
   * doors: array of { side:'n'|'s'|'e'|'w', at: offset from centre, w: width }
   */
  house(x, z, w, d, h, opts = {}) {
    const y = opts.y || 0, t = opts.t || 0.35, mat = opts.mat || 'plaster';
    const doors = opts.doors || [];
    const wins = opts.windows || [];
    const side = (s, x0, z0, x1, z1) => {
      const along = s === 'n' || s === 's' ? 'x' : 'z';
      const len = along === 'x' ? x1 - x0 : z1 - z0;
      const holes = [...doors.filter((dd) => dd.side === s).map((dd) => ({ c: dd.at, w: dd.w || 1.4, y0: 0, y1: dd.h || 2.3, door: !!dd.door, open: dd.open })),
        ...wins.filter((ww) => ww.side === s).map((ww) => ({ c: ww.at, w: ww.w || 1.2, y0: ww.y0 || 1.1, y1: ww.y1 || 2.1 }))]
        .sort((a, b) => a.c - b.c);
      const start = along === 'x' ? x0 : z0;
      const centre = start + len / 2;
      let cur = start;
      const seg = (a, b, yy0, yy1) => {
        if (b - a < 0.02 || yy1 - yy0 < 0.02) return;
        if (along === 'x') this.boxMM(a, y + yy0, z0, b, y + yy1, z1, mat);
        else this.boxMM(x0, y + yy0, a, x1, y + yy1, b, mat);
      };
      for (const hol of holes) {
        const a = centre + hol.c - hol.w / 2, b = centre + hol.c + hol.w / 2;
        if (hol.door) {
          const mid = (a + b) / 2, wallMid = along === 'x' ? (z0 + z1) / 2 : (x0 + x1) / 2;
          if (along === 'x') this.door(mid, y, wallMid, hol.w - 0.04, Math.min(hol.y1, h) - 0.02, 'x', { open: hol.open });
          else this.door(wallMid, y, mid, hol.w - 0.04, Math.min(hol.y1, h) - 0.02, 'z', { open: hol.open });
        }
        seg(cur, a, 0, h);
        seg(a, b, 0, hol.y0); // below window
        seg(a, b, hol.y1, h); // lintel
        cur = b;
      }
      seg(cur, start + len, 0, h);
    };
    side('n', x - w / 2, z - d / 2 - t / 2, x + w / 2, z - d / 2 + t / 2);
    side('s', x - w / 2, z + d / 2 - t / 2, x + w / 2, z + d / 2 + t / 2);
    side('w', x - w / 2 - t / 2, z - d / 2 + t / 2, x - w / 2 + t / 2, z + d / 2 - t / 2);
    side('e', x + w / 2 - t / 2, z - d / 2 + t / 2, x + w / 2 + t / 2, z + d / 2 - t / 2);
    if (opts.floor !== false) this.box(x, y - 0.05, z, w, 0.1, d, opts.floorMat || 'tiles');
    if (opts.roof !== false) {
      const rm = opts.roofMat || 'roof';
      if (opts.roofHole) {
        const hh = opts.roofHole; // { x, z, w, d } relative
        const rx0 = x - w / 2 - 0.2, rx1 = x + w / 2 + 0.2, rz0 = z - d / 2 - 0.2, rz1 = z + d / 2 + 0.2;
        const hx0 = x + hh.x - hh.w / 2, hx1 = x + hh.x + hh.w / 2, hz0 = z + hh.z - hh.d / 2, hz1 = z + hh.z + hh.d / 2;
        this.boxMM(rx0, y + h, rz0, hx0, y + h + 0.25, rz1, rm);
        this.boxMM(hx1, y + h, rz0, rx1, y + h + 0.25, rz1, rm);
        this.boxMM(hx0, y + h, rz0, hx1, y + h + 0.25, hz0, rm);
        this.boxMM(hx0, y + h, hz1, hx1, y + h + 0.25, rz1, rm);
      } else this.box(x, y + h, z, w + 0.4, 0.25, d + 0.4, rm);
      if (opts.parapet) {
        const p = 0.7;
        this.wallX(x - w / 2 - 0.2, x + w / 2 + 0.2, z - d / 2 - 0.1, y + h + 0.25, p, 0.2, mat);
        this.wallX(x - w / 2 - 0.2, x + w / 2 + 0.2, z + d / 2 + 0.1, y + h + 0.25, p, 0.2, mat);
        this.wallZ(z - d / 2, z + d / 2, x - w / 2 - 0.1, y + h + 0.25, p, 0.2, mat);
        this.wallZ(z - d / 2, z + d / 2, x + w / 2 + 0.1, y + h + 0.25, p, 0.2, mat);
      }
    }
  }

  crate(x, y, z, s = 1.1, mat = 'crate') { return this.box(x, y, z, s, s, s, mat); }

  crateStack(x, z, pattern = [[0, 0], [1.15, 0], [0.55, 0, 1]], s = 1.1) {
    for (const [dx, dz, lvl = 0] of pattern) this.crate(x + dx, lvl * s, z + dz, s);
  }

  container(x, z, rotZ = false, color = 'red', y = 0) {
    const L = 6.1, W = 2.44, H = 2.6;
    const mat = 'container_' + color;
    if (rotZ) this.box(x, y, z, W, H, L, mat, { tag: 'containerZ' });
    else this.box(x, y, z, L, H, W, mat, { tag: 'containerX' });
  }

  fence(x0, z0, x1, z1, h = 1.1, mat = 'wood') {
    if (Math.abs(x1 - x0) > Math.abs(z1 - z0)) this.boxMM(x0, 0, z0 - 0.05, x1, h, z0 + 0.05, mat);
    else this.boxMM(x0 - 0.05, 0, z0, x0 + 0.05, h, z1, mat);
  }

  tree(x, z, h = 5, kind = 'palm', y = 0) {
    this.box(x, y, z, 0.45, h * 0.7, 0.45, 'bark', { vis: false });
    this.decor.push({ kind: 'tree', type: kind, x, y, z, h });
  }

  prop(type, x, y, z, rot = 0, scale = 1) {
    this.props.push({ type, x, y, z, rot, scale });
  }

  light(x, y, z, color = 0xffd29a, intensity = 1, distance = 12, flicker = false) {
    this.lights.push({ x, y, z, color, intensity, distance, flicker });
  }

  spawn(team, x, y, z, yaw = 0) { (this.spawns[team] ||= []).push({ x, y, z, yaw }); }
  gate(id, x0, y0, z0, x1, y1, z1, mat = 'metal') { this.gates.push({ id, min: [x0, y0, z0], max: [x1, y1, z1], mat }); }

  /** Horizontal slab with one rectangular hole: hole = [hx0, hz0, hx1, hz1]. */
  slab(x0, z0, x1, z1, y0, y1, hole, mat = 'wood') {
    if (!hole) return this.boxMM(x0, y0, z0, x1, y1, z1, mat);
    const [hx0, hz0, hx1, hz1] = hole;
    this.boxMM(x0, y0, z0, hx0, y1, z1, mat);
    this.boxMM(hx1, y0, z0, x1, y1, z1, mat);
    this.boxMM(hx0, y0, z0, hx1, y1, hz0, mat);
    this.boxMM(hx0, y0, hz1, hx1, y1, z1, mat);
  }

  /** Wall along X at z with door gaps [{at, w}]. */
  wallXd(x0, x1, z, y, h, doors = [], t = 0.25, mat = 'plaster', dh = 2.3) {
    let cur = x0;
    for (const d of [...doors].sort((a, b) => a.at - b.at)) {
      const a = d.at - (d.w || 1.3) / 2, b = d.at + (d.w || 1.3) / 2;
      if (a > cur) this.boxMM(cur, y, z - t / 2, a, y + h, z + t / 2, mat);
      if (h > dh) this.boxMM(a, y + dh, z - t / 2, b, y + h, z + t / 2, mat);
      cur = b;
    }
    if (x1 > cur) this.boxMM(cur, y, z - t / 2, x1, y + h, z + t / 2, mat);
  }

  /** Wall along Z at x with door gaps [{at, w}]. */
  wallZd(z0, z1, x, y, h, doors = [], t = 0.25, mat = 'plaster', dh = 2.3) {
    let cur = z0;
    for (const d of [...doors].sort((a, b) => a.at - b.at)) {
      const a = d.at - (d.w || 1.3) / 2, b = d.at + (d.w || 1.3) / 2;
      if (a > cur) this.boxMM(x - t / 2, y, cur, x + t / 2, y + h, a, mat);
      if (h > dh) this.boxMM(x - t / 2, y + dh, a, x + t / 2, y + h, b, mat);
      cur = b;
    }
    if (z1 > cur) this.boxMM(x - t / 2, y, cur, x + t / 2, y + h, z1, mat);
  }
  coin(x, y, z) { this.coinPoints.push({ x, y, z }); }
  killZone(x0, y0, z0, x1, y1, z1) { this.killZones.push({ min: [x0, y0, z0], max: [x1, y1, z1] }); }
  addWater(x0, z0, x1, z1, y = -0.6) { this.water.push({ x0, z0, x1, z1, y }); }

  /** Outer boundary: invisible tall walls. */
  bounds(half, h = 30) {
    const t = 1;
    this.boxMM(-half - t, -5, -half - t, half + t, h, -half, 'invis', { vis: false });
    this.boxMM(-half - t, -5, half, half + t, h, half + t, 'invis', { vis: false });
    this.boxMM(-half - t, -5, -half, -half, h, half, 'invis', { vis: false });
    this.boxMM(half, -5, -half, half + t, h, half, 'invis', { vis: false });
  }

  build() {
    // every prop gets a collision box tagged with its index (used by Prop Hunt decoy detection)
    this.props.forEach((p, i) => {
      const bb = propBox(p);
      this.boxes.push({ min: bb.min, max: bb.max, mat: 'prop', solid: true, vis: false, prop: i });
    });
    return {
      ...this.meta,
      boxes: this.boxes,
      ladders: this.ladders,
      props: this.props,
      lights: this.lights,
      spawns: this.spawns,
      coinPoints: this.coinPoints,
      killZones: this.killZones,
      decor: this.decor,
      water: this.water,
      gates: this.gates,
      pads: this.pads,
      zips: this.zips.map((z) => ({ ...z, len: Math.hypot(z.b[0] - z.a[0], z.b[1] - z.a[1], z.b[2] - z.a[2]) })),
      doors: this.doors,
      barrels: this.barrels,
    };
  }
}
