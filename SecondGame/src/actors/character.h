#pragma once
// Skinned characters (Microsoft Rocketbox avatars + animals) with an ozz-animation style runtime:
//   sample (per clip, per joint local TRS)  ->  blend (weighted, sign-aligned quaternion sum, per-joint
//   masks for upper-body layers)  ->  local-to-model (parents first)  ->  procedural overrides
//   (model-space rotations about a joint, for swim/dive/drive/sleep poses)  ->  skinning palette.
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>
#include <string>
#include <vector>

#include "gfx/mesh.h"
#include "render/renderer.h"

struct SkinnedModel;
struct AnimClip;

class Character {
public:
    // "Male_Adult_01", "Female_Adult_02", "Pilot_Male_01", "animals/Deer_Roe_Tabby_01", ...
    bool load(const std::string& avatar);
    bool loaded() const { return model_ != nullptr; }
    bool female() const { return female_; }
    const std::string& name() const { return name_; }

    // Full-body clip: "idle","walk","run","sprint","crouch","sit","phone","drink","wave","look_around","injured",
    // "waiting","knock","picture". "loco" returns to the speed-driven idle/walk/run blend.
    void play(const std::string& clip, float fade = 0.25f, bool loop = true);
    void setLocomotion(float speedMps) { speed_ = speedMps; }
    // Upper-body layer clip ("" = none): "phone", "drink", "wave", "picture"...
    void setUpperBody(const std::string& clip, float fade = 0.25f);
    void update(float dt);
    // Procedural model-space rotation applied about `joint` after sampling (cleared every update).
    void addOverride(const std::string& joint, const glm::quat& q, float weight = 1.f);
    void submit(RenderList& list, const glm::mat4& world, int lod = 0, bool shadows = true) const;

    glm::mat4 boneWorld(const std::string& bone, const glm::mat4& world) const;  // "hand_r","hand_l","head","spine","pelvis" or a raw joint name
    glm::vec3 boneModelPos(const std::string& bone) const;
    float height() const;
    // Model-space frame of a joint relative to a reference orientation (refRest * rest): identity rotation when
    // the joint is in that reference pose. Lets props authored for another rig follow this one.
    glm::mat4 boneFrame(const std::string& bone, const glm::quat& refRest = glm::quat(1, 0, 0, 0)) const;
    int joint(const std::string& name) const;  // -1 if missing (accepts aliases)

    glm::vec3 tint{1.f};      // multiplies the albedo (whole model)
    float timeScale = 1.f;
    std::string current() const { return curName_; }

private:
    struct Layer {
        const AnimClip* clip = nullptr;
        std::vector<int> map;  // skeleton joint -> clip joint
        float time = 0, weight = 0, target = 0, fadeRate = 4;
        bool loop = true;
        std::string name;
    };
    void bindLayer(Layer& L, const std::string& logical);
    void sampleInto(const Layer& L, float w, const std::vector<float>* mask);
    std::string clipFile(const std::string& logical) const;

    const SkinnedModel* model_ = nullptr;
    std::string name_, curName_ = "loco";
    bool female_ = false, animal_ = false;
    float speed_ = 0, phase_ = 0;
    Layer idle_, walk_, run_, sprint_;  // locomotion set
    std::vector<Layer> full_;           // full-body clips (crossfading)
    Layer upper_;
    float locoW_ = 1.f;
    // per-frame working pose
    std::vector<glm::quat> accR_;
    std::vector<glm::vec3> accT_;
    std::vector<float> accW_;
    std::vector<glm::mat4> modelM_;
    mutable std::vector<glm::mat4> palette_;
    struct Ov {
        int joint;
        glm::quat q;
    };
    std::vector<Ov> overrides_;
    std::vector<float> upperMask_;
};

std::vector<std::string> characterAvatars(bool female);
