#!/bin/sh
# Go through every screen on this computer with made-up books, check where each press leads,
# and save the screens to build/screens/. Fails at the first surprise.
set -eu
cd "$(dirname "$0")/.."
./scripts/build_mac.sh
rm -rf build/card build/screens
mkdir -p build/screens
python3 tools/make_sample_books.py build/card
go() { ./build/run_app build/card build/screens "$@"; }
# 0 is the first front button, 1 is go, 2 and 3 up and down, 4 and 5 the sides. b0 to b3 are
# the front buttons by place.

# The Library learns the books, opens one, and turns pages into the next chapter and back.
go '?reading none' wait '=library-first' 3 '?chosen 0' 1 '?screen reading' '?chapter 0 at 0' \
  '=reading' 5 5 5 5 '?chapter 1 at 0' '=picture-coming' wait '=picture' 4 '?chapter 0' 5 '?chapter 1 at 0'
# It wakes on the page it was left on, and the book is on top of the Library.
go '?screen reading' '?chapter 1 at 0' 5 '?chapter 1' sleep=asleep '?screen reading' 0 '?reading one' '=library' \
  1 '?chosen -3' '=library-now' 1 '?screen reading' '?chapter 1'
# The menu, Contents to an entry inside a chapter, and back up a level at a time.
go 1 '?screen menu' '=menu' 1 '?screen menu' '?chosen 0' 1 '?screen contents' '=contents' 3 3 '=contents-selected' 1 \
  '?screen reading' '?chapter 0' 1 3 1 0 '?screen menu' 0 '?screen reading' 0 '?screen library'
# The selection stops at the ends of the page, and going left of the first page clears it.
go 2 '?chosen -2' '=library-cog' 2 '?chosen -2' 3 '?chosen -3' 3 '?chosen 0' 2 '?chosen -3' 3 3 3 3 3 3 3 3 '?page 1' '?chosen 5' '=library-selected' \
  4 '?chosen -1' 3 5 '?page 2' '?chosen -1' 3 '?chosen 6' 2 '?chosen -3' 2 '?chosen -2' 4 '?page 1' '?chosen -1'
# Each font shows at once. Back puts the old one back, and the place holds.
go 1 1 1 3 3 1 '?screen text' 3 '=text' 1 '?screen picker' '=picker' 2 '?font Compact' 3 '?font Classic' \
  '=picker-classic' 3 '?font Thin' 0 '?font Compact' '?screen text' 1 3 1 '?font Classic' '=text-classic' 3 1 3 1 3 1 \
  0 0 '?screen reading' '=reading-classic' restart '?font Classic' 1 3 3 1 3 1 2 1 '?font Compact' 3 1 3 1 1 3 1 \
  0 0 '?screen reading' 0
# About a book, the settings, and the list. Going back keeps the page.
go 5 3 3 0 '?screen book' '=book-info' 0 '?screen library' '?page 2' 2 1 '?screen library menu' 3 3 '=library-menu' 3 1 \
  '?screen device' 3 '=device' 0 '?screen library menu' 3 3 1 0 '?screen library' '?page 1' 5 '?page 2' 3 3 \
  '=library-list' 4 '?page 1' 2 1 3 3 1 0 '?screen library'
# A book can have our lettering in place of its picture, on the shelf and asleep.
go 3 3 0 3 3 1 '=book-info-lettering' 0 '=library-lettering' 1 1 1 3 3 3 1 '?screen this book' 3 3 1 \
  '=this-book-lettering' sleep=asleep-lettering 1 3 3 3 1 3 3 1 0 0 0 '?screen library'
# By the button's place: back, go, up, down. Device can make it back, up, down, go. Reading
# keeps its own either way.
go b1 '?chosen -3' b3 '?chosen 0' b2 '?chosen -3' b2 b1 '?screen library menu' b3 b3 b3 b1 '?screen device' \
  b3 b3 b1 '=device-go-last' b1 '?chosen 0' b0 b0 '?screen library' b3 '?chosen -3' b2 '?chosen 0' b1 '?chosen -3' \
  b3 '?screen reading' b1 '?screen menu' b2 b3 '?screen contents' b0 b0 b0 '?screen library' \
  2 1 3 3 3 1 3 3 1 0 0 b1 '?chosen -3'
# Deleting asks twice, takes the file, and takes nothing else.
go '?18 books' 3 3 0 3 3 3 3 3 3 3 1 '=delete' '?screen book' 1 '?17 books' '?screen library' wait restart '?17 books'
# Power with another button saves the screen to the card, says where, and any button puts the
# message away. Numbers go on from the last one.
go '=shot-library' shot '?message' '=shot-saved' 0 '?screen library' 3 1 '=shot-reading' shot shot 0 '?screen reading'
python3 tools/check_screenshot.py build/card/screenshots/x3-0001.png build/screens/shot-library.pbm
python3 tools/check_screenshot.py build/card/screenshots/x3-0002.png build/screens/shot-reading.pbm
test -f build/card/screenshots/x3-0003.png
# Every book opens but the damaged one.
go try '?screen library' | tail -1 | grep -q '16 of 17 good'
# A file that is not a book says so, and any button puts the message away.
go 5 5 '?screen library' wait
test "$(ls build/card/*.epub | wc -l)" -eq 17
python3 tools/pbm_to_png.py build/screens/*.pbm
echo "The walk-through passed."
