#include "gfx/proctex.h"

#include <algorithm>
#include <cmath>

#include "world/noise.h"

Canvas::Canvas(int w_, int h_, glm::vec4 clear) : w(w_), h(h_), px((size_t)w_ * h_ * 4) {
    for (size_t i = 0; i < (size_t)w * h; ++i)
        for (int c = 0; c < 4; ++c) px[i * 4 + c] = (uint8_t)(std::clamp(clear[c], 0.f, 1.f) * 255.f);
}

void Canvas::blend(int x, int y, const glm::vec4& c) {
    if (x < 0 || y < 0 || x >= w || y >= h || c.a <= 0) return;
    uint8_t* p = &px[((size_t)y * w + x) * 4];
    float a = std::clamp(c.a, 0.f, 1.f);
    float da = p[3] / 255.f;
    float oa = a + da * (1 - a);
    for (int k = 0; k < 3; ++k) {
        float src = std::clamp(c[k], 0.f, 1.f), dst = p[k] / 255.f;
        float v = oa > 0 ? (src * a + dst * da * (1 - a)) / oa : 0;
        p[k] = (uint8_t)(v * 255.f);
    }
    p[3] = (uint8_t)(oa * 255.f);
}

void Canvas::ellipse(glm::vec2 c, glm::vec2 r, float ang, const glm::vec4& col, float soft) {
    float ca = std::cos(ang), sa = std::sin(ang);
    float R = std::max(r.x, r.y) + 2;
    for (int y = (int)(c.y - R); y <= (int)(c.y + R); ++y)
        for (int x = (int)(c.x - R); x <= (int)(c.x + R); ++x) {
            float dx = x - c.x, dy = y - c.y;
            float u = (dx * ca + dy * sa) / r.x, v = (-dx * sa + dy * ca) / r.y;
            float d = std::sqrt(u * u + v * v);
            if (d > 1.f) continue;
            float a = std::clamp((1.f - d) * std::max(r.x, r.y) / soft, 0.f, 1.f);
            blend(x, y, glm::vec4(glm::vec3(col), col.a * a));
        }
}

void Canvas::line(glm::vec2 a, glm::vec2 b, float w0, float w1, const glm::vec4& c0, const glm::vec4& c1) {
    float len = glm::length(b - a);
    int steps = std::max(2, (int)(len * 1.5f));
    for (int i = 0; i <= steps; ++i) {
        float t = (float)i / steps;
        glm::vec2 p = a + (b - a) * t;
        float wd = w0 + (w1 - w0) * t;
        glm::vec4 c = c0 + (c1 - c0) * t;
        int R = (int)std::ceil(wd);
        for (int y = -R; y <= R; ++y)
            for (int x = -R; x <= R; ++x) {
                float d = std::sqrt((float)(x * x + y * y));
                if (d > wd) continue;
                blend((int)p.x + x, (int)p.y + y, glm::vec4(glm::vec3(c), c.a * std::clamp(wd - d, 0.f, 1.f)));
            }
    }
}

void Canvas::rect(glm::vec2 a, glm::vec2 b, const glm::vec4& col) {
    for (int y = (int)a.y; y < (int)b.y; ++y)
        for (int x = (int)a.x; x < (int)b.x; ++x) blend(x, y, col);
}

void Canvas::noiseTint(float amount, int seed) {
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            uint8_t* p = &px[((size_t)y * w + x) * 4];
            float n = noise::fbm(x * 0.03f, y * 0.03f, 3, 2.f, 0.5f, seed) * amount;
            for (int k = 0; k < 3; ++k) p[k] = (uint8_t)std::clamp(p[k] * (1.f + n), 0.f, 255.f);
        }
}

void Canvas::dilate(int passes) {
    for (int pass = 0; pass < passes; ++pass) {
        std::vector<uint8_t> src = px;
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                uint8_t* p = &px[((size_t)y * w + x) * 4];
                if (src[((size_t)y * w + x) * 4 + 3] > 0) continue;
                int sum[3] = {0, 0, 0}, n = 0;
                for (int dy = -1; dy <= 1; ++dy)
                    for (int dx = -1; dx <= 1; ++dx) {
                        int xx = x + dx, yy = y + dy;
                        if (xx < 0 || yy < 0 || xx >= w || yy >= h) continue;
                        const uint8_t* q = &src[((size_t)yy * w + xx) * 4];
                        if (q[3] == 0 && !(q[0] | q[1] | q[2])) continue;
                        for (int k = 0; k < 3; ++k) sum[k] += q[k];
                        ++n;
                    }
                if (n)
                    for (int k = 0; k < 3; ++k) p[k] = (uint8_t)(sum[k] / n);
            }
    }
}

Texture Canvas::upload(bool mips) const { return tex::fromRGBA(w, h, px.data(), mips, false); }

