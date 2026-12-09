// The story: prologue dream, hometown days 1-6 (teaching chapters), the storm crash, island days 1-6
// and the flight home. Each chapter is a list of quest steps (objective, waypoint, completion check,
// optional fallback interaction). F9 skips the current step; chapter select starts any chapter with
// the inventory/world state it expects.
#include "game/critters.h"
#include "core/audio.h"
#include "game/story.h"

#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include "core/input.h"
#include "core/log.h"
#include "game/game.h"
#include "game/wildlife.h"
#include "ui/ui.h"
#include "vehicles/vehicles.h"
#include "world/ocean.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::vec2;
using glm::vec3;
using quest::Step;
using structures::ShopKind;

namespace story {
static const char* kNames[] = {"Prologue: The Dream", "Day 1: Treasure", "Day 2: Fish", "Day 3: The Wreck", "Day 4: The Hunt",
                               "Day 5: Wings",        "Day 6: Departure", "Island 1: Washed Up", "Island 2: Food",
                               "Island 3: The Interior", "Island 4: Salvage", "Island 5: Found", "Island 6: Repair",
                               "Epilogue: Home"};
static const char* kSubs[] = {"Something in the deep", "Learn to detect, dig and dive", "Spearguns, rods and sharks",
                              "A wreck full of relics", "Track, shoot, skin, cook", "Buy a plane, earn your licence",
                              "Pack up. Pick up Sam. Fly.", "Alone on the beach", "Crabs, fish, fire, water",
                              "Clues in the jungle", "Raft, wreck, cave", "Behind the waterfall", "Fix the plane",
                              "The long way home"};
int chapterCount() { return (int)(sizeof(kNames) / sizeof(kNames[0])); }
const char* chapterName(int i) { return (i >= 0 && i < chapterCount()) ? kNames[i] : ""; }
const char* chapterSubtitle(int i) { return (i >= 0 && i < chapterCount()) ? kSubs[i] : ""; }
}  // namespace story

// ---------------------------------------------------------------- quest targets
namespace quest {
vec3 Target::resolve() const {
    switch (kind) {
        case Point: return p + off;
        case Poi: return world::poi(name) + off;
        case Anchor: return structures::anchor(name) + off;
        case Shop: {
            const structures::Building* b = structures::findShop((structures::ShopKind)shop);
            return (b ? b->door : p) + off;
        }
        case Dyn: return fn ? fn() + off : p;
        default: return p;
    }
}
Target none() { return Target{}; }
Target at(const vec3& p) {
    Target t;
    t.kind = Target::Point;
    t.p = p;
    return t;
}
Target poi(const std::string& n, const vec3& fb, const vec3& off) {
    Target t;
    t.kind = Target::Poi;
    t.name = n;
    t.p = fb;
    t.off = off;
    return t;
}
Target anchor(const std::string& n, const vec3& off) {
    Target t;
    t.kind = Target::Anchor;
    t.name = n;
    t.off = off;
    return t;
}
Target shop(int k, const vec3& fb) {
    Target t;
    t.kind = Target::Shop;
    t.shop = k;
    t.p = fb;
    return t;
}
Target dyn(std::function<vec3()> fn) {
    Target t;
    t.kind = Target::Dyn;
    t.fn = std::move(fn);
    return t;
}
bool poiExists(const std::string&) { return true; }
}  // namespace quest

namespace {
constexpr float PI = 3.14159265f;
Step S(const std::string& id, const std::string& obj) {
    Step s;
    s.id = id;
    s.objective = obj;
    return s;
}
quest::Target shopT(ShopKind k) { return quest::shop((int)k); }
vec3 sandNear(vec3 c);
// The stretch of beach for the Day 1 shoreline search: right beside the marina, west of the basin.
vec3 shoreCenter() {
    float x = 515.f, z = world::coastZ(x) - 10.f;
    return vec3(x, world::height(x, z), z);
}
// Nearest open sand to `c` (beach, not road, slab or water): metal detecting happens on sand.
vec3 sandNear(vec3 c) {
    vec3 best = c;
    float bd = 1e9f;
    for (float dz = -80.f; dz <= 80.f; dz += 4.f)
        for (float dx = -80.f; dx <= 80.f; dx += 4.f) {
            float x = c.x + dx, z = c.z + dz, h = world::height(x, z);
            if (h < 0.6f || world::biome(x, z, h).x < 0.7f || world::roadDistance(x, z) < 12.f) continue;
            if (structures::floorHeight(x, z, h + 1.f) > h + 0.2f) continue;
            float d = dx * dx + dz * dz;
            if (d < bd) bd = d, best = vec3(x, h, z);
        }
    return best;
}
int edibleCount(const Inventory& inv) {
    int n = 0;
    for (auto& s : inv.s)
        if (isEdible(s.id) && item(s.id).cat == ItemCat::Food) n += s.count;
    return n;
}
int drinkCount(const Inventory& inv) {
    int n = 0;
    for (auto& s : inv.s)
        if (isEdible(s.id) && item(s.id).cat == ItemCat::Drink) n += s.count;
    return n;
}
}  // namespace

// =============================================================================================
void Game::startChapter(int c) {
    mode_ = Mode::Play;
    player_ = Player();
    player_.init(creatorLook_);
    worldItems_.clear();
    containers_.clear();
    initGameplay();
    veh::init();
    wildlife::clear();
    critters::clear();
    Character samCh = std::move(st_.sam.ch), uncleCh = std::move(st_.uncle.ch);
    st_ = StoryState();
    st_.sam.ch = std::move(samCh);
    st_.uncle.ch = std::move(uncleCh);
    initActivities();
    paused_ = inventoryOpen_ = false;
    openContainer_ = -1;
    phone_.open = false;
    phone_.signal = true;
    garageOpen_ = garageTarget_ = 0;
    env_.rain = env_.storm = 0;
    env_.cloudCover = 0.2f;
    env_.lightning = 0;
    env_.windStrength = 0.4f;
    fx_ = ScreenFx();
    cam_.fov = 1.134f;
    sleepTarget_ = -1;
    wakeTimer_ = 0;
    breakfastDay_ = 0;
    player_.money = 0;
    chapterSetup(c);
    setChapter(c);
}

void Game::homeMorning(int day) {
    day_ = day;
    env_.hours = 7.0f;
    player_.teleport(structures::anchor("bed") - vec3(0, 0.98f, 0), 0.f);
    player_.state = PState::Sleep;
    wakeTimer_ = 5.f;
    fx_.fade = 1.f;
}

// Inventory/world a chapter expects when started from chapter select (cumulative).
void Game::chapterSetup(int c) {
    Inventory& P = player_.pouch;
    if (!P.has(IT_PHONE)) P.add(IT_PHONE);
    if (c >= 1 && c <= 6) homeMorning(c);
    if (c >= 2 && c <= 6) {
        P.add(IT_DETECTOR);
        P.add(IT_SCOOP);
        P.add(IT_TRASHBAG);
        player_.money = 900 + (c - 2) * 2500;
        veh::get(veh::Trailer).hitched = true;
        garageOpen_ = garageTarget_ = 1.f;
    }
    if (c >= 3 && c <= 6) {
        P.add(IT_ROD);
        P.add(IT_WORMS, 10);
        P.add(IT_SPEARGUN);
        P.add(IT_MASKFINS);
    }
    if (c >= 5 && c <= 6) {
        P.add(IT_RIFLE);
        P.add(IT_AMMO, 10);
        player_.money = std::max(player_.money, st_.planePrice + 600);
    }
    if (c == 6) {
        st_.planeOwned = st_.license = true;
        veh::get(veh::Plane).present = true;
        player_.money = 1500;
    }
    if (c >= 7 && c <= 12) setupIsland(c);
    if (c == 13) {
        st_.planeOwned = st_.license = true;
        st_.sam.present = true;
        st_.sam.follow = true;
        day_ = 14;
    }
}

void Game::setupIsland(int c) {
    st_.onIsland = true;
    phone_.signal = false;
    day_ = 7 + (c - 7);
    env_.hours = 9.f;
    vec3 crash = world::poi("crash_site");
    veh::place(veh::Plane, crash + vec3(10, 0, 6), 2.4f);
    veh::Vehicle& pl = veh::get(veh::Plane);
    pl.crashed = true;
    pl.damage = 1.f;
    pl.roll = 0.22f;
    pl.pitch = -0.14f;
    pl.pos.y -= 0.45f;
    pl.prop = 0.7f;
    Container wreck{"Plane Wreck", pl.pos, Inventory{"Plane Wreck", 24, 400.f}};
    for (auto [id, n] : std::vector<std::pair<int, int>>{{IT_RIFLE, 1}, {IT_AMMO, 12}, {IT_SCUBA, 1}, {IT_SPEARGUN, 1}, {IT_KNIFE, 1}, {IT_FIRESTARTER, 1},
                                                         {IT_BEANS, 3}, {IT_WATER, 3}, {IT_FLASHLIGHT, 1}, {IT_FIRSTAID, 1}, {IT_CLOTH, 3}, {IT_TAPE, 1},
                                                         {IT_ROPE, 2}, {IT_MASKFINS, 1}, {IT_FLAREGUN, 1}})
        wreck.inv.add(id, n);
    if (c >= 8) wreck.inv.s.clear();
    containers_.push_back(wreck);
    vec3 inland = crash;
    vec3 dir = glm::normalize(vec3(world::kIslandCenter.x - crash.x, 0, world::kIslandCenter.y - crash.z));
    for (int k = 0; k < 40; ++k) {
        vec3 q = crash + dir * (12.f + k * 2.f);
        if (world::height(q.x, q.z) > 2.5f) {
            inland = q;
            break;
        }
    }
    st_.stashPos = vec3(inland.x, world::height(inland.x, inland.z), inland.z);
    containers_.push_back({"Beach Stash", st_.stashPos, Inventory{"Beach Stash", 24, 300.f}});
    vec3 start = crash - dir * 2.f;
    start.y = std::max(world::height(start.x, start.z), 0.3f);
    player_.teleport(start, 0.8f);
    vec3 jungle = world::poi("jungle");
    scatter(inland, 70.f, IT_STICK, 40, true);
    scatter(inland, 70.f, IT_STONE, 25, true);
    scatter(inland, 60.f, IT_FROND, 40, true);
    scatter(inland, 60.f, IT_FIBER, 30, true);
    scatter(inland, 50.f, IT_COCONUT, 14, true);
    scatter(inland, 80.f, IT_FLINT, 8, true);
    scatter(jungle, 120.f, IT_STICK, 40, true);
    scatter(jungle, 120.f, IT_LOG, 30, true);
    scatter(jungle, 120.f, IT_BAMBOO, 20, true);
    scatter(jungle, 120.f, IT_MEDLEAF, 12, true);
    scatter(jungle, 120.f, IT_RESIN, 10, true);
    scatter(jungle, 120.f, IT_BERRIES, 12, true);
    scatter(inland, 90.f, IT_LOG, 16, true);
    for (int k = 0; k < 6; ++k) {
        dropItem(IT_CLOTH, 1, 1.f, crash + vec3(std::cos(k * 1.1f) * 12.f, 0, std::sin(k * 1.1f) * 12.f));
        dropItem(IT_SCRAP, 1, 1.f, crash + vec3(std::cos(k * 2.3f) * 18.f, 0, std::sin(k * 2.3f) * 18.f));
    }
    Inventory& P = player_.pouch;
    if (c >= 8) {
        st_.shelter = true;
        st_.shelterPos = st_.stashPos + vec3(4, 0, 0);
        st_.shelterPos.y = world::height(st_.shelterPos.x, st_.shelterPos.z);
        vec3 fp = st_.stashPos + vec3(2, 0, 3.5f);
        fp.y = world::height(fp.x, fp.z);
        st_.fires.push_back({fp, 1.f});
        P.add(IT_KNIFE);
        P.add(IT_FIRESTARTER);
        P.add(IT_FLASHLIGHT);
        P.add(IT_RIFLE);
        P.add(IT_AMMO, 8);
        P.add(IT_SPEARGUN);
    }
    if (c >= 9) {
        st_.notebook = true;
        st_.rainCollector = true;
        P.add(IT_NOTEBOOK);
        P.add(IT_SPEAR);
        P.add(IT_STONE_KNIFE);
        P.add(IT_MEAT_COOKED, 2);
        P.add(IT_RAINWATER, 2);
    }
    if (c >= 10) {
        P.add(IT_ROPE, 6);
        P.add(IT_LOG, 2);
    }
    if (c >= 11) {
        st_.shelter2 = true;
        veh::place(veh::Raft, crash + vec3(30, 0, 30), 0.f);
        P.add(IT_METALPLATE);
        P.add(IT_TUBING);
        P.add(IT_BATTERY);
        P.add(IT_SCRAP, 3);
        P.add(IT_FUEL, 2);
        P.add(IT_TAPE);
        P.add(IT_BAMBOO, 2);
        P.add(IT_SPLINT);
        P.add(IT_BOILEDWATER, 2);
    }
    if (c >= 12) {
        st_.sam.present = st_.sam.follow = true;
        st_.sam.pos = player_.pos + vec3(2, 0, 2);
    }
}

