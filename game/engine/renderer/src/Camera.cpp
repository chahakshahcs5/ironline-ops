#include "engine/renderer/Camera.hpp"
#include "engine/input/InputState.hpp"

#include <SDL3/SDL_scancode.h>
#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace engine::renderer {

void Camera::SetOrientation(float yawDeg, float pitchDeg) {
    m_yawDeg = yawDeg;
    m_pitchDeg = std::clamp(pitchDeg, -89.0f, 89.0f);
}

void Camera::SetRollDeg(float rollDeg) {
    m_rollDeg = std::clamp(rollDeg, -25.0f, 25.0f);
}

void Camera::LookAt(const glm::vec3& target) {
    const glm::vec3 dir = glm::normalize(target - m_position);
    m_pitchDeg = std::clamp(glm::degrees(std::asin(std::clamp(dir.y, -1.0f, 1.0f))), -89.0f, 89.0f);
    m_yawDeg = glm::degrees(std::atan2(dir.z, dir.x));
}

void Camera::SetPerspective(float fovYDeg, float nearPlane, float farPlane) {
    m_fovYDeg = std::clamp(fovYDeg, 25.0f, 120.0f);
    m_nearPlane = std::max(0.01f, nearPlane);
    m_farPlane = std::max(m_nearPlane + 1.0f, farPlane);
}

glm::vec3 Camera::Forward() const {
    const float yawRad = glm::radians(m_yawDeg);
    const float pitchRad = glm::radians(m_pitchDeg);
    const float cosPitch = std::cos(pitchRad);
    return glm::normalize(glm::vec3(
        std::cos(yawRad) * cosPitch,
        std::sin(pitchRad),
        std::sin(yawRad) * cosPitch));
}

glm::vec3 Camera::Right() const {
    const glm::vec3 baseRight = glm::normalize(glm::cross(Forward(), glm::vec3(0.0f, 1.0f, 0.0f)));
    if (std::abs(m_rollDeg) < 0.01f) {
        return baseRight;
    }
    return glm::normalize(glm::cross(Forward(), Up()));
}

glm::vec3 Camera::Up() const {
    const glm::vec3 fwd = Forward();
    const glm::vec3 baseRight = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
    const glm::vec3 baseUp = glm::normalize(glm::cross(baseRight, fwd));
    if (std::abs(m_rollDeg) < 0.01f) {
        return baseUp;
    }
    const float r = glm::radians(m_rollDeg);
    return glm::normalize(baseUp * std::cos(r) + baseRight * std::sin(r));
}

void Camera::UpdateFreeFly(const engine::input::InputState& input, float dt) {
    // Scroll adjusts speed
    const float scroll = input.ScrollDeltaY();
    if (std::abs(scroll) > 0.001f) {
        m_moveSpeed = std::clamp(m_moveSpeed * std::pow(1.15f, scroll), 0.5f, 60.0f);
    }

    // Look
    const float dx = input.MouseDeltaX();
    const float dy = input.MouseDeltaY();
    if (dx != 0.0f || dy != 0.0f) {
        m_yawDeg += dx * m_lookSensitivity;
        m_pitchDeg = std::clamp(m_pitchDeg - dy * m_lookSensitivity, -89.0f, 89.0f);
    }

    // Move
    glm::vec3 moveDir(0.0f);
    const glm::vec3 fwd = Forward();
    const glm::vec3 right = Right();

    if (input.IsKeyDown(SDL_SCANCODE_W) || input.IsKeyDown(SDL_SCANCODE_UP)) {
        moveDir += fwd;
    }
    if (input.IsKeyDown(SDL_SCANCODE_S) || input.IsKeyDown(SDL_SCANCODE_DOWN)) {
        moveDir -= fwd;
    }
    if (input.IsKeyDown(SDL_SCANCODE_D) || input.IsKeyDown(SDL_SCANCODE_RIGHT)) {
        moveDir += right;
    }
    if (input.IsKeyDown(SDL_SCANCODE_A) || input.IsKeyDown(SDL_SCANCODE_LEFT)) {
        moveDir -= right;
    }
    if (input.IsKeyDown(SDL_SCANCODE_E) || input.IsKeyDown(SDL_SCANCODE_SPACE)) {
        moveDir += glm::vec3(0.0f, 1.0f, 0.0f);
    }
    if (input.IsKeyDown(SDL_SCANCODE_Q) || input.IsKeyDown(SDL_SCANCODE_LCTRL)) {
        moveDir -= glm::vec3(0.0f, 1.0f, 0.0f);
    }

    if (glm::dot(moveDir, moveDir) > 1e-6f) {
        float speed = m_moveSpeed;
        if (input.IsKeyDown(SDL_SCANCODE_LSHIFT)) {
            speed *= 2.5f;
        }
        m_position += glm::normalize(moveDir) * speed * dt;
    }
}

glm::mat4 Camera::ViewMatrix() const {
    return glm::lookAtRH(m_position, m_position + Forward(), Up());
}

glm::mat4 Camera::ProjectionMatrix(float aspectRatio, bool homogeneousDepth) const {
    const float safeAspect = (aspectRatio > 0.01f) ? aspectRatio : 1.0f;
    const float fovRad = glm::radians(m_fovYDeg);
    if (homogeneousDepth) {
        // OpenGL / WebGL NDC z in [-1, 1]
        return glm::perspectiveRH_NO(fovRad, safeAspect, m_nearPlane, m_farPlane);
    }
    // D3D11 / D3D12 / Vulkan / Metal NDC z in [0, 1]
    return glm::perspectiveRH_ZO(fovRad, safeAspect, m_nearPlane, m_farPlane);
}

} // namespace engine::renderer
