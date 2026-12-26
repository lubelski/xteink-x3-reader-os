#!/bin/sh
# Build the app to run on this computer, as build/run_app. Needs no device or toolchain.
set -eu
cd "$(dirname "$0")/.."
python3 tools/build_fonts.py
sdk=third_party/freeink-sdk/libs
includes="-I$sdk/book/FreeInkBook/include -I$sdk/book/FreeInkBook/src -I$sdk/font/FreeInkFont/include"
for d in $(find $sdk/book/FreeInkBook/third_party -type d); do includes="$includes -I$d"; done
flags="-g -O1 -DFREEINK_BOOK_SMALL=1 -fsanitize=address,undefined"
mkdir -p build/mac build/screens
for f in $(find $sdk/book/FreeInkBook/src $sdk/font/FreeInkFont/src -name '*.c' -o -name '*.cpp'); do
  o="build/mac/$(basename "$f").o"
  [ "$o" -nt "$f" ] && continue
  case "$f" in
    *.c) cc -w $flags $includes -c "$f" -o "$o" ;;
    *) c++ -w -std=c++20 $flags $includes -c "$f" -o "$o" ;;
  esac
done
c++ -std=c++20 -Wall -Wextra $flags $includes -o build/run_app test/run_app.cpp \
  src/app.cpp src/ui.cpp src/reader.cpp src/library.cpp src/pictures.cpp src/card.cpp src/memory.cpp src/screenshot.cpp \
  src/canvas.cpp src/pixel_font.cpp src/generated/font_data.cpp build/mac/*.o
