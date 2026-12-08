#pragma once
// Procedural reef patches on the seabed (corals, boulders, swaying seagrass). See reef.cpp.
#include <cstdint>
#include <glm/glm.hpp>

#include "render/renderer.h"

namespace reef {
void build(const glm::vec3& center, float radius, uint32_t seed, float density = 1.f);
void clear();
void submit(RenderList& list, const glm::vec3& cam, float time);
}  // namespace reef
