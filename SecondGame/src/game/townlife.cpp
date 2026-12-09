#include "game/townlife.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

#include "actors/character.h"
#include "core/audio.h"
#include "core/log.h"
#include "game/game.h"
#include "gfx/mesh.h"
#include "gfx/model.h"
#include "ui/ui.h"
#include "vehicles/vehicles.h"
#include "world/noise.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::mat4;
using glm::vec2;
using glm::vec3;

namespace townlife {
namespace {
constexpr float PI = 3.14159265f;
constexpr float kBlock = 120.f;
constexpr int kCars = 30, kPeds = 20;
constexpr int kPoliceModel = 8;
// car pack models: 1 = the model's nose points the other way (see CREDITS / tools notes)
constexpr bool kFlip[10] = {false, false, false, false, true, false, true, true, true, true};
const char* kAvatars[] = {"Business_Male_01", "Delivery_Male_01", "Female_Adult_01", "Female_Adult_03", "Female_Adult_04",
                          "Male_Adult_01",    "Male_Adult_03",    "Male_Adult_05", "Female_Adult_02",
                          "Male_Adult_02"};
const vec2 kDir[4] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}};

int nx() { return (int)std::lround((world::kTown.x1 - world::kTown.x0) / kBlock); }
int nz() { return (int)std::lround((world::kTown.z1 - world::kTown.z0) / kBlock); }
vec2 node(int i, int j) { return {world::kTown.x0 + i * kBlock, world::kTown.z0 + j * kBlock}; }
bool validNode(int i, int j) { return i >= 0 && j >= 0 && i <= nx() && j <= nz(); }
vec2 rightOf(vec2 f) { return {-f.y, f.x}; }  // (x,z) plane, Y up: facing -Z the right is +X
vec3 v3(vec2 p, float y) { return {p.x, y, p.y}; }

struct Agent {
    bool car = true, alive = false;
    int i = 0, j = 0, d = 0;  // on the edge leaving node (i,j) toward kDir[d]
    float s = 0;              // metres along the edge
    bool turning = false;
    int nd = 0;
    vec2 b0, b1, b2;
    float bt = 0, blen = 1;
    float speed = 0, cruise = 11.f, lane = 3.f, enter = 8.f;
    vec2 pos{0}, fwd{1, 0};
    float y = 6.f;
    // car
    int model = 0;
    bool police = false;
    float wait = 0, honk = 0, bumped = 0;
    // pedestrian
    int ch = -1;
    float idle = 0, down = 0;
    std::string clip = "loco";
};

std::vector<Agent> g_cars, g_peds;
std::vector<std::unique_ptr<Character>> g_chars;
int g_charsLoaded = 0;
std::unique_ptr<Mesh> g_box;
float g_clock = 0;
bool g_active = false;
// police
int g_police = -1;      // index into g_cars
bool g_chase = false;
float g_call = 0;       // 911 call window (s)
float g_far = 0, g_stopT = 0, g_cool = 0, g_sirenVol = 0, g_chaseT = 0;
vec2 g_lastPlayer{0};
float g_seenCool = 0;
std::string g_reason;
bool g_debugNear = false, g_debugRow = false;
noise::Rng g_rng(424242);

// ---------------------------------------------------------------- traffic lights
int g_lightJ = -1;
std::vector<int> g_lightI;
void findLights() {
    g_lightI.clear();
    for (const auto& t : structures::trafficLights()) {
        int i = (int)std::lround((t.pos.x - world::kTown.x0) / kBlock), j = (int)std::lround((t.pos.z - world::kTown.z0) / kBlock);
        if (!validNode(i, j)) continue;
        g_lightI.push_back(i);
        g_lightJ = j;
    }
}
bool hasLight(int i, int j) { return j == g_lightJ && std::find(g_lightI.begin(), g_lightI.end(), i) != g_lightI.end(); }
// 0 green, 1 yellow, 2 red for traffic moving along `axis` (0 = X, 1 = Z); offset per intersection.
int lightState(int i, int axis) {
    float t = std::fmod(g_clock + i * 3.7f, 24.f);
    int x = t < 10.f ? 0 : t < 12.f ? 1 : 2;
    int z = t < 12.f ? 2 : t < 22.f ? 0 : t < 24.f ? 1 : 2;
    return axis == 0 ? x : z;
}

