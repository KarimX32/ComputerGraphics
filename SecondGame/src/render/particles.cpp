#include "render/particles.h"

#include <algorithm>
#include <cmath>

#include "world/noise.h"

static noise::Rng g_rng(1234);
static float rnd(float a, float b) { return g_rng.range(a, b); }
static glm::vec3 rndDir() {
    float z = rnd(-1, 1), a = rnd(0, 6.2831853f), r = std::sqrt(1 - z * z);
    return {r * std::cos(a), z, r * std::sin(a)};
}

struct PInst {
    glm::vec4 posSize, color, velStretch, params;
};

void Particles::init() {
    shader_ = std::make_unique<Shader>("particles.glsl");
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(PInst) * 40000, nullptr, GL_STREAM_DRAW);
    for (int i = 0; i < 4; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(PInst), (void*)(size_t)(i * 16));
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
    ps_.reserve(40000);
}

void Particles::add(const Particle& p) {
    if (ps_.size() < 39000) ps_.push_back(p);
}

void Particles::update(float dt, const glm::vec3& cam, float rain, float wind, float windAngle, float sea) {
    glm::vec3 windV(std::cos(windAngle) * wind * 4.f, 0, std::sin(windAngle) * wind * 4.f);
    // rain: spawn streaks in a box around the camera
    if (rain > 0.01f && cam.y > sea - 0.5f) {
        rainAccum_ += dt * rain * 9000.f;
        while (rainAccum_ > 1.f) {
            rainAccum_ -= 1.f;
            Particle p;
            p.pos = cam + glm::vec3(rnd(-28, 28), rnd(4, 22), rnd(-28, 28));
            p.vel = glm::vec3(0, -13.f - rnd(0, 3), 0) + windV * 1.5f;
            p.life = p.maxLife = 1.6f;
            p.size0 = p.size1 = 0.018f;
            p.col0 = p.col1 = glm::vec4(0.7f, 0.75f, 0.8f, 0.35f);
            p.shape = PShape::Rain;
            p.stretch = 0.045f;
            p.lit = 1;
            add(p);
        }
    }
    for (size_t i = 0; i < ps_.size();) {
        Particle& p = ps_[i];
        p.life -= dt;
        bool kill = p.life <= 0;
        if (!kill) {
            p.vel.y -= p.gravity * dt;
            p.vel *= std::max(0.f, 1.f - p.drag * dt);
            if (p.shape == PShape::Smoke || p.shape == PShape::Leaf) p.vel += windV * dt * 0.4f;
            p.pos += p.vel * dt;
            p.rot += p.spin * dt;
            if (p.shape == PShape::Rain && p.pos.y < sea && glm::length(glm::vec2(p.pos.x - cam.x, p.pos.z - cam.z)) < 15.f) {
                // tiny splash rings on the sea
                if (g_rng.f() < 0.15f) {
                    Particle s;
                    s.pos = glm::vec3(p.pos.x, sea + 0.02f, p.pos.z);
                    s.vel = glm::vec3(0, 1.2f, 0);
                    s.gravity = 9.f;
                    s.life = s.maxLife = 0.25f;
                    s.size0 = 0.03f;
                    s.size1 = 0.08f;
                    s.col0 = glm::vec4(0.8f, 0.85f, 0.9f, 0.4f);
                    s.col1 = glm::vec4(0.8f, 0.85f, 0.9f, 0.0f);
                    add(s);
                }
                kill = true;
            }
            if (p.buoyant && p.pos.y > sea - 0.05f) kill = true;
        }
        if (kill) {
            ps_[i] = ps_.back();
            ps_.pop_back();
        } else {
            ++i;
        }
    }
}

void Particles::addFrame(const glm::vec3& pos, float size, const glm::vec4& col, PShape shape, float rot, float phase, float lit) {
    if (frame_.size() < 12000) frame_.push_back({glm::vec4(pos, size), col, glm::vec4(rot, (float)shape, lit, phase)});
}

