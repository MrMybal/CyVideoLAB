<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel</a><br>
      <a href="https://github.com/MrMybal/CyVideoLAB">Dépôt</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"></td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de l’application</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.2.1</strong></a><br><strong>Compilation depuis les sources</strong></p>
    </td>
  </tr>
</table>

# CyVideoLab

CyVideoLab est une bibliothèque C++20 d’analyse forensique vidéo avec des composants CyUI intégrables et une application autonome SDL3. Elle aide les analystes et développeurs à repérer et examiner des indices dans les fichiers MP4, MOV et MKV.

La version **0.2.1** est disponible sous forme de sources à compiler. Consultez les [notes de version](VERSION.fr.md) pour les fonctions disponibles et leurs limites.

![CyVideoLab affiche un repère d’objet effacé à 00:00.400](Documentation/DocData/assets/timeline-fr.png)

## Examiner une vidéo

1. Ouvrez une vidéo, puis cliquez sur **Analyser** ou importez un rapport associé au fichier.
2. Cliquez sur un repère pour atteindre son horodatage et consulter ses mesures. Exportez les observations en JSON versionné.
3. Utilisez le chat Ollama optionnel pour lancer l’analyse ou expliquer le rapport. L’application propose aussi un serveur MCP stdio via son intégration native de CyToolsCore.

Les quatre détecteurs couvrent le face-swap, le lip-sync, les objets effacés et les indices de recompression H.264. Les résultats présentent des signaux à examiner dans leur contexte. La bibliothèque fournit aussi l’inspection de conteneurs, l’analyse GOP et temporelle, le flux optique, le suivi des visages et les plugins natifs.

---

## Installation

Compilez avec CMake 3.23 ou ultérieur, un compilateur C++20 et les bibliothèques de développement FFmpeg 7 ou ultérieur. OpenCV 4.8 ou ultérieur active le mouvement et l’analyse des visages. libcurl 7.85 ou ultérieur fournit HTTPS. LibTorch 2.5 ou ultérieur active le classifieur optionnel. L’application autonome a été essayée sous Windows x64. Consultez le [manuel hors ligne](Documentation/Documentation.html#/fr/build/desktop) pour les dépendances et le paquetage.

Dans le panneau **Modèles**, téléchargez les poids souhaités. L’application vérifie leur taille et leur SHA-256. Ollama et son modèle de conversation s’installent séparément.

| Modèle de détection | Taille approximative | Licence | Utilisation |
| --- | --- | --- | --- |
| YuNet | 233 ko | [MIT](https://github.com/opencv/opencv_zoo/blob/f12e12798e8314f7c074a6656816c048dcc95b7a/models/face_detection_yunet/LICENSE) | Suivi des visages |
| Face Mesh V2 | 4,9 Mo | [Apache 2.0](https://huggingface.co/naklitechie/face-landmarks-onnx/blob/575c33816c840c5b156398adb485e4f8d138adc2/LICENSE) | Lip-sync |
| CLIP | 607 Mo | [MIT](https://huggingface.co/yermandy/deepfake-detection/blob/9a6857ec642deb57373c5437be803a199468b8c6/README.md) | Face-swap |

## Compiler les sources

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --config Release
ctest --test-dir build/release -C Release --output-on-failure
cmake --install build/release --config Release --prefix build/install
```

Le paquet installé expose la cible de bibliothèque ci-dessous. Activez `CYVIDEOLAB_CYUI` pour compiler aussi la cible optionnelle `CyVideoLab::CyUI`. [Guide d’intégration](Documentation/Documentation.html#/fr/integration/library)

```cmake
find_package(CyVideoLab 0.2 CONFIG REQUIRED)
target_link_libraries(mon_application PRIVATE CyVideoLab::CyVideoLab)
```

<details>
<summary>Compiler l’application Windows avec chat et MCP</summary>

Utilisez un terminal développeur x64, CMake 3.24 ou ultérieur, Ninja, SDL3 3.4 ou ultérieur et des copies voisines de CyUI, CyMCPSDK et CyToolsCore. Utilisez les révisions épinglées dans les [sources des composants](LICENCES/SOURCES.txt). Renseignez `CYVIDEOLAB_SDL3_SOURCE_DIR` si vous compilez SDL3.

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

Pour un dossier Windows portable, renseignez `CYVIDEOLAB_WINDOWS_RUNTIME_DIRS` et `CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES` avec les dossiers des DLL et leurs notices. La machine cible utilise le runtime Visual C++ correspondant. L’installation `Desktop` inclut `Documentation/Documentation.html`, accessible aussi par **Aide** ou F1.

</details>

---

## Licence

CyVideoLab est distribué sous [MIT](LICENSE). Les poids des détecteurs et les vidéos d’exemple conservent leurs propres conditions. Le paquet installe les notices complètes des composants natifs dans `LICENCES/` et les autres notices d’exécution dans `share/CyVideoLab/desktop-licenses`.

| Composant · source | Licence | Utilisation |
| --- | --- | --- |
| [FFmpeg](https://ffmpeg.org/) | [LGPL ou GPL selon la compilation](https://ffmpeg.org/legal.html) | Décodage et conteneurs |
| [OpenCV](https://opencv.org/) | [Apache 2.0](https://opencv.org/license/) | Mouvement, visages et points de repère |
| [LibTorch](https://pytorch.org/) | [BSD-3-Clause](https://github.com/pytorch/pytorch/blob/main/LICENSE) | Inférence face-swap optionnelle |
| [libcurl](https://curl.se/) | [Licence curl](https://curl.se/docs/copyright.html) | Téléchargements HTTPS optionnels |
| [nlohmann/json](https://github.com/nlohmann/json) · [PicoSHA2](https://github.com/okdshin/PicoSHA2) | [MIT](third_party/nlohmann/LICENSE.MIT) · [MIT](third_party/picosha2/LICENSE) | JSON et empreintes de fichiers |
| [CyToolsCore et dépendances natives](LICENCES/SOURCES.txt) | MIT | Chat IA et MCP de l’application |
| CyUI · [Dear ImGui](https://github.com/ocornut/imgui) · [MD4C](https://github.com/mity/md4c) | MIT | Composants de l’interface et rendu du chat |
| [SDL3](https://github.com/libsdl-org/SDL) · [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | zlib · SIL OFL 1.1 | Runtime et police de l’application |
| [CyDoc](https://github.com/MrMybal/CyDoc) | [MIT et notices du lecteur](Documentation/DocData/assets/licences/CyDoc-MIT.txt) | Documentation hors ligne |

## Références

- [Manuel hors ligne](Documentation/Documentation.html#/fr/overview)
- [Schéma JSON du rapport](schema/forensic-report.schema.json) et [exemple de plugin natif](examples/source_duration/source_duration.cpp)
- [Corpus de validation](validation/corpus.json), [vidéos de test](videos-test/README.md) et [crédits des médias](videos-test/LICENCES.md)
