// Parametric weapon models assembled from each weapon's data, with sight/muzzle attachments
// and animatable parts (mag, bolt / charging handle, pistol slide, pump, revolver cylinder,
// LMG feed cover, break-action barrels). Guns point down -Z; origin = grip.
import * as GL from '../gl/index.js';
import { Kit, vcMaterial } from './modelkit.js';
import { WEAPONS } from '../../../shared/data/weapons.js';
import { reticleMaterial } from './shaders.js';

const DARK = 0x16181d;
const BLACK = 0x07080a;
const STEEL = 0x4b5563;
const BRIGHT = 0x9aa3ae;
const SHELL_RED = 0xb91c1c;
const BRASS = 0xc9a24a;
const IRON_Y = 0.16; // rifle iron-sight eye line (above the rail)

function mesh(k, opts) {
  const m = new GL.Mesh(k.geometry(), vcMaterial(opts || { metal: 0.35, rough: 0.5 }));
  return m;
}

function triggerGroup(k, z, y = -0.02) {
  k.box(0.012, 0.007, 0.075, 0, y - 0.03, z - 0.035, DARK); // guard bottom
  k.box(0.012, 0.03, 0.008, 0, y - 0.017, z - 0.072, DARK); // guard front
  k.box(0.006, 0.026, 0.008, 0, y - 0.012, z - 0.03, BRIGHT, 0.35); // trigger
}

/**
 * Builds the static body into `k` and moving parts into the kits in `P`
 * (each part kit is in coordinates relative to its pivot, given in info.pivots).
 */
