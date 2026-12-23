# CyDNA

[English](README.md) · [Français](README.fr.md) · [GitHub](https://github.com/MrMybal/CyDNA) · [0.1.0](VERSION.fr.md)

Bibliothèque C++20 et Slang de personnages paramétriques unifiés (**réaliste et stylisé**) pour l'écosystème **Cyngine** (`CyKine`, `Cyveyl`, `CyBSSRDF`, `CyCharStudio`).

* **Licence** : [MIT](LICENSE)
* **Repère Cyngine** : `+X` avant, `+Y` droite, `+Z` haut, main gauche, `1 unité = 1 cm`
* **Dépendance cœur** : uniquement `CySkalyr` (et `CySokl`) — zéro dépendance graphique ou Python dans `CyDNA::Core`

## Fonctionnalités (v0.1.0 — Jalon 1)

* **Format binaire `.cydna` (8–40 Ko)** et `.cydnapack` versionnés avec contrôle d'intégrité 64 bits.
* **Topologie canonique multi-parties** (4 tiles UV : Tête, Corps, Yeux, Bouche) supportant à la fois les styles réalistes (`CyBSSRDF`) et stylisés (Cinéma / Fortnite).
* **Évaluateur de morphs CPU & GPU Slang** (`CyDnaMorphEval.slang`) groupé en CSR par sommet, plus solveur de **Wrinkle Maps dynamiques** (`CyDnaWrinkleEval.slang`).
* **Joint Regressor** : recalcule automatiquement les positions d'os, les poses locales/modèle et les matrices `InverseBind`, avec protection anti-pénétration œil/paupière (`enforceEyeClearance`).
* **Mesures imposées** (`applyPinnedMeasurements`) : une taille demandée est la taille obtenue. `evaluateCharacter` enchaîne tout, du document au personnage.
* **Ancrage barycentrique** (`SurfaceAttachment`) pour cils, sourcils, dents et accessoires.
* **RBF Garment/Groom Transfer** (`RbfDeformer`) + anti-interpénétration (`pushOutsideSurface`) + transfert de skinning barycentrique jusqu'à 8 influences.

## Compilation et tests

```powershell
cmake --preset windows-x64-tests
cmake --build --preset windows-x64-tests
ctest --preset windows-x64-tests
```

Les tests passent aussi par les vrais personnages trouvés dans `CYDNA_REFERENCE_PACK_DIR` ; les préréglages cherchent
ceux de CyCharStudio, et sans eux ces tests sont sautés.

Les tests compilent les shaders quand `slangc` est trouvé : donnez à la variable d'environnement `SLANG_DIR` le dossier
du SDK Slang (celui qui contient `bin`), ou ajoutez `-DCYDNA_SLANG_DIR=<dossier>` à la première ligne. Le SDK Vulkan,
qui contient `slangc`, est trouvé tout seul.

## Utilisation

`loadArchetypePackFile()` et `loadDnaFile()` lisent un pack et un personnage, `evaluateCharacter()` donne sa surface,
son squelette et ses mesures, `exportCyCharBundle()` écrit les fichiers pour un moteur.

* [docs/ArchetypePack.fr.md](docs/ArchetypePack.fr.md) : créer un pack, le vérifier avec `cydna-pack`, disposition du fichier.
* [VERSION.fr.md](VERSION.fr.md) : ce qui change d'une version à l'autre.
