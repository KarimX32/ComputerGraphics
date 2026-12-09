#pragma once
// Story + activity state shared by story.cpp (chapters) and activities.cpp (shops, detecting, fishing,
// sharks, hunting, crafting, fire, shelter, companions, plane repair).
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <vector>

#include "actors/character.h"
#include "game/cutscene.h"
#include "game/items.h"
#include "game/quests.h"

enum Counter {
    K_LOT_FOUND, K_SHORE_FOUND, K_DIVE_FOUND, K_BINNED, K_TREASURE_SOLD, K_FOOD_BOUGHT, K_SNAPPER, K_LIONFISH, K_GROUPER,
    K_TUNA, K_RELICS, K_DEER, K_BOAR, K_COOKED, K_RINGS, K_CRABS, K_LAGOON_FISH, K_CLUES, K_SALVAGE, K_LOGS_CLEARED,
    K_FISH_SOLD, K_COUNTERS
};

struct FishSchool {
    glm::vec3 center;
    int species;      // item id
    int count;
    float radius;
    bool protectedSpecies;
    float t = 0;
};

struct Shark {
    glm::vec3 pos, vel{0};
    glm::vec3 home;
    float angle = 0, r = 14.f, depth = 4.f;
    int state = 0;    // 0 circle, 1 charge, 2 flee
    float timer = 6.f;
    float tail = 0;
    bool dream = false;
    float bite = -1.f;   // 0..1 bite animation progress, < 0 = swimming
    float scale = 1.f;
};

struct Fire {
    glm::vec3 pos;
    float fuel = 1.f;    // burns down; add sticks
    int cooking = 0;     // item being cooked
    float cookT = 0;
};

struct Npc {
    Character ch;
    glm::vec3 pos{0};
    float yaw = 0, speed = 0;
    bool present = false, follow = false, lying = false;
    std::string name;
};

struct Order {
    int buyer;        // ShopKind as int
    int fish;
    int need, got = 0;
    int pricePer;
};

struct Ring {
    glm::vec3 pos;
    float yaw;
    bool passed = false;
};

struct StoryState {
    // chapter runner
    int chapter = -1;
    int step = 0;
    bool entered = false;
    float stepT = 0;
    std::vector<quest::Step> steps;
    Cutscene cs;
    bool csActive = false;
    float actHold = 0;
    int counters[K_COUNTERS] = {};
    size_t itemMark = 0;  // worldItems_ size when the current step was entered (its buried targets come after)
    // flags
    bool onIsland = false;
    bool license = false, planeOwned = false;
    bool notebook = false;
    bool shelter = false, shelter2 = false, rainCollector = false, smokeRack = false;
    float rainWater = 0;
    bool repaired[4] = {false, false, false, false};  // prop, fuel line, strut, battery
    bool fueled = false;
    int fines = 0;
    int planePrice = 32000;
    // activities
    int shopOpen = -1;     // ShopKind
    bool craftOpen = false;
    std::vector<FishSchool> schools;
    std::vector<Shark> sharks;
    std::vector<Fire> fires;
    std::vector<Order> orders;
    std::vector<Ring> rings;
    std::vector<glm::vec3> runwayLogs;
    Npc sam, uncle;
    glm::vec3 shelterPos{0}, stashPos{0};
    // detector + digging
    float detectSignal = 0, beepT = 0;
    int digTarget = -1;
    float digT = 0;
    // fishing
    int fishState = 0;     // 0 idle, 1 cast/waiting, 2 bite, 3 reeling
    glm::vec3 bobber{0};
    float fishT = 0, tension = 0.5f, reel = 0;
    int hooked = 0;
    // flight school / crash
    int flightTest = 0;    // 0 none, 1 takeoff, 2 rings, 3 landing, 4 done
    float flightT = 0;
    bool stormFlight = false;
    float creditsT = -1;
    bool dreamVM = false;    // prologue: first-person detector viewmodel + dive mask
    float dreamBreath = 0;   // 0..1 breathing cycle phase
    Inventory cargo{"Plane Cargo", 30, 500.f};
};
