// Shop signs: each shop's name is rendered once into a texture from the UI font atlas (Barlow Condensed Bold)
// and drawn as a lit panel on the coloured sign box above the storefront.
#include <imgui.h>

#include <algorithm>
#include <cctype>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <vector>

#include "game/game.h"
#include "gfx/mesh.h"
#include "gfx/texture.h"
#include "ui/ui.h"
#include "world/structures.h"

namespace {
struct Sign {
    Texture tex;
    glm::mat4 model;
    glm::vec3 pos;
};
std::vector<Sign> g_signs;
std::unique_ptr<Mesh> g_quad;
bool g_built = false;

// Rasterise `text` with the font's baked glyphs: white letters on a dark panel with a thin light border.
Texture makeSignTexture(const std::string& text, float aspect) {
    ImFont* f = ui::font(ui::F_HUGE);
    unsigned char* atlas = nullptr;
    int aw = 0, ah = 0;
    ImGui::GetIO().Fonts->GetTexDataAsRGBA32(&atlas, &aw, &ah);
    float tw = 0;
    for (char ch : text) {
        const ImFontGlyph* g = f->FindGlyph((ImWchar)(unsigned char)ch);
        if (g) tw += g->AdvanceX;
    }
    int H = 128;
    int W = std::max((int)(H * aspect), (int)tw + 48);
    std::vector<uint8_t> px((size_t)W * H * 4);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            uint8_t* p = &px[((size_t)y * W + x) * 4];
            bool border = x < 4 || y < 4 || x >= W - 4 || y >= H - 4;
            float g = 0.08f + 0.05f * (1.f - (float)y / H);
            uint8_t v = border ? 200 : (uint8_t)(g * 255);
            p[0] = v; p[1] = v; p[2] = (uint8_t)std::min(255, v + 6); p[3] = 255;
        }
    float scale = std::min(1.f, (W - 48) / std::max(1.f, tw));
    float x0 = (W - tw * scale) * 0.5f, base = H * 0.5f - f->FontSize * scale * 0.5f;
    float pen = x0;
    for (char ch : text) {
        const ImFontGlyph* g = f->FindGlyph((ImWchar)(unsigned char)ch);
        if (!g) continue;
        if (g->Visible && atlas) {
            int gx0 = (int)(g->U0 * aw), gy0 = (int)(g->V0 * ah), gx1 = (int)(g->U1 * aw), gy1 = (int)(g->V1 * ah);
            float dx0 = pen + g->X0 * scale, dy0 = base + g->Y0 * scale;
            float dw = (g->X1 - g->X0) * scale, dh = (g->Y1 - g->Y0) * scale;
            for (int y = 0; y < (int)dh; ++y)
                for (int x = 0; x < (int)dw; ++x) {
                    int sx = gx0 + (int)((x + 0.5f) / dw * (gx1 - gx0)), sy = gy0 + (int)((y + 0.5f) / dh * (gy1 - gy0));
                    int tx = (int)dx0 + x, ty = (int)dy0 + y;
                    if (tx < 0 || ty < 0 || tx >= W || ty >= H || sx >= aw || sy >= ah) continue;
                    float a = atlas[((size_t)sy * aw + sx) * 4 + 3] / 255.f;
                    uint8_t* p = &px[((size_t)ty * W + tx) * 4];
                    for (int c = 0; c < 3; ++c) p[c] = (uint8_t)(p[c] * (1 - a) + 250 * a);
                }
        }
        pen += g->AdvanceX * scale;
    }
    return tex::fromRGBA(W, H, px.data(), true, false);
}
}  // namespace

void Game::submitSigns() {
    if (!g_built) {
        g_built = true;
        g_quad = std::make_unique<Mesh>(meshgen::plane(1.f, 1.f).upload());
        for (const auto& b : structures::buildings()) {
            if (b.shop == structures::ShopKind::None || b.name.empty()) continue;
            if (b.type != structures::BType::Shop && b.type != structures::BType::Police) continue;
            float w = b.max.x - b.min.x;
            glm::vec2 c = (b.min + b.max) * 0.5f;
            bool south = b.facing.y > 0;
            float s = south ? 1.f : -1.f, fz = south ? b.max.y : b.min.y;
            float sw = w * 0.84f * 0.96f, sh = 1.45f;
            std::string up = b.name;
            for (char& ch : up) ch = (char)std::toupper((unsigned char)ch);
            Sign sg;
            sg.tex = makeSignTexture(up, sw / sh);
            sg.pos = glm::vec3(c.x, b.baseY + 4.4f, fz + s * 0.335f);
            sg.model = glm::translate(glm::mat4(1), sg.pos) * glm::rotate(glm::mat4(1), south ? 0.f : glm::pi<float>(), glm::vec3(0, 1, 0)) *
                       glm::rotate(glm::mat4(1), glm::half_pi<float>(), glm::vec3(1, 0, 0)) * glm::scale(glm::mat4(1), glm::vec3(sw, 1, sh));
            if (sg.tex.id) g_signs.push_back(sg);
        }
    }
    for (const Sign& sg : g_signs) {
        if (glm::length(sg.pos - cam_.pos) > 400.f) continue;
        DrawItem d;
        d.mesh = g_quad.get();
        d.model = sg.model;
        d.mat.albedoTex = sg.tex.id;
        d.mat.rough = 0.35f;
        d.mat.emissive = glm::vec3(0.9f);
        d.mat.emissiveFromAlbedo = true;
        d.mat.castShadow = false;
        list_.items.push_back(d);
    }
}
