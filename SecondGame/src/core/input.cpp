#include "core/input.h"

#include <GLFW/glfw3.h>

#include <cstring>

namespace input {

static GLFWwindow* g_win = nullptr;
static bool g_keys[GLFW_KEY_LAST + 1], g_prevKeys[GLFW_KEY_LAST + 1];
static bool g_mouse[8], g_prevMouse[8];
static double g_mx = 0, g_my = 0, g_pmx = 0, g_pmy = 0;
static float g_scroll = 0, g_scrollAcc = 0;
static bool g_captured = false, g_blockK = false, g_blockM = false;

static void scrollCb(GLFWwindow*, double, double y) { g_scrollAcc += (float)y; }

void init(GLFWwindow* w) {
    g_win = w;
    glfwSetScrollCallback(w, scrollCb);
    glfwGetCursorPos(w, &g_mx, &g_my);
    g_pmx = g_mx;
    g_pmy = g_my;
}

void beginFrame() {
    std::memcpy(g_prevKeys, g_keys, sizeof(g_keys));
    std::memcpy(g_prevMouse, g_mouse, sizeof(g_mouse));
    for (int k = GLFW_KEY_SPACE; k <= GLFW_KEY_LAST; ++k) g_keys[k] = glfwGetKey(g_win, k) == GLFW_PRESS;
    for (int b = 0; b < 8; ++b) g_mouse[b] = glfwGetMouseButton(g_win, b) == GLFW_PRESS;
    g_pmx = g_mx;
    g_pmy = g_my;
    glfwGetCursorPos(g_win, &g_mx, &g_my);
    g_scroll = g_scrollAcc;
    g_scrollAcc = 0;
}

bool down(int k) { return !g_blockK && g_keys[k]; }
bool pressed(int k) { return !g_blockK && g_keys[k] && !g_prevKeys[k]; }
bool released(int k) { return !g_blockK && !g_keys[k] && g_prevKeys[k]; }
bool mouseDown(int b) { return !g_blockM && g_mouse[b]; }
bool mousePressed(int b) { return !g_blockM && g_mouse[b] && !g_prevMouse[b]; }
bool mouseReleased(int b) { return !g_blockM && !g_mouse[b] && g_prevMouse[b]; }
glm::vec2 mouseDelta() { return g_captured ? glm::vec2((float)(g_mx - g_pmx), (float)(g_my - g_pmy)) : glm::vec2(0); }
float scroll() { return g_blockM ? 0.f : g_scroll; }

void setCaptured(bool c) {
    if (c == g_captured) return;
    g_captured = c;
    glfwSetInputMode(g_win, GLFW_CURSOR, c ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
    if (c && glfwRawMouseMotionSupported()) glfwSetInputMode(g_win, GLFW_RAW_MOUSE_MOTION, GLFW_TRUE);
    glfwGetCursorPos(g_win, &g_mx, &g_my);
    g_pmx = g_mx;
    g_pmy = g_my;
}
bool captured() { return g_captured; }
void setBlocked(bool k, bool m) {
    g_blockK = k;
    g_blockM = m;
}

}  // namespace input
