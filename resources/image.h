#pragma once
#include "core/io/path.h"
#include "core/debug/logger.h"
#include "stb_image.h"
#include <algorithm>
#include <cmath>
#include <vector>
#include <string>

class Image{
public:
    Image() = default;
    ~Image() = default;

    bool load_from_file(const std::string& path, bool flip = true) {
        int channels;
        stbi_set_flip_vertically_on_load(flip);
        unsigned char* data = stbi_load(IO::resolve_path(path).c_str(), &width, &height, &channels, 4);
        if (!data) return false;

        pixels.assign(data, data + width * height * 4);
        stbi_image_free(data);
        return true;
    }
    
    int get_width() const { return width; }
    int get_height() const { return height; }
    
    void resize(int w, int h) {
        width = w;
        height = h;
        pixels.resize(width * height * 4);
    }
    
    bool is_area_transparent(int x, int y, int w, int h) const {
        int x0 = std::max(x, 0), y0 = std::max(y, 0);
        int x1 = std::min(x + w, width);
        int y1 = std::min(y + h, height);

        for (int row = y0; row < y1; ++row)
            for (int col = x0; col < x1; ++col)
                if (pixels[(static_cast<size_t>(row) * width + col) * 4 + 3] != 0)
                    return false;
        return true;
    }
    
    size_t size() const { return pixels.size(); }
    const unsigned char* data() const { return pixels.data(); }
    unsigned char* data() { return pixels.data(); }
    
    static constexpr int SHAPE_SIZE = 128;

    static Image make_shape(const std::string& shape) {
        Image image;
        image.resize(SHAPE_SIZE, SHAPE_SIZE);

        float half_size = SHAPE_SIZE * 0.5f - 1.0f;
        unsigned char* pixel = image.data();

        for (int row = 0; row < SHAPE_SIZE; row++) {
            for (int column = 0; column < SHAPE_SIZE; column++, pixel += 4) {
                float x = (column + 0.5f - SHAPE_SIZE * 0.5f) / half_size;
                float y = (row + 0.5f - SHAPE_SIZE * 0.5f) / half_size;
                float coverage = std::clamp(0.5f - shape_distance(shape, x, y, half_size), 0.0f, 1.0f);

                pixel[0] = pixel[1] = pixel[2] = 255;
                pixel[3] = (unsigned char)std::lround(coverage * 255.0f);
            }
        }
        return image;
    }

    std::vector<unsigned char> pixels;
private:
    static float shape_distance(const std::string& shape, float x, float y, float half_size) {
        static const float sqrt5 = std::sqrt(5.0f);

        if (shape == "shape://square")
            return (std::max(std::abs(x), std::abs(y)) - 1.0f) * half_size;
        if (shape == "shape://circle")
            return (std::sqrt(x * x + y * y) - 1.0f) * half_size;
        if (shape == "shape://triangle") {
            float right  = ( 2.0f * x + y - 1.0f) / sqrt5;
            float left   = (-2.0f * x + y - 1.0f) / sqrt5;
            float bottom = -1.0f - y;
            return std::max({ right, left, bottom }) * half_size;
        }

        LOG_ERROR("No shape found: {}", shape);
        return 1e6f;
    }

    int width = 0;
    int height = 0;
};
