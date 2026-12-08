#pragma once
#include <cstdint>

// Deterministic 2D noise library used by world generation (CPU side). Gradient (Perlin) noise,
// fBm, ridged multifractal (Musgrave), billow, cellular/Worley (F1, F2, cell id) and domain warping,
// in the spirit of FastNoise2's node graph (fBm -> domain warp -> ridged etc.).
namespace noise {
float perlin(float x, float y, int seed = 0);                   // ~[-1, 1]
float fbm(float x, float y, int oct, float lac = 2.f, float gain = 0.5f, int seed = 0);
float ridged(float x, float y, int oct, int seed = 0);          // [0, 1], sharp ridges
// Musgrave ridged multifractal: ridges sharpen at peaks, valleys stay smooth. ~[0, 1].
float ridgedMF(float x, float y, int oct, float lac = 2.03f, float gain = 2.1f, float offset = 1.f, int seed = 0);
float billow(float x, float y, int oct, int seed = 0);          // [0, 1], rounded "puffy" hills
// Cellular (Worley) noise on a jittered grid: F1 distance (cell units), optional F2 and the id of the nearest cell.
float cellular(float x, float y, int seed = 0, float* f2 = nullptr, uint32_t* id = nullptr, float jitter = 0.9f);
// Domain warp: offsets (x, y) by a vector fBm field of the given amplitude (in input units).
void warp(float& x, float& y, float amp, float freq, int oct = 3, int seed = 0);
// fBm sampled through a two-level domain warp (organic, flowing shapes).
float warpedFbm(float x, float y, int oct, float warpAmp, int seed = 0);
float hash01(int x, int y, int seed = 0);                       // [0, 1)
uint32_t hash(uint32_t a);
// Small fast RNG for placement.
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed * 2654435761u + 1013904223u) {}
    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float f() { return (next() & 0xFFFFFF) / 16777216.f; }
    float range(float a, float b) { return a + (b - a) * f(); }
    int irange(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }
};
}  // namespace noise
