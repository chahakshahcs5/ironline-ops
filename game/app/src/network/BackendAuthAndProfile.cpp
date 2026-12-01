#include "network/BackendClient.hpp"
#include "network/BackendClientHelpers.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <chrono>
#include <nlohmann/json.hpp>

namespace game::network {

using detail::ApplyPartyJson;
using detail::ApplyRoomJson;
using detail::ExtractBackendError;
using detail::NormalizeBaseUrl;

void BackendClient::SetBaseUrl(const std::string& url) {
    m_baseUrl = NormalizeBaseUrl(url);
}

BackendClient::~BackendClient() {
    Shutdown();
}

std::string BackendClient::ResolveActorId(const std::string& fallback) const {
    if (m_auth.authenticated && !m_auth.accountId.empty()) {
        return m_auth.accountId;
    }
    return fallback.empty() ? std::string("guest:Operator") : ("guest:" + fallback);
}

uint32_t BackendClient::EffectiveMmr() const {
    return m_profile.loaded ? m_profile.mmr : 1000u;
}

void BackendClient::RestoreSession(
    const std::string& accountId,
    const std::string& username,
    const std::string& token,
    const std::string& refreshToken) {
    if ((token.empty() && refreshToken.empty()) || username.empty()) {
        return;
    }
    m_auth.accountId = accountId;
    m_auth.username = username;
    m_auth.token = token;
    m_auth.refreshToken = refreshToken;
    m_auth.authenticated = !token.empty();
    m_auth.isError = false;
    m_auth.statusMessage = "Validating saved session...";
    ValidateSession();
}

void BackendClient::SubmitAuthRequest(
    const std::string& endpoint,
    const std::string& username,
    const std::string& password) {
    if (m_auth.requestInFlight) {
        return;
    }
    if (username.empty() || password.size() < 6) {
        m_auth.isError = true;
        m_auth.statusMessage = "Username required and password must be at least 6 characters.";
        return;
    }

    m_auth.requestInFlight = true;
    m_auth.isError = false;
    m_auth.statusMessage = (endpoint == "/auth/register") ? "Creating account..." : "Signing in...";

    nlohmann::json body;
    body["username"] = username;
    body["password"] = password;

    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, endpoint);
    m_http.PostJsonAsync(url, body.dump(), [this](engine::networking::HttpResponse resp) {
        m_auth.requestInFlight = false;
        if (!resp.Ok()) {
            m_auth.isError = true;
            m_auth.statusMessage = ExtractBackendError(resp, "Authentication failed");
            ENGINE_WARN("BackendClient auth failed: {}", m_auth.statusMessage);
            return;
        }
        try {
            const auto j = nlohmann::json::parse(resp.body);
            m_auth.accountId = j.value("accountId", std::string{});
            m_auth.username = j.value("username", std::string{});
            m_auth.token = j.value("accessToken", j.value("token", std::string{}));
            m_auth.refreshToken = j.value("refreshToken", m_auth.refreshToken);
            m_auth.authenticated = !m_auth.token.empty() && !m_auth.accountId.empty();
            m_auth.isError = !m_auth.authenticated;
            m_auth.statusMessage = m_auth.authenticated
                ? ("Signed in as " + m_auth.username)
                : "Server returned incomplete auth payload";
            m_authDirty = true;
            if (m_auth.authenticated) {
                FetchProfile();
                FetchLeaderboard();
                FetchRecentMatches();
            }
        } catch (const std::exception& e) {
            m_auth.isError = true;
            m_auth.statusMessage = std::string("Invalid auth response: ") + e.what();
        }
    }, {}, 5000);
}

void BackendClient::Login(const std::string& username, const std::string& password) {
    SubmitAuthRequest("/auth/login", username, password);
}

void BackendClient::Register(const std::string& username, const std::string& password) {
    SubmitAuthRequest("/auth/register", username, password);
}

