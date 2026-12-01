#include "ui/menus/GameMenus.hpp"
#include "ui/menus/MenuRoutes.hpp"

namespace game::ui::menus {

void GameMenus::RenderScreen(
    const SessionUiContext& ctx,
    const hud::GameHud& hud,
    const gameplay::game_modes::MatchSnapshot& snap,
    float frameDt,
    const char* backendName) const {
    switch (ctx.uiScreen) {
    case UiScreen::TitleScreen:
        RenderTitleMenu(ctx);
        break;
    case UiScreen::PauseMenu:
        RenderPauseModal(ctx);
        break;
    case UiScreen::OfflineSetup:
        RenderMatchSetupModal(ctx);
        break;
    case UiScreen::BuyMenu:
        RenderStoreMenu(ctx);
        break;
    case UiScreen::CareerModal:
        RenderCareerModal(ctx, hud, snap);
        break;
    case UiScreen::SettingsModal:
        RenderSettingsModal(ctx, frameDt, backendName);
        break;
    case UiScreen::MatchSummary:
        RenderMatchSummaryModal(ctx, hud, snap);
        break;
    case UiScreen::Theater:
        RenderTheaterOverlay(ctx);
        break;
    case UiScreen::MapEditor:
        RenderMapEditorOverlay(ctx);
        break;
    case UiScreen::InGame:
        break;
    }
}

} // namespace game::ui::menus
