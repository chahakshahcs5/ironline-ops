#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "local_match/LocalMatchTags.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::game_modes {

using detail::MakeGadgetKey;

namespace {

struct GadgetSpec {
    int32_t buyCost = 350;
    glm::vec3 halfExtents{0.42f, 0.58f, 0.42f};
    float maxHp = 160.0f;
    float armSec = 1.0f;
    float lifeSec = 35.0f;
    const char* label = "AUTO SENTRY TURRET";
};

GadgetSpec GadgetSpecForKind(GadgetKind kind) {
    switch (kind) {
    case GadgetKind::SentryTurret:
        return GadgetSpec{650, glm::vec3(0.42f, 0.58f, 0.42f), 160.0f, 1.0f, 35.0f, "AUTO SENTRY TURRET"};
    case GadgetKind::BallisticBarricade:
        return GadgetSpec{350, glm::vec3(1.12f, 0.68f, 0.28f), 280.0f, 0.35f, 48.0f, "BALLISTIC BARRICADE"};
    case GadgetKind::TrophyPod:
        return GadgetSpec{450, glm::vec3(0.36f, 0.36f, 0.36f), 120.0f, 0.50f, 38.0f, "TROPHY APS POD"};
    case GadgetKind::ClaymoreMine:
        return GadgetSpec{350, glm::vec3(0.28f, 0.22f, 0.14f), 55.0f, 0.80f, 55.0f, "CLAYMORE MINE"};
    case GadgetKind::MotionSensor:
        return GadgetSpec{300, glm::vec3(0.24f, 0.28f, 0.24f), 85.0f, 0.50f, 28.0f, "MOTION SENSOR"};
    case GadgetKind::JammerPod:
        return GadgetSpec{450, glm::vec3(0.38f, 0.45f, 0.38f), 135.0f, 0.65f, 36.0f, "ECM JAMMER POD"};
    case GadgetKind::TraumaStation:
        return GadgetSpec{425, glm::vec3(0.45f, 0.36f, 0.45f), 140.0f, 0.50f, 34.0f, "TRAUMA STATION"};
    case GadgetKind::ShockTrap:
        return GadgetSpec{350, glm::vec3(0.28f, 0.22f, 0.28f), 65.0f, 0.65f, 55.0f, "ARC SHOCK TRAP"};
    default:
        return GadgetSpec{};
    }
}

float WrapAngleDeltaDeg(float targetDeg, float currentDeg) {
    float delta = std::fmod(targetDeg - currentDeg + 180.0f, 360.0f);
    if (delta < 0.0f) delta += 360.0f;
    return delta - 180.0f;
}

} // namespace

void LocalMatchSession::ClearDeployableGadgets() {
    for (auto& g : m_gadgets) {
        if (!g.bodyId.IsInvalid()) {
            m_physics.DestroyBody(g.bodyId);
            g.bodyId = JPH::BodyID();
        }
    }
    m_gadgets.clear();
    m_nextGadgetId = 1;
}

bool LocalMatchSession::TryBuyGadgetForActor(uint32_t actorId, GadgetKind kind) {
    if (kind == GadgetKind::None || !IsBuyAllowedForActor(actorId)) {
        return false;
    }
    const GadgetSpec spec = GadgetSpecForKind(kind);
    const int32_t effectiveCost = IsFiringRange() ? 0 : spec.buyCost;
    SimActor* a = FindActor(actorId);
    if (!a || a->isBot || a->credits < effectiveCost) {
        return false;
    }
    if (a->heldGadget == kind && a->gadgetCharges >= 2u) {
        return false;
    }

    a->credits -= effectiveCost;
    if (a->heldGadget != kind) {
        a->heldGadget = kind;
        a->gadgetCharges = 1u;
    } else {
        ++a->gadgetCharges;
    }

    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Buy,
        gameplay::weapons::WeaponCategory::AssaultRifle,
        a->controller.Position(),
        IsLocalActorId(a->actorId),
        false,
        0,
        a->actorId
    });
    EmitActorPickupNotice(
        *a,
        WorldPickupKind::AmmoCrate,
        std::string("PURCHASED ") + spec.label + " ([O] DEPLOY)",
        1.8f);
    return true;
}

bool LocalMatchSession::TryBuyGadget(GadgetKind kind) {
    return TryBuyGadgetForActor(m_localActorId, kind);
}

