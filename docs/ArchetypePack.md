# Making a character pack

A `.cydnapack` holds what all the characters of a family share: one mesh, the morphs that change it, the
skeleton, the skin weights and the attachments. A character is then a small `.cydna` file of settings.

`buildCalibrationArchetypePack()` makes a pack in code, for the tests: read it as an example. It has no
fingers, no mouth and no detailed face. Check your work on a real character too.

## Real packs to test with

CyDNA does not hold a real character: the files are too heavy for the repository. CyCharStudio makes two from
the Momentum Human Rig (MHR, by Meta, Apache 2.0; keep `LICENSE.MHR.txt` and `NOTICE.txt` with them):

| Pack | Vertices | Triangles | Joints | Morphs | Size |
|---|---|---|---|---|---|
| `mhr_human_lod0` | 196 244 | 382 212 | 127 | 130 | 98 MB |
| `mhr_human_lod1` | 23 960 | 43 732 | 127 | 130 | 13 MB |

`CYDNA_REFERENCE_PACK_DIR` names a folder of packs. Each file becomes a test, `cydna_reference_<file>`, that runs
the whole chain on it. The presets look in `../../CyCharStudio/assets/canonical`; without a pack, the test is
reported as skipped. Put your own pack in a folder and set the variable to check it.

## Rules

Everything is in centimetres: `+X` forward, `+Y` right, `+Z` up, left-handed. The character stands at rest,
feet at `z = 0`.

**Mesh**
- One mesh for all the levels of style. The order of the vertices never changes: characters depend on it. When it
  does change, raise `topologyVersion`.
- Triangles turn so that `cross(b - a, c - a)` points outside.
- A vertex has one UV. Along a UV seam, write the vertex once per side, at the **same position** (within
  0.0001 cm) and with the **same normal**: that is how CyDNA knows the surface goes on. Copies whose normals
  differ by more than 30 degrees stay a hard edge.
- `vertexParts` says what the vertex belongs to; `vertexTiles` picks one of the four materials: head, body, eyes,
  mouth. Each eye is a closed globe of its own part, `EyeLeft` or `EyeRight`.

**Morphs**
- A morph lists the vertices it moves, with their displacement for a weight of 1.
- `id` is `hashName(name)`: FNV-1a, 64 bits, over the UTF-8 name.
- The order of the `BodyIdentity` and `FaceIdentity` morphs is the order of the coefficients in a character. Add
  new ones at the end.
- A morph named `height_scale` makes the body taller. A pinned height (`height_cm`) needs it; other pinned
  measurements need a `MeasurementDefinition`, given with the export options.
- Expressions (`FacsExpression`) take the ARKit names (`jawOpen`, `eyeBlinkLeft`...) when they mean the same
  thing: facial capture and wrinkles find them by name.

- Give each morph its normal deltas: the change of the unit normal for a weight of 1. Without them, the shader
  lights the moved surface as if it were at rest. In C++, call `computeMorphNormalDeltas(pack)` once the pack is
  complete. With another language, let `cydna-pack` do it (below).

**Skeleton**
- A parent comes before its children. `restLocalRotation` is relative to the parent.
- `jointRegressor` places a joint from the vertices around it, so that it follows the morphs:
  `offset + sum(weight * vertex)`. Make the weights of a row sum to 1.
- `skinWeights`: 8 joints per vertex, weights that sum to 1, joint 0 and weight 0 for the unused ones.

**Face**
- `eyeOrbits`: the joint and the part of each eye, the vertices of the edge of each lid, and the least distance
  to keep between lid and eye.
- `wrinkleMappings`: a facial channel, a region, a weight. Use `findFacsChannel("jawOpen")` and
  `findWrinkleRegion("neck")` rather than numbers. The channels are the 52 ARKit names in the order of
  `arkitChannelName()`, then the other expressions of the pack.

`ArchetypePack::validate()` refuses a pack that breaks a rule that can be checked. Saving and loading call it.

## Check and complete a file

`cydna-pack` is built with `CYDNA_BUILD_TOOLS`, which the test presets turn on.

```powershell
cydna-pack my.cydnapack                    # checks the pack and tells what it holds
cydna-pack my.cydnapack my_new.cydnapack   # also adds the normals of the morphs that have none
```

The normals make a pack about 60 % larger. `evaluateMorphsCpu()`, `CyDnaMorphEval.slang` and the expressions of an
exported GLB use them; `evaluateCharacter()` computes the exact normals from the triangles. They are an
approximation: on the MHR body, with 40 morphs at once and the mouth open, 0.9 degree off on average instead of
4.4, but still wrong in tight folds such as the corners of the lips.

## The file, version 1

For tools that are not written in C++. Little-endian, no padding. `string` is a `u32` size, then UTF-8 bytes;
`list<T>` is a `u32` count, then the items.

| Content | Layout |
|---|---|
| Header | `"CYDNAPCK"`, `u32` version = 1, `u32` flags = 0 |
| Pack | `u64` hash of the name, `string` name |
| Mesh | `u32` topology version, `string` topology name, `u32` N, N `float3` positions, N `float3` normals, N `float2` UVs, N `u8` parts, N `u8` tiles, `list<u32>` triangle corners |
| Morphs | list of: `u64` id, `string` name, `u8` category, `u32` M, `u8` has normals, M `u32` vertices, M `float3` displacements, M `float3` normal deltas if any |
| Joints | list of: `string` name, `i32` parent (-1: none), `float4` rotation `x y z w` |
| Regressor | list of: `u32` joint, `float3` offset, `u32` K, K `u32` vertices, K `float` weights |
| Skin | `u32` N (or 0), N times: 8 `u16` joints, 8 `float` weights |
| Eyes | list of: `u32` joint, `u8` part, `float` clearance, `list<u32>` upper lid, `list<u32>` lower lid |
| Anchors | list of: `u64` id, `string` name, `u32` triangle, `float` u, `float` v, `float` offset |
| Wrinkles | list of: `u32` channel, `u32` region, `float` weight |
| End | `u64` FNV-1a hash of all the bytes before it |
