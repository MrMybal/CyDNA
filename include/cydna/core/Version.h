// CyDNA — Version and binary format constants.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include <cysokl/types/Primitives.h>

#define CYDNA_VERSION_MAJOR 0
#define CYDNA_VERSION_MINOR 1
#define CYDNA_VERSION_PATCH 0
#define CYDNA_VERSION_STRING "0.1.0"

namespace cydna {

inline constexpr cysokl::u32 kDnaFormatVersion = 1u;
inline constexpr cysokl::u32 kPackFormatVersion = 1u;

}  // namespace cydna
