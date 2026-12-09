// Activities: shops, metal detecting + digging, trash bins, rod fishing, spearfishing, sharks,
// campfires + cooking, island crafting, shelters, companions (Sam, Uncle Ray), flight-school rings.
#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <random>

#include "core/audio.h"
#include "core/input.h"
#include "game/game.h"
#include "game/props.h"
#include "game/reef.h"
#include "game/wildlife.h"
#include "gfx/model.h"
#include "gfx/texture.h"
#include "ui/icons.h"
#include "ui/ui.h"
#include "vehicles/vehicles.h"
#include "world/ocean.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::mat4;
using glm::vec2;
using glm::vec3;
using structures::ShopKind;

namespace {
constexpr float PI = 3.14159265f;
constexpr float kSharkYaw = PI;   // model nose is +Z; turn it to our -Z forward
constexpr float kFishYaw = PI;
std::mt19937 g_r(4242);
float rnd(float a, float b) { return std::uniform_real_distribution<float>(a, b)(g_r); }

std::unique_ptr<Mesh> g_shark, g_bobber, g_ring, g_shelter, g_shelter2, g_rack, g_collector, g_logBig;

struct MB {
    WorldMeshData w;
    void box(vec3 c, vec3 h, vec3 col, int mat = MAT_PLAIN, mat4 r = mat4(1)) { w.add(meshgen::box(h), glm::translate(mat4(1), c) * r, col, mat, 1.f); }
    void sphere(vec3 c, vec3 r, vec3 col, int mat = MAT_PLAIN) { w.add(meshgen::sphere(1.f, 18, 12), glm::translate(mat4(1), c) * glm::scale(mat4(1), r), col, mat, 1.f); }
    void cyl(mat4 m, float r, float h, vec3 col, int mat = MAT_PLAIN) { w.add(meshgen::cylinder(r, h, 10), m, col, mat, 1.f); }
    std::unique_ptr<Mesh> up() { return std::make_unique<Mesh>(w.upload()); }
};

void buildMeshes() {
    if (g_shark) return;
    {  // shark, nose at -Z, ~3.2 m
        MB b;
        vec3 top(0.32f, 0.36f, 0.4f), belly(0.85f);
        b.sphere({0, 0, 0}, {0.42f, 0.5f, 1.6f}, top);
        b.sphere({0, -0.18f, -0.2f}, {0.36f, 0.32f, 1.3f}, belly);
        b.box({0, 0.62f, 0.05f}, {0.05f, 0.38f, 0.3f}, top, MAT_PLAIN, glm::rotate(mat4(1), -0.5f, vec3(1, 0, 0)));  // dorsal
        for (int s = -1; s <= 1; s += 2)
            b.box({s * 0.55f, -0.25f, -0.4f}, {0.38f, 0.04f, 0.2f}, top, MAT_PLAIN, glm::rotate(mat4(1), s * -0.35f, vec3(0, 0, 1)));  // pectorals
        b.box({0, 0.25f, 1.75f}, {0.05f, 0.5f, 0.2f}, top, MAT_PLAIN, glm::rotate(mat4(1), 0.6f, vec3(1, 0, 0)));  // tail upper
        b.box({0, -0.2f, 1.7f}, {0.05f, 0.3f, 0.15f}, top, MAT_PLAIN, glm::rotate(mat4(1), -0.6f, vec3(1, 0, 0)));
        for (int s = -1; s <= 1; s += 2) b.sphere({s * 0.3f, 0.1f, -1.2f}, vec3(0.05f), vec3(0.02f));
        b.box({0, -0.3f, -1.35f}, {0.22f, 0.04f, 0.1f}, vec3(0.5f, 0.1f, 0.1f));  // mouth
        for (int k = -3; k <= 3; ++k) b.box({k * 0.06f, -0.27f, -1.42f}, {0.012f, 0.03f, 0.01f}, vec3(0.95f));
        g_shark = b.up();
    }
    {
        MB b;
        b.sphere({0, 0.04f, 0}, vec3(0.07f), vec3(0.9f, 0.1f, 0.05f));
        b.sphere({0, 0.09f, 0}, vec3(0.05f), vec3(0.95f));
        g_bobber = b.up();
    }
    {
        MB b;
        b.w.add(meshgen::torus(9.f, 0.5f, 40, 8), glm::rotate(mat4(1), PI / 2, vec3(1, 0, 0)), vec3(1.f, 0.55f, 0.1f), MAT_PLAIN, 1.f);
        g_ring = b.up();
    }
    vec3 wood(0.45f, 0.32f, 0.2f), frond(0.4f, 0.55f, 0.22f);
    {  // lean-to
        MB b;
        for (int s = -1; s <= 1; s += 2) b.cyl(glm::translate(mat4(1), vec3(s * 1.4f, 0, -1.f)), 0.06f, 1.9f, wood, MAT_BARK);
        b.cyl(glm::translate(mat4(1), vec3(-1.5f, 1.85f, -1.f)) * glm::rotate(mat4(1), -PI / 2, vec3(0, 0, 1)), 0.06f, 3.f, wood, MAT_BARK);
        b.box({0, 0.95f, 0.f}, {1.55f, 0.05f, 1.3f}, frond, MAT_JUNGLE, glm::rotate(mat4(1), 0.95f, vec3(1, 0, 0)));
        b.box({0, 0.05f, -0.4f}, {1.2f, 0.05f, 0.8f}, frond * 0.8f, MAT_JUNGLE);  // bedding
        g_shelter = b.up();
    }
    {  // sturdy hut
        MB b;
        for (int x = -1; x <= 1; x += 2)
            for (int z = -1; z <= 1; z += 2) b.cyl(glm::translate(mat4(1), vec3(x * 1.8f, 0, z * 1.6f)), 0.1f, 2.2f, wood, MAT_BARK);
        b.box({0, 0.3f, 0}, {1.9f, 0.08f, 1.7f}, vec3(0.6f, 0.45f, 0.3f), MAT_PLANKS);
        b.box({0, 1.2f, 1.65f}, {1.9f, 0.9f, 0.06f}, wood, MAT_BARK);
        for (int s = -1; s <= 1; s += 2) b.box({s * 1.85f, 1.2f, 0}, {0.06f, 0.9f, 1.7f}, wood, MAT_BARK);
        for (int s = -1; s <= 1; s += 2) b.box({s * 1.05f, 2.75f, 0}, {1.25f, 0.06f, 2.0f}, frond, MAT_JUNGLE, glm::rotate(mat4(1), s * -0.55f, vec3(0, 0, 1)));
        b.box({1.2f, 0.55f, 1.f}, {0.45f, 0.25f, 0.3f}, vec3(0.5f, 0.35f, 0.2f), MAT_PLANKS);  // chest
        g_shelter2 = b.up();
    }
    {  // smoking rack
        MB b;
        for (int s = -1; s <= 1; s += 2) b.cyl(glm::translate(mat4(1), vec3(s * 0.8f, 0, 0)), 0.05f, 1.5f, wood, MAT_BARK);
        for (int k = 0; k < 3; ++k) b.box({0, 0.9f + k * 0.25f, 0}, {0.85f, 0.025f, 0.025f}, wood, MAT_BARK);
        g_rack = b.up();
    }
    {  // rain collector: frond funnel on sticks + shell
        MB b;
        for (int k = 0; k < 3; ++k) {
            float a = k * 2.094f;
            b.cyl(glm::translate(mat4(1), vec3(std::cos(a) * 0.5f, 0, std::sin(a) * 0.5f)) * glm::rotate(mat4(1), 0.25f, vec3(std::sin(a), 0, -std::cos(a))), 0.03f, 1.2f, wood, MAT_BARK);
        }
        b.w.add(meshgen::cone(0.7f, 0.5f, 12), glm::translate(mat4(1), vec3(0, 1.4f, 0)) * glm::rotate(mat4(1), PI, vec3(1, 0, 0)), frond, MAT_JUNGLE, 1.f);
        b.sphere({0, 0.15f, 0}, {0.18f, 0.12f, 0.18f}, vec3(0.4f, 0.28f, 0.15f));
        g_collector = b.up();
    }
    {
        MB b;
        b.cyl(glm::translate(mat4(1), vec3(-3.f, 0.35f, 0)) * glm::rotate(mat4(1), -PI / 2, vec3(0, 0, 1)), 0.35f, 6.f, vec3(0.5f, 0.38f, 0.25f), MAT_BARK);
        g_logBig = b.up();
    }
}

void draw(RenderList& l, const Mesh* m, const mat4& M, bool world = true) {
    if (!m) return;
    DrawItem d;
    d.mesh = m;
    d.model = M;
    d.world = world;
    l.items.push_back(d);
}

vec3 seaSpot(float x, float depth) {
    float z = world::coastZ(x) + 5.f;
    for (int k = 0; k < 400; ++k, z += 5.f)
        if (world::height(x, z) < -depth) break;
    return {x, world::height(x, z), z};
}

constexpr float kCookDone = 18.f, kCookBurn = 50.f;  // seconds on a campfire: raw < done < cooked < burn
ImU32 catColor(ItemCat c) { return icons::catColor((int)c); }
bool rawFood(int id) { return id == IT_MEAT || id == IT_CRAB || id == IT_FILLET || isFish(id); }
int cookedOf(int id) { return id == IT_MEAT ? IT_MEAT_COOKED : id == IT_CRAB ? IT_CRAB_COOKED : IT_FILLET_COOKED; }

struct Recipe {
    const char* name;
    int out, outN;
    std::vector<std::pair<int, int>> need;
    int place;  // 0 item, 1 campfire, 2 shelter, 3 rain collector, 4 raft, 5 hut, 6 smoking rack
    bool fire = false;
    const char* desc;
};
const std::vector<Recipe>& recipes() {
    static std::vector<Recipe> r = {
        {"Rope", IT_ROPE, 1, {{IT_FIBER, 3}}, 0, false, "Twisted plant fiber."},
        {"Stone Knife", IT_STONE_KNIFE, 1, {{IT_FLINT, 1}, {IT_STICK, 1}, {IT_FIBER, 1}}, 0, false, "Opens coconuts, skins animals."},
        {"Wooden Spear", IT_SPEAR, 1, {{IT_STICK, 2}, {IT_FLINT, 1}, {IT_FIBER, 1}}, 0, false, "Spear fish in the shallows and lagoon."},
        {"Torch", IT_TORCH, 1, {{IT_STICK, 1}, {IT_FROND, 1}, {IT_RESIN, 1}}, 0, false, "Light for caves; scares animals."},
        {"Bow", IT_BOW, 1, {{IT_BAMBOO, 1}, {IT_ROPE, 1}}, 0, false, "Quiet hunting weapon."},
        {"Arrows x5", IT_ARROW, 5, {{IT_STICK, 2}, {IT_FLINT, 1}, {IT_FROND, 1}}, 0, false, "Ammo for the bow."},
        {"Bandage", IT_BANDAGE, 1, {{IT_CLOTH, 1}}, 0, false, "Stops bleeding."},
        {"Herbal Poultice", IT_POULTICE, 1, {{IT_MEDLEAF, 2}}, 0, false, "Fights infection."},
        {"Splint", IT_SPLINT, 1, {{IT_STICK, 2}, {IT_CLOTH, 1}, {IT_ROPE, 1}}, 0, false, "For a broken leg."},
        {"Boiled Water", IT_BOILEDWATER, 1, {{IT_DIRTYWATER, 1}}, 0, true, "Safe to drink. Needs a fire."},
        {"Campfire", 0, 0, {{IT_STONE, 4}, {IT_STICK, 3}}, 1, false, "Warmth, light, cooking. Light it with the fire starter or flint."},
        {"Lean-to Shelter", 0, 0, {{IT_STICK, 6}, {IT_FROND, 8}, {IT_ROPE, 2}}, 2, false, "Keeps the rain off. Sleep here."},
        {"Rain Collector", 0, 0, {{IT_FROND, 4}, {IT_STICK, 3}, {IT_COCONUT_SHELL, 1}}, 3, false, "Collects clean water when it rains."},
        {"Sturdy Hut + Chest", 0, 0, {{IT_LOG, 6}, {IT_ROPE, 4}, {IT_FROND, 10}}, 5, false, "Upgrade the shelter. Has a storage chest."},
        {"Smoking Rack", 0, 0, {{IT_STICK, 6}, {IT_ROPE, 2}}, 6, true, "Smoked meat never spoils."},
        {"Raft", 0, 0, {{IT_LOG, 8}, {IT_ROPE, 6}, {IT_FROND, 4}}, 4, false, "Reach the offshore wreck and sandbar."},
        {"Forged Propeller", IT_PROPELLER, 1, {{IT_SCRAP, 3}, {IT_STONE, 2}}, 0, true, "Beat the bent blade straight on a forge stone. Needs a fire."},
        {"Patched Fuel Line", IT_TUBING, 1, {{IT_TUBING, 1}, {IT_TAPE, 1}}, 0, false, "Tubing taped to the fittings."},
        {"Wing Strut", IT_METALPLATE, 1, {{IT_BAMBOO, 2}, {IT_METALPLATE, 1}, {IT_ROPE, 2}}, 0, false, "Bamboo splinted with a metal plate."},
        {"Smoked Meat", IT_MEAT_SMOKED, 1, {{IT_MEAT_COOKED, 1}}, 0, true, "Needs the smoking rack."},
    };
    return r;
}
}  // namespace

