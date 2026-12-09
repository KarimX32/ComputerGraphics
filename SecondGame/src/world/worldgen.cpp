#include "world/worldgen.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

#include "world/noise.h"

namespace world {

using glm::vec2;

const Rect kTown{-520.f, -1960.f, 920.f, -880.f};  // ~1.4 x 1.1 km: 12 x 9 blocks
const Rect kAirfield{1500.f, -1560.f, 3300.f, -1320.f};
const Rect kMarinaBasin{680.f, -330.f, 840.f, -150.f};
const vec2 kIslandCenter{2600.f, 4600.f};
// The island is compact (~1.6 km across) and dense; landmarks are laid out relative to its centre.
const vec2 kIslandPeak{2704.f, 4457.f};
const vec2 kSandbar{4160.f, 4880.f};
const vec2 kWaterfall{2483.f, 4405.f};
const vec2 kBeachRunwayA{2177.f, 3961.f};
const vec2 kBeachRunwayB{2493.f, 3841.f};
const vec2 kCrashSite{2216.f, 3924.f};
const float kTownHeight = 6.f;
const float kAirfieldHeight = 7.f;

static float smoothstep(float e0, float e1, float x) {
    float t = std::clamp((x - e0) / (e1 - e0), 0.f, 1.f);
    return t * t * (3 - 2 * t);
}
static float mixf(float a, float b, float t) { return a + (b - a) * t; }

static float segDist(vec2 p, vec2 a, vec2 b, float* t = nullptr) {
    vec2 ab = b - a;
    float k = std::clamp(glm::dot(p - a, ab) / glm::dot(ab, ab), 0.f, 1.f);
    if (t) *t = k;
    return glm::length(p - (a + ab * k));
}

// Distance outside a rectangle (0 inside).
static float rectOutside(const Rect& r, float x, float z) {
    float dx = std::max({r.x0 - x, 0.f, x - r.x1});
    float dz = std::max({r.z0 - z, 0.f, z - r.z1});
    return std::sqrt(dx * dx + dz * dz);
}

static float rawHeight(float x, float z);  // terrain before roads are cut in

// South side of the ring: a beachfront boulevard ~95 m inland, swinging past the marina car park.
float boulevardZ(float x) {
    float z = coastZ(x) - 95.f;
    float m = smoothstep(560.f, 380.f, std::abs(x - 730.f));  // marina: join the parking strip
    return mixf(z, -385.f, m);
}

// Smooth road through control points: Catmull-Rom every ~30 m, heights follow the raw terrain
// (smoothed + grade-limited) so the road cuts and fills like a real highway.
static void addPath(std::vector<RoadSeg>& out, std::vector<vec2> c, float width, bool loop, float hStart = -1e9f, float hEnd = -1e9f) {
    if (loop) {
        c.insert(c.begin(), c.back());
        c.push_back(c[1]);
        c.push_back(c[2]);
    } else {
        c.insert(c.begin(), c.front() * 2.f - c[1]);
        c.push_back(c.back() * 2.f - c[c.size() - 2]);
    }
    std::vector<vec2> p;
    for (size_t i = 1; i + 2 < c.size(); ++i) {
        float len = glm::length(c[i + 1] - c[i]);
        int n = std::max(1, (int)(len / 30.f));
        for (int k = 0; k < n; ++k) {
            float t = (float)k / n, t2 = t * t, t3 = t2 * t;
            p.push_back(0.5f * ((2.f * c[i]) + (-c[i - 1] + c[i + 1]) * t + (2.f * c[i - 1] - 5.f * c[i] + 4.f * c[i + 1] - c[i + 2]) * t2 +
                                (-c[i - 1] + 3.f * c[i] - 3.f * c[i + 1] + c[i + 2]) * t3));
        }
    }
    if (!loop) p.push_back(c[c.size() - 2]);
    else p.push_back(p.front());
    std::vector<float> h(p.size());
    for (size_t i = 0; i < p.size(); ++i) h[i] = std::max(2.4f, rawHeight(p[i].x, p[i].y));
    for (int it = 0; it < 6; ++it) {  // smooth
        std::vector<float> s = h;
        for (size_t i = 1; i + 1 < h.size(); ++i) s[i] = (h[i - 1] + 2.f * h[i] + h[i + 1]) * 0.25f;
        h = s;
    }
    if (hStart > -1e8f) h.front() = hStart;
    if (hEnd > -1e8f) h.back() = hEnd;
    for (int it = 0; it < 2; ++it) {  // grade limit ~9 %
        for (size_t i = 1; i < h.size(); ++i) h[i] = std::clamp(h[i], h[i - 1] - 2.7f, h[i - 1] + 2.7f);
        for (size_t i = h.size() - 1; i > 0; --i) h[i - 1] = std::clamp(h[i - 1], h[i] - 2.7f, h[i] + 2.7f);
    }
    if (hStart > -1e8f) h.front() = hStart;
    if (hEnd > -1e8f) h.back() = hEnd;
    for (size_t i = 0; i + 1 < p.size(); ++i) out.push_back({p[i], p[i + 1], h[i], h[i + 1], width});
}

const std::vector<RoadSeg>& roads() {
    static std::vector<RoadSeg> r = [] {
        std::vector<RoadSeg> v = {
            // marina parking strip along the coast
            {{560.f, -385.f}, {900.f, -385.f}, 3.2f, 3.2f, 14.f},
        };
        // town -> marina: winds down through the swells, past Seaside Gas (at z ~ -640)
        addPath(v, {{680.f, -880.f}, {700.f, -810.f}, {662.f, -720.f}, {650.f, -640.f}, {676.f, -545.f}, {712.f, -470.f}, {688.f, -400.f}, {680.f, -386.f}},
                12.f, false, kTownHeight, 3.2f);
        // town -> airfield highway (main street continues east), with a couple of bends
        addPath(v, {{920.f, -1480.f}, {1080.f, -1468.f}, {1250.f, -1530.f}, {1430.f, -1495.f}, {1600.f, -1480.f}}, 12.f, false, kTownHeight, kAirfieldHeight);
        // town -> forest hills (hunting grounds), joins the ring in the west
        addPath(v, {{-520.f, -1480.f}, {-1150.f, -1600.f}, {-1600.f, -1560.f}, {-1960.f, -1500.f}}, 9.f, false, kTownHeight);
        // the ring: beach boulevard (west -> east), airfield, farm, northern hills past the lake, forest, lighthouse
        std::vector<vec2> ring;
        for (float x = -1650.f; x <= 1450.f; x += 150.f) {
            if (x > 560.f && x < 900.f) continue;  // parking strip handles the marina
            ring.push_back({x, boulevardZ(x)});
        }
        for (vec2 q : {vec2(1650.f, -700.f), vec2(1420.f, -1150.f), vec2(1400.f, -1700.f), vec2(1950.f, -2050.f), vec2(2150.f, -2500.f),
                       vec2(1700.f, -2950.f), vec2(900.f, -3100.f), vec2(100.f, -2950.f), vec2(-600.f, -2280.f), vec2(-1250.f, -2450.f),
                       vec2(-1900.f, -2150.f), vec2(-1960.f, -1500.f), vec2(-1850.f, -950.f), vec2(-1700.f, -620.f)})
            ring.push_back(q);
        addPath(v, ring, 10.f, true);
        // town south edge -> boulevard: the city runs down to the beach
        for (float x : {-280.f, 200.f}) {
            float zb = boulevardZ(x), w = x < 0 ? 1.f : -1.f;
            addPath(v, {{x, -880.f}, {x + 18.f * w, -830.f}, {x + 55.f * w, (-880.f * 2.f + zb) / 3.f}, {x - 35.f * w, (-880.f + zb * 2.f) / 3.f}, {x, zb + 30.f}, {x, zb}},
                    12.f, false, kTownHeight);
        }
        // old coast road west, now meeting the boulevard
        addPath(v, {{-520.f, -880.f}, {-800.f, -760.f}, {-1050.f, boulevardZ(-1050.f)}}, 10.f, false, kTownHeight);
        return v;
    }();
    return r;
}

// Town street grid: lines every 120 m.
static constexpr float kBlock = 120.f;
static float townGridDistance(float x, float z) {
    if (!kTown.contains(x, z, 12.f)) return 1e9f;
    float gx = std::fmod(x - kTown.x0 + 1e5f * kBlock, kBlock);
    float gz = std::fmod(z - kTown.z0 + 1e5f * kBlock, kBlock);
    float dx = std::min(gx, kBlock - gx), dz = std::min(gz, kBlock - gz);
    // streets are finite segments: add the overshoot past the rect along the street direction
    float exX = std::max({kTown.x0 - x, 0.f, x - kTown.x1}), exZ = std::max({kTown.z0 - z, 0.f, z - kTown.z1});
    return std::min(std::sqrt(dx * dx + exZ * exZ), std::sqrt(dz * dz + exX * exX));
}

// Segments bucketed on a 64 m grid (each segment listed in every cell within 40 m of it).
static constexpr float kRoadCell = 64.f;
static int64_t roadKey(int cx, int cz) { return ((int64_t)cx << 32) ^ (uint32_t)cz; }
static const std::unordered_map<int64_t, std::vector<int>>& roadGrid() {
    static const std::unordered_map<int64_t, std::vector<int>> g = [] {
        std::unordered_map<int64_t, std::vector<int>> m;
        const auto& rs = roads();
        for (int i = 0; i < (int)rs.size(); ++i) {
            vec2 mn = glm::min(rs[i].a, rs[i].b) - vec2(40.f), mx = glm::max(rs[i].a, rs[i].b) + vec2(40.f);
            for (int cz = (int)std::floor(mn.y / kRoadCell); cz <= (int)std::floor(mx.y / kRoadCell); ++cz)
                for (int cx = (int)std::floor(mn.x / kRoadCell); cx <= (int)std::floor(mx.x / kRoadCell); ++cx) m[roadKey(cx, cz)].push_back(i);
        }
        return m;
    }();
    return g;
}

float roadDistance(float x, float z, float* roadHeight, float* roadWidth) {
    float best = townGridDistance(x, z), h = kTownHeight, w = 12.f;
    vec2 p{x, z};
    const auto& g = roadGrid();
    auto it = g.find(roadKey((int)std::floor(x / kRoadCell), (int)std::floor(z / kRoadCell)));
    if (it != g.end()) {
        const auto& rs = roads();
        for (int i : it->second) {
            const RoadSeg& s = rs[i];
            float t;
            float d = segDist(p, s.a, s.b, &t);
            if (d < best) {
                best = d;
                h = mixf(s.ha, s.hb, t);
                w = s.width;
            }
        }
    }
    if (roadHeight) *roadHeight = h;
    if (roadWidth) *roadWidth = w;
    return best;
}

float coastZ(float x) {
    float c = -300.f + 110.f * std::sin(x * 0.0011f) + 45.f * noise::fbm(x * 0.003f, 0.5f, 3, 2.f, 0.5f, 11);
    // straighten the coast around the marina
    float m = smoothstep(420.f, 160.f, std::abs(x - 760.f));
    return mixf(c, -200.f, m);
}

float islandLandness(float x, float z) {
    vec2 d = vec2(x, z) - kIslandCenter;
    float dist = glm::length(d);
    float th = std::atan2(d.y, d.x);
    float r = 810.f + 215.f * std::sin(3.f * th + 0.7f) + 110.f * std::sin(5.f * th + 2.1f) +
              75.f * noise::fbm(x * 0.0038f, z * 0.0038f, 3, 2.f, 0.5f, 21);
    float L = r - dist;
    // flat beach strip used as the take-off runway at the end of the game
    L = std::max(L, 75.f - segDist({x, z}, kBeachRunwayA, kBeachRunwayB));
    // sandbar
    L = std::max(L, 85.f - glm::length(vec2(x, z) - kSandbar));
    return L;
}

static float mainlandLandness(float x, float z) {
    float L = coastZ(x) - z;
    // dredged marina basin with steep quay walls
    float basinL = rectOutside(kMarinaBasin, x, z) * 8.f - 60.f;
    return std::min(L, basinL);
}

float landness(float x, float z) {
    float a = mainlandLandness(x, z), b = islandLandness(x, z);
    return std::max(a, b);
}

bool onIsland(float x, float z) { return glm::length(vec2(x, z) - kIslandCenter) < 2600.f; }

static float seabed(float off, float x, float z) {
    float depth = off * 0.06f + std::max(0.f, off - 60.f) * 0.14f;
    depth = std::min(depth, 70.f);
    // shallow lagoon shelf on the island's south side
    vec2 lag = kIslandCenter + vec2(97.f, 812.f);
    float lagoon = smoothstep(460.f, 165.f, glm::length(vec2(x, z) - lag));
    depth = mixf(depth, std::min(depth, 2.5f + off * 0.004f), lagoon);
    float reef = noise::ridged(x * 0.012f, z * 0.012f, 4, 5) * 3.f * smoothstep(3.f, 8.f, depth);
    float dunes = noise::fbm(x * 0.03f, z * 0.03f, 2, 2.f, 0.5f, 6) * 0.6f;
    return -depth + reef + dunes;
}

static float mainlandHeight(float x, float z, float L) {
    float base = 3.5f + 9.f * (noise::fbm(x * 0.0012f, z * 0.0012f, 4, 2.f, 0.5f, 1) * 0.5f + 0.5f);
    float forestW = smoothstep(-700.f, -1350.f, x) * smoothstep(-450.f, -900.f, z);
    float hills = 135.f * noise::ridged(x * 0.0009f, z * 0.0009f, 5, 2) * forestW;
    float north = 85.f * smoothstep(-2300.f, -3100.f, z) * (noise::fbm(x * 0.001f, z * 0.001f, 4, 2.f, 0.5f, 3) * 0.5f + 0.6f);
    // mountain wall behind the northern hills
    north += 210.f * smoothstep(-3250.f, -4300.f, z) * (0.35f + noise::ridged(x * 0.0011f, z * 0.0011f, 5, 9));
    // eastern farmland: long gentle swells
    north += 14.f * smoothstep(1300.f, 1900.f, x) * smoothstep(-1650.f, -2000.f, z) * std::sin(x * 0.004f + z * 0.002f);
    float h = base + hills + north;
    // coastal plain between the town and the beach: rolling swells so the roads climb and dip
    {
        float plain = smoothstep(-950.f, -650.f, x) * (1.f - smoothstep(1200.f, 1450.f, x)) * smoothstep(-1150.f, -950.f, z) *
                      smoothstep(160.f, 330.f, L);
        h += plain * (7.f + 9.f * noise::fbm(x * 0.0032f, z * 0.0032f, 3, 2.f, 0.5f, 41));
    }
    // flatten the town and the airfield
    h = mixf(h, kTownHeight, 1.f - smoothstep(0.f, 90.f, rectOutside(kTown, x, z)));
    h = mixf(h, kAirfieldHeight, 1.f - smoothstep(0.f, 110.f, rectOutside(kAirfield, x, z)));
    // beach + dunes near the coast
    float dunes = 0.8f * (noise::fbm(x * 0.02f, z * 0.02f, 3, 2.f, 0.5f, 4) * 0.5f + 0.5f) * smoothstep(20.f, 60.f, L);
    float hb = std::min(L * 0.035f, 2.6f) + dunes;
    h = mixf(hb, std::max(h, 2.6f), smoothstep(70.f, 280.f, L));
    // Silver Lake: an inland lake in the northern hills (the sea plane fills it)
    {
        float d = glm::length(vec2(x, z) - vec2(-600.f, -2620.f)) + 40.f * noise::fbm(x * 0.006f, z * 0.006f, 2, 2.f, 0.5f, 31);
        h = mixf(h, std::max(h * 0.25f, 3.f), 1.f - smoothstep(260.f, 420.f, d));  // lower the basin
        h = mixf(h, -6.f + d * 0.012f, 1.f - smoothstep(170.f, 250.f, d));
    }
    // marina parking pad
    h = mixf(h, 3.2f, 1.f - smoothstep(0.f, 25.f, rectOutside(Rect{540.f, -420.f, 920.f, -345.f}, x, z)));
    return h;
}

static float islandHeightBase(float x, float z, float L) {
    float hills = 8.f + 34.f * (noise::fbm(x * 0.0046f, z * 0.0046f, 5, 2.f, 0.5f, 7) * 0.5f + 0.5f);
    float dp = glm::length(vec2(x, z) - kIslandPeak);
    float peak = 190.f * std::exp(-(dp / 340.f) * (dp / 340.f)) * (0.7f + 0.3f * noise::ridged(x * 0.006f, z * 0.006f, 4, 8));
    float hin = hills + peak;
    float hb = std::min(L * 0.04f, 2.0f);
    float h = mixf(hb, std::max(hin, 2.f), smoothstep(35.f, 200.f, L));
    // waterfall pool: a bowl at the foot of the falls
    vec2 pool = kWaterfall + vec2(-40.f, 70.f);
    float pd = glm::length(vec2(x, z) - pool);
    h -= 6.f * smoothstep(30.f, 8.f, pd);
    // runway beach: flat strip
    float rd = segDist({x, z}, kBeachRunwayA, kBeachRunwayB);
    h = mixf(h, 1.5f, 1.f - smoothstep(25.f, 60.f, rd));
    return h;
}

// Caves: axis-aligned rock chambers dug into hillsides (structures.cpp builds walls + roof);
// the terrain inside the footprint is cut flat to the floor.
const std::vector<CaveSite>& caves() {
    static const std::vector<CaveSite> c = [] {
        std::vector<CaveSite> v;
        auto add = [&](const char* name, vec2 mouth) {
            vec2 up = kIslandPeak - mouth;  // dig towards the summit
            vec2 f = std::abs(up.x) > std::abs(up.y) ? vec2(up.x > 0 ? 1.f : -1.f, 0.f) : vec2(0.f, up.y > 0 ? 1.f : -1.f);
            float fy = islandHeightBase(mouth.x, mouth.y, islandLandness(mouth.x, mouth.y));
            v.push_back({name, mouth, f, fy});
        };
        add("cave_1", kIslandPeak + vec2(-130.f, 65.f));
        add("cave_2", kIslandPeak + vec2(100.f, 130.f));
        add("waterfall_cave", kWaterfall + vec2(-40.f, 40.f));
        return v;
    }();
    return c;
}

static float islandHeight(float x, float z, float L) {
    float h = islandHeightBase(x, z, L);
    for (const CaveSite& c : caves()) {
        vec2 d = vec2(x, z) - c.mouth, side(-c.fwd.y, c.fwd.x);
        float u = glm::dot(d, c.fwd), v = std::abs(glm::dot(d, side));
        // chamber footprint u in [-3, 24], |v| < 7: flat floor; soft 3 m rim
        float out = std::max({-3.f - u, u - 24.f, v - 7.f, 0.f});
        if (out < 3.f) h = mixf(c.floorY - 0.05f, h, smoothstep(0.f, 3.f, out));
    }
    return h;
}

static float rawHeight(float x, float z) {
    if (std::abs(x) > kWorldHalf || std::abs(z) > kWorldHalf) return -120.f;
    float Lm = mainlandLandness(x, z), Li = islandLandness(x, z);
    float L = std::max(Lm, Li);
    if (L < 0) return seabed(-L, x, z);
    if (Li > Lm) return islandHeight(x, z, Li);
    return mainlandHeight(x, z, Lm);
}

struct Pad {
    Rect r;
    float y, blend;
};
std::vector<Pad> g_pads;
void addPad(const Rect& r, float y, float blend) { g_pads.push_back({r, y, blend}); }

float height(float x, float z) {
    if (std::abs(x) > kWorldHalf || std::abs(z) > kWorldHalf) return -120.f;
    float h = rawHeight(x, z);
    for (const Pad& p : g_pads) {
        float d = rectOutside(p.r, x, z);
        if (d < p.blend) h = mixf(h, p.y, 1.f - smoothstep(0.f, p.blend, d));
    }
    // roads: blend terrain to the road surface (cuts through hills, embankments over dips)
    float rh, rw;
    float rd = roadDistance(x, z, &rh, &rw);
    if (rd < rw + 20.f && landness(x, z) > 0) h = mixf(h, rh - 0.12f, 1.f - smoothstep(rw * 0.5f + 1.f, rw * 0.5f + 20.f, rd));
    // concrete boat ramp into the marina basin
    if (x > 686.f && x < 710.f && z > -352.f && z < -290.f) {
        float t = std::clamp((z + 350.f) / 50.f, 0.f, 1.f);
        float ramp = mixf(3.2f, -2.6f, t);
        float edge = 1.f - smoothstep(9.f, 12.f, std::abs(x - 698.f));
        h = mixf(h, ramp, edge);
    }
    return h;
}

glm::vec3 normal(float x, float z, float e) {
    float hl = height(x - e, z), hr = height(x + e, z), hd = height(x, z - e), hu = height(x, z + e);
    return glm::normalize(glm::vec3(hl - hr, 2 * e, hd - hu));
}

glm::vec4 biome(float x, float z, float h) {
    float Lm = mainlandLandness(x, z), Li = islandLandness(x, z);
    float L = std::max(Lm, Li);
    if (L < 0) return {1, 0, 0, 0};
    float sand = 1.f - smoothstep(55.f, 120.f, L);
    float jungle = 0, lawn = 0, rock = 0;
    if (Li > Lm) {
        jungle = smoothstep(60.f, 160.f, Li) * (1.f - smoothstep(140.f, 185.f, h));
        rock = smoothstep(115.f, 165.f, h);
        float rd = segDist({x, z}, kBeachRunwayA, kBeachRunwayB);
        sand = std::max(sand, 1.f - smoothstep(30.f, 70.f, rd));
    } else {
        float forestW = smoothstep(-650.f, -1200.f, x) * smoothstep(-450.f, -900.f, z);
        jungle = forestW;
        lawn = 1.f - smoothstep(0.f, 60.f, rectOutside(kTown, x, z));
        lawn = std::max(lawn, 1.f - smoothstep(0.f, 80.f, rectOutside(kAirfield, x, z)));
    }
    return {sand, jungle, lawn, rock};
}

std::string regionName(float x, float z) {
    if (onIsland(x, z)) return landness(x, z) > 0 ? "Unknown Island" : "Open Sea";
    if (kTown.contains(x, z)) return "Port Calder";
    if (kAirfield.contains(x, z, 200.f)) return "Calder Airfield";
    if (kMarinaBasin.contains(x, z, 250.f)) return "Calder Marina";
    float L = landness(x, z);
    if (L < 0) return L < -400.f ? "Open Sea" : "Calder Bay";
    if (glm::length(vec2(x, z) - vec2(-600.f, -2620.f)) < 450.f) return "Silver Lake";
    if (z < -3250.f) return "Northern Range";
    if (x > 1300.f && z < -1650.f) return "Calder Farms";
    if (std::abs(z - boulevardZ(x)) < 40.f && x > -700.f && x < 1400.f) return "Beach Boulevard";
    if (L < 150.f) return "Calder Beach";
    if (x < -700.f) return "Pinecrest Woods";
    return "Calder Hills";
}

}  // namespace world

