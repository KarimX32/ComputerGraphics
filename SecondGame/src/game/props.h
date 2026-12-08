#pragma once
#include <glm/glm.hpp>
#include <string>

#include "gfx/mesh.h"
#include "render/renderer.h"

class Model;

// Procedural meshes for every item (held tools, pickups, food, fish, treasure) and small world
// props (bins, campfire pieces, crates). All are WorldVertex meshes (per-vertex material layer +
// tint) so a multi-part prop is a single draw. Convention for items: grip/centre at the origin,
// pointing direction -Z, top +Y.
namespace props {
void init();
const Mesh* item(int id);              // never null (falls back to a generic box)
const Mesh* get(const std::string& n); // world props: "bin", "campfire", "firewood", "crate", ...
// Hand-bone space transform for a held item (maps item -Z to the forearm direction).
glm::mat4 handOffset(int id);
// Size hint for pickups lying on the ground (scale applied when dropped).
float groundScale(int id);
// Registers (or replaces) the mesh of an item (systems that add new items, e.g. survival).
void define(int id, Mesh&& m);
// Real scanned/downloaded model for an item (assets/models, see CREDITS.md), already turned and scaled
// to the procedural mesh frame above via `fit`. nullptr when the item has none (draw item() instead).
const Model* itemModel(int id, glm::mat4* fit = nullptr);
// Draws an item with its real model when there is one, else its procedural mesh.
void drawItem(RenderList& list, int id, const glm::mat4& M, bool shadows = true);
}  // namespace props
