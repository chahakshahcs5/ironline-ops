#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/Constraints/Constraint.h>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <unordered_map>
#include <vector>

namespace engine::physics {

class PhysicsWorld;

struct RagdollPoseSnapshot {
    bool active = false;
    glm::vec3 pelvisPosition{0.0f};
    glm::vec3 chestPosition{0.0f};
    glm::vec3 headPosition{0.0f};
    glm::vec3 leftArmPosition{0.0f};
    glm::vec3 rightArmPosition{0.0f};
    glm::vec3 leftLegPosition{0.0f};
    glm::vec3 rightLegPosition{0.0f};
    glm::quat chestRotation{1.0f, 0.0f, 0.0f, 0.0f};
};

/// Manages articulated multi-body Jolt physics ragdolls spawned on character elimination.
class RagdollSystem {
public:
    void SpawnForActor(
        PhysicsWorld& world,
        uint32_t actorId,
        const glm::vec3& actorFeetPos,
        const glm::vec3& hitOrigin,
        float impulseMagnitude = 7.5f);

    void DespawnForActor(PhysicsWorld& world, uint32_t actorId);
    void ClearAll(PhysicsWorld& world);

    [[nodiscard]] bool TryGetPose(
        const PhysicsWorld& world,
        uint32_t actorId,
        RagdollPoseSnapshot& outPose) const;

    [[nodiscard]] size_t ActiveCount() const { return m_ragdolls.size(); }

private:
    struct RagdollInstance {
        uint32_t groupId = 1;
        JPH::BodyID pelvisId;
        JPH::BodyID chestId;
        JPH::BodyID headId;
        JPH::BodyID leftArmId;
        JPH::BodyID rightArmId;
        JPH::BodyID leftLegId;
        JPH::BodyID rightLegId;
        std::vector<JPH::Ref<JPH::Constraint>> constraints;
    };

    static void DestroyInstance(PhysicsWorld& world, RagdollInstance& inst);

    std::unordered_map<uint32_t, RagdollInstance> m_ragdolls;
    uint32_t m_nextGroupId = 1;
};

} // namespace engine::physics
