#include "gameplay/progression/CareerCatalog.hpp"

#include <algorithm>

namespace gameplay::progression {

const std::vector<RankTitleEntry>& RankLadder() {
    static const std::vector<RankTitleEntry> kRanks = {
        {1, "Recruit",         0},
        {2, "Private",         400},
        {3, "Corporal",        1000},
        {4, "Sergeant",        1900},
        {5, "Lieutenant",      3100},
        {6, "Captain",         4600},
        {7, "Major",           6500},
        {8, "Commander",       9000},
        {9, "Vanguard Legend", 12500},
    };
    return kRanks;
}

namespace {

template <typename EntryT, typename InfoT, typename XpT>
InfoT ComputeLadderProgress(
    const std::vector<EntryT>& ladder,
    XpT xp,
    const char* EntryT::*labelField,
    uint32_t EntryT::*stepField,
    XpT EntryT::*minXpField,
    uint32_t InfoT::*outStepField,
    const char* InfoT::*outLabelField,
    XpT InfoT::*outNextXpField,
    bool InfoT::*outIsMaxField) {
    InfoT info{};
    info.currentXp = xp;
    const EntryT* current = &ladder.front();
    const EntryT* next = (ladder.size() > 1) ? &ladder[1] : nullptr;

    for (size_t i = 0; i < ladder.size(); ++i) {
        if (xp >= ladder[i].*minXpField) {
            current = &ladder[i];
            next = (i + 1 < ladder.size()) ? &ladder[i + 1] : nullptr;
        }
    }

    info.*outStepField = current->*stepField;
    info.*outLabelField = current->*labelField;
    if (next) {
        info.*outIsMaxField = false;
        info.*outNextXpField = next->*minXpField;
        const XpT span = std::max<XpT>(1, next->*minXpField - current->*minXpField);
        info.progressRatio = std::clamp(
            static_cast<float>(xp - current->*minXpField) / static_cast<float>(span),
            0.0f,
            1.0f);
    } else {
        info.*outIsMaxField = true;
        info.*outNextXpField = current->*minXpField;
        info.progressRatio = 1.0f;
    }
    return info;
}

} // namespace

RankProgressInfo ComputeRankInfo(uint64_t xp) {
    return ComputeLadderProgress<RankTitleEntry, RankProgressInfo, uint64_t>(
        RankLadder(), xp,
        &RankTitleEntry::title, &RankTitleEntry::rank, &RankTitleEntry::minXp,
        &RankProgressInfo::rank, &RankProgressInfo::title, &RankProgressInfo::nextRankXp, &RankProgressInfo::isMaxRank);
}

RankedDivisionInfo ComputeRankedDivision(uint32_t mmr) {
    struct DivisionTier { const char* name; uint32_t minMmr; };
    static constexpr DivisionTier kDivisions[7] = {
        {"Bronze",   0},
        {"Silver",   850},
        {"Gold",     1150},
        {"Platinum", 1450},
        {"Diamond",  1750},
        {"Master",   2050},
        {"Apex",     2400},
    };
    size_t curIdx = 0;
    for (size_t i = 0; i < 7u; ++i) {
        if (mmr >= kDivisions[i].minMmr) curIdx = i;
    }
    RankedDivisionInfo info{};
    info.tierName = kDivisions[curIdx].name;
    info.mmr = mmr;
    info.tierMinMmr = kDivisions[curIdx].minMmr;
    if (curIdx + 1u < 7u) {
        info.isMaxTier = false;
        info.nextTierMmr = kDivisions[curIdx + 1u].minMmr;
        const uint32_t span = std::max(1u, info.nextTierMmr - info.tierMinMmr);
        info.progressRatio = std::clamp(
            static_cast<float>(mmr - info.tierMinMmr) / static_cast<float>(span),
            0.0f, 1.0f);
    } else {
        info.isMaxTier = true;
        info.nextTierMmr = info.tierMinMmr;
        info.progressRatio = 1.0f;
    }
    return info;
}

const std::vector<WeaponMasteryLevelEntry>& WeaponMasteryLadder() {
    static const std::vector<WeaponMasteryLevelEntry> kLadder = {
        {1,  "Standard",    0},
        {2,  "Bronze I",    150},
        {3,  "Bronze II",   350},
        {4,  "Silver I",    650},
        {5,  "Silver II",   1050},
        {6,  "Gold I",      1600},
        {7,  "Gold II",     2300},
        {8,  "Platinum",    3200},
        {9,  "Obsidian",    4300},
        {10, "Grandmaster", 5600},
    };
    return kLadder;
}

WeaponMasteryProgressInfo ComputeWeaponMasteryInfo(uint32_t xp) {
    return ComputeLadderProgress<WeaponMasteryLevelEntry, WeaponMasteryProgressInfo, uint32_t>(
        WeaponMasteryLadder(), xp,
        &WeaponMasteryLevelEntry::tierName, &WeaponMasteryLevelEntry::level, &WeaponMasteryLevelEntry::minXp,
        &WeaponMasteryProgressInfo::level, &WeaponMasteryProgressInfo::tierName,
        &WeaponMasteryProgressInfo::nextLevelXp, &WeaponMasteryProgressInfo::isMaxLevel);
}

const std::vector<AchievementDefinition>& AchievementsCatalog() {
    static const std::vector<AchievementDefinition> kAchievements = {
        {"First Blood",              "First Blood",       "Record your first career elimination.",                   150, 120},
        {"Sharpshooter (10+ Kills)", "Sharpshooter",      "Score 10+ eliminations in a single match.",               300, 240},
        {"Match Winner",             "Sector Cleared",    "Win an arena match in any tactical game mode.",           250, 200},
        {"Veteran Operator",         "Veteran Operator",  "Complete 5 career matches across any arena.",             400, 320},
        {"Headhunter",               "Headhunter",        "Land 15 career headshot eliminations.",                    350, 260},
        {"Armory Collector",         "Armory Collector",  "Unlock 5+ weapons in the Tactical Armory.",               500, 350},
        {"Squad Elite",              "Squad Elite",       "Unlock a specialist Operator chassis from the Armory.",   320, 250},
        {"Commander Rank",           "Vanguard Officer",  "Reach Career Level 5 or higher.",                         550, 400},
    };
    return kAchievements;
}

} // namespace gameplay::progression