void BackendClient::ValidateSession() {
    if (m_auth.requestInFlight) {
        return;
    }
    if (m_auth.token.empty()) {
        if (!m_auth.refreshToken.empty()) {
            RefreshSession();
        }
        return;
    }
    m_auth.requestInFlight = true;
    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/auth/me");
    const std::vector<std::pair<std::string, std::string>> headers = {
        {"Authorization", "Bearer " + m_auth.token}
    };
    m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
        m_auth.requestInFlight = false;
        if (resp.statusCode == 401 || resp.statusCode == 403) {
            if (!m_auth.refreshToken.empty()) {
                RefreshSession();
                return;
            }
            m_auth.authenticated = false;
            m_auth.token.clear();
            m_auth.accountId.clear();
            m_auth.isError = true;
            m_auth.statusMessage = "Previous session expired. Please sign in.";
            m_profile = OnlineProfileSummary{};
            m_authDirty = true;
            return;
        }
        if (!resp.Ok()) {
            m_auth.isError = false;
            m_auth.statusMessage = "Backend unreachable (" + ExtractBackendError(resp, "offline") + ")";
            return;
        }
        try {
            const auto j = nlohmann::json::parse(resp.body);
            m_auth.accountId = j.value("accountId", m_auth.accountId);
            m_auth.username = j.value("username", m_auth.username);
            m_auth.authenticated = !m_auth.token.empty() && !m_auth.accountId.empty();
            m_auth.isError = false;
            m_auth.statusMessage = "Online session active";
            m_authDirty = true;
            if (m_auth.authenticated) {
                FetchProfile();
            }
        } catch (...) {
        }
    }, headers, 4000);
}

void BackendClient::RefreshSession() {
    if (m_auth.refreshToken.empty() || m_auth.requestInFlight) {
        return;
    }
    m_auth.requestInFlight = true;
    m_auth.isError = false;
    m_auth.statusMessage = "Refreshing session token...";

    nlohmann::json body;
    body["refreshToken"] = m_auth.refreshToken;
    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/auth/refresh");
    m_http.PostJsonAsync(url, body.dump(), [this](engine::networking::HttpResponse resp) {
        m_auth.requestInFlight = false;
        if (!resp.Ok()) {
            m_auth.authenticated = false;
            m_auth.token.clear();
            m_auth.refreshToken.clear();
            m_auth.accountId.clear();
            m_auth.isError = true;
            m_auth.statusMessage = "Session expired. Please sign in.";
            m_profile = OnlineProfileSummary{};
            m_authDirty = true;
            return;
        }
        try {
            const auto j = nlohmann::json::parse(resp.body);
            m_auth.accountId = j.value("accountId", m_auth.accountId);
            m_auth.username = j.value("username", m_auth.username);
            m_auth.token = j.value("accessToken", j.value("token", std::string{}));
            m_auth.refreshToken = j.value("refreshToken", m_auth.refreshToken);
            m_auth.authenticated = !m_auth.token.empty() && !m_auth.accountId.empty();
            m_auth.isError = !m_auth.authenticated;
            m_auth.statusMessage = m_auth.authenticated ? "Session refreshed" : "Invalid refresh response";
            m_authDirty = true;
            if (m_auth.authenticated) {
                FetchProfile();
                FetchLeaderboard();
                FetchRecentMatches();
            }
        } catch (...) {
            m_auth.authenticated = false;
            m_auth.token.clear();
            m_auth.refreshToken.clear();
            m_auth.isError = true;
            m_auth.statusMessage = "Invalid refresh payload";
            m_authDirty = true;
        }
    }, {}, 5000);
}

void BackendClient::Logout() {
    if (!m_auth.token.empty() || !m_auth.refreshToken.empty()) {
        const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/auth/logout");
        std::vector<std::pair<std::string, std::string>> headers;
        if (!m_auth.token.empty()) {
            headers.emplace_back("Authorization", "Bearer " + m_auth.token);
        }
        nlohmann::json body;
        if (!m_auth.refreshToken.empty()) {
            body["refreshToken"] = m_auth.refreshToken;
        }
        m_http.PostJsonAsync(url, body.dump(), [](engine::networking::HttpResponse) {}, headers, 3000);
    }
    m_auth.authenticated = false;
    m_auth.requestInFlight = false;
    m_auth.accountId.clear();
    m_auth.token.clear();
    m_auth.refreshToken.clear();
    m_auth.isError = false;
    m_auth.statusMessage = "Signed out";
    m_profile = OnlineProfileSummary{};
    m_party = OnlinePartyState{};
    m_matchmaking = OnlineMatchmakingState{};
    m_assignedRoom = OnlineRoomAssignment{};
    m_authDirty = true;
}

