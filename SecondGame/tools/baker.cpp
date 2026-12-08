// AssetBaker: converts downloaded source assets into the game's runtime formats.
//
//   AssetBaker model <in.gltf> <outDir> <name> [--maxtris N] [--leafkeep F] [--leafscale S]
//                    [--lod1 F] [--tex N] [--scale S] [--center] [--ground]
//       glTF (Poly Haven) -> outDir/name.dcm + resized textures. Opaque parts are simplified with
//       meshoptimizer to fit N triangles; alpha-tested foliage parts are thinned by dropping whole
//       leaf cards (keeping fraction F, enlarging survivors by up to S) - how film-quality trees
//       with millions of leaves become real-time trees.
//   AssetBaker tex <in> <out> [maxSize] [--spec2orm] [--alpha <mask>]
//       Converts/resizes a texture (TGA/PNG/JPG). --spec2orm turns a specular map into an ORM map.
#define CGLTF_IMPLEMENTATION
#include "cgltf/cgltf.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <numeric>
#include <random>
#include <string>
#include <vector>

#include "gfx/dcm.h"
#include "meshoptimizer/meshoptimizer.h"

namespace fs = std::filesystem;

// ---------------------------------------------------------------------------------------------
struct Image {
    int w = 0, h = 0;
    std::vector<uint8_t> px;  // RGBA8
};

static bool loadImage(const std::string& p, Image& im) {
    int n;
    uint8_t* d = stbi_load(p.c_str(), &im.w, &im.h, &n, 4);
    if (!d) return false;
    im.px.assign(d, d + (size_t)im.w * im.h * 4);
    stbi_image_free(d);
    return true;
}

static void halve(Image& im) {
    int w = std::max(1, im.w / 2), h = std::max(1, im.h / 2);
    std::vector<uint8_t> o((size_t)w * h * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            for (int c = 0; c < 4; ++c) {
                int s = 0;
                for (int dy = 0; dy < 2; ++dy)
                    for (int dx = 0; dx < 2; ++dx) {
                        int sx = std::min(x * 2 + dx, im.w - 1), sy = std::min(y * 2 + dy, im.h - 1);
                        s += im.px[((size_t)sy * im.w + sx) * 4 + c];
                    }
                o[((size_t)y * w + x) * 4 + c] = (uint8_t)((s + 2) / 4);
            }
    im.w = w;
    im.h = h;
    im.px.swap(o);
}

static bool writeImage(const std::string& p, Image im, int maxSize, bool alpha) {
    while (std::max(im.w, im.h) > maxSize) halve(im);
    if (alpha) return stbi_write_png(p.c_str(), im.w, im.h, 4, im.px.data(), im.w * 4) != 0;
    std::vector<uint8_t> rgb((size_t)im.w * im.h * 3);
    for (size_t k = 0; k < (size_t)im.w * im.h; ++k)
        for (int c = 0; c < 3; ++c) rgb[k * 3 + c] = im.px[k * 4 + c];
    return stbi_write_jpg(p.c_str(), im.w, im.h, 3, rgb.data(), 90) != 0;
}

// ---------------------------------------------------------------------------------------------
struct V {
    float p[3], n[3], uv[2], t[4];
};
struct Part {
    int mat;
    std::vector<V> v;
    std::vector<uint32_t> i;
};

static void computeTangents(Part& p) {
    std::vector<std::array<float, 3>> T(p.v.size(), {0, 0, 0}), B(p.v.size(), {0, 0, 0});
    for (size_t k = 0; k + 2 < p.i.size(); k += 3) {
        V &a = p.v[p.i[k]], &b = p.v[p.i[k + 1]], &c = p.v[p.i[k + 2]];
        float e1[3], e2[3];
        for (int j = 0; j < 3; ++j) e1[j] = b.p[j] - a.p[j], e2[j] = c.p[j] - a.p[j];
        float d1x = b.uv[0] - a.uv[0], d1y = b.uv[1] - a.uv[1], d2x = c.uv[0] - a.uv[0], d2y = c.uv[1] - a.uv[1];
        float r = d1x * d2y - d2x * d1y;
        if (std::abs(r) < 1e-12f) continue;
        r = 1.f / r;
        for (uint32_t q : {p.i[k], p.i[k + 1], p.i[k + 2]})
            for (int j = 0; j < 3; ++j) {
                T[q][j] += (e1[j] * d2y - e2[j] * d1y) * r;
                B[q][j] += (e2[j] * d1x - e1[j] * d2x) * r;
            }
    }
    for (size_t k = 0; k < p.v.size(); ++k) {
        float* n = p.v[k].n;
        float d = n[0] * T[k][0] + n[1] * T[k][1] + n[2] * T[k][2];
        float t[3] = {T[k][0] - n[0] * d, T[k][1] - n[1] * d, T[k][2] - n[2] * d};
        float l = std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]);
        if (l < 1e-8f) {
            t[0] = 1, t[1] = 0, t[2] = 0;
            l = 1;
        }
        for (int j = 0; j < 3; ++j) p.v[k].t[j] = t[j] / l;
        float cx = n[1] * t[2] - n[2] * t[1], cy = n[2] * t[0] - n[0] * t[2], cz = n[0] * t[1] - n[1] * t[0];
        p.v[k].t[3] = (cx * B[k][0] + cy * B[k][1] + cz * B[k][2]) < 0 ? -1.f : 1.f;
    }
}

