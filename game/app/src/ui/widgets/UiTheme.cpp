#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cstdio>

namespace game::ui::widgets {

ImFont* HeroFont() {
    auto& fonts = ImGui::GetIO().Fonts->Fonts;
    return fonts.Size > 1 ? fonts[1] : nullptr;
}

ImFont* SubFont() {
    auto& fonts = ImGui::GetIO().Fonts->Fonts;
    if (fonts.Size > 2) return fonts[2];
    return fonts.Size > 1 ? fonts[1] : nullptr;
}

void DrawCrispText(ImDrawList* draw, ImFont* font, float size, const ImVec2& pos, ImU32 col, const char* text) {
    ImFont* useFont = font;
    if (!useFont) {
        auto* fonts = ImGui::GetIO().Fonts;
        if (fonts && fonts->Fonts.Size > 0) {
            useFont = fonts->Fonts[0];
        }
    }

    // Honour requested sizes while keeping every HUD/widget label above a crisp
    // readability floor on 720p..1440p+ screens.
    const float dpiBoost = (ImGui::GetStyle().FontScaleMain > 1.30f) ? ImGui::GetStyle().FontScaleMain : 1.0f;
    const float drawSize = std::max(15.5f, font ? size : size * 1.25f) * dpiBoost;
    if (useFont) {
        draw->AddText(useFont, drawSize, ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 220), text);
        draw->AddText(useFont, drawSize, pos, col, text);
    } else {
        draw->AddText(ImVec2(pos.x + 1.0f, pos.y + 1.0f), IM_COL32(0, 0, 0, 220), text);
        draw->AddText(pos, col, text);
    }
}

void DrawChamferedSlab(
    ImDrawList* draw,
    const ImVec2& pMin,
    const ImVec2& pMax,
    float chamfer,
    ImU32 fillCol,
    ImU32 trimCol,
    bool trimRight) {
    const ImVec2 pts[5] = {
        pMin,
        ImVec2(pMax.x - chamfer, pMin.y),
        ImVec2(pMax.x, pMin.y + chamfer),
        pMax,
        ImVec2(pMin.x, pMax.y)
    };
    draw->AddConvexPolyFilled(pts, 5, fillCol);
    draw->AddPolyline(pts, 5, kU32Hairline, ImDrawFlags_Closed, 1.0f);
    if (trimCol != 0) {
        if (!trimRight) {
            draw->AddRectFilled(pMin, ImVec2(pMin.x + 3.0f, pMax.y), trimCol);
        } else {
            draw->AddRectFilled(ImVec2(pMax.x - 3.0f, pMin.y + chamfer), pMax, trimCol);
        }
    }
}

void DrawSlantedParallelogram(
    ImDrawList* draw,
    const ImVec2& topLeft,
    float w,
    float h,
    float skew,
    ImU32 fillCol,
    ImU32 borderCol) {
    const ImVec2 pts[4] = {
        topLeft,
        ImVec2(topLeft.x + w, topLeft.y),
        ImVec2(topLeft.x + w - skew, topLeft.y + h),
        ImVec2(topLeft.x - skew, topLeft.y + h)
    };
    draw->AddConvexPolyFilled(pts, 4, fillCol);
    if (borderCol != 0) {
        draw->AddPolyline(pts, 4, borderCol, ImDrawFlags_Closed, 1.0f);
    }
}

void DrawVerticalGradient(
    ImDrawList* draw,
    const ImVec2& pMin,
    const ImVec2& pMax,
    ImU32 topCol,
    ImU32 bottomCol) {
    draw->AddRectFilledMultiColor(pMin, pMax, topCol, topCol, bottomCol, bottomCol);
}

void DrawHudScrims(ImDrawList* draw, const ImVec2& viewportSize) {
    const float w = viewportSize.x;
    const float h = viewportSize.y;
    if (w < 8.0f || h < 8.0f) return;

    const float topBand = std::min(130.0f, h * 0.22f);
    const float bottomBand = std::min(150.0f, h * 0.25f);
    const float sideBand = std::min(180.0f, w * 0.16f);

    DrawVerticalGradient(draw, ImVec2(0.0f, 0.0f), ImVec2(w, topBand), IM_COL32(6, 8, 12, 150), IM_COL32(6, 8, 12, 0));
    DrawVerticalGradient(draw, ImVec2(0.0f, h - bottomBand), ImVec2(w, h), IM_COL32(6, 8, 12, 0), IM_COL32(6, 8, 12, 165));
    draw->AddRectFilledMultiColor(
        ImVec2(0.0f, 0.0f), ImVec2(sideBand, h),
        IM_COL32(6, 8, 12, 88), IM_COL32(6, 8, 12, 0),
        IM_COL32(6, 8, 12, 0), IM_COL32(6, 8, 12, 88));
    draw->AddRectFilledMultiColor(
        ImVec2(w - sideBand, 0.0f), ImVec2(w, h),
        IM_COL32(6, 8, 12, 0), IM_COL32(6, 8, 12, 88),
        IM_COL32(6, 8, 12, 88), IM_COL32(6, 8, 12, 0));
}