void Particles::render(GLuint sceneDepth) {
    if ((ps_.empty() && frame_.empty()) || !shader_ || !shader_->valid()) {
        frame_.clear();
        return;
    }
    static std::vector<PInst> inst;
    inst.clear();
    for (const FrameP& f : frame_) inst.push_back({f.posSize, f.color, glm::vec4(0), f.params});
    frame_.clear();
    for (const Particle& p : ps_) {
        float t = 1.f - p.life / p.maxLife;
        float size = p.size0 + (p.size1 - p.size0) * t;
        glm::vec4 c = glm::mix(p.col0, p.col1, t);
        // fade in quickly to avoid popping
        float fadeIn = std::min(1.f, (p.maxLife - p.life) / 0.08f);
        c *= fadeIn;
        inst.push_back({glm::vec4(p.pos, size), c, glm::vec4(p.vel, p.stretch), glm::vec4(p.rot, (float)p.shape, p.lit, t)});
    }
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, sizeof(PInst) * inst.size(), inst.data(), GL_STREAM_DRAW);
    shader_->use();
    shader_->tex("uDepth", 0, sceneDepth);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glBindVertexArray(vao_);
    glDrawArraysInstanced(GL_TRIANGLES, 0, 6, (GLsizei)inst.size());
    glBindVertexArray(0);
}

// ---------------------------------------------------------------------------------------------
void Particles::fire(const glm::vec3& c, float s, float dt) {
    fireAccum_ += dt * 60.f * s;
    while (fireAccum_ > 1.f) {
        fireAccum_ -= 1.f;
        Particle f;
        f.pos = c + glm::vec3(rnd(-0.25f, 0.25f) * s, rnd(0, 0.15f), rnd(-0.25f, 0.25f) * s);
        f.vel = glm::vec3(rnd(-0.2f, 0.2f), rnd(0.8f, 1.6f) * s, rnd(-0.2f, 0.2f));
        f.life = f.maxLife = rnd(0.45f, 0.8f);
        f.size0 = 0.35f * s;
        f.size1 = 0.08f * s;
        f.col0 = glm::vec4(4.0f, 1.6f, 0.4f, 0.f);
        f.col1 = glm::vec4(1.2f, 0.25f, 0.05f, 0.f);
        f.shape = PShape::Flame;
        f.lit = 0;
        f.rot = rnd(0, 6.28f);
        f.spin = rnd(-1, 1);
        add(f);
        if (g_rng.f() < 0.12f) {  // embers
            Particle e;
            e.pos = c + glm::vec3(0, 0.3f * s, 0);
            e.vel = glm::vec3(rnd(-0.6f, 0.6f), rnd(1.5f, 3.5f), rnd(-0.6f, 0.6f));
            e.life = e.maxLife = rnd(1.f, 2.2f);
            e.size0 = e.size1 = 0.025f;
            e.col0 = glm::vec4(6.f, 2.5f, 0.6f, 0.f);
            e.col1 = glm::vec4(1.f, 0.2f, 0.f, 0.f);
            e.shape = PShape::Spark;
            e.drag = 0.6f;
            e.lit = 0;
            add(e);
        }
        if (g_rng.f() < 0.18f) smoke(c + glm::vec3(0, 0.9f * s, 0), s * 0.8f, 1);
    }
}

void Particles::smoke(const glm::vec3& c, float s, int n, const glm::vec3& tint) {
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = c + rndDir() * 0.2f * s;
        p.vel = glm::vec3(rnd(-0.2f, 0.2f), rnd(0.6f, 1.2f), rnd(-0.2f, 0.2f)) * s;
        p.life = p.maxLife = rnd(3.f, 5.5f);
        p.size0 = 0.4f * s;
        p.size1 = 2.6f * s;
        p.col0 = glm::vec4(tint, 0.55f);
        p.col1 = glm::vec4(tint * 1.2f, 0.f);
        p.shape = PShape::Smoke;
        p.rot = rnd(0, 6.28f);
        p.spin = rnd(-0.3f, 0.3f);
        p.drag = 0.2f;
        add(p);
    }
}

