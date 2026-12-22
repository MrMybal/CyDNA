// CyDNA — ArchetypePack validation, lookup, and calibration builder.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/model/ArchetypePack.h"

#include "cydna/deform/MorphEvaluator.h"
#include "cydna/deform/SurfaceAttachment.h"
#include "cydna/model/FacialChannels.h"

#include <algorithm>
#include <cmath>

namespace cydna {

namespace {

/// An expression that is not an ARKit one is a channel of its own, once per name.
bool isExtraFacsChannel(const std::vector<SparseMorphDelta>& morphs, std::size_t index) noexcept {
    const SparseMorphDelta& m = morphs[index];
    if (m.category != MorphCategory::FacsExpression || m.name.empty() || findArkitChannel(m.name) >= 0) return false;
    for (std::size_t i = 0; i < index; ++i) {
        if (morphs[i].category == MorphCategory::FacsExpression && morphs[i].name == m.name) return false;
    }
    return true;
}

}  // namespace

cysokl::i32 ArchetypePack::findMorph(ParamId id, MorphCategory category) const noexcept {
    for (std::size_t i = 0; i < morphDeltas.size(); ++i) {
        if (morphDeltas[i].id == id && morphDeltas[i].category == category) {
            return static_cast<cysokl::i32>(i);
        }
    }
    return -1;
}

cysokl::i32 ArchetypePack::findMorphByName(std::string_view name) const noexcept {
    const ParamId id = hashName(name);
    for (std::size_t i = 0; i < morphDeltas.size(); ++i) {
        if (morphDeltas[i].id == id) {
            return static_cast<cysokl::i32>(i);
        }
    }
    return -1;
}

cysokl::i32 ArchetypePack::findJoint(std::string_view name) const noexcept {
    for (std::size_t i = 0; i < joints.size(); ++i) {
        if (joints[i].name == name) {
            return static_cast<cysokl::i32>(i);
        }
    }
    return -1;
}

cysokl::u32 ArchetypePack::facsChannelCount() const noexcept {
    cysokl::u32 count = kArkitChannelCount;
    for (std::size_t i = 0; i < morphDeltas.size(); ++i) {
        if (isExtraFacsChannel(morphDeltas, i)) ++count;
    }
    return count;
}

std::string_view ArchetypePack::facsChannelName(cysokl::u32 channel) const noexcept {
    if (channel < kArkitChannelCount) return arkitChannelName(channel);
    cysokl::u32 next = kArkitChannelCount;
    for (std::size_t i = 0; i < morphDeltas.size(); ++i) {
        if (!isExtraFacsChannel(morphDeltas, i)) continue;
        if (next == channel) return morphDeltas[i].name;
        ++next;
    }
    return {};
}

cysokl::i32 ArchetypePack::findFacsChannel(std::string_view name) const noexcept {
    const cysokl::i32 arkit = findArkitChannel(name);
    if (arkit >= 0) return arkit;
    cysokl::i32 next = static_cast<cysokl::i32>(kArkitChannelCount);
    for (std::size_t i = 0; i < morphDeltas.size(); ++i) {
        if (!isExtraFacsChannel(morphDeltas, i)) continue;
        if (morphDeltas[i].name == name) return next;
        ++next;
    }
    return -1;
}

Status ArchetypePack::validate() const noexcept {
    const Status meshStatus = baseMesh.validate();
    if (failed(meshStatus)) {
        return meshStatus;
    }
    const cysokl::u32 vCount = baseMesh.vertexCount();
    const cysokl::u32 jCount = static_cast<cysokl::u32>(joints.size());
    const auto areVertices = [vCount](const std::vector<cysokl::u32>& list) {
        return std::all_of(list.begin(), list.end(), [vCount](cysokl::u32 v) { return v < vCount; });
    };
    const auto areFinite = [](const auto& list) {
        return std::all_of(list.begin(), list.end(), [](const auto& x) { return isFinite(x); });
    };

    for (const auto& m : morphDeltas) {
        if (m.category > MorphCategory::FacsCorrective || m.vertices.size() != m.positionDeltas.size() ||
            (!m.normalDeltas.empty() && m.normalDeltas.size() != m.vertices.size()) || !areVertices(m.vertices) ||
            !areFinite(m.positionDeltas) || !areFinite(m.normalDeltas)) {
            return Status::CorruptData;
        }
    }

    for (std::size_t i = 0; i < joints.size(); ++i) {
        const cysokl::i32 p = joints[i].parent;
        if (p >= static_cast<cysokl::i32>(i) || p < -1) {
            return Status::CorruptData;  // must be topologically sorted (parent < child)
        }
        const cyskalyr::Quat& q = joints[i].restLocalRotation;
        const float lengthSq = q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w;
        if (!isFinite(lengthSq) || lengthSq < kUnitEpsilon) {
            return Status::CorruptData;
        }
    }

    for (const auto& row : jointRegressor) {
        if (row.jointIndex >= jCount || row.vertices.size() != row.weights.size() || !isFinite(row.offset) ||
            !areVertices(row.vertices) || !areFinite(row.weights)) {
            return Status::CorruptData;
        }
    }

    // The joints of unused influences count too: they are written to the GPU stream and to the GLB.
    if (!skinWeights.empty() && skinWeights.size() != vCount) {
        return Status::CorruptData;
    }
    for (const auto& sw : skinWeights) {
        for (std::size_t k = 0; k < sw.joints.size(); ++k) {
            if (sw.joints[k] >= jCount || !isFinite(sw.weights[k]) || sw.weights[k] < 0.0f) {
                return Status::CorruptData;
            }
        }
    }

    for (const auto& orbit : eyeOrbits) {
        if (orbit.eyeJointIndex >= jCount || !isFinite(orbit.minClearanceCm) ||
            (orbit.eyePart != CanonicalPart::EyeLeft && orbit.eyePart != CanonicalPart::EyeRight) ||
            !areVertices(orbit.upperLidVertices) || !areVertices(orbit.lowerLidVertices)) {
            return Status::CorruptData;
        }
    }

    const cysokl::u32 triCount = baseMesh.triangleCount();
    for (const auto& anchor : surfaceAnchors) {
        if (anchor.triangleIndex >= triCount || !isFinite(anchor.u) || !isFinite(anchor.v) ||
            !isFinite(anchor.normalOffsetCm)) {
            return Status::CorruptData;
        }
    }

    // CyDnaWrinkleEval.slang reads the buffer of channels without checking the number.
    const cysokl::u32 channelCount = wrinkleMappings.empty() ? 0u : facsChannelCount();
    for (const auto& wm : wrinkleMappings) {
        if (wm.facsChannel >= channelCount || wm.wrinkleRegion >= 8u || !isFinite(wm.weight)) {
            return Status::CorruptData;
        }
    }
    return Status::Ok;
}

ArchetypePack buildCalibrationArchetypePack() {
    ArchetypePack pack;
    pack.packName = "cydna_calibration_pack_v1";
    pack.packId = hashName(pack.packName);
    pack.baseMesh = buildCalibrationTopology();

    const cysokl::u32 vCount = pack.baseMesh.vertexCount();
    const auto& pos = pack.baseMesh.positions;
    const auto& parts = pack.baseMesh.vertexParts;

    // 1. Skeleton (15 joints, topologically ordered, Cyngine frame +X fwd, +Y right, +Z up)
    pack.joints = {
        {"root", -1, cyskalyr::Quat::identity()},
        {"pelvis", 0, cyskalyr::Quat::identity()},
        {"spine_01", 1, cyskalyr::Quat::identity()},
        {"chest", 2, cyskalyr::Quat::identity()},
        {"neck", 3, cyskalyr::Quat::identity()},
        {"head", 4, cyskalyr::Quat::identity()},
        {"eye_l", 5, cyskalyr::Quat::identity()},
        {"eye_r", 5, cyskalyr::Quat::identity()},
        {"jaw", 5, cyskalyr::Quat::identity()},
        {"shoulder_l", 3, cyskalyr::Quat::identity()},
        {"shoulder_r", 3, cyskalyr::Quat::identity()},
        {"hip_l", 1, cyskalyr::Quat::identity()},
        {"hip_r", 1, cyskalyr::Quat::identity()},
        {"foot_l", 11, cyskalyr::Quat::identity()},
        {"foot_r", 12, cyskalyr::Quat::identity()},
    };

    // Helper to build a JointRegressionRow from vertices matching a predicate.
    const auto makeRegRow = [&](cysokl::u32 jointIdx, auto predicate, const cyskalyr::Vec3& offset = {}) {
        JointRegressionRow row;
        row.jointIndex = jointIdx;
        row.offset = offset;
        for (cysokl::u32 v = 0; v < vCount; ++v) {
            if (predicate(v, pos[v], parts[v])) {
                row.vertices.push_back(v);
            }
        }
        if (!row.vertices.empty()) {
            const float w = 1.0f / static_cast<float>(row.vertices.size());
            row.weights.assign(row.vertices.size(), w);
        }
        return row;
    };

    pack.jointRegressor.push_back(makeRegRow(
        0u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) { return part == CanonicalPart::Body && p.z < 2.0f; }));
    pack.jointRegressor.push_back(makeRegRow(
        1u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.z >= 88.0f && p.z <= 96.0f && std::abs(p.y) < 16.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        2u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.z >= 108.0f && p.z <= 118.0f && std::abs(p.y) < 16.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        3u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.z >= 132.0f && p.z <= 142.0f && std::abs(p.y) < 18.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        4u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Head && p.z <= 151.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        5u, [](cysokl::u32, const cyskalyr::Vec3&, CanonicalPart part) { return part == CanonicalPart::Head; }));
    pack.jointRegressor.push_back(makeRegRow(
        6u, [](cysokl::u32, const cyskalyr::Vec3&, CanonicalPart part) { return part == CanonicalPart::EyeLeft; }));
    pack.jointRegressor.push_back(makeRegRow(
        7u, [](cysokl::u32, const cyskalyr::Vec3&, CanonicalPart part) { return part == CanonicalPart::EyeRight; }));
    pack.jointRegressor.push_back(makeRegRow(
        8u, [](cysokl::u32, const cyskalyr::Vec3&, CanonicalPart part) { return part == CanonicalPart::Mouth; }));
    pack.jointRegressor.push_back(makeRegRow(
        9u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.y < -19.0f && p.z > 130.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        10u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.y > 19.0f && p.z > 130.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        11u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.y < -4.0f && p.y > -17.0f && p.z > 84.0f && p.z < 92.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        12u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.y > 4.0f && p.y < 17.0f && p.z > 84.0f && p.z < 92.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        13u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.y < 0.0f && p.z < 2.0f;
        }));
    pack.jointRegressor.push_back(makeRegRow(
        14u, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
            return part == CanonicalPart::Body && p.y > 0.0f && p.z < 2.0f;
        }));

    // 2. Skin weights (8-influence slots, normalized strictly to 1.0)
    pack.skinWeights.resize(vCount);
    for (cysokl::u32 v = 0; v < vCount; ++v) {
        SkinInfluence8 inf{};
        cysokl::u16 j = 1u;
        if (parts[v] == CanonicalPart::Head) j = 5u;
        else if (parts[v] == CanonicalPart::EyeLeft) j = 6u;
        else if (parts[v] == CanonicalPart::EyeRight) j = 7u;
        else if (parts[v] == CanonicalPart::Mouth) j = 8u;
        else if (pos[v].z < 90.0f) j = (pos[v].y < 0.0f) ? 11u : 12u;
        else if (pos[v].y < -18.5f) j = 9u;
        else if (pos[v].y > 18.5f) j = 10u;
        else if (pos[v].z > 125.0f) j = 3u;
        else if (pos[v].z > 105.0f) j = 2u;
        inf.joints[0] = j;
        inf.weights[0] = 1.0f;
        pack.skinWeights[v] = inf;
    }

    // 3. Eye orbits (identify eyelid shell vertices around each eyeball)
    const cyskalyr::Vec3 eyeLCenter{8.8f, -3.2f, 161.0f};
    const cyskalyr::Vec3 eyeRCenter{8.8f, 3.2f, 161.0f};
    EyeOrbitDesc orbitL;
    orbitL.eyeJointIndex = 6u;
    orbitL.eyePart = CanonicalPart::EyeLeft;
    orbitL.minClearanceCm = 0.08f;

    EyeOrbitDesc orbitR;
    orbitR.eyeJointIndex = 7u;
    orbitR.eyePart = CanonicalPart::EyeRight;
    orbitR.minClearanceCm = 0.08f;

    for (cysokl::u32 v = 0; v < vCount; ++v) {
        if (parts[v] != CanonicalPart::Head) continue;
        const float dL = cyskalyr::length(pos[v] - eyeLCenter);
        if (dL < 1.8f) {
            if (pos[v].z >= eyeLCenter.z) orbitL.upperLidVertices.push_back(v);
            else orbitL.lowerLidVertices.push_back(v);
        }
        const float dR = cyskalyr::length(pos[v] - eyeRCenter);
        if (dR < 1.8f) {
            if (pos[v].z >= eyeRCenter.z) orbitR.upperLidVertices.push_back(v);
            else orbitR.lowerLidVertices.push_back(v);
        }
    }
    pack.eyeOrbits.push_back(std::move(orbitL));
    pack.eyeOrbits.push_back(std::move(orbitR));

    // 4. Morph Deltas: Style, Body PCA, Face PCA, Sliders, FACS
    const auto addDelta = [&](std::string_view name, MorphCategory cat, auto fn) {
        SparseMorphDelta m;
        m.name = std::string(name);
        m.id = hashName(name);
        m.category = cat;
        for (cysokl::u32 v = 0; v < vCount; ++v) {
            const cyskalyr::Vec3 d = fn(v, pos[v], parts[v]);
            if (cyskalyr::dot(d, d) > 1.0e-8f) {
                m.vertices.push_back(v);
                m.positionDeltas.push_back(d);
            }
        }
        pack.morphDeltas.push_back(std::move(m));
    };

    const cyskalyr::Vec3 headCenter{0.0f, 0.0f, 160.0f};

    // Style: stylized_fortnite (bigger head + larger stylized eyes + heroic shoulders)
    addDelta("stylized_fortnite", MorphCategory::Style, [&](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
        if (part == CanonicalPart::EyeLeft) return (p - eyeLCenter) * 0.65f + cyskalyr::Vec3{1.8f, -0.4f, 0.5f};
        if (part == CanonicalPart::EyeRight) return (p - eyeRCenter) * 0.65f + cyskalyr::Vec3{1.8f, 0.4f, 0.5f};
        if (part == CanonicalPart::Head || part == CanonicalPart::Mouth) {
            // Also expand eyelid rings proportionally
            if (cyskalyr::length(p - eyeLCenter) < 1.8f) {
                return (p - eyeLCenter) * 0.65f + cyskalyr::Vec3{1.8f, -0.4f, 0.5f};
            }
            if (cyskalyr::length(p - eyeRCenter) < 1.8f) {
                return (p - eyeRCenter) * 0.65f + cyskalyr::Vec3{1.8f, 0.4f, 0.5f};
            }
            return (p - headCenter) * 0.25f;
        }
        if (p.z > 125.0f) return cyskalyr::Vec3{0.0f, p.y * 0.12f, 0.0f};
        if (p.z > 90.0f && p.z < 115.0f) return cyskalyr::Vec3{0.0f, -p.y * 0.14f, 0.0f};
        return cyskalyr::Vec3::zero();
    });

    // Style: stylized_cinema (Pixar-like softer bigger eyes & slight head boost)
    addDelta("stylized_cinema", MorphCategory::Style, [&](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
        if (part == CanonicalPart::EyeLeft) return (p - eyeLCenter) * 0.40f + cyskalyr::Vec3{1.1f, -0.25f, 0.2f};
        if (part == CanonicalPart::EyeRight) return (p - eyeRCenter) * 0.40f + cyskalyr::Vec3{1.1f, 0.25f, 0.2f};
        if (part == CanonicalPart::Head) {
            if (cyskalyr::length(p - eyeLCenter) < 1.8f) {
                return (p - eyeLCenter) * 0.40f + cyskalyr::Vec3{1.1f, -0.25f, 0.2f};
            }
            if (cyskalyr::length(p - eyeRCenter) < 1.8f) {
                return (p - eyeRCenter) * 0.40f + cyskalyr::Vec3{1.1f, 0.25f, 0.2f};
            }
            return (p - headCenter) * 0.15f;
        }
        return cyskalyr::Vec3::zero();
    });

    // Body PCA 0: height (+/- 15% around Z=0)
    addDelta("body_pca_0", MorphCategory::BodyIdentity,
             [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart) { return cyskalyr::Vec3{0.0f, 0.0f, p.z * 0.15f}; });
    // Body PCA 1: mass / breadth
    addDelta("body_pca_1", MorphCategory::BodyIdentity, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
        if (part != CanonicalPart::Body) return cyskalyr::Vec3::zero();
        return cyskalyr::Vec3{p.x * 0.22f, p.y * 0.18f, 0.0f};
    });
    // Face PCA 0: jaw/head width
    addDelta("face_pca_0", MorphCategory::FaceIdentity, [&](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
        if (part == CanonicalPart::Body) return cyskalyr::Vec3::zero();
        return cyskalyr::Vec3{0.0f, p.y * 0.15f, 0.0f};
    });
    // Slider: eye_scale (scales eyeballs; eyelid clearance check will protect lids even if extreme!)
    addDelta("eye_scale", MorphCategory::AnatomicalSlider,
             [&](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
                 if (part == CanonicalPart::EyeLeft) return (p - eyeLCenter) * 0.50f;
                 if (part == CanonicalPart::EyeRight) return (p - eyeRCenter) * 0.50f;
                 return cyskalyr::Vec3::zero();
             });
    // Slider: height_scale
    addDelta("height_scale", MorphCategory::AnatomicalSlider,
             [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart) { return cyskalyr::Vec3{0.0f, 0.0f, p.z * 0.20f}; });

    // FACS Expression morphs (for wrinkle & GPU testing)
    addDelta("jawOpen", MorphCategory::FacsExpression, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
        if (part == CanonicalPart::Mouth) return cyskalyr::Vec3{-0.4f, 0.0f, -2.5f};
        if (part == CanonicalPart::Head && p.z < 155.0f && p.x > 4.0f) return cyskalyr::Vec3{-0.2f, 0.0f, -1.8f};
        return cyskalyr::Vec3::zero();
    });
    addDelta("browDownLeft", MorphCategory::FacsExpression, [](cysokl::u32, const cyskalyr::Vec3& p, CanonicalPart part) {
        if (part == CanonicalPart::Head && p.z > 162.5f && p.z < 167.0f && p.y < 0.0f && p.x > 5.0f) {
            return cyskalyr::Vec3{0.2f, 0.3f, -0.7f};
        }
        return cyskalyr::Vec3::zero();
    });

    // 5. Surface anchors (eyelashes + nose bridge)
    BarycentricAnchor lashL;
    lashL.name = "eyelash_root_l";
    lashL.id = hashName(lashL.name);
    (void)bindSurfaceAnchor(pack.baseMesh, cyskalyr::Vec3{10.3f, -3.2f, 162.0f}, lashL);
    pack.surfaceAnchors.push_back(lashL);

    BarycentricAnchor noseBridge;
    noseBridge.name = "glasses_bridge";
    noseBridge.id = hashName(noseBridge.name);
    (void)bindSurfaceAnchor(pack.baseMesh, cyskalyr::Vec3{9.6f, 0.0f, 161.2f}, noseBridge);
    pack.surfaceAnchors.push_back(noseBridge);

    // 6. Wrinkle mappings (facial channel -> wrinkle region)
    const auto addWrinkle = [&](std::string_view channel, std::string_view region, float weight) {
        pack.wrinkleMappings.push_back(WrinkleMapping{static_cast<cysokl::u32>(pack.findFacsChannel(channel)),
                                                      static_cast<cysokl::u32>(findWrinkleRegion(region)), weight});
    };
    addWrinkle("browInnerUp", "forehead", 1.0f);
    addWrinkle("browDownLeft", "glabella", 0.9f);
    addWrinkle("browDownRight", "glabella", 0.9f);
    addWrinkle("eyeSquintLeft", "crowsFeetLeft", 1.0f);
    addWrinkle("eyeSquintRight", "crowsFeetRight", 1.0f);
    addWrinkle("mouthSmileLeft", "nasolabialLeft", 0.85f);
    addWrinkle("mouthSmileRight", "nasolabialRight", 0.85f);
    addWrinkle("mouthPucker", "lips", 0.8f);
    addWrinkle("jawOpen", "neck", 0.7f);

    (void)computeMorphNormalDeltas(pack);
    return pack;
}

}  // namespace cydna
