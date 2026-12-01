#pragma once

#include <Jolt/Jolt.h>
#include <Jolt/Physics/Collision/BroadPhase/BroadPhaseLayer.h>
#include <Jolt/Physics/Collision/ObjectLayer.h>
#include <cstdint>

namespace engine::physics {

namespace Layers {
static constexpr JPH::ObjectLayer StaticWorld   = 0;
static constexpr JPH::ObjectLayer DynamicProp   = 1;
static constexpr JPH::ObjectLayer PlayerBody    = 2;
static constexpr JPH::ObjectLayer PlayerHitbox  = 3;
static constexpr JPH::ObjectLayer Projectile    = 4;
static constexpr JPH::ObjectLayer Trigger       = 5;
static constexpr JPH::uint NumLayers            = 6;
} // namespace Layers

namespace BroadPhaseLayers {
static constexpr JPH::BroadPhaseLayer NonMoving(0);
static constexpr JPH::BroadPhaseLayer Moving(1);
static constexpr JPH::uint NumLayers = 2;
} // namespace BroadPhaseLayers

class ObjectLayerPairFilterImpl final : public JPH::ObjectLayerPairFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer inObject1, JPH::ObjectLayer inObject2) const override {
        switch (inObject1) {
        case Layers::StaticWorld:
            return inObject2 == Layers::DynamicProp ||
                   inObject2 == Layers::PlayerBody ||
                   inObject2 == Layers::Projectile;
        case Layers::DynamicProp:
            return inObject2 != Layers::Trigger;
        case Layers::PlayerBody:
            return inObject2 == Layers::StaticWorld ||
                   inObject2 == Layers::DynamicProp ||
                   inObject2 == Layers::PlayerBody ||
                   inObject2 == Layers::Trigger;
        case Layers::PlayerHitbox:
            return inObject2 == Layers::Projectile;
        case Layers::Projectile:
            return inObject2 == Layers::StaticWorld ||
                   inObject2 == Layers::DynamicProp ||
                   inObject2 == Layers::PlayerHitbox;
        case Layers::Trigger:
            return inObject2 == Layers::PlayerBody;
        default:
            return false;
        }
    }
};

class BroadPhaseLayerInterfaceImpl final : public JPH::BroadPhaseLayerInterface {
public:
    BroadPhaseLayerInterfaceImpl() {
        m_objectToBroadPhase[Layers::StaticWorld]  = BroadPhaseLayers::NonMoving;
        m_objectToBroadPhase[Layers::DynamicProp]  = BroadPhaseLayers::Moving;
        m_objectToBroadPhase[Layers::PlayerBody]   = BroadPhaseLayers::Moving;
        m_objectToBroadPhase[Layers::PlayerHitbox] = BroadPhaseLayers::Moving;
        m_objectToBroadPhase[Layers::Projectile]   = BroadPhaseLayers::Moving;
        m_objectToBroadPhase[Layers::Trigger]      = BroadPhaseLayers::NonMoving;
    }

    JPH::uint GetNumBroadPhaseLayers() const override {
        return BroadPhaseLayers::NumLayers;
    }

    JPH::BroadPhaseLayer GetBroadPhaseLayer(JPH::ObjectLayer inLayer) const override {
        return m_objectToBroadPhase[inLayer];
    }

#if defined(JPH_EXTERNAL_PROFILE) || defined(JPH_PROFILE_ENABLED)
    const char* GetBroadPhaseLayerName(JPH::BroadPhaseLayer inLayer) const override {
        switch (static_cast<JPH::BroadPhaseLayer::Type>(inLayer)) {
        case 0: return "NonMoving";
        case 1: return "Moving";
        default: return "Unknown";
        }
    }
#endif

private:
    JPH::BroadPhaseLayer m_objectToBroadPhase[Layers::NumLayers];
};

class ObjectVsBroadPhaseLayerFilterImpl final : public JPH::ObjectVsBroadPhaseLayerFilter {
public:
    bool ShouldCollide(JPH::ObjectLayer inLayer1, JPH::BroadPhaseLayer inLayer2) const override {
        switch (inLayer1) {
        case Layers::StaticWorld:
        case Layers::Trigger:
            return inLayer2 == BroadPhaseLayers::Moving;
        case Layers::DynamicProp:
        case Layers::PlayerBody:
        case Layers::PlayerHitbox:
        case Layers::Projectile:
            return true;
        default:
            return false;
        }
    }
};

/// Simple single-layer filter for raycasts (e.g. camera collision or projectile traces).
class SingleLayerFilter final : public JPH::ObjectLayerFilter {
public:
    explicit SingleLayerFilter(JPH::ObjectLayer allowedLayer) : m_allowed(allowedLayer) {}
    bool ShouldCollide(JPH::ObjectLayer inLayer) const override {
        return inLayer == m_allowed;
    }

private:
    JPH::ObjectLayer m_allowed;
};

/// Multi-layer bitmask filter for raycasts (e.g. StaticWorld + DynamicProp + PlayerHitbox).
class MaskObjectLayerFilter final : public JPH::ObjectLayerFilter {
public:
    explicit MaskObjectLayerFilter(uint32_t layerMask) : m_mask(layerMask) {}
    bool ShouldCollide(JPH::ObjectLayer inLayer) const override {
        return (m_mask & (1u << static_cast<uint32_t>(inLayer))) != 0u;
    }

private:
    uint32_t m_mask;
};

} // namespace engine::physics
