# Synthetic video (D3) — experimental plugin

This plugin measures the D3 statistic (Zheng et al., *D3: Training-Free AI-Generated Video Detection Using
Second-Order Features*, ICCV 2025, MIT) on the open video:

1. frames are sampled at 8 fps in windows of 16 frames (two seconds), up to six windows;
2. each frame is encoded by the CLIP ViT-L/14 image encoder of the face-manipulation model that CyVideoLab
   already downloads and verifies (`clip-face`, yermandy/deepfake-detection, MIT);
3. for each window, the plugin computes the distances between consecutive embeddings, their differences,
   and reports the standard deviation of those differences. Lower values mean smoother motion, which D3
   associates with generated video.

The plugin re-checks the size and SHA-256 of the weights in memory before loading them.

## Status: not installed with the application

On the labelled videos of `videos-test` (2026-11-23), the statistic did not separate generated video from
camera footage:

| Video | Origin | Median score |
| --- | --- | --- |
| `wan2-1-a.mp4` | Wan 2.1 | 3.35 |
| `wan2-1-b.mp4` | Wan 2.1 | 1.90 |
| `avatar-fr.mp4` | generated avatar | 4.42 |
| `fleurs.mp4` | camera | 1.54 |
| `discours-reference.mp4` | camera | 3.89 |

The camera footage `fleurs.mp4` scores lowest. The encoder is tuned for faces, the sample is tiny and the
generators are newer than those evaluated in the paper, so the result says little about D3 itself, but it
rules out shipping this score as an indicator. The desktop application therefore does not load it from its
plugins folder; load it explicitly to study it:

```sh
cyvideolab_desktop video.mp4 --plugin cyvideolab_synthetic_video.dll
cyvideolab_validation report video.mp4 report.json <model-cache> --plugin cyvideolab_synthetic_video.dll --plugins-only
```

The application instead reports provenance hints that do not depend on a model: a Content Credentials
(C2PA) manifest, the absence of camera tags, and a format identical to the default output of a known
generator (for example Wan 2.1: 81 frames at 16 fps in 832 × 480).
