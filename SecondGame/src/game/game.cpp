#include "ui/icons.h"
#include "game/critters.h"
#include "game/worldlife.h"
#include "game/townlife.h"
#include "core/audio.h"
#include "game/game.h"

#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <filesystem>
#include <glm/gtc/matrix_transform.hpp>

#include "core/input.h"
#include "core/log.h"
#include "core/paths.h"
#include "core/screenshot.h"
#include "game/props.h"
#include "game/wildlife.h"
#include "game/story.h"
#include "vehicles/vehicles.h"
#include "gfx/model.h"
#include "ui/ui.h"
#include "world/ocean.h"
#include "world/structures.h"
#include "world/worldgen.h"

void Game::init(GLFWwindow* win) {
    win_ = win;
    int w, h;
    glfwGetFramebufferSize(win, &w, &h);
    ui::init();
    audio::init(false);
    renderer_.init(w, h);
    terrain_.init();
    particles_.init();
    structures::init();  // before vegetation: trees avoid buildings and roads
    for (const auto& b : structures::interiors()) renderer_.indoors.push_back({b.min, b.max});
    if (const char* dv = std::getenv("DC_DV")) renderer_.settings.debugView = std::atoi(dv);
    vegetation_.init();
    props::init();
    icons::build(renderer_.materials());
    phone_.init();
    initGameplay();
    veh::init();
    initActivities();
    creatorLook_.hairStyle = 1;
    creatorLook_.topColor = 2;
    cam_.lookAt({760.f, 25.f, -420.f}, {900.f, 5.f, 200.f});
    env_.hours = 18.2f;
}

std::string Game::clockText() const {
    int h = (int)env_.hours, m = (int)((env_.hours - h) * 60.f);
    char b[16];
    std::snprintf(b, sizeof b, "%02d:%02d", h, m);
    return b;
}
std::string Game::stamp() const { return "Day " + std::to_string(day_) + ", " + clockText(); }