// ---------------------------------------------------------------- agents on the grid
bool edgeOK(int i, int j, int d) { return validNode(i + (int)kDir[d].x, j + (int)kDir[d].y); }
void place(Agent& a) {
    vec2 f = kDir[a.d], n = node(a.i, a.j);
    a.fwd = f;
    a.pos = n + f * a.s + rightOf(f) * a.lane;
}
int chooseDir(const Agent& a, int ni, int nj, const vec2* target) {
    int best = (a.d + 2) & 3, cand[4], nc = 0;
    for (int k = 0; k < 4; ++k)
        if (k != ((a.d + 2) & 3) && edgeOK(ni, nj, k)) cand[nc++] = k;
    if (nc == 0) return best;
    if (target) {  // police chase: the edge that brings us closest to the player
        float bd = 1e9f;
        for (int c = 0; c < nc; ++c) {
            float dd = glm::length(node(ni, nj) + kDir[cand[c]] * kBlock - *target);
            if (dd < bd) bd = dd, best = cand[c];
        }
        return best;
    }
    // straight is twice as likely as a turn
    float w[4], sum = 0;
    for (int c = 0; c < nc; ++c) sum += w[c] = cand[c] == a.d ? 2.f : 1.f;
    float r = g_rng.f() * sum;
    for (int c = 0; c < nc; ++c) {
        if (r < w[c]) return cand[c];
        r -= w[c];
    }
    return cand[nc - 1];
}
void startTurn(Agent& a, const vec2* target) {
    int ni = a.i + (int)kDir[a.d].x, nj = a.j + (int)kDir[a.d].y;
    int nd = chooseDir(a, ni, nj, target);
    vec2 n = node(ni, nj), f = kDir[a.d], r = rightOf(f), nf = kDir[nd], nr = rightOf(nf);
    a.b0 = a.pos;
    a.b2 = n + nf * a.enter + nr * a.lane;
    float dt = glm::dot(f, nf);
    if (dt > 0.5f) a.b1 = (a.b0 + a.b2) * 0.5f;
    else if (dt < -0.5f) a.b1 = n + f * (a.lane + 5.f);
    else a.b1 = n + r * a.lane + nr * a.lane;
    a.blen = glm::length(a.b1 - a.b0) + glm::length(a.b2 - a.b1) + 0.01f;
    a.bt = 0;
    a.turning = true;
    a.nd = nd;
    a.i = ni;
    a.j = nj;
}
void advance(Agent& a, float dt, const vec2* target) {
    float step = a.speed * dt;
    if (a.turning) {
        a.bt = std::min(1.f, a.bt + step / a.blen);
        float t = a.bt, u = 1 - t;
        vec2 p = u * u * a.b0 + 2 * u * t * a.b1 + t * t * a.b2;
        vec2 tg = 2 * u * (a.b1 - a.b0) + 2 * t * (a.b2 - a.b1);
        if (glm::length(tg) > 1e-4f) a.fwd = glm::normalize(tg);
        a.pos = p;
        if (a.bt >= 1.f) {
            a.turning = false;
            a.d = a.nd;
            a.s = a.enter;
            place(a);
        }
        return;
    }
    a.s += step;
    place(a);
    if (a.s >= kBlock - a.enter) startTurn(a, target);
}
// distance left before the stop line of the next intersection (inf if none / not stopping there)
float toStopLine(const Agent& a) {
    if (a.turning) return 1e9f;
    int ni = a.i + (int)kDir[a.d].x, nj = a.j + (int)kDir[a.d].y;
    if (!hasLight(ni, nj)) return 1e9f;
    int st = lightState(ni, a.d & 1);
    float left = kBlock - a.enter - 1.5f - a.s;
    if (st == 0) return 1e9f;
    if (st == 1 && left < 6.f) return 1e9f;  // too close to stop on yellow
    return left;
}

bool spawnOnEdge(Agent& a, const vec2& player, float minD, float maxD) {
    for (int tries = 0; tries < 24; ++tries) {
        int i = (int)(g_rng.f() * (nx() + 1)), j = (int)(g_rng.f() * (nz() + 1)), d = (int)(g_rng.f() * 4) & 3;
        if (!validNode(i, j) || !edgeOK(i, j, d)) continue;
        a.i = i, a.j = j, a.d = d;
        a.s = a.enter + g_rng.f() * (kBlock - 2 * a.enter);
        a.turning = false;
        place(a);
        float dd = glm::length(a.pos - player);
        if (dd < minD || dd > maxD) continue;
        return true;
    }
    return false;
}

