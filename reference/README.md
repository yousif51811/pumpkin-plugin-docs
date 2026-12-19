# API reference sources

The reference covers **3,109 WIT declarations**, including **1,942 functions**, across **48 interfaces/worlds**, from `pumpkin:plugin@0.2.1`. This includes records, variants, enums, flags, aliases, resources and host callbacks. Generated ABI support is listed separately, and both public wrapper headers are included in full.

`version.json` pins the API commit, WIT commit, release asset, generator version and SHA-256 of every source snapshot file. `snapshot/` contains upstream WIT and release headers with their licenses. These are documentation inputs, not replacement libraries for building plugins. Keep headers and libraries from the same API release together.

`guides.json` contains the human-written module workflows and pitfalls. `notes.json` adds practical advice for individual calls. `tutorials.html` contains task-oriented walkthroughs; `snippets/` contains their compilable C/C++ fragments. Complete plugin examples remain under `examples/`.

`inventory.json` is generated from the pinned WIT and headers. It preserves upstream descriptions, WIT contracts, exact C/C++ declarations, packed C argument records and stable symbol IDs. Missing function mappings fail the build. WIT aliases inlined by the C++ generator are labeled explicitly rather than assigned invented declarations. Upstream behavior not specified in a contract is not guessed.

## Rebuild and validate

Requires Node 18+ and Python 3.9+; no third-party packages are required.

```sh
python3 scripts/api-reference.py --check
node scripts/build.mjs
python3 scripts/check-reference.py
# With the matching WASI SDK/API package installed:
WASI_SDK_PATH=/path/to/wasi-sdk-34 PUMPKIN_API_DIR=/path/to/pumpkin-api \
  WASM_TOOLS=/path/to/wasm-tools bash scripts/verify.sh
WASI_SDK_PATH=/path/to/wasi-sdk-34 PUMPKIN_API_DIR=/path/to/pumpkin-api \
  python3 scripts/check-reference.py --compile-snippets
```

All documentation generation works offline after checkout. Root `index.html` is the generated self-contained deliverable; do not edit it directly. Symbol search recognizes both languages and opens collapsed entries when following a result or deep link.

## Updating the API snapshot

1. Download a specific API release and record its full commit and asset digest. Obtain the WIT revision referenced by **that commit**, rather than independently using latest WIT.
2. Replace the four snapshot headers and WIT sources; retain license notices. Update `version.json`, including source hashes. Review any host-specific behavior against a compatible server revision separately.
3. Run `python3 scripts/api-reference.py --write-inventory`. Review the inventory diff for added, changed and removed declarations. The extractor rejects unknown WIT members and unmapped C/C++ functions.
4. Update module guides, call notes and affected tutorials/examples. The checks require one guide per module and valid note targets.
5. Regenerate the page, run structural checks, compile all plugins/fragments and validate components. Record the exact verification scope. Test runtime behavior on a compatible server before claiming it works in game.

The inventory acceptance flag is an explicit review step, not something the normal build invokes. Snapshot hash mismatches fail before generation. Generic ownership/async notes explain binding conventions; per-call upstream documentation remains the source for gameplay semantics, ranges and permission requirements.
