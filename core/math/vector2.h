#pragma once
#include "core/math/vector_convert.h"
#include "core/math/math_utils.h"
#include "core/math/vector_ops.h"
#include <cmath>
#include <functional>

struct [[nodiscard]] alignas(8) Vector2 : VectorOps<Vector2, 2> {
    enum Axis {
        X = 0,
        Y = 1
    };

    float x{};
    float y{};
    
    // Constructors
    constexpr Vector2() = default;

    constexpr Vector2(float px, float py)
        : x(px), y(py) {}

    constexpr Vector2(float all)
        : x(all), y(all) {}

    template<typename V> requires vecconv::ConvertibleFrom<V, Vector2>
    constexpr Vector2(const V& v)
    : x(static_cast<float>(vecconv::comp_x(v))),
      y(static_cast<float>(vecconv::comp_y(v))) {};

    // Constants
    static const Vector2 Zero;
    static const Vector2 One;

    static const Vector2 Left;
    static const Vector2 Right;
    static const Vector2 Up;
    static const Vector2 Down;
    
    static float dot(const Vector2& a, const Vector2& b) {
        return a.dot(b);
    }

    // Indexing
    float& operator[](int axis) {
        return (&x)[axis];
    }

    const float& operator[](int axis) const {
        return (&x)[axis];
    }

    // Arithmetic
    constexpr Vector2 operator+(const Vector2& v) const {
        return {x + v.x, y + v.y};
    }

    constexpr Vector2 operator-(const Vector2& v) const {
        return {x - v.x, y - v.y};
    }

    constexpr Vector2 operator*(float s) const {
        return {x * s, y * s};
    }

    constexpr Vector2 operator/(float s) const {
        return {x / s, y / s};
    }

    Vector2& operator+=(const Vector2& v) {
        x += v.x;
        y += v.y;
        return *this;
    }

    Vector2& operator-=(const Vector2& v) {
        x -= v.x;
        y -= v.y;
        return *this;
    }

    Vector2& operator*=(float s) {
        x *= s;
        y *= s;
        return *this;
    }

    Vector2& operator/=(float s) {
        x /= s;
        y /= s;
        return *this;
    }

    constexpr Vector2 operator-() const {
        return {-x, -y};
    }

    // Compare
    constexpr bool operator==(const Vector2& v) const {
        return x == v.x && y == v.y;
    }

    constexpr bool operator!=(const Vector2& v) const {
        return !(*this == v);
    }

    constexpr bool operator<=(const Vector2& v) const {
        return x <= v.x && y <= v.y;
    }

    constexpr bool operator>=(const Vector2& v) const {
        return x >= v.x && y >= v.y;
    }

    constexpr bool operator<(const Vector2& v) const {
        return x < v.x && y < v.y;
    }

    constexpr bool operator>(const Vector2& v) const {
        return x > v.x && y > v.y;
    }

    constexpr bool operator<=(const float& f) const {
        return x <= f && y <= f;
    }

    constexpr bool operator>=(const float& f) const {
        return x >= f && y >= f;
    }

    constexpr bool operator<(const float& f) const {
        return x < f && y < f;
    }

    constexpr bool operator>(const float& f) const {
        return x > f && y > f;
    }

    bool is_equal_approx(const Vector2& v, float epsilon = Math::EPSILON) const {
        return Math::is_equal_approx(x, v.x, epsilon) &&
               Math::is_equal_approx(y, v.y, epsilon);
    }

    bool is_zero_approx(float epsilon = Math::EPSILON) const {
        return Math::is_zero_approx(x, epsilon) && Math::is_zero_approx(y, epsilon);
    }

    // Math
    float length_squared() const {
        return x*x + y*y;
    }

    float length() const {
        return std::sqrt(length_squared());
    }

    void normalize() {
        float len = length();
        if(len == 0.0f) return;

        x /= len;
        y /= len;
    }

    Vector2 normalized() const {
        float len = length();

        if(len == 0.0f)
            return Zero;

        return {
            x / len,
            y / len
        };
    }

    float dot(const Vector2& v) const {
        return x*v.x + y*v.y;
    }

    float cross(const Vector2& v) const {
        return x*v.y - y*v.x;
    }

    float distance_to(const Vector2& v) const {
        return (*this - v).length();
    }

    Vector2 direction_to(const Vector2& v) const {
        return (v - *this).normalized();
    }

    Axis min_axis() const {
        return x < y ? X : Y;
    }

    Axis max_axis() const {
        return x > y ? X : Y;
    }
};

namespace std {

template<>
struct hash<Vector2> {
    size_t operator()(const Vector2& v) const noexcept {
        return hash<float>{}(v.x) ^ (hash<float>{}(v.y) << 1);
    }
};

}

inline const Vector2 Vector2::Zero  = {0,0};
inline const Vector2 Vector2::One   = {1,1};

inline const Vector2 Vector2::Left  = {-1,0};
inline const Vector2 Vector2::Right = {1,0};
inline const Vector2 Vector2::Up    = {0,-1};
inline const Vector2 Vector2::Down  = {0,1};


inline constexpr Vector2 operator*(float s, const Vector2& v) {
    return v * s;
}
