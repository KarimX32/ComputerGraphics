#include "game/cutscene.h"

#include <algorithm>
#include <cmath>

#include "gfx/camera.h"
#include "render/renderer.h"
#include "ui/ui.h"

glm::vec3 catmull(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, float t) {
    float t2 = t * t, t3 = t2 * t;
    return 0.5f * ((2.f * p1) + (-p0 + p2) * t + (2.f * p0 - 5.f * p1 + 4.f * p2 - p3) * t2 + (-p0 + 3.f * p1 - 3.f * p2 + p3) * t3);
}

glm::vec3 splineAt(const std::vector<glm::vec3>& pts, float u) {
    if (pts.empty()) return glm::vec3(0);
    if (pts.size() == 1) return pts[0];
    int n = (int)pts.size() - 1;
    float f = std::clamp(u, 0.f, 1.f) * n;
    int i = std::min((int)f, n - 1);
    float lt = f - i;
    auto P = [&](int k) { return pts[std::clamp(k, 0, n)]; };
    return catmull(P(i - 1), P(i), P(i + 1), P(i + 2), lt);
}

Cutscene& Cutscene::reset() {
    keys_.clear();
    acts_.clear();
    fades_.clear();
    ticks_.clear();
    name_.clear();
    len_ = -1;
    t_ = 0;
    bars_ = true;
    running_ = false;
    return *this;
}
Cutscene& Cutscene::key(float t, const glm::vec3& pos, const glm::vec3& look, float fovDeg, float roll) {
    keys_.push_back({t, pos, look, glm::radians(fovDeg), roll});
    std::sort(keys_.begin(), keys_.end(), [](const Key& a, const Key& b) { return a.t < b.t; });
    return *this;
}
Cutscene& Cutscene::at(float t, Fn fn) {
    acts_.push_back({t, std::move(fn)});
    std::stable_sort(acts_.begin(), acts_.end(), [](const Act& a, const Act& b) { return a.t < b.t; });
    return *this;
}
Cutscene& Cutscene::line(float t, const std::string& speaker, const std::string& text, float dur) {
    return at(t, [speaker, text, dur] { ui::subtitle(speaker, text, dur); });
}
Cutscene& Cutscene::fade(float t0, float t1, float from, float to) {
    fades_.push_back({t0, t1, from, to, false});
    return *this;
}
Cutscene& Cutscene::blink(float t0, float dur) {
    fades_.push_back({t0, t0 + dur, 0, 1, true});
    return *this;
}
Cutscene& Cutscene::tick(Tick fn) {
    ticks_.push_back(std::move(fn));
    return *this;
}
Cutscene& Cutscene::bars(bool on) {
    bars_ = on;
    return *this;
}
Cutscene& Cutscene::length(float s) {
    len_ = s;
    return *this;
}
Cutscene& Cutscene::name(const std::string& n) {
    name_ = n;
    return *this;
}

float Cutscene::duration() const {
    if (len_ > 0) return len_;
    float d = 0;
    if (!keys_.empty()) d = keys_.back().t;
    for (auto& a : acts_) d = std::max(d, a.t);
    for (auto& f : fades_) d = std::max(d, f.t1);
    return d + 0.01f;
}

void Cutscene::start() {
    t_ = 0;
    running_ = true;
    for (auto& a : acts_) a.done = false;
}

bool Cutscene::update(Camera& cam, ScreenFx& fx, float dt) {
    if (!running_) return false;
    t_ += dt;
    barsT_ += ((bars_ ? 1.f : 0.f) - barsT_) * std::min(1.f, dt * 3.f);

    // ---- camera path ----
    if (!keys_.empty()) {
        int n = (int)keys_.size();
        if (n == 1 || t_ <= keys_[0].t) {
            cam.lookAt(keys_[0].pos, keys_[0].look);
            cam.fov = keys_[0].fov;
            cam.roll = keys_[0].roll;
        } else if (t_ >= keys_[n - 1].t) {
            cam.lookAt(keys_[n - 1].pos, keys_[n - 1].look);
            cam.fov = keys_[n - 1].fov;
            cam.roll = keys_[n - 1].roll;
        } else {
            int i = 0;
            while (i < n - 2 && t_ > keys_[i + 1].t) ++i;
            float u = (t_ - keys_[i].t) / std::max(1e-4f, keys_[i + 1].t - keys_[i].t);
            // ease in on the first segment and out on the last one
            if (i == 0 && i == n - 2) u = u * u * (3.f - 2.f * u);
            else if (i == 0) u = u * u * (2.f - u) * 0.5f + u * 0.5f;
            else if (i == n - 2) u = 1.f - (1.f - u) * (1.f - u) * (2.f - (1.f - u)) * 0.5f - (1.f - u) * 0.5f;
            auto K = [&](int k) -> const Key& { return keys_[std::clamp(k, 0, n - 1)]; };
            glm::vec3 p = catmull(K(i - 1).pos, K(i).pos, K(i + 1).pos, K(i + 2).pos, u);
            glm::vec3 l = catmull(K(i - 1).look, K(i).look, K(i + 1).look, K(i + 2).look, u);
            cam.lookAt(p, l);
            float s = u * u * (3.f - 2.f * u);
            cam.fov = glm::mix(K(i).fov, K(i + 1).fov, s);
            cam.roll = glm::mix(K(i).roll, K(i + 1).roll, s);
        }
    }

    // ---- fades / blinks ----
    for (auto& f : fades_) {
        if (t_ < f.t0) continue;
        float u = std::clamp((t_ - f.t0) / std::max(1e-4f, f.t1 - f.t0), 0.f, 1.f);
        if (f.blink) {
            if (t_ <= f.t1 + 0.05f) fx.blink = std::sin(u * 3.14159f);
        } else if (t_ <= f.t1 + 0.5f) {
            fx.fade = glm::mix(f.a, f.b, u);
        }
    }

    // ---- timed actions ----
    for (size_t k = 0; k < acts_.size(); ++k) {
        if (acts_[k].done || acts_[k].t > t_) continue;
        acts_[k].done = true;
        Fn fn = acts_[k].fn;  // may reset/replace this cutscene
        if (fn) fn();
        if (!running_) return false;
    }
    for (auto& tk : ticks_) tk(cam, t_, dt);

    if (t_ >= duration()) running_ = false;
    return running_;
}

void Cutscene::finish() {
    if (!running_) return;
    running_ = false;
    std::vector<Fn> rest;
    for (auto& a : acts_)
        if (!a.done) {
            a.done = true;
            rest.push_back(a.fn);
        }
    for (auto& fn : rest)
        if (fn) fn();
}
