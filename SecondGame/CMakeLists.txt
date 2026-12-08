cmake_minimum_required(VERSION 3.20)
project(DeepCurrent LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
cmake_policy(SET CMP0091 NEW)
# Static MSVC runtime: the exe runs without the Visual C++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ---- GLFW (window + input) ----
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)
add_subdirectory(external/glfw)

# ---- Game ----
file(GLOB_RECURSE GAME_SOURCES CONFIGURE_DEPENDS src/*.cpp src/*.h)
set(IMGUI_SOURCES
  external/imgui/imgui.cpp external/imgui/imgui_draw.cpp external/imgui/imgui_tables.cpp
  external/imgui/imgui_widgets.cpp external/imgui/imgui_demo.cpp
  external/imgui/backends/imgui_impl_glfw.cpp external/imgui/backends/imgui_impl_opengl3.cpp)

add_executable(DeepCurrent ${GAME_SOURCES} ${IMGUI_SOURCES}
  external/ufbx/ufbx.c external/miniaudio/miniaudio.c)

target_include_directories(DeepCurrent PRIVATE
  src external external/glm external/imgui external/imgui/backends)
target_compile_definitions(DeepCurrent PRIVATE
  GLFW_INCLUDE_NONE GLM_ENABLE_EXPERIMENTAL
  _CRT_SECURE_NO_WARNINGS NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(DeepCurrent PRIVATE glfw)

if(MSVC)
  target_compile_options(DeepCurrent PRIVATE /W3 /MP /permissive- /Zc:__cplusplus /utf-8
    $<$<CONFIG:Release>:/O2 /Oi /fp:fast>)
  # No console window in Release; keep it in Debug for logs.
  set_target_properties(DeepCurrent PROPERTIES
    LINK_FLAGS_RELEASE "/SUBSYSTEM:WINDOWS /ENTRY:mainCRTStartup /MAP"
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
  set_source_files_properties(external/ufbx/ufbx.c external/miniaudio/miniaudio.c PROPERTIES COMPILE_OPTIONS "/W0")
endif()

# ---- Asset baker (dev tool: converts downloaded source assets into assets/) ----
add_executable(AssetBaker tools/baker.cpp external/meshoptimizer/simplifier.cpp external/meshoptimizer/allocator.cpp)
target_include_directories(AssetBaker PRIVATE src external)
target_compile_definitions(AssetBaker PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
if(MSVC)
  target_compile_options(AssetBaker PRIVATE /W3 /MP /utf-8 $<$<CONFIG:Release>:/O2>)
endif()

# ---- Character baker (dev tool: Rocketbox FBX avatars/animations -> assets/characters) ----
add_executable(CharBaker tools/charbaker.cpp external/ufbx/ufbx.c external/meshoptimizer/simplifier.cpp external/meshoptimizer/allocator.cpp)
target_include_directories(CharBaker PRIVATE src external external/glm)
target_compile_definitions(CharBaker PRIVATE _CRT_SECURE_NO_WARNINGS NOMINMAX)
if(MSVC)
  target_compile_options(CharBaker PRIVATE /W3 /MP /utf-8 $<$<CONFIG:Release>:/O2>)
  set_source_files_properties(external/ufbx/ufbx.c PROPERTIES COMPILE_OPTIONS "/W0")
endif()
