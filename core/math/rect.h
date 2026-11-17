#pragma once
#include "core/math/math_utils.h"
#include "core/math/vector2.h"
#include <algorithm>
#include <functional>

struct [[nodiscard]] Rect {
    Vector2 position;
    Vector2 size;

    // Constructors
    constexpr Rect() = default;

    constexpr Rect(const Vector2& position, const Vector2& p_size)
        : position(position), size(p_size) {}

    constexpr Rect(float x, float y, float width, float height)
        : position(x, y), size(width, height) {}

    static constexpr Rect from_min_max(const Vector2& min, const Vector2& max) {
        return {min, max - min};
    }

    static constexpr Rect from_center(const Vector2& center, const Vector2& size) {
        return {center - size / 2.0f, size};
    }

    // Accessors
    constexpr Vector2 min() const {
        return position;
    }

    constexpr Vector2 max() const {
        return position + size;
    }

    constexpr Vector2 center() const {
        return position + size / 2.0f;
    }

    constexpr float left() const { return position.x; }
    constexpr float top() const { return position.y; }
    constexpr float right() const { return position.x + size.x; }
    constexpr float bottom() const { return position.y + size.y; }

    constexpr float area() const {
        return size.x * size.y;
    }

    constexpr bool is_empty() const {
        return size.x <= 0.0f || size.y <= 0.0f;
    }

    // Compare
    constexpr bool operator==(const Rect& r) const {
        return position == r.position && size == r.size;
    }

    constexpr bool operator!=(const Rect& r) const {
        return !(*this == r);
    }

    bool is_equal_approx(const Rect& r, float epsilon = Math::EPSILON) const {
        return position.is_equal_approx(r.position, epsilon) &&
               size.is_equal_approx(r.size, epsilon);
    }

    constexpr bool contains(const Vector2& point) const {
        return point.x >= left() && point.x < right() &&
               point.y >= top() && point.y < bottom();
    }

    constexpr bool contains(const Rect& r) const {
        return r.left() >= left() && r.right() <= right() &&
               r.top() >= top() && r.bottom() <= bottom();
    }

    constexpr bool intersects(const Rect& r) const {
        return left() < r.right() && r.left() < right() &&
               top() < r.bottom() && r.top() < bottom();
    }

    constexpr Rect intersection(const Rect& r) const {
        if(!intersects(r))
            return {};

        return from_min_max(
            {std::max(left(), r.left()), std::max(top(), r.top())},
            {std::min(right(), r.right()), std::min(bottom(), r.bottom())}
        );
    }

    constexpr Rect merged(const Rect& r) const {
        return from_min_max(
            {std::min(left(), r.left()), std::min(top(), r.top())},
            {std::max(right(), r.right()), std::max(bottom(), r.bottom())}
        );
    }

    constexpr Rect expanded(float amount) const {
        return {
            position - Vector2(amount, amount),
            size + Vector2(amount * 2.0f, amount * 2.0f)
        };
    }

    constexpr Rect translated(const Vector2& offset) const {
        return {position + offset, size};
    }
};

namespace std {

template<>
struct hash<Rect> {
    size_t operator()(const Rect& r) const noexcept {
        return hash<Vector2>{}(r.position) ^ (hash<Vector2>{}(r.size) << 1);
    }
};

}
