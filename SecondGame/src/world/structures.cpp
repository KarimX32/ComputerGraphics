#include <string>
#include "world/structures.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <functional>
#include <memory>
#include <unordered_map>

#include "core/log.h"
#include "gfx/model.h"
#include "world/noise.h"
#include "world/worldgen.h"

using glm::vec2;
using glm::vec3;
using glm::vec4;

namespace structures {

namespace {

struct CellMeshes {
    WorldMeshData opaque, winLit, winDark, lampHeads, glow;
    Mesh mOpaque, mWinLit, mWinDark, mLamp, mGlow;
    vec3 bmin{1e9f}, bmax{-1e9f};
};

constexpr float kCell = 256.f;
std::unordered_map<int64_t, std::unique_ptr<CellMeshes>> g_cells;
std::vector<Building> g_buildings;
std::vector<Box> g_boxes;          // solid colliders
std::vector<Box> g_floors;         // walkable tops (piers, floors) - also solid
std::vector<Box> g_interiors;
std::vector<Box> g_clear;          // areas kept free of vegetation
std::vector<Lamp> g_lamps;
std::vector<TrafficLight> g_traffic;
std::map<std::string, std::pair<vec3, float>> g_anchors;
std::unordered_map<int64_t, std::vector<int>> g_boxGrid;  // 32 m grid -> indices into g_boxes
struct PlacedModel {
    const Model* m;
    glm::mat4 xf;
    vec3 c;
    float r;
    vec4 tint;
};
std::vector<PlacedModel> g_placed;  // real (baked) furniture / props
Mesh g_garageDoor;
float g_garageOpen = 0.f;
const vec3 kGarageDoorMin{619.f, 6.f, -909.25f};

int64_t ckey(int x, int z) { return ((int64_t)x << 32) ^ (uint32_t)z; }

CellMeshes& cellFor(float x, float z) {
    int cx = (int)std::floor(x / kCell), cz = (int)std::floor(z / kCell);
    auto& p = g_cells[ckey(cx, cz)];
    if (!p) p = std::make_unique<CellMeshes>();
    return *p;
}

glm::mat4 boxXf(vec3 mn, vec3 mx) {
    vec3 c = (mn + mx) * 0.5f;
    return glm::translate(glm::mat4(1), c);
}

// Adds a textured box (world AABB) to the cell's opaque mesh; optionally makes it solid.
void addBox(vec3 mn, vec3 mx, vec3 tint, int mat, bool solid = true, float uv = 0.5f, WorldMeshData* target = nullptr) {
    vec3 h = (mx - mn) * 0.5f;
    MeshData b = meshgen::box(h);
    CellMeshes& c = cellFor((mn.x + mx.x) * 0.5f, (mn.z + mx.z) * 0.5f);
    (target ? *target : c.opaque).add(b, boxXf(mn, mx), tint, mat, uv);
    c.bmin = glm::min(c.bmin, mn);
    c.bmax = glm::max(c.bmax, mx);
    if (solid) g_boxes.push_back({mn, mx});
}

void addMesh(const MeshData& m, const glm::mat4& xf, vec3 tint, int mat, float uv = 0.5f) {
    vec3 p = vec3(xf[3]);
    CellMeshes& c = cellFor(p.x, p.z);
    c.opaque.add(m, xf, tint, mat, uv);
    c.bmin = glm::min(c.bmin, p - vec3(30));
    c.bmax = glm::max(c.bmax, p + vec3(30));
}

// Places a baked model (metres, +Y up) at `p` turned by `yaw`; solid adds its rotated bounds as a collider.
void placeModel(const char* name, vec3 p, float yaw, float scale = 1.f, bool solid = true, vec3 tint = vec3(1)) {
    const Model* m = models::get(name);
    if (!m) return;
    glm::mat4 xf = glm::translate(glm::mat4(1), p) * glm::rotate(glm::mat4(1), yaw, vec3(0, 1, 0)) * glm::scale(glm::mat4(1), vec3(scale));
    vec3 mn(1e9f), mx(-1e9f);
    for (int i = 0; i < 8; ++i) {
        vec3 c((i & 1) ? m->bmax.x : m->bmin.x, (i & 2) ? m->bmax.y : m->bmin.y, (i & 4) ? m->bmax.z : m->bmin.z);
        vec3 w = vec3(xf * vec4(c, 1));
        mn = glm::min(mn, w);
        mx = glm::max(mx, w);
    }
    g_placed.push_back({m, xf, (mn + mx) * 0.5f, glm::length(mx - mn) * 0.5f, vec4(tint, 1)});
    if (solid) g_boxes.push_back({mn + vec3(0.04f, 0, 0.04f), mx - vec3(0.04f, 0, 0.04f)});
}

void addWindow(vec3 center, vec3 normal, float w, float h, bool lit) {
    vec3 side = glm::normalize(glm::cross(vec3(0, 1, 0), normal));
    vec3 half = glm::abs(side) * (w * 0.5f) + vec3(0, h * 0.5f, 0) + glm::abs(normal) * 0.04f;
    CellMeshes& c = cellFor(center.x, center.z);
    MeshData b = meshgen::box(half);
    (lit ? c.winLit : c.winDark).add(b, glm::translate(glm::mat4(1), center + normal * 0.05f), vec3(1), MAT_PLAIN, 1.f);
    // frame
    vec3 fh = glm::abs(side) * (w * 0.5f + 0.08f) + vec3(0, h * 0.5f + 0.08f, 0) + glm::abs(normal) * 0.03f;
    c.opaque.add(meshgen::box(fh), glm::translate(glm::mat4(1), center + normal * 0.02f), vec3(0.92f), MAT_PLAIN, 1.f);
}

void addLamp(vec3 base, vec2 armDir) {
    addBox(base + vec3(-0.08f, 0, -0.08f), base + vec3(0.08f, 6.5f, 0.08f), vec3(0.25f), MAT_RUST, true, 1.f);
    vec3 head = base + vec3(armDir.x * 1.4f, 6.4f, armDir.y * 1.4f);
    addBox(glm::min(base + vec3(0, 6.35f, 0), head) - vec3(0.05f), glm::max(base + vec3(0, 6.45f, 0), head) + vec3(0.05f), vec3(0.25f), MAT_RUST, false, 1.f);
    CellMeshes& c = cellFor(head.x, head.z);
    c.lampHeads.add(meshgen::box({0.35f, 0.08f, 0.2f}), glm::translate(glm::mat4(1), head - vec3(0, 0.05f, 0)), vec3(1), MAT_PLAIN, 1.f);
    g_lamps.push_back({head - vec3(0, 0.4f, 0), vec3(1.0f, 0.78f, 0.5f), 16.f, true});
}

// ---- buildings ----
const vec3 kStucco[] = {{0.93f, 0.88f, 0.78f}, {0.82f, 0.9f, 0.95f}, {0.95f, 0.82f, 0.72f}, {0.85f, 0.92f, 0.8f},
                        {0.98f, 0.95f, 0.9f},  {0.9f, 0.8f, 0.85f},  {0.78f, 0.82f, 0.88f}};
const vec3 kRoof[] = {{0.75f, 0.35f, 0.25f}, {0.45f, 0.45f, 0.48f}, {0.4f, 0.28f, 0.22f}, {0.3f, 0.32f, 0.38f}};

void addHouse(vec2 c, float w, float d, int floors, bool facesSouth, noise::Rng& r) {
    float y = world::height(c.x, c.y);
    float H = floors * 3.f;
    vec3 mn(c.x - w / 2, y - 0.5f, c.y - d / 2), mx(c.x + w / 2, y + H, c.y + d / 2);
    int style = r.irange(0, 9);
    int mat = style < 4 ? MAT_STUCCO : style < 7 ? MAT_BRICK : MAT_SIDING;
    vec3 tint = mat == MAT_BRICK ? vec3(r.range(0.85f, 1.05f)) : kStucco[r.irange(0, 6)] * (mat == MAT_PLANKS ? 1.25f : 1.f);
    addBox(mn, mx, tint, mat, true, 0.5f);
    // foundation band
    addBox(vec3(mn.x - 0.05f, y - 0.5f, mn.z - 0.05f), vec3(mx.x + 0.05f, y + 0.4f, mx.z + 0.05f), vec3(0.6f), MAT_CONCRETE, false);
    // roof
    MeshData roof = meshgen::gableRoof(w, d, 3.2f + w * 0.17f, 0.5f);
    glm::mat4 rx = glm::translate(glm::mat4(1), vec3(c.x, y + H, c.y));
    if (w < d) {  // ridge along the longer side
        roof = meshgen::gableRoof(d, w, 3.2f + d * 0.15f, 0.5f);
        rx = glm::rotate(rx, 1.5708f, vec3(0, 1, 0));
    }
    addMesh(roof, rx, kRoof[r.irange(0, 3)], (style % 3 == 0 ? MAT_SHINGLES : style % 3 == 1 ? MAT_ROOF : MAT_SLATE), 0.45f);
    // chimney
    if (r.f() < 0.5f) addBox(vec3(c.x + w * 0.25f, y + H, c.y - 0.4f), vec3(c.x + w * 0.25f + 0.8f, y + H + 3.f, c.y + 0.4f), vec3(0.8f), MAT_BRICK, false);
    // windows on all four sides
    float night = r.f();
    for (int f = 0; f < floors; ++f) {
        float wy = y + f * 3.f + 1.6f;
        for (int side = 0; side < 4; ++side) {
            vec3 n = side == 0 ? vec3(0, 0, 1) : side == 1 ? vec3(0, 0, -1) : side == 2 ? vec3(1, 0, 0) : vec3(-1, 0, 0);
            float len = side < 2 ? w : d;
            int count = std::max(1, (int)(len / 3.4f));
            for (int k = 0; k < count; ++k) {
                float t = (k + 0.5f) / count - 0.5f;
                vec3 pos = side < 2 ? vec3(c.x + t * len, wy, c.y + n.z * d / 2) : vec3(c.x + n.x * w / 2, wy, c.y + t * len);
                if (f == 0 && side == (facesSouth ? 0 : 1) && std::abs(t) < 0.12f) continue;  // door slot
                addWindow(pos, n, 1.2f, 1.3f, r.f() < 0.45f + night * 0.1f);
            }
        }
    }
    // door + porch on the street side
    float dz = facesSouth ? mx.z : mn.z;
    float s = facesSouth ? 1.f : -1.f;
    addBox(vec3(c.x - 0.55f, y, dz - 0.05f), vec3(c.x + 0.55f, y + 2.2f, dz + 0.08f * s + 0.05f), vec3(0.35f, 0.2f, 0.12f), MAT_PLANKS, false, 1.f);
    addBox(vec3(c.x - 1.8f, y, std::min(dz, dz + 2.f * s)), vec3(c.x + 1.8f, y + 0.25f, std::max(dz, dz + 2.f * s)), vec3(0.7f), MAT_CONCRETE, false);
    // path to the sidewalk
    float zEnd = dz + s * 9.f;
    addBox(vec3(c.x - 0.7f, y - 0.2f, std::min(dz, zEnd)), vec3(c.x + 0.7f, y + 0.05f, std::max(dz, zEnd)), vec3(0.75f), MAT_CONCRETE, false);

    Building b;
    b.min = vec2(mn.x, mn.z);
    b.max = vec2(mx.x, mx.z);
    b.baseY = y;
    b.height = H;
    b.type = BType::House;
    b.door = vec3(c.x, y, dz + s * 1.5f);
    b.facing = vec2(0, s);
    g_buildings.push_back(b);
}

// ---- walk-in shop interiors (local frame helpers, see Building::local) ----
void addLBox(const Building& b, float u0, float v0, float h0, float u1, float v1, float h1, vec3 tint, int mat, bool solid, float uv = 0.5f) {
    vec3 p = b.local(u0, v0, h0), q = b.local(u1, v1, h1);
    addBox(glm::min(p, q), glm::max(p, q), tint, mat, solid, uv);
}
void addLGlow(const Building& b, float u0, float v0, float h0, float u1, float v1, float h1, vec3 col) {
    vec3 p = b.local(u0, v0, h0), q = b.local(u1, v1, h1);
    vec3 mn = glm::min(p, q), mx = glm::max(p, q);
    cellFor(mn.x, mn.z).glow.add(meshgen::box((mx - mn) * 0.5f), glm::translate(glm::mat4(1), (mn + mx) * 0.5f), col, MAT_PLAIN, 1.f);
}
void addRow(Building& b, float u0, float v0, float u1, float v1, float h, float fu, float fv, RowType t) {
    b.rows.push_back({b.local(u0, v0, h), b.local(u1, v1, h), b.localDir(fu, fv), t});
}
// Shelving unit on the rectangle [u0,u1] x [v0,v1] (local), open toward (fu,fv): back panel, end posts,
// `levels` boards up to `top`, one display row per board. One collider for the whole unit.
void addShelfUnit(Building& b, float u0, float u1, float v0, float v1, float fu, float fv, int levels, float top, vec3 tint, RowType t = RowType::Shelf) {
    bool alongU = (u1 - u0) > (v1 - v0);
    const float th = 0.04f;
    // back panel on the side opposite the face
    if (alongU) {
        float vb = fv > 0 ? v0 : v1 - th;
        addLBox(b, u0, vb, 0, u1, vb + th, top, tint * 0.8f, MAT_PAINT, false, 1.f);
        addLBox(b, u0, v0, 0, u0 + th, v1, top, tint * 0.7f, MAT_PAINT, false, 1.f);
        addLBox(b, u1 - th, v0, 0, u1, v1, top, tint * 0.7f, MAT_PAINT, false, 1.f);
    } else {
        float ub = fu > 0 ? u0 : u1 - th;
        addLBox(b, ub, v0, 0, ub + th, v1, top, tint * 0.8f, MAT_PAINT, false, 1.f);
        addLBox(b, u0, v0, 0, u1, v0 + th, top, tint * 0.7f, MAT_PAINT, false, 1.f);
        addLBox(b, u0, v1 - th, 0, u1, v1, top, tint * 0.7f, MAT_PAINT, false, 1.f);
    }
    for (int k = 0; k < levels; ++k) {
        float h = 0.12f + k * (top - 0.35f) / std::max(1, levels - 1);
        addLBox(b, u0, v0, h - 0.03f, u1, v1, h, tint, MAT_PAINT, false, 1.f);
        if (alongU) addRow(b, u0 + 0.25f, (v0 + v1) * 0.5f, u1 - 0.25f, (v0 + v1) * 0.5f, h, fu, fv, t);
        else addRow(b, (u0 + u1) * 0.5f, v0 + 0.25f, (u0 + u1) * 0.5f, v1 - 0.25f, h, fu, fv, t);
    }
    vec3 p = b.local(u0, v0, 0), q = b.local(u1, v1, top);
    g_boxes.push_back({glm::min(p, q), glm::max(p, q)});
}
// Table / counter / ice display with a top surface row.
void addTable(Building& b, float u0, float u1, float v0, float v1, float h, vec3 tint, int mat, vec3 topTint, int topMat, RowType t, float fu = 0, float fv = -1) {
    addLBox(b, u0 + 0.05f, v0 + 0.05f, 0, u1 - 0.05f, v1 - 0.05f, h - 0.06f, tint, mat, true, 1.f);
    addLBox(b, u0, v0, h - 0.06f, u1, v1, h, topTint, topMat, false, 1.f);
    bool alongU = (u1 - u0) > (v1 - v0);
    if (alongU) addRow(b, u0 + 0.35f, (v0 + v1) * 0.5f, u1 - 0.35f, (v0 + v1) * 0.5f, h, fu, fv, t);
    else addRow(b, (u0 + u1) * 0.5f, v0 + 0.35f, (u0 + u1) * 0.5f, v1 - 0.35f, h, fu, fv, t);
}
void placeL(const Building& b, const char* model, float u, float v, float h, float yaw, float scale = 1.f, bool solid = true) {
    placeModel(model, b.local(u, v, h), yaw, scale, solid);
}

struct KeeperDef {
    ShopKind k;
    const char* name;
    const char* avatar;
};
const KeeperDef kKeepers[] = {
    {ShopKind::Grocery, "Maria", "Female_Adult_02"},     {ShopKind::DiveShop, "Dave", "Male_Adult_01"},
    {ShopKind::BaitTackle, "Hank", "Male_Adult_08"},     {ShopKind::GunShop, "Bo", "Male_Adult_05"},
    {ShopKind::PawnShop, "Lenny", "Business_Male_01"},   {ShopKind::FishMarket, "Rosa", "Female_Adult_04"},
    {ShopKind::Restaurant, "Gus", "Male_Adult_02"},      {ShopKind::Aquarium, "Dr. Reyes", "Female_Adult_01"},
    {ShopKind::Hardware, "Walt", "Delivery_Male_01"},    {ShopKind::FlightSchool, "Captain Ortiz", "Pilot_Male_01"},
};

// Hollow shell + themed fittings. The front wall keeps the storefront look outside; inside: painted lining,
// a dropped ceiling with light panels, a counter with the shopkeeper behind it, and displays per shop type.
void buildInterior(Building& b, float H, bool brick, vec3 signColor) {
    const ShopKind k = b.shop;
    const float w = b.w, d = b.d, t = 0.3f, ceil = 3.8f;
    const float W2 = std::min(w * 0.5f - t, 7.6f), Dk = std::min(d - t, 12.5f);  // the shop room; the rest of the shell is the storeroom
    const float dw = 1.7f, dh = 3.0f;  // doorway half width, height
    vec3 outer = brick ? vec3(0.95f) : glm::mix(vec3(0.93f, 0.92f, 0.88f), signColor, 0.12f);
    int outerMat = brick ? MAT_BRICK : MAT_STUCCO;
    // shell
    addLBox(b, -w / 2, 0, -3.f, -dw, t, H, outer, outerMat, true);
    addLBox(b, dw, 0, -3.f, w / 2, t, H, outer, outerMat, true);
    addLBox(b, -dw, 0, dh, dw, t, H, outer, outerMat, true);
    addLBox(b, -w / 2, d - t, -3.f, w / 2, d, H, outer, outerMat, true);
    addLBox(b, -w / 2, t, -3.f, -w / 2 + t, d - t, H, outer, outerMat, true);
    addLBox(b, w / 2 - t, t, -3.f, w / 2, d - t, H, outer, outerMat, true);
    // room walls inside the shell (storeroom beyond them), a roof slab over everything
    if (W2 < w * 0.5f - t - 0.1f) {
        addLBox(b, -w / 2 + t, t, -0.5f, -W2, Dk + 0.25f, H, vec3(0.8f), MAT_PAINT, true, 1.f);
        addLBox(b, W2, t, -0.5f, w / 2 - t, Dk + 0.25f, H, vec3(0.8f), MAT_PAINT, true, 1.f);
    }
    if (Dk < d - t - 0.1f) addLBox(b, -w / 2 + t, Dk, -0.5f, w / 2 - t, d - t, H, vec3(0.8f), MAT_PAINT, true, 1.f);
    // door frame
    addLBox(b, -dw - 0.12f, -0.06f, 0, -dw, t + 0.06f, dh, vec3(0.25f), MAT_PLAIN, false, 1.f);
    addLBox(b, dw, -0.06f, 0, dw + 0.12f, t + 0.06f, dh, vec3(0.25f), MAT_PLAIN, false, 1.f);
    addLBox(b, -dw - 0.12f, -0.06f, dh - 0.12f, dw + 0.12f, t + 0.06f, dh, vec3(0.25f), MAT_PLAIN, false, 1.f);
    // floor (walkable), lining, ceiling
    bool wet = k == ShopKind::FishMarket || k == ShopKind::Aquarium;
    int floorMat = wet ? MAT_TILES : (k == ShopKind::Hardware ? MAT_GARAGEFLOOR : MAT_WOODFLOOR);
    vec3 floorTint = k == ShopKind::Aquarium ? vec3(0.35f, 0.4f, 0.48f) : wet ? vec3(0.85f, 0.9f, 0.92f) : vec3(1.f);
    {
        vec3 p = b.local(-W2, t - 0.02f, -0.5f), q = b.local(W2, Dk, 0.08f);
        addBox(glm::min(p, q), glm::max(p, q), floorTint, floorMat, false, 0.5f);
        g_floors.push_back({glm::min(p, q), glm::max(p, q)});
    }
    vec3 paint = k == ShopKind::GunShop ? vec3(0.55f, 0.42f, 0.3f) : k == ShopKind::Aquarium ? vec3(0.12f, 0.16f, 0.24f)
               : k == ShopKind::PawnShop ? vec3(0.45f, 0.2f, 0.18f) : glm::mix(vec3(0.95f, 0.93f, 0.88f), signColor, 0.18f);
    int liningMat = wet && k != ShopKind::Aquarium ? MAT_TILES : k == ShopKind::GunShop ? MAT_PLANKS : MAT_PAINT;
    const float L = 0.02f;
    addLBox(b, -W2, Dk - L, 0.08f, W2, Dk, ceil, paint, liningMat, false, 1.f);
    addLBox(b, -W2, t, 0.08f, -W2 + L, Dk, ceil, paint, liningMat, false, 1.f);
    addLBox(b, W2 - L, t, 0.08f, W2, Dk, ceil, paint, liningMat, false, 1.f);
    addLBox(b, -W2, t, 0.08f, -dw, t + L, ceil, paint, liningMat, false, 1.f);
    addLBox(b, dw, t, 0.08f, W2, t + L, ceil, paint, liningMat, false, 1.f);
    addLBox(b, -W2, t, dh, W2, t + L, ceil, paint, liningMat, false, 1.f);
    addLBox(b, -W2, t, ceil, W2, Dk, ceil + 0.2f, vec3(0.92f), MAT_PAINT, false, 1.f);
    // skirting
    addLBox(b, -W2, Dk - 0.04f, 0.08f, W2, Dk, 0.22f, paint * 0.45f, MAT_PAINT, false, 1.f);
    // ceiling light panels + lights
    vec3 lightCol = k == ShopKind::Aquarium ? vec3(0.55f, 0.75f, 1.f) : k == ShopKind::GunShop || k == ShopKind::PawnShop || k == ShopKind::Restaurant ? vec3(1.f, 0.82f, 0.6f) : vec3(1.f, 0.95f, 0.88f);
    int nl = std::max(2, (int)(Dk / 6.f));
    for (int i = 0; i < nl; ++i) {
        float v = Dk * (i + 0.6f) / (nl + 0.2f);
        for (float u : {-w * 0.22f, w * 0.22f}) {
            addLGlow(b, u - 0.9f, v - 0.35f, ceil - 0.05f, u + 0.9f, v + 0.35f, ceil, lightCol);
            g_lamps.push_back({b.local(u, v, ceil - 1.1f), lightCol, std::max(10.f, W2 * 1.5f), false});
        }
    }
    {
        vec3 p = b.local(-W2, t, -0.5f), q = b.local(W2, Dk, ceil);
        g_interiors.push_back({glm::min(p, q), glm::max(p, q)});
    }
    // doormat
    addLBox(b, -1.2f, t + 0.1f, 0.08f, 1.2f, t + 1.3f, 0.1f, signColor * 0.4f, MAT_PLAIN, false, 1.f);

    // ---- counter + keeper ----
    const float cw = std::min(3.4f, (2.f * W2) * 0.22f);
    const vec3 wood(0.55f, 0.38f, 0.24f), darkWood(0.32f, 0.2f, 0.12f), metal(0.75f, 0.77f, 0.8f);
    const vec3 ice(0.86f, 0.93f, 0.98f);
    float cv0 = Dk - 3.9f, cv1 = Dk - 3.1f;
    if (Dk < 10.f) cv0 = Dk - 3.4f, cv1 = Dk - 2.7f;
    if (k == ShopKind::FishMarket) {
        addTable(b, -(2.f * W2) * 0.3f, (2.f * W2) * 0.3f, cv0 - 0.4f, cv1, 1.0f, metal, MAT_PLAIN, ice, MAT_PLAIN, RowType::Ice);
        addLGlow(b, -(2.f * W2) * 0.3f, cv0 - 0.42f, 0.95f, (2.f * W2) * 0.3f, cv0 - 0.4f, 1.0f, vec3(0.6f, 0.85f, 1.f));  // lit lip
    } else if (k == ShopKind::GunShop || k == ShopKind::PawnShop) {
        addTable(b, -cw, cw, cv0, cv1, 1.0f, darkWood, MAT_PLAIN, vec3(0.15f, 0.12f, 0.1f), MAT_PLAIN, RowType::Case);
        addLGlow(b, -cw, cv0 - 0.02f, 0.92f, cw, cv0, 0.98f, vec3(1.f, 0.85f, 0.55f));
    } else {
        addTable(b, -cw, cw, cv0, cv1, 1.0f, k == ShopKind::Grocery || k == ShopKind::Hardware ? vec3(0.85f) : wood, MAT_PLAIN, darkWood, MAT_PLAIN, RowType::Table);
    }
    b.keeper = b.local(0, (cv1 + Dk - 0.7f) * 0.5f, 0.08f);
    b.counter = b.local(0, cv0 - 1.4f, 0.08f);
    for (const KeeperDef& kd : kKeepers)
        if (kd.k == k) b.keeperName = kd.name, b.keeperAvatar = kd.avatar;
    // back-wall shelves behind the keeper
    if (k != ShopKind::GunShop && k != ShopKind::Aquarium)
        addShelfUnit(b, -cw - 1.5f, cw + 1.5f, Dk - 0.55f, Dk, 0, -1, 4, 2.5f, k == ShopKind::PawnShop ? darkWood : wood);
    // sign board above the back shelves (shop colour)
    addLGlow(b, -cw - 1.5f, Dk - 0.05f, 3.05f, cw + 1.5f, Dk - 0.03f, 3.25f, signColor * 0.8f);

    const float sideV0 = 1.6f, sideV1 = std::max(sideV0 + 2.f, cv0 - 1.2f);
    switch (k) {
    case ShopKind::Grocery:
    case ShopKind::Hardware: {
        vec3 sc = k == ShopKind::Grocery ? vec3(0.9f) : vec3(0.75f, 0.45f, 0.2f);
        addShelfUnit(b, -W2, -W2 + 0.55f, sideV0, sideV1, 1, 0, 5, 2.2f, sc);
        addShelfUnit(b, W2 - 0.55f, W2, sideV0, sideV1, -1, 0, 5, 2.2f, sc);
        for (float uc : {-(2.f * W2) * 0.2f, (2.f * W2) * 0.2f}) {  // double-sided gondolas
            addShelfUnit(b, uc - 0.55f, uc, 3.f, sideV1 - 1.5f, -1, 0, 4, 1.7f, sc);
            addShelfUnit(b, uc, uc + 0.55f, 3.f, sideV1 - 1.5f, 1, 0, 4, 1.7f, sc);
        }
        if (k == ShopKind::Grocery) {  // fridge glow along the left wall top
            addLGlow(b, -W2 + 0.02f, sideV0, 2.25f, -W2 + 0.05f, sideV1, 2.35f, vec3(0.75f, 0.9f, 1.f));
            placeL(b, "bananas", (2.f * W2) * 0.2f + 1.2f, 2.f, 0.08f, 0.3f, 1.f, false);
        } else {
            placeL(b, "propane_tank", -(2.f * W2) * 0.2f, 1.6f, 0.08f, 0.f);
            placeL(b, "metal_tool_chest", (2.f * W2) * 0.2f + 1.3f, 2.f, 0.08f, 1.2f);
            addRow(b, W2 - 0.1f, sideV0, W2 - 0.1f, sideV1, 2.6f, -1, 0, RowType::Hang);
        }
        break;
    }
    case ShopKind::FishMarket: {
        // ice island in the middle, hanging catch on rails, crates and barrels
        float vm = sideV1 * 0.5f + 0.8f;
        addTable(b, -2.6f, 2.6f, vm - 0.8f, vm + 0.8f, 0.95f, metal, MAT_PLAIN, ice, MAT_PLAIN, RowType::Ice, 0, -1);
        addRow(b, -2.2f, vm + 0.4f, 2.2f, vm + 0.4f, 0.95f, 0, 1, RowType::Ice);
        addLBox(b, -cw - 1.f, Dk - 0.6f, 2.55f, cw + 1.f, Dk - 0.55f, 2.6f, metal, MAT_PLAIN, false, 1.f);  // rail
        addRow(b, -W2 + 0.3f, sideV0, -W2 + 0.3f, sideV1, 2.5f, 1, 0, RowType::Hang);
        addLBox(b, -W2, sideV0, 2.52f, -W2 + 0.4f, sideV1, 2.56f, metal, MAT_PLAIN, false, 1.f);
        addTable(b, W2 - 1.2f, W2, sideV0, sideV1, 0.9f, metal, MAT_PLAIN, ice, MAT_PLAIN, RowType::Ice, -1, 0);
        placeL(b, "wooden_crate_01", -W2 + 0.8f, Dk - 1.f, 0.08f, 0.2f);
        placeL(b, "plastic_crate_01", W2 - 0.7f, Dk - 0.9f, 0.08f, 0.f);
        placeL(b, "wooden_barrels_01", -W2 + 1.f, sideV0 - 0.3f, 0.08f, 0.6f);
        placeL(b, "lifebuoy", 0.f, Dk - 0.08f, 3.2f, 0.f, 1.f, false);
        // outside: a fish-drying rack and crates by the door
        addLBox(b, -(2.f * W2) * 0.42f, -3.2f, 0, -(2.f * W2) * 0.42f + 0.1f, -3.1f, 2.4f, darkWood, MAT_BARK, true, 1.f);
        addLBox(b, -(2.f * W2) * 0.18f, -3.2f, 0, -(2.f * W2) * 0.18f + 0.1f, -3.1f, 2.4f, darkWood, MAT_BARK, true, 1.f);
        addLBox(b, -(2.f * W2) * 0.42f, -3.2f, 2.3f, -(2.f * W2) * 0.18f + 0.1f, -3.1f, 2.4f, darkWood, MAT_BARK, false, 1.f);
        addRow(b, -(2.f * W2) * 0.4f, -3.15f, -(2.f * W2) * 0.2f, -3.15f, 2.3f, 0, -1, RowType::Outdoor);
        placeL(b, "wooden_crate_01", (2.f * W2) * 0.3f, -2.2f, 0.f, 0.4f);
        placeL(b, "wooden_crate_01", (2.f * W2) * 0.3f + 1.1f, -2.4f, 0.f, -0.3f);
        placeL(b, "wooden_barrels_01", (2.f * W2) * 0.42f, -1.6f, 0.f, 0.f);
        break;
    }
    case ShopKind::BaitTackle: {
        addRow(b, -W2 + 0.25f, sideV0, -W2 + 0.25f, sideV1, 0.1f, 1, 0, RowType::Floor);  // rod rack
        addLBox(b, -W2, sideV0, 1.4f, -W2 + 0.35f, sideV1, 1.45f, wood, MAT_PLAIN, false, 1.f);
        addShelfUnit(b, W2 - 0.55f, W2, sideV0, sideV1, -1, 0, 4, 2.f, wood);
        addTable(b, -1.5f, 1.5f, 3.f, 4.6f, 0.9f, wood, MAT_PLAIN, darkWood, MAT_PLAIN, RowType::Table, 0, -1);
        addLGlow(b, W2 - 0.03f, sideV0, 2.1f, W2 - 0.02f, sideV1, 2.2f, vec3(0.6f, 0.9f, 1.f));  // bait fridge light
        placeL(b, "life_jacket", 1.8f, Dk - 0.15f, 2.7f, 0.f, 1.f, false);
        break;
    }
    case ShopKind::GunShop: {
        // back wall: three horizontal rifle racks; side walls: bows, knives, ammo
        addLBox(b, -cw - 1.f, Dk - 0.12f, 1.1f, cw + 1.f, Dk, 2.9f, darkWood, MAT_PLANKS, false, 1.f);
        for (float h : {1.35f, 1.9f, 2.45f}) {
            addRow(b, -cw - 0.4f, Dk - 0.2f, cw + 0.4f, Dk - 0.2f, h, 0, -1, RowType::Rack);
            addLBox(b, -cw - 0.8f, Dk - 0.3f, h - 0.1f, cw + 0.8f, Dk - 0.12f, h - 0.06f, wood, MAT_PLAIN, false, 1.f);
        }
        addShelfUnit(b, W2 - 0.55f, W2, sideV0, sideV1, -1, 0, 4, 2.2f, darkWood);
        addLBox(b, -W2, sideV0, 1.25f, -W2 + 0.1f, sideV1, 3.0f, darkWood, MAT_PLANKS, false, 1.f);
        for (float h : {1.6f, 2.15f, 2.7f}) {
            addRow(b, -W2 + 0.2f, sideV0 + 0.3f, -W2 + 0.2f, sideV1 - 0.3f, h, 1, 0, RowType::Rack);
            addLBox(b, -W2, sideV0 + 0.2f, h - 0.1f, -W2 + 0.3f, sideV1 - 0.2f, h - 0.06f, wood, MAT_PLAIN, false, 1.f);
        }
        addLBox(b, -W2, sideV0, 0.9f, -W2 + 0.6f, sideV1, 1.f, darkWood, MAT_PLAIN, true, 1.f);
        addRow(b, -W2 + 0.3f, sideV0 + 0.3f, -W2 + 0.3f, sideV1 - 0.3f, 1.f, 1, 0, RowType::Table);
        addTable(b, -1.3f, 1.3f, 3.2f, 4.4f, 0.95f, darkWood, MAT_PLAIN, vec3(0.12f, 0.1f, 0.08f), MAT_PLAIN, RowType::Case, 0, -1);
        addLGlow(b, -1.3f, 3.18f, 0.88f, 1.3f, 3.2f, 0.93f, vec3(1.f, 0.85f, 0.55f));
        placeL(b, "ammo_box", W2 - 1.2f, sideV1 + 0.3f, 0.08f, 0.3f);
        placeL(b, "wooden_barrels_01", -W2 + 0.8f, Dk - 0.9f, 0.08f, 0.f);
        // outside: a porch bench and barrels
        placeL(b, "wooden_barrels_01", (2.f * W2) * 0.38f, -1.8f, 0.f, 0.4f);
        break;
    }
    case ShopKind::DiveShop: {
        addRow(b, -W2 + 0.3f, sideV0, -W2 + 0.3f, sideV1, 0.08f, 1, 0, RowType::Floor);  // tanks
        addRow(b, W2 - 0.12f, sideV0, W2 - 0.12f, sideV1, 2.4f, -1, 0, RowType::Hang);   // masks, guns
        addRow(b, W2 - 0.12f, sideV0, W2 - 0.12f, sideV1, 1.5f, -1, 0, RowType::Hang);
        addLBox(b, W2 - 0.08f, sideV0, 0.5f, W2, sideV1, 2.8f, vec3(0.2f, 0.4f, 0.6f), MAT_PAINT, false, 1.f);  // pegboard
        addTable(b, -1.6f, 1.6f, 3.f, 4.6f, 0.9f, vec3(0.9f), MAT_PLAIN, vec3(0.15f, 0.35f, 0.6f), MAT_PLAIN, RowType::Table, 0, -1);
        placeL(b, "treasure_chest", (2.f * W2) * 0.22f, 2.4f, 0.08f, -0.4f, 1.f);
        placeL(b, "lifebuoy", -cw - 2.f, Dk - 0.08f, 2.9f, 0.f, 1.f, false);
        break;
    }
    case ShopKind::PawnShop: {
        for (float uc : {-(2.f * W2) * 0.2f, (2.f * W2) * 0.2f}) {
            addTable(b, uc - 1.4f, uc + 1.4f, 4.f, 5.f, 0.95f, darkWood, MAT_PLAIN, vec3(0.2f, 0.05f, 0.06f), MAT_PLAIN, RowType::Case, 0, -1);
            addLGlow(b, uc - 1.4f, 3.98f, 0.88f, uc + 1.4f, 4.f, 0.93f, vec3(1.f, 0.85f, 0.55f));
        }
        addShelfUnit(b, -W2, -W2 + 0.55f, sideV0, sideV1, 1, 0, 4, 2.3f, darkWood);
        addRow(b, W2 - 0.12f, sideV0, W2 - 0.12f, sideV1, 2.0f, -1, 0, RowType::Rack);
        placeL(b, "television_02", W2 - 0.9f, sideV1 - 0.5f, 0.08f, -1.57f);
        placeL(b, "garden_gnome", -(2.f * W2) * 0.2f, 2.2f, 0.08f, 3.14f, 1.f, false);
        placeL(b, "treasure_chest", (2.f * W2) * 0.2f + 2.2f, 2.f, 0.08f, 0.5f);
        placeL(b, "sofa_02", W2 - 1.f, sideV0 + 1.2f, 0.08f, -1.57f);
        break;
    }
    case ShopKind::Restaurant: {
        for (int i = 0; i < 4; ++i)
            placeL(b, "outdoor_table_chair_set_01", (i % 2 ? 1.f : -1.f) * (2.f * W2) * 0.25f, 3.5f + (i / 2) * 4.5f, 0.08f, 0.3f * i);
        addShelfUnit(b, -W2, -W2 + 0.4f, sideV0, sideV1, 1, 0, 3, 2.f, wood);
        placeL(b, "potted_plant_01", W2 - 0.8f, 1.2f, 0.08f, 0.f);
        placeL(b, "potted_plant_01", -W2 + 0.8f, cv0 - 0.6f, 0.08f, 0.f);
        placeL(b, "ceiling_fan", 0.f, Dk * 0.35f, ceil - 0.05f, 0.f, 1.f, false);
        break;
    }
    case ShopKind::Aquarium: {
        // glowing tanks along both walls and a big central tank; the fish are animated by game code
        for (int s = -1; s <= 1; s += 2) {
            float u0 = s < 0 ? -W2 : W2 - 1.2f, u1 = s < 0 ? -W2 + 1.2f : W2;
            addLBox(b, u0, sideV0, 0.08f, u1, sideV1, 0.6f, vec3(0.1f), MAT_PLAIN, true, 1.f);
            for (int g = 0; g < 4; ++g)  // backlight: deep blue below, brighter toward the surface
                addLGlow(b, s < 0 ? -W2 + 0.02f : W2 - 0.04f, sideV0 + 0.1f, 0.6f + g * 0.6f, s < 0 ? -W2 + 0.04f : W2 - 0.02f, sideV1 - 0.1f, 1.2f + g * 0.6f,
                         glm::mix(vec3(0.02f, 0.12f, 0.3f), vec3(0.15f, 0.5f, 0.65f), g / 3.f));
            addLBox(b, u0, sideV0, 3.f, u1, sideV1, 3.2f, vec3(0.1f), MAT_PLAIN, false, 1.f);
            addLBox(b, u0, sideV0, 0.6f, u1, sideV0 + 0.1f, 3.f, vec3(0.1f), MAT_PLAIN, false, 1.f);
            addLBox(b, u0, sideV1 - 0.1f, 0.6f, u1, sideV1, 3.f, vec3(0.1f), MAT_PLAIN, false, 1.f);
            vec3 p = b.local(u0, sideV0, 0), q = b.local(u1, sideV1, 3.2f);
            g_boxes.push_back({glm::min(p, q), glm::max(p, q)});
            addRow(b, (u0 + u1) * 0.5f, sideV0 + 0.4f, (u0 + u1) * 0.5f, sideV1 - 0.4f, 1.8f, (float)-s, 0, RowType::Floor);
        }
        float vm = sideV1 * 0.5f + 0.8f;
        addLBox(b, -2.2f, vm - 1.2f, 0.08f, 2.2f, vm + 1.2f, 0.5f, vec3(0.1f), MAT_PLAIN, true, 1.f);
        addLGlow(b, -2.f, vm - 1.f, 0.5f, 2.f, vm + 1.f, 0.55f, vec3(0.3f, 0.26f, 0.17f));
        for (float pu : {-2.15f, 2.05f})
            for (float pv : {vm - 1.2f, vm + 1.1f}) addLBox(b, pu, pv, 0.5f, pu + 0.1f, pv + 0.1f, 2.4f, vec3(0.12f), MAT_PLAIN, false, 1.f);
        addLGlow(b, -2.15f, vm - 1.2f, 2.38f, 2.15f, vm + 1.2f, 2.4f, vec3(0.2f, 0.5f, 0.7f));
        addLBox(b, -2.2f, vm - 1.2f, 2.4f, 2.2f, vm + 1.2f, 2.6f, vec3(0.1f), MAT_PLAIN, true, 1.f);
        addRow(b, -1.6f, vm, 1.6f, vm, 1.4f, 0, -1, RowType::Floor);
        { vec3 p = b.local(-2.2f, vm - 1.2f, 0), q = b.local(2.2f, vm + 1.2f, 2.6f); g_boxes.push_back({glm::min(p, q), glm::max(p, q)}); }
        break;
    }
    case ShopKind::FlightSchool: {
        placeL(b, "cessna", -(2.f * W2) * 0.25f, 2.4f, 1.15f, 0.7f, 0.07f, false);  // scale model on a plinth
        addLBox(b, -(2.f * W2) * 0.25f - 0.4f, 2.0f, 0.08f, -(2.f * W2) * 0.25f + 0.4f, 2.8f, 1.1f, vec3(0.9f), MAT_PLAIN, true, 1.f);
        addLGlow(b, W2 - 0.03f, 1.5f, 1.2f, W2 - 0.02f, 4.5f, 2.6f, vec3(0.75f, 0.85f, 0.95f));  // chart board
        placeL(b, "dining_chair_02", (2.f * W2) * 0.2f, 2.f, 0.08f, 0.5f);
        placeL(b, "dining_chair_02", (2.f * W2) * 0.2f + 1.f, 2.f, 0.08f, -0.4f);
        placeL(b, "potted_plant_01", -W2 + 0.6f, 1.f, 0.08f, 0.f);
        break;
    }
    default: break;
    }
    b.w = 2.f * W2;
    b.d = Dk;
}

float maxHeight(vec2 c, float hw, float hd) {
    float y = -1e9f;
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 6; ++j) y = std::max(y, world::height(c.x - hw + 2 * hw * i / 6.f, c.y - hd + 2 * hd * j / 6.f));
    return y;
}

void addShop(vec2 c, float w, float d, bool facesSouth, ShopKind kind, const std::string& name, vec3 signColor) {
    float y = world::height(c.x, c.y);
    if (kind != ShopKind::None && kind != ShopKind::Police && kind != ShopKind::GasStation) y = std::max(y, maxHeight(c, w * 0.5f, d * 0.5f) + 0.02f);
    float H = 6.5f;
    vec3 mn(c.x - w / 2, y - 0.5f, c.y - d / 2), mx(c.x + w / 2, y + H, c.y + d / 2);
    bool brick = (std::hash<std::string>{}(name) & 1) != 0;
    float s = facesSouth ? 1.f : -1.f;
    float fz = facesSouth ? mx.z : mn.z;
    Building b;
    b.min = vec2(mn.x, mn.z);
    b.max = vec2(mx.x, mx.z);
    b.baseY = y;
    b.height = H;
    b.type = kind == ShopKind::Police ? BType::Police : BType::Shop;
    b.shop = kind;
    b.name = name;
    b.door = vec3(c.x, y, fz + s * 2.f);
    b.facing = vec2(0, s);
    b.walkIn = kind != ShopKind::None && kind != ShopKind::Police && kind != ShopKind::GasStation;
    b.w = w;
    b.d = d;
    b.front = vec3(c.x, y, fz);
    if (b.walkIn) buildInterior(b, H, brick, signColor);
    else addBox(mn, mx, brick ? vec3(0.95f) : glm::mix(vec3(0.93f, 0.92f, 0.88f), signColor, 0.12f), brick ? MAT_BRICK : MAT_STUCCO, true);
    addBox(vec3(mn.x - 0.3f, y + H, mn.z - 0.3f), vec3(mx.x + 0.3f, y + H + 0.6f, mx.z + 0.3f), vec3(0.5f), MAT_CONCRETE, false);
    // storefront glass + sign band
    for (int k = 0; k < 4; ++k) {
        float x = c.x - w * 0.36f + k * w * 0.24f;
        if (k == 1 || k == 2) continue;
        addWindow(vec3(x, y + 1.8f, fz), vec3(0, 0, s), w * 0.2f, 2.6f, true);
    }
    // glass door (walk-in shops have an open doorway instead)
    if (!b.walkIn) addWindow(vec3(c.x, y + 1.3f, fz), vec3(0, 0, s), 2.2f, 2.5f, true);
    CellMeshes& cm = cellFor(c.x, c.y);
    cm.lampHeads.add(meshgen::box({w * 0.42f, 0.8f, 0.12f}), glm::translate(glm::mat4(1), vec3(c.x, y + 4.4f, fz + s * 0.2f)), signColor, MAT_PLAIN, 1.f);
    // awning
    addBox(vec3(c.x - w * 0.45f, y + 3.2f, std::min(fz, fz + 2.5f * s)), vec3(c.x + w * 0.45f, y + 3.4f, std::max(fz, fz + 2.5f * s)),
           signColor * 0.6f, MAT_PLAIN, false);
    g_lamps.push_back({vec3(c.x, y + 3.f, fz + s * 1.8f), signColor * 0.5f + vec3(0.5f), 9.f, true});
    g_buildings.push_back(b);
}

void addGasStation(vec2 c, bool facesSouth, const std::string& name, float y = -1e9f) {
    if (y < -1e8f) y = world::height(c.x, c.y);
    float s = facesSouth ? 1.f : -1.f;
    // level the lot (forecourt + shop behind it); terrain blends back around it
    world::addPad({c.x - 24.f, std::min(c.y - 18.f, c.y - s * 31.f), c.x + 24.f, std::max(c.y + 18.f, c.y - s * 31.f)}, y, 12.f);
    // forecourt slab
    addBox(vec3(c.x - 22, y - 3.f, c.y - 16), vec3(c.x + 22, y + 0.05f, c.y + 16), vec3(0.7f), MAT_CONCRETE, false, 0.3f);
    g_clear.push_back({vec3(c.x - 26, 0, c.y - 20), vec3(c.x + 26, 0, c.y + 20)});
    // canopy on 4 posts
    for (int px = -1; px <= 1; px += 2)
        for (int pz = -1; pz <= 1; pz += 2)
            addBox(vec3(c.x + px * 9 - 0.25f, y, c.y + pz * 5 - 0.25f), vec3(c.x + px * 9 + 0.25f, y + 5.2f, c.y + pz * 5 + 0.25f), vec3(0.9f), MAT_PLAIN, true);
    addBox(vec3(c.x - 12, y + 5.2f, c.y - 7), vec3(c.x + 12, y + 6.0f, c.y + 7), vec3(0.95f, 0.95f, 0.95f), MAT_PLAIN, false);
    CellMeshes& cm = cellFor(c.x, c.y);
    cm.lampHeads.add(meshgen::box({12.f, 0.2f, 7.f}), glm::translate(glm::mat4(1), vec3(c.x, y + 6.1f, c.y)), vec3(0.9f, 0.15f, 0.1f), MAT_PLAIN, 1.f);
    // pumps
    for (int k = -1; k <= 1; k += 2) {
        addBox(vec3(c.x + k * 4 - 0.5f, y, c.y - 0.4f), vec3(c.x + k * 4 + 0.5f, y + 1.8f, c.y + 0.4f), vec3(0.85f, 0.2f, 0.15f), MAT_PLAIN, true);
        addBox(vec3(c.x + k * 4 - 1.2f, y, c.y - 1.f), vec3(c.x + k * 4 + 1.2f, y + 0.2f, c.y + 1.f), vec3(0.6f), MAT_CONCRETE, false);
        g_lamps.push_back({vec3(c.x + k * 6, y + 4.8f, c.y), vec3(1.0f, 0.95f, 0.85f), 14.f, false});
    }
    // store
    addShop(vec2(c.x, c.y - s * 24.f), 18.f, 10.f, facesSouth, ShopKind::GasStation, name, vec3(0.9f, 0.2f, 0.1f));
    g_buildings.back().door = vec3(c.x, y, c.y);  // pay at the pumps
    g_buildings.back().type = BType::Gas;
    std::string key = name;
    for (char& ch : key) ch = ch == ' ' ? '_' : (char)std::tolower((unsigned char)ch);
    g_anchors[key] = {vec3(c.x, y, c.y), 0.f};  // e.g. "seaside_gas"
}

// The player's house: walkable interior + garage. See anchors.
void addPlayerHouse() {
    const float y0 = world::kTownHeight;
    const float x0 = 604.f, x1 = 618.f, xg = 627.f, z0 = -921.f, z1 = -909.f;
    const float H = 3.2f, t = 0.2f;
    // Coastal clapboard house: painted siding outside, plaster inside, oak floors, tiled wet rooms.
    vec3 wall = vec3(0.72f, 0.83f, 0.9f), inner = vec3(1.5f, 1.44f, 1.34f), trim = vec3(1.62f, 1.62f, 1.58f);
    // floors (wood: bedroom + living, tiles: bathroom + kitchen, epoxy: garage)
    addBox(vec3(x0, y0 - 0.4f, z0), vec3(612.f, y0 + 0.1f, -915.f), vec3(0.95f, 0.85f, 0.75f), MAT_WOODFLOOR, false, 0.6f);
    addBox(vec3(x0, y0 - 0.4f, -915.f), vec3(611.f, y0 + 0.1f, z1), vec3(0.95f, 0.85f, 0.75f), MAT_WOODFLOOR, false, 0.6f);
    addBox(vec3(612.f, y0 - 0.4f, z0), vec3(x1, y0 + 0.1f, -915.f), vec3(0.9f), MAT_TILES, false, 1.f);
    addBox(vec3(611.f, y0 - 0.4f, -915.f), vec3(x1, y0 + 0.1f, z1), vec3(0.85f, 0.83f, 0.8f), MAT_TILES, false, 0.8f);
    addBox(vec3(x1, y0 - 0.4f, z0), vec3(xg, y0 + 0.05f, z1), vec3(0.8f), MAT_GARAGEFLOOR, false, 0.4f);
    g_floors.push_back({vec3(x0, y0 - 0.4f, z0), vec3(xg, y0 + 0.1f, z1)});
    // walls: one solid box per segment (exterior siding), plus a thin plaster lining on the inside face
    auto wallSeg = [&](vec3 a, vec3 b, vec3 tint, int mat) { addBox(a, b, tint, mat, true, 0.5f); };
    auto lining = [&](vec3 a, vec3 b) { addBox(a, b, inner, MAT_PAINT, false, 0.5f); };
    wallSeg({x0, y0, z0}, {xg, y0 + H, z0 + t}, wall, MAT_SIDING);                       // north
    wallSeg({x0, y0, z0}, {x0 + t, y0 + H, z1}, wall, MAT_SIDING);                       // west
    wallSeg({xg - t, y0, z0}, {xg, y0 + H, z1}, wall, MAT_SIDING);                       // east (garage)
    wallSeg({x0, y0, z1 - t}, {609.f, y0 + H, z1}, wall, MAT_SIDING);                    // south left
    wallSeg({610.3f, y0, z1 - t}, {x1, y0 + H, z1}, wall, MAT_SIDING);                   // south right
    wallSeg({609.f, y0 + 2.3f, z1 - t}, {610.3f, y0 + H, z1}, wall, MAT_SIDING);         // over the door
    wallSeg({x1, y0, z1 - t}, {619.f, y0 + H, z1}, wall, MAT_SIDING);
    wallSeg({626.f, y0, z1 - t}, {xg, y0 + H, z1}, wall, MAT_SIDING);
    wallSeg({619.f, y0 + 2.8f, z1 - t}, {626.f, y0 + H, z1}, wall, MAT_SIDING);
    lining({x0 + t, y0 + 0.1f, z0 + t}, {x1 - 0.1f, y0 + H, z0 + t + 0.02f});
    lining({x0 + t, y0 + 0.1f, z0 + t}, {x0 + t + 0.02f, y0 + H, z1 - t});
    lining({x0 + t, y0 + 0.1f, z1 - t - 0.02f}, {609.f, y0 + H, z1 - t});
    lining({610.3f, y0 + 0.1f, z1 - t - 0.02f}, {x1 - 0.1f, y0 + H, z1 - t});
    // foundation band + corner boards + eaves fascia
    for (int s = 0; s < 4; ++s) {  // foundation band: a strip just outside each wall
        vec3 a = s == 0 ? vec3(x0 - 0.06f, y0 - 0.5f, z0 - 0.06f) : s == 1 ? vec3(x0 - 0.06f, y0 - 0.5f, z1 - 0.02f) : s == 2 ? vec3(x0 - 0.06f, y0 - 0.5f, z0) : vec3(xg - 0.02f, y0 - 0.5f, z0);
        vec3 b = s == 0 ? vec3(xg + 0.06f, y0 + 0.25f, z0 + 0.02f) : s == 1 ? vec3(xg + 0.06f, y0 + 0.25f, z1 + 0.06f) : s == 2 ? vec3(x0 + 0.02f, y0 + 0.25f, z1) : vec3(xg + 0.06f, y0 + 0.25f, z1);
        addBox(a, b, vec3(0.55f), MAT_CONCRETE, false, 0.5f);
    }
    for (vec2 c : {vec2(x0, z0), vec2(xg, z0), vec2(x0, z1), vec2(xg, z1), vec2(x1, z1)})
        addBox({c.x - 0.09f, y0 + 0.25f, c.y - 0.09f}, {c.x + 0.09f, y0 + H, c.y + 0.09f}, trim, MAT_PAINT, false, 1.f);
    addBox({x0 - 0.1f, y0 + H - 0.05f, z0 - 0.1f}, {xg + 0.1f, y0 + H + 0.25f, z1 + 0.1f}, trim, MAT_PAINT, false, 1.f);
    // interior walls: north rooms / south rooms at z = -915 (doors at x 607..608.2 and 614..615.2)
    wallSeg({x0, y0, -915.1f}, {607.f, y0 + H, -914.9f}, inner, MAT_PAINT);
    wallSeg({608.2f, y0, -915.1f}, {614.f, y0 + H, -914.9f}, inner, MAT_PAINT);
    wallSeg({615.2f, y0, -915.1f}, {x1, y0 + H, -914.9f}, inner, MAT_PAINT);
    wallSeg({612.f, y0, z0}, {612.2f, y0 + H, -915.f}, inner, MAT_PAINT);  // bedroom | bathroom
    wallSeg({x1 - 0.1f, y0, z0}, {x1 + 0.1f, y0 + H, -913.f}, inner, MAT_PAINT);
    wallSeg({x1 - 0.1f, y0, -911.8f}, {x1 + 0.1f, y0 + H, z1}, inner, MAT_PAINT);
    // door trims
    for (float dx : {607.f, 608.2f, 614.f, 615.2f}) addBox({dx - 0.05f, y0 + 0.1f, -915.15f}, {dx + 0.05f, y0 + 2.2f, -914.85f}, trim, MAT_PAINT, false, 1.f);
    // bathroom wall tiles (wainscot)
    addBox({612.2f, y0 + 0.1f, z0 + t}, {x1 - 0.1f, y0 + 1.4f, z0 + t + 0.03f}, vec3(0.92f, 0.95f, 0.97f), MAT_TILES, false, 1.f);
    // ceiling + roof (shingles) + gable overhang
    addBox({x0, y0 + H, z0}, {xg, y0 + H + 0.2f, z1}, vec3(1.6f), MAT_PAINT, false, 1.f);
    MeshData roof = meshgen::gableRoof(xg - x0 + 0.6f, z1 - z0 + 0.8f, 3.6f, 0.5f);
    addMesh(roof, glm::translate(glm::mat4(1), vec3((x0 + xg) * 0.5f, y0 + H + 0.2f, (z0 + z1) * 0.5f)), vec3(0.62f, 0.6f, 0.58f), MAT_SHINGLES, 0.35f);
    // windows
    addWindow({606.f, y0 + 1.6f, z0}, {0, 0, -1}, 1.4f, 1.2f, true);
    addWindow({x0, y0 + 1.6f, -912.f}, {-1, 0, 0}, 1.6f, 1.3f, true);
    addWindow({x0, y0 + 1.6f, -918.f}, {-1, 0, 0}, 1.4f, 1.2f, true);
    addWindow({613.f, y0 + 1.6f, z1}, {0, 0, 1}, 1.8f, 1.3f, true);
    addWindow({606.5f, y0 + 1.6f, z1}, {0, 0, 1}, 1.6f, 1.3f, true);
    addWindow({615.5f, y0 + 1.9f, z0}, {0, 0, -1}, 0.9f, 0.6f, true);
    // shutters beside the street-facing windows
    for (float wx : {606.5f, 613.f}) {
        float hw = wx == 613.f ? 0.9f : 0.8f;
        for (int s = -1; s <= 1; s += 2)
            addBox({wx + s * (hw + 0.12f) - 0.22f, y0 + 0.88f, z1}, {wx + s * (hw + 0.12f) + 0.22f, y0 + 2.32f, z1 + 0.05f}, vec3(0.16f, 0.3f, 0.36f), MAT_PLANKS, false, 1.f);
    }
    // front door (open into the hall, hinged at x 609) + porch
    addBox({609.0f, y0 + 0.1f, z1 - 1.05f}, {609.06f, y0 + 2.28f, z1 - t}, vec3(0.12f, 0.28f, 0.34f), MAT_PAINT, false, 1.f);
    addBox({606.f, y0 - 0.4f, z1}, {613.6f, y0 + 0.08f, z1 + 2.6f}, vec3(0.85f, 0.75f, 0.65f), MAT_DECK, false, 0.6f);
    g_floors.push_back({vec3(606.f, y0 - 0.4f, z1), vec3(613.6f, y0 + 0.08f, z1 + 2.6f)});
    addBox({606.f, y0 - 0.4f, z1 + 2.6f}, {613.6f, y0 - 0.12f, z1 + 3.0f}, vec3(0.8f, 0.7f, 0.6f), MAT_DECK, false, 0.6f);  // step
    for (float px : {606.2f, 613.4f}) addBox({px - 0.09f, y0 + 0.08f, z1 + 2.4f}, {px + 0.09f, y0 + 2.6f, z1 + 2.58f}, trim, MAT_PAINT, true, 1.f);
    addBox({605.8f, y0 + 2.6f, z1}, {614.f, y0 + 2.75f, z1 + 2.8f}, trim, MAT_PAINT, false, 1.f);
    addBox({605.7f, y0 + 2.75f, z1 - 0.1f}, {614.1f, y0 + 2.85f, z1 + 2.9f}, vec3(0.5f), MAT_SHINGLES, false, 0.5f);
    g_lamps.push_back({vec3(609.6f, y0 + 2.4f, z1 + 1.f), vec3(1.f, 0.8f, 0.55f), 6.f, true});
    // ---- furniture: real scanned models (Poly Haven), solid where it matters ----
    const float fy = y0 + 0.1f;
    auto furn = [&](vec3 a, vec3 b, vec3 tint, int mat, bool solid = true) { addBox(a, b, tint, mat, solid, 1.f); };
    // bedroom (x 604..612, z -921..-915)
    placeModel("old_bed_frame", {605.15f, fy, -919.85f}, 3.14159f);
    placeModel("wooden_bookshelf_worn", {609.2f, fy, -920.6f}, 0.f);
    placeModel("cardboard_box_01", {608.2f, fy, -920.6f}, 0.4f, 1.f, false);
    addBox({604.75f, fy + 0.38f, -920.75f}, {605.6f, fy + 0.56f, -918.95f}, vec3(0.92f, 0.93f, 0.95f), MAT_PLAIN, false, 1.f);   // mattress
    addBox({604.73f, fy + 0.56f, -919.9f}, {605.62f, fy + 0.6f, -918.93f}, vec3(0.22f, 0.36f, 0.5f), MAT_PLAIN, false, 1.f);    // duvet
    addBox({604.85f, fy + 0.56f, -920.65f}, {605.5f, fy + 0.68f, -920.2f}, vec3(0.98f), MAT_PLAIN, false, 1.f);                // pillow
    placeModel("side_table_01", {606.1f, fy, -920.5f}, 0.f);
    placeModel("drawer_cabinet", {610.5f, fy, -920.55f}, 0.f);
    placeModel("potted_plant_01", {611.5f, fy, -916.f}, 0.6f, 1.f, false);
    // bathroom (x 612..618)
    furn({616.9f, fy, -920.75f}, {617.6f, fy + 0.42f, -920.05f}, vec3(1.75f), MAT_PAINT);   // toilet
    furn({617.0f, fy + 0.42f, -920.8f}, {617.5f, fy + 0.8f, -920.6f}, vec3(1.75f), MAT_PAINT);
    furn({613.f, fy, -920.75f}, {614.2f, fy + 0.85f, -920.3f}, vec3(1.75f), MAT_PAINT);     // vanity
    furn({614.5f, fy, -920.8f}, {616.4f, fy + 0.55f, -918.1f}, vec3(0.97f), MAT_TILES);     // tub
    // living room (x 604..611, z -915..-909)
    placeModel("sofa_02", {606.6f, fy, -909.8f}, 3.14159f);
    placeModel("modern_coffee_table_01", {606.6f, fy, -911.6f}, 1.5708f);
    furn({604.4f, fy, -914.85f}, {606.8f, fy + 0.5f, -914.4f}, vec3(0.42f, 0.3f, 0.22f), MAT_PLANKS);   // TV console
    placeModel("television_02", {605.6f, fy + 0.5f, -914.6f}, 0.f, 1.6f, false);
    placeModel("wooden_bookshelf_worn", {604.5f, fy, -912.2f}, 1.5708f);
    placeModel("potted_plant_01", {610.4f, fy, -914.5f}, 2.2f, 1.f, false);
    placeModel("ceiling_fan", {606.6f, y0 + H, -911.8f}, 0.f, 1.f, false);
    // kitchen (x 611..618)
    furn({611.2f, fy, -914.85f}, {613.9f, fy + 0.88f, -914.25f}, vec3(1.6f, 1.6f, 1.55f), MAT_PAINT);      // cabinets
    addBox({611.15f, fy + 0.88f, -914.88f}, {613.95f, fy + 0.92f, -914.2f}, vec3(0.3f, 0.3f, 0.32f), MAT_CONCRETE, false, 1.f);  // counter top
    furn({611.2f, fy + 1.45f, -914.85f}, {613.9f, fy + 2.1f, -914.5f}, vec3(1.6f, 1.6f, 1.55f), MAT_PAINT);  // wall cabinets
    placeModel("electric_stove", {615.75f, fy, -914.5f}, 0.f);
    {  // fridge: stainless side-by-side with split doors, long bar handles, ice/water dispenser and a kick grille
        const float x0 = 616.25f, x1 = 617.75f, zb = -914.85f, zf = -914.2f, top = fy + 1.86f;
        const vec3 steel(0.80f, 0.81f, 0.83f), dark(0.08f, 0.085f, 0.09f), chrome(1.15f, 1.16f, 1.2f);
        furn({x0 + 0.02f, fy, zb}, {x1 - 0.02f, top, zf}, vec3(0.22f, 0.22f, 0.23f), MAT_PLAIN);                 // cabinet (dark: shows the door seams)
        furn({x0, fy + 0.13f, zb}, {x1, top, zb + 0.6f}, steel * 0.92f, MAT_PLAIN, false);                        // side panels
        addBox({x0 + 0.03f, top, zb + 0.02f}, {x1 - 0.03f, top + 0.025f, zf - 0.01f}, steel * 0.85f, MAT_PLAIN, false, 1.f);  // top cap
        float mid = (x0 + x1) * 0.5f - 0.12f;  // freezer (left) is the narrower door
        addBox({x0 + 0.01f, fy + 0.13f, zf}, {mid - 0.008f, top - 0.012f, zf + 0.055f}, steel, MAT_PLAIN, false, 1.f);   // freezer door
        addBox({mid + 0.008f, fy + 0.13f, zf}, {x1 - 0.01f, top - 0.012f, zf + 0.055f}, steel, MAT_PLAIN, false, 1.f);   // fridge door
        // bar handles on standoffs, either side of the centre seam
        for (float hx : {mid - 0.07f, mid + 0.05f}) {
            addBox({hx, fy + 0.55f, zf + 0.10f}, {hx + 0.025f, fy + 1.55f, zf + 0.125f}, chrome, MAT_PLAIN, false, 1.f);
            for (float hy : {fy + 0.6f, fy + 1.5f}) addBox({hx + 0.004f, hy - 0.02f, zf + 0.055f}, {hx + 0.021f, hy + 0.02f, zf + 0.1f}, chrome * 0.9f, MAT_PLAIN, false, 1.f);
        }
        // ice & water dispenser recess with a little control strip above it
        addBox({x0 + 0.12f, fy + 0.95f, zf + 0.05f}, {x0 + 0.44f, fy + 1.33f, zf + 0.06f}, dark, MAT_PLAIN, false, 1.f);
        addBox({x0 + 0.14f, fy + 1.35f, zf + 0.05f}, {x0 + 0.42f, fy + 1.40f, zf + 0.062f}, vec3(0.15f, 0.55f, 0.9f), MAT_PLAIN, false, 1.f);
        addBox({x0 + 0.16f, fy + 0.95f, zf + 0.05f}, {x0 + 0.40f, fy + 0.98f, zf + 0.09f}, vec3(0.3f), MAT_PLAIN, false, 1.f);  // drip tray
        // kick plate with grille slots
        addBox({x0 + 0.04f, fy + 0.01f, zf - 0.02f}, {x1 - 0.04f, fy + 0.12f, zf + 0.01f}, dark, MAT_PLAIN, false, 1.f);
        for (float gx = x0 + 0.1f; gx < x1 - 0.1f; gx += 0.06f)
            addBox({gx, fy + 0.035f, zf + 0.01f}, {gx + 0.03f, fy + 0.095f, zf + 0.012f}, vec3(0.03f), MAT_PLAIN, false, 1.f);
        // a couple of magnets / a note on the door
        addBox({mid + 0.2f, fy + 1.3f, zf + 0.055f}, {mid + 0.34f, fy + 1.48f, zf + 0.058f}, vec3(1.6f, 1.55f, 1.2f), MAT_PLAIN, false, 1.f);
        addBox({mid + 0.25f, fy + 1.46f, zf + 0.058f}, {mid + 0.29f, fy + 1.5f, zf + 0.07f}, vec3(1.2f, 0.2f, 0.15f), MAT_PLAIN, false, 1.f);
        addBox({mid + 0.42f, fy + 1.1f, zf + 0.055f}, {mid + 0.47f, fy + 1.15f, zf + 0.07f}, vec3(0.2f, 0.5f, 1.1f), MAT_PLAIN, false, 1.f);
    }
    placeModel("dining_table", {614.2f, fy, -911.2f}, 0.f);
    for (float cx : {613.6f, 614.8f}) {
        placeModel("dining_chair_02", {cx, fy, -912.15f}, 0.f, 1.f, false);
        placeModel("dining_chair_02", {cx, fy, -910.25f}, 3.14159f, 1.f, false);
    }
    // garage (x 618..627)
    furn({626.0f, y0, -920.f}, {626.8f, y0 + 2.f, -916.f}, vec3(0.5f, 0.75f, 1.0f), MAT_PAINT);   // lockers
    furn({619.f, y0, -920.8f}, {621.6f, y0 + 0.92f, -920.1f}, vec3(0.55f, 0.4f, 0.25f), MAT_PLANKS);  // workbench
    placeModel("metal_tool_chest", {622.2f, y0 + 0.05f, -920.5f}, 0.f);
    placeModel("steel_frame_shelves_01", {624.4f, y0 + 0.05f, -920.5f}, 0.f, 0.1f);
    placeModel("cardboard_box_01", {624.1f, y0 + 0.05f, -920.5f}, 0.3f, 1.f, false);
    placeModel("metal_jerrycan", {620.f, y0 + 0.05f, -919.6f}, 0.4f, 1.f, false);
    placeModel("old_tyre", {626.3f, y0 + 0.35f, -914.8f}, 1.5708f, 1.f, false);
    placeModel("plastic_crate_01", {619.3f, y0 + 0.05f, -919.5f}, 0.1f, 1.f, false);
    // outside: porch set, planters, aircon
    placeModel("outdoor_table_chair_set_01", {611.8f, y0 + 0.08f, z1 + 1.3f}, 1.5708f, 1.f, false);
    placeModel("planter_box_01", {607.2f, y0 + 0.08f, z1 + 0.35f}, 0.f, 1.f, false);
    placeModel("exterior_aircon_unit", {x0 - 0.3f, y0 + 0.35f, -916.f}, -1.5708f, 0.6f, true);
    // driveway
    addBox({618.5f, y0 - 0.3f, z1}, {626.5f, y0 + 0.04f, -886.f}, vec3(0.72f), MAT_CONCRETE, false, 0.4f);
    addBox({609.f, y0 - 0.3f, z1}, {610.3f, y0 + 0.04f, -886.f}, vec3(0.75f), MAT_CONCRETE, false, 0.4f);
    g_interiors.push_back({vec3(x0, y0 - 0.5f, z0), vec3(xg, y0 + H, z1)});
    g_clear.push_back({vec3(595.f, 0, -935.f), vec3(645.f, 0, -884.f)});
    // interior lights
    g_lamps.push_back({vec3(608.f, y0 + 2.8f, -918.f), vec3(1.f, 0.85f, 0.65f), 7.f, false});
    g_lamps.push_back({vec3(607.5f, y0 + 2.8f, -912.f), vec3(1.f, 0.85f, 0.65f), 8.f, false});
    g_lamps.push_back({vec3(614.5f, y0 + 2.8f, -912.f), vec3(1.f, 0.9f, 0.75f), 8.f, false});
    g_lamps.push_back({vec3(615.f, y0 + 2.8f, -918.f), vec3(1.f, 0.9f, 0.8f), 5.f, false});
    g_lamps.push_back({vec3(622.5f, y0 + 2.9f, -915.f), vec3(0.9f, 0.95f, 1.f), 10.f, false});
    // garage door (animated mesh, drawn separately)
    MeshData gd = meshgen::box({3.5f, 0.279f, 0.025f});
    gd.computeTangents();
    g_garageDoor = gd.upload();
    Building b;
    b.min = vec2(x0, z0);
    b.max = vec2(xg, z1);
    b.baseY = y0;
    b.height = H;
    b.type = BType::PlayerHouse;
    b.name = "Home";
    b.door = vec3(609.6f, y0, -907.5f);
    b.facing = vec2(0, 1);
    g_buildings.push_back(b);
    auto A = [](const char* n, vec3 p, float yaw = 0) { g_anchors[n] = {p, yaw}; };
    A("bed", {605.3f, y0 + 0.75f, -919.6f}, 0.f);
    A("wake", {607.f, y0, -918.f}, 3.1416f);
    A("fridge", {617.f, y0, -913.4f});
    A("stove", {615.75f, y0, -913.6f});
    A("table", {614.f, y0, -910.f});
    A("front_door", {609.6f, y0, -908.f});
    A("garage_door", {622.5f, y0, -908.f});
    A("garage_inside", {622.5f, y0, -911.f});
    A("locker", {625.5f, y0, -918.f});
    A("workbench", {621.f, y0, -919.4f});
    A("truck_spawn", {622.5f, y0 + 0.1f, -915.5f}, 3.1416f);
    A("trailer_spawn", {636.f, y0 + 0.1f, -900.f}, 3.1416f);
    A("mailbox", {612.f, y0, -887.5f});
}

void addMarina() {
    const float y = 3.2f;
    // piers
    for (float px : {760.f, 812.f}) {
        addBox({px - 1.6f, 1.2f, -334.f}, {px + 1.6f, 1.55f, -215.f}, vec3(0.75f, 0.62f, 0.48f), MAT_PLANKS, false, 0.5f);
        g_floors.push_back({vec3(px - 1.6f, 1.2f, -334.f), vec3(px + 1.6f, 1.55f, -215.f)});
        for (float z = -330.f; z < -216.f; z += 7.f)
            for (int s = -1; s <= 1; s += 2)
                addBox({px + s * 1.5f - 0.15f, -6.f, z - 0.15f}, {px + s * 1.5f + 0.15f, 2.1f, z + 0.15f}, vec3(0.5f, 0.4f, 0.3f), MAT_BARK, true, 1.f);
        // side fingers
        for (float z = -310.f; z < -225.f; z += 22.f)
            for (int s = -1; s <= 1; s += 2) {
                addBox({std::min(px + s * 1.6f, px + s * 12.f), 1.2f, z - 0.9f}, {std::max(px + s * 1.6f, px + s * 12.f), 1.5f, z + 0.9f},
                       vec3(0.72f, 0.6f, 0.46f), MAT_PLANKS, false, 0.5f);
                g_floors.push_back({vec3(std::min(px + s * 1.6f, px + s * 12.f), 1.2f, z - 0.9f), vec3(std::max(px + s * 1.6f, px + s * 12.f), 1.5f, z + 0.9f)});
            }
        for (float z = -330.f; z < -216.f; z += 28.f) addLamp(vec3(px + 1.3f, 1.55f, z), vec2(-1, 0));
    }
    // quay wall along the basin edge
    addBox({680.f, -4.f, -346.f}, {686.f, y, -332.f}, vec3(0.6f), MAT_CONCRETE, true, 0.3f);
    addBox({710.f, -4.f, -346.f}, {840.f, y, -332.f}, vec3(0.6f), MAT_CONCRETE, true, 0.3f);
    g_floors.push_back({vec3(710.f, -4.f, -346.f), vec3(840.f, y, -332.f)});
    // harbour office
    addShop({870.f, -405.f}, 14.f, 9.f, true, ShopKind::None, "Harbour Office", vec3(0.2f, 0.5f, 0.9f));
    g_buildings.back().type = BType::Shack;
    // trash bins + benches along the parking
    for (float x = 580.f; x < 900.f; x += 60.f) addBox({x, y, -352.f}, {x + 0.8f, y + 1.1f, -351.2f}, vec3(0.2f, 0.4f, 0.25f), MAT_RUST, true, 1.f);
    for (float x = 600.f; x < 900.f; x += 50.f) addLamp(vec3(x, y, -350.f), vec2(0, 1));
    g_clear.push_back({vec3(540.f, 0, -430.f), vec3(930.f, 0, -330.f)});
    auto A = [](const char* n, vec3 p, float yaw = 0) { g_anchors[n] = {p, yaw}; };
    A("marina_parking", {640.f, y, -395.f}, 3.1416f);
    A("boat_ramp_top", {698.f, y, -352.f}, 3.1416f);
    A("boat_ramp_water", {698.f, 0.f, -290.f}, 3.1416f);
    A("trash_bin", {640.f, y, -351.6f});
    A("pier", {760.f, 1.55f, -300.f});
}

void addAirfield() {
    const float y = world::kAirfieldHeight;
    // runway + markings
    addBox({1650.f, y - 0.3f, -1462.f}, {3150.f, y + 0.06f, -1418.f}, vec3(0.85f), MAT_ASPHALT, false, 0.08f);
    for (float x = 1700.f; x < 3100.f; x += 50.f)
        addBox({x, y + 0.06f, -1440.6f}, {x + 25.f, y + 0.08f, -1439.4f}, vec3(1.f), MAT_PLAIN, false, 1.f);
    for (int k = 0; k < 8; ++k) {
        float z = -1458.f + k * 4.5f;
        if (k == 4) continue;
        addBox({1660.f, y + 0.06f, z}, {1690.f, y + 0.08f, z + 2.f}, vec3(1.f), MAT_PLAIN, false, 1.f);
        addBox({3110.f, y + 0.06f, z}, {3140.f, y + 0.08f, z + 2.f}, vec3(1.f), MAT_PLAIN, false, 1.f);
    }
    // apron + taxiway
    addBox({1640.f, y - 0.3f, -1540.f}, {1960.f, y + 0.05f, -1470.f}, vec3(0.8f), MAT_CONCRETE, false, 0.1f);
    // hangar: arched roof
    {
        vec3 c(1760.f, y, -1520.f);
        addBox(c + vec3(-20, 0, -15), c + vec3(20, 7, -14.5f), vec3(0.62f, 0.66f, 0.7f), MAT_METALROOF, true, 0.3f);  // back wall
        addBox(c + vec3(-20, 0, -15), c + vec3(-19.5f, 7, 12), vec3(0.62f, 0.66f, 0.7f), MAT_METALROOF, true, 0.3f);
        addBox(c + vec3(19.5f, 0, -15), c + vec3(20, 7, 12), vec3(0.62f, 0.66f, 0.7f), MAT_METALROOF, true, 0.3f);
        std::vector<vec2> prof;
        for (int k = 0; k <= 12; ++k) {
            float a = 3.1416f * k / 12.f;
            prof.push_back({20.f * std::cos(a), 7.f + 5.f * std::sin(a)});
        }
        MeshData arch;
        for (int k = 0; k + 1 < (int)prof.size(); ++k) {
            vec2 p0 = prof[k], p1 = prof[k + 1];
            vec3 a(p0.x, p0.y, -15), b(p1.x, p1.y, -15), cc(p1.x, p1.y, 12), d(p0.x, p0.y, 12);
            vec3 n = glm::normalize(vec3(p0.x + p1.x, (p0.y + p1.y - 14.f), 0));
            uint32_t base = (uint32_t)arch.v.size();
            float len = glm::length(p1 - p0);
            arch.v.push_back({a, n, {0, k * len}, {0, 0, 1, 1}});
            arch.v.push_back({b, n, {0, (k + 1) * len}, {0, 0, 1, 1}});
            arch.v.push_back({cc, n, {27, (k + 1) * len}, {0, 0, 1, 1}});
            arch.v.push_back({d, n, {27, k * len}, {0, 0, 1, 1}});
            arch.i.insert(arch.i.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
        }
        addMesh(arch, glm::translate(glm::mat4(1), c), vec3(0.7f, 0.73f, 0.76f), MAT_METALROOF, 0.3f);
        g_boxes.push_back({c + vec3(-20, 7, -15), c + vec3(20, 12, 12)});
        g_lamps.push_back({c + vec3(0, 10, 0), vec3(1.f, 0.95f, 0.9f), 30.f, false});
        g_anchors["hangar"] = {c + vec3(0, 0.1f, 0), 3.1416f};
        g_clear.push_back({c + vec3(-25, 0, -20), c + vec3(25, 0, 50)});
    }
    // flight school / plane dealer office + tower
    addShop({1700.f, -1500.f}, 16.f, 10.f, true, ShopKind::FlightSchool, "Calder Flight School & Aircraft Sales",
            vec3(0.2f, 0.6f, 0.95f));
    addBox({1850.f, y, -1530.f}, {1856.f, y + 16.f, -1524.f}, vec3(0.88f), MAT_PLAIN, true, 0.3f);
    addBox({1848.f, y + 16.f, -1532.f}, {1858.f, y + 19.f, -1522.f}, vec3(0.3f, 0.4f, 0.5f), MAT_PLAIN, false, 1.f);
    for (float x = 1660.f; x < 3150.f; x += 60.f) {
        CellMeshes& cm = cellFor(x, -1464.f);
        for (float z : {-1464.f, -1416.f})
            cm.lampHeads.add(meshgen::box({0.25f, 0.15f, 0.25f}), glm::translate(glm::mat4(1), vec3(x, y + 0.2f, z)), vec3(1.f, 0.85f, 0.4f), MAT_PLAIN, 1.f);
    }
    g_anchors["plane_spawn"] = {vec3(1760.f, y + 0.1f, -1490.f), 3.1416f * 0.5f};
    g_anchors["runway_start"] = {vec3(1700.f, y, -1440.f), -3.1416f * 0.5f};
    g_anchors["runway_end"] = {vec3(3100.f, y, -1440.f), -3.1416f * 0.5f};
    g_clear.push_back({vec3(1620.f, 0, -1560.f), vec3(3180.f, 0, -1400.f)});
}

void addRoadsAndLamps() {
    // town grid: asphalt slabs, sidewalks, lamps, centre lines
    const float y = world::kTownHeight;
    const float X0 = world::kTown.x0, X1 = world::kTown.x1, Z0 = world::kTown.z0, Z1 = world::kTown.z1;
    auto strip = [&](vec3 a, vec3 b, vec3 tint, int mat, float uv) { addBox(glm::min(a, b), glm::max(a, b), tint, mat, false, uv); };
    for (float x = X0; x <= X1 + 1.f; x += 120.f) {
        strip({x - 6.f, y - 0.2f, Z0 - 6.f}, {x + 6.f, y + 0.03f, Z1 + 6.f}, vec3(0.9f), MAT_ASPHALT, 0.15f);
        // sidewalks stop at every cross street (one block at a time, corners included) - no curbs across intersections
        for (int s = -1; s <= 1; s += 2)
            for (float z = Z0; z < Z1 - 1.f; z += 120.f)
                strip({x + s * 6.f, y - 0.2f, z + 6.f}, {x + s * 8.5f, y + 0.15f, z + 114.f}, vec3(0.8f), MAT_CONCRETE, 0.4f);
        for (float z = Z0 + 10.f; z < Z1 - 10.f; z += 12.f) strip({x - 0.1f, y + 0.03f, z}, {x + 0.1f, y + 0.045f, z + 6.f}, vec3(0.95f, 0.85f, 0.3f), MAT_PLAIN, 1.f);
        for (float z = Z0 + 20.f; z < Z1; z += 40.f) addLamp(vec3(x + 7.6f, y + 0.15f, z), vec2(-1, 0));
    }
    for (float z = Z0; z <= Z1 + 1.f; z += 120.f) {
        strip({X0 - 6.f, y - 0.19f, z - 6.f}, {X1 + 6.f, y + 0.035f, z + 6.f}, vec3(0.9f), MAT_ASPHALT, 0.15f);
        for (int s = -1; s <= 1; s += 2)
            for (float x = X0; x < X1 - 1.f; x += 120.f)
                strip({x + 8.5f, y - 0.19f, z + s * 6.f}, {x + 111.5f, y + 0.15f, z + s * 8.5f}, vec3(0.8f), MAT_CONCRETE, 0.4f);
        for (float x = X0 + 10.f; x < X1 - 10.f; x += 12.f) strip({x, y + 0.035f, z - 0.1f}, {x + 6.f, y + 0.05f, z + 0.1f}, vec3(0.95f, 0.85f, 0.3f), MAT_PLAIN, 1.f);
        for (float x = X0 + 20.f; x < X1; x += 40.f) addLamp(vec3(x, y + 0.15f, z - 7.6f), vec2(0, 1));
    }
    // zebra crossings where each sidewalk meets a street
    for (float x = X0; x <= X1 + 1.f; x += 120.f)
        for (float z = Z0; z <= Z1 + 1.f; z += 120.f)
            for (int s = -1; s <= 1; s += 2) {
                for (float u = -5.2f; u <= 5.2f; u += 1.3f) {
                    strip({x + u - 0.32f, y + 0.032f, z + s * 6.2f}, {x + u + 0.32f, y + 0.05f, z + s * 8.3f}, vec3(0.95f), MAT_PLAIN, 1.f);
                    strip({x + s * 6.2f, y + 0.037f, z + u - 0.32f}, {x + s * 8.3f, y + 0.055f, z + u + 0.32f}, vec3(0.95f), MAT_PLAIN, 1.f);
                }
            }
    // extra roads: sampled strips following the road surface height
    for (const world::RoadSeg& r : world::roads()) {
        vec2 d = r.b - r.a;
        float len = glm::length(d);
        vec2 dir = d / len, side(-dir.y, dir.x);
        int n = std::max(2, (int)(len / 8.f));
        MeshData m;
        for (int i = 0; i <= n; ++i) {
            float t = (float)i / n;
            vec2 p = r.a + d * t;
            float h = r.ha + (r.hb - r.ha) * t + 0.1f;
            for (int s = 0; s < 2; ++s) {
                vec2 q = p + side * (s ? r.width * 0.5f : -r.width * 0.5f);
                m.v.push_back({{q.x, h, q.y}, {0, 1, 0}, {s ? r.width : 0.f, t * len}, {1, 0, 0, 1}});
            }
        }
        for (int i = 0; i < n; ++i) {
            uint32_t a = i * 2;
            m.i.insert(m.i.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
        }
        vec2 mid = (r.a + r.b) * 0.5f;
        CellMeshes& c = cellFor(mid.x, mid.y);
        c.opaque.add(m, glm::mat4(1), vec3(0.9f), MAT_ASPHALT, 0.15f);
        c.bmin = glm::min(c.bmin, vec3(std::min(r.a.x, r.b.x), -10, std::min(r.a.y, r.b.y)));
        c.bmax = glm::max(c.bmax, vec3(std::max(r.a.x, r.b.x), 60, std::max(r.a.y, r.b.y)));
        // street lights only where the road is urban (town, marina, beachfront near the city)
        static float lampAcc = 0.f;
        bool urban = world::kTown.contains(mid.x, mid.y, 420.f) || (mid.x > -700.f && mid.x < 1100.f && mid.y > -700.f);
        for (float s = 0.f; s < len; s += 1.f) {
            lampAcc += 1.f;
            if (!urban || lampAcc < 45.f) continue;
            lampAcc = 0.f;
            vec2 p = r.a + dir * s + side * (r.width * 0.5f + 1.5f);
            addLamp(vec3(p.x, world::height(p.x, p.y), p.y), -side);
        }
        // white edge lines + dashed centre line
        for (int s = -1; s <= 1; s += 2) {
            MeshData e;
            for (int i = 0; i <= 1; ++i) {
                vec2 q = r.a + d * (float)i;
                float h = (i ? r.hb : r.ha) + 0.12f;
                for (int k = 0; k < 2; ++k) {
                    vec2 o = q + side * (s * (r.width * 0.5f - 0.45f) + (k ? 0.08f : -0.08f));
                    e.v.push_back({{o.x, h, o.y}, {0, 1, 0}, {0, 0}, {1, 0, 0, 1}});
                }
            }
            e.i = {0, 1, 2, 1, 3, 2};
            c.opaque.add(e, glm::mat4(1), vec3(1.6f), MAT_PLAIN, 1.f);
        }
    }
    // traffic lights on main street intersections
    for (float x = -400.f; x <= 560.f; x += 120.f) g_traffic.push_back({vec3(x, y, -1480.f), 0});
}

// Rock cave: side walls, back wall and a thick roof around a flat chamber, the mouth narrowed to ~5 m and
// dressed with scanned boulders; a smouldering glow inside. Registered as an interior (no sky light).
void addCave(const world::CaveSite& c, noise::Rng& r) {
    vec2 f = c.fwd, s(-f.y, f.x);
    float y = c.floorY;
    auto local = [&](float u0, float u1, float v0, float v1, float ya, float yb, vec3 tint, bool solid = true) {
        vec2 a = c.mouth + f * u0 + s * v0, b = c.mouth + f * u1 + s * v1;
        vec3 mn(std::min(a.x, b.x), y + ya, std::min(a.y, b.y)), mx(std::max(a.x, b.x), y + yb, std::max(a.y, b.y));
        addBox(mn, mx, tint, MAT_CLIFF, solid, 0.25f);
    };
    vec3 rock(0.55f, 0.52f, 0.5f);
    local(0.f, 24.f, -8.5f, -5.5f, -1.f, 7.f, rock);  // side walls
    local(0.f, 24.f, 5.5f, 8.5f, -1.f, 7.f, rock);
    local(22.f, 25.f, -8.5f, 8.5f, -1.f, 7.f, rock);  // back
    local(-1.5f, 25.f, -8.5f, 8.5f, 5.2f, 8.f, rock * 0.9f);  // roof
    local(-1.5f, 1.5f, -8.5f, -2.6f, -1.f, 5.3f, rock);  // narrowed mouth
    local(-1.5f, 1.5f, 2.6f, 8.5f, -1.f, 5.3f, rock);
    local(-1.5f, 1.5f, -2.7f, 2.7f, 3.6f, 5.3f, rock);  // lintel
    // inside: uneven rubble and stalagmite-ish columns
    for (int k = 0; k < 7; ++k) {
        float u = r.range(6.f, 21.f), v = r.range(-4.5f, 4.5f), w = r.range(0.4f, 1.1f);
        local(u - w, u + w, v - w, v + w, -0.2f, r.range(0.4f, 2.2f), rock * 0.8f, false);
    }
    local(10.f, 11.2f, -1.5f, -0.3f, 0.f, 5.3f, rock * 0.85f);  // a column
    // boulders hiding the box edges around the mouth and on the roof
    const char* rocks[] = {"boulder_01", "rock_07", "rock_09", "namaqualand_boulder_02"};
    for (int k = 0; k < 40; ++k) {  // k<6 mouth flanks
        float u, v, yy, sc;
        if (k < 6) { u = r.range(-3.5f, -1.f); v = (k % 2 ? 1.f : -1.f) * r.range(5.f, 9.f); yy = y + r.range(0.f, 3.f); sc = r.range(4.f, 6.f); }
        else if (k < 22) { u = r.range(0.f, 26.f); v = (k % 2 ? 1.f : -1.f) * r.range(8.5f, 10.5f); yy = y + r.range(0.f, 4.f); sc = r.range(4.5f, 7.f); }  // flanks
        else if (k < 28) { u = r.range(24.f, 27.f); v = r.range(-9.f, 9.f); yy = y + r.range(0.f, 4.f); sc = r.range(4.5f, 7.f); }  // back
        else { u = r.range(0.f, 25.f); v = r.range(-8.f, 8.f); yy = y + 6.5f + r.range(-0.5f, 0.8f); sc = r.range(3.5f, 6.f); }  // roof
        vec2 p = c.mouth + f * u + s * v;
        placeModel(rocks[k % 4], {p.x, yy, p.y}, r.range(0.f, 6.28f), sc, false, vec3(0.8f));
    }
    vec2 ctr = c.mouth + f * 14.f;
    g_lamps.push_back({vec3(ctr.x, y + 1.2f, ctr.y), vec3(1.f, 0.55f, 0.25f), 9.f, false});
    vec2 a = c.mouth + f * -1.5f + s * -8.5f, b = c.mouth + f * 25.f + s * 8.5f;
    g_interiors.push_back({vec3(std::min(a.x, b.x) + 1.f, y - 1.f, std::min(a.y, b.y) + 1.f), vec3(std::max(a.x, b.x) - 1.f, y + 5.2f, std::max(a.y, b.y) - 1.f)});
    g_clear.push_back({vec3(std::min(a.x, b.x) - 6.f, 0, std::min(a.y, b.y) - 6.f), vec3(std::max(a.x, b.x) + 6.f, 0, std::max(a.y, b.y) + 6.f)});
    vec2 deep = c.mouth + f * 19.f;
    g_anchors[std::string(c.name)] = {vec3(deep.x, y, deep.y), std::atan2(-f.x, -f.y)};
    g_anchors[std::string(c.name) + "_mouth"] = {vec3(c.mouth.x - f.x * 3.f, y, c.mouth.y - f.y * 3.f), std::atan2(f.x, f.y)};
    if (std::string(c.name) == "cave_2") placeModel("treasure_chest", {deep.x, y, deep.y}, std::atan2(-f.x, -f.y), 1.f, true);
}

// Calder Farms: red barn, silo, farmhouse and ploughed / green crop fields beside the ring road.
void addFarm(noise::Rng& r) {
    vec2 c(2000.f, -2250.f);
    float y = world::height(c.x, c.y);
    // barn
    addBox({c.x - 9.f, y - 0.5f, c.y - 14.f}, {c.x + 9.f, y + 6.f, c.y + 14.f}, vec3(0.75f, 0.22f, 0.18f), MAT_SIDING, true, 0.5f);
    MeshData roof = meshgen::gableRoof(28.f, 18.f, 5.f, 0.6f);
    addMesh(roof, glm::rotate(glm::translate(glm::mat4(1), vec3(c.x, y + 6.f, c.y)), 1.5708f, vec3(0, 1, 0)), vec3(0.45f), MAT_METALROOF, 0.4f);
    addBox({c.x - 3.f, y, c.y + 13.9f}, {c.x + 3.f, y + 4.5f, c.y + 14.1f}, vec3(1.5f), MAT_PLANKS, false, 1.f);
    // silo
    MeshData silo = meshgen::box({2.5f, 8.f, 2.5f});
    addMesh(silo, glm::translate(glm::mat4(1), vec3(c.x + 14.f, y + 8.f, c.y - 8.f)), vec3(0.8f), MAT_METALROOF, 0.4f);
    g_boxes.push_back({vec3(c.x + 11.5f, y, c.y - 10.5f), vec3(c.x + 16.5f, y + 16.f, c.y - 5.5f)});
    // farmhouse
    addHouse({c.x - 34.f, c.y + 6.f}, 12.f, 10.f, 2, true, r);
    // fields: alternating ploughed earth and green crops in long strips, with fences
    for (int fx = 0; fx < 3; ++fx)
        for (int fz = 0; fz < 2; ++fz) {
            vec2 o = c + vec2(40.f + fx * 95.f, -120.f + fz * 140.f);
            bool green = (fx + fz) % 2 == 0;
            for (int row = 0; row < 26; ++row) {
                float x0 = o.x + row * 3.4f;
                float yy = world::height(x0 + 1.f, o.y + 55.f);
                addBox({x0, yy - 0.3f, o.y}, {x0 + 1.6f, yy + (green ? 0.45f : 0.12f), o.y + 110.f},
                       green ? vec3(0.45f, 0.75f, 0.25f) : vec3(0.55f, 0.42f, 0.3f), green ? MAT_JUNGLE : MAT_MUD, false, 0.5f);
            }
            for (int s = 0; s < 2; ++s) {
                float zz = o.y + (s ? 112.f : -2.f);
                float yy = world::height(o.x + 45.f, zz);
                addBox({o.x - 2.f, yy + 0.9f, zz}, {o.x + 90.f, yy + 1.0f, zz + 0.1f}, vec3(0.6f, 0.5f, 0.4f), MAT_PLANKS, false, 1.f);
            }
            g_clear.push_back({vec3(o.x - 4.f, 0, o.y - 4.f), vec3(o.x + 92.f, 0, o.y + 114.f)});
        }
    g_clear.push_back({vec3(c.x - 50.f, 0, c.y - 25.f), vec3(c.x + 25.f, 0, c.y + 25.f)});
}

// Beachfront: a row of pastel houses and cafes facing the sea along the boulevard, and a raised
// boardwalk on the beach side, so the town runs down to the water.
void addBeachfront(noise::Rng& r) {
    for (float x = -620.f; x < 1350.f; x += r.range(34.f, 48.f)) {
        if (x > 520.f && x < 960.f) continue;  // marina
        bool street = false;
        for (float sx : {-280.f, 200.f, 680.f, -520.f})
            if (std::abs(x - sx) < 22.f) street = true;
        if (street) continue;
        float bz = world::boulevardZ(x);
        float w = r.range(10.f, 15.f), d = r.range(8.f, 11.f);
        addHouse({x, bz - 9.f - d * 0.5f - 6.f}, w, d, r.f() < 0.4f ? 2 : 1, true, r);
    }
    // boardwalk on the beach side (deck on posts)
    for (float x = -600.f; x < 1300.f; x += 6.f) {
        if (x > 520.f && x < 960.f) continue;
        float z0 = world::boulevardZ(x) + 8.f, z1 = world::boulevardZ(x + 6.f) + 8.f;
        float zc = (z0 + z1) * 0.5f;
        float g = std::max(world::height(x + 3.f, zc + 2.5f), 0.5f);
        float top = std::max(g + 0.45f, world::height(x + 3.f, zc - 1.f) + 0.25f);
        addBox({x, top - 0.12f, zc}, {x + 6.05f, top, zc + 5.f}, vec3(0.9f, 0.82f, 0.72f), MAT_DECK, false, 0.5f);
        g_floors.push_back({vec3(x, top - 0.6f, zc), vec3(x + 6.05f, top, zc + 5.f)});
        for (int s = 0; s < 2; ++s) addBox({x + 0.1f, g - 1.f, zc + s * 4.8f}, {x + 0.3f, top - 0.12f, zc + s * 4.8f + 0.2f}, vec3(0.5f, 0.4f, 0.3f), MAT_BARK, false, 1.f);
        if ((int)(x / 6.f) % 2 == 0)  // railing
            addBox({x, top, zc + 4.9f}, {x + 6.05f, top + 0.08f, zc + 5.f}, vec3(1.6f), MAT_PAINT, false, 1.f);
        if ((int)(x / 6.f) % 8 == 0) {
            addBox({x, top, zc + 4.88f}, {x + 0.1f, top + 1.f, zc + 5.f}, vec3(1.6f), MAT_PAINT, false, 1.f);
            if ((int)(x / 6.f) % 24 == 0) addLamp(vec3(x + 3.f, top, zc + 0.3f), vec2(0, 1));
        }
    }
}

// Out-of-town store next to a road near `target`: searches for a flat land lot ~24 m off a road,
// away from other buildings, the store facing the road, with a small car park in front.
void addRoadsideShop(vec2 target, ShopKind kind, const char* name, vec3 color) {
    vec2 best(0);
    float bestScore = 1e9f;
    const world::Rect& T = world::kTown;
    for (float dz = -320.f; dz <= 320.f; dz += 8.f)
        for (float dx = -320.f; dx <= 320.f; dx += 8.f) {
            vec2 c = target + vec2(dx, dz);
            if (c.x > T.x0 - 30 && c.x < T.x1 + 30 && c.y > T.z0 - 30 && c.y < T.z1 + 30) continue;
            float rd = world::roadDistance(c.x, c.y);
            if (rd < 21.f || rd > 30.f) continue;
            if (world::landness(c.x, c.y) < 25.f) continue;
            float h = world::height(c.x, c.y);
            if (h < 1.5f) continue;
            float slope = 0;
            for (vec2 o : {vec2(-20, -14), vec2(20, -14), vec2(-20, 14), vec2(20, 14)}) slope = std::max(slope, std::abs(world::height(c.x + o.x, c.y + o.y) - h));
            if (slope > 2.2f) continue;
            bool clash = false;
            for (const Building& b : g_buildings)
                if (c.x > b.min.x - 45 && c.x < b.max.x + 45 && c.y > b.min.y - 45 && c.y < b.max.y + 45) clash = true;
            if (clash) continue;
            float score = glm::length(c - target) + slope * 20.f;
            if (score < bestScore) bestScore = score, best = c;
        }
    if (bestScore > 1e8f) {
        logInfo("Roadside shop %s: no lot found near %.0f %.0f", name, target.x, target.y);
        return;
    }
    // face whichever side (north/south) is closer to the road
    bool facesSouth = world::roadDistance(best.x, best.y + 26.f) < world::roadDistance(best.x, best.y - 26.f);
    float s = facesSouth ? 1.f : -1.f;
    float pz0 = best.y + s * 12.f, pz1 = best.y + s * 30.f;
    float y = 0;  // level the lot (shop + car park) to its mean height; the terrain blends back over 14 m
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) y += world::height(best.x - 20.f + i * 10.f, std::min(best.y - 14.f, pz1) + j * 0.25f * (std::abs(pz1 - best.y) + 14.f + 14.f)) / 25.f;
    world::addPad({best.x - 22.f, std::min(best.y - 15.f, pz1), best.x + 22.f, std::max(best.y + 15.f, pz1)}, y, 14.f);
    // levelled pad + car park towards the road
    addBox({best.x - 21.f, y - 4.f, best.y - 14.f}, {best.x + 21.f, y + 0.05f, best.y + 14.f}, vec3(0.75f), MAT_CONCRETE, false, 0.3f);
    addBox({best.x - 20.f, y - 4.f, std::min(pz0, pz1)}, {best.x + 20.f, y + 0.04f, std::max(pz0, pz1)}, vec3(0.8f), MAT_ASPHALT, false, 0.15f);
    g_clear.push_back({vec3(best.x - 30.f, 0, std::min(best.y - 20.f, pz1) - 4.f), vec3(best.x + 30.f, 0, std::max(best.y + 20.f, pz1) + 4.f)});
    addShop(best, 28.f, 18.f, facesSouth, kind, name, color);
    logInfo("Roadside shop %s at %.0f %.0f", name, best.x, best.y);
}

void addTown(noise::Rng& r) {
    // Shops are spread over the whole town (and a few out along the roads) so errands mean driving around.
    struct ShopDef {
        float bx, bz;  // block min corner
        bool south;    // true: store on the block's north edge facing north; false: south edge facing south
        ShopKind kind;
        const char* name;
        vec3 color;
    };
    const ShopDef shops[] = {
        {440.f, -1120.f, true, ShopKind::Grocery, "Calder Market", {0.2f, 0.75f, 0.3f}},
        {-400.f, -1840.f, true, ShopKind::PawnShop, "Lucky Anchor Pawn", {0.95f, 0.75f, 0.2f}},
        {-40.f, -1600.f, true, ShopKind::DiveShop, "Deep Blue Dive & Treasure", {0.1f, 0.55f, 0.95f}},
        {800.f, -1840.f, true, ShopKind::Hardware, "Calder Hardware", {0.8f, 0.2f, 0.2f}},
        {-160.f, -1000.f, false, ShopKind::Restaurant, "The Salty Gull", {0.95f, 0.3f, 0.3f}},
        {200.f, -1600.f, true, ShopKind::Police, "Calder Police", {0.2f, 0.3f, 0.9f}},
        {-280.f, -1360.f, false, ShopKind::Aquarium, "Calder Aquarium", {0.4f, 0.4f, 1.0f}},
    };
    auto isShopBlock = [&](float bx, float bz) {
        for (auto& s : shops)
            if (std::abs(bx - s.bx) < 1.f && std::abs(bz - s.bz) < 1.f) return true;
        return false;
    };
    for (auto& s : shops) {
        float bz = s.bz;
        // shop at the front of the block, facing main street
        vec2 c(s.bx + 60.f, s.south ? bz + 8.5f + 14.f : bz + 120.f - 8.5f - 14.f);
        addShop(c, 34.f, 22.f, !s.south, s.kind, s.name, s.color);
        // two small side lots beside the store, the rest of the block stays green (trees, grass)
        float pz0 = s.south ? bz + 8.5f : bz + 120.f - 8.5f - 34.f, pz1 = pz0 + 34.f;
        for (float lx : {s.bx + 11.f, s.bx + 80.f})
            addBox({lx, world::kTownHeight - 0.2f, pz0}, {lx + 29.f, world::kTownHeight + 0.04f, pz1}, vec3(0.8f), MAT_ASPHALT, false, 0.15f);
        for (float lx = s.bx + 13.f; lx < s.bx + 108.f; lx += 3.2f) {
            if (lx > s.bx + 39.f && lx < s.bx + 81.f) continue;
            float mz = s.south ? pz1 - 6.f : pz0;  // bay lines
            addBox({lx, world::kTownHeight + 0.04f, mz}, {lx + 0.12f, world::kTownHeight + 0.05f, mz + 6.f}, vec3(1.f), MAT_PLAIN, false, 1.f);
        }
        g_clear.push_back({vec3(s.bx + 6.f, 0, pz0 - 2.f), vec3(s.bx + 114.f, 0, pz1 + 4.f)});
    }
    // gas station in town (east end of main street)
    addGasStation({860.f, -1501.f}, true, "Calder Fuel");  // forecourt opens onto the main street (z = -1480)
    // suburban houses everywhere else: 2 x 2 big lots per block (~350 houses in total)
    const float X0 = world::kTown.x0, X1 = world::kTown.x1, Z0 = world::kTown.z0, Z1 = world::kTown.z1;
    int houses = 0;
    for (float bx = X0; bx < X1 - 1.f; bx += 120.f)
        for (float bz = Z0; bz < Z1 - 1.f; bz += 120.f) {
            if (isShopBlock(bx, bz)) continue;
            if (std::abs(bx - 800.f) < 1.f && std::abs(bz - (-1600.f)) < 1.f) continue;  // gas station block
            // a few blocks become parks (grass + trees from the vegetation system)
            if (noise::hash01((int)bx * 7 + 13, (int)bz * 3 + 5) < 0.07f) continue;
            for (int lz = 0; lz < 2; ++lz)
                for (int lx = 0; lx < 2; ++lx) {
                    float cx = bx + 8.5f + 25.75f + lx * 51.5f + r.range(-4.f, 4.f);
                    bool south = lz == 1;  // houses in the south half face the south street
                    float w = r.range(11.f, 16.f), d = r.range(9.f, 13.f);
                    float cz = south ? bz + 120.f - 8.5f - 12.f - d / 2 : bz + 8.5f + 12.f + d / 2;
                    if (std::abs(bx - 560.f) < 1.f && std::abs(bz - (-1000.f)) < 1.f && south) continue;  // player's lot
                    if (r.f() < 0.05f) continue;  // empty lot
                    addHouse({cx, cz}, w, d, r.f() < 0.35f ? 2 : 1, south, r);
                    // driveway beside the house
                    float s = south ? 1.f : -1.f, dz0 = south ? cz + d / 2 : cz - d / 2, dz1 = south ? bz + 120.f - 6.f : bz + 6.f;
                    float dx = cx + w / 2 + 1.5f;
                    addBox({dx, world::kTownHeight - 0.2f, std::min(dz0, dz1)}, {dx + 3.4f, world::kTownHeight + 0.04f, std::max(dz0, dz1)},
                           vec3(0.72f), MAT_CONCRETE, false, 0.4f);
                    // a parked car (Sketchfab car pack) in most driveways; hashed so the town layout RNG is untouched
                    float hc = noise::hash01((int)(cx * 3.f) + 101, (int)(cz * 3.f) + 7);
                    if (hc < 0.62f) {
                        int ci = std::min(9, (int)(noise::hash01((int)cx + 17, (int)cz + 29) * 10.f));
                        std::string cn = "cars/car_" + std::to_string(ci);
                        float yaw = noise::hash01((int)cz + 3, (int)cx + 5) < 0.5f ? 0.f : 3.14159f;
                        placeModel(cn.c_str(), {dx + 1.7f, world::kTownHeight + 0.04f, dz1 - s * 3.4f}, yaw, 1.f, true);
                    }
                    ++houses;
                }
        }
    logInfo("Town: %d houses", houses);
    // out-of-town stores: fish market at the marina, bait & tackle by the beach, outfitter near the hunting grounds
    addRoadsideShop(world::kMarinaBasin.center() + vec2(0, -60), ShopKind::FishMarket, "Calder Fish Market", {0.3f, 0.8f, 0.85f});
    addRoadsideShop({300.f, -330.f}, ShopKind::BaitTackle, "Hook, Line & Sinker", {0.95f, 0.45f, 0.1f});
    addRoadsideShop({-1250.f, -1350.f}, ShopKind::GunShop, "Ridgeback Outdoors", {0.4f, 0.6f, 0.25f});
}

// Seaside Gas sits right beside the town -> marina road, forecourt touching the asphalt.
void addSecondGas() {
    const float z = -640.f;
    float bx = 680.f, bd = 1e9f;
    for (float x = 560.f; x <= 800.f; x += 0.5f) {
        float d = world::roadDistance(x, z);
        if (d < bd) bd = d, bx = x;
    }
    float rh = world::kTownHeight, rw = 12.f;
    world::roadDistance(bx, z, &rh, &rw);
    addGasStation({bx + rw * 0.5f + 22.5f, z}, false, "Seaside Gas", rh);
}

void buildGrid() {
    g_boxGrid.clear();
    for (int i = 0; i < (int)g_boxes.size(); ++i) {
        const Box& b = g_boxes[i];
        int x0 = (int)std::floor(b.min.x / 32.f), x1 = (int)std::floor(b.max.x / 32.f);
        int z0 = (int)std::floor(b.min.z / 32.f), z1 = (int)std::floor(b.max.z / 32.f);
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) g_boxGrid[ckey(x, z)].push_back(i);
    }
}

}  // namespace

