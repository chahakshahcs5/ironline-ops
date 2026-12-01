#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "local_match/LocalMatchTags.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::game_modes {

using detail::ExtractStaticSurfaceType;
using detail::TryExtractGadgetId;
using detail::TryExtractPropId;
using detail::TryExtractRangeTarget;

void LocalMatchSession::ResolveWeaponShot(
    SimActor& shooter,
    const gameplay::weapons::WeaponStepResult& shotRes,
    float fixedDt) {
    uint32_t rewindTicks = 0;
    if (m_lagRewindEnabled && !shooter.isBot && shooter.clientRttMs > 0) {
        const float tickMs = 1000.0f / static_cast<float>(std::max(1u, m_serverTickRateHz));
        const float clampedHalfRttMs = std::min(m_maxLagRewindMs, static_cast<float>(shooter.clientRttMs) * 0.5f);
        rewindTicks = static_cast<uint32_t>(std::round(clampedHalfRttMs / tickMs));
    }

    const bool shooterIsLocal = IsLocalActorId(shooter.actorId);
    if (shooter.weapon.Def().ballistics == gameplay::weapons::BallisticsType::Projectile) {
        const auto wCat = shooter.weapon.Def().category;
        const bool isBolt = (shooter.weapon.Def().id == "sniper_crossbow");
        for (const auto& ray : shotRes.rays) {
            const glm::vec3 nDir = glm::normalize(ray.direction);
            if (!isBolt && wCat == gameplay::weapons::WeaponCategory::Launcher) {
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::MuzzleFlash, ray.origin + nDir * 0.45f, nDir,
                    shooterIsLocal, false, false, false, 1.5f, 0, nDir, wCat, 0, shooter.actorId
                });
            } else if (isBolt) {
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::BulletTracer, ray.origin + nDir * 0.45f, ray.origin + nDir * 14.0f,
                    shooterIsLocal, false, false, true, shooter.weapon.Def().projectileSpeedMps, 0, nDir, wCat, 0, shooter.actorId
                });
            }
            ExplosiveProjectile proj;
            proj.ownerActorId = shooter.actorId;
            proj.ownerTeam = shooter.teamId;
            proj.ownerName = shooter.combat.displayName;
            proj.weaponName = shooter.weapon.Def().displayName;
            proj.weaponId = shooter.weapon.Def().id;
            proj.throwableKind = ThrowableKind::Frag;
            proj.explodeOnImpact = !isBolt;
            proj.isCrossbowBolt = isBolt;
            proj.isRocket = !isBolt;
            proj.fuseRemainingSec = isBolt ? 6.5f : 3.5f;
            proj.position = ray.origin + nDir * 0.5f;
            proj.velocity = nDir * shooter.weapon.Def().projectileSpeedMps;
            proj.forward = nDir;
            proj.maxDamage = shooter.weapon.Def().baseDamage;
            proj.headshotMultiplier = shooter.weapon.Def().headshotMultiplier *
                (shooter.isBot ? 1.0f : std::max(0.1f, shooter.operatorHeadshotMult));
            proj.armorPenetration = shooter.weapon.Def().armorPenetration;
            proj.innerRadius = isBolt ? 0.0f : shooter.weapon.Def().damageFalloffStartMeters;
            proj.outerRadius = isBolt ? 0.0f : shooter.weapon.Def().damageFalloffEndMeters;
            m_projectiles.push_back(std::move(proj));
        }
        return;
    }

    if (rewindTicks > 0) {
        ApplyLagRewind(rewindTicks, shooter.actorId);
    }

    const uint32_t hitMask =
        (1u << engine::physics::Layers::StaticWorld) |
        (1u << engine::physics::Layers::DynamicProp) |
        (1u << engine::physics::Layers::PlayerHitbox);

    const float bulletSpeedMps = [&]() {
        if (shooter.weapon.Def().id == "sniper_crossbow") return 88.0f;
        switch (shooter.weapon.Def().category) {
        case gameplay::weapons::WeaponCategory::SniperRifle: return 175.0f;
        case gameplay::weapons::WeaponCategory::AssaultRifle:
        case gameplay::weapons::WeaponCategory::LMG: return 118.0f;
        case gameplay::weapons::WeaponCategory::SMG:
        case gameplay::weapons::WeaponCategory::Pistol: return 88.0f;
        case gameplay::weapons::WeaponCategory::Shotgun: return 78.0f;
        default: return 100.0f;
        }
    }();

    bool flashSpawned = false;
    bool casingSpawned = false;
    const auto wCat = shooter.weapon.Def().category;
    for (const auto& ray : shotRes.rays) {
        const bool isMelee = (wCat == gameplay::weapons::WeaponCategory::Melee);
        const glm::vec3 muzzleOrigin = ray.origin + ray.direction * 0.45f;
        if (!isMelee) {
            if (!flashSpawned) {
                flashSpawned = true;
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::MuzzleFlash, muzzleOrigin, ray.direction, shooterIsLocal,
                    false, false, shooter.weapon.Def().silenced, 1.0f, 0, ray.direction, wCat, 0, shooter.actorId
                });
            }
            if (!casingSpawned && wCat != gameplay::weapons::WeaponCategory::Grenade) {
                casingSpawned = true;
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::ShellCasing, muzzleOrigin, ray.direction, shooterIsLocal,
                    false, false, false, 1.0f, 0, ray.direction, wCat, 0, shooter.actorId
                });
                if (!shooter.isBot) {
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::ShellClink, wCat, muzzleOrigin, shooterIsLocal, false, 0, shooter.actorId
                    });
                }
            }

            ActiveBullet bullet;
            bullet.id = m_nextBulletId++;
            bullet.ownerActorId = shooter.actorId;
            bullet.ownerTeam = shooter.teamId;
            bullet.ownerName = shooter.combat.displayName;
            bullet.weaponId = shooter.weapon.Def().id;
            bullet.weaponName = shooter.weapon.Def().displayName;
            bullet.category = wCat;
            bullet.origin = ray.origin;
            bullet.position = muzzleOrigin;
            const glm::vec3 nDir = glm::normalize(ray.direction);
            bullet.velocity = nDir * bulletSpeedMps;
            bullet.maxRangeMeters = shooter.weapon.Def().maxRangeMeters;
            bullet.remainingLifeSec = std::clamp(bullet.maxRangeMeters / bulletSpeedMps + 0.15f, 0.35f, 2.0f);
            bullet.baseDamage = shooter.weapon.Def().baseDamage;
            bullet.minDamage = shooter.weapon.Def().baseDamage * shooter.weapon.Def().minDamageRatio;
            bullet.damageFalloffStartMeters = shooter.weapon.Def().damageFalloffStartMeters;
            bullet.damageFalloffEndMeters = shooter.weapon.Def().damageFalloffEndMeters;
            bullet.headshotMultiplier = shooter.weapon.Def().headshotMultiplier *
                (shooter.isBot ? 1.0f : std::max(0.1f, shooter.operatorHeadshotMult));
            bullet.killReward = static_cast<uint32_t>(shooter.weapon.Def().killReward *
                (shooter.isBot ? 1.0f : std::max(0.1f, shooter.operatorCreditMult)));
            bullet.rollRad = static_cast<float>((m_nextBulletId * 53u) % 360u) * 0.0174533f;
            bullet.isLocal = shooterIsLocal;
            bullet.silenced = shooter.weapon.Def().silenced;
            bullet.ammoKind = shooter.weapon.Def().ammoKind;
            bullet.armorPenetration = shooter.weapon.Def().armorPenetration;

            const float maxPreviewLen = std::min(42.0f, bullet.maxRangeMeters);
            const auto preTrace = m_physics.Raycast(muzzleOrigin, nDir, maxPreviewLen, hitMask);
            const float clampedTracerLen = preTrace.hit ? std::max(0.25f, preTrace.distance) : maxPreviewLen;

            m_vfxEvents.push_back(GameplayVfxEvent{
                GameplayVfxType::BulletTracer,
                muzzleOrigin,
                muzzleOrigin + nDir * clampedTracerLen,
                shooterIsLocal,
                false,
                false,
                bullet.silenced,
                bulletSpeedMps,
                0,
                nDir,
                wCat,
                bullet.ammoKind,
                shooter.actorId
            });
            if (rewindTicks > 0) {
                const bool consumed = StepSingleBullet(bullet, fixedDt);
                if (!consumed) {
                    bullet.steppedInitialTick = true;
                    m_bullets.push_back(std::move(bullet));
                }
            } else {
                m_bullets.push_back(std::move(bullet));
            }
            continue;
        }

        // Melee strikes resolve immediately at short reach with kinetic slash arc VFX
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::BulletTracer, muzzleOrigin, muzzleOrigin + ray.direction * 1.4f,
            shooterIsLocal, false, false, false, 1.0f, 0, ray.direction, wCat, 0, shooter.actorId
        });
        const glm::vec3 curOrigin = ray.origin;
        const glm::vec3 curDir = glm::normalize(ray.direction);
        const auto hit = m_physics.Raycast(curOrigin, curDir, shooter.weapon.Def().maxRangeMeters, hitMask);
        if (!hit.hit) continue;
        gameplay::combat::HitboxRef hbRef;
        if (!m_combat.LookupHitbox(hit.userData, hbRef)) {
            uint8_t hitSurf = ExtractStaticSurfaceType(hit.userData);
            uint32_t propId = 0;
            uint32_t rangeTargetId = 0;
            bool rangeHead = false;
            if (TryExtractPropId(hit.userData, propId)) {
                for (const auto& prop : m_destructibles) {
                    if (prop.id == propId) {
                        hitSurf = (prop.kind == DestructiblePropState::Kind::SupplyCrate) ? 2 : 1;
                        break;
                    }
                }
                const float breacherMult = (shooter.weapon.Def().id == "shotgun_breacher" ||
                    shooter.weapon.Def().id == "sniper_50bmg" ||
                    wCat == gameplay::weapons::WeaponCategory::Launcher) ? 2.8f : 1.0f;
                DamageDestructible(propId, shooter.weapon.Def().baseDamage * breacherMult, shooter.actorId, shooter.teamId, shooter.combat.displayName);
            } else if (TryExtractRangeTarget(hit.userData, rangeTargetId, rangeHead)) {
                hitSurf = 1;
                const float mult = rangeHead ? shooter.weapon.Def().headshotMultiplier : 1.0f;
                DamageRangeTarget(
                    rangeTargetId,
                    rangeHead,
                    shooter.weapon.Def().baseDamage * mult,
                    hit.point,
                    hit.distance,
                    shooter.actorId,
                    wCat);
            }
            m_vfxEvents.push_back(GameplayVfxEvent{
                GameplayVfxType::ImpactSpark, hit.point, hit.normal, shooterIsLocal, false, false, false, 0.90f, hitSurf, curDir, wCat, 0, shooter.actorId
            });
            m_audioEvents.push_back(GameplayAudioEvent{
                (hitSurf == 1) ? GameplayAudioEventType::ImpactMetal : GameplayAudioEventType::ImpactConcrete,
                wCat, hit.point, shooterIsLocal, false, hitSurf, shooter.actorId
            });
            continue;
        }
        if (hbRef.actorId == shooter.actorId) continue;
        if (wCat == gameplay::weapons::WeaponCategory::Melee) continue;
        for (auto& target : m_actors) {
            if (target->actorId != hbRef.actorId) continue;
            const float instDmg = (m_mode.id == "one_in_chamber") ? 250.0f : shooter.weapon.Def().baseDamage;
            const auto outcome = m_combat.ApplyDamage(
                target->combat, shooter.actorId, shooter.teamId, shooter.combat.displayName,
                shooter.weapon.Def().displayName, instDmg, hbRef.zone, shooter.controller.Position(),
                m_friendlyFire, IsReviveEnabled(), 12.0f);
            m_vfxEvents.push_back(GameplayVfxEvent{
                GameplayVfxType::BloodMist, hit.point, hit.normal, shooterIsLocal,
                hbRef.zone == gameplay::combat::HitZone::Head, false, false, 1.0f, 4, curDir, wCat, 0, shooter.actorId
            });
            if (outcome.applied && !shooter.isBot) {
                const float dmgDealt = outcome.finalHealthDamage + outcome.finalArmorDamage;
                if (shooterIsLocal) {
                    ++m_localTelemetry.hits;
                    RecordLocalWeaponDamage(shooter.weapon.Def().id, dmgDealt);
                }
                EmitActorHitFeedback(
                    shooter.actorId,
                    hit.point, dmgDealt, hit.distance,
                    hbRef.zone == gameplay::combat::HitZone::Head,
                    outcome.armorBroken, outcome.killed, wCat);
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::Hitmarker, wCat, hit.point, shooterIsLocal, false, 0, shooter.actorId
                });
            }
            if (outcome.killed) {
                if (shooterIsLocal) {
                    ++m_localTelemetry.kills;
                    const bool headKill = (hbRef.zone == gameplay::combat::HitZone::Head);
                    if (headKill) ++m_localTelemetry.headshots;
                    RecordLocalWeaponKill(shooter.weapon.Def().id, headKill);
                }
                HandleActorDeath(&shooter, *target, shooter.weapon.Def().killReward, true);
            }
            break;
        }
    }

    if (rewindTicks > 0) {
        RestoreLatestHitboxes();
    }
}

