#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gameplay::game_modes {

enum class MatchMutatorFlags : uint32_t {
    None = 0u,
    LowGravity = 1u << 0,
    OneHitKill = 1u << 1,
    HeadshotsOnly = 1u << 2,
    AllShotguns = 1u << 3,
    InfiniteAmmo = 1u << 4,
    HyperSpeed = 1u << 5
};

[[nodiscard]] constexpr bool HasMutator(uint32_t mask, MatchMutatorFlags flag) {
    return (mask & static_cast<uint32_t>(flag)) != 0u;
}

/// Curated match mutator playlist loaded from config/mutators.json.
struct MutatorPlaylistDef {
    std::string id = "standard";
    std::string name = "Standard Tactical";
    std::string description;
    uint32_t flags = 0;
    float gravityScale = 1.0f;
    float damageScale = 1.0f;
    float speedScale = 1.0f;
};

class MutatorDatabase {
public:
    bool LoadFromVfs(const std::string& path = "config/mutators.json");
    [[nodiscard]] const MutatorPlaylistDef* Find(const std::string& id) const;
    [[nodiscard]] const std::vector<MutatorPlaylistDef>& All() const { return m_playlists; }

    [[nodiscard]] static std::string DescribeFlags(uint32_t flags);

private:
    std::vector<MutatorPlaylistDef> m_playlists;
};

} // namespace gameplay::game_modes
