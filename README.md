# Swell Spatial — 0.1.0

Redimensionne l'image stéréo : deux potards, et un écran qui montre ce que le signal devient.
VST3 et Standalone (Windows, macOS), AU (macOS). Aucune latence.

## Commandes

- **Largeur** (0–200 %) ouvre ou referme l'image. 0 % = mono, 100 % = inchangé,
  200 % = côtés doublés. Au-delà de 100 %, une source mono s'ouvre aussi.
- **Profondeur** (0–100 %) recule le son : premières réflexions courtes (11 à 44 ms),
  un peu moins d'aigus, son direct légèrement en retrait. Ce n'est pas une reverb :
  la queue s'éteint en moins de 250 ms.
- **Mono** écoute la sortie en mono, pour vérifier ce qui reste sur un téléphone.
- **Bypass** restitue l'entrée à l'identique, avec un fondu de quelques millisecondes.
- **< Preset >** charge un point de départ (voir plus bas).
- Double-clic sur un potard : Largeur 100 %, Profondeur 0 %.

## Première ouverture et réglages

- **Visite guidée** : à la première ouverture sur une machine, cinq étapes présentent
  l'écran, les deux potards, les presets et le garde-fou mono. « Passer » la ferme ;
  elle ne revient plus toute seule.
- **Interface** « navy » commune à la gamme Swell (repère 16:9 de 1040 × 585,
  `Source/SwellNavyUi.h`) : le champ stéréo occupe le haut ; en bas, le grand potard
  Largeur, Profondeur (valeur au survol), l'écoute Mono, le garde-fou mono, les niveaux
  et le bouton marche (allumé = l'effet travaille, éteint = Bypass).
- **Réglages** (roue crantée, dans l'en-tête) : couleur d'accent (Cyan par défaut,
  Rose, Lavande, Ambre, Menthe, Bleu), taille de l'interface, version, licence, et
  « Revoir la visite ».
- **Taille** : 75, 100 ou 125 % (bouton à quatre coins dans l'en-tête, ou Réglages) ;
  un niveau trop grand pour l'écran est grisé. La taille et la couleur sont
  mémorisées par machine, pas par session.

## Presets

Des points de départ par type de source. Un preset règle Largeur et Profondeur,
jamais Mono ni Bypass ; une étoile apparaît dès qu'un potard a bougé depuis.

| Preset | Largeur | Profondeur | Intention |
| --- | --- | --- | --- |
| Neutre | 100 % | 0 % | Rien ne change |
| Voix lead | 110 % | 8 % | Devant et au centre, juste un peu d'air |
| Harmonies | 165 % | 35 % | Larges, derrière la voix principale |
| Ad-libs | 180 % | 22 % | Sur les côtés, le centre reste au lead |
| Guitare | 140 % | 18 % | Ouverte, légèrement en retrait |
| Piano | 150 % | 14 % | Large, proche |
| Pad | 190 % | 55 % | Très large, au fond |
| Bus mélodies | 135 % | 12 % | Mélodies ouvertes autour de la voix |
| Bus batterie | 115 % | 10 % | Un peu d'ouverture, le kick reste au centre |
| Basse / 808 | 40 % | 0 % | Resserré, sans réflexions |
| Master | 108 % | 0 % | Retouche légère |

Le choix du preset est sauvegardé avec la session, et exposé au DAW comme programme.

À l'ouverture, les réglages sont neutres : le plugin ne change rien tant qu'on n'a rien tourné.

## Ce que le traitement garantit

- **Compatible mono.** La largeur n'ajoute et ne retire que du « side » : la somme
  L + R reste celle de l'entrée. La profondeur, elle, ajoute de vraies réflexions,
  qui colorent légèrement le mono comme le ferait une pièce.
- **Le bas reste au centre.** Sous 120 Hz, les côtés ne sont jamais amplifiés et ne
  reçoivent aucune réflexion. Ce n'est pas un réglage.
- **Niveau constant.** Un gain automatique lent (±6 dB au plus) maintient le niveau
  de sortie égal à celui de l'entrée : élargir ne rend pas le son plus fort, et le
  Bypass compare à volume égal. Il se fige sous −70 dB.

## Écran

Vue de dessus, l'auditeur en bas. L'angle montre où le son se place entre gauche et
droite ; au-delà de Gauche et de Droite (zones « trop large »), le signal est hors phase. La forme colorée et les points
viennent du vrai signal de sortie, le pointillé gris du signal d'entrée. L'arc coloré
de l'anneau suit Largeur. L'éloignement de la forme et les fronts derrière elle
suivent le potard Profondeur : ils illustrent le réglage, ils ne sont pas mesurés.

**Le repère mono** lit la corrélation de la sortie et la dit en mots : « Compatible mono »
(vert, corrélation ≥ 0,25), « Très large : vérifie en mono » (ambre, entre 0 et 0,25),
« Attention : perte en mono » (rouge, négative). La barre « Mono » en bas montre la même
mesure : à droite du trait le son tient, à gauche il se perd. Les niveaux Entrée / Sortie
sont des crêtes échantillonnées, pas des true peaks.

Chaque potard et bouton a une info-bulle qui explique à quoi il sert.

## Pistes

Entrée stéréo ou mono, sortie toujours stéréo.

## Licence

Le plugin utilise le module de licence commun aux plugins Swell (`Source/Licence`) :
sans clé activée, essai en cours ou pass actif, il reste muet et affiche l'écran
d'activation. Le produit doit exister dans la boutique sous le slug `swell-spatial`.

## Compiler

Windows (Visual Studio Build Tools C++ et CMake) :

```powershell
./build.ps1
```

macOS :

```sh
./build-mac.sh
```

Les binaires sont dans `build/SwellSpatial_artefacts/Release/`. Les tests
(`SpatialDSP`, `SpatialIntegration`) tournent à la fin du script.

## Essayer sans DAW

`SpatialRender` passe un fichier audio (WAV, FLAC, OGG, AIFF) dans le plugin et
affiche le niveau, la somme mono, la corrélation et la crête avant/après :

```powershell
./build/SpatialRender_artefacts/Release/SpatialRender.exe entree.wav sortie.wav "Pad"
```

Ou avec des valeurs : `SpatialRender entree.wav sortie.wav 180 40` (largeur, profondeur).
Élargir fait monter les crêtes même à niveau constant : garder un peu de marge.

![Swell Spatial](docs/swell-spatial-navy.png)

`maquette/index.html` est la maquette d'interface d'origine (signal simulé).
