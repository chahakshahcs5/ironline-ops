#pragma once

#include <cstdint>
#include <glm/glm.hpp>
#include <string>
#include <vector>

namespace gameplay::player {

enum class OperatorAbility : uint8_t {
    None = 0,
    ShieldWall = 1,     // deploys a ballistic shield for a short time
    TacticalDash = 2,   // burst of forward momentum
    FieldMedic = 3,     // faster teammate revives
    ReconPulse = 4,     // reveals nearby enemies and paints them
    CorrosiveCloud = 5, // deploys armor-stripping slowing toxic hazard
    ActiveCloak = 6,    // optical camouflage hidden from UAVs, sentries & AI
    HoloDecoyDash = 7,  // forward dash leaving a synthetic gunfire decoy
    BreachCharge = 8    // directional concussive blast shattering barricades & shields
};

struct OperatorDefinition {
    std::string id = "vanguard";
    std::string name = "Vanguard";
    std::string role = "Assault Specialist";
    std::string description = "Balanced combat rig with reliable ballistic plating.";
    std::string modelPath = "models/characters/Soldier.glb";
    bool facesPositiveZ = false;
    uint32_t skinIndex = 0;

    uint32_t price = 0;
    float maxHealth = 100.0f;
    float maxArmor = 50.0f;
    float speedMult = 1.0f;
    float reloadMult = 1.0f;
    float creditMult = 1.0f;
    float headshotBonusMult = 1.0f;

    // Active ability & role synergies
    OperatorAbility ability = OperatorAbility::None;
    std::string abilityName = "None";
    std::string passiveDescription;
    float abilityCooldownSec = 18.0f;
    float reviveSpeedMult = 1.0f;
    float suppressionResistMult = 1.0f;
    bool hazardImmune = false;
    float blastResistMult = 1.0f;
    bool silentMovement = false;
    float gadgetDamageMult = 1.0f;

    glm::vec4 badgeColor{0.24f, 0.90f, 0.71f, 1.0f};
    glm::vec4 tintColor{1.0f, 1.0f, 1.0f, 1.0f};
};

[[nodiscard]] const char* OperatorAbilityDisplayName(OperatorAbility ability);

/// Data-driven catalog of playable Operator models and combat perks (inspired by Bastion PlayerModels).
class OperatorDatabase {
public:
    bool LoadFromVfs(const std::string& path = "config/operators.json");

    [[nodiscard]] const std::vector<OperatorDefinition>& All() const { return m_operators; }
    [[nodiscard]] const OperatorDefinition* Find(const std::string& id) const;
    [[nodiscard]] const OperatorDefinition* FindBySkinIndex(uint32_t skinIndex) const;
    [[nodiscard]] const OperatorDefinition& DefaultOperator() const;

private:
    std::vector<OperatorDefinition> m_operators;
};

} // namespace gameplay::player
