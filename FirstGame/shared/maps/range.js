// THE RANGE — neon indoor shooting hall for Target Range mode.
// Six booths on a raised stand face a giant curved LED wall where targets pop up.
import { MapBuilder } from './dsl.js';

export const RANGE_WALL = { cx: 0, cz: 10, r: 32, a0: -0.62, a1: 0.62, y0: 0.6, y1: 12 };
export const BOOTH_X = [-8, -4.8, -1.6, 1.6, 4.8, 8];
const STAND_Y = 1.0;

export function buildRange() {
  const m = new MapBuilder({
    id: 'range', name: 'The Range', size: 44,
    theme: {
      sky: 'indoor', skyTop: 0x05030c, skyHorizon: 0x120a24, sunColor: 0xb4a0ff, sunIntensity: 0.4,
      sunDir: [0.2, 1, 0.3], ambient: 0x6050a0, ambientIntensity: 0.9, hemiGround: 0x101018,
      fog: 0x0b0716, fogNear: 30, fogFar: 90, ground: 'darktiles', indoor: true,
    },
    blurb: 'Neon shooting hall.',
  });

  m.boxMM(-22, -1, -26, 22, 0, 18, 'darktiles');
  // hall walls + ceiling
  m.boxMM(-22, 0, 16, 22, 15, 18, 'panel');
  m.boxMM(-22, 0, -26, 22, 15, -24.5, 'panel', { vis: false });
  m.boxMM(-23, 0, -26, -21.5, 15, 18, 'panel');
  m.boxMM(21.5, 0, -26, 23, 15, 18, 'panel');
  m.boxMM(-22, 15, -26, 22, 15.5, 18, 'panel');

  // the stand
  m.boxMM(-10.4, 0, 8, 10.4, STAND_Y, 14.5, 'darkmetal');
  // booth dividers + counters + back wall
  for (let i = 0; i <= 6; i++) {
    const x = -9.6 + i * 3.2;
    // tall only behind the shooter; the front half is counter-height (+ invisible wall) so
    // angled shots at the far side of the LED wall are never blocked by a neighbour's divider
    m.boxMM(x - 0.08, STAND_Y, 11.5, x + 0.08, STAND_Y + 2.4, 13.4, 'neonpanel');
    m.boxMM(x - 0.08, STAND_Y, 8, x + 0.08, STAND_Y + 1.05, 11.5, 'neonpanel');
    m.boxMM(x - 0.08, STAND_Y + 1.05, 8, x + 0.08, STAND_Y + 2.4, 11.5, 'invis', { vis: false });
  }
  m.boxMM(-9.6, STAND_Y, 13.4, 9.6, STAND_Y + 2.4, 13.6, 'neonpanel');
  m.boxMM(-9.6, STAND_Y, 8, 9.6, STAND_Y + 1.05, 8.6, 'counter');
  // invisible front shield so nobody hops the counter
  m.boxMM(-9.6, STAND_Y + 1.05, 7.9, 9.6, STAND_Y + 4, 8.1, 'invis', { vis: false });
  m.boxMM(-9.6, STAND_Y + 2.4, 8, 9.6, STAND_Y + 4, 13.6, 'invis', { vis: false });

  // invisible backstop (bullets hit this behind the LED wall)
  m.boxMM(-22, 0, -24, 22, 15, -23.2, 'invis', { vis: false });

  m.decor.push({ kind: 'ledwall', ...RANGE_WALL });
  m.decor.push({ kind: 'neonstrip', x0: -10.4, x1: 10.4, y: STAND_Y + 0.02, z: 7.98, color: 0xec4899 });
  m.decor.push({ kind: 'neonstrip', x0: -21.4, x1: 21.4, y: 14.8, z: 15.9, color: 0x22d3ee });
  m.decor.push({ kind: 'screen', x: -15, y: 9, z: 6, w: 7, h: 4, ry: 0.5, label: 'scoreA' });
  m.decor.push({ kind: 'screen', x: 15, y: 9, z: 6, w: 7, h: 4, ry: -0.5, label: 'scoreB' });

  BOOTH_X.forEach((x, i) => {
    m.spawn('FFA', x, STAND_Y + 0.05, 11, 0);
    m.spawn(i < 3 ? 'A' : 'B', x, STAND_Y + 0.05, 11, 0);
    m.decor.push({ kind: 'boothnum', x, y: STAND_Y + 2.15, z: 8.05, n: i + 1 });
  });

  m.light(0, 13, 0, 0xa78bfa, 1.2, 40);
  m.light(-12, 6, 10, 0xec4899, 1.0, 16);
  m.light(12, 6, 10, 0x22d3ee, 1.0, 16);
  return m.build();
}

/** Position on the curved LED wall for normalized coords u (0..1 across) and v (0..1 up). */
export function rangeWallPoint(u, v) {
  const a = RANGE_WALL.a0 + (RANGE_WALL.a1 - RANGE_WALL.a0) * u;
  const r = RANGE_WALL.r - 0.15;
  return {
    x: RANGE_WALL.cx + Math.sin(a) * r,
    y: RANGE_WALL.y0 + (RANGE_WALL.y1 - RANGE_WALL.y0) * v,
    z: RANGE_WALL.cz - Math.cos(a) * r,
    a,
  };
}
