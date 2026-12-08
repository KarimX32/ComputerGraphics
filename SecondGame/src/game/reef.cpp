// Procedural reef patches on the seabed: coloured coral heads (brain, branching, fan, tube),
// half-buried boulders and swaying seagrass clumps. Used at every dive spot and in the prologue dream.
#include "game/reef.h"

#include <glm/gtc/matrix_transform.hpp>
#include <cmath>
#include <memory>
#include <random>

#include "gfx/model.h"
#include "gfx/mesh.h"
#include "gfx/texture.h"
#include "world/ocean.h"
#include "world/worldgen.h"

namespace reef {
namespace {
using glm::mat4;
using glm::vec3;

struct Clump {
    vec3 pos;
    float yaw, scale, phase;
    int kind;  // which grass mesh
};
struct Rock {
    const Model* m;
    mat4 xf;
};
struct Patch {
    vec3 center;
    float radius;
    std::unique_ptr<Mesh> coral;
    std::vector<Clump> grass;
    std::vector<Rock> rocks;
    struct Inst { const Model* m; vec3 pos; float yaw, scale, phase; bool sway; };
    std::vector<Inst> inst;
};
std::vector<Patch> g_patches;
std::unique_ptr<Mesh> g_grass[3];

const vec3 kCoral[] = {{0.95f, 0.45f, 0.3f}, {0.85f, 0.3f, 0.55f}, {0.95f, 0.8f, 0.35f}, {0.55f, 0.35f, 0.75f},
                       {0.35f, 0.75f, 0.65f}, {0.95f, 0.6f, 0.2f},  {0.8f, 0.85f, 0.75f}};

void buildGrass() {
    if (g_grass[0]) return;
    std::mt19937 rng(77);
    std::uniform_real_distribution<float> U(0.f, 1.f);
    for (int k = 0; k < 3; ++k) {
        WorldMeshData w;
        int blades = 9 + k * 4;
        for (int b = 0; b < blades; ++b) {
            float a = U(rng) * 6.283f, r = U(rng) * 0.35f;
            float h = 0.5f + U(rng) * (0.7f + k * 0.35f);
            vec3 base(std::cos(a) * r, 0, std::sin(a) * r);
            vec3 col = glm::mix(vec3(0.18f, 0.42f, 0.16f), vec3(0.42f, 0.55f, 0.2f), U(rng));
            // two stacked segments, the upper one bent further: reads as a curved ribbon
            mat4 m0 = glm::translate(mat4(1), base) * glm::rotate(mat4(1), U(rng) * 6.283f, vec3(0, 1, 0)) *
                      glm::rotate(mat4(1), (U(rng) - 0.5f) * 0.35f, vec3(1, 0, 0));
            w.add(meshgen::box(vec3(0.03f, h * 0.25f, 0.004f)), m0 * glm::translate(mat4(1), vec3(0, h * 0.25f, 0)), col, MAT_PLAIN, 1.f);
            mat4 m1 = m0 * glm::translate(mat4(1), vec3(0, h * 0.5f, 0)) * glm::rotate(mat4(1), (U(rng) - 0.5f) * 0.6f, vec3(1, 0, 0));
            w.add(meshgen::box(vec3(0.025f, h * 0.25f, 0.004f)), m1 * glm::translate(mat4(1), vec3(0, h * 0.25f, 0)), col * 1.15f, MAT_PLAIN, 1.f);
        }
        g_grass[k] = std::make_unique<Mesh>(w.upload());
    }
}

float seabed(float x, float z) { return world::height(x, z); }
}  // namespace

void build(const vec3& center, float radius, uint32_t seed, float density) {
    buildGrass();
    for (auto& p : g_patches)
        if (glm::length(p.center - center) < 5.f) return;  // already there
    Patch P;
    P.center = center;
    P.radius = radius;
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> U(0.f, 1.f);
    auto spotIn = [&](float rMax) {
        float a = U(rng) * 6.283f, r = std::sqrt(U(rng)) * rMax;
        float x = center.x + std::cos(a) * r, z = center.z + std::sin(a) * r;
        return vec3(x, seabed(x, z), z);
    };
    auto underwater = [&](const vec3& p) { return p.y < ocean().heightAt(p.x, p.z) - 1.2f; };
    WorldMeshData w;
    const bool real = models::get("coral_reef") != nullptr;
    int heads = (int)(radius * radius * 0.09f * density);
    int procHeads = real ? 0 : heads;
    for (int k = 0; k < procHeads; ++k) {
        vec3 p = spotIn(radius);
        if (!underwater(p)) continue;
        vec3 col = kCoral[rng() % 7] * (0.75f + 0.35f * U(rng));
        float s = 0.4f + U(rng) * 0.9f;
        mat4 base = glm::translate(mat4(1), p - vec3(0, 0.12f, 0)) * glm::rotate(mat4(1), U(rng) * 6.283f, vec3(0, 1, 0));
        switch (rng() % 4) {
            case 0:  // brain coral: squashed dome
                w.add(meshgen::sphere(1.f, 14, 9), base * glm::scale(mat4(1), vec3(s * 0.8f, s * 0.5f, s * 0.75f)), col, MAT_ROCK, 0.6f);
                break;
            case 1: {  // branching (staghorn): forks of thin cones
                int n = 5 + rng() % 6;
                for (int b = 0; b < n; ++b) {
                    mat4 m = base * glm::rotate(mat4(1), U(rng) * 6.283f, vec3(0, 1, 0)) * glm::rotate(mat4(1), 0.15f + U(rng) * 0.6f, vec3(1, 0, 0));
                    float h = s * (0.6f + U(rng) * 0.8f);
                    w.add(meshgen::cone(0.05f * s + 0.02f, h, 6), m, col, MAT_ROCK, 1.f);
                    mat4 m2 = m * glm::translate(mat4(1), vec3(0, h * 0.55f, 0)) * glm::rotate(mat4(1), 0.6f, vec3(0, 0, 1));
                    w.add(meshgen::cone(0.035f * s + 0.015f, h * 0.5f, 6), m2, col * 1.1f, MAT_ROCK, 1.f);
                }
                break;
            }
            case 2:  // sea fan: thin upright disc
                w.add(meshgen::sphere(1.f, 12, 8), base * glm::translate(mat4(1), vec3(0, s * 0.7f, 0)) * glm::scale(mat4(1), vec3(s * 0.75f, s * 0.7f, 0.03f)),
                      col, MAT_ROCK, 1.f);
                w.add(meshgen::cylinder(0.03f, s * 0.2f, 6), base, col * 0.7f, MAT_ROCK, 1.f);
                break;
            default: {  // tube sponges
                int n = 3 + rng() % 4;
                for (int b = 0; b < n; ++b) {
                    vec3 o((U(rng) - 0.5f) * s * 0.6f, 0, (U(rng) - 0.5f) * s * 0.6f);
                    float h = s * (0.5f + U(rng) * 0.9f), r = 0.08f + 0.07f * U(rng) * s;
                    w.add(meshgen::cylinder(r, h, 10, true, r * 1.2f), base * glm::translate(mat4(1), o), col, MAT_ROCK, 1.f);
                }
            }
        }
    }
    // real reef models (assets/models/coral_*, kelp, urchin, stingray; see CREDITS.md)
    {
        const Model* coral = models::get("coral_reef");
        const Model* fan = models::get("coral_fan");
        const Model* kelp = models::get("kelp");
        const Model* urch = models::get("urchin");
        const Model* ray = models::get("stingray");
        auto put = [&](const Model* m, vec3 p, float s, bool sway, float sink) {
            if (!m || !underwater(p)) return;
            P.inst.push_back({m, p - vec3(0, sink * s, 0), U(rng) * 6.283f, s, U(rng) * 6.283f, sway});
        };
        int big = (int)(radius * radius * 0.03f * density) + 3;
        for (int k = 0; k < big; ++k) {
            vec3 c = spotIn(radius);
            put(coral, c, 0.9f + U(rng) * 1.6f, false, 0.08f);
            // each outcrop gets companions: fans, urchins, a kelp stand
            for (int j = 0; j < 2 + (int)(rng() % 3); ++j) {
                float a = U(rng) * 6.283f, r = 1.2f + U(rng) * 2.5f;
                vec3 q(c.x + std::cos(a) * r, 0, c.z + std::sin(a) * r);
                q.y = seabed(q.x, q.z);
                switch (rng() % 4) {
                    case 0: put(fan, q, 0.7f + U(rng) * 0.9f, true, 0.02f); break;
                    case 1: for (int u = 0; u < 4; ++u) put(urch, q + vec3(U(rng) - 0.5f, 0, U(rng) - 0.5f), 0.9f + U(rng) * 0.8f, false, 0.03f); break;
                    case 2: put(coral, q, 0.4f + U(rng) * 0.6f, false, 0.06f); break;
                    default: put(kelp, q, 0.8f + U(rng) * 0.9f, true, 0.0f);
                }
            }
        }
        // kelp forest stands at the patch edge
        int stands = 2 + (int)(radius / 10.f);
        for (int m = 0; m < stands; ++m) {
            vec3 mc = spotIn(radius * 1.05f);
            for (int k = 0; k < 6 + (int)(rng() % 8); ++k) {
                float a = U(rng) * 6.283f, r = std::sqrt(U(rng)) * 3.5f;
                vec3 q(mc.x + std::cos(a) * r, 0, mc.z + std::sin(a) * r);
                q.y = seabed(q.x, q.z);
                put(kelp, q, 0.9f + U(rng) * 1.2f, true, 0.f);
            }
        }
        // a stingray or two resting on the sand
        for (int k = 0; k < 1 + (int)(rng() % 2); ++k) put(ray, spotIn(radius) + vec3(0, 0.12f, 0), 0.9f + U(rng) * 0.5f, false, 0.f);
    }
    // rubble: small scattered stones (cheap boxes, tinted like the seabed)
    for (int k = 0; k < heads; ++k) {
        vec3 p = spotIn(radius * 1.1f);
        if (!underwater(p)) continue;
        float s = 0.08f + U(rng) * 0.22f;
        w.add(meshgen::sphere(1.f, 7, 5), glm::translate(mat4(1), p) * glm::rotate(mat4(1), U(rng) * 6.f, vec3(0.3f, 1, 0.2f)) * glm::scale(mat4(1), vec3(s, s * 0.6f, s * 1.3f)),
              vec3(0.55f, 0.52f, 0.47f), MAT_ROCK, 1.f);
    }
    P.coral = std::make_unique<Mesh>(w.upload());
    // seagrass meadows: clumps gathered in a few patches
    int meadows = real ? 0 : 3 + (int)(radius / 12.f);
    for (int m = 0; m < meadows; ++m) {
        vec3 mc = spotIn(radius);
        int n = (int)((18 + rng() % 20) * density);
        for (int k = 0; k < n; ++k) {
            float a = U(rng) * 6.283f, r = std::sqrt(U(rng)) * 6.f;
            vec3 p(mc.x + std::cos(a) * r, 0, mc.z + std::sin(a) * r);
            p.y = seabed(p.x, p.z);
            if (!underwater(p)) continue;
            P.grass.push_back({p, U(rng) * 6.283f, 0.7f + U(rng) * 0.8f, U(rng) * 6.283f, (int)(rng() % 3)});
        }
    }
    // boulders from the rock library, sunk into the sand
    const char* rockNames[] = {"boulder_01", "rock_07", "rock_09", "rock_moss_set_01", "namaqualand_boulder_02", "boulder_01", "rock_09"};
    int rocks = (int)(radius * 0.35f * density) + 2;
    for (int k = 0; k < rocks; ++k) {
        const Model* m = nullptr;
        auto vars = models::variants(rockNames[rng() % 7]);
        if (!vars.empty()) m = models::get(vars[rng() % vars.size()]);
        if (!m) continue;
        vec3 p = spotIn(radius);
        if (!underwater(p)) continue;
        float s = 0.5f + U(rng) * 0.8f;
        mat4 xf = glm::translate(mat4(1), p - vec3(0, 0.25f * s, 0)) * glm::rotate(mat4(1), U(rng) * 6.283f, vec3(0, 1, 0)) * glm::scale(mat4(1), vec3(s));
        P.rocks.push_back({m, xf});
    }
    g_patches.push_back(std::move(P));
}

void clear() { g_patches.clear(); }

void submit(RenderList& list, const vec3& cam, float time) {
    for (auto& P : g_patches) {
        float d = glm::length(P.center - cam) - P.radius;
        if (d > 140.f) continue;
        if (P.coral) {
            DrawItem it;
            it.mesh = P.coral.get();
            it.world = true;
            list.items.push_back(it);
        }
        for (auto& r : P.rocks) r.m->submit(list, r.xf, r.m->lodFor(std::max(0.f, glm::length(vec3(r.xf[3]) - cam))));
        for (auto& c : P.inst) {
            float dd = glm::length(c.pos - cam);
            if (dd > 110.f) continue;
            mat4 M = glm::translate(mat4(1), c.pos);
            if (c.sway) {  // the surge leans kelp and fans back and forth
                M = M * glm::rotate(mat4(1), std::sin(time * 0.9f + c.phase) * 0.12f, vec3(1, 0, 0)) *
                    glm::rotate(mat4(1), std::sin(time * 0.6f + c.phase * 1.7f) * 0.08f, vec3(0, 0, 1));
            }
            M = M * glm::rotate(mat4(1), c.yaw, vec3(0, 1, 0)) * glm::scale(mat4(1), vec3(c.scale));
            c.m->submit(list, M, c.m->lodFor(dd));
        }
        if (d > 60.f) continue;
        for (auto& c : P.grass) {
            if (glm::length(c.pos - cam) > 55.f) continue;
            // gentle surge: the whole clump leans back and forth with the swell
            float sway = std::sin(time * 1.1f + c.phase) * 0.16f, sway2 = std::sin(time * 0.7f + c.phase * 1.7f) * 0.1f;
            DrawItem it;
            it.mesh = g_grass[c.kind].get();
            it.world = true;
            it.mat.twoSided = true;
            it.mat.castShadow = false;
            it.model = glm::translate(mat4(1), c.pos) * glm::rotate(mat4(1), sway, vec3(1, 0, 0)) * glm::rotate(mat4(1), sway2, vec3(0, 0, 1)) *
                       glm::rotate(mat4(1), c.yaw, vec3(0, 1, 0)) * glm::scale(mat4(1), vec3(c.scale));
            list.items.push_back(it);
        }
    }
}
}  // namespace reef
