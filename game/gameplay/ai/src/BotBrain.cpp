#include "gameplay/ai/BotBrain.hpp"
#include "gameplay/ai/NavMesh.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "engine/physics/PhysicsWorld.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gameplay::ai {

namespace {

float WrapAngleDeg(float deg) {
    while (deg > 180.0f) deg -= 360.0f;
    while (deg < -180.0f) deg += 360.0f;
    return deg;
}

float MoveTowardsAngle(float current, float target, float maxDelta) {
    const float diff = WrapAngleDeg(target - current);
    if (std::abs(diff) <= maxDelta) {
        return target;
    }
    return current + ((diff > 0.0f) ? maxDelta : -maxDelta);
}

BotDifficultyProfile ProfileFor(BotDifficulty diff) {
    BotDifficultyProfile p;
    switch (diff) {
    case BotDifficulty::Easy:
        p.reactionTimeSec = 0.65f;
        p.aimSpeedDegPerSec = 115.0f;
        p.aimErrorDeg = 5.5f;
        p.visionRangeMeters = 24.0f;
        p.visionFovDeg = 85.0f;
        p.hearingRangeMeters = 12.0f;
        p.burstDurationSec = 0.30f;
        p.burstPauseSec = 0.55f;
        p.usesTacticalStrafe = false;
        p.retreatsWhenLowHealth = false;
        break;
    case BotDifficulty::Normal:
        p.reactionTimeSec = 0.38f;
        p.aimSpeedDegPerSec = 195.0f;
        p.aimErrorDeg = 2.8f;
        p.visionRangeMeters = 32.0f;
        p.visionFovDeg = 105.0f;
        p.hearingRangeMeters = 18.0f;
        p.burstDurationSec = 0.45f;
        p.burstPauseSec = 0.35f;
        p.usesTacticalStrafe = true;
        p.retreatsWhenLowHealth = true;
        break;
    case BotDifficulty::Hard:
        p.reactionTimeSec = 0.22f;
        p.aimSpeedDegPerSec = 290.0f;
        p.aimErrorDeg = 1.4f;
        p.visionRangeMeters = 40.0f;
        p.visionFovDeg = 120.0f;
        p.hearingRangeMeters = 24.0f;
        p.burstDurationSec = 0.55f;
        p.burstPauseSec = 0.22f;
        p.usesTacticalStrafe = true;
        p.retreatsWhenLowHealth = true;
        break;
    case BotDifficulty::Expert:
        p.reactionTimeSec = 0.14f;
        p.aimSpeedDegPerSec = 400.0f;
        p.aimErrorDeg = 0.65f;
        p.visionRangeMeters = 48.0f;
        p.visionFovDeg = 135.0f;
        p.hearingRangeMeters = 30.0f;
        p.burstDurationSec = 0.65f;
        p.burstPauseSec = 0.16f;
        p.usesTacticalStrafe = true;
        p.retreatsWhenLowHealth = true;
        break;
    }
    return p;
}

} // namespace

BotBrain::BotBrain(BotDifficulty difficulty, uint32_t seed)
    : m_difficulty(difficulty), m_rngState(seed == 0 ? 1u : seed) {
    m_profile = ProfileFor(difficulty);
    BuildTree();
}

void BotBrain::SetDifficulty(BotDifficulty difficulty) {
    m_difficulty = difficulty;
    m_profile = ProfileFor(difficulty);
}

void BotBrain::SetSquadOrder(BotSquadOrder order, const glm::vec3& anchorPos) {
    m_squadOrder = order;
    m_orderAnchorPos = anchorPos;
    m_path.clear();
    m_pathIndex = 0;
    m_repathTimer = 0.0f;
}

