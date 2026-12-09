#include "core/audio.h"

#include <miniaudio/miniaudio.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "core/log.h"

namespace audio {
namespace {
constexpr int SR = 44100;
constexpr float TAU = 6.2831853f;

// ---------------------------------------------------------------- DSP helpers
struct Rng {
    uint32_t s = 0x12345u;
    float u() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s & 0xFFFFFF) / float(0xFFFFFF); }
    float n() { return u() * 2.f - 1.f; }
};
struct LP {  // one-pole low-pass
    float a = 0, y = 0;
    LP(float hz = 1000) { set(hz); }
    void set(float hz) { a = 1.f - std::exp(-TAU * hz / SR); }
    float operator()(float x) { return y += a * (x - y); }
};
struct HP {
    LP lp;
    HP(float hz = 100) : lp(hz) {}
    float operator()(float x) { return x - lp(x); }
};
struct BP {  // RBJ band-pass biquad
    float b0 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    BP(float hz = 1000, float q = 1) { set(hz, q); }
    void set(float hz, float q) {
        float w = TAU * hz / SR, al = std::sin(w) / (2 * q), a0 = 1 + al;
        b0 = al / a0; b2 = -al / a0; a1 = -2 * std::cos(w) / a0; a2 = (1 - al) / a0;
    }
    float operator()(float x) {
        float y = b0 * x + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x; y2 = y1; y1 = y;
        return y;
    }
};
struct Pink {
    float b0 = 0, b1 = 0, b2 = 0;
    float operator()(float w) {
        b0 = 0.99765f * b0 + w * 0.0990460f;
        b1 = 0.96300f * b1 + w * 0.2965164f;
        b2 = 0.57000f * b2 + w * 1.0526913f;
        return (b0 + b1 + b2 + w * 0.1848f) * 0.25f;
    }
};
struct Brown {
    float y = 0;
    float operator()(float w) { y = (y + w * 0.02f) * 0.998f; return y * 3.5f; }
};

using Buf = std::vector<float>;
Buf make(float sec) { return Buf((size_t)(sec * SR), 0.f); }
void normalize(Buf& b, float peak) {
    float m = 1e-6f;
    for (float v : b) m = std::max(m, std::abs(v));
    for (float& v : b) v *= peak / m;
}
// Loop seamlessly: crossfade the last `fade` seconds into the start, then drop them.
void seam(Buf& b, float fade = 0.25f) {
    size_t n = (size_t)(fade * SR);
    if (b.size() < n * 2) return;
    size_t L = b.size() - n;
    for (size_t i = 0; i < n; ++i) {
        float t = (float)i / n;
        b[i] = b[i] * t + b[L + i] * (1 - t);
    }
    b.resize(L);
}
float env(float t, float a, float d) { return t < a ? t / a : std::exp(-(t - a) / d); }

