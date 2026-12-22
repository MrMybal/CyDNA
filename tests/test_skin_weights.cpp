// CyDNA — Skin weights of the GLB: the strongest influences are kept, and their sum is 1.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"
#include "support/Glb.h"
#include "support/SkinCases.h"

#include <cstdio>
#include <filesystem>

using namespace cydna;

int main() {
    ArchetypePack pack = buildCalibrationArchetypePack();
    const auto cases = testsupport::skinCases();
    for (std::size_t i = 0; i < cases.size(); ++i) pack.skinWeights[i] = cases[i].skin;
    CHECK(succeeded(pack.validate()));

    EvaluatedRig rig;
    CHECK(succeeded(evaluateJointRegressor(pack, pack.baseMesh.positions, rig)));
    const auto path = std::filesystem::temp_directory_path() / "cydna_test_skin_weights.glb";
    for (const bool eight : {false, true}) {
        CyCharExportOptions options;
        options.exportEightSkinInfluences = eight;
        CHECK(succeeded(exportCharacterGlb(pack, DnaDocument{}, rig, pack.baseMesh.positions, pack.baseMesh.normals,
                                           path, options)));
        const testsupport::Glb glb(path);
        CHECK(glb.primitive()["attributes"].has("JOINTS_1") == eight);
        const cysokl::u32 count = eight ? 8u : 4u;
        std::vector<std::vector<cysokl::u16>> joints;
        std::vector<std::vector<float>> weights;
        for (cysokl::u32 set = 0; set < count / 4u; ++set) {
            joints.push_back(glb.read<cysokl::u16>(glb.attribute(set == 0u ? "JOINTS_0" : "JOINTS_1"), 4u));
            weights.push_back(glb.read<float>(glb.attribute(set == 0u ? "WEIGHTS_0" : "WEIGHTS_1"), 4u));
        }
        for (std::size_t v = 0; v < pack.skinWeights.size(); ++v) {
            std::vector<std::pair<unsigned, float>> got;
            float sum = 0.0f;
            for (std::size_t k = 0; k < count; ++k) {
                got.emplace_back(joints[k / 4u][v * 4u + k % 4u], weights[k / 4u][v * 4u + k % 4u]);
                sum += got.back().second;
            }
            if (v < cases.size()) testsupport::checkSkin(cases[v], got, 1.0e-6f);
            CHECK(std::abs(sum - 1.0f) < 1.0e-6f);
        }
    }
    std::filesystem::remove(path);

    std::printf("cydna_test_skin_weights: OK\n");
    return 0;
}
