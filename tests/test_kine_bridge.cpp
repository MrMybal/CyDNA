// CyDNA — Integration test verifying live CyDNA -> CyKine 0.4+ bridge.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"
#include "cydna/bridge/CyKineBridge.h"

#include <cmath>
#include <cstdio>

using namespace cydna;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond);                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main() {
    const ArchetypePack pack = buildCalibrationArchetypePack();
    const cysokl::u32 vCount = pack.baseMesh.vertexCount();

    // 1. Evaluate neutral rig and build CyKine source skeleton
    EvaluatedRig neutralRig;
    CHECK(succeeded(evaluateJointRegressor(pack, pack.baseMesh.positions, neutralRig)));

    cykine::Skeleton srcSkeleton;
    std::vector<cysokl::u16> remap;
    CHECK(succeeded(buildCyKineSkeleton(pack, neutralRig, srcSkeleton, &remap)));
    CHECK(srcSkeleton.boneCount() == pack.joints.size());

    // 2. Build a target skeleton (starts neutral), attach a Retargeter, then morph dynamically!
    cykine::Skeleton tgtSkeleton;
    std::vector<cysokl::u16> tgtRemap;
    CHECK(succeeded(buildCyKineSkeleton(pack, neutralRig, tgtSkeleton, &tgtRemap)));

    cykine::RetargetSettings rtSettings;
    const cysokl::i32 pelvisIdx = srcSkeleton.findBone("pelvis");
    CHECK(pelvisIdx >= 0);
    rtSettings.sourceHips = static_cast<cysokl::u32>(pelvisIdx);
    rtSettings.targetHips = static_cast<cysokl::u32>(pelvisIdx);
    rtSettings.translationScale = 0.0f;  // auto hip-height ratio

    cykine::Retargeter retargeter;
    CHECK(cykine::succeeded(retargeter.create(srcSkeleton, tgtSkeleton, {}, rtSettings)));
    CHECK(std::abs(retargeter.translationScale() - 1.0f) < 1.0e-4f);

    // 3. Apply extreme stylized + short morphology and update CyKine bind pose in-place
    DnaDocument doc;
    doc.archetypePackId = pack.packId;
    doc.topologyVersion = pack.baseMesh.topologyVersion;
    doc.setStyleWeight("stylized_fortnite", 1.0f);
    doc.bodyIdentityPca = {-1.2f, -0.3f};  // much shorter stylized hero

    std::vector<float> morphW(pack.morphDeltas.size(), 0.0f);
    CHECK(succeeded(resolveDocumentMorphWeights(pack, doc, morphW)));
    std::vector<cyskalyr::Vec3> morphedPos(vCount);
    CHECK(succeeded(evaluateMorphsCpu(pack, morphW, morphedPos)));

    EvaluatedRig stylizedRig;
    CHECK(succeeded(evaluateJointRegressor(pack, morphedPos, stylizedRig)));
    CHECK(succeeded(updateCyKineSkeleton(stylizedRig, tgtRemap, tgtSkeleton, &retargeter)));

    // Auto hip-height translation scale must now reflect the shorter stylized target (< 0.90)
    CHECK(retargeter.translationScale() < 0.90f && retargeter.translationScale() > 0.50f);

    // 4. Build CyKine FacialRig + CyKine GpuMorphBuffer + test dynamic wrinkle weights
    cykine::MorphTargetSet morphSet;
    cykine::FacialRig facialRig;
    cykine::GpuMorphBuffer cykGpuMorph;
    CHECK(succeeded(buildCyKineFacialRig(pack, morphSet, facialRig, &cykGpuMorph)));
    CHECK(morphSet.count() >= 2u);
    CHECK(cykGpuMorph.desc.vertexCount == vCount);

    // The lists of names of the two libraries are the same.
    static_assert(kArkitChannelCount == cykine::kArkitBlendshapeCount);
    for (cysokl::u32 i = 0; i < kArkitChannelCount; ++i) {
        CHECK(arkitChannelName(i) == cykine::arkitBlendshapeName(i));
    }
    static_assert(gpu::kWrinkleRegionCount == cykine::kStandardWrinkleRegionCount);
    for (cysokl::u32 i = 0; i < gpu::kWrinkleRegionCount; ++i) {
        CHECK(facialRig.findWrinkleRegion(wrinkleRegionName(i)) >= 0);
    }

    // Wrinkles follow the name of the channel and of the region, whatever their numbers on each side.
    cykine::MorphWeights outWeights;
    CHECK(cykine::succeeded(outWeights.create(morphSet.count())));
    struct Expected {
        const char* channel;
        const char* region;  // nullptr: no wrinkle at all
        float weight;
    };
    const Expected expected[] = {
        {"browInnerUp", "forehead", 1.0f},           {"browDownLeft", "glabella", 0.9f},
        {"browDownRight", "glabella", 0.9f},         {"eyeSquintLeft", "crowsFeetLeft", 1.0f},
        {"eyeSquintRight", "crowsFeetRight", 1.0f},  {"mouthSmileLeft", "nasolabialLeft", 0.85f},
        {"mouthSmileRight", "nasolabialRight", 0.85f}, {"mouthPucker", "lips", 0.8f},
        {"jawOpen", "neck", 0.7f},                   {"eyeBlinkLeft", nullptr, 0.0f},
        {"eyeLookInLeft", nullptr, 0.0f},            {"eyeBlinkRight", nullptr, 0.0f},
        {"tongueOut", nullptr, 0.0f},
    };
    for (const Expected& e : expected) {
        const cysokl::i32 channel = facialRig.findChannel(cykine::CurveId(e.channel));
        CHECK(channel >= 0);
        facialRig.clearOverrides();
        facialRig.setOverride(static_cast<cysokl::u32>(channel), 1.0f, 1.0f);
        facialRig.evaluate({}, {}, outWeights);
        const cykine::WrinkleRegionWeights& got = facialRig.wrinkleWeights();
        const cysokl::i32 region = e.region != nullptr ? facialRig.findWrinkleRegion(e.region) : -1;
        CHECK(e.region == nullptr || region >= 0);
        for (cysokl::u32 r = 0; r < got.count; ++r) {
            const float want = static_cast<cysokl::i32>(r) == region ? e.weight : 0.0f;
            if (std::abs(got[r] - want) > 1.0e-5f) {
                std::fprintf(stderr, "FAIL: %s gives %.2f in region %u (%s), expected %.2f\n", e.channel, got[r], r,
                             cykine::wrinkleRegionName(r), want);
                return 1;
            }
        }
    }

    // 5. Pack 8-influence and 4-influence GPU skin streams
    std::vector<cykine::gpu::GpuSkinInfluence8> gpuSkin8;
    std::vector<cykine::gpu::GpuSkinInfluence> gpuSkin4;
    CHECK(succeeded(packCyKineSkinInfluences8(pack.skinWeights, tgtRemap, gpuSkin8)));
    CHECK(succeeded(packCyKineSkinInfluences4(pack.skinWeights, tgtRemap, gpuSkin4)));
    CHECK(gpuSkin8.size() == vCount && gpuSkin4.size() == vCount);

    std::printf("cydna_test_kine_bridge: OK (retargetScale=%.3f, facialTargets=%u)\n", retargeter.translationScale(),
                morphSet.count());
    return 0;
}
