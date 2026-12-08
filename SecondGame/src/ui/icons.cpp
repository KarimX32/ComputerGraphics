#include "ui/icons.h"

#include <imgui.h>

#include <algorithm>
#include <cstdio>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>

#include "core/log.h"
#include "game/items.h"
#include "game/props.h"
#include "gfx/gl.h"
#include "gfx/shader.h"
#include "gfx/texture.h"
#include "render/renderer.h"
#include "ui/ui.h"

using glm::mat4;
using glm::vec3;
using glm::vec4;

namespace icons {
namespace {
constexpr int kAtlas = 2048, kCell = 128, kPerRow = kAtlas / kCell, kHi = 256;  // render 256, downsample to 128
GLuint g_tex = 0;
bool g_ready = false;

ImVec4 uvOf(int id) {
    int cx = id % kPerRow, cy = id / kPerRow;
    float u0 = (float)(cx * kCell) / kAtlas, u1 = (float)((cx + 1) * kCell) / kAtlas;
    float v0 = (float)(cy * kCell) / kAtlas, v1 = (float)((cy + 1) * kCell) / kAtlas;
    return ImVec4(u0, v1, u1, v0);  // GL origin is bottom-left: flip v for ImGui
}
}  // namespace

bool ready() { return g_ready; }

void build(const MaterialLibrary& mats) {
    if (IT_COUNT > kPerRow * kPerRow) return;
    Shader sh("icon.glsl");
    if (!sh.valid()) {
        logWarn("icons: shader failed");
        return;
    }
    GLint prevFbo = 0, vp[4];
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, vp);

    // atlas
    glGenTextures(1, &g_tex);
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kAtlas, kAtlas, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    GLuint atlasFbo;
    glGenFramebuffers(1, &atlasFbo);
    glBindFramebuffer(GL_FRAMEBUFFER, atlasFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_tex, 0);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT);

    // 4x MSAA render target + single-sample resolve target
    GLuint msFbo, msCol, msDep, rsFbo, rsTex;
    glGenFramebuffers(1, &msFbo);
    glGenRenderbuffers(1, &msCol);
    glGenRenderbuffers(1, &msDep);
    glBindRenderbuffer(GL_RENDERBUFFER, msCol);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_RGBA8, kHi, kHi);
    glBindRenderbuffer(GL_RENDERBUFFER, msDep);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, 4, GL_DEPTH_COMPONENT24, kHi, kHi);
    glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, msCol);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, msDep);
    glGenFramebuffers(1, &rsFbo);
    glGenTextures(1, &rsTex);
    glBindTexture(GL_TEXTURE_2D, rsTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kHi, kHi, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, rsFbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, rsTex, 0);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    sh.use();
    sh.tex("uAlbedoArr", 0, mats.albedoArray(), GL_TEXTURE_2D_ARRAY);

    int drawn = 0;
    for (int id = 1; id < IT_COUNT; ++id) {
        RenderList list;
        props::drawItem(list, id, mat4(1), false);
        if (list.items.empty()) continue;
        // bounds in item space
        vec3 lo(1e9f), hi(-1e9f);
        for (const DrawItem& d : list.items) {
            if (!d.mesh) continue;
            for (int c = 0; c < 8; ++c) {
                vec3 p((c & 1) ? d.mesh->bmax.x : d.mesh->bmin.x, (c & 2) ? d.mesh->bmax.y : d.mesh->bmin.y, (c & 4) ? d.mesh->bmax.z : d.mesh->bmin.z);
                p = vec3(d.model * vec4(p, 1));
                lo = glm::min(lo, p);
                hi = glm::max(hi, p);
            }
        }
        if (lo.x > hi.x) continue;
        vec3 ext = hi - lo;
        // long items (tools point along -Z) lie diagonally across the icon; compact ones get a 3/4 view
        mat4 R;
        if (ext.z > 1.6f * std::max(ext.x, ext.y))
            R = glm::rotate(mat4(1), 0.62f, vec3(0, 0, 1)) * glm::rotate(mat4(1), 0.35f, vec3(1, 0, 0)) * glm::rotate(mat4(1), -1.5708f, vec3(0, 1, 0));
        else if (ext.x > 1.6f * std::max(ext.z, ext.y))
            R = glm::rotate(mat4(1), 0.62f, vec3(0, 0, 1)) * glm::rotate(mat4(1), 0.35f, vec3(1, 0, 0));
        else
            R = glm::rotate(mat4(1), 0.5f, vec3(1, 0, 0)) * glm::rotate(mat4(1), -0.7f, vec3(0, 1, 0));
        mat4 V = R * glm::translate(mat4(1), -(lo + hi) * 0.5f);
        vec3 vlo(1e9f), vhi(-1e9f);
        for (const DrawItem& d : list.items) {
            if (!d.mesh) continue;
            for (int c = 0; c < 8; ++c) {
                vec3 p((c & 1) ? d.mesh->bmax.x : d.mesh->bmin.x, (c & 2) ? d.mesh->bmax.y : d.mesh->bmin.y, (c & 4) ? d.mesh->bmax.z : d.mesh->bmin.z);
                p = vec3(V * d.model * vec4(p, 1));
                vlo = glm::min(vlo, p);
                vhi = glm::max(vhi, p);
            }
        }
        float half = std::max(vhi.x - vlo.x, vhi.y - vlo.y) * 0.5f * 1.12f + 1e-4f;
        vec3 vc = (vlo + vhi) * 0.5f;
        float depth = std::max(vhi.z - vlo.z, 0.01f);
        mat4 P = glm::ortho(vc.x - half, vc.x + half, vc.y - half, vc.y + half, -(vhi.z + depth), -(vlo.z - depth));

        glBindFramebuffer(GL_FRAMEBUFFER, msFbo);
        glViewport(0, 0, kHi, kHi);
        glClearColor(0, 0, 0, 0);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        for (const DrawItem& d : list.items) {
            if (!d.mesh || !d.mesh->valid()) continue;
            mat4 MV = V * d.model;
            sh.set("uMVP", P * MV);
            sh.set("uNrmMat", glm::mat3(glm::transpose(glm::inverse(MV))));
            sh.set("uKind", d.world ? 0 : 1);
            sh.set("uUseArr", 1);
            sh.set("uHasTex", d.mat.albedoTex ? 1 : 0);
            sh.set("uAlphaTest", d.mat.alpha ? 1 : 0);
            sh.set("uTint", d.mat.tint);
            sh.set("uLayer", (float)d.mat.layer);
            sh.set("uUvScale", d.mat.albedoTex ? 1.f : d.mat.uvScale);
            if (d.mat.albedoTex) sh.tex("uAlbedo", 2, d.mat.albedoTex);
            d.mesh->draw();
        }
        // resolve, then downsample into the atlas cell
        glBindFramebuffer(GL_READ_FRAMEBUFFER, msFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, rsFbo);
        glBlitFramebuffer(0, 0, kHi, kHi, 0, 0, kHi, kHi, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, rsFbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, atlasFbo);
        int cx = (id % kPerRow) * kCell, cy = (id / kPerRow) * kCell;
        glBlitFramebuffer(0, 0, kHi, kHi, cx, cy, cx + kCell, cy + kCell, GL_COLOR_BUFFER_BIT, GL_LINEAR);
        ++drawn;
    }
    glBindTexture(GL_TEXTURE_2D, g_tex);
    glGenerateMipmap(GL_TEXTURE_2D);
    glDeleteFramebuffers(1, &msFbo);
    glDeleteFramebuffers(1, &rsFbo);
    glDeleteFramebuffers(1, &atlasFbo);
    glDeleteRenderbuffers(1, &msCol);
    glDeleteRenderbuffers(1, &msDep);
    glDeleteTextures(1, &rsTex);
    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glEnable(GL_CULL_FACE);
    g_ready = true;
    logInfo("icons: %d item icons rendered", drawn);
}

