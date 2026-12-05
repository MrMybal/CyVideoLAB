---
id: build
title: Build and install
description: Build the library or desktop application with the required optional dependencies.
section: Developer reference
order: 10
previous:
next: integration#library
revision: 8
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

Set `CYVIDEOLAB_DESKTOP=ON` and point `CYVIDEOLAB_CYUI_SOURCE_DIR` to CyUI 1.3.0 at commit `1e9ed1f5fb6981fb54644184766c44a3cb93691e`. Use SDL3 3.4+ or set `CYVIDEOLAB_SDL3_SOURCE_DIR` to build it. The chat and MCP builds use CMake 3.24+ and CyMCPSDK 0.8.0 directly. Build the SDK chat component using the same CyUI checkout. Supply the SDK prefix in `CMAKE_PREFIX_PATH`. Set `CYVIDEOLAB_MCP=OFF` and `CYVIDEOLAB_CHAT=OFF` to build the desktop with neither feature.

Install the `Desktop` component to get `bin/cyvideolab_desktop.exe` on Windows with its help files. For a portable installation, set `CYVIDEOLAB_WINDOWS_RUNTIME_DIRS` and `CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES` before building. The target system needs the matching Visual C++ runtime. See the repository README for the SDK build commands. Build the SDK with `CYMCP_BUILD_CODE_MODE=ON` and the app with `CYVIDEOLAB_CODE_MODE=ON` for embedded JavaScript, enabled by default in the standard build. Code Mode and the on-demand documentation index can be configured or disabled using `CYVIDEOLAB_AI_CONFIG`; see the connections guide.

The desktop build uses the MIT CyModelHub C++ client. Set `CYVIDEOLAB_MODELHUB_SOURCE_DIR` to use a local source checkout. Without a local checkout, CMake fetches the pinned revision. Install the CyModelHub service separately. To enable the isolated catalogue and installer test, configure `CYVIDEOLAB_MODELHUB_TEST_SERVICE` with the service executable.

## Run the validation corpus {#corpus}

This developer workflow generates comparison clips and detector reports. To examine an existing clip interactively, start with [your first analysis](doc:quickstart) instead.

Build with `CYVIDEOLAB_VALIDATION=ON`. Use `cyvideolab_reference_media` to download the pinned media sources and `cyvideolab_corpus` to generate the controlled clips and manifest. H.264 cases require a command-line FFmpeg with libx264. Select it using `CYVIDEOLAB_CORPUS_FFMPEG_EXECUTABLE`.

```sh
cmake --build build/release --target cyvideolab_reference_media
cmake --build build/release --target cyvideolab_corpus
cyvideolab_validation fetch-models model-cache
cyvideolab_validation report video.mp4 report.json model-cache
cyvideolab_validation corpus build/release/validation/corpus/manifest.json results model-cache
```

Run `cyvideolab_validation` from its build or installation directory, or put that directory on your PATH. Use the model-fetch command on a build with HTTPS support.

## Generate installable and portable releases {#packaging}

Use the CyInstaller 0.1.1 release and engine SHA-256 hashes recorded in `.cyinstaller/engine.json`. Verify the downloaded archive before running it. The application manifest uses `signing.mode: github` explicitly, and keeps its permanent ID and installed/portable data paths. No signing key, external verifier or GitHub Actions job is needed.

Run `scripts/package-cyinstaller.ps1` on Windows and `scripts/package-cyinstaller-linux.sh` in Linux/WSL after building and testing the desktop. The Linux script creates `.run`, `.deb` and portable outputs; Debian uses per-user XDG configuration with the local engine under `/opt/mrmybal.cyvideolab`. It adds no publisher APT repository. Assemble both outputs using `scripts/assemble-cyinstaller-release.py`. The repository README provides complete commands.

Keep `app.name: CyVideoLab`, `install.default_dir: "{programs}/{app.name}"` and `install.allow_custom_dir: true`. The existing user installation parent and data paths remain stable. Shortcuts and uninstall display names use the product name. A packaging correction can reuse the verified release payload with `cyinstall release --app-dir`; update affected resources and regenerate the complete asset set without rebuilding or changing the application version.

Publish the complete generated folder: application manifest, `update.json`, SHA-256 list, per-platform engines, update payloads, complete `*-portable.zip`, `*-portable-payload.zip` and installers. GitHub mode produces no `.sig`. Keep the configured repository's visibility; while private, distribute the offline artifacts through authenticated downloads and describe the [online update limitation](doc:troubleshooting#updates).
