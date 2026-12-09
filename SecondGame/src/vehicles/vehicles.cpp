#include "core/audio.h"
#include "vehicles/vehicles.h"

#include <GLFW/glfw3.h>
#include <imgui.h>

#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <memory>
#include <vector>

#include "core/input.h"
#include "game/game.h"
#include "gfx/model.h"
#include "gfx/texture.h"
#include "ui/ui.h"
#include "world/ocean.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::mat4;
using glm::vec3;

namespace veh {
namespace {
constexpr float PI = 3.14159265f;

Vehicle g_v[COUNT];
int g_drive = -1;
std::unique_ptr<Mesh> g_mesh[COUNT], g_wheel, g_propMesh, g_rotor;
float g_camYaw = 0, g_camPitch = 0.18f, g_camIdle = 0;
vec3 g_camPos{0};
bool g_camInit = false;

// ---------------------------------------------------------------- procedural meshes
struct B {
    WorldMeshData w;
    void box(vec3 c, vec3 h, vec3 col, int mat = MAT_PLAIN, mat4 r = mat4(1)) { w.add(meshgen::box(h), glm::translate(mat4(1), c) * r, col, mat, 1.f); }
    void cylX(vec3 c, float r, float len, vec3 col, int mat = MAT_PLAIN, int seg = 16) {
        w.add(meshgen::cylinder(r, len, seg), glm::translate(mat4(1), c + vec3(-len * 0.5f, 0, 0)) * glm::rotate(mat4(1), -PI / 2, vec3(0, 0, 1)), col, mat, 1.f);
    }
    void cylZ(vec3 c, float r, float len, vec3 col, int mat = MAT_PLAIN, float rTop = -1, int seg = 16) {
        w.add(meshgen::cylinder(r, len, seg, true, rTop), glm::translate(mat4(1), c) * glm::rotate(mat4(1), -PI / 2, vec3(1, 0, 0)), col, mat, 1.f);
    }
    void sphere(vec3 c, vec3 r, vec3 col, int mat = MAT_PLAIN) { w.add(meshgen::sphere(1.f, 16, 12), glm::translate(mat4(1), c) * glm::scale(mat4(1), r), col, mat, 1.f); }
    std::unique_ptr<Mesh> up() { return std::make_unique<Mesh>(w.upload()); }
};
mat4 rx(float a) { return glm::rotate(mat4(1), a, vec3(1, 0, 0)); }
mat4 ry(float a) { return glm::rotate(mat4(1), a, vec3(0, 1, 0)); }

void buildMeshes() {
    const vec3 paint(0.55f, 0.08f, 0.06f), chrome(0.85f), glass(0.08f, 0.12f, 0.16f), black(0.04f), white(0.9f), grey(0.35f);
    {  // pickup truck, faces -Z, origin at ground centre. ~5.6 m long
        B b;
        b.box({0, 0.75f, 0}, {1.0f, 0.32f, 2.8f}, paint, MAT_PLAIN);                   // lower body
        b.box({0, 1.12f, -1.95f}, {0.98f, 0.1f, 0.85f}, paint);                         // hood
        b.box({0, 1.45f, -0.45f}, {0.96f, 0.42f, 0.75f}, paint);                        // cab
        b.box({0, 1.5f, -1.2f}, {0.9f, 0.32f, 0.04f}, glass, MAT_PLAIN, rx(-0.45f));    // windscreen
        b.box({0, 1.5f, 0.31f}, {0.85f, 0.25f, 0.02f}, glass);                          // rear window
        for (int s = -1; s <= 1; s += 2) b.box({s * 0.97f, 1.52f, -0.45f}, {0.02f, 0.25f, 0.6f}, glass);
        b.box({0, 1.12f, 1.65f}, {0.98f, 0.06f, 1.15f}, vec3(0.12f), MAT_RUST);         // bed floor
        for (int s = -1; s <= 1; s += 2) b.box({s * 0.95f, 1.3f, 1.65f}, {0.05f, 0.22f, 1.15f}, paint);
        b.box({0, 1.3f, 2.78f}, {0.98f, 0.22f, 0.04f}, paint);                          // tailgate
        b.box({0, 0.62f, -2.82f}, {1.02f, 0.14f, 0.08f}, chrome, MAT_PLAIN);            // bumpers
        b.box({0, 0.62f, 2.85f}, {1.02f, 0.12f, 0.08f}, chrome);
        b.box({0, 0.95f, -2.8f}, {0.7f, 0.2f, 0.03f}, vec3(0.15f));                     // grille
        for (int s = -1; s <= 1; s += 2) {
            b.box({s * 0.78f, 0.98f, -2.82f}, {0.14f, 0.08f, 0.02f}, vec3(1.f, 1.f, 0.9f));  // headlights
            b.box({s * 0.85f, 1.05f, 2.83f}, {0.08f, 0.12f, 0.02f}, vec3(0.9f, 0.05f, 0.03f));  // tail lights
            b.box({s * 1.03f, 1.6f, -1.05f}, {0.08f, 0.06f, 0.1f}, black);              // mirrors
        }
        b.box({0, 0.48f, 2.95f}, {0.05f, 0.05f, 0.18f}, chrome);  // hitch
        g_mesh[Truck] = b.up();
    }
    {  // wheel (cylinder along X), radius 0.42
        B b;
        b.cylX({0, 0, 0}, 0.42f, 0.32f, vec3(0.05f), MAT_PLAIN, 20);
        b.cylX({0, 0, 0}, 0.25f, 0.34f, vec3(0.7f), MAT_PLAIN, 12);
        g_wheel = b.up();
    }
    {  // boat trailer
        B b;
        for (int s = -1; s <= 1; s += 2) b.box({s * 0.7f, 0.55f, 0.3f}, {0.06f, 0.06f, 3.0f}, grey, MAT_RUST);
        b.box({0, 0.55f, -2.9f}, {0.06f, 0.06f, 0.9f}, grey, MAT_RUST);  // tongue (front = -Z)
        for (int k = 0; k < 4; ++k) b.box({0, 0.6f, -1.5f + k * 1.4f}, {0.75f, 0.04f, 0.05f}, grey, MAT_RUST);
        for (int s = -1; s <= 1; s += 2) b.box({s * 0.9f, 0.72f, 0.8f}, {0.25f, 0.04f, 0.5f}, black);  // fenders
        b.box({0, 0.75f, -2.4f}, {0.05f, 0.25f, 0.05f}, grey);  // winch post
        g_mesh[Trailer] = b.up();
    }
    {  // motorboat (~5.5 m), origin at waterline
        B b;
        vec3 hull(0.93f), stripe(0.1f, 0.3f, 0.6f);
        b.box({0, 0.2f, 0.4f}, {1.05f, 0.45f, 2.2f}, hull);                            // hull
        b.box({0, 0.25f, -2.3f}, {0.75f, 0.4f, 0.75f}, hull, MAT_PLAIN, ry(PI / 4) * glm::scale(mat4(1), vec3(1, 1, 1)));  // bow wedge
        b.box({0, 0.12f, 0.4f}, {1.07f, 0.06f, 2.2f}, stripe);
        b.box({0, -0.2f, 0.2f}, {0.6f, 0.12f, 2.2f}, hull * 0.8f);                     // keel
        b.box({0, 0.62f, 0.6f}, {0.95f, 0.03f, 1.8f}, vec3(0.85f, 0.8f, 0.7f), MAT_DECK);  // deck
        b.box({0, 0.95f, -0.3f}, {0.6f, 0.3f, 0.35f}, hull);                           // console
        b.box({0, 1.35f, -0.5f}, {0.58f, 0.18f, 0.02f}, glass, MAT_PLAIN, rx(-0.5f));  // screen
        b.box({0, 0.85f, 0.9f}, {0.7f, 0.22f, 0.3f}, vec3(0.75f, 0.7f, 0.6f));         // seat
        b.box({0, 0.6f, 2.75f}, {0.25f, 0.45f, 0.3f}, black);                          // outboard
        b.box({0, 0.05f, 2.9f}, {0.07f, 0.4f, 0.1f}, black);
        g_mesh[Boat] = b.up();
    }
    {  // high-wing single-engine plane (~8 m long, 11 m span), origin at ground under the gear
        B b;
        vec3 body(0.94f), trim(0.12f, 0.3f, 0.75f);
        b.cylZ({0, 1.55f, 3.6f}, 0.62f, 6.0f, body, MAT_PLAIN, 0.6f, 20);              // fuselage (nose at -Z)
        b.cylZ({0, 1.55f, 5.8f}, 0.25f, 2.2f, body, MAT_PLAIN, 0.6f, 16);              // tail cone (reversed)
        b.sphere({0, 1.5f, -2.55f}, {0.6f, 0.55f, 0.5f}, body);                        // cowling
        b.box({0, 1.48f, -0.3f}, {0.63f, 0.08f, 3.2f}, trim);                          // stripe
        b.box({0, 2.35f, -0.2f}, {5.6f, 0.07f, 0.75f}, body);                          // wing
        for (int s = -1; s <= 1; s += 2) {
            b.box({s * 5.55f, 2.35f, -0.2f}, {0.08f, 0.08f, 0.76f}, trim);
            b.box({s * 1.4f, 1.85f, -0.2f}, {0.03f, 0.55f, 0.03f}, grey, MAT_PLAIN, glm::rotate(mat4(1), s * 0.9f, vec3(0, 0, 1)));  // struts
        }
        b.box({0, 2.0f, -0.9f}, {0.58f, 0.32f, 0.02f}, glass, MAT_PLAIN, rx(-0.6f));   // windscreen
        for (int s = -1; s <= 1; s += 2) b.box({s * 0.62f, 1.95f, -0.2f}, {0.02f, 0.28f, 0.55f}, glass);
        b.box({0, 1.75f, 7.7f}, {1.9f, 0.05f, 0.45f}, body);                           // stabiliser
        b.box({0, 2.4f, 7.8f}, {0.05f, 0.8f, 0.45f}, body);                            // fin
        b.box({0, 2.8f, 7.85f}, {0.06f, 0.3f, 0.4f}, trim);
        // gear
        for (int s = -1; s <= 1; s += 2) {
            b.box({s * 0.9f, 0.6f, 0.2f}, {0.04f, 0.45f, 0.04f}, grey, MAT_PLAIN, glm::rotate(mat4(1), s * 0.5f, vec3(0, 0, 1)));
            b.cylX({s * 1.15f, 0.3f, 0.2f}, 0.3f, 0.18f, black);
            b.box({s * 1.15f, 0.45f, 0.2f}, {0.12f, 0.18f, 0.35f}, body);  // wheel pants
        }
        b.box({0, 0.6f, -2.2f}, {0.04f, 0.45f, 0.04f}, grey);
        b.cylX({0, 0.25f, -2.2f}, 0.25f, 0.14f, black);
        g_mesh[Plane] = b.up();
    }
    {  // propeller (spins about Z)
        B b;
        b.box({0, 0, 0}, {0.09f, 0.95f, 0.03f}, vec3(0.1f));
        b.sphere({0, 0, -0.08f}, {0.16f, 0.16f, 0.2f}, vec3(0.85f));
        g_propMesh = b.up();
    }
    {  // raft: logs lashed with rope + a mast with a frond sail
        B b;
        for (int k = -3; k <= 3; ++k) b.cylZ({k * 0.36f, 0.12f, 2.0f}, 0.18f, 4.0f, vec3(0.45f, 0.32f, 0.2f), MAT_BARK, -1, 10);
        for (float z : {-1.4f, 0.f, 1.4f}) b.box({0, 0.32f, z}, {1.35f, 0.05f, 0.08f}, vec3(0.55f, 0.45f, 0.3f), MAT_PLANKS);
        b.box({0, 1.6f, -0.4f}, {0.06f, 1.4f, 0.06f}, vec3(0.45f, 0.32f, 0.2f), MAT_BARK);
        b.box({0, 1.9f, -0.35f}, {0.9f, 0.9f, 0.02f}, vec3(0.45f, 0.6f, 0.25f), MAT_JUNGLE);
        g_mesh[Raft] = b.up();
    }
}

float groundAt(float x, float z, float yRef) { return std::max(world::height(x, z), structures::floorHeight(x, z, yRef + 1.0f)); }

bool hitsBuilding(const vec3& p, float r) {
    static std::vector<structures::Box> tmp;
    tmp.clear();
    structures::collidersNear(p + vec3(-r, 0.4f, -r), p + vec3(r, 2.0f, r), tmp);
    for (auto& b : tmp)
        if (b.max.y > p.y + 0.6f && b.min.y < p.y + 1.8f) return true;
    return false;
}

void groundFollow(Vehicle& v, float halfLen, float halfW, float dt) {
    vec3 f = v.flatFwd(), s(-f.z, 0, f.x);
    float hf = groundAt(v.pos.x + f.x * halfLen, v.pos.z + f.z * halfLen, v.pos.y);
    float hb = groundAt(v.pos.x - f.x * halfLen, v.pos.z - f.z * halfLen, v.pos.y);
    float hl = groundAt(v.pos.x - s.x * halfW, v.pos.z - s.z * halfW, v.pos.y);
    float hr = groundAt(v.pos.x + s.x * halfW, v.pos.z + s.z * halfW, v.pos.y);
    float gy = (hf + hb + hl + hr) * 0.25f;
    float wantPitch = std::atan2(hf - hb, halfLen * 2.f), wantRoll = std::atan2(hl - hr, halfW * 2.f);
    float k = 1.f - std::exp(-10.f * dt);
    v.pitch += (wantPitch - v.pitch) * k;
    v.roll += (wantRoll - v.roll) * k;
    if (v.pos.y > gy + 0.05f) {
        v.vy -= 9.8f * dt;
        v.pos.y = std::max(gy, v.pos.y + v.vy * dt);
    } else {
        v.pos.y = gy;
        v.vy = 0;
    }
}

// Real downloaded models (see CREDITS.md). Each entry: model name, yaw fix (model front -> -Z), y offset.
struct RealModel {
    const char* name;
    float yaw, y;
};
const RealModel kReal[] = {{"pickup", PI, 0.f}, {"boat_trailer", PI, 0.f}, {"fishboat", 0.f, -0.55f}, {"cessna", PI, 0.f}, {nullptr, 0, 0}};
mat4 modelOf(const Vehicle& v) {
    return glm::translate(mat4(1), v.pos) * glm::rotate(mat4(1), v.yaw, vec3(0, 1, 0)) * glm::rotate(mat4(1), v.pitch, vec3(1, 0, 0)) *
           glm::rotate(mat4(1), v.roll, vec3(0, 0, 1));
}

// 6-speed gearbox: road speed (m/s) at the 6500 rpm redline in each gear; [0] is reverse.
constexpr float kGearTop[7] = {8.f, 8.6f, 15.f, 21.5f, 27.f, 31.5f, 35.f};
constexpr float kIdle = 900.f, kRedline = 6500.f;
float torqueCurve(float rpm) {  // fraction of peak torque: builds to 4000 rpm, falls off toward the redline
    float x = rpm / 4000.f;
    return rpm < 4000.f ? 0.72f + 0.28f * x : 1.f - 0.16f * (rpm - 4000.f) / (kRedline - 4000.f);
}

void driveTruck(Game& g, Vehicle& v, float dt, bool c) {
    bool fwdKey = c && input::down(GLFW_KEY_W), backKey = c && input::down(GLFW_KEY_S);
    float st = c ? (input::down(GLFW_KEY_A) ? 1.f : 0.f) - (input::down(GLFW_KEY_D) ? 1.f : 0.f) : 0.f;
    bool brake = c && input::down(GLFW_KEY_SPACE);
    if (c && input::pressed(GLFW_KEY_G)) {
        v.manual = !v.manual;
        ui::toast("Gearbox", v.manual ? "Manual: Shift = gear up, Ctrl = gear down." : "Automatic gearbox.", ui::kAccent, 2.5f);
    }
    float prevSpeed = v.speed;
    float spd = std::abs(v.speed);

    // ---- gear selection ----
    if (v.gear == 0) {  // reverse: W (or stopping) puts it back in first
        if (fwdKey && v.speed > -1.f) v.gear = 1;
    } else if (backKey && v.speed < 1.f) {
        v.gear = 0;  // stopped and holding S: reverse
    }
    if (v.gear > 0 && v.shiftT <= 0) {
        if (v.manual) {
            if (c && input::pressed(GLFW_KEY_LEFT_SHIFT) && v.gear < 6) v.gear++, v.shiftT = 0.22f;
            if (c && input::pressed(GLFW_KEY_LEFT_CONTROL) && v.gear > 1) v.gear--, v.shiftT = 0.22f;
        } else {
            float r = spd / kGearTop[v.gear] * kRedline;
            if (r > 5600.f && v.gear < 6 && fwdKey) v.gear++, v.shiftT = 0.28f;
            else if (v.gear > 1 && spd / kGearTop[v.gear - 1] * kRedline < (fwdKey ? 3600.f : 2400.f)) v.gear--, v.shiftT = 0.18f;
        }
    }
    v.shiftT = std::max(0.f, v.shiftT - dt);
    float wheelRpm = spd / kGearTop[v.gear] * kRedline;
    bool engineOn = v.fuel > 0;
    bool driving = (v.gear > 0 ? fwdKey : backKey) && engineOn;
    float wantRpm = std::max(kIdle, wheelRpm);
    if (driving && spd < 2.f) wantRpm = std::max(wantRpm, 2200.f);  // clutch slip pulling away
    v.rpm += (std::min(wantRpm, kRedline + 150.f) - v.rpm) * (1.f - std::exp(-12.f * dt));

    // ---- longitudinal forces (m/s^2) ----
    float dir = v.gear == 0 ? -1.f : 1.f;
    float thrust = 0;
    if (driving && v.shiftT <= 0 && wheelRpm < kRedline) {
        float gearMul = std::pow(kGearTop[1] / kGearTop[std::max(1, v.gear)], 0.55f);
        thrust = 6.2f * gearMul * torqueCurve(std::max(v.rpm, 1500.f));
        if (v.gear == 0) thrust = 5.2f;  // reverse is a low gear: enough to back a boat trailer up sand or a ramp
    }
    thrust *= 1.f - v.damage * 0.4f;
    if (veh::get(Trailer).hitched) thrust *= v.gear == 0 ? 0.9f : 0.8f;
    // surface: asphalt rolls freely, grass/sand/dirt drags harder, but it never stops the truck dead
    float rd = world::roadDistance(v.pos.x, v.pos.z);
    float offRoad = std::clamp((rd - 5.5f) / 4.f, 0.f, 1.f);
    float rolling = 0.22f + offRoad * 2.2f;
    float aero = 0.0016f * spd * spd;
    float engineBrake = !driving && v.gear > 0 && engineOn ? 0.2f + v.rpm / kRedline * 0.35f : 0.f;
    float brakeDecel = 0;
    if (v.gear > 0 && backKey && v.speed > 0.5f) brakeDecel = 9.f;          // S while rolling forward = brake
    if (v.gear == 0 && fwdKey && v.speed < -0.5f) brakeDecel = 9.f;
    if (brake) brakeDecel = std::max(brakeDecel, 7.5f);                      // Space = handbrake
    v.speed += dir * thrust * dt;
    float resist = (rolling + aero + engineBrake + brakeDecel) * dt;
    if (std::abs(v.speed) <= resist) v.speed = 0;
    else v.speed -= std::copysign(resist, v.speed);
    v.speed = std::clamp(v.speed, -kGearTop[0], 40.f);

    // ---- steering: bicycle model, speed-sensitive lock, lateral grip limit ----
    v.steer += (st - v.steer) * (1.f - std::exp(-(st == 0 ? 7.f : 5.f) * dt));
    spd = std::abs(v.speed);
    float lock = glm::radians(34.f) / (1.f + spd * spd / 260.f);  // full lock when parking, gentler at speed
    float yawRate = v.speed * std::tan(v.steer * lock) / 3.1f;      // wheelbase 3.1 m
    float grip = offRoad > 0.5f ? 7.5f : 10.f;                      // max lateral accel the tyres hold
    if (spd > 1.f) yawRate = std::clamp(yawRate, -grip / spd, grip / spd);
    float turn = yawRate;
    v.yaw += turn * dt;
    v.fuel = std::max(0.f, v.fuel - std::abs(v.speed) * dt * 0.000012f);
    vec3 next = v.pos + v.flatFwd() * v.speed * dt;
    vec3 probe = next + v.flatFwd() * (v.speed > 0 ? 3.0f : -3.0f);
    if (hitsBuilding(probe, 0.9f) || world::height(probe.x, probe.z) < -1.2f) {
        if (std::abs(v.speed) > 9.f) {
            v.damage = std::min(1.f, v.damage + std::abs(v.speed) * 0.01f);
            g.particles().sparks(probe + vec3(0, 0.8f, 0), 30);
            g.player().cameraShake = 0.6f;
            audio::play(audio::S_IMPACT, std::min(1.f, std::abs(v.speed) / 25.f));
            ui::toast("Crash!", "The truck took damage. Repair it at the garage workbench.", ui::kRed, 3.f);
        }
        v.speed = -v.speed * 0.2f;
    } else {
        v.pos.x = next.x;
        v.pos.z = next.z;
    }
    groundFollow(v, 2.0f, 0.9f, dt);
    v.wheelRot += v.speed * dt / 0.38f;
    // visual suspension: the body rolls out of turns and squats / dives with throttle and brakes
    float lat = turn * v.speed;  // lateral acceleration
    float lon = (v.speed - prevSpeed) / std::max(dt, 1e-4f);
    v.lean += (std::clamp(lat * 0.012f, -0.07f, 0.07f) - v.lean) * (1.f - std::exp(-5.f * dt));
    v.dive += (std::clamp(-lon * 0.006f, -0.04f, 0.05f) - v.dive) * (1.f - std::exp(-5.f * dt));
    if (v.damage > 0.5f && std::fmod(g.hours() * 600.f, 1.f) < 0.3f) g.particles().smoke(v.pos + v.flatFwd() * 2.2f + vec3(0, 1.2f, 0), 0.3f, 1);
}

void driveBoat(Game& g, Vehicle& v, float dt, bool c, bool raft) {
    float th = c ? (input::down(GLFW_KEY_W) ? 1.f : 0.f) - (input::down(GLFW_KEY_S) ? 0.6f : 0.f) : 0.f;
    float st = c ? (input::down(GLFW_KEY_A) ? 1.f : 0.f) - (input::down(GLFW_KEY_D) ? 1.f : 0.f) : 0.f;
    if (!raft && v.fuel <= 0) th = 0;
    v.steer += (st - v.steer) * (1.f - std::exp(-5.f * dt));  // outboard tiller follows the stick
    float maxV = raft ? 3.2f : 22.f;  // ~80 km/h flat out
    v.speed += th * (raft ? 1.2f : 6.5f) * dt;
    v.speed *= std::exp(-(raft ? 0.5f : 0.35f) * dt);
    v.speed = std::clamp(v.speed, -3.f, maxV);
    v.yaw += st * (raft ? 0.4f : 0.7f) * dt * std::clamp(std::abs(v.speed) / 3.f + 0.3f, 0.f, 1.f);
    if (!raft) v.fuel = std::max(0.f, v.fuel - std::abs(v.speed) * dt * 0.00002f);
    vec3 next = v.pos + v.flatFwd() * v.speed * dt;
    vec3 probe = next + v.flatFwd() * 3.f * (v.speed >= 0 ? 1.f : -1.f);
    if (world::height(probe.x, probe.z) > -0.4f) v.speed *= -0.25f;
    else v.pos.x = next.x, v.pos.z = next.z;
    vec3 n;
    float wy = ocean().heightAt(v.pos.x, v.pos.z, &n);
    v.pos.y += (wy - (raft ? 0.05f : 0.15f) - v.pos.y) * (1.f - std::exp(-6.f * dt));
    float planing = raft ? 0.f : std::clamp(v.speed / 22.f, 0.f, 1.f) * 0.09f;
    vec3 f = v.flatFwd(), s(-f.z, 0, f.x);
    v.pitch += (glm::dot(n, -f) * 0.8f + planing - v.pitch) * (1.f - std::exp(-4.f * dt));
    v.roll += (glm::dot(n, s) * 0.8f - st * 0.08f * std::min(1.f, v.speed / 8.f) - v.roll) * (1.f - std::exp(-4.f * dt));
    if (!raft && v.speed > 3.f) {
        static float acc = 0;
        acc += dt;
        if (acc > 0.05f) {
            acc = 0;
            g.particles().spray(v.pos - f * 2.8f + vec3(0, 0.1f, 0), -f + vec3(0, 0.5f, 0), v.speed / 22.f);
        }
    }
}

void drivePlane(Game& g, Vehicle& v, float dt, bool c) {
    float pitchIn = c ? (input::down(GLFW_KEY_S) ? 1.f : 0.f) - (input::down(GLFW_KEY_W) ? 1.f : 0.f) : 0.f;  // S pulls back
    float rollIn = c ? (input::down(GLFW_KEY_D) ? 1.f : 0.f) - (input::down(GLFW_KEY_A) ? 1.f : 0.f) : 0.f;
    float rud = c ? (input::down(GLFW_KEY_Q) ? 1.f : 0.f) - (input::down(GLFW_KEY_C) ? 1.f : 0.f) : 0.f;
    if (c && input::down(GLFW_KEY_LEFT_SHIFT)) v.throttle = std::min(1.f, v.throttle + dt * 0.5f);
    if (c && input::down(GLFW_KEY_LEFT_CONTROL)) v.throttle = std::max(0.f, v.throttle - dt * 0.5f);
    if (v.engineFail || v.fuel <= 0) v.throttle = std::max(0.f, v.throttle - dt * 0.25f);
    v.prop += v.throttle * dt * 60.f + (v.speed * dt * 0.3f);
    float ground = groundAt(v.pos.x, v.pos.z, v.pos.y);
    if (world::height(v.pos.x, v.pos.z) < 0) ground = std::max(ground, ocean().heightAt(v.pos.x, v.pos.z) - 0.6f);
    const float stall = 24.f, rotate = 27.f;
    float thrust = v.throttle * 9.0f;
    float drag = 0.0021f * v.speed * v.speed + (v.airborne ? 0.f : 0.6f);
    v.speed += (thrust - drag - 9.8f * std::sin(v.pitch)) * dt;
    v.speed = std::max(0.f, v.speed);
    if (!v.airborne) {
        float steer = c ? (input::down(GLFW_KEY_A) ? 1.f : 0.f) - (input::down(GLFW_KEY_D) ? 1.f : 0.f) : 0.f;
        v.yaw += (steer + rud) * 0.5f * dt * std::min(1.f, v.speed / 5.f + 0.2f);
        v.roll *= std::exp(-6.f * dt);
        if (c && input::down(GLFW_KEY_SPACE)) v.speed *= std::exp(-1.2f * dt);
        float wantPitch = (v.speed > rotate && pitchIn > 0) ? 0.18f : 0.f;
        v.pitch += (wantPitch - v.pitch) * (1.f - std::exp(-3.f * dt));
        vec3 next = v.pos + v.flatFwd() * v.speed * dt;
        if (hitsBuilding(next + v.flatFwd() * 3.f, 1.5f)) v.speed = 0;
        else v.pos.x = next.x, v.pos.z = next.z;
        v.pos.y = ground;
        if (v.speed > rotate && v.pitch > 0.12f) {
            v.airborne = true;
            v.vy = 1.f;
        }
        if (world::height(v.pos.x, v.pos.z) < -0.5f && v.speed > 4.f) {  // ditched
            v.crashed = true;
        }
    } else {
        v.pitch += pitchIn * 0.75f * dt;
        v.roll += rollIn * 1.4f * dt;
        if (rollIn == 0) v.roll *= std::exp(-0.8f * dt);
        v.roll = std::clamp(v.roll, -1.2f, 1.2f);
        v.pitch = std::clamp(v.pitch, -0.8f, 0.6f);
        v.yaw -= std::sin(v.roll) * v.speed * 0.012f * dt + rud * 0.25f * dt;
        v.stallWarn = v.speed < stall + 4.f ? 1.f : 0.f;
        if (v.speed < stall) v.pitch -= (stall - v.speed) * 0.02f * dt;  // nose drops in a stall
        vec3 vel = v.fwd() * v.speed;
        float lift = std::clamp((v.speed - stall * 0.8f) / 10.f, 0.f, 1.f);
        vel.y -= (1.f - lift) * 9.f;
        v.pos += vel * dt;
        v.vy = vel.y;
        if (v.pos.y <= ground + 0.05f) {
            bool soft = v.vy > -4.5f && std::abs(v.roll) < 0.25f && v.pitch > -0.12f && world::height(v.pos.x, v.pos.z) > -0.3f;
            if (soft) {
                v.airborne = false;
                v.pos.y = ground;
                v.pitch = 0.05f;
                ui::toast("Touchdown", v.vy > -2.f ? "Butter. Nice landing." : "Firm landing.", ui::kGreen, 3.f);
            } else {
                v.crashed = true;
                v.pos.y = ground;
            }
        }
        v.pos.y = std::min(v.pos.y, 1800.f);
    }
    (void)g;
    if (v.crashed) {
        v.speed = 0;
        v.throttle = 0;
        v.damage = 1.f;
    }
}

void driveHUDGauge(ImDrawList* dl, ImVec2 c, float r, float t, const char* label, const char* value, ImU32 col) {
    dl->AddCircleFilled(c, r, IM_COL32(8, 14, 20, 200), 40);
    dl->AddCircle(c, r, IM_COL32(255, 255, 255, 60), 40, 2.f);
    float a0 = PI * 0.75f, a1 = PI * 2.25f;
    dl->PathArcTo(c, r - 6, a0, a0 + (a1 - a0) * std::clamp(t, 0.f, 1.f), 32);
    dl->PathStroke(col, 0, 5.f);
    ui::textCentered(dl, ui::font(ui::F_HUD), 26.f, ImVec2(c.x, c.y - 4), IM_COL32(255, 255, 255, 255), value);
    ui::textCentered(dl, ui::font(ui::F_LABEL), 13.f, ImVec2(c.x, c.y + 20), IM_COL32(200, 210, 220, 200), label);
}
}  // namespace

void init() {
    buildMeshes();
    for (int k = 0; k < COUNT; ++k) g_v[k].kind = (Kind)k;
    place(Truck, structures::anchor("truck_spawn"), structures::anchorYaw("truck_spawn"));
    place(Trailer, structures::anchor("trailer_spawn"), structures::anchorYaw("trailer_spawn"));
    g_v[Boat].onTrailer = true;
    place(Plane, structures::anchor("plane_spawn"), structures::anchorYaw("plane_spawn"));
    g_v[Plane].present = false;  // bought on day 5
    g_v[Raft].present = false;   // built on the island
    g_v[Truck].fuel = 0.7f;
    g_v[Boat].fuel = 1.f;
    g_v[Plane].fuel = 1.f;
}

Vehicle& get(Kind k) { return g_v[k]; }
int driving() { return g_drive; }
bool isDriving() { return g_drive >= 0; }

void place(Kind k, const vec3& p, float yaw) {
    Vehicle& v = g_v[k];
    v.pos = p;
    v.yaw = yaw;
    v.speed = v.vy = v.pitch = v.roll = 0;
    v.airborne = v.crashed = false;
    v.present = true;
    if (k == Truck || k == Trailer || k == Plane) v.pos.y = groundAt(p.x, p.z, p.y + 1.f);
}

void enter(Game& g, Kind k) {
    g_drive = k;
    Player& p = g.player();
    p.hidden = true;
    p.state = PState::Seated;
    p.equipped = IT_NONE;
    g_camYaw = g_v[k].yaw;
    g_camInit = false;
    g_v[k].throttle = k == Plane ? 0.f : g_v[k].throttle;
}

void exit(Game& g) {
    if (g_drive < 0) return;
    Vehicle& v = g_v[g_drive];
    Player& p = g.player();
    vec3 f = v.flatFwd(), s(-f.z, 0, f.x);
    vec3 out = v.pos - s * (g_drive == Plane ? 2.2f : 1.8f) + vec3(0, 0.2f, 0);
    p.hidden = false;
    if (g_drive == Boat || g_drive == Raft) {
        if (world::height(out.x, out.z) < -0.3f) {
            p.teleport(vec3(out.x, v.pos.y, out.z), v.yaw);
            p.state = PState::Swim;
        } else {
            p.teleport(vec3(out.x, world::height(out.x, out.z), out.z), v.yaw);
            p.state = PState::Walk;
        }
    } else {
        p.teleport(vec3(out.x, groundAt(out.x, out.z, v.pos.y + 1.f), out.z), v.yaw);
        p.state = PState::Walk;
    }
    v.throttle = 0;
    g_drive = -1;
}

void update(Game& g, float dt, bool controls) {
    Player& p = g.player();
    Vehicle& truck = g_v[Truck];
    Vehicle& trailer = g_v[Trailer];
    Vehicle& boat = g_v[Boat];
    if (g_drive < 0 && controls && p.state != PState::Dive) {
        // enter
        auto offer = [&](Kind k, const char* text, float r) {
            Vehicle& v = g_v[k];
            if (!v.present || v.crashed) return;
            if (glm::length(v.pos - p.pos) > r + 2.f) return;
            g.interact({v.pos + vec3(0, 1.2f, 0), r, text, [&g, k] { enter(g, k); }});
        };
        offer(Truck, "Drive truck", 3.2f);
        if (!boat.onTrailer) offer(Boat, "Drive boat", 3.4f);
        offer(Plane, "Board plane", 4.5f);
        offer(Raft, "Board raft", 3.f);
        // hitch / unhitch
        vec3 hitchPt = trailer.pos + trailer.flatFwd() * 3.7f;
        if (trailer.present && glm::length(hitchPt - p.pos) < 3.f) {
            if (trailer.hitched)
                g.interact({hitchPt + vec3(0, 0.6f, 0), 1.4f, "Unhitch trailer", [] { g_v[Trailer].hitched = false; }});
            else {
                vec3 tb = truck.pos - truck.flatFwd() * 3.0f;
                bool ok = glm::length(tb - hitchPt) < 3.5f;
                Interaction i{hitchPt + vec3(0, 0.6f, 0), 2.5f, ok ? "Hitch trailer to truck" : "Back the truck up to the trailer to hitch it",
                              [] { g_v[Trailer].hitched = true; }, ok};
                g.interact(i);
            }
        }
        // launch / retrieve the boat at the water's edge
        vec3 rear = trailer.pos - trailer.flatFwd() * 3.f;
        if (boat.onTrailer && world::height(rear.x, rear.z) < 0.4f && glm::length(rear - p.pos) < 7.f)
            g.interact({rear + vec3(0, 0.8f, 0), 7.f, "Launch the boat", [] {
                            Vehicle& b = g_v[Boat];
                            Vehicle& t = g_v[Trailer];
                            b.onTrailer = false;
                            b.pos = t.pos - t.flatFwd() * 9.f;
                            b.pos.y = 0;
                            b.yaw = t.yaw + PI;
                            b.speed = 0;
                            ui::toast("Boat launched", "Walk out to it and press E to drive.", ui::kAccent, 4.f);
                        }});
    }
    if (g_drive == Boat && !boat.onTrailer && trailer.present) {
        vec3 rear = trailer.pos - trailer.flatFwd() * 4.f;
        if (glm::length(vec3(rear.x - boat.pos.x, 0, rear.z - boat.pos.z)) < 9.f && std::abs(boat.speed) < 3.f) {
            ui::prompt("E", "Winch the boat onto the trailer", true);
            if (controls && input::pressed(GLFW_KEY_E)) {
                exit(g);
                g_v[Boat].onTrailer = true;
            }
        }
    }

    // drive
    if (g_drive >= 0) {
        Vehicle& v = g_v[g_drive];
        bool c = controls;
        switch (g_drive) {
            case Truck: driveTruck(g, v, dt, c); break;
            case Boat: driveBoat(g, v, dt, c, false); break;
            case Raft: driveBoat(g, v, dt, c, true); break;
            case Plane: drivePlane(g, v, dt, c); break;
            default: break;
        }
        vec3 f = v.flatFwd(), s(-f.z, 0, f.x);
        p.seatPos = v.pos + s * -0.4f + vec3(0, g_drive == Plane ? 1.6f : 1.1f, 0) + f * (g_drive == Plane ? -0.3f : -0.3f);
        p.seatYaw = v.yaw;
        // open boats: you can see the driver, sitting at the stern by the outboard (raft: in the middle)
        if (g_drive == Boat || g_drive == Raft) {
            p.hidden = false;
            p.seatPos = g_drive == Boat ? v.pos - f * 1.3f + vec3(0, 0.62f, 0) : v.pos + vec3(0, 0.55f, 0);
        }
        p.pos = v.pos;
        if (g_drive == Boat || g_drive == Raft) {  // body drawn at the seat (hips at seatPos)
            p.pos = p.seatPos - vec3(0, 0.98f * p.look.height * (p.look.female ? 0.94f : 1.f), 0);
            p.yaw = v.yaw;
        }
        bool slow = std::abs(v.speed) < 2.5f && !v.airborne;
        if (c && input::pressed(GLFW_KEY_E) && slow) {
            exit(g);
        } else if (c && input::pressed(GLFW_KEY_E)) {
            ui::toast("Too fast", "Stop before getting out.", ui::kRed, 1.5f);
        }
    }
    // trailer follows the truck's hitch with real trailer kinematics: its axle can't slide sideways,
    // so the trailer only turns by the part of the hitch's motion that is across its own axis.
    // Driving forward this straightens it out behind the truck; reversing it swings the opposite way
    // to the steering, like a real trailer (steer the other way to straighten it).
    if (trailer.hitched) {
        static vec3 prevHitch(0);
        static bool havePrev = false;
        const float L = 3.7f;  // hitch to trailer axle
        vec3 hitch = truck.pos - truck.flatFwd() * 3.0f;
        vec3 dh = hitch - prevHitch;
        dh.y = 0;
        if (!havePrev || glm::length(dh) > 3.f) {  // first frame / teleport: keep the current angle
            dh = vec3(0);
            havePrev = true;
        }
        prevHitch = hitch;
        vec3 side(-std::cos(trailer.yaw), 0, std::sin(trailer.yaw));  // d(flatFwd)/d(yaw)
        trailer.yaw += glm::dot(dh, side) / L;
        // jackknife stop: the drawbar hits its limit at 55 degrees and the trailer is dragged along there
        float rel = std::remainder(trailer.yaw - truck.yaw, 6.2831853f);
        const float kMaxBend = glm::radians(55.f);
        if (std::abs(rel) > kMaxBend) trailer.yaw = truck.yaw + std::copysign(kMaxBend, rel);
        trailer.pos = hitch - trailer.flatFwd() * L;
        groundFollow(trailer, 2.5f, 0.8f, dt);
        trailer.wheelRot = truck.wheelRot;
    }
    if (boat.onTrailer) {
        boat.pos = trailer.pos + vec3(0, 0.7f, 0) + trailer.flatFwd() * 0.3f;
        boat.yaw = trailer.yaw;
        boat.pitch = trailer.pitch;
        boat.roll = trailer.roll;
    } else if (g_drive != Boat) {
        // drift gently
        vec3 n;
        float wy = ocean().heightAt(boat.pos.x, boat.pos.z, &n);
        boat.pos.y = wy - 0.15f;
        boat.speed *= std::exp(-0.8f * dt);
        boat.pos += boat.flatFwd() * boat.speed * dt;
    }
    if (g_v[Raft].present && g_drive != Raft) {
        Vehicle& r = g_v[Raft];
        r.pos.y = ocean().heightAt(r.pos.x, r.pos.z) - 0.05f;
    }
}

void camera(Camera& cam, float dt, bool controls) {
    if (g_drive < 0) return;
    Vehicle& v = g_v[g_drive];
    if (controls) {
        glm::vec2 md = input::mouseDelta();
        g_camYaw -= md.x * 0.003f;
        g_camPitch = std::clamp(g_camPitch + md.y * 0.003f, -0.2f, 1.1f);
        g_camIdle = glm::length(md) > 0.5f ? 0.f : g_camIdle + dt;
    }
    float target = v.yaw;
    if (g_camIdle > 1.5f) {
        float d = target - g_camYaw;
        while (d > PI) d -= 2 * PI;
        while (d < -PI) d += 2 * PI;
        g_camYaw += d * (1.f - std::exp(-2.f * dt));
        g_camPitch += ((g_drive == Plane ? 0.12f : 0.2f) - g_camPitch) * (1.f - std::exp(-1.f * dt));
    }
    float dist = g_drive == Plane ? 16.f : (g_drive == Truck ? 9.5f : (g_drive == Boat ? 10.f : 7.f));
    float h = g_drive == Plane ? 3.5f : 2.2f;
    vec3 back(std::sin(g_camYaw) * std::cos(g_camPitch), std::sin(g_camPitch), std::cos(g_camYaw) * std::cos(g_camPitch));
    vec3 pivot = v.pos + vec3(0, h, 0);
    vec3 want = pivot + back * dist;
    float gy = world::height(want.x, want.z) + 0.6f;
    if (world::height(want.x, want.z) < 0) gy = std::max(gy, ocean().heightAt(want.x, want.z) + 0.6f);
    want.y = std::max(want.y, gy);
    {  // pull the camera in front of walls / roofs between the vehicle and the camera
        static std::vector<structures::Box> boxes;
        boxes.clear();
        structures::collidersNear(glm::min(pivot, want) - vec3(1), glm::max(pivot, want) + vec3(1), boxes);
        float best = 1.f;
        for (int i = 1; i <= 40; ++i) {
            float t = i / 40.f;
            vec3 q = glm::mix(pivot, want, t);
            bool inside = false;
            for (auto& b : boxes)
                if (q.x > b.min.x - 0.3f && q.x < b.max.x + 0.3f && q.y > b.min.y - 0.3f && q.y < b.max.y + 0.3f && q.z > b.min.z - 0.3f && q.z < b.max.z + 0.3f) inside = true;
            if (inside) {
                best = std::max(0.15f, (i - 1) / 40.f);
                break;
            }
        }
        want = glm::mix(pivot, want, best);
        if (best < 1.f) g_camPos = want;
    }
    // indoors (garage, hangar): keep the camera under the ceiling
    for (const structures::Box& b : structures::interiors())
        if (v.pos.x > b.min.x && v.pos.x < b.max.x && v.pos.z > b.min.z && v.pos.z < b.max.z && v.pos.y < b.max.y) {
            want.y = std::min(want.y, b.max.y - 0.35f);
            want.x = std::clamp(want.x, b.min.x + 0.4f, b.max.x - 0.4f);
            want.z = std::clamp(want.z, b.min.z + 0.4f, b.max.z - 0.4f);
            g_camPos = want;
        }
    if (!g_camInit) g_camPos = want, g_camInit = true;
    g_camPos += (want - g_camPos) * (1.f - std::exp(-(g_drive == Plane ? 6.f : 10.f) * dt));
    cam.lookAt(g_camPos, pivot + v.flatFwd() * 2.f);
    cam.roll = g_drive == Plane ? -v.roll * 0.3f : 0.f;
    cam.fov = glm::radians(62.f + std::min(14.f, std::abs(v.speed) * 0.25f));
}

void submit(RenderList& list, const vec3& camPos, float night) {
    for (int k = 0; k < COUNT; ++k) {
        const Vehicle& v = g_v[k];
        if (!v.present || !g_mesh[k]) continue;
        if (glm::length(v.pos - camPos) > 900.f) continue;
        mat4 M = modelOf(v);
        const Model* real = kReal[k].name ? models::get(kReal[k].name) : nullptr;
        float dist = glm::length(v.pos - camPos);
        glm::vec4 tint(vec3(1.f - std::max(0.f, v.damage - 0.3f) * 0.5f), 1.f);
        // prefer the detailed Toyota Hilux; fall back to the older stylised pickup if its files are missing
        bool hx = k == Truck && models::get("hilux_body") && models::get("hilux_wheel_l") && models::get("hilux_wheel_r");
        const Model* tBody = k == Truck ? models::get(hx ? "hilux_body" : "pickup_body") : nullptr;
        const Model* tWheel[2] = {models::get(hx ? "hilux_wheel_l" : "pickup_wheel_l"), models::get(hx ? "hilux_wheel_r" : "pickup_wheel_r")};
        if (tBody && tWheel[0] && tWheel[1]) {
            // split pickup: sprung body (lean/dive) + four wheels that roll, and front wheels that steer
            mat4 flip = glm::rotate(mat4(1), PI, vec3(0, 1, 0));
            mat4 B = M * glm::translate(mat4(1), vec3(0, 0.05f, 0)) * glm::rotate(mat4(1), v.dive, vec3(1, 0, 0)) *
                     glm::rotate(mat4(1), -v.lean, vec3(0, 0, 1)) * glm::translate(mat4(1), vec3(0, -0.05f, 0));
            tBody->submit(list, B * flip, tBody->lodFor(dist), tint);
            const vec3 hubsOld[4] = {{0.74f, 0.406f, -2.185f}, {-0.74f, 0.406f, -2.185f}, {0.747f, 0.406f, 1.725f}, {-0.747f, 0.406f, 1.725f}};
            const vec3 hubsHx[4] = {{0.788f, 0.381f, -1.441f}, {-0.788f, 0.381f, -1.441f}, {0.788f, 0.381f, 1.645f}, {-0.788f, 0.381f, 1.645f}};
            const vec3* hubs = hx ? hubsHx : hubsOld;
            float steerAng = v.steer * 0.55f;
            for (int w = 0; w < 4; ++w) {
                const Model* wm = tWheel[hubs[w].x > 0 ? 0 : 1];
                mat4 W = M * glm::translate(mat4(1), hubs[w]) * glm::rotate(mat4(1), w < 2 ? steerAng : 0.f, vec3(0, 1, 0)) *
                         glm::rotate(mat4(1), -v.wheelRot, vec3(1, 0, 0)) * flip;
                wm->submit(list, W, wm->lodFor(dist), glm::vec4(1));
            }
        } else if (const Model *pb = k == Plane ? models::get("cessna_body") : nullptr, *pp = models::get("cessna_prop"); pb && pp) {
            // split Cessna: airframe + a propeller that really turns with the engine
            mat4 RM = M * glm::translate(mat4(1), vec3(0, kReal[k].y, 0)) * glm::rotate(mat4(1), kReal[k].yaw, vec3(0, 1, 0));
            pb->submit(list, RM, pb->lodFor(dist), tint);
            pp->submit(list, RM * glm::translate(mat4(1), vec3(-0.002f, 1.355f, 3.937f)) * glm::rotate(mat4(1), v.prop, vec3(0, 0, 1)),
                       pp->lodFor(dist), glm::vec4(1));
        } else if (const Model *bh = k == Boat ? models::get("boat_hull") : nullptr, *bm = models::get("boat_motor"); bh && bm) {
            // split boat: hull + an outboard motor that swings with the steering
            bh->submit(list, M * glm::translate(mat4(1), vec3(0, 0.1f, 0)), bh->lodFor(dist), tint);
            bm->submit(list, M * glm::translate(mat4(1), vec3(-0.002f, 0.825f, 2.155f)) * glm::rotate(mat4(1), -v.steer * 0.5f, vec3(0, 1, 0)),
                       bm->lodFor(dist), glm::vec4(1));
        } else if (real) {
            mat4 RM = M * glm::translate(mat4(1), vec3(0, kReal[k].y, 0)) * glm::rotate(mat4(1), kReal[k].yaw, vec3(0, 1, 0));
            real->submit(list, RM, real->lodFor(dist), tint);
        } else {
            DrawItem d;
            d.world = true;
            d.mesh = g_mesh[k].get();
            d.model = M;
            if (v.damage > 0.3f) d.mat.tint = glm::vec4(vec3(1.f - v.damage * 0.4f), 1.f);
            list.items.push_back(d);
        }
        auto wheel = [&](vec3 at, float scale) {
            DrawItem w;
            w.world = true;
            w.mesh = g_wheel.get();
            w.model = M * glm::translate(mat4(1), at) * glm::rotate(mat4(1), -v.wheelRot, vec3(1, 0, 0)) * glm::scale(mat4(1), vec3(scale));
            list.items.push_back(w);
        };
        if (k == Truck) {
            if (!real && !tBody)
            for (float z : {-1.8f, 1.7f})
                for (int s = -1; s <= 1; s += 2) wheel({s * 0.95f, 0.42f, z}, 1.f);
            if (night > 0.3f || g_drive == Truck) {
                vec3 f = v.fwd();
                for (int s = -1; s <= 1; s += 2) {
                    vec3 at = vec3(M * glm::vec4(s * 0.7f, 0.98f, -2.5f, 1));
                    list.lights.push_back({glm::vec4(at, 45.f), glm::vec4(1.f, 0.95f, 0.85f, night > 0.3f ? 40.f : 0.f), glm::vec4(glm::normalize(f + vec3(0, -0.08f, 0)), std::cos(0.45f))});
                }
            }
        }
        if (k == Trailer && !real)
            for (int s = -1; s <= 1; s += 2) wheel({s * 0.9f, 0.32f, 0.8f}, 0.75f);
        if (k == Plane && !real) {
            DrawItem pr;
            pr.world = true;
            pr.mesh = g_propMesh.get();
            pr.model = M * glm::translate(mat4(1), vec3(0, 1.5f, -3.15f)) * glm::rotate(mat4(1), v.prop, vec3(0, 0, 1));
            list.items.push_back(pr);
        }
    }
}

bool pushOut(vec3& pos, vec3& vel, float r, float lo, float hi) {
    struct Hull { Kind k; vec3 c, h; };
    static const Hull hulls[] = {{Truck, {0, 0.95f, 0.24f}, {1.02f, 0.92f, 2.68f}},
                                 {Trailer, {0, 0.6f, 0.3f}, {0.95f, 0.35f, 3.0f}},
                                 {Boat, {0, 0.6f, 0.3f}, {1.1f, 0.7f, 2.8f}},
                                 {Plane, {0, 1.5f, 1.4f}, {0.7f, 0.75f, 4.4f}}};
    bool hit = false;
    for (const Hull& hl : hulls) {
        const Vehicle& v = g_v[hl.k];
        if (!v.present || (int)hl.k == g_drive) continue;
        float y0 = v.pos.y + hl.c.y - hl.h.y, y1 = v.pos.y + hl.c.y + hl.h.y;
        if (y1 < lo || y0 > hi) continue;
        float cs = std::cos(v.yaw), sn = std::sin(v.yaw);
        vec3 d = pos - v.pos;  // world -> vehicle local (yaw about +Y)
        glm::vec2 l(d.x * cs - d.z * sn, d.x * sn + d.z * cs);
        glm::vec2 c(hl.c.x, hl.c.z), h(hl.h.x, hl.h.z);
        glm::vec2 q = glm::clamp(l, c - h, c + h);
        glm::vec2 off = l - q;
        float len = glm::length(off);
        if (len >= r) continue;
        glm::vec2 n;
        if (len > 1e-4f) {
            n = off / len;
            q += n * r;
        } else {  // inside: shortest way out
            glm::vec2 rel = l - c;
            float ex = h.x - std::abs(rel.x), ez = h.y - std::abs(rel.y);
            if (ex < ez) n = glm::vec2(rel.x < 0 ? -1.f : 1.f, 0), q = glm::vec2(c.x + n.x * (h.x + r), l.y);
            else n = glm::vec2(0, rel.y < 0 ? -1.f : 1.f), q = glm::vec2(l.x, c.y + n.y * (h.y + r));
        }
        pos.x = v.pos.x + q.x * cs + q.y * sn;  // back to world
        pos.z = v.pos.z - q.x * sn + q.y * cs;
        glm::vec2 nw(n.x * cs + n.y * sn, -n.x * sn + n.y * cs);
        float vn = vel.x * nw.x + vel.z * nw.y;
        if (vn < 0) vel.x -= vn * nw.x, vel.z -= vn * nw.y;
        hit = true;
    }
    return hit;
}

float altitude() {
    const Vehicle& v = g_v[Plane];
    return v.pos.y - std::max(world::height(v.pos.x, v.pos.z), 0.f);
}

void drawHUD() {
    if (g_drive < 0) return;
    const Vehicle& v = g_v[g_drive];
    ImVec2 ds = ImGui::GetIO().DisplaySize;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    float s = ui::scale();
    char b[64];
    ImVec2 c(ds.x - 130 * s, ds.y - 130 * s);
    float kmh = std::abs(v.speed) * 3.6f;
    if (g_drive == Plane) {
        std::snprintf(b, sizeof b, "%.0f", v.speed * 1.944f);
        driveHUDGauge(dl, c, 80 * s, v.speed / 70.f, "KNOTS", b, v.stallWarn > 0 && v.airborne ? ui::kRed : ui::kAccent);
        std::snprintf(b, sizeof b, "%.0f", altitude() * 3.28f);
        driveHUDGauge(dl, ImVec2(c.x - 180 * s, c.y), 80 * s, altitude() / 600.f, "ALT FT", b, ui::kGold);
        std::snprintf(b, sizeof b, "%.0f%%", v.throttle * 100.f);
        driveHUDGauge(dl, ImVec2(c.x - 360 * s, c.y), 64 * s, v.throttle, "THROTTLE", b, ui::kGreen);
        // artificial horizon
        ImVec2 h(c.x - 540 * s, c.y);
        float r = 64 * s;
        dl->AddCircleFilled(h, r, IM_COL32(40, 110, 190, 220), 40);
        float off = std::clamp(v.pitch * 90.f * s, -r, r);
        ImVec2 dir(std::cos(v.roll) * r, std::sin(v.roll) * r);
        dl->AddLine(ImVec2(h.x - dir.x, h.y - dir.y + off), ImVec2(h.x + dir.x, h.y + dir.y + off), IM_COL32(150, 100, 50, 255), 6.f);
        dl->AddLine(ImVec2(h.x - 30 * s, h.y), ImVec2(h.x + 30 * s, h.y), IM_COL32(255, 210, 60, 255), 3.f);
        dl->AddCircle(h, r, IM_COL32(255, 255, 255, 80), 40, 2.f);
        if (v.stallWarn > 0 && v.airborne && std::fmod((float)ImGui::GetTime(), 0.6f) < 0.35f)
            ui::textCentered(dl, ui::font(ui::F_TITLE), 34.f * s, ImVec2(ds.x * 0.5f, ds.y * 0.22f), ui::kRed, "STALL");
        if (v.engineFail && std::fmod((float)ImGui::GetTime(), 0.5f) < 0.3f)
            ui::textCentered(dl, ui::font(ui::F_TITLE), 30.f * s, ImVec2(ds.x * 0.5f, ds.y * 0.27f), ui::kRed, "ENGINE FAILURE");
        ui::textCentered(dl, ui::font(ui::F_SMALL), 16.f * s, ImVec2(ds.x * 0.5f, ds.y - 24 * s), IM_COL32(220, 230, 240, 220),
                       "Shift/Ctrl throttle   W/S pitch   A/D roll   Q/C rudder   Space brakes   E exit");
    } else {
        std::snprintf(b, sizeof b, "%.0f", kmh);
        driveHUDGauge(dl, c, 80 * s, kmh / 140.f, g_drive == Truck ? "KM/H" : "KNOTS", b, ui::kAccent);
        if (g_drive != Raft) {
            std::snprintf(b, sizeof b, "%.0f%%", v.fuel * 100.f);
            driveHUDGauge(dl, ImVec2(c.x - 170 * s, c.y + 20 * s), 56 * s, v.fuel, "FUEL", b, v.fuel < 0.15f ? ui::kRed : ui::kGold);
        }
        if (g_drive == Truck) {
            ImVec2 rc(c.x - 170 * s, c.y - 120 * s);
            std::snprintf(b, sizeof b, "%s", v.gear == 0 ? "R" : std::to_string(v.gear).c_str());
            driveHUDGauge(dl, rc, 56 * s, v.rpm / 7000.f, v.manual ? "RPM  MANUAL" : "RPM  AUTO", b,
                          v.rpm > 6000.f ? ui::kRed : ui::kGreen);
        }
        ui::textCentered(dl, ui::font(ui::F_SMALL), 16.f * s, ImVec2(ds.x * 0.5f, ds.y - 24 * s), IM_COL32(220, 230, 240, 220),
                       g_drive == Truck ? (v.manual ? "W gas   S brake/reverse   A/D steer   Shift/Ctrl gear up/down   G automatic   Space handbrake   E exit"
                                                    : "W gas   S brake/reverse   A/D steer   Space handbrake   G manual gears   E exit")
                                        : "W/S throttle   A/D steer   E exit (when slow)");
    }
}
}  // namespace veh
