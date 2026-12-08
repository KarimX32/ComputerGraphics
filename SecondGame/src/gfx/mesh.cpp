#include "gfx/mesh.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_inverse.hpp>

Mesh::~Mesh() { release(); }
Mesh::Mesh(Mesh&& o) noexcept { *this = std::move(o); }
Mesh& Mesh::operator=(Mesh&& o) noexcept {
    if (this != &o) {
        release();
        vao_ = o.vao_;
        vbo_ = o.vbo_;
        ibo_ = o.ibo_;
        count_ = o.count_;
        bmin = o.bmin;
        bmax = o.bmax;
        o.vao_ = o.vbo_ = o.ibo_ = 0;
        o.count_ = 0;
    }
    return *this;
}

void Mesh::release() {
    if (vao_) glDeleteVertexArrays(1, &vao_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (ibo_) glDeleteBuffers(1, &ibo_);
    vao_ = vbo_ = ibo_ = 0;
    count_ = 0;
}

void Mesh::upload(VertexKind kind, const void* verts, size_t vertBytes, size_t vertCount, const uint32_t* idx,
                  size_t idxCount) {
    release();
    glGenVertexArrays(1, &vao_);
    glBindVertexArray(vao_);
    glGenBuffers(1, &vbo_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vertBytes, verts, GL_STATIC_DRAW);
    glGenBuffers(1, &ibo_);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ibo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)(idxCount * 4), idx, GL_STATIC_DRAW);
    count_ = (int)idxCount;
    GLsizei stride = (GLsizei)(vertBytes / std::max<size_t>(vertCount, 1));
    auto attr = [&](int loc, int n, size_t off) {
        glEnableVertexAttribArray(loc);
        glVertexAttribPointer(loc, n, GL_FLOAT, GL_FALSE, stride, (void*)off);
    };
    attr(0, 3, 0);
    attr(1, 3, 12);
    attr(2, 2, 24);
    attr(3, 4, 32);  // tangent (Standard/Skinned) or colour+layer (World) or splat (Terrain)
    if (kind == VertexKind::Skinned) {
        glEnableVertexAttribArray(4);
        glVertexAttribIPointer(4, 4, GL_UNSIGNED_BYTE, stride, (void*)48);
        attr(5, 4, 52);
    }
    glBindVertexArray(0);
    // bounds
    bmin = glm::vec3(1e30f);
    bmax = glm::vec3(-1e30f);
    const uint8_t* p = (const uint8_t*)verts;
    for (size_t k = 0; k < vertCount; ++k) {
        glm::vec3 v = *(const glm::vec3*)(p + k * stride);
        bmin = glm::min(bmin, v);
        bmax = glm::max(bmax, v);
    }
}

void Mesh::attachInstanceBuffer(GLuint buffer, int strideBytes, bool withExtra) const {
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    for (int c = 0; c < 4; ++c) {
        glEnableVertexAttribArray(8 + c);
        glVertexAttribPointer(8 + c, 4, GL_FLOAT, GL_FALSE, strideBytes, (void*)(size_t)(c * 16));
        glVertexAttribDivisor(8 + c, 1);
    }
    if (withExtra) {
        glEnableVertexAttribArray(12);
        glVertexAttribPointer(12, 4, GL_FLOAT, GL_FALSE, strideBytes, (void*)64);
        glVertexAttribDivisor(12, 1);
    }
    glBindVertexArray(0);
}

void Mesh::draw() const {
    if (!vao_) return;
    glBindVertexArray(vao_);
    glDrawElements(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr);
}

void Mesh::drawInstanced(int n) const {
    if (!vao_ || n <= 0) return;
    glBindVertexArray(vao_);
    glDrawElementsInstanced(GL_TRIANGLES, count_, GL_UNSIGNED_INT, nullptr, n);
}

// ---------------------------------------------------------------------------------------------

void MeshData::append(const MeshData& o, const glm::mat4& m) {
    uint32_t base = (uint32_t)v.size();
    glm::mat3 nm = glm::inverseTranspose(glm::mat3(m));
    for (const Vertex& s : o.v) {
        Vertex d = s;
        d.pos = glm::vec3(m * glm::vec4(s.pos, 1));
        d.nrm = glm::normalize(nm * s.nrm);
        d.tan = glm::vec4(glm::normalize(glm::mat3(m) * glm::vec3(s.tan)), s.tan.w);
        v.push_back(d);
    }
    for (uint32_t k : o.i) i.push_back(base + k);
}