function bodyFor(w, k, P, iron = true) {
  const M = w.model;
  const L = M.len;
  const c = M.color, a = M.accent;
  // receiver sits above the grip; muzzle end at z = -(L*0.62)
  const front = -L * 0.62, back = L * 0.38;
  const info = { muzzleZ: front, aimY: 0.11, sightZ: -0.02, magPos: [0, -0.05, -0.1], railY: 0.095, pivots: {}, port: null };
  switch (M.kind) {
    case 'rifle': case 'dmr': case 'lmg': case 'smg': case 'laser': {
      const recLen = L * (M.kind === 'smg' ? 0.55 : 0.5);
      const recZ = -recLen * 0.25;
      k.box(0.07, 0.11, recLen, 0, 0.04, recZ, c);
      k.box(0.072, 0.02, recLen * 0.7, 0, -0.005, recZ + recLen * 0.05, M.kind === 'laser' ? c : DARK); // lower receiver seam
      k.box(0.062, 0.03, recLen * 0.9, 0, 0.11, recZ, DARK); // top rail
      for (let i = 0; i < 7; i++) k.box(0.066, 0.006, 0.01, 0, 0.127, recZ - recLen * 0.4 + (i * recLen * 0.8) / 6, BLACK); // rail teeth
      const hgLen = L * 0.3;
      const hgZ = -recLen * 0.75 - hgLen / 2 + 0.02;
      k.box(0.075, 0.085, hgLen, 0, 0.03, hgZ, M.kind === 'laser' ? a : c);
      if (M.kind !== 'laser') {
        // vent slots on both sides of the handguard
        for (let i = 0; i < 4; i++) {
          const z = hgZ - hgLen * 0.33 + (i * hgLen * 0.66) / 3;
          k.box(0.003, 0.02, hgLen * 0.12, -0.038, 0.04, z, BLACK);
          k.box(0.003, 0.02, hgLen * 0.12, 0.038, 0.04, z, BLACK);
        }
        k.box(0.077, 0.012, hgLen * 0.96, 0, 0.074, hgZ, DARK); // handguard top strip
      }
      const barrelLen = Math.max(0.05, -front - recLen * 0.75 - hgLen + 0.02 + 0.06);
      k.cyl(0.016, 0.016, barrelLen + hgLen, 0, 0.045, front + (barrelLen + hgLen) / 2, STEEL, 8, Math.PI / 2);
      if (M.kind === 'laser') {
        k.cyl(0.035, 0.035, 0.1, 0, 0.045, front + 0.05, a, 10, Math.PI / 2);
        k.torus(0.04, 0.01, 0, 0.045, front + 0.13, a, 0, 0, 0, 12);
        k.torus(0.04, 0.01, 0, 0.045, front + 0.2, a, 0, 0, 0, 12);
      } else {
        // slotted flash hider
        k.cyl(0.021, 0.021, 0.05, 0, 0.045, front + 0.025, DARK, 8, Math.PI / 2);
        k.box(0.044, 0.006, 0.03, 0, 0.045, front + 0.02, BLACK);
        // gas block
        k.box(0.03, 0.03, 0.03, 0, 0.055, hgZ - hgLen / 2 - 0.02, DARK);
      }
      if (iron && M.kind !== 'laser') {
        // iron sights: the eye line (IRON_Y) runs through the rear notch to the tip of the front post
        const fz = front + 0.07, rz = recLen * 0.2 - 0.04;
        k.box(0.034, 0.03, 0.03, 0, 0.075, fz, DARK); // front sight block on the barrel
        k.box(0.007, IRON_Y - 0.09, 0.008, 0, (IRON_Y + 0.09) / 2, fz, DARK); // post, tip exactly on the eye line
        k.box(0.006, 0.07, 0.01, 0.019, 0.125, fz, DARK); // protective ears
        k.box(0.006, 0.07, 0.01, -0.019, 0.125, fz, DARK);
        k.box(0.002, 0.004, 0.002, 0, IRON_Y - 0.001, fz - 0.005, 0xfb923c); // bright tip dot
        k.box(0.036, 0.016, 0.026, 0, 0.133, rz, DARK); // rear sight base on the rail
        k.box(0.009, 0.024, 0.01, 0.0115, IRON_Y - 0.003, rz, DARK); // slim rear ears, notch between
        k.box(0.009, 0.024, 0.01, -0.0115, IRON_Y - 0.003, rz, DARK);
      }
      k.box(0.045, 0.12, 0.06, 0, -0.06, 0.02, DARK, 0.25); // grip
      k.box(0.047, 0.05, 0.004, 0, -0.07, 0.052, BLACK, 0.25); // grip texture band
      triggerGroup(k, -0.0);
      // stock
      if (M.stock === 'solid' || M.stock === 'heavy') {
        k.box(0.06, M.stock === 'heavy' ? 0.13 : 0.1, back - 0.02, 0, 0.02, back / 2 + 0.04, M.stock === 'heavy' ? c : DARK);
        k.box(0.064, M.stock === 'heavy' ? 0.135 : 0.105, 0.02, 0, 0.02, back + 0.03, BLACK); // butt pad
      }
      if (M.stock === 'skeleton') { k.box(0.02, 0.02, back, 0, 0.07, back / 2 + 0.04, DARK); k.box(0.02, 0.02, back, 0, -0.01, back / 2 + 0.04, DARK); k.box(0.03, 0.11, 0.03, 0, 0.03, back + 0.03, DARK); }
      if (M.stock === 'fold') k.box(0.02, 0.06, back * 0.7, 0.04, 0.04, back * 0.35 + 0.04, DARK);
      if (M.kind === 'lmg') {
        k.box(0.015, 0.1, 0.015, 0.03, -0.02, front + 0.12, DARK, 0.5); k.box(0.015, 0.1, 0.015, -0.03, -0.02, front + 0.12, DARK, -0.5); // bipod
        k.box(0.02, 0.05, 0.03, 0, 0.1, front + 0.3, DARK); // carry handle post
        k.box(0.016, 0.016, 0.12, 0, 0.14, front + 0.3, DARK);
        // feed cover hinged at its front edge
        info.pivots.cover = [0, 0.125, -0.17];
        P.cover.box(0.09, 0.03, 0.18, 0, 0.008, 0.09, a);
        P.cover.box(0.03, 0.014, 0.02, 0, 0.024, 0.165, BLACK); // latch
        P.cover.box(0.094, 0.006, 0.16, 0, -0.004, 0.09, DARK);
      }
      k.box(0.08, 0.02, 0.04, 0, 0.01, -0.1, a); // accent stripe
      const magZ = -recLen * 0.25 - 0.06;
      if (M.mag !== 'top' && M.kind !== 'laser') k.box(0.06, 0.035, 0.075, 0, -0.022, magZ, c); // magwell
      if (M.kind !== 'laser') {
        k.box(0.003, 0.03, 0.075, 0.0365, 0.06, recZ + recLen * 0.12, BLACK); // ejection port (right side)
        k.box(0.002, 0.008, recLen * 0.45, -0.0355, 0.075, recZ + recLen * 0.25, BLACK); // charging slot (left side)
        k.box(0.012, 0.022, 0.012, -0.037, 0.03, recZ + recLen * 0.1, BRIGHT); // mag release button
        // bolt carrier face (seen through the port) + charging handle; both slide back on each shot
        info.pivots.bolt = [0, 0.075, recZ + recLen * 0.12];
        P.bolt.box(0.002, 0.024, 0.045, 0.0372, -0.015, 0, BRIGHT);
        P.bolt.box(0.018, 0.016, 0.026, -0.045, 0, recLen * 0.12, STEEL);
        P.bolt.box(0.008, 0.02, 0.012, -0.056, 0, recLen * 0.12 + 0.006, DARK);
        info.port = [0.04, 0.062, recZ + recLen * 0.12];
      }
      info.magPos = [0, -0.06, magZ];
      info.aimY = IRON_Y;
      info.sightZ = -recLen * 0.2;
      info.railY = 0.125; // optics sit on top of the rail, not inside it
      break;
    }
    case 'shotgun': {
      const pumpAction = w.fire === 'pump';
      k.box(0.07, 0.1, 0.22, 0, 0.04, -0.06, c);
      k.box(0.072, 0.012, 0.2, 0, 0.093, -0.06, DARK); // receiver top
      k.cyl(0.02, 0.02, -front, 0, 0.065, front / 2 - 0.05, STEEL, 8, Math.PI / 2);
      k.cyl(0.023, 0.023, 0.03, 0, 0.065, front + 0.015, DARK, 8, Math.PI / 2); // muzzle ring
      k.cyl(0.017, 0.017, -front * 0.8, 0, 0.025, front * 0.4 - 0.05, DARK, 8, Math.PI / 2); // tube
      k.box(0.045, 0.12, 0.06, 0, -0.06, 0.04, DARK, 0.3);
      triggerGroup(k, 0.02);
      k.box(0.06, 0.1, back, 0, 0.02, back / 2 + 0.06, M.stock === 'wood' ? 0x7c4a21 : DARK);
      k.box(0.064, 0.105, 0.02, 0, 0.02, back + 0.07, BLACK); // recoil pad
      k.box(0.02, 0.02, 0.02, 0, 0.09, front + 0.04, 0xf97316); // bead
      k.box(0.003, 0.035, 0.08, 0.036, 0.055, -0.07, BLACK); // ejection port
      info.port = [0.04, 0.055, -0.07];
      info.aimY = 0.1;
      info.magPos = null;
      if (pumpAction) {
        info.pump = [0, 0.03, front * 0.55];
        // side saddle with spare shells (faces the player)
        k.box(0.006, 0.045, 0.11, -0.038, 0.035, -0.07, DARK);
        for (let i = 0; i < 4; i++) {
          k.cyl(0.009, 0.009, 0.04, -0.046, 0.035, -0.11 + i * 0.026, SHELL_RED, 8);
          k.cyl(0.0095, 0.0095, 0.008, -0.046, 0.011, -0.11 + i * 0.026, BRASS, 8);
        }
        k.box(0.003, 0.03, 0.07, 0, -0.012, -0.08, BLACK); // loading port underneath
      } else {
        // box-fed auto shotgun: magazine + charging handle instead of a pump
        k.box(0.08, 0.07, 0.2, 0, 0.03, front * 0.5, a); // fixed forend
        info.magPos = [0, -0.03, -0.11];
        info.pivots.bolt = [0, 0.07, -0.07];
        P.bolt.box(0.002, 0.026, 0.05, 0.0372, -0.015, 0, BRIGHT);
        P.bolt.box(0.018, 0.016, 0.026, -0.045, 0, 0.06, STEEL);
      }
      break;
    }
    case 'sniper': {
      k.box(0.075, 0.1, 0.4, 0, 0.04, -0.05, c);
      k.cyl(0.018, 0.02, -front - 0.15, 0, 0.055, front / 2 - 0.12, STEEL, 8, Math.PI / 2);
      k.cyl(0.026, 0.026, 0.07, 0, 0.055, front + 0.035, DARK, 8, Math.PI / 2); // muzzle brake
      k.box(0.06, 0.008, 0.05, 0, 0.055, front + 0.035, BLACK);
      k.box(0.08, 0.075, 0.32, 0, 0.02, -0.35, c);
      k.box(0.045, 0.12, 0.06, 0, -0.06, 0.06, DARK, 0.3);
      triggerGroup(k, 0.04);
      k.box(0.065, 0.13, back, 0, 0.01, back / 2 + 0.08, c);
      k.box(0.07, 0.135, 0.02, 0, 0.01, back + 0.09, BLACK);
      k.box(0.07, 0.04, 0.12, 0, 0.09, back * 0.7, a); // cheek rest
      k.box(0.004, 0.025, 0.11, 0.038, 0.072, 0.01, BLACK); // ejection port
      k.cyl(0.016, 0.016, 0.06, 0, 0.075, 0.13, STEEL, 8, Math.PI / 2); // bolt shroud
      // bolt handle: lifts up then slides back on every shot
      info.pivots.bolt = [0, 0.075, 0.07];
      P.bolt.cyl(0.0145, 0.0145, 0.12, 0, 0, -0.04, BRIGHT, 8, Math.PI / 2);
      P.bolt.box(0.055, 0.012, 0.012, 0.035, 0.0, 0.0, STEEL);
      P.bolt.sphere(0.018, 0.066, 0.0, 0.0, STEEL, 8, 6);
      // bipod
      k.box(0.012, 0.14, 0.012, 0.03, -0.04, front + 0.25, DARK, 0.4);
      k.box(0.012, 0.14, 0.012, -0.03, -0.04, front + 0.25, DARK, 0.4);
      info.port = [0.045, 0.075, 0.0];
      info.aimY = 0.16;
      info.sightZ = -0.06;
      info.magPos = [0, -0.04, -0.05];
      break;
    }
    case 'pistol': case 'machinepistol': {
      const len = L;
      // slide (moves back on every shot, locks open when empty)
      info.pivots.slide = [0, 0, 0];
      const S = P.slide;
      S.box(0.045, 0.07, len, 0, 0.065, -len / 2 + 0.06, c);
      S.box(0.008, 0.02, 0.01, 0, 0.108, -len + 0.08, DARK); // front post, tip at 0.118
      S.box(0.002, 0.003, 0.002, 0, 0.1165, -len + 0.074, 0xfb923c);
      S.box(0.011, 0.024, 0.012, 0.0125, 0.112, 0.04, DARK); // rear notch
      S.box(0.011, 0.024, 0.012, -0.0125, 0.112, 0.04, DARK);
      S.box(0.046, 0.012, 0.05, 0, 0.09, -0.02, a);
      for (let i = 0; i < 4; i++) S.box(0.047, 0.05, 0.004, 0, 0.065, 0.005 + i * 0.011, BLACK); // serrations
      S.box(0.02, 0.003, 0.04, 0.008, 0.1005, -0.045, BLACK); // ejection port
      S.cyl(0.009, 0.009, 0.004, 0, 0.065, -len + 0.059, BLACK, 8, Math.PI / 2); // bore
      k.box(0.04, 0.05, len * 0.85, 0, 0.015, -len / 2 + 0.07, DARK); // frame
      k.cyl(0.012, 0.012, len * 0.5, 0, 0.065, -len / 2 + 0.03, STEEL, 8, Math.PI / 2); // barrel (visible when the slide is back)
      k.box(0.04, 0.11, 0.055, 0, -0.045, 0.03, DARK, 0.2); // grip
      k.box(0.042, 0.06, 0.004, 0, -0.05, 0.058, BLACK, 0.2);
      triggerGroup(k, -0.005, 0.0);
      if (M.kind === 'machinepistol') { k.box(0.035, 0.1, 0.035, 0, -0.1, 0.035, a); k.box(0.02, 0.05, 0.02, 0, -0.03, -0.09, DARK, -0.4); }
      info.port = [0.03, 0.1, -0.045];
      info.muzzleZ = -len + 0.06;
      info.aimY = 0.118;
      info.sightZ = -0.02;
      info.railY = 0.1;
      info.magPos = [0, -0.1, 0.035];
      break;
    }
    case 'revolver': {
      k.cyl(0.018, 0.018, 0.2, 0, 0.07, -0.16, STEEL, 8, Math.PI / 2);
      k.box(0.03, 0.04, 0.2, 0, 0.095, -0.16, c);
      k.box(0.032, 0.008, 0.18, 0, 0.118, -0.16, DARK); // vent rib
      k.box(0.045, 0.07, 0.1, 0, 0.055, 0.0, c);
      k.box(0.04, 0.12, 0.05, 0, -0.04, 0.05, M.accent, 0.35);
      k.box(0.012, 0.03, 0.016, 0, 0.1, 0.055, DARK, -0.5); // hammer
      triggerGroup(k, 0.01, 0.02);
      k.box(0.01, 0.025, 0.01, 0, 0.125, -0.25, DARK);
      info.muzzleZ = -0.26;
      info.aimY = 0.1375;
      k.box(0.008, 0.012, 0.01, 0.011, 0.131, -0.02, DARK); // rear notch on the top strap
      k.box(0.008, 0.012, 0.01, -0.011, 0.131, -0.02, DARK);
      info.magPos = null;
      info.cyl = [0, 0.06, -0.06];
      break;
    }
    case 'sawedoff': {
      k.box(0.08, 0.06, 0.14, 0, 0.04, -0.03, c);
      k.box(0.05, 0.13, 0.06, 0, -0.04, 0.06, c, 0.45);
      k.box(0.082, 0.012, 0.1, 0, 0.075, -0.02, DARK); // top lever
      k.box(0.012, 0.02, 0.012, 0.018, 0.08, 0.035, DARK, -0.5); // hammers
      k.box(0.012, 0.02, 0.012, -0.018, 0.08, 0.035, DARK, -0.5);
      triggerGroup(k, 0.03, 0.0);
      // barrels hinge open at the front of the action
      info.pivots.barrels = [0, 0.035, -0.09];
      const B = P.barrels;
      B.cyl(0.02, 0.02, 0.3, -0.021, 0.025, -0.11, STEEL, 8, Math.PI / 2);
      B.cyl(0.02, 0.02, 0.3, 0.021, 0.025, -0.11, STEEL, 8, Math.PI / 2);
      B.cyl(0.013, 0.013, 0.004, -0.021, 0.025, -0.261, BLACK, 8, Math.PI / 2);
      B.cyl(0.013, 0.013, 0.004, 0.021, 0.025, -0.261, BLACK, 8, Math.PI / 2);
      B.box(0.07, 0.03, 0.12, 0, -0.005, -0.06, c); // forend
      B.box(0.012, 0.02, 0.012, 0, 0.055, -0.24, 0xd1d5db); // bead between the barrels
      info.muzzleZ = -0.35;
      info.aimY = 0.1;
      info.magPos = null;
      info.breech = [0, 0.06, -0.08];
      break;
    }
    case 'knife': {
      k.box(0.03, 0.04, 0.12, 0, 0, 0.02, 0x111827);
      for (let i = 0; i < 4; i++) k.box(0.032, 0.042, 0.006, 0, 0, -0.02 + i * 0.025, 0x0b0f17);
      k.box(0.06, 0.015, 0.02, 0, 0, -0.045, STEEL);
      k.box(0.008, 0.035, 0.2, 0, 0.005, -0.15, 0xd1d5db);
      k.box(0.006, 0.01, 0.2, 0, 0.026, -0.15, 0xf3f4f6);
      k.box(0.0085, 0.012, 0.06, 0, -0.012, -0.22, 0xe5e7eb, 0.35); // tip bevel
      info.muzzleZ = -0.26;
      info.magPos = null;
      info.aimY = 0.05;
      break;
    }
  }
  return info;
}

