// Play-mode systems of Game: time, interactions, containers, inventory, HUD, sleep, delivery.
#include "ui/icons.h"
#include "game/critters.h"
#include "game/worldlife.h"
#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include "game/townlife.h"
#include "core/input.h"
#include "core/log.h"
#include "game/game.h"
#include "game/props.h"
#include "game/wildlife.h"
#include "vehicles/vehicles.h"
#include "ui/ui.h"
#include "world/noise.h"
#include "world/ocean.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::vec2;
using glm::vec3;

namespace {
constexpr float PI = 3.14159265f;
noise::Rng g_rng(9001);

bool isWearable(int id) { return id == IT_SCUBA || id == IT_MASKFINS || id == IT_WETSUIT; }
bool isHoldable(int id) {
    if (item(id).cat != ItemCat::Tool) return false;
    switch (id) {
        case IT_PHONE: case IT_NOTEBOOK: case IT_SCUBA: case IT_MASKFINS: case IT_WETSUIT: case IT_FIRSTAID:
        case IT_BANDAGE: case IT_SPLINT: case IT_TOOLKIT: case IT_JERRYCAN: case IT_CANTEEN: case IT_FIRESTARTER:
            return false;
        default: return true;
    }
}
ImU32 catColor(ItemCat c) { return icons::catColor((int)c); }
}  // namespace

// =============================================================================================
void Game::initGameplay() {
    vec3 fridge = structures::anchor("fridge"), locker = structures::anchor("locker");
    Container f{"Fridge", fridge, Inventory{"Fridge", 16, 60.f}};
    f.inv.add(IT_SANDWICH, 2);
    f.inv.add(IT_WATER, 4);
    f.inv.add(IT_SODA, 2);
    f.inv.add(IT_APPLE, 3);
    containers_.push_back(f);
    Container l{"Gear Lockers", locker, Inventory{"Gear Lockers", 24, 200.f}};
    l.inv.add(IT_MASKFINS);
    l.inv.add(IT_WETSUIT);
    l.inv.add(IT_KNIFE);
    l.inv.add(IT_FLASHLIGHT);
    l.inv.add(IT_TRASHBAG, 2);
    containers_.push_back(l);
    containers_.push_back({"Truck Bed", veh::get(veh::Truck).pos, Inventory{"Truck Bed", 30, 400.f}});  // index 2
    setupMarkers();
    phone_.onOrder = [this](const std::vector<std::pair<int, int>>& order, int total) {
        addMoney(-total, "QuickCart order");
        deliveryOrder_ = order;
        deliveryTimer_ = 30.f;  // game minutes
        phone_.receive(C_BANK, "QuickCart: order confirmed. Your driver is on the way!", stamp(), true);
    };
}

void Game::setupMarkers() {
    phone_.markers.clear();
    auto add = [&](vec3 p, const std::string& l, ImU32 c, char i) { phone_.markers.push_back({vec2(p.x, p.z), l, c, i}); };
    add(structures::anchor("front_door"), "Home", IM_COL32(60, 160, 255, 255), 'H');
    for (auto& b : structures::buildings()) {
        using structures::ShopKind;
        char icon = 0;
        ImU32 col = IM_COL32(230, 120, 40, 255);
        switch (b.shop) {
            case ShopKind::Grocery: icon = 'G'; col = IM_COL32(60, 180, 80, 255); break;
            case ShopKind::PawnShop: icon = '$'; col = IM_COL32(230, 180, 40, 255); break;
            case ShopKind::DiveShop: icon = 'D'; col = IM_COL32(30, 140, 230, 255); break;
            case ShopKind::BaitTackle: icon = 'B'; col = IM_COL32(240, 120, 30, 255); break;
            case ShopKind::GunShop: icon = 'R'; col = IM_COL32(110, 140, 60, 255); break;
            case ShopKind::Hardware: icon = 'T'; col = IM_COL32(200, 60, 60, 255); break;
            case ShopKind::Restaurant: icon = 'E'; col = IM_COL32(230, 80, 80, 255); break;
            case ShopKind::Police: icon = 'P'; col = IM_COL32(50, 80, 220, 255); break;
            case ShopKind::FishMarket: icon = 'F'; col = IM_COL32(60, 190, 200, 255); break;
            case ShopKind::Aquarium: icon = 'A'; col = IM_COL32(90, 90, 230, 255); break;
            case ShopKind::GasStation: icon = 'G'; col = IM_COL32(220, 40, 40, 255); break;
            case ShopKind::FlightSchool: icon = 'A'; col = IM_COL32(40, 160, 240, 255); break;
            default: break;
        }
        if (icon) add(b.door, b.name, col, icon);
    }
    add(structures::anchor("boat_ramp_top"), "Calder Marina - boat ramp", IM_COL32(30, 120, 220, 255), 'M');
}

void Game::startNewGame() {
    mode_ = Mode::Play;
    day_ = 1;
    env_.hours = 7.0f;
    env_.rain = 0;
    env_.storm = 0;
    env_.cloudCover = 0.2f;
    player_ = Player();
    player_.init(creatorLook_);
    player_.teleport(structures::anchor("bed") - vec3(0, 0.98f, 0), 0.f);
    player_.state = PState::Sleep;
    wakeTimer_ = 5.f;
    worldItems_.clear();
    paused_ = inventoryOpen_ = false;
    phone_.open = false;
    phone_.tasks = {"Get up and check your phone (Tab)"};
    garageOpen_ = garageTarget_ = 0;
    fx_.fade = 1.f;
    cam_.fov = 1.134f;
}

// =============================================================================================
void Game::addMoney(int amount, const std::string& why) {
    player_.money += amount;
    phone_.bank(why, amount);
    if (amount > 0) ui::toast("+" + ui::money(amount), why, ui::kGreen, 4.f);
}