// =============================================================================================
void Game::frame(float dt, int fbw, int fbh) {
    ++frameNo_;
    time_ += dt;
    fpsAcc_ += dt;
    if (++fpsFrames_ >= 30) {
        fps_ = fpsFrames_ / fpsAcc_;
        fpsAcc_ = 0;
        fpsFrames_ = 0;
    }
    menuT_ += dt;
    if (input::pressed(GLFW_KEY_F1)) showcase_ = !showcase_;
    if (input::pressed(GLFW_KEY_F5)) Shader::reloadAll();
    cam_.aspect = (float)fbw / (float)fbh;

    // ---- automated screenshot views ----
    if (!shotPath_.empty() && frameNo_ == 1) {
        audio::setMaster(0.f);  // screenshot / test runs are silent
        env_.hours = shotHours_;
        if (shotView_ == "menu") mode_ = Mode::Menu;
        else if (shotView_ == "creator") mode_ = Mode::Creator;
        else if (shotView_.rfind("ch", 0) == 0) {
            // "ch<chapter>[_<skip>]": start a chapter, optionally skip steps, keep playing
            int c = std::atoi(shotView_.c_str() + 2);
            size_t u = shotView_.find('_');
            startChapter(c);
            if (u != std::string::npos) skipSteps(std::atoi(shotView_.c_str() + u + 1));
            if (shotView_.find("drive") != std::string::npos) veh::enter(*this, veh::Truck);
            if (shotView_.find("shop") != std::string::npos) {
                const structures::Building* b = structures::findShop(structures::ShopKind::DiveShop);
                if (b) player_.teleport(b->door + glm::vec3(0, 0, 0), 0.f);
                st_.shopOpen = (int)structures::ShopKind::DiveShop;
            }
            if (shotView_.find("craft") != std::string::npos) st_.craftOpen = true;
            if (size_t ph = shotView_.find("phone"); ph != std::string::npos) phone_.openApp(shotView_[ph + 5] - '0');
            if (shotView_.find("side") != std::string::npos) player_.camYaw = player_.yaw + 1.9f, player_.camPitch = -0.15f;
            if (shotView_.find("crouch") != std::string::npos) player_.crouch = true;
            if (shotView_.find("inv") != std::string::npos) inventoryOpen_ = true;
            if (shotView_.find("bigmap") != std::string::npos) bigMap_ = true;
            if (shotView_.find("iconsheet") != std::string::npos) iconSheet_ = true;
            if (shotView_.find("firecook") != std::string::npos && !st_.fires.empty()) {
                Fire& f = st_.fires.front();
                f.fuel = 1.f, f.cooking = IT_FILLET, f.cookT = 30.f;
                player_.teleport(f.pos + glm::vec3(0, 0, 1.8f), 0.f);
                player_.pouch.add(IT_CRAB, 2);
                player_.pouch.add(IT_MEAT, 1);
                cookOpen_ = 0;
            }
            if (shotView_.find("stove") != std::string::npos) { player_.teleport(structures::anchor("stove") + glm::vec3(0, 0, 1.2f), 0.f); player_.pouch.add(IT_MEAT, 3); player_.pouch.add(IT_FILLET, 2); cookOpen_ = -1; }
            if (shotView_.find("near") != std::string::npos) {  // walk up to the uncle (ending) or to Sam (cave) so the step triggers
                glm::vec3 t = st_.uncle.present ? st_.uncle.pos : st_.sam.pos;
                player_.teleport(t + glm::vec3(0, 0, 3.f), 0.f);
            }
            if (size_t h = shotView_.find("hold"); h != std::string::npos) {  // "hold<id>": equip an item (held-model check)
                int id = std::atoi(shotView_.c_str() + h + 4);
                if (!player_.pouch.has(id)) player_.pouch.add(id);
                player_.equipped = id;
            }
            // "at<n>": stand 30 m in front of the shop of ShopKind n (exterior check)
            if (size_t at = shotView_.find("at"); at != std::string::npos && at + 2 < shotView_.size() && std::isdigit((unsigned char)shotView_[at + 2])) {
                const structures::Building* b = structures::findShop((structures::ShopKind)std::atoi(shotView_.c_str() + at + 2));
                if (b) {
                    glm::vec3 f(b->facing.x, 0, b->facing.y);
                    glm::vec3 p = b->door + f * 30.f + glm::vec3(f.z, 0, -f.x) * 8.f;
                    p.y = world::height(p.x, p.z);
                    glm::vec3 d = b->door - p;
                    player_.teleport(p, std::atan2(-d.x, -d.z));
                }
            }
            if (shotView_.find("truckout") != std::string::npos) {  // park the truck in the open (marina lot) for model checks
                glm::vec3 tp(700.f, 0, -345.f);
                tp.y = world::height(tp.x, tp.z);
                veh::place(veh::Truck, tp, 0.7f);
            }
            // "view<k>": stand on foot looking at vehicle k from the front-left (model check)
            size_t vv = shotView_.find("view");
            if (vv != std::string::npos) {
                int k = shotView_[vv + 4] - '0';
                veh::Vehicle& v = veh::get((veh::Kind)k);
                v.present = true;
                if (k == veh::Boat) {
                    v.onTrailer = false;
                    v.pos = structures::anchor("boat_ramp_water") + glm::vec3(0, 0, 25);
                }
                glm::vec3 f = v.flatFwd(), r(-f.z, 0, f.x);
                glm::vec3 at = v.pos + f * 7.f - r * 7.f;
                at.y = std::max(world::height(at.x, at.z), 0.f);
                glm::vec3 d = v.pos - at;
                player_.teleport(at, std::atan2(-d.x, -d.z));
            }
            if (shotView_.find("atfalls") != std::string::npos) {  // stand in the pool looking at the waterfall
                for (const world::CaveSite& cv : world::caves())
                    if (std::string(cv.name) == "waterfall_cave") {
                        glm::vec3 f(cv.fwd.x, 0, cv.fwd.y), m(cv.mouth.x, 0, cv.mouth.y);
                        glm::vec3 at = m - f * 40.f;
                        at.y = world::height(at.x, at.z);
                        player_.teleport(at, std::atan2(f.x, f.z) + 3.14159f);
                    }
            }
            if (shotView_.find("steer") != std::string::npos) veh::get(veh::Truck).steer = 0.9f;  // front wheels turned
            if (shotView_.find("wanted") != std::string::npos) townlife::debugCall();
            if (shotView_.find("carrow") != std::string::npos) townlife::debugRow();
            if (shotView_.find("street") != std::string::npos) {  // stand on a main-street sidewalk facing a light intersection
                glm::vec3 at(328.f, 0, -1430.f);
                at.y = world::kTownHeight + 0.15f;
                player_.teleport(at, 0.f);
            }
            if (shotView_.find("turn") != std::string::npos) player_.teleport(player_.pos, player_.yaw + 3.14159f);  // face the other way
            if (shotView_.find("intruck") != std::string::npos) {  // stand inside the parked truck: collision must push out
                glm::vec3 tp = veh::get(veh::Truck).pos;
                player_.teleport(tp + glm::vec3(0.3f, 0, 0.2f), 0.f);
            }
            if (shotView_.find("boat") != std::string::npos) {
                veh::get(veh::Boat).onTrailer = false;
                veh::get(veh::Boat).pos = structures::anchor("boat_ramp_water") + glm::vec3(0, 0, 40);
                veh::enter(*this, veh::Boat);
            }
            if (shotView_.find("plane") != std::string::npos) {
                veh::Vehicle& p = veh::get(veh::Plane);
                p.present = true;
                veh::enter(*this, veh::Plane);
                p.airborne = true;
                p.pos.y += 160.f;
                p.speed = 45.f;
                p.throttle = 0.7f;
            }
            env_.hours = shotHours_;
            wakeTimer_ = 0;
            fx_.fade = 0;
            fx_.blink = 0;
            if (player_.state == PState::Sleep) player_.state = PState::Walk;
        }
        else if (shotView_ == "autorun") startChapter(0);
        else if (shotView_.rfind("loadslot", 0) == 0) {  // debug: load a save slot, let the game run, screenshot
            int slot = std::atoi(shotView_.c_str() + 8);
            bool ok = loadGame(slot);
            if (shotView_.find("boat") != std::string::npos) {  // launch the boat and sit in it
                float bx = 560.f, bz = world::coastZ(bx) + 30.f;
                veh::get(veh::Boat).onTrailer = false;
                veh::place(veh::Boat, glm::vec3(bx, 0.f, bz), 0.6f);
                veh::enter(*this, veh::Boat);
                veh::get(veh::Boat).speed = shotView_.find("fast") != std::string::npos ? 20.f : 0.f;
            }
            if (shotView_.find("bend") != std::string::npos) {  // fold the trailer 90 degrees: the hitch limit must stop it
                veh::Vehicle& t = veh::get(veh::Truck);
                veh::Vehicle& tr = veh::get(veh::Trailer);
                glm::vec3 hitch = t.pos - t.flatFwd() * 3.0f;
                tr.yaw = t.yaw + 1.5708f;
                tr.pos = hitch - tr.flatFwd() * 3.7f;
                glm::vec3 side(-t.flatFwd().z, 0, t.flatFwd().x);
                glm::vec3 q = hitch + side * 6.f * (shotView_.find("bendin") != std::string::npos ? -1.f : 1.f) + t.flatFwd() * 1.f;
                float yy = std::atan2(q.x - hitch.x, q.z - hitch.z);
                player_.teleport(glm::vec3(q.x, world::height(q.x, q.z), q.z), yy);
                player_.camYaw = yy;
                player_.camPitch = -0.75f;
            }
            if (shotView_.find("bed") != std::string::npos) {  // stand beside the truck bed
                const veh::Vehicle& t = veh::get(veh::Truck);
                glm::vec3 fwd(-std::sin(t.yaw), 0, -std::cos(t.yaw)), right(-fwd.z, 0, fwd.x);
                glm::vec3 q = t.pos - fwd * 1.55f + right * 1.9f;
                float yy = std::atan2(right.x, right.z);  // face the bed (forward = -(sin, cos))
                player_.teleport(glm::vec3(q.x, world::height(q.x, q.z), q.z), yy);
                player_.camYaw = yy;
            }
            logInfo("LOADSLOT %d ok=%d pos(%.1f %.1f %.1f) hours %.2f", slot, ok, player_.pos.x, player_.pos.y, player_.pos.z, env_.hours);
            for (const WorldItem& w : worldItems_)
                if (w.buried) logInfo("LOADSLOT buried id %d at (%.1f %.1f %.1f) dist %.0f m", w.id, w.pos.x, w.pos.y, w.pos.z, glm::length(w.pos - player_.pos));
        }
        else if (shotView_.rfind("play", 0) == 0) {
            startNewGame();
            env_.hours = shotHours_;
            sleepFade_ = 0;
            wakeTimer_ = 0;
            fx_.fade = 0;
            player_.state = PState::Walk;
            fx_.blink = 0;
            if (shotView_ == "playmarina") player_.teleport({700.f, 3.3f, -360.f}, 0.f);
            else if (shotView_ == "playswim") {
                player_.teleport({760.f, 0.f, -180.f}, 0.f);
                player_.state = PState::Swim;
            } else if (shotView_ == "playdive") {
                player_.teleport({2700.f, -8.f, 5950.f}, 0.f);
                player_.state = PState::Dive;
                player_.wearFins = player_.wearScuba = true;
                player_.equipped = IT_SPEARGUN;
            } else if (shotView_ == "playgarage") {
                player_.teleport({622.5f, 6.1f, -912.f}, 3.14f);
                player_.camYaw = 0.4f;
                garageOpen_ = garageTarget_ = std::getenv("DC_GARAGE") ? (float)std::atof(std::getenv("DC_GARAGE")) : 0.f;
            } else if (shotView_ == "playphone") {
                player_.teleport(structures::anchor("front_door") + glm::vec3(0, 0, 4), 3.14f);
                phone_.open = true;
                phone_.openApp(2);
            } else if (shotView_ == "playslots") {  // save-slot picker over the pause menu
                paused_ = true;
                slotMenu_ = 2;
            } else if (shotView_ == "playinv") {
                player_.teleport(structures::anchor("front_door") + glm::vec3(0, 0, 4), 3.14f);
                inventoryOpen_ = true;
            } else
                player_.teleport(structures::anchor("front_door") + glm::vec3(0, 0, 4), 0.3f);
        } else
            mode_ = Mode::FreeCam;
    }

    switch (mode_) {
        case Mode::Menu: updateMenu(dt); break;
        case Mode::Creator: updateCreator(dt); break;
        case Mode::Play:
            updatePlay(dt);
            if (shotView_ == "autorun") autoRunTick();
            break;
        case Mode::FreeCam:
            if (!shotPath_.empty()) applyView(shotView_);
            else updateFreeCamera(dt);
            env_.hours = std::fmod(env_.hours + dt * (showcase_ ? 0.f : 0.f), 24.f);
            break;
    }

    updateAudio(dt);

    // ---- world simulation + rendering ----
    ocean().time = time_;
    ocean().configure(env_.storm, 0.6f);
    env_.wetness = glm::mix(env_.wetness, env_.rain > 0.1f ? 1.f : 0.f, dt * (env_.rain > 0.1f ? 0.1f : 0.02f));
    terrain_.update(cam_.pos, frameNo_);
    vegetation_.update(cam_.pos);
    {  // the island waterfall: a curtain of water over the hidden cave mouth
        for (const world::CaveSite& cv : world::caves()) {
            if (std::string(cv.name) != "waterfall_cave") continue;
            glm::vec3 m(cv.mouth.x, cv.floorY, cv.mouth.y), f(cv.fwd.x, 0, cv.fwd.y), r(-f.z, 0, f.x);
            if (glm::length(m - cam_.pos) > 400.f) break;
            float top = std::max(cv.floorY + 7.f, world::height(m.x + f.x * 5.f, m.z + f.z * 5.f) + 0.6f);
            glm::vec3 c = glm::vec3(m.x, top, m.z) - f * 1.6f;
            float base = std::min(cv.floorY, world::height(c.x, c.z));
            particles_.waterfall(c - r * 3.2f, c + r * 3.2f, top - base, dt);
            waterfallPos_ = glm::vec3(c.x, base, c.z);
        }
    }
    particles_.update(dt, cam_.pos, env_.rain, env_.windStrength, 0.6f, ocean().seaLevel);
    structures::setGarageDoorOpen(garageOpen_);

    list_.clear();
    float e = env_.sunDir().y;
    float night = glm::smoothstep(0.12f, -0.2f, e);  // lamps and windows come on gradually through dusk
    structures::submit(list_, cam_.pos, night);
    if (mode_ == Mode::FreeCam) wildlife::update(*this, dt, cam_.pos, false);
    if (mode_ == Mode::FreeCam) critters::update(*this, dt, cam_.pos, world::onIsland(cam_.pos.x, cam_.pos.z), false);
    wildlife::submit(list_, cam_.pos);
    critters::submit(list_, cam_.pos);
    if (mode_ == Mode::FreeCam) worldlife::update(dt, cam_.pos, !world::onIsland(cam_.pos.x, cam_.pos.z), false, false);
    if (shotView_ == "circuit") {  // chase the circuit plane
        glm::vec3 p = worldlife::circuitPlanePos();
        cam_.lookAt(p + glm::vec3(-16.f, 5.f, 14.f), p);
    }
    if (mode_ == Mode::FreeCam || mode_ == Mode::Play) worldlife::submit(list_, cam_.pos, night, particles_);
    if (mode_ == Mode::Play) {
        veh::submit(list_, cam_.pos, night);
        townlife::submit(list_, cam_.pos, night);
        submitActivities();
    }
    vegetation_.submit(list_, cam_.pos);
    submitWorldItems();
    submitSigns();
    if (shotView_.rfind("lab", 0) == 0) submitLab();
    if (mode_ == Mode::Play) player_.submit(list_);
    if (mode_ == Mode::Creator) {
        glm::mat4 M = glm::translate(glm::mat4(1), glm::vec3(612.f, 6.05f, -899.f)) * glm::rotate(glm::mat4(1), 3.14159f + creatorSpin_, glm::vec3(0, 1, 0));
        if (creatorAvatar_.loaded()) creatorAvatar_.submit(list_, M * glm::scale(glm::mat4(1), glm::vec3(creatorLook_.height)));
        else creatorBody_.submit(list_, M);
    }
    renderer_.resize(fbw, fbh);
    renderer_.render(cam_, env_, fx_, terrain_, list_, &particles_, time_);

    if (showcase_) showcasePanel();
    ui::drawOverlays(dt);
}

