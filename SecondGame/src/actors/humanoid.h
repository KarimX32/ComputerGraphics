#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

#include "gfx/mesh.h"
#include "render/renderer.h"

// Procedural, smooth-skinned humanoid used for the player, the friend and every NPC.
// The body is lofted from elliptical rings along a 17-bone skeleton (vertex weights blend
// across joints), split into material slots (skin, top, bottom, shoes, hair, eyes, dark) so the
// character creator can recolour parts without rebuilding. All animation is procedural:
// pose functions per state + layered blending + automatic foot grounding.
enum Bone {
    B_HIPS, B_SPINE, B_CHEST, B_NECK, B_HEAD,
    B_RUARM, B_RFARM, B_RHAND, B_LUARM, B_LFARM, B_LHAND,
    B_RTHIGH, B_RSHIN, B_RFOOT, B_LTHIGH, B_LSHIN, B_LFOOT,
    B_COUNT
};

enum class Anim {
    None,
    Locomotion,   // idle/walk/run by speed
    Crouch,       // crouch idle/walk by speed
    Jump,
    Fall,
    Swim,         // surface: tread (speed 0) .. freestyle
    Dive,         // underwater: hover .. flutter kick
    Dig,
    Pickup,
    Sit,          // driving / chair
    Sleep,
    Unconscious,  // lying on the beach (crash)
    Dead,
    Wave,
    Argue,
    // upper-body overlays
    HoldDetector,
    AimRifle,
    AimSpear,
    HoldRod,
    Cast,
    Eat,
    Drink,
    Chop,
    Carry,
    Phone,
    Steer,
};

enum class Outfit { Casual, Shorts, Wetsuit, Hunting, Pilot };

struct Appearance {
    bool female = false;
    int skinTone = 2;    // 0..5
    int hairStyle = 1;   // 0 bald, 1 short, 2 buzz, 3 long, 4 ponytail, 5 bun
    int hairColor = 1;   // 0..5
    int topColor = 0;    // palette index
    int bottomColor = 0;
    Outfit outfit = Outfit::Casual;
    float height = 1.f;  // scale
    float build = 1.f;   // girth 0.85..1.2
    int avatar = 0;      // index into characterAvatars(female) (Rocketbox body)
};

namespace palette {
glm::vec3 skin(int i);
glm::vec3 hair(int i);
glm::vec3 cloth(int i);
constexpr int kSkin = 6, kHair = 6, kCloth = 12;
}  // namespace palette

struct Pose {
    glm::quat rot[B_COUNT];
    glm::vec3 rootOffset{0};
    glm::quat rootRot{1, 0, 0, 0};
    bool grounded = true;  // auto-drop the root so the lowest foot touches y = 0
    Pose() {
        for (auto& q : rot) q = glm::quat(1, 0, 0, 0);
    }
};

class Humanoid {
public:
    enum Slot { S_SKIN, S_TOP, S_BOTTOM, S_SHOES, S_HAIR, S_EYE, S_DARK, S_COUNT };

    void build(const Appearance& a);
    const Appearance& appearance() const { return look_; }

    // ---- animation control ----
    void play(Anim a, float fade = 0.25f);       // base layer
    void playUpper(Anim a, float fade = 0.2f);   // arms/torso overlay (Anim::None clears)
    Anim base() const { return base_; }
    Anim upper() const { return upper_; }
    float baseTime() const { return baseT_; }    // seconds since play()
    float upperTime() const { return upperT_; }
    float speed = 0.f;                           // m/s, drives locomotion/swim cycles
    float lookYaw = 0.f, lookPitch = 0.f;        // head look (radians, local)
    float aimPitch = 0.f;                        // bends torso for aiming
    float lean = 0.f;                            // turning lean
    void update(float dt);

    // ---- rendering ----
    void submit(RenderList& list, const glm::mat4& world, bool castShadow = true) const;
    glm::mat4 boneMatrix(int b) const { return global_[b]; }  // model space, posed
    glm::vec3 bonePos(int b) const { return glm::vec3(global_[b][3]); }
    // A point in a bone's local frame (bind-pose orientation) -> model space.
    glm::vec3 boneLocal(int b, const glm::vec3& p) const;

    struct Attachment {
        const Mesh* mesh = nullptr;
        const class Model* model = nullptr;  // real item model (drawn instead of mesh when set)
        Material mat;
        int bone = B_RHAND;
        glm::mat4 offset{1.f};
        bool visible = true;
        bool world = true;  // WorldVertex prop mesh (props::*)
    };
    std::vector<Attachment> attachments;
    glm::vec3 tint[S_COUNT];
    float wetness = 0.f;  // darkens/glosses clothes after swimming

private:
    Pose poseFor(Anim a, float t, float phase) const;
    void ground(Pose& p) const;
    void computeGlobals(const Pose& p, glm::mat4* out) const;

    Appearance look_;
    Mesh mesh_[S_COUNT];
    glm::vec3 bind_[B_COUNT];
    glm::mat4 global_[B_COUNT];
    glm::mat4 skin_[B_COUNT];
    Anim base_ = Anim::Locomotion, prevBase_ = Anim::Locomotion, upper_ = Anim::None, prevUpper_ = Anim::None;
    float baseT_ = 0, prevBaseT_ = 0, upperT_ = 0, prevUpperT_ = 0;
    float baseFade_ = 1, baseFadeLen_ = 0.25f, upperFade_ = 1, upperFadeLen_ = 0.2f;
    float phase_ = 0, time_ = 0;
};

extern const int kBoneParent[B_COUNT];
