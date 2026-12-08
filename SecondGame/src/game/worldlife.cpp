#include "game/worldlife.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <string>
#include <vector>

#include "actors/character.h"
#include "core/audio.h"
#include "core/log.h"
#include "game/items.h"
#include "game/props.h"
#include "gfx/model.h"
#include "render/particles.h"
#include "ui/ui.h"
#include "world/noise.h"
#include "world/ocean.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::mat4;
using glm::vec2;
using glm::vec3;
using glm::vec4;

namespace worldlife {
namespace {
constexpr float PI = 3.14159265f;
using structures::Building;
using structures::DisplayRow;
using structures::RowType;
using structures::ShopKind;

mat4 T(vec3 p) { return glm::translate(mat4(1), p); }
mat4 RX(float a) { return glm::rotate(mat4(1), a, vec3(1, 0, 0)); }
mat4 RY(float a) { return glm::rotate(mat4(1), a, vec3(0, 1, 0)); }
mat4 RZ(float a) { return glm::rotate(mat4(1), a, vec3(0, 0, 1)); }
mat4 S(float s) { return glm::scale(mat4(1), vec3(s)); }
float yawNegZ(vec2 d) { return std::atan2(-d.x, -d.y); }  // turns model -Z (forward) toward d (xz)
float wrapPi(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
// Basis for a model whose forward is -Z: columns right, up, back, position.
mat4 basis(vec3 pos, vec3 fwd, vec3 up) {
    vec3 F = glm::normalize(fwd);
    vec3 R = glm::normalize(glm::cross(F, up));
    vec3 U = glm::cross(R, F);
    mat4 M(1);
    M[0] = vec4(R, 0);
    M[1] = vec4(U, 0);
    M[2] = vec4(-F, 0);
    M[3] = vec4(pos, 1);
    return M;
}

std::unique_ptr<Mesh> g_box, g_sleeve, g_pole;
// Draws a mesh whose local +Y axis is laid along `axis` (cylinders / sleeves).
void alongY(RenderList& list, const Mesh* m, vec3 base, vec3 axis, vec3 scale, vec3 tint, bool twoSided = false) {
    vec3 Y = glm::normalize(axis);
    vec3 X = glm::normalize(glm::cross(std::abs(Y.y) > 0.95f ? vec3(1, 0, 0) : vec3(0, 1, 0), Y));
    vec3 Z = glm::cross(X, Y);
    mat4 M(1);
    M[0] = vec4(X * scale.x, 0);
    M[1] = vec4(Y * scale.y, 0);
    M[2] = vec4(Z * scale.z, 0);
    M[3] = vec4(base, 1);
    DrawItem d;
    d.mesh = m;
    d.model = M;
    d.mat.tint = vec4(tint, 1);
    d.mat.rough = 0.8f;
    d.mat.twoSided = twoSided;
    list.items.push_back(d);
}
void box(RenderList& list, const mat4& m, vec3 tint, vec3 emissive = vec3(0), bool shadow = true) {
    if (!g_box) g_box = std::make_unique<Mesh>(meshgen::box({0.5f, 0.5f, 0.5f}).upload());
    DrawItem d;
    d.mesh = g_box.get();
    d.model = m;
    d.mat.tint = vec4(tint, 1);
    d.mat.rough = 0.6f;
    d.mat.emissive = emissive;
    d.mat.castShadow = shadow;
    list.items.push_back(d);
}
void model(RenderList& list, const char* name, const mat4& M, float dist, vec4 tint = vec4(1)) {
    if (const Model* m = models::get(name)) m->submit(list, M, m->lodFor(dist), tint);
}

// ============================================================================ shops
bool fishy(int id) { return id >= IT_SNAPPER && id <= IT_LOBSTER; }
bool longItem(int id) {
    return id == IT_RIFLE || id == IT_SPEARGUN || id == IT_ROD || id == IT_DETECTOR || id == IT_SCOOP || id == IT_PISTOL_RELIC ||
           id == IT_HATCHET || id == IT_MACHETE || id == IT_BOW;
}
enum Mode { M_UP, M_SIDE, M_HANG, M_POINT, M_RACK };
Mode modeFor(int id, RowType t) {
    if (fishy(id) && id != IT_LOBSTER) return (t == RowType::Hang || t == RowType::Outdoor) ? M_HANG : M_SIDE;
    if (t == RowType::Rack) return M_RACK;
    if (t == RowType::Floor && longItem(id)) return M_POINT;
    if (t == RowType::Hang) return id == IT_SPEARGUN ? M_RACK : (longItem(id) && id != IT_BOW) ? M_HANG : M_UP;
    if ((t == RowType::Table || t == RowType::Case || t == RowType::Ice) && longItem(id)) return M_SIDE;
    return M_UP;
}
std::vector<int> pool(ShopKind k, RowType t) {
    switch (k) {
    case ShopKind::Grocery:
        if (t == RowType::Table) return {IT_SANDWICH, IT_APPLE, IT_ENERGYBAR, IT_SODA};
        return {IT_SODA, IT_WATER, IT_BEANS, IT_ENERGYBAR, IT_COFFEE, IT_APPLE, IT_BANANA, IT_SANDWICH, IT_BREAKFAST, IT_WATER, IT_BEANS};
    case ShopKind::Hardware:
        if (t == RowType::Hang) return {IT_HATCHET, IT_MACHETE, IT_SCOOP};
        if (t == RowType::Table) return {IT_TOOLKIT, IT_TAPE, IT_ROPE};
        return {IT_ROPE, IT_TAPE, IT_TOOLKIT, IT_JERRYCAN, IT_FLASHLIGHT, IT_FIRESTARTER, IT_FIRSTAID, IT_BANDAGE, IT_CANTEEN};
    case ShopKind::FishMarket:
        if (t == RowType::Hang || t == RowType::Outdoor) return {IT_SNAPPER, IT_MACKEREL, IT_BARRACUDA, IT_TUNA, IT_MAHI, IT_GROUPER};
        if (t == RowType::Ice) return {IT_SNAPPER, IT_GROUPER, IT_MACKEREL, IT_PARROTFISH, IT_TUNA, IT_MAHI, IT_LOBSTER, IT_BARRACUDA, IT_CRAB, IT_FILLET};
        return {IT_CRAB_COOKED, IT_FILLET, IT_FILLET_COOKED, IT_LOBSTER, IT_CRAB, IT_SODA};
    case ShopKind::BaitTackle:
        if (t == RowType::Floor) return {IT_ROD};
        if (t == RowType::Table) return {IT_LURE_SPOON, IT_LURE_JIG, IT_WORMS, IT_KNIFE};
        return {IT_WORMS, IT_SHRIMP, IT_SQUID, IT_LURE_SPOON, IT_LURE_JIG};
    case ShopKind::GunShop:
        if (t == RowType::Rack) return {IT_RIFLE};
        if (t == RowType::Hang) return {IT_BOW};
        if (t == RowType::Case) return {IT_KNIFE, IT_FLAREGUN, IT_AMMO, IT_FLASHLIGHT, IT_FLARE};
        if (t == RowType::Table) return {IT_AMMO, IT_ARROW, IT_FLARE};
        return {IT_AMMO, IT_FLASHLIGHT, IT_FIRESTARTER, IT_CANTEEN, IT_FIRSTAID, IT_ARROW};
    case ShopKind::DiveShop:
        if (t == RowType::Floor) return {IT_SCUBA};
        if (t == RowType::Hang) return {IT_MASKFINS, IT_SPEARGUN, IT_WETSUIT, IT_KNIFE};
        if (t == RowType::Table) return {IT_DETECTOR, IT_SCOOP, IT_FLASHLIGHT};
        return {IT_FLASHLIGHT, IT_KNIFE, IT_MASKFINS, IT_BOLT, IT_TRASHBAG, IT_SCOOP};
    case ShopKind::PawnShop:
        if (t == RowType::Case) return {IT_COIN, IT_RING, IT_NECKLACE, IT_WATCH, IT_DOUBLOON, IT_BROOCH, IT_COMPASS, IT_GOLDBAR};
        if (t == RowType::Rack) return {IT_RIFLE, IT_PISTOL_RELIC};
        return {IT_COMPASS, IT_WATCH, IT_PISTOL_RELIC, IT_GOLDBAR, IT_FLASHLIGHT, IT_CANTEEN, IT_DOUBLOON};
    case ShopKind::Restaurant:
        if (t == RowType::Table) return {IT_FILLET_COOKED, IT_SANDWICH, IT_COFFEE, IT_SODA, IT_CRAB_COOKED, IT_MEAT_COOKED};
        return {IT_SODA, IT_WATER, IT_COFFEE};
    case ShopKind::FlightSchool:
        if (t == RowType::Table) return {IT_NOTEBOOK, IT_COMPASS, IT_FLASHLIGHT};
        return {IT_NOTEBOOK, IT_FLARE, IT_FIRSTAID, IT_CANTEEN, IT_WATER, IT_FLAREGUN};
    default: return {};
    }
}
const char* greeting(ShopKind k) {
    switch (k) {
    case ShopKind::Grocery: return "Welcome to Calder Market! Fresh fruit by the door, drinks along the wall.";
    case ShopKind::DiveShop: return "Hey! Detectors, tanks, spearguns - everything you need to find treasure.";
    case ShopKind::BaitTackle: return "Fish are biting today. Worms, shrimp or a shiny lure?";
    case ShopKind::GunShop: return "Howdy. Rifles on the wall, ammo by the box. Ask if you want to see one.";
    case ShopKind::PawnShop: return "Got something shiny? Best prices in Port Calder.";
    case ShopKind::FishMarket: return "Fresh catch on the ice! I buy fish too - bring me what you land.";
    case ShopKind::Restaurant: return "Grab a table! The grilled snapper is the best on the coast.";
    case ShopKind::Aquarium: return "Welcome! Every fish in these tanks came from Calder Bay.";
    case ShopKind::Hardware: return "Rope, tape, tools, fuel cans - if it's broke, we fix it.";
    case ShopKind::FlightSchool: return "Ready to fly? The Cessna out front could be yours.";
    default: return "Hi there!";
    }
}

struct Placed {
    int id;
    mat4 M;
};
struct Swimmer {
    const Model* m;
    vec3 a, b;
    float ph, speed, scale;
};
struct ShopLife {
    const Building* b = nullptr;
    vec3 center;
    std::vector<Placed> items;
    std::vector<Swimmer> fish;
    std::unique_ptr<Character> keeper;
    bool tried = false, greeted = false;
    float yaw = 0, idleT = 3, waveT = 0;
};
std::vector<ShopLife> g_shops;

void itemBounds(int id, const mat4& R, vec3& mn, vec3& mx) {
    vec3 bmin(-0.1f), bmax(0.1f);
    mat4 fit(1);
    if (const Model* m = props::itemModel(id, &fit)) {
        if (m->bmax.x > m->bmin.x) bmin = m->bmin, bmax = m->bmax;
    } else if (const Mesh* me = props::item(id); me && me->bmax.x > me->bmin.x) {
        bmin = me->bmin, bmax = me->bmax;
        fit = mat4(1);
    }
    mn = vec3(1e9f), mx = vec3(-1e9f);
    for (int i = 0; i < 8; ++i) {
        vec3 c((i & 1) ? bmax.x : bmin.x, (i & 2) ? bmax.y : bmin.y, (i & 4) ? bmax.z : bmin.z);
        vec3 w = vec3(R * fit * vec4(c, 1));
        mn = glm::min(mn, w);
        mx = glm::max(mx, w);
    }
}

void stock(ShopLife& s) {
    const Building& b = *s.b;
    uint32_t seed = (uint32_t)std::hash<std::string>{}(b.name);
    auto next = [&] { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
    for (const DisplayRow& r : b.rows) {
        vec3 dir = r.b - r.a;
        float len = glm::length(dir);
        if (len < 0.1f) continue;
        dir /= len;
        if (b.shop == ShopKind::Aquarium) {
            const char* names[] = {"fish_angel", "fish_clown", "fish_blueangel", "fish_trigger", "fish_tusk"};
            int n = std::max(3, (int)(len * 1.2f));
            for (int i = 0; i < n; ++i)
                if (const Model* m = models::get(names[next() % 5]))
                    s.fish.push_back({m, r.a, r.b, (float)(next() % 628) * 0.01f, 0.12f + (next() % 100) * 0.002f, 1.3f + (next() % 100) * 0.008f});
            continue;
        }
        std::vector<int> pl = pool(b.shop, r.type);
        if (pl.empty()) continue;
        bool hang = r.type == RowType::Hang || r.type == RowType::Outdoor;
        float x = 0;
        int cur = pl[next() % pl.size()], runLeft = 0;
        for (int n = 0; n < 80 && x < len; ++n) {
            if (runLeft <= 0) {
                cur = pl[next() % pl.size()];
                runLeft = r.type == RowType::Shelf ? 2 + (int)(next() % 3) : 1;
            }
            int id = cur;
            --runLeft;
            Mode m = modeFor(id, r.type);
            mat4 R(1);
            if (m == M_SIDE) R = RZ(PI * 0.5f);
            else if (m == M_HANG) R = RX(-PI * 0.5f);
            else if (m == M_POINT) R = RX(PI * 0.5f);
            float yaw = (m == M_HANG || m == M_POINT || m == M_RACK) ? std::atan2(-r.face.y, r.face.x)
                                                                     : std::atan2(r.face.x, r.face.y) + ((int)(next() % 100) - 50) * 0.004f;
            mat4 RR = RY(yaw) * R;
            vec3 mn, mx;
            itemBounds(id, RR, mn, mx);
            float e = std::abs(dir.x) * (mx.x - mn.x) + std::abs(dir.z) * (mx.z - mn.z);
            float gap = r.type == RowType::Shelf ? 0.025f : r.type == RowType::Rack ? 0.2f : r.type == RowType::Floor ? 0.12f : 0.07f;
            if (x + e > len) break;
            vec3 p = r.a + dir * (x + e * 0.5f);
            vec3 cxz = (mn + mx) * 0.5f;
            p.x -= cxz.x;
            p.z -= cxz.z;
            p.y = hang ? r.a.y - mx.y : r.a.y - mn.y + 0.004f;
            s.items.push_back({id, T(p) * RR});
            x += e + gap;
        }
    }
}

// ============================================================================ marina + sea
struct Boat {
    int type;  // 0 motorboat (hull + outboard), 1 fishing boat, 2 pinnace, 3 tall ship
    vec4 tint{1};
    // moored
    vec3 pos{0};
    float yaw = 0, ph = 0;
    // sailing: ellipse loop
    bool sailing = false;
    vec2 c{0};
    float ra = 0, rb = 0, rot = 0, th = 0, speed = 0;
    vec2 dir{0, -1};
    std::vector<vec3> trail;  // stern positions, newest last
    float trailT = 0, sprayT = 0;
};
std::vector<Boat> g_boats;

struct BoatLook {
    const char* name;
    float y;      // vertical offset from the water surface
    float scale;
};
BoatLook look(int type) {
    switch (type) {
    case 0: return {"boat_hull", 0.0f, 1.f};
    case 1: return {"fishboat", -0.55f, 1.f};
    case 2: return {"ship_pinnace", -0.25f, 1.f};
    default: return {"dutch_ship_medium", -0.6f, 1.f};
    }
}
vec2 ellipse(const Boat& b, float th, vec2* d) {
    float c = std::cos(b.rot), s = std::sin(b.rot);
    vec2 p(b.ra * std::cos(th), b.rb * std::sin(th));
    vec2 dp(-b.ra * std::sin(th), b.rb * std::cos(th));
    if (d) *d = vec2(c * dp.x - s * dp.y, s * dp.x + c * dp.y);
    return b.c + vec2(c * p.x - s * p.y, s * p.x + c * p.y);
}

void buildBoats() {
    // moored at the marina fingers: bows toward the finger ends, a mix of motorboats, fishing boats and dinghies
    int slot = 0;
    for (float px : {760.f, 812.f})
        for (float fz = -310.f; fz < -225.f; fz += 22.f)
            for (int s = -1; s <= 1; s += 2)
                for (float dz : {3.4f, -3.4f}) {
                    ++slot;
                    if (noise::hash01((int)px + s * 7, (int)fz * 3 + (int)dz) < 0.3f) continue;
                    Boat b;
                    b.type = slot % 5 == 0 ? 2 : slot % 3 == 0 ? 1 : 0;
                    float x = px + s * (b.type == 1 ? 8.5f : 7.f);
                    b.pos = vec3(x, 0, fz + dz);
                    b.yaw = yawNegZ(vec2((float)s, 0));
                    b.ph = slot * 0.9f;
                    const vec3 tints[] = {{1, 1, 1}, {0.85f, 0.92f, 1.f}, {1.f, 0.9f, 0.82f}, {0.9f, 1.f, 0.92f}, {1.f, 0.85f, 0.85f}};
                    b.tint = vec4(tints[slot % 5], 1);
                    g_boats.push_back(b);
                }
    // a tall ship along the quay as the harbour's showpiece
    {
        Boat b;
        b.type = 3;
        float best = 1e9f;
        for (float z = -140.f; z < 500.f; z += 15.f)
            for (float x = 900.f; x < 1600.f; x += 20.f) {
                bool ok = true;
                for (float o = -18.f; o <= 18.f && ok; o += 6.f)
                    if (world::height(x + o, z) > -6.f || world::height(x + o, z + 6.f) > -6.f) ok = false;
                float sc = glm::length(vec2(x - 1150.f, z - 20.f));
                if (ok && sc < best) best = sc, b.pos = vec3(x, 0, z);
            }
        b.yaw = yawNegZ(vec2(1, 0.15f));
        if (best < 1e8f) g_boats.push_back(b);
    }
    // sailing traffic offshore: ellipses that stay in deep water
    noise::Rng r(777);
    const int want[] = {1, 0, 0, 1, 3, 0, 1};
    int made = 0;
    for (int tries = 0; tries < 600 && made < 7; ++tries) {
        Boat b;
        b.type = want[made];
        b.sailing = true;
        bool big = b.type == 3;
        b.c = vec2(760.f + r.range(-1500.f, 1500.f), r.range(big ? 500.f : 60.f, big ? 1600.f : 800.f));
        b.ra = r.range(big ? 300.f : 120.f, big ? 600.f : 320.f);
        b.rb = r.range(big ? 150.f : 60.f, big ? 300.f : 160.f);
        b.rot = r.range(0.f, PI);
        bool ok = true;
        for (int k = 0; k < 40 && ok; ++k) {
            vec2 p = ellipse(b, k * 2 * PI / 40, nullptr);
            if (world::height(p.x, p.y) > (big ? -10.f : -3.5f) || world::landness(p.x, p.y) > -25.f) ok = false;
        }
        if (!ok) continue;
        b.th = r.range(0.f, 2 * PI);
        b.speed = b.type == 0 ? r.range(10.f, 14.f) : b.type == 1 ? r.range(5.f, 7.f) : 3.5f;
        const vec3 tints[] = {{1, 1, 1}, {0.8f, 0.9f, 1.f}, {1.f, 0.88f, 0.8f}};
        b.tint = vec4(tints[made % 3], 1);
        g_boats.push_back(b);
        ++made;
    }
    logInfo("worldlife: %d boats (%d sailing)", (int)g_boats.size(), made);
}

mat4 boatMatrix(const Boat& b, vec3 pos, vec2 dir, float t, float planing) {
    vec3 n;
    float h = ocean().heightAt(pos.x, pos.z, &n);
    pos.y = h;
    float big = b.type == 3 ? 0.25f : 0.6f;
    vec3 up = glm::normalize(glm::mix(vec3(0, 1, 0), n, big));
    mat4 M = basis(pos, vec3(dir.x, 0, dir.y), up);
    M = M * RX(planing + std::sin(t * 0.9f + b.ph) * 0.012f) * RZ(std::sin(t * 0.7f + b.ph * 1.3f) * 0.02f);
    return M;
}

// ============================================================================ airfield
struct Npc {
    std::unique_ptr<Character> ch;
    const char* avatar;
    vec3 pos;
    float yaw;
    const char* clip;
    int hold;
    bool tried = false;
};
std::vector<Npc> g_npcs;

struct Circuit {
    std::vector<vec3> pts;   // sampled polyline
    std::vector<float> cum;  // cumulative length
    float len = 0, s = 0, prop = 0;
    vec3 pos{0}, fwd{1, 0, 0};
    float bank = 0, lastHeading = 0;
    bool visible = false;
} g_circ;

vec3 catmull(const vec3& p0, const vec3& p1, const vec3& p2, const vec3& p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.f * p1) + (-p0 + p2) * t + (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 + (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3);
}
void buildCircuit() {
    const float y0 = world::kAirfieldHeight + 0.06f;
    // touch-and-go circuit: ground roll, climb-out east, crosswind, downwind west (north of the field), base, final
    const vec3 ctrl[] = {{1950, 0, -1440}, {2450, 0, -1440}, {2950, 45, -1440}, {3450, 110, -1500}, {3650, 150, -1750},
                         {3350, 160, -2000}, {2500, 160, -2060}, {1700, 160, -2060}, {1150, 150, -1960}, {950, 120, -1720},
                         {1120, 70, -1470}, {1500, 30, -1440}, {1800, 2, -1440}};
    const int n = sizeof(ctrl) / sizeof(ctrl[0]);
    std::vector<vec3> c(n);
    for (int i = 0; i < n; ++i) {
        float agl = ctrl[i].y;
        float y = y0 + agl;
        if (agl > 20.f) y = std::max(y, world::height(ctrl[i].x, ctrl[i].z) + 90.f);
        c[i] = vec3(ctrl[i].x, y, ctrl[i].z);
    }
    g_circ.pts.clear();
    g_circ.cum.clear();
    for (int i = 0; i < n; ++i)
        for (int k = 0; k < 60; ++k) {
            vec3 p = catmull(c[(i - 1 + n) % n], c[i], c[(i + 1) % n], c[(i + 2) % n], k / 60.f);
            if (ctrl[i].y < 1.f && ctrl[(i + 1) % n].y < 1.f) p.y = y0;  // the runway stays flat
            g_circ.pts.push_back(p);
        }
    float L = 0;
    for (size_t i = 0; i < g_circ.pts.size(); ++i) {
        g_circ.cum.push_back(L);
        L += glm::length(g_circ.pts[(i + 1) % g_circ.pts.size()] - g_circ.pts[i]);
    }
    g_circ.len = L;
}
vec3 circAt(float s, vec3* fwd) {
    s = std::fmod(s, g_circ.len);
    if (s < 0) s += g_circ.len;
    size_t i = std::upper_bound(g_circ.cum.begin(), g_circ.cum.end(), s) - g_circ.cum.begin();
    i = i == 0 ? 0 : i - 1;
    size_t j = (i + 1) % g_circ.pts.size();
    float seg = (j == 0 ? g_circ.len : g_circ.cum[j]) - g_circ.cum[i];
    float t = seg > 0 ? (s - g_circ.cum[i]) / seg : 0;
    if (fwd) *fwd = glm::normalize(g_circ.pts[j] - g_circ.pts[i]);
    return glm::mix(g_circ.pts[i], g_circ.pts[j], t);
}

struct Parked {
    vec3 pos;
    float yaw;
    vec4 tint;
};
std::vector<Parked> g_parked;

bool g_ready = false;
float g_t = 0;
bool g_mainland = true, g_busy = false;
vec3 g_eye{0};

void init() {
    g_ready = true;
    for (const Building& b : structures::buildings())
        if (b.walkIn) {
            ShopLife s;
            s.b = &b;
            s.center = b.local(0, b.d * 0.5f, 1.f);
            s.yaw = yawNegZ(b.facing);
            stock(s);
            g_shops.push_back(std::move(s));
        }
    size_t ni = 0, nf = 0;
    for (auto& s : g_shops) ni += s.items.size(), nf += s.fish.size();
    logInfo("worldlife: %d walk-in shops, %zu display items, %zu aquarium fish", (int)g_shops.size(), ni, nf);
    buildBoats();
    buildCircuit();
    const float ya = world::kAirfieldHeight + 0.06f;
    g_parked = {{{1815.f, ya, -1500.f}, PI, {1, 1, 1, 1}},
                {{1880.f, ya, -1503.f}, PI, {0.85f, 0.92f, 1.f, 1}},
                {{1910.f, ya, -1498.f}, PI * 0.92f, {1.f, 0.9f, 0.82f, 1}},
                {{1940.f, ya, -1502.f}, PI * 1.06f, {0.92f, 1.f, 0.9f, 1}}};
    // people: a fisherman at the end of the pier, a mechanic on the apron, a dock hand at the quay
    g_npcs.push_back({nullptr, "Male_Adult_03", {760.8f, 1.55f, -218.f}, yawNegZ({0, 1}), "idle", IT_ROD});
    g_npcs.push_back({nullptr, "Delivery_Male_01", {1822.f, ya, -1494.f}, yawNegZ({-1, -0.4f}), "look_around", IT_NONE});
    g_npcs.push_back({nullptr, "Male_Adult_08", {812.6f, 1.55f, -320.f}, yawNegZ({1, 0}), "waiting", IT_NONE});
}

}  // namespace

// =============================================================================================
void update(float dt, const vec3& eye, bool mainland, bool planeBusy, bool play) {
    if (!g_ready) init();
    g_t += dt;
    g_eye = eye;
    g_mainland = mainland;
    g_busy = planeBusy;
    if (!mainland) return;
    static int loadsThisFrame = 0;
    loadsThisFrame = 0;
    // ---- shopkeepers ----
    for (ShopLife& s : g_shops) {
        const Building& b = *s.b;
        float dist = glm::length(eye - b.keeper);
        if (dist > 120.f) continue;
        if (!s.keeper) s.keeper = std::make_unique<Character>();
        if (!s.keeper->loaded()) {
            if (s.tried || loadsThisFrame > 0) continue;
            s.tried = true;
            ++loadsThisFrame;
            if (!s.keeper->load(b.keeperAvatar)) continue;
            s.keeper->play("idle", 0.f);
        }
        if (dist > 70.f) continue;
        vec2 toP(eye.x - b.keeper.x, eye.z - b.keeper.z);
        bool inside = std::abs(eye.y - b.keeper.y) < 2.5f && eye.x > b.min.x && eye.x < b.max.x && eye.z > b.min.y && eye.z < b.max.y;
        float target = yawNegZ(b.facing);
        if (inside && dist < 12.f && glm::length(toP) > 0.3f) target = yawNegZ(toP);
        s.yaw += wrapPi(target - s.yaw) * std::min(1.f, dt * 3.f);
        if (play && inside && dist < 9.f && !s.greeted) {
            s.greeted = true;
            s.waveT = 2.4f;
            s.keeper->setUpperBody("wave", 0.3f);
            ui::toast(b.keeperName + " - " + b.name, greeting(b.shop), ui::kAccent, 5.f);
        }
        if (!inside || dist > 16.f) s.greeted = false;
        if (s.waveT > 0 && (s.waveT -= dt) <= 0) s.keeper->setUpperBody("", 0.4f);
        s.idleT -= dt;
        if (s.idleT <= 0) {
            s.idleT = 6.f + noise::hash01((int)(g_t * 10), (int)b.keeper.x) * 7.f;
            static const char* clips[] = {"idle", "look_around", "idle", "waiting"};
            s.keeper->play(inside && dist < 9.f ? "idle" : clips[(int)(g_t * 7) % 4], 0.6f);
        }
        s.keeper->update(dt);
    }
    // ---- ambient people ----
    for (Npc& n : g_npcs) {
        float dist = glm::length(eye - n.pos);
        if (dist > 150.f) continue;
        if (!n.ch) n.ch = std::make_unique<Character>();
        if (!n.ch->loaded()) {
            if (n.tried || loadsThisFrame > 0) continue;
            n.tried = true;
            ++loadsThisFrame;
            if (!n.ch->load(n.avatar)) continue;
            n.ch->play(n.clip, 0.f);
        }
        if (dist < 90.f) n.ch->update(dt);
    }
    // ---- boats ----
    for (Boat& b : g_boats) {
        if (!b.sailing) continue;
        vec2 d;
        ellipse(b, b.th, &d);
        float dl = std::max(1.f, glm::length(d));
        b.th += b.speed / dl * dt;
        if (b.th > 2 * PI) b.th -= 2 * PI;
        vec2 p = ellipse(b, b.th, &d);
        b.dir = glm::normalize(d);
        b.pos = vec3(p.x, ocean().heightAt(p.x, p.y), p.y);
        float len = b.type == 3 ? 14.f : b.type == 1 ? 6.f : 3.f;
        b.trailT -= dt;
        if (b.trailT <= 0 && b.type != 3) {
            b.trailT = 0.18f;
            b.trail.push_back(b.pos - vec3(b.dir.x, 0, b.dir.y) * len);
            if (b.trail.size() > 36) b.trail.erase(b.trail.begin());
        }
        float dist = glm::length(b.pos - eye);
        if (b.type == 0 && dist < 140.f) audio::loop(audio::L_OUTBOARD, 0.3f * (1.f - dist / 140.f), 1.1f);
        if (b.type == 1 && dist < 160.f) audio::loop(audio::L_OUTBOARD, 0.22f * (1.f - dist / 160.f), 0.7f);
    }
    // ---- circuit plane ----
    if (!g_circ.pts.empty()) {
        float agl = g_circ.pos.y - world::kAirfieldHeight;
        float v = glm::mix(30.f, 50.f, glm::clamp(agl / 40.f, 0.f, 1.f));
        g_circ.s = std::fmod(g_circ.s + v * dt, g_circ.len);
        vec3 f;
        g_circ.pos = circAt(g_circ.s, &f);
        vec3 fa;
        circAt(g_circ.s + 40.f, &fa);
        g_circ.fwd = glm::normalize(glm::mix(f, fa, 0.5f));
        float h0 = std::atan2(f.x, f.z), h1 = std::atan2(fa.x, fa.z);
        float turn = wrapPi(h1 - h0) / (40.f / v);  // rad/s
        float bankT = agl > 8.f ? std::clamp(std::atan(v * turn / 9.81f), -0.65f, 0.65f) : 0.f;
        g_circ.bank += (bankT - g_circ.bank) * std::min(1.f, dt * 1.5f);
        g_circ.prop += dt * 160.f;
        g_circ.visible = !planeBusy;
        float dist = glm::length(g_circ.pos - eye);
        if (g_circ.visible && dist < 600.f) audio::loop(audio::L_PROP, 0.35f * (1.f - dist / 600.f), 0.85f + 0.2f * glm::clamp(agl / 40.f, 0.f, 1.f));
    }
}

void submit(RenderList& list, const vec3& cam, float night, Particles& parts) {
    if (!g_ready || !g_mainland) return;
    // ---- shops: displays, keepers, aquarium fish ----
    for (ShopLife& s : g_shops) {
        float dist = glm::length(cam - s.center);
        if (dist > 70.f) continue;
        for (const Placed& p : s.items) props::drawItem(list, p.id, p.M, false);
        if (s.keeper && s.keeper->loaded())
            s.keeper->submit(list, T(s.b->keeper) * RY(s.yaw), dist > 35.f ? 1 : 0, false);
        for (size_t i = 0; i < s.fish.size(); ++i) {
            const Swimmer& f = s.fish[i];
            float ph = g_t * f.speed + f.ph;
            float u = 0.5f + 0.5f * std::sin(ph);
            float du = std::cos(ph);
            vec3 dir = glm::normalize(f.b - f.a) * (du >= 0 ? 1.f : -1.f);
            vec3 side = glm::normalize(glm::cross(dir, vec3(0, 1, 0)));
            vec3 p = glm::mix(f.a, f.b, u) + vec3(0, std::sin(ph * 1.7f + i) * 0.55f, 0) + side * std::sin(ph * 0.8f + i * 2.f) * 0.25f;
            float wig = std::sin(g_t * 8.f + i * 1.3f) * 0.12f;
            mat4 M = T(p) * RY(yawNegZ(vec2(dir.x, dir.z)) + wig) * S(f.scale);
            f.m->submit(list, M, 0);
            if (((int)(g_t * 3.f) + (int)i) % 9 == 0) parts.addFrame(p + vec3(0, 0.25f + std::fmod(g_t + i, 1.f) * 0.8f, 0), 0.05f, vec4(0.8f, 0.95f, 1.f, 0.5f), PShape::Bubble);
        }
    }
    // ---- people ----
    for (Npc& n : g_npcs) {
        if (!n.ch || !n.ch->loaded()) continue;
        float dist = glm::length(cam - n.pos);
        if (dist > 150.f) continue;
        mat4 W = T(n.pos) * RY(n.yaw);
        n.ch->submit(list, W, dist > 40.f ? 1 : 0, dist < 60.f);
        if (n.hold != IT_NONE) props::drawItem(list, n.hold, W * n.ch->boneFrame("hand_r", glm::angleAxis(-PI * 0.5f, vec3(0, 0, 1))) * props::handOffset(n.hold));
    }
    // ---- boats ----
    for (Boat& b : g_boats) {
        vec3 pos = b.pos;
        float dist = glm::length(pos - cam);
        if (dist > (b.type == 3 ? 3000.f : 1600.f)) continue;
        BoatLook lk = look(b.type);
        vec2 dir = b.sailing ? b.dir : vec2(-std::sin(b.yaw), -std::cos(b.yaw));
        float planing = b.sailing && b.type == 0 ? 0.07f : b.sailing && b.type == 1 ? 0.025f : 0.f;
        mat4 M = boatMatrix(b, pos, dir, g_t, planing) * T(vec3(0, lk.y, 0));
        if (b.type == 0) {
            model(list, "boat_hull", M * T(vec3(0, 0.1f, 0)), dist, b.tint);
            model(list, "boat_motor", M * T(vec3(-0.002f, 0.825f, 2.155f)), dist);
        } else {
            model(list, lk.name, M * S(lk.scale), dist, b.tint);
        }
        vec3 up = vec3(M[1]);
        vec3 fw = -vec3(M[2]);
        vec3 rt = vec3(M[0]);
        float half = b.type == 3 ? 12.f : b.type == 1 ? 5.f : 2.5f;
        // navigation lights: white masthead, red port, green starboard
        if (night > 0.2f && dist < 1500.f) {
            float sz = 0.35f + dist * 0.0012f;
            vec3 top = vec3(M[3]) + up * (b.type == 3 ? 14.f : b.type == 1 ? 4.f : 1.8f);
            parts.addFrame(top, sz, vec4(1.f, 0.95f, 0.85f, 0) * 2.f, PShape::Soft, 0, 0, 0);
            if (!b.sailing) continue;  // moored / anchored: white anchor light only
            parts.addFrame(vec3(M[3]) + up * 1.4f + fw * half * 0.6f - rt * 1.2f, sz * 0.8f, vec4(1.f, 0.1f, 0.05f, 0) * 2.f, PShape::Soft, 0, 0, 0);
            parts.addFrame(vec3(M[3]) + up * 1.4f + fw * half * 0.6f + rt * 1.2f, sz * 0.8f, vec4(0.1f, 1.f, 0.3f, 0) * 2.f, PShape::Soft, 0, 0, 0);
            if (dist < 300.f) list.lights.push_back({vec4(top - up * 0.5f, 12.f), vec4(1.f, 0.9f, 0.75f, 3.f), vec4(0, -1, 0, -2.f)});
        }
        if (!b.sailing) continue;
        // wake: foam trail spreading into a V behind the stern, bow spray on the fast boats
        if (dist < 700.f) {
            int n = (int)b.trail.size();
            for (int i = 0; i < n; ++i) {
                float age = (n - 1 - i) * 0.18f;
                float k = 1.f - age / (36 * 0.18f);
                vec3 p = b.trail[i];
                p.y = ocean().heightAt(p.x, p.z) + 0.08f;
                float spread = 0.8f + age * b.speed * 0.18f;
                float sz = (b.type == 0 ? 1.1f : 1.6f) + age * 0.5f;
                vec4 col(0.95f, 0.97f, 1.f, 0.42f * k);
                parts.addFrame(p, sz, col, PShape::Soft);
                parts.addFrame(p + rt * spread, sz * 0.8f, col * vec4(1, 1, 1, 0.8f), PShape::Soft);
                parts.addFrame(p - rt * spread, sz * 0.8f, col * vec4(1, 1, 1, 0.8f), PShape::Soft);
            }
            b.sprayT -= 1.f / 60.f;
            if (b.type == 0 && dist < 300.f && b.sprayT <= 0) {
                b.sprayT = 0.12f;
                parts.spray(vec3(M[3]) + fw * half * 0.7f + vec3(0, 0.3f, 0), fw * 0.3f + rt * 0.6f + vec3(0, 0.5f, 0), 0.5f);
                parts.spray(vec3(M[3]) + fw * half * 0.7f + vec3(0, 0.3f, 0), fw * 0.3f - rt * 0.6f + vec3(0, 0.5f, 0), 0.5f);
            }
        }
    }
    // ---- airfield ----
    const float ya = world::kAirfieldHeight;
    if (glm::length(vec2(cam.x - 2300.f, cam.z + 1480.f)) < 2600.f) {
        for (const Parked& p : g_parked) {
            float dist = glm::length(p.pos - cam);
            if (dist > 1200.f) continue;
            model(list, "cessna", T(p.pos) * RY(p.yaw) * RY(PI), dist, p.tint);
            // wheel chocks + tie-down ropes
            box(list, T(p.pos + vec3(0, 0.1f, 0)) * RY(p.yaw) * T(vec3(0, 0, -1.2f)) * glm::scale(mat4(1), vec3(0.5f, 0.2f, 0.2f)), vec3(0.9f, 0.75f, 0.1f));
        }
        // windsock: striped tapered sleeve that swings downwind and droops in light air
        {
            vec3 base(1995.f, ya, -1468.f);
            if (!g_sleeve) {
                g_sleeve = std::make_unique<Mesh>(meshgen::cylinder(1.f, 1.f, 18, false, 0.82f).upload());
                g_pole = std::make_unique<Mesh>(meshgen::cylinder(1.f, 1.f, 10, true).upload());
            }
            alongY(list, g_pole.get(), base, vec3(0, 1, 0), vec3(0.07f, 6.f, 0.07f), vec3(0.85f));
            alongY(list, g_pole.get(), base + vec3(0, 5.75f, 0), vec3(0, 1, 0), vec3(0.5f, 0.05f, 0.5f), vec3(0.3f));
            float wa = ocean().windAngle + std::sin(g_t * 0.4f) * 0.15f;
            vec3 wd(std::cos(wa), 0, std::sin(wa));
            float lift = 0.55f + 0.35f * std::sin(g_t * 0.23f) + 0.08f * std::sin(g_t * 3.1f);
            vec3 dir = glm::normalize(wd * lift + vec3(0, -(1.f - lift) * 0.9f, 0));
            vec3 p = base + vec3(0, 5.8f, 0);
            for (int k = 0; k < 5; ++k) {
                float r = 0.4f * std::pow(0.82f, (float)k);
                vec3 flap = vec3(std::sin(g_t * 6.f + k * 1.3f), 0, std::cos(g_t * 5.f + k)) * (0.03f * (float)k);
                vec3 d2 = glm::normalize(dir + flap);
                alongY(list, g_sleeve.get(), p, d2, vec3(r, 0.75f, r), k % 2 ? vec3(0.95f) : vec3(1.f, 0.3f, 0.04f), true);
                p += d2 * 0.75f;
                dir = glm::normalize(dir + vec3(0, -0.07f * (1.f - lift), 0));
            }
        }
        // rotating beacon on the tower (green / white at night)
        if (night > 0.2f) {
            bool green = std::fmod(g_t, 2.f) < 1.f;
            float flash = std::pow(std::max(0.f, std::sin(std::fmod(g_t, 1.f) * PI)), 6.f);
            parts.addFrame(vec3(1853.f, ya + 19.6f, -1527.f), 1.2f + flash * 2.f, (green ? vec4(0.2f, 1.f, 0.4f, 0) : vec4(1.f, 1.f, 0.95f, 0)) * (0.5f + flash * 3.f), PShape::Soft, 0, 0, 0);
        }
        // circuit plane
        if (g_circ.visible) {
            float dist = glm::length(g_circ.pos - cam);
            vec3 F = g_circ.fwd;
            vec3 R = glm::normalize(glm::cross(F, vec3(0, 1, 0)));
            vec3 U = glm::cross(R, F);
            vec3 Ub = U * std::cos(g_circ.bank) - R * std::sin(g_circ.bank);
            mat4 M = basis(g_circ.pos, F, Ub);
            mat4 RM = M * RY(PI);
            if (const Model* pb = models::get("cessna_body"); pb && models::get("cessna_prop")) {
                model(list, "cessna_body", RM, dist);
                model(list, "cessna_prop", RM * T(vec3(-0.002f, 1.355f, 3.937f)) * RZ(g_circ.prop), dist);
            } else {
                model(list, "cessna", RM, dist);
            }
            // nav lights (wingtips ~5.5 m out at ~2.6 m up) + tail strobe, always on; a landing light near the ground at night
            vec3 o = g_circ.pos + Ub * 2.6f;
            vec3 Rb = glm::normalize(glm::cross(F, Ub));
            float sz = 0.3f + dist * 0.0015f;
            parts.addFrame(o - Rb * 5.5f, sz, vec4(1.f, 0.1f, 0.05f, 0) * 2.f, PShape::Soft, 0, 0, 0);
            parts.addFrame(o + Rb * 5.5f, sz, vec4(0.1f, 1.f, 0.3f, 0) * 2.f, PShape::Soft, 0, 0, 0);
            if (std::fmod(g_t, 1.2f) < 0.08f) parts.addFrame(o - F * 6.f + Ub * 0.4f, sz * 2.f, vec4(1, 1, 1, 0) * 4.f, PShape::Soft, 0, 0, 0);
            if (night > 0.3f && g_circ.pos.y - ya < 200.f)
                list.lights.push_back({vec4(g_circ.pos + F * 3.f + Ub * 1.f, 120.f), vec4(1.f, 0.95f, 0.85f, 30.f), vec4(glm::normalize(F - Ub * 0.15f), std::cos(0.35f))});
        }
    }
}

vec3 circuitPlanePos() { return g_circ.pos; }

}  // namespace worldlife
