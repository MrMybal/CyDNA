// CyDNA — Deterministic seeded crowd / batch character generator.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/cook/CrowdGenerator.h"

#include <algorithm>
#include <cstdio>

namespace cydna {

namespace {

/// SplitMix64 deterministic PRNG (identical across platforms and compilers).
struct SplitMix64 {
    cysokl::u64 state = 0u;
    explicit SplitMix64(cysokl::u64 seed) noexcept : state(seed) {}

    cysokl::u64 nextU64() noexcept {
        cysokl::u64 z = (state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    float nextUnit() noexcept {
        // 24 bits of mantissa -> exact uniform [0, 1)
        return static_cast<float>(nextU64() >> 40) * (1.0f / 16777216.0f);
    }

    float range(float lo, float hi) noexcept { return lo + (hi - lo) * nextUnit(); }
};

}  // namespace

Status generateCrowdDna(const ArchetypePack& pack, cysokl::u32 count, const CrowdGenRules& rules,
                        std::vector<DnaDocument>& outDocs) {
    const Status st = pack.validate();
    if (failed(st)) return st;

    cysokl::u32 bodyPcaCount = 0u;
    cysokl::u32 facePcaCount = 0u;
    for (const auto& m : pack.morphDeltas) {
        if (m.category == MorphCategory::BodyIdentity) ++bodyPcaCount;
        else if (m.category == MorphCategory::FaceIdentity) ++facePcaCount;
    }

    outDocs.clear();
    outDocs.reserve(count);

    SplitMix64 masterRng(rules.masterSeed);
    for (cysokl::u32 i = 0; i < count; ++i) {
        const cysokl::u64 charSeed = masterRng.nextU64();
        SplitMix64 rng(charSeed);

        DnaDocument doc;
        char idxBuf[16];
        std::snprintf(idxBuf, sizeof(idxBuf), "%04u", i);
        doc.characterName = rules.namePrefix + idxBuf;
        doc.archetypePackId = pack.packId;
        doc.topologyVersion = pack.baseMesh.topologyVersion;
        doc.seed = charSeed;
        doc.rigProfile = rules.rigProfile;

        const float sBlend = std::clamp(rng.range(rules.stylizeBlendMin, rules.stylizeBlendMax), 0.0f, 1.0f);
        doc.skin.styleMode = rules.styleMode;
        doc.skin.stylizeBlend = sBlend;
        if (!rules.styleMorphName.empty() && sBlend > 0.0f) {
            doc.setStyleWeight(rules.styleMorphName, sBlend);
        }

        doc.bodyIdentityPca.resize(bodyPcaCount);
        for (float& v : doc.bodyIdentityPca) {
            v = rng.range(-rules.bodyPcaRange, rules.bodyPcaRange);
        }
        doc.faceIdentityPca.resize(facePcaCount);
        for (float& v : doc.faceIdentityPca) {
            v = rng.range(-rules.facePcaRange, rules.facePcaRange);
        }

        doc.skin.melanin = std::clamp(rng.range(rules.melaninMin, rules.melaninMax), 0.0f, 1.0f);
        doc.skin.hemoglobin = rng.range(0.15f, 0.55f);
        doc.skin.age = std::clamp(rng.range(rules.ageMin, rules.ageMax), 0.0f, 1.0f);
        doc.skin.freckles = rng.range(0.0f, 0.35f);
        doc.skin.poreScale = rng.range(0.75f, 1.35f);
        doc.skin.oilinessTZone = rng.range(0.20f, 0.65f);

        // Varied natural iris colors
        doc.eyes.irisPrimary = cyskalyr::Vec3{rng.range(0.12f, 0.55f), rng.range(0.22f, 0.52f), rng.range(0.15f, 0.65f)};
        doc.eyes.pupilScale = rng.range(0.25f, 0.38f);
        doc.eyes.limbalRing = rng.range(0.25f, 0.70f);

        if (failed(doc.validate())) {  // rules that are not finite numbers
            outDocs.clear();
            return Status::InvalidArgument;
        }
        outDocs.push_back(std::move(doc));
    }
    return Status::Ok;
}

}  // namespace cydna
