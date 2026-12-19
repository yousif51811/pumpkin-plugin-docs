# Pumpkin Plugin Docs — C & C++

A beginner-friendly, single-page guide for writing Minecraft server plugins for [Pumpkin](https://github.com/Pumpkin-MC/Pumpkin) in C or C++.

**Open [`index.html`](index.html) in a browser.** It is completely self-contained (embedded CSS, JS and every code listing) and works offline from `file://`.

## What's inside the page

- **Start here** and a **Quick start** (install wasi-sdk 34, get the API package, build and load a hello plugin).
- **Core ideas**: mental model, lifecycle, handles and ownership, async calls (`co_await` in C++ vs waitable sets in C), events, commands and permissions, files/data folder, errors and logging.
- **4 small examples** in both C and C++, each explained line by line: hello plugin, slash command, event handler, repeating scheduler task.
- **5 real scenarios** in both C and C++: region protection, custom enchantment registration, sidebar scoreboard, persistent join counter, inter-plugin IPC ping/pong.
- **Troubleshooting** by failure stage (compile → validate → load → behaviour).
- **Reference**: exact build commands, every `[plugins]` key in `pumpkin.toml`, server `/plugin` commands, an API map (task → C/C++ call), host permissions, glossary, repo file map, and a detailed verification statement.
- **"Tell your agent this"** copy-paste prompt boxes on the genuinely tricky parts: toolchain setup, C's waitable-set async pattern, the C++ `wit-bindgen 0.64.1` event-handle quirk, commands, timers, region protection, enchantment gameplay hooks, live sidebars, persistence, IPC, and debugging.

Page features: sidebar table of contents with scroll-spy, live search (`/` shortcut), C/C++ tabs that switch every example at once, copy buttons on every code block and prompt, light/dark theme, prev/next links, mobile drawer, and print styles (which reveal both language panes).

## Repository layout

```
pumpkin-plugin-docs/
├── index.html              built single-file guide (committed)
├── README.md               this file
├── src/
│   └── index.html          page template; code listings are placeholders
├── scripts/
│   ├── build.mjs           embeds examples/ into index.html
│   └── verify.sh           compiles + validates all 18 examples
└── examples/
    ├── Makefile
    ├── README.md
    ├── c/                  C examples 01–04
    ├── cpp/                C++ examples 01–04
    └── scenarios/
        ├── c/              five scenario plugins
        └── cpp/
```

## How the page is built

Code listings on the page are not hand-copied. `src/index.html` contains empty placeholders such as:

```html
<code data-src="examples/c/01-hello/main.c"></code>
```

and `scripts/build.mjs` replaces each one with the HTML-escaped contents of that file from `examples/`, writing the root `index.html`:

```bash
node scripts/build.mjs
```

The script also **fails** if a referenced file is missing or if any `.c`/`.cpp` file under `examples/` is not shown on the page, so the page cannot silently drift from the tested sources. (`node` 18+ is enough; no npm packages are needed.)

After editing anything in `examples/` or `src/index.html`, run `node scripts/build.mjs` and commit the regenerated `index.html`.

## Verifying the examples

Requirements:

- **wasi-sdk 34** at `~/opt/wasi-sdk-34.0-x86_64-linux` (override with `WASI_SDK_PATH`). Use `wasm32-wasip3-clang` / `wasm32-wasip3-clang++`; do **not** use wasi-sdk 35+ or the `wasip2` compilers.
- **Pumpkin plugin API package** (`Pumpkin-MC/pumpkin-api-c`, rolling `CI` release) at `~/opt/pumpkin-api` (override with `PUMPKIN_API_DIR`), containing `include/` and `lib/libpumpkin-api.a` + `lib/libpumpkin-api-cpp.a`.
- Optional: [`wasm-tools`](https://github.com/bytecodealliance/wasm-tools) for validation.

Then run either:

```bash
cd examples && make          # GNU make
# or
WASM_TOOLS=/path/to/wasm-tools scripts/verify.sh
```

Expected output ends with `18 compiled, 0 failed`. See [`examples/README.md`](examples/README.md) for the per-example layout, metadata names and notes.

## Verification summary

Verified during this build:

- All 18 sources (9 C, 9 C++, covering both the four examples and five scenarios) compile cleanly with wasi-sdk 34 / clang 23.1.0-wasi-sdk (target `wasm32-unknown-wasip3`) using the exact commands shown on the page.
- All 18 resulting `.wasm` files pass `wasm-tools validate` (wasm-tools 1.264.0).
- `wasm-tools component wit` on a hello build shows the expected `pumpkin:plugin/*@0.2.0` imports.
- `scripts/build.mjs` embeds all 18 files (20 embeds, since the hello pair appears twice) with no missing or unreferenced sources.

Not verified:

- **Runtime behaviour on a live Pumpkin server.** No runnable Pumpkin server was available in the build environment; the plugins were validated as WebAssembly components but not played in game. The page says so in "How this was verified".
- Enchantment gameplay effects (the example registers a definition only).
- Host-side facts (plugin folder, config keys/defaults, permission names, `/plugin` commands, permission cache, data folder, IPC rules) were read from the Pumpkin server source at commit `8020f16a2bb0b2386e92077b9b93958b6e936325` (snapshot 2026-12-18), not observed on a running server.
- Only the Linux x86_64 build of wasi-sdk 34 was tested.

## Notes on C vs C++ differences in the examples

- `examples/c/03-events` sends a generic welcome message; `examples/cpp/03-events` includes the player's name.
- `examples/cpp/04-scheduler` broadcasts to chat (`co_await server.BroadcastMessage`); `examples/c/04-scheduler` only logs to the console.
- The C++ event handlers include a workaround for a `wit-bindgen 0.64.1` borrowed-handle quirk, documented in the guide and in the source comments. C handlers do not need it.
