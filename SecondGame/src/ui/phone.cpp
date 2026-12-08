#include "core/audio.h"
#include "ui/phone.h"

#include <imgui.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cmath>
#include <memory>

#include "core/jobs.h"
#include "game/items.h"
#include "game/player.h"
#include "ui/ui.h"
#include "world/structures.h"
#include "world/worldgen.h"

namespace {
// map covers the mainland + nearby sea (the island is "off the map")
constexpr float kMX0 = -2600.f, kMZ0 = -3000.f, kMX1 = 4200.f, kMZ1 = 1600.f;
constexpr int kMW = 1024, kMH = 693;

enum App { A_HOME, A_MSG, A_MAP, A_BANK, A_TASKS, A_DELIVERY, A_WEATHER };

struct GroceryItem {
    int id;
    int price;
};
const GroceryItem kGroceries[] = {{IT_SANDWICH, 9},  {IT_BEANS, 4},     {IT_ENERGYBAR, 3}, {IT_APPLE, 2},  {IT_BANANA, 2},
                                  {IT_WATER, 2},     {IT_SODA, 3},      {IT_COFFEE, 4},    {IT_BREAKFAST, 8}, {IT_FIRSTAID, 45},
                                  {IT_BANDAGE, 6}};
constexpr int kDeliveryFee = 15;

ImVec2 operator+(ImVec2 a, ImVec2 b) { return ImVec2(a.x + b.x, a.y + b.y); }

void appIcon(ImDrawList* dl, ImVec2 p, float s, ImU32 col, const char* glyph, const char* label, int badge) {
    dl->AddRectFilled(p, ImVec2(p.x + s, p.y + s), col, s * 0.24f);
    dl->AddRectFilledMultiColor(p, ImVec2(p.x + s, p.y + s * 0.5f), IM_COL32(255, 255, 255, 40), IM_COL32(255, 255, 255, 40),
                                IM_COL32(255, 255, 255, 0), IM_COL32(255, 255, 255, 0));
    ui::textCentered(dl, ui::font(ui::F_TITLE), 30, ImVec2(p.x + s * 0.5f, p.y + s * 0.5f), IM_COL32(255, 255, 255, 255), glyph, false);
    ui::textCentered(dl, ui::font(ui::F_SMALL), 14, ImVec2(p.x + s * 0.5f, p.y + s + 12), IM_COL32(235, 240, 245, 255), label, true);
    if (badge > 0) {
        ImVec2 b(p.x + s - 4, p.y + 4);
        dl->AddCircleFilled(b, 10, IM_COL32(235, 60, 50, 255));
        std::string n = std::to_string(badge);
        ui::textCentered(dl, ui::font(ui::F_SMALL), 13, b, IM_COL32(255, 255, 255, 255), n.c_str(), false);
    }
}
}  // namespace

const char* contactName(int c) {
    static const char* n[C_COUNT] = {"Uncle Ray", "Sam", "Deep Blue Dive Shop", "Calder Fish Market", "Calder Bank"};
    return c >= 0 && c < C_COUNT ? n[c] : "?";
}

