// CyDNA — Morph CPU vs GPU CSR equivalence, JointRegressor accuracy, eye clearance & surface anchors.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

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
    CHECK(succeeded(pack.validate()));

    GpuMorphBuffer gpuMorph;
    CHECK(succeeded(buildGpuMorphBuffer(pack, gpuMorph)));
    CHECK(gpuMorph.vertexCount == pack.baseMesh.vertexCount());

    // Test 10 diverse realistic + stylized extreme morphologies
    struct Case {
        const char* name;
        float fortnite;
        float cinema;
        float bodyHeight;
        float bodyMass;
        float faceWidth;
        float eyeScale;
    };
    const Case cases[10] = {
        {"neutral", 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f},
        {"tall_athletic", 0.0f, 0.0f, 1.0f, 0.4f, 0.1f, 0.0f},
        {"short_slim", 0.0f, 0.0f, -1.0f, -0.5f, -0.2f, 0.0f},
        {"heavy_broad", 0.0f, 0.0f, 0.2f, 1.2f, 0.8f, -0.1f},
        {"fortnite_hero", 1.0f, 0.0f, 0.3f, -0.2f, 0.0f, 0.3f},
        {"fortnite_extreme_eyes", 1.0f, 0.0f, -0.6f, -0.3f, 0.3f, 1.2f},
        {"cinema_hero", 0.0f, 1.0f, 0.0f, 0.0f, -0.2f, 0.6f},
        {"cinema_giant", 0.0f, 0.8f, 1.5f, 0.9f, 0.5f, 0.4f},
        {"hybrid_style", 0.5f, 0.5f, -0.8f, 0.5f, -0.4f, 0.9f},
        {"extreme_tiny_stylized", 1.0f, 0.3f, -1.4f, -0.6f, 0.2f, 1.5f},
    };

    const cysokl::u32 vCount = pack.baseMesh.vertexCount();
    std::vector<float> weights(pack.morphDeltas.size(), 0.0f);
    std::vector<cyskalyr::Vec3> cpuPos(vCount), cpuNrm(vCount);
    std::vector<cyskalyr::Vec3> gpuPos(vCount), gpuNrm(vCount);

    for (const auto& tc : cases) {
        DnaDocument doc;
        doc.characterName = tc.name;
        doc.archetypePackId = pack.packId;
        doc.topologyVersion = pack.baseMesh.topologyVersion;
        doc.setStyleWeight("stylized_fortnite", tc.fortnite);
        doc.setStyleWeight("stylized_cinema", tc.cinema);
        doc.bodyIdentityPca = {tc.bodyHeight, tc.bodyMass};
        doc.faceIdentityPca = {tc.faceWidth};
        doc.setSlider("eye_scale", tc.eyeScale);

        CHECK(succeeded(resolveDocumentMorphWeights(pack, doc, weights)));
        CHECK(succeeded(evaluateMorphsCpu(pack, weights, cpuPos, cpuNrm, 0.0f)));
        CHECK(succeeded(evaluateGpuMorphBufferRef(pack.baseMesh, gpuMorph, weights, gpuPos, gpuNrm)));

        // 1. CPU vs GPU CSR equivalence
        for (cysokl::u32 v = 0; v < vCount; ++v) {
            CHECK(cyskalyr::length(cpuPos[v] - gpuPos[v]) < 1.0e-4f);
            CHECK(cyskalyr::length(cpuNrm[v] - gpuNrm[v]) < 1.0e-4f);
        }

        // 2. Enforce zero eyelid-eyeball penetration even on 2x stylized eyes
        std::vector<EvaluatedEyeOrbit> orbits;
        CHECK(succeeded(enforceEyeClearance(pack, cpuPos, orbits)));
        CHECK(orbits.size() == 2u);
        for (const auto& orb : orbits) {
            CHECK(orb.eyeballRadiusCm > 0.5f);
            CHECK(orb.minEyelidClearanceCm >= 0.079f);  // >= 0.08 cm tolerance
        }

        // 3. JointRegressor + InverseBind * ModelBind == Identity
        EvaluatedRig rig;
        CHECK(succeeded(evaluateJointRegressor(pack, cpuPos, rig)));
        CHECK(rig.localBindPose.size() == pack.joints.size());
        for (std::size_t j = 0; j < pack.joints.size(); ++j) {
            const cyskalyr::Mat3x4 m = rig.modelBindPose[j].toMat3x4();
            const cyskalyr::Mat3x4 prod = m * rig.inverseBindMatrices[j];
            CHECK(std::abs(prod.r0.x - 1.0f) < 1.0e-4f && std::abs(prod.r1.y - 1.0f) < 1.0e-4f &&
                  std::abs(prod.r2.z - 1.0f) < 1.0e-4f);
            CHECK(std::abs(prod.r0.w) < 1.0e-3f && std::abs(prod.r1.w) < 1.0e-3f && std::abs(prod.r2.w) < 1.0e-3f);
        }

        // 4. Barycentric surface anchors stay finite and smoothly attached
        for (const auto& anchor : pack.surfaceAnchors) {
            cyskalyr::Transform xf{};
            CHECK(succeeded(evaluateSurfaceAnchor(pack.baseMesh, cpuPos, anchor, xf)));
            CHECK(std::isfinite(xf.translation.x) && std::isfinite(xf.translation.y) && std::isfinite(xf.translation.z));
            CHECK(std::abs(cyskalyr::length(cyskalyr::Vec4{xf.rotation.x, xf.rotation.y, xf.rotation.z, xf.rotation.w}) -
                           1.0f) < 1.0e-4f);
        }
    }

    // 5. Wrinkle weights: channels in the order of facsChannelName(), each region clamped to [0, 1]
    std::vector<float> facs(kArkitChannelCount, 0.0f);
    const auto setChannel = [&](const char* name, float value) {
        const cysokl::i32 channel = pack.findFacsChannel(name);
        if (channel >= 0) facs[static_cast<std::size_t>(channel)] = value;
        return channel >= 0 && pack.facsChannelName(static_cast<cysokl::u32>(channel)) == name;
    };
    CHECK(setChannel("browInnerUp", 0.7f) && setChannel("browDownLeft", 0.8f) && setChannel("browDownRight", 0.8f));
    CHECK(setChannel("eyeSquintLeft", 0.5f) && setChannel("mouthSmileLeft", 1.0f) && setChannel("jawOpen", 1.0f));
    CHECK(setChannel("eyeBlinkLeft", 1.0f));  // no wrinkle
    const gpu::GpuDnaWrinkleWeights w = evaluateWrinkleWeights(pack, facs);
    CHECK(std::abs(w.regions0123.x - 0.7f) < 1.0e-5f);   // forehead
    CHECK(std::abs(w.regions0123.y - 1.0f) < 1.0e-5f);   // glabella clamped (0.8*0.9 + 0.8*0.9 = 1.44 -> 1.0)
    CHECK(std::abs(w.regions0123.z - 0.5f) < 1.0e-5f);   // crow's feet left
    CHECK(w.regions0123.w == 0.0f);
    CHECK(std::abs(w.regions4567.x - 0.85f) < 1.0e-5f);  // nasolabial left
    CHECK(w.regions4567.y == 0.0f);
    CHECK(std::abs(w.regions4567.z - 0.7f) < 1.0e-5f);   // neck
    CHECK(w.regions4567.w == 0.0f);                      // lips

    // An expression that ARKit does not have is a channel of its own, after the 52 others.
    ArchetypePack extended = pack;
    SparseMorphDelta custom;
    custom.name = "nostrilFlare";
    custom.id = hashName(custom.name);
    custom.category = MorphCategory::FacsExpression;
    extended.morphDeltas.push_back(custom);
    CHECK(extended.findFacsChannel("nostrilFlare") == static_cast<cysokl::i32>(kArkitChannelCount));
    CHECK(extended.facsChannelName(kArkitChannelCount) == "nostrilFlare");
    CHECK(extended.facsChannelName(kArkitChannelCount + 1u).empty());
    CHECK(pack.findFacsChannel("nostrilFlare") == -1);

    std::printf("cydna_test_morph_rig: OK (10 extreme morphologies verified)\n");
    return 0;
}
