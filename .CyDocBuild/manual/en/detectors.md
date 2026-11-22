---
id: detectors
title: Detectors and models
description: Detectors and models · CyVideoLab
section: Using CyVideoLab
order: 2
parent: overview
revision: 1
---

## Interpret the signals {#signals}

| Detector | Signal | What affects it |
| --- | --- | --- |
| Face-swap | CLIP scores on sampled face crops | The domain and threshold affect the result. Several kinds of face manipulation may raise the score. |
| Lip-sync | Offset between lip opening and audio activity | A positive value means that audio follows the visible movement. Dubbing, voice-over and existing edits can explain it. |
| Object removal | A local moving object disappears and stays absent | Occlusion, motion outside the search area and continuous inpainting can affect detection. |
| Double compression | An H.264 P-frame pattern consistent with a previous GOP | Aligned GOPs, adaptive encoding and naturally periodic content affect sensitivity or specificity. |

Read findings as evidence to review in context. A keyframe reflects an encoding decision. An encoder tag is declared metadata. Estimates from rPPG, audio activity and optical flow require domain-specific interpretation.

## Install detector weights {#models}

Open **Models** and download the required weights. The app verifies the size and SHA-256 against the pinned manifest. YuNet is used for face tracking. Add Face Mesh for lip-sync and the CLIP weights for face-swap. Use a downloaded build with the matching detector enabled.

For shared local use across the desktop and validation tool, point both to the same model cache. Use `--model-cache` to select it and `--ca-bundle` when the configured HTTPS transport needs an external PEM bundle. [Build details](doc:build#dependencies)
