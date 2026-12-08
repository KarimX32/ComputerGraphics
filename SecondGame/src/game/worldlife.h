#pragma once
// Life around the hometown that isn't traffic: shopkeepers behind their counters (they turn to you, wave and
// greet you), shelves and counters stocked with the real item meshes (fish on ice, rifles on racks, tanks,
// bait, treasure under glass), aquarium fish, moored boats bobbing in the marina, boats sailing offshore with
// foam wakes and navigation lights, and an active airfield: parked planes, a windsock and a Cessna flying
// touch-and-go circuits with a spinning propeller, strobes and engine sound.
#include <glm/glm.hpp>

#include "render/renderer.h"

class Particles;

namespace worldlife {
// eye: the player (Play) or the free camera; mainland: false on the island (everything here is skipped).
// planeBusy: the player is using the airfield (flying / taxiing): the circuit plane stays away.
void update(float dt, const glm::vec3& eye, bool mainland, bool planeBusy, bool play);
void submit(RenderList& list, const glm::vec3& cam, float night, Particles& parts);
glm::vec3 circuitPlanePos();  // test hook (screenshots)
}  // namespace worldlife
