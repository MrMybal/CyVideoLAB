---
id: examination
title: Examination and case files
description: Compare frames, inspect audio and record a traceable observation in a case.
section: Using CyVideoLab
order: 3
parent: reports
previous: reports
next: detectors#signals
revision: 3
---

Start with a video open. You can examine frames, audio and metadata without a detector report. Use **Review** to choose the moment to investigate, then select the appropriate page in the sidebar.

## Compare two frames {#frames}

Goal: compare the image before a suspected edit with the image after it.

```steps
{"items":[{"title":"Choose a reference","body":"Pause in **Review** before the event. Open **Frame analysis**, wait for decoding and choose **Pin as reference**.","result":"The reference stays available while you move to another frame."},{"title":"Inspect the change","body":"Move past the event and return to **Frame analysis**. Choose **Side by side with reference** or **Difference with reference**.","result":"The view compares the current decoded frame with the pinned one. Bright areas in the difference indicate changed pixels, including ordinary movement.","troubleshooting":"If comparison is unavailable, pin a reference first and check that both images have matching dimensions."},{"title":"Record the finding","body":"Check **Original** alongside derived views such as **Noise residual**, **Edges** and **Luma**. Record the time and what is visible in a [case bookmark](doc:examination#case).","result":"Your observation distinguishes visible changes from an interpretation of their cause."}]}
```

Wheel zooms the image; middle drag or Space+drag pans it. Gain changes the display of derived views. Noise, contours and histogram peaks can guide examination, but also vary with motion, lighting, resampling and compression. **Ctrl+E** exports the displayed player frame; use the frame-analysis page's export control to save its derived view.

## Examine an audio track {#audio}

Open **Audio** and select a track. Wait for the spectrogram and level curve. Time runs horizontally and frequency vertically; click the spectrogram to move the player to that moment. Adjust **Dynamic range** to expose quieter components or emphasize the loudest ones.

Compare a suspected break with the surrounding sound and video. A change in background noise or level can have several causes. A video with no audio track has no spectrogram; lip-sync needs usable audio and face data as well.

## Inspect identity and timing {#inspection}

| Page | Question it helps answer |
| --- | --- |
| **Overview** and **Metadata** | What are the file identity, tracks and declared software tags? Tags can be rewritten. |
| **Container structure** | How are the container's elements arranged? |
| **Packets and GOP** | Where are packet timestamps and keyframes? Run **Analyze GOP structure** for the decoded GOP analysis. |
| **Temporal events** | Where are cuts, freezes, duplicates or timing gaps? Run **Detect temporal events** to inspect them. |

Use these views to corroborate an observation. A keyframe or a software tag alone does not identify a manipulation.

## Keep a case and export findings {#case}

Open **Case** once the video's SHA-256 is available. Enter the case number, examiner, organisation and notes. These fields and the timestamped journal are saved automatically. The case follows the video's content hash, so renaming or moving the same file retains its association.

Press **B** on the displayed frame to add a bookmark, then give it a title and observation. Each bookmark records the time and, when the case is bound to its hash, a snapshot. If the hash was still being computed, the bookmark may have no snapshot; add a new bookmark after hashing finishes when an image is needed.

Choose **Export expert report** for a self-contained HTML report. Open it in a browser, review the notes and snapshots, then print to PDF if needed. Keep the original video and [JSON detector report](doc:reports#exports) alongside your findings.

Case data lives under `%APPDATA%\CyberAlien\CyVideoLab\cases` on Windows or `$XDG_DATA_HOME/CyberAlien/CyVideoLab/cases` on Linux (`~/.local/share` when unset). Back up the case folder to preserve notes and snapshots; saving detector JSON does not back up the case.

In an autonomous `*-portable.zip` copy, cases live in `UserData/data`, preferences in `UserData/config` and the local model cache in `UserData/cache`, relative to the extracted application folder. Keep that entire folder when moving or backing up the portable copy. Its bundled updater and **Help → Check for updates** use that copy's own state. An explicit `--profile` argument selects a separate profile instead.

On Linux, a managed setup uses `$XDG_CONFIG_HOME/CyberAlien/CyVideoLab/cases` (`~/.config` when unset); the data location above applies to unmanaged source builds. To bring an existing investigation into a newly managed installation, back it up and copy its case folder to the managed location while the application is closed. Existing folders are not moved automatically.