void Game::setChapter(int c) {
    st_.chapter = c;
    st_.step = 0;
    st_.entered = false;
    st_.steps.clear();
    buildChapter(c);
    if (c >= 1) ui::titleCard(story::chapterName(c), story::chapterSubtitle(c), 5.f);
    logInfo("Chapter %d: %s (%d steps)", c, story::chapterName(c), (int)st_.steps.size());
}

void Game::updateStory(float dt) {
    if (st_.chapter < 0 || st_.creditsT >= 0) return;
    if (st_.cs.running()) {
        if (input::pressed(GLFW_KEY_F9) || input::pressed(GLFW_KEY_ENTER)) st_.cs.finish();
        return;
    }
    if (st_.step >= (int)st_.steps.size()) return;
    int stepIdx = st_.step, ch = st_.chapter;
    bool busy = sleepTarget_ >= 0 || wakeTimer_ > 0;
    if (!st_.entered) {
        if (st_.steps[stepIdx].idle && busy) return;
        st_.entered = true;
        st_.stepT = 0;
        st_.itemMark = worldItems_.size();
        Step& s = st_.steps[stepIdx];
        ui::objective(s.objective);
        phone_.tasks = {s.objective};
        if (!s.hintText.empty() && s.guideText.empty()) ui::hint(s.hintText, 9.f);
        Step::Fn en = s.enter;
        if (en) en();
        if (st_.chapter != ch || st_.step != stepIdx) return;
    }
    Step& s = st_.steps[stepIdx];
    st_.stepT += dt;
    bool done = false;
    vec3 me = veh::isDriving() ? veh::get((veh::Kind)veh::driving()).pos : player_.pos;
    if (s.where.valid()) {
        vec3 w = s.where.resolve();
        phone_.hasWaypoint = true;
        phone_.waypoint = vec2(w.x, w.z);
        phone_.waypointLabel = s.objective;
        float d = glm::length(vec2(w.x - me.x, w.z - me.z));
        if (s.radius > 0 && d < s.radius && std::abs(w.y - me.y) < 40.f) done = true;
    } else
        phone_.hasWaypoint = false;
    if (s.done && s.done()) done = true;
    if (s.act && !done) {
        vec3 at = s.where.valid() ? s.where.resolve() : player_.pos + player_.forward();
        Step::Fn fn = s.act;
        interact({at + vec3(0, 1.f, 0), s.actRadius, s.actText, [fn] { fn(); }});
    }
    if (input::pressed(GLFW_KEY_F9)) {
        Step::Fn sk = s.skip;
        if (sk) sk();
        done = true;
        ui::toast("Step skipped", "F9", ui::kAccent, 1.5f);
    }
    if (done && st_.chapter == ch && st_.step == stepIdx) {
        Step::Fn fn = st_.steps[stepIdx].complete;
        st_.step++;
        st_.entered = false;
        ui::objective("");
        if (fn) fn();
        if (st_.chapter == ch && st_.step >= (int)st_.steps.size() && ch + 1 < story::chapterCount()) setChapter(ch + 1);
    }
}

