// CyDNA — Files: a damaged one cannot take the memory of the machine, and saving never damages the old one.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"
#include "support/Glb.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <new>
#include <string>
#include <vector>

using namespace cydna;
namespace fs = std::filesystem;

namespace {

std::size_t gAllocated = 0u;  // bytes asked since the last reset, given back or not

template <class Decode>
std::size_t costOf(const std::vector<cysokl::u8>& bytes, const Decode& decode) {
    gAllocated = 0u;
    (void)decode(bytes);
    return gAllocated;
}

/// Writes a huge count at every place of a good file, with the right checksum, and reads it. The memory
/// asked must stay in proportion to the size of the file.
template <class Decode>
void checkHugeCounts(std::vector<cysokl::u8> bytes, const Decode& decode, const char* what) {
    const std::size_t payload = bytes.size() - 8u;
    const std::size_t limit = 20u * bytes.size() + 4096u;
    CHECK_MSG(costOf(bytes, decode) < limit, "%s: the good file takes %zu bytes", what, gAllocated);
    for (const cysokl::u32 count : {1u << 24u, 0x00100000u, 0xFFFFFFFFu}) {
        for (std::size_t at = 0; at + 4u <= payload; ++at) {
            std::array<cysokl::u8, 4> kept{};
            std::memcpy(kept.data(), bytes.data() + at, 4u);
            std::memcpy(bytes.data() + at, &count, 4u);
            const cysokl::u64 checksum = hashBytes64(std::span<const cysokl::u8>(bytes).first(payload));
            std::memcpy(bytes.data() + payload, &checksum, 8u);
            const std::size_t cost = costOf(bytes, decode);
            CHECK_MSG(cost < limit, "%s: %zu bytes on disk, %.1f MB in memory with a count of %u at byte %zu", what,
                      bytes.size(), static_cast<double>(cost) / 1.0e6, count, at);
            std::memcpy(bytes.data() + at, kept.data(), 4u);
        }
    }
}

/// A pack with one of everything.
ArchetypePack tinyPack() {
    ArchetypePack p;
    p.packName = "tiny";
    p.packId = hashName(p.packName);
    p.baseMesh.topologyName = "tiny";
    p.baseMesh.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    p.baseMesh.normals = {{-1, 0, 0}, {1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    p.baseMesh.uvs.resize(4u);
    p.baseMesh.indices = {0, 2, 1, 0, 1, 3, 0, 3, 2, 1, 2, 3};
    p.baseMesh.vertexParts.assign(4u, CanonicalPart::EyeLeft);
    p.baseMesh.vertexTiles.assign(4u, CanonicalUvTile::Tile1003_Eyes);
    for (const char* name : {"jawOpen", "smirk"}) {
        SparseMorphDelta m;
        m.name = name;
        m.id = hashName(name);
        m.category = MorphCategory::FacsExpression;
        m.vertices = {1u, 3u};
        m.positionDeltas = {{0.1f, 0, 0}, {0, 0, 0.1f}};
        m.normalDeltas = {{0, 0.1f, 0}, {0, 0, 0.1f}};
        p.morphDeltas.push_back(m);
    }
    p.joints = {{"root", -1, cyskalyr::Quat::identity()}, {"eye_l", 0, cyskalyr::Quat::identity()}};
    p.jointRegressor = {{0u, {}, {0u, 1u}, {0.5f, 0.5f}}};
    p.skinWeights.resize(4u);
    p.skinWeights[2].weights[0] = 1.0f;
    p.eyeOrbits = {{1u, CanonicalPart::EyeLeft, {1u}, {2u, 3u}, 0.1f}};
    p.surfaceAnchors = {{hashName("lash"), "lash", 1u, 0.2f, 0.3f, 0.0f}};
    p.wrinkleMappings = {{3u, 2u, 0.5f}};
    CHECK(succeeded(p.validate()));
    return p;
}

std::size_t fileCount(const fs::path& dir) {
    return static_cast<std::size_t>(std::distance(fs::directory_iterator(dir), fs::directory_iterator()));
}

}  // namespace

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC diagnostic ignored "-Wmismatched-new-delete"  // it does not see that both are replaced below
#endif
void* operator new(std::size_t size) {
    gAllocated += size;
    if (void* p = std::malloc(size != 0u ? size : 1u)) return p;
    throw std::bad_alloc();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }

int main() {
    // 1. The case of the audit: 218 bytes on disk, 768 MB in memory.
    DnaDocument doc;
    doc.characterName = "Old";
    doc.setStyleWeight("a", 0.5f);
    doc.setSlider("b", 0.5f);
    doc.setAsymmetry("c", 0.5f);
    doc.bodyIdentityPca = {0.1f, 0.2f};
    doc.faceIdentityPca = {0.3f};
    doc.setPinnedMeasurement("height_cm", 170.0f, true);
    doc.attachments.push_back(CharacterAttachment{AttachmentSlot::Hair, "hair", "mat", {}, {}});
    std::vector<cysokl::u8> bytes;
    CHECK(succeeded(encodeDna(doc, bytes)));
    checkHugeCounts(bytes, [](const auto& b) { DnaDocument out; return decodeDna(b, out); }, "character");
    CHECK(succeeded(encodeArchetypePack(tinyPack(), bytes)));
    checkHugeCounts(bytes, [](const auto& b) { ArchetypePack out; return decodeArchetypePack(b, out); }, "pack");

    // 2. Saving writes beside, then replaces. A second name of the old file still leads to its content: if the
    //    power had failed during the save, that content would still be there.
    const fs::path dir = fs::temp_directory_path() / "cydna_test_files";
    fs::remove_all(dir);
    fs::create_directories(dir / "old");
    fs::create_directories(dir / "new");
    const ArchetypePack pack = tinyPack();
    CHECK(succeeded(saveDnaFile(dir / "new" / "h\u00e9ros.cydna", doc)));
    CHECK(succeeded(saveArchetypePackFile(dir / "new" / "tiny.cydnapack", pack)));
    CyCharExportResult result;
    CHECK(succeeded(exportCyCharBundle(pack, doc, dir / "new", {}, result)));
    std::vector<std::pair<fs::path, std::string>> before;
    for (const auto& entry : fs::directory_iterator(dir / "new")) {
        before.emplace_back(dir / "old" / entry.path().filename(), testsupport::readFile(entry.path()));
        fs::create_hard_link(entry.path(), before.back().first);
    }
    CHECK(before.size() == 6u);

    DnaDocument changed = doc;
    changed.characterName = "New, with a longer name";
    changed.skin.melanin = 0.9f;
    ArchetypePack changedPack = pack;
    changedPack.packName = "tiny_changed";
    changedPack.baseMesh.topologyName = "tiny_changed";
    CHECK(succeeded(saveDnaFile(dir / "new" / "h\u00e9ros.cydna", changed)));
    CHECK(succeeded(saveArchetypePackFile(dir / "new" / "tiny.cydnapack", changedPack)));
    CHECK(succeeded(exportCyCharBundle(changedPack, changed, dir / "new", {}, result)));
    for (const auto& [path, content] : before) {
        CHECK_MSG(testsupport::readFile(path) == content, "%s was written over in place", path.filename().string().c_str());
        CHECK(testsupport::readFile(dir / "new" / path.filename()) != content);
    }
    DnaDocument read;
    CHECK(succeeded(loadDnaFile(dir / "new" / "h\u00e9ros.cydna", read)) && read.characterName == changed.characterName);
    CHECK(fileCount(dir / "new") == 6u);  // no temporary file is left

    // A save that fails says so and leaves nothing behind.
    CHECK(saveDnaFile(dir / "missing" / "a.cydna", doc) == Status::IoError);
    fs::create_directories(dir / "new" / "folder.cydna" / "x");
    CHECK(saveDnaFile(dir / "new" / "folder.cydna", doc) == Status::IoError);
    CHECK(fileCount(dir / "new") == 7u);

    fs::remove_all(dir);
    std::printf("cydna_test_files: OK\n");
    return 0;
}
