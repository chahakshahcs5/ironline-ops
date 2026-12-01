#include "gameplay/game_modes/ServerMatchSession.hpp"
#include "server_match/ServerMatchHelpers.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <nlohmann/json.hpp>

namespace gameplay::game_modes {

using detail::GenerateMatchUuid;

std::string ServerMatchSession::BuildMatchResultJson() const {
    nlohmann::json report;
    report["matchId"] = m_matchId.empty() ? GenerateMatchUuid() : m_matchId;
    report["modeId"] = m_mode.id;
    report["mapId"] = m_mapConfig.displayName;
    report["queueType"] = (m_config.queueType == "ranked") ? "ranked" : "casual";
    nlohmann::json participants = nlohmann::json::array();

    const auto& actors = m_sim.Actors();
    const int32_t winTeam = m_sim.WinningTeam();
    uint32_t topFfaScore = 0;
    uint32_t topFfaKills = 0;
    if (!m_mode.teamBased) {
        for (const auto& a : actors) {
            if (a->score > topFfaScore || (a->score == topFfaScore && a->kills > topFfaKills)) {
                topFfaScore = a->score;
                topFfaKills = a->kills;
            }
        }
        for (const auto& d : m_disconnectedParticipants) {
            if (d.score > topFfaScore || (d.score == topFfaScore && d.kills > topFfaKills)) {
                topFfaScore = d.score;
                topFfaKills = d.kills;
            }
        }
    }

    auto appendParticipant = [&](const std::string& accountId, const std::string& displayName,
                                 uint8_t teamId, uint32_t kills, uint32_t deaths, uint32_t score) {
        const bool won = m_mode.teamBased
            ? (winTeam >= 0 && static_cast<int32_t>(teamId) == winTeam)
            : (score > 0 && score == topFfaScore && kills == topFfaKills);
        nlohmann::json item;
        item["accountId"] = accountId;
        item["displayName"] = displayName;
        item["kills"] = kills;
        item["deaths"] = deaths;
        item["score"] = score;
        item["won"] = won;
        participants.push_back(std::move(item));
    };

    for (const auto& a : actors) {
        if (a->isBot && !m_config.reportBotsInStats) continue;
        std::string accId;
        if (!a->isBot) {
            for (const auto& [pid, cs] : m_clients) {
                (void)pid;
                if (cs.actorId == a->actorId && !cs.accountId.empty()) {
                    accId = cs.accountId;
                    break;
                }
            }
        }
        if (accId.empty()) {
            accId = (a->isBot ? "bot:" : "guest:") + a->combat.displayName;
        }
        appendParticipant(accId, a->combat.displayName, a->teamId, a->kills, a->deaths, a->score);
    }

    for (const auto& d : m_disconnectedParticipants) {
        const std::string accId = d.accountId.empty() ? ("guest:" + d.displayName) : d.accountId;
        appendParticipant(accId, d.displayName, d.teamId, d.kills, d.deaths, d.score);
    }

    report["participants"] = std::move(participants);
    return report.dump();
}

void ServerMatchSession::SubmitMatchResultAsync() {
    if (m_matchReported) return;
    m_matchReported = true;
    if (m_config.backendUrl.empty()) return;

    const std::string payload = BuildMatchResultJson();
    try {
        const auto parsed = nlohmann::json::parse(payload);
        if (!parsed.contains("participants") || parsed["participants"].empty()) {
            ENGINE_INFO("ServerMatchSession: match '{}' finished with no reportable participants; skipping backend POST.", m_matchId);
            return;
        }
    } catch (...) {
        return;
    }

    const std::string url = engine::networking::HttpClient::JoinUrl(m_config.backendUrl, "/statistics/match-results");
    const std::vector<std::pair<std::string, std::string>> headers = {
        {"x-server-secret", m_config.serverSecret}
    };
    const std::string matchIdCopy = m_matchId;
    m_httpClient.PostJsonAsync(url, payload, [matchIdCopy](engine::networking::HttpResponse resp) {
        if (resp.Ok()) {
            ENGINE_INFO("ServerMatchSession: submitted match '{}' results to backend (HTTP {}).", matchIdCopy, resp.statusCode);
        } else {
            ENGINE_WARN("ServerMatchSession: failed to submit match '{}' results (HTTP {}, err='{}'): {}",
                matchIdCopy, resp.statusCode, resp.error, resp.body);
        }
    }, headers, 5000);
}

std::string ServerMatchSession::BuildAntiCheatReportJson() const {
    nlohmann::json report;
    report["matchId"] = m_matchId.empty() ? GenerateMatchUuid() : m_matchId;
    report["modeId"] = m_mode.id;
    report["mapId"] = m_mapConfig.displayName;

    uint32_t warningCount = 0;
    uint32_t criticalCount = 0;
    struct SuspectAccum {
        uint32_t actorId = 0;
        std::string accountId;
        std::string displayName;
        uint32_t warnings = 0;
        uint32_t criticals = 0;
        std::vector<std::string> categories;
    };
    std::unordered_map<uint32_t, SuspectAccum> suspectMap;
    nlohmann::json eventsArr = nlohmann::json::array();

    for (const auto& ev : m_auditLogs) {
        if (ev.severity == engine::core::AuditSeverity::Info) {
            continue;
        }
        const bool isCrit = (ev.severity == engine::core::AuditSeverity::Critical);
        if (isCrit) ++criticalCount;
        else ++warningCount;

        std::string accountId;
        std::string displayName = (ev.actorId > 0) ? ("Actor-" + std::to_string(ev.actorId)) : "Unknown";
        for (const auto& [pid, cs] : m_clients) {
            if (pid == ev.peerId || (ev.actorId > 0 && cs.actorId == ev.actorId)) {
                accountId = cs.accountId;
                break;
            }
        }
        if (const SimActor* actor = (ev.actorId > 0) ? m_sim.FindActor(ev.actorId) : nullptr) {
            displayName = actor->combat.displayName;
        }
        if (accountId.empty()) {
            accountId = "guest:" + displayName;
        }

        if (eventsArr.size() < 120u) {
            eventsArr.push_back({
                {"serverTick", ev.serverTick},
                {"peerId", ev.peerId},
                {"actorId", ev.actorId},
                {"accountId", accountId},
                {"severity", isCrit ? "critical" : "warning"},
                {"category", ev.category},
                {"detail", ev.detail},
            });
        }

        auto& s = suspectMap[ev.actorId];
        s.actorId = ev.actorId;
        s.accountId = accountId;
        s.displayName = displayName;
        if (isCrit) ++s.criticals;
        else ++s.warnings;
        if (std::find(s.categories.begin(), s.categories.end(), ev.category) == s.categories.end()) {
            s.categories.push_back(ev.category);
        }
    }

    nlohmann::json suspectsArr = nlohmann::json::array();
    for (const auto& [aid, s] : suspectMap) {
        (void)aid;
        const uint32_t risk = std::min(100u, s.warnings * 12u + s.criticals * 40u);
        suspectsArr.push_back({
            {"actorId", s.actorId},
            {"accountId", s.accountId},
            {"displayName", s.displayName},
            {"warningCount", s.warnings},
            {"criticalCount", s.criticals},
            {"riskScore", risk},
            {"categories", s.categories},
        });
    }

    nlohmann::json framesArr = nlohmann::json::array();
    for (const auto& rf : m_auditReplayFrames) {
        nlohmann::json actorsArr = nlohmann::json::array();
        for (const auto& a : rf.actors) {
            actorsArr.push_back({
                {"actorId", a.actorId},
                {"teamId", a.teamId},
                {"alive", a.alive},
                {"pos", {a.position.x, a.position.y, a.position.z}},
                {"yaw", a.yawDeg},
                {"pitch", a.pitchDeg},
            });
        }
        framesArr.push_back({
            {"tick", rf.simTick},
            {"actors", std::move(actorsArr)},
        });
    }

    report["totalEvents"] = warningCount + criticalCount;
    report["warningCount"] = warningCount;
    report["criticalCount"] = criticalCount;
    report["suspects"] = std::move(suspectsArr);
    report["events"] = std::move(eventsArr);
    report["replayFrames"] = std::move(framesArr);
    return report.dump();
}

void ServerMatchSession::SubmitAntiCheatReportAsync() {
    if (m_antiCheatReported || m_config.backendUrl.empty()) {
        return;
    }
    const bool hasAlerts = std::any_of(m_auditLogs.begin(), m_auditLogs.end(), [](const ServerAuditEntry& e) {
        return e.severity != engine::core::AuditSeverity::Info;
    });
    if (!hasAlerts) {
        return;
    }
    m_antiCheatReported = true;
    const std::string payload = BuildAntiCheatReportJson();
    const std::string url = engine::networking::HttpClient::JoinUrl(m_config.backendUrl, "/statistics/anticheat-reports");
    const std::vector<std::pair<std::string, std::string>> headers = {
        {"x-server-secret", m_config.serverSecret}
    };
    const std::string matchIdCopy = m_matchId;
    m_httpClient.PostJsonAsync(url, payload, [matchIdCopy](engine::networking::HttpResponse resp) {
        if (resp.Ok()) {
            ENGINE_INFO("ServerMatchSession: uploaded anti-cheat audit & replay report for match '{}'.", matchIdCopy);
        } else {
            ENGINE_WARN("ServerMatchSession: failed anti-cheat upload (HTTP {}): {}", resp.statusCode, resp.error);
        }
    }, headers, 5000);
}

void ServerMatchSession::AccumulateSimulationEvents() {
    for (const auto& v : m_sim.DrainVfxEvents()) {
        if (m_pendingVfx.size() >= 48) {
            m_pendingVfx.erase(m_pendingVfx.begin());
        }
        engine::networking::NetVfxEvent nv;
        nv.type = static_cast<uint8_t>(v.type);
        nv.weaponCategory = static_cast<uint8_t>(v.weaponCategory);
        nv.headshot = v.headshot;
        nv.silenced = v.silenced;
        nv.armorHit = v.armorHit;
        nv.surfaceType = v.surfaceType;
        nv.ammoKind = v.ammoKind;
        nv.actorId = v.actorId;
        nv.start = v.start;
        nv.end = v.end;
        nv.incomingDir = v.incomingDir;
        nv.radius = v.radius;
        m_pendingVfx.push_back(nv);
    }

    for (const auto& a : m_sim.DrainAudioEvents()) {
        if (m_pendingAudio.size() >= 48) {
            m_pendingAudio.erase(m_pendingAudio.begin());
        }
        engine::networking::NetAudioEvent na;
        na.type = static_cast<uint8_t>(a.type);
        na.weaponCategory = static_cast<uint8_t>(a.weaponCategory);
        na.surfaceType = a.surfaceType;
        na.silenced = a.silenced;
        na.actorId = a.actorId;
        na.position = a.position;
        m_pendingAudio.push_back(na);
    }

    for (auto& [peerId, client] : m_clients) {
        (void)peerId;
        if (!client.welcomed) continue;
        SimActor* actor = m_sim.FindActor(client.actorId);
        if (!actor) continue;

        auto& fb = client.pendingFeedback;
        fb.recoilPitchDeg += actor->pendingRecoilPitch;
        fb.recoilYawDeg += actor->pendingRecoilYaw;
        actor->pendingRecoilPitch = 0.0f;
        actor->pendingRecoilYaw = 0.0f;

        fb.shotShake = fb.shotShake || actor->pendingShotShake;
        actor->pendingShotShake = false;

        fb.killImpact = fb.killImpact || actor->pendingKillImpact;
        actor->pendingKillImpact = false;

        fb.landingImpact = std::max(fb.landingImpact, actor->pendingLandingImpact);
        actor->pendingLandingImpact = 0.0f;

        if (actor->hitNoticeSeq != client.lastSentHitSeq) {
            client.lastSentHitSeq = actor->hitNoticeSeq;
            fb.hasHitNotice = true;
            fb.hitDamage = actor->lastHitNotice.damage;
            fb.hitDistance = actor->lastHitNotice.distance;
            fb.hitHeadshot = actor->lastHitNotice.headshot;
            fb.hitArmorBroken = actor->lastHitNotice.armorBroken;
            fb.hitKilled = actor->lastHitNotice.killed;
        }
        if (actor->pickupNoticeSeq != client.lastSentPickupSeq) {
            client.lastSentPickupSeq = actor->pickupNoticeSeq;
            fb.hasPickupNotice = true;
            fb.pickupNoticeKind = static_cast<uint8_t>(actor->lastPickupNotice.kind);
            fb.pickupNoticeText = actor->lastPickupNotice.text;
        }
        for (const auto& pop : actor->damagePopups) {
            if (pop.id > client.lastSentPopupId && fb.newPopups.size() < 24) {
                client.lastSentPopupId = pop.id;
                fb.newPopups.push_back(engine::networking::NetDamagePopup{
                    pop.worldPos, pop.damage, pop.headshot, pop.armorBroken, pop.killed
                });
            }
        }
    }
}

void ServerMatchSession::Tick(float fixedDt) {
    ++m_serverTick;
    m_httpClient.PollCallbacks();
    PollNetwork(fixedDt);

    if (m_sim.Phase() == MatchPhase::InProgress) {
        m_sim.Step(fixedDt);

        for (const auto& [peerId, client] : m_clients) {
            if (!client.welcomed) continue;
            if (SimActor* actor = m_sim.FindActor(client.actorId); actor && actor->combat.alive) {
                const glm::vec3 p = actor->controller.Position();
                constexpr float kBoundsMargin = 12.0f;
                const bool outOfBounds =
                    p.x < m_mapConfig.boundsMin.x - kBoundsMargin || p.x > m_mapConfig.boundsMax.x + kBoundsMargin ||
                    p.y < m_mapConfig.boundsMin.y - 16.0f || p.y > m_mapConfig.boundsMax.y + 32.0f ||
                    p.z < m_mapConfig.boundsMin.z - kBoundsMargin || p.z > m_mapConfig.boundsMax.z + kBoundsMargin;
                if (outOfBounds) {
                    RecordAuditEvent(peerId, actor->actorId, engine::core::AuditSeverity::Warning,
                        "OutOfBoundsAnomaly", "Clamped actor back to safe arena spawn");
                    if (!m_mapConfig.spawnPoints.empty()) {
                        actor->controller.SetPosition(m_mapConfig.spawnPoints.front().position);
                    } else {
                        actor->controller.SetPosition(glm::vec3(0.0f, 0.2f, 0.0f));
                    }
                }
            }
        }

        AccumulateSimulationEvents();

        if ((m_serverTick % 3u) == 0u) {
            ReplayFrame rf;
            rf.simTick = m_serverTick;
            for (const auto& a : m_sim.Actors()) {
                ReplayActorPose rp;
                rp.actorId = a->actorId;
                rp.teamId = a->teamId;
                rp.alive = a->combat.alive;
                rp.isCrouching = a->controller.IsCrouching();
                rp.isProne = a->controller.IsProne();
                rp.position = a->controller.Position();
                rp.yawDeg = a->controller.YawDeg();
                rp.pitchDeg = a->controller.PitchDeg();
                rf.actors.push_back(rp);
            }
            m_auditReplayFrames.push_back(std::move(rf));
            while (m_auditReplayFrames.size() > 60) {
                m_auditReplayFrames.pop_front();
            }
        }

        if (m_sim.Phase() == MatchPhase::Finished && !m_matchReported) {
            SubmitMatchResultAsync();
            SubmitAntiCheatReportAsync();
        }
    }

    const uint32_t snapInterval = std::max(1u, m_config.tickRateHz / std::max(1u, m_config.snapshotRateHz));
    if (m_serverTick % snapInterval == 0) {
        BroadcastSnapshots();
    }
}

} // namespace gameplay::game_modes
