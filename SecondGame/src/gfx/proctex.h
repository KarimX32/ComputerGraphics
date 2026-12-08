#pragma once
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

#include "gfx/texture.h"

// CPU "canvas" used to paint textures in code (leaves, fronds, grass, UI icons, signs).
struct Canvas {
    int w, h;
    std::vector<uint8_t> px;  // RGBA8
    Canvas(int w_, int h_, glm::vec4 clear = glm::vec4(0));
    void blend(int x, int y, const glm::vec4& c);  // alpha-over
    void ellipse(glm::vec2 c, glm::vec2 r, float angle, const glm::vec4& col, float softness = 1.f);
    void line(glm::vec2 a, glm::vec2 b, float w0, float w1, const glm::vec4& c0, const glm::vec4& c1);
    void rect(glm::vec2 a, glm::vec2 b, const glm::vec4& col);
    void noiseTint(float amount, int seed);
    // Bleeds colour into transparent texels so mipmaps of alpha-tested textures don't halo.
    void dilate(int passes = 4);
    Texture upload(bool mips = true) const;
};

namespace proctex {
Texture palmFrond();
Texture leafCluster(glm::vec3 base, int seed);
Texture pineBranch();
Texture grassBlades();
Texture fern();
}  // namespace proctex
