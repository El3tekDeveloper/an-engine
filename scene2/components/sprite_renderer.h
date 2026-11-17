#pragma once
#include "scene2/component.h"
#include "resources/sprite.h"

struct [[export]] SpriteRenderer : public Component {
    SpriteRenderer() = default;
    explicit SpriteRenderer(const Sprite* sprite) : sprite(sprite) {}
    
    [[export]] const Sprite* sprite = nullptr;
    [[export]] Rect region;
    [[export]] Color color = Color::White;
 
    [[export]] bool visible = true;
    [[export]] bool flip_x = false;
    [[export]] bool flip_y = false;
 
    [[export]] int layer = 0;

    bool has_region() const { return region.size.x > 0.0f && region.size.y > 0.0f; }
    Rect get_rect() const { return has_region() ? region : (sprite ? sprite->rect : Rect()); }
};

