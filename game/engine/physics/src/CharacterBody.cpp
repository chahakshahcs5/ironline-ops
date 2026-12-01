#include "engine/physics/CharacterBody.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "engine/physics/PhysicsWorld.hpp"
#include "engine/core/Log.hpp"

#include <Jolt/Physics/Collision/Shape/CapsuleShape.h>
#include <Jolt/Physics/Collision/Shape/RotatedTranslatedShape.h>
#include <algorithm>
#include <glm/gtc/constants.hpp>

namespace engine::physics {

namespace {
JPH::Ref<JPH::Shape> MakeFeetOriginCapsule(float totalHeight, float radius) {
    const float clampedRadius = std::max(0.1f, radius);
    const float halfCylinder = std::max(0.05f, (totalHeight - 2.0f * clampedRadius) * 0.5f);
    const float centerOffsetY = halfCylinder + clampedRadius;

    auto capsule = new JPH::CapsuleShape(halfCylinder, clampedRadius);
    JPH::RotatedTranslatedShapeSettings rtSettings(
        JPH::Vec3(0.0f, centerOffsetY, 0.0f),
        JPH::Quat::sIdentity(),
        capsule);
    return rtSettings.Create().Get();
}
} // namespace

bool CharacterBody::Init(PhysicsWorld& world, const Settings& settings) {
    m_settings = settings;
    m_standingShape = MakeFeetOriginCapsule(settings.standingHeight, settings.radius);
    m_crouchShape = MakeFeetOriginCapsule(settings.crouchHeight, settings.radius);
    m_proneShape = MakeFeetOriginCapsule(
        settings.proneHeight > 0.1f ? settings.proneHeight : 0.70f, settings.radius);

    JPH::CharacterVirtualSettings charSettings;
    charSettings.mShape = m_standingShape;
    charSettings.mMass = settings.massKg;
    charSettings.mMaxSlopeAngle = glm::radians(settings.maxSlopeAngleDeg);
    charSettings.mSupportingVolume = JPH::Plane(JPH::Vec3::sAxisY(), -settings.radius);
    charSettings.mUp = JPH::Vec3::sAxisY();

    m_character = new JPH::CharacterVirtual(
        &charSettings,
        JPH::RVec3(settings.spawnPosition.x, settings.spawnPosition.y, settings.spawnPosition.z),
        JPH::Quat::sIdentity(),
        0,
        &world.System());

    m_isCrouching = false;
    m_isProne = false;
    return m_character != nullptr;
}

void CharacterBody::Shutdown() {
    m_character = nullptr;
    m_standingShape = nullptr;
    m_crouchShape = nullptr;
    m_proneShape = nullptr;
}

void CharacterBody::SetVelocity(const glm::vec3& vel) {
    if (m_character) {
        m_character->SetLinearVelocity(JPH::Vec3(vel.x, vel.y, vel.z));
    }
}

glm::vec3 CharacterBody::Velocity() const {
    if (!m_character) {
        return glm::vec3(0.0f);
    }
    const JPH::Vec3 v = m_character->GetLinearVelocity();
    return glm::vec3(v.GetX(), v.GetY(), v.GetZ());
}

void CharacterBody::SetPosition(const glm::vec3& pos) {
    if (m_character) {
        m_character->SetPosition(JPH::RVec3(pos.x, pos.y, pos.z));
    }
}

glm::vec3 CharacterBody::Position() const {
    if (!m_character) {
        return glm::vec3(0.0f);
    }
    const JPH::RVec3 p = m_character->GetPosition();
    return glm::vec3(
        static_cast<float>(p.GetX()),
        static_cast<float>(p.GetY()),
        static_cast<float>(p.GetZ()));
}

bool CharacterBody::ApplyStanceShape(PhysicsWorld& world, const JPH::Shape* targetShape) {
    if (!m_character || !targetShape) {
        return false;
    }
    const auto bpFilter = world.System().GetDefaultBroadPhaseLayerFilter(Layers::PlayerBody);
    const auto objFilter = world.System().GetDefaultLayerFilter(Layers::PlayerBody);

    return m_character->SetShape(
        targetShape,
        0.02f,
        bpFilter,
        objFilter,
        {},
        {},
        world.TempAllocator());
}

bool CharacterBody::SetCrouching(PhysicsWorld& world, bool crouching) {
    if (!m_character || crouching == m_isCrouching) {
        return true;
    }
    // Prone is a lower, separate stance: crouch requests cannot override it.
    if (m_isProne) {
        return true;
    }
    const JPH::Shape* targetShape = crouching ? m_crouchShape.GetPtr() : m_standingShape.GetPtr();
    if (!ApplyStanceShape(world, targetShape)) {
        return false;
    }
    m_isCrouching = crouching;
    return true;
}

bool CharacterBody::SetProne(PhysicsWorld& world, bool prone) {
    if (!m_character || prone == m_isProne) {
        return true;
    }
    const JPH::Shape* targetShape = prone ? m_proneShape.GetPtr()
        : (m_isCrouching ? m_crouchShape.GetPtr() : m_standingShape.GetPtr());
    if (!ApplyStanceShape(world, targetShape)) {
        return false;
    }
    m_isProne = prone;
    if (prone) {
        m_isCrouching = false;
    }
    return true;
}

void CharacterBody::Update(PhysicsWorld& world, float fixedDt, float gravityY) {
    if (!m_character) {
        return;
    }

    JPH::CharacterVirtual::ExtendedUpdateSettings updateSettings;
    updateSettings.mStickToFloorStepDown = JPH::Vec3(0.0f, -0.35f, 0.0f);
    updateSettings.mWalkStairsStepUp = JPH::Vec3(0.0f, m_settings.maxStepUpHeight, 0.0f);

    const auto bpFilter = world.System().GetDefaultBroadPhaseLayerFilter(Layers::PlayerBody);
    const auto objFilter = world.System().GetDefaultLayerFilter(Layers::PlayerBody);

    m_character->ExtendedUpdate(
        fixedDt,
        JPH::Vec3(0.0f, gravityY, 0.0f),
        updateSettings,
        bpFilter,
        objFilter,
        {},
        {},
        world.TempAllocator());
}

bool CharacterBody::IsGrounded() const {
    if (!m_character) {
        return false;
    }
    return m_character->GetGroundState() == JPH::CharacterBase::EGroundState::OnGround;
}

bool CharacterBody::IsOnSteepSlope() const {
    if (!m_character) {
        return false;
    }
    return m_character->GetGroundState() == JPH::CharacterBase::EGroundState::OnSteepGround;
}

glm::vec3 CharacterBody::GroundNormal() const {
    if (!m_character) {
        return glm::vec3(0.0f, 1.0f, 0.0f);
    }
    const JPH::Vec3 n = m_character->GetGroundNormal();
    return glm::vec3(n.GetX(), n.GetY(), n.GetZ());
}

} // namespace engine::physics
