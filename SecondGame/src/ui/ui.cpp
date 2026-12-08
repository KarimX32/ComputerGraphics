#include "ui/ui.h"

#include <algorithm>
#include <cmath>
#include <deque>
#include <vector>

#include "core/log.h"
#include "core/paths.h"

namespace ui {
namespace {
ImFont* g_fonts[F_COUNT] = {};
float g_iconSize[3] = {16, 24, 40};

struct Toast {
    std::string title, text;
    ImU32 color;
    float t = 0, dur;
};
std::deque<Toast> g_toasts;
float g_toastInset = 0;  // pushes toasts left of the open phone
struct Sub {
    std::string speaker, text;
    float t = 0, dur = 0;
};
Sub g_sub;
struct Card {
    std::string title, sub;
    float t = 0, dur = 0;
};
Card g_card;
struct Hint {
    std::string text;
    float t = 0, dur = 0;
};
Hint g_hint;
struct Prompt {
    std::string key, text;
    bool enabled = true, set = false;
};
Prompt g_prompt;
float g_promptA = 0;
std::string g_promptLastText;
bool g_cross = false, g_crossHit = false;
std::string g_progLabel;
float g_prog = -1;
bool g_hide = false;
std::string g_objective;
float g_objectiveT = 0;
MenuHooks g_hooks;

ImFont* tryFont(const std::string& path, float size, const ImFontConfig* cfg = nullptr, const ImWchar* ranges = nullptr) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return nullptr;
    std::fclose(f);
    return ImGui::GetIO().Fonts->AddFontFromFileTTF(path.c_str(), size, cfg, ranges);
}

float fadeInOut(float t, float dur, float in = 0.35f, float out = 0.6f) {
    return std::clamp(std::min(t / in, (dur - t) / out), 0.f, 1.f);
}
float smooth(float x) {
    x = std::clamp(x, 0.f, 1.f);
    return x * x * (3 - 2 * x);
}

// Every icon codepoint used anywhere (keeps the atlas small).
const unsigned kIcons[] = {
    ico::HEART, ico::DROP, ico::FOOD, ico::BOLT, ico::LUNGS, ico::TEMP, ico::TEMP_HI, ico::TEMP_LO, ico::MSG, ico::COMMENTS,
    ico::MAP, ico::PIN, ico::ARROW, ico::BANK, ico::WALLET, ico::CART, ico::TRUCK, ico::TASKS, ico::CAMERA, ico::BULB,
    ico::SUN, ico::MOON, ico::CLOUD, ico::CLOUD_SUN, ico::RAIN, ico::STORM, ico::WIND, ico::GEAR, ico::NOTE, ico::BOOK,
    ico::SIGNAL, ico::BATTERY, ico::WIFI, ico::LEFT, ico::RIGHT, ico::XMARK, ico::CHECK, ico::PLUS, ico::MINUS, ico::HOUSE,
    ico::FISH, ico::ANCHOR, ico::GEM, ico::COINS, ico::TOOLBOX, ico::WRENCH, ico::TRASH, ico::BOX, ico::BAG, ico::HAND,
    ico::SKULL, ico::BANDAGE, ico::MEDKIT, ico::MUG, ico::APPLE, ico::FLAG, ico::USER, ico::PHONE, ico::MOBILE, ico::BAN,
    ico::CROSSHAIR, ico::FIRE, ico::SNOW, ico::CLOCK, ico::PLAY, ico::SAVE, ico::EXIT, ico::SLIDERS, ico::KEYBOARD,
    ico::DESKTOP, ico::VOLUME, ico::MOUSE, ico::FILM, ico::INFO, ico::POWER, ico::IMAGES, ico::WEIGHT, ico::SHIRT,
    ico::STAR, ico::SEND, ico::RECEIPT, ico::ROUTE, ico::SWIM, ico::RUN, ico::BELL, ico::LIST, ico::GRID, ico::LAYERS,
    ico::DIZZY, ico::PLANE, ico::SHIP, ico::STORE, ico::CIRCLE, ico::LOCATION, ico::COMPASS, ico::PAW, ico::ARROW_UP,
    ico::ARROW_DOWN, ico::HAMMER, ico::SEEDLING, ico::MOUNTAIN, ico::WATER, ico::SCISSORS, ico::ROTATE, ico::EYE,
    ico::PAUSE, ico::BARS, ico::GUN, ico::CARROT, ico::BOTTLE, ico::SHOE, ico::MASK, ico::LEAF, ico::TREE, ico::CUBES,
    ico::LINK, ico::WAND};
std::vector<ImWchar> g_iconRanges;
}  // namespace

