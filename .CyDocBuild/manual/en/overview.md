---
id: overview
title: Overview
description: Overview · CyVideoLab
section: Using CyVideoLab
order: 0
revision: 1
---

## Start an analysis {#getting-started}

CyVideoLab measures and locates signals in a video. The standalone application brings the player, timeline, observations and optional AI chat into one workspace.

1. Choose **Open video** or drop an MP4, MOV or MKV file into the application.
2. Choose **Analyze** to run the available detectors. Use **Models** to download the optional weights on demand.
3. Click a marker in the timeline to seek to the associated observation. Double-check the selected evidence in the player.
4. Use **Save report** to export the versioned JSON. To reopen it later, load the same video and choose **Open report**.

```image
{"id":"timeline","src":"assets/timeline-en.png","alt":"CyVideoLab showing the object removal alert at 00:00.400 in the timeline","controls":"minimal"}
```

Try the supplied synthetic clip `videos-test/03-montages-et-controles/objet-efface.mkv`. Its moving square disappears at 00:00.400. Compare the result with `objet-present.mkv`, where the object remains visible.

See [playback and reports](doc:reports#timeline), [detector interpretation](doc:detectors#signals), or [connect the AI chat](doc:assistant#ollama).
