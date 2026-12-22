// CyDNA — Optional bridge to CyKine 0.4+ (Skeleton, Retargeter, FacialRig, GPU Morph & Skin8).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/deform/JointRegressor.h"
#include "cydna/model/ArchetypePack.h"

#include <cykine/rigging/FacialRig.h>
#include <cykine/shared/GpuSkinPalette.h>
#include <cykine/skeleton/Retargeting.h>
#include <cykine/skeleton/Skeleton.h>

#include <span>
#include <vector>

namespace cydna {

/// Builds a CyKine Skeleton from an ArchetypePack and an evaluated CyDNA rig.
/// `outJointRemap` (optional) receives CyDNA joint index -> CyKine sorted bone index.
Status buildCyKineSkeleton(const ArchetypePack& pack, const EvaluatedRig& rig, cykine::Skeleton& outSkeleton,
                           std::vector<cysokl::u16>* outJointRemap = nullptr);

/// Updates an existing CyKine Skeleton bind pose in place (zero allocation inside CyKine)
/// after a CyDNA morphology change, and optionally refreshes a Retargeter.
Status updateCyKineSkeleton(const EvaluatedRig& rig, std::span<const cysokl::u16> jointRemap,
                            cykine::Skeleton& inOutSkeleton, cykine::Retargeter* optionalRetargeter = nullptr);

/// Exports all FACS expression & corrective deltas and wrinkle drivers from `pack` into a
/// CyKine MorphTargetSet and FacialRig (and optionally packs CyKine's CSR GpuMorphBuffer).
/// Wrinkle channels and regions are matched by name, so the numbers of the two libraries may differ.
Status buildCyKineFacialRig(const ArchetypePack& pack, cykine::MorphTargetSet& outMorphSet,
                            cykine::FacialRig& outFacialRig, cykine::GpuMorphBuffer* outGpuMorph = nullptr);

/// Packs CyDNA's 8-influence skin weights into CyKine's 32-byte GpuSkinInfluence8 stream
/// (uint16 bone indices remapped via `jointRemap`, unorm16 weights summing to 65535), strongest first.
Status packCyKineSkinInfluences8(std::span<const SkinInfluence8> skin, std::span<const cysokl::u16> jointRemap,
                                 std::vector<cykine::gpu::GpuSkinInfluence8>& outGpuSkin);

/// Packs the 4 strongest influences, with weights that sum to 1 again, into CyKine's 16-byte
/// GpuSkinInfluence stream (crowds/LBS/DLB).
Status packCyKineSkinInfluences4(std::span<const SkinInfluence8> skin, std::span<const cysokl::u16> jointRemap,
                                 std::vector<cykine::gpu::GpuSkinInfluence>& outGpuSkin);

}  // namespace cydna
