// CyDNA — Reduction of skin weights to the strongest influences.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/model/SkinWeights.h"

#include <algorithm>
#include <cmath>

namespace cydna {

SkinInfluence8 strongestInfluences(std::span<const cysokl::u16> joints, std::span<const float> weights,
                                   cysokl::u32 maxInfluences) noexcept {
    const std::size_t count = std::min(joints.size(), weights.size());
    const auto used = [&](std::size_t i) { return weights[i] > 0.0f && std::isfinite(weights[i]); };

    SkinInfluence8 out{};
    const std::size_t capacity = std::clamp<std::size_t>(maxInfluences, 1u, out.joints.size());
    std::array<double, 8> kept{};
    std::size_t keptCount = 0u;
    for (std::size_t i = 0; i < count; ++i) {
        if (!used(i)) continue;
        double total = 0.0;
        bool isFirst = true;
        for (std::size_t k = 0; k < count; ++k) {
            if (joints[k] != joints[i] || !used(k)) continue;
            isFirst = isFirst && k >= i;
            total += static_cast<double>(weights[k]);
        }
        if (!isFirst) continue;

        // Insertion in the sorted list of the strongest.
        std::size_t at = keptCount;
        while (at > 0u && (total > kept[at - 1u] || (total == kept[at - 1u] && joints[i] < out.joints[at - 1u]))) --at;
        if (at == capacity) continue;
        keptCount = std::min(keptCount + 1u, capacity);
        for (std::size_t k = keptCount - 1u; k > at; --k) {
            kept[k] = kept[k - 1u];
            out.joints[k] = out.joints[k - 1u];
        }
        kept[at] = total;
        out.joints[at] = joints[i];
    }

    if (keptCount == 0u) {
        out.weights[0] = 1.0f;
        return out;
    }
    double sum = 0.0;
    for (std::size_t k = 0; k < keptCount; ++k) sum += kept[k];
    for (std::size_t k = 0; k < keptCount; ++k) out.weights[k] = static_cast<float>(kept[k] / sum);
    return out;
}

}  // namespace cydna
