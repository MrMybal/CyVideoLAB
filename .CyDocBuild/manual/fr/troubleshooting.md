---
id: troubleshooting
title: Résolution des problèmes
description: Partir d’un symptôme, vérifier sa cause et reconnaître le retour au fonctionnement attendu.
section: Utiliser CyVideoLab
order: 6
parent: overview
previous: assistant
next:
sourceRevision: 5
---

## La vidéo ou l’application ne s’ouvre pas {#opening}

Vérifiez que le fichier existe et que votre compilation de FFmpeg peut le décoder. Essayez le MKV synthétique de [votre première analyse](doc:quickstart#prepare) pour distinguer un problème propre à la source d’un problème d’installation. L’extension du conteneur ne détermine pas à elle seule les décodeurs disponibles.

Si l’application ne démarre pas, restaurez les bibliothèques manquantes avec le paquet de confiance ou consultez les [prérequis de compilation](doc:build#desktop). Sous Linux dans une machine virtuelle, `SDL_RENDER_DRIVER=software` sélectionne le rendu logiciel SDL. Le problème est résolu lorsque la vidéo s’ouvre, qu’une image s’affiche et que les déplacements fonctionnent.

## Un détecteur n’a pas de résultat ou d’alerte {#detectors}

Lisez son statut et son détail dans **Détecteurs** avant de relancer l’analyse.

| Symptôme | Vérification et solution | Résultat attendu |
| --- | --- | --- |
| `unavailable`, poids ou service manquants | Dans **Modèles**, vérifiez les poids requis via CyModelHub. Renseignez `CYMODELHUB_SERVICE` si le service est installé ailleurs. Confirmez que le détecteur est inclus dans la compilation. | Les poids sont vérifiés, puis une nouvelle analyse peut exécuter ce détecteur. |
| `insufficient_data` | Vérifiez les visages et l’audio exploitables selon le détecteur. Essayez une source adaptée ; l’exemple muet du carré ne permet pas d’évaluer le lip-sync. | Le détecteur termine sur des données adaptées ou explique pourquoi cette source reste inadaptée. |
| `failed` | Lisez le détail de l’erreur. Vérifiez l’accès au média et aux chemins de poids vérifiés. Corrigez l’erreur et relancez. | Le détecteur termine ou indique une limitation précise des données. |
| `completed` sans repère | Désactivez **Alertes seules** pour voir les observations sans alerte. Vérifiez le [domaine du détecteur](doc:detectors#signals). | Vous distinguez zéro alerte d’un détecteur qui n’a pas fonctionné. |

Télécharger des poids n’ajoute pas un détecteur exclu à la compilation. Les [dépendances de compilation](doc:build#dependencies) expliquent les fonctions optionnelles.

## Un rapport ne correspond pas à la vidéo {#reports}

Ouvrez la vidéo d’origine avant d’importer son rapport JSON avec **Ctrl+I**. L’association utilise le SHA-256 du fichier, pas son nom. Un fichier remuxé, monté ou réencodé contient des octets différents, même si la scène paraît similaire. Utilisez l’original correspondant ou analysez le fichier modifié et enregistrez un nouveau rapport. L’import doit rétablir les observations de la vidéo ouverte.

Le rapport d’expertise HTML sert à la lecture et à l’impression ; il ne constitue pas le JSON accepté par **Ouvrir un rapport**. Les notes et instantanés manquants se récupèrent depuis le [dossier d’enquête](doc:examination#case), pas depuis le JSON des détecteurs.

## Ollama ou MCP est indisponible {#connections}

Pour le chat, vérifiez qu’Ollama fonctionne à l’adresse configurée et que le modèle choisi sait appeler des outils. Affichez l’assistant avec **Ctrl+L**. Si la fonction est exclue de la compilation, utilisez une version avec le chat activé. La connexion doit fonctionner et une requête doit pouvoir lire le rapport courant ; confrontez sa réponse aux mesures.

Pour MCP, recopiez la configuration depuis **Intégration MCP** et vérifiez l’exécutable et la racine média choisie. Les chemins des vidéos et rapports doivent rester dans cette racine. Découvrez `forensics.list_detectors` avec `cy_tools_search`, puis invoquez cette fonction par `cy_tools_call`. Les ressources expirent après cinq minutes ; poursuivez leur lecture paginée avec le même identifiant tant qu’il reste valide. Un identifiant expiré nécessite une nouvelle demande explicite de lecture ou d’analyse ; ne rejouez jamais automatiquement une opération qui a pu se terminer. Voir [Chat IA et MCP](doc:assistant#mcp) pour les rapports fragmentés.

## L’aide s’ouvre sans son contenu {#help}

Gardez `Documentation.html` avec le dossier `DocData` complet. Restaurez tout le dossier de documentation depuis le même paquet si des scripts, images ou styles manquent. Ouvrez `Documentation.html` directement depuis le disque ; lire le manuel ne nécessite ni serveur ni connexion internet. L’arbre, la recherche, les deux langues, les images et les schémas doivent fonctionner depuis les fichiers locaux.

Si **F1** ne trouve pas le manuel, vérifiez le dossier `Documentation` installé ou réinstallez le paquet de confiance. Ouvrez directement le HTML pour continuer à lire pendant la réparation.

## Mises à jour, fichiers altérés et anciennes politiques de signature {#updates}

Enregistrez le rapport d’analyse et terminez les opérations avant d’accepter une mise à jour par **Aide → Rechercher des mises à jour** ou `CyInstallerUpdate`. Le moteur local de cette installation ou copie portable vérifie et prépare les fichiers avant de demander la fermeture. Les dossiers sont enregistrés lors de la fermeture normale. Une copie portable garde ses données et son updater après déplacement de tout le dossier ; les autres copies restent indépendantes.

La version 0.2.3 choisit explicitement le mode GitHub : dépôt accessible par HTTPS et vérifications SHA-256, sans signature cryptographique de release. Le dépôt configuré est public : les installateurs hors ligne, portables complets et assets de mise à jour sont lisibles sans connexion GitHub. Les recherches/téléchargements intégrés exigent cet accès public ; si le dépôt devient privé, utilisez les téléchargements authentifiés des paquets hors ligne. Un échec de recherche ne signifie pas que l’application est à jour.

Si une empreinte de fichier ne correspond pas, arrêtez et téléchargez de nouveau la release complète de confiance. Ne désactivez pas la vérification. Lorsqu’une version gérée précédente est disponible, utilisez le retour arrière CyInstaller de cette copie ; il conserve une version précédente et les données utilisateur déclarées. Les changements de paquet Debian utilisent APT avec le `.deb` local vérifié, sans ajouter de dépôt APT éditeur.

Changer le dossier par défaut ne déplace pas une installation existante. Pour déplacer une installation gérée, fermez l’application, sauvegardez les réglages et dossiers d’enquête hors du dossier du programme, désinstallez avec le moteur de cette copie en conservant les données, puis réinstallez dans le dossier choisi et vide. Vérifiez les réglages conservés et un dossier avant de retirer la sauvegarde. Ne renommez pas le dossier installé et ne réécrivez ni reçus ni registre. Si la destination est occupée, utilisez la procédure de désinstallation appropriée ; n’ajoutez pas de suffixe d’installeur au nom du produit. Les copies portables conservent leur déplacement distinct par dossier complet.

Une installation ou copie portable faisant déjà confiance à Ed25519 ou à une autorité racine refuse une mise à jour ordinaire vers le mode GitHub. Les paquets 0.2.2 préparés localement utilisaient Ed25519 ; ils n’ont pas été publiés comme release GitHub. Conservez une sauvegarde séparée des données. Pour un portable, extrayez la nouvelle archive dans un dossier distinct et transférez seulement `UserData`. Pour une copie installée, désinstallez en conservant les données, puis installez le setup hors ligne 0.2.4 de confiance dans un dossier vide. Gardez le profil existant ; ne recopiez pas `_cyinstall`, ne fabriquez pas de reçu et ne modifiez pas la confiance pour contourner le refus.
