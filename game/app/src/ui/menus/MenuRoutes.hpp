#pragma once

#include "ui/GameUiTypes.hpp"
#include "ui/hud/GameHud.hpp"

namespace game::ui::menus {

void RenderTitleMenu(const SessionUiContext& ctx);
void RenderStoreMenu(const SessionUiContext& ctx);
void RenderMatchSetupModal(const SessionUiContext& ctx);
void RenderCareerModal(
    const SessionUiContext& ctx,
    const hud::GameHud& hud,
    const gameplay::game_modes::MatchSnapshot& snap);
void RenderSettingsModal(
    const SessionUiContext& ctx,
    float frameDt,
    const char* backendName);
void RenderPauseModal(const SessionUiContext& ctx);
void RenderBackendAccountPanel(
    const SessionUiContext& ctx,
    const char* widgetIdPrefix,
    bool showProfileMetrics);
void RenderMatchSummaryModal(
    const SessionUiContext& ctx,
    const hud::GameHud& hud,
    const gameplay::game_modes::MatchSnapshot& snap);
void RenderTheaterOverlay(const SessionUiContext& ctx);
void RenderMapEditorOverlay(const SessionUiContext& ctx);

} // namespace game::ui::menus
