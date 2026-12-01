#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace engine::scene {

struct SpawnPoint {
    uint8_t team = 0;
    glm::vec3 position{0.0f};
    float yawDeg = -90.0f;
};

struct ObjectiveMarker {
    std::string id;
    std::string name;
    glm::vec3 position{0.0f};
    float radius = 4.0f;
};

struct CustomPropPlacement {
    std::string propType = "barrier"; // "barrier", "crate", "cargo_blue", "cargo_red", "fence", "barrel_explosive", "streetlight"
    glm::vec3 position{0.0f};
    float yawDeg = 0.0f;
    float scale = 1.0f;
    glm::vec3 halfExtents{1.15f, 0.55f, 0.45f};
    uint8_t surfaceType = 0; // 0 = concrete, 1 = metal, 2 = wood
};

struct MapLightingConfig {
    glm::vec3 sunDirection{0.52f, 0.78f, 0.35f};
    glm::vec3 sunColor{1.0f, 0.95f, 0.86f};
    float sunIntensity = 1.65f;
    glm::vec3 ambientColor{0.30f, 0.36f, 0.46f};
    std::string envHdri = "textures/env/courtyard_1k.hdr";
};

struct NavMeshBuildConfig {
    float cellSize = 0.25f;
    float cellHeight = 0.15f;
    float agentHeight = 1.8f;
    float agentRadius = 0.42f;
    float agentMaxClimb = 0.45f;
    float agentMaxSlopeDeg = 48.0f;
};

struct MapConfig {
    std::string id;
    std::string displayName;
    std::string visualModel;
    glm::vec3 boundsMin{-20.0f, 0.0f, -20.0f};
    glm::vec3 boundsMax{20.0f, 4.0f, 20.0f};
    MapLightingConfig lighting{};
    NavMeshBuildConfig navmesh{};
    std::vector<SpawnPoint> spawnPoints;
    std::vector<glm::vec3> patrolWaypoints;
    std::vector<ObjectiveMarker> objectives;
    std::vector<CustomPropPlacement> customProps;

    static std::string DefaultCustomMapsDirectory();
    static bool LoadFromText(const std::string& jsonText, MapConfig& outConfig, const std::string& sourceLabel = "memory");
    static bool LoadFromVfs(const std::string& relativePath, MapConfig& outConfig);
    static bool LoadFromVfsOrFile(const std::string& path, MapConfig& outConfig);
    static bool SaveToFile(const std::string& filePath, const MapConfig& cfg);
};

} // namespace engine::scene
