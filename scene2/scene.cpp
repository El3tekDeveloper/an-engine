#include "scene.h"
#include "core/debug/logger.h"
#include "ecs.h"
#include "registry.h"
#include "game_object.h"
#include <memory>
#include <unordered_map>
#include <vector>

ecs::ComponentType ecs::get_unique_id(const std::string& type_name) {
    static std::unordered_map<std::string, ComponentType> ids;
    return ids.try_emplace(type_name, static_cast<ComponentType>(ids.size())).first->second;
}

Scene::~Scene() {
    for (uint32_t index = 0; index < entities.size(); ++index) {
        const ComponentMask mask = entities[index].mask;
        entities[index].mask.reset();
        destruct_components(index, mask);
    }
}

void Scene::initialize() {
    registry = new ecs::Registry(*this);

    for (auto& system : systems) {
        system->awake(*this);
    }
    initialized = true;
}

void Scene::update() {
    for (auto& system : systems) {
        system->update_internal(*this);
    }
}

void Scene::draw(ViewPort& viewport, RenderData& rd) {
    for (auto& system : systems) {
        system->draw(*this, viewport, rd);
    }
}

void Scene::add_system(std::unique_ptr<System> system) {
    systems.push_back(std::move(system));
}

Component* Scene::get_component(Entity id, ComponentType type) {
    return static_cast<Component*>(component_pools[type]->get(entity::index(id)));
}

Entity Scene::create_entity() {
    if (!free_entities.empty()) {
        uint32_t index = free_entities.back();
        free_entities.pop_back();

        Entity new_id = entity::make(index, entity::version(entities[index].id));
        entities[index].id = new_id;
        entities[index].active = true;
        return entities[index].id;
    }
    
    entities.emplace_back(entity::make(entity::next_index(entities.size()), 0), ComponentMask());
    return entities.back().id;
}

void Scene::destroy(Entity id) {
    if (!is_alive(id))
        return;

    remove_parent(id);
    for (Entity child : entities[entity::index(id)].children)
        entities[entity::index(child)].parent = entity::INVALID;
    entities[entity::index(id)].children.clear();

    const uint32_t index = entity::index(id);
    const ComponentMask mask = entities[index].mask;

    Entity new_id = entity::make(entity::index(-1), entity::version(id) + 1);
    entities[index].id = new_id;
    entities[index].mask.reset();

    destruct_components(index, mask);
    free_entities.push_back(index);
}

void Scene::destruct_components(uint32_t index, const ComponentMask& mask) {
    for (size_t type = 0; type < component_pools.size(); ++type)
        if (mask.test(type))
            static_cast<Component*>(component_pools[type]->get(index))->~Component();
}

GameObject Scene::create_game_object() {
    Entity new_entity_id = create_entity();
    assign_component<Transform>(new_entity_id);
    return GameObject{ new_entity_id, this };
}

void Scene::destroy(GameObject game_object) {
    destroy(game_object.id);
}

void Scene::set_parent(Entity child, Entity parent) {
    if (!is_alive(child))
        return;

    for (Entity e = parent; is_alive(e); e = entities[entity::index(e)].parent) {
        if (e == child) {
            LOG_ERROR("Scene::set_parent: entity {} cannot be parented under itself or its own child", child);
            return;
        }
    }

    uint32_t child_index = entity::index(child);
    Entity old_parent = entities[child_index].parent;
 
    if (entity::is_valid(old_parent)) {
        auto& siblings = entities[entity::index(old_parent)].children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), child), siblings.end());
    }
 
    entities[child_index].parent = entity::INVALID;
 
    if (!is_alive(parent))
        return; // set_parent(child, INVALID) == remove_parent(child)
 
    entities[child_index].parent = parent;
    entities[entity::index(parent)].children.push_back(child);
}

void Scene::remove_parent(Entity child) {
    set_parent(child, entity::INVALID);
}
 
Entity Scene::get_parent(Entity child) const {
    return is_alive(child) ? entities[entity::index(child)].parent : entity::INVALID;
}

void Scene::set_active(Entity entity, bool value) {
    uint32_t idx = entity::index(entity);
    if (idx < entities.size() && entities[idx].id == entity)
        entities[idx].active = value;
}

bool Scene::is_active(Entity entity) const {
    uint32_t idx = entity::index(entity);
    return idx < entities.size()
        && entities[idx].id == entity
        && entities[idx].active;
}
 
const std::vector<Entity>& Scene::get_children(Entity parent) const {
    return entities[entity::index(parent)].children;
}
