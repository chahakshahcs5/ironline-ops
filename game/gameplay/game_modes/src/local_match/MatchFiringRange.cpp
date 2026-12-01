#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "local_match/LocalMatchTags.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <Jolt/Physics/Body/BodyInterface.h>
#include <algorithm>
#include <cmath>

namespace gameplay::game_modes {

using detail::MakeRangeTargetKey;

namespace {

constexpr float kBodyCenterHeight = 0.80f;
constexpr float kHeadCenterHeight = 1.60f;
constexpr glm::vec3 kBodyHalfExtents{0.36f, 0.60f, 0.09f};
constexpr glm::vec3 kHeadHalfExtents{0.17f, 0.18f, 0.09f};
constexpr float kRangeRespawnDelaySec = 1.65f;
constexpr float kDpsWindowSec = 2.0f;
constexpr float kKnockTargetAngleDeg = 84.0f;

void AttachTargetColliders(
    engine::physics::PhysicsWorld& physics,
    RangeTargetState& target) {
    const glm::quat q = glm::angleAxis(glm::radians(target.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    target.bodyBodyId = physics.CreateBoxBody(
        kBodyHalfExtents,
        target.position + glm::vec3(0.0f, kBodyCenterHeight, 0.0f),
        q,
        engine::physics::Layers::DynamicProp,
        true,
        MakeRangeTargetKey(target.id, false));
    target.headBodyId = physics.CreateBoxBody(
        kHeadHalfExtents,
        target.position + glm::vec3(0.0f, kHeadCenterHeight, 0.0f),
        q,
        engine::physics::Layers::DynamicProp,
        true,
        MakeRangeTargetKey(target.id, true));
}

void DetachTargetColliders(
    engine::physics::PhysicsWorld& physics,
    RangeTargetState& target) {
    if (!target.bodyBodyId.IsInvalid()) {
        physics.DestroyBody(target.bodyBodyId);
        target.bodyBodyId = JPH::BodyID();
    }
    if (!target.headBodyId.IsInvalid()) {
        physics.DestroyBody(target.headBodyId);
        target.headBodyId = JPH::BodyID();
    }
}

void SyncTargetColliderPositions(
    engine::physics::PhysicsWorld& physics,
    const RangeTargetState& target) {
    auto& bi = physics.System().GetBodyInterface();
    if (!target.bodyBodyId.IsInvalid()) {
        const glm::vec3 bp = target.position + glm::vec3(0.0f, kBodyCenterHeight, 0.0f);
        bi.SetPosition(target.bodyBodyId, JPH::RVec3(bp.x, bp.y, bp.z), JPH::EActivation::DontActivate);
    }
    if (!target.headBodyId.IsInvalid()) {
        const glm::vec3 hp = target.position + glm::vec3(0.0f, kHeadCenterHeight, 0.0f);
        bi.SetPosition(target.headBodyId, JPH::RVec3(hp.x, hp.y, hp.z), JPH::EActivation::DontActivate);
    }
}

} // namespace

void LocalMatchSession::ClearRangeTargets() {
    for (auto& target : m_rangeTargets) {
        DetachTargetColliders(m_physics, target);
    }
    m_rangeTargets.clear();
    m_rangeDpsSamples.clear();
    m_rangeClockSec = 0.0f;
    m_rangeTelemetry = FiringRangeTelemetryState{};
}

void LocalMatchSession::InitRangeTargets() {
    ClearRangeTargets();
    if (!IsFiringRange()) {
        return;
    }

    m_rangeTelemetry.active = true;

    glm::vec3 baseOrigin = glm::vec3(0.0f, m_mapConfig.boundsMin.y, 0.0f);
    float shooterYawDeg = -90.0f;
    if (const SimActor* lp = LocalPlayer()) {
        baseOrigin = lp->controller.Position();
        shooterYawDeg = lp->controller.YawDeg();
    } else if (!m_mapConfig.spawnPoints.empty()) {
        baseOrigin = m_mapConfig.spawnPoints.front().position;
        shooterYawDeg = m_mapConfig.spawnPoints.front().yawDeg;
    }

    const float yawRad = glm::radians(shooterYawDeg);
    const glm::vec3 fwd = glm::normalize(glm::vec3(std::cos(yawRad), 0.0f, std::sin(yawRad)));
    const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
    const float targetYawDeg = -shooterYawDeg - 90.0f;

    struct LaneSpec {
        float distMeters;
        float lateralMeters;
        float maxHp;
        bool moving;
        float amplitude;
        float speed;
        float phase;
    };
    static constexpr LaneSpec kLanes[7] = {
        { 9.0f, -2.6f, 100.0f, false, 0.0f, 0.0f, 0.0f},
        { 9.0f,  2.6f, 100.0f, false, 0.0f, 0.0f, 0.0f},
        {15.0f,  0.0f, 150.0f, false, 0.0f, 0.0f, 0.0f},
        {21.0f, -4.0f, 100.0f, true,  2.6f, 2.1f, 0.0f},
        {21.0f,  4.0f, 100.0f, true,  2.6f, 2.6f, 1.8f},
        {28.0f, -2.8f, 150.0f, false, 0.0f, 0.0f, 0.0f},
        {28.0f,  2.8f, 200.0f, false, 0.0f, 0.0f, 0.0f},
    };

    const float minX = m_mapConfig.boundsMin.x + 2.0f;
    const float maxX = m_mapConfig.boundsMax.x - 2.0f;
    const float minZ = m_mapConfig.boundsMin.z + 2.0f;
    const float maxZ = m_mapConfig.boundsMax.z - 2.0f;
    const float probeTopY = std::min(m_mapConfig.boundsMax.y - 0.35f, baseOrigin.y + 2.6f);

    m_rangeTargets.reserve(std::size(kLanes));
    for (uint32_t i = 0; i < static_cast<uint32_t>(std::size(kLanes)); ++i) {
        const LaneSpec& spec = kLanes[i];
        glm::vec3 pos = baseOrigin + fwd * spec.distMeters + right * spec.lateralMeters;
        pos.x = std::clamp(pos.x, minX, maxX);
        pos.z = std::clamp(pos.z, minZ, maxZ);

        const auto gHit = m_physics.Raycast(
            glm::vec3(pos.x, probeTopY, pos.z),
            glm::vec3(0.0f, -1.0f, 0.0f),
            6.0f,
            1u << engine::physics::Layers::StaticWorld);
        pos.y = gHit.hit ? gHit.point.y : m_mapConfig.boundsMin.y;

        RangeTargetState t;
        t.id = i + 1u;
        t.anchorPos = pos;
        t.position = pos;
        t.strafeAxis = right;
        t.yawDeg = targetYawDeg;
        t.laneDistanceMeters = glm::length(glm::vec2(pos.x - baseOrigin.x, pos.z - baseOrigin.z));
        t.hp = spec.maxHp;
        t.maxHp = spec.maxHp;
        t.moving = spec.moving;
        t.moveAmplitude = spec.amplitude;
        t.moveSpeed = spec.speed;
        t.movePhase = spec.phase;
        AttachTargetColliders(m_physics, t);
        m_rangeTargets.push_back(t);
    }
}

void LocalMatchSession::ResetFiringRangeTelemetry() {
    if (!IsFiringRange()) {
        return;
    }
    const bool keepActive = true;
    m_rangeTelemetry = FiringRangeTelemetryState{};
    m_rangeTelemetry.active = keepActive;
    m_rangeDpsSamples.clear();
    m_localTelemetry.shotsFired = 0;
    m_localTelemetry.hits = 0;

    for (auto& t : m_rangeTargets) {
        t.hp = t.maxHp;
        t.firstHitTimeSec = -1.0f;
        t.respawnTimer = 0.0f;
        t.knockAngleDeg = 0.0f;
        t.moving = (t.id == 4u || t.id == 5u);
        if (!t.moving) {
            t.position = t.anchorPos;
        }
        if (t.knockedDown) {
            t.knockedDown = false;
            AttachTargetColliders(m_physics, t);
        } else {
            SyncTargetColliderPositions(m_physics, t);
        }
    }
}

void LocalMatchSession::StartFiringRangeDrill(uint8_t drillMode) {
    if (!IsFiringRange()) {
        return;
    }
    ResetFiringRangeTelemetry();
    const uint8_t mode = std::min<uint8_t>(drillMode, 3u);
    m_rangeTelemetry.drillMode = mode;
    if (mode == 0u) {
        return;
    }
    m_rangeTelemetry.drillRunning = true;
    m_rangeTelemetry.drillCompleted = false;
    m_rangeTelemetry.drillRemainingSec = (mode == 3u) ? 45.0f : 30.0f;
    m_rangeTelemetry.drillScore = 0u;
    if (mode == 2u) {
        for (size_t i = 0; i < m_rangeTargets.size(); ++i) {
            auto& t = m_rangeTargets[i];
            t.moving = true;
            if (t.moveAmplitude < 0.5f) {
                t.moveAmplitude = 2.4f;
                t.moveSpeed = 1.9f + 0.25f * static_cast<float>(i);
                t.movePhase = 0.8f * static_cast<float>(i);
            }
        }
    }
    static constexpr const char* kDrillNames[4] = {
        "FREE PLAY", "FLICK 30s DRILL", "STRAFE TRACKING 30s", "PRECISION 45s"
    };
    m_bannerText = std::string(kDrillNames[mode]) + "  //  GO!";
    m_bannerTimer = 1.8f;
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::WaveStart, gameplay::weapons::WeaponCategory::AssaultRifle,
        glm::vec3(0.0f), true, false
    });
}

void LocalMatchSession::StepFiringRange(float fixedDt) {
    if (!IsFiringRange()) {
        return;
    }

    m_rangeClockSec += fixedDt;

    if (m_rangeTelemetry.drillRunning) {
        m_rangeTelemetry.drillRemainingSec = std::max(0.0f, m_rangeTelemetry.drillRemainingSec - fixedDt);
        const uint32_t rawFlick = m_rangeTelemetry.targetsDowned * 100u + m_rangeTelemetry.headshots * 50u;
        const uint32_t rawStrafe = static_cast<uint32_t>(m_rangeTelemetry.totalDamage * 0.4f) + m_rangeTelemetry.targetsDowned * 120u;
        const uint32_t missed = (m_rangeTelemetry.shotsFired > m_rangeTelemetry.targetHits)
            ? (m_rangeTelemetry.shotsFired - m_rangeTelemetry.targetHits)
            : 0u;
        const uint32_t rawPrec = m_rangeTelemetry.headshots * 150u + m_rangeTelemetry.targetsDowned * 60u;
        const uint32_t precPen = missed * 5u;
        if (m_rangeTelemetry.drillMode == 1u) m_rangeTelemetry.drillScore = rawFlick;
        else if (m_rangeTelemetry.drillMode == 2u) m_rangeTelemetry.drillScore = rawStrafe;
        else if (m_rangeTelemetry.drillMode == 3u) m_rangeTelemetry.drillScore = (rawPrec > precPen) ? (rawPrec - precPen) : 0u;

        if (m_rangeTelemetry.drillRemainingSec <= 0.0f) {
            m_rangeTelemetry.drillRunning = false;
            m_rangeTelemetry.drillCompleted = true;
            m_bannerText = "DRILL COMPLETE  //  SCORE: " + std::to_string(m_rangeTelemetry.drillScore);
            m_bannerTimer = 3.2f;
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::WaveStart, gameplay::weapons::WeaponCategory::AssaultRifle,
                glm::vec3(0.0f), true, false
            });
        }
    }

    const float cutoff = m_rangeClockSec - kDpsWindowSec;
    while (!m_rangeDpsSamples.empty() && m_rangeDpsSamples.front().timeSec < cutoff) {
        m_rangeDpsSamples.erase(m_rangeDpsSamples.begin());
    }
    if (m_rangeDpsSamples.empty()) {
        m_rangeTelemetry.windowDps = 0.0f;
    } else {
        float windowDamage = 0.0f;
        for (const auto& sample : m_rangeDpsSamples) {
            windowDamage += sample.damage;
        }
        const float span = std::clamp(m_rangeClockSec - m_rangeDpsSamples.front().timeSec, 0.25f, kDpsWindowSec);
        m_rangeTelemetry.windowDps = windowDamage / span;
        m_rangeTelemetry.peakDps = std::max(m_rangeTelemetry.peakDps, m_rangeTelemetry.windowDps);
    }

    for (auto& t : m_rangeTargets) {
        if (t.knockedDown) {
            t.knockAngleDeg = std::min(kKnockTargetAngleDeg, t.knockAngleDeg + fixedDt * 520.0f);
            t.respawnTimer -= fixedDt;
            if (t.respawnTimer <= 0.0f) {
                t.knockedDown = false;
                t.respawnTimer = 0.0f;
                t.hp = t.maxHp;
                t.firstHitTimeSec = -1.0f;
                AttachTargetColliders(m_physics, t);
            }
            continue;
        }

        if (t.knockAngleDeg > 0.0f) {
            t.knockAngleDeg = std::max(0.0f, t.knockAngleDeg - fixedDt * 420.0f);
        }
        if (t.moving && t.moveAmplitude > 0.01f) {
            const float offset = t.moveAmplitude * std::sin(m_rangeClockSec * t.moveSpeed + t.movePhase);
            glm::vec3 nextPos = t.anchorPos + t.strafeAxis * offset;
            nextPos.x = std::clamp(nextPos.x, m_mapConfig.boundsMin.x + 1.5f, m_mapConfig.boundsMax.x - 1.5f);
            nextPos.z = std::clamp(nextPos.z, m_mapConfig.boundsMin.z + 1.5f, m_mapConfig.boundsMax.z - 1.5f);
            t.position = nextPos;
            SyncTargetColliderPositions(m_physics, t);
        }
    }
}