bool Game::giveItem(int id, int n, float q, bool toast) {
    int got = player_.pouch.add(id, n, q);
    if (got > 0 && toast)
        ui::toast(std::string(item(id).name) + (got > 1 ? " x" + std::to_string(got) : ""), "Added to pouch", catColor(item(id).cat), 3.f);
    if (got < n) {
        dropItem(id, n - got, q, player_.pos + player_.forward() * 0.6f);
        ui::toast("Pouch full", "Dropped " + std::string(item(id).name) + " on the ground", ui::kRed, 4.f);
        return false;
    }
    return true;
}

void Game::dropItem(int id, int n, float q, const vec3& at) {
    WorldItem w;
    w.pos = vec3(at.x, std::max(world::height(at.x, at.z), structures::floorHeight(at.x, at.z, at.y + 0.5f)) + 0.03f, at.z);
    w.id = id;
    w.count = n;
    w.q = q;
    w.yaw = g_rng.range(0, 6.28f);
    worldItems_.push_back(w);
}

void Game::sleepUntil(float hour, bool skipDay) {
    sleepTarget_ = hour;
    sleepSkipDay_ = skipDay;
    sleepFade_ = 0.001f;
    player_.state = PState::Sleep;
    if (st_.onIsland) player_.teleport((st_.shelter ? st_.shelterPos : st_.stashPos) + vec3(0, 0.1f, -0.4f), 0.f);
    else player_.teleport(structures::anchor("bed") - vec3(0, 0.98f, 0), 0.f);
    player_.state = PState::Sleep;
}

// =============================================================================================
// The clock is paced by the story: early in a day's to-do list time crawls (you have work to do),
// and it speeds up as you get through it so the evening arrives when you are nearly done.
// Sunset and sunrise also run slower so the light changes gradually.
float Game::clockRate() const {
    float pace = 1.f;
    if (!st_.steps.empty() && !st_.onIsland) {
        float p = std::clamp((float)st_.step / std::max(1.f, (float)st_.steps.size() - 1.f), 0.f, 1.f);
        pace = 0.45f + 0.95f * p * p;  // 0.45x at the start of the day -> 1.4x on the last task
    }
    float e = env_.sunDir().y;
    float dusk = 1.f - 0.45f * std::clamp(1.f - std::abs(e + 0.03f) / 0.22f, 0.f, 1.f);  // golden hour / twilight at ~0.55x
    return timeScale_ * pace * dusk;
}

void Game::updateTime(float dt) {
    float minutes = dt * clockRate();
    env_.hours += minutes / 60.f;
    if (env_.hours >= 24.f) {
        env_.hours -= 24.f;
        ++day_;
    }
    if (deliveryTimer_ > 0) {
        deliveryTimer_ -= minutes;
        if (deliveryTimer_ <= 0) {
            vec3 door = structures::anchor("front_door") + vec3(0, 0, 1.2f);
            for (auto& [id, n] : deliveryOrder_) dropItem(id, n, 1.f, door + vec3(g_rng.range(-0.6f, 0.6f), 0, g_rng.range(-0.3f, 0.3f)));
            deliveryOrder_.clear();
            phone_.deliveryPending = false;
            phone_.receive(C_BANK, "QuickCart: your order was left at your front door. Enjoy!", stamp(), true);
        }
    }
}

