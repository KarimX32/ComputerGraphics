// HARBORLINE — dockyard at sunset. Mirror-symmetric across z = 0.
// West: big warehouse with a mezzanine. Mid: shipping-container maze under a gantry crane
// catwalk. East: piers on three levels over deadly water.
import { MapBuilder } from './dsl.js';

export function buildHarborline() {
  const m = new MapBuilder({
    id: 'harborline', name: 'Harborline', size: 70,
    theme: {
      sky: 'sunset', skyTop: 0x1e3a8a, skyHorizon: 0xfb923c, sunColor: 0xffb070, sunIntensity: 2.2,
      sunDir: [0.9, 0.36, -0.2], ambient: 0xa8bcff, ambientIntensity: 1.0, hemiGround: 0x7a5a44,
      fog: 0xf0a070, fogNear: 40, fogFar: 130, ground: 'asphalt',
    },
    blurb: 'Sunset dockyard — container maze, cranes and piers.',
  });

  const H = 35;
  m.bounds(H);
  m.boxMM(-H, -1, -H, 26, 0, H, 'asphalt');
  m.boxMM(25.6, 0, -H, 26, 0.25, H, 'concrete'); // dock curb
  m.addWater(26, -H, H, H, -0.9);
  m.killZone(26.05, -20, -H, H, -0.55, H);
  // sea wall at the far east so nobody swims off
  m.wallZ(-H, H, 34.6, -3, 5, 0.8, 'concrete');

  const both = (fn) => { fn(1); fn(-1); };
  const colors = ['red', 'blue', 'green', 'yellow', 'orange'];

  // ---------------- Warehouse (west)
  m.house(-20, 0, 14, 22, 7, {
    mat: 'metal', floorMat: 'concrete', roofMat: 'metal',
    doors: [{ side: 'e', at: -6, w: 2.4, h: 3, door: true, open: true }, { side: 'e', at: 6, w: 2.4, h: 3, door: true, open: true },
      { side: 'n', at: 2, w: 3, h: 3.2 }, { side: 's', at: 2, w: 3, h: 3.2 }],
    windows: [{ side: 'n', at: -5, y0: 4.2, y1: 5.6, w: 2 }, { side: 's', at: -5, y0: 4.2, y1: 5.6, w: 2 },
      { side: 'e', at: 0, y0: 4.2, y1: 5.6, w: 3 }],
  });
  // mezzanine along the west wall
  m.boxMM(-26.8, 3.4, -10.8, -23, 3.6, 10.8, 'grate');
  m.boxMM(-23.1, 3.6, -10.8, -22.95, 4.6, -8.3, 'metal');
  m.boxMM(-23.1, 3.6, -6.7, -22.95, 4.6, 6.7, 'metal');
  m.boxMM(-23.1, 3.6, 8.3, -22.95, 4.6, 10.8, 'metal');
  both((s) => {
    m.stairs(-22.4, 0, 3 * s, 1.2, 3.6, 5, s > 0 ? 'pz' : 'nz', 'metal');
    m.crateStack(-17, 6 * s, [[0, 0], [1.15, 0], [0, 1.15], [0.55, 0.5, 1]]);
    m.prop('pallet', -15, 0, 9 * s);
    m.prop('barrel', -14.5, 0, 2.5 * s);
    m.coin(-25, 3.6, 7 * s);
    m.coin(-16, 0, 3 * s);
  });
  // warehouse roof: reachable by an outside ladder or the crane ziplines; vents + skylight as cover
  m.ladder(-27.55, 0, 0, 7.25, 'nx');
  m.box(-20, 7.25, 0, 2.2, 1.1, 5, 'metal'); // ridge vent
  m.boxMM(-20.5, 7.25, -9.6, -16, 7.5, -6.4, 'glassroof');
  m.boxMM(-20.5, 7.25, 6.4, -16, 7.5, 9.6, 'glassroof');
  for (const [vx, vz] of [[-24.5, -8], [-24.5, 8], [-15, 0]]) m.cylinder(vx, 7.25, vz, 0.45, 1.0, 'darkmetal', { seg: 10 });
  m.coin(-23.5, 7.25, 3);
  m.light(-20, 6.4, -5, 0xffe4b5, 1.0, 14);
  m.light(-20, 6.4, 5, 0xffe4b5, 1.0, 14);

  both((s) => {
    // ---------------- Container maze
    m.container(1, 5 * s, false, colors[0]);
    m.container(-6, 9 * s, true, colors[1]);
    m.container(7.5, 10 * s, true, colors[2]);
    m.container(15, 4.5 * s, false, colors[3]);
    m.container(15, 4.5 * s, false, colors[4], 2.6);
    m.ladder(11.6, 0, 4.5 * s, 5.2, 'nx');
    m.container(19, 13 * s, true, colors[0]);
    m.container(-2, 16 * s, false, colors[2]);
    m.container(-2, 16 * s, false, colors[3], 2.6);
    m.ladder(-2, 0, 14.5 * s, 5.2, s > 0 ? 'nz' : 'pz');
    m.prop('tires', 4.5, 0, 8 * s);
    m.prop('cone', 10, 0, 2 * s);
    m.prop('crate', -3, 0, 2.5 * s);
    m.coin(4.5, 0, 12.5 * s);
    m.coin(15, 5.2, 4.5 * s);
    m.coin(-2, 5.2, 16 * s);
    // jump pad onto the double stack
    m.pad(21.2, 0, 7.6 * s, { to: [15.4, 5.2, 4.6 * s] });
    // ziplines: crane catwalk end -> warehouse roof
    m.zip([4.6, 10.9, 10.5 * s], [-14.6, 9.85, 8.6 * s]);
    // explosive barrels in the maze
    m.xbarrel(-9.4, 0, 12.9 * s);
    m.xbarrel(22.8, 0, 2.6 * s);
    m.xbarrel(-3.6, 0, 6.6 * s);

    // ---------------- Gantry crane legs + catwalk
    m.box(12, 0, 10.5 * s, 1, 8, 1, 'crane');
    m.box(4, 0, 10.5 * s, 1, 8, 1, 'crane');
    m.ladder(12, 0, 11.3 * s, 8.4, s > 0 ? 'pz' : 'nz');

    // ---------------- Piers
    m.boxMM(26, -0.4, 10 * s, 33, 0, 14 * s, 'planks');
    m.prop('buoy', 33.5, -0.6, 16 * s);
    m.prop('lifebuoy', 29, 0, 14.2 * s);
    m.prop('barrel', 31.5, 0, 11 * s);
    m.coin(30, 0, 12 * s);

    // ---------------- Spawn yards
    m.container(-12, 29 * s, false, colors[1]);
    m.container(14, 29 * s, false, colors[4]);
    m.box(0, 0, 25.5 * s, 5, 1.1, 0.7, 'concrete');
    m.prop('sandbags', -6, 0, 24 * s);
    m.prop('sandbags', 7, 0, 24 * s);
    m.prop('lamppost', -4, 0, 21 * s);
    m.prop('bin', 20, 0, 24 * s);
    m.prop('hydrant', -26, 0, 20 * s);
    m.fence(-10, 21 * s, -4, 21 * s, 1.1, 'metal');
    // fuel tanks by the west lane
    m.cylinder(-29.6, 0, 26.5 * s, 2.3, 5.2, 'tank', { seg: 20 });
    m.dome(-29.6, 5.2, 26.5 * s, 2.3, 'tank', { sy: 0.35, solid: false });
    // bollards along the dock edge
    for (const bz of [5, 17, 24]) m.cylinder(25.1, 0, bz * s, 0.2, 0.8, 'darkmetal', { seg: 8 });

    // west lane cover
    m.box(-30, 0, 15 * s, 2, 1.2, 4, 'concrete');
    m.prop('crate', -30.5, 0, 6 * s);
    m.coin(-30, 0, 20 * s);
  });

  // catwalk across both crane legs (one piece spanning z)
  m.boxMM(3.4, 8, -11, 12.6, 8.3, -10, 'grate');
  m.boxMM(3.4, 8, 10, 12.6, 8.3, 11, 'grate');
  m.boxMM(7.3, 8, -10, 8.7, 8.3, 10, 'grate');
  m.boxMM(7.25, 8.3, -10, 7.35, 9.2, 10, 'crane');
  m.boxMM(8.65, 8.3, -10, 8.75, 9.2, -1, 'crane');
  m.boxMM(8.65, 8.3, 1, 8.75, 9.2, 10, 'crane');
  m.decor.push({ kind: 'craneArm', x: 8, y: 9.5, z: 0 });
  // the big one: crane catwalk -> raised pier
  m.zip([8, 10.9, 0], [27.6, 4.1, -1.4]);
  m.coin(8, 8.3, 0);

  // centre container (sits on the mirror line)
  m.container(7, 0, true, 'orange');
  m.coin(3.5, 0, 0);

  // raised pier + boat cabin on the centre line
  m.boxMM(26, 1.2, -2.5, 34, 1.5, 2.5, 'planks');
  m.stairs(22.7, 0, 0, 2, 1.5, 3, 'px', 'planks');
  m.box(32, 1.5, 0, 3, 1.5, 3, 'boat');
  m.ladder(30.2, 1.5, 0, 1.5, 'nx');
  m.coin(29, 1.5, 1.8);
  m.decor.push({ kind: 'pilings', x0: 26.5, x1: 33.5, z0: -2.2, z1: 2.2, y: 1.2 });
  m.decor.push({ kind: 'pilings', x0: 26.5, x1: 32.5, z0: 10.3, z1: 13.7, y: -0.4 });
  m.decor.push({ kind: 'pilings', x0: 26.5, x1: 32.5, z0: -13.7, z1: -10.3, y: -0.4 });

  for (let i = 0; i < 6; i++) {
    const x = -8 + i * 3.2;
    m.spawn('A', x, 0.05, 31.5, 0);
    m.spawn('B', x, 0.05, -31.5, Math.PI);
  }
  const ffa = [[-24, 30], [-24, -30], [-20, 0], [0, 22], [0, -22], [20, 20], [20, -20], [14, 0], [30, 12], [30, -12], [-26, 6], [-5, 1]];
  for (const [x, z] of ffa) m.spawn('FFA', x, 0.05, z, Math.atan2(x, z));

  m.light(30, 3, 0, 0xffa25e, 0.9, 10);
  m.light(-4, 4, 21, 0xfff1c1, 0.7, 10);
  m.light(-4, 4, -21, 0xfff1c1, 0.7, 10);
  return m.build();
}
