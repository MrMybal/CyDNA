// CyDNA — Compact .cydna document manipulation and validation.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/model/DnaDocument.h"

#include <cmath>

namespace cydna {

namespace {

void upsertNamedWeight(std::vector<NamedWeight>& list, std::string_view name, float value) {
    const ParamId id = hashName(name);
    for (auto& item : list) {
        if (item.id == id) {
            item.value = value;
            if (item.name.empty()) {
                item.name = std::string(name);
            }
            return;
        }
    }
    list.push_back(NamedWeight{id, std::string(name), value});
}

float findNamedWeight(const std::vector<NamedWeight>& list, ParamId id, float fallback) noexcept {
    for (const auto& item : list) {
        if (item.id == id) {
            return item.value;
        }
    }
    return fallback;
}

}  // namespace

void DnaDocument::setStyleWeight(std::string_view name, float value) { upsertNamedWeight(styleWeights, name, value); }

void DnaDocument::setSlider(std::string_view name, float value) { upsertNamedWeight(anatomicalSliders, name, value); }

void DnaDocument::setAsymmetry(std::string_view name, float value) {
    upsertNamedWeight(asymmetrySliders, name, value);
}

void DnaDocument::setPinnedMeasurement(std::string_view name, float targetCm, bool pinned) {
    const ParamId id = hashName(name);
    for (auto& m : pinnedMeasurements) {
        if (m.id == id) {
            m.targetCm = targetCm;
            m.pinned = pinned;
            return;
        }
    }
    pinnedMeasurements.push_back(PinnedMeasurement{id, std::string(name), targetCm, pinned});
}

float DnaDocument::styleWeight(ParamId id, float fallback) const noexcept {
    return findNamedWeight(styleWeights, id, fallback);
}

float DnaDocument::sliderValue(ParamId id, float fallback) const noexcept {
    return findNamedWeight(anatomicalSliders, id, fallback);
}

Status DnaDocument::validate() const noexcept {
    if (topologyVersion == 0u) {
        return Status::InvalidArgument;
    }
    const auto checkList = [](const std::vector<NamedWeight>& list) {
        for (const auto& w : list) {
            if (!std::isfinite(w.value)) {
                return false;
            }
        }
        return true;
    };
    if (!checkList(styleWeights) || !checkList(anatomicalSliders) || !checkList(asymmetrySliders)) {
        return Status::CorruptData;
    }
    for (float v : bodyIdentityPca) {
        if (!std::isfinite(v)) return Status::CorruptData;
    }
    for (float v : faceIdentityPca) {
        if (!std::isfinite(v)) return Status::CorruptData;
    }
    for (const auto& m : pinnedMeasurements) {
        if (!std::isfinite(m.targetCm) || m.targetCm < 0.0f) return Status::CorruptData;
    }
    if (!std::isfinite(skin.melanin) || !std::isfinite(skin.hemoglobin) || !std::isfinite(skin.age) ||
        !std::isfinite(eyes.corneaIor)) {
        return Status::CorruptData;
    }
    return Status::Ok;
}

}  // namespace cydna