// ---------------------------------------------------------------- generators
Buf genOcean() {
    Buf b = make(16.25f);
    Rng r; Brown br; Pink pk; LP lp(500), lp2(2500); HP hp(1500);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        // waves arrive every ~4 s: a rising wash, a crash, a long hiss as it runs back
        float ph = std::fmod(t, 4.0625f) / 4.0625f;
        float swell = 0.35f + 0.65f * std::pow(std::sin(ph * 3.14159f), 2.f);
        float crash = ph > 0.45f ? std::exp(-(ph - 0.45f) * 6.f) : std::pow(ph / 0.45f, 4.f);
        float w = r.n();
        float body = lp(br(w) * 0.6f + pk(w) * 0.6f) * swell;
        float hiss = hp(lp2(w)) * crash * 0.5f;
        b[i] = body + hiss;
    }
    seam(b);
    normalize(b, 0.8f);
    return b;
}
Buf genRain() {
    Buf b = make(4.25f);
    Rng r; Pink pk; HP hp(700); LP lp(7000);
    for (size_t i = 0; i < b.size(); ++i) {
        float x = hp(lp(pk(r.n()))) * 0.8f;
        if (r.u() < 0.0009f) x += r.n() * 0.9f;  // individual drops
        b[i] = x;
    }
    seam(b);
    normalize(b, 0.7f);
    return b;
}
Buf genWind() {
    Buf b = make(12.25f);
    Rng r; BP bp(500, 0.9f); LP lp(1200);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float c = 420 + 260 * std::sin(t * 0.52f) + 120 * std::sin(t * 1.37f + 1.f);
        if (i % 64 == 0) bp.set(c, 1.1f);
        float gust = 0.45f + 0.35f * std::sin(t * 0.33f) + 0.2f * std::sin(t * 0.91f + 2.f);
        b[i] = lp(bp(r.n())) * gust;
    }
    seam(b, 0.5f);
    normalize(b, 0.7f);
    return b;
}
// engine-like loop: periodic firing pulses (integer count per loop so pitch-shifting stays seamless)
Buf genEngine(float f0, float rough, float bright, float sec = 1.f) {
    Buf b = make(sec);
    Rng r; LP lp(bright), lp2(bright * 0.5f);
    float period = 1.f / f0;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float ph = std::fmod(t, period) / period;
        float pulse = std::exp(-ph * 7.f) * (1.f + rough * r.n());
        float tone = std::sin(TAU * f0 * t) * 0.5f + std::sin(TAU * f0 * 2 * t) * 0.3f + std::sin(TAU * f0 * 0.5f * t) * 0.35f;
        b[i] = lp(pulse * 0.9f + tone * 0.4f) + lp2(r.n()) * 0.15f;
    }
    HP hp(30);
    for (float& v : b) v = hp(v);
    normalize(b, 0.8f);
    return b;
}
Buf genUnder() {
    Buf b = make(8.25f);
    Rng r; Brown br; LP lp(180), lp2(90);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        b[i] = lp(lp2(br(r.n()))) * (0.8f + 0.2f * std::sin(t * 0.8f));
    }
    // a few muffled bubble blips
    for (int k = 0; k < 7; ++k) {
        size_t s0 = (size_t)(r.u() * (b.size() - SR / 4));
        float f = 300 + r.u() * 300;
        for (size_t i = 0; i < (size_t)(SR * 0.08f); ++i) {
            float t = (float)i / SR;
            b[s0 + i] += std::sin(TAU * (f + t * 4000) * t) * std::exp(-t * 40) * 0.08f;
        }
    }
    seam(b);
    normalize(b, 0.7f);
    return b;
}
Buf genFire() {
    Buf b = make(5.25f);
    Rng r; Brown br; LP lp(400); BP bp(2500, 2);
    for (size_t i = 0; i < b.size(); ++i) {
        float x = lp(br(r.n())) * 0.5f;
        if (r.u() < 0.0006f) {  // crackle
            float a = 0.5f + r.u();
            for (int k = 0; k < 300 && i + k < b.size(); ++k) b[i + k] += bp(r.n()) * a * std::exp(-k / 60.f);
        }
        b[i] += x;
    }
    seam(b);
    normalize(b, 0.7f);
    return b;
}
Buf genJungle() {
    Buf b = make(14.25f);
    Rng r; Pink pk; HP hp(3000);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        b[i] = hp(pk(r.n())) * 0.05f + std::sin(TAU * 4600 * t) * (0.5f + 0.5f * std::sin(TAU * 31 * t)) * 0.012f * (0.6f + 0.4f * std::sin(t * 0.7f));
    }
    // birds: short FM chirps in little phrases
    for (int k = 0; k < 22; ++k) {
        size_t s0 = (size_t)(r.u() * (b.size() - SR));
        float base = 1800 + r.u() * 2200, sweep = (r.u() - 0.4f) * 3000;
        int notes = 2 + (int)(r.u() * 4);
        float amp = 0.08f + r.u() * 0.12f;
        for (int nn = 0; nn < notes; ++nn) {
            size_t st = s0 + (size_t)(nn * SR * 0.12f);
            float ph = 0;
            for (size_t i = 0; i < (size_t)(SR * 0.09f) && st + i < b.size(); ++i) {
                float t = (float)i / SR;
                ph += TAU * (base + sweep * t / 0.09f + 120 * std::sin(TAU * 40 * t)) / SR;
                b[st + i] += std::sin(ph) * std::sin(3.14159f * t / 0.09f) * amp;
            }
        }
    }
    seam(b);
    normalize(b, 0.6f);
    return b;
}
Buf genNight() {  // crickets + frogs
    Buf b = make(8.25f);
    Rng r;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float chirp = std::fmod(t * 2.3f, 1.f) < 0.35f ? (0.5f + 0.5f * std::sin(TAU * 45 * t)) : 0.f;
        b[i] = std::sin(TAU * 4200 * t) * chirp * 0.05f + std::sin(TAU * 3900 * t + 1) * (std::fmod(t * 1.7f + 0.3f, 1.f) < 0.3f ? 0.03f : 0.f);
    }
    for (int k = 0; k < 10; ++k) {
        size_t s0 = (size_t)(r.u() * (b.size() - SR / 2));
        for (size_t i = 0; i < (size_t)(SR * 0.18f); ++i) {
            float t = (float)i / SR;
            b[s0 + i] += std::sin(TAU * (240 + 60 * std::sin(TAU * 18 * t)) * t) * std::sin(3.14159f * t / 0.18f) * 0.12f;
        }
    }
    seam(b);
    normalize(b, 0.5f);
    return b;
}
Buf genDrone() {  // dream: low, uneasy, beating fifths
    Buf b = make(16.5f);
    Rng r; Brown br; LP lp(300);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float x = std::sin(TAU * 55 * t) * 0.5f + std::sin(TAU * 55.7f * t) * 0.4f + std::sin(TAU * 82.4f * t) * 0.25f +
                  std::sin(TAU * 116.5f * t) * 0.12f * (0.5f + 0.5f * std::sin(t * 0.4f));
        b[i] = x * (0.7f + 0.3f * std::sin(t * 0.25f)) + lp(br(r.n())) * 0.3f;
    }
    seam(b, 0.5f);
    normalize(b, 0.7f);
    return b;
}
Buf genMusic() {  // calm pad progression for menu / ending: Am - F - C - G, 4 s each
    const float chords[4][4] = {{220.0f, 261.6f, 329.6f, 110.0f}, {174.6f, 220.0f, 261.6f, 87.3f},
                                {196.0f, 261.6f, 329.6f, 130.8f}, {196.0f, 246.9f, 293.7f, 98.0f}};
    Buf b = make(16.5f);
    LP lp(1400);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        int c = (int)(t / 4.f) % 4;
        float lt = std::fmod(t, 4.f);
        float x = 0;
        for (int cc = 0; cc < 2; ++cc) {  // crossfade previous chord in
            int ch = cc == 0 ? c : (c + 3) % 4;
            float g = cc == 0 ? std::min(1.f, lt / 1.2f) : std::max(0.f, 1.f - lt / 1.2f);
            if (g <= 0) continue;
            for (int n = 0; n < 4; ++n) {
                float f = chords[ch][n];
                for (float det : {-0.6f, 0.6f}) {
                    float ph = std::fmod((f + det) * t, 1.f);
                    x += g * (ph * 2 - 1) * (n == 3 ? 0.5f : 0.25f);  // saw
                }
            }
        }
        // a soft plucked melody note every second
        float mt = std::fmod(t, 1.f);
        const float mel[16] = {659, 523, 587, 523, 698, 659, 523, 440, 659, 784, 659, 523, 587, 494, 523, 587};
        float mf = mel[(int)t % 16];
        x += std::sin(TAU * mf * t) * std::exp(-mt * 3.f) * 0.35f;
        b[i] = lp(x);
    }
    seam(b, 0.5f);
    normalize(b, 0.6f);
    return b;
}

