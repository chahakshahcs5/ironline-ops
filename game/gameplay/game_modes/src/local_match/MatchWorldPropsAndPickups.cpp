#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "local_match/LocalMatchTags.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::game_modes {

using detail::MakePropKey;

void LocalMatchSession::InitWorldProps() {
    for (auto& p : m_destructibles) {
        if (!p.bodyId.IsInvalid()) {
            m_physics.DestroyBody(p.bodyId);
            p.bodyId = JPH::BodyID();
        }
    }
    m_destructibles.clear();
    m_ladders.clear();
    m_jumpPads.clear();
    m_ziplines.clear();
    m_hasPowerSwitch = false;
    m_blackoutRemainingSec = 0.0f;
    m_powerSwitchCooldownSec = 0.0f;
    m_weatherSquallRemainingSec = 0.0f;
    m_weatherSquallKind = 0;
    m_weatherSquallTriggered = false;
    m_nextPropId = 500;

    const glm::vec3 center = (m_mapConfig.boundsMin + m_mapConfig.boundsMax) * 0.5f;
    const glm::vec3 groundCenter(center.x, 0.0f, center.z);
    const glm::vec3 span = m_mapConfig.boundsMax - m_mapConfig.boundsMin;
    const float rx = std::max(3.5f, span.x * 0.28f);
    const float rz = std::max(3.5f, span.z * 0.25f);

    auto isSafeFromSpawns = [&](const glm::vec3& pos) {
        if (glm::length(glm::vec2(pos.x - center.x, pos.z - center.z)) < 4.5f) {
            return false;
        }
        for (const auto& sp : m_mapConfig.spawnPoints) {
            if (glm::length(glm::vec2(sp.position.x - pos.x, sp.position.z - pos.z)) < 3.5f) {
                return false;
            }
        }
        return true;
    };

    auto addProp = [&](DestructiblePropState::Kind kind, const glm::vec3& pos, const glm::vec3& halfExt, float hp) {
        if (!isSafeFromSpawns(pos)) return;
        DestructiblePropState prop;
        prop.id = m_nextPropId++;
        prop.kind = kind;
        prop.halfExtents = halfExt;
        float targetY = pos.y;
        if (pos.y <= 0.1f) {
            float floorY = 0.0f;
            const auto floorHit = m_physics.Raycast(
                glm::vec3(pos.x, 1.55f, pos.z),
                glm::vec3(0.0f, -1.0f, 0.0f),
                2.4f,
                (1u << engine::physics::Layers::StaticWorld));
            if (floorHit.hit && floorHit.point.y >= m_mapConfig.boundsMin.y && floorHit.point.y <= 1.25f) {
                floorY = floorHit.point.y;
            }
            targetY = floorY + halfExt.y;
        }
        prop.position = glm::vec3(pos.x, targetY, pos.z);
        prop.basePosition = prop.position;
        prop.hp = hp;
        prop.maxHp = hp;
        prop.bodyId = m_physics.CreateBoxBody(
            halfExt,
            prop.position,
            glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
            engine::physics::Layers::DynamicProp,
            true,
            MakePropKey(prop.id));
        m_destructibles.push_back(prop);
    };

    // Shootable explosive red fuel barrels in clear tactical sightlines
    const glm::vec3 barrelOffsets[6] = {
        {-rx * 0.56f, 0.0f, -rz * 0.28f},
        { rx * 0.56f, 0.0f,  rz * 0.28f},
        {-rx * 0.34f, 0.0f,  rz * 0.62f},
        { rx * 0.34f, 0.0f, -rz * 0.62f},
        {-rx * 0.72f, 0.0f,  rz * 0.12f},
        { rx * 0.72f, 0.0f, -rz * 0.12f},
    };
    for (const auto& off : barrelOffsets) {
        addProp(DestructiblePropState::Kind::ExplosiveBarrel, groundCenter + off, glm::vec3(0.38f, 0.56f, 0.38f), 45.0f);
    }
    for (const auto& cp : m_mapConfig.customProps) {
        if (cp.propType != "barrel_explosive") continue;
        const float sc = std::clamp(cp.scale, 0.25f, 4.0f);
        const glm::vec3 halfExt = glm::max(glm::vec3(0.20f), cp.halfExtents * sc);
        DestructiblePropState prop;
        prop.id = m_nextPropId++;
        prop.kind = DestructiblePropState::Kind::ExplosiveBarrel;
        prop.halfExtents = halfExt;
        prop.position = cp.position + glm::vec3(0.0f, halfExt.y, 0.0f);
        prop.basePosition = prop.position;
        prop.hp = 45.0f;
        prop.maxHp = 45.0f;
        prop.bodyId = m_physics.CreateBoxBody(
            halfExt,
            prop.position,
            glm::angleAxis(glm::radians(cp.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f)),
            engine::physics::Layers::DynamicProp,
            true,
            MakePropKey(prop.id));
        m_destructibles.push_back(prop);
    }

    // Destructible supply crates (grant ammo/cash on shatter) positioned cleanly outside center structures
    const glm::vec3 crateOffsets[4] = {
        {-rx * 0.52f, 0.0f,  rz * 0.42f},
        { rx * 0.52f, 0.0f, -rz * 0.42f},
        {-rx * 0.22f, 0.0f, -rz * 0.74f},
        { rx * 0.22f, 0.0f,  rz * 0.74f},
    };
    for (const auto& off : crateOffsets) {
        addProp(DestructiblePropState::Kind::SupplyCrate, groundCenter + off, glm::vec3(0.52f, 0.46f, 0.52f), 70.0f);
    }

    // Interactive arena hazards & nodes (Propane Tanks, CO2 Fire Extinguishers, Generators, Security Cameras)
    addProp(DestructiblePropState::Kind::PropaneTank, groundCenter + glm::vec3(-rx * 0.46f, 0.0f, -rz * 0.64f), glm::vec3(0.28f, 0.55f, 0.28f), 30.0f);
    addProp(DestructiblePropState::Kind::PropaneTank, groundCenter + glm::vec3( rx * 0.46f, 0.0f,  rz * 0.64f), glm::vec3(0.28f, 0.55f, 0.28f), 30.0f);
    addProp(DestructiblePropState::Kind::FireExtinguisher, groundCenter + glm::vec3(-rx * 0.64f, 0.0f, 0.0f), glm::vec3(0.24f, 0.45f, 0.24f), 22.0f);
    addProp(DestructiblePropState::Kind::FireExtinguisher, groundCenter + glm::vec3( rx * 0.64f, 0.0f, 0.0f), glm::vec3(0.24f, 0.45f, 0.24f), 22.0f);
    addProp(DestructiblePropState::Kind::Generator, groundCenter + glm::vec3(0.0f, 0.0f, -rz * 0.80f), glm::vec3(0.60f, 0.65f, 0.45f), 75.0f);
    addProp(DestructiblePropState::Kind::SecurityCamera, groundCenter + glm::vec3(-rx * 0.88f, 2.60f,  rz * 0.88f), glm::vec3(0.26f, 0.26f, 0.26f), 18.0f);
    addProp(DestructiblePropState::Kind::SecurityCamera, groundCenter + glm::vec3( rx * 0.88f, 2.60f, -rz * 0.88f), glm::vec3(0.26f, 0.26f, 0.26f), 18.0f);

    for (const auto& cp : m_mapConfig.customProps) {
        DestructiblePropState::Kind k;
        float hp = 40.0f;
        if (cp.propType == "propane_tank") { k = DestructiblePropState::Kind::PropaneTank; hp = 30.0f; }
        else if (cp.propType == "fire_extinguisher") { k = DestructiblePropState::Kind::FireExtinguisher; hp = 22.0f; }
        else if (cp.propType == "generator") { k = DestructiblePropState::Kind::Generator; hp = 75.0f; }
        else if (cp.propType == "security_camera") { k = DestructiblePropState::Kind::SecurityCamera; hp = 18.0f; }
        else continue;
        const float sc = std::clamp(cp.scale, 0.25f, 4.0f);
        const glm::vec3 halfExt = glm::max(glm::vec3(0.20f), cp.halfExtents * sc);
        DestructiblePropState prop;
        prop.id = m_nextPropId++;
        prop.kind = k;
        prop.halfExtents = halfExt;
        prop.position = cp.position + glm::vec3(0.0f, (k == DestructiblePropState::Kind::SecurityCamera) ? 0.0f : halfExt.y, 0.0f);
        prop.basePosition = prop.position;
        prop.hp = hp;
        prop.maxHp = hp;
        prop.bodyId = m_physics.CreateBoxBody(
            halfExt, prop.position,
            glm::angleAxis(glm::radians(cp.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f)),
            engine::physics::Layers::DynamicProp, true, MakePropKey(prop.id));
        m_destructibles.push_back(prop);
    }

    // Interactive / breachable tactical blast doors ([F] opens/closes, explosives shatter) & soft breach panels
    addProp(DestructiblePropState::Kind::BunkerDoor, groundCenter + glm::vec3(-rx * 0.74f, 0.0f, -rz * 0.58f), glm::vec3(0.18f, 1.35f, 1.15f), 175.0f);
    addProp(DestructiblePropState::Kind::BunkerDoor, groundCenter + glm::vec3( rx * 0.74f, 0.0f,  rz * 0.58f), glm::vec3(0.18f, 1.35f, 1.15f), 175.0f);
    addProp(DestructiblePropState::Kind::BreachPanel, groundCenter + glm::vec3(-rx * 0.42f, 0.0f,  rz * 0.42f), glm::vec3(0.20f, 1.25f, 1.05f), 105.0f);
    addProp(DestructiblePropState::Kind::BreachPanel, groundCenter + glm::vec3( rx * 0.42f, 0.0f, -rz * 0.42f), glm::vec3(0.20f, 1.25f, 1.05f), 105.0f);

    // Jump pads & Zipline traversal + Power Switch blackout event node
    m_jumpPads.push_back(JumpPadState{1u, glm::vec3(center.x - rx * 0.86f, 0.05f, center.z), glm::vec3(4.5f, 11.8f, 0.0f), 1.45f});
    m_jumpPads.push_back(JumpPadState{2u, glm::vec3(center.x + rx * 0.86f, 0.05f, center.z), glm::vec3(-4.5f, 11.8f, 0.0f), 1.45f});
    m_ziplines.push_back(ZiplineState{
        1u,
        glm::vec3(center.x - rx * 0.88f, 0.35f, center.z + rz * 0.22f),
        glm::vec3(center.x + rx * 0.88f, 2.95f, center.z - rz * 0.22f),
        2.1f
    });
    m_hasPowerSwitch = !IsFiringRange();
    m_powerSwitchPos = glm::vec3(center.x, 0.05f, center.z - rz * 0.72f);

    // Climbable perimeter wall ladders flush against West/East concrete boundary walls
    const float wallPad = 0.75f;
    const float wallH = std::max(3.2f, m_mapConfig.boundsMax.y * 0.88f);
    ClimbableLadder l1;
    l1.bottomPos = glm::vec3(m_mapConfig.boundsMin.x + wallPad, 0.05f, center.z - rz * 0.35f);
    l1.topPos = glm::vec3(m_mapConfig.boundsMin.x + wallPad, wallH, center.z - rz * 0.35f);
    l1.facingNormal = glm::vec3(1.0f, 0.0f, 0.0f);
    m_ladders.push_back(l1);

    ClimbableLadder l2;
    l2.bottomPos = glm::vec3(m_mapConfig.boundsMax.x - wallPad, 0.05f, center.z + rz * 0.35f);
    l2.topPos = glm::vec3(m_mapConfig.boundsMax.x - wallPad, wallH, center.z + rz * 0.35f);
    l2.facingNormal = glm::vec3(-1.0f, 0.0f, 0.0f);
    m_ladders.push_back(l2);
}

