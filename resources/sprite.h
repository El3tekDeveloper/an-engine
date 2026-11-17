#pragma once
#include "core/math/color.h"
#include "core/math/rect.h"
#include "core/math/matrix4.h"
#include "resources/resource.h"
#include "resources/texture.h"
#include "resources/resource_manager.h"
#include "core/math/vector2.h"
#include "core/utils/uid.h"
#include "core/debug/logger.h"
#include <algorithm>
#include <cmath>
#include <memory>

class Sprite : public Resource {
public:
    Sprite() = default;
    explicit Sprite(Texture* texture) : texture(texture) {
        if (texture) {
            rect = Rect(0, 0, texture->get_width(), texture->get_height());
        }
    }
    explicit Sprite(const std::string& path) {
        load(path);
    }
    virtual ~Sprite() = default;
    
    bool load(const std::string& file_path, const Rect& region_rect = {}) {
        if (file_path.ends_with(".sprite")) return Resource::load(file_path);

        Texture* tex = Resource::get<Texture>(file_path);
        if (!tex) {
            LOG_ERROR("Failed to load sprite texture: '{}'", file_path.c_str());
            return false;
        }

        path = file_path;
        texture = tex;
        rect = region_rect.size.x == 0.0f || region_rect.size.y == 0.0f ? Rect(0, 0, texture->get_width(), texture->get_height()) : region_rect;
        uid = make_uid(file_path);
        if (file_path.starts_with("shape://")) pixels_per_unit = (float)Image::SHAPE_SIZE;
        return true;
    }

    resource_file::TextFields text_fields() const {
        auto* self = const_cast<Sprite*>(this);
        return {
            { "texture",         get_type<Texture*>(), &self->texture },
            { "rect",            get_type<Rect>(),     &self->rect },
            { "pivot",           get_type<Vector2>(),  &self->pivot },
            { "pixels_per_unit", get_type<float>(),    &self->pixels_per_unit },
        };
    }

    
    bool is_valid() const {
        return texture && texture->is_valid();
    }

    Vector2 get_size() const { return get_region_size(rect); }

    // Size in world units of an arbitrary pixel region of this sprite's texture.
    Vector2 get_region_size(const Rect& region) const {
        return Vector2(
            (float)region.size.x / pixels_per_unit,
            (float)region.size.y / pixels_per_unit
        );
    }

    void get_uv_rect(Vector2& uv_min, Vector2& uv_max) const { get_region_uv(rect, uv_min, uv_max); }

    // UVs of an arbitrary pixel region of this sprite's texture (same layout as `rect`).
    void get_region_uv(const Rect& rect, Vector2& uv_min, Vector2& uv_max) const {
        if (!texture || texture->get_width() <= 0 || texture->get_height() <= 0) {
            uv_min = Vector2(0.0f, 0.0f);
            uv_max = Vector2(1.0f, 1.0f);
            return;
        }

        float tex_width  = (float)texture->get_width();
        float tex_height = (float)texture->get_height();

        float u0 = rect.position.x / tex_width;
        float u1 = (rect.position.x + rect.size.x) / tex_width;

        float v0 = 1.0f - ((rect.position.y + rect.size.y) / tex_height);
        float v1 = 1.0f - (rect.position.y / tex_height);

        uv_min = Vector2(u0, v0);
        uv_max = Vector2(u1, v1);
    }

    Texture* texture = nullptr;
    Rect rect;

    Vector2 pivot = Vector2(0.5f, 0.5f);

    float pixels_per_unit = 100.0f;

};

struct SpriteInstance {
    const Sprite* sprite = nullptr;
    Rect region;
    Matrix4 model = Matrix4::Identity;
    Color color = Color::White;
    bool flip_x = false;
    bool flip_y = false;
    int layer = 0;
};
