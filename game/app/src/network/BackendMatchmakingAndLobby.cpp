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

void BackendClient::PingSingleRegion(const std::string& region) {
    const auto started = std::chrono::steady_clock::now();
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/matchmaking/ping?region=" + region);
    m_http.GetAsync(url, [this, region, started](engine::networking::HttpResponse resp) {
        if (!resp.Ok()) return;
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - started).count();
        for (auto& r : m_regions) {
            if (r.region == region) {
                r.pingMs = static_cast<int>(std::max<long long>(1, elapsedMs));
                break;
            }
        }
    }, {}, 2500);
}

void BackendClient::MeasureRegionLatencies() {
    m_regionsMeasuredOnce = true;
    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/matchmaking/regions");
    m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
        if (resp.Ok()) {
            try {
                const auto arr = nlohmann::json::parse(resp.body);
                if (arr.is_array() && !arr.empty()) {
                    std::vector<OnlineRegionInfo> next;
                    for (const auto& item : arr) {
                        OnlineRegionInfo ri;
                        ri.region = item.value("region", std::string{"global"});
                        ri.availableServers = item.value("availableServers", uint32_t{0});
                        for (const auto& prev : m_regions) {
                            if (prev.region == ri.region) {
                                ri.pingMs = prev.pingMs;
                                break;
                            }
                        }
                        next.push_back(std::move(ri));
                    }
                    m_regions = std::move(next);
                }
            } catch (...) {
            }
        }
        for (const auto& r : m_regions) {
            PingSingleRegion(r.region);
        }
    }, {}, 3000);
}

void BackendClient::CreateParty(
    const std::string& fallbackActorId,
    const std::string& displayName,
    const std::string& modeId,
    const std::string& region,
    const std::string& queueType) {
    if (m_party.requestInFlight) return;
    m_party.requestInFlight = true;
    m_party.isError = false;
    m_party.statusMessage = "Creating party...";

    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    body["displayName"] = m_auth.authenticated ? m_auth.username : displayName;
    body["mmr"] = EffectiveMmr();
    body["modeId"] = modeId;
    body["region"] = region;
    body["queueType"] = (queueType == "ranked") ? "ranked" : "casual";

    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/matchmaking/parties");
    m_http.PostJsonAsync(url, body.dump(), [this](engine::networking::HttpResponse resp) {
        m_party.requestInFlight = false;
        if (!resp.Ok()) {
            m_party.isError = true;
            m_party.statusMessage = ExtractBackendError(resp, "Failed to create party");
            return;
        }
        try {
            ApplyPartyJson(nlohmann::json::parse(resp.body), m_party);
            m_party.isError = false;
            m_party.statusMessage = "Party created (" + m_party.partyId + ")";
        } catch (...) {
            m_party.isError = true;
            m_party.statusMessage = "Invalid party payload";
        }
    }, {}, 4000);
}

void BackendClient::JoinParty(
    const std::string& partyId,
    const std::string& fallbackActorId,
    const std::string& displayName) {
    if (m_party.requestInFlight || partyId.empty()) return;
    m_party.requestInFlight = true;
    m_party.isError = false;
    m_party.statusMessage = "Joining party...";

    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    body["displayName"] = m_auth.authenticated ? m_auth.username : displayName;
    body["mmr"] = EffectiveMmr();

    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/matchmaking/parties/" + partyId + "/join");
    m_http.PostJsonAsync(url, body.dump(), [this](engine::networking::HttpResponse resp) {
        m_party.requestInFlight = false;
        if (!resp.Ok()) {
            m_party.isError = true;
            m_party.statusMessage = ExtractBackendError(resp, "Failed to join party");
            return;
        }
        try {
            ApplyPartyJson(nlohmann::json::parse(resp.body), m_party);
            m_party.isError = false;
            m_party.statusMessage = "Joined party " + m_party.partyId;
        } catch (...) {
            m_party.isError = true;
            m_party.statusMessage = "Invalid party payload";
        }
    }, {}, 4000);
}