ImU32 withAlpha(ImU32 c, float a) {
    int al = (int)(((c >> IM_COL32_A_SHIFT) & 0xFF) * std::clamp(a, 0.f, 1.f));
    return (c & ~IM_COL32_A_MASK) | ((ImU32)al << IM_COL32_A_SHIFT);
}

void init() {
    ImGuiIO& io = ImGui::GetIO();
    std::string fd = paths::asset("fonts/");
    ImFontConfig cfg;
    cfg.OversampleH = 3;
    cfg.OversampleV = 2;
    cfg.PixelSnapH = false;
    // Barlow (OFL) with Windows fallbacks
    auto load = [&](const char* barlow, const char* winFallback, float size) {
        ImFont* f = tryFont(fd + barlow, size, &cfg);
        if (!f) f = tryFont(std::string("C:/Windows/Fonts/") + winFallback, size, &cfg);
        return f;
    };
    g_fonts[F_BODY] = load("Barlow-Medium.ttf", "segoeui.ttf", 19.f);
    if (!g_fonts[F_BODY]) {
        logWarn("No UI font found; using the default ImGui font");
        ImFontConfig c;
        c.SizePixels = 15;
        for (auto& f : g_fonts) f = io.Fonts->AddFontDefault(&c);
    } else {
        g_fonts[F_SMALL] = load("Barlow-Medium.ttf", "segoeui.ttf", 15.f);
        g_fonts[F_BOLD] = load("Barlow-SemiBold.ttf", "seguisb.ttf", 20.f);
        g_fonts[F_TITLE] = load("BarlowCondensed-SemiBold.ttf", "bahnschrift.ttf", 36.f);
        g_fonts[F_HUGE] = load("BarlowCondensed-Bold.ttf", "bahnschrift.ttf", 96.f);
        g_fonts[F_HUD] = load("BarlowCondensed-SemiBold.ttf", "bahnschrift.ttf", 30.f);
        g_fonts[F_HUDSM] = load("BarlowCondensed-Medium.ttf", "bahnschrift.ttf", 18.f);
        g_fonts[F_LABEL] = load("BarlowCondensed-SemiBold.ttf", "bahnschrift.ttf", 15.f);
        g_fonts[F_MENU] = load("BarlowCondensed-SemiBold.ttf", "bahnschrift.ttf", 30.f);
        for (int i = 0; i < F_ICON; ++i)
            if (!g_fonts[i]) g_fonts[i] = g_fonts[F_BODY];
        io.FontDefault = g_fonts[F_BODY];
    }
    // icon font (Font Awesome 6 Free Solid, SIL OFL) at three sizes
    for (unsigned c : kIcons) {
        g_iconRanges.push_back((ImWchar)c);
        g_iconRanges.push_back((ImWchar)c);
    }
    g_iconRanges.push_back(0);
    ImFontConfig ic;
    ic.OversampleH = 2;
    ic.OversampleV = 2;
    ic.PixelSnapH = true;
    for (int k = 0; k < 3; ++k) {
        g_fonts[F_ICON + k] = tryFont(fd + "fa-solid-900.ttf", g_iconSize[k], &ic, g_iconRanges.data());
        if (!g_fonts[F_ICON + k]) g_fonts[F_ICON + k] = g_fonts[F_BOLD];
    }

    // style
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 6;
    s.FrameRounding = 4;
    s.GrabRounding = 4;
    s.ChildRounding = 6;
    s.PopupRounding = 6;
    s.ScrollbarRounding = 6;
    s.ScrollbarSize = 10;
    s.TabRounding = 4;
    s.WindowPadding = ImVec2(16, 14);
    s.FramePadding = ImVec2(10, 6);
    s.ItemSpacing = ImVec2(10, 8);
    s.WindowBorderSize = 0;
    s.FrameBorderSize = 0;
    s.ChildBorderSize = 1;
    s.GrabMinSize = 14;
    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg] = ImVec4(0.04f, 0.055f, 0.075f, 0.92f);
    c[ImGuiCol_ChildBg] = ImVec4(1, 1, 1, 0.025f);
    c[ImGuiCol_PopupBg] = ImVec4(0.05f, 0.065f, 0.085f, 0.97f);
    c[ImGuiCol_Border] = ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_FrameBg] = ImVec4(1, 1, 1, 0.07f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(1, 1, 1, 0.12f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.25f, 0.75f, 0.9f, 0.25f);
    c[ImGuiCol_TitleBg] = ImVec4(0.05f, 0.07f, 0.1f, 1);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.07f, 0.1f, 0.14f, 1);
    c[ImGuiCol_Button] = ImVec4(1, 1, 1, 0.08f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.25f, 0.77f, 0.9f, 0.35f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.25f, 0.77f, 0.9f, 0.6f);
    c[ImGuiCol_Header] = ImVec4(0.25f, 0.77f, 0.9f, 0.2f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.25f, 0.77f, 0.9f, 0.32f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.25f, 0.77f, 0.9f, 0.45f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.9f, 0.95f, 1.f, 0.95f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(1.f, 1.f, 1.f, 1.f);
    c[ImGuiCol_CheckMark] = ImVec4(0.4f, 0.85f, 1.f, 1.f);
    c[ImGuiCol_Tab] = ImVec4(1, 1, 1, 0.05f);
    c[ImGuiCol_TabHovered] = ImVec4(0.25f, 0.77f, 0.9f, 0.35f);
    c[ImGuiCol_TabSelected] = ImVec4(0.25f, 0.77f, 0.9f, 0.28f);
    c[ImGuiCol_Separator] = ImVec4(1, 1, 1, 0.1f);
    c[ImGuiCol_Text] = ImVec4(0.94f, 0.95f, 0.96f, 1);
    c[ImGuiCol_TextDisabled] = ImVec4(0.56f, 0.6f, 0.65f, 1);
    c[ImGuiCol_PlotHistogram] = ImVec4(0.25f, 0.77f, 0.9f, 1);
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = ImVec4(1, 1, 1, 0.15f);
    c[ImGuiCol_ScrollbarGrabHovered] = ImVec4(1, 1, 1, 0.25f);
    c[ImGuiCol_DragDropTarget] = ImVec4(0.4f, 0.85f, 1.f, 0.9f);
}

