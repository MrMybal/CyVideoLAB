# Vidéos de test pour CyVideoLab

Ce dossier contient **15 vidéos prêtes à ouvrir** dans l’application autonome. Le [catalogue JSON](catalogue.json) donne l’origine, les flux et le SHA-256 de chaque vidéo. Les [crédits et licences](LICENCES.md) accompagnent les fichiers.

## Tester le chat et la timeline

1. Ouvre [objet-efface.mkv](03-montages-et-controles/objet-efface.mkv) dans CyVideoLab.
2. Dans **Chat IA**, connecte ton modèle Ollama local. Clique sur **Analyser la vidéo ouverte** et attends la fin de l’analyse.
3. Demande « Quel détecteur a signalé une anomalie ? Donne le début, la fin et une mesure du rapport avec son unité. »
4. Compare la réponse à la timeline. L’alerte d’objet effacé va de **00:00.400 à 00:00.440**. Ouvre ensuite [objet-present.mkv](03-montages-et-controles/objet-present.mkv) pour comparer avec le mouvement intact. [Rapport de référence](rapports-reference/objet-efface.json)

Pour les essais face-swap et lip-sync, les poids des détecteurs sont disponibles séparément dans le panneau **Modèles**.

## Vidéos générées par IA

| Vidéo | Origine | Essai |
| --- | --- | --- |
| [wan2-1-a.mp4](01-generees-par-ia/wan2-1-a.mp4) | Wan2.1, générée depuis du texte | Signaux temporels et présence éventuelle d’observations sur une vidéo muette. |
| [wan2-1-b.mp4](01-generees-par-ia/wan2-1-b.mp4) | Wan2.1, générée depuis un autre texte | Comparaison sur une deuxième scène générée. |
| [avatar-fr.mp4](01-generees-par-ia/avatar-fr.mp4) | Avatar animé par LongCat-Video-Avatar à partir d’une piste parlée en français | Suivi du visage et statut du lip-sync sur un visage stylisé. [Rapport de référence](rapports-reference/avatar-fr.json) |

La provenance de ces clips est documentée par leurs auteurs. Les résultats CyVideoLab décrivent les signaux de ses détecteurs spécialisés. Ces trois clips sont des cas exploratoires.

## Prises de vue sans IA

| Vidéo | Essai |
| --- | --- |
| [fleurs.mp4](02-prises-de-vue/fleurs.mp4) | Mouvement naturel dans une prise de vue rapprochée, sans visage parlant. |
| [discours-reference.mp4](02-prises-de-vue/discours-reference.mp4) | Extrait d’archive de 10 secondes. La synchronisation d’origine sert de témoin. |

## Montages et contrôles sans IA

| Vidéo | Résultat attendu pour le détecteur visé |
| --- | --- |
| [objet-present.mkv](03-montages-et-controles/objet-present.mkv) | Le carré traverse la scène. Aucune alerte d’effacement. |
| [objet-efface.mkv](03-montages-et-controles/objet-efface.mkv) | Disparition à **00:00.400**. |
| [objet-occulte.mkv](03-montages-et-controles/objet-occulte.mkv) | Un obstacle masque le carré. Aucune alerte d’effacement. |
| [coupe-franche.mov](03-montages-et-controles/coupe-franche.mov) | Changement de plan à **00:01.240**. Aucune alerte d’effacement. |
| [visage-temoin.mp4](03-montages-et-controles/visage-temoin.mp4) | Portrait intact. Aucune alerte face-swap. |
| [visage-composite.mp4](03-montages-et-controles/visage-composite.mp4) | Photomontage avec un visage incrusté. Alerte dans la zone du composite. |
| [h264-simple.mp4](03-montages-et-controles/h264-simple.mp4) | Un seul encodage H.264. Aucune alerte de double compression. |
| [h264-double.mp4](03-montages-et-controles/h264-double.mp4) | Deux encodages H.264. Le premier GOP a une période de 17 images. |
| [h264-remuxe.mkv](03-montages-et-controles/h264-remuxe.mkv) | Le flux du témoin simple est placé dans un autre conteneur. Aucune alerte de double compression. |
| [discours-retard-320ms.mp4](03-montages-et-controles/discours-retard-320ms.mp4) | Même extrait d’archive que le témoin, avec l’audio retardé de **320 ms**. |

Le [manifeste de validation](manifeste-validation.json) regroupe les 11 cas annotés et permet de les rejouer avec le validateur C++20 du dépôt.