/** Magazine mesh (also used for the fresh mag in the reload animation). */
export function magFor(w) {
  const M = w.model;
  const k = new Kit();
  switch (M.mag) {
    case 'curved':
      k.box(0.045, 0.16, 0.06, 0, -0.07, 0, DARK, -0.25);
      k.box(0.003, 0.13, 0.03, -0.024, -0.07, 0.0, BLACK, -0.25); // side rib
      k.box(0.052, 0.016, 0.07, 0, -0.147, 0.02, BLACK, -0.25); // base plate
      k.box(0.03, 0.01, 0.04, 0, 0.012, 0.0, BRASS); // top round
      break;
    case 'drum':
      k.cyl(0.09, 0.09, 0.06, 0, -0.08, 0, DARK, 14, 0, 0, Math.PI / 2);
      k.cyl(0.035, 0.035, 0.066, 0, -0.08, 0, STEEL, 10, 0, 0, Math.PI / 2);
      k.box(0.05, 0.04, 0.05, 0, 0.0, 0, DARK);
      k.box(0.012, 0.02, 0.07, 0.0, -0.17, 0, BLACK); // grip strap
      break;
    case 'top':
      k.box(0.05, 0.03, 0.22, 0, 0.12, 0.06, M.accent);
      k.box(0.052, 0.008, 0.18, 0, 0.12, 0.06, BRASS); // visible rounds window
      break;
    default:
      if (['pistol', 'machinepistol'].includes(M.kind)) {
        k.box(0.032, 0.06, 0.04, 0, -0.03, 0, M.kind === 'machinepistol' ? DARK : STEEL);
        k.box(0.038, 0.012, 0.046, 0, -0.062, 0.002, BLACK);
      } else {
        k.box(0.045, 0.13, 0.055, 0, -0.06, 0, DARK);
        k.box(0.003, 0.1, 0.025, -0.024, -0.06, 0.0, BLACK);
        k.box(0.052, 0.014, 0.062, 0, -0.128, 0, BLACK);
        k.box(0.03, 0.01, 0.035, 0, 0.008, 0.0, BRASS);
      }
  }
  return mesh(k);
}


