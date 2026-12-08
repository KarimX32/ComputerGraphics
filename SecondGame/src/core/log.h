#pragma once
#include <string>

// Logging to stdout (Debug console) and to deepcurrent.log next to the exe.
void logInit(const std::string& path);
void logInfo(const char* fmt, ...);
void logWarn(const char* fmt, ...);
void logError(const char* fmt, ...);
