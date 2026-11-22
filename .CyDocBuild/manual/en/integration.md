---
id: integration
title: Library, UI and plugins
description: Library, UI and plugins · CyVideoLab
section: Developer reference
order: 5
revision: 1
---

## Link the C++ library {#library}

```cmake
find_package(CyVideoLab 0.2 CONFIG REQUIRED)
target_link_libraries(my_application PRIVATE CyVideoLab::CyVideoLab)
```

```cpp
#include <cyvideolab/cyvideolab.hpp>

const cyvideolab::ModelCache cache("model-cache");
const auto report = cyvideolab::build_forensic_report("video.mp4", {}, &cache);
const auto json = cyvideolab::forensic_report_json(report);
```

| API | Use |
| --- | --- |
| `inspect_media`, `inspect_container`, `software_traces` | Tracks, codec/container metadata, and recognized encoder or XMP locations. |
| `visit_packets`, `visit_video_frames`, `visit_audio_frames` | Stream packets or decoded data with timestamps. The frame views are valid for the duration of the callback. |
| `visit_gops`, `analyze_timeline` | Keyframes, cuts, duplicates, freezes and presentation gaps. |
| `analyze_motion`, `visit_motion`, `measure_projective_consistency` | Optical flow, compensated differences and analyst-selected reflection or shadow correspondences. |
| `visit_faces`, `detect_blinks`, `estimate_pulse` | YuNet tracks, blink estimated from an opening curve, and an experimental skin-color pulse estimate. |
| `audio_rms`, `estimate_activity_offset` | Audio activity and correlation with a caller-provided mouth-activity signal. |
| `build_forensic_report`, `build_forensic_report_with_plugins` | Produce the versioned report. Use `ReportOptions::detectors` to select a subset. |
| `sha256_file`, `ModelCache`, `https_transport` | Verify files and explicitly download pinned weights. |

## Embed the CyUI view {#cyui}

Build with `CYVIDEOLAB_CYUI=ON` and link `CyVideoLab::CyUI`. Supply a `PlaybackSource` and its active media state to `ForensicView`. Associate the report with `set_report` and draw the view in the host ImGui frame. Use `draw_player`, `draw_timeline` and `draw_observations` for a custom layout. Clear the report when switching media.

## Load an analysis plugin {#plugins}

`AnalysisPlugin::load` takes an explicit path to a DLL or POSIX shared module matching the host architecture. Plugins execute with the host process's rights. Use a trusted binary and load private DLL dependencies next to the plugin on Windows. The sample module in `examples/source_duration` reads the source duration.

Include `cyvideolab/plugin_abi.h` and export `cyvideolab_plugin_v1` with C linkage. Use a unique dotted lowercase identifier. The manifest declares its name, version, SPDX license, source and optional model weights. For each weight, supply the ID, version, HTTPS download URL, SHA-256, byte size, license, license URL and source. The host provides verified model paths and a cooperative cancellation callback.

Call `publish_result` once from the analysis thread with one UTF-8 JSON object containing `status`. Observations carry `kind`, `alert` and optional evidence. Measurements carry a name, unit and number or null. Manifest and result limits are 256 KiB and 16 MiB. In the desktop, pass the repeatable `--plugin` argument.