void BackendClient::FetchProfile() {
    if (!m_auth.authenticated || m_auth.accountId.empty() || m_profile.requestInFlight) {
        return;
    }
    m_profile.requestInFlight = true;
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/profiles/" + m_auth.accountId);
    m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
        m_profile.requestInFlight = false;
        if (!resp.Ok()) {
            return;
        }
        try {
            const auto j = nlohmann::json::parse(resp.body);
            m_profile.accountId = j.value("accountId", m_auth.accountId);
            m_profile.displayName = j.value("displayName", m_auth.username);
            m_profile.xp = j.value("xp", uint64_t{0});
            m_profile.level = j.value("level", uint32_t{1});
            m_profile.mmr = j.value("mmr", uint32_t{1000});
            m_profile.peakMmr = j.value("peakMmr", m_profile.mmr);
            m_profile.rankTier = j.value("rankTier", std::string{"Silver"});
            m_profile.kills = j.value("kills", uint32_t{0});
            m_profile.deaths = j.value("deaths", uint32_t{0});
            m_profile.headshots = j.value("headshots", uint32_t{0});
            m_profile.damageDealt = j.value("damageDealt", uint64_t{0});
            m_profile.wins = j.value("wins", uint32_t{0});
            m_profile.matchesPlayed = j.value("matchesPlayed", uint32_t{0});
            m_profile.rankedWins = j.value("rankedWins", uint32_t{0});
            m_profile.rankedMatches = j.value("rankedMatches", uint32_t{0});
            m_profile.winStreak = j.value("winStreak", uint32_t{0});
            m_profile.bestWinStreak = j.value("bestWinStreak", uint32_t{0});
            m_profile.modeStats.clear();
            if (j.contains("modeStats") && j["modeStats"].is_object()) {
                for (auto it = j["modeStats"].begin(); it != j["modeStats"].end(); ++it) {
                    if (!it.value().is_object()) continue;
                    OnlineModeStatEntry ms;
                    ms.modeId = it.key();
                    ms.matches = it.value().value("matches", uint32_t{0});
                    ms.wins = it.value().value("wins", uint32_t{0});
                    ms.kills = it.value().value("kills", uint32_t{0});
                    ms.deaths = it.value().value("deaths", uint32_t{0});
                    m_profile.modeStats.push_back(std::move(ms));
                }
            }
            m_profile.weaponStats.clear();
            if (j.contains("weaponStats") && j["weaponStats"].is_object()) {
                for (auto it = j["weaponStats"].begin(); it != j["weaponStats"].end(); ++it) {
                    if (!it.value().is_object()) continue;
                    OnlineWeaponStatEntry ws;
                    ws.weaponId = it.key();
                    ws.kills = it.value().value("kills", uint32_t{0});
                    ws.headshots = it.value().value("headshots", uint32_t{0});
                    ws.damage = it.value().value("damage", uint64_t{0});
                    m_profile.weaponStats.push_back(std::move(ws));
                }
            }
            m_profile.friends.clear();
            if (j.contains("friendDetails") && j["friendDetails"].is_array()) {
                for (const auto& fd : j["friendDetails"]) {
                    OnlineFriendEntry fe;
                    fe.accountId = fd.value("accountId", std::string{});
                    fe.displayName = fd.value("displayName", fe.accountId);
                    fe.level = fd.value("level", uint32_t{1});
                    fe.mmr = fd.value("mmr", uint32_t{1000});
                    m_profile.friends.push_back(std::move(fe));
                }
            }
            m_profile.loaded = true;
        } catch (...) {
        }
    }, {}, 4000);
}

void BackendClient::AddFriendByUsername(const std::string& friendUsername) {
    if (!m_auth.authenticated || m_auth.accountId.empty()) {
        m_profile.friendStatusError = true;
        m_profile.friendStatusMessage = "Sign in to add friends.";
        return;
    }
    if (friendUsername.empty()) {
        m_profile.friendStatusError = true;
        m_profile.friendStatusMessage = "Enter a friend username.";
        return;
    }
    nlohmann::json body;
    body["username"] = friendUsername;
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/profiles/" + m_auth.accountId + "/friends");
    m_http.PostJsonAsync(url, body.dump(), [this, friendUsername](engine::networking::HttpResponse resp) {
        if (!resp.Ok()) {
            m_profile.friendStatusError = true;
            m_profile.friendStatusMessage = ExtractBackendError(resp, "Could not add friend");
            return;
        }
        m_profile.friendStatusError = false;
        m_profile.friendStatusMessage = "Added " + friendUsername;
        FetchProfile();
    }, {}, 4000);
}

