---
id: troubleshooting
title: Troubleshooting
description: Start from a symptom, check its cause and recognize a successful recovery.
section: Using CyVideoLab
order: 6
parent: overview
previous: assistant
next:
revision: 5
---

## The video or application does not open {#opening}

Check that the file exists and can be decoded by your FFmpeg build. Try the supplied synthetic MKV from [your first analysis](doc:quickstart#prepare) to distinguish a source-specific problem from an installation problem. The container extension alone does not determine decoder support.

If the application itself cannot start, restore missing runtime libraries using the trusted package or follow the [desktop build requirements](doc:build#desktop). On Linux in a virtual machine, `SDL_RENDER_DRIVER=software` selects SDL's software renderer. Success means that the video opens, a frame is displayed and seeking works.

## A detector has no result or no alert {#detectors}

Read its status and detail in **Detectors** before rerunning the analysis.

| Symptom | Check and remedy | Successful recovery |
| --- | --- | --- |
| `unavailable`, missing weights or service | In **Models**, verify the required weights through CyModelHub. Set `CYMODELHUB_SERVICE` for a custom service location. Confirm the detector was enabled in the build. | The required weights verify, then a new analysis can run that detector. |
| `insufficient_data` | Check for usable faces and audio as appropriate. Try a suitable source; the silent square example cannot exercise lip-sync. | The detector completes on suitable data, or clearly explains why this source remains unsuitable. |
| `failed` | Read the error detail. Check access to the media and verified model paths. Correct that error and rerun. | The detector completes or reports a specific data limitation instead. |
| `completed` but no marker | Disable **Alerts only** to inspect non-alert observations. Check the detector's [scope](doc:detectors#signals). | You can distinguish zero alerts from a detector that did not run. |

Downloading weights does not add a detector excluded at compilation. [Build dependencies](doc:build#dependencies) explains the optional features.

## A saved report does not match the video {#reports}

Open the original video before importing its JSON report with **Ctrl+I**. Association uses the file's SHA-256, not its name. A remuxed, edited or re-encoded file has different bytes even when the visible scene is similar. Use the matching original or analyze the changed file and save a new report. Success means that import restores the observations for the open video.

The expert HTML report is for reading and printing; it is not the JSON input accepted by **Open report**. Missing notes or snapshots are recovered from the [case folder](doc:examination#case), not from detector JSON.

## Ollama or MCP is unavailable {#connections}

For chat, check that Ollama is running at the configured address and that the selected model supports tool calling. Show the assistant with **Ctrl+L**. If the feature was excluded from the build, use a build with chat enabled. Success means the connection works and a request can read the current report; verify its answer against the measurements.

For MCP, recopy the configuration from **MCP integration** and check the executable and selected media root. Video and report paths must resolve inside that root. Discover `forensics.list_detectors` with `cy_tools_search`, then invoke it through `cy_tools_call`. Resources expire after five minutes; continue paginated reads using the same handle while it is valid. An expired handle requires a new explicit read or analysis request; never automatically replay an operation that may already have completed. See [AI chat and MCP](doc:assistant#mcp) for chunked reports.

## Help opens without its content {#help}

Keep `Documentation.html` with the complete `DocData` folder. Restore the entire documentation folder from the same package if scripts, images or styles are missing. Open `Documentation.html` directly from disk; reading the manual does not need a server or an internet connection. Success means the tree, search, both languages, images and diagrams work from the local files.

If **F1** cannot find the manual, check the installed `Documentation` folder or reinstall the trusted package. Open the HTML directly to continue reading while repairing the installation.

## Updates, altered downloads and older signing policies {#updates}

Save your analysis report and finish current operations before accepting an update from **Help → Check for updates** or `CyInstallerUpdate`. The local engine in this installation or portable copy checks and prepares the files before asking the application to close. Case files are saved during normal closure. A portable keeps its data and updater after moving the whole folder; a different copy remains independent.

Version 0.2.3 explicitly uses GitHub mode: repository access over HTTPS and SHA-256 asset checks, without a cryptographic release signature. The configured repository is public, so offline installers, full portables and update assets are readable without a GitHub login. Built-in online checks/downloads require that public access; if the repository becomes private, use authenticated downloads of offline packages. A failed check does not mean the application is up to date.

If an asset fails its hash check, stop and download the complete trusted release again. Do not disable verification. When a previous managed version is available, use CyInstaller's rollback operation from this copy; it retains one previous version and preserves declared user data. Debian package changes use APT with the verified local `.deb`, without adding a publisher APT source.

Changing the default folder does not relocate an existing installation. To move a managed installation, close the app, back up settings and cases outside the program folder, uninstall through that copy’s engine while keeping data, then reinstall into the chosen empty folder. Check the retained settings and a case before deleting the backup. Do not rename the installed folder or rewrite receipts or registry entries. If the destination is occupied, use the appropriate uninstall procedure; do not add an installer suffix to the product name. Portable copies keep their separate whole-folder move behavior.

An installation or portable already trusting Ed25519 or a root authority refuses an ordinary update to GitHub mode. The locally prepared 0.2.2 packages used Ed25519; they were not a published GitHub release. Keep a separate data backup. For a portable, extract the new archive in a distinct folder and transfer `UserData` only. For an installed copy, uninstall with data retention, then install the trusted 0.2.4 offline setup into an empty folder. Preserve the existing profile; do not copy `_cyinstall`, fabricate a receipt or edit trust to bypass the refusal.