void Phone::init() {
    // GPS map raster, built on worker threads (rows), uploaded on the main thread
    auto buf = std::make_shared<std::vector<uint8_t>>(kMW * kMH * 4);
    auto left = std::make_shared<std::atomic<int>>(0);
    const int rowsPerJob = 32;
    int nJobs = (kMH + rowsPerJob - 1) / rowsPerJob;
    left->store(nJobs);
    for (int j = 0; j < nJobs; ++j) {
        jobs().push([this, buf, left, j, rowsPerJob] {
            for (int y = j * rowsPerJob; y < std::min(kMH, (j + 1) * rowsPerJob); ++y)
                for (int x = 0; x < kMW; ++x) {
                    float wx = kMX0 + (x + 0.5f) / kMW * (kMX1 - kMX0);
                    float wz = kMZ0 + (y + 0.5f) / kMH * (kMZ1 - kMZ0);
                    float h = world::height(wx, wz);
                    float hx = world::height(wx + 8.f, wz), hz = world::height(wx, wz + 8.f);
                    float shade = std::clamp(1.f + ((h - hx) * 0.6f + (h - hz) * 0.6f) / 8.f, 0.6f, 1.35f);
                    glm::vec3 c;
                    if (h < 0) {
                        float d = std::clamp(-h / 60.f, 0.f, 1.f);
                        c = glm::mix(glm::vec3(0.45f, 0.78f, 0.85f), glm::vec3(0.1f, 0.25f, 0.45f), std::sqrt(d));
                    } else {
                        glm::vec4 b = world::biome(wx, wz, h);
                        c = glm::vec3(0.55f, 0.7f, 0.42f);
                        c = glm::mix(c, glm::vec3(0.86f, 0.8f, 0.62f), b.x);
                        c = glm::mix(c, glm::vec3(0.3f, 0.5f, 0.3f), b.y * 0.8f);
                        c = glm::mix(c, glm::vec3(0.6f, 0.75f, 0.5f), b.z * 0.6f);
                        c = glm::mix(c, glm::vec3(0.55f, 0.5f, 0.45f), std::clamp((h - 60.f) / 80.f, 0.f, 0.6f));
                        c *= shade;
                        float rw;
                        float rd = world::roadDistance(wx, wz, nullptr, &rw);
                        if (rd < rw * 0.5f + 1.5f) c = glm::vec3(0.97f, 0.97f, 0.95f);
                        else if (rd < rw * 0.5f + 4.f) c = glm::mix(c, glm::vec3(0.6f), 0.5f);
                        if (world::kAirfield.contains(wx, wz) && std::abs(wz + 1440.f) < 22.f && wx > 1650 && wx < 3150) c = glm::vec3(0.45f);
                    }
                    uint8_t* p = &(*buf)[(y * kMW + x) * 4];
                    p[0] = (uint8_t)(std::clamp(c.r, 0.f, 1.f) * 255);
                    p[1] = (uint8_t)(std::clamp(c.g, 0.f, 1.f) * 255);
                    p[2] = (uint8_t)(std::clamp(c.b, 0.f, 1.f) * 255);
                    p[3] = 255;
                }
            if (left->fetch_sub(1) == 1) {
                jobs().postMain([this, buf] {
                    // buildings on top
                    for (auto& b : structures::buildings()) {
                        int x0 = (int)((b.min.x - kMX0) / (kMX1 - kMX0) * kMW), x1 = (int)((b.max.x - kMX0) / (kMX1 - kMX0) * kMW);
                        int y0 = (int)((b.min.y - kMZ0) / (kMZ1 - kMZ0) * kMH), y1 = (int)((b.max.y - kMZ0) / (kMZ1 - kMZ0) * kMH);
                        bool shop = b.shop != structures::ShopKind::None || b.type == structures::BType::PlayerHouse;
                        for (int y = std::max(0, y0); y <= std::min(kMH - 1, y1); ++y)
                            for (int x = std::max(0, x0); x <= std::min(kMW - 1, x1); ++x) {
                                uint8_t* p = &(*buf)[(y * kMW + x) * 4];
                                p[0] = shop ? 230 : 196;
                                p[1] = shop ? 170 : 186;
                                p[2] = shop ? 120 : 176;
                            }
                    }
                    map_ = tex::fromRGBA(kMW, kMH, buf->data(), true, false);
                    mapReady_ = true;
                });
            }
        });
    }
}

int Phone::unreadTotal() const {
    int n = 0;
    for (int u : unread_) n += u;
    return n;
}

void Phone::receive(int c, const std::string& text, const std::string& stamp, bool notify) {
    msgs_[c].push_back({text, false, stamp});
    if (!(open && app_ == A_MSG && contact_ == c)) unread_[c]++;
    if (notify) {
        ui::toast(contactName(c), text, c == C_SAM ? IM_COL32(120, 200, 120, 255) : ui::kAccent, 7.f);
        buzz_ = 0.6f;
        audio::play(audio::S_PHONE, 0.5f);
    }
}
void Phone::send(int c, const std::string& text, const std::string& stamp) { msgs_[c].push_back({text, true, stamp}); }
void Phone::setReplies(int c, std::vector<std::string> options, std::function<void(int)> cb) {
    replies_[c] = std::move(options);
    replyCb_[c] = std::move(cb);
}
void Phone::bank(const std::string& what, int amount) {
    ledger_.push_back({what, amount});
    if (ledger_.size() > 60) ledger_.erase(ledger_.begin());
}

