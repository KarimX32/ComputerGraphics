#pragma once
// Impostors: a model pre-rendered from kImpostorFrames directions around its vertical axis into
// an albedo + normal atlas. Far trees are drawn as camera-facing quads that pick the frame
// matching the view direction (mesh.glsl IMPOSTOR variant), so a forest of thousands of trees
// costs two triangles each.
#include <glm/glm.hpp>

#include "gfx/gl.h"
#include "gfx/mesh.h"

class Model;

static constexpr int kImpostorFrames = 8;

struct Impostor {
    GLuint albedo = 0, normal = 0;
    glm::vec4 params{0};   // x frames, y width, z height, w base y (model space)
    glm::vec2 center{0};   // model-space xz centre of the quad
    bool valid() const { return albedo != 0; }
};

namespace impostor {
Impostor bake(const Model& m, int lod, int frameSize = 256);
const Mesh& quad();  // x in [-0.5, 0.5], y in [0, 1]
}  // namespace impostor
