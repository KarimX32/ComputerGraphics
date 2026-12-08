#include "world/vegetation.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <glm/gtc/matrix_transform.hpp>
#include <map>
#include <mutex>

#include "core/jobs.h"
#include "core/log.h"
#include "gfx/model.h"
#include "gfx/proctex.h"
#include "world/noise.h"
#include "world/worldgen.h"
#include "world/structures.h"

using glm::vec2;
using glm::vec3;
using glm::vec4;

namespace {

// Ribbon along a curve: centre points + side vectors + widths. UV u runs along, v across.
void ribbon(MeshData& m, const std::vector<vec3>& c, const std::vector<vec3>& side, const std::vector<float>& w,
            const vec3& normalBias) {
    uint32_t base = (uint32_t)m.v.size();
    int n = (int)c.size();
    for (int i = 0; i < n; ++i) {
        float u = (float)i / (n - 1);
        vec3 along = i + 1 < n ? c[i + 1] - c[i] : c[i] - c[i - 1];
        vec3 nrm = glm::normalize(glm::cross(side[i], along));
        if (nrm.y < 0) nrm = -nrm;
        nrm = glm::normalize(nrm + normalBias);
        m.v.push_back({c[i] - side[i] * w[i] * 0.5f, nrm, {u, 0.f}, {glm::normalize(along), 1}});
        m.v.push_back({c[i] + side[i] * w[i] * 0.5f, nrm, {u, 1.f}, {glm::normalize(along), 1}});
    }
    for (int i = 0; i + 1 < n; ++i) {
        uint32_t a = base + i * 2;
        m.i.insert(m.i.end(), {a, a + 1, a + 2, a + 1, a + 3, a + 2});
    }
}

// Tube along a path (trunks, branches).
void tube(MeshData& m, const std::vector<vec3>& c, const std::vector<float>& r, int sides, float barkScale) {
    uint32_t base = (uint32_t)m.v.size();
    int n = (int)c.size();
    float vacc = 0;
    for (int i = 0; i < n; ++i) {
        vec3 t = glm::normalize(i + 1 < n ? c[i + 1] - c[i] : c[i] - c[i - 1]);
        vec3 a = std::abs(t.y) < 0.95f ? glm::normalize(glm::cross(t, vec3(0, 1, 0))) : vec3(1, 0, 0);
        vec3 b = glm::cross(a, t);
        if (i > 0) vacc += glm::length(c[i] - c[i - 1]);
        for (int s = 0; s <= sides; ++s) {
            float ang = (float)s / sides * 6.2831853f;
            vec3 d = a * std::cos(ang) + b * std::sin(ang);
            m.v.push_back({c[i] + d * r[i], d, {(float)s / sides * 6.2831853f * r[i] * barkScale, vacc * barkScale}, {t, 1}});
        }
    }
    for (int i = 0; i + 1 < n; ++i)
        for (int s = 0; s < sides; ++s) {
            uint32_t a = base + i * (sides + 1) + s, b = a + sides + 1;
            m.i.insert(m.i.end(), {a, b, a + 1, a + 1, b, b + 1});
        }
}

// Crossed leaf cards around a centre, normals pointing outward from the canopy centre.
void cluster(MeshData& m, const vec3& c, float size, const vec3& canopyCenter, noise::Rng& r) {
    for (int k = 0; k < 3; ++k) {
        float ang = k * 1.047f + r.range(-0.2f, 0.2f);
        vec3 ax(std::cos(ang), r.range(-0.25f, 0.25f), std::sin(ang));
        ax = glm::normalize(ax);
        vec3 up(0, 1, 0);
        uint32_t base = (uint32_t)m.v.size();
        vec3 corners[4] = {c - ax * size - up * size * 0.7f, c + ax * size - up * size * 0.7f, c + ax * size + up * size * 0.7f,
                           c - ax * size + up * size * 0.7f};
        vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        for (int q = 0; q < 4; ++q) {
            vec3 n = glm::normalize(corners[q] - canopyCenter + vec3(0, 0.5f, 0));
            m.v.push_back({corners[q], n, uvs[q], {ax, 1}});
        }
        m.i.insert(m.i.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    // horizontal card
    uint32_t base = (uint32_t)m.v.size();
    float s = size * 0.9f;
    vec3 cs[4] = {c + vec3(-s, 0.1f, -s), c + vec3(s, 0.1f, -s), c + vec3(s, 0.1f, s), c + vec3(-s, 0.1f, s)};
    vec2 uvs[4] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    for (int q = 0; q < 4; ++q) m.v.push_back({cs[q], glm::normalize(cs[q] - canopyCenter + vec3(0, 1, 0)), uvs[q], {1, 0, 0, 1}});
    m.i.insert(m.i.end(), {base, base + 2, base + 1, base, base + 3, base + 2});
}

MeshData palmTrunk(MeshData& leaves) {
    MeshData m;
    std::vector<vec3> c;
    std::vector<float> r;
    const int N = 14;
    for (int i = 0; i <= N; ++i) {
        float t = (float)i / N;
        c.push_back({1.6f * t * t, t * 9.f, 0});
        r.push_back((0.24f - 0.09f * t) * (1.f + 0.06f * std::sin(t * 70.f)));
    }
    tube(m, c, r, 10, 1.f);
    vec3 top = c.back();
    // coconuts
    noise::Rng rr(3);
    for (int k = 0; k < 6; ++k) {
        MeshData s = meshgen::sphere(0.13f, 8, 6);
        float a = k * 1.05f;
        m.append(s, glm::translate(glm::mat4(1), top + vec3(std::cos(a) * 0.25f, -0.35f + rr.range(-0.1f, 0.1f), std::sin(a) * 0.25f)));
    }
    // fronds
    for (int k = 0; k < 15; ++k) {
        float az = k * 2.39996f;
        float elev = rr.range(0.15f, 0.75f);
        float L = rr.range(3.6f, 4.6f);
        vec3 dir(std::cos(az), 0, std::sin(az));
        vec3 side = glm::normalize(glm::cross(vec3(0, 1, 0), dir));
        std::vector<vec3> pts, sides;
        std::vector<float> ws;
        for (int i = 0; i <= 9; ++i) {
            float s = (float)i / 9;
            vec3 p = top + dir * (s * L) + vec3(0, std::sin(elev) * s * L - 1.6f * s * s * L * 0.45f, 0);
            pts.push_back(p);
            vec3 sd = glm::normalize(side + vec3(0, -0.25f * s, 0));
            sides.push_back(sd);
            ws.push_back(1.9f * (0.25f + 0.75f * std::sin(std::min(s * 1.3f, 1.f) * 3.1416f * 0.5f)) * (1.f - s * 0.35f));
        }
        ribbon(leaves, pts, sides, ws, vec3(0, 0.6f, 0));
    }
    return m;
}

MeshData broadleafTrunk(MeshData& leaves, float height, int seed, float canopy) {
    MeshData m;
    noise::Rng rr(seed);
    std::vector<vec3> c;
    std::vector<float> r;
    for (int i = 0; i <= 8; ++i) {
        float t = (float)i / 8;
        c.push_back({std::sin(t * 2.f) * 0.3f, t * height * 0.7f, std::cos(t * 1.7f) * 0.2f - 0.2f});
        r.push_back(0.45f * (1.f - t * 0.55f) + (i == 0 ? 0.25f : 0.f));
    }
    tube(m, c, r, 9, 1.f);
    vec3 crown = c.back() + vec3(0, height * 0.18f, 0);
    std::vector<vec3> ends;
    for (int b = 0; b < 5; ++b) {
        float az = b * 1.26f + rr.range(-0.3f, 0.3f);
        vec3 start = c[5 + b % 3];
        vec3 end = start + vec3(std::cos(az) * canopy * 0.8f, height * 0.22f, std::sin(az) * canopy * 0.8f);
        tube(m, {start, (start + end) * 0.5f + vec3(0, 0.4f, 0), end}, {0.18f, 0.12f, 0.06f}, 6, 1.f);
        ends.push_back(end);
    }
    ends.push_back(crown);
    for (auto& e : ends) {
        cluster(leaves, e + vec3(0, 0.6f, 0), canopy * 0.55f, crown, rr);
        cluster(leaves, e + vec3(rr.range(-1, 1), 1.4f, rr.range(-1, 1)), canopy * 0.42f, crown, rr);
    }
    return m;
}

MeshData pineTrunk(MeshData& leaves) {
    MeshData m;
    tube(m, {{0, 0, 0}, {0, 7, 0}, {0, 15, 0}}, {0.32f, 0.2f, 0.04f}, 8, 1.f);
    noise::Rng rr(11);
    for (int tier = 0; tier < 10; ++tier) {
        float y = 3.f + tier * 1.2f;
        float L = 3.6f * (1.f - tier / 11.f) + 0.4f;
        int nb = 7;
        for (int b = 0; b < nb; ++b) {
            float az = b * 6.2831f / nb + tier * 0.45f;
            vec3 dir(std::cos(az), 0, std::sin(az));
            vec3 side = glm::normalize(glm::cross(vec3(0, 1, 0), dir));
            std::vector<vec3> pts, sides;
            std::vector<float> ws;
            for (int i = 0; i <= 4; ++i) {
                float s = (float)i / 4;
                pts.push_back(vec3(0, y, 0) + dir * s * L + vec3(0, -0.5f * s * s * L * 0.5f + 0.25f * s, 0));
                sides.push_back(side);
                ws.push_back(1.3f * (1.f - s * 0.5f));
            }
            ribbon(leaves, pts, sides, ws, vec3(0, 0.5f, 0));
        }
    }
    return m;
}

MeshData bushMesh(float size, int cards) {
    MeshData m;
    noise::Rng rr(21);
    vec3 center(0, size * 0.4f, 0);
    for (int k = 0; k < cards; ++k) cluster(m, vec3(rr.range(-0.4f, 0.4f) * size, size * rr.range(0.35f, 0.6f), rr.range(-0.4f, 0.4f) * size), size * 0.55f, center, rr);
    return m;
}

MeshData fernMesh() {
    MeshData m;
    noise::Rng rr(13);
    for (int k = 0; k < 11; ++k) {
        float az = k * 0.5712f + rr.range(-0.1f, 0.1f);
        vec3 dir(std::cos(az), 0, std::sin(az));
        vec3 side = glm::normalize(glm::cross(vec3(0, 1, 0), dir));
        float L = rr.range(0.9f, 1.4f);
        std::vector<vec3> pts, sides;
        std::vector<float> ws;
        for (int i = 0; i <= 5; ++i) {
            float s = (float)i / 5;
            pts.push_back(dir * s * L + vec3(0, 0.7f * s * L - 0.75f * s * s * L, 0));
            sides.push_back(side);
            ws.push_back(0.55f);
        }
        ribbon(m, pts, sides, ws, vec3(0, 0.8f, 0));
    }
    return m;
}

MeshData grassMesh() {
    MeshData m;
    for (int k = 0; k < 3; ++k) {
        float a = k * 1.047f;
        vec3 ax(std::cos(a) * 0.5f, 0, std::sin(a) * 0.5f);
        uint32_t base = (uint32_t)m.v.size();
        vec3 n(0, 1, 0);
        m.v.push_back({-ax, n, {0, 0}, {1, 0, 0, 1}});
        m.v.push_back({ax, n, {1, 0}, {1, 0, 0, 1}});
        m.v.push_back({ax + vec3(0, 0.55f, 0), n, {1, 1}, {1, 0, 0, 1}});
        m.v.push_back({-ax + vec3(0, 0.55f, 0), n, {0, 1}, {1, 0, 0, 1}});
        m.i.insert(m.i.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
    }
    return m;
}

MeshData rockMesh(int seed) {
    MeshData m = meshgen::sphere(1.f, 14, 10);
    for (auto& v : m.v) {
        vec3 d = glm::normalize(v.pos);
        float n = noise::fbm(d.x * 2.f + seed, d.y * 2.f + d.z * 1.7f, 4, 2.f, 0.5f, seed);
        v.pos = d * (1.f + n * 0.45f) * vec3(1.2f, 0.7f, 1.f);
        v.uv = vec2(v.pos.x + v.pos.z, v.pos.y) * 1.2f;
    }
    m.computeNormals();
    m.computeTangents();
    return m;
}

}  // namespace

// ---------------------------------------------------------------------------------------------
void Vegetation::init() {
    frondTex_ = proctex::palmFrond();
    jungleTex_ = proctex::leafCluster({0.13f, 0.3f, 0.07f}, 3);
    oakTex_ = proctex::leafCluster({0.22f, 0.32f, 0.09f}, 9);
    bushTex_ = proctex::leafCluster({0.16f, 0.27f, 0.08f}, 15);
    pineTex_ = proctex::pineBranch();
    grassTex_ = proctex::grassBlades();
    fernTex_ = proctex::fern();

    auto barkMat = [] {
        Material m;
        m.layer = MAT_BARK;
        m.tint = vec4(0.85f, 0.8f, 0.75f, 1);
        m.wind = true;
        m.windAmount = 0.25f;
        return m;
    };
    auto leafMat = [](GLuint tex, float wind) {
        Material m;
        m.albedoTex = tex;
        m.alpha = true;
        m.flags = 1.f;
        m.rough = 0.65f;
        m.wind = true;
        m.windAmount = wind;
        m.twoSided = true;
        return m;
    };
    auto addSpecies = [&](Species s, MeshData trunk, MeshData leaves, Material tm, Material lm, float dist, float radius) {
        SpeciesDef& d = species_[s];
        if (!trunk.v.empty()) {
            trunk.computeTangents();
            d.parts.push_back({trunk.upload(), tm});
        }
        if (!leaves.v.empty()) {
            leaves.computeTangents();
            d.parts.push_back({leaves.upload(), lm});
        }
        d.drawDist = dist;
        d.radius = radius;
    };
    {
        MeshData leaves;
        MeshData trunk = palmTrunk(leaves);
        Material tm = barkMat();
        tm.tint = vec4(0.75f, 0.68f, 0.58f, 1);
        addSpecies(SP_PALM, std::move(trunk), std::move(leaves), tm, leafMat(frondTex_.id, 1.f), 1100.f, 0.25f);
    }
    {
        MeshData leaves;
        MeshData trunk = broadleafTrunk(leaves, 15.f, 5, 4.2f);
        addSpecies(SP_JUNGLE, std::move(trunk), std::move(leaves), barkMat(), leafMat(jungleTex_.id, 0.6f), 900.f, 0.5f);
    }
    {
        MeshData leaves;
        MeshData trunk = broadleafTrunk(leaves, 10.f, 8, 3.4f);
        addSpecies(SP_OAK, std::move(trunk), std::move(leaves), barkMat(), leafMat(oakTex_.id, 0.6f), 900.f, 0.45f);
    }
    {
        MeshData leaves;
        MeshData trunk = pineTrunk(leaves);
        addSpecies(SP_PINE, std::move(trunk), std::move(leaves), barkMat(), leafMat(pineTex_.id, 0.4f), 900.f, 0.3f);
    }
    {
        Material lm = leafMat(bushTex_.id, 0.8f);
        lm.castShadow = false;
        addSpecies(SP_BUSH, MeshData{}, bushMesh(1.4f, 5), Material{}, lm, 180.f, 0.f);
    }
    {
        Material lm = leafMat(fernTex_.id, 1.2f);
        lm.castShadow = false;
        addSpecies(SP_FERN, MeshData{}, fernMesh(), Material{}, lm, 90.f, 0.f);
    }
    {
        Material lm = leafMat(grassTex_.id, 2.0f);
        lm.castShadow = false;
        lm.flags = 1.f;
        addSpecies(SP_GRASS, MeshData{}, grassMesh(), Material{}, lm, 60.f, 0.f);
    }
    {
        Material rm;
        rm.layer = MAT_ROCK;
        rm.uvScale = 0.5f;
        rm.tint = vec4(0.9f, 0.88f, 0.85f, 1);
        addSpecies(SP_ROCK, rockMesh(3), MeshData{}, rm, Material{}, 500.f, 1.0f);
    }
    // ---- real scanned models (Poly Haven) replace the procedural species when they are present ----
    // Source names: "folder" (one model) or "folder:a,b,c" (split variants folder/folder_a, ...).
    struct Def {
        Species s;
        std::vector<const char*> names;
        float size;  // > 0: target height (trees) or max dimension (rocks); < 0: uniform multiplier
        float lod0, lod1, dist;
        bool imp, shadows, detail;
    };
    const Def defs[] = {
        {SP_PALM, {"palmr:1,4,7,16,19,23,30,coco"}, 9.5f, 16.f, 55.f, 1500.f, true, true, false},
        {SP_JUNGLE, {"island_tree_01", "island_tree_02"}, 12.f, 16.f, 55.f, 1500.f, true, true, false},
        {SP_OAK, {"tree_small_02", "jacaranda_tree", "island_tree_01", "island_tree_02"}, 10.f, 16.f, 55.f, 1500.f, true, true, false},
        {SP_PINE, {"fir_tree_c"}, -1.f, 16.f, 55.f, 1500.f, true, true, false},
        {SP_BUSH, {"shrub_02:a,b,c,d"}, -1.f, 20.f, 60.f, 170.f, false, true, false},
        {SP_FERN, {"fern_02:a,b,c,d", "periwinkle_plant:01,02,03,04,05,06", "celandine_01:a,c,d", "dandelion_01:a,b,c"}, -1.6f, 10.f, 35.f, 60.f,
         false, false, true},
        {SP_GRASS, {"grass_medium_01:large_a,large_b,large_c,mid_a,mid_b,tall_a,tall_b,tall_c", "grass_medium_02:c,d,e"}, -2.4f, 8.f, 40.f, 40.f,
         false, false, true},
        {SP_ROCK,
         {"boulder_01", "rock_07", "rock_09", "namaqualand_boulder_02", "rock_moss_set_01:rock01,rock02,rock03,rock04,rock05,rock06",
          "rock_moss_set_02:rock07,rock08,rock09,rock10"},
         1.8f, 40.f, 500.f, 500.f, false, true, false},
    };
    for (const Def& d : defs) {
        SpeciesDef& sd = species_[d.s];
        std::vector<std::string> names;
        for (const char* n : d.names) {
            std::string s = n;
            size_t c = s.find(':');
            if (c == std::string::npos) {
                names.push_back(s);
                continue;
            }
            std::string folder = s.substr(0, c), list = s.substr(c + 1);
            for (size_t p = 0; p <= list.size();) {
                size_t e = list.find(',', p);
                if (e == std::string::npos) e = list.size();
                names.push_back(folder + "/" + folder + "_" + list.substr(p, e - p));
                p = e + 1;
            }
        }
        for (const std::string& n : names) {
            const Model* m = models::get(n);
            if (!m || m->lods.empty()) continue;
            SpeciesDef::Variant v;
            v.model = m;
            vec3 ext = m->bmax - m->bmin;
            if (d.size < 0) v.norm = -d.size;
            else v.norm = d.s == SP_ROCK ? d.size / std::max({ext.x, ext.y, ext.z, 0.1f}) : d.size / std::max(ext.y, 0.1f);
            if (d.imp) v.imp = impostor::bake(*m, m->lodCount() - 1);
            sd.vars.push_back(v);
        }
        if (sd.vars.empty()) continue;
        sd.lod0 = d.lod0;
        sd.lod1 = d.lod1;
        sd.drawDist = d.dist;
        sd.impostors = d.imp;
        sd.shadows = d.shadows;
        sd.detail = d.detail;
        logInfo("Vegetation: species %d uses %d scanned model(s)", (int)d.s, (int)sd.vars.size());
    }
    // profiling aid: DC_VEGSKIP=list of species indices to hide (e.g. "56" hides ferns + grass)
    if (const char* skip = std::getenv("DC_VEGSKIP"))
        for (const char* p = skip; *p; ++p)
            if (*p >= '0' && *p < '0' + SP_COUNT) species_[*p - '0'].drawDist = 0.f;
    logInfo("Vegetation species ready");
}

glm::mat4 Vegetation::instanceMatrix(const TreeInstance& t) const {
    const SpeciesDef& sd = species_[t.species];
    float s = t.scale;
    if (!sd.vars.empty()) s *= sd.vars[std::clamp(t.variant, 0, (int)sd.vars.size() - 1)].norm;
    glm::mat4 m = glm::translate(glm::mat4(1), t.pos) * glm::rotate(glm::mat4(1), t.yaw, vec3(0, 1, 0)) * glm::scale(glm::mat4(1), vec3(s));
    if (t.species == SP_ROCK && sd.vars.empty()) m = glm::rotate(m, t.yaw * 3.f, vec3(1, 0, 0.3f));
    return m;
}

void Vegetation::generateCell(int cx, int cz, bool detail, std::vector<TreeInstance>& out) const {
    float x0 = cx * kCell, z0 = cz * kCell;
    noise::Rng rng((uint32_t)(cx * 7919 + cz * 104729 + (detail ? 911 : 17)));
    auto scatter = [&](float spacing, auto fn) {
        int n = (int)(kCell / spacing);
        for (int iz = 0; iz < n; ++iz)
            for (int ix = 0; ix < n; ++ix) {
                float x = x0 + (ix + rng.f()) * spacing, z = z0 + (iz + rng.f()) * spacing;
                fn(x, z);
            }
    };
    auto place = [&](float x, float z, int sp, float smin, float smax) {
        float h = world::height(x, z);
        TreeInstance t{{x, h - 0.1f, z}, rng.range(smin, smax), rng.range(0, 6.2831f), sp};
        int nv = (int)species_[sp].vars.size();
        if (nv > 0) t.variant = std::min(nv - 1, (int)(rng.f() * nv));
        if (sp == SP_ROCK && nv > 0) t.pos.y -= 0.3f * t.scale;  // sink scanned rocks into the ground
        out.push_back(t);
    };
    auto groundOK = [&](float x, float z, float minH, float minNy, float roadPad) -> bool {
        float h = world::height(x, z);
        if (h < minH) return false;
        if (world::normal(x, z, 1.5f).y < minNy) return false;
        float rw;
        if (world::roadDistance(x, z, nullptr, &rw) < rw * 0.5f + roadPad) return false;
        if (world::kAirfield.contains(x, z, 20.f)) return false;
        if (structures::blocked(x, z, 2.f)) return false;
        return true;
    };
    bool nearIsland = glm::length(vec2(x0, z0) - world::kIslandCenter) < 2800.f;

    auto grove = [&](float x, float z) {
        return std::clamp((noise::fbm(x * 0.0035f, z * 0.0035f, 3, 2.f, 0.5f, 77) + 0.05f) * 2.2f, 0.f, 1.f);
    };
    // trees
    if (!detail)
    scatter(9.f, [&](float x, float z) {
        float L = world::landness(x, z);
        if (L < 8.f) return;
        float h = world::height(x, z);
        vec4 b = world::biome(x, z, h);
        float r = rng.f();
        if (!groundOK(x, z, 1.2f, 0.78f, 5.f)) return;
        if (nearIsland) {
            float runway = glm::length(vec2(x, z) - (world::kBeachRunwayA + world::kBeachRunwayB) * 0.5f);
            if (runway < 300.f && std::abs(L) < 150.f) return;
            if (h > 160.f) return;
            if (b.y > 0.35f) {
                if (r < 0.42f) place(x, z, SP_JUNGLE, 0.7f, 1.25f);
                else if (r < 0.52f) place(x, z, SP_PALM, 0.9f, 1.3f);
            } else if (L < 320.f) {
                if (r < 0.28f) place(x, z, SP_PALM, 0.8f, 1.35f);
            } else if (r < 0.15f) place(x, z, SP_JUNGLE, 0.6f, 1.f);
        } else {
            if (world::kTown.contains(x, z, -10.f)) {
                if (r < 0.1f) place(x, z, SP_OAK, 0.65f, 1.1f);  // yard + street trees
                else if (r < 0.11f) place(x, z, SP_PINE, 0.55f, 0.85f);
                return;
            }
            // groves: clumped woodland with open meadows in between
            float gr = grove(x, z);
            if (b.y > 0.35f) {
                if (r < 0.14f) place(x, z, SP_PINE, 0.7f, 1.2f);
                else if (r < 0.5f) place(x, z, SP_OAK, 0.8f, 1.3f);
            } else if (L < 140.f) {
                if (r < 0.035f) place(x, z, SP_PALM, 0.8f, 1.2f);
            } else if (r < 0.03f + gr * 0.5f) {
                place(x, z, rng.f() < 0.85f ? SP_OAK : SP_PINE, 0.7f, 1.25f);
            }
        }
    });
    // bushes
    if (species_[SP_BUSH].detail == detail) scatter(4.5f, [&](float x, float z) {
        float L = world::landness(x, z);
        if (L < 40.f) return;
        float h = world::height(x, z);
        vec4 b = world::biome(x, z, h);
        if (b.x > 0.5f || !groundOK(x, z, 1.5f, 0.75f, 3.f)) return;
        float r = rng.f();
        if (world::kTown.contains(x, z, -5.f)) {
            if (r < 0.025f) place(x, z, SP_BUSH, 0.6f, 1.0f);  // garden shrubs
        } else if (b.y > 0.35f) {
            if (r < 0.22f) place(x, z, SP_BUSH, 0.7f, 1.4f);
        } else if (r < 0.015f + grove(x, z) * 0.12f) {
            place(x, z, SP_BUSH, 0.6f, 1.2f);
        }
    });
    // ferns + wild flowers
    if (species_[SP_FERN].detail == detail) scatter(detail ? 2.5f : 4.5f, [&](float x, float z) {
        float L = world::landness(x, z);
        if (L < 40.f) return;
        float h = world::height(x, z);
        vec4 b = world::biome(x, z, h);
        if (b.x > 0.4f || b.w > 0.4f) return;
        float r = rng.f();
        float p = world::kTown.contains(x, z, -5.f) ? 0.02f : b.y > 0.35f ? 0.4f : 0.05f + grove(x, z) * 0.15f;
        if (r > p || !groundOK(x, z, 1.5f, 0.75f, 1.5f)) return;
        place(x, z, SP_FERN, 0.7f, 1.4f);
    });
    // grass tufts (dense near the camera when scanned grass is used)
    if (species_[SP_GRASS].detail == detail) scatter(detail ? 1.25f : 2.2f, [&](float x, float z) {
        float L = world::landness(x, z);
        if (L < 45.f) return;
        float h = world::height(x, z);
        vec4 b = world::biome(x, z, h);
        if (b.x > 0.4f || b.w > 0.3f) return;
        float p = world::kTown.contains(x, z, -5.f) ? 0.1f : b.y > 0.35f ? 0.3f : 0.75f;
        if (rng.f() > p) return;
        if (!groundOK(x, z, 1.5f, 0.8f, 0.6f)) return;
        place(x, z, SP_GRASS, 0.7f, 1.3f);
    });
    if (detail) return;
    // rocks (land + seabed)
    scatter(22.f, [&](float x, float z) {
        float h = world::height(x, z);
        float r = rng.f();
        if (h < -2.f) {
            if (r < 0.18f && h > -40.f) place(x, z, SP_ROCK, 0.5f, 2.2f);
        } else if (h > 2.f && r < 0.06f && groundOK(x, z, 2.f, 0.6f, 3.f)) {
            place(x, z, SP_ROCK, 0.4f, 1.6f);
        }
    });
}

void Vegetation::uploadCell(Cell& c) {
    // one batch per (species, variant); procedural species have a single variant 0
    std::map<int, std::vector<const TreeInstance*>> groups;
    for (auto& t : c.trees) groups[t.species * 64 + (species_[t.species].vars.empty() ? 0 : t.variant)].push_back(&t);
    for (auto& [gk, list] : groups) {
        int s = gk / 64, v = gk % 64;
        const SpeciesDef& sd = species_[s];
        const Model* model = sd.vars.empty() ? nullptr : sd.vars[v].model;
        std::vector<float> data;
        data.reserve(list.size() * 20);
        Cell::Batch b;
        b.species = s;
        b.variant = v;
        b.kind = model ? (sd.impostors ? 2 : 1) : 0;
        b.bmin = vec3(1e9f);
        b.bmax = vec3(-1e9f);
        noise::Rng rr(gk * 31 + 7);
        for (const TreeInstance* tp : list) {
            const TreeInstance& t = *tp;
            glm::mat4 m = instanceMatrix(t);
            const float* f = &m[0][0];
            data.insert(data.end(), f, f + 16);
            float tint = model ? rr.range(0.9f, 1.1f) : rr.range(0.85f, 1.15f);
            data.insert(data.end(), {tint, tint * rr.range(0.95f, 1.05f), tint * rr.range(0.92f, 1.05f), rr.f()});
            vec3 lo, hi;
            if (model) {
                float sc = t.scale * sd.vars[v].norm;
                float r = std::max({std::abs(model->bmin.x), std::abs(model->bmax.x), std::abs(model->bmin.z), std::abs(model->bmax.z)}) * sc;
                lo = t.pos + vec3(-r, model->bmin.y * sc, -r);
                hi = t.pos + vec3(r, model->bmax.y * sc, r);
            } else {
                float ext = 16.f * t.scale;
                lo = t.pos - vec3(ext, 2.f, ext);
                hi = t.pos + vec3(ext, 20.f * t.scale, ext);
            }
            b.bmin = glm::min(b.bmin, lo);
            b.bmax = glm::max(b.bmax, hi);
        }
        b.count = (int)list.size();
        if (b.kind == 0) {
            glGenBuffers(1, &b.vbo);
            glBindBuffer(GL_ARRAY_BUFFER, b.vbo);
            glBufferData(GL_ARRAY_BUFFER, data.size() * 4, data.data(), GL_STATIC_DRAW);
        }
        if (b.kind != 0) b.inst = std::move(data);  // kept for per-instance LOD near the camera
        c.batches.push_back(std::move(b));
    }
    c.ready = true;
    ++version_[c.detail ? 1 : 0];
}

void Vegetation::update(const glm::vec3& cam) {
    stream(cells_, cam, 1500.f, false);
    stream(detail_, cam, 180.f, true);
}

void Vegetation::stream(std::unordered_map<int64_t, std::unique_ptr<Cell>>& cells, const glm::vec3& cam, float radius, bool detail) {
    int c0x = (int)std::floor((cam.x - radius) / kCell), c1x = (int)std::floor((cam.x + radius) / kCell);
    int c0z = (int)std::floor((cam.z - radius) / kCell), c1z = (int)std::floor((cam.z + radius) / kCell);
    int launched = 0;
    // nearest-first: sort candidate cells by distance
    std::vector<std::pair<float, int64_t>> want;
    for (int cz = c0z; cz <= c1z; ++cz)
        for (int cx = c0x; cx <= c1x; ++cx) {
            vec2 cc((cx + 0.5f) * kCell, (cz + 0.5f) * kCell);
            float d = glm::length(cc - vec2(cam.x, cam.z));
            if (d > radius) continue;
            int64_t k = key(cx, cz);
            if (cells.count(k)) continue;
            want.push_back({d, k});
        }
    std::sort(want.begin(), want.end());
    for (auto& w : want) {
        if (launched >= (detail ? 3 : 6) || jobs().pending() > 24) break;
        int cx = (int)(w.second >> 32), cz = (int)(int32_t)(w.second & 0xFFFFFFFF);
        auto cell = std::make_unique<Cell>();
        Cell* raw = cell.get();
        raw->pending = true;
        raw->detail = detail;
        cells[w.second] = std::move(cell);
        ++launched;
        jobs().push([this, raw, cx, cz, detail] {
            auto trees = std::make_shared<std::vector<TreeInstance>>();
            generateCell(cx, cz, detail, *trees);
            jobs().postMain([this, raw, trees] {
                raw->trees = std::move(*trees);
                // apply removals (chopped trees)
                for (auto& rp : removed_)
                    raw->trees.erase(std::remove_if(raw->trees.begin(), raw->trees.end(),
                                                    [&](const TreeInstance& t) { return glm::length(t.pos - rp) < 0.5f; }),
                                     raw->trees.end());
                uploadCell(*raw);
                raw->pending = false;
            });
        });
    }
    // drop far cells
    float keep = radius + (detail ? 60.f : 400.f);
    for (auto it = cells.begin(); it != cells.end();) {
        Cell* c = it->second.get();
        int cx = (int)(it->first >> 32), cz = (int)(int32_t)(it->first & 0xFFFFFFFF);
        vec2 cc((cx + 0.5f) * kCell, (cz + 0.5f) * kCell);
        if (!c->pending && glm::length(cc - vec2(cam.x, cam.z)) > keep) {
            for (auto& b : c->batches) glDeleteBuffers(1, &b.vbo);
            it = cells.erase(it);
            ++version_[detail ? 1 : 0];
        } else {
            ++it;
        }
    }
}

void Vegetation::submit(RenderList& list, const glm::vec3& cam) {
    instancesDrawn = 0;
    auto pushModel = [&](const Model* m, int lod, GLuint vbo, int count, vec3 bmin, vec3 bmax, float maxDist, bool shadows, vec2 band) {
        lod = std::clamp(lod, 0, m->lodCount() - 1);
        for (const ModelPart& p : m->lods[lod]) {
            InstanceBatch ib;
            ib.mesh = &p.mesh;
            ib.vbo = vbo;
            ib.count = count;
            ib.bmin = bmin;
            ib.bmax = bmax;
            ib.mat = m->mats[p.mat];
            ib.mat.castShadow = shadows && ib.mat.castShadow;
            if (ib.mat.wind) ib.mat.windAmount *= 0.5f;
            ib.maxDistance = maxDist;
            ib.band = band;
            list.batches.push_back(ib);
        }
    };
    auto pushImpostor = [&](const Impostor& imp, GLuint vbo, int count, vec3 bmin, vec3 bmax, float maxDist, vec2 band) {
        InstanceBatch ib;
        ib.mesh = &impostor::quad();
        ib.vbo = vbo;
        ib.count = count;
        ib.bmin = bmin;
        ib.bmax = bmax;
        ib.mat.albedoTex = imp.albedo;
        ib.mat.normalTex = imp.normal;
        ib.mat.alpha = true;
        ib.mat.twoSided = true;
        ib.mat.flags = 1.f;
        ib.maxDistance = maxDist;
        ib.impostor = true;
        ib.imp = imp.params;
        ib.impCenter = imp.center;
        ib.band = band;
        list.batches.push_back(ib);
    };
    auto boxDist = [&](vec3 lo, vec3 hi) { return glm::length(glm::max(glm::max(lo - cam, cam - hi), vec3(0))); };
    // Scanned-model instances live in a few global buckets per (layer, species, variant, LOD), rebuilt only when
    // the camera has moved a few metres or cells streamed in/out: a handful of instanced draws for the whole
    // landscape instead of one per cell, and no per-frame CPU work.
    for (int layer = 0; layer < 2; ++layer) {
        float moveThresh = layer ? 2.f : 6.f;
        if (version_[layer] == builtVersion_[layer] && glm::length(cam - builtAt_[layer]) < moveThresh) continue;
        builtVersion_[layer] = version_[layer];
        builtAt_[layer] = cam;
        for (auto& [key, d] : dyn_)
            if (key / (SP_COUNT * 64 * 4) == layer) {
                d.data.clear();
                d.bmin = vec3(1e9f);
                d.bmax = vec3(-1e9f);
            }
        for (auto& [k, c] : layer ? detail_ : cells_) {
            if (!c->ready) continue;
            for (auto& b : c->batches) {
                if (b.kind == 0) continue;
                const SpeciesDef& sd = species_[b.species];
                if (boxDist(b.bmin, b.bmax) > sd.drawDist) continue;
                const SpeciesDef::Variant& var = sd.vars[b.variant];
                const Model* m = var.model;
                bool hasImp = var.imp.valid();
                float rad = std::max({std::abs(m->bmin.x), std::abs(m->bmax.x), std::abs(m->bmin.z), std::abs(m->bmax.z)});
                for (int i = 0; i < b.count; ++i) {
                    const float* f = &b.inst[i * 20];
                    vec3 p(f[12], f[13], f[14]);
                    float dd = glm::length(p - cam);
                    if (dd > sd.drawDist) continue;
                    int lod = dd < sd.lod0 ? 0 : (dd < sd.lod1 || !hasImp) ? 1 : 2;
                    float sc = glm::length(vec3(f[0], f[1], f[2]));
                    Dyn& dy = dyn_[((layer * SP_COUNT + b.species) * 64 + b.variant) * 4 + lod];
                    dy.data.insert(dy.data.end(), f, f + 20);
                    dy.bmin = glm::min(dy.bmin, p + vec3(-rad * sc, m->bmin.y * sc, -rad * sc));
                    dy.bmax = glm::max(dy.bmax, p + vec3(rad * sc, m->bmax.y * sc, rad * sc));
                }
            }
        }
        for (auto& [key, d] : dyn_) {
            if (key / (SP_COUNT * 64 * 4) != layer) continue;
            d.count = (int)d.data.size() / 20;
            if (!d.count) continue;
            if (!d.vbo) glGenBuffers(1, &d.vbo);
            glBindBuffer(GL_ARRAY_BUFFER, d.vbo);
            glBufferData(GL_ARRAY_BUFFER, d.data.size() * 4, d.data.data(), GL_DYNAMIC_DRAW);
        }
    }
    for (auto& [key, d] : dyn_) {
        if (!d.count) continue;
        int lod = key % 4, v = (key / 4) % 64, s = (key / 256) % SP_COUNT;
        const SpeciesDef& sd = species_[s];
        const SpeciesDef::Variant& var = sd.vars[v];
        vec2 band = lod == 0 ? vec2(0.f, sd.lod0) : lod == 1 ? vec2(sd.lod0, var.imp.valid() ? sd.lod1 : sd.drawDist) : vec2(sd.lod1, sd.drawDist);
        if (lod == 2) pushImpostor(var.imp, d.vbo, d.count, d.bmin, d.bmax, sd.drawDist, band);
        else pushModel(var.model, lod, d.vbo, d.count, d.bmin, d.bmax, sd.drawDist, sd.shadows, band);
        instancesDrawn += d.count;
    }

    // procedural species (fallbacks, palms): static per-cell batches
    for (auto* layer : {&cells_, &detail_})
        for (auto& [k, c] : *layer) {
            if (!c->ready) continue;
            for (auto& b : c->batches) {
                if (b.kind != 0) continue;
                SpeciesDef& sd = species_[b.species];
                if (boxDist(b.bmin, b.bmax) > sd.drawDist) continue;
                for (auto& part : sd.parts) {
                    InstanceBatch ib;
                    ib.mesh = &part.mesh;
                    ib.vbo = b.vbo;
                    ib.count = b.count;
                    ib.bmin = b.bmin;
                    ib.bmax = b.bmax;
                    ib.mat = part.mat;
                    ib.maxDistance = sd.drawDist;
                    list.batches.push_back(ib);
                }
                instancesDrawn += b.count;
            }
        }
}

void Vegetation::query(const glm::vec2& p, float radius, std::vector<TreeInstance>& out) const {
    int cx = (int)std::floor(p.x / kCell), cz = (int)std::floor(p.y / kCell);
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx) {
            auto it = cells_.find(key(cx + dx, cz + dz));
            if (it == cells_.end() || !it->second->ready) continue;
            for (auto& t : it->second->trees)
                if (glm::length(vec2(t.pos.x, t.pos.z) - p) < radius) out.push_back(t);
        }
}

void Vegetation::remove(const glm::vec3& pos) {
    removed_.push_back(pos);
    int cx = (int)std::floor(pos.x / kCell), cz = (int)std::floor(pos.z / kCell);
    auto it = cells_.find(key(cx, cz));
    if (it == cells_.end() || !it->second->ready) return;
    Cell& c = *it->second;
    c.trees.erase(std::remove_if(c.trees.begin(), c.trees.end(), [&](const TreeInstance& t) { return glm::length(t.pos - pos) < 0.5f; }),
                  c.trees.end());
    for (auto& b : c.batches) glDeleteBuffers(1, &b.vbo);
    c.batches.clear();
    uploadCell(c);
}