void BotBrain::Reset() {
    m_hasVisibleEnemy = false;
    m_targetActorId = 0;
    m_memoryTimer = 0.0f;
    m_reactionTimer = 0.0f;
    m_perceptionScanTimer = 0.0f;
    m_lastEnvVisibilityMult = 1.0f;
    m_squadOrder = BotSquadOrder::Autonomous;
    m_burstTimer = 0.0f;
    m_inBurstPause = false;
    m_throwCooldownTimer = 0.0f;
    m_plateCooldownTimer = 0.0f;
    m_abilityCooldownTimer = 0.0f;
    m_path.clear();
    m_pathIndex = 0;
    m_repathTimer = 0.0f;
    m_hasPatrolGoal = false;
}

void BotBrain::BuildTree() {
    auto root = std::make_unique<BTSelector<Blackboard>>();

    // 0. Under heavy suppression: break contact, crouch, hold fire briefly, and screen with smoke.
    {
        auto suppressSeq = std::make_unique<BTSequence<Blackboard>>();
        suppressSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            return bb.self.suppression > 0.5f && bb.self.healthRatio > 0.05f;
        }));
        suppressSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            bb.wantsCrouch = true;
            bb.wantsAds = false;
            bb.wantsFire = false;
            bb.wantsSprint = true;
            if (bb.self.throwableCounts[1] > 0 && bb.brain->m_throwCooldownTimer <= 0.0f) {
                bb.wantsThrow = true;
                bb.throwKind = 1; // M18 Smoke
                bb.brain->m_throwCooldownTimer = 6.5f;
            }
            if (bb.enemyVisible || bb.hasMemoryTarget) {
                const glm::vec3 away = glm::normalize(
                    glm::vec3(bb.self.position.x - bb.enemyPos.x, 0.0f, bb.self.position.z - bb.enemyPos.z) +
                    glm::vec3(0.001f, 0.0f, 0.001f));
                bb.brain->MoveAlongPath(bb, bb.self.position + away * 8.0f);
            }
            // Suppressed bots take longer to reacquire and fire with wider error.
            bb.brain->m_reactionTimer = std::max(bb.brain->m_reactionTimer,
                bb.brain->m_profile.reactionTimeSec * 1.6f);
            return BTStatus::Success;
        }));
        root->AddChild(std::move(suppressSeq));
    }

    // 0b. Medic & squadmate rescue: deploy smoke and revive downed allies.
    {
        auto rescueSeq = std::make_unique<BTSequence<Blackboard>>();
        rescueSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            if (!bb.self.hasDownedAllyNearby) return false;
            return bb.brain->m_archetype == BotArchetype::Medic ||
                   bb.brain->m_archetype == BotArchetype::Support ||
                   !bb.enemyVisible;
        }));
        rescueSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            const float dist = glm::length(glm::vec2(
                bb.self.downedAllyPos.x - bb.self.position.x,
                bb.self.downedAllyPos.z - bb.self.position.z));
            if (dist > 2.0f) {
                bb.brain->MoveAlongPath(bb, bb.self.downedAllyPos);
                bb.wantsSprint = true;
            } else {
                bb.wantsCrouch = true;
                bb.wantsInteract = true;
            }
            if (dist <= 9.0f && dist > 1.8f && bb.self.throwableCounts[1] > 0 && bb.brain->m_throwCooldownTimer <= 0.0f) {
                bb.wantsThrow = true;
                bb.throwKind = 1; // M18 Smoke
                bb.brain->m_throwCooldownTimer = 6.5f;
            }
            if (dist <= 3.0f && bb.self.abilityReady && bb.brain->m_abilityCooldownTimer <= 0.0f &&
                (bb.brain->m_archetype == BotArchetype::Medic || bb.brain->m_archetype == BotArchetype::Support)) {
                bb.wantsAbility = true;
                bb.brain->m_abilityCooldownTimer = 3.5f;
            }
            return BTStatus::Success;
        }));
        root->AddChild(std::move(rescueSeq));
    }

    // 1. Retreat / seek cover when critically wounded
    {
        auto retreatSeq = std::make_unique<BTSequence<Blackboard>>();
        retreatSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            return bb.brain->m_profile.retreatsWhenLowHealth &&
                   bb.self.healthRatio < 0.30f &&
                   (bb.enemyVisible || bb.hasMemoryTarget);
        }));
        retreatSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            const glm::vec3 away = glm::normalize(
                glm::vec3(bb.self.position.x - bb.enemyPos.x, 0.0f, bb.self.position.z - bb.enemyPos.z) +
                glm::vec3(0.001f, 0.0f, 0.001f));
            glm::vec3 retreatGoal = bb.self.position + away * 10.0f;
            if (bb.navMesh && bb.navMesh->IsBuilt()) {
                glm::vec3 navGoal;
                if (bb.navMesh->FindRandomPointAround(retreatGoal, 5.0f, bb.brain->m_rngState++, navGoal)) {
                    retreatGoal = navGoal;
                }
            }
            bb.brain->MoveAlongPath(bb, retreatGoal);
            bb.wantsSprint = true;
            bb.wantsReload = (bb.self.ammoInMag < 10 && bb.self.reserveAmmo > 0);
            if (bb.self.throwableCounts[1] > 0 && bb.brain->m_throwCooldownTimer <= 0.0f) {
                bb.wantsThrow = true;
                bb.throwKind = 1;
                bb.brain->m_throwCooldownTimer = 6.5f;
            }
            if (bb.self.abilityReady && bb.brain->m_abilityCooldownTimer <= 0.0f) {
                bb.wantsAbility = true;
                bb.brain->m_abilityCooldownTimer = 3.5f;
            }
            return BTStatus::Success;
        }));
        root->AddChild(std::move(retreatSeq));
    }

    // 1b. Insert spare Armor Plate in cover when armor is depleted
    {
        auto plateSeq = std::make_unique<BTSequence<Blackboard>>();
        plateSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            return !bb.enemyVisible &&
                   bb.self.spareArmorPlates > 0 &&
                   bb.self.armorRatio < 0.35f &&
                   bb.brain->m_plateCooldownTimer <= 0.0f;
        }));
        plateSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            bb.wantsCrouch = true;
            bb.wantsUsePlate = true;
            bb.brain->m_plateCooldownTimer = 3.0f;
            return BTStatus::Success;
        }));
        root->AddChild(std::move(plateSeq));
    }

    // 2. Reload when magazine empty or safe low-ammo
    {
        auto reloadSeq = std::make_unique<BTSequence<Blackboard>>();
        reloadSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            if (bb.self.isReloading || bb.self.reserveAmmo == 0) return false;
            return (bb.self.ammoInMag == 0) || (!bb.enemyVisible && bb.self.ammoInMag <= 8);
        }));
        reloadSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            bb.wantsReload = true;
            if (bb.enemyVisible && bb.brain->m_profile.usesTacticalStrafe) {
                bb.strafeDir = bb.brain->m_strafeSign;
                bb.wantsCrouch = true;
            }
            return BTStatus::Success;
        }));
        root->AddChild(std::move(reloadSeq));
    }

    // 2b. Flush occluded enemies using offensive throwables (Frag/Molotov/Flash/EMP)
    {
        auto throwSeq = std::make_unique<BTSequence<Blackboard>>();
        throwSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            if (bb.enemyVisible || !bb.hasMemoryTarget || bb.brain->m_throwCooldownTimer > 0.0f) {
                return false;
            }
            const float dist = glm::length(bb.enemyPos - bb.self.position);
            if (dist < 6.5f || dist > 26.0f) return false;
            return bb.self.throwableCounts[0] > 0 || bb.self.throwableCounts[3] > 0 ||
                   bb.self.throwableCounts[2] > 0 || bb.self.throwableCounts[5] > 0;
        }));
        throwSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            static constexpr uint8_t kPriority[4] = {0u, 3u, 2u, 5u}; // Frag, Molotov, Flash, EMP
            for (uint8_t k : kPriority) {
                if (bb.self.throwableCounts[k] > 0) {
                    bb.wantsThrow = true;
                    bb.throwKind = k;
                    bb.brain->m_throwCooldownTimer = 7.0f;
                    break;
                }
            }
            return bb.wantsThrow ? BTStatus::Success : BTStatus::Failure;
        }));
        root->AddChild(std::move(throwSeq));
    }

    // 3. Engage visible enemy
    {
        auto combatSeq = std::make_unique<BTSequence<Blackboard>>();
        combatSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            return bb.enemyVisible;
        }));
        combatSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            const float dist = glm::length(bb.enemyPos - bb.self.position);
            const BotArchetype arch = bb.brain->m_archetype;
            const float adsThresh = (arch == BotArchetype::Marksman) ? 8.0f : 14.0f;
            bb.wantsAds = (!bb.self.isMeleeWeapon && dist > adsThresh);

            // Burst discipline
            bb.brain->m_burstTimer -= bb.fixedDt;
            if (bb.brain->m_burstTimer <= 0.0f) {
                bb.brain->m_inBurstPause = !bb.brain->m_inBurstPause;
                bb.brain->m_burstTimer = bb.brain->m_inBurstPause
                    ? bb.brain->m_profile.burstPauseSec
                    : bb.brain->m_profile.burstDurationSec;
            }

            const bool inRange = bb.self.isMeleeWeapon ? (dist <= 2.9f) : true;
            if (bb.brain->m_reactionTimer <= 0.0f && (!bb.brain->m_inBurstPause || bb.self.isMeleeWeapon) &&
                bb.self.ammoInMag > 0 && inRange) {
                bb.wantsFire = true;
            }

            if (bb.self.abilityReady && bb.brain->m_abilityCooldownTimer <= 0.0f) {
                const float triggerDist = (arch == BotArchetype::Breacher) ? 13.5f : 19.0f;
                const bool needsDefensive = (arch != BotArchetype::Support) || (bb.self.healthRatio < 0.80f);
                if (dist <= triggerDist && needsDefensive) {
                    bb.wantsAbility = true;
                    bb.brain->m_abilityCooldownTimer = 3.5f;
                }
            }

            if (bb.brain->m_profile.usesTacticalStrafe && !bb.self.isMeleeWeapon) {
                bb.brain->m_strafeSwitchTimer -= bb.fixedDt;
                if (bb.brain->m_strafeSwitchTimer <= 0.0f) {
                    bb.brain->m_strafeSwitchTimer = 1.1f;
                    bb.brain->m_strafeSign = -bb.brain->m_strafeSign;
                }
                bb.strafeDir = bb.brain->m_strafeSign;
            }

            float engageDist = 18.0f;
            if (bb.self.isMeleeWeapon) engageDist = 1.55f;
            else if (arch == BotArchetype::Marksman) engageDist = 27.0f;
            else if (arch == BotArchetype::Breacher) engageDist = 7.5f;
            else if (arch == BotArchetype::Support) engageDist = 20.0f;

            if (dist > engageDist) {
                bb.brain->MoveAlongPath(bb, bb.enemyPos);
                if ((bb.self.isMeleeWeapon && dist > 2.2f) ||
                    (arch == BotArchetype::Breacher && dist > 11.0f)) {
                    bb.wantsSprint = true;
                }
            } else if ((arch == BotArchetype::Marksman && dist > 14.0f) ||
                       (arch == BotArchetype::Support && dist > 10.0f)) {
                bb.wantsCrouch = true;
            }
            return BTStatus::Success;
        }));
        root->AddChild(std::move(combatSeq));
    }

    // 4. Pursue last known / heard target position
    {
        auto huntSeq = std::make_unique<BTSequence<Blackboard>>();
        huntSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            return bb.hasMemoryTarget;
        }));
        huntSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            bb.brain->MoveAlongPath(bb, bb.enemyPos);
            bb.wantsSprint = true;
            return BTStatus::Success;
        }));
        root->AddChild(std::move(huntSeq));
    }

    // 5. Squad Order execution (Follow / Hold / Rush Objective / Cover Me)
    {
        auto orderSeq = std::make_unique<BTSequence<Blackboard>>();
        orderSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            return bb.brain->m_squadOrder != BotSquadOrder::Autonomous;
        }));
        orderSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            const glm::vec3 goal = (bb.brain->m_squadOrder == BotSquadOrder::RushObjective && bb.self.hasObjectiveTarget)
                ? bb.self.objectiveTargetPos
                : bb.brain->m_orderAnchorPos;
            const float dist = glm::length(glm::vec2(
                goal.x - bb.self.position.x,
                goal.z - bb.self.position.z));
            if (bb.brain->m_squadOrder == BotSquadOrder::HoldPosition) {
                if (dist > 2.4f) {
                    bb.brain->MoveAlongPath(bb, goal);
                } else {
                    bb.wantsCrouch = true;
                    if (bb.self.spareArmorPlates > 0 && bb.self.armorRatio < 0.55f && bb.brain->m_plateCooldownTimer <= 0.0f) {
                        bb.wantsUsePlate = true;
                        bb.brain->m_plateCooldownTimer = 3.0f;
                    }
                }
            } else if (bb.brain->m_squadOrder == BotSquadOrder::RushObjective) {
                if (dist > 2.0f) {
                    bb.brain->MoveAlongPath(bb, goal);
                    bb.wantsSprint = true;
                }
            } else if (bb.brain->m_squadOrder == BotSquadOrder::CoverMe) {
                if (dist > 3.5f) {
                    bb.brain->MoveAlongPath(bb, goal);
                    bb.wantsSprint = (dist > 7.5f);
                } else if (bb.self.abilityReady && bb.brain->m_abilityCooldownTimer <= 0.0f) {
                    bb.wantsAbility = true;
                    bb.brain->m_abilityCooldownTimer = 4.0f;
                }
            } else {
                // FollowMe
                if (dist > 4.0f) {
                    bb.brain->MoveAlongPath(bb, goal);
                    bb.wantsSprint = (dist > 8.5f);
                }
            }
            return BTStatus::Success;
        }));
        root->AddChild(std::move(orderSeq));
    }

    // 5b. Objective play when Autonomous and objective point is active
    {
        auto objSeq = std::make_unique<BTSequence<Blackboard>>();
        objSeq->AddChild(std::make_unique<BTCondition<Blackboard>>([](const Blackboard& bb) {
            return bb.self.hasObjectiveTarget;
        }));
        objSeq->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
            const float dist = glm::length(glm::vec2(
                bb.self.objectiveTargetPos.x - bb.self.position.x,
                bb.self.objectiveTargetPos.z - bb.self.position.z));
            if (dist > 2.2f) {
                bb.brain->MoveAlongPath(bb, bb.self.objectiveTargetPos);
                bb.wantsSprint = (dist > 8.0f);
            } else {
                bb.wantsCrouch = true;
            }
            return BTStatus::Success;
        }));
        root->AddChild(std::move(objSeq));
    }

    // 6. Patrol waypoints / navmesh random patrol
    root->AddChild(std::make_unique<BTAction<Blackboard>>([](Blackboard& bb) {
        const float distToGoal = bb.brain->m_hasPatrolGoal
            ? glm::length(glm::vec2(bb.brain->m_patrolGoal.x - bb.self.position.x,
                                    bb.brain->m_patrolGoal.z - bb.self.position.z))
            : 0.0f;

        if (!bb.brain->m_hasPatrolGoal || distToGoal < 1.6f) {
            bb.brain->m_rngState = bb.brain->m_rngState * 1664525u + 1013904223u;
            if (bb.patrolWaypoints && !bb.patrolWaypoints->empty()) {
                const size_t idx = bb.brain->m_rngState % bb.patrolWaypoints->size();
                bb.brain->m_patrolGoal = (*bb.patrolWaypoints)[idx];
                bb.brain->m_hasPatrolGoal = true;
            } else if (bb.navMesh && bb.navMesh->IsBuilt()) {
                glm::vec3 pt;
                if (bb.navMesh->FindRandomPoint(bb.brain->m_rngState, pt)) {
                    bb.brain->m_patrolGoal = pt;
                    bb.brain->m_hasPatrolGoal = true;
                }
            }
        }

        if (bb.brain->m_hasPatrolGoal) {
            bb.brain->MoveAlongPath(bb, bb.brain->m_patrolGoal);
        }
        return BTStatus::Success;
    }));

    m_root = std::move(root);
}

