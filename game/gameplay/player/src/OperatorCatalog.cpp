#include "gameplay/player/OperatorCatalog.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <nlohmann/json.hpp>

namespace gameplay::player {

namespace {
glm::vec4 ReadVec4(const nlohmann::json& arr, const glm::vec4& fallback) {
    if (!arr.is_array() || arr.size() < 4) return fallback;
    return glm::vec4(
        arr[0].get<float>(),
        arr[1].get<float>(),
        arr[2].get<float>(),
        arr[3].get<float>());
}

const OperatorDefinition& FallbackDefault() {
    static const OperatorDefinition kDef{};
    return kDef;
}
} // namespace

const char* OperatorAbilityDisplayName(OperatorAbility ability) {
    switch (ability) {
    case OperatorAbility::ShieldWall: return "SHIELD WALL";
    case OperatorAbility::TacticalDash: return "TACTICAL DASH";
    case OperatorAbility::FieldMedic: return "FIELD MEDIC";
    case OperatorAbility::ReconPulse: return "RECON PULSE";
    case OperatorAbility::CorrosiveCloud: return "CORROSIVE CLOUD";
    case OperatorAbility::ActiveCloak: return "ACTIVE CLOAK";
    case OperatorAbility::HoloDecoyDash: return "HOLO-DECOY DASH";
    case OperatorAbility::BreachCharge: return "BREACH CHARGE";
    default: return "ABILITY";
    }
}

bool OperatorDatabase::LoadFromVfs(const std::string& path) {
    m_operators.clear();
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_WARN("OperatorDatabase: failed to read '{}', using built-in defaults", path);
        m_operators.push_back(FallbackDefault());
        return false;
    }

    try {
        const auto j = nlohmann::json::parse(text);
        if (j.contains("operators") && j["operators"].is_array()) {
            for (const auto& item : j["operators"]) {
                OperatorDefinition op;
                op.id = item.value("id", std::string("vanguard"));
                op.name = item.value("name", op.id);
                op.role = item.value("role", std::string("Operator"));
                op.description = item.value("description", std::string(""));
                op.modelPath = item.value("modelPath", std::string("models/characters/Soldier.glb"));
                op.facesPositiveZ = item.value("facesPositiveZ", false);
                op.skinIndex = item.value("skinIndex", 0u);
                op.price = item.value("price", 0u);
                op.maxHealth = item.value("maxHealth", 100.0f);
                op.maxArmor = item.value("maxArmor", 50.0f);
                op.speedMult = item.value("speedMult", 1.0f);
                op.reloadMult = item.value("reloadMult", 1.0f);
                op.creditMult = item.value("creditMult", 1.0f);
                op.headshotBonusMult = item.value("headshotBonusMult", 1.0f);
                op.ability = static_cast<OperatorAbility>(item.value("ability", 0u));
                op.abilityName = item.value("abilityName", std::string(OperatorAbilityDisplayName(op.ability)));
                op.passiveDescription = item.value("passiveDescription", std::string(""));
                op.abilityCooldownSec = item.value("abilityCooldownSec", op.abilityCooldownSec);
                op.reviveSpeedMult = item.value("reviveSpeedMult", op.reviveSpeedMult);
                op.suppressionResistMult = item.value("suppressionResistMult", op.suppressionResistMult);
                op.hazardImmune = item.value("hazardImmune", op.hazardImmune);
                op.blastResistMult = item.value("blastResistMult", op.blastResistMult);
                op.silentMovement = item.value("silentMovement", op.silentMovement);
                op.gadgetDamageMult = item.value("gadgetDamageMult", op.gadgetDamageMult);
                if (item.contains("badgeColor")) op.badgeColor = ReadVec4(item["badgeColor"], op.badgeColor);
                if (item.contains("tintColor")) op.tintColor = ReadVec4(item["tintColor"], op.tintColor);
                m_operators.push_back(std::move(op));
            }
        }
        if (m_operators.empty()) {
            m_operators.push_back(FallbackDefault());
        }
        ENGINE_INFO("Loaded OperatorDatabase ({} operators)", m_operators.size());
        return true;
    } catch (const std::exception& e) {
        ENGINE_ERROR("OperatorDatabase parse error in '{}': {}", path, e.what());
        m_operators.push_back(FallbackDefault());
        return false;
    }
}

const OperatorDefinition* OperatorDatabase::Find(const std::string& id) const {
    for (const auto& op : m_operators) {
        if (op.id == id) return &op;
    }
    return nullptr;
}

const OperatorDefinition* OperatorDatabase::FindBySkinIndex(uint32_t skinIndex) const {
    for (const auto& op : m_operators) {
        if (op.skinIndex == skinIndex) return &op;
    }
    return m_operators.empty() ? nullptr : &m_operators.front();
}

const OperatorDefinition& OperatorDatabase::DefaultOperator() const {
    return m_operators.empty() ? FallbackDefault() : m_operators.front();
}

} // namespace gameplay::player
