#pragma once
#include <glm/glm.hpp>
#include <string>
#include <vector>

// The whole world is one deterministic height function plus lists of landmarks.
// Coordinates are metres, +Y up, north = -Z. The hometown mainland lies north (z < ~-300);
// the survival island is ~6 km south-east across open sea.
namespace world {

constexpr float kWorldHalf = 6144.f;  // terrain covers [-kWorldHalf, kWorldHalf]^2
constexpr float kSeaLevel = 0.f;

// ---- landmarks ----
struct Rect {
    float x0, z0, x1, z1;
    bool contains(float x, float z, float pad = 0) const {
        return x > x0 - pad && x < x1 + pad && z > z0 - pad && z < z1 + pad;
    }
    glm::vec2 center() const { return {(x0 + x1) * 0.5f, (z0 + z1) * 0.5f}; }
};

struct RoadSeg {
    glm::vec2 a, b;
    float ha, hb;   // road surface height at a and b
    float width;
};

extern const Rect kTown;         // street grid
extern const Rect kAirfield;     // runway + apron
extern const Rect kMarinaBasin;  // dredged harbour basin
extern const glm::vec2 kIslandCenter;
extern const glm::vec2 kIslandPeak;
extern const glm::vec2 kSandbar;
extern const glm::vec2 kWaterfall;   // top of the falls on the island
extern const glm::vec2 kCrashSite;   // where the plane ends up
extern const glm::vec2 kBeachRunwayA, kBeachRunwayB;  // flat beach strip for the island take-off
extern const float kTownHeight;
extern const float kAirfieldHeight;

const std::vector<RoadSeg>& roads();

// ---- queries ----
struct CaveSite {
    const char* name;
    glm::vec2 mouth, fwd;  // entrance centre; axis-aligned direction into the hill
    float floorY;
};
const std::vector<CaveSite>& caves();
float boulevardZ(float x);             // beachfront boulevard (south side of the ring road)
float coastZ(float x);                 // mainland coastline (land is z < coastZ)
float landness(float x, float z);      // signed: > 0 land (≈ metres inland), < 0 sea (≈ metres offshore)
float islandLandness(float x, float z);
float height(float x, float z);
// Levels the terrain to `y` inside the rectangle, blending back over `blend` metres (building lots).
// Call during start-up only (before detailed terrain chunks are generated).
void addPad(const Rect& r, float y, float blend);        // terrain / seabed height
glm::vec3 normal(float x, float z, float eps = 1.0f);
// Per-vertex biome weights for terrain shading: x sand, y jungle/forest floor, z lawn/dirt (town), w volcanic rock.
glm::vec4 biome(float x, float z, float h);
bool onIsland(float x, float z);
std::string regionName(float x, float z);
// Distance from (x,z) to the nearest road centreline, and that road's surface height there.
float roadDistance(float x, float z, float* roadHeight = nullptr, float* roadWidth = nullptr);

}  // namespace world

// ---- shared contract (used by vehicles/traffic, story, minimap, survival) ----
namespace world {
// Drivable road centrelines as polylines (pts.y = road surface height). kind: 0 highway/ring road,
// 1 town street, 2 dirt track. loop = the last point connects back to the first.
struct RoadPath {
    std::vector<glm::vec3> pts;
    float width = 10.f;
    int kind = 1;
    bool loop = false;
};
const std::vector<RoadPath>& roadPaths();
// Named points of interest (ground position). Unknown names log a warning and return the town centre.
// Mainland: "town_center","beach","marina","boat_ramp","airfield","lighthouse","lake","hunting_grounds",
// "farm","gas_station_1","gas_station_2". Island: "island_beach","crash_site","waterfall","waterfall_cave",
// "cave_1","cave_2","jungle","peak","lagoon","wreck","sandbar","pool".
glm::vec3 poi(const std::string& name);
std::vector<std::string> poiNames();
}  // namespace world
