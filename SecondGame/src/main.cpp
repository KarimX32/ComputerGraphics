#include <memory>
// Deep Current: an open-world survival story, rendered with a hand-written OpenGL 4.3 engine.
#include <GLFW/glfw3.h>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>

#include "core/audio.h"
#include "core/input.h"
#include "core/jobs.h"
#include "core/log.h"
#include "core/paths.h"
#include "game/game.h"
#include "gfx/gl.h"

static void glfwError(int code, const char* msg) { logError("GLFW %d: %s", code, msg); }

int main(int argc, char** argv) {
    paths::init();
    logInit(paths::userDir() + "/deepcurrent.log");
    logInfo("Data root: %s", paths::root().c_str());

    glfwSetErrorCallback(glfwError);
    if (!glfwInit()) return 1;
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
#ifndef NDEBUG
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GLFW_TRUE);
#endif
    glfwWindowHint(GLFW_SAMPLES, 0);
    GLFWmonitor* mon = glfwGetPrimaryMonitor();
    const GLFWvidmode* vm = mon ? glfwGetVideoMode(mon) : nullptr;
    int ww = vm ? (int)(vm->width * 0.85f) : 1600, wh = vm ? (int)(vm->height * 0.85f) : 900;
    // test / screenshot runs: open off-screen, undecorated and without stealing focus (so they never pop up in front of you)
    bool testRun = false;
    for (int i = 1; i < argc; ++i)
        if (std::string(argv[i]) == "--shot") testRun = true;
    if (testRun) {
        glfwWindowHint(GLFW_FOCUS_ON_SHOW, GLFW_FALSE);
        glfwWindowHint(GLFW_FOCUSED, GLFW_FALSE);
        glfwWindowHint(GLFW_DECORATED, GLFW_FALSE);
        glfwWindowHint(GLFW_FLOATING, GLFW_FALSE);
        glfwWindowHint(GLFW_VISIBLE, GLFW_FALSE);  // hidden: never shown on any monitor
        glfwWindowHint(GLFW_POSITION_X, -ww - 400);
        glfwWindowHint(GLFW_POSITION_Y, 0);
    }
    GLFWwindow* win = glfwCreateWindow(ww, wh, "Deep Current", nullptr, nullptr);
    if (!win) {
        logError("Could not create an OpenGL 4.3 window. Update your graphics driver.");
        std::fprintf(stderr, "OpenGL 4.3 is required.\n");
        glfwTerminate();
        return 1;
    }
    if (vm && !testRun) glfwSetWindowPos(win, (vm->width - ww) / 2, (vm->height - wh) / 2);
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);
    if (!gl::load()) {
        logError("OpenGL loader failed");
        return 1;
    }
    gl::enableDebugOutput();
    logInfo("GL %s | %s | %s", (const char*)glGetString(GL_VERSION), (const char*)glGetString(GL_RENDERER),
            (const char*)glGetString(GL_VENDOR));

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    ImGui_ImplGlfw_InitForOpenGL(win, true);
    ImGui_ImplOpenGL3_Init("#version 430");
    input::init(win);

    {
        auto gamePtr = std::make_unique<Game>();  // heap: Game is large (pose arrays, world state)
        Game& game = *gamePtr;
        game.init(win);
        // --shot <file.png> [view] [hours] [frames]  (fixed 1/30 s steps so cutscene timing is reproducible)
        bool fixedStep = false;
        for (int i = 1; i < argc; ++i)
            if (std::string(argv[i]) == "--shot" && i + 1 < argc) {
                std::string view = i + 2 < argc ? argv[i + 2] : "marina";
                float hours = i + 3 < argc ? (float)std::atof(argv[i + 3]) : 12.f;
                int frames = i + 4 < argc ? std::atoi(argv[i + 4]) : 240;
                game.setAutoShot(argv[i + 1], view, hours, frames);
                fixedStep = true;
            }
        auto last = std::chrono::high_resolution_clock::now();
        while (!glfwWindowShouldClose(win) && !game.wantsQuit()) {
            glfwPollEvents();
            auto now = std::chrono::high_resolution_clock::now();
            float dt = std::chrono::duration<float>(now - last).count();
            last = now;
            dt = fixedStep ? 1.f / 30.f : std::min(dt, 0.1f);
            int fw, fh;
            glfwGetFramebufferSize(win, &fw, &fh);
            if (fw == 0 || fh == 0) {
                glfwWaitEventsTimeout(0.1);
                continue;
            }
            ImGui_ImplOpenGL3_NewFrame();
            ImGui_ImplGlfw_NewFrame();
            ImGui::NewFrame();
            input::setBlocked(io.WantCaptureKeyboard && !input::captured(), io.WantCaptureMouse && !input::captured());
            input::beginFrame();
            jobs().runMain(12);
            game.frame(dt, fw, fh);
            ImGui::Render();
            ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
            game.endFrame(fw, fh);
            glfwSwapBuffers(win);
        }
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    audio::shutdown();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}
