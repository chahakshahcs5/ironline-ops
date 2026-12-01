#include "gameplay/weapons/ThrowablesCatalog.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <nlohmann/json.hpp>

namespace gameplay::weapons {

namespace {
glm::vec4 ReadVec4(const nlohmann::json& arr, const glm::vec4& fallback) {
    if (!arr.is_array() || arr.size() < 4) return fallback;
    return glm::vec4(
        arr[0].get<float>(),
        arr[1].get<float>(),
        arr[2].get<float>(),
        arr[3].get<float>());
}

ThrowableEffectType DefaultEffectForKind(uint8_t kind) {
    switch (kind) {
    case 1: return ThrowableEffectType::Smoke;
    case 2: return ThrowableEffectType::Flash;
    case 3: return ThrowableEffectType::Incendiary;
    case 4: return ThrowableEffectType::Decoy;
    case 5: return ThrowableEffectType::Emp;
    default: return ThrowableEffectType::Explosive;
    }
}

ThrowableEffectType ParseEffectType(const std::string& val, uint8_t kindFallback) {
    if (val == "explosive") return ThrowableEffectType::Explosive;
    if (val == "smoke") return ThrowableEffectType::Smoke;
    if (val == "flash") return ThrowableEffectType::Flash;
    if (val == "incendiary") return ThrowableEffectType::Incendiary;
    if (val == "decoy") return ThrowableEffectType::Decoy;
    if (val == "emp") return ThrowableEffectType::Emp;
    return DefaultEffectForKind(kindFallback);
}
} // namespace

bool ThrowableDatabase::LoadFromVfs(const std::string& path) {
    m_throwables.clear();
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_WARN("ThrowableDatabase: failed to read '{}', using built-in defaults", path);
        m_throwables = {
            {"frag",    "M67 Frag",      "High-explosive fragmentation grenade.",          0, 300, 3, 2.4f,  7.5f, 125.0f, {0.98f, 0.27f, 0.33f, 1.0f}, ThrowableEffectType::Explosive,  0.0f, false, 0.0f, 0.55f, 32.0f},
            {"smoke",   "M18 Smoke",     "Dense tactical smoke screen breaking sightlines.", 1, 300, 3, 1.1f,  5.5f,   0.0f, {0.76f, 0.80f, 0.85f, 1.0f}, ThrowableEffectType::Smoke,      9.5f, false, 0.0f, 0.55f, 32.0f},
            {"flash",   "M84 Flashbang", "Blinding concussive flash stun grenade.",         2, 250, 3, 1.25f, 9.0f,  10.0f, {0.36f, 0.78f, 0.98f, 1.0f}, ThrowableEffectType::Flash,      2.6f, false, 0.0f, 0.55f, 32.0f},
            {"molotov", "TH3 Thermite",  "Scorching incendiary area-denial field.",         3, 450, 3, 0.75f, 4.8f,  35.0f, {0.95f, 0.62f, 0.16f, 1.0f}, ThrowableEffectType::Incendiary, 7.5f, true,  0.0f, 0.55f, 32.0f},
            {"decoy",   "M84 Decoy",     "Emits synthetic gunfire audio to lure hostiles.", 4, 200, 2, 0.90f, 34.0f,  0.0f, {0.35f, 0.85f, 0.95f, 1.0f}, ThrowableEffectType::Decoy,      9.0f, false, 0.0f, 0.55f, 34.0f},
            {"emp",     "M9 EMP Pulse",  "Disables UAV radar, strips shields, stuns bots.", 5, 400, 2, 0.80f, 8.5f,  25.0f, {0.22f, 0.72f, 1.00f, 1.0f}, ThrowableEffectType::Emp,        6.5f, true,  6.5f, 0.55f, 32.0f},
        };
        return false;
    }

    try {
        const auto j = nlohmann::json::parse(text);
        if (j.contains("throwables") && j["throwables"].is_array()) {
            for (const auto& item : j["throwables"]) {
                ThrowableDefinition t;
                t.id = item.value("id", std::string("frag"));
                t.name = item.value("name", t.id);
                t.description = item.value("description", std::string(""));
                t.kind = static_cast<uint8_t>(item.value("kind", 0));
                t.buyCost = item.value("buyCost", 300u);
                t.maxCarry = item.value("maxCarry", 3u);
                t.fuseSec = item.value("fuseSec", 2.0f);
                t.radiusMeters = item.value("radiusMeters", 6.0f);
                t.damage = item.value("damage", 100.0f);
                if (item.contains("accentColor")) t.accentColor = ReadVec4(item["accentColor"], t.accentColor);
                t.effectType = ParseEffectType(item.value("effectType", std::string("")), t.kind);
                const float defaultDuration = (t.effectType == ThrowableEffectType::Smoke) ? 9.5f
                    : (t.effectType == ThrowableEffectType::Flash ? 2.6f
                    : (t.effectType == ThrowableEffectType::Incendiary ? 7.5f
                    : (t.effectType == ThrowableEffectType::Decoy ? 9.0f
                    : (t.effectType == ThrowableEffectType::Emp ? 6.5f : 0.0f))));
                t.durationSec = item.value("durationSec", defaultDuration);
                t.explodeOnImpact = item.value("explodeOnImpact",
                    t.effectType == ThrowableEffectType::Incendiary || t.effectType == ThrowableEffectType::Emp);
                t.empDisableSec = item.value("empDisableSec", t.effectType == ThrowableEffectType::Emp ? t.durationSec : 0.0f);
                t.decoyIntervalSec = item.value("decoyIntervalSec", 0.55f);
                t.decoyPullRadius = item.value("decoyPullRadius", t.radiusMeters);
                m_throwables.push_back(std::move(t));
            }
        }
        ENGINE_INFO("Loaded ThrowableDatabase ({} throwables)", m_throwables.size());
        return !m_throwables.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("ThrowableDatabase parse error in '{}': {}", path, e.what());
        return false;
    }
}

const ThrowableDefinition* ThrowableDatabase::Find(const std::string& id) const {
    for (const auto& t : m_throwables) {
        if (t.id == id) return &t;
    }
    return nullptr;
}

const ThrowableDefinition* ThrowableDatabase::FindByKind(uint8_t kind) const {
    for (const auto& t : m_throwables) {
        if (t.kind == kind) return &t;
    }
    return nullptr;
}

} // namespace gameplay::weapons
