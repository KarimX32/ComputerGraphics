#pragma once
// Wildlife: roe deer (graze / wander / flee) and wild boar (wander / charge / gore the player) that spawn in
// forest and jungle around the player. Animals use Rocketbox animal rigs with procedural quadruped gaits.
// Shoot them with the rifle (ammo) or bow (arrows); skin a carcass with a knife for meat and hide.
#include <glm/glm.hpp>

#include "render/renderer.h"

class Game;

namespace wildlife {
// play = full AI against the player (Play mode); false = animate only (free camera / screenshots).
void update(Game& g, float dt, const glm::vec3& center, bool play);
void submit(RenderList& list, const glm::vec3& camPos);
void debugSpawn(const glm::vec3& at, float yaw);  // a deer and a boar in front of `at` (screenshot views)
void clear();
void spawnHerd(bool boar, const glm::vec3& at, int n);
int kills(bool boar);
}  // namespace wildlife
