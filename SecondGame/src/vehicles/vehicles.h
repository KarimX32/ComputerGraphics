#pragma once
// Drivable vehicles: pickup truck (+ boat trailer), motorboat, Cessna-style plane, island raft.
// Arcade physics on the world heightfield / Gerstner ocean, chase camera, gauges.
#include <cmath>
#include <glm/glm.hpp>
#include <string>

#include "gfx/camera.h"
#include "render/renderer.h"

class Game;

namespace veh {
enum Kind { Truck = 0, Trailer, Boat, Plane, Raft, COUNT };

struct Vehicle {
    Kind kind = Truck;
    glm::vec3 pos{0};
    float yaw = 0, pitch = 0, roll = 0;  // yaw 0 faces -Z (same as the player)
    float speed = 0, vy = 0, throttle = 0, steer = 0;
    float fuel = 1.f;          // 0..1
    float damage = 0;          // 0..1
    float prop = 0, wheelRot = 0;
    float lean = 0, dive = 0;  // truck body roll in turns / pitch under throttle and braking (visual suspension)
    bool present = true;       // exists in the world
    bool hitched = false;      // trailer: towed by the truck
    bool onTrailer = false;    // boat: riding on the trailer
    bool airborne = false;
    bool engineFail = false;   // plane: story storm
    bool crashed = false;
    float stallWarn = 0;
    // truck gearbox: gear 0 = reverse, 1..6 forward; automatic unless the player switches to manual (G)
    int gear = 1;
    float rpm = 900.f, shiftT = 0;
    bool manual = false;
    glm::vec3 fwd() const { return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)}; }
    glm::vec3 flatFwd() const { return {-std::sin(yaw), 0, -std::cos(yaw)}; }
};

void init();
Vehicle& get(Kind k);
int driving();                      // kind being driven, -1 on foot
bool isDriving();
void enter(Game& g, Kind k);
void exit(Game& g);
// Pushes enter/hitch/launch interactions, drives the active vehicle (controls = input allowed).
void update(Game& g, float dt, bool controls);
// Overrides the camera while driving. Call after the player camera.
void camera(Camera& cam, float dt, bool controls);
void submit(RenderList& list, const glm::vec3& camPos, float night);
void drawHUD();
void place(Kind k, const glm::vec3& p, float yaw);
float altitude();  // plane: height above ground
// Pushes a walking capsule (radius r, vertical span lo..hi) out of every parked vehicle's body. True if it hit one.
bool pushOut(glm::vec3& pos, glm::vec3& vel, float r, float lo, float hi);
}  // namespace veh
