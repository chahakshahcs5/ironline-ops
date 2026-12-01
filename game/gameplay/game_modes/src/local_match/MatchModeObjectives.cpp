#include "gameplay/game_modes/LocalMatchSession.hpp"
#include "local_match/LocalMatchTags.hpp"
#include "engine/ecs/Components.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>
#include <cmath>

namespace gameplay::game_modes {

using detail::ExtractStaticSurfaceType;
using detail::MakePropKey;

void LocalMatchSession::StepModeObjectives(float fixedDt) {
    if (!IsFiringRange() && m_mode.id != "wave_survival" && m_mode.id != "one_in_chamber" && m_phase == MatchPhase::InProgress) {
        if (m_fieldBounty.active) {
            SimActor* target = FindActor(m_fieldBounty.targetActorId);
            if (!target) {
                m_fieldBounty.active = false;
                m_bountySpawnCooldown = 25.0f;
            } else {
                m_fieldBounty.targetPos = target->controller.Position();
                m_fieldBounty.remainingSec = std::max(0.0f, m_fieldBounty.remainingSec - fixedDt);
                if (m_fieldBounty.remainingSec <= 0.0f) {
                    if (target->combat.alive) {
                        target->credits = std::min(16000, target->credits + 250);
                        target->score += 150u;
                    }
                    m_bannerText = m_fieldBounty.targetName + " EVADED FIELD BOUNTY (+$250)";
                    m_bannerTimer = 2.6f;
                    m_fieldBounty.active = false;
                    m_bountySpawnCooldown = 28.0f;
                }
            }
        } else {
            m_bountySpawnCooldown = std::max(0.0f, m_bountySpawnCooldown - fixedDt);
            if (m_bountySpawnCooldown <= 0.0f && m_actors.size() >= 2u) {
                SimActor* topTarget = nullptr;
                for (const auto& a : m_actors) {
                    if (!a->combat.alive || a->combat.downed) continue;
                    if (!topTarget || a->score > topTarget->score ||
                        (a->score == topTarget->score && a->kills > topTarget->kills)) {
                        topTarget = a.get();
                    }
                }
                if (topTarget) {
                    m_fieldBounty.active = true;
                    m_fieldBounty.targetActorId = topTarget->actorId;
                    m_fieldBounty.targetName = topTarget->combat.displayName;
                    m_fieldBounty.targetPos = topTarget->controller.Position();
                    m_fieldBounty.remainingSec = 35.0f;
                    m_fieldBounty.rewardCredits = 450u;
                    m_bannerText = "FIELD BOUNTY: ELIMINATE " + m_fieldBounty.targetName + " (+$450)";
                    m_bannerTimer = 3.2f;
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::Ping, gameplay::weapons::WeaponCategory::AssaultRifle,
                        m_fieldBounty.targetPos, true, false, 0, topTarget->actorId
                    });
                }
            }
        }
    }

    if (m_mode.id == "domination") {
        for (auto& z : m_domZones) {
            int blueCount = 0;
            int redCount = 0;
            for (const auto& a : m_actors) {
                if (!a->combat.alive) continue;
                const glm::vec2 d(a->controller.Position().x - z.position.x, a->controller.Position().z - z.position.z);
                if (glm::length(d) <= z.radius) {
                    if (a->teamId == 0) ++blueCount;
                    else if (a->teamId == 1) ++redCount;
                }
            }
            if (blueCount > redCount) {
                z.captureProgress = std::min(1.0f, z.captureProgress + fixedDt * 0.35f);
                if (z.captureProgress >= 1.0f) z.ownerTeam = 0;
            } else if (redCount > blueCount) {
                z.captureProgress = std::max(-1.0f, z.captureProgress - fixedDt * 0.35f);
                if (z.captureProgress <= -1.0f) z.ownerTeam = 1;
            }
        }

        m_domTickAccum += fixedDt;
        if (m_domTickAccum >= 1.0f) {
            m_domTickAccum -= 1.0f;
            for (const auto& z : m_domZones) {
                if (z.ownerTeam == 0) ++m_teamScores[0];
                else if (z.ownerTeam == 1) ++m_teamScores[1];
            }
        }
    } else if (m_mode.id == "hardpoint" && !m_domZones.empty()) {
        m_hardpointRotateRemainingSec -= fixedDt;
        if (m_hardpointRotateRemainingSec <= 0.0f) {
            m_hardpointRotateRemainingSec = 45.0f;
            m_hardpointIndex = (m_hardpointIndex + 1u) % static_cast<uint32_t>(m_domZones.size());
            for (auto& z : m_domZones) {
                z.ownerTeam = 255;
                z.captureProgress = 0.0f;
            }
            const auto& nextZ = m_domZones[m_hardpointIndex];
            m_bannerText = "HARDPOINT ROTATED  //  " + nextZ.name;
            m_bannerTimer = 2.6f;
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::UavSweep, gameplay::weapons::WeaponCategory::AssaultRifle,
                nextZ.position, true, false
            });
            for (auto& a : m_actors) {
                if (a->isBot && a->botBrain) {
                    a->botBrain->SetSquadOrder(gameplay::ai::BotSquadOrder::RushObjective, nextZ.position);
                }
            }
        }

        const size_t activeIdx = static_cast<size_t>(m_hardpointIndex) % m_domZones.size();
        auto& activeZone = m_domZones[activeIdx];
        int blueCount = 0;
        int redCount = 0;
        for (const auto& a : m_actors) {
            if (!a->combat.alive || a->combat.downed) continue;
            const glm::vec2 d(a->controller.Position().x - activeZone.position.x,
                              a->controller.Position().z - activeZone.position.z);
            if (glm::length(d) <= activeZone.radius) {
                if (a->teamId == 0) ++blueCount;
                else if (a->teamId == 1) ++redCount;
            }
        }
        m_hardpointContested = (blueCount > 0 && redCount > 0);
        if (!m_hardpointContested) {
            if (blueCount > 0) {
                activeZone.ownerTeam = 0;
                activeZone.captureProgress = 1.0f;
            } else if (redCount > 0) {
                activeZone.ownerTeam = 1;
                activeZone.captureProgress = -1.0f;
            } else {
                activeZone.ownerTeam = 255;
                activeZone.captureProgress = 0.0f;
            }
        }

        m_domTickAccum += fixedDt;
        if (m_domTickAccum >= 1.0f) {
            m_domTickAccum -= 1.0f;
            if (!m_hardpointContested && (activeZone.ownerTeam == 0 || activeZone.ownerTeam == 1)) {
                ++m_teamScores[activeZone.ownerTeam];
                for (auto& a : m_actors) {
                    if (!a->combat.alive || a->combat.downed || a->teamId != activeZone.ownerTeam) continue;
                    const glm::vec2 d(a->controller.Position().x - activeZone.position.x,
                                      a->controller.Position().z - activeZone.position.z);
                    if (glm::length(d) <= activeZone.radius) {
                        a->score += 20u;
                    }
                }
            }
        }
    } else if (m_mode.id == "ctf") {
        for (int fIdx = 0; fIdx < 2; ++fIdx) {
            auto& flag = m_flags[fIdx];
            if (flag.carrierActorId != 0) {
                bool carrierAlive = false;
                for (auto& a : m_actors) {
                    if (a->actorId == flag.carrierActorId && a->combat.alive) {
                        carrierAlive = true;
                        flag.worldPosition = a->controller.Position();
                        // Check capture at carrier's home base
                        const uint8_t homeTeam = a->teamId < 2 ? a->teamId : 0;
                        if (m_flags[homeTeam].atHome &&
                            glm::length(a->controller.Position() - m_flags[homeTeam].homePosition) < 2.5f) {
                            ++m_teamScores[homeTeam];
                            a->score += 250;
                            flag.carrierActorId = 0;
                            flag.worldPosition = flag.homePosition;
                            flag.atHome = true;
                        }
                        break;
                    }
                }
                if (!carrierAlive) {
                    flag.carrierActorId = 0; // Dropped at last position
                }
            } else {
                for (auto& a : m_actors) {
                    if (!a->combat.alive) continue;
                    if (glm::length(a->controller.Position() - flag.worldPosition) < 2.2f) {
                        if (a->teamId == flag.teamId && !flag.atHome) {
                            flag.worldPosition = flag.homePosition;
                            flag.atHome = true;
                        } else if (a->teamId != flag.teamId) {
                            flag.carrierActorId = a->actorId;
                            flag.atHome = false;
                            break;
                        }
                    }
                }
            }
        }
    } else if (IsRoundBasedMode()) {
        // Search & Destroy Bomb Plant / Defuse / Fuse logic
        if (m_mode.id == "snd" && !m_domZones.empty()) {
            if (!m_sndBomb.planted) {
                bool planting = false;
                for (auto& a : m_actors) {
                    if (!a->combat.alive || a->isBot || a->teamId != 0 || !a->pendingInput.interactHeld) continue;
                    for (size_t zi = 0; zi < m_domZones.size(); ++zi) {
                        const auto& z = m_domZones[zi];
                        if (glm::length(a->controller.Position() - z.position) <= std::max(3.5f, z.radius)) {
                            planting = true;
                            m_sndBomb.siteIndex = static_cast<int32_t>(zi);
                            m_sndBomb.planterActorId = a->actorId;
                            m_sndBomb.plantProgress += fixedDt / 2.8f;
                            if (m_sndBomb.plantProgress >= 1.0f) {
                                m_sndBomb.planted = true;
                                m_sndBomb.plantProgress = 1.0f;
                                m_sndBomb.position = z.position + glm::vec3(0.0f, 0.15f, 0.0f);
                                m_sndBomb.fuseRemainingSec = 35.0f;
                                EmitActorPickupNotice(*a, WorldPickupKind::FragSatchel,
                                    "BOMB PLANTED AT " + z.name + " (35s FUSE)", 2.6f);
                                m_bannerText = "BOMB PLANTED - " + z.name;
                                m_bannerTimer = 2.6f;
                                m_audioEvents.push_back(GameplayAudioEvent{
                                    GameplayAudioEventType::BombPlanted, gameplay::weapons::WeaponCategory::Grenade,
                                    m_sndBomb.position, IsLocalActorId(a->actorId), false, 0, a->actorId
                                });
                            }
                            break;
                        }
                    }
                    if (planting) break;
                }
                if (!planting) {
                    m_sndBomb.plantProgress = std::max(0.0f, m_sndBomb.plantProgress - fixedDt * 1.5f);
                }
            } else {
                m_sndBomb.fuseRemainingSec = std::max(0.0f, m_sndBomb.fuseRemainingSec - fixedDt);
                m_sndBomb.beepAccum += fixedDt;
                const float beepPeriod = std::clamp(m_sndBomb.fuseRemainingSec / 25.0f, 0.22f, 1.0f);
                if (m_sndBomb.beepAccum >= beepPeriod) {
                    m_sndBomb.beepAccum = 0.0f;
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::BombBeep, gameplay::weapons::WeaponCategory::Grenade, m_sndBomb.position, false, false
                    });
                }

                // Allow Defender bot or any human defender holding [F] to defuse
                bool defusing = false;
                for (auto& a : m_actors) {
                    if (!a->combat.alive || a->teamId != 1) continue;
                    const bool holdingInteract = (!a->isBot && a->pendingInput.interactHeld) || a->isBot;
                    if (holdingInteract && glm::length(a->controller.Position() - m_sndBomb.position) <= 3.0f) {
                        defusing = true;
                        m_sndBomb.defuserActorId = a->actorId;
                        m_sndBomb.defuseProgress += fixedDt / 3.4f;
                        if (m_sndBomb.defuseProgress >= 1.0f) {
                            ++m_teamScores[1];
                            if (!a->isBot) {
                                EmitActorPickupNotice(*a, WorldPickupKind::ArmorPlate,
                                    "BOMB DEFUSED - DEFENDERS WIN ROUND", 2.5f);
                            }
                            m_bannerText = "BOMB DEFUSED!";
                            m_bannerTimer = 2.5f;
                            m_audioEvents.push_back(GameplayAudioEvent{
                                GameplayAudioEventType::BombDefused, gameplay::weapons::WeaponCategory::Grenade,
                                m_sndBomb.position, IsLocalActorId(a->actorId), false, 0, a->actorId
                            });
                            if (m_teamScores[1] < m_mode.scoreLimit) StartNewSndRound(1);
                            return;
                        }
                        break;
                    }
                }
                if (!defusing) {
                    m_sndBomb.defuseProgress = std::max(0.0f, m_sndBomb.defuseProgress - fixedDt * 1.5f);
                }
                if (m_sndBomb.fuseRemainingSec <= 0.0f) {
                    ApplyRadialBlast(
                        m_sndBomb.position, 4.0f, 15.0f, 240.0f,
                        m_sndBomb.planterActorId, 0, "Attackers", "Planted C4");
                    ++m_teamScores[0];
                    if (m_teamScores[0] < m_mode.scoreLimit) StartNewSndRound(0);
                    return;
                }
            }
        } else if (m_mode.id == "vip_escort" && !m_domZones.empty()) {
            SimActor* vip = FindActor(m_flags[0].carrierActorId);
            if (!vip) {
                for (auto& a : m_actors) {
                    if (a->isVip) {
                        vip = a.get();
                        m_flags[0].carrierActorId = a->actorId;
                        break;
                    }
                }
            }
            if (!vip || !vip->combat.alive) {
                ++m_teamScores[1];
                m_bannerText = "VIP ELIMINATED — DEFENDERS WIN ROUND";
                m_bannerTimer = 2.6f;
                if (m_teamScores[1] < m_mode.scoreLimit) StartNewSndRound(1);
                return;
            }
            m_flags[0].worldPosition = vip->controller.Position() + glm::vec3(0.0f, 1.3f, 0.0f);
            const auto& exfil = m_domZones[0];
            const glm::vec3 dz = vip->controller.Position() - exfil.position;
            if (!vip->combat.downed && glm::length(glm::vec2(dz.x, dz.z)) <= std::max(3.8f, exfil.radius) &&
                std::abs(dz.y) <= 2.5f) {
                m_extractionProgress += fixedDt / 1.5f;
                if (m_extractionProgress >= 1.0f) {
                    ++m_teamScores[0];
                    vip->score += 250u;
                    vip->credits = std::min(16000, vip->credits + 500);
                    m_extractionProgress = 0.0f;
                    m_bannerText = "VIP EXTRACTED — ESCORT WINS ROUND!";
                    m_bannerTimer = 2.6f;
                    m_audioEvents.push_back(GameplayAudioEvent{
                        GameplayAudioEventType::Pickup, gameplay::weapons::WeaponCategory::AssaultRifle,
                        exfil.position, IsLocalActorId(vip->actorId), false, 0, vip->actorId
                    });
                    if (m_teamScores[0] < m_mode.scoreLimit) StartNewSndRound(0);
                    return;
                }
            } else {
                m_extractionProgress = std::max(0.0f, m_extractionProgress - fixedDt * 0.6f);
            }
        }

        int aliveBlue = 0;
        int aliveRed = 0;
        float blueHpSum = 0.0f;
        float redHpSum = 0.0f;
        for (const auto& a : m_actors) {
            if (!a->combat.alive) continue;
            if (a->teamId == 0) {
                ++aliveBlue;
                blueHpSum += a->combat.health + a->combat.armor;
            } else if (a->teamId == 1) {
                ++aliveRed;
                redHpSum += a->combat.health + a->combat.armor;
            }
        }
        if (aliveBlue == 0 && aliveRed > 0 && !m_sndBomb.planted) {
            ++m_teamScores[1];
            if (m_teamScores[1] < m_mode.scoreLimit) StartNewSndRound(1);
        } else if (aliveRed == 0 && aliveBlue > 0) {
            ++m_teamScores[0];
            if (m_teamScores[0] < m_mode.scoreLimit) StartNewSndRound(0);
        } else if (m_remainingTimeSec <= 0.0f && !m_sndBomb.planted) {
            const int roundWinner = (m_mode.id == "gunfight" && blueHpSum > redHpSum) ? 0 : 1;
            ++m_teamScores[roundWinner];
            if (m_teamScores[roundWinner] < m_mode.scoreLimit) StartNewSndRound(roundWinner);
        }
    } else if (m_mode.id == "payload" && m_domZones.size() >= 3u) {
        int blueCount = 0;
        int redCount = 0;
        for (const auto& a : m_actors) {
            if (!a->combat.alive || a->combat.downed) continue;
            const glm::vec2 d(a->controller.Position().x - m_flags[0].worldPosition.x,
                              a->controller.Position().z - m_flags[0].worldPosition.z);
            if (glm::length(d) <= 5.2f && std::abs(a->controller.Position().y - m_flags[0].worldPosition.y) <= 2.8f) {
                if (a->teamId == 0) ++blueCount;
                else if (a->teamId == 1) ++redCount;
            }
        }
        m_hardpointContested = (blueCount > 0 && redCount > 0);
        const int prevSeg = (m_extractionProgress >= 0.66f) ? 2 : ((m_extractionProgress >= 0.33f) ? 1 : 0);
        if (blueCount > 0 && redCount == 0) {
            const float pushSpeed = 0.018f + 0.004f * static_cast<float>(std::min(blueCount, 3));
            m_extractionProgress = std::min(1.0f, m_extractionProgress + fixedDt * pushSpeed);
            m_domTickAccum += fixedDt;
            for (auto& a : m_actors) {
                if (!a->combat.alive || a->teamId != 0) continue;
                const glm::vec2 d(a->controller.Position().x - m_flags[0].worldPosition.x,
                                  a->controller.Position().z - m_flags[0].worldPosition.z);
                if (glm::length(d) <= 5.2f) {
                    a->combat.health = std::min(a->combat.maxHealth, a->combat.health + fixedDt * 4.5f);
                    if (m_domTickAccum >= 1.0f) {
                        a->score += 10u;
                    }
                }
            }
            if (m_domTickAccum >= 1.0f) m_domTickAccum -= 1.0f;
        } else if (redCount > 0 && blueCount == 0) {
            m_extractionProgress = std::max(0.0f, m_extractionProgress - fixedDt * 0.005f);
        }
        const int newSeg = (m_extractionProgress >= 0.66f) ? 2 : ((m_extractionProgress >= 0.33f) ? 1 : 0);
        if (newSeg > prevSeg) {
            m_remainingTimeSec += 25.0f;
            m_domZones[static_cast<size_t>(newSeg - 1)].ownerTeam = 0;
            m_bannerText = "PAYLOAD CHECKPOINT " + std::to_string(newSeg) + " SECURED! (+25s)";
            m_bannerTimer = 2.6f;
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::UavSweep, gameplay::weapons::WeaponCategory::AssaultRifle,
                m_flags[0].worldPosition, true, false
            });
        }
        m_hardpointIndex = static_cast<uint32_t>(newSeg);
        m_teamScores[0] = static_cast<uint32_t>(std::round(m_extractionProgress * 100.0f));

        const glm::vec3 pStart = m_flags[1].homePosition;
        const glm::vec3 p0 = m_domZones[0].position;
        const glm::vec3 p1 = m_domZones[1].position;
        const glm::vec3 p2 = m_domZones[2].position;
        glm::vec3 pos = pStart;
        glm::vec3 dir = glm::normalize(glm::vec3(p0.x - pStart.x, 0.0f, p0.z - pStart.z) + glm::vec3(1e-4f, 0.0f, 0.0f));
        const float pr = std::clamp(m_extractionProgress, 0.0f, 1.0f);
        if (pr < 0.333f) {
            const float u = pr / 0.333f;
            pos = glm::mix(pStart, p0, u);
            dir = glm::normalize(glm::vec3(p0.x - pStart.x, 0.0f, p0.z - pStart.z) + glm::vec3(1e-4f, 0.0f, 0.0f));
        } else if (pr < 0.666f) {
            const float u = (pr - 0.333f) / 0.333f;
            pos = glm::mix(p0, p1, u);
            dir = glm::normalize(glm::vec3(p1.x - p0.x, 0.0f, p1.z - p0.z) + glm::vec3(1e-4f, 0.0f, 0.0f));
        } else {
            const float u = (pr - 0.666f) / 0.334f;
            pos = glm::mix(p1, p2, u);
            dir = glm::normalize(glm::vec3(p2.x - p1.x, 0.0f, p2.z - p1.z) + glm::vec3(1e-4f, 0.0f, 0.0f));
        }
        m_flags[0].worldPosition = pos;
        m_flags[0].homePosition = dir;
    } else if (m_mode.id == "wave_survival") {
        // Count surviving enemy bots in the current wave
        int aliveEnemies = 0;
        for (const auto& a : m_actors) {
            if (a->teamId == 1 && a->combat.alive) {
                ++aliveEnemies;
            }
        }
        if (m_waveBreakTimer > 0.0f) {
            m_waveBreakTimer = std::max(0.0f, m_waveBreakTimer - fixedDt);
            if (m_waveBreakTimer <= 0.0f) {
                size_t botIdx = 0;
                for (auto& a : m_actors) {
                    if (a->teamId == 1) {
                        AssignWaveBotArchetype(*a, m_currentWave, botIdx++);
                        SpawnActor(*a);
                    } else if (!a->isBot && !a->combat.alive) {
                        SpawnActor(*a);
                    }
                }
                m_bannerText = (m_currentWave >= 5u && (m_currentWave % 5u) == 0u)
                    ? ("BOSS WAVE " + std::to_string(m_currentWave) + " — JUGGERNAUT INBOUND!")
                    : ("WAVE " + std::to_string(m_currentWave) + " INCOMING!");
                m_bannerTimer = 2.6f;
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::WaveStart, gameplay::weapons::WeaponCategory::AssaultRifle, glm::vec3(0.0f), true, false
                });
            }
        } else if (aliveEnemies == 0) {
            ++m_teamScores[0]; // Waves cleared
            ++m_currentWave;
            m_waveBreakTimer = 6.0f;
            m_buyPhaseRemainingSec = 6.0f;
            for (auto& a : m_actors) {
                if (a->teamId == 0) {
                    a->weapon.RefillReserve();
                    a->spareArmorPlates = std::min<uint32_t>(3u, a->spareArmorPlates + 1u);
                    a->combat.health = std::min(a->combat.maxHealth, a->combat.health + 40.0f);
                    a->credits = std::min(16000, a->credits + 450 + static_cast<int32_t>(m_currentWave) * 100);
                }
            }
            m_bannerText = "WAVE CLEARED! AMMO & PLATE RESTOCKED (6s)";
            m_bannerTimer = 2.8f;
            m_audioEvents.push_back(GameplayAudioEvent{
                GameplayAudioEventType::Pickup, gameplay::weapons::WeaponCategory::AssaultRifle, glm::vec3(0.0f), true, false
            });
        }
    } else if (m_mode.id == "infection") {
        uint32_t survivors = 0;
        uint32_t infected = 0;
        SimActor* lastSurvivor = nullptr;
        for (auto& a : m_actors) {
            if (a->isInfected || a->teamId == 1) {
                ++infected;
            } else {
                ++survivors;
                lastSurvivor = a.get();
            }
        }
        m_teamScores[0] = survivors;
        m_teamScores[1] = infected;
        if (survivors == 1u && m_actors.size() >= 2u && lastSurvivor && !m_lastSurvivorActivated) {
            m_lastSurvivorActivated = true;
            lastSurvivor->combat.maxHealth += 50.0f;
            lastSurvivor->combat.health = lastSurvivor->combat.maxHealth;
            gameplay::combat::CombatSystem::EquipArmor(lastSurvivor->combat, gameplay::combat::ArmorTier::TacticalHelmet);
            lastSurvivor->roleSpeedMult = 1.15f;
            lastSurvivor->weapon.RefillMag();
            m_bannerText = "LAST SURVIVOR STANDING! OVERDRIVE ACTIVE";
            m_bannerTimer = 3.0f;
        }
    } else if (m_mode.id == "extraction" && !m_domZones.empty()) {
        if (m_extractionResetTimer > 0.0f) {
            m_extractionResetTimer = std::max(0.0f, m_extractionResetTimer - fixedDt);
        } else if (m_flags[0].carrierActorId == 0) {
            if (!m_flags[0].atHome) {
                m_extractionDropTimer -= fixedDt;
                if (m_extractionDropTimer <= 0.0f) {
                    m_flags[0].worldPosition = m_flags[0].homePosition;
                    m_flags[0].atHome = true;
                }
            }
            for (auto& a : m_actors) {
                if (!a->combat.alive || a->combat.downed) continue;
                const glm::vec3 d = a->controller.Position() - m_flags[0].worldPosition;
                if (glm::length(glm::vec2(d.x, d.z)) <= 2.2f && std::abs(d.y) <= 2.0f) {
                    m_flags[0].carrierActorId = a->actorId;
                    m_flags[0].atHome = false;
                    m_extractionDropTimer = 0.0f;
                    m_bannerText = "INTEL CORE ACQUIRED BY " + a->combat.displayName;
                    m_bannerTimer = 2.0f;
                    break;
                }
            }
        } else {
            SimActor* carrier = FindActor(m_flags[0].carrierActorId);
            if (!carrier || !carrier->combat.alive) {
                m_flags[0].carrierActorId = 0;
                m_flags[0].atHome = false;
                m_extractionDropTimer = 14.0f;
                m_extractionProgress = 0.0f;
            } else {
                m_flags[0].worldPosition = carrier->controller.Position() + glm::vec3(0.0f, 1.35f, 0.0f);
                const auto& exfilZone = m_domZones[m_hardpointIndex % m_domZones.size()];
                const glm::vec3 dz = carrier->controller.Position() - exfilZone.position;
                if (glm::length(glm::vec2(dz.x, dz.z)) <= exfilZone.radius && std::abs(dz.y) <= 2.5f) {
                    m_extractionProgress += fixedDt / 3.0f;
                    if (m_extractionProgress >= 1.0f) {
                        if (carrier->teamId < 2) {
                            ++m_teamScores[carrier->teamId];
                        }
                        carrier->credits = std::min(16000, carrier->credits + 500);
                        carrier->score += 300;
                        m_flags[0].carrierActorId = 0;
                        m_flags[0].worldPosition = m_flags[0].homePosition;
                        m_flags[0].atHome = true;
                        m_extractionProgress = 0.0f;
                        m_extractionResetTimer = 2.5f;
                        m_hardpointIndex = (m_hardpointIndex + 1u) % static_cast<uint32_t>(m_domZones.size());
                        m_hardpointRotateRemainingSec = 35.0f;
                        m_bannerText = "INTEL EXTRACTED BY " + carrier->combat.displayName + "!";
                        m_bannerTimer = 2.6f;
                        m_audioEvents.push_back(GameplayAudioEvent{
                            GameplayAudioEventType::Pickup, gameplay::weapons::WeaponCategory::AssaultRifle,
                            exfilZone.position, IsLocalActorId(carrier->actorId), false, 0, carrier->actorId
                        });
                    }
                } else {
                    m_extractionProgress = std::max(0.0f, m_extractionProgress - fixedDt * 0.5f);
                }
            }
        }
        m_hardpointRotateRemainingSec -= fixedDt;
        if (m_hardpointRotateRemainingSec <= 0.0f) {
            m_hardpointRotateRemainingSec = 35.0f;
            m_hardpointIndex = (m_hardpointIndex + 1u) % static_cast<uint32_t>(m_domZones.size());
        }
    }
}

