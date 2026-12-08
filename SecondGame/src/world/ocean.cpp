#include "world/ocean.h"

#include <cmath>

Ocean& ocean() {
    static Ocean o = [] {
        Ocean x;
        x.configure(0.2f, 0.6f);
        return x;
    }();
    return o;
}

void Ocean::configure(float storm, float windAngleRad) {
    windAngle = windAngleRad;
    // wavelengths from swell to ripples; steepness split so the sum stays < 1 (no loops)
    const float lengths[8] = {78.f, 41.f, 23.f, 14.f, 8.5f, 5.3f, 3.4f, 2.2f};
    const float steep[8] = {0.10f, 0.11f, 0.10f, 0.09f, 0.08f, 0.07f, 0.06f, 0.05f};
    const float spread[8] = {0.0f, 0.45f, -0.35f, 0.8f, -0.7f, 1.2f, -1.1f, 0.25f};
    for (int i = 0; i < 8; ++i) {
        float a = windAngle + spread[i];
        waves[i] = glm::vec4(std::cos(a), std::sin(a), steep[i], lengths[i]);
    }
    count = 8;
    amp = 0.45f + storm * 0.8f;
    foam = 0.05f + storm * 0.9f;
}

glm::vec3 Ocean::offset(glm::vec2 xz, glm::vec3* normal) const {
    glm::vec3 off(0), T(1, 0, 0), B(0, 0, 1);
    for (int i = 0; i < count; ++i) {
        const glm::vec4& w = waves[i];
        glm::vec2 d = glm::normalize(glm::vec2(w.x, w.y));
        float k = 6.2831853f / w.w;
        float c = std::sqrt(9.81f / k);
        float s = w.z * amp;
        float a = s / k;
        float f = k * (glm::dot(d, xz) - c * time);
        float sf = std::sin(f), cf = std::cos(f);
        off += glm::vec3(d.x * a * cf, a * sf, d.y * a * cf);
        T += glm::vec3(-d.x * d.x * s * sf, d.x * s * cf, -d.x * d.y * s * sf);
        B += glm::vec3(-d.x * d.y * s * sf, d.y * s * cf, -d.y * d.y * s * sf);
    }
    if (normal) *normal = glm::normalize(glm::cross(B, T));
    return off;
}

float Ocean::heightAt(float x, float z, glm::vec3* normal) const {
    glm::vec2 target(x, z), p = target;
    glm::vec3 off;
    for (int it = 0; it < 4; ++it) {
        off = offset(p);
        p = target - glm::vec2(off.x, off.z);
    }
    off = offset(p, normal);
    return seaLevel + off.y;
}
