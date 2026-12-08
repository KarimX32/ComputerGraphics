#include "actors/humanoid.h"
#include "gfx/model.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <glm/gtc/matrix_transform.hpp>

using glm::quat;
using glm::vec2;
using glm::vec3;
using glm::vec4;

const int kBoneParent[B_COUNT] = {-1,     B_HIPS,  B_SPINE, B_CHEST, B_NECK,  B_CHEST, B_RUARM, B_RFARM, B_CHEST,
                                  B_LUARM, B_LFARM, B_HIPS,  B_RTHIGH, B_RSHIN, B_HIPS,  B_LTHIGH, B_LSHIN};

namespace palette {
glm::vec3 skin(int i) {
    static const vec3 c[kSkin] = {{0.93f, 0.78f, 0.67f}, {0.87f, 0.68f, 0.55f}, {0.76f, 0.57f, 0.42f},
                                  {0.6f, 0.42f, 0.3f},   {0.45f, 0.3f, 0.2f},   {0.3f, 0.2f, 0.14f}};
    return c[std::clamp(i, 0, kSkin - 1)] * vec3(0.85f, 0.8f, 0.78f);
}
glm::vec3 hair(int i) {
    static const vec3 c[kHair] = {{0.03f, 0.025f, 0.02f}, {0.12f, 0.07f, 0.04f}, {0.28f, 0.17f, 0.09f},
                                  {0.75f, 0.6f, 0.35f},   {0.45f, 0.15f, 0.06f}, {0.55f, 0.55f, 0.55f}};
    return c[std::clamp(i, 0, kHair - 1)];
}
glm::vec3 cloth(int i) {
    static const vec3 c[kCloth] = {{0.85f, 0.85f, 0.82f}, {0.08f, 0.08f, 0.09f}, {0.12f, 0.2f, 0.42f}, {0.55f, 0.1f, 0.08f},
                                   {0.18f, 0.32f, 0.18f}, {0.85f, 0.55f, 0.15f}, {0.2f, 0.45f, 0.65f}, {0.4f, 0.3f, 0.22f},
                                   {0.6f, 0.6f, 0.62f},   {0.7f, 0.35f, 0.45f},  {0.28f, 0.3f, 0.2f},  {0.15f, 0.22f, 0.3f}};
    return c[std::clamp(i, 0, kCloth - 1)];
}
}  // namespace palette

