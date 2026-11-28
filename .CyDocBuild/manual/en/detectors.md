---
id: detectors
title: Detectors and models
description: Understand the four signals and install only the detector weights you need.
section: Using CyVideoLab
order: 4
parent: overview
previous: examination
next: assistant
revision: 3
---

## Interpret the signals {#signals}

| Detector | Signal | What affects it |
| --- | --- | --- |
| Face-swap | CLIP scores on sampled face crops | The domain and threshold affect the result. Several kinds of face manipulation may raise the score. |
| Lip-sync | Offset between lip opening and audio activity | A positive value means that audio follows the visible movement. Dubbing, voice-over and existing edits can explain it. |
| Object removal | A local moving object disappears and stays absent | Occlusion, motion outside the search area and continuous inpainting can affect detection. |
| Double compression | An H.264 P-frame pattern consistent with a previous GOP | Aligned GOPs, adaptive encoding and naturally periodic content affect sensitivity or specificity. |

Read findings as evidence to review in context. A keyframe reflects an encoding decision. An encoder tag is declared metadata. Estimates from rPPG, audio activity and optical flow require domain-specific interpretation.

Start with the [detector status](doc:reports#statuses), then inspect the reported interval and measurements. A positive lip-sync offset is a time offset, not a probability. A CLIP score depends on its classifier and threshold; it is not a general probability that the entire video is artificial. Compare a suspected signal with suitable control footage.

## Install detector weights {#models}

Install [CyModelHub](https://github.com/MrMybal/CyModelHub/releases/latest). Open **Models** to search the shared catalogue and install or verify the required weights. YuNet is used for face tracking. Add Face Mesh for lip-sync and the CLIP weights for face-swap. Use a build with the matching detector enabled.

Object removal and H.264 double-compression do not need downloaded neural-network weights. Ollama's conversation model is separate from detector weights. After installing or verifying weights, rerun the analysis to produce a new report. [Resolve an unavailable detector](doc:troubleshooting#detectors).

Desktop analyses, including MCP requests, resolve the exact weights through CyModelHub, open the shared paths read-only and verify the size and SHA-256 from the pinned manifest. Set `CYMODELHUB_SERVICE` to point to a custom service executable. The desktop can also read previously downloaded weights from `--model-cache`. The standalone validator uses that local cache. [Build details](doc:build#dependencies)