void logMissingIcons() {
    ImFont* f = g_fonts[F_ICON];
    if (!f) return;
    for (unsigned c : kIcons)
        if (c > 0xff && !f->FindGlyphNoFallback((ImWchar)c)) logWarn("ui: icon U+%04X missing from the icon font", c);
}

ImFont* font(Font f) { return g_fonts[f] ? g_fonts[f] : ImGui::GetFont(); }
float scale() { return std::clamp(ImGui::GetIO().DisplaySize.y / 1080.f, 0.75f, 1.6f); }
MenuHooks& hooks() { return g_hooks; }

const char* icon(unsigned cp) {
    static char buf[16][5];
    static int k = 0;
    char* b = buf[k = (k + 1) % 16];
    if (cp < 0x80) {
        b[0] = (char)cp;
        b[1] = 0;
    } else if (cp < 0x800) {
        b[0] = (char)(0xC0 | (cp >> 6));
        b[1] = (char)(0x80 | (cp & 0x3F));
        b[2] = 0;
    } else {
        b[0] = (char)(0xE0 | (cp >> 12));
        b[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (char)(0x80 | (cp & 0x3F));
        b[3] = 0;
    }
    return b;
}

void glyph(ImDrawList* dl, unsigned cp, ImVec2 c, float size, ImU32 col, bool shadow) {
    static bool checked = false;
    if (!checked) {
        checked = true;
        logMissingIcons();
    }
    int k = size <= g_iconSize[0] * 1.15f ? 0 : size <= g_iconSize[1] * 1.15f ? 1 : 2;
    ImFont* f = g_fonts[F_ICON + k];
    const char* t = icon(cp);
    ImVec2 sz = f->CalcTextSizeA(size, 1e9f, 0, t);
    ImVec2 p(std::floor(c.x - sz.x * 0.5f + 0.5f), std::floor(c.y - sz.y * 0.5f + 0.5f));
    if (shadow) dl->AddText(f, size, ImVec2(p.x + 1, p.y + 1.5f), withAlpha(IM_COL32(0, 0, 0, 170), ((col >> 24) & 0xFF) / 255.f), t);
    dl->AddText(f, size, p, col, t);
}

void prompt(const std::string& key, const std::string& text, bool enabled) { g_prompt = {key, text, enabled, true}; }
void crosshair(bool on, bool hit) {
    g_cross = on;
    g_crossHit = hit;
}
void progress(const std::string& label, float t) {
    g_progLabel = label;
    g_prog = t;
}
void hideOverlays() { g_hide = true; }

void toast(const std::string& title, const std::string& text, ImU32 color, float seconds) {
    // merge repeated toasts (e.g. picking up several of the same item)
    if (!g_toasts.empty() && g_toasts.back().title == title && g_toasts.back().text == text && g_toasts.back().t < 1.f) {
        g_toasts.back().t = 0.3f;
        return;
    }
    g_toasts.push_back({title, text, color, 0, seconds});
    while (g_toasts.size() > 4) g_toasts.pop_front();
}
void subtitle(const std::string& speaker, const std::string& text, float seconds) { g_sub = {speaker, text, 0, seconds}; }
bool subtitleActive() { return g_sub.t < g_sub.dur; }
void titleCard(const std::string& title, const std::string& sub, float seconds) { g_card = {title, sub, 0, seconds}; }
void toastInset(float px) { g_toastInset = px; }
void hideCard() { g_card.t = g_card.dur; }
void hint(const std::string& text, float seconds) { g_hint = {text, 0, seconds}; }
static float g_hintTop = -2.f;
void setHintTop(float y) { g_hintTop = y; }
void objective(const std::string& text) {
    if (text != g_objective) g_objectiveT = 0;
    g_objective = text;
}
const std::string& objectiveText() { return g_objective; }
float objectiveAge() { return g_objectiveT; }

ImVec2 textSize(ImFont* f, float size, const char* txt, float wrap) { return f->CalcTextSizeA(size, 1e9f, wrap, txt); }

void textCentered(ImDrawList* dl, ImFont* f, float size, ImVec2 c, ImU32 col, const char* txt, bool shadow) {
    ImVec2 sz = f->CalcTextSizeA(size, 1e9f, 0, txt);
    ImVec2 p(std::floor(c.x - sz.x * 0.5f), std::floor(c.y - sz.y * 0.5f));
    if (shadow) dl->AddText(f, size, ImVec2(p.x + 1, p.y + 1.5f), withAlpha(IM_COL32(0, 0, 0, 190), ((col >> 24) & 0xFF) / 255.f), txt);
    dl->AddText(f, size, p, col, txt);
}

void textShadow(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 col, const char* txt, float wrap) {
    p = ImVec2(std::floor(p.x), std::floor(p.y));
    dl->AddText(f, size, ImVec2(p.x + 1, p.y + 1.5f), withAlpha(IM_COL32(0, 0, 0, 180), ((col >> 24) & 0xFF) / 255.f), txt, nullptr, wrap);
    dl->AddText(f, size, p, col, txt, nullptr, wrap);
}

float keycapWidth(const char* key, float h) {
    ImVec2 ts = font(F_LABEL)->CalcTextSizeA(h * 0.66f, 1e9f, 0, key);
    return std::max(h, ts.x + h * 0.55f);
}

void keycap(ImDrawList* dl, ImVec2 pos, const char* key, float h, float a) {
    ImFont* f = font(F_LABEL);
    float fs = h * 0.66f;
    ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, key);
    float w = std::max(h, ts.x + h * 0.55f);
    float r = h * 0.18f;
    dl->AddRectFilled(ImVec2(pos.x, pos.y + 2), ImVec2(pos.x + w, pos.y + h + 2), withAlpha(IM_COL32(0, 0, 0, 120), a), r);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), withAlpha(IM_COL32(244, 246, 248, 245), a), r);
    dl->AddRectFilled(ImVec2(pos.x, pos.y + h * 0.8f), ImVec2(pos.x + w, pos.y + h), withAlpha(IM_COL32(200, 206, 214, 255), a), r,
                      ImDrawFlags_RoundCornersBottom);
    dl->AddText(f, fs, ImVec2(std::floor(pos.x + (w - ts.x) * 0.5f), std::floor(pos.y + (h * 0.92f - ts.y) * 0.5f)),
                withAlpha(IM_COL32(16, 20, 26, 255), a), key);
}

