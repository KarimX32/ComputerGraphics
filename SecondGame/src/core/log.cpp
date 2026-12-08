#include "core/log.h"

#include <cstdarg>
#include <cstdio>
#include <mutex>

static FILE* g_logFile = nullptr;
static std::mutex g_logMutex;

void logInit(const std::string& path) { g_logFile = std::fopen(path.c_str(), "w"); }

static void logV(const char* tag, const char* fmt, va_list ap) {
    char buf[4096];
    std::vsnprintf(buf, sizeof(buf), fmt, ap);
    std::lock_guard<std::mutex> lock(g_logMutex);
    std::printf("[%s] %s\n", tag, buf);
    if (g_logFile) {
        std::fprintf(g_logFile, "[%s] %s\n", tag, buf);
        std::fflush(g_logFile);
    }
}

void logInfo(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    logV("info", fmt, ap);
    va_end(ap);
}
void logWarn(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    logV("warn", fmt, ap);
    va_end(ap);
}
void logError(const char* fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    logV("ERROR", fmt, ap);
    va_end(ap);
}