void BotBrain::MoveAlongPath(Blackboard& bb, const glm::vec3& destination) {
    glm::vec3 activeGoal = destination;
    if (bb.self.hasJumpPad && destination.y - bb.self.position.y > 1.8f) {
        const float padDist = glm::length(bb.self.nearestJumpPadPos - bb.self.position);
        if (padDist > 0.6f && padDist < 9.0f) {
            activeGoal = bb.self.nearestJumpPadPos;
            bb.wantsSprint = true;
        }
    }

    m_repathTimer -= bb.fixedDt;
    if (m_repathTimer <= 0.0f || m_path.empty()) {
        m_repathTimer = 0.45f;
        m_pathIndex = 0;
        if (bb.navMesh && bb.navMesh->IsBuilt()) {
            if (!bb.navMesh->FindPath(bb.self.position, activeGoal, m_path)) {
                m_path = {activeGoal};
            }
        } else {
            m_path = {activeGoal};
        }
    }

    while (m_pathIndex + 1 < m_path.size()) {
        const glm::vec2 d(
            m_path[m_pathIndex].x - bb.self.position.x,
            m_path[m_pathIndex].z - bb.self.position.z);
        if (glm::length(d) < 1.15f) {
            ++m_pathIndex;
        } else {
            break;
        }
    }

    if (m_pathIndex < m_path.size()) {
        bb.desiredMoveTarget = m_path[m_pathIndex];
        bb.wantsMove = true;
    }
}

