#include "gameplay/game_modes/TheaterReplay.hpp"

#include "engine/core/Config.hpp"
#include "engine/core/Log.hpp"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace gameplay::game_modes {

namespace {

float LerpAngleDeg(float aDeg, float bDeg, float t) {
    const float diff = std::fmod((bDeg - aDeg) + 540.0f, 360.0f) - 180.0f;
    return aDeg + diff * t;
}

const TheaterActorMeta* FindMeta(const std::vector<TheaterActorMeta>& actors, uint32_t actorId) {
    for (const auto& m : actors) {
        if (m.actorId == actorId) return &m;
    }
    return nullptr;
}

const TheaterActorSample* FindSample(const TheaterFrame& frame, uint32_t actorId) {
    for (const auto& a : frame.actors) {
        if (a.actorId == actorId) return &a;
    }
    return nullptr;
}

nlohmann::json Vec3ToJson(const glm::vec3& v) {
    return nlohmann::json::array({v.x, v.y, v.z});
}

nlohmann::json QuatToJson(const glm::quat& q) {
    return nlohmann::json::array({q.w, q.x, q.y, q.z});
}

glm::vec3 JsonToVec3(const nlohmann::json& j, const glm::vec3& fallback = glm::vec3(0.0f)) {
    if (!j.is_array() || j.size() < 3) return fallback;
    return glm::vec3(j[0].get<float>(), j[1].get<float>(), j[2].get<float>());
}

glm::quat JsonToQuat(const nlohmann::json& j) {
    if (!j.is_array() || j.size() < 4) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::normalize(glm::quat(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j[3].get<float>()));
}

} // namespace

void TheaterReplayClip::Clear() {
    matchId.clear();
    modeId = "tdm";
    mapConfigPath = "maps/training_compound.json";
    mapName = "Training Compound";
    recordedAt.clear();
    durationSec = 0.0f;
    totalTicks = 0;
    actors.clear();
    events.clear();
    frames.clear();
}