Buf genStep(int v) {
    Buf b = make(0.12f);
    Rng r; r.s += v * 977; LP lp(900 + v * 350); HP hp(120);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        b[i] = hp(lp(r.n())) * env(t, 0.004f, 0.03f + v * 0.006f);
    }
    normalize(b, 0.6f);
    return b;
}
// ---- footsteps: one synth per surface, 4 variations each (heel + toe, different seeds) ----
Buf genStepSand(int v) {  // soft granular crunch, no click
    Buf b = make(0.22f);
    Rng r; r.s += v * 1291 + 7; LP lp(2600 + v * 200), lo(180); HP hp(350);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float grain = r.u() < 0.35f ? r.n() : 0.f;  // sparse grains = sand shifting
        float e = env(t, 0.012f, 0.05f) + 0.6f * env(std::max(0.f, t - 0.07f), 0.01f, 0.04f) * (t > 0.07f);
        b[i] = (hp(lp(grain)) * 0.9f + lo(r.n()) * 1.2f) * e;
    }
    normalize(b, 0.5f);
    return b;
}
Buf genStepGrass(int v) {  // swish of blades + a dull soft thud
    Buf b = make(0.2f);
    Rng r; r.s += v * 733 + 3; BP bp(3800 + v * 300, 0.7f); LP lo(150);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float swish = bp(r.n()) * env(t, 0.02f, 0.06f);
        float thud = lo(r.n()) * env(t, 0.004f, 0.025f) * 2.5f;
        b[i] = swish * 0.7f + thud;
    }
    normalize(b, 0.5f);
    return b;
}
Buf genStepHard(int v) {  // shoe on concrete / asphalt: heel click, then the toe
    Buf b = make(0.16f);
    Rng r; r.s += v * 4219 + 11; LP lp(3200 + v * 250); HP hp(400);
    float f0 = 95.f + v * 8.f;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float heel = hp(lp(r.n())) * std::exp(-t / 0.008f) + std::sin(TAU * f0 * t) * std::exp(-t / 0.018f) * 0.6f;
        float tt = t - 0.055f - v * 0.004f;
        float toe = tt > 0 ? r.n() * std::exp(-tt / 0.006f) * 0.35f : 0.f;
        b[i] = heel + toe;
    }
    normalize(b, 0.5f);
    return b;
}
Buf genStepWood(int v) {  // hollow knock on floorboards
    Buf b = make(0.2f);
    Rng r; r.s += v * 3307 + 5; BP body(160 + v * 14, 3.f), ring(420 + v * 30, 6.f); LP lp(2200);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float x = r.n() * std::exp(-t / 0.004f);
        b[i] = body(x) * 6.f * std::exp(-t / 0.06f) + ring(x) * 2.f + lp(x) * 0.4f;
    }
    normalize(b, 0.5f);
    return b;
}
Buf genStepLeaf(int v) {  // dry leaves and twigs: a cluster of tiny crackles
    Buf b = make(0.25f);
    Rng r; r.s += v * 5711 + 13; BP bp(2600 + v * 250, 1.2f); LP lo(160);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float dens = 0.02f * std::exp(-t / 0.07f);
        float crack = r.u() < dens ? r.n() * 4.f : 0.f;
        b[i] = bp(crack + r.n() * 0.15f * std::exp(-t / 0.05f)) + lo(r.n()) * env(t, 0.005f, 0.03f) * 1.5f;
    }
    normalize(b, 0.5f);
    return b;
}
Buf genSplash() {
    Buf b = make(1.2f);
    Rng r; BP bp(1500, 0.7f); LP lp(4000);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        if (i % 64 == 0) bp.set(2400 * std::exp(-t * 2.f) + 300, 0.8f);
        b[i] = bp(lp(r.n())) * env(t, 0.01f, 0.25f) + (r.u() < 0.002f * std::exp(-t * 3) ? r.n() * 0.4f : 0.f);
    }
    normalize(b, 0.9f);
    return b;
}
Buf genShot() {
    Buf b = make(1.6f);
    Rng r; LP lp(3000), lpt(700), lpr(500);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float crack = lp(r.n()) * std::exp(-t * 60.f);
        float thump = std::sin(TAU * (90 * std::exp(-t * 8) + 40) * t) * std::exp(-t * 14.f);
        float tail = lpr(r.n()) * std::exp(-t * 3.5f) * 0.6f;  // echo off the hills
        b[i] = crack * 1.2f + thump * 0.9f + lpt(tail);
    }
    normalize(b, 0.95f);
    return b;
}
Buf genThunder() {
    Buf b = make(6.f);
    Rng r; Brown br; LP lp(250), lp2(900);
    float rum[5];
    for (float& x : rum) x = 0.2f + r.u() * 2.5f;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float e = std::exp(-t * 0.7f) * std::min(1.f, t / 0.08f);
        for (float x : rum) e += 0.6f * std::exp(-std::abs(t - x) * 3.f);
        float crack = t < 0.4f ? lp2(r.n()) * std::exp(-t * 9.f) * 0.5f : 0.f;
        b[i] = lp(br(r.n())) * e + crack;
    }
    normalize(b, 0.95f);
    return b;
}
Buf genDig() {
    Buf b = make(0.35f);
    Rng r; LP lp(1600); HP hp(200);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float grain = r.u() < 0.15f ? r.n() : r.n() * 0.3f;
        b[i] = hp(lp(grain)) * env(t, 0.02f, 0.09f);
    }
    normalize(b, 0.7f);
    return b;
}
Buf tones(std::initializer_list<float> fr, float each, float decay, float amp = 0.6f) {
    Buf b = make(each * fr.size() + decay * 4);
    size_t k = 0;
    for (float f : fr) {
        size_t s0 = (size_t)(k++ * each * SR);
        for (size_t i = s0; i < b.size(); ++i) {
            float t = (float)(i - s0) / SR;
            b[i] += (std::sin(TAU * f * t) + 0.3f * std::sin(TAU * f * 2 * t)) * env(t, 0.004f, decay);
        }
    }
    normalize(b, amp);
    return b;
}
Buf genPhone() {
    Buf b = make(0.75f);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        bool on = t < 0.2f || (t > 0.32f && t < 0.52f);
        b[i] = on ? std::tanh(std::sin(TAU * 170 * t) * 3.f) * 0.5f * (0.6f + 0.4f * std::sin(TAU * 30 * t)) : 0.f;
    }
    LP lp(900);
    for (float& v : b) v = lp(v);
    normalize(b, 0.6f);
    return b;
}
Buf genImpact() {
    Buf b = make(2.2f);
    Rng r; Brown br; LP lp(500), lp2(3500);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        b[i] = lp(br(r.n())) * env(t, 0.005f, 0.5f) * 1.4f + lp2(r.n()) * env(t, 0.002f, 0.12f) * 0.7f +
               std::sin(TAU * 45 * t) * env(t, 0.005f, 0.25f) * 0.8f;
    }
    normalize(b, 0.95f);
    return b;
}
Buf genAlarm() {
    Buf b = make(0.6f);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float f = t < 0.25f ? 950.f : 720.f;
        b[i] = (t < 0.5f ? 1.f : 0.f) * (std::sin(TAU * f * t) > 0 ? 0.4f : -0.4f);
    }
    LP lp(3000);
    for (float& v : b) v = lp(v);
    normalize(b, 0.5f);
    return b;
}
Buf genSiren() {  // US-style wail: a square-ish tone sweeping up and down every 4 s
    Buf b = make(4.f);
    double ph = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float u = t < 2.f ? t / 2.f : (4.f - t) / 2.f;
        float f = 650.f + 850.f * u * u * (3.f - 2.f * u);
        ph += f / SR;
        float x = (float)std::sin(TAU * ph);
        b[i] = std::tanh(x * 1.4f) * 0.5f;  // softer edge than a pure square: less piercing
    }
    LP lp(2500);
    for (float& v : b) v = lp(v);
    normalize(b, 0.35f);
    return b;
}
Buf genBuzz() {  // mosquito swarm: several detuned whines with slow vibrato
    Buf b = make(3.f);
    double ph[4] = {0, 0, 0, 0};
    const float base[4] = {560.f, 611.f, 487.f, 655.f};
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR, v = 0;
        for (int k = 0; k < 4; ++k) {
            float f = base[k] * (1.f + 0.04f * std::sin(TAU * (0.67f * (k + 1)) * t / 3.f * 3.f));
            ph[k] += f / SR;
            float x = (float)std::sin(TAU * ph[k]);
            v += (x + 0.35f * (float)std::sin(TAU * ph[k] * 2.0)) * (0.6f + 0.4f * std::sin(TAU * (k + 1) / 3.f * t + k));
        }
        b[i] = v;
    }
    LP lp(2500);
    for (float& v : b) v = lp(v);
    seam(b, 0.4f);
    normalize(b, 0.4f);
    return b;
}
Buf genHiss() {  // snake: breathy hiss plus a fast rattle
    Buf b = make(1.1f);
    Rng r; HP hp(2500);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float e = std::min(1.f, t * 20.f) * std::min(1.f, (1.1f - t) * 4.f);
        float rattle = 0.5f + 0.5f * (std::sin(TAU * 38.f * t) > 0.3f ? 1.f : 0.f);
        b[i] = hp(r.n()) * e * rattle;
    }
    normalize(b, 0.55f);
    return b;
}
Buf genHorn() {  // two-tone car horn
    Buf b = make(0.45f);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float env = std::min(1.f, t * 60.f) * std::min(1.f, (0.45f - t) * 30.f);
        float x = std::sin(TAU * 415.f * t) + std::sin(TAU * 520.f * t);
        b[i] = std::tanh(x * 1.8f) * env * 0.5f;
    }
    LP lp(2500);
    for (float& v : b) v = lp(v);
    normalize(b, 0.55f);
    return b;
}
Buf genSting() {  // shark: low brass-like cluster swelling up, then a hit
    Buf b = make(3.f);
    Rng r; LP lp(900), lpn(300); Brown br;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float sw = std::min(1.f, t / 0.15f) * std::exp(-t * 0.9f);
        float x = 0;
        for (float f : {41.2f, 43.7f, 61.7f, 82.4f, 87.3f}) x += (std::fmod(f * t, 1.f) * 2 - 1);
        b[i] = lp(x) * sw * 0.5f + lpn(br(r.n())) * sw * 0.8f;
    }
    normalize(b, 1.f);
    return b;
}
Buf genBubble() {
    Buf b = make(0.15f);
    float ph = 0;
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        ph += TAU * (350 + 2500 * t) / SR;
        b[i] = std::sin(ph) * env(t, 0.003f, 0.04f);
    }
    normalize(b, 0.5f);
    return b;
}
Buf genHeart() {
    Buf b = make(0.6f);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        float a = std::sin(TAU * 48 * t) * env(t, 0.01f, 0.06f);
        float t2 = t - 0.22f;
        if (t2 > 0) a += std::sin(TAU * 42 * t2) * env(t2, 0.01f, 0.07f) * 0.75f;
        b[i] = a;
    }
    normalize(b, 0.9f);
    return b;
}
Buf genChop() {
    Buf b = make(0.4f);
    Rng r; LP lp(1200); BP bp(320, 4);
    for (size_t i = 0; i < b.size(); ++i) {
        float t = (float)i / SR;
        b[i] = lp(r.n()) * env(t, 0.002f, 0.03f) + bp(r.n()) * env(t, 0.002f, 0.12f) * 3.f;
    }
    normalize(b, 0.8f);
    return b;
}

