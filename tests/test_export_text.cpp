// CyDNA — The text of the exported files: valid JSON, whatever the language of the program.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"
#include "support/Glb.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <locale>
#include <string>
#include <vector>

using namespace cydna;
using testsupport::Json;
using testsupport::parseJson;
using testsupport::readFile;

namespace {

/// Numbers as in French: 1 234,5. It does not need the language to be installed.
struct FrenchNumbers : std::numpunct<char> {
    char do_decimal_point() const override { return ','; }
    char do_thousands_sep() const override { return ' '; }
    std::string do_grouping() const override { return "\3"; }
};

}  // namespace

int main() {
    const ArchetypePack pack = buildCalibrationArchetypePack();
    DnaDocument doc;
    doc.archetypePackId = pack.packId;
    doc.seed = 54321u;
    doc.skin.melanin = 0.35f;
    const auto dir = std::filesystem::temp_directory_path() / "cydna_test_export_text";
    CyCharExportResult result;

    // 1. The files are the same in a program in French.
    CHECK(succeeded(exportCyCharBundle(pack, doc, dir, {}, result)));
    const std::string glb = readFile(result.glbPath), manifest = readFile(result.manifestPath),
                      skin = readFile(result.shaderixelJsonPath);
    const std::locale before = std::locale::global(std::locale(std::locale::classic(), new FrenchNumbers));
    CHECK(succeeded(exportCyCharBundle(pack, doc, dir, {}, result)));
    const std::string frenchSkin = readFile(result.shaderixelJsonPath);
    CHECK_MSG(frenchSkin == skin, "%s", frenchSkin.substr(0, 200).c_str());
    CHECK(readFile(result.glbPath) == glb);
    CHECK(readFile(result.manifestPath) == manifest);
    std::locale::global(before);

    const Json parsed = parseJson(skin);
    CHECK(parsed["seed"].number == 54321.0);
    CHECK(std::abs(parsed["skin"]["melanin"].number - 0.35) < 1.0e-5);
    CHECK(parseJson(manifest)["stats"]["vertices"].index() == pack.baseMesh.vertexCount());

    // 2. The bounds of the positions are exactly those of the values, for the body and for each expression.
    const testsupport::Glb read(result.glbPath);
    std::size_t bounded = 0u;
    for (std::size_t a = 0; a < read.doc["accessors"].size(); ++a) {
        const Json& accessor = read.doc["accessors"][a];
        if (!accessor.has("min")) continue;
        ++bounded;
        const std::vector<float> values = read.read<float>(a, 3u);
        for (std::size_t axis = 0; axis < 3u; ++axis) {
            float least = values[axis], most = values[axis];
            for (std::size_t i = axis; i < values.size(); i += 3u) {
                least = std::min(least, values[i]);
                most = std::max(most, values[i]);
            }
            CHECK_MSG(accessor["min"][axis].number == static_cast<double>(least), "accessor %zu, axis %zu: min %.12g written for %.12g",
                      a, axis, accessor["min"][axis].number, static_cast<double>(least));
            CHECK_MSG(accessor["max"][axis].number == static_cast<double>(most), "accessor %zu, axis %zu: max %.12g written for %.12g",
                      a, axis, accessor["max"][axis].number, static_cast<double>(most));
        }
    }
    CHECK(bounded == 1u + read.primitive()["targets"].size());
    CHECK(read.doc["asset"]["generator"].string == std::string("CyDNA ") + CYDNA_VERSION_STRING);

    // 3. A name can hold any character, as when it is pasted from another program.
    doc.characterName = "Zo\xC3\xAB \"the\\fox\"";
    for (char c = 1; c < 0x20; ++c) doc.characterName.push_back(c);
    CHECK(succeeded(exportCyCharBundle(pack, doc, dir, {}, result)));
    CHECK(parseJson(readFile(result.manifestPath))["characterName"].string == doc.characterName);
    CHECK(testsupport::Glb(result.glbPath).doc["scenes"][0]["name"].string == doc.characterName);
    (void)parseJson(readFile(result.shaderixelJsonPath));

    std::filesystem::remove_all(dir);
    std::printf("cydna_test_export_text: OK\n");
    return 0;
}