void BotBrain::UpdatePerception(
    const BotSelfState& self,
    const std::vector<PerceivedTarget>& candidates,
    const engine::physics::PhysicsWorld* physics,
    float fixedDt) {
    const float yawRad = glm::radians(self.currentYawDeg);
    const glm::vec3 fwd(std::cos(yawRad), 0.0f, std::sin(yawRad));
    const float minDot = std::cos(glm::radians(m_profile.visionFovDeg * 0.5f));

    m_perceptionScanTimer = std::max(0.0f, m_perceptionScanTimer - fixedDt);
    const bool forceFullScan = (physics == nullptr) || (m_perceptionScanTimer <= 0.0f) ||
        (std::abs(self.envVisibilityMult - m_lastEnvVisibilityMult) > 0.01f);

    bool foundVisible = false;
    uint32_t bestId = 0;
    float bestDist = std::numeric_limits<float>::max();
    glm::vec3 bestPos{0.0f};

    bool heardEnemy = false;
    float bestHeardDist = m_profile.hearingRangeMeters;
    glm::vec3 heardPos{0.0f};

    for (const auto& c : candidates) {
        if (c.actorId == self.actorId) continue;
        if (self.teamId != 255 && c.teamId == self.teamId) continue;

        const glm::vec3 toTarget = c.eyePosition - self.eyePosition;
        const float dist = glm::length(toTarget);
        if (dist < 0.05f) continue;

        if (c.isFiringRecently && dist < bestHeardDist && (!c.isCloaked || dist < 10.0f)) {
            heardEnemy = true;
            bestHeardDist = dist;
            heardPos = c.position;
        }

        const float baseVision = m_profile.visionRangeMeters * std::clamp(self.envVisibilityMult, 0.35f, 1.0f);
        const float effectiveVision = c.isCloaked
            ? std::min(baseVision * 0.32f, 9.5f)
            : baseVision;
        if (dist > effectiveVision) continue;

        const glm::vec3 planarDir = glm::normalize(glm::vec3(toTarget.x, 0.0f, toTarget.z) + glm::vec3(1e-5f, 0.0f, 0.0f));
        if (glm::dot(fwd, planarDir) < minDot && dist > 3.5f) {
            continue;
        }

        const bool isActiveTarget = (m_hasVisibleEnemy && c.actorId == m_targetActorId);
        const bool isCloseAmbush = (!m_hasVisibleEnemy && dist <= 6.5f);
        if (!forceFullScan && !isActiveTarget && !isCloseAmbush) {
            continue;
        }

        bool hasLos = true;
        const bool runRaycast = (physics != nullptr) &&
            (forceFullScan || isCloseAmbush || (isActiveTarget && ((m_seq & 1u) == 0u)));
        if (runRaycast) {
            const auto hit = physics->Raycast(
                self.eyePosition,
                toTarget / dist,
                dist - 0.35f,
                (1u << engine::physics::Layers::StaticWorld) | (1u << engine::physics::Layers::DynamicProp));
            if (hit.hit) {
                hasLos = false;
            }
        }

        if (hasLos && dist < bestDist) {
            foundVisible = true;
            bestDist = dist;
            bestId = c.actorId;
            bestPos = c.eyePosition;
        }
    }

    if (forceFullScan && physics != nullptr) {
        m_lastEnvVisibilityMult = self.envVisibilityMult;
        m_perceptionScanTimer = 0.055f + static_cast<float>((m_rngState + self.actorId) & 3u) * 0.010f;
    }

    if (foundVisible) {
        if (!m_hasVisibleEnemy || bestId != m_targetActorId) {
            m_reactionTimer = m_profile.reactionTimeSec;
            m_burstTimer = m_profile.burstDurationSec;
            m_inBurstPause = false;
        }
        m_hasVisibleEnemy = true;
        m_targetActorId = bestId;
        m_lastKnownEnemyPos = bestPos;
        m_memoryTimer = 4.0f;
        m_reactionTimer = std::max(0.0f, m_reactionTimer - fixedDt);
    } else {
        m_hasVisibleEnemy = false;
        if (heardEnemy) {
            m_lastKnownEnemyPos = heardPos;
            m_memoryTimer = 3.0f;
        } else {
            m_memoryTimer = std::max(0.0f, m_memoryTimer - fixedDt);
        }
    }
}

