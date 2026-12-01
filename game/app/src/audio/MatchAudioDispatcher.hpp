#pragma once

#include "engine/audio/AudioEngine.hpp"
#include "engine/physics/PhysicsWorld.hpp"
#include "engine/renderer/Camera.hpp"
#include "gameplay/game_modes/IGameAuthority.hpp"

#include <cstdint>

namespace game::audio {

/// Translates authoritative gameplay audio events into 2D/3D occluded AudioEngine playback.
class MatchAudioDispatcher {
public:
    void Dispatch(
        gameplay::game_modes::IGameAuthority& auth,
        const engine::physics::PhysicsWorld* physics,
        engine::audio::AudioEngine& audio,
        const engine::renderer::Camera& listenerCam);

private:
    uint32_t m_seq = 0;
};

} // namespace game::audio