MatchSnapshot TheaterReplayClip::SampleAtTimeSec(float timeSec, uint32_t focusActorId) const {
    MatchSnapshot snap;
    snap.modeId = modeId;
    snap.mapName = mapName;
    snap.phase = MatchPhase::InProgress;
    snap.remainingTimeSeconds = std::max(0.0f, durationSec - std::max(0.0f, timeSec));
    if (frames.empty()) {
        return snap;
    }

    const float clampedTime = std::clamp(timeSec, frames.front().timeSec, frames.back().timeSec);
    size_t idxB = 0;
    while (idxB + 1 < frames.size() && frames[idxB].timeSec < clampedTime) {
        ++idxB;
    }
    const size_t idxA = (idxB > 0) ? (idxB - 1) : 0;
    const TheaterFrame& frameA = frames[idxA];
    const TheaterFrame& frameB = frames[idxB];
    const float dtSpan = frameB.timeSec - frameA.timeSec;
    const float alpha = (idxA == idxB || dtSpan <= 1e-5f)
        ? 0.0f
        : std::clamp((clampedTime - frameA.timeSec) / dtSpan, 0.0f, 1.0f);

    snap.actors.reserve(frameA.actors.size());

    for (const auto& sampleA : frameA.actors) {
        const TheaterActorSample* sampleB = FindSample(frameB, sampleA.actorId);
        const bool sameLife = sampleB && sampleA.alive == sampleB->alive &&
            glm::distance(sampleA.position, sampleB->position) < 4.5f;
        const TheaterActorSample& discrete = (sampleB && alpha >= 0.5f) ? *sampleB : sampleA;

        ActorSnapshot as;
        as.actorId = discrete.actorId;
        as.teamId = discrete.teamId;
        as.alive = discrete.alive;
        as.isLocalPlayer = (focusActorId != 0) ? (discrete.actorId == focusActorId) : discrete.isLocalPlayer;
        if (const auto* meta = FindMeta(actors, discrete.actorId)) {
            as.displayName = meta->displayName;
        } else {
            as.displayName = "OP-" + std::to_string(discrete.actorId);
        }
        as.health = discrete.health;
        as.maxHealth = std::max(1.0f, discrete.maxHealth);
        as.armor = discrete.armor;
        as.isCrouching = discrete.isCrouching;
        as.isProne = discrete.isProne;
        as.isSprinting = discrete.isSprinting;
        as.isFiring = discrete.isFiring;
        as.isReloading = discrete.isReloading;
        as.weaponCategory = discrete.weaponCategory;
        as.weaponModelPath = discrete.weaponModelPath;
        as.characterSkinIndex = discrete.characterSkinIndex;

        if (sameLife) {
            as.position = glm::mix(sampleA.position, sampleB->position, alpha);
            as.yawDeg = LerpAngleDeg(sampleA.yawDeg, sampleB->yawDeg, alpha);
            as.pitchDeg = glm::mix(sampleA.pitchDeg, sampleB->pitchDeg, alpha);
            as.deathElapsedSec = glm::mix(sampleA.deathElapsedSec, sampleB->deathElapsedSec, alpha);
            if (sampleA.hasRagdollPose && sampleB->hasRagdollPose) {
                as.hasRagdollPose = true;
                as.ragdollPosition = glm::mix(sampleA.ragdollPosition, sampleB->ragdollPosition, alpha);
                as.ragdollRotation = glm::slerp(sampleA.ragdollRotation, sampleB->ragdollRotation, alpha);
            } else {
                as.hasRagdollPose = discrete.hasRagdollPose;
                as.ragdollPosition = discrete.ragdollPosition;
                as.ragdollRotation = discrete.ragdollRotation;
            }
        } else {
            as.position = discrete.position;
            as.yawDeg = discrete.yawDeg;
            as.pitchDeg = discrete.pitchDeg;
            as.deathElapsedSec = discrete.deathElapsedSec;
            as.hasRagdollPose = discrete.hasRagdollPose;
            as.ragdollPosition = discrete.ragdollPosition;
            as.ragdollRotation = discrete.ragdollRotation;
        }
        as.planarSpeed = as.isMoving ? (glm::distance(sampleA.position, sampleB->position) / std::max(0.016f, dtSpan)) : 0.0f;
        snap.actors.push_back(std::move(as));
    }
    return snap;
}

std::string TheaterReplayClip::DefaultReplaysDirectory() {
    namespace fs = std::filesystem;
    const std::string localApp = engine::core::ConfigLoader::GetEnvVar("LOCALAPPDATA");
    if (!localApp.empty()) {
        return (fs::path(localApp) / "IronlineOps" / "replays").string();
    }
    const std::string xdgData = engine::core::ConfigLoader::GetEnvVar("XDG_DATA_HOME");
    if (!xdgData.empty()) {
        return (fs::path(xdgData) / "IronlineOps" / "replays").string();
    }
    const std::string home = engine::core::ConfigLoader::GetEnvVar("HOME");
    if (!home.empty()) {
        return (fs::path(home) / ".local" / "share" / "IronlineOps" / "replays").string();
    }
    return (fs::current_path() / "replays").string();
}

