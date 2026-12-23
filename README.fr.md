<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="docs/ArchetypePack.fr.md">Packs de personnages</a><br>
      <a href="https://github.com/MrMybal/CyDNA">Dépôt GitHub</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle">
      <strong>Personnages paramétriques</strong><br>
      <sub>C++20 · Slang · GLB</sub>
    </td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de la bibliothèque</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.1.0</strong></a><br><strong>À compiler</strong></p>
    </td>
  </tr>
</table>

<h1 align="center">CyDNA</h1>

**CyDNA** associe un pack de personnages à des réglages individuels pour produire un maillage prêt à animer, un squelette et des mensurations. Cette bibliothèque C++20 s’adresse aux développeurs d’éditeurs de personnages, d’outils de production 3D et de systèmes de foule.

> **0.1.0** · Le dépôt fournit un personnage de calibration généré par le code. Utilisez votre propre pack pour un personnage détaillé. Consultez les [notes de version et limites](VERSION.fr.md) et le [suivi des problèmes](https://github.com/MrMybal/CyDNA/issues).

## Du pack de personnages à l’export

Un fichier `.cydnapack` regroupe le maillage, les morphes, le squelette, les poids de skinning et les ancrages d’une famille de personnages. Le document `.cydna` contient les réglages d’un individu. Les proportions et les expressions peuvent ainsi varier tout en conservant l’ordre des sommets et les ancrages de surface.

1. Chargez deux fichiers compatibles avec `loadArchetypePackFile()` et `loadDnaFile()`.
2. Appelez `evaluateCharacter()` pour appliquer les morphes et les mensurations imposées, mettre à jour les normales et ajuster le squelette. Vérifiez les champs `measurements` et `ignoredSettings` du résultat.
3. Créez un ensemble de fichiers pour le moteur avec `exportCyCharBundle()` ou un fichier glTF binaire avec `exportCharacterGlb()`.

Travaillez en centimètres dans un repère main gauche, avec +X vers l’avant, +Y vers la droite et +Z vers le haut. Les quatre tuiles de matériaux couvrent la tête, le corps, les yeux et la bouche.

## Fonctionnalités

- Appliquez les morphes du visage et du corps sur CPU ou avec les shaders Slang fournis. Les expressions du visage pilotent les cartes de rides.
- Ajustez les yeux et les paupières avec `enforceEyeClearance`. Ancrez les cils, les dents et les accessoires aux triangles du maillage.
- Adaptez les vêtements et les cheveux avec `RbfDeformer`, corrigez les intersections et transférez jusqu’à huit influences par sommet. L’export à quatre influences conserve les poids les plus forts et les normalise.

---

## Installation

Utilisez un compilateur C++20, CMake 3.24 ou plus récent et Ninja. Sous Windows, ouvrez un terminal développeur Visual Studio x64. Le cœur utilise CySkalyr et sa dépendance CySokl. Compilez les trois bibliothèques avec des réglages compatibles de compilateur et de liaison.

## Sources, compilation et bibliothèques nécessaires

### Compiler le cœur et l’outil de gestion des packs

Depuis un dossier parent vide, exécutez les commandes suivantes pour installer les deux dépendances dans un même dossier local.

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

Utilisez Bash ou PowerShell pour disposer de `$PWD`. Le test des mensurations fonctionne sans ressource externe. Pour examiner un pack existant, lancez `./build/dna/cydna-pack my.cydnapack` en indiquant son chemin. Ajoutez un deuxième chemin pour écrire une copie dont les normales de morphes manquantes seront calculées.

### Intégrer CyDNA

Après `cmake --install build/dna --prefix "$PWD/deps"`, ajoutez ce préfixe au `CMAKE_PREFIX_PATH` de votre projet.

```cmake
find_package(CyDNA 0.1 CONFIG REQUIRED)
target_link_libraries(my_app PRIVATE CyDNA::Core)
```

Activez `CYDNA_ENABLE_CYKINE=ON` pour compiler `CyDNA::KineBridge` avec une installation de CyKine 0.4.0 ou ultérieure. Les préréglages `windows-x64-tests` et `portable-tests` activent cette passerelle et cherchent les paquets installés dans les dépôts voisins.

Indiquez dans `CYDNA_REFERENCE_PACK_DIR` un dossier de fichiers `.cydnapack` pour tester des personnages réels. Sans pack, le test de référence est ignoré. Les tests de shaders s’exécutent quand CMake trouve `slangc` dans le SDK Slang ou Vulkan.

---

## Licence

CyDNA est distribué sous [licence MIT](LICENSE). Conservez les mentions de copyright et d’autorisation lors de la redistribution du code.

### Bibliothèques et outils

| Composant · source | Licence · texte | Rôle et périmètre |
|---|---|---|
| [CySkalyr 0.12.0+](https://github.com/MrMybal/CySkalyr) | [MIT](https://github.com/MrMybal/CySkalyr/blob/main/LICENSE) | Vecteurs, matrices et transformations indispensables. |
| [CySokl](https://github.com/MrMybal/CySokl) | [MIT](https://github.com/MrMybal/CySokl/blob/main/LICENSE) | Types de base et détection du processeur via CySkalyr. |
| [CyKine 0.4.0+](https://github.com/MrMybal/CyKine) | [MIT](https://github.com/MrMybal/CyKine/blob/main/LICENSE) | Passerelle d’animation facultative. |
| [Slang 2026.23.1](https://github.com/shader-slang/slang/tree/v2026.23.1) | [Apache-2.0 WITH LLVM-exception](https://github.com/shader-slang/slang/blob/v2026.23.1/LICENSE) | Contrôle facultatif de la compilation des shaders. |

## Références et liens

- [Créer et vérifier un pack de personnages](docs/ArchetypePack.fr.md)
- [API d’évaluation du personnage](include/cydna/deform/CharacterEvaluator.h)
- [Exemple de mensurations imposées](tests/test_measurements.cpp)
- [Notes de version](VERSION.fr.md)
- [Dépôt GitHub](https://github.com/MrMybal/CyDNA)
- [Issues](https://github.com/MrMybal/CyDNA/issues)
