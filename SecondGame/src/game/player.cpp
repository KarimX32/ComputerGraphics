#include "game/townlife.h"
#include "game/player.h"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

#include "core/input.h"
#include "game/props.h"
#include "gfx/model.h"
#include "vehicles/vehicles.h"
#include "world/ocean.h"
#include "world/structures.h"
#include "world/vegetation.h"
#include "world/worldgen.h"

using glm::vec2;
using glm::vec3;

namespace {
constexpr float PI = 3.14159265f;
float wrapAngle(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
float approach(float cur, float target, float rate, float dt) { return cur + (target - cur) * (1.f - std::exp(-rate * dt)); }
}  // namespace

void Player::init(const Appearance& a) {
    rebuild(a);
    pouch.add(IT_PHONE);
}

void Player::rebuild(const Appearance& a) {
    look = a;
    body.build(a);
    auto list = characterAvatars(a.female);
    if (!list.empty()) avatar.load(list[(size_t)std::max(0, a.avatar) % list.size()]);
    updateAttachments();
}

// Humanoid bone convention (rest = identity, arms hanging down) mapped onto the Rocketbox rig so props
// authored for the procedural body follow the skinned one.
glm::mat4 Player::boneFrame(int b) const {
    if (!avatar.loaded()) return body.boneMatrix(b);
    static const char* names[B_COUNT] = {"pelvis",    "spine1",  "chest",      "neck",      "head",   "upperarm_r",
                                         "forearm_r", "hand_r",  "upperarm_l", "forearm_l", "hand_l", "thigh_r",
                                         "calf_r",    "foot_r",  "thigh_l",    "calf_l",    "foot_l"};
    glm::quat ref(1, 0, 0, 0);
    // Rocketbox rests in a T-pose: right arm along +X, left along -X (model faces -Z). Reference = arms down.
    if (b >= B_RUARM && b <= B_RHAND) ref = glm::angleAxis(-PI * 0.5f, vec3(0, 0, 1));
    if (b >= B_LUARM && b <= B_LHAND) ref = glm::angleAxis(PI * 0.5f, vec3(0, 0, 1));
    return glm::scale(glm::mat4(1), vec3(look.height)) * avatar.boneFrame(names[b], ref);
}

// Drives the skinned body from the player state: clips for locomotion / sitting / upper-body actions,
// procedural model-space overrides for swimming, diving, sleeping and driving.
void Player::driveAvatar(float dt) {
    if (!avatar.loaded()) return;
    static float clock = 0;
    float t = clock += dt;
    avatar.setLocomotion(state == PState::Walk ? speedNow : 0.f);
    switch (state) {
        case PState::Walk:
            avatar.play(crouch ? "crouch" : (needs.health < 25 && speedNow > 0.3f ? "injured" : "loco"), 0.25f);
            break;
        case PState::Seated:
            avatar.play("sit", 0.3f);
            avatar.addOverride("upperarm_r", glm::angleAxis(-0.9f, vec3(1, 0, 0)));
            avatar.addOverride("upperarm_l", glm::angleAxis(-0.9f, vec3(1, 0, 0)));
            break;
        case PState::Swim: {
            avatar.play("idle", 0.4f);
            float m = std::min(1.f, speedNow / 1.2f);
            float s = std::sin(t * 4.f);
            avatar.addOverride("pelvis", glm::angleAxis(-1.25f * m, vec3(1, 0, 0)));
            avatar.addOverride("upperarm_r", glm::angleAxis(-1.6f * m * (0.5f + 0.5f * s) - 0.4f * (1 - m) * s, vec3(1, 0, 0)));
            avatar.addOverride("upperarm_l", glm::angleAxis(-1.6f * m * (0.5f - 0.5f * s) + 0.4f * (1 - m) * s, vec3(1, 0, 0)));
            avatar.addOverride("thigh_r", glm::angleAxis(0.35f * std::sin(t * 7.f), vec3(1, 0, 0)));
            avatar.addOverride("thigh_l", glm::angleAxis(-0.35f * std::sin(t * 7.f), vec3(1, 0, 0)));
            break;
        }
        case PState::Dive: {
            avatar.play("idle", 0.4f);
            float m = std::min(1.f, speedNow / 1.0f);
            float k = std::sin(t * (3.f + 4.f * m));
            avatar.addOverride("pelvis", glm::angleAxis(-0.2f, vec3(1, 0, 0)));
            avatar.addOverride("upperarm_r", glm::angleAxis(-0.6f - 0.3f * m, vec3(1, 0, 0)));
            avatar.addOverride("upperarm_l", glm::angleAxis(-0.6f - 0.3f * m, vec3(1, 0, 0)));
            avatar.addOverride("thigh_r", glm::angleAxis((0.3f + 0.2f * m) * k, vec3(1, 0, 0)));
            avatar.addOverride("thigh_l", glm::angleAxis(-(0.3f + 0.2f * m) * k, vec3(1, 0, 0)));
            avatar.addOverride("calf_r", glm::angleAxis(0.25f + 0.2f * k, vec3(1, 0, 0)));
            avatar.addOverride("calf_l", glm::angleAxis(0.25f - 0.2f * k, vec3(1, 0, 0)));
            break;
        }
        case PState::Sleep:
        case PState::Lying:
            avatar.play("breathe", 0.5f);
            avatar.addOverride("pelvis", glm::angleAxis(PI * 0.5f, vec3(1, 0, 0)));
            break;
        default:
            break;
    }
    Anim u = body.upper();
    if (u == Anim::Eat || u == Anim::Drink) avatar.setUpperBody("drink", 0.15f);
    else if (u == Anim::Phone) avatar.setUpperBody("phone", 0.2f);
    else avatar.setUpperBody("", 0.25f);
    if (aiming && state == PState::Walk) {
        avatar.addOverride("upperarm_r", glm::angleAxis(-PI * 0.5f + camPitch, vec3(1, 0, 0)) * glm::angleAxis(0.35f, vec3(0, 1, 0)));
        avatar.addOverride("upperarm_l", glm::angleAxis(-PI * 0.5f + camPitch, vec3(1, 0, 0)) * glm::angleAxis(-0.6f, vec3(0, 1, 0)));
    }
    float rel = wrapAngle(camYaw - yaw);
    if (state == PState::Walk && std::abs(rel) < 1.9f && !aiming) avatar.addOverride("head", glm::angleAxis(rel * 0.5f, vec3(0, 1, 0)));
    avatar.update(dt);
    float low = std::min(avatar.boneModelPos("foot_r").y, avatar.boneModelPos("foot_l").y);
    bool crouching = state == PState::Walk && crouch;
    if (state == PState::Walk && !crouch && speedNow < 0.2f && crouchBlend < 0.01f)
        restFoot = restFoot < 0 ? low : restFoot + (low - restFoot) * std::min(1.f, dt * 2.f);
    crouchBlend += ((crouching ? 1.f : 0.f) - crouchBlend) * std::min(1.f, dt * 6.f);
    float ref = restFoot < 0 ? 0.09f : restFoot;
    avatarDrop = crouchBlend > 0.01f && state == PState::Walk ? std::max(0.f, low - ref) * look.height : 0.f;
}

void Player::setOutfit(Outfit o) {
    if (look.outfit == o) return;
    look.outfit = o;
    body.build(look);
}

void Player::teleport(const vec3& p, float y) {
    pos = p;
    vel = vec3(0);
    yaw = y;
    camYaw = y;
    state = PState::Walk;
    pivotInit_ = false;
}

glm::mat4 Player::model() const {
    float s = look.height * (look.female ? 0.94f : 1.f);
    glm::mat4 m = glm::translate(glm::mat4(1), pos - vec3(0, avatarDrop, 0)) * glm::rotate(glm::mat4(1), yaw, vec3(0, 1, 0));
    if (state == PState::Dive && std::abs(divePitch) > 1e-3f) {
        vec3 hip(0, 0.98f * s, 0);
        m = m * glm::translate(glm::mat4(1), hip) * glm::rotate(glm::mat4(1), divePitch, vec3(1, 0, 0)) * glm::translate(glm::mat4(1), -hip);
    }
    return m;
}

vec3 Player::head() const { return vec3(model() * glm::vec4(vec3(boneFrame(B_HEAD)[3]) + vec3(0, 0.1f, 0), 1)); }
vec3 Player::handPos() const { return vec3(model() * boneFrame(B_RHAND) * glm::vec4(0, -0.08f, 0, 1)); }
vec3 Player::aimDir() const {
    return glm::normalize(vec3(-std::sin(camYaw) * std::cos(camPitch), std::sin(camPitch), -std::cos(camYaw) * std::cos(camPitch)));
}
vec3 Player::aimOrigin() const { return head(); }

// ---------------------------------------------------------------------------------------------
void Player::update(float dt, float gameMinutes, const Vegetation* veg, bool in) {
    dt = std::min(dt, 0.05f);
    waterY = ocean().heightAt(pos.x, pos.z);
    groundY = world::height(pos.x, pos.z);
    float floor = structures::floorHeight(pos.x, pos.z, pos.y + 0.45f);
    float ground = std::max(groundY, floor);

    // ---- input ----
    vec3 camF(-std::sin(camYaw), 0, -std::cos(camYaw)), camR(std::cos(camYaw), 0, -std::sin(camYaw));
    vec3 wish(0);
    bool jump = false, down = false, up = false;
    if (in) {
        if (input::down(GLFW_KEY_W)) wish += camF;
        if (input::down(GLFW_KEY_S)) wish -= camF;
        if (input::down(GLFW_KEY_D)) wish += camR;
        if (input::down(GLFW_KEY_A)) wish -= camR;
        sprint = input::down(GLFW_KEY_LEFT_SHIFT) && needs.energy > 5.f;
        if (input::pressed(GLFW_KEY_C) && state == PState::Walk) crouch = !crouch;
        jump = input::pressed(GLFW_KEY_SPACE);
        up = input::down(GLFW_KEY_SPACE);
        down = input::down(GLFW_KEY_C) || input::down(GLFW_KEY_LEFT_CONTROL);
        aiming = input::mouseDown(GLFW_MOUSE_BUTTON_RIGHT) &&
                 (equipped == IT_RIFLE || equipped == IT_SPEARGUN || equipped == IT_BOW || equipped == IT_SPEAR || equipped == IT_DETECTOR);
        if (input::pressed(GLFW_KEY_V)) firstPerson = !firstPerson;
    } else {
        sprint = false;
        aiming = false;
    }
    if (glm::length(wish) > 0) wish = glm::normalize(wish);

    switch (state) {
        case PState::Walk: {
            float maxSpeed = crouch ? 1.5f : sprint ? 6.4f : 4.0f;
            if (aiming) maxSpeed = std::min(maxSpeed, 1.8f);
            if (needs.energy < 10) maxSpeed *= 0.7f;
            if (needs.health < 25) maxSpeed *= 0.75f;
            vec3 target = wish * maxSpeed;
            float accel = grounded ? 11.f : 2.f;
            vel.x = approach(vel.x, target.x, accel, dt);
            vel.z = approach(vel.z, target.z, accel, dt);
            vel.y -= 19.f * dt;
            if (grounded && jump && !crouch) {
                vel.y = 5.6f;
                grounded = false;
            }
            pos += vel * dt;
            collide(veg);
            float g2 = std::max(world::height(pos.x, pos.z), structures::floorHeight(pos.x, pos.z, pos.y + 0.45f));
            if (pos.y <= g2 + (grounded ? 0.35f : 0.f) && vel.y <= 0.1f) {
                if (!grounded && vel.y < -11.f) {
                    landedHard = std::min(1.f, (-vel.y - 11.f) / 8.f);
                    needs.health -= landedHard * 40.f;
                }
                pos.y = g2;
                vel.y = 0;
                grounded = true;
            } else if (pos.y > g2 + 0.35f) {
                grounded = false;
            }
            // face movement (or the camera while aiming)
            vec2 hv(vel.x, vel.z);
            speedNow = glm::length(hv);
            if (aiming || firstPerson) yaw = wrapAngle(yaw + wrapAngle(camYaw - yaw) * std::min(1.f, dt * 14.f));
            else if (speedNow > 0.3f && glm::length(wish) > 0) {
                float ty = std::atan2(-wish.x, -wish.z);
                float d = wrapAngle(ty - yaw);
                yaw = wrapAngle(yaw + d * std::min(1.f, dt * 10.f));
                body.lean = std::clamp(d * 2.f, -1.f, 1.f) * std::min(1.f, speedNow / 4.f);
            } else body.lean = approach(body.lean, 0, 6, dt);
            // deep water -> swim
            float depthHere = waterY - ground;
            if (depthHere > 1.35f && pos.y < waterY - 1.15f) {
                state = PState::Swim;
                crouch = false;
                vel.y = 0;
            }
            body.speed = speedNow;
            if (!grounded && vel.y < -3.f && pos.y > g2 + 1.0f) body.play(Anim::Fall, 0.3f);
            else if (!grounded && vel.y > 0) body.play(Anim::Jump, 0.1f);
            else body.play(crouch ? Anim::Crouch : Anim::Locomotion, 0.2f);
            break;
        }
        case PState::Swim: {
            float maxSpeed = (wearFins ? 2.1f : 1.4f) * (sprint ? 1.5f : 1.f);
            vec3 target = wish * maxSpeed;
            vel.x = approach(vel.x, target.x, 3.f, dt);
            vel.z = approach(vel.z, target.z, 3.f, dt);
            vel.y = 0;
            pos += vel * dt;
            collide(veg);
            waterY = ocean().heightAt(pos.x, pos.z);
            pos.y = approach(pos.y, waterY - 1.22f, 8.f, dt);
            speedNow = glm::length(vec2(vel.x, vel.z));
            if (speedNow > 0.2f && glm::length(wish) > 0)
                yaw = wrapAngle(yaw + wrapAngle(std::atan2(-wish.x, -wish.z) - yaw) * std::min(1.f, dt * 4.f));
            body.speed = speedNow;
            body.play(Anim::Swim, 0.5f);
            float gnd = std::max(world::height(pos.x, pos.z), structures::floorHeight(pos.x, pos.z, pos.y + 1.2f));
            if (waterY - gnd < 1.2f) {  // shallow: stand up
                state = PState::Walk;
                pos.y = std::max(pos.y, gnd);
                grounded = true;
            }
            if (down && in) {
                state = PState::Dive;
                vel.y = -1.0f;
            }
            needs.breath = std::min(1.f, needs.breath + dt * 0.25f);
            break;
        }
        case PState::Dive: {
            float maxSpeed = (wearFins ? 2.3f : 1.3f) * (sprint ? 1.45f : 1.f);
            vec3 f3 = aimDir();
            vec3 w3(0);
            if (in) {
                if (input::down(GLFW_KEY_W)) w3 += f3;
                if (input::down(GLFW_KEY_S)) w3 -= f3;
                if (input::down(GLFW_KEY_D)) w3 += camR;
                if (input::down(GLFW_KEY_A)) w3 -= camR;
                if (up) w3.y += 1;
                if (down) w3.y -= 1;
            }
            if (glm::length(w3) > 0) w3 = glm::normalize(w3);
            vec3 target = w3 * maxSpeed + vec3(0, 0.12f, 0);  // slight buoyancy
            vel = glm::mix(vel, target, 1.f - std::exp(-2.5f * dt));
            pos += vel * dt;
            collide(veg);
            float gnd = std::max(world::height(pos.x, pos.z), structures::floorHeight(pos.x, pos.z, pos.y + 1.2f));
            if (pos.y < gnd - 0.55f) {
                pos.y = gnd - 0.55f;
                vel.y = std::max(vel.y, 0.f);
            }
            waterY = ocean().heightAt(pos.x, pos.z);
            speedNow = glm::length(vel);
            vec2 hv(vel.x, vel.z);
            if (glm::length(hv) > 0.15f) yaw = wrapAngle(yaw + wrapAngle(std::atan2(-hv.x, -hv.y) - yaw) * std::min(1.f, dt * 3.f));
            if (aiming) yaw = wrapAngle(yaw + wrapAngle(camYaw - yaw) * std::min(1.f, dt * 8.f));
            float tp = speedNow > 0.2f ? std::atan2(vel.y, glm::length(hv) + 1e-3f) : 0.f;
            if (aiming) tp = camPitch;
            divePitch = approach(divePitch, std::clamp(tp, -1.2f, 1.2f) * 0.8f, 3.f, dt);
            body.speed = speedNow;
            body.aimPitch = aiming ? 0.f : 0.f;
            body.play(Anim::Dive, 0.5f);
            if (pos.y + 0.98f > waterY - 0.2f && vel.y >= -0.05f) {  // surfaced
                state = PState::Swim;
                divePitch = 0;
                pos.y = waterY - 1.22f;
            }
            if (waterY - gnd < 1.0f) {
                state = PState::Walk;
                divePitch = 0;
            }
            // air
            if (wearScuba && needs.tankAir > 0) needs.tankAir = std::max(0.f, needs.tankAir - dt);
            else needs.breath = std::max(0.f, needs.breath - dt / 50.f);
            if (needs.breath <= 0 && !(wearScuba && needs.tankAir > 0)) needs.health -= dt * 8.f;
            break;
        }
        case PState::Seated: {
            float s = look.height * (look.female ? 0.94f : 1.f);
            pos = seatPos - vec3(0, 0.98f * s, 0);
            yaw = seatYaw;
            body.speed = 0;
            body.play(Anim::Sit, 0.3f);
            speedNow = 0;
            break;
        }
        case PState::Sleep:
            body.play(Anim::Sleep, 0.6f);
            break;
        case PState::Lying:
            body.play(Anim::Unconscious, 0.f);
            break;
        case PState::Cutscene:
            break;
    }
    if (state != PState::Dive && state != PState::Swim) divePitch = 0;
    if (inWater()) needs.wet = 1.f;
    pos.x = std::clamp(pos.x, -world::kWorldHalf + 10, world::kWorldHalf - 10);
    pos.z = std::clamp(pos.z, -world::kWorldHalf + 10, world::kWorldHalf - 10);

    // ---- upper body by equipped item ----
    Anim up2 = Anim::None;
    if (state == PState::Walk || state == PState::Dive || state == PState::Swim) {
        switch (equipped) {
            case IT_DETECTOR: up2 = state == PState::Walk ? Anim::HoldDetector : Anim::None; break;
            case IT_ROD: up2 = state == PState::Walk ? Anim::HoldRod : Anim::None; break;
            case IT_RIFLE: up2 = aiming ? Anim::AimRifle : Anim::None; break;
            case IT_SPEARGUN: up2 = aiming ? Anim::AimSpear : Anim::None; break;
            case IT_SPEAR: up2 = aiming ? Anim::AimSpear : Anim::None; break;
            default: break;
        }
    }
    if (state == PState::Seated) up2 = Anim::Steer;
    if (body.upper() == Anim::Eat || body.upper() == Anim::Drink || body.upper() == Anim::Cast || body.upper() == Anim::Phone ||
        body.upper() == Anim::Chop) {
        // one-shots / held states are driven by game code; let them finish
        if ((body.upper() == Anim::Eat || body.upper() == Anim::Drink) && body.upperTime() > 1.6f) body.playUpper(up2);
        if (body.upper() == Anim::Cast && body.upperTime() > 1.1f) body.playUpper(up2);
    } else {
        body.playUpper(up2);
    }
    body.aimPitch = aiming ? camPitch : 0.f;
    // head looks where the camera looks (third person)
    float rel = wrapAngle(camYaw - yaw);
    body.lookYaw = (state == PState::Walk && std::abs(rel) < 1.9f && !aiming) ? rel * 0.6f : approach(body.lookYaw, 0, 5, dt);
    body.lookPitch = (state == PState::Walk && !aiming) ? camPitch * 0.5f : 0.f;
    body.wetness = std::max(needs.wet, 0.f);
    needs.wet = std::max(0.f, needs.wet - dt / 240.f);
    body.update(dt);
    driveAvatar(dt);
    updateAttachments();
    needsTick(dt, gameMinutes);
    cameraShake = std::max(0.f, cameraShake - dt * 2.f);
    landedHard = std::max(0.f, landedHard - dt * 2.f);
}

// Horizontal pushes out of building boxes + tree trunks.
void Player::collide(const Vegetation* veg) {
    const float R = 0.32f;
    float lo = pos.y + 0.42f, hi = pos.y + 1.75f;
    if (state == PState::Dive || state == PState::Swim) {
        lo = pos.y + 0.6f;
        hi = pos.y + 1.4f;
    }
    static std::vector<structures::Box> boxes;
    boxes.clear();
    structures::collidersNear(vec3(pos.x - 1.5f, lo, pos.z - 1.5f), vec3(pos.x + 1.5f, hi, pos.z + 1.5f), boxes);
    for (int iter = 0; iter < 2; ++iter)
        for (auto& b : boxes) {
            if (b.max.y < lo || b.min.y > hi) continue;
            float cx = std::clamp(pos.x, b.min.x, b.max.x), cz = std::clamp(pos.z, b.min.z, b.max.z);
            vec2 d(pos.x - cx, pos.z - cz);
            float l = glm::length(d);
            if (l >= R) continue;
            if (l < 1e-4f) {
                // centre inside: push out along the shortest axis
                float px0 = pos.x - b.min.x, px1 = b.max.x - pos.x, pz0 = pos.z - b.min.z, pz1 = b.max.z - pos.z;
                float m = std::min({px0, px1, pz0, pz1});
                if (m == px0) pos.x = b.min.x - R;
                else if (m == px1) pos.x = b.max.x + R;
                else if (m == pz0) pos.z = b.min.z - R;
                else pos.z = b.max.z + R;
                continue;
            }
            vec2 n = d / l;
            pos.x = cx + n.x * R;
            pos.z = cz + n.y * R;
            float vn = vel.x * n.x + vel.z * n.y;
            if (vn < 0) {
                vel.x -= vn * n.x;
                vel.z -= vn * n.y;
            }
        }
    veh::pushOut(pos, vel, R, lo, hi);
    townlife::pushOut(pos, vel, R, lo, hi);  // traffic and pedestrians  // parked truck, trailer, boat, plane are solid
    if (veg) {
        static std::vector<TreeInstance> trees;
        trees.clear();
        veg->query(vec2(pos.x, pos.z), 3.f, trees);
        for (auto& t : trees) {
            if (!veg->solid(t.species)) continue;
            float tr = veg->trunkRadius(t.species) * t.scale + R;
            vec2 d(pos.x - t.pos.x, pos.z - t.pos.z);
            float l = glm::length(d);
            if (l < tr && l > 1e-4f) {
                vec2 n = d / l;
                pos.x = t.pos.x + n.x * tr;
                pos.z = t.pos.z + n.y * tr;
            }
        }
    }
    // steep terrain: don't walk up cliffs
    if (state == PState::Walk) {
        vec3 n = world::normal(pos.x, pos.z, 0.8f);
        if (n.y < 0.62f && grounded) {
            pos.x += n.x * 0.05f;
            pos.z += n.z * 0.05f;
        }
    }
}

void Player::needsTick(float dt, float gm) {
    // gm = game minutes this frame. Pacing modelled on The Long Dark (thirst ~50%/day, hunger ~25-40%/day):
    // at the default 1 game-min per real second (24 real min per game day) the player drinks roughly every
    // 25 real minutes and eats every ~30, a sprint or a swim costs a little more, never a constant chore.
    float act = 1.f;
    if (sprint && speedNow > 4.5f) act = 1.6f;
    if (inWater()) act = 1.4f;
    if (state == PState::Sleep) act = 0.5f;
    float heat = needs.temp > 37.6f ? 1.3f : 1.f;
    needs.hunger = std::max(0.f, needs.hunger - gm * (40.f / 1440.f) * act);
    needs.thirst = std::max(0.f, needs.thirst - gm * (50.f / 1440.f) * act * heat);
    if (state == PState::Sleep) needs.energy = std::min(100.f, needs.energy + gm * (100.f / 480.f));  // 8 h sleep = full
    else needs.energy = std::max(0.f, needs.energy - gm * (100.f / 1800.f) * (act > 1.f ? 1.25f : 1.f));  // ~30 h awake
    if (state != PState::Dive) needs.breath = std::min(1.f, needs.breath + dt * 0.3f);
    // starvation / dehydration (TLD: condition -25%/day starving, -50%/day dehydrated) / bleeding / sickness
    if (needs.hunger <= 0) needs.health -= gm * (25.f / 1440.f);
    if (needs.thirst <= 0) needs.health -= gm * (50.f / 1440.f);
    needs.health -= needs.bleeding * dt;
    needs.bleeding = std::max(0.f, needs.bleeding - dt * 0.02f);
    if (needs.sickness > 0) {
        needs.sickness = std::max(0.f, needs.sickness - gm * 0.004f);
        needs.health -= gm * 0.05f * needs.sickness;
        needs.thirst = std::max(0.f, needs.thirst - gm * 0.05f * needs.sickness);
    }
    // regen when cared for
    if (needs.hunger > 40 && needs.thirst > 40 && needs.bleeding <= 0 && needs.sickness < 0.2f)
        needs.health = std::min(100.f, needs.health + gm * (state == PState::Sleep ? 0.3f : 0.06f));
    needs.health = std::clamp(needs.health, 0.f, 100.f);
}

void Player::updateAttachments() {
    body.attachments.clear();
    auto add = [&](const Mesh* m, int bone, glm::mat4 off) {
        Humanoid::Attachment a;
        a.mesh = m;
        a.bone = bone;
        a.offset = off;
        a.world = true;
        body.attachments.push_back(a);
    };
    // items use their real model when one exists
    auto addItem = [&](int id, int bone, glm::mat4 off) {
        glm::mat4 fit;
        if (const Model* m = props::itemModel(id, &fit)) {
            Humanoid::Attachment a;
            a.model = m;
            a.bone = bone;
            a.offset = off * fit;
            body.attachments.push_back(a);
        } else
            add(props::item(id), bone, off);
    };
    float s = look.height * (look.female ? 0.94f : 1.f);
    if (equipped != IT_NONE && state != PState::Seated && state != PState::Sleep && state != PState::Lying) {
        if (equipped == IT_RIFLE && !aiming) {
            // slung on the back
            addItem(IT_RIFLE, B_CHEST,
                glm::translate(glm::mat4(1), vec3(0.f, 0.1f, 0.16f) * s) * glm::rotate(glm::mat4(1), 1.2f, vec3(0, 0, 1)) *
                    glm::rotate(glm::mat4(1), PI * 0.5f, vec3(0, 1, 0)));
        } else if (equipped == IT_RIFLE) {
            // shouldered: stock at the right shoulder, pointing along the chest's forward
            addItem(IT_RIFLE, B_CHEST, glm::translate(glm::mat4(1), vec3(0.13f, 0.16f, -0.2f) * s) * glm::rotate(glm::mat4(1), -0.12f, vec3(0, 1, 0)));
        } else {
            addItem(equipped, B_RHAND, props::handOffset(equipped));
        }
    }
    if (wearScuba && (inWater() || equipped == IT_SPEARGUN))
        add(props::item(IT_SCUBA), B_CHEST, glm::translate(glm::mat4(1), vec3(0, 0.02f, 0.2f) * s));
    if (wearFins && inWater()) {
        add(props::get("fin"), B_RFOOT, glm::translate(glm::mat4(1), vec3(0, -0.04f, -0.05f) * s));
        add(props::get("fin"), B_LFOOT, glm::translate(glm::mat4(1), vec3(0, -0.04f, -0.05f) * s));
    }
    if (wearFins && state == PState::Dive)
        add(props::item(IT_MASKFINS), B_HEAD, glm::translate(glm::mat4(1), vec3(0, 0.11f, -0.1f) * s));
}

void Player::submit(RenderList& list) const {
    if (hidden) return;
    if (firstPerson && state != PState::Seated) {
        // first person: only the held item, in front of the camera (drawn by game code); body hidden
        return;
    }
    if (avatar.loaded()) {
        glm::mat4 M = model();
        if (state == PState::Sleep || state == PState::Lying) M = M * glm::translate(glm::mat4(1), vec3(0, -0.8f * look.height, 0));
        avatar.submit(list, M * glm::scale(glm::mat4(1), vec3(look.height)));
        for (const Humanoid::Attachment& a : body.attachments) {
            if (a.visible && a.model) {
                a.model->submit(list, M * boneFrame(a.bone) * a.offset, 0);
                continue;
            }
            if (!a.visible || !a.mesh) continue;
            DrawItem d;
            d.mesh = a.mesh;
            d.model = M * boneFrame(a.bone) * a.offset;
            d.mat = a.mat;
            d.world = a.world;
            list.items.push_back(d);
        }
    } else {
        body.submit(list, model());
    }
    if (flashlightOn) {
        vec3 hp = handPos();
        vec3 d = aimDir();
        list.lights.push_back({glm::vec4(hp + d * 0.2f, 28.f), glm::vec4(1.f, 0.95f, 0.85f, 30.f), glm::vec4(d, std::cos(0.38f))});
    }
}

// ---------------------------------------------------------------------------------------------
void Player::updateCamera(Camera& cam, float dt, bool in) {
    if (in) {
        glm::vec2 md = input::mouseDelta();
        float sens = aiming ? 0.0013f : 0.0024f;
        camYaw = wrapAngle(camYaw - md.x * sens);
        camPitch = std::clamp(camPitch - md.y * sens, -1.35f, 1.25f);
        float sc = input::scroll();
        if (sc != 0 && !aiming) camDist = std::clamp(camDist - sc * 0.5f, 1.4f, 9.f);
    }
    float s = look.height * (look.female ? 0.94f : 1.f);
    vec3 pivot;
    if (state == PState::Dive || state == PState::Swim) pivot = vec3(model() * glm::vec4(vec3(boneFrame(B_NECK)[3]), 1)) + vec3(0, 0.25f, 0);
    else if (state == PState::Seated) pivot = seatPos + vec3(0, 0.9f, 0);
    else pivot = pos + vec3(0, (crouch ? 1.15f : 1.62f) * s, 0);
    if (!pivotInit_) {
        pivotSmooth_ = pivot;
        pivotInit_ = true;
    }
    pivotSmooth_ = glm::mix(pivotSmooth_, pivot, 1.f - std::exp(-18.f * dt));
    vec3 f = aimDir();
    vec3 r(std::cos(camYaw), 0, -std::sin(camYaw));

    if (firstPerson && state != PState::Seated) {
        cam.pos = head() + f * 0.12f;
        cam.yaw = camYaw;
        cam.pitch = camPitch;
        cam.fov = glm::mix(cam.fov, aiming ? 0.75f : 1.2f, 1.f - std::exp(-10 * dt));
        return;
    }
    float want = aiming ? 1.35f : camDist;
    if (state == PState::Seated) want = std::max(camDist, 6.5f);
    vec3 shoulder = aiming ? r * 0.45f + vec3(0, 0.05f, 0) : r * 0.25f;
    // Collision (GTA-style): sphere-cast = ray against colliders inflated by the camera radius, from the
    // character's head out to the shoulder point, then back to the desired distance. Pull in instantly,
    // ease back out.
    const float R = 0.32f;
    static std::vector<structures::Box> boxes;
    auto castRay = [&](vec3 o, vec3 d, float maxT) {
        float best = maxT;
        vec3 e = o + d * maxT;
        boxes.clear();
        structures::collidersNear(glm::min(o, e) - vec3(R + 0.1f), glm::max(o, e) + vec3(R + 0.1f), boxes);
        for (auto& b : boxes) {
            vec3 mn = b.min - vec3(R), mx = b.max + vec3(R);
            float t0 = 0.f, t1 = best;
            bool miss = false;
            for (int a = 0; a < 3 && !miss; ++a) {
                if (std::abs(d[a]) < 1e-6f) {
                    if (o[a] < mn[a] || o[a] > mx[a]) miss = true;
                    continue;
                }
                float ta = (mn[a] - o[a]) / d[a], tb = (mx[a] - o[a]) / d[a];
                if (ta > tb) std::swap(ta, tb);
                t0 = std::max(t0, ta);
                t1 = std::min(t1, tb);
                if (t0 > t1) miss = true;
            }
            if (!miss && t0 < best) best = t0;  // t0 == 0: the start point is already inside -> stay at the start
        }
        for (float t = 0.1f; t < best; t += 0.1f) {  // terrain
            vec3 p = o + d * t;
            if (p.y < world::height(p.x, p.z) + R) {
                best = std::max(0.f, t - 0.1f);
                break;
            }
        }
        return best;
    };
    float sl = glm::length(shoulder);
    vec3 origin = pivotSmooth_;
    if (sl > 0.01f) origin += shoulder * (castRay(pivotSmooth_, shoulder / sl, sl) / sl);
    float dist = std::max(0.15f, castRay(origin, -f, want));
    // indoors (house, caves): the ceiling is not a collider, so stop the boom before it reaches it
    for (const structures::Box& b : structures::interiors())
        if (pos.x > b.min.x && pos.x < b.max.x && pos.z > b.min.z && pos.z < b.max.z && pos.y > b.min.y - 0.5f && pos.y < b.max.y) {
            float ceilY = b.max.y - 0.3f;
            if (-f.y > 0.01f) dist = std::max(0.15f, std::min(dist, (ceilY - origin.y) / -f.y));
            break;
        }
    camDistSmooth_ = dist < camDistSmooth_ ? dist : glm::mix(camDistSmooth_, dist, 1.f - std::exp(-3.f * dt));
    cam.pos = origin - f * camDistSmooth_;
    // don't let the camera sit right at the water surface (looks broken)
    float wy = ocean().heightAt(cam.pos.x, cam.pos.z);
    if (std::abs(cam.pos.y - wy) < 0.18f) cam.pos.y = wy + (state == PState::Dive ? -0.18f : 0.18f);
    cam.yaw = camYaw;
    cam.pitch = camPitch;
    cam.roll = 0;
    float targetFov = aiming ? 0.8f : (sprint && speedNow > 5.f ? 1.25f : 1.134f);
    cam.fov = glm::mix(cam.fov, targetFov, 1.f - std::exp(-8 * dt));
    if (cameraShake > 0) {
        float t = (float)glfwGetTime();
        cam.pos += vec3(std::sin(t * 41.f), std::sin(t * 37.f + 1.f), std::sin(t * 29.f + 2.f)) * 0.06f * cameraShake;
        cam.roll = std::sin(t * 23.f) * 0.03f * cameraShake;
    }
}
