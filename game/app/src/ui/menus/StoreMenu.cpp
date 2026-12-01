#include "ui/menus/MenuRoutes.hpp"
#include "ui/widgets/PreviewViewport.hpp"
#include "ui/widgets/UiTheme.hpp"
#include "ui/widgets/WeaponCard.hpp"
#include "engine/core/Localization.hpp"
#include "gameplay/progression/CareerCatalog.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <imgui.h>
#include <string>
#include <vector>

namespace game::ui::menus {

using namespace game::ui::widgets;

namespace {

struct ArmoryRuntimeFlags {
    bool inMatch = false;
    bool isFiringRange = false;
    bool hasLocalActor = false;
    bool canMatchBuy = false;
    int32_t matchCredits = 0;
    const gameplay::game_modes::SimActor* localSim = nullptr;
};

bool ContainsCaseInsensitive(const std::string& haystack, const std::string& needle) {
    if (needle.empty()) return true;
    if (haystack.size() < needle.size()) return false;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle.begin(), needle.end(),
        [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        });
    return it != haystack.end();
}

const char* FireModeLabel(gameplay::weapons::FireMode mode) {
    switch (mode) {
    case gameplay::weapons::FireMode::Semi:  return "SEMI";
    case gameplay::weapons::FireMode::Burst: return "BURST";
    case gameplay::weapons::FireMode::Auto:  return "AUTO";
    }
    return "AUTO";
}

const char* AmmoKindLabel(uint8_t ammoKind) {
    switch (ammoKind) {
    case 1: return "AP";
    case 2: return "INCENDIARY";
    case 3: return "SUBSONIC";
    default: return "FMJ";
    }
}

void ResetArmoryOrbit(const SessionUiContext& ctx) {
    ctx.armoryPreview.manualOrbitActive = false;
    ctx.armoryPreview.yawOffsetDeg = 0.0f;
    ctx.armoryPreview.pitchOffsetDeg = 0.0f;
    ctx.armoryPreview.zoomScale = 1.0f;
}

float ComputeShowcaseViewportHeight(float colW, float availColH, float reservedBelow, bool stacked, float maxH = 540.0f) {
    if (stacked) {
        return std::clamp(colW * 0.56f, 180.0f, 360.0f);
    }
    const float freeH = std::max(92.0f, availColH - reservedBelow);
    const float aspectH = std::max(145.0f, colW * 0.56f);
    return std::clamp(std::min(freeH, aspectH), 92.0f, maxH);
}

uint8_t ResolveWeaponSlotIndex(gameplay::weapons::WeaponCategory cat) {
    if (cat == gameplay::weapons::WeaponCategory::Pistol) return 1u;
    if (cat == gameplay::weapons::WeaponCategory::Melee) return 2u;
    return 0u;
}

const char* WeaponSlotShortTag(uint8_t slot) {
    switch (slot) {
    case 1u: return "SLOT 2 · SIDEARM";
    case 2u: return "SLOT 3 · MELEE";
    default: return "SLOT 1 · PRIMARY";
    }
}

std::string EquippedWeaponIdForSlot(const SessionUiContext& ctx, const ArmoryRuntimeFlags& rt, uint8_t slot) {
    if (rt.hasLocalActor && slot < 3u && !ctx.worldView.local.slotWeaponIds[slot].empty()) {
        return ctx.worldView.local.slotWeaponIds[slot];
    }
    if (slot == 1u) return ctx.matchSettings.startingSidearmId;
    if (slot == 2u) return ctx.matchSettings.startingMeleeId;
    return ctx.matchSettings.startingWeaponId;
}

bool IsWeaponEquippedInAssignedSlot(
    const SessionUiContext& ctx,
    const ArmoryRuntimeFlags& rt,
    const gameplay::weapons::WeaponDefinition& def) {
    const uint8_t slot = ResolveWeaponSlotIndex(def.category);
    return EquippedWeaponIdForSlot(ctx, rt, slot) == def.id;
}

void EquipWeaponInSession(
    const SessionUiContext& ctx,
    const gameplay::weapons::WeaponDefinition& def,
    const ArmoryRuntimeFlags& rt) {
    const uint8_t slot = ResolveWeaponSlotIndex(def.category);
    if (slot == 1u) {
        ctx.matchSettings.startingSidearmId = def.id;
        ctx.profile.preferredSidearmId = def.id;
    } else if (slot == 2u) {
        ctx.matchSettings.startingMeleeId = def.id;
        ctx.profile.preferredMeleeId = def.id;
    } else {
        ctx.matchSettings.startingWeaponId = def.id;
        ctx.profile.preferredWeaponId = def.id;
    }
    const auto& loc = ctx.worldView.local;
    if (!ctx.isOnline) {
        if (rt.inMatch && rt.canMatchBuy && loc.slotWeaponIds[slot] != def.id) {
            if (!ctx.localMatch.TryBuyWeapon(def.id)) {
                ctx.localMatch.SetLocalWeapon(def.id);
            }
        } else {
            ctx.localMatch.SetLocalWeapon(def.id);
        }
    } else if (rt.hasLocalActor) {
        if (rt.inMatch && rt.canMatchBuy && loc.weaponId != def.id) {
            if (!ctx.remoteMatch.SendBuyWeapon(def.id)) {
                ctx.remoteMatch.SendSetWeapon(def.id);
            }
        } else {
            ctx.remoteMatch.SendSetWeapon(def.id);
        }
    }
    gameplay::progression::LocalProfileStore::Save(ctx.profile);
    ctx.storeFeedback = std::string("Equipped ") + def.displayName + " (" + WeaponSlotShortTag(slot) + ")";
}

void ApplyEquippedOperatorToMatch(const SessionUiContext& ctx, const gameplay::player::OperatorDefinition& op) {
    ctx.matchSettings.operatorId = op.id;
    ctx.matchSettings.operatorSkinIndex = op.skinIndex;
    ctx.matchSettings.operatorMaxHealth = op.maxHealth;
    ctx.matchSettings.operatorMaxArmor = op.maxArmor;
    ctx.matchSettings.operatorSpeedMult = op.speedMult;
    ctx.matchSettings.operatorReloadMult = op.reloadMult;
    ctx.matchSettings.operatorCreditMult = op.creditMult;
    ctx.matchSettings.operatorHeadshotMult = op.headshotBonusMult;
    ctx.matchSettings.operatorAbility = static_cast<uint8_t>(op.ability);
    ctx.matchSettings.operatorAbilityCooldown = op.abilityCooldownSec;
    ctx.matchSettings.operatorReviveSpeedMult = op.reviveSpeedMult;
    ctx.matchSettings.operatorSuppressionResistMult = op.suppressionResistMult;
    ctx.matchSettings.operatorHazardImmune = op.hazardImmune;
    ctx.matchSettings.operatorBlastResistMult = op.blastResistMult;
    ctx.matchSettings.operatorSilentMovement = op.silentMovement;
    ctx.matchSettings.operatorGadgetDamageMult = op.gadgetDamageMult;
    ctx.profile.equippedOperatorId = op.id;
    ctx.profile.preferredSkinIndex = op.skinIndex;
    if (!ctx.isOnline) {
        ctx.localMatch.SetLocalOperator(
            op.id, op.skinIndex, op.maxHealth, op.maxArmor,
            op.speedMult, op.reloadMult, op.creditMult, op.headshotBonusMult,
            static_cast<uint8_t>(op.ability), op.abilityCooldownSec,
            op.reviveSpeedMult, op.suppressionResistMult,
            op.hazardImmune, op.blastResistMult, op.silentMovement, op.gadgetDamageMult);
    } else {
        ctx.remoteMatch.SendSetOperator(op.id, op.skinIndex, op.speedMult);
    }
}

void DrawWeaponMasterySummary(const SessionUiContext& ctx, const std::string& weaponId, bool compactSingleBar = false) {
    const auto it = ctx.profile.weaponMastery.find(weaponId);
    const auto wm = (it != ctx.profile.weaponMastery.end())
        ? it->second
        : gameplay::progression::WeaponMasteryEntry{};
    const auto info = gameplay::progression::ComputeWeaponMasteryInfo(wm.xp);
    const ImVec4 tierCol = (info.level >= 6) ? kGold : ((info.level >= 4) ? kMint : kSky);

    char barLbl[96];
    if (compactSingleBar) {
        if (info.isMaxLevel) {
            std::snprintf(barLbl, sizeof(barLbl), "MASTERY LV %u %s  //  %u XP (MAX)  ·  %u KILLS", info.level, info.tierName, info.currentXp, wm.kills);
        } else {
            std::snprintf(barLbl, sizeof(barLbl), "MASTERY LV %u %s  //  %u/%u XP  ·  %u KILLS", info.level, info.tierName, info.currentXp, info.nextLevelXp, wm.kills);
        }
    } else {
        if (info.isMaxLevel) {
            std::snprintf(barLbl, sizeof(barLbl), "Lv %u %s  //  %u XP (MAX)", info.level, info.tierName, info.currentXp);
        } else {
            std::snprintf(barLbl, sizeof(barLbl), "Lv %u %s  //  %u/%u XP", info.level, info.tierName, info.currentXp, info.nextLevelXp);
        }
        ImGui::TextColored(tierCol, "MASTERY LV %u (%s)  ·  %u KILLS  ·  %u HS",
            info.level, info.tierName, wm.kills, wm.headshots);
    }
    ImGui::PushStyleColor(ImGuiCol_PlotHistogram, tierCol);
    ImGui::ProgressBar(info.progressRatio, ImVec2(-1.0f, std::max(ScaledBtnH(20.0f), ImGui::GetTextLineHeight() + 6.0f)), barLbl);
    ImGui::PopStyleColor();
}

void DrawPreviewToolbar(const SessionUiContext& ctx, bool showGameViewToggle) {
    if (showGameViewToggle) {
        if (DrawTabButton("INSPECT", !ctx.previewGameView, ScaledUiPx(86.0f), 24.0f)) {
            ctx.previewGameView = false;
        }
        ImGui::SameLine(0.0f, 6.0f);
        if (DrawTabButton("1P VIEW", ctx.previewGameView, ScaledUiPx(88.0f), 24.0f)) {
            ctx.previewGameView = true;
        }
    } else {
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(kZincMuted, "3D STUDIO SHOWCASE");
    }

    const bool hasOrbitMod = ctx.armoryPreview.manualOrbitActive ||
        std::abs(ctx.armoryPreview.zoomScale - 1.0f) > 0.03f;
    if (hasOrbitMod && (!showGameViewToggle || !ctx.previewGameView)) {
        const float resetW = ScaledUiPx(92.0f);
        ImGui::SameLine();
        const float avail = ImGui::GetContentRegionAvail().x;
        if (avail > resetW + 4.0f) {
            ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - resetW);
        }
        if (DrawTabButton("RESET 3D", false, resetW, 24.0f)) {
            ResetArmoryOrbit(ctx);
        }
    }
}

void DrawWeaponStatComparisonBlock(
    const gameplay::weapons::WeaponDefinition& baseDef,
    const gameplay::weapons::WeaponDefinition& eff,
    bool showDeltas,
    bool includeControlBar,
    bool includePrecisionBar) {
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
    auto fmtSignedPct = [](float pct, char* buf, size_t n) {
        if (std::abs(pct) < 0.5f) {
            buf[0] = '\0';
            return;
        }
        std::snprintf(buf, n, "%+.0f%%", pct);
    };

    const float baseDmg = baseDef.baseDamage * static_cast<float>(baseDef.pelletsPerShot);
    const float effDmg = eff.baseDamage * static_cast<float>(eff.pelletsPerShot);
    char dmgDelta[24]{};
    if (showDeltas && baseDmg > 0.01f) {
        fmtSignedPct(((effDmg - baseDmg) / baseDmg) * 100.0f, dmgDelta, sizeof(dmgDelta));
    }
    char dmgFmt[24];
    if (eff.pelletsPerShot > 1u) {
        std::snprintf(dmgFmt, sizeof(dmgFmt), "%%.0f (%ux)", eff.pelletsPerShot);
    } else {
        std::snprintf(dmgFmt, sizeof(dmgFmt), "%%.0f");
    }
    DrawEditorialStatComparisonBar("DAMAGE", baseDmg, effDmg, 135.0f, dmgFmt, kCoral, true, dmgDelta);

    DrawEditorialStatComparisonBar("FIRE RATE", baseDef.rpm, eff.rpm, 1000.0f, "%.0f RPM", kAmber, true, nullptr);

    char rngDelta[24]{};
    if (showDeltas && baseDef.damageFalloffEndMeters > 0.01f) {
        fmtSignedPct(
            ((eff.damageFalloffEndMeters - baseDef.damageFalloffEndMeters) / baseDef.damageFalloffEndMeters) * 100.0f,
            rngDelta, sizeof(rngDelta));
    }
    DrawEditorialStatComparisonBar(
        "RANGE", baseDef.damageFalloffEndMeters, eff.damageFalloffEndMeters, 150.0f, "%.0f m", kMint, true, rngDelta);

    if (includeControlBar) {
        const float baseControl = std::clamp(100.0f - baseDef.recoilPitchDeg * 14.0f, 10.0f, 99.0f);
        const float effControl = std::clamp(100.0f - eff.recoilPitchDeg * 14.0f, 10.0f, 99.0f);
        char ctrlDelta[24]{};
        if (showDeltas && baseDef.recoilPitchDeg > 0.01f) {
            const float recoilPct = ((eff.recoilPitchDeg - baseDef.recoilPitchDeg) / baseDef.recoilPitchDeg) * 100.0f;
            if (std::abs(recoilPct) >= 0.5f) {
                std::snprintf(ctrlDelta, sizeof(ctrlDelta), "%+.0f%% RECOIL", recoilPct);
            }
        }
        DrawEditorialStatComparisonBar("CONTROL", baseControl, effControl, 100.0f, "%.0f%%", kSky, true, ctrlDelta);
    }

    if (includePrecisionBar) {
        const float baseAcc = std::clamp(100.0f - baseDef.adsSpreadDeg * 42.0f, 12.0f, 99.0f);
        const float effAcc = std::clamp(100.0f - eff.adsSpreadDeg * 42.0f, 12.0f, 99.0f);
        char accDelta[24]{};
        if (showDeltas && baseDef.adsSpreadDeg > 0.005f) {
            const float spreadPct = ((eff.adsSpreadDeg - baseDef.adsSpreadDeg) / baseDef.adsSpreadDeg) * 100.0f;
            if (std::abs(spreadPct) >= 0.5f) {
                std::snprintf(accDelta, sizeof(accDelta), "%+.0f%% SPREAD", spreadPct);
            }
        }
        DrawEditorialStatComparisonBar("PRECISION", baseAcc, effAcc, 100.0f, "%.0f%%", kMint, true, accDelta);
    }

    char magDelta[24]{};
    if (showDeltas && eff.magazineSize != baseDef.magazineSize) {
        const int32_t diff = static_cast<int32_t>(eff.magazineSize) - static_cast<int32_t>(baseDef.magazineSize);
        std::snprintf(magDelta, sizeof(magDelta), "%+d", diff);
    }
    DrawEditorialStatComparisonBar(
        "MAGAZINE",
        static_cast<float>(baseDef.magazineSize),
        static_cast<float>(eff.magazineSize),
        65.0f,
        "%.0f rds",
        kSky,
        true,
        magDelta);
    ImGui::PopStyleVar();
}

