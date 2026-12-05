---
id: quickstart
title: Votre première analyse
description: Repérer une disparition connue, comparer la vidéo témoin et rouvrir un rapport enregistré.
section: Utiliser CyVideoLab
order: 1
parent: overview
previous: overview#getting-started
next: reports#timeline
sourceRevision: 4
---

## Installer et ouvrir l’application {#installation}

Téléchargez le paquet 0.2.4 de votre plateforme depuis la release GitHub publique de l’application. Windows utilise le setup `.exe`. Sur Ubuntu 24.04 x64, utilisez le `.run` pour une installation personnelle (`chmod +x`, puis lancez-le), ou `sudo apt install ./CyVideoLab-0.2.4-linux-x64.deb` pour une installation machine. Le paquet Debian n’ajoute aucun dépôt APT éditeur.

Le setup Windows propose `%LOCALAPPDATA%\Programs\CyVideoLab` ; le `.run` Linux propose `~/.local/opt/CyVideoLab`. Tous deux gardent le nom **CyVideoLab** et permettent de choisir un autre dossier accessible en écriture. Program Files n’est pas imposé. Le `.deb` utilise l’emplacement système fixe `/opt/mrmybal.cyvideolab` ; choisissez le `.run` pour personnaliser l’emplacement.

Pour une version portable, extrayez tout le `*-portable.zip`, puis lancez `bin/cyvideolab_desktop` (`.exe` sous Windows). Gardez `UserData`, `_cyinstall` et `CyInstallerUpdate` avec cette copie lors d’un déplacement. Le fichier `*-portable-payload.zip` sert aux mises à jour, pas au premier lancement.

L’application s’ouvre avec l’aide hors ligne accessible par F1. Les poids des détecteurs et modèles Ollama se téléchargent séparément. Un dépôt de releases privé empêche les recherches/téléchargements de mises à jour intégrés ; voir les [mises à jour et la récupération](doc:troubleshooting#updates).

## Préparer l’exemple {#prepare}

Objectif : repérer un carré qui disparaît, examiner les images voisines et enregistrer les observations. Utilisez une application compilée avec la prise en charge du mouvement par OpenCV. Cet exemple d’effacement ne nécessite ni poids de détecteur ni connexion IA.

Utilisez `videos-test/03-montages-et-controles/objet-efface.mkv` dans les sources du projet. Conservez `objet-present.mkv` du même dossier pour la comparaison. Ces vidéos d’exemple appartiennent au dépôt ; elles ne sont pas incluses dans l’export du manuel. Avec une autre vidéo, la démarche reste la même mais les temps et les résultats attendus diffèrent.

## Repérer et enregistrer l’observation {#walkthrough}

```steps
{"items":[{"title":"Ouvrir l’exemple","body":"Choisissez **Ouvrir une vidéo** ou appuyez sur **Ctrl+O**, puis sélectionnez `objet-efface.mkv`.","result":"La vidéo s’ouvre et **Synthèse** affiche son identité et ses pistes. Aucun rapport de détecteur n’est nécessaire pour la lire.","troubleshooting":"En cas d’échec, vérifiez le fichier et les [indications sur le décodage et les dépendances](doc:troubleshooting#opening)."},{"title":"Lancer l’analyse","body":"Appuyez sur **Ctrl+R** et attendez la fin de l’opération. Ouvrez **Détecteurs** pour lire chaque statut.","result":"Si l’analyse du mouvement est disponible, le détecteur d’effacement termine son travail et signale la disparition du carré. Les autres détecteurs peuvent être indisponibles ou manquer de données adaptées sur cette vidéo synthétique.","troubleshooting":"Lisez le détail du détecteur avant d’installer quoi que ce soit. Voir les [résultats manquants](doc:troubleshooting#detectors)."},{"title":"Examiner la disparition","body":"Dans **Examen**, sélectionnez le repère d’effacement à **00:00.400**. Consultez les mesures et utilisez **Voir l’image précédente** lorsque proposé, ou avancez avec les flèches gauche et droite.","result":"L’alerte d’exemple couvre **00:00.400–00:00.440**. Comparez la dernière image du carré visible avec celle où il est absent.","troubleshooting":"Sans repère visible, vérifiez le statut du détecteur et le filtre **Alertes seules** dans [Chronologie et rapports](doc:reports#timeline)."},{"title":"Enregistrer et rouvrir le rapport","body":"Appuyez sur **Ctrl+S** pour enregistrer le JSON. Ouvrez de nouveau la même vidéo, puis appuyez sur **Ctrl+I** et choisissez ce rapport.","result":"Le rapport est associé à la vidéo après vérification de son SHA-256. Les observations reviennent sans relancer les détecteurs.","troubleshooting":"Une [différence de source](doc:troubleshooting#reports) nécessite la vidéo d’origine, même si un autre fichier porte le même nom."}]}
```

## Comparer avec le mouvement intact {#control}

Ouvrez `objet-present.mkv` et relancez l’analyse. Le carré reste visible et le détecteur d’effacement devrait terminer sans alerte de disparition. L’ouverture d’une autre vidéo réinitialise le rapport précédent ; examinez le nouveau statut du détecteur avant de comparer les résultats.

Pour votre propre examen, conservez un [signet et un constat écrit](doc:examination#case). Le [guide des détecteurs](doc:detectors#signals) explique ce qu’un signal permet ou non d’interpréter.
