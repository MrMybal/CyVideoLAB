---
id: assistant
title: Chat IA et MCP
description: Chat IA et MCP · CyVideoLab
section: Utiliser CyVideoLab
order: 3
parent: overview
sourceRevision: 1
---

## Connecter Ollama {#ollama}

Ouvrez **Chat IA**, indiquez l’adresse d’Ollama et choisissez un modèle compatible avec les appels d’outils. L’adresse par défaut est `http://127.0.0.1:11434`. Installez séparément Ollama et son modèle de conversation.

Choisissez **Analyser la vidéo ouverte** pour lancer les détecteurs natifs et les plugins configurés. Choisissez **Expliquer le rapport** pour interroger le rapport affiché. Demandez le détecteur, les horodatages de début et de fin et une mesure avec son unité. Comparez la réponse au rapport.

Le fournisseur reçoit le texte de la conversation et les mesures du rapport demandées par le modèle. L’application traite la vidéo et l’audio bruts localement. L’ouverture d’une autre vidéo crée une nouvelle conversation pour le modèle connecté.

## Connecter un client MCP {#mcp}

Ouvrez **MCP**, choisissez un dossier média puis sélectionnez **Copier la configuration**. Collez l’entrée dans votre client MCP. Le client lance l’exécutable en mode `--mcp-stdio` avec le dossier sélectionné, les plugins éventuels et le cache de modèles. Le serveur résout les chemins des vidéos et des rapports à l’intérieur du dossier configuré.

| Outil | Utilisation |
| --- | --- |
| `cyvideolab_list_detectors` | Découvrir les détecteurs intégrés et les plugins configurés. |
| `cyvideolab_inspect_video` | Lire les pistes, codecs et durées du fichier `video`. |
| `cyvideolab_analyze_video` | Analyser `video` avec des listes `detectors` et `plugins` facultatives. |
| `cyvideolab_read_report` | Charger `report` et vérifier son association à `video` par SHA-256. |
| `ai_communication_status` | Lire les versions chargées et le catalogue avec `includeOperations: true`. |

Les petits rapports arrivent sous `structuredContent.report`. Pour un rapport volumineux, lisez `structuredContent.resource.uri` avec `resources/read`. Suivez `firstUri` dans le manifeste, puis `_meta["com.cymcp/chunk"].nextUri` dans chaque fragment. Ces ressources sont conservées cinq minutes en mémoire.
