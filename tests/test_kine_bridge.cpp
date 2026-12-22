// CyDNA — Integration test verifying live CyDNA -> CyKine 0.4+ bridge.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"
#include "cydna/bridge/CyKineBridge.h"

#include "support/Check.h"
#include "support/SkinCases.h"

#include <cmath>
#include <cstdio>

using namespace cydna;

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

    // The strongest influences are kept, in the numbering of the target skeleton.
    const auto cases = testsupport::skinCases();
    std::vector<SkinInfluence8> hard;
    for (const auto& c : cases) hard.push_back(c.skin);
    CHECK(succeeded(packCyKineSkinInfluences8(hard, {}, gpuSkin8)));
    CHECK(succeeded(packCyKineSkinInfluences4(hard, {}, gpuSkin4)));
    const auto unpack = [](std::initializer_list<cysokl::u32> joints, std::initializer_list<cysokl::u32> weights) {
        std::vector<std::pair<unsigned, float>> out;
        for (std::size_t i = 0; i < joints.size(); ++i) {
            const cysokl::u32 j = joints.begin()[i], w = weights.begin()[i];
            out.emplace_back(j & 0xFFFFu, static_cast<float>(w & 0xFFFFu) / 65535.0f);
            out.emplace_back(j >> 16u, static_cast<float>(w >> 16u) / 65535.0f);
        }
        return out;
    };
    for (std::size_t i = 0; i < cases.size(); ++i) {
        const auto& s8 = gpuSkin8[i];
        const auto& s4 = gpuSkin4[i];
        testsupport::checkSkin(cases[i], unpack({s4.joints01, s4.joints23}, {s4.weights01, s4.weights23}), 1.0e-4f);
        testsupport::checkSkin(cases[i],
                               unpack({s8.joints01, s8.joints23, s8.joints45, s8.joints67},
                                      {s8.weights01, s8.weights23, s8.weights45, s8.weights67}),
                               1.0e-4f);
    }
    const std::vector<cysokl::u16> reversed = {14, 13, 12, 11, 10, 9, 8, 7, 6, 5, 4, 3, 2, 1, 0};
    CHECK(succeeded(packCyKineSkinInfluences4(hard, reversed, gpuSkin4)));
    CHECK((gpuSkin4[1].joints01 & 0xFFFFu) == 6u);  // joint 8, the strongest of the second case
    CHECK(packCyKineSkinInfluences4(hard, std::span(reversed).first(8u), gpuSkin4) == Status::InvalidArgument);

    // The 16-bit weights sum to exactly 65535, as the header says: 20 000 draws, with 1 to 8 joints.
    std::vector<SkinInfluence8> random(20'000u);
    cysokl::u32 state = 12345u;
    const auto next = [&] {
        state = state * 1664525u + 1013904223u;
        return state >> 8u;
    };
    for (SkinInfluence8& s : random) {
        const cysokl::u32 count = 1u + next() % 8u;
        for (cysokl::u32 k = 0; k < count; ++k) {
            s.joints[k] = static_cast<cysokl::u16>(k);
            s.weights[k] = static_cast<float>(1u + next() % 1000u) / 1000.0f;
        }
    }
    CHECK(succeeded(packCyKineSkinInfluences8(random, {}, gpuSkin8)));
    CHECK(succeeded(packCyKineSkinInfluences4(random, {}, gpuSkin4)));
    std::size_t wrong8 = 0u, wrong4 = 0u;
    const auto both = [](cysokl::u32 pair) { return (pair & 0xFFFFu) + (pair >> 16u); };
    for (std::size_t v = 0; v < random.size(); ++v) {
        const auto& s8 = gpuSkin8[v];
        wrong8 += both(s8.weights01) + both(s8.weights23) + both(s8.weights45) + both(s8.weights67) != 65535u;
        wrong4 += both(gpuSkin4[v].weights01) + both(gpuSkin4[v].weights23) != 65535u;
        CHECK((s8.weights01 & 0xFFFFu) >= (s8.weights01 >> 16u));  // still the strongest first
        const SkinInfluence8 exact = strongestInfluences(random[v], 8u);
        CHECK(std::abs(static_cast<float>(s8.weights01 & 0xFFFFu) - exact.weights[0] * 65535.0f) < 1.1f);
    }
    CHECK_MSG(wrong8 == 0u && wrong4 == 0u, "wrong sum for %zu vertices of 20000 with 8 influences, %zu with 4", wrong8, wrong4);

    std::printf("cydna_test_kine_bridge: OK (retargetScale=%.3f, facialTargets=%u)\n", retargeter.translationScale(),
                morphSet.count());
    return 0;
}
