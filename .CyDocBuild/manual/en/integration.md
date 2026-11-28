---
id: integration
title: Library, UI and plugins
description: Choose an integration point, link the public API and supply analysis plugins.
section: Developer reference
order: 11
parent: build
previous: build#desktop
next:
revision: 2
---

## Link the C++ library {#library}

Use the library for in-process analysis, CyUI for an embedded player and timeline, and native plugins to add analysis results. Use [MCP](doc:assistant#mcp) when another application should request analysis through a separate process. [Build and install](doc:build#dependencies) supplies the dependencies first.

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

## Integration map {#integration-map}

The library produces reports; plugins contribute results, CyUI presents them, and MCP accepts requests from external clients. The map links to the relevant guide. Open its text view to read descriptions and connections, or choose **Explore graph** to pan and zoom. Escape leaves exploration.

```graph
{"id":"integration-map","title":"CyVideoLab integration points","controls":"minimal","nodes":[{"id":"plugin","title":"Native plugin","description":"Adds analysis results through the versioned C ABI.","x":0,"y":0,"outputs":[{"id":"result","label":"Result","type":"data"}],"link":"doc:integration#plugins"},{"id":"library","title":"C++20 library","description":"Analyzes media and produces a versioned report.","x":320,"y":0,"inputs":[{"id":"plugin","label":"Plugin result","type":"data"},{"id":"request","label":"Request","type":"exec"}],"outputs":[{"id":"report","label":"Report","type":"data"}],"link":"doc:integration#library"},{"id":"cyui","title":"CyUI view","description":"Displays the report and keeps playback synchronized with observations.","x":640,"y":0,"inputs":[{"id":"report","label":"Report","type":"data"}],"link":"doc:integration#cyui"},{"id":"mcp","title":"MCP server","description":"Exposes local inspection and analysis to an external client.","x":320,"y":260,"outputs":[{"id":"request","label":"Request","type":"exec"}],"link":"doc:assistant#mcp"}],"links":[{"from":["plugin","result"],"to":["library","plugin"]},{"from":["library","report"],"to":["cyui","report"]},{"from":["mcp","request"],"to":["library","request"]}]}
```

## Embed the CyUI view {#cyui}

Build with `CYVIDEOLAB_CYUI=ON` and link `CyVideoLab::CyUI`. Supply a `PlaybackSource` and its active media state to `ForensicView`. Associate the report with `set_report` and draw the view in the host ImGui frame. Use `draw_player`, `draw_timeline` and `draw_observations` for a custom layout. Clear the report when switching media.

## Load an analysis plugin {#plugins}

`AnalysisPlugin::load` takes an explicit path to a DLL or POSIX shared module matching the host architecture. Plugins execute with the host process's rights. Use a trusted binary and load private DLL dependencies next to the plugin on Windows. The sample module in `examples/source_duration` reads the source duration.

Include `cyvideolab/plugin_abi.h` and export `cyvideolab_plugin_v1` with C linkage. Use a unique dotted lowercase identifier. The manifest declares its name, version, SPDX license, source and optional model weights. For each weight, supply the ID, version, HTTPS download URL, SHA-256, byte size, license, license URL and source. The host provides verified model paths and a cooperative cancellation callback.

Call `publish_result` once from the analysis thread with one UTF-8 JSON object containing `status`. Observations carry `kind`, `alert` and optional evidence. Measurements carry a name, unit and number or null. Manifest and result limits are 256 KiB and 16 MiB. In the desktop, pass the repeatable `--plugin` argument.
