# CyDNA

[English](README.md) · [Français](README.fr.md) · [GitHub](https://github.com/MrMybal/CyDNA) · [0.1.0](VERSION.md)

C++20 and Slang parametric character library (**realistic and stylized**) for the **Cyngine** ecosystem (`CyKine`, `Cyveyl`, `CyBSSRDF`, `CyCharStudio`).

* **License**: [MIT](LICENSE)
* **Coordinate frame**: `+X` forward, `+Y` right, `+Z` up, left-handed, `1 unit = 1 cm`
* **Core dependency**: `CySkalyr` (and `CySokl`) only

## Build & Test

```powershell
cmake --preset windows-x64-tests
cmake --build --preset windows-x64-tests
ctest --preset windows-x64-tests
```

The tests also go through the real characters found in `CYDNA_REFERENCE_PACK_DIR`; the presets look for those of
CyCharStudio, and without them these tests are skipped.

The shaders are compiled by the tests when `slangc` is found: set the environment variable `SLANG_DIR` to the folder
of the Slang SDK (the one that holds `bin`), or add `-DCYDNA_SLANG_DIR=<folder>` to the first line. The Vulkan SDK,
which has `slangc`, is found on its own.

## Use

`loadArchetypePackFile()` and `loadDnaFile()` read a pack and a character, `evaluateCharacter()` gives its surface, its
skeleton and its measurements, `exportCyCharBundle()` writes the files for an engine.

* [docs/ArchetypePack.md](docs/ArchetypePack.md): make a pack, check it with `cydna-pack`, layout of the file.
* [VERSION.md](VERSION.md): what changes from one version to the next.