void BackendClient::FetchLeaderboard(bool sortByMmr) {
    if (m_leaderboardLoading) {
        return;
    }
    m_leaderboardLoading = true;
    m_statsFetchedOnce = true;
    m_statsError.clear();
    const std::string path = sortByMmr ? "/statistics/leaderboard?sort=mmr" : "/statistics/leaderboard";
    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, path);
    m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
        m_leaderboardLoading = false;
        if (!resp.Ok()) {
            m_statsError = ExtractBackendError(resp, "Failed to load leaderboard");
            return;
        }
        try {
            const auto arr = nlohmann::json::parse(resp.body);
            if (!arr.is_array()) return;
            std::vector<OnlineLeaderboardEntry> next;
            next.reserve(arr.size());
            for (const auto& item : arr) {
                OnlineLeaderboardEntry e;
                e.accountId = item.value("accountId", std::string{});
                e.displayName = item.value("displayName", e.accountId);
                e.mmr = item.value("mmr", uint32_t{1000});
                e.rankTier = item.value("rankTier", std::string{"Silver"});
                e.kills = item.value("kills", uint32_t{0});
                e.deaths = item.value("deaths", uint32_t{0});
                e.wins = item.value("wins", uint32_t{0});
                e.matchesPlayed = item.value("matchesPlayed", uint32_t{0});
                e.score = item.value("score", uint32_t{0});
                e.winStreak = item.value("winStreak", uint32_t{0});
                e.kdRatio = item.value("kdRatio", 0.0);
                next.push_back(std::move(e));
            }
            m_leaderboard = std::move(next);
        } catch (const std::exception& e) {
            m_statsError = std::string("Invalid leaderboard payload: ") + e.what();
        }
    }, {}, 4000);
}

void BackendClient::FetchRecentMatches() {
    if (m_matchesLoading) {
        return;
    }
    m_matchesLoading = true;
    m_statsFetchedOnce = true;
    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/statistics/matches");
    m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
        m_matchesLoading = false;
        if (!resp.Ok()) {
            if (m_statsError.empty()) {
                m_statsError = ExtractBackendError(resp, "Failed to load match history");
            }
            return;
        }
        try {
            const auto arr = nlohmann::json::parse(resp.body);
            if (!arr.is_array()) return;
            std::vector<OnlineMatchSummary> next;
            next.reserve(arr.size());
            for (const auto& item : arr) {
                OnlineMatchSummary m;
                m.matchId = item.value("matchId", std::string{});
                m.modeId = item.value("modeId", std::string{});
                m.mapId = item.value("mapId", std::string{});
                m.queueType = item.value("queueType", std::string{"casual"});
                m.recordedAt = item.value("recordedAt", std::string{});
                m.participantCount = item.value("participantCount", uint32_t{0});
                m.topScorer = item.value("topScorer", std::string{});
                next.push_back(std::move(m));
            }
            m_recentMatches = std::move(next);
        } catch (const std::exception& e) {
            if (m_statsError.empty()) {
                m_statsError = std::string("Invalid match history payload: ") + e.what();
            }
        }
    }, {}, 4000);
}

void BackendClient::FetchAntiCheatReports() {
    if (m_antiCheatLoading) {
        return;
    }
    m_antiCheatLoading = true;
    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/statistics/anticheat-reports");
    m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
        m_antiCheatLoading = false;
        if (!resp.Ok()) {
            m_antiCheatStatus = ExtractBackendError(resp, "Failed to load anti-cheat reports");
            return;
        }
        try {
            detail::ApplyAntiCheatReportsJson(nlohmann::json::parse(resp.body), m_antiCheatReports);
            m_antiCheatStatus = m_antiCheatReports.empty()
                ? "No flagged replay reports recorded."
                : ("Loaded " + std::to_string(m_antiCheatReports.size()) + " anti-cheat report(s).");
        } catch (const std::exception& e) {
            m_antiCheatStatus = std::string("Invalid anti-cheat payload: ") + e.what();
        }
    }, {}, 4000);
}

void BackendClient::ReviewAntiCheatReport(
    const std::string& reportId,
    const std::string& decision,
    const std::string& note) {
    if (reportId.empty() || !m_auth.authenticated) {
        m_antiCheatStatus = "Sign in to submit anti-cheat replay decisions.";
        return;
    }
    nlohmann::json body;
    body["decision"] = decision;
    body["reviewedBy"] = m_auth.username;
    if (!note.empty()) {
        body["note"] = note;
    }
    std::vector<std::pair<std::string, std::string>> headers;
    if (!m_auth.token.empty()) {
        headers.emplace_back("Authorization", "Bearer " + m_auth.token);
    }
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/statistics/anticheat-reports/" + reportId + "/review");
    m_http.PostJsonAsync(url, body.dump(), [this, decision](engine::networking::HttpResponse resp) {
        if (!resp.Ok()) {
            m_antiCheatStatus = ExtractBackendError(resp, "Review update failed");
            return;
        }
        m_antiCheatStatus = "Report marked: " + decision;
        FetchAntiCheatReports();
    }, std::move(headers), 4000);
}

void BackendClient::RefreshAllOnlineData() {
    FetchLeaderboard();
    FetchRecentMatches();
    FetchAntiCheatReports();
    if (m_auth.authenticated) {
        FetchProfile();
    }
}


} // namespace game::network
