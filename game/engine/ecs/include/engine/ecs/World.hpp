#pragma once

#include "engine/ecs/SimulationClock.hpp"
#include <entt/entt.hpp>
#include <string>

namespace engine::ecs {

/// Owns the EnTT entity registry and simulation tick clock.
class World {
public:
    explicit World(float fixedDt = 1.0f / 60.0f) : m_clock(fixedDt) {}

    entt::entity CreateEntity(const std::string& name = "");
    void DestroyEntity(entt::entity entity);

    [[nodiscard]] entt::registry& Registry() { return m_registry; }
    [[nodiscard]] const entt::registry& Registry() const { return m_registry; }

    [[nodiscard]] SimulationClock& Clock() { return m_clock; }
    [[nodiscard]] const SimulationClock& Clock() const { return m_clock; }

private:
    entt::registry m_registry;
    SimulationClock m_clock;
};

} // namespace engine::ecs
