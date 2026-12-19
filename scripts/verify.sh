#!/usr/bin/env bash
# Compiles every example in examples/ and validates the resulting .wasm files.
# Same job as examples/Makefile, but written in bash so it also works on
# machines without GNU make.
#
#   WASI_SDK_PATH=... PUMPKIN_API_DIR=... scripts/verify.sh
set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EX="$ROOT/examples"
BUILD="$EX/build"

WASI_SDK_PATH="${WASI_SDK_PATH:-$HOME/opt/wasi-sdk-34.0-x86_64-linux}"
PUMPKIN_API_DIR="${PUMPKIN_API_DIR:-$HOME/opt/pumpkin-api}"
WASM_TOOLS="${WASM_TOOLS:-$(command -v wasm-tools || true)}"

CC="$WASI_SDK_PATH/bin/wasm32-wasip3-clang"
CXX="$WASI_SDK_PATH/bin/wasm32-wasip3-clang++"

for f in "$CC" "$CXX" "$PUMPKIN_API_DIR/include/pumpkin_api.h" \
         "$PUMPKIN_API_DIR/lib/libpumpkin-api.a" "$PUMPKIN_API_DIR/lib/libpumpkin-api-cpp.a"; do
  if [ ! -e "$f" ]; then
    echo "missing: $f" >&2
    echo "Set WASI_SDK_PATH / PUMPKIN_API_DIR to the folders that contain them." >&2
    exit 2
  fi
done

rm -rf "$BUILD"
mkdir -p "$BUILD"
pass=0
fail=0

compile() { # <compiler> <flags...> -- <src> <out>
  local src="$1" out="$2"; shift 2
  mkdir -p "$(dirname "$out")"
  local log
  if log=$("$@" "$src" -o "$out" -mexec-model=reactor 2>&1); then
    if [ -n "$WASM_TOOLS" ] && ! "$WASM_TOOLS" validate "$out" >/dev/null 2>&1; then
      echo "FAIL (invalid wasm) $src"
      fail=$((fail + 1)); return 1
    fi
    echo "ok   ${src#"$EX/"}"
    pass=$((pass + 1))
  else
    echo "FAIL $src"
    echo "$log" | sed 's/^/     /' | head -40
    fail=$((fail + 1)); return 1
  fi
}

for src in "$EX"/c/*/main.c; do
  [ -e "$src" ] || continue
  name="$(basename "$(dirname "$src")")"
  compile "$src" "$BUILD/c/$name.wasm" \
    "$CC" -Oz -I"$PUMPKIN_API_DIR/include" "$PUMPKIN_API_DIR/lib/libpumpkin-api.a"
done

for src in "$EX"/cpp/*/main.cpp; do
  [ -e "$src" ] || continue
  name="$(basename "$(dirname "$src")")"
  compile "$src" "$BUILD/cpp/$name.wasm" \
    "$CXX" -Oz -std=c++23 -fbracket-depth=1024 -fno-exceptions \
    -I"$PUMPKIN_API_DIR/include" "$PUMPKIN_API_DIR/lib/libpumpkin-api-cpp.a"
done

for src in "$EX"/scenarios/c/*.c; do
  [ -e "$src" ] || continue
  name="$(basename "$src" .c)"
  http_c=()
  if grep -q 'http_c.h' "$src"; then
    http_c=(-I"$ROOT/vendor/wasihttp/c" "$ROOT/vendor/wasihttp/c/wasihttp.c" \
            "$ROOT/vendor/wasihttp/c/wasihttp_component_type.o")
  fi
  compile "$src" "$BUILD/scenarios/c/$name.wasm" \
    "$CC" -Oz -I"$PUMPKIN_API_DIR/include" ${http_c[@]+"${http_c[@]}"} \
    "$PUMPKIN_API_DIR/lib/libpumpkin-api.a"
done

for src in "$EX"/scenarios/cpp/*.cpp; do
  [ -e "$src" ] || continue
  name="$(basename "$src" .cpp)"
  http_cpp=()
  if grep -q 'http_cpp.hpp' "$src"; then
    http_cpp=(-I"$ROOT/vendor/wasihttp/cpp" "$ROOT/vendor/wasihttp/cpp/wasihttp.cpp" \
              "$ROOT/vendor/wasihttp/cpp/wasihttp_component_type.o")
  fi
  compile "$src" "$BUILD/scenarios/cpp/$name.wasm" \
    "$CXX" -Oz -std=c++23 -fbracket-depth=1024 -fno-exceptions \
    -I"$PUMPKIN_API_DIR/include" ${http_cpp[@]+"${http_cpp[@]}"} \
    "$PUMPKIN_API_DIR/lib/libpumpkin-api-cpp.a"
done

echo
echo "$pass compiled, $fail failed"
[ "$fail" -eq 0 ]
