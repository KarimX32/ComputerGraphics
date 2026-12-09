#pragma once
// Procedural sound: every sound in the game is synthesised at startup (noise, filters, oscillators) and played
// through miniaudio. No audio files, so nothing to license or ship. Loops are driven every frame with a target
// volume/pitch (they fade out when no longer requested); one-shots come from small voice pools.
namespace audio {
enum Loop { L_OCEAN, L_RAIN, L_WIND, L_ENGINE, L_PROP, L_OUTBOARD, L_UNDER, L_FIRE, L_JUNGLE, L_DRONE, L_MUSIC, L_NIGHT, L_SIREN, L_TRAFFIC, L_BUZZ, L_COUNT };
enum Sfx {
    S_STEP, S_SPLASH, S_SHOT, S_THUNDER, S_DIG, S_PICKUP, S_CASH, S_BEEP, S_PHONE, S_IMPACT,
    S_ALARM, S_STING, S_BUBBLE, S_CLICK, S_HEART, S_CHOP, S_HORN, S_HISS,
    S_STEP_SAND, S_STEP_GRASS, S_STEP_HARD, S_STEP_WOOD, S_STEP_LEAF,  // footsteps per surface
    S_COUNT
};

void init(bool muted);
void shutdown();
bool ready();
// Request a loop this frame (it keeps playing while requested; louder requests win).
void loop(Loop l, float volume, float pitch = 1.f);
void play(Sfx s, float volume = 1.f, float pitch = 1.f);
// Schedule a one-shot after `delay` seconds (thunder after the flash).
void playLater(Sfx s, float delay, float volume = 1.f, float pitch = 1.f);
void update(float dt);
void setMaster(float v);
float master();
}  // namespace audio
