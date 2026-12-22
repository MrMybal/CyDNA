// CyDNA — From a document to a character: every step, in the right order.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/deform/JointRegressor.h"
#include "cydna/deform/Measurements.h"
#include "cydna/deform/MorphEvaluator.h"
#include "cydna/model/ArchetypePack.h"
#include "cydna/model/DnaDocument.h"

#include <span>
#include <vector>

namespace cydna {

struct EvaluatedCharacter {
    std::vector<float> morphWeights;  // matches pack.morphDeltas, expressions at 0
    std::vector<cyskalyr::Vec3> positions;
    std::vector<cyskalyr::Vec3> normals;
    EvaluatedRig rig;
    std::vector<MeasurementResult> measurements;  // one per pinned measurement
    std::vector<IgnoredSetting> ignoredSettings;  // unknown to the pack
};

/// Evaluates the settings of `doc` on `pack`: morph weights, pinned measurements, positions, distance
/// between the lids and the eyes, normals, skeleton. exportCyCharBundle() goes through it.
/// `measurements` completes standardMeasurements(). Memory of `outCharacter` is used again.
Status evaluateCharacter(const ArchetypePack& pack, const DnaDocument& doc, EvaluatedCharacter& outCharacter,
                         std::span<const MeasurementDefinition> measurements = {});

}  // namespace cydna
