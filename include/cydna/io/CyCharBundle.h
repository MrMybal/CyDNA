// CyDNA — .cychar production bundle & self-contained glTF 2.0 (.glb) character exporter.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/deform/JointRegressor.h"
#include "cydna/deform/Measurements.h"
#include "cydna/deform/MorphEvaluator.h"
#include "cydna/model/ArchetypePack.h"
#include "cydna/model/DnaDocument.h"

#include <filesystem>
#include <span>
#include <string>
#include <vector>

namespace cydna {

struct CyCharExportOptions {
    bool includeFacsMorphTargets = true;
    bool exportEightSkinInfluences = true;
    std::string groomAlembicPath;    // optional path to AnyHair .abc groom
    std::string texturePackDir;      // optional path to Shaderixel 4-tile texture pack
    std::string unrealTargetFolder = "/Game/Characters/CyChar";
    std::vector<MeasurementDefinition> measurements;  // for the pinned ones that are not standard
};

struct CyCharExportResult {
    std::filesystem::path dnaPath;
    std::filesystem::path glbPath;
    std::filesystem::path shaderixelJsonPath;
    std::filesystem::path manifestPath;
    cysokl::u32 exportedVertexCount = 0u;
    cysokl::u32 exportedMorphTargetCount = 0u;
    cysokl::u32 exportedJointCount = 0u;
    std::vector<MeasurementResult> measurements;  // one per pinned measurement: look for those not reached
    std::vector<IgnoredSetting> ignoredSettings;  // settings of the character that the pack does not know
};

/// Formats the skin & eye material parameters of `doc` into the exact JSON schema
/// accepted by Shaderixel's `shaderixel.character.generate_skin` / `generate_iris`.
std::string formatShaderixelDnaJson(const DnaDocument& doc, bool calibrationUv = false);

/// Writes a self-contained binary glTF 2.0 (.glb) file with 4 canonical materials,
/// full skeleton + inverse bind matrices, 4 or 8 skin influences, and FACS morph targets.
/// Converts Cyngine (+X fwd, +Y right, +Z up, cm) -> glTF 2.0 (+Z fwd, -X right, +Y up, m).
Status exportCharacterGlb(const ArchetypePack& pack, const DnaDocument& doc, const EvaluatedRig& rig,
                          std::span<const cyskalyr::Vec3> morphedPositions,
                          std::span<const cyskalyr::Vec3> morphedNormals, const std::filesystem::path& outGlbPath,
                          const CyCharExportOptions& options = {});

/// Exports a full `.cychar` production directory (character.cydna, character.glb,
/// shaderixel_dna.json, manifest.cychar.json) ready for CyCharStudio, Cyngine, and Unreal CyCharLink.
Status exportCyCharBundle(const ArchetypePack& pack, const DnaDocument& doc, const std::filesystem::path& outDir,
                          const CyCharExportOptions& options, CyCharExportResult& outResult);

}  // namespace cydna
