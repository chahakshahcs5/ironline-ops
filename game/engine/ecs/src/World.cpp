#include "engine/ecs/World.hpp"
#include "engine/ecs/Components.hpp"

namespace engine::ecs {

entt::entity World::CreateEntity(const std::string& name) {
    const entt::entity e = m_registry.create();
    m_registry.emplace<TransformComponent>(e);
    if (!name.empty()) {
        m_registry.emplace<NameComponent>(e, NameComponent{name});
    }
    return e;
}

void World::DestroyEntity(entt::entity entity) {
    if (m_registry.valid(entity)) {
        m_registry.destroy(entity);
    }
}

} // namespace engine::ecs
