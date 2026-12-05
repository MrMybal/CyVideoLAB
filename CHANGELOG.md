# Changelog

## [0.2.4] - 2026-12-05
<!-- cyinstaller: severity=recommended -->

### Changed

- Integrated CyMCPSDK 0.8.0 directly, with on-demand schemas, searchable API categories and native paginated result grep.
- Enabled embedded Code Mode and documentation discovery by default; documents are read only on demand and both features can be disabled explicitly.
- Added readable agent guidance and bilingual manual resources, plus configurable CyDoc and other documentation links.
- Shared one application-owned CyInsightLib session with static trace names and no argument, script, link or result payloads.
- Removed the unused CyToolsCore communication DLL and documented the API name migration.
- Rebuilt Windows and Linux packages locally, preserving installed/portable data and the existing update policy.

## [0.2.3] - 2026-11-28
<!-- cyinstaller: severity=recommended -->

### Changed

- Updated CyInstaller to the published 0.1.0 engine at revision 410d520 for installation, prepared updates and portable maintenance.
- Selected GitHub verification mode explicitly, using HTTPS and SHA-256 without a signing key.
- Added a native Debian package alongside the Linux .run installer, with per-user investigation data outside the package.
- Made bundled Linux libraries resolve their transitive dependencies beside the application instead of requiring the build prefix.
- Preserved installed and portable data paths and documented the manual migration from earlier Ed25519 builds.
- Updated the English/French offline manual and release download instructions.

## [0.2.2] - 2026-11-28
<!-- cyinstaller: severity=recommended -->

### Changed

- Updated the bilingual offline manual to CyDoc 0.2.0, with a first-analysis tutorial, examination guides, troubleshooting and contextual help.
- Resolved shared detector weights through CyModelHub with pinned size and SHA-256 verification.
- Added Linux setup packaging and preserved investigation data during managed installation and updates.
- Prepared Windows and Linux x64 setup and portable distributions.
- Kept portable preferences and case files beside the application and bundled the Windows C++ runtime for offline installation.
- Bundled fallback control symbols on Linux and tied interface/export version labels to the CMake application version.
- Bundled fallback control symbols on Linux and tied interface/export version labels to the CMake application version.

## [0.2.1] - 2026-11-26
<!-- cyinstaller: severity=recommended -->

### Added

- Windows x64 setup and managed updates through CyInstaller.
- A command in the Help menu to check for updates and open the CyInstaller window.
