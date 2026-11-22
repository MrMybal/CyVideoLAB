<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/en/overview">Manual</a><br>
      <a href="https://github.com/MrMybal/CyVideoLAB">Repository</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"></td>
    <td width="300" align="right" valign="top">
      <p><sub>Application license</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.md"><strong>0.2.1</strong></a><br><strong>Source build</strong></p>
    </td>
  </tr>
</table>

# CyVideoLab

CyVideoLab is a C++20 video forensics library with an embeddable CyUI view and a standalone SDL3 application. It helps analysts and developers locate and review evidence in MP4, MOV and MKV files.

Version **0.2.1** is available as a source build. See the [version notes](VERSION.md) for the available features and current limits.

![CyVideoLab showing an object-removal marker at 00:00.400](Documentation/DocData/assets/timeline-en.png)

## Investigate a video

1. Open a video, then run **Analyze** or import a report for that file.
2. Select a marker to seek to its time and inspect its measurements. Export the evidence as versioned JSON.
3. Use the optional Ollama chat to run the analysis or explain the report. The application also offers MCP stdio through its native CyToolsCore integration.

The four report detectors cover face-swap, lip-sync, object removal and indications of H.264 recompression. Results identify signals for review in context. The library also provides container inspection, GOP and timeline analysis, optical flow, face tracking and native plugins.

---

## Installation

Build from source with CMake 3.23+, a C++20 compiler and FFmpeg 7+ development libraries. OpenCV 4.8+ enables motion and face analysis, libcurl 7.85+ provides HTTPS, and LibTorch 2.5+ enables the optional classifier. The standalone build has been exercised on Windows x64. See the [offline manual](Documentation/Documentation.html#/en/build/desktop) for dependency and packaging details.

In the desktop **Models** panel, download the weights you want to use. They are verified against the pinned size and SHA-256. Ollama and its chat model are installed separately.

| Detector model | Approximate size | License | Use |
| --- | --- | --- | --- |
| YuNet | 233 kB | [MIT](https://github.com/opencv/opencv_zoo/blob/f12e12798e8314f7c074a6656816c048dcc95b7a/models/face_detection_yunet/LICENSE) | Face tracking |
| Face Mesh V2 | 4.9 MB | [Apache 2.0](https://huggingface.co/naklitechie/face-landmarks-onnx/blob/575c33816c840c5b156398adb485e4f8d138adc2/LICENSE) | Lip-sync |
| CLIP | 607 MB | [MIT](https://huggingface.co/yermandy/deepfake-detection/blob/9a6857ec642deb57373c5437be803a199468b8c6/README.md) | Face-swap |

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

Use an x64 developer terminal, CMake 3.24+, Ninja, SDL3 3.4+ and sibling checkouts of CyUI, CyMCPSDK and CyToolsCore. Use the pinned revisions in [component sources](LICENCES/SOURCES.txt). Set `CYVIDEOLAB_SDL3_SOURCE_DIR` if you build SDL3 from source.

```powershell
$prefix = "$PWD/build/cytools-prefix"
cmake -S ../CyMCPSDK -B build/cytools-transport -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$prefix" -DCYMCP_BUILD_CHAT_UI=ON -DCYMCP_BUILD_CHAT_APP=OFF -DCYMCP_BUILD_LOCAL=OFF -DCYMCP_BUILD_TESTS=OFF -DCYMCP_BUILD_EXAMPLES=OFF "-DCYMCP_CYUI_SOURCE_DIR=$PWD/../CyImgui_Interface"
cmake --build build/cytools-transport
cmake --install build/cytools-transport
cmake -S ../CyToolsCore/Native -B build/cytools-native -G Ninja -DCMAKE_BUILD_TYPE=Release "-DCMAKE_INSTALL_PREFIX=$prefix" "-DCMAKE_PREFIX_PATH=$prefix" -DCYTOOLS_CYMCP_REVISION=e562c731a146d599e3404718ea8414bb5b96b66d
cmake --build build/cytools-native
cmake --install build/cytools-native
cmake -S . -B build/desktop -G Ninja -DCMAKE_BUILD_TYPE=Release -DCYVIDEOLAB_DESKTOP=ON -DCYVIDEOLAB_FACE_SWAP=ON "-DCYVIDEOLAB_CYUI_SOURCE_DIR=$PWD/../CyImgui_Interface" "-DCMAKE_PREFIX_PATH=$prefix"
cmake --build build/desktop
ctest --test-dir build/desktop --output-on-failure
cmake --install build/desktop --component Desktop --prefix build/standalone
& build/standalone/bin/cyvideolab_desktop.exe
```

For a portable Windows folder, configure `CYVIDEOLAB_WINDOWS_RUNTIME_DIRS` and `CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES` with the runtime DLL folders and their notices. The target machine needs the matching Visual C++ runtime. The `Desktop` installation includes `Documentation/Documentation.html`, also available from **Help** or F1.

</details>

---

## License

CyVideoLab is distributed under [MIT](LICENSE). Detector weights and sample media have their own terms. The desktop installs full native-component notices in `LICENCES/` and other runtime notices in `share/CyVideoLab/desktop-licenses`.

| Component · source | License | Use |
| --- | --- | --- |
| [FFmpeg](https://ffmpeg.org/) | [LGPL or GPL, depending on the build](https://ffmpeg.org/legal.html) | Media decoding and containers |
| [OpenCV](https://opencv.org/) | [Apache 2.0](https://opencv.org/license/) | Motion, faces and landmarks |
| [LibTorch](https://pytorch.org/) | [BSD-3-Clause](https://github.com/pytorch/pytorch/blob/main/LICENSE) | Optional face-swap inference |
| [libcurl](https://curl.se/) | [curl license](https://curl.se/docs/copyright.html) | Optional HTTPS downloads |
| [nlohmann/json](https://github.com/nlohmann/json) · [PicoSHA2](https://github.com/okdshin/PicoSHA2) | [MIT](third_party/nlohmann/LICENSE.MIT) · [MIT](third_party/picosha2/LICENSE) | JSON and file hashes |
| [CyToolsCore and native dependencies](LICENCES/SOURCES.txt) | MIT | Desktop AI chat and MCP |
| CyUI · [Dear ImGui](https://github.com/ocornut/imgui) · [MD4C](https://github.com/mity/md4c) | MIT | Desktop widgets and chat rendering |
| [SDL3](https://github.com/libsdl-org/SDL) · [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | zlib · SIL OFL 1.1 | Desktop runtime and bundled font |
| [CyDoc](https://github.com/MrMybal/CyDoc) | [MIT and reader notices](Documentation/DocData/assets/licences/CyDoc-MIT.txt) | Offline documentation |

## References

- [Offline manual](Documentation/Documentation.html#/en/overview)
- [Report JSON Schema](schema/forensic-report.schema.json) and [native plugin example](examples/source_duration/source_duration.cpp)
- [Validation corpus](validation/corpus.json), [test videos](videos-test/README.md) and [media credits](videos-test/LICENCES.md)