engine::input::PlayerInputCmd BotBrain::Think(
    const BotSelfState& self,
    const std::vector<PerceivedTarget>& candidates,
    const std::vector<glm::vec3>& patrolWaypoints,
    const NavMesh* navMesh,
    const engine::physics::PhysicsWorld* physics,
    float fixedDt) {
    m_throwCooldownTimer = std::max(0.0f, m_throwCooldownTimer - fixedDt);
    m_plateCooldownTimer = std::max(0.0f, m_plateCooldownTimer - fixedDt);
    m_abilityCooldownTimer = std::max(0.0f, m_abilityCooldownTimer - fixedDt);
    UpdatePerception(self, candidates, physics, fixedDt);

    Blackboard bb;
    bb.brain = this;
    bb.self = self;
    bb.navMesh = navMesh;
    bb.patrolWaypoints = &patrolWaypoints;
    bb.fixedDt = fixedDt;
    bb.enemyVisible = m_hasVisibleEnemy;
    bb.hasMemoryTarget = (m_memoryTimer > 0.0f);
    bb.enemyPos = m_lastKnownEnemyPos;
    const float aimChestDrop = (m_difficulty == BotDifficulty::Easy) ? 0.36f
        : (m_difficulty == BotDifficulty::Normal ? 0.28f : 0.14f);
    bb.enemyAimPos = m_lastKnownEnemyPos - glm::vec3(0.0f, aimChestDrop, 0.0f);

    if (m_root) {
        m_root->Tick(bb);
    }

    // Compute desired yaw/pitch
    float desiredYaw = self.currentYawDeg;
    float desiredPitch = 0.0f;
    if (bb.enemyVisible || bb.hasMemoryTarget) {
        const glm::vec3 aimVec = bb.enemyAimPos - self.eyePosition;
        const float horiz = std::sqrt(aimVec.x * aimVec.x + aimVec.z * aimVec.z);
        if (horiz > 1e-3f) {
            desiredYaw = glm::degrees(std::atan2(aimVec.z, aimVec.x));
            desiredPitch = glm::degrees(std::atan2(aimVec.y, horiz));
            if (bb.wantsThrow) {
                desiredPitch += std::min(22.0f, horiz * 0.65f);
            }
        }
        if (bb.enemyVisible) {
            // Subtle organic aim wobble scaled by difficulty aimErrorDeg
            m_rngState = m_rngState * 1664525u + 1013904223u;
            const float jitter = (static_cast<float>(m_rngState & 0xFFFFu) / 65535.0f - 0.5f) * 2.0f;
            desiredYaw += jitter * m_profile.aimErrorDeg;
            desiredPitch += jitter * (m_profile.aimErrorDeg * 0.5f);
        }
    } else if (bb.wantsMove) {
        const glm::vec2 moveVec(bb.desiredMoveTarget.x - self.position.x, bb.desiredMoveTarget.z - self.position.z);
        if (glm::length(moveVec) > 0.2f) {
            desiredYaw = glm::degrees(std::atan2(moveVec.y, moveVec.x));
        }
    }

    const float maxTurn = m_profile.aimSpeedDegPerSec * fixedDt;
    const float nextYaw = MoveTowardsAngle(self.currentYawDeg, desiredYaw, maxTurn);
    const float nextPitch = std::clamp(
        MoveTowardsAngle(self.currentPitchDeg, desiredPitch, maxTurn),
        -75.0f,
        75.0f);

    engine::input::PlayerInputCmd cmd;
    cmd.sequenceId = ++m_seq;
    cmd.lookYawDelta = WrapAngleDeg(nextYaw - self.currentYawDeg);
    cmd.lookPitchDelta = nextPitch - self.currentPitchDeg;
    cmd.fireHeld = bb.wantsFire;
    cmd.firePressed = bb.wantsFire;
    cmd.adsHeld = bb.wantsAds;
    cmd.reloadPressed = bb.wantsReload;
    cmd.crouchHeld = bb.wantsCrouch;
    cmd.sprintHeld = bb.wantsSprint;
    cmd.useEquipmentPressed = bb.wantsUsePlate;
    cmd.abilityPressed = bb.wantsAbility;
    cmd.interactHeld = bb.wantsInteract;
    cmd.throwGrenadePressed = bb.wantsThrow;
    if (bb.wantsThrow) {
        cmd.weaponSlot = static_cast<uint8_t>(4u + (bb.throwKind % 6u));
    }

    if (bb.wantsMove) {
        const glm::vec2 toTarget(bb.desiredMoveTarget.x - self.position.x, bb.desiredMoveTarget.z - self.position.z);
        const float dist = glm::length(toTarget);
        if (dist > 0.15f) {
            const glm::vec2 dir = toTarget / dist;
            const float yr = glm::radians(nextYaw);
            const glm::vec2 fwd(std::cos(yr), std::sin(yr));
            const glm::vec2 right(-fwd.y, fwd.x);
            cmd.moveForward = std::clamp(glm::dot(dir, fwd), -1.0f, 1.0f);
            cmd.moveRight = std::clamp(glm::dot(dir, right), -1.0f, 1.0f);
        }
    }

    if (std::abs(bb.strafeDir) > 0.1f) {
        cmd.moveRight = std::clamp(cmd.moveRight + bb.strafeDir * 0.85f, -1.0f, 1.0f);
    }

    return cmd;
}

} // namespace gameplay::ai
