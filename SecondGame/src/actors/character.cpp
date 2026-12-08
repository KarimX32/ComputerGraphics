#include "actors/character.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <map>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "core/log.h"
#include "core/paths.h"
#include "gfx/dcs.h"
#include "gfx/texture.h"

namespace fs = std::filesystem;

struct SkinnedModel {
    struct Joint {
        std::string name;
        int parent;
        glm::vec3 t;
        glm::quat r;
        glm::mat4 invBind;
        glm::quat restModel;  // model-space rest rotation
    };
    struct Part {
        int mat;
        Mesh mesh;
    };
    std::vector<Joint> joints;
    std::vector<uint16_t> palette;
    std::vector<Material> mats;
    std::vector<std::vector<Part>> lods;
    glm::vec3 bmin{0}, bmax{0};
    std::map<std::string, int> byName;
};

struct AnimClip {
    int J = 0, frames = 0;
    float fps = 30, duration = 0, refHip = 1;
    glm::vec3 rootSpeed{0};
    std::vector<std::string> names;
    std::vector<uint8_t> hasT;
    std::vector<int> tSlot;          // joint -> index into translated set (-1)
    int nT = 0;
    std::vector<glm::quat> R;        // frames * J
    std::vector<glm::vec3> T;        // frames * nT
};