// =============================================================================================
void Phone::draw(Player& pl, float dt, const std::string& clock, int day) {
    buzz_ = std::max(0.f, buzz_ - dt);
    if (!open) return;
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    const float W = 380, H = std::min(760.f, ds.y - 60);
    float shake = buzz_ > 0 ? std::sin(buzz_ * 90.f) * 3.f : 0.f;
    ImGui::SetNextWindowPos(ImVec2(ds.x - W - 40 + shake, ds.y - H - 30));
    ImGui::SetNextWindowSize(ImVec2(W, H));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 36);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18, 16));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.03f, 0.04f, 0.06f, 0.98f));
    ImGui::Begin("##phone", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 wp = ImGui::GetWindowPos();
    // bezel + wallpaper
    dl->AddRect(wp, ImVec2(wp.x + W, wp.y + H), IM_COL32(70, 75, 85, 255), 36, 0, 4);
    dl->AddRectFilledMultiColor(ImVec2(wp.x + 6, wp.y + 40), ImVec2(wp.x + W - 6, wp.y + H - 30), IM_COL32(12, 40, 70, 255),
                                IM_COL32(10, 60, 80, 255), IM_COL32(8, 20, 35, 255), IM_COL32(6, 18, 30, 255));
    // status bar
    ImGui::PushFont(ui::font(ui::F_BOLD));
    ImGui::SetCursorPos(ImVec2(34, 14));
    ImGui::TextUnformatted(clock.c_str());
    ImGui::PopFont();
    {
        float x = wp.x + W - 90, y = wp.y + 30;
        for (int i = 0; i < 4; ++i)
            dl->AddRectFilled(ImVec2(x + i * 6, y - 4 - i * 3), ImVec2(x + i * 6 + 4, y),
                              signal ? IM_COL32(255, 255, 255, 255) : IM_COL32(255, 255, 255, 60));
        if (!signal) dl->AddText(ui::font(ui::F_SMALL), 13, ImVec2(x - 52, y - 14), IM_COL32(255, 120, 100, 255), "No SIM");
        dl->AddRect(ImVec2(x + 32, y - 13), ImVec2(x + 56, y), IM_COL32(255, 255, 255, 200), 3);
        dl->AddRectFilled(ImVec2(x + 34, y - 11), ImVec2(x + 50, y - 2), IM_COL32(120, 230, 120, 255), 2);
    }
    dl->AddRectFilled(ImVec2(wp.x + W * 0.5f - 45, wp.y + 12), ImVec2(wp.x + W * 0.5f + 45, wp.y + 32), IM_COL32(0, 0, 0, 255), 10);
    ImGui::SetCursorPos(ImVec2(18, 52));
    ImGui::BeginChild("##screen", ImVec2(W - 36, H - 110), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    switch (app_) {
        case A_HOME: drawHome(pl); break;
        case A_MSG: drawMessages(pl); break;
        case A_MAP: drawMap(pl); break;
        case A_BANK: drawBank(pl); break;
        case A_TASKS: drawTasks(); break;
        case A_DELIVERY: drawDelivery(pl); break;
        case A_WEATHER: drawWeather(); break;
    }
    ImGui::EndChild();
    // home bar
    ImGui::SetCursorPos(ImVec2(W * 0.5f - 60, H - 46));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(1, 1, 1, 0.0f));
    if (ImGui::Button("##homebar", ImVec2(120, 26))) {
        if (app_ == A_MSG && contact_ >= 0) contact_ = -1;
        else app_ = A_HOME;
    }
    ImGui::PopStyleColor();
    dl->AddRectFilled(ImVec2(wp.x + W * 0.5f - 60, wp.y + H - 30), ImVec2(wp.x + W * 0.5f + 60, wp.y + H - 25), IM_COL32(255, 255, 255, 200), 3);
    (void)day;
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);
}

void Phone::drawHome(Player& pl) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o = ImGui::GetCursorScreenPos();
    float cw = ImGui::GetContentRegionAvail().x;
    struct A {
        int app;
        ImU32 col;
        const char* g;
        const char* name;
    };
    const A apps[] = {{A_MSG, IM_COL32(60, 190, 90, 255), "M", "Messages"},  {A_MAP, IM_COL32(60, 140, 230, 255), "G", "Maps"},
                      {A_BANK, IM_COL32(40, 60, 90, 255), "$", "Bank"},       {A_TASKS, IM_COL32(240, 150, 40, 255), "!", "Tasks"},
                      {A_DELIVERY, IM_COL32(220, 60, 70, 255), "D", "Delivery"}, {A_WEATHER, IM_COL32(80, 170, 240, 255), "W", "Weather"},
                      {100, IM_COL32(230, 230, 230, 255), "*", "Flashlight"}};
    float s = 70, gap = (cw - 3 * s) / 4;
    ui::textCentered(dl, ui::font(ui::F_HUGE), 64, ImVec2(o.x + cw * 0.5f, o.y + 40), IM_COL32(255, 255, 255, 240),
                     signal ? "" : "", false);
    for (int i = 0; i < (int)(sizeof(apps) / sizeof(apps[0])); ++i) {
        int cx = i % 3, cy = i / 3;
        ImVec2 p(o.x + gap + cx * (s + gap), o.y + 30 + cy * (s + 46));
        int badge = apps[i].app == A_MSG ? unreadTotal() : apps[i].app == A_TASKS ? (int)tasks.size() : 0;
        ImU32 col = apps[i].col;
        if (apps[i].app == 100 && pl.flashlightOn) col = IM_COL32(255, 230, 120, 255);
        appIcon(dl, p, s, col, apps[i].g, apps[i].name, badge);
        ImGui::SetCursorScreenPos(p);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("app", ImVec2(s, s))) {
            if (apps[i].app == 100) {
                pl.flashlightOn = !pl.flashlightOn;
                if (onFlashlight) onFlashlight(pl.flashlightOn);
            } else {
                app_ = apps[i].app;
                contact_ = -1;
            }
        }
        ImGui::PopID();
    }
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + 400));
    ImGui::PushFont(ui::font(ui::F_SMALL));
    ImGui::TextDisabled("Balance");
    ImGui::PopFont();
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextColored(ImVec4(0.5f, 0.9f, 0.6f, 1), "%s", ui::money(pl.money).c_str());
    ImGui::PopFont();
    if (!tasks.empty()) {
        ImGui::PushFont(ui::font(ui::F_SMALL));
        ImGui::TextDisabled("Next");
        ImGui::PopFont();
        ImGui::TextWrapped("%s", tasks.front().c_str());
    }
}

