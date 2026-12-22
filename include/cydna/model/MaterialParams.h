// CyDNA — Procedural skin, eye, and stylized/realistic material parameters.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Hash.h"
#include "cydna/core/Types.h"

#include <string>

namespace cydna {

enum class RenderStyleMode : cysokl::u8 {
    Realistic = 0,
    StylizedCinema = 1,
    StylizedFortnite = 2,
    CustomBlend = 3,
};

/// Parameters consumed by Shaderixel, Cyveyl, CyBSSRDF, and Unreal Master Materials.
struct SkinMaterialParams {
    RenderStyleMode styleMode = RenderStyleMode::Realistic;
    float stylizeBlend = 0.0f;  // 0 = pure realistic (CyBSSRDF), 1 = full stylized

    // Realistic skin parameters
    float melanin = 0.35f;         // [0, 1] skin tone pigment
    float hemoglobin = 0.30f;      // [0, 1] anatomical redness (cheeks/nose/ears)
    float age = 0.20f;             // [0, 1] resting wrinkles & pigment variation
    float freckles = 0.05f;        // [0, 1]
    float poreScale = 1.0f;        // [0.25, 4.0]
    float poreDepth = 0.50f;       // [0, 1]
    float oilinessTZone = 0.35f;   // [0, 1]
    float subsurfaceWeight = 1.0f; // [0, 1] CyBSSRDF weight

    // Stylized cinema / Fortnite parameters
    cyskalyr::Vec3 baseTone{0.82f, 0.64f, 0.54f};
    cyskalyr::Vec3 warmSssTint{0.92f, 0.38f, 0.26f};
    cyskalyr::Vec3 aoTint{0.42f, 0.25f, 0.22f};
    float brushVariation = 0.25f;
    float cheekBlush = 0.20f;
    float specularSoftness = 0.55f;

    // Optional custom texture asset IDs (e.g., Photo-to-PBR de-lit maps from Shaderixel)
    std::string customAlbedoId;
    std::string customNormalId;
    std::string customOrmId;
    std::string customWrinklePackId;
};

struct EyeMaterialParams {
    cyskalyr::Vec3 irisPrimary{0.22f, 0.42f, 0.58f};
    cyskalyr::Vec3 irisSecondary{0.62f, 0.48f, 0.24f};
    float limbalRing = 0.45f;
    float pupilScale = 0.32f;
    float corneaIor = 1.376f;
    float scleraVeins = 0.15f;
};

}  // namespace cydna
