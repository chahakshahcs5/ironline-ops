#pragma once

#include "ui/GameUiTypes.hpp"

namespace game::ui::widgets {

void DrawWeaponShowcaseViewport(const SessionUiContext& ctx, float width, float height);
void DrawOperatorShowcaseViewport(const SessionUiContext& ctx, float width, float height);
void DrawMapShowcaseViewport(const SessionUiContext& ctx, float width, float height);

} // namespace game::ui::widgets