// Drops unreferenced vertices.
static void compact(Part& p) {
    std::vector<uint32_t> remap(p.v.size(), ~0u);
    std::vector<V> nv;
    for (uint32_t& i : p.i) {
        if (remap[i] == ~0u) {
            remap[i] = (uint32_t)nv.size();
            nv.push_back(p.v[i]);
        }
        i = remap[i];
    }
    p.v.swap(nv);
}

static Part simplify(const Part& src, size_t targetTris) {
    Part p = src;
    if (p.i.size() / 3 <= targetTris) return p;
    std::vector<uint32_t> out(p.i.size());
    float err = 0;
    size_t n = meshopt_simplify(out.data(), p.i.data(), p.i.size(), &p.v[0].p[0], p.v.size(), sizeof(V), targetTris * 3, 0.05f,
                                0, &err);
    if (n / 3 > targetTris * 1.5f) {  // could not reach the target while keeping topology: go sloppy
        n = meshopt_simplifySloppy(out.data(), p.i.data(), p.i.size(), &p.v[0].p[0], p.v.size(), sizeof(V), targetTris * 3,
                                   0.2f, &err);
    }
    out.resize(n);
    p.i.swap(out);
    compact(p);
    return p;
}

// Foliage thinning: keep a random fraction of connected components (leaf cards), scaled up.
static Part thinCards(const Part& src, float keep, float scale, uint32_t seed) {
    if (keep >= 0.999f) return src;
    size_t nv = src.v.size();
    std::vector<uint32_t> parent(nv);
    std::iota(parent.begin(), parent.end(), 0);
    auto find = [&](uint32_t x) {
        while (parent[x] != x) x = parent[x] = parent[parent[x]];
        return x;
    };
    for (size_t k = 0; k + 2 < src.i.size(); k += 3) {
        uint32_t a = find(src.i[k]), b = find(src.i[k + 1]), c = find(src.i[k + 2]);
        parent[b] = a;
        parent[find(c)] = a;
    }
    // component centroid + keep decision
    std::map<uint32_t, std::array<float, 4>> cent;
    for (size_t k = 0; k < nv; ++k) {
        auto& c = cent[find((uint32_t)k)];
        for (int j = 0; j < 3; ++j) c[j] += src.v[k].p[j];
        c[3] += 1;
    }
    std::mt19937 rng(seed);
    std::uniform_real_distribution<float> U(0, 1);
    std::map<uint32_t, bool> kept;
    for (auto& [r, c] : cent) kept[r] = U(rng) < keep;
    Part p;
    p.mat = src.mat;
    p.v = src.v;
    for (size_t k = 0; k < nv; ++k) {
        uint32_t r = find((uint32_t)k);
        if (!kept[r]) continue;
        auto& c = cent[r];
        for (int j = 0; j < 3; ++j) {
            float m = c[j] / c[3];
            p.v[k].p[j] = m + (src.v[k].p[j] - m) * scale;
        }
    }
    for (size_t k = 0; k + 2 < src.i.size(); k += 3)
        if (kept[find(src.i[k])]) p.i.insert(p.i.end(), {src.i[k], src.i[k + 1], src.i[k + 2]});
    compact(p);
    return p;
}

