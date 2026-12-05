# CyVideoLab 0.2.4

[English](VERSION.md) · [README](README.fr.md) · [Manuel hors ligne](Documentation/Documentation.html#/fr/overview)

## Disponible dans cette version

- Bibliothèque d’analyse C++20, ABI pour les plugins natifs et rapport JSON commun v1.
- Chronologie CyUI intégrable et lecteur autonome SDL3 avec aide en anglais et en français.
- Chat Ollama et MCP stdio via CyMCPSDK 0.8.0, avec Code Mode embarqué et découverte documentaire activés par défaut.
- Poids des détecteurs proposés en téléchargement séparé et corpus de validation annoté.
- Installateurs et paquets portables autonomes Windows et Linux x64, avec données locales dans `UserData` et outil de mise à jour inclus.
- Aide hors ligne CyDoc 0.2.0, guides anglais/français complets, dépannage, schémas et liens F1 contextuels.

## Périmètre

Les paquets ciblent Windows x64 et Ubuntu 24.04 x64 (glibc 2.39 ou ultérieur). La couverture dépend des détecteurs sélectionnés, du cache de modèles et du codec source. Le détecteur de double compression cible un motif précis en H.264. Le chat IA explique les signaux du rapport et peut lancer l’analyse de la vidéo ouverte. Vérifiez ses réponses dans le rapport.

## Distribution et mises à jour

Installateurs Windows `.exe`, Linux `.run` et `.deb`, et portables complets par système. La politique CyInstaller est explicitement GitHub, sans clé ni signature cryptographique de release. Le dépôt est public : les assets et la source de mise à jour en ligne sont lisibles sans authentification. Les installateurs fonctionnent aussi hors ligne. Si l’accès devient privé, les mises à jour en ligne seront indisponibles. Les anciennes copies Ed25519 nécessitent la migration manuelle documentée.