// =============================================================================================
void Game::initActivities() {
    buildMeshes();
    st_.schools.clear();
    st_.sharks.clear();
    auto school = [&](vec3 c, int sp, int n, bool prot) { st_.schools.push_back({c + vec3(0, 2.5f, 0), sp, n, 6.f, prot}); };
    vec3 a = seaSpot(150.f, 7.f), b = seaSpot(-350.f, 6.f), d = seaSpot(600.f, 22.f), w = seaSpot(1500.f, 14.f);
    school(a, IT_SNAPPER, 8, false);
    school(a + vec3(10, 0, 6), IT_LIONFISH, 5, false);
    school(b, IT_GROUPER, 4, true);
    school(b + vec3(-8, 0, 5), IT_PARROTFISH, 6, true);
    school(d, IT_TUNA, 4, false);
    school(w, IT_BARRACUDA, 4, false);
    // reefs at every dive spot (built once, kept across chapters)
    reef::build(a, 34.f, 11, 1.4f);
    reef::build(b, 28.f, 12);
    reef::build(d, 26.f, 13, 0.8f);
    reef::build(w, 30.f, 14);
    reef::build(seaSpot(1100.f, 6.f), 22.f, 15);
    {  // the prologue dream reef: deep, dense, with a second patch where the glide ends
        vec3 dr = seaSpot(-760.f, 20.f);
        reef::build(dr, 30.f, 17, 2.2f);
        reef::build(dr + vec3(14, 0, -22), 20.f, 18, 1.8f);
    }
    vec3 lag = world::poi("lagoon");
    reef::build(vec3(lag.x, world::height(lag.x, lag.z), lag.z), 30.f, 16, 1.2f);
    school(vec3(lag.x, std::min(lag.y, -1.5f), lag.z), IT_SNAPPER, 10, false);
    school(vec3(lag.x + 25, std::min(world::height(lag.x + 25, lag.z + 15), -1.5f), lag.z + 15), IT_MACKEREL, 8, false);
    if (!st_.sam.ch.loaded()) st_.sam.ch.load(creatorLook_.female ? "Male_Adult_02" : "Female_Adult_02");
    if (!st_.uncle.ch.loaded()) st_.uncle.ch.load("Male_Adult_08");
    st_.sam.name = "Sam";
    st_.uncle.name = "Uncle Ray";
}

vec3 Game::spot(const std::string& n) const {
    if (n == "treasure1") return seaSpot(450.f, 4.f);
    if (n == "treasure2") return seaSpot(1100.f, 6.f);
    if (n == "reefA") return seaSpot(150.f, 7.f);
    if (n == "dream") return seaSpot(-760.f, 20.f);
    if (n == "reefB") return seaSpot(-350.f, 6.f);
    if (n == "deep") return seaSpot(600.f, 22.f);
    if (n == "wreck") return seaSpot(1500.f, 14.f);
    return world::poi(n);
}

void Game::spawnBuried(vec3 c, float r, int n, const std::vector<int>& ids, int tag, bool land) {
    for (int k = 0; k < n; ++k) {
        vec3 p;
        for (int t = 0; t < 80; ++t) {
            float a = rnd(0, 6.283f), d = std::sqrt(rnd(0, 1)) * r * (1.f + t / 40.f);
            p = c + vec3(std::cos(a) * d, 0, std::sin(a) * d);
            float h = world::height(p.x, p.z);
            if (!land) {
                if (h < -1.f) break;
                continue;
            }
            // on land, treasure is only ever buried in sand: never on a road, a slab or a lawn
            bool sand = world::biome(p.x, p.z, h).x > 0.6f || world::onIsland(p.x, p.z);
            bool paved = world::roadDistance(p.x, p.z) < 10.f || structures::floorHeight(p.x, p.z, h + 1.f) > h + 0.2f;
            if (h > 0.3f && sand && !paved) break;
        }
        WorldItem w;
        w.pos = vec3(p.x, std::max(world::height(p.x, p.z), structures::floorHeight(p.x, p.z, c.y + 1.f)), p.z);
        w.id = ids[k % ids.size()];
        w.buried = true;
        w.tag = tag;
        worldItems_.push_back(w);
    }
}

void Game::scatter(vec3 c, float r, int id, int n, bool island) {
    for (int k = 0; k < n; ++k) {
        float a = rnd(0, 6.283f), d = std::sqrt(rnd(0, 1)) * r;
        vec3 p = c + vec3(std::cos(a) * d, 0, std::sin(a) * d);
        float h = world::height(p.x, p.z);
        if (h < 0.4f || (island && !world::onIsland(p.x, p.z))) continue;
        dropItem(id, 1, 1.f, vec3(p.x, h + 0.2f, p.z));
    }
}

