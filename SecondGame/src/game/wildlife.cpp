#include "game/critters.h"
#include "game/townlife.h"
#include "core/audio.h"
#include "game/wildlife.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <random>
#include <vector>

#include "actors/character.h"
#include "core/input.h"
#include "game/game.h"
#include "ui/ui.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::vec3;

namespace wildlife {
namespace {

enum Kind { Deer, Boar };
enum State { Graze, Wander, Flee, Charge, Retreat, Dead };

struct Animal {
    Character ch;
    Kind kind = Deer;
    State st = Graze;
    vec3 pos{0};
    float yaw = 0, speed = 0, want = 0, hp = 100, timer = 2, phase = 0, cd = 0, deadT = 0;
    float yawOff = 0;     // model-space heading of the rig (head relative to pelvis)
    vec3 side{1, 0, 0};   // model-space lateral axis (legs swing about it)
    float scale = 1.f;
    glm::vec2 goal{0};
};

std::vector<std::unique_ptr<Animal>> g_animals;
std::mt19937 g_rng(1337);
float g_spawnT = 0;
int g_kills[2] = {0, 0};

float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_rng); }

float wrapPi(float a) {
    while (a > 3.14159265f) a -= 6.2831853f;
    while (a < -3.14159265f) a += 6.2831853f;
    return a;
}

Animal* spawn(Kind k, glm::vec2 p) {
    auto a = std::make_unique<Animal>();
    if (!a->ch.load(k == Deer ? "animals/Deer_Roe_Tabby_01" : "animals/Pig_Pink_01")) return nullptr;
    a->kind = k;
    a->pos = vec3(p.x, world::height(p.x, p.y), p.y);
    a->yaw = rnd(-3.14f, 3.14f);
    a->want = a->yaw;
    a->hp = k == Deer ? 60.f : 120.f;
    a->scale = k == Deer ? rnd(0.95f, 1.1f) : rnd(1.3f, 1.5f);
    if (k == Boar) a->ch.tint = vec3(0.26f, 0.2f, 0.17f);  // pink farm pig -> dark bristly wild boar
    vec3 f = a->ch.boneModelPos("head") - a->ch.boneModelPos("pelvis");
    f.y = 0;
    if (glm::length(f) < 1e-3f) f = vec3(0, 0, 1);
    f = glm::normalize(f);
    a->yawOff = std::atan2(f.x, f.z);
    a->side = glm::normalize(glm::cross(f, vec3(0, 1, 0)));
    a->goal = p;
    g_animals.push_back(std::move(a));
    return g_animals.back().get();
}

bool goodSpot(glm::vec2 p) {
    if (world::landness(p.x, p.y) < 12.f) return false;
    float h = world::height(p.x, p.y);
    if (h < 2.f) return false;
    if (world::biome(p.x, p.y, h).y < 0.4f) return false;  // forest / jungle floor only
    if (world::roadDistance(p.x, p.y) < 12.f) return false;
    if (world::kTown.contains(p.x, p.y, 120.f)) return false;
    vec3 n = world::normal(p.x, p.y, 1.5f);
    return n.y > 0.8f;
}

bool walkable(const vec3& p) {
    if (world::landness(p.x, p.z) < 4.f) return false;
    if (world::normal(p.x, p.z, 1.5f).y < 0.7f) return false;
    for (const structures::Box& b : structures::interiors())
        if (p.x > b.min.x - 2 && p.x < b.max.x + 2 && p.z > b.min.z - 2 && p.z < b.max.z + 2) return false;
    return true;
}

glm::mat4 worldMatrix(const Animal& a) {
    glm::mat4 M = glm::translate(glm::mat4(1), a.pos);
    M = glm::rotate(M, a.yaw - a.yawOff, vec3(0, 1, 0));
    return glm::scale(M, vec3(a.scale));
}

