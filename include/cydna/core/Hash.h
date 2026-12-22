// CyDNA — Deterministic FNV-1a 64-bit hashes for parameter IDs and binary checksums.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include <cysokl/types/Primitives.h>
#include <span>
#include <string_view>

namespace cydna {

using ParamId = cysokl::u64;
using PackId = cysokl::u64;

inline constexpr cysokl::u64 kFnv1aOffset64 = 14695981039346656037ull;
inline constexpr cysokl::u64 kFnv1aPrime64 = 1099511628211ull;

constexpr cysokl::u64 hashBytes64(std::span<const cysokl::u8> bytes, cysokl::u64 seed = kFnv1aOffset64) noexcept {
    cysokl::u64 h = seed;
    for (cysokl::u8 b : bytes) {
        h ^= static_cast<cysokl::u64>(b);
        h *= kFnv1aPrime64;
    }
    return h;
}

constexpr ParamId hashName(std::string_view name) noexcept {
    cysokl::u64 h = kFnv1aOffset64;
    for (char c : name) {
        h ^= static_cast<cysokl::u64>(static_cast<unsigned char>(c));
        h *= kFnv1aPrime64;
    }
    return h;
}

}  // namespace cydna
