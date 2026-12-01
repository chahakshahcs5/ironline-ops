#pragma once

#include "ui/GameUiTypes.hpp"
#include "ui/hud/GameHud.hpp"

namespace game::ui::menus {

/// Dispatches out-of-match and overlay screens (Title, Tactical Armory, Mission Setup,
/// Pause, Settings, Career & Achievements, and Post-Match Summary).
class GameMenus {
public:
    void RenderScreen(
        const SessionUiContext& ctx,
        const hud::GameHud& hud,
        const gameplay::game_modes::MatchSnapshot& snap,
        float frameDt,
        const char* backendName) const;
};

} // namespace game::ui::menus
