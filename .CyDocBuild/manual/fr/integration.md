---
id: integration
title: Bibliothèque, interface et plugins
description: Choisir un point d’intégration, lier l’API publique et ajouter des plugins d’analyse.
section: Référence développeur
order: 11
parent: build
previous: build#desktop
next:
sourceRevision: 2
---

## Lier la bibliothèque C++ {#library}

Utilisez la bibliothèque pour l’analyse dans le processus, CyUI pour intégrer le lecteur et la chronologie, et les plugins natifs pour ajouter des résultats. Utilisez [MCP](doc:assistant#mcp) lorsqu’une autre application doit demander une analyse à un processus séparé. [Compiler et installer](doc:build#dependencies) fournit d’abord les dépendances.

```cmake
find_package(CyVideoLab 0.2 CONFIG REQUIRED)
target_link_libraries(mon_application PRIVATE CyVideoLab::CyVideoLab)
```

```cpp
#include <cyvideolab/cyvideolab.hpp>

const cyvideolab::ModelCache cache("model-cache");
const auto report = cyvideolab::build_forensic_report("video.mp4", {}, &cache);
const auto json = cyvideolab::forensic_report_json(report);
```

| API | Utilisation |
| --- | --- |
| `inspect_media`, `inspect_container`, `software_traces` | Pistes, métadonnées des codecs et conteneurs, emplacements reconnus d’encodeur ou de XMP. |
| `visit_packets`, `visit_video_frames`, `visit_audio_frames` | Parcourir les paquets et données décodées avec leurs horodatages. Les vues d’images sont valides pendant le callback. |
| `visit_gops`, `analyze_timeline` | Images clés, coupes, doublons, gels et écarts de présentation. |
| `analyze_motion`, `visit_motion`, `measure_projective_consistency` | Flux optique, différences compensées et correspondances dans les ombres ou reflets sélectionnées par l’analyste. |
| `visit_faces`, `detect_blinks`, `estimate_pulse` | Pistes YuNet, clignements estimés à partir d’une courbe d’ouverture et estimation expérimentale du pouls par la couleur de la peau. |
| `audio_rms`, `estimate_activity_offset` | Activité audio et corrélation avec un signal d’activité de la bouche fourni par l’appelant. |
| `build_forensic_report`, `build_forensic_report_with_plugins` | Produire le rapport versionné. Choisir un sous-ensemble avec `ReportOptions::detectors`. |
| `sha256_file`, `ModelCache`, `https_transport` | Vérifier les fichiers et télécharger explicitement des poids épinglés. |

## Carte d’intégration {#integration-map}

La bibliothèque produit les rapports ; les plugins apportent leurs résultats, CyUI les affiche et MCP accepte les demandes de clients externes. La carte renvoie aux guides utiles. Ouvrez sa vue textuelle pour lire les descriptions et les connexions, ou choisissez **Explorer le graphe** pour déplacer et zoomer. Échap quitte l’exploration.

```graph
{"id":"integration-map","title":"Points d’intégration de CyVideoLab","controls":"minimal","nodes":[{"id":"plugin","title":"Plugin natif","description":"Ajoute des résultats d’analyse par l’ABI C versionnée.","x":0,"y":0,"outputs":[{"id":"result","label":"Résultat","type":"data"}],"link":"doc:integration#plugins"},{"id":"library","title":"Bibliothèque C++20","description":"Analyse le média et produit un rapport versionné.","x":320,"y":0,"inputs":[{"id":"plugin","label":"Résultat du plugin","type":"data"},{"id":"request","label":"Demande","type":"exec"}],"outputs":[{"id":"report","label":"Rapport","type":"data"}],"link":"doc:integration#library"},{"id":"cyui","title":"Vue CyUI","description":"Affiche le rapport et synchronise la lecture avec les observations.","x":640,"y":0,"inputs":[{"id":"report","label":"Rapport","type":"data"}],"link":"doc:integration#cyui"},{"id":"mcp","title":"Serveur MCP","description":"Expose l’inspection et l’analyse locales à un client externe.","x":320,"y":260,"outputs":[{"id":"request","label":"Demande","type":"exec"}],"link":"doc:assistant#mcp"}],"links":[{"from":["plugin","result"],"to":["library","plugin"]},{"from":["library","report"],"to":["cyui","report"]},{"from":["mcp","request"],"to":["library","request"]}]}
```

## Intégrer la vue CyUI {#cyui}

Compilez avec `CYVIDEOLAB_CYUI=ON` et liez `CyVideoLab::CyUI`. Fournissez un `PlaybackSource` et l’état du média actif à `ForensicView`. Associez le rapport avec `set_report` puis dessinez la vue dans la frame ImGui de l’hôte. Pour une disposition personnalisée, utilisez `draw_player`, `draw_timeline` et `draw_observations`. Réinitialisez le rapport au changement de média.

## Charger un plugin d’analyse {#plugins}

`AnalysisPlugin::load` prend le chemin explicite d’une DLL ou d’un module partagé POSIX compatible avec l’architecture de l’hôte. Les plugins s’exécutent avec les droits du processus hôte. Utilisez des binaires de confiance et placez les dépendances privées à côté de la DLL sous Windows. L’exemple dans `examples/source_duration` lit la durée de la source.

Incluez `cyvideolab/plugin_abi.h` et exportez `cyvideolab_plugin_v1` en liaison C. Utilisez un identifiant unique en minuscules séparées par des points. Le manifeste déclare le nom, la version, la licence SPDX, la source et les poids éventuels. Pour chaque poids, indiquez son identifiant, sa version, son URL HTTPS, son SHA-256, sa taille en octets, sa licence, l’URL de celle-ci et sa source. L’hôte fournit les chemins des poids vérifiés et un callback d’annulation coopérative.

Appelez une seule fois `publish_result` sur le thread d’analyse avec un objet JSON UTF-8 contenant `status`. Les observations indiquent `kind`, `alert` et les éléments de preuve éventuels. Les mesures contiennent un nom, une unité et un nombre ou null. Le manifeste est limité à 256 Kio et le résultat à 16 Mio. Dans l’application autonome, utilisez l’argument répétable `--plugin`.