// =============================================================================================
void Game::updateActivities(float dt, bool controls) {
    Player& p = player_;
    const bool driving = veh::isDriving();
    // ---------------- shops ----------------
    if (!driving)
        for (const auto& b : structures::buildings()) {
            if (b.shop == ShopKind::None) continue;
            int kind = (int)b.shop;
            if (b.walkIn) {  // walk in and talk to the shopkeeper at the counter
                if (glm::length(vec2(b.door.x - p.pos.x, b.door.z - p.pos.z)) < 3.5f)
                    interact({b.door + vec3(0, 1.4f, 0), 3.5f, b.name + ": walk in, " + b.keeperName + " is at the counter", [] {}, false});
                if (glm::length(vec2(b.counter.x - p.pos.x, b.counter.z - p.pos.z)) > 3.2f || std::abs(b.counter.y - p.pos.y) > 2.f) continue;
                interact({b.counter + vec3(0, 1.1f, 0), 3.2f, "Talk to " + b.keeperName + " - " + b.name, [this, kind] { st_.shopOpen = kind; }});
                continue;
            }
            if (glm::length(vec2(b.door.x - p.pos.x, b.door.z - p.pos.z)) > 5.f) continue;
            interact({b.door + vec3(0, 1.f, 0), 4.f, "Enter " + b.name, [this, kind] { st_.shopOpen = kind; }});
        }
    // ---------------- trash bins ----------------
    for (vec3 bin : {structures::anchor("trash_bin"), structures::anchor("front_door") + vec3(5, 0, 3), world::poi("beach")}) {
        if (glm::length(bin - p.pos) > 4.f) continue;
        int n = 0;
        for (auto& s : p.trashBag.s) n += s.count;
        for (auto& s : p.pouch.s)
            if (isTrash(s.id)) n += s.count;
        Interaction i{bin + vec3(0, 1, 0), 3.f, n ? "Throw away trash (" + std::to_string(n) + ")" : "Trash bin (empty your trash here)", nullptr, n > 0};
        i.act = [this, n] {
            player_.trashBag.s.clear();
            player_.pouch.moveTo(player_.trashBag, [](int id) { return isTrash(id); });
            player_.trashBag.s.clear();
            st_.counters[K_BINNED] += n;
            ui::toast("Trash binned", "Beach's a little cleaner. +" + std::to_string(n), ui::kGreen, 3.f);
        };
        interact(i);
    }
    // ---------------- metal detector + digging ----------------
    st_.detectSignal = 0;
    if (p.equipped == IT_DETECTOR && !driving) {
        vec3 coil = p.pos + p.forward() * 1.1f;
        int best = -1;
        float bd = 14.f;  // detection range
        for (int k = 0; k < (int)worldItems_.size(); ++k) {
            const WorldItem& w = worldItems_[k];
            if (!w.buried) continue;
            float d = glm::length(vec2(w.pos.x - coil.x, w.pos.z - coil.z));
            if (d < bd && std::abs(w.pos.y - p.pos.y) < 6.f) bd = d, best = k;
        }
        if (best >= 0) {
            st_.detectSignal = 1.f - bd / 14.f;
            bool isTr = isTrash(worldItems_[best].id);
            if (bd < 1.3f) {
                bool can = p.pouch.has(IT_SCOOP) || p.underwater() || p.pouch.has(IT_STONE_KNIFE);
                Interaction i{worldItems_[best].pos + vec3(0, 0.3f, 0), 2.5f, can ? (p.underwater() ? "Fan away the sand" : "Dig here") : "Need a sand scoop to dig", nullptr, can};
                i.act = [this, best] { st_.digTarget = best; st_.digT = 0; };
                interact(i);
            }
            (void)isTr;
        }
    }
    if (st_.digTarget >= 0) {
        if (st_.digTarget >= (int)worldItems_.size() || !controls) st_.digTarget = -1;
        else {
            st_.digT += dt;
            ui::progress("Digging", st_.digT / 1.6f);
            player_.body.play(Anim::Dig, 0.2f);
            if (!p.underwater() && g_r() % 6 == 0) particles_.sand(worldItems_[st_.digTarget].pos, 2);
            if (std::fmod(st_.digT, 0.45f) < dt) audio::play(audio::S_DIG, p.underwater() ? 0.2f : 0.5f, 0.9f + (g_r() % 5) * 0.05f);
            if (st_.digT >= 1.6f) {
                WorldItem w = worldItems_[st_.digTarget];
                worldItems_.erase(worldItems_.begin() + st_.digTarget);
                st_.digTarget = -1;
                if (isTrash(w.id) && p.pouch.has(IT_TRASHBAG) && p.trashBag.canAdd(w.id)) {
                    p.trashBag.add(w.id);
                    ui::toast(std::string(item(w.id).name), "Into the trash bag", IM_COL32(140, 140, 140, 255), 2.5f);
                } else
                    giveItem(w.id, 1);
                if (w.tag >= 0 && w.tag < K_COUNTERS) st_.counters[w.tag]++;
                if (isTreasure(w.id)) ui::toast("Treasure!", std::string(item(w.id).name) + "  ~" + ui::money(item(w.id).value), ui::kGold, 4.f);
            }
        }
    }
    // ---------------- rod fishing ----------------
    bool boatRod = driving && veh::driving() == veh::Boat && std::abs(veh::get(veh::Boat).speed) < 1.f && p.pouch.has(IT_ROD);
    if ((p.equipped == IT_ROD && !driving && p.state == PState::Walk) || boatRod) {
        int bait = p.pouch.has(IT_WORMS) ? IT_WORMS : p.pouch.has(IT_SHRIMP) ? IT_SHRIMP : p.pouch.has(IT_SQUID) ? IT_SQUID
                 : p.pouch.has(IT_LURE_SPOON) ? IT_LURE_SPOON : p.pouch.has(IT_LURE_JIG) ? IT_LURE_JIG : IT_NONE;
        vec3 origin = boatRod ? veh::get(veh::Boat).pos + vec3(0, 1.5f, 0) : p.head();
        bool lmbP = input::captured() && input::mousePressed(GLFW_MOUSE_BUTTON_LEFT);
        bool lmbD = input::captured() && input::mouseDown(GLFW_MOUSE_BUTTON_LEFT);
        switch (st_.fishState) {
            case 0:
                if (lmbP) {
                    if (bait == IT_NONE) {
                        ui::toast("No bait", "Buy worms, shrimp, squid or a lure at Hook, Line & Sinker.", ui::kRed, 3.f);
                        break;
                    }
                    vec3 d = p.aimDir();
                    d.y = 0;
                    d = glm::normalize(d + vec3(1e-4f));
                    vec3 b = origin + d * 16.f;
                    if (world::height(b.x, b.z) > -0.6f) {
                        ui::toast("Cast into the water", "Face open water, then LMB.", ui::kRed, 2.f);
                        break;
                    }
                    st_.bobber = vec3(b.x, 0, b.z);
                    st_.fishState = 1;
                    st_.fishT = rnd(4.f, 11.f) * (bait >= IT_LURE_SPOON ? 1.3f : 1.f);
                    particles_.splash(st_.bobber, 0.3f);
                }
                break;
            case 1:
                st_.fishT -= dt;
                if (st_.fishT <= 0) {
                    st_.fishState = 2;
                    st_.fishT = 1.3f;
                    particles_.splash(st_.bobber, 0.5f);
                }
                if (lmbP && st_.fishT > 0.2f) st_.fishState = 0;
                break;
            case 2:
                st_.fishT -= dt;
                ui::prompt("LMB", "Strike!", true);
                if (lmbP) {
                    st_.fishState = 3;
                    st_.tension = 0.5f;
                    st_.reel = 0;
                    float dDeep = glm::length(vec2(st_.bobber.x, st_.bobber.z) - vec2(spot("deep").x, spot("deep").z));
                    float dB = glm::length(vec2(st_.bobber.x, st_.bobber.z) - vec2(spot("reefB").x, spot("reefB").z));
                    float depth = -world::height(st_.bobber.x, st_.bobber.z);
                    if (dB < 60.f) st_.hooked = rnd(0, 1) < 0.6f ? IT_GROUPER : IT_PARROTFISH;
                    else if (dDeep < 90.f || depth > 18.f) st_.hooked = rnd(0, 1) < 0.5f ? IT_TUNA : IT_MAHI;
                    else if (st_.onIsland) st_.hooked = rnd(0, 1) < 0.5f ? IT_SNAPPER : IT_MACKEREL;
                    else st_.hooked = rnd(0, 1) < 0.4f ? IT_SNAPPER : (rnd(0, 1) < 0.5f ? IT_MACKEREL : IT_BARRACUDA);
                } else if (st_.fishT <= 0) {
                    st_.fishState = 0;
                    ui::toast("It got away", "Strike as soon as the float dips.", ui::kRed, 2.f);
                }
                break;
            case 3: {
                float pull = (st_.hooked == IT_TUNA || st_.hooked == IT_GROUPER) ? 0.55f : 0.35f;
                st_.tension += (lmbD ? 0.55f : -0.5f) * dt + std::sin(time_ * 3.7f) * pull * dt;
                if (st_.tension > 0.35f && st_.tension < 0.85f) st_.reel += dt * (lmbD ? 0.16f : 0.05f);
                st_.tension = std::max(0.f, st_.tension);
                st_.bobber = glm::mix(st_.bobber, vec3(origin.x, 0, origin.z), dt * 0.05f);
                if (st_.tension >= 1.f) {
                    st_.fishState = 0;
                    p.pouch.remove(bait, 1);
                    ui::toast("Line snapped!", "Ease off when the tension is in the red.", ui::kRed, 3.f);
                } else if (st_.reel >= 1.f) {
                    st_.fishState = 0;
                    p.pouch.remove(bait, 1);
                    float q = rnd(0.7f, 1.5f);
                    giveItem(st_.hooked, 1, q);
                    if (st_.hooked == IT_GROUPER) st_.counters[K_GROUPER]++;
                    if (st_.hooked == IT_TUNA || st_.hooked == IT_MAHI) st_.counters[K_TUNA]++;
                    if (st_.hooked == IT_SNAPPER) st_.counters[K_SNAPPER]++;
                    if (st_.onIsland) st_.counters[K_LAGOON_FISH]++;
                    particles_.splash(origin + p.forward() * 2.f, 0.5f);
                }
                break;
            }
        }
    } else
        st_.fishState = 0;

    // ---------------- spearfishing ----------------
    bool spearShot = input::captured() && input::mousePressed(GLFW_MOUSE_BUTTON_LEFT) && p.aiming && !driving &&
                     ((p.equipped == IT_SPEARGUN && p.underwater()) || (p.equipped == IT_SPEAR && (p.inWater() || p.waterY > p.groundY - 0.2f || world::height(p.pos.x, p.pos.z) < 0.6f)));
    vec3 ao = p.aimOrigin(), ad = glm::normalize(p.aimDir());
    for (auto& s : st_.schools) {
        s.t += dt;
        if (glm::length(s.center - p.pos) > 120.f) continue;
        for (int f = 0; f < s.count; ++f) {
            float ph = s.t * (0.35f + 0.05f * f) + f * 1.7f;
            vec3 fp = s.center + vec3(std::cos(ph) * s.radius * (0.5f + 0.1f * (f % 5)), std::sin(ph * 1.3f + f) * 1.2f, std::sin(ph) * s.radius * (0.5f + 0.1f * (f % 5)));
            fp.y = std::min(fp.y, ocean().heightAt(fp.x, fp.z) - 0.6f);
            fp.y = std::max(fp.y, world::height(fp.x, fp.z) + 0.4f);
            float t = glm::dot(fp - ao, ad);
            if (spearShot && t > 0 && t < (p.equipped == IT_SPEAR ? 7.f : 12.f) && glm::length(ao + ad * t - fp) < 0.55f) {
                spearShot = false;
                s.count--;
                particles_.blood(fp, ad, 14, true);
                if (s.protectedSpecies) {
                    st_.fines += 300;
                    addMoney(-300, "Fine: protected species speared");
                    ui::toast("Protected species!", std::string(item(s.species).name) + " may only be caught by rod. $300 fine.", ui::kRed, 6.f);
                } else {
                    giveItem(s.species, 1, rnd(0.7f, 1.4f));
                    if (s.species == IT_SNAPPER) st_.counters[K_SNAPPER]++;
                    if (s.species == IT_LIONFISH) st_.counters[K_LIONFISH]++;
                    if (s.species == IT_TUNA) st_.counters[K_TUNA]++;
                    if (st_.onIsland) st_.counters[K_LAGOON_FISH]++;
                }
                break;
            }
        }
        if (s.count < 3 && rnd(0, 1) < dt * 0.01f) s.count++;  // schools slowly refill
    }

    // ---------------- sharks ----------------
    for (auto& sh : st_.sharks) {
        sh.timer -= dt;
        sh.tail += dt * (sh.state == 1 ? 9.f : 4.f);
        vec3 toP = p.pos + vec3(0, 0.8f, 0) - sh.pos;
        float dP = glm::length(toP);
        vec3 want;
        float spd = 2.5f;
        if (sh.state == 0) {
            sh.angle += dt * 0.18f;
            want = sh.home + vec3(std::cos(sh.angle) * sh.r, -sh.depth, std::sin(sh.angle) * sh.r);
            if (p.inWater() && dP < 26.f && sh.timer <= 0) sh.state = 1, sh.timer = 6.f;
        } else if (sh.state == 1) {
            want = p.pos + vec3(0, 0.8f, 0);
            spd = 7.5f;
            if (p.equipped == IT_SPEARGUN && p.aiming && dP < 16.f && glm::dot(glm::normalize(-toP), -ad) > 0.93f) {
                sh.state = 2;
                sh.timer = 8.f;
                ui::toast("Shark repelled", "Keep the speargun pointed at them.", ui::kAccent, 3.f);
            }
            if (dP < 1.8f && !sh.dream) {
                p.needs.health -= 28.f;
                p.needs.bleeding = std::min(4.f, p.needs.bleeding + 1.2f);
                fx_.damage = 1.f;
                particles_.blood(sh.pos, toP, 60, true);
                ui::toast("Shark bite!", "Get out of the water and bandage up.", ui::kRed, 4.f);
                sh.state = 2;
                sh.timer = 10.f;
            }
            if (!p.inWater() || sh.timer <= 0) sh.state = 2, sh.timer = 6.f;
        } else {
            want = sh.pos - toP * 2.f;
            want.y = std::min(want.y, sh.home.y - 2.f);
            spd = 6.f;
            if (sh.timer <= 0) sh.state = 0, sh.timer = rnd(8.f, 16.f);
        }
        vec3 d = want - sh.pos;
        if (glm::length(d) > 0.1f) sh.vel += (glm::normalize(d) * spd - sh.vel) * (1.f - std::exp(-2.f * dt));
        sh.pos += sh.vel * dt;
        float top = ocean().heightAt(sh.pos.x, sh.pos.z) - 0.8f;
        sh.pos.y = std::clamp(sh.pos.y, world::height(sh.pos.x, sh.pos.z) + 0.8f, top);
    }

    // ---------------- fires ----------------
    float nearFire = 1e9f;
    for (size_t k = 0; k < st_.fires.size(); ++k) {
        Fire& f = st_.fires[k];
        f.fuel -= dt * timeScale_ / (60.f * 6.f) * (env_.rain > 0.3f && !st_.shelter ? 2.f : 1.f);
        float d = glm::length(f.pos - p.pos);
        nearFire = std::min(nearFire, d);
        if (f.fuel > 0) {
            if (d < 150.f) particles_.fire(f.pos, 0.8f, dt);
            if (f.cooking) {
                f.cookT += dt;
                if (f.cookT > kCookBurn && f.cooking != IT_BURNT) f.cooking = IT_BURNT;
            }
        }
        if (d > 3.f) continue;
        size_t fi = k;
        if (f.fuel <= 0.05f) {
            bool can = p.pouch.has(IT_STICK, 2) && (p.pouch.has(IT_FIRESTARTER) || p.pouch.has(IT_FLINT));
            interact({f.pos + vec3(0, 0.5f, 0), 2.5f, can ? "Light the fire (2 sticks)" : "Need 2 sticks and a fire starter or flint", [this, fi] {
                          player_.pouch.remove(IT_STICK, 2);
                          st_.fires[fi].fuel = 1.f;
                      }, can});
            continue;
        }
        if (p.pouch.has(IT_STICK) && f.fuel < 0.7f)
            interact({f.pos + vec3(0, 0.4f, 0.6f), 2.6f, "Add a stick to the fire", [this, fi] {
                          player_.pouch.remove(IT_STICK, 1);
                          st_.fires[fi].fuel = std::min(1.f, st_.fires[fi].fuel + 0.35f);
                      }});
        if (f.cooking) {
            bool done = f.cookT > kCookDone;
            std::string what = item(f.cooking == IT_BURNT ? IT_BURNT : cookedOf(f.cooking)).name;
            if (cookOpen_ == -2) ui::progress(f.cooking == IT_BURNT ? "Burnt! Take it off" : done ? what + " is ready - take it off before it burns!" : "Cooking " + std::string(item(f.cooking).name) + "...",
                         std::min(1.f, f.cookT / kCookBurn));
            Interaction i{f.pos + vec3(0, 0.6f, 0), 2.6f, done ? "Take off the " + what : "Check the cooking", nullptr, true};
            i.act = [this, fi] { cookOpen_ = (int)fi; };
            interact(i);
        } else {
            bool any = false;
            for (auto& s : p.pouch.s) any |= rawFood(s.id);
            interact({f.pos + vec3(0, 0.6f, 0), 2.6f, any ? "Cook food" : "Cook food (you have nothing raw)", [this, fi] { cookOpen_ = (int)fi; }, any});
        }
    }
    // home stove also cooks raw meat/fish (day 4)
    if (glm::length(structures::anchor("stove") - p.pos) < 2.5f) {
        bool any = false;
        for (auto& s : p.pouch.s) any |= rawFood(s.id);
        if (any) interact({structures::anchor("stove") + vec3(0, 1.f, 0.2f), 2.f, "Cook meat / fish on the stove", [this] { cookOpen_ = -1; }});
    }
    // ---------------- island body temperature ----------------
    if (st_.onIsland) {
        bool sheltered = st_.shelter && glm::length(st_.shelterPos - p.pos) < 3.5f;
        float target = 37.f;
        if (env_.rain > 0.2f && !sheltered) target -= 2.6f * env_.rain;
        if (p.needs.wet > 0.5f) target -= 1.2f;
        if (env_.hours < 5.f || env_.hours > 21.f) target -= 0.8f;
        if (nearFire < 4.f) target = std::max(target, 37.4f);
        p.needs.temp += (target - p.needs.temp) * (1.f - std::exp(-dt / 60.f));
        if (p.needs.temp < 35.2f) p.needs.health -= dt * 0.15f;
        if (nearFire < 4.f) p.needs.wet = std::max(0.f, p.needs.wet - dt / 40.f);
        // rain collector fills
        if (st_.rainCollector) {
            st_.rainWater = std::min(3.f, st_.rainWater + env_.rain * dt * timeScale_ / 60.f);
            if (glm::length(st_.shelterPos + vec3(3.f, 0, 1.f) - p.pos) < 2.5f && st_.rainWater >= 1.f)
                interact({st_.shelterPos + vec3(3.f, 1.f, 1.f), 2.f, "Collect rainwater", [this] {
                              st_.rainWater -= 1.f;
                              giveItem(IT_RAINWATER, 1);
                          }});
        }
        // shelter: sleep + chest
        if (st_.shelter && glm::length(st_.shelterPos - p.pos) < 3.f) {
            bool night = env_.hours >= 19.f || env_.hours < 5.f;
            interact({st_.shelterPos + vec3(0, 0.6f, 0), 2.6f, night ? "Sleep in the shelter" : "Rest in the shelter (2 h)", [this, night] {
                          sleepUntil(night ? 7.f : std::fmod(env_.hours + 2.f, 24.f), night);
                      }});
        }
        if (glm::length(st_.stashPos - p.pos) < 3.f)
            interact({st_.stashPos + vec3(0, 0.6f, 0), 2.5f, "Open the beach stash", [this] {
                          for (int k = 0; k < (int)containers_.size(); ++k)
                              if (containers_[k].name == "Beach Stash") openContainer_ = k;
                      }});
        for (int k = 0; k < (int)containers_.size(); ++k)
            if (containers_[k].name == "Plane Wreck" && glm::length(containers_[k].pos - p.pos) < 4.f && !veh::isDriving())
                interact({containers_[k].pos + vec3(0, 1.f, 0), 3.5f, "Search the plane wreck", [this, k] { openContainer_ = k; }});
        // gathering: palms drop coconuts
    }
    {  // the wreck smoulders for the first island day
        veh::Vehicle& w = veh::get(veh::Plane);
        if (st_.onIsland && w.crashed && st_.chapter == 7 && rnd(0, 1) < dt * 3.f) particles_.smoke(w.pos + w.flatFwd() * 2.6f + vec3(0, 1.4f, 0), 0.6f, 2, vec3(0.25f));
    }
    // ---------------- crafting key ----------------
    if (controls && input::pressed(GLFW_KEY_C) && !driving) {
        if (st_.onIsland || st_.notebook) st_.craftOpen = !st_.craftOpen;
        else ui::toast("Crafting", "You'll learn to craft on the island (uncle's notebook).", ui::kAccent, 2.f);
    }

    // ---------------- companions ----------------
    auto npcTick = [&](Npc& n) {
        if (!n.present || !n.ch.loaded()) return;
        vec3 pf = p.forward(); pf.y = 0; if (glm::length(pf) < 0.01f) pf = vec3(0, 0, 1); pf = glm::normalize(pf);
        vec3 to = (n.follow && !n.lying ? p.pos + vec3(-pf.z, 0, pf.x) * 1.7f + pf * 0.6f : p.pos) - n.pos;
        to.y = 0;
        float d = glm::length(to);
        float want = 0;
        if (n.follow && !n.lying) {
            if (d > 3.f) want = d > 8.f ? 4.5f : 1.6f;
            if (d > 60.f) n.pos = p.pos - p.forward() * 2.f;
            if (driving) {  // ride along
                n.pos = p.pos;
            }
        }
        if (d > 0.5f && (want > 0 || d < 6.f)) {
            float ty = std::atan2(to.x, to.z);
            float dy = ty - n.yaw;
            while (dy > PI) dy -= 2 * PI;
            while (dy < -PI) dy += 2 * PI;
            n.yaw += dy * (1.f - std::exp(-5.f * dt));
        }
        n.speed += (want - n.speed) * (1.f - std::exp(-5.f * dt));
        n.pos += vec3(std::sin(n.yaw), 0, std::cos(n.yaw)) * n.speed * dt;
        n.pos.y = std::max(world::height(n.pos.x, n.pos.z), structures::floorHeight(n.pos.x, n.pos.z, n.pos.y + 1.f));
        n.ch.setLocomotion(n.speed);
        if (n.lying) {
            n.ch.play("breathe", 0.3f);
            n.ch.addOverride("pelvis", glm::angleAxis(PI / 2, vec3(1, 0, 0)));  // on the back
        } else
            n.ch.play(n.speed < 0.1f && n.follow && st_.chapter >= 7 && n.name == "Sam" && st_.chapter < 12 ? "injured" : "loco", 0.3f);
        n.ch.update(dt);
    };
    npcTick(st_.sam);
    npcTick(st_.uncle);

    // ---------------- flight-school rings ----------------
    if (veh::driving() == veh::Plane)
        for (auto& r : st_.rings) {
            if (r.passed) continue;
            vec3 pp = veh::get(veh::Plane).pos + vec3(0, 1.5f, 0);
            if (glm::length(pp - r.pos) < 10.f) {
                r.passed = true;
                st_.counters[K_RINGS]++;
                ui::toast("Ring " + std::to_string(st_.counters[K_RINGS]) + "/" + std::to_string(st_.rings.size()), "", ui::kGold, 1.5f);
            }
            break;  // rings in order
        }
    // ---------------- runway logs ----------------
    for (size_t k = 0; k < st_.runwayLogs.size(); ++k) {
        if (glm::length(st_.runwayLogs[k] - p.pos) > 4.f) continue;
        size_t idx = k;
        interact({st_.runwayLogs[k] + vec3(0, 0.6f, 0), 3.5f, "Roll the log off the runway", [this, idx] {
                      st_.runwayLogs.erase(st_.runwayLogs.begin() + idx);
                      st_.counters[K_LOGS_CLEARED]++;
                      player_.body.play(Anim::Pickup, 0.2f);
                  }});
        break;
    }
}