namespace {
std::map<std::string, GLuint> g_tex;
GLuint loadTex(const fs::path& dir, const char* f) {
    if (!f || !f[0]) return 0;
    std::string p = (dir / f).string();
    auto it = g_tex.find(p);
    if (it != g_tex.end()) return it->second;
    Texture t = tex::load(p, true, true);
    g_tex[p] = t.id;
    return t.id;
}

const SkinnedModel* getModel(const std::string& avatar) {
    static std::map<std::string, std::unique_ptr<SkinnedModel>> cache;
    auto it = cache.find(avatar);
    if (it != cache.end()) return it->second.get();
    std::string leaf = fs::path(avatar).filename().string();
    std::string path = paths::asset("characters/" + avatar + "/" + leaf + ".dcs");
    auto m = std::make_unique<SkinnedModel>();
    FILE* f = std::fopen(path.c_str(), "rb");
    bool ok = false;
    if (f) {
        char magic[4];
        uint32_t ver = 0, n = 0;
        if (std::fread(magic, 1, 4, f) == 4 && !std::memcmp(magic, "DCS1", 4) && std::fread(&ver, 4, 1, f) == 1 && ver == kDcsVersion) {
            std::fread(&n, 4, 1, f);
            std::vector<DcsJoint> dj(n);
            std::fread(dj.data(), sizeof(DcsJoint), n, f);
            for (uint32_t i = 0; i < n; ++i) {
                SkinnedModel::Joint J;
                J.name = dj[i].name;
                J.parent = dj[i].parent;
                J.t = glm::vec3(dj[i].t[0], dj[i].t[1], dj[i].t[2]);
                J.r = glm::quat(dj[i].r[3], dj[i].r[0], dj[i].r[1], dj[i].r[2]);
                J.invBind = glm::make_mat4(dj[i].invBind);
                m->byName[J.name] = (int)i;
                m->joints.push_back(J);
            }
            std::fread(&n, 4, 1, f);
            m->palette.resize(n);
            std::fread(m->palette.data(), 2, n, f);
            std::fread(&n, 4, 1, f);
            std::vector<DcmMaterial> dm(n);
            std::fread(dm.data(), sizeof(DcmMaterial), n, f);
            for (auto& J : m->joints) J.restModel = glm::normalize(glm::quat_cast(glm::mat3(glm::inverse(J.invBind))));
            fs::path dir = fs::path(path).parent_path();
            for (auto& d : dm) {
                Material mt;
                mt.tint = glm::vec4(d.color[0], d.color[1], d.color[2], 1);
                mt.albedoTex = loadTex(dir, d.albedo);
                mt.normalTex = loadTex(dir, d.normal);
                mt.ormTex = loadTex(dir, d.orm);
                mt.rough = mt.ormTex ? -1.f : std::max(0.45f, d.rough);
                mt.metal = 0;
                mt.alpha = (d.flags & DCM_ALPHA) != 0 && mt.albedoTex;
                mt.twoSided = mt.alpha || (d.flags & DCM_TWOSIDED);
                if (d.flags & 16) mt.flags = 2.f;
                if (!mt.albedoTex) mt.layer = MAT_PLAIN;
                m->mats.push_back(mt);
            }
            uint32_t nLod = 0;
            std::fread(&nLod, 4, 1, f);
            for (uint32_t L = 0; L < nLod; ++L) {
                uint32_t nPart = 0;
                std::fread(&nPart, 4, 1, f);
                std::vector<SkinnedModel::Part> parts;
                for (uint32_t p = 0; p < nPart; ++p) {
                    uint32_t h[3];
                    std::fread(h, 4, 3, f);
                    std::vector<DcsVertex> v(h[1]);
                    std::vector<uint32_t> idx(h[2]);
                    std::fread(v.data(), sizeof(DcsVertex), h[1], f);
                    std::fread(idx.data(), 4, h[2], f);
                    if (!h[2]) continue;
                    SkinnedModel::Part P;
                    P.mat = (int)std::min<uint32_t>(h[0], (uint32_t)m->mats.size() - 1);
                    P.mesh.upload(VertexKind::Skinned, v.data(), v.size() * sizeof(DcsVertex), v.size(), idx.data(), idx.size());
                    parts.push_back(std::move(P));
                }
                if (!parts.empty()) m->lods.push_back(std::move(parts));
            }
            std::fread(&m->bmin, 4, 3, f);
            std::fread(&m->bmax, 4, 3, f);
            for (auto& L : m->lods)
                for (auto& p : L) {
                    // skinned: generous bounds so animated limbs are not culled
                    p.mesh.bmin = m->bmin - glm::vec3(0.8f);
                    p.mesh.bmax = m->bmax + glm::vec3(0.8f);
                }
            ok = !m->lods.empty() && !m->joints.empty();
        }
        std::fclose(f);
    }
    if (!ok) {
        logWarn("character missing: %s", path.c_str());
        cache[avatar] = nullptr;
        return nullptr;
    }
    logInfo("character %s: %d joints, %d lods", avatar.c_str(), (int)m->joints.size(), (int)m->lods.size());
    return (cache[avatar] = std::move(m)).get();
}

const AnimClip* getClip(const std::string& file) {
    static std::map<std::string, std::unique_ptr<AnimClip>> cache;
    auto it = cache.find(file);
    if (it != cache.end()) return it->second.get();
    std::string path = paths::asset("characters/anim/" + file + ".dca");
    FILE* f = std::fopen(path.c_str(), "rb");
    auto c = std::make_unique<AnimClip>();
    bool ok = false;
    if (f) {
        char magic[4];
        uint32_t ver = 0, J = 0, F = 0;
        if (std::fread(magic, 1, 4, f) == 4 && !std::memcmp(magic, "DCA1", 4) && std::fread(&ver, 4, 1, f) == 1 && ver == kDcaVersion) {
            std::fread(&J, 4, 1, f);
            std::fread(&F, 4, 1, f);
            std::fread(&c->fps, 4, 1, f);
            std::fread(&c->duration, 4, 1, f);
            std::fread(&c->rootSpeed, 4, 3, f);
            std::fread(&c->refHip, 4, 1, f);
            c->J = (int)J;
            c->frames = (int)F;
            for (uint32_t j = 0; j < J; ++j) {
                char nm[48];
                std::fread(nm, 1, 48, f);
                nm[47] = 0;
                c->names.push_back(nm);
            }
            c->hasT.resize(J);
            std::fread(c->hasT.data(), 1, J, f);
            c->tSlot.assign(J, -1);
            for (uint32_t j = 0; j < J; ++j)
                if (c->hasT[j]) c->tSlot[j] = c->nT++;
            c->R.resize((size_t)F * J);
            c->T.resize((size_t)F * c->nT);
            std::vector<int16_t> q(4 * J);
            for (uint32_t fr = 0; fr < F; ++fr) {
                std::fread(q.data(), 2, 4 * J, f);
                for (uint32_t j = 0; j < J; ++j)
                    c->R[(size_t)fr * J + j] =
                        glm::normalize(glm::quat(q[4 * j + 3] / 32767.f, q[4 * j] / 32767.f, q[4 * j + 1] / 32767.f, q[4 * j + 2] / 32767.f));
                if (c->nT) std::fread(&c->T[(size_t)fr * c->nT], 12, c->nT, f);
            }
            ok = F > 0 && J > 0;
        }
        std::fclose(f);
    }
    if (!ok) {
        cache[file] = nullptr;
        return nullptr;
    }
    return (cache[file] = std::move(c)).get();
}

const char* logicalToFile(const std::string& n) {
    static const std::map<std::string, const char*> m = {
        {"idle", "idle_neutral_01"},       {"walk", "walk_neutral_01"},           {"run", "run_neutral_01"},
        {"sprint", "run_fast_01"},         {"crouch", "crouch_idle"},             {"sit", "sit_chair_idle_neutral_01"},
        {"phone", "cell_phone_textmessage"}, {"drink", "drink_drinking"},         {"wave", "wave_01"},
        {"look_around", "idle_look_around_01"}, {"injured", "walk_injured"},      {"waiting", "idle_waiting_01"},
        {"knock", "knock_door"},           {"picture", "take_picture"},           {"bruised", "walk_bruised"},
        {"angry", "idle_angry_01"},        {"breathe", "idle_breathe_01"},        {"walk_slow", "walk_slow_01"},
        {"stroll", "walk_stroll_01"}};
    auto it = m.find(n);
    return it == m.end() ? nullptr : it->second;
}

glm::quat nlerpAligned(const glm::quat& a, glm::quat b, float t) {
    if (glm::dot(a, b) < 0) b = -b;
    return glm::normalize(a * (1 - t) + b * t);
}
}  // namespace