void Particles::splash(const glm::vec3& c, float s) {
    int n = (int)(25 * s);
    for (int i = 0; i < n; ++i) {
        Particle p;
        glm::vec3 d = rndDir();
        d.y = std::abs(d.y) * 2.f + 0.5f;
        p.pos = c;
        p.vel = glm::normalize(d) * rnd(2.f, 6.f) * std::sqrt(s);
        p.gravity = 9.8f;
        p.life = p.maxLife = rnd(0.5f, 1.1f);
        p.size0 = 0.12f * s;
        p.size1 = 0.3f * s;
        p.col0 = glm::vec4(0.85f, 0.9f, 0.95f, 0.7f);
        p.col1 = glm::vec4(0.85f, 0.9f, 0.95f, 0.f);
        p.stretch = 0.02f;
        add(p);
    }
}

void Particles::waterfall(const glm::vec3& a, const glm::vec3& b, float drop, float dt) {
    static float acc = 0, mistAcc = 0;
    acc += dt * 320.f;
    float fall = std::sqrt(2.f * drop / 9.8f);
    while (acc >= 1.f) {
        acc -= 1.f;
        Particle p;
        p.pos = glm::mix(a, b, rnd(0.f, 1.f)) + glm::vec3(0, rnd(-0.3f, 0.3f), 0);
        p.vel = glm::vec3(rnd(-0.2f, 0.2f), rnd(-1.5f, 0.f), rnd(-0.2f, 0.2f));
        p.gravity = 9.8f;
        p.life = p.maxLife = fall * rnd(0.95f, 1.05f);
        p.size0 = 0.35f;
        p.size1 = 0.7f;
        p.col0 = glm::vec4(0.85f, 0.92f, 0.98f, 0.55f);
        p.col1 = glm::vec4(0.9f, 0.95f, 1.f, 0.35f);
        p.shape = PShape::Rain;
        p.stretch = 0.12f;
        add(p);
    }
    mistAcc += dt * 26.f;
    while (mistAcc >= 1.f) {
        mistAcc -= 1.f;
        Particle p;
        p.pos = glm::mix(a, b, rnd(0.f, 1.f)) - glm::vec3(0, drop - 0.3f, 0);
        p.vel = glm::vec3(rnd(-1.2f, 1.2f), rnd(0.6f, 2.f), rnd(-1.2f, 1.2f));
        p.drag = 0.8f;
        p.life = p.maxLife = rnd(1.5f, 3.f);
        p.size0 = 0.8f;
        p.size1 = 3.2f;
        p.col0 = glm::vec4(0.92f, 0.95f, 1.f, 0.28f);
        p.col1 = glm::vec4(0.92f, 0.95f, 1.f, 0.f);
        p.shape = PShape::Smoke;
        add(p);
    }
}

void Particles::spray(const glm::vec3& c, const glm::vec3& dir, float s) {
    int n = std::max(1, (int)(4 * s));
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = c + rndDir() * 0.3f;
        p.vel = dir * rnd(2.f, 5.f) * s + glm::vec3(0, rnd(1.5f, 4.f) * s, 0) + rndDir() * 0.8f;
        p.gravity = 9.8f;
        p.drag = 0.4f;
        p.life = p.maxLife = rnd(0.6f, 1.2f);
        p.size0 = 0.15f;
        p.size1 = 0.6f;
        p.col0 = glm::vec4(0.9f, 0.95f, 1.f, 0.5f);
        p.col1 = glm::vec4(0.9f, 0.95f, 1.f, 0.f);
        p.shape = PShape::Smoke;
        add(p);
    }
}

void Particles::sparks(const glm::vec3& c, int n) {
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = c;
        p.vel = rndDir() * rnd(3.f, 9.f) + glm::vec3(0, 2, 0);
        p.gravity = 9.8f;
        p.life = p.maxLife = rnd(0.3f, 0.8f);
        p.size0 = p.size1 = 0.03f;
        p.col0 = glm::vec4(8.f, 5.f, 2.f, 0.f);
        p.col1 = glm::vec4(2.f, 0.4f, 0.1f, 0.f);
        p.shape = PShape::Spark;
        p.stretch = 0.03f;
        p.lit = 0;
        add(p);
    }
}

void Particles::bubbles(const glm::vec3& c, int n) {
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = c + rndDir() * 0.1f;
        p.vel = glm::vec3(rnd(-0.2f, 0.2f), rnd(0.8f, 1.6f), rnd(-0.2f, 0.2f));
        p.gravity = -0.6f;
        p.drag = 0.5f;
        p.life = p.maxLife = rnd(3.f, 6.f);
        p.size0 = rnd(0.015f, 0.05f);
        p.size1 = p.size0 * 1.6f;
        p.col0 = glm::vec4(0.8f, 0.95f, 1.f, 0.5f);
        p.col1 = glm::vec4(0.8f, 0.95f, 1.f, 0.3f);
        p.shape = PShape::Bubble;
        p.buoyant = true;
        add(p);
    }
}