void LocalMatchSession::DamageDestructible(
    uint32_t propId,
    float dmg,
    uint32_t attackerId,
    uint8_t attackerTeam,
    const std::string& attackerName) {
    for (size_t i = 0; i < m_destructibles.size(); ++i) {
        auto& p = m_destructibles[i];
        if (p.id != propId || p.destroyed) continue;
        if (p.kind == DestructiblePropState::Kind::BunkerDoor && dmg < 70.0f) continue;
        if (const SimActor* atk = FindActor(attackerId); atk && !atk->isBot) {
            dmg *= std::clamp(atk->operatorGadgetDamageMult, 0.5f, 3.0f);
        }
        p.hp -= dmg;
        if (p.hp <= 0.0f) {
            p.destroyed = true;
            if (!p.bodyId.IsInvalid()) {
                m_physics.DestroyBody(p.bodyId);
                p.bodyId = JPH::BodyID();
            }
            const glm::vec3 pos = p.position;
            if (p.kind == DestructiblePropState::Kind::ExplosiveBarrel) {
                ApplyRadialBlast(pos, 2.2f, 7.5f, 145.0f, attackerId, attackerTeam, attackerName, "Fuel Barrel Blast");
            } else if (p.kind == DestructiblePropState::Kind::PropaneTank) {
                ApplyRadialBlast(pos, 1.8f, 6.2f, 120.0f, attackerId, attackerTeam, attackerName, "Propane Incendiary Rupture");
                ActiveHazardZone fire;
                fire.kind = ActiveHazardZone::Kind::Fire;
                fire.position = glm::vec3(pos.x, std::max(0.05f, pos.y - p.halfExtents.y), pos.z);
                fire.radius = 3.4f;
                fire.remainingSec = 6.0f;
                fire.ownerActorId = attackerId;
                fire.ownerTeam = attackerTeam;
                fire.ownerName = attackerName;
                m_hazards.push_back(std::move(fire));
            } else if (p.kind == DestructiblePropState::Kind::FireExtinguisher) {
                const glm::vec3 basePos(pos.x, std::max(0.05f, pos.y - p.halfExtents.y), pos.z);
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::SmokeDeploy, gameplay::weapons::WeaponCategory::Grenade,
                    pos, false, false, 0, attackerId
                });
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::SmokePlume, basePos, basePos, false, false, false, false, 4.5f
                });
                ActiveHazardZone co2;
                co2.kind = ActiveHazardZone::Kind::Smoke;
                co2.position = basePos;
                co2.radius = 4.5f;
                co2.remainingSec = 9.0f;
                co2.ownerActorId = attackerId;
                co2.ownerTeam = attackerTeam;
                co2.ownerName = attackerName;
                m_hazards.push_back(std::move(co2));
                // CO2 discharge extinguishes active fire hazards within blast radius!
                m_hazards.erase(
                    std::remove_if(m_hazards.begin(), m_hazards.end(), [&](const ActiveHazardZone& h) {
                        return h.kind == ActiveHazardZone::Kind::Fire && glm::length(h.position - basePos) <= 5.5f;
                    }),
                    m_hazards.end());
            } else if (p.kind == DestructiblePropState::Kind::Generator) {
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::EmpPulse, gameplay::weapons::WeaponCategory::Grenade,
                    pos, false, false, 0, attackerId
                });
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::FlashBurst, pos, pos, false, false, false, false, 4.8f, 0, glm::vec3(0.0f, 1.0f, 0.0f),
                    gameplay::weapons::WeaponCategory::Grenade, 0, attackerId
                });
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::Explosion, pos, pos, false, false, false, false, 5.5f, 0, glm::vec3(0.0f, 1.0f, 0.0f),
                    gameplay::weapons::WeaponCategory::Grenade, 10u, attackerId
                });
                for (auto& g : m_gadgets) {
                    if (glm::length(g.position - pos) <= 9.5f) {
                        g.empDisabledSec = std::max(g.empDisabledSec, 6.0f);
                    }
                }
                for (auto& target : m_actors) {
                    if (!target->combat.alive) continue;
                    if (glm::length(target->controller.Position() - pos) <= 8.5f) {
                        const bool flak = (target->perkMask & PerkBits::kFlakJacket) != 0;
                        target->empDisruptedTimer = std::max(target->empDisruptedTimer, flak ? 1.8f : 3.6f);
                        target->tacticalBattery = std::min(target->tacticalBattery, 0.06f);
                        target->tacticalBatteryLocked = true;
                    }
                }
                if (SimActor* atk = FindActor(attackerId)) {
                    EmitActorPickupNotice(*atk, WorldPickupKind::Overdrive, "GENERATOR OVERLOAD  //  LOCAL EMP", 1.8f);
                }
            } else if (p.kind == DestructiblePropState::Kind::SecurityCamera) {
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::ImpactSpark, pos, glm::vec3(0.0f, -1.0f, 0.0f), true, false, false, false, 1.8f
                });
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::ImpactMetal, gameplay::weapons::WeaponCategory::Pistol, pos, false, false, 1, attackerId
                });
                if (SimActor* atk = FindActor(attackerId); atk && !atk->isBot) {
                    atk->score += 50u;
                    EmitActorPickupNotice(*atk, WorldPickupKind::CashBundle, "SECURITY CAMERA DISABLED (+50)", 1.3f);
                }
            } else if (p.kind == DestructiblePropState::Kind::BunkerDoor ||
                       p.kind == DestructiblePropState::Kind::BreachPanel) {
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::Explosion, pos, pos, true, false, false, false, 3.0f
                });
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::Explosion, gameplay::weapons::WeaponCategory::Launcher,
                    pos, false, false, 0, attackerId
                });
                if (SimActor* atk = FindActor(attackerId)) {
                    EmitActorPickupNotice(*atk, WorldPickupKind::FragSatchel,
                        p.kind == DestructiblePropState::Kind::BunkerDoor ? "DOOR BREACHED!" : "PANEL BREACHED!", 1.5f);
                }
            } else {
                m_vfxEvents.push_back(GameplayVfxEvent{
                    GameplayVfxType::ImpactSpark, pos, glm::vec3(0.0f, 1.0f, 0.0f), true, false, false, false, 2.0f
                });
                const uint8_t breakSurf = (p.kind == DestructiblePropState::Kind::SupplyCrate) ? 2u : 1u;
                m_audioEvents.push_back(GameplayAudioEvent{
                    (breakSurf == 1u) ? GameplayAudioEventType::ImpactMetal : GameplayAudioEventType::ImpactConcrete,
                    gameplay::weapons::WeaponCategory::Shotgun,
                    pos,
                    IsLocalActorId(attackerId),
                    false,
                    breakSurf,
                    attackerId
                });
                SpawnCashDropAt(pos);
            }
        }
        break;
    }
}