void BackendClient::LeaveParty(const std::string& fallbackActorId) {
    if (!m_party.inParty || m_party.partyId.empty()) return;
    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/matchmaking/parties/" + m_party.partyId + "/leave");
    m_http.PostJsonAsync(url, body.dump(), [](engine::networking::HttpResponse) {}, {}, 3000);
    m_party = OnlinePartyState{};
    m_party.statusMessage = "Left party";
}

void BackendClient::PostPartyAction(const std::string& subPath, const std::string& jsonBody, const char* fallbackErr) {
    if (!m_party.inParty || m_party.partyId.empty()) return;
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/matchmaking/parties/" + m_party.partyId + subPath);
    m_http.PostJsonAsync(url, jsonBody, [this, fallbackErr](engine::networking::HttpResponse resp) {
        if (!resp.Ok()) {
            m_party.isError = true;
            m_party.statusMessage = ExtractBackendError(resp, fallbackErr);
            return;
        }
        try {
            ApplyPartyJson(nlohmann::json::parse(resp.body), m_party);
            m_party.isError = false;
        } catch (...) {
        }
    }, {}, 3000);
}

void BackendClient::SetPartyReady(const std::string& fallbackActorId, bool ready) {
    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    body["ready"] = ready;
    PostPartyAction("/ready", body.dump(), "Failed to toggle party ready state");
}

void BackendClient::UpdatePartySettings(
    const std::string& fallbackActorId,
    const std::string& modeId,
    const std::string& region,
    const std::string& queueType) {
    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    body["modeId"] = modeId;
    body["region"] = region;
    body["queueType"] = (queueType == "ranked") ? "ranked" : "casual";
    PostPartyAction("/settings", body.dump(), "Failed to update party settings");
}

void BackendClient::SendPartyChat(const std::string& fallbackActorId, const std::string& displayName, const std::string& text) {
    if (text.empty()) return;
    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    body["displayName"] = m_auth.authenticated ? m_auth.username : displayName;
    body["text"] = text;
    PostPartyAction("/chat", body.dump(), "Failed to send party chat");
}

void BackendClient::KickPartyMember(const std::string& fallbackActorId, const std::string& targetAccountId) {
    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    body["targetAccountId"] = targetAccountId;
    PostPartyAction("/kick", body.dump(), "Failed to kick party member");
}

void BackendClient::RefreshParty() {
    if (!m_party.inParty || m_party.partyId.empty() || m_party.requestInFlight) return;
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/matchmaking/parties/" + m_party.partyId);
    m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
        if (resp.statusCode == 404) {
            m_party = OnlinePartyState{};
            return;
        }
        if (!resp.Ok()) return;
        try {
            const auto j = nlohmann::json::parse(resp.body);
            if (j.contains("party") && j["party"].is_object()) {
                ApplyPartyJson(j["party"], m_party);
            }
            if (j.contains("assignment") && j["assignment"].is_object()) {
                ApplyRoomJson(j["assignment"], m_assignedRoom);
                m_matchmaking.queued = false;
                m_matchmaking.statusMessage = "Match found!";
            }
        } catch (...) {
        }
    }, {}, 3000);
}