// ---------------------------------------------------------------- playback
struct Voice {
    ma_audio_buffer buf;
    ma_sound snd;
    bool ok = false;
};
struct LoopState {
    Buf data;
    Voice v;
    float vol = 0, pitch = 1, wantVol = 0, wantPitch = 1;
    bool playing = false;
};
struct SfxState {
    std::vector<Buf> data;  // variations
    std::vector<std::unique_ptr<Voice>> voices;
    int next = 0;
};
struct Pending { Sfx s; float t, vol, pitch; };

ma_engine g_engine;
bool g_ok = false;
float g_master = 1.f;
LoopState g_loops[L_COUNT];
SfxState g_sfx[S_COUNT];
std::vector<Pending> g_pending;
Rng g_rng;

bool initVoice(Voice& v, const Buf& b, bool looping) {
    ma_audio_buffer_config c = ma_audio_buffer_config_init(ma_format_f32, 1, b.size(), b.data(), nullptr);
    if (ma_audio_buffer_init(&c, &v.buf) != MA_SUCCESS) return false;
    if (ma_sound_init_from_data_source(&g_engine, &v.buf, MA_SOUND_FLAG_NO_SPATIALIZATION, nullptr, &v.snd) != MA_SUCCESS) {
        ma_audio_buffer_uninit(&v.buf);
        return false;
    }
    ma_sound_set_looping(&v.snd, looping ? MA_TRUE : MA_FALSE);
    v.ok = true;
    return true;
}
}  // namespace

