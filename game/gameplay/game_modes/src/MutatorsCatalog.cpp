#include "gameplay/game_modes/MutatorsCatalog.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <nlohmann/json.hpp>

namespace gameplay::game_modes {

namespace {
uint32_t ParseFlag(const std::string& flag) {
    if (flag == "low_gravity") return static_cast<uint32_t>(MatchMutatorFlags::LowGravity);
    if (flag == "one_hit_kill") return static_cast<uint32_t>(MatchMutatorFlags::OneHitKill);
    if (flag == "headshots_only") return static_cast<uint32_t>(MatchMutatorFlags::HeadshotsOnly);
    if (flag == "all_shotguns") return static_cast<uint32_t>(MatchMutatorFlags::AllShotguns);
    if (flag == "infinite_ammo") return static_cast<uint32_t>(MatchMutatorFlags::InfiniteAmmo);
    if (flag == "hyper_speed") return static_cast<uint32_t>(MatchMutatorFlags::HyperSpeed);
    return 0u;
}
} // namespace

bool MutatorDatabase::LoadFromVfs(const std::string& path) {
    m_playlists.clear();
    std::string text;
    if (!engine::core::Vfs::ReadText(path, text)) {
        ENGINE_WARN("MutatorDatabase: failed to read '{}', using built-in playlists", path);
        m_playlists = {
            {"standard", "Standard Tactical", "Default balanced tactical ruleset.", 0u, 1.0f, 1.0f, 1.0f},
            {"moon_arena", "Lunar Shotguns", "Low gravity and shotguns only.",
             static_cast<uint32_t>(MatchMutatorFlags::LowGravity) | static_cast<uint32_t>(MatchMutatorFlags::AllShotguns),
             0.48f, 1.15f, 1.12f},
        };
        return false;
    }

    try {
        const auto root = nlohmann::json::parse(text);
        if (root.contains("playlists") && root["playlists"].is_array()) {
            for (const auto& item : root["playlists"]) {
                MutatorPlaylistDef p;
                p.id = item.value("id", std::string("standard"));
                p.name = item.value("name", p.id);
                p.description = item.value("description", std::string(""));
                p.gravityScale = item.value("gravityScale", 1.0f);
                p.damageScale = item.value("damageScale", 1.0f);
                p.speedScale = item.value("speedScale", 1.0f);
                if (item.contains("flags") && item["flags"].is_array()) {
                    for (const auto& f : item["flags"]) {
                        if (f.is_string()) {
                            p.flags |= ParseFlag(f.get<std::string>());
                        }
                    }
                }
                m_playlists.push_back(std::move(p));
            }
        }
        ENGINE_INFO("Loaded {} mutator playlists from '{}'", m_playlists.size(), path);
        return !m_playlists.empty();
    } catch (const std::exception& e) {
        ENGINE_ERROR("MutatorDatabase parse error in '{}': {}", path, e.what());
        return false;
    }
}

const MutatorPlaylistDef* MutatorDatabase::Find(const std::string& id) const {
    for (const auto& p : m_playlists) {
        if (p.id == id) return &p;
    }
    return nullptr;
}

std::string MutatorDatabase::DescribeFlags(uint32_t flags) {
    if (flags == 0u) return "STANDARD";
    std::string out;
    auto add = [&](MatchMutatorFlags flag, const char* label) {
        if (HasMutator(flags, flag)) {
            if (!out.empty()) out += " | ";
            out += label;
        }
    };
    add(MatchMutatorFlags::LowGravity, "LOW GRAVITY");
    add(MatchMutatorFlags::OneHitKill, "INSTAGIB");
    add(MatchMutatorFlags::HeadshotsOnly, "HEADSHOTS ONLY");
    add(MatchMutatorFlags::AllShotguns, "SHOTGUNS ONLY");
    add(MatchMutatorFlags::InfiniteAmmo, "INFINITE AMMO");
    add(MatchMutatorFlags::HyperSpeed, "HYPER SPEED");
    return out;
}

} // namespace gameplay::game_modes