void Game::updatePlay(float dt) {
    // ---- UI routing ----
    if (input::pressed(GLFW_KEY_ESCAPE)) {
        if (bigMap_) bigMap_ = false;
        else if (cookOpen_ != -2) cookOpen_ = -2;
        else if (phone_.open) phone_.open = false;
        else if (st_.shopOpen >= 0) st_.shopOpen = -1;
        else if (st_.craftOpen) st_.craftOpen = false;
        else if (inventoryOpen_) inventoryOpen_ = false;
        else if (openContainer_ >= 0) openContainer_ = -1;
        else paused_ = !paused_;
    }
    bool busy = sleepTarget_ >= 0 || wakeTimer_ > 0;
    if (!paused_ && !busy) {
        if (input::pressed(GLFW_KEY_TAB)) {
            phone_.open = !phone_.open;
            inventoryOpen_ = false;
            openContainer_ = -1;
        }
        if (input::pressed(GLFW_KEY_I)) {
            inventoryOpen_ = !inventoryOpen_;
            phone_.open = false;
            bigMap_ = false;
        }
        if (input::pressed(GLFW_KEY_M) && st_.shopOpen < 0 && !st_.craftOpen) {
            bigMap_ = !bigMap_;
            phone_.open = inventoryOpen_ = false;
            openContainer_ = -1;
        }
    }
    bool uiOpen = cookOpen_ != -2 || bigMap_ || phone_.open || inventoryOpen_ || openContainer_ >= 0 || paused_ || st_.shopOpen >= 0 || st_.craftOpen || st_.creditsT >= 0;
    input::setCaptured(!uiOpen && !busy);
    bool cutscene = st_.cs.running();
    if (bigMap_ || inventoryOpen_ || openContainer_ >= 0 || st_.shopOpen >= 0 || cookOpen_ != -2 || st_.craftOpen) {
        ui::hideOverlays();  // no prompts, toasts, hints or title cards over full menus
        ui::hideCard();
    }
    if (cutscene || st_.creditsT >= 0) ui::hideOverlays();  // no prompts, hints or phone cards over cinematics
    if (st_.creditsT >= 0) ui::hideCard();
    bool controls = !uiOpen && !busy && player_.state != PState::Cutscene && !cutscene;
    if (paused_) {
        pauseMenu();
        player_.updateCamera(cam_, 0.f, false);
        if (veh::isDriving()) veh::camera(cam_, 0.f, false);
        return;
    }

    float gm = dt * clockRate();
    updateTime(dt);
    updateStoryFlight(dt);
    player_.update(dt, gm, &vegetation_, controls && !veh::isDriving());
    player_.updateCamera(cam_, dt, controls && !veh::isDriving());
    veh::camera(cam_, dt, controls);
    if (cutscene) {
        st_.cs.update(cam_, fx_, dt);
        for (auto& s : st_.schools) s.t += dt;  // fish keep swimming during cutscenes
        if (st_.dreamVM) {  // dive mask: dark rounded frame, faint fogging on each exhale
            ImDrawList* bg = ImGui::GetBackgroundDrawList();
            ImVec2 ds = ImGui::GetIO().DisplaySize;
            float e = std::max(0.f, std::sin((st_.dreamBreath - 0.5f) * 2.f * 3.14159f));
            ImU32 dark = IM_COL32(0, 0, 0, 235), clear = IM_COL32(0, 0, 0, 0);
            float w = ds.x * 0.075f, h = ds.y * 0.1f;
            bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(w, ds.y), dark, clear, clear, dark);
            bg->AddRectFilledMultiColor(ImVec2(ds.x - w, 0), ImVec2(ds.x, ds.y), clear, dark, dark, clear);
            bg->AddRectFilledMultiColor(ImVec2(0, ds.y - h), ImVec2(ds.x, ds.y), clear, clear, dark, dark);
            bg->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(ds.x, h * 0.7f), dark, dark, clear, clear);
            if (e > 0.01f) bg->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(200, 220, 230, (int)(e * 18.f)));
        }
        drawHUD();
        drawCredits(dt);
        return;
    }
    if (st_.creditsT >= 0) {
        drawCredits(dt);
        return;
    }

    // ---- wake-up sequence (eyes blinking open) ----
    if (wakeTimer_ > 0) {
        wakeTimer_ -= dt;
        float t = 5.f - wakeTimer_;
        fx_.fade = std::max(0.f, 1.f - t * 0.8f);
        float b = 1.f;
        if (t > 1.0f) b = 0.5f + 0.5f * std::cos((t - 1.f) * 6.0f);
        if (t > 3.2f) b = std::max(0.f, 1.f - (t - 3.2f) * 1.5f) * (0.5f + 0.5f * std::cos((t - 1.f) * 6.0f));
        fx_.blink = std::clamp(b, 0.f, 1.f);
        // camera looks at the ceiling from the bed
        cam_.pos = structures::anchor("bed") + vec3(0, 0.35f, -0.35f);
        cam_.yaw = 0.f;
        cam_.pitch = 1.1f - std::max(0.f, t - 3.f) * 0.4f;
        if (wakeTimer_ <= 0) {
            fx_.blink = 0;
            fx_.fade = 0;
            player_.teleport(structures::anchor("wake"), structures::anchorYaw("wake"));
            player_.camYaw = PI;
            ui::titleCard("Day " + std::to_string(day_), day_ == 1 ? "Port Calder" : "", 4.5f);
        }
        return;
    }

    // ---- sleeping ----
    if (sleepTarget_ >= 0) {
        if (sleepFade_ < 1.f) {
            sleepFade_ = std::min(1.f, sleepFade_ + dt / 1.5f);
            fx_.fade = sleepFade_;
            if (sleepFade_ >= 1.f) {
                updateStory(0.f);  // sleep steps advance the chapter here
                if (sleepTarget_ < 0) return;
                float from = env_.hours;
                float slept = sleepTarget_ - from;
                if (slept <= 0 || sleepSkipDay_) slept += 24.f * (slept <= 0 ? 1.f : 0.f);
                if (sleepTarget_ <= from) ++day_;
                env_.hours = sleepTarget_;
                player_.needs.energy = std::min(100.f, player_.needs.energy + slept * 12.f);
                player_.needs.hunger = std::max(5.f, player_.needs.hunger - slept * 3.5f);
                player_.needs.thirst = std::max(5.f, player_.needs.thirst - slept * 4.5f);
                player_.needs.health = std::min(100.f, player_.needs.health + slept * 4.f);
                player_.needs.wet = 0;
                sleepTarget_ = -1;
                wakeTimer_ = st_.onIsland ? 0.f : 5.f;
                if (st_.onIsland) player_.state = PState::Walk;
                fx_.fade = 1;
            }
        }
        return;
    }

    // ---- tool hotkeys ----
    if (controls) {
        if (input::pressed(GLFW_KEY_Q)) {
            std::vector<int> tools;
            for (auto& s : player_.pouch.s)
                if (isHoldable(s.id) && std::find(tools.begin(), tools.end(), s.id) == tools.end()) tools.push_back(s.id);
            if (!tools.empty()) {
                auto it = std::find(tools.begin(), tools.end(), player_.equipped);
                player_.equipped = (it == tools.end() || it + 1 == tools.end()) ? tools.front() : *(it + 1);
                ui::toast(item(player_.equipped).name, "Equipped", ui::kAccent, 1.5f);
            }
        }
        if (input::pressed(GLFW_KEY_H)) player_.equipped = IT_NONE;
        if (input::pressed(GLFW_KEY_F)) {
            if (player_.pouch.has(IT_FLASHLIGHT) || player_.pouch.has(IT_PHONE)) player_.flashlightOn = !player_.flashlightOn;
        }
    }
    if (player_.equipped != IT_NONE && !player_.pouch.has(player_.equipped)) player_.equipped = IT_NONE;

    // ---- interactions ----
    interactions_.clear();
    veh::update(*this, dt, controls);
    wildlife::update(*this, dt, player_.pos, true);
    critters::update(*this, dt, player_.pos, st_.onIsland, !st_.cs.running() && st_.creditsT < 0);
    townlife::update(*this, dt, !st_.onIsland && st_.chapter >= 1, !st_.cs.running() && st_.creditsT < 0);
    worldlife::update(dt, player_.pos, !st_.onIsland && st_.chapter >= 1, veh::driving() == veh::Plane, !st_.cs.running() && st_.creditsT < 0);
    updateStory(dt);
    // autosave whenever a story step completes (or a chapter starts)
    if (st_.chapter >= 0 && (st_.chapter != savedChapter_ || st_.step != savedStep_) && !st_.cs.running() && shotView_.empty()) saveGame(0, true);
    updateActivities(dt, controls);
    if (!veh::isDriving()) {
        homeInteractions();
        worldItemInteractions();
    }
    pickInteraction();
    if (controls && !veh::isDriving() && bestInteraction_ >= 0 && input::pressed(GLFW_KEY_E)) {
        Interaction it = interactions_[bestInteraction_];
        if (it.enabled && it.act) it.act();
    }
    // garage door animation
    garageOpen_ += std::clamp(garageTarget_ - garageOpen_, -dt * 0.5f, dt * 0.5f);
    // dive bubbles
    if (player_.state == PState::Dive && g_rng.f() < dt * 3.f) particles_.bubbles(player_.head() + vec3(0, 0.1f, 0), 3);
    updateNeedsFx(dt);
    // ---- UI ----
    drawHUD();
    veh::drawHUD();
    drawActivityHUD();
    ui::toastInset(phone_.open ? 400.f : 0.f);
    phone_.draw(player_, dt, clockText(), day_);
    if (inventoryOpen_) drawInventory();
    if (bigMap_) phone_.drawBigMap(player_, bigMap_);
    drawCooking();
    if (iconSheet_) {  // debug contact sheet of every item icon (shot view "iconsheet")
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImGui::GetIO().DisplaySize);
        ImGui::Begin("##icons", nullptr, ImGuiWindowFlags_NoDecoration);
        for (int id = 1; id < IT_COUNT; ++id) {
            if (id % 16 != 1) ImGui::SameLine();
            ImGui::BeginGroup();
            icons::image(id, 72);
            ImGui::PushFont(ui::font(ui::F_SMALL));
            ImGui::Text("%d %.9s", id, item(id).name);
            ImGui::PopFont();
            ImGui::EndGroup();
        }
        ImGui::End();
    }
    drawBeacons();
    if (openContainer_ >= 0) drawContainer();
    drawShop();
    drawCrafting();
    if (player_.needs.health <= 0) {
        ui::titleCard("You passed out", st_.onIsland ? "You came to back at camp" : "Someone found you and took you home", 5.f);
        player_.needs.health = 40;
        player_.needs.hunger = std::max(player_.needs.hunger, 30.f);
        player_.needs.thirst = std::max(player_.needs.thirst, 30.f);
        player_.needs.breath = 1;
        int fee = st_.onIsland ? 0 : std::min(player_.money, 250);
        if (fee > 0) addMoney(-fee, "Hospital bill");
        sleepUntil(std::fmod(env_.hours + 6.f, 24.f), false);
    }
}