void init(bool muted) {
    ma_engine_config ec = ma_engine_config_init();
    if (ma_engine_init(&ec, &g_engine) != MA_SUCCESS) {
        logWarn("audio: no output device, running silent");
        return;
    }
    g_ok = true;
    g_master = muted ? 0.f : 1.f;
    ma_engine_set_volume(&g_engine, g_master);

    g_loops[L_OCEAN].data = genOcean();
    g_loops[L_RAIN].data = genRain();
    g_loops[L_WIND].data = genWind();
    g_loops[L_ENGINE].data = genEngine(30.f, 0.5f, 700.f);
    g_loops[L_PROP].data = genEngine(40.f, 0.25f, 1600.f);
    g_loops[L_OUTBOARD].data = genEngine(55.f, 0.6f, 2200.f);
    g_loops[L_UNDER].data = genUnder();
    g_loops[L_FIRE].data = genFire();
    g_loops[L_JUNGLE].data = genJungle();
    g_loops[L_DRONE].data = genDrone();
    g_loops[L_MUSIC].data = genMusic();
    g_loops[L_NIGHT].data = genNight();
    g_loops[L_SIREN].data = genSiren();
    g_loops[L_TRAFFIC].data = genEngine(24.f, 0.35f, 450.f);
    g_loops[L_BUZZ].data = genBuzz();
    for (auto& l : g_loops) {
        if (initVoice(l.v, l.data, true)) ma_sound_set_volume(&l.v.snd, 0.f);
    }
    auto sfx = [](Sfx s, std::vector<Buf> d, int voices) {
        g_sfx[s].data = std::move(d);
        for (int i = 0; i < voices; ++i) {
            auto v = std::make_unique<Voice>();
            initVoice(*v, g_sfx[s].data[i % g_sfx[s].data.size()], false);
            g_sfx[s].voices.push_back(std::move(v));
        }
    };
    sfx(S_STEP, {genStep(0), genStep(1), genStep(2), genStep(3)}, 8);
    sfx(S_SPLASH, {genSplash()}, 3);
    sfx(S_STEP_SAND, {genStepSand(0), genStepSand(1), genStepSand(2), genStepSand(3)}, 6);
    sfx(S_STEP_GRASS, {genStepGrass(0), genStepGrass(1), genStepGrass(2), genStepGrass(3)}, 6);
    sfx(S_STEP_HARD, {genStepHard(0), genStepHard(1), genStepHard(2), genStepHard(3)}, 6);
    sfx(S_STEP_WOOD, {genStepWood(0), genStepWood(1), genStepWood(2), genStepWood(3)}, 6);
    sfx(S_STEP_LEAF, {genStepLeaf(0), genStepLeaf(1), genStepLeaf(2), genStepLeaf(3)}, 6);
    sfx(S_SHOT, {genShot()}, 3);
    sfx(S_THUNDER, {genThunder()}, 3);
    sfx(S_DIG, {genDig()}, 3);
    sfx(S_PICKUP, {tones({660, 990}, 0.06f, 0.05f, 0.4f)}, 3);
    sfx(S_CASH, {tones({1318, 1760, 2093}, 0.05f, 0.12f, 0.35f)}, 2);
    sfx(S_BEEP, {tones({1500}, 0.05f, 0.025f, 0.35f)}, 4);
    sfx(S_PHONE, {genPhone()}, 2);
    sfx(S_IMPACT, {genImpact()}, 2);
    sfx(S_ALARM, {genAlarm()}, 2);
    sfx(S_STING, {genSting()}, 1);
    sfx(S_BUBBLE, {genBubble()}, 4);
    sfx(S_CLICK, {tones({2200}, 0.01f, 0.008f, 0.25f)}, 3);
    sfx(S_HEART, {genHeart()}, 2);
    sfx(S_CHOP, {genChop()}, 3);
    sfx(S_HORN, {genHorn()}, 2);
    sfx(S_HISS, {genHiss()}, 2);
    logInfo("audio: ready (%d loops, %d effects, all synthesised)", (int)L_COUNT, (int)S_COUNT);
}

