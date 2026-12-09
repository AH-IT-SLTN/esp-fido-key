#!/usr/bin/env bash
# Build the firmware: ./build.sh  ->  build/touch_typer.uf2
# Needs: cmake, python3, arm-none-eabi-gcc, and the Pico SDK (>= 2.1).
# If PICO_SDK_PATH is not set, the SDK is downloaded automatically.
set -euo pipefail
cd "$(dirname "$0")"

if [[ ! -f config/macros.json ]]; then
    echo ">> config/macros.json not found - creating it from the example."
    cp config/macros.example.json config/macros.json
fi
python3 tools/gen_config.py --check config/macros.json

if [[ -z "${PICO_SDK_PATH:-}" ]]; then
    export PICO_SDK_FETCH_FROM_GIT=on
    export PICO_SDK_FETCH_FROM_GIT_TAG=2.1.1
fi

GEN=()
command -v ninja >/dev/null && GEN=(-G Ninja)
cmake -S . -B build "${GEN[@]}" -DCMAKE_BUILD_TYPE=Release "$@"
cmake --build build -j

echo
echo ">> Firmware: build/touch_typer.uf2"
echo ">> Flash: hold BOOT, plug in USB, copy the .uf2 onto the RP2350 drive."
