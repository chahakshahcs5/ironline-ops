#pragma once

#include "assets/AssetLibrary.hpp"
#include "engine/renderer/Camera.hpp"
#include "engine/renderer/Mesh.hpp"
#include "engine/renderer/Renderer.hpp"
#include "engine/renderer/VfxRenderer.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/IGameAuthority.hpp"
#include "gameplay/player/FirstPersonViewmodel.hpp"
#include "gameplay/player/PlayerCameraRig.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"
#include "gameplay/weapons/WeaponConfig.hpp"

#include <string>

namespace game::scene {

/// Renders third-person rigged character actors, held weapons, and live 3D showcase dioramas
/// (arena overview, operator character preview, and weapon showcase preview).
class ActorRenderer {
public:
    static void RenderThirdPersonActors(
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
        float animTimeSec);

    static void RenderMapShowcase(
        engine::renderer::Renderer& renderer,
        const game::assets::AssetLibrary& assets,
        const engine::renderer::GpuModel& arenaModel,
        const engine::scene::MapConfig& mapConfig,
        float orbitTimeSec,
        float manualYawDeg = 0.0f,
        float manualPitchDeg = 0.0f,
        float zoomScale = 1.0f,
        bool autoOrbit = true);

    static void RenderOperatorShowcase(
        engine::renderer::Renderer& renderer,
        const game::assets::AssetLibrary& assets,
        const std::string& operatorId,
        uint32_t skinIndex,
        float orbitTimeSec,
        float manualYawDeg = 0.0f,
        float manualPitchDeg = 0.0f,
        float zoomScale = 1.0f,
        bool autoOrbit = true);

    static void RenderWeaponShowcase(
        engine::renderer::Renderer& renderer,
        gameplay::player::FirstPersonViewmodel& viewmodel,
        const gameplay::weapons::WeaponDatabase& weaponDb,
        const gameplay::weapons::AttachmentDatabase& attachmentDb,
        const std::string& weaponId,
        const gameplay::weapons::EquippedAttachments& attachments,
        const glm::vec4& camoTint,
        const std::string& camoTexturePath,
        float orbitTimeSec,
        float manualYawDeg = 0.0f,
        float manualPitchDeg = 0.0f,
        float zoomScale = 1.0f,
        bool autoOrbit = true);

    /// Generic 3D showcase for throwables, armor and tactical support items.
    static void RenderItemShowcase(
        engine::renderer::Renderer& renderer,
        const game::assets::AssetLibrary& assets,
        const std::string& itemId,
        float orbitTimeSec,
        float manualYawDeg = 0.0f,
        float manualPitchDeg = 0.0f,
        float zoomScale = 1.0f,
        bool autoOrbit = true);
};

} // namespace game::scene