void image(int id, float size) {
    if (!g_ready || id <= 0 || id >= IT_COUNT) {
        ImGui::Dummy(ImVec2(size, size));
        return;
    }
    ImVec4 uv = uvOf(id);
    ImGui::Image((ImTextureID)(intptr_t)g_tex, ImVec2(size, size), ImVec2(uv.x, uv.y), ImVec2(uv.z, uv.w));
}

void draw(void* drawList, int id, glm::vec2 a, glm::vec2 b, unsigned tint) {
    if (!g_ready || id <= 0 || id >= IT_COUNT) return;
    ImVec4 uv = uvOf(id);
    static_cast<ImDrawList*>(drawList)->AddImage((ImTextureID)(intptr_t)g_tex, ImVec2(a.x, a.y), ImVec2(b.x, b.y), ImVec2(uv.x, uv.y), ImVec2(uv.z, uv.w), tint);
}

unsigned catColor(int ci) {
    ItemCat c = (ItemCat)ci;
    switch (c) {
        case ItemCat::Tool: return IM_COL32(90, 160, 230, 255);
        case ItemCat::Food: return IM_COL32(240, 150, 60, 255);
        case ItemCat::Drink: return IM_COL32(80, 190, 240, 255);
        case ItemCat::Fish: return IM_COL32(70, 200, 180, 255);
        case ItemCat::Treasure: return IM_COL32(255, 200, 70, 255);
        case ItemCat::Trash: return IM_COL32(140, 140, 140, 255);
        case ItemCat::Material: return IM_COL32(170, 130, 90, 255);
        case ItemCat::Quest: return IM_COL32(220, 90, 200, 255);
        default: return IM_COL32(200, 200, 200, 255);
    }
}

float cardHeight() { return 8 + 104 + 6 + 38 + 34 + 2 * 30 + 6; }

void gridNext(int index, float cardW, float availW) {
    int per = std::max(1, (int)((availW + 10) / (cardW + 10)));
    if (index % per != 0) ImGui::SameLine(0, 10);
}

