// CyDNA — Shared ArchetypePack holding base mesh, morph banks, joint regressor, and attachments.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Hash.h"
#include "cydna/core/Status.h"
#include "cydna/core/Types.h"
#include "cydna/model/CanonicalTopology.h"

#include <array>
#include <string>
#include <string_view>
#include <vector>

namespace cydna {

enum class MorphCategory : cysokl::u8 {
    Style = 0,
    BodyIdentity = 1,
    FaceIdentity = 2,
    AnatomicalSlider = 3,
    Asymmetry = 4,
    FacsExpression = 5,
    FacsCorrective = 6,
};

struct SparseMorphDelta {
    ParamId id = 0u;
    std::string name;
    MorphCategory category = MorphCategory::AnatomicalSlider;
    std::vector<cysokl::u32> vertices;
    std::vector<cyskalyr::Vec3> positionDeltas;
    std::vector<cyskalyr::Vec3> normalDeltas;  // empty or same size as vertices; see computeMorphNormalDeltas()
};

struct SkinInfluence8 {
    std::array<cysokl::u16, 8> joints{};
    std::array<float, 8> weights{};
};

struct JointDefinition {
    std::string name;
    cysokl::i32 parent = -1;
    cyskalyr::Quat restLocalRotation = cyskalyr::Quat::identity();
};

/// Sparse linear regressor computing a joint's rest position from morphed mesh vertices:
///   pos = offset + sum_k (weights[k] * V_rest[vertices[k]])
struct JointRegressionRow {
    cysokl::u32 jointIndex = 0u;
    cyskalyr::Vec3 offset = cyskalyr::Vec3::zero();
    std::vector<cysokl::u32> vertices;
    std::vector<float> weights;
};

/// Eye orbit descriptor used to compute exact eye globe center & eyelid clearance radius.
struct EyeOrbitDesc {
    cysokl::u32 eyeJointIndex = 0u;
    CanonicalPart eyePart = CanonicalPart::EyeLeft;
    std::vector<cysokl::u32> upperLidVertices;
    std::vector<cysokl::u32> lowerLidVertices;
    float minClearanceCm = 0.08f;
};

struct BarycentricAnchor {
    ParamId id = 0u;
    std::string name;
    cysokl::u32 triangleIndex = 0u;
    float u = 0.0f;  // weight on v1 (weight on v0 = 1 - u - v)
    float v = 0.0f;  // weight on v2
    float normalOffsetCm = 0.0f;
};

/// Makes a facial channel drive one of the 8 wrinkle regions. Both numbers are indices in named lists:
/// compare or translate them by name, never by number, when another library has its own order.
struct WrinkleMapping {
    cysokl::u32 facsChannel = 0u;    // ArchetypePack::facsChannelName()
    cysokl::u32 wrinkleRegion = 0u;  // wrinkleRegionName(), 0..7
    float weight = 1.0f;
};

struct ArchetypePack {
    PackId packId = 0u;
    std::string packName;
    CanonicalMesh baseMesh;

    std::vector<SparseMorphDelta> morphDeltas;
    std::vector<JointDefinition> joints;
    std::vector<JointRegressionRow> jointRegressor;
    std::vector<SkinInfluence8> skinWeights;  // empty or vertexCount()
    std::vector<EyeOrbitDesc> eyeOrbits;
    std::vector<BarycentricAnchor> surfaceAnchors;
    std::vector<WrinkleMapping> wrinkleMappings;

    cysokl::i32 findMorph(ParamId id, MorphCategory category) const noexcept;
    cysokl::i32 findMorphByName(std::string_view name) const noexcept;
    cysokl::i32 findJoint(std::string_view name) const noexcept;

    /// Facial channels are the 52 ARKit names, then the FacsExpression morphs that have another name, in the
    /// order of `morphDeltas`. This is the size of the channel buffer read by CyDnaWrinkleEval.slang.
    cysokl::u32 facsChannelCount() const noexcept;
    /// Name of a facial channel, empty past the last one.
    std::string_view facsChannelName(cysokl::u32 channel) const noexcept;
    /// Index of a facial channel, -1 when the pack has none of that name.
    cysokl::i32 findFacsChannel(std::string_view name) const noexcept;

    /// Checks everything the evaluators, the exporters and the GPU rely on: sizes, indices of vertices,
    /// joints, triangles and channels, numbers that are finite, enumerations. CorruptData otherwise.
    Status validate() const noexcept;
};

/// Builds a complete calibration ArchetypePack (realistic + stylized morphs, body/face PCA,
/// anatomical sliders, skeleton, joint regressor, eye orbits, and surface anchors) for tests.
ArchetypePack buildCalibrationArchetypePack();

}  // namespace cydna
