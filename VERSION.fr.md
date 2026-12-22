# CyDNA — Versions

## Non publié : corrections de l'audit du 22 décembre 2026

Les formats `.cydna` et `.cydnapack` ne changent pas : tous les anciens fichiers en bon état se lisent encore et ne sont pas à refaire, sauf un pack de calibration enregistré dans un fichier (B1). Les GLB déjà exportés gardent leurs défauts jusqu'au prochain export. Ce qui peut changer dans votre programme est marqué **→**.

- **A1. Le projet est sous Git.** Historique, `.gitignore`, notes de version et intégration continue. `imgui.ini`, écrit par un outil lancé depuis ce dossier, n'est plus conservé.
- **B1. Les rides suivent la bonne expression.** Le pont vers CyKine relie les canaux du visage et les zones de rides par leur nom. → Les canaux sont les 52 d'ARKit dans l'ordre de CyKine, puis ceux du pack (`FacialChannels.h`) ; le pack de calibration avait un autre ordre. Cherchez un canal avec `findFacsChannel()`, pas par son numéro.
- **B2. Le GLB garde les rotations de repos des os.** → Chaque os a une `rotation`, et sa `translation` est dans le repère de son parent.
- **B3. Plus de ligne de lumière le long des coutures UV.** → Les normales changent le long des coutures. `recomputeVertexNormals(mesh, positions, normals)` est nouvelle ; la version sans maillage ne connaît pas les coutures.
- **B4. Les packs et personnages abîmés sont refusés.** `validate()` contrôle tous les champs dont se servent les exports, les évaluateurs et les shaders. → `exportCharacterGlb()` valide le pack reçu.
- **B5. Les exports à 4 influences gardent les plus fortes, avec une somme de 1.** `strongestInfluences()` est nouvelle. → Les influences sont écrites de la plus forte à la plus faible.
- **O1. Un vêtement s'ajuste sur un corps détaillé en une fraction de seconde** (17,8 s → 0,17 s pour 20 000 sommets sur 40 000 triangles), avec le même résultat.
- **A2. Des tests sur de vrais personnages** (`CYDNA_REFERENCE_PACK_DIR`), et un guide pour créer un pack : [docs/ArchetypePack.fr.md](docs/ArchetypePack.fr.md).
- **A3. Les mesures imposées sont appliquées.** `evaluateCharacter()` et `applyPinnedMeasurements()` sont nouvelles. → `exportCyCharBundle()` donne la taille imposée, et dit dans son résultat quelles mesures il n'a pas pu atteindre.
- **B6. Les fichiers exportés sont lisibles quelle que soit la langue du programme.**
- **B7. Les yeux tournent autour du milieu du globe.** → Les os des yeux bougent de 0,5 mm au plus, et les paupières ne sont plus poussées pour rien.
- **B8. Les normales suivent les morphs.** `computeMorphNormalDeltas()` et l'outil `cydna-pack` sont nouveaux. → Un pack sans deltas de normales marche comme avant, et `GpuMorphBuffer::morphsWithoutNormals` le signale ; les expressions d'un GLB ont `NORMAL` quand le pack en a.
- **B9. Les poids sur 16 bits ont une somme d'exactement 65535.**
- **B10. Un personnage n'est pas appliqué au mauvais pack.** → `TopologyMismatch` quand les deux ont un identifiant et qu'ils diffèrent. `findIgnoredSettings()` donne la liste de ce qu'un pack ne connaît pas.
- **B11. Un fichier abîmé ne peut plus prendre la mémoire de la machine, et la sauvegarde n'abîme jamais l'ancien fichier.** Sauvegarder demande le droit de créer un fichier dans le dossier.
- **B12.** Bornes exactes dans le GLB, caractères de contrôle échappés dans les noms, poids égaux toujours dans le même ordre, plus de chemin personnel dans le README.

## 0.1.0 (21 décembre 2026)

Premier jalon : fichiers `.cydna` et `.cydnapack`, topologie en plusieurs parties, morphs sur processeur et carte graphique, position des os recalculée, ancres de surface, transfert de vêtements par RBF, export GLB et `.cychar`, foules, pont facultatif vers CyKine 0.4.
