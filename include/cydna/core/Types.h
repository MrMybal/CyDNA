// CyDNA — Cyngine math integration (left-handed, +X forward, +Y right, +Z up, 1 unit = 1 cm).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include <cyskalyr/core/Math.h>
#include <cyskalyr/linear/Mat3.h>
#include <cyskalyr/linear/Mat3x4.h>
#include <cyskalyr/linear/Quat.h>
#include <cyskalyr/linear/Transform.h>
#include <cyskalyr/linear/Vec2.h>
#include <cyskalyr/linear/Vec3.h>
#include <cyskalyr/linear/Vec4.h>
#include <cysokl/types/Primitives.h>

#include <cmath>

namespace cydna {

inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kLengthEpsilon = 1.0e-4f;  // cm (1e-6 m)
inline constexpr float kUnitEpsilon = 1.0e-6f;
inline constexpr cyskalyr::Vec3 kNormalizeFallback{0.0f, 0.0f, 1.0f};

inline bool isFinite(float v) noexcept { return std::isfinite(v); }
inline bool isFinite(const cyskalyr::Vec3& v) noexcept {
    return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z);
}

inline cyskalyr::Vec3 safeNormalize(const cyskalyr::Vec3& v,
                                    const cyskalyr::Vec3& fallback = kNormalizeFallback) noexcept {
    const float lenSq = cyskalyr::dot(v, v);
    if (lenSq <= kUnitEpsilon * kUnitEpsilon) {
        return fallback;
    }
    return v / cyskalyr::sqrt(lenSq);
}

inline cyskalyr::Mat3x4 affineInverseOrZero(const cyskalyr::Mat3x4& m) noexcept {
    const cysokl::Result<cyskalyr::Mat3x4> inv = cyskalyr::tryInverse(m);
    if (inv.ok()) {
        return inv.value();
    }
    return cyskalyr::Mat3x4{cyskalyr::Vec4{0.0f, 0.0f, 0.0f, 0.0f}, cyskalyr::Vec4{0.0f, 0.0f, 0.0f, 0.0f},
                            cyskalyr::Vec4{0.0f, 0.0f, 0.0f, 0.0f}};
}

}  // namespace cydna
