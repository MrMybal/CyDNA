# CyDNA

C++20 and Slang parametric character library (**realistic and stylized**) for the **Cyngine** ecosystem (`CyKine`, `Cyveyl`, `CyBSSRDF`, `CyCharStudio`).

* **License**: [MIT](LICENSE)
* **Coordinate frame**: `+X` forward, `+Y` right, `+Z` up, left-handed, `1 unit = 1 cm`
* **Core dependency**: `CySkalyr` (and `CySokl`) only

## Build & Test

```powershell
cmake --preset windows-x64-tests -DCYDNA_SLANG_DIR="../../Shaderixel/external/slang"
cmake --build --preset windows-x64-tests
ctest --preset windows-x64-tests
```
