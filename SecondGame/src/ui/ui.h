#pragma once
#include <imgui.h>

#include <functional>
#include <glm/glm.hpp>
#include <string>

// Game UI toolkit on top of Dear ImGui: fonts/style, icon glyphs (Font Awesome), HUD widgets,
// notifications (toasts), interaction prompts, subtitles, chapter title cards, fades, objective.
namespace ui {
// F_SMALL..F_HUGE keep their old meaning (Barlow now). F_HUD* = Barlow Condensed for HUD numbers.
enum Font { F_SMALL, F_BODY, F_BOLD, F_TITLE, F_HUGE, F_HUD, F_HUDSM, F_LABEL, F_MENU, F_ICON, F_ICONM, F_ICONL, F_COUNT };
void init();
ImFont* font(Font f);
float scale();  // HUD scale (display height / 1080, clamped)

// accent colours
constexpr ImU32 kAccent = IM_COL32(64, 196, 230, 255);
constexpr ImU32 kGold = IM_COL32(255, 200, 80, 255);
constexpr ImU32 kRed = IM_COL32(235, 70, 60, 255);
constexpr ImU32 kGreen = IM_COL32(90, 210, 120, 255);
constexpr ImU32 kPanel = IM_COL32(12, 18, 26, 190);
constexpr ImU32 kWaypoint = IM_COL32(196, 90, 255, 255);  // GTA-style purple route

// ---- icon glyphs (Font Awesome 6 Free Solid codepoints) ----
namespace ico {
enum : unsigned {
    HEART = 0xf004, DROP = 0xf043, FOOD = 0xf2e7, BOLT = 0xf0e7, LUNGS = 0xf604, TEMP = 0xf2c9, TEMP_HI = 0xf769,
    TEMP_LO = 0xf76b, MSG = 0xf075, COMMENTS = 0xf086, MAP = 0xf279, PIN = 0xf3c5, ARROW = 0xf124, BANK = 0xf19c,
    WALLET = 0xf555, CART = 0xf07a, TRUCK = 0xf0d1, TASKS = 0xf0ae, CAMERA = 0xf030, BULB = 0xf0eb, SUN = 0xf185,
    MOON = 0xf186, CLOUD = 0xf0c2, CLOUD_SUN = 0xf6c4, RAIN = 0xf73d, STORM = 0xf76c, WIND = 0xf72e, GEAR = 0xf013,
    NOTE = 0xf249, BOOK = 0xf518, SIGNAL = 0xf012, BATTERY = 0xf240, WIFI = 0xf1eb, LEFT = 0xf053, RIGHT = 0xf054,
    XMARK = 0xf00d, CHECK = 0xf00c, PLUS = 0x002b, MINUS = 0xf068, HOUSE = 0xf015, FISH = 0xf578, ANCHOR = 0xf13d,
    GEM = 0xf3a5, COINS = 0xf51e, TOOLBOX = 0xf552, WRENCH = 0xf7d9, TRASH = 0xf1f8, BOX = 0xf466, BAG = 0xf290,
    HAND = 0xf256, SKULL = 0xf54c, BANDAGE = 0xf462, MEDKIT = 0xf479, MUG = 0xf7b6, APPLE = 0xf5d1, FLAG = 0xf024,
    USER = 0xf007, PHONE = 0xf095, MOBILE = 0xf3cf, BAN = 0xf05e, CROSSHAIR = 0xf05b, FIRE = 0xf06d, SNOW = 0xf2dc,
    CLOCK = 0xf017, PLAY = 0xf04b, SAVE = 0xf0c7, EXIT = 0xf2f5, SLIDERS = 0xf1de, KEYBOARD = 0xf11c, DESKTOP = 0xf390,
    VOLUME = 0xf028, MOUSE = 0xf8cc, FILM = 0xf008, INFO = 0xf05a, POWER = 0xf011, IMAGES = 0xf302, WEIGHT = 0xf5cd,
    SHIRT = 0xf553, STAR = 0xf005, SEND = 0xf1d8, RECEIPT = 0xf543, ROUTE = 0xf4d7, SWIM = 0xf5c4, RUN = 0xf70c,
    BELL = 0xf0f3, LIST = 0xf03a, GRID = 0xf00a, LAYERS = 0xf5fd, DIZZY = 0xf567, PLANE = 0xf072, SHIP = 0xf21a,
    STORE = 0xf54e, CIRCLE = 0xf111, LOCATION = 0xf601, COMPASS = 0xf14e, PAW = 0xf1b0, ARROW_UP = 0xf062,
    ARROW_DOWN = 0xf063, HAMMER = 0xf6e3, SEEDLING = 0xf4d8, MOUNTAIN = 0xf6fc, WATER = 0xf773, SCISSORS = 0xf0c4,
    ROTATE = 0xf2f1, EYE = 0xf06e, PAUSE = 0xf04c, BARS = 0xf0c9, GUN = 0xe19b, CARROT = 0xf787, BOTTLE = 0xe4c5,
    SHOE = 0xf54b, MASK = 0xf6fa, LEAF = 0xf06c, TREE = 0xf1bb, CUBES = 0xf1b3, LINK = 0xf0c1, WAND = 0xf0d0,
};
}
// UTF-8 text for a codepoint (valid until the next ~16 calls).
const char* icon(unsigned cp);
// Draws a centred icon glyph of the given pixel size.
void glyph(ImDrawList* dl, unsigned cp, ImVec2 center, float size, ImU32 col, bool shadow = false);

// ---- per-frame overlays (call any time during the frame, drawn by drawOverlays) ----
void prompt(const std::string& key, const std::string& text, bool enabled = true);
void crosshair(bool on, bool hit = false);
void progress(const std::string& label, float t);  // centred progress bar (digging, chopping...)

// ---- timed overlays ----
void toast(const std::string& title, const std::string& text, ImU32 color = kAccent, float seconds = 6.f);
void subtitle(const std::string& speaker, const std::string& text, float seconds = 4.f);
void titleCard(const std::string& title, const std::string& sub, float seconds = 5.f);
void hideCard();
void toastInset(float px);  // shift toasts left (phone open)
void hint(const std::string& text, float seconds = 6.f);
void setHintTop(float y);  // HUD: top of the help box (under the objective card); -1 hides it this frame  // help box (top-left, under the objective)
bool subtitleActive();

// ---- objective (story): small text top-left of the HUD. Empty string clears it. ----
void objective(const std::string& text);
const std::string& objectiveText();
float objectiveAge();  // seconds since the objective last changed

// Hides HUD-type overlays (prompts, toasts, hints) this frame, e.g. photo mode / menus.
void hideOverlays();
void drawOverlays(float dt);  // call once at the end of the UI frame

// ---- helpers ----
void textCentered(ImDrawList* dl, ImFont* f, float size, ImVec2 center, ImU32 col, const char* txt, bool shadow = true);
void textShadow(ImDrawList* dl, ImFont* f, float size, ImVec2 pos, ImU32 col, const char* txt, float wrap = 0.f);
ImVec2 textSize(ImFont* f, float size, const char* txt, float wrap = 0.f);
void keycap(ImDrawList* dl, ImVec2 pos, const char* key, float h, float alpha = 1.f);
float keycapWidth(const char* key, float h);
void panel(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha = 1.f, float rounding = 6.f);
ImU32 withAlpha(ImU32 c, float a);
bool bigButton(const char* label, float width, bool primary = false);
// AAA menu entry: text button with hover bar + slide; returns true when clicked.
bool menuItem(const char* label, bool selected = false, bool enabled = true, float width = 380.f);
std::string money(int dollars);

// ---- main-menu hooks (the story/save system fills these) ----
struct MenuHooks {
    std::function<bool()> hasSave;       // show "Continue"
    std::function<void()> continueGame;  // load the save
};
MenuHooks& hooks();
}  // namespace ui
