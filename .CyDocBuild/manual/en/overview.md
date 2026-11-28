---
id: overview
title: Overview
description: Understand the workspace and choose a first analysis or an integration guide.
section: Using CyVideoLab
order: 0
previous:
next: quickstart
revision: 2
---

CyVideoLab helps you examine signals of video manipulation. Its desktop workspace combines a player, detector observations, frame and audio examination, and an investigation case. Developers can also use the C++20 library, embed the CyUI view or add native plugins.

An alert identifies something to examine in context. It does not establish how a video was made. A completed analysis with no alerts also does not establish authenticity: check which detectors ran and which signals they cover.

## Start an analysis {#getting-started}

Open a video, run the analysis with **Ctrl+R**, then select an observation in **Review**. Follow [your first analysis](doc:quickstart) for a short tutorial with a supplied control clip and visible results at each step.

```image
{"id":"timeline","src":"assets/timeline-en.png","alt":"CyVideoLab showing the object removal alert at 00:00.400 in the timeline","controls":"minimal"}
```

The screenshot locates an object disappearance in the synthetic example. [Timeline and reports](doc:reports#timeline) explains seeking, measurements and report export.

## Follow the evidence {#workflow}

```diagram
{"type":"flow","title":"From a video to a documented observation","description":"Keep the source identity, review detector signals and record what you actually observe.","nodes":[{"id":"open","label":"Open video","x":0,"y":0,"link":"doc:quickstart#prepare"},{"id":"analyze","label":"Run detectors","x":230,"y":0,"link":"doc:detectors#signals"},{"id":"review","label":"Examine evidence","x":460,"y":0,"link":"doc:examination#frames"},{"id":"record","label":"Save findings","x":690,"y":0,"link":"doc:examination#case"}],"edges":[{"from":"open","to":"analyze"},{"from":"analyze","to":"review"},{"from":"review","to":"record"}]}
```

| Your task | Where to continue |
| --- | --- |
| Try the application | [Your first analysis](doc:quickstart) |
| Read observations or reopen a JSON report | [Timeline and reports](doc:reports) |
| Compare frames, examine audio or keep notes | [Examination and case files](doc:examination) |
| Understand a detector or install its weights | [Detectors and models](doc:detectors) |
| Connect Ollama or an MCP client | [AI chat and MCP](doc:assistant) |
| Resolve a missing result or an opening failure | [Troubleshooting](doc:troubleshooting) |
| Build or embed CyVideoLab | [Build and install](doc:build), then [library, UI and plugins](doc:integration) |

Use **F1** in the application for contextual help. In this manual, **Ctrl+K** searches pages and sections; the language selector keeps the current page when switching between English and French.
