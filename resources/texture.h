#pragma once
#include "resources/image.h"
#include "resources/resource.h"
#include "resources/resource_manager.h"
#include <format>
#include <cstdint>

enum class TextureWrap {
    Repeat,
    MirroredRepeat,
    ClampEdge,
    ClampBorder,
};

enum class TextureFilter {
    Linear,
    Nearest
};

class Texture : public Resource {
public:
    Texture() = default;
    virtual ~Texture() = default;

    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;
    Texture(Texture&&) noexcept = default;
    Texture& operator=(Texture&&) noexcept = default;

    std::string to_inline() const {
        return std::format("{{width: {}, height: {}, filter: {}, wrap: {}, pixels: {}}}",
            image.get_width(), image.get_height(), (int)filter, (int)wrap, resource_file::base64_encode(image.pixels));
    }

    bool from_inline(std::string_view text) {
        int width = 0, height = 0, filter_value = (int)filter, wrap_value = (int)wrap;
        std::string pixels;
        resource_file::TextFields fields = {
            { "width",  get_type<int>(), &width },
            { "height", get_type<int>(), &height },
            { "filter", get_type<int>(), &filter_value },
            { "wrap",   get_type<int>(), &wrap_value },
            { "pixels", get_type<std::string>(), &pixels },
        };
        if (!resource_file::fields_from_inline(fields, text, "Texture")) return false;

        Image source;
        source.resize(width, height);
        if (width <= 0 || height <= 0
            || !resource_file::base64_decode(pixels, source.pixels)
            || source.pixels.size() != (size_t)width * height * 4) {
            LOG_ERROR("Texture: inline pixels do not match {}x{}", width, height);
            return false;
        }

        set_filter((TextureFilter)filter_value);
        set_wrap((TextureWrap)wrap_value);
        return load_image(std::move(source));
    }

    virtual bool load(const std::string& file_path) { return false; };
    virtual bool load_image(Image source) { return false; };
    virtual void bind(uint32_t slot = 0) const {};
    virtual void destroy() {};
    virtual bool is_valid() const { return false; };
    virtual void set_wrap(TextureWrap texture_warp) {};
    virtual void set_filter(TextureFilter texuter_filter) {};
    TextureFilter get_filter() const { return filter; }
    TextureWrap get_wrap() const { return wrap; }

    int get_width() const { return image.get_width(); }
    int get_height() const { return image.get_height(); }

    const Image& get_image() const { return image; }

protected:
    Image image;
    
    TextureWrap wrap = TextureWrap::ClampEdge;
    TextureFilter filter = TextureFilter::Linear;
};
