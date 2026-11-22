---
id: detectors
title: Détecteurs et modèles
description: Détecteurs et modèles · CyVideoLab
section: Utiliser CyVideoLab
order: 2
parent: overview
sourceRevision: 1
---

## Interpréter les signaux {#signals}

| Détecteur | Signal | Facteurs à prendre en compte |
| --- | --- | --- |
| Face-swap | Scores CLIP sur les crops de visages échantillonnés | Le domaine et le seuil influent sur le résultat. Plusieurs manipulations faciales peuvent faire monter le score. |
| Lip-sync | Décalage entre l’ouverture des lèvres et l’activité audio | Une valeur positive indique que l’audio suit le mouvement visible. Un doublage, une voix hors champ ou un montage peuvent l’expliquer. |
| Objet effacé | Un objet mobile disparaît localement et reste absent | L’occultation, un mouvement hors de la zone de recherche et l’inpainting continu peuvent perturber la détection. |
| Double compression | Motif d’images P H.264 compatible avec un ancien GOP | Les GOP alignés, l’encodage adaptatif et un contenu naturellement périodique affectent la sensibilité ou la spécificité. |

Examinez les indices dans leur contexte. Une image clé traduit une décision d’encodage. Un tag d’encodeur est une métadonnée déclarée. Les mesures rPPG, l’activité audio et le flux optique s’interprètent selon le domaine de la vidéo.

## Installer les poids des détecteurs {#models}

Ouvrez **Modèles** et téléchargez les poids requis. L’application vérifie leur taille et leur SHA-256 d’après le manifeste épinglé. YuNet sert au suivi des visages. Ajoutez Face Mesh pour le lip-sync et les poids CLIP pour le face-swap. Utilisez une compilation qui inclut le détecteur correspondant.

Pour partager les poids entre l’application et le validateur sur la même machine, pointez les deux vers le même cache. Sélectionnez-le avec `--model-cache`. Indiquez un fichier PEM avec `--ca-bundle` si le transport HTTPS en a besoin. [Détails de compilation](doc:build#dependencies)