function sightModel(id, railY, z) {
  const g = new GL.Group();
  const k = new Kit();
  let lens = null, eyeY = railY;
  switch (id) {
    case 'reddot':
      k.box(0.03, 0.012, 0.07, 0, railY + 0.006, z, DARK);
      k.box(0.006, 0.045, 0.012, 0.025, railY + 0.03, z - 0.02, DARK);
      k.box(0.006, 0.045, 0.012, -0.025, railY + 0.03, z - 0.02, DARK);
      k.box(0.056, 0.008, 0.012, 0, railY + 0.055, z - 0.02, DARK);
      lens = { w: 0.045, h: 0.04, y: railY + 0.032, z: z - 0.02, kind: 'reddot' };
      eyeY = railY + 0.032;
      break;
    case 'holo':
      k.box(0.045, 0.016, 0.09, 0, railY + 0.008, z, DARK);
      k.box(0.06, 0.008, 0.06, 0, railY + 0.07, z - 0.01, DARK);
      k.box(0.006, 0.06, 0.06, 0.03, railY + 0.04, z - 0.01, DARK);
      k.box(0.006, 0.06, 0.06, -0.03, railY + 0.04, z - 0.01, DARK);
      lens = { w: 0.052, h: 0.05, y: railY + 0.042, z: z - 0.035, kind: 'holo' };
      eyeY = railY + 0.042;
      break;
    case 'acog':
      // open housing (rings + thin rails) so you can actually see through it
      k.box(0.03, 0.02, 0.06, 0, railY + 0.01, z, DARK);
      k.torus(0.026, 0.005, 0, railY + 0.045, z - 0.075, 0x111827, 0, 0, 0, 16);
      k.torus(0.024, 0.005, 0, railY + 0.045, z + 0.05, 0x374151, 0, 0, 0, 16);
      k.box(0.012, 0.008, 0.13, 0, railY + 0.072, z - 0.012, 0x374151);
      k.box(0.008, 0.012, 0.13, 0.028, railY + 0.045, z - 0.012, 0x374151);
      k.box(0.008, 0.012, 0.13, -0.028, railY + 0.045, z - 0.012, 0x374151);
      k.box(0.012, 0.008, 0.13, 0, railY + 0.02, z - 0.012, 0x374151);
      lens = { w: 0.042, h: 0.042, y: railY + 0.045, z: z + 0.056, kind: 'acog' };
      eyeY = railY + 0.045;
      break;
    case 'scope4': case 'scope8': {
      const len = id === 'scope8' ? 0.3 : 0.24;
      k.box(0.025, 0.03, 0.03, 0, railY + 0.015, z - 0.06, DARK);
      k.box(0.025, 0.03, 0.03, 0, railY + 0.015, z + 0.06, DARK);
      k.cyl(0.024, 0.024, len, 0, railY + 0.06, z, 0x1f2937, 10, Math.PI / 2);
      k.cyl(0.036, 0.03, 0.07, 0, railY + 0.06, z - len / 2, 0x111827, 10, Math.PI / 2);
      k.cyl(0.032, 0.028, 0.05, 0, railY + 0.06, z + len / 2, 0x111827, 10, Math.PI / 2);
      k.cyl(0.012, 0.012, 0.03, 0, railY + 0.09, z, 0x111827, 8);
      eyeY = railY + 0.06;
      lens = { w: 0.05, h: 0.05, y: railY + 0.06, z: z + len / 2 + 0.026, kind: 'scope', glass: true };
      break;
    }
    default:
      return { group: g, eyeY: null };
  }
  g.add(mesh(k));
  if (lens) {
    if (lens.glass) {
      const m = new GL.Mesh(new GL.CircleGeometry(lens.w / 2, 16), new GL.MeshStandardMaterial({ color: 0x1e3a5f, metalness: 0.9, roughness: 0.1, emissive: 0x0a1a2a }));
      m.position.set(0, lens.y, lens.z);
      g.add(m);
    } else {
      const m = new GL.Mesh(new GL.PlaneGeometry(lens.w, lens.h), reticleMaterial(lens.kind));
      m.position.set(0, lens.y, lens.z);
      m.renderOrder = 5;
      g.add(m);
    }
  }
  return { group: g, eyeY };
}

