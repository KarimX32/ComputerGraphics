// HOLLOW MANOR — dark mansion and garden for Hide & Seek.
// Basement, ground floor, first floor, attic crawlspace and a walkable stepped roof,
// a generated hedge maze, a greenhouse and a rooftop parkour route. The seeker waits in
// a sealed cage whose gate opens when the hiding phase ends.
import { MapBuilder } from './dsl.js';
import { mulberry32 } from '../rng.js';

export function buildManor() {
  const m = new MapBuilder({
    id: 'manor', name: 'Hollow Manor', size: 64,
    theme: {
      sky: 'night', skyTop: 0x02030a, skyHorizon: 0x111a2e, sunColor: 0x9fb4ff, sunIntensity: 0.7,
      sunDir: [-0.3, 0.8, 0.45], ambient: 0x3a4a72, ambientIntensity: 0.55, hemiGround: 0x101418,
      fog: 0x0e1526, fogNear: 12, fogFar: 72, ground: 'grass', dark: true, moon: true,
    },
    blurb: 'Dark mansion & hedge maze.',
  });
  const H = 32;
  m.bounds(H);

  // ---- ground (leave the mansion footprint open for the basement)
  const MX0 = -12, MX1 = 12, MZ0 = -16, MZ1 = -2;
  m.boxMM(-H, -1, -H, H, 0, MZ0, 'grass');
  m.boxMM(-H, -1, MZ1, H, 0, H, 'grass');
  m.boxMM(-H, -1, MZ0, MX0, 0, MZ1, 'grass');
  m.boxMM(MX1, -1, MZ0, H, 0, MZ1, 'grass');
  m.boxMM(-2, 0, -2, 2, 0.02, 4.6, 'cobble'); // path to the maze

  // garden perimeter wall (visual + solid)
  m.wallX(-H, H, -H + 0.4, 0, 2.6, 0.8, 'stonewall');
  m.wallX(-H, H, H - 0.4, 0, 2.6, 0.8, 'stonewall');
  m.wallZ(-H, H, -H + 0.4, 0, 2.6, 0.8, 'stonewall');
  m.wallZ(-H, H, H - 0.4, 0, 2.6, 0.8, 'stonewall');

  // =============================== MANSION
  const cx = 0, cz = -9, W = 24, D = 14;
  // basement
  m.boxMM(MX0, -3.7, MZ0, MX1, -3.5, MZ1, 'stone');
  m.house(cx, cz, W, D, 3.5, { y: -3.5, mat: 'stone', floor: false, roof: false });
  m.wallXd(MX0, MX1, -8, -3.5, 3.5, [{ at: -6 }, { at: 6 }], 0.3, 'stone');
  m.box(-2, -3.5, -12.5, 2.2, 2.4, 2, 'boiler');
  m.box(-0.4, -3.5, -14.8, 4.5, 0.4, 0.4, 'pipe');
  m.box(-0.4, -1.4, -15.5, 8, 0.35, 0.35, 'pipe');
  m.prop('barrel', 8, -3.5, -4);
  m.prop('barrel', 9, -3.5, -4.2);
  m.prop('barrel', 10, -3.5, -3.4);
  m.prop('boxes', -10.5, -3.5, -3.5);
  m.prop('bookshelf', 5, -3.5, -15.5);
  m.light(-2, -1, -11, 0xff5a36, 0.9, 9, true);
  m.light(6, -1, -5, 0xffb070, 0.5, 8, true);

  // ground floor slab (hole for basement stairs in the kitchen)
  m.slab(MX0, MZ0, MX1, MZ1, -0.2, 0, [-11.3, -15.3, -9.7, -9.9], 'woodfloor');
  m.stairs(-10.5, -3.5, -15, 1.4, 3.5, 5, 'pz', 'wood');

  // ground floor walls
  m.house(cx, cz, W, D, 3.3, {
    y: 0, mat: 'manor', floor: false, roof: false,
    doors: [{ side: 's', at: 0, w: 2.4, h: 2.6 }, { side: 'n', at: 7 }, { side: 'w', at: 3 }],
    windows: [{ side: 's', at: -8 }, { side: 's', at: 8 }, { side: 'n', at: -8 }, { side: 'e', at: -4 }, { side: 'e', at: 3 }, { side: 'w', at: -3 }],
  });
  m.wallXd(MX0, MX1, -9, 0, 3.3, [{ at: -8 }, { at: 0, w: 2 }, { at: 8 }]);
  m.wallZd(-16, -9, -4, 0, 3.3, [{ at: -11 }]);
  m.wallZd(-16, -9, 4, 0, 3.3, [{ at: -11 }]);
  m.wallZd(-9, -2, -4, 0, 3.3, [{ at: -5.5 }]);
  m.wallZd(-9, -2, 4, 0, 3.3, [{ at: -5.5 }]);
  // grand stairs (stair hall, back-middle)
  m.stairs(-3, 0, -14, 1.4, 3.5, 6, 'px', 'wood');
  // furniture
  m.prop('table', -8, 0, -13, 0);
  m.prop('chair', -8, 0, -11.8, Math.PI);
  m.prop('sofa', -8, 0, -3.2, 0);
  m.prop('tv', -8, 0.0, -8.4, Math.PI);
  m.prop('lamp', -11, 0, -3, 0);
  m.prop('table', 8, 0, -5.5, 0);
  m.prop('chair', 6.8, 0, -5.5, Math.PI / 2);
  m.prop('chair', 9.2, 0, -5.5, -Math.PI / 2);
  m.prop('clock', 3.3, 0, -2.6, 0);
  m.prop('vase', -3.3, 0, -2.6, 0);
  // library (east-back) with a hiding gap behind the shelves
  m.prop('bookshelf', 6.5, 0, -15.6, 0);
  m.prop('bookshelf', 9.5, 0, -15.6, 0);
  m.prop('bookshelf', 11.6, 0, -12.5, Math.PI / 2);
  m.box(8, 0, -14.2, 1.6, 2.0, 0.35, 'bookwall');
  m.light(0, 3, -5.5, 0xffc677, 0.9, 10, true);
  m.light(8, 3, -12.5, 0xffb060, 0.6, 8);
  m.light(-8, 3, -12.5, 0xfff0c0, 0.6, 8, true);

  // first floor slab (hole above the grand stairs)
  m.slab(MX0, MZ0, MX1, MZ1, 3.3, 3.5, [-3.5, -15, 3.1, -12.9], 'woodfloor');
  m.house(cx, cz, W, D, 3.5, {
    y: 3.5, mat: 'manor', floor: false, roof: false,
    doors: [{ side: 'e', at: 2 }],
    windows: [{ side: 's', at: -8 }, { side: 's', at: 0, w: 2.5 }, { side: 's', at: 8 }, { side: 'n', at: -8 }, { side: 'w', at: 0 }],
  });
  m.wallXd(MX0, MX1, -10, 3.5, 3.5, [{ at: -8 }, { at: 0, w: 3 }, { at: 8 }]);
  m.wallXd(MX0, MX1, -8, 3.5, 3.5, [{ at: -8 }, { at: 0, w: 3 }, { at: 8 }]);
  m.wallZd(-16, -10, -4, 3.5, 3.5);
  m.wallZd(-16, -10, 4, 3.5, 3.5);
  m.wallZd(-8, -2, -4, 3.5, 3.5);
  m.wallZd(-8, -2, 4, 3.5, 3.5);
  // closet in the NW bedroom
  m.wallZd(-16, -14.6, -10.6, 3.5, 3.5, [], 0.2, 'woodwall');
  m.wallXd(-12, -11.4, -14.6, 3.5, 3.5, [], 0.2, 'woodwall');
  m.prop('bed', -7, 3.5, -14.5, 0);
  m.prop('wardrobe', -5, 3.5, -11, Math.PI);
  m.prop('bed', -9, 3.5, -4.5, 0);
  m.prop('wardrobe', -11.3, 3.5, -6, Math.PI / 2);
  m.prop('bed', 9, 3.5, -4.2, 0);
  m.prop('sofa', 0, 3.5, -2.7, 0);
  m.prop('plant', 3.3, 3.5, -7.4, 0);
  m.light(0, 6.6, -9, 0xffc677, 0.6, 10, true);
  m.light(-8, 6.6, -5, 0xffa060, 0.4, 7);

  // attic stairs (NE room)
  m.stairs(10, 3.5, -15.5, 1.4, 3.5, 4.4, 'pz', 'wood');
  m.slab(MX0, MZ0, MX1, MZ1, 6.8, 7.0, [9.2, -15.7, 10.8, -10.9], 'woodfloor');

  // =============================== ATTIC + stepped roof
  // kneewalls
  m.boxMM(MX0, 7, MZ0 - 0.15, MX1, 8.4, MZ0 + 0.15, 'manor');
  m.boxMM(MX0, 7, MZ1 - 0.15, MX1, 8.4, MZ1 + 0.15, 'manor');
  const R = 'roof';
  m.boxMM(MX0 - 0.3, 8.4, -16.3, MX1 + 0.1, 8.7, -13, R); // tier 1 north (crawlspace below)
  m.boxMM(MX0 - 0.3, 8.4, -5, MX1 + 0.1, 8.7, -1.7, R); // tier 1 south
  m.slab(MX0 - 0.3, -13, MX1 + 0.1, -11, 9.3, 9.6, [6, -12.9, 7.4, -11.1], R); // tier 2 north + hatch
  m.boxMM(MX0 - 0.3, 9.3, -7, MX1 + 0.1, 9.6, -5, R);
  m.boxMM(MX0 - 0.3, 10.2, -11, MX1 + 0.1, 10.5, -7, R); // ridge walk
  // risers
  m.boxMM(MX0, 8.4, -13.1, MX1, 9.6, -12.9, R);
  m.boxMM(MX0, 8.4, -5.1, MX1, 9.6, -4.9, R);
  m.boxMM(MX0, 9.3, -11.1, MX1, 10.5, -10.9, R);
  m.boxMM(MX0, 9.3, -7.1, MX1, 10.5, -6.9, R);
  // gables
  for (const gx of [MX0, MX1]) {
    m.boxMM(gx - 0.17, 7, -16, gx + 0.17, 8.4, -2, 'manor');
    m.boxMM(gx - 0.17, 8.4, -13, gx + 0.17, 9.3, -5, 'manor');
    m.boxMM(gx - 0.17, 9.3, -11, gx + 0.17, 10.2, -7, 'manor');
  }
  m.ladder(6.7, 7, -12, 2.6, 'pz');
  m.box(-7, 10.5, -9, 1.2, 1.6, 1.2, 'brick'); // chimneys
  m.box(7, 10.5, -9, 1.2, 1.6, 1.2, 'brick');
  m.prop('boxes', -9, 7, -8, 0);
  m.prop('boxes', 3, 7, -10, 0);
  m.prop('vase', -2, 7, -15, 0);
  m.light(0, 9, -9, 0xffb060, 0.35, 8, true);

  // =============================== Balcony + greenhouse + shed (parkour route)
  m.boxMM(12.2, 3.3, -12, 14.2, 3.5, -5, 'woodfloor');
  m.boxMM(14.1, 3.5, -12, 14.2, 4.5, -10.2, 'metal');
  m.boxMM(14.1, 3.5, -7.8, 14.2, 4.5, -5, 'metal');
  m.boxMM(12.2, 3.5, -5.1, 14.2, 4.5, -5, 'metal');
  m.ladder(12.6, 3.5, -11.5, 6.1, 'px');

  m.house(17.75, -9, 6.5, 10, 3.2, {
    mat: 'glass', floorMat: 'tiles', roofMat: 'glassroof',
    doors: [{ side: 's', at: 0 }, { side: 'w', at: 2 }],
  });
  m.box(16, 0, -12, 1, 0.8, 3, 'planter');
  m.box(19.5, 0, -12, 1, 0.8, 3, 'planter');
  m.box(19.5, 0, -6.5, 1, 0.8, 2.5, 'planter');
  m.prop('plant', 16, 0.8, -11, 0);
  m.prop('plant', 19.5, 0.8, -13, 0);
  m.prop('plant', 16.5, 0, -6, 0);
  m.light(17.75, 2.8, -9, 0x7dff9a, 0.6, 8);

  m.house(19, -1, 4, 3, 2.4, { mat: 'woodwall', floorMat: 'wood', roofMat: 'roof', doors: [{ side: 'e', at: 0 }] });
  m.crate(18.4, 0, 1.3);
  m.crate(19.6, 0, 1.3);
  m.crate(19.6, 1.1, 1.3);

  // =============================== Courtyard + hedge maze
  m.box(0, 0, 1.3, 3, 0.6, 2, 'stone');
  m.box(0, 0.6, 1.3, 0.6, 1.4, 0.6, 'stone');
  m.prop('bench', -5, 0, 1.5, 0);
  m.prop('bench', 5, 0, 1.5, 0);
  m.prop('lamppost', -3, 0, 4, 0);
  m.prop('lamppost', 3, 0, 4, 0);
  m.light(-3, 3.4, 4, 0xffd59a, 0.7, 9, true);
  m.light(3, 3.4, 4, 0xffd59a, 0.7, 9);

  buildMaze(m, -14, 4.6, 10, 8, 2.8, 2.4);

  // =============================== West garden + seeker cage
  m.house(-25, 23, 6, 6, 3, { mat: 'iron', floorMat: 'stone', roofMat: 'metal', doors: [{ side: 'e', at: 0, w: 1.4 }] });
  m.gate('cage', -22.2, 0, 22.25, -21.8, 2.4, 23.75, 'iron');
  m.light(-25, 2.6, 23, 0xff2a2a, 0.5, 6);
  for (const [tx, tz] of [[-25, 8], [-20, 14], [-28, -2], [-18, -22], [24, 12], [26, 24], [20, -24], [-27, -24]]) m.tree(tx, tz, 6.5, 'dead');
  for (const [hx, hz, hw, hd] of [[-22, 4, 4, 1.4], [-28, 12, 1.4, 5], [24, 4, 5, 1.4], [27, 18, 1.4, 6], [-16, -24, 6, 1.4], [16, -22, 1.4, 5]]) {
    m.box(hx, 0, hz, hw, 1.7, hd, 'hedge');
  }
  m.prop('bench', 22, 0, 26, Math.PI);
  m.prop('barrel', -18, 0, -18);
  m.prop('crate', 15, 0, -20);
  m.box(-18, 0, -29, 4, 2.2, 3, 'woodwall'); // tool hut (solid)

  // =============================== Spawns
  const hiders = [[-2, -6], [2, -6], [0, -4], [-2, -3], [2, -3], [0, -1.2]];
  for (const [x, z] of hiders) m.spawn('FFA', x, 0.05, z, Math.PI);
  m.spawn('SEEK', -25, 0.05, 23, -Math.PI / 2);
  m.spawn('A', -25, 0.05, 23, -Math.PI / 2);
  for (const [x, z] of hiders) m.spawn('B', x, 0.05, z, Math.PI);

  return m.build();
}

