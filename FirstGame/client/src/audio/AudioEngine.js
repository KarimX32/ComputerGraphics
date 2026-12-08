// Fully synthesized audio. Every effect is rendered once into an AudioBuffer with an
// OfflineAudioContext, then played through HRTF panners for 3D positioning.
import { WEAPONS } from '../../../shared/data/weapons.js';

const SR = 44100;

function offline(dur, fn) {
  const ctx = new OfflineAudioContext(1, Math.ceil(SR * dur), SR);
  fn(ctx, ctx.destination);
  return ctx.startRendering();
}

function noiseBuffer(ctx, dur, color = 'white') {
  const n = Math.ceil(ctx.sampleRate * dur);
  const buf = ctx.createBuffer(1, n, ctx.sampleRate);
  const d = buf.getChannelData(0);
  let b0 = 0, b1 = 0, b2 = 0, last = 0;
  for (let i = 0; i < n; i++) {
    const w = Math.random() * 2 - 1;
    if (color === 'pink') {
      b0 = 0.99765 * b0 + w * 0.099; b1 = 0.963 * b1 + w * 0.2965; b2 = 0.57 * b2 + w * 1.0527;
      d[i] = (b0 + b1 + b2 + w * 0.1848) * 0.2;
    } else if (color === 'brown') {
      last = (last + 0.02 * w) / 1.02;
      d[i] = last * 3.5;
    } else d[i] = w;
  }
  return buf;
}

function env(ctx, node, t0, a, peak, d, end = 0.0001) {
  const g = ctx.createGain();
  g.gain.setValueAtTime(0.0001, t0);
  g.gain.exponentialRampToValueAtTime(peak, t0 + a);
  g.gain.exponentialRampToValueAtTime(end, t0 + a + d);
  node.connect(g);
  return g;
}

function noise(ctx, dest, { t = 0, dur = 0.3, a = 0.002, peak = 1, d = 0.25, type = 'lowpass', f = 2000, q = 0.7, color = 'white', fEnd = null }) {
  const src = ctx.createBufferSource();
  src.buffer = noiseBuffer(ctx, dur, color);
  const flt = ctx.createBiquadFilter();
  flt.type = type;
  flt.frequency.setValueAtTime(f, t);
  if (fEnd) flt.frequency.exponentialRampToValueAtTime(fEnd, t + dur);
  flt.Q.value = q;
  src.connect(flt);
  env(ctx, flt, t, a, peak, d).connect(dest);
  src.start(t);
}

function tone(ctx, dest, { t = 0, type = 'sine', f = 440, fEnd = null, a = 0.005, peak = 0.5, d = 0.3, glide = null }) {
  const o = ctx.createOscillator();
  o.type = type;
  o.frequency.setValueAtTime(f, t);
  if (fEnd) o.frequency.exponentialRampToValueAtTime(fEnd, t + (glide || a + d));
  env(ctx, o, t, a, peak, d).connect(dest);
  o.start(t);
  o.stop(t + a + d + 0.05);
}

/** Metallic click / latch: sharp transient + filtered body + optional ring and low knock. */
function clack(ctx, dest, { t = 0, f = 2400, peak = 0.6, ring = 0, body = 0 }) {
  noise(ctx, dest, { t, dur: 0.03, a: 0.0004, d: 0.018, type: 'highpass', f: f * 1.5, peak });
  noise(ctx, dest, { t, dur: 0.08, a: 0.0008, d: 0.05, type: 'bandpass', f, q: 3, peak: peak * 0.8 });
  if (ring) {
    tone(ctx, dest, { t, type: 'triangle', f: ring, fEnd: ring * 0.985, a: 0.001, d: 0.1, peak: peak * 0.16 });
    tone(ctx, dest, { t, type: 'sine', f: ring * 2.76, a: 0.001, d: 0.05, peak: peak * 0.07 });
  }
  if (body) tone(ctx, dest, { t, type: 'sine', f: body, fEnd: body * 0.6, a: 0.001, d: 0.06, peak: peak * 0.55 });
}

/** Metal-on-metal slide / friction sweep. */
function scrape(ctx, dest, { t = 0, dur = 0.1, f = 1400, fEnd = 2400, peak = 0.3, q = 2.5 }) {
  noise(ctx, dest, { t, dur, a: dur * 0.35, d: dur * 0.6, type: 'bandpass', f, fEnd, q, peak });
}

/** Cloth / gear rustle. */
function rustle(ctx, dest, { t = 0, dur = 0.2, peak = 0.22 }) {
  noise(ctx, dest, { t, dur, a: dur * 0.3, d: dur * 0.65, type: 'bandpass', f: 1300, fEnd: 900, q: 0.8, peak, color: 'pink' });
}

