#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace engine::renderer::detail {

inline constexpr float kPi = 3.14159265f;

inline uint32_t PackAbgr(const glm::vec4& c) {
    const uint32_t r = static_cast<uint32_t>(std::clamp(c.r, 0.0f, 1.0f) * 255.0f + 0.5f);
    const uint32_t g = static_cast<uint32_t>(std::clamp(c.g, 0.0f, 1.0f) * 255.0f + 0.5f);
    const uint32_t b = static_cast<uint32_t>(std::clamp(c.b, 0.0f, 1.0f) * 255.0f + 0.5f);
    const uint32_t a = static_cast<uint32_t>(std::clamp(c.a, 0.0f, 1.0f) * 255.0f + 0.5f);
    return (a << 24) | (b << 16) | (g << 8) | r;
}

inline void GetCellUvBounds(uint8_t cell, float& u0, float& v0, float& u1, float& v1) {
    const int col = cell % 4;
    const int row = cell / 4;
    constexpr float padU = 2.5f / 1024.0f;
    constexpr float padV = 2.5f / 768.0f;
    u0 = static_cast<float>(col) * 0.25f + padU;
    u1 = static_cast<float>(col + 1) * 0.25f - padU;
    v0 = static_cast<float>(row) / 3.0f + padV;
    v1 = static_cast<float>(row + 1) / 3.0f - padV;
}

inline glm::mat4 BuildAlignedMatrix(const glm::vec3& center, const glm::vec3& dir, const glm::vec3& scale) {
    const glm::vec3 d = glm::normalize(dir);
    const glm::vec3 refUp = (std::abs(d.y) < 0.99f)
        ? glm::vec3(0.0f, 1.0f, 0.0f)
        : glm::vec3(1.0f, 0.0f, 0.0f);
    const glm::vec3 right = glm::normalize(glm::cross(refUp, d));
    const glm::vec3 up = glm::cross(d, right);
    glm::mat4 mtx(1.0f);
    mtx[0] = glm::vec4(right * scale.x, 0.0f);
    mtx[1] = glm::vec4(up * scale.y, 0.0f);
    mtx[2] = glm::vec4(d * scale.z, 0.0f);
    mtx[3] = glm::vec4(center, 1.0f);
    return mtx;
}

} // namespace engine::renderer::detail