function muzzleModel(id, z, y) {
  const k = new Kit();
  if (id === 'suppressor') k.cyl(0.026, 0.026, 0.2, 0, y, z - 0.1, 0x1f2937, 10, Math.PI / 2);
  else if (id === 'compensator') {
    k.box(0.045, 0.045, 0.07, 0, y, z - 0.035, 0x374151);
    k.box(0.047, 0.01, 0.01, 0, y + 0.015, z - 0.02, 0x111827);
    k.box(0.047, 0.01, 0.01, 0, y + 0.015, z - 0.045, 0x111827);
  } else return null;
  return mesh(k);
}


function partMesh(kit, pivot, g) {
  if (!kit.parts.length || !pivot) return null;
  const m = mesh(kit);
  m.position.set(...pivot);
  g.add(m);
  return m;
}

/**
 * Build a gun model. opts: { sight, muzzle, third }
 * Returns a Group with userData { muzzle, aimY, mag, pump, cyl, bolt, slide, cover, barrels, port }
 */
export function weaponModel(id, opts = {}) {
  const w = WEAPONS[id];
  const g = new GL.Group();
  if (!w) return g;
  const k = new Kit();
  const P = { bolt: new Kit(), slide: new Kit(), cover: new Kit(), barrels: new Kit() };
  const sightId = opts.sight || 'iron';
  const info = bodyFor(w, k, P, sightId === 'iron');
  g.add(mesh(k));

  let mag = null;
  if (info.magPos && w.mag > 0) {
    mag = magFor(w);
    mag.position.set(...info.magPos);
    g.add(mag);
  }
  let pump = null;
  if (info.pump) {
    const pk = new Kit();
    pk.box(0.07, 0.06, 0.16, 0, 0, 0, 0x3b2a1a);
    for (let i = 0; i < 5; i++) pk.box(0.073, 0.006, 0.008, 0, 0.0, -0.06 + i * 0.03, 0x22170e); // grip ridges
    pump = mesh(pk);
    pump.position.set(...info.pump);
    g.add(pump);
  }
  let cyl = null;
  if (info.cyl) {
    const ck = new Kit();
    ck.cyl(0.035, 0.035, 0.07, 0, 0, 0, STEEL, 6, Math.PI / 2);
    for (let i = 0; i < 6; i++) {
      const an = (i / 6) * Math.PI * 2 + Math.PI / 6;
      ck.cyl(0.0085, 0.0085, 0.072, Math.cos(an) * 0.021, Math.sin(an) * 0.021, 0, BLACK, 6, Math.PI / 2); // chambers
    }
    cyl = mesh(ck);
    cyl.position.set(...info.cyl);
    g.add(cyl);
  }
  const bolt = partMesh(P.bolt, info.pivots.bolt, g);
  const slide = partMesh(P.slide, info.pivots.slide, g);
  const cover = partMesh(P.cover, info.pivots.cover, g);
  const barrels = partMesh(P.barrels, info.pivots.barrels, g);

  // attachments
  let aimY = info.aimY;
  if (sightId !== 'iron' && w.model.kind !== 'knife') {
    const s = sightModel(sightId, info.railY, info.sightZ);
    if (s.eyeY !== null) { g.add(s.group); aimY = s.eyeY; }
  }
  let muzzleZ = info.muzzleZ;
  const kind = w.model.kind;
  const muzY = kind === 'pistol' || kind === 'machinepistol' || kind === 'shotgun' ? 0.065 : kind === 'revolver' ? 0.07 : 0.045;
  const mz = muzzleModel(opts.muzzle, info.muzzleZ, muzY);
  if (mz) { g.add(mz); muzzleZ -= opts.muzzle === 'suppressor' ? 0.2 : 0.07; }

  const muzzle = new GL.Object3D();
  muzzle.position.set(0, muzY, muzzleZ);
  g.add(muzzle);
  let port = null;
  if (info.port) { port = new GL.Object3D(); port.position.set(...info.port); g.add(port); }
  let breech = null;
  if (info.breech) { breech = new GL.Object3D(); breech.position.set(...info.breech); g.add(breech); }
  const rest = (o) => (o ? { p: o.position.clone(), r: o.rotation.clone() } : null);
  g.userData = {
    muzzle, aimY, mag, pump, cyl, bolt, slide, cover, barrels, port, breech,
    magRest: mag ? mag.position.clone() : null,
    rest: { bolt: rest(bolt), slide: rest(slide), cover: rest(cover), barrels: rest(barrels), cyl: rest(cyl), pump: rest(pump) },
    id, kind: w.model.kind,
  };
  return g;
}

