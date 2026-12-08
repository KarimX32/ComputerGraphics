export const clamp = (v, a, b) => (v < a ? a : v > b ? b : v);
export const lerp = (a, b, t) => a + (b - a) * t;
export const smooth = (t) => t * t * (3 - 2 * t);
export const TAU = Math.PI * 2;

export function lerpAngle(a, b, t) {
  let d = (b - a) % TAU;
  if (d > Math.PI) d -= TAU;
  if (d < -Math.PI) d += TAU;
  return a + d * t;
}

/** Forward unit vector for yaw/pitch (OpenGL convention: yaw 0 looks toward -Z). */
export function viewDir(yaw, pitch, out = { x: 0, y: 0, z: 0 }) {
  const cp = Math.cos(pitch);
  out.x = -Math.sin(yaw) * cp;
  out.y = Math.sin(pitch);
  out.z = -Math.cos(yaw) * cp;
  return out;
}

/** Applies a small angular offset (dx right, dy up) to a view direction. */
export function spreadDir(yaw, pitch, dx, dy) {
  return viewDir(yaw - dx, clamp(pitch + dy, -1.55, 1.55));
}

export function dist3(a, b) {
  const x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
  return Math.sqrt(x * x + y * y + z * z);
}

export function dist2(a, b) {
  const x = a.x - b.x, z = a.z - b.z;
  return Math.sqrt(x * x + z * z);
}

export const round2 = (v) => Math.round(v * 100) / 100;
export const round3 = (v) => Math.round(v * 1000) / 1000;
