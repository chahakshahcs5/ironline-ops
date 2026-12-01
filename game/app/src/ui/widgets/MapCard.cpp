#include "ui/widgets/MapCard.hpp"

#include <algorithm>
#include <cstdio>

namespace game::ui::widgets {

bool DrawMapThumbnailCard(
    const char* id,
    const char* title,
    const char* subtitle,
    const char* envTag,
    int mapIndex,
    bool selected,
    const ImVec2& size,
    const game::ArenaPreviewRectSet* previewRects,
    bool unlocked,
    uint64_t playerXp,
    uint64_t requiredXp) {
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    const bool clicked = ImGui::InvisibleButton(id, size);
    const bool hovered = ImGui::IsItemHovered();
    ImDrawList* draw = ImGui::GetWindowDrawList();

    static constexpr ImU32 kBiomeBg[5] = {
        IM_COL32(22, 30, 40, 255),
        IM_COL32(38, 29, 24, 255),
        IM_COL32(20, 34, 44, 255),
        IM_COL32(42, 24, 22, 255),
        IM_COL32(46, 36, 24, 255)
    };
    static constexpr ImU32 kBiomeAccent[5] = {
        IM_COL32(52, 211, 153, 255),
        IM_COL32(245, 158, 11, 255),
        IM_COL32(56, 189, 248, 255),
        IM_COL32(250, 70, 85, 255),
        IM_COL32(235, 195, 95, 255)
    };
    const int bi = std::clamp(mapIndex, 0, 4);
    const ImU32 accentCol = unlocked ? kBiomeAccent[bi] : IM_COL32(235, 95, 85, 235);
    const float lineH = ImGui::GetTextLineHeight();
    const float footerH = std::clamp(lineH * 2.55f + 12.0f, 52.0f, std::max(54.0f, size.y * 0.45f));
    const ImVec2 pMax(pos.x + size.x, pos.y + size.y);
    const ImVec2 mapBoxMin(pos.x + 8.0f, pos.y + 8.0f);
    const ImVec2 mapBoxMax(pos.x + size.x - 8.0f, pos.y + size.y - footerH);

    draw->AddRectFilled(pos, pMax, selected ? IM_COL32(34, 38, 48, 255) : (hovered ? IM_COL32(26, 29, 36, 255) : IM_COL32(18, 20, 26, 245)));
    draw->AddRect(pos, pMax, selected ? accentCol : (hovered ? IM_COL32(255, 255, 255, 110) : IM_COL32(255, 255, 255, 32)), 0.0f, 0, selected ? 2.0f : 1.0f);

    draw->AddRectFilled(mapBoxMin, mapBoxMax, kBiomeBg[bi]);
    const float mw = std::max(10.0f, mapBoxMax.x - mapBoxMin.x);
    const float mh = std::max(10.0f, mapBoxMax.y - mapBoxMin.y);

    // Tactical blueprint grid lines
    for (int g = 1; g < 4; ++g) {
        const float gx = mapBoxMin.x + mw * (static_cast<float>(g) * 0.25f);
        const float gy = mapBoxMin.y + mh * (static_cast<float>(g) * 0.25f);
        draw->AddLine(ImVec2(gx, mapBoxMin.y + 4.0f), ImVec2(gx, mapBoxMax.y - 4.0f), IM_COL32(255, 255, 255, 14));
        draw->AddLine(ImVec2(mapBoxMin.x + 4.0f, gy), ImVec2(mapBoxMax.x - 4.0f, gy), IM_COL32(255, 255, 255, 14));
    }
    draw->AddRect(ImVec2(mapBoxMin.x + 4, mapBoxMin.y + 4), ImVec2(mapBoxMax.x - 4, mapBoxMax.y - 4), IM_COL32(255, 255, 255, 65));

    if (previewRects && !previewRects->rects.empty()) {
        const float spanX = std::max(10.0f, previewRects->boundsMaxXZ.x - previewRects->boundsMinXZ.x);
        const float spanZ = std::max(10.0f, previewRects->boundsMaxXZ.y - previewRects->boundsMinXZ.y);
        const float padPx = 8.0f;
        const float innerW = std::max(8.0f, mw - padPx * 2.0f);
        const float innerH = std::max(8.0f, mh - padPx * 2.0f);
        for (const auto& rc : previewRects->rects) {
            const float nx0 = std::clamp((rc.minX - previewRects->boundsMinXZ.x) / spanX, 0.0f, 1.0f);
            const float nz0 = std::clamp((rc.minZ - previewRects->boundsMinXZ.y) / spanZ, 0.0f, 1.0f);
            const float nx1 = std::clamp((rc.maxX - previewRects->boundsMinXZ.x) / spanX, 0.0f, 1.0f);
            const float nz1 = std::clamp((rc.maxZ - previewRects->boundsMinXZ.y) / spanZ, 0.0f, 1.0f);
            const ImVec2 rMin(mapBoxMin.x + padPx + nx0 * innerW, mapBoxMin.y + padPx + nz0 * innerH);
            const ImVec2 rMax(mapBoxMin.x + padPx + nx1 * innerW, mapBoxMin.y + padPx + nz1 * innerH);
            const bool tallStruct = (rc.height >= 2.2f);
            const ImU32 fillCol = tallStruct
                ? (unlocked ? kBiomeAccent[bi] & 0x99FFFFFFu : IM_COL32(150, 156, 168, 120))
                : IM_COL32(220, 226, 238, unlocked ? 125 : 75);
            draw->AddRectFilled(rMin, rMax, fillCol, 1.0f);
            draw->AddRect(rMin, rMax, IM_COL32(255, 255, 255, unlocked ? 70 : 35), 1.0f);
        }
    } else {
        const ImU32 blockCol = IM_COL32(220, 226, 235, 110);
        draw->AddRectFilled(ImVec2(mapBoxMin.x + mw * 0.42f, mapBoxMin.y + mh * 0.36f), ImVec2(mapBoxMin.x + mw * 0.58f, mapBoxMin.y + mh * 0.64f), blockCol);
        draw->AddRectFilled(ImVec2(mapBoxMin.x + mw * 0.16f, mapBoxMin.y + mh * 0.25f), ImVec2(mapBoxMin.x + mw * 0.28f, mapBoxMin.y + mh * 0.75f), blockCol);
        draw->AddRectFilled(ImVec2(mapBoxMin.x + mw * 0.72f, mapBoxMin.y + mh * 0.25f), ImVec2(mapBoxMin.x + mw * 0.84f, mapBoxMin.y + mh * 0.75f), blockCol);
    }

    // N/S Team spawn pins
    draw->AddCircleFilled(ImVec2(mapBoxMin.x + mw * 0.5f, mapBoxMax.y - 10), 3.4f, IM_COL32(60, 230, 181, unlocked ? 255 : 140));
    draw->AddCircleFilled(ImVec2(mapBoxMin.x + mw * 0.5f, mapBoxMin.y + 10), 3.4f, IM_COL32(250, 70, 85, unlocked ? 255 : 140));

    if (!unlocked) {
        draw->AddRectFilled(mapBoxMin, mapBoxMax, IM_COL32(8, 10, 14, 118));
    }

    const float badgeH = lineH + 6.0f;
    char rightPill[48] = {};
    if (!unlocked) {
        std::snprintf(rightPill, sizeof(rightPill), "LOCK %llu XP", static_cast<unsigned long long>(requiredXp));
    } else if (selected) {
        std::snprintf(rightPill, sizeof(rightPill), "ACTIVE");
    }
    const ImVec2 rightPillTextSz = rightPill[0] ? ImGui::CalcTextSize(rightPill) : ImVec2(0.0f, 0.0f);
    const float rightPillW = rightPill[0] ? std::min(mw - 8.0f, rightPillTextSz.x + 14.0f) : 0.0f;

    if (envTag && envTag[0] != '\0') {
        const float maxBadgeW = mw - (rightPillW > 0.0f ? (rightPillW + 14.0f) : 8.0f);
        if (maxBadgeW >= 62.0f) {
            std::string envShown(envTag);
            const float innerMaxW = maxBadgeW - 12.0f;
            if (ImGui::CalcTextSize(envShown.c_str()).x > innerMaxW) {
                while (envShown.size() > 3 && ImGui::CalcTextSize((envShown + "..").c_str()).x > innerMaxW) {
                    envShown.pop_back();
                }
                envShown += "..";
            }
            const float envW = std::min(maxBadgeW, ImGui::CalcTextSize(envShown.c_str()).x + 12.0f);
            draw->AddRectFilled(ImVec2(mapBoxMin.x + 4, mapBoxMin.y + 4), ImVec2(mapBoxMin.x + 4 + envW, mapBoxMin.y + 4 + badgeH), IM_COL32(10, 12, 16, 220), 2.0f);
            draw->AddText(ImVec2(mapBoxMin.x + 10.0f, mapBoxMin.y + 7.0f), kBiomeAccent[bi], envShown.c_str());
        }
    }

    if (rightPill[0]) {
        const ImU32 pillBg = unlocked ? kBiomeAccent[bi] : IM_COL32(180, 48, 56, 240);
        const ImU32 pillFg = unlocked ? IM_COL32(12, 14, 18, 255) : IM_COL32(255, 250, 245, 255);
        const ImVec2 rMin(mapBoxMax.x - rightPillW - 4.0f, mapBoxMin.y + 4.0f);
        const ImVec2 rMax(mapBoxMax.x - 4.0f, mapBoxMin.y + 4.0f + badgeH);
        draw->AddRectFilled(rMin, rMax, pillBg, 3.0f);
        draw->PushClipRect(rMin, rMax, true);
        draw->AddText(ImVec2(rMin.x + std::max(4.0f, (rightPillW - rightPillTextSz.x) * 0.5f), rMin.y + 3.0f), pillFg, rightPill);
        draw->PopClipRect();
    }

    if (!unlocked) {
        // Bottom XP progress bar inside thumbnail
        const float xpFrac = (requiredXp > 0) ? std::clamp(static_cast<float>(playerXp) / static_cast<float>(requiredXp), 0.0f, 1.0f) : 0.0f;
        draw->AddRectFilled(ImVec2(mapBoxMin.x, mapBoxMax.y - 4.0f), mapBoxMax, IM_COL32(18, 22, 28, 240));
        draw->AddRectFilled(ImVec2(mapBoxMin.x, mapBoxMax.y - 4.0f), ImVec2(mapBoxMin.x + mw * xpFrac, mapBoxMax.y), IM_COL32(245, 158, 11, 245));
    }

    const float textTopY = mapBoxMax.y + 6.0f;
    draw->PushClipRect(ImVec2(pos.x + 8.0f, textTopY - 1.0f), ImVec2(pMax.x - 8.0f, pMax.y - 4.0f), true);
    draw->AddText(
        ImVec2(pos.x + 10.0f, textTopY),
        unlocked ? (selected ? kBiomeAccent[bi] : IM_COL32(246, 247, 250, 255)) : IM_COL32(175, 182, 196, 240),
        title);
    draw->AddText(
        ImGui::GetFont(),
        std::max(12.0f, ImGui::GetFontSize() * 0.84f),
        ImVec2(pos.x + 10.0f, textTopY + lineH + 2.0f),
        IM_COL32(186, 192, 206, 235),
        subtitle,
        nullptr,
        size.x - 20.0f);
    draw->PopClipRect();
    return clicked;
}

} // namespace game::ui::widgets