// =============================================================================================
void Game::submitActivities() {
    vec3 cp = cam_.pos;
    reef::submit(list_, cp, time_);
    // prologue: metal detector held in first person, sweeping over the sand
    if (st_.dreamVM) {
        mat4 C = glm::inverse(cam_.view());
        float t = time_;
        float sweep = std::sin(t * 1.35f) * 0.32f;
        float breathe = std::sin(st_.dreamBreath * 2.f * PI) * 0.012f;
        mat4 M = C * glm::translate(mat4(1), vec3(0.32f, -0.42f + breathe, -0.5f)) * glm::rotate(mat4(1), sweep, vec3(0, 1, 0)) *
                 glm::rotate(mat4(1), -0.4f + std::sin(t * 0.9f) * 0.04f, vec3(1, 0, 0));
        DrawItem d;
        d.mesh = props::item(IT_DETECTOR);
        d.model = M;
        d.world = true;
        d.mat.castShadow = false;
        props::drawItem(list_, IT_DETECTOR, M, false);  // the real detector model (assets/models/metal_detector)
    }
    // fish schools: real fish models (assets/models/fish_*, see CREDITS.md), procedural swim wiggle
    struct FishLook { const char* a; const char* b; float scale; };
    auto lookFor = [](int sp) -> FishLook {
        switch (sp) {
        case IT_SNAPPER: return {"fish_tusk", "fish_tusk", 1.4f};
        case IT_GROUPER: return {"fish_trigger", "fish_trigger", 2.3f};
        case IT_MACKEREL: return {"fish_tusk", "fish_trigger", 1.0f};
        case IT_BARRACUDA: return {"fish_tusk", "fish_tusk", 2.4f};
        case IT_PARROTFISH: return {"fish_blueangel", "fish_trigger", 1.4f};
        case IT_TUNA: return {"fish_tusk", "fish_tusk", 3.2f};
        case IT_MAHI: return {"fish_tusk", "fish_tusk", 2.6f};
        case IT_LIONFISH: return {"fish_angel", "fish_angel", 1.2f};
        default: return {"fish_angel", "fish_clown", 1.1f};
        }
    };
    for (auto& s : st_.schools) {
        if (glm::length(s.center - cp) > 90.f) continue;
        FishLook lk = lookFor(s.species);
        const Model* ma = models::get(lk.a);
        const Model* mb = models::get(lk.b);
        for (int f = 0; f < s.count; ++f) {
            float ph = s.t * (0.35f + 0.05f * f) + f * 1.7f;
            float rr = s.radius * (0.5f + 0.1f * (f % 5));
            vec3 fp = s.center + vec3(std::cos(ph) * rr, std::sin(ph * 1.3f + f) * 1.2f, std::sin(ph) * rr);
            fp.y = std::min(fp.y, ocean().heightAt(fp.x, fp.z) - 0.6f);
            fp.y = std::max(fp.y, world::height(fp.x, fp.z) + 0.4f);
            float heading = std::atan2(-std::sin(ph), std::cos(ph));  // tangent of the circle
            float wig = std::sin(s.t * 9.f + f * 2.1f);
            const Model* m = (f & 1) ? mb : ma;
            if (m) {
                float sc = lk.scale * (0.85f + 0.06f * (f % 6));
                mat4 M = glm::translate(mat4(1), fp) * glm::rotate(mat4(1), heading + kFishYaw + wig * 0.12f, vec3(0, 1, 0)) *
                         glm::rotate(mat4(1), std::sin(ph * 1.3f + f) * 0.15f, vec3(1, 0, 0)) * glm::scale(mat4(1), vec3(sc));
                m->submit(list_, M, m->lodFor(glm::length(fp - cp)));
                continue;
            }
            mat4 M = glm::translate(mat4(1), fp) * glm::rotate(mat4(1), heading + wig * 0.15f, vec3(0, 1, 0)) * glm::scale(mat4(1), vec3(1.6f));
            draw(list_, props::item(s.species), M);
        }
    }
    // great white: baked swim / bite pose flipbook (assets/models/shark, see CREDITS.md)
    static std::vector<const Model*> swim, bite;
    static bool loaded = false;
    if (!loaded) {
        loaded = true;
        for (auto& n : models::variants("shark")) {
            const Model* m = models::get(n);
            if (!m) continue;
            if (n.find("swim_") != std::string::npos) swim.push_back(m);
            if (n.find("bite_") != std::string::npos) bite.push_back(m);
        }
    }
    for (auto& sh : st_.sharks) {
        if (glm::length(sh.pos - cp) > 120.f) continue;
        vec3 v = glm::length(sh.vel) > 0.1f ? glm::normalize(sh.vel) : vec3(0, 0, -1);
        float yaw = std::atan2(-v.x, -v.z), pitch = std::asin(std::clamp(v.y, -0.6f, 0.6f));
        if (swim.empty()) {
            mat4 M = glm::translate(mat4(1), sh.pos) * glm::rotate(mat4(1), yaw + std::sin(sh.tail) * 0.12f, vec3(0, 1, 0)) * glm::rotate(mat4(1), pitch, vec3(1, 0, 0));
            draw(list_, g_shark.get(), M);
            continue;
        }
        const Model* m;
        if (sh.bite >= 0 && !bite.empty())
            m = bite[std::min((int)(sh.bite * bite.size()), (int)bite.size() - 1)];
        else {
            float ph = std::fmod(sh.tail / (2.f * PI), 1.f);
            if (ph < 0) ph += 1.f;
            m = swim[std::min((int)(ph * swim.size()), (int)swim.size() - 1)];
        }
        // model: centred at the origin (all poses share one frame), turned so the nose points along -Z
        vec3 sp = sh.pos;
        sp.y = std::max(sp.y, world::height(sp.x, sp.z) + 1.1f * sh.scale);  // never sink into the seabed
        mat4 M = glm::translate(mat4(1), sp) * glm::rotate(mat4(1), yaw + kSharkYaw, vec3(0, 1, 0)) * glm::rotate(mat4(1), pitch, vec3(1, 0, 0)) *
                 glm::scale(mat4(1), vec3(sh.scale));
        m->submit(list_, M, m->lodFor(glm::length(sh.pos - cp)));
    }
    if (st_.fishState > 0) {
        float bob = st_.fishState == 2 ? -0.12f * std::abs(std::sin(time_ * 20.f)) : 0.f;
        vec3 b = st_.bobber;
        b.y = ocean().heightAt(b.x, b.z) + bob;
        draw(list_, g_bobber.get(), glm::translate(mat4(1), b));
    }
    if (st_.sam.present && st_.sam.lying && glm::length(st_.sam.pos - cp) < 60.f) {  // daylight through the waterfall onto Sam in the cave
        list_.lights.push_back({glm::vec4(st_.sam.pos + vec3(0.8f, 2.4f, 1.2f), 10.f), glm::vec4(0.75f, 0.85f, 1.f, 9.f), glm::vec4(0, -1, 0, -2.f)});
        list_.lights.push_back({glm::vec4(st_.sam.pos + vec3(-1.5f, 1.2f, -1.f), 6.f), glm::vec4(1.f, 0.7f, 0.4f, 3.f), glm::vec4(0, -1, 0, -2.f)});
    }
    for (auto& f : st_.fires) {
        if (glm::length(f.pos - cp) > 200.f) continue;
        draw(list_, props::get("campfire"), glm::translate(mat4(1), f.pos));
        if (f.fuel > 0) list_.lights.push_back({glm::vec4(f.pos + vec3(0, 0.8f, 0), 14.f), glm::vec4(1.f, 0.55f, 0.22f, 10.f + std::sin(time_ * 13.f) * 1.5f), glm::vec4(0, -1, 0, -2.f)});
        if (f.cooking) props::drawItem(list_, f.cooking == IT_BURNT ? IT_BURNT : f.cookT > kCookDone ? cookedOf(f.cooking) : f.cooking, glm::translate(mat4(1), f.pos + vec3(0, 0.55f, 0)));
    }
    if (st_.shelter) {
        mat4 M = glm::translate(mat4(1), st_.shelterPos) * glm::rotate(mat4(1), 0.f, vec3(0, 1, 0));
        draw(list_, st_.shelter2 ? g_shelter2.get() : g_shelter.get(), M);
        if (st_.rainCollector) draw(list_, g_collector.get(), glm::translate(mat4(1), st_.shelterPos + vec3(3.f, 0, 1.f)));
        if (st_.smokeRack) draw(list_, g_rack.get(), glm::translate(mat4(1), st_.shelterPos + vec3(-3.f, 0, 1.5f)));
    }
    if (st_.onIsland && st_.stashPos != vec3(0)) draw(list_, props::get("crate"), glm::translate(mat4(1), st_.stashPos));
    for (auto& r : st_.rings) {
        if (r.passed) continue;
        draw(list_, g_ring.get(), glm::translate(mat4(1), r.pos) * glm::rotate(mat4(1), r.yaw, vec3(0, 1, 0)));
        break;
    }
    if (!st_.rings.empty()) {  // show the next one after too, dimmer
        int shown = 0;
        for (auto& r : st_.rings)
            if (!r.passed && shown++ == 1) draw(list_, g_ring.get(), glm::translate(mat4(1), r.pos) * glm::rotate(mat4(1), r.yaw, vec3(0, 1, 0)) * glm::scale(mat4(1), vec3(0.98f)));
    }
    for (auto& l : st_.runwayLogs) draw(list_, g_logBig.get(), glm::translate(mat4(1), l) * glm::rotate(mat4(1), 0.4f, vec3(0, 1, 0)));
    // dive spot flags
    if (!st_.onIsland)
        for (const char* n : {"treasure1", "treasure2", "reefA", "reefB", "deep", "wreck"}) {
            vec3 s = spot(n);
            if (glm::length(vec2(s.x - cp.x, s.z - cp.z)) > 600.f) continue;
            draw(list_, props::get("diveflag"), glm::translate(mat4(1), vec3(s.x, ocean().heightAt(s.x, s.z), s.z)));
        }
    auto npc = [&](const Npc& n) {
        if (!n.present || !n.ch.loaded() || glm::length(n.pos - cp) > 150.f || glm::length(n.pos + vec3(0, 1.2f, 0) - cp) < 1.3f) return;
        if (n.follow && veh::isDriving()) return;
        // lying: the pose tips the body forward about the pelvis (~0.9 m up), so drop it onto the ground
        mat4 M = glm::translate(mat4(1), n.pos + vec3(0, n.lying ? -0.78f : 0.f, 0)) * glm::rotate(mat4(1), n.yaw + (n.lying ? 0.f : PI), vec3(0, 1, 0));  // lying on the back: turned so the head stays where the camera frames it
        n.ch.submit(list_, M);
    };
    npc(st_.sam);
    npc(st_.uncle);
}