void spawnCar(Agent& a, const vec2& player, float minD, bool police) {
    a = Agent{};
    a.car = true;
    a.lane = 3.f;
    a.enter = 8.f;
    a.police = police;
    a.cruise = police ? 12.f : g_rng.range(9.f, 13.f);
    a.model = police ? kPoliceModel : (int)(g_rng.f() * 10) % 10;
    if (!police && a.model == kPoliceModel) a.model = 6;
    a.alive = spawnOnEdge(a, player, minD, 270.f);
    a.speed = a.alive ? a.cruise * 0.6f : 0;
    a.y = world::kTownHeight + 0.04f;
}
void spawnPed(Agent& a, const vec2& player, float minD, int ch) {
    a = Agent{};
    a.car = false;
    a.lane = 7.25f;
    a.enter = 8.5f;
    a.cruise = g_rng.range(1.15f, 1.6f);
    a.ch = ch;
    a.alive = spawnOnEdge(a, player, minD, 170.f);
    a.speed = a.cruise;
    a.y = world::kTownHeight + 0.15f;
}

float carYaw(const Agent& a) { return std::atan2(-a.fwd.x, -a.fwd.y) + (kFlip[a.model] ? PI : 0.f); }

// world point -> car-local (x right, z back along -fwd) for box tests
vec2 toLocal(const Agent& a, vec2 p) {
    vec2 d = p - a.pos, r = rightOf(a.fwd);
    return {glm::dot(d, r), glm::dot(d, a.fwd)};
}

void startChase(const std::string& why) {
    if (g_chase || g_police < 0) return;
    g_chase = true;
    g_far = 0;
    g_chaseT = 0;
    g_stopT = 0;
    g_reason = why;
    ui::toast("Police", why + " Pull over next to the patrol car to pay the fine, or lose them.", IM_COL32(80, 130, 255, 255), 6.f);
    logInfo("townlife: police chase (%s)", why.c_str());
}
void endChase(bool caught, Game& g) {
    g_chase = false;
    g_call = 0;
    g_cool = 60.f;
    if (caught) {
        int fine = std::min(200, std::max(0, g.player().money));
        g.player().money -= fine;
        ui::toast("Pulled over", "Officer: \"Slow down out there.\" Fine paid: $" + std::to_string(fine), IM_COL32(80, 130, 255, 255), 5.f);
        audio::play(audio::S_CASH, 0.6f);
    } else {
        ui::toast("Police", g_chaseT > 34.f ? "The police gave up the chase." : "You lost them.", IM_COL32(80, 130, 255, 255), 3.f);
    }
    // the patrol car goes back to its beat somewhere else
    if (g_police >= 0) spawnCar(g_cars[g_police], g_lastPlayer, 160.f, true);
}
}  // namespace

bool chased() { return g_chase; }
int carCount() { return (int)std::count_if(g_cars.begin(), g_cars.end(), [](const Agent& a) { return a.alive; }); }
int pedCount() { return (int)std::count_if(g_peds.begin(), g_peds.end(), [](const Agent& a) { return a.alive; }); }

void clear() {
    g_cars.clear();
    g_peds.clear();
    g_police = -1;
    g_chase = false;
    g_call = 0;
    g_active = false;
}

void debugRow() { g_debugRow = true; }

void debugCall() {
    g_debugNear = true;
    g_call = 60.f;
}

void reportShot(const vec3& at) {
    if (!g_active || !world::kTown.contains(at.x, at.z, 150.f)) return;
    if (g_call <= 0) ui::toast("911 call", "Someone reported gunshots. Police are looking for you for the next minute.", IM_COL32(80, 130, 255, 255), 5.f);
    g_call = 60.f;
}

