#include "render/renderer.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include "core/log.h"
#include "render/particles.h"
#include "world/ocean.h"
#include "world/terrain.h"

namespace {
struct FrameData {
    glm::mat4 view, proj, viewProj, invView, invProj, invViewProj, prevViewProj;
    glm::mat4 shadow[4];
    glm::vec4 splits, camPos, sunDir, sunColor, moonDir, fog, screen, weather;
    glm::vec4 waves[8];
    glm::vec4 waveInfo, misc;
};

struct FaceBasis {
    glm::vec3 x, y, z;
};
const FaceBasis kFaces[6] = {
    {{0, 0, -1}, {0, -1, 0}, {1, 0, 0}},  {{0, 0, 1}, {0, -1, 0}, {-1, 0, 0}}, {{1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
    {{1, 0, 0}, {0, 0, -1}, {0, -1, 0}}, {{1, 0, 0}, {0, -1, 0}, {0, 0, 1}},  {{-1, 0, 0}, {0, -1, 0}, {0, 0, -1}}};

float smooth01(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
}  // namespace

// ---------------------------------------------------------------------------------------------
glm::vec3 Environment::sunDir() const {
    float a = (hours - 6.f) / 12.f * 3.14159265f;
    return glm::normalize(glm::vec3(std::cos(a), std::sin(a) * 0.82f, std::sin(a) * 0.57f + 0.12f));
}
glm::vec3 Environment::moonDir() const {
    // up from 17:00 to 08:00, so it is already well above the horizon when the sun sets and still up at dawn
    float h = std::fmod(hours - 17.f + 24.f, 24.f);
    float a = h / 15.f * 3.14159265f;
    return glm::normalize(glm::vec3(std::cos(a) * 0.9f, std::sin(a) * 0.85f, std::sin(a) * 0.45f - 0.25f));
}

// ---------------------------------------------------------------------------------------------
void Renderer::init(int w, int h) {
    w_ = std::max(w, 1);
    h_ = std::max(h, 1);
    mats_.load(1024);

    glGenBuffers(1, &frameUBO_);
    glBindBuffer(GL_UNIFORM_BUFFER, frameUBO_);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(FrameData), nullptr, GL_DYNAMIC_DRAW);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, frameUBO_);
    glGenBuffers(1, &lightSSBO_);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, lightSSBO_);
    glBufferData(GL_SHADER_STORAGE_BUFFER, sizeof(GpuLight) * 512, nullptr, GL_DYNAMIC_DRAW);
    glGenVertexArrays(1, &emptyVAO_);

    sTerrain_ = std::make_unique<Shader>("terrain.glsl");
    sTerrainShadow_ = std::make_unique<Shader>("terrain.glsl", std::vector<std::string>{"SHADOW"});
    sLighting_ = std::make_unique<Shader>("lighting.glsl");
    sOcean_ = std::make_unique<Shader>("ocean.glsl");
    sSkyCube_ = std::make_unique<Shader>("skycube.glsl");
    sPrefilter_ = std::make_unique<Shader>("ibl.glsl");
    sIrradiance_ = std::make_unique<Shader>("ibl.glsl", std::vector<std::string>{"IRRADIANCE"});
    sBrdf_ = std::make_unique<Shader>("ibl.glsl", std::vector<std::string>{"BRDF_LUT"});
    sSSAO_ = std::make_unique<Shader>("ssao.glsl");
    sSSAOBlur_ = std::make_unique<Shader>("ssao.glsl", std::vector<std::string>{"BLUR"});
    sBloomDown_ = std::make_unique<Shader>("bloom.glsl", std::vector<std::string>{"DOWN"});
    sBloomUp_ = std::make_unique<Shader>("bloom.glsl");
    sUnderwater_ = std::make_unique<Shader>("underwater.glsl");
    sComposite_ = std::make_unique<Shader>("composite.glsl");
    sFxaa_ = std::make_unique<Shader>("fxaa.glsl");