// =============================================================================================
void Game::homeInteractions() {
    const vec3& p = player_.pos;
    // truck bed: walk up to either side of the bed and press E
    static float sinceDrive = 0;  // don't open the bed with the same E press that got you out of the truck
    sinceDrive = veh::isDriving() ? 0.f : sinceDrive + 1.f / 60.f;
    if (containers_.size() > 2 && !veh::isDriving() && sinceDrive > 0.75f) {
        const veh::Vehicle& t = veh::get(veh::Truck);
        vec3 fwd(-std::sin(t.yaw), 0, -std::cos(t.yaw)), right(-fwd.z, 0, fwd.x);
        vec3 bed = t.pos - fwd * 1.55f + vec3(0, 0.9f, 0);
        containers_[2].pos = bed;
        float side = glm::dot(player_.pos - bed, right) >= 0 ? 1.f : -1.f;
        bool behindCab = glm::dot(player_.pos - t.pos, fwd) < -0.7f;  // standing by the bed, not by the doors
        if (t.present && behindCab) {
            Interaction i{bed + right * (1.05f * side), 1.6f, "Open truck bed", [this] { openContainer_ = 2; }};
            i.priority = 1.f;
            interact(i);
        }
    }
    if (glm::length(vec2(p.x - 615.f, p.z + 912.f)) > 40.f) return;
    // bed
    {
        bool night = env_.hours >= 20.f || env_.hours < 5.f;
        bool tired = player_.needs.energy < 45.f;
        Interaction i;
        i.pos = structures::anchor("bed");
        i.radius = 1.8f;
        if (night || tired) {
            i.text = "Sleep until morning";
            i.act = [this] { sleepUntil(7.f, true); };
        } else {
            i.text = "Nap (2 hours)";
            i.act = [this] { sleepUntil(std::fmod(env_.hours + 2.f, 24.f), false); };
        }
        interact(i);
    }
    // fridge
    interact({structures::anchor("fridge") + vec3(0, 1.f, 0), 1.6f, "Open fridge", [this] { openContainer_ = 0; }});
    // lockers
    interact({structures::anchor("locker") + vec3(0, 1.f, 0), 1.8f, "Open gear lockers", [this] { openContainer_ = 1; }});
    // stove: breakfast once per morning
    {
        bool morning = env_.hours >= 5.f && env_.hours < 11.f && breakfastDay_ != day_;
        Interaction i{structures::anchor("stove") + vec3(0, 1.f, 0), 1.6f, morning ? "Cook breakfast" : "Stove (breakfast is 5-11 am)", nullptr, morning};
        i.act = [this] {
            breakfastDay_ = (float)day_;
            particles_.smoke(structures::anchor("stove") + vec3(0, 1.1f, 0), 0.4f, 12, vec3(0.8f));
            giveItem(IT_BREAKFAST, 1);
            ui::hint("Open your inventory with I and eat it. A full stomach drains slower and keeps your health up.");
        };
        interact(i);
    }
    // kitchen tap
    interact({vec3(612.5f, 7.f, -914.4f), 1.4f, "Drink tap water", [this] {
                  player_.needs.thirst = std::min(100.f, player_.needs.thirst + 35.f);
                  player_.body.playUpper(Anim::Drink, 0.15f);
              }});
    // garage door (inside and outside)
    for (vec3 at : {structures::anchor("garage_inside"), structures::anchor("garage_door")}) {
        interact({at + vec3(0, 1.f, 0), 2.2f, garageTarget_ > 0.5f ? "Close garage door" : "Open garage door",
                  [this] { garageTarget_ = garageTarget_ > 0.5f ? 0.f : 1.f; }});
    }
}