bool LocalMatchSession::TryDeployGadgetForActor(SimActor& actor) {
    if (actor.isBot || !actor.combat.alive || actor.combat.downed ||
        actor.heldGadget == GadgetKind::None || actor.gadgetCharges == 0u) {
        return false;
    }

    const GadgetKind kind = actor.heldGadget;
    const GadgetSpec spec = GadgetSpecForKind(kind);
    --actor.gadgetCharges;
    if (actor.gadgetCharges == 0u) {
        actor.heldGadget = GadgetKind::None;
    }

    const glm::vec3 fwd = actor.controller.PlanarForward();
    const glm::vec3 actorPos = actor.controller.Position();
    glm::vec3 deployPos = actorPos + fwd * 1.75f;
    deployPos.x = std::clamp(deployPos.x, m_mapConfig.boundsMin.x + 1.4f, m_mapConfig.boundsMax.x - 1.4f);
    deployPos.z = std::clamp(deployPos.z, m_mapConfig.boundsMin.z + 1.4f, m_mapConfig.boundsMax.z - 1.4f);

    const auto groundHit = m_physics.Raycast(
        deployPos + glm::vec3(0.0f, 1.4f, 0.0f),
        glm::vec3(0.0f, -1.0f, 0.0f),
        3.2f,
        1u << engine::physics::Layers::StaticWorld);
    deployPos.y = groundHit.hit ? groundHit.point.y : actorPos.y;

    if (m_gadgets.size() >= 12u) {
        if (!m_gadgets.front().bodyId.IsInvalid()) {
            m_physics.DestroyBody(m_gadgets.front().bodyId);
        }
        m_gadgets.erase(m_gadgets.begin());
    }

    DeployableGadgetState g;
    g.id = m_nextGadgetId++;
    g.ownerActorId = actor.actorId;
    g.ownerTeam = actor.teamId;
    g.ownerName = actor.combat.displayName;
    g.kind = kind;
    g.position = deployPos;
    g.halfExtents = spec.halfExtents;
    g.yawDeg = -actor.controller.YawDeg() - 90.0f;
    g.hp = spec.maxHp;
    g.maxHp = spec.maxHp;
    g.armTimer = spec.armSec;
    g.remainingSec = spec.lifeSec;

    const glm::quat q = glm::angleAxis(glm::radians(g.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    g.bodyId = m_physics.CreateBoxBody(
        g.halfExtents,
        g.position + glm::vec3(0.0f, g.halfExtents.y, 0.0f),
        q,
        engine::physics::Layers::DynamicProp,
        true,
        MakeGadgetKey(g.id));
    m_gadgets.push_back(std::move(g));

    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Pickup,
        gameplay::weapons::WeaponCategory::AssaultRifle,
        deployPos,
        IsLocalActorId(actor.actorId),
        false,
        0,
        actor.actorId
    });
    EmitActorPickupNotice(actor, WorldPickupKind::AmmoCrate, std::string("DEPLOYED ") + spec.label, 1.7f);
    return true;
}

bool LocalMatchSession::TryDeployGadgetForLocal() {
    SimActor* a = FindActor(m_localActorId);
    return a ? TryDeployGadgetForActor(*a) : false;
}

void LocalMatchSession::DamageDeployableGadget(
    uint32_t gadgetId,
    float dmg,
    uint32_t attackerId,
    uint8_t attackerTeam,
    const std::string& attackerName) {
    (void)attackerName;
    for (auto it = m_gadgets.begin(); it != m_gadgets.end(); ++it) {
        if (it->id != gadgetId) continue;
        if (!m_friendlyFire && attackerId != 0 &&
            (it->ownerActorId == attackerId || (m_mode.teamBased && it->ownerTeam == attackerTeam && attackerTeam < 2))) {
            return;
        }
        if (const SimActor* atk = FindActor(attackerId); atk && !atk->isBot) {
            dmg *= std::clamp(atk->operatorGadgetDamageMult, 0.5f, 3.0f);
        }
        it->hp -= dmg;
        if (it->hp <= 0.0f) {
            const glm::vec3 pos = it->position + glm::vec3(0.0f, it->halfExtents.y, 0.0f);
            if (!it->bodyId.IsInvalid()) {
                m_physics.DestroyBody(it->bodyId);
            }
            m_vfxEvents.push_back(GameplayVfxEvent{
                GameplayVfxType::ImpactSpark, pos, glm::vec3(0.0f, 1.0f, 0.0f),
                true, false, true, false, 2.2f
            });
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Explosion, gameplay::weapons::WeaponCategory::Grenade,
                pos, false, false, 0, attackerId
            });
            if (SimActor* atk = FindActor(attackerId)) {
                if (!atk->isBot) {
                    atk->credits += 120;
                    EmitActorPickupNotice(*atk, WorldPickupKind::Overdrive, "DESTROYED HOSTILE GADGET (+$120)", 1.5f);
                }
            }
            m_gadgets.erase(it);
        }
        return;
    }
}