void LocalMatchSession::CheckVictoryConditions() {
    if (m_phase == MatchPhase::Finished) return;

    if (m_mode.id == "practice" || m_mode.id == "firing_range") {
        if (m_remainingTimeSec <= 0.0f) m_phase = MatchPhase::Finished;
        return;
    }

    if (m_mode.id == "gungame") {
        for (const auto& a : m_actors) {
            if (a->gunGameTier >= m_gunGameLadder.size() || a->kills >= m_mode.scoreLimit) {
                m_phase = MatchPhase::Finished;
                m_winnerActorId = a->actorId;
                return;
            }
        }
        if (m_remainingTimeSec <= 0.0f) m_phase = MatchPhase::Finished;
        return;
    }

    if (m_mode.id == "one_in_chamber") {
        uint32_t survivingPlayers = 0;
        uint32_t lastAliveId = 0;
        uint32_t topKills = 0;
        uint32_t topId = 0;
        for (const auto& a : m_actors) {
            if (a->kills >= m_mode.scoreLimit) {
                m_phase = MatchPhase::Finished;
                m_winnerActorId = a->actorId;
                return;
            }
            if (a->kills >= topKills) {
                topKills = a->kills;
                topId = a->actorId;
            }
            if (a->livesRemaining > 0) {
                ++survivingPlayers;
                lastAliveId = a->actorId;
            }
        }
        if (m_actors.size() >= 2u && survivingPlayers <= 1u) {
            m_phase = MatchPhase::Finished;
            m_winnerActorId = lastAliveId != 0 ? lastAliveId : topId;
            return;
        }
        if (m_remainingTimeSec <= 0.0f) {
            m_phase = MatchPhase::Finished;
            m_winnerActorId = topId;
        }
        return;
    }

    if (m_mode.id == "infection") {
        if (m_teamScores[0] == 0u && m_actors.size() >= 2u) {
            m_phase = MatchPhase::Finished;
            m_winningTeam = 1;
            return;
        }
        if (m_remainingTimeSec <= 0.0f) {
            m_phase = MatchPhase::Finished;
            m_winningTeam = (m_teamScores[0] > 0u) ? 0 : 1;
        }
        return;
    }

    if (m_mode.id == "payload") {
        if (m_teamScores[0] >= m_mode.scoreLimit || m_extractionProgress >= 1.0f) {
            m_phase = MatchPhase::Finished;
            m_winningTeam = 0;
        } else if (m_remainingTimeSec <= 0.0f) {
            m_phase = MatchPhase::Finished;
            m_winningTeam = 1;
        }
        return;
    }

    if (m_mode.teamBased) {
        if (m_teamScores[0] >= m_mode.scoreLimit) {
            m_phase = MatchPhase::Finished;
            m_winningTeam = 0;
        } else if (m_teamScores[1] >= m_mode.scoreLimit) {
            m_phase = MatchPhase::Finished;
            m_winningTeam = 1;
        } else if (m_remainingTimeSec <= 0.0f && !IsRoundBasedMode()) {
            const bool allowOvertime = (m_settings.durationOverrideSec <= 0.0f || m_settings.durationOverrideSec >= 5.0f);
            if (allowOvertime && m_teamScores[0] == m_teamScores[1] && !m_overtimeUsed) {
                m_overtimeUsed = true;
                m_remainingTimeSec = 60.0f;
                m_bannerText = "OVERTIME  //  NEXT SCORE WINS";
                m_bannerTimer = 3.5f;
                m_audioEvents.push_back(GameplayAudioEvent{
                    GameplayAudioEventType::WaveStart,
                    gameplay::weapons::WeaponCategory::AssaultRifle,
                    glm::vec3(0.0f), true, false
                });
                return;
            }
            m_phase = MatchPhase::Finished;
            if (m_teamScores[0] > m_teamScores[1]) m_winningTeam = 0;
            else if (m_teamScores[1] > m_teamScores[0]) m_winningTeam = 1;
            else m_winningTeam = -1;
        }
    } else {
        uint32_t topKills = 0;
        uint32_t topId = 0;
        for (const auto& a : m_actors) {
            if (a->kills > topKills) {
                topKills = a->kills;
                topId = a->actorId;
            }
        }
        if (topKills >= m_mode.scoreLimit || m_remainingTimeSec <= 0.0f) {
            m_phase = MatchPhase::Finished;
            m_winnerActorId = topId;
        }
    }
}

} // namespace gameplay::game_modes