void DrawCornerBrackets(
    ImDrawList* draw,
    const ImVec2& pMin,
    const ImVec2& pMax,
    ImU32 col,
    float len,
    float thick) {
    const float x0 = pMin.x;
    const float y0 = pMin.y;
    const float x1 = pMax.x;
    const float y1 = pMax.y;
    const float l = std::min(len, std::min(x1 - x0, y1 - y0) * 0.45f);
    if (l <= 0.0f) return;
    draw->AddLine(ImVec2(x0, y0 + l), ImVec2(x0, y0), col, thick);
    draw->AddLine(ImVec2(x0, y0), ImVec2(x0 + l, y0), col, thick);
    draw->AddLine(ImVec2(x1 - l, y0), ImVec2(x1, y0), col, thick);
    draw->AddLine(ImVec2(x1, y0), ImVec2(x1, y0 + l), col, thick);
    draw->AddLine(ImVec2(x0, y1 - l), ImVec2(x0, y1), col, thick);
    draw->AddLine(ImVec2(x0, y1), ImVec2(x0 + l, y1), col, thick);
    draw->AddLine(ImVec2(x1 - l, y1), ImVec2(x1, y1), col, thick);
    draw->AddLine(ImVec2(x1, y1), ImVec2(x1, y1 - l), col, thick);
}

void DrawEditorialStatBar(const char* label, float val, float maxVal, const char* fmt, const ImVec4& col) {
    DrawEditorialStatComparisonBar(label, val, val, maxVal, fmt, col, true, nullptr);
}

void DrawEditorialStatComparisonBar(
    const char* label,
    float baseVal,
    float effectiveVal,
    float maxVal,
    const char* fmt,
    const ImVec4& col,
    bool higherIsBetter,
    const char* deltaText) {
    char overlay[64];
    std::snprintf(overlay, sizeof(overlay), fmt, effectiveVal);
    const float fontScale = std::max(1.0f, ImGui::GetStyle().FontScaleMain);
    ImGui::TextDisabled("%-10s", label);
    ImGui::SameLine(108.0f * (fontScale > 1.30f ? fontScale * 0.92f : 1.0f));

    // Draw the bar directly so the value label and delta preview are never clipped.
    const ImVec2 pMin = ImGui::GetCursorScreenPos();
    const float barW = std::max(40.0f, ImGui::GetContentRegionAvail().x);
    const float barH = std::max(20.0f, 19.0f * fontScale);
    const ImVec2 pMax(pMin.x + barW, pMin.y + barH);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(pMin, pMax, IM_COL32(30, 34, 44, 255));
    draw->AddRect(pMin, pMax, IM_COL32(255, 255, 255, 18));

    const float denom = std::max(0.01f, maxVal);
    const float baseRatio = std::clamp(baseVal / denom, 0.0f, 1.0f);
    const float effRatio = std::clamp(effectiveVal / denom, 0.0f, 1.0f);
    const float diff = effectiveVal - baseVal;
    const bool hasDelta = (std::abs(diff) > 0.01f);
    const bool improved = hasDelta && (higherIsBetter ? (diff > 0.0f) : (diff < 0.0f));

    const float solidRatio = hasDelta ? std::min(baseRatio, effRatio) : effRatio;
    if (solidRatio > 0.001f) {
        draw->AddRectFilled(pMin, ImVec2(pMin.x + barW * solidRatio, pMax.y), ImColor(col));
    }
    if (hasDelta) {
        const float loX = pMin.x + barW * std::min(baseRatio, effRatio);
        const float hiX = pMin.x + barW * std::max(baseRatio, effRatio);
        const ImU32 deltaBarCol = improved ? IM_COL32(52, 211, 153, 210) : IM_COL32(250, 70, 85, 200);
        if (hiX - loX > 1.0f) {
            draw->AddRectFilled(ImVec2(loX, pMin.y), ImVec2(hiX, pMax.y), deltaBarCol);
        }
        if (effRatio < baseRatio) {
            draw->AddLine(ImVec2(loX, pMin.y), ImVec2(loX, pMax.y), IM_COL32(255, 255, 255, 200), 1.5f);
        }
    }

    ImFont* uiFont = ImGui::GetIO().Fonts->Fonts.Size > 0 ? ImGui::GetIO().Fonts->Fonts[0] : nullptr;
    const float textSz = 15.0f * fontScale;
    const float textY = pMin.y + std::max(1.0f, (barH - textSz) * 0.45f);
    if (uiFont) {
        draw->AddText(uiFont, textSz, ImVec2(pMin.x + 8.0f, textY + 1.0f), IM_COL32(6, 8, 12, 245), overlay);
        draw->AddText(uiFont, textSz, ImVec2(pMin.x + 7.0f, textY), kU32IceWhite, overlay);
    } else {
        draw->AddText(ImVec2(pMin.x + 8.0f, textY + 1.0f), IM_COL32(6, 8, 12, 245), overlay);
        draw->AddText(ImVec2(pMin.x + 7.0f, textY), kU32IceWhite, overlay);
    }
    if (deltaText && deltaText[0] != '\0') {
        const ImU32 dCol = improved ? kU32Mint : (hasDelta ? kU32Coral : kU32Amber);
        const ImVec2 dSz = uiFont ? uiFont->CalcTextSizeA(textSz * 0.92f, 300.0f, -1.0f, deltaText) : ImGui::CalcTextSize(deltaText);
        const float dx = std::max(pMin.x + 90.0f, pMax.x - dSz.x - 8.0f);
        if (uiFont) {
            draw->AddText(uiFont, textSz * 0.92f, ImVec2(dx + 1.0f, textY + 1.0f), IM_COL32(6, 8, 12, 245), deltaText);
            draw->AddText(uiFont, textSz * 0.92f, ImVec2(dx, textY), dCol, deltaText);
        } else {
            draw->AddText(ImVec2(dx, textY), dCol, deltaText);
        }
    }
    ImGui::Dummy(ImVec2(0.0f, barH + 3.0f));
}