void update(Game& g, float dt, bool active, bool lawful) {
    dt = std::min(dt, 0.1f);
    g_clock += dt;
    Player& pl = g.player();
    int drv = veh::driving();
    vec3 pp3 = drv >= 0 ? veh::get((veh::Kind)drv).pos : pl.pos;
    vec2 pp(pp3.x, pp3.z);
    g_lastPlayer = pp;
    bool near = active && world::kTown.contains(pp.x, pp.y, 450.f);
    if (!near) {
        if (g_active) clear();
        g_sirenVol = 0;
        return;
    }
    if (!g_active) {
        g_active = true;
        findLights();
        g_cars.assign(kCars, Agent{});
        g_peds.assign(kPeds, Agent{});
        for (int k = 0; k < kCars; ++k) spawnCar(g_cars[k], pp, 18.f, k == 0);
        g_police = 0;
        if (g_debugRow) {
            for (int k = 1; k <= 10; ++k) {
                Agent& a = g_cars[k];
                a = Agent{};
                a.alive = true;
                a.model = k - 1;
                a.i = 7, a.j = 4, a.d = 1;
                a.s = 12.f + (k - 1) * 6.5f;
                a.cruise = 0;
                place(a);
                a.y = world::kTownHeight + 0.04f;
            }
            g_debugRow = false;
        }
        if (g_debugNear) {
            spawnCar(g_cars[0], pp, 50.f, true);
            for (int t = 0; t < 40 && glm::length(g_cars[0].pos - pp) > 140.f; ++t) spawnCar(g_cars[0], pp, 50.f, true);
            g_call = 60.f;
            g_debugNear = false;
        }
        if (g_chars.empty())
            for (int k = 0; k < kPeds; ++k) g_chars.push_back(std::make_unique<Character>());
        for (int k = 0; k < kPeds; ++k) spawnPed(g_peds[k], pp, 6.f, k);
        logInfo("townlife: %d cars, %d pedestrians around (%.0f, %.0f)", carCount(), pedCount(), pp.x, pp.y);
    }
    // lazy avatar loading: two per frame so entering town never hitches
    for (int n = 0; n < 2 && g_charsLoaded < (int)g_chars.size(); ++n, ++g_charsLoaded)
        g_chars[g_charsLoaded]->load(kAvatars[g_charsLoaded % (int)(sizeof(kAvatars) / sizeof(kAvatars[0]))]);

    float pSpeed = drv >= 0 ? std::abs(veh::get((veh::Kind)drv).speed) : glm::length(vec2(pl.vel.x, pl.vel.z));
    vec2 pFwd = drv >= 0 ? vec2(veh::get((veh::Kind)drv).flatFwd().x, veh::get((veh::Kind)drv).flatFwd().z) : vec2(0);
    bool inTruck = drv == veh::Truck;
    g_cool = std::max(0.f, g_cool - dt);
    g_call = std::max(0.f, g_call - dt);

    // ---------------- cars ----------------
    float nearestCar = 1e9f, nearestSpeed = 0;
    for (int k = 0; k < (int)g_cars.size(); ++k) {
        Agent& a = g_cars[k];
        bool isPolice = k == g_police;
        if (!a.alive || glm::length(a.pos - pp) > 330.f) {
            spawnCar(a, pp, 150.f, isPolice);
            continue;
        }
        vec2 r = rightOf(a.fwd);
        float target = a.cruise;
        if (a.turning && glm::dot(kDir[a.d], kDir[a.nd]) < 0.5f) target = std::min(target, 6.f);
        bool chasing = isPolice && g_chase;
        if (chasing) target = 24.f;
        // traffic lights
        if (!chasing) {
            float sl = toStopLine(a);
            if (sl < 40.f) target = std::min(target, std::max(0.f, sl * 0.45f));
        }
        // car following (other cars)
        float gap = 1e9f;
        for (int o = 0; o < (int)g_cars.size(); ++o) {
            if (o == k || !g_cars[o].alive) continue;
            vec2 dd = g_cars[o].pos - a.pos;
            float al = glm::dot(dd, a.fwd), lat = std::abs(glm::dot(dd, r));
            if (al > 0 && al < 18.f && lat < 2.4f) gap = std::min(gap, al);
        }
        // the player (on foot or in a vehicle) and pedestrians stepping off the curb
        {
            vec2 dd = pp - a.pos;
            float al = glm::dot(dd, a.fwd), lat = std::abs(glm::dot(dd, r));
            if (!chasing && al > 0 && al < 16.f && lat < (drv >= 0 ? 2.8f : 1.6f)) {
                gap = std::min(gap, al);
                a.wait += dt;
                a.honk -= dt;
                if (a.wait > 1.5f && a.honk <= 0 && al < 12.f) {
                    audio::play(audio::S_HORN, std::clamp(1.f - glm::length(dd) / 60.f, 0.1f, 0.8f), isPolice ? 0.9f : 1.f);
                    a.honk = 5.f;
                }
            } else
                a.wait = std::max(0.f, a.wait - dt);
        }
        if (gap < 1e8f) target = std::min(target, std::max(0.f, (gap - 7.f) * 0.9f));
        if (a.bumped > 0) {
            a.bumped -= dt;
            target = 0;
        }
        float acc = target > a.speed ? 3.f : 9.f;
        a.speed += std::clamp(target - a.speed, -acc * dt, acc * dt);
        if (chasing && glm::length(pp - a.pos) < 45.f) {
            // close pursuit: leave the lane and drive straight at the player
            vec2 to = pp - a.pos;
            float dl = glm::length(to);
            if (dl > 0.1f) {
                vec2 want = to / dl;
                float ang = std::atan2(a.fwd.x * want.y - a.fwd.y * want.x, glm::dot(a.fwd, want));
                float turn = std::clamp(ang, -2.2f * dt, 2.2f * dt);
                float c = std::cos(turn), s = std::sin(turn);
                a.fwd = glm::normalize(vec2(a.fwd.x * c - a.fwd.y * s, a.fwd.x * s + a.fwd.y * c));
            }
            float stopAt = 7.f;
            float wantV = std::clamp((dl - stopAt) * 0.8f, 0.f, 24.f);
            a.speed += std::clamp(wantV - a.speed, -10.f * dt, 6.f * dt);
            a.pos += a.fwd * a.speed * dt;
            a.y = std::max(world::height(a.pos.x, a.pos.y), structures::floorHeight(a.pos.x, a.pos.y, a.y + 1.f));
            a.turning = false;
            // snap back onto the nearest grid edge when the chase ends (spawnCar does that)
        } else {
            vec2 tgt = pp;
            advance(a, dt, chasing ? &tgt : nullptr);
            a.y = world::kTownHeight + 0.04f;
        }
        float dcar = glm::length(a.pos - pp);
        if (a.speed > 2.f && dcar < nearestCar) nearestCar = dcar, nearestSpeed = a.speed;

        // the player's truck hitting a car
        if (inTruck) {
            vec2 l = toLocal(a, pp);
            if (std::abs(l.x) < 2.0f && std::abs(l.y) < 3.6f) {
                veh::Vehicle& t = veh::get(veh::Truck);
                float hit = std::abs(t.speed - glm::dot(a.fwd, pFwd) * a.speed);
                if (hit > 2.f) {
                    audio::play(audio::S_IMPACT, std::clamp(hit / 15.f, 0.2f, 1.f));
                    t.damage = std::min(1.f, t.damage + hit * 0.01f);
                    a.bumped = 4.f;
                    a.speed = 0;
                    if (hit > 9.f && lawful && !isPolice && g_cool <= 0 && g_police >= 0 &&
                        glm::length(g_cars[g_police].pos - pp) < 140.f)
                        startChase("You crashed into a car in front of a patrol.");
                    if (isPolice && lawful && g_cool <= 0) startChase("You rammed a police car!");
                }
                t.speed *= -0.25f;
                // push the truck out along the car's side
                vec2 out = glm::normalize(pp - a.pos + vec2(1e-3f));
                t.pos += vec3(out.x, 0, out.y) * 0.4f;
            }
        }
    }
    // traffic hum
    if (nearestCar < 60.f) audio::loop(audio::L_TRAFFIC, 0.28f * (1.f - nearestCar / 60.f), 0.7f + nearestSpeed / 25.f);

    // ---------------- pedestrians ----------------
    for (int k = 0; k < (int)g_peds.size(); ++k) {
        Agent& a = g_peds[k];
        if (!a.alive || glm::length(a.pos - pp) > 190.f) {
            spawnPed(a, pp, 90.f, a.ch);
            continue;
        }
        Character* ch = a.ch >= 0 && a.ch < (int)g_chars.size() ? g_chars[a.ch].get() : nullptr;
        if (a.down > 0) {  // knocked over: lies there, then gets up and walks on
            a.down -= dt;
            a.speed = 0;
            if (ch && ch->loaded()) {
                ch->play("breathe", 0.3f);
                ch->addOverride("pelvis", glm::angleAxis(PI / 2, vec3(1, 0, 0)));
                ch->update(dt);
            }
            continue;
        }
        float target = a.cruise;
        if (a.idle > 0) {
            a.idle -= dt;
            target = 0;
        } else if (!a.turning && a.s > kBlock * 0.5f && a.s < kBlock * 0.5f + a.speed * dt + 0.01f && g_rng.f() < 0.12f) {
            a.idle = g_rng.range(4.f, 9.f);
            a.clip = g_rng.f() < 0.5f ? "phone" : "look_around";
        }
        // give way to the player on foot
        vec2 dd = pp - a.pos;
        float al = glm::dot(dd, a.fwd), lat = std::abs(glm::dot(dd, rightOf(a.fwd)));
        if (drv < 0 && al > 0 && al < 1.8f && lat < 0.8f) target = 0;
        // other pedestrians ahead
        for (int o = 0; o < (int)g_peds.size(); ++o) {
            if (o == k || !g_peds[o].alive) continue;
            vec2 od = g_peds[o].pos - a.pos;
            float oa = glm::dot(od, a.fwd), ol = std::abs(glm::dot(od, rightOf(a.fwd)));
            if (oa > 0 && oa < 1.4f && ol < 0.6f) target = std::min(target, 0.3f);
        }
        a.speed += std::clamp(target - a.speed, -4.f * dt, 2.f * dt);
        advance(a, dt, nullptr);
        a.y = std::max(world::kTownHeight + 0.15f, world::height(a.pos.x, a.pos.y));
        // hit by the player's truck
        if (inTruck && std::abs(veh::get(veh::Truck).speed) > 3.f) {
            const veh::Vehicle& t = veh::get(veh::Truck);
            vec2 tf(t.flatFwd().x, t.flatFwd().z);
            vec2 d2 = a.pos - pp;
            float lz = glm::dot(d2, tf), lx = std::abs(glm::dot(d2, rightOf(tf)));
            if (lx < 1.3f && lz > -3.f && lz < 3.2f) {
                a.down = 12.f;
                a.pos += tf * 1.5f + rightOf(tf) * (glm::dot(d2, rightOf(tf)) > 0 ? 1.2f : -1.2f);
                audio::play(audio::S_IMPACT, 0.8f, 1.3f);
                if (lawful) {
                    if (g_call <= 0) ui::toast("911 call", "You hit someone! Witnesses called the police. They'll hunt you for the next minute.",
                                               IM_COL32(80, 130, 255, 255), 6.f);
                    g_call = 60.f;
                }
            }
        }
        if (ch && ch->loaded() && glm::length(a.pos - pp) < 110.f) {
            ch->setLocomotion(a.speed);
            ch->play(a.idle > 0 ? a.clip : "loco", 0.35f);
            ch->update(dt);
        }
    }

    // ---------------- police ----------------
    if (g_police >= 0 && lawful) {
        Agent& pc = g_cars[g_police];
        float dp = glm::length(pc.pos - pp);
        if (!g_chase && g_cool <= 0) {
            // speeding or running a red light where the patrol can see it
            if (drv == veh::Truck && dp < 110.f && pSpeed > 24.f) startChase("Speeding! A patrol car clocked you.");
            if (drv == veh::Truck && dp < 120.f && pSpeed > 4.f) {
                int i = (int)std::lround((pp.x - world::kTown.x0) / kBlock), j = (int)std::lround((pp.y - world::kTown.z0) / kBlock);
                vec2 n = node(i, j);
                if (hasLight(i, j) && glm::length(pp - n) < 5.f) {
                    int axis = std::abs(pFwd.x) > std::abs(pFwd.y) ? 0 : 1;
                    if (lightState(i, axis) == 2) startChase("You ran a red light in front of a patrol car.");
                }
            }
            // 911 call: they come for you if they spot you within the minute
            if (g_call > 0 && dp < 220.f) startChase("The police spotted you after the 911 call.");
        }
        if (g_chase) {
            // the siren fades with distance and is gone once the patrol is far behind
            g_chaseT += dt;
            float k = std::clamp(1.f - dp / 220.f, 0.f, 1.f);
            g_sirenVol = k * k;
            if (dp < 9.f && pSpeed < 2.5f) {
                g_stopT += dt;
                if (g_stopT > 2.f) endChase(true, g);
            } else
                g_stopT = std::max(0.f, g_stopT - dt * 0.5f);
            if (dp > 180.f) {
                g_far += dt;
                if (g_far > 3.f) endChase(false, g);
            } else
                g_far = 0;
            // a chase never drags on: after 35 s the patrol calls it off
            if (g_chase && g_chaseT > 35.f) endChase(false, g);
        }
    } else if (!lawful && g_chase) {
        g_chase = false;
    }
    if (!g_chase) g_sirenVol = std::max(0.f, g_sirenVol - dt * 2.f);
    if (g_sirenVol > 0.01f) audio::loop(audio::L_SIREN, 0.16f * g_sirenVol);
}

