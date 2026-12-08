#pragma once
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

#include "gfx/mesh.h"
#include "render/renderer.h"

// Everything man-made in the world: town houses, shops, the player's house (with a walkable
// interior and garage), gas stations, police station, marina piers + boat ramp, airfield,
// street/traffic lights. Built once at start-up into merged per-cell meshes (one draw call
// per cell per material class) plus axis-aligned box colliders.
namespace structures {

enum class BType { House, PlayerHouse, Shop, Gas, Police, Hangar, Tower, Office, Shack };

enum class ShopKind {
    None,
    Grocery,
    DiveShop,
    BaitTackle,
    GunShop,
    PawnShop,
    FishMarket,
    Restaurant,
    Aquarium,
    GasStation,
    PlaneDealer,
    FlightSchool,
    Police,
    Hardware
};

// A display surface inside a walk-in shop: game code lays items along a -> b (world space).
enum class RowType { Shelf, Table, Hang, Ice, Case, Floor, Rack, Outdoor };
struct DisplayRow {
    glm::vec3 a, b;
    glm::vec2 face;  // world xz direction toward the aisle / viewer
    RowType type;
};

struct Building {
    glm::vec2 min, max;   // footprint
    float baseY = 0, height = 6;
    BType type = BType::House;
    ShopKind shop = ShopKind::None;
    std::string name;
    glm::vec3 door;       // world position in front of the door (interaction point)
    glm::vec2 facing;     // outward direction of the door
    // walk-in shops: a lit interior with a counter, a shopkeeper and displays
    bool walkIn = false;
    glm::vec3 counter{0};  // stand here (inside) to shop
    glm::vec3 keeper{0};   // shopkeeper spot behind the counter
    std::string keeperName, keeperAvatar;
    float w = 0, d = 0;    // interior frame size: w along x, d inward from the front wall
    glm::vec3 front{0};    // front wall centre at floor level
    std::vector<DisplayRow> rows;
    // local frame: u along +x, v inward from the front wall, h up from the floor
    glm::vec3 local(float u, float v, float h) const { return front + glm::vec3(u, h, -facing.y * v); }
    glm::vec2 localDir(float du, float dv) const { return glm::vec2(du, -facing.y * dv); }
};

struct Box {
    glm::vec3 min, max;
};

struct Lamp {
    glm::vec3 pos;
    glm::vec3 color;
    float radius;
    bool street;  // only on at night
};

struct TrafficLight {
    glm::vec3 pos;
    int axis;  // 0: controls traffic moving along X, 1: along Z
};

void init();
const std::vector<Building>& buildings();
const Building* shopAt(const glm::vec3& p, float radius);
const Building* findShop(ShopKind k);
bool blocked(float x, float z, float pad);  // inside a building/lot structure footprint
// Colliders overlapping an AABB (for character/vehicle collision).
void collidersNear(const glm::vec3& mn, const glm::vec3& mx, std::vector<Box>& out);
// Highest walkable collider top below `p.y + step` at (x,z) (piers, floors, ramps); -1e9 if none.
float floorHeight(float x, float z, float yRef);
// Interior volumes (darken sky ambient inside).
const std::vector<Box>& interiors();
// Named anchors: "bed", "fridge", "stove", "garage_door", "locker", "workbench", "truck_spawn",
// "boat_ramp", "boat_trailer_drop", "plane_spawn", "runway_start", "hangar", ...
glm::vec3 anchor(const std::string& name);
float anchorYaw(const std::string& name);
const std::vector<TrafficLight>& trafficLights();
const std::vector<Lamp>& lamps();

void submit(RenderList& list, const glm::vec3& cam, float night);
void setGarageDoorOpen(float t);  // 0 closed .. 1 open (animated by the game)

}  // namespace structures
