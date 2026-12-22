// CyDNA — Deterministic batch / crowd character generator (produces N unique .cydna documents).
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "cydna/core/Status.h"
#include "cydna/model/ArchetypePack.h"
#include "cydna/model/DnaDocument.h"

#include <string>
#include <vector>

namespace cydna {

struct CrowdGenRules {
    cysokl::u64 masterSeed = 1337ull;
    std::string namePrefix = "NPC_";
    RenderStyleMode styleMode = RenderStyleMode::Realistic;
    float stylizeBlendMin = 0.0f;
    float stylizeBlendMax = 0.0f;
    std::string styleMorphName;       // e.g. "stylized_fortnite" or "stylized_cinema"
    float bodyPcaRange = 1.0f;        // symmetric range [-range, +range]
    float facePcaRange = 1.0f;
    float ageMin = 0.10f;
    float ageMax = 0.75f;
    float melaninMin = 0.08f;
    float melaninMax = 0.92f;
    RigTargetProfile rigProfile = RigTargetProfile::CyKineStandard;
};

/// Deterministically generates `count` unique DnaDocuments constrained by `rules`.
Status generateCrowdDna(const ArchetypePack& pack, cysokl::u32 count, const CrowdGenRules& rules,
                        std::vector<DnaDocument>& outDocs);

}  // namespace cydna