    // shadow map array (4 cascades)
    glGenTextures(1, &shadowTex_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, shadowTex_);
    glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_DEPTH_COMPONENT32F, settings.shadowRes, settings.shadowRes, 4);
    tex::setFilter(GL_TEXTURE_2D_ARRAY, GL_LINEAR, GL_LINEAR, true);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glGenFramebuffers(1, &shadowFBO_);

    // sky + IBL cube maps
    auto makeCube = [](GLuint& id, int size, int levels) {
        glGenTextures(1, &id);
        glBindTexture(GL_TEXTURE_CUBE_MAP, id);
        glTexStorage2D(GL_TEXTURE_CUBE_MAP, levels, GL_RGBA16F, size, size);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MIN_FILTER, levels > 1 ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_CUBE_MAP, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
    };
    makeCube(skyCube_, 128, 8);
    makeCube(preCube_, 128, 5);
    makeCube(irrCube_, 32, 1);
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glGenFramebuffers(1, &cubeFBO_);

    // BRDF LUT (once)
    glGenTextures(1, &brdfLut_);
    glBindTexture(GL_TEXTURE_2D, brdfLut_);
    glTexStorage2D(GL_TEXTURE_2D, 1, GL_RG16F, 256, 256);
    tex::setFilter(GL_TEXTURE_2D, GL_LINEAR, GL_LINEAR, true);
    glBindFramebuffer(GL_FRAMEBUFFER, cubeFBO_);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, brdfLut_, 0);
    glViewport(0, 0, 256, 256);
    glDisable(GL_DEPTH_TEST);
    sBrdf_->use();
    fullscreen();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    buildOceanMesh();
    createTargets();
    logInfo("Renderer ready (%dx%d)", w_, h_);
}

void Renderer::buildOceanMesh() {
    const int rings = 260, segs = 256;
    std::vector<Vertex> v;
    std::vector<uint32_t> idx;
    v.reserve((rings + 1) * (segs + 1));
    for (int i = 0; i <= rings; ++i) {
        float r = 0.35f * (std::pow(1.034f, (float)i) - 1.f) / 0.034f;
        for (int j = 0; j <= segs; ++j) {
            float a = (float)j / segs * 6.2831853f;
            v.push_back({{r * std::cos(a), 0, r * std::sin(a)}, {0, 1, 0}, {0, 0}, {1, 0, 0, 1}});
        }
    }
    for (int i = 0; i < rings; ++i)
        for (int j = 0; j < segs; ++j) {
            uint32_t a = i * (segs + 1) + j, b = (i + 1) * (segs + 1) + j, c = a + 1, d = b + 1;
            idx.insert(idx.end(), {a, c, b, c, d, b});
        }
    oceanMesh_.upload(VertexKind::Standard, v.data(), v.size() * sizeof(Vertex), v.size(), idx.data(), idx.size());
}

static void attach(GLuint fbo, std::initializer_list<GLuint> colors, GLuint depth) {
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    GLenum bufs[4];
    int n = 0;
    for (GLuint c : colors) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0 + n, GL_TEXTURE_2D, c, 0);
        bufs[n] = GL_COLOR_ATTACHMENT0 + n;
        ++n;
    }
    if (depth) glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, depth, 0);
    glDrawBuffers(n, bufs);
    GLenum st = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (st != GL_FRAMEBUFFER_COMPLETE) logError("Framebuffer incomplete: 0x%x", st);
}

