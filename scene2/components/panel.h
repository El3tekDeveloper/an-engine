#pragma once
#include <cassert>
#include "core/math/rect.h"
#include "scene2/component.h"
#include "scene2/components/transform.h"
#include "resources/style_box.h"

class [[export]] Panel : public Component {
public:
    Panel() = default;
    explicit Panel(StyleBox& style_box) : style_box(&style_box) {};

    StyleBox* style_box = nullptr;

    Rect get_rect() const {
        const Transform& transform = owner_scene->get_component<Transform>(owner);
        Vector3 position = transform.get_world_position();
        Vector3 size = transform.get_lossy_scale();
        return { position, size };
    }
};

