// CyDNA — Measurements of a body in centimetres, and the pinned ones applied to a character.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/model/ArchetypePack.h"
#include "cydna/model/DnaDocument.h"

#include <span>
#include <string>
#include <vector>

namespace cydna {

enum class MeasurementKind : cysokl::u8 {
    Extent = 0,  // from the lowest to the highest vertex along `axis`: a height, a width
    Length = 1,  // along the vertices, in order: an arm, a leg
    Girth = 2,   // the same, back to the first vertex: a waist, a chest
};

/// How to take a measurement, and the morph that changes it.
struct MeasurementDefinition {
    std::string name;  // matches PinnedMeasurement::id through hashName()
    MeasurementKind kind = MeasurementKind::Extent;
    cyskalyr::Vec3 axis = cyskalyr::Vec3::up();  // Extent only, unit length
    std::vector<cysokl::u32> vertices;           // empty: all of them
    std::string driverMorph;                     // its weight is solved; the slider of the same name is then ignored
    float minWeight = -2.5f;
    float maxWeight = 2.5f;
};

enum class MeasurementOutcome : cysokl::u8 {
    Reached = 0,
    NotReached = 1,  // out of the limits of the morph, or against another pinned measurement
    Unknown = 2,     // no definition of that name
};

/// A pinned measurement is reached within this distance.
inline constexpr float kMeasurementToleranceCm = 0.01f;

struct MeasurementResult {
    ParamId id = 0u;
    std::string name;
    float targetCm = 0.0f;
    float achievedCm = 0.0f;  // 0 when unknown
    MeasurementOutcome outcome = MeasurementOutcome::Unknown;
};

/// Measurements known without any information from the author of the pack: "height_cm", from the feet to the
/// top of the head, driven by the morph "height_scale".
std::vector<MeasurementDefinition> standardMeasurements();

/// Takes a measurement on evaluated positions.
Status measureCm(const MeasurementDefinition& definition, std::span<const cyskalyr::Vec3> positions, float& outCm) noexcept;

/// Changes the weights of the driver morphs so that every pinned measurement of `doc` is reached. `weights`
/// come from resolveDocumentMorphWeights(). A measurement that is already right changes nothing.
/// `definitions` are looked up before the standard ones. A measurement that is unknown or cannot be
/// reached is not an error: it is reported in `outResults`, one entry per pinned measurement.
Status applyPinnedMeasurements(const ArchetypePack& pack, const DnaDocument& doc,
                               std::span<const MeasurementDefinition> definitions, std::span<float> weights,
                               std::vector<MeasurementResult>& outResults);

}  // namespace cydna