void Game::worldItemInteractions() {
    for (size_t k = 0; k < worldItems_.size(); ++k) {
        WorldItem& w = worldItems_[k];
        if (w.buried) continue;
        if (glm::length(w.pos - player_.pos) > 3.f) continue;
        std::string name = item(w.id).name;
        if (w.count > 1) name += " x" + std::to_string(w.count);
        Interaction i;
        i.pos = w.pos + vec3(0, 0.3f, 0);
        i.radius = 1.6f;
        i.text = "Pick up " + name;
        i.act = [this, k] {
            if (k >= worldItems_.size()) return;
            WorldItem w2 = worldItems_[k];
            int got = player_.pouch.add(w2.id, w2.count, w2.q);
            if (got > 0) {
                ui::toast(std::string(item(w2.id).name) + (got > 1 ? " x" + std::to_string(got) : ""), "Added to pouch",
                          catColor(item(w2.id).cat), 3.f);
                player_.body.play(Anim::Pickup, 0.15f);
            }
            if (got >= w2.count) worldItems_.erase(worldItems_.begin() + k);
            else {
                worldItems_[k].count -= got;
                ui::toast("Pouch full", "Make room: store things in the truck or lockers.", ui::kRed, 4.f);
            }
        };
        interact(i);
    }
}

void Game::pickInteraction() {
    bestInteraction_ = -1;
    float best = 1e9f;
    vec3 eye = player_.pos + vec3(0, 1.2f, 0);
    vec3 look = player_.aimDir();
    for (int k = 0; k < (int)interactions_.size(); ++k) {
        const Interaction& i = interactions_[k];
        vec3 d = i.pos - eye;
        float horiz = glm::length(vec2(d.x, d.z));
        if (horiz > i.radius || std::abs(d.y) > 2.2f) continue;
        float facing = glm::dot(glm::normalize(vec3(d.x, 0, d.z) + vec3(1e-4f)), glm::normalize(vec3(look.x, 0, look.z) + vec3(1e-4f)));
        float score = horiz - facing * 0.8f - i.priority;
        if (score < best) {
            best = score;
            bestInteraction_ = k;
        }
    }
    if (bestInteraction_ >= 0 && !phone_.open && !inventoryOpen_ && openContainer_ < 0 && st_.shopOpen < 0 && !st_.craftOpen) {
        const Interaction& i = interactions_[bestInteraction_];
        ui::prompt(i.key, i.text, i.enabled);
    }
}

void Game::submitWorldItems() {
    for (auto& w : worldItems_) {
        if (w.buried) continue;
        if (glm::length(w.pos - cam_.pos) > 120.f) continue;
        DrawItem d;
        d.world = true;
        d.mesh = props::item(w.id);
        float s = props::groundScale(w.id);
        float lift = (d.mesh->bmax.y - d.mesh->bmin.y) * 0.5f * s;
        bool lying = item(w.id).cat == ItemCat::Tool || isFish(w.id) || w.id == IT_STICK || w.id == IT_LOG || w.id == IT_BAMBOO;
        glm::mat4 m = glm::translate(glm::mat4(1), w.pos + vec3(0, lying ? std::min(lift, 0.06f) : lift, 0)) * glm::rotate(glm::mat4(1), w.yaw, vec3(0, 1, 0));
        if (isFish(w.id)) m = m * glm::rotate(glm::mat4(1), PI * 0.5f, vec3(0, 0, 1));
        d.model = m * glm::scale(glm::mat4(1), vec3(s));
        props::drawItem(list_, w.id, d.model);
    }
}

// =============================================================================================
void Game::useItem(int slot) {
    if (slot < 0 || slot >= (int)player_.pouch.s.size()) return;
    int id = player_.pouch.s[slot].id;
    const ItemDef& d = item(id);
    Needs& n = player_.needs;
    if (id == IT_COCONUT) {
        if (!player_.pouch.has(IT_KNIFE) && !player_.pouch.has(IT_HATCHET) && !player_.pouch.has(IT_STONE_KNIFE) && !player_.pouch.has(IT_MACHETE)) {
            ui::toast("Can't open it", "You need a knife or a hatchet.", ui::kRed, 3.f);
            return;
        }
        player_.pouch.removeAt(slot, 1);
        giveItem(IT_COCONUT_OPEN, 1, 1.f, false);
        giveItem(IT_COCONUT_SHELL, 1, 1.f, false);
        return;
    }
    if (isEdible(id)) {
        n.hunger = std::min(100.f, n.hunger + d.hunger);
        n.thirst = std::clamp(n.thirst + d.thirst, 0.f, 100.f);
        n.energy = std::min(100.f, n.energy + d.energy);
        if (d.sickness > 0 && g_rng.f() < d.sickness) {
            n.sickness = std::min(1.f, n.sickness + 0.7f);
            ui::toast("Food poisoning", "Your stomach turns. Cook your food next time.", ui::kRed, 5.f);
        }
        player_.body.playUpper(item(id).cat == ItemCat::Drink ? Anim::Drink : Anim::Eat, 0.15f);
        player_.pouch.removeAt(slot, 1);
        return;
    }
    switch (id) {
        case IT_FIRSTAID:
            n.health = std::min(100.f, n.health + 45.f);
            n.bleeding = 0;
            player_.pouch.removeAt(slot, 1);
            ui::toast("First aid", "Wounds dressed.", ui::kGreen, 3.f);
            break;
        case IT_BANDAGE:
            n.bleeding = 0;
            n.health = std::min(100.f, n.health + 6.f);
            player_.pouch.removeAt(slot, 1);
            break;
        case IT_SCUBA: player_.wearScuba = !player_.wearScuba; break;
        case IT_MASKFINS: player_.wearFins = !player_.wearFins; break;
        case IT_WETSUIT:
            player_.setOutfit(player_.look.outfit == Outfit::Wetsuit ? creatorLook_.outfit : Outfit::Wetsuit);
            break;
        default:
            if (isHoldable(id)) player_.equipped = player_.equipped == id ? IT_NONE : id;
            break;
    }
}

