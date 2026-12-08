#pragma once
#include <string>

// Saves the current backbuffer (w x h) as a PNG. Used by F12 and the --shot command-line mode.
bool saveScreenshot(const std::string& path, int w, int h);