bool TheaterReplayClip::SaveToFile(const std::string& filePath, const TheaterReplayClip& clip) {
    namespace fs = std::filesystem;
    if (filePath.empty()) return false;
    try {
        const fs::path p(filePath);
        if (p.has_parent_path()) {
            fs::create_directories(p.parent_path());
        }
        nlohmann::json j;
        j["version"] = 1;
        j["matchId"] = clip.matchId;
        j["modeId"] = clip.modeId;
        j["mapConfigPath"] = clip.mapConfigPath;
        j["mapName"] = clip.mapName;
        j["recordedAt"] = clip.recordedAt;
        j["durationSec"] = clip.durationSec;
        j["totalTicks"] = clip.totalTicks;

        auto& jActors = j["actors"] = nlohmann::json::array();
        for (const auto& a : clip.actors) {
            jActors.push_back({
                {"id", a.actorId},
                {"team", a.teamId},
                {"local", a.isLocalPlayer},
                {"name", a.displayName},
                {"operatorId", a.operatorId},
            });
        }

        auto& jEvents = j["events"] = nlohmann::json::array();
        for (const auto& ev : clip.events) {
            jEvents.push_back({
                {"tick", ev.tick},
                {"t", ev.timeSec},
                {"kind", ev.kind},
                {"actorId", ev.actorId},
                {"targetId", ev.targetId},
                {"label", ev.label},
            });
        }

        auto& jFrames = j["frames"] = nlohmann::json::array();
        for (const auto& f : clip.frames) {
            nlohmann::json jf;
            jf["tick"] = f.tick;
            jf["t"] = f.timeSec;
            auto& jSamples = jf["a"] = nlohmann::json::array();
            for (const auto& s : f.actors) {
                nlohmann::json js{
                    {"id", s.actorId},
                    {"tm", s.teamId},
                    {"al", s.alive},
                    {"loc", s.isLocalPlayer},
                    {"cr", s.isCrouching},
                    {"pr", s.isProne},
                    {"sp", s.isSprinting},
                    {"fr", s.isFiring},
                    {"rl", s.isReloading},
                    {"hp", s.health},
                    {"mhp", s.maxHealth},
                    {"ar", s.armor},
                    {"pos", Vec3ToJson(s.position)},
                    {"yaw", s.yawDeg},
                    {"pit", s.pitchDeg},
                    {"wcat", s.weaponCategory},
                    {"wid", s.weaponId},
                    {"wmod", s.weaponModelPath},
                    {"skin", s.characterSkinIndex},
                    {"dt", s.deathElapsedSec},
                };
                if (s.hasRagdollPose) {
                    js["rd"] = {
                        {"p", Vec3ToJson(s.ragdollPosition)},
                        {"q", QuatToJson(s.ragdollRotation)},
                    };
                }
                jSamples.push_back(std::move(js));
            }
            jFrames.push_back(std::move(jf));
        }

        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out << j.dump();
        return out.good();
    } catch (const std::exception& e) {
        ENGINE_WARN("TheaterReplay: SaveToFile failed '{}': {}", filePath, e.what());
        return false;
    }
}

