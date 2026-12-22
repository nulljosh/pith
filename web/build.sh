#!/bin/sh
# Builds site/pith.wasm, the codec for the landing page. Needs uv, which fetches Zig for its compiler.
set -eu
cd "$(dirname "$0")/.."
uv run -q --no-project --with ziglang==0.17.1 python -m ziglang c++ -target wasm32-wasi -mexec-model=reactor \
    -O2 -std=c++17 -fexceptions -Wl,--strip-all -o site/pith.wasm web/pith.cpp
wc -c site/pith.wasm
