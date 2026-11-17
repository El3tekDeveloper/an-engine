#pragma once
#include "sprite.h"
#include "core/math/vector2i.h"
#include "resources/resource.h"
#include <cstring>
#include <string>
#include <deque>
#include <vector>
#include <unordered_map>
#include <filesystem>

class [[export]] SpriteAtlas : public Resource {
public:
    struct Region {
        std::string name;
        Rect rect;
        Vector2 pivot = Vector2(0.5f, 0.5f);
    };

    SpriteAtlas() = default;
    explicit SpriteAtlas(Texture* texture) : texture(texture) {}
    virtual ~SpriteAtlas() = default;

    bool load(const std::string& file_path) {
        if (file_path.ends_with(".atlas")) {
            AtlasData data;
            if (!resource_file::read_file(file_path, data.fields(), &uid)) return false;
            path = file_path;
            return apply(data, file_path);
        }

        texture = Resource::get<Texture>(file_path);
        if (!texture || !texture->is_valid()) {
            LOG_ERROR("Failed to load atlas texture: '{}'", file_path);
            return false;
        }
        path = file_path;
        return true;
    }

    bool save(const std::string& file_path) {
        AtlasData data = snapshot();
        if (uid == UID_INVALID) uid = make_uid(file_path);
        if (!resource_file::write_file(file_path, uid, data.fields())) return false;

        path = file_path;
        for (size_t i = 0; i < sprites.size(); ++i) name_sprite(sprites[i], regions[i].name);
        return true;
    }

    std::string to_inline() const {
        AtlasData data = snapshot();
        return resource_file::fields_to_inline(data.fields());
    }

    bool from_inline(std::string_view text) {
        AtlasData data;
        if (!resource_file::fields_from_inline(data.fields(), text, "SpriteAtlas")) return false;
        return apply(data, "SpriteAtlas");
    }

    const Sprite* add_region(const Region& region) {
        if (!texture) {
            LOG_ERROR("Cannot add region '{}': atlas has no texture", region.name);
            return nullptr;
        }
        if (names_map.contains(region.name)) {
            LOG_ERROR("Region '{}' already exists in atlas", region.name);
            return nullptr;
        }

        Sprite& sprite = sprites.emplace_back(texture);
        sprite.rect = region.rect;
        sprite.pivot = region.pivot;
        sprite.pixels_per_unit = pixels_per_unit;
        name_sprite(sprite, region.name);

        names_map[region.name] = sprites.size() - 1;
        regions.push_back(region);
        return &sprite;
    }

    void add_regions(const std::vector<Region>& new_regions) {
        for (const Region& region : new_regions) {
            add_region(region);
        }
    }

    void slice_grid(Vector2i cell_size = Vector2i(16, 16), Vector2 pivot = Vector2(0.5f, 0.5f)) {
        if (!texture || cell_size.x <= 0 || cell_size.y <= 0) return;

        int columns = texture->get_width() / cell_size.x;
        int rows = texture->get_height() / cell_size.y;

        const Image& img = texture->get_image();
        const std::string& source = !path.empty() ? path : texture->path;
        std::string stem = source.empty() ? "region" : std::filesystem::path(source).stem().string();

        for (int y = 0; y < rows; y++) {
            for (int x = 0; x < columns; x++) {
                Region region;
                region.name = stem + "_" + std::to_string(y * columns + x);
                region.rect.position = Vector2((float)(cell_size.x * x), (float)(cell_size.y * y));
                region.rect.size = Vector2((float)cell_size.x, (float)cell_size.y);
                region.pivot = pivot;
                if (names_map.contains(region.name)) continue;

                int check_y = img.get_height() - cell_size.y * (y + 1);
                if (!img.is_area_transparent(cell_size.x * x, check_y, cell_size.x, cell_size.y))
                    add_region(region);
            }
        }
    }

    const Sprite* get(const std::string& name) const {
        auto it = names_map.find(name);
        return it != names_map.end() ? &sprites[it->second] : nullptr;
    }

    const Sprite* get(size_t index) const {
        return index < sprites.size() ? &sprites[index] : nullptr;
    }

    const std::vector<Region>& get_regions() const { return regions; }
    size_t count() const { return sprites.size(); }
    bool is_valid() const { return texture && texture->is_valid(); }

    Texture* texture = nullptr;
    float pixels_per_unit = 100.0f;

private:
    struct AtlasData {
        Texture* texture = nullptr;
        float pixels_per_unit = 100.0f;
        std::vector<Region> regions;

        resource_file::TextFields fields() {
            return {
                { "texture", get_type<Texture*>(), &texture },
                { "pixels_per_unit", get_type<float>(), &pixels_per_unit },
                { "regions", get_type<std::vector<Region>>(), &regions },
            };
        }
    };

    std::vector<Region> regions;
    std::deque<Sprite> sprites;
    std::unordered_map<std::string, size_t> names_map;

    AtlasData snapshot() const {
        return { texture, pixels_per_unit, regions };
    }

    bool apply(const AtlasData& data, std::string_view owner) {
        if (!data.texture || !data.texture->is_valid()) {
            LOG_ERROR("Atlas '{}' has no valid texture", owner);
            return false;
        }
        texture = data.texture;
        pixels_per_unit = data.pixels_per_unit;
        regions.clear();
        sprites.clear();
        names_map.clear();
        add_regions(data.regions);
        return true;
    }

    void name_sprite(Sprite& sprite, const std::string& region_name) const {
        sprite.path = path.empty() ? "" : path + "#" + region_name;
        sprite.set_uuid(sprite.path.empty() ? UID_INVALID : make_uid(sprite.path));
    }
};
