#include "ui/widgets/WeaponCard.hpp"

#include <algorithm>
#include <cstdio>

namespace game::ui::widgets {

const char* WeaponCategoryBadge(gameplay::weapons::WeaponCategory cat) {
    switch (cat) {
    case gameplay::weapons::WeaponCategory::AssaultRifle: return "ASSAULT RIFLE";
    case gameplay::weapons::WeaponCategory::SMG:          return "SMG // PDW";
    case gameplay::weapons::WeaponCategory::SniperRifle:  return "PRECISION";
    case gameplay::weapons::WeaponCategory::Shotgun:      return "SHOTGUN";
    case gameplay::weapons::WeaponCategory::Pistol:       return "SIDEARM";
    case gameplay::weapons::WeaponCategory::LMG:          return "HEAVY // LMG";
    case gameplay::weapons::WeaponCategory::Melee:        return "MELEE";
    case gameplay::weapons::WeaponCategory::Grenade:      return "ORDNANCE";
    case gameplay::weapons::WeaponCategory::Launcher:     return "LAUNCHER";
    }
    return "WEAPON";
}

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
    const char* rightBadge) {
    const float s = (ImGui::GetStyle().FontScaleMain > 1.30f) ? (ImGui::GetStyle().FontScaleMain * 0.90f) : 1.0f;
    const float tileH = 100.0f * s;
    const ImVec2 pos = ImGui::GetCursorScreenPos();
    ImGui::PushID(w.id.c_str());
    if (!actionable) ImGui::BeginDisabled();
    const bool clicked = ImGui::InvisibleButton("##wTile", ImVec2(width, tileH));
    if (!actionable) ImGui::EndDisabled();
    const bool hov = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    if (outHovered) *outHovered = hov;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 pMax(pos.x + width, pos.y + tileH);
    const ImU32 bgCol = equipped
        ? IM_COL32(34, 28, 17, 255)
        : (selected
            ? IM_COL32(28, 34, 46, 255)
            : (hov ? IM_COL32(26, 30, 39, 255) : (unlocked ? IM_COL32(18, 21, 28, 248) : IM_COL32(15, 17, 22, 242))));
    const ImU32 borderCol = equipped
        ? IM_COL32(245, 158, 11, 255)
        : (selected
            ? IM_COL32(56, 189, 248, 240)
            : (hov ? IM_COL32(255, 255, 255, 110) : (unlocked ? IM_COL32(52, 211, 153, 72) : IM_COL32(255, 255, 255, 24))));
    const ImU32 barCol = equipped
        ? IM_COL32(245, 158, 11, 255)
        : (selected
            ? IM_COL32(56, 189, 248, 255)
            : (unlocked ? IM_COL32(52, 211, 153, 215) : IM_COL32(230, 184, 66, 130)));

    dl->AddRectFilled(pos, pMax, bgCol);
    dl->AddRect(pos, pMax, borderCol, 0.0f, 0, (equipped || selected) ? 2.0f : 1.0f);
    dl->AddRectFilled(pos, ImVec2(pos.x + 3.5f * s, pMax.y), barCol);

    ImFont* uiFont = ImGui::GetIO().Fonts->Fonts.Size > 0 ? ImGui::GetIO().Fonts->Fonts[0] : nullptr;
    const auto addText = [&](const ImVec2& p, float size, ImU32 col, const char* txt) {
        if (uiFont) dl->AddText(uiFont, size * s, p, col, txt);
        else dl->AddText(p, col, txt);
    };
    const auto calcSz = [&](float size, const char* txt) -> ImVec2 {
        return uiFont ? uiFont->CalcTextSizeA(size * s, 400.0f, -1.0f, txt) : ImGui::CalcTextSize(txt);
    };

    // Category label (top-left) and fire-mode/tag badge (top-right)
    addText(ImVec2(pos.x + 11.0f * s, pos.y + 5.0f * s), 13.5f, IM_COL32(168, 178, 194, 240), WeaponCategoryBadge(w.category));
    char autoBadge[32];
    const char* fm = (w.fireMode == gameplay::weapons::FireMode::Burst) ? "BURST"
        : ((w.fireMode == gameplay::weapons::FireMode::Semi) ? "SEMI" : "AUTO");
    if (rightBadge && rightBadge[0] != '\0') {
        std::snprintf(autoBadge, sizeof(autoBadge), "%s", rightBadge);
    } else if (w.silenced) {
        std::snprintf(autoBadge, sizeof(autoBadge), "%s · SIL", fm);
    } else {
        std::snprintf(autoBadge, sizeof(autoBadge), "%s · %u", fm, w.magazineSize);
    }
    const ImVec2 badgeSz = calcSz(12.5f, autoBadge);
    const ImVec2 bMin(std::max(pos.x + 110.0f * s, pMax.x - badgeSz.x - 16.0f * s), pos.y + 4.0f * s);
    const ImVec2 bMax(pMax.x - 6.0f * s, pos.y + 21.0f * s);
    if (bMax.x - bMin.x > 26.0f) {
        dl->AddRectFilled(bMin, bMax, IM_COL32(255, 255, 255, 16), 2.0f);
        addText(ImVec2(bMin.x + 5.0f * s, bMin.y + 1.5f * s), 12.5f,
            w.silenced ? IM_COL32(52, 211, 153, 235) : IM_COL32(188, 198, 214, 235), autoBadge);
    }

    // Weapon Title
    dl->PushClipRect(ImVec2(pos.x + 10.0f * s, pos.y + 22.0f * s), ImVec2(pMax.x - 8.0f * s, pos.y + 49.0f * s), true);
    addText(ImVec2(pos.x + 11.0f * s, pos.y + 23.0f * s), 18.0f,
        unlocked ? IM_COL32(246, 247, 250, 255) : IM_COL32(194, 200, 212, 240),
        w.displayName.c_str());
    dl->PopClipRect();

    // Mini DMG / ROF bar strip with explicit micro-labels
    const float halfStripW = std::max(54.0f, (width - 28.0f * s) * 0.5f);
    const float lblW = 28.0f * s;
    const float barW = std::max(22.0f, halfStripW - lblW);
    const float dmgPct = std::clamp((w.baseDamage * static_cast<float>(w.pelletsPerShot)) / 135.0f, 0.08f, 1.0f);
    const float rofPct = std::clamp(w.rpm / 960.0f, 0.08f, 1.0f);
    const float textY = pos.y + 49.0f * s;
    const float barY = pos.y + 54.0f * s;
    addText(ImVec2(pos.x + 11.0f * s, textY), 11.5f, IM_COL32(162, 170, 184, 220), "DMG");
    dl->AddRectFilled(ImVec2(pos.x + 11.0f * s + lblW, barY), ImVec2(pos.x + 11.0f * s + lblW + barW, barY + 4.5f * s), IM_COL32(255, 255, 255, 24));
    dl->AddRectFilled(ImVec2(pos.x + 11.0f * s + lblW, barY), ImVec2(pos.x + 11.0f * s + lblW + barW * dmgPct, barY + 4.5f * s), IM_COL32(245, 158, 11, 225));
    const float rx = pos.x + 16.0f * s + halfStripW;
    addText(ImVec2(rx, textY), 11.5f, IM_COL32(162, 170, 184, 220), "ROF");
    dl->AddRectFilled(ImVec2(rx + lblW, barY), ImVec2(rx + lblW + barW, barY + 4.5f * s), IM_COL32(255, 255, 255, 24));
    dl->AddRectFilled(ImVec2(rx + lblW, barY), ImVec2(rx + lblW + barW * rofPct, barY + 4.5f * s), IM_COL32(56, 189, 248, 225));

    // Bottom status row
    dl->PushClipRect(ImVec2(pos.x + 10.0f * s, pos.y + 68.0f * s), ImVec2(pMax.x - 8.0f * s, pMax.y - 3.0f * s), true);
    addText(ImVec2(pos.x + 11.0f * s, pos.y + 70.0f * s), 14.5f, statusCol, statusText);
    dl->PopClipRect();
    ImGui::PopID();
    return clicked;
}

} // namespace game::ui::widgets