void Game::updateNeedsFx(float dt) {
    const Needs& n = player_.needs;
    float low = 0;
    low = std::max(low, (15.f - n.hunger) / 15.f);
    low = std::max(low, (15.f - n.thirst) / 15.f);
    low = std::max(low, (12.f - n.energy) / 12.f);
    fx_.needs = glm::mix(fx_.needs, std::clamp(low, 0.f, 1.f) * 0.8f, 1.f - std::exp(-2.f * dt));
    float hurt = std::clamp((35.f - n.health) / 35.f, 0.f, 1.f);
    if (player_.state == PState::Dive && n.breath < 0.25f && !(player_.wearScuba && n.tankAir > 0)) hurt = std::max(hurt, 1.f - n.breath * 4.f);
    fx_.damage = glm::mix(fx_.damage, hurt * (0.75f + 0.25f * std::sin(time_ * 6.f)) + player_.landedHard, 1.f - std::exp(-4.f * dt));
    fx_.aberration = glm::mix(fx_.aberration, n.sickness * 0.6f + hurt * 0.3f, 1.f - std::exp(-2.f * dt));
    // micro-sleeps when exhausted
    static float blinkT = 0;
    if (n.energy < 8.f) {
        blinkT += dt;
        fx_.blink = std::max(0.f, std::sin(blinkT * 0.9f)) > 0.97f ? 1.f : fx_.blink * std::exp(-6.f * dt);
    } else if (wakeTimer_ <= 0)
        fx_.blink *= std::exp(-8.f * dt);
    if (sleepTarget_ < 0 && wakeTimer_ <= 0) fx_.fade = std::max(0.f, fx_.fade - dt * 1.5f);
    fx_.lensRain = (player_.state == PState::Swim ? 0.6f : 0.f) + env_.rain * 0.5f;
}

