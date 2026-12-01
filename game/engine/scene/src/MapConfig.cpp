#include "engine/scene/MapConfig.hpp"
#include "engine/core/Config.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

namespace engine::scene {

namespace {
glm::vec3 ReadVec3(const nlohmann::json& arr, const glm::vec3& fallback) {
    if (!arr.is_array() || arr.size() < 3) {
        return fallback;
    }
    return glm::vec3(arr[0].get<float>(), arr[1].get<float>(), arr[2].get<float>());
}

nlohmann::json Vec3Json(const glm::vec3& v) {
    return nlohmann::json::array({v.x, v.y, v.z});
}
} // namespace

std::string MapConfig::DefaultCustomMapsDirectory() {
    namespace fs = std::filesystem;
    const std::string localApp = engine::core::ConfigLoader::GetEnvVar("LOCALAPPDATA");
    if (!localApp.empty()) {
        return (fs::path(localApp) / "IronlineOps" / "custom_maps").string();
    }
    const std::string xdgData = engine::core::ConfigLoader::GetEnvVar("XDG_DATA_HOME");
    if (!xdgData.empty()) {
        return (fs::path(xdgData) / "IronlineOps" / "custom_maps").string();
    }
    const std::string home = engine::core::ConfigLoader::GetEnvVar("HOME");
    if (!home.empty()) {
        return (fs::path(home) / ".local" / "share" / "IronlineOps" / "custom_maps").string();
    }
    return (fs::current_path() / "custom_maps").string();
}

bool MapConfig::LoadFromText(const std::string& jsonText, MapConfig& outConfig, const std::string& sourceLabel) {
    try {
        const auto j = nlohmann::json::parse(jsonText);
        MapConfig cfg;
        cfg.id = j.value("id", std::string("unknown_map"));
        cfg.displayName = j.value("displayName", cfg.id);
        cfg.visualModel = j.value("visualModel", std::string(""));
        if (j.contains("boundsMin")) cfg.boundsMin = ReadVec3(j["boundsMin"], cfg.boundsMin);
        if (j.contains("boundsMax")) cfg.boundsMax = ReadVec3(j["boundsMax"], cfg.boundsMax);

        if (j.contains("lighting")) {
            const auto& l = j["lighting"];
            if (l.contains("sunDirection")) cfg.lighting.sunDirection = ReadVec3(l["sunDirection"], cfg.lighting.sunDirection);
            if (l.contains("sunColor")) cfg.lighting.sunColor = ReadVec3(l["sunColor"], cfg.lighting.sunColor);
            cfg.lighting.sunIntensity = l.value("sunIntensity", cfg.lighting.sunIntensity);
            if (l.contains("ambientColor")) cfg.lighting.ambientColor = ReadVec3(l["ambientColor"], cfg.lighting.ambientColor);
            cfg.lighting.envHdri = l.value("envHdri", cfg.lighting.envHdri);
        }

        if (j.contains("navmesh")) {
            const auto& n = j["navmesh"];
            cfg.navmesh.cellSize = n.value("cellSize", cfg.navmesh.cellSize);
            cfg.navmesh.cellHeight = n.value("cellHeight", cfg.navmesh.cellHeight);
            cfg.navmesh.agentHeight = n.value("agentHeight", cfg.navmesh.agentHeight);
            cfg.navmesh.agentRadius = n.value("agentRadius", cfg.navmesh.agentRadius);
            cfg.navmesh.agentMaxClimb = n.value("agentMaxClimb", cfg.navmesh.agentMaxClimb);
            cfg.navmesh.agentMaxSlopeDeg = n.value("agentMaxSlopeDeg", cfg.navmesh.agentMaxSlopeDeg);
        }

        if (j.contains("spawnPoints") && j["spawnPoints"].is_array()) {
            for (const auto& sp : j["spawnPoints"]) {
                SpawnPoint p;
                p.team = static_cast<uint8_t>(sp.value("team", 0));
                if (sp.contains("position")) p.position = ReadVec3(sp["position"], p.position);
                p.yawDeg = sp.value("yawDeg", p.yawDeg);
                cfg.spawnPoints.push_back(p);
            }
        }

        if (j.contains("patrolWaypoints") && j["patrolWaypoints"].is_array()) {
            for (const auto& wp : j["patrolWaypoints"]) {
                cfg.patrolWaypoints.push_back(ReadVec3(wp, glm::vec3(0.0f)));
            }
        }

        if (j.contains("objectives") && j["objectives"].is_array()) {
            for (const auto& obj : j["objectives"]) {
                ObjectiveMarker m;
                m.id = obj.value("id", std::string("obj"));
                m.name = obj.value("name", m.id);
                if (obj.contains("position")) m.position = ReadVec3(obj["position"], m.position);
                m.radius = obj.value("radius", m.radius);
                cfg.objectives.push_back(std::move(m));
            }
        }

        if (j.contains("customProps") && j["customProps"].is_array()) {
            for (const auto& cp : j["customProps"]) {
                CustomPropPlacement p;
                p.propType = cp.value("propType", p.propType);
                if (cp.contains("position")) p.position = ReadVec3(cp["position"], p.position);
                p.yawDeg = cp.value("yawDeg", p.yawDeg);
                p.scale = cp.value("scale", p.scale);
                if (cp.contains("halfExtents")) p.halfExtents = ReadVec3(cp["halfExtents"], p.halfExtents);
                p.surfaceType = static_cast<uint8_t>(cp.value("surfaceType", static_cast<int>(p.surfaceType)));
                cfg.customProps.push_back(std::move(p));
            }
        }

        outConfig = std::move(cfg);
        ENGINE_INFO("Loaded MapConfig '{}' ({} spawns, {} waypoints, {} custom props)",
            outConfig.id, outConfig.spawnPoints.size(), outConfig.patrolWaypoints.size(), outConfig.customProps.size());
        return true;
    } catch (const std::exception& e) {
        ENGINE_ERROR("MapConfig parse error in '{}': {}", sourceLabel, e.what());
        return false;
    }
}

bool MapConfig::LoadFromVfs(const std::string& relativePath, MapConfig& outConfig) {
    std::string text;
    if (!engine::core::Vfs::ReadText(relativePath, text)) {
        ENGINE_ERROR("MapConfig: failed to read '{}'", relativePath);
        return false;
    }
    return LoadFromText(text, outConfig, relativePath);
}

bool MapConfig::LoadFromVfsOrFile(const std::string& path, MapConfig& outConfig) {
    namespace fs = std::filesystem;
    std::error_code ec;
    if (!path.empty() && fs::exists(fs::path(path), ec) && fs::is_regular_file(fs::path(path), ec)) {
        std::ifstream in(path, std::ios::binary);
        if (in.is_open()) {
            std::string contents((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (LoadFromText(contents, outConfig, path)) {
                return true;
            }
        }
    }
    return LoadFromVfs(path, outConfig);
}

bool MapConfig::SaveToFile(const std::string& filePath, const MapConfig& cfg) {
    namespace fs = std::filesystem;
    if (filePath.empty()) return false;
    try {
        const fs::path p(filePath);
        if (p.has_parent_path()) {
            fs::create_directories(p.parent_path());
        }

        nlohmann::json j;
        j["id"] = cfg.id;
        j["displayName"] = cfg.displayName;
        j["visualModel"] = cfg.visualModel;
        j["boundsMin"] = Vec3Json(cfg.boundsMin);
        j["boundsMax"] = Vec3Json(cfg.boundsMax);
        j["lighting"] = {
            {"sunDirection", Vec3Json(cfg.lighting.sunDirection)},
            {"sunColor", Vec3Json(cfg.lighting.sunColor)},
            {"sunIntensity", cfg.lighting.sunIntensity},
            {"ambientColor", Vec3Json(cfg.lighting.ambientColor)},
            {"envHdri", cfg.lighting.envHdri},
        };
        j["navmesh"] = {
            {"cellSize", cfg.navmesh.cellSize},
            {"cellHeight", cfg.navmesh.cellHeight},
            {"agentHeight", cfg.navmesh.agentHeight},
            {"agentRadius", cfg.navmesh.agentRadius},
            {"agentMaxClimb", cfg.navmesh.agentMaxClimb},
            {"agentMaxSlopeDeg", cfg.navmesh.agentMaxSlopeDeg},
        };

        auto& jSpawns = j["spawnPoints"] = nlohmann::json::array();
        for (const auto& sp : cfg.spawnPoints) {
            jSpawns.push_back({
                {"team", sp.team},
                {"position", Vec3Json(sp.position)},
                {"yawDeg", sp.yawDeg},
            });
        }

        auto& jWaypoints = j["patrolWaypoints"] = nlohmann::json::array();
        for (const auto& wp : cfg.patrolWaypoints) {
            jWaypoints.push_back(Vec3Json(wp));
        }

        auto& jObjs = j["objectives"] = nlohmann::json::array();
        for (const auto& obj : cfg.objectives) {
            jObjs.push_back({
                {"id", obj.id},
                {"name", obj.name},
                {"position", Vec3Json(obj.position)},
                {"radius", obj.radius},
            });
        }

        auto& jProps = j["customProps"] = nlohmann::json::array();
        for (const auto& cp : cfg.customProps) {
            jProps.push_back({
                {"propType", cp.propType},
                {"position", Vec3Json(cp.position)},
                {"yawDeg", cp.yawDeg},
                {"scale", cp.scale},
                {"halfExtents", Vec3Json(cp.halfExtents)},
                {"surfaceType", cp.surfaceType},
            });
        }

        std::ofstream out(p, std::ios::binary | std::ios::trunc);
        if (!out.is_open()) return false;
        out << j.dump(2);
        return out.good();
    } catch (const std::exception& e) {
        ENGINE_ERROR("MapConfig::SaveToFile failed '{}': {}", filePath, e.what());
        return false;
    }
}

} // namespace engine::scene