// Procedural quadruped gait: diagonal pairs (walk/trot), bounding front/back pairs when galloping.
void pose(Animal& a, float dt) {
    Character& c = a.ch;
    if (a.st == Dead) {
        float t = std::min(1.f, a.deadT * 2.5f);
        vec3 fwd(std::sin(a.yawOff), 0, std::cos(a.yawOff));
        c.addOverride("pelvis", glm::angleAxis(1.45f * t, fwd));
        c.update(dt);
        return;
    }
    float s = a.speed;
    bool gallop = s > 4.f;
    float cyc = gallop ? 2.6f : (s > 1.8f ? 2.2f : 1.3f);
    a.phase = std::fmod(a.phase + dt * cyc * std::clamp(s / (gallop ? 8.f : 1.5f), 0.4f, 1.6f), 1.f);
    float amp = std::min(1.f, s / 1.2f) * (gallop ? 0.75f : 0.45f);
    float ph = a.phase * 6.2831853f;
    float back = gallop ? std::sin(ph) : std::sin(ph);
    float front = gallop ? std::sin(ph + 2.2f) : std::sin(ph + 3.14159f);
    auto rot = [&](const char* j, float ang) { c.addOverride(j, glm::angleAxis(ang, a.side)); };
    rot("thigh_l", back * amp);
    rot("thigh_r", (gallop ? back : -back) * amp);
    rot("upperarm_l", front * amp);
    rot("upperarm_r", (gallop ? front : -front) * amp);
    rot("calf_l", -std::max(0.f, std::cos(ph)) * amp * 0.9f);
    rot("calf_r", -std::max(0.f, std::cos(ph + (gallop ? 0.f : 3.14159f))) * amp * 0.9f);
    rot("forearm_l", std::max(0.f, std::cos(ph + 1.f)) * amp * 0.9f);
    rot("forearm_r", std::max(0.f, std::cos(ph + (gallop ? 1.f : 4.14f))) * amp * 0.9f);
    if (gallop) rot("spine1", std::sin(ph * 1.f) * 0.08f);
    // grazing: head down; alert: head up
    float headDown = a.st == Graze ? 0.55f + 0.1f * std::sin(a.timer * 2.f) : 0.f;
    if (a.st == Charge) headDown = 0.25f;
    rot("neck", headDown);
    c.update(dt);
}

void hurtPlayer(Game& g, Animal& a) {
    Player& p = g.player();
    p.needs.health = std::max(0.f, p.needs.health - 16.f);
    p.needs.bleeding = std::min(3.f, p.needs.bleeding + 0.6f);
    g.fx().damage = 1.f;
    vec3 dir = glm::normalize(p.pos - a.pos + vec3(0, 0.01f, 0));
    g.particles().blood(p.pos + vec3(0, 0.9f, 0), dir, 24, false);
    p.vel += vec3(dir.x, 0, dir.z) * 4.f;
    static float lastToast = -100;
    if (g.hours() * 60.f - lastToast > 30.f || g.hours() * 60.f < lastToast) {
        ui::toast("Gored by a boar", "You're bleeding. Shoot it, or run and bandage up.", IM_COL32(230, 80, 70, 255), 5.f);
        lastToast = g.hours() * 60.f;
    }
}

