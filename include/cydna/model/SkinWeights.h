// CyDNA — Reduction of skin weights to the strongest influences, shared by every exporter.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/model/ArchetypePack.h"

#include <span>

namespace cydna {

/// Keeps the `maxInfluences` (1 to 8) strongest joints and makes their weights sum to 1. A joint named
/// twice counts once, with both weights. Strongest first; equal weights go by joint number, so the result
/// does not depend on the order of the input. Unused influences have joint 0 and weight 0. Weights that
/// are zero, negative or not finite are ignored; when none is left, joint 0 takes everything.
SkinInfluence8 strongestInfluences(std::span<const cysokl::u16> joints, std::span<const float> weights,
                                   cysokl::u32 maxInfluences) noexcept;

inline SkinInfluence8 strongestInfluences(const SkinInfluence8& skin, cysokl::u32 maxInfluences) noexcept {
    return strongestInfluences(skin.joints, skin.weights, maxInfluences);
}

}  // namespace cydna