void Game::endFrame(int fbw, int fbh) {
    if (!shotPath_.empty() && --shotFrames_ <= 0) {
        logInfo("shot end: seat(%.2f %.2f %.2f) state %d boat(%.2f %.2f %.2f) player pos(%.1f %.1f %.1f) hours %.2f wake %.2f sunY %.3f moonY %.3f", player_.seatPos.x, player_.seatPos.y, player_.seatPos.z, (int)player_.state, veh::get(veh::Boat).pos.x, veh::get(veh::Boat).pos.y, veh::get(veh::Boat).pos.z, player_.pos.x, player_.pos.y, player_.pos.z, env_.hours, wakeTimer_, env_.sunDir().y, env_.moonDir().y);
        logInfo("shot stats: %.1f fps, %d draws, %d plants, %d critters, %d snakes", fps_, renderer_.drawCalls, vegetation_.instancesDrawn, critters::ambientCount(), critters::snakeCount());
        saveScreenshot(shotPath_, fbw, fbh);
        quit_ = true;
    }
    if (input::pressed(GLFW_KEY_F12)) saveScreenshot(paths::userDir() + "/shot_" + std::to_string(frameNo_) + ".png", fbw, fbh);
}

// =============================================================================================
void Game::updateMenu(float dt) {
    input::setCaptured(false);
    env_.hours = 18.35f;
    env_.cloudCover = 0.25f;
    float a = menuT_ * 0.025f;
    glm::vec3 c(770.f, 0, -240.f);
    cam_.lookAt(c + glm::vec3(std::sin(a) * 160.f, 24.f, std::cos(a) * 160.f - 140.f), c + glm::vec3(0, 2, 120));
    (void)dt;
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(ds.x * 0.55f, ds.y), IM_COL32(0, 8, 16, 200), IM_COL32(0, 8, 16, 0),
                                IM_COL32(0, 8, 16, 0), IM_COL32(0, 8, 16, 200));
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.08f, ds.y * 0.18f));
    ImGui::SetNextWindowSize(ImVec2(900, ds.y * 0.7f));
    ImGui::Begin("##menu", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::font(ui::F_HUGE));
    ImGui::TextColored(ImVec4(1, 1, 1, 1), "DEEP CURRENT");
    ImGui::PopFont();
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextColored(ImVec4(0.45f, 0.8f, 0.95f, 1), "a treasure-diving survival story");
    ImGui::PopFont();
    ImGui::Dummy(ImVec2(0, 40));
    static bool haveSave = false;
    static std::string saveText;
    static int checked = -1;
    if (checked != (int)(frameNo_ / 60)) {  // re-read the save slot about once a second
        checked = (int)(frameNo_ / 60);
        haveSave = anySave();
        saveText = "";
    }
    if (ui::bigButton("New Game", 300, !haveSave)) {
        mode_ = Mode::Creator;
        creatorDirty_ = true;
    }
    ImGui::Dummy(ImVec2(0, 4));
    if (haveSave) {
        if (ui::bigButton("Load Game", 300, true)) slotMenu_ = 2;
    } else {
        ImGui::BeginDisabled();
        ui::bigButton("Load Game", 300);
        ImGui::EndDisabled();
        ImGui::PushFont(ui::font(ui::F_SMALL));
        ImGui::TextDisabled("  No saved game yet - progress saves automatically after every objective.");
        ImGui::PopFont();
    }
    ImGui::Dummy(ImVec2(0, 4));
    if (ui::bigButton("Chapter Select", 300)) chapterSelect_ = !chapterSelect_;
    if (chapterSelect_) {
        ImGui::Dummy(ImVec2(0, 6));
        ImGui::BeginChild("##chapters", ImVec2(560, std::min(460.f, ds.y * 0.42f)), ImGuiChildFlags_Borders);
        for (int c = 0; c < story::chapterCount(); ++c) {
            ImGui::PushID(c);
            if (ImGui::Selectable(story::chapterName(c), false, 0, ImVec2(0, 26))) {
                chapterSelect_ = false;
                startChapter(c);
            }
            ImGui::SameLine(260);
            ImGui::TextDisabled("%s", story::chapterSubtitle(c));
            ImGui::PopID();
        }
        ImGui::EndChild();
        ImGui::TextDisabled("F9 skips the current objective at any time.");
    }
    ImGui::Dummy(ImVec2(0, 4));
    if (ui::bigButton("Graphics Showcase (free camera)", 300)) {
        mode_ = Mode::FreeCam;
        showcase_ = true;
        env_.hours = 16.5f;
    }
    ImGui::Dummy(ImVec2(0, 4));
    if (ui::bigButton("Quit", 300)) quit_ = true;
    ImGui::Dummy(ImVec2(0, 30));
    ImGui::PushFont(ui::font(ui::F_SMALL));
    ImGui::TextDisabled("C++20 / OpenGL 4.3 - deferred PBR, CSM, SSAO, IBL, Gerstner ocean, SSR,");
    ImGui::TextDisabled("procedural world + characters. F1: graphics showcase panel.");
    ImGui::PopFont();
    ImGui::End();
    slotMenu();
}

