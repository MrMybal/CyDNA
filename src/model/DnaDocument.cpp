// CyDNA — Compact .cydna document manipulation and validation.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/model/DnaDocument.h"

#include "cydna/core/Types.h"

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
    if (rigProfile > RigTargetProfile::Humanoid || skin.styleMode > RenderStyleMode::CustomBlend) {
        return Status::CorruptData;
    }
    for (const auto* list : {&styleWeights, &anatomicalSliders, &asymmetrySliders}) {
        for (const auto& w : *list) {
            if (!isFinite(w.value)) return Status::CorruptData;
        }
    }
    for (const auto* list : {&bodyIdentityPca, &faceIdentityPca}) {
        for (float v : *list) {
            if (!isFinite(v)) return Status::CorruptData;
        }
    }
    for (const auto& m : pinnedMeasurements) {
        if (!isFinite(m.targetCm) || m.targetCm < 0.0f) return Status::CorruptData;
    }
    for (float v : {skin.stylizeBlend, skin.melanin, skin.hemoglobin, skin.age, skin.freckles, skin.poreScale,
                    skin.poreDepth, skin.oilinessTZone, skin.subsurfaceWeight, skin.brushVariation, skin.cheekBlush,
                    skin.specularSoftness, eyes.limbalRing, eyes.pupilScale, eyes.corneaIor, eyes.scleraVeins}) {
        if (!isFinite(v)) return Status::CorruptData;
    }
    for (const cyskalyr::Vec3& c : {skin.baseTone, skin.warmSssTint, skin.aoTint, eyes.irisPrimary, eyes.irisSecondary}) {
        if (!isFinite(c)) return Status::CorruptData;
    }
    for (const auto& a : attachments) {
        if (a.slot > AttachmentSlot::Accessory || !isFinite(a.primaryColor) || !isFinite(a.accentColor)) {
            return Status::CorruptData;
        }
    }
    return Status::Ok;
}

}  // namespace cydna
