#include "gameplay/progression/ContractsCatalog.hpp"
#include "gameplay/progression/CareerCatalog.hpp"
#include "gameplay/progression/LocalProfile.hpp"

#include <algorithm>
#include <ctime>

namespace gameplay::progression {

const std::vector<ContractDefinition>& ActiveContractsCatalog() {
    static const std::vector<ContractDefinition> kContracts = {
        {"contract_elims",   "Frontline Eliminations", "Eliminate 12 hostiles across matches.",
         ContractMetric::Eliminations, 12, 450, 300, ContractCadence::Permanent},
        {"contract_heads",   "Surgical Precision",     "Land 4 headshot eliminations.",
         ContractMetric::Headshots, 4, 500, 350, ContractCadence::Permanent},
        {"contract_breach",  "Close-Quarters Specialist", "Score 5 shotgun eliminations.",
         ContractMetric::ShotgunKills, 5, 420, 280, ContractCadence::Permanent},
        {"contract_wins",    "Sector Commander",       "Win 2 tactical arena matches.",
         ContractMetric::MatchesWon, 2, 600, 420, ContractCadence::Permanent},
        {"contract_flow",    "Parkour Operator",       "Chain 8 slides, wall-runs, or mantles.",
         ContractMetric::TraversalActs, 8, 380, 260, ContractCadence::Permanent},
    };
    return kContracts;
}

const std::vector<ContractDefinition>& DailyContractsPool() {
    static const std::vector<ContractDefinition> kDaily = {
        {"daily_vanguard_elims", "Daily: Vanguard Strikes", "Score 8 eliminations in today's rotation.",
         ContractMetric::Eliminations, 8, 300, 200, ContractCadence::Daily},
        {"daily_headhunter", "Daily: Headhunter", "Score 3 headshot eliminations today.",
         ContractMetric::Headshots, 3, 350, 240, ContractCadence::Daily},
        {"daily_breach", "Daily: Close Quarters", "Score 4 shotgun eliminations today.",
         ContractMetric::ShotgunKills, 4, 320, 210, ContractCadence::Daily},
        {"daily_parkour", "Daily: Mobility Specialist", "Chain 6 traversal acts today.",
         ContractMetric::TraversalActs, 6, 280, 180, ContractCadence::Daily},
        {"daily_ordnance", "Daily: Demolition", "Score 3 explosive or EMP hits today.",
         ContractMetric::ExplosiveOrEmpHits, 3, 340, 220, ContractCadence::Daily},
    };
    return kDaily;
}

const std::vector<ContractDefinition>& WeeklyContractsPool() {
    static const std::vector<ContractDefinition> kWeekly = {
        {"weekly_veteran_wins", "Weekly: Arena Domination", "Win 5 tactical matches this week.",
         ContractMetric::MatchesWon, 5, 900, 700, ContractCadence::Weekly},
        {"weekly_sharpshooter", "Weekly: Master Marksman", "Score 15 headshot eliminations this week.",
         ContractMetric::Headshots, 15, 850, 650, ContractCadence::Weekly},
        {"weekly_slayer", "Weekly: High-Tempo Slayer", "Score 40 eliminations across modes this week.",
         ContractMetric::Eliminations, 40, 1000, 750, ContractCadence::Weekly},
    };
    return kWeekly;
}

const ContractDefinition* FindContract(const std::string& id) {
    for (const auto& c : ActiveContractsCatalog()) {
        if (c.id == id) return &c;
    }
    for (const auto& c : DailyContractsPool()) {
        if (c.id == id) return &c;
    }
    for (const auto& c : WeeklyContractsPool()) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

void EnsureActiveContracts(std::vector<ContractProgressState>& states) {
    for (const auto& def : ActiveContractsCatalog()) {
        const auto it = std::find_if(states.begin(), states.end(), [&](const ContractProgressState& s) {
            return s.id == def.id;
        });
        if (it == states.end()) {
            ContractProgressState st;
            st.id = def.id;
            states.push_back(std::move(st));
        }
    }
}

void NowContractCycles(uint64_t& outDayIndex, uint64_t& outWeekIndex) {
    const std::time_t nowSec = std::time(nullptr);
    const uint64_t uSec = (nowSec > 0) ? static_cast<uint64_t>(nowSec) : 0ull;
    outDayIndex = std::max<uint64_t>(1ull, uSec / 86400ull);
    outWeekIndex = std::max<uint64_t>(1ull, outDayIndex / 7ull);
}

void RotateContractsIfNeeded(LocalProfileData& profile, uint64_t dayIndex, uint64_t weekIndex) {
    uint64_t curDay = dayIndex;
    uint64_t curWeek = weekIndex;
    if (curDay == 0ull || curWeek == 0ull) {
        uint64_t sysDay = 1ull;
        uint64_t sysWeek = 1ull;
        NowContractCycles(sysDay, sysWeek);
        if (curDay == 0ull) curDay = sysDay;
        if (curWeek == 0ull) curWeek = sysWeek;
    }

    EnsureActiveContracts(profile.activeContracts);
    const auto& daily = DailyContractsPool();
    const auto& weekly = WeeklyContractsPool();

    std::vector<std::string> wantedDailyIds;
    for (size_t k = 0; k < std::min<size_t>(3u, daily.size()); ++k) {
        wantedDailyIds.push_back(daily[(static_cast<size_t>(curDay) + k) % daily.size()].id);
    }
    std::vector<std::string> wantedWeeklyIds;
    for (size_t k = 0; k < std::min<size_t>(2u, weekly.size()); ++k) {
        wantedWeeklyIds.push_back(weekly[(static_cast<size_t>(curWeek) + k) % weekly.size()].id);
    }

    // Drop stale Daily / Weekly contracts from older rotation cycles
    profile.activeContracts.erase(
        std::remove_if(profile.activeContracts.begin(), profile.activeContracts.end(),
            [&](const ContractProgressState& st) {
                const auto* def = FindContract(st.id);
                if (!def) return true;
                if (def->cadence == ContractCadence::Daily) {
                    return st.cycleId != curDay ||
                        std::find(wantedDailyIds.begin(), wantedDailyIds.end(), st.id) == wantedDailyIds.end();
                }
                if (def->cadence == ContractCadence::Weekly) {
                    return st.cycleId != curWeek ||
                        std::find(wantedWeeklyIds.begin(), wantedWeeklyIds.end(), st.id) == wantedWeeklyIds.end();
                }
                return false;
            }),
        profile.activeContracts.end());

    auto ensureEntry = [&](const std::string& id, uint64_t cycle) {
        const auto it = std::find_if(profile.activeContracts.begin(), profile.activeContracts.end(),
            [&](const ContractProgressState& s) { return s.id == id && s.cycleId == cycle; });
        if (it == profile.activeContracts.end()) {
            ContractProgressState st;
            st.id = id;
            st.cycleId = cycle;
            profile.activeContracts.push_back(std::move(st));
        }
    };
    for (const auto& id : wantedDailyIds) ensureEntry(id, curDay);
    for (const auto& id : wantedWeeklyIds) ensureEntry(id, curWeek);
    profile.dailyContractCycle = curDay;
    profile.weeklyContractCycle = curWeek;
}

uint32_t EvaluateContractDelta(const ContractDefinition& def, const MatchTelemetrySummary& telemetry) {
    switch (def.metric) {
    case ContractMetric::Eliminations: return telemetry.kills;
    case ContractMetric::Headshots: return telemetry.headshots;
    case ContractMetric::ShotgunKills: return telemetry.shotgunKills;
    case ContractMetric::MatchesWon: return telemetry.won ? 1u : 0u;
    case ContractMetric::ExplosiveOrEmpHits: return telemetry.explosiveOrEmpHits;
    case ContractMetric::TraversalActs: return telemetry.traversalActs;
    default: return 0u;
    }
}

PostMatchRewardBreakdown ApplyPostMatchRewards(
    LocalProfileData& profile,
    const MatchTelemetrySummary& telemetry) {
    PostMatchRewardBreakdown breakdown;
    if (telemetry.isFiringRange) {
        breakdown.recorded = false;
        return breakdown;
    }
    breakdown.recorded = true;
    breakdown.kills = telemetry.kills;
    breakdown.deaths = telemetry.deaths;
    breakdown.score = telemetry.score;
    breakdown.won = telemetry.won;

    const auto prevRank = ComputeRankInfo(profile.offlineXp);
    breakdown.previousRank = prevRank.rank;
    breakdown.previousTotalXp = profile.offlineXp;

    std::vector<std::string> prevAch = profile.unlockedAchievements;
    std::vector<std::string> prevCamos = profile.unlockedCamos;
    const uint64_t prevXp = profile.offlineXp;
    const uint32_t prevCredits = profile.careerCredits;

    profile.bestScore = std::max(profile.bestScore, telemetry.score);
    LocalProfileStore::AwardMatchStats(profile, telemetry.kills, telemetry.deaths, telemetry.won);
    const uint32_t hsXp = telemetry.headshots * 45u;
    const uint32_t objXp = telemetry.score / 4u + telemetry.explosiveOrEmpHits * 25u + telemetry.traversalActs * 10u;
    profile.offlineXp += static_cast<uint64_t>(hsXp + objXp);
    breakdown.headshotXp = hsXp;
    breakdown.objectiveScoreXp = objXp;
    if (telemetry.won) {
        const uint32_t kdBonus = (telemetry.kills > telemetry.deaths) ? std::min<uint32_t>(10u, telemetry.kills - telemetry.deaths) : 0u;
        profile.localMmr = std::min<uint32_t>(4000u, profile.localMmr + 25u + kdBonus);
    } else {
        profile.localMmr = (profile.localMmr > 118u) ? (profile.localMmr - 18u) : 100u;
    }
    profile.peakLocalMmr = std::max(profile.peakLocalMmr, profile.localMmr);
    breakdown.baseXp = static_cast<uint32_t>(profile.offlineXp - prevXp);
    breakdown.baseCredits = profile.careerCredits - prevCredits;

    RotateContractsIfNeeded(profile);
    for (auto& st : profile.activeContracts) {
        if (st.completed) continue;
        const auto* def = FindContract(st.id);
        if (!def) continue;
        const uint32_t delta = EvaluateContractDelta(*def, telemetry);
        if (delta == 0) continue;
        st.progress = std::min(def->targetCount, st.progress + delta);
        if (st.progress >= def->targetCount) {
            st.completed = true;
            st.claimed = true;
            profile.careerCredits += def->rewardCredits;
            profile.offlineXp += def->rewardXp;
            profile.level = ComputeRankInfo(profile.offlineXp).rank;
            breakdown.contractCredits += def->rewardCredits;
            breakdown.contractXp += def->rewardXp;
            breakdown.completedContracts.push_back(def->title);
        }
    }

    for (const auto& [weaponId, wStats] : telemetry.weaponStats) {
        if (weaponId.empty()) continue;
        auto& entry = profile.weaponMastery[weaponId];
        const uint32_t prevLv = ComputeWeaponMasteryInfo(entry.xp).level;
        const uint32_t gainedXp = wStats.kills * 50u + wStats.headshots * 35u +
            static_cast<uint32_t>(std::max(0.0f, wStats.damage) * 0.45f);
        entry.kills += wStats.kills;
        entry.headshots += wStats.headshots;
        entry.damage += static_cast<uint64_t>(std::max(0.0f, wStats.damage));
        entry.xp += gainedXp;

        const auto nextInfo = ComputeWeaponMasteryInfo(entry.xp);
        if (nextInfo.level > prevLv) {
            breakdown.weaponLevelUps.push_back(
                weaponId + " Lv " + std::to_string(nextInfo.level) + " (" + nextInfo.tierName + ")");
            const uint32_t lvDelta = nextInfo.level - prevLv;
            profile.offlineXp += 50u * lvDelta;
            profile.careerCredits += 60u * lvDelta;
            if (nextInfo.level >= 6 &&
                std::find(profile.unlockedCamos.begin(), profile.unlockedCamos.end(), "gold_tactical") ==
                    profile.unlockedCamos.end()) {
                profile.unlockedCamos.push_back("gold_tactical");
            }
        }
    }

    for (const auto& a : profile.unlockedAchievements) {
        if (std::find(prevAch.begin(), prevAch.end(), a) == prevAch.end()) {
            breakdown.newlyUnlockedAchievements.push_back(a);
        }
    }
    for (const auto& c : profile.unlockedCamos) {
        if (std::find(prevCamos.begin(), prevCamos.end(), c) == prevCamos.end()) {
            breakdown.newlyUnlockedCamos.push_back(c);
        }
    }

    breakdown.newTotalXp = profile.offlineXp;
    breakdown.newRank = ComputeRankInfo(profile.offlineXp).rank;
    profile.level = breakdown.newRank;
    return breakdown;
}

} // namespace gameplay::progression