// =============================================================================================
namespace {
struct Ware {
    int id, price;
};
std::vector<Ware> catalog(ShopKind k) {
    switch (k) {
        case ShopKind::Grocery: return {{IT_SANDWICH, 8}, {IT_BEANS, 4}, {IT_ENERGYBAR, 3}, {IT_APPLE, 2}, {IT_BANANA, 2}, {IT_WATER, 2}, {IT_SODA, 3}, {IT_COFFEE, 4}, {IT_TRASHBAG, 3}};
        case ShopKind::DiveShop: return {{IT_DETECTOR, 220}, {IT_SCOOP, 45}, {IT_MASKFINS, 80}, {IT_WETSUIT, 140}, {IT_SCUBA, 480}, {IT_SPEARGUN, 260}, {IT_BOLT, 6}, {IT_KNIFE, 45}, {IT_TRASHBAG, 3}, {IT_FLASHLIGHT, 35}};
        case ShopKind::BaitTackle: return {{IT_ROD, 95}, {IT_WORMS, 4}, {IT_SHRIMP, 6}, {IT_SQUID, 8}, {IT_LURE_SPOON, 14}, {IT_LURE_JIG, 18}, {IT_KNIFE, 45}};
        case ShopKind::GunShop: return {{IT_RIFLE, 650}, {IT_AMMO, 3}, {IT_BOW, 160}, {IT_ARROW, 4}, {IT_KNIFE, 45}, {IT_HATCHET, 55}, {IT_FIRESTARTER, 18}, {IT_FLAREGUN, 70}, {IT_CANTEEN, 15}};
        case ShopKind::Hardware: return {{IT_TOOLKIT, 90}, {IT_ROPE, 4}, {IT_TAPE, 6}, {IT_JERRYCAN, 35}, {IT_FLASHLIGHT, 35}, {IT_FIRSTAID, 40}, {IT_BANDAGE, 8}, {IT_HATCHET, 55}};
        case ShopKind::Restaurant: return {{IT_BREAKFAST, 12}, {IT_SANDWICH, 10}, {IT_COFFEE, 4}, {IT_SODA, 3}};
        case ShopKind::GasStation: return {{IT_WATER, 2}, {IT_SODA, 3}, {IT_ENERGYBAR, 3}, {IT_JERRYCAN, 40}, {IT_FUEL, 30}};
        default: return {};
    }
}
bool buys(ShopKind k, int id) {
    switch (k) {
        case ShopKind::PawnShop: return isTreasure(id) || id == IT_TUSK || item(id).cat == ItemCat::Tool;
        case ShopKind::FishMarket: case ShopKind::Restaurant: case ShopKind::Aquarium: return isFish(id);
        case ShopKind::GunShop: return id == IT_HIDE || id == IT_TUSK || id == IT_MEAT;
        default: return false;
    }
}
float sellMult(ShopKind k, int id) {
    if (k == ShopKind::PawnShop) return item(id).cat == ItemCat::Tool ? 0.35f : 0.8f;
    if (k == ShopKind::Restaurant) return id == IT_TUNA || id == IT_GROUPER || id == IT_MAHI ? 1.15f : 0.9f;
    if (k == ShopKind::Aquarium) return id == IT_LIONFISH || id == IT_PARROTFISH ? 1.3f : 0.6f;
    return 1.f;
}
}  // namespace