void Phone::drawMessages(Player&) {
    if (contact_ < 0) {
        ImGui::PushFont(ui::font(ui::F_TITLE));
        ImGui::TextUnformatted("Messages");
        ImGui::PopFont();
        ImGui::Spacing();
        for (int c = 0; c < C_COUNT; ++c) {
            if (msgs_[c].empty()) continue;
            ImGui::PushID(c);
            ImVec2 p = ImGui::GetCursorScreenPos();
            float w = ImGui::GetContentRegionAvail().x;
            if (ImGui::Selectable("##c", false, 0, ImVec2(w, 58))) {
                contact_ = c;
                unread_[c] = 0;
            }
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImU32 av = c == C_SAM ? IM_COL32(90, 180, 110, 255) : c == C_UNCLE ? IM_COL32(200, 140, 60, 255) : IM_COL32(80, 120, 200, 255);
            dl->AddCircleFilled(ImVec2(p.x + 26, p.y + 29), 22, av);
            char ini[2] = {contactName(c)[0], 0};
            ui::textCentered(dl, ui::font(ui::F_BOLD), 20, ImVec2(p.x + 26, p.y + 29), IM_COL32(255, 255, 255, 255), ini, false);
            dl->AddText(ui::font(ui::F_BOLD), 18, ImVec2(p.x + 58, p.y + 6), IM_COL32(255, 255, 255, 255), contactName(c));
            std::string last = msgs_[c].back().text;
            if (last.size() > 34) last = last.substr(0, 32) + "...";
            dl->AddText(ui::font(ui::F_SMALL), 15, ImVec2(p.x + 58, p.y + 32), IM_COL32(170, 180, 190, 255), last.c_str());
            if (unread_[c]) dl->AddCircleFilled(ImVec2(p.x + w - 14, p.y + 29), 6, ui::kAccent);
            ImGui::PopID();
        }
        return;
    }
    int c = contact_;
    unread_[c] = 0;
    ImGui::PushFont(ui::font(ui::F_BOLD));
    if (ImGui::SmallButton("<")) contact_ = -1;
    ImGui::SameLine();
    ImGui::TextUnformatted(contactName(c));
    ImGui::PopFont();
    ImGui::Separator();
    float replyH = replies_[c].empty() ? 0.f : 46.f * replies_[c].size() + 8;
    ImGui::BeginChild("##thread", ImVec2(0, -replyH), ImGuiChildFlags_None, ImGuiWindowFlags_NoBackground);
    float w = ImGui::GetContentRegionAvail().x;
    for (auto& m : msgs_[c]) {
        ImFont* f = ui::font(ui::F_BODY);
        float maxW = w * 0.78f;
        ImVec2 ts = f->CalcTextSizeA(17, 1e9f, maxW - 20, m.text.c_str());
        ImVec2 p = ImGui::GetCursorScreenPos();
        float bw = ts.x + 22, bh = ts.y + 16;
        float x = m.fromMe ? p.x + w - bw : p.x;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(ImVec2(x, p.y), ImVec2(x + bw, p.y + bh), m.fromMe ? IM_COL32(40, 130, 220, 255) : IM_COL32(48, 54, 64, 255), 14);
        dl->AddText(f, 17, ImVec2(x + 11, p.y + 8), IM_COL32(255, 255, 255, 255), m.text.c_str(), nullptr, maxW - 20);
        ImGui::Dummy(ImVec2(w, bh));
        ImGui::PushFont(ui::font(ui::F_SMALL));
        if (!m.stamp.empty()) {
            ImGui::SetCursorPosX(m.fromMe ? w - ImGui::CalcTextSize(m.stamp.c_str()).x : 4);
            ImGui::TextDisabled("%s", m.stamp.c_str());
        }
        ImGui::PopFont();
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 40) ImGui::SetScrollHereY(1.0f);
    ImGui::EndChild();
    for (size_t i = 0; i < replies_[c].size(); ++i) {
        ImGui::PushID((int)i);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.5f, 0.86f, 0.85f));
        if (ImGui::Button(replies_[c][i].c_str(), ImVec2(-1, 38))) {
            auto cb = replyCb_[c];
            int idx = (int)i;
            msgs_[c].push_back({replies_[c][i], true, ""});
            replies_[c].clear();
            replyCb_[c] = nullptr;
            ImGui::PopStyleColor();
            ImGui::PopID();
            if (cb) cb(idx);
            break;
        }
        ImGui::PopStyleColor();
        ImGui::PopID();
    }
}