namespace {

constexpr float PI = 3.14159265f, TAU = 6.2831853f;

quat qx(float a) { return glm::angleAxis(a, vec3(1, 0, 0)); }
quat qy(float a) { return glm::angleAxis(a, vec3(0, 1, 0)); }
quat qz(float a) { return glm::angleAxis(a, vec3(0, 0, 1)); }
float sstep(float a, float b, float x) {
    float t = std::clamp((x - a) / (b - a), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
float ease(float t) { return sstep(0, 1, t); }

// ---- skinned mesh builder ----
struct Builder {
    std::vector<SkinVertex> v;
    std::vector<uint32_t> i;
    uint32_t add(vec3 p, vec2 uv, int j0, int j1, float w0) {
        SkinVertex s{};
        s.pos = p;
        s.uv = uv;
        s.joints[0] = (uint8_t)j0;
        s.joints[1] = (uint8_t)j1;
        s.joints[2] = s.joints[3] = 0;
        s.weights = vec4(w0, 1.f - w0, 0, 0);
        if (j0 == j1) s.weights = vec4(1, 0, 0, 0);
        v.push_back(s);
        return (uint32_t)v.size() - 1;
    }
    void finish() {
        for (auto& s : v) s.nrm = vec3(0);
        for (size_t k = 0; k + 2 < i.size(); k += 3) {
            vec3 a = v[i[k]].pos, b = v[i[k + 1]].pos, c = v[i[k + 2]].pos;
            vec3 n = glm::cross(b - a, c - a);
            v[i[k]].nrm += n;
            v[i[k + 1]].nrm += n;
            v[i[k + 2]].nrm += n;
        }
        for (auto& s : v) {
            s.nrm = glm::length(s.nrm) > 1e-12f ? glm::normalize(s.nrm) : vec3(0, 1, 0);
            vec3 t = glm::cross(s.nrm, vec3(0, 1, 0));
            if (glm::length(t) < 1e-3f) t = glm::cross(s.nrm, vec3(1, 0, 0));
            s.tan = vec4(glm::normalize(t), 1);
        }
    }
    void append(const Builder& o) {
        uint32_t base = (uint32_t)v.size();
        v.insert(v.end(), o.v.begin(), o.v.end());
        for (uint32_t k : o.i) i.push_back(base + k);
    }
};

struct Ring {
    vec3 c;
    float rx, rz;
    int j0, j1;
    float w0;
};

// Lofts rings into a tube (outward winding), optional pole caps.
void tube(Builder& b, const std::vector<Ring>& R, int seg, bool capS, bool capE,
          const std::function<bool(vec3)>& keep = nullptr) {
    Builder t;
    vec3 d = glm::normalize(R.back().c - R.front().c);
    vec3 ref = std::abs(d.y) > 0.7f ? vec3(0, 0, 1) : vec3(0, 1, 0);
    vec3 u = glm::normalize(glm::cross(d, ref)), w = glm::cross(u, d);
    float len = 0;
    std::vector<uint32_t> start(R.size());
    for (size_t k = 0; k < R.size(); ++k) {
        if (k) len += glm::length(R[k].c - R[k - 1].c);
        start[k] = (uint32_t)t.v.size();
        for (int j = 0; j <= seg; ++j) {
            float a = TAU * j / seg;
            vec3 p = R[k].c + u * (std::cos(a) * R[k].rx) + w * (std::sin(a) * R[k].rz);
            t.add(p, vec2((float)j / seg, len * 3.f), R[k].j0, R[k].j1, R[k].w0);
        }
    }
    // weld the seam (j = seg duplicates j = 0) for smooth normals: reuse j=0 index
    auto idx = [&](size_t k, int j) { return start[k] + (uint32_t)(j % seg); };
    for (size_t k = 0; k + 1 < R.size(); ++k)
        for (int j = 0; j < seg; ++j) {
            uint32_t a = idx(k, j), bb = idx(k + 1, j), c = idx(k, j + 1), dd = idx(k + 1, j + 1);
            t.i.insert(t.i.end(), {a, bb, c, bb, dd, c});
        }
    if (capS) {
        const Ring& r = R.front();
        uint32_t ci = t.add(r.c - d * std::min(r.rx, r.rz) * 0.3f, vec2(0.5f, 0), r.j0, r.j1, r.w0);
        for (int j = 0; j < seg; ++j) t.i.insert(t.i.end(), {ci, idx(0, j), idx(0, j + 1)});
    }
    if (capE) {
        const Ring& r = R.back();
        size_t L = R.size() - 1;
        uint32_t ci = t.add(r.c + d * std::min(r.rx, r.rz) * 0.3f, vec2(0.5f, 1), r.j0, r.j1, r.w0);
        for (int j = 0; j < seg; ++j) t.i.insert(t.i.end(), {ci, idx(L, j + 1), idx(L, j)});
    }
    if (keep) {
        std::vector<uint32_t> kept;
        for (size_t k = 0; k + 2 < t.i.size(); k += 3)
            if (keep(t.v[t.i[k]].pos) && keep(t.v[t.i[k + 1]].pos) && keep(t.v[t.i[k + 2]].pos))
                kept.insert(kept.end(), {t.i[k], t.i[k + 1], t.i[k + 2]});
        t.i = kept;
    }
    b.append(t);
}

void ellipsoid(Builder& b, vec3 c, vec3 r, int j0, int j1, float w0, int seg = 12,
               const std::function<bool(vec3)>& keep = nullptr) {
    std::vector<Ring> R;
    int rings = seg / 2 + 1;
    for (int k = 0; k <= rings; ++k) {
        float phi = -PI * 0.5f + PI * (k + 0.0f) / rings;
        phi = std::clamp(phi, -PI * 0.5f + 0.06f, PI * 0.5f - 0.06f);
        R.push_back({c + vec3(0, r.y * std::sin(phi), 0), r.x * std::cos(phi), r.z * std::cos(phi), j0, j1, w0});
    }
    tube(b, R, seg, true, true, keep);
}

// Ring along a segment a->b at parameter t.
Ring seg(vec3 a, vec3 b, float t, float rx, float rz, int j0, int j1, float w0, vec3 off = vec3(0)) {
    return {a + (b - a) * t + off, rx, rz, j0, j1, w0};
}

}  // namespace

// =============================================================================================
void Humanoid::build(const Appearance& a) {
    look_ = a;
    const bool F = a.female;
    const float s = a.height * (F ? 0.94f : 1.f);
    const float g = a.build * (F ? 0.94f : 1.f);
    auto P = [&](float x, float y, float z) { return vec3(x, y, z) * s; };

    float shX = F ? 0.168f : 0.19f, hipX = F ? 0.103f : 0.095f;
    bind_[B_HIPS] = P(0, 0.98f, 0);
    bind_[B_SPINE] = P(0, 1.1f, 0);
    bind_[B_CHEST] = P(0, 1.3f, 0);
    bind_[B_NECK] = P(0, 1.49f, 0);
    bind_[B_HEAD] = P(0, 1.58f, 0);
    for (int side = 0; side < 2; ++side) {
        float sx = side == 0 ? 1.f : -1.f;
        int ua = side == 0 ? B_RUARM : B_LUARM;
        int th = side == 0 ? B_RTHIGH : B_LTHIGH;
        bind_[ua] = P(sx * shX, 1.45f, 0);
        bind_[ua + 1] = P(sx * (shX + 0.025f), 1.175f, 0.005f);
        bind_[ua + 2] = P(sx * (shX + 0.045f), 0.93f, 0);
        bind_[th] = P(sx * hipX, 0.93f, 0);
        bind_[th + 1] = P(sx * 0.1f, 0.51f, 0);
        bind_[th + 2] = P(sx * 0.1f, 0.09f, 0.02f);
    }

    Builder B[S_COUNT];
    const int SEG = 16;
    bool longSleeve = a.outfit == Outfit::Wetsuit || a.outfit == Outfit::Hunting || a.outfit == Outfit::Pilot;
    bool shorts = a.outfit == Outfit::Shorts;
    int armSkinSlot = longSleeve ? S_TOP : S_SKIN;
    int shinSlot = shorts ? S_SKIN : S_BOTTOM;

    // ---- pelvis (bottom) ----
    {
        float hx = F ? 0.185f : 0.165f;
        std::vector<Ring> R = {
            {P(0, 0.865f, 0.012f), 0.12f * s * g, 0.082f * s * g, B_HIPS, B_HIPS, 1},
            {P(0, 0.925f, 0.008f), hx * s * g, 0.108f * s * g, B_HIPS, B_HIPS, 1},
            {P(0, 1.0f, 0), (hx - 0.01f) * s * g, 0.108f * s * g, B_HIPS, B_SPINE, 0.8f},
            {P(0, 1.06f, 0), (F ? 0.132f : 0.15f) * s * g, 0.102f * s * g, B_HIPS, B_SPINE, 0.5f},
        };
        tube(B[S_BOTTOM], R, SEG, true, false);
        // belt line
        if (a.outfit == Outfit::Casual || a.outfit == Outfit::Shorts || a.outfit == Outfit::Hunting) {
            std::vector<Ring> belt = {
                {P(0, 1.0f, 0), (hx - 0.004f) * s * g, 0.113f * s * g, B_HIPS, B_SPINE, 0.8f},
                {P(0, 1.025f, 0), (hx - 0.008f) * s * g, 0.111f * s * g, B_HIPS, B_SPINE, 0.7f},
            };
            tube(B[S_DARK], belt, SEG, false, false);
        }
    }
    // ---- torso (top) ----
    {
        float sh = F ? 0.162f : 0.19f, wa = F ? 0.135f : 0.153f;
        std::vector<Ring> R = {
            {P(0, 1.03f, 0), (wa + 0.006f) * s * g, 0.107f * s * g, B_HIPS, B_SPINE, 0.4f},
            {P(0, 1.14f, 0), (wa + 0.002f) * s * g, 0.106f * s * g, B_SPINE, B_SPINE, 1},
            {P(0, 1.24f, -0.003f), (wa + 0.015f) * s * g, 0.113f * s * g, B_SPINE, B_CHEST, 0.5f},
            {P(0, 1.34f, -0.005f), (sh - 0.01f) * s * g, 0.12f * s * g, B_CHEST, B_CHEST, 1},
            {P(0, 1.415f, 0), (sh + 0.012f) * s * g, 0.112f * s * g, B_CHEST, B_CHEST, 1},
            {P(0, 1.47f, 0.005f), (sh - 0.045f) * s * g, 0.088f * s * g, B_CHEST, B_CHEST, 1},
            {P(0, 1.505f, 0.008f), 0.066f * s, 0.06f * s, B_CHEST, B_NECK, 0.5f},
        };
        tube(B[S_TOP], R, SEG, false, true);
        if (F) {
            for (int sx = -1; sx <= 1; sx += 2)
                ellipsoid(B[S_TOP], P(sx * 0.058f, 1.33f, -0.075f), vec3(0.068f, 0.062f, 0.055f) * s * g, B_CHEST, B_CHEST, 1);
        }
    }
    // ---- neck + head (skin) ----
    {
        std::vector<Ring> N = {
            {P(0, 1.45f, 0.01f), 0.054f * s, 0.054f * s, B_CHEST, B_NECK, 0.5f},
            {P(0, 1.53f, 0.008f), 0.05f * s, 0.05f * s, B_NECK, B_NECK, 1},
            {P(0, 1.6f, 0.012f), 0.049f * s, 0.05f * s, B_NECK, B_HEAD, 0.3f},
        };
        tube(B[S_SKIN], N, SEG, false, false);
        float hw = F ? 0.95f : 1.f;
        std::vector<Ring> H = {
            {P(0, 1.565f, -0.012f), 0.048f * s * hw, 0.052f * s, B_NECK, B_HEAD, 0.3f},
            {P(0, 1.595f, -0.022f), 0.072f * s * hw, 0.082f * s, B_HEAD, B_HEAD, 1},
            {P(0, 1.635f, -0.01f), 0.083f * s * hw, 0.095f * s, B_HEAD, B_HEAD, 1},
            {P(0, 1.68f, 0.0f), 0.09f * s * hw, 0.104f * s, B_HEAD, B_HEAD, 1},
            {P(0, 1.73f, 0.006f), 0.088f * s * hw, 0.102f * s, B_HEAD, B_HEAD, 1},
            {P(0, 1.77f, 0.01f), 0.074f * s * hw, 0.088f * s, B_HEAD, B_HEAD, 1},
            {P(0, 1.8f, 0.012f), 0.045f * s * hw, 0.055f * s, B_HEAD, B_HEAD, 1},
        };
        tube(B[S_SKIN], H, SEG, true, true);
        // nose, ears
        std::vector<Ring> nose = {
            {P(0, 1.69f, -0.092f), 0.01f * s, 0.008f * s, B_HEAD, B_HEAD, 1},
            {P(0, 1.665f, -0.108f), 0.014f * s, 0.012f * s, B_HEAD, B_HEAD, 1},
            {P(0, 1.65f, -0.112f), 0.016f * s, 0.01f * s, B_HEAD, B_HEAD, 1},
        };
        tube(B[S_SKIN], nose, 8, false, true);
        for (int sx = -1; sx <= 1; sx += 2) {
            ellipsoid(B[S_SKIN], P(sx * 0.09f * hw, 1.675f, 0.008f), vec3(0.012f, 0.03f, 0.02f) * s, B_HEAD, B_HEAD, 1, 8);
            // eyes: white + iris, brows
            ellipsoid(B[S_EYE], P(sx * 0.033f, 1.692f, -0.089f), vec3(0.0125f) * s, B_HEAD, B_HEAD, 1, 10);
            ellipsoid(B[S_DARK], P(sx * 0.033f, 1.692f, -0.0995f), vec3(0.0072f, 0.0072f, 0.004f) * s, B_HEAD, B_HEAD, 1, 8);
            ellipsoid(B[S_HAIR], P(sx * 0.035f, 1.714f, -0.097f), vec3(0.021f, 0.0045f, 0.007f) * s, B_HEAD, B_HEAD, 1, 8);
        }
        // lips
        ellipsoid(B[S_DARK], P(0, 1.623f, -0.093f), vec3(0.021f, 0.0045f, 0.007f) * s, B_HEAD, B_HEAD, 1, 8);
    }
    // ---- hair ----
    if (a.hairStyle != 0) {
        float grow = a.hairStyle == 2 ? 1.025f : 1.09f;
        vec3 hc = P(0, 1.69f, 0.008f);
        vec3 hr = vec3(0.092f, 0.118f, 0.106f) * s * grow;
        float front = a.hairStyle == 2 ? 1.745f : 1.735f;
        auto keep = [&](vec3 p) {
            float z = p.z / s, y = p.y / s;
            float cut = 1.70f + (-z) * 0.45f;
            if (z < -0.05f) cut = std::max(cut, front);
            if (a.hairStyle == 3 && z > -0.02f) cut -= 0.05f;
            return y > cut;
        };
        ellipsoid(B[S_HAIR], hc, hr, B_HEAD, B_HEAD, 1, 18, keep);
        if (a.hairStyle == 1 && !F) {
            // a little volume on top
            ellipsoid(B[S_HAIR], P(0, 1.765f, -0.01f), vec3(0.085f, 0.05f, 0.095f) * s, B_HEAD, B_HEAD, 1, 14);
        }
        if (a.hairStyle == 3) {
            std::vector<Ring> R = {
                {P(0, 1.72f, 0.03f), 0.1f * s, 0.085f * s, B_HEAD, B_HEAD, 1},
                {P(0, 1.62f, 0.06f), 0.108f * s, 0.06f * s, B_HEAD, B_NECK, 0.7f},
                {P(0, 1.5f, 0.08f), 0.11f * s, 0.035f * s, B_NECK, B_CHEST, 0.4f},
                {P(0, 1.4f, 0.09f), 0.09f * s, 0.022f * s, B_CHEST, B_CHEST, 1},
            };
            tube(B[S_HAIR], R, SEG, false, true);
        } else if (a.hairStyle == 4) {
            std::vector<Ring> R = {
                {P(0, 1.73f, 0.095f), 0.03f * s, 0.03f * s, B_HEAD, B_HEAD, 1},
                {P(0, 1.64f, 0.135f), 0.026f * s, 0.026f * s, B_HEAD, B_HEAD, 1},
                {P(0, 1.52f, 0.13f), 0.016f * s, 0.016f * s, B_HEAD, B_NECK, 0.5f},
            };
            tube(B[S_HAIR], R, 10, true, true);
        } else if (a.hairStyle == 5) {
            ellipsoid(B[S_HAIR], P(0, 1.775f, 0.085f), vec3(0.046f) * s, B_HEAD, B_HEAD, 1, 12);
        }
    }
    // ---- arms ----
    for (int side = 0; side < 2; ++side) {
        int ua = side == 0 ? B_RUARM : B_LUARM, fa = ua + 1, hd = ua + 2;
        vec3 S = bind_[ua], E = bind_[fa], W = bind_[hd];
        float sx = side == 0 ? 1.f : -1.f;
        float ar = (F ? 0.88f : 1.f) * s * g;
        ellipsoid(B[S_TOP], S + vec3(sx * -0.012f, -0.028f, 0) * s, vec3(0.056f, 0.05f, 0.058f) * ar, B_CHEST, ua, 0.35f);
        if (longSleeve) {
            std::vector<Ring> R = {seg(S, E, 0.f, 0.058f * ar, 0.058f * ar, B_CHEST, ua, 0.5f),
                                   seg(S, E, 0.25f, 0.054f * ar, 0.055f * ar, ua, ua, 1),
                                   seg(S, E, 0.6f, 0.048f * ar, 0.05f * ar, ua, ua, 1),
                                   seg(S, E, 1.f, 0.043f * ar, 0.044f * ar, ua, fa, 0.5f),
                                   seg(E, W, 0.3f, 0.044f * ar, 0.046f * ar, fa, fa, 1),
                                   seg(E, W, 0.8f, 0.036f * ar, 0.037f * ar, fa, fa, 1),
                                   seg(E, W, 0.97f, 0.034f * ar, 0.035f * ar, fa, hd, 0.7f)};
            tube(B[S_TOP], R, SEG, false, true);
        } else {
            std::vector<Ring> sleeve = {seg(S, E, 0.f, 0.062f * ar, 0.062f * ar, B_CHEST, ua, 0.5f),
                                        seg(S, E, 0.3f, 0.058f * ar, 0.06f * ar, ua, ua, 1),
                                        seg(S, E, 0.5f, 0.056f * ar, 0.058f * ar, ua, ua, 1)};
            tube(B[S_TOP], sleeve, SEG, false, false);
            std::vector<Ring> R = {seg(S, E, 0.35f, 0.049f * ar, 0.05f * ar, ua, ua, 1),
                                   seg(S, E, 0.7f, 0.044f * ar, 0.046f * ar, ua, ua, 1),
                                   seg(S, E, 1.f, 0.039f * ar, 0.04f * ar, ua, fa, 0.5f),
                                   seg(E, W, 0.3f, 0.04f * ar, 0.042f * ar, fa, fa, 1),
                                   seg(E, W, 0.8f, 0.031f * ar, 0.033f * ar, fa, fa, 1),
                                   seg(E, W, 1.f, 0.028f * ar, 0.03f * ar, fa, hd, 0.6f)};
            tube(B[armSkinSlot], R, SEG, false, false);
        }
        // hand: flattened (palm faces the body), thumb
        vec3 H = W + vec3(sx * 0.008f, -0.17f, -0.005f) * s;
        float hs = (F ? 0.9f : 1.f) * s;
        std::vector<Ring> hand = {seg(W, H, 0.f, 0.021f * hs, 0.03f * hs, fa, hd, 0.3f),
                                  seg(W, H, 0.35f, 0.018f * hs, 0.043f * hs, hd, hd, 1),
                                  seg(W, H, 0.7f, 0.014f * hs, 0.04f * hs, hd, hd, 1),
                                  seg(W, H, 1.f, 0.009f * hs, 0.026f * hs, hd, hd, 1)};
        tube(B[S_SKIN], hand, 12, true, true);
        std::vector<Ring> thumb = {{W + vec3(sx * -0.005f, -0.035f, -0.025f) * s, 0.011f * hs, 0.011f * hs, hd, hd, 1},
                                   {W + vec3(sx * -0.012f, -0.08f, -0.045f) * s, 0.009f * hs, 0.009f * hs, hd, hd, 1}};
        tube(B[S_SKIN], thumb, 8, false, true);
    }
    // ---- legs ----
    for (int side = 0; side < 2; ++side) {
        int th = side == 0 ? B_RTHIGH : B_LTHIGH, sh = th + 1, ft = th + 2;
        vec3 Hp = bind_[th] + vec3(0, 0.03f, 0) * s, K = bind_[sh], A = bind_[ft];
        float lr = (F ? 0.97f : 1.f) * s * g;
        if (shorts) {
            std::vector<Ring> R = {seg(Hp, K, 0.f, 0.096f * lr, 0.1f * lr, B_HIPS, th, 0.5f),
                                   seg(Hp, K, 0.4f, 0.088f * lr, 0.092f * lr, th, th, 1),
                                   seg(Hp, K, 0.7f, 0.08f * lr, 0.082f * lr, th, th, 1)};
            tube(B[S_BOTTOM], R, SEG, false, false);
            std::vector<Ring> L = {seg(Hp, K, 0.6f, 0.068f * lr, 0.07f * lr, th, th, 1),
                                   seg(Hp, K, 1.f, 0.051f * lr, 0.053f * lr, th, sh, 0.5f)};
            tube(B[S_SKIN], L, SEG, false, false);
        } else {
            std::vector<Ring> R = {seg(Hp, K, 0.f, 0.094f * lr, 0.098f * lr, B_HIPS, th, 0.5f),
                                   seg(Hp, K, 0.3f, 0.087f * lr, 0.09f * lr, th, th, 1),
                                   seg(Hp, K, 0.7f, 0.072f * lr, 0.075f * lr, th, th, 1),
                                   seg(Hp, K, 1.f, 0.058f * lr, 0.06f * lr, th, sh, 0.5f)};
            tube(B[S_BOTTOM], R, SEG, false, false);
        }
        float hem = shinSlot == S_BOTTOM ? 1.12f : 1.f;
        std::vector<Ring> S = {seg(K, A, 0.f, 0.053f * lr, 0.055f * lr, th, sh, 0.5f),
                               seg(K, A, 0.3f, 0.055f * lr, 0.06f * lr, sh, sh, 1, vec3(0, 0, 0.008f) * s),
                               seg(K, A, 0.75f, 0.042f * lr * hem, 0.044f * lr * hem, sh, sh, 1),
                               seg(K, A, 0.93f, 0.038f * lr * hem, 0.04f * lr * hem, sh, ft, 0.6f)};
        tube(B[shinSlot], S, SEG, false, false);
        // shoe
        float x = A.x;
        float fs = (F ? 0.92f : 1.f) * s;
        std::vector<Ring> shoe = {
            {vec3(x, 0.1f * s, 0.07f * s), 0.041f * fs, 0.045f * fs, sh, ft, 0.2f},
            {vec3(x, 0.065f * s, 0.035f * fs), 0.047f * fs, 0.062f * fs, ft, ft, 1},
            {vec3(x, 0.05f * s, -0.06f * fs), 0.05f * fs, 0.048f * fs, ft, ft, 1},
            {vec3(x, 0.04f * s, -0.14f * fs), 0.044f * fs, 0.036f * fs, ft, ft, 1},
            {vec3(x, 0.034f * s, -0.175f * fs), 0.03f * fs, 0.026f * fs, ft, ft, 1},
        };
        tube(B[S_SHOES], shoe, 14, true, true);
        // ankle cuff into the shoe
        std::vector<Ring> cuff = {seg(K, A, 0.85f, 0.041f * lr, 0.043f * lr, sh, sh, 1),
                                  {A + vec3(0, -0.01f, 0.01f) * s, 0.044f * fs, 0.048f * fs, sh, ft, 0.3f}};
        tube(B[shinSlot == S_SKIN ? S_SKIN : S_BOTTOM], cuff, SEG, false, false);
    }

    for (int k = 0; k < S_COUNT; ++k) {
        mesh_[k].release();
        if (B[k].i.empty()) continue;
        B[k].finish();
        mesh_[k].upload(VertexKind::Skinned, B[k].v.data(), B[k].v.size() * sizeof(SkinVertex), B[k].v.size(),
                        B[k].i.data(), B[k].i.size());
    }
    // tints
    tint[S_SKIN] = palette::skin(a.skinTone);
    tint[S_HAIR] = palette::hair(a.hairColor);
    tint[S_EYE] = vec3(0.92f);
    tint[S_DARK] = vec3(0.12f, 0.06f, 0.05f);
    switch (a.outfit) {
        case Outfit::Wetsuit:
            tint[S_TOP] = vec3(0.03f, 0.035f, 0.04f);
            tint[S_BOTTOM] = vec3(0.03f, 0.035f, 0.04f);
            tint[S_SHOES] = vec3(0.02f);
            break;
        case Outfit::Hunting:
            tint[S_TOP] = vec3(0.24f, 0.26f, 0.16f);
            tint[S_BOTTOM] = vec3(0.3f, 0.26f, 0.18f);
            tint[S_SHOES] = vec3(0.22f, 0.14f, 0.08f);
            break;
        case Outfit::Pilot:
            tint[S_TOP] = vec3(0.3f, 0.2f, 0.12f);
            tint[S_BOTTOM] = vec3(0.12f, 0.14f, 0.2f);
            tint[S_SHOES] = vec3(0.1f);
            break;
        default:
            tint[S_TOP] = palette::cloth(a.topColor);
            tint[S_BOTTOM] = a.outfit == Outfit::Shorts ? palette::cloth(a.bottomColor) : vec3(0.1f, 0.15f, 0.28f) * (0.6f + 0.4f * (a.bottomColor % 3));
            tint[S_SHOES] = a.topColor % 2 ? vec3(0.9f) : vec3(0.12f);
    }
    if (a.outfit == Outfit::Casual && a.bottomColor >= 3) tint[S_BOTTOM] = palette::cloth(a.bottomColor);
    Pose p = poseFor(Anim::Locomotion, 0, 0);
    ground(p);
    computeGlobals(p, global_);
    for (int b = 0; b < B_COUNT; ++b) skin_[b] = global_[b] * glm::translate(glm::mat4(1), -bind_[b]);
}

// =============================================================================================
void Humanoid::computeGlobals(const Pose& p, glm::mat4* out) const {
    for (int b = 0; b < B_COUNT; ++b) {
        if (b == B_HIPS) {
            out[b] = glm::translate(glm::mat4(1), bind_[b] + p.rootOffset) * glm::mat4_cast(p.rootRot) * glm::mat4_cast(p.rot[b]);
        } else {
            int pa = kBoneParent[b];
            out[b] = out[pa] * glm::translate(glm::mat4(1), bind_[b] - bind_[pa]) * glm::mat4_cast(p.rot[b]);
        }
    }
}

void Humanoid::ground(Pose& p) const {
    if (!p.grounded) return;
    glm::mat4 g[B_COUNT];
    Pose q = p;
    q.rootOffset = vec3(0);
    computeGlobals(q, g);
    float ankleR = g[B_RFOOT][3].y, ankleL = g[B_LFOOT][3].y;
    p.rootOffset.y += bind_[B_RFOOT].y - std::min(ankleR, ankleL);
}

glm::vec3 Humanoid::boneLocal(int b, const glm::vec3& p) const { return glm::vec3(global_[b] * glm::vec4(p, 1)); }

void Humanoid::play(Anim a, float fade) {
    if (a == base_) return;
    prevBase_ = base_;
    prevBaseT_ = baseT_;
    base_ = a;
    baseT_ = 0;
    baseFade_ = fade > 0 ? 0 : 1;
    baseFadeLen_ = std::max(fade, 1e-3f);
}

void Humanoid::playUpper(Anim a, float fade) {
    if (a == upper_) return;
    prevUpper_ = upper_;
    prevUpperT_ = upperT_;
    upper_ = a;
    upperT_ = 0;
    upperFade_ = fade > 0 ? 0 : 1;
    upperFadeLen_ = std::max(fade, 1e-3f);
}

// ---------------------------------------------------------------------------------------------
// Pose library. Conventions: +X rotation swings a hanging limb forward (character faces -Z),
// negative X bends knees back / leans the torso forward; +Z raises the right arm sideways
// (-Z for the left arm); +X on the head tilts it back (looks up).
Pose Humanoid::poseFor(Anim a, float t, float phase) const {
    Pose p;
    auto arms = [&](float fwdR, float sideR, float elbowR, float fwdL, float sideL, float elbowL) {
        p.rot[B_RUARM] = qz(sideR) * qx(fwdR);
        p.rot[B_RFARM] = qx(elbowR);
        p.rot[B_LUARM] = qz(-sideL) * qx(fwdL);
        p.rot[B_LFARM] = qx(elbowL);
    };
    auto legs = [&](float thR, float knR, float thL, float knL) {
        p.rot[B_RTHIGH] = qx(thR);
        p.rot[B_RSHIN] = qx(knR);
        p.rot[B_RFOOT] = qx(-(thR + knR) * 0.85f);
        p.rot[B_LTHIGH] = qx(thL);
        p.rot[B_LSHIN] = qx(knL);
        p.rot[B_LFOOT] = qx(-(thL + knL) * 0.85f);
    };
    const float sp = speed;
    switch (a) {
        case Anim::None:
        case Anim::Locomotion: {
            float ww = sstep(0.1f, 1.3f, sp), wr = sstep(2.4f, 4.8f, sp);
            float s = std::sin(TAU * phase), c = std::cos(TAU * phase);
            float A = 0.42f * ww + 0.36f * wr;
            float K = 0.62f * ww + 0.95f * wr;
            float lean = 0.14f * wr;
            legs(A * s + lean * 0.8f, -(0.06f + K * std::pow(std::max(0.f, c), 1.3f)) - 0.12f * wr,
                 -A * s + lean * 0.8f, -(0.06f + K * std::pow(std::max(0.f, -c), 1.3f)) - 0.12f * wr);
            float arm = 0.3f * ww + 0.42f * wr;
            float idle = 1.f - ww;
            float br = std::sin(t * 1.7f) * 0.025f * idle;
            arms(-arm * s, 0.07f + 0.02f * idle, 0.15f + 0.25f * ww + 1.05f * wr + 0.12f * std::max(0.f, -s),
                 arm * s, 0.07f + 0.02f * idle, 0.15f + 0.25f * ww + 1.05f * wr + 0.12f * std::max(0.f, s));
            p.rot[B_RHAND] = qz(-0.1f);
            p.rot[B_LHAND] = qz(0.1f);
            p.rot[B_HIPS] = qy(0.09f * s * ww);
            p.rot[B_SPINE] = qx(-lean) * qy(-0.05f * s * ww);
            p.rot[B_CHEST] = qx(br) * qy(-0.08f * s * ww);
            p.rot[B_NECK] = qx(lean * 0.6f);
            p.rot[B_HEAD] = qx(lean * 0.4f) * qy(0.12f * std::sin(t * 0.37f) * idle);
            p.rootRot = qz(-this->lean * 0.12f * (ww + wr));
            break;
        }
        case Anim::Crouch: {
            float ww = sstep(0.1f, 0.8f, sp);
            float s = std::sin(TAU * phase);
            legs(1.2f + 0.3f * s * ww, -2.0f + 0.25f * std::max(0.f, s) * ww, 1.2f - 0.3f * s * ww,
                 -2.0f + 0.25f * std::max(0.f, -s) * ww);
            arms(0.35f - 0.2f * s * ww, 0.12f, 0.7f, 0.35f + 0.2f * s * ww, 0.12f, 0.7f);
            p.rot[B_SPINE] = qx(-0.35f);
            p.rot[B_CHEST] = qx(-0.12f);
            p.rot[B_NECK] = qx(0.25f);
            p.rot[B_HEAD] = qx(0.15f);
            break;
        }
        case Anim::Jump: {
            legs(0.55f, -0.9f, 0.15f, -0.35f);
            arms(0.5f, 0.35f, 0.5f, 0.3f, 0.35f, 0.4f);
            p.rot[B_SPINE] = qx(-0.1f);
            p.grounded = false;
            break;
        }
        case Anim::Fall: {
            float w = std::sin(t * 9.f) * 0.15f;
            legs(0.3f + w, -0.5f, 0.1f - w, -0.3f);
            arms(0.2f, 1.0f + w, 0.4f, 0.2f, 1.0f - w, 0.4f);
            p.grounded = false;
            break;
        }
        case Anim::Swim: {
            float w = sstep(0.25f, 1.0f, sp);
            // freestyle (body horizontal, rotated about the hips)
            Pose f;
            float pr = PI - TAU * phase, pl = PI - TAU * (phase + 0.5f);
            auto elbow = [](float ang) {
                float m = std::fmod(ang + 10 * TAU, TAU);  // recovery half (over the back): bend
                return m > PI ? 1.3f : 0.25f;
            };
            f.rot[B_RUARM] = qz(0.18f) * qx(pr);
            f.rot[B_RFARM] = qx(elbow(pr));
            f.rot[B_LUARM] = qz(-0.18f) * qx(pl);
            f.rot[B_LFARM] = qx(elbow(pl));
            float k = std::sin(TAU * phase * 3.f);
            f.rot[B_RTHIGH] = qx(0.22f * k);
            f.rot[B_RSHIN] = qx(-0.25f - 0.15f * k);
            f.rot[B_RFOOT] = qx(-0.9f);
            f.rot[B_LTHIGH] = qx(-0.22f * k);
            f.rot[B_LSHIN] = qx(-0.25f + 0.15f * k);
            f.rot[B_LFOOT] = qx(-0.9f);
            float breathe = std::pow(std::max(0.f, std::sin(TAU * phase)), 4.f);
            f.rot[B_CHEST] = qy(0.25f * std::sin(TAU * phase));
            f.rot[B_NECK] = qx(0.35f) * qy(0.6f * breathe);
            f.rot[B_HEAD] = qx(0.35f);
            f.rootRot = qx(-1.42f);
            // treading water (upright)
            Pose tr;
            float tt = t * 2.2f;
            tr.rot[B_RTHIGH] = qx(0.75f + 0.28f * std::sin(tt));
            tr.rot[B_RSHIN] = qx(-1.35f + 0.35f * std::cos(tt));
            tr.rot[B_RFOOT] = qx(-0.3f);
            tr.rot[B_LTHIGH] = qx(0.75f + 0.28f * std::sin(tt + PI));
            tr.rot[B_LSHIN] = qx(-1.35f + 0.35f * std::cos(tt + PI));
            tr.rot[B_LFOOT] = qx(-0.3f);
            float sc = 0.45f * std::sin(t * 3.0f);
            tr.rot[B_RUARM] = qz(1.15f) * qy(sc) * qx(0.35f);
            tr.rot[B_RFARM] = qx(0.55f);
            tr.rot[B_LUARM] = qz(-1.15f) * qy(-sc) * qx(0.35f);
            tr.rot[B_LFARM] = qx(0.55f);
            tr.rot[B_HEAD] = qx(0.12f);
            for (int b = 0; b < B_COUNT; ++b) p.rot[b] = glm::slerp(tr.rot[b], f.rot[b], w);
            p.rootRot = glm::slerp(tr.rootRot, f.rootRot, w);
            p.grounded = false;
            break;
        }
        case Anim::Dive: {
            float w = sstep(0.2f, 0.9f, sp);
            float s = std::sin(TAU * phase);
            float hov = std::sin(t * 1.6f);
            legs(0.35f * s * w + 0.12f * hov * (1 - w), -0.3f - 0.25f * (0.5f + 0.5f * s) * w - 0.4f * (1 - w),
                 -0.35f * s * w - 0.12f * hov * (1 - w), -0.3f - 0.25f * (0.5f - 0.5f * s) * w - 0.4f * (1 - w));
            p.rot[B_RFOOT] = qx(-1.0f);
            p.rot[B_LFOOT] = qx(-1.0f);
            float sc = 0.35f * std::sin(t * 2.0f) * (1 - w);
            arms(0.15f + 0.5f * (1 - w), 0.12f + 0.45f * (1 - w), 0.2f + 0.6f * (1 - w), 0.15f + 0.5f * (1 - w),
                 0.12f + 0.45f * (1 - w), 0.2f + 0.6f * (1 - w));
            p.rot[B_RUARM] = p.rot[B_RUARM] * qy(sc);
            p.rot[B_LUARM] = p.rot[B_LUARM] * qy(-sc);
            p.rot[B_NECK] = qx(0.4f);
            p.rot[B_HEAD] = qx(0.35f);
            p.rootRot = qx(-glm::mix(1.1f, 1.5f, w));
            p.grounded = false;
            break;
        }
        case Anim::Dig: {
            legs(1.3f, -2.1f, 0.9f, -1.6f);
            float d = std::sin(t * 6.5f);
            arms(1.05f + 0.3f * d, -0.05f, 0.45f + 0.2f * d, 1.0f + 0.3f * d, -0.05f, 0.5f + 0.2f * d);
            p.rot[B_SPINE] = qx(-0.55f);
            p.rot[B_CHEST] = qx(-0.2f);
            p.rot[B_NECK] = qx(0.2f);
            p.rot[B_HEAD] = qx(-0.1f);
            break;
        }
        case Anim::Pickup: {
            float b = std::sin(std::min(t / 0.9f, 1.f) * PI);
            legs(0.55f * b, -0.9f * b, 0.55f * b, -0.9f * b);
            arms(0.9f * b, 0.05f, 0.3f, 0.6f * b, 0.08f, 0.3f);
            p.rot[B_SPINE] = qx(-0.75f * b);
            p.rot[B_CHEST] = qx(-0.25f * b);
            break;
        }
        case Anim::Sit: {
            legs(1.55f, -1.5f, 1.5f, -1.45f);
            p.rot[B_RFOOT] = qx(0.f);
            p.rot[B_LFOOT] = qx(0.f);
            arms(0.35f, 0.1f, 0.6f, 0.35f, 0.1f, 0.6f);
            p.rot[B_SPINE] = qx(0.08f);
            p.grounded = false;
            break;
        }
        case Anim::Sleep: {
            float br = std::sin(t * 1.1f) * 0.02f;
            legs(0.12f, -0.2f, 0.05f, -0.1f);
            arms(0.5f, -0.1f, 1.4f, 0.25f, 0.15f, 0.6f);
            p.rot[B_CHEST] = qx(br);
            p.rot[B_HEAD] = qy(0.35f);
            p.rootRot = qx(PI * 0.5f);
            p.grounded = false;
            break;
        }
        case Anim::Unconscious:
        case Anim::Dead: {
            legs(0.25f, -0.5f, -0.05f, -0.15f);
            arms(2.6f, 0.5f, 0.3f, 0.3f, 0.2f, 0.4f);
            p.rot[B_HEAD] = qy(1.2f);
            p.rot[B_NECK] = qy(0.3f);
            p.rootRot = qy(0.3f) * qx(-PI * 0.5f);
            p.grounded = false;
            break;
        }
        case Anim::Wave: {
            arms(0.2f, 2.5f + 0.25f * std::sin(t * 9.f), 0.5f, 0.0f, 0.08f, 0.15f);
            p.rot[B_HEAD] = qx(0.05f);
            break;
        }
        case Anim::Argue: {
            float a1 = std::sin(t * 4.1f), a2 = std::sin(t * 3.3f + 1.f);
            arms(0.75f + 0.3f * a1, 0.35f, 1.1f + 0.3f * a2, 0.6f + 0.25f * a2, 0.4f, 1.0f + 0.3f * a1);
            p.rot[B_HEAD] = qx(0.1f * std::sin(t * 5.f)) * qy(0.2f * a2);
            p.rot[B_CHEST] = qy(0.1f * a1);
            break;
        }
        // ---- upper-body overlays ----
        case Anim::HoldDetector: {
            arms(0.55f, 0.02f, 0.25f, 0.15f, 0.1f, 0.35f);
            p.rot[B_RHAND] = qx(-0.35f);
            p.rot[B_CHEST] = qy(0.32f * std::sin(t * 1.5f)) * qx(-0.08f);
            p.rot[B_HEAD] = qx(-0.3f);
            break;
        }
        case Anim::AimRifle: {
            arms(1.15f, 0.55f, 1.75f, 1.42f, -0.35f, 0.45f);
            p.rot[B_RHAND] = qz(-0.2f);
            p.rot[B_CHEST] = qy(0.12f) * qx(aimPitch * 0.8f);
            p.rot[B_NECK] = qy(-0.1f);
            p.rot[B_HEAD] = qy(-0.05f) * qx(aimPitch * 0.2f - 0.05f);
            break;
        }
        case Anim::AimSpear: {
            arms(1.45f, -0.12f, 0.12f, 1.45f, -0.18f, 0.2f);
            p.rot[B_CHEST] = qx(aimPitch * 0.8f);
            p.rot[B_HEAD] = qx(aimPitch * 0.2f);
            break;
        }
        case Anim::HoldRod: {
            arms(0.65f, -0.05f, 0.85f, 0.75f, -0.25f, 1.0f);
            break;
        }
        case Anim::Cast: {
            float k = std::min(t, 1.2f);
            float ang = k < 0.45f ? glm::mix(0.7f, 2.9f, ease(k / 0.45f)) : glm::mix(2.9f, 0.7f, ease(std::min((k - 0.45f) / 0.25f, 1.f)));
            arms(ang, 0.1f, 0.5f, 0.75f, -0.25f, 1.0f);
            p.rot[B_CHEST] = qy(k < 0.45f ? -0.3f * ease(k / 0.45f) : -0.3f + 0.5f * ease(std::min((k - 0.45f) / 0.3f, 1.f)));
            break;
        }
        case Anim::Eat:
        case Anim::Drink: {
            float m = std::sin(t * 5.f);
            arms(0.55f, -0.25f, 2.15f + 0.12f * m, 0.1f, 0.1f, 0.25f);
            p.rot[B_RHAND] = qx(0.3f);
            p.rot[B_HEAD] = qx(a == Anim::Drink ? 0.35f : 0.05f * m);
            break;
        }
        case Anim::Chop: {
            float s = std::sin(t * 4.5f);
            arms(1.7f + 1.0f * s, -0.1f, 0.3f, 1.5f + 1.0f * s, -0.15f, 0.35f);
            p.rot[B_SPINE] = qx(-0.15f - 0.15f * s);
            break;
        }
        case Anim::Carry: {
            arms(0.85f, -0.18f, 1.25f, 0.85f, -0.18f, 1.25f);
            break;
        }
        case Anim::Phone: {
            arms(0.35f, -0.12f, 1.65f, 0.05f, 0.08f, 0.2f);
            p.rot[B_RHAND] = qx(-0.2f) * qy(0.6f);
            p.rot[B_HEAD] = qx(-0.3f);
            p.rot[B_NECK] = qx(-0.1f);
            break;
        }
        case Anim::Steer: {
            arms(1.05f, -0.28f, 0.95f, 1.05f, -0.28f, 0.95f);
            break;
        }
    }
    return p;
}

// ---------------------------------------------------------------------------------------------
void Humanoid::update(float dt) {
    time_ += dt;
    baseT_ += dt;
    prevBaseT_ += dt;
    upperT_ += dt;
    prevUpperT_ += dt;
    baseFade_ = std::min(1.f, baseFade_ + dt / baseFadeLen_);
    upperFade_ = std::min(1.f, upperFade_ + dt / upperFadeLen_);
    // gait cycle: one cycle = two steps
    float cyc;
    if (base_ == Anim::Swim) cyc = 2.2f;
    else if (base_ == Anim::Dive) cyc = 1.6f;
    else if (base_ == Anim::Crouch) cyc = 1.1f;
    else cyc = glm::mix(1.35f, 2.7f, sstep(1.5f, 5.f, speed));
    float rate = speed / cyc;
    if (base_ == Anim::Swim || base_ == Anim::Dive) rate = std::max(rate, 0.25f);
    phase_ = std::fmod(phase_ + dt * rate, 1.f);

    Pose pb = poseFor(base_, baseT_, phase_);
    ground(pb);
    if (baseFade_ < 1.f) {
        Pose pp = poseFor(prevBase_, prevBaseT_, phase_);
        ground(pp);
        float w = ease(baseFade_);
        for (int b = 0; b < B_COUNT; ++b) pb.rot[b] = glm::slerp(pp.rot[b], pb.rot[b], w);
        pb.rootRot = glm::slerp(pp.rootRot, pb.rootRot, w);
        pb.rootOffset = glm::mix(pp.rootOffset, pb.rootOffset, w);
    }
    // upper body overlay
    static const int kUpper[] = {B_CHEST, B_NECK, B_HEAD, B_RUARM, B_RFARM, B_RHAND, B_LUARM, B_LFARM, B_LHAND};
    float w = ease(upperFade_);
    if (prevUpper_ != Anim::None && w < 1.f) {
        Pose po = poseFor(prevUpper_, prevUpperT_, phase_);
        for (int b : kUpper) pb.rot[b] = glm::slerp(pb.rot[b], po.rot[b], 1.f - w);
    }
    if (upper_ != Anim::None) {
        Pose pu = poseFor(upper_, upperT_, phase_);
        for (int b : kUpper) pb.rot[b] = glm::slerp(pb.rot[b], pu.rot[b], w);
    }
    // head look on top
    float ly = std::clamp(lookYaw, -1.2f, 1.2f), lp = std::clamp(lookPitch, -0.8f, 0.7f);
    pb.rot[B_NECK] = pb.rot[B_NECK] * qy(ly * 0.4f) * qx(lp * 0.4f);
    pb.rot[B_HEAD] = pb.rot[B_HEAD] * qy(ly * 0.6f) * qx(lp * 0.6f);

    computeGlobals(pb, global_);
    for (int b = 0; b < B_COUNT; ++b) skin_[b] = global_[b] * glm::translate(glm::mat4(1), -bind_[b]);
}

void Humanoid::submit(RenderList& list, const glm::mat4& world, bool castShadow) const {
    for (int k = 0; k < S_COUNT; ++k) {
        if (!mesh_[k].valid()) continue;
        DrawItem d;
        d.mesh = &mesh_[k];
        d.model = world;
        d.bones = skin_;
        d.boneCount = B_COUNT;
        d.mat.layer = MAT_PLAIN;
        vec3 c = tint[k];
        bool cloth = k == S_TOP || k == S_BOTTOM || k == S_SHOES;
        if (cloth) c *= glm::mix(1.f, 0.55f, wetness);
        d.mat.tint = vec4(c, 1);
        d.mat.castShadow = castShadow && k != S_EYE && k != S_DARK;
        switch (k) {
            case S_SKIN: d.mat.rough = glm::mix(0.55f, 0.3f, wetness); d.mat.flags = 2; break;
            case S_HAIR: d.mat.rough = glm::mix(0.5f, 0.25f, wetness); break;
            case S_EYE: d.mat.rough = 0.08f; break;
            case S_DARK: d.mat.rough = 0.35f; break;
            default:
                d.mat.rough = glm::mix(look_.outfit == Outfit::Wetsuit ? 0.45f : 0.85f, 0.35f, wetness);
                break;
        }
        list.items.push_back(d);
    }
    for (const Attachment& a : attachments) {
        if (a.visible && a.model) {
            a.model->submit(list, world * global_[a.bone] * a.offset, 0);
            continue;
        }
        if (!a.visible || !a.mesh) continue;
        DrawItem d;
        d.mesh = a.mesh;
        d.model = world * global_[a.bone] * a.offset;
        d.mat = a.mat;
        d.world = a.world;
        d.mat.castShadow = castShadow && a.mat.castShadow;
        list.items.push_back(d);
    }
}
