// In-game HUD (RDR2 / GTA V inspired): thin need lines bottom-left that appear when they matter,
// clock + money top-right with animated +/- deltas, minimal compass, objective top-left.
#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <deque>

#include "core/input.h"
#include "game/game.h"
#include "ui/ui.h"
#include "vehicles/vehicles.h"
#include "world/worldgen.h"

using glm::vec2;
using glm::vec3;

namespace {
constexpr float PI = 3.14159265f;
struct Delta {
    int amount;
    float t;
};
std::deque<Delta> g_deltas;
int g_lastMoney = INT32_MIN;
float g_needsVis = 1.f, g_needsHold = 8.f;  // seconds the need lines stay after a change
float g_last[5] = {-1, -1, -1, -1, -1};
}  // namespace

void Game::drawHUD() {
    if (st_.cs.running()) return;  // cinematic: no HUD (subtitles and bars are drawn by the cutscene)
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    float S = ui::scale();
    float dt = ImGui::GetIO().DeltaTime;
    const Needs& n = player_.needs;
    const ImU32 white = IM_COL32(255, 255, 255, 255), dim = IM_COL32(205, 212, 220, 200);

    // ---- top-right: clock, day, money with deltas ----
    {
        float right = ds.x - 34 * S, y = 26 * S;
        std::string clock = clockText();
        ImFont* fh = ui::font(ui::F_HUD);
        float fs = 34 * S;
        ImVec2 cs = fh->CalcTextSizeA(fs, 1e9f, 0, clock.c_str());
        ui::textShadow(dl, fh, fs, ImVec2(right - cs.x, y), white, clock.c_str());
        std::string day = "DAY " + std::to_string(day_);
        ImFont* fl = ui::font(ui::F_LABEL);
        ImVec2 dsz = fl->CalcTextSizeA(15 * S, 1e9f, 0, day.c_str());
        ui::textShadow(dl, fl, 15 * S, ImVec2(right - cs.x - dsz.x - 10 * S, y + 14 * S), dim, day.c_str());
        // weather glyph left of the day
        unsigned wx = env_.rain > 0.3f ? ui::ico::RAIN : env_.cloudCover > 0.6f ? ui::ico::CLOUD
                      : (env_.hours > 19.5f || env_.hours < 5.5f)                 ? ui::ico::MOON
                                                                                  : ui::ico::SUN;
        ui::glyph(dl, wx, ImVec2(right - cs.x - dsz.x - 26 * S, y + 22 * S), 15 * S, dim, true);

        y += 44 * S;
        if (g_lastMoney == INT32_MIN) g_lastMoney = player_.money;
        if (player_.money != g_lastMoney) {
            g_deltas.push_back({player_.money - g_lastMoney, 0.f});
            g_lastMoney = player_.money;
        }
        std::string m = ui::money(player_.money);
        float ms = 30 * S;
        ImVec2 msz = fh->CalcTextSizeA(ms, 1e9f, 0, m.c_str());
        ui::textShadow(dl, fh, ms, ImVec2(right - msz.x, y), IM_COL32(114, 214, 132, 255), m.c_str());
        float dy = y + 34 * S;
        for (auto it = g_deltas.begin(); it != g_deltas.end();) {
            it->t += dt;
            if (it->t > 3.5f) {
                it = g_deltas.erase(it);
                continue;
            }
            float a = std::min(1.f, it->t * 6.f) * (1.f - std::clamp((it->t - 2.6f) / 0.9f, 0.f, 1.f));
            char b[32];
            std::snprintf(b, sizeof b, "%s%s", it->amount >= 0 ? "+" : "-", ui::money(std::abs(it->amount)).c_str());
            ImVec2 bs = fh->CalcTextSizeA(22 * S, 1e9f, 0, b);
            ImU32 col = it->amount >= 0 ? IM_COL32(140, 235, 150, 255) : IM_COL32(240, 95, 85, 255);
            float slide = (1.f - std::min(1.f, it->t * 5.f)) * 14 * S;
            ui::textShadow(dl, fh, 22 * S, ImVec2(right - bs.x, dy - slide), ui::withAlpha(col, a), b);
            dy += 24 * S;
            ++it;
        }
        int unread = phone_.unreadTotal();
        if (unread > 0 && !phone_.open) {
            std::string u = std::to_string(unread) + (unread > 1 ? " new messages" : " new message");
            ImFont* fsm = ui::font(ui::F_HUDSM);
            ImVec2 us = fsm->CalcTextSizeA(18 * S, 1e9f, 0, u.c_str());
            float pulse = 0.65f + 0.35f * std::sin(time_ * 4.f);
            ui::glyph(dl, ui::ico::MSG, ImVec2(right - us.x - 14 * S, dy + 10 * S), 14 * S, ui::withAlpha(ui::kAccent, pulse), true);
            ui::textShadow(dl, fsm, 18 * S, ImVec2(right - us.x, dy), IM_COL32(220, 235, 245, 240), u.c_str());
        }
    }

    // ---- top-centre: slim compass ----
    if (!bigMap_ && cookOpen_ == -2 && st_.shopOpen < 0 && !inventoryOpen_ && openContainer_ < 0) {
        float cx = ds.x * 0.5f, w = 420 * S, y = 22 * S;
        float heading = -player_.camYaw;
        auto bearingX = [&](float b) {
            float d = std::remainder(b - heading, 2 * PI);
            return cx + d / (PI * 0.5f) * (w * 0.5f);
        };
        dl->AddLine(ImVec2(cx - w * 0.5f, y + 22 * S), ImVec2(cx + w * 0.5f, y + 22 * S), IM_COL32(255, 255, 255, 40), 1.f);
        const char* names[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
        for (int k = 0; k < 8; ++k) {
            float x = bearingX(k * PI / 4);
            if (std::abs(x - cx) > w * 0.5f - 10) continue;
            float a = 1.f - std::pow(std::abs(x - cx) / (w * 0.5f), 2.f);
            ui::textCentered(dl, ui::font(k % 2 ? ui::F_LABEL : ui::F_HUDSM), (k % 2 ? 13.f : 19.f) * S, ImVec2(x, y + 8 * S),
                             IM_COL32(255, 255, 255, (int)(235 * a)), names[k]);
        }
        for (int k = 0; k < 72; ++k) {
            if (k % 9 == 0) continue;
            float x = bearingX(k * PI / 36);
            if (std::abs(x - cx) > w * 0.5f - 4) continue;
            float a = 1.f - std::abs(x - cx) / (w * 0.5f);
            dl->AddLine(ImVec2(x, y + 18 * S), ImVec2(x, y + 22 * S), IM_COL32(255, 255, 255, (int)(110 * a)));
        }
        dl->AddTriangleFilled(ImVec2(cx, y + 25 * S), ImVec2(cx - 4 * S, y + 31 * S), ImVec2(cx + 4 * S, y + 31 * S), white);
        if (phone_.hasWaypoint) {
            vec2 d = phone_.waypoint - vec2(player_.pos.x, player_.pos.z);
            float b = std::atan2(d.x, -d.y);
            float x = std::clamp(bearingX(b), cx - w * 0.5f + 8, cx + w * 0.5f - 8);
            ui::glyph(dl, ui::ico::PIN, ImVec2(x, y + 10 * S), 15 * S, ui::kWaypoint, true);
            char dist[32];
            float m = glm::length(d);
            if (m > 1000) std::snprintf(dist, sizeof dist, "%.1f km", m / 1000.f);
            else std::snprintf(dist, sizeof dist, "%d m", (int)m);
            ui::textCentered(dl, ui::font(ui::F_LABEL), 14 * S, ImVec2(x, y + 42 * S), IM_COL32(220, 170, 255, 255), dist);
            if (m < 12.f) phone_.hasWaypoint = false;
        }
        if (phone_.hasPin) {
            vec2 d = phone_.pin - vec2(player_.pos.x, player_.pos.z);
            float b = std::atan2(d.x, -d.y);
            float x = std::clamp(bearingX(b), cx - w * 0.5f + 8, cx + w * 0.5f - 8);
            ui::glyph(dl, ui::ico::PIN, ImVec2(x, y + 10 * S), 15 * S, IM_COL32(255, 200, 40, 255), true);
            char dist[32];
            float m = glm::length(d);
            if (m > 1000) std::snprintf(dist, sizeof dist, "%.1f km", m / 1000.f);
            else std::snprintf(dist, sizeof dist, "%d m", (int)m);
            ui::textCentered(dl, ui::font(ui::F_LABEL), 14 * S, ImVec2(x, y + 42 * S), IM_COL32(255, 214, 120, 255), dist);
        }
    }

    // ---- top-left: objective card with a persistent how-to guide, travel tag and distance ----
    bool menuOpen = phone_.open || inventoryOpen_ || openContainer_ >= 0 || st_.shopOpen >= 0 || st_.craftOpen || bigMap_ || cookOpen_ != -2;
    if (!phone_.tasks.empty()) ui::objective(phone_.tasks.front());
    if (!ui::objectiveText().empty() && !menuOpen) {
        const quest::Step* step = (st_.step < (int)st_.steps.size() && st_.entered) ? &st_.steps[st_.step] : nullptr;
        std::string guide = step ? (step->guideText.empty() ? step->hintText : step->guideText) : "";
        float age = ui::objectiveAge();
        float a = std::min(1.f, age * 2.f);
        float W = 470 * S, pad = 14 * S;
        ImVec2 p(26 * S, 24 * S);
        ImFont* fT = ui::font(ui::F_BOLD);
        ImFont* fG = ui::font(ui::F_SMALL);
        float fsT = 21 * S, fsG = 16.5f * S;
        ImVec2 tS = fT->CalcTextSizeA(fsT, 1e9f, W - 2 * pad, ui::objectiveText().c_str());
        ImVec2 gS = guide.empty() ? ImVec2(0, 0) : fG->CalcTextSizeA(fsG, 1e9f, W - 2 * pad, guide.c_str());
        // travel tag + context warning
        int need = step ? step->need : 0;
        const char* needTxt = nullptr;
        unsigned needIco = 0;
        switch (need) {
            case quest::N_FOOT: needTxt = "On foot", needIco = ui::ico::RUN; break;
            case quest::N_TRUCK: needTxt = "Drive the truck", needIco = ui::ico::TRUCK; break;
            case quest::N_TRAILER: needTxt = "Truck + boat trailer", needIco = ui::ico::TRUCK; break;
            case quest::N_BOAT: needTxt = "Take the boat", needIco = ui::ico::SHIP; break;
            case quest::N_DIVE: needTxt = "Swim & dive", needIco = ui::ico::SWIM; break;
            case quest::N_PLANE: needTxt = "Fly the plane", needIco = ui::ico::PLANE; break;
            case quest::N_RAFT: needTxt = "Take the raft", needIco = ui::ico::WATER; break;
            default: break;
        }
        std::string warn;
        float dist = -1;
        vec3 me = veh::isDriving() ? veh::get((veh::Kind)veh::driving()).pos : player_.pos;
        if (phone_.hasWaypoint) dist = glm::length(phone_.waypoint - vec2(me.x, me.z));
        if (!st_.onIsland) {
            if ((need == quest::N_TRUCK || need == quest::N_TRAILER) && !veh::isDriving() && dist > 150.f) warn = "Get in your truck first (E next to it).";
            if (need == quest::N_TRAILER && !veh::get(veh::Trailer).hitched) warn = "Hitch the boat trailer to the truck first (it's parked at home).";
            if (need == quest::N_BOAT && veh::get(veh::Boat).onTrailer)
                warn = veh::get(veh::Trailer).hitched ? "Launch the boat first: back the trailer down the marina boat ramp."
                                                      : "The boat is on its trailer: hitch it to the truck and tow it to the marina ramp.";
        }
        ImVec2 wS = warn.empty() ? ImVec2(0, 0) : fG->CalcTextSizeA(fsG, 1e9f, W - 2 * pad - 20 * S, warn.c_str());
        float H = pad + 16 * S + tS.y + (guide.empty() ? 0 : 8 * S + gS.y) + 12 * S + 24 * S + (warn.empty() ? 0 : 8 * S + wS.y) + pad;
        dl->AddRectFilledMultiColor(p, ImVec2(p.x + W, p.y + H), ui::withAlpha(IM_COL32(8, 14, 22, 205), a), ui::withAlpha(IM_COL32(8, 14, 22, 150), a),
                                    ui::withAlpha(IM_COL32(8, 14, 22, 150), a), ui::withAlpha(IM_COL32(8, 14, 22, 205), a));
        dl->AddRectFilled(p, ImVec2(p.x + 3 * S, p.y + H), ui::withAlpha(ui::kGold, a));
        float y = p.y + pad;
        ui::textShadow(dl, ui::font(ui::F_LABEL), 13 * S, ImVec2(p.x + pad, y), ui::withAlpha(ui::kGold, a), "OBJECTIVE");
        y += 16 * S;
        dl->AddText(fT, fsT, ImVec2(p.x + pad, y), ui::withAlpha(white, a), ui::objectiveText().c_str(), nullptr, W - 2 * pad);
        y += tS.y;
        if (!guide.empty()) {
            y += 8 * S;
            dl->AddText(fG, fsG, ImVec2(p.x + pad, y), ui::withAlpha(IM_COL32(205, 216, 228, 255), a), guide.c_str(), nullptr, W - 2 * pad);
            y += gS.y;
        }
        y += 12 * S;
        float x = p.x + pad;
        auto chip = [&](unsigned ic, const std::string& t, ImU32 col) {
            ImFont* f = ui::font(ui::F_LABEL);
            ImVec2 ts = f->CalcTextSizeA(14 * S, 1e9f, 0, t.c_str());
            float w = ts.x + 34 * S;
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + 24 * S), ui::withAlpha(IM_COL32(255, 255, 255, 22), a), 12 * S);
            dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + 24 * S), ui::withAlpha(col, a * 0.7f), 12 * S);
            ui::glyph(dl, ic, ImVec2(x + 14 * S, y + 12 * S), 12 * S, ui::withAlpha(col, a), false);
            dl->AddText(f, 14 * S, ImVec2(x + 26 * S, y + 12 * S - ts.y * 0.5f), ui::withAlpha(IM_COL32(235, 240, 245, 255), a), t.c_str());
            x += w + 8 * S;
        };
        if (needTxt) chip(needIco, needTxt, IM_COL32(120, 200, 255, 255));
        if (dist >= 0) {
            const char* dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
            vec2 d = phone_.waypoint - vec2(me.x, me.z);
            float b = std::atan2(d.x, -d.y);
            int di = ((int)std::lround(b / (PI / 4)) % 8 + 8) % 8;
            char t[48];
            if (dist > 1000) std::snprintf(t, sizeof t, "%.1f km %s", dist / 1000.f, dirs[di]);
            else std::snprintf(t, sizeof t, "%d m %s", (int)dist, dirs[di]);
            chip(ui::ico::PIN, t, ui::kWaypoint);
        }
        if (!st_.onIsland && phone_.signal) chip(ui::ico::MAP, "M  map", IM_COL32(200, 200, 200, 255));
        y += 24 * S;
        if (!warn.empty()) {
            y += 8 * S;
            ui::glyph(dl, ui::ico::INFO, ImVec2(p.x + pad + 7 * S, y + 9 * S), 13 * S, ui::withAlpha(IM_COL32(255, 170, 70, 255), a), false);
            dl->AddText(fG, fsG, ImVec2(p.x + pad + 20 * S, y), ui::withAlpha(IM_COL32(255, 196, 120, 255), a), warn.c_str(), nullptr, W - 2 * pad - 20 * S);
        }
        ui::setHintTop(p.y + H + 10 * S);
    } else
        ui::setHintTop(menuOpen ? -1.f : 104 * S);

    // ---- bottom-left: thin need lines ----
    {
        bool island = world::onIsland(player_.pos.x, player_.pos.z);
        struct Row {
            unsigned icon;
            float v;
            ImU32 col;
        };
        float tempV = std::clamp(1.f - std::abs(n.temp - 37.f) / 3.f, 0.f, 1.f);
        Row rows[] = {{ui::ico::HEART, n.health / 100.f, IM_COL32(236, 84, 76, 255)},
                      {ui::ico::FOOD, n.hunger / 100.f, IM_COL32(242, 170, 72, 255)},
                      {ui::ico::DROP, n.thirst / 100.f, IM_COL32(86, 182, 250, 255)},
                      {ui::ico::BOLT, n.energy / 100.f, IM_COL32(240, 214, 90, 255)},
                      {n.temp < 37.f ? ui::ico::TEMP_LO : ui::ico::TEMP_HI, tempV, IM_COL32(150, 220, 230, 255)}};
        int count = island ? 5 : 4;
        bool low = false, changed = false;
        for (int k = 0; k < count; ++k) {
            if (rows[k].v < 0.3f) low = true;
            if (g_last[k] >= 0 && std::abs(rows[k].v - g_last[k]) > 0.004f) changed = true;
        }
        static float lastSample = 0;
        if (time_ - lastSample > 0.5f) {  // sample slowly so the natural drain doesn't count as "changed"
            for (int k = 0; k < count; ++k) g_last[k] = rows[k].v;
            lastSample = time_;
        } else
            changed = false;
        // big jumps (eating, damage) show the lines; slow drain doesn't
        static float prevH = n.health, prevF = n.hunger, prevW = n.thirst;
        if (std::abs(n.health - prevH) > 0.8f || std::abs(n.hunger - prevF) > 2.f || std::abs(n.thirst - prevW) > 2.f) g_needsHold = 8.f;
        prevH = n.health;
        prevF = n.hunger;
        prevW = n.thirst;
        (void)changed;
        bool alt = input::down(GLFW_KEY_LEFT_ALT);
        if (low || alt || inventoryOpen_ || player_.inWater()) g_needsHold = std::max(g_needsHold, 1.5f);
        g_needsHold -= dt;
        float target = g_needsHold > 0 ? 1.f : 0.f;
        g_needsVis += (target - g_needsVis) * std::min(1.f, dt * 4.f);

        float x = 34 * S, w = 118 * S, h = 3.f * S, gap = 17 * S;
        float y = ds.y - 34 * S - gap * (count - 1);
        // region name: small, centered under the compass (never collides with the stat lines)
        ui::textCentered(dl, ui::font(ui::F_LABEL), 14 * S, ImVec2(ds.x * 0.5f, 72 * S), IM_COL32(220, 228, 236, 190), world::regionName(player_.pos.x, player_.pos.z).c_str());
        // minimap above the stat lines (GPS; hidden without signal and while menus are open)
        if (!phone_.open && !inventoryOpen_ && !bigMap_ && st_.shopOpen < 0 && !st_.craftOpen && !player_.underwater()) {
            float R = 78 * S;
            float metres = veh::isDriving() ? (veh::driving() == veh::Plane ? 2400.f : 700.f) : 360.f;
            phone_.drawMinimap(player_, dl, ImVec2(x + R, y - 26 * S - R), R, metres);
        }
        if (g_needsVis > 0.01f)
            for (int k = 0; k < count; ++k) {
                float v = std::clamp(rows[k].v, 0.f, 1.f);
                bool crit = v < 0.2f;
                float pulse = crit ? 0.55f + 0.45f * std::sin(time_ * 7.f) : 1.f;
                float a = g_needsVis * (v < 0.3f ? 1.f : 0.92f);
                ImVec2 c(x + 7 * S, y + k * gap);
                ui::glyph(dl, rows[k].icon, c, 12 * S, ui::withAlpha(crit ? ui::kRed : IM_COL32(235, 240, 245, 255), a * pulse), true);
                ImVec2 a0(x + 20 * S, c.y - h * 0.5f), a1(a0.x + w, c.y + h * 0.5f);
                dl->AddRectFilled(ImVec2(a0.x - 1, a0.y - 1), ImVec2(a1.x + 1, a1.y + 1), ui::withAlpha(IM_COL32(0, 0, 0, 90), a));
                dl->AddRectFilled(a0, a1, ui::withAlpha(IM_COL32(255, 255, 255, 50), a));
                dl->AddRectFilled(a0, ImVec2(a0.x + w * v, a1.y), ui::withAlpha(rows[k].col, a * pulse));
            }
        // status effects as small tags to the right of the lines
        float tx = x + 20 * S + w + 14 * S, ty = y - 6 * S;
        auto tag = [&](unsigned ic, const char* t, ImU32 col) {
            ui::glyph(dl, ic, ImVec2(tx + 6 * S, ty + 8 * S), 12 * S, col, true);
            ui::textShadow(dl, ui::font(ui::F_LABEL), 14 * S, ImVec2(tx + 16 * S, ty), col, t);
            ty += 18 * S;
        };
        if (n.bleeding > 0.05f) tag(ui::ico::DROP, "BLEEDING", ui::kRed);
        if (n.sickness > 0.05f) tag(ui::ico::SKULL, "SICK", IM_COL32(170, 230, 90, 255));
        if (n.wet > 0.4f) tag(ui::ico::RAIN, "WET", IM_COL32(150, 200, 240, 255));
    }

    // ---- air (diving): thin centred line ----
    if (player_.state == PState::Dive || n.breath < 0.99f) {
        bool tank = player_.wearScuba && n.tankAir > 0;
        float v = std::clamp(tank ? n.tankAir / 300.f : n.breath, 0.f, 1.f);
        float w = 220 * S;
        ImVec2 p(ds.x * 0.5f - w * 0.5f, ds.y - 92 * S);
        char lbl[64];
        std::snprintf(lbl, sizeof lbl, "%s   %.1f m", tank ? "TANK" : "BREATH", std::max(0.f, player_.depth()));
        ui::glyph(dl, ui::ico::LUNGS, ImVec2(p.x - 14 * S, p.y + 1), 13 * S, white, true);
        ui::textShadow(dl, ui::font(ui::F_LABEL), 14 * S, ImVec2(p.x, p.y - 20 * S), dim, lbl);
        dl->AddRectFilled(ImVec2(p.x, p.y - 1.5f * S), ImVec2(p.x + w, p.y + 1.5f * S), IM_COL32(255, 255, 255, 50));
        ImU32 col = v < 0.25f ? ui::kRed : IM_COL32(120, 210, 255, 255);
        dl->AddRectFilled(ImVec2(p.x, p.y - 1.5f * S), ImVec2(p.x + w * v, p.y + 1.5f * S), col);
    }

    // ---- bottom-right: equipped item, minimal ----
    {
        std::string t = player_.equipped ? item(player_.equipped).name : "";
        if (!t.empty()) {
            ImFont* fh = ui::font(ui::F_HUDSM);
            float fs = 22 * S;
            ImVec2 tsz = fh->CalcTextSizeA(fs, 1e9f, 0, t.c_str());
            float right = ds.x - 34 * S, y = ds.y - 62 * S;
            ui::textShadow(dl, fh, fs, ImVec2(right - tsz.x, y), white, t.c_str());
            if (player_.equipped == IT_RIFLE) {
                std::string a = std::to_string(player_.pouch.count(IT_AMMO));
                ImVec2 as = fh->CalcTextSizeA(fs, 1e9f, 0, a.c_str());
                ui::textShadow(dl, fh, fs, ImVec2(right - tsz.x - as.x - 16 * S, y), ui::kGold, a.c_str());
            }
            float kx = right - 160 * S;
            ui::keycap(dl, ImVec2(kx, y + 30 * S), "Q", 18 * S, 0.8f);
            ui::textShadow(dl, ui::font(ui::F_LABEL), 13 * S, ImVec2(kx + 22 * S, y + 32 * S), dim, "SWITCH");
            ui::keycap(dl, ImVec2(kx + 80 * S, y + 30 * S), "H", 18 * S, 0.8f);
            ui::textShadow(dl, ui::font(ui::F_LABEL), 13 * S, ImVec2(kx + 102 * S, y + 32 * S), dim, "HOLSTER");
        }
    }
    ui::crosshair(player_.aiming || player_.firstPerson, false);
}