// Shared map view (phone Maps app and the full-screen M map): drag to pan, wheel zooms about the cursor,
// left click drops your own pin, right click removes it. Shows the story objective (purple), your pin
// (yellow), places and the player arrow.
void Phone::mapView(Player& pl, ImVec2 o, ImVec2 size, bool big) {
    float viewW = (big ? 2600.f : 1600.f) / mapZoom_, viewH = viewW * size.y / size.x;
    glm::vec2 c = mapCenter_;
    float u0 = (c.x - viewW * 0.5f - kMX0) / (kMX1 - kMX0), u1 = (c.x + viewW * 0.5f - kMX0) / (kMX1 - kMX0);
    float v0 = (c.y - viewH * 0.5f - kMZ0) / (kMZ1 - kMZ0), v1 = (c.y + viewH * 0.5f - kMZ0) / (kMZ1 - kMZ0);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 o1(o.x + size.x, o.y + size.y);
    dl->PushClipRect(o, o1, true);
    dl->AddRectFilled(o, o1, IM_COL32(28, 70, 110, 255), 12);
    dl->AddImageRounded((ImTextureID)(intptr_t)map_.id, o, o1, ImVec2(u0, v0), ImVec2(u1, v1), IM_COL32(255, 255, 255, 255), 12);
    auto toScreen = [&](glm::vec2 w) {
        return ImVec2(o.x + (w.x - (c.x - viewW * 0.5f)) / viewW * size.x, o.y + (w.y - (c.y - viewH * 0.5f)) / viewH * size.y);
    };
    auto toWorld = [&](ImVec2 m) {
        return glm::vec2(c.x - viewW * 0.5f + (m.x - o.x) / size.x * viewW, c.y - viewH * 0.5f + (m.y - o.y) / size.y * viewH);
    };
    float ms = big ? 1.25f : 1.f;
    ImVec2 mouse = ImGui::GetIO().MousePos;
    int hoverMarker = -1;
    for (int k = 0; k < (int)markers.size(); ++k) {
        const MapMarker& m = markers[k];
        ImVec2 s = toScreen(m.p);
        float r = 9 * ms;
        bool hov = (mouse.x - s.x) * (mouse.x - s.x) + (mouse.y - s.y) * (mouse.y - s.y) < r * r * 2.f;
        if (hov) hoverMarker = k;
        dl->AddCircleFilled(ImVec2(s.x + 1, s.y + 2), r, IM_COL32(0, 0, 0, 90));
        dl->AddCircleFilled(s, r * (hov ? 1.2f : 1.f), m.color);
        dl->AddCircle(s, r * (hov ? 1.2f : 1.f), IM_COL32(255, 255, 255, 255), 0, 1.5f);
        char g[2] = {m.icon, 0};
        ui::textCentered(dl, ui::font(ui::F_SMALL), 13 * ms, s, IM_COL32(255, 255, 255, 255), g, false);
        if (mapZoom_ > (big ? 0.9f : 1.4f) || hov) {
            ImFont* f = ui::font(ui::F_SMALL);
            ImVec2 ts = f->CalcTextSizeA(14 * ms, 1e9f, 0, m.label.c_str());
            ImVec2 tp(s.x + r + 4, s.y - ts.y * 0.5f);
            dl->AddRectFilled(ImVec2(tp.x - 3, tp.y - 1), ImVec2(tp.x + ts.x + 3, tp.y + ts.y + 1), IM_COL32(255, 255, 255, 200), 4);
            dl->AddText(f, 14 * ms, tp, IM_COL32(20, 25, 30, 255), m.label.c_str());
        }
    }
    auto drawPin = [&](glm::vec2 w, ImU32 col, const char* label) {
        ImVec2 s = toScreen(w);
        float k = ms;
        dl->AddTriangleFilled(ImVec2(s.x, s.y), ImVec2(s.x - 8 * k, s.y - 18 * k), ImVec2(s.x + 8 * k, s.y - 18 * k), col);
        dl->AddCircleFilled(ImVec2(s.x, s.y - 20 * k), 9 * k, col);
        dl->AddCircleFilled(ImVec2(s.x, s.y - 20 * k), 3.5f * k, IM_COL32(255, 255, 255, 255));
        if (big && label && label[0]) {
            ImFont* f = ui::font(ui::F_BOLD);
            ImVec2 ts = f->CalcTextSizeA(15, 1e9f, 0, label);
            ImVec2 tp(s.x - ts.x * 0.5f, s.y - 52 * k);
            dl->AddRectFilled(ImVec2(tp.x - 6, tp.y - 3), ImVec2(tp.x + ts.x + 6, tp.y + ts.y + 3), IM_COL32(10, 14, 20, 220), 6);
            dl->AddText(f, 15, tp, IM_COL32(255, 255, 255, 255), label);
        }
    };
    glm::vec2 me(pl.pos.x, pl.pos.z);
    if (hasPin) {
        dl->AddLine(toScreen(me), toScreen(pin), IM_COL32(255, 210, 60, 150), 2.f * ms);
        drawPin(pin, IM_COL32(255, 200, 40, 255), pinLabel.c_str());
    }
    if (hasWaypoint) {
        dl->AddLine(toScreen(me), toScreen(waypoint), IM_COL32(200, 90, 255, 130), 2.f * ms);
        drawPin(waypoint, IM_COL32(200, 80, 255, 255), "Objective");
    }
    {  // player arrow
        ImVec2 s = toScreen(me);
        glm::vec2 f(-std::sin(pl.yaw), -std::cos(pl.yaw)), r(-f.y, f.x);
        f *= ms, r *= ms;
        auto P = [&](glm::vec2 v) { return ImVec2(s.x + v.x, s.y + v.y); };
        dl->AddCircleFilled(s, 13 * ms, IM_COL32(40, 140, 255, 70));
        dl->AddTriangleFilled(P(f * 11.f), P(-f * 7.f + r * 7.f), P(-f * 7.f - r * 7.f), IM_COL32(40, 140, 255, 255));
        dl->AddTriangle(P(f * 11.f), P(-f * 7.f + r * 7.f), P(-f * 7.f - r * 7.f), IM_COL32(255, 255, 255, 255), 1.5f);
    }
    if (big) {  // scale bar
        float metres = viewW > 3000 ? 1000.f : viewW > 1200 ? 500.f : viewW > 500 ? 200.f : 100.f;
        float px = metres / viewW * size.x;
        ImVec2 b(o.x + 20, o1.y - 24);
        dl->AddRectFilled(ImVec2(b.x - 6, b.y - 20), ImVec2(b.x + px + 6, b.y + 8), IM_COL32(10, 14, 20, 170), 4);
        dl->AddLine(b, ImVec2(b.x + px, b.y), IM_COL32(255, 255, 255, 255), 3.f);
        char t[32];
        std::snprintf(t, sizeof t, metres >= 1000 ? "%.0f km" : "%.0f m", metres >= 1000 ? metres / 1000 : metres);
        dl->AddText(ImVec2(b.x, b.y - 18), IM_COL32(255, 255, 255, 255), t);
    }
    dl->PopClipRect();
    ImGui::SetCursorScreenPos(o);
    ImGui::InvisibleButton("##map", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    if (ImGui::IsItemActive() && ImGui::IsMouseDragging(0, 3.f)) {
        ImVec2 d = ImGui::GetIO().MouseDelta;
        mapCenter_ -= glm::vec2(d.x / size.x * viewW, d.y / size.y * viewH);
    } else if (ImGui::IsItemDeactivated() && ImGui::GetIO().MouseDragMaxDistanceSqr[0] < 16.f && ImGui::IsMouseReleased(0)) {
        if (hoverMarker >= 0) {
            pin = markers[hoverMarker].p;
            pinLabel = markers[hoverMarker].label;
        } else {
            pin = toWorld(mouse);
            pinLabel = "Your pin";
        }
        hasPin = true;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseClicked(1)) hasPin = false;
    if (ImGui::IsItemHovered() && ImGui::GetIO().MouseWheel != 0) {
        glm::vec2 before = toWorld(mouse);
        mapZoom_ = std::clamp(mapZoom_ * (ImGui::GetIO().MouseWheel > 0 ? 1.25f : 0.8f), 0.4f, 8.f);
        float nW = (big ? 2600.f : 1600.f) / mapZoom_, nH = nW * size.y / size.x;
        glm::vec2 after(c.x - nW * 0.5f + (mouse.x - o.x) / size.x * nW, c.y - nH * 0.5f + (mouse.y - o.y) / size.y * nH);
        mapCenter_ += before - after;  // zoom about the cursor
    }
    if (ImGui::IsItemHovered() && hoverMarker >= 0) ImGui::SetTooltip("%s\nClick to set a route here", markers[hoverMarker].label.c_str());
    mapCenter_.x = std::clamp(mapCenter_.x, kMX0, kMX1);
    mapCenter_.y = std::clamp(mapCenter_.y, kMZ0, kMZ1);
}

void Phone::drawMap(Player& pl) {
    if (!signal) {
        ImGui::Dummy(ImVec2(0, 200));
        ImGui::TextWrapped("No signal. GPS unavailable.");
        return;
    }
    if (!mapReady_) {
        ImGui::TextUnformatted("Loading map...");
        return;
    }
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 size(avail.x, avail.y - 130);
    ImVec2 o = ImGui::GetCursorScreenPos();
    mapView(pl, o, size, false);
    ImGui::SetCursorScreenPos(ImVec2(o.x, o.y + size.y + 6));
    if (ImGui::Button("Me")) mapCenter_ = glm::vec2(pl.pos.x, pl.pos.z);
    ImGui::SameLine();
    if (ImGui::Button("+")) mapZoom_ = std::min(8.f, mapZoom_ * 1.4f);
    ImGui::SameLine();
    if (ImGui::Button("-")) mapZoom_ = std::max(0.4f, mapZoom_ / 1.4f);
    ImGui::SameLine();
    if (hasPin && ImGui::Button("Clear pin")) hasPin = false;
    ImGui::PushFont(ui::font(ui::F_SMALL));
    ImGui::BeginChild("##places", ImVec2(0, 0));
    for (auto& m : markers) {
        if (ImGui::Selectable(m.label.c_str())) {
            pin = m.p;
            hasPin = true;
            pinLabel = m.label;
            mapCenter_ = m.p;
        }
        if (hasPin && pinLabel == m.label) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.f, 0.8f, 0.2f, 1), "  pinned");
        }
    }
    ImGui::EndChild();
    ImGui::PopFont();
}

