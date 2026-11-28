---
id: overview
title: Vue d’ensemble
description: Comprendre l’espace de travail et choisir une première analyse ou un guide d’intégration.
section: Utiliser CyVideoLab
order: 0
previous:
next: quickstart
sourceRevision: 2
---

CyVideoLab aide à examiner des indices de manipulation vidéo. Son application regroupe un lecteur, les observations des détecteurs, l’examen des images et de l’audio et un dossier d’enquête. Les développeurs peuvent aussi utiliser la bibliothèque C++20, intégrer la vue CyUI ou ajouter des plugins natifs.

Une alerte désigne un élément à examiner dans son contexte. Elle n’établit pas comment une vidéo a été produite. Une analyse terminée sans alerte n’établit pas non plus son authenticité : vérifiez quels détecteurs ont fonctionné et quels signaux ils couvrent.

## Lancer une analyse {#getting-started}

Ouvrez une vidéo, lancez l’analyse avec **Ctrl+R**, puis sélectionnez une observation dans **Examen**. Suivez [votre première analyse](doc:quickstart) pour un court tutoriel avec une vidéo témoin fournie et un résultat visible à chaque étape.

```image
{"id":"timeline","src":"assets/timeline-fr.png","alt":"CyVideoLab affiche l’alerte d’objet effacé à 00:00.400 dans la chronologie","controls":"minimal"}
```

La capture situe la disparition d’un objet dans l’exemple synthétique. [Chronologie et rapports](doc:reports#timeline) explique les déplacements, les mesures et l’export du rapport.

## Suivre les observations {#workflow}

```diagram
{"type":"flow","title":"D’une vidéo à un constat documenté","description":"Conservez l’identité de la source, examinez les signaux des détecteurs et consignez ce que vous observez.","nodes":[{"id":"open","label":"Ouvrir la vidéo","x":0,"y":0,"link":"doc:quickstart#prepare"},{"id":"analyze","label":"Lancer les détecteurs","x":230,"y":0,"link":"doc:detectors#signals"},{"id":"review","label":"Examiner les indices","x":460,"y":0,"link":"doc:examination#frames"},{"id":"record","label":"Enregistrer les constats","x":690,"y":0,"link":"doc:examination#case"}],"edges":[{"from":"open","to":"analyze"},{"from":"analyze","to":"review"},{"from":"review","to":"record"}]}
```

| Votre objectif | Où poursuivre |
| --- | --- |
| Essayer l’application | [Votre première analyse](doc:quickstart) |
| Lire les observations ou rouvrir un rapport JSON | [Chronologie et rapports](doc:reports) |
| Comparer les images, examiner l’audio ou prendre des notes | [Examen et dossiers](doc:examination) |
| Comprendre un détecteur ou installer ses poids | [Détecteurs et modèles](doc:detectors) |
| Connecter Ollama ou un client MCP | [Chat IA et MCP](doc:assistant) |
| Résoudre une absence de résultat ou un échec d’ouverture | [Résolution des problèmes](doc:troubleshooting) |
| Compiler ou intégrer CyVideoLab | [Compiler et installer](doc:build), puis [bibliothèque, interface et plugins](doc:integration) |

Utilisez **F1** dans l’application pour une aide contextuelle. Dans ce manuel, **Ctrl+K** recherche les pages et les rubriques ; le sélecteur de langue conserve la page courante lors du passage entre anglais et français.
