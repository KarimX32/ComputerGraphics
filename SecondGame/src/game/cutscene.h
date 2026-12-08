#pragma once
// Small cutscene player used by the story: a camera path (Catmull-Rom spline through keyed
// positions, each with its own look-at target and FOV), letterbox bars, subtitles, fades/blinks
// and timed actions. Built with a fluent API, e.g.
//   cs.reset().bars().key(0, eye0, look0).key(6, eye1, look1).line(1, "Sam", "Hey!").at(6, [..]{..});
// Timed actions never get lost: skipping (F9) runs every remaining action in order.
#include <functional>
#include <glm/glm.hpp>
#include <string>
#include <vector>

struct Camera;
struct ScreenFx;

class Cutscene {
public:
    using Fn = std::function<void()>;
    // Per-frame hook: (camera, time since start, dt). Runs after the camera path, may override it.
    using Tick = std::function<void(Camera&, float t, float dt)>;

    Cutscene& reset();
    Cutscene& key(float t, const glm::vec3& pos, const glm::vec3& look, float fovDeg = 50.f, float roll = 0.f);
    Cutscene& at(float t, Fn fn);
    Cutscene& line(float t, const std::string& speaker, const std::string& text, float dur = 3.6f);
    Cutscene& fade(float t0, float t1, float from, float to);  // fx.fade ramp (1 = black)
    Cutscene& blink(float t0, float dur = 0.45f);              // eyes close + open
    Cutscene& tick(Tick fn);
    Cutscene& bars(bool on = true);
    Cutscene& length(float seconds);
    Cutscene& name(const std::string& n);

    void start();
    // Returns true while running. Writes the camera (when there are keys) and fx.
    bool update(Camera& cam, ScreenFx& fx, float dt);
    void finish();  // run the remaining actions now (skip)
    bool running() const { return running_; }
    float time() const { return t_; }
    float duration() const;
    float barsAmount() const { return barsT_; }
    const std::string& title() const { return name_; }

private:
    struct Key {
        float t;
        glm::vec3 pos, look;
        float fov, roll;
    };
    struct Act {
        float t;
        Fn fn;
        bool done = false;
    };
    struct Ramp {
        float t0, t1, a, b;
        bool blink;
    };
    std::vector<Key> keys_;
    std::vector<Act> acts_;
    std::vector<Ramp> fades_;
    std::vector<Tick> ticks_;
    std::string name_;
    float len_ = -1, t_ = 0, barsT_ = 0;
    bool bars_ = true, running_ = false;
};

// Catmull-Rom helpers (also used by the ring course / ending flight paths).
glm::vec3 catmull(const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2, const glm::vec3& p3, float t);
glm::vec3 splineAt(const std::vector<glm::vec3>& pts, float u);  // u in [0, 1] across all points
