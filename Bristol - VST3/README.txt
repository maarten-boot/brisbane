Bristol VST3 - FIX REOUVERTURE D'EDITEUR (14 synths) - 2026-12-13
==================================================================

LE BUG CORRIGE
--------------
Sur ces 14 synths, fermer puis rouvrir la fenetre du plugin dans la
meme session FL Studio laissait un panneau qui avait l'air parfait
mais dont les knobs ne faisaient plus rien. Cliquer le clavier du
panneau apres reouverture pouvait crasher FL.

Synths corriges (14) :
  Bristol Juno (dossier Bristol - Roland Juno 106)
  Bristol - Moog Minimoog
  Bristol - Sequential Prophet-5
  Bristol - Sequential Prophet-10
  Bristol - Prophet-52
  Bristol - Sequential Pro-One
  Bristol - Roland Jupiter-8
  Bristol - Oberheim OB-X
  Bristol - Oberheim OB-Xa
  Bristol - Korg Polysix
  Bristol - Korg Poly-800
  Bristol - Korg Mono-Poly
  Bristol - ARP Axxe
  Bristol - ARP Odyssey

Les 26 autres Bristol et Rakarrack n'avaient pas ce bug : rien a
changer pour eux. Ce zip ne remplace pas le zip complet des 41,
il contient seulement les 14 bundles corriges + leurs sources.

INSTALLATION
------------
1. Ferme FL Studio.
2. Dans chaque dossier de ce zip, prends le dossier .vst3 et copie-le
   dans C:\Program Files\Common Files\VST3\
   en ecrasant l'ancien du meme nom (remplacer les fichiers).
3. Rouvre FL Studio et rescanne : Options > Manage plugins >
   Find more plugins.

TEST A FAIRE
------------
Sauvegarde ton projet d'abord. Ouvre Bristol Juno, tourne le Cutoff
(le son change), ferme la fenetre du plugin, rouvre-la, tourne le
Cutoff encore : le son doit changer encore. Clique aussi une touche
du clavier du panneau apres reouverture : aucun crash. Repete
fermer/rouvrir 2-3 fois. Meme test rapide sur 1-2 autres de la liste.

Chaque plugin est dans son dossier separe avec son README et source/.
Code Bristol/Brighton original (Nick Copeland, GPL) verbatim, seule
la couche plateforme est remplacee par JUCE. Conversion :
Retromelon's TOYZ avec Muse (muse.ai).
