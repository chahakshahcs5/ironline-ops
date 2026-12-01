#pragma once

#include <algorithm>
#include <cstdint>
#include <imgui.h>
#include <string>

namespace game::ui::widgets {

// Bastion-inspired Zinc/Obsidian + Tactical Amber / Emerald / Coral palette
inline constexpr ImVec4 kAmber{0.96f, 0.62f, 0.04f, 1.0f};
inline constexpr ImVec4 kAmberHot{0.99f, 0.75f, 0.14f, 1.0f};
inline constexpr ImVec4 kCoral{0.98f, 0.27f, 0.33f, 1.0f};
inline constexpr ImVec4 kCoralHot{1.00f, 0.38f, 0.44f, 1.0f};
inline constexpr ImVec4 kMint{0.20f, 0.83f, 0.60f, 1.0f};
inline constexpr ImVec4 kSky{0.22f, 0.74f, 0.97f, 1.0f};
inline constexpr ImVec4 kGold{0.90f, 0.72f, 0.26f, 1.0f};
inline constexpr ImVec4 kZincText{1.00f, 1.00f, 1.00f, 1.0f};
inline constexpr ImVec4 kZincMuted{0.74f, 0.78f, 0.84f, 1.0f};

inline constexpr ImU32 kU32ObsidianBg  = IM_COL32(12, 13, 17, 232);
inline constexpr ImU32 kU32ZincPanel   = IM_COL32(18, 20, 26, 245);
inline constexpr ImU32 kU32ZincCard    = IM_COL32(22, 24, 31, 248);
inline constexpr ImU32 kU32Hairline    = IM_COL32(255, 255, 255, 32);
inline constexpr ImU32 kU32Amber       = IM_COL32(245, 158, 11, 255);
inline constexpr ImU32 kU32Coral       = IM_COL32(250, 70, 85, 255);
inline constexpr ImU32 kU32Mint        = IM_COL32(52, 211, 153, 255);
inline constexpr ImU32 kU32Sky         = IM_COL32(56, 189, 248, 255);
inline constexpr ImU32 kU32IceWhite    = IM_COL32(246, 247, 250, 255);
inline constexpr ImU32 kU32MutedGray   = IM_COL32(198, 204, 215, 255);

ImFont* HeroFont();
ImFont* SubFont();

void DrawCrispText(ImDrawList* draw, ImFont* font, float size, const ImVec2& pos, ImU32 col, const char* text);
void DrawChamferedSlab(
    ImDrawList* draw,
    const ImVec2& pMin,
    const ImVec2& pMax,
    float chamfer,
    ImU32 fillCol,
    ImU32 trimCol,
    bool trimRight = false);
void DrawSlantedParallelogram(
    ImDrawList* draw,
    const ImVec2& topLeft,
    float w,
    float h,
    float skew,
    ImU32 fillCol,
    ImU32 borderCol = 0);

void DrawVerticalGradient(
    ImDrawList* draw,
    const ImVec2& pMin,
    const ImVec2& pMax,
    ImU32 topCol,
    ImU32 bottomCol);
void DrawHudScrims(ImDrawList* draw, const ImVec2& viewportSize);
void DrawCornerBrackets(
    ImDrawList* draw,
    const ImVec2& pMin,
    const ImVec2& pMax,
    ImU32 col,
    float len = 11.0f,
    float thick = 2.0f);

void DrawEditorialStatBar(const char* label, float val, float maxVal, const char* fmt, const ImVec4& col);
void DrawEditorialStatComparisonBar(
    const char* label,
    float baseVal,
    float effectiveVal,
    float maxVal,
    const char* fmt,
    const ImVec4& col,
    bool higherIsBetter = true,
    const char* deltaText = nullptr);
void DrawBadgePill(const char* text, const ImVec4& bgCol, const ImVec4& textCol);
bool DrawTabButton(const char* label, bool active, float width, float height = 34.0f);

struct AccessibilityPalette {
    const char* name;
    ImVec4 friendly;
    ImVec4 hostile;
    ImVec4 objective;
    ImU32 u32Friendly;
    ImU32 u32Hostile;
    ImU32 u32Objective;
};

struct ResponsiveLayout {
    ImVec2 vpSize{};
    bool isPortrait = false;
    bool isCompactMobile = false;
    bool isTouchMode = false;
    float scale = 1.0f;
    float margin = 20.0f;
};

[[nodiscard]] ResponsiveLayout ComputeResponsiveLayout(bool touchEnabled);
[[nodiscard]] ImVec2 ClampModalSize(float idealW, float idealH, float margin = 12.0f);
[[nodiscard]] ImVec2 ComputeScreenModalSize(
    float widthFrac = 0.88f,
    float heightFrac = 0.88f,
    float minW = 280.0f,
    float minH = 220.0f,
    float margin = 12.0f);
void HandleTouchDragScroll(bool touchEnabled);

[[nodiscard]] inline float ScaledBtnH(float minH = 30.0f) {
    return std::max(ImGui::GetFrameHeight(), minH);
}

[[nodiscard]] inline float ScaledUiPx(float px) {
    const float fontScale = ImGui::GetStyle().FontScaleMain;
    return (fontScale > 1.30f) ? (px * fontScale * 0.90f) : px;
}

[[nodiscard]] const AccessibilityPalette& ResolveAccessibilityPalette(uint8_t colorblindMode);

std::string ShortAttachmentName(const std::string& id, const std::string& fallback);

} // namespace game::ui::widgets