void BackendClient::EnqueueMatchmaking(
    const std::string& fallbackActorId,
    const std::string& modeId,
    const std::string& region,
    const std::string& queueType) {
    if (m_matchmaking.requestInFlight) return;
    m_matchmaking.requestInFlight = true;
    m_matchmaking.isError = false;
    m_matchmaking.modeId = modeId;
    m_matchmaking.queueType = (queueType == "ranked") ? "ranked" : "casual";
    m_matchmaking.region = region;
    m_matchmaking.statusMessage = (m_matchmaking.queueType == "ranked")
        ? "Joining Ranked ELO queue..."
        : "Joining matchmaking queue...";
    m_assignedRoom = OnlineRoomAssignment{};

    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    body["modeId"] = modeId;
    body["region"] = region;
    body["queueType"] = m_matchmaking.queueType;
    body["mmr"] = EffectiveMmr();
    if (m_party.inParty && !m_party.partyId.empty()) {
        body["partyId"] = m_party.partyId;
    }

    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/matchmaking/queue");
    m_http.PostJsonAsync(url, body.dump(), [this](engine::networking::HttpResponse resp) {
        m_matchmaking.requestInFlight = false;
        if (!resp.Ok()) {
            m_matchmaking.queued = false;
            m_matchmaking.isError = true;
            m_matchmaking.statusMessage = ExtractBackendError(resp, "Matchmaking queue failed");
            return;
        }
        try {
            const auto j = nlohmann::json::parse(resp.body);
            if (j.contains("ticket") && j["ticket"].is_object()) {
                m_matchmaking.ticketId = j["ticket"].value("ticketId", std::string{});
            }
            if (j.contains("assignment") && j["assignment"].is_object()) {
                ApplyRoomJson(j["assignment"], m_assignedRoom);
                m_matchmaking.queued = false;
                m_matchmaking.statusMessage = "Match found!";
            } else {
                m_matchmaking.queued = true;
                m_matchmaking.currentSearchWindowMmr = 100;
                m_matchmaking.statusMessage = "Searching (MMR +/-100)...";
            }
            if (m_party.inParty) {
                RefreshParty();
            }
        } catch (...) {
            m_matchmaking.isError = true;
            m_matchmaking.statusMessage = "Invalid matchmaking response";
        }
    }, {}, 4000);
}

void BackendClient::CancelMatchmaking() {
    if (!m_matchmaking.ticketId.empty()) {
        const std::string url = engine::networking::HttpClient::JoinUrl(
            m_baseUrl, "/matchmaking/queue/" + m_matchmaking.ticketId);
        engine::networking::HttpRequest req;
        req.method = "DELETE";
        req.url = url;
        req.timeoutMs = 3000;
        m_http.RequestAsync(req, [](engine::networking::HttpResponse) {});
    }
    m_matchmaking.queued = false;
    m_matchmaking.ticketId.clear();
    m_matchmaking.isError = false;
    m_matchmaking.statusMessage = "Queue cancelled";
}

void BackendClient::PollMatchmakingStatus() {
    if (m_matchmaking.queued && !m_matchmaking.ticketId.empty()) {
        const std::string url = engine::networking::HttpClient::JoinUrl(
            m_baseUrl, "/matchmaking/queue/" + m_matchmaking.ticketId);
        m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
            if (!resp.Ok()) return;
            try {
                const auto j = nlohmann::json::parse(resp.body);
                const std::string st = j.value("status", std::string{});
                if (st == "matched" && j.contains("assignment") && j["assignment"].is_object()) {
                    ApplyRoomJson(j["assignment"], m_assignedRoom);
                    m_matchmaking.queued = false;
                    m_matchmaking.statusMessage = "Match found!";
                } else if (st == "queued") {
                    m_matchmaking.currentSearchWindowMmr = j.value("searchWindowMmr", uint32_t{100});
                    m_matchmaking.statusMessage =
                        "Searching (MMR +/-" + std::to_string(m_matchmaking.currentSearchWindowMmr) + ")...";
                } else if (st == "expired") {
                    m_matchmaking.queued = false;
                    m_matchmaking.ticketId.clear();
                    m_matchmaking.isError = true;
                    m_matchmaking.statusMessage = "Queue timed out — retry.";
                }
            } catch (...) {
            }
        }, {}, 3000);
    }
    if (m_party.inParty && !m_party.partyId.empty()) {
        RefreshParty();
    }
}