// ---------------------------------------------------------------------------------------------
void init() {
    noise::Rng r(4242);
    addPlayerHouse();
    addRoadsAndLamps();
    addTown(r);
    addBeachfront(r);
    addFarm(r);
    for (const world::CaveSite& cv : world::caves()) addCave(cv, r);
    addSecondGas();
    addMarina();
    addAirfield();
    for (auto& f : g_floors) g_boxes.push_back(f);
    buildGrid();
    size_t tris = 0;
    for (auto& [k, c] : g_cells) {
        c->mOpaque = c->opaque.upload();
        c->mWinLit = c->winLit.upload();
        c->mWinDark = c->winDark.upload();
        c->mLamp = c->lampHeads.upload();
        c->mGlow = c->glow.upload();
        tris += c->opaque.i.size() / 3;
        c->opaque = {};
        c->winLit = {};
        c->winDark = {};
        c->lampHeads = {};
        c->glow = {};
    }
    logInfo("Structures: %d buildings, %d colliders, %d lamps, %d cells, %zu triangles", (int)g_buildings.size(),
            (int)g_boxes.size(), (int)g_lamps.size(), (int)g_cells.size(), tris);
}

const std::vector<Building>& buildings() { return g_buildings; }

const Building* shopAt(const vec3& p, float radius) {
    const Building* best = nullptr;
    float bd = radius;
    for (auto& b : g_buildings) {
        if (b.shop == ShopKind::None && b.type != BType::PlayerHouse) continue;
        float d = glm::length(vec2(b.door.x - p.x, b.door.z - p.z));
        if (d < bd) {
            bd = d;
            best = &b;
        }
    }
    return best;
}

