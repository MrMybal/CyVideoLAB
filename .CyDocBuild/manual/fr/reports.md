---
id: reports
title: Chronologie et rapports
description: Atteindre les observations, comprendre les statuts et choisir le bon export.
section: Utiliser CyVideoLab
order: 2
parent: overview
previous: quickstart
next: examination
sourceRevision: 2
---

## Parcourir les observations {#timeline}

Cliquez sur la règle pour vous déplacer, ou sur un repère pour atteindre son image et ouvrir ses mesures. Zoomez à la molette et déplacez la vue avec le bouton du milieu. Désactivez **Alertes seules** pour afficher les autres observations. **Voir l’image précédente** est disponible si le détecteur a conservé la dernière région visible d’un objet disparu.

Utilisez Espace pour lancer ou arrêter la lecture, les flèches gauche et droite pour changer d’image et Maj+Gauche/Droite pour vous déplacer d’une seconde. N et P sélectionnent l’observation suivante ou précédente. Ctrl+O ouvre la vidéo, Ctrl+I importe un rapport et Ctrl+S l’exporte. L’application vérifie le SHA-256 du média avant d’y associer un rapport importé.

## Lire d’abord le statut du détecteur {#statuses}

| Statut JSON | Signification | Suite à donner |
| --- | --- | --- |
| `completed` | Le détecteur a fonctionné ; zéro alerte est un résultat valide. | Examinez ses observations et son domaine de détection. |
| `insufficient_data` | La source ne fournit pas assez d’éléments exploitables. | Lisez le détail : une vidéo muette ou un visage inadapté peuvent l’expliquer. |
| `unavailable` | Une fonction de compilation ou des poids manquent. | Consultez [détecteurs et modèles](doc:detectors#models). |
| `failed` | Une erreur a interrompu l’opération. | Lisez son détail et consultez le [dépannage](doc:troubleshooting#detectors). |

Désactiver **Alertes seules** révèle les observations sans alerte ; cela ne produit pas de résultats pour un détecteur qui n’a pas pu fonctionner.

## Choisir un export {#exports}

**Enregistrer le rapport** (Ctrl+S) conserve les données des détecteurs en JSON pour les réimporter ou les traiter automatiquement. **Exporter le rapport d’expertise** crée un document HTML autonome avec les notes de l’examen, les signets et les instantanés ; ouvrez-le dans un navigateur pour l’imprimer en PDF. Ces sorties répondent à des usages différents. Voir les [dossiers](doc:examination#case) pour conserver vos constats écrits.

## Interpréter le JSON {#json}

Le schéma v1 identifie la source par son nom, sa taille et son SHA-256. Chaque détecteur indique `completed`, `insufficient_data`, `unavailable` ou `failed`. Une analyse terminée peut produire zéro alerte. Le rapport peut inclure les résultats des plugins natifs et ceux des quatre détecteurs intégrés.

Les indices d’image commencent à zéro. Les temps numériques suivent l’horloge de présentation de la source. Lorsqu’il existe, `pts` conserve les ticks et leur base de temps. Le lecteur et le chat affichent le temps à partir du début de la vidéo. Chaque région indique l’image concernée et utilise les coordonnées du raster d’analyse. Les mesures ont un nom et une unité.