bool TheaterReplayClip::LoadFromFile(const std::string& filePath, TheaterReplayClip& outClip) {
    outClip.Clear();
    if (filePath.empty()) return false;
    try {
        std::ifstream in(filePath, std::ios::binary);
        if (!in.is_open()) return false;
        nlohmann::json j;
        in >> j;

        outClip.matchId = j.value("matchId", std::string{});
        outClip.modeId = j.value("modeId", std::string("tdm"));
        outClip.mapConfigPath = j.value("mapConfigPath", std::string("maps/training_compound.json"));
        outClip.mapName = j.value("mapName", std::string("Training Compound"));
        outClip.recordedAt = j.value("recordedAt", std::string{});
        outClip.durationSec = j.value("durationSec", 0.0f);
        outClip.totalTicks = j.value("totalTicks", 0u);

        if (j.contains("actors") && j["actors"].is_array()) {
            for (const auto& ja : j["actors"]) {
                TheaterActorMeta m;
                m.actorId = ja.value("id", 0u);
                m.teamId = static_cast<uint8_t>(ja.value("team", 0));
                m.isLocalPlayer = ja.value("local", false);
                m.displayName = ja.value("name", std::string{});
                m.operatorId = ja.value("operatorId", std::string{});
                outClip.actors.push_back(std::move(m));
            }
        }
        if (j.contains("events") && j["events"].is_array()) {
            for (const auto& je : j["events"]) {
                TheaterReplayEvent ev;
                ev.tick = je.value("tick", 0u);
                ev.timeSec = je.value("t", 0.0f);
                ev.kind = je.value("kind", std::string("kill"));
                ev.actorId = je.value("actorId", 0u);
                ev.targetId = je.value("targetId", 0u);
                ev.label = je.value("label", std::string{});
                outClip.events.push_back(std::move(ev));
            }
        }
        if (j.contains("frames") && j["frames"].is_array()) {
            outClip.frames.reserve(j["frames"].size());
            for (const auto& jf : j["frames"]) {
                TheaterFrame f;
                f.tick = jf.value("tick", 0u);
                f.timeSec = jf.value("t", 0.0f);
                if (jf.contains("a") && jf["a"].is_array()) {
                    f.actors.reserve(jf["a"].size());
                    for (const auto& js : jf["a"]) {
                        TheaterActorSample s;
                        s.actorId = js.value("id", 0u);
                        s.teamId = static_cast<uint8_t>(js.value("tm", 0));
                        s.alive = js.value("al", true);
                        s.isLocalPlayer = js.value("loc", false);
                        s.isCrouching = js.value("cr", false);
                        s.isProne = js.value("pr", false);
                        s.isSprinting = js.value("sp", false);
                        s.isFiring = js.value("fr", false);
                        s.isReloading = js.value("rl", false);
                        s.health = js.value("hp", 100.0f);
                        s.maxHealth = js.value("mhp", 100.0f);
                        s.armor = js.value("ar", 0.0f);
                        if (js.contains("pos")) s.position = JsonToVec3(js["pos"]);
                        s.yawDeg = js.value("yaw", 0.0f);
                        s.pitchDeg = js.value("pit", 0.0f);
                        s.weaponCategory = static_cast<uint8_t>(js.value("wcat", 0));
                        s.weaponId = js.value("wid", std::string{});
                        s.weaponModelPath = js.value("wmod", std::string{});
                        s.characterSkinIndex = js.value("skin", 0u);
                        s.deathElapsedSec = js.value("dt", 0.0f);
                        if (js.contains("rd") && js["rd"].is_object()) {
                            s.hasRagdollPose = true;
                            if (js["rd"].contains("p")) s.ragdollPosition = JsonToVec3(js["rd"]["p"]);
                            if (js["rd"].contains("q")) s.ragdollRotation = JsonToQuat(js["rd"]["q"]);
                        }
                        f.actors.push_back(std::move(s));
                    }
                }
                outClip.frames.push_back(std::move(f));
            }
        }
        if (outClip.durationSec <= 0.0f && !outClip.frames.empty()) {
            outClip.durationSec = outClip.frames.back().timeSec;
        }
        return !outClip.frames.empty();
    } catch (const std::exception& e) {
        ENGINE_WARN("TheaterReplay: LoadFromFile failed '{}': {}", filePath, e.what());
        outClip.Clear();
        return false;
    }
}

std::vector<TheaterReplaySummary> TheaterReplayClip::ListSavedReplays(const std::string& directoryPath) {
    namespace fs = std::filesystem;
    std::vector<TheaterReplaySummary> out;
    const fs::path dir = directoryPath.empty() ? fs::path(DefaultReplaysDirectory()) : fs::path(directoryPath);
    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
        return out;
    }

    std::vector<fs::path> files;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file()) continue;
        if (entry.path().extension() == ".json") {
            files.push_back(entry.path());
        }
    }
    std::sort(files.begin(), files.end(), [](const fs::path& a, const fs::path& b) {
        std::error_code e1, e2;
        return fs::last_write_time(a, e1) > fs::last_write_time(b, e2);
    });

    for (size_t i = 0; i < files.size() && out.size() < 24u; ++i) {
        TheaterReplayClip clip;
        if (!LoadFromFile(files[i].string(), clip)) continue;
        TheaterReplaySummary sum;
        sum.filePath = files[i].string();
        sum.matchId = clip.matchId;
        sum.modeId = clip.modeId;
        sum.mapName = clip.mapName;
        sum.mapConfigPath = clip.mapConfigPath;
        sum.recordedAt = clip.recordedAt;
        sum.durationSec = clip.durationSec;
        sum.eventCount = static_cast<uint32_t>(clip.events.size());
        sum.frameCount = static_cast<uint32_t>(clip.frames.size());
        out.push_back(std::move(sum));
    }
    return out;
}

} // namespace gameplay::game_modes
