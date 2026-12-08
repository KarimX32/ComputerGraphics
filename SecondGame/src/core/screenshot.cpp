#include "core/screenshot.h"

#include <vector>

#include "core/log.h"
#include "gfx/gl.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"

bool saveScreenshot(const std::string& path, int w, int h) {
    std::vector<unsigned char> px((size_t)w * h * 3);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, px.data());
    stbi_flip_vertically_on_write(1);
    bool ok = stbi_write_png(path.c_str(), w, h, 3, px.data(), w * 3) != 0;
    logInfo("Screenshot %s -> %s", ok ? "saved" : "FAILED", path.c_str());
    return ok;
}
