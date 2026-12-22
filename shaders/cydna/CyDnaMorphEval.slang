// CyDNA — Compute shader evaluating CSR sparse identity + style + FACS morph targets.
// Output positions & normals feed directly into CyKineSkinning.slang.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "CyDnaShared.slang"

[[vk::binding(0, 0)]] StructuredBuffer<float4> gCydBasePositions;
[[vk::binding(1, 0)]] StructuredBuffer<float4> gCydBaseNormals;
[[vk::binding(2, 0)]] StructuredBuffer<GpuDnaVertexRange> gCydVertexRanges;
[[vk::binding(3, 0)]] StructuredBuffer<GpuDnaMorphEntry> gCydMorphEntries;
[[vk::binding(4, 0)]] StructuredBuffer<float> gCydMorphWeights;
[[vk::binding(5, 0)]] RWStructuredBuffer<float4> gCydOutPositions;
[[vk::binding(6, 0)]] RWStructuredBuffer<float4> gCydOutNormals;

[[vk::push_constant]] ConstantBuffer<GpuDnaMorphParams> gCydMorphParams;

[shader("compute")]
[numthreads(64, 1, 1)]
void cydMorphEvalMain(uint3 id : SV_DispatchThreadID)
{
    uint v = id.x;
    if (v >= gCydMorphParams.vertexCount)
        return;

    float3 pos = gCydBasePositions[v].xyz;
    float3 nrm = gCydBaseNormals[v].xyz;

    GpuDnaVertexRange range = gCydVertexRanges[v];
    for (uint i = 0u; i < range.entryCount; ++i)
    {
        GpuDnaMorphEntry e = gCydMorphEntries[range.entryOffset + i];
        uint targetIdx = asuint(e.deltaPosAndTarget.w);
        float w = gCydMorphWeights[gCydMorphParams.weightOffset + targetIdx];
        pos += e.deltaPosAndTarget.xyz * w;
        nrm += e.deltaNormal.xyz * w;
    }

    if ((gCydMorphParams.flags & 1u) != 0u)
    {
        nrm = cydSafeNormalize(nrm);
    }

    uint outIdx = gCydMorphParams.outputOffset + v;
    gCydOutPositions[outIdx] = float4(pos, 1.0);
    gCydOutNormals[outIdx] = float4(nrm, 0.0);
}
