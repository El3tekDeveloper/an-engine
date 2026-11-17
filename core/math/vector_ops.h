#pragma once
#include "core/math/math_utils.h"
#include "core/os/time.h"
#include <algorithm>
#include <cmath>
#include <limits>

template<typename V, int N>
struct VectorOps {
    V min(const V& v) const { return map(v, [](float a, float b) { return std::min(a, b); }); }
    V max(const V& v) const { return map(v, [](float a, float b) { return std::max(a, b); }); }
    V abs() const   { return map([](float a) { return std::fabs(a); }); }
    V floor() const { return map([](float a) { return std::floor(a); }); }
    V ceil() const  { return map([](float a) { return std::ceil(a); }); }
    V round() const { return map([](float a) { return std::round(a); }); }

    V clamp(const V& min, const V& max) const {
        V r = self();
        for (int i = 0; i < N; i++) r[i] = Math::clamp(r[i], min[i], max[i]);
        return r;
    }

    V clamp01() const {
        return clamp(0.0f, 1.0f);
    }

    // Interpolation
    V lerp(const V& to, float t) const {
        return self() + (to - self()) * t;
    }

    V lerp_clamped(const V& to, float t) const {
        return lerp(to, Math::clamp01(t));
    }

    V move_towards(const V& target, float max_delta) const {
        V delta = target - self();
        float sq = delta.length_squared();
        if (sq == 0.0f || (max_delta >= 0.0f && sq <= max_delta * max_delta))
            return target;
        return self() + delta * (max_delta / std::sqrt(sq));
    }

    V smooth_damp(const V& target, V& velocity, float smooth_time, float max_speed = std::numeric_limits<float>::infinity()) const {
        const V current = self();
        const V goal = target;

        smooth_time = std::max(smooth_time, 0.0001f);
        float omega = 2.0f / smooth_time;
        float x = omega * Time.delta_time; 
        float decay = 1.0f / (1.0f + x + 0.48f * x * x + 0.235f * x * x * x);

        V change = (current - goal).clamp_length(max_speed * smooth_time);
        V temp = (velocity + change * omega) * Time.delta_time; 
        velocity = (velocity - temp * omega) * decay;

        V result = current - change + (change + temp) * decay;

        if ((goal - current).dot(result - goal) > 0.0f) {
            velocity = V(0.0f);
            return goal;
        }
        return result;
    }

    // Length
    V clamp_length(float max_length) const {
        if (max_length <= 0.0f) return V(0.0f);
        float sq = self().length_squared();
        return sq <= max_length * max_length ? self() : self() * (max_length / std::sqrt(sq));
    }

    float distance_squared_to(const V& v) const {
        return (self() - v).length_squared();
    }

    V project(const V& onto) const {
        float sq = onto.length_squared();
        return sq == 0.0f ? V(0.0f) : onto * (self().dot(onto) / sq);
    }

    V slide(const V& normal) const {
        return self() - normal * self().dot(normal);
    }

    V reflect(const V& normal) const {
        return self() - normal * (2.0f * self().dot(normal));
    }

private:
    const V& self() const { return static_cast<const V&>(*this); }

    template<typename F>
    V map(F f) const {
        V r = self();
        for (int i = 0; i < N; i++) r[i] = f(r[i]);
        return r;
    }

    template<typename F>
    V map(const V& v, F f) const {
        V r = self();
        for (int i = 0; i < N; i++) r[i] = f(r[i], v[i]);
        return r;
    }
};
