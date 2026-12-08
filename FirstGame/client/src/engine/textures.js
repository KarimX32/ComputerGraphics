// Procedural texture + material library. Every texture is painted at load time with
// Canvas2D and a small value-noise implementation — no image files are downloaded.
import * as GL from '../gl/index.js';
import { mulberry32 } from '../../../shared/rng.js';

const SIZE = 256;

// ---------------------------------------------------------------- noise
function makeNoise(seed) {
  const rand = mulberry32(seed);
  const perm = new Uint8Array(512);
  const p = Array.from({ length: 256 }, (_, i) => i);
  for (let i = 255; i > 0; i--) { const j = Math.floor(rand() * (i + 1)); [p[i], p[j]] = [p[j], p[i]]; }
  for (let i = 0; i < 512; i++) perm[i] = p[i & 255];
  const grad = new Float32Array(256);
  for (let i = 0; i < 256; i++) grad[i] = rand();
  const fade = (t) => t * t * (3 - 2 * t);
  // tileable value noise with period `per`
  return function noise(x, y, per = 8) {
    const xi = Math.floor(x), yi = Math.floor(y);
    const xf = x - xi, yf = y - yi;
    const h = (a, b) => grad[perm[(perm[((a % per) + per) % per] + (((b % per) + per) % per)) & 511]];
    const v00 = h(xi, yi), v10 = h(xi + 1, yi), v01 = h(xi, yi + 1), v11 = h(xi + 1, yi + 1);
    const u = fade(xf), v = fade(yf);
    return (v00 * (1 - u) + v10 * u) * (1 - v) + (v01 * (1 - u) + v11 * u) * v;
  };
}

const N = makeNoise(1234);
const N2 = makeNoise(777);

function fbm(x, y, oct = 4, per = 8, noise = N) {
  let a = 0.5, f = 1, s = 0, n = 0;
  for (let i = 0; i < oct; i++) {
    s += noise(x * f, y * f, per * f) * a;
    n += a; a *= 0.5; f *= 2;
  }
  return s / n;
}

const clamp = (v) => (v < 0 ? 0 : v > 255 ? 255 : v);
const hex = (c) => [(c >> 16) & 255, (c >> 8) & 255, c & 255];

/** Paint a texture with a per-pixel function returning [r,g,b] (0..255). */
function paint(fn, size = SIZE) {
  const c = document.createElement('canvas');
  c.width = c.height = size;
  const ctx = c.getContext('2d');
  const img = ctx.createImageData(size, size);
  const d = img.data;
  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const [r, g, b] = fn(x / size, y / size, x, y);
      const i = (y * size + x) * 4;
      d[i] = clamp(r); d[i + 1] = clamp(g); d[i + 2] = clamp(b); d[i + 3] = 255;
    }
  }
  ctx.putImageData(img, 0, 0);
  return c;
}

function shade(col, k) { return [col[0] * k, col[1] * k, col[2] * k]; }
function mix(a, b, t) { return [a[0] + (b[0] - a[0]) * t, a[1] + (b[1] - a[1]) * t, a[2] + (b[2] - a[2]) * t]; }

