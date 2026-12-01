#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace gameplay::progression {

struct LocalProfileData;

enum class ContractMetric : uint8_t {
    Eliminations = 0,
    Headshots = 1,
    ShotgunKills = 2,
    MatchesWon = 3,
    ExplosiveOrEmpHits = 4,
    TraversalActs = 5
};

enum class ContractCadence : uint8_t {
    Permanent = 0,
    Daily = 1,
    Weekly = 2
};

struct ContractDefinition {
    std::string id;
    std::string title;
    std::string description;
    ContractMetric metric = ContractMetric::Eliminations;
    uint32_t targetCount = 10;
    uint32_t rewardCredits = 400;
    uint32_t rewardXp = 250;
    ContractCadence cadence = ContractCadence::Permanent;
};

struct ContractProgressState {
    std::string id;
    uint32_t progress = 0;
    bool completed = false;
    bool claimed = false;
    uint64_t cycleId = 0;
};

struct WeaponMatchStats {
    uint32_t kills = 0;
    uint32_t headshots = 0;
    float damage = 0.0f;
};

struct MatchTelemetrySummary {
    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t score = 0;
    uint32_t headshots = 0;
    uint32_t shotgunKills = 0;
    uint32_t explosiveOrEmpHits = 0;
    uint32_t traversalActs = 0;
    bool won = false;
    bool isFiringRange = false;
    std::unordered_map<std::string, WeaponMatchStats> weaponStats;
};

struct PostMatchRewardBreakdown {
    bool recorded = false;
    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t score = 0;
    bool won = false;
    uint32_t baseCredits = 0;
    uint32_t baseXp = 0;
    uint32_t headshotXp = 0;
    uint32_t objectiveScoreXp = 0;
    uint32_t contractCredits = 0;
    uint32_t contractXp = 0;
    uint64_t previousTotalXp = 0;
    uint64_t newTotalXp = 0;
    uint32_t previousRank = 1;
    uint32_t newRank = 1;
    std::vector<std::string> completedContracts;
    std::vector<std::string> newlyUnlockedAchievements;
    std::vector<std::string> newlyUnlockedCamos;
    std::vector<std::string> weaponLevelUps;
};

[[nodiscard]] const std::vector<ContractDefinition>& ActiveContractsCatalog();
[[nodiscard]] const std::vector<ContractDefinition>& DailyContractsPool();
[[nodiscard]] const std::vector<ContractDefinition>& WeeklyContractsPool();
[[nodiscard]] const ContractDefinition* FindContract(const std::string& id);
void EnsureActiveContracts(std::vector<ContractProgressState>& states);
void NowContractCycles(uint64_t& outDayIndex, uint64_t& outWeekIndex);
void RotateContractsIfNeeded(LocalProfileData& profile, uint64_t dayIndex = 0, uint64_t weekIndex = 0);
[[nodiscard]] uint32_t EvaluateContractDelta(const ContractDefinition& def, const MatchTelemetrySummary& telemetry);

[[nodiscard]] PostMatchRewardBreakdown ApplyPostMatchRewards(
    LocalProfileData& profile,
    const MatchTelemetrySummary& telemetry);

} // namespace gameplay::progression
