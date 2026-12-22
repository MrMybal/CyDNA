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

    const cysokl::i32 jawCh = facialRig.findChannel(cykine::CurveId("jawOpen"));
    CHECK(jawCh >= 0);
    facialRig.setOverride(static_cast<cysokl::u32>(jawCh), 0.75f, 1.0f);
    facialRig.setOverride(0u, 0.80f, 1.0f);  // channel 0 -> forehead wrinkle

    cykine::MorphWeights outWeights;
    CHECK(cykine::succeeded(outWeights.create(morphSet.count())));
    facialRig.evaluate({}, {}, outWeights);
    const cykine::gpu::GpuWrinkleWeights gw = facialRig.gpuWrinkleWeights();
    CHECK(gw.regions0.x >= 0.79f);  // forehead wrinkle active

    // 5. Pack 8-influence and 4-influence GPU skin streams
    std::vector<cykine::gpu::GpuSkinInfluence8> gpuSkin8;
    std::vector<cykine::gpu::GpuSkinInfluence> gpuSkin4;
    CHECK(succeeded(packCyKineSkinInfluences8(pack.skinWeights, tgtRemap, gpuSkin8)));
    CHECK(succeeded(packCyKineSkinInfluences4(pack.skinWeights, tgtRemap, gpuSkin4)));
    CHECK(gpuSkin8.size() == vCount && gpuSkin4.size() == vCount);

    std::printf("cydna_test_kine_bridge: OK (retargetScale=%.3f, facialTargets=%u, foreheadWrinkle=%.2f)\n",
                retargeter.translationScale(), morphSet.count(), gw.regions0.x);
    return 0;
}
