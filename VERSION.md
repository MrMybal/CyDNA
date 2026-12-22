# CyDNA — Versions

## Unreleased: corrections of the audit of 2026-12-22

The formats `.cydna` and `.cydnapack` do not change: every sound file made before is still read, and does not need to be made again, apart from a calibration pack saved to a file (B1). GLB files exported before keep their defects until they are exported again. What can change in your program is marked **→**.

- **A1. The project is under Git.** History, `.gitignore`, version notes and a CI workflow. `imgui.ini`, written by a tool started from this folder, is no longer kept.
- **B1. Wrinkles follow the right expression.** The bridge to CyKine matches facial channels and wrinkle regions by name. → The channels are the 52 of ARKit in the order of CyKine, then those of the pack (`FacialChannels.h`); the calibration pack had another order. Look for a channel with `findFacsChannel()`, not by number.
- **B2. The GLB keeps the rest rotations of the joints.** → Each joint has a `rotation`, and its `translation` is in the frame of its parent.
- **B3. No more line of light along the UV seams.** → Normals change along the seams. `recomputeVertexNormals(mesh, positions, normals)` is new; the version without a mesh does not know the seams.
- **B4. Damaged packs and characters are refused.** `validate()` checks every field that the exports, the evaluators and the shaders use. → `exportCharacterGlb()` validates the pack it is given.
- **B5. Exports to 4 influences keep the strongest ones, with a sum of 1.** `strongestInfluences()` is new. → Influences are written strongest first.
- **O1. Garments fit a detailed body in a fraction of a second** (17.8 s → 0.17 s for 20 000 vertices on 40 000 triangles), with the same result.
- **A2. Tests on real characters** (`CYDNA_REFERENCE_PACK_DIR`), and a guide to make a pack: [docs/ArchetypePack.md](docs/ArchetypePack.md).
- **A3. Pinned measurements are applied.** `evaluateCharacter()` and `applyPinnedMeasurements()` are new. → `exportCyCharBundle()` gives the pinned height, and tells in its result which measurements it could not reach.
- **B6. Exported files are readable whatever the language of the program.**
- **B7. Eyes turn around the middle of the globe.** → The eye joints move by up to 0.5 mm, and the lids are no longer pushed for nothing.
- **B8. Normals follow the morphs.** `computeMorphNormalDeltas()` and the tool `cydna-pack` are new. → A pack without normal deltas works as before, and `GpuMorphBuffer::morphsWithoutNormals` tells it; the expressions of a GLB have `NORMAL` when the pack does.
- **B9. 16-bit skin weights sum to exactly 65535.**
- **B10. A character is not applied to the wrong pack.** → `TopologyMismatch` when both have an identifier and they differ. `findIgnoredSettings()` lists what a pack does not know.
- **B11. A damaged file cannot take the memory of the machine, and saving never damages the old file.** Saving needs the right to create a file in the folder.
- **B12.** Exact bounds in the GLB, control characters escaped in names, equal weights always in the same order, no personal path in the README.

## 0.1.0 (2026-12-21)

First milestone: `.cydna` and `.cydnapack` files, multi-part topology, morphs on the CPU and the GPU, joint regressor, surface anchors, RBF garment transfer, GLB and `.cychar` export, crowds, optional bridge to CyKine 0.4.
