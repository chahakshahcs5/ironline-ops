#pragma once

#include "network/BackendClient.hpp"

#include <algorithm>
#include <string>
#include <nlohmann/json.hpp>

namespace game::network::detail {

inline std::string ExtractBackendError(const engine::networking::HttpResponse& resp, const char* fallback) {
    if (!resp.error.empty()) {
        return resp.error;
    }
    if (!resp.body.empty()) {
        try {
            const auto j = nlohmann::json::parse(resp.body);
            if (j.contains("message")) {
                if (j["message"].is_string()) {
                    return j["message"].get<std::string>();
                }
                if (j["message"].is_array() && !j["message"].empty() && j["message"][0].is_string()) {
                    return j["message"][0].get<std::string>();
                }
            }
        } catch (...) {
        }
    }
    if (resp.statusCode > 0) {
        return std::string(fallback) + " (HTTP " + std::to_string(resp.statusCode) + ")";
    }
    return fallback;
}


inline std::string NormalizeBaseUrl(std::string url) {
    while (!url.empty() && (url.back() == ' ' || url.back() == '\t' || url.back() == '/')) {
        url.pop_back();
    }
    size_t start = 0;
    while (start < url.size() && (url[start] == ' ' || url[start] == '\t')) {
        ++start;
    }
    url = url.substr(start);
    return url.empty() ? std::string("http://127.0.0.1:3000") : url;
}


inline void ApplyRoomJson(const nlohmann::json& j, OnlineRoomAssignment& out) {
    out.assigned = true;
    out.roomId = j.value("roomId", std::string{});
    out.modeId = j.value("modeId", std::string{"tdm"});
    out.queueType = j.value("queueType", std::string{"casual"});
    out.region = j.value("region", std::string{"global"});
    out.mapConfigPath = j.value("mapConfigPath", std::string{"maps/training_compound.json"});
    out.serverId = j.value("serverId", std::string{});
    out.serverHost = j.value("serverHost", std::string{"127.0.0.1"});
    out.serverPort = static_cast<uint16_t>(std::clamp(j.value("serverPort", 7777), 1, 65535));
    out.players.clear();
    if (j.contains("players") && j["players"].is_array()) {
        for (const auto& p : j["players"]) {
            if (p.is_string()) out.players.push_back(p.get<std::string>());
        }
    }
    out.teamAssignments.clear();
    if (j.contains("teamAssignments") && j["teamAssignments"].is_object()) {
        for (auto it = j["teamAssignments"].begin(); it != j["teamAssignments"].end(); ++it) {
            if (it.value().is_number_integer()) {
                out.teamAssignments.emplace_back(
                    it.key(),
                    static_cast<uint8_t>(std::clamp(it.value().get<int>(), 0, 1)));
            }
        }
    }
}


inline void ApplyPartyJson(const nlohmann::json& j, OnlinePartyState& out) {
    out.inParty = true;
    out.partyId = j.value("partyId", std::string{});
    out.leaderAccountId = j.value("leaderAccountId", std::string{});
    out.modeId = j.value("modeId", std::string{"tdm"});
    out.queueType = j.value("queueType", std::string{"casual"});
    out.region = j.value("region", std::string{"global"});
    out.activeTicketId = j.value("activeTicketId", std::string{});
    out.members.clear();
    if (j.contains("members") && j["members"].is_array()) {
        for (const auto& m : j["members"]) {
            OnlinePartyMember pm;
            pm.accountId = m.value("accountId", std::string{});
            pm.displayName = m.value("displayName", pm.accountId);
            pm.mmr = m.value("mmr", uint32_t{1000});
            pm.ready = m.value("ready", true);
            out.members.push_back(std::move(pm));
        }
    }
    out.chat.clear();
    if (j.contains("chat") && j["chat"].is_array()) {
        for (const auto& cm : j["chat"]) {
            OnlinePartyChatMessage msg;
            msg.senderId = cm.value("senderId", std::string{});
            msg.senderName = cm.value("senderName", msg.senderId);
            msg.text = cm.value("text", std::string{});
            if (!msg.text.empty()) {
                out.chat.push_back(std::move(msg));
            }
        }
    }
}

inline void ApplyAntiCheatReportsJson(const nlohmann::json& arr, std::vector<OnlineAntiCheatReport>& out) {
    out.clear();
    if (!arr.is_array()) return;
    for (const auto& item : arr) {
        OnlineAntiCheatReport r;
        r.reportId = item.value("reportId", std::string{});
        r.matchId = item.value("matchId", std::string{});
        r.modeId = item.value("modeId", std::string{});
        r.mapId = item.value("mapId", std::string{});
        r.createdAt = item.value("createdAt", std::string{});
        r.totalEvents = item.value("totalEvents", uint32_t{0});
        r.warningCount = item.value("warningCount", uint32_t{0});
        r.criticalCount = item.value("criticalCount", uint32_t{0});
        r.reviewStatus = item.value("reviewStatus", std::string{"pending"});
        r.reviewedBy = item.value("reviewedBy", std::string{});
        r.reviewNote = item.value("reviewNote", std::string{});
        if (item.contains("replayFrames") && item["replayFrames"].is_array()) {
            r.replayFrameCount = static_cast<uint32_t>(item["replayFrames"].size());
        }
        if (item.contains("suspects") && item["suspects"].is_array()) {
            for (const auto& s : item["suspects"]) {
                OnlineAntiCheatSuspect sp;
                sp.actorId = s.value("actorId", uint32_t{0});
                sp.accountId = s.value("accountId", std::string{});
                sp.displayName = s.value("displayName", sp.accountId);
                sp.warningCount = s.value("warningCount", uint32_t{0});
                sp.criticalCount = s.value("criticalCount", uint32_t{0});
                sp.riskScore = s.value("riskScore", uint32_t{0});
                if (s.contains("categories") && s["categories"].is_array()) {
                    for (const auto& c : s["categories"]) {
                        if (c.is_string()) sp.categories.push_back(c.get<std::string>());
                    }
                }
                r.suspects.push_back(std::move(sp));
            }
        }
        out.push_back(std::move(r));
    }
}


} // namespace game::network::detail
