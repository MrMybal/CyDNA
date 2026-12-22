// CyDNA — Bridge implementation to CyKine 0.4+.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/bridge/CyKineBridge.h"

#include "cydna/model/FacialChannels.h"

#include <algorithm>
#include <cmath>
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

cysokl::u16 quantizeUnorm16(float w) noexcept {
    const float clamped = std::clamp(w, 0.0f, 1.0f);
    return static_cast<cysokl::u16>(std::lround(clamped * 65535.0f));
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
        const auto& s = skin[v];
        cysokl::u16 j[8]{};
        cysokl::u16 w[8]{};
        float sum = 0.0f;
        for (int k = 0; k < 8; ++k) sum += std::max(0.0f, s.weights[k]);
        const float inv = (sum > kUnitEpsilon) ? (1.0f / sum) : 0.0f;

        for (int k = 0; k < 8; ++k) {
            cysokl::u16 idx = s.joints[k];
            if (!jointRemap.empty()) {
                if (idx >= jointRemap.size()) return Status::InvalidArgument;
                idx = jointRemap[idx];
            }
            j[k] = idx;
            w[k] = quantizeUnorm16(std::max(0.0f, s.weights[k]) * inv);
        }

        auto pack2 = [](cysokl::u16 a, cysokl::u16 b) -> cysokl::u32 {
            return static_cast<cysokl::u32>(a) | (static_cast<cysokl::u32>(b) << 16u);
        };
        outGpuSkin[v] = cykine::gpu::GpuSkinInfluence8{
            pack2(j[0], j[1]), pack2(j[2], j[3]), pack2(j[4], j[5]), pack2(j[6], j[7]),
            pack2(w[0], w[1]), pack2(w[2], w[3]), pack2(w[4], w[5]), pack2(w[6], w[7]),
        };
    }
    return Status::Ok;
}

Status packCyKineSkinInfluences4(std::span<const SkinInfluence8> skin, std::span<const cysokl::u16> jointRemap,
                                 std::vector<cykine::gpu::GpuSkinInfluence>& outGpuSkin) {
    outGpuSkin.resize(skin.size());
    for (std::size_t v = 0; v < skin.size(); ++v) {
        const auto& s = skin[v];
        cysokl::u16 j[4]{};
        cysokl::u16 w[4]{};
        float sum = 0.0f;
        for (int k = 0; k < 4; ++k) sum += std::max(0.0f, s.weights[k]);
        const float inv = (sum > kUnitEpsilon) ? (1.0f / sum) : 0.0f;

        for (int k = 0; k < 4; ++k) {
            cysokl::u16 idx = s.joints[k];
            if (!jointRemap.empty()) {
                if (idx >= jointRemap.size()) return Status::InvalidArgument;
                idx = jointRemap[idx];
            }
            j[k] = idx;
            w[k] = quantizeUnorm16(std::max(0.0f, s.weights[k]) * inv);
        }

        auto pack2 = [](cysokl::u16 a, cysokl::u16 b) -> cysokl::u32 {
            return static_cast<cysokl::u32>(a) | (static_cast<cysokl::u32>(b) << 16u);
        };
        outGpuSkin[v] = cykine::gpu::GpuSkinInfluence{
            pack2(j[0], j[1]), pack2(j[2], j[3]), pack2(w[0], w[1]), pack2(w[2], w[3]),
        };
    }
    return Status::Ok;
}

}  // namespace cydna
