#pragma once

#include "engine/input/InputActions.hpp"
#include "gameplay/ai/BehaviorTree.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <vector>

namespace engine::physics {
class PhysicsWorld;
}

namespace gameplay::ai {

class NavMesh;

enum class BotDifficulty : uint8_t {
    Easy = 0,
    Normal = 1,
    Hard = 2,
    Expert = 3
};

enum class BotSquadOrder : uint8_t {
    Autonomous = 0,
    FollowMe = 1,
    HoldPosition = 2,
    RushObjective = 3,
    CoverMe = 4
};

enum class BotArchetype : uint8_t {
    Balanced = 0,
    Breacher = 1,
    Support = 2,
    Marksman = 3,
    Medic = 4
};

struct BotDifficultyProfile {
    float reactionTimeSec = 0.35f;
    float aimSpeedDegPerSec = 200.0f;
    float aimErrorDeg = 2.5f;
    float visionRangeMeters = 32.0f;
    float visionFovDeg = 105.0f;
    float hearingRangeMeters = 18.0f;
    float burstDurationSec = 0.45f;
    float burstPauseSec = 0.35f;
    bool usesTacticalStrafe = true;
    bool retreatsWhenLowHealth = true;
};

struct PerceivedTarget {
    uint32_t actorId = 0;
    uint8_t teamId = 0;
    glm::vec3 position{0.0f};
    glm::vec3 eyePosition{0.0f};
    bool isFiringRecently = false;
    bool isCloaked = false;
};

struct BotSelfState {
    uint32_t actorId = 0;
    uint8_t teamId = 0;
    glm::vec3 position{0.0f};
    glm::vec3 eyePosition{0.0f};
    float currentYawDeg = -90.0f;
    float currentPitchDeg = 0.0f;
    float healthRatio = 1.0f;
    float suppression = 0.0f; // 0..1 incoming-fire pressure; bots seek cover and fire less accurately
    uint32_t ammoInMag = 30;
    uint32_t reserveAmmo = 90;
    bool isReloading = false;
    bool isMeleeWeapon = false;
    float envVisibilityMult = 1.0f;
    float armorRatio = 1.0f;
    uint32_t spareArmorPlates = 0;
    bool abilityReady = false;
    bool hasDownedAllyNearby = false;
    glm::vec3 downedAllyPos{0.0f};
    std::array<uint32_t, 6> throwableCounts{}; // 0=Frag, 1=Smoke, 2=Flash, 3=Molotov, 4=Decoy, 5=EMP
    bool hasObjectiveTarget = false;
    glm::vec3 objectiveTargetPos{0.0f};
    bool hasJumpPad = false;
    glm::vec3 nearestJumpPadPos{0.0f};
};

/// Behavior-tree-driven tactical AI controller producing PlayerInputCmds
/// for shared CharacterController & WeaponInstance simulation.
class BotBrain {
public:
    explicit BotBrain(BotDifficulty difficulty = BotDifficulty::Normal, uint32_t seed = 1);

    void SetDifficulty(BotDifficulty difficulty);
    [[nodiscard]] BotDifficulty Difficulty() const { return m_difficulty; }
    [[nodiscard]] const BotDifficultyProfile& Profile() const { return m_profile; }

    void SetArchetype(BotArchetype archetype) { m_archetype = archetype; }
    [[nodiscard]] BotArchetype Archetype() const { return m_archetype; }

    void SetSquadOrder(BotSquadOrder order, const glm::vec3& anchorPos);
    [[nodiscard]] BotSquadOrder SquadOrder() const { return m_squadOrder; }
    [[nodiscard]] const glm::vec3& SquadOrderAnchor() const { return m_orderAnchorPos; }

    void Reset();

    engine::input::PlayerInputCmd Think(
        const BotSelfState& self,
        const std::vector<PerceivedTarget>& candidates,
        const std::vector<glm::vec3>& patrolWaypoints,
        const NavMesh* navMesh,
        const engine::physics::PhysicsWorld* physics,
        float fixedDt);

    [[nodiscard]] bool HasVisibleEnemy() const { return m_hasVisibleEnemy; }
    [[nodiscard]] uint32_t TargetActorId() const { return m_targetActorId; }

private:
    struct Blackboard {
        BotBrain* brain = nullptr;
        BotSelfState self{};
        const NavMesh* navMesh = nullptr;
        const std::vector<glm::vec3>* patrolWaypoints = nullptr;
        float fixedDt = 1.0f / 60.0f;

        bool enemyVisible = false;
        bool hasMemoryTarget = false;
        glm::vec3 enemyPos{0.0f};
        glm::vec3 enemyAimPos{0.0f};
        glm::vec3 desiredMoveTarget{0.0f};
        bool wantsMove = false;
        bool wantsSprint = false;
        bool wantsCrouch = false;
        bool wantsFire = false;
        bool wantsReload = false;
        bool wantsAds = false;
        bool wantsUsePlate = false;
        bool wantsAbility = false;
        bool wantsThrow = false;
        uint8_t throwKind = 0;
        bool wantsInteract = false;
        float strafeDir = 0.0f;
    };

    void BuildTree();
    void UpdatePerception(
        const BotSelfState& self,
        const std::vector<PerceivedTarget>& candidates,
        const engine::physics::PhysicsWorld* physics,
        float fixedDt);
    void MoveAlongPath(Blackboard& bb, const glm::vec3& destination);

    BotDifficulty m_difficulty = BotDifficulty::Normal;
    BotArchetype m_archetype = BotArchetype::Balanced;
    BotDifficultyProfile m_profile{};
    uint32_t m_rngState = 1;
    uint32_t m_seq = 0;
    float m_throwCooldownTimer = 0.0f;
    float m_plateCooldownTimer = 0.0f;
    float m_abilityCooldownTimer = 0.0f;

    bool m_hasVisibleEnemy = false;
    uint32_t m_targetActorId = 0;
    glm::vec3 m_lastKnownEnemyPos{0.0f};
    float m_memoryTimer = 0.0f;
    float m_reactionTimer = 0.0f;
    float m_perceptionScanTimer = 0.0f;
    float m_lastEnvVisibilityMult = 1.0f;
    float m_burstTimer = 0.0f;
    bool m_inBurstPause = false;
    float m_strafeSwitchTimer = 0.0f;
    float m_strafeSign = 1.0f;

    std::vector<glm::vec3> m_path;
    size_t m_pathIndex = 0;
    float m_repathTimer = 0.0f;
    glm::vec3 m_patrolGoal{0.0f};
    bool m_hasPatrolGoal = false;

    BotSquadOrder m_squadOrder = BotSquadOrder::Autonomous;
    glm::vec3 m_orderAnchorPos{0.0f};

    std::unique_ptr<BTNode<Blackboard>> m_root;
};

} // namespace gameplay::ai