void Phone::drawBigMap(Player& pl, bool& open) {
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImGui::SetNextWindowPos(ImVec2(30, 30));
    ImGui::SetNextWindowSize(ImVec2(ds.x - 60, ds.y - 60));
    ImGui::Begin("##bigmap", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings);
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted("Map");
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextDisabled("   Click: drop a pin (or click a place)    Drag: move    Scroll: zoom    Right click: remove pin    M / Esc: close");
    if (!signal || !mapReady_) {
        ImGui::Dummy(ImVec2(0, 60));
        ImGui::PushFont(ui::font(ui::F_TITLE));
        ImGui::TextUnformatted(signal ? "Loading map..." : "No signal out here - your phone's GPS doesn't work on the island.");
        ImGui::PopFont();
        ImGui::TextWrapped("Use the compass at the top of the screen and the objective card: the purple marker still points the way.");
        if (ImGui::Button("Close", ImVec2(160, 34))) open = false;
        ImGui::End();
        return;
    }
    static bool centred = false;
    if (!centred) mapCenter_ = glm::vec2(pl.pos.x, pl.pos.z), centred = true;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    float side = 330.f;
    ImVec2 o = ImGui::GetCursorScreenPos();
    mapView(pl, o, ImVec2(avail.x - side - 12, avail.y), true);
    ImGui::SetCursorScreenPos(ImVec2(o.x + avail.x - side, o.y));
    ImGui::BeginChild("##legend", ImVec2(side, avail.y), ImGuiChildFlags_Borders);
    ImGui::PushFont(ui::font(ui::F_BOLD));
    ImGui::TextUnformatted("Route");
    ImGui::PopFont();
    glm::vec2 me(pl.pos.x, pl.pos.z);
    if (hasWaypoint) {
        ImGui::TextColored(ImVec4(0.8f, 0.4f, 1.f, 1), "Objective: %.1f km", glm::length(waypoint - me) / 1000.f);
        ImGui::TextWrapped("%s", waypointLabel.c_str());
        if (ImGui::Button("Show objective", ImVec2(-1, 28))) mapCenter_ = waypoint;
    }
    if (hasPin) {
        ImGui::TextColored(ImVec4(1.f, 0.8f, 0.2f, 1), "Your pin: %s  (%.1f km)", pinLabel.c_str(), glm::length(pin - me) / 1000.f);
        if (ImGui::Button("Show pin", ImVec2(160, 28))) mapCenter_ = pin;
        ImGui::SameLine();
        if (ImGui::Button("Remove pin", ImVec2(-1, 28))) hasPin = false;
    } else
        ImGui::TextDisabled("No pin. Click the map or a place below.");
    if (ImGui::Button("Centre on me", ImVec2(-1, 28))) mapCenter_ = me;
    ImGui::Separator();
    ImGui::PushFont(ui::font(ui::F_BOLD));
    ImGui::TextUnformatted("Places");
    ImGui::PopFont();
    ImGui::PushFont(ui::font(ui::F_SMALL));
    for (auto& m : markers) {
        ImGui::PushID(&m);
        ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + 9, p.y + 10), 8, m.color);
        char g[2] = {m.icon, 0};
        ui::textCentered(ImGui::GetWindowDrawList(), ui::font(ui::F_SMALL), 12, ImVec2(p.x + 9, p.y + 10), IM_COL32(255, 255, 255, 255), g, false);
        ImGui::SetCursorScreenPos(ImVec2(p.x + 24, p.y));
        char lbl[128];
        std::snprintf(lbl, sizeof lbl, "%s   %.1f km", m.label.c_str(), glm::length(m.p - me) / 1000.f);
        if (ImGui::Selectable(lbl, hasPin && pinLabel == m.label)) {
            pin = m.p;
            pinLabel = m.label;
            hasPin = true;
            mapCenter_ = m.p;
        }
        ImGui::PopID();
    }
    ImGui::PopFont();
    ImGui::EndChild();
    ImGui::End();
}

