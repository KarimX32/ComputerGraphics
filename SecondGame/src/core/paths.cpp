#include "core/paths.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "core/log.h"

#ifdef _WIN32
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace paths {

static std::string g_root;

void init() {
    fs::path start = fs::current_path();
#ifdef _WIN32
    wchar_t buf[MAX_PATH];
    if (GetModuleFileNameW(nullptr, buf, MAX_PATH)) start = fs::path(buf).parent_path();
#endif
    for (fs::path p = start; !p.empty(); p = p.parent_path()) {
        if (fs::exists(p / "shaders") && fs::exists(p / "assets")) {
            g_root = p.string();
            break;
        }
        if (p == p.parent_path()) break;
    }
    if (g_root.empty()) g_root = fs::current_path().string();
}

const std::string& root() { return g_root; }
std::string shader(const std::string& name) { return (fs::path(g_root) / "shaders" / name).string(); }
std::string asset(const std::string& rel) { return (fs::path(g_root) / "assets" / rel).string(); }
bool exists(const std::string& path) {
    std::error_code ec;
    return fs::exists(path, ec);
}

std::string readText(const std::string& path, bool* ok) {
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        if (ok) *ok = false;
        return {};
    }
    std::stringstream ss;
    ss << f.rdbuf();
    if (ok) *ok = true;
    return ss.str();
}

std::string userDir() {
    const char* appdata = std::getenv("APPDATA");
    fs::path p = appdata ? fs::path(appdata) / "DeepCurrent" : fs::path(g_root) / "saves";
    if (const char* over = std::getenv("DC_USERDIR")) p = over;  // dev: one log/save dir per checkout
    std::error_code ec;
    fs::create_directories(p, ec);
    return p.string();
}

}  // namespace paths
