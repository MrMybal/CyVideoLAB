---
id: assistant
title: AI chat and MCP
description: AI chat and MCP · CyVideoLab
section: Using CyVideoLab
order: 3
parent: overview
revision: 1
---

## Connect Ollama {#ollama}

Open **AI chat**, enter your Ollama address and select a model with tool calling. The default is `http://127.0.0.1:11434`. Install the Ollama application and its model separately.

Use **Analyze open video** to run the native detectors and configured plugins. Use **Explain report** to ask about the report already shown in the player. Ask for the detector, the displayed start and end time, and a measurement with its unit. Check the answer against the report.

The provider receives your conversation text and the report measurements requested by the model. The application processes the raw video and audio locally. Opening another video creates a new conversation for the connected model.

## Connect an MCP client {#mcp}

Open **MCP**, choose a media folder and use **Copy configuration**. Paste the entry into your MCP client. The client starts the desktop executable using `--mcp-stdio`, with the selected media root, optional plugins and model cache. The server resolves video and report paths inside the configured root.

| Tool | Use |
| --- | --- |
| `cyvideolab_list_detectors` | Discover built-in detectors and configured plugins. |
| `cyvideolab_inspect_video` | Read tracks, codec and duration for the given `video`. |
| `cyvideolab_analyze_video` | Analyze `video` using optional `detectors` and `plugins` lists. |
| `cyvideolab_read_report` | Load `report` and match it to `video` by SHA-256. |
| `ai_communication_status` | Read the loaded versions and tool catalogue with `includeOperations: true`. |

Small reports arrive under `structuredContent.report`. For a larger report, read the URI in `structuredContent.resource.uri` using `resources/read`. Follow the manifest's `firstUri`, then each chunk's `_meta["com.cymcp/chunk"].nextUri`. These resources are held in memory for five minutes.