int card(int uid, int id, int count, const char* title, const char* line1, unsigned line1Col, const char* line2, unsigned line2Col,
         const CardBtn* btns, int nBtns, unsigned accent, bool highlight, float w) {
    ImGui::PushID(uid);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float H = cardHeight();
    bool hov = ImGui::IsMouseHoveringRect(p, ImVec2(p.x + w, p.y + H));
    // card body
    dl->AddRectFilledMultiColor(p, ImVec2(p.x + w, p.y + H), IM_COL32(30, 40, 54, 245), IM_COL32(30, 40, 54, 245),
                                IM_COL32(18, 24, 33, 245), IM_COL32(18, 24, 33, 245));
    dl->AddRect(p, ImVec2(p.x + w, p.y + H), highlight ? ui::kGold : (hov ? IM_COL32(120, 170, 210, 200) : IM_COL32(70, 86, 104, 160)), 10, 0,
                highlight ? 2.f : 1.f);
    dl->AddRectFilled(ImVec2(p.x + 10, p.y + 1), ImVec2(p.x + w - 10, p.y + 4), accent, 2);
    // picture plate: soft radial-ish backdrop so the rendered model pops
    ImVec2 a(p.x + 8, p.y + 8), b(p.x + w - 8, p.y + 112);
    dl->AddRectFilledMultiColor(a, b, IM_COL32(58, 74, 92, 255), IM_COL32(58, 74, 92, 255), IM_COL32(34, 44, 58, 255), IM_COL32(34, 44, 58, 255));
    float cx = (a.x + b.x) * 0.5f, cy = (a.y + b.y) * 0.5f;
    dl->AddCircleFilled(ImVec2(cx, cy + 4), 40, IM_COL32(255, 255, 255, 14), 32);
    dl->AddEllipseFilled(ImVec2(cx, b.y - 12), ImVec2(34, 6), IM_COL32(0, 0, 0, 70));  // contact shadow
    float s = 96 * (hov ? 1.05f : 1.f);
    draw(dl, id, glm::vec2(cx - s * 0.5f, cy - s * 0.5f), glm::vec2(cx + s * 0.5f, cy + s * 0.5f));
    if (count > 1) {
        char c[16];
        std::snprintf(c, sizeof c, "x%d", count);
        ImVec2 ts = ImGui::CalcTextSize(c);
        ImVec2 q(b.x - ts.x - 12, a.y + 6);
        dl->AddRectFilled(ImVec2(q.x - 5, q.y - 2), ImVec2(q.x + ts.x + 5, q.y + ts.y + 2), IM_COL32(10, 14, 20, 220), 8);
        dl->AddText(q, IM_COL32(255, 255, 255, 255), c);
    }
    // text
    ImGui::SetCursorScreenPos(ImVec2(p.x + 10, p.y + 118));
    ImGui::PushTextWrapPos(p.x + w - 8);
    ImGui::PushFont(ui::font(ui::F_BOLD));
    dl->PushClipRect(ImVec2(p.x, p.y + 116), ImVec2(p.x + w, p.y + 118 + 38), true);
    ImGui::TextUnformatted(title);
    dl->PopClipRect();
    ImGui::PopFont();
    ImGui::PushFont(ui::font(ui::F_SMALL));
    ImGui::SetCursorScreenPos(ImVec2(p.x + 10, p.y + 158));
    if (line1 && line1[0]) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(line1Col), "%s", line1);
    ImGui::SetCursorScreenPos(ImVec2(p.x + 10, p.y + 175));
    if (line2 && line2[0]) ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(line2Col), "%s", line2);
    ImGui::PopFont();
    ImGui::PopTextWrapPos();
    // buttons
    int clicked = -1;
    float by = p.y + H - 6 - 2 * 30;
    float bw = w - 16;
    for (int k = 0; k < nBtns; ++k) {
        float x, ww, y;
        if (k == 0) x = p.x + 8, ww = bw, y = by;
        else {
            int n = nBtns - 1;
            ww = (bw - 6 * (n - 1)) / n;
            x = p.x + 8 + (k - 1) * (ww + 6);
            y = by + 30;
        }
        ImGui::SetCursorScreenPos(ImVec2(x, y));
        if (!btns[k].enabled) ImGui::BeginDisabled();
        if (btns[k].primary) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.52f, 0.72f, 1));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.62f, 0.86f, 1));
        }
        ImGui::PushID(k);
        if (ImGui::Button(btns[k].label, ImVec2(ww, 26))) clicked = k;
        ImGui::PopID();
        if (btns[k].primary) ImGui::PopStyleColor(2);
        if (!btns[k].enabled) ImGui::EndDisabled();
    }
    const ItemDef& d = item(id);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, H));
    if (hov && d.desc && d.desc[0] && clicked < 0 && ImGui::IsMouseHoveringRect(a, b)) ImGui::SetTooltip("%s", d.desc);
    ImGui::PopID();
    return clicked;
}

}  // namespace icons
