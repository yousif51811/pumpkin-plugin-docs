# Pumpkin plugin examples (C and C++)

Complete, compiled example plugins for the [Pumpkin](https://github.com/Pumpkin-MC/Pumpkin) Minecraft server, written in plain C and modern C++23. Every example is shown and explained in the guide at [`../index.html`](../index.html).

Each example is a single source file that produces one `.wasm` plugin component. C and C++ versions live side by side and do the same job (with the small differences noted below).

## Layout

```
examples/
├── Makefile
├── README.md
├── c/                         C examples (4)
│   ├── 01-hello/main.c        metadata + on_load + on_unload, logging
│   ├── 02-command/main.c      permission + command tree + handler
│   ├── 03-events/main.c       player-join event handler
│   └── 04-scheduler/main.c    repeating task + cancel on unload
├── cpp/                       C++ examples (4)
│   ├── 01-hello/main.cpp
│   ├── 02-command/main.cpp
│   ├── 03-events/main.cpp
│   └── 04-scheduler/main.cpp
└── scenarios/
    ├── c/
    │   ├── protect_region.c       blocking event, cancels block breaking
    │   ├── custom_enchantment.c   registers example:lifesteal
    │   ├── sidebar.c              scoreboard objective + sidebar display
    │   ├── join_counter.c         persistent counter in the plugin data folder
    │   └── ipc_ping.c             IPC echo handler + /ipc command
    └── cpp/
        ├── protect_region.cpp
        ├── custom_enchantment.cpp
        ├── sidebar.cpp
        ├── join_counter.cpp
        └── ipc_ping.cpp
```

| Source | Plugin metadata name | Output under `build/` |
| --- | --- | --- |
| `c/01-hello/main.c` | `hello-c` | `c/01-hello.wasm` |
| `c/02-command/main.c` | `hello-c` | `c/02-command.wasm` |
| `c/03-events/main.c` | `welcome-c` | `c/03-events.wasm` |
| `c/04-scheduler/main.c` | `announce-c` | `c/04-scheduler.wasm` |
| `cpp/01-hello/main.cpp` | `hello-cpp` | `cpp/01-hello.wasm` |
| `cpp/02-command/main.cpp` | `hello-cpp` | `cpp/02-command.wasm` |
| `cpp/03-events/main.cpp` | `welcome-cpp` | `cpp/03-events.wasm` |
| `cpp/04-scheduler/main.cpp` | `announce-cpp` | `cpp/04-scheduler.wasm` |
| `scenarios/c/protect_region.c` | `protect-spawn-c` | `scenarios/c/protect_region.wasm` |
| `scenarios/c/custom_enchantment.c` | `lifesteal-c` | `scenarios/c/custom_enchantment.wasm` |
| `scenarios/c/sidebar.c` | `sidebar-c` | `scenarios/c/sidebar.wasm` |
| `scenarios/c/join_counter.c` | `join-counter-c` | `scenarios/c/join_counter.wasm` |
| `scenarios/c/ipc_ping.c` | `ipc-echo-c` | `scenarios/c/ipc_ping.wasm` |
| `scenarios/cpp/protect_region.cpp` | `protect-spawn-cpp` | `scenarios/cpp/protect_region.wasm` |
| `scenarios/cpp/custom_enchantment.cpp` | `lifesteal-cpp` | `scenarios/cpp/custom_enchantment.wasm` |
| `scenarios/cpp/sidebar.cpp` | `sidebar-cpp` | `scenarios/cpp/sidebar.wasm` |
| `scenarios/cpp/join_counter.cpp` | `join-counter-cpp` | `scenarios/cpp/join_counter.wasm` |
| `scenarios/cpp/ipc_ping.cpp` | `ipc-echo-cpp` | `scenarios/cpp/ipc_ping.wasm` |

Note that `c/01-hello` and `c/02-command` both use the metadata name `hello-c`, and `cpp/01-hello` / `cpp/02-command` both use `hello-cpp` — load only one of each pair at a time in a single server, because Pumpkin skips a second plugin with the same metadata name.

## Requirements

1. **wasi-sdk 34** — the `wasm32-wasip3-clang` / `wasm32-wasip3-clang++` compilers.

   - Use version **34**, not 35 or newer: newer SDKs emit cooperative-threading features that Pumpkin 0.3.x cannot load yet.
   - Use the `wasip3` compilers, not `wasm32-wasip2-*`: the p2 target fails to link against the Pumpkin libraries with `undefined symbol: __wasm_get_stack_pointer`.

2. **Pumpkin plugin API package** (`Pumpkin-MC/pumpkin-api-c`, rolling `CI` release tag) with `include/` and `lib/libpumpkin-api.a` (C) and `lib/libpumpkin-api-cpp.a` (C++). Keep the headers and libraries from the same download together.

By default the build expects:

```
~/opt/wasi-sdk-34.0-x86_64-linux
~/opt/pumpkin-api
```

Override either path with `WASI_SDK_PATH` and `PUMPKIN_API_DIR`.

3. Optional: [`wasm-tools`](https://github.com/bytecodealliance/wasm-tools), used by `../scripts/verify.sh` to validate the output.

## Building

### With GNU make

```bash
cd examples
make
# or, with custom paths:
make WASI_SDK_PATH="$HOME/opt/wasi-sdk-34.0-x86_64-linux" PUMPKIN_API_DIR="$HOME/opt/pumpkin-api"
make clean
```

Outputs go to `examples/build/` (mirroring the source tree, see the table above).

### Without make: `scripts/verify.sh`

The repository also ships a dependency-free bash script that compiles every source with the exact same flags and validates each `.wasm` with `wasm-tools` when available:

```bash
WASM_TOOLS=/path/to/wasm-tools scripts/verify.sh
```

It prints one `ok` or `FAIL` line per source and exits non-zero on any failure. Expected last line:

```
30 compiled, 0 failed
```

### Exact per-file commands

C (example shown for `c/01-hello/main.c`):

```bash
"$WASI_SDK_PATH/bin/wasm32-wasip3-clang" -Oz \
  -I"$PUMPKIN_API_DIR/include" \
  "$PUMPKIN_API_DIR/lib/libpumpkin-api.a" main.c \
  -o hello-c.wasm -mexec-model=reactor
```

C++ (example shown for `cpp/01-hello/main.cpp`):

```bash
"$WASI_SDK_PATH/bin/wasm32-wasip3-clang++" -Oz \
  -std=c++23 -fbracket-depth=1024 -fno-exceptions \
  -I"$PUMPKIN_API_DIR/include" \
  "$PUMPKIN_API_DIR/lib/libpumpkin-api-cpp.a" main.cpp \
  -o hello-cpp.wasm -mexec-model=reactor
```

## Trying a plugin on a server

Copy the `.wasm` file into the `plugins/` folder next to the server executable (start the server from that folder), then start the server:

```bash
mkdir -p plugins
cp build/c/01-hello.wasm plugins/
./pumpkin
```

Useful in-game commands (permission `pumpkin:command.plugin`, operator level 3 by default):

- `/plugin list`
- `/plugin load <path-to-wasm>`
- `/plugin unload <metadata-name>`
- `/plugin hotreload enable|disable`

See `../index.html` (sections "Quick start", "Reference → pumpkin.toml" and "Troubleshooting") for details on permissions, config overrides and the permission cache in `plugins/permission_cache/loaded/`.

## Notes on individual examples

- **`03-events`** — the C version sends a generic welcome message to the joining player; the C++ version includes the player's name.
- **`04-scheduler`** — the C++ task broadcasts a chat announcement using `co_await server.BroadcastMessage(...)`; the C task only logs to the console to keep the example small (broadcasting from C uses the same waitable-set pattern as the other async C examples).
- **`scenarios/join_counter`** — declares `fs.read.data` and `fs.write.data`. On first load of a new build the server asks for confirmation in the console and caches the answer under `plugins/permission_cache/loaded/`. Data is stored at `plugins/data/join-counter-c/joins.txt` or `plugins/data/join-counter-cpp/joins.txt`. To skip the prompt, add:

  ```toml
  [plugins.overrides.join-counter-cpp]
  allowed_permissions = ["fs.read.data", "fs.write.data"]
  ```

  (or `join-counter-c` for the C build).
- **`scenarios/ipc_ping`** — plays both sides: a `handle_ipc_message` echo handler and an `/ipc <plugin> <message...>` command. To test with two copies, rename the second copy's metadata name **and** its permission node (`ipc-echo-cpp:use` → `<new-name>:use`), because the host requires a permission node to start with the plugin's own metadata name. A plugin cannot message itself.
- **`scenarios/custom_enchantment`** — registers a definition only (id, levels, slot, exclusive set); gameplay effects need separate event handlers.

## Verification status

The original 18 sources were recorded as compiling with wasi-sdk 34 (`clang 23.1.0-wasi-sdk`, target `wasm32-unknown-wasip3`) and pass `wasm-tools validate` (wasm-tools 1.264.0).

They have **not** been run against a live Pumpkin server in this repository's build environment. Loading, in-game behaviour and the server's permission prompts are described from the API and the Pumpkin server source, and should be confirmed on your server.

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
