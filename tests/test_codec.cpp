// CyDNA — Binary codec round-trip, size budget, and corruption rejection tests.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include <cmath>
#include <cstdio>
#include <filesystem>

using namespace cydna;

#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            std::fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, #cond);                 \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

int main() {
    // 1. DnaDocument binary round-trip + compact size check (< 50 KB)
    DnaDocument doc;
    doc.characterName = "Hero_Stylized_01";
    doc.archetypePackId = hashName("cydna_calibration_pack_v1");
    doc.topologyVersion = 1u;
    doc.seed = 0xCAFEBABE12345678ull;
    doc.rigProfile = RigTargetProfile::Ue5Manny;
    doc.setStyleWeight("stylized_fortnite", 0.85f);
    doc.bodyIdentityPca = {0.25f, -0.4f, 0.1f, 0.0f};
    doc.faceIdentityPca = {-0.15f, 0.3f};
    doc.setSlider("eye_scale", 0.4f);
    doc.setSlider("height_scale", -0.1f);
    doc.setAsymmetry("nose_tilt", 0.08f);
    doc.setPinnedMeasurement("height_cm", 174.5f, true);
    doc.skin.styleMode = RenderStyleMode::StylizedFortnite;
    doc.skin.stylizeBlend = 0.85f;
    doc.skin.melanin = 0.42f;
    doc.skin.customAlbedoId = "tex_hero_albedo_4k";
    doc.eyes.pupilScale = 0.36f;
    doc.attachments.push_back(CharacterAttachment{
        AttachmentSlot::Hair, "groom_layered_waves", "mat_hair_blonde", {0.85f, 0.72f, 0.45f}, {0.4f, 0.2f, 0.7f}});

    std::vector<cysokl::u8> dnaBytes;
    CHECK(succeeded(encodeDna(doc, dnaBytes)));
    CHECK(dnaBytes.size() < 4096u);  // well under the 50 KB budget

    DnaDocument decoded;
    CHECK(succeeded(decodeDna(dnaBytes, decoded)));
    CHECK(decoded.characterName == doc.characterName);
    CHECK(decoded.archetypePackId == doc.archetypePackId);
    CHECK(decoded.seed == doc.seed);
    CHECK(decoded.rigProfile == doc.rigProfile);
    CHECK(std::abs(decoded.styleWeight(hashName("stylized_fortnite")) - 0.85f) < 1.0e-6f);
    CHECK(std::abs(decoded.sliderValue(hashName("eye_scale")) - 0.4f) < 1.0e-6f);
    CHECK(decoded.pinnedMeasurements.size() == 1u && decoded.pinnedMeasurements[0].pinned);
    CHECK(decoded.skin.customAlbedoId == "tex_hero_albedo_4k");
    CHECK(decoded.attachments.size() == 1u && decoded.attachments[0].assetId == "groom_layered_waves");

    // 2. Corruption & checksum rejection
    std::vector<cysokl::u8> corrupted = dnaBytes;
    corrupted[corrupted.size() / 2u] ^= 0x5Au;
    DnaDocument dummy;
    CHECK(decodeDna(corrupted, dummy) == Status::CorruptData);

    // 3. UTF-8 file save/load round-trip
    const auto tempPath = std::filesystem::temp_directory_path() / "cydna_test_persônnage.cydna";
    CHECK(succeeded(saveDnaFile(tempPath, doc)));
    DnaDocument fromFile;
    CHECK(succeeded(loadDnaFile(tempPath, fromFile)));
    CHECK(fromFile.characterName == doc.characterName);
    std::filesystem::remove(tempPath);

    // 4. ArchetypePack binary round-trip
    const ArchetypePack pack = buildCalibrationArchetypePack();
    CHECK(succeeded(pack.validate()));
    std::vector<cysokl::u8> packBytes;
    CHECK(succeeded(encodeArchetypePack(pack, packBytes)));

    ArchetypePack decodedPack;
    CHECK(succeeded(decodeArchetypePack(packBytes, decodedPack)));
    CHECK(decodedPack.packId == pack.packId);
    CHECK(decodedPack.baseMesh.topologyHash() == pack.baseMesh.topologyHash());
    CHECK(decodedPack.morphDeltas.size() == pack.morphDeltas.size());
    CHECK(decodedPack.joints.size() == pack.joints.size());
    CHECK(decodedPack.eyeOrbits.size() == pack.eyeOrbits.size());
    CHECK(decodedPack.surfaceAnchors.size() == pack.surfaceAnchors.size());

    std::printf("cydna_test_codec: OK (.cydna=%zu B, .cydnapack=%zu B)\n", dnaBytes.size(), packBytes.size());
    return 0;
}
