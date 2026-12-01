#pragma once

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <string>

namespace engine::renderer {
class GpuModel;
}

namespace engine::ecs {

struct TransformComponent {
    glm::vec3 position{0.0f};
    glm::quat rotation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3 scale{1.0f};

    // Previous simulation tick state for smooth visual interpolation
    glm::vec3 prevPosition{0.0f};
    glm::quat prevRotation{1.0f, 0.0f, 0.0f, 0.0f};

    void CapturePrevious() {
        prevPosition = position;
        prevRotation = rotation;
    }

    [[nodiscard]] glm::mat4 InterpolatedMatrix(float alpha) const {
        const glm::vec3 p = glm::mix(prevPosition, position, alpha);
        const glm::quat r = glm::slerp(prevRotation, rotation, alpha);
        glm::mat4 m = glm::mat4_cast(r);
        m[0] *= scale.x;
        m[1] *= scale.y;
        m[2] *= scale.z;
        m[3] = glm::vec4(p, 1.0f);
        return m;
    }
};

struct NameComponent {
    std::string name;
};

struct RenderModelComponent {
    const engine::renderer::GpuModel* model = nullptr;
    bool visible = true;
};

struct PlayerTag {
    uint32_t playerId = 0;
};

struct LocalPlayerTag {};

} // namespace engine::ecs