void Phone::drawBank(Player& pl) {
    ImGui::PushFont(ui::font(ui::F_SMALL));
    ImGui::TextDisabled("CALDER COASTAL BANK  -  Checking");
    ImGui::PopFont();
    ImGui::PushFont(ui::font(ui::F_HUGE));
    ImGui::TextColored(ImVec4(0.5f, 0.92f, 0.6f, 1), "%s", ui::money(pl.money).c_str());
    ImGui::PopFont();
    ImGui::Separator();
    ImGui::TextDisabled("Recent activity");
    for (auto it = ledger_.rbegin(); it != ledger_.rend(); ++it) {
        ImGui::TextUnformatted(it->first.c_str());
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 70);
        ImGui::TextColored(it->second >= 0 ? ImVec4(0.5f, 0.9f, 0.6f, 1) : ImVec4(1, 0.5f, 0.45f, 1), "%s%s", it->second >= 0 ? "+" : "",
                           ui::money(it->second).c_str());
    }
}

void Phone::drawTasks() {
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted("Tasks");
    ImGui::PopFont();
    if (tasks.empty()) ImGui::TextDisabled("Nothing right now. Enjoy the sun.");
    for (size_t i = 0; i < tasks.size(); ++i) {
        ImGui::TextColored(i == 0 ? ImVec4(1, 0.75f, 0.3f, 1) : ImVec4(0.7f, 0.75f, 0.8f, 1), i == 0 ? ">" : "-");
        ImGui::SameLine();
        ImGui::TextWrapped("%s", tasks[i].c_str());
    }
}

