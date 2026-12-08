#include "gfx/texture.h"

#include <algorithm>
#include <cmath>
#include <thread>

#include "core/log.h"
#include "core/paths.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_GIF
#define STBI_NO_PSD
#define STBI_NO_PIC
#define STBI_NO_PNM
#include "stb/stb_image.h"

void Texture::release() {
    if (id) glDeleteTextures(1, &id);
    id = 0;
}

namespace tex {

float maxAnisotropy() { return 8.0f; }

void setFilter(GLenum target, GLenum minF, GLenum magF, bool clamp) {
    glTexParameteri(target, GL_TEXTURE_MIN_FILTER, (GLint)minF);
    glTexParameteri(target, GL_TEXTURE_MAG_FILTER, (GLint)magF);
    GLint wrap = clamp ? GL_CLAMP_TO_EDGE : GL_REPEAT;
    glTexParameteri(target, GL_TEXTURE_WRAP_S, wrap);
    glTexParameteri(target, GL_TEXTURE_WRAP_T, wrap);
    glTexParameteri(target, GL_TEXTURE_WRAP_R, wrap);
}

Texture fromRGBA(int w, int h, const uint8_t* data, bool mips, bool repeat) {
    Texture t;
    t.w = w;
    t.h = h;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, data);
    if (mips) {
        glGenerateMipmap(GL_TEXTURE_2D);
        setFilter(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, !repeat);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, maxAnisotropy());
    } else {
        setFilter(GL_TEXTURE_2D, GL_LINEAR, GL_LINEAR, !repeat);
    }
    return t;
}

Texture load(const std::string& path, bool, bool repeat) {
    Texture t;
    int w, h, n;
    if (stbi_is_hdr(path.c_str())) {
        float* d = stbi_loadf(path.c_str(), &w, &h, &n, 4);
        if (!d) return t;
        t.w = w;
        t.h = h;
        glGenTextures(1, &t.id);
        glBindTexture(GL_TEXTURE_2D, t.id);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_FLOAT, d);
        glGenerateMipmap(GL_TEXTURE_2D);
        setFilter(GL_TEXTURE_2D, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, !repeat);
        stbi_image_free(d);
        return t;
    }
    uint8_t* d = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!d) {
        logWarn("Texture not found or unreadable: %s", path.c_str());
        return t;
    }
    t = fromRGBA(w, h, d, true, repeat);
    stbi_image_free(d);
    return t;
}

Texture create2D(int w, int h, GLenum internalFormat, GLenum filter, bool clamp, int levels) {
    Texture t;
    t.w = w;
    t.h = h;
    glGenTextures(1, &t.id);
    glBindTexture(GL_TEXTURE_2D, t.id);
    glTexStorage2D(GL_TEXTURE_2D, levels, internalFormat, w, h);
    GLenum minF = levels > 1 ? (filter == GL_LINEAR ? GL_LINEAR_MIPMAP_LINEAR : GL_NEAREST_MIPMAP_NEAREST) : filter;
    setFilter(GL_TEXTURE_2D, minF, filter, clamp);
    return t;
}

}  // namespace tex

// ---------------------------------------------------------------------------------------------
// Material library

static const char* kMatFolders[MAT_COUNT] = {
    "sand_01",          "damp_beach_sand",        "leafy_grass",        "forest_leaves_02",
    "rocky_terrain_02", "cliff_side",             "asphalt_02",         "red_brick_03",
    "weathered_brown_planks", "clay_roof_tiles_02", "bark_brown_02",    "rusty_metal_02",
    "coral_gravel",     "concrete_floor_02",      "brown_mud_leaves_01", nullptr,
    // town / buildings
    "white_stucco_02", "white_planks_clean", "grey_roof_01", "box_profile_metal_sheet", "wood_floor", "long_white_tiles",
    "painted_plaster_wall", "wood_floor_deck", "square_concrete_pavers", "garage_floor", "roof_slates_03"};