void DrawBadgePill(const char* text, const ImVec4& bgCol, const ImVec4& textCol) {
    ImGui::PushStyleColor(ImGuiCol_Button, bgCol);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bgCol);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, bgCol);
    ImGui::PushStyleColor(ImGuiCol_Text, textCol);
    ImGui::Button(text);
    ImGui::PopStyleColor(4);
}

bool DrawTabButton(const char* label, bool active, float width, float height) {
    ImGui::PushStyleColor(
        ImGuiCol_Button,
        active ? kAmber : ImVec4(0.10f, 0.11f, 0.14f, 1.0f));
    ImGui::PushStyleColor(
        ImGuiCol_ButtonHovered,
        active ? kAmberHot : ImVec4(0.16f, 0.18f, 0.23f, 1.0f));
    ImGui::PushStyleColor(
        ImGuiCol_Text,
        active ? ImVec4(0.05f, 0.06f, 0.08f, 1.0f) : kZincText);
    const float btnH = std::max(ImGui::GetFrameHeight(), height);
    const bool clicked = ImGui::Button(label, ImVec2(width, btnH));
    ImGui::PopStyleColor(3);
    return clicked;
}

const AccessibilityPalette& ResolveAccessibilityPalette(uint8_t colorblindMode) {
    static const AccessibilityPalette kPalettes[4] = {
        {
            "STANDARD",
            kMint, kCoral, kAmber,
            kU32Mint, kU32Coral, kU32Amber
        },
        {
            "DEUTERANOPIA",
            ImVec4(0.22f, 0.74f, 0.97f, 1.0f),
            ImVec4(0.98f, 0.55f, 0.14f, 1.0f),
            ImVec4(0.98f, 0.86f, 0.22f, 1.0f),
            IM_COL32(56, 189, 248, 255),
            IM_COL32(250, 140, 36, 255),
            IM_COL32(250, 220, 56, 255)
        },
        {
            "PROTANOPIA",
            ImVec4(0.18f, 0.85f, 0.95f, 1.0f),
            ImVec4(0.91f, 0.47f, 0.98f, 1.0f),
            ImVec4(0.99f, 0.88f, 0.28f, 1.0f),
            IM_COL32(46, 217, 242, 255),
            IM_COL32(232, 120, 250, 255),
            IM_COL32(252, 224, 71, 255)
        },
        {
            "TRITANOPIA",
            ImVec4(0.10f, 0.76f, 0.68f, 1.0f),
            ImVec4(0.98f, 0.42f, 0.50f, 1.0f),
            ImVec4(0.99f, 0.73f, 0.45f, 1.0f),
            IM_COL32(25, 194, 173, 255),
            IM_COL32(250, 107, 128, 255),
            IM_COL32(253, 186, 116, 255)
        }
    };
    return kPalettes[colorblindMode % 4u];
}