bool LocalMatchSession::TryUseArenaInteractables(SimActor& actor) {
    if (!actor.combat.alive || actor.combat.downed) return false;
    const glm::vec3 aPos = actor.controller.Position();

    // 1. Arena Power Switch -> triggers 18s Power Blackout
    if (m_hasPowerSwitch && m_powerSwitchCooldownSec <= 0.0f) {
        const float dSwitch = glm::length(glm::vec2(aPos.x - m_powerSwitchPos.x, aPos.z - m_powerSwitchPos.z));
        if (dSwitch <= 2.4f && std::abs(aPos.y - m_powerSwitchPos.y) <= 2.0f) {
            m_blackoutRemainingSec = 18.0f;
            m_powerSwitchCooldownSec = 25.0f;
            m_bannerText = "POWER CUT — ARENA BLACKOUT (18s)  [L] LIGHT / [N] THERMAL";
            m_bannerTimer = 3.0f;
            GameplayVfxEvent swVfx{};
            swVfx.type = GameplayVfxType::ImpactSpark;
            swVfx.start = m_powerSwitchPos + glm::vec3(0.0f, 0.9f, 0.0f);
            swVfx.end = glm::vec3(0.0f, 1.0f, 0.0f);
            swVfx.isLocal = IsLocalActorId(actor.actorId);
            swVfx.radius = 2.5f;
            m_vfxEvents.push_back(swVfx);
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::UavSweep, gameplay::weapons::WeaponCategory::Grenade,
                m_powerSwitchPos, IsLocalActorId(actor.actorId), false, 0, actor.actorId
            });
            EmitActorPickupNotice(actor, WorldPickupKind::Overdrive, "ARENA BLACKOUT TRIGGERED!", 2.0f);
            return true;
        }
    }

    // 2. Zipline Hook ([F] near either endpoint)
    if (!actor.onZipline) {
        for (const auto& z : m_ziplines) {
            const float dStart = glm::length(glm::vec2(aPos.x - z.startPos.x, aPos.z - z.startPos.z));
            const float dEnd = glm::length(glm::vec2(aPos.x - z.endPos.x, aPos.z - z.endPos.z));
            if (dStart <= z.radius && std::abs(aPos.y - z.startPos.y) <= 2.4f) {
                actor.onZipline = true;
                actor.activeZiplineId = z.id;
                actor.ziplineForward = true;
                actor.ziplineT = 0.04f;
                return true;
            }
            if (dEnd <= z.radius && std::abs(aPos.y - z.endPos.y) <= 2.4f) {
                actor.onZipline = true;
                actor.activeZiplineId = z.id;
                actor.ziplineForward = false;
                actor.ziplineT = 0.96f;
                return true;
            }
        }
    }
    return false;
}