void shutdown() {
    if (!g_ok) return;
    for (auto& l : g_loops)
        if (l.v.ok) ma_sound_uninit(&l.v.snd), ma_audio_buffer_uninit(&l.v.buf);
    for (auto& s : g_sfx)
        for (auto& v : s.voices)
            if (v->ok) ma_sound_uninit(&v->snd), ma_audio_buffer_uninit(&v->buf);
    ma_engine_uninit(&g_engine);
    g_ok = false;
}

bool ready() { return g_ok; }

void loop(Loop l, float volume, float pitch) {
    LoopState& s = g_loops[l];
    if (volume > s.wantVol) {
        s.wantVol = volume;
        s.wantPitch = pitch;
    }
}

void play(Sfx s, float volume, float pitch) {
    if (!g_ok || volume <= 0.001f) return;
    SfxState& st = g_sfx[s];
    if (st.voices.empty()) return;
    // pick a voice: for variations pick a random one, otherwise round-robin
    int idx = st.data.size() > 1 ? (int)(g_rng.u() * st.voices.size()) % (int)st.voices.size() : st.next++ % (int)st.voices.size();
    Voice& v = *st.voices[idx];
    if (!v.ok) return;
    ma_sound_stop(&v.snd);
    ma_sound_seek_to_pcm_frame(&v.snd, 0);
    ma_sound_set_volume(&v.snd, volume);
    ma_sound_set_pitch(&v.snd, pitch);
    ma_sound_start(&v.snd);
}

