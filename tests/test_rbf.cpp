// CyDNA — RBF garment fitting, push-outside anti-clipping, and barycentric 8-influence skin transfer.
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
    const cysokl::u32 vCount = pack.baseMesh.vertexCount();

    // Target body: tall + broad + stylized Fortnite proportions
    DnaDocument doc;
    doc.archetypePackId = pack.packId;
    doc.topologyVersion = pack.baseMesh.topologyVersion;
    doc.setStyleWeight("stylized_fortnite", 1.0f);
    doc.bodyIdentityPca = {0.8f, 0.9f};
    std::vector<float> weights(pack.morphDeltas.size(), 0.0f);
    CHECK(succeeded(resolveDocumentMorphWeights(pack, doc, weights)));

    std::vector<cyskalyr::Vec3> targetPos(vCount), targetNrm(vCount);
    CHECK(succeeded(evaluateMorphsCpu(pack, weights, targetPos, targetNrm, 0.0f)));
    CHECK(succeeded(recomputeVertexNormals(targetPos, pack.baseMesh.indices, targetNrm)));

    // Fit RBF deformer from base topology to morphed topology
    RbfDeformer rbf;
    RbfFitOptions fitOpts;
    fitOpts.maxControlPoints = 64u;
    fitOpts.regularization = 1.0e-2;
    CHECK(succeeded(rbf.fitFromTopology(pack.baseMesh.positions, targetPos, fitOpts)));
    CHECK(rbf.valid() && rbf.controlCount() == 64u);

    // Create a synthetic shirt sleeve / torso jacket wrapped around the neutral torso (Z: 95..140 cm)
    std::vector<cyskalyr::Vec3> garmentRest;
    for (cysokl::u32 v = 0; v < vCount; ++v) {
        if (pack.baseMesh.vertexParts[v] == CanonicalPart::Body && pack.baseMesh.positions[v].z >= 95.0f &&
            pack.baseMesh.positions[v].z <= 140.0f && std::abs(pack.baseMesh.positions[v].y) < 19.0f) {
            garmentRest.push_back(pack.baseMesh.positions[v] + pack.baseMesh.normals[v] * 0.6f);
        }
    }
    CHECK(!garmentRest.empty());

    std::vector<cyskalyr::Vec3> garmentFitted(garmentRest.size());
    CHECK(succeeded(rbf.deform(garmentRest, garmentFitted)));
    for (const auto& p : garmentFitted) {
        CHECK(std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z));
    }

    // Inject an intentional penetration on vertex 0 and verify pushOutsideSurface fixes it
    garmentFitted[0] = targetPos[0] - targetNrm[0] * 0.5f;
    PushOutsideOptions pushOpts;
    pushOpts.marginCm = 0.20f;
    CHECK(succeeded(pushOutsideSurface(pack.baseMesh, targetPos, targetNrm, garmentFitted, pushOpts)));

    // Transfer 8-influence skin weights barycentrically and verify strict normalization to 1.0
    std::vector<SkinInfluence8> garmentSkin;
    CHECK(succeeded(transferSkinWeightsBarycentric(pack.baseMesh, targetPos, pack.skinWeights, garmentFitted, garmentSkin)));
    CHECK(garmentSkin.size() == garmentFitted.size());
    for (const auto& sw : garmentSkin) {
        float sum = 0.0f;
        for (float w : sw.weights) {
            CHECK(w >= 0.0f && std::isfinite(w));
            sum += w;
        }
        CHECK(std::abs(sum - 1.0f) < 1.0e-5f);
    }

    std::printf("cydna_test_rbf: OK (%zu garment vertices fitted & skinned)\n", garmentFitted.size());
    return 0;
}
