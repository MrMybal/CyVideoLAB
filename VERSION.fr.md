# CyVideoLab 0.2.1

[English](VERSION.md) · [README](README.fr.md) · [Manuel hors ligne](Documentation/Documentation.html#/fr/overview)

## Disponible dans cette version à compiler

- Bibliothèque d’analyse C++20, ABI pour les plugins natifs et rapport JSON commun v1.
- Chronologie CyUI intégrable et lecteur autonome SDL3 avec aide en anglais et en français.
- Chat Ollama et MCP stdio optionnels via CyToolsCore 0.14.1 et son transport CyMCPSDK 0.7.2 épinglé.
- Poids des détecteurs proposés en téléchargement séparé et corpus de validation annoté.

## Périmètre

Le paquet autonome a été essayé sous Windows x64. La couverture dépend des détecteurs sélectionnés, du cache de modèles et du codec source. Le détecteur de double compression cible un motif précis en H.264. Le chat IA explique les signaux du rapport et peut lancer l’analyse de la vidéo ouverte. Vérifiez ses réponses dans le rapport.
