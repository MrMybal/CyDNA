// CyDNA — Shared Slang helpers (imports include/cydna/shared/GpuDnaTypes.h verbatim).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/shared/GpuDnaTypes.h"

float3 cydSafeNormalize(float3 v)
{
    float lenSq = dot(v, v);
    return lenSq > 1.0e-12 ? v * rsqrt(lenSq) : float3(0.0, 0.0, 1.0);
}