void Game::drawShop() {
    if (st_.shopOpen < 0) return;
    ShopKind k = (ShopKind)st_.shopOpen;
    const structures::Building* bld = nullptr;
    float bd = 1e9f;
    for (auto& b : structures::buildings())
        if (b.shop == k) {
            float dd = glm::length(b.door - player_.pos);
            if (b.walkIn) dd = std::min(dd, glm::length(b.counter - player_.pos));
            if (dd < bd) bd = dd, bld = &b;
        }
    if (!bld || bd > 7.f) {
        st_.shopOpen = -1;
        return;
    }
    ui::hideCard();
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    float WW = std::min(1240.f, ds.x - 50), HH = std::min(780.f, ds.y - 50);
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(WW, HH));
    ImGui::Begin("##shop", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted(bld->name.c_str());
    ImGui::PopFont();
    ImGui::SameLine(WW - 360);
    ImGui::TextDisabled("Pouch %d/%d  %.1f/%.0f kg", (int)player_.pouch.s.size(), player_.pouch.slots, player_.pouch.weight(), player_.pouch.maxWeight);
    ImGui::SameLine(WW - 150);
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.5f, 1), "%s", ui::money(player_.money).c_str());
    ImGui::PopFont();
    // what the current objective asks for (highlighted)
    std::string want;
    if (st_.step < (int)st_.steps.size()) want = st_.steps[st_.step].objective + " " + st_.steps[st_.step].guideText;
    for (auto& ch : want) ch = (char)std::tolower((unsigned char)ch);
    auto wanted = [&](int id) {
        std::string n = item(id).name;
        for (auto& ch : n) ch = (char)std::tolower((unsigned char)ch);
        return !n.empty() && want.find(n) != std::string::npos;
    };
    ImGui::Separator();
    auto wares = catalog(k);
    float leftW = wares.empty() ? 380.f : WW * 0.6f;
    ImGui::BeginChild("##buy", ImVec2(leftW, -50), ImGuiChildFlags_Borders);
    ImGui::PushFont(ui::font(ui::F_BOLD));
    ImGui::TextUnformatted(wares.empty() ? "Services" : "Buy");
    ImGui::PopFont();
    if (!wares.empty()) {
        ImGui::SameLine();
        ImGui::TextDisabled("   Gold border = needed for your objective. Hover a picture for details.");
    }
    float availW = ImGui::GetContentRegionAvail().x;
    for (size_t i = 0; i < wares.size(); ++i) {
        const Ware& w = wares[i];
        bool afford = player_.money >= w.price;
        int have = player_.pouch.count(w.id);
        int bulk = item(w.id).stack >= 10 ? 10 : 0;
        char l1[48], l2[48] = "", b2[24];
        std::snprintf(l1, sizeof l1, "%s each", ui::money(w.price).c_str());
        if (have) std::snprintf(l2, sizeof l2, "You have %d", have);
        bool need = wanted(w.id);
        if (need && !have) std::snprintf(l2, sizeof l2, "Needed for your objective");
        std::snprintf(b2, sizeof b2, "Buy %d  %s", bulk, ui::money(w.price * bulk).c_str());
        icons::CardBtn b[2] = {{"Buy", afford, true}, {b2, bulk > 0 && player_.money >= w.price * bulk, false}};
        icons::gridNext((int)i, 156.f, availW);
        int r = icons::card((int)i, w.id, 0, item(w.id).name, l1, IM_COL32(255, 210, 110, 255), l2, need && !have ? ui::kGold : IM_COL32(150, 200, 160, 255),
                            b, bulk ? 2 : 1, catColor(item(w.id).cat), need);
        if (r >= 0) {
            int n = r == 1 ? bulk : 1;
            if (player_.pouch.canAdd(w.id, n)) {
                addMoney(-w.price * n, std::string("Bought ") + item(w.id).name);
                player_.pouch.add(w.id, n);
                audio::play(audio::S_CASH, 0.4f, 1.f);
                if (isEdible(w.id)) st_.counters[K_FOOD_BOUGHT] += n;
            } else
                ui::toast("No room", "Your pouch is full. Store things in the truck bed or the garage lockers.", ui::kRed, 3.f);
        }
    }
    // services
    if (k == ShopKind::GasStation) {
        veh::Vehicle& t = veh::get(veh::Truck);
        bool near = glm::length(t.pos - bld->door) < 40.f;
        int cost = (int)((1.f - t.fuel) * 90.f) + 1;
        ImGui::Separator();
        ImGui::Text("Truck fuel: %d%%", (int)(t.fuel * 100));
        if (!near) ImGui::TextDisabled("Park the truck at the pumps to refuel.");
        else if (t.fuel > 0.98f) ImGui::TextDisabled("Truck tank is full.");
        else if (ImGui::Button(("Fill up the truck  " + ui::money(cost)).c_str(), ImVec2(-1, 36)) && player_.money >= cost) {
            addMoney(-cost, "Fuel");
            t.fuel = 1.f;
            veh::get(veh::Boat).fuel = 1.f;
        }
    }
    if (k == ShopKind::FlightSchool) {
        ImGui::Separator();
        ImGui::PushFont(ui::font(ui::F_BOLD));
        ImGui::TextUnformatted("Calder Aircraft Sales");
        ImGui::PopFont();
        if (!st_.planeOwned) {
            ImGui::TextWrapped("Used high-wing four-seater, freshly annualled.  %s", ui::money(st_.planePrice).c_str());
            bool afford = player_.money >= st_.planePrice;
            if (!afford) ImGui::BeginDisabled();
            if (ImGui::Button("Buy the plane", ImVec2(-1, 36))) {
                addMoney(-st_.planePrice, "Aircraft purchase");
                st_.planeOwned = true;
                veh::get(veh::Plane).present = true;
                ui::toast("You own a plane!", "It's waiting on the apron by the hangar.", ui::kGold, 5.f);
            }
            if (!afford) ImGui::EndDisabled();
            if (!afford) ImGui::TextColored(ImVec4(1, 0.5f, 0.4f, 1), "You need %s more.", ui::money(st_.planePrice - player_.money).c_str());
        } else if (!st_.license)
            ImGui::TextWrapped("Lessons: pass the takeoff, ring course and landing checks to get your licence. Board your plane to start.");
        else
            ImGui::TextColored(ImVec4(0.4f, 0.9f, 0.5f, 1), "Licensed pilot.");
    }
    ImGui::EndChild();
    ImGui::SameLine();
    ImGui::BeginChild("##sell", ImVec2(0, -50), ImGuiChildFlags_Borders);
    ImGui::PushFont(ui::font(ui::F_BOLD));
    ImGui::TextUnformatted("Sell");
    ImGui::PopFont();
    for (auto& o : st_.orders)
        if (o.buyer == (int)k && o.got < o.need)
            ImGui::TextColored(ImVec4(0.4f, 0.85f, 1, 1), "Order: %d x %s  (%d/%d)  %s each", o.need, item(o.fish).name, o.got, o.need, ui::money(o.pricePer).c_str());
    int sellSlot = -1, sellAll = -1, shown = 0;
    float sellW = ImGui::GetContentRegionAvail().x;
    auto priceOf = [&](const Stack& s) {
        int price = (int)(item(s.id).value * sellMult(k, s.id) * (isFish(s.id) ? s.q : 1.f));
        for (auto& o : st_.orders)
            if (o.buyer == (int)k && o.fish == s.id && o.got < o.need) price = std::max(price, o.pricePer);
        return price;
    };
    for (int i = 0; i < (int)player_.pouch.s.size(); ++i) {
        const Stack& s = player_.pouch.s[i];
        if (!buys(k, s.id)) continue;
        char l1[48];
        std::snprintf(l1, sizeof l1, "Pays %s each", ui::money(priceOf(s)).c_str());
        icons::CardBtn b[2] = {{"Sell", true, true}, {"Sell all", s.count > 1, false}};
        icons::gridNext(shown, 150.f, sellW);
        int r = icons::card(1000 + i, s.id, s.count, item(s.id).name, l1, IM_COL32(140, 225, 150, 255), "", 0, b, s.count > 1 ? 2 : 1,
                            catColor(item(s.id).cat), false, 150.f);
        if (r == 0) sellSlot = i;
        if (r == 1) sellAll = i;
        ++shown;
    }
    if (!shown)
        ImGui::TextDisabled(k == ShopKind::PawnShop ? "Bring treasure, relics or old gear."
                            : (k == ShopKind::FishMarket || k == ShopKind::Restaurant || k == ShopKind::Aquarium) ? "Bring fish."
                            : k == ShopKind::GunShop ? "We buy hides, tusks and game meat."
                                                     : "Nothing to sell here.");
    int slot = sellSlot >= 0 ? sellSlot : sellAll;
    if (slot >= 0) {
        Stack s = player_.pouch.s[slot];
        int n = sellAll >= 0 ? s.count : 1, total = 0;
        for (int u = 0; u < n; ++u) {
            Stack one = s;
            int price = priceOf(one);
            for (auto& o : st_.orders)
                if (o.buyer == (int)k && o.fish == s.id && o.got < o.need) {
                    o.got++;
                    if (o.got == o.need) ui::toast("Order complete", item(o.fish).name, ui::kGreen, 3.f);
                    break;
                }
            total += price;
            if (isTreasure(s.id)) st_.counters[K_TREASURE_SOLD]++;
            if (isFish(s.id)) st_.counters[K_FISH_SOLD]++;
        }
        player_.pouch.removeAt(slot, n);
        if (s.id == player_.equipped && !player_.pouch.has(s.id)) player_.equipped = IT_NONE;
        addMoney(total, std::string("Sold ") + item(s.id).name + (n > 1 ? " x" + std::to_string(n) : ""));
        audio::play(audio::S_CASH, 0.5f, 1.f);
    }
    ImGui::EndChild();
    if (ImGui::Button("Leave (Esc)", ImVec2(180, 34)) || input::pressed(GLFW_KEY_ESCAPE)) st_.shopOpen = -1;
    ImGui::End();
}

