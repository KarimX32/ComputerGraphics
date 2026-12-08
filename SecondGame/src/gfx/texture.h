#pragma once
#include <cstdint>
#include <string>
#include <vector>

#include "gfx/gl.h"

struct Texture {
    GLuint id = 0;
    GLenum target = GL_TEXTURE_2D;
    int w = 0, h = 0, layers = 1;
    void release();
};

namespace tex {
// Loads PNG/JPG/HDR from disk with mipmaps + anisotropic filtering. Returns id 0 on failure.
Texture load(const std::string& path, bool srgbHint = true, bool repeat = true);
// RGBA8 texture from memory (w*h*4 bytes).
Texture fromRGBA(int w, int h, const uint8_t* data, bool mips = true, bool repeat = true);
// Allocates an empty 2D texture (render target, etc.).
Texture create2D(int w, int h, GLenum internalFormat, GLenum filter = GL_LINEAR, bool clamp = true, int levels = 1);
void setFilter(GLenum target, GLenum minF, GLenum magF, bool clamp);
float maxAnisotropy();
}  // namespace tex

// The shared PBR material library: every tiling material (sand, rock, brick, ...) is a layer in
// two texture arrays: albedo.rgb + roughness in A, normal.xy + AO in B. Terrain, buildings and
// props all index into it, so one bind covers the whole world.
enum MatLayer : int {
    MAT_SAND = 0,
    MAT_WETSAND,
    MAT_GRASS,
    MAT_JUNGLE,
    MAT_ROCK,
    MAT_CLIFF,
    MAT_ASPHALT,
    MAT_BRICK,
    MAT_PLANKS,
    MAT_ROOF,
    MAT_BARK,
    MAT_RUST,
    MAT_SEABED,
    MAT_CONCRETE,
    MAT_MUD,
    MAT_PLAIN,  // flat white (tinted per object)
    // town / buildings (TOWN agent)
    MAT_STUCCO,       // exterior render, tinted
    MAT_SIDING,       // painted clapboard, tinted
    MAT_SHINGLES,     // asphalt shingle roof
    MAT_METALROOF,    // box-profile metal sheet
    MAT_WOODFLOOR,    // interior floorboards
    MAT_TILES,        // white wall/floor tiles (kitchen, bath)
    MAT_PAINT,        // smooth interior wall paint, tinted
    MAT_DECK,         // porch/boardwalk decking
    MAT_PAVERS,       // sidewalk concrete pavers
    MAT_GARAGEFLOOR,  // sealed concrete
    MAT_SLATE,        // slate roof
    MAT_COUNT
};

class MaterialLibrary {
public:
    void load(int size = 1024);
    GLuint albedoArray() const { return albedo_.id; }
    GLuint normalArray() const { return normal_.id; }

private:
    Texture albedo_, normal_;
};