// =============================================================================================
void Game::updateCreator(float dt) {
    input::setCaptured(false);
    env_.hours = 9.5f;
    env_.cloudCover = 0.2f;
    cam_.lookAt({612.6f, 7.25f, -895.4f}, {612.f, 6.95f, -899.f});
    cam_.fov = glm::radians(42.f);
    Appearance& a = creatorLook_;
    auto looks = characterAvatars(a.female);
    if (creatorDirty_) {
        creatorBody_.build(a);
        if (!looks.empty()) creatorAvatar_.load(looks[(size_t)std::max(0, a.avatar) % looks.size()]);
        creatorDirty_ = false;
    }
    creatorAvatar_.setLocomotion(0);
    creatorAvatar_.play("loco", 0.3f);
    creatorAvatar_.update(dt);
    creatorBody_.update(dt);
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left) && !ImGui::GetIO().WantCaptureMouse) creatorSpin_ += ImGui::GetIO().MouseDelta.x * 0.01f;

    ImVec2 ds = ImGui::GetIO().DisplaySize;
    (void)ds;
    float S = ui::scale();
    ImGui::SetNextWindowPos(ImVec2(48 * S, 70 * S));
    ImGui::SetNextWindowSize(ImVec2(440 * S, 0));
    ImGui::Begin("##creator", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted("WHO ARE YOU?");
    ImGui::PopFont();
    ImGui::TextDisabled("Diver, treasure hunter, fisherman.");
    ImGui::Separator();
    ImGui::Spacing();
    ImGui::PushFont(ui::font(ui::F_BOLD));
    float half = (ImGui::GetContentRegionAvail().x - 8 * S) * 0.5f;
    auto tab = [&](const char* label, bool on) {
        ImGui::PushStyleColor(ImGuiCol_Button, on ? ImVec4(0.95f, 0.95f, 0.95f, 1) : ImVec4(1, 1, 1, 0.06f));
        ImGui::PushStyleColor(ImGuiCol_Text, on ? ImVec4(0.05f, 0.05f, 0.05f, 1) : ImVec4(1, 1, 1, 0.85f));
        bool r = ImGui::Button(label, ImVec2(half, 44 * S));
        ImGui::PopStyleColor(2);
        return r;
    };
    if (tab("MAN", !a.female) && a.female) {
        a.female = false;
        a.avatar = 0;
        creatorDirty_ = true;
    }
    ImGui::SameLine(0, 8 * S);
    if (tab("WOMAN", a.female) && !a.female) {
        a.female = true;
        a.avatar = 0;
        creatorDirty_ = true;
    }
    ImGui::Spacing();
    ImGui::Spacing();
    ImGui::TextUnformatted("LOOK");
    int n = std::max(1, (int)looks.size());
    a.avatar = ((a.avatar % n) + n) % n;
    float w = ImGui::GetContentRegionAvail().x;
    if (ImGui::Button("<", ImVec2(52 * S, 52 * S)) || ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
        a.avatar = (a.avatar + n - 1) % n;
        creatorDirty_ = true;
    }
    ImGui::SameLine();
    {
        std::string nm = looks.empty() ? "-" : looks[a.avatar];
        for (auto& c : nm)
            if (c == '_') c = ' ';
        char buf[96];
        std::snprintf(buf, sizeof buf, "%s   %d / %d", nm.c_str(), a.avatar + 1, n);
        ImGui::Button(buf, ImVec2(w - 2 * 52 * S - 2 * ImGui::GetStyle().ItemSpacing.x, 52 * S));
    }
    ImGui::SameLine();
    if (ImGui::Button(">", ImVec2(52 * S, 52 * S)) || ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
        a.avatar = (a.avatar + 1) % n;
        creatorDirty_ = true;
    }
    ImGui::PopFont();
    ImGui::Spacing();
    ImGui::TextUnformatted("HEIGHT");
    ImGui::SetNextItemWidth(-1);
    ImGui::SliderFloat("##height", &a.height, 0.94f, 1.06f, "%.2f");
    ImGui::Spacing();
    if (ImGui::Button("Randomize", ImVec2(-1, 36 * S))) {
        static uint32_t seed = 7;
        seed = seed * 1664525u + 1013904223u;
        a.female = (seed >> 9) & 1;
        a.avatar = (int)((seed >> 12) % 16);
        a.height = 0.95f + 0.1f * (float)((seed >> 20) % 100) / 100.f;
        creatorDirty_ = true;
    }
    ImGui::Dummy(ImVec2(0, 10));
    if (ui::bigButton("Begin", -1, true)) startChapter(0);
    if (ImGui::Button("Back", ImVec2(-1, 0))) mode_ = Mode::Menu;
    ImGui::TextDisabled("Drag on the character to rotate.");
    ImGui::End();
}

