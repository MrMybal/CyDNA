// CyDNA — Skin weights that are hard to reduce, for every place that writes 4 or 8 influences.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#pragma once

#include "Check.h"

#include "cydna/CyDNA.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <utility>
#include <vector>

namespace testsupport {

struct SkinCase {
    const char* name;
    cydna::SkinInfluence8 skin;
    std::map<unsigned, float> kept4;  // joint -> weight, worked out by hand
    std::map<unsigned, float> kept8;
};

inline std::vector<SkinCase> skinCases() {
    const float e = 0.125f, q = 0.25f;
    return {
        {"eight equal weights", {{7, 6, 5, 4, 3, 2, 1, 0}, {e, e, e, e, e, e, e, e}},
         {{0, q}, {1, q}, {2, q}, {3, q}},
         {{0, e}, {1, e}, {2, e}, {3, e}, {4, e}, {5, e}, {6, e}, {7, e}}},
        {"the strongest are the last", {{1, 2, 3, 4, 5, 6, 7, 8}, {0.0f, 0.05f, 0.05f, 0.1f, 0.1f, 0.2f, 0.2f, 0.3f}},
         {{8, 0.375f}, {7, 0.25f}, {6, 0.25f}, {4, 0.125f}},
         {{2, 0.05f}, {3, 0.05f}, {4, 0.1f}, {5, 0.1f}, {6, 0.2f}, {7, 0.2f}, {8, 0.3f}}},
        {"one joint in two slots", {{9, 1, 2, 3, 9, 4, 0, 0}, {0.15f, 0.2f, 0.2f, 0.17f, 0.15f, 0.13f, 0.0f, 0.0f}},
         {{9, 0.3f / 0.87f}, {1, 0.2f / 0.87f}, {2, 0.2f / 0.87f}, {3, 0.17f / 0.87f}},
         {{9, 0.3f}, {1, 0.2f}, {2, 0.2f}, {3, 0.17f}, {4, 0.13f}}},
        {"a sum of one half", {{3, 5, 0, 0, 0, 0, 0, 0}, {0.3f, 0.2f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f}},
         {{3, 0.6f}, {5, 0.4f}},
         {{3, 0.6f}, {5, 0.4f}}},
        {"no weight at all", {{4, 5, 6, 7, 8, 9, 10, 11}, {}}, {{0, 1.0f}}, {{0, 1.0f}}},
    };
}

/// `got` lists the joints and the weights written for one vertex, strongest first.
inline void checkSkin(const SkinCase& c, const std::vector<std::pair<unsigned, float>>& got, float tolerance) {
    const std::map<unsigned, float>& want = got.size() == 4u ? c.kept4 : c.kept8;
    float sum = 0.0f, previous = 2.0f;
    std::size_t used = 0u;
    for (const auto& [joint, weight] : got) {
        sum += weight;
        CHECK_MSG(weight <= previous + tolerance, "%s, %zu influences: not in order", c.name, got.size());
        previous = weight;
        if (weight == 0.0f) {
            CHECK_MSG(joint == 0u, "%s: unused influence on joint %u", c.name, joint);
            continue;
        }
        ++used;
        const auto w = want.find(joint);
        CHECK_MSG(w != want.end() && std::abs(w->second - weight) <= tolerance,
                  "%s, %zu influences: joint %u has %.5f, expected %.5f", c.name, got.size(), joint, weight,
                  w != want.end() ? w->second : 0.0f);
    }
    CHECK_MSG(std::abs(sum - 1.0f) <= tolerance, "%s, %zu influences: the sum is %.5f", c.name, got.size(), sum);
    CHECK_MSG(used == want.size(), "%s, %zu influences: %zu joints, expected %zu", c.name, got.size(), used, want.size());
}

}  // namespace testsupport
