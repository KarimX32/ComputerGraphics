#pragma once
#include <glm/glm.hpp>

struct GLFWwindow;

// Keyboard/mouse state with per-frame edge detection.
namespace input {
void init(GLFWwindow* w);
void beginFrame();  // call once per frame before game update
bool down(int key);
bool pressed(int key);
bool released(int key);
bool mouseDown(int button);
bool mousePressed(int button);
bool mouseReleased(int button);
glm::vec2 mouseDelta();
float scroll();
void setCaptured(bool captured);
bool captured();
// When ImGui wants the keyboard/mouse the game ignores them.
void setBlocked(bool keyboard, bool mouse);
}  // namespace input