// =============================================================================================
void Game::updateFreeCamera(float dt) {
    if (input::mousePressed(GLFW_MOUSE_BUTTON_RIGHT)) input::setCaptured(true);
    if (input::mouseReleased(GLFW_MOUSE_BUTTON_RIGHT)) input::setCaptured(false);
    if (input::pressed(GLFW_KEY_ESCAPE)) {
        mode_ = Mode::Menu;
        showcase_ = false;
        return;
    }
    glm::vec2 md = input::mouseDelta();
    cam_.yaw -= md.x * 0.0025f;
    cam_.pitch = glm::clamp(cam_.pitch - md.y * 0.0025f, -1.5f, 1.5f);
    cam_.fov = glm::radians(65.f);
    float speed = input::down(GLFW_KEY_LEFT_SHIFT) ? 120.f : 15.f;
    if (input::down(GLFW_KEY_LEFT_CONTROL)) speed = 600.f;
    glm::vec3 mv(0);
    if (input::down(GLFW_KEY_W)) mv += cam_.forward();
    if (input::down(GLFW_KEY_S)) mv -= cam_.forward();
    if (input::down(GLFW_KEY_D)) mv += cam_.right();
    if (input::down(GLFW_KEY_A)) mv -= cam_.right();
    if (input::down(GLFW_KEY_E)) mv.y += 1;
    if (input::down(GLFW_KEY_Q)) mv.y -= 1;
    if (glm::length(mv) > 0) cam_.pos += glm::normalize(mv) * speed * dt;
    float ground = world::height(cam_.pos.x, cam_.pos.z) + 0.5f;
    if (cam_.pos.y < ground) cam_.pos.y = ground;
}

