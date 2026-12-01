#include "engine/physics/RagdollSystem.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "engine/physics/PhysicsWorld.hpp"

#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/GroupFilterTable.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Constraints/SwingTwistConstraint.h>
#include <algorithm>
#include <cmath>

namespace engine::physics {

namespace {

constexpr size_t kMaxActiveRagdolls = 12;

JPH::BodyID CreateSegmentBody(
    JPH::BodyInterface& bi,
    const glm::vec3& halfExtents,
    const glm::vec3& center,
    const JPH::Ref<JPH::GroupFilterTable>& filter,
    uint32_t groupId,
    uint32_t subGroupId) {
    JPH::BoxShapeSettings shapeCfg(JPH::Vec3(halfExtents.x, halfExtents.y, halfExtents.z));
    const auto shapeRes = shapeCfg.Create();
    if (shapeRes.HasError()) {
        return JPH::BodyID();
    }

    JPH::BodyCreationSettings settings(
        shapeRes.Get(),
        JPH::RVec3(center.x, center.y, center.z),
        JPH::Quat::sIdentity(),
        JPH::EMotionType::Dynamic,
        Layers::DynamicProp);
    settings.mLinearDamping = 0.35f;
    settings.mAngularDamping = 0.48f;
    settings.mFriction = 0.80f;
    settings.mRestitution = 0.08f;
    settings.mCollisionGroup.SetGroupFilter(filter);
    settings.mCollisionGroup.SetGroupID(groupId);
    settings.mCollisionGroup.SetSubGroupID(subGroupId);
    return bi.CreateAndAddBody(settings, JPH::EActivation::Activate);
}

void ConnectWithSwingTwist(
    JPH::PhysicsSystem& sys,
    JPH::BodyInterface& bi,
    JPH::BodyID bodyA,
    JPH::BodyID bodyB,
    const glm::vec3& pivotWorld,
    float normalHalfConeDeg,
    float planeHalfConeDeg,
    float twistHalfDeg,
    std::vector<JPH::Ref<JPH::Constraint>>& outConstraints) {
    if (bodyA.IsInvalid() || bodyB.IsInvalid()) {
        return;
    }
    JPH::SwingTwistConstraintSettings cfg;
    cfg.mSpace = JPH::EConstraintSpace::WorldSpace;
    cfg.mPosition1 = cfg.mPosition2 = JPH::RVec3(pivotWorld.x, pivotWorld.y, pivotWorld.z);
    cfg.mTwistAxis1 = cfg.mTwistAxis2 = JPH::Vec3(0.0f, 1.0f, 0.0f);
    cfg.mPlaneAxis1 = cfg.mPlaneAxis2 = JPH::Vec3(1.0f, 0.0f, 0.0f);
    cfg.mNormalHalfConeAngle = glm::radians(normalHalfConeDeg);
    cfg.mPlaneHalfConeAngle = glm::radians(planeHalfConeDeg);
    cfg.mTwistMinAngle = -glm::radians(twistHalfDeg);
    cfg.mTwistMaxAngle = glm::radians(twistHalfDeg);
    cfg.mMaxFrictionTorque = 2.5f;

    if (JPH::TwoBodyConstraint* c = bi.CreateConstraint(&cfg, bodyA, bodyB)) {
        sys.AddConstraint(c);
        outConstraints.emplace_back(c);
    }
}

} // namespace

void RagdollSystem::DestroyInstance(PhysicsWorld& world, RagdollInstance& inst) {
    if (!world.IsInitialized()) {
        inst.constraints.clear();
        return;
    }
    auto& sys = world.System();
    auto& bi = sys.GetBodyInterface();
    for (auto& c : inst.constraints) {
        if (c) {
            sys.RemoveConstraint(c);
        }
    }
    inst.constraints.clear();

    for (const JPH::BodyID id : {inst.rightLegId, inst.leftLegId, inst.rightArmId, inst.leftArmId, inst.headId, inst.chestId, inst.pelvisId}) {
        if (!id.IsInvalid()) {
            bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
    }
    inst.pelvisId = JPH::BodyID();
    inst.chestId = JPH::BodyID();
    inst.headId = JPH::BodyID();
    inst.leftArmId = JPH::BodyID();
    inst.rightArmId = JPH::BodyID();
    inst.leftLegId = JPH::BodyID();
    inst.rightLegId = JPH::BodyID();
}

void RagdollSystem::SpawnForActor(
    PhysicsWorld& world,
    uint32_t actorId,
    const glm::vec3& actorFeetPos,
    const glm::vec3& hitOrigin,
    float impulseMagnitude) {
    if (!world.IsInitialized()) {
        return;
    }
    DespawnForActor(world, actorId);

    if (m_ragdolls.size() >= kMaxActiveRagdolls) {
        const uint32_t oldestId = m_ragdolls.begin()->first;
        DespawnForActor(world, oldestId);
    }

    JPH::Ref<JPH::GroupFilterTable> filter = new JPH::GroupFilterTable(7);
    for (uint32_t a = 0; a < 7; ++a) {
        for (uint32_t b = a + 1; b < 7; ++b) {
            filter->DisableCollision(a, b);
        }
    }

    const uint32_t groupId = m_nextGroupId++;
    auto& sys = world.System();
    auto& bi = sys.GetBodyInterface();

    const glm::vec3 pelvisCenter = actorFeetPos + glm::vec3(0.0f, 0.86f, 0.0f);
    const glm::vec3 chestCenter = actorFeetPos + glm::vec3(0.0f, 1.24f, 0.0f);
    const glm::vec3 headCenter = actorFeetPos + glm::vec3(0.0f, 1.62f, 0.0f);
    const glm::vec3 lArmCenter = actorFeetPos + glm::vec3(-0.29f, 1.20f, 0.0f);
    const glm::vec3 rArmCenter = actorFeetPos + glm::vec3(0.29f, 1.20f, 0.0f);
    const glm::vec3 lLegCenter = actorFeetPos + glm::vec3(-0.12f, 0.44f, 0.0f);
    const glm::vec3 rLegCenter = actorFeetPos + glm::vec3(0.12f, 0.44f, 0.0f);

    RagdollInstance inst;
    inst.groupId = groupId;
    inst.pelvisId = CreateSegmentBody(bi, glm::vec3(0.17f, 0.14f, 0.12f), pelvisCenter, filter, groupId, 0);
    inst.chestId = CreateSegmentBody(bi, glm::vec3(0.20f, 0.24f, 0.13f), chestCenter, filter, groupId, 1);
    inst.headId = CreateSegmentBody(bi, glm::vec3(0.11f, 0.12f, 0.11f), headCenter, filter, groupId, 2);
    inst.leftArmId = CreateSegmentBody(bi, glm::vec3(0.07f, 0.24f, 0.07f), lArmCenter, filter, groupId, 3);
    inst.rightArmId = CreateSegmentBody(bi, glm::vec3(0.07f, 0.24f, 0.07f), rArmCenter, filter, groupId, 4);
    inst.leftLegId = CreateSegmentBody(bi, glm::vec3(0.09f, 0.34f, 0.09f), lLegCenter, filter, groupId, 5);
    inst.rightLegId = CreateSegmentBody(bi, glm::vec3(0.09f, 0.34f, 0.09f), rLegCenter, filter, groupId, 6);

    if (inst.pelvisId.IsInvalid() || inst.chestId.IsInvalid() || inst.headId.IsInvalid()) {
        DestroyInstance(world, inst);
        return;
    }

    ConnectWithSwingTwist(
        sys, bi, inst.pelvisId, inst.chestId,
        actorFeetPos + glm::vec3(0.0f, 1.00f, 0.0f),
        55.0f, 45.0f, 35.0f, inst.constraints);
    ConnectWithSwingTwist(
        sys, bi, inst.chestId, inst.headId,
        actorFeetPos + glm::vec3(0.0f, 1.48f, 0.0f),
        45.0f, 40.0f, 45.0f, inst.constraints);
    ConnectWithSwingTwist(
        sys, bi, inst.chestId, inst.leftArmId,
        actorFeetPos + glm::vec3(-0.22f, 1.40f, 0.0f),
        85.0f, 80.0f, 65.0f, inst.constraints);
    ConnectWithSwingTwist(
        sys, bi, inst.chestId, inst.rightArmId,
        actorFeetPos + glm::vec3(0.22f, 1.40f, 0.0f),
        85.0f, 80.0f, 65.0f, inst.constraints);
    ConnectWithSwingTwist(
        sys, bi, inst.pelvisId, inst.leftLegId,
        actorFeetPos + glm::vec3(-0.12f, 0.78f, 0.0f),
        70.0f, 45.0f, 35.0f, inst.constraints);
    ConnectWithSwingTwist(
        sys, bi, inst.pelvisId, inst.rightLegId,
        actorFeetPos + glm::vec3(0.12f, 0.78f, 0.0f),
        70.0f, 45.0f, 35.0f, inst.constraints);

    glm::vec3 pushDir = chestCenter - hitOrigin;
    pushDir.y = 0.0f;
    const float len = glm::length(pushDir);
    if (len > 1e-4f) {
        pushDir /= len;
    } else {
        pushDir = glm::vec3(0.0f, 0.0f, 1.0f);
    }

    const float mag = std::clamp(impulseMagnitude, 2.0f, 18.0f);
    const JPH::Vec3 chestVel(pushDir.x * mag, 1.35f, pushDir.z * mag);
    const JPH::Vec3 pelvisVel(pushDir.x * (mag * 0.65f), 0.45f, pushDir.z * (mag * 0.65f));
    const JPH::Vec3 headVel(pushDir.x * (mag * 1.15f), 1.85f, pushDir.z * (mag * 1.15f));
    bi.SetLinearVelocity(inst.chestId, chestVel);
    bi.SetLinearVelocity(inst.pelvisId, pelvisVel);
    bi.SetLinearVelocity(inst.headId, headVel);
    if (!inst.leftArmId.IsInvalid()) bi.SetLinearVelocity(inst.leftArmId, chestVel * 0.92f + JPH::Vec3(-0.6f, 0.8f, 0.0f));
    if (!inst.rightArmId.IsInvalid()) bi.SetLinearVelocity(inst.rightArmId, chestVel * 0.92f + JPH::Vec3(0.6f, 0.8f, 0.0f));
    if (!inst.leftLegId.IsInvalid()) bi.SetLinearVelocity(inst.leftLegId, pelvisVel * 0.45f);
    if (!inst.rightLegId.IsInvalid()) bi.SetLinearVelocity(inst.rightLegId, pelvisVel * 0.45f);

    // Slight rotational torque perpendicular to blow direction so upper body tips back organically
    const JPH::Vec3 spinAxis(-pushDir.z * 2.4f, 0.35f, pushDir.x * 2.4f);
    bi.SetAngularVelocity(inst.chestId, spinAxis);

    m_ragdolls[actorId] = std::move(inst);
}

void RagdollSystem::DespawnForActor(PhysicsWorld& world, uint32_t actorId) {
    const auto it = m_ragdolls.find(actorId);
    if (it == m_ragdolls.end()) {
        return;
    }
    DestroyInstance(world, it->second);
    m_ragdolls.erase(it);
}

void RagdollSystem::ClearAll(PhysicsWorld& world) {
    for (auto& [id, inst] : m_ragdolls) {
        (void)id;
        DestroyInstance(world, inst);
    }
    m_ragdolls.clear();
}

bool RagdollSystem::TryGetPose(
    const PhysicsWorld& world,
    uint32_t actorId,
    RagdollPoseSnapshot& outPose) const {
    if (!world.IsInitialized()) {
        return false;
    }
    const auto it = m_ragdolls.find(actorId);
    if (it == m_ragdolls.end()) {
        return false;
    }
    const auto& bi = const_cast<PhysicsWorld&>(world).System().GetBodyInterface();
    const auto& inst = it->second;
    if (inst.pelvisId.IsInvalid() || inst.chestId.IsInvalid() || inst.headId.IsInvalid()) {
        return false;
    }

    const JPH::RVec3 pPos = bi.GetCenterOfMassPosition(inst.pelvisId);
    const JPH::RVec3 cPos = bi.GetCenterOfMassPosition(inst.chestId);
    const JPH::RVec3 hPos = bi.GetCenterOfMassPosition(inst.headId);
    const JPH::Quat cRot = bi.GetRotation(inst.chestId);

    outPose.active = true;
    outPose.pelvisPosition = glm::vec3(static_cast<float>(pPos.GetX()), static_cast<float>(pPos.GetY()), static_cast<float>(pPos.GetZ()));
    outPose.chestPosition = glm::vec3(static_cast<float>(cPos.GetX()), static_cast<float>(cPos.GetY()), static_cast<float>(cPos.GetZ()));
    outPose.headPosition = glm::vec3(static_cast<float>(hPos.GetX()), static_cast<float>(hPos.GetY()), static_cast<float>(hPos.GetZ()));
    auto readOpt = [&](JPH::BodyID bid, const glm::vec3& fb) {
        if (bid.IsInvalid()) return fb;
        const JPH::RVec3 rp = bi.GetCenterOfMassPosition(bid);
        return glm::vec3(static_cast<float>(rp.GetX()), static_cast<float>(rp.GetY()), static_cast<float>(rp.GetZ()));
    };
    outPose.leftArmPosition = readOpt(inst.leftArmId, outPose.chestPosition);
    outPose.rightArmPosition = readOpt(inst.rightArmId, outPose.chestPosition);
    outPose.leftLegPosition = readOpt(inst.leftLegId, outPose.pelvisPosition);
    outPose.rightLegPosition = readOpt(inst.rightLegId, outPose.pelvisPosition);
    outPose.chestRotation = glm::quat(cRot.GetW(), cRot.GetX(), cRot.GetY(), cRot.GetZ());
    return true;
}

} // namespace engine::physics