// ---------------------------------------------------------------- recipes
const recipes = {
  noisy: (base, amt = 0.25, scale = 8) => (u, v) => shade(base, 1 - amt / 2 + fbm(u * scale, v * scale, 4, scale) * amt),

  sand: () => {
    const a = hex(0xd9b77e), b = hex(0xc49a5e);
    return (u, v) => {
      const n = fbm(u * 8, v * 8, 5, 8);
      const ripple = Math.sin((v * 18 + fbm(u * 4, v * 4, 2, 4) * 6) * Math.PI) * 0.04;
      return shade(mix(a, b, n), 0.92 + ripple + N2(u * 64, v * 64, 64) * 0.1);
    };
  },
  bricks: (col, mortar, bw = 4, bh = 8) => (u, v) => {
    const row = Math.floor(v * bh);
    const off = row % 2 ? 0.5 / bw : 0;
    const bu = (u + off) * bw, bv = v * bh;
    const fu = bu - Math.floor(bu), fv = bv - Math.floor(bv);
    const edge = fu < 0.04 || fv < 0.08;
    const id = Math.floor(bu) * 17 + row * 31;
    const tint = 0.85 + ((Math.sin(id * 12.9898) * 43758.5453) % 1 + 1) % 1 * 0.25;
    const n = fbm(u * 16, v * 16, 3, 16) * 0.2;
    return edge ? shade(mortar, 0.9 + n) : shade(col, tint - 0.1 + n);
  },
  planks: (col, n = 6, vertical = false) => (u, v) => {
    const a = vertical ? u : v, b = vertical ? v : u;
    const plank = Math.floor(a * n);
    const fa = a * n - plank;
    const seam = fa < 0.05 ? 0.6 : 1;
    const grain = Math.sin((b * 40 + fbm(b * 3, a * n * 2, 3, 4) * 8 + plank * 3.7) * 2) * 0.06;
    const tint = 0.85 + ((plank * 0.618) % 1) * 0.25;
    const endSeam = (((b + plank * 0.37) % 1) < 0.012) ? 0.65 : 1;
    return shade(col, (tint + grain) * seam * endSeam);
  },
  tiles: (a, b, n = 4, grout = 0x6b6b6b) => (u, v) => {
    const tu = Math.floor(u * n), tv = Math.floor(v * n);
    const fu = u * n - tu, fv = v * n - tv;
    if (fu < 0.04 || fv < 0.04) return shade(hex(grout), 1);
    const c = (tu + tv) % 2 ? hex(a) : hex(b);
    return shade(c, 0.92 + fbm(u * 8, v * 8, 3, 8) * 0.16);
  },
  corrugated: (col, freq = 24) => (u, v) => {
    const r = 0.8 + Math.abs(Math.sin(u * freq * Math.PI)) * 0.25;
    const rust = fbm(u * 6, v * 6, 4, 6);
    const base = mix(hex(col), hex(0x7a4a2a), Math.max(0, rust - 0.62) * 2.2);
    return shade(base, r * (0.92 + N2(u * 64, v * 64, 64) * 0.08));
  },
  container: (col) => (u, v) => {
    const rib = Math.abs(Math.sin(u * 18 * Math.PI));
    const r = 0.78 + rib * 0.28;
    const dirt = fbm(u * 5, v * 5, 4, 5);
    let c = mix(hex(col), hex(0x5a3a22), Math.max(0, dirt - 0.6) * 1.8);
    if (v > 0.94 || v < 0.04) c = shade(c, 0.7);
    return shade(c, r);
  },
  grate: () => (u, v) => {
    const g = 10;
    const fu = (u * g) % 1, fv = (v * g) % 1;
    const bar = fu < 0.18 || fv < 0.18;
    return bar ? shade(hex(0x5c6370), 1 + fbm(u * 8, v * 8, 2, 8) * 0.2) : [28, 30, 34];
  },
  snow: () => (u, v) => {
    const n = fbm(u * 6, v * 6, 5, 6);
    const sparkle = N2(u * 128, v * 128, 128) > 0.93 ? 25 : 0;
    return [228 + n * 22 + sparkle, 234 + n * 18 + sparkle, 242 + n * 13 + sparkle];
  },
  ice: () => (u, v) => {
    const n = fbm(u * 4, v * 4, 5, 4);
    const crack = Math.abs(N2(u * 10, v * 10, 10) - 0.5) < 0.015 ? 40 : 0;
    return [150 + n * 50 + crack, 200 + n * 35 + crack, 230 + n * 20 + crack];
  },
  rock: () => (u, v) => {
    const n = fbm(u * 6, v * 6, 6, 6);
    const n2 = fbm(u * 20, v * 20, 3, 20, N2);
    return shade(mix(hex(0x6b7280), hex(0x9ca3af), n), 0.8 + n2 * 0.35);
  },
  grass: () => (u, v) => {
    const n = fbm(u * 8, v * 8, 5, 8);
    const blade = N2(u * 96, v * 96, 96);
    return shade(mix(hex(0x1d3b1d), hex(0x2e5a2a), n), 0.8 + blade * 0.35);
  },
  hedge: () => (u, v) => {
    const n = fbm(u * 10, v * 10, 5, 10);
    const leaf = N2(u * 64, v * 64, 64);
    return shade(mix(hex(0x14361a), hex(0x2f6b2f), n), 0.6 + leaf * 0.6);
  },
  asphalt: () => (u, v) => {
    const n = fbm(u * 10, v * 10, 4, 10);
    const speck = N2(u * 128, v * 128, 128);
    return shade([58, 60, 66], 0.85 + n * 0.25 + speck * 0.12);
  },
  cobble: () => (u, v) => {
    const g = 6;
    const cu = u * g, cv = v * g + (Math.floor(u * g) % 2) * 0.5;
    const fu = cu % 1, fv = cv % 1;
    const d = Math.min(fu, 1 - fu, fv, 1 - fv);
    const id = Math.floor(cu) * 7 + Math.floor(cv) * 13;
    const tint = 0.8 + (Math.abs(Math.sin(id)) * 0.3);
    const base = d < 0.07 ? [90, 80, 66] : shade([170, 150, 120], tint + fbm(u * 16, v * 16, 2, 16) * 0.15);
    return base;
  },
  crate: () => (u, v) => {
    const border = u < 0.08 || u > 0.92 || v < 0.08 || v > 0.92;
    const diag = Math.abs(u - v) < 0.05 || Math.abs(u + v - 1) < 0.05;
    const p = recipes.planks(hex(0xa0703c), 5)(u, v);
    return border || diag ? shade(p, 0.75) : p;
  },
  panel: (col, glow = 0) => (u, v) => {
    const g = 4;
    const fu = (u * g) % 1, fv = (v * g) % 1;
    const seam = fu < 0.02 || fv < 0.02;
    const c = shade(hex(col), seam ? 0.5 : 0.9 + fbm(u * 6, v * 6, 2, 6) * 0.15);
    return glow && (fv > 0.47 && fv < 0.53) ? [c[0] + glow * 0.8, c[1] + glow * 0.2, c[2] + glow] : c;
  },
  roof: () => (u, v) => {
    const rows = 10;
    const r = Math.floor(v * rows);
    const fv = v * rows - r;
    const off = (r % 2) * 0.5;
    const fu = (u * 8 + off) % 1;
    const edge = fv > 0.88 || fu < 0.04;
    const base = hex(0x5b3a2e);
    return shade(base, (edge ? 0.6 : 0.9) + fbm(u * 8, v * 8, 3, 8) * 0.2);
  },
  wallpaper: () => (u, v) => {
    const stripe = Math.sin(u * 16 * Math.PI) > 0.6;
    const n = fbm(u * 6, v * 6, 3, 6);
    const base = stripe ? hex(0x3b2a3a) : hex(0x2d2030);
    return shade(base, 0.85 + n * 0.25);
  },
  books: () => (u, v) => {
    const shelf = Math.floor(v * 4);
    const fv = v * 4 - shelf;
    if (fv > 0.9) return [70, 45, 25];
    const book = Math.floor(u * 22 + shelf * 7);
    const cols = [0x7f1d1d, 0x1e3a8a, 0x14532d, 0x78350f, 0x581c87, 0x334155];
    const c = hex(cols[book % cols.length]);
    return shade(c, 0.7 + (book % 3) * 0.12 + (fv < 0.1 ? -0.3 : 0));
  },
  led: () => (u, v) => {
    const g = 64;
    const fu = (u * g) % 1, fv = (v * g) % 1;
    const dot = Math.hypot(fu - 0.5, fv - 0.5) < 0.32;
    return dot ? [26, 20, 44] : [6, 4, 12];
  },
  hazard: () => (u, v) => (((u + v) * 6) % 1 < 0.5 ? [240, 190, 30] : [25, 25, 25]),
};

