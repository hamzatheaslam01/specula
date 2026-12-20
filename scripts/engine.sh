#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
out="$HOME/.cache/specula-build"

build() { cmake --preset "$1" >/dev/null && cmake --build "$out/$1"; }

command="${1:-}"
[ $# -gt 0 ] && shift
case "$command" in
  build) build native ;;
  test)  build native && ctest --test-dir "$out/native" --output-on-failure ;;
  asan)  build asan && ctest --test-dir "$out/asan" --output-on-failure \
           && python3 reference/oracle.py diff --cli "$out/asan/specula" --count 20 "$@" ;;
  diff)  build native && python3 reference/oracle.py diff --cli "$out/native/specula" "$@" ;;
  cli)   build native >/dev/null && "$out/native/specula" "$@" ;;
  wasm)  set +u; source "$HOME/emsdk/emsdk_env.sh" >/dev/null 2>&1; set -u
         emcmake cmake --preset wasm >/dev/null && cmake --build "$out/wasm"
         mkdir -p web/src/engine/generated
         cp "$out/wasm/specula.mjs" web/src/engine/generated/ ;;
  *) echo "usage: engine.sh build | test | asan [diff options] | diff [diff options] | cli [arguments] | wasm" >&2
     exit 2 ;;
esac