// ---- shared contract (base implementation; the world redesign replaces it) ----
#include <map>
#include "core/log.h"
namespace world {
const std::vector<RoadPath>& roadPaths() {
    static std::vector<RoadPath> out = [] {
        std::vector<RoadPath> v;
        for (const RoadSeg& s : roads())
            v.push_back({{glm::vec3(s.a.x, s.ha, s.a.y), glm::vec3(s.b.x, s.hb, s.b.y)}, s.width, 0, false});
        for (float x = kTown.x0; x <= kTown.x1 + 1; x += kBlock)
            v.push_back({{glm::vec3(x, kTownHeight, kTown.z0), glm::vec3(x, kTownHeight, kTown.z1)}, 12.f, 1, false});
        for (float z = kTown.z0; z <= kTown.z1 + 1; z += kBlock)
            v.push_back({{glm::vec3(kTown.x0, kTownHeight, z), glm::vec3(kTown.x1, kTownHeight, z)}, 12.f, 1, false});
        return v;
    }();
    return out;
}
static const std::map<std::string, glm::vec2>& poiTable() {
    static std::map<std::string, glm::vec2> t = {
        {"town_center", kTown.center()}, {"beach", {300.f, -230.f}}, {"marina", kMarinaBasin.center()},
        {"boat_ramp", {698.f, -352.f}}, {"airfield", kAirfield.center()}, {"lighthouse", {-1400.f, -500.f}},
        {"lake", {-600.f, -2600.f}}, {"hunting_grounds", {-1300.f, -1300.f}}, {"farm", {2000.f, -2200.f}},
        {"gas_station_1", {960.f, -1500.f}}, {"gas_station_2", {-560.f, -1500.f}},
        {"island_beach", kCrashSite}, {"crash_site", kCrashSite}, {"waterfall", kWaterfall},
        {"waterfall_cave", kWaterfall + vec2(0, 20)}, {"cave_1", kIslandPeak + vec2(-130, 65)},
        {"cave_2", kIslandPeak + vec2(100, 130)}, {"jungle", {2372.f, 4112.f}}, {"peak", kIslandPeak},
        {"lagoon", kIslandCenter + vec2(97, 900)}, {"wreck", kSandbar + vec2(-300, 200)}, {"sandbar", kSandbar},
        {"pool", kWaterfall + vec2(0, 60)}};
    return t;
}
glm::vec3 poi(const std::string& name) {
    auto it = poiTable().find(name);
    vec2 p = it != poiTable().end() ? it->second : kTown.center();
    if (it == poiTable().end()) logWarn("Unknown poi %s", name.c_str());
    return {p.x, std::max(height(p.x, p.y), kSeaLevel), p.y};
}
std::vector<std::string> poiNames() {
    std::vector<std::string> n;
    for (auto& [k, v] : poiTable()) n.push_back(k);
    return n;
}
}  // namespace world
