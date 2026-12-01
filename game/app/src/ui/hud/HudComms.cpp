#include "ui/hud/GameHud.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <imgui.h>
#include <vector>

namespace game::ui::hud {

using widgets::DrawChamferedSlab;
using widgets::DrawCrispText;
using widgets::SubFont;
using widgets::kAmber;
using widgets::kMint;
using widgets::kSky;
using widgets::kU32Amber;
using widgets::kU32Hairline;
using widgets::kU32IceWhite;
using widgets::kU32Mint;
using widgets::kU32MutedGray;
using widgets::kU32ObsidianBg;
using widgets::kU32Sky;

namespace {

ImU32 ApplyAlpha(ImU32 col, float alpha) {
    const float clamped = std::clamp(alpha, 0.0f, 1.0f);
    const ImU32 a8 = static_cast<ImU32>(static_cast<float>((col >> 24) & 0xFFu) * clamped);
    return (col & 0x00FFFFFFu) | (a8 << 24);
}

struct SpeakerPill {
    std::string name;
    engine::networking::VoiceScope scope = engine::networking::VoiceScope::Squad;
    float rms = 0.0f;
    float alpha = 1.0f;
    bool isLocal = false;
};

int ChatInputCallback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackCompletion && data->UserData) {
        auto* ch = static_cast<engine::networking::ChatChannel*>(data->UserData);
        *ch = (*ch == engine::networking::ChatChannel::Team)
            ? engine::networking::ChatChannel::All
            : engine::networking::ChatChannel::Team;
    }
    return 0;
}

} // namespace

