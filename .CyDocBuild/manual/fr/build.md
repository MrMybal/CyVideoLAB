---
id: build
title: Compiler et installer
description: Compiler la bibliothèque ou l’application avec les dépendances optionnelles nécessaires.
section: Référence développeur
order: 10
previous:
next: integration#library
sourceRevision: 8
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

Activez `CYVIDEOLAB_DESKTOP=ON` et pointez `CYVIDEOLAB_CYUI_SOURCE_DIR` vers CyUI 1.3.0 au commit `1e9ed1f5fb6981fb54644184766c44a3cb93691e`. Utilisez SDL3 3.4 ou ultérieur, ou indiquez ses sources avec `CYVIDEOLAB_SDL3_SOURCE_DIR`. Le chat et MCP utilisent CMake 3.24 ou ultérieur et directement CyMCPSDK 0.8.0. Compilez le composant de chat du SDK avec la même copie de CyUI. Fournissez le préfixe du SDK dans `CMAKE_PREFIX_PATH`. Désactivez `CYVIDEOLAB_MCP` et `CYVIDEOLAB_CHAT` pour compiler le lecteur seul.

Installez le composant `Desktop` pour obtenir `bin/cyvideolab_desktop.exe` sous Windows avec ses fichiers d’aide. Pour une installation portable, indiquez `CYVIDEOLAB_WINDOWS_RUNTIME_DIRS` et `CYVIDEOLAB_WINDOWS_RUNTIME_NOTICES` avant la compilation. Le système cible utilise le runtime Visual C++ correspondant. Le README du dépôt détaille la compilation du SDK. Compilez le SDK avec `CYMCP_BUILD_CODE_MODE=ON` et l’application avec `CYVIDEOLAB_CODE_MODE=ON` pour disposer du JavaScript embarqué, activé par défaut dans la compilation standard. Code Mode et l’index documentaire à la demande se configurent ou se désactivent avec `CYVIDEOLAB_AI_CONFIG` ; consultez le guide des connexions.

L’application utilise le client C++ MIT de CyModelHub. Renseignez `CYVIDEOLAB_MODELHUB_SOURCE_DIR` pour utiliser une copie locale de ses sources. Sans copie locale, CMake récupère la révision épinglée. Installez le service CyModelHub séparément. Pour activer le test isolé du catalogue et de l’installation de poids, renseignez `CYVIDEOLAB_MODELHUB_TEST_SERVICE` avec l’exécutable du service.

## Exécuter le corpus de validation {#corpus}

Ce parcours développeur produit des vidéos de comparaison et des rapports de détecteurs. Pour examiner une vidéo existante dans l’application, commencez plutôt par [votre première analyse](doc:quickstart).

Compilez avec `CYVIDEOLAB_VALIDATION=ON`. Utilisez `cyvideolab_reference_media` pour télécharger les médias sources épinglés et `cyvideolab_corpus` pour générer les clips de contrôle et le manifeste. Les cas H.264 nécessitent un exécutable FFmpeg avec libx264. Sélectionnez-le avec `CYVIDEOLAB_CORPUS_FFMPEG_EXECUTABLE`.

```sh
cmake --build build/release --target cyvideolab_reference_media
cmake --build build/release --target cyvideolab_corpus
cyvideolab_validation fetch-models model-cache
cyvideolab_validation report video.mp4 report.json model-cache
cyvideolab_validation corpus build/release/validation/corpus/manifest.json results model-cache
```

Lancez `cyvideolab_validation` depuis son dossier de compilation ou d’installation, ou ajoutez ce dossier au PATH. La commande de téléchargement des poids utilise une compilation avec HTTPS.

## Générer les releases installables et portables {#packaging}

Utilisez la release CyInstaller 0.1.1 et les SHA-256 des moteurs indiqués dans `.cyinstaller/engine.json`. Vérifiez l’archive téléchargée avant de l’exécuter. Le manifeste choisit explicitement `signing.mode: github` et conserve l’identifiant permanent ainsi que les chemins des données installées/portables. Aucune clé de signature, vérification externe ni tâche GitHub Actions n’est nécessaire.

Exécutez `scripts/package-cyinstaller.ps1` sous Windows et `scripts/package-cyinstaller-linux.sh` dans Linux/WSL après compilation et tests. Le script Linux produit `.run`, `.deb` et portable ; Debian utilise la configuration XDG par utilisateur et le moteur local sous `/opt/mrmybal.cyvideolab`. Il n’ajoute aucun dépôt APT éditeur. Assemblez les deux sorties avec `scripts/assemble-cyinstaller-release.py`. Le README du dépôt fournit les commandes complètes.

Gardez `app.name: CyVideoLab`, `install.default_dir: "{programs}/{app.name}"` et `install.allow_custom_dir: true`. Le parent personnel existant et les chemins des données restent stables. Les raccourcis et noms de désinstallation utilisent le nom du produit. Une correction de paquetage peut réutiliser le payload vérifié de la release avec `cyinstall release --app-dir` : actualisez les ressources concernées et régénérez l’ensemble des livrables sans recompiler ni changer la version de l’application.

Publiez tout le dossier généré : manifeste applicatif, `update.json`, liste SHA-256, moteurs de chaque plateforme, payloads de mise à jour, `*-portable.zip` complets, `*-portable-payload.zip` et installateurs. Le mode GitHub ne produit pas de `.sig`. Conservez la visibilité du dépôt configuré ; tant qu’il est privé, distribuez les fichiers hors ligne par téléchargement authentifié et décrivez la [limite des mises à jour en ligne](doc:troubleshooting#updates).
