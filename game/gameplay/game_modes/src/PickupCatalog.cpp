#include "gameplay/game_modes/PickupCatalog.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <nlohmann/json.hpp>

namespace gameplay::game_modes {

bool PickupDatabase::LoadFromVfs(const std::string& vfsPath) {
    std::string text;
    if (!engine::core::Vfs::ReadText(vfsPath, text)) {
        ENGINE_ERROR("PickupDatabase: failed to read '{}'", vfsPath);
        return false;
    }

    try {
        const nlohmann::json root = nlohmann::json::parse(text);
        if (!root.contains("pickups") || !root["pickups"].is_array()) {
            ENGINE_ERROR("PickupDatabase: missing 'pickups' array in '{}'", vfsPath);
            return false;
        }

        m_defs.clear();
        for (const auto& j : root["pickups"]) {
            PickupDefinition d;
            d.id = j.value("id", std::string(""));
            if (d.id.empty()) {
                continue;
            }
            d.displayName = j.value("displayName", d.id);
            d.kind = static_cast<uint8_t>(j.value("kind", 0));
            d.respawnSec = j.value("respawnSec", 20.0f);
            d.radiusMeters = j.value("radiusMeters", 1.55f);
            d.healAmount = j.value("healAmount", 0.0f);
            d.armorAmount = j.value("armorAmount", 0.0f);
            d.ammoMagazines = j.value("ammoMagazines", 0u);
            d.throwableKind = static_cast<uint8_t>(j.value("throwableKind", 0));
            d.throwableCount = j.value("throwableCount", 0u);
            d.creditsAmount = j.value("creditsAmount", 0);
            d.durationSec = j.value("durationSec", 0.0f);
            d.speedMult = j.value("speedMult", 1.0f);
            d.regenPerSec = j.value("regenPerSec", 0.0f);
            if (j.contains("accentColor") && j["accentColor"].is_array() && j["accentColor"].size() >= 4) {
                d.accentColor = glm::vec4(
                    j["accentColor"][0].get<float>(),
                    j["accentColor"][1].get<float>(),
                    j["accentColor"][2].get<float>(),
                    j["accentColor"][3].get<float>());
            }
            m_defs.push_back(std::move(d));
        }

        m_spawns.clear();
        if (root.contains("arenaSpawns") && root["arenaSpawns"].is_array()) {
            for (const auto& s : root["arenaSpawns"]) {
                PickupSpawnSpec sp;
                sp.pickupId = s.value("pickupId", std::string(""));
                if (sp.pickupId.empty()) {
                    continue;
                }
                sp.normX = s.value("normX", 0.0f);
                sp.normZ = s.value("normZ", 0.0f);
                m_spawns.push_back(std::move(sp));
            }
        }

        ENGINE_INFO("Loaded PickupDatabase ({} definitions, {} arena spawns)", m_defs.size(), m_spawns.size());
        return !m_defs.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("PickupDatabase parse error in '{}': {}", vfsPath, e.what());
        return false;
    }
}

const PickupDefinition* PickupDatabase::Find(const std::string& id) const {
    for (const auto& d : m_defs) {
        if (d.id == id) {
            return &d;
        }
    }
    return nullptr;
}

const PickupDefinition* PickupDatabase::FindByKind(uint8_t kind) const {
    for (const auto& d : m_defs) {
        if (d.kind == kind) {
            return &d;
        }
    }
    return nullptr;
}

} // namespace gameplay::game_modes
