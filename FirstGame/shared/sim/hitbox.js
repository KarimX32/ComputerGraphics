// Player hitboxes (head / body / legs) derived from a position snapshot.
import { HITZONE } from '../constants.js';
import { rayAABB } from '../physics/world.js';

/**
 * p: { x, y, z, crouch, sh(standing height), hw(half width), prop? }
 * returns array of { min, max, zone }
 */
export function hitboxes(p, out = []) {
  out.length = 0;
  if (p.prop) {
    // disguised prop: single body box
    out.push({ min: [p.x - p.hw, p.y, p.z - p.hw], max: [p.x + p.hw, p.y + p.sh, p.z + p.hw], zone: HITZONE.BODY });
    return out;
  }
  // matches the drawn character: the head (incl. hair/helmet) reaches 1.95 m standing, 1.5 m crouched
  const top = p.crouch ? 1.5 : 1.95;
  const neck = top - 0.43;
  const legsTop = p.crouch ? 0.5 : 0.85;
  const hw = 0.3, headW = 0.18;
  out.push({ min: [p.x - headW, p.y + neck, p.z - headW], max: [p.x + headW, p.y + top, p.z + headW], zone: HITZONE.HEAD });
  out.push({ min: [p.x - hw, p.y + legsTop, p.z - hw], max: [p.x + hw, p.y + neck, p.z + hw], zone: HITZONE.BODY });
  out.push({ min: [p.x - hw * 0.85, p.y, p.z - hw * 0.85], max: [p.x + hw * 0.85, p.y + legsTop, p.z + hw * 0.85], zone: HITZONE.LEGS });
  return out;
}

const inv = (v) => (v === 0 ? 1e12 : 1 / v);

/** Ray against a set of hitboxes. Returns { t, zone } or null. */
export function rayHitboxes(o, d, boxes, maxT) {
  const idx = inv(d.x), idy = inv(d.y), idz = inv(d.z);
  let best = maxT, zone = -1;
  for (const b of boxes) {
    const t = rayAABB(o.x, o.y, o.z, idx, idy, idz, b.min, b.max, best);
    if (t >= 0 && t < best) { best = t; zone = b.zone; }
  }
  return zone < 0 ? null : { t: best, zone };
}