/** Deterministic recursive-backtracker hedge maze. */
function buildMaze(m, x0, z0, cols, rows, cell, h) {
  const rand = mulberry32(1337);
  const visited = new Uint8Array(cols * rows);
  // walls: east[c][r] and south[c][r] present by default
  const east = new Uint8Array(cols * rows).fill(1);
  const south = new Uint8Array(cols * rows).fill(1);
  const stack = [[Math.floor(cols / 2), 0]];
  visited[Math.floor(cols / 2)] = 1;
  while (stack.length) {
    const [c, r] = stack[stack.length - 1];
    const nb = [];
    if (c > 0 && !visited[r * cols + c - 1]) nb.push([c - 1, r, 'w']);
    if (c < cols - 1 && !visited[r * cols + c + 1]) nb.push([c + 1, r, 'e']);
    if (r > 0 && !visited[(r - 1) * cols + c]) nb.push([c, r - 1, 'n']);
    if (r < rows - 1 && !visited[(r + 1) * cols + c]) nb.push([c, r + 1, 's']);
    if (!nb.length) { stack.pop(); continue; }
    const [nc, nr, dir] = nb[Math.floor(rand() * nb.length)];
    if (dir === 'e') east[r * cols + c] = 0;
    if (dir === 'w') east[r * cols + nc] = 0;
    if (dir === 's') south[r * cols + c] = 0;
    if (dir === 'n') south[nr * cols + c] = 0;
    visited[nr * cols + nc] = 1;
    stack.push([nc, nr]);
  }
  // knock out a few extra walls so there are loops (better for chases)
  for (let i = 0; i < 10; i++) {
    const c = Math.floor(rand() * (cols - 1)), r = Math.floor(rand() * (rows - 1));
    if (rand() < 0.5) east[r * cols + c] = 0; else south[r * cols + c] = 0;
  }
  const t = 0.5;
  const X = (c) => x0 + c * cell, Z = (r) => z0 + r * cell;
  const mid = Math.floor(cols / 2);
  // outer walls with entrances (north middle, south middle, west + east sides)
  for (let c = 0; c < cols; c++) {
    if (c !== mid && c !== mid - 1) m.boxMM(X(c), 0, Z(0) - t / 2, X(c + 1), h, Z(0) + t / 2, 'hedge');
    if (c !== mid) m.boxMM(X(c), 0, Z(rows) - t / 2, X(c + 1), h, Z(rows) + t / 2, 'hedge');
  }
  for (let r = 0; r < rows; r++) {
    if (r !== 3) m.boxMM(X(0) - t / 2, 0, Z(r), X(0) + t / 2, h, Z(r + 1), 'hedge');
    if (r !== 4) m.boxMM(X(cols) - t / 2, 0, Z(r), X(cols) + t / 2, h, Z(r + 1), 'hedge');
  }
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) {
      if (c < cols - 1 && east[r * cols + c]) m.boxMM(X(c + 1) - t / 2, 0, Z(r) - t / 2, X(c + 1) + t / 2, h, Z(r + 1) + t / 2, 'hedge');
      if (r < rows - 1 && south[r * cols + c]) m.boxMM(X(c) - t / 2, 0, Z(r + 1) - t / 2, X(c + 1) + t / 2, h, Z(r + 1) + t / 2, 'hedge');
    }
  }
  // a statue + lantern in the maze centre
  m.box(X(mid), 0, Z(rows / 2), 1, 2, 1, 'stone');
  m.light(X(mid), 2.4, Z(rows / 2) + 1.2, 0x9fb8ff, 0.6, 8, true);
}