bool pushOut(vec3& pos, vec3& vel, float r, float lo, float hi) {
    if (!g_active) return false;
    bool hit = false;
    vec2 p(pos.x, pos.z);
    for (const Agent& a : g_cars) {
        if (!a.alive || glm::length(a.pos - p) > 6.f || hi < a.y || lo > a.y + 1.7f) continue;
        const Model* m = models::get("cars/car_" + std::to_string(a.model));
        float hx = m ? (m->bmax.x - m->bmin.x) * 0.5f : 0.95f, hz = m ? (m->bmax.z - m->bmin.z) * 0.5f : 2.2f;
        vec2 l = toLocal(a, p);
        float ox = hx + r - std::abs(l.x), oz = hz + r - std::abs(l.y);
        if (ox <= 0 || oz <= 0) continue;
        vec2 rr = rightOf(a.fwd);
        vec2 push = ox < oz ? rr * (l.x > 0 ? ox : -ox) : a.fwd * (l.y > 0 ? oz : -oz);
        p += push;
        vec2 n = glm::normalize(push);
        float vn = vel.x * n.x + vel.z * n.y;
        if (vn < 0) vel.x -= vn * n.x, vel.z -= vn * n.y;
        hit = true;
    }
    for (const Agent& a : g_peds) {
        if (!a.alive || a.down > 0) continue;
        vec2 d = p - a.pos;
        float l = glm::length(d), rr = r + 0.3f;
        if (l < rr && l > 1e-3f && pos.y < a.y + 1.8f && pos.y + 1.7f > a.y) {
            p += d / l * (rr - l);
            hit = true;
        }
    }
    pos.x = p.x;
    pos.z = p.y;
    return hit;
}

