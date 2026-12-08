#pragma once
// Baked static models (.dcm, see dcm.h) with PBR textures and LODs, cached by name.
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

#include "gfx/mesh.h"
#include "render/renderer.h"

struct ModelPart {
    Mesh mesh;
    int mat = 0;
};

class Model {
public:
    bool load(const std::string& path);
    // Adds draw items for one LOD (clamped). `tint` multiplies the base colour.
    void submit(RenderList& list, const glm::mat4& m, int lod = 0, const glm::vec4& tint = glm::vec4(1)) const;
    // Picks a LOD from distance (metres) using this model's size.
    int lodFor(float dist) const;
    int lodCount() const { return (int)lods.size(); }

    std::vector<std::vector<ModelPart>> lods;
    std::vector<Material> mats;
    glm::vec3 bmin{0}, bmax{0};
    std::string name;
    bool foliage = false;  // has alpha-tested leaves
};

namespace models {
// Loads assets/models/<name>/<name>.dcm once; returns nullptr if missing.
const Model* get(const std::string& name);
// Names usable with get() for a folder: itself, or "folder/variant" for each split variant inside.
std::vector<std::string> variants(const std::string& folder);
// Instanced batches for many copies of a model (vegetation, rocks, props).
// `xforms` are per-instance mat4 + vec4 extra (tint rgb, wind phase) = 80 bytes.
struct Batch {
    const Model* model = nullptr;
    int lod = 0;
    GLuint vbo = 0;
    int count = 0;
    glm::vec3 bmin{1e9f}, bmax{-1e9f};
};
void uploadBatch(Batch& b, const std::vector<glm::mat4>& xf, const std::vector<glm::vec4>& extra);
void submitBatch(RenderList& list, const Batch& b, float maxDistance = 1e9f, bool shadows = true);
}  // namespace models
