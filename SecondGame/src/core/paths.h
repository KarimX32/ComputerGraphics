#pragma once
#include <string>

// Finds the game's data root: the nearest folder (starting at the exe's folder and walking up)
// that contains both "shaders" and "assets". Works from build\Release\ and from a release zip.
namespace paths {
void init();
const std::string& root();
std::string shader(const std::string& name);  // root/shaders/name
std::string asset(const std::string& rel);    // root/assets/rel
bool exists(const std::string& path);
std::string readText(const std::string& path, bool* ok = nullptr);
std::string userDir();  // %APPDATA%/DeepCurrent (saves, settings)
}  // namespace paths