// =============================================================================================
void Game::buildChapter(int c) {
    auto& V = st_.steps;
    Player& pl = player_;
    auto& K = st_.counters;
    auto sleepStep = [&](int nextChapter) {
        Step s = S("sleep", "Go home and sleep");
        s.by(quest::N_TRUCK).guide("Drive home, walk up to your bed and press E to sleep until morning.");
        s.to(quest::anchor("bed")).waitIdle();
        s.fallback("Sleep until morning", [this] { sleepUntil(7.f, true); }, 0, 2.2f);
        s.until([this] { return sleepTarget_ >= 0 && sleepFade_ >= 1.f; });
        s.then([this, nextChapter] {
            sleepTarget_ = -1;
            homeMorning(nextChapter);
            setChapter(nextChapter);
        });
        return s;
    };
    auto islandSleep = [&](int nextChapter) {
        Step s = S("isleep", "Sleep in your shelter");
        s.by(quest::N_FOOT).guide("Walk back to camp and press E at your shelter to sleep. Keep the fire going.");
        s.to(quest::dyn([this] { return st_.shelter ? st_.shelterPos : st_.stashPos; }));
        s.until([this] { return sleepTarget_ >= 0 && sleepFade_ >= 1.f; });
        s.fallback("Sleep until morning", [this] { sleepUntil(7.f, true); }, 0, 3.f);
        s.then([this, nextChapter] {
            sleepTarget_ = -1;
            ++day_;
            env_.hours = 7.f;
            player_.needs.energy = 95.f;
            wakeTimer_ = 0;
            fx_.fade = 1.f;
            player_.state = PState::Walk;
            setChapter(nextChapter);
        });
        return s;
    };

    switch (c) {
        // ------------------------------------------------------------------ PROLOGUE
        case 0: {
            // PROLOGUE: first-person dream dive over a living reef, detector sweeping, regulator breathing.
            // A great white cruises past in the haze; you turn to look behind you - nothing; you turn back
            // and it is right there.
            vec3 rc = spot("dream");  // deep water off the west reef: ~20 m down, surface far overhead
            float bed = world::height(rc.x, rc.z + 12.f);
            vec3 eye0(rc.x, bed + 3.4f, rc.z + 12.f);  // hovering well above the coral, looking over it
            pl.teleport(eye0 - vec3(0, 1.5f, 0), 0.f);
            pl.state = PState::Dive;
            pl.wearFins = true;
            pl.setOutfit(Outfit::Wetsuit);
            pl.pouch.add(IT_DETECTOR);
            pl.equipped = IT_DETECTOR;
            env_.hours = 15.5f;
            env_.cloudCover = 0.35f;
            // extra life around the reef for the dream
            auto school = [&](vec3 c, int sp, int n, float r) { st_.schools.push_back({c, sp, n, r, false}); };
            school(eye0 + vec3(-4, -1.2f, -9), IT_SNAPPER, 12, 5.f);
            school(eye0 + vec3(5, -0.6f, -14), IT_PARROTFISH, 9, 4.f);
            school(eye0 + vec3(-7, 0.5f, -22), IT_MACKEREL, 18, 7.f);
            school(eye0 + vec3(2.5f, -1.8f, -6), IT_LIONFISH, 5, 2.5f);
            school(eye0 + vec3(-2, -2.2f, -4), IT_LOBSTER, 8, 2.f);   // angelfish and clownfish over the coral
            school(eye0 + vec3(4, -2.0f, -10), IT_LOBSTER, 7, 2.2f);
            school(eye0 + vec3(-5, -1.9f, -15), IT_LOBSTER, 8, 2.6f);
            school(eye0 + vec3(6, 0.f, 4), IT_SNAPPER, 10, 5.f);
            school(eye0 + vec3(-3, -1.f, 6), IT_PARROTFISH, 7, 3.5f);
            Step s = S("dream", "");
            s.on([this, eye0] {
                Shark sh;
                sh.dream = true;
                sh.scale = 1.2f;
                sh.pos = eye0 + vec3(-60, 0, -12);
                sh.home = sh.pos;
                st_.sharks.push_back(sh);
                st_.dreamVM = true;
                player_.hidden = true;
                st_.cs.reset().bars(false).name("dream").length(19.5f);
                st_.cs.fade(0, 2.6f, 1, 0).blink(2.9f, 0.26f).blink(3.4f, 0.2f).blink(6.2f, 0.18f);
                st_.cs.tick([this, eye0](Camera& cam, float t, float dt) {
                    auto ease = [](float a, float b, float x) {
                        float u = std::clamp((x - a) / (b - a), 0.f, 1.f);
                        return u * u * (3.f - 2.f * u);
                    };
                    // breathing: 4.4 s cycle, inhale (rise) then a long exhale with a bubble plume
                    const float cycle = 4.4f;
                    float bp = std::fmod(t, cycle) / cycle;
                    float bob = std::sin(t * 2.f * PI / cycle) * 0.045f;
                    // slow forward glide that stalls while looking back
                    float look = ease(8.8f, 10.6f, t) - ease(12.2f, 14.0f, t);
                    static float dist = 0;
                    if (t < dt * 1.5f) dist = 0;
                    dist += dt * 0.26f * (1.f - look);
                    vec3 eye = eye0 + vec3(0, bob, -dist);
                    // follow the seabed: stay ~3.2 m above the highest ground just around and ahead, eased
                    {
                        float g = -1e9f;
                        for (float a = -2.f; a <= 6.f; a += 1.f) g = std::max(g, world::height(eye.x, eye.z - a));
                        g = std::max({g, world::height(eye.x - 1.5f, eye.z), world::height(eye.x + 1.5f, eye.z)});
                        static float hy = 0;
                        float want = std::max(eye0.y, g + 3.2f);
                        if (t < dt * 1.5f) hy = want;
                        hy += (want - hy) * (1.f - std::exp(-1.2f * dt));
                        eye.y = hy + bob;
                    }
                    // gaze: lazy scan of the seabed, turn-around, then straight ahead and level
                    float yaw = 0.2f * std::sin(t * 0.42f), pitch = -0.3f + 0.05f * std::sin(t * 0.55f);
                    float level = ease(13.4f, 14.4f, t);
                    yaw = glm::mix(yaw, 2.75f, look);
                    pitch = glm::mix(pitch, -0.08f, std::max(look, level));
                    if (t > 14.f) yaw = glm::mix(yaw, 0.f, level);
                    // critically damped follow: no jerks anywhere
                    static float sy = 0, spch = -0.3f;
                    if (t < dt * 1.5f) sy = yaw, spch = pitch;
                    float k = 1.f - std::exp(-2.4f * dt);
                    sy += (yaw - sy) * k;
                    spch += (pitch - spch) * k;
                    cam.pos = eye;
                    cam.yaw = sy;
                    cam.pitch = spch;
                    cam.roll = std::sin(t * 0.37f) * 0.015f;
                    cam.fov = glm::radians(72.f);
                    player_.hidden = true;
                    player_.pos = eye - vec3(0, 1.5f, 0);
                    st_.dreamBreath = bp;
                    // exhale: a plume of bubbles from the regulator rising past the mask
                    if (bp > 0.5f && bp < 0.82f) {
                        static float acc = 0;
                        acc += dt * 10.f;
                        vec3 f(-std::sin(sy), 0, -std::cos(sy)), r(-f.z, 0, f.x);
                        while (acc > 1.f) {
                            acc -= 1.f;
                            particles_.bubbles(eye + f * 0.35f + r * ((acc > 0.5f) ? 0.42f : -0.42f) - vec3(0, 0.3f, 0), 1);
                        }
                    }
                    // the shark
                    if (!st_.sharks.empty()) {
                        Shark& k2 = st_.sharks.front();
                        vec3 f0(0, 0, -1), r0(1, 0, 0);
                        if (t < 8.6f) {  // cruising across ahead in the haze, ~11 m away
                            float u = (t - 1.5f) / 7.f;
                            vec3 a = vec3(eye0.x, eye.y - 0.6f, eye0.z) + f0 * (dist + 12.f) + r0 * -16.f + vec3(0, 1.0f, 0);
                            vec3 b = vec3(eye0.x, eye.y - 0.6f, eye0.z) + f0 * (dist + 10.f) + r0 * 16.f + vec3(0, 1.6f, 0);
                            k2.pos = glm::mix(a, b, std::clamp(u, 0.f, 1.f));
                            k2.vel = glm::normalize(b - a) * 4.5f;
                            k2.tail += dt * 3.2f;
                        } else if (t < 14.1f) {  // out of sight while you look behind you
                            k2.pos = eye0 + vec3(0, -30.f, 0);
                        } else {  // dead ahead and coming straight at you
                            float u = ease(14.1f, 16.0f, t);
                            vec3 ahead = eye + f0 * glm::mix(10.f, 0.9f, u) + vec3(0, glm::mix(0.6f, -0.25f, u), 0);
                            k2.pos = ahead;
                            k2.vel = -f0 * 7.f;
                            k2.tail += dt * 8.f;
                            k2.bite = t > 15.0f ? std::min(1.f, (t - 15.0f) / 1.0f) : -1.f;
                        }
                        k2.state = 3;
                    }
                    fx_.aberration = t > 15.2f ? (t - 15.2f) * 0.9f : 0.f;
                    fx_.damage = t > 15.9f ? 1.f : 0.f;
                });
                st_.cs.line(1.4f, "", "( the water is warm. the detector hums... )", 3.4f);
                st_.cs.line(5.6f, "", "( ...what was that? )", 2.2f);
                st_.cs.line(8.9f, "", "( something's behind me. )", 2.2f);
                st_.cs.line(11.3f, "", "( ...nothing. just fish. )", 2.2f);
                st_.cs.fade(15.95f, 16.25f, 0, 1);
                st_.cs.at(14.1f, [] { audio::play(audio::S_STING, 0.9f); });
                st_.cs.at(15.95f, [] { audio::play(audio::S_IMPACT, 1.f, 0.8f); });
                st_.cs.at(19.3f, [this] {
                    st_.sharks.clear();
                    st_.dreamVM = false;
                    player_.hidden = false;
                    fx_.aberration = fx_.damage = 0;
                });
                st_.cs.start();
            });
            s.until([this] { return !st_.cs.running() && st_.stepT > 0.5f; });
            s.onSkip([this] {
                st_.sharks.clear();
                st_.dreamVM = false;
            });
            s.then([this] {
                st_.sharks.clear();
                st_.dreamVM = false;
                startChapter(1);
                ui::subtitle("", "...just a dream.", 3.f);
            });
            V.push_back(s);
            break;
        }
        // ------------------------------------------------------------------ DAY 1: TREASURE
        case 1: {
            V.push_back(S("phone", "Check your phone (Tab)").by(quest::N_FOOT).guide("Press Tab to open your phone, then read Uncle Ray's messages. He explains today's plan.")
                            .waitIdle()
                            .on([this] {
                                phone_.receive(C_UNCLE, "Morning kiddo! Sent you $1,500 to get your treasure business going. Don't spend it all on snacks.", stamp());
                                phone_.receive(C_UNCLE, "Detector + scoop from Deep Blue, across town (it's on your map). Then hitch the boat trailer at home and head for the marina - fill up at Seaside Gas on the way down. Lot first, then the beach, then the boat.", stamp());
                                addMoney(1500, "Uncle Ray");
                            })
                            .until([this] { return phone_.open; })
                            .hint("Tab opens the phone. Messages from Uncle Ray will guide you."));
            V.push_back(S("breakfast", "Cook breakfast on the stove and eat it").by(quest::N_FOOT).guide("You're at home. Walk to the kitchen stove and press E to cook breakfast. Then press I (inventory), open Food & Drink and click Eat.")
                            .to(quest::anchor("stove"))
                            .until([this] { return breakfastDay_ == day_ && !player_.pouch.has(IT_BREAKFAST); })
                            .onSkip([this] { breakfastDay_ = (float)day_; player_.needs.hunger = 95; })
                            .hint("E at the stove. Then I for inventory and Eat. Hunger, thirst and energy drain slowly through the day."));
            V.push_back(S("diveshop", "Drive to Deep Blue Dive & Treasure").by(quest::N_TRUCK).guide("Your truck is in the garage. Press E at the garage door to open it, then E at the truck to get in (W/S drive, A/D steer). Follow the purple pin - press M for the big map. Park near the shop door.")
                            .to(shopT(ShopKind::DiveShop), 10.f)
                            .hint("Open the garage (E at the door), get in the truck (E) and follow the purple waypoint.."));
            V.push_back(S("buy", "Buy a metal detector and a sand scoop").by(quest::N_FOOT).guide("Walk into the shop and talk to Dave at the counter (E). Buy a Metal Detector ($220) and a Sand Scoop ($45); a Trash Bag ($3) is handy too. Uncle Ray sent you $1,500.")
                            .to(shopT(ShopKind::DiveShop))
                            .until([this] { return player_.pouch.has(IT_DETECTOR) && player_.pouch.has(IT_SCOOP); })
                            .onSkip([this] { player_.pouch.add(IT_DETECTOR); player_.pouch.add(IT_SCOOP); player_.pouch.add(IT_TRASHBAG); }));
            V.push_back(S("hitch", "Go home and hitch the boat trailer to the truck").by(quest::N_TRAILER).guide("Drive home. The boat trailer is parked by the house. Reverse (S) until the back of the truck touches the trailer's front, get out (E), then press E at the hitch.")
                            .to(quest::anchor("trailer_spawn"))
                            .until([] { return veh::get(veh::Trailer).hitched; })
                            .onSkip([] { veh::get(veh::Trailer).hitched = true; })
                            .hint("Back the truck up to the trailer's tongue, get out and press E at the hitch."));
            V.push_back(S("fuel", "Fill up at Seaside Gas, on the way to the marina").by(quest::N_TRAILER).guide("With the boat hitched, head south toward the marina. Seaside Gas is right on that road: pull in by the pumps, press E and click 'Fill up the truck', then carry on down to the sea.")
                            .to(quest::anchor("seaside_gas"))
                            .until([] { return veh::get(veh::Truck).fuel > 0.97f; })
                            .onSkip([] { veh::get(veh::Truck).fuel = 1.f; }));
            V.push_back(S("marina", "Drive to the marina parking lot").by(quest::N_TRAILER).guide("Drive to the marina parking lot by the sea, trailer and all - you'll launch the boat here later today.").to(quest::anchor("marina_parking"), 18.f));
            V.push_back(S("lot", "Practice on the sand by the marina: dig up 3 targets").by(quest::N_FOOT).guide("Get out of the truck and walk onto the sand beside the lot. Press Q until you hold the Metal Detector and walk slowly: the meter fills and the beeps speed up near a target. When it's loud, press E to dig. Find 3.")
                            .to(quest::at(sandNear(vec3(585.f, 0.f, -330.f))))
                            .on([this] {
                                spawnBuried(sandNear(vec3(585.f, 0.f, -330.f)), 14.f, 3, {IT_CAN, IT_CAP, IT_FOIL}, K_LOT_FOUND, true);
                                ui::hint("Equip the detector (Q or inventory), walk slowly. The meter fills as you get closer. E to dig.", 9.f);
                            })
                            .until([&K] { return K[K_LOT_FOUND] >= 3; })
                            .onSkip([this] { player_.trashBag.add(IT_CAN, 3); }));
            V.push_back(S("bin", "Throw the trash in the marina bin").by(quest::N_FOOT).guide("The junk you dug up is in your trash bag. Walk to the green trash bin in the lot and press E to empty it.")
                            .to(quest::anchor("trash_bin"))
                            .until([&K] { return K[K_BINNED] >= 3; })
                            .onSkip([this] { player_.trashBag.s.clear(); st_.counters[K_BINNED] = 3; })
                            .hint("Trash goes in your trash bag automatically when you carry one. Not every beep is gold."));
            V.push_back(S("shore", "Detect the shoreline: find 6 targets").by(quest::N_FOOT).guide("Walk to the purple pin on the beach just west of the marina. All 6 targets are buried along the waterline within about 40 m of it: walk slowly along the wet sand with the detector. Pouch full? Store things in the truck bed (stand beside the truck bed and press E).")
                            .to(quest::at(shoreCenter()))
                            .on([this] {
                                const int ids[6] = {IT_COIN, IT_CAN, IT_RING, IT_BOTTLE, IT_WATCH, IT_CAP};
                                vec3 c = shoreCenter();
                                for (int k = 0; k < 6; ++k) {  // a short stretch of beach, zig-zagging between the waterline and the dry sand
                                    float x = c.x - 35.f + k * 14.f;
                                    float z = world::coastZ(x) - (k % 2 ? 6.f : 14.f);
                                    spawnBuried(vec3(x, 0, z), 3.f, 1, {ids[k]}, K_SHORE_FOUND, true);
                                }
                                ui::hint("Pouch full? Bin the trash first, or store things in the truck. Keep an eye on the weight.", 8.f);
                            })
                            .until([&K] { return K[K_SHORE_FOUND] >= 6; })
                            .onSkip([this] { player_.pouch.add(IT_RING); player_.pouch.add(IT_WATCH); }));
            V.push_back(S("launch", "Back the trailer down the boat ramp and launch the boat").by(quest::N_TRAILER).guide("Get in the truck and reverse (S) down the boat ramp until the trailer wheels are in the water. Get out and press E at the back of the trailer to launch the boat.")
                            .to(quest::anchor("boat_ramp_top"))
                            .until([] { return !veh::get(veh::Boat).onTrailer; })
                            .onSkip([] {
                                veh::Vehicle& b = veh::get(veh::Boat);
                                b.onTrailer = false;
                                b.pos = structures::anchor("boat_ramp_water") + vec3(0, 0, 20);
                            })
                            .hint("Reverse (S) down the ramp until the trailer wheels are in the water, get out, E at the back of the trailer."));
            V.push_back(S("spot1", "Take the boat to the first dive spot (Treasure Shallows)").by(quest::N_BOAT).guide("Press E next to the boat to take the wheel (W throttle, A/D steer) and follow the purple pin out to Treasure Shallows.").to(quest::at(spot("treasure1")), 25.f));
            V.push_back(S("dive1", "Dive and detect 2 targets on the seabed").by(quest::N_DIVE).guide("Stop the boat and press E to jump in. Hold Ctrl to dive and Space to swim up. Hold the detector and dig (E) just like on land. Surface before the breath bar runs out.")
                            .to(quest::at(spot("treasure1")))
                            .on([this] { spawnBuried(spot("treasure1"), 10.f, 2, {IT_DOUBLOON, IT_BROOCH}, K_DIVE_FOUND, false); })
                            .until([&K] { return K[K_DIVE_FOUND] >= 2; })
                            .onSkip([this] { player_.pouch.add(IT_DOUBLOON); player_.pouch.add(IT_BROOCH); st_.counters[K_DIVE_FOUND] = 2; })
                            .hint("Stop the boat, get out (E) and dive with Ctrl. Watch your breath bar. The detector works underwater."));
            V.push_back(S("spot2", "Second dive spot: find 2 more").by(quest::N_BOAT).guide("Swim back to the boat (E to board), drive to the second pin, then dive and detect 2 more targets.")
                            .to(quest::at(spot("treasure2")))
                            .on([this] { spawnBuried(spot("treasure2"), 10.f, 2, {IT_COIN, IT_NECKLACE}, K_DIVE_FOUND, false); })
                            .until([&K] { return K[K_DIVE_FOUND] >= 4; })
                            .onSkip([this] { player_.pouch.add(IT_NECKLACE); }));
            V.push_back(S("retrieve", "Bring the boat back and winch it onto the trailer").by(quest::N_BOAT).guide("Drive the boat back to the boat ramp. Slow down, line up with the trailer and press E to winch the boat on.")
                            .to(quest::anchor("boat_ramp_water"))
                            .until([] { return veh::get(veh::Boat).onTrailer; })
                            .onSkip([this] {
                                if (veh::driving() == veh::Boat) veh::exit(*this);
                                veh::get(veh::Boat).onTrailer = true;
                            }));
            V.push_back(S("pawn", "Sell your treasure at Lucky Anchor Pawn").by(quest::N_TRUCK).guide("Drive to Lucky Anchor Pawn in town. Walk in, talk to Lenny at the counter (E) and click Sell on every treasure: coins, rings, watches, doubloons.")
                            .to(shopT(ShopKind::PawnShop))
                            .until([this] {
                                for (auto& s : player_.pouch.s)
                                    if (isTreasure(s.id)) return false;
                                return st_.counters[K_TREASURE_SOLD] > 0;
                            })
                            .onSkip([this] {
                                player_.pouch.moveTo(player_.trashBag, [](int) { return false; });
                                addMoney(420, "Lucky Anchor Pawn");
                            }));
            V.push_back(S("grocery", "Buy groceries at Calder Market").by(quest::N_TRUCK).guide("Drive to Calder Market and buy at least 3 food or drink items (sandwich $8, water $2, apple $2). No time? Phone > QuickCart delivers to your door for a fee.")
                            .to(shopT(ShopKind::Grocery))
                            .until([&K] { return K[K_FOOD_BOUGHT] >= 3; })
                            .onSkip([this] { player_.pouch.add(IT_SANDWICH, 2); player_.pouch.add(IT_WATER, 2); })
                            .hint("Too lazy to drive? The phone's QuickCart app delivers to your door for a fee."));
            V.push_back(sleepStep(2));
            break;
        }
        // ------------------------------------------------------------------ DAY 2: FISH
        case 2: {
            V.push_back(S("orders", "Read the fish orders on your phone").by(quest::N_FOOT).guide("Press Tab and open Messages: three fish buyers sent orders. Each buyer pays extra for the fish it asked for.")
                            .waitIdle()
                            .on([this] {
                                st_.orders = {{(int)ShopKind::FishMarket, IT_SNAPPER, 3, 0, 55}, {(int)ShopKind::Restaurant, IT_GROUPER, 1, 0, 180},
                                              {(int)ShopKind::Aquarium, IT_LIONFISH, 2, 0, 90}};
                                phone_.receive(C_FISHMARKET, "Calder Fish Market: need 3 snapper today, $55 each.", stamp());
                                phone_.receive(C_FISHMARKET, "The Salty Gull: one big grouper for tonight's special, $180. Groupers are protected - ROD ONLY.", stamp());
                                phone_.receive(C_FISHMARKET, "Calder Aquarium: 2 lionfish (invasive, spear away), $90 each.", stamp());
                            })
                            .until([this] { return phone_.open; }));
            V.push_back(S("tackle", "Buy a rod and bait at Hook, Line & Sinker").by(quest::N_TRUCK).guide("Drive to Hook, Line & Sinker. Buy a Fishing Rod ($95) and bait: Shrimp ($6) or Squid ($8) for big fish, Worms ($4) for small ones.")
                            .to(shopT(ShopKind::BaitTackle))
                            .until([this] { return player_.pouch.has(IT_ROD) && (player_.pouch.has(IT_WORMS) || player_.pouch.has(IT_SHRIMP) || player_.pouch.has(IT_SQUID)); })
                            .onSkip([this] { player_.pouch.add(IT_ROD); player_.pouch.add(IT_SHRIMP, 10); }));
            V.push_back(S("speargun", "Buy a speargun at Deep Blue").by(quest::N_TRUCK).guide("Drive to Deep Blue Dive & Treasure. Buy a Speargun ($260) and 10 bolts ($6 each). Mask & Fins ($80) help you swim faster.")
                            .to(shopT(ShopKind::DiveShop))
                            .until([this] { return player_.pouch.has(IT_SPEARGUN); })
                            .onSkip([this] { player_.pouch.add(IT_SPEARGUN); player_.pouch.add(IT_MASKFINS); }));
            V.push_back(S("reefA", "Spearfish at Coral Garden: 3 snapper, 2 lionfish").by(quest::N_BOAT).guide("Tow the boat to the marina (hitch the trailer), launch it and drive to Coral Garden. Dive in: RMB aims the speargun, LMB fires. Aim a little ahead of the fish.")
                            .to(quest::at(spot("reefA")))
                            .until([this] { return player_.pouch.count(IT_SNAPPER) >= 3 && player_.pouch.count(IT_LIONFISH) >= 2; })
                            .onSkip([this] { player_.pouch.add(IT_SNAPPER, 3); player_.pouch.add(IT_LIONFISH, 2); })
                            .hint("Underwater: RMB aim the speargun, LMB shoot. Lead the fish a little."));
            V.push_back(S("reefB", "Rod-fish a grouper at the protected reef").by(quest::N_BOAT).guide("Protected reef: rod only. Stop the boat and equip the rod. LMB casts, LMB again when the float dips, then hold LMB to reel and keep the tension in the green. Spearing a protected fish gets you fined.")
                            .to(quest::at(spot("reefB")))
                            .until([this] { return player_.pouch.has(IT_GROUPER); })
                            .onSkip([this] { player_.pouch.add(IT_GROUPER, 1, 1.2f); })
                            .hint("Stop the boat, equip the rod: LMB casts, LMB again when the float dips, hold LMB to reel - keep the tension in the green. Spearing protected fish = fine."));
            V.push_back(S("deep", "The Deep Drop: land a tuna (watch out for sharks)").by(quest::N_BOAT).guide("Drive the boat to the Deep Drop and fish with the rod and squid bait. Sharks circle, then charge: aim the speargun (RMB) at a charging shark and it turns away.")
                            .to(quest::at(spot("deep")))
                            .on([this] {
                                vec3 d = spot("deep");
                                for (int k = 0; k < 2; ++k) {
                                    Shark sh;
                                    sh.home = vec3(d.x, 0, d.z);
                                    sh.pos = sh.home + vec3(k * 10.f, -5.f, 0);
                                    sh.angle = k * 3.f;
                                    sh.r = 12.f + k * 6.f;
                                    st_.sharks.push_back(sh);
                                }
                            })
                            .until([this] { return player_.pouch.has(IT_TUNA) || player_.pouch.has(IT_MAHI); })
                            .onSkip([this] { player_.pouch.add(IT_TUNA, 1, 1.3f); })
                            .hint("Sharks circle, then charge. Point the speargun at a charging shark (RMB) and it'll turn away."));
            V.push_back(S("sell", "Deliver all three orders").by(quest::N_TRUCK).guide("Winch the boat onto the trailer, then drive to town. The Fish Market, the Salty Gull and the Aquarium each take their own order.")
                            .on([this] { st_.sharks.clear(); })
                            .until([this] {
                                for (auto& o : st_.orders)
                                    if (o.got < o.need) return false;
                                return true;
                            })
                            .onSkip([this] {
                                for (auto& o : st_.orders) o.got = o.need;
                                addMoney(705, "Fish orders");
                            })
                            .hint("Fish Market, the Salty Gull and the Aquarium are all in town. Each buyer pays more for its own order."));
            V.push_back(S("sam", "Sam is texting you").by(quest::N_FOOT).guide("Press Tab and read Sam's message.")
                            .on([this] {
                                phone_.receive(C_SAM, "YO. Remember the island from your uncle's old charts? I found it. Plane trip. You fly, I bring the snacks.", stamp());
                                phone_.receive(C_SAM, "Cheapest used four-seater at Calder Aircraft is $" + std::to_string(st_.planePrice) + ". Start saving!!", stamp());
                                phone_.setReplies(C_SAM, {"Deal.", "You're insane. ...Deal."}, [this](int) { phone_.receive(C_SAM, "LET'S GOOO", stamp()); });
                            })
                            .until([this] { return phone_.open; }));
            V.push_back(sleepStep(3));
            break;
        }
        // ------------------------------------------------------------------ DAY 3: THE WRECK
        case 3: {
            V.push_back(S("uncle", "Uncle Ray found something (phone)").by(quest::N_FOOT).guide("Press Tab and read Uncle Ray's message.")
                            .waitIdle()
                            .on([this] {
                                phone_.receive(C_UNCLE, "Old fisherman at the Gull swears there's a Spanish wreck past the east reef. It's on your map. Bring the detector, and watch for sharks.", stamp());
                                st_.orders = {{(int)ShopKind::Restaurant, IT_TUNA, 2, 0, 260}};
                                phone_.receive(C_FISHMARKET, "The Salty Gull: 2 tuna for a wedding party, $260 each!", stamp());
                            })
                            .until([this] { return phone_.open; }));
            V.push_back(S("wreck", "Find the old wreck").by(quest::N_BOAT).guide("Tow the boat to the marina, launch it and follow the purple pin to the old wreck.").to(quest::at(spot("wreck")), 30.f).on([this] {
                vec3 w = spot("wreck");
                Shark sh;
                sh.home = vec3(w.x, 0, w.z);
                sh.pos = sh.home + vec3(0, -6, 0);
                sh.r = 16.f;
                st_.sharks.push_back(sh);
            }));
            V.push_back(S("relics", "Detect 3 relics in the wreck").by(quest::N_DIVE).guide("Dive down to the wreck holding the metal detector (Q). Dig up 3 relics. Bring a scuba tank if you have one - it's deep.")
                            .to(quest::at(spot("wreck")))
                            .on([this] { spawnBuried(spot("wreck"), 12.f, 3, {IT_GOLDBAR, IT_PISTOL_RELIC, IT_COMPASS}, K_RELICS, false); })
                            .until([&K] { return K[K_RELICS] >= 3; })
                            .onSkip([this] { player_.pouch.add(IT_GOLDBAR); player_.pouch.add(IT_COMPASS); }));
            V.push_back(S("tuna", "Catch 2 tuna at the Deep Drop for the Salty Gull").by(quest::N_BOAT).guide("Drive the boat to the Deep Drop and catch 2 tuna with the rod and squid bait. Watch out for sharks.")
                            .to(quest::at(spot("deep")))
                            .until([this] { return player_.pouch.count(IT_TUNA) >= 2; })
                            .onSkip([this] { player_.pouch.add(IT_TUNA, 2, 1.2f); }));
            V.push_back(S("sell3", "Sell the relics (pawn) and the tuna (Salty Gull)").by(quest::N_TRUCK).guide("Lucky Anchor Pawn buys the relics; the Salty Gull restaurant pays best for tuna.")
                            .on([this] { st_.sharks.clear(); })
                            .until([this] {
                                for (auto& o : st_.orders)
                                    if (o.got < o.need) return false;
                                for (auto& s : player_.pouch.s)
                                    if (isTreasure(s.id)) return false;
                                return true;
                            })
                            .onSkip([this] {
                                for (auto& o : st_.orders) o.got = o.need;
                                addMoney(3200, "Relics + tuna");
                            }));
            V.push_back(sleepStep(4));
            break;
        }
        // ------------------------------------------------------------------ DAY 4: THE HUNT
        case 4: {
            V.push_back(S("gun", "Buy a hunting rifle and ammo at Ridgeback Outdoors").by(quest::N_TRUCK).guide("Drive to Ridgeback Outdoors. Buy the Hunting Rifle ($650), at least 10 rounds ($3 each) and a Knife ($45) for skinning. The boat can stay home today.")
                            .waitIdle()
                            .to(shopT(ShopKind::GunShop))
                            .on([this] { phone_.receive(C_UNCLE, "Hunting season's open. If you're going to that island you'd better know how to feed yourself. Rifle from Ridgeback, then the hills west of town.", stamp()); })
                            .until([this] { return player_.pouch.has(IT_RIFLE) && player_.pouch.has(IT_AMMO, 3); })
                            .onSkip([this] { player_.pouch.add(IT_RIFLE); player_.pouch.add(IT_AMMO, 10); player_.pouch.add(IT_KNIFE); }));
            V.push_back(S("forest", "Drive to the hunting grounds").by(quest::N_TRUCK).guide("Drive to the hunting grounds in the forest hills outside town (purple pin).").to(quest::poi("hunting_grounds"), 40.f));
            V.push_back(S("deer", "Track and shoot a deer").by(quest::N_FOOT).guide("Get out and walk. Crouch (C) to sneak - deer bolt if you run. RMB aims the rifle, LMB fires.")
                            .to(quest::poi("hunting_grounds"))
                            .on([this] {
                                wildlife::spawnHerd(false, world::poi("hunting_grounds") + vec3(60, 0, -40), 3);
                                wildlife::spawnHerd(true, world::poi("hunting_grounds") + vec3(-70, 0, 50), 2);
                            })
                            .until([] { return wildlife::kills(false) >= 1; })
                            .onSkip([this] { player_.pouch.add(IT_MEAT, 3); player_.pouch.add(IT_HIDE); })
                            .hint("Crouch to sneak. Deer bolt if you sprint. RMB aim, LMB fire. Then E with a knife to skin."));
            V.push_back(S("boar", "Shoot a wild boar (careful - they charge)").by(quest::N_FOOT).guide("Boars charge when you get close. Shoot from a distance. If one gores you, back off and use a bandage or first aid kit from your inventory.")
                            .until([] { return wildlife::kills(true) >= 1; })
                            .onSkip([this] { player_.pouch.add(IT_MEAT, 4); player_.pouch.add(IT_TUSK); }));
            V.push_back(S("skin", "Skin your kills for meat and hides").by(quest::N_FOOT).guide("Walk up to each kill and press E (you need a knife in your pouch). You get meat, hides and a tusk.")
                            .until([this] { return player_.pouch.has(IT_MEAT) && player_.pouch.has(IT_HIDE); })
                            .onSkip([this] { player_.pouch.add(IT_MEAT, 3); player_.pouch.add(IT_HIDE); }));
            V.push_back(S("cook", "Cook the meat at home on the stove").by(quest::N_TRUCK).guide("Drive home. At the kitchen stove press E, pick the raw meat to cook, then eat it from your inventory (I > Food & Drink).")
                            .to(quest::anchor("stove"))
                            .until([&K] { return K[K_COOKED] >= 1; })
                            .onSkip([this] { player_.pouch.add(IT_MEAT_COOKED); }));
            V.push_back(S("hides", "Sell the hides and tusk at Ridgeback Outdoors").by(quest::N_TRUCK).guide("Drive back to Ridgeback Outdoors and sell the hides and the tusk.")
                            .to(shopT(ShopKind::GunShop))
                            .until([this] { return !player_.pouch.has(IT_HIDE); })
                            .onSkip([this] { player_.pouch.remove(IT_HIDE, 9); addMoney(160, "Hides"); }));
            V.push_back(S("goal", "Check your bank balance (phone)").by(quest::N_FOOT).guide("Press Tab and open the Bank app to check your savings.")
                            .on([this] {
                                int need = st_.planePrice - player_.money;
                                if (need > 0) {
                                    phone_.receive(C_UNCLE, "Saw your balance. You've worked hard this week - I'm putting in the rest. Consider it an early birthday. Go buy that plane.", stamp());
                                    addMoney(need + 400, "Uncle Ray - plane fund");
                                } else
                                    phone_.receive(C_UNCLE, "You actually did it. Plane money. Proud of you, kid.", stamp());
                            })
                            .until([this] { return phone_.open; }));
            V.push_back(sleepStep(5));
            break;
        }
        // ------------------------------------------------------------------ DAY 5: WINGS
        case 5: {
            V.push_back(S("dealer", "Go to Calder Flight School & Aircraft Sales").by(quest::N_TRUCK).guide("Drive to Calder Airfield and park by the flight school.").waitIdle().to(shopT(ShopKind::FlightSchool), 12.f));
            V.push_back(S("buyplane", "Buy the plane").by(quest::N_FOOT).guide("Walk into the flight school and talk to Captain Ortiz at the desk (E), then click 'Buy the plane'.")
                            .to(shopT(ShopKind::FlightSchool))
                            .until([this] { return st_.planeOwned; })
                            .onSkip([this] {
                                st_.planeOwned = true;
                                veh::get(veh::Plane).present = true;
                            }));
            V.push_back(S("board", "Board your plane on the apron").by(quest::N_FOOT).guide("Walk to your plane on the apron and press E to climb in. Shift raises the throttle, A/D taxi, S pulls up.")
                            .to(quest::dyn([] { return veh::get(veh::Plane).pos; }))
                            .until([] { return veh::driving() == veh::Plane; })
                            .onSkip([this] { veh::enter(*this, veh::Plane); })
                            .hint("Shift = throttle up. Taxi with A/D. Pull back (S) at 55+ knots to rotate."));
            V.push_back(S("takeoff", "Lesson 1: take off and climb above 200 ft").by(quest::N_PLANE).guide("Full throttle (Shift), keep it straight down the runway, and pull back (S) at 55+ knots. Climb above 200 ft.")
                            .until([] { return veh::get(veh::Plane).airborne && veh::altitude() > 60.f; })
                            .onSkip([this] {
                                if (veh::driving() != veh::Plane) veh::enter(*this, veh::Plane);
                                veh::Vehicle& p = veh::get(veh::Plane);
                                p.airborne = true;
                                p.pos.y += 120.f;
                                p.speed = 40.f;
                                p.throttle = 0.7f;
                            }));
            V.push_back(S("rings", "Lesson 2: fly through the 6 rings").by(quest::N_PLANE).guide("Fly through each ring in order - the next one is marked by the purple pin. W/S pitch, A/D roll.")
                            .on([this] {
                                st_.rings.clear();
                                vec3 c0 = world::poi("airfield");
                                for (int k = 0; k < 6; ++k) {
                                    float a = -0.6f + k * 0.62f;
                                    vec3 p = c0 + vec3(std::cos(a) * 900.f - 300.f, 0.f, std::sin(a) * 700.f - 600.f);
                                    p.y = std::max(world::height(p.x, p.z), 0.f) + 140.f + k * 15.f;
                                    st_.rings.push_back({p, a + PI / 2});
                                }
                                st_.counters[K_RINGS] = 0;
                            })
                            .to(quest::dyn([this] {
                                for (auto& r : st_.rings)
                                    if (!r.passed) return r.pos;
                                return world::poi("airfield");
                            }))
                            .until([this] { return !st_.rings.empty() && st_.counters[K_RINGS] >= (int)st_.rings.size(); })
                            .onSkip([this] { st_.counters[K_RINGS] = (int)st_.rings.size(); })
                            .then([this] { st_.rings.clear(); }));
            V.push_back(S("land", "Lesson 3: land back on the runway and stop").by(quest::N_PLANE).guide("Line up with the runway, cut the throttle (Ctrl) and descend gently. Touch down and brake to a stop.")
                            .to(quest::anchor("runway_start"))
                            .until([] {
                                veh::Vehicle& p = veh::get(veh::Plane);
                                return !p.airborne && !p.crashed && p.speed < 3.f && world::kAirfield.contains(p.pos.x, p.pos.z, 20.f);
                            })
                            .onSkip([this] {
                                if (veh::isDriving()) veh::exit(*this);
                                veh::place(veh::Plane, structures::anchor("plane_spawn"), structures::anchorYaw("plane_spawn"));
                            })
                            .then([this] {
                                st_.license = true;
                                ui::titleCard("Pilot's licence", "You're cleared to fly anywhere.", 5.f);
                                phone_.receive(C_SAM, "LICENSED?? Tomorrow. Island. I'll meet you at the hangar.", stamp());
                            }));
            V.push_back(sleepStep(6));
            break;
        }
        // ------------------------------------------------------------------ DAY 6: DEPARTURE
        case 6: {
            V.push_back(S("list", "Get everything on Sam's packing list").by(quest::N_TRUCK).guide("Sam's list: Ridgeback Outdoors (rifle, ammo, fire starter), Deep Blue (scuba tank, speargun, knife), Calder Market (3 food, 3 water). Drive to each shop.")
                            .waitIdle()
                            .on([this] {
                                phone_.receive(C_SAM, "PACKING LIST: rifle + 10 ammo, scuba tank, speargun, knife, fire starter, 3 food, 3 water. There's no store out there lol", stamp());
                            })
                            .until([this] {
                                Inventory& P = player_.pouch;
                                return P.has(IT_RIFLE) && P.has(IT_AMMO, 10) && P.has(IT_SCUBA) && P.has(IT_SPEARGUN) && P.has(IT_KNIFE) && P.has(IT_FIRESTARTER) &&
                                       edibleCount(P) >= 3 && drinkCount(P) >= 3;
                            })
                            .onSkip([this] {
                                Inventory& P = player_.pouch;
                                P.maxWeight = 60.f;
                                P.slots = 20;
                                for (int id : {IT_RIFLE, IT_SCUBA, IT_SPEARGUN, IT_KNIFE, IT_FIRESTARTER})
                                    if (!P.has(id)) P.add(id);
                                P.add(IT_AMMO, 10);
                                P.add(IT_BEANS, 3);
                                P.add(IT_WATER, 3);
                            })
                            .hint("Ridgeback (rifle, ammo, fire starter), Deep Blue (scuba, speargun, knife), Calder Market (food, water)."));
            V.push_back(S("hangar", "Meet Sam at the hangar").by(quest::N_TRUCK).guide("Drive to the hangar at Calder Airfield. Sam is waiting.")
                            .to(quest::anchor("hangar"), 12.f)
                            .on([this] {
                                st_.sam.present = true;
                                st_.sam.pos = structures::anchor("hangar") + vec3(4, 0, 8);
                                st_.sam.pos.y = world::height(st_.sam.pos.x, st_.sam.pos.z);
                            })
                            .then([this] {
                                ui::subtitle("Sam", "Look at you! Captain. Weather says clear skies all the way.", 4.f);
                                st_.sam.follow = true;
                            }));
            V.push_back(S("load", "Load your gear into the plane").by(quest::N_FOOT).guide("Walk to the plane and press E to load your gear.")
                            .to(quest::dyn([] { return veh::get(veh::Plane).pos; }))
                            .fallback("Load gear into the plane", [this] {
                                Inventory cargo{"Plane Cargo", 30, 500.f};
                                player_.pouch.moveTo(cargo, [](int id) { return id != IT_PHONE; });
                                st_.cargo = cargo;
                                player_.equipped = IT_NONE;
                                ui::toast("Gear loaded", "Everything's strapped down in the back.", ui::kGreen, 3.f);
                            }, 0, 6.f)
                            .until([this] { return !st_.cargo.s.empty(); })
                            .onSkip([this] {
                                st_.cargo = Inventory{"Plane Cargo", 30, 500.f};
                                player_.pouch.moveTo(st_.cargo, [](int id) { return id != IT_PHONE; });
                                st_.cargo.add(IT_RIFLE);
                            }));
            V.push_back(S("depart", "Take off with Sam and head for the island").by(quest::N_PLANE).guide("Climb in with E. Full throttle (Shift) and pull back (S) at 55 knots.")
                            .to(quest::dyn([] { return veh::get(veh::Plane).pos; }))
                            .until([] { return veh::get(veh::Plane).airborne && veh::altitude() > 80.f; })
                            .onSkip([this] {
                                if (veh::driving() != veh::Plane) veh::enter(*this, veh::Plane);
                                veh::Vehicle& p = veh::get(veh::Plane);
                                p.airborne = true;
                                p.pos.y += 150.f;
                                {  // point the nose at the island
                                    vec3 d = world::poi("island_beach") - p.pos;
                                    p.yaw = std::atan2(-d.x, -d.z);
                                }
                                p.speed = 45.f;
                                p.throttle = 0.8f;
                            }));
            V.push_back(S("storm", "Fly south-east toward the island").by(quest::N_PLANE).guide("Follow the purple pin south-east toward the island.")
                            .to(quest::poi("island_beach"))
                            .on([this] {
                                st_.stormFlight = true;
                                st_.flightT = 0;
                            })
                            .until([this] { return st_.flightT > 72.f || veh::get(veh::Plane).crashed; })
                            .onSkip([this] { st_.flightT = 73.f; }));
            V.push_back(S("crash", "")
                            .on([this] {
                                // the engine dies over open sea a few hundred metres off the island, deep in the storm
                                if (veh::driving() != veh::Plane) veh::enter(*this, veh::Plane);
                                vec3 isl = world::poi("island_beach");
                                vec2 toHome = glm::normalize(vec2(world::kAirfield.center().x - isl.x, world::kAirfield.center().y - isl.z));
                                vec3 start = isl + vec3(toHome.x, 0, toHome.y) * 620.f;
                                float yaw = std::atan2(toHome.x, toHome.y);  // facing the island (-Z forward = away from home)
                                veh::Vehicle& p = veh::get(veh::Plane);
                                p.pos = vec3(start.x, ocean().heightAt(start.x, start.z) + 125.f, start.z);
                                p.yaw = yaw;
                                p.pitch = 0;
                                p.roll = 0;
                                p.airborne = true;
                                p.engineFail = true;
                                p.throttle = 0;
                                st_.stormFlight = false;
                                env_.hours = 17.2f;
                                env_.cloudCover = 1.f;
                                env_.rain = 1.f;
                                env_.storm = 1.f;
                                env_.windStrength = 1.9f;
                                st_.cs.reset().bars(false).name("crash").length(10.f);
                                st_.cs.tick([this](Camera& cam, float t, float dt) {
                                    veh::Vehicle& p = veh::get(veh::Plane);
                                    auto ease = [](float a, float b, float x) {
                                        float u = std::clamp((x - a) / (b - a), 0.f, 1.f);
                                        return u * u * (3.f - 2.f * u);
                                    };
                                    float wy = ocean().heightAt(p.pos.x, p.pos.z);
                                    static bool hit = false;
                                    static float hitT = 0;
                                    if (t < dt * 1.5f) hit = false;
                                    // dead-stick spiral: nose drops, a wing goes down, the sea comes up
                                    if (!hit) {
                                        p.yaw += dt * 0.05f * t;
                                        p.pitch = -0.12f - 0.05f * t;
                                        p.roll = std::sin(t * 1.3f) * (0.15f + t * 0.05f) - 0.25f * ease(2.f, 7.f, t);
                                        vec3 f(-std::sin(p.yaw), 0, -std::cos(p.yaw));
                                        p.pos += f * 38.f * dt + vec3(0, -(6.f + t * 3.2f) * dt, 0);
                                        // the dead engine trails oil smoke
                                        vec3 nose = p.pos + f * 3.4f + vec3(0, 1.0f, 0);
                                        if (std::fmod(t, 0.05f) < dt) particles_.smoke(nose, 1.4f, 2, vec3(0.12f));
                                        if (p.pos.y <= wy + 0.6f) {
                                            hit = true;
                                            hitT = t;
                                            p.pos.y = wy;
                                            particles_.splash(p.pos + f * 3.f, 3.f);
                                            particles_.splash(p.pos, 2.5f);
                                            for (int k = 0; k < 6; ++k) particles_.spray(p.pos + f * 3.f, glm::normalize(vec3(f.x, 1.2f, f.z) + vec3(std::sin(k * 1.7f), 0, std::cos(k * 2.3f)) * 0.6f), 2.f);
                                            fx_.damage = 1.f;
                                            audio::play(audio::S_IMPACT, 1.f, 0.7f);
                                            audio::play(audio::S_SPLASH, 1.f, 0.6f);
                                        }
                                    } else {
                                        p.pos.y = glm::mix(p.pos.y, wy - 0.6f, 1.f - std::exp(-2.f * dt));
                                        p.pitch = glm::mix(p.pitch, -0.05f, 1.f - std::exp(-3.f * dt));
                                        p.roll = glm::mix(p.roll, 0.2f, 1.f - std::exp(-3.f * dt));
                                    }
                                    vec3 f(-std::sin(p.yaw), 0, -std::cos(p.yaw)), r(-f.z, 0, f.x);
                                    float shake = 0.04f + 0.1f * ease(5.f, 7.f, t) + (hit ? 0.25f * std::exp(-(t - hitT) * 2.f) : 0.f);
                                    vec3 jit = vec3(std::sin(t * 41.f), std::sin(t * 37.f), std::cos(t * 43.f)) * shake;
                                    vec3 look;
                                    if (t < 3.4f) {  // chase: behind and to the left, the plane sinking away from us
                                        cam.pos = p.pos - f * 16.f - r * 7.f + vec3(0, 5.f + t * 0.8f, 0);
                                        look = p.pos + f * 6.f;
                                        cam.fov = glm::radians(55.f);
                                    } else if (t < 6.2f) {  // under the wing, looking forward along the fuselage at the sea
                                        cam.pos = p.pos + r * 6.5f - f * 2.f + vec3(0, 0.6f, 0);
                                        look = p.pos + f * 30.f + vec3(0, -14.f, 0);
                                        cam.fov = glm::radians(62.f);
                                    } else {  // first person from the cockpit: the water rushing up
                                        vec3 fwd(-std::sin(p.yaw) * std::cos(p.pitch), std::sin(p.pitch), -std::cos(p.yaw) * std::cos(p.pitch));
                                        cam.pos = p.pos + f * 4.6f + vec3(0, 1.3f, 0);
                                        if (hit) cam.pos.y = std::min(cam.pos.y, wy - 0.5f * ease(hitT, hitT + 0.6f, t));
                                        look = cam.pos + fwd * 10.f + vec3(0, -3.f, 0);
                                        cam.fov = glm::radians(78.f);
                                        if (hit && std::fmod(t, 0.1f) < dt) particles_.bubbles(cam.pos + fwd * 0.6f, 6);
                                    }
                                    cam.pos += jit;
                                    vec3 d = glm::normalize(look - cam.pos);
                                    cam.yaw = std::atan2(-d.x, -d.z);
                                    cam.pitch = std::asin(std::clamp(d.y, -1.f, 1.f));
                                    cam.roll = t < 6.2f ? -p.roll * 0.3f : -p.roll;
                                    fx_.aberration = 0.2f + t * 0.07f + (hit ? 0.6f : 0.f);
                                    // lightning every couple of seconds, one right as the engine coughs out
                                    if (std::fmod(t + 0.9f, 2.3f) < dt || std::abs(t - 0.5f) < dt) env_.lightning = 1.f;
                                    env_.lightning *= std::exp(-7.f * dt);
                                });
                                st_.cs.line(0.3f, "Sam", "WHAT WAS THAT?! Why is it so quiet?!", 2.6f);
                                st_.cs.line(3.0f, "Sam", "You said it'd be fine! YOU SAID IT'D BE FINE!", 2.6f);
                                st_.cs.line(5.8f, "", "( pull up... pull UP... )", 1.6f);
                                st_.cs.blink(7.6f, 0.25f).blink(8.1f, 0.3f);
                                st_.cs.fade(8.4f, 9.4f, 0, 1);
                                st_.cs.at(9.9f, [this] { fx_.damage = 0; fx_.aberration = 0; });
                                st_.cs.start();
                            })
                            .until([this] { return !st_.cs.running() && st_.stepT > 0.5f; })
                            .then([this] {
                                if (veh::isDriving()) veh::exit(*this);
                                Inventory cargo = st_.cargo;
                                startChapter(7);
                                if (!cargo.s.empty())
                                    for (auto& c2 : containers_)
                                        if (c2.name == "Plane Wreck") {
                                            c2.inv = cargo;
                                            c2.inv.name = "Plane Wreck";
                                            c2.inv.slots = 30;
                                            c2.inv.add(IT_CLOTH, 3);
                                            c2.inv.add(IT_TAPE, 1);
                                            c2.inv.add(IT_FLASHLIGHT, 1);
                                            c2.inv.add(IT_ROPE, 2);
                                        }
                            }));
            break;
        }
        // ------------------------------------------------------------------ ISLAND 1: WASHED UP
        case 7: {
            V.push_back(S("wake", "")
                            .on([this] {
                                player_.state = PState::Lying;
                                fx_.fade = 1.f;
                                env_.hours = 8.4f;
                                env_.storm = 0.15f;
                                env_.rain = 0.f;
                                env_.wetness = 0.85f;
                                env_.cloudCover = 0.55f;
                                player_.hidden = true;
                                st_.cs.reset().bars(true).name("washed").length(10.f);
                                st_.cs.tick([this](Camera& cam, float t, float dt) {
                                    auto ease = [](float a, float b, float x) {
                                        float u = std::clamp((x - a) / (b - a), 0.f, 1.f);
                                        return u * u * (3.f - 2.f * u);
                                    };
                                    vec3 p = player_.pos;
                                    vec3 w = veh::get(veh::Plane).pos;
                                    vec3 d = w - p;
                                    float toWreck = std::atan2(-d.x, -d.z);
                                    // face down in the wet sand -> push up and sit -> stand and search the beach
                                    float sit = ease(3.6f, 6.0f, t), stand = ease(6.4f, 8.0f, t);
                                    float h = glm::mix(glm::mix(0.22f, 0.95f, sit), 1.62f, stand);
                                    float breath = std::sin(t * 1.6f) * 0.015f * (1.f - stand);
                                    float search = stand * (std::sin((t - 6.4f) * 1.1f) * 0.9f);  // look left along the beach, then back
                                    cam.pos = p + vec3(0, h + breath, 0);
                                    cam.yaw = toWreck + 0.35f * (1.f - sit) + search;
                                    cam.pitch = glm::mix(-0.05f, -0.02f, sit) + 0.08f * stand;
                                    cam.roll = glm::mix(1.2f, 0.f, sit) + std::sin(t * 0.7f) * 0.02f;
                                    cam.fov = glm::radians(62.f);
                                    fx_.aberration = 0.35f * (1.f - sit);
                                    // the wreck is still smoking
                                    vec3 nose = w + vec3(-std::sin(veh::get(veh::Plane).yaw), 0, -std::cos(veh::get(veh::Plane).yaw)) * 3.2f + vec3(0, 1.1f, 0);
                                    if (std::fmod(t, 0.09f) < dt) particles_.smoke(nose, 1.f, 1, vec3(0.3f));
                                });
                                st_.cs.fade(0, 2.6f, 1, 0).blink(2.7f, 0.28f).blink(3.5f, 0.32f);
                                st_.cs.line(2.4f, "", "( ...salt. sand. everything hurts. )", 2.6f);
                                st_.cs.line(5.2f, "", "...the plane.", 1.8f);
                                st_.cs.line(7.4f, "", "Sam? ...SAM!", 2.4f);
                                st_.cs.at(9.9f, [this] {
                                    player_.hidden = false;
                                    player_.state = PState::Walk;
                                    player_.needs.health = 70;
                                    player_.needs.thirst = 40;
                                    player_.needs.hunger = 50;
                                    fx_.aberration = 0;
                                });
                                st_.cs.start();
                            })
                            .until([this] { return !st_.cs.running() && st_.stepT > 0.3f; })
                            .then([this] {
                                player_.state = PState::Walk;
                                player_.hidden = false;
                            }));
            V.push_back(S("findsam", "Look for Sam at the wreck").by(quest::N_FOOT).guide("Walk to the plane wreck on the beach.")
                            .to(quest::dyn([] { return veh::get(veh::Plane).pos; }), 7.f)
                            .then([this] { ui::subtitle("", "Seat belt's been cut. Footprints... heading into the trees. Sam's alive. Has to be.", 5.f); }));
            V.push_back(S("haul", "Haul the gear from the wreck to the beach stash (4+ items)").by(quest::N_FOOT).guide("Press E at the wreck to search it. Carry the gear up the beach and store it in the stash crate (E). The tide's coming in.")
                            .to(quest::dyn([this] { return st_.stashPos; }))
                            .until([this] {
                                for (auto& c2 : containers_)
                                    if (c2.name == "Beach Stash") return c2.inv.s.size() >= 4;
                                return false;
                            })
                            .onSkip([this] {
                                Container* w = nullptr;
                                Container* s = nullptr;
                                for (auto& c2 : containers_) {
                                    if (c2.name == "Plane Wreck") w = &c2;
                                    if (c2.name == "Beach Stash") s = &c2;
                                }
                                if (w && s) w->inv.moveTo(s->inv, [](int) { return true; });
                            })
                            .hint("E at the wreck to search it. Carry what you can and store it in the stash crate up the beach. The tide's coming in."));
            V.push_back(S("coconut", "You're parched. Find a coconut, open it and drink").by(quest::N_FOOT).guide("Coconuts lie under the palms. Pick one up (E), then open it from your inventory (needs a knife) and drink it.")
                            .until([this] { return player_.needs.thirst > 70.f; })
                            .onSkip([this] { player_.needs.thirst = 90; })
                            .hint("Coconuts lie under the palms. Open one with a knife from the inventory, then drink."));
            V.push_back(S("shelter", "Build a lean-to before nightfall").by(quest::N_FOOT).guide("Press C to open crafting. Lean-to: 6 sticks, 8 palm fronds, 2 rope (1 rope = 3 fiber). Gather them from the ground around camp.")
                            .until([this] { return st_.shelter; })
                            .onSkip([this] {
                                st_.shelter = true;
                                st_.shelterPos = st_.stashPos + vec3(4, 0, 0);
                                st_.shelterPos.y = world::height(st_.shelterPos.x, st_.shelterPos.z);
                            })
                            .hint("C opens crafting. Lean-to: 6 sticks, 8 palm fronds, 2 rope (rope = 3 fiber). Gather from the ground around camp."));
            V.push_back(S("fire", "Night is coming with rain. Build a campfire and light it").by(quest::N_FOOT).guide("Campfire: 4 stones + 3 sticks (C to craft). Then press E at it to light it - you need the fire starter from the wreck. The fire keeps you warm and the mosquitoes away.")
                            .on([this] {
                                if (env_.hours < 18.f) env_.hours = 18.3f;
                                env_.cloudCover = 0.85f;
                                env_.rain = 0.55f;
                            })
                            .until([this] {
                                for (auto& f : st_.fires)
                                    if (f.fuel > 0.05f) return true;
                                return false;
                            })
                            .onSkip([this] {
                                vec3 p = st_.stashPos + vec3(2, 0, 3.5f);
                                p.y = world::height(p.x, p.z);
                                st_.fires.push_back({p, 1.f});
                            })
                            .hint("Campfire: 4 stones + 3 sticks. Then E to light it (needs the fire starter from the wreck). Rain chills you - stay warm and dry."));
            V.push_back(islandSleep(8));
            break;
        }
        // ------------------------------------------------------------------ ISLAND 2: FOOD
        case 8: {
            V.push_back(S("notebook", "There's something in your bag... (C opens the notebook)").by(quest::N_FOOT).guide("Press C. Uncle Ray's notebook lists every recipe and what you need.")
                            .on([this] {
                                env_.rain = 0;
                                env_.cloudCover = 0.3f;
                                st_.notebook = true;
                                giveItem(IT_NOTEBOOK, 1);
                                ui::subtitle("", "Uncle Ray's notebook. He slipped it in. 'If you're reading this, something went wrong. Here's how to live.'", 6.f);
                            })
                            .until([this] { return st_.craftOpen; }));
            V.push_back(S("knife", "Craft a stone knife (flint, stick, fiber)").by(quest::N_FOOT).guide("Craft (C) a stone knife: flint + stick + fiber. Flint is grey stone on the beach.")
                            .until([this] { return player_.pouch.has(IT_STONE_KNIFE); })
                            .onSkip([this] { player_.pouch.add(IT_STONE_KNIFE); }));
            V.push_back(S("crabs", "Catch 3 crabs on the beach").by(quest::N_FOOT).guide("Crabs are on the sand around the crash site. Walk up to one and press E to pick it up.")
                            .on([this] {
                                vec3 c0 = world::poi("crash_site");
                                for (int k = 0; k < 8; ++k) dropItem(IT_CRAB, 1, 1.f, c0 + vec3(std::cos(k * 0.8f) * 25.f, 0, std::sin(k * 0.8f) * 25.f));
                            })
                            .until([this] { return player_.pouch.count(IT_CRAB) >= 3; })
                            .onSkip([this] { player_.pouch.add(IT_CRAB, 3); }));
            V.push_back(S("spear", "Craft a wooden spear, then spear 2 fish in the lagoon").by(quest::N_FOOT).guide("Craft a wooden spear (C: 2 sticks, flint, fiber), wade into the lagoon and hold it (Q). RMB aims, LMB strikes.")
                            .to(quest::poi("lagoon"))
                            .until([&K] { return K[K_LAGOON_FISH] >= 2; })
                            .onSkip([this] { player_.pouch.add(IT_SNAPPER, 2); })
                            .hint("Wade in, equip the spear, RMB aim, LMB strike. Fish circle in the shallows."));
            V.push_back(S("cook", "Cook 2 meals on the campfire - don't burn them").by(quest::N_FOOT).guide("Stand by the lit campfire and press E: pick what to cook. Take it off while the bar is in the green - if it reaches red, it burns.")
                            .to(quest::dyn([this] { return st_.fires.empty() ? st_.stashPos : st_.fires.front().pos; }))
                            .until([&K] { return K[K_COOKED] >= 2; })
                            .onSkip([this] { player_.pouch.add(IT_CRAB_COOKED, 2); })
                            .hint("At the fire: E to cook. Take it off when it's done - leave it too long and it burns. Raw food can make you sick."));
            V.push_back(S("water", "Build a rain collector at camp").by(quest::N_FOOT).guide("Craft a rain collector (C: 4 fronds, 3 sticks, a coconut shell) at camp. Rainwater is safe to drink; stream water must be boiled.")
                            .until([this] { return st_.rainCollector; })
                            .onSkip([this] { st_.rainCollector = true; }));
            V.push_back(S("torch", "Craft a torch for the dark").by(quest::N_FOOT).guide("Craft a torch (C): stick + palm frond + resin (amber sap on jungle trees). F toggles your flashlight too.")
                            .until([this] { return player_.pouch.has(IT_TORCH); })
                            .onSkip([this] { player_.pouch.add(IT_TORCH); }));
            V.push_back(islandSleep(9));
            break;
        }
        // ------------------------------------------------------------------ ISLAND 3: THE INTERIOR
        case 9: {
            vec3 j = world::poi("jungle");
            V.push_back(S("trail", "Follow the footprints into the jungle").by(quest::N_FOOT).guide("Follow the footprints into the jungle. Watch the ground for snakes - back away if one rattles.").to(quest::poi("jungle"), 30.f).on([this, j] {
                dropItem(IT_JACKET_SCRAP, 1, 1.f, j + vec3(10, 0, 8));
                dropItem(IT_FLARE_CASING, 1, 1.f, j + vec3(-90, 0, 70));
                vec3 w = world::poi("waterfall");
                dropItem(IT_WALLET, 1, 1.f, glm::mix(j, w, 0.6f));
            }));
            V.push_back(S("clues", "Find clues to Sam (jacket, flare, wallet)").by(quest::N_FOOT).guide("Search the jungle for Sam's jacket, a flare casing and a wallet (pins on the compass).")
                            .to(quest::dyn([this] {
                                for (auto& w : worldItems_)
                                    if (w.id == IT_JACKET_SCRAP || w.id == IT_FLARE_CASING || w.id == IT_WALLET) return w.pos;
                                return player_.pos;
                            }))
                            .until([this] { return player_.pouch.has(IT_JACKET_SCRAP) && player_.pouch.has(IT_FLARE_CASING) && player_.pouch.has(IT_WALLET); })
                            .onSkip([this] { player_.pouch.add(IT_JACKET_SCRAP); player_.pouch.add(IT_FLARE_CASING); player_.pouch.add(IT_WALLET); })
                            .then([this] { ui::subtitle("", "Sam's wallet. A flare fired... toward the falls. The waterfall. First light.", 5.f); }));
            V.push_back(S("boar", "Hunt a wild boar for food (they charge - keep your distance)").by(quest::N_FOOT).guide("Shoot the boar from a distance with the rifle or bow. Ammo is limited.")
                            .on([this] { wildlife::spawnHerd(true, player_.pos + player_.forward() * 60.f, 2); })
                            .until([] { return wildlife::kills(true) >= 1; })
                            .onSkip([this] { player_.pouch.add(IT_MEAT, 4); player_.pouch.add(IT_TUSK); }));
            V.push_back(S("butcher", "Butcher it and cook the meat at camp").by(quest::N_FOOT).guide("Press E at the kill (needs a knife), then cook the meat at your campfire.")
                            .to(quest::dyn([this] { return st_.fires.empty() ? st_.stashPos : st_.fires.front().pos; }))
                            .until([this] { return player_.pouch.has(IT_MEAT_COOKED) || player_.pouch.has(IT_MEAT_SMOKED); })
                            .onSkip([this] { player_.pouch.add(IT_MEAT_COOKED, 2); }));
            V.push_back(islandSleep(10));
            break;
        }
        // ------------------------------------------------------------------ ISLAND 4: SALVAGE
        case 10: {
            V.push_back(S("raft", "Build a raft to reach the offshore wreck").by(quest::N_FOOT).guide("Craft the raft (C): 8 logs, 6 rope, 4 fronds. Logs are in the jungle; they're heavy, so store extras in the stash.")
                            .until([] { return veh::get(veh::Raft).present; })
                            .onSkip([this] { veh::place(veh::Raft, world::poi("crash_site") + vec3(25, 0, 25), 0.f); })
                            .hint("Raft: 8 logs, 6 rope, 4 fronds. Logs are scattered in the jungle (heavy - store extras in the stash)."));
            V.push_back(S("wreck", "Sail to the offshore boat wreck").by(quest::N_RAFT).guide("Push the raft into the water, press E to board it and paddle (W/A/D) to the offshore wreck.").to(quest::poi("wreck"), 35.f).on([this] {
                vec3 w = world::poi("wreck");
                const int ids[5] = {IT_METALPLATE, IT_TUBING, IT_BATTERY, IT_SCRAP, IT_SCRAP};
                for (int k = 0; k < 5; ++k) {
                    vec3 p = w + vec3(std::cos(k * 1.3f) * 8.f, 0, std::sin(k * 1.3f) * 8.f);
                    WorldItem wi;
                    wi.pos = vec3(p.x, world::height(p.x, p.z) + 0.05f, p.z);
                    wi.id = ids[k];
                    worldItems_.push_back(wi);
                }
                Shark sh;
                sh.home = vec3(w.x, 0, w.z);
                sh.pos = sh.home + vec3(0, -5, 0);
                st_.sharks.push_back(sh);
            }));
            V.push_back(S("salvage", "Dive the wreck: metal plate, fuel tubing, battery").by(quest::N_DIVE).guide("Dive the wreck (Ctrl) and search it for the metal plate, fuel tubing and the battery.")
                            .to(quest::poi("wreck"))
                            .until([this] { return player_.pouch.has(IT_METALPLATE) && player_.pouch.has(IT_TUBING) && player_.pouch.has(IT_BATTERY); })
                            .onSkip([this] { player_.pouch.add(IT_METALPLATE); player_.pouch.add(IT_TUBING); player_.pouch.add(IT_BATTERY); }));
            V.push_back(S("sandbar", "Search the sandbar for fuel and scrap").by(quest::N_RAFT).guide("Paddle to the sandbar and search it for fuel cans and scrap.")
                            .to(quest::poi("sandbar"))
                            .on([this] {
                                vec3 s = world::poi("sandbar");
                                for (int k = 0; k < 6; ++k) dropItem(k < 2 ? IT_FUEL : (k < 5 ? IT_SCRAP : IT_TAPE), 1, 1.f, s + vec3(std::cos(k * 1.2f) * 10.f, 0, std::sin(k * 1.2f) * 10.f));
                                st_.sharks.clear();
                            })
                            .until([this] { return player_.pouch.has(IT_FUEL, 2) && player_.pouch.has(IT_SCRAP, 3); })
                            .onSkip([this] { player_.pouch.add(IT_FUEL, 2); player_.pouch.add(IT_SCRAP, 3); player_.pouch.add(IT_TAPE); }));
            V.push_back(S("cave", "Explore the cave on the ridge (bring a light)").by(quest::N_FOOT).guide("Climb the ridge to the cave. F toggles the flashlight.")
                            .to(quest::anchor("cave_1"), 6.f)
                            .on([this] {
                                vec3 c0 = structures::anchor("cave_1");
                                for (int k = 0; k < 3; ++k) dropItem(IT_BAMBOO, 1, 1.f, c0 + vec3(k - 1.f, 0, 1.5f));
                                dropItem(IT_SCRAP, 1, 1.f, c0 + vec3(0, 0, -2.f));
                            })
                            .hint("F toggles the flashlight."));
            V.push_back(S("hut", "Upgrade your shelter into a sturdy hut").by(quest::N_FOOT).guide("Upgrade your shelter into a hut (C at camp).")
                            .until([this] { return st_.shelter2; })
                            .onSkip([this] { st_.shelter2 = true; }));
            V.push_back(islandSleep(11));
            break;
        }
        // ------------------------------------------------------------------ ISLAND 5: FOUND
        case 11: {
            V.push_back(S("falls", "Head for the waterfall").by(quest::N_FOOT).guide("Head inland to the waterfall (purple pin).")
                            .to(quest::poi("waterfall_cave"), 14.f)
                            .on([this] {
                                st_.sam.present = true;
                                st_.sam.lying = true;
                                st_.sam.follow = false;
                                st_.sam.pos = structures::anchor("waterfall_cave");
                                if (glm::length(st_.sam.pos) < 1.f) st_.sam.pos = world::poi("waterfall_cave");
                            }));
            V.push_back(S("sam", "Find Sam").by(quest::N_FOOT).guide("Go behind the waterfall into the cave.")
                            .to(quest::dyn([this] { return st_.sam.pos; }), 3.5f)
                            .then([this] {
                                // cutscene: the torch-lit cave, Sam slumped against the rock
                                vec3 s = st_.sam.pos, p = player_.pos;
                                vec3 d = s - p;
                                d.y = 0;
                                d = glm::length(d) > 0.1f ? glm::normalize(d) : vec3(0, 0, -1);
                                vec3 side(-d.z, 0, d.x);
                                st_.cs.reset().bars(true).name("found").length(9.f);
                                st_.cs.key(0, p - d * 2.4f + side * 0.6f + vec3(0, 1.75f, 0), s + vec3(0, 0.4f, 0), 50)
                                    .key(3.5f, s - d * 1.6f + side * 1.4f + vec3(0, 1.0f, 0), s + vec3(0, 0.45f, 0), 38)
                                    .key(9.f, s + side * 2.6f + vec3(0, 1.3f, 0), (s + p) * 0.5f + vec3(0, 0.8f, 0), 44);
                                st_.cs.line(0.6f, "Sam", "...you came. I knew you'd- ow. Ow.", 2.8f);
                                st_.cs.line(3.6f, "Sam", "Leg's broken. Haven't eaten in three days. Thought I heard you shouting yesterday.", 3.4f);
                                st_.cs.line(7.1f, "", "( hold on, Sam. I've got you. )", 1.9f);
                                st_.cs.start();
                            }));
            V.push_back(S("help", "Give Sam cooked food, clean water and a splint").by(quest::N_FOOT).guide("Sam needs cooked food, clean (boiled or rain) water and a splint (C: 2 sticks, cloth, rope). Press E next to Sam to give them.")
                            .to(quest::dyn([this] { return st_.sam.pos; }))
                            .fallback("Treat Sam (food + water + splint)", [this] {
                                Inventory& P = player_.pouch;
                                int food = -1, drink = -1;
                                for (auto& s : P.s) {
                                    if (food < 0 && isEdible(s.id) && item(s.id).cat == ItemCat::Food && s.id != IT_MEAT && s.id != IT_CRAB && !isFish(s.id)) food = s.id;
                                    if (drink < 0 && (s.id == IT_RAINWATER || s.id == IT_BOILEDWATER || s.id == IT_WATER || s.id == IT_COCONUT_OPEN)) drink = s.id;
                                }
                                if (food < 0 || drink < 0 || !P.has(IT_SPLINT)) {
                                    ui::toast("Not enough", "Need cooked food, clean water (rain/boiled/bottled) and a splint.", ui::kRed, 4.f);
                                    return;
                                }
                                P.remove(food, 1);
                                P.remove(drink, 1);
                                P.remove(IT_SPLINT, 1);
                                st_.counters[K_CLUES] = 99;
                            }, 0, 3.f)
                            .until([&K] { return K[K_CLUES] == 99; })
                            .onSkip([&K] { K[K_CLUES] = 99; })
                            .then([this] {
                                st_.sam.lying = false;
                                st_.sam.follow = true;
                                ui::subtitle("Sam", "...that's better. Okay. I can walk. Slowly. Don't you dare leave me again.", 5.f);
                            }));
            V.push_back(S("camp", "Bring Sam back to camp").by(quest::N_FOOT).guide("Walk back to camp. Sam follows you.")
                            .to(quest::dyn([this] { return st_.shelterPos; }), 6.f)
                            .then([this] { ui::subtitle("Sam", "You built all this? ...Okay. The plane. Can we fix it?", 4.f); }));
            V.push_back(islandSleep(12));
            break;
        }
        // ------------------------------------------------------------------ ISLAND 6: REPAIR
        case 12: {
            auto planeT = quest::dyn([] { return veh::get(veh::Plane).pos; });
            auto repair = [&](int idx, const std::string& id, const std::string& obj, const std::string& act, std::function<bool()> has,
                              std::function<void()> use, const std::string& hint) {
                Step s = S(id, obj);
                s.to(planeT)
                    .fallback(act, [this, idx, has, use] {
                        if (!has()) {
                            ui::toast("Missing parts", "Check the notebook (C) for what you need.", ui::kRed, 3.f);
                            return;
                        }
                        use();
                        st_.repaired[idx] = true;
                        particles_.sparks(veh::get(veh::Plane).pos + vec3(0, 1.5f, -2.5f), 30);
                        ui::toast("Repaired", std::to_string((int)std::count(st_.repaired, st_.repaired + 4, true)) + "/4 systems", ui::kGreen, 3.f);
                    }, 0, 6.f)
                    .until([this, idx] { return st_.repaired[idx]; })
                    .onSkip([this, idx] { st_.repaired[idx] = true; });
                if (!hint.empty()) s.hint(hint);
                V.push_back(s);
            };
            V.push_back(S("plan", "Hear Sam out").by(quest::N_FOOT).guide("Talk to Sam at the plane (E).")
                            .until([this] { return st_.stepT > 5.f; })
                            .on([this] {
                                st_.sam.present = st_.sam.follow = true;
                                ui::subtitle("Sam", "Prop's bent, fuel line's cut, a wing strut snapped and the battery drowned. We've got the parts though. Mostly.", 6.f);
                            }));
            repair(0, "prop", "Forge a new propeller at the fire, then fit it", "Fit the propeller", [this] { return player_.pouch.has(IT_PROPELLER); },
                   [this] { player_.pouch.remove(IT_PROPELLER, 1); }, "Crafting at a lit fire: Forged Propeller (3 scrap + 2 stones).");
            repair(1, "fuel", "Patch the fuel line (tubing + tape)", "Replace the fuel line",
                   [this] { return player_.pouch.has(IT_TUBING) && player_.pouch.has(IT_TAPE); },
                   [this] { player_.pouch.remove(IT_TUBING, 1); player_.pouch.remove(IT_TAPE, 1); }, "Tubing from the boat wreck, tape from the sandbar or the plane.");
            repair(2, "strut", "Splint the wing strut (2 bamboo, metal plate, 2 rope)", "Fix the wing strut",
                   [this] { return player_.pouch.has(IT_BAMBOO, 2) && player_.pouch.has(IT_METALPLATE) && player_.pouch.has(IT_ROPE, 2); },
                   [this] { player_.pouch.remove(IT_BAMBOO, 2); player_.pouch.remove(IT_METALPLATE, 1); player_.pouch.remove(IT_ROPE, 2); },
                   "Bamboo grows in the jungle and the cave.");
            repair(3, "battery", "Swap in the boat battery", "Install the battery", [this] { return player_.pouch.has(IT_BATTERY); },
                   [this] { player_.pouch.remove(IT_BATTERY, 1); }, "");
            V.push_back(S("refuel", "Pour the salvaged fuel into the tank (2 cans)").by(quest::N_FOOT).guide("Press E at the plane's wing with the 2 fuel cans in your pouch.")
                            .to(planeT)
                            .fallback("Refuel the plane", [this] {
                                if (!player_.pouch.has(IT_FUEL, 2)) {
                                    ui::toast("Need 2 fuel cans", "From the sandbar.", ui::kRed, 3.f);
                                    return;
                                }
                                player_.pouch.remove(IT_FUEL, 2);
                                st_.fueled = true;
                            }, 0, 6.f)
                            .until([this] { return st_.fueled; })
                            .onSkip([this] { st_.fueled = true; }));
            V.push_back(S("runway", "Clear the logs off the beach runway").by(quest::N_FOOT).guide("Walk along the beach runway and press E at each log to drag it away.")
                            .on([this] {
                                st_.runwayLogs.clear();
                                for (int k = 1; k <= 4; ++k) {
                                    vec2 p = glm::mix(world::kBeachRunwayA, world::kBeachRunwayB, k / 5.f);
                                    st_.runwayLogs.push_back(vec3(p.x, world::height(p.x, p.y), p.y));
                                }
                                st_.counters[K_LOGS_CLEARED] = 0;
                            })
                            .to(quest::dyn([this] { return st_.runwayLogs.empty() ? player_.pos : st_.runwayLogs.front(); }))
                            .until([this] { return st_.runwayLogs.empty(); })
                            .onSkip([this] { st_.runwayLogs.clear(); })
                            .then([this] {
                                vec2 a = world::kBeachRunwayA, b = world::kBeachRunwayB;
                                vec2 d = glm::normalize(b - a);
                                veh::place(veh::Plane, vec3(a.x, world::height(a.x, a.y), a.y), std::atan2(-d.x, -d.y));
                                veh::Vehicle& p = veh::get(veh::Plane);
                                p.crashed = false;
                                p.damage = 0.25f;
                                p.engineFail = false;
                                p.fuel = 0.6f;
                                ui::subtitle("Sam", "We dragged it to the runway. Storm's breaking. It's now or never.", 5.f);
                                env_.rain = 0.1f;
                                env_.storm = 0.2f;
                                env_.cloudCover = 0.5f;
                            }));
            V.push_back(S("takeoff", "Take off with Sam before the storm closes in").by(quest::N_PLANE).guide("Get in (E). Full throttle (Shift), keep it straight down the sand, pull back (S) at 55 knots.")
                            .to(quest::dyn([] { return veh::get(veh::Plane).pos; }))
                            .until([] { return veh::get(veh::Plane).airborne && veh::altitude() > 60.f; })
                            .onSkip([this] {
                                if (veh::driving() != veh::Plane) veh::enter(*this, veh::Plane);
                                veh::Vehicle& p = veh::get(veh::Plane);
                                p.airborne = true;
                                p.pos.y += 120.f;
                                p.speed = 42.f;
                                p.throttle = 0.8f;
                            })
                            .hint("Full throttle (Shift), keep it straight down the sand, pull back (S) at 55 knots.")
                            .then([this] {
                                st_.onIsland = false;
                                phone_.signal = true;
                                setChapter(13);
                            }));
            break;
        }
        // ------------------------------------------------------------------ EPILOGUE
        case 13: {
            V.push_back(S("home", "Fly home to Calder Airfield").by(quest::N_PLANE).guide("Follow the purple pin north-west to Calder Airfield and land on the runway.")
                            .on([this] {
                                env_.hours = std::max(env_.hours, 17.6f);
                                env_.rain = 0;
                                env_.storm = 0;
                                env_.cloudCover = 0.35f;
                                if (veh::driving() != veh::Plane) {
                                    vec3 s = world::poi("island_beach") + vec3(0, 0, -500);
                                    veh::place(veh::Plane, s, 0.6f);
                                    veh::Vehicle& p = veh::get(veh::Plane);
                                    p.airborne = true;
                                    p.pos.y = 220.f;
                                    p.speed = 45.f;
                                    p.throttle = 0.75f;
                                    veh::enter(*this, veh::Plane);
                                }
                                phone_.receive(C_UNCLE, "Kid?? The coast guard's been looking for 6 days. Tell me that's your transponder on the radar.", stamp());
                                ui::subtitle("Sam", "Signal! ...Your uncle's going to kill us. Lovingly.", 4.f);
                            })
                            .to(quest::anchor("runway_start"))
                            .until([] {
                                veh::Vehicle& p = veh::get(veh::Plane);
                                return !p.airborne && p.speed < 4.f && world::kAirfield.contains(p.pos.x, p.pos.z, 30.f);
                            })
                            .onSkip([this] {
                                if (veh::isDriving()) veh::exit(*this);
                                veh::place(veh::Plane, structures::anchor("runway_start"), structures::anchorYaw("runway_start"));
                            }));
            V.push_back(S("hangar", "Taxi into the hangar").by(quest::N_PLANE).guide("Taxi slowly into the hangar (A/D steer, low throttle).")
                            .to(quest::anchor("hangar"))
                            .until([] { return glm::length(veh::get(veh::Plane).pos - structures::anchor("hangar")) < 16.f; })
                            .onSkip([] { veh::place(veh::Plane, structures::anchor("hangar"), structures::anchorYaw("hangar")); })
                            .then([this] {
                                st_.uncle.present = true;
                                st_.uncle.pos = structures::anchor("hangar") + vec3(-6, 0, 10);
                                st_.uncle.pos.y = world::height(st_.uncle.pos.x, st_.uncle.pos.z);
                            }));
            V.push_back(S("uncle", "Uncle Ray is waiting").by(quest::N_FOOT).guide("Get out (E) and walk to Uncle Ray.")
                            .to(quest::dyn([this] { return st_.uncle.pos; }), 4.f)
                            .then([this] {
                                if (veh::isDriving()) veh::exit(*this);
                                st_.cs.reset().bars(true).name("ending").length(17.f);
                                env_.hours = 17.25f;  // golden hour over the airfield
                                env_.cloudCover = 0.3f;
                                vec3 u = st_.uncle.pos, p = player_.pos;
                                vec3 d = p - u;
                                d.y = 0;
                                d = glm::length(d) > 0.1f ? glm::normalize(d) : vec3(0, 0, 1);
                                vec3 side(-d.z, 0, d.x);
                                // Sam limps up beside you
                                st_.sam.present = true;
                                st_.sam.follow = false;
                                st_.sam.lying = false;
                                st_.sam.pos = p + side * 1.3f - d * 0.3f;
                                st_.sam.pos.y = world::height(st_.sam.pos.x, st_.sam.pos.z);
                                vec3 mid = (u + p) * 0.5f;
                                vec3 away = mid - structures::anchor("hangar");
                                away.y = 0;
                                away = glm::length(away) > 0.5f ? glm::normalize(away) : side;
                                st_.cs.key(0, p + d * 1.1f + side * 0.55f + vec3(0, 1.7f, 0), u + vec3(0, 1.55f, 0), 40)  // over your shoulder onto Ray
                                    .key(4.5f, u - side * 2.2f + d * 0.6f + vec3(0, 1.6f, 0), p + vec3(0, 1.5f, 0), 40)      // reverse: you and Sam
                                    .key(9.5f, mid + side * 5.f + vec3(0, 1.8f, 0), mid + vec3(0, 1.3f, 0), 46)              // the three of them
                                    .key(17.f, mid + away * 18.f + vec3(0, 9.f, 0), mid + vec3(0, 2.f, 0), 52);  // crane up and away: the three of them, the hangar behind
                                st_.cs.line(0.5f, "Uncle Ray", "Six days. Six! I had the whole coast out looking.", 4.f);
                                st_.cs.line(4.6f, "Sam", "We crashed. On an island. We fixed the plane with bamboo.", 3.5f);
                                st_.cs.line(8.2f, "Uncle Ray", "...Bamboo. Of course you did. Come here, both of you.", 3.5f);
                                st_.cs.line(11.8f, "Uncle Ray", "Next time you're taking the boat.", 2.4f);
                                st_.cs.line(14.4f, "Sam", "...Same time next year?", 2.f);
                                st_.cs.fade(15.4f, 17.f, 0, 1);
                                st_.cs.at(16.9f, [this] { st_.creditsT = 0; });
                                st_.cs.start();
                            }));
            break;
        }
        default: break;
    }
}

