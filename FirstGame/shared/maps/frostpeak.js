// FROSTPEAK — snowy research outpost. Mirror-symmetric across z = 0.
// A central ridge with a radio tower splits the map; two covered bunker tunnels cut through
// it. Snow terraces on the west, a frozen (slippery) pond on the east.
import { MapBuilder } from './dsl.js';

export function buildFrostpeak() {
  const m = new MapBuilder({
    id: 'frostpeak', name: 'Frostpeak', size: 70,
    theme: {
      sky: 'overcast', skyTop: 0x8fa3b8, skyHorizon: 0xdfe7ee, sunColor: 0xe8f0ff, sunIntensity: 1.5,
      sunDir: [-0.4, 0.7, 0.5], ambient: 0xcfdcec, ambientIntensity: 1.0, hemiGround: 0xe2e8f0,
      fog: 0xd7e0ea, fogNear: 30, fogFar: 110, ground: 'snow', snow: true,
    },
    blurb: 'Snowy outpost — hills, bunker tunnels, frozen pond.',
  });

  const H = 35;
  m.bounds(H);
  m.boxMM(-H, -1, -H, H, 0, H, 'snow');
  m.boxMM(23, 0, -9, 33, 0.03, 9, 'ice'); // frozen pond

  // ---------------- Central ridge with tunnel gaps at x = ±12
  const RH = 3.5;
  m.boxMM(-24, 0, -4, -13.6, RH, 4, 'rock');
  m.boxMM(-10.4, 0, -4, 10.4, RH, 4, 'rock');
  m.boxMM(13.6, 0, -4, 24, RH, 4, 'rock');
  for (const tx of [-12, 12]) {
    m.boxMM(tx - 1.6, 2.8, -4, tx + 1.6, RH, 4, 'rock'); // roof inside ridge
    m.light(tx, 2.5, 0, 0x9fd8ff, 0.9, 8);
  }

  // radio tower on the ridge
  for (const [lx, lz] of [[-1.3, -1.3], [1.3, -1.3], [-1.3, 1.3], [1.3, 1.3]]) m.box(lx, RH, lz, 0.25, 5.5, 0.25, 'metal');
  m.box(0, RH + 5.5, 0, 3.4, 0.25, 3.4, 'grate');
  m.box(-1.6, RH + 5.75, 0, 0.12, 0.9, 3.4, 'metal');
  m.box(1.6, RH + 5.75, 0, 0.12, 0.9, 3.4, 'metal');
  m.ladder(0, RH, 1.75, 5.75, 'pz');
  m.decor.push({ kind: 'antenna', x: 0, y: RH + 5.75, z: -1.2, h: 6 });
  m.coin(0.5, RH + 5.75, -0.6);
  m.coin(-6, RH, 0);
  m.coin(6, RH, 0);
  m.coin(-12, 0, 0);
  m.coin(12, 0, 0);
  m.coin(28, 0.03, 0);

  // radar dome on the frozen lake
  m.cylinder(31.5, 0.03, 0, 2.2, 2.0, 'concrete', { seg: 20 });
  m.dome(31.5, 2.03, 0, 2.35, 'plaster', { sy: 1 });
  m.cylinder(31.5, 4.2, 0, 0.12, 1.6, 'metal', { seg: 6, solid: false });

  const both = (fn) => { fn(1); fn(-1); };
  both((s) => {
    const dz = s > 0 ? 'nz' : 'pz';
    // ramps up the ridge (centre and flanks)
    m.ramp(0, 0, 9.5 * s, 4, RH, 5.5, dz, 'snow');
    m.ramp(-20, 0, 9.5 * s, 3, RH, 5.5, dz, 'snow');
    m.ramp(20, 0, 9.5 * s, 3, RH, 5.5, dz, 'snow');
    // jump pad from the ridge up to the tower platform, ziplines from the tower to the bunker roofs
    m.pad(0.82, RH, 3.15 * s, { to: [0.82, RH + 5.75, 0.45 * s], arc: 1.6 });
    m.zip([0, RH + 8.35, 1.1 * s], [16, 5.65, 22.6 * s]);
    // ridge-top cover
    m.box(-6, RH, 2.8 * s, 2.5, 1.0, 0.5, 'rock');
    m.box(6, RH, 2.8 * s, 2.5, 1.0, 0.5, 'rock');

    // covered tunnel extensions (bunker corridors)
    for (const tx of [-12, 12]) {
      m.boxMM(tx - 1.9, 0, 4 * s, tx - 1.5, 2.8, 10 * s, 'concrete');
      m.boxMM(tx + 1.5, 0, 4 * s, tx + 1.9, 2.8, 10 * s, 'concrete');
      m.boxMM(tx - 1.9, 2.8, 4 * s, tx + 1.9, 3.2, 10 * s, 'concrete');
      m.light(tx, 2.5, 7 * s, 0x9fd8ff, 0.7, 6);
      m.prop('crate', tx + 0.8, 0, 6.5 * s);
    }

    // west snow terraces
    m.boxMM(-H, 0, 12 * s, -24, 1.6, 22 * s, 'snow');
    m.boxMM(-H, 1.6, 15 * s, -28, 3.2, 21 * s, 'snow');
    m.ramp(-21, 0, 17 * s, 2.5, 1.6, 3, 'nx', 'snow');
    m.stairs(-25.6, 1.6, 16 * s, 1.6, 1.6, 2.4, 'nx', 'rock');
    m.box(-25, 1.6, 13 * s, 1.6, 1.0, 1.0, 'rock');
    m.coin(-31, 3.2, 18 * s);
    m.tree(-30, 8 * s, 6, 'pine');
    m.tree(-26, 26 * s, 7, 'pine');
    m.tree(-32, 28 * s, 6.5, 'pine');

    // bunkers (pillboxes) by each spawn
    m.house(-16, 24 * s, 7, 5, 2.8, {
      mat: 'concrete', floorMat: 'concrete', roofMat: 'concrete',
      doors: [{ side: s > 0 ? 's' : 'n', at: 0, door: true, open: true }],
      windows: [{ side: s > 0 ? 'n' : 's', at: -1.8, y0: 1.2, y1: 1.8, w: 2 }, { side: s > 0 ? 'n' : 's', at: 1.8, y0: 1.2, y1: 1.8, w: 2 }],
    });
    // grain-silo style fuel store next to the west bunker
    m.cylinder(-22.5, 0, 26 * s, 1.5, 4.5, 'metal', { seg: 16 });
    m.dome(-22.5, 4.5, 26 * s, 1.5, 'metal', { sy: 0.45, solid: false });
    m.house(16, 24 * s, 7, 5, 2.8, {
      mat: 'concrete', floorMat: 'concrete', roofMat: 'concrete',
      doors: [{ side: s > 0 ? 's' : 'n', at: 0 }, { side: 'w', at: 0 }],
      windows: [{ side: s > 0 ? 'n' : 's', at: 0, y0: 1.2, y1: 1.8, w: 3 }],
    });
    m.ladder(19.8, 0, 24 * s, 3.05, 'px');
    m.coin(-16, 0, 24 * s);

    // research cabins (east), flat roof
    m.house(27, 16 * s, 6, 6, 3, {
      mat: 'woodwall', floorMat: 'wood', roofMat: 'roof',
      doors: [{ side: 'w', at: 0, door: true }], windows: [{ side: s > 0 ? 'n' : 's', at: 0 }],
    });
    m.gable(27, 3.25, 16 * s, 6.4, 6.4, 2, 'z', 'roof', { solid: false });
    m.cylinder(28.6, 3.25, 17.4 * s, 0.25, 2.2, 'brick', { seg: 8, solid: false }); // chimney
    m.prop('table', 27, 0, 16.6 * s);
    m.prop('chair', 26, 0, 15.6 * s);
    m.coin(28, 0, 17.5 * s);

    // mid cover
    m.xbarrel(5, 0, 14 * s);
    m.xbarrel(-13.4, 0, 11.4 * s);
    m.xbarrel(23.6, 0, 13.4 * s);
    m.prop('sandbags', -5, 0, 15 * s);
    m.prop('snowman', 9, 0, 19 * s);
    m.prop('tires', -8, 0, 20 * s);
    m.prop('lamppost', 3, 0, 22 * s);
    m.box(0, 0, 18 * s, 3.5, 1.2, 0.6, 'concrete');
    m.box(-28, 0, 4 * s, 1.5, 1.4, 1.5, 'rock');
    m.box(30, 0, 11 * s, 2.5, 1.0, 1.0, 'rock');
    m.prop('crate', 25, 0.03, 5 * s);
    m.tree(32, 30 * s, 6, 'pine');
    m.tree(-4, 30 * s, 5.5, 'pine');

    m.coin(-5, 0, 11 * s);
    m.coin(20, 0, 14 * s);
  });

  for (let i = 0; i < 6; i++) {
    const x = -7.5 + i * 3;
    m.spawn('A', x, 0.05, 31.5, 0);
    m.spawn('B', x, 0.05, -31.5, Math.PI);
  }
  const ffa = [[-30, 30], [-30, -30], [30, 30], [30, -30], [-12, 0], [12, 0], [0, 14], [0, -14], [28, 0], [-30, 0], [-18, 12], [18, -12]];
  for (const [x, z] of ffa) m.spawn('FFA', x, 0.05, z, Math.atan2(x, z));

  return m.build();
}