void Renderer::createTargets() {
    iw_ = std::max(1, (int)(w_ * settings.renderScale));
    ih_ = std::max(1, (int)(h_ * settings.renderScale));
    gAlbedo_ = tex::create2D(iw_, ih_, GL_RGBA8, GL_NEAREST);
    gNormal_ = tex::create2D(iw_, ih_, GL_RGBA16F, GL_NEAREST);
    gEmissive_ = tex::create2D(iw_, ih_, GL_RGBA16F, GL_NEAREST);
    depth_ = tex::create2D(iw_, ih_, GL_DEPTH_COMPONENT32F, GL_NEAREST);
    depthCopy_ = tex::create2D(iw_, ih_, GL_DEPTH_COMPONENT32F, GL_NEAREST);
    hdrA_ = tex::create2D(iw_, ih_, GL_RGBA16F, GL_LINEAR);
    hdrB_ = tex::create2D(iw_, ih_, GL_RGBA16F, GL_LINEAR);
    hdrCopy_ = tex::create2D(iw_, ih_, GL_RGBA16F, GL_LINEAR);
    ldr_ = tex::create2D(iw_, ih_, GL_RGBA8, GL_LINEAR);
    ao_[0] = tex::create2D(iw_ / 2, ih_ / 2, GL_R8, GL_LINEAR);
    ao_[1] = tex::create2D(iw_ / 2, ih_ / 2, GL_R8, GL_LINEAR);

    GLuint* fbos[] = {&gFBO_, &lightFBO_, &hdrDepthFBO_, &hdrBFBO_, &ldrFBO_, &copyFBO_, &depthCopyFBO_, &aoFBO_[0], &aoFBO_[1]};
    for (GLuint* f : fbos) glGenFramebuffers(1, f);
    attach(gFBO_, {gAlbedo_.id, gNormal_.id, gEmissive_.id}, depth_.id);
    attach(lightFBO_, {hdrA_.id}, 0);
    attach(hdrDepthFBO_, {hdrA_.id}, depth_.id);
    attach(hdrBFBO_, {hdrB_.id}, 0);
    attach(ldrFBO_, {ldr_.id}, 0);
    attach(copyFBO_, {hdrCopy_.id}, depthCopy_.id);
    attach(aoFBO_[0], {ao_[0].id}, 0);
    attach(aoFBO_[1], {ao_[1].id}, 0);
    int bw = iw_, bh = ih_;
    for (int i = 0; i < kBloomLevels; ++i) {
        bw = std::max(1, bw / 2);
        bh = std::max(1, bh / 2);
        bloom_[i] = tex::create2D(bw, bh, GL_R11F_G11F_B10F, GL_LINEAR);
        glGenFramebuffers(1, &bloomFBO_[i]);
        attach(bloomFBO_[i], {bloom_[i].id}, 0);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::destroyTargets() {
    Texture* ts[] = {&gAlbedo_, &gNormal_, &gEmissive_, &depth_, &depthCopy_, &hdrA_, &hdrB_, &hdrCopy_, &ldr_, &ao_[0], &ao_[1]};
    for (Texture* t : ts) t->release();
    GLuint fbos[] = {gFBO_, lightFBO_, hdrDepthFBO_, hdrBFBO_, ldrFBO_, copyFBO_, depthCopyFBO_, aoFBO_[0], aoFBO_[1]};
    glDeleteFramebuffers(9, fbos);
    for (int i = 0; i < kBloomLevels; ++i) {
        bloom_[i].release();
        glDeleteFramebuffers(1, &bloomFBO_[i]);
    }
}

void Renderer::resize(int w, int h) {
    if (w <= 0 || h <= 0) return;
    if (w == w_ && h == h_ && (int)(w * settings.renderScale) == iw_) return;
    w_ = w;
    h_ = h;
    destroyTargets();
    createTargets();
}

void Renderer::fullscreen() {
    glBindVertexArray(emptyVAO_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

// ---------------------------------------------------------------------------------------------
Shader& Renderer::meshShader(bool world, bool inst, bool skin, bool wind, bool alpha, bool shadow, bool impostor) {
    int key = (world ? 1 : 0) | (inst ? 2 : 0) | (skin ? 4 : 0) | (wind ? 8 : 0) | (alpha ? 16 : 0) | (shadow ? 32 : 0) | (impostor ? 64 : 0);
    auto it = meshShaders_.find(key);
    if (it != meshShaders_.end()) return *it->second;
    std::vector<std::string> d;
    if (world) d.push_back("WORLD");
    if (inst) d.push_back("INSTANCED");
    if (skin) d.push_back("SKINNED");
    if (wind) d.push_back("WIND");
    if (alpha) d.push_back("ALPHA");
    if (shadow) d.push_back("SHADOW");
    if (impostor) d.push_back("IMPOSTOR");
    auto s = std::make_unique<Shader>("mesh.glsl", d);
    Shader& ref = *s;
    meshShaders_[key] = std::move(s);
    return ref;
}

void Renderer::setMaterial(Shader& s, const Material& m) {
    s.set("uTint", m.tint);
    s.set("uLayer", (float)m.layer);
    s.set("uRough", m.rough);
    s.set("uMetal", m.metal);
    s.set("uEmissive", m.emissive);
    s.set("uUVScale", m.uvScale);
    s.set("uFlags", m.flags);
    s.set("uEmisAlbedo", m.emissiveFromAlbedo ? 1.f : 0.f);
    s.set("uWindAmount", m.windAmount);
    s.set("uUseTex", m.albedoTex ? 1 : 0);
    s.set("uUseOrm", m.albedoTex && m.ormTex ? 1 : 0);
    if (m.albedoTex) {
        s.tex("uAlbedoTex", 2, m.albedoTex);
        s.tex("uNormalTex", 3, m.normalTex ? m.normalTex : 0);
        s.tex("uOrmTex", 4, m.ormTex);
    }
    if (m.twoSided)
        glDisable(GL_CULL_FACE);
    else
        glEnable(GL_CULL_FACE);
}

void Renderer::drawItems(const Frustum& fr, RenderList& list, bool shadow, const glm::mat4* lightVP) {
    auto bindCommon = [&](Shader& s) {
        s.use();
        s.tex("uAlbedoArr", 0, mats_.albedoArray(), GL_TEXTURE_2D_ARRAY);
        s.tex("uNormalArr", 1, mats_.normalArray(), GL_TEXTURE_2D_ARRAY);
        if (lightVP) s.set("uLightVP", *lightVP);
    };
    Shader* cur = nullptr;
    for (const DrawItem& it : list.items) {
        if (!it.mesh || !it.mesh->valid()) continue;
        if (shadow && !it.mat.castShadow) continue;
        // world-space AABB of the mesh for culling
        glm::vec3 c = glm::vec3(it.model * glm::vec4((it.mesh->bmin + it.mesh->bmax) * 0.5f, 1));
        float r = glm::length(it.mesh->bmax - it.mesh->bmin) * 0.5f *
                  std::max({glm::length(glm::vec3(it.model[0])), glm::length(glm::vec3(it.model[1])), glm::length(glm::vec3(it.model[2]))});
        if (!fr.sphere(c, r)) continue;
        if (!shadow && glm::length(c - camPos_) - r > 3000.f) continue;
        bool skin = it.bones != nullptr;
        Shader& s = meshShader(it.world, false, skin, it.mat.wind, it.mat.alpha && it.mat.albedoTex, shadow);
        if (&s != cur) {
            bindCommon(s);
            cur = &s;
        }
        s.set("uModel", it.model);
        setMaterial(s, it.mat);
        if (skin) glUniformMatrix4fv(s.loc("uBones"), std::min(it.boneCount, 96), GL_FALSE, &it.bones[0][0][0]);
        it.mesh->draw();
        ++drawCalls;
    }
    for (const InstanceBatch& b : list.batches) {
        if (!b.mesh || b.count <= 0) continue;
        if (shadow && !b.mat.castShadow) continue;
        if (shadow && (b.band.x > shadowSlice_.y + 15.f || b.band.y < shadowSlice_.x - 15.f)) continue;
        if (!fr.aabb(b.bmin, b.bmax)) continue;
        glm::vec3 c = (b.bmin + b.bmax) * 0.5f;
        float r = glm::length(b.bmax - b.bmin) * 0.5f;
        if (glm::length(c - camPos_) - r > b.maxDistance) continue;
        Shader& s = meshShader(false, true, false, b.impostor ? false : b.mat.wind, b.mat.alpha && b.mat.albedoTex, shadow, b.impostor);
        if (&s != cur) {
            bindCommon(s);
            cur = &s;
        }
        setMaterial(s, b.mat);
        if (b.impostor) {
            s.set("uImp", b.imp);
            s.set("uImpCenter", b.impCenter);
        }
        if (b.vbo) b.mesh->attachInstanceBuffer(b.vbo, 80, true);
        b.mesh->drawInstanced(b.count);
        ++drawCalls;
    }
    glEnable(GL_CULL_FACE);
}

void Renderer::geometryPass(const Frustum& fr, Terrain& terrain, RenderList& list, bool shadow, const glm::mat4* lightVP) {
    Shader& ts = shadow ? *sTerrainShadow_ : *sTerrain_;
    ts.use();
    if (lightVP) ts.set("uLightVP", *lightVP);
    if (!shadow) {
        ts.tex("uAlbedoArr", 0, mats_.albedoArray(), GL_TEXTURE_2D_ARRAY);
        ts.tex("uNormalArr", 1, mats_.normalArray(), GL_TEXTURE_2D_ARRAY);
        ts.set("uLodColors", 0);
    }
    glDisable(GL_CULL_FACE);
    terrain.draw(fr, shadow);
    glEnable(GL_CULL_FACE);
    ++drawCalls;
    drawItems(fr, list, shadow, lightVP);
}

// ---------------------------------------------------------------------------------------------
void Renderer::updateFrameUBO(const Camera& cam, const Environment& env, float time) {
    FrameData f{};
    f.view = cam.view();
    f.proj = cam.proj();
    f.viewProj = f.proj * f.view;
    f.invView = glm::inverse(f.view);
    f.invProj = glm::inverse(f.proj);
    f.invViewProj = glm::inverse(f.viewProj);
    f.prevViewProj = prevViewProj_;
    prevViewProj_ = f.viewProj;
    for (int i = 0; i < 4; ++i) f.shadow[i] = shadowMat_[i];
    f.splits = glm::vec4(cascadeSplits_[0], cascadeSplits_[1], cascadeSplits_[2], cascadeSplits_[3]);
    f.camPos = glm::vec4(cam.pos, time);
    glm::vec3 sd = env.sunDir(), md = env.moonDir();
    float e = sd.y;
    // wide, eased ramps so dusk fades gradually instead of switching off
    float sunI = 3.4f * std::pow(smooth01(-0.07f, 0.32f, e), 1.35f) * (1.f - 0.72f * env.cloudCover) * (1.f - 0.55f * env.storm);
    glm::vec3 sunC = glm::mix(glm::vec3(1.0f, 0.36f, 0.14f), glm::vec3(1.0f, 0.95f, 0.88f), smooth01(-0.02f, 0.45f, e));
    float night = smooth01(0.1f, -0.3f, e);
    f.sunDir = glm::vec4(sd, sunI);
    f.sunColor = glm::vec4(sunC, 1.0f);
    f.moonDir = glm::vec4(md, night * (1.f - 0.8f * env.cloudCover));
    const Ocean& oc = ocean();
    underwater = cam.pos.y < oc.heightAt(cam.pos.x, cam.pos.z) - 0.05f;
    f.fog = glm::vec4(env.fogDensity * (1.f + env.rain * 3.f + env.cloudCover * 0.5f), 0.0035f, underwater ? 1.f : 0.f, oc.seaLevel);
    f.screen = glm::vec4((float)iw_, (float)ih_, 1.f / iw_, 1.f / ih_);
    f.weather = glm::vec4(env.rain, env.wetness, env.cloudCover, env.lightning);
    for (int i = 0; i < 8; ++i) f.waves[i] = oc.waves[i];
    f.waveInfo = glm::vec4((float)oc.count, oc.amp, oc.time, oc.foam);
    f.misc = glm::vec4(1.f, night, env.windStrength, (float)settings.debugView);
    glBindBuffer(GL_UNIFORM_BUFFER, frameUBO_);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(FrameData), &f);
    glBindBufferBase(GL_UNIFORM_BUFFER, 0, frameUBO_);
}

void Renderer::updateSky(const Environment& env) {
    glm::vec3 sd = env.sunDir();
    bool changed = glm::dot(sd, lastSkySun_) < 0.99995f || std::abs(env.cloudCover - lastSkyCloud_) > 0.01f;
    if (!changed) return;
    lastSkySun_ = sd;
    lastSkyCloud_ = env.cloudCover;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, cubeFBO_);
    // 1) atmosphere into the sky cube
    sSkyCube_->use();
    glViewport(0, 0, 128, 128);
    for (int f = 0; f < 6; ++f) {
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, skyCube_, 0);
        sSkyCube_->set("uFaceX", kFaces[f].x);
        sSkyCube_->set("uFaceY", kFaces[f].y);
        sSkyCube_->set("uFaceZ", kFaces[f].z);
        fullscreen();
    }
    glBindTexture(GL_TEXTURE_CUBE_MAP, skyCube_);
    glGenerateMipmap(GL_TEXTURE_CUBE_MAP);
    if (settings.ibl) {
        // 2) GGX prefiltered specular
        sPrefilter_->use();
        sPrefilter_->tex("uEnv", 0, skyCube_, GL_TEXTURE_CUBE_MAP);
        for (int mip = 0; mip < 5; ++mip) {
            int size = 128 >> mip;
            glViewport(0, 0, size, size);
            sPrefilter_->set("uRoughness", (float)mip / 4.f);
            for (int f = 0; f < 6; ++f) {
                glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, preCube_, mip);
                sPrefilter_->set("uFaceX", kFaces[f].x);
                sPrefilter_->set("uFaceY", kFaces[f].y);
                sPrefilter_->set("uFaceZ", kFaces[f].z);
                fullscreen();
            }
        }
        // 3) diffuse irradiance
        sIrradiance_->use();
        sIrradiance_->tex("uEnv", 0, skyCube_, GL_TEXTURE_CUBE_MAP);
        glViewport(0, 0, 32, 32);
        for (int f = 0; f < 6; ++f) {
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_CUBE_MAP_POSITIVE_X + f, irrCube_, 0);
            sIrradiance_->set("uFaceX", kFaces[f].x);
            sIrradiance_->set("uFaceY", kFaces[f].y);
            sIrradiance_->set("uFaceZ", kFaces[f].z);
            fullscreen();
        }
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Renderer::shadowPass(const Camera& cam, const Environment& env, Terrain& terrain, RenderList& list) {
    glm::vec3 L = env.sunDir();
    if (L.y < 0.02f) L = env.moonDir();
    if (L.y < 0.05f) L = glm::normalize(glm::vec3(L.x, 0.05f, L.z));
    int res = settings.shadowRes;
    glm::mat4 invVP = glm::inverse(cam.proj() * cam.view());
    float nearZ = cam.nearZ;
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFBO_);
    glViewport(0, 0, res, res);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.8f, 3.0f);
    for (int c = 0; c < 4; ++c) {
        float n = c == 0 ? nearZ : cascadeSplits_[c - 1], f = cascadeSplits_[c];
        // slice corners via the camera's projection at distances n and f
        glm::vec3 corners[8];
        float tanY = std::tan(cam.fov * 0.5f), tanX = tanY * cam.aspect;
        glm::mat4 iv = glm::inverse(cam.view());
        int k = 0;
        for (float d : {n, f})
            for (int sy = -1; sy <= 1; sy += 2)
                for (int sx = -1; sx <= 1; sx += 2) corners[k++] = glm::vec3(iv * glm::vec4(sx * tanX * d, sy * tanY * d, -d, 1));
        glm::vec3 center(0);
        for (auto& p : corners) center += p;
        center /= 8.f;
        float radius = 0;
        for (auto& p : corners) radius = std::max(radius, glm::length(p - center));
        radius = std::ceil(radius * 16.f) / 16.f;
        glm::mat4 view = glm::lookAt(center + L * 1500.f, center, std::abs(L.y) > 0.99f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0));
        glm::mat4 proj = glm::ortho(-radius, radius, -radius, radius, 1.f, 3000.f + radius);
        // snap to texels to stop shimmering
        glm::mat4 vp = proj * view;
        glm::vec4 origin = vp * glm::vec4(0, 0, 0, 1);
        origin *= res / 2.f;
        glm::vec4 rounded = glm::round(origin);
        glm::vec4 offset = (rounded - origin) * (2.f / res);
        proj[3][0] += offset.x;
        proj[3][1] += offset.y;
        vp = proj * view;
        shadowMat_[c] = vp;
        if (c == 0) cascadeTexel_ = radius * 2.f / res;
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, shadowTex_, 0, c);
        glDrawBuffers(0, nullptr);
        glClear(GL_DEPTH_BUFFER_BIT);
        if (!settings.shadows) continue;
        shadowSlice_ = glm::vec2(n, f);
        Frustum lf;
        lf.fromMatrix(vp);
        geometryPass(lf, terrain, list, true, &vp);
    }
    (void)invVP;
    glDisable(GL_POLYGON_OFFSET_FILL);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// ---------------------------------------------------------------------------------------------
