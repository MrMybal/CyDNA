// CyDNA — Facial channel and wrinkle region names.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/model/FacialChannels.h"

#include "cydna/shared/GpuDnaTypes.h"

#include <array>

namespace cydna {

namespace {

constexpr std::array<std::string_view, kArkitChannelCount> kArkitNames = {
    "eyeBlinkLeft",      "eyeLookDownLeft",    "eyeLookInLeft",       "eyeLookOutLeft",   "eyeLookUpLeft",
    "eyeSquintLeft",     "eyeWideLeft",        "eyeBlinkRight",       "eyeLookDownRight", "eyeLookInRight",
    "eyeLookOutRight",   "eyeLookUpRight",     "eyeSquintRight",      "eyeWideRight",     "jawForward",
    "jawLeft",           "jawRight",           "jawOpen",             "mouthClose",       "mouthFunnel",
    "mouthPucker",       "mouthLeft",          "mouthRight",          "mouthSmileLeft",   "mouthSmileRight",
    "mouthFrownLeft",    "mouthFrownRight",    "mouthDimpleLeft",     "mouthDimpleRight", "mouthStretchLeft",
    "mouthStretchRight", "mouthRollLower",     "mouthRollUpper",      "mouthShrugLower",  "mouthShrugUpper",
    "mouthPressLeft",    "mouthPressRight",    "mouthLowerDownLeft",  "mouthLowerDownRight", "mouthUpperUpLeft",
    "mouthUpperUpRight", "browDownLeft",       "browDownRight",       "browInnerUp",      "browOuterUpLeft",
    "browOuterUpRight",  "cheekPuff",          "cheekSquintLeft",     "cheekSquintRight", "noseSneerLeft",
    "noseSneerRight",    "tongueOut",
};

constexpr std::array<std::string_view, gpu::kWrinkleRegionCount> kWrinkleRegionNames = {
    "forehead", "glabella", "crowsFeetLeft", "crowsFeetRight", "nasolabialLeft", "nasolabialRight", "neck", "lips",
};

template <std::size_t N>
std::string_view nameAt(const std::array<std::string_view, N>& names, cysokl::u32 index) noexcept {
    return index < N ? names[index] : std::string_view{};
}

template <std::size_t N>
cysokl::i32 indexOf(const std::array<std::string_view, N>& names, std::string_view name) noexcept {
    for (std::size_t i = 0; i < N; ++i) {
        if (names[i] == name) return static_cast<cysokl::i32>(i);
    }
    return -1;
}

}  // namespace

std::string_view arkitChannelName(cysokl::u32 index) noexcept { return nameAt(kArkitNames, index); }
cysokl::i32 findArkitChannel(std::string_view name) noexcept { return indexOf(kArkitNames, name); }
std::string_view wrinkleRegionName(cysokl::u32 index) noexcept { return nameAt(kWrinkleRegionNames, index); }
cysokl::i32 findWrinkleRegion(std::string_view name) noexcept { return indexOf(kWrinkleRegionNames, name); }

}  // namespace cydna