void LocalMatchSession::ApplyRadialBlast(
    const glm::vec3& center,
    float innerRadius,
    float outerRadius,
    float maxDamage,
    uint32_t ownerActorId,
    uint8_t ownerTeam,
    const std::string& ownerName,
    const std::string& weaponName) {
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Explosion, gameplay::weapons::WeaponCategory::Grenade, center, false, false, 0, ownerActorId
    });
    m_vfxEvents.push_back(GameplayVfxEvent{
        GameplayVfxType::Explosion, center, center, false, false, false, false, outerRadius,
        0, glm::vec3(0.0f, 1.0f, 0.0f), gameplay::weapons::WeaponCategory::Grenade, 0, ownerActorId
    });

    for (auto& target : m_actors) {
        if (!target->combat.alive) continue;
        const glm::vec3 targetCenter = target->controller.Position() + glm::vec3(0.0f, 0.9f, 0.0f);
        const float dist = glm::length(targetCenter - center);
        if (dist > outerRadius) continue;

        float ratio = 1.0f;
        if (dist > innerRadius && outerRadius > innerRadius) {
            ratio = 1.0f - (dist - innerRadius) / (outerRadius - innerRadius);
        }
        float dmg = maxDamage * std::max(0.15f, ratio);
        if (target->combat.armorTier == gameplay::combat::ArmorTier::HeavyJuggernaut) {
            dmg *= 0.65f;
        }
        if (target->actorId != ownerActorId) {
            dmg *= std::clamp(target->operatorBlastResistMult, 0.25f, 1.5f);
        }
        if ((target->perkMask & PerkBits::kFlakJacket) != 0) {
            dmg *= 0.60f;
        }
        const auto outcome = m_combat.ApplyDamage(
            target->combat,
            ownerActorId,
            ownerTeam,
            ownerName,
            weaponName,
            dmg,
            gameplay::combat::HitZone::Torso,
            center,
            true,
            IsReviveEnabled(),
            12.0f);

        const SimActor* ownerActor = FindActor(ownerActorId);
        if (ownerActor && !ownerActor->isBot && target->actorId != ownerActorId && outcome.applied) {
            EmitActorHitFeedback(
                ownerActorId,
                targetCenter,
                outcome.finalHealthDamage + outcome.finalArmorDamage,
                dist, false, outcome.armorBroken, outcome.killed,
                gameplay::weapons::WeaponCategory::Grenade);
            m_audioEvents.push_back(GameplayAudioEvent{
                outcome.armorBroken ? GameplayAudioEventType::ArmorBreak : GameplayAudioEventType::Hitmarker,
                gameplay::weapons::WeaponCategory::Grenade, targetCenter,
                IsLocalActorId(ownerActorId), false, 0, ownerActorId
            });
        }

        if (outcome.killed) {
            SimActor* killerPtr = (ownerActorId != target->actorId) ? FindActor(ownerActorId) : nullptr;
            HandleActorDeath(killerPtr, *target, 300u, true);
        }
    }

    // Chain-detonate nearby explosive barrels & crates (collect IDs first to avoid iterator issues)
    std::vector<uint32_t> hitProps;
    for (const auto& p : m_destructibles) {
        if (!p.destroyed && p.kind != DestructiblePropState::Kind::BunkerDoor &&
            glm::length(p.position - center) <= outerRadius) {
            hitProps.push_back(p.id);
        }
    }
    for (uint32_t pid : hitProps) {
        DamageDestructible(pid, maxDamage, ownerActorId, ownerTeam, ownerName);
    }

    std::vector<uint32_t> hitGadgets;
    for (const auto& g : m_gadgets) {
        if (glm::length(g.position + glm::vec3(0.0f, g.halfExtents.y, 0.0f) - center) <= outerRadius) {
            hitGadgets.push_back(g.id);
        }
    }
    for (uint32_t gid : hitGadgets) {
        DamageDeployableGadget(gid, maxDamage, ownerActorId, ownerTeam, ownerName);
    }

    if (IsFiringRange()) {
        std::vector<std::pair<uint32_t, float>> hitTargets;
        for (const auto& t : m_rangeTargets) {
            if (t.knockedDown) continue;
            const float dist = glm::length(t.position + glm::vec3(0.0f, 0.9f, 0.0f) - center);
            if (dist <= outerRadius) {
                const float ratio = 1.0f - std::clamp((dist - innerRadius) / std::max(0.1f, outerRadius - innerRadius), 0.0f, 1.0f);
                hitTargets.emplace_back(t.id, maxDamage * std::max(0.25f, ratio));
            }
        }
        for (const auto& [tid, dmg] : hitTargets) {
            DamageRangeTarget(
                tid, false, dmg, center, glm::length(center), ownerActorId,
                gameplay::weapons::WeaponCategory::Grenade);
        }
    }
}