void Particles::blood(const glm::vec3& c, const glm::vec3& dir, int n, bool water) {
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = c;
        p.vel = (dir + rndDir() * 0.6f) * rnd(0.5f, 2.5f);
        p.gravity = water ? 0.f : 9.8f;
        p.drag = water ? 1.2f : 0.2f;
        p.life = p.maxLife = water ? rnd(2.f, 4.f) : rnd(0.4f, 0.8f);
        p.size0 = water ? 0.15f : 0.05f;
        p.size1 = water ? 1.4f : 0.08f;
        p.col0 = glm::vec4(0.35f, 0.01f, 0.01f, 0.8f);
        p.col1 = glm::vec4(0.2f, 0.0f, 0.0f, 0.f);
        p.shape = water ? PShape::Smoke : PShape::Soft;
        add(p);
    }
}

void Particles::sand(const glm::vec3& c, int n) {
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = c + rndDir() * 0.2f;
        p.vel = glm::vec3(rnd(-1, 1), rnd(1.f, 3.f), rnd(-1, 1));
        p.gravity = 9.8f;
        p.life = p.maxLife = rnd(0.4f, 0.9f);
        p.size0 = 0.06f;
        p.size1 = 0.25f;
        p.col0 = glm::vec4(0.75f, 0.65f, 0.5f, 0.7f);
        p.col1 = glm::vec4(0.75f, 0.65f, 0.5f, 0.f);
        p.shape = PShape::Smoke;
        add(p);
    }
}

void Particles::exhaust(const glm::vec3& c, const glm::vec3& vel, float amount) {
    if (g_rng.f() > amount) return;
    Particle p;
    p.pos = c;
    p.vel = vel + glm::vec3(rnd(-0.3f, 0.3f), rnd(0.2f, 0.5f), rnd(-0.3f, 0.3f));
    p.life = p.maxLife = rnd(1.f, 2.f);
    p.size0 = 0.12f;
    p.size1 = 0.9f;
    p.col0 = glm::vec4(0.25f, 0.25f, 0.25f, 0.25f);
    p.col1 = glm::vec4(0.4f, 0.4f, 0.4f, 0.f);
    p.shape = PShape::Smoke;
    p.drag = 1.0f;
    add(p);
}

void Particles::leaves(const glm::vec3& c, int n) {
    for (int i = 0; i < n; ++i) {
        Particle p;
        p.pos = c + rndDir() * 1.5f;
        p.vel = glm::vec3(rnd(-0.5f, 0.5f), rnd(-0.5f, 0.f), rnd(-0.5f, 0.5f));
        p.gravity = 0.8f;
        p.drag = 1.5f;
        p.life = p.maxLife = rnd(2.f, 4.f);
        p.size0 = p.size1 = 0.08f;
        p.col0 = p.col1 = glm::vec4(0.25f, 0.4f, 0.1f, 1.f);
        p.shape = PShape::Leaf;
        p.rot = rnd(0, 6.28f);
        p.spin = rnd(-4, 4);
        add(p);
    }
}

void Particles::flare(const glm::vec3& c, float dt) {
    (void)dt;
    Particle p;
    p.pos = c;
    p.vel = glm::vec3(rnd(-0.2f, 0.2f), rnd(0.3f, 0.6f), rnd(-0.2f, 0.2f));
    p.life = p.maxLife = 0.3f;
    p.size0 = 0.5f;
    p.size1 = 0.2f;
    p.col0 = glm::vec4(12.f, 1.5f, 1.2f, 0.f);
    p.col1 = glm::vec4(3.f, 0.2f, 0.2f, 0.f);
    p.shape = PShape::Flame;
    p.lit = 0;
    add(p);
    if (g_rng.f() < 0.3f) smoke(c, 0.6f, 1, glm::vec3(0.6f, 0.3f, 0.3f));
}
