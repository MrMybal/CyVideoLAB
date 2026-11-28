---
id: reports
title: Timeline and reports
description: Seek to observations, understand detector statuses and save the right report.
section: Using CyVideoLab
order: 2
parent: overview
previous: quickstart
next: examination
revision: 2
---

## Navigate evidence {#timeline}

Click the ruler to seek, or click a marker to seek and open its measurements. Zoom with the mouse wheel and pan with the middle button. Disable **Alerts only** to see other observations. **View previous frame** is available for a disappearance with a recorded last visible region.

Use Space to play or pause, Left and Right to step by a frame, and Shift+Left/Right to move by one second. N and P select the next or previous observation. Ctrl+O opens video, Ctrl+I imports a report and Ctrl+S exports a report. The application checks the media SHA-256 before associating an imported report.

## Read the detector status first {#statuses}

| JSON status | Meaning | Next action |
| --- | --- | --- |
| `completed` | The detector ran; zero alerts is a valid result. | Review any observations and the detector's scope. |
| `insufficient_data` | The source did not provide enough usable evidence. | Read the detail: a silent clip or unsuitable face data can explain this. |
| `unavailable` | A required build feature or weight is absent. | Check [detectors and models](doc:detectors#models). |
| `failed` | The operation encountered an error. | Read its detail and follow [troubleshooting](doc:troubleshooting#detectors). |

Disabling **Alerts only** reveals non-alert observations; it does not create results for a detector that could not run.

## Choose an export {#exports}

**Save report** (Ctrl+S) saves detector data as JSON for later import and automation. **Export expert report** saves a self-contained HTML document with the examination's notes, bookmarks and snapshots; open it in a browser to print it to PDF. These outputs serve different tasks. See [case files](doc:examination#case) for saving your written findings.

## Interpret JSON {#json}

Schema v1 identifies the source by file name, size and SHA-256. Each detector reports `completed`, `insufficient_data`, `unavailable` or `failed`. A completed detector may return zero alerts. A report can contain native plugin results alongside the four built-in detectors.

Image numbers are zero-based. Numeric times use the source presentation clock. When present, `pts` includes the original ticks and time base. The player and the chat show time relative to the start of the video. Regions use the analysis raster and specify the affected frame. Measurements have a name and unit.
