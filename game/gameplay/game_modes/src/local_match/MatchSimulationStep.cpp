#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "local_match/LocalMatchTags.hpp"
#include "engine/ecs/Components.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::game_modes {

using detail::ExtractStaticSurfaceType;
using detail::MakePropKey;

void LocalMatchSession::Step(float fixedDt) {
    ++m_simTick;
    m_combat.UpdateTimers(fixedDt);

    if (m_localHitNotice.timer > 0.0f) {
        m_localHitNotice.timer = std::max(0.0f, m_localHitNotice.timer - fixedDt);
    }
    for (auto pIt = m_damagePopups.begin(); pIt != m_damagePopups.end();) {
        pIt->ageSec += fixedDt;
        if (pIt->ageSec >= pIt->maxAgeSec) {
            pIt = m_damagePopups.erase(pIt);
        } else {
            ++pIt;
        }
    }
    if (m_localPickupNotice.timer > 0.0f) {
        m_localPickupNotice.timer = std::max(0.0f, m_localPickupNotice.timer - fixedDt);
    }
    if (m_multiKillWindowTimer > 0.0f) {
        m_multiKillWindowTimer = std::max(0.0f, m_multiKillWindowTimer - fixedDt);
        if (m_multiKillWindowTimer <= 0.0f) {
            m_multiKillCount = 0;
        }
    }
    if (m_bannerTimer > 0.0f) {
        m_bannerTimer = std::max(0.0f, m_bannerTimer - fixedDt);
    }
    if (m_tacticalPing.active) {
        m_tacticalPing.remainingSec = std::max(0.0f, m_tacticalPing.remainingSec - fixedDt);
        if (m_tacticalPing.remainingSec <= 0.0f) {
            m_tacticalPing.active = false;
        }
    }

    if (m_phase == MatchPhase::Finished) return;

    m_remainingTimeSec = std::max(0.0f, m_remainingTimeSec - fixedDt);
    m_buyPhaseRemainingSec = std::max(0.0f, m_buyPhaseRemainingSec - fixedDt);
    m_roundFreezeRemainingSec = std::max(0.0f, m_roundFreezeRemainingSec - fixedDt);
    m_blackoutRemainingSec = std::max(0.0f, m_blackoutRemainingSec - fixedDt);
    m_powerSwitchCooldownSec = std::max(0.0f, m_powerSwitchCooldownSec - fixedDt);
    m_weatherSquallRemainingSec = std::max(0.0f, m_weatherSquallRemainingSec - fixedDt);

    // Dynamic map weather squall (Sandstorm on desert_outpost, Blizzard on arctic_outpost, Squall elsewhere)
    if (!m_weatherSquallTriggered && !IsFiringRange() && m_mode.durationSeconds > 20.0f &&
        m_remainingTimeSec <= m_mode.durationSeconds * 0.62f) {
        m_weatherSquallTriggered = true;
        m_weatherSquallRemainingSec = 22.0f;
        if (m_mapConfig.id == "desert_outpost") {
            m_weatherSquallKind = 1u;
            m_bannerText = "DESERT SANDSTORM INBOUND  //  REDUCED VISIBILITY";
        } else if (m_mapConfig.id == "arctic_outpost") {
            m_weatherSquallKind = 2u;
            m_bannerText = "ARCTIC BLIZZARD INBOUND  //  WHITEOUT WARNING";
        } else {
            m_weatherSquallKind = 3u;
            m_bannerText = "HEAVY STORM SQUALL  //  TACTICAL VISIBILITY DROP";
        }
        m_bannerTimer = 3.0f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::WaveStart, gameplay::weapons::WeaponCategory::AssaultRifle,
            glm::vec3(0.0f), true, false
        });
    }

    // Mid-match dynamic event: a high-value supply drop pulls teams to one spot.
    if (!m_dynamicEventFired && m_mode.durationSeconds > 30.0f &&
        m_remainingTimeSec <= m_mode.durationSeconds * 0.5f) {
        m_dynamicEventFired = true;
        const glm::vec3 center = (m_mapConfig.boundsMin + m_mapConfig.boundsMax) * 0.5f;
        const glm::vec3 span = m_mapConfig.boundsMax - m_mapConfig.boundsMin;
        const float jitter = static_cast<float>((m_simTick % 17u) - 8u) * 0.06f;
        SpawnCashDropAt(center + glm::vec3(span.x * jitter, 0.0f, span.z * -jitter));
        SpawnCashDropAt(center + glm::vec3(span.x * -jitter, 0.0f, span.z * jitter));
        m_bannerText = "SUPPLY DROP INBOUND  //  PUSH THE OBJECTIVE";
        m_bannerTimer = 3.0f;
        m_audioEvents.push_back(GameplayAudioEvent{
            GameplayAudioEventType::WaveStart,
            gameplay::weapons::WeaponCategory::AssaultRifle,
            center, true, false
        });
    }

    if (m_scorestreaks.uavRemainingSec > 0.0f) {
        m_scorestreaks.uavRemainingSec = std::max(0.0f, m_scorestreaks.uavRemainingSec - fixedDt);
    }
    for (int t = 0; t < 2; ++t) {
        if (m_teamUavRemainingSec[t] > 0.0f) {
            m_teamUavRemainingSec[t] = std::max(0.0f, m_teamUavRemainingSec[t] - fixedDt);
        }
    }
    if (m_reconDroneActive) {
        m_reconDroneRemainingSec -= fixedDt;
        m_scorestreaks.reconDroneRemainingSec = std::max(0.0f, m_reconDroneRemainingSec);
        if (m_reconDroneRemainingSec <= 0.0f) {
            m_reconDroneActive = false;
            m_reconDroneRemainingSec = 0.0f;
            m_scorestreaks.reconDroneRemainingSec = 0.0f;
        } else {
            const glm::vec3 center = (m_mapConfig.boundsMin + m_mapConfig.boundsMax) * 0.5f;
            const float orbitR = std::max(6.0f, (m_mapConfig.boundsMax.x - m_mapConfig.boundsMin.x) * 0.28f);
            const float tSec = static_cast<float>(m_simTick) * (1.0f / 60.0f);
            const float ang = tSec * 0.72f;
            const glm::vec3 prevPos = m_reconDronePos;
            m_reconDronePos = glm::vec3(center.x + std::cos(ang) * orbitR, 7.2f + std::sin(tSec * 2.0f) * 0.45f, center.z + std::sin(ang) * orbitR);
            const glm::vec3 vel = m_reconDronePos - prevPos;
            if (glm::length(glm::vec2(vel.x, vel.z)) > 1e-4f) {
                m_reconDroneYawDeg = glm::degrees(std::atan2(vel.x, vel.z));
            }
            m_reconDroneScanAccum += fixedDt;
            if (m_reconDroneScanAccum >= 1.25f) {
                m_reconDroneScanAccum = 0.0f;
                for (auto& candidate : m_actors) {
                    if (!candidate->combat.alive || candidate->cloakTimer > 0.0f) continue;
                    if ((candidate->perkMask & PerkBits::kColdBlooded) != 0) continue;
                    if (candidate->actorId == m_reconDroneOwnerId) continue;
                    if (m_mode.teamBased && candidate->teamId == m_reconDroneTeam && m_reconDroneTeam < 2) continue;
                    if (glm::length(glm::vec2(candidate->controller.Position().x - m_reconDronePos.x,
                                              candidate->controller.Position().z - m_reconDronePos.z)) <= 26.0f) {
                        candidate->sensorRevealTimer = std::max(candidate->sensorRevealTimer, 1.8f);
                    }
                }
            }
        }
    }

    std::vector<gameplay::ai::PerceivedTarget> perceptionTargets;
    perceptionTargets.reserve(m_actors.size() + 4);
    for (const auto& a : m_actors) {
        if (!a->combat.alive) continue;
        perceptionTargets.push_back(gameplay::ai::PerceivedTarget{
            a->actorId,
            a->teamId,
            a->controller.Position(),
            a->controller.Position() + glm::vec3(0.0f, a->controller.CurrentEyeHeight(), 0.0f),
            a->recentFireTimer > 0.0f,
            a->cloakTimer > 0.0f
        });
    }
    // Active decoy grenades project synthetic gunfire targets to lure bots away from real players.
    uint32_t decoyTargetId = 900000u;
    for (const auto& hz : m_hazards) {
        if (hz.kind != ActiveHazardZone::Kind::Decoy) continue;
        perceptionTargets.push_back(gameplay::ai::PerceivedTarget{
            decoyTargetId++,
            hz.ownerTeam,
            hz.position,
            hz.position + glm::vec3(0.0f, 1.0f, 0.0f),
            true
        });
    }

    m_pendingRecoilPitch = 0.0f;
    m_pendingRecoilYaw = 0.0f;

    bool hasActiveSmoke = false;
    for (const auto& hz : m_hazards) {
        if (hz.kind == ActiveHazardZone::Kind::Smoke) {
            hasActiveSmoke = true;
            break;
        }
    }
    std::vector<gameplay::ai::PerceivedTarget> botFilteredTargets;

    for (auto& actor : m_actors) {
        actor->spawnElapsedSec += fixedDt;
        actor->pendingRecoilPitch = 0.0f;
        actor->pendingRecoilYaw = 0.0f;
        if (actor->lastHitNotice.timer > 0.0f) {
            actor->lastHitNotice.timer = std::max(0.0f, actor->lastHitNotice.timer - fixedDt);
        }
        if (actor->lastPickupNotice.timer > 0.0f) {
            actor->lastPickupNotice.timer = std::max(0.0f, actor->lastPickupNotice.timer - fixedDt);
        }
        for (auto pIt = actor->damagePopups.begin(); pIt != actor->damagePopups.end();) {
            pIt->ageSec += fixedDt;
            if (pIt->ageSec >= pIt->maxAgeSec) pIt = actor->damagePopups.erase(pIt);
            else ++pIt;
        }
        if (actor->uavPersonalRemainingSec > 0.0f) {
            actor->uavPersonalRemainingSec = std::max(0.0f, actor->uavPersonalRemainingSec - fixedDt);
        }
        if (actor->abilityCooldown > 0.0f) {
            actor->abilityCooldown = std::max(0.0f, actor->abilityCooldown - fixedDt);
        }
        if (actor->abilityActiveTimer > 0.0f) {
            actor->abilityActiveTimer = std::max(0.0f, actor->abilityActiveTimer - fixedDt);
        }
        if (actor->abilityShieldTimer > 0.0f) {
            actor->abilityShieldTimer = std::max(0.0f, actor->abilityShieldTimer - fixedDt);
            if (actor->abilityShieldTimer <= 0.0f) {
                actor->hasBallisticShield = false;
                actor->ballisticShieldHp = 0.0f;
            }
        }
        if (actor->cloakTimer > 0.0f) {
            actor->cloakTimer = std::max(0.0f, actor->cloakTimer - fixedDt);
        }
        if (actor->corrosiveSlowTimer > 0.0f) {
            actor->corrosiveSlowTimer = std::max(0.0f, actor->corrosiveSlowTimer - fixedDt);
        }
        if (actor->empDisruptedTimer > 0.0f) {
            actor->empDisruptedTimer = std::max(0.0f, actor->empDisruptedTimer - fixedDt);
        }
        if (actor->stimOverdriveTimer > 0.0f) {
            actor->stimOverdriveTimer = std::max(0.0f, actor->stimOverdriveTimer - fixedDt);
            if (actor->combat.alive && !actor->combat.downed) {
                const auto* stimDef = m_pickupDb.FindByKind(static_cast<uint8_t>(WorldPickupKind::StimShot));
                const float regenRate = stimDef ? stimDef->regenPerSec : 8.5f;
                actor->combat.health = std::min(actor->combat.maxHealth, actor->combat.health + regenRate * fixedDt);
            }
        }
        if (actor->killstreak >= 3 && actor->combat.alive && !actor->combat.downed) {
            actor->combat.health = std::min(actor->combat.maxHealth, actor->combat.health + 3.5f * fixedDt);
        }
        if (actor->isInfected && actor->combat.alive && actor->combat.recentDamageIndicatorTimer <= 0.0f &&
            actor->combat.health < actor->combat.maxHealth) {
            actor->combat.health = std::min(actor->combat.maxHealth, actor->combat.health + 10.0f * fixedDt);
        }
        if (actor->sensorRevealTimer > 0.0f) {
            actor->sensorRevealTimer = std::max(0.0f, actor->sensorRevealTimer - fixedDt);
        }
        if (actor->flowDecayDelayTimer > 0.0f) {
            actor->flowDecayDelayTimer = std::max(0.0f, actor->flowDecayDelayTimer - fixedDt);
        } else if (actor->flowMomentum > 0.0f) {
            actor->flowMomentum = std::max(0.0f, actor->flowMomentum - 0.22f * fixedDt);
        }
        if (actor->flashBlindTimer > 0.0f) {
            actor->flashBlindTimer = std::max(0.0f, actor->flashBlindTimer - fixedDt);
        }
        if (actor->combat.spawnProtectionTimer > 0.0f) {
            actor->combat.spawnProtectionTimer = std::max(0.0f, actor->combat.spawnProtectionTimer - fixedDt);
        }
        if (actor->combat.recentDamageIndicatorTimer > 0.0f) {
            actor->combat.recentDamageIndicatorTimer = std::max(0.0f, actor->combat.recentDamageIndicatorTimer - fixedDt);
        }
        if (actor->combat.suppressionTimer > 0.0f) {
            actor->combat.suppressionTimer = std::max(0.0f, actor->combat.suppressionTimer - fixedDt);
            if (actor->combat.suppressionTimer <= 0.0f) {
                actor->combat.suppressionStrength = 0.0f;
            }
        }
        if (actor->recentFireTimer > 0.0f) {
            actor->recentFireTimer = std::max(0.0f, actor->recentFireTimer - fixedDt);
        }
        if (actor->empDisruptedTimer > 0.0f) {
            actor->tacticalBatteryLocked = true;
            actor->tacticalBattery = std::min(actor->tacticalBattery, 0.05f);
        } else if (actor->batteryDrainRate > 0.001f && !actor->tacticalBatteryLocked) {
            actor->tacticalBattery = std::max(0.0f, actor->tacticalBattery - actor->batteryDrainRate * fixedDt);
            if (actor->tacticalBattery <= 0.001f) {
                actor->tacticalBatteryLocked = true;
            }
        } else if (actor->tacticalBattery < 1.0f) {
            actor->tacticalBattery = std::min(1.0f, actor->tacticalBattery + 0.11f * fixedDt);
            if (actor->tacticalBattery >= 0.18f) {
                actor->tacticalBatteryLocked = false;
            }
        } else {
            actor->tacticalBatteryLocked = false;
        }
        StepDownedAndRevive(*actor, fixedDt);

        if (!actor->combat.alive) {
            actor->deathElapsedSec += fixedDt;
            if (!IsRoundBasedMode() &&
                !(m_mode.id == "wave_survival" && actor->teamId == 1) &&
                !(m_mode.id == "one_in_chamber" && actor->livesRemaining <= 0)) {
                actor->respawnTimer -= fixedDt;
                if (actor->respawnTimer <= 0.0f) {
                    SpawnActor(*actor);
                }
            }
            continue;
        }

        if (auto* xform = m_ecsWorld.Registry().try_get<engine::ecs::TransformComponent>(actor->entity)) {
            xform->CapturePrevious();
        }

        engine::input::PlayerInputCmd cmd{};
        if (!actor->isBot) {
            cmd = actor->pendingInput;
            // Consume edge triggers and frame look deltas after sampling this tick's command
            actor->pendingInput.jumpPressed = false;
            actor->pendingInput.firePressed = false;
            actor->pendingInput.reloadPressed = false;
            actor->pendingInput.throwGrenadePressed = false;
            actor->pendingInput.cycleThrowablePressed = false;
            actor->pendingInput.useEquipmentPressed = false;
            actor->pendingInput.meleePressed = false;
            actor->pendingInput.abilityPressed = false;
            actor->pendingInput.interactPressed = false;
            actor->pendingInput.pingPressed = false;
            actor->pendingInput.deployGadgetPressed = false;
            actor->pendingInput.fireModeTogglePressed = false;
            actor->pendingInput.dropWeaponPressed = false;
            actor->pendingInput.scorestreakSlot = 0;
            actor->pendingInput.squadOrderSlot = 0;
            actor->pendingInput.quickChatSlot = 0;
            actor->pendingInput.weaponSlot = 0;
            actor->pendingInput.weaponCycleDelta = 0;
            actor->pendingInput.lookYawDelta = 0.0f;
            actor->pendingInput.lookPitchDelta = 0.0f;
            if (IsLocalActorId(actor->actorId)) {
                m_pendingLocalInput = actor->pendingInput;
            }

            actor->leanAlpha += (std::clamp(cmd.leanInput, -1.0f, 1.0f) - actor->leanAlpha) * std::min(1.0f, fixedDt * 14.0f);

            if (cmd.weaponSlot >= 1 && cmd.weaponSlot <= 3) {
                SwitchLoadoutSlot(*actor, static_cast<uint8_t>(cmd.weaponSlot - 1));
            } else if (cmd.weaponSlot >= 4 && cmd.weaponSlot <= 9) {
                actor->selectedThrowable = static_cast<uint8_t>(cmd.weaponSlot - 4);
                static constexpr const char* kThrowNames[6] = {
                    "M67 FRAG", "M18 SMOKE", "M84 FLASH", "THERMITE", "M84 DECOY", "M9 EMP"
                };
                const auto* tDef = m_throwableDb ? m_throwableDb->FindByKind(actor->selectedThrowable) : nullptr;
                const std::string tName = tDef ? tDef->name : kThrowNames[actor->selectedThrowable];
                EmitActorPickupNotice(
                    *actor,
                    WorldPickupKind::FragSatchel,
                    "UTILITY [G]: " + tName + " (" + std::to_string(actor->throwableCounts[actor->selectedThrowable]) + ")",
                    1.2f);
            } else if (cmd.weaponCycleDelta != 0) {
                const int nextSlot = (static_cast<int>(actor->activeSlot) + 3 + (cmd.weaponCycleDelta > 0 ? 1 : -1)) % 3;
                SwitchLoadoutSlot(*actor, static_cast<uint8_t>(nextSlot));
            }
            if (cmd.cycleThrowablePressed) {
                CycleThrowableForActor(*actor);
            }
            if (cmd.useEquipmentPressed) {
                TryUseArmorPlateForActor(*actor);
            }
            if (cmd.deployGadgetPressed) {
                TryDeployGadgetForActor(*actor);
            }
            if (cmd.fireModeTogglePressed && actor->weapon.CanCycleFireMode()) {
                const auto newMode = actor->weapon.CycleFireMode();
                if (actor->activeSlot < 3) {
                    actor->slotWeapons[actor->activeSlot] = actor->weapon;
                }
                const char* mLbl = (newMode == gameplay::weapons::FireMode::Auto)
                    ? "AUTO"
                    : ((newMode == gameplay::weapons::FireMode::Burst) ? "BURST" : "SEMI");
                EmitActorPickupNotice(*actor, WorldPickupKind::AmmoCrate, std::string("FIRE MODE: ") + mLbl, 1.4f);
            }
            if (cmd.dropWeaponPressed && m_mode.id != "one_in_chamber" && m_mode.id != "gungame" &&
                !actor->isInfected && actor->activeSlot < 2) {
                SpawnWeaponDropAt(actor->controller.Position() + actor->controller.PlanarForward() * 0.85f, actor->weapon);
                const uint8_t nextSlot = (actor->activeSlot == 0) ? 1u : 2u;
                actor->activeSlot = nextSlot;
                actor->weapon = actor->slotWeapons[nextSlot];
                actor->weapon.StartEquip();
            }
            if (cmd.scorestreakSlot > 0) {
                ActivateScorestreakForActor(*actor, cmd.scorestreakSlot);
            }
            if (cmd.squadOrderSlot >= 1 && cmd.squadOrderSlot <= 4) {
                IssueSquadOrderForActor(*actor, static_cast<gameplay::ai::BotSquadOrder>(cmd.squadOrderSlot));
            }
            if (cmd.quickChatSlot >= 1 && cmd.quickChatSlot <= 6) {
                IssueQuickCalloutForActor(*actor, cmd.quickChatSlot);
                cmd.pingPressed = false;
            } else if (cmd.pingPressed) {
                const glm::vec3 eyePos = actor->controller.Position() + glm::vec3(0.0f, actor->controller.CurrentEyeHeight(), 0.0f);
                const uint32_t pingMask =
                    (1u << engine::physics::Layers::StaticWorld) |
                    (1u << engine::physics::Layers::DynamicProp) |
                    (1u << engine::physics::Layers::PlayerHitbox);
                const auto pHit = m_physics.Raycast(eyePos, actor->controller.ViewForward(), 140.0f, pingMask);
                if (pHit.hit) {
                    gameplay::combat::HitboxRef hb{};
                    const bool hitEnemy = m_combat.LookupHitbox(pHit.userData, hb) && hb.actorId != actor->actorId;
                    m_tacticalPing.active = true;
                    m_tacticalPing.isEnemySpot = hitEnemy;
                    m_tacticalPing.position = pHit.point + glm::vec3(0.0f, 0.25f, 0.0f);
                    m_tacticalPing.remainingSec = 7.0f;
                    m_tacticalPing.label = hitEnemy ? "ENEMY SPOTTED" : "MOVE / TARGET";
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::Ping, actor->weapon.Def().category, pHit.point,
                        IsLocalActorId(actor->actorId), false, 0, actor->actorId
                    });
                    for (auto& a : m_actors) {
                        if (a->isBot && a->botBrain && m_mode.teamBased && a->teamId == actor->teamId) {
                            a->botBrain->SetSquadOrder(gameplay::ai::BotSquadOrder::RushObjective, m_tacticalPing.position);
                        }
                    }
                }
            }
            // Hold F next to a downed teammate to revive them.
            bool revivingTeammate = false;
            if (cmd.interactHeld && IsReviveEnabled()) {
                for (auto& teammate : m_actors) {
                    SimActor* downedMate = teammate.get();
                    if (!downedMate->combat.alive || !downedMate->combat.downed) continue;
                    if (!m_mode.teamBased || downedMate->teamId != actor->teamId) continue;
                    const glm::vec3 delta = downedMate->controller.Position() - actor->controller.Position();
                    if (glm::length(glm::vec2(delta.x, delta.z)) > 2.2f || std::abs(delta.y) > 1.8f) continue;
                    const float reviveRate = 0.55f * std::max(0.25f, actor->operatorReviveSpeedMult) *
                        (actor->abilityActiveTimer > 0.0f ? 1.75f : 1.0f);
                    if (gameplay::combat::CombatSystem::AdvanceRevive(downedMate->combat, fixedDt, reviveRate)) {
                        if (actor->operatorAbility == 3u) { // Vanguard Field Medic passive heal
                            actor->combat.health = std::min(actor->combat.maxHealth, actor->combat.health + 20.0f);
                            downedMate->combat.health = std::min(downedMate->combat.maxHealth, downedMate->combat.health + 20.0f);
                        }
                        m_bannerText = "TEAMMATE REVIVED";
                        m_bannerTimer = 1.6f;
                        m_audioEvents.push_back(GameplayAudioEvent{
                            GameplayAudioEventType::Pickup, actor->weapon.Def().category,
                            downedMate->controller.Position(), IsLocalActorId(actor->actorId), false, 0, actor->actorId
                        });
                    }
                    revivingTeammate = true;
                }
            }
            if (cmd.meleePressed) {
                TryMeleeOrFinisher(*actor, true);
            }
            if (cmd.abilityPressed) {
                TryActivateAbility(*actor);
            }
            if (cmd.interactPressed && !revivingTeammate) {
                if (!TryDetonateC4ForActor(*actor) && !TrySwapDroppedWeapon(*actor) && !TryUseArenaInteractables(*actor)) {
                    // Toggle nearby blast door [F]
                    bool toggledDoor = false;
                    for (auto& p : m_destructibles) {
                        if (p.kind == DestructiblePropState::Kind::BunkerDoor &&
                            glm::length(actor->controller.Position() - p.basePosition) < 3.2f) {
                            p.doorOpen = !p.doorOpen;
                            if (!p.bodyId.IsInvalid()) {
                                m_physics.DestroyBody(p.bodyId);
                                p.bodyId = JPH::BodyID();
                            }
                            p.position = p.basePosition + glm::vec3(0.0f, p.doorOpen ? 2.4f : 0.0f, 0.0f);
                            p.bodyId = m_physics.CreateBoxBody(
                                p.halfExtents, p.position, glm::quat(1.0f, 0.0f, 0.0f, 0.0f),
                                engine::physics::Layers::DynamicProp, true, MakePropKey(p.id));
                            toggledDoor = true;
                            m_audioEvents.push_back(GameplayAudioEvent{
                                GameplayAudioEventType::DoorMove, gameplay::weapons::WeaponCategory::AssaultRifle,
                                p.position, IsLocalActorId(actor->actorId), false,
                                static_cast<uint8_t>(p.doorOpen ? 0u : 1u), actor->actorId
                            });
                            break;
                        }
                    }
                    if (!toggledDoor && actor->c4Charges > 0 && m_mode.id != "snd") {
                        TryPlantC4ForActor(*actor);
                    } else if (!toggledDoor && IsFiringRange() && IsLocalActorId(actor->actorId)) {
                        ResetFiringRangeTelemetry();
                        EmitActorPickupNotice(*actor, WorldPickupKind::AmmoCrate, "FIRING RANGE RESET  //  TARGETS UPRIGHT", 1.5f);
                    }
                }
            }

            // Cookable grenade [Hold G] while preserving single-tick throwGrenadePressed compatibility
            if (cmd.throwGrenadePressed) {
                const uint8_t selKind = std::min<uint8_t>(actor->selectedThrowable, 5);
                if (cmd.throwGrenadeHeld && actor->throwableCounts[selKind] > 0) {
                    const auto* tDef = m_throwableDb ? m_throwableDb->FindByKind(selKind) : nullptr;
                    actor->isCookingGrenade = true;
                    actor->grenadeCookTimer = 0.0f;
                    actor->grenadeCookFuseSec = tDef ? tDef->fuseSec
                        : (selKind == 2 ? 1.0f : (selKind == 1 ? 1.15f : 2.2f));
                } else {
                    ThrowQuickGrenade(*actor, 0.0f);
                }
            } else if (actor->isCookingGrenade) {
                if (cmd.throwGrenadeHeld) {
                    actor->grenadeCookTimer += fixedDt;
                    if (actor->grenadeCookTimer >= actor->grenadeCookFuseSec - 0.1f) {
                        actor->isCookingGrenade = false;
                        ThrowQuickGrenade(*actor, actor->grenadeCookTimer);
                        actor->grenadeCookTimer = 0.0f;
                    }
                } else {
                    const float cooked = actor->grenadeCookTimer;
                    actor->isCookingGrenade = false;
                    actor->grenadeCookTimer = 0.0f;
                    ThrowQuickGrenade(*actor, cooked);
                }
            }
            actor->isAds = cmd.adsHeld && !actor->weapon.IsReloading();
            if (IsLocalActorId(actor->actorId)) {
                m_localIsAds = actor->isAds;
            }
        } else if (actor->botBrain) {
            gameplay::ai::BotSelfState self;
            self.actorId = actor->actorId;
            self.teamId = actor->teamId;
            self.position = actor->controller.Position();
            self.eyePosition = self.position + glm::vec3(0.0f, actor->controller.CurrentEyeHeight(), 0.0f);
            self.currentYawDeg = actor->controller.YawDeg();
            self.currentPitchDeg = actor->controller.PitchDeg();
            self.healthRatio = actor->combat.health / std::max(1.0f, actor->combat.maxHealth);
            self.suppression = gameplay::combat::CombatSystem::SuppressionIntensity(actor->combat);
            self.ammoInMag = actor->weapon.AmmoInMag();
            self.reserveAmmo = actor->weapon.ReserveAmmo();
            self.isReloading = actor->weapon.IsReloading();
            self.isMeleeWeapon = (actor->weapon.Def().category == gameplay::weapons::WeaponCategory::Melee);
            self.envVisibilityMult = (m_blackoutRemainingSec > 0.0f)
                ? 0.65f
                : ((m_weatherSquallRemainingSec > 0.0f) ? 0.72f : 1.0f);
            self.armorRatio = actor->combat.armor / std::max(1.0f, actor->combat.maxArmor);
            self.spareArmorPlates = actor->spareArmorPlates;
            self.abilityReady = (actor->abilityCooldown <= 0.0f && actor->operatorAbility != 0u &&
                actor->empDisruptedTimer <= 0.0f && !actor->isInfected);
            self.throwableCounts = actor->throwableCounts;
            if (IsReviveEnabled() && m_mode.teamBased) {
                float bestDownDist = 18.0f;
                for (const auto& mate : m_actors) {
                    if (mate->actorId == actor->actorId || mate->teamId != actor->teamId) continue;
                    if (!mate->combat.alive || !mate->combat.downed) continue;
                    const float d = glm::length(mate->controller.Position() - self.position);
                    if (d < bestDownDist) {
                        bestDownDist = d;
                        self.hasDownedAllyNearby = true;
                        self.downedAllyPos = mate->controller.Position();
                    }
                }
            }
            if (m_mode.id == "extraction") {
                if (m_flags[0].carrierActorId == actor->actorId && !m_domZones.empty()) {
                    self.hasObjectiveTarget = true;
                    self.objectiveTargetPos = m_domZones[m_hardpointIndex % m_domZones.size()].position;
                } else {
                    self.hasObjectiveTarget = true;
                    self.objectiveTargetPos = m_flags[0].worldPosition;
                }
            } else if (m_mode.id == "hardpoint" && !m_domZones.empty()) {
                self.hasObjectiveTarget = true;
                self.objectiveTargetPos = m_domZones[m_hardpointIndex % m_domZones.size()].position;
            } else if (m_mode.id == "domination" && !m_domZones.empty()) {
                for (const auto& z : m_domZones) {
                    if (z.ownerTeam != static_cast<int8_t>(actor->teamId)) {
                        self.hasObjectiveTarget = true;
                        self.objectiveTargetPos = z.position;
                        break;
                    }
                }
            } else if (m_mode.id == "ctf" && m_mode.teamBased) {
                const uint8_t targetIdx = (actor->teamId == 0) ? 1u : 0u;
                self.hasObjectiveTarget = true;
                self.objectiveTargetPos = m_flags[targetIdx].worldPosition;
            } else if (m_mode.id == "payload") {
                self.hasObjectiveTarget = true;
                self.objectiveTargetPos = m_flags[0].worldPosition;
            } else if (m_mode.id == "vip_escort") {
                if (actor->isVip && !m_domZones.empty()) {
                    self.hasObjectiveTarget = true;
                    self.objectiveTargetPos = m_domZones[0].position;
                } else {
                    self.hasObjectiveTarget = true;
                    self.objectiveTargetPos = m_flags[0].worldPosition;
                }
            } else if (m_mode.id == "gunfight") {
                self.hasObjectiveTarget = true;
                self.objectiveTargetPos = (m_flags[0].homePosition + m_flags[1].homePosition) * 0.5f;
            }
            {
                float bestPadDist = 16.0f;
                for (const auto& pad : m_jumpPads) {
                    const float d = glm::length(pad.position - self.position);
                    if (d < bestPadDist) {
                        bestPadDist = d;
                        self.hasJumpPad = true;
                        self.nearestJumpPadPos = pad.position;
                    }
                }
            }

            if (actor->flashBlindTimer > 0.35f) {
                cmd.moveForward = 0.25f;
                cmd.crouchHeld = true;
            } else {
                const std::vector<gameplay::ai::PerceivedTarget>* targetsForBot = &perceptionTargets;
                if (hasActiveSmoke || actor->empDisruptedTimer > 0.0f) {
                    botFilteredTargets.clear();
                    for (const auto& pt : perceptionTargets) {
                        if (pt.actorId == actor->actorId) continue;
                        if (actor->empDisruptedTimer > 0.0f && glm::length(pt.position - self.position) > 7.5f) {
                            continue;
                        }
                        if (!hasActiveSmoke || !LineBlockedBySmoke(self.eyePosition, pt.eyePosition)) {
                            botFilteredTargets.push_back(pt);
                        }
                    }
                    targetsForBot = &botFilteredTargets;
                }
                cmd = actor->botBrain->Think(
                    self,
                    *targetsForBot,
                    m_mapConfig.patrolWaypoints,
                    &m_navMesh,
                    &m_physics,
                    fixedDt);
                if (cmd.weaponSlot >= 4 && cmd.weaponSlot <= 9) {
                    actor->selectedThrowable = static_cast<uint8_t>(cmd.weaponSlot - 4);
                }
                if (cmd.throwGrenadePressed && actor->empDisruptedTimer <= 0.0f) {
                    ThrowQuickGrenade(*actor, 0.0f);
                }
                if (cmd.useEquipmentPressed) {
                    TryUseArmorPlateForActor(*actor);
                }
                if (cmd.abilityPressed && actor->empDisruptedTimer <= 0.0f) {
                    TryActivateAbility(*actor);
                }
                if (actor->empDisruptedTimer > 2.5f) {
                    cmd.fireHeld = false;
                    cmd.firePressed = false;
                }
                // Evade active Molotov fire pools
                for (const auto& hz : m_hazards) {
                    if (hz.kind == ActiveHazardZone::Kind::Fire &&
                        glm::length(self.position - hz.position) <= hz.radius + 1.2f) {
                        cmd.moveForward = 1.0f;
                        cmd.sprintHeld = true;
                        break;
                    }
                }
                // Bots revive downed squadmates instead of stepping over them.
                if (IsReviveEnabled()) {
                    for (auto& mate : m_actors) {
                        SimActor* downedMate = mate.get();
                        if (!downedMate->combat.alive || !downedMate->combat.downed) continue;
                        if (!m_mode.teamBased || downedMate->teamId != actor->teamId) continue;
                        const glm::vec3 delta = downedMate->controller.Position() - self.position;
                        const float dist = glm::length(glm::vec2(delta.x, delta.z));
                        if (dist > 2.2f) continue;
                        cmd.interactHeld = true;
                        cmd.moveForward = dist > 1.1f ? 0.35f : 0.0f;
                        const float reviveRate = 0.55f * std::max(0.25f, downedMate->operatorReviveSpeedMult) *
                            (actor->abilityActiveTimer > 0.0f ? 1.75f : 1.0f);
                        if (gameplay::combat::CombatSystem::AdvanceRevive(downedMate->combat, fixedDt, reviveRate)) {
                            m_bannerText = "SQUADMATE REVIVED";
                            m_bannerTimer = 1.5f;
                        }
                        break;
                    }
                }
            }
        }

        // Firing, reloading, cooking a grenade, or a downed state cancels tactical sprint.
        cmd.sprintBlocked = cmd.fireHeld || cmd.throwGrenadeHeld || cmd.firePressed ||
            actor->weapon.IsReloading() || actor->combat.downed;

        float actorSpeedMult = 1.0f + 0.14f * actor->flowMomentum;
        if (m_settings.mutatorSpeedScale != 1.0f) {
            actorSpeedMult *= std::clamp(m_settings.mutatorSpeedScale, 0.5f, 2.0f);
        } else if (HasMutator(m_activeMutatorFlags, MatchMutatorFlags::HyperSpeed)) {
            actorSpeedMult *= 1.38f;
        }
        if (actor->stimOverdriveTimer > 0.0f) {
            const auto* stimDef = m_pickupDb.FindByKind(static_cast<uint8_t>(WorldPickupKind::StimShot));
            actorSpeedMult *= (stimDef ? stimDef->speedMult : 1.18f);
        }
        if (actor->empDisruptedTimer > 0.0f) {
            actorSpeedMult *= 0.88f;
        }
        if (actor->corrosiveSlowTimer > 0.0f) {
            actorSpeedMult *= 0.78f;
        }
        actorSpeedMult *= actor->roleSpeedMult;
        if (m_mode.id == "extraction" && m_flags[0].carrierActorId == actor->actorId) {
            actorSpeedMult *= 0.86f;
        }
        if (m_roundFreezeRemainingSec > 0.0f) {
            cmd.moveForward = 0.0f;
            cmd.moveRight = 0.0f;
            cmd.sprintHeld = false;
            cmd.jumpPressed = false;
            cmd.jumpHeld = false;
            cmd.fireHeld = false;
            cmd.firePressed = false;
            actorSpeedMult = 0.0f;
        }
        actor->controller.SetSpeedMultiplier(actorSpeedMult);

        actor->jumpPadCooldown = std::max(0.0f, actor->jumpPadCooldown - fixedDt);
        if (actor->onZipline) {
            bool foundZip = false;
            for (const auto& z : m_ziplines) {
                if (z.id != actor->activeZiplineId) continue;
                foundZip = true;
                const float zLen = std::max(1.0f, glm::length(z.endPos - z.startPos));
                const float stepT = (12.5f / zLen) * fixedDt;
                actor->ziplineT += actor->ziplineForward ? stepT : -stepT;
                const glm::vec3 zPos = glm::mix(z.startPos, z.endPos, std::clamp(actor->ziplineT, 0.0f, 1.0f));
                actor->controller.SetPosition(zPos);
                if (cmd.jumpPressed || actor->ziplineT <= 0.0f || actor->ziplineT >= 1.0f) {
                    actor->onZipline = false;
                    if (cmd.jumpPressed) {
                        actor->controller.ApplyImpulse(glm::vec3(0.0f, 4.5f, 0.0f));
                    }
                }
                break;
            }
            if (!foundZip) {
                actor->onZipline = false;
            }
        }
        const auto simEv = actor->onZipline
            ? gameplay::player::CharacterSimEvents{}
            : actor->controller.Step(m_physics, cmd, fixedDt);
        const bool isLocalActor = IsLocalActorId(actor->actorId);
        if (!actor->onZipline && actor->jumpPadCooldown <= 0.0f) {
            const glm::vec3 curP = actor->controller.Position();
            for (const auto& pad : m_jumpPads) {
                const float d = glm::length(glm::vec2(curP.x - pad.position.x, curP.z - pad.position.z));
                if (d <= pad.radius && std::abs(curP.y - pad.position.y) <= 1.3f) {
                    actor->jumpPadCooldown = 0.85f;
                    actor->controller.ApplyImpulse(pad.launchVelocity);
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::Jump, actor->weapon.Def().category, curP,
                        isLocalActor, false, 0, actor->actorId
                    });
                    GameplayVfxEvent jumpVfx{};
                    jumpVfx.type = GameplayVfxType::ImpactSpark;
                    jumpVfx.start = pad.position + glm::vec3(0.0f, 0.15f, 0.0f);
                    jumpVfx.end = glm::vec3(0.0f, 1.0f, 0.0f);
                    jumpVfx.isLocal = isLocalActor;
                    jumpVfx.radius = 1.8f;
                    m_vfxEvents.push_back(jumpVfx);
                    break;
                }
            }
        }
        if (isLocalActor && (simEv.startedSlide || simEv.wallRunStarted || simEv.mantled || simEv.slideHopped)) {
            ++m_localTelemetry.traversalActs;
        }

        float flowGain = 0.0f;
        if (simEv.startedSlide) flowGain += 0.20f;
        if (simEv.wallJumped) flowGain += 0.24f;
        if (simEv.mantled) flowGain += 0.20f;
        if (simEv.slideHopped) flowGain += 0.22f;
        if (actor->controller.IsWallRunning()) flowGain += 0.32f * fixedDt;
        if (flowGain > 0.0f) {
            actor->flowMomentum = std::min(1.0f, actor->flowMomentum + flowGain);
            actor->flowDecayDelayTimer = 2.6f;
        }
        // Climbable perimeter catwalk ladders: step smoothly upward when holding W near a ladder
        if (cmd.moveForward > 0.25f) {
            for (const auto& lad : m_ladders) {
                const glm::vec3 curP = actor->controller.Position();
                const float horizDist = glm::length(glm::vec2(curP.x - lad.bottomPos.x, curP.z - lad.bottomPos.z));
                if (horizDist <= lad.radius && curP.y < lad.topPos.y + 0.15f) {
                    const float newY = std::min(lad.topPos.y, curP.y + 4.2f * fixedDt);
                    actor->controller.SetPosition(glm::vec3(curP.x, newY, curP.z));
                    break;
                }
            }
        }
        if (simEv.jumped) {
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Jump, actor->weapon.Def().category, actor->controller.Position(),
                isLocalActor, false, 0, actor->actorId
            });
        }
        if (simEv.footstepTriggered) {
            const bool stealthSilent = actor->operatorSilentMovement &&
                (actor->controller.IsCrouching() || actor->controller.IsProne() || actor->controller.IsWallRunning());
            if (!stealthSilent || isLocalActor) {
                uint8_t groundSurf = 0;
                const auto footHit = m_physics.Raycast(
                    actor->controller.Position() + glm::vec3(0.0f, 0.25f, 0.0f),
                    glm::vec3(0.0f, -1.0f, 0.0f),
                    0.75f,
                    (1u << engine::physics::Layers::StaticWorld) | (1u << engine::physics::Layers::DynamicProp));
                if (footHit.hit) {
                    groundSurf = ExtractStaticSurfaceType(footHit.userData);
                }
                if (!stealthSilent) {
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::Footstep, actor->weapon.Def().category, actor->controller.Position(),
                        isLocalActor, false, groundSurf, actor->actorId
                    });
                }
            }
        }
        if (simEv.startedSlide) {
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Slide, actor->weapon.Def().category, actor->controller.Position(),
                isLocalActor, false, 0, actor->actorId
            });
        }
        if (simEv.landed && simEv.landingImpactSpeed > 3.2f) {
            if (!actor->isBot) {
                actor->pendingLandingImpact = std::max(actor->pendingLandingImpact, simEv.landingImpactSpeed);
                if (isLocalActor) {
                    m_pendingLandingImpact = std::max(m_pendingLandingImpact, simEv.landingImpactSpeed);
                }
            }
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Land, actor->weapon.Def().category, actor->controller.Position(),
                isLocalActor, false, 0, actor->actorId
            });
        }

        // Kill actors that fall outside the arena boundary so their death count and respawn proceed properly.
        if (actor->controller.Position().y < m_mapConfig.boundsMin.y - 12.0f) {
            const auto voidKill = m_combat.ApplyDamage(
                actor->combat,
                actor->actorId,
                255,
                "Void",
                "OUT OF BOUNDS",
                9999.0f,
                gameplay::combat::HitZone::Torso,
                actor->controller.Position(),
                true,
                false);
            if (voidKill.killed) {
                HandleActorDeath(nullptr, *actor, 0u, false);
            }
            continue;
        }

        const glm::vec3 eyeOrigin = actor->controller.Position() + glm::vec3(0.0f, actor->controller.CurrentEyeHeight(), 0.0f);
        const bool ads = cmd.adsHeld && !actor->weapon.IsReloading();
        const bool canFight = actor->combat.alive && !actor->combat.downed;
        actor->isBipodBraced = HasBipodBracing(*actor);
        const float bipodAccMult = actor->isBipodBraced ? 0.45f : 1.0f;
        const float reloadMult = (1.0f + 0.25f * actor->flowMomentum) *
            (actor->stimOverdriveTimer > 0.0f ? 1.15f : 1.0f) *
            ((actor->perkMask & PerkBits::kQuickHands) != 0 ? 1.25f : 1.0f);
        const auto shotRes = actor->weapon.Step(
            canFight && cmd.fireHeld,
            canFight && cmd.firePressed,
            canFight && cmd.reloadPressed,
            ads,
            actor->controller.PlanarSpeed(),
            eyeOrigin,
            actor->controller.ViewForward(),
            m_simTick ^ (actor->actorId * 131u),
            fixedDt,
            (1.0f + (gameplay::combat::CombatSystem::SuppressionAccuracyMultiplier(actor->combat) - 1.0f) /
                std::max(0.25f, actor->operatorSuppressionResistMult)) *
                actor->controller.AccuracyMultiplier() *
                bipodAccMult *
                (actor->controller.IsWallRunning() ? 1.65f : 1.0f) *
                (actor->controller.IsMantling() ? 1.85f : 1.0f),
            reloadMult);

        if (shotRes.startedReload) {
            const uint8_t relSfx = (actor->weapon.Def().id == "sniper_crossbow") ? 2u : 0u;
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Reload, actor->weapon.Def().category, actor->controller.Position(),
                isLocalActor, false, relSfx, actor->actorId
            });
        }
        if (cmd.firePressed && !shotRes.firedThisTick && actor->weapon.AmmoInMag() == 0 &&
            !actor->weapon.IsReloading() &&
            actor->weapon.Def().category != gameplay::weapons::WeaponCategory::Melee &&
            !actor->isBot) {
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::DryFire, actor->weapon.Def().category, actor->controller.Position(),
                isLocalActor, false, 0, actor->actorId
            });
        }
        if (shotRes.firedThisTick) {
            if (actor->cloakTimer > 0.0f) {
                actor->cloakTimer = std::max(0.0f, actor->cloakTimer - (actor->weapon.Def().silenced ? 0.65f : 1.75f));
                actor->abilityActiveTimer = std::min(actor->abilityActiveTimer, actor->cloakTimer);
            }
            if (HasMutator(m_activeMutatorFlags, MatchMutatorFlags::InfiniteAmmo)) {
                actor->weapon.RefillMag();
            } else if (IsFiringRange() && !actor->isBot) {
                actor->weapon.RefillReserve();
            }
            if (isLocalActor) {
                ++m_localTelemetry.shotsFired;
                if (IsFiringRange()) {
                    ++m_rangeTelemetry.shotsFired;
                }
            }
            actor->recentFireTimer = 0.6f;
            const bool isMelee = (actor->weapon.Def().category == gameplay::weapons::WeaponCategory::Melee);
            uint8_t wepSfx = 0u;
            const std::string& wId = actor->weapon.Def().id;
            if (wId == "sniper_50bmg") wepSfx = 1u;
            else if (wId == "sniper_crossbow") wepSfx = 2u;
            else if (wId == "pistol_revolver_357" || wId == "std_revolver" ||
                     wId == "tac_python") wepSfx = 8u;
            else if (wId == "pistol_tactical" || wId == "pistol_akimbo" ||
                     wId == "pistol_c1911" || wId == "pistol_p350" ||
                     wId == "pistol_flaregun" || wId == "std_10mm_pistol" ||
                     wId == "std_heavy_pistol" || wId == "tac_kimber1911" ||
                     wId == "tac_m45a1") wepSfx = 3u;
            else if (wId == "shotgun_auto" || wId == "shotgun_breacher" ||
                     wId == "shotgun_benelli_m4" || wId == "std_combat_shotgun" ||
                     wId == "shotgun_dt22" || wId == "std_sawed_off" ||
                     wId == "tac_b1301" || wId == "tac_b1301_fbi") wepSfx = 4u;
            else if (wId == "melee_katana" || wId == "melee_hatchet" ||
                     wId == "std_combat_knife" || wId == "std_ripper") wepSfx = 5u;
            else if (wId == "ar_akm" || wId == "ar_scar" || wId == "ar_famas" ||
                     wId == "std_ak47" || wId == "std_hunting_rifle" ||
                     wId == "tac_ak47" || wId == "tac_ak103" ||
                     wId == "tac_m14" || wId == "tac_scar" ||
                     wId == "tac_ddm4pdw") wepSfx = 7u;
            if (actor->isInfected) wepSfx = 6u;
            m_audioEvents.push_back(GameplayAudioEvent{
                isMelee ? GameplayAudioEventType::MeleeSlash : GameplayAudioEventType::Shot,
                actor->weapon.Def().category,
                eyeOrigin,
                isLocalActor,
                actor->weapon.Def().silenced,
                wepSfx,
                actor->actorId
            });
            if (!actor->isBot) {
                const float bipodRecMult = actor->isBipodBraced ? 0.48f : 1.0f;
                actor->pendingRecoilPitch += shotRes.recoilPitchKickDeg * bipodRecMult;
                actor->pendingRecoilYaw += shotRes.recoilYawKickDeg * bipodRecMult;
                actor->pendingShotShake = true;
                if (isLocalActor) {
                    m_pendingRecoilPitch += shotRes.recoilPitchKickDeg * bipodRecMult;
                    m_pendingRecoilYaw += shotRes.recoilYawKickDeg * bipodRecMult;
                    m_pendingShotShake = true;
                }
            }
            if (isMelee && !cmd.meleePressed) {
                TryMeleeOrFinisher(*actor, true);
            }
            ResolveWeaponShot(*actor, shotRes, fixedDt);
        }

        if (auto* xform = m_ecsWorld.Registry().try_get<engine::ecs::TransformComponent>(actor->entity)) {
            xform->position = actor->controller.Position();
            xform->rotation = glm::angleAxis(
                glm::radians(-actor->controller.YawDeg() - 90.0f),
                glm::vec3(0.0f, 1.0f, 0.0f));
        }

        engine::animation::AnimationInputs animIn;
        animIn.planarSpeed = actor->controller.PlanarSpeed();
        animIn.verticalSpeed = actor->controller.Velocity().y;
        animIn.isGrounded = actor->controller.IsGrounded();
        animIn.isCrouching = actor->controller.IsCrouching();
        animIn.isSprinting = actor->controller.IsSprinting();
        animIn.isSliding = actor->controller.IsSliding();
        animIn.isAds = ads;
        animIn.isFiring = shotRes.firedThisTick;
        animIn.isReloading = actor->weapon.IsReloading();
        animIn.aimPitchDeg = actor->controller.PitchDeg();
        actor->anim.Update(animIn, fixedDt);

        SyncHitboxBodies(*actor);
    }

    StepDeployableGadgets(fixedDt);
    StepFiringRange(fixedDt);
    StepBullets(fixedDt);
    StepProjectiles(fixedDt);
    StepHazardZones(fixedDt);
    StepWorldPickups(fixedDt);
    m_physics.Step(fixedDt);
    RecordHitboxHistoryFrame();
    StepModeObjectives(fixedDt);
    const MatchPhase prevPhase = m_phase;
    CheckVictoryConditions();
    if (prevPhase == MatchPhase::InProgress && m_phase == MatchPhase::Finished) {
        RecordTheaterEvent("victory", m_winnerActorId, 0u, "Match Concluded");
    }

    if ((m_simTick % 3u) == 0u && m_theaterClip.frames.size() < 12000u) {
        TheaterFrame tf;
        tf.tick = m_simTick;
        tf.timeSec = static_cast<float>(m_simTick) / 60.0f;
        tf.actors.reserve(m_actors.size());
        for (const auto& a : m_actors) {
            TheaterActorSample s;
            s.actorId = a->actorId;
            s.teamId = a->teamId;
            s.alive = a->combat.alive;
            s.isLocalPlayer = IsLocalActorId(a->actorId);
            s.isCrouching = a->controller.IsCrouching();
            s.isProne = a->controller.IsProne();
            s.isSprinting = a->controller.IsSprinting();
            s.isFiring = a->recentFireTimer > 0.0f;
            s.isReloading = a->weapon.IsReloading();
            s.health = a->combat.health;
            s.maxHealth = a->combat.maxHealth;
            s.armor = a->combat.armor;
            s.position = a->controller.Position();
            s.yawDeg = a->controller.YawDeg();
            s.pitchDeg = a->controller.PitchDeg();
            s.weaponCategory = static_cast<uint8_t>(a->weapon.Def().category);
            s.weaponId = a->weapon.Def().id;
            s.weaponModelPath = a->weapon.Def().modelPath;
            s.characterSkinIndex = a->characterSkinIndex;
            s.deathElapsedSec = a->deathElapsedSec;
            if (!a->combat.alive) {
                engine::physics::RagdollPoseSnapshot rpose;
                if (m_ragdolls.TryGetPose(m_physics, a->actorId, rpose) && rpose.active) {
                    s.hasRagdollPose = true;
                    s.ragdollPosition = rpose.chestPosition;
                    s.ragdollRotation = rpose.chestRotation;
                }
            }
            tf.actors.push_back(std::move(s));
        }
        m_theaterClip.frames.push_back(std::move(tf));
    }

    {
        ReplayFrame frame;
        frame.simTick = m_simTick;
        frame.actors.reserve(m_actors.size());
        for (const auto& a : m_actors) {
            ReplayActorPose rp;
            rp.actorId = a->actorId;
            rp.teamId = a->teamId;
            rp.alive = a->combat.alive;
            rp.isCrouching = a->controller.IsCrouching();
            rp.isProne = a->controller.IsProne();
            rp.position = a->controller.Position();
            rp.yawDeg = a->controller.YawDeg();
            rp.pitchDeg = a->controller.PitchDeg();
            frame.actors.push_back(rp);
        }
        m_replayHistory.push_back(std::move(frame));
        while (m_replayHistory.size() > 210) {
            m_replayHistory.pop_front();
        }
    }
}

bool LocalMatchSession::HasBipodBracing(const SimActor& actor) const {
    if (!actor.combat.alive || actor.combat.downed) return false;
    const bool crouchedOrProne = actor.controller.IsProne() || actor.controller.IsCrouching();
    if (!crouchedOrProne || actor.controller.PlanarSpeed() > 0.85f) return false;
    return actor.equippedAttachments.gripId == "grip_bipod" ||
           actor.weapon.Def().category == gameplay::weapons::WeaponCategory::LMG;
}

} // namespace gameplay::game_modes
