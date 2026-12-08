#include "world/terrain.h"

#include <algorithm>
#include <cmath>

#include "core/jobs.h"
#include "core/log.h"
#include "world/worldgen.h"

void Terrain::generate(int level, int ix, int iz, MeshData& out, glm::vec3& mn, glm::vec3& mx) const {
    const int N = kGrid;
    float size = kRootSize / float(1 << level);
    float x0 = -kRootSize * 0.5f + ix * size, z0 = -kRootSize * 0.5f + iz * size;
    float step = size / N;
    // heights with a 1-cell border for normals
    const int W = N + 3;
    std::vector<float> H(W * W);
    for (int z = 0; z < W; ++z)
        for (int x = 0; x < W; ++x) H[z * W + x] = world::height(x0 + (x - 1) * step, z0 + (z - 1) * step);
    auto h = [&](int x, int z) { return H[(z + 1) * W + (x + 1)]; };

    out.v.reserve((N + 1) * (N + 1) + 4 * (N + 1));
    mn = glm::vec3(x0, 1e9f, z0);
    mx = glm::vec3(x0 + size, -1e9f, z0 + size);
    for (int z = 0; z <= N; ++z)
        for (int x = 0; x <= N; ++x) {
            float wx = x0 + x * step, wz = z0 + z * step, wy = h(x, z);
            glm::vec3 n = glm::normalize(glm::vec3(h(x - 1, z) - h(x + 1, z), 2 * step, h(x, z - 1) - h(x, z + 1)));
            glm::vec4 b = world::biome(wx, wz, wy);
            out.v.push_back({{wx, wy, wz}, n, {wx, wz}, b});
            mn.y = std::min(mn.y, wy);
            mx.y = std::max(mx.y, wy);
        }
    for (int z = 0; z < N; ++z)
        for (int x = 0; x < N; ++x) {
            uint32_t a = z * (N + 1) + x, b = a + 1, c = a + N + 1, d = c + 1;
            out.i.insert(out.i.end(), {a, c, b, b, c, d});
        }
    // skirts: drop each edge vertex downwards
    float skirt = std::max(1.5f, size * 0.02f);
    auto addSkirt = [&](auto idxOf, bool flip) {
        uint32_t base = (uint32_t)out.v.size();
        for (int k = 0; k <= N; ++k) {
            Vertex v = out.v[idxOf(k)];
            v.pos.y -= skirt;
            out.v.push_back(v);
        }
        for (int k = 0; k < N; ++k) {
            uint32_t t0 = idxOf(k), t1 = idxOf(k + 1), b0 = base + k, b1 = base + k + 1;
            if (flip)
                out.i.insert(out.i.end(), {t0, t1, b0, t1, b1, b0});
            else
                out.i.insert(out.i.end(), {t0, b0, t1, t1, b0, b1});
        }
    };
    addSkirt([&](int k) { return (uint32_t)k; }, false);                       // z = 0 edge
    addSkirt([&](int k) { return (uint32_t)(N * (N + 1) + k); }, true);        // z = N edge
    addSkirt([&](int k) { return (uint32_t)(k * (N + 1)); }, true);            // x = 0 edge
    addSkirt([&](int k) { return (uint32_t)(k * (N + 1) + N); }, false);       // x = N edge
    mn.y -= skirt;
}

Terrain::Node* Terrain::get(int level, int ix, int iz, bool request) {
    uint64_t k = key(level, ix, iz);
    auto it = nodes_.find(k);
    if (it != nodes_.end()) {
        it->second->lastUsed = frame_;
        return it->second->ready ? it->second.get() : nullptr;
    }
    if (!request || inflight_ > 48) return nullptr;
    auto node = std::make_unique<Node>();
    node->level = level;
    node->lastUsed = frame_;
    Node* raw = node.get();
    nodes_[k] = std::move(node);
    ++inflight_;
    jobs().push([this, raw, level, ix, iz] {
        auto data = std::make_shared<MeshData>();
        glm::vec3 mn, mx;
        generate(level, ix, iz, *data, mn, mx);
        jobs().postMain([this, raw, data, mn, mx] {
            raw->mesh.upload(VertexKind::Terrain, data->v.data(), data->v.size() * sizeof(Vertex), data->v.size(),
                             data->i.data(), data->i.size());
            raw->bmin = mn;
            raw->bmax = mx;
            raw->ready = true;
            --inflight_;
        });
    });
    return nullptr;
}

void Terrain::init() {
    // Synchronously build levels 0..2 so there is always something to draw.
    for (int level = 0; level <= 2; ++level) {
        int n = 1 << level;
        for (int iz = 0; iz < n; ++iz)
            for (int ix = 0; ix < n; ++ix) {
                auto node = std::make_unique<Node>();
                MeshData d;
                generate(level, ix, iz, d, node->bmin, node->bmax);
                node->mesh.upload(VertexKind::Terrain, d.v.data(), d.v.size() * sizeof(Vertex), d.v.size(), d.i.data(),
                                  d.i.size());
                node->level = level;
                node->ready = true;
                nodes_[key(level, ix, iz)] = std::move(node);
            }
    }
    logInfo("Terrain: base levels ready (%d nodes)", (int)nodes_.size());
}

void Terrain::select(int level, int ix, int iz, const glm::vec3& cam) {
    Node* self = get(level, ix, iz, true);
    float size = kRootSize / float(1 << level);
    float x0 = -kRootSize * 0.5f + ix * size, z0 = -kRootSize * 0.5f + iz * size;
    float dx = std::max({x0 - cam.x, 0.f, cam.x - (x0 + size)});
    float dz = std::max({z0 - cam.z, 0.f, cam.z - (z0 + size)});
    float dy = self ? std::max({self->bmin.y - cam.y, 0.f, cam.y - self->bmax.y}) : 0.f;
    float dist = std::sqrt(dx * dx + dy * dy + dz * dz);
    bool wantSplit = level < kMaxLevel && dist < size * lodSplit;
    if (wantSplit) {
        Node* c[4];
        bool all = true;
        for (int k = 0; k < 4; ++k) {
            c[k] = get(level + 1, ix * 2 + (k & 1), iz * 2 + (k >> 1), true);
            all = all && c[k];
        }
        if (all || !self) {
            for (int k = 0; k < 4; ++k) select(level + 1, ix * 2 + (k & 1), iz * 2 + (k >> 1), cam);
            return;
        }
    }
    if (self) selected_.push_back(self);
}

void Terrain::update(const glm::vec3& camPos, uint64_t frame) {
    frame_ = frame;
    selected_.clear();
    select(0, 0, 0, camPos);
    // Evict nodes unused for a while once the cache grows large.
    if (nodes_.size() > 2500 && frame % 120 == 0) {
        for (auto it = nodes_.begin(); it != nodes_.end();) {
            Node* n = it->second.get();
            if (n->ready && n->level > 2 && frame - n->lastUsed > 600)
                it = nodes_.erase(it);
            else
                ++it;
        }
    }
}

void Terrain::draw(const Frustum& fr, bool) const {
    for (const Node* n : selected_)
        if (fr.aabb(n->bmin, n->bmax)) n->mesh.draw();
}
