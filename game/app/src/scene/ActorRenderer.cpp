#include "scene/ActorRenderer.hpp"
#include "scene/WorldPropRenderer.hpp"
#include "engine/assets/SkeletalAnimator.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace game::scene {

void ActorRenderer::RenderThirdPersonActors(
    engine::renderer::Renderer& renderer,
    engine::renderer::VfxRenderer& vfx,
    const game::assets::AssetLibrary& assets,
    const gameplay::player::FirstPersonViewmodel& viewmodel,
    const gameplay::game_modes::MatchSnapshot& snap,
    const engine::renderer::Camera& activeCamera,
    gameplay::player::CameraPerspective perspective,
    bool freeFlyMode,
    bool thermalActive,
    const glm::vec4& localCamoTint,
    const std::string& localCamoTexturePath,
    float animTimeSec) {
    uint8_t localTeam = 0;
    for (const auto& a : snap.actors) {
        if (a.isLocalPlayer) {
            localTeam = a.teamId;
            break;
        }
    }

    for (const auto& actor : snap.actors) {
        const bool showRagdoll = !actor.alive && actor.deathElapsedSec < 4.5f;
        if (!actor.alive && !showRagdoll) continue;
        if (actor.alive && actor.isLocalPlayer &&
            !freeFlyMode &&
            perspective == gameplay::player::CameraPerspective::FirstPerson) {
            continue;
        }
        if (actor.alive && !freeFlyMode &&
            perspective == gameplay::player::CameraPerspective::FirstPerson) {
            const glm::vec2 camXZ(activeCamera.Position().x, activeCamera.Position().z);
            const glm::vec2 actXZ(actor.position.x, actor.position.z);
            if (glm::length(camXZ - actXZ) < 0.75f) {
                continue;
            }
        }

        const game::assets::CharacterRigAsset* rigPtr = assets.RigForSkinIndex(actor.characterSkinIndex);
        if (actor.isInfected && assets.infectedRig.gpu.IsValid()) {
            rigPtr = &assets.infectedRig;
        } else if (!actor.isInfected && (actor.waveArchetype == 2u || actor.waveArchetype == 4u) && assets.juggernautRig.gpu.IsValid()) {
            rigPtr = &assets.juggernautRig;
        }
        if (!rigPtr) continue;
        const auto& rig = *rigPtr;

        const bool isFriendly = actor.isLocalPlayer || (snap.teamBased && actor.teamId == localTeam);
        if (actor.alive && actor.isCloaked && !isFriendly && !thermalActive) {
            const float cloakedDist = glm::length(actor.position - activeCamera.Position());
            if (cloakedDist > 4.5f) {
                continue;
            }
        }
        glm::vec4 teamTint = !actor.alive
            ? glm::vec4(0.62f, 0.56f, 0.56f, 1.0f)
            : (isFriendly ? glm::vec4(0.95f, 0.99f, 1.04f, 1.0f) : glm::vec4(1.04f, 0.94f, 0.92f, 1.0f)) * rig.tintColor;
        if (actor.alive && actor.isVip) {
            teamTint = glm::mix(teamTint, glm::vec4(1.0f, 0.86f, 0.30f, 1.0f), 0.35f);
        } else if (actor.alive && actor.isCloaked) {
            teamTint = glm::vec4(0.45f, 0.85f, 1.0f, 0.45f);
        } else if (actor.alive && actor.isInfected && rigPtr != &assets.infectedRig) {
            teamTint = glm::mix(teamTint, glm::vec4(0.32f, 0.96f, 0.28f, 1.0f), 0.65f);
        } else if (actor.alive && actor.isCorroded) {
            teamTint = glm::mix(teamTint, glm::vec4(0.45f, 0.95f, 0.35f, 1.0f), 0.45f);
        }

        const float modelHeight = std::max(0.1f, rig.gpu.AabbMax().y - rig.gpu.AabbMin().y);
        const float archetypeScale = (actor.waveArchetype == 4u) ? 1.15f : ((actor.waveArchetype == 2u) ? 1.06f : 1.0f);
        const float opScale = (1.94f / modelHeight) * archetypeScale;
        const float bodyYawDeg = -actor.yawDeg + (rig.facesPositiveZ ? 90.0f : -90.0f);
        const bool hasSkinnedPose = rig.cpu.has_value() && rig.cpu->HasSkins();
        const auto wCat = static_cast<gameplay::weapons::WeaponCategory>(
            std::min<uint8_t>(actor.weaponCategory, 8));

        // Procedural locomotion bounce & tilt for unrigged character rigs (e.g. CyberUnit)
        float procBobY = 0.0f;
        float procPitchDeg = 0.0f;
        float procRollDeg = 0.0f;
        if (!hasSkinnedPose && actor.alive) {
            const float strideRate = actor.isSprinting ? 13.0f : 8.5f;
            const float phase = animTimeSec * strideRate + static_cast<float>(actor.actorId) * 0.73f;
            const float moveAmt = std::clamp(actor.planarSpeed / 5.5f, 0.0f, 1.0f);
            procBobY = std::abs(std::sin(phase)) * 0.065f * moveAmt;
            procPitchDeg = (actor.isSprinting ? 9.0f : 3.5f) * moveAmt + (actor.isFiring ? -4.0f : 0.0f);
            procRollDeg = std::sin(phase) * 3.8f * moveAmt;
        }

        const float proneDropY = (actor.alive && actor.isProne) ? 0.22f : 0.0f;
        const bool hasDeathClip = (rig.deathClip >= 0);
        const bool useRagdollTransform = (!actor.alive && actor.hasRagdollPose && !hasDeathClip);
        glm::mat4 mtx(1.0f);
        if (useRagdollTransform) {
            mtx = glm::translate(mtx, actor.ragdollPosition);
            mtx *= glm::mat4_cast(actor.ragdollRotation);
            mtx = glm::rotate(mtx, glm::radians(bodyYawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
        } else {
            const glm::vec3 basePos = (!actor.alive && actor.hasRagdollPose)
                ? glm::vec3(actor.ragdollPosition.x, std::max(0.0f, actor.position.y), actor.ragdollPosition.z)
                : glm::vec3(actor.position.x, std::max(0.0f, actor.position.y) + procBobY + proneDropY, actor.position.z);
            mtx = glm::translate(mtx, basePos);
            mtx = glm::rotate(mtx, glm::radians(bodyYawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
        }
        if (!actor.alive && !hasDeathClip && !useRagdollTransform) {
            const float u = std::clamp(actor.deathElapsedSec / 0.48f, 0.0f, 1.0f);
            const float fallT = u * u * (3.0f - 2.0f * u);
            const float fallAxisSign = rig.facesPositiveZ ? 1.0f : -1.0f;
            mtx = glm::translate(mtx, glm::vec3(0.0f, 0.08f * fallT, 0.0f));
            mtx = glm::rotate(mtx, glm::radians(82.0f * fallAxisSign * fallT), glm::vec3(1.0f, 0.0f, 0.0f));
        } else if (actor.alive) {
            if (actor.isProne) {
                mtx = glm::rotate(mtx, glm::radians(rig.facesPositiveZ ? -76.0f : 76.0f), glm::vec3(1.0f, 0.0f, 0.0f));
            }
            const float wallBankDeg = actor.isWallRunning ? 16.0f : 0.0f;
            if (std::abs(actor.leanAlpha) > 0.02f || std::abs(procRollDeg) > 0.01f || std::abs(wallBankDeg) > 0.01f) {
                mtx = glm::rotate(mtx, glm::radians(actor.leanAlpha * -10.0f + procRollDeg + wallBankDeg), glm::vec3(0.0f, 0.0f, 1.0f));
            }
            if (std::abs(procPitchDeg) > 0.01f) {
                mtx = glm::rotate(mtx, glm::radians(procPitchDeg), glm::vec3(1.0f, 0.0f, 0.0f));
            }
        }
        float stanceY = 1.0f;
        if (actor.alive && !actor.isProne) {
            if (actor.isDowned) stanceY = 0.56f;
            else if (actor.isCrouching && rig.duckClip < 0) stanceY = 0.74f;
        }
        const float yScale = opScale * stanceY;
        const float pivotY = useRagdollTransform
            ? (rig.gpu.AabbMin().y + modelHeight * 0.58f)
            : rig.gpu.AabbMin().y;
        mtx = glm::scale(mtx, glm::vec3(opScale, yScale, opScale));
        mtx = glm::translate(mtx, glm::vec3(
            -(rig.gpu.AabbMin().x + rig.gpu.AabbMax().x) * 0.5f,
            -pivotY,
            -(rig.gpu.AabbMin().z + rig.gpu.AabbMax().z) * 0.5f));

        static thread_local engine::assets::EvaluatedPose pose;
        const float actorEmissive = (thermalActive && actor.alive) ? 0.92f : 0.0f;
        const float fireKick = (actor.alive && actor.isFiring) ? 1.0f : 0.0f;
        const float hitFlinch = actor.alive ? std::clamp(actor.recentDamageTimer * 1.4f, 0.0f, 1.0f) : 0.0f;
        if (hasSkinnedPose) {
            const float animTime = animTimeSec + static_cast<float>(actor.actorId) * 0.73f;
            int32_t clipA = rig.idleClip;
            int32_t clipB = rig.idleClip;
            float blend = 0.0f;
            float evalTimeA = animTime;
            float evalTimeB = animTime;
            bool loopClip = true;
            float deathCollapse = -1.0f;
            if (!actor.alive && hasDeathClip) {
                clipA = rig.deathClip;
                clipB = rig.deathClip;
                evalTimeA = evalTimeB = std::max(0.0f, actor.deathElapsedSec);
                loopClip = false;
            } else if (!actor.alive) {
                evalTimeA = evalTimeB = 0.0f;
                loopClip = false;
                deathCollapse = std::max(0.0f, actor.deathElapsedSec);
            } else if (actor.alive) {
                const int32_t walkClip = (rig.walkClip >= 0) ? rig.walkClip : rig.runClip;
                const int32_t runClip = (rig.runClip >= 0) ? rig.runClip : walkClip;
                if (wCat == gameplay::weapons::WeaponCategory::Melee && actor.isFiring && rig.meleeClip >= 0) {
                    clipA = rig.meleeClip;
                    clipB = rig.idleClip;
                    blend = 0.12f;
                    evalTimeA = std::fmod(animTime * 2.4f, 1.0f);
                } else if (actor.position.y > 0.35f && rig.jumpClip >= 0 && !actor.isWallRunning && !actor.isMantling) {
                    clipA = rig.jumpClip;
                    clipB = rig.jumpClip;
                } else if (actor.isCrouching && rig.duckClip >= 0) {
                    clipA = rig.duckClip;
                    clipB = (actor.isMoving && walkClip >= 0) ? walkClip : rig.duckClip;
                    blend = actor.isMoving ? 0.35f : 0.0f;
                } else if (hitFlinch > 0.38f && rig.hitClip >= 0) {
                    clipA = rig.hitClip;
                    clipB = (rig.idleClip >= 0) ? rig.idleClip : rig.hitClip;
                    blend = 1.0f - hitFlinch;
                } else if (actor.isSprinting || actor.planarSpeed > 5.4f) {
                    clipA = walkClip;
                    clipB = runClip;
                    blend = std::clamp((actor.planarSpeed - 4.2f) / 2.2f, 0.0f, 1.0f);
                } else if (actor.isMoving || actor.planarSpeed > 0.35f) {
                    clipA = rig.idleClip;
                    clipB = walkClip;
                    blend = std::clamp(actor.planarSpeed / 3.8f, 0.0f, 1.0f);
                }
            }
            engine::assets::SkeletalAnimator::EvaluatePose(
                *rig.cpu, clipA, evalTimeA, clipB, evalTimeB, blend, pose,
                actor.alive, actor.alive ? actor.pitchDeg : 0.0f, fireKick, hitFlinch,
                actor.alive && actor.isReloading, animTime, loopClip, deathCollapse,
                actor.alive && actor.isCrouching && rig.duckClip < 0,
                actor.alive && actor.position.y > 0.35f && rig.jumpClip < 0,
                (actor.alive && wCat == gameplay::weapons::WeaponCategory::Melee && actor.isFiring && rig.meleeClip < 0) ? 1.0f : 0.0f);
            renderer.DrawSkinnedModel(rig.gpu, *rig.cpu, mtx, pose, teamTint, actorEmissive);
        } else {
            renderer.DrawTintedModel(rig.gpu, mtx, teamTint, actorEmissive);
        }

        if (!actor.alive) continue;

        if (actor.hasBallisticShield) {
            if (assets.riotShieldModel.IsValid()) {
                const glm::vec3 sSz = assets.riotShieldModel.AabbMax() - assets.riotShieldModel.AabbMin();
                const float sScale = 1.05f / std::max(0.1f, sSz.y);
                glm::mat4 shM = glm::translate(glm::mat4(1.0f), actor.position + glm::vec3(0.0f, actor.isCrouching ? 0.65f : 0.96f, 0.0f));
                shM = glm::rotate(shM, glm::radians(-actor.yawDeg - 90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                shM = glm::translate(shM, glm::vec3(-0.22f, 0.0f, -0.34f));
                shM = glm::scale(shM, glm::vec3(sScale));
                shM = glm::translate(shM, -(assets.riotShieldModel.AabbMin() + assets.riotShieldModel.AabbMax()) * 0.5f);
                renderer.DrawTintedModel(assets.riotShieldModel, shM, glm::vec4(1.0f), 0.04f);
            } else {
                glm::mat4 shM = glm::translate(glm::mat4(1.0f), actor.position + glm::vec3(0.0f, actor.isCrouching ? 0.65f : 0.96f, 0.0f));
                shM = glm::rotate(shM, glm::radians(-actor.yawDeg - 90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                shM = glm::translate(shM, glm::vec3(-0.22f, 0.0f, -0.34f));
                shM = glm::scale(shM, glm::vec3(0.56f, 1.05f, 0.06f));
                vfx.DrawColoredBox(renderer, shM, glm::vec4(0.18f, 0.22f, 0.28f, 1.0f), 0.05f);
            }
        }

        if (const auto* tpWeapon = viewmodel.ModelForWeapon(wCat, actor.weaponModelPath)) {
            static constexpr float kTpLengths[9] = {0.78f, 0.60f, 0.96f, 0.78f, 0.28f, 0.86f, 0.28f, 0.18f, 0.88f};
            const glm::vec3 wSz = tpWeapon->AabbMax() - tpWeapon->AabbMin();
            const float wScale = kTpLengths[static_cast<size_t>(wCat)] / std::max({wSz.x, wSz.y, wSz.z, 0.01f});
            const glm::vec3 wCenter = (tpWeapon->AabbMin() + tpWeapon->AabbMax()) * 0.5f;

            const float stanceH = actor.isProne ? 0.26f : (actor.isDowned ? 0.72f : (actor.isCrouching ? 0.88f : 1.28f));
            glm::vec3 gripWorldPos = actor.position + glm::vec3(0.0f, stanceH + procBobY, 0.0f);
            if (!hasSkinnedPose) {
                const float yawRad = glm::radians(-actor.yawDeg - 90.0f);
                const glm::vec3 rightVec(std::cos(yawRad), 0.0f, -std::sin(yawRad));
                const glm::vec3 fwdVec(-std::sin(yawRad), 0.0f, -std::cos(yawRad));
                gripWorldPos += rightVec * 0.22f + fwdVec * 0.18f;
            }
            if (hasSkinnedPose && rig.rightHandNode >= 0 &&
                static_cast<size_t>(rig.rightHandNode) < pose.nodeWorldMatrices.size()) {
                const glm::mat4 handWorld = mtx * pose.nodeWorldMatrices[static_cast<size_t>(rig.rightHandNode)];
                gripWorldPos = glm::vec3(handWorld[3]);
            }

            const float wLen = ((wSz.x > wSz.z * 1.15f) ? wSz.x : wSz.z) * wScale;
            glm::mat4 wMtx = glm::translate(glm::mat4(1.0f), gripWorldPos);
            wMtx = glm::rotate(wMtx, glm::radians(-actor.yawDeg - 90.0f + 4.5f), glm::vec3(0.0f, 1.0f, 0.0f));
            const float catPitch = (wCat == gameplay::weapons::WeaponCategory::Pistol) ? 2.0f
                : ((wCat == gameplay::weapons::WeaponCategory::Melee) ? -22.0f : 0.0f);
            wMtx = glm::rotate(wMtx, glm::radians(actor.pitchDeg * 0.65f + catPitch + (actor.isFiring ? 3.2f : 0.0f)), glm::vec3(1.0f, 0.0f, 0.0f));
            const float recoilZ = actor.isFiring ? 0.032f : 0.0f;
            wMtx = glm::translate(wMtx, glm::vec3(-0.025f, 0.01f, -wLen * 0.26f + recoilZ));
            const bool isPlusXRealistic =
                actor.weaponModelPath.find("models/weapons/") != std::string::npos &&
                actor.weaponModelPath.find("models/weapons/fallbacks/") == std::string::npos &&
                actor.weaponModelPath.find("stick_grenade") == std::string::npos &&
                actor.weaponModelPath.find("grenade_") == std::string::npos;
            if (isPlusXRealistic || wSz.x > wSz.z * 1.15f) {
                wMtx = glm::rotate(wMtx, glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            } else if (wSz.z > wSz.x * 1.35f &&
                       wCat != gameplay::weapons::WeaponCategory::Melee &&
                       wCat != gameplay::weapons::WeaponCategory::Grenade) {
                wMtx = glm::rotate(wMtx, glm::radians(180.0f), glm::vec3(0.0f, 1.0f, 0.0f));
            }
            wMtx = glm::scale(wMtx, glm::vec3(wScale));
            wMtx = glm::translate(wMtx, -wCenter);
            const glm::vec4 camoTint = actor.isLocalPlayer ? localCamoTint : glm::vec4(1.0f);
            const float tpCamoScale = (actor.isLocalPlayer && !localCamoTexturePath.empty())
                ? (2.8f / std::max({wSz.x, wSz.y, wSz.z, 0.25f}))
                : 0.0f;
            if (tpCamoScale > 0.0f) renderer.SetWeaponCamoTexture(localCamoTexturePath, tpCamoScale);
            // Third-person weapon meshes skip dynamic shadow submission because the
            // character body already casts a near shadow and 13-material weapons add excess draws.
            renderer.DrawTintedModel(*tpWeapon, wMtx, camoTint, 0.0f, false);
            if (actor.weaponId == "pistol_akimbo" && wCat == gameplay::weapons::WeaponCategory::Pistol) {
                glm::vec3 leftGripPos = actor.position + glm::vec3(0.0f, stanceH + procBobY, 0.0f);
                if (hasSkinnedPose && rig.leftHandNode >= 0 &&
                    static_cast<size_t>(rig.leftHandNode) < pose.nodeWorldMatrices.size()) {
                    const glm::mat4 handL = mtx * pose.nodeWorldMatrices[static_cast<size_t>(rig.leftHandNode)];
                    leftGripPos = glm::vec3(handL[3]);
                } else {
                    const float yawRad = glm::radians(-actor.yawDeg - 90.0f);
                    const glm::vec3 rightVec(std::cos(yawRad), 0.0f, -std::sin(yawRad));
                    const glm::vec3 fwdVec(-std::sin(yawRad), 0.0f, -std::cos(yawRad));
                    leftGripPos += -rightVec * 0.22f + fwdVec * 0.18f;
                }
                glm::mat4 lMtx = glm::translate(glm::mat4(1.0f), leftGripPos);
                lMtx = glm::rotate(lMtx, glm::radians(-actor.yawDeg - 90.0f - 4.5f), glm::vec3(0.0f, 1.0f, 0.0f));
                lMtx = glm::rotate(lMtx, glm::radians(actor.pitchDeg * 0.65f + catPitch + (actor.isFiring ? 3.2f : 0.0f)), glm::vec3(1.0f, 0.0f, 0.0f));
                lMtx = glm::translate(lMtx, glm::vec3(0.025f, 0.01f, -wLen * 0.26f + recoilZ));
                if (isPlusXRealistic || wSz.x > wSz.z * 1.15f) {
                    lMtx = glm::rotate(lMtx, glm::radians(90.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                }
                lMtx = glm::scale(lMtx, glm::vec3(wScale));
                lMtx = glm::translate(lMtx, -wCenter);
                renderer.DrawTintedModel(*tpWeapon, lMtx, camoTint, 0.0f, false);
            }
            if (tpCamoScale > 0.0f) renderer.SetWeaponCamoTexture("", 0.0f);
        }
    }
}

void ActorRenderer::RenderMapShowcase(
    engine::renderer::Renderer& renderer,
    const game::assets::AssetLibrary& assets,
    const engine::renderer::GpuModel& arenaModel,
    const engine::scene::MapConfig& mapConfig,
    float orbitTimeSec,
    float manualYawDeg,
    float manualPitchDeg,
    float zoomScale,
    bool autoOrbit) {
    if (!renderer.HasMapPreviewTexture() || !arenaModel.IsValid()) return;
    const glm::vec3 mCenter = (mapConfig.boundsMin + mapConfig.boundsMax) * 0.5f;
    const float span = std::max({
        mapConfig.boundsMax.x - mapConfig.boundsMin.x,
        mapConfig.boundsMax.z - mapConfig.boundsMin.z,
        26.0f});
    const float orbAngle = (autoOrbit ? (orbitTimeSec * 0.22f) : 0.0f) + glm::radians(manualYawDeg);
    const float radius = (span * 0.68f) / std::clamp(zoomScale, 0.55f, 2.20f);
    const float elev = std::clamp(0.50f + manualPitchDeg * 0.011f, 0.18f, 1.15f);
    const glm::vec3 eye(
        mCenter.x + std::cos(orbAngle) * radius,
        mCenter.y + radius * elev,
        mCenter.z + std::sin(orbAngle) * radius);
    renderer.BeginMapPreview(eye, glm::vec3(mCenter.x, 1.2f, mCenter.z));
    renderer.DrawPreviewModel(arenaModel, glm::mat4(1.0f));
    WorldPropRenderer::RenderMapProps(renderer, assets, mapConfig, false, true);
}

void ActorRenderer::RenderOperatorShowcase(
    engine::renderer::Renderer& renderer,
    const game::assets::AssetLibrary& assets,
    const std::string& operatorId,
    uint32_t skinIndex,
    float orbitTimeSec,
    float manualYawDeg,
    float manualPitchDeg,
    float zoomScale,
    bool autoOrbit) {
    if (!renderer.HasPreviewTexture()) return;
    const auto* rigPtr = !operatorId.empty() ? assets.RigForOperator(operatorId) : assets.RigForSkinIndex(skinIndex);
    if (!rigPtr) rigPtr = assets.RigForSkinIndex(skinIndex);
    if (!rigPtr || !rigPtr->gpu.IsValid()) return;
    const auto& rig = *rigPtr;

    renderer.BeginOperatorPreview();
    const float modelHeight = std::max(0.1f, rig.gpu.AabbMax().y - rig.gpu.AabbMin().y);
    const float clampedZoom = std::clamp(zoomScale, 0.70f, 2.10f);
    const float opScale = (0.86f * clampedZoom) / modelHeight;
    const float swayDeg = autoOrbit ? (std::sin(orbitTimeSec * 0.8f) * 26.0f) : 0.0f;
    const float facingDeg = (rig.facesPositiveZ ? 0.0f : 180.0f) + swayDeg + manualYawDeg;
    glm::mat4 om = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.50f * (1.0f - clampedZoom), 0.0f));
    om = glm::rotate(om, glm::radians(manualPitchDeg), glm::vec3(1.0f, 0.0f, 0.0f));
    om = glm::rotate(om, glm::radians(facingDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    om = glm::scale(om, glm::vec3(opScale));
    om = glm::translate(om, glm::vec3(
        -(rig.gpu.AabbMin().x + rig.gpu.AabbMax().x) * 0.5f,
        -rig.gpu.AabbMin().y,
        -(rig.gpu.AabbMin().z + rig.gpu.AabbMax().z) * 0.5f));
    if (rig.cpu.has_value() && rig.cpu->HasSkins() && rig.idleClip >= 0) {
        engine::assets::EvaluatedPose idlePose;
        engine::assets::SkeletalAnimator::EvaluatePose(
            *rig.cpu, rig.idleClip, orbitTimeSec, rig.idleClip, orbitTimeSec, 0.0f, idlePose,
            true, 0.0f, 0.0f, 0.0f, false, orbitTimeSec);
        renderer.DrawPreviewSkinnedModel(rig.gpu, *rig.cpu, om, idlePose, rig.tintColor);
    } else {
        renderer.DrawPreviewModel(rig.gpu, om, rig.tintColor);
    }
}

void ActorRenderer::RenderWeaponShowcase(
    engine::renderer::Renderer& renderer,
    gameplay::player::FirstPersonViewmodel& viewmodel,
    const gameplay::weapons::WeaponDatabase& weaponDb,
    const gameplay::weapons::AttachmentDatabase& attachmentDb,
    const std::string& weaponId,
    const gameplay::weapons::EquippedAttachments& attachments,
    const glm::vec4& camoTint,
    const std::string& camoTexturePath,
    float orbitTimeSec,
    float manualYawDeg,
    float manualPitchDeg,
    float zoomScale,
    bool autoOrbit) {
    if (!renderer.HasPreviewTexture()) return;
    viewmodel.SetCamoTint(camoTint);
    viewmodel.SetCamoTexture(camoTexturePath);
    if (const auto* wDef = weaponDb.Find(weaponId)) {
        std::string optPath;
        std::string brlPath;
        std::string magPath;
        std::string gripPath;
        std::string laserPath;
        if (const auto* opt = attachmentDb.Find(attachments.opticId)) optPath = opt->modelPath;
        if (const auto* brl = attachmentDb.Find(attachments.barrelId)) brlPath = brl->modelPath;
        if (const auto* mag = attachmentDb.Find(attachments.magazineId)) magPath = mag->modelPath;
        if (const auto* grp = attachmentDb.Find(attachments.gripId)) gripPath = grp->modelPath;
        if (const auto* las = attachmentDb.Find(attachments.laserId)) laserPath = las->modelPath;
        renderer.BeginWeaponPreview();
        const float autoSpinRad = autoOrbit ? (std::sin(orbitTimeSec * 0.85f) * glm::radians(16.0f)) : 0.0f;
        const float spinRad = autoSpinRad + glm::radians(manualYawDeg);
        const float pitchRad = glm::radians(manualPitchDeg);
        viewmodel.RenderWeaponPreview(
            renderer, wDef->category, wDef->modelPath, optPath, brlPath,
            spinRad, magPath, gripPath, laserPath, weaponId == "pistol_akimbo",
            pitchRad, zoomScale);
    }
}

void ActorRenderer::RenderItemShowcase(
    engine::renderer::Renderer& renderer,
    const game::assets::AssetLibrary& assets,
    const std::string& itemId,
    float orbitTimeSec,
    float manualYawDeg,
    float manualPitchDeg,
    float zoomScale,
    bool autoOrbit) {
    if (!renderer.HasPreviewTexture()) return;

    const engine::renderer::GpuModel* model = nullptr;
    glm::vec4 tint(1.0f);
    if (itemId == "frag") model = &assets.grenadeFragModel;
    else if (itemId == "smoke") model = &assets.grenadeSmokeModel;
    else if (itemId == "flash") model = &assets.grenadeFlashModel;
    else if (itemId == "molotov") model = &assets.grenadeThermiteModel;
    else if (itemId == "decoy") { model = assets.fieldRadioModel.IsValid() ? &assets.fieldRadioModel : &assets.grenadeFlashModel; tint = glm::vec4(0.75f, 0.94f, 1.0f, 1.0f); }
    else if (itemId == "emp") { model = assets.empCanisterModel.IsValid() ? &assets.empCanisterModel : &assets.grenadeFlashModel; tint = glm::vec4(0.70f, 0.90f, 1.0f, 1.0f); }
    else if (itemId == "armor_light") { model = &assets.helmetModel; tint = glm::vec4(0.72f, 0.92f, 0.84f, 1.0f); }
    else if (itemId == "armor_tactical") { model = &assets.helmetModel; tint = glm::vec4(0.72f, 0.84f, 1.0f, 1.0f); }
    else if (itemId == "armor_heavy") { model = &assets.helmetModel; tint = glm::vec4(1.0f, 0.78f, 0.56f, 1.0f); }
    else if (itemId == "plate") { model = &assets.helmetModel; tint = glm::vec4(0.84f, 0.90f, 0.96f, 1.0f); }
    else if (itemId == "c4") model = &assets.c4Model;
    else if (itemId == "shield") model = &assets.riotShieldModel;
    else if (itemId == "uav") model = &assets.droneModel;
    else if (itemId == "carepackage") model = &assets.supplyDropModel;
    else if (itemId == "airstrike") model = &assets.bombCaseModel;
    else if (itemId == "gadget_sentry") model = &assets.autoTurretModel;
    else if (itemId == "gadget_barricade") model = &assets.constructionBarrierModel;
    else if (itemId == "gadget_trophy") model = &assets.trophyPodModel;
    else if (itemId == "gadget_sensor") model = assets.fieldRadioModel.IsValid() ? &assets.fieldRadioModel : &assets.trophyPodModel;
    else if (itemId == "gadget_claymore") model = &assets.c4Model;
    else if (itemId == "gadget_jammer") model = assets.jammerPodModel.IsValid() ? &assets.jammerPodModel : &assets.fieldRadioModel;
    else if (itemId == "gadget_trauma") model = assets.traumaStationModel.IsValid() ? &assets.traumaStationModel : &assets.medBoxModel;
    else if (itemId == "gadget_shocktrap") model = &assets.c4Model;
    else if (itemId == "recon_drone") model = assets.reconDroneModel.IsValid() ? &assets.reconDroneModel : &assets.droneModel;
    else model = &assets.grenadeFragModel;

    if (!model || !model->IsValid()) return;
    const glm::vec3 bMin = model->AabbMin();
    const glm::vec3 bMax = model->AabbMax();
    const glm::vec3 size = bMax - bMin;
    const float maxDim = std::max({size.x, size.y, size.z, 0.01f});
    const float scale = (0.195f * std::clamp(zoomScale, 0.65f, 2.10f)) / maxDim;
    const glm::vec3 center = (bMin + bMax) * 0.5f;

    const float autoSpinRad = autoOrbit ? (std::sin(orbitTimeSec * 0.9f) * glm::radians(28.0f)) : 0.0f;
    glm::mat4 m = glm::rotate(glm::mat4(1.0f), glm::radians(12.0f + manualPitchDeg), glm::vec3(1.0f, 0.0f, 0.0f));
    m = glm::rotate(m, autoSpinRad + glm::radians(manualYawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, glm::vec3(scale));
    m = glm::translate(m, -center);

    renderer.BeginWeaponPreview();
    renderer.DrawPreviewModel(*model, m, tint, 1.25f);
}

} // namespace game::scene
