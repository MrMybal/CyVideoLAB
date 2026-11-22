---
id: reports
title: Timeline and reports
description: Timeline and reports · CyVideoLab
section: Using CyVideoLab
order: 1
parent: overview
revision: 1
---

## Navigate evidence {#timeline}

Click the ruler to seek, or click a marker to seek and open its measurements. Zoom with the mouse wheel and pan with the middle button. Disable **Alerts only** to see other observations. **View previous frame** is available for a disappearance with a recorded last visible region.

Use Space to play or pause, Left and Right to step by a frame. Ctrl+O opens video, Ctrl+I imports a report and Ctrl+S exports a report. The application checks the media SHA-256 before associating an imported report.

## Interpret JSON {#json}

Schema v1 identifies the source by file name, size and SHA-256. Each detector reports `completed`, `insufficient_data`, `unavailable` or `failed`. A completed detector may return zero alerts. A report can contain native plugin results alongside the four built-in detectors.

Image numbers are zero-based. Numeric times use the source presentation clock. When present, `pts` includes the original ticks and time base. The player and the chat show time relative to the start of the video. Regions use the analysis raster and specify the affected frame. Measurements have a name and unit.