// =============================================================================================
void Game::updateStoryFlight(float dt) {
    if (!st_.stormFlight) return;
    st_.flightT += dt;
    float t = st_.flightT;
    float k = std::clamp(t / 50.f, 0.f, 1.f);
    env_.cloudCover = glm::mix(0.3f, 1.f, k);
    env_.rain = glm::mix(0.f, 1.f, std::clamp((t - 15.f) / 30.f, 0.f, 1.f));
    env_.storm = k;
    env_.windStrength = 0.4f + k * 1.4f;
    if (t > 25.f && std::fmod(t, 6.3f) < dt) env_.lightning = 1.f;
    env_.lightning *= std::exp(-6.f * dt);
    veh::Vehicle& p = veh::get(veh::Plane);
    if (p.airborne) {
        p.roll += std::sin(t * 1.7f) * k * 0.4f * dt;
        p.pitch += std::sin(t * 2.3f) * k * 0.15f * dt;
    }
    struct L {
        float t;
        const char* who;
        const char* text;
    };
    static const L lines[] = {{3, "Sam", "Look at that water! This is the best idea we've ever had."},
                              {14, "Sam", "Uh... were those clouds in the forecast?"},
                              {24, "", "( the radio crackles. nothing but static. )"},
                              {33, "Sam", "Should we turn back? We should turn back."},
                              {42, "Sam", "You said it'd be fine! You checked the weather, right? RIGHT?"},
                              {52, "", "( the engine coughs. )"},
                              {60, "Sam", "Why is that light red? Why are ALL the lights red?!"},
                              {66, "", "( the engine stops. )"}};
    for (auto& l : lines)
        if (t - dt < l.t && t >= l.t) ui::subtitle(l.who, l.text, 4.5f);
    if (t > 52.f && t < 66.f) p.throttle = std::min(p.throttle, 0.5f + 0.3f * std::sin(t * 9.f));
    if (t > 66.f) p.engineFail = true;
}