std::string ShortAttachmentName(const std::string& id, const std::string& fallback) {
    if (id == "optic_iron") return "Iron";
    if (id == "optic_red_dot") return "Red Dot";
    if (id == "optic_holo") return "Holo 2x";
    if (id == "optic_acog") return "ACOG 4x";
    if (id == "optic_sniper_12x") return "12x Therm";
    if (id == "barrel_none") return "Stock";
    if (id == "barrel_compensator") return "Compensator";
    if (id == "barrel_suppressor") return "Suppressor";
    if (id == "barrel_heavy") return "Heavy Bbl";
    if (id == "mag_standard") return "Standard";
    if (id == "mag_extended") return "Ext +12";
    if (id == "mag_drum") return "Drum +22";
    if (id == "grip_none") return "None";
    if (id == "grip_vertical") return "Vert Grip";
    if (id == "grip_angled") return "Angled Grip";
    if (id == "grip_bipod") return "Bipod";
    if (id == "grip_ergonomic") return "Ergo Grip";
    if (id == "grip_stock") return "CQB Brace";
    if (id == "grip_underbarrel_breacher") return "M9 Breacher";
    if (id == "laser_none") return "No Laser";
    if (id == "laser_tactical") return "Tac Laser";
    if (id == "laser_ir_strobe") return "IR Sight";
    if (id == "laser_flashlight") return "Flashlight";
    if (id == "ammo_fmj") return "Std FMJ";
    if (id == "ammo_ap") return "AP Rounds";
    if (id == "ammo_incendiary") return "Incendiary";
    if (id == "ammo_subsonic") return "Subsonic";
    return fallback;
}

ResponsiveLayout ComputeResponsiveLayout(bool touchEnabled) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 sz = vp ? vp->Size : ImVec2(1280.0f, 720.0f);
    const float fontBoost = std::max(1.0f, ImGui::GetStyle().FontScaleMain);
    ResponsiveLayout out;
    out.vpSize = sz;
    out.isTouchMode = touchEnabled;
    out.isPortrait = (sz.x < sz.y * 1.05f);
    out.isCompactMobile = (sz.x < 940.0f) || (sz.y < 540.0f) || (fontBoost > 1.30f);
    if (fontBoost > 1.30f) {
        out.scale = std::clamp(fontBoost * 0.90f, 1.15f, 1.65f);
        out.margin = 16.0f * out.scale;
    } else if (out.isCompactMobile) {
        const float fit = std::min(sz.x / 840.0f, sz.y / 500.0f);
        out.scale = std::clamp(fit, 0.72f, 0.96f);
        out.margin = (sz.x < 520.0f || sz.y < 420.0f) ? 8.0f : 14.0f;
    } else {
        out.scale = std::clamp(sz.y / 840.0f, 1.0f, 1.38f);
        out.margin = 24.0f;
    }
    return out;
}

ImVec2 ClampModalSize(float idealW, float idealH, float margin) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 sz = vp ? vp->Size : ImVec2(1280.0f, 720.0f);
    const float boost = (ImGui::GetStyle().FontScaleMain > 1.30f)
        ? std::clamp(ImGui::GetStyle().FontScaleMain * 0.85f, 1.0f, 1.55f)
        : 1.0f;
    const float w = std::max(240.0f, std::min(idealW * boost, sz.x - margin * 2.0f));
    const float h = std::max(200.0f, std::min(idealH * boost, sz.y - margin * 2.0f));
    return ImVec2(w, h);
}

ImVec2 ComputeScreenModalSize(
    float widthFrac,
    float heightFrac,
    float minW,
    float minH,
    float margin) {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    const ImVec2 sz = vp ? vp->Size : ImVec2(1280.0f, 720.0f);
    const float availW = std::max(240.0f, sz.x - margin * 2.0f);
    const float availH = std::max(200.0f, sz.y - margin * 2.0f);
    const bool compact = (sz.x < 920.0f || sz.y < 540.0f);
    const float wf = compact ? 0.96f : std::clamp(widthFrac, 0.35f, 0.96f);
    const float hf = compact ? 0.94f : std::clamp(heightFrac, 0.35f, 0.96f);
    const float w = std::clamp(sz.x * wf, std::min(minW, availW), availW);
    const float h = std::clamp(sz.y * hf, std::min(minH, availH), availH);
    return ImVec2(w, h);
}

void HandleTouchDragScroll(bool touchEnabled) {
    const ImGuiIO& io = ImGui::GetIO();
    if (!touchEnabled && io.MouseSource != ImGuiMouseSource_TouchScreen) {
        return;
    }
    if (ImGui::IsAnyItemActive()) {
        return;
    }
    if (ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem | ImGuiHoveredFlags_ChildWindows) &&
        ImGui::IsMouseDragging(ImGuiMouseButton_Left, 4.0f)) {
        const float nextY = std::clamp(ImGui::GetScrollY() - io.MouseDelta.y, 0.0f, ImGui::GetScrollMaxY());
        ImGui::SetScrollY(nextY);
    }
}

} // namespace game::ui::widgets