bool Character::load(const std::string& avatar) {
    model_ = getModel(avatar);
    name_ = avatar;
    female_ = avatar.find("Female") != std::string::npos;
    animal_ = avatar.rfind("animals/", 0) == 0;
    if (!model_) return false;
    size_t J = model_->joints.size();
    accR_.assign(J, glm::quat(1, 0, 0, 0));
    accT_.assign(J, glm::vec3(0));
    accW_.assign(J, 0);
    modelM_.assign(J, glm::mat4(1));
    palette_.assign(model_->palette.size(), glm::mat4(1));
    // upper-body mask: Spine1 and its descendants
    upperMask_.assign(J, 0.f);
    int sp = joint("Bip01 Spine1");
    for (size_t j = 0; j < J; ++j) {
        int p = (int)j;
        while (p >= 0 && p != sp) p = model_->joints[p].parent;
        upperMask_[j] = (sp >= 0 && p == sp) ? 1.f : 0.f;
    }
    full_.clear();
    upper_ = Layer{};
    if (!animal_) {
        bindLayer(idle_, "idle");
        bindLayer(walk_, "walk");
        bindLayer(run_, "run");
        bindLayer(sprint_, "sprint");
    }
    locoW_ = 1;
    curName_ = "loco";
    update(0);
    return true;
}

std::string Character::clipFile(const std::string& logical) const {
    const char* f = logicalToFile(logical);
    std::string base = f ? f : logical;
    if (female_ && getClip("f_" + base)) return "f_" + base;
    return "m_" + base;
}

void Character::bindLayer(Layer& L, const std::string& logical) {
    L = Layer{};
    L.name = logical;
    if (!model_) return;
    L.clip = getClip(clipFile(logical));
    if (!L.clip) return;
    std::map<std::string, int> cj;
    for (int j = 0; j < L.clip->J; ++j) cj[L.clip->names[j]] = j;
    L.map.assign(model_->joints.size(), -1);
    for (size_t j = 0; j < model_->joints.size(); ++j) {
        auto it = cj.find(model_->joints[j].name);
        if (it != cj.end()) L.map[j] = it->second;
    }
}

void Character::play(const std::string& clip, float fade, bool loop) {
    if (!model_ || animal_) return;
    float rate = 1.f / std::max(0.05f, fade);
    if (clip == "loco" || clip.empty()) {
        for (auto& L : full_) L.target = 0, L.fadeRate = rate;
        curName_ = "loco";
        return;
    }
    if (curName_ == clip) return;
    for (auto& L : full_) L.target = 0, L.fadeRate = rate;
    Layer L;
    bindLayer(L, clip);
    if (!L.clip) return;
    L.loop = loop;
    L.target = 1;
    L.fadeRate = rate;
    full_.push_back(std::move(L));
    curName_ = clip;
}

