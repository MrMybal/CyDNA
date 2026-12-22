// CyDNA — CPU morph evaluation, GPU CSR morph buffer packing, and wrinkle weights.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/deform/MorphEvaluator.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <utility>

namespace cydna {

Status resolveDocumentMorphWeights(const ArchetypePack& pack, const DnaDocument& doc,
                                   std::span<float> outWeights) noexcept {
    if (outWeights.size() != pack.morphDeltas.size()) {
        return Status::InvalidArgument;
    }
    const bool isOtherPack = doc.archetypePackId != 0u && pack.packId != 0u && doc.archetypePackId != pack.packId;
    if (isOtherPack || doc.topologyVersion != pack.baseMesh.topologyVersion) {
        return Status::TopologyMismatch;
    }
    std::fill(outWeights.begin(), outWeights.end(), 0.0f);

    cysokl::u32 bodyPcaIdx = 0u;
    cysokl::u32 facePcaIdx = 0u;
    for (std::size_t i = 0; i < pack.morphDeltas.size(); ++i) {
        const auto& m = pack.morphDeltas[i];
        switch (m.category) {
            case MorphCategory::Style:
                outWeights[i] = doc.styleWeight(m.id, 0.0f);
                break;
            case MorphCategory::BodyIdentity:
                if (bodyPcaIdx < doc.bodyIdentityPca.size()) {
                    outWeights[i] = doc.bodyIdentityPca[bodyPcaIdx];
                }
                ++bodyPcaIdx;
                break;
            case MorphCategory::FaceIdentity:
                if (facePcaIdx < doc.faceIdentityPca.size()) {
                    outWeights[i] = doc.faceIdentityPca[facePcaIdx];
                }
                ++facePcaIdx;
                break;
            case MorphCategory::AnatomicalSlider:
                outWeights[i] = doc.sliderValue(m.id, 0.0f);
                break;
            case MorphCategory::Asymmetry:
                for (const auto& a : doc.asymmetrySliders) {
                    if (a.id == m.id) {
                        outWeights[i] = a.value;
                        break;
                    }
                }
                break;
            case MorphCategory::FacsExpression:
            case MorphCategory::FacsCorrective:
                outWeights[i] = 0.0f;
                break;
        }
    }
    return Status::Ok;
}

std::vector<IgnoredSetting> findIgnoredSettings(const ArchetypePack& pack, const DnaDocument& doc) {
    std::vector<IgnoredSetting> out;
    const auto addNamed = [&](const std::vector<NamedWeight>& list, MorphCategory category) {
        for (const NamedWeight& w : list) {
            if (w.value == 0.0f || pack.findMorph(w.id, category) >= 0) continue;
            out.push_back(IgnoredSetting{category, w.id, w.name, 0u, w.value});
        }
    };
    const auto addCoefficients = [&](const std::vector<float>& list, MorphCategory category) {
        const auto known = static_cast<std::size_t>(
            std::count_if(pack.morphDeltas.begin(), pack.morphDeltas.end(),
                          [category](const SparseMorphDelta& m) { return m.category == category; }));
        for (std::size_t i = known; i < list.size(); ++i) {
            if (list[i] != 0.0f) out.push_back(IgnoredSetting{category, 0u, {}, static_cast<cysokl::u32>(i), list[i]});
        }
    };
    addNamed(doc.styleWeights, MorphCategory::Style);
    addCoefficients(doc.bodyIdentityPca, MorphCategory::BodyIdentity);
    addCoefficients(doc.faceIdentityPca, MorphCategory::FaceIdentity);
    addNamed(doc.anatomicalSliders, MorphCategory::AnatomicalSlider);
    addNamed(doc.asymmetrySliders, MorphCategory::Asymmetry);
    return out;
}

Status computeMorphNormalDeltas(ArchetypePack& pack) {
    Status st = pack.validate();
    if (failed(st)) return st;
    const CanonicalMesh& mesh = pack.baseMesh;
    const std::size_t vCount = mesh.vertexCount();
    if (mesh.seamGroups.empty()) {
        st = buildSeamGroups(pack.baseMesh);
        if (failed(st)) return st;
    }

    // Both sides of the difference come from the triangles, whatever way the normals of the pack were made.
    std::vector<cyskalyr::Vec3> rest(vCount), moved(vCount), positions(vCount);
    st = recomputeVertexNormals(mesh, mesh.positions, rest);
    if (failed(st)) return st;
    std::vector<cysokl::u8> listed(vCount);
    constexpr float kVisible = 5.0e-4f;  // 0.03 degree
    for (SparseMorphDelta& m : pack.morphDeltas) {
        if (!m.normalDeltas.empty() || m.vertices.empty()) continue;
        positions = mesh.positions;
        for (std::size_t k = 0; k < m.vertices.size(); ++k) positions[m.vertices[k]] += m.positionDeltas[k];
        st = recomputeVertexNormals(mesh, positions, moved);
        if (failed(st)) return st;

        std::fill(listed.begin(), listed.end(), cysokl::u8{0});
        std::vector<cyskalyr::Vec3> deltas;
        deltas.reserve(m.vertices.size());
        for (cysokl::u32 v : m.vertices) {
            // A vertex listed twice moves twice, but turns once.
            deltas.push_back(listed[v] == 0u ? moved[v] - rest[v] : cyskalyr::Vec3::zero());
            listed[v] = 1u;
        }
        for (cysokl::u32 v = 0; v < vCount; ++v) {
            const cyskalyr::Vec3 d = moved[v] - rest[v];
            if (listed[v] != 0u || cyskalyr::dot(d, d) <= kVisible * kVisible) continue;
            m.vertices.push_back(v);
            m.positionDeltas.push_back(cyskalyr::Vec3::zero());
            deltas.push_back(d);
        }
        m.normalDeltas = std::move(deltas);
    }
    return Status::Ok;
}

Status evaluateMorphsCpu(const ArchetypePack& pack, std::span<const float> weights,
                         std::span<cyskalyr::Vec3> outPositions, std::span<cyskalyr::Vec3> outNormals,
                         float minWeight) noexcept {
    const cysokl::u32 vCount = pack.baseMesh.vertexCount();
    if (weights.size() != pack.morphDeltas.size() || outPositions.size() != vCount) {
        return Status::InvalidArgument;
    }
    const bool evalNormals = !outNormals.empty();
    if (evalNormals && outNormals.size() != vCount) {
        return Status::InvalidArgument;
    }

    std::copy(pack.baseMesh.positions.begin(), pack.baseMesh.positions.end(), outPositions.begin());
    if (evalNormals) {
        std::copy(pack.baseMesh.normals.begin(), pack.baseMesh.normals.end(), outNormals.begin());
    }

    for (std::size_t mIdx = 0; mIdx < pack.morphDeltas.size(); ++mIdx) {
        const float w = weights[mIdx];
        if (std::abs(w) < minWeight) {
            continue;
        }
        const auto& m = pack.morphDeltas[mIdx];
        const bool hasNormalDeltas = evalNormals && !m.normalDeltas.empty();
        for (std::size_t k = 0; k < m.vertices.size(); ++k) {
            const cysokl::u32 v = m.vertices[k];
            outPositions[v] += m.positionDeltas[k] * w;
            if (hasNormalDeltas) {
                outNormals[v] += m.normalDeltas[k] * w;
            }
        }
    }

    if (evalNormals) {
        for (auto& n : outNormals) {
            n = safeNormalize(n);
        }
    }
    return Status::Ok;
}

Status buildGpuMorphBuffer(const ArchetypePack& pack, GpuMorphBuffer& outBuffer) {
    const Status st = pack.validate();
    if (failed(st)) return st;

    const cysokl::u32 vCount = pack.baseMesh.vertexCount();
    const cysokl::u32 mCount = static_cast<cysokl::u32>(pack.morphDeltas.size());

    std::vector<cysokl::u32> counts(vCount, 0u);
    cysokl::u64 totalEntries = 0u;
    for (const auto& m : pack.morphDeltas) {
        for (cysokl::u32 v : m.vertices) {
            ++counts[v];
            ++totalEntries;
        }
    }

    outBuffer.vertexCount = vCount;
    outBuffer.morphCount = mCount;
    outBuffer.morphsWithoutNormals = static_cast<cysokl::u32>(
        std::count_if(pack.morphDeltas.begin(), pack.morphDeltas.end(),
                      [](const SparseMorphDelta& m) { return !m.vertices.empty() && m.normalDeltas.empty(); }));
    outBuffer.vertexRanges.resize(vCount);
    outBuffer.entries.resize(static_cast<std::size_t>(totalEntries));

    cysokl::u32 cursor = 0u;
    for (cysokl::u32 v = 0; v < vCount; ++v) {
        outBuffer.vertexRanges[v] = gpu::GpuDnaVertexRange{cursor, counts[v], 0u, 0u};
        cursor += counts[v];
    }

    std::vector<cysokl::u32> writeHeads(vCount, 0u);
    for (cysokl::u32 v = 0; v < vCount; ++v) {
        writeHeads[v] = outBuffer.vertexRanges[v].entryOffset;
    }

    for (cysokl::u32 mIdx = 0; mIdx < mCount; ++mIdx) {
        const auto& m = pack.morphDeltas[mIdx];
        const bool hasNormals = !m.normalDeltas.empty();
        const float targetBits = std::bit_cast<float>(mIdx);
        for (std::size_t k = 0; k < m.vertices.size(); ++k) {
            const cysokl::u32 v = m.vertices[k];
            const cyskalyr::Vec3& dp = m.positionDeltas[k];
            const cyskalyr::Vec3 dn = hasNormals ? m.normalDeltas[k] : cyskalyr::Vec3::zero();
            outBuffer.entries[writeHeads[v]++] =
                gpu::GpuDnaMorphEntry{gpu::GpuFloat4{dp.x, dp.y, dp.z, targetBits}, gpu::GpuFloat4{dn.x, dn.y, dn.z, 0.0f}};
        }
    }
    return Status::Ok;
}

Status evaluateGpuMorphBufferRef(const CanonicalMesh& baseMesh, const GpuMorphBuffer& gpuBuffer,
                                 std::span<const float> weights, std::span<cyskalyr::Vec3> outPositions,
                                 std::span<cyskalyr::Vec3> outNormals) noexcept {
    if (gpuBuffer.vertexCount != baseMesh.vertexCount() || outPositions.size() != gpuBuffer.vertexCount ||
        weights.size() < gpuBuffer.morphCount) {
        return Status::InvalidArgument;
    }
    const bool evalNormals = !outNormals.empty();
    if (evalNormals && outNormals.size() != gpuBuffer.vertexCount) {
        return Status::InvalidArgument;
    }

    for (cysokl::u32 v = 0; v < gpuBuffer.vertexCount; ++v) {
        cyskalyr::Vec3 p = baseMesh.positions[v];
        cyskalyr::Vec3 n = baseMesh.normals[v];
        const auto range = gpuBuffer.vertexRanges[v];
        for (cysokl::u32 i = 0; i < range.entryCount; ++i) {
            const auto& e = gpuBuffer.entries[range.entryOffset + i];
            const cysokl::u32 target = std::bit_cast<cysokl::u32>(e.deltaPosAndTarget.w);
            const float w = weights[target];
            p.x += e.deltaPosAndTarget.x * w;
            p.y += e.deltaPosAndTarget.y * w;
            p.z += e.deltaPosAndTarget.z * w;
            if (evalNormals) {
                n.x += e.deltaNormal.x * w;
                n.y += e.deltaNormal.y * w;
                n.z += e.deltaNormal.z * w;
            }
        }
        outPositions[v] = p;
        if (evalNormals) {
            outNormals[v] = safeNormalize(n);
        }
    }
    return Status::Ok;
}

gpu::GpuDnaWrinkleWeights evaluateWrinkleWeights(const ArchetypePack& pack,
                                                 std::span<const float> facsChannelWeights) noexcept {
    float r[8] = {0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f};
    for (const auto& wm : pack.wrinkleMappings) {
        if (wm.facsChannel < facsChannelWeights.size() && wm.wrinkleRegion < 8u) {
            r[wm.wrinkleRegion] += facsChannelWeights[wm.facsChannel] * wm.weight;
        }
    }
    for (float& v : r) {
        v = std::clamp(v, 0.0f, 1.0f);
    }
    gpu::GpuDnaWrinkleWeights out{};
    out.regions0123 = gpu::GpuFloat4{r[0], r[1], r[2], r[3]};
    out.regions4567 = gpu::GpuFloat4{r[4], r[5], r[6], r[7]};
    return out;
}

}  // namespace cydna