bool LocalMatchSession::StepSingleBullet(ActiveBullet& b, float fixedDt) {
    const uint32_t hitMask =
        (1u << engine::physics::Layers::StaticWorld) |
        (1u << engine::physics::Layers::DynamicProp) |
        (1u << engine::physics::Layers::PlayerHitbox);
    const uint32_t coverMask =
        (1u << engine::physics::Layers::StaticWorld) |
        (1u << engine::physics::Layers::DynamicProp);

    b.remainingLifeSec -= fixedDt;
    if (b.remainingLifeSec <= 0.0f || b.distanceTraveled >= b.maxRangeMeters) {
        return true;
    }

    b.velocity.y -= 3.8f * fixedDt;
    b.rollRad += 28.0f * fixedDt;
    const glm::vec3 stepVec = b.velocity * fixedDt;
    const float stepLen = glm::length(stepVec);
    if (stepLen <= 1e-4f) {
        return true;
    }
    const glm::vec3 curDir = stepVec / stepLen;

    if (!b.whizzedLocal) {
        for (const auto& candidate : m_actors) {
            if (candidate->isBot || !candidate->combat.alive || candidate->actorId == b.ownerActorId) continue;
            const glm::vec3 lpEye = candidate->controller.Position() + glm::vec3(0.0f, candidate->controller.CurrentEyeHeight(), 0.0f);
            const float tProj = std::clamp(glm::dot(lpEye - b.position, curDir) / stepLen, 0.0f, 1.0f);
            const glm::vec3 closestPt = b.position + curDir * (tProj * stepLen);
            if (glm::length(lpEye - closestPt) < 2.6f) {
                b.whizzedLocal = true;
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::BulletWhiz, b.category, closestPt,
                    IsLocalActorId(candidate->actorId), b.silenced, 0, candidate->actorId
                });
                break;
            }
        }
    }

    const float basePenThickness =
        (b.category == gameplay::weapons::WeaponCategory::SniperRifle ||
         b.category == gameplay::weapons::WeaponCategory::LMG)
        ? 0.52f
        : ((b.category == gameplay::weapons::WeaponCategory::AssaultRifle) ? 0.42f : 0.22f);

    const auto hit = m_physics.Raycast(b.position, curDir, stepLen, hitMask);
    if (!hit.hit) {
        b.position += stepVec;
        b.distanceTraveled += stepLen;
        return false;
    }

    const float hitTotalDist = b.distanceTraveled + hit.distance;
    auto computeDmg = [&](float partMult) {
        float d = b.baseDamage;
        if (hitTotalDist > b.damageFalloffStartMeters && b.damageFalloffEndMeters > b.damageFalloffStartMeters) {
            const float t = std::clamp(
                (hitTotalDist - b.damageFalloffStartMeters) / (b.damageFalloffEndMeters - b.damageFalloffStartMeters),
                0.0f, 1.0f);
            d = b.baseDamage + (b.minDamage - b.baseDamage) * t;
        }
        return d * partMult * b.damageMult;
    };

    gameplay::combat::HitboxRef hbRef;
    if (!m_combat.LookupHitbox(hit.userData, hbRef)) {
        uint8_t hitSurf = ExtractStaticSurfaceType(hit.userData);
        uint32_t propId = 0;
        uint32_t gadgetId = 0;
        uint32_t rangeTargetId = 0;
        bool rangeHead = false;
        bool hitRangeTarget = false;
        if (TryExtractRangeTarget(hit.userData, rangeTargetId, rangeHead)) {
            hitSurf = 1;
            hitRangeTarget = true;
            const float partMult = rangeHead ? b.headshotMultiplier : 1.0f;
            DamageRangeTarget(
                rangeTargetId, rangeHead, computeDmg(partMult),
                hit.point, hitTotalDist, b.ownerActorId, b.category);
        } else if (TryExtractPropId(hit.userData, propId)) {
            for (const auto& prop : m_destructibles) {
                if (prop.id == propId) {
                    hitSurf = (prop.kind == DestructiblePropState::Kind::SupplyCrate) ? 2 : 1;
                    break;
                }
            }
            DamageDestructible(propId, computeDmg(1.0f), b.ownerActorId, b.ownerTeam, b.ownerName);
        } else if (TryExtractGadgetId(hit.userData, gadgetId)) {
            if (hitTotalDist < 1.25f) {
                for (const auto& g : m_gadgets) {
                    if (g.id == gadgetId && g.ownerActorId == b.ownerActorId) {
                        b.position = hit.point + curDir * 0.04f;
                        b.distanceTraveled += hit.distance + 0.04f;
                        return false;
                    }
                }
            }
            hitSurf = 1;
            DamageDeployableGadget(gadgetId, computeDmg(1.0f), b.ownerActorId, b.ownerTeam, b.ownerName);
        }

        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::ImpactSpark, hit.point, hit.normal, b.isLocal, false, false, false, 1.0f, hitSurf, curDir, b.category, b.ammoKind, b.ownerActorId
        });
        m_audioEvents.push_back(GameplayAudioEvent{
            (hitSurf == 1) ? GameplayAudioEventType::ImpactMetal : GameplayAudioEventType::ImpactConcrete,
            b.category, hit.point, b.isLocal, false, hitSurf, b.ownerActorId
        });
        if (hitRangeTarget) {
            return true;
        }

        // Material-aware ricochet incidence & wall penetration thickness multipliers.
        float surfPenScale = 0.85f;
        float ricochetIncidenceMax = 0.24f;
        if (hitSurf == 1) { // Metal / steel
            surfPenScale = 0.45f;
            ricochetIncidenceMax = 0.42f;
        } else if (hitSurf == 2) { // Wood / soft crate
            surfPenScale = 1.90f;
            ricochetIncidenceMax = 0.14f;
        } else if (hitSurf == 3) { // Sand / earth
            surfPenScale = 1.15f;
            ricochetIncidenceMax = 0.16f;
        }
        const float ammoPenMult = (b.ammoKind == 1) ? 1.48f : ((b.ammoKind == 2) ? 0.72f : 1.0f);
        const float maxPenThickness = basePenThickness * surfPenScale * ammoPenMult;

        const float incidence = std::abs(glm::dot(curDir, hit.normal));
        if (!b.ricocheted && incidence < ricochetIncidenceMax && incidence > 0.01f) {
            b.ricocheted = true;
            const glm::vec3 refl = glm::normalize(glm::reflect(curDir, hit.normal));
            m_vfxEvents.push_back(GameplayVfxEvent{
                GameplayVfxType::Ricochet, hit.point + hit.normal * 0.03f, refl, b.isLocal, false, false, false, 1.0f, hitSurf, curDir, b.category, b.ammoKind, b.ownerActorId
            });
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Ricochet, b.category, hit.point, b.isLocal, false, hitSurf, b.ownerActorId
            });
            b.position = hit.point + hit.normal * 0.04f;
            b.velocity = refl * (glm::length(b.velocity) * 0.72f);
            b.damageMult *= (hitSurf == 1) ? 0.68f : 0.56f;
            b.distanceTraveled += hit.distance;
            return false;
        }

        if (b.penetrations == 0 && !hit.bodyId.IsInvalid() && maxPenThickness > 0.04f) {
            const float probeDist = maxPenThickness + 0.03f;
            const glm::vec3 backOrigin = hit.point + curDir * probeDist;
            const auto exitHit = m_physics.Raycast(backOrigin, -curDir, maxPenThickness, coverMask);
            if (exitHit.hit && exitHit.distance > 0.01f) {
                const float thickness = probeDist - exitHit.distance;
                if (thickness > 0.02f && thickness <= maxPenThickness) {
                    ++b.penetrations;
                    m_vfxEvents.push_back(GameplayVfxEvent{
                        GameplayVfxType::ImpactSpark, exitHit.point, exitHit.normal, b.isLocal, false, false, false, 0.85f, hitSurf, curDir, b.category, b.ammoKind, b.ownerActorId
                    });
                    m_audioEvents.push_back(GameplayAudioEvent{
                        (hitSurf == 1) ? GameplayAudioEventType::ImpactMetal : GameplayAudioEventType::ImpactConcrete,
                        b.category, exitHit.point, b.isLocal, false, hitSurf, b.ownerActorId
                    });
                    b.position = exitHit.point + curDir * 0.04f;
                    b.velocity *= (b.ammoKind == 1) ? 0.86f : 0.78f;
                    b.damageMult *= (b.ammoKind == 1) ? 0.76f : 0.58f;
                    b.distanceTraveled += hit.distance + thickness;
                    return false;
                }
            }
        }
        return true;
    }

    if (hbRef.actorId == b.ownerActorId) {
        b.position = hit.point + curDir * 0.06f;
        b.distanceTraveled += hit.distance + 0.06f;
        return false;
    }

    const bool hitHead = (hbRef.zone == gameplay::combat::HitZone::Head);
    const float rawDamage = computeDmg(hitHead ? b.headshotMultiplier : 1.0f);
    ApplyProjectileActorHit(
        hbRef.actorId, hbRef.zone, rawDamage, hitTotalDist,
        hit.point, hit.normal, curDir, b.origin,
        b.ownerActorId, b.ownerTeam, b.ownerName,
        b.weaponId, b.weaponName, b.category,
        b.ammoKind, b.armorPenetration, b.killReward);
    return true;
}

