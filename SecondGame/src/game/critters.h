#pragma once
// Small wildlife: venomous snakes on the island (coil, rattle a warning, strike if you step too close, then
// slither off; shootable, edible) and ambient insects/birds drawn as animated GPU billboards: mosquito swarms
// that bite on the island at dusk and near water (a campfire's smoke keeps them away), butterflies by day,
// fireflies at night, gulls over the beaches and glowing eyes in the island jungle after dark.
#include <glm/glm.hpp>

#include "render/renderer.h"

class Game;

namespace critters {
// play = full AI against the player (Play mode); false = animate only (free camera / screenshots).
void update(Game& g, float dt, const glm::vec3& center, bool island, bool play);
void submit(RenderList& list, const glm::vec3& camPos);
// rifle / bow ray: damages the nearest snake closer than maxT; returns true if one was hit.
bool shot(Game& g, const glm::vec3& o, const glm::vec3& d, float maxT, float dmg);
void debugSnake(const glm::vec3& at, float yaw);  // a coiled snake and a slithering one in front of `at`
void clear();
int snakeCount();
int ambientCount();  // insect / bird billboards drawn last frame
}  // namespace critters
