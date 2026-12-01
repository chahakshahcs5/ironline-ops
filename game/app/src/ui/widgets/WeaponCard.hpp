#pragma once

#include "gameplay/weapons/WeaponConfig.hpp"
#include <imgui.h>

namespace game::ui::widgets {

const char* WeaponCategoryBadge(gameplay::weapons::WeaponCategory cat);

bool DrawWeaponTileCard(
    const gameplay::weapons::WeaponDefinition& w,
    float width,
    bool selected,
    bool equipped,
    bool unlocked,
    bool actionable,
    const char* statusText,
    ImU32 statusCol,
    bool* outHovered,
    const char* rightBadge = nullptr);

} // namespace game::ui::widgets
