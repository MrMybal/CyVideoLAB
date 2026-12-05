<table width="100%">
  <tr>
    <td width="300" align="left" valign="top">
      <a href="Documentation/Documentation.html#/fr/overview">Manuel</a><br>
      <a href="Documentation/Documentation.html#/fr/quickstart">Première analyse</a><br>
      <a href="https://github.com/MrMybal/CyVideoLAB">Dépôt</a><br><br>
      <sub>README</sub><br>
      <a href="README.md">English</a> · <a href="README.fr.md">Français</a>
    </td>
    <td width="400" align="center" valign="middle"></td>
    <td width="300" align="right" valign="top">
      <p><sub>Licence de l’application</sub><br><a href="LICENSE"><strong>MIT</strong></a></p>
      <p><sub>Version</sub><br><a href="VERSION.fr.md"><strong>0.2.4</strong></a><br><strong>Windows / Linux x64</strong></p>
    </td>
  </tr>
</table>

# CyVideoLab

CyVideoLab est une bibliothèque C++20 d’analyse forensique vidéo avec des composants CyUI intégrables et une application autonome SDL3. Elle aide les analystes et développeurs à repérer et examiner des indices dans les fichiers MP4, MOV et MKV.

La version **0.2.4** comprend la bibliothèque et l’application autonome. Consultez les [notes de version](VERSION.fr.md) pour les fonctions disponibles et leurs limites.

![CyVideoLab affiche un repère d’objet effacé à 00:00.400](Documentation/DocData/assets/timeline-fr.png)

## Examiner une vidéo

1. Ouvrez une vidéo, puis cliquez sur **Analyser** ou importez un rapport associé au fichier.
2. Cliquez sur un repère pour atteindre son horodatage et consulter ses mesures. Exportez les observations en JSON versionné.
3. Utilisez le chat Ollama optionnel pour lancer l’analyse ou expliquer le rapport. L’application propose aussi un serveur MCP stdio via son intégration native de CyMCPSDK.

Les quatre détecteurs couvrent le face-swap, le lip-sync, les objets effacés et les indices de recompression H.264. Les résultats présentent des signaux à examiner dans leur contexte. La bibliothèque fournit aussi l’inspection de conteneurs, l’analyse GOP et temporelle, le flux optique, le suivi des visages et les plugins natifs.

---

## Installation