void panel(ImDrawList* dl, ImVec2 a, ImVec2 b, float al, float r) {
    dl->AddRectFilled(a, b, withAlpha(IM_COL32(8, 12, 17, 205), al), r);
    dl->AddRect(a, b, withAlpha(IM_COL32(255, 255, 255, 22), al), r, 0, 1.f);
}

bool bigButton(const char* label, float width, bool primary) {
    ImGui::PushFont(font(F_BOLD));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.f);
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.93f, 0.95f, 0.97f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(1.f, 1.f, 1.f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.8f, 0.85f, 0.9f, 1.f));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.07f, 0.1f, 1.f));
    }
    bool r = ImGui::Button(label, ImVec2(width, 44));
    if (primary) ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
    ImGui::PopFont();
    return r;
}

bool menuItem(const char* label, bool selected, bool enabled, float width) {
    ImGuiStorage* st = ImGui::GetStateStorage();
    ImGuiID id = ImGui::GetID(label);
    float h = 46.f;
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(label, ImVec2(width, h)) && enabled;
    bool hov = ImGui::IsItemHovered() && enabled;
    float* t = st->GetFloatRef(id, 0.f);
    float target = (hov || selected) ? 1.f : 0.f;
    *t += (target - *t) * std::min(1.f, ImGui::GetIO().DeltaTime * 14.f);
    float k = smooth(*t);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (k > 0.01f) {
        dl->AddRectFilledMultiColor(p, ImVec2(p.x + width, p.y + h), withAlpha(IM_COL32(255, 255, 255, 46), k),
                                    withAlpha(IM_COL32(255, 255, 255, 0), k), withAlpha(IM_COL32(255, 255, 255, 0), k),
                                    withAlpha(IM_COL32(255, 255, 255, 46), k));
        dl->AddRectFilled(p, ImVec2(p.x + 3, p.y + h), withAlpha(kAccent, k));
    }
    ImFont* f = font(F_MENU);
    ImVec2 ts = f->CalcTextSizeA(30, 1e9f, 0, label);
    ImU32 col = !enabled ? IM_COL32(255, 255, 255, 70) : IM_COL32(255, 255, 255, (int)(165 + 90 * k));
    textShadow(dl, f, 30, ImVec2(p.x + 18 + 10 * k, p.y + (h - ts.y) * 0.5f), col, label);
    return clicked;
}

