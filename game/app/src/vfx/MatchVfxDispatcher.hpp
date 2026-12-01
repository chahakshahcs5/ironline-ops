#pragma once

#include "engine/audio/AudioEngine.hpp"
#include "engine/renderer/Camera.hpp"
#include "engine/renderer/VfxRenderer.hpp"
#include "gameplay/game_modes/IGameAuthority.hpp"
#include "gameplay/player/FirstPersonViewmodel.hpp"
#include "gameplay/player/PlayerCameraRig.hpp"
#include "gameplay/weapons/WeaponAttachments.hpp"

namespace game::vfx {

/// Dispatches authoritative local and networked match VFX events into VfxRenderer.
class MatchVfxDispatcher {
public:
    void Dispatch(
        gameplay::game_modes::IGameAuthority& auth,
        const gameplay::game_modes::MatchWorldView& worldView,
        engine::renderer::VfxRenderer& vfx,
        const gameplay::player::FirstPersonViewmodel& viewmodel,
        const gameplay::player::PlayerCameraRig& cameraRig,
        const gameplay::weapons::EquippedAttachments& attachments,
        const engine::renderer::Camera& activeCamera,
        bool freeFlyMode);
};

} // namespace game::vfx
