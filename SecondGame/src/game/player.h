#pragma once
#include <cmath>
#include <glm/glm.hpp>

#include "actors/character.h"
#include "actors/humanoid.h"
#include "game/items.h"
#include "gfx/camera.h"
#include "render/renderer.h"

class Vegetation;

enum class PState { Walk, Swim, Dive, Seated, Sleep, Lying, Cutscene };

struct Needs {
    float hunger = 80, thirst = 80, energy = 85;  // 0..100 (100 = satisfied)
    float health = 100;
    float temp = 37.f;      // body temperature (island)
    float breath = 1.f;     // lungs 0..1 (freediving)
    float tankAir = 300.f;  // scuba seconds
    float sickness = 0;     // 0..1 (food poisoning)
    float bleeding = 0;     // hp per second
    float wet = 0;          // 0..1
};

// Third-person player: movement/physics (terrain + building boxes + tree trunks), swimming and
// freediving/scuba, orbit camera with collision, needs, equipment visuals.
class Player {
public:
    void init(const Appearance& a);
    void rebuild(const Appearance& a);  // character creator / outfit change
    // `input`: false while menus/phone/cutscenes take the controls.
    void update(float dt, float gameMinutes, const Vegetation* veg, bool input);
    void updateCamera(Camera& cam, float dt, bool input);
    void submit(RenderList& list) const;
    void teleport(const glm::vec3& p, float yaw);
    glm::mat4 model() const;

    // queries
    bool underwater() const { return state == PState::Dive; }
    bool inWater() const { return state == PState::Swim || state == PState::Dive; }
    glm::vec3 head() const;            // world position of the head
    glm::vec3 handPos() const;         // world position of the right hand
    glm::vec3 forward() const { return {-std::sin(yaw), 0, -std::cos(yaw)}; }
    glm::vec3 aimDir() const;          // camera forward (where the crosshair points)
    glm::vec3 aimOrigin() const;
    float depth() const { return waterY - (pos.y + 1.5f); }
    void setOutfit(Outfit o);

    Humanoid body;      // procedural rig: gameplay bones, fallback mesh
    Character avatar;   // Rocketbox skinned body that is actually drawn
    void driveAvatar(float dt);
    // foot grounding for the crouch: the Rocketbox crouch clip bends the knees without lowering the hips,
    // so the body is dropped until the feet are back at their standing height
    float avatarDrop = 0, crouchBlend = 0, restFoot = -1.f;
    glm::mat4 boneFrame(int humanoidBone) const;  // model space, Humanoid bone convention
    Appearance look;
    glm::vec3 pos{0}, vel{0};
    float yaw = 0;
    PState state = PState::Walk;
    bool grounded = true, crouch = false, sprint = false, aiming = false, firstPerson = false;
    float camYaw = 0, camPitch = -0.15f, camDist = 3.4f;
    float speedNow = 0;
    float waterY = -100, groundY = 0;
    Needs needs;
    Inventory pouch{"Pouch", 12, 22.f};
    Inventory trashBag{"Trash Bag", 4, 6.f};
    int money = 0;
    int equipped = IT_NONE;
    bool wearScuba = false, wearFins = false, flashlightOn = false;
    bool hidden = false;          // e.g. inside a vehicle
    float divePitch = 0;
    float fov = 1.134f;
    glm::vec3 seatPos{0};         // Seated: world position of the hips
    float seatYaw = 0;
    float fallSpeed = 0;
    float landedHard = 0;         // set on hard landings (for fx)
    float cameraShake = 0;

private:
    void collide(const Vegetation* veg);
    void needsTick(float dt, float gameMinutes);
    void updateAttachments();
    float camDistSmooth_ = 3.4f;
    glm::vec3 pivotSmooth_{0};
    bool pivotInit_ = false;
};