void LocalMatchSession::InitWorldPickups() {
    m_worldPickups.clear();
    const glm::vec3 center = (m_mapConfig.boundsMin + m_mapConfig.boundsMax) * 0.5f;
    const glm::vec3 span = m_mapConfig.boundsMax - m_mapConfig.boundsMin;
    const float rx = std::max(4.0f, span.x * 0.24f);
    const float rz = std::max(4.0f, span.z * 0.22f);

    if (!m_pickupDb.ArenaSpawns().empty()) {
        uint32_t nextId = 1;
        for (const auto& sp : m_pickupDb.ArenaSpawns()) {
            const auto* def = m_pickupDb.Find(sp.pickupId);
            if (!def) continue;
            WorldPickupState p;
            p.id = nextId++;
            p.kind = static_cast<WorldPickupKind>(def->kind);
            p.position = glm::vec3(center.x + rx * sp.normX, 0.65f, center.z + rz * sp.normZ);
            p.available = true;
            p.respawnTimer = 0.0f;
            m_worldPickups.push_back(p);
        }
    }
    if (m_worldPickups.empty()) {
        struct Spec { WorldPickupKind kind; float dx; float dz; };
        const Spec specs[10] = {
            {WorldPickupKind::Medkit, -rx * 0.85f, 0.0f},
            {WorldPickupKind::ArmorPlate, rx * 0.85f, 0.0f},
            {WorldPickupKind::AmmoCrate, 0.0f, rz * 0.78f},
            {WorldPickupKind::AmmoCrate, 0.0f, -rz * 0.78f},
            {WorldPickupKind::FragSatchel, -rx * 0.68f, rz * 0.85f},
            {WorldPickupKind::Overdrive, rx * 0.68f, -rz * 0.85f},
            {WorldPickupKind::SmokeCanister, -rx * 0.68f, -rz * 0.85f},
            {WorldPickupKind::FlashCanister, rx * 0.68f, rz * 0.85f},
            {WorldPickupKind::CashBundle, rx * 0.42f, rz * 0.42f},
            {WorldPickupKind::StimShot, -rx * 0.42f, -rz * 0.42f},
        };
        for (uint32_t i = 0; i < 10; ++i) {
            WorldPickupState p;
            p.id = i + 1;
            p.kind = specs[i].kind;
            p.position = glm::vec3(center.x + specs[i].dx, 0.65f, center.z + specs[i].dz);
            p.available = true;
            p.respawnTimer = 0.0f;
            m_worldPickups.push_back(p);
        }
    }
}