/** Little brass tinkles. */
function tinkle(ctx, dest, n, spread, peak = 0.12) {
  for (let i = 0; i < n; i++) {
    const t = 0.02 + Math.random() * spread;
    const f = 3200 + Math.random() * 3800;
    tone(ctx, dest, { t, type: 'triangle', f, fEnd: f * 0.97, a: 0.001, d: 0.06 + Math.random() * 0.05, peak });
    tone(ctx, dest, { t, type: 'sine', f: f * 1.6, a: 0.001, d: 0.04, peak: peak * 0.5 });
  }
}

// ---------------------------------------------------------------- recipes
const R = {
  gun(snd, suppressed) {
    const { kind, pitch = 1, punch = 1, tail = 0.5 } = snd;
    const dur = suppressed ? 0.35 : 0.35 + tail * 1.2;
    return offline(dur, (c, out) => {
      const master = c.createGain();
      master.gain.value = suppressed ? 0.45 : 0.9;
      master.connect(out);
      if (kind === 'laser') {
        tone(c, master, { type: 'sawtooth', f: 1800 * pitch, fEnd: 180, a: 0.002, peak: 0.35, d: 0.18 });
        tone(c, master, { type: 'square', f: 900 * pitch, fEnd: 120, a: 0.002, peak: 0.15, d: 0.15 });
        noise(c, master, { dur: 0.1, d: 0.08, type: 'highpass', f: 3000, peak: 0.2 });
        return;
      }
      if (kind === 'knife') {
        noise(c, master, { dur: 0.25, a: 0.03, d: 0.18, type: 'bandpass', f: 3000, fEnd: 900, q: 2, peak: 0.5 });
        return;
      }
      if (suppressed) {
        noise(c, master, { dur: 0.2, d: 0.12, type: 'bandpass', f: 1400 * pitch, q: 1.2, peak: 0.9 });
        noise(c, master, { dur: 0.3, a: 0.004, d: 0.22, type: 'lowpass', f: 500, peak: 0.6, color: 'pink' });
        tone(c, master, { type: 'sine', f: 140 * pitch, fEnd: 60, d: 0.08, peak: 0.4 });
        return;
      }
      // crack (sharp transient)
      noise(c, master, { dur: 0.06, a: 0.0005, d: 0.05, type: 'highpass', f: 2500 * pitch, peak: 1.0 * punch });
      // body
      noise(c, master, { dur: 0.25, a: 0.001, d: 0.16 + (kind === 'shotgun' ? 0.1 : 0), type: 'lowpass', f: (kind === 'smg' ? 3200 : 2200) * pitch, fEnd: 400, peak: 1.0 * punch });
      // low thump
      tone(c, master, { type: 'sine', f: (kind === 'sniper' ? 95 : kind === 'shotgun' ? 85 : 120) * pitch, fEnd: 38, a: 0.001, d: 0.12 + punch * 0.06, peak: 0.9 * punch });
      // room / distance tail
      noise(c, master, { t: 0.02, dur: tail * 1.2 + 0.2, a: 0.02, d: tail * 1.1 + 0.1, type: 'lowpass', f: 900, fEnd: 200, peak: 0.25 * tail, color: 'pink' });
      if (kind === 'pistol' || kind === 'smg') tone(c, master, { t: 0.003, type: 'triangle', f: 2600 * pitch, fEnd: 1700, d: 0.03, peak: 0.08 });
    });
  },
  click(f = 2400, peak = 0.4) { return offline(0.06, (c, o) => { noise(c, o, { dur: 0.04, d: 0.02, type: 'bandpass', f, q: 4, peak }); tone(c, o, { type: 'square', f: f / 2, d: 0.015, peak: peak * 0.3 }); }); },
  // ---- reloads and gun handling
  magOut() { return offline(0.3, (c, o) => { clack(c, o, { f: 3000, peak: 0.45, ring: 1900 }); scrape(c, o, { t: 0.02, dur: 0.14, f: 900, fEnd: 600, peak: 0.35, q: 1.5 }); }); },
  magOutP() { return offline(0.25, (c, o) => { clack(c, o, { f: 3400, peak: 0.4, ring: 2600 }); scrape(c, o, { t: 0.015, dur: 0.08, f: 1800, fEnd: 1200, peak: 0.25 }); }); },
  magIn() { return offline(0.3, (c, o) => { scrape(c, o, { dur: 0.07, f: 700, fEnd: 1300, peak: 0.3 }); clack(c, o, { t: 0.07, f: 2200, peak: 0.95, ring: 1400, body: 170 }); }); },
  rackBack() { return offline(0.3, (c, o) => { scrape(c, o, { dur: 0.1, f: 1200, fEnd: 2700, peak: 0.4 }); clack(c, o, { t: 0.1, f: 2800, peak: 0.55, ring: 2100 }); }); },
  rackFwd() { return offline(0.35, (c, o) => { scrape(c, o, { dur: 0.03, f: 2600, fEnd: 1500, peak: 0.25 }); clack(c, o, { t: 0.03, f: 1800, peak: 1.0, ring: 1550, body: 140 }); }); },
  slideRel() { return offline(0.35, (c, o) => { clack(c, o, { f: 2000, peak: 1.0, ring: 1900, body: 160 }); }); },
  boltUp() { return offline(0.15, (c, o) => { clack(c, o, { f: 2600, peak: 0.45, ring: 2300 }); }); },
  boltBack() { return offline(0.25, (c, o) => { scrape(c, o, { dur: 0.11, f: 1300, fEnd: 2300, peak: 0.45 }); clack(c, o, { t: 0.11, f: 3000, peak: 0.4 }); }); },
  boltFwd() { return offline(0.3, (c, o) => { scrape(c, o, { dur: 0.09, f: 2300, fEnd: 1300, peak: 0.45 }); clack(c, o, { t: 0.09, f: 1900, peak: 0.85, ring: 1700, body: 150 }); }); },
  boltDown() { return offline(0.18, (c, o) => { clack(c, o, { f: 2200, peak: 0.6, ring: 2500 }); }); },
  bolt() { return offline(0.45, (c, o) => { clack(c, o, { f: 2600, peak: 0.45 }); scrape(c, o, { t: 0.05, dur: 0.1, f: 1300, fEnd: 2300, peak: 0.4 }); scrape(c, o, { t: 0.2, dur: 0.08, f: 2300, fEnd: 1300, peak: 0.4 }); clack(c, o, { t: 0.28, f: 1900, peak: 0.8, ring: 1700, body: 150 }); }); },
  pumpBack() { return offline(0.25, (c, o) => { scrape(c, o, { dur: 0.08, f: 800, fEnd: 1700, peak: 0.5, q: 1.8 }); clack(c, o, { t: 0.08, f: 1700, peak: 0.7, ring: 1200, body: 150 }); }); },
  pumpFwd() { return offline(0.3, (c, o) => { scrape(c, o, { dur: 0.06, f: 1700, fEnd: 900, peak: 0.45, q: 1.8 }); clack(c, o, { t: 0.06, f: 1500, peak: 1.0, ring: 1100, body: 120 }); }); },
  shell() { return offline(0.25, (c, o) => { scrape(c, o, { dur: 0.06, f: 900, fEnd: 1500, peak: 0.35 }); clack(c, o, { t: 0.06, f: 1500, peak: 0.6, body: 220 }); }); },
  cylOpen() { return offline(0.3, (c, o) => { clack(c, o, { f: 3200, peak: 0.5, ring: 2800 }); for (let i = 0; i < 3; i++) clack(c, o, { t: 0.05 + i * 0.035, f: 4200, peak: 0.15 }); }); },
  cylClose() { return offline(0.3, (c, o) => { for (let i = 0; i < 2; i++) clack(c, o, { t: i * 0.03, f: 4000, peak: 0.15 }); clack(c, o, { t: 0.07, f: 2400, peak: 0.95, ring: 2500, body: 180 }); }); },
  ejectShells() { return offline(0.7, (c, o) => { clack(c, o, { f: 2800, peak: 0.35 }); tinkle(c, o, 7, 0.45, 0.1); }); },
  shellsIn() { return offline(0.3, (c, o) => { scrape(c, o, { dur: 0.08, f: 1500, fEnd: 2200, peak: 0.3 }); clack(c, o, { t: 0.08, f: 2600, peak: 0.5, ring: 3100 }); }); },
  breakOpen() { return offline(0.4, (c, o) => { clack(c, o, { f: 1500, peak: 0.9, ring: 900, body: 120 }); tone(c, o, { t: 0.02, type: 'triangle', f: 700, fEnd: 1100, d: 0.12, peak: 0.06 }); }); },
  breakClose() { return offline(0.4, (c, o) => { clack(c, o, { f: 1700, peak: 1.0, ring: 1000, body: 110 }); }); },
  coverOpen() { return offline(0.4, (c, o) => { clack(c, o, { f: 1800, peak: 0.6, ring: 1200 }); tone(c, o, { t: 0.02, type: 'triangle', f: 600, fEnd: 1000, d: 0.15, peak: 0.07 }); }); },
  coverClose() { return offline(0.45, (c, o) => { clack(c, o, { f: 1400, peak: 1.0, ring: 900, body: 100 }); }); },
  belt() { return offline(0.4, (c, o) => { for (let i = 0; i < 9; i++) clack(c, o, { t: i * 0.03 + Math.random() * 0.01, f: 3000 + Math.random() * 1500, peak: 0.12 }); }); },
  gear() { return offline(0.3, (c, o) => rustle(c, o, { dur: 0.25 })); },
  pouch() { return offline(0.35, (c, o) => { rustle(c, o, { dur: 0.2, peak: 0.2 }); noise(c, o, { t: 0.12, dur: 0.12, a: 0.005, d: 0.1, type: 'highpass', f: 3500, peak: 0.12 }); }); },
  brass() { return offline(0.35, (c, o) => tinkle(c, o, 2, 0.12, 0.08)); },
  step(surface) {
    const cfg = {
      sand: { f: 900, q: 0.6, color: 'pink', peak: 0.35 }, snow: { f: 1400, q: 0.5, color: 'white', peak: 0.3 },
      metal: { f: 2200, q: 6, color: 'white', peak: 0.35, ring: 700 }, wood: { f: 600, q: 2, color: 'pink', peak: 0.45, ring: 180 },
      tile: { f: 1800, q: 3, color: 'white', peak: 0.3, ring: 900 }, grass: { f: 1100, q: 0.7, color: 'pink', peak: 0.25 },
    }[surface] || { f: 1000, q: 1, color: 'pink', peak: 0.35 };
    return offline(0.18, (c, o) => {
      noise(c, o, { dur: 0.12, a: 0.004, d: 0.09, type: 'bandpass', f: cfg.f * (0.85 + Math.random() * 0.3), q: cfg.q, color: cfg.color, peak: cfg.peak });
      if (cfg.ring) tone(c, o, { type: 'triangle', f: cfg.ring, fEnd: cfg.ring * 0.7, d: 0.06, peak: 0.07 });
      tone(c, o, { type: 'sine', f: 90, fEnd: 50, d: 0.05, peak: 0.2 });
    });
  },
  land() { return offline(0.3, (c, o) => { noise(c, o, { dur: 0.2, d: 0.15, type: 'lowpass', f: 700, peak: 0.6, color: 'pink' }); tone(c, o, { f: 70, fEnd: 40, d: 0.12, peak: 0.6 }); }); },
  jump() { return offline(0.2, (c, o) => { noise(c, o, { dur: 0.12, a: 0.01, d: 0.08, type: 'bandpass', f: 800, q: 1, peak: 0.25, color: 'pink' }); }); },
  hit() { return offline(0.12, (c, o) => { tone(c, o, { type: 'square', f: 1900, d: 0.05, peak: 0.18 }); noise(c, o, { dur: 0.05, d: 0.03, type: 'highpass', f: 4000, peak: 0.25 }); }); },
  headshot() { return offline(0.5, (c, o) => { tone(c, o, { type: 'sine', f: 2637, d: 0.4, peak: 0.35 }); tone(c, o, { type: 'sine', f: 3951, d: 0.25, peak: 0.15 }); }); },
  kill() { return offline(0.45, (c, o) => { tone(c, o, { type: 'triangle', f: 880, d: 0.12, peak: 0.3 }); tone(c, o, { t: 0.08, type: 'triangle', f: 1320, d: 0.3, peak: 0.3 }); }); },
  hurt() { return offline(0.25, (c, o) => { noise(c, o, { dur: 0.2, d: 0.15, type: 'lowpass', f: 600, peak: 0.6 }); tone(c, o, { f: 160, fEnd: 90, d: 0.15, peak: 0.4, type: 'triangle' }); }); },
  explosion() {
    return offline(2.2, (c, o) => {
      noise(c, o, { dur: 0.08, d: 0.06, type: 'highpass', f: 1500, peak: 1 });
      noise(c, o, { dur: 2.0, a: 0.005, d: 1.8, type: 'lowpass', f: 1500, fEnd: 120, peak: 1.0, color: 'brown' });
      tone(c, o, { f: 60, fEnd: 25, a: 0.002, d: 0.8, peak: 1.0 });
      noise(c, o, { t: 0.1, dur: 1.5, a: 0.05, d: 1.3, type: 'bandpass', f: 300, q: 0.5, peak: 0.4, color: 'pink' });
    });
  },
  flashbang() { return offline(1.0, (c, o) => { noise(c, o, { dur: 0.05, d: 0.04, type: 'highpass', f: 2000, peak: 1 }); noise(c, o, { dur: 0.8, d: 0.7, type: 'lowpass', f: 3000, fEnd: 300, peak: 0.7 }); tone(c, o, { f: 90, fEnd: 40, d: 0.4, peak: 0.8 }); }); },
  tinnitus() { return offline(3.0, (c, o) => { tone(c, o, { type: 'sine', f: 4100, a: 0.05, d: 2.9, peak: 0.12, end: 0.0001 }); }); },
  smoke() { return offline(1.6, (c, o) => { noise(c, o, { dur: 1.5, a: 0.05, d: 1.4, type: 'bandpass', f: 3500, fEnd: 1500, q: 0.6, peak: 0.45 }); }); },
  bounce() { return offline(0.15, (c, o) => { tone(c, o, { type: 'triangle', f: 1800, fEnd: 1200, d: 0.08, peak: 0.25 }); noise(c, o, { dur: 0.04, d: 0.03, type: 'highpass', f: 3000, peak: 0.2 }); }); },
  // interactive map objects
  pad() { return offline(0.7, (c, o) => { tone(c, o, { type: 'sine', f: 140, fEnd: 620, a: 0.005, d: 0.45, peak: 0.55 }); noise(c, o, { dur: 0.4, a: 0.01, d: 0.35, type: 'bandpass', f: 900, fEnd: 3200, q: 1.5, peak: 0.35 }); }); },
  door() { return offline(0.6, (c, o) => { noise(c, o, { dur: 0.35, a: 0.03, d: 0.3, type: 'bandpass', f: 700, fEnd: 450, q: 3, peak: 0.35, color: 'brown' }); tone(c, o, { t: 0.32, f: 110, fEnd: 70, d: 0.18, peak: 0.5 }); noise(c, o, { t: 0.32, dur: 0.06, d: 0.05, type: 'lowpass', f: 1200, peak: 0.5 }); }); },
  zip() { return offline(1.2, (c, o) => { noise(c, o, { dur: 1.1, a: 0.08, d: 1.0, type: 'bandpass', f: 2400, q: 6, peak: 0.25 }); tone(c, o, { type: 'sawtooth', f: 180, fEnd: 230, a: 0.08, d: 1.0, peak: 0.05 }); }); },
  clang() { return offline(0.5, (c, o) => { [420, 1130, 2210].forEach((f, i) => tone(c, o, { type: 'triangle', f, fEnd: f * 0.97, d: 0.35 - i * 0.08, peak: 0.25 })); noise(c, o, { dur: 0.04, d: 0.03, type: 'highpass', f: 2500, peak: 0.4 }); }); },
  beep() { return offline(0.12, (c, o) => tone(c, o, { type: 'square', f: 2000, d: 0.08, peak: 0.15 })); },
  dash() { return offline(0.4, (c, o) => { noise(c, o, { dur: 0.35, a: 0.02, d: 0.3, type: 'bandpass', f: 600, fEnd: 2500, q: 1.2, peak: 0.6 }); }); },
  barrier() { return offline(0.9, (c, o) => { tone(c, o, { type: 'sawtooth', f: 110, fEnd: 220, a: 0.05, d: 0.7, peak: 0.25 }); tone(c, o, { type: 'sine', f: 660, fEnd: 880, a: 0.05, d: 0.6, peak: 0.2 }); }); },
  barrierHit() { return offline(0.3, (c, o) => { tone(c, o, { type: 'sine', f: 520, fEnd: 300, d: 0.2, peak: 0.3 }); noise(c, o, { dur: 0.1, d: 0.08, type: 'highpass', f: 3000, peak: 0.2 }); }); },
  shatter() { return offline(0.8, (c, o) => { noise(c, o, { dur: 0.7, d: 0.6, type: 'highpass', f: 2500, peak: 0.6 }); for (let i = 0; i < 6; i++) tone(c, o, { t: i * 0.05, type: 'sine', f: 2000 + Math.random() * 3000, d: 0.15, peak: 0.08 }); }); },
  pulse() { return offline(1.2, (c, o) => { tone(c, o, { type: 'sine', f: 1200, fEnd: 600, d: 1.0, peak: 0.35 }); tone(c, o, { type: 'sine', f: 1800, fEnd: 900, d: 0.8, peak: 0.15 }); }); },
  heal() { return offline(0.9, (c, o) => { [523, 659, 784, 1047].forEach((f, i) => tone(c, o, { t: i * 0.08, type: 'sine', f, d: 0.4, peak: 0.18 })); }); },
  cloak() { return offline(0.6, (c, o) => { noise(c, o, { dur: 0.5, a: 0.05, d: 0.45, type: 'bandpass', f: 3000, fEnd: 400, q: 2, peak: 0.4 }); tone(c, o, { type: 'sine', f: 900, fEnd: 200, d: 0.4, peak: 0.15 }); }); },
  grapple() { return offline(0.5, (c, o) => { noise(c, o, { dur: 0.45, a: 0.01, d: 0.4, type: 'bandpass', f: 1200, fEnd: 4000, q: 3, peak: 0.4 }); tone(c, o, { type: 'square', f: 300, fEnd: 900, d: 0.3, peak: 0.08 }); }); },
  slug() { return offline(0.6, (c, o) => { noise(c, o, { dur: 0.3, d: 0.25, type: 'lowpass', f: 1200, peak: 0.8 }); tone(c, o, { f: 140, fEnd: 50, d: 0.25, peak: 0.7 }); }); },
  extract() { return offline(1.3, (c, o) => { tone(c, o, { type: 'sawtooth', f: 180, fEnd: 720, a: 0.02, d: 1.25, peak: 0.12, glide: 1.25 }); noise(c, o, { dur: 1.3, a: 0.05, d: 1.2, type: 'bandpass', f: 2000, q: 4, peak: 0.12 }); }); },
  coin() { return offline(0.8, (c, o) => { tone(c, o, { type: 'square', f: 988, d: 0.08, peak: 0.12 }); tone(c, o, { t: 0.08, type: 'square', f: 1319, d: 0.5, peak: 0.12 }); tone(c, o, { t: 0.08, type: 'sine', f: 2638, d: 0.5, peak: 0.08 }); }); },
  tgt() { return offline(0.3, (c, o) => { tone(c, o, { type: 'triangle', f: 1500, fEnd: 2400, d: 0.12, peak: 0.25 }); noise(c, o, { dur: 0.1, d: 0.08, type: 'highpass', f: 5000, peak: 0.15 }); }); },
  tgtBad() { return offline(0.35, (c, o) => { tone(c, o, { type: 'square', f: 220, fEnd: 110, d: 0.25, peak: 0.18 }); }); },
  whistle(n) {
    const melodies = [[880, 1175, 988, 1319], [1047, 784, 1047, 1397], [659, 880, 1109, 880]];
    const mel = melodies[n % 3];
    return offline(1.1, (c, o) => {
      mel.forEach((f, i) => {
        const t = i * 0.22;
        const osc = c.createOscillator();
        osc.type = 'sine';
        osc.frequency.setValueAtTime(f * 0.97, t);
        osc.frequency.linearRampToValueAtTime(f, t + 0.05);
        const vib = c.createOscillator();
        vib.frequency.value = 6;
        const vg = c.createGain();
        vg.gain.value = 12;
        vib.connect(vg).connect(osc.frequency);
        env(c, osc, t, 0.03, 0.35, 0.2).connect(o);
        osc.start(t); osc.stop(t + 0.3); vib.start(t); vib.stop(t + 0.3);
      });
      noise(c, o, { dur: 0.9, a: 0.05, d: 0.8, type: 'bandpass', f: 1200, q: 8, peak: 0.04 });
    });
  },
  yelp() { return offline(0.5, (c, o) => { tone(c, o, { type: 'sine', f: 300, fEnd: 900, d: 0.15, peak: 0.4, glide: 0.1 }); tone(c, o, { t: 0.12, type: 'sine', f: 900, fEnd: 200, d: 0.25, peak: 0.4 }); }); },
  ui() { return offline(0.08, (c, o) => tone(c, o, { type: 'triangle', f: 1400, fEnd: 1000, d: 0.05, peak: 0.15 })); },
  hover() { return offline(0.05, (c, o) => tone(c, o, { type: 'sine', f: 2200, d: 0.03, peak: 0.05 })); },
  tick() { return offline(0.05, (c, o) => { noise(c, o, { dur: 0.03, d: 0.02, type: 'bandpass', f: 4000, q: 6, peak: 0.25 }); }); },
  thunk() { return offline(0.8, (c, o) => { tone(c, o, { f: 90, fEnd: 45, d: 0.5, peak: 0.8 }); noise(c, o, { dur: 0.2, d: 0.15, type: 'lowpass', f: 900, peak: 0.6 }); [523, 659, 784].forEach((f, i) => tone(c, o, { t: 0.05 + i * 0.06, type: 'triangle', f, d: 0.5, peak: 0.12 })); }); },
  count() { return offline(0.2, (c, o) => tone(c, o, { type: 'square', f: 880, d: 0.12, peak: 0.12 })); },
  go() { return offline(0.6, (c, o) => { tone(c, o, { type: 'square', f: 1320, d: 0.45, peak: 0.12 }); tone(c, o, { type: 'sawtooth', f: 660, d: 0.45, peak: 0.08 }); }); },
  win() { return offline(1.6, (c, o) => { [523, 659, 784, 1047, 1319].forEach((f, i) => tone(c, o, { t: i * 0.11, type: 'triangle', f, d: 0.7, peak: 0.2 })); }); },
  lose() { return offline(1.6, (c, o) => { [392, 349, 311, 262].forEach((f, i) => tone(c, o, { t: i * 0.18, type: 'triangle', f, d: 0.6, peak: 0.2 })); }); },
  deny() { return offline(0.25, (c, o) => tone(c, o, { type: 'square', f: 180, d: 0.18, peak: 0.12 })); },
  gate() { return offline(1.2, (c, o) => { noise(c, o, { dur: 1.1, a: 0.1, d: 1.0, type: 'bandpass', f: 400, q: 2, peak: 0.6, color: 'brown' }); tone(c, o, { t: 0.9, f: 120, fEnd: 60, d: 0.3, peak: 0.6 }); }); },
  throw() { return offline(0.25, (c, o) => noise(c, o, { dur: 0.2, a: 0.03, d: 0.15, type: 'bandpass', f: 900, fEnd: 2000, q: 1, peak: 0.3 })); },
  pin() { return offline(0.15, (c, o) => { tone(c, o, { type: 'triangle', f: 3000, d: 0.05, peak: 0.12 }); noise(c, o, { dur: 0.05, d: 0.04, type: 'highpass', f: 5000, peak: 0.1 }); }); },
  swap() { return offline(0.2, (c, o) => { noise(c, o, { dur: 0.15, d: 0.1, type: 'bandpass', f: 1500, q: 2, peak: 0.25 }); }); },
};

