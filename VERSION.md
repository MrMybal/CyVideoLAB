# CyVideoLab 0.2.1

[Français](VERSION.fr.md) · [README](README.md) · [Offline manual](Documentation/Documentation.html#/en/overview)

## Available in this source build

- C++20 analysis library, native plugin ABI and common JSON report v1.
- Embeddable CyUI timeline and standalone SDL3 player with English and French help.
- Optional Ollama chat and native MCP stdio through CyToolsCore 0.14.1 and its pinned CyMCPSDK 0.7.2 transport.
- Detector models downloaded separately and an annotated validation corpus.

## Scope

The standalone package has been exercised on Windows x64. Coverage depends on the selected detectors, model cache and source codec. The double-compression detector targets a specific pattern in H.264. The AI chat explains report signals and can launch analysis of the open video. Review its results against the report.
