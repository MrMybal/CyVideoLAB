# Build the CyVideoLab manual

Use Node.js 22+ and the official [CyDoc 0.2.0](https://github.com/MrMybal/CyDoc/tree/9837f815cdaa67e3206f68e15d04f4700f040dbf) checkout at revision `9837f815cdaa67e3206f68e15d04f4700f040dbf`. CyDoc is not published to the npm registry. Reuse a built checkout at that revision or prepare one in the ignored working directory below. Run these commands from the CyVideoLab root:

```sh
git clone https://github.com/MrMybal/CyDoc.git .CyDocBuild/internal/CyDoc
git -C .CyDocBuild/internal/CyDoc checkout 9837f815cdaa67e3206f68e15d04f4700f040dbf
npm ci --prefix .CyDocBuild/internal/CyDoc
npm run build --prefix .CyDocBuild/internal/CyDoc
node .CyDocBuild/internal/CyDoc/tools/cli.mjs build .CyDocBuild/cydoc.config.json
node .CyDocBuild/internal/CyDoc/tools/cli.mjs check .CyDocBuild/cydoc.config.json
node .CyDocBuild/verify.mjs
```

Adjust the checkout path when reusing an existing build. Both CLI commands validate and **write** the export. The application version remains 0.2.3; it is independent of the CyDoc reader version. Only `image` and `graph` are enabled; static SVG diagrams need no module or external library. No application logo currently exists, so the reader retains its default book icon.

Before authoring, read CyDoc's pinned [ai/README.md](https://github.com/MrMybal/CyDoc/blob/9837f81/ai/README.md), [UPDATE.md](https://github.com/MrMybal/CyDoc/blob/9837f81/ai/UPDATE.md), [INTEGRATION.md](https://github.com/MrMybal/CyDoc/blob/9837f81/ai/INTEGRATION.md) and [AUTHORING.md](https://github.com/MrMybal/CyDoc/blob/9837f81/ai/AUTHORING.md). Host project instructions and the requested scope take precedence.

Author English pages under `manual/en` and complete French translations under `manual/fr`. Keep page IDs, explicit anchors, media/node/port IDs and reading destinations in sync. Increment `revision` when meaning changes and update French `sourceRevision` after translation. Preserve the routes in `public-links.json`; changes to parents or reading order do not require changing page IDs.

The overview leads to a first-analysis tutorial, reports, examination, detectors, connections and troubleshooting. Build and integration form a separate developer path. Use useful descriptions, `parent` IDs and explicit `previous`/`next` destinations. Tutorials explain actions, expected results and recovery; troubleshooting starts from symptoms. Verify facts against the current UI and public API. Keep documentation maintenance and verification records in this workspace, outside both content roots. The generated `Documentation/DocAI.md` remains separate from human pages and search.

Commit the generated `Documentation` folder with its inputs. Ship that whole folder, including notices, without `.CyDocBuild`. Do not edit `DocData/data.js`, its manifest or bundles by hand. For a clean distribution, build into a fresh staging directory using `buildSite(configPath, {out: stagingPath})`, then copy the resulting tree; the compiler does not remove obsolete copied assets automatically. Preserve unrelated application-owned files when updating an existing export.

`verify.mjs` checks the published contract, translation structure, README and native help routes, local resources and AI separation. It then opens the real export in a separate **headless** Chrome/Edge process through `file://`, with networking offline, and checks all pages, search, language switching, media, diagrams and compact layouts. It never controls the desktop. Set `CYDOC_BROWSER` to a Chromium executable if auto-detection fails. Screenshots and the verification report go to ignored `internal/verification/`. These checks do not exercise SDL's native F1 event or certify other operating systems.