void BackendClient::VoteRoomMap(const std::string& fallbackActorId, const std::string& mapConfigPath) {
    if (!m_assignedRoom.assigned || m_assignedRoom.roomId.empty()) return;
    nlohmann::json body;
    body["accountId"] = ResolveActorId(fallbackActorId);
    body["mapConfigPath"] = mapConfigPath;
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/matchmaking/rooms/" + m_assignedRoom.roomId + "/vote");
    m_http.PostJsonAsync(url, body.dump(), [this](engine::networking::HttpResponse resp) {
        if (!resp.Ok()) return;
        try {
            const auto j = nlohmann::json::parse(resp.body);
            m_assignedRoom.mapConfigPath = j.value("leadingMap", m_assignedRoom.mapConfigPath);
            m_assignedRoom.mapVoteTally.clear();
            if (j.contains("tally") && j["tally"].is_object()) {
                for (auto it = j["tally"].begin(); it != j["tally"].end(); ++it) {
                    m_assignedRoom.mapVoteTally.emplace_back(it.key(), it.value().get<uint32_t>());
                }
            }
        } catch (...) {
        }
    }, {}, 3000);
}

void BackendClient::ClearAssignedRoom() {
    m_assignedRoom = OnlineRoomAssignment{};
}

void BackendClient::FetchWeeklyMutators() {
    const std::string url = engine::networking::HttpClient::JoinUrl(m_baseUrl, "/matchmaking/mutators");
    m_http.GetAsync(url, [this](engine::networking::HttpResponse resp) {
        if (!resp.Ok()) return;
        try {
            const auto j = nlohmann::json::parse(resp.body);
            m_mutators.featuredId = j.value("featuredId", std::string{"standard"});
            m_mutators.playlistIds.clear();
            if (j.contains("playlists") && j["playlists"].is_array()) {
                for (const auto& p : j["playlists"]) {
                    const std::string pid = p.value("id", std::string{});
                    if (!pid.empty()) {
                        m_mutators.playlistIds.push_back(pid);
                    }
                }
            }
            m_mutators.loaded = true;
        } catch (...) {
        }
    }, {}, 3000);
}

void BackendClient::SyncContracts(
    uint32_t creditsBonus,
    uint64_t xpBonus,
    const std::vector<OnlineContractSyncEntry>& contracts) {
    if (!m_auth.authenticated || m_auth.accountId.empty()) {
        return;
    }
    nlohmann::json arr = nlohmann::json::array();
    for (const auto& c : contracts) {
        arr.push_back({
            {"id", c.id},
            {"progress", c.progress},
            {"completed", c.completed},
            {"claimed", c.claimed},
        });
    }
    nlohmann::json body;
    body["creditsBonus"] = creditsBonus;
    body["xpBonus"] = xpBonus;
    body["contracts"] = std::move(arr);

    std::vector<std::pair<std::string, std::string>> headers;
    if (!m_auth.token.empty()) {
        headers.emplace_back("Authorization", "Bearer " + m_auth.token);
    }
    const std::string url = engine::networking::HttpClient::JoinUrl(
        m_baseUrl, "/profiles/" + m_auth.accountId + "/contracts/sync");
    m_http.PostJsonAsync(url, body.dump(), [this](engine::networking::HttpResponse resp) {
        if (resp.Ok()) {
            FetchProfile();
        }
    }, std::move(headers), 4000);
}

void BackendClient::TickPeriodicPolling(float frameDt) {
    if (!m_matchmaking.queued && !m_party.inParty) {
        m_pollTimerSec = 0.0f;
        return;
    }
    m_pollTimerSec += frameDt;
    if (m_pollTimerSec >= 2.0f) {
        m_pollTimerSec = 0.0f;
        PollMatchmakingStatus();
    }
}

void BackendClient::Poll() {
    m_http.PollCallbacks();
}

void BackendClient::Shutdown() {
    m_http.Shutdown();
}

bool BackendClient::ConsumeAuthDirty() {
    const bool dirty = m_authDirty;
    m_authDirty = false;
    return dirty;
}

} // namespace game::network
