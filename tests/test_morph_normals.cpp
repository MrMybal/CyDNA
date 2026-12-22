// CyDNA — Normals follow the morphs, on the processor, on the graphics card and in the GLB.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"
#include "support/Glb.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <vector>

using namespace cydna;
using cyskalyr::Vec3;

namespace {

struct Gap {
    double mean = 0.0;
    float largest = 0.0f;
};

Gap compare(const std::vector<Vec3>& a, const std::vector<Vec3>& b) {
    Gap gap;
    for (std::size_t i = 0; i < a.size(); ++i) {
        const float degrees = std::atan2(cyskalyr::length(cyskalyr::cross(a[i], b[i])), cyskalyr::dot(a[i], b[i])) * 180.0f / kPi;
        gap.mean += static_cast<double>(degrees) / static_cast<double>(a.size());
        gap.largest = std::max(gap.largest, degrees);
    }
    return gap;
}

}  // namespace

int main() {
    const ArchetypePack pack = buildCalibrationArchetypePack();
    const std::size_t vertexCount = pack.baseMesh.vertexCount();

    // The case of the audit: stylized, tall and strong. The reference is computed from the triangles.
    DnaDocument doc;
    doc.setStyleWeight("stylized_fortnite", 1.0f);
    doc.bodyIdentityPca = {0.8f, 0.9f};
    std::vector<float> weights(pack.morphDeltas.size());
    CHECK(succeeded(resolveDocumentMorphWeights(pack, doc, weights)));
    std::vector<Vec3> positions(vertexCount), normals(vertexCount), reference(vertexCount);
    CHECK(succeeded(evaluateMorphsCpu(pack, weights, positions, normals)));
    CHECK(succeeded(recomputeVertexNormals(pack.baseMesh, positions, reference)));
    const Gap cpu = compare(normals, reference);
    CHECK_MSG(cpu.mean < 0.6 && cpu.largest < 6.0f, "normals are off by %.2f degrees on average, %.2f at most", cpu.mean, cpu.largest);

    GpuMorphBuffer buffer;
    CHECK(succeeded(buildGpuMorphBuffer(pack, buffer)));
    std::vector<Vec3> gpuPositions(vertexCount), gpuNormals(vertexCount);
    CHECK(succeeded(evaluateGpuMorphBufferRef(pack.baseMesh, buffer, weights, gpuPositions, gpuNormals)));
    const Gap gpu = compare(gpuNormals, reference);
    CHECK_MSG(gpu.mean < 0.6 && gpu.largest < 6.0f, "GPU: %.2f degrees on average, %.2f at most", gpu.mean, gpu.largest);

    // One morph at a time, the normals are those of the moved surface.
    for (std::size_t m = 0; m < pack.morphDeltas.size(); ++m) {
        std::vector<float> one(pack.morphDeltas.size());
        one[m] = 1.0f;
        CHECK(succeeded(evaluateMorphsCpu(pack, one, positions, normals)));
        CHECK(succeeded(recomputeVertexNormals(pack.baseMesh, positions, reference)));
        const Gap gap = compare(normals, reference);
        CHECK_MSG(gap.largest < 0.1f, "%s: %.2f degrees at most", pack.morphDeltas[m].name.c_str(), gap.largest);
    }

    // The GLB gives them to the engine, for each expression, in its axes.
    CHECK(buffer.morphsWithoutNormals == 0u);
    const auto dir = std::filesystem::temp_directory_path() / "cydna_test_morph_normals";
    CyCharExportResult result;
    CHECK(succeeded(exportCyCharBundle(pack, DnaDocument{}, dir, {}, result)));
    {
        const testsupport::Glb glb(result.glbPath);
        const auto& names = glb.doc["meshes"][0]["extras"]["targetNames"];
        const auto base = glb.read<float>(glb.attribute("NORMAL"), 3u);
        CHECK(names.size() == 2u && glb.primitive()["targets"].size() == 2u);
        for (std::size_t t = 0; t < names.size(); ++t) {
            const auto delta = glb.read<float>(glb.primitive()["targets"][t]["NORMAL"].index(), 3u);
            std::vector<float> one(pack.morphDeltas.size());
            one[static_cast<std::size_t>(pack.findMorphByName(names[t].string))] = 1.0f;
            CHECK(succeeded(evaluateMorphsCpu(pack, one, positions)));
            CHECK(succeeded(recomputeVertexNormals(pack.baseMesh, positions, reference)));
            for (std::size_t v = 0; v < vertexCount; ++v) {
                const Vec3 n{base[v * 3u] + delta[v * 3u], base[v * 3u + 1u] + delta[v * 3u + 1u], base[v * 3u + 2u] + delta[v * 3u + 2u]};
                normals[v] = Vec3{n.z, -n.x, n.y};
            }
            const Gap gap = compare(normals, reference);
            CHECK_MSG(gap.largest < 0.1f, "GLB, %s: %.2f degrees at most", names[t].string.c_str(), gap.largest);
        }
    }

    // Without them, a pack still works and says so; the GLB has no NORMAL in its targets.
    ArchetypePack bare = pack;
    for (SparseMorphDelta& m : bare.morphDeltas) m.normalDeltas.clear();
    CHECK(succeeded(buildGpuMorphBuffer(bare, buffer)) && buffer.morphsWithoutNormals == bare.morphDeltas.size());
    CHECK(succeeded(exportCyCharBundle(bare, DnaDocument{}, dir, {}, result)));
    CHECK(!testsupport::Glb(result.glbPath).primitive()["targets"][0].has("NORMAL"));
    std::filesystem::remove_all(dir);

    // Normals made by the author of the pack are kept.
    bare.morphDeltas[0].normalDeltas.assign(bare.morphDeltas[0].vertices.size(), Vec3{0.0f, 0.0f, 0.25f});
    CHECK(succeeded(computeMorphNormalDeltas(bare)));
    CHECK(bare.morphDeltas[0].normalDeltas[0].z == 0.25f && bare.morphDeltas[0].normalDeltas.size() == bare.morphDeltas[0].vertices.size());
    CHECK(bare.morphDeltas[1].normalDeltas.size() == pack.morphDeltas[1].normalDeltas.size());

    std::printf("cydna_test_morph_normals: OK (%.2f degrees on average, %.2f at most)\n", cpu.mean, cpu.largest);
    return 0;
}
