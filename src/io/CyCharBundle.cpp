// CyDNA — Self-contained glTF 2.0 (.glb) and .cychar production bundle exporter.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/io/CyCharBundle.h"

#include "FileIo.h"

#include "cydna/core/Version.h"
#include "cydna/deform/CharacterEvaluator.h"
#include "cydna/io/DnaCodec.h"
#include "cydna/model/SkinWeights.h"

#include <algorithm>
#include <array>
#include <charconv>
#include <cmath>
#include <cstring>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <utility>

namespace cydna {

namespace {

std::string jsonEscape(std::string_view s) {
    std::string out;
    out.reserve(s.size() + 4u);
    for (char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20u) {
                    constexpr char kHex[] = "0123456789abcdef";
                    out += "\\u00";
                    out += kHex[c >> 4];
                    out += kHex[c & 15];
                } else {
                    out.push_back(c);
                }
                break;
        }
    }
    return out;
}

/// A stream takes the language of the program, which writes 0,35 and 54 321 in French: not JSON.
std::ostringstream jsonStream() {
    std::ostringstream os;
    os.imbue(std::locale::classic());
    return os;
}

/// The value itself, not rounded: readers compare the bounds of an accessor with its values.
std::string jsonExact(const cyskalyr::Vec3& v) {
    std::string out = "[";
    for (const float c : {v.x, v.y, v.z}) {
        std::array<char, 32> text;
        const auto end = std::to_chars(text.data(), text.data() + text.size(), static_cast<double>(c)).ptr;
        if (out.size() > 1u) out += ',';
        out.append(text.data(), end);
    }
    return out += ']';
}

/// Converts Cyngine (+X fwd, +Y right, +Z up, LH, cm) to glTF 2.0 (+Z fwd, -X right, +Y up, RH, m).
cyskalyr::Vec3 toGltfPos(const cyskalyr::Vec3& p) noexcept {
    return cyskalyr::Vec3{-p.y * 0.01f, p.z * 0.01f, p.x * 0.01f};
}

cyskalyr::Vec3 toGltfDir(const cyskalyr::Vec3& d) noexcept {
    return safeNormalize(cyskalyr::Vec3{-d.y, d.z, d.x}, cyskalyr::Vec3{0.0f, 1.0f, 0.0f});
}

cyskalyr::Vec3 toGltfDelta(const cyskalyr::Vec3& d) noexcept {
    return cyskalyr::Vec3{-d.y * 0.01f, d.z * 0.01f, d.x * 0.01f};
}

/// The change of axes is a reflection: the axis of a rotation is converted like a direction, and its
/// angle changes sign.
cyskalyr::Quat toGltfRotation(const cyskalyr::Quat& q) noexcept {
    return cyskalyr::Quat{q.y, -q.z, -q.x, q.w};
}

/// The same transform between glTF frames, as a column-major MAT4.
std::array<float, 16> toGltfMatrix(const cyskalyr::Mat3x4& m) noexcept {
    const cyskalyr::Vec4 rows[3] = {m.r1 * -1.0f, m.r2, m.r0};
    std::array<float, 16> out{};
    for (std::size_t r = 0; r < 3u; ++r) {
        out[0u + r] = -rows[r].y;
        out[4u + r] = rows[r].z;
        out[8u + r] = rows[r].x;
        out[12u + r] = rows[r].w * 0.01f;
    }
    out[15] = 1.0f;
    return out;
}

void appendBytes(std::vector<cysokl::u8>& buf, const void* data, std::size_t size) {
    const auto* p = static_cast<const cysokl::u8*>(data);
    buf.insert(buf.end(), p, p + size);
}

void align4(std::vector<cysokl::u8>& buf, cysokl::u8 pad = 0u) {
    while ((buf.size() & 3u) != 0u) buf.push_back(pad);
}

