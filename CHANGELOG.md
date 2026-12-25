# Lascaux - historique des modifications

## 1.3.1 (25 déc. 2026)
- Une taille de fenêtre changée à la main (menu Plugin Size ou coin tiré à la souris) vaut tant que la session est ouverte, même si la fenêtre est fermée puis rouverte. Elle n'est plus enregistrée : à la réouverture du projet, la fenêtre est à la taille par défaut.

## 1.3.0 (25 déc. 2026)
- La fenêtre s'ouvre tout de suite à la bonne taille : la taille par défaut choisie, jamais une autre avant.
- Une taille changée dans une fenêtre (menu Plugin Size ou coin tiré à la souris) est gardée, à la taille exacte, et enregistrée avec le projet.
- Default Size : une taille par défaut pour ce plugin (This Plugin) ou pour tous les plugins NINE HANDS | DSP (All My Plugins). Le dernier choix gagne : il s'applique à toutes les fenêtres, dans tous les projets.
- Un preset rappelé ou une annulation ne change jamais la taille d'une fenêtre.

## 1.2.0 (25 déc. 2026)
- Temps de déclin juste : le RT60 mesuré suit le réglage (écart moyen de 4 %, contre 10 % avant ; rooms, chambers et Echo Chamber ne sonnent plus plus longs que réglé). Les valeurs de l'écran (RT60 1 kHz, graves, aigus, courbe DECAY / FREQUENCY) correspondent maintenant au son.
- Déclins courts : avec beaucoup d'ATTACK, un DECAY court reste court.
- Même volume dans tous les modes et toutes les époques (écart ramené de 4 dB à 0,5 dB) : changer de mode ou passer de 1970s à NOW ne fait plus sauter le niveau.
- Deux nouveaux modes VINTAGE : Retro Chamber (chambre de la fin des années 70) et Retro Hall (hall du milieu des années 80), avec la brillance des convertisseurs d'époque en 1970s et 1980s.
- Modern Hall plus dense dès les premières réflexions.
- FREEZE : bouton à côté de CLEAR qui tient la queue indéfiniment pour jouer par-dessus (MIDI Learn par clic droit), dans toutes les époques.
- DUCK : nouveau potard dans OUTPUT, la reverb s'efface sous le son direct (jusqu'à -24 dB) et revient dans les silences ; réduction affichée en direct.
- PREDELAY calé sur le tempo : clic droit sur PREDELAY > Tempo Sync (1/64 à 1/4, triolets et pointées).
- LATE DIFF à zéro : plus de petit saut dans la queue quand on passe par 0 %.
- 7 nouveaux presets (Retro Chamber, Retro Hall, DUCK, pré-délai synchronisé).
- Noms de modes et de presets renommés : Steel Plate, First Digital, Grain Hall, Studio Hall, Drum Ambience, Drum Nonlin, Modern Hall (les projets existants gardent leur mode).
- Menus : une majuscule à chaque mot (Plugin Size, Default Size, Save Preset..., Cancel MIDI Learn...).

## 1.1.6 (25 déc. 2026)
- Barre de presets : les flèches ◀ ▶ restent toujours affichées, même pendant un réglage, et un clic agit aussi à ce moment-là.
- Le menu des presets s'ouvre centré sur la barre.
- L'écran des presets n'est plus jamais vide.
- Taille par défaut de la fenêtre : elle est gardée dans tous les cas (projet rouvert, chaîne ou preset rappelé), et les fenêtres déjà ouvertes la suivent.
- Potards toujours nets en rotation (plus de flou).
- Menus communs avec une majuscule à chaque mot.

## 1.1.5 (20 déc. 2026)
- Nom de fabricant « Nine Hands DSP » au lieu de « NINE HANDS | DSP » : REAPER range désormais le plugin dans le dossier « Nine Hands DSP » (il coupait l'ancien nom au « | » et affichait « NINE HANDS »). Les projets existants retrouvent le plugin normalement.

## 1.1.4 (18 déc. 2026)
- Fusion de la version GitHub et de la version du NAS.
- Repris de GitHub : menu Plugin size > Default size (taille des nouvelles fenêtres), ligne d'état sans scintillement.
- Repris du NAS : vu-mètres sans scintillement (dernière valeur gardée entre deux paquets audio de REAPER), nom du preset affiché tout de suite au changement de preset, taille de fenêtre gardée pour la session seulement, compilation locale sans git (JUCE local ou archive zip).

## 1.1.3 (6 déc. 2026)
- Changement de preset (flèches, menu, A / B, MIDI) : le nom du preset s'affiche tout de suite, sans ligne d'état d'un réglage ni étoile « modifié » (plus de 2 réglages qui bougent dans la même image = changement de preset).

## 1.1.2 (6 déc. 2026)
- Ligne d'état : plus de clignotement en touchant un réglage. Son fondu repartait vers le bas dès qu'il atteignait 100 %, puis remontait (opacité 100 % / 89 % une image sur deux, nom du preset visible en transparence) ; il reste maintenant immobile une fois arrivé.
- Vu-mètres : plus de scintillement. REAPER envoie l'audio par paquets : quand aucun paquet n'arrivait entre deux images, les vu-mètres retombaient puis remontaient à l'image suivante. Ils gardent maintenant la dernière valeur reçue en attendant le paquet suivant (jusqu'à ~165 ms).

## 1.1.1 (30 nov. 2026)
- Taille de la fenetre : a chaque ouverture d'un projet, d'une chaine ou d'un preset, la fenetre s'ouvre a la taille par defaut choisie (clic droit > Plugin size > Default size). Une taille choisie pour une seule fenetre reste valable jusqu'a la fermeture de REAPER.

