---
id: assistant
title: AI chat and MCP
description: Connect an optional chat model or expose local analysis tools to an MCP client.
section: Using CyVideoLab
order: 5
parent: overview
previous: detectors
next: troubleshooting
revision: 4
---

## Connect Ollama {#ollama}

Show the **AI assistant** with **Ctrl+L**, enter your Ollama address and select a model with tool calling. The default is `http://127.0.0.1:11434`. Install the Ollama application and its model separately. Chat is optional; playback, examination and native analysis work without it.

Use **Analyze open video** to run the native detectors and configured plugins. Use **Explain report** to ask about the report already shown in the player. Ask for the detector, the displayed start and end time, and a measurement with its unit. Check the answer against the report.

The provider receives your conversation text and the report measurements requested by the model. The application processes the raw video and audio locally. Opening another video creates a new conversation for the connected model.

## Connect an MCP client {#mcp}

Open **MCP integration**, choose a media folder and use **Copy configuration**. Paste the entry into your MCP client. The client starts the desktop executable using `--mcp-stdio`, with the selected media root, optional plugins and model cache. The server resolves video and report paths inside the configured root.

The connection exposes five discovery, call and resource tools, or six when optional Code Mode is active. Start with `cy_tools_search` and `view:"categories"` to list categories and function counts. Search within `category:"forensics"`, load the required schema with `cy_tools_describe`, then invoke the chosen operation through `cy_tools_call` with `name` and `arguments`. Detector availability still depends on the build and weights. [Connection troubleshooting](doc:troubleshooting#connections).

| Tool | Use |
| --- | --- |
| `forensics.list_detectors` | Discover built-in detectors and configured plugins. |
| `media.inspect_video` | Read tracks, codec and duration for the given `video`. |
| `forensics.analyze_video` | Analyze `video` using optional `detectors` and `plugins` lists. |
| `reports.read_report` | Load `report` and match it to `video` by SHA-256. |
| `diagnostics.communication_status` | Read the SDK version and tool catalogue with `includeOperations: true`. |

Call `forensics.list_detectors`, then `media.inspect_video` before requesting analysis. Small reports arrive under `structuredContent.report`. For a larger report, read the URI in `structuredContent.resource.uri` using `cy_resources_read` or MCP `resources/read`. Follow the manifest's `firstUri`, then each chunk's `_meta["com.cymcp/chunk"].nextUri`. These resources are held in memory for five minutes.

Supply `grep:{text:"codec",limit:1,context_lines:1}` in `cy_tools_call` to receive matching result lines with context. Continue with `cy_resources_grep`, the returned `resource.uri`, `cursor:nextCursor` and the same search options. The native SDK keeps the result; pagination does not rerun the analysis.

Code Mode is enabled by default in the standard desktop build. When available, `cy_tools_execute` accepts an async JavaScript body using `await tools.call(name,args)` to chain API calls and return only useful data. It runs inside the application without a separate JavaScript runtime. The five gateway tools remain usable when Code Mode is off.

Code Mode and documentation discovery are enabled by default. The host can override these defaults by setting `CYVIDEOLAB_AI_CONFIG` to a configuration file before starting the application. MCP also accepts `--ai-config PATH` and `--code-mode`. Use `code_mode:false` or `documentation.enabled:false` in that file to disable a feature. The documentation index is discoverable with `view:"documentation"`; it contains the agent guide, the offline CyDoc reader and readable bilingual manual pages. Only entries marked `readable:true` can be read with `cy_resources_read`. Discovery does not load documents. External CLIs use the application's native MCP configuration; direct tool attachment depends on the client's actual capabilities.
