#pragma once
#include <glm/glm.hpp>

// Ocean wave model shared by the GPU (shaders/common.glsl gerstnerOffset) and the CPU
// (buoyancy, swimming, boat motion). Eight Gerstner waves spread around the wind direction.
struct Ocean {
    glm::vec4 waves[8];  // xy dir, z steepness, w wavelength
    int count = 8;
    float amp = 0.6f;    // amplitude scale (calm 0.4 .. storm 1.25)
    float foam = 0.1f;
    float time = 0.f;
    float windAngle = 0.6f;
    float seaLevel = 0.f;

    void configure(float storminess, float windAngleRad);
    // Displacement of the surface point that started at xz (Gerstner moves points sideways too).
    glm::vec3 offset(glm::vec2 xz, glm::vec3* normal = nullptr) const;
    // Surface height at a world position (inverts the horizontal displacement iteratively).
    float heightAt(float x, float z, glm::vec3* normal = nullptr) const;
};

Ocean& ocean();
