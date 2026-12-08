#pragma once
#include <glm/glm.hpp>
#include <memory>
#include <vector>

#include "gfx/gl.h"
#include "gfx/shader.h"

// Billboard particle system: simulated on the CPU, drawn as one instanced batch with
// procedural shapes in the fragment shader (no textures), premultiplied alpha so additive
// (fire, sparks) and alpha (smoke, dust) particles share one draw, soft depth fade.
enum class PShape : int { Soft = 0, Smoke = 1, Spark = 2, Rain = 3, Bubble = 4, Flame = 5, Leaf = 6,
                         Butterfly = 7, Bug = 8, Bird = 9, Bat = 10 };  // 7+: animated wings (survival ambient life)

struct Particle {
    glm::vec3 pos, vel;
    float life, maxLife;
    float size0, size1;
    glm::vec4 col0, col1;  // rgb, a (a = 0 means additive)
    float gravity = 0, drag = 0, rot = 0, spin = 0;
    PShape shape = PShape::Soft;
    float stretch = 0;     // velocity stretching
    float lit = 1;         // 1 = lit by sun/ambient, 0 = emissive
    bool buoyant = false;  // bubbles: pop at the surface
};

class Particles {
public:
    void init();
    void update(float dt, const glm::vec3& camPos, float rain, float windStrength, float windAngle, float seaLevel);
    void render(GLuint sceneDepth);
    void add(const Particle& p);
    int count() const { return (int)ps_.size(); }

    // ---- effect helpers ----
    void fire(const glm::vec3& p, float scale, float dt);         // flames + embers + smoke (call every frame)
    void smoke(const glm::vec3& p, float scale, int n, const glm::vec3& tint = glm::vec3(0.35f));
    void splash(const glm::vec3& p, float strength);
    void spray(const glm::vec3& p, const glm::vec3& dir, float strength);
    void sparks(const glm::vec3& p, int n);
    void bubbles(const glm::vec3& p, int n);
    void blood(const glm::vec3& p, const glm::vec3& dir, int n, bool water);
    void sand(const glm::vec3& p, int n);
    void exhaust(const glm::vec3& p, const glm::vec3& vel, float amount);
    void leaves(const glm::vec3& p, int n);
    void flare(const glm::vec3& p, float dt);
    // falling water curtain between a and b (top edge), dropping `drop` metres, plus mist at the foot
    void waterfall(const glm::vec3& a, const glm::vec3& b, float drop, float dt);

    // ---- one-frame billboards: insects, birds, bats simulated by game code, drawn this frame only ----
    // phase 0..1 drives the wing flap of Butterfly/Bug/Bird/Bat; col.a = 0 means additive (fireflies, eyes).
    void addFrame(const glm::vec3& pos, float size, const glm::vec4& col, PShape shape, float rot = 0.f, float phase = 0.f, float lit = 1.f);

private:
    std::vector<Particle> ps_;
    struct FrameP {
        glm::vec4 posSize, color, params;
    };
    std::vector<FrameP> frame_;
    float rainAccum_ = 0, fireAccum_ = 0;
    GLuint vao_ = 0, vbo_ = 0;
    std::unique_ptr<Shader> shader_;
};
