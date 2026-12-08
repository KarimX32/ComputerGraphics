#include "render/impostor.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <memory>

#include "gfx/model.h"
#include "gfx/shader.h"
#include "gfx/texture.h"

namespace impostor {

const Mesh& quad() {
    static Mesh m;
    if (!m.valid()) {
        Vertex v[4] = {};
        float xy[4][2] = {{-0.5f, 0}, {0.5f, 0}, {0.5f, 1}, {-0.5f, 1}};
        for (int k = 0; k < 4; ++k) {
            v[k].pos = glm::vec3(xy[k][0], xy[k][1], 0);
            v[k].nrm = glm::vec3(0, 0, 1);
            v[k].uv = glm::vec2(xy[k][0] + 0.5f, xy[k][1]);
            v[k].tan = glm::vec4(1, 0, 0, 1);
        }
        uint32_t idx[6] = {0, 1, 2, 0, 2, 3};
        m.upload(VertexKind::Standard, v, sizeof v, 4, idx, 6);
        m.bmin = glm::vec3(-0.5f, 0, 0);
        m.bmax = glm::vec3(0.5f, 1, 0);
    }
    return m;
}

Impostor bake(const Model& model, int lod, int fs) {
    static std::unique_ptr<Shader> shader;
    if (!shader) shader = std::make_unique<Shader>("impostor_bake.glsl");
    Impostor imp;
    if (model.lods.empty()) return imp;
    lod = std::clamp(lod, 0, (int)model.lods.size() - 1);
    const int N = kImpostorFrames, W = fs * N, H = fs;
    glm::vec3 mn = model.bmin, mx = model.bmax;
    glm::vec2 c((mn.x + mx.x) * 0.5f, (mn.z + mx.z) * 0.5f);
    float halfW = 0.5f * glm::length(glm::vec2(mx.x - mn.x, mx.z - mn.z)) * 1.02f;
    float h = (mx.y - mn.y) * 1.02f;
    imp.params = glm::vec4((float)N, halfW * 2.f, h, mn.y);
    imp.center = c;

    int levels = 1 + (int)std::log2((float)fs);
    Texture alb = tex::create2D(W, H, GL_RGBA8, GL_LINEAR, true, levels);
    Texture nrm = tex::create2D(W, H, GL_RGBA8, GL_LINEAR, true, levels);
    Texture depthTex = tex::create2D(W, H, GL_DEPTH_COMPONENT24, GL_NEAREST, true, 1);
    GLuint fbo;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, alb.id, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_TEXTURE_2D, nrm.id, 0);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depthTex.id, 0);
    GLenum bufs[2] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
    glDrawBuffers(2, bufs);

    GLint oldVp[4];
    glGetIntegerv(GL_VIEWPORT, oldVp);
    // average leaf colour as background so bilinear edges don't halo dark
    float clr0[4] = {0.18f, 0.22f, 0.1f, 0.f}, clr1[4] = {0.5f, 1.f, 0.5f, 0.f};
    glClearBufferfv(GL_COLOR, 0, clr0);
    glClearBufferfv(GL_COLOR, 1, clr1);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    shader->use();
    glm::vec3 canopy((mn.x + mx.x) * 0.5f, mn.y + (mx.y - mn.y) * 0.62f, (mn.z + mx.z) * 0.5f);
    shader->set("uCanopyCenter", canopy);
    for (int f = 0; f < N; ++f) {
        float th = f * 6.2831853f / N;
        glm::vec3 d(std::sin(th), 0, std::cos(th));  // direction from object toward the viewer
        glm::vec3 ctr(c.x, 0, c.y);
        glm::mat4 V = glm::lookAt(ctr + d * 100.f, ctr, glm::vec3(0, 1, 0));
        glm::mat4 P = glm::ortho(-halfW, halfW, mn.y - 0.01f * h, mn.y + h, 1.f, 200.f);
        glViewport(f * fs, 0, fs, fs);
        shader->set("uVP", P * V);
        shader->set("uViewDir", d);
        for (const ModelPart& p : model.lods[lod]) {
            const Material& m = model.mats[p.mat];
            shader->set("uUseTex", m.albedoTex ? 1 : 0);
            shader->set("uFoliage", m.flags == 1.f ? 1 : 0);
            shader->set("uTint", m.tint);
            if (m.albedoTex) shader->tex("uAlbedoTex", 0, m.albedoTex);
            p.mesh.draw();
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &depthTex.id);
    glViewport(oldVp[0], oldVp[1], oldVp[2], oldVp[3]);
    glEnable(GL_CULL_FACE);
    for (GLuint t : {alb.id, nrm.id}) {
        glBindTexture(GL_TEXTURE_2D, t);
        glGenerateMipmap(GL_TEXTURE_2D);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    }
    imp.albedo = alb.id;
    imp.normal = nrm.id;
    return imp;
}

}  // namespace impostor
