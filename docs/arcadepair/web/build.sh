#!/usr/bin/env bash
set -euo pipefail

if [[ $# != 1 || ( $1 != commando && $1 != choplifter ) ]]; then
    echo "Usage: $0 {commando|choplifter}" >&2
    exit 2
fi

game=$1
subtarget=${game}web
web_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
source_dir=$(cd "$web_dir/../../.." && pwd)
: "${EMSDK:?Activate the Emscripten SDK first}"
export EM_CACHE="${EM_CACHE:-$source_dir/build-web/emcache}"
mkdir -p "$EM_CACHE/sysroot/lib/pkgconfig"
cd "$source_dir"

embuilder build sdl3 sdl3_ttf
emmake make -j"${JOBS:-8}" asmjs SUBTARGET="$subtarget" \
    SOURCEFILTER="scripts/$subtarget.flt" BUILDDIR="build-web/$game" OPTIMIZE=2 \
    NOWERROR=1 NO_USE_MIDI=1 NO_USE_PORTAUDIO=1 NO_USE_PCAP=1
python3 "$web_dir/package.py" "$web_dir/$game.html" "$subtarget.js" "$subtarget.wasm" "$game-web.html"