void Game::drawCrafting() {
    if (!st_.craftOpen) return;
    ui::hideCard();
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.44f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(900, std::min(720.f, ds.y * 0.78f)));
    ImGui::Begin("##craft", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted("Uncle Ray's Notebook - Crafting");
    ImGui::PopFont();
    ImGui::TextDisabled("Gather sticks, stones, fronds, fiber, flint, logs and bamboo around the island. C / Esc to close.");
    ImGui::Separator();
    bool fireNear = false;
    for (auto& f : st_.fires)
        if (f.fuel > 0.05f && glm::length(f.pos - player_.pos) < 4.f) fireNear = true;
    ImGui::BeginChild("##rec", ImVec2(0, -40));
    const auto& R = recipes();
    for (size_t i = 0; i < R.size(); ++i) {
        const Recipe& r = R[i];
        ImGui::PushID((int)i);
        bool ok = true;
        std::string need;
        for (auto& [id, n] : r.need) {
            int have = player_.pouch.count(id);
            if (have < n) ok = false;
            need += std::string(item(id).name) + " " + std::to_string(have) + "/" + std::to_string(n) + "   ";
        }
        if (r.fire && !fireNear) ok = false;
        if (r.place == 2 && st_.shelter) ok = false;
        if (r.place == 5 && (!st_.shelter || st_.shelter2)) ok = false;
        if (r.place == 4 && veh::get(veh::Raft).present) ok = false;
        if (r.out == IT_TUBING && player_.pouch.count(IT_TUBING) == 0) ok = false;
        ImGui::PushFont(ui::font(ui::F_BOLD));
        ImGui::TextColored(ok ? ImVec4(1, 1, 1, 1) : ImVec4(0.6f, 0.6f, 0.6f, 1), "%s", r.name);
        ImGui::PopFont();
        ImGui::SameLine(260);
        ImGui::TextDisabled("%s%s", need.c_str(), r.fire ? "(at a fire)" : "");
        ImGui::SameLine(ImGui::GetWindowWidth() - 120);
        if (!ok) ImGui::BeginDisabled();
        if (ImGui::Button("Craft", ImVec2(100, 0))) {
            for (auto& [id, n] : r.need) player_.pouch.remove(id, n);
            vec3 front = player_.pos + player_.forward() * 2.2f;
            front.y = world::height(front.x, front.z);
            switch (r.place) {
                case 0:
                    if (r.out == IT_TUBING) st_.repaired[1] = st_.repaired[1];  // patched line keeps the tubing item
                    giveItem(r.out, r.outN);
                    break;
                case 1: st_.fires.push_back({front, 0.f}); ui::hint("Light it: stand by the fire pit and press E (needs 2 sticks + fire starter or flint)."); break;
                case 2:
                    st_.shelter = true;
                    st_.shelterPos = vec3(front.x, front.y, front.z);
                    break;
                case 3: st_.rainCollector = true; break;
                case 4: {
                    vec3 w = player_.pos;
                    for (int k = 0; k < 40; ++k) {
                        vec3 c = player_.pos + player_.forward() * (2.f + k * 1.5f);
                        if (world::height(c.x, c.z) < -0.8f) {
                            w = c;
                            break;
                        }
                    }
                    veh::place(veh::Raft, vec3(w.x, 0, w.z), player_.yaw);
                    ui::toast("Raft built", "Push it into the water and board it with E.", ui::kGreen, 4.f);
                    break;
                }
                case 5: {
                    st_.shelter2 = true;
                    containers_.push_back({"Shelter Chest", st_.shelterPos + vec3(1.2f, 0, 1.f), Inventory{"Shelter Chest", 20, 150.f}});
                    break;
                }
                case 6: st_.smokeRack = true; break;
            }
            ui::toast("Crafted", r.name, ui::kGreen, 2.5f);
        }
        if (!ok) ImGui::EndDisabled();
        ImGui::PopID();
    }
    ImGui::EndChild();
    if (ImGui::Button("Close", ImVec2(160, 0)) || input::pressed(GLFW_KEY_ESCAPE)) st_.craftOpen = false;
    ImGui::End();
}