void Character::setUpperBody(const std::string& clip, float fade) {
    if (!model_ || animal_) return;
    float rate = 1.f / std::max(0.05f, fade);
    if (clip.empty()) {
        upper_.target = 0;
        upper_.fadeRate = rate;
        return;
    }
    if (upper_.name == clip && upper_.clip) {
        upper_.target = 1;
        return;
    }
    float w = upper_.weight;
    bindLayer(upper_, clip);
    upper_.weight = w;
    upper_.target = 1;
    upper_.fadeRate = rate;
}

void Character::addOverride(const std::string& j, const glm::quat& q, float weight) {
    int id = joint(j);
    if (id < 0 || weight <= 0.001f) return;
    overrides_.push_back({id, glm::slerp(glm::quat(1, 0, 0, 0), q, std::min(weight, 1.f))});
}

// Accumulate the clip's local pose (time L.time) with weight w (per-joint mask optional).
void Character::sampleInto(const Layer& L, float w, const std::vector<float>* mask) {
    if (!L.clip || w <= 1e-4f) return;
    const AnimClip& c = *L.clip;
    float ft = std::clamp(L.time, 0.f, c.duration) * c.fps;
    int f0 = std::min((int)ft, c.frames - 1), f1 = std::min(f0 + 1, c.frames - 1);
    float a = ft - (float)f0;
    float hipScale = c.refHip > 0.01f ? model_->joints[0].t.y / c.refHip : 1.f;
    if (std::abs(model_->joints[0].t.y) < 0.01f) hipScale = 1.f;
    for (size_t j = 0; j < model_->joints.size(); ++j) {
        int cj = L.map.empty() ? -1 : L.map[j];
        if (cj < 0) continue;
        float wj = w * (mask ? (*mask)[j] : 1.f);
        if (wj <= 1e-4f) continue;
        glm::quat q = nlerpAligned(c.R[(size_t)f0 * c.J + cj], c.R[(size_t)f1 * c.J + cj], a);
        if (glm::dot(q, model_->joints[j].r) < 0) q = -q;
        accR_[j] += q * wj;
        glm::vec3 t = model_->joints[j].t;
        if (c.tSlot[cj] >= 0) {
            glm::vec3 t0 = c.T[(size_t)f0 * c.nT + c.tSlot[cj]], t1 = c.T[(size_t)f1 * c.nT + c.tSlot[cj]];
            t = glm::mix(t0, t1, a);
            if (j == 0) t *= hipScale;
        }
        accT_[j] += t * wj;
        accW_[j] += wj;
    }
}

