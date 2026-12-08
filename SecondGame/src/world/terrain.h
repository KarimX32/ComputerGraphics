#pragma once
#include <atomic>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "gfx/camera.h"
#include "gfx/mesh.h"

// Quadtree terrain with distance-based LOD. Each node is a 32x32-quad grid (plus skirts that
// hide cracks between LODs) generated on worker threads from world::height(), uploaded on the
// GL thread. Leaves near the camera are 48 m wide (1.5 m spacing); the root covers 12 km.
class Terrain {
public:
    static constexpr int kGrid = 32;
    static constexpr int kMaxLevel = 8;
    static constexpr float kRootSize = 12288.f;

    void init();  // generates the coarse levels synchronously
    // Picks the nodes to draw for this camera and queues missing ones.
    void update(const glm::vec3& camPos, uint64_t frame);
    // Draws selected nodes that pass the frustum test (shader already bound).
    void draw(const Frustum& fr, bool shadowPass = false) const;
    int visibleNodes() const { return (int)selected_.size(); }
    int cachedNodes() const { return (int)nodes_.size(); }
    float lodSplit = 2.2f;
    bool lodColors = false;

    struct Node {
        Mesh mesh;
        glm::vec3 bmin, bmax;
        int level = 0;
        uint64_t lastUsed = 0;
        bool ready = false;
    };

private:
    static uint64_t key(int level, int ix, int iz) {
        return ((uint64_t)level << 48) | ((uint64_t)(uint32_t)(ix & 0xFFFFFF) << 24) | (uint32_t)(iz & 0xFFFFFF);
    }
    Node* get(int level, int ix, int iz, bool request);
    void select(int level, int ix, int iz, const glm::vec3& cam);
    void generate(int level, int ix, int iz, MeshData& out, glm::vec3& mn, glm::vec3& mx) const;

    std::unordered_map<uint64_t, std::unique_ptr<Node>> nodes_;
    std::vector<Node*> selected_;
    uint64_t frame_ = 0;
    int inflight_ = 0;
};
