#!/bin/sh
# Builds build/treadmill_buddy_pro.uf2 using the toolchain in ~/.pico-sdk
# (the same layout the Raspberry Pi Pico VS Code extension uses).
set -e
cd "$(dirname "$0")"
PICO_ROOT="${PICO_ROOT:-$HOME/.pico-sdk}"
export PICO_SDK_PATH="${PICO_SDK_PATH:-$PICO_ROOT/sdk/2.2.0}"
export PICO_TOOLCHAIN_PATH="${PICO_TOOLCHAIN_PATH:-$PICO_ROOT/toolchain/14_2_Rel1}"
export PATH="$PICO_TOOLCHAIN_PATH/bin:$PATH"

# Pimoroni's libraries, pinned to the commits this firmware was tested against
fetch() { # dir url commit
  if [ ! -d "$1" ]; then
    git init -q "$1"
    git -C "$1" fetch -q --depth 1 "$2" "$3"
    git -C "$1" checkout -q FETCH_HEAD
  fi
}
fetch external/pimoroni-pico https://github.com/pimoroni/pimoroni-pico.git 536ba404f6f576cd177ffbda295e01af839d9e7a
fetch external/presto https://github.com/pimoroni/presto.git b96a8cbe3ff0b22213141e3d3810e8217a288b89

cmake -S . -B build -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -Dpicotool_DIR="$PICO_ROOT/picotool/2.2.0/picotool" \
  -Dpioasm_DIR="$PICO_ROOT/tools/2.2.0/pioasm" \
  > build-cmake.log || { cat build-cmake.log; exit 1; }
cmake --build build
arm-none-eabi-size build/treadmill_buddy_pro.elf
