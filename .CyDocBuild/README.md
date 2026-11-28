# Documentation toolchain

The reader uses **CyDoc 0.2.0**, independently of CySlyn 0.1.0. Node.js 22+ is needed only for generation.
CyDoc is consumed from its official built checkout, not from an unrelated npm package.

```sh
git clone --branch v0.2.0 --depth 1 https://github.com/MrMybal/CyDoc.git CyDoc
cd CyDoc
git rev-parse HEAD
npm ci
npm run build
```

The expected release revision is recorded in [toolchain.json](toolchain.json).
Set `CYDOC_ROOT` to that checkout's absolute path, then run from the CySlyn root:

```powershell
$env:CYDOC_ROOT = (Resolve-Path ../CyDoc).Path # adapt to your checkout location
node .CyDocBuild/build.mjs build
node .CyDocBuild/build.mjs check
```

Both commands regenerate `Documentation/`. Edit `manual/en/` first and fully translate `manual/fr/` with matching
page IDs, parents, anchors and revision metadata. Keep assets in `assets/`. The human content roots must not
contain build records or agent instructions. Local working records belong in ignored `internal/`.

Distribute the entire generated folder, including `Documentation.html`, `DocAI.md`, `DocData/` and its notices.
Open `Documentation/Documentation.html` directly from disk to check navigation, search, anchors and both languages.
The CMake install copies the complete manual to `share/CySlyn/Documentation` when the generated reader exists.
