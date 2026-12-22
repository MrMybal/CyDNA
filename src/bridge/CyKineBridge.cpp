// CyDNA — Bridge implementation to CyKine 0.4+.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/bridge/CyKineBridge.h"

#include "cydna/model/FacialChannels.h"
#include "cydna/model/SkinWeights.h"

#include <algorithm>
#include <array>
#include <string_view>

namespace cydna {

namespace {

Status fromCyKineStatus(cykine::Status s) noexcept {
    switch (s) {
        case cykine::Status::Ok: return Status::Ok;
        case cykine::Status::InvalidArgument: return Status::InvalidArgument;
        case cykine::Status::OutOfMemory: return Status::OutOfMemory;
        case cykine::Status::CapacityExceeded: return Status::CapacityExceeded;
        case cykine::Status::CorruptData: return Status::CorruptData;
        case cykine::Status::VersionMismatch: return Status::VersionMismatch;
        case cykine::Status::NotFound: return Status::NotFound;
        case cykine::Status::Unsupported: return Status::Unsupported;
        case cykine::Status::IoError: return Status::IoError;
        case cykine::Status::NotConverged: return Status::NotConverged;
    }
    return Status::Unsupported;
}

cysokl::i32 findCyKineWrinkleRegion(std::string_view name) noexcept {
    for (cysokl::u32 i = 0; i < cykine::kStandardWrinkleRegionCount; ++i) {
        if (name == cykine::wrinkleRegionName(i)) return static_cast<cysokl::i32>(i);
    }
    return -1;
}

/// The strongest influences that fit in `joints`, in the numbering of the skeleton, as unorm16 that sum to
/// exactly 65535: each weight is rounded down, then the strongest ones take the missing units, one each.
/// Giving them all to the first one could leave it below the second.
Status quantizeInfluences(const SkinInfluence8& skin, std::span<const cysokl::u16> jointRemap,
                          std::span<cysokl::u16> joints, std::span<cysokl::u16> weights) noexcept {
    const SkinInfluence8 kept = strongestInfluences(skin, static_cast<cysokl::u32>(joints.size()));
    cysokl::i32 rest = 65535;
    std::size_t used = 0u;
    for (std::size_t k = 0; k < joints.size() && kept.weights[k] > 0.0f; ++k, ++used) {
        cysokl::u16 joint = kept.joints[k];
        if (!jointRemap.empty()) {
            if (joint >= jointRemap.size()) return Status::InvalidArgument;
            joint = jointRemap[joint];
        }
        joints[k] = joint;
        weights[k] = static_cast<cysokl::u16>(static_cast<double>(kept.weights[k]) * 65535.0);
        rest -= weights[k];
    }
    for (std::size_t k = 0; rest > 0; k = (k + 1u) % used, --rest) ++weights[k];
    return Status::Ok;
}

cysokl::u32 packPair(cysokl::u16 a, cysokl::u16 b) noexcept {
    return static_cast<cysokl::u32>(a) | (static_cast<cysokl::u32>(b) << 16u);
}

}  // namespace

Status buildCyKineSkeleton(const ArchetypePack& pack, const EvaluatedRig& rig, cykine::Skeleton& outSkeleton,
                           std::vector<cysokl::u16>* outJointRemap) {
    if (pack.joints.empty() || rig.localBindPose.size() != pack.joints.size()) {
        return Status::InvalidArgument;
    }
    std::vector<cykine::BoneDesc> descs(pack.joints.size());
    for (std::size_t i = 0; i < pack.joints.size(); ++i) {
        descs[i].name = pack.joints[i].name;
        descs[i].parent = pack.joints[i].parent;
        descs[i].bindLocal = rig.localBindPose[i];
        descs[i].maxLod = cykine::kMaxLodLevels - 1u;
    }
    return fromCyKineStatus(cykine::Skeleton::build(descs, outSkeleton, outJointRemap));
}

Status updateCyKineSkeleton(const EvaluatedRig& rig, std::span<const cysokl::u16> jointRemap,
                            cykine::Skeleton& inOutSkeleton, cykine::Retargeter* optionalRetargeter) {
    const cysokl::u32 boneCount = inOutSkeleton.boneCount();
    if (boneCount == 0u || rig.localBindPose.size() != boneCount) {
        return Status::InvalidArgument;
    }
    if (!jointRemap.empty() && jointRemap.size() != boneCount) {
        return Status::InvalidArgument;
    }

    std::vector<cyskalyr::Transform> sortedLocal(boneCount);
    if (jointRemap.empty()) {
        std::copy(rig.localBindPose.begin(), rig.localBindPose.end(), sortedLocal.begin());
    } else {
        for (cysokl::u32 i = 0; i < boneCount; ++i) {
            const cysokl::u16 dst = jointRemap[i];
            if (dst >= boneCount) return Status::InvalidArgument;
            sortedLocal[dst] = rig.localBindPose[i];
        }
    }

    const Status st = fromCyKineStatus(inOutSkeleton.updateBindPose(sortedLocal));
    if (failed(st)) return st;

    if (optionalRetargeter != nullptr) {
        return fromCyKineStatus(optionalRetargeter->refreshBindPoses());
    }
    return Status::Ok;
}

Status buildCyKineFacialRig(const ArchetypePack& pack, cykine::MorphTargetSet& outMorphSet,
                            cykine::FacialRig& outFacialRig, cykine::GpuMorphBuffer* outGpuMorph) {
    const cysokl::u32 vCount = pack.baseMesh.vertexCount();
    if (vCount == 0u) return Status::InvalidArgument;

    cykine::MorphTargetSet set;
    cykine::FacialRigDesc desc;

    // Default to CyKine's 52 ARKit channels so ARKit clips and CyPhonyr visemes bind directly.
    desc.channels.reserve(cykine::kArkitBlendshapeCount);
    for (cysokl::u32 i = 0; i < cykine::kArkitBlendshapeCount; ++i) {
        desc.channels.emplace_back(cykine::arkitBlendshapeName(i));
    }

    for (const auto& m : pack.morphDeltas) {
        if (m.category != MorphCategory::FacsExpression && m.category != MorphCategory::FacsCorrective) {
            continue;
        }
        cykine::MorphTarget t;
        t.name = m.name;
        t.id = cykine::CurveId(m.name);
        t.vertices = m.vertices;
        t.positionDeltas = m.positionDeltas;
        t.normalDeltas = m.normalDeltas;
        const Status st = fromCyKineStatus(set.add(std::move(t), vCount));
        if (failed(st)) return st;

        // If the morph name is not among the 52 standard ARKit names, register an extra channel.
        bool foundChannel = false;
        for (const auto& ch : desc.channels) {
            if (ch == m.name) {
                foundChannel = true;
                break;
            }
        }
        if (!foundChannel && m.category == MorphCategory::FacsExpression) {
            desc.channels.push_back(m.name);
        }
    }

    // Wrinkle mappings: each side numbers its channels and regions its own way, the names are common.
    for (const auto& wm : pack.wrinkleMappings) {
        const std::string_view channelName = pack.facsChannelName(wm.facsChannel);
        const cysokl::i32 region = findCyKineWrinkleRegion(wrinkleRegionName(wm.wrinkleRegion));
        if (channelName.empty() || region < 0) return Status::CorruptData;
        const auto channel = std::find(desc.channels.begin(), desc.channels.end(), channelName);
        if (channel == desc.channels.end()) return Status::CorruptData;

        cykine::WrinkleDriver drv;
        drv.channel = static_cast<cysokl::u32>(channel - desc.channels.begin());
        drv.region = static_cast<cysokl::u32>(region);
        drv.weight = wm.weight;
        drv.threshold = 0.0f;
        desc.wrinkleDrivers.push_back(drv);
    }

    const Status createSt = fromCyKineStatus(outFacialRig.create(desc, set));
    if (failed(createSt)) return createSt;

    if (outGpuMorph != nullptr) {
        const Status gpuSt = fromCyKineStatus(set.buildGpuMorphBuffer(*outGpuMorph));
        if (failed(gpuSt)) return gpuSt;
    }

    outMorphSet = std::move(set);
    return Status::Ok;
}

Status packCyKineSkinInfluences8(std::span<const SkinInfluence8> skin, std::span<const cysokl::u16> jointRemap,
                                 std::vector<cykine::gpu::GpuSkinInfluence8>& outGpuSkin) {
    outGpuSkin.resize(skin.size());
    for (std::size_t v = 0; v < skin.size(); ++v) {
        std::array<cysokl::u16, 8> j{}, w{};
        const Status st = quantizeInfluences(skin[v], jointRemap, j, w);
        if (failed(st)) return st;
        outGpuSkin[v] = cykine::gpu::GpuSkinInfluence8{
            packPair(j[0], j[1]), packPair(j[2], j[3]), packPair(j[4], j[5]), packPair(j[6], j[7]),
            packPair(w[0], w[1]), packPair(w[2], w[3]), packPair(w[4], w[5]), packPair(w[6], w[7]),
        };
    }
    return Status::Ok;
}

Status packCyKineSkinInfluences4(std::span<const SkinInfluence8> skin, std::span<const cysokl::u16> jointRemap,
                                 std::vector<cykine::gpu::GpuSkinInfluence>& outGpuSkin) {
    outGpuSkin.resize(skin.size());
    for (std::size_t v = 0; v < skin.size(); ++v) {
        std::array<cysokl::u16, 4> j{}, w{};
        const Status st = quantizeInfluences(skin[v], jointRemap, j, w);
        if (failed(st)) return st;
        outGpuSkin[v] = cykine::gpu::GpuSkinInfluence{
            packPair(j[0], j[1]), packPair(j[2], j[3]), packPair(w[0], w[1]), packPair(w[2], w[3]),
        };
    }
    return Status::Ok;
}

}  // namespace cydna
