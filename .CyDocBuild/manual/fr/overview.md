---
id: overview
title: Vue d’ensemble
description: Vue d’ensemble · CyVideoLab
section: Utiliser CyVideoLab
order: 0
sourceRevision: 1
---

## Lancer une analyse {#getting-started}

CyVideoLab mesure et localise des signaux dans une vidéo. L’application autonome réunit le lecteur, la chronologie, les observations et le chat IA optionnel.

1. Choisissez **Ouvrir une vidéo** ou glissez un fichier MP4, MOV ou MKV dans l’application.
2. Cliquez sur **Analyser** pour exécuter les détecteurs disponibles. Le panneau **Modèles** permet de télécharger les poids optionnels à la demande.
3. Cliquez sur un repère dans la chronologie pour atteindre l’observation associée. Examinez l’image sélectionnée dans le lecteur.
4. Utilisez **Enregistrer le rapport** pour exporter le JSON versionné. Pour le relire, chargez la même vidéo et choisissez **Ouvrir un rapport**.

```image
{"id":"timeline","src":"assets/timeline-fr.png","alt":"CyVideoLab affiche l’alerte d’objet effacé à 00:00.400 dans la chronologie","controls":"minimal"}
```

Essayez la vidéo synthétique `videos-test/03-montages-et-controles/objet-efface.mkv`. Son carré mobile disparaît à 00:00.400. Comparez le résultat avec `objet-present.mkv`, où le carré reste visible.

Voir [le lecteur et les rapports](doc:reports#timeline), [l’interprétation des détecteurs](doc:detectors#signals) ou [la connexion du chat IA](doc:assistant#ollama).