// =============================================================================================
// =============================================================================================
void Game::drawInventory() {
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ui::hideCard();
    float W = std::min(1180.f, ds.x - 60), H = std::min(760.f, ds.y - 60);
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::Begin("##inv", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    Inventory& inv = player_.pouch;
    const Needs& n = player_.needs;
    // ---- header: title, capacity, needs ----
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted("Inventory");
    ImGui::PopFont();
    ImGui::SameLine(220);
    {
        ImGui::BeginGroup();
        ImGui::Text("Pouch  %d / %d slots      %.1f / %.0f kg", (int)inv.s.size(), inv.slots, inv.weight(), inv.maxWeight);
        float wf = inv.weight() / inv.maxWeight;
        ImGui::PushStyleColor(ImGuiCol_PlotHistogram, wf > 0.9f ? ImVec4(0.9f, 0.3f, 0.25f, 1) : ImVec4(0.25f, 0.65f, 0.85f, 1));
        ImGui::ProgressBar(wf, ImVec2(300, 6), "");
        ImGui::PopStyleColor();
        ImGui::EndGroup();
    }
    ImGui::SameLine(W - 430);
    {
        auto need = [&](const char* label, float v, ImVec4 col) {
            ImGui::BeginGroup();
            ImGui::PushFont(ui::font(ui::F_SMALL));
            ImGui::TextColored(col, "%s %d", label, (int)v);
            ImGui::PopFont();
            ImGui::PushStyleColor(ImGuiCol_PlotHistogram, col);
            ImGui::ProgressBar(v / 100.f, ImVec2(92, 5), "");
            ImGui::PopStyleColor();
            ImGui::EndGroup();
            ImGui::SameLine(0, 12);
        };
        need("HEALTH", n.health, ImVec4(0.93f, 0.33f, 0.3f, 1));
        need("FOOD", n.hunger, ImVec4(0.95f, 0.67f, 0.28f, 1));
        need("WATER", n.thirst, ImVec4(0.34f, 0.71f, 0.98f, 1));
        need("ENERGY", n.energy, ImVec4(0.94f, 0.84f, 0.35f, 1));
        ImGui::NewLine();
    }
    ImGui::Spacing();
    // ---- category tabs ----
    static int tab = 0;
    const char* tabs[] = {"All", "Food & Drink", "Tools & Gear", "Fish", "Treasure", "Materials", "Other"};
    auto inTab = [&](int id) {
        ItemCat c = item(id).cat;
        switch (tab) {
            case 1: return c == ItemCat::Food || c == ItemCat::Drink || id == IT_COCONUT;
            case 2: return c == ItemCat::Tool || c == ItemCat::Ammo || c == ItemCat::Bait;
            case 3: return c == ItemCat::Fish;
            case 4: return c == ItemCat::Treasure;
            case 5: return c == ItemCat::Material;
            case 6: return c == ItemCat::Trash || c == ItemCat::Quest;
            default: return true;
        }
    };
    for (int t = 0; t < 7; ++t) {
        int cnt = 0;
        for (auto& s : inv.s) {
            int keep = tab;
            tab = t;
            cnt += inTab(s.id) ? 1 : 0;
            tab = keep;
        }
        char lbl[48];
        std::snprintf(lbl, sizeof lbl, "%s  %d", tabs[t], cnt);
        bool on = tab == t;
        ImGui::PushStyleColor(ImGuiCol_Button, on ? ImVec4(0.16f, 0.52f, 0.72f, 1) : ImVec4(0.14f, 0.18f, 0.24f, 1));
        if (ImGui::Button(lbl, ImVec2(0, 30))) tab = t;
        ImGui::PopStyleColor();
        ImGui::SameLine();
    }
    ImGui::NewLine();
    if (tab == 1) {
        ImGui::PushFont(ui::font(ui::F_SMALL));
        ImGui::TextColored(ImVec4(0.75f, 0.85f, 0.95f, 1), "Eat when FOOD is low, drink when WATER is low. Raw meat, fish and crab must be cooked first (stove at home, or a campfire).");
        ImGui::PopFont();
    }
    // ---- item grid ----
    ImGui::BeginChild("##grid", ImVec2(W - 300, -4), ImGuiChildFlags_None);
    int useSlot = -1, dropSlot = -1, bagSlot = -1, shown = 0;
    float availW = ImGui::GetContentRegionAvail().x;
    for (int k = 0; k < (int)inv.s.size(); ++k) {
        const Stack& s = inv.s[k];
        if (!inTab(s.id)) continue;
        const ItemDef& d = item(s.id);
        char l1[96] = "", l2[96] = "";
        unsigned c1 = IM_COL32(170, 185, 200, 255), c2 = IM_COL32(150, 160, 170, 255);
        if (isEdible(s.id)) {
            int o = 0;
            if (d.hunger > 0) o += std::snprintf(l1 + o, sizeof l1 - o, "+%d food  ", (int)d.hunger);
            if (d.thirst != 0) o += std::snprintf(l1 + o, sizeof l1 - o, "%+d water  ", (int)d.thirst);
            if (d.energy > 0) std::snprintf(l1 + o, sizeof l1 - o, "+%d energy", (int)d.energy);
            c1 = IM_COL32(140, 225, 150, 255);
            if (d.sickness > 0) {
                std::snprintf(l2, sizeof l2, "%s", d.cat == ItemCat::Drink ? "Unsafe: boil it first" : "Raw: cook it first!");
                c2 = IM_COL32(240, 110, 90, 255);
            }
        } else if (isFish(s.id)) {
            std::snprintf(l1, sizeof l1, "%.1f kg  ~%s", d.weight * s.q, ui::money((int)(d.value * s.q)).c_str());
            std::snprintf(l2, sizeof l2, "Sell in town, or cook it");
        } else {
            std::snprintf(l1, sizeof l1, "%s", catName(d.cat));
            if (d.value > 0 && d.cat != ItemCat::Tool) std::snprintf(l2, sizeof l2, "Worth ~%s", ui::money(d.value).c_str()), c2 = IM_COL32(255, 210, 110, 255);
        }
        bool worn = (s.id == IT_SCUBA && player_.wearScuba) || (s.id == IT_MASKFINS && player_.wearFins) ||
                    (s.id == IT_WETSUIT && player_.look.outfit == Outfit::Wetsuit);
        if (s.id == player_.equipped) std::snprintf(l2, sizeof l2, "In your hands"), c2 = ui::kGold;
        if (worn) std::snprintf(l2, sizeof l2, "Wearing"), c2 = ui::kGold;
        const char* act = nullptr;
        if (isEdible(s.id)) act = d.cat == ItemCat::Drink ? (d.sickness > 0 ? "Drink anyway" : "Drink") : (d.sickness > 0 ? "Eat raw" : "Eat");
        else if (s.id == IT_COCONUT) act = "Open (knife)";
        else if (isWearable(s.id)) act = worn ? "Take off" : "Wear";
        else if (isHoldable(s.id)) act = s.id == player_.equipped ? "Put away" : "Equip";
        else if (s.id == IT_FIRSTAID || s.id == IT_BANDAGE) act = "Use";
        icons::CardBtn b[3];
        int nb = 0;
        int idxAct = -1, idxBag = -1, idxDrop = -1;
        if (act) idxAct = nb, b[nb++] = {act, true, d.sickness <= 0};
        else {
            const char* info = s.id == IT_PHONE ? "Open with Tab" : d.cat == ItemCat::Bait ? "Bait for the rod" : d.cat == ItemCat::Ammo ? "Used by the gun" : d.cat == ItemCat::Material ? "For crafting (C)" : d.cat == ItemCat::Treasure ? "Sell at the pawn shop" : d.cat == ItemCat::Quest ? "Story item" : "Keep it";
            idxAct = -2, b[nb++] = {info, false, false};
        }
        if (isTrash(s.id)) idxBag = nb, b[nb++] = {"To bag", true, false};
        if (s.id != IT_PHONE) idxDrop = nb, b[nb++] = {"Drop", true, false};
        icons::gridNext(shown, 156.f, availW);
        int c = icons::card(k, s.id, s.count, d.name, l1, c1, l2, c2, b, nb, catColor(d.cat), s.id == player_.equipped || worn);
        if (c >= 0 && c == idxAct) useSlot = k;
        if (c >= 0 && c == idxBag) bagSlot = k;
        if (c >= 0 && c == idxDrop) dropSlot = k;
        ++shown;
    }
    if (shown == 0) ImGui::TextDisabled(inv.s.empty() ? "Your pouch is empty." : "Nothing in this category.");
    ImGui::EndChild();
    if (useSlot >= 0) useItem(useSlot);
    if (dropSlot >= 0) {
        Stack s = inv.s[dropSlot];
        inv.removeAt(dropSlot, s.count);
        if (s.id == player_.equipped && !inv.has(s.id)) player_.equipped = IT_NONE;
        dropItem(s.id, s.count, s.q, player_.pos + player_.forward() * 0.7f);
    }
    if (bagSlot >= 0) {
        if (!player_.pouch.has(IT_TRASHBAG)) ui::toast("No trash bag", "Buy one at Calder Market or Deep Blue ($3).", ui::kRed, 3.f);
        else {
            Stack s = inv.s[bagSlot];
            int got = player_.trashBag.add(s.id, s.count);
            inv.removeAt(bagSlot, got);
            if (got < s.count) ui::toast("Trash bag full", "Empty it in a trash bin (E at the bin).", ui::kRed, 3.f);
        }
    }
    // ---- side panel: worn gear, trash bag, tips ----
    ImGui::SameLine();
    ImGui::BeginChild("##side", ImVec2(0, -4), ImGuiChildFlags_Borders);
    ImGui::PushFont(ui::font(ui::F_BOLD));
    ImGui::TextUnformatted("Wearing");
    ImGui::PopFont();
    bool anyWorn = false;
    auto wornRow = [&](int id, bool on) {
        if (!on) return;
        anyWorn = true;
        icons::image(id, 40);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(item(id).name);
    };
    wornRow(IT_SCUBA, player_.wearScuba);
    wornRow(IT_MASKFINS, player_.wearFins);
    wornRow(IT_WETSUIT, player_.look.outfit == Outfit::Wetsuit);
    if (player_.equipped) wornRow(player_.equipped, true);
    if (!anyWorn) ImGui::TextDisabled("Nothing special.");
    ImGui::Separator();
    ImGui::PushFont(ui::font(ui::F_BOLD));
    ImGui::Text("Trash bag  %d / %d", (int)player_.trashBag.s.size(), player_.trashBag.slots);
    ImGui::PopFont();
    if (player_.trashBag.s.empty()) ImGui::TextDisabled("Empty.");
    for (auto& s : player_.trashBag.s) {
        icons::image(s.id, 32);
        ImGui::SameLine();
        ImGui::AlignTextToFramePadding();
        ImGui::Text("%s x%d", item(s.id).name, s.count);
    }
    ImGui::Separator();
    ImGui::PushFont(ui::font(ui::F_SMALL));
    ImGui::TextWrapped("Hover a picture for details.\nQ cycles held tools, H puts them away.\nFull? Store things in the truck bed, the garage lockers or the fridge.");
    ImGui::PopFont();
    ImGui::SetCursorPosY(ImGui::GetWindowHeight() - 44);
    if (ImGui::Button("Close  (I / Esc)", ImVec2(-1, 34))) inventoryOpen_ = false;
    ImGui::EndChild();
    ImGui::End();
}

void Game::drawContainer() {
    if (openContainer_ < 0 || openContainer_ >= (int)containers_.size()) return;
    Container& c = containers_[openContainer_];
    if (glm::length(c.pos - player_.pos) > 4.f) {
        openContainer_ = -1;
        return;
    }
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ui::hideCard();
    float W = std::min(1200.f, ds.x - 60), H = std::min(720.f, ds.y - 60);
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::Begin("##cont", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    auto panel = [&](Inventory& from, Inventory& to, const char* title, const char* verb, int id) {
        ImGui::BeginChild(id == 0 ? "##a" : "##b", ImVec2((W - 30) * 0.5f, -50), ImGuiChildFlags_Borders);
        ImGui::PushFont(ui::font(ui::F_BOLD));
        ImGui::TextUnformatted(title);
        ImGui::PopFont();
        ImGui::SameLine();
        ImGui::TextDisabled("   %d/%d slots   %.1f/%.0f kg", (int)from.s.size(), from.slots, from.weight(), from.maxWeight);
        ImGui::Separator();
        int move = -1, moveAll = -1;
        float availW = ImGui::GetContentRegionAvail().x;
        for (int k = 0; k < (int)from.s.size(); ++k) {
            const Stack& s = from.s[k];
            icons::CardBtn b[2] = {{verb, s.id != IT_PHONE, true}, {"All", s.id != IT_PHONE && s.count > 1, false}};
            icons::gridNext(k, 140.f, availW);
            char l1[48] = "";
            if (isFish(s.id)) std::snprintf(l1, sizeof l1, "%.1f kg", item(s.id).weight * s.q);
            else std::snprintf(l1, sizeof l1, "%s", catName(item(s.id).cat));
            int r = icons::card(k + id * 1000, s.id, s.count, item(s.id).name, l1, IM_COL32(170, 185, 200, 255), "", 0, b, s.count > 1 ? 2 : 1,
                                catColor(item(s.id).cat), false, 140.f);
            if (r == 0) move = k;
            if (r == 1) moveAll = k;
        }
        if (from.s.empty()) ImGui::TextDisabled("Empty.");
        ImGui::EndChild();
        int m = move >= 0 ? move : moveAll;
        if (m >= 0) {
            Stack s = from.s[m];
            int want = moveAll >= 0 ? s.count : 1;
            int got = to.add(s.id, want, s.q);
            from.removeAt(m, got);
            if (got < want) ui::toast("No room", std::string(to.name) + " is full.", ui::kRed, 3.f);
            if (&from == &player_.pouch && s.id == player_.equipped && !player_.pouch.has(s.id)) player_.equipped = IT_NONE;
        }
    };
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted(c.name.c_str());
    ImGui::PopFont();
    panel(player_.pouch, c.inv, "Your pouch", "Store >", 0);
    ImGui::SameLine();
    panel(c.inv, player_.pouch, c.name.c_str(), "< Take", 1);
    if (ImGui::Button("Close (Esc)", ImVec2(180, 34))) openContainer_ = -1;
    ImGui::End();
}

// Light pillars (additive billboards from the particle shader) standing over the objective and the
// player's own map pin, so a destination can be seen from the road; they fade out close up.
void Game::drawBeacons() {
    if (st_.cs.running() || st_.creditsT >= 0) return;
    vec3 me = veh::isDriving() ? veh::get((veh::Kind)veh::driving()).pos : player_.pos;
    auto pillar = [&](vec2 p, glm::vec4 col) {
        float d = glm::length(p - vec2(me.x, me.z));
        if (d < 25.f || d > 2500.f) return;
        float fade = std::clamp((d - 25.f) / 40.f, 0.f, 1.f);
        float g = std::max(world::height(p.x, p.y), 0.f);
        g = std::max(g, structures::floorHeight(p.x, p.y, g + 3.f));
        float w = std::clamp(d * 0.012f, 1.2f, 14.f);
        for (int k = 0; k < 28; ++k) {
            float t = k / 27.f;
            float h = t * t * 140.f;
            float a = fade * (1.f - t) * (0.55f + 0.1f * std::sin(time_ * 3.f + k));
            particles_.addFrame(vec3(p.x, g + h, p.y), w * (1.f + t * 0.5f), glm::vec4(vec3(col) * a, 0.f), PShape::Soft, 0, 0, 1.f);
        }
    };
    if (phone_.hasWaypoint) pillar(phone_.waypoint, glm::vec4(0.75f, 0.35f, 1.f, 1));
    if (phone_.hasPin) {
        pillar(phone_.pin, glm::vec4(1.f, 0.75f, 0.2f, 1));
        if (glm::length(phone_.pin - vec2(me.x, me.z)) < 20.f) {
            phone_.hasPin = false;
            ui::toast("You've arrived", phone_.pinLabel, ui::kGold, 3.f);
        }
    }
}
