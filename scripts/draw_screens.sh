#!/bin/sh
# Draw the test screens on this computer, to build/screens/. Needs no device or toolchain.
set -eu
cd "$(dirname "$0")/.."
python3 tools/build_fonts.py
mkdir -p build/screens
c++ -std=c++20 -Wall -Wextra -O1 -o build/draw_screens \
  test/draw_screens.cpp src/test_screens.cpp src/canvas.cpp src/pixel_font.cpp src/generated/font_data.cpp
./build/draw_screens build/screens
python3 tools/pbm_to_png.py build/screens/*.pbm
