---
id: quickstart
title: Your first analysis
description: Locate a known disappearance, compare the control clip and reopen a saved report.
section: Using CyVideoLab
order: 1
parent: overview
previous: overview#getting-started
next: reports#timeline
revision: 3
---

## Install and open the application {#installation}

Download the 0.2.3 package for your platform from the application's public GitHub release. Windows uses the `.exe` setup. On Ubuntu 24.04 x64, use the `.run` for a user installation (`chmod +x` then run it), or `sudo apt install ./CyVideoLab-0.2.3-linux-x64.deb` for a machine-wide installation. The Debian package adds no publisher APT source.

The Windows setup proposes `%LOCALAPPDATA%\Programs\CyVideoLab`; the Linux `.run` proposes `~/.local/opt/CyVideoLab`. Both keep the name **CyVideoLab** and let you select another writable folder. Program Files is not required. The `.deb` uses the fixed system location `/opt/mrmybal.cyvideolab`; choose the `.run` if you need a custom location.

For a portable, extract the entire `*-portable.zip`, then launch `bin/cyvideolab_desktop` (`.exe` on Windows). Keep `UserData`, `_cyinstall` and `CyInstallerUpdate` with this copy when moving it. The `*-portable-payload.zip` file is for updates, not the initial launch.

The application opens with the offline help available through F1. Detector weights and Ollama models are separate downloads. A private release repository prevents integrated online update checks/downloads; see [updates and recovery](doc:troubleshooting#updates).

## Prepare the example {#prepare}

Goal: locate a disappearing square, examine the surrounding frames and save the observations. Start with a running desktop build that includes OpenCV motion support. The object-removal example needs no detector weights or AI connection.

Use `videos-test/03-montages-et-controles/objet-efface.mkv` from the source checkout. Keep `objet-present.mkv` from the same folder for comparison. These sample videos belong to the repository; they are not included in this manual's export. With another video, the workflow is the same but the expected times and results differ.

## Locate and save the observation {#walkthrough}

```steps
{"items":[{"title":"Open the sample","body":"Choose **Open video** or press **Ctrl+O**, then select `objet-efface.mkv`.","result":"The video opens and **Overview** shows its identity and tracks. No detector report is required to play it.","troubleshooting":"If opening fails, check the file and the [decoder/runtime guidance](doc:troubleshooting#opening)."},{"title":"Run the analysis","body":"Press **Ctrl+R** and wait for the operation to finish. Open **Detectors** to read each status.","result":"With motion support available, object removal completes and reports the square's disappearance. Other detectors can be unavailable or lack suitable data on this synthetic clip.","troubleshooting":"Read the detector's detail before installing anything. See [missing results](doc:troubleshooting#detectors)."},{"title":"Review the disappearance","body":"In **Review**, select the object-removal marker at **00:00.400**. Inspect the measurements and use **View previous frame** when offered, or step with Left and Right.","result":"The example alert spans **00:00.400–00:00.440**. Compare the last visible square with the frame where it is absent.","troubleshooting":"If no marker is visible, check the detector status and the **Alerts only** filter in [Timeline and reports](doc:reports#timeline)."},{"title":"Save and reopen the report","body":"Press **Ctrl+S** to save JSON. Open the same video again, then press **Ctrl+I** and choose that report.","result":"The report is associated with the video after its SHA-256 matches. Observations return without running the detectors again.","troubleshooting":"A [source mismatch](doc:troubleshooting#reports) requires the original video, even if another file has the same name."}]}
```

## Compare the intact movement {#control}

Open `objet-present.mkv` and run the analysis again. The square remains visible and the object-removal detector should complete without an alert for disappearance. Opening another video clears the previous report; inspect the new detector status before comparing the results.

For your own examination, keep a [bookmark and a written observation](doc:examination#case). Use the [detector guide](doc:detectors#signals) to understand what a signal can and cannot explain.
