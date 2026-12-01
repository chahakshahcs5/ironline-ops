#pragma once

#include "engine/assets/ModelData.hpp"
#include "engine/scene/MapConfig.hpp"

#include <glm/glm.hpp>
#include <memory>
#include <vector>

class dtNavMesh;
class dtNavMeshQuery;

namespace gameplay::ai {

/// Recast & Detour navigation mesh built from level geometry.
class NavMesh {
public:
    NavMesh();
    ~NavMesh();

    NavMesh(const NavMesh&) = delete;
    NavMesh& operator=(const NavMesh&) = delete;

    bool BuildFromModel(
        const engine::assets::ModelData& model,
        const engine::scene::NavMeshBuildConfig& config);
    void Clear();

    [[nodiscard]] bool IsBuilt() const { return m_navMesh != nullptr && m_navQuery != nullptr; }
    [[nodiscard]] int PolyCount() const;

    bool FindPath(
        const glm::vec3& start,
        const glm::vec3& end,
        std::vector<glm::vec3>& outWaypoints) const;

    bool FindRandomPoint(uint32_t seed, glm::vec3& outPoint) const;
    bool FindRandomPointAround(
        const glm::vec3& center,
        float radius,
        uint32_t seed,
        glm::vec3& outPoint) const;

private:
    dtNavMesh* m_navMesh = nullptr;
    dtNavMeshQuery* m_navQuery = nullptr;
};

} // namespace gameplay::ai