void MeshData::computeNormals() {
    for (auto& x : v) x.nrm = glm::vec3(0);
    for (size_t k = 0; k + 2 < i.size(); k += 3) {
        Vertex &a = v[i[k]], &b = v[i[k + 1]], &c = v[i[k + 2]];
        glm::vec3 n = glm::cross(b.pos - a.pos, c.pos - a.pos);
        a.nrm += n;
        b.nrm += n;
        c.nrm += n;
    }
    for (auto& x : v) x.nrm = glm::length(x.nrm) > 1e-8f ? glm::normalize(x.nrm) : glm::vec3(0, 1, 0);
}

void MeshData::computeTangents() {
    std::vector<glm::vec3> t(v.size(), glm::vec3(0)), b(v.size(), glm::vec3(0));
    for (size_t k = 0; k + 2 < i.size(); k += 3) {
        uint32_t i0 = i[k], i1 = i[k + 1], i2 = i[k + 2];
        glm::vec3 e1 = v[i1].pos - v[i0].pos, e2 = v[i2].pos - v[i0].pos;
        glm::vec2 d1 = v[i1].uv - v[i0].uv, d2 = v[i2].uv - v[i0].uv;
        float r = d1.x * d2.y - d2.x * d1.y;
        if (std::abs(r) < 1e-12f) continue;
        r = 1.0f / r;
        glm::vec3 tt = (e1 * d2.y - e2 * d1.y) * r, bb = (e2 * d1.x - e1 * d2.x) * r;
        for (uint32_t q : {i0, i1, i2}) {
            t[q] += tt;
            b[q] += bb;
        }
    }
    for (size_t k = 0; k < v.size(); ++k) {
        glm::vec3 n = v[k].nrm;
        glm::vec3 tt = t[k] - n * glm::dot(n, t[k]);
        if (glm::length(tt) < 1e-8f) {
            tt = std::abs(n.y) < 0.99f ? glm::cross(glm::vec3(0, 1, 0), n) : glm::vec3(1, 0, 0);
        }
        tt = glm::normalize(tt);
        float w = glm::dot(glm::cross(n, tt), b[k]) < 0 ? -1.f : 1.f;
        v[k].tan = glm::vec4(tt, w);
    }
}

Mesh MeshData::upload() {
    Mesh m;
    m.upload(VertexKind::Standard, v.data(), v.size() * sizeof(Vertex), v.size(), i.data(), i.size());
    return m;
}

void WorldMeshData::add(const MeshData& src, const glm::mat4& m, const glm::vec3& tint, int mat, float uvScale) {
    uint32_t base = (uint32_t)v.size();
    glm::mat3 nm = glm::inverseTranspose(glm::mat3(m));
    for (const Vertex& s : src.v) {
        WorldVertex d;
        d.pos = glm::vec3(m * glm::vec4(s.pos, 1));
        d.nrm = glm::normalize(nm * s.nrm);
        d.uv = s.uv * uvScale;
        d.color = glm::vec4(tint, (float)mat);
        v.push_back(d);
    }
    for (uint32_t k : src.i) i.push_back(base + k);
}

Mesh WorldMeshData::upload() {
    Mesh m;
    m.upload(VertexKind::World, v.data(), v.size() * sizeof(WorldVertex), v.size(), i.data(), i.size());
    return m;
}