export class AudioEngine {
  constructor(settings) {
    this.settings = settings;
    this.ctx = null;
    this.buffers = new Map();
    this.ready = false;
    this.listenerPos = { x: 0, y: 0, z: 0 };
    this.occlusion = null; // (pos) => bool
    this.musicOn = false;
  }

  /** Must be called from a user gesture. */
  async init() {
    if (this.ctx) return;
    const AC = window.AudioContext || window.webkitAudioContext;
    this.ctx = new AC();
    this.master = this.ctx.createGain();
    this.sfx = this.ctx.createGain();
    this.musicGain = this.ctx.createGain();
    this.uiGain = this.ctx.createGain();
    this.earFilter = this.ctx.createBiquadFilter();
    this.earFilter.type = 'lowpass';
    this.earFilter.frequency.value = 20000;
    this.sfx.connect(this.earFilter).connect(this.master);
    this.uiGain.connect(this.master);
    this.musicGain.connect(this.master);
    this.master.connect(this.ctx.destination);
    this.applyVolumes();
    await this.renderAll();
    this.ready = true;
  }

  applyVolumes() {
    if (!this.ctx) return;
    const s = this.settings;
    this.master.gain.value = s.volMaster;
    this.sfx.gain.value = s.volSfx;
    this.uiGain.gain.value = s.volSfx * 0.8;
    this.musicGain.gain.value = s.volMusic * 0.5;
  }

