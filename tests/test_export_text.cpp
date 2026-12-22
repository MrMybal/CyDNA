// CyDNA — The text of the exported files: valid JSON, whatever the language of the program.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"
#include "support/Glb.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <locale>
#include <string>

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
    const testsupport::Glb read(result.glbPath);

    std::filesystem::remove_all(dir);
    std::printf("cydna_test_export_text: OK\n");
    return 0;
}