void playLater(Sfx s, float delay, float volume, float pitch) { g_pending.push_back({s, delay, volume, pitch}); }

void update(float dt) {
    if (!g_ok) return;
    for (size_t i = 0; i < g_pending.size();) {
        g_pending[i].t -= dt;
        if (g_pending[i].t <= 0) {
            play(g_pending[i].s, g_pending[i].vol, g_pending[i].pitch);
            g_pending.erase(g_pending.begin() + i);
        } else
            ++i;
    }
    for (auto& l : g_loops) {
        if (!l.v.ok) continue;
        float k = 1.f - std::exp(-(l.wantVol > l.vol ? 2.5f : 1.6f) * dt);
        l.vol += (l.wantVol - l.vol) * k;
        l.pitch += (l.wantPitch - l.pitch) * (1.f - std::exp(-5.f * dt));
        if (l.vol > 0.002f) {
            if (!l.playing) {
                ma_sound_start(&l.v.snd);
                l.playing = true;
            }
            ma_sound_set_volume(&l.v.snd, l.vol);
            ma_sound_set_pitch(&l.v.snd, std::max(0.05f, l.pitch));
        } else if (l.playing) {
            ma_sound_stop(&l.v.snd);
            l.playing = false;
        }
        l.wantVol = 0;
    }
}

void setMaster(float v) {
    g_master = std::clamp(v, 0.f, 1.f);
    if (g_ok) ma_engine_set_volume(&g_engine, g_master);
}
float master() { return g_master; }
}  // namespace audio
