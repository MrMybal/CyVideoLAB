# CyVideoLab 0.2.4

[Français](VERSION.fr.md) · [README](README.md) · [Offline manual](Documentation/Documentation.html#/en/overview)

## Available in this version

- C++20 analysis library, native plugin ABI and common JSON report v1.
- Embeddable CyUI timeline and standalone SDL3 player with English and French help.
- Ollama chat and native MCP stdio through CyMCPSDK 0.8.0, with embedded Code Mode and documentation discovery enabled by default.
- Detector models downloaded separately and an annotated validation corpus.
- Windows and Linux x64 setup and autonomous portable packages with local `UserData` storage and a bundled updater.
- CyDoc 0.2.0 offline help with complete English/French guides, troubleshooting, diagrams and contextual F1 routes.

## Scope

Desktop packages target Windows x64 and Ubuntu 24.04 x64 (glibc 2.39 or later). Coverage depends on the selected detectors, model cache and source codec. The double-compression detector targets a specific pattern in H.264. The AI chat explains report signals and can launch analysis of the open video. Review its results against the report.

## Distribution and updates

Windows `.exe`, Linux `.run` and `.deb`, and complete portable archives per system. CyInstaller explicitly uses GitHub mode, without a key or cryptographic release signature. The repository is public: release assets and the online update source are readable without authentication. Installers also work offline. If access becomes private, online updates will be unavailable. Earlier Ed25519 copies need the documented manual migration.
