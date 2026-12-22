# Créer un pack de personnage

Un `.cydnapack` contient ce que partagent tous les personnages d'une famille : un maillage, les morphs qui le
modifient, le squelette, les poids de peau et les points d'attache. Un personnage est ensuite un petit fichier
`.cydna` de réglages.

`buildCalibrationArchetypePack()` crée un pack en code, pour les tests : c'est un exemple à lire. Il n'a ni doigts,
ni bouche, ni visage détaillé. Vérifiez aussi votre travail sur un vrai personnage.

## De vrais packs pour tester

CyDNA ne contient pas de vrai personnage : les fichiers sont trop lourds pour le dépôt. CyCharStudio en crée deux à
partir de Momentum Human Rig (MHR, de Meta, Apache 2.0 ; gardez `LICENSE.MHR.txt` et `NOTICE.txt` avec eux) :

| Pack | Sommets | Triangles | Os | Morphs | Taille |
|---|---|---|---|---|---|
| `mhr_human_lod0` | 196 244 | 382 212 | 127 | 130 | 98 Mo |
| `mhr_human_lod1` | 23 960 | 43 732 | 127 | 130 | 13 Mo |

`CYDNA_REFERENCE_PACK_DIR` désigne un dossier de packs. Chaque fichier devient un test, `cydna_reference_<fichier>`,
qui déroule toute la chaîne dessus. Les préréglages cherchent dans `../../CyCharStudio/assets/canonical` ; sans pack,
le test est signalé comme sauté. Pour contrôler votre pack, mettez-le dans un dossier et indiquez ce dossier.

## Règles

Tout est en centimètres : `+X` avant, `+Y` droite, `+Z` haut, main gauche. Le personnage est debout, au repos, les
pieds à `z = 0`.

**Maillage**
- Un seul maillage pour tous les niveaux de style. L'ordre des sommets ne change jamais : les personnages en
  dépendent. S'il change quand même, augmentez `topologyVersion`.
- Les triangles tournent de sorte que `cross(b - a, c - a)` pointe vers l'extérieur.
- Un sommet a une seule coordonnée UV. Le long d'une couture UV, écrivez le sommet une fois par côté, à la **même
  position** (à 0,0001 cm près) et avec la **même normale** : c'est ainsi que CyDNA sait que la surface continue.
  Des copies dont les normales s'écartent de plus de 30 degrés restent une arête vive.
- `vertexParts` dit à quoi appartient le sommet ; `vertexTiles` choisit l'un des quatre matériaux : tête, corps, yeux,
  bouche. Chaque œil est un globe fermé, dans sa propre partie, `EyeLeft` ou `EyeRight`.

**Morphs**
- Un morph liste les sommets qu'il déplace, avec leur déplacement pour un poids de 1.
- `id` vaut `hashName(name)` : FNV-1a, 64 bits, sur le nom en UTF-8.
- L'ordre des morphs `BodyIdentity` et `FaceIdentity` est celui des coefficients d'un personnage. Ajoutez les
  nouveaux à la fin.
- Un morph nommé `height_scale` grandit le corps. Une taille imposée (`height_cm`) en a besoin ; les autres mesures
  imposées demandent une `MeasurementDefinition`, donnée avec les options d'export.
- Les expressions (`FacsExpression`) prennent les noms ARKit (`jawOpen`, `eyeBlinkLeft`...) quand elles veulent dire
  la même chose : la capture faciale et les rides les retrouvent par leur nom.

- Donnez à chaque morph ses deltas de normales : le changement de la normale unitaire pour un poids de 1. Sans
  eux, le shader éclaire la surface déplacée comme si elle était au repos. En C++, appelez
  `computeMorphNormalDeltas(pack)` une fois le pack complet. Avec un autre langage, laissez faire `cydna-pack` (plus bas).

**Squelette**
- Un parent vient avant ses enfants. `restLocalRotation` est relative au parent.
- `jointRegressor` place un os d'après les sommets qui l'entourent, pour qu'il suive les morphs :
  `offset + somme(poids * sommet)`. Les poids d'une ligne doivent avoir une somme de 1.
- `skinWeights` : 8 os par sommet, des poids dont la somme vaut 1, os 0 et poids 0 pour les places libres.

**Visage**
- `eyeOrbits` : l'os et la partie de chaque œil, les sommets du bord de chaque paupière, et la distance minimale à
  garder entre la paupière et l'œil.
- `wrinkleMappings` : un canal du visage, une zone, un poids. Utilisez `findFacsChannel("jawOpen")` et
  `findWrinkleRegion("neck")` plutôt que des numéros. Les canaux sont les 52 noms ARKit, dans l'ordre de
  `arkitChannelName()`, puis les autres expressions du pack.

`ArchetypePack::validate()` refuse un pack qui enfreint une règle vérifiable. L'enregistrement et la lecture
l'appellent.

## Vérifier et compléter un fichier

`cydna-pack` se construit avec `CYDNA_BUILD_TOOLS`, que les préréglages de test activent.

```powershell
cydna-pack mon.cydnapack                       # vérifie le pack et dit ce qu'il contient
cydna-pack mon.cydnapack mon_nouveau.cydnapack # ajoute aussi les normales des morphs qui n'en ont pas
```

Les normales grossissent un pack d'environ 60 %. `evaluateMorphsCpu()`, `CyDnaMorphEval.slang` et les expressions d'un
GLB exporté s'en servent ; `evaluateCharacter()` calcule les normales exactes à partir des triangles. C'est une
approximation : sur le corps MHR, avec 40 morphs à la fois et la bouche ouverte, 0,9 degré d'écart en moyenne au lieu
de 4,4, mais encore faux dans les plis serrés comme les coins des lèvres.

## Le fichier, version 1

Pour les outils qui ne sont pas écrits en C++. Petit-boutiste, sans remplissage. `string` : une taille `u32`, puis les
octets UTF-8 ; `list<T>` : un nombre `u32`, puis les éléments.

| Contenu | Disposition |
|---|---|
| En-tête | `"CYDNAPCK"`, `u32` version = 1, `u32` drapeaux = 0 |
| Pack | `u64` empreinte du nom, `string` nom |
| Maillage | `u32` version de topologie, `string` nom de topologie, `u32` N, N `float3` positions, N `float3` normales, N `float2` UV, N `u8` parties, N `u8` tuiles, `list<u32>` coins des triangles |
| Morphs | liste de : `u64` id, `string` nom, `u8` catégorie, `u32` M, `u8` avec normales, M `u32` sommets, M `float3` déplacements, M `float3` deltas de normales s'il y en a |
| Os | liste de : `string` nom, `i32` parent (-1 : aucun), `float4` rotation `x y z w` |
| Régression | liste de : `u32` os, `float3` décalage, `u32` K, K `u32` sommets, K `float` poids |
| Peau | `u32` N (ou 0), N fois : 8 `u16` os, 8 `float` poids |
| Yeux | liste de : `u32` os, `u8` partie, `float` distance, `list<u32>` paupière du haut, `list<u32>` paupière du bas |
| Ancres | liste de : `u64` id, `string` nom, `u32` triangle, `float` u, `float` v, `float` décalage |
| Rides | liste de : `u32` canal, `u32` zone, `float` poids |
| Fin | `u64` empreinte FNV-1a de tous les octets qui précèdent |
