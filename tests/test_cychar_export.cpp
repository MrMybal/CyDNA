// CyDNA — Tests for .cychar production bundle, GLB v2 export, and 200-NPC crowd batch generation.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"
#include "cydna/cook/CrowdGenerator.h"
#include "cydna/io/CyCharBundle.h"

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <set>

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

    // 1. Export a full .cychar bundle (DNA + GLB + Shaderixel DNA JSON + Manifest)
    DnaDocument doc;
    doc.characterName = "Hero_Export_01";
    doc.archetypePackId = pack.packId;
    doc.topologyVersion = pack.baseMesh.topologyVersion;
    doc.seed = 4242ull;
    doc.setStyleWeight("stylized_cinema", 0.7f);
    doc.bodyIdentityPca = {0.3f, -0.2f};
    doc.skin.styleMode = RenderStyleMode::StylizedCinema;
    doc.skin.stylizeBlend = 0.7f;

    const auto outDir = std::filesystem::temp_directory_path() / "cydna_test_cychar_bundle";
    std::filesystem::remove_all(outDir);

    CyCharExportOptions opts;
    opts.includeFacsMorphTargets = true;
    opts.exportEightSkinInfluences = true;
    opts.unrealTargetFolder = "/Game/Characters/Hero_Export_01";

    CyCharExportResult res;
    CHECK(succeeded(exportCyCharBundle(pack, doc, outDir, opts, res)));
    CHECK(std::filesystem::exists(res.dnaPath));
    CHECK(std::filesystem::exists(res.glbPath));
    CHECK(std::filesystem::exists(res.shaderixelJsonPath));
    CHECK(std::filesystem::exists(res.manifestPath));
    CHECK(res.exportedVertexCount == pack.baseMesh.vertexCount());
    CHECK(res.exportedJointCount == pack.joints.size());
    CHECK(res.exportedMorphTargetCount >= 2u);

    // Verify GLB magic header ("glTF", version 2)
    {
        std::ifstream f(res.glbPath, std::ios::binary);
        char hdr[12]{};
        f.read(hdr, 12);
        CHECK(f.good());
        CHECK(std::memcmp(hdr, "glTF", 4) == 0);
        cysokl::u32 ver = 0;
        std::memcpy(&ver, hdr + 4, 4);
        CHECK(ver == 2u);
    }

    std::filesystem::remove_all(outDir);

    // 2. Generate 200 unique deterministic crowd NPCs
    CrowdGenRules rules;
    rules.masterSeed = 20261221ull;
    rules.namePrefix = "Crowd_";
    rules.styleMode = RenderStyleMode::StylizedFortnite;
    rules.stylizeBlendMin = 0.6f;
    rules.stylizeBlendMax = 1.0f;
    rules.styleMorphName = "stylized_fortnite";

    std::vector<DnaDocument> crowdA, crowdB;
    CHECK(succeeded(generateCrowdDna(pack, 200u, rules, crowdA)));
    CHECK(succeeded(generateCrowdDna(pack, 200u, rules, crowdB)));
    CHECK(crowdA.size() == 200u);

    std::set<cysokl::u64> uniqueSeeds;
    for (std::size_t i = 0; i < 200u; ++i) {
        CHECK(crowdA[i].seed == crowdB[i].seed);  // deterministic
        CHECK(crowdA[i].skin.melanin == crowdB[i].skin.melanin);
        uniqueSeeds.insert(crowdA[i].seed);
    }
    CHECK(uniqueSeeds.size() == 200u);

    std::printf("cydna_test_cychar_export: OK (GLB v2 + .cychar bundle + 200 unique crowd DNA)\n");
    return 0;
}