void Game::applyView(const std::string& v) {
    cam_.fov = glm::radians(65.f);
    if (v == "town") cam_.lookAt({-120, 28, -1430}, {120, 8, -1520});
    else if (v == "home") cam_.lookAt({640, 14, -870}, {615, 7, -915});
    else if (v == "living") cam_.lookAt({610.4f, 7.6f, -909.6f}, {605.f, 6.4f, -914.f});
    else if (v == "kitchen") cam_.lookAt({610.9f, 7.6f, -909.6f}, {616.f, 6.6f, -913.f});
    else if (v == "bedroom") cam_.lookAt({611.6f, 7.7f, -915.6f}, {605.f, 6.2f, -920.f});
    else if (v == "garagein") cam_.lookAt({620.f, 7.8f, -910.f}, {624.f, 6.2f, -919.f});
    else if (v == "aerial") cam_.lookAt({1300, 420, -500}, {200, 6, -1420});
    else if (v == "airfield") cam_.lookAt({1700, 30, -1380}, {1800, 8, -1510});
    else if (v == "apron") cam_.lookAt({2010.f, world::kAirfieldHeight + 5.f, -1478.f}, {1860.f, world::kAirfieldHeight + 1.f, -1505.f});
    else if (v == "marina2") cam_.lookAt({735.f, 7.f, -350.f}, {790.f, 1.f, -262.f});
    else if (v == "seaboats") cam_.lookAt({760.f, 45.f, -330.f}, {760.f, 0.f, 500.f});
    else if (v == "circuit") cam_.lookAt({2300.f, 60.f, -1300.f}, {2300.f, 40.f, -1440.f});
    else if (v.rfind("shop", 0) == 0 && v.size() > 4 && std::isdigit((unsigned char)v[4])) {  // inside a walk-in shop: shop<ShopKind>[o] (o = outside)
        int k = std::atoi(v.c_str() + 4);
        for (auto& b : structures::buildings())
            if ((int)b.shop == k && b.walkIn) {
                if (v.back() == 'o') cam_.lookAt(b.local(b.w * 0.45f, -9.f, 2.2f), b.local(-b.w * 0.1f, 2.f, 1.4f));
                else cam_.lookAt(b.local(b.w * 0.28f, 1.0f, 1.75f), b.local(-b.w * 0.06f, b.d - 3.f, 1.f));
                break;
            }
    }
    else if (float tx, tz, th; std::sscanf(v.c_str(), "top%f_%f_%f", &tx, &tz, &th) == 3)  // debug: look straight down at (x, z) from height h
        cam_.lookAt({tx, th, tz + th * 0.05f}, {tx, 0.f, tz});
    else if (float ox, oz, oh, oyaw; std::sscanf(v.c_str(), "obl%f_%f_%f_%f", &ox, &oz, &oh, &oyaw) == 4)  // debug: oblique view at (x,z) from yaw (deg)
        cam_.lookAt({ox + std::sin(glm::radians(oyaw)) * oh * 1.6f, world::height(ox, oz) + oh, oz + std::cos(glm::radians(oyaw)) * oh * 1.6f}, {ox, world::height(ox, oz), oz});
    else if (v == "mapall") cam_.lookAt({0.f, 5200.f, -400.f}, {0.f, 0.f, -1500.f});
    else if (v == "boulevard") cam_.lookAt({380.f, 22.f, -300.f}, {60.f, 6.f, -450.f});
    else if (v == "lake") cam_.lookAt({-150.f, 70.f, -2250.f}, {-600.f, 0.f, -2620.f});
    else if (v == "ringhills") cam_.lookAt({1850.f, 40.f, -2020.f}, {2100.f, 10.f, -2250.f});
    else if (v == "roadlow") cam_.lookAt({120.f, 4.5f, world::boulevardZ(120.f) + 3.f}, {0.f, 3.5f, world::boulevardZ(0.f)});
    else if (v == "island") cam_.lookAt({1700, 260, 3500}, {2600, 60, 4500});
    else if (v == "cave") { auto m = structures::anchor("cave_1_mouth"); cam_.lookAt(m + glm::vec3(0, 3, 0) - glm::vec3(std::sin(structures::anchorYaw("cave_1_mouth")), 0, std::cos(structures::anchorYaw("cave_1_mouth"))) * 14.f, m + glm::vec3(0, 2, 0)); }
    else if (v == "cavein") { auto m = structures::anchor("cave_2_mouth"); auto d = structures::anchor("cave_2"); cam_.lookAt(m + glm::vec3(0, 1.7f, 0) + (d - m) * 0.25f, d + glm::vec3(0, 0.8f, 0)); }
    else if (v == "snake") { static bool sp = false; glm::vec3 c = world::poi("hunting_grounds"); c.y = world::height(c.x, c.z); cam_.lookAt(c + glm::vec3(0.8f, 0.9f, -1.2f), c + glm::vec3(0.4f, 0.1f, -3.9f)); if (!sp) { critters::debugSnake(c, 0.f); sp = true; } }
    else if (v == "hunt") { static bool sp = false; glm::vec3 c = world::poi("hunting_grounds"); glm::vec3 e = c + glm::vec3(0, 2.4f, 0); cam_.lookAt(e, glm::vec3(c.x, world::height(c.x, c.z - 11.f) + 0.6f, c.z - 11.f)); if (!sp) { wildlife::debugSpawn(c, 0.f); sp = true; } }
    else if (v == "reef") cam_.lookAt({2700, -6, 5950}, {2750, -8, 6000});
    else if (v == "beach") cam_.lookAt({300, 3, -230}, {400, 1, -150});
    else if (v == "high") cam_.lookAt({0, 900, -3000}, {1500, 0, 2000});
    else if (v == "lab") cam_.lookAt({607, 8.5f, -882}, {607, 8.f, -896});
    else if (v == "labfar") cam_.lookAt({612, 14.f, -866}, {612, 12.f, -896});
    else if (v == "forest" || v == "meadow" || v == "jungle") {  // ground-level views for vegetation checks
        glm::vec2 a = v == "forest" ? glm::vec2(-1050, -850) : v == "meadow" ? glm::vec2(200, -700) : glm::vec2(2250, 3850);
        glm::vec2 b = a + glm::vec2(40, -30);
        cam_.lookAt({a.x, world::height(a.x, a.y) + 1.8f, a.y}, {b.x, world::height(b.x, b.y) + 1.5f, b.y});
    }
    else cam_.lookAt({760, 25, -420}, {900, 5, 200});
}

