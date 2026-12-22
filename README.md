# CyDNA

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

The shaders are compiled by the tests when `slangc` is found: set the environment variable `SLANG_DIR` to the folder
of the Slang SDK (the one that holds `bin`), or add `-DCYDNA_SLANG_DIR=<folder>` to the first line. The Vulkan SDK,
which has `slangc`, is found on its own.
