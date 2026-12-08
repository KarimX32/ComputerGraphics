#pragma once
#include <glm/glm.hpp>
#include <memory>
#include <unordered_map>
#include <vector>

#include "gfx/mesh.h"
#include "gfx/texture.h"
#include "render/impostor.h"
#include "render/renderer.h"

class Model;

// Vegetation: scanned Poly Haven models (trees, shrubs, plants, grass, rocks) with mesh LODs and
// view-dependent impostors for far trees; procedural fallbacks built in code (curved palm trunks with drooping fronds,
// jungle hardwoods with leaf-cluster cards, pines, bushes, ferns, grass, rocks), scattered by
// biome rules into 128 m cells on worker threads and drawn as instanced batches with wind.
enum Species { SP_PALM, SP_JUNGLE, SP_PINE, SP_OAK, SP_BUSH, SP_FERN, SP_GRASS, SP_ROCK, SP_COUNT };

struct TreeInstance {
    glm::vec3 pos;
    float scale, yaw;
    int species;
    int variant = 0;
};

class Vegetation {
public:
    void init();
    void update(const glm::vec3& camPos);
    void submit(RenderList& list, const glm::vec3& camPos);
    // Trees near a point (for chopping, coconuts, collisions).
    void query(const glm::vec2& p, float radius, std::vector<TreeInstance>& out) const;
    // Removes an instance (e.g. a chopped tree) permanently.
    void remove(const glm::vec3& pos);
    float trunkRadius(int sp) const { return species_[sp].radius; }
    bool solid(int sp) const { return sp == SP_PALM || sp == SP_JUNGLE || sp == SP_PINE || sp == SP_OAK || sp == SP_ROCK; }
    float density = 1.f;
    int instancesDrawn = 0;

private:
    struct Part {
        Mesh mesh;
        Material mat;
    };
    struct SpeciesDef {
        std::vector<Part> parts;
        float drawDist = 600.f;
        float radius = 0.4f;  // collision radius of the trunk at scale 1
        // real (baked) models: variants, LOD distances, impostors for far trees
        struct Variant {
            const Model* model = nullptr;
            float norm = 1.f;  // scale that brings the model to the species size
            Impostor imp;
        };
        std::vector<Variant> vars;
        float lod0 = 30.f, lod1 = 80.f;
        bool impostors = false, shadows = true;
        bool detail = false;  // lives in the near layer
    };
    struct Cell {
        std::vector<TreeInstance> trees;
        struct Batch {
            int species;
            int variant = 0;
            int kind = 0;  // 0 procedural, 1 scanned model, 2 scanned model with impostors
            std::vector<float> inst;  // CPU copy (mat4 + extra) for per-instance LOD near the camera
            GLuint vbo = 0;
            int count = 0;
            glm::vec3 bmin, bmax;
        };
        std::vector<Batch> batches;
        bool ready = false;
        bool pending = false;
        bool detail = false;
    };
    static constexpr float kCell = 128.f;
    static int64_t key(int cx, int cz) { return ((int64_t)cx << 32) ^ (uint32_t)cz; }
    // detail = the near layer (grass, ferns, flowers) streamed in a small radius around the camera
    void generateCell(int cx, int cz, bool detail, std::vector<TreeInstance>& out) const;
    void stream(std::unordered_map<int64_t, std::unique_ptr<Cell>>& cells, const glm::vec3& cam, float radius, bool detail);
    void uploadCell(Cell& c);

    SpeciesDef species_[SP_COUNT];
    std::unordered_map<int64_t, std::unique_ptr<Cell>> cells_, detail_;
    std::vector<glm::vec3> removed_;
    struct Dyn {
        GLuint vbo = 0;
        std::vector<float> data;
        int count = 0;
        glm::vec3 bmin, bmax;
    };
    std::unordered_map<int, Dyn> dyn_;  // instance buckets, key ((layer, species), variant, lod)
    int version_[2] = {0, 0}, builtVersion_[2] = {-1, -1};
    glm::vec3 builtAt_[2] = {glm::vec3(1e9f), glm::vec3(1e9f)};
    glm::mat4 instanceMatrix(const TreeInstance& t) const;
    Texture frondTex_, jungleTex_, oakTex_, pineTex_, grassTex_, fernTex_, bushTex_;
};