void Game::drawCredits(float dt) {
    if (st_.creditsT < 0) return;
    st_.creditsT += dt;
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    dl->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(0, 0, 0, 255));
    static const char* lines[] = {"DEEP CURRENT", "", "a treasure-diving survival story", "", "", "Engine",
                                  "C++20 / OpenGL 4.3 deferred PBR renderer", "cascaded shadows, SSAO, IBL, SSR, Gerstner ocean", "",
                                  "Characters & animals", "Microsoft Rocketbox (MIT)", "", "Models, textures & HDRIs", "Poly Haven (CC0)", "", "Fonts",
                                  "Barlow (OFL), Font Awesome Free (OFL)", "", "Libraries", "GLFW, GLM, Dear ImGui, stb, cgltf, ufbx, miniaudio", "", "",
                                  "Thanks for playing.", "", "Sam made it home. So did you."};
    float y = ds.y - st_.creditsT * 55.f;
    for (const char* l : lines) {
        bool title = l == lines[0];
        ui::textCentered(dl, ui::font(title ? ui::F_HUGE : ui::F_TITLE), title ? 64.f : 26.f, ImVec2(ds.x * 0.5f, y), IM_COL32(230, 235, 240, 255), l);
        y += title ? 90.f : 42.f;
    }
    if (y < -50.f || input::pressed(GLFW_KEY_ESCAPE)) {
        st_.creditsT = -1;
        st_.chapter = -1;
        st_.steps.clear();
        if (veh::isDriving()) veh::exit(*this);
        mode_ = Mode::Menu;
    }
}