// ---------------------------------------------------------------------------------------------
namespace proctex {
using glm::vec2;
using glm::vec4;

Texture palmFrond() {
    // frond along +X (u), leaflets fanning to both sides (v)
    Canvas c(512, 256);
    noise::Rng r(7);
    vec2 a(8, 128), b(504, 128);
    for (int i = 0; i < 70; ++i) {
        float t = 0.04f + 0.94f * i / 70.f;
        vec2 base = a + (b - a) * t;
        float len = 118.f * std::sin(t * 3.0f) * (1.f - t * 0.35f) + 10.f;
        for (int side = -1; side <= 1; side += 2) {
            float ang = (0.55f + r.range(-0.08f, 0.08f)) * side;
            vec2 tip = base + vec2(std::cos(ang) * 0.5f, std::sin(ang)) * len * vec2(1.f, 1.f) + vec2(len * 0.45f, 0);
            float g = r.range(0.85f, 1.1f);
            vec4 c0(0.16f * g, 0.33f * g, 0.08f, 1), c1(0.3f * g, 0.45f * g, 0.12f, 1);
            if (r.f() < 0.1f) c1 = vec4(0.45f, 0.42f, 0.18f, 1);  // a few dried tips
            c.line(base, tip, 3.2f, 0.8f, c0, c1);
        }
    }
    c.line(a, b, 4.5f, 2.f, vec4(0.42f, 0.38f, 0.2f, 1), vec4(0.35f, 0.4f, 0.16f, 1));
    c.dilate(6);
    return c.upload();
}

Texture leafCluster(glm::vec3 base, int seed) {
    Canvas c(512, 512);
    noise::Rng r(seed);
    for (int i = 0; i < 520; ++i) {
        float ang = r.range(0, 6.2831f), rad = std::sqrt(r.f()) * 220.f;
        vec2 p(256 + std::cos(ang) * rad, 256 + std::sin(ang) * rad * 0.9f);
        float shade = 0.65f + 0.35f * (1.f - rad / 220.f) * r.range(0.7f, 1.2f);
        vec4 col(base * shade * r.range(0.85f, 1.15f), 1);
        c.ellipse(p, vec2(r.range(14, 24), r.range(6, 10)), r.range(0, 6.28f), col, 1.5f);
        c.line(p, p + vec2(std::cos(ang), std::sin(ang)) * 10.f, 1.f, 0.5f, vec4(base * 0.5f, 0.6f), vec4(base * 0.5f, 0.0f));
    }
    c.dilate(6);
    return c.upload();
}

Texture pineBranch() {
    Canvas c(512, 256);
    noise::Rng r(31);
    vec2 a(6, 128), b(506, 128);
    for (int i = 0; i < 160; ++i) {
        float t = (float)i / 160.f;
        vec2 base = a + (b - a) * t;
        float len = 70.f * (1.f - t * 0.6f);
        for (int s = -1; s <= 1; s += 2) {
            vec2 tip = base + vec2(len * 0.5f, s * len * r.range(0.6f, 1.f));
            c.line(base, tip, 1.6f, 0.6f, vec4(0.1f, 0.2f, 0.1f, 1), vec4(0.16f, 0.3f, 0.14f, 1));
        }
    }
    c.line(a, b, 3.f, 1.f, vec4(0.3f, 0.22f, 0.14f, 1), vec4(0.25f, 0.2f, 0.12f, 1));
    c.dilate(6);
    return c.upload();
}

Texture grassBlades() {
    Canvas c(256, 256);
    noise::Rng r(5);
    for (int i = 0; i < 110; ++i) {
        float x = r.range(8, 248), hgt = r.range(120, 250);
        float lean = r.range(-40, 40);
        float g = r.range(0.75f, 1.15f);
        vec4 c0(0.12f * g, 0.22f * g, 0.06f, 1), c1(0.42f * g, 0.55f * g, 0.2f, 1);
        if (r.f() < 0.15f) c1 = vec4(0.6f, 0.58f, 0.3f, 1);
        c.line(vec2(x, 255), vec2(x + lean, 255 - hgt), 3.5f, 0.6f, c0, c1);
    }
    c.dilate(4);
    return c.upload();
}

Texture fern() {
    Canvas c(512, 256);
    noise::Rng r(17);
    vec2 a(6, 128), b(500, 128);
    for (int i = 0; i < 40; ++i) {
        float t = 0.05f + 0.9f * i / 40.f;
        vec2 base = a + (b - a) * t;
        float len = 95.f * std::sin(t * 3.14f);
        for (int s = -1; s <= 1; s += 2) c.ellipse(base + vec2(len * 0.2f, s * len * 0.45f), vec2(len * 0.5f, 6.f), s * 1.2f, vec4(0.15f, 0.35f, 0.1f, 1), 1.5f);
    }
    c.line(a, b, 3.f, 1.f, vec4(0.2f, 0.3f, 0.1f, 1), vec4(0.2f, 0.35f, 0.1f, 1));
    c.dilate(6);
    return c.upload();
}

}  // namespace proctex