void LocalMatchSession::ApplyProjectileActorHit(
    uint32_t targetActorId,
    gameplay::combat::HitZone hitZone,
    float rawDamage,
    float hitTotalDist,
    const glm::vec3& hitPoint,
    const glm::vec3& hitNormal,
    const glm::vec3& curDir,
    const glm::vec3& shotOrigin,
    uint32_t ownerActorId,
    uint8_t ownerTeam,
    const std::string& ownerName,
    const std::string& weaponId,
    const std::string& weaponName,
    gameplay::weapons::WeaponCategory category,
    uint8_t ammoKind,
    float armorPenetration,
    uint32_t killReward) {
    const bool hitHead = (hitZone == gameplay::combat::HitZone::Head);
    const bool isLocalShot = IsLocalActorId(ownerActorId);
    for (auto& target : m_actors) {
        if (target->actorId != targetActorId) continue;
        float dmg = rawDamage;
        if (HasMutator(m_activeMutatorFlags, MatchMutatorFlags::HeadshotsOnly) && !hitHead) {
            dmg = 0.0f;
        } else {
            if (ammoKind == 1 && armorPenetration > 0.0f && target->combat.armor > 0.0f) {
                dmg *= (1.0f + armorPenetration * 0.65f);
            } else if (ammoKind == 2) {
                dmg += 5.0f;
            }
            if (HasMutator(m_activeMutatorFlags, MatchMutatorFlags::OneHitKill) ||
                (m_mode.id == "one_in_chamber" && dmg > 0.05f)) {
                dmg = std::max(dmg, 500.0f);
            } else if (m_settings.mutatorDamageScale != 1.0f) {
                dmg *= std::clamp(m_settings.mutatorDamageScale, 0.1f, 10.0f);
            }
        }
        bool blockedByShield = false;
        if (dmg > 0.05f && target->hasBallisticShield && target->ballisticShieldHp > 0.0f &&
            hitZone == gameplay::combat::HitZone::Torso &&
            glm::dot(target->controller.PlanarForward(), -curDir) > 0.42f) {
            const float absorbCap = dmg * ((ammoKind == 1 || armorPenetration >= 0.40f) ? 0.55f : 0.88f);
            const float blocked = std::min(target->ballisticShieldHp, absorbCap);
            target->ballisticShieldHp = std::max(0.0f, target->ballisticShieldHp - blocked);
            dmg = std::max(0.0f, dmg - blocked);
            blockedByShield = (blocked > 1.0f);
        }
        const auto outcome = (dmg > 0.05f)
            ? m_combat.ApplyDamage(
                target->combat, ownerActorId, ownerTeam, ownerName,
                weaponName, dmg, hitZone, shotOrigin,
                m_friendlyFire, IsReviveEnabled(), 12.0f)
            : gameplay::combat::DamageOutcome{};

        const bool hitArmored = blockedByShield || (outcome.finalArmorDamage > 0.5f);
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::ImpactSpark, hitPoint, hitNormal, isLocalShot, hitHead, hitArmored, false,
            blockedByShield ? 1.65f : (hitHead ? 1.35f : (ammoKind == 2 ? 1.50f : 1.05f)),
            static_cast<uint8_t>(hitArmored ? 5 : 4), curDir, category, ammoKind, ownerActorId
        });
        if (blockedByShield) {
            const glm::vec3 refl = glm::normalize(glm::reflect(curDir, hitNormal));
            m_vfxEvents.push_back(GameplayVfxEvent{
                GameplayVfxType::Ricochet, hitPoint + hitNormal * 0.04f, refl, isLocalShot, false, true, false, 1.0f, 5, curDir, category, ammoKind, ownerActorId
            });
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Ricochet, category, hitPoint, isLocalShot, false, 1, ownerActorId
            });
        } else if (!hitArmored) {
            m_vfxEvents.push_back(GameplayVfxEvent{
                GameplayVfxType::BloodMist, hitPoint, hitNormal, isLocalShot, hitHead, false, false, 1.0f, 4, curDir, category, ammoKind, ownerActorId
            });
        }
        m_audioEvents.push_back(GameplayAudioEvent{
            hitArmored ? GameplayAudioEventType::ImpactMetal : GameplayAudioEventType::ImpactFlesh,
            category, hitPoint, isLocalShot, false, 0, ownerActorId
        });

        SimActor* ownerPtr = FindActor(ownerActorId);
        if (ownerPtr && !ownerPtr->isBot && (outcome.applied || blockedByShield)) {
            const float dmgDealt = outcome.finalHealthDamage + outcome.finalArmorDamage;
            if (isLocalShot) {
                ++m_localTelemetry.hits;
                RecordLocalWeaponDamage(weaponId, dmgDealt);
            }
            EmitActorHitFeedback(
                ownerActorId, hitPoint, dmgDealt, hitTotalDist, !blockedByShield && hitHead,
                outcome.armorBroken, outcome.killed, category);
            const auto audioType = blockedByShield
                ? GameplayAudioEventType::ArmorHit
                : (outcome.armorBroken
                    ? GameplayAudioEventType::ArmorBreak
                    : (hitHead ? GameplayAudioEventType::Headshot
                        : (hitArmored ? GameplayAudioEventType::ArmorHit : GameplayAudioEventType::Hitmarker)));
            m_audioEvents.push_back(GameplayAudioEvent{
                audioType, category, hitPoint, isLocalShot, false, 0, ownerActorId
            });
        }
        if (outcome.killed) {
            if (isLocalShot) {
                ++m_localTelemetry.kills;
                const bool headKill = !blockedByShield && hitHead;
                if (headKill) ++m_localTelemetry.headshots;
                if (category == gameplay::weapons::WeaponCategory::Shotgun) ++m_localTelemetry.shotgunKills;
                RecordLocalWeaponKill(weaponId, headKill);
            }
            HandleActorDeath(ownerPtr, *target, killReward, true);
        }
        break;
    }
}

