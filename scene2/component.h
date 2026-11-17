#pragma once
#include "core/utils/demangle.h"
#include "scene2/ecs.h"
#include <tools/reflector/runtime/type_registry.h>
#include <string>

class Scene;

struct [[export]] Component {
    Component() = default;
    virtual ~Component() = default;

    Component(const Component& other) : active(other.active) {}
    Component& operator=(const Component& other) {
        active = other.active;
        return *this;
    }

    [[export]] bool active = true;
    ecs::Entity owner = ecs::entity::INVALID;
    Scene* owner_scene = nullptr;
    
    virtual inline std::string get_type_name() const {
        return type_name(*this);
    }
};

