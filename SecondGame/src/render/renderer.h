#pragma once
#include <glm/glm.hpp>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "gfx/camera.h"
#include "gfx/mesh.h"
#include "gfx/shader.h"
#include "gfx/texture.h"

class Terrain;
class Particles;

// ---- what the game submits each frame ----
struct Material {
    glm::vec4 tint{1.f};
    int layer = MAT_PLAIN;   // material-array layer (ignored when albedoTex != 0)
    float rough = -1.f;      // < 0: from texture
    float metal = 0.f;
    glm::vec3 emissive{0.f};
    GLuint albedoTex = 0, normalTex = 0, ormTex = 0;  // ormTex: ao r, rough g, metal b
    float uvScale = 1.f;
    float flags = 0.f;       // 1 foliage (transmission), 2 skin
    bool alpha = false;      // alpha-tested (needs albedoTex)
    bool wind = false;
    float windAmount = 1.f;
    bool castShadow = true;
    bool twoSided = false;
    bool emissiveFromAlbedo = false;  // emissive *= albedo (lit windows, signs)
};

struct DrawItem {
    const Mesh* mesh = nullptr;
    glm::mat4 model{1.f};
    Material mat;
    bool world = false;      // WorldVertex mesh (per-vertex layer + tint)
    const glm::mat4* bones = nullptr;  // skinned when set
    int boneCount = 0;
};

struct InstanceBatch {
    const Mesh* mesh = nullptr;
    GLuint vbo = 0;  // per-instance: mat4 + vec4 extra (80 bytes)
    int count = 0;
    glm::vec3 bmin, bmax;  // world bounds of all instances
    Material mat;
    float maxDistance = 1e9f;
    bool impostor = false;          // mesh = impostor quad, mat textures = atlas
    glm::vec4 imp{0};               // frames, width, height, base y
    glm::vec2 impCenter{0};
    glm::vec2 band{0.f, 1e9f};      // camera-distance range of the instances (selects shadow cascades)
};

struct GpuLight {
    glm::vec4 posRadius;
    glm::vec4 color;  // rgb, w intensity
    glm::vec4 spot;   // xyz dir, w cos(cutoff); w = -2 for point lights
};

struct RenderList {
    std::vector<DrawItem> items;
    std::vector<InstanceBatch> batches;
    std::vector<GpuLight> lights;
    void clear() {
        items.clear();
        batches.clear();
        lights.clear();
    }
};

// ---- environment (time of day + weather), owned by the game ----
struct Environment {
    float hours = 9.f;          // 0..24
    float rain = 0.f;           // 0..1
    float wetness = 0.f;
    float cloudCover = 0.15f;   // 0..1
    float lightning = 0.f;      // flash 0..1
    float storm = 0.f;          // drives waves
    float windStrength = 0.4f;
    float fogDensity = 0.00022f;
    glm::vec3 sunDir() const;
    glm::vec3 moonDir() const;
};

// ---- per-frame camera/story effects ----
struct ScreenFx {
    float blink = 0, fade = 0, damage = 0, needs = 0, aberration = 0, lensRain = 0;
    float exposure = 1.f, saturation = 1.05f;
};

struct RenderSettings {
    bool shadows = true, ssao = true, ibl = true, bloom = true, fxaa = true, ssr = true, tonemap = true;
    bool godRays = true, clouds = true, wireframe = false, lodColors = false;
    int debugView = 0;  // 0 final, 1 albedo, 2 normal, 3 roughness, 4 AO, 5 cascades
    int shadowRes = 2048;
    float renderScale = 1.f;
    float bloomStrength = 0.06f;
};

class Renderer {
public:
    void init(int w, int h);
    void resize(int w, int h);
    void render(const Camera& cam, const Environment& env, const ScreenFx& fx, Terrain& terrain, RenderList& list,
                Particles* particles, float time);
    MaterialLibrary& materials() { return mats_; }
    RenderSettings settings;
    float lastGpuMs = 0;
    int drawCalls = 0;
    std::vector<std::pair<glm::vec3, glm::vec3>> indoors;  // interior volumes (sky light blocked), max 4
    bool underwater = false;

private:
    struct Target {
        GLuint fbo = 0;
        Texture color[3];
        int w = 0, h = 0;
    };
    void createTargets();
    void destroyTargets();
    void updateFrameUBO(const Camera& cam, const Environment& env, float time);
    void updateSky(const Environment& env);
    void shadowPass(const Camera& cam, const Environment& env, Terrain& terrain, RenderList& list);
    void geometryPass(const Frustum& fr, Terrain& terrain, RenderList& list, bool shadow, const glm::mat4* lightVP);
    void drawItems(const Frustum& fr, RenderList& list, bool shadow, const glm::mat4* lightVP);
    Shader& meshShader(bool world, bool inst, bool skin, bool wind, bool alpha, bool shadow, bool impostor = false);
    void setMaterial(Shader& s, const Material& m);
    void fullscreen();
    void buildOceanMesh();

    int w_ = 1, h_ = 1, iw_ = 1, ih_ = 1;  // window and internal resolution
    MaterialLibrary mats_;
    GLuint frameUBO_ = 0, lightSSBO_ = 0, emptyVAO_ = 0;
    // G-buffer + lighting
    GLuint gFBO_ = 0, lightFBO_ = 0, hdrDepthFBO_ = 0, hdrBFBO_ = 0, ldrFBO_ = 0, copyFBO_ = 0, depthCopyFBO_ = 0;
    Texture gAlbedo_, gNormal_, gEmissive_, depth_, hdrA_, hdrB_, hdrCopy_, depthCopy_, ldr_;
    // SSAO
    GLuint aoFBO_[2] = {0, 0};
    Texture ao_[2];
    // Bloom chain
    static constexpr int kBloomLevels = 6;
    GLuint bloomFBO_[kBloomLevels] = {};
    Texture bloom_[kBloomLevels];
    // Shadows
    GLuint shadowTex_ = 0, shadowFBO_ = 0;
    glm::mat4 shadowMat_[4];
    float cascadeSplits_[4] = {18.f, 70.f, 260.f, 900.f};
    float cascadeTexel_ = 0.02f;
    // Sky / IBL
    GLuint skyCube_ = 0, irrCube_ = 0, preCube_ = 0, brdfLut_ = 0, cubeFBO_ = 0;
    glm::vec3 lastSkySun_{0, -2, 0};
    float lastSkyCloud_ = -1, skyTimer_ = 0;
    // Ocean
    Mesh oceanMesh_;

    std::unique_ptr<Shader> sTerrain_, sTerrainShadow_, sLighting_, sOcean_, sSkyCube_, sPrefilter_, sIrradiance_,
        sBrdf_, sSSAO_, sSSAOBlur_, sBloomDown_, sBloomUp_, sUnderwater_, sComposite_, sFxaa_;
    std::map<int, std::unique_ptr<Shader>> meshShaders_;
    glm::mat4 prevViewProj_{1.f};
    Frustum camFrustum_;
    glm::vec3 camPos_;
    glm::vec2 shadowSlice_{0.f, 1e9f};  // camera-distance range of the cascade being rendered
};