void shoot(Game& g) {
    Player& p = g.player();
    if (!p.aiming || !input::captured() || !input::mousePressed(GLFW_MOUSE_BUTTON_LEFT)) return;
    int ammo = p.equipped == IT_RIFLE ? IT_AMMO : p.equipped == IT_BOW ? IT_ARROW : IT_NONE;
    if (ammo == IT_NONE) return;
    if (!p.pouch.has(ammo)) {
        ui::toast(p.equipped == IT_RIFLE ? "Out of ammo" : "No arrows", "", IM_COL32(230, 160, 70, 255), 2.f);
        return;
    }
    p.pouch.remove(ammo, 1);
    audio::play(p.equipped == IT_RIFLE ? audio::S_SHOT : audio::S_CHOP, p.equipped == IT_RIFLE ? 0.9f : 0.4f, p.equipped == IT_RIFLE ? 1.f : 1.6f);
    if (p.equipped == IT_RIFLE) townlife::reportShot(p.pos);
    vec3 o = p.aimOrigin(), d = glm::normalize(p.aimDir());
    float dmg = p.equipped == IT_RIFLE ? 110.f : 70.f;
    Animal* best = nullptr;
    float bestT = 250.f;
    for (auto& up : g_animals) {
        Animal& a = *up;
        if (a.st == Dead) continue;
        vec3 c = a.pos + vec3(0, 0.6f * a.scale, 0);
        float t = glm::dot(c - o, d);
        if (t < 0 || t > bestT) continue;
        float r = a.kind == Deer ? 0.75f : 0.65f;
        if (glm::length(o + d * t - c) < r * a.scale) best = &a, bestT = t;
    }
    // the shot scares every deer within earshot
    for (auto& up : g_animals)
        if (up->kind == Deer && up->st != Dead && glm::distance(up->pos, p.pos) < 160.f) up->st = Flee, up->timer = rnd(6.f, 9.f);
    if (critters::shot(g, o, d, best ? bestT : 250.f, dmg)) return;
    if (!best) return;
    vec3 hit = o + d * bestT;
    g.particles().blood(hit, d, 30, false);
    best->hp -= dmg;
    if (best->hp <= 0) {
        best->st = Dead;
        best->speed = 0;
        best->deadT = 0;
        g_kills[best->kind == Boar ? 1 : 0]++;
        ui::toast(best->kind == Deer ? "Deer down" : "Boar down", "Skin it with a knife [E] for meat and hide.", ui::kAccent, 4.f);
    } else if (best->kind == Boar) {
        best->st = Charge;  // wounded boars get angry
    } else {
        best->st = Flee, best->timer = 10.f;
    }
}

}  // namespace

void clear() {
    g_animals.clear();
    g_kills[0] = g_kills[1] = 0;
}
int kills(bool boar) { return g_kills[boar ? 1 : 0]; }
void spawnHerd(bool boar, const vec3& at, int n) {
    for (int i = 0; i < n; ++i) {
        glm::vec2 q(at.x + rnd(-8, 8), at.z + rnd(-8, 8));
        if (world::height(q.x, q.y) > 1.f) spawn(boar ? Boar : Deer, q);
    }
}

void debugSpawn(const vec3& at, float yaw) {
    vec3 f(std::sin(yaw), 0, -std::cos(yaw)), s(-f.z, 0, f.x);
    if (Animal* d = spawn(Deer, glm::vec2(at.x + f.x * 9 - s.x * 2.5f, at.z + f.z * 9 - s.z * 2.5f))) d->st = Graze, d->timer = 999, d->yaw = yaw + 1.2f;
    if (Animal* d = spawn(Deer, glm::vec2(at.x + f.x * 14 - s.x * 5.f, at.z + f.z * 14 - s.z * 5.f))) d->st = Wander, d->speed = 1.3f, d->timer = 999, d->yaw = yaw + 1.9f;
    if (Animal* b = spawn(Boar, glm::vec2(at.x + f.x * 8 + s.x * 2.5f, at.z + f.z * 8 + s.z * 2.5f))) b->st = Graze, b->timer = 999, b->yaw = yaw + 2.2f;
}

