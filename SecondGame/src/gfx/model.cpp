#include "gfx/model.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>

#include "core/log.h"
#include "core/paths.h"
#include "gfx/dcm.h"
#include "gfx/texture.h"

namespace {
std::map<std::string, GLuint> g_texCache;

GLuint loadTex(const std::filesystem::path& dir, const char* file) {
    if (!file || !file[0]) return 0;
    std::string p = (dir / file).string();
    auto it = g_texCache.find(p);
    if (it != g_texCache.end()) return it->second;
    Texture t = tex::load(p, true, true);
    if (!t.id) logWarn("model texture missing: %s", p.c_str());
    g_texCache[p] = t.id;
    return t.id;
}
}  // namespace

bool Model::load(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char magic[4];
    uint32_t ver = 0, nMat = 0, nLod = 0;
    bool ok = std::fread(magic, 1, 4, f) == 4 && !std::memcmp(magic, "DCM1", 4) && std::fread(&ver, 4, 1, f) == 1 &&
              std::fread(&nMat, 4, 1, f) == 1;
    if (!ok || ver != kDcmVersion) {
        std::fclose(f);
        return false;
    }
    std::filesystem::path dir = std::filesystem::path(path).parent_path();
    std::vector<DcmMaterial> dm(nMat);
    std::fread(dm.data(), sizeof(DcmMaterial), nMat, f);
    for (auto& d : dm) {
        Material m;
        m.tint = glm::vec4(d.color[0], d.color[1], d.color[2], 1);
        m.albedoTex = loadTex(dir, d.albedo);
        m.normalTex = loadTex(dir, d.normal);
        m.ormTex = loadTex(dir, d.orm);
        m.rough = m.ormTex ? -1.f : d.rough;
        m.metal = d.metal;
        m.alpha = (d.flags & DCM_ALPHA) != 0;
        m.twoSided = (d.flags & DCM_TWOSIDED) != 0 || m.alpha;
        if (d.flags & DCM_FOLIAGE) {
            m.flags = 1.f;
            m.wind = true;
            foliage = true;
        }
        if (!m.albedoTex) m.layer = MAT_PLAIN;
        mats.push_back(m);
    }
    std::fread(&nLod, 4, 1, f);
    for (uint32_t L = 0; L < nLod; ++L) {
        uint32_t nPart = 0;
        std::fread(&nPart, 4, 1, f);
        std::vector<ModelPart> parts;
        for (uint32_t p = 0; p < nPart; ++p) {
            uint32_t h[3];
            std::fread(h, 4, 3, f);
            std::vector<Vertex> v(h[1]);
            std::vector<uint32_t> idx(h[2]);
            std::fread(v.data(), sizeof(Vertex), h[1], f);
            std::fread(idx.data(), 4, h[2], f);
            if (h[2] == 0) continue;  // simplified away
            ModelPart mp;
            mp.mat = (int)std::min<uint32_t>(h[0], (uint32_t)mats.size() - 1);
            mp.mesh.upload(VertexKind::Standard, v.data(), v.size() * sizeof(Vertex), v.size(), idx.data(), idx.size());
            parts.push_back(std::move(mp));
        }
        if (!parts.empty()) lods.push_back(std::move(parts));  // an empty LOD falls back to the previous one
    }
    std::fread(&bmin, 4, 3, f);
    std::fread(&bmax, 4, 3, f);
    std::fclose(f);
    for (auto& L : lods)
        for (auto& p : L) {
            p.mesh.bmin = bmin;
            p.mesh.bmax = bmax;
        }
    return !lods.empty();
}

int Model::lodFor(float dist) const {
    float size = glm::length(bmax - bmin);
    return dist > std::max(25.f, size * 6.f) ? 1 : 0;
}

void Model::submit(RenderList& list, const glm::mat4& m, int lod, const glm::vec4& tint) const {
    if (lods.empty()) return;
    lod = std::clamp(lod, 0, (int)lods.size() - 1);
    for (const ModelPart& p : lods[lod]) {
        DrawItem d;
        d.mesh = &p.mesh;
        d.model = m;
        d.mat = mats[p.mat];
        d.mat.tint *= tint;
        list.items.push_back(d);
    }
}

namespace models {
const Model* get(const std::string& name) {
    static std::map<std::string, std::unique_ptr<Model>> cache;
    auto it = cache.find(name);
    if (it != cache.end()) return it->second.get();
    auto m = std::make_unique<Model>();
    // "folder" -> models/folder/folder.dcm; "folder/variant" -> models/folder/variant.dcm
    std::string p = name.find('/') != std::string::npos ? paths::asset("models/" + name + ".dcm") : paths::asset("models/" + name + "/" + name + ".dcm");
    if (!m->load(p)) {
        logWarn("model missing: %s", p.c_str());
        cache[name] = nullptr;
        return nullptr;
    }
    m->name = name;
    Model* r = m.get();
    cache[name] = std::move(m);
    return r;
}

void uploadBatch(Batch& b, const std::vector<glm::mat4>& xf, const std::vector<glm::vec4>& extra) {
    std::vector<float> data;
    data.reserve(xf.size() * 20);
    b.bmin = glm::vec3(1e9f);
    b.bmax = glm::vec3(-1e9f);
    for (size_t k = 0; k < xf.size(); ++k) {
        const float* m = &xf[k][0][0];
        data.insert(data.end(), m, m + 16);
        glm::vec4 e = k < extra.size() ? extra[k] : glm::vec4(1, 1, 1, 0);
        data.insert(data.end(), {e.x, e.y, e.z, e.w});
        if (b.model)
            for (int c = 0; c < 8; ++c) {
                glm::vec3 lc((c & 1) ? b.model->bmax.x : b.model->bmin.x, (c & 2) ? b.model->bmax.y : b.model->bmin.y,
                             (c & 4) ? b.model->bmax.z : b.model->bmin.z);
                glm::vec3 w = glm::vec3(xf[k] * glm::vec4(lc, 1));
                b.bmin = glm::min(b.bmin, w);
                b.bmax = glm::max(b.bmax, w);
            }
    }
    if (!b.vbo) glGenBuffers(1, &b.vbo);
    glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
    glBufferData(GL_ARRAY_BUFFER, data.size() * sizeof(float), data.data(), GL_STATIC_DRAW);
    b.count = (int)xf.size();
}

void submitBatch(RenderList& list, const Batch& b, float maxDistance, bool shadows) {
    if (!b.model || b.count <= 0 || b.model->lods.empty()) return;
    int lod = std::clamp(b.lod, 0, (int)b.model->lods.size() - 1);
    for (const ModelPart& p : b.model->lods[lod]) {
        InstanceBatch ib;
        ib.mesh = &p.mesh;
        ib.vbo = b.vbo;
        ib.count = b.count;
        ib.bmin = b.bmin;
        ib.bmax = b.bmax;
        ib.mat = b.model->mats[p.mat];
        ib.mat.castShadow = shadows;
        ib.maxDistance = maxDistance;
        list.batches.push_back(ib);
    }
}
}  // namespace models

namespace models {
std::vector<std::string> variants(const std::string& folder) {
    std::vector<std::string> out;
    std::error_code ec;
    std::filesystem::path dir = paths::asset("models/" + folder);
    if (std::filesystem::exists(dir / (folder + ".dcm"), ec)) return {folder};
    for (auto& e : std::filesystem::directory_iterator(dir, ec))
        if (e.path().extension() == ".dcm") out.push_back(folder + "/" + e.path().stem().string());
    std::sort(out.begin(), out.end());
    return out;
}
}  // namespace models