void Game::pauseMenu() {
    input::setCaptured(false);
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(0, 0, 0, 120));
    if (slotMenu_ != 0) {  // the slot picker replaces the pause menu while it is open
        slotMenu();
        return;
    }
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), 0, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(520, 0));
    ImGui::Begin("##pause", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted("Paused");
    ImGui::PopFont();
    ImGui::Separator();
    if (ui::bigButton("Resume", -1, true)) paused_ = false;
    if (ImGui::CollapsingHeader("Controls")) {
        const char* rows[][2] = {{"WASD", "Move"},           {"Shift", "Sprint / swim faster"},   {"Space", "Jump / swim up"},
                                 {"C / Ctrl", "Crouch / dive down"}, {"E", "Interact"},          {"Tab", "Phone"},
                                 {"I", "Inventory"},         {"Q", "Next tool,  H: holster"},   {"RMB / LMB", "Aim / use tool"},
                                 {"F", "Flashlight"},        {"V", "First / third person"},     {"Mouse wheel", "Camera distance"},
                                 {"F1", "Graphics showcase"}, {"F9", "Skip story step"},        {"F12", "Screenshot"}};
        for (auto& r : rows) {
            ImGui::TextColored(ImVec4(0.5f, 0.85f, 1, 1), "%s", r[0]);
            ImGui::SameLine(150);
            ImGui::TextUnformatted(r[1]);
        }
    }
    if (ImGui::CollapsingHeader("Settings")) {
        auto& s = renderer_.settings;
        float vol = audio::master();
        if (ImGui::SliderFloat("Volume", &vol, 0.f, 1.f, "%.2f")) audio::setMaster(vol);
        ImGui::SliderFloat("Render scale", &s.renderScale, 0.5f, 1.f);
        ImGui::Checkbox("Shadows", &s.shadows);
        ImGui::SameLine();
        ImGui::Checkbox("SSAO", &s.ssao);
        ImGui::SameLine();
        ImGui::Checkbox("Bloom", &s.bloom);
        ImGui::SameLine();
        ImGui::Checkbox("SSR", &s.ssr);
        ImGui::SliderFloat("Vegetation density", &vegetation_.density, 0.3f, 1.f);
        ImGui::SliderFloat("Day length (min/s)", &timeScale_, 0.25f, 4.f, "%.2f game min per s");
    }
    if (ui::bigButton("Save Game", -1)) slotMenu_ = 1;
    if (anySave() && ui::bigButton("Load Game", -1)) slotMenu_ = 2;
    if (ui::bigButton("Main menu", -1)) {
        paused_ = false;
        mode_ = Mode::Menu;
    }
    if (ui::bigButton("Quit game", -1)) quit_ = true;
    ImGui::End();
    slotMenu();
}

bool Game::anySave() const {
    for (int k = 0; k <= kSaveSlots; ++k)
        if (hasSave(k)) return true;
    return false;
}

// Save / load slot picker: autosave + 5 slots, each with what it holds and a button.
void Game::slotMenu() {
    if (slotMenu_ == 0) return;
    bool saving = slotMenu_ == 1;
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    float s = ui::scale();
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(760 * s, 0));
    ImGui::SetNextWindowBgAlpha(0.97f);
    ImGui::Begin("##slots", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted(saving ? "Save Game" : "Load Game");
    ImGui::PopFont();
    ImGui::PushFont(ui::font(ui::F_SMALL));
    ImGui::TextDisabled(saving ? "Pick a slot. Saving keeps exactly where you are, the time of day and everything you carry."
                               : "Pick a save. You continue exactly where you were.");
    ImGui::PopFont();
    ImGui::Separator();
    int load = -1;
    for (int k = saving ? 1 : 0; k <= kSaveSlots; ++k) {
        ImGui::PushID(k);
        bool has = hasSave(k);
        std::string title = k == 0 ? "Autosave" : "Slot " + std::to_string(k);
        ImGui::PushFont(ui::font(ui::F_BODY));
        ImGui::TextColored(k == 0 ? ImVec4(0.6f, 0.85f, 1.f, 1) : ImVec4(1, 0.85f, 0.45f, 1), "%s", title.c_str());
        ImGui::PopFont();
        ImGui::PushFont(ui::font(ui::F_SMALL));
        if (has) ImGui::TextWrapped("%s", saveInfo(k).c_str());
        else ImGui::TextDisabled("Empty");
        ImGui::PopFont();
        if (saving) {
            if (ui::bigButton(has ? "Overwrite" : "Save here", 220 * s, !has)) {
                saveGame(k);
            }
        } else if (has) {
            if (ui::bigButton("Load", 220 * s, true)) load = k;
        }
        ImGui::Separator();
        ImGui::PopID();
    }
    if (ui::bigButton("Back", 220 * s)) slotMenu_ = 0;
    ImGui::End();
    if (load >= 0) {
        slotMenu_ = 0;
        paused_ = false;
        loadGame(load);
    }
}