  async renderAll() {
    const jobs = [];
    const add = (name, p) => jobs.push(p.then((b) => this.buffers.set(name, b)));
    const seen = new Set();
    for (const w of Object.values(WEAPONS)) {
      const key = JSON.stringify(w.sound);
      add('gun_' + w.id, R.gun(w.sound, false));
      if (!seen.has(key)) seen.add(key);
      add('gunS_' + w.id, R.gun(w.sound, true));
    }
    add('dry', R.click(3000, 0.3));
    for (const n of ['magOut', 'magOutP', 'magIn', 'rackBack', 'rackFwd', 'slideRel', 'boltUp', 'boltBack', 'boltFwd', 'boltDown', 'bolt', 'pumpBack', 'pumpFwd',
      'shell', 'cylOpen', 'cylClose', 'ejectShells', 'shellsIn', 'breakOpen', 'breakClose', 'coverOpen', 'coverClose', 'belt', 'gear', 'pouch', 'brass']) add(n, R[n]());
    for (const s of ['sand', 'snow', 'metal', 'wood', 'tile', 'grass', 'default']) {
      add('step_' + s + '_0', R.step(s)); add('step_' + s + '_1', R.step(s)); add('step_' + s + '_2', R.step(s));
    }
    const simple = ['land', 'jump', 'hit', 'headshot', 'kill', 'hurt', 'explosion', 'flashbang', 'tinnitus', 'smoke', 'bounce', 'beep', 'dash', 'barrier',
      'barrierHit', 'shatter', 'pulse', 'heal', 'cloak', 'grapple', 'slug', 'extract', 'coin', 'tgt', 'tgtBad', 'yelp', 'ui', 'hover', 'tick', 'thunk', 'count',
      'go', 'win', 'lose', 'deny', 'gate', 'throw', 'pin', 'swap', 'pad', 'door', 'zip', 'clang'];
    for (const n of simple) add(n, R[n]());
    for (let i = 0; i < 3; i++) add('whistle' + i, R.whistle(i));
    await Promise.all(jobs);
  }

