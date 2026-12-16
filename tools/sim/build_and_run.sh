#!/bin/sh
# Builds the desktop simulator with the host compiler and renders every screen
# to build-sim/shots/*.png.  Usage: sh tools/sim/build_and_run.sh
set -e
cd "$(dirname "$0")/../.."
mkdir -p build-sim/shots
g++ -std=c++17 -O2 -Wall -Wno-unused-function -Wno-format-truncation \
  -Isrc -Itools/sim \
  tools/sim/sim_main.cpp tools/sim/hal_sim.cpp \
  src/app/*.cpp src/gfx/*.cpp src/ui/*.cpp \
  -o build-sim/sim
./build-sim/sim build-sim/shots
python tools/sim/to_png.py build-sim/shots