// ---------------------------------------------------------------- material table
// scale = metres per texture tile
const DEFS = {
  sand: { tex: recipes.sand, scale: 6, rough: 1 },
  cobble: { tex: recipes.cobble, scale: 3, rough: 0.95 },
  adobe: { tex: () => recipes.noisy(hex(0xd8b48a), 0.22, 6), scale: 4, rough: 1 },
  plaster: { tex: () => recipes.noisy(hex(0xe8dcc6), 0.18, 8), scale: 4, rough: 1 },
  tiles: { tex: () => recipes.tiles(0xc2703d, 0xb35f30, 6, 0x8a6a4a), scale: 3, rough: 0.8 },
  wood: { tex: () => recipes.planks(hex(0x8b5a2b), 5), scale: 2.5, rough: 0.9 },
  woodfloor: { tex: () => recipes.planks(hex(0x6b3f1f), 8), scale: 3, rough: 0.7 },
  woodwall: { tex: () => recipes.planks(hex(0x7c5532), 6, true), scale: 3, rough: 0.9 },
  planks: { tex: () => recipes.planks(hex(0x7a5a3a), 6), scale: 3, rough: 0.95 },
  crate: { tex: recipes.crate, scale: 1.1, rough: 0.9, perFace: true },
  tank: { tex: () => recipes.corrugated(0x7c8b94, 10), scale: 2.5, rough: 0.6, metal: 0.4 },
  stone: { tex: () => recipes.bricks(hex(0x9d968a), hex(0x6e675d), 3, 6), scale: 3, rough: 1 },
  stonewall: { tex: () => recipes.bricks(hex(0x6f6a62), hex(0x3f3b36), 3, 6), scale: 3, rough: 1 },
  brick: { tex: () => recipes.bricks(hex(0x8a3b2b), hex(0x5b5148)), scale: 2.5, rough: 1 },
  concrete: { tex: () => recipes.noisy(hex(0x9ca3af), 0.2, 6), scale: 4, rough: 0.95 },
  asphalt: { tex: recipes.asphalt, scale: 5, rough: 0.95 },
  metal: { tex: () => recipes.corrugated(0x7d8a96), scale: 3, rough: 0.55, metal: 0.5 },
  darkmetal: { tex: () => recipes.panel(0x1f2430), scale: 3, rough: 0.5, metal: 0.6 },
  grate: { tex: recipes.grate, scale: 1.5, rough: 0.6, metal: 0.7 },
  crane: { tex: recipes.hazard, scale: 1.5, rough: 0.6, metal: 0.4 },
  container_red: { tex: () => recipes.container(0xb3261e), scale: 6.1, rough: 0.6, metal: 0.3, perFace: true },
  container_blue: { tex: () => recipes.container(0x1d4ed8), scale: 6.1, rough: 0.6, metal: 0.3, perFace: true },
  container_green: { tex: () => recipes.container(0x15803d), scale: 6.1, rough: 0.6, metal: 0.3, perFace: true },
  container_yellow: { tex: () => recipes.container(0xd4a017), scale: 6.1, rough: 0.6, metal: 0.3, perFace: true },
  container_orange: { tex: () => recipes.container(0xea580c), scale: 6.1, rough: 0.6, metal: 0.3, perFace: true },
  boat: { tex: () => recipes.planks(hex(0xf1f5f9), 6), scale: 3, rough: 0.6 },
  rock: { tex: recipes.rock, scale: 5, rough: 1 },
  snow: { tex: recipes.snow, scale: 6, rough: 0.9 },
  ice: { tex: recipes.ice, scale: 6, rough: 0.15, metal: 0.1 },
  roof: { tex: recipes.roof, scale: 4, rough: 0.9 },
  darktiles: { tex: () => recipes.tiles(0x16121f, 0x1d1729, 4, 0x2c1f45), scale: 4, rough: 0.4 },
  panel: { tex: () => recipes.panel(0x14111f, 0), scale: 4, rough: 0.6, metal: 0.3 },
  neonpanel: { tex: () => recipes.panel(0x221a36, 90), scale: 2.4, rough: 0.4, emissive: 0x2a0f3a },
  counter: { tex: () => recipes.panel(0x2a2140, 160), scale: 2, rough: 0.3, emissive: 0x3a0a2a },
  grass: { tex: recipes.grass, scale: 5, rough: 1 },
  hedge: { tex: recipes.hedge, scale: 2.5, rough: 1 },
  manor: { tex: () => recipes.bricks(hex(0x4a3b38), hex(0x2a2220), 4, 10), scale: 3, rough: 1 },
  boiler: { tex: () => recipes.corrugated(0x5a3a2a, 8), scale: 2, rough: 0.5, metal: 0.6 },
  pipe: { tex: () => recipes.noisy(hex(0x7a5a3a), 0.3, 8), scale: 2, rough: 0.5, metal: 0.6 },
  bookwall: { tex: recipes.books, scale: 2, rough: 0.9, perFace: true },
  glass: { color: 0xa5f3fc, opacity: 0.18, rough: 0.05, metal: 0.2, transparent: true },
  glassroof: { color: 0xc7f9ff, opacity: 0.22, rough: 0.05, metal: 0.2, transparent: true },
  planter: { tex: () => recipes.planks(hex(0x5a3a1f), 4), scale: 2, rough: 1 },
  iron: { tex: () => recipes.corrugated(0x2b2b30, 30), scale: 2, rough: 0.5, metal: 0.7 },
  bark: { tex: () => recipes.planks(hex(0x5b4030), 8, true), scale: 2, rough: 1 },
  wallpaper: { tex: recipes.wallpaper, scale: 2, rough: 1 },
  led: { tex: recipes.led, scale: 1, rough: 0.9 },
};