void LocalMatchSession::SpawnCashDropAt(const glm::vec3& pos) {
    WorldPickupState drop;
    drop.id = m_nextPickupId++;
    drop.kind = WorldPickupKind::CashBundle;
    drop.position = pos + glm::vec3(0.0f, 0.45f, 0.0f);
    drop.available = true;
    drop.oneShotDrop = true;
    if (m_worldPickups.size() > 30) {
        m_worldPickups.erase(m_worldPickups.begin() + std::min<size_t>(10, m_worldPickups.size()));
    }
    m_worldPickups.push_back(drop);
}

void LocalMatchSession::SpawnWeaponDropAt(const glm::vec3& pos, const gameplay::weapons::WeaponInstance& wep) {
    if (wep.Def().category == gameplay::weapons::WeaponCategory::Melee || wep.Def().id.empty()) {
        return;
    }
    WorldPickupState drop;
    drop.id = m_nextPickupId++;
    drop.kind = WorldPickupKind::DroppedWeapon;
    drop.position = pos + glm::vec3(0.0f, 0.35f, 0.0f);
    drop.available = true;
    drop.oneShotDrop = true;
    drop.weaponId = wep.Def().id;
    drop.displayName = wep.Def().displayName;
    drop.ammoInMag = wep.AmmoInMag();
    drop.reserveAmmo = wep.ReserveAmmo();
    if (m_worldPickups.size() > 30) {
        m_worldPickups.erase(m_worldPickups.begin() + std::min<size_t>(10, m_worldPickups.size()));
    }
    m_worldPickups.push_back(std::move(drop));
}