  resume() { if (this.ctx && this.ctx.state === 'suspended') this.ctx.resume(); }

  setListener(pos, yaw) {
    if (!this.ctx) return;
    const L = this.ctx.listener;
    this.listenerPos = pos;
    const fx = -Math.sin(yaw), fz = -Math.cos(yaw);
    if (L.positionX) {
      L.positionX.value = pos.x; L.positionY.value = pos.y; L.positionZ.value = pos.z;
      L.forwardX.value = fx; L.forwardY.value = 0; L.forwardZ.value = fz;
      L.upX.value = 0; L.upY.value = 1; L.upZ.value = 0;
    } else {
      L.setPosition(pos.x, pos.y, pos.z);
      L.setOrientation(fx, 0, fz, 0, 1, 0);
    }
  }

  /** Play a sound. opts: { pos, vol, rate, range, ui } */
  play(name, opts = {}) {
    if (!this.ready) return null;
    const buf = this.buffers.get(name);
    if (!buf) return null;
    const c = this.ctx;
    const src = c.createBufferSource();
    src.buffer = buf;
    src.playbackRate.value = (opts.rate || 1) * (opts.jitter ? 1 + (Math.random() - 0.5) * opts.jitter : 1);
    const g = c.createGain();
    g.gain.value = opts.vol ?? 1;
    let node = src.connect(g);
    if (opts.pos) {
      const range = opts.range || 40;
      const dx = opts.pos.x - this.listenerPos.x, dy = opts.pos.y - this.listenerPos.y, dz = opts.pos.z - this.listenerPos.z;
      const dist = Math.sqrt(dx * dx + dy * dy + dz * dz);
      if (dist > range * 2.5) return null;
      const p = c.createPanner();
      p.panningModel = this.settings.hrtf ? 'HRTF' : 'equalpower';
      p.distanceModel = 'inverse';
      p.refDistance = range * 0.12;
      p.maxDistance = range * 3;
      p.rolloffFactor = 1.1;
      if (p.positionX) { p.positionX.value = opts.pos.x; p.positionY.value = opts.pos.y; p.positionZ.value = opts.pos.z; }
      else p.setPosition(opts.pos.x, opts.pos.y, opts.pos.z);
      if (this.occlusion && dist > 2 && this.occlusion(opts.pos)) {
        const lp = c.createBiquadFilter();
        lp.type = 'lowpass';
        lp.frequency.value = 700;
        node = node.connect(lp);
        g.gain.value *= 0.7;
      }
      node.connect(p).connect(this.sfx);
    } else {
      node.connect(opts.ui ? this.uiGain : this.sfx);
    }
    src.start();
    return src;
  }