const Building* findShop(ShopKind k) {
    for (auto& b : g_buildings)
        if (b.shop == k) return &b;
    return nullptr;
}

bool blocked(float x, float z, float pad) {
    for (auto& c : g_clear)
        if (x > c.min.x - pad && x < c.max.x + pad && z > c.min.z - pad && z < c.max.z + pad) return true;
    int gx = (int)std::floor(x / 32.f), gz = (int)std::floor(z / 32.f);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            auto it = g_boxGrid.find(ckey(gx + dx, gz + dz));
            if (it == g_boxGrid.end()) continue;
            for (int i : it->second) {
                const Box& b = g_boxes[i];
                if (x > b.min.x - pad && x < b.max.x + pad && z > b.min.z - pad && z < b.max.z + pad) return true;
            }
        }
    // house lots: keep 6 m around every building (only buildings in/near town or the airfield)
    if (!world::kTown.contains(x, z, 60.f) && !world::kAirfield.contains(x, z, 60.f) && !(x > 500.f && x < 950.f && z > -700.f && z < -300.f)) return false;
    for (auto& b : g_buildings)
        if (x > b.min.x - 6 - pad && x < b.max.x + 6 + pad && z > b.min.y - 6 - pad && z < b.max.y + 6 + pad) return true;
    return false;
}

