# Build the CyVideoLab manual

Use Node.js 22+ and the official CyDoc 0.1.0 checkout at revision `93f64486d61dae27a94ae1e5a05a20f6edd99914`. Install and build the checkout using its README. From the CyVideoLab root, invoke the CyDoc CLI from that checkout.

```sh
node ../CyDoc/tools/cli.mjs build .CyDocBuild/cydoc.config.json
node ../CyDoc/tools/cli.mjs check .CyDocBuild/cydoc.config.json
```

Adjust the relative checkout path to match your layout. Author English pages under `manual/en` and their French translations under `manual/fr`. Keep page IDs, anchors, and media IDs in sync. Commit the generated `Documentation` folder with its inputs. Open `Documentation/Documentation.html` from disk for reading and testing.