void Renderer::render(const Camera& cam, const Environment& env, const ScreenFx& fx, Terrain& terrain, RenderList& list,
                      Particles* particles, float time) {
    drawCalls = 0;
    camPos_ = cam.pos;
    if ((int)(w_ * settings.renderScale) != iw_) {
        destroyTargets();
        createTargets();
    }
    // shadows first (their matrices go into the frame UBO)
    updateFrameUBO(cam, env, time);
    updateSky(env);
    shadowPass(cam, env, terrain, list);
    updateFrameUBO(cam, env, time);

    // lights SSBO
    int lc = std::min((int)list.lights.size(), 512);
    glBindBuffer(GL_SHADER_STORAGE_BUFFER, lightSSBO_);
    if (lc) glBufferSubData(GL_SHADER_STORAGE_BUFFER, 0, sizeof(GpuLight) * lc, list.lights.data());
    glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 1, lightSSBO_);

    // ---- G-buffer ----
    camFrustum_.fromMatrix(cam.proj() * cam.view());
    glBindFramebuffer(GL_FRAMEBUFFER, gFBO_);
    glViewport(0, 0, iw_, ih_);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glClearColor(0, 0, 0, 0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    if (settings.wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
    {
        sTerrain_->use();
        sTerrain_->set("uLodColors", settings.lodColors ? 1 : 0);
        terrain.lodColors = settings.lodColors;
    }
    geometryPass(camFrustum_, terrain, list, false, nullptr);
    if (settings.wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);

    // ---- SSAO ----
    if (settings.ssao) {
        glBindFramebuffer(GL_FRAMEBUFFER, aoFBO_[0]);
        glViewport(0, 0, iw_ / 2, ih_ / 2);
        sSSAO_->use();
        sSSAO_->tex("uDepth", 0, depth_.id);
        sSSAO_->tex("uGNormal", 1, gNormal_.id);
        fullscreen();
        for (int pass = 0; pass < 2; ++pass) {
            glBindFramebuffer(GL_FRAMEBUFFER, aoFBO_[pass == 0 ? 1 : 0]);
            sSSAOBlur_->use();
            sSSAOBlur_->tex("uDepth", 0, depth_.id);
            sSSAOBlur_->tex("uSrc", 1, ao_[pass == 0 ? 0 : 1].id);
            sSSAOBlur_->set("uDir", pass == 0 ? glm::vec2(2.f / iw_, 0) : glm::vec2(0, 2.f / ih_));
            fullscreen();
        }
    }

    // ---- lighting ----
    glBindFramebuffer(GL_FRAMEBUFFER, lightFBO_);
    glViewport(0, 0, iw_, ih_);
    Shader& ls = *sLighting_;
    ls.use();
    ls.tex("uGAlbedo", 0, gAlbedo_.id);
    ls.tex("uGNormal", 1, gNormal_.id);
    ls.tex("uGEmissive", 2, gEmissive_.id);
    ls.tex("uDepth", 3, depth_.id);
    ls.tex("uSSAO", 4, ao_[0].id);
    ls.tex("uBrdfLut", 5, brdfLut_);
    ls.tex("uShadow", 6, shadowTex_, GL_TEXTURE_2D_ARRAY);
    ls.tex("uSky", 7, skyCube_, GL_TEXTURE_CUBE_MAP);
    ls.tex("uIrradiance", 8, irrCube_, GL_TEXTURE_CUBE_MAP);
    ls.tex("uPrefilter", 9, preCube_, GL_TEXTURE_CUBE_MAP);
    ls.tex("uCloudTex", 10, 0);
    ls.set("uLightCount", lc);
    ls.set("uShadowsOn", settings.shadows ? 1 : 0);
    ls.set("uSSAOOn", settings.ssao ? 1 : 0);
    ls.set("uIBLOn", settings.ibl ? 1 : 0);
    {
        int n = std::min<int>((int)indoors.size(), 4);
        glm::vec3 mn[4], mx[4];
        for (int k = 0; k < n; ++k) mn[k] = indoors[k].first, mx[k] = indoors[k].second;
        ls.set("uInCount", n);
        if (n) {
            glUniform3fv(ls.loc("uInMin"), n, &mn[0].x);
            glUniform3fv(ls.loc("uInMax"), n, &mx[0].x);
        }
    }
    ls.set("uCloudsOn", 0);
    ls.set("uCascadeTexel", cascadeTexel_);
    fullscreen();

    // ---- copies for refraction ----
    glBindFramebuffer(GL_READ_FRAMEBUFFER, hdrDepthFBO_);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, copyFBO_);
    glBlitFramebuffer(0, 0, iw_, ih_, 0, 0, iw_, ih_, GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT, GL_NEAREST);

    // ---- ocean (forward) ----
    glBindFramebuffer(GL_FRAMEBUFFER, hdrDepthFBO_);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    {
        Shader& os = *sOcean_;
        os.use();
        os.tex("uSceneColor", 0, hdrCopy_.id);
        os.tex("uSceneDepth", 1, depthCopy_.id);
        os.tex("uSky", 2, skyCube_, GL_TEXTURE_CUBE_MAP);
        os.tex("uPrefilter", 3, preCube_, GL_TEXTURE_CUBE_MAP);
        os.set("uGridOrigin", glm::vec2(cam.pos.x, cam.pos.z));
        os.set("uSSROn", settings.ssr ? 1 : 0);
        if (settings.wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        oceanMesh_.draw();
        if (settings.wireframe) glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
        ++drawCalls;
    }

    // ---- particles (forward, blended) ----
    if (particles) {
        glDepthMask(GL_FALSE);
        glEnable(GL_BLEND);
        particles->render(depthCopy_.id);
        glDisable(GL_BLEND);
    }
    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);

    // ---- underwater volume ----
    GLuint finalHDR = hdrA_.id;
    if (underwater) {
        glBindFramebuffer(GL_FRAMEBUFFER, hdrBFBO_);
        sUnderwater_->use();
        sUnderwater_->tex("uSceneColor", 0, hdrA_.id);
        sUnderwater_->tex("uDepth", 1, depth_.id);
        sUnderwater_->set("uGodRays", settings.godRays ? 1 : 0);
        fullscreen();
        finalHDR = hdrB_.id;
    }

    // ---- bloom ----
    if (settings.bloom) {
        GLuint src = finalHDR;
        int sw = iw_, sh = ih_;
        sBloomDown_->use();
        for (int i = 0; i < kBloomLevels; ++i) {
            glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO_[i]);
            glViewport(0, 0, bloom_[i].w, bloom_[i].h);
            sBloomDown_->tex("uSrc", 0, src);
            sBloomDown_->set("uTexel", glm::vec2(1.f / sw, 1.f / sh));
            sBloomDown_->set("uFirst", i == 0 ? 1 : 0);
            fullscreen();
            src = bloom_[i].id;
            sw = bloom_[i].w;
            sh = bloom_[i].h;
        }
        sBloomUp_->use();
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        for (int i = kBloomLevels - 1; i > 0; --i) {
            glBindFramebuffer(GL_FRAMEBUFFER, bloomFBO_[i - 1]);
            glViewport(0, 0, bloom_[i - 1].w, bloom_[i - 1].h);
            sBloomUp_->tex("uSrc", 0, bloom_[i].id);
            sBloomUp_->set("uTexel", glm::vec2(1.f / bloom_[i].w, 1.f / bloom_[i].h));
            sBloomUp_->set("uRadius", 1.f);
            fullscreen();
        }
        glDisable(GL_BLEND);
    }

    // ---- composite + tone mapping ----
    glBindFramebuffer(GL_FRAMEBUFFER, ldrFBO_);
    glViewport(0, 0, iw_, ih_);
    Shader& cs = *sComposite_;
    cs.use();
    cs.tex("uHDR", 0, finalHDR);
    cs.tex("uBloom", 1, bloom_[0].id);
    cs.set("uBloomStrength", settings.bloom ? settings.bloomStrength : 0.f);
    float night = smooth01(0.1f, -0.3f, env.sunDir().y);
    // eyes adapt through twilight: lift exposure while the sun is just below the horizon,
    // otherwise the gap between sunlight fading and moonlight taking over looks pitch black
    float se = env.sunDir().y;
    float twilight = std::exp(-std::pow((se + 0.07f) / 0.09f, 2.f));
    float autoExp = glm::mix(0.9f, 3.2f, night) * (1.f + 2.2f * twilight) * (underwater ? 1.3f : 1.f) * (1.f + env.cloudCover * 0.35f) * (1.f - 0.5f * env.storm);
    cs.set("uExposure", autoExp * fx.exposure);
    cs.set("uBlink", fx.blink);
    cs.set("uFade", fx.fade);
    cs.set("uDamage", fx.damage);
    cs.set("uNeeds", fx.needs);
    cs.set("uAberration", fx.aberration);
    cs.set("uGrain", 0.025f + fx.aberration * 0.05f);
    cs.set("uLensRain", fx.lensRain);
    cs.set("uSaturation", fx.saturation);
    cs.set("uTonemapOn", settings.tonemap ? 1 : 0);
    fullscreen();

    // ---- FXAA to the backbuffer ----
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, w_, h_);
    sFxaa_->use();
    sFxaa_->tex("uSrc", 0, ldr_.id);
    sFxaa_->set("uTexel", glm::vec2(1.f / iw_, 1.f / ih_));
    sFxaa_->set("uOn", settings.fxaa ? 1 : 0);
    fullscreen();
    glEnable(GL_CULL_FACE);
}
