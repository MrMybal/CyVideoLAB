---
id: detectors
title: Détecteurs et modèles
description: Comprendre les quatre signaux et installer uniquement les poids nécessaires.
section: Utiliser CyVideoLab
order: 4
parent: overview
previous: examination
next: assistant
sourceRevision: 3
---

## Interpréter les signaux {#signals}

| Détecteur | Signal | Facteurs à prendre en compte |
| --- | --- | --- |
| Face-swap | Scores CLIP sur les crops de visages échantillonnés | Le domaine et le seuil influent sur le résultat. Plusieurs manipulations faciales peuvent faire monter le score. |
| Lip-sync | Décalage entre l’ouverture des lèvres et l’activité audio | Une valeur positive indique que l’audio suit le mouvement visible. Un doublage, une voix hors champ ou un montage peuvent l’expliquer. |
| Objet effacé | Un objet mobile disparaît localement et reste absent | L’occultation, un mouvement hors de la zone de recherche et l’inpainting continu peuvent perturber la détection. |
| Double compression | Motif d’images P H.264 compatible avec un ancien GOP | Les GOP alignés, l’encodage adaptatif et un contenu naturellement périodique affectent la sensibilité ou la spécificité. |

Examinez les indices dans leur contexte. Une image clé traduit une décision d’encodage. Un tag d’encodeur est une métadonnée déclarée. Les mesures rPPG, l’activité audio et le flux optique s’interprètent selon le domaine de la vidéo.

Commencez par le [statut du détecteur](doc:reports#statuses), puis examinez l’intervalle et les mesures. Un décalage lip-sync positif est une durée, pas une probabilité. Un score CLIP dépend du classifieur et de son seuil ; il ne représente pas une probabilité générale que toute la vidéo soit artificielle. Comparez le signal suspecté à des vidéos témoins adaptées.

## Installer les poids des détecteurs {#models}

Installez [CyModelHub](https://github.com/MrMybal/CyModelHub/releases/latest). Ouvrez **Modèles** pour rechercher dans le catalogue partagé et installer ou vérifier les poids requis. YuNet sert au suivi des visages. Ajoutez Face Mesh pour le lip-sync et les poids CLIP pour le face-swap. Utilisez une compilation qui inclut le détecteur correspondant.

L’effacement d’objet et la double compression H.264 ne nécessitent pas de poids de réseau neuronal à télécharger. Le modèle de conversation d’Ollama est distinct des poids des détecteurs. Après l’installation ou la vérification des poids, relancez l’analyse pour produire un nouveau rapport. [Résoudre un détecteur indisponible](doc:troubleshooting#detectors).

L’application, y compris en mode MCP, retrouve les poids précis via CyModelHub, ouvre leurs chemins partagés en lecture seule et contrôle la taille et le SHA-256 du manifeste épinglé. Indiquez un exécutable de service personnalisé avec `CYMODELHUB_SERVICE`. L’application peut aussi lire les poids précédemment téléchargés dans `--model-cache`. Le validateur autonome utilise ce cache local. [Détails de compilation](doc:build#dependencies)
