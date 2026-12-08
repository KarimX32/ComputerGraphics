#pragma once
// Town life: traffic cars on the street grid (right-hand lanes, curved turns, traffic lights, car following,
// honking), pedestrians on the sidewalks (Rocketbox avatars), and a police patrol that chases the player for
// speeding or running a red light in sight of the patrol, or for 60 s after a 911 call (a pedestrian hit or a
// gunshot in town). Stopping next to the patrol car pays a small fine; getting far enough away loses them.
#include <glm/glm.hpp>

#include "render/renderer.h"

class Game;

namespace townlife {
// active: the player is on the mainland; lawful: the police may react (not during cutscenes).
void update(Game& g, float dt, bool active, bool lawful);
void submit(RenderList& list, const glm::vec3& camPos, float night);
// Traffic cars and pedestrians are solid for the player on foot.
bool pushOut(glm::vec3& pos, glm::vec3& vel, float r, float lo, float hi);
void reportShot(const glm::vec3& at);  // gunfire: witnesses in town call 911
bool chased();
void clear();
void debugCall();
void debugRow();   // test hook: all car models parked in a lane in front of the main-street sidewalk  // screenshot/test hook: a 911 call with the patrol car spawned nearby
int carCount();
int pedCount();
}  // namespace townlife