void writeU32Le(std::vector<cysokl::u8>& buf, cysokl::u32 v) {
    cysokl::u8 b[4] = {static_cast<cysokl::u8>(v & 0xFFu), static_cast<cysokl::u8>((v >> 8) & 0xFFu),
                       static_cast<cysokl::u8>((v >> 16) & 0xFFu), static_cast<cysokl::u8>((v >> 24) & 0xFFu)};
    appendBytes(buf, b, 4);
}

struct GlbBufferView {
    std::size_t offset = 0u;
    std::size_t length = 0u;
    cysokl::u32 target = 0u;  // 0 = none, 34962 = ARRAY_BUFFER, 34963 = ELEMENT_ARRAY_BUFFER
};

struct GlbAccessor {
    cysokl::u32 bufferView = 0u;
    cysokl::u32 componentType = 5126u;  // FLOAT
    cysokl::u32 count = 0u;
    std::string type;  // "SCALAR", "VEC2", "VEC3", "VEC4", "MAT4"
    bool hasMinMax = false;
    cyskalyr::Vec3 minVal{};
    cyskalyr::Vec3 maxVal{};
};

}  // namespace

std::string formatShaderixelDnaJson(const DnaDocument& doc, bool calibrationUv) {
    std::ostringstream os = jsonStream();
    os << std::fixed << std::setprecision(5);
    const bool isStylized = (doc.skin.styleMode == RenderStyleMode::StylizedCinema ||
                             doc.skin.styleMode == RenderStyleMode::StylizedFortnite || doc.skin.stylizeBlend >= 0.5f);
    os << "{\n";
    os << "  \"calibration_uv\": " << (calibrationUv ? "true" : "false") << ",\n";
    os << "  \"seed\": " << (doc.seed % 65536ull) << ",\n";
    os << "  \"stylized\": " << (isStylized ? "true" : "false") << ",\n";
    os << "  \"skin\": {\n";
    os << "    \"styleMode\": " << static_cast<unsigned>(doc.skin.styleMode) << ",\n";
    os << "    \"stylizeBlend\": " << doc.skin.stylizeBlend << ",\n";
    os << "    \"melanin\": " << doc.skin.melanin << ",\n";
    os << "    \"hemoglobin\": " << doc.skin.hemoglobin << ",\n";
    os << "    \"age\": " << doc.skin.age << ",\n";
    os << "    \"freckles\": " << doc.skin.freckles << ",\n";
    os << "    \"poreScale\": " << doc.skin.poreScale << ",\n";
    os << "    \"poreDepth\": " << doc.skin.poreDepth << ",\n";
    os << "    \"oilinessTZone\": " << doc.skin.oilinessTZone << ",\n";
    os << "    \"subsurfaceWeight\": " << doc.skin.subsurfaceWeight << ",\n";
    os << "    \"baseTone\": [" << doc.skin.baseTone.x << ", " << doc.skin.baseTone.y << ", " << doc.skin.baseTone.z << "],\n";
    os << "    \"warmSssTint\": [" << doc.skin.warmSssTint.x << ", " << doc.skin.warmSssTint.y << ", " << doc.skin.warmSssTint.z << "],\n";
    os << "    \"aoTint\": [" << doc.skin.aoTint.x << ", " << doc.skin.aoTint.y << ", " << doc.skin.aoTint.z << "],\n";
    os << "    \"brushVariation\": " << doc.skin.brushVariation << ",\n";
    os << "    \"cheekBlush\": " << doc.skin.cheekBlush << ",\n";
    os << "    \"specularSoftness\": " << doc.skin.specularSoftness << "\n";
    os << "  },\n";
    os << "  \"eyes\": {\n";
    os << "    \"irisPrimary\": [" << doc.eyes.irisPrimary.x << ", " << doc.eyes.irisPrimary.y << ", " << doc.eyes.irisPrimary.z << "],\n";
    os << "    \"irisSecondary\": [" << doc.eyes.irisSecondary.x << ", " << doc.eyes.irisSecondary.y << ", " << doc.eyes.irisSecondary.z << "],\n";
    os << "    \"limbalRing\": " << doc.eyes.limbalRing << ",\n";
    os << "    \"pupilScale\": " << doc.eyes.pupilScale << ",\n";
    os << "    \"corneaIor\": " << doc.eyes.corneaIor << ",\n";
    os << "    \"scleraVeins\": " << doc.eyes.scleraVeins << "\n";
    os << "  }\n";
    os << "}\n";
    return os.str();
}

