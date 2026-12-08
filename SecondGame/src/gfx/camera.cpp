#include "gfx/camera.h"

#include <cmath>

void Frustum::fromMatrix(const glm::mat4& m) {
    glm::mat4 t = glm::transpose(m);
    planes[0] = t[3] + t[0];
    planes[1] = t[3] - t[0];
    planes[2] = t[3] + t[1];
    planes[3] = t[3] - t[1];
    planes[4] = t[3] + t[2];
    planes[5] = t[3] - t[2];
    for (auto& p : planes) p /= glm::length(glm::vec3(p));
}

bool Frustum::sphere(const glm::vec3& c, float r) const {
    for (auto& p : planes)
        if (glm::dot(glm::vec3(p), c) + p.w < -r) return false;
    return true;
}

bool Frustum::aabb(const glm::vec3& mn, const glm::vec3& mx) const {
    for (auto& p : planes) {
        glm::vec3 v{p.x > 0 ? mx.x : mn.x, p.y > 0 ? mx.y : mn.y, p.z > 0 ? mx.z : mn.z};
        if (glm::dot(glm::vec3(p), v) + p.w < 0) return false;
    }
    return true;
}

glm::vec3 Camera::forward() const {
    return {-std::sin(yaw) * std::cos(pitch), std::sin(pitch), -std::cos(yaw) * std::cos(pitch)};
}
glm::vec3 Camera::right() const { return {std::cos(yaw), 0, -std::sin(yaw)}; }

glm::mat4 Camera::view() const {
    glm::vec3 f = forward();
    glm::vec3 up{0, 1, 0};
    glm::mat4 v = glm::lookAt(pos, pos + f, up);
    if (roll != 0) v = glm::rotate(glm::mat4(1), roll, glm::vec3(0, 0, 1)) * v;
    return v;
}

glm::mat4 Camera::proj() const { return glm::perspective(fov, aspect, nearZ, farZ); }

void Camera::lookAt(const glm::vec3& eye, const glm::vec3& target) {
    pos = eye;
    glm::vec3 d = glm::normalize(target - eye);
    pitch = std::asin(glm::clamp(d.y, -1.f, 1.f));
    yaw = std::atan2(-d.x, -d.z);
}