void Character::update(float dt) {
    if (!model_) return;
    dt *= timeScale;
    size_t J = model_->joints.size();
    std::fill(accR_.begin(), accR_.end(), glm::quat(0, 0, 0, 0));
    std::fill(accT_.begin(), accT_.end(), glm::vec3(0));
    std::fill(accW_.begin(), accW_.end(), 0.f);

    if (!animal_) {
        // full-body layer fades
        float fullW = 0;
        for (auto& L : full_) {
            float d = L.target - L.weight;
            L.weight += std::clamp(d, -L.fadeRate * dt, L.fadeRate * dt);
            if (L.clip) {
                L.time += dt;
                if (L.loop) L.time = std::fmod(L.time, std::max(0.05f, L.clip->duration));
                else L.time = std::min(L.time, L.clip->duration);
            }
            fullW += L.weight;
        }
        full_.erase(std::remove_if(full_.begin(), full_.end(), [](const Layer& L) { return L.target == 0 && L.weight <= 0.001f; }), full_.end());
        fullW = std::min(fullW, 1.f);
        float locoW = 1.f - fullW;

        // locomotion: idle / walk / run / sprint by speed with a shared phase
        auto ref = [](const Layer& L, float def) { return L.clip && glm::length(L.clip->rootSpeed) > 0.3f ? glm::length(L.clip->rootSpeed) : def; };
        float sW = ref(walk_, 1.2f), sR = std::max(ref(run_, 3.2f), sW + 0.5f), sS = std::max(ref(sprint_, 5.5f), sR + 0.5f);
        float s = std::max(0.f, speed_);
        float wI = 0, wW = 0, wR = 0, wS = 0;
        if (s < 0.15f) wI = 1;
        else if (s < sW) { float t = (s - 0.15f) / (sW - 0.15f); wI = 1 - t; wW = t; }
        else if (s < sR) { float t = (s - sW) / (sR - sW); wW = 1 - t; wR = t; }
        else if (s < sS) { float t = (s - sR) / (sS - sR); wR = 1 - t; wS = t; }
        else wS = 1;
        if (!sprint_.clip) wR += wS, wS = 0;
        if (!run_.clip) wW += wR, wR = 0;
        // phase rate: cycles per second of the blended gait, scaled to the actual speed
        float cyc = 0, refSpd = 0, wm = wW + wR + wS;
        if (wm > 0) {
            auto add = [&](const Layer& L, float w, float sp) {
                if (L.clip && w > 0) cyc += w / std::max(0.2f, L.clip->duration), refSpd += w * sp;
            };
            add(walk_, wW, sW);
            add(run_, wR, sR);
            add(sprint_, wS, sS);
            cyc /= wm;
            refSpd /= wm;
            float rate = std::clamp(s / std::max(0.1f, refSpd), 0.6f, 1.5f);
            phase_ = std::fmod(phase_ + dt * cyc * rate, 1.f);
        }
        walk_.time = walk_.clip ? phase_ * walk_.clip->duration : 0;
        run_.time = run_.clip ? phase_ * run_.clip->duration : 0;
        sprint_.time = sprint_.clip ? phase_ * sprint_.clip->duration : 0;
        if (idle_.clip) idle_.time = std::fmod(idle_.time + dt, std::max(0.05f, idle_.clip->duration));

        sampleInto(idle_, wI * locoW, nullptr);
        sampleInto(walk_, wW * locoW, nullptr);
        sampleInto(run_, wR * locoW, nullptr);
        sampleInto(sprint_, wS * locoW, nullptr);
        for (auto& L : full_) sampleInto(L, L.weight, nullptr);
    }

    // resolve base pose (rest pose where nothing sampled)
    std::vector<glm::quat> R(J);
    std::vector<glm::vec3> T(J);
    for (size_t j = 0; j < J; ++j) {
        const auto& sj = model_->joints[j];
        if (accW_[j] > 1e-4f) {
            float l = glm::length(glm::vec4(accR_[j].x, accR_[j].y, accR_[j].z, accR_[j].w));
            R[j] = l > 1e-6f ? accR_[j] / l : sj.r;
            T[j] = accT_[j] / accW_[j];
            if (accW_[j] < 0.999f) {  // partially covered: fill with rest pose
                R[j] = nlerpAligned(sj.r, R[j], accW_[j]);
                T[j] = glm::mix(sj.t, T[j], accW_[j]);
            }
        } else {
            R[j] = sj.r;
            T[j] = sj.t;
        }
    }
    // upper-body layer: override-blend over the masked joints
    if (!animal_) {
        float d = upper_.target - upper_.weight;
        upper_.weight += std::clamp(d, -upper_.fadeRate * dt, upper_.fadeRate * dt);
        if (upper_.clip && upper_.weight > 0.001f) {
            upper_.time = std::fmod(upper_.time + dt, std::max(0.05f, upper_.clip->duration));
            std::fill(accR_.begin(), accR_.end(), glm::quat(0, 0, 0, 0));
            std::fill(accT_.begin(), accT_.end(), glm::vec3(0));
            std::fill(accW_.begin(), accW_.end(), 0.f);
            sampleInto(upper_, 1.f, &upperMask_);
            for (size_t j = 0; j < J; ++j)
                if (accW_[j] > 1e-4f) {
                    glm::quat q = glm::normalize(accR_[j] / accW_[j]);
                    R[j] = nlerpAligned(R[j], q, upper_.weight * upperMask_[j]);
                }
        }
    }
    // local -> model, procedural overrides rotate about the joint pivot in model space
    for (size_t j = 0; j < J; ++j) {
        glm::mat4 local = glm::translate(glm::mat4(1), T[j]) * glm::mat4_cast(R[j]);
        int p = model_->joints[j].parent;
        glm::mat4 M = p >= 0 ? modelM_[p] * local : local;
        for (const Ov& o : overrides_)
            if (o.joint == (int)j) {
                glm::vec3 pos(M[3]);
                M = glm::translate(glm::mat4(1), pos) * glm::mat4_cast(o.q) * glm::translate(glm::mat4(1), -pos) * M;
            }
        modelM_[j] = M;
    }
    overrides_.clear();
    for (size_t s = 0; s < model_->palette.size(); ++s) {
        int j = model_->palette[s];
        palette_[s] = modelM_[j] * model_->joints[j].invBind;
    }
}