void GameHud::RenderComms(
    const SessionUiContext& ctx,
    const gameplay::game_modes::MatchSnapshot& /*snap*/) const {
    const ImGuiViewport* vp = ImGui::GetMainViewport();
    if (!vp) return;

    const bool touchMode = ctx.mobileInput.TouchControlsEnabled();
    const bool compact = touchMode || (vp->Size.x < 940.0f || vp->Size.y < 540.0f);
    ImDrawList* draw = ImGui::GetBackgroundDrawList();
    ImFont* subFont = SubFont();
    ImFont* measureFont = subFont ? subFont : ImGui::GetFont();

    // --- 1. Bottom-Left Text Chat Feed & Composer ---
    if (ctx.profile.textChatEnabled || ctx.chatInputOpen) {
        const float leftX = compact ? 18.0f : 24.0f;
        const float chatW = std::clamp(vp->Size.x * 0.36f, 270.0f, 430.0f);
        const float composerH = 34.0f;
        const float baseY = vp->Size.y - (compact ? 148.0f : 182.0f);
        float msgBottomY = ctx.chatInputOpen ? (baseY - composerH - 8.0f) : baseY;

        constexpr size_t kMaxVisibleMessages = 7u;
        size_t rendered = 0;
        const auto& history = ctx.localChatHistory;
        for (auto it = history.rbegin(); it != history.rend() && rendered < kMaxVisibleMessages; ++it) {
            const auto& msg = *it;
            if (!ctx.chatInputOpen && msg.ageSec >= 9.0f) {
                break;
            }
            const float fade = ctx.chatInputOpen
                ? 1.0f
                : std::clamp((9.0f - msg.ageSec) / 1.2f, 0.0f, 1.0f);

            const char* tag = "[ALL]";
            ImU32 accentCol = kU32Sky;
            ImU32 textCol = kU32IceWhite;
            if (msg.channel == engine::networking::ChatChannel::Team) {
                tag = "[TEAM]";
                accentCol = kU32Mint;
            } else if (msg.channel == engine::networking::ChatChannel::System) {
                tag = "[SYS]";
                accentCol = kU32Amber;
                textCol = kU32Amber;
            }

            char lineBuf[320];
            if (msg.channel == engine::networking::ChatChannel::System || msg.senderName.empty()) {
                std::snprintf(lineBuf, sizeof(lineBuf), "%s %s", tag, msg.text.c_str());
            } else {
                std::snprintf(lineBuf, sizeof(lineBuf), "%s %s: %s", tag, msg.senderName.c_str(), msg.text.c_str());
            }

            const float fontSize = 14.5f;
            const float wrapW = std::max(120.0f, chatW - 22.0f);
            const ImVec2 txtSz = measureFont
                ? measureFont->CalcTextSizeA(fontSize, FLT_MAX, wrapW, lineBuf)
                : ImVec2(chatW - 22.0f, 16.0f);
            const float rowH = std::max(23.0f, txtSz.y + 8.0f);
            const ImVec2 cardMin(leftX, msgBottomY - rowH);
            const ImVec2 cardMax(leftX + chatW, msgBottomY);

            DrawChamferedSlab(
                draw, cardMin, cardMax, 5.0f,
                ApplyAlpha(kU32ObsidianBg, 0.84f * fade),
                ApplyAlpha(accentCol, 0.72f * fade), false);
            draw->AddRectFilled(
                ImVec2(cardMin.x + 1.0f, cardMin.y + 3.0f),
                ImVec2(cardMin.x + 4.0f, cardMax.y - 3.0f),
                ApplyAlpha(accentCol, 0.92f * fade));

            const ImVec2 textPos(cardMin.x + 10.0f, cardMin.y + 4.0f);
            draw->AddText(
                measureFont, fontSize,
                ImVec2(textPos.x + 1.0f, textPos.y + 1.0f),
                ApplyAlpha(IM_COL32(0, 0, 0, 175), fade),
                lineBuf, nullptr, wrapW);
            draw->AddText(
                measureFont, fontSize, textPos,
                ApplyAlpha(textCol, fade),
                lineBuf, nullptr, wrapW);

            msgBottomY -= (rowH + 4.0f);
            ++rendered;
        }

        if (ctx.chatInputOpen && ctx.chatInputBuf && ctx.chatInputBufSize > 0) {
            if (ctx.chatComposeChannel == engine::networking::ChatChannel::System) {
                ctx.chatComposeChannel = engine::networking::ChatChannel::Team;
            }
            const bool isTeamCh = (ctx.chatComposeChannel == engine::networking::ChatChannel::Team);
            const ImU32 compAccent = isTeamCh ? kU32Mint : kU32Sky;
            const ImVec2 compMin(leftX, baseY - composerH);
            const ImVec2 compMax(leftX + chatW, baseY);
            DrawChamferedSlab(draw, compMin, compMax, 6.0f, kU32ObsidianBg, compAccent, false);

            ImGui::SetNextWindowPos(ImVec2(compMin.x + 4.0f, compMin.y + 3.0f), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(chatW - 8.0f, composerH - 6.0f), ImGuiCond_Always);
            constexpr ImGuiWindowFlags kChatWinFlags =
                ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
                ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove;
            if (ImGui::Begin("##InMatchChatComposer", nullptr, kChatWinFlags)) {
                ImGui::PushStyleColor(ImGuiCol_Button, isTeamCh ? ImVec4(0.11f, 0.34f, 0.26f, 0.92f) : ImVec4(0.12f, 0.28f, 0.42f, 0.92f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, isTeamCh ? ImVec4(0.16f, 0.46f, 0.36f, 0.95f) : ImVec4(0.18f, 0.38f, 0.56f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_Text, isTeamCh ? kMint : kSky);
                if (ImGui::Button(isTeamCh ? "TEAM##ChatCh" : "ALL##ChatCh", ImVec2(54.0f, 24.0f))) {
                    ctx.chatComposeChannel = isTeamCh
                        ? engine::networking::ChatChannel::All
                        : engine::networking::ChatChannel::Team;
                }
                ImGui::PopStyleColor(3);
                ImGui::SameLine(0.0f, 6.0f);

                if (ctx.chatFocusRequested) {
                    ImGui::SetKeyboardFocusHere();
                    ctx.chatFocusRequested = false;
                }
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.07f, 0.08f, 0.11f, 0.95f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.96f, 0.97f, 0.98f, 1.0f));
                const ImGuiInputTextFlags inputFlags =
                    ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CallbackCompletion;
                const bool submitted = ImGui::InputTextWithHint(
                    "##ChatInput",
                    "Message (Tab: Team/All, Esc: Close)...",
                    ctx.chatInputBuf,
                    ctx.chatInputBufSize,
                    inputFlags,
                    ChatInputCallback,
                    &ctx.chatComposeChannel);
                ImGui::PopStyleColor(2);
                if (submitted && ctx.onSendChat) {
                    ctx.onSendChat(ctx.chatComposeChannel, ctx.chatInputBuf);
                } else if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && ctx.onCloseChat) {
                    ctx.onCloseChat();
                }
            }
            ImGui::End();
        }
    }

    // --- 2. Bottom-Right Active VOIP Speaker Stack ---
    if (!ctx.isOnline) {
        return;
    }

    std::vector<SpeakerPill> pills;
    if (ctx.localMicTransmitting) {
        pills.push_back(SpeakerPill{
            ctx.profile.playerName.empty() ? "YOU" : ctx.profile.playerName,
            ctx.localMicScope,
            ctx.localMicRms,
            1.0f,
            true
        });
    }
    const auto& remoteSpeakers = ctx.remoteMatch.ActiveSpeakers();
    for (const auto& spk : remoteSpeakers) {
        pills.push_back(SpeakerPill{
            spk.displayName,
            spk.scope,
            spk.rmsLevel,
            std::clamp(spk.remainingSec / 0.16f, 0.0f, 1.0f),
            false
        });
    }

    const float spkW = compact ? 208.0f : 236.0f;
    const float spkX = vp->Size.x - spkW - (compact ? 18.0f : 24.0f);
    float spkBottomY = vp->Size.y - (compact ? 148.0f : 182.0f);

    if (pills.empty()) {
        if (!compact && ctx.profile.voiceChatMode != 0) {
            const float chipH = 20.0f;
            const ImVec2 cMin(spkX + 36.0f, spkBottomY - chipH);
            const ImVec2 cMax(spkX + spkW, spkBottomY);
            DrawChamferedSlab(draw, cMin, cMax, 5.0f, ApplyAlpha(kU32ObsidianBg, 0.65f), kU32Hairline, true);
            char voipHint[64];
            if (ctx.profile.voiceChatMode == 2) {
                std::snprintf(voipHint, sizeof(voipHint), "VOIP: OPEN MIC");
            } else {
                const char* sqKey = engine::input::InputActionMapper::ScancodeDisplayName(
                    ctx.actionMapper.BoundScancode(engine::input::BindableAction::PushToTalk));
                const char* pxKey = engine::input::InputActionMapper::ScancodeDisplayName(
                    ctx.actionMapper.BoundScancode(engine::input::BindableAction::PushToTalkProx));
                if (ctx.profile.voiceProximityEnabled) {
                    std::snprintf(voipHint, sizeof(voipHint), "PTT [%s] SQD  [%s] PRX", sqKey, pxKey);
                } else {
                    std::snprintf(voipHint, sizeof(voipHint), "PTT [%s] SQUAD", sqKey);
                }
            }
            DrawCrispText(draw, subFont, 12.0f, ImVec2(cMin.x + 10.0f, cMin.y + 3.5f), ApplyAlpha(kU32MutedGray, 0.80f), voipHint);
        }
        return;
    }

    const float nowSec = static_cast<float>(ImGui::GetTime());
    const float pillH = 27.0f;
    for (size_t i = 0; i < pills.size() && i < 6u; ++i) {
        const auto& p = pills[i];
        const bool isProx = (p.scope == engine::networking::VoiceScope::Proximity);
        const ImU32 accent = isProx ? kU32Amber : kU32Mint;
        const ImVec2 a(spkX, spkBottomY - pillH);
        const ImVec2 b(spkX + spkW, spkBottomY);
        DrawChamferedSlab(
            draw, a, b, 6.0f,
            ApplyAlpha(kU32ObsidianBg, 0.90f * p.alpha),
            ApplyAlpha(accent, 0.85f * p.alpha), true);

        const char* badge = isProx ? "PROX" : (p.isLocal ? "MIC" : "SQD");
        DrawCrispText(draw, subFont, 12.5f, ImVec2(a.x + 10.0f, a.y + 6.5f), ApplyAlpha(accent, p.alpha), badge);

        char nameBuf[36];
        std::snprintf(nameBuf, sizeof(nameBuf), "%.18s", p.name.c_str());
        DrawCrispText(draw, subFont, 13.5f, ImVec2(a.x + 54.0f, a.y + 5.5f), ApplyAlpha(kU32IceWhite, p.alpha), nameBuf);

        // 5-bar RMS meter on the right side of the speaker card
        const float energy = std::clamp(p.rms * 5.2f, 0.18f, 1.0f);
        const float barStartX = b.x - 36.0f;
        const float barBaseY = b.y - 6.0f;
        for (int bar = 0; bar < 5; ++bar) {
            const float wave = 0.55f + 0.45f * std::sin(nowSec * 16.0f + static_cast<float>(bar) * 1.15f);
            const float h = std::max(3.0f, 15.0f * energy * wave);
            const float bx = barStartX + static_cast<float>(bar) * 5.5f;
            draw->AddRectFilled(
                ImVec2(bx, barBaseY - h),
                ImVec2(bx + 3.2f, barBaseY),
                ApplyAlpha(accent, p.alpha));
        }

        spkBottomY -= (pillH + 5.0f);
    }
}

} // namespace game::ui::hud
