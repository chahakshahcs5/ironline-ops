#pragma once

#include "assets/AssetLibrary.hpp"
#include "engine/renderer/Renderer.hpp"
#include "engine/renderer/VfxRenderer.hpp"
#include "engine/scene/MapConfig.hpp"
#include "gameplay/game_modes/IGameAuthority.hpp"

namespace game::scene {

/// Renders arena perimeter cover props, pickups, projectiles, destructibles,
/// ladders, tactical objectives, and UAV drones.
class WorldPropRenderer {
public:
    static void RenderCustomProp(
        engine::renderer::Renderer& renderer,
        const game::assets::AssetLibrary& assets,
        const engine::scene::CustomPropPlacement& cp,
        const glm::vec4& tint = glm::vec4(1.0f),
        float emissive = 0.0f,
        bool previewPass = false);

    static void RenderMapProps(
        engine::renderer::Renderer& renderer,
        const game::assets::AssetLibrary& assets,
        const engine::scene::MapConfig& mapConfig,
        bool includeDynamicBarrels = false,
        bool previewPass = false);

    static void RenderMatchEntities(
        engine::renderer::Renderer& renderer,
        engine::renderer::VfxRenderer& vfx,
        const game::assets::AssetLibrary& assets,
        const gameplay::game_modes::MatchWorldView& worldView,
        const gameplay::game_modes::MatchSnapshot& modeSnap,
        float animTimeSec);
};

} // namespace game::scene