// Debug / screenshot helper: complete the next n steps as if F9 was pressed.
void Game::skipSteps(int n) {
    for (int i = 0; i < n && st_.chapter >= 0; ++i) {
        if (st_.cs.running()) st_.cs.finish();
        if (st_.step >= (int)st_.steps.size()) break;
        if (!st_.entered) {
            st_.entered = true;
            st_.itemMark = worldItems_.size();
            if (st_.steps[st_.step].enter) st_.steps[st_.step].enter();
            if (st_.cs.running()) st_.cs.finish();
        }
        int ch = st_.chapter, idx = st_.step;
        if (st_.steps[idx].skip) st_.steps[idx].skip();
        // a skipped step's undug targets would keep beeping forever: take them out of the ground
        for (size_t k = worldItems_.size(); k-- > std::min(st_.itemMark, worldItems_.size());)
            if (worldItems_[k].buried) worldItems_.erase(worldItems_.begin() + (long)k);
        Step::Fn fn = st_.steps[idx].complete;
        st_.step++;
        st_.entered = false;
        if (fn) fn();
        if (st_.cs.running()) st_.cs.finish();
        if (st_.chapter == ch && st_.step >= (int)st_.steps.size() && ch + 1 < story::chapterCount()) setChapter(ch + 1);
    }
}
