# Lascaux — NINE HANDS | DSP

Reverb algorithmique de studio VST3 (Windows et macOS), dans l'esprit de Valhalla VintageVerb : ses 20 modes de reverb, ses trois couleurs d'époque (1970s, 1980s, NOW) et tous ses réglages. S'y ajoutent 9 reverbs célèbres des grands studios : plaque d'acier 140, 250 Digital, 224 Hall, 480 Hall, RMX Ambience, RMX Nonlin, M7 Hall, chambre d'écho et ressort.

<p align="center">
  <a href="https://github.com/Nine-Hands-Dsp/Lascaux/releases/latest/download/Lascaux-VST3-Windows.zip"><img alt="Télécharger pour Windows" src="https://img.shields.io/badge/%E2%AC%87%20T%C3%A9l%C3%A9charger-Windows-0078D6?style=for-the-badge"></a>
  <a href="https://github.com/Nine-Hands-Dsp/Lascaux/releases/latest/download/Lascaux-VST3-macOS.zip"><img alt="Télécharger pour macOS" src="https://img.shields.io/badge/%E2%AC%87%20T%C3%A9l%C3%A9charger-macOS-111111?style=for-the-badge&logo=apple&logoColor=white"></a>
  <br>
  <a href="https://github.com/Nine-Hands-Dsp/Lascaux/releases/latest/download/Lascaux-Notice.pdf"><img alt="Télécharger la notice (PDF)" src="https://img.shields.io/badge/%F0%9F%93%96%20Notice-PDF-919496?style=for-the-badge"></a>
  <br>
  <a href="https://github.com/Nine-Hands-Dsp/Lascaux/releases/latest"><img alt="Dernière version" src="https://img.shields.io/github/v/release/Nine-Hands-Dsp/Lascaux?label=derni%C3%A8re%20version&color=8b6cf0"></a>
</p>

## Fonctions

- **29 modes** : VINTAGE (Concert Hall, Bright Hall, Plate, Room, Chamber, Random Space, Chorus Space, Ambience, Sanctuary, Dirty Hall, Dirty Plate, Smooth Plate, Smooth Room, Smooth Random, Nonlin, Chaotic Hall, Chaotic Chamber, Chaotic Neutral, Cathedral, Palace) et STUDIO LEGENDS (140 Steel Plate, 250 Digital, 224 Hall, 480 Hall, RMX Ambience, RMX Nonlin, M7 Hall, Echo Chamber, Spring Tank). Changement de mode sans coupure : la queue de l'ancien mode s'efface pendant que le nouveau démarre.
- **3 couleurs d'époque** : 1970s (cœur sous-échantillonné, 10 kHz de bande par filtres elliptiques, modulation grossière, 11 bits à gain variable), 1980s (pleine bande, modulation sombre et bruitée, 13 bits), NOW (double précision, interpolation passe-tout sans perte d'aigus, modulation propre).
- **Réglages** : MIX, PREDELAY (0 à 500 ms), DECAY (0,1 à 100 s), SIZE, ATTACK, EARLY DIFF, LATE DIFF, MOD RATE, MOD DEPTH, LOW CUT, HIGH CUT, WIDTH ; BASS MULT, BASS XOVER, HIGH SHELF et HIGH FREQ sur l'écran.
- **Interface au gabarit de Timeless** : liste des 29 modes (onglets VINTAGE / STUDIO LEGENDS), fiche du mode, carte du déclin (réponse impulsionnelle réelle calculée par le moteur en arrière-plan, avec le RT60 mesuré), déclin selon la fréquence avec quatre poignées, spectre en direct, vu-mètres IN / WET / OUT, interrupteur général, bouton CLEAR (coupe la queue), boutons MIX LOCK / WET ONLY / MONO ; les graphes prennent la teinte de l'époque.
- **Moteur** : réseau de 16 lignes à retard en rétroaction, matrice de Hadamard, lignes modulées à interpolation passe-tout (déclin à 12 kHz égal à celui de 1 kHz), 3 prises de sortie par ligne, décorrélation contre les résonances métalliques, automation sans palier, amortissement en trois bandes calculé pour tenir le RT60 demandé (2,0 s demandées : 2,0 à 2,2 s mesurées dans tous les modes), environ 3 % d'un cœur à 48 kHz, latence nulle.
- 36 presets d'usine, sauvegarde et chargement de vos presets (`Documents/Nine Hands DSP/Lascaux`), Mix lock.
- MIDI Learn sur tous les réglages (aucun CC par défaut), fenêtre redimensionnable de 60 à 150 %, réglage Glow, anti-gel v2.

## Installation

Les boutons ci-dessus téléchargent toujours la dernière version.

- **Windows** : décompresser et copier `Lascaux.vst3` dans `C:\Program Files\Common Files\VST3`.
- **macOS** : décompresser et copier `Lascaux.vst3` dans `~/Library/Audio/Plug-Ins/VST3` (le plugin est signé ad hoc ; au premier lancement, autoriser si besoin dans Réglages Système > Confidentialité et sécurité).

Dans Reaper, le plugin apparaît sous le nom **Lascaux (NINE HANDS | DSP)**.

## Compilation

JUCE 8.0.15 (récupéré par CMake) :

```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

`tools/dsptest` mesure le moteur (RT60 par bande et par mode, stabilité, processeur). `tools/audit` mesure la qualité : déclin des aigus dans la boucle, densité d'échos, coloration de la queue, bruit ajouté au repos et pendant l'automation de SIZE / DECAY. `tools/render` compile le processeur et l'interface sous Linux, mesure les niveaux, la bande passante des couleurs et les changements de mode en rafale, puis exporte des captures. `tools/manual.py` construit la notice.

## Historique

| Version | Changements |
|---|---|
| 1.1.1 | Menu Plugin size : sous-menu « Default size » pour choisir la taille d'ouverture des nouvelles fenêtres (60 / 75 / 100 %, commune à toutes les instances) ; ligne d'état sans scintillement (son opacité oscillait entre 100 et 89 % à chaque image) ; chiffres à chasse fixe, le texte ne bouge plus quand une valeur change. |
| 1.1.0 | Nouvelle interface au gabarit de Timeless : liste des modes en onglets, carte du déclin calculée par le moteur avec RT60 mesuré, déclin selon la fréquence, spectre, vu-mètres IN / WET / OUT, interrupteur général (Power), bouton CLEAR, boutons MIX LOCK / WET ONLY / MONO. Son inchangé. |
| 1.0.1 | Moteur audio revu : interpolation passe-tout des lignes en NOW (plus aucune perte d'aigus cumulée : déclin à 12 kHz 2,0-2,2 s au lieu de 1,5-1,7 s), 3 prises de sortie par ligne, décorrélation permanente et modulation aléatoire plus vive (moins de résonances métalliques), tous les gains, diffuseurs, réflexions et la montée ATTACK glissent sans palier (bruit pendant l'automation de SIZE / DECAY réduit de 20 à 40 dB), pré-délai et réflexions précoces à retard entier exact (plus de perte d'aigus jusqu'à -4,7 dB), Nonlin à densité et longueur continues, correction d'un dépassement de tableau en M7 Hall, sortie mono sommée, sinus rapide. |
| 1.0.0 | Première version : 29 modes, couleurs 1970s / 1980s / NOW, écran de déclin selon la fréquence, 36 presets, MIDI Learn, anti-gel v2. |
