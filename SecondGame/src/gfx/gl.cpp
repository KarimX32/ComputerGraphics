#include "gfx/gl.h"

#include <GLFW/glfw3.h>

#include "core/log.h"

#define DC_GL_DEFINE(ret, name, params) PFN_##name name = nullptr;
DC_GL_FUNCS(DC_GL_DEFINE)
#undef DC_GL_DEFINE

namespace gl {

bool load() {
    int missing = 0;
#define DC_GL_LOAD(ret, name, params)                                          \
    name = reinterpret_cast<PFN_##name>(glfwGetProcAddress(#name));            \
    if (!name) {                                                               \
        logError("OpenGL function missing: %s", #name);                        \
        ++missing;                                                             \
    }
    DC_GL_FUNCS(DC_GL_LOAD)
#undef DC_GL_LOAD
    return missing == 0;
}

static void DC_APIENTRY debugCallback(GLenum, GLenum type, GLuint id, GLenum severity, GLsizei,
                                      const GLchar* message, const void*) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    // 131185: "buffer will use VIDEO memory" style NVIDIA info, 131218: shader recompile perf warning.
    if (id == 131185 || id == 131218 || id == 131169 || id == 131204) return;
    if (severity == GL_DEBUG_SEVERITY_HIGH)
        logError("GL [%u type 0x%x]: %s", id, type, message);
    else
        logWarn("GL [%u type 0x%x]: %s", id, type, message);
}

void enableDebugOutput() {
    if (!glDebugMessageCallback) return;
    glEnable(GL_DEBUG_OUTPUT);
    glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
    glDebugMessageCallback(debugCallback, nullptr);
    glDebugMessageControl(GL_DONT_CARE, GL_DONT_CARE, GL_DEBUG_SEVERITY_NOTIFICATION, 0, nullptr, GL_FALSE);
}

void checkError(const char* where) {
    for (GLenum e = glGetError(); e != 0; e = glGetError()) logError("glGetError 0x%x at %s", e, where);
}

}  // namespace gl