Status exportCharacterGlb(const ArchetypePack& pack, const DnaDocument& doc, const EvaluatedRig& rig,
                          std::span<const cyskalyr::Vec3> morphedPositions,
                          std::span<const cyskalyr::Vec3> morphedNormals, const std::filesystem::path& outGlbPath,
                          const CyCharExportOptions& options) {
    const cysokl::u32 vCount = pack.baseMesh.vertexCount();
    if (vCount == 0u || morphedPositions.size() != vCount || morphedNormals.size() != vCount) {
        return Status::InvalidArgument;
    }
    const Status stPack = pack.validate();
    if (failed(stPack)) return stPack;

    std::vector<cysokl::u8> bin;
    std::vector<GlbBufferView> views;
    std::vector<GlbAccessor> accessors;

    const auto addView = [&](const void* data, std::size_t size, cysokl::u32 target) -> cysokl::u32 {
        align4(bin, 0u);
        const std::size_t offset = bin.size();
        appendBytes(bin, data, size);
        views.push_back(GlbBufferView{offset, size, target});
        return static_cast<cysokl::u32>(views.size() - 1u);
    };

    // 1. Vertex attributes: POSITION, NORMAL, TEXCOORD_0
    std::vector<cyskalyr::Vec3> gPos(vCount), gNrm(vCount);
    cyskalyr::Vec3 posMin{std::numeric_limits<float>::infinity(), std::numeric_limits<float>::infinity(),
                          std::numeric_limits<float>::infinity()};
    cyskalyr::Vec3 posMax{-std::numeric_limits<float>::infinity(), -std::numeric_limits<float>::infinity(),
                          -std::numeric_limits<float>::infinity()};
    for (cysokl::u32 v = 0; v < vCount; ++v) {
        gPos[v] = toGltfPos(morphedPositions[v]);
        gNrm[v] = toGltfDir(morphedNormals[v]);
        posMin.x = std::min(posMin.x, gPos[v].x);
        posMin.y = std::min(posMin.y, gPos[v].y);
        posMin.z = std::min(posMin.z, gPos[v].z);
        posMax.x = std::max(posMax.x, gPos[v].x);
        posMax.y = std::max(posMax.y, gPos[v].y);
        posMax.z = std::max(posMax.z, gPos[v].z);
    }

    const cysokl::u32 bvPos = addView(gPos.data(), gPos.size() * sizeof(cyskalyr::Vec3), 34962u);
    const cysokl::u32 accPos = static_cast<cysokl::u32>(accessors.size());
    accessors.push_back(GlbAccessor{bvPos, 5126u, vCount, "VEC3", true, posMin, posMax});

    const cysokl::u32 bvNrm = addView(gNrm.data(), gNrm.size() * sizeof(cyskalyr::Vec3), 34962u);
    const cysokl::u32 accNrm = static_cast<cysokl::u32>(accessors.size());
    accessors.push_back(GlbAccessor{bvNrm, 5126u, vCount, "VEC3", false, {}, {}});

    const cysokl::u32 bvUv =
        addView(pack.baseMesh.uvs.data(), pack.baseMesh.uvs.size() * sizeof(cyskalyr::Vec2), 34962u);
    const cysokl::u32 accUv = static_cast<cysokl::u32>(accessors.size());
    accessors.push_back(GlbAccessor{bvUv, 5126u, vCount, "VEC2", false, {}, {}});

    // 2. Skinning attributes (JOINTS_0 / WEIGHTS_0 and optional JOINTS_1 / WEIGHTS_1)
    const bool hasSkin = !pack.joints.empty() && pack.skinWeights.size() == vCount &&
                         rig.localBindPose.size() == pack.joints.size() &&
                         rig.inverseBindMatrices.size() == pack.joints.size();
    cysokl::u32 accJ0 = 0, accW0 = 0, accJ1 = 0, accW1 = 0, accIbm = 0;
    bool hasSkin1 = false;
    if (hasSkin) {
        std::vector<std::array<cysokl::u16, 4>> j0(vCount), j1(vCount);
        std::vector<std::array<float, 4>> w0(vCount), w1(vCount);
        for (cysokl::u32 v = 0; v < vCount; ++v) {
            // Strongest first: a reader that knows JOINTS_0 only still gets the 4 that matter.
            const SkinInfluence8 sw =
                strongestInfluences(pack.skinWeights[v], options.exportEightSkinInfluences ? 8u : 4u);
            for (std::size_t k = 0; k < 4u; ++k) {
                j0[v][k] = sw.joints[k];
                w0[v][k] = sw.weights[k];
                j1[v][k] = sw.joints[k + 4u];
                w1[v][k] = sw.weights[k + 4u];
            }
            hasSkin1 = hasSkin1 || sw.weights[4] > 0.0f;
        }

        const cysokl::u32 bvJ0 = addView(j0.data(), j0.size() * 8u, 34962u);
        accJ0 = static_cast<cysokl::u32>(accessors.size());
        accessors.push_back(GlbAccessor{bvJ0, 5123u, vCount, "VEC4", false, {}, {}});  // UNSIGNED_SHORT

        const cysokl::u32 bvW0 = addView(w0.data(), w0.size() * 16u, 34962u);
        accW0 = static_cast<cysokl::u32>(accessors.size());
        accessors.push_back(GlbAccessor{bvW0, 5126u, vCount, "VEC4", false, {}, {}});

        if (hasSkin1) {
            const cysokl::u32 bvJ1 = addView(j1.data(), j1.size() * 8u, 34962u);
            accJ1 = static_cast<cysokl::u32>(accessors.size());
            accessors.push_back(GlbAccessor{bvJ1, 5123u, vCount, "VEC4", false, {}, {}});

            const cysokl::u32 bvW1 = addView(w1.data(), w1.size() * 16u, 34962u);
            accW1 = static_cast<cysokl::u32>(accessors.size());
            accessors.push_back(GlbAccessor{bvW1, 5126u, vCount, "VEC4", false, {}, {}});
        }

        // Inverse bind matrices
        std::vector<std::array<float, 16>> ibms(pack.joints.size());
        for (std::size_t j = 0; j < pack.joints.size(); ++j) {
            ibms[j] = toGltfMatrix(rig.inverseBindMatrices[j]);
        }
        const cysokl::u32 bvIbm = addView(ibms.data(), ibms.size() * 64u, 0u);
        accIbm = static_cast<cysokl::u32>(accessors.size());
        accessors.push_back(GlbAccessor{bvIbm, 5126u, static_cast<cysokl::u32>(pack.joints.size()), "MAT4", false, {}, {}});
    }

    // 3. FACS Morph Targets (POSITION deltas in glTF space, and NORMAL deltas when the pack has them).
    //    Readers expect the same attributes in every target: all of them get NORMAL, or none.
    const auto isTarget = [](const SparseMorphDelta& m) {
        return m.category == MorphCategory::FacsExpression || m.category == MorphCategory::FacsCorrective;
    };
    const bool hasTargetNormals = std::any_of(pack.morphDeltas.begin(), pack.morphDeltas.end(), [&](const SparseMorphDelta& m) {
        return isTarget(m) && !m.normalDeltas.empty();
    });
    std::vector<cysokl::u32> morphPosAccessors, morphNrmAccessors;
    std::vector<std::string> morphNames;
    if (options.includeFacsMorphTargets) {
        for (const auto& m : pack.morphDeltas) {
            if (!isTarget(m)) continue;
            std::vector<cyskalyr::Vec3> dense(vCount, cyskalyr::Vec3::zero());
            cyskalyr::Vec3 dMin{0, 0, 0}, dMax{0, 0, 0};
            for (std::size_t k = 0; k < m.vertices.size(); ++k) {
                const cyskalyr::Vec3 dg = toGltfDelta(m.positionDeltas[k]);
                dense[m.vertices[k]] = dg;
                dMin.x = std::min(dMin.x, dg.x);
                dMin.y = std::min(dMin.y, dg.y);
                dMin.z = std::min(dMin.z, dg.z);
                dMax.x = std::max(dMax.x, dg.x);
                dMax.y = std::max(dMax.y, dg.y);
                dMax.z = std::max(dMax.z, dg.z);
            }
            const cysokl::u32 bvM = addView(dense.data(), dense.size() * sizeof(cyskalyr::Vec3), 34962u);
            morphPosAccessors.push_back(static_cast<cysokl::u32>(accessors.size()));
            accessors.push_back(GlbAccessor{bvM, 5126u, vCount, "VEC3", true, dMin, dMax});
            morphNames.push_back(m.name);
            if (!hasTargetNormals) continue;
            std::fill(dense.begin(), dense.end(), cyskalyr::Vec3::zero());
            for (std::size_t k = 0; k < m.normalDeltas.size(); ++k) {
                const cyskalyr::Vec3& d = m.normalDeltas[k];
                dense[m.vertices[k]] += cyskalyr::Vec3{-d.y, d.z, d.x};
            }
            const cysokl::u32 bvN = addView(dense.data(), dense.size() * sizeof(cyskalyr::Vec3), 34962u);
            morphNrmAccessors.push_back(static_cast<cysokl::u32>(accessors.size()));
            accessors.push_back(GlbAccessor{bvN, 5126u, vCount, "VEC3", false, {}, {}});
        }
    }

    // 4. Split indices by the 4 canonical UV tiles (reversing winding for LH -> RH)
    std::array<std::vector<cysokl::u32>, 4> tileIndices;
    for (std::size_t i = 0; i < pack.baseMesh.indices.size(); i += 3u) {
        const cysokl::u32 i0 = pack.baseMesh.indices[i + 0u];
        const cysokl::u32 i1 = pack.baseMesh.indices[i + 1u];
        const cysokl::u32 i2 = pack.baseMesh.indices[i + 2u];
        const cysokl::u32 tile = std::min<cysokl::u32>(static_cast<cysokl::u32>(pack.baseMesh.vertexTiles[i0]), 3u);
        tileIndices[tile].push_back(i0);
        tileIndices[tile].push_back(i2);
        tileIndices[tile].push_back(i1);
    }

    struct PrimDesc {
        cysokl::u32 indexAccessor = 0u;
        cysokl::u32 material = 0u;
    };
    std::vector<PrimDesc> prims;
    for (cysokl::u32 t = 0; t < 4u; ++t) {
        if (tileIndices[t].empty()) continue;
        const cysokl::u32 bvIdx = addView(tileIndices[t].data(), tileIndices[t].size() * sizeof(cysokl::u32), 34963u);
        const cysokl::u32 accIdx = static_cast<cysokl::u32>(accessors.size());
        accessors.push_back(GlbAccessor{bvIdx, 5125u, static_cast<cysokl::u32>(tileIndices[t].size()), "SCALAR", false, {}, {}});
        prims.push_back(PrimDesc{accIdx, t});
    }
    align4(bin, 0u);

    // 5. Build glTF 2.0 JSON chunk
    std::ostringstream js = jsonStream();
    js << std::fixed << std::setprecision(6);
    js << "{\"asset\":{\"version\":\"2.0\",\"generator\":\"CyDNA " CYDNA_VERSION_STRING "\"},";
    js << "\"scene\":0,\"scenes\":[{\"name\":\"" << jsonEscape(doc.characterName.empty() ? "CyChar" : doc.characterName)
       << "\",\"nodes\":[0";
    if (hasSkin) {
        // Add root joint nodes (those with parent < 0)
        for (std::size_t j = 0; j < pack.joints.size(); ++j) {
            if (pack.joints[j].parent < 0) js << "," << (1u + j);
        }
    }
    js << "]}],";

    // Materials (4 canonical tiles)
    const char* matNames[4] = {"M_1001_Head", "M_1002_Body", "M_1003_Eyes", "M_1004_Mouth"};
    js << "\"materials\":[";
    for (int m = 0; m < 4; ++m) {
        if (m > 0) js << ",";
        js << "{\"name\":\"" << matNames[m] << "\",\"pbrMetallicRoughness\":{\"baseColorFactor\":["
           << doc.skin.baseTone.x << "," << doc.skin.baseTone.y << "," << doc.skin.baseTone.z
           << ",1.0],\"metallicFactor\":0.0,\"roughnessFactor\":0.55}}";
    }
    js << "],";

    // Nodes: node 0 = mesh, nodes 1..J = skeleton joints
    js << "\"nodes\":[{\"name\":\"CharacterMesh\",\"mesh\":0";
    if (hasSkin) js << ",\"skin\":0";
    js << "}";
    if (hasSkin) {
        std::vector<std::vector<cysokl::u32>> children(pack.joints.size());
        for (std::size_t j = 0; j < pack.joints.size(); ++j) {
            if (pack.joints[j].parent >= 0) {
                children[static_cast<std::size_t>(pack.joints[j].parent)].push_back(static_cast<cysokl::u32>(1u + j));
            }
        }
        for (std::size_t j = 0; j < pack.joints.size(); ++j) {
            const cyskalyr::Vec3 localT = toGltfPos(rig.localBindPose[j].translation);
            const cyskalyr::Quat localR = toGltfRotation(rig.localBindPose[j].rotation);
            js << ",{\"name\":\"" << jsonEscape(pack.joints[j].name) << "\",\"translation\":[" << localT.x << ","
               << localT.y << "," << localT.z << "],\"rotation\":[" << localR.x << "," << localR.y << "," << localR.z
               << "," << localR.w << "]";
            if (!children[j].empty()) {
                js << ",\"children\":[";
                for (std::size_t c = 0; c < children[j].size(); ++c) {
                    if (c > 0) js << ",";
                    js << children[j][c];
                }
                js << "]";
            }
            js << "}";
        }
    }
    js << "],";

    if (hasSkin) {
        js << "\"skins\":[{\"name\":\"CyDNA_Skeleton\",\"inverseBindMatrices\":" << accIbm << ",\"joints\":[";
        for (std::size_t j = 0; j < pack.joints.size(); ++j) {
            if (j > 0) js << ",";
            js << (1u + j);
        }
        js << "]}],";
    }

    // Mesh
    js << "\"meshes\":[{\"name\":\"CanonicalCharacter\",\"primitives\":[";
    for (std::size_t p = 0; p < prims.size(); ++p) {
        if (p > 0) js << ",";
        js << "{\"attributes\":{\"POSITION\":" << accPos << ",\"NORMAL\":" << accNrm << ",\"TEXCOORD_0\":" << accUv;
        if (hasSkin) {
            js << ",\"JOINTS_0\":" << accJ0 << ",\"WEIGHTS_0\":" << accW0;
            if (hasSkin1) js << ",\"JOINTS_1\":" << accJ1 << ",\"WEIGHTS_1\":" << accW1;
        }
        js << "},\"indices\":" << prims[p].indexAccessor << ",\"material\":" << prims[p].material;
        if (!morphPosAccessors.empty()) {
            js << ",\"targets\":[";
            for (std::size_t m = 0; m < morphPosAccessors.size(); ++m) {
                if (m > 0) js << ",";
                js << "{\"POSITION\":" << morphPosAccessors[m];
                if (hasTargetNormals) js << ",\"NORMAL\":" << morphNrmAccessors[m];
                js << "}";
            }
            js << "]";
        }
        js << "}";
    }
    js << "]";
    if (!morphNames.empty()) {
        js << ",\"weights\":[";
        for (std::size_t m = 0; m < morphNames.size(); ++m) {
            if (m > 0) js << ",";
            js << "0.0";
        }
        js << "],\"extras\":{\"targetNames\":[";
        for (std::size_t m = 0; m < morphNames.size(); ++m) {
            if (m > 0) js << ",";
            js << "\"" << jsonEscape(morphNames[m]) << "\"";
        }
        js << "]}";
    }
    js << "}],";

    // Buffers, BufferViews, Accessors
    js << "\"buffers\":[{\"byteLength\":" << bin.size() << "}],";
    js << "\"bufferViews\":[";
    for (std::size_t i = 0; i < views.size(); ++i) {
        if (i > 0) js << ",";
        js << "{\"buffer\":0,\"byteOffset\":" << views[i].offset << ",\"byteLength\":" << views[i].length;
        if (views[i].target != 0u) js << ",\"target\":" << views[i].target;
        js << "}";
    }
    js << "],\"accessors\":[";
    for (std::size_t i = 0; i < accessors.size(); ++i) {
        if (i > 0) js << ",";
        const auto& a = accessors[i];
        js << "{\"bufferView\":" << a.bufferView << ",\"componentType\":" << a.componentType << ",\"count\":" << a.count
           << ",\"type\":\"" << a.type << "\"";
        if (a.hasMinMax) {
            js << ",\"min\":" << jsonExact(a.minVal) << ",\"max\":" << jsonExact(a.maxVal);
        }
        js << "}";
    }
    js << "]}";

    std::string jsonStr = js.str();
    while ((jsonStr.size() & 3u) != 0u) jsonStr.push_back(' ');

    // 6. Assemble GLB v2 binary container
    std::vector<cysokl::u8> glb;
    const cysokl::u32 totalLen =
        12u + 8u + static_cast<cysokl::u32>(jsonStr.size()) + 8u + static_cast<cysokl::u32>(bin.size());
    glb.reserve(totalLen);
    writeU32Le(glb, 0x46546C67u);  // "glTF"
    writeU32Le(glb, 2u);           // version 2
    writeU32Le(glb, totalLen);
    writeU32Le(glb, static_cast<cysokl::u32>(jsonStr.size()));
    writeU32Le(glb, 0x4E4F534Au);  // "JSON"
    appendBytes(glb, jsonStr.data(), jsonStr.size());
    writeU32Le(glb, static_cast<cysokl::u32>(bin.size()));
    writeU32Le(glb, 0x004E4942u);  // "BIN\0"
    appendBytes(glb, bin.data(), bin.size());

    return saveFile(outGlbPath, glb);
}