void LocalMatchSession::StepBullets(float fixedDt) {
    if (m_bullets.empty()) return;
    for (auto it = m_bullets.begin(); it != m_bullets.end();) {
        if (it->steppedInitialTick) {
            it->steppedInitialTick = false;
            ++it;
            continue;
        }
        if (StepSingleBullet(*it, fixedDt)) {
            it = m_bullets.erase(it);
        } else {
            ++it;
        }
    }
}

void LocalMatchSession::DetonateProjectile(const ExplosiveProjectile& proj) {
    const auto* tDef = m_throwableDb ? m_throwableDb->FindByKind(static_cast<uint8_t>(proj.throwableKind)) : nullptr;

    if (proj.throwableKind == ThrowableKind::Smoke) {
        const float radius = tDef ? tDef->radiusMeters : 4.4f;
        const float durSec = (tDef && tDef->durationSec > 0.1f) ? tDef->durationSec : 11.0f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::SmokeDeploy, gameplay::weapons::WeaponCategory::Grenade, proj.position, false, false
        });
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::SmokePlume, proj.position, proj.position, false, false, false, false, radius
        });
        ActiveHazardZone haz;
        haz.kind = ActiveHazardZone::Kind::Smoke;
        haz.position = proj.position;
        haz.radius = radius;
        haz.remainingSec = durSec;
        haz.ownerActorId = proj.ownerActorId;
        haz.ownerTeam = proj.ownerTeam;
        haz.ownerName = proj.ownerName;
        m_hazards.push_back(std::move(haz));
        return;
    }

    if (proj.throwableKind == ThrowableKind::Flash) {
        const float maxDist = tDef ? std::max(9.0f, tDef->radiusMeters * 2.0f) : 18.0f;
        const float maxBlind = (tDef && tDef->durationSec > 0.1f) ? std::max(2.0f, tDef->durationSec * 1.4f) : 3.8f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::Flashbang, gameplay::weapons::WeaponCategory::Grenade, proj.position, false, false
        });
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::FlashBurst, proj.position, proj.position, false, false, false, false, 4.2f
        });
        const uint32_t wallMask =
            (1u << engine::physics::Layers::StaticWorld) | (1u << engine::physics::Layers::DynamicProp);
        for (auto& target : m_actors) {
            if (!target->combat.alive) continue;
            const glm::vec3 eye = target->controller.Position() + glm::vec3(0.0f, target->controller.CurrentEyeHeight(), 0.0f);
            const glm::vec3 toFlash = proj.position - eye;
            const float dist = glm::length(toFlash);
            if (dist > maxDist || dist < 0.05f) continue;
            const auto block = m_physics.Raycast(eye, toFlash / dist, dist, wallMask);
            if (block.hit && block.distance < dist - 0.35f) continue;
            const float facing = std::max(0.15f, glm::dot(target->controller.ViewForward(), toFlash / dist));
            const float distFactor = 1.0f - (dist / maxDist);
            const float blindSec = std::clamp(maxBlind * distFactor * (0.35f + 0.65f * facing), 0.6f, maxBlind) *
                ((target->perkMask & PerkBits::kFlakJacket) ? 0.50f : 1.0f);
            target->flashBlindTimer = std::max(target->flashBlindTimer, blindSec);
        }
        return;
    }

    if (proj.throwableKind == ThrowableKind::Molotov) {
        const float radius = tDef ? tDef->radiusMeters : 3.6f;
        const float durSec = (tDef && tDef->durationSec > 0.1f) ? tDef->durationSec : 7.0f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::Incendiary, gameplay::weapons::WeaponCategory::Grenade, proj.position, false, false
        });
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::FirePool, proj.position, proj.position, false, false, false, false, radius
        });
        ActiveHazardZone haz;
        haz.kind = ActiveHazardZone::Kind::Fire;
        haz.position = proj.position;
        haz.radius = radius;
        haz.remainingSec = durSec;
        haz.ownerActorId = proj.ownerActorId;
        haz.ownerTeam = proj.ownerTeam;
        haz.ownerName = proj.ownerName;
        m_hazards.push_back(std::move(haz));
        return;
    }

    if (proj.throwableKind == ThrowableKind::Decoy) {
        const float pullRadius = tDef ? tDef->decoyPullRadius : 34.0f;
        const float durSec = (tDef && tDef->durationSec > 0.5f) ? tDef->durationSec : 9.0f;
        const float interval = (tDef && tDef->decoyIntervalSec > 0.15f) ? tDef->decoyIntervalSec : 0.55f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::Shot, gameplay::weapons::WeaponCategory::AssaultRifle, proj.position, false, false
        });
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::ImpactSpark, proj.position, glm::vec3(0.0f, 1.0f, 0.0f), false, false, false, false, 1.4f
        });
        ActiveHazardZone haz;
        haz.kind = ActiveHazardZone::Kind::Decoy;
        haz.position = proj.position;
        haz.radius = pullRadius;
        haz.remainingSec = durSec;
        haz.decoyIntervalSec = interval;
        haz.ownerActorId = proj.ownerActorId;
        haz.ownerTeam = proj.ownerTeam;
        haz.ownerName = proj.ownerName;
        m_hazards.push_back(std::move(haz));
        return;
    }

    if (proj.throwableKind == ThrowableKind::Emp) {
        const float radius = tDef ? tDef->radiusMeters : 8.5f;
        const float disableSec = (tDef && tDef->empDisableSec > 0.5f) ? tDef->empDisableSec : 6.5f;
        const float shockDmg = tDef ? tDef->damage : 25.0f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::EmpPulse, gameplay::weapons::WeaponCategory::Grenade, proj.position,
            false, false, 0, proj.ownerActorId
        });
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::FlashBurst, proj.position, proj.position, false, false, false, false,
            radius * 0.65f, 0, glm::vec3(0.0f, 1.0f, 0.0f), gameplay::weapons::WeaponCategory::Grenade, 0, proj.ownerActorId
        });
        m_vfxEvents.push_back(GameplayVfxEvent{
            GameplayVfxType::Explosion, proj.position, proj.position, false, false, false, false,
            radius * 0.85f, 0, glm::vec3(0.0f, 1.0f, 0.0f), gameplay::weapons::WeaponCategory::Grenade, 10u, proj.ownerActorId
        });
        if (m_mode.teamBased && proj.ownerTeam < 2) {
            m_teamUavRemainingSec[proj.ownerTeam == 0 ? 1 : 0] = 0.0f;
        }
        const SimActor* lp = LocalPlayer();
        if (lp && ((!m_mode.teamBased && proj.ownerActorId != lp->actorId) || (m_mode.teamBased && proj.ownerTeam != lp->teamId))) {
            m_scorestreaks.uavRemainingSec = 0.0f;
        }
        if (m_reconDroneActive && ((m_reconDroneOwnerId != proj.ownerActorId) && (!m_mode.teamBased || m_reconDroneTeam != proj.ownerTeam))) {
            m_reconDroneActive = false;
            m_reconDroneRemainingSec = 0.0f;
        }
        SimActor* ownerPtr = FindActor(proj.ownerActorId);
        uint32_t disruptedCount = 0;
        for (auto& target : m_actors) {
            if (!target->combat.alive) continue;
            if (!m_friendlyFire) {
                if (target->actorId == proj.ownerActorId) continue;
                if (m_mode.teamBased && target->teamId == proj.ownerTeam && proj.ownerTeam < 2) continue;
            }
            const float dist = glm::length(target->controller.Position() + glm::vec3(0.0f, 0.9f, 0.0f) - proj.position);
            if (dist > radius) continue;
            const bool flak = (target->perkMask & PerkBits::kFlakJacket) != 0;
            target->empDisruptedTimer = std::max(target->empDisruptedTimer, disableSec * (flak ? 0.50f : 1.0f));
            target->tacticalBattery = flak ? (target->tacticalBattery * 0.45f) : 0.0f;
            target->tacticalBatteryLocked = true;
            target->uavPersonalRemainingSec = 0.0f;
            target->hasBallisticShield = false;
            target->ballisticShieldHp = 0.0f;
            target->abilityActiveTimer = 0.0f;
            target->abilityShieldTimer = 0.0f;
            target->cloakTimer = 0.0f;
            ++disruptedCount;
            const auto outcome = m_combat.ApplyDamage(
                target->combat, proj.ownerActorId, proj.ownerTeam, proj.ownerName,
                proj.weaponName, shockDmg, gameplay::combat::HitZone::Torso, proj.position,
                m_friendlyFire, IsReviveEnabled(), 12.0f);
            if (ownerPtr && !ownerPtr->isBot && outcome.applied) {
                EmitActorHitFeedback(
                    proj.ownerActorId,
                    target->controller.Position() + glm::vec3(0.0f, 1.1f, 0.0f),
                    outcome.finalHealthDamage + outcome.finalArmorDamage,
                    dist, false, true, outcome.killed, gameplay::weapons::WeaponCategory::Grenade);
            }
            if (outcome.killed) {
                HandleActorDeath(ownerPtr, *target, 250u, true);
            }
        }
        for (auto& g : m_gadgets) {
            if (!m_friendlyFire && (g.ownerActorId == proj.ownerActorId ||
                (m_mode.teamBased && g.ownerTeam == proj.ownerTeam && proj.ownerTeam < 2))) {
                continue;
            }
            if (glm::length(g.position + glm::vec3(0.0f, g.halfExtents.y, 0.0f) - proj.position) <= radius) {
                g.empDisabledSec = std::max(g.empDisabledSec, disableSec);
                ++disruptedCount;
            }
        }
        if (ownerPtr && !ownerPtr->isBot && disruptedCount > 0) {
            EmitActorPickupNotice(
                *ownerPtr,
                WorldPickupKind::Overdrive,
                "EMP DISRUPTED " + std::to_string(disruptedCount) + " HOSTILE(S)",
                2.0f);
        }
        return;
    }

    // Frag / High-Explosive / Sticky C4
    ApplyRadialBlast(
        proj.position,
        proj.innerRadius,
        proj.outerRadius,
        proj.maxDamage,
        proj.ownerActorId,
        proj.ownerTeam,
        proj.ownerName,
        proj.weaponName);
}

