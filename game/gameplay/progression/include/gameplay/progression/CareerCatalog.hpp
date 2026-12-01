#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gameplay::progression {

struct RankTitleEntry {
    uint32_t rank = 1;
    const char* title = "Recruit";
    uint64_t minXp = 0;
};

struct RankProgressInfo {
    uint32_t rank = 1;
    const char* title = "Recruit";
    uint64_t currentXp = 0;
    uint64_t nextRankXp = 400;
    bool isMaxRank = false;
    float progressRatio = 0.0f;
};

struct AchievementDefinition {
    const char* id;
    const char* title;
    const char* description;
    uint32_t rewardCredits;
    uint32_t rewardXp;
};

struct WeaponMasteryLevelEntry {
    uint32_t level = 1;
    const char* tierName = "Standard";
    uint32_t minXp = 0;
};

struct WeaponMasteryProgressInfo {
    uint32_t level = 1;
    const char* tierName = "Standard";
    uint32_t currentXp = 0;
    uint32_t nextLevelXp = 150;
    bool isMaxLevel = false;
    float progressRatio = 0.0f;
};

struct RankedDivisionInfo {
    const char* tierName = "Silver";
    uint32_t mmr = 1000;
    uint32_t tierMinMmr = 850;
    uint32_t nextTierMmr = 1150;
    bool isMaxTier = false;
    float progressRatio = 0.5f;
};

/// Rank progression ladder & achievement catalog (inspired by Bastion LocalCareerDB).
[[nodiscard]] const std::vector<RankTitleEntry>& RankLadder();
[[nodiscard]] RankProgressInfo ComputeRankInfo(uint64_t xp);
[[nodiscard]] RankedDivisionInfo ComputeRankedDivision(uint32_t mmr);
[[nodiscard]] const std::vector<WeaponMasteryLevelEntry>& WeaponMasteryLadder();
[[nodiscard]] WeaponMasteryProgressInfo ComputeWeaponMasteryInfo(uint32_t xp);
[[nodiscard]] const std::vector<AchievementDefinition>& AchievementsCatalog();

} // namespace gameplay::progression