Status exportCyCharBundle(const ArchetypePack& pack, const DnaDocument& doc, const std::filesystem::path& outDir,
                          const CyCharExportOptions& options, CyCharExportResult& outResult) {
    const Status stPack = pack.validate();
    if (failed(stPack)) return stPack;
    const Status stDoc = doc.validate();
    if (failed(stDoc)) return stDoc;

    std::error_code ec;
    std::filesystem::create_directories(outDir, ec);
    if (ec) return Status::IoError;

    // 1. Evaluate the character, pinned measurements included
    const cysokl::u32 vCount = pack.baseMesh.vertexCount();
    EvaluatedCharacter character;
    Status st = evaluateCharacter(pack, doc, character, options.measurements);
    if (failed(st)) return st;

    // 2. Write character.cydna, character.glb, shaderixel_dna.json, manifest.cychar.json
    const std::filesystem::path dnaPath = outDir / "character.cydna";
    const std::filesystem::path glbPath = outDir / "character.glb";
    const std::filesystem::path sxPath = outDir / "shaderixel_dna.json";
    const std::filesystem::path manifestPath = outDir / "manifest.cychar.json";

    st = saveDnaFile(dnaPath, doc);
    if (failed(st)) return st;

    st = exportCharacterGlb(pack, doc, character.rig, character.positions, character.normals, glbPath, options);
    if (failed(st)) return st;

    const bool isCalibration = (pack.baseMesh.topologyName == "cydna_calibration_humanoid_v1");
    st = saveFile(sxPath, formatShaderixelDnaJson(doc, isCalibration));
    if (failed(st)) return st;

    cysokl::u32 facsCount = 0u;
    for (const auto& m : pack.morphDeltas) {
        if (m.category == MorphCategory::FacsExpression || m.category == MorphCategory::FacsCorrective) ++facsCount;
    }

    {
        const bool stylized = (doc.skin.styleMode == RenderStyleMode::StylizedCinema ||
                               doc.skin.styleMode == RenderStyleMode::StylizedFortnite || doc.skin.stylizeBlend >= 0.5f);
        std::ostringstream m = jsonStream();
        m << "{\n";
        m << "  \"format\": \"cychar\",\n";
        m << "  \"version\": 1,\n";
        m << "  \"characterName\": \"" << jsonEscape(doc.characterName.empty() ? "CyChar" : doc.characterName) << "\",\n";
        m << "  \"topologyName\": \"" << jsonEscape(pack.baseMesh.topologyName) << "\",\n";
        m << "  \"topologyVersion\": " << pack.baseMesh.topologyVersion << ",\n";
        m << "  \"rigProfile\": " << static_cast<unsigned>(doc.rigProfile) << ",\n";
        m << "  \"materialProfile\": \"" << (stylized ? "skin_stylized" : "skin_sss_wrinkles") << "\",\n";
        m << "  \"files\": {\n";
        m << "    \"dna\": \"character.cydna\",\n";
        m << "    \"glb\": \"character.glb\",\n";
        m << "    \"shaderixelDna\": \"shaderixel_dna.json\",\n";
        m << "    \"groomAlembic\": \"" << jsonEscape(options.groomAlembicPath) << "\",\n";
        m << "    \"texturePackDir\": \"" << jsonEscape(options.texturePackDir) << "\"\n";
        m << "  },\n";
        m << "  \"unreal\": {\n";
        m << "    \"targetFolder\": \"" << jsonEscape(options.unrealTargetFolder) << "\",\n";
        m << "    \"wrinkleRegions\": [\"Wrinkle_Forehead\",\"Wrinkle_Glabella\",\"Wrinkle_CrowFeet_L\",\"Wrinkle_CrowFeet_R\",\"Wrinkle_Nasolabial_L\",\"Wrinkle_Nasolabial_R\",\"Wrinkle_Neck\",\"Wrinkle_Lips\"]\n";
        m << "  },\n";
        m << "  \"stats\": {\n";
        m << "    \"vertices\": " << vCount << ",\n";
        m << "    \"joints\": " << pack.joints.size() << ",\n";
        m << "    \"facsMorphTargets\": " << (options.includeFacsMorphTargets ? facsCount : 0u) << "\n";
        m << "  }\n";
        m << "}\n";
        st = saveFile(manifestPath, m.str());
        if (failed(st)) return st;
    }

    outResult.dnaPath = dnaPath;
    outResult.glbPath = glbPath;
    outResult.shaderixelJsonPath = sxPath;
    outResult.manifestPath = manifestPath;
    outResult.exportedVertexCount = vCount;
    outResult.exportedMorphTargetCount = options.includeFacsMorphTargets ? facsCount : 0u;
    outResult.exportedJointCount = static_cast<cysokl::u32>(pack.joints.size());
    outResult.measurements = std::move(character.measurements);
    outResult.ignoredSettings = std::move(character.ignoredSettings);
    return Status::Ok;
}

}  // namespace cydna
