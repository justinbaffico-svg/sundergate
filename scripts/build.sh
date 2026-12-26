#!/usr/bin/env bash
# build.sh native | web | all
set -euo pipefail
cd "$(dirname "$0")/.."
what="${1:-all}"
if [[ $what == native || $what == all ]]; then
  # Some Macs have an SDK newer than their linker understands; fall back to one that links.
  if [[ $(uname) == Darwin && -z "${SDKROOT:-}" ]]; then
    probe="$(mktemp -d)"; echo 'int main(){}' > "$probe/a.cpp"
    if ! c++ "$probe/a.cpp" -o "$probe/a" 2>/dev/null; then
      for sdk in /Library/Developer/CommandLineTools/SDKs/MacOSX*.sdk; do
        if [[ ! -L $sdk ]] && c++ -isysroot "$sdk" "$probe/a.cpp" -o "$probe/a" 2>/dev/null; then export SDKROOT="$sdk"; fi
      done
    fi
    rm -rf "$probe"
  fi
  cmake -S . -B build-native -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build build-native
fi
if [[ $what == web || $what == all ]]; then
  emcmake cmake -S . -B build-web -G Ninja -DCMAKE_BUILD_TYPE=Release >/dev/null
  cmake --build build-web
  rm -rf dist && mkdir -p dist/game
  cp -R web/. dist/
  cp build-web/sundergate.{js,wasm,data} dist/game/
  gzip -9nc dist/game/sundergate.data > dist/game/sundergate.data.gz
  mkdir -p server/wasm && cp build-web/sg_server.js server/wasm/sg_server.mjs && cp build-web/sg_server.wasm server/wasm/
  du -sh dist | cut -f1
fi