// Fallback colours when a texture set is missing (keeps the game running without assets).
static const uint8_t kMatFallback[MAT_COUNT][3] = {
    {214, 196, 160}, {150, 130, 100}, {90, 120, 60}, {70, 80, 40},   {120, 115, 105}, {110, 100, 95},
    {60, 60, 62},    {150, 70, 55},   {120, 90, 60}, {160, 80, 60},  {90, 70, 55},    {130, 80, 50},
    {170, 160, 140}, {150, 150, 145}, {90, 70, 50},  {255, 255, 255},
    {235, 230, 220}, {230, 230, 225}, {80, 80, 85}, {150, 155, 160}, {150, 105, 70}, {235, 235, 235},
    {240, 238, 232}, {140, 110, 80}, {170, 168, 160}, {150, 150, 150}, {70, 75, 80}};

static void resizeNearest(const uint8_t* src, int sw, int sh, uint8_t* dst, int dw, int dh) {
    for (int y = 0; y < dh; ++y)
        for (int x = 0; x < dw; ++x) {
            const uint8_t* s = src + ((y * sh / dh) * sw + (x * sw / dw)) * 4;
            std::copy(s, s + 4, dst + (y * dw + x) * 4);
        }
}

void MaterialLibrary::load(int size) {
    const size_t layerBytes = (size_t)size * size * 4;
    std::vector<uint8_t> albedo(layerBytes * MAT_COUNT), normal(layerBytes * MAT_COUNT);

    // Decode JPGs on worker threads (the slow part), then upload on this thread.
    std::vector<std::thread> workers;
    for (int i = 0; i < MAT_COUNT; ++i) {
        workers.emplace_back([&, i] {
            uint8_t* a = albedo.data() + layerBytes * i;
            uint8_t* nm = normal.data() + layerBytes * i;
            auto loadMap = [&](const char* map, std::vector<uint8_t>& out) -> bool {
                if (!kMatFolders[i]) return false;
                std::string p = paths::asset(std::string("textures/") + kMatFolders[i] + "/" + map + ".jpg");
                int w, h, n;
                uint8_t* d = stbi_load(p.c_str(), &w, &h, &n, 4);
                if (!d) return false;
                out.resize(layerBytes);
                if (w == size && h == size)
                    std::copy(d, d + layerBytes, out.begin());
                else
                    resizeNearest(d, w, h, out.data(), size, size);
                stbi_image_free(d);
                return true;
            };
            std::vector<uint8_t> A, R, N, O;
            bool hasA = loadMap("albedo", A), hasR = loadMap("rough", R), hasN = loadMap("normal", N),
                 hasO = loadMap("ao", O);
            for (size_t p = 0; p < (size_t)size * size; ++p) {
                uint8_t* ap = a + p * 4;
                uint8_t* np = nm + p * 4;
                if (hasA) {
                    ap[0] = A[p * 4];
                    ap[1] = A[p * 4 + 1];
                    ap[2] = A[p * 4 + 2];
                } else {
                    ap[0] = kMatFallback[i][0];
                    ap[1] = kMatFallback[i][1];
                    ap[2] = kMatFallback[i][2];
                }
                ap[3] = hasR ? R[p * 4] : 200;
                np[0] = hasN ? N[p * 4] : 128;
                np[1] = hasN ? N[p * 4 + 1] : 128;
                np[2] = hasO ? O[p * 4] : 255;
                np[3] = 255;
            }
        });
    }
    for (auto& t : workers) t.join();

    int levels = 1 + (int)std::floor(std::log2((float)size));
    auto upload = [&](Texture& t, const std::vector<uint8_t>& data) {
        t.target = GL_TEXTURE_2D_ARRAY;
        t.w = t.h = size;
        t.layers = MAT_COUNT;
        glGenTextures(1, &t.id);
        glBindTexture(GL_TEXTURE_2D_ARRAY, t.id);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, levels, GL_RGBA8, size, size, MAT_COUNT);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage3D(GL_TEXTURE_2D_ARRAY, 0, 0, 0, 0, size, size, MAT_COUNT, GL_RGBA, GL_UNSIGNED_BYTE,
                        data.data());
        glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
        tex::setFilter(GL_TEXTURE_2D_ARRAY, GL_LINEAR_MIPMAP_LINEAR, GL_LINEAR, false);
        glTexParameterf(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAX_ANISOTROPY, tex::maxAnisotropy());
    };
    upload(albedo_, albedo);
    upload(normal_, normal);
    logInfo("Material library: %d layers at %dx%d", (int)MAT_COUNT, size, size);
}