void submit(RenderList& list, const vec3& camPos, float night) {
    if (!g_active) return;
    if (!g_box) g_box = std::make_unique<Mesh>(meshgen::box({0.5f, 0.5f, 0.5f}).upload());
    auto box = [&](const mat4& m, vec3 tint, vec3 emissive = vec3(0), bool shadow = true) {
        DrawItem d;
        d.mesh = g_box.get();
        d.model = m;
        d.mat.tint = glm::vec4(tint, 1);
        d.mat.rough = 0.5f;
        d.mat.emissive = emissive;
        d.mat.castShadow = shadow;
        list.items.push_back(d);
    };
    // cars
    struct Near { float d; int k; };
    std::vector<Near> lit;
    for (int k = 0; k < (int)g_cars.size(); ++k) {
        const Agent& a = g_cars[k];
        if (!a.alive) continue;
        float dist = glm::length(v3(a.pos, a.y) - camPos);
        if (dist > 420.f) continue;
        const Model* m = models::get("cars/car_" + std::to_string(a.model));
        if (!m) continue;
        mat4 M = glm::translate(mat4(1), v3(a.pos, a.y)) * glm::rotate(mat4(1), carYaw(a), vec3(0, 1, 0));
        glm::vec4 tint(1);
        m->submit(list, M, m->lodFor(dist), tint);
        if (k == g_police) {
            // light bar + POLICE livery band
            mat4 H = glm::translate(mat4(1), v3(a.pos, a.y)) * glm::rotate(mat4(1), std::atan2(-a.fwd.x, -a.fwd.y), vec3(0, 1, 0));
            float top = m->bmax.y;
            bool flash = g_chase && std::fmod(g_clock, 0.5f) < 0.25f;
            float on = g_chase ? 30.f : 0.f;
            box(H * glm::translate(mat4(1), vec3(-0.32f, top + 0.06f, 0.1f)) * glm::scale(mat4(1), vec3(0.6f, 0.12f, 0.22f)), vec3(0.9f, 0.1f, 0.1f),
                vec3(1.f, 0.05f, 0.05f) * (flash ? on : 0.5f));
            box(H * glm::translate(mat4(1), vec3(0.32f, top + 0.06f, 0.1f)) * glm::scale(mat4(1), vec3(0.6f, 0.12f, 0.22f)), vec3(0.1f, 0.2f, 0.9f),
                vec3(0.05f, 0.15f, 1.f) * (flash ? 0.5f : on));
            float hx = (m->bmax.x - m->bmin.x) * 0.5f;
            for (int s = -1; s <= 1; s += 2)
                box(H * glm::translate(mat4(1), vec3(s * (hx + 0.005f), 0.75f, 0.f)) * glm::scale(mat4(1), vec3(0.02f, 0.18f, 3.0f)), vec3(0.92f), vec3(0), false);
            if (g_chase) {
                vec3 at = vec3(H * glm::vec4(0, top + 0.4f, 0, 1));
                list.lights.push_back({glm::vec4(at, 22.f), flash ? glm::vec4(1.f, 0.1f, 0.1f, 25.f) : glm::vec4(0.1f, 0.3f, 1.f, 25.f), glm::vec4(0, 0, 0, -2.f)});
            }
        }
        if (night > 0.3f) lit.push_back({dist, k});
    }
    // headlights on the nearest cars at night
    std::sort(lit.begin(), lit.end(), [](const Near& a, const Near& b) { return a.d < b.d; });
    for (int n = 0; n < (int)lit.size() && n < 8; ++n) {
        const Agent& a = g_cars[lit[n].k];
        vec3 f(a.fwd.x, -0.08f, a.fwd.y);
        vec3 at = v3(a.pos + a.fwd * 2.3f, a.y + 0.75f);
        list.lights.push_back({glm::vec4(at, 35.f), glm::vec4(1.f, 0.95f, 0.85f, 25.f), glm::vec4(glm::normalize(f), std::cos(0.5f))});
    }
    // pedestrians
    for (const Agent& a : g_peds) {
        if (!a.alive || a.ch < 0 || a.ch >= (int)g_chars.size() || !g_chars[a.ch]->loaded()) continue;
        float dist = glm::length(v3(a.pos, a.y) - camPos);
        if (dist > 110.f) continue;
        float yaw = std::atan2(a.fwd.x, a.fwd.y);
        mat4 M = glm::translate(mat4(1), v3(a.pos, a.y + (a.down > 0 ? -0.78f : 0.f))) * glm::rotate(mat4(1), yaw + PI, vec3(0, 1, 0));
        g_chars[a.ch]->submit(list, M, dist > 35.f ? 1 : 0, dist < 45.f);
    }
    // traffic lights (main street): a pole on two corners, red / yellow / green heads per axis
    for (int i : g_lightI) {
        vec2 n = node(i, g_lightJ);
        for (int axis = 0; axis < 2; ++axis) {
            vec2 c = n + (axis == 0 ? vec2(-8.f, 8.f) : vec2(8.f, -8.f));
            if (glm::length(v3(c, 6.f) - camPos) > 300.f) continue;
            float y = world::kTownHeight + 0.15f;
            box(glm::translate(mat4(1), v3(c, y + 2.0f)) * glm::scale(mat4(1), vec3(0.14f, 4.0f, 0.14f)), vec3(0.18f));
            // head faces the traffic coming along `axis` toward this corner
            vec2 face = axis == 0 ? vec2(-1, 0) : vec2(0, -1);
            vec2 hp = c + face * 0.1f;
            int st = lightState(i, axis);
            mat4 Hd = glm::translate(mat4(1), v3(hp, y + 4.2f)) * glm::rotate(mat4(1), std::atan2(face.x, face.y), vec3(0, 1, 0));
            box(Hd * glm::scale(mat4(1), vec3(0.34f, 0.95f, 0.3f)), vec3(0.08f));
            const vec3 cols[3] = {vec3(0.1f, 1.f, 0.35f), vec3(1.f, 0.7f, 0.05f), vec3(1.f, 0.08f, 0.05f)};
            const float ys[3] = {-0.28f, 0.f, 0.28f};
            for (int L = 0; L < 3; ++L) {
                bool on = st == L;
                box(Hd * glm::translate(mat4(1), vec3(0, ys[L], 0.16f)) * glm::scale(mat4(1), vec3(0.2f, 0.2f, 0.04f)), cols[L] * (on ? 1.f : 0.15f),
                    on ? cols[L] * 6.f : vec3(0), false);
            }
            // the head on the far side, for traffic from the other direction
            vec2 c2 = n - (c - n);
            mat4 Hd2 = glm::translate(mat4(1), v3(c2 - face * 0.1f, y + 4.2f)) * glm::rotate(mat4(1), std::atan2(-face.x, -face.y), vec3(0, 1, 0));
            box(glm::translate(mat4(1), v3(c2, y + 2.0f)) * glm::scale(mat4(1), vec3(0.14f, 4.0f, 0.14f)), vec3(0.18f));
            box(Hd2 * glm::scale(mat4(1), vec3(0.34f, 0.95f, 0.3f)), vec3(0.08f));
            for (int L = 0; L < 3; ++L) {
                bool on = st == L;
                box(Hd2 * glm::translate(mat4(1), vec3(0, ys[L], 0.16f)) * glm::scale(mat4(1), vec3(0.2f, 0.2f, 0.04f)), cols[L] * (on ? 1.f : 0.15f),
                    on ? cols[L] * 6.f : vec3(0), false);
            }
        }
    }
}
}  // namespace townlife