uint32_t CountActiveMods(const gameplay::weapons::EquippedAttachments& att) {
    uint32_t count = 0;
    if (att.opticId != "optic_iron") ++count;
    if (att.barrelId != "barrel_none") ++count;
    if (att.magazineId != "mag_standard") ++count;
    if (att.gripId != "grip_none") ++count;
    if (att.laserId != "laser_none") ++count;
    if (att.ammoId != "ammo_fmj") ++count;
    return count;
}

std::string DescribeAttachmentEffects(const gameplay::weapons::AttachmentDefinition& att) {
    std::string out;
    auto append = [&](const std::string& s) {
        if (!out.empty()) out += "  ·  ";
        out += s;
    };
    if (att.silenced) append("SILENCED");
    if (att.magSizeBonus != 0) {
        append((att.magSizeBonus > 0 ? "+" : "") + std::to_string(att.magSizeBonus) + " MAG");
    }
    auto appendPct = [&](float mult, const char* tag) {
        const int pct = static_cast<int>(std::lround((mult - 1.0f) * 100.0f));
        if (pct == 0) return;
        char buf[32];
        std::snprintf(buf, sizeof(buf), "%+d%% %s", pct, tag);
        append(buf);
    };
    appendPct(att.damageMultiplier, "DMG");
    appendPct(att.recoilMultiplier, "RECOIL");
    appendPct(att.adsSpreadMultiplier, "ADS SPREAD");
    appendPct(att.hipfireSpreadMultiplier, "HIP SPREAD");
    appendPct(att.rangeMultiplier, "RANGE");
    if (att.armorPenetration > 0.01f) {
        char buf[32];
        std::snprintf(buf, sizeof(buf), "+%.0f%% AP", att.armorPenetration * 100.0f);
        append(buf);
    }
    if (att.adsFovMultiplier < 0.90f) {
        if (att.adsFovMultiplier <= 0.45f) append("12x OPTIC");
        else if (att.adsFovMultiplier <= 0.65f) append("4x OPTIC");
        else append("2x OPTIC");
    }
    if (out.empty()) out = "Factory standard configuration";
    return out;
}

void RenderLoadoutSummaryStrip(const SessionUiContext& ctx, float availW, const ArmoryRuntimeFlags& rt) {
    const std::string primId = EquippedWeaponIdForSlot(ctx, rt, 0u);
    const std::string sideId = EquippedWeaponIdForSlot(ctx, rt, 1u);
    const std::string melId = EquippedWeaponIdForSlot(ctx, rt, 2u);
    const auto* primDef = ctx.weaponDb.Find(primId);
    const auto* sideDef = ctx.weaponDb.Find(sideId);
    const auto* melDef = ctx.weaponDb.Find(melId);
    const auto* eqOp = ctx.operatorDb.Find(ctx.profile.equippedOperatorId);
    const uint32_t modCount = CountActiveMods(ctx.matchSettings.attachments);

    if (availW < 760.0f) {
        ImGui::TextDisabled("SLOTS:");
        ImGui::SameLine();
        ImGui::TextColored(kZincText, "[1] %s · [2] %s · [3] %s · %u/6 Mods",
            primDef ? primDef->displayName.c_str() : primId.c_str(),
            sideDef ? sideDef->displayName.c_str() : sideId.c_str(),
            melDef ? melDef->displayName.c_str() : melId.c_str(),
            modCount);
        return;
    }

    const auto drawStripChip = [&](const char* id, const char* prefix, const char* value, const ImVec4& col, bool activeTab) {
        ImGui::PushID(id);
        ImGui::PushStyleColor(ImGuiCol_Button, activeTab ? ImVec4(0.14f, 0.16f, 0.21f, 1.0f) : ImVec4(0.08f, 0.09f, 0.12f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.18f, 0.20f, 0.27f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, col);
        char lbl[96];
        std::snprintf(lbl, sizeof(lbl), "%s: %s", prefix, value);
        const bool clicked = ImGui::Button(lbl, ImVec2(0.0f, ScaledBtnH(24.0f)));
        ImGui::PopStyleColor(3);
        ImGui::PopID();
        return clicked;
    };

    const bool viewingPrim = (ctx.storeTab == StoreTab::Weapons && ctx.previewWeaponId == primId);
    if (drawStripChip("##ChipSlot1", "[1] PRIMARY",
            primDef ? primDef->displayName.c_str() : primId.c_str(),
            kAmber, viewingPrim)) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
        ctx.storeTab = StoreTab::Weapons;
        ctx.previewWeaponId = primId;
    }
    ImGui::SameLine(0.0f, 5.0f);

    const bool viewingSide = (ctx.storeTab == StoreTab::Weapons && ctx.previewWeaponId == sideId);
    if (drawStripChip("##ChipSlot2", "[2] SIDEARM",
            sideDef ? sideDef->displayName.c_str() : sideId.c_str(),
            kSky, viewingSide)) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
        ctx.storeTab = StoreTab::Weapons;
        ctx.storeCategoryFilter = static_cast<int>(gameplay::weapons::WeaponCategory::Pistol);
        ctx.previewWeaponId = sideId;
    }
    ImGui::SameLine(0.0f, 5.0f);

    const bool viewingMel = (ctx.storeTab == StoreTab::Weapons && ctx.previewWeaponId == melId);
    if (drawStripChip("##ChipSlot3", "[3] MELEE",
            melDef ? melDef->displayName.c_str() : melId.c_str(),
            kMint, viewingMel)) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
        ctx.storeTab = StoreTab::Weapons;
        ctx.storeCategoryFilter = static_cast<int>(gameplay::weapons::WeaponCategory::Melee);
        ctx.previewWeaponId = melId;
    }
    ImGui::SameLine(0.0f, 5.0f);

    char modBuf[48];
    std::snprintf(modBuf, sizeof(modBuf), "%u/6", modCount);
    if (drawStripChip("##ChipMods", "MODS", modBuf, modCount > 0 ? kAmber : kZincMuted, ctx.storeTab == StoreTab::Gunsmith)) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
        ctx.storeTab = StoreTab::Gunsmith;
    }
    ImGui::SameLine(0.0f, 5.0f);

    const ImVec4 opCol = eqOp ? ImVec4(eqOp->badgeColor.r, eqOp->badgeColor.g, eqOp->badgeColor.b, 1.0f) : kMint;
    if (drawStripChip("##ChipOp", "OP", eqOp ? eqOp->name.c_str() : "Vanguard", opCol, ctx.storeTab == StoreTab::Operators)) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
        ctx.storeTab = StoreTab::Operators;
    }
    if (rt.hasLocalActor && availW >= 1120.0f) {
        const auto& loc = ctx.worldView.local;
        const auto* th = ctx.throwableDb.FindByKind(loc.selectedThrowable);
        if (th) {
            ImGui::SameLine(0.0f, 5.0f);
            char thBuf[48];
            const uint32_t cnt = (th->kind < loc.throwableCounts.size()) ? loc.throwableCounts[th->kind] : 0u;
            std::snprintf(thBuf, sizeof(thBuf), "%s (%u)", th->name.c_str(), cnt);
            if (drawStripChip("##ChipUtil", "[G] UTIL", thBuf, kMint, ctx.storeTab == StoreTab::Throwables)) {
                ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
                ctx.storeTab = StoreTab::Throwables;
            }
        }
    }
}