void update(Game& g, float dt, const vec3& center, bool play) {
    Player& p = g.player();
    // ---- spawning / despawning around the centre ----
    g_spawnT -= dt;
    if (play && g_spawnT <= 0) {
        g_spawnT = 1.5f;
        int deer = 0, boar = 0;
        for (auto& a : g_animals) (a->kind == Deer ? deer : boar)++;
        Kind k = deer < 7 ? Deer : (boar < 4 ? Boar : Deer);
        if (deer < 7 || boar < 4) {
            for (int tries = 0; tries < 8; ++tries) {
                float ang = rnd(0, 6.283f), r = rnd(90.f, 220.f);
                glm::vec2 c(center.x + std::cos(ang) * r, center.z + std::sin(ang) * r);
                if (!goodSpot(c)) continue;
                int herd = k == Deer ? (int)rnd(2, 4.99f) : (rnd(0, 1) < 0.3f ? 2 : 1);
                for (int i = 0; i < herd; ++i) {
                    glm::vec2 q = c + glm::vec2(rnd(-6, 6), rnd(-6, 6));
                    if (goodSpot(q)) spawn(k, q);
                }
                break;
            }
        }
    }
    g_animals.erase(std::remove_if(g_animals.begin(), g_animals.end(),
                                   [&](const std::unique_ptr<Animal>& a) {
                                       float d = glm::distance(glm::vec2(a->pos.x, a->pos.z), glm::vec2(center.x, center.z));
                                       return play && (d > 330.f || (a->st == Dead && a->deadT > 600.f));
                                   }),
                    g_animals.end());
    if (play) shoot(g);

    bool canHurt = play && p.state == PState::Walk && !p.hidden;
    for (const structures::Box& b : structures::interiors())
        if (p.pos.x > b.min.x && p.pos.x < b.max.x && p.pos.z > b.min.z && p.pos.z < b.max.z) canHurt = false;

    for (size_t i = 0; i < g_animals.size(); ++i) {
        Animal& a = *g_animals[i];
        a.timer -= dt;
        a.cd -= dt;
        vec3 toP = p.pos - a.pos;
        toP.y = 0;
        float dP = glm::length(toP);
        float target = 0;
        if (a.st == Dead) {
            a.deadT += dt;
            if (play && dP < 2.6f) {
                Animal* ap = &a;
                bool knife = p.pouch.has(IT_KNIFE) || p.pouch.has(IT_STONE_KNIFE) || p.pouch.has(IT_MACHETE) ||
                             p.equipped == IT_KNIFE || p.equipped == IT_STONE_KNIFE || p.equipped == IT_MACHETE;
                Interaction it;
                it.pos = a.pos + vec3(0, 0.5f, 0);
                it.radius = 2.6f;
                it.enabled = knife;
                it.text = knife ? (a.kind == Deer ? "Skin deer" : "Butcher boar") : "Need a knife to skin this";
                it.act = [&g, ap]() {
                    int meat = ap->kind == Deer ? 3 : 4;
                    g.giveItem(IT_MEAT, meat);
                    g.giveItem(IT_HIDE, 1);
                    if (ap->kind == Boar) g.giveItem(IT_TUSK, 1);
                    g.particles().blood(ap->pos + vec3(0, 0.3f, 0), vec3(0, 1, 0), 30, false);
                    ap->deadT = 1e9f;  // removed next frame
                };
                g.interact(it);
            }
        } else if (a.kind == Deer) {
            float scare = p.sprint ? 55.f : (p.crouch ? 14.f : 32.f);
            if (canHurt && dP < scare && a.st != Flee) a.st = Flee, a.timer = rnd(5.f, 8.f);
            switch (a.st) {
                case Graze:
                    if (a.timer <= 0) a.st = Wander, a.timer = rnd(4, 9), a.goal = glm::vec2(a.pos.x, a.pos.z) + glm::vec2(rnd(-25, 25), rnd(-25, 25));
                    break;
                case Wander: {
                    glm::vec2 d = a.goal - glm::vec2(a.pos.x, a.pos.z);
                    a.want = std::atan2(d.x, d.y);
                    target = 1.3f;
                    if (a.timer <= 0 || glm::length(d) < 2.f) a.st = Graze, a.timer = rnd(5, 14);
                    break;
                }
                case Flee:
                    if (dP > 1e-3f) a.want = std::atan2(-toP.x, -toP.z);
                    target = 10.f;
                    if (a.timer <= 0 && dP > 70.f) a.st = Graze, a.timer = rnd(3, 6);
                    break;
                default: a.st = Graze; break;
            }
        } else {  // boar
            if (canHurt && dP < 24.f && (a.st == Graze || a.st == Wander)) a.st = Charge;
            switch (a.st) {
                case Graze:
                    if (a.timer <= 0) a.st = Wander, a.timer = rnd(4, 9), a.goal = glm::vec2(a.pos.x, a.pos.z) + glm::vec2(rnd(-20, 20), rnd(-20, 20));
                    break;
                case Wander: {
                    glm::vec2 d = a.goal - glm::vec2(a.pos.x, a.pos.z);
                    a.want = std::atan2(d.x, d.y);
                    target = 1.1f;
                    if (a.timer <= 0 || glm::length(d) < 2.f) a.st = Graze, a.timer = rnd(4, 10);
                    break;
                }
                case Charge:
                    if (!play) { target = 6.f; break; }
                    if (dP > 1e-3f) a.want = std::atan2(toP.x, toP.z);
                    target = 7.5f;
                    if (dP < 1.7f && a.cd <= 0 && canHurt) {
                        hurtPlayer(g, a);
                        a.cd = 1.6f;
                        a.st = Retreat;
                        a.timer = rnd(1.f, 1.8f);
                    }
                    if (dP > 50.f || !canHurt) a.st = Wander, a.timer = 3;
                    if (a.hp < 35.f) a.st = Flee, a.timer = 8.f;
                    break;
                case Retreat:
                    if (dP > 1e-3f) a.want = std::atan2(-toP.x, -toP.z);
                    target = 4.f;
                    if (a.timer <= 0) a.st = Charge;
                    break;
                case Flee:
                    if (dP > 1e-3f) a.want = std::atan2(-toP.x, -toP.z);
                    target = 8.f;
                    if (a.timer <= 0) a.st = Graze, a.timer = 5;
                    break;
                default: a.st = Graze; break;
            }
        }
        // steering + movement (turn around at water, cliffs and buildings)
        if (a.st != Dead) {
            float turn = target > 4.f ? 4.f : 2.f;
            a.yaw += std::clamp(wrapPi(a.want - a.yaw), -turn * dt, turn * dt);
            a.speed += std::clamp(target - a.speed, -12.f * dt, 8.f * dt);
            vec3 dir(std::sin(a.yaw), 0, std::cos(a.yaw));
            vec3 next = a.pos + dir * a.speed * dt;
            if (a.speed > 0.05f && !walkable(next + dir * 2.f)) {
                a.want = a.yaw + 3.14159f * (rnd(0, 1) < 0.5f ? 0.7f : -0.7f);
                if (a.st == Wander) a.goal = glm::vec2(a.pos.x, a.pos.z) - glm::vec2(dir.x, dir.z) * 15.f;
                a.speed *= 0.5f;
            } else {
                a.pos = next;
            }
            // keep apart from each other
            for (size_t j = 0; j < g_animals.size(); ++j) {
                if (j == i) continue;
                vec3 d = a.pos - g_animals[j]->pos;
                d.y = 0;
                float l = glm::length(d);
                if (l > 1e-3f && l < 1.4f) a.pos += d / l * (1.4f - l) * 0.5f;
            }
        }
        a.pos.y = world::height(a.pos.x, a.pos.z);
        // only animate animals close enough to matter
        float dc = glm::distance(a.pos, center);
        if (dc < 160.f || a.st == Charge) pose(a, dt);
    }
}

void submit(RenderList& list, const vec3& camPos) {
    for (auto& up : g_animals) {
        const Animal& a = *up;
        float d = glm::distance(a.pos, camPos);
        if (d > 260.f) continue;
        a.ch.submit(list, worldMatrix(a), d > 90.f ? 1 : 0, d < 80.f);
    }
}

}  // namespace wildlife
