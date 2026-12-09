// Soundscape: decides every frame which ambience loops play and how loud, and fires the one-shots that come from
// state changes (footsteps, splashes, thunder after lightning, money, pickups, alarms). Sounds: core/audio.cpp.
#include <algorithm>
#include <cmath>

#include "core/audio.h"
#include "game/game.h"
#include "vehicles/vehicles.h"
#include "world/ocean.h"
#include "world/structures.h"
#include "world/worldgen.h"

using glm::vec3;

void Game::updateAudio(float dt) {
    using namespace audio;
    if (!audio::ready()) return;
    static float prevLightning = 0, stepAcc = 0, bubbleT = 2, alarmT = 0, heartT = 0, beepT = 0;
    static int prevMoney = INT32_MIN, prevItems = -1;
    static PState prevState = PState::Walk;
    static bool prevCs = false;

    if (paused_) {  // everything fades out while paused, except a quiet music bed
        loop(L_MUSIC, 0.25f);
        audio::update(dt);
        return;
    }
    if (mode_ == Mode::Menu || mode_ == Mode::Creator) {
        loop(L_MUSIC, 0.55f);
        loop(L_OCEAN, 0.18f);
        audio::update(dt);
        prevMoney = INT32_MIN;
        prevItems = -1;
        return;
    }

    const vec3 c = cam_.pos;
    float sea = ocean().heightAt(c.x, c.z);
    bool camUnder = c.y < sea - 0.05f;
    bool dream = st_.chapter == 0 && st_.cs.running();
    bool credits = st_.creditsT >= 0;

    // ---- how much open water is around the listener (8 probes on a ring) ----
    float water = 0;
    for (int k = 0; k < 8; ++k) {
        float a = k * 0.785f;
        if (world::height(c.x + std::cos(a) * 45.f, c.z + std::sin(a) * 45.f) < 0.f) water += 1.f / 8.f;
    }
    if (world::height(c.x, c.z) < 0) water = std::max(water, 0.6f);
    float alt = std::max(0.f, c.y - std::max(0.f, world::height(c.x, c.z)));
    float altFade = std::clamp(1.f - (alt - 10.f) / 90.f, 0.f, 1.f);
    bool day = env_.hours > 5.5f && env_.hours < 19.5f;
    float duck = camUnder ? 0.12f : 1.f;  // everything above the surface is muffled under water

    if (credits) {
        loop(L_MUSIC, 0.6f);
    } else if (dream) {
        float t = st_.cs.time();
        loop(L_UNDER, 0.7f);
        loop(L_DRONE, std::min(0.75f, 0.2f + t * 0.06f));
        // the detector hums and ticks in the dream
        beepT += dt * 1.6f;
        if (beepT > 1.f && t < 14.f) beepT = 0, play(S_BEEP, 0.18f, 0.9f);
        if (t > 8.6f && t < 15.8f) {  // heartbeat speeds up when you sense something
            heartT += dt * (1.0f + (t - 8.6f) * 0.25f);
            if (heartT > 1.f) heartT = 0, play(S_HEART, 0.55f);
        }
        bubbleT -= dt;
        if (bubbleT < 0) bubbleT = 0.8f + (float)(frameNo_ % 7) * 0.2f, play(S_BUBBLE, 0.25f, 0.8f + (frameNo_ % 5) * 0.1f);
    } else {
        // ---- weather + nature beds ----
        loop(L_OCEAN, water * altFade * (0.35f + env_.storm * 0.5f) * duck);
        loop(L_RAIN, env_.rain * 0.55f * duck * (camUnder ? 0.f : 1.f));
        loop(L_WIND, (0.06f + env_.storm * 0.45f + std::min(alt, 300.f) / 300.f * 0.25f) * duck);
        float land = 1.f - water;
        if (!camUnder && land > 0.3f && alt < 40.f) {
            if (day) loop(L_JUNGLE, land * (st_.onIsland ? 0.4f : 0.14f) * (1.f - env_.rain * 0.7f));
            else loop(L_NIGHT, land * 0.3f * (1.f - env_.rain * 0.6f));
        }
        if (camUnder) {
            loop(L_UNDER, 0.75f);
            bubbleT -= dt;
            if (bubbleT < 0) bubbleT = 2.5f + (float)(frameNo_ % 11) * 0.3f, play(S_BUBBLE, 0.35f, 0.8f + (frameNo_ % 5) * 0.1f);
        }
        // waterfall roar (pitched-down rain)
        float wfD = glm::length(waterfallPos_ - c);
        if (wfD < 160.f) loop(L_RAIN, std::pow(1.f - wfD / 160.f, 1.5f) * 0.8f * duck, 0.55f);
        // campfires
        float fireD = 1e9f;
        for (const auto& f : st_.fires)
            if (f.fuel > 0) fireD = std::min(fireD, glm::length(f.pos - c));
        if (fireD < 25.f) loop(L_FIRE, (1.f - fireD / 25.f) * 0.6f * duck);
    }

    // ---- thunder follows lightning (the further the storm, the longer the gap) ----
    if (env_.lightning > 0.8f && prevLightning < 0.5f) {
        float delay = 0.4f + (float)(frameNo_ % 13) * 0.12f;
        playLater(S_THUNDER, delay, 0.6f + env_.storm * 0.4f, 0.85f + (frameNo_ % 5) * 0.06f);
    }
    prevLightning = env_.lightning;

    // ---- vehicles ----
    int dk = veh::driving();
    if (dk == veh::Truck) {
        const veh::Vehicle& v = veh::get(veh::Truck);
        // engine note follows the gearbox rpm: it climbs through each gear and drops on every shift
        loop(L_ENGINE, 0.32f + v.rpm / 6500.f * 0.2f, 0.5f + v.rpm / 6500.f * 1.05f);
    } else if (dk == veh::Boat) {
        const veh::Vehicle& v = veh::get(veh::Boat);
        loop(L_OUTBOARD, 0.35f, 0.6f + std::abs(v.speed) / 17.f * 0.8f);
    }
    {  // the plane is heard whenever its engine runs (also in story flights and cutscenes)
        const veh::Vehicle& p = veh::get(veh::Plane);
        float d = glm::length(p.pos - c);
        if (p.present && p.throttle > 0.02f && d < 600.f && !p.crashed) {
            float near = dk == veh::Plane ? 1.f : std::clamp(1.f - d / 600.f, 0.f, 1.f);
            loop(L_PROP, (0.2f + p.throttle * 0.4f) * near * duck, 0.55f + p.throttle * 0.6f);
        }
        if (dk == veh::Plane && (p.engineFail || p.stallWarn > 0.5f) && !p.crashed) {
            alarmT -= dt;
            if (alarmT < 0) alarmT = 0.7f, play(S_ALARM, 0.35f);
        }
    }

    // ---- footsteps ----
    if (!player_.hidden && dk < 0 && player_.state == PState::Walk && player_.grounded && !st_.cs.running()) {
        float hs = glm::length(glm::vec2(player_.vel.x, player_.vel.z));
        float stride = player_.sprint ? 1.45f : (player_.crouch ? 0.6f : 0.75f);  // metres per footfall
        stepAcc += hs * dt;
        if (stepAcc > stride && hs > 0.3f) {
            stepAcc = 0;
            // what are we standing on?
            const glm::vec3& p = player_.pos;
            float terrain = world::height(p.x, p.z);
            Sfx sfx = S_STEP_GRASS;
            float vol = 1.f;
            bool indoors = false;
            for (const structures::Box& b : structures::interiors())
                if (p.x > b.min.x && p.x < b.max.x && p.z > b.min.z && p.z < b.max.z && p.y > b.min.y - 0.5f && p.y < b.max.y) indoors = true;
            float floorY = structures::floorHeight(p.x, p.z, p.y + 0.3f);
            const world::Rect& T = world::kTown;
            float gx = std::fmod(p.x - T.x0 + 120000.f, 120.f), gz = std::fmod(p.z - T.z0 + 120000.f, 120.f);
            bool street = T.contains(p.x, p.z, 8.f) && std::min({gx, 120.f - gx, gz, 120.f - gz}) < 8.5f;
            if (indoors) sfx = S_STEP_WOOD, vol = 0.8f;
            else if (floorY > terrain + 0.05f && floorY > p.y - 0.4f) sfx = S_STEP_HARD;  // slabs, piers, sidewalks, lots
            else if (street || world::roadDistance(p.x, p.z) < 6.5f) sfx = S_STEP_HARD;
            else {
                glm::vec4 bio = world::biome(p.x, p.z, terrain);
                if (bio.x > 0.5f) sfx = S_STEP_SAND, vol = 1.1f;
                else if (bio.y > 0.45f) sfx = S_STEP_LEAF;
                else sfx = S_STEP_GRASS;
            }
            vol *= player_.sprint ? 0.22f : 0.13f;
            if (player_.crouch) vol *= 0.45f;
            float pitch = 0.94f + 0.12f * (float)((frameNo_ * 2654435761u >> 8) % 1000) / 1000.f;  // small random variation
            play(sfx, vol, pitch);
        }
    } else
        stepAcc = 0;

    // ---- splashes: entering the water, or a swim stroke ----
    if ((player_.state == PState::Swim || player_.state == PState::Dive) && prevState == PState::Walk) play(S_SPLASH, 0.6f);
    if (player_.state == PState::Swim) {
        float hs = glm::length(glm::vec2(player_.vel.x, player_.vel.z));
        stepAcc += hs * dt;
        if (stepAcc > 1.6f) stepAcc = 0, play(S_SPLASH, 0.15f, 1.4f);
    }
    prevState = player_.state;

    // ---- money and items ----
    if (prevMoney != INT32_MIN && player_.money > prevMoney) play(S_CASH, 0.5f);
    prevMoney = player_.money;
    int items = 0;
    for (const auto& s : player_.pouch.s) items += s.count;
    if (prevItems >= 0 && items > prevItems && !st_.cs.running()) play(S_PICKUP, 0.45f);
    prevItems = items;

    if (st_.cs.running() != prevCs) heartT = beepT = 0;
    prevCs = st_.cs.running();
    audio::update(dt);
}
