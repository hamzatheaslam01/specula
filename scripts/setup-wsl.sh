#!/usr/bin/env bash
# One-time setup. Needs cmake and ninja-build from apt first.
set -euo pipefail
command -v cmake && command -v ninja
[ -d "$HOME/emsdk" ] || git clone https://github.com/emscripten-core/emsdk.git "$HOME/emsdk"
cd "$HOME/emsdk"
git pull --ff-only
./emsdk install 5.0.7
./emsdk activate 5.0.7
