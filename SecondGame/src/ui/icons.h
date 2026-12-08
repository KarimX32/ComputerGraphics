#pragma once
// Item icons: every item's real model (or procedural mesh) rendered once at startup into a 2048x2048
// atlas with a studio light rig (shaders/icon.glsl), 4x MSAA, then shown in the inventory, shops and
// containers with ImGui::Image.
#include <glm/glm.hpp>

class MaterialLibrary;

namespace icons {
void build(const MaterialLibrary& mats);  // after props::init()
bool ready();
// Draws the icon of `id` as an ImGui image of `size` pixels (a tinted placeholder if not built).
void image(int id, float size);
// Same, into a draw list at screen rect a..b.
void draw(void* drawList, int id, glm::vec2 a, glm::vec2 b, unsigned tint = 0xFFFFFFFF);

// Item card for grids (inventory, shops, storage): rendered picture on a lit plate, count badge, name,
// two info lines and buttons underneath (first full width, the rest share a row). Returns the clicked
// button index or -1. `uid` must be unique in the window. Height is fixed so rows line up.
struct CardBtn {
    const char* label;
    bool enabled = true;
    bool primary = false;
};
int card(int uid, int id, int count, const char* title, const char* line1, unsigned line1Col, const char* line2,
         unsigned line2Col, const CardBtn* btns, int nBtns, unsigned accent, bool highlight = false, float w = 156.f);
float cardHeight();
unsigned catColor(int itemCat);  // accent colour per item category
// Lays cards out in rows: call before each card; returns false when the row is full (caller then skips SameLine).
void gridNext(int index, float cardW, float availW);
}  // namespace icons
