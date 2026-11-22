---
id: build
title: Compiler et installer
description: Compiler et installer · CyVideoLab
section: Référence développeur
order: 4
sourceRevision: 1
---

## Dépendances {#dependencies}

La bibliothèque exige CMake 3.23 ou ultérieur, un compilateur C++20 et les bibliothèques de développement FFmpeg 7 ou ultérieur. OpenCV 4.8 ou ultérieur active le mouvement et la détection de visages. libcurl 7.85 ou ultérieur fournit HTTPS. Activez `CYVIDEOLAB_FACE_SWAP` et installez LibTorch 2.5 ou ultérieur pour le classifieur local de face-swap.

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --config Release
ctest --test-dir build/release -C Release --output-on-failure
cmake --install build/release --config Release --prefix build/install
```

Renseignez `FFmpeg_ROOT`, `OpenCV_DIR`, `CURL_ROOT` et `Torch_DIR` lorsque CMake ne trouve pas ces dépendances. Sous Windows, utilisez un terminal développeur x64 et rendez les DLL accessibles à l’application et aux exécutables de test.

## Paquet autonome {#desktop}

Activez `CYVIDEOLAB_DESKTOP=ON` et pointez `CYVIDEOLAB_CYUI_SOURCE_DIR` vers la copie de CyUI. Utilisez SDL3 3.4 ou ultérieur, ou indiquez ses sources avec `CYVIDEOLAB_SDL3_SOURCE_DIR`. Le chat et MCP utilisent CMake 3.24 ou ultérieur et le préfixe natif CyToolsCore 0.14.1 compilé avec la révision épinglée de CyMCPSDK 0.7.2. Fournissez ce préfixe dans `CMAKE_PREFIX_PATH`. Désactivez `CYVIDEOLAB_MCP` et `CYVIDEOLAB_CHAT` pour compiler le lecteur seul.

Installez le composant `Desktop` pour obtenir `bin/cyvideolab_desktop.exe` sous Windows avec ses fichiers d’aide. Pour une installation portable, indiquez `CYVIDEOLAB_WINDOWS_RUNTIME_DIRS` et `CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES` avant la compilation. Le système cible utilise le runtime Visual C++ correspondant. Le README du dépôt détaille les commandes qui construisent le préfixe CyToolsCore.

## Exécuter le corpus de validation {#corpus}

Compilez avec `CYVIDEOLAB_VALIDATION=ON`. Utilisez `cyvideolab_reference_media` pour télécharger les médias sources épinglés et `cyvideolab_corpus` pour générer les clips de contrôle et le manifeste. Les cas H.264 nécessitent un exécutable FFmpeg avec libx264. Sélectionnez-le avec `CYVIDEOLAB_CORPUS_FFMPEG_EXECUTABLE`.

```sh
cmake --build build/release --target cyvideolab_reference_media
cmake --build build/release --target cyvideolab_corpus
cyvideolab_validation fetch-models model-cache
cyvideolab_validation report video.mp4 report.json model-cache
cyvideolab_validation corpus build/release/validation/corpus/manifest.json results model-cache
```

Lancez `cyvideolab_validation` depuis son dossier de compilation ou d’installation, ou ajoutez ce dossier au PATH. La commande de téléchargement des poids utilise une compilation avec HTTPS.
