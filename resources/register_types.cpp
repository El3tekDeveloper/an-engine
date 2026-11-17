#include "render/viewport.h"
#include "resources/material.h"
#include "resources/mesh.h"
#include "resources/resource.h"
#include "resources/sprite.h"
#include "resources/sprite_atlas.h"
#include "resources/style_box.h"
#include "resources/texture.h"
#include "tools/reflector/runtime/type_registry.h"
#include <format>
#include <string>

namespace {

std::vector<std::string_view> bracket_parts(std::string_view str, size_t count) {
    std::string_view inner = resource_file::unwrap(str);
    if (inner.data() == nullptr) return {};
    auto parts = split_top_level(inner);
    return parts.size() == count ? parts : std::vector<std::string_view>{};
}

template<typename T>
bool parse_as(std::string_view str, T& out) {
    return get_type<T>()->from_string_value(trim(std::string(str)), &out);
}

template<typename T>
std::string text_of(const T& value) {
    return get_type<T>()->to_string_value(&value);
}

Sprite* load_sprite(const std::string& path) {
    size_t hash = path.find('#');
    if (hash == std::string::npos) return Resource::get<Sprite>(path);

    SpriteAtlas* atlas = Resource::get<SpriteAtlas>(path.substr(0, hash));
    const Sprite* sprite = atlas ? atlas->get(path.substr(hash + 1)) : nullptr;
    if (!sprite) LOG_ERROR("No sprite '{}'", path);
    return const_cast<Sprite*>(sprite);
}

}

const bool resources_registered = [] {
    register_type<Resource>(
        "Resource",
        [](const void* p) -> std::string {
            const auto& r = *static_cast<const Resource*>(p);
            return r.path.empty() ? std::format("[{}]", r.get_uid()) : std::format("[{}]", r.path);
        },
        nullptr,
        nullptr,
        TypeKind::Class
    );

    register_type<Vertex>(
        "Vertex",
        [](const void* p) -> std::string {
            const auto& v = *static_cast<const Vertex*>(p);
            return std::format("[{}, {}, {}, {}, {}]",
                text_of(v.position), text_of(v.normal), text_of(v.uv), text_of(v.color), text_of(v.tangent));
        },
        [](std::string_view str, void* p) -> bool {
            auto& v = *static_cast<Vertex*>(p);
            auto parts = bracket_parts(str, 5);
            return !parts.empty()
                && parse_as(parts[0], v.position) && parse_as(parts[1], v.normal) && parse_as(parts[2], v.uv)
                && parse_as(parts[3], v.color) && parse_as(parts[4], v.tangent);
        },
        nullptr,
        TypeKind::Class
    );

    register_type<SubMesh>(
        "SubMesh",
        [](const void* p) -> std::string {
            const auto& s = *static_cast<const SubMesh*>(p);
            return std::format("[{}, {}, {}]", s.index_offset, s.index_count, s.material_index);
        },
        [](std::string_view str, void* p) -> bool {
            auto& s = *static_cast<SubMesh*>(p);
            auto parts = bracket_parts(str, 3);
            return !parts.empty()
                && parse_as(parts[0], s.index_offset) && parse_as(parts[1], s.index_count) && parse_as(parts[2], s.material_index);
        },
        nullptr,
        TypeKind::Class
    );

    register_type<SpriteAtlas::Region>(
        "SpriteAtlas::Region",
        [](const void* p) -> std::string {
            const auto& r = *static_cast<const SpriteAtlas::Region*>(p);
            return std::format("[{}, {}, {}]", r.name, text_of(r.rect), text_of(r.pivot));
        },
        [](std::string_view str, void* p) -> bool {
            auto& r = *static_cast<SpriteAtlas::Region*>(p);
            auto parts = bracket_parts(str, 3);
            if (parts.empty()) return false;
            r.name = trim(std::string(parts[0]));
            return parse_as(parts[1], r.rect) && parse_as(parts[2], r.pivot);
        },
        nullptr,
        TypeKind::Class
    );

    register_type<Texture>("Texture", nullptr, nullptr, nullptr, TypeKind::Class);
    resource_file::bind<Texture>();

    register_type<Sprite>(
        "Sprite",
        nullptr,
        [](std::string_view str, void* p) -> bool {
            Sprite* src = resource_file::resolve<Sprite>(str);
            if (!src) return false;
            *static_cast<Sprite*>(p) = *src;
            return true;
        },
        nullptr,
        TypeKind::Class
    );
    resource_file::bind<Sprite>(&load_sprite);

    register_type<SpriteAtlas>("SpriteAtlas", nullptr, nullptr, nullptr, TypeKind::Class);
    resource_file::bind<SpriteAtlas>();

    register_type<Material>("Material", nullptr, nullptr, nullptr, TypeKind::Class);
    resource_file::bind<Material>();

    register_type<Mesh>("Mesh", nullptr, nullptr, nullptr, TypeKind::Class);
    resource_file::bind<Mesh>();
    
    register_type<StyleBox>("StyleBox", nullptr, nullptr, nullptr, TypeKind::Class);
    resource_file::bind<StyleBox>();
    
    register_type<ViewPort>(
        "ViewPort",
        [](const void* p) -> std::string {
            const auto& v = *static_cast<const ViewPort*>(p);
            return std::format("[{},{}]", v.width, v.height);
        },
        nullptr,
        nullptr,
        TypeKind::Class
    );

    return true;
}();
