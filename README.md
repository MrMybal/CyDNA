<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="docs/ArchetypePack.md">Character packs</a><br>
      <a href="https://github.com/MrMybal/CyDNA">Repository</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <strong>Parametric characters</strong><br>
      <sub>C++20 · Slang · GLB</sub>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>Library license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>0.1.0</strong></a><br><strong>Source build</strong></p>
    </td>
  </tr>
</table>

<h1 align="center">CyDNA</h1>

**CyDNA** turns a shared character pack and a small set of individual settings into a rigged mesh, skeleton and measurements. It is a C++20 library for character editors, asset pipelines and crowd tools.

> **0.1.0** · The repository includes a calibration character generated in code. Supply your own pack for a detailed character. See the [version notes and limitations](VERSION.md) and the [issue tracker](https://github.com/MrMybal/CyDNA/issues).

## From a character pack to an engine asset

A `.cydnapack` stores the mesh, morph targets, skeleton, skin weights and attachments shared by a family of characters. A `.cydna` document stores one character’s settings. You can vary body proportions and expressions while keeping vertex order and surface attachments consistent.

1. Load a matching pair with `loadArchetypePackFile()` and `loadDnaFile()`.
2. Call `evaluateCharacter()` to apply the morphs and pinned measurements, update normals and fit the skeleton. Check `measurements` and `ignoredSettings` in the result.
3. Write an engine bundle with `exportCyCharBundle()` or a binary glTF file with `exportCharacterGlb()`.

Use centimetres in a left-handed frame with +X forward, +Y right and +Z up. The four material tiles cover the head, body, eyes and mouth.

## Features

- Apply facial and body morphs on the CPU or with the supplied Slang shaders. Drive wrinkle maps from facial expressions.
- Position the eyes and eyelids with `enforceEyeClearance`. Anchor eyelashes, teeth and accessories to mesh triangles.
- Fit clothing and hair with `RbfDeformer`, resolve surface intersections and transfer up to eight skinning influences. A four-influence export keeps the strongest weights and normalizes them.

---

## Installation

Use a C++20 compiler, CMake 3.24 or newer and Ninja. On Windows, start in an x64 Visual Studio developer shell. The core library needs CySkalyr and its CySokl dependency. Build all three with compatible compiler and linkage settings.

## Source, build and required libraries

### Build the core and pack tool

Run these commands from a new parent directory. They put the two dependency packages in one local prefix.

```sh
git clone https://github.com/MrMybal/CySokl.git
git clone https://github.com/MrMybal/CySkalyr.git
git clone https://github.com/MrMybal/CyDNA.git
cmake -S CySokl -B build/sokl -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PWD/deps"
cmake --build build/sokl --target install
cmake -S CySkalyr -B build/skalyr -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/deps" -DCMAKE_INSTALL_PREFIX="$PWD/deps"
cmake --build build/skalyr --target install
cmake -S CyDNA -B build/dna -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$PWD/deps" -DCYDNA_BUILD_TESTS=ON -DCYDNA_BUILD_TOOLS=ON
cmake --build build/dna
ctest --test-dir build/dna --output-on-failure
```

Use Bash or PowerShell for `$PWD`. The measurement test runs without external assets. To inspect an existing pack, run `./build/dna/cydna-pack my.cydnapack` with the path to your pack. A second output path writes a copy with missing morph normals filled in.

### Integrate CyDNA

After `cmake --install build/dna --prefix "$PWD/deps"`, add that prefix to your consumer’s `CMAKE_PREFIX_PATH`.

```cmake
find_package(CyDNA 0.1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyDNA::Core)
```

Set `CYDNA_ENABLE_CYKINE=ON` to build `CyDNA::KineBridge` with an installed CyKine 0.4.0 or newer. The `windows-x64-tests` and `portable-tests` presets enable this bridge and look for installed packages in sibling checkouts.

Set `CYDNA_REFERENCE_PACK_DIR` to a directory of `.cydnapack` files for character-specific tests. Without one, the reference test is skipped. Shader tests run when CMake finds `slangc` through the Slang or Vulkan SDK.

---

## License

CyDNA is distributed under the [MIT License](LICENSE). Keep the copyright and permission notices when redistributing the code.

### Libraries and tools

| Component · source | License · terms | Use and scope |
|---|---|---|
| [CySkalyr 0.12.0+](https://github.com/MrMybal/CySkalyr) | [MIT](https://github.com/MrMybal/CySkalyr/blob/main/LICENSE) | Required vector, matrix and transform operations. |
| [CySokl](https://github.com/MrMybal/CySokl) | [MIT](https://github.com/MrMybal/CySokl/blob/main/LICENSE) | Base types and CPU detection through CySkalyr. |
| [CyKine 0.4.0+](https://github.com/MrMybal/CyKine) | [MIT](https://github.com/MrMybal/CyKine/blob/main/LICENSE) | Optional animation bridge. |
| [Slang 2026.23.1](https://github.com/shader-slang/slang/tree/v2026.23.1) | [Apache-2.0 WITH LLVM-exception](https://github.com/shader-slang/slang/blob/v2026.23.1/LICENSE) | Optional shader compilation checks. |

## References and links

- [Create and validate a character pack](docs/ArchetypePack.md)
- [Character evaluation API](include/cydna/deform/CharacterEvaluator.h)
- [Example with pinned measurements](tests/test_measurements.cpp)
- [Version notes](VERSION.md)
- [Source repository](https://github.com/MrMybal/CyDNA)
- [Issues](https://github.com/MrMybal/CyDNA/issues)