void Game::drawActivityHUD() {
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float s = ui::scale();
    if (player_.equipped == IT_DETECTOR) {
        // signal meter + "beep" pulse
        ImVec2 c(ds.x * 0.5f, ds.y - 150 * s);
        float sig = st_.detectSignal;
        st_.beepT += ImGui::GetIO().DeltaTime * (sig > 0 ? 1.5f + sig * 12.f : 0.f);
        bool beep = sig > 0 && std::fmod(st_.beepT, 1.f) < 0.15f;
        static bool wasBeep = false;
        if (beep && !wasBeep) audio::play(audio::S_BEEP, 0.25f + sig * 0.25f, 0.85f + sig * 0.4f);
        wasBeep = beep;
        ui::panel(dl, ImVec2(c.x - 160 * s, c.y - 26 * s), ImVec2(c.x + 160 * s, c.y + 26 * s), 0.85f);
        for (int k = 0; k < 20; ++k) {
            bool on = sig * 20.f > k;
            ImU32 col = k < 10 ? ui::kGreen : (k < 16 ? ui::kGold : ui::kRed);
            dl->AddRectFilled(ImVec2(c.x - 140 * s + k * 12 * s, c.y - 10 * s), ImVec2(c.x - 132 * s + k * 12 * s, c.y + 10 * s), on ? col : IM_COL32(60, 60, 60, 160), 2);
        }
        if (beep) dl->AddCircleFilled(ImVec2(c.x + 140 * s, c.y), 7 * s, ui::kGold);
        ui::textCentered(dl, ui::font(ui::F_LABEL), 13 * s, ImVec2(c.x, c.y - 38 * s), IM_COL32(220, 230, 240, 220), sig > 0.9f ? "DIG HERE  [E]" : (sig > 0 ? "SIGNAL - GETTING WARMER" : "METAL DETECTOR - NO SIGNAL HERE"));
    }
    if (st_.fishState == 3) {
        ImVec2 c(ds.x * 0.5f + 220 * s, ds.y * 0.5f);
        float h = 220 * s;
        ui::panel(dl, ImVec2(c.x - 20 * s, c.y - h * 0.5f - 10 * s), ImVec2(c.x + 60 * s, c.y + h * 0.5f + 10 * s), 0.85f);
        dl->AddRectFilled(ImVec2(c.x - 8 * s, c.y + h * 0.5f - h * 0.85f), ImVec2(c.x + 8 * s, c.y + h * 0.5f - h * 0.35f), IM_COL32(60, 180, 90, 120));
        float ty = c.y + h * 0.5f - h * std::min(1.f, st_.tension);
        dl->AddRectFilled(ImVec2(c.x - 12 * s, ty - 3 * s), ImVec2(c.x + 12 * s, ty + 3 * s), st_.tension > 0.85f ? ui::kRed : IM_COL32(255, 255, 255, 255));
        dl->AddRectFilled(ImVec2(c.x + 28 * s, c.y + h * 0.5f - h * st_.reel), ImVec2(c.x + 44 * s, c.y + h * 0.5f), ui::kAccent);
        ui::textCentered(dl, ui::font(ui::F_LABEL), 13 * s, ImVec2(c.x + 20 * s, c.y + h * 0.5f + 26 * s), IM_COL32(230, 230, 230, 230), "HOLD LMB TO REEL");
    } else if (st_.fishState == 1)
        ui::textCentered(dl, ui::font(ui::F_LABEL), 15 * s, ImVec2(ds.x * 0.5f, ds.y * 0.62f), IM_COL32(230, 230, 230, 200), "Waiting for a bite...");
}

// Cooking window: pick what to cook (stove: instant, campfire: timed with a raw / cooked / burnt bar).
void Game::drawCooking() {
    if (cookOpen_ == -2) return;
    bool stove = cookOpen_ == -1;
    Fire* fire = (!stove && cookOpen_ < (int)st_.fires.size()) ? &st_.fires[cookOpen_] : nullptr;
    vec3 at = stove ? structures::anchor("stove") : fire ? fire->pos : player_.pos;
    if ((!stove && !fire) || glm::length(at - player_.pos) > 4.f) {
        cookOpen_ = -2;
        return;
    }
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(std::min(900.f, ds.x - 60), std::min(600.f, ds.y - 60)));
    ImGui::Begin("##cook", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted(stove ? "Kitchen stove" : "Campfire");
    ImGui::PopFont();
    ImGui::PushFont(ui::font(ui::F_SMALL));
    ImGui::TextColored(ImVec4(0.75f, 0.85f, 0.95f, 1), "%s",
                       stove ? "Raw meat, fish and crab can make you sick. Cook them here, then eat them from your inventory (I)."
                             : "Put one thing on the fire at a time. Take it off while the bar is in the green zone - leave it too long and it burns.");
    ImGui::PopFont();
    ImGui::Spacing();
    if (fire && fire->cooking) {
        // progress bar with raw / cooked / burnt zones
        float t = std::min(1.f, fire->cookT / kCookBurn), done = kCookDone / kCookBurn;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float W = ImGui::GetContentRegionAvail().x, H = 26;
        icons::image(fire->cooking == IT_BURNT ? IT_BURNT : fire->cookT > kCookDone ? cookedOf(fire->cooking) : fire->cooking, 96);
        ImGui::SameLine();
        ImGui::BeginGroup();
        ImGui::PushFont(ui::font(ui::F_BOLD));
        ImGui::TextUnformatted(fire->cooking == IT_BURNT ? "Burnt to a crisp" : fire->cookT > kCookDone ? "Cooked - take it off now!" : "Cooking...");
        ImGui::PopFont();
        p = ImGui::GetCursorScreenPos();
        W = ImGui::GetContentRegionAvail().x;
        dl->AddRectFilled(p, ImVec2(p.x + W * done, p.y + H), IM_COL32(150, 110, 90, 255), 6, ImDrawFlags_RoundCornersLeft);
        dl->AddRectFilled(ImVec2(p.x + W * done, p.y), ImVec2(p.x + W * 0.85f, p.y + H), IM_COL32(70, 170, 90, 255));
        dl->AddRectFilled(ImVec2(p.x + W * 0.85f, p.y), ImVec2(p.x + W, p.y + H), IM_COL32(190, 60, 45, 255), 6, ImDrawFlags_RoundCornersRight);
        dl->AddText(ImVec2(p.x + 8, p.y + 5), IM_COL32(255, 255, 255, 230), "RAW");
        dl->AddText(ImVec2(p.x + W * done + 8, p.y + 5), IM_COL32(255, 255, 255, 230), "COOKED");
        dl->AddText(ImVec2(p.x + W * 0.85f + 8, p.y + 5), IM_COL32(255, 255, 255, 230), "BURNT");
        float x = p.x + W * t;
        dl->AddTriangleFilled(ImVec2(x - 7, p.y - 9), ImVec2(x + 7, p.y - 9), ImVec2(x, p.y + 2), IM_COL32(255, 255, 255, 255));
        dl->AddLine(ImVec2(x, p.y), ImVec2(x, p.y + H), IM_COL32(255, 255, 255, 255), 3.f);
        ImGui::Dummy(ImVec2(W, H + 10));
        bool ready = fire->cookT > kCookDone;
        if (!ready) ImGui::BeginDisabled();
        if (ImGui::Button(ready ? "Take it off the fire" : "Not ready yet...", ImVec2(260, 36))) {
            int out = fire->cooking == IT_BURNT ? IT_BURNT : cookedOf(fire->cooking);
            giveItem(out, 1);
            if (out == IT_BURNT) ui::toast("Burnt!", "Take food off sooner next time.", ui::kRed, 3.f);
            else st_.counters[K_COOKED]++;
            fire->cooking = 0;
        }
        if (!ready) ImGui::EndDisabled();
        ImGui::EndGroup();
        ImGui::Separator();
    }
    ImGui::PushFont(ui::font(ui::F_BOLD));
    ImGui::TextUnformatted("Raw food in your pouch");
    ImGui::PopFont();
    ImGui::BeginChild("##raw", ImVec2(0, -50));
    float availW = ImGui::GetContentRegionAvail().x;
    int shown = 0, cookSlot = -1, cookAll = -1;
    for (int k = 0; k < (int)player_.pouch.s.size(); ++k) {
        const Stack& s = player_.pouch.s[k];
        if (!rawFood(s.id)) continue;
        int out = cookedOf(s.id);
        char l1[64];
        std::snprintf(l1, sizeof l1, "Becomes: %s", item(out).name);
        char l2[64];
        std::snprintf(l2, sizeof l2, "+%d food once cooked", (int)item(out).hunger);
        bool busy = fire && fire->cooking;
        icons::CardBtn b[2] = {{stove ? "Cook" : "Put on the fire", !busy, true}, {"Cook all", stove && s.count > 1, false}};
        icons::gridNext(shown, 156.f, availW);
        int r = icons::card(k, s.id, s.count, item(s.id).name, l1, IM_COL32(140, 225, 150, 255), l2, IM_COL32(170, 185, 200, 255), b, stove ? 2 : 1,
                            catColor(item(s.id).cat));
        if (r == 0) cookSlot = k;
        if (r == 1) cookAll = k;
        ++shown;
    }
    if (!shown) ImGui::TextDisabled("Nothing raw to cook. Catch fish, crabs or hunt for meat.");
    ImGui::EndChild();
    int slot = cookSlot >= 0 ? cookSlot : cookAll;
    if (slot >= 0) {
        Stack s = player_.pouch.s[slot];
        if (stove) {
            int n = cookAll >= 0 ? s.count : 1;
            player_.pouch.removeAt(slot, n);
            particles_.smoke(structures::anchor("stove") + vec3(0, 1.1f, 0), 0.4f, 12, vec3(0.8f));
            audio::play(audio::S_DIG, 0.25f, 1.6f);
            giveItem(cookedOf(s.id), n);
            st_.counters[K_COOKED] += n;
        } else if (fire) {
            player_.pouch.removeAt(slot, 1);
            fire->cooking = s.id;
            fire->cookT = 0;
        }
    }
    if (ImGui::Button("Close (Esc)", ImVec2(180, 34))) cookOpen_ = -2;
    ImGui::End();
}