Les paquets ciblent Windows x64 et Linux x64, avec un installateur CyInstaller et une archive portable par système. Téléchargez les paquets publiés depuis les [releases](https://github.com/MrMybal/CyVideoLAB/releases). Conservez le dossier portable extrait au complet ; les poids des détecteurs et les modèles Ollama s’installent séparément.

Dans un paquet `*-portable.zip`, lancez `bin/cyvideolab_desktop.exe` sous Windows ou `bin/cyvideolab_desktop` sous Linux. Les préférences, dossiers et modèles en cache restent dans le dossier `UserData/` de cette copie. Gardez `_cyinstall/` et `CyInstallerUpdate` (`.exe` sous Windows) avec elle pour conserver les mises à jour locales après déplacement. Les paquets Linux ciblent Ubuntu 24.04 x64 ou un système compatible avec glibc 2.39+, X11, libcurl/OpenSSL et les bibliothèques de bureau usuelles.

Compilez avec CMake 3.23 ou ultérieur, un compilateur C++20 et les bibliothèques de développement FFmpeg 7 ou ultérieur. OpenCV 4.8 ou ultérieur active le mouvement et l’analyse des visages. libcurl 7.85 ou ultérieur fournit HTTPS. LibTorch 2.5 ou ultérieur active le classifieur optionnel. L’application autonome a été testée sous Windows et Ubuntu x64. Consultez le [manuel hors ligne](Documentation/Documentation.html#/fr/build/desktop) pour les dépendances et le paquetage.

Installez [CyModelHub](https://github.com/MrMybal/CyModelHub/releases/latest), puis ouvrez **Modèles** pour rechercher les poids partagés ou faire installer ceux requis par les détecteurs. CyVideoLab utilise leurs chemins en lecture seule et vérifie leur taille et leur SHA-256 avant le chargement. Si le service est dans un emplacement personnalisé, renseignez `CYMODELHUB_SERVICE`. Ollama gère séparément son modèle de conversation.

Le setup CyInstaller installe l’application Windows x64 pour l’utilisateur courant. À partir d’une copie portable, lancez le setup vers un dossier vide. Les préférences et les dossiers d’enquête restent dans `%APPDATA%\CyberAlien\CyVideoLab`. Dans l’application installée, ouvrez **Aide → Rechercher des mises à jour…**. Enregistrez un rapport d’analyse ouvert avant d’accepter la mise à jour. En cas de moteur ou d’enregistrement manquant, réparez l’installation avec le setup de confiance.

Le dossier proposé est `%LOCALAPPDATA%\Programs\CyVideoLab` sous Windows et `~/.local/opt/CyVideoLab` avec le `.run` Linux. Le nom affiché et les raccourcis restent **CyVideoLab**. Choisissez un autre dossier dans l’assistant si nécessaire, avec les permissions d’écriture requises ; Program Files n’est pas imposé. Le `.deb` conserve son emplacement système fixe `/opt/mrmybal.cyvideolab` ; utilisez le `.run` pour choisir l’emplacement.

Un nouveau chemin par défaut ne déplace pas une installation existante. Pour changer le dossier d’une installation gérée, fermez l’application, sauvegardez ses données hors du dossier du programme, désinstallez avec le moteur de cette copie en conservant les données, puis réinstallez dans le dossier choisi et vide. Vérifiez les réglages et un dossier d’enquête avant de retirer la sauvegarde. Ne renommez pas le dossier installé et ne réécrivez pas les reçus ni le registre. Une destination occupée doit être libérée par la procédure de désinstallation appropriée, sans ajouter de suffixe au nom du produit. Voir le [dépannage](Documentation/Documentation.html#/fr/troubleshooting/updates).

| Modèle de détection | Taille approximative | Licence | Utilisation |
| --- | --- | --- | --- |
| YuNet | 233 ko | [MIT](https://github.com/opencv/opencv_zoo/blob/f12e12798e8314f7c074a6656816c048dcc95b7a/models/face_detection_yunet/LICENSE) | Suivi des visages |
| Face Mesh V2 | 4,9 Mo | [Apache 2.0](https://huggingface.co/naklitechie/face-landmarks-onnx/blob/575c33816c840c5b156398adb485e4f8d138adc2/LICENSE) | Lip-sync |
| CLIP | 607 Mo | [MIT](https://huggingface.co/yermandy/deepfake-detection/blob/9a6857ec642deb57373c5437be803a199468b8c6/README.md) | Face-swap |

## Téléchargements et mises à jour

Le [dépôt de releases](https://github.com/MrMybal/CyVideoLAB/releases/tag/v0.2.4) est public : les assets sont lisibles sans connexion GitHub, comme l’exigent les recherches et téléchargements de mises à jour intégrés. Les installateurs hors ligne et les portables fonctionnent aussi après téléchargement. Si l’accès devient privé, les mises à jour en ligne seront indisponibles et les téléchargements initiaux exigeront un compte autorisé. Aucun jeton n’est embarqué.

| Plateforme | Installation | Portable |
| --- | --- | --- |
| Windows x64 | [EXE](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-win-x64-setup.exe) | [ZIP](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-win-x64-portable.zip) |
| Linux x64 | [RUN](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-linux-x64-setup.run) · [DEB](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-linux-x64.deb) | [ZIP](https://github.com/MrMybal/CyVideoLAB/releases/download/v0.2.4/CyVideoLab-0.2.4-linux-x64-portable.zip) |

Cette release utilise explicitement le mode GitHub de CyInstaller : dépôt configuré, HTTPS et empreintes SHA-256. Aucune signature cryptographique de release n’est produite. Une installation ayant déjà adopté Ed25519 ou une autorité racine refuse une mise à jour ordinaire vers ce mode. Pour une ancienne copie 0.2.2 préparée localement, sauvegardez les données ; utilisez une nouvelle archive portable dans un dossier distinct et transférez seulement `UserData`, ou désinstallez en conservant les données puis installez le setup 0.2.4 dans un dossier vide. Ne recopiez pas `_cyinstall` et ne modifiez pas manuellement la confiance enregistrée. Voir le [dépannage](Documentation/Documentation.html#/fr/troubleshooting/updates).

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

Utilisez un terminal développeur x64, CMake 3.24 ou ultérieur, Ninja, SDL3 3.4 ou ultérieur et des copies locales de CyUI et CyMCPSDK. Utilisez les révisions épinglées dans les [sources des composants](LICENCES/SOURCES.txt). Renseignez `$cyui` avec le chemin d’une copie propre de CyUI 1.3.0 à cette révision. Compilez le SDK de chat et l’application avec cette même copie. Renseignez `CYVIDEOLAB_SDL3_SOURCE_DIR` si vous compilez SDL3 et `CYVIDEOLAB_MODELHUB_SOURCE_DIR` si les sources du client CyModelHub se trouvent ailleurs que dans le dépôt voisin. CMake utilise la révision épinglée sur GitHub en l’absence de sources locales.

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

Pour un dossier Windows portable, renseignez `CYVIDEOLAB_WINDOWS_RUNTIME_DIRS` et `CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES` avec les dossiers des DLL et leurs notices. La machine cible utilise le runtime Visual C++ correspondant. L’installation `Desktop` inclut `Documentation/Documentation.html`, accessible aussi par **Aide** ou F1.

Pour produire les paquets, utilisez les deux exécutables de la release CyInstaller 0.1.1 épinglée dans [.cyinstaller/engine.json](.cyinstaller/engine.json). Vérifiez le SHA-256 de l’archive avant de l’extraire et de lancer le moteur. Le manifeste choisit explicitement `signing.mode: github` ; aucune clé ni commande de signature n’est nécessaire.

Le manifeste suit les [consignes d’intégration actualisées](https://github.com/MrMybal/CyInstaller/blob/b2149473c697264626901beb02ce7b2764ddf949/Documentation/DocData/guides/CYINSTALLER-INTEGRATION.fr.md) : `app.name: CyVideoLab`, `install.default_dir: "{programs}/{app.name}"` et `install.allow_custom_dir: true`. Le parent personnel est conservé. Pour une correction de paquetage sans changement applicatif, réutilisez le payload vérifié de la release avec `cyinstall release --app-dir`, actualisez seulement les ressources concernées et régénérez les manifestes et empreintes ; ne recompilez ni ne changez la version des exécutables.

```powershell
$engine = 'C:/tools/CyInstaller/cyinstall.exe'
./scripts/package-cyinstaller.ps1 -BuildDirectory build/desktop -Engine $engine `
  -VisualCppRuntimeDirectory 'C:/tools/VisualCppRuntime/x64/Microsoft.VC143.CRT' `
  -EngineLicense 'C:/tools/CyInstaller/LICENSE' -OutputDirectory build/releases/0.2.4/windows-ready
```

Pour une version suivante avec la même politique GitHub, passez le dernier `update.json` avec `-PreviousManifest`. La génération locale produit un setup hors ligne et une archive portable complète avec son payload de mise à jour. Le runtime C++ est inclus dans ces paquets.

</details>

### Produire les paquets Linux x64

Compilez l’application dans un Linux x64, notamment un WSL Ubuntu 24.04 existant, avec les mêmes options de chat et MCP. Renseignez `CYVIDEOLAB_LINUX_RUNTIME_DIRS` pour les bibliothèques hors système et `CYVIDEOLAB_LINUX_RUNTIME_NOTICES` pour leurs notices. Utilisez Bash, Python 3, `patchelf`, `dpkg-deb` et les moteurs Linux correspondants de CyInstaller.

```sh
bash scripts/package-cyinstaller-linux.sh build/desktop \
  /path/to/CyInstaller/cyinstall /path/to/CyInstaller \
  build/releases/0.2.4/linux-ready
```

La commande produit `.run`, `.deb`, portable et payloads. Le `.run` installe pour l’utilisateur courant. Le `.deb` s’installe avec `sudo apt install ./CyVideoLab-0.2.4-linux-x64.deb`, place le programme dans `/opt/mrmybal.cyvideolab` et conserve les fichiers personnels dans le profil de chaque utilisateur. Aucun dépôt APT éditeur n’est ajouté. Les mises à jour Debian passent par CyInstaller et APT installe le fichier local vérifié.

Les installations gérées `.run` et `.deb` utilisent `$XDG_CONFIG_HOME/CyberAlien/CyVideoLab` (`~/.config` par défaut), avec `cases/` et `models/`. Les compilations sans installation gérée gardent `$XDG_DATA_HOME/CyberAlien/CyVideoLab` (`~/.local/share` par défaut). Dans VirtualBox, le rendu logiciel SDL est sélectionné par défaut ; `SDL_RENDER_DRIVER` permet de choisir un autre moteur.

---

<details>
<summary>Assembler une release Windows/Linux</summary>

Compilez et testez chaque plateforme, puis générez ses paquets localement. L’assemblage ci-dessous produit un manifeste GitHub commun aux deux systèmes et une liste complète des SHA-256. Publiez tout le dossier, y compris les moteurs et `*-portable-payload.zip` utilisés par l’updater. Il ne génère pas de fichier `.sig`.

```powershell
python scripts/assemble-cyinstaller-release.py `
  --windows build/releases/0.2.4/windows-ready --linux build/releases/0.2.4/linux-ready `
  --engine C:/tools/CyInstaller/cyinstall.exe --out build/releases/0.2.4/ready
```

</details>

## Licence

CyVideoLab est distribué sous [MIT](LICENSE). Les poids des détecteurs et les vidéos d’exemple conservent leurs propres conditions. Le paquet installe les notices complètes des composants natifs dans `LICENCES/` et les autres notices d’exécution dans `share/CyVideoLab/desktop-licenses`.

| Composant · source | Licence | Utilisation |
| --- | --- | --- |
| [FFmpeg](https://ffmpeg.org/) | [LGPL ou GPL selon la compilation](https://ffmpeg.org/legal.html) | Décodage et conteneurs |
| [OpenCV](https://opencv.org/) | [Apache 2.0](https://opencv.org/license/) | Mouvement, visages et points de repère |
| [LibTorch](https://pytorch.org/) | [BSD-3-Clause](https://github.com/pytorch/pytorch/blob/main/LICENSE) | Inférence face-swap optionnelle |
| [libcurl](https://curl.se/) | [Licence curl](https://curl.se/docs/copyright.html) | Téléchargements HTTPS optionnels |
| [nlohmann/json](https://github.com/nlohmann/json) · [PicoSHA2](https://github.com/okdshin/PicoSHA2) | [MIT](third_party/nlohmann/LICENSE.MIT) · [MIT](third_party/picosha2/LICENSE) | JSON et empreintes de fichiers |
| [CyMCPSDK et dépendances natives](LICENCES/SOURCES.txt) | MIT | Chat IA et MCP de l’application |
| CyUI · [Dear ImGui](https://github.com/ocornut/imgui) · [MD4C](https://github.com/mity/md4c) | MIT | Composants de l’interface et rendu du chat |
| [SDL3](https://github.com/libsdl-org/SDL) · [JetBrains Mono](https://github.com/JetBrains/JetBrainsMono) | zlib · SIL OFL 1.1 | Runtime et police de l’application |
| [Sous-ensemble Fluent System Icons](third_party/fluent-icons/README.md) | [MIT](third_party/fluent-icons/LICENSE) | Symboles portables de l’interface |
| [Sous-ensemble Fluent System Icons](third_party/fluent-icons/README.md) | [MIT](third_party/fluent-icons/LICENSE) | Symboles portables de l’interface |
| [CyDoc](https://github.com/MrMybal/CyDoc) | [MIT et notices du lecteur](Documentation/DocData/assets/licences/CyDoc-MIT.txt) | Documentation hors ligne |

## Références

- [Manuel hors ligne](Documentation/Documentation.html#/fr/overview)
- [Première analyse](Documentation/Documentation.html#/fr/quickstart), [examen et dossiers](Documentation/Documentation.html#/fr/examination) et [résolution des problèmes](Documentation/Documentation.html#/fr/troubleshooting)
- Le manuel complet anglais/français utilise **CyDoc 0.2.0**. Après téléchargement ou clonage du projet, ouvrez `Documentation/Documentation.html` depuis le disque avec son dossier `DocData` complet. La lecture ne nécessite ni serveur ni internet ; l’affichage des fichiers sur GitHub n’exécute pas le lecteur. Dans l’application, F1 ouvre l’aide contextuelle.
- [Schéma JSON du rapport](schema/forensic-report.schema.json) et [exemple de plugin natif](examples/source_duration/source_duration.cpp)
- [Corpus de validation](validation/corpus.json), [vidéos de test](videos-test/README.md) et [crédits des médias](videos-test/LICENCES.md)

## Découverte des API et Code Mode optionnel

Le serveur MCP et le chat Ollama utilisent directement CyMCPSDK 0.8.0. Découvrez les catégories et leurs comptes avec `cy_tools_search({view:"categories"})`, recherchez dans une catégorie, chargez le schéma nécessaire puis utilisez `cy_tools_call`. Le grep natif conserve le résultat complet et permet de le parcourir sans réexécuter la commande.

Compilez le SDK avec `CYMCP_BUILD_CODE_MODE=ON` et l’application avec `CYVIDEOLAB_CODE_MODE=ON` pour inclure QuickJS embarqué. Indiquez un fichier de configuration hôte dans `CYVIDEOLAB_AI_CONFIG` pour modifier les réglages par défaut : Code Mode et l’index documentaire à la demande sont activés. Les documents se lisent uniquement sur demande. Utilisez `code_mode:false` ou `documentation.enabled:false` pour désactiver une fonction. MCP accepte aussi `--ai-config PATH` et `--code-mode`. [Configuration, exemples, migration et vérification](examples/agent-tools/README.md).

L’option SDK `CYMCP_ENABLE_INSIGHT=ON` utilise un seul runtime partagé CyInsightLib. Définissez `CYVIDEOLAB_TRACE_FILE` pour une capture appartenant à l’application ; les noms de traces sont statiques et excluent arguments, scripts, liens et résultats.
