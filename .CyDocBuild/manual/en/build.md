---
id: build
title: Build and install
description: Build and install · CyVideoLab
section: Developer reference
order: 4
revision: 1
---

## Dependencies {#dependencies}

The library requires CMake 3.23+, a C++20 compiler and FFmpeg 7+ development libraries. OpenCV 4.8+ enables motion and face detection, and libcurl 7.85+ provides HTTPS. Enable `CYVIDEOLAB_FACE_SWAP` and install LibTorch 2.5+ for the local face-swap classifier.

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --config Release
ctest --test-dir build/release -C Release --output-on-failure
cmake --install build/release --config Release --prefix build/install
```

Set `FFmpeg_ROOT`, `OpenCV_DIR`, `CURL_ROOT` and `Torch_DIR` when CMake needs help locating the dependencies. Use an x64 Developer Terminal on Windows and make the dependency DLLs available to the app and test executables.

## Desktop package {#desktop}

Set `CYVIDEOLAB_DESKTOP=ON` and `CYVIDEOLAB_CYUI_SOURCE_DIR` to the CyUI checkout. Use SDL3 3.4+ or set `CYVIDEOLAB_SDL3_SOURCE_DIR` to build it. The chat and MCP builds use CMake 3.24+ and the native CyToolsCore 0.14.1 prefix built with the pinned CyMCPSDK 0.7.2. Supply the prefix in `CMAKE_PREFIX_PATH`. Set `CYVIDEOLAB_MCP=OFF` and `CYVIDEOLAB_CHAT=OFF` to build the desktop with neither feature.

Install the `Desktop` component to get `bin/cyvideolab_desktop.exe` on Windows with its help files. For a portable installation, set `CYVIDEOLAB_WINDOWS_RUNTIME_DIRS` and `CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES` before building. The target system needs the matching Visual C++ runtime. See the repository README for the commands that build the CyToolsCore prefix.

## Run the validation corpus {#corpus}

Build with `CYVIDEOLAB_VALIDATION=ON`. Use `cyvideolab_reference_media` to download the pinned media sources and `cyvideolab_corpus` to generate the controlled clips and manifest. H.264 cases require a command-line FFmpeg with libx264. Select it using `CYVIDEOLAB_CORPUS_FFMPEG_EXECUTABLE`.

```sh
cmake --build build/release --target cyvideolab_reference_media
cmake --build build/release --target cyvideolab_corpus
cyvideolab_validation fetch-models model-cache
cyvideolab_validation report video.mp4 report.json model-cache
cyvideolab_validation corpus build/release/validation/corpus/manifest.json results model-cache
```

Run `cyvideolab_validation` from its build or installation directory, or put that directory on your PATH. Use the model-fetch command on a build with HTTPS support.
