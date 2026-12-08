// DUSTHAVEN — sun-baked desert village. Mirror-symmetric across z = 0.
// Team A spawns south (+z), Team B north (-z). Long sniper alley on the west,
// central bazaar with a fountain and a columned arcade, climbable flat roofs, a grand arch gate
// on each side and a water-tower perch on the east. Ziplines link the roofs, jump pads reach the
// arcade and roofs, houses have real doors and a few explosive barrels sit around mid.
import { MapBuilder } from './dsl.js';

export function buildDusthaven() {
  const m = new MapBuilder({
    id: 'dusthaven', name: 'Dusthaven', size: 70,
    theme: {
      sky: 'desert', skyTop: 0x3b82c4, skyHorizon: 0xf2d6a2, sunColor: 0xfff1d0, sunIntensity: 2.6,
      sunDir: [0.45, 0.8, 0.3], ambient: 0xb7c4d8, ambientIntensity: 0.75, hemiGround: 0xc9a36b,
      fog: 0xe9d3a6, fogNear: 45, fogFar: 140, ground: 'sand',
    },
    blurb: 'Desert village — rooftops, bazaar and a long sniper alley.',
  });

  const H = 35;
  m.bounds(H);
  // ground
  m.boxMM(-H, -1, -H, H, 0, H, 'sand');
  // main street (slightly raised strip)
  m.boxMM(-4, 0, -H, 4, 0.02, H, 'cobble');
  m.boxMM(-24, 0, -1.5, 24, 0.02, 1.5, 'cobble');

  // ---- outer city wall on the west edge of the sniper alley
  m.wallZ(-H, H, -33.2, 0, 6.5, 0.8, 'adobe');
  for (let z = -H + 0.8; z < H; z += 1.7) m.box(-33.2, 6.5, z, 0.8, 0.55, 0.75, 'adobe'); // battlements
  // east perimeter wall
  m.wallZ(-H, H, 33.6, 0, 4, 0.8, 'adobe');
  for (let z = -H + 0.8; z < H; z += 2.2) m.box(33.6, 4, z, 0.8, 0.45, 0.9, 'adobe');

  const both = (fn) => { fn(1); fn(-1); };
  const flip = (side, s) => (s > 0 ? side : side === 'n' ? 's' : side === 's' ? 'n' : side);

  both((s) => {
    // ---------------- West houses (form the east wall of the sniper alley)
    m.house(-18, 16 * s, 10, 8, 4, {
      mat: 'adobe', floorMat: 'tiles',
      doors: [{ side: flip('n', s), at: 2, door: true }, { side: 'w', at: s > 0 ? -1.5 : 1.5 }, { side: 'e', at: -2.5 * s }],
      windows: [{ side: flip('s', s), at: -2.5 }, { side: flip('n', s), at: -3 }],
    });
    // exterior stairs to the roof (east side, climbing toward the spawn)
    m.stairs(-12.1, 0, 14.5 * s, 1.3, 4.25, 6, s > 0 ? 'pz' : 'nz', 'wood');
    // domed roof shrine (cover on the roof)
    m.dome(-20.6, 4.25, 17.6 * s, 1.5, 'plaster', { sy: 0.95 });
    m.cylinder(-20.6, 4.25, 17.6 * s, 1.55, 0.35, 'adobe', { solid: false, seg: 20 });
    m.spire(-20.6, 5.6, 17.6 * s, 0.16, 0.8, 'metal', 6);
    // jump pad in the sniper alley up onto this roof
    m.pad(-28.6, 0, 9.5 * s, { to: [-20.5, 4.25, 13.4 * s] });
    m.crate(-15.5, 4.25, 18.5 * s, 1);

    // alley connectors between houses
    m.wallZ(4 * s, 12 * s, -23.2, 0, 4, 0.4, 'adobe');
    m.wallZ(23 * s, 26 * s, -23.2, 0, 4, 0.4, 'adobe');

    // ---------------- Sniper alley details
    m.box(-28.5, 0, 6 * s, 3.5, 1.1, 0.6, 'adobe'); // low cover
    m.crateStack(-30.5, 18 * s, [[0, 0], [0, 1.15], [0, 0.55, 1]]);
    // perch at each spawn end of the alley
    m.box(-29, 0, 29.5 * s, 7, 2.6, 4, 'adobe');
    m.stairs(-25, 0, 26 * s, 1.4, 2.6, 3.2, s > 0 ? 'pz' : 'nz', 'wood');
    m.box(-29, 2.6, 27.7 * s, 7, 0.9, 0.35, 'adobe');
    for (const px of [-31.5, -29, -26.5]) m.box(px, 3.5, 27.7 * s, 0.9, 0.45, 0.35, 'adobe');

    // ---------------- East houses
    m.house(18, 14 * s, 9, 9, 3.5, {
      mat: 'plaster', floorMat: 'wood',
      doors: [{ side: flip('n', s), at: -2 }, { side: 'w', at: 0, door: true }, { side: flip('s', s), at: 2.5 }],
      windows: [{ side: 'e', at: 0 }, { side: flip('n', s), at: 2 }],
      roofHole: { x: 3, z: 3 * s, w: 1.4, d: 1.4 },
    });
    m.ladder(21, 0, 17 * s, 3.75, 'pz');
    m.box(15, 3.75, 11 * s, 1.5, 0.9, 0.3, 'plaster');
    // zipline from the water tower down onto this roof
    m.zip([25.6, 9.4, 1.5 * s], [18.5, 6.35, 12.5 * s]);
    m.prop('table', 16, 0, 14 * s, 0);
    m.prop('chair', 16, 0, 15.2 * s, Math.PI);

    // two-storey corner building near spawn (east)
    m.house(27, 24 * s, 7, 7, 6.5, {
      mat: 'adobe', floorMat: 'tiles',
      doors: [{ side: 'w', at: 0, door: true }, { side: flip('n', s), at: 1.5 }],
      windows: [{ side: flip('n', s), at: -1.5, y0: 4, y1: 5.4 }, { side: 'w', at: 2, y0: 4, y1: 5.4 }],
    });
    m.gable(27, 6.75, 24 * s, 7.4, 7.4, 2.4, 'x', 'roof', { solid: false });
    // upper floor + interior stairs
    m.boxMM(23.7, 3.2, 20.7 * s, 28.6, 3.4, 27.3 * s, 'wood');
    m.boxMM(28.6, 3.2, 25.4 * s, 30.3, 3.4, 27.3 * s, 'wood'); // landing
    m.stairs(29.4, 0, 21 * s, 1.2, 3.4, 4.4, s > 0 ? 'pz' : 'nz', 'wood');

    // ---------------- Mid / bazaar
    m.wallX(-9, -3, 9 * s, 0, 1.1, 0.45, 'adobe');
    m.wallX(3, 9, 9 * s, 0, 1.1, 0.45, 'adobe');
    // market stalls (table + awning poles)
    for (const x of [-6.5, 6.5]) {
      m.box(x, 0, 4 * s, 2.6, 0.95, 1.1, 'wood');
      m.box(x - 1.25, 0, 4.7 * s, 0.12, 2.4, 0.12, 'wood');
      m.box(x + 1.25, 0, 4.7 * s, 0.12, 2.4, 0.12, 'wood');
      m.decor.push({ kind: 'awning', x, y: 2.4, z: 4.3 * s, w: 2.9, d: 1.8, color: x < 0 ? 0xdc2626 : 0x2563eb, tilt: s });
      m.prop('basket', x - 0.6, 0.95, 4 * s);
    }

    // ---------------- Grand arch gate between mid and spawn (walkable top, ladder on the spawn side)
    const archTop = m.arch(0, 0, 22 * s, 7, 2.6, 1.6, 'x', 'adobe', { pt: 1.3, crown: 0.7 });
    for (const px of [-4.3, -2.6, -0.9, 0.9, 2.6, 4.3]) m.box(px, archTop, 21.3 * s, 0.75, 0.6, 0.3, 'adobe'); // merlons (mid side)
    m.ladder(-4.15, 0, 23.05 * s, archTop, s > 0 ? 'pz' : 'nz');
    m.coin(1.5, archTop, 22 * s);

    // ---------------- Between mid and spawn
    m.crateStack(-10, 15 * s);
    m.crateStack(9, 17 * s, [[0, 0], [0, 1.15]]);
    m.prop('sandbags', 0, 0, 14 * s, 0);
    m.prop('barrel', -2.2, 0, 26 * s);
    m.prop('barrel', 2.5, 0, 26.5 * s);
    m.prop('cone', 3.2, 0, 11.5 * s);
    m.prop('plant', -7.4, 0, 23.5 * s);
    m.prop('bench', 10.5, 0, 25 * s, Math.PI / 2);
    m.prop('bin', -11, 0, 25 * s);
    m.prop('lamppost', -4.5, 0, 12 * s);
    m.prop('lamppost', 4.5, 0, -12 * s);

    // spawn cover
    m.box(-9, 0, 28.5 * s, 4, 1.2, 0.6, 'adobe');
    m.box(9, 0, 28.5 * s, 4, 1.2, 0.6, 'adobe');
    m.tree(-16, 30 * s, 6.5, 'palm');
    m.tree(16, 31 * s, 6, 'palm');
    m.tree(-26, 0 * s + 8 * s, 5.5, 'palm');

    // coin points
    m.coin(0, 0, 6 * s);
    m.coin(-28, 0, 12 * s);
    m.coin(-18, 0, 16 * s);
    m.coin(18, 0, 14 * s);
    m.coin(-17, 4.25, 18 * s);
    m.coin(27, 3.4, 24 * s);
    m.coin(12, 0, 5.6 * s);

    // ---------------- Arcade (columned, walkable roof) on the east of the main street
    for (const cz of [3.6, 7.1]) for (const cx of [8.9, 11.9]) m.cylinder(cx, 0, cz * s, 0.27, 3.2, 'stone', { seg: 12 });
    m.wallZ(1.6 * s, 7.4 * s, 12.25, 3.45, 0.55, 0.2, 'adobe');
    m.wallX(8.5, 12.35, 7.35 * s, 3.45, 0.55, 0.2, 'adobe');
    m.coin(10.4, 3.45, 5.4 * s);

    // ---------------- Explosive barrels
    m.xbarrel(-9.4, 0, 10.2 * s);
    m.xbarrel(22.3, 0, 6.1 * s);
    m.xbarrel(-24.3, 0, 3.3 * s);
  });

  // arcade roof + centre columns (spans the mirror line) and the jump pad up to it
  m.boxMM(8.5, 3.2, -7.4, 12.35, 3.45, 7.4, 'adobe');
  m.cylinder(8.9, 0, 0, 0.27, 3.2, 'stone', { seg: 12 });
  m.cylinder(11.9, 0, 0, 0.27, 3.2, 'stone', { seg: 12 });
  m.pad(15.4, 0, 0, { to: [10.4, 3.45, 1.4] });

  // zipline across mid between the two west roofs
  m.zip([-16.2, 6.85, 12.6], [-16.2, 6.85, -12.6]);

  // centre fountain
  m.cylinder(0, 0, 0, 2.7, 0.75, 'stone', { seg: 28 });
  m.cylinder(0, 0.62, 0, 2.45, 0.08, 'ice', { seg: 28, solid: false });
  m.cylinder(0, 0.75, 0, 0.42, 1.9, 'stone', { seg: 12 });
  m.cylinder(0, 2.65, 0, 1.05, 0.28, 'stone', { rt: 1.15, seg: 18 });
  m.spire(0, 2.93, 0, 0.22, 0.9, 'stone', 8);
  m.coin(-6, 0, 0);
  m.coin(6, 0, 0);
  m.coin(-28, 0, 0);
  m.prop('crate', -14, 0, 0.5);
  m.prop('barrel', 19.2, 0, -3.6);
  m.prop('pallet', 20, 0, 3.5);

  // ---------------- Water tower (east, centre)
  for (const [lx, lz] of [[25.3, -1.7], [28.7, -1.7], [25.3, 1.7], [28.7, 1.7]]) m.box(lx, 0, lz, 0.3, 6, 0.3, 'wood');
  m.box(27, 6, 0, 4, 0.3, 4, 'wood');
  m.box(28, 6.3, 0, 2, 2.6, 2.4, 'tank');
  m.box(25.1, 6.3, 0, 0.15, 0.8, 4, 'wood');
  m.ladder(24.6, 0, 0, 6.3, 'nx');
  m.coin(25.8, 6.3, 0.8);
  m.wallX(20, 23, 5, 0, 1.0, 0.4, 'adobe');
  m.wallX(20, 23, -5, 0, 1.0, 0.4, 'adobe');

  // ---------------- Spawns
  for (let i = 0; i < 6; i++) {
    const x = -7.5 + i * 3;
    m.spawn('A', x, 0.05, 31.5, 0);
    m.spawn('B', x, 0.05, -31.5, Math.PI);
  }
  const ffa = [[-28, 24], [-28, -24], [0, 31], [0, -31], [28, 10], [28, -10], [-18, 0], [18, 0], [-10, 18], [10, -18], [-29, 0], [26, 28], [26, -28]];
  for (const [x, z] of ffa) m.spawn('FFA', x, 0.05, z, Math.atan2(x, z));

  // ---------------- Lighting accents (interiors)
  m.light(-18, 3.2, 16, 0xffc07a, 0.8, 9);
  m.light(-18, 3.2, -16, 0xffc07a, 0.8, 9);

  return m.build();
}
