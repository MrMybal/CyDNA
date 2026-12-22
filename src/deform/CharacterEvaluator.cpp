// CyDNA — From a document to a character: every step, in the right order.
// Copyright (c) 2026 MrMybal CyberAlien — MIT License.
#include "cydna/deform/CharacterEvaluator.h"

namespace cydna {

Status evaluateCharacter(const ArchetypePack& pack, const DnaDocument& doc, EvaluatedCharacter& outCharacter,
                         std::span<const MeasurementDefinition> measurements) {
    EvaluatedCharacter& c = outCharacter;
    c.morphWeights.resize(pack.morphDeltas.size());
    c.positions.resize(pack.baseMesh.vertexCount());
    c.normals.resize(pack.baseMesh.vertexCount());

    Status st = resolveDocumentMorphWeights(pack, doc, c.morphWeights);
    if (failed(st)) return st;
    c.ignoredSettings = findIgnoredSettings(pack, doc);
    st = applyPinnedMeasurements(pack, doc, measurements, c.morphWeights, c.measurements);
    if (failed(st)) return st;
    st = evaluateMorphsCpu(pack, c.morphWeights, c.positions, {}, 0.0f);
    if (failed(st)) return st;
    st = enforceEyeClearance(pack, c.positions, c.rig.eyeOrbits);
    if (failed(st)) return st;
    st = recomputeVertexNormals(pack.baseMesh, c.positions, c.normals);
    if (failed(st)) return st;
    return evaluateJointRegressor(pack, c.positions, c.rig);
}

}  // namespace cydna