// ---------------------------------------------------------------------------------------------
struct Opts {
    size_t maxTris = 60000;
    float leafKeep = 1.f, leafScale = 1.f, lod1 = 0.25f, scale = 1.f;
    int tex = 1024;
    bool center = false, ground = false;
    std::string node;  // only nodes whose name contains this
    bool nodeExact = false;
    std::string texName;  // texture file prefix (split variants share one set of textures)
};

static std::string texOut(const fs::path& srcDir, const char* uri, const fs::path& outDir, const std::string& name, int k,
                          const char* kind, int maxSize, bool wantAlpha, std::map<std::string, std::string>& done) {
    if (!uri) return "";
    std::string key = std::string(uri) + kind;
    if (done.count(key)) return done[key];
    fs::path in = srcDir / uri;
    Image im;
    if (!loadImage(in.string(), im)) {
        std::printf("  !! cannot read %s\n", in.string().c_str());
        return "";
    }
    bool alpha = false;
    if (wantAlpha) {
        // separate alpha mask next to the diffuse map? (Poly Haven: *_diff_1k.jpg + *_alpha_1k.png)
        std::string fn = in.filename().string();
        size_t d = fn.find("_diff_");
        if (d != std::string::npos) {
            std::string an = fn.substr(0, d) + "_alpha_" + fn.substr(d + 6);
            an = an.substr(0, an.find_last_of('.')) + ".png";
            Image a;
            if (loadImage((in.parent_path() / an).string(), a) && a.w == im.w && a.h == im.h) {
                for (size_t q = 0; q < (size_t)im.w * im.h; ++q) im.px[q * 4 + 3] = a.px[q * 4];
                std::printf("  merged alpha %s\n", an.c_str());
            }
        }
        for (size_t q = 0; q < (size_t)im.w * im.h && !alpha; ++q) alpha = im.px[q * 4 + 3] < 250;
    }
    std::string stem = name + "_" + std::to_string(k) + "_" + kind;
    for (const char* ext : {".png", ".jpg"})  // already written by an earlier split variant
        if (fs::exists(outDir / (stem + ext))) return done[key] = stem + ext;
    std::string out = stem + (alpha ? ".png" : ".jpg");
    writeImage((outDir / out).string(), im, maxSize, alpha);
    done[key] = out;
    return out;
}

