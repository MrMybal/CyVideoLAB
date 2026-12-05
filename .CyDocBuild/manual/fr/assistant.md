---
id: assistant
title: Chat IA et MCP
description: Connecter un modèle de conversation optionnel ou exposer l’analyse locale à un client MCP.
section: Utiliser CyVideoLab
order: 5
parent: overview
previous: detectors
next: troubleshooting
sourceRevision: 4
---

## Connecter Ollama {#ollama}

Affichez l’**Assistant IA** avec **Ctrl+L**, indiquez l’adresse d’Ollama et choisissez un modèle compatible avec les appels d’outils. L’adresse par défaut est `http://127.0.0.1:11434`. Installez séparément Ollama et son modèle de conversation. Le chat est optionnel ; la lecture, l’examen et l’analyse native fonctionnent sans lui.

Choisissez **Analyser la vidéo ouverte** pour lancer les détecteurs natifs et les plugins configurés. Choisissez **Expliquer le rapport** pour interroger le rapport affiché. Demandez le détecteur, les horodatages de début et de fin et une mesure avec son unité. Comparez la réponse au rapport.

Le fournisseur reçoit le texte de la conversation et les mesures du rapport demandées par le modèle. L’application traite la vidéo et l’audio bruts localement. L’ouverture d’une autre vidéo crée une nouvelle conversation pour le modèle connecté.

## Connecter un client MCP {#mcp}

Ouvrez **Intégration MCP**, choisissez un dossier média puis sélectionnez **Copier la configuration**. Collez l’entrée dans votre client MCP. Le client lance l’exécutable en mode `--mcp-stdio` avec le dossier sélectionné, les plugins éventuels et le cache de modèles. Le serveur résout les chemins des vidéos et des rapports à l’intérieur du dossier configuré.

La connexion expose cinq outils de découverte, d’appel et de ressources, ou six lorsque Code Mode est actif. Commencez par `cy_tools_search` avec `view:"categories"` pour obtenir les catégories et leurs nombres de fonctions. Recherchez dans `category:"forensics"`, chargez le schéma nécessaire avec `cy_tools_describe`, puis invoquez l’opération choisie par `cy_tools_call` avec `name` et `arguments`. La disponibilité des détecteurs dépend toujours de la compilation et des poids. [Dépanner la connexion](doc:troubleshooting#connections).

| Outil | Utilisation |
| --- | --- |
| `forensics.list_detectors` | Découvrir les détecteurs intégrés et les plugins configurés. |
| `media.inspect_video` | Lire les pistes, codecs et durées du fichier `video`. |
| `forensics.analyze_video` | Analyser `video` avec des listes `detectors` et `plugins` facultatives. |
| `reports.read_report` | Charger `report` et vérifier son association à `video` par SHA-256. |
| `diagnostics.communication_status` | Lire la version du SDK et le catalogue avec `includeOperations: true`. |

Appelez `forensics.list_detectors`, puis `media.inspect_video` avant de demander l’analyse. Les petits rapports arrivent sous `structuredContent.report`. Pour un rapport volumineux, lisez `structuredContent.resource.uri` avec `cy_resources_read` ou MCP `resources/read`. Suivez `firstUri` dans le manifeste, puis `_meta["com.cymcp/chunk"].nextUri` dans chaque fragment. Ces ressources sont conservées cinq minutes en mémoire.

Fournissez `grep:{text:"codec",limit:1,context_lines:1}` dans `cy_tools_call` pour recevoir les lignes correspondantes avec leur contexte. Continuez avec `cy_resources_grep`, le `resource.uri` retourné, `cursor:nextCursor` et les mêmes options de recherche. Le SDK natif conserve le résultat ; la pagination ne relance pas l’analyse.

Code Mode est activé par défaut dans la compilation standard du lecteur. Lorsqu’il est disponible, `cy_tools_execute` accepte un corps JavaScript asynchrone utilisant `await tools.call(name,args)` pour enchaîner des API et retourner seulement les données utiles. L’exécution appartient à l’application, sans runtime JavaScript séparé. Les cinq outils du gateway restent utilisables lorsque Code Mode est désactivé.

Code Mode et la découverte documentaire sont activés par défaut. L’hôte peut modifier ces réglages en définissant `CYVIDEOLAB_AI_CONFIG` avec un fichier de configuration avant de lancer l’application. MCP accepte aussi `--ai-config PATH` et `--code-mode`. Utilisez `code_mode:false` ou `documentation.enabled:false` dans ce fichier pour désactiver une fonction. L’index documentaire se découvre avec `view:"documentation"` ; il contient le guide IA, le lecteur CyDoc hors ligne et les pages bilingues lisibles du manuel. Seules les entrées `readable:true` se lisent avec `cy_resources_read`. La découverte ne charge pas les documents. Les CLI externes utilisent la configuration MCP native de l’application ; l’attachement direct d’outils dépend des capacités réelles du client.
