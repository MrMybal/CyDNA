// CyDNA — Compact character descriptor (.cydna, typically 8-40 KB).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Hash.h"
#include "cydna/core/Status.h"
#include "cydna/model/MaterialParams.h"

#include <string>
#include <vector>

namespace cydna {

enum class RigTargetProfile : cysokl::u8 {
    CyKineStandard = 0,
    Ue5Manny = 1,
    Humanoid = 2,
};

enum class AttachmentSlot : cysokl::u8 {
    Hair = 0,
    Beard = 1,
    Eyebrows = 2,
    Eyelashes = 3,
    TopGarment = 4,
    BottomGarment = 5,
    Shoes = 6,
    FullOutfit = 7,
    Accessory = 8,
};

struct NamedWeight {
    ParamId id = 0u;
    std::string name;
    float value = 0.0f;
};

/// A measurement in cm that the character must have, whatever its other settings: see
/// applyPinnedMeasurements(). It is only a note while `pinned` is false.
struct PinnedMeasurement {
    ParamId id = 0u;
    std::string name;
    float targetCm = 0.0f;
    bool pinned = false;
};

struct CharacterAttachment {
    AttachmentSlot slot = AttachmentSlot::Accessory;
    std::string assetId;
    std::string materialId;
    cyskalyr::Vec3 primaryColor{1.0f, 1.0f, 1.0f};
    cyskalyr::Vec3 accentColor{1.0f, 1.0f, 1.0f};
};

struct DnaDocument {
    std::string characterName;
    PackId archetypePackId = 0u;  // the pack the settings are made for; 0: any
    cysokl::u32 topologyVersion = 1u;
    cysokl::u64 seed = 0u;

    RigTargetProfile rigProfile = RigTargetProfile::CyKineStandard;

    // Style space (e.g., "realistic", "cinema", "fortnite")
    std::vector<NamedWeight> styleWeights;
    // Dense identity PCA coefficients (compatible with MHR 45-dim body / custom face PCA)
    std::vector<float> bodyIdentityPca;
    std::vector<float> faceIdentityPca;
    // Sparse anatomical slider & asymmetry overrides
    std::vector<NamedWeight> anatomicalSliders;
    std::vector<NamedWeight> asymmetrySliders;
    // Optional pinned real-world measurements (cm)
    std::vector<PinnedMeasurement> pinnedMeasurements;

    SkinMaterialParams skin;
    EyeMaterialParams eyes;
    std::vector<CharacterAttachment> attachments;

    void setStyleWeight(std::string_view name, float value);
    void setSlider(std::string_view name, float value);
    void setAsymmetry(std::string_view name, float value);
    void setPinnedMeasurement(std::string_view name, float targetCm, bool pinned);

    float styleWeight(ParamId id, float fallback = 0.0f) const noexcept;
    float sliderValue(ParamId id, float fallback = 0.0f) const noexcept;

    Status validate() const noexcept;
};

}  // namespace cydna