// =============================================================================================
void Game::showcasePanel() {
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(400, 0), ImGuiCond_FirstUseEver);
    ImGui::Begin("Graphics Showcase (F1)");
    ImGui::Text("%.1f fps | %d draws | %d plants", fps_, renderer_.drawCalls, vegetation_.instancesDrawn);
    ImGui::Text("terrain nodes %d/%d", terrain_.visibleNodes(), terrain_.cachedNodes());
    ImGui::Text("cam %.0f %.0f %.0f  %s", cam_.pos.x, cam_.pos.y, cam_.pos.z, world::regionName(cam_.pos.x, cam_.pos.z).c_str());
    auto& s = renderer_.settings;
    if (ImGui::CollapsingHeader("Rendering features", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::Checkbox("Cascaded shadow maps", &s.shadows);
        ImGui::Checkbox("SSAO", &s.ssao);
        ImGui::Checkbox("Image-based lighting", &s.ibl);
        ImGui::Checkbox("Screen-space reflections (water)", &s.ssr);
        ImGui::Checkbox("Bloom", &s.bloom);
        ImGui::Checkbox("ACES tone mapping", &s.tonemap);
        ImGui::Checkbox("FXAA", &s.fxaa);
        ImGui::Checkbox("Underwater god rays", &s.godRays);
        ImGui::Checkbox("Wireframe", &s.wireframe);
        const char* views[] = {"Final", "Albedo", "Normals", "Roughness", "AO", "Shadow cascades"};
        ImGui::Combo("Debug view", &s.debugView, views, 6);
        ImGui::SliderFloat("Render scale", &s.renderScale, 0.5f, 1.f);
        ImGui::SliderFloat("Bloom strength", &s.bloomStrength, 0.f, 0.3f);
        ImGui::SliderFloat("LOD distance", &terrain_.lodSplit, 1.2f, 4.f);
    }
    if (ImGui::CollapsingHeader("Time & weather", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::SliderFloat("Time of day", &env_.hours, 0.f, 23.99f, "%.2f h");
        ImGui::SliderFloat("Clouds", &env_.cloudCover, 0.f, 1.f);
        ImGui::SliderFloat("Rain", &env_.rain, 0.f, 1.f);
        ImGui::SliderFloat("Storm (waves)", &env_.storm, 0.f, 1.f);
        ImGui::SliderFloat("Wind", &env_.windStrength, 0.f, 1.f);
        ImGui::SliderFloat("Fog", &env_.fogDensity, 0.f, 0.002f, "%.5f");
    }
    if (ImGui::CollapsingHeader("Effects test")) {
        ImGui::SliderFloat("Blink", &fx_.blink, 0.f, 1.f);
        ImGui::SliderFloat("Fade", &fx_.fade, 0.f, 1.f);
        ImGui::SliderFloat("Damage", &fx_.damage, 0.f, 1.f);
        ImGui::SliderFloat("Aberration", &fx_.aberration, 0.f, 1.f);
        glm::vec3 at = cam_.pos + cam_.forward() * 5.f;
        if (ImGui::Button("Fire here"))
            for (int i = 0; i < 60; ++i) particles_.fire(at, 1.f, 0.05f);
        ImGui::SameLine();
        if (ImGui::Button("Splash")) particles_.splash(at, 1.f);
        ImGui::SameLine();
        if (ImGui::Button("Bubbles")) particles_.bubbles(cam_.pos + cam_.forward() * 2.f, 40);
    }
    if (mode_ == Mode::FreeCam && ImGui::CollapsingHeader("Teleport")) {
        const char* v[] = {"town", "home", "marina", "aerial", "airfield", "island", "reef", "beach"};
        for (int i = 0; i < 8; ++i) {
            if (i % 4) ImGui::SameLine();
            if (ImGui::Button(v[i])) applyView(v[i]);
        }
    }
    if (mode_ == Mode::FreeCam) ImGui::TextWrapped("Right mouse: look | WASD/QE: fly | Shift/Ctrl: faster | Esc: menu");
    ImGui::TextWrapped("F5 reloads shaders.");
    ImGui::End();
}

// Asset lab: every baked model in a row on the front lawn (screenshot view "lab").
void Game::submitLab() {
    static std::vector<std::string> names;
    static int lod = 0;
    if (names.empty()) {
        // DC_LAB="name,name,..." shows only those models (DC_LABLOD picks the LOD)
        if (const char* e = std::getenv("DC_LAB")) {
            std::string s = e;
            for (size_t p = 0; p <= s.size();) {
                size_t q = s.find(',', p);
                if (q == std::string::npos) q = s.size();
                if (q > p) names.push_back(s.substr(p, q - p));
                p = q + 1;
            }
        }
        if (const char* l = std::getenv("DC_LABLOD")) lod = std::atoi(l);
    }
    if (names.empty()) {
        std::error_code ec;
        for (auto& e : std::filesystem::directory_iterator(paths::asset("models"), ec))
            if (e.is_directory())
                for (auto& v : models::variants(e.path().filename().string())) names.push_back(v);
        std::sort(names.begin(), names.end());
    }
    float x = 596.f;
    for (auto& n : names) {
        const Model* m = models::get(n);
        if (!m) continue;
        float w = std::max(m->bmax.x - m->bmin.x, 0.6f);
        float px = x + w * 0.5f - (m->bmin.x + m->bmax.x) * 0.5f, pz = -896.f;
        float y = world::height(px, pz);
        m->submit(list_, glm::translate(glm::mat4(1), glm::vec3(px, y - m->bmin.y, pz)), lod);
        x += w + 1.f;
    }
}

// Test mode "autorun": plays every chapter by letting each step run for a moment and then skipping it
// (as F9 would), logging every step, a save/load round trip, and whether the credits are reached.
void Game::autoRunTick() {
    static int wait = 0, lastCh = -2, lastStep = -1, savedTested = 0;
    shotFrames_ = 1000000;  // keep running until done
    if (st_.creditsT >= 0 && st_.creditsT < 5.f) return;  // let the credits roll a little before the final shot
    if (st_.creditsT >= 0 || st_.chapter < 0) {
        logInfo("AUTORUN DONE: credits=%d chapter=%d", st_.creditsT >= 0 ? 1 : 0, st_.chapter);
        shotFrames_ = 1;
        return;
    }
    if (st_.chapter != lastCh || st_.step != lastStep) {
        lastCh = st_.chapter;
        lastStep = st_.step;
        wait = 0;
        if (st_.step < (int)st_.steps.size())
            logInfo("AUTORUN ch %d step %d/%d %s pos(%.0f %.0f %.0f)", st_.chapter, st_.step, (int)st_.steps.size(),
                    st_.steps[st_.step].id.c_str(), player_.pos.x, player_.pos.y, player_.pos.z);
    }
    // save/load checks: Day 1 on the beach (a "wake up at home" chapter) and on the island
    bool beachTest = savedTested == 0 && st_.chapter == 1 && st_.step == 9 && wait == 5;
    if (beachTest || (savedTested == 1 && st_.chapter == 8 && st_.step == 3 && wait == 5)) {
        savedTested++;
        if (beachTest) player_.teleport({587.5f, world::height(587.5f, -287.f), -287.f}, 2.6f), env_.hours = 16.5f;
        int c = st_.chapter, s = st_.step;
        glm::vec3 before = player_.pos;
        float hb = env_.hours;
        bool ok = saveGame(3, true);
        startChapter(0);
        bool lk = loadGame(3);
        for (int f = 0; f < 400; ++f) updatePlay(1.f / 60.f);  // let ~7 s pass: nothing may move us (wake-up intro etc.)
        logInfo("AUTORUN SLOT pos before(%.1f %.1f %.1f) after(%.1f %.1f %.1f) hours %.2f -> %.2f", before.x, before.y, before.z, player_.pos.x,
                player_.pos.y, player_.pos.z, hb, env_.hours);
        std::remove((paths::userDir() + "/save3.txt").c_str());
        logInfo("AUTORUN SAVELOAD save=%d load=%d before(%d,%d) after(%d,%d)", ok, lk, c, s, st_.chapter, st_.step);
        lastCh = -2;
        return;
    }
    if (++wait > 40) {
        if (wait > 4000) { logInfo("AUTORUN STUCK ch %d step %d", st_.chapter, st_.step); shotFrames_ = 1; return; }
        if (wait % 40 == 1) skipSteps(1);
    }
}
