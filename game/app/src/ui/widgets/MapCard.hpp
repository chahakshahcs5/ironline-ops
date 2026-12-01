#pragma once

#include "ui/GameUiTypes.hpp"
#include <cstdint>
#include <imgui.h>

namespace game::ui::widgets {

bool DrawMapThumbnailCard(
    const char* id,
    const char* title,
    const char* subtitle,
    const char* envTag,
    int mapIndex,
    bool selected,
    const ImVec2& size,
    const game::ArenaPreviewRectSet* previewRects = nullptr,
    bool unlocked = true,
    uint64_t playerXp = 0,
    uint64_t requiredXp = 0);

} // namespace game::ui::widgets