void Phone::drawDelivery(Player& pl) {
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted("QuickCart");
    ImGui::PopFont();
    ImGui::TextDisabled("Delivered to your door in ~30 min. Fee %s", ui::money(kDeliveryFee).c_str());
    if (!signal) {
        ImGui::TextWrapped("No signal.");
        return;
    }
    if (deliveryPending) {
        ImGui::TextColored(ImVec4(1, 0.8f, 0.3f, 1), "Your order is on the way!");
        return;
    }
    int total = 0;
    ImGui::BeginChild("##cart", ImVec2(0, -90));
    int n = (int)(sizeof(kGroceries) / sizeof(kGroceries[0]));
    for (int i = 0; i < n; ++i) {
        ImGui::PushID(i);
        ImGui::TextUnformatted(item(kGroceries[i].id).name);
        ImGui::SameLine(170);
        ImGui::TextDisabled("%s", ui::money(kGroceries[i].price).c_str());
        ImGui::SameLine(220);
        if (ImGui::SmallButton("-") && cart_[i] > 0) cart_[i]--;
        ImGui::SameLine();
        ImGui::Text("%d", cart_[i]);
        ImGui::SameLine();
        if (ImGui::SmallButton("+") && cart_[i] < 9) cart_[i]++;
        total += cart_[i] * kGroceries[i].price;
        ImGui::PopID();
    }
    ImGui::EndChild();
    bool any = total > 0;
    if (any) total += kDeliveryFee;
    ImGui::Text("Total: %s", ui::money(total).c_str());
    ImGui::BeginDisabled(!any || pl.money < total);
    if (ui::bigButton(pl.money < total && any ? "Not enough money" : "Order now", -1, true)) {
        std::vector<std::pair<int, int>> order;
        for (int i = 0; i < n; ++i)
            if (cart_[i]) order.push_back({kGroceries[i].id, cart_[i]});
        for (int i = 0; i < 16; ++i) cart_[i] = 0;
        deliveryPending = true;
        if (onOrder) onOrder(order, total);
    }
    ImGui::EndDisabled();
}

void Phone::drawWeather() {
    ImGui::PushFont(ui::font(ui::F_TITLE));
    ImGui::TextUnformatted("Port Calder");
    ImGui::PopFont();
    ImGui::PushFont(ui::font(ui::F_HUGE));
    ImGui::TextUnformatted(signal ? weatherText.substr(0, weatherText.find(',')).c_str() : "--");
    ImGui::PopFont();
    ImGui::TextWrapped("%s", signal ? weatherText.c_str() : "No signal");
}

void Phone::drawMinimap(Player& pl, ImDrawList* dl, ImVec2 o, float R, float metres) {
    if (!signal || !mapReady_) return;
    glm::vec2 c(pl.pos.x, pl.pos.z);
    if (c.x < kMX0 || c.x > kMX1 || c.y < kMZ0 || c.y > kMZ1) return;
    float half = metres * 0.5f;
    float u0 = (c.x - half - kMX0) / (kMX1 - kMX0), u1 = (c.x + half - kMX0) / (kMX1 - kMX0);
    float v0 = (c.y - half - kMZ0) / (kMZ1 - kMZ0), v1 = (c.y + half - kMZ0) / (kMZ1 - kMZ0);
    dl->AddCircleFilled(ImVec2(o.x + 2, o.y + 3), R + 3, IM_COL32(0, 0, 0, 90), 64);
    dl->AddCircleFilled(o, R, IM_COL32(28, 70, 110, 255), 64);
    dl->AddImageRounded((ImTextureID)(intptr_t)map_.id, ImVec2(o.x - R, o.y - R), ImVec2(o.x + R, o.y + R), ImVec2(u0, v0), ImVec2(u1, v1),
                        IM_COL32(255, 255, 255, 235), R);
    auto toScreen = [&](glm::vec2 w, bool clampEdge) {
        glm::vec2 d = (w - c) / half * R;
        float l = glm::length(d);
        if (clampEdge && l > R - 7) d *= (R - 7) / l;
        return ImVec2(o.x + d.x, o.y + d.y);
    };
    for (auto& m : markers) {
        if (glm::length(m.p - c) > half * 0.97f) continue;
        ImVec2 s = toScreen(m.p, false);
        dl->AddCircleFilled(s, 6, m.color);
        dl->AddCircle(s, 6, IM_COL32(255, 255, 255, 220), 0, 1.2f);
    }
    if (hasPin) {
        ImVec2 s = toScreen(pin, true);
        dl->AddCircleFilled(s, 6, IM_COL32(255, 200, 40, 255));
        dl->AddCircle(s, 6, IM_COL32(255, 255, 255, 255), 0, 1.5f);
    }
    if (hasWaypoint) {  // always visible: clamped to the rim when far away
        ImVec2 s = toScreen(waypoint, true);
        dl->AddCircleFilled(s, 6, IM_COL32(240, 60, 200, 255));
        dl->AddCircle(s, 6, IM_COL32(255, 255, 255, 255), 0, 1.5f);
    }
    glm::vec2 f(-std::sin(pl.yaw), -std::cos(pl.yaw)), r(-f.y, f.x);
    auto P = [&](glm::vec2 v) { return ImVec2(o.x + v.x, o.y + v.y); };
    dl->AddTriangleFilled(P(f * 10.f), P(-f * 6.f + r * 6.5f), P(-f * 6.f - r * 6.5f), IM_COL32(40, 140, 255, 255));
    dl->AddTriangle(P(f * 10.f), P(-f * 6.f + r * 6.5f), P(-f * 6.f - r * 6.5f), IM_COL32(255, 255, 255, 255), 1.5f);
    dl->AddCircle(o, R, IM_COL32(255, 255, 255, 150), 64, 2.f);
    ui::textCentered(dl, ui::font(ui::F_LABEL), 13, ImVec2(o.x, o.y - R + 10), IM_COL32(255, 255, 255, 230), "N");
}