void LocalMatchSession::StepProjectiles(float fixedDt) {
    for (auto it = m_projectiles.begin(); it != m_projectiles.end();) {
        if (it->stuck) {
            if (it->isCrossbowBolt) {
                bool retrieved = false;
                for (auto& actor : m_actors) {
                    if (!actor->combat.alive) continue;
                    const bool holdsActiveBow = (actor->weapon.Def().id == "sniper_crossbow") &&
                        (actor->weapon.ReserveAmmo() < actor->weapon.Def().reserveAmmoMax);
                    const bool holdsStowedBow = !holdsActiveBow &&
                        (actor->slotWeapons[0].Def().id == "sniper_crossbow") &&
                        (actor->slotWeapons[0].ReserveAmmo() < actor->slotWeapons[0].Def().reserveAmmoMax);
                    if (!holdsActiveBow && !holdsStowedBow) continue;
                    if (glm::length(actor->controller.Position() + glm::vec3(0.0f, 0.9f, 0.0f) - it->position) <= 1.55f) {
                        if (holdsActiveBow) {
                            actor->weapon.SetAmmo(actor->weapon.AmmoInMag(), actor->weapon.ReserveAmmo() + 1u);
                        } else {
                            actor->slotWeapons[0].SetAmmo(actor->slotWeapons[0].AmmoInMag(), actor->slotWeapons[0].ReserveAmmo() + 1u);
                        }
                        if (!actor->isBot) {
                            EmitActorPickupNotice(*actor, WorldPickupKind::AmmoCrate, "RECOVERED CROSSBOW BOLT (+1)", 1.3f);
                        }
                        m_audioEvents.push_back(GameplayAudioEvent{
                            GameplayAudioEventType::Pickup, gameplay::weapons::WeaponCategory::SniperRifle, it->position, IsLocalActorId(actor->actorId), false, 0, actor->actorId
                        });
                        retrieved = true;
                        break;
                    }
                }
                if (retrieved) {
                    it = m_projectiles.erase(it);
                    continue;
                }
            }
            it->fuseRemainingSec -= fixedDt;
            if (it->fuseRemainingSec <= 0.0f) {
                if (!it->isCrossbowBolt) {
                    DetonateProjectile(*it);
                }
                it = m_projectiles.erase(it);
            } else {
                ++it;
            }
            continue;
        }
        const float grav = it->isCrossbowBolt ? 9.8f : (it->isRocket ? 3.5f : 18.0f);
        it->velocity.y -= grav * fixedDt;
        const glm::vec3 stepVec = it->velocity * fixedDt;
        const float stepLen = glm::length(stepVec);
        if (stepLen > 1e-4f) {
            it->forward = stepVec / stepLen;
        }
        bool hitSurface = false;
        bool boltConsumed = false;
        if (stepLen > 1e-4f) {
            const auto hit = m_physics.Raycast(
                it->position,
                it->forward,
                stepLen,
                (1u << engine::physics::Layers::StaticWorld) |
                (1u << engine::physics::Layers::DynamicProp) |
                (1u << engine::physics::Layers::PlayerHitbox));
            if (hit.hit) {
                gameplay::combat::HitboxRef hbRef;
                const bool isHitbox = m_combat.LookupHitbox(hit.userData, hbRef);
                const bool selfEarly = isHitbox && hbRef.actorId == it->ownerActorId &&
                    (it->isCrossbowBolt ? (it->fuseRemainingSec > 6.3f) : (it->fuseRemainingSec > 1.35f));
                if (!selfEarly) {
                    if (it->isCrossbowBolt && isHitbox && hbRef.actorId != it->ownerActorId) {
                        const bool hitHead = (hbRef.zone == gameplay::combat::HitZone::Head);
                        const float rawDmg = it->maxDamage * (hitHead ? it->headshotMultiplier : 1.0f);
                        ApplyProjectileActorHit(
                            hbRef.actorId, hbRef.zone, rawDmg, 18.0f,
                            hit.point, hit.normal, it->forward, it->position,
                            it->ownerActorId, it->ownerTeam, it->ownerName,
                            it->weaponId, it->weaponName, gameplay::weapons::WeaponCategory::SniperRifle,
                            1, it->armorPenetration, 400u);
                        boltConsumed = true;
                    } else if (it->isCrossbowBolt) {
                        uint32_t propId = 0;
                        uint32_t gadgetId = 0;
                        uint32_t rangeTargetId = 0;
                        bool rangeHead = false;
                        if (TryExtractRangeTarget(hit.userData, rangeTargetId, rangeHead)) {
                            DamageRangeTarget(
                                rangeTargetId, rangeHead, it->maxDamage * (rangeHead ? it->headshotMultiplier : 1.0f),
                                hit.point, 18.0f, it->ownerActorId, gameplay::weapons::WeaponCategory::SniperRifle);
                            boltConsumed = true;
                        } else if (TryExtractPropId(hit.userData, propId)) {
                            DamageDestructible(propId, it->maxDamage * 1.4f, it->ownerActorId, it->ownerTeam, it->ownerName);
                            boltConsumed = true;
                        } else if (TryExtractGadgetId(hit.userData, gadgetId)) {
                            DamageDeployableGadget(gadgetId, it->maxDamage * 1.2f, it->ownerActorId, it->ownerTeam, it->ownerName);
                            boltConsumed = true;
                        } else {
                            it->position = hit.point - it->forward * 0.14f;
                            it->stuck = true;
                            it->velocity = glm::vec3(0.0f);
                            it->fuseRemainingSec = 8.0f;
                            const uint8_t hitSurf = ExtractStaticSurfaceType(hit.userData);
                            m_vfxEvents.push_back(GameplayVfxEvent{
                                GameplayVfxType::ImpactSpark, hit.point, hit.normal, IsLocalActorId(it->ownerActorId),
                                false, false, true, 0.7f, hitSurf, it->forward, gameplay::weapons::WeaponCategory::SniperRifle, 0, it->ownerActorId
                            });
                            m_audioEvents.push_back(GameplayAudioEvent{
                                (hitSurf == 1) ? GameplayAudioEventType::ImpactMetal : GameplayAudioEventType::ImpactConcrete,
                                gameplay::weapons::WeaponCategory::SniperRifle, hit.point, IsLocalActorId(it->ownerActorId), true, hitSurf, it->ownerActorId
                            });
                        }
                    } else {
                        it->position = hit.point + hit.normal * 0.08f;
                        hitSurface = true;
                        if (it->isStickyC4) {
                            it->stuck = true;
                            it->velocity = glm::vec3(0.0f);
                        } else if (!it->explodeOnImpact) {
                            const float vn = glm::dot(it->velocity, hit.normal);
                            if (std::abs(vn) > 2.2f) {
                                m_audioEvents.push_back(GameplayAudioEvent{
                                    GameplayAudioEventType::GrenadeBounce, gameplay::weapons::WeaponCategory::Grenade, hit.point, false, false
                                });
                            }
                            it->velocity = (it->velocity - 2.0f * vn * hit.normal) * 0.45f;
                        }
                    }
                } else {
                    it->position += stepVec;
                }
            } else {
                it->position += stepVec;
            }
        }

        if (boltConsumed) {
            it = m_projectiles.erase(it);
            continue;
        }
        if (it->stuck) {
            ++it;
            continue;
        }
        it->fuseRemainingSec -= fixedDt;
        if ((it->explodeOnImpact && hitSurface) || it->fuseRemainingSec <= 0.0f) {
            if (!it->isCrossbowBolt) {
                DetonateProjectile(*it);
            }
            it = m_projectiles.erase(it);
        } else {
            ++it;
        }
    }
}

