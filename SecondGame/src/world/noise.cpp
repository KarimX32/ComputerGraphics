#include "world/noise.h"

#include <cmath>

namespace noise {

uint32_t hash(uint32_t a) {
    a = (a ^ 61) ^ (a >> 16);
    a = a + (a << 3);
    a = a ^ (a >> 4);
    a = a * 0x27d4eb2d;
    a = a ^ (a >> 15);
    return a;
}

static inline uint32_t h2(int x, int y, int seed) {
    return hash((uint32_t)x * 73856093u ^ (uint32_t)y * 19349663u ^ (uint32_t)seed * 83492791u);
}

float hash01(int x, int y, int seed) { return (h2(x, y, seed) & 0xFFFFFF) / 16777216.f; }

static inline float grad(int ix, int iy, float dx, float dy, int seed) {
    uint32_t h = h2(ix, iy, seed);
    float a = (h & 0xFFFF) / 65536.f * 6.2831853f;
    return std::cos(a) * dx + std::sin(a) * dy;
}

static inline float fade(float t) { return t * t * t * (t * (t * 6 - 15) + 10); }

float perlin(float x, float y, int seed) {
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float fx = x - ix, fy = y - iy;
    float a = grad(ix, iy, fx, fy, seed), b = grad(ix + 1, iy, fx - 1, fy, seed);
    float c = grad(ix, iy + 1, fx, fy - 1, seed), d = grad(ix + 1, iy + 1, fx - 1, fy - 1, seed);
    float u = fade(fx), v = fade(fy);
    return 1.41f * ((a + (b - a) * u) + ((c + (d - c) * u) - (a + (b - a) * u)) * v);
}

float fbm(float x, float y, int oct, float lac, float gain, int seed) {
    float sum = 0, amp = 1, norm = 0;
    for (int o = 0; o < oct; ++o) {
        sum += amp * perlin(x, y, seed + o * 17);
        norm += amp;
        amp *= gain;
        x *= lac;
        y *= lac;
    }
    return sum / norm;
}

float ridged(float x, float y, int oct, int seed) {
    float sum = 0, amp = 0.5f, w = 1, norm = 0;
    for (int o = 0; o < oct; ++o) {
        float n = 1 - std::abs(perlin(x, y, seed + o * 31));
        n *= n * w;
        w = n < 1 ? n : 1;
        sum += n * amp;
        norm += amp;
        amp *= 0.5f;
        x *= 2;
        y *= 2;
    }
    return sum / norm;
}

}  // namespace noise

namespace noise {

float ridgedMF(float x, float y, int oct, float lac, float gain, float offset, int seed) {
    // F. K. Musgrave's ridged multifractal: each octave is weighted by the previous signal,
    // so detail accumulates on the ridges and valleys stay smooth.
    float signal = offset - std::abs(perlin(x, y, seed));
    signal *= signal;
    float result = signal, weight = 1.f, freqAmp = 1.f, norm = 1.f;
    for (int o = 1; o < oct; ++o) {
        x *= lac;
        y *= lac;
        weight = signal * gain;
        if (weight > 1.f) weight = 1.f;
        if (weight < 0.f) weight = 0.f;
        signal = offset - std::abs(perlin(x, y, seed + o * 31));
        signal *= signal * weight;
        freqAmp *= 0.5f;  // spectral exponent H = 1
        result += signal * freqAmp;
        norm += freqAmp;
    }
    return result / norm;
}

float billow(float x, float y, int oct, int seed) {
    float sum = 0, amp = 1, norm = 0;
    for (int o = 0; o < oct; ++o) {
        sum += amp * std::abs(perlin(x, y, seed + o * 13));
        norm += amp;
        amp *= 0.5f;
        x *= 2.f;
        y *= 2.f;
    }
    return sum / norm;
}

float cellular(float x, float y, int seed, float* f2out, uint32_t* idOut, float jitter) {
    int ix = (int)std::floor(x), iy = (int)std::floor(y);
    float f1 = 1e9f, f2 = 1e9f;
    uint32_t best = 0;
    for (int dy = -1; dy <= 1; ++dy)
        for (int dx = -1; dx <= 1; ++dx) {
            int cx = ix + dx, cy = iy + dy;
            uint32_t h = h2(cx, cy, seed + 101);
            float px = cx + 0.5f + jitter * (((h & 0xFFFF) / 65535.f) - 0.5f);
            float py = cy + 0.5f + jitter * ((((h >> 16) & 0xFFFF) / 65535.f) - 0.5f);
            float d = std::sqrt((px - x) * (px - x) + (py - y) * (py - y));
            if (d < f1) {
                f2 = f1;
                f1 = d;
                best = h;
            } else if (d < f2) {
                f2 = d;
            }
        }
    if (f2out) *f2out = f2;
    if (idOut) *idOut = best;
    return f1;
}

void warp(float& x, float& y, float amp, float freq, int oct, int seed) {
    float wx = fbm(x * freq, y * freq, oct, 2.f, 0.5f, seed + 501);
    float wy = fbm(x * freq + 5.2f, y * freq + 1.3f, oct, 2.f, 0.5f, seed + 777);
    x += wx * amp;
    y += wy * amp;
}

float warpedFbm(float x, float y, int oct, float warpAmp, int seed) {
    // q = fbm(p); r = fbm(p + q); f = fbm(p + r)  (Inigo Quilez' two-level warp)
    float qx = fbm(x, y, 3, 2.f, 0.5f, seed + 1), qy = fbm(x + 5.2f, y + 1.3f, 3, 2.f, 0.5f, seed + 2);
    float rx = fbm(x + warpAmp * qx + 1.7f, y + warpAmp * qy + 9.2f, 3, 2.f, 0.5f, seed + 3);
    float ry = fbm(x + warpAmp * qx + 8.3f, y + warpAmp * qy + 2.8f, 3, 2.f, 0.5f, seed + 4);
    return fbm(x + warpAmp * rx, y + warpAmp * ry, oct, 2.f, 0.5f, seed);
}

}  // namespace noise
