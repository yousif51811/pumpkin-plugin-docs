# Pumpkin Plugin Docs — C & C++

A beginner-friendly, single-page guide for writing Minecraft server plugins for [Pumpkin](https://github.com/Pumpkin-MC/Pumpkin) in C or C++.

**Open [`index.html`](index.html) in a browser.** It is completely self-contained (embedded CSS, JS and every code listing) and works offline from `file://`.

## What's inside the page

- **Start here** and a **Quick start** (install wasi-sdk 34, get the API package, build and load a hello plugin).
- **Core ideas**: mental model, lifecycle, handles and ownership, async calls (`co_await` in C++ vs waitable sets in C), events, commands and permissions, files/data folder, errors and logging.
- **4 small examples** in both C and C++, each explained line by line: hello plugin, slash command, event handler, repeating scheduler task.
- **11 real scenarios** in both C and C++: region protection, custom enchantment registration, sidebar scoreboard, persistent join counter, inter-plugin IPC ping/pong.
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
│   └── verify.sh           compiles + validates all 30 examples
└── examples/
    ├── Makefile
    ├── README.md
    ├── c/                  C examples 01–04
    ├── cpp/                C++ examples 01–04
    └── scenarios/
        ├── c/              eleven scenario plugins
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

Expected output ends with `30 compiled, 0 failed`. See [`examples/README.md`](examples/README.md) for the per-example layout, metadata names and notes.

## Verification summary

Recorded verification from the original 18-example build:

- The original 18 sources (9 C, 9 C++) were recorded as compiling cleanly with wasi-sdk 34 / clang 23.1.0-wasi-sdk (target `wasm32-unknown-wasip3`) using the exact commands shown on the page.
- All 18 resulting `.wasm` files pass `wasm-tools validate` (wasm-tools 1.264.0).
- `wasm-tools component wit` on a hello build shows the expected `pumpkin:plugin/*@0.2.0` imports.
- Current documentation check: `scripts/build.mjs` embeds all 30 files (32 embeds, since the hello pair appears twice) with no missing or unreferenced sources.

Not verified:

- **Runtime behaviour on a live Pumpkin server.** No runnable Pumpkin server was available in the build environment; the plugins were validated as WebAssembly components but not played in game. The page says so in "How this was verified".
- Enchantment gameplay effects (the example registers a definition only).
- Host-side facts (plugin folder, config keys/defaults, permission names, `/plugin` commands, permission cache, data folder, IPC rules) were read from the Pumpkin server source at commit `8020f16a2bb0b2386e92077b9b93958b6e936325` (snapshot 2026-12-18), not observed on a running server.
- Only the Linux x86_64 build of wasi-sdk 34 was tested.

## Notes on C vs C++ differences in the examples

- `examples/c/03-events` sends a generic welcome message; `examples/cpp/03-events` includes the player's name.
- `examples/cpp/04-scheduler` broadcasts to chat (`co_await server.BroadcastMessage`); `examples/c/04-scheduler` only logs to the console.
- The C++ event handlers include a workaround for a `wit-bindgen 0.64.1` borrowed-handle quirk, documented in the guide and in the source comments. C handlers do not need it.

## Added scenarios and WASI HTTP

The guide now includes 30 plugin sources: four small examples and eleven scenarios in each language. The six added recipes are `http_fetch`, `skin_http`, `welcome_kit`, `chat_filter`, `world_clock` and `player_panel`, under `examples/scenarios/{c,cpp}/` (or `scenarios/{c,cpp}/` from this folder). Each builds to the matching `build/scenarios/<language>/<name>.wasm`.

| Scenario | Metadata names (C / C++) | Try it |
| --- | --- | --- |
| `http_fetch` | `http-fetch-c` / `http-fetch-cpp` | Load and inspect GET/POST logs |
| `skin_http` | `skin-http-c` / `skin-http-cpp` | `/skin`, `/skin reload`, `/skin parts 127` |
| `welcome_kit` | `welcome-kit-c` / `welcome-kit-cpp` | Join; receives items and teleports on every join |
| `chat_filter` | `chat-filter-c` / `chat-filter-cpp` | Send ordinary chat, then `BUY GOLD` |
| `world_clock` | `world-clock-c` / `world-clock-cpp` | `/clock noon`, `/clock storm`, `/clock clear` |
| `player_panel` | `player-panel-c` / `player-panel-cpp` | `/panel`, `/panel heal`, `/panel fly` |

Load one variant of a command recipe at a time. The clock and panel permissions default to Allow, including state-changing commands; restrict them for a public server.

HTTP recipes use `wasi:http` 0.3.0 with checked-in wit-bindgen 0.64.1 bindings. Declare and grant `http.outbound`; the skin example also needs `fs.read.data` and `fs.write.data`. These are separate from command permission nodes and socket permissions. The guide’s “WASI HTTP setup and helper contract” section includes per-plugin `pumpkin.toml` grants and full C/C++ link commands.

The build automatically links `vendor/wasihttp/{c,cpp}/wasihttp.{c,cpp}` and its `wasihttp_component_type.o` for HTTP recipes. Helpers live in `examples/common/`; WIT inputs live in `examples/wit/wasihttp/`. Normal builds need no binding generator. Regeneration uses `scripts/gen-http-bindings.sh`; see `vendor/wasihttp/NOTICE.md` for provenance and licenses.

Start Send before writing request body/trailers. C resumes through the matching export callback and supports only one active HTTP request per plugin; its body pointer lasts only through the completion callback. C++ uses `co_await` and returns owned data; check transport success and HTTP status separately. Both helpers use HTTPS, buffer entire responses and contain simple JSON field extractors rather than complete parsers.

The historical compile/validation results above apply to the original 18 sources. The twelve added scenario sources are documented and embedded, but were not recompiled or run on a live server during this documentation update. A complete verification run should end with `30 compiled, 0 failed`.
