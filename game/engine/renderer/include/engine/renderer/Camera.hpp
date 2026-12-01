#pragma once

#include <glm/glm.hpp>

namespace engine::input {
class InputState;
}

namespace engine::renderer {

class Camera {
public:
    void SetPosition(const glm::vec3& pos) { m_position = pos; }
    void SetOrientation(float yawDeg, float pitchDeg);
    void SetRollDeg(float rollDeg);
    void LookAt(const glm::vec3& target);
    void SetPerspective(float fovYDeg, float nearPlane, float farPlane);
    void SetMoveSpeed(float speed) { m_moveSpeed = speed; }
    void SetLookSensitivity(float sensitivity) { m_lookSensitivity = sensitivity; }

    void UpdateFreeFly(const engine::input::InputState& input, float dt);

    [[nodiscard]] glm::mat4 ViewMatrix() const;
    [[nodiscard]] glm::mat4 ProjectionMatrix(float aspectRatio, bool homogeneousDepth) const;

    [[nodiscard]] const glm::vec3& Position() const { return m_position; }
    [[nodiscard]] glm::vec3 Forward() const;
    [[nodiscard]] glm::vec3 Right() const;
    [[nodiscard]] glm::vec3 Up() const;
    [[nodiscard]] float YawDeg() const { return m_yawDeg; }
    [[nodiscard]] float PitchDeg() const { return m_pitchDeg; }
    [[nodiscard]] float RollDeg() const { return m_rollDeg; }
    [[nodiscard]] float FovYDeg() const { return m_fovYDeg; }
    [[nodiscard]] float MoveSpeed() const { return m_moveSpeed; }

private:
    glm::vec3 m_position{0.0f, 2.0f, 5.0f};
    float m_yawDeg = -90.0f;   // Facing -Z initially
    float m_pitchDeg = -12.0f;
    float m_rollDeg = 0.0f;
    float m_fovYDeg = 60.0f;
    float m_nearPlane = 0.05f;
    float m_farPlane = 500.0f;
    float m_moveSpeed = 6.0f;
    float m_lookSensitivity = 0.14f;
};

} // namespace engine::renderer
