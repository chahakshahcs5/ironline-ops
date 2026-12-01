#include "gameplay/game_modes/GameModeConfig.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <nlohmann/json.hpp>

namespace gameplay::game_modes {

bool GameModeDatabase::LoadFromVfs(const std::string& path) {
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_ERROR("GameModeDatabase: failed to read '{}'", path);
        return false;
    }

    try {
        const auto root = nlohmann::json::parse(text);
        if (!root.contains("modes") || !root["modes"].is_array()) {
            return false;
        }
        m_modes.clear();
        for (const auto& m : root["modes"]) {
            GameModeDefinition def;
            def.id = m.at("id").get<std::string>();
            def.displayName = m.value("displayName", def.id);
            def.teamBased = m.value("teamBased", def.teamBased);
            def.teamCount = m.value("teamCount", def.teamCount);
            def.maxPlayers = m.value("maxPlayers", def.maxPlayers);
            def.durationSeconds = m.value("durationSeconds", def.durationSeconds);
            def.scoreLimit = m.value("scoreLimit", def.scoreLimit);
            def.respawnDelaySeconds = m.value("respawnDelaySeconds", def.respawnDelaySeconds);
            def.allowPerspectiveSwitch = m.value("allowPerspectiveSwitch", def.allowPerspectiveSwitch);
            def.requiredXp = m.value("requiredXp", uint64_t{0});
            def.requiredRank = m.value("requiredRank", 1u);
            m_modes.push_back(std::move(def));
        }
        ENGINE_INFO("Loaded {} game modes from '{}'", m_modes.size(), path);
        return !m_modes.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("GameModeDatabase parse error in '{}': {}", path, e.what());
        return false;
    }
}

const GameModeDefinition* GameModeDatabase::Find(const std::string& id) const {
    for (const auto& m : m_modes) {
        if (m.id == id) {
            return &m;
        }
    }
    return nullptr;
}

} // namespace gameplay::game_modes