// ---------------------------------------------------------------------------------------------
namespace meshgen {
using glm::vec2;
using glm::vec3;

static void quad(MeshData& m, vec3 a, vec3 b, vec3 c, vec3 d, vec3 n, vec2 uvScale) {
    uint32_t base = (uint32_t)m.v.size();
    vec3 tan = glm::normalize(b - a);
    m.v.push_back({a, n, {0, 0}, {tan, 1}});
    m.v.push_back({b, n, {uvScale.x, 0}, {tan, 1}});
    m.v.push_back({c, n, {uvScale.x, uvScale.y}, {tan, 1}});
    m.v.push_back({d, n, {0, uvScale.y}, {tan, 1}});
    m.i.insert(m.i.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
}

MeshData box(vec3 h) {
    MeshData m;
    vec3 p[8] = {{-h.x, -h.y, -h.z}, {h.x, -h.y, -h.z}, {h.x, h.y, -h.z}, {-h.x, h.y, -h.z},
                 {-h.x, -h.y, h.z},  {h.x, -h.y, h.z},  {h.x, h.y, h.z},  {-h.x, h.y, h.z}};
    float X = 2 * h.x, Y = 2 * h.y, Z = 2 * h.z;
    quad(m, p[4], p[5], p[6], p[7], {0, 0, 1}, {X, Y});   // +Z
    quad(m, p[1], p[0], p[3], p[2], {0, 0, -1}, {X, Y});  // -Z
    quad(m, p[5], p[1], p[2], p[6], {1, 0, 0}, {Z, Y});   // +X
    quad(m, p[0], p[4], p[7], p[3], {-1, 0, 0}, {Z, Y});  // -X
    quad(m, p[7], p[6], p[2], p[3], {0, 1, 0}, {X, Z});   // +Y
    quad(m, p[0], p[1], p[5], p[4], {0, -1, 0}, {X, Z});  // -Y
    return m;
}

MeshData plane(float sx, float sz, int nx, int nz) {
    MeshData m;
    for (int z = 0; z <= nz; ++z)
        for (int x = 0; x <= nx; ++x) {
            float u = (float)x / nx, w = (float)z / nz;
            m.v.push_back({{(u - 0.5f) * sx, 0, (w - 0.5f) * sz}, {0, 1, 0}, {u * sx, w * sz}, {1, 0, 0, 1}});
        }
    for (int z = 0; z < nz; ++z)
        for (int x = 0; x < nx; ++x) {
            uint32_t a = z * (nx + 1) + x, b = a + 1, c = a + nx + 1, d = c + 1;
            m.i.insert(m.i.end(), {a, c, b, b, c, d});
        }
    return m;
}

MeshData lathe(const std::vector<vec2>& prof, int seg) {
    MeshData m;
    int n = (int)prof.size();
    float vacc = 0;
    std::vector<float> vcoord(n, 0);
    for (int k = 1; k < n; ++k) vcoord[k] = vcoord[k - 1] + glm::length(prof[k] - prof[k - 1]);
    for (int s = 0; s <= seg; ++s) {
        float a = (float)s / seg * glm::two_pi<float>();
        float ca = std::cos(a), sa = std::sin(a);
        for (int k = 0; k < n; ++k) {
            vec2 d = k + 1 < n ? prof[k + 1] - prof[k] : prof[k] - prof[k - 1];
            vec2 pn = glm::normalize(vec2(d.y, -d.x));  // outward normal in profile space
            vec3 nrm = glm::normalize(vec3(pn.x * ca, pn.y, pn.x * sa));
            m.v.push_back({{prof[k].x * ca, prof[k].y, prof[k].x * sa},
                           nrm,
                           {(float)s / seg * glm::two_pi<float>() * std::max(prof[k].x, 0.2f), vcoord[k]},
                           {-sa, 0, ca, 1}});
        }
    }
    (void)vacc;
    for (int s = 0; s < seg; ++s)
        for (int k = 0; k + 1 < n; ++k) {
            uint32_t a = s * n + k, b = (s + 1) * n + k;
            m.i.insert(m.i.end(), {a, a + 1, b, b, a + 1, b + 1});
        }
    return m;
}

MeshData cylinder(float r, float h, int seg, bool caps, float rTop) {
    if (rTop < 0) rTop = r;
    MeshData m = lathe({{r, 0}, {rTop, h}}, seg);
    if (caps) {
        for (int c = 0; c < 2; ++c) {
            float y = c ? h : 0, rr = c ? rTop : r;
            vec3 n = c ? vec3(0, 1, 0) : vec3(0, -1, 0);
            uint32_t center = (uint32_t)m.v.size();
            m.v.push_back({{0, y, 0}, n, {0, 0}, {1, 0, 0, 1}});
            for (int s = 0; s <= seg; ++s) {
                float a = (float)s / seg * glm::two_pi<float>();
                m.v.push_back({{rr * std::cos(a), y, rr * std::sin(a)}, n, {rr * std::cos(a), rr * std::sin(a)}, {1, 0, 0, 1}});
            }
            for (int s = 0; s < seg; ++s) {
                uint32_t a = center + 1 + s, b = a + 1;
                if (c)
                    m.i.insert(m.i.end(), {center, b, a});
                else
                    m.i.insert(m.i.end(), {center, a, b});
            }
        }
    }
    return m;
}

MeshData cone(float r, float h, int seg) { return cylinder(r, h, seg, true, 0.001f); }

MeshData sphere(float r, int seg, int rings) {
    std::vector<vec2> prof;
    for (int k = 0; k <= rings; ++k) {
        float a = -glm::half_pi<float>() + glm::pi<float>() * k / rings;
        prof.push_back({r * std::cos(a) + 1e-4f, r * std::sin(a)});
    }
    MeshData m = lathe(prof, seg);
    for (auto& v : m.v) v.nrm = glm::normalize(v.pos);
    return m;
}

MeshData capsule(float r, float h, int seg) {
    std::vector<vec2> prof;
    int q = 6;
    for (int k = 0; k <= q; ++k) {
        float a = -glm::half_pi<float>() + glm::half_pi<float>() * k / q;
        prof.push_back({r * std::cos(a) + 1e-4f, r + r * std::sin(a)});
    }
    for (int k = 0; k <= q; ++k) {
        float a = glm::half_pi<float>() * k / q;
        prof.push_back({r * std::cos(a) + 1e-4f, h - r + r * std::sin(a)});
    }
    return lathe(prof, seg);
}

MeshData torus(float R, float r, int seg, int side) {
    std::vector<vec2> prof;
    for (int k = 0; k <= side; ++k) {
        float a = glm::two_pi<float>() * k / side;
        prof.push_back({R + r * std::cos(a), r * std::sin(a)});
    }
    return lathe(prof, seg);
}

MeshData fullscreenQuad() {
    MeshData m;
    m.v = {{{-1, -1, 0}, {0, 0, 1}, {0, 0}, {1, 0, 0, 1}},
           {{1, -1, 0}, {0, 0, 1}, {1, 0}, {1, 0, 0, 1}},
           {{1, 1, 0}, {0, 0, 1}, {1, 1}, {1, 0, 0, 1}},
           {{-1, 1, 0}, {0, 0, 1}, {0, 1}, {1, 0, 0, 1}}};
    m.i = {0, 1, 2, 0, 2, 3};
    return m;
}

MeshData gableRoof(float w, float d, float h, float o) {
    MeshData m;
    float x0 = -w / 2 - o, x1 = w / 2 + o, z0 = -d / 2 - o, z1 = d / 2 + o;
    vec3 ridgeA{x0, h, 0}, ridgeB{x1, h, 0};
    float slope = std::sqrt((d / 2 + o) * (d / 2 + o) + h * h);
    vec3 nf = glm::normalize(vec3(0, d / 2 + o, h)), nb = glm::normalize(vec3(0, d / 2 + o, -h));
    quad(m, {x0, 0, z1}, {x1, 0, z1}, ridgeB, ridgeA, nf, {x1 - x0, slope});
    quad(m, {x1, 0, z0}, {x0, 0, z0}, ridgeA, ridgeB, nb, {x1 - x0, slope});
    // gable ends
    for (int s = 0; s < 2; ++s) {
        float x = s ? w / 2 : -w / 2;
        vec3 n = s ? vec3(1, 0, 0) : vec3(-1, 0, 0);
        uint32_t b = (uint32_t)m.v.size();
        m.v.push_back({{x, 0, -d / 2}, n, {0, 0}, {0, 0, 1, 1}});
        m.v.push_back({{x, 0, d / 2}, n, {d, 0}, {0, 0, 1, 1}});
        m.v.push_back({{x, h * (d / 2) / (d / 2 + o), 0}, n, {d / 2, h}, {0, 0, 1, 1}});
        if (s)
            m.i.insert(m.i.end(), {b, b + 2, b + 1});
        else
            m.i.insert(m.i.end(), {b, b + 1, b + 2});
    }
    return m;
}

}  // namespace meshgen
