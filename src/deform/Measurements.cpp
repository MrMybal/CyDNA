// CyDNA — Measurements of a body in centimetres, and the pinned ones applied to a character.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/deform/Measurements.h"

#include "cydna/deform/MorphEvaluator.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace cydna {

namespace {

/// `at(i)` is the position of the i-th measured vertex.
template <class At>
double measurePoints(const MeasurementDefinition& definition, std::size_t count, const At& at) noexcept {
    if (count == 0u) return 0.0;
    if (definition.kind == MeasurementKind::Extent) {
        float low = std::numeric_limits<float>::infinity(), high = -low;
        for (std::size_t i = 0; i < count; ++i) {
            const float x = cyskalyr::dot(at(i), definition.axis);
            low = std::min(low, x);
            high = std::max(high, x);
        }
        return static_cast<double>(high) - static_cast<double>(low);
    }
    double length = 0.0;
    for (std::size_t i = 1; i < count; ++i) length += static_cast<double>(cyskalyr::length(at(i) - at(i - 1u)));
    if (definition.kind == MeasurementKind::Girth) length += static_cast<double>(cyskalyr::length(at(0u) - at(count - 1u)));
    return length;
}

struct Pin {
    const MeasurementDefinition* definition = nullptr;
    std::size_t result = 0u;
    cysokl::i32 driver = -1;
};

const MeasurementDefinition* findDefinition(std::span<const MeasurementDefinition> definitions, ParamId id) noexcept {
    for (const MeasurementDefinition& d : definitions) {
        if (hashName(d.name) == id) return &d;
    }
    return nullptr;
}

/// Weight of the driver that brings the measurement the closest to `target`. `points` are the measured
/// vertices without the driver, `deltas` what it adds to them.
float solveDriver(const MeasurementDefinition& definition, std::span<const cyskalyr::Vec3> points,
                  std::span<const cyskalyr::Vec3> deltas, float current, double target) noexcept {
    const auto error = [&](double weight) {
        const float w = static_cast<float>(weight);
        return measurePoints(definition, points.size(), [&](std::size_t i) { return points[i] + deltas[i] * w; }) - target;
    };
    double low = static_cast<double>(definition.minWeight), high = static_cast<double>(definition.maxWeight);
    double errorLow = error(low), errorHigh = error(high);
    if ((errorLow < 0.0) == (errorHigh < 0.0)) {
        const double start = std::clamp(static_cast<double>(current), low, high);
        const double errorStart = error(start);
        if ((errorStart < 0.0) == (errorLow < 0.0)) {  // out of reach
            double best = start, bestError = std::abs(errorStart);
            if (std::abs(errorLow) < bestError) best = low, bestError = std::abs(errorLow);
            if (std::abs(errorHigh) < bestError) best = high;
            return static_cast<float>(best);
        }
        high = start;
        errorHigh = errorStart;
    }
    // Secant kept between two weights of opposite errors (Illinois): exact at once on a straight line.
    double weight = low;
    for (int step = 0; step < 64; ++step) {
        weight = errorHigh != errorLow ? low - errorLow * (high - low) / (errorHigh - errorLow) : low;
        const double e = error(weight);
        if (std::abs(e) < 0.02 * static_cast<double>(kMeasurementToleranceCm)) break;
        if ((e < 0.0) == (errorHigh < 0.0)) {
            errorLow *= 0.5;
        } else {
            low = high;
            errorLow = errorHigh;
        }
        high = weight;
        errorHigh = e;
    }
    return static_cast<float>(weight);
}

}  // namespace

std::vector<MeasurementDefinition> standardMeasurements() {
    MeasurementDefinition height;
    height.name = "height_cm";
    height.driverMorph = "height_scale";
    return {height};
}

Status measureCm(const MeasurementDefinition& definition, std::span<const cyskalyr::Vec3> positions,
                 float& outCm) noexcept {
    if (definition.kind > MeasurementKind::Girth || positions.empty()) return Status::InvalidArgument;
    if (definition.vertices.empty()) {
        outCm = static_cast<float>(measurePoints(definition, positions.size(), [&](std::size_t i) { return positions[i]; }));
        return Status::Ok;
    }
    for (cysokl::u32 v : definition.vertices) {
        if (v >= positions.size()) return Status::InvalidArgument;
    }
    outCm = static_cast<float>(measurePoints(definition, definition.vertices.size(),
                                             [&](std::size_t i) { return positions[definition.vertices[i]]; }));
    return Status::Ok;
}

