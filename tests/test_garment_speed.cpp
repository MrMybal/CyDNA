// CyDNA — Garments on a detailed body: the search of the closest triangle is fast, and gives the same
// result as going through all the triangles.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/CyDNA.h"

#include "support/Check.h"

#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <limits>
#include <vector>

using namespace cydna;
using cyskalyr::Vec3;

namespace {

struct Body {
    CanonicalMesh mesh;
    std::vector<SkinInfluence8> skin;
};

/// An uneven ellipsoid, with a thin sheet and flat triangles across it.
Body makeBody(cysokl::u32 stacks, cysokl::u32 slices) {
    Body body;
    CanonicalMesh& m = body.mesh;
    const auto add = [&](const Vec3& p, const Vec3& n) {
        m.positions.push_back(p);
        m.normals.push_back(safeNormalize(n));
        m.uvs.push_back({});
        m.vertexParts.push_back(CanonicalPart::Body);
        m.vertexTiles.push_back(CanonicalUvTile::Tile1002_Body);
        const cysokl::u32 v = m.vertexCount();
        SkinInfluence8 s;
        for (cysokl::u32 k = 0; k < 8u; ++k) {
            s.joints[k] = static_cast<cysokl::u16>((v * 7u + k * 13u) % 200u);
            s.weights[k] = static_cast<float>(1u + (v * 31u + k * 17u) % 97u) / 800.0f;
        }
        body.skin.push_back(s);
    };
    for (cysokl::u32 i = 0; i <= stacks; ++i) {
        const float phi = kPi * static_cast<float>(i) / static_cast<float>(stacks);
        for (cysokl::u32 j = 0; j <= slices; ++j) {
            const float theta = 2.0f * kPi * static_cast<float>(j) / static_cast<float>(slices);
            const Vec3 d{std::sin(phi) * std::cos(theta), std::sin(phi) * std::sin(theta), std::cos(phi)};
            const float bump = 1.0f + 0.05f * std::sin(9.0f * theta) * std::sin(11.0f * phi);
            add(Vec3{d.x * 14.0f * bump, d.y * 24.0f * bump, 100.0f + d.z * 60.0f * bump}, d);
        }
    }
    const cysokl::u32 ring = slices + 1u;
    for (cysokl::u32 i = 0; i < stacks; ++i) {
        for (cysokl::u32 j = 0; j < slices; ++j) {
            const cysokl::u32 a = i * ring + j, b = a + ring;
            for (cysokl::u32 v : {a, b, a + 1u, a + 1u, b, b + 1u}) m.indices.push_back(v);
        }
    }
    const cysokl::u32 sheet = m.vertexCount();
    for (float y : {-60.0f, 60.0f}) {
        for (float z : {40.0f, 160.0f}) add(Vec3{0.0f, y, z}, Vec3{1.0f, 0.0f, 0.0f});
    }
    for (cysokl::u32 v : {0u, 1u, 2u, 2u, 1u, 3u, 0u, 0u, 1u, 2u, 2u, 2u}) m.indices.push_back(sheet + v);
    CHECK(succeeded(m.validate()));
    return body;
}

struct Outcome {
    std::vector<Vec3> pushed;
    std::vector<SkinInfluence8> skin;
    double seconds = 0.0;
};

/// `batch` points at a time. One by one, there is nothing to gain from preparing the search: each point
/// goes through all the triangles.
Outcome dress(const Body& body, const std::vector<Vec3>& points, std::size_t batch) {
    Outcome out;
    out.pushed = points;
    std::vector<SkinInfluence8> part;
    const auto start = std::chrono::steady_clock::now();
    for (std::size_t at = 0; at < points.size(); at += batch) {
        const auto chunk = std::span(out.pushed).subspan(at, std::min(batch, points.size() - at));
        CHECK(succeeded(transferSkinWeightsBarycentric(body.mesh, body.mesh.positions, body.skin, chunk, part)));
        out.skin.insert(out.skin.end(), part.begin(), part.end());
        CHECK(succeeded(pushOutsideSurface(body.mesh, body.mesh.positions, body.mesh.normals, chunk)));
    }
    out.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return out;
}

bool sameBits(const Vec3& a, const Vec3& b) {
    const auto bits = [](float f) { return std::bit_cast<cysokl::u32>(f); };
    return bits(a.x) == bits(b.x) && bits(a.y) == bits(b.y) && bits(a.z) == bits(b.z);
}

void checkSame(const Outcome& a, const Outcome& b) {
    for (std::size_t i = 0; i < a.pushed.size(); ++i) {
        CHECK_MSG(sameBits(a.pushed[i], b.pushed[i]), "point %zu is pushed elsewhere", i);
        CHECK_MSG(a.skin[i].joints == b.skin[i].joints && a.skin[i].weights == b.skin[i].weights,
                  "point %zu has other skin weights", i);
    }
}

}  // namespace

