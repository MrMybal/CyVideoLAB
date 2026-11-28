---
id: examination
title: Examen et dossiers
description: Comparer les images, examiner l’audio et conserver un constat traçable dans un dossier.
section: Utiliser CyVideoLab
order: 3
parent: reports
previous: reports
next: detectors#signals
sourceRevision: 3
---

Commencez avec une vidéo ouverte. L’examen des images, de l’audio et des métadonnées ne nécessite pas de rapport de détecteur. Dans **Examen**, choisissez le moment à étudier, puis ouvrez la page adaptée dans la barre latérale.

## Comparer deux images {#frames}

Objectif : comparer l’image précédant une modification suspectée avec celle qui la suit.

```steps
{"items":[{"title":"Choisir une référence","body":"Mettez en pause dans **Examen** avant l’événement. Ouvrez **Analyse d’image**, attendez le décodage et choisissez **Épingler comme référence**.","result":"La référence reste disponible lorsque vous changez d’image."},{"title":"Examiner le changement","body":"Avancez après l’événement et revenez dans **Analyse d’image**. Choisissez **Côte à côte avec la référence** ou **Différence avec la référence**.","result":"La vue compare l’image décodée courante avec la référence épinglée. Les zones claires de la différence indiquent des pixels modifiés, y compris par un mouvement ordinaire.","troubleshooting":"Si la comparaison est indisponible, épinglez d’abord une référence et vérifiez que les deux images ont les mêmes dimensions."},{"title":"Consigner le constat","body":"Vérifiez la vue **Originale** à côté des vues dérivées comme **Résidu de bruit**, **Contours** et **Luminance**. Notez le temps et les éléments visibles dans un [signet du dossier](doc:examination#case).","result":"Votre constat distingue les changements visibles de l’interprétation de leur cause."}]}
```

La molette zoome ; le glissement avec le bouton du milieu ou Espace déplace l’image. Le gain modifie l’affichage des vues dérivées. Le bruit, les contours et les pics de l’histogramme peuvent guider l’examen, mais varient aussi avec le mouvement, l’éclairage, le rééchantillonnage et la compression. **Ctrl+E** exporte l’image affichée par le lecteur ; utilisez la commande d’export de la page d’analyse d’image pour enregistrer sa vue dérivée.

## Examiner une piste audio {#audio}

Ouvrez **Audio** et sélectionnez une piste. Attendez le spectrogramme et la courbe de niveau. Le temps se lit horizontalement et la fréquence verticalement ; cliquez sur le spectrogramme pour déplacer le lecteur à cet instant. Réglez la **Dynamique** pour révéler les composantes faibles ou privilégier les plus fortes.

Comparez une rupture suspectée avec le son et la vidéo alentour. Un changement de bruit de fond ou de niveau peut avoir plusieurs causes. Une vidéo sans piste audio n’a pas de spectrogramme ; le lip-sync demande aussi de l’audio et des données de visage exploitables.

## Examiner l’identité et la chronologie {#inspection}

| Page | Question qu’elle aide à résoudre |
| --- | --- |
| **Synthèse** et **Métadonnées** | Quels sont l’identité du fichier, ses pistes et les logiciels déclarés ? Les tags peuvent être réécrits. |
| **Structure du conteneur** | Comment les éléments du conteneur sont-ils organisés ? |
| **Paquets et GOP** | Où sont les horodatages des paquets et les images clés ? Lancez **Analyser la structure GOP** pour l’analyse des GOP décodés. |
| **Événements temporels** | Où sont les coupes, gels, doublons ou écarts temporels ? Lancez **Détecter les événements temporels** pour les examiner. |

Utilisez ces vues pour recouper une observation. Une image clé ou un tag logiciel seul n’identifie pas une manipulation.

## Tenir un dossier et exporter les constats {#case}

Ouvrez **Dossier** une fois le SHA-256 de la vidéo disponible. Renseignez le numéro du dossier, l’examinateur, l’organisme et les notes. Ces champs et le journal horodaté sont enregistrés automatiquement. Le dossier suit l’empreinte du contenu : renommer ou déplacer le même fichier conserve son association.

Appuyez sur **B** sur l’image affichée pour ajouter un signet, puis donnez-lui un titre et un constat. Chaque signet conserve le temps et, lorsque le dossier est associé à son empreinte, un instantané. Si le calcul de l’empreinte était encore en cours, le signet peut ne pas avoir d’instantané ; ajoutez-en un nouveau après le calcul si vous avez besoin d’une image.

Choisissez **Exporter le rapport d’expertise** pour produire un rapport HTML autonome. Ouvrez-le dans un navigateur, relisez les notes et les instantanés, puis imprimez-le en PDF si nécessaire. Conservez la vidéo originale et le [rapport JSON des détecteurs](doc:reports#exports) avec vos constats.

Les dossiers résident dans `%APPDATA%\CyberAlien\CyVideoLab\cases` sous Windows ou `$XDG_DATA_HOME/CyberAlien/CyVideoLab/cases` sous Linux (`~/.local/share` si la variable est absente). Sauvegardez le dossier pour conserver les notes et les instantanés ; enregistrer le JSON des détecteurs ne sauvegarde pas le dossier d’enquête.

Dans une copie autonome `*-portable.zip`, les dossiers résident dans `UserData/data`, les préférences dans `UserData/config` et le cache local des modèles dans `UserData/cache`, relativement au dossier extrait de l’application. Gardez ce dossier au complet pour déplacer ou sauvegarder la copie portable. Son outil de mise à jour et **Aide → Rechercher des mises à jour** utilisent l’état propre à cette copie. Un argument explicite `--profile` sélectionne plutôt un profil séparé.

Sous Linux, un setup géré utilise `$XDG_CONFIG_HOME/CyberAlien/CyVideoLab/cases` (`~/.config` si la variable est absente) ; l’emplacement de données ci-dessus concerne les versions compilées sans installation gérée. Pour reprendre une enquête dans une nouvelle installation gérée, sauvegardez puis copiez son dossier vers cet emplacement lorsque l’application est fermée. Les dossiers existants ne sont pas déplacés automatiquement.
