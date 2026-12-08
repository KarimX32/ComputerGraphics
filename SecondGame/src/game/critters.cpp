#include "game/critters.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <random>
#include <vector>

#include "core/audio.h"
#include "game/game.h"
#include "gfx/mesh.h"
#include "render/particles.h"
#include "ui/ui.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::mat4;
using glm::vec3;
using glm::vec4;

namespace critters {
namespace {

constexpr float PI = 3.14159265f;
constexpr int kSeg = 26;          // body spheres per snake
constexpr int kMaxSnakes = 5;

enum SState { Coiled, Slither, Alert, Strike, Flee, Dead };

struct Snake {
    vec3 seg[kSeg];               // seg[0] = head; body follows the head (follow-the-leader chain)
    float yaw = 0, speed = 0, want = 0, phase = 0, timer = 3, cd = 0, hp = 30, deadT = 0;
    float len = 1.8f, raise = 0, lunge = 0;
    float spacing() const { return len / kSeg; }
    SState st = Coiled;
    int pattern = 0;              // 0 banded brown (viper), 1 green tree snake, 2 black & yellow
    glm::vec2 goal{0};
    bool hissed = false;
};

std::vector<Snake> g_snakes;
std::mt19937 g_rng(4242);
float g_spawnT = 0, g_biteT = 8, g_swarm = 0, g_eyesT = 0, g_toastMin = -1000, g_snakeToastMin = -1000;
float g_time = 0;
std::unique_ptr<Mesh> g_sphere, g_box;

struct Eyes { vec3 pos; float blink = 0, life = 0; };
std::vector<Eyes> g_eyes;
struct Flyer { vec3 home, pos; float phase, speed, rad, h; int kind; };  // ambient butterflies / fireflies / gulls
std::vector<Flyer> g_flyers;
int g_ambientN = 0;  // billboards emitted last frame (shot-mode stats)
void addF(Particles& P, const vec3& pos, float size, const vec4& col, PShape shape, float rot, float phase, float lit) {
    P.addFrame(pos, size, col, shape, rot, phase, lit);
    ++g_ambientN;
}
vec3 g_flyCenter{1e9f};

float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }
float wrapPi(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
float nightOf(float h) {
    h = std::fmod(h + 24.f, 24.f);
    if (h > 18.f) return glm::clamp((h - 18.f) / 2.f, 0.f, 1.f);
    if (h < 6.5f) return glm::clamp((6.5f - h) / 2.f, 0.f, 1.f);
    return 0.f;
}

// lay the body in a flat spiral (resting) around the head position
void coil(Snake& s) {
    vec3 c = s.seg[0];
    float a = s.yaw, r = 0.12f;
    for (int i = 0; i < kSeg; ++i) {
        float ang = a - i * 0.42f;
        r = 0.05f + i * 0.0085f * (s.len / 1.8f);
        vec3 p = c + vec3(std::sin(ang), 0, std::cos(ang)) * r;
        p.y = world::height(p.x, p.z) + 0.07f * std::max(0.f, 1.f - i / 9.f);  // inner turns rest on the outer ones
        s.seg[i] = p;
    }
}

bool goodSpot(glm::vec2 p, bool island) {
    if (island && !world::onIsland(p.x, p.y)) return false;
    if (world::landness(p.x, p.y) < 10.f) return false;
    float h = world::height(p.x, p.y);
    if (h < 1.5f) return false;
    if (world::biome(p.x, p.y, h).y < 0.3f) return false;
    if (world::normal(p.x, p.y, 1.f).y < 0.85f) return false;
    if (world::kTown.contains(p.x, p.y, 150.f)) return false;
    return true;
}

Snake* spawnSnake(vec3 at, float yaw) {
    Snake s;
    at.y = world::height(at.x, at.z);
    for (vec3& q : s.seg) q = at;
    s.yaw = s.want = yaw;
    s.len = rnd(1.4f, 2.2f);
    s.pattern = (int)rnd(0, 2.99f);
    s.timer = rnd(6, 20);
    s.goal = {at.x, at.z};
    coil(s);
    g_snakes.push_back(s);
    return &g_snakes.back();
}

void bite(Game& g, Snake& s) {
    Player& p = g.player();
    p.needs.health = std::max(0.f, p.needs.health - 12.f);
    p.needs.sickness = std::min(1.f, p.needs.sickness + 0.35f);  // venom: fever, thirst, slow health loss
    p.needs.bleeding = std::min(3.f, p.needs.bleeding + 0.15f);
    g.fx().damage = 1.f;
    g.particles().blood(p.pos + vec3(0, 0.25f, 0), glm::normalize(p.pos - s.seg[0] + vec3(0, 0.3f, 0)), 14, false);
    audio::play(audio::S_IMPACT, 0.35f, 1.8f);
    float m = g.hours() * 60.f;
    if (m - g_snakeToastMin > 45.f || m < g_snakeToastMin) {
        ui::toast("Snake bite!", "Venom makes you sick. Drink water and rest; watch where you step.", IM_COL32(230, 80, 70, 255), 6.f);
        g_snakeToastMin = m;
    }
}

void updateSnakes(Game& g, float dt, const vec3& center, bool island, bool play) {
    Player& p = g.player();
    // spawn in the island's undergrowth, away from camp, never in view range right next to the player
    g_spawnT -= dt;
    if (play && island && g_spawnT <= 0) {
        g_spawnT = 4.f;
        int alive = 0;
        for (const Snake& s : g_snakes) alive += s.st != Dead;
        if (alive < kMaxSnakes) {
            const StoryState& st = g.story();
            for (int t = 0; t < 6; ++t) {
                float ang = rnd(0, 2 * PI), r = rnd(35.f, 110.f);
                glm::vec2 q(center.x + std::cos(ang) * r, center.z + std::sin(ang) * r);
                if (!goodSpot(q, true)) continue;
                vec3 q3(q.x, 0, q.y);
                auto farFrom = [&](const vec3& c) { return glm::length(glm::vec2(c.x - q.x, c.z - q.y)) > 30.f || c == vec3(0); };
                if (!farFrom(st.stashPos) || !farFrom(st.shelterPos)) continue;
                bool nearOther = false;
                for (const Snake& s : g_snakes) nearOther |= glm::distance(s.seg[0], q3 + vec3(0, s.seg[0].y, 0)) < 25.f;
                if (nearOther) continue;
                spawnSnake(q3, rnd(-PI, PI));
                break;
            }
        }
    }
    g_snakes.erase(std::remove_if(g_snakes.begin(), g_snakes.end(),
                                  [&](const Snake& s) {
                                      float d = glm::length(glm::vec2(s.seg[0].x - center.x, s.seg[0].z - center.z));
                                      return (play && (d > 170.f || !island)) || (s.st == Dead && s.deadT > 400.f);
                                  }),
                   g_snakes.end());

    bool canHurt = play && p.state == PState::Walk && !p.hidden;
    for (Snake& s : g_snakes) {
        s.timer -= dt;
        s.cd -= dt;
        vec3 toP = p.pos - s.seg[0];
        toP.y = 0;
        float dP = glm::length(toP);
        float target = 0, wantRaise = 0;
        float alertR = p.crouch ? 3.5f : (p.sprint ? 8.f : 6.f);
        if (s.st == Dead) {
            s.deadT += dt;
            if (play && dP < 2.2f) {
                Snake* sp = &s;
                Interaction it;
                it.pos = s.seg[kSeg / 3] + vec3(0, 0.2f, 0);
                it.radius = 2.2f;
                it.text = "Take snake (meat)";
                it.act = [&g, sp]() {
                    g.giveItem(IT_MEAT, 1);
                    sp->deadT = 1e9f;
                };
                g.interact(it);
            }
        } else {
            if (canHurt && dP < alertR && (s.st == Coiled || s.st == Slither) && s.cd <= 0) {
                s.st = Alert, s.timer = rnd(1.2f, 2.f), s.hissed = false;
            }
            switch (s.st) {
                case Coiled:
                    if (s.timer <= 0) {
                        s.st = Slither, s.timer = rnd(6, 14);
                        s.goal = glm::vec2(s.seg[0].x, s.seg[0].z) + glm::vec2(rnd(-12, 12), rnd(-12, 12));
                    }
                    break;
                case Slither: {
                    glm::vec2 d = s.goal - glm::vec2(s.seg[0].x, s.seg[0].z);
                    s.want = std::atan2(d.x, d.y);
                    target = 0.55f;
                    if (s.timer <= 0 || glm::length(d) < 0.6f) s.st = Coiled, s.timer = rnd(8, 25), coil(s);
                    break;
                }
                case Alert:
                    if (dP > 1e-3f) s.want = std::atan2(toP.x, toP.z);
                    wantRaise = 1.f;
                    if (!s.hissed && dP < 25.f) {
                        float vol = glm::clamp(1.2f - glm::distance(p.pos, s.seg[0]) / 12.f, 0.15f, 1.f);
                        audio::play(audio::S_HISS, 0.7f * vol, rnd(0.9f, 1.1f));
                        s.hissed = true;
                        if (play) {
                            float m = g.hours() * 60.f;
                            if (m - g_toastMin > 120.f || m < g_toastMin) {
                                ui::toast("Snake!", "Back away slowly, or shoot it. Crouching gets you closer unnoticed.", IM_COL32(230, 160, 70, 255), 4.f);
                                g_toastMin = m;
                            }
                        }
                    }
                    if (canHurt && (dP < 1.4f || (s.timer <= 0 && dP < 2.3f))) s.st = Strike, s.timer = 0.35f, s.lunge = 0;
                    else if (s.timer <= 0 && dP > alertR + 2.f) s.st = Coiled, s.timer = rnd(4, 10);
                    else if (s.timer <= -6.f) s.st = Flee, s.timer = 5.f;  // standoff: it gives up
                    break;
                case Strike:
                    wantRaise = 1.f;
                    s.lunge = std::min(1.f, s.lunge + dt * 6.f);
                    if (s.timer <= 0) {
                        if (canHurt && dP < 2.5f) bite(g, s);
                        s.st = Flee, s.timer = 6.f, s.cd = 10.f;
                    }
                    break;
                case Flee:
                    if (dP > 1e-3f) s.want = std::atan2(-toP.x, -toP.z);
                    target = 1.3f;
                    if (s.timer <= 0) s.st = Coiled, s.timer = rnd(10, 25), coil(s);
                    break;
                default: break;
            }
            if (s.st != Strike) s.lunge = std::max(0.f, s.lunge - dt * 3.f);
            s.raise += (wantRaise - s.raise) * (1.f - std::exp(-6.f * dt));
            s.yaw += std::clamp(wrapPi(s.want - s.yaw), -2.5f * dt, 2.5f * dt);
            s.speed += std::clamp(target - s.speed, -4.f * dt, 2.f * dt);
            if (s.speed > 0.02f) {
                // serpentine: the head sweeps side to side, the body follows the head's path
                s.phase += dt * s.speed * 5.f;
                vec3 f(std::sin(s.yaw), 0, std::cos(s.yaw)), r(f.z, 0, -f.x);
                vec3 v = f * s.speed + r * std::cos(s.phase) * s.speed * 1.1f;
                vec3 nh = s.seg[0] + v * dt;
                if (world::landness(nh.x, nh.z) < 3.f || world::normal(nh.x, nh.z, 1.f).y < 0.75f) {
                    s.want = s.yaw + PI * 0.8f;
                    s.goal = glm::vec2(s.seg[0].x, s.seg[0].z) - glm::vec2(f.x, f.z) * 8.f;
                } else {
                    s.seg[0] = nh;
                }
            } else if (s.st == Alert || s.st == Strike) {
                // turn in place: rotate the front of the body around the neck
            }
        }
        // ground-follow + chain constraint
        float sp = s.spacing();
        if (s.st != Coiled) s.seg[0].y = world::height(s.seg[0].x, s.seg[0].z);
        for (int i = 1; i < kSeg; ++i) {
            vec3 d = s.seg[i] - s.seg[i - 1];
            d.y = 0;
            float l = glm::length(d);
            if (l > sp) s.seg[i] = s.seg[i - 1] + d / l * sp;
            if (s.st != Coiled) s.seg[i].y = world::height(s.seg[i].x, s.seg[i].z);
        }
    }
}

// mosquitoes, butterflies, fireflies, gulls and night eyes (billboards from the particle shader)
void updateAmbient(Game& g, float dt, const vec3& center, bool island, bool play) {
    Player& p = g.player();
    Particles& P = g.particles();
    g_ambientN = 0;
    float night = nightOf(g.hours());
    float rain = g.env().rain;
    vec3 eye = play ? p.pos + vec3(0, 1.55f, 0) : center;  // free camera: life around the camera
    float land = world::landness(center.x, center.z);
    bool inTown = world::kTown.contains(center.x, center.z, 40.f);
    float h = world::height(center.x, center.z);
    float veg = land > 2.f ? world::biome(center.x, center.z, h).y : 0.f;

    // ---- mosquito swarm around the player's head ----
    float want = 0;
    if (island && land > -2.f && !p.hidden && !p.inWater() && play) {
        float wetland = glm::clamp(1.f - (h - 1.f) / 6.f, 0.f, 1.f) * glm::clamp(veg * 2.f, 0.f, 1.f);  // mangrove / low jungle
        want = std::max(night * 0.9f, wetland * 0.8f) * (1.f - rain * 0.7f);
        for (const Fire& f : g.story().fires)
            if (f.fuel > 0 && glm::distance(f.pos, p.pos) < 9.f) want = 0;  // smoke keeps them off
    }
    g_swarm += (want - g_swarm) * (1.f - std::exp(-0.6f * dt));
    audio::loop(audio::L_BUZZ, 0.22f * g_swarm, 1.f);
    int nBugs = (int)(g_swarm * 26.f);
    for (int i = 0; i < nBugs; ++i) {
        float a = g_time * (1.1f + 0.13f * i) + i * 2.399f;
        float r = 0.35f + 0.6f * std::fmod(i * 0.618f, 1.f) + 0.15f * std::sin(g_time * 3.1f + i);
        vec3 q = eye + vec3(std::cos(a) * r, 0.25f * std::sin(g_time * 2.3f + i * 1.7f) - 0.1f, std::sin(a * 1.07f) * r);
        addF(P, q, 0.022f, vec4(0.08f, 0.07f, 0.06f, 1.f), PShape::Bug, a, std::fmod(g_time * 9.f + i * 0.37f, 1.f), 0.6f);
    }
    if (play && g_swarm > 0.45f) {
        g_biteT -= dt;
        if (g_biteT <= 0) {
            g_biteT = rnd(5.f, 10.f);
            p.needs.health = std::max(0.f, p.needs.health - 1.f);
            g.fx().damage = std::max(g.fx().damage, 0.2f);
            float m = g.hours() * 60.f;
            if (m - g_toastMin > 180.f || m < g_toastMin) {
                ui::toast("Mosquitoes", "They bite at dusk and by the swamps. A campfire's smoke keeps them away.", IM_COL32(230, 160, 70, 255), 5.f);
                g_toastMin = m;
            }
        }
    }

    // ---- ambient flyers: rebuilt when the player has moved far ----
    if (glm::distance(glm::vec2(center.x, center.z), glm::vec2(g_flyCenter.x, g_flyCenter.z)) > 60.f) {
        g_flyCenter = center;
        g_flyers.clear();
        std::mt19937 r((unsigned)(std::floor(center.x / 60.f) * 7919 + std::floor(center.z / 60.f) * 104729));
        auto R = [&](float a, float b) { return std::uniform_real_distribution<float>(a, b)(r); };
        for (int i = 0; i < 60; ++i) {
            vec3 hp(center.x + R(-55, 55), 0, center.z + R(-55, 55));
            float L = world::landness(hp.x, hp.z);
            float hh = world::height(hp.x, hp.z);
            bool town = world::kTown.contains(hp.x, hp.z, 10.f);
            if (i < 8) {  // gulls over the shoreline
                if (std::abs(L) > 60.f) continue;
                g_flyers.push_back({hp, hp, R(0, 6.28f), R(0.12f, 0.22f), R(8, 20), std::max(hh, 0.f) + R(14, 28), 2});
            } else if (L > 4.f && !town && hh > 1.f) {
                glm::vec4 bw = world::biome(hp.x, hp.z, hh);
                if (bw.y + bw.z < 0.3f) continue;  // forest floor or grass: not bare sand / rock
                g_flyers.push_back({hp, hp, R(0, 6.28f), R(0.4f, 0.9f), R(1.5f, 4.f), hh + R(0.5f, 1.8f), i % 2});
            }
        }
    }
    for (Flyer& f : g_flyers) {
        float day = 1.f - night;
        if (f.kind == 0 && (day < 0.5f || rain > 0.3f)) continue;  // butterflies by day
        if (f.kind == 1 && night < 0.5f) continue;                  // fireflies at night
        if (f.kind == 2 && (day < 0.3f || rain > 0.6f)) continue;   // gulls by day
        f.phase += dt * f.speed;
        float a = f.phase;
        vec3 q = f.home + vec3(std::cos(a) * f.rad + 0.6f * std::sin(a * 2.7f), 0, std::sin(a * 1.3f) * f.rad);
        q.y = f.h + (f.kind == 2 ? 2.f * std::sin(a * 0.7f) : 0.4f * std::sin(a * 3.1f));
        float d = glm::distance(q, eye);
        if (d > 90.f) continue;
        if (f.kind == 0) {
            static const vec4 cols[3] = {vec4(0.95f, 0.6f, 0.1f, 1), vec4(0.25f, 0.5f, 0.95f, 1), vec4(0.95f, 0.95f, 0.85f, 1)};
            addF(P, q, 0.07f, cols[(int)(f.rad * 10) % 3], PShape::Butterfly, a * 1.3f, std::fmod(g_time * 4.f + f.rad, 1.f), 1.f);
        } else if (f.kind == 1) {
            float glow = std::max(0.f, std::sin(g_time * 1.7f + f.rad * 9.f));
            if (glow > 0.05f) addF(P, q, 0.05f + 0.04f * glow, vec4(0.8f * glow, 1.0f * glow, 0.25f * glow, 0.f), PShape::Soft, 0, 0, 1.f);
        } else {
            addF(P, q, 0.9f, vec4(0.92f, 0.92f, 0.9f, 1), PShape::Bird, a, std::fmod(g_time * 1.6f + f.rad, 1.f), 1.f);
        }
    }

    // ---- glowing eyes watching from the island jungle at night ----
    g_eyesT -= dt;
    if (island && night > 0.7f && g_eyesT <= 0 && g_eyes.size() < 3) {
        g_eyesT = rnd(4.f, 9.f);
        float ang = rnd(0, 2 * PI), r = rnd(22.f, 40.f);
        vec3 q(eye.x + std::cos(ang) * r, 0, eye.z + std::sin(ang) * r);
        if (world::onIsland(q.x, q.z) && world::landness(q.x, q.z) > 8.f) {
            q.y = world::height(q.x, q.z) + rnd(0.4f, 0.8f);
            g_eyes.push_back({q, 0, rnd(8.f, 20.f)});
        }
    }
    for (Eyes& e : g_eyes) e.life -= dt;
    g_eyes.erase(std::remove_if(g_eyes.begin(), g_eyes.end(),
                                [&](const Eyes& e) { return e.life <= 0 || night < 0.6f || !island || glm::distance(e.pos, eye) < 16.f; }),
                 g_eyes.end());
    for (Eyes& e : g_eyes) {
        vec3 v = eye - e.pos;
        v.y = 0;
        if (glm::length(v) < 1e-3f) continue;
        v = glm::normalize(v);
        vec3 side(-v.z, 0, v.x);
        bool blink = std::fmod(g_time + e.pos.x, 3.7f) < 0.15f;
        if (blink) continue;
        vec4 c(1.4f, 1.1f, 0.3f, 0.f);
        addF(P, e.pos + side * 0.06f, 0.035f, c, PShape::Soft, 0, 0, 1.f);
        addF(P, e.pos - side * 0.06f, 0.035f, c, PShape::Soft, 0, 0, 1.f);
    }
}

}  // namespace

void clear() {
    g_snakes.clear();
    g_eyes.clear();
    g_swarm = 0;
}
int snakeCount() { return (int)g_snakes.size(); }
int ambientCount() { return g_ambientN; }

void debugSnake(const vec3& at, float yaw) {
    vec3 f(std::sin(yaw), 0, -std::cos(yaw)), s(-f.z, 0, f.x);
    Snake* a = spawnSnake(at + f * 3.2f - s * 0.6f, yaw + 2.f);
    a->timer = 999;
    a->pattern = 0;
    Snake* b = spawnSnake(at + f * 4.2f + s * 1.2f, yaw + PI * 0.5f);
    b->st = Slither, b->timer = 999, b->pattern = 2, b->goal = glm::vec2(b->seg[0].x, b->seg[0].z) + glm::vec2(s.x, s.z) * -30.f;
    // pre-run the chain so the body lies stretched out behind the head
    for (int i = 0; i < 200; ++i) {
        b->phase += 0.05f;
        vec3 ff(std::sin(b->yaw), 0, std::cos(b->yaw)), rr(ff.z, 0, -ff.x);
        b->seg[0] += (ff + rr * std::cos(b->phase) * 1.1f) * 0.012f;
        for (int k = 1; k < kSeg; ++k) {
            vec3 d = b->seg[k] - b->seg[k - 1];
            float l = glm::length(d);
            if (l > b->spacing()) b->seg[k] = b->seg[k - 1] + d / l * b->spacing();
        }
    }
}

bool shot(Game& g, const vec3& o, const vec3& d, float maxT, float dmg) {
    Snake* best = nullptr;
    float bestT = maxT;
    for (Snake& s : g_snakes) {
        if (s.st == Dead) continue;
        for (int i = 0; i < kSeg; i += 2) {
            vec3 c = s.seg[i] + vec3(0, 0.08f, 0);
            float t = glm::dot(c - o, d);
            if (t < 0 || t > bestT) continue;
            if (glm::length(o + d * t - c) < 0.3f) best = &s, bestT = t;
        }
    }
    if (!best) return false;
    g.particles().blood(o + d * bestT, d, 18, false);
    best->hp -= dmg;
    if (best->hp <= 0) {
        best->st = Dead, best->speed = 0, best->deadT = 0, best->raise = 0;
        ui::toast("Snake killed", "Pick it up [E]: snake meat cooks like any other.", ui::kAccent, 4.f);
    } else {
        best->st = Flee, best->timer = 6.f;
    }
    return true;
}

void update(Game& g, float dt, const vec3& center, bool island, bool play) {
    g_time += dt;
    updateSnakes(g, dt, center, island, play);
    updateAmbient(g, dt, center, island, play);
}

void submit(RenderList& list, const vec3& camPos) {
    if (g_snakes.empty()) return;
    if (!g_sphere) g_sphere = std::make_unique<Mesh>(meshgen::sphere(0.5f, 12, 8).upload());
    if (!g_box) g_box = std::make_unique<Mesh>(meshgen::box({0.5f, 0.5f, 0.5f}).upload());
    static const vec3 base[3] = {vec3(0.17f, 0.12f, 0.07f), vec3(0.1f, 0.24f, 0.06f), vec3(0.03f, 0.03f, 0.03f)};
    static const vec3 band[3] = {vec3(0.05f, 0.035f, 0.02f), vec3(0.3f, 0.42f, 0.1f), vec3(0.6f, 0.48f, 0.05f)};
    for (const Snake& s : g_snakes) {
        if (glm::distance(s.seg[0], camPos) > 70.f) continue;
        float girth = 0.055f * (s.len / 1.8f);
        // head raised into an S-curve when alert, lunging forward when striking
        vec3 f(std::sin(s.yaw), 0, std::cos(s.yaw));
        for (int i = 0; i < kSeg; ++i) {
            vec3 p = s.seg[i];
            int nRaise = 7;
            if (s.raise > 0.01f && i < nRaise) {
                float u = 1.f - (float)i / nRaise;
                p.y += s.raise * 0.32f * std::sin(u * PI * 0.5f);
                p += f * (s.raise * 0.08f * u + s.lunge * 0.55f * u * u);
            }
            vec3 nxt = i + 1 < kSeg ? s.seg[i + 1] : s.seg[i] - f * 0.05f;
            vec3 dir = p - nxt;
            if (glm::length(dir) < 1e-4f) dir = f;
            float t = (float)i / (kSeg - 1);
            float w = girth * (i == 0 ? 1.25f : (t < 0.15f ? 0.85f + t : std::max(0.18f, 1.f - std::pow((t - 0.15f) / 0.85f, 1.6f))));
            float yaw = std::atan2(dir.x, dir.z);
            float pitch = std::atan2(dir.y, glm::length(glm::vec2(dir.x, dir.z)));
            mat4 M = glm::translate(mat4(1), p + vec3(0, w * 0.75f, 0));
            M = glm::rotate(M, yaw, vec3(0, 1, 0));
            M = glm::rotate(M, -pitch, vec3(1, 0, 0));
            float lenS = i == 0 ? w * 2.6f : s.spacing() * 2.6f;
            M = glm::scale(M, vec3(w * 2.f * (i == 0 ? 1.15f : 1.f), w * 1.6f, lenS));
            DrawItem d;
            d.mesh = g_sphere.get();
            d.model = M;
            bool b = s.pattern == 1 ? (i % 6 == 0) : ((i / 2) % 2 == 1);
            vec3 col = (b && i > 0) ? band[s.pattern] : base[s.pattern];
            if (s.st == Dead) col *= 0.8f;
            d.mat.tint = vec4(col, 1);
            d.mat.rough = 0.35f;  // glossy scales
            d.mat.castShadow = true;
            list.items.push_back(d);
            if (i == 0) {
                // eyes and a flicking tongue
                vec3 r(f.z, 0, -f.x);
                vec3 hp = p + vec3(0, w * 0.75f, 0);
                for (int sgn = -1; sgn <= 1; sgn += 2) {
                    DrawItem e;
                    e.mesh = g_sphere.get();
                    e.model = glm::scale(glm::translate(mat4(1), hp + r * (w * 0.9f * sgn) + f * (w * 0.5f) + vec3(0, w * 0.35f, 0)), vec3(w * 0.38f));
                    e.mat.tint = vec4(0.02f, 0.02f, 0.02f, 1);
                    e.mat.rough = 0.1f;
                    e.mat.castShadow = false;
                    list.items.push_back(e);
                }
                if (s.st == Alert && std::fmod(g_time * 3.f + s.len, 1.f) < 0.4f) {
                    DrawItem tg;
                    tg.mesh = g_box.get();
                    tg.model = glm::scale(glm::rotate(glm::translate(mat4(1), hp + f * (w * 1.6f + 0.05f)), s.yaw, vec3(0, 1, 0)), vec3(0.012f, 0.006f, 0.1f));
                    tg.mat.tint = vec4(0.7f, 0.05f, 0.08f, 1);
                    tg.mat.castShadow = false;
                    list.items.push_back(tg);
                }
            }
        }
    }
}

}  // namespace critters