int main() {
    // 1. Same results to the last bit. On a vertex or an edge, several triangles are at the same distance.
    const Body small = makeBody(24u, 32u);
    const CanonicalMesh& m = small.mesh;
    std::vector<Vec3> points;
    for (cysokl::u32 v = 0; v < m.vertexCount(); v += 3u) {
        points.push_back(m.positions[v]);
        points.push_back(m.positions[v] + m.normals[v] * 0.5f);
        points.push_back(m.positions[v] - m.normals[v] * 2.0f);
        points.push_back(m.positions[v] + m.normals[v] * 11.99f);
        points.push_back(m.positions[v] + m.normals[v] * 300.0f);
    }
    for (std::size_t t = 0; t < m.indices.size(); t += 15u) {
        const Vec3 &a = m.positions[m.indices[t]], &b = m.positions[m.indices[t + 1u]], &c = m.positions[m.indices[t + 2u]];
        points.push_back((a + b) * 0.5f);
        points.push_back((a + b + c) / 3.0f);
    }
    points.push_back(Vec3{0.0f, 0.0f, 100.0f});
    points.push_back(Vec3{1.0e6f, -1.0e6f, 1.0e6f});
    const float nan = std::numeric_limits<float>::quiet_NaN();
    points.push_back(Vec3{0.0f, nan, 100.0f});
    checkSame(dress(small, points, 1u), dress(small, points, points.size()));

    // Triangles that are out of the mesh are refused, not read.
    Body bad = small;
    bad.mesh.indices[4] = m.vertexCount();
    std::vector<SkinInfluence8> skin;
    CHECK(transferSkinWeightsBarycentric(bad.mesh, m.positions, bad.skin, points, skin) == Status::CorruptData);
    CHECK(pushOutsideSurface(bad.mesh, m.positions, m.normals, points) == Status::CorruptData);

    // 2. The case of the audit: a garment of 20 000 vertices on a body of 40 000 triangles. All the
    //    triangles for each vertex takes 9 s per step; the time is compared with a sample of that.
    const Body body = makeBody(142u, 142u);
    std::vector<Vec3> garment;
    for (cysokl::u32 v = 0; garment.size() < 20'000u; ++v) {
        const cysokl::u32 at = v % body.mesh.vertexCount();
        garment.push_back(body.mesh.positions[at] + body.mesh.normals[at] * (0.3f - 0.4f * static_cast<float>(v % 5u)));
    }
    std::vector<Vec3> sample;
    for (std::size_t i = 0; i < garment.size(); i += 200u) sample.push_back(garment[i]);
    const Outcome slow = dress(body, sample, 1u);
    const Outcome fast = dress(body, garment, garment.size());
    for (std::size_t i = 0; i < sample.size(); ++i) CHECK(sameBits(slow.pushed[i], fast.pushed[i * 200u]));
    const double slowSeconds = slow.seconds * 200.0;
    CHECK_MSG(fast.seconds * 10.0 < slowSeconds, "%.3f s for %zu vertices on %u triangles, %.3f s without search",
              fast.seconds, garment.size(), body.mesh.triangleCount(), slowSeconds);

    std::printf("cydna_test_garment_speed: OK (%zu vertices on %u triangles in %.3f s instead of %.1f s)\n",
                garment.size(), body.mesh.triangleCount(), fast.seconds, slowSeconds);
    return 0;
}
