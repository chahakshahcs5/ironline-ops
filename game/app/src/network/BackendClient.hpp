#pragma once

#include "engine/networking/HttpClient.hpp"

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace game::network {

struct OnlineAuthState {
    bool authenticated = false;
    bool requestInFlight = false;
    std::string accountId;
    std::string username;
    std::string token;
    std::string refreshToken;
    std::string statusMessage;
    bool isError = false;
};

struct OnlineFriendEntry {
    std::string accountId;
    std::string displayName;
    uint32_t level = 1;
    uint32_t mmr = 1000;
};

struct OnlineModeStatEntry {
    std::string modeId;
    uint32_t matches = 0;
    uint32_t wins = 0;
    uint32_t kills = 0;
    uint32_t deaths = 0;
};

struct OnlineWeaponStatEntry {
    std::string weaponId;
    uint32_t kills = 0;
    uint32_t headshots = 0;
    uint64_t damage = 0;
};

struct OnlineProfileSummary {
    bool loaded = false;
    bool requestInFlight = false;
    std::string accountId;
    std::string displayName;
    uint64_t xp = 0;
    uint32_t level = 1;
    uint32_t mmr = 1000;
    uint32_t peakMmr = 1000;
    std::string rankTier = "Silver";
    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t headshots = 0;
    uint64_t damageDealt = 0;
    uint32_t wins = 0;
    uint32_t matchesPlayed = 0;
    uint32_t rankedWins = 0;
    uint32_t rankedMatches = 0;
    uint32_t winStreak = 0;
    uint32_t bestWinStreak = 0;
    std::vector<OnlineModeStatEntry> modeStats;
    std::vector<OnlineWeaponStatEntry> weaponStats;
    std::vector<OnlineFriendEntry> friends;
    std::string friendStatusMessage;
    bool friendStatusError = false;
};

struct OnlineLeaderboardEntry {
    std::string accountId;
    std::string displayName;
    uint32_t mmr = 1000;
    std::string rankTier = "Silver";
    uint32_t kills = 0;
    uint32_t deaths = 0;
    uint32_t wins = 0;
    uint32_t matchesPlayed = 0;
    uint32_t score = 0;
    uint32_t winStreak = 0;
    double kdRatio = 0.0;
};

struct OnlineMatchSummary {
    std::string matchId;
    std::string modeId;
    std::string mapId;
    std::string queueType = "casual";
    std::string recordedAt;
    uint32_t participantCount = 0;
    std::string topScorer;
};

struct OnlinePartyMember {
    std::string accountId;
    std::string displayName;
    uint32_t mmr = 1000;
    bool ready = true;
};

struct OnlinePartyChatMessage {
    std::string senderId;
    std::string senderName;
    std::string text;
};

struct OnlinePartyState {
    bool inParty = false;
    bool requestInFlight = false;
    std::string partyId;
    std::string leaderAccountId;
    std::string modeId = "tdm";
    std::string queueType = "casual";
    std::string region = "global";
    std::vector<OnlinePartyMember> members;
    std::vector<OnlinePartyChatMessage> chat;
    std::string activeTicketId;
    std::string statusMessage;
    bool isError = false;
};

struct OnlineRegionInfo {
    std::string region;
    uint32_t availableServers = 0;
    int pingMs = -1;
};

struct OnlineRoomAssignment {
    bool assigned = false;
    std::string roomId;
    std::string modeId;
    std::string queueType = "casual";
    std::string region;
    std::string mapConfigPath;
    std::string serverId;
    std::string serverHost = "127.0.0.1";
    uint16_t serverPort = 7777;
    std::vector<std::string> players;
    std::vector<std::pair<std::string, uint8_t>> teamAssignments;
    std::vector<std::pair<std::string, uint32_t>> mapVoteTally;
};

struct OnlineMatchmakingState {
    bool queued = false;
    bool requestInFlight = false;
    std::string ticketId;
    std::string modeId = "tdm";
    std::string queueType = "casual";
    std::string region = "global";
    uint32_t currentSearchWindowMmr = 100;
    std::string statusMessage;
    bool isError = false;
};

struct OnlineAntiCheatSuspect {
    uint32_t actorId = 0;
    std::string accountId;
    std::string displayName;
    uint32_t warningCount = 0;
    uint32_t criticalCount = 0;
    uint32_t riskScore = 0;
    std::vector<std::string> categories;
};

struct OnlineAntiCheatReport {
    std::string reportId;
    std::string matchId;
    std::string modeId;
    std::string mapId;
    std::string createdAt;
    uint32_t totalEvents = 0;
    uint32_t warningCount = 0;
    uint32_t criticalCount = 0;
    uint32_t replayFrameCount = 0;
    std::string reviewStatus = "pending";
    std::string reviewedBy;
    std::string reviewNote;
    std::vector<OnlineAntiCheatSuspect> suspects;
};

struct OnlineMutatorSchedule {
    bool loaded = false;
    std::string featuredId = "standard";
    std::vector<std::string> playlistIds;
};

struct OnlineContractSyncEntry {
    std::string id;
    uint32_t progress = 0;
    bool completed = false;
    bool claimed = false;
};

/// Coordinates non-blocking HTTP requests between the game client and the NestJS backend.
class BackendClient {
public:
    BackendClient() = default;
    ~BackendClient();

    void SetBaseUrl(const std::string& url);
    [[nodiscard]] const std::string& BaseUrl() const { return m_baseUrl; }

    void RestoreSession(
        const std::string& accountId,
        const std::string& username,
        const std::string& token,
        const std::string& refreshToken = "");

    void Login(const std::string& username, const std::string& password);
    void Register(const std::string& username, const std::string& password);
    void ValidateSession();
    void RefreshSession();
    void Logout();

    void FetchProfile();
    void AddFriendByUsername(const std::string& friendUsername);
    void FetchLeaderboard(bool sortByMmr = false);
    void FetchRecentMatches();
    void FetchAntiCheatReports();
    void ReviewAntiCheatReport(
        const std::string& reportId,
        const std::string& decision,
        const std::string& note = "");
    void RefreshAllOnlineData();

    void MeasureRegionLatencies();
    void CreateParty(
        const std::string& fallbackActorId,
        const std::string& displayName,
        const std::string& modeId,
        const std::string& region,
        const std::string& queueType = "casual");
    void JoinParty(const std::string& partyId, const std::string& fallbackActorId, const std::string& displayName);
    void LeaveParty(const std::string& fallbackActorId);
    void SetPartyReady(const std::string& fallbackActorId, bool ready);
    void UpdatePartySettings(
        const std::string& fallbackActorId,
        const std::string& modeId,
        const std::string& region,
        const std::string& queueType);
    void SendPartyChat(const std::string& fallbackActorId, const std::string& displayName, const std::string& text);
    void KickPartyMember(const std::string& fallbackActorId, const std::string& targetAccountId);
    void RefreshParty();

    void EnqueueMatchmaking(
        const std::string& fallbackActorId,
        const std::string& modeId,
        const std::string& region,
        const std::string& queueType = "casual");
    void CancelMatchmaking();
    void PollMatchmakingStatus();
    void VoteRoomMap(const std::string& fallbackActorId, const std::string& mapConfigPath);
    void ClearAssignedRoom();
    void FetchWeeklyMutators();
    void SyncContracts(
        uint32_t creditsBonus,
        uint64_t xpBonus,
        const std::vector<OnlineContractSyncEntry>& contracts);

    void TickPeriodicPolling(float frameDt);
    void Poll();
    void Shutdown();

    [[nodiscard]] bool ConsumeAuthDirty();

    [[nodiscard]] const OnlineAuthState& Auth() const { return m_auth; }
    [[nodiscard]] const OnlineProfileSummary& Profile() const { return m_profile; }
    [[nodiscard]] const std::vector<OnlineLeaderboardEntry>& Leaderboard() const { return m_leaderboard; }
    [[nodiscard]] const std::vector<OnlineMatchSummary>& RecentMatches() const { return m_recentMatches; }
    [[nodiscard]] const std::vector<OnlineAntiCheatReport>& AntiCheatReports() const { return m_antiCheatReports; }
    [[nodiscard]] bool IsAntiCheatLoading() const { return m_antiCheatLoading; }
    [[nodiscard]] const std::string& AntiCheatStatus() const { return m_antiCheatStatus; }
    [[nodiscard]] std::string EffectiveActorId(const std::string& fallback) const { return ResolveActorId(fallback); }
    [[nodiscard]] const std::vector<OnlineRegionInfo>& Regions() const { return m_regions; }
    [[nodiscard]] const OnlinePartyState& Party() const { return m_party; }
    [[nodiscard]] const OnlineMatchmakingState& Matchmaking() const { return m_matchmaking; }
    [[nodiscard]] const OnlineRoomAssignment& AssignedRoom() const { return m_assignedRoom; }
    [[nodiscard]] const OnlineMutatorSchedule& Mutators() const { return m_mutators; }
    [[nodiscard]] bool IsLeaderboardLoading() const { return m_leaderboardLoading; }
    [[nodiscard]] bool AreMatchesLoading() const { return m_matchesLoading; }
    [[nodiscard]] const std::string& StatsError() const { return m_statsError; }
    [[nodiscard]] bool HasFetchedStatsOnce() const { return m_statsFetchedOnce; }
    [[nodiscard]] bool HasMeasuredRegionsOnce() const { return m_regionsMeasuredOnce; }

private:
    void SubmitAuthRequest(const std::string& endpoint, const std::string& username, const std::string& password);
    void PingSingleRegion(const std::string& region);
    [[nodiscard]] std::string ResolveActorId(const std::string& fallback) const;
    [[nodiscard]] uint32_t EffectiveMmr() const;

    engine::networking::HttpClient m_http;
    std::string m_baseUrl = "http://127.0.0.1:3000";
    OnlineAuthState m_auth;
    OnlineProfileSummary m_profile;
    std::vector<OnlineLeaderboardEntry> m_leaderboard;
    std::vector<OnlineMatchSummary> m_recentMatches;
    std::vector<OnlineAntiCheatReport> m_antiCheatReports;
    bool m_antiCheatLoading = false;
    std::string m_antiCheatStatus;
    void PostPartyAction(const std::string& subPath, const std::string& jsonBody, const char* fallbackErr);
    std::vector<OnlineRegionInfo> m_regions = {
        {"global", 0, -1},
        {"us-east", 0, -1},
        {"eu-west", 0, -1},
        {"ap-south", 0, -1},
    };
    OnlinePartyState m_party;
    OnlineMatchmakingState m_matchmaking;
    OnlineRoomAssignment m_assignedRoom;
    OnlineMutatorSchedule m_mutators;
    bool m_leaderboardLoading = false;
    bool m_matchesLoading = false;
    bool m_statsFetchedOnce = false;
    bool m_regionsMeasuredOnce = false;
    bool m_authDirty = false;
    float m_pollTimerSec = 0.0f;
    std::string m_statsError;
};

} // namespace game::network
