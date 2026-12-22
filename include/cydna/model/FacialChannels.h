// CyDNA — Names of the facial channels and of the wrinkle regions that packs refer to by number.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include <cysokl/types/Primitives.h>
#include <string_view>

namespace cydna {

/// The 52 ARKit blendshapes, in the order CyKine uses.
inline constexpr cysokl::u32 kArkitChannelCount = 52u;

/// Name of an ARKit channel ("browInnerUp"), empty past the last one.
std::string_view arkitChannelName(cysokl::u32 index) noexcept;
/// Index of an ARKit channel, -1 when the name is not one.
cysokl::i32 findArkitChannel(std::string_view name) noexcept;

/// The 8 wrinkle regions, in the order CyKine, the .cychar manifest and the packs use:
/// forehead, glabella, crowsFeetLeft, crowsFeetRight, nasolabialLeft, nasolabialRight, neck, lips.
std::string_view wrinkleRegionName(cysokl::u32 index) noexcept;
/// Index of a wrinkle region, -1 when the name is not one.
cysokl::i32 findWrinkleRegion(std::string_view name) noexcept;

}  // namespace cydna
