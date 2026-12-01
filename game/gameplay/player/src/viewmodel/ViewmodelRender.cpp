#include "gameplay/player/FirstPersonViewmodel.hpp"
#include "viewmodel/ViewmodelHelpers.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace gameplay::player {

using detail::AlignBarrelToNegZRad;
using detail::PoseForCategory;
using detail::CameraBasis;

void FirstPersonViewmodel::Render(
    engine::renderer::Renderer& renderer,
    const engine::renderer::Camera& camera,
    gameplay::weapons::WeaponCategory category,
    const std::string& weaponModelPath,
    const std::string& opticModelPath,
    const std::string& barrelModelPath,
    bool previewPass,
    const std::string& cookedThrowablePath,
    const std::string& magModelPath,
    const std::string& gripModelPath,
    const std::string& laserModelPath,
    bool isAkimbo) const {
    const engine::renderer::GpuModel* model = FindOrFallback(category, weaponModelPath);
    if (!model) {
        return;
    }

    const auto& pose = PoseForCategory(category);
    const glm::vec3 bMin = model->AabbMin();
    const glm::vec3 bMax = model->AabbMax();
    const glm::vec3 bSize = bMax - bMin;
    const float maxDim = std::max({bSize.x, bSize.y, bSize.z, 0.01f});
    const float normScale = pose.targetLen / maxDim;
    const glm::vec3 bCenter = (bMin + bMax) * 0.5f;

    const bool isFirearm = category != gameplay::weapons::WeaponCategory::Melee &&
                           category != gameplay::weapons::WeaponCategory::Grenade;
    const bool isLongGun = isFirearm && category != gameplay::weapons::WeaponCategory::Pistol;
    const bool hasIntegratedOptic = detail::HasIntegratedOptic(weaponModelPath);
    const bool hasModeledFurniture = detail::HasModeledWeaponFurniture(weaponModelPath);
    const engine::renderer::GpuModel* opticModel =
        (isLongGun && !hasIntegratedOptic && !opticModelPath.empty())
            ? FindOrFallback(category, opticModelPath)
            : nullptr;
    const engine::renderer::GpuModel* barrelModel =
        (isLongGun && !barrelModelPath.empty())
            ? FindOrFallback(category, barrelModelPath)
            : nullptr;
    const engine::renderer::GpuModel* magAttachModel =
        (isLongGun && !magModelPath.empty())
            ? FindOrFallback(category, magModelPath)
            : nullptr;
    const engine::renderer::GpuModel* gripAttachModel =
        (isLongGun && !gripModelPath.empty())
            ? FindOrFallback(category, gripModelPath)
            : nullptr;
    const engine::renderer::GpuModel* laserAttachModel =
        (isFirearm && !laserModelPath.empty())
            ? FindOrFallback(category, laserModelPath)
            : nullptr;

    const bool showOpticMesh = (opticModel != nullptr && opticModel->IsValid() &&
                                m_extraModels.find(opticModelPath) != m_extraModels.end());
    const glm::mat4 camBasis = CameraBasis(camera);
    glm::mat4 weaponFrame = ComputeWeaponFrame(category, model, showOpticMesh, hasIntegratedOptic);
    if (previewPass) {
        // Pull the first-person rig back slightly so the full receiver & muzzle fit boldly in the showcase.
        weaponFrame = glm::scale(weaponFrame, glm::vec3(0.82f));
    }

    // Render viewmodel in an isolated pass with cleared depth so it never clips walls.
    if (previewPass) renderer.BeginPreviewViewmodelPass(camera, camera.FovYDeg());
    else renderer.BeginViewmodelPass(camera, 56.0f);

    const float yawAlignRad = AlignBarrelToNegZRad(*model, category, weaponModelPath);
    const float camoScale = !m_camoTexturePath.empty() ? (2.8f / maxDim) : 0.0f;
    auto buildWeaponBodyMtx = [&](const glm::mat4& frame) {
        glm::mat4 m = glm::rotate(frame, yawAlignRad, glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(normScale));
        return glm::translate(m, -bCenter);
    };
    renderer.SetWeaponCamoTexture(m_camoTexturePath, camoScale);
    if (isAkimbo && category == gameplay::weapons::WeaponCategory::Pistol) {
        const glm::mat4 rightFrame = glm::translate(weaponFrame, glm::vec3(0.055f, 0.0f, 0.0f));
        const glm::mat4 leftFrame = glm::translate(weaponFrame, glm::vec3(-0.275f, 0.0f, 0.015f));
        renderer.DrawTintedModel(*model, camBasis * buildWeaponBodyMtx(rightFrame), m_camoTint, 0.0f, false);
        renderer.DrawTintedModel(*model, camBasis * buildWeaponBodyMtx(leftFrame), m_camoTint, 0.0f, false);
    } else {
        renderer.DrawTintedModel(*model, camBasis * buildWeaponBodyMtx(weaponFrame), m_camoTint, 0.0f, false);
    }
    renderer.SetWeaponCamoTexture("", 0.0f);

    // Visible raised grenade & gloved right hand when cooking selected throwable [Hold G]
    if (m_cookingGrenade) {
        const std::string& gPath = cookedThrowablePath.empty() ? std::string("models/weapons/grenade_frag.glb") : cookedThrowablePath;
        const auto* grenModel = FindOrFallback(gameplay::weapons::WeaponCategory::Grenade, gPath);
        if (grenModel && grenModel->IsValid()) {
            const float shake = std::sin(m_cookProgress * 45.0f) * 0.007f * m_cookProgress;
            const float raise = std::min(1.0f, m_cookProgress * 3.0f);
            glm::mat4 gm = glm::translate(
                glm::mat4(1.0f),
                glm::vec3(0.20f + shake, -0.14f + 0.07f * raise, -0.34f));
            gm = glm::rotate(gm, glm::radians(-22.0f + m_cookProgress * 24.0f), glm::vec3(1.0f, 0.0f, 0.0f));
            const glm::vec3 gSz = grenModel->AabbMax() - grenModel->AabbMin();
            const float gScale = 0.145f / std::max({gSz.x, gSz.y, gSz.z, 0.01f});
            glm::mat4 gBody = glm::scale(gm, glm::vec3(gScale));
            gBody = glm::translate(gBody, -(grenModel->AabbMin() + grenModel->AabbMax()) * 0.5f);
            const glm::vec4 cookTint = glm::mix(glm::vec4(1.0f), glm::vec4(1.0f, 0.45f, 0.32f, 1.0f), m_cookProgress);
            renderer.DrawTintedModel(*grenModel, camBasis * gBody, cookTint, 0.45f * m_cookProgress, false);

            // Hand holding the cooked throwable
            if (m_fpGloveModel.IsValid()) {
                glm::mat4 gh = glm::translate(gm, glm::vec3(0.0f, -0.025f, 0.028f));
                gh = glm::rotate(gh, glm::radians(-25.0f), glm::vec3(1.0f, 0.0f, 0.0f));
                gh = glm::scale(gh, glm::vec3(0.052f, 0.052f, 0.090f));
                renderer.DrawModel(m_fpGloveModel, camBasis * gh, false);
            }
        }
    }

    const float worldHeight = bSize.y * normScale;
    const float worldLen = ((bSize.x > bSize.z * 1.15f) ? bSize.x : bSize.z) * normScale;

    auto drawArmPart = [&](
        const engine::renderer::GpuModel& part,
        const glm::vec3& pos,
        const glm::vec3& rotDeg,
        const glm::vec3& size,
        float emissive = 0.0f) {
        if (!part.IsValid()) return;
        const bool isArmPart =
            &part == &m_fpGloveModel || &part == &m_fpKnuckleModel ||
            &part == &m_fpFingerModel || &part == &m_fpCuffModel ||
            &part == &m_fpSleeveModel || &part == &m_fpWatchFaceModel;
        const glm::vec3 finalSize = isArmPart ? size * 2.0f : size;
        glm::mat4 m = glm::translate(weaponFrame, pos);
        m = glm::rotate(m, glm::radians(rotDeg.y), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::rotate(m, glm::radians(rotDeg.x), glm::vec3(1.0f, 0.0f, 0.0f));
        m = glm::rotate(m, glm::radians(rotDeg.z), glm::vec3(0.0f, 0.0f, 1.0f));
        m = glm::scale(m, finalSize);
        renderer.DrawTintedModel(part, camBasis * m, glm::vec4(1.0f), emissive, false);
    };

    // Mount visible 3D optic, open collimator reticle pip & reciprocating bolt on firearms
    if (showOpticMesh) {
        const auto& att = *opticModel;
        const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
        const float aScale = std::clamp(worldLen * 0.16f, 0.052f, 0.092f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
        const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
        glm::mat4 optMtx = glm::translate(weaponFrame, glm::vec3(0.0f, worldHeight * 0.44f, 0.025f));
        optMtx = glm::rotate(optMtx, AlignBarrelToNegZRad(att, category, opticModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
        optMtx = glm::scale(optMtx, glm::vec3(aScale));
        optMtx = glm::translate(optMtx, -aCenter);
        renderer.DrawTintedModel(att, camBasis * optMtx, m_camoTint, 0.0f, false);

        // Glowing holographic collimator dot framed cleanly above optic rail
        if (m_fpSightDotModel.IsValid()) {
            const float sightY = worldHeight * 0.50f + 0.034f;
            drawArmPart(m_fpSightDotModel, glm::vec3(0.0f, sightY, 0.025f), glm::vec3(0.0f), glm::vec3(0.0024f, 0.0024f, 0.002f), 3.4f);
        }
    } else if (isFirearm && !hasIntegratedOptic && !hasModeledFurniture) {
        // Flush three-dot glowing tritium iron sight bases seated directly onto the upper rail
        const float sightY = worldHeight * 0.50f + 0.008f;
        const float frontZ = -worldLen * 0.40f;
        const float rearZ = 0.055f;
        drawArmPart(m_fpSightPostModel, glm::vec3(0.0f, sightY - 0.004f, frontZ), glm::vec3(90.0f, 0.0f, 0.0f), glm::vec3(0.0045f, 0.005f, 0.011f));
        drawArmPart(m_fpSightDotModel, glm::vec3(0.0f, sightY + 0.001f, frontZ), glm::vec3(0.0f), glm::vec3(0.0024f, 0.0024f, 0.003f), 3.0f);
        drawArmPart(m_fpSightPostModel, glm::vec3(-0.011f, sightY - 0.003f, rearZ), glm::vec3(90.0f, 0.0f, 0.0f), glm::vec3(0.0055f, 0.005f, 0.011f));
        drawArmPart(m_fpSightPostModel, glm::vec3( 0.011f, sightY - 0.003f, rearZ), glm::vec3(90.0f, 0.0f, 0.0f), glm::vec3(0.0055f, 0.005f, 0.011f));
        drawArmPart(m_fpSightDotModel, glm::vec3(-0.011f, sightY - 0.001f, rearZ), glm::vec3(0.0f), glm::vec3(0.0019f, 0.0019f, 0.0025f), 2.0f);
        drawArmPart(m_fpSightDotModel, glm::vec3( 0.011f, sightY - 0.001f, rearZ), glm::vec3(0.0f), glm::vec3(0.0019f, 0.0019f, 0.0025f), 2.0f);
    }

    if (isFirearm && !hasModeledFurniture) {
        // Reciprocating metallic charging handle / bolt carrier kicking back on every shot
        const float boltRack = (m_reloadDip > 0.1f)
            ? std::exp(-std::pow((m_reloadPhase - 0.82f) * 10.0f, 2.0f)) * 0.048f
            : 0.0f;
        const float boltTravel = m_recoilKick * 0.045f + boltRack;
        drawArmPart(
            m_fpBoltModel,
            glm::vec3(0.022f, worldHeight * 0.16f, -0.02f + boltTravel),
            glm::vec3(0.0f),
            glm::vec3(0.011f, 0.014f, 0.068f));
        drawArmPart(
            m_fpBoltModel,
            glm::vec3(0.030f, worldHeight * 0.16f, 0.008f + boltTravel),
            glm::vec3(0.0f, 90.0f, 0.0f),
            glm::vec3(0.008f, 0.009f, 0.020f));
    }

    if (barrelModel && barrelModel->IsValid() &&
        m_extraModels.find(barrelModelPath) != m_extraModels.end()) {
        const auto& att = *barrelModel;
        const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
        const float aScale = std::clamp(worldLen * 0.16f, 0.05f, 0.10f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
        const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
        const float attLen = std::max(aSz.x, aSz.z) * aScale;
        glm::mat4 brlMtx = glm::translate(weaponFrame, glm::vec3(0.0f, worldHeight * 0.19f, -(worldLen * 0.46f + attLen * 0.28f)));
        brlMtx = glm::rotate(brlMtx, AlignBarrelToNegZRad(att, category, barrelModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
        brlMtx = glm::scale(brlMtx, glm::vec3(aScale));
        brlMtx = glm::translate(brlMtx, -aCenter);
        renderer.DrawTintedModel(att, camBasis * brlMtx, m_camoTint, 0.0f, false);
    }

    // Mount attached extended/drum magazine (animates downward smoothly during reload mag-swap!)
    if (magAttachModel && magAttachModel->IsValid() &&
        m_extraModels.find(magModelPath) != m_extraModels.end()) {
        const auto& att = *magAttachModel;
        const float magDropOff = (m_reloadDip > 0.05f && m_reloadPhase < 0.72f)
            ? std::sin(std::clamp(m_reloadPhase / 0.72f, 0.0f, 1.0f) * 3.14159265f) * 0.14f * m_reloadDip
            : 0.0f;
        const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
        const float aScale = std::clamp(worldLen * 0.24f, 0.09f, 0.18f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
        const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
        glm::mat4 magMtx = glm::translate(weaponFrame, glm::vec3(0.0f, -worldHeight * 0.26f - magDropOff, -worldLen * 0.06f));
        magMtx = glm::rotate(magMtx, AlignBarrelToNegZRad(att, category, magModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
        magMtx = glm::scale(magMtx, glm::vec3(aScale));
        magMtx = glm::translate(magMtx, glm::vec3(-aCenter.x, -att.AabbMax().y, -aCenter.z));
        renderer.DrawTintedModel(att, camBasis * magMtx, m_camoTint, 0.0f, false);
    }

    // Mount attached vertical/angled foregrip cleanly under lower rail
    const bool hasForegrip = gripAttachModel && gripAttachModel->IsValid() &&
        m_extraModels.find(gripModelPath) != m_extraModels.end();
    if (hasForegrip) {
        const auto& att = *gripAttachModel;
        const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
        const float aScale = std::clamp(worldLen * 0.14f, 0.055f, 0.095f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
        const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
        glm::mat4 gMtx = glm::translate(weaponFrame, glm::vec3(0.0f, -worldHeight * 0.06f, -worldLen * 0.23f));
        gMtx = glm::rotate(gMtx, AlignBarrelToNegZRad(att, category, gripModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
        gMtx = glm::scale(gMtx, glm::vec3(aScale));
        gMtx = glm::translate(gMtx, glm::vec3(-aCenter.x, -att.AabbMax().y, -aCenter.z));
        renderer.DrawTintedModel(att, camBasis * gMtx, glm::vec4(1.0f), 0.0f, false);
    }

    // Mount side-rail tactical flashlight or laser emitter module cleanly onto firearms
    if (laserAttachModel && laserAttachModel->IsValid() &&
        m_extraModels.find(laserModelPath) != m_extraModels.end()) {
        const auto& att = *laserAttachModel;
        const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
        const float aScale = std::clamp(worldLen * 0.14f, 0.045f, 0.088f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
        const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
        glm::mat4 lMtx = glm::translate(weaponFrame, glm::vec3(0.022f, worldHeight * 0.10f, -worldLen * 0.28f));
        lMtx = glm::rotate(lMtx, AlignBarrelToNegZRad(att, category, laserModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
        lMtx = glm::scale(lMtx, glm::vec3(aScale));
        lMtx = glm::translate(lMtx, -aCenter);
        renderer.DrawTintedModel(att, camBasis * lMtx, glm::vec4(1.0f), 0.05f, false);
    }

    // Articulated First-Person Tactical Operator Arms, Fingers, Hard-Knuckle Gloves & Smart Watch
    const glm::vec3& rGrip = pose.rightGrip;
    drawArmPart(m_fpGloveModel, rGrip, glm::vec3(-16.0f, -6.0f, 0.0f), glm::vec3(0.036f, 0.032f, 0.072f));
    drawArmPart(m_fpKnuckleModel, rGrip + glm::vec3(0.014f, 0.008f, -0.012f), glm::vec3(-16.0f, -6.0f, 0.0f), glm::vec3(0.014f, 0.018f, 0.044f));
    for (int f = 0; f < 3; ++f) {
        drawArmPart(
            m_fpFingerModel,
            rGrip + glm::vec3(-0.012f, -0.006f - f * 0.011f, -0.022f + f * 0.008f),
            glm::vec3(10.0f, -68.0f, 14.0f),
            glm::vec3(0.011f, 0.011f, 0.038f));
    }
    drawArmPart(m_fpFingerModel, rGrip + glm::vec3(-0.010f, 0.016f, -0.008f), glm::vec3(-18.0f, -25.0f, 0.0f), glm::vec3(0.012f, 0.012f, 0.036f));
    const glm::vec3 rCuffPos = rGrip + glm::vec3(0.015f, -0.006f, 0.042f);
    drawArmPart(m_fpCuffModel, rCuffPos, glm::vec3(8.0f, 14.0f, -4.0f), glm::vec3(0.042f, 0.036f, 0.032f));
    drawArmPart(m_fpSleeveModel, rCuffPos + glm::vec3(0.028f, -0.018f, 0.098f), glm::vec3(10.0f, 16.0f, -4.0f), glm::vec3(0.052f, 0.046f, 0.22f));

    if (isFirearm) {
        glm::vec3 reloadHandDelta(0.0f);
        glm::vec3 reloadRotDelta(0.0f);
        const bool droppingMag = (m_reloadDip > 0.08f) && (m_reloadPhase > 0.10f && m_reloadPhase < 0.72f);
        if (m_reloadDip > 0.05f) {
            const float magDrop = std::sin(std::clamp(m_reloadPhase / 0.62f, 0.0f, 1.0f) * 3.14159265f);
            const float boltPull = std::exp(-std::pow((m_reloadPhase - 0.82f) * 10.0f, 2.0f));
            reloadHandDelta = glm::vec3(
                -0.02f * magDrop + 0.025f * boltPull,
                -0.11f * magDrop + 0.068f * boltPull,
                0.08f * magDrop + 0.085f * boltPull) * m_reloadDip;
            reloadRotDelta = glm::vec3(-26.0f * magDrop + 16.0f * boltPull, 16.0f * magDrop, -12.0f * magDrop) * m_reloadDip;
        }
        const float adsArmDrop = -0.024f * m_adsBlend;
        const glm::vec3 gripPull = hasForegrip ? glm::vec3(0.008f, -0.042f, -0.018f) : glm::vec3(0.0f);
        const glm::vec3 lHandPos = pose.leftGrip + gripPull + reloadHandDelta + glm::vec3(0.0f, adsArmDrop, 0.0f);
        drawArmPart(m_fpGloveModel, lHandPos, glm::vec3(2.0f, -20.0f, 8.0f) + reloadRotDelta, glm::vec3(0.036f, 0.028f, 0.070f));
        drawArmPart(m_fpKnuckleModel, lHandPos + glm::vec3(-0.011f, 0.008f, -0.012f), glm::vec3(2.0f, -20.0f, 8.0f) + reloadRotDelta, glm::vec3(0.013f, 0.015f, 0.042f));
        for (int f = 0; f < 3; ++f) {
            drawArmPart(
                m_fpFingerModel,
                lHandPos + glm::vec3(0.004f, 0.004f, -0.020f + f * 0.011f),
                glm::vec3(28.0f, -58.0f, -10.0f) + reloadRotDelta * 0.5f,
                glm::vec3(0.009f, 0.009f, 0.028f));
        }
        drawArmPart(m_fpFingerModel, lHandPos + glm::vec3(-0.005f, 0.012f, -0.016f), glm::vec3(6.0f, -10.0f, 0.0f) + reloadRotDelta * 0.5f, glm::vec3(0.010f, 0.010f, 0.028f));

        // Wrist cuff + sleeve mathematically colinear (+14 deg X pitches front -Z UP into cuff)
        const glm::vec3 cuffPos = lHandPos + glm::vec3(-0.012f, -0.004f, 0.036f);
        drawArmPart(m_fpCuffModel, cuffPos, glm::vec3(8.0f, -24.0f, 8.0f) + reloadRotDelta * 0.6f, glm::vec3(0.040f, 0.032f, 0.032f));
        drawArmPart(m_fpWatchFaceModel, cuffPos + glm::vec3(-0.004f, 0.015f, -0.002f), glm::vec3(8.0f, -24.0f, 8.0f) + reloadRotDelta * 0.6f, glm::vec3(0.012f, 0.004f, 0.012f), 0.14f);
        drawArmPart(m_fpSleeveModel, cuffPos + glm::vec3(-0.046f, -0.025f, 0.094f), glm::vec3(14.0f, -26.0f, 10.0f) + reloadRotDelta * 0.3f, glm::vec3(0.048f, 0.040f, 0.22f));

        // Detaching / inserting spare magazine in left palm mid-reload
        if (droppingMag && isLongGun) {
            drawArmPart(
                m_fpMagModel,
                lHandPos + glm::vec3(0.012f, -0.048f, -0.012f),
                glm::vec3(-12.0f, 12.0f, 8.0f) + reloadRotDelta * 0.8f,
                glm::vec3(0.026f, 0.125f, 0.055f));
        }
    } else if (isAkimbo && category == gameplay::weapons::WeaponCategory::Pistol) {
        // Mirrored tactical left hand & cuff supporting the offhand Akimbo pistol.
        const glm::vec3 akLeftGrip = pose.rightGrip + glm::vec3(-0.33f, 0.0f, 0.015f);
        drawArmPart(m_fpGloveModel, akLeftGrip, glm::vec3(-16.0f, 6.0f, 0.0f), glm::vec3(0.036f, 0.032f, 0.072f));
        drawArmPart(m_fpKnuckleModel, akLeftGrip + glm::vec3(-0.014f, 0.008f, -0.012f), glm::vec3(-16.0f, 6.0f, 0.0f), glm::vec3(0.014f, 0.018f, 0.044f));
        for (int f = 0; f < 3; ++f) {
            drawArmPart(
                m_fpFingerModel,
                akLeftGrip + glm::vec3(0.012f, -0.006f - f * 0.011f, -0.022f + f * 0.008f),
                glm::vec3(10.0f, 68.0f, -14.0f),
                glm::vec3(0.011f, 0.011f, 0.038f));
        }
        const glm::vec3 lCuffPos = akLeftGrip + glm::vec3(-0.015f, -0.006f, 0.042f);
        drawArmPart(m_fpCuffModel, lCuffPos, glm::vec3(8.0f, -14.0f, 4.0f), glm::vec3(0.042f, 0.036f, 0.032f));
        drawArmPart(m_fpWatchFaceModel, lCuffPos + glm::vec3(-0.004f, 0.016f, -0.002f), glm::vec3(8.0f, -14.0f, 4.0f), glm::vec3(0.012f, 0.004f, 0.012f), 0.14f);
        drawArmPart(m_fpSleeveModel, lCuffPos + glm::vec3(-0.028f, -0.018f, 0.098f), glm::vec3(10.0f, -16.0f, 4.0f), glm::vec3(0.052f, 0.046f, 0.22f));
    }

    if (previewPass) renderer.EndPreviewViewmodelPass();
    else renderer.EndViewmodelPass();
}

void FirstPersonViewmodel::RenderGameViewPreview(
    engine::renderer::Renderer& renderer,
    gameplay::weapons::WeaponCategory category,
    const std::string& weaponModelPath,
    const std::string& opticModelPath,
    const std::string& barrelModelPath,
    const std::string& magModelPath,
    const std::string& gripModelPath,
    const std::string& laserModelPath,
    bool isAkimbo) const {
    engine::renderer::Camera previewCam;
    previewCam.SetPosition(glm::vec3(0.0f));
    previewCam.SetOrientation(-90.0f, 0.0f);
    // Slightly wider than gameplay FOV so the full first-person pose fits the armory card.
    previewCam.SetPerspective(60.0f, 0.02f, 6.0f);
    Render(renderer, previewCam, category, weaponModelPath, opticModelPath, barrelModelPath, true, "", magModelPath, gripModelPath, laserModelPath, isAkimbo);
}

void FirstPersonViewmodel::RenderWeaponPreview(
    engine::renderer::Renderer& renderer,
    gameplay::weapons::WeaponCategory category,
    const std::string& weaponModelPath,
    const std::string& opticModelPath,
    const std::string& barrelModelPath,
    float spinRad,
    const std::string& magModelPath,
    const std::string& gripModelPath,
    const std::string& laserModelPath,
    bool isAkimbo,
    float pitchRad,
    float zoomScale) const {
    const engine::renderer::GpuModel* model = FindOrFallback(category, weaponModelPath);
    if (!model) {
        return;
    }

    const glm::vec3 bMin = model->AabbMin();
    const glm::vec3 bMax = model->AabbMax();
    const glm::vec3 bSize = bMax - bMin;
    const float maxDim = std::max({bSize.x, bSize.y, bSize.z, 0.01f});
    const float targetPreviewSpan = (category == gameplay::weapons::WeaponCategory::Pistol ||
                                     category == gameplay::weapons::WeaponCategory::Melee ||
                                     category == gameplay::weapons::WeaponCategory::Grenade)
        ? 0.22f
        : 0.40f;
    const float normScale = targetPreviewSpan / maxDim;
    const glm::vec3 bCenter = (bMin + bMax) * 0.5f;

    // Frame weapon in a broadside inspect profile facing right (-82 deg relative to -Z)
    // while supporting user-controlled zoom & pitch/yaw orbit.
    glm::mat4 baseFrame = glm::scale(glm::mat4(1.0f), glm::vec3(std::clamp(zoomScale, 0.65f, 2.25f)));
    baseFrame = glm::rotate(baseFrame, glm::radians(8.0f) + pitchRad, glm::vec3(1.0f, 0.0f, 0.0f));
    baseFrame = glm::rotate(baseFrame, glm::radians(3.0f), glm::vec3(0.0f, 0.0f, 1.0f));
    baseFrame = glm::rotate(baseFrame, glm::radians(-82.0f) + spinRad, glm::vec3(0.0f, 1.0f, 0.0f));

    const float previewCamoScale = !m_camoTexturePath.empty() ? (2.8f / maxDim) : 0.0f;
    auto buildPrevBody = [&](const glm::mat4& frame) {
        glm::mat4 m = glm::rotate(frame, AlignBarrelToNegZRad(*model, category, weaponModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(normScale));
        return glm::translate(m, -bCenter);
    };
    renderer.SetWeaponCamoTexture(m_camoTexturePath, previewCamoScale);
    if (isAkimbo && category == gameplay::weapons::WeaponCategory::Pistol) {
        renderer.DrawPreviewModel(*model, buildPrevBody(glm::translate(baseFrame, glm::vec3(0.028f, 0.010f, 0.036f))), m_camoTint, 1.48f);
        renderer.DrawPreviewModel(*model, buildPrevBody(glm::translate(baseFrame, glm::vec3(-0.028f, -0.010f, -0.036f))), m_camoTint, 1.48f);
    } else {
        renderer.DrawPreviewModel(*model, buildPrevBody(baseFrame), m_camoTint, 1.48f);
    }
    renderer.SetWeaponCamoTexture("", 0.0f);

    const bool isLongGun = category != gameplay::weapons::WeaponCategory::Pistol &&
                           category != gameplay::weapons::WeaponCategory::Melee &&
                           category != gameplay::weapons::WeaponCategory::Grenade;
    const float worldHeight = bSize.y * normScale;
    const float worldLen = ((bSize.x > bSize.z * 1.15f) ? bSize.x : bSize.z) * normScale;

    const bool hasIntegratedOptic = detail::HasIntegratedOptic(weaponModelPath);
    if (isLongGun && !hasIntegratedOptic && !opticModelPath.empty()) {
        if (const auto it = m_extraModels.find(opticModelPath); it != m_extraModels.end() && it->second.IsValid()) {
            const auto& att = it->second;
            const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
            const float aScale = std::clamp(worldLen * 0.18f, 0.06f, 0.11f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
            const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
            glm::mat4 optMtx = glm::translate(baseFrame, glm::vec3(0.0f, worldHeight * 0.34f, 0.01f));
            optMtx = glm::rotate(optMtx, AlignBarrelToNegZRad(att, category, opticModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
            optMtx = glm::scale(optMtx, glm::vec3(aScale));
            optMtx = glm::translate(optMtx, -aCenter);
            renderer.DrawPreviewModel(att, optMtx, glm::vec4(1.0f), 1.25f);
        }
    }
    if (isLongGun && !barrelModelPath.empty()) {
        if (const auto it = m_extraModels.find(barrelModelPath); it != m_extraModels.end() && it->second.IsValid()) {
            const auto& att = it->second;
            const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
            const float aScale = std::clamp(worldLen * 0.16f, 0.05f, 0.10f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
            const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
            const float attLen = std::max(aSz.x, aSz.z) * aScale;
            glm::mat4 brlMtx = glm::translate(baseFrame, glm::vec3(0.0f, worldHeight * 0.21f, -(worldLen * 0.46f + attLen * 0.28f)));
            brlMtx = glm::rotate(brlMtx, AlignBarrelToNegZRad(att, category, barrelModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
            brlMtx = glm::scale(brlMtx, glm::vec3(aScale));
            brlMtx = glm::translate(brlMtx, -aCenter);
            renderer.DrawPreviewModel(att, brlMtx, glm::vec4(1.0f), 1.25f);
        }
    }
    if (isLongGun && !magModelPath.empty()) {
        if (const auto it = m_extraModels.find(magModelPath); it != m_extraModels.end() && it->second.IsValid()) {
            const auto& att = it->second;
            const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
            const float aScale = std::clamp(worldLen * 0.24f, 0.09f, 0.18f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
            const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
            glm::mat4 magMtx = glm::translate(baseFrame, glm::vec3(0.0f, -worldHeight * 0.24f, -worldLen * 0.06f));
            magMtx = glm::rotate(magMtx, AlignBarrelToNegZRad(att, category, magModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
            magMtx = glm::scale(magMtx, glm::vec3(aScale));
            magMtx = glm::translate(magMtx, glm::vec3(-aCenter.x, -att.AabbMax().y, -aCenter.z));
            renderer.DrawPreviewModel(att, magMtx, m_camoTint, 1.15f);
        }
    }
    if (isLongGun && !gripModelPath.empty()) {
        if (const auto it = m_extraModels.find(gripModelPath); it != m_extraModels.end() && it->second.IsValid()) {
            const auto& att = it->second;
            const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
            const float aScale = std::clamp(worldLen * 0.14f, 0.055f, 0.095f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
            const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
            glm::mat4 gMtx = glm::translate(baseFrame, glm::vec3(0.0f, -worldHeight * 0.06f, -worldLen * 0.23f));
            gMtx = glm::rotate(gMtx, AlignBarrelToNegZRad(att, category, gripModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
            gMtx = glm::scale(gMtx, glm::vec3(aScale));
            gMtx = glm::translate(gMtx, glm::vec3(-aCenter.x, -att.AabbMax().y, -aCenter.z));
            renderer.DrawPreviewModel(att, gMtx, glm::vec4(1.0f), 1.15f);
        }
    }
    const bool isFirearm = category != gameplay::weapons::WeaponCategory::Melee &&
                           category != gameplay::weapons::WeaponCategory::Grenade;
    if (isFirearm && !laserModelPath.empty()) {
        const auto* laserModel = FindOrFallback(category, laserModelPath);
        if (laserModel && laserModel->IsValid()) {
            const auto& att = *laserModel;
            const glm::vec3 aSz = att.AabbMax() - att.AabbMin();
            const float aScale = std::clamp(worldLen * 0.14f, 0.045f, 0.088f) / std::max({aSz.x, aSz.y, aSz.z, 0.01f});
            const glm::vec3 aCenter = (att.AabbMin() + att.AabbMax()) * 0.5f;
            glm::mat4 lMtx = glm::translate(baseFrame, glm::vec3(0.022f, worldHeight * 0.10f, -worldLen * 0.28f));
            lMtx = glm::rotate(lMtx, AlignBarrelToNegZRad(att, category, laserModelPath), glm::vec3(0.0f, 1.0f, 0.0f));
            lMtx = glm::scale(lMtx, glm::vec3(aScale));
            lMtx = glm::translate(lMtx, -aCenter);
            renderer.DrawPreviewModel(att, lMtx, glm::vec4(1.0f), 1.25f);
        }
    }
}

} // namespace gameplay::player