Status applyPinnedMeasurements(const ArchetypePack& pack, const DnaDocument& doc,
                               std::span<const MeasurementDefinition> definitions, std::span<float> weights,
                               std::vector<MeasurementResult>& outResults) {
    outResults.clear();
    if (weights.size() != pack.morphDeltas.size()) return Status::InvalidArgument;

    const std::vector<MeasurementDefinition> standard = standardMeasurements();
    std::vector<Pin> pins;
    for (const PinnedMeasurement& m : doc.pinnedMeasurements) {
        if (!m.pinned) continue;
        outResults.push_back(MeasurementResult{m.id, m.name, m.targetCm, 0.0f, MeasurementOutcome::Unknown});
        const MeasurementDefinition* definition = findDefinition(definitions, m.id);
        if (definition == nullptr) definition = findDefinition(standard, m.id);
        if (definition == nullptr) continue;
        if (!(definition->minWeight <= definition->maxWeight)) return Status::InvalidArgument;
        outResults.back().name = definition->name;
        pins.push_back(Pin{definition, outResults.size() - 1u,
                           definition->driverMorph.empty() ? -1 : pack.findMorphByName(definition->driverMorph)});
    }
    if (pins.empty()) return Status::Ok;

    std::vector<cyskalyr::Vec3> positions(pack.baseMesh.vertexCount());
    const auto takeAll = [&](bool& allReached) {
        const Status st = evaluateMorphsCpu(pack, weights, positions, {}, 0.0f);
        if (failed(st)) return st;
        allReached = true;
        for (const Pin& pin : pins) {
            MeasurementResult& r = outResults[pin.result];
            const Status measured = measureCm(*pin.definition, positions, r.achievedCm);
            if (failed(measured)) return measured;
            const bool reached = std::abs(r.achievedCm - r.targetCm) <= kMeasurementToleranceCm;
            r.outcome = reached ? MeasurementOutcome::Reached : MeasurementOutcome::NotReached;
            allReached = allReached && reached;
        }
        return Status::Ok;
    };

    // One measurement can disturb another one: go round until all of them hold.
    std::vector<cyskalyr::Vec3> points, deltas;
    std::vector<cyskalyr::Vec3> morph(positions.size());
    bool allReached = false;
    Status st = takeAll(allReached);
    for (int round = 0; succeeded(st) && !allReached && round < 24; ++round) {
        bool changed = false;
        for (const Pin& pin : pins) {
            const MeasurementResult& r = outResults[pin.result];
            if (pin.driver < 0) continue;
            float& weight = weights[static_cast<std::size_t>(pin.driver)];
            const float before = weight;
            weight = 0.0f;
            st = evaluateMorphsCpu(pack, weights, positions, {}, 0.0f);
            weight = before;
            if (failed(st)) return st;

            const SparseMorphDelta& driver = pack.morphDeltas[static_cast<std::size_t>(pin.driver)];
            std::fill(morph.begin(), morph.end(), cyskalyr::Vec3::zero());
            for (std::size_t k = 0; k < driver.vertices.size(); ++k) morph[driver.vertices[k]] += driver.positionDeltas[k];
            const std::vector<cysokl::u32>& vertices = pin.definition->vertices;
            points.clear();
            deltas.clear();
            for (std::size_t i = 0; i < (vertices.empty() ? positions.size() : vertices.size()); ++i) {
                const std::size_t v = vertices.empty() ? i : vertices[i];
                points.push_back(positions[v]);
                deltas.push_back(morph[v]);
            }
            const auto now = measurePoints(*pin.definition, points.size(),
                                           [&](std::size_t i) { return points[i] + deltas[i] * before; });
            if (std::abs(now - static_cast<double>(r.targetCm)) <= 0.5 * static_cast<double>(kMeasurementToleranceCm)) continue;
            weight = solveDriver(*pin.definition, points, deltas, before, static_cast<double>(r.targetCm));
            changed = changed || weight != before;
        }
        st = takeAll(allReached);
        if (!changed) break;
    }
    return st;
}

}  // namespace cydna
