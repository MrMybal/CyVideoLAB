<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Manual</a><br>
      <a href="Documentation/Documentation.html#/en/quickstart">First analysis</a><br>
      <a href="https://github.com/MrMybal/CyVideoLAB">Repository</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"></td>
    <td width="300" align="right" valign="top">
      <p><sub>Application license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>0.2.4</strong></a><br><strong>Windows / Linux x64</strong></p>
    </td>
  </tr>
</table>

# CyVideoLab

CyVideoLab is a C++20 video forensics library with an embeddable CyUI view and a standalone SDL3 application. It helps analysts and developers locate and review evidence in MP4, MOV and MKV files.

Version **0.2.4** includes the library and desktop application. See the [version notes](VERSION.md) for the available features and current limits.

![CyVideoLab showing an object-removal marker at 00:00.400](Documentation/DocData/assets/timeline-en.png)

## Investigate a video

1. Open a video, then run **Analyze** or import a report for that file.
2. Select a marker to seek to its time and inspect its measurements. Export the evidence as versioned JSON.
3. Use the optional Ollama chat to run the analysis or explain the report. The application also offers MCP stdio through its native CyMCPSDK integration.

The four report detectors cover face-swap, lip-sync, object removal and indications of H.264 recompression. Results identify signals for review in context. The library also provides container inspection, GOP and timeline analysis, optical flow, face tracking and native plugins.

---

## Installation