bool LocalMatchSession::TrySwapDroppedWeapon(SimActor& actor) {
    if (!actor.combat.alive || actor.combat.downed || !m_weaponDb) return false;
    if (m_mode.id == "gungame" || m_mode.id == "one_in_chamber" || actor.isInfected) return false;

    const glm::vec3 aPos = actor.controller.Position();
    WorldPickupState* best = nullptr;
    float bestDist = 2.4f;
    for (auto& p : m_worldPickups) {
        if (!p.available || p.kind != WorldPickupKind::DroppedWeapon || p.weaponId.empty()) continue;
        const float d = glm::length(glm::vec2(aPos.x - p.position.x, aPos.z - p.position.z));
        if (d <= bestDist && std::abs(aPos.y - p.position.y) <= 1.9f) {
            bestDist = d;
            best = &p;
        }
    }
    if (!best) return false;
    const auto* def = m_weaponDb->Find(best->weaponId);
    if (!def) return false;

    const uint8_t targetSlot = (def->category == gameplay::weapons::WeaponCategory::Pistol) ? 1u : 0u;
    if (actor.activeSlot < 3) {
        actor.slotWeapons[actor.activeSlot] = actor.weapon;
    }
    gameplay::weapons::WeaponInstance replaced = actor.slotWeapons[targetSlot];
    const std::string pickedWeaponName = best->displayName.empty() ? def->displayName : best->displayName;
    const uint32_t pickedMag = best->ammoInMag;
    const uint32_t pickedRes = best->reserveAmmo;
    best->available = false;

    auto modified = m_attachmentDb
        ? m_attachmentDb->ApplyToWeapon(*def, actor.equippedAttachments)
        : *def;
    if (actor.operatorReloadMult > 0.01f) {
        modified.reloadTimeSec /= actor.operatorReloadMult;
    }
    actor.slotWeapons[targetSlot].Initialize(modified);
    actor.slotWeapons[targetSlot].SetAmmo(pickedMag, pickedRes);
    actor.activeSlot = targetSlot;
    actor.weapon = actor.slotWeapons[targetSlot];
    actor.weapon.StartEquip();

    if (replaced.Def().category != gameplay::weapons::WeaponCategory::Melee && !replaced.Def().id.empty()) {
        SpawnWeaponDropAt(aPos + actor.controller.PlanarForward() * 0.55f, replaced);
    }
    EmitActorPickupNotice(actor, WorldPickupKind::DroppedWeapon, "EQUIPPED " + pickedWeaponName, 2.0f);
    m_audioEvents.push_back(GameplayAudioEvent{
        GameplayAudioEventType::Pickup, def->category, aPos, IsLocalActorId(actor.actorId), false, 0, actor.actorId
    });
    return true;
}