void collidersNear(const vec3& mn, const vec3& mx, std::vector<Box>& out) {
    int x0 = (int)std::floor(mn.x / 32.f), x1 = (int)std::floor(mx.x / 32.f);
    int z0 = (int)std::floor(mn.z / 32.f), z1 = (int)std::floor(mx.z / 32.f);
    static std::vector<int> seen;
    seen.clear();
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            auto it = g_boxGrid.find(ckey(x, z));
            if (it == g_boxGrid.end()) continue;
            for (int i : it->second) {
                if (std::find(seen.begin(), seen.end(), i) != seen.end()) continue;
                seen.push_back(i);
                const Box& b = g_boxes[i];
                if (b.max.x < mn.x || b.min.x > mx.x || b.max.y < mn.y || b.min.y > mx.y || b.max.z < mn.z || b.min.z > mx.z) continue;
                out.push_back(b);
            }
        }
    // garage door (closed part)
    if (g_garageOpen < 0.95f) {
        float bottom = 6.f + g_garageOpen * 2.6f;
        Box gd{vec3(619.f, bottom, -909.3f), vec3(626.f, 8.8f, -909.f)};
        if (!(gd.max.x < mn.x || gd.min.x > mx.x || gd.max.y < mn.y || gd.min.y > mx.y || gd.max.z < mn.z || gd.min.z > mx.z)) out.push_back(gd);
    }
}