static int bakeModel(const std::string& inPath, const std::string& outDirS, const std::string& name, const Opts& o) {
    cgltf_options opt{};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&opt, inPath.c_str(), &data) != cgltf_result_success ||
        cgltf_load_buffers(&opt, data, inPath.c_str()) != cgltf_result_success) {
        std::printf("cannot load %s\n", inPath.c_str());
        return 1;
    }
    std::printf("  parsed %zu materials %zu meshes\n", data->materials_count, data->meshes_count);
    fs::path srcDir = fs::path(inPath).parent_path(), outDir = outDirS;
    fs::create_directories(outDir);

    // ---- materials ----
    std::vector<DcmMaterial> mats;
    std::map<std::string, std::string> texDone;
    for (size_t k = 0; k < data->materials_count; ++k) {
        const cgltf_material& m = data->materials[k];
        std::printf("  mat %zu\n", k);
        DcmMaterial d{};
        const auto& pbr = m.pbr_metallic_roughness;
        for (int j = 0; j < 4; ++j) d.color[j] = pbr.base_color_factor[j];
        d.rough = pbr.roughness_factor;
        d.metal = pbr.metallic_factor;
        bool mask = m.alpha_mode != cgltf_alpha_mode_opaque;
        auto uri = [](const cgltf_texture_view& v) -> const char* {
            return v.texture && v.texture->image ? v.texture->image->uri : nullptr;
        };
        std::string a = texOut(srcDir, uri(pbr.base_color_texture), outDir, o.texName.empty() ? name : o.texName, (int)k, "albedo", o.tex, mask, texDone);
        std::string n = texOut(srcDir, uri(m.normal_texture), outDir, o.texName.empty() ? name : o.texName, (int)k, "normal", o.tex, false, texDone);
        std::string r = texOut(srcDir, uri(pbr.metallic_roughness_texture), outDir, o.texName.empty() ? name : o.texName, (int)k, "orm", o.tex, false, texDone);
        std::snprintf(d.albedo, sizeof d.albedo, "%s", a.c_str());
        std::snprintf(d.normal, sizeof d.normal, "%s", n.c_str());
        std::snprintf(d.orm, sizeof d.orm, "%s", r.c_str());
        if (mask && a.find(".png") != std::string::npos) d.flags |= DCM_ALPHA | DCM_FOLIAGE;
        if (m.double_sided) d.flags |= DCM_TWOSIDED;
        if (m.emissive_texture.texture || m.emissive_factor[0] + m.emissive_factor[1] + m.emissive_factor[2] > 0.01f) {
            d.flags |= DCM_EMISSIVE;
            for (int j = 0; j < 3; ++j) d.emissive[j] = m.emissive_factor[j];
        }
        mats.push_back(d);
        std::printf("  material %zu %s: %s %s %s%s\n", k, m.name ? m.name : "", d.albedo, d.normal, d.orm,
                    (d.flags & DCM_ALPHA) ? " [alpha]" : "");
    }
    if (mats.empty()) {
        DcmMaterial d{};
        d.color[0] = d.color[1] = d.color[2] = d.color[3] = 1;
        d.rough = 0.6f;
        mats.push_back(d);
    }

    // ---- geometry: one part per material ----
    std::map<int, Part> parts;
    for (size_t nidx = 0; nidx < data->nodes_count; ++nidx) {
        const cgltf_node& node = data->nodes[nidx];
        if (!node.mesh) continue;
        if (!o.node.empty() && (!node.name || (o.nodeExact ? o.node != node.name : !std::strstr(node.name, o.node.c_str())))) continue;
        float M[16];
        cgltf_node_transform_world(&node, M);
        for (size_t pi = 0; pi < node.mesh->primitives_count; ++pi) {
            const cgltf_primitive& prim = node.mesh->primitives[pi];
            if (prim.type != cgltf_primitive_type_triangles) continue;
            int mi = prim.material ? (int)(prim.material - data->materials) : 0;
            Part& P = parts[mi];
            P.mat = mi;
            const cgltf_accessor *pos = nullptr, *nrm = nullptr, *uv = nullptr;
            for (size_t a = 0; a < prim.attributes_count; ++a) {
                const auto& at = prim.attributes[a];
                if (at.type == cgltf_attribute_type_position) pos = at.data;
                if (at.type == cgltf_attribute_type_normal) nrm = at.data;
                if (at.type == cgltf_attribute_type_texcoord && at.index == 0) uv = at.data;
            }
            if (!pos) continue;
            float uvs[2] = {1, 1}, uvo[2] = {0, 0};
            if (prim.material && prim.material->pbr_metallic_roughness.base_color_texture.has_transform) {
                const auto& tt = prim.material->pbr_metallic_roughness.base_color_texture.transform;
                uvs[0] = tt.scale[0]; uvs[1] = tt.scale[1]; uvo[0] = tt.offset[0]; uvo[1] = tt.offset[1];
            }
            uint32_t base = (uint32_t)P.v.size();
            for (size_t q = 0; q < pos->count; ++q) {
                V v{};
                float p[3] = {0, 0, 0}, n[3] = {0, 1, 0}, t[2] = {0, 0};
                cgltf_accessor_read_float(pos, q, p, 3);
                if (nrm) cgltf_accessor_read_float(nrm, q, n, 3);
                if (uv) cgltf_accessor_read_float(uv, q, t, 2);
                for (int j = 0; j < 3; ++j) {
                    v.p[j] = (M[0 * 4 + j] * p[0] + M[1 * 4 + j] * p[1] + M[2 * 4 + j] * p[2] + M[3 * 4 + j]) * o.scale;
                    v.n[j] = M[0 * 4 + j] * n[0] + M[1 * 4 + j] * n[1] + M[2 * 4 + j] * n[2];
                }
                float l = std::sqrt(v.n[0] * v.n[0] + v.n[1] * v.n[1] + v.n[2] * v.n[2]);
                for (int j = 0; j < 3; ++j) v.n[j] = l > 0 ? v.n[j] / l : (j == 1 ? 1.f : 0.f);
                v.uv[0] = t[0] * uvs[0] + uvo[0];
                v.uv[1] = t[1] * uvs[1] + uvo[1];
                P.v.push_back(v);
            }
            if (prim.indices) {
                for (size_t q = 0; q < prim.indices->count; ++q) P.i.push_back(base + (uint32_t)cgltf_accessor_read_index(prim.indices, q));
            } else {
                for (size_t q = 0; q < pos->count; ++q) P.i.push_back(base + (uint32_t)q);
            }
        }
    }
    // bounds, optional recentring
    float mn[3] = {1e30f, 1e30f, 1e30f}, mx[3] = {-1e30f, -1e30f, -1e30f};
    for (auto& [k, p] : parts)
        for (auto& v : p.v)
            for (int j = 0; j < 3; ++j) mn[j] = std::min(mn[j], v.p[j]), mx[j] = std::max(mx[j], v.p[j]);
    if (o.center || o.ground) {
        float off[3] = {o.center ? (mn[0] + mx[0]) * 0.5f : 0.f, o.ground ? mn[1] : 0.f, o.center ? (mn[2] + mx[2]) * 0.5f : 0.f};
        for (auto& [k, p] : parts)
            for (auto& v : p.v)
                for (int j = 0; j < 3; ++j) v.p[j] -= off[j];
        for (int j = 0; j < 3; ++j) mn[j] -= off[j], mx[j] -= off[j];
    }

    size_t opaqueTris = 0, foliageTris = 0;
    for (auto& [k, p] : parts) ((mats[k].flags & DCM_FOLIAGE) ? foliageTris : opaqueTris) += p.i.size() / 3;
    std::printf("  source: %zu opaque + %zu foliage triangles\n", opaqueTris, foliageTris);

    // ---- LODs ----
    std::vector<std::vector<Part>> lods(o.lod1 > 0 ? 2 : 1);
    for (int L = 0; L < (int)lods.size(); ++L) {
        float f = L == 0 ? 1.f : o.lod1;
        for (auto& [k, p] : parts) {
            Part q;
            if (mats[k].flags & DCM_FOLIAGE) {
                float keep = o.leafKeep * f;
                float s = std::min(o.leafScale * (L == 0 ? 1.f : std::sqrt(1.f / f)), o.leafScale * 2.2f);
                q = thinCards(p, keep, keep < 0.999f ? s : 1.f, 1234 + L);
            } else {
                size_t share = opaqueTris ? (size_t)(o.maxTris * f * (double)(p.i.size() / 3) / opaqueTris) : 0;
                q = simplify(p, std::max<size_t>(share, 12));
            }
            if (q.i.empty()) continue;
            computeTangents(q);
            lods[L].push_back(std::move(q));
        }
    }
    // ---- write ----
    fs::path outFile = outDir / (name + ".dcm");
    FILE* f = std::fopen(outFile.string().c_str(), "wb");
    if (!f) return 1;
    std::fwrite("DCM1", 1, 4, f);
    uint32_t u = kDcmVersion;
    std::fwrite(&u, 4, 1, f);
    u = (uint32_t)mats.size();
    std::fwrite(&u, 4, 1, f);
    std::fwrite(mats.data(), sizeof(DcmMaterial), mats.size(), f);
    u = (uint32_t)lods.size();
    std::fwrite(&u, 4, 1, f);
    for (auto& L : lods) {
        u = (uint32_t)L.size();
        std::fwrite(&u, 4, 1, f);
        size_t tris = 0;
        for (auto& p : L) {
            uint32_t h[3] = {(uint32_t)p.mat, (uint32_t)p.v.size(), (uint32_t)p.i.size()};
            std::fwrite(h, 4, 3, f);
            std::fwrite(p.v.data(), sizeof(V), p.v.size(), f);
            std::fwrite(p.i.data(), 4, p.i.size(), f);
            tris += p.i.size() / 3;
        }
        std::printf("  LOD: %zu triangles\n", tris);
    }
    std::fwrite(mn, 4, 3, f);
    std::fwrite(mx, 4, 3, f);
    std::fclose(f);
    std::printf("  bounds %.2f %.2f %.2f .. %.2f %.2f %.2f -> %s\n", mn[0], mn[1], mn[2], mx[0], mx[1], mx[2], outFile.string().c_str());
    cgltf_free(data);
    return 0;
}

