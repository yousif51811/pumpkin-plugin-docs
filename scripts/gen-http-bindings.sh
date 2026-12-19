#!/usr/bin/env bash
# Regenerates the vendored wasi:http bindings in vendor/wasihttp/.
#
#   WIT_BINDGEN=/path/to/wit-bindgen scripts/gen-http-bindings.sh
#
# The bindings were generated with wit-bindgen 0.64.1 (the same generator
# version that produced the Pumpkin API headers). They are checked in so the
# examples build without running wit-bindgen yourself.
#
# WIT source: examples/wit/wasihttp/world.wit plus the dependency .wit files
# in examples/wit/wasihttp/deps/ (copied from wasmtime v51.0.2, WASI HTTP
# 0.3.0). See vendor/wasihttp/NOTICE.md for licensing.
set -eu

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WIT="$ROOT/examples/wit/wasihttp"
OUT="$ROOT/vendor/wasihttp"

WIT_BINDGEN="${WIT_BINDGEN:-$(command -v wit-bindgen || true)}"
if [ -z "$WIT_BINDGEN" ] || [ ! -x "$WIT_BINDGEN" ]; then
  echo "wit-bindgen 0.64.1 not found." >&2
  echo "Set WIT_BINDGEN=/path/to/wit-bindgen-0.64.1 and run again." >&2
  exit 2
fi

version="$("$WIT_BINDGEN" --version 2>/dev/null || true)"
case "$version" in
  *0.64.1*) ;;
  *) echo "warning: expected wit-bindgen 0.64.1, got: ${version:-unknown}" >&2 ;;
esac

rm -rf "$OUT/c" "$OUT/cpp"
mkdir -p "$OUT/c" "$OUT/cpp"

"$WIT_BINDGEN" c "$WIT" --out-dir "$OUT/c"
"$WIT_BINDGEN" cpp "$WIT" --out-dir "$OUT/cpp"
# The C++ generator also emits a copy of wit.h; the API package already ships
# the matching include/wit.h, so only keep the generated http header/source.
rm -f "$OUT/cpp/wit.h"

echo "Regenerated wasi:http bindings in $OUT"
