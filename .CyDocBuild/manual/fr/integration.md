---
id: integration
title: Bibliothèque, interface et plugins
description: Bibliothèque, interface et plugins · CyVideoLab
section: Référence développeur
order: 5
sourceRevision: 1
---

## Lier la bibliothèque C++ {#library}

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

## Intégrer la vue CyUI {#cyui}

Compilez avec `CYVIDEOLAB_CYUI=ON` et liez `CyVideoLab::CyUI`. Fournissez un `PlaybackSource` et l’état du média actif à `ForensicView`. Associez le rapport avec `set_report` puis dessinez la vue dans la frame ImGui de l’hôte. Pour une disposition personnalisée, utilisez `draw_player`, `draw_timeline` et `draw_observations`. Réinitialisez le rapport au changement de média.

## Charger un plugin d’analyse {#plugins}

`AnalysisPlugin::load` prend le chemin explicite d’une DLL ou d’un module partagé POSIX compatible avec l’architecture de l’hôte. Les plugins s’exécutent avec les droits du processus hôte. Utilisez des binaires de confiance et placez les dépendances privées à côté de la DLL sous Windows. L’exemple dans `examples/source_duration` lit la durée de la source.

Incluez `cyvideolab/plugin_abi.h` et exportez `cyvideolab_plugin_v1` en liaison C. Utilisez un identifiant unique en minuscules séparées par des points. Le manifeste déclare le nom, la version, la licence SPDX, la source et les poids éventuels. Pour chaque poids, indiquez son identifiant, sa version, son URL HTTPS, son SHA-256, sa taille en octets, sa licence, l’URL de celle-ci et sa source. L’hôte fournit les chemins des poids vérifiés et un callback d’annulation coopérative.

Appelez une seule fois `publish_result` sur le thread d’analyse avec un objet JSON UTF-8 contenant `status`. Les observations indiquent `kind`, `alert` et les éléments de preuve éventuels. Les mesures contiennent un nom, une unité et un nombre ou null. Le manifeste est limité à 256 Kio et le résultat à 16 Mio. Dans l’application autonome, utilisez l’argument répétable `--plugin`.