float floorHeight(float x, float z, float yRef) {
    float best = -1e9f;
    // town sidewalks (visual strips, not colliders): 6 - 8.5 m either side of each grid street, 0.15 m curb
    const world::Rect& T = world::kTown;
    if (T.contains(x, z, 9.f) && world::kTownHeight + 0.15f <= yRef + 0.6f) {
        float gx = std::fmod(x - T.x0 + 120.f * 1000.f, 120.f), gz = std::fmod(z - T.z0 + 120.f * 1000.f, 120.f);
        float dx = std::min(gx, 120.f - gx), dz = std::min(gz, 120.f - gz);
        bool inside = T.contains(x, z, 8.5f);
        bool sx = inside && dx >= 6.f && dx <= 8.5f && dz >= 6.f;
        bool sz = inside && dz >= 6.f && dz <= 8.5f && dx >= 6.f;
        if (sx || sz) best = world::kTownHeight + 0.15f;
    }
    std::vector<Box> near;
    collidersNear(vec3(x - 0.1f, yRef - 50.f, z - 0.1f), vec3(x + 0.1f, yRef + 0.6f, z + 0.1f), near);
    for (auto& b : near)
        if (x >= b.min.x && x <= b.max.x && z >= b.min.z && z <= b.max.z && b.max.y <= yRef + 0.6f) best = std::max(best, b.max.y);
    return best;
}

