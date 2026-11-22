---
id: reports
title: Chronologie et rapports
description: Chronologie et rapports · CyVideoLab
section: Utiliser CyVideoLab
order: 1
parent: overview
sourceRevision: 1
---

## Parcourir les observations {#timeline}

Cliquez sur la règle pour vous déplacer, ou sur un repère pour atteindre son image et ouvrir ses mesures. Zoomez à la molette et déplacez la vue avec le bouton du milieu. Désactivez **Alertes seules** pour afficher les autres observations. **Voir l’image précédente** est disponible si le détecteur a conservé la dernière région visible d’un objet disparu.

Utilisez Espace pour lancer ou arrêter la lecture et les flèches gauche et droite pour avancer ou reculer d’une image. Ctrl+O ouvre la vidéo, Ctrl+I importe un rapport et Ctrl+S l’exporte. L’application vérifie le SHA-256 du média avant d’y associer un rapport importé.

## Interpréter le JSON {#json}

Le schéma v1 identifie la source par son nom, sa taille et son SHA-256. Chaque détecteur indique `completed`, `insufficient_data`, `unavailable` ou `failed`. Une analyse terminée peut produire zéro alerte. Le rapport peut inclure les résultats des plugins natifs et ceux des quatre détecteurs intégrés.

Les indices d’image commencent à zéro. Les temps numériques suivent l’horloge de présentation de la source. Lorsqu’il existe, `pts` conserve les ticks et leur base de temps. Le lecteur et le chat affichent le temps à partir du début de la vidéo. Chaque région indique l’image concernée et utilise les coordonnées du raster d’analyse. Les mesures ont un nom et une unité.
