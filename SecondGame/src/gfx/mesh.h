#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

#include "gfx/gl.h"

// Standard static vertex: 48 bytes.
struct Vertex {
    glm::vec3 pos;
    glm::vec3 nrm;
    glm::vec2 uv;
    glm::vec4 tan;  // xyz tangent, w handedness
};

// Static-world vertex adds a per-vertex material layer + tint, so whole chunks of buildings,
// rocks and props merge into a single draw call.
struct WorldVertex {
    glm::vec3 pos;
    glm::vec3 nrm;
    glm::vec2 uv;
    glm::vec4 color;  // rgb tint, a = material layer index
};

// Skinned vertex (characters, animals).
struct SkinVertex {
    glm::vec3 pos;
    glm::vec3 nrm;
    glm::vec2 uv;
    glm::vec4 tan;
    uint8_t joints[4];
    glm::vec4 weights;
};

enum class VertexKind { Standard, World, Skinned, Terrain };

class Mesh {
public:
    Mesh() = default;
    ~Mesh();
    Mesh(Mesh&& o) noexcept;
    Mesh& operator=(Mesh&& o) noexcept;
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;

    void upload(VertexKind kind, const void* verts, size_t vertBytes, size_t vertCount,
                const uint32_t* idx, size_t idxCount);
    void draw() const;
    void drawInstanced(int count) const;
    // Instanced attributes: mat4 at locations 8..11 (+ vec4 at 12) from `buffer`.
    void attachInstanceBuffer(GLuint buffer, int strideBytes, bool withExtra) const;
    bool valid() const { return vao_ != 0 && count_ > 0; }
    GLuint vao() const { return vao_; }
    int indexCount() const { return count_; }
    glm::vec3 bmin{0}, bmax{0};
    void release();

private:
    GLuint vao_ = 0, vbo_ = 0, ibo_ = 0;
    int count_ = 0;
};

// CPU-side triangle list builder used by every procedural generator.
struct MeshData {
    std::vector<Vertex> v;
    std::vector<uint32_t> i;
    void clear() {
        v.clear();
        i.clear();
    }
    void append(const MeshData& o, const glm::mat4& m = glm::mat4(1));
    void computeTangents();
    void computeNormals();
    Mesh upload();
};

struct WorldMeshData {
    std::vector<WorldVertex> v;
    std::vector<uint32_t> i;
    // Appends `src` transformed by `m`, coloured `tint`, using material layer `mat`.
    void add(const MeshData& src, const glm::mat4& m, const glm::vec3& tint, int mat, float uvScale = 1.f);
    Mesh upload();
};

namespace meshgen {
MeshData box(glm::vec3 half);  // UVs in metres (for tiling materials)
MeshData plane(float sx, float sz, int nx = 1, int nz = 1);
MeshData cylinder(float r, float h, int seg = 16, bool caps = true, float rTop = -1);  // base at y=0
MeshData cone(float r, float h, int seg = 16);
MeshData sphere(float r, int seg = 16, int rings = 12);
MeshData capsule(float r, float h, int seg = 12);
MeshData torus(float R, float r, int seg = 24, int side = 8);
MeshData fullscreenQuad();
// Generic lathe: profile points (radius, y) revolved around Y.
MeshData lathe(const std::vector<glm::vec2>& profile, int seg = 16);
// Gable roof prism over a w x d footprint, ridge along X, height h.
MeshData gableRoof(float w, float d, float h, float overhang = 0.3f);
}  // namespace meshgen
