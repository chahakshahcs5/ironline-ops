#pragma once

#include "ui/GameUiTypes.hpp"

namespace game::ui::hud {

/// Renders all in-game HUD overlays: optical scope + rangefinder, crosshair, hitmarkers,
/// minimap radar, kill feed, player vitals, weapon slot cards, scoreboard, and touch controls.
class GameHud {
public:
    void RenderInGame(
        const SessionUiContext& ctx,
        const gameplay::game_modes::MatchSnapshot& snap,
        float smoothedFps,
        const char* backendName) const;

    void RenderScoreboardTable(
        const gameplay::game_modes::MatchSnapshot& snap,
        uint8_t colorblindMode = 0) const;

private:
    void RenderScopeOverlay(const SessionUiContext& ctx) const;
    void RenderCrosshairAndDamage(
        const SessionUiContext& ctx,
        const gameplay::game_modes::MatchSnapshot& snap) const;
    void RenderMinimap(
        const SessionUiContext& ctx,
        const gameplay::game_modes::MatchSnapshot& snap) const;
    void RenderKillFeed(
        const SessionUiContext& ctx,
        const gameplay::game_modes::MatchSnapshot& snap) const;
    void RenderWorldMarkers(
        const SessionUiContext& ctx,
        const gameplay::game_modes::MatchSnapshot& snap) const;
    void RenderComms(
        const SessionUiContext& ctx,
        const gameplay::game_modes::MatchSnapshot& snap) const;
    void RenderFiringRange(
        const SessionUiContext& ctx,
        const gameplay::game_modes::MatchSnapshot& snap) const;
    void RenderTouchControls(const SessionUiContext& ctx) const;
};

} // namespace game::ui::hud
