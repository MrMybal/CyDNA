// CyDNA — Normals across the seams of the UV layout, on the calibration body and on small meshes.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Glb.h"

#include <cmath>
#include <vector>

using namespace cydna;
using cyskalyr::Vec3;

namespace {

float angleDegrees(const Vec3& a, const Vec3& b) {
    return std::atan2(cyskalyr::length(cyskalyr::cross(a, b)), cyskalyr::dot(a, b)) * 180.0f / kPi;
}

struct Seams {
    int pairs = 0;
    double mean = 0.0;
    float worst = 0.0f;
};

/// Angle between the normals of vertices of one part that are at the same place.
Seams measureSeams(const CanonicalMesh& mesh, const std::vector<Vec3>& positions, const std::vector<Vec3>& normals) {
    Seams s;
    for (cysokl::u32 a = 0; a < mesh.vertexCount(); ++a) {
        for (cysokl::u32 b = a + 1u; b < mesh.vertexCount(); ++b) {
            if (mesh.vertexParts[a] != mesh.vertexParts[b] || cyskalyr::length(positions[a] - positions[b]) > 1.0e-4f) continue;
            const float angle = angleDegrees(normals[a], normals[b]);
            s.mean += static_cast<double>(angle);
            s.worst = std::max(s.worst, angle);
            ++s.pairs;
        }
    }
    s.mean /= std::max(1, s.pairs);
    return s;
}

}  // namespace

int main() {
    const ArchetypePack pack = buildCalibrationArchetypePack();
    const CanonicalMesh& mesh = pack.baseMesh;

    // 1. The base normals of the pack.
    const Seams base = measureSeams(mesh, mesh.positions, mesh.normals);
    CHECK(base.pairs > 100);
    CHECK_MSG(base.worst < 0.1f, "base mesh: %.1f degrees on average, %.1f at most", base.mean, base.worst);

    // 2. The normals of an exported character.
    DnaDocument doc;
    doc.archetypePackId = pack.packId;
    doc.setStyleWeight("stylized_fortnite", 1.0f);
    doc.bodyIdentityPca = {0.8f, 0.9f};
    const auto dir = std::filesystem::temp_directory_path() / "cydna_test_normals";
    CyCharExportResult result;
    CHECK(succeeded(exportCyCharBundle(pack, doc, dir, {}, result)));
    const testsupport::Glb glb(result.glbPath);
    const auto load = [&](const char* name) {
        const std::vector<float> raw = glb.read<float>(glb.attribute(name), 3u);
        std::vector<Vec3> out(raw.size() / 3u);
        for (std::size_t i = 0; i < out.size(); ++i) out[i] = Vec3{raw[i * 3u], raw[i * 3u + 1u], raw[i * 3u + 2u]};
        return out;
    };
    std::vector<Vec3> positions = load("POSITION");
    for (Vec3& p : positions) p = p * 100.0f;
    const Seams exported = measureSeams(mesh, positions, load("NORMAL"));
    CHECK(exported.pairs > 100);
    CHECK_MSG(exported.worst < 0.1f, "export: %.1f degrees on average, %.1f at most", exported.mean, exported.worst);
    std::filesystem::remove_all(dir);

    // 3. A body and a head that meet at the neck, on two UV tiles: a flat strip bent by 20 degrees. The
    //    joint is smooth when the pack says so, and stays an edge when it does not.
    const auto strip = [](float authoredAngle) {
        CanonicalMesh m;
        const float bend = 20.0f * kPi / 180.0f, half = authoredAngle * kPi / 360.0f;
        const Vec3 along{0.0f, std::cos(bend), -std::sin(bend)};
        m.positions = {{0, -1, 0}, {1, -1, 0}, {0, 0, 0}, {1, 0, 0}, {0, 0, 0}, {1, 0, 0}, along, along + Vec3{1, 0, 0}};
        const Vec3 left{0.0f, -std::sin(half), std::cos(half)}, right{0.0f, std::sin(half), std::cos(half)};
        m.normals = {left, left, left, left, right, right, right, right};
        m.uvs.assign(8u, {});
        m.indices = {0, 1, 2, 1, 3, 2, 4, 5, 6, 5, 7, 6};
        m.vertexParts = {CanonicalPart::Body, CanonicalPart::Body, CanonicalPart::Body, CanonicalPart::Body,
                         CanonicalPart::Head, CanonicalPart::Head, CanonicalPart::Head, CanonicalPart::Head};
        m.vertexTiles.assign(8u, CanonicalUvTile::Tile1002_Body);
        return m;
    };
    std::vector<Vec3> normals(8u);
    for (const bool prepared : {true, false}) {
        CanonicalMesh neck = strip(1.0f);
        if (prepared) CHECK(succeeded(buildSeamGroups(neck)));
        CHECK(succeeded(neck.validate()));
        CHECK(succeeded(recomputeVertexNormals(neck, neck.positions, normals)));
        CHECK(angleDegrees(normals[2], normals[4]) < 0.01f && angleDegrees(normals[3], normals[5]) < 0.01f);
        CHECK(std::abs(angleDegrees(normals[0], normals[2]) - 10.0f) < 6.0f);

        CanonicalMesh edge = strip(90.0f);
        if (prepared) CHECK(succeeded(buildSeamGroups(edge)));
        CHECK(succeeded(recomputeVertexNormals(edge, edge.positions, normals)));
        CHECK(std::abs(angleDegrees(normals[2], normals[4]) - 20.0f) < 0.1f);
    }

    // 4. The two faces of a sheet (an eyelash card) are at the same place: they keep opposite normals.
    CanonicalMesh card = strip(1.0f);
    card.positions = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}, {0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {1, 1, 0}};
    for (std::size_t v = 0; v < 8u; ++v) card.normals[v] = Vec3{0.0f, 0.0f, v < 4u ? 1.0f : -1.0f};
    card.indices = {0, 1, 2, 1, 3, 2, 4, 6, 5, 5, 6, 7};
    CHECK(succeeded(buildSeamGroups(card)));
    CHECK(succeeded(recomputeVertexNormals(card, card.positions, normals)));
    for (std::size_t v = 0; v < 8u; ++v) CHECK(angleDegrees(normals[v], card.normals[v]) < 0.01f);

    // 5. A file gives the same groups again, and damaged groups are refused.
    std::vector<cysokl::u8> bytes;
    ArchetypePack decoded;
    CHECK(succeeded(encodeArchetypePack(pack, bytes)) && succeeded(decodeArchetypePack(bytes, decoded)));
    CHECK(decoded.baseMesh.seamGroups == mesh.seamGroups);
    decoded.baseMesh.seamGroups[3] = mesh.vertexCount();
    CHECK(decoded.validate() == Status::CorruptData);

    // A position can be any finite number in a damaged file. (The sanitizers check the conversions.)
    CanonicalMesh far;
    far.positions = {{3.0e38f, 0, 0}, {-3.0e38f, 0, 0}, {3.0e38f, 0, 0}, {1.0e18f, 0, 0}};
    far.normals.assign(4u, Vec3{0.0f, 0.0f, 1.0f});
    CHECK(succeeded(buildSeamGroups(far)));
    CHECK((far.seamGroups == std::vector<cysokl::u32>{0u, 1u, 0u, 3u}));

    std::printf("cydna_test_normals: OK (%d seam pairs)\n", base.pairs);
    return 0;
}