  ui(name = 'ui') { this.play(name, { ui: true }); }

  /** Muffles everything for `dur` seconds (stun ear-ring). */
  earRing(dur) {
    if (!this.ctx) return;
    const f = this.earFilter.frequency;
    const now = this.ctx.currentTime;
    f.cancelScheduledValues(now);
    f.setValueAtTime(350, now);
    f.exponentialRampToValueAtTime(20000, now + dur + 1);
    this.play('tinnitus', { vol: Math.min(1, dur / 2), ui: true });
  }

  // ------------------------------------------------------------ procedural lobby music
  startMusic() {
    if (!this.ctx || this.musicOn) return;
    this.musicOn = true;
    const c = this.ctx;
    const bpm = 108;
    const beat = 60 / bpm;
    const chords = [[57, 60, 64], [53, 57, 60], [48, 52, 55], [55, 59, 62]]; // Am F C G
    const midi = (n) => 440 * Math.pow(2, (n - 69) / 12);
    let bar = 0;
    let next = c.currentTime + 0.1;
    const schedule = () => {
      if (!this.musicOn) return;
      while (next < c.currentTime + 1.2) {
        const ch = chords[bar % 4];
        // pad
        for (const n of ch) {
          const o = c.createOscillator();
          o.type = 'sawtooth';
          o.frequency.value = midi(n);
          const lp = c.createBiquadFilter();
          lp.type = 'lowpass';
          lp.frequency.value = 900;
          const g = c.createGain();
          g.gain.setValueAtTime(0.0001, next);
          g.gain.linearRampToValueAtTime(0.03, next + 0.4);
          g.gain.linearRampToValueAtTime(0.0001, next + beat * 4);
          o.connect(lp).connect(g).connect(this.musicGain);
          o.start(next); o.stop(next + beat * 4 + 0.1);
        }
        // bass + arp
        for (let i = 0; i < 8; i++) {
          const t = next + i * beat * 0.5;
          const o = c.createOscillator();
          o.type = 'triangle';
          const n = i % 2 === 0 ? ch[0] - 24 : ch[(i >> 1) % 3] + 12;
          o.frequency.value = midi(n);
          const g = c.createGain();
          g.gain.setValueAtTime(0.0001, t);
          g.gain.exponentialRampToValueAtTime(i % 2 === 0 ? 0.08 : 0.035, t + 0.01);
          g.gain.exponentialRampToValueAtTime(0.0001, t + beat * 0.45);
          o.connect(g).connect(this.musicGain);
          o.start(t); o.stop(t + beat * 0.5);
        }
        // hat
        for (let i = 0; i < 8; i++) {
          const t = next + i * beat * 0.5 + beat * 0.25;
          const src = c.createBufferSource();
          src.buffer = this.hat || (this.hat = (() => { const b = c.createBuffer(1, 2000, c.sampleRate); const d = b.getChannelData(0); for (let j = 0; j < 2000; j++) d[j] = (Math.random() * 2 - 1) * Math.exp(-j / 300); return b; })());
          const hp = c.createBiquadFilter(); hp.type = 'highpass'; hp.frequency.value = 7000;
          const g = c.createGain(); g.gain.value = 0.04;
          src.connect(hp).connect(g).connect(this.musicGain);
          src.start(t);
        }
        next += beat * 4;
        bar++;
      }
      this.musicTimer = setTimeout(schedule, 400);
    };
    schedule();
  }

  stopMusic() {
    this.musicOn = false;
    clearTimeout(this.musicTimer);
  }
}