void LocalMatchSession::StepDeployableGadgets(float fixedDt) {
    if (m_gadgets.empty()) return;

    const uint32_t losMask =
        (1u << engine::physics::Layers::StaticWorld) |
        (1u << engine::physics::Layers::DynamicProp);

    for (auto it = m_gadgets.begin(); it != m_gadgets.end();) {
        auto& g = *it;
        g.remainingSec -= fixedDt;
        if (g.hp <= 0.0f || g.remainingSec <= 0.0f) {
            if (!g.bodyId.IsInvalid()) {
                m_physics.DestroyBody(g.bodyId);
            }
            it = m_gadgets.erase(it);
            continue;
        }

        if (g.armTimer > 0.0f) g.armTimer = std::max(0.0f, g.armTimer - fixedDt);
        if (g.empDisabledSec > 0.0f) g.empDisabledSec = std::max(0.0f, g.empDisabledSec - fixedDt);
        if (g.firingFlashTimer > 0.0f) g.firingFlashTimer = std::max(0.0f, g.firingFlashTimer - fixedDt);
        if (g.fireCooldown > 0.0f) g.fireCooldown = std::max(0.0f, g.fireCooldown - fixedDt);

        if (g.armTimer > 0.0f || g.empDisabledSec > 0.0f) {
            ++it;
            continue;
        }

        if (g.kind == GadgetKind::SentryTurret) {
            const glm::vec3 headPos = g.position + glm::vec3(0.0f, 0.92f, 0.0f);
            const SimActor* bestTarget = nullptr;
            float bestDist = 24.0f;
            glm::vec3 bestAimPos{0.0f};

            for (const auto& candidate : m_actors) {
                if (!candidate->combat.alive || candidate->combat.downed || candidate->cloakTimer > 0.0f) continue;
                if ((candidate->perkMask & PerkBits::kColdBlooded) != 0) continue;
                if (candidate->actorId == g.ownerActorId) continue;
                if (m_mode.teamBased && candidate->teamId == g.ownerTeam && g.ownerTeam < 2) continue;

                const glm::vec3 tgtCenter = candidate->controller.Position() + glm::vec3(0.0f, 1.05f, 0.0f);
                const float dist = glm::length(tgtCenter - headPos);
                if (dist < 0.7f || dist > bestDist) continue;
                if (LineBlockedBySmoke(headPos, tgtCenter)) continue;

                const glm::vec3 dir = (tgtCenter - headPos) / dist;
                const glm::vec3 probeStart = headPos + dir * 0.65f;
                const float probeLen = std::max(0.1f, dist - 0.85f);
                const auto blockHit = m_physics.Raycast(probeStart, dir, probeLen, losMask);
                if (blockHit.hit) continue;

                bestDist = dist;
                bestTarget = candidate.get();
                bestAimPos = tgtCenter;
            }

            if (bestTarget) {
                const glm::vec3 dir = glm::normalize(bestAimPos - headPos);
                const float desiredYawDeg = glm::degrees(std::atan2(-dir.x, -dir.z));
                const float deltaDeg = WrapAngleDeltaDeg(desiredYawDeg, g.yawDeg);
                const float maxStepDeg = 220.0f * fixedDt;
                g.yawDeg += std::clamp(deltaDeg, -maxStepDeg, maxStepDeg);

                if (std::abs(deltaDeg) <= 18.0f && g.fireCooldown <= 0.0f) {
                    g.fireCooldown = 0.26f;
                    g.firingFlashTimer = 0.14f;

                    const glm::vec3 muzzlePos = headPos + dir * 0.62f;
                    const bool ownerIsLocal = IsLocalActorId(g.ownerActorId);
                    m_vfxEvents.push_back(GameplayVfxEvent{
                        GameplayVfxType::MuzzleFlash, muzzlePos, dir, ownerIsLocal,
                        false, false, false, 0.9f, 0, dir, gameplay::weapons::WeaponCategory::SMG, 0, g.ownerActorId
                    });
                    m_vfxEvents.push_back(GameplayVfxEvent{
                        GameplayVfxType::BulletTracer, muzzlePos, bestAimPos, ownerIsLocal,
                        false, false, false, 125.0f, 0, dir, gameplay::weapons::WeaponCategory::SMG, 0, g.ownerActorId
                    });
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::Shot, gameplay::weapons::WeaponCategory::SMG,
                        muzzlePos, ownerIsLocal, false, 0, g.ownerActorId
                    });

                    ActiveBullet b;
                    b.id = m_nextBulletId++;
                    b.ownerActorId = g.ownerActorId;
                    b.ownerTeam = g.ownerTeam;
                    b.ownerName = g.ownerName;
                    b.weaponName = "Sentry Turret";
                    b.category = gameplay::weapons::WeaponCategory::SMG;
                    b.origin = muzzlePos;
                    b.position = muzzlePos;
                    b.velocity = dir * 135.0f;
                    b.maxRangeMeters = 28.0f;
                    b.remainingLifeSec = 0.35f;
                    b.baseDamage = 13.0f;
                    b.minDamage = 9.0f;
                    b.damageFalloffStartMeters = 14.0f;
                    b.damageFalloffEndMeters = 26.0f;
                    b.headshotMultiplier = 1.2f;
                    b.killReward = 200u;
                    b.isLocal = ownerIsLocal;
                    m_bullets.push_back(std::move(b));
                }
            }
        } else if (g.kind == GadgetKind::TrophyPod) {
            const glm::vec3 podPos = g.position + glm::vec3(0.0f, 0.35f, 0.0f);
            for (auto pIt = m_projectiles.begin(); pIt != m_projectiles.end();) {
                const bool sameTeam = (pIt->ownerActorId == g.ownerActorId) ||
                    (m_mode.teamBased && pIt->ownerTeam == g.ownerTeam && g.ownerTeam < 2);
                if (!sameTeam && glm::length(pIt->position - podPos) <= 6.5f) {
                    const glm::vec3 zapPos = pIt->position;
                    g.firingFlashTimer = 0.28f;
                    m_vfxEvents.push_back(GameplayVfxEvent{
                        GameplayVfxType::ImpactSpark, zapPos, glm::vec3(0.0f, 1.0f, 0.0f),
                        true, false, true, false, 2.2f
                    });
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::Ricochet, gameplay::weapons::WeaponCategory::Grenade,
                        zapPos, false, false, 1, g.ownerActorId
                    });
                    if (SimActor* owner = FindActor(g.ownerActorId)) {
                        if (!owner->isBot) {
                            owner->credits += 75;
                            EmitActorPickupNotice(*owner, WorldPickupKind::Overdrive, "TROPHY POD INTERCEPTED ORDNANCE (+$75)", 1.5f);
                        }
                    }
                    pIt = m_projectiles.erase(pIt);
                } else {
                    ++pIt;
                }
            }

            g.auraAccum += fixedDt;
            if (g.auraAccum >= 1.0f) {
                g.auraAccum -= 1.0f;
                for (auto& ally : m_actors) {
                    if (!ally->combat.alive || ally->combat.downed) continue;
                    const bool isAlly = (ally->actorId == g.ownerActorId) ||
                        (m_mode.teamBased && ally->teamId == g.ownerTeam && g.ownerTeam < 2);
                    if (!isAlly) continue;
                    if (glm::length(ally->controller.Position() - g.position) <= 4.5f) {
                        if (ally->combat.armor < ally->combat.maxArmor) {
                            ally->combat.armor = std::min(ally->combat.maxArmor, ally->combat.armor + 3.5f);
                        }
                    }
                }
            }
        } else if (g.kind == GadgetKind::ClaymoreMine) {
            const float facingYawRad = glm::radians(g.yawDeg);
            const glm::quat rotQ = glm::angleAxis(facingYawRad, glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 clayFwd = glm::normalize(glm::vec3(rotQ * glm::vec3(0.0f, 0.0f, -1.0f)));
            bool triggered = false;
            for (const auto& candidate : m_actors) {
                if (!candidate->combat.alive || candidate->combat.downed) continue;
                if (candidate->actorId == g.ownerActorId) continue;
                if (m_mode.teamBased && candidate->teamId == g.ownerTeam && g.ownerTeam < 2) continue;
                const glm::vec3 delta = candidate->controller.Position() - g.position;
                const float planarDist = glm::length(glm::vec2(delta.x, delta.z));
                if (planarDist > 3.3f || std::abs(delta.y) > 1.8f) continue;
                const glm::vec3 dir = (planarDist > 0.05f)
                    ? glm::normalize(glm::vec3(delta.x, 0.0f, delta.z))
                    : clayFwd;
                if (glm::dot(dir, clayFwd) >= 0.15f) {
                    triggered = true;
                    break;
                }
            }
            if (triggered) {
                const glm::vec3 blastPos = g.position + glm::vec3(0.0f, 0.35f, 0.0f);
                SimActor* ownerPtr = FindActor(g.ownerActorId);
                const float dmgMult = ownerPtr ? std::max(0.5f, ownerPtr->operatorGadgetDamageMult) : 1.0f;
                const std::string ownerName = ownerPtr ? ownerPtr->combat.displayName : "Claymore Mine";
                if (!g.bodyId.IsInvalid()) {
                    m_physics.DestroyBody(g.bodyId);
                    g.bodyId = JPH::BodyID();
                }
                it = m_gadgets.erase(it);
                ApplyRadialBlast(
                    blastPos, 1.4f, 4.4f, 145.0f * dmgMult,
                    g.ownerActorId, g.ownerTeam, ownerName, "Claymore Mine");
                continue;
            }
        } else if (g.kind == GadgetKind::MotionSensor) {
            if (g.fireCooldown > 0.0f) {
                g.fireCooldown = std::max(0.0f, g.fireCooldown - fixedDt);
            }
            if (g.fireCooldown <= 0.0f) {
                g.fireCooldown = 1.6f;
                g.firingFlashTimer = 0.35f;
                for (auto& candidate : m_actors) {
                    if (!candidate->combat.alive || candidate->combat.downed || candidate->cloakTimer > 0.0f) continue;
                    if ((candidate->perkMask & PerkBits::kColdBlooded) != 0) continue;
                    if (candidate->actorId == g.ownerActorId) continue;
                    if (m_mode.teamBased && candidate->teamId == g.ownerTeam && g.ownerTeam < 2) continue;
                    const glm::vec3 delta = candidate->controller.Position() - g.position;
                    const float dist = glm::length(glm::vec2(delta.x, delta.z));
                    if (dist > 14.5f || std::abs(delta.y) > 4.0f) continue;
                    // Ronin SilentMovement avoids sensor when crouching/slow beyond 4.5m
                    if (candidate->operatorSilentMovement && candidate->controller.PlanarSpeed() < 3.6f && dist > 4.5f) {
                        continue;
                    }
                    candidate->sensorRevealTimer = 2.0f;
                }
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::ImpactSpark, g.position + glm::vec3(0.0f, 0.35f, 0.0f),
                    glm::vec3(0.0f, 1.0f, 0.0f), true, false, false, false, 1.4f
                });
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::UavSweep, gameplay::weapons::WeaponCategory::AssaultRifle,
                    g.position, false, false, 0, g.ownerActorId
                });
            }
        } else if (g.kind == GadgetKind::JammerPod) {
            g.auraAccum += fixedDt;
            for (auto& other : m_gadgets) {
                if (other.id == g.id) continue;
                const bool sameSide = (other.ownerActorId == g.ownerActorId) ||
                    (m_mode.teamBased && other.ownerTeam == g.ownerTeam && g.ownerTeam < 2);
                if (!sameSide && glm::length(other.position - g.position) <= 11.0f) {
                    other.empDisabledSec = std::max(other.empDisabledSec, 0.5f);
                }
            }
            for (auto& enemy : m_actors) {
                if (!enemy->combat.alive) continue;
                if (enemy->actorId == g.ownerActorId) continue;
                if (m_mode.teamBased && enemy->teamId == g.ownerTeam && g.ownerTeam < 2) continue;
                if (glm::length(enemy->controller.Position() - g.position) <= 10.5f) {
                    const bool flak = (enemy->perkMask & PerkBits::kFlakJacket) != 0;
                    enemy->empDisruptedTimer = std::max(enemy->empDisruptedTimer, flak ? 0.25f : 0.45f);
                    enemy->uavPersonalRemainingSec = 0.0f;
                }
            }
            if (g.auraAccum >= 2.8f) {
                g.auraAccum = 0.0f;
                g.firingFlashTimer = 0.3f;
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::JammerHum, gameplay::weapons::WeaponCategory::AssaultRifle,
                    g.position, false, false, 0, g.ownerActorId
                });
            }
        } else if (g.kind == GadgetKind::TraumaStation) {
            g.auraAccum += fixedDt;
            if (g.auraAccum >= 0.5f) {
                g.auraAccum -= 0.5f;
                g.firingFlashTimer = 0.2f;
                for (auto& ally : m_actors) {
                    if (!ally->combat.alive) continue;
                    const bool isAlly = (ally->actorId == g.ownerActorId) ||
                        (m_mode.teamBased && ally->teamId == g.ownerTeam && g.ownerTeam < 2);
                    if (!isAlly || glm::length(ally->controller.Position() - g.position) > 4.2f) continue;
                    if (ally->combat.downed) {
                        ally->combat.reviveProgress = std::min(1.0f, ally->combat.reviveProgress + 0.16f);
                        ally->combat.bleedOutRemainingSec = std::min(18.0f, ally->combat.bleedOutRemainingSec + 0.65f);
                    } else if (ally->combat.health < ally->combat.maxHealth) {
                        ally->combat.health = std::min(ally->combat.maxHealth, ally->combat.health + 7.5f);
                    }
                }
            }
        } else if (g.kind == GadgetKind::ShockTrap) {
            if (g.fireCooldown <= 0.0f) {
                SimActor* shockedTarget = nullptr;
                for (auto& candidate : m_actors) {
                    if (!candidate->combat.alive || candidate->combat.downed) continue;
                    if ((candidate->perkMask & PerkBits::kColdBlooded) != 0) continue;
                    if (candidate->actorId == g.ownerActorId) continue;
                    if (m_mode.teamBased && candidate->teamId == g.ownerTeam && g.ownerTeam < 2) continue;
                    if (glm::length(candidate->controller.Position() - g.position) <= 2.6f) {
                        shockedTarget = candidate.get();
                        break;
                    }
                }
                if (shockedTarget) {
                    g.fireCooldown = 1.8f;
                    g.firingFlashTimer = 0.45f;
                    g.hp -= g.maxHp * 0.34f; // Up to 3 arc discharges before trap burns out
                    const bool flak = (shockedTarget->perkMask & PerkBits::kFlakJacket) != 0;
                    shockedTarget->corrosiveSlowTimer = std::max(shockedTarget->corrosiveSlowTimer, flak ? 1.4f : 2.6f);
                    shockedTarget->empDisruptedTimer = std::max(shockedTarget->empDisruptedTimer, flak ? 1.5f : 2.8f);
                    shockedTarget->tacticalBattery = 0.0f;
                    shockedTarget->tacticalBatteryLocked = true;
                    SimActor* ownerPtr = FindActor(g.ownerActorId);
                    const auto outcome = m_combat.ApplyDamage(
                        shockedTarget->combat, g.ownerActorId, g.ownerTeam,
                        ownerPtr ? ownerPtr->combat.displayName : "Shock Trap",
                        "Arc Shock Trap", 28.0f * (flak ? 0.60f : 1.0f),
                        gameplay::combat::HitZone::Torso, g.position, m_friendlyFire, IsReviveEnabled(), 12.0f);
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::EmpPulse, gameplay::weapons::WeaponCategory::Grenade,
                        g.position, false, false, 0, g.ownerActorId
                    });
                    m_vfxEvents.push_back(GameplayVfxEvent{
                        GameplayVfxType::FlashBurst, g.position + glm::vec3(0.0f, 0.35f, 0.0f),
                        g.position, false, false, false, false, 2.2f
                    });
                    if (outcome.killed) {
                        HandleActorDeath(ownerPtr, *shockedTarget, 220u, true);
                    }
                }
            }
        }

        ++it;
    }
}

} // namespace gameplay::game_modes