void LocalMatchSession::StepHazardZones(float fixedDt) {
    for (auto it = m_hazards.begin(); it != m_hazards.end();) {
        it->remainingSec -= fixedDt;
        if (it->remainingSec <= 0.0f) {
            it = m_hazards.erase(it);
            continue;
        }

        it->vfxAccum += fixedDt;
        if (it->kind == ActiveHazardZone::Kind::Smoke && it->vfxAccum >= 2.2f) {
            it->vfxAccum = 0.0f;
            m_vfxEvents.push_back(GameplayVfxEvent{
                GameplayVfxType::SmokePlume, it->position, it->position, false, false, false, false, it->radius
            });
        } else if (it->kind == ActiveHazardZone::Kind::Decoy) {
            it->tickAccum += fixedDt;
            if (it->tickAccum >= it->decoyIntervalSec) {
                it->tickAccum -= it->decoyIntervalSec;
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::Shot, gameplay::weapons::WeaponCategory::AssaultRifle, it->position, false, false
                });
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::ImpactSpark, it->position, glm::vec3(0.0f, 1.0f, 0.0f), false, false, false, false, 1.2f
                });
            }
        } else if (it->kind == ActiveHazardZone::Kind::Fire) {
            if (it->vfxAccum >= 0.55f) {
                it->vfxAccum = 0.0f;
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::FirePool, it->position, it->position, false, false, false, false, it->radius
                });
            }
            it->tickAccum += fixedDt;
            if (it->tickAccum >= 0.25f) {
                it->tickAccum -= 0.25f;
                for (auto& target : m_actors) {
                    if (!target->combat.alive || target->operatorHazardImmune) continue;
                    const glm::vec2 d(
                        target->controller.Position().x - it->position.x,
                        target->controller.Position().z - it->position.z);
                    if (glm::length(d) <= it->radius && std::abs(target->controller.Position().y - it->position.y) <= 2.2f) {
                        const float fireDmg = (target->perkMask & PerkBits::kFlakJacket) ? 3.9f : 6.5f;
                        const auto outcome = m_combat.ApplyDamage(
                            target->combat, it->ownerActorId, it->ownerTeam, it->ownerName,
                            "Thermite Incendiary", fireDmg, gameplay::combat::HitZone::Torso, it->position, true,
                            IsReviveEnabled(), 12.0f);
                        if (outcome.killed) {
                            SimActor* killerPtr = nullptr;
                            for (auto& owner : m_actors) {
                                if (owner->actorId == it->ownerActorId && owner->actorId != target->actorId) {
                                    killerPtr = owner.get();
                                    break;
                                }
                            }
                            HandleActorDeath(killerPtr, *target, 300u, true);
                        }
                    }
                }
            }
        } else if (it->kind == ActiveHazardZone::Kind::Corrosive) {
            if (it->vfxAccum >= 1.25f) {
                it->vfxAccum = 0.0f;
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::SmokePlume, it->position, it->position, false, false, false, false,
                    it->radius, 0, glm::vec3(0.0f, 1.0f, 0.0f), gameplay::weapons::WeaponCategory::Grenade, 9u, it->ownerActorId
                });
            }
            it->tickAccum += fixedDt;
            if (it->tickAccum >= 0.25f) {
                it->tickAccum -= 0.25f;
                for (auto& target : m_actors) {
                    if (!target->combat.alive || target->operatorHazardImmune) continue;
                    if (!m_friendlyFire && (target->actorId == it->ownerActorId ||
                        (m_mode.teamBased && target->teamId == it->ownerTeam && it->ownerTeam < 2))) {
                        continue;
                    }
                    const glm::vec2 d(
                        target->controller.Position().x - it->position.x,
                        target->controller.Position().z - it->position.z);
                    if (glm::length(d) <= it->radius && std::abs(target->controller.Position().y - it->position.y) <= 2.2f) {
                        target->corrosiveSlowTimer = std::max(target->corrosiveSlowTimer, 0.45f);
                        target->combat.reviveProgress = 0.0f;
                        if (target->combat.armor > 0.0f) {
                            target->combat.armor = std::max(0.0f, target->combat.armor - 6.0f);
                        }
                        const auto outcome = m_combat.ApplyDamage(
                            target->combat, it->ownerActorId, it->ownerTeam, it->ownerName,
                            "Corrosive Cloud", 4.5f, gameplay::combat::HitZone::Torso, it->position,
                            m_friendlyFire, IsReviveEnabled(), 12.0f);
                        if (outcome.killed) {
                            SimActor* killerPtr = FindActor(it->ownerActorId);
                            if (killerPtr == target.get()) killerPtr = nullptr;
                            HandleActorDeath(killerPtr, *target, 250u, true);
                        }
                    }
                }
            }
        }
        ++it;
    }
}

bool LocalMatchSession::LineBlockedBySmoke(const glm::vec3& a, const glm::vec3& b) const {
    if (m_hazards.empty()) return false;
    const glm::vec3 ab = b - a;
    const float abLenSq = glm::dot(ab, ab);
    if (abLenSq < 1e-4f) return false;
    for (const auto& h : m_hazards) {
        if (h.kind != ActiveHazardZone::Kind::Smoke) continue;
        const float t = std::clamp(glm::dot(h.position - a, ab) / abLenSq, 0.0f, 1.0f);
        const glm::vec3 closest = a + ab * t;
        const glm::vec2 d(closest.x - h.position.x, closest.z - h.position.z);
        if (glm::length(d) <= h.radius * 0.92f) {
            return true;
        }
    }
    return false;
}

} // namespace gameplay::game_modes