static int bakeTex(int argc, char** argv) {
    if (argc < 4) return 1;
    int maxSize = argc > 4 && argv[4][0] != '-' ? std::atoi(argv[4]) : 1024;
    bool spec2orm = false;
    std::string mask;
    for (int k = 4; k < argc; ++k) {
        if (!std::strcmp(argv[k], "--spec2orm")) spec2orm = true;
        if (!std::strcmp(argv[k], "--alpha") && k + 1 < argc) mask = argv[k + 1];
    }
    Image im;
    if (!loadImage(argv[2], im)) {
        std::printf("cannot read %s\n", argv[2]);
        return 1;
    }
    if (spec2orm) {
        for (size_t q = 0; q < (size_t)im.w * im.h; ++q) {
            uint8_t* p = &im.px[q * 4];
            float s = (p[0] + p[1] + p[2]) / (3.f * 255.f);
            p[0] = 255;
            p[1] = (uint8_t)(255.f * std::clamp(0.85f - s * 0.75f, 0.2f, 0.95f));
            p[2] = 0;
            p[3] = 255;
        }
    }
    bool alpha = false;
    if (!mask.empty()) {
        Image a;
        if (loadImage(mask, a) && a.w == im.w && a.h == im.h) {
            for (size_t q = 0; q < (size_t)im.w * im.h; ++q) im.px[q * 4 + 3] = a.px[q * 4];
            alpha = true;
        }
    }
    std::string out = argv[3];
    if (out.size() > 4 && out.substr(out.size() - 4) == ".png") alpha = true;
    return writeImage(out, im, maxSize, alpha) ? 0 : 1;
}