void LocalMatchSession::StepWorldPickups(float fixedDt) {
    if (m_localPickupNotice.timer > 0.0f) {
        m_localPickupNotice.timer = std::max(0.0f, m_localPickupNotice.timer - fixedDt);
    }
    for (auto& prop : m_destructibles) {
        if (prop.destroyed || prop.kind != DestructiblePropState::Kind::SecurityCamera) continue;
        prop.sensorAccum += fixedDt;
        if (prop.sensorAccum < 1.8f) continue;
        prop.sensorAccum = 0.0f;
        for (auto& candidate : m_actors) {
            if (!candidate->combat.alive || candidate->cloakTimer > 0.0f) continue;
            if ((candidate->perkMask & PerkBits::kColdBlooded) != 0) continue;
            if (glm::length(candidate->controller.Position() - prop.position) <= 15.0f &&
                candidate->controller.PlanarSpeed() > 1.2f) {
                candidate->sensorRevealTimer = std::max(candidate->sensorRevealTimer, 1.6f);
            }
        }
    }
    for (auto it = m_worldPickups.begin(); it != m_worldPickups.end();) {
        auto& p = *it;
        if (!p.available) {
            if (p.oneShotDrop) {
                it = m_worldPickups.erase(it);
                continue;
            }
            p.respawnTimer = std::max(0.0f, p.respawnTimer - fixedDt);
            if (p.respawnTimer <= 0.0f) {
                p.available = true;
            }
            ++it;
            continue;
        }
        if (p.kind == WorldPickupKind::DroppedWeapon) {
            ++it;
            continue;
        }
        const auto* pDef = m_pickupDb.FindByKind(static_cast<uint8_t>(p.kind));
        const float pickupRadius = pDef ? pDef->radiusMeters : 1.55f;
        const float respawnSec = pDef ? pDef->respawnSec : 16.0f;
        bool erased = false;
        for (auto& actor : m_actors) {
            if (!actor->combat.alive) continue;
            const glm::vec3 aPos = actor->controller.Position();
            const glm::vec2 d(aPos.x - p.position.x, aPos.z - p.position.z);
            if (glm::length(d) > pickupRadius || std::abs(aPos.y - p.position.y) > 1.9f) continue;

            bool consumed = false;
            std::string notice;
            switch (p.kind) {
            case WorldPickupKind::Medkit: {
                const float healAmt = pDef ? pDef->healAmount : 45.0f;
                if (actor->combat.health < actor->combat.maxHealth) {
                    actor->combat.health = std::min(actor->combat.maxHealth, actor->combat.health + healAmt);
                    consumed = true;
                    notice = "+" + std::to_string(static_cast<int>(healAmt)) + " HEALTH  MEDKIT";
                }
                break;
            }
            case WorldPickupKind::ArmorPlate: {
                const float armorAmt = pDef ? pDef->armorAmount : 35.0f;
                if (actor->combat.armor < actor->combat.maxArmor) {
                    actor->combat.armor = std::min(actor->combat.maxArmor, actor->combat.armor + armorAmt);
                    consumed = true;
                    notice = "+" + std::to_string(static_cast<int>(armorAmt)) + " ARMOR  BALLISTIC PLATE";
                } else if (actor->spareArmorPlates < 3) {
                    ++actor->spareArmorPlates;
                    consumed = true;
                    notice = "+1 SPARE ARMOR PLATE [X]";
                }
                break;
            }
            case WorldPickupKind::AmmoCrate:
                if (actor->weapon.Def().reserveAmmoMax > 0) {
                    actor->weapon.Initialize(actor->weapon.Def());
                    consumed = true;
                    notice = "AMMO CRATE  MAG & RESERVE FULL";
                }
                break;
            case WorldPickupKind::FragSatchel:
                if (actor->throwableCounts[0] < 3) {
                    ++actor->throwableCounts[0];
                    actor->grenadesRemaining = actor->throwableCounts[0];
                    consumed = true;
                    notice = "+1 M67 FRAG GRENADE";
                }
                break;
            case WorldPickupKind::Overdrive:
                actor->combat.health = std::min(actor->combat.maxHealth, actor->combat.health + (pDef ? pDef->healAmount : 20.0f));
                actor->combat.armor = std::min(actor->combat.maxArmor, actor->combat.armor + (pDef ? pDef->armorAmount : 20.0f));
                consumed = true;
                notice = "OVERDRIVE STIM  +HP / +ARMOR";
                break;
            case WorldPickupKind::SmokeCanister:
                if (actor->throwableCounts[1] < 3) {
                    ++actor->throwableCounts[1];
                    consumed = true;
                    notice = "+1 M18 SMOKE GRENADE [T]";
                }
                break;
            case WorldPickupKind::FlashCanister:
                if (actor->throwableCounts[2] < 3) {
                    ++actor->throwableCounts[2];
                    consumed = true;
                    notice = "+1 M84 FLASHBANG [T]";
                }
                break;
            case WorldPickupKind::CashBundle: {
                const int32_t cashAmt = (pDef && pDef->creditsAmount > 0) ? pDef->creditsAmount : 200;
                actor->credits = std::min(16000, actor->credits + cashAmt);
                if (m_mode.id == "kill_confirmed" && actor->teamId < 2) {
                    ++m_teamScores[actor->teamId];
                    actor->score += 50;
                    notice = "KILL CONFIRMED +1  (+$" + std::to_string(cashAmt) + ")";
                } else {
                    notice = "+$" + std::to_string(cashAmt) + " TACTICAL BOUNTY";
                }
                consumed = true;
                break;
            }
            case WorldPickupKind::StimShot: {
                const float heal = pDef ? pDef->healAmount : 35.0f;
                const float dur = (pDef && pDef->durationSec > 0.1f) ? pDef->durationSec : 6.5f;
                actor->combat.health = std::min(actor->combat.maxHealth, actor->combat.health + heal);
                actor->stimOverdriveTimer = std::max(actor->stimOverdriveTimer, dur);
                actor->flowMomentum = std::min(1.0f, actor->flowMomentum + 0.35f);
                actor->flowDecayDelayTimer = 3.0f;
                consumed = true;
                notice = "STIM SHOT  (+SPEED / REGEN)";
                break;
            }
            }

            if (consumed) {
                p.available = false;
                p.respawnTimer = respawnSec;
                if (!actor->isBot) {
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::Pickup, actor->weapon.Def().category, p.position,
                        IsLocalActorId(actor->actorId), false, 0, actor->actorId
                    });
                    EmitActorPickupNotice(*actor, p.kind, notice, 2.1f);
                }
                if (p.oneShotDrop) {
                    it = m_worldPickups.erase(it);
                    erased = true;
                }
                break;
            }
        }
        if (!erased) ++it;
    }
}

} // namespace gameplay::game_modes