void Character::submit(RenderList& list, const glm::mat4& world, int lod, bool shadows) const {
    if (!model_ || model_->lods.empty()) return;
    lod = std::clamp(lod, 0, (int)model_->lods.size() - 1);
    for (const auto& p : model_->lods[lod]) {
        DrawItem d;
        d.mesh = &p.mesh;
        d.model = world;
        d.mat = model_->mats[p.mat];
        d.mat.tint *= glm::vec4(tint, 1);
        d.mat.castShadow = shadows;
        d.bones = palette_.data();
        d.boneCount = (int)palette_.size();
        list.items.push_back(d);
    }
}

int Character::joint(const std::string& n) const {
    if (!model_) return -1;
    static const std::map<std::string, std::string> alias = {
        {"hand_r", "R Hand"}, {"hand_l", "L Hand"}, {"head", "Head"}, {"neck", "Neck"}, {"spine", "Spine2"},
        {"chest", "Spine2"},  {"pelvis", "Pelvis"}, {"foot_r", "R Foot"}, {"foot_l", "L Foot"},
        {"thigh_r", "R Thigh"}, {"thigh_l", "L Thigh"}, {"calf_r", "R Calf"}, {"calf_l", "L Calf"},
        {"upperarm_r", "R UpperArm"}, {"upperarm_l", "L UpperArm"}, {"forearm_r", "R Forearm"}, {"forearm_l", "L Forearm"},
        {"clavicle_r", "R Clavicle"}, {"clavicle_l", "L Clavicle"}, {"spine0", "Spine"}, {"spine1", "Spine1"}};
    auto e = model_->byName.find(n);
    if (e != model_->byName.end()) return e->second;
    std::string suffix = n;
    auto a = alias.find(n);
    if (a != alias.end()) suffix = a->second;
    // match by suffix ("Bip01 R Hand", "roe_deer R Hand", ...)
    for (const auto& kv : model_->byName) {
        const std::string& k = kv.first;
        if (k.size() >= suffix.size() + 1 && k.compare(k.size() - suffix.size(), suffix.size(), suffix) == 0 && k[k.size() - suffix.size() - 1] == ' ')
            return kv.second;
    }
    return -1;
}

glm::mat4 Character::boneWorld(const std::string& bone, const glm::mat4& world) const {
    int j = joint(bone);
    if (j < 0) return world;
    return world * modelM_[j];
}

glm::vec3 Character::boneModelPos(const std::string& bone) const {
    int j = joint(bone);
    if (j < 0) return glm::vec3(0, height() * 0.5f, 0);
    return glm::vec3(modelM_[j][3]);
}

glm::mat4 Character::boneFrame(const std::string& bone, const glm::quat& refRest) const {
    int j = joint(bone);
    if (j < 0) return glm::mat4(1);
    const glm::mat4& M = modelM_[j];
    glm::quat cur = glm::normalize(glm::quat_cast(glm::mat3(M)));
    glm::quat d = cur * glm::inverse(refRest * model_->joints[j].restModel);
    return glm::translate(glm::mat4(1), glm::vec3(M[3])) * glm::mat4_cast(d);
}

float Character::height() const { return model_ ? model_->bmax.y : 1.8f; }

std::vector<std::string> characterAvatars(bool female) {
    std::vector<std::string> out;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(paths::asset("characters"), ec)) {
        if (!e.is_directory()) continue;
        std::string n = e.path().filename().string();
        if (n == "anim" || n == "animals") continue;
        bool f = n.find("Female") != std::string::npos;
        if (f == female) out.push_back(n);
    }
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) {
        bool ca = a.find("_Adult_") != std::string::npos, cb = b.find("_Adult_") != std::string::npos;  // casual looks first
        return ca != cb ? ca : a < b;
    });
    return out;
}
