# Portable interface symbols

`CyVideoLabIcons.ttf` is a subset of Microsoft Fluent System Icons (MIT),
remapped to CyUI 1.3.0's symbol code points and renamed CyVideoLab Symbols.
The application embeds it for controls when platform icon fonts are unavailable.
No font installation or network access is required at runtime.

The upstream revision is `a3de63245b4fa49c30e20d9838593a105affe774`.
`mapping.json` records the selected icons and source/subset SHA-256 hashes.
The upstream license is preserved in `LICENSE` and the desktop distribution.

To reproduce the subset, download `fonts/FluentSystemIcons-Regular.ttf`,
`fonts/FluentSystemIcons-Regular.json` and `LICENSE` from that revision into
an input directory. With FontTools 4.61.0 installed, run:

```sh
python third_party/fluent-icons/generate.py /path/to/input /path/to/CyUI/include/cyui/Icons.h
```

The normal CMake build uses the checked-in subset and does not need FontTools.
