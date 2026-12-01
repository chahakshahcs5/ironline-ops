#include "engine/physics/PhysicsWorld.hpp"
#include "engine/core/Log.hpp"

#include <Jolt/Core/Factory.h>
#if defined(__EMSCRIPTEN__)
#include <Jolt/Core/JobSystemSingleThreaded.h>
#else
#include <Jolt/Core/JobSystemThreadPool.h>
#endif
#include <Jolt/Physics/Body/BodyCreationSettings.h>
#include <Jolt/Physics/Body/BodyInterface.h>
#include <Jolt/Physics/Collision/CastResult.h>
#include <Jolt/Physics/Collision/RayCast.h>
#include <Jolt/Physics/Collision/Shape/BoxShape.h>
#include <Jolt/Physics/Collision/Shape/MeshShape.h>
#include <Jolt/RegisterTypes.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <thread>

namespace engine::physics {

namespace {
std::atomic<int> s_joltRefCount{0};

void EnsureJoltGlobalInit() {
    if (s_joltRefCount.fetch_add(1) == 0) {
        JPH::RegisterDefaultAllocator();
        JPH::Factory::sInstance = new JPH::Factory();
        JPH::RegisterTypes();
    }
}

void ReleaseJoltGlobalInit() {
    if (s_joltRefCount.fetch_sub(1) == 1) {
        JPH::UnregisterTypes();
        delete JPH::Factory::sInstance;
        JPH::Factory::sInstance = nullptr;
    }
}
} // namespace

PhysicsWorld::~PhysicsWorld() {
    Shutdown();
}

bool PhysicsWorld::Init(uint32_t maxBodies, uint32_t maxBodyPairs, uint32_t maxContactConstraints) {
    if (m_initialized) {
        return true;
    }

    EnsureJoltGlobalInit();

    m_tempAllocator = std::make_unique<JPH::TempAllocatorImpl>(16 * 1024 * 1024);
#if defined(__EMSCRIPTEN__)
    const unsigned workerThreads = 0;
    m_jobSystem = std::make_unique<JPH::JobSystemSingleThreaded>(JPH::cMaxPhysicsJobs);
#else
    const unsigned hwThreads = std::max(1u, std::thread::hardware_concurrency());
    const unsigned workerThreads = std::max(1u, std::min(4u, hwThreads > 1 ? hwThreads - 1 : 1));
    m_jobSystem = std::make_unique<JPH::JobSystemThreadPool>(
        JPH::cMaxPhysicsJobs,
        JPH::cMaxPhysicsBarriers,
        static_cast<int>(workerThreads));
#endif

    m_physicsSystem = std::make_unique<JPH::PhysicsSystem>();
    m_physicsSystem->Init(
        maxBodies,
        0,
        maxBodyPairs,
        maxContactConstraints,
        m_broadPhaseLayerInterface,
        m_objectVsBroadPhaseFilter,
        m_objectLayerPairFilter);

    m_physicsSystem->SetGravity(JPH::Vec3(0.0f, -20.0f, 0.0f));
    m_initialized = true;
    ENGINE_INFO("Jolt Physics initialized ({} worker threads)", workerThreads);
    return true;
}

void PhysicsWorld::Shutdown() {
    if (!m_initialized) {
        return;
    }

    JPH::BodyInterface& bi = m_physicsSystem->GetBodyInterface();
    for (const JPH::BodyID id : m_ownedBodies) {
        if (!id.IsInvalid()) {
            bi.RemoveBody(id);
            bi.DestroyBody(id);
        }
    }
    m_ownedBodies.clear();

    m_physicsSystem.reset();
    m_jobSystem.reset();
    m_tempAllocator.reset();
    ReleaseJoltGlobalInit();
    m_initialized = false;
}

void PhysicsWorld::Step(float fixedDt) {
    if (!m_initialized) {
        return;
    }
    m_physicsSystem->Update(fixedDt, 1, m_tempAllocator.get(), m_jobSystem.get());
}

JPH::BodyID PhysicsWorld::CreateBoxBody(
    const glm::vec3& halfExtents,
    const glm::vec3& position,
    const glm::quat& rotation,
    JPH::ObjectLayer layer,
    bool isStatic,
    uint64_t userData) {
    if (!m_initialized) {
        return JPH::BodyID();
    }

    JPH::BoxShapeSettings shapeSettings(JPH::Vec3(
        std::max(0.01f, halfExtents.x),
        std::max(0.01f, halfExtents.y),
        std::max(0.01f, halfExtents.z)));
    auto shapeResult = shapeSettings.Create();
    if (shapeResult.HasError()) {
        ENGINE_ERROR("PhysicsWorld::CreateBoxBody shape error: {}", shapeResult.GetError().c_str());
        return JPH::BodyID();
    }

    JPH::BodyCreationSettings settings(
        shapeResult.Get(),
        JPH::RVec3(position.x, position.y, position.z),
        JPH::Quat(rotation.x, rotation.y, rotation.z, rotation.w),
        isStatic ? JPH::EMotionType::Static : JPH::EMotionType::Dynamic,
        layer);
    settings.mUserData = userData;

    JPH::BodyInterface& bi = m_physicsSystem->GetBodyInterface();
    const JPH::BodyID id = bi.CreateAndAddBody(
        settings,
        isStatic ? JPH::EActivation::DontActivate : JPH::EActivation::Activate);
    if (!id.IsInvalid()) {
        m_ownedBodies.push_back(id);
    }
    return id;
}

void PhysicsWorld::CreateStaticCollidersFromModel(
    const engine::assets::ModelData& model,
    const glm::mat4& worldTransform) {
    if (!m_initialized) {
        return;
    }

    auto containsLower = [](const std::string& s, const char* needle) {
        std::string lower;
        lower.reserve(s.size());
        for (char c : s) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
        return lower.find(needle) != std::string::npos;
    };

    auto classifySurface = [&](const std::string& instName, int32_t matIdx) -> uint32_t {
        if (matIdx >= 0 && static_cast<size_t>(matIdx) < model.materials.size()) {
            const auto& mat = model.materials[static_cast<size_t>(matIdx)];
            if (mat.baseColorTextureIndex >= 0 &&
                static_cast<size_t>(mat.baseColorTextureIndex) < model.textures.size()) {
                const auto& texName = model.textures[static_cast<size_t>(mat.baseColorTextureIndex)].debugName;
                if (containsLower(texName, "iron") || containsLower(texName, "metal")) return 1u;
                if (containsLower(texName, "sand")) return 3u;
                if (containsLower(texName, "wood") || containsLower(texName, "crate")) return 2u;
            }
            if (mat.metallicFactor >= 0.22f) return 1u;
            if (mat.roughnessFactor >= 0.92f) return 3u;
        }
        if (containsLower(instName, "container") || containsLower(instName, "vat") ||
            containsLower(instName, "shield") || containsLower(instName, "rail")) {
            return 1u;
        }
        return 0u;
    };

    // Bucket triangles by physical surface type: 0=Concrete, 1=Metal, 2=Wood, 3=Sand
    std::array<JPH::TriangleList, 4> buckets;
    size_t totalTris = 0;
    for (const auto& inst : model.instances) {
        const glm::mat4 xform = worldTransform * inst.worldTransform;
        for (const auto& prim : inst.primitives) {
            const uint32_t surf = classifySurface(inst.name, prim.materialIndex);
            auto& dst = buckets[surf];
            for (size_t i = 0; i + 2 < prim.indices.size(); i += 3) {
                const auto& p0 = prim.vertices[prim.indices[i]].position;
                const auto& p1 = prim.vertices[prim.indices[i + 1]].position;
                const auto& p2 = prim.vertices[prim.indices[i + 2]].position;

                const glm::vec3 w0 = glm::vec3(xform * glm::vec4(p0, 1.0f));
                const glm::vec3 w1 = glm::vec3(xform * glm::vec4(p1, 1.0f));
                const glm::vec3 w2 = glm::vec3(xform * glm::vec4(p2, 1.0f));

                dst.emplace_back(
                    JPH::Float3(w0.x, w0.y, w0.z),
                    JPH::Float3(w1.x, w1.y, w1.z),
                    JPH::Float3(w2.x, w2.y, w2.z));
                ++totalTris;
            }
        }
    }

    if (totalTris == 0) {
        return;
    }

    static constexpr uint64_t kSurfaceTagBase = 0x5000000000000000ull;
    for (uint32_t s = 0; s < 4; ++s) {
        if (buckets[s].empty()) continue;
        JPH::MeshShapeSettings meshSettings(buckets[s]);
        auto shapeResult = meshSettings.Create();
        if (shapeResult.HasError()) {
            ENGINE_ERROR("PhysicsWorld::CreateStaticCollidersFromModel error: {}", shapeResult.GetError().c_str());
            continue;
        }
        JPH::BodyCreationSettings bodySettings(
            shapeResult.Get(),
            JPH::RVec3::sZero(),
            JPH::Quat::sIdentity(),
            JPH::EMotionType::Static,
            Layers::StaticWorld);
        bodySettings.mUserData = kSurfaceTagBase | static_cast<uint64_t>(s);

        const JPH::BodyID id = m_physicsSystem->GetBodyInterface().CreateAndAddBody(
            bodySettings,
            JPH::EActivation::DontActivate);
        if (!id.IsInvalid()) {
            m_ownedBodies.push_back(id);
        }
    }
    ENGINE_INFO("Created static mesh collider ({} triangles)", totalTris);
}

void PhysicsWorld::DestroyBody(JPH::BodyID bodyId) {
    if (!m_initialized || bodyId.IsInvalid()) {
        return;
    }
    JPH::BodyInterface& bi = m_physicsSystem->GetBodyInterface();
    bi.RemoveBody(bodyId);
    bi.DestroyBody(bodyId);
    m_ownedBodies.erase(
        std::remove(m_ownedBodies.begin(), m_ownedBodies.end(), bodyId),
        m_ownedBodies.end());
}

RaycastHit PhysicsWorld::Raycast(
    const glm::vec3& origin,
    const glm::vec3& direction,
    float maxDistance,
    uint32_t layerMask) const {
    return RaycastIgnoringBody(origin, direction, maxDistance, JPH::BodyID(), layerMask);
}

RaycastHit PhysicsWorld::RaycastIgnoringBody(
    const glm::vec3& origin,
    const glm::vec3& direction,
    float maxDistance,
    JPH::BodyID ignoredBodyId,
    uint32_t layerMask) const {
    RaycastHit out;
    if (!m_initialized || maxDistance <= 0.0f) {
        return out;
    }

    const float len = glm::length(direction);
    if (len < 1e-6f) {
        return out;
    }
    const glm::vec3 normDir = direction / len;

    const JPH::RRayCast ray(
        JPH::RVec3(origin.x, origin.y, origin.z),
        JPH::Vec3(normDir.x, normDir.y, normDir.z) * maxDistance);

    JPH::RayCastResult hitResult;
    const MaskObjectLayerFilter objFilter(layerMask);
    const JPH::IgnoreSingleBodyFilter bodyFilter(ignoredBodyId);

    const bool hit = m_physicsSystem->GetNarrowPhaseQuery().CastRay(
        ray,
        hitResult,
        JPH::BroadPhaseLayerFilter(),
        objFilter,
        ignoredBodyId.IsInvalid() ? static_cast<const JPH::BodyFilter&>(JPH::BodyFilter()) : bodyFilter);

    if (!hit) {
        return out;
    }

    out.hit = true;
    out.distance = hitResult.mFraction * maxDistance;
    out.point = origin + normDir * out.distance;
    out.bodyId = hitResult.mBodyID;

    JPH::BodyLockRead lock(m_physicsSystem->GetBodyLockInterface(), hitResult.mBodyID);
    if (lock.Succeeded()) {
        const JPH::Body& body = lock.GetBody();
        out.userData = body.GetUserData();
        const JPH::Vec3 n = body.GetWorldSpaceSurfaceNormal(
            hitResult.mSubShapeID2,
            ray.GetPointOnRay(hitResult.mFraction));
        out.normal = glm::vec3(n.GetX(), n.GetY(), n.GetZ());
    }

    return out;
}

} // namespace engine::physics