std::string money(int d) {
    bool neg = d < 0;
    d = std::abs(d);
    std::string s = std::to_string(d);
    for (int i = (int)s.size() - 3; i > 0; i -= 3) s.insert(i, ",");
    return (neg ? "-$" : "$") + s;
}

void drawOverlays(float dt) {
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    float S = scale();
    g_objectiveT += dt;
    bool hide = g_hide;
    g_hide = false;
    // crosshair: small dot
    if (g_cross && !hide) {
        ImVec2 c(std::floor(ds.x * 0.5f) + 0.5f, std::floor(ds.y * 0.5f) + 0.5f);
        ImU32 col = g_crossHit ? kRed : IM_COL32(255, 255, 255, 235);
        dl->AddCircleFilled(c, 3.2f * S, IM_COL32(0, 0, 0, 110), 16);
        dl->AddCircleFilled(c, 2.0f * S, col, 16);
    }
    // interaction prompt (keycap + text, lower centre)
    {
        bool on = g_prompt.set && !hide;
        if (on) g_promptLastText = g_prompt.text;
        g_promptA = std::clamp(g_promptA + (on ? dt * 10.f : -dt * 8.f), 0.f, 1.f);
        if (g_promptA > 0.01f && !g_promptLastText.empty()) {
            float a = g_promptA;
            ImFont* f = font(F_BOLD);
            float fs = 20.f * S, h = 28.f * S;
            ImVec2 ts = f->CalcTextSizeA(fs, 1e9f, 0, g_promptLastText.c_str());
            const char* key = g_prompt.key.empty() ? "E" : g_prompt.key.c_str();
            float kw = keycapWidth(key, h);
            float w = kw + 12 * S + ts.x;
            ImVec2 p(std::floor(ds.x * 0.5f - w * 0.5f), std::floor(ds.y * 0.74f + (1 - a) * 8));
            dl->AddRectFilledMultiColor(ImVec2(p.x - 60 * S, p.y - 8 * S), ImVec2(ds.x * 0.5f, p.y + h + 8 * S), 0,
                                        withAlpha(IM_COL32(0, 0, 0, 120), a), withAlpha(IM_COL32(0, 0, 0, 120), a), 0);
            dl->AddRectFilledMultiColor(ImVec2(ds.x * 0.5f, p.y - 8 * S), ImVec2(p.x + w + 60 * S, p.y + h + 8 * S),
                                        withAlpha(IM_COL32(0, 0, 0, 120), a), 0, 0, withAlpha(IM_COL32(0, 0, 0, 120), a));
            keycap(dl, p, key, h, a * (g_prompt.enabled ? 1.f : 0.5f));
            textShadow(dl, f, fs, ImVec2(p.x + kw + 12 * S, p.y + (h - ts.y) * 0.5f),
                       withAlpha(g_prompt.enabled ? IM_COL32(255, 255, 255, 255) : IM_COL32(180, 180, 180, 200), a),
                       g_promptLastText.c_str());
        }
        g_prompt.set = false;
    }
    // progress (thin bar)
    if (g_prog >= 0) {
        float w = 260 * S, h = 4 * S;
        ImVec2 p(ds.x * 0.5f - w * 0.5f, ds.y * 0.64f);
        textCentered(dl, font(F_HUDSM), 18 * S, ImVec2(ds.x * 0.5f, p.y - 14 * S), IM_COL32(255, 255, 255, 255), g_progLabel.c_str());
        dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), IM_COL32(0, 0, 0, 140), 2);
        dl->AddRectFilled(p, ImVec2(p.x + w * std::clamp(g_prog, 0.f, 1.f), p.y + h), IM_COL32(255, 255, 255, 240), 2);
        g_prog = -1;
    }
    // toasts (right side, under the money/clock block)
    {
        float y = 150 * S;
        for (auto it = g_toasts.begin(); it != g_toasts.end();) {
            it->t += dt;
            if (it->t > it->dur) {
                it = g_toasts.erase(it);
                continue;
            }
            if (hide) {
                ++it;
                continue;
            }
            float a = fadeInOut(it->t, it->dur, 0.25f, 0.5f);
            float slide = (1 - smooth(std::min(1.f, it->t / 0.3f))) * 40 * S;
            float w = 330 * S;
            ImFont* fb = font(F_LABEL);
            ImFont* fr = font(F_SMALL);
            float bodyFs = 16 * S;
            ImVec2 tsz = fr->CalcTextSizeA(bodyFs, 1e9f, w - 30 * S, it->text.c_str());
            float h = 34 * S + (it->text.empty() ? -6 * S : tsz.y);
            ImVec2 p(ds.x - w - 28 * S - g_toastInset + slide, y);
            dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), withAlpha(IM_COL32(8, 12, 17, 200), a), 4);
            dl->AddRectFilled(p, ImVec2(p.x + 3 * S, p.y + h), withAlpha(it->color, a));
            std::string title = it->title;
            for (auto& ch : title) ch = (char)std::toupper((unsigned char)ch);
            dl->AddText(fb, 15 * S, ImVec2(p.x + 14 * S, p.y + 7 * S), withAlpha(it->color, a), title.c_str());
            if (!it->text.empty())
                dl->AddText(fr, bodyFs, ImVec2(p.x + 14 * S, p.y + 26 * S), withAlpha(IM_COL32(230, 234, 238, 255), a), it->text.c_str(),
                            nullptr, w - 30 * S);
            y += h + 8 * S;
            ++it;
        }
    }
    // help box (GTA-style, top-left under the objective)
    if (g_hint.t < g_hint.dur) {
        g_hint.t += dt;
        if (!hide && g_hintTop != -1.f) {
            float a = fadeInOut(g_hint.t, g_hint.dur, 0.25f, 0.5f);
            float w = 360 * S;
            ImFont* fr = font(F_SMALL);
            float fs = 17 * S;
            ImVec2 tsz = fr->CalcTextSizeA(fs, 1e9f, w - 28 * S, g_hint.text.c_str());
            ImVec2 p(28 * S, g_hintTop >= 0 ? g_hintTop : 104 * S);
            dl->AddRectFilled(p, ImVec2(p.x + w, p.y + tsz.y + 22 * S), withAlpha(IM_COL32(0, 0, 0, 175), a), 4);
            dl->AddText(fr, fs, ImVec2(p.x + 14 * S, p.y + 11 * S), withAlpha(IM_COL32(240, 240, 240, 255), a), g_hint.text.c_str(), nullptr,
                        w - 28 * S);
        }
    }
    // subtitles (no box, cinematic)
    if (g_sub.t < g_sub.dur) {
        g_sub.t += dt;
        float a = fadeInOut(g_sub.t, g_sub.dur, 0.2f, 0.4f);
        ImFont* f = font(F_BODY);
        ImFont* fb = font(F_BOLD);
        float fs = 23 * S;
        float maxW = std::min(1000.f * S, ds.x * 0.7f);
        std::string sp = g_sub.speaker.empty() ? "" : g_sub.speaker + ":  ";
        ImVec2 s1 = fb->CalcTextSizeA(fs, 1e9f, 0, sp.c_str());
        ImVec2 s2 = f->CalcTextSizeA(fs, 1e9f, maxW - s1.x, g_sub.text.c_str());
        float w = s1.x + s2.x;
        ImVec2 p(ds.x * 0.5f - w * 0.5f, ds.y * 0.86f);
        dl->AddRectFilledMultiColor(ImVec2(p.x - 80 * S, p.y - 10 * S), ImVec2(ds.x * 0.5f, p.y + s2.y + 10 * S), 0,
                                    withAlpha(IM_COL32(0, 0, 0, 110), a), withAlpha(IM_COL32(0, 0, 0, 110), a), 0);
        dl->AddRectFilledMultiColor(ImVec2(ds.x * 0.5f, p.y - 10 * S), ImVec2(p.x + w + 80 * S, p.y + s2.y + 10 * S),
                                    withAlpha(IM_COL32(0, 0, 0, 110), a), 0, 0, withAlpha(IM_COL32(0, 0, 0, 110), a));
        textShadow(dl, fb, fs, p, withAlpha(kGold, a), sp.c_str());
        textShadow(dl, f, fs, ImVec2(p.x + s1.x, p.y), withAlpha(IM_COL32(255, 255, 255, 255), a), g_sub.text.c_str(), maxW - s1.x);
    }
    // title card
    if (g_card.t < g_card.dur) {
        g_card.t += dt;
        float a = fadeInOut(g_card.t, g_card.dur, 1.0f, 1.2f);
        ImVec2 c(ds.x * 0.5f, ds.y * 0.3f);
        dl->AddRectFilledMultiColor(ImVec2(0, c.y - 110 * S), ImVec2(ds.x, c.y + 90 * S), 0, 0, withAlpha(IM_COL32(0, 0, 0, 110), a),
                                    withAlpha(IM_COL32(0, 0, 0, 110), a));
        std::string t = g_card.title;
        for (auto& ch : t) ch = (char)std::toupper((unsigned char)ch);
        textCentered(dl, font(F_HUGE), 92 * S, ImVec2(c.x, c.y - 22 * S), withAlpha(IM_COL32(255, 255, 255, 255), a), t.c_str());
        float lw = 60 * S * smooth(std::min(1.f, g_card.t / 1.2f));
        dl->AddRectFilled(ImVec2(c.x - lw, c.y + 30 * S), ImVec2(c.x + lw, c.y + 32 * S), withAlpha(kAccent, a));
        textCentered(dl, font(F_HUDSM), 24 * S, ImVec2(c.x, c.y + 56 * S), withAlpha(IM_COL32(200, 225, 235, 255), a), g_card.sub.c_str());
    }
}

}  // namespace ui
