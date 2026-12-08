#pragma once
// Quest framework: a chapter is an ordered list of steps. Each step has objective text, an optional
// waypoint, a completion condition checked every frame, on-enter / on-complete actions and an
// optional fallback interaction (so a chapter stays completable even when a gameplay system it
// would normally use isn't available). F9 skips a step: its skip action runs (teleport, grant
// items...) and then its normal completion.
#include <functional>
#include <glm/glm.hpp>
#include <string>

namespace quest {

// A waypoint that is resolved every frame, so it follows the world agent's map changes.
struct Target {
    enum Kind { None, Point, Poi, Anchor, Shop, Dyn } kind = None;
    std::string name;
    glm::vec3 p{0};      // Point, or fallback for Poi/Shop when the name/shop doesn't exist
    glm::vec3 off{0};    // added to the resolved position
    int shop = 0;        // structures::ShopKind
    std::function<glm::vec3()> fn;

    bool valid() const { return kind != None; }
    glm::vec3 resolve() const;
};
Target none();
Target at(const glm::vec3& p);
Target poi(const std::string& name, const glm::vec3& fallback = glm::vec3(0), const glm::vec3& off = glm::vec3(0));
Target anchor(const std::string& name, const glm::vec3& off = glm::vec3(0));
Target shop(int shopKind, const glm::vec3& fallback = glm::vec3(0));
Target dyn(std::function<glm::vec3()> fn);
bool poiExists(const std::string& name);

// How the player gets to a step (shown as a tag under the objective).
enum Need { N_ANY = 0, N_FOOT, N_TRUCK, N_TRAILER, N_BOAT, N_DIVE, N_PLANE, N_RAFT };

struct Step {
    using Fn = std::function<void()>;
    std::string id;         // logged; "d1_breakfast"
    std::string objective;  // top-left text
    std::string hintText;   // tutorial hint shown on enter
    std::string guideText;  // persistent how-to under the objective (where to go, what to buy, controls)
    int need = N_ANY;
    Target where;
    float radius = 0;       // > 0: reaching the target completes the step
    Fn enter, complete, skip;
    std::function<bool()> done;
    // fallback interaction at the target (or at the player when there is no target)
    std::string actText;
    Fn act;
    float actRadius = 3.f;
    float actTime = 0;      // > 0: hold-style progress bar before act runs
    bool idle = false;      // wait until the player isn't sleeping / waking before entering
    bool travel = false;    // (fast travel removed: you drive / sail / fly everywhere)

    // ---- fluent setters ----
    Step& to(const Target& t, float r = 0) { where = t; radius = r; return *this; }
    Step& on(Fn f) { enter = std::move(f); return *this; }
    Step& until(std::function<bool()> f) { done = std::move(f); return *this; }
    Step& then(Fn f) { complete = std::move(f); return *this; }
    Step& onSkip(Fn f) { skip = std::move(f); return *this; }
    Step& hint(const std::string& h) { hintText = h; return *this; }
    Step& fallback(const std::string& text, Fn f, float holdSeconds = 0, float r = 3.f) {
        actText = text; act = std::move(f); actTime = holdSeconds; actRadius = r; return *this;
    }
    Step& waitIdle() { idle = true; return *this; }
    Step& noTravel() { travel = false; return *this; }
    Step& guide(const std::string& g) { guideText = g; return *this; }
    Step& by(int n) { need = n; return *this; }
};

}  // namespace quest
