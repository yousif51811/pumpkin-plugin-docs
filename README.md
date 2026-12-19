# Pumpkin Plugin Docs — C & C++

A beginner-friendly, offline guide to writing Minecraft server plugins for [Pumpkin](https://github.com/Pumpkin-MC/Pumpkin), with a complete public API reference.

**Open [`index.html`](index.html) in a browser.** CSS, JavaScript, reference content and code listings are embedded; no server or internet connection is needed to read it.

## What is documented

- **3,109 public WIT declarations across 48 interfaces/worlds**, including **1,942 functions** matched to exact C and C++ declarations from the pinned API release.
- Module workflows, practical pitfalls, parameter/return guidance, async behavior, ownership, linked types, fields, enum values, source links, wrappers and generated cleanup helpers.
- Beginner walkthroughs for players, chat/text, inventory, worlds, event edits, UI selection, scheduling, files, HTTP, IPC and gameplay extensions.
- **32 complete plugins**: four introductory examples and twelve scenarios in each language, including region protection, enchantment definitions, sidebars, persistence, IPC, HTTP, skins, welcome kits, chat filtering, world clocks, player panels and inventory gifts.
- **8 compiler-checked tutorial fragments**, with clear setup and expected results.
- Quick start, toolchain/build commands, permissions, troubleshooting and verification limits.
- First-project guidance: choosing C/C++, a copyable command-plugin structure, an edit/build/reload loop, API/server/toolchain compatibility checks, and an async primer.
- An offline interactive starter builder that previews and downloads a customized C or C++ command plugin project as a ZIP.

The page has task-based entry points, a module directory, symbol search in both languages, expandable function/type cards, deep links, global C/C++ tabs, build-time syntax highlighting, copy buttons, light/dark themes and a mobile drawer. Existing guide links remain valid.

## Version and provenance

Reference snapshot: **`pumpkin:plugin@0.2.1`**, API commit `e9ee92dd9357b0cbb71d239e3a1461d2af59016a`, WIT commit `432e61d3891e5d9845d92c3df173c2c1e28c3277`, wit-bindgen **0.64.1**. See [`reference/version.json`](reference/version.json) for hashes and [`reference/README.md`](reference/README.md) for updating the reference.

Host configuration notes from the original guide use Pumpkin commit `8020f16a2bb0b2386e92077b9b93958b6e936325`. They are identified separately from the API snapshot and do not establish runtime compatibility with an arbitrary server version.

## Build the guide

Requires Node 18+ and Python 3.9+, with no third-party packages:

```sh
node scripts/build.mjs
node scripts/check-highlighting.mjs
python3 scripts/check-reference.py
```

The build checks the pinned source hashes and inventory, generates the reference, and embeds every plugin source and tutorial fragment. Missing sources, undocumented example files or unmapped functions fail the build. Commit the regenerated root `index.html` after editing documentation or examples.

Source layout:

- `src/index.html`: guide layout, existing tutorials, styles and browser behavior.
- `reference/`: pinned upstream inputs, generated inventory, module guides, call notes and new walkthroughs/fragments.
- `examples/`: complete C/C++ plugin sources, HTTP helpers, WIT and Makefile.
- `scripts/`: page generation, reference integrity checks, plugin verification and HTTP binding regeneration.
- `vendor/wasihttp/`: checked-in HTTP bindings and licenses.

## GitHub Pages

The committed `index.html` works at a repository Pages URL such as `https://yousif51811.github.io/pumpkin-plugin-docs/`. All runtime assets are embedded, navigation uses fragment links, and `.nojekyll` disables Jekyll processing. No backend, npm install or domain-root asset path is required.

For the included deployment workflow, select **Settings → Pages → Source → GitHub Actions**, then run **Validate docs and publish Pages** on `main` from the Actions tab. Pushes and pull requests build and validate the site; publishing is an explicit manual workflow run. Only `index.html` and `.nojekyll` enter the public site artifact, so SDK downloads, source snapshots and build tools are not deployed.

Alternatively, GitHub’s **Deploy from a branch → main → /(root)** mode can serve the committed page directly. To check project-path compatibility locally, run `python3 scripts/check-pages.py` after building.

## Compile and validate examples

Use **wasi-sdk 34** with `wasm32-wasip3-clang`/`wasm32-wasip3-clang++` and the matching API package’s headers and libraries. Set paths explicitly on macOS or whenever using a non-default location:

```sh
export WASI_SDK_PATH=/path/to/wasi-sdk-34
export PUMPKIN_API_DIR=/path/to/pumpkin-api
make -C examples
# Compile every complete plugin, optionally validating each output:
WASM_TOOLS=/path/to/wasm-tools bash scripts/verify.sh
# Also compile-check tutorial fragments:
python3 scripts/check-reference.py --compile-snippets
```

Expected plugin summary: `32 compiled, 0 failed`. See [`examples/README.md`](examples/README.md) for metadata names, output paths and server instructions. HTTP recipes link the extra vendored bindings automatically.

## Verification

During this documentation update, all **32 complete plugins compiled** with the pinned API release and **wasi-sdk 34 on macOS x86_64**, and all **32 components passed wasm-tools 1.264.0 validation**. The hello component exposes the expected `pumpkin:plugin/*@0.2.1` imports. All **8 tutorial fragments passed compiler checks**.

The documentation checks cover inventory completeness, source hashes, module-guide coverage, function mappings, symbol anchors, internal links and embedded sources. Compilation and component validation do **not** establish in-game behavior. No live Pumpkin server session was run; recipes state expected results for you to test on a compatible server. Upstream behavior absent from the contract is marked as unspecified rather than invented.