int main(int argc, char** argv) {
    std::setvbuf(stdout, nullptr, _IONBF, 0);
    if (argc >= 5 && !std::strcmp(argv[1], "model")) {
        Opts o;
        bool split = false, keep = false;
        for (int k = 5; k < argc; ++k) {
            std::string a = argv[k];
            auto next = [&]() { return k + 1 < argc ? argv[++k] : "0"; };
            if (a == "--maxtris") o.maxTris = (size_t)std::atoll(next());
            else if (a == "--leafkeep") o.leafKeep = (float)std::atof(next());
            else if (a == "--leafscale") o.leafScale = (float)std::atof(next());
            else if (a == "--lod1") o.lod1 = (float)std::atof(next());
            else if (a == "--tex") o.tex = std::atoi(next());
            else if (a == "--scale") o.scale = (float)std::atof(next());
            else if (a == "--center") o.center = true;
            else if (a == "--ground") o.ground = true;
            else if (a == "--node") o.node = next();
            else if (a == "--split") split = true;
            else if (a == "--keep") keep = true;  // split: keep source placement (animation pose sets)
        }
        if (split) {  // one .dcm per mesh node (variant), all sharing the folder's textures
            cgltf_options opt{};
            cgltf_data* data = nullptr;
            if (cgltf_parse_file(&opt, argv[2], &data) != cgltf_result_success) return 1;
            std::vector<std::string> names;
            for (size_t i = 0; i < data->nodes_count; ++i)
                if (data->nodes[i].mesh && data->nodes[i].name) names.push_back(data->nodes[i].name);
            cgltf_free(data);
            int rc = 0;
            for (auto& nn : names) {
                Opts so = o;
                so.node = nn;
                so.nodeExact = true;
                so.texName = argv[4];
                so.center = so.ground = !keep;
                std::string vn = nn;
                size_t p = vn.find("_LOD0");
                if (p != std::string::npos) vn.erase(p);
                std::printf("[%s]\n", vn.c_str());
                rc |= bakeModel(argv[2], argv[3], vn, so);
            }
            return rc;
        }
        std::printf("[%s]\n", argv[4]);
        return bakeModel(argv[2], argv[3], argv[4], o);
    }
    if (argc >= 4 && !std::strcmp(argv[1], "tex")) return bakeTex(argc, argv);
    std::printf("usage: AssetBaker model <in.gltf> <outDir> <name> [opts] | tex <in> <out> [size] [--spec2orm] [--alpha mask]\n");
    return 1;
}