// --------------------------------------------------------------------- viewmodel arms
export function viewArms(look) {
  const k = new Kit();
  // right forearm + hand on the grip, left on the handguard
  k.box(0.085, 0.085, 0.32, 0.0, -0.06, 0.2, look.body, 0.25, 0, 0);
  k.box(0.08, 0.08, 0.08, 0.0, -0.07, 0.04, look.skin);
  k.box(0.09, 0.09, 0.03, 0.0, -0.05, 0.36, look.body2);
  const right = new GL.Mesh(k.geometry(), vcMaterial({ flat: true }));
  const k2 = new Kit();
  k2.box(0.085, 0.085, 0.36, 0, -0.02, 0.18, look.body, 0.35, 0, 0);
  k2.box(0.08, 0.075, 0.09, 0, 0.01, 0.0, look.skin);
  k2.box(0.09, 0.09, 0.03, 0, -0.05, 0.33, look.body2);
  const left = new GL.Mesh(k2.geometry(), vcMaterial({ flat: true }));
  return { right, left };
}

/** Small brass casing / shotgun shell used for ejected rounds and reload props. */
export function casingModel(shotgun) {
  const k = new Kit();
  if (shotgun) {
    k.cyl(0.0095, 0.0095, 0.03, 0, 0, 0, SHELL_RED, 8);
    k.cyl(0.01, 0.01, 0.008, 0, -0.016, 0, BRASS, 8);
  } else {
    k.cyl(0.0045, 0.0045, 0.02, 0, 0, 0, BRASS, 6);
    k.cyl(0.003, 0.0045, 0.006, 0, 0.013, 0, 0xb08d57, 6);
  }
  return new GL.Mesh(k.geometry(), vcMaterial({ metal: 0.7, rough: 0.35 }));
}