const cache = new Map();
let anisotropy = 4;

export function setAnisotropy(a) { anisotropy = a; }

export function texture(name) {
  if (cache.has('tex:' + name)) return cache.get('tex:' + name);
  const def = DEFS[name];
  if (!def || !def.tex) return null;
  const canvas = paint(def.tex());
  const t = new GL.CanvasTexture(canvas);
  t.wrapS = t.wrapT = GL.RepeatWrapping;
  t.colorSpace = GL.SRGBColorSpace;
  t.anisotropy = anisotropy;
  t.generateMipmaps = true;
  t.minFilter = GL.LinearMipmapLinearFilter;
  cache.set('tex:' + name, t);
  return t;
}

export function material(name) {
  if (cache.has('mat:' + name)) return cache.get('mat:' + name);
  const def = DEFS[name] || DEFS.concrete;
  const params = {
    roughness: def.rough ?? 0.9,
    metalness: def.metal ?? 0,
  };
  if (def.tex) params.map = texture(DEFS[name] ? name : 'concrete');
  if (def.color) params.color = def.color;
  if (def.emissive) { params.emissive = def.emissive; params.emissiveIntensity = 1; }
  if (def.transparent) {
    params.transparent = true;
    params.opacity = def.opacity;
    params.depthWrite = false;
    params.side = GL.DoubleSide;
  }
  const m = new GL.MeshStandardMaterial(params);
  m.userData.scale = def.scale || 4;
  m.userData.perFace = !!def.perFace;
  cache.set('mat:' + name, m);
  return m;
}

export function materialScale(name) {
  return (DEFS[name] || DEFS.concrete).scale || 4;
}

export function isPerFace(name) {
  return !!(DEFS[name] || {}).perFace;
}

/** Simple coloured material cache for models (characters, guns, props). */
export function flat(color, opts = {}) {
  const key = `flat:${color}:${opts.rough ?? 0.8}:${opts.metal ?? 0}:${opts.emissive ?? 0}`;
  if (cache.has(key)) return cache.get(key);
  const m = new GL.MeshStandardMaterial({
    color, roughness: opts.rough ?? 0.8, metalness: opts.metal ?? 0,
    emissive: opts.emissive ?? 0, emissiveIntensity: opts.emissive ? 1 : 0, flatShading: opts.flatShading ?? false,
  });
  cache.set(key, m);
  return m;
}

export function warmup(names) {
  for (const n of names) material(n);
}

export { recipes, paint, fbm, hex };