const std::vector<Box>& interiors() { return g_interiors; }

vec3 anchor(const std::string& n) {
    auto it = g_anchors.find(n);
    if (it == g_anchors.end()) {
        logWarn("Unknown anchor %s", n.c_str());
        return vec3(0, 10, 0);
    }
    return it->second.first;
}
float anchorYaw(const std::string& n) {
    auto it = g_anchors.find(n);
    return it == g_anchors.end() ? 0.f : it->second.second;
}
const std::vector<TrafficLight>& trafficLights() { return g_traffic; }
const std::vector<Lamp>& lamps() { return g_lamps; }
void setGarageDoorOpen(float t) { g_garageOpen = std::clamp(t, 0.f, 1.f); }

void submit(RenderList& list, const vec3& cam, float night) {
    for (const PlacedModel& p : g_placed) {
        float d = glm::length(p.c - cam) - p.r;
        if (d > 160.f + p.r * 20.f) continue;
        p.m->submit(list, p.xf, p.m->lodFor(std::max(0.f, d)), p.tint);
    }
    for (auto& [k, c] : g_cells) {
        vec3 center = (c->bmin + c->bmax) * 0.5f;
        float r = glm::length(c->bmax - c->bmin) * 0.5f;
        if (glm::length(center - cam) - r > 2600.f) continue;
        DrawItem d;
        d.world = true;
        d.mesh = &c->mOpaque;
        d.mat.twoSided = true;  // roofs/ceilings stay solid when seen from inside or below
        list.items.push_back(d);
        DrawItem wl;
        wl.mesh = &c->mWinLit;
        wl.mat.layer = MAT_PLAIN;
        wl.mat.tint = vec4(0.08f, 0.1f, 0.12f, 1);
        wl.mat.rough = 0.08f;
        wl.mat.metal = 0.3f;
        wl.mat.emissive = vec3(1.0f, 0.72f, 0.42f) * night * 1.6f;
        wl.mat.castShadow = false;
        list.items.push_back(wl);
        DrawItem wd = wl;
        wd.mesh = &c->mWinDark;
        wd.mat.emissive = vec3(0);
        list.items.push_back(wd);
        DrawItem lh;
        lh.world = true;
        lh.mesh = &c->mLamp;
        lh.mat.emissive = vec3(1.0f, 0.82f, 0.6f) * (0.3f + night * 6.f);
        lh.mat.castShadow = false;
        list.items.push_back(lh);
        if (c->mGlow.indexCount() > 0) {  // coloured interior glows (light panels, tank backlights, accent bands): always on
            DrawItem g = lh;
            g.mesh = &c->mGlow;
            g.mat.emissive = vec3(2.2f);
            g.mat.emissiveFromAlbedo = true;
            list.items.push_back(g);
        }
    }
    // sectional garage door: 5 hinged panels riding a track (vertical, a tight curve, then along the ceiling)
    for (int i = 0; i < 5; ++i) {
        const float Hv = 2.8f, R = 0.25f, panel = 0.56f, zDoor = -909.15f;
        float s = (i + 0.5f) * panel + g_garageOpen * Hv;
        float y, z, a;
        if (s <= Hv) {
            y = 6.f + s, z = zDoor, a = 0.f;
        } else if (s <= Hv + 1.5708f * R) {
            a = (s - Hv) / R;
            y = 6.f + Hv + R * std::sin(a), z = zDoor - R * (1.f - std::cos(a));
        } else {
            a = 1.5708f;
            y = 6.f + Hv + R, z = zDoor - R - (s - Hv - 1.5708f * R);
        }
        DrawItem gd;
        gd.mesh = &g_garageDoor;
        gd.model = glm::rotate(glm::translate(glm::mat4(1), vec3(622.5f, y, z)), -a, vec3(1, 0, 0));
        gd.mat.layer = MAT_SIDING;
        gd.mat.tint = vec4(0.92f, 0.92f, 0.9f, 1);
        gd.mat.uvScale = 0.6f;
        list.items.push_back(gd);
    }
    // nearest lamps as real lights
    struct L {
        float d;
        const Lamp* l;
    };
    static std::vector<L> near;
    near.clear();
    for (auto& l : g_lamps) {
        if (l.street && night < 0.05f) continue;
        float d = glm::length(l.pos - cam);
        if (d < 260.f) near.push_back({d, &l});
    }
    std::sort(near.begin(), near.end(), [](const L& a, const L& b) { return a.d < b.d; });
    for (size_t i = 0; i < near.size() && i < 96; ++i) {
        const Lamp& l = *near[i].l;
        float inten = l.street ? night * 22.f : 14.f;
        list.lights.push_back({vec4(l.pos, l.radius), vec4(l.color, inten), vec4(0, -1, 0, -2.f)});
    }
}

}  // namespace structures
