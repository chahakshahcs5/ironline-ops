#include "gameplay/ai/NavMesh.hpp"
#include "engine/core/Log.hpp"

#include <recastnavigation/DetourNavMesh.h>
#include <recastnavigation/DetourNavMeshBuilder.h>
#include <recastnavigation/DetourNavMeshQuery.h>
#include <recastnavigation/Recast.h>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <random>

namespace gameplay::ai {

namespace {
struct RcCleanup {
    rcHeightfield* hf = nullptr;
    rcCompactHeightfield* chf = nullptr;
    rcContourSet* cset = nullptr;
    rcPolyMesh* pmesh = nullptr;
    rcPolyMeshDetail* dmesh = nullptr;
    ~RcCleanup() {
        rcFreeHeightField(hf);
        rcFreeCompactHeightfield(chf);
        rcFreeContourSet(cset);
        rcFreePolyMesh(pmesh);
        rcFreePolyMeshDetail(dmesh);
    }
};
} // namespace

NavMesh::NavMesh() = default;

NavMesh::~NavMesh() {
    Clear();
}

void NavMesh::Clear() {
    if (m_navQuery) {
        dtFreeNavMeshQuery(m_navQuery);
        m_navQuery = nullptr;
    }
    if (m_navMesh) {
        dtFreeNavMesh(m_navMesh);
        m_navMesh = nullptr;
    }
}

bool NavMesh::BuildFromModel(
    const engine::assets::ModelData& model,
    const engine::scene::NavMeshBuildConfig& config) {
    Clear();

    std::vector<float> verts;
    std::vector<int> tris;

    for (const auto& inst : model.instances) {
        for (const auto& prim : inst.primitives) {
            const int baseVert = static_cast<int>(verts.size() / 3);
            for (const auto& v : prim.vertices) {
                const glm::vec3 wp = glm::vec3(inst.worldTransform * glm::vec4(v.position, 1.0f));
                verts.push_back(wp.x);
                verts.push_back(wp.y);
                verts.push_back(wp.z);
            }
            for (const uint32_t idx : prim.indices) {
                tris.push_back(baseVert + static_cast<int>(idx));
            }
        }
    }

    const int nverts = static_cast<int>(verts.size() / 3);
    const int ntris = static_cast<int>(tris.size() / 3);
    if (nverts == 0 || ntris == 0) {
        ENGINE_ERROR("NavMesh::BuildFromModel: empty geometry");
        return false;
    }

    rcConfig rcCfg{};
    rcCfg.cs = config.cellSize;
    rcCfg.ch = config.cellHeight;
    rcCfg.walkableSlopeAngle = config.agentMaxSlopeDeg;
    rcCfg.walkableHeight = static_cast<int>(std::ceil(config.agentHeight / rcCfg.ch));
    rcCfg.walkableClimb = static_cast<int>(std::floor(config.agentMaxClimb / rcCfg.ch));
    rcCfg.walkableRadius = static_cast<int>(std::ceil(config.agentRadius / rcCfg.cs));
    rcCfg.maxEdgeLen = static_cast<int>(12.0f / rcCfg.cs);
    rcCfg.maxSimplificationError = 1.3f;
    rcCfg.minRegionArea = rcSqr(8);
    rcCfg.mergeRegionArea = rcSqr(20);
    rcCfg.maxVertsPerPoly = 6;
    rcCfg.detailSampleDist = 6.0f * rcCfg.cs;
    rcCfg.detailSampleMaxError = 1.0f * rcCfg.ch;

    rcCalcBounds(verts.data(), nverts, rcCfg.bmin, rcCfg.bmax);
    rcCalcGridSize(rcCfg.bmin, rcCfg.bmax, rcCfg.cs, &rcCfg.width, &rcCfg.height);

    rcContext ctx(false);
    RcCleanup cleanup;

    cleanup.hf = rcAllocHeightfield();
    if (!cleanup.hf || !rcCreateHeightfield(&ctx, *cleanup.hf, rcCfg.width, rcCfg.height, rcCfg.bmin, rcCfg.bmax, rcCfg.cs, rcCfg.ch)) {
        ENGINE_ERROR("NavMesh: rcCreateHeightfield failed");
        return false;
    }

    std::vector<unsigned char> triAreas(static_cast<size_t>(ntris), 0);
    rcMarkWalkableTriangles(&ctx, rcCfg.walkableSlopeAngle, verts.data(), nverts, tris.data(), ntris, triAreas.data());
    if (!rcRasterizeTriangles(&ctx, verts.data(), nverts, tris.data(), triAreas.data(), ntris, *cleanup.hf, rcCfg.walkableClimb)) {
        ENGINE_ERROR("NavMesh: rcRasterizeTriangles failed");
        return false;
    }

    rcFilterLowHangingWalkableObstacles(&ctx, rcCfg.walkableClimb, *cleanup.hf);
    rcFilterLedgeSpans(&ctx, rcCfg.walkableHeight, rcCfg.walkableClimb, *cleanup.hf);
    rcFilterWalkableLowHeightSpans(&ctx, rcCfg.walkableHeight, *cleanup.hf);

    cleanup.chf = rcAllocCompactHeightfield();
    if (!cleanup.chf || !rcBuildCompactHeightfield(&ctx, rcCfg.walkableHeight, rcCfg.walkableClimb, *cleanup.hf, *cleanup.chf)) {
        ENGINE_ERROR("NavMesh: rcBuildCompactHeightfield failed");
        return false;
    }
    if (!rcErodeWalkableArea(&ctx, rcCfg.walkableRadius, *cleanup.chf)) {
        ENGINE_ERROR("NavMesh: rcErodeWalkableArea failed");
        return false;
    }
    if (!rcBuildDistanceField(&ctx, *cleanup.chf)) {
        ENGINE_ERROR("NavMesh: rcBuildDistanceField failed");
        return false;
    }
    if (!rcBuildRegions(&ctx, *cleanup.chf, 0, rcCfg.minRegionArea, rcCfg.mergeRegionArea)) {
        ENGINE_ERROR("NavMesh: rcBuildRegions failed");
        return false;
    }

    cleanup.cset = rcAllocContourSet();
    if (!cleanup.cset || !rcBuildContours(&ctx, *cleanup.chf, rcCfg.maxSimplificationError, rcCfg.maxEdgeLen, *cleanup.cset)) {
        ENGINE_ERROR("NavMesh: rcBuildContours failed");
        return false;
    }

    cleanup.pmesh = rcAllocPolyMesh();
    if (!cleanup.pmesh || !rcBuildPolyMesh(&ctx, *cleanup.cset, rcCfg.maxVertsPerPoly, *cleanup.pmesh)) {
        ENGINE_ERROR("NavMesh: rcBuildPolyMesh failed");
        return false;
    }

    for (int i = 0; i < cleanup.pmesh->npolys; ++i) {
        if (cleanup.pmesh->areas[i] == RC_WALKABLE_AREA) {
            cleanup.pmesh->flags[i] = 1;
        }
    }

    cleanup.dmesh = rcAllocPolyMeshDetail();
    if (!cleanup.dmesh || !rcBuildPolyMeshDetail(&ctx, *cleanup.pmesh, *cleanup.chf, rcCfg.detailSampleDist, rcCfg.detailSampleMaxError, *cleanup.dmesh)) {
        ENGINE_ERROR("NavMesh: rcBuildPolyMeshDetail failed");
        return false;
    }

    dtNavMeshCreateParams params{};
    params.verts = cleanup.pmesh->verts;
    params.vertCount = cleanup.pmesh->nverts;
    params.polys = cleanup.pmesh->polys;
    params.polyAreas = cleanup.pmesh->areas;
    params.polyFlags = cleanup.pmesh->flags;
    params.polyCount = cleanup.pmesh->npolys;
    params.nvp = cleanup.pmesh->nvp;
    params.detailMeshes = cleanup.dmesh->meshes;
    params.detailVerts = cleanup.dmesh->verts;
    params.detailVertsCount = cleanup.dmesh->nverts;
    params.detailTris = cleanup.dmesh->tris;
    params.detailTriCount = cleanup.dmesh->ntris;
    params.walkableHeight = config.agentHeight;
    params.walkableRadius = config.agentRadius;
    params.walkableClimb = config.agentMaxClimb;
    rcVcopy(params.bmin, cleanup.pmesh->bmin);
    rcVcopy(params.bmax, cleanup.pmesh->bmax);
    params.cs = rcCfg.cs;
    params.ch = rcCfg.ch;
    params.buildBvTree = true;

    unsigned char* navData = nullptr;
    int navDataSize = 0;
    if (!dtCreateNavMeshData(&params, &navData, &navDataSize)) {
        ENGINE_ERROR("NavMesh: dtCreateNavMeshData failed");
        return false;
    }

    m_navMesh = dtAllocNavMesh();
    if (!m_navMesh || dtStatusFailed(m_navMesh->init(navData, navDataSize, DT_TILE_FREE_DATA))) {
        dtFree(navData);
        Clear();
        ENGINE_ERROR("NavMesh: dtNavMesh::init failed");
        return false;
    }

    m_navQuery = dtAllocNavMeshQuery();
    if (!m_navQuery || dtStatusFailed(m_navQuery->init(m_navMesh, 2048))) {
        Clear();
        ENGINE_ERROR("NavMesh: dtNavMeshQuery::init failed");
        return false;
    }

    ENGINE_INFO("Recast NavMesh built successfully: {} polys, {} verts",
        cleanup.pmesh->npolys, cleanup.pmesh->nverts);
    return true;
}

bool NavMesh::FindPath(
    const glm::vec3& start,
    const glm::vec3& end,
    std::vector<glm::vec3>& outWaypoints) const {
    outWaypoints.clear();
    if (!IsBuilt()) {
        return false;
    }

    const dtQueryFilter filter;
    const float extents[3]{2.5f, 4.0f, 2.5f};

    dtPolyRef startRef = 0;
    dtPolyRef endRef = 0;
    float startNearest[3]{};
    float endNearest[3]{};

    m_navQuery->findNearestPoly(&start.x, extents, &filter, &startRef, startNearest);
    m_navQuery->findNearestPoly(&end.x, extents, &filter, &endRef, endNearest);
    if (!startRef || !endRef) {
        return false;
    }

    static constexpr int kMaxPolys = 128;
    dtPolyRef polys[kMaxPolys];
    int polyCount = 0;
    m_navQuery->findPath(startRef, endRef, startNearest, endNearest, &filter, polys, &polyCount, kMaxPolys);
    if (polyCount <= 0) {
        return false;
    }

    float straightPath[kMaxPolys * 3];
    unsigned char straightFlags[kMaxPolys];
    dtPolyRef straightPolys[kMaxPolys];
    int straightCount = 0;

    m_navQuery->findStraightPath(
        startNearest,
        endNearest,
        polys,
        polyCount,
        straightPath,
        straightFlags,
        straightPolys,
        &straightCount,
        kMaxPolys);

    outWaypoints.reserve(static_cast<size_t>(straightCount));
    for (int i = 0; i < straightCount; ++i) {
        outWaypoints.emplace_back(
            straightPath[i * 3 + 0],
            straightPath[i * 3 + 1],
            straightPath[i * 3 + 2]);
    }
    return !outWaypoints.empty();
}

bool NavMesh::FindRandomPoint(uint32_t seed, glm::vec3& outPoint) const {
    if (!IsBuilt()) {
        return false;
    }
    thread_local std::mt19937 rng;
    rng.seed(seed);
    auto frand = []() -> float {
        return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
    };

    const dtQueryFilter filter;
    dtPolyRef ref = 0;
    float pt[3]{};
    const dtStatus st = m_navQuery->findRandomPoint(&filter, frand, &ref, pt);
    if (dtStatusFailed(st)) {
        return false;
    }
    outPoint = glm::vec3(pt[0], pt[1], pt[2]);
    return true;
}

bool NavMesh::FindRandomPointAround(
    const glm::vec3& center,
    float radius,
    uint32_t seed,
    glm::vec3& outPoint) const {
    if (!IsBuilt()) {
        return false;
    }
    thread_local std::mt19937 rng;
    rng.seed(seed);
    auto frand = []() -> float {
        return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
    };

    const dtQueryFilter filter;
    const float extents[3]{2.5f, 4.0f, 2.5f};
    dtPolyRef centerRef = 0;
    float nearest[3]{};
    m_navQuery->findNearestPoly(&center.x, extents, &filter, &centerRef, nearest);
    if (!centerRef) {
        return false;
    }

    dtPolyRef outRef = 0;
    float pt[3]{};
    const dtStatus st = m_navQuery->findRandomPointAroundCircle(centerRef, nearest, radius, &filter, frand, &outRef, pt);
    if (dtStatusFailed(st)) {
        return false;
    }
    outPoint = glm::vec3(pt[0], pt[1], pt[2]);
    return true;
}

int NavMesh::PolyCount() const {
    if (!m_navMesh) return 0;
    int total = 0;
    const int maxTiles = m_navMesh->getMaxTiles();
    for (int i = 0; i < maxTiles; ++i) {
        const dtMeshTile* tile = static_cast<const dtNavMesh*>(m_navMesh)->getTile(i);
        if (tile && tile->header) {
            total += tile->header->polyCount;
        }
    }
    return total;
}

} // namespace gameplay::ai