void RenderWeaponsTab(const SessionUiContext& ctx, const ResponsiveLayout& rl, const ArmoryRuntimeFlags& rt, bool stackStore) {
    const auto& loc = ctx.worldView.local;
    const float bodyAvailW = ImGui::GetContentRegionAvail().x;
    const float s = (ImGui::GetStyle().FontScaleMain > 1.30f) ? (ImGui::GetStyle().FontScaleMain * 0.90f) : 1.0f;

    static char s_weaponSearch[48] = {};
    static bool s_ownedOnly = false;

    static constexpr const char* kCatalogOrder[] = {
        "ar_m4", "ar_scar", "ar_famas", "ar_akm", "ar_mk18", "ar_m16",
        "std_ak47", "std_hunting_rifle", "std_laser_carbine",
        "tac_mk1", "tac_ak47", "tac_ak102", "tac_ak103", "tac_ar18", "tac_ddm4pdw", "tac_f90", "tac_g36c",
        "tac_hk416", "tac_lvaw", "tac_m14", "tac_m4", "tac_mcx", "tac_mk18", "tac_scar", "tac_sr16",
        "smg_compact", "smg_mp5", "smg_uzi_silenced", "smg_mp5_tac", "smg_ump40", "smg_r90", "smg_cx8", "std_10mm_smg",
        "tac_mp5", "tac_mp510", "tac_mp5a3", "tac_mp7", "tac_mp9", "tac_mp17", "tac_mpx", "tac_p90tr", "tac_spc9", "tac_tec9", "tac_ump45",
        "shotgun_breacher", "shotgun_m870", "shotgun_auto", "shotgun_590a1", "shotgun_benelli_m4", "shotgun_fab", "shotgun_dt22",
        "std_combat_shotgun", "std_sawed_off", "std_shotgun",
        "tac_b1301", "tac_b1301_fbi", "tac_supernova",
        "sniper_dmr", "sniper_scout", "sniper_awm", "sniper_50bmg", "sniper_crossbow", "sniper_sako85", "std_watz2000", "tac_m24",
        "lmg_m249", "tac_rpd",
        "launcher_rpg", "launcher_at4", "tac_m32a1",
        "pistol_p226", "pistol_tactical", "pistol_silenced", "pistol_akimbo",
        "pistol_m9", "pistol_c1911", "pistol_eder22", "pistol_p350", "pistol_ap85", "pistol_pt8", "pistol_revolver_357", "pistol_ruger22", "pistol_flaregun",
        "std_10mm_pistol", "std_heavy_pistol", "std_revolver", "std_laser_pistol", "std_plasma_pistol", "std_needle_pistol",
        "tac_fn509", "tac_g19g5", "tac_kimber1911", "tac_m45a1", "tac_p229", "tac_p99", "tac_python",
        "melee_knife", "melee_karambit", "melee_katana", "melee_hatchet",
        "std_combat_knife", "std_crowbar", "std_baseball_bat", "std_junk_spear", "std_ripper", "std_power_fist",
        "mk2_grenade"
    };

    struct CatFilter { int cat; const char* label; };
    static constexpr CatFilter kFilters[10] = {
        {-1, "ALL"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::AssaultRifle), "ASSAULT"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::SMG), "SMG"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::Shotgun), "SHOTGUN"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::SniperRifle), "SNIPER"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::LMG), "LMG"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::Launcher), "LAUNCHER"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::Pistol), "PISTOL"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::Melee), "MELEE"},
        {static_cast<int>(gameplay::weapons::WeaponCategory::Grenade), "ORDNANCE"},
    };

    // Build filtered owned & catalog lists so Owned Weapons appear in their own dedicated section
    std::vector<const gameplay::weapons::WeaponDefinition*> ownedList;
    std::vector<const gameplay::weapons::WeaponDefinition*> catalogList;
    ownedList.reserve(24);
    catalogList.reserve(96);
    const std::string query(s_weaponSearch);
    for (const char* wId : kCatalogOrder) {
        const auto* def = ctx.weaponDb.Find(wId);
        if (!def) continue;
        if (ctx.storeCategoryFilter >= 0 && static_cast<int>(def->category) != ctx.storeCategoryFilter) continue;
        if (!query.empty() &&
            !ContainsCaseInsensitive(def->displayName, query) &&
            !ContainsCaseInsensitive(def->id, query) &&
            !ContainsCaseInsensitive(WeaponCategoryBadge(def->category), query)) {
            continue;
        }
        if (gameplay::progression::LocalProfileStore::IsWeaponUnlocked(ctx.profile, def->id)) {
            ownedList.push_back(def);
        } else if (!s_ownedOnly) {
            catalogList.push_back(def);
        }
    }
    const size_t totalFiltered = ownedList.size() + catalogList.size();

    const float leftW = stackStore ? bodyAvailW : (bodyAvailW * 0.46f);
    ImGui::BeginChild("##WeaponsBrowserCol", ImVec2(leftW, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0,
        stackStore ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));

    // Search + Owned Toggle Row (scoped to left browser so right 3D inspector keeps full height)
    const float filterColW = ImGui::GetContentRegionAvail().x;
    const float ownedBtnW = ScaledUiPx(106.0f);
    const float clearBtnW = (s_weaponSearch[0] != '\0') ? ScaledUiPx(32.0f) : 0.0f;
    const float searchW = std::max(120.0f, filterColW - ownedBtnW - clearBtnW - 12.0f);
    ImGui::SetNextItemWidth(searchW);
    ImGui::InputTextWithHint("##WeaponSearch", "Search weapons (e.g. M4, AK, P90, .357)...", s_weaponSearch, sizeof(s_weaponSearch));
    if (s_weaponSearch[0] != '\0') {
        ImGui::SameLine(0.0f, 4.0f);
        if (ImGui::Button("X##ClearSearch", ImVec2(clearBtnW, 0.0f))) {
            s_weaponSearch[0] = '\0';
        }
    }
    ImGui::SameLine(0.0f, 6.0f);
    if (DrawTabButton(s_ownedOnly ? "OWNED: ON" : "OWNED ONLY", s_ownedOnly, ownedBtnW, 26.0f)) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
        s_ownedOnly = !s_ownedOnly;
    }

    // Auto-wrapping dynamic category filter pills
    const float filterStartX = ImGui::GetCursorPosX();
    float lineUsed = 0.0f;
    for (int f = 0; f < 10; ++f) {
        const float textW = ImGui::CalcTextSize(kFilters[f].label).x;
        const float pillW = std::max(48.0f * s, textW + 18.0f * s);
        if (f > 0) {
            if (lineUsed + 5.0f + pillW <= filterColW) {
                ImGui::SameLine(0.0f, 5.0f);
                lineUsed += 5.0f;
            } else {
                ImGui::SetCursorPosX(filterStartX);
                lineUsed = 0.0f;
            }
        }
        const bool active = (ctx.storeCategoryFilter == kFilters[f].cat);
        if (DrawTabButton(kFilters[f].label, active, pillW, 23.0f)) {
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.45f);
            ctx.storeCategoryFilter = kFilters[f].cat;
        }
        lineUsed += pillW;
    }
    ImGui::Spacing();

    const float availW = bodyAvailW;
    ImGui::BeginChild("##StoreWeaponsGrid", ImVec2(filterColW, stackStore ? ScaledUiPx(320.0f) : 0.0f), 0);
    HandleTouchDragScroll(rl.isTouchMode);

    if (totalFiltered == 0u) {
        ImGui::Spacing();
        ImGui::TextColored(kAmber, "No weapons match the current filter.");
        if (ImGui::Button("RESET FILTERS", ImVec2(ScaledUiPx(160.0f), ScaledBtnH(28.0f)))) {
            s_weaponSearch[0] = '\0';
            s_ownedOnly = false;
            ctx.storeCategoryFilter = -1;
        }
    } else {
        const int cols = (filterColW > 520.0f) ? 2 : 1;
        const float cellW = (filterColW - 8.0f * static_cast<float>(cols - 1) - 14.0f) / static_cast<float>(cols);
        auto drawWeaponGroup = [&](const std::vector<const gameplay::weapons::WeaponDefinition*>& group, bool isOwnedSection) {
            int colIdx = 0;
            for (const auto* def : group) {
                const uint8_t assignedSlot = ResolveWeaponSlotIndex(def->category);
                const char* slotTag = WeaponSlotShortTag(assignedSlot);
                const bool unlocked = isOwnedSection;
                const bool canUnlock = !unlocked && (ctx.profile.careerCredits >= def->buyCost);
                const bool equipped = IsWeaponEquippedInAssignedSlot(ctx, rt, *def);
                const bool sel = (ctx.previewWeaponId == def->id);

                char status[72];
                ImU32 statusCol = kU32Coral;
                if (!unlocked) {
                    std::snprintf(status, sizeof(status), canUnlock ? "UNLOCK $%u CR  //  %s" : "LOCKED · $%u CR  //  %s", def->buyCost, slotTag);
                    statusCol = canUnlock ? kU32Amber : IM_COL32(215, 85, 95, 205);
                } else if (equipped) {
                    std::snprintf(status, sizeof(status), "EQUIPPED IN %s", slotTag);
                    statusCol = kU32Mint;
                } else {
                    std::snprintf(status, sizeof(status), "OWNED  //  EQUIP TO %s", slotTag);
                    statusCol = kU32Sky;
                }

                char rightBadge[32];
                if (rt.inMatch && !rt.isFiringRange && unlocked) {
                    std::snprintf(rightBadge, sizeof(rightBadge), "%s · $%u", FireModeLabel(def->fireMode), def->buyCost);
                } else {
                    std::snprintf(rightBadge, sizeof(rightBadge), "S%u", static_cast<unsigned>(assignedSlot + 1u));
                }

                bool hov = false;
                if (DrawWeaponTileCard(*def, cellW, sel, equipped, unlocked, true, status, statusCol, &hov, rightBadge)) {
                    ctx.previewWeaponId = def->id;
                    if (unlocked) {
                        ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.68f);
                        EquipWeaponInSession(ctx, *def, rt);
                    } else {
                        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
                        ctx.storeFeedback = "Inspecting " + def->displayName + " (Locked)";
                    }
                }
                if ((colIdx % cols) != (cols - 1) && (colIdx + 1) < static_cast<int>(group.size())) {
                    ImGui::SameLine(0.0f, 8.0f);
                }
                ++colIdx;
            }
        };

        if (!ownedList.empty()) {
            ImGui::TextColored(kMint, "OWNED WEAPONS (%zu)", ownedList.size());
            ImGui::Separator();
            drawWeaponGroup(ownedList, true);
        }
        if (!catalogList.empty()) {
            if (!ownedList.empty()) ImGui::Spacing();
            ImGui::TextColored(kAmber, "ARMORY CATALOG — AVAILABLE TO UNLOCK (%zu)", catalogList.size());
            ImGui::Separator();
            drawWeaponGroup(catalogList, false);
        }
    }
    ImGui::EndChild();
    ImGui::EndChild();

    if (!stackStore) ImGui::SameLine(0.0f, 12.0f);
    else ImGui::Spacing();

    ImGui::BeginChild("##StoreWeaponInspector", ImVec2(stackStore ? availW : 0.0f, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0,
        stackStore ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
    HandleTouchDragScroll(rl.isTouchMode);

    DrawPreviewToolbar(ctx, true);

    const float inspW = ImGui::GetContentRegionAvail().x;
    const float lineH = ImGui::GetTextLineHeightWithSpacing();
    const float reservedBelowPreview = lineH * 10.6f + ScaledBtnH(28.0f) + (rt.isFiringRange ? ScaledBtnH(26.0f) : 0.0f) + 76.0f;
    const float inspH = ComputeShowcaseViewportHeight(inspW, ImGui::GetContentRegionAvail().y, reservedBelowPreview, stackStore, 540.0f);
    DrawWeaponShowcaseViewport(ctx, inspW, inspH);

    if (const auto* pDef = ctx.weaponDb.Find(ctx.previewWeaponId)) {
        const auto eff = ctx.attachmentDb.ApplyToWeapon(*pDef, ctx.matchSettings.attachments);
        const uint8_t targetSlot = ResolveWeaponSlotIndex(eff.category);
        const char* targetSlotTag = WeaponSlotShortTag(targetSlot);
        const std::string curSlotId = EquippedWeaponIdForSlot(ctx, rt, targetSlot);
        const auto* curSlotDef = ctx.weaponDb.Find(curSlotId);
        const bool owned = gameplay::progression::LocalProfileStore::IsWeaponUnlocked(ctx.profile, pDef->id);
        const bool canUnlock = !owned && (ctx.profile.careerCredits >= pDef->buyCost);
        const bool isEquipped = (curSlotId == pDef->id);

        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(isEquipped ? kAmber : (owned ? kMint : kZincText), "%s", eff.displayName.c_str());
        if (SubFont()) ImGui::PopFont();
        ImGui::SameLine();
        DrawBadgePill(
            isEquipped ? "EQUIPPED" : (owned ? "OWNED" : "LOCKED"),
            isEquipped ? ImVec4(0.16f, 0.12f, 0.04f, 1.0f) : (owned ? ImVec4(0.06f, 0.14f, 0.11f, 1.0f) : ImVec4(0.18f, 0.07f, 0.09f, 1.0f)),
            isEquipped ? kAmber : (owned ? kMint : kCoral));
        ImGui::SameLine();
        DrawBadgePill(targetSlotTag, ImVec4(0.10f, 0.13f, 0.19f, 1.0f), kSky);

        if (isEquipped) {
            ImGui::TextDisabled("%s · %s · %s · HS %.1fx · RLD %.2fs",
                WeaponCategoryBadge(eff.category),
                FireModeLabel(eff.fireMode),
                eff.silenced ? "SILENCED" : AmmoKindLabel(eff.ammoKind),
                eff.headshotMultiplier,
                eff.reloadTimeSec);
        } else {
            ImGui::TextDisabled("%s · %s · HS %.1fx · RLD %.2fs · Active %s: %s",
                WeaponCategoryBadge(eff.category),
                FireModeLabel(eff.fireMode),
                eff.headshotMultiplier,
                eff.reloadTimeSec,
                targetSlotTag,
                curSlotDef ? curSlotDef->displayName.c_str() : curSlotId.c_str());
        }

        DrawWeaponStatComparisonBlock(*pDef, eff, true, false, false);

        // Explicit Primary CTA + Gunsmith Shortcut
        const float ctaGap = 8.0f;
        const float gunsmithW = std::min(ScaledUiPx(165.0f), inspW * 0.42f);
        const float primaryW = std::max(100.0f, inspW - gunsmithW - ctaGap);
        if (!owned) {
            if (!canUnlock) ImGui::BeginDisabled();
            ImGui::PushStyleColor(ImGuiCol_Button, canUnlock ? kAmber : ImVec4(0.16f, 0.12f, 0.12f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, kAmberHot);
            ImGui::PushStyleColor(ImGuiCol_Text, canUnlock ? ImVec4(0.05f, 0.06f, 0.08f, 1.0f) : kZincMuted);
            char unlockLbl[64];
            if (canUnlock) {
                std::snprintf(unlockLbl, sizeof(unlockLbl), "UNLOCK FOR %s · $%u", targetSlotTag, pDef->buyCost);
            } else {
                const uint32_t need = pDef->buyCost - std::min(pDef->buyCost, ctx.profile.careerCredits);
                std::snprintf(unlockLbl, sizeof(unlockLbl), "NEED $%u MORE CR", need);
            }
            if (ImGui::Button(unlockLbl, ImVec2(primaryW, ScaledBtnH(28.0f)))) {
                if (gameplay::progression::LocalProfileStore::TryPurchaseWeaponUnlock(ctx.profile, pDef->id, pDef->buyCost)) {
                    ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.78f);
                    EquipWeaponInSession(ctx, *pDef, rt);
                    ctx.storeFeedback = std::string("Unlocked & Equipped to ") + targetSlotTag;
                }
            }
            ImGui::PopStyleColor(3);
            if (!canUnlock) ImGui::EndDisabled();
        } else {
            const bool canDirectEquip = !isEquipped;
            if (!canDirectEquip) ImGui::BeginDisabled();
            ImGui::PushStyleColor(ImGuiCol_Button, isEquipped ? ImVec4(0.09f, 0.18f, 0.14f, 1.0f) : kMint);
            ImGui::PushStyleColor(ImGuiCol_Text, isEquipped ? kMint : ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
            char eqLbl[64];
            std::snprintf(eqLbl, sizeof(eqLbl), isEquipped ? "ACTIVE IN %s" : "EQUIP TO %s", targetSlotTag);
            if (ImGui::Button(eqLbl, ImVec2(primaryW, ScaledBtnH(28.0f)))) {
                ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.68f);
                EquipWeaponInSession(ctx, *pDef, rt);
            }
            ImGui::PopStyleColor(2);
            if (!canDirectEquip) ImGui::EndDisabled();
        }

        ImGui::SameLine(0.0f, ctaGap);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.12f, 0.15f, 0.21f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, kAmber);
        if (ImGui::Button("GUNSMITH ->", ImVec2(gunsmithW, ScaledBtnH(28.0f)))) {
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
            ctx.storeTab = StoreTab::Gunsmith;
        }
        ImGui::PopStyleColor(2);

        if (rt.isFiringRange && loc.valid && loc.weaponId != pDef->id) {
            if (ImGui::Button("TEST IN FIRING RANGE ($0)", ImVec2(-1.0f, ScaledBtnH(26.0f)))) {
                if (ctx.localMatch.TryBuyWeapon(pDef->id)) {
                    ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.72f);
                    ctx.storeFeedback = "Range Testing " + pDef->displayName;
                }
            }
        }

        DrawWeaponMasterySummary(ctx, pDef->id, true);
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

void RenderGunsmithTab(const SessionUiContext& ctx, const ResponsiveLayout& rl, const ArmoryRuntimeFlags& rt, bool stackStore) {
    static int s_gunsmithSubTab = 0; // 0 = Modular Attachments, 1 = Camos & Finishes
    const float availW = ImGui::GetContentRegionAvail().x;
    const float leftW = stackStore ? availW : (availW * 0.48f);
    const float s = (ImGui::GetStyle().FontScaleMain > 1.30f) ? (ImGui::GetStyle().FontScaleMain * 0.90f) : 1.0f;

    // Track hovered attachment / camo cleanly across the right column
    gameplay::weapons::EquippedAttachments previewAtt = ctx.matchSettings.attachments;
    const gameplay::weapons::AttachmentDefinition* hoveredAttDef = nullptr;

    // Pre-build right panel inside an ordered layout: actually draw right column second?
    // Wait: ImGui draws left-to-right, so if we want hovered attachments from the right column
    // to update the stat bars on the left immediately on the SAME frame, we can store 1-frame
    // state or keep static hovered id from previous frame (1 frame = <16ms, imperceptible!) AND update
    // ctx.armoryPreview for RenderPreviewScene (which runs AFTER RenderStoreMenu)!
    static std::string s_lastHoveredAttId;
    if (!s_lastHoveredAttId.empty()) {
        if (const auto* hovAtt = ctx.attachmentDb.Find(s_lastHoveredAttId)) {
            hoveredAttDef = hovAtt;
            switch (hovAtt->slot) {
            case gameplay::weapons::AttachmentSlot::Optic: previewAtt.opticId = hovAtt->id; break;
            case gameplay::weapons::AttachmentSlot::Barrel: previewAtt.barrelId = hovAtt->id; break;
            case gameplay::weapons::AttachmentSlot::Magazine: previewAtt.magazineId = hovAtt->id; break;
            case gameplay::weapons::AttachmentSlot::Grip: previewAtt.gripId = hovAtt->id; break;
            case gameplay::weapons::AttachmentSlot::Laser: previewAtt.laserId = hovAtt->id; break;
            case gameplay::weapons::AttachmentSlot::Ammo: previewAtt.ammoId = hovAtt->id; break;
            }
        }
    }
    s_lastHoveredAttId.clear();

    const std::string gunId = ctx.previewWeaponId.empty() ? ctx.matchSettings.startingWeaponId : ctx.previewWeaponId;
    const auto* baseDef = ctx.weaponDb.Find(gunId);

    ImGui::BeginChild("##GunsmithPreviewCol", ImVec2(leftW, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0,
        stackStore ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
    HandleTouchDragScroll(rl.isTouchMode);

    DrawPreviewToolbar(ctx, true);

    const float viewW = ImGui::GetContentRegionAvail().x;
    const float reservedStatsH = ImGui::GetTextLineHeightWithSpacing() * 9.5f + 42.0f;
    const float viewH = ComputeShowcaseViewportHeight(viewW, ImGui::GetContentRegionAvail().y, reservedStatsH, stackStore, 540.0f);
    DrawWeaponShowcaseViewport(ctx, viewW, viewH);

    if (baseDef) {
        const auto eff = ctx.attachmentDb.ApplyToWeapon(*baseDef, previewAtt);
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(kAmber, "%s", eff.displayName.c_str());
        if (SubFont()) ImGui::PopFont();

        const float resetStockW = ScaledUiPx(98.0f);
        const float changeGunW = ScaledUiPx(96.0f);
        const float gunBtnsW = resetStockW + changeGunW + 6.0f;
        if (viewW > 360.0f) {
            ImGui::SameLine();
            const float avail = ImGui::GetContentRegionAvail().x;
            if (avail > gunBtnsW + 6.0f) {
                ImGui::SetCursorPosX(ImGui::GetCursorPosX() + avail - gunBtnsW);
            }
        }
        if (DrawTabButton("SWITCH GUN", false, changeGunW, 22.0f)) {
            ctx.storeTab = StoreTab::Weapons;
        }
        ImGui::SameLine(0.0f, 6.0f);
        if (DrawTabButton("STOCK RESET", false, resetStockW, 22.0f)) {
            ctx.matchSettings.attachments = gameplay::weapons::EquippedAttachments{};
            ctx.profile.equippedOpticId = ctx.matchSettings.attachments.opticId;
            ctx.profile.equippedBarrelId = ctx.matchSettings.attachments.barrelId;
            ctx.profile.equippedMagazineId = ctx.matchSettings.attachments.magazineId;
            ctx.profile.equippedGripId = ctx.matchSettings.attachments.gripId;
            ctx.profile.equippedLaserId = ctx.matchSettings.attachments.laserId;
            ctx.profile.equippedAmmoId = ctx.matchSettings.attachments.ammoId;
            gameplay::progression::LocalProfileStore::Save(ctx.profile);
            if (!ctx.isOnline) ctx.localMatch.SetLocalAttachments(ctx.matchSettings.attachments);
            else ctx.remoteMatch.SendSetAttachments(ctx.matchSettings.attachments);
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
            ctx.storeFeedback = "Reset weapon attachments to stock";
        }

        if (hoveredAttDef) {
            ImGui::TextColored(kMint, "PREVIEW: %s  ·  ADS %.0f deg  ·  AP %.0f%%",
                hoveredAttDef->displayName.c_str(), eff.adsFovDeg, eff.armorPenetration * 100.0f);
        } else {
            ImGui::TextDisabled("%u/6 Mods  ·  %s  ·  ADS %.0f deg  ·  AP %.0f%%",
                CountActiveMods(ctx.matchSettings.attachments),
                eff.silenced ? "Suppressed" : AmmoKindLabel(eff.ammoKind),
                eff.adsFovDeg,
                eff.armorPenetration * 100.0f);
        }
        DrawWeaponStatComparisonBlock(*baseDef, eff, true, true, false);
        DrawWeaponMasterySummary(ctx, gunId);
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();

    if (!stackStore) ImGui::SameLine(0.0f, 12.0f);
    else ImGui::Spacing();

    ImGui::BeginChild("##GunsmithModsCol", ImVec2(stackStore ? availW : 0.0f, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0);
    HandleTouchDragScroll(rl.isTouchMode);

    const float rW = ImGui::GetContentRegionAvail().x;
    // Sub-tabs so Attachments and Camos each have full breathing room at 720p and never clip
    char attTabLbl[48];
    std::snprintf(attTabLbl, sizeof(attTabLbl), "ATTACHMENTS (%u/6)", CountActiveMods(ctx.matchSettings.attachments));
    const float subW = (rW - 8.0f) * 0.5f;
    if (DrawTabButton(attTabLbl, s_gunsmithSubTab == 0, subW, 28.0f)) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
        s_gunsmithSubTab = 0;
    }
    ImGui::SameLine(0.0f, 8.0f);
    if (DrawTabButton("FINISHES & CAMOS (9)", s_gunsmithSubTab == 1, subW, 28.0f)) {
        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
        s_gunsmithSubTab = 1;
    }
    ImGui::Spacing();

    if (s_gunsmithSubTab == 0) {
        // Live attachment trait summary banner
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.10f, 0.13f, 0.96f));
        ImGui::BeginChild("##AttTraitStrip", ImVec2(rW, 0.0f),
            ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        if (hoveredAttDef) {
            const bool hovOwned = gameplay::progression::LocalProfileStore::IsAttachmentUnlocked(ctx.profile, hoveredAttDef->id);
            ImGui::TextColored(kAmber, "%s", hoveredAttDef->displayName.c_str());
            ImGui::SameLine();
            if (hovOwned) {
                ImGui::TextColored(kMint, "[OWNED]");
            } else {
                ImGui::TextColored(kSky, "[$%u CR TO UNLOCK]", hoveredAttDef->buyCost);
            }
            ImGui::TextColored(kZincMuted, "%s", DescribeAttachmentEffects(*hoveredAttDef).c_str());
        } else {
            ImGui::TextColored(kAmber, "MODULAR RAIL BENCH");
            ImGui::TextDisabled("Hover any attachment to preview live 3D geometry & stat deltas.");
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Spacing();

        const int attCols = (rW >= 540.0f) ? 3 : ((rW >= 320.0f) ? 2 : 1);
        const float cellGap = 6.0f;
        const float btnW = (rW - cellGap * static_cast<float>(attCols - 1) - 12.0f) / static_cast<float>(attCols);

        auto drawSlotGroup = [&](const char* title, gameplay::weapons::AttachmentSlot slot, std::string& dst, std::string& prof) {
            const auto* curAtt = ctx.attachmentDb.Find(dst);
            ImGui::TextColored(kMint, "%s", title);
            if (curAtt) {
                ImGui::SameLine();
                ImGui::TextDisabled("· %s", curAtt->displayName.c_str());
            }
            const auto list = ctx.attachmentDb.BySlot(slot);
            for (size_t i = 0; i < list.size(); ++i) {
                const auto* item = list[i];
                const bool owned = gameplay::progression::LocalProfileStore::IsAttachmentUnlocked(ctx.profile, item->id);
                const bool canBuyAtt = !owned && (ctx.profile.careerCredits >= item->buyCost);
                const bool sel = (item->id == dst);
                ImGui::PushID(item->id.c_str());
                if (!owned && !canBuyAtt) ImGui::BeginDisabled();
                ImGui::PushStyleColor(ImGuiCol_Button,
                    sel ? kAmber : (owned ? ImVec4(0.11f, 0.14f, 0.18f, 1.0f) : ImVec4(0.16f, 0.13f, 0.09f, 1.0f)));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered,
                    sel ? kAmberHot : ImVec4(0.18f, 0.22f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_Text,
                    sel ? ImVec4(0.05f, 0.06f, 0.08f, 1.0f) : (owned ? kZincText : kAmber));

                const std::string sn = ShortAttachmentName(item->id, item->displayName);
                char lbl[56];
                if (owned) std::snprintf(lbl, sizeof(lbl), "%s", sn.c_str());
                else std::snprintf(lbl, sizeof(lbl), "$%u  %s", item->buyCost, sn.c_str());

                if (ImGui::Button(lbl, ImVec2(btnW, ScaledBtnH(28.0f)))) {
                    bool ok = owned;
                    if (!owned) {
                        ok = gameplay::progression::LocalProfileStore::TryPurchaseAttachmentUnlock(ctx.profile, item->id, item->buyCost);
                        if (ok) {
                            ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.72f);
                            ctx.storeFeedback = "Unlocked " + item->displayName;
                        }
                    } else {
                        ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
                        ctx.storeFeedback = "Equipped " + item->displayName;
                    }
                    if (ok) {
                        dst = item->id;
                        prof = item->id;
                        gameplay::progression::LocalProfileStore::Save(ctx.profile);
                        if (!ctx.isOnline) ctx.localMatch.SetLocalAttachments(ctx.matchSettings.attachments);
                        else ctx.remoteMatch.SendSetAttachments(ctx.matchSettings.attachments);
                    }
                }
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
                    s_lastHoveredAttId = item->id;
                    ctx.armoryPreview.hasHoveredAttachments = true;
                    ctx.armoryPreview.hoveredAttachments = ctx.matchSettings.attachments;
                    switch (slot) {
                    case gameplay::weapons::AttachmentSlot::Optic: ctx.armoryPreview.hoveredAttachments.opticId = item->id; break;
                    case gameplay::weapons::AttachmentSlot::Barrel: ctx.armoryPreview.hoveredAttachments.barrelId = item->id; break;
                    case gameplay::weapons::AttachmentSlot::Magazine: ctx.armoryPreview.hoveredAttachments.magazineId = item->id; break;
                    case gameplay::weapons::AttachmentSlot::Grip: ctx.armoryPreview.hoveredAttachments.gripId = item->id; break;
                    case gameplay::weapons::AttachmentSlot::Laser: ctx.armoryPreview.hoveredAttachments.laserId = item->id; break;
                    case gameplay::weapons::AttachmentSlot::Ammo: ctx.armoryPreview.hoveredAttachments.ammoId = item->id; break;
                    }
                }
                ImGui::PopStyleColor(3);
                if (!owned && !canBuyAtt) ImGui::EndDisabled();
                ImGui::PopID();
                if ((static_cast<int>(i) % attCols) != (attCols - 1) && (i + 1) < list.size()) {
                    ImGui::SameLine(0.0f, cellGap);
                }
            }
            ImGui::Spacing();
        };

        drawSlotGroup("OPTIC / SCOPE", gameplay::weapons::AttachmentSlot::Optic, ctx.matchSettings.attachments.opticId, ctx.profile.equippedOpticId);
        drawSlotGroup("MUZZLE DEVICE", gameplay::weapons::AttachmentSlot::Barrel, ctx.matchSettings.attachments.barrelId, ctx.profile.equippedBarrelId);
        drawSlotGroup("MAGAZINE SYSTEM", gameplay::weapons::AttachmentSlot::Magazine, ctx.matchSettings.attachments.magazineId, ctx.profile.equippedMagazineId);
        drawSlotGroup("UNDERBARREL RAIL", gameplay::weapons::AttachmentSlot::Grip, ctx.matchSettings.attachments.gripId, ctx.profile.equippedGripId);
        drawSlotGroup("LASER / TAC RAIL", gameplay::weapons::AttachmentSlot::Laser, ctx.matchSettings.attachments.laserId, ctx.profile.equippedLaserId);
        drawSlotGroup("AMMUNITION TYPE", gameplay::weapons::AttachmentSlot::Ammo, ctx.matchSettings.attachments.ammoId, ctx.profile.equippedAmmoId);
        (void)rt;
    } else {
        ImGui::TextColored(kAmber, "TEXTURED WEAPON FINISHES & MASTERY CAMOS");
        ImGui::TextDisabled("Career Eliminations: %u  ·  Hover any finish to preview on 3D model.", ctx.profile.totalKills);
        ImGui::Spacing();

        const auto& camos = gameplay::progression::WeaponCamoCatalog();
        const int camoCols = (rW >= 520.0f) ? 3 : ((rW >= 320.0f) ? 2 : 1);
        const float camoGap = 8.0f;
        const float camoW = (rW - camoGap * static_cast<float>(camoCols - 1) - 10.0f) / static_cast<float>(camoCols);
        const float camoH = std::max(ScaledBtnH(66.0f), 68.0f * s);
        for (size_t c = 0; c < camos.size(); ++c) {
            const auto& cm = camos[c];
            const bool unlocked = ctx.profile.totalKills >= cm.unlockKillsRequired;
            const bool sel = (ctx.profile.equippedCamoId == cm.id);
            const auto tint = gameplay::progression::ResolveWeaponCamoTint(cm.id);
            const ImVec2 cPos = ImGui::GetCursorScreenPos();
            ImGui::PushID(cm.id);
            if (!unlocked) ImGui::BeginDisabled();
            if (ImGui::InvisibleButton("##camoTile", ImVec2(camoW, camoH))) {
                ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
                ctx.profile.equippedCamoId = cm.id;
                gameplay::progression::LocalProfileStore::Save(ctx.profile);
                ctx.storeFeedback = std::string("Equipped Camo: ") + cm.name;
            }
            const bool hov = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
            if (hov) {
                ctx.armoryPreview.hoveredCamoId = cm.id;
            }
            if (!unlocked) ImGui::EndDisabled();

            ImDrawList* dl = ImGui::GetWindowDrawList();
            const ImVec2 cMax(cPos.x + camoW, cPos.y + camoH);
            dl->AddRectFilled(cPos, cMax,
                sel ? IM_COL32(42, 34, 18, 255) : (hov ? IM_COL32(28, 32, 42, 255) : IM_COL32(18, 20, 26, 248)));
            dl->AddRect(cPos, cMax,
                sel ? kU32Amber : (hov ? IM_COL32(255, 255, 255, 95) : IM_COL32(255, 255, 255, unlocked ? 45 : 18)),
                0.0f, 0, sel ? 2.0f : 1.0f);

            const float swSize = camoH - 14.0f * s;
            const ImVec2 swMin(cPos.x + 7.0f * s, cPos.y + 7.0f * s);
            const ImVec2 swMax(swMin.x + swSize, swMin.y + swSize);
            const ImU32 swCol = ImGui::GetColorU32(ImVec4(tint.r, tint.g, tint.b, unlocked ? 1.0f : 0.40f));
            bgfx::TextureHandle swatchTex = BGFX_INVALID_HANDLE;
            if (ctx.renderer && cm.texturePath && cm.texturePath[0] != '\0') {
                swatchTex = ctx.renderer->LoadCachedTexture(cm.texturePath, false);
            }
            if (bgfx::isValid(swatchTex)) {
                dl->AddImage(ImTextureRef(static_cast<ImTextureID>(swatchTex.idx + 1u)),
                    swMin, swMax, ImVec2(0.0f, 0.0f), ImVec2(1.0f, 1.0f), swCol);
            } else {
                dl->AddRectFilled(swMin, swMax, swCol);
            }
            dl->AddRect(swMin, swMax, IM_COL32(255, 255, 255, 45));

            ImFont* uiFont = ImGui::GetIO().Fonts->Fonts.Size > 0 ? ImGui::GetIO().Fonts->Fonts[0] : nullptr;
            const float textX = swMax.x + 9.0f * s;
            dl->PushClipRect(ImVec2(textX, cPos.y + 4.0f), ImVec2(cMax.x - 6.0f, cMax.y - 4.0f), true);
            if (uiFont) {
                dl->AddText(uiFont, 16.5f * s, ImVec2(textX, cPos.y + 9.0f * s),
                    unlocked ? kU32IceWhite : IM_COL32(168, 176, 190, 220), cm.name);
            } else {
                dl->AddText(ImVec2(textX, cPos.y + 9.0f * s),
                    unlocked ? kU32IceWhite : IM_COL32(168, 176, 190, 220), cm.name);
            }
            char mSub[40];
            if (unlocked) std::snprintf(mSub, sizeof(mSub), sel ? "EQUIPPED" : "UNLOCKED");
            else std::snprintf(mSub, sizeof(mSub), "KILLS: %u / %u", ctx.profile.totalKills, cm.unlockKillsRequired);
            if (uiFont) {
                dl->AddText(uiFont, 14.0f * s, ImVec2(textX, cPos.y + 30.0f * s),
                    sel ? kU32Amber : (unlocked ? kU32Mint : kU32MutedGray), mSub);
            } else {
                dl->AddText(ImVec2(textX, cPos.y + 30.0f * s),
                    sel ? kU32Amber : (unlocked ? kU32Mint : kU32MutedGray), mSub);
            }
            if (!unlocked && cm.unlockKillsRequired > 0) {
                const float ratio = std::clamp(
                    static_cast<float>(ctx.profile.totalKills) / static_cast<float>(cm.unlockKillsRequired),
                    0.0f, 1.0f);
                const ImVec2 pbMin(textX, cMax.y - 11.0f * s);
                const ImVec2 pbMax(cMax.x - 8.0f * s, cMax.y - 7.0f * s);
                dl->AddRectFilled(pbMin, pbMax, IM_COL32(255, 255, 255, 22));
                if (ratio > 0.01f) {
                    dl->AddRectFilled(pbMin, ImVec2(pbMin.x + (pbMax.x - pbMin.x) * ratio, pbMax.y), kU32Amber);
                }
            }
            dl->PopClipRect();
            ImGui::PopID();
            if ((static_cast<int>(c) % camoCols) != (camoCols - 1) && (c + 1) < camos.size()) {
                ImGui::SameLine(0.0f, camoGap);
            }
        }
    }
    ImGui::EndChild();
}

void RenderThrowablesTab(const SessionUiContext& ctx, const ResponsiveLayout& rl, const ArmoryRuntimeFlags& rt, bool stackStore) {
    const auto& loc = ctx.worldView.local;
    const auto& throwables = ctx.throwableDb.All();
    const float availW = ImGui::GetContentRegionAvail().x;
    const float listW = stackStore ? availW : ((availW - 12.0f) * 0.59f);
    const int thCols = (listW < 420.0f) ? 1 : 2;

    static constexpr const char* kSlotKeys[6] = {"[4]", "[5]", "[6]", "[7]", "[8]", "[-]"};

    ImGui::BeginChild("##ThrowablesGridCol", ImVec2(listW, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0);
    HandleTouchDragScroll(rl.isTouchMode);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 7.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
    if (ImGui::BeginTable("##ThrowGrid", thCols, ImGuiTableFlags_SizingStretchSame)) {
        for (size_t i = 0; i < throwables.size(); ++i) {
            if ((i % static_cast<size_t>(thCols)) == 0) ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(static_cast<int>(i % static_cast<size_t>(thCols)));
            const auto& th = throwables[i];
            const uint32_t carry = (rt.hasLocalActor && th.kind < loc.throwableCounts.size()) ? loc.throwableCounts[th.kind] : 0;
            const bool full = (carry >= th.maxCarry);
            const uint32_t thCost = rt.isFiringRange ? 0u : th.buyCost;
            const bool canAfford = rt.canMatchBuy && !full && rt.hasLocalActor && (rt.matchCredits >= static_cast<int32_t>(thCost));
            const bool isSelected = (ctx.previewItemId == th.id);
            const bool isEquippedSlot = rt.hasLocalActor && (loc.selectedThrowable == th.kind);
            const ImVec4 accCol(th.accentColor.r, th.accentColor.g, th.accentColor.b, 1.0f);
            const float colW = ImGui::GetContentRegionAvail().x;

            ImGui::PushStyleColor(ImGuiCol_ChildBg, isSelected ? ImVec4(0.11f, 0.13f, 0.17f, 0.98f) : ImVec4(0.07f, 0.08f, 0.10f, 0.94f));
            ImGui::PushStyleColor(ImGuiCol_Border, isSelected ? accCol : ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
            ImGui::BeginChild(th.id.c_str(), ImVec2(colW, 0.0f),
                ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

            if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
            ImGui::TextColored(accCol, "%s", th.name.c_str());
            if (SubFont()) ImGui::PopFont();
            ImGui::SameLine();
            ImGui::TextDisabled("%s", (th.kind < 6) ? kSlotKeys[th.kind] : "");
            if (isEquippedSlot) {
                ImGui::SameLine();
                DrawBadgePill("ACTIVE", ImVec4(0.06f, 0.16f, 0.12f, 1.0f), kMint);
            }
            const float priceW = ScaledUiPx(54.0f);
            if (colW > 220.0f) {
                ImGui::SameLine(std::max(130.0f, colW - priceW));
                ImGui::TextColored(kAmber, "$%u", thCost);
            }

            ImGui::TextWrapped("%s", th.description.c_str());
            ImGui::TextDisabled("CARRY %u/%u  ·  RAD %.0fm  ·  %s",
                carry, th.maxCarry, th.radiusMeters,
                th.explodeOnImpact ? "IMPACT" : "FUSE");

            const float btnGap = 6.0f;
            const float inspBtnW = ScaledUiPx(74.0f);
            const float buyBtnW = std::max(90.0f, ImGui::GetContentRegionAvail().x - inspBtnW - btnGap);
            if (ImGui::Button("INSPECT", ImVec2(inspBtnW, ScaledBtnH(25.0f)))) {
                ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
                ctx.previewItemId = th.id;
            }
            ImGui::SameLine(0.0f, btnGap);
            if (!canAfford) ImGui::BeginDisabled();
            ImGui::PushStyleColor(ImGuiCol_Button, canAfford ? ImVec4(0.14f, 0.34f, 0.27f, 1.0f) : ImVec4(0.12f, 0.13f, 0.16f, 1.0f));
            char btnLbl[64];
            if (!rt.hasLocalActor) std::snprintf(btnLbl, sizeof(btnLbl), "IN-MATCH ($%u)", thCost);
            else if (full) std::snprintf(btnLbl, sizeof(btnLbl), "FULL (%u/%u)", carry, th.maxCarry);
            else std::snprintf(btnLbl, sizeof(btnLbl), "BUY +1  ·  $%u", thCost);
            if (ImGui::Button(btnLbl, ImVec2(buyBtnW, ScaledBtnH(25.0f)))) {
                ctx.previewItemId = th.id;
                const auto tKind = static_cast<gameplay::game_modes::ThrowableKind>(th.kind);
                const bool okBuy = ctx.isOnline
                    ? ctx.remoteMatch.SendBuyThrowable(tKind)
                    : ctx.localMatch.TryBuyThrowable(tKind);
                if (okBuy) {
                    ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.72f);
                    ctx.storeFeedback = "Bought +1 " + th.name;
                }
            }
            ImGui::PopStyleColor();
            if (!canAfford) ImGui::EndDisabled();

            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                ctx.previewItemId = th.id;
            }
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar(2);
    ImGui::EndChild();

    if (!stackStore) ImGui::SameLine(0.0f, 12.0f);
    else ImGui::Spacing();

    ImGui::BeginChild("##ThrowablePreviewCol", ImVec2(stackStore ? availW : 0.0f, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0,
        stackStore ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
    HandleTouchDragScroll(rl.isTouchMode);

    DrawPreviewToolbar(ctx, false);
    const float thViewW = ImGui::GetContentRegionAvail().x;
    const float thLineH = ImGui::GetTextLineHeightWithSpacing();
    const float thViewH = ComputeShowcaseViewportHeight(thViewW, ImGui::GetContentRegionAvail().y, thLineH * 8.2f + 42.0f, stackStore, 520.0f);
    DrawWeaponShowcaseViewport(ctx, thViewW, thViewH);

    const gameplay::weapons::ThrowableDefinition* prevTh = nullptr;
    for (const auto& t : throwables) {
        if (t.id == ctx.previewItemId) { prevTh = &t; break; }
    }
    if (!prevTh && !throwables.empty()) prevTh = &throwables.front();
    if (prevTh) {
        const ImVec4 accCol(prevTh->accentColor.r, prevTh->accentColor.g, prevTh->accentColor.b, 1.0f);
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(accCol, "%s", prevTh->name.c_str());
        if (SubFont()) ImGui::PopFont();
        ImGui::SameLine();
        DrawBadgePill(prevTh->explodeOnImpact ? "IMPACT" : "TIMED FUSE",
            ImVec4(0.11f, 0.13f, 0.17f, 1.0f), kAmber);
        ImGui::TextDisabled("Controls: [G] Throw  ·  [T] Cycle  ·  %s Quick Select",
            (prevTh->kind < 6) ? kSlotKeys[prevTh->kind] : "[4-8]");
        ImGui::TextWrapped("%s", prevTh->description.c_str());

        const float radMax = (prevTh->effectType == gameplay::weapons::ThrowableEffectType::Decoy) ? 36.0f : 12.0f;
        DrawEditorialStatBar("RADIUS", prevTh->radiusMeters, radMax, "%.1f m", kCoral);
        if (prevTh->damage > 0.5f) {
            DrawEditorialStatBar("DAMAGE", prevTh->damage, 130.0f, "%.0f", kAmber);
        } else {
            DrawEditorialStatBar("DURATION", prevTh->durationSec, 12.0f, "%.1f s", kAmber);
        }
        DrawEditorialStatBar("FUSE", prevTh->fuseSec, 2.5f, prevTh->explodeOnImpact ? "%.2f s (IMP)" : "%.2f s", kSky);
        DrawEditorialStatBar("MAX CARRY", static_cast<float>(prevTh->maxCarry), 5.0f, "%.0f", kMint);
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

void RenderOperatorsTab(const SessionUiContext& ctx, const ResponsiveLayout& rl, bool stackStore) {
    const float availW = ImGui::GetContentRegionAvail().x;
    const float leftW = stackStore ? availW : (availW * 0.50f);
    const int opCols = (leftW < 420.0f) ? 1 : 2;
    const auto& ops = ctx.operatorDb.All();

    ImGui::BeginChild("##OperatorsGridCol", ImVec2(leftW, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0);
    HandleTouchDragScroll(rl.isTouchMode);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 7.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
    if (ImGui::BeginTable("##OpsGrid", opCols, ImGuiTableFlags_SizingStretchSame)) {
        for (size_t i = 0; i < ops.size(); ++i) {
            if ((i % static_cast<size_t>(opCols)) == 0) ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(static_cast<int>(i % static_cast<size_t>(opCols)));
            const auto& op = ops[i];
            const bool owned = gameplay::progression::LocalProfileStore::IsOperatorUnlocked(ctx.profile, op.id);
            const bool equipped = (ctx.profile.equippedOperatorId == op.id);
            const bool inspecting = (ctx.previewOperatorId == op.id);
            const bool canAfford = !owned && (ctx.profile.careerCredits >= op.price);
            const ImVec4 badge(op.badgeColor.r, op.badgeColor.g, op.badgeColor.b, 1.0f);
            const float cellW = ImGui::GetContentRegionAvail().x;

            ImGui::PushStyleColor(ImGuiCol_ChildBg,
                equipped ? ImVec4(0.13f, 0.11f, 0.06f, 0.96f)
                         : (inspecting ? ImVec4(0.10f, 0.12f, 0.17f, 0.98f) : ImVec4(0.07f, 0.08f, 0.10f, 0.94f)));
            ImGui::PushStyleColor(ImGuiCol_Border,
                equipped ? kAmber : (inspecting ? badge : ImVec4(1.0f, 1.0f, 1.0f, 0.12f)));
            ImGui::BeginChild(op.id.c_str(), ImVec2(cellW, 0.0f),
                ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);

            if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
            ImGui::TextColored(badge, "%s", op.name.c_str());
            if (SubFont()) ImGui::PopFont();
            ImGui::SameLine();
            ImGui::TextDisabled("· %s", op.role.c_str());

            ImGui::Text("HP %.0f  |  AP %.0f  |  SPD %.0f%%",
                op.maxHealth, op.maxArmor, op.speedMult * 100.0f);
            ImGui::TextColored(kAmber, "[K] %s (%.0fs)", op.abilityName.c_str(), op.abilityCooldownSec);
            if (!op.passiveDescription.empty()) {
                ImGui::PushStyleColor(ImGuiCol_Text, kZincMuted);
                ImGui::TextWrapped("%s", op.passiveDescription.c_str());
                ImGui::PopStyleColor();
            }

            const float gap = 6.0f;
            const float inspW = ScaledUiPx(74.0f);
            const float actW = std::max(90.0f, ImGui::GetContentRegionAvail().x - inspW - gap);
            if (ImGui::Button("INSPECT", ImVec2(inspW, ScaledBtnH(28.0f)))) {
                ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.50f);
                ctx.previewOperatorId = op.id;
            }
            ImGui::SameLine(0.0f, gap);

            if (!owned && !canAfford) ImGui::BeginDisabled();
            ImGui::PushStyleColor(ImGuiCol_Button,
                equipped ? kMint : (owned ? ImVec4(0.18f, 0.21f, 0.27f, 1.0f) : kAmber));
            ImGui::PushStyleColor(ImGuiCol_Text,
                (equipped || !owned) ? ImVec4(0.05f, 0.06f, 0.08f, 1.0f) : kZincText);
            char opBtn[48];
            if (equipped) std::snprintf(opBtn, sizeof(opBtn), "EQUIPPED");
            else if (owned) std::snprintf(opBtn, sizeof(opBtn), "EQUIP");
            else std::snprintf(opBtn, sizeof(opBtn), "UNLOCK $%u", op.price);
            if (ImGui::Button(opBtn, ImVec2(actW, ScaledBtnH(28.0f)))) {
                ctx.previewOperatorId = op.id;
                bool ok = owned;
                if (!owned) {
                    ok = gameplay::progression::LocalProfileStore::TryPurchaseOperatorUnlock(ctx.profile, op.id, op.price);
                    if (ok) {
                        ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.78f);
                        ctx.storeFeedback = "Unlocked Operator: " + op.name;
                    }
                } else {
                    ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.68f);
                    ctx.storeFeedback = "Equipped Operator: " + op.name;
                }
                if (ok) {
                    ApplyEquippedOperatorToMatch(ctx, op);
                    gameplay::progression::LocalProfileStore::Save(ctx.profile);
                }
            }
            ImGui::PopStyleColor(2);
            if (!owned && !canAfford) ImGui::EndDisabled();

            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                ctx.previewOperatorId = op.id;
            }
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar(2);
    ImGui::EndChild();

    if (!stackStore) ImGui::SameLine(0.0f, 12.0f);
    else ImGui::Spacing();

    ImGui::BeginChild("##OperatorPreviewCol", ImVec2(stackStore ? availW : 0.0f, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0,
        stackStore ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8.0f, 4.0f));
    HandleTouchDragScroll(rl.isTouchMode);

    DrawPreviewToolbar(ctx, false);
    const float opViewW = ImGui::GetContentRegionAvail().x;
    const float opLineH = ImGui::GetTextLineHeightWithSpacing();
    const float opViewH = ComputeShowcaseViewportHeight(opViewW, ImGui::GetContentRegionAvail().y, opLineH * 10.5f + ScaledBtnH(30.0f) + 38.0f, stackStore, 520.0f);
    DrawOperatorShowcaseViewport(ctx, opViewW, opViewH);

    const auto* prevOp = ctx.operatorDb.Find(ctx.previewOperatorId);
    if (!prevOp) prevOp = &ctx.operatorDb.DefaultOperator();
    const ImVec4 prevBadge(prevOp->badgeColor.r, prevOp->badgeColor.g, prevOp->badgeColor.b, 1.0f);
    if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
    ImGui::TextColored(prevBadge, "%s", prevOp->name.c_str());
    if (SubFont()) ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextDisabled("//  %s", prevOp->role.c_str());

    ImGui::TextWrapped("%s", prevOp->description.c_str());
    ImGui::TextColored(kAmber, "[K] %s (%.0fs CD)", prevOp->abilityName.c_str(), prevOp->abilityCooldownSec);
    if (!prevOp->passiveDescription.empty()) {
        ImGui::PushStyleColor(ImGuiCol_Text, kZincMuted);
        ImGui::TextWrapped("%s", prevOp->passiveDescription.c_str());
        ImGui::PopStyleColor();
    }
    DrawEditorialStatBar("HEALTH", prevOp->maxHealth, 90.0f, "%.0f HP", kMint);
    DrawEditorialStatBar("ARMOR", prevOp->maxArmor, 60.0f, "%.0f AP", kSky);
    DrawEditorialStatBar("MOBILITY", prevOp->speedMult * 100.0f, 125.0f, "%.0f%%", kAmber);
    DrawEditorialStatBar("RELOAD", prevOp->reloadMult * 100.0f, 130.0f, "%.0f%%", kMint);
    DrawEditorialStatBar("HEADSHOT", prevOp->headshotBonusMult * 100.0f, 130.0f, "%.0f%%", kCoral);

    const bool prevOwned = gameplay::progression::LocalProfileStore::IsOperatorUnlocked(ctx.profile, prevOp->id);
    const bool prevEquipped = (ctx.profile.equippedOperatorId == prevOp->id);
    const bool prevCanBuy = !prevOwned && (ctx.profile.careerCredits >= prevOp->price);
    if (!prevEquipped) {
        if (!prevOwned && !prevCanBuy) ImGui::BeginDisabled();
        ImGui::PushStyleColor(ImGuiCol_Button, prevOwned ? kMint : kAmber);
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.05f, 0.06f, 0.08f, 1.0f));
        char cta[64];
        if (prevOwned) std::snprintf(cta, sizeof(cta), "EQUIP %s", prevOp->name.c_str());
        else if (prevCanBuy) std::snprintf(cta, sizeof(cta), "UNLOCK %s · $%u CR", prevOp->name.c_str(), prevOp->price);
        else std::snprintf(cta, sizeof(cta), "LOCKED · NEED $%u CR", prevOp->price);
        if (ImGui::Button(cta, ImVec2(-1.0f, ScaledBtnH(28.0f)))) {
            bool ok = prevOwned;
            if (!prevOwned) {
                ok = gameplay::progression::LocalProfileStore::TryPurchaseOperatorUnlock(ctx.profile, prevOp->id, prevOp->price);
            }
            if (ok) {
                ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.74f);
                ApplyEquippedOperatorToMatch(ctx, *prevOp);
                gameplay::progression::LocalProfileStore::Save(ctx.profile);
                ctx.storeFeedback = std::string(prevOwned ? "Equipped " : "Unlocked ") + prevOp->name;
            }
        }
        ImGui::PopStyleColor(2);
        if (!prevOwned && !prevCanBuy) ImGui::EndDisabled();
    }
    ImGui::PopStyleVar();
    ImGui::EndChild();
}

void RenderGearTab(const SessionUiContext& ctx, const ResponsiveLayout& rl, const ArmoryRuntimeFlags& rt, bool stackStore) {
    static int s_gearFilter = 0; // 0=All, 1=Armor & Gear, 2=Gadgets, 3=Perks
    const auto& loc = ctx.worldView.local;
    const float availW = ImGui::GetContentRegionAvail().x;
    const float leftW = stackStore ? availW : (availW * 0.50f);
    const float s = (ImGui::GetStyle().FontScaleMain > 1.30f) ? (ImGui::GetStyle().FontScaleMain * 0.90f) : 1.0f;

    ImGui::BeginChild("##ArmorAndEquipment", ImVec2(leftW, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 7.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
    HandleTouchDragScroll(rl.isTouchMode);

    // Compact Gear Sub-Filters
    struct GearFilterDef { int id; const char* lbl; };
    static constexpr GearFilterDef kGearFilters[4] = {
        {0, "ALL"},
        {1, "ARMOR & GEAR"},
        {2, "GADGETS [O]"},
        {3, "PERKS (2)"},
    };
    const float gfStartX = ImGui::GetCursorPosX();
    float gfUsed = 0.0f;
    for (int f = 0; f < 4; ++f) {
        const float pw = std::max(64.0f * s, ImGui::CalcTextSize(kGearFilters[f].lbl).x + 20.0f * s);
        if (f > 0) {
            if (gfUsed + 6.0f + pw <= leftW - 8.0f) {
                ImGui::SameLine(0.0f, 6.0f);
                gfUsed += 6.0f;
            } else {
                ImGui::SetCursorPosX(gfStartX);
                gfUsed = 0.0f;
            }
        }
        if (DrawTabButton(kGearFilters[f].lbl, s_gearFilter == kGearFilters[f].id, pw, 24.0f)) {
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.48f);
            s_gearFilter = kGearFilters[f].id;
        }
        gfUsed += pw;
    }
    ImGui::Spacing();

    auto drawPerksSection = [&]() {
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(kAmber, "TACTICAL PERKS (ALWAYS ACTIVE IN LOADOUT)");
        if (SubFont()) ImGui::PopFont();
        const auto& perks = gameplay::progression::TacticalPerkCatalog();
        for (int slot = 0; slot < 2; ++slot) {
            std::string& eqSlot = (slot == 0) ? ctx.profile.equippedPerk1 : ctx.profile.equippedPerk2;
            const std::string& otherSlot = (slot == 0) ? ctx.profile.equippedPerk2 : ctx.profile.equippedPerk1;
            ImGui::TextColored(kSky, "PERK SLOT %d", slot + 1);
            std::vector<const gameplay::progression::TacticalPerkInfo*> slotPerks;
            for (const auto& pk : perks) {
                if (pk.slotIndex == static_cast<uint8_t>(slot + 1)) slotPerks.push_back(&pk);
            }
            const int pCols = (leftW >= 460.0f && slotPerks.size() >= 2) ? static_cast<int>(std::min<size_t>(3, slotPerks.size())) : 1;
            if (ImGui::BeginTable(slot == 0 ? "##PerkGrid1" : "##PerkGrid2", pCols, ImGuiTableFlags_SizingStretchSame)) {
                for (size_t i = 0; i < slotPerks.size(); ++i) {
                    if ((i % static_cast<size_t>(pCols)) == 0) ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(static_cast<int>(i % static_cast<size_t>(pCols)));
                    const auto& pk = *slotPerks[i];
                    const bool isEq = (eqSlot == pk.id);
                    const bool sameAsOther = (otherSlot == pk.id);
                    ImGui::PushID(pk.id);
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, isEq ? ImVec4(0.08f, 0.18f, 0.14f, 0.96f) : ImVec4(0.07f, 0.08f, 0.10f, 0.94f));
                    ImGui::PushStyleColor(ImGuiCol_Border, isEq ? kMint : ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
                    ImGui::BeginChild("##PerkCard", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f),
                        ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                    ImGui::TextColored(isEq ? kMint : kZincText, "%s", pk.name);
                    ImGui::TextWrapped("%s", pk.description);
                    if (sameAsOther) ImGui::BeginDisabled();
                    ImGui::PushStyleColor(ImGuiCol_Button, isEq ? kMint : ImVec4(0.14f, 0.16f, 0.21f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_Text, isEq ? ImVec4(0.05f, 0.06f, 0.08f, 1.0f) : kZincText);
                    if (ImGui::Button(isEq ? "ACTIVE" : "EQUIP PERK", ImVec2(-1.0f, ScaledBtnH(24.0f)))) {
                        eqSlot = pk.id;
                        const uint8_t mask = gameplay::progression::ResolveTacticalPerkMask(
                            ctx.profile.equippedPerk1, ctx.profile.equippedPerk2);
                        ctx.matchSettings.perkMask = mask;
                        gameplay::progression::LocalProfileStore::Save(ctx.profile);
                        if (!ctx.isOnline) ctx.localMatch.SetLocalPerks(mask);
                        else ctx.remoteMatch.SendSetPerks(mask);
                        ctx.audio.Play2D("audio/cc0/ui_click.wav", engine::audio::AudioBus::UI, 0.7f);
                        ctx.storeFeedback = std::string("Equipped Perk: ") + pk.name;
                    }
                    ImGui::PopStyleColor(2);
                    if (sameAsOther) ImGui::EndDisabled();
                    ImGui::EndChild();
                    ImGui::PopStyleColor(2);
                    ImGui::PopID();
                }
                ImGui::EndTable();
            }
            ImGui::Spacing();
        }
    };

    auto drawArmorAndConsumables = [&]() {
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(kAmber, "BALLISTIC ARMOR & COMBAT EQUIPMENT");
        if (SubFont()) ImGui::PopFont();
        if (!rt.hasLocalActor) {
            ImGui::TextDisabled("Deploy into a match or Firing Range to purchase field gear.");
        } else if (!rt.canMatchBuy) {
            ImGui::TextColored(kCoral, "Buy phase locked in current mode/round state.");
        } else {
            ImGui::TextDisabled("Uses Match Credits  ·  Click any card to inspect in 3D.");
        }

        struct ArmorBtn { gameplay::combat::ArmorTier tier; const char* id; const char* name; const char* desc; int32_t cost; };
        static constexpr ArmorBtn kArmors[3] = {
            {gameplay::combat::ArmorTier::LightKevlar,    "armor_light",    "Light Kevlar",    "50 AP · 45% torso",        400},
            {gameplay::combat::ArmorTier::TacticalHelmet, "armor_tactical", "Tac Helmet Rig",  "100 AP · 55% / 50% head",  850},
            {gameplay::combat::ArmorTier::HeavyJuggernaut,"armor_heavy",    "Juggernaut Exo",  "150 AP · 65% heavy",       1400},
        };
        const int aCols = (leftW >= 460.0f) ? 3 : 1;
        if (ImGui::BeginTable("##ArmorGrid", aCols, ImGuiTableFlags_SizingStretchSame)) {
            for (int i = 0; i < 3; ++i) {
                if ((i % aCols) == 0) ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(i % aCols);
                const auto& ar = kArmors[i];
                const int32_t arCost = rt.isFiringRange ? 0 : ar.cost;
                const bool ok = rt.canMatchBuy && rt.hasLocalActor && (rt.matchCredits >= arCost);
                const bool sel = (ctx.previewItemId == ar.id);
                ImGui::PushID(ar.id);
                ImGui::PushStyleColor(ImGuiCol_ChildBg, sel ? ImVec4(0.11f, 0.13f, 0.17f, 0.98f) : ImVec4(0.07f, 0.08f, 0.10f, 0.94f));
                ImGui::PushStyleColor(ImGuiCol_Border, sel ? kSky : ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
                ImGui::BeginChild("##ArmCard", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImGui::TextColored(kZincText, "%s", ar.name);
                ImGui::TextDisabled("%s", ar.desc);
                if (!ok) ImGui::BeginDisabled();
                char bLbl[32];
                std::snprintf(bLbl, sizeof(bLbl), "BUY $%d", arCost);
                if (ImGui::Button(bLbl, ImVec2(-1.0f, ScaledBtnH(26.0f)))) {
                    ctx.previewItemId = ar.id;
                    const bool bought = ctx.isOnline ? ctx.remoteMatch.SendBuyArmor(ar.tier) : ctx.localMatch.TryBuyArmor(ar.tier);
                    if (bought) {
                        ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.72f);
                        ctx.storeFeedback = std::string("Equipped ") + ar.name;
                    }
                }
                if (!ok) ImGui::EndDisabled();
                if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    ctx.previewItemId = ar.id;
                }
                ImGui::EndChild();
                ImGui::PopStyleColor(2);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }

        // Consumables / Riot Shield row
        const int32_t plateCost = rt.isFiringRange ? 0 : 150;
        const bool plateOk = rt.canMatchBuy && rt.hasLocalActor && rt.matchCredits >= plateCost && loc.spareArmorPlates < 3;
        const int32_t c4Cost = rt.isFiringRange ? 0 : 450;
        const bool c4Ok = rt.canMatchBuy && rt.hasLocalActor && rt.matchCredits >= c4Cost && loc.c4Charges < 2;
        const bool hasFullShield = rt.localSim
            ? (rt.localSim->hasBallisticShield && rt.localSim->ballisticShieldHp >= 220.0f)
            : (ctx.isOnline && ctx.remoteMatch.LocalNetState() && ctx.remoteMatch.LocalNetState()->hasBallisticShield);
        const int32_t shieldCost = rt.isFiringRange ? 0 : 550;
        const bool shOk = rt.canMatchBuy && rt.hasLocalActor && rt.matchCredits >= shieldCost && !hasFullShield;

        struct EqItem { const char* id; const char* title; std::string sub; bool enabled; int32_t cost; int kind; };
        std::vector<EqItem> eqItems;
        eqItems.push_back({"plate", "Armor Plate [X]", "Carry " + std::to_string(loc.spareArmorPlates) + "/3", plateOk, plateCost, 0});
        eqItems.push_back({"c4", "C4 Satchel [F]", "Carry " + std::to_string(loc.c4Charges) + "/2", c4Ok, c4Cost, 1});
        eqItems.push_back({"shield", "Riot Shield", hasFullShield ? "ACTIVE (240 HP)" : "Front Ballistic Guard", shOk, shieldCost, 2});

        if (ImGui::BeginTable("##EquipGrid", aCols, ImGuiTableFlags_SizingStretchSame)) {
            for (int i = 0; i < 3; ++i) {
                if ((i % aCols) == 0) ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(i % aCols);
                const auto& eq = eqItems[static_cast<size_t>(i)];
                const bool sel = (ctx.previewItemId == eq.id);
                ImGui::PushID(eq.id);
                ImGui::PushStyleColor(ImGuiCol_ChildBg, sel ? ImVec4(0.11f, 0.13f, 0.17f, 0.98f) : ImVec4(0.07f, 0.08f, 0.10f, 0.94f));
                ImGui::PushStyleColor(ImGuiCol_Border, sel ? kSky : ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
                ImGui::BeginChild("##EqCard", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImGui::TextColored(kZincText, "%s", eq.title);
                ImGui::TextDisabled("%s", eq.sub.c_str());
                if (!eq.enabled) ImGui::BeginDisabled();
                char bLbl[32];
                std::snprintf(bLbl, sizeof(bLbl), "BUY $%d", eq.cost);
                if (ImGui::Button(bLbl, ImVec2(-1.0f, ScaledBtnH(26.0f)))) {
                    ctx.previewItemId = eq.id;
                    bool bought = false;
                    if (eq.kind == 0) bought = ctx.isOnline ? ctx.remoteMatch.SendBuyArmorPlate() : ctx.localMatch.TryBuyArmorPlate();
                    else if (eq.kind == 1) bought = ctx.isOnline ? ctx.remoteMatch.SendBuyC4Satchel() : ctx.localMatch.TryBuyC4Satchel();
                    else bought = ctx.isOnline ? ctx.remoteMatch.SendBuyBallisticShield() : ctx.localMatch.TryBuyBallisticShield();
                    if (bought) {
                        ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.72f);
                        ctx.storeFeedback = std::string("Purchased ") + eq.title;
                    }
                }
                if (!eq.enabled) ImGui::EndDisabled();
                if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    ctx.previewItemId = eq.id;
                }
                ImGui::EndChild();
                ImGui::PopStyleColor(2);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
    };

    auto drawGadgetsSection = [&]() {
        if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
        ImGui::TextColored(kMint, "DEPLOYABLE FIELD GADGETS [O]");
        if (SubFont()) ImGui::PopFont();

        struct GadgetBtn {
            gameplay::game_modes::GadgetKind kind;
            const char* previewId;
            const char* name;
            const char* summary;
            int32_t cost;
        };
        static constexpr GadgetBtn kGadgets[8] = {
            {gameplay::game_modes::GadgetKind::SentryTurret,       "gadget_sentry",    "Auto Sentry Turret",  "Automated 360 target-tracking gun pod.",   650},
            {gameplay::game_modes::GadgetKind::BallisticBarricade, "gadget_barricade", "Ballistic Barricade", "Deployable ballistic cover wall.",         350},
            {gameplay::game_modes::GadgetKind::TrophyPod,          "gadget_trophy",    "Trophy APS Pod",      "Intercepts incoming grenades & rockets.",    450},
            {gameplay::game_modes::GadgetKind::ClaymoreMine,       "gadget_claymore",  "Claymore Trip Mine",  "Directional proximity explosive trap.",      350},
            {gameplay::game_modes::GadgetKind::MotionSensor,       "gadget_sensor",    "Motion Sensor Pod",   "Pings nearby moving hostiles on radar.",     300},
            {gameplay::game_modes::GadgetKind::JammerPod,          "gadget_jammer",    "EMP Jammer Pod",      "Disables enemy optics & radar in zone.",     450},
            {gameplay::game_modes::GadgetKind::TraumaStation,      "gadget_trauma",    "Trauma Heal Station", "Restores allied HP inside aura.",            500},
            {gameplay::game_modes::GadgetKind::ShockTrap,          "gadget_shocktrap", "Arc Shock Trap",      "Stuns & slows breached hostiles.",           400},
        };
        const int gCols = (leftW >= 420.0f) ? 2 : 1;
        if (ImGui::BeginTable("##GadgetGrid", gCols, ImGuiTableFlags_SizingStretchSame)) {
            for (int i = 0; i < 8; ++i) {
                if ((i % gCols) == 0) ImGui::TableNextRow();
                ImGui::TableSetColumnIndex(i % gCols);
                const auto& gd = kGadgets[i];
                const bool heldThis = (loc.heldGadget == gd.kind && loc.gadgetCharges > 0u);
                const bool sameMaxed = (loc.heldGadget == gd.kind && loc.gadgetCharges >= 2u);
                const int32_t gCost = rt.isFiringRange ? 0 : gd.cost;
                const bool gOk = rt.canMatchBuy && rt.hasLocalActor && rt.matchCredits >= gCost && !sameMaxed;
                const bool sel = (ctx.previewItemId == gd.previewId);

                ImGui::PushID(gd.previewId);
                ImGui::PushStyleColor(ImGuiCol_ChildBg, sel ? ImVec4(0.11f, 0.13f, 0.17f, 0.98f) : ImVec4(0.07f, 0.08f, 0.10f, 0.94f));
                ImGui::PushStyleColor(ImGuiCol_Border, heldThis ? kMint : (sel ? kSky : ImVec4(1.0f, 1.0f, 1.0f, 0.12f)));
                ImGui::BeginChild("##GdCard", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f),
                    ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
                ImGui::TextColored(heldThis ? kMint : kZincText, "%s", gd.name);
                if (heldThis) {
                    ImGui::SameLine();
                    char heldTxt[24];
                    std::snprintf(heldTxt, sizeof(heldTxt), "x%u/2", loc.gadgetCharges);
                    DrawBadgePill(heldTxt, ImVec4(0.06f, 0.15f, 0.11f, 1.0f), kMint);
                }
                ImGui::TextDisabled("%s", gd.summary);
                if (!gOk) ImGui::BeginDisabled();
                char bLbl[40];
                if (sameMaxed) std::snprintf(bLbl, sizeof(bLbl), "MAX HELD (2/2)");
                else std::snprintf(bLbl, sizeof(bLbl), "BUY $%d", gCost);
                if (ImGui::Button(bLbl, ImVec2(-1.0f, ScaledBtnH(25.0f)))) {
                    ctx.previewItemId = gd.previewId;
                    const bool bought = ctx.isOnline ? ctx.remoteMatch.SendBuyGadget(gd.kind) : ctx.localMatch.TryBuyGadget(gd.kind);
                    if (bought) {
                        ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.72f);
                        ctx.storeFeedback = std::string("Bought ") + gd.name;
                    }
                }
                if (!gOk) ImGui::EndDisabled();
                if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                    ctx.previewItemId = gd.previewId;
                }
                ImGui::EndChild();
                ImGui::PopStyleColor(2);
                ImGui::PopID();
            }
            ImGui::EndTable();
        }
        ImGui::Spacing();
    };

    if (s_gearFilter == 0) {
        if (!rt.hasLocalActor) {
            drawPerksSection();
            drawArmorAndConsumables();
            drawGadgetsSection();
        } else {
            drawArmorAndConsumables();
            drawGadgetsSection();
            drawPerksSection();
        }
    } else if (s_gearFilter == 1) {
        drawArmorAndConsumables();
    } else if (s_gearFilter == 2) {
        drawGadgetsSection();
    } else {
        drawPerksSection();
    }
    ImGui::PopStyleVar(2);
    ImGui::EndChild();

    if (!stackStore) ImGui::SameLine(0.0f, 12.0f);
    else ImGui::Spacing();

    ImGui::BeginChild("##KillstreaksInfo", ImVec2(stackStore ? availW : 0.0f, 0.0f),
        stackStore ? ImGuiChildFlags_AutoResizeY : 0,
        stackStore ? 0 : (ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 6.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(6.0f, 4.0f));
    HandleTouchDragScroll(rl.isTouchMode);

    DrawPreviewToolbar(ctx, false);
    const float gearViewW = ImGui::GetContentRegionAvail().x;
    const float gearLineH = ImGui::GetTextLineHeightWithSpacing();
    const float gearViewH = ComputeShowcaseViewportHeight(gearViewW, ImGui::GetContentRegionAvail().y, gearLineH * 9.0f + 42.0f, stackStore, 500.0f);
    DrawWeaponShowcaseViewport(ctx, gearViewW, gearViewH);

    const bool hasHardline = (ctx.profile.equippedPerk1 == "hardline" || ctx.profile.equippedPerk2 == "hardline");
    if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
    ImGui::TextColored(kSky, "TACTICAL SCORESTREAK SUPPORT");
    if (SubFont()) ImGui::PopFont();
    if (hasHardline) {
        ImGui::SameLine();
        DrawBadgePill("HARDLINE -1 KILL", ImVec4(0.06f, 0.15f, 0.11f, 1.0f), kMint);
    }
    ImGui::TextDisabled("Earned from consecutive eliminations. Click a card to inspect in 3D.");

    struct StreakCard { const char* key; const char* id; const char* name; int kills; const char* desc; };
    static constexpr StreakCard kStreaks[4] = {
        {"KEY 9", "uav",         "Recon UAV Drone",     3, "Sweeps all hostiles onto your team radar for 18s."},
        {"KEY ]", "recon_drone", "Patrol Recon Drone",  4, "Orbiting sensor drone spots enemies within 26m."},
        {"KEY 0", "carepackage", "Supply Care Drop",    5, "Drops tactical resupply ordnance & overdrive boost."},
        {"KEY H", "airstrike",   "Precision Airstrike", 7, "Calls in a devastating cluster strike on target."},
    };
    const int stCols = (gearViewW >= 360.0f) ? 2 : 1;
    if (ImGui::BeginTable("##StreakGrid", stCols, ImGuiTableFlags_SizingStretchSame)) {
        for (int i = 0; i < 4; ++i) {
            if ((i % stCols) == 0) ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(i % stCols);
            const auto& st = kStreaks[i];
            const int reqKills = std::max(1, st.kills - (hasHardline ? 1 : 0));
            const bool sel = (ctx.previewItemId == st.id);
            ImGui::PushID(st.id);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, sel ? ImVec4(0.11f, 0.13f, 0.18f, 0.98f) : ImVec4(0.07f, 0.08f, 0.10f, 0.94f));
            ImGui::PushStyleColor(ImGuiCol_Border, sel ? kAmber : ImVec4(1.0f, 1.0f, 1.0f, 0.12f));
            ImGui::BeginChild("##StCard", ImVec2(ImGui::GetContentRegionAvail().x, 0.0f),
                ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            ImGui::TextColored(kAmber, "%s", st.name);
            ImGui::TextColored(kSky, "%s  ·  %d KILLS", st.key, reqKills);
            ImGui::TextWrapped("%s", st.desc);
            if (ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows) && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                ctx.previewItemId = st.id;
            }
            ImGui::EndChild();
            ImGui::PopStyleColor(2);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
    ImGui::PopStyleVar(2);
    ImGui::EndChild();
}

} // namespace

void RenderStoreMenu(const SessionUiContext& ctx) {
    const bool inMatch = (ctx.returnScreen == UiScreen::InGame || ctx.returnScreen == UiScreen::PauseMenu);
    const bool isFiringRange = inMatch && !ctx.isOnline && ctx.localMatch.IsFiringRange();
    const auto* lp = (!ctx.isOnline) ? ctx.localMatch.LocalPlayer() : nullptr;
    const auto* netLp = ctx.isOnline ? ctx.remoteMatch.LocalNetState() : nullptr;
    const auto& loc = ctx.worldView.local;

    ArmoryRuntimeFlags rt;
    rt.inMatch = inMatch;
    rt.isFiringRange = isFiringRange;
    rt.hasLocalActor = loc.valid;
    rt.canMatchBuy = loc.valid && loc.buyAllowed;
    rt.matchCredits = lp ? lp->credits : (netLp ? netLp->credits : 0);
    rt.localSim = lp;

    const ResponsiveLayout rl = ComputeResponsiveLayout(ctx.mobileInput.TouchControlsEnabled());
    const ImVec2 modalSize = ComputeScreenModalSize(0.90f, 0.88f, 320.0f, 240.0f, rl.margin);
    ImGui::SetNextWindowPos(ImVec2(rl.vpSize.x * 0.5f, rl.vpSize.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(modalSize, ImGuiCond_Always);

    if (!ImGui::Begin("##TacticalArmory", nullptr,
            ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize)) {
        ImGui::End();
        return;
    }

    // Header Bar
    if (ImFont* sf = SubFont()) ImGui::PushFont(sf);
    ImGui::TextColored(kZincText, "%s", modalSize.x < 560.0f ? "ARMORY" : engine::core::Localization::Tr("armory.title", "TACTICAL ARMORY"));
    if (SubFont()) ImGui::PopFont();

    if (modalSize.x >= 720.0f) {
        ImGui::SameLine();
        if (rt.isFiringRange) {
            DrawBadgePill("FIRING RANGE · FREE TEST", ImVec4(0.06f, 0.14f, 0.11f, 1.0f), kMint);
        } else if (rt.hasLocalActor) {
            DrawBadgePill(rt.canMatchBuy ? "BUY ZONE ACTIVE" : "BUY LOCKED",
                rt.canMatchBuy ? ImVec4(0.06f, 0.14f, 0.11f, 1.0f) : ImVec4(0.18f, 0.07f, 0.09f, 1.0f),
                rt.canMatchBuy ? kMint : kCoral);
        } else {
            DrawBadgePill("LOBBY LOADOUT", ImVec4(0.09f, 0.11f, 0.15f, 1.0f), kSky);
        }
    }

    ImGui::SameLine();
    char walletTxt[48];
    std::snprintf(walletTxt, sizeof(walletTxt), "$%u CR", ctx.profile.careerCredits);
    DrawBadgePill(walletTxt, ImVec4(0.13f, 0.10f, 0.04f, 1.0f), kAmber);
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Career Credits: permanently unlock weapons, attachments & operators.");

    if (rt.hasLocalActor && modalSize.x >= 560.0f) {
        ImGui::SameLine();
        char matchCrTxt[48];
        std::snprintf(matchCrTxt, sizeof(matchCrTxt), "MATCH $%d", rt.matchCredits);
        DrawBadgePill(matchCrTxt, ImVec4(0.06f, 0.14f, 0.11f, 1.0f), kMint);
        if (ImGui::IsItemHovered()) ImGui::SetTooltip("Match Credits: buy armor, throwables, gadgets & match gear.");
    }

    if (!ctx.storeFeedback.empty() && modalSize.x >= 840.0f) {
        ImGui::SameLine();
        ImGui::TextColored(kMint, "  //  %s", ctx.storeFeedback.c_str());
    }

    const float closeBtnW = std::min(ScaledUiPx(120.0f), modalSize.x * 0.25f);
    const bool showRangeBtn = !inMatch && ctx.onStartFiringRange && modalSize.x >= 760.0f;
    const float rangeBtnW = showRangeBtn ? ScaledUiPx(122.0f) : 0.0f;
    if (showRangeBtn) {
        ImGui::SameLine(modalSize.x - closeBtnW - rangeBtnW - 24.0f);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.08f, 0.18f, 0.14f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, kMint);
        if (ImGui::Button("TEST RANGE", ImVec2(rangeBtnW, ScaledBtnH(30.0f)))) {
            ctx.audio.Play2D("audio/cc0/ui_confirm.wav", engine::audio::AudioBus::UI, 0.72f);
            gameplay::progression::LocalProfileStore::Save(ctx.profile);
            ctx.onStartFiringRange();
        }
        ImGui::PopStyleColor(2);
    }
    ImGui::SameLine(modalSize.x - closeBtnW - 18.0f);
    if (ImGui::Button(inMatch ? "RESUME [B]" : "CLOSE", ImVec2(closeBtnW, ScaledBtnH(30.0f)))) {
        gameplay::progression::LocalProfileStore::Save(ctx.profile);
        if (ctx.returnScreen == UiScreen::InGame) ctx.onResumeMatch();
        else ctx.uiScreen = ctx.returnScreen;
    }
    ImGui::Separator();

    // Top 5 Category Tabs (wrap cleanly on mobile)
    struct StoreTabDef { StoreTab tab; const char* label; };
    static constexpr StoreTabDef kTabs[5] = {
        {StoreTab::Weapons,    "WEAPONS"},
        {StoreTab::Gunsmith,   "GUNSMITH"},
        {StoreTab::Throwables, "THROWABLES"},
        {StoreTab::Operators,  "OPERATORS"},
        {StoreTab::Gear,       "GEAR & PERKS"},
    };
    const int sTabCols = (modalSize.x < 560.0f) ? 3 : 5;
    const float tabW = (modalSize.x - 36.0f - 6.0f * static_cast<float>(sTabCols - 1)) / static_cast<float>(sTabCols);
    for (int i = 0; i < 5; ++i) {
        if (DrawTabButton(kTabs[i].label, ctx.storeTab == kTabs[i].tab, tabW, 28.0f)) {
            ctx.audio.Play2D("audio/cc0/ui_switch.wav", engine::audio::AudioBus::UI, 0.55f);
            ctx.storeTab = kTabs[i].tab;
        }
        if ((i % sTabCols) != (sTabCols - 1) && i < 4) ImGui::SameLine(0.0f, 6.0f);
    }

    RenderLoadoutSummaryStrip(ctx, modalSize.x - 36.0f, rt);
    ImGui::Separator();

    if (ctx.previewWeaponId.empty()) ctx.previewWeaponId = ctx.matchSettings.startingWeaponId;
    if (ctx.previewOperatorId.empty()) ctx.previewOperatorId = ctx.profile.equippedOperatorId;

    ImGui::BeginChild("##StoreBody", ImVec2(0.0f, 0.0f), false);
    HandleTouchDragScroll(rl.isTouchMode);
    const float bodyAvailW = ImGui::GetContentRegionAvail().x;
    const bool stackStore = (bodyAvailW < 700.0f);

    if (ctx.storeTab == StoreTab::Weapons) {
        RenderWeaponsTab(ctx, rl, rt, stackStore);
    } else if (ctx.storeTab == StoreTab::Gunsmith) {
        RenderGunsmithTab(ctx, rl, rt, stackStore);
    } else if (ctx.storeTab == StoreTab::Throwables) {
        RenderThrowablesTab(ctx, rl, rt, stackStore);
    } else if (ctx.storeTab == StoreTab::Operators) {
        RenderOperatorsTab(ctx, rl, stackStore);
    } else {
        RenderGearTab(ctx, rl, rt, stackStore);
    }

    ImGui::EndChild();
    ImGui::End();
}

} // namespace game::ui::menus