The release packages target Windows x64 and Linux x64, with a CyInstaller setup and a portable archive for each platform. Download published packages from [Releases](https://github.com/MrMybal/CyVideoLAB/releases). Keep the complete extracted portable folder together; detector weights and Ollama models are installed separately.

In a `*-portable.zip` package, start `bin/cyvideolab_desktop.exe` on Windows or `bin/cyvideolab_desktop` on Linux. Preferences, cases and the model cache stay under that copy's `UserData/` folder. Keep `_cyinstall/` and `CyInstallerUpdate` (`.exe` on Windows) with it to preserve local updates after moving the folder. Linux packages target Ubuntu 24.04 x64 or a compatible system with glibc 2.39+, X11, libcurl/OpenSSL and the usual desktop libraries.

Build from source with CMake 3.23+, a C++20 compiler and FFmpeg 7+ development libraries. OpenCV 4.8+ enables motion and face analysis, libcurl 7.85+ provides HTTPS, and LibTorch 2.5+ enables the optional classifier. The standalone app has been tested on Windows and Ubuntu x64. See the [offline manual](Documentation/Documentation.html#/en/build/desktop) for dependency and packaging details.

Install [CyModelHub](https://github.com/MrMybal/CyModelHub/releases/latest), then open **Models** to search shared weights or install those required by the detectors. CyVideoLab uses the shared paths read-only and checks the pinned size and SHA-256 before loading. Set `CYMODELHUB_SERVICE` for a custom service location. Ollama manages its chat model separately.

The CyInstaller setup installs the Windows x64 app for the current user. To move from a portable copy, run setup into an empty folder. Preferences and investigation cases stay in `%APPDATA%\CyberAlien\CyVideoLab`. In the installed app, choose **Help → Check for updates…**. Save any open analysis report before accepting an update. If the engine or registration is missing, repair the installation using your trusted setup.

The proposed folder is `%LOCALAPPDATA%\Programs\CyVideoLab` on Windows and `~/.local/opt/CyVideoLab` with the Linux `.run`. Display names and shortcuts remain **CyVideoLab**. Choose another folder in the wizard when needed, with the required write permissions; Program Files is not mandatory. The `.deb` keeps its fixed system location `/opt/mrmybal.cyvideolab`; use the `.run` to select a location.

A new default path does not move an existing installation. To change a managed installation's folder, close the app, back up its data outside the program folder, uninstall using that copy's engine while keeping data, then reinstall into the chosen empty folder. Check settings and an investigation case before removing the backup. Do not rename the installed folder or rewrite receipts or registry entries. Free an occupied destination through the appropriate uninstall procedure instead of adding a suffix to the product name. See [troubleshooting](Documentation/Documentation.html#/en/troubleshooting/updates).

| Detector model | Approximate size | License | Use |
| --- | --- | --- | --- |
| YuNet | 233 kB | [MIT](https://github.com/opencv/opencv_zoo/blob/f12e12798e8314f7c074a6656816c048dcc95b7a/models/face_detection_yunet/LICENSE) | Face tracking |
| Face Mesh V2 | 4.9 MB | [Apache 2.0](https://huggingface.co/naklitechie/face-landmarks-onnx/blob/575c33816c840c5b156398adb485e4f8d138adc2/LICENSE) | Lip-sync |
| CLIP | 607 MB | [MIT](https://huggingface.co/yermandy/deepfake-detection/blob/9a6857ec642deb57373c5437be803a199468b8c6/README.md) | Face-swap |

## Downloads and updates

The [release repository](https://github.com/MrMybal/CyVideoLAB/releases/tag/v0.2.4) is public: assets are readable without a GitHub login, as required by the integrated update checks and downloads. Offline installers and portables also work after download. If access becomes private, online updates will be unavailable and initial downloads will require an authorized account. No token is bundled.

| Platform | Installation | Portable |
| --- | --- | --- |
| Windows x64 | [EXE](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-win-x64-setup.exe) | [ZIP](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-win-x64-portable.zip) |
| Linux x64 | [RUN](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-linux-x64-setup.run) · [DEB](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-linux-x64.deb) | [ZIP](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-linux-x64-portable.zip) |

This release explicitly uses CyInstaller's GitHub mode: the configured repository, HTTPS and SHA-256 hashes. It produces no cryptographic release signature. Installations that already adopted Ed25519 or a root authority reject an ordinary update to this mode. For an earlier locally prepared 0.2.2 copy, back up data; extract a new portable into a separate folder and transfer only `UserData`, or uninstall while keeping data and install the 0.2.4 setup into an empty folder. Do not copy `_cyinstall` or edit recorded trust manually. See [troubleshooting](Documentation/Documentation.html#/en/troubleshooting/updates).

## Build from source

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --config Release
ctest --test-dir build/release -C Release --output-on-failure
cmake --install build/release --config Release --prefix build/install
```

An installed package exposes the library target below. Enable `CYVIDEOLAB_CYUI` to also build the optional `CyVideoLab::CyUI` target. [Integration guide](Documentation/Documentation.html#/en/integration/library)

```cmake
find_package(CyVideoLab 0.2 CONFIG REQUIRED)
target_link_libraries(my_application PRIVATE CyVideoLab::CyVideoLab)
```

<details>
<summary>Build the Windows desktop application with chat and MCP</summary>

Use an x64 developer terminal, CMake 3.24+, Ninja, SDL3 3.4+ and local checkouts of CyUI and CyMCPSDK. Use the pinned revisions in [component sources](LICENCES/SOURCES.txt). Set `$cyui` to a clean CyUI 1.3.0 checkout at that revision. Build the chat SDK and the app with that same checkout. Set `CYVIDEOLAB_SDL3_SOURCE_DIR` to build SDL3 from source and `CYVIDEOLAB_MODELHUB_SOURCE_DIR` if the CyModelHub client sources are outside the neighboring repository. CMake uses the pinned GitHub revision when local sources are unavailable.

```powershell
$prefix = "$PWD/build/sdk-prefix"
$cyui = "$PWD/../CyUI"
cmake -S ../CyMCPSDK -B build/sdk-transport -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$prefix" -DCYMCP_BUILD_CHAT_UI=ON -DCYMCP_BUILD_CHAT_APP=OFF -DCYMCP_BUILD_LOCAL=OFF -DCYMCP_BUILD_TESTS=OFF -DCYMCP_BUILD_EXAMPLES=OFF "-DCYMCP_CYUI_SOURCE_DIR=$cyui"
cmake --build build/sdk-transport
cmake --install build/sdk-transport
cmake -S . -B build/desktop -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYVIDEOLAB_DESKTOP=ON -DCYVIDEOLAB_FACE_SWAP=ON "-DCYVIDEOLAB_CYUI_SOURCE_DIR=$cyui" "-DCMAKE_PREFIX_PATH=$prefix"
cmake --build build/desktop
ctest --test-dir build/desktop --output-on-failure
cmake --install build/desktop --component Desktop --prefix build/standalone
& build/standalone/bin/cyvideolab_desktop.exe
```

For a portable Windows folder, configure `CYVIDEOLAB_WINDOWS_RUNTIME_DIRS` and `CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES` with the runtime DLL folders and their notices. The target machine needs the matching Visual C++ runtime. The `Desktop` installation includes `Documentation/Documentation.html`, also available from **Help** or F1.

Use the matching executables from the CyInstaller 0.1.1 release pinned in [.cyinstaller/engine.json](.cyinstaller/engine.json). Verify the archive SHA-256 before extracting or running the engine. The manifest explicitly selects `signing.mode: github`; no key or signing command is needed.

The manifest follows the [updated integration instructions](https://github.com/MrMybal/CyInstaller/blob/b2149473c697264626901beb02ce7b2764ddf949/Documentation/DocData/guides/CYINSTALLER-INTEGRATION.md): `app.name: CyVideoLab`, `install.default_dir: "{programs}/{app.name}"` and `install.allow_custom_dir: true`. The existing user installation parent is preserved. For packaging corrections without application changes, reuse the verified release payload with `cyinstall release --app-dir`, update only affected resources, then regenerate manifests and hashes; do not rebuild or change the executable version.

```powershell
$engine = 'C:/tools/CyInstaller/cyinstall.exe'
./scripts/package-cyinstaller.ps1 -BuildDirectory build/desktop -Engine $engine `
  -VisualCppRuntimeDirectory 'C:/tools/VisualCppRuntime/x64/Microsoft.VC143.CRT' `
  -EngineLicense 'C:/tools/CyInstaller/LICENSE' -OutputDirectory build/releases/0.2.4/windows-ready
```

For a subsequent release with the same GitHub policy, pass the previous `update.json` using `-PreviousManifest`. Local generation produces an offline setup and a complete portable archive with its update payload. These packages include the C++ runtime.

</details>

### Build the Linux x64 packages

Build the desktop in Linux x64, including an existing Ubuntu 24.04 WSL, with the same chat and MCP options. Set `CYVIDEOLAB_LINUX_RUNTIME_DIRS` for non-system libraries and `CYVIDEOLAB_LINUX_RUNTIME_NOTICES` for their notices. Use Bash, Python 3, `patchelf`, `dpkg-deb` and matching Linux CyInstaller engines.

```sh
bash scripts/package-cyinstaller-linux.sh build/desktop \
  /path/to/CyInstaller/cyinstall /path/to/CyInstaller \
  build/releases/0.2.4/linux-ready
```

The command creates `.run`, `.deb`, portable and update payloads. The `.run` installs for the current user. Install the `.deb` with `sudo apt install ./CyVideoLab-0.2.4-linux-x64.deb`; it places the program under `/opt/mrmybal.cyvideolab` and keeps personal files in each user's profile. No publisher APT repository is added. Debian updates go through CyInstaller and APT installs the verified local file.

Managed `.run` and `.deb` installations use `$XDG_CONFIG_HOME/CyberAlien/CyVideoLab` (`~/.config` by default), with `cases/` and `models/`. Unmanaged source builds keep `$XDG_DATA_HOME/CyberAlien/CyVideoLab` (`~/.local/share` by default). VirtualBox uses SDL software rendering by default; `SDL_RENDER_DRIVER` selects another renderer.

---

<details>
<summary>Assemble a Windows/Linux release</summary>

Build and test each platform, then generate its packages locally. The helper below creates one GitHub-mode update manifest for both systems and a complete SHA-256 list. Publish the entire folder, including engines and the `*-portable-payload.zip` files used by the updater. It does not generate a `.sig` file.

```powershell
python scripts/assemble-cyinstaller-release.py `
  --windows build/releases/0.2.4/windows-ready --linux build/releases/0.2.4/linux-ready `
  --engine C:/tools/CyInstaller/cyinstall.exe --out build/releases/0.2.4/ready
```

</details>

## License

CyVideoLab is distributed under [MIT](LICENSE). Detector weights and sample media have their own terms. The desktop installs full native-component notices in `LICENCES/` and other runtime notices in `share/CyVideoLab/desktop-licenses`.

| Component · source | License | Use |
| --- | --- | --- |
| [FFmpeg](https://ffmpeg.org/) | [LGPL or GPL, depending on the build](https://ffmpeg.org/legal.html) | Media decoding and containers |
| [OpenCV](https://opencv.org/) | [Apache 2.0](https://opencv.org/license/) | Motion, faces and landmarks |
| [LibTorch](https://pytorch.org/) | [BSD-3-Clause](https://github.com/pytorch/pytorch/blob/main/LICENSE) | Optional face-swap inference |
| [libcurl](https://curl.se/) | [curl license](https://curl.se/docs/copyright.html) | Optional HTTPS downloads |
| [nlohmann/json](https://github.com/nlohmann/json) · [PicoSHA2](https://github.com/okdshin/PicoSHA2) | [MIT](third_party/nlohmann/LICENSE.MIT) · [MIT](third_party/picosha2/LICENSE) | JSON and file hashes |
| [CyMCPSDK and native dependencies](LICENCES/SOURCES.txt) | MIT | Desktop AI chat and MCP |
| CyUI · [Dear ImGui](https://github.com/ocornut/imgui) · [MD4C](https://github.com/mity/md4c) | MIT | Desktop widgets and chat rendering |
| [SDL3](https://github.com/libsdl-org/SDL) · [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | zlib · SIL OFL 1.1 | Desktop runtime and bundled font |
| [Fluent System Icons subset](third_party/fluent-icons/README.md) | [MIT](third_party/fluent-icons/LICENSE) | Portable interface symbols |
| [Fluent System Icons subset](third_party/fluent-icons/README.md) | [MIT](third_party/fluent-icons/LICENSE) | Portable interface symbols |
| [CyDoc](https://github.com/MrMybal/CyDoc) | [MIT and reader notices](Documentation/DocData/assets/licences/CyDoc-MIT.txt) | Offline documentation |

## References

- [Offline manual](Documentation/Documentation.html#/en/overview)
- [First analysis](Documentation/Documentation.html#/en/quickstart), [examination and case files](Documentation/Documentation.html#/en/examination) and [troubleshooting](Documentation/Documentation.html#/en/troubleshooting)
- The complete English/French manual uses **CyDoc 0.2.0**. After downloading or cloning the project, open `Documentation/Documentation.html` from disk with its complete `DocData` folder. Reading needs no server or internet connection; GitHub's file view does not run the reader. Use F1 in the application for contextual help.
- [Report JSON Schema](schema/forensic-report.schema.json) and [native plugin example](examples/source_duration/source_duration.cpp)
- [Validation corpus](validation/corpus.json), [test videos](videos-test/README.md) and [media credits](videos-test/LICENCES.md)

## Agent discovery and optional Code Mode

The MCP server and Ollama chat use CyMCPSDK 0.8.0 directly. Discover categories and counts with `cy_tools_search({view:"categories"})`, search by category, describe the needed schema, then use `cy_tools_call`. Native result grep retains the complete result and paginates it without replaying the operation.

Build the SDK with `CYMCP_BUILD_CODE_MODE=ON` and the application with `CYVIDEOLAB_CODE_MODE=ON` to include embedded QuickJS. Set `CYVIDEOLAB_AI_CONFIG` to a host configuration file to override the defaults: Code Mode and the on-demand documentation index are enabled. Documents are read only when requested. Use `code_mode:false` or `documentation.enabled:false` to disable a feature. MCP also accepts `--ai-config PATH` and `--code-mode`. [Configuration, examples, migration and verification](examples/agent-tools/README.md).

The SDK tracing option `CYMCP_ENABLE_INSIGHT=ON` uses one shared CyInsightLib runtime. Set `CYVIDEOLAB_TRACE_FILE` to capture a session owned by the application; trace names are static and exclude arguments, scripts, links and results.
