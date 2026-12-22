// CyDNA — Shared C++20 / Slang structures for GPU morph evaluation & dynamic wrinkle weights.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "GpuCommon.h"

CYD_NAMESPACE_BEGIN

CYD_CONSTANT(uint32_t, kWrinkleRegionCount, 8u)

/// One CSR morph delta entry for a vertex: position delta (xyz), target index (w as uint bits),
/// and normal delta (xyz), unused (w). 32 bytes.
struct CYD_ALIGN16 GpuDnaMorphEntry {
    GpuFloat4 deltaPosAndTarget;  // xyz = deltaPos, asuint(w) = morphTargetIndex
    GpuFloat4 deltaNormal;        // xyz = deltaNormal, w = 0
};
CYD_STATIC_ASSERT_LAYOUT(GpuDnaMorphEntry, 32)

/// Per-vertex CSR range into the flattened GpuDnaMorphEntry buffer (16 bytes).
struct CYD_ALIGN16 GpuDnaVertexRange {
    uint32_t entryOffset;
    uint32_t entryCount;
    uint32_t reserved0;
    uint32_t reserved1;
};
CYD_STATIC_ASSERT_LAYOUT(GpuDnaVertexRange, 16)

/// Push-constant parameters for CyDnaMorphEval.slang (16 bytes).
struct CYD_ALIGN16 GpuDnaMorphParams {
    uint32_t vertexCount;
    uint32_t weightOffset;
    uint32_t outputOffset;
    uint32_t flags;  // bit 0: normalize output normals
};
CYD_STATIC_ASSERT_LAYOUT(GpuDnaMorphParams, 16)

/// One FACS -> wrinkle region driver (16 bytes).
struct CYD_ALIGN16 GpuDnaWrinkleDriver {
    uint32_t facsChannel;    // ArchetypePack::facsChannelName()
    uint32_t wrinkleRegion;  // wrinkleRegionName(), 0..7
    float weight;
    uint32_t reserved;
};
CYD_STATIC_ASSERT_LAYOUT(GpuDnaWrinkleDriver, 16)

/// Evaluated wrinkle region weights for 8 regions (two float4s = 32 bytes) consumed by Cyveyl.
struct CYD_ALIGN16 GpuDnaWrinkleWeights {
    GpuFloat4 regions0123;  // forehead, glabella, crow's feet left, crow's feet right
    GpuFloat4 regions4567;  // nasolabial left, nasolabial right, neck, lips
};
CYD_STATIC_ASSERT_LAYOUT(GpuDnaWrinkleWeights, 32)

CYD_NAMESPACE_END
