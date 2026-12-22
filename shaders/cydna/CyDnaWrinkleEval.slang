// CyDNA — Compute shader evaluating 8 dynamic wrinkle region weights from FACS channels.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "CyDnaShared.slang"

struct CydWrinkleParams
{
    uint driverCount;
    uint facsChannelOffset;
    uint outputIndex;
    uint reserved;
};

[[vk::binding(0, 0)]] StructuredBuffer<GpuDnaWrinkleDriver> gCydWrinkleDrivers;
[[vk::binding(1, 0)]] StructuredBuffer<float> gCydFacsChannels;
[[vk::binding(2, 0)]] RWStructuredBuffer<GpuDnaWrinkleWeights> gCydOutWrinkles;

[[vk::push_constant]] ConstantBuffer<CydWrinkleParams> gCydWrinkleParams;

[shader("compute")]
[numthreads(1, 1, 1)]
void cydWrinkleEvalMain(uint3 id : SV_DispatchThreadID)
{
    if (id.x != 0u)
        return;

    float r[8] = { 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0 };
    for (uint i = 0u; i < gCydWrinkleParams.driverCount; ++i)
    {
        GpuDnaWrinkleDriver d = gCydWrinkleDrivers[i];
        if (d.wrinkleRegion < kWrinkleRegionCount)
        {
            float ch = gCydFacsChannels[gCydWrinkleParams.facsChannelOffset + d.facsChannel];
            r[d.wrinkleRegion] += ch * d.weight;
        }
    }

    GpuDnaWrinkleWeights outW;
    outW.regions0123 = clamp(float4(r[0], r[1], r[2], r[3]), 0.0, 1.0);
    outW.regions4567 = clamp(float4(r[4], r[5], r[6], r[7]), 0.0, 1.0);
    gCydOutWrinkles[gCydWrinkleParams.outputIndex] = outW;
}