void LocalMatchSession::DamageRangeTarget(
    uint32_t targetId,
    bool isHead,
    float dmg,
    const glm::vec3& hitPos,
    float distanceMeters,
    uint32_t attackerId,
    gameplay::weapons::WeaponCategory category) {
    if (!IsFiringRange() || dmg <= 0.0f) {
        return;
    }

    for (auto& t : m_rangeTargets) {
        if (t.id != targetId || t.knockedDown) {
            continue;
        }
        if (t.firstHitTimeSec < 0.0f) {
            t.firstHitTimeSec = m_rangeClockSec;
        }
        t.hp = std::max(0.0f, t.hp - dmg);
        const bool downedNow = (t.hp <= 0.01f);

        ++m_rangeTelemetry.targetHits;
        if (isHead) {
            ++m_rangeTelemetry.headshots;
        }
        m_rangeTelemetry.totalDamage += dmg;
        m_rangeTelemetry.lastHitDistanceMeters = distanceMeters;
        m_rangeDpsSamples.push_back(RangeDamageSample{m_rangeClockSec, dmg});
        if (IsLocalActorId(attackerId)) {
            ++m_localTelemetry.hits;
        }

        if (downedNow) {
            t.knockedDown = true;
            t.respawnTimer = (m_rangeTelemetry.drillRunning && m_rangeTelemetry.drillMode == 1u)
                ? 0.75f
                : kRangeRespawnDelaySec;
            m_rangeTelemetry.lastTtkSec = std::max(0.01f, m_rangeClockSec - t.firstHitTimeSec);
            ++m_rangeTelemetry.targetsDowned;
            DetachTargetColliders(m_physics, t);
        }

        EmitActorHitFeedback(
            attackerId,
            hitPos,
            dmg,
            distanceMeters,
            isHead,
            false,
            downedNow,
            category);

        const auto audioType = isHead
            ? GameplayAudioEventType::Headshot
            : GameplayAudioEventType::Hitmarker;
        m_audioEvents.push_back(GameplayAudioEvent{
            audioType, category, hitPos, IsLocalActorId(attackerId), false, 0, attackerId
        });
        return;
    }
}

void LocalMatchSession::RecordLocalWeaponDamage(const std::string& weaponId, float dmg) {
    if (IsFiringRange() || weaponId.empty() || dmg <= 0.0f) {
        return;
    }
    m_localTelemetry.weaponStats[weaponId].damage += dmg;
}

void LocalMatchSession::RecordLocalWeaponKill(const std::string& weaponId, bool headshot) {
    if (IsFiringRange() || weaponId.empty()) {
        return;
    }
    auto& entry = m_localTelemetry.weaponStats[weaponId];
    ++entry.kills;
    if (headshot) {
        ++entry.headshots;
    }
}

} // namespace gameplay::game_modes
