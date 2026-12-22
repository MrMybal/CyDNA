// CyDNA — CPU morph evaluator and GPU CSR morph buffer compiler.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/model/ArchetypePack.h"
#include "cydna/model/DnaDocument.h"
#include "cydna/shared/GpuDnaTypes.h"

#include <span>
#include <vector>

namespace cydna {

/// Flattened CSR buffers ready to upload to Vulkan StorageBuffers for CyDnaMorphEval.slang.
struct GpuMorphBuffer {
    cysokl::u32 vertexCount = 0u;
    cysokl::u32 morphCount = 0u;
    std::vector<gpu::GpuDnaVertexRange> vertexRanges;  // size == vertexCount
    std::vector<gpu::GpuDnaMorphEntry> entries;        // flattened sparse deltas grouped by vertex
};

/// Evaluates the weight vector matching `pack.morphDeltas` from a `DnaDocument`
/// (Style + BodyIdentity + FaceIdentity + AnatomicalSliders + Asymmetry). The pinned measurements are not
/// applied here: evaluateCharacter() does the whole chain, applyPinnedMeasurements() that step.
/// Zero allocation when `outWeights.size() == pack.morphDeltas.size()`.
Status resolveDocumentMorphWeights(const ArchetypePack& pack, const DnaDocument& doc,
                                   std::span<float> outWeights) noexcept;

/// Evaluates morphed rest positions (and optionally normals) on CPU:
///   outPositions = base + sum_i (weights[i] * deltaPos_i)
/// Zero allocation.
Status evaluateMorphsCpu(const ArchetypePack& pack, std::span<const float> weights,
                         std::span<cyskalyr::Vec3> outPositions, std::span<cyskalyr::Vec3> outNormals = {},
                         float minWeight = 1.0e-5f) noexcept;

/// Builds a vertex-grouped CSR GPU buffer matching CyDnaMorphEval.slang.
Status buildGpuMorphBuffer(const ArchetypePack& pack, GpuMorphBuffer& outBuffer);

/// Reference CPU execution of `GpuMorphBuffer` using the exact same accumulation order
/// as `CyDnaMorphEval.slang` (used for CPU/GPU contract verification).
Status evaluateGpuMorphBufferRef(const CanonicalMesh& baseMesh, const GpuMorphBuffer& gpuBuffer,
                                 std::span<const float> weights, std::span<cyskalyr::Vec3> outPositions,
                                 std::span<cyskalyr::Vec3> outNormals = {}) noexcept;

/// Evaluates 8 dynamic wrinkle region weights clamped to [0, 1] from FACS channel weights.
/// `facsChannelWeights[i]` is the value of the channel `pack.facsChannelName(i)`: ARKit order first.
gpu::GpuDnaWrinkleWeights evaluateWrinkleWeights(const ArchetypePack& pack,
                                                 std::span<const float> facsChannelWeights) noexcept;

}  // namespace cydna
