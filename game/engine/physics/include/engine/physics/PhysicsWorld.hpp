#pragma once

#include "engine/assets/ModelData.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <Jolt/Jolt.h>
#include <Jolt/Core/JobSystem.h>
#include <Jolt/Core/TempAllocator.h>
#include <Jolt/Physics/Body/BodyID.h>
#include <Jolt/Physics/PhysicsSystem.h>
#include <cstdint>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <memory>

namespace engine::physics {

struct RaycastHit {
    bool hit = false;
    float distance = 0.0f;
    glm::vec3 point{0.0f};
    glm::vec3 normal{0.0f, 1.0f, 0.0f};
    JPH::BodyID bodyId;
    uint64_t userData = 0;
};

/// Encapsulates Jolt Physics world lifecycle, collision queries, and static/dynamic bodies.
class PhysicsWorld {
public:
    PhysicsWorld() = default;
    ~PhysicsWorld();

    PhysicsWorld(const PhysicsWorld&) = delete;
    PhysicsWorld& operator=(const PhysicsWorld&) = delete;

    bool Init(uint32_t maxBodies = 4096, uint32_t maxBodyPairs = 4096, uint32_t maxContactConstraints = 2048);
    void Shutdown();

    void Step(float fixedDt);

    JPH::BodyID CreateBoxBody(
        const glm::vec3& halfExtents,
        const glm::vec3& position,
        const glm::quat& rotation,
        JPH::ObjectLayer layer,
        bool isStatic,
        uint64_t userData = 0);

    /// Builds simplified static mesh colliders for each mesh instance in a ModelData.
    void CreateStaticCollidersFromModel(
        const engine::assets::ModelData& model,
        const glm::mat4& worldTransform = glm::mat4(1.0f));

    void DestroyBody(JPH::BodyID bodyId);

    [[nodiscard]] RaycastHit Raycast(
        const glm::vec3& origin,
        const glm::vec3& direction,
        float maxDistance,
        uint32_t layerMask = (1u << Layers::StaticWorld) | (1u << Layers::DynamicProp)) const;

    [[nodiscard]] RaycastHit RaycastIgnoringBody(
        const glm::vec3& origin,
        const glm::vec3& direction,
        float maxDistance,
        JPH::BodyID ignoredBodyId,
        uint32_t layerMask = (1u << Layers::StaticWorld) | (1u << Layers::DynamicProp)) const;

    [[nodiscard]] bool IsInitialized() const { return m_initialized; }
    [[nodiscard]] JPH::PhysicsSystem& System() { return *m_physicsSystem; }
    [[nodiscard]] JPH::TempAllocator& TempAllocator() { return *m_tempAllocator; }
    [[nodiscard]] const BroadPhaseLayerInterfaceImpl& BroadPhaseLayerInterface() const { return m_broadPhaseLayerInterface; }
    [[nodiscard]] const ObjectVsBroadPhaseLayerFilterImpl& ObjectVsBroadPhaseFilter() const { return m_objectVsBroadPhaseFilter; }
    [[nodiscard]] const ObjectLayerPairFilterImpl& ObjectLayerPairFilter() const { return m_objectLayerPairFilter; }

private:
    bool m_initialized = false;
    BroadPhaseLayerInterfaceImpl m_broadPhaseLayerInterface;
    ObjectVsBroadPhaseLayerFilterImpl m_objectVsBroadPhaseFilter;
    ObjectLayerPairFilterImpl m_objectLayerPairFilter;

    std::unique_ptr<JPH::TempAllocatorImpl> m_tempAllocator;
    std::unique_ptr<JPH::JobSystem> m_jobSystem;
    std::unique_ptr<JPH::PhysicsSystem> m_physicsSystem;
    std::vector<JPH::BodyID> m_ownedBodies;
};

} // namespace engine::physics
