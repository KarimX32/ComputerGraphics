#pragma once
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

struct Frustum {
    glm::vec4 planes[6];
    void fromMatrix(const glm::mat4& vp);
    bool sphere(const glm::vec3& c, float r) const;
    bool aabb(const glm::vec3& mn, const glm::vec3& mx) const;
};

struct Camera {
    glm::vec3 pos{0, 10, 0};
    float yaw = 0, pitch = 0, roll = 0;  // radians; yaw 0 looks down -Z
    float fov = glm::radians(65.f);
    float nearZ = 0.1f, farZ = 9000.f;
    float aspect = 16.f / 9.f;

    glm::vec3 forward() const;
    glm::vec3 right() const;
    glm::mat4 view() const;
    glm::mat4 proj() const;
    void lookAt(const glm::vec3& eye, const glm::vec3& target);
};
