// Small deterministic RNG helpers used on both client and server.

export function mulberry32(seed) {
  let a = seed >>> 0;
  return function rand() {
    a = (a + 0x6d2b79f5) >>> 0;
    let t = a;
    t = Math.imul(t ^ (t >>> 15), t | 1);
    t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
    return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
  };
}

export function hash2(a, b) {
  let h = 2166136261 >>> 0;
  h = Math.imul(h ^ (a >>> 0), 16777619);
  h = Math.imul(h ^ (b >>> 0), 16777619);
  h ^= h >>> 13;
  h = Math.imul(h, 0x5bd1e995);
  h ^= h >>> 15;
  return h >>> 0;
}

export function hashString(str) {
  let h = 2166136261 >>> 0;
  for (let i = 0; i < str.length; i++) h = Math.imul(h ^ str.charCodeAt(i), 16777619);
  return h >>> 0;
}

/** Seeded spread offsets for a shot. Returns array of [dx, dy] in radians. */
export function shotSpread(seed, pellets, spread) {
  const r = mulberry32(seed);
  const out = [];
  for (let i = 0; i < pellets; i++) {
    const ang = r() * Math.PI * 2;
    // sqrt for uniform disc distribution, slight centre bias for single bullets
    const rad = (pellets > 1 ? Math.sqrt(r()) : r()) * spread;
    out.push([Math.cos(ang) * rad, Math.sin(ang) * rad]);
  }
  return out;
}

export function pick(rand, arr) {
  return arr[Math.floor(rand() * arr.length) % arr.length];
}
