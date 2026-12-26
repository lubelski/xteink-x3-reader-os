# Xteink X3 reader OS

Our own reading software for the Xteink X3, a small e-reader with buttons and no touch
screen. An early working title and an early version, 0.1: it reads EPUBs from the memory card.

## Using it

Copy EPUB files onto the memory card, in any folder up to three deep. It shows up to 160.
With the X3 on a computer's cable, `.venv/bin/python scripts/device.py --put book.epub` copies
one without taking the card out.

- **The front buttons** do what the marks above them say: back or more, go, up, and down. An
  arrow goes up a level, three dots are about the selected book, and a chevron goes in, or on
  to the next choice. Nothing is selected at first, and then go selects something. The
  selection stops at the ends of the page. Go button, in Device behind the cog, can put go
  last instead: back, up, down, go.
- **The side buttons** turn pages, of a book or of a list. A dotted line down a side of a list
  means there is another page that way. Left of the first page clears the selection.
- **The cog** at the top of the Library has the order, covers or a list, and sleep.
- **While reading,** there are no marks. The side buttons and the right front pair turn pages,
  the first button goes to the Library, and the second opens the book's menu: Contents, Text
  and Book info.
- **Book info** can show our own lettering in place of a cover that does not draw well.
- **The power button** sleeps and wakes. Asleep, it shows the cover. It also sleeps by itself,
  after 10 minutes unless you change it, but never while it is on a computer's cable. It
  sleeps when you let it go.
- **A screenshot:** hold the power button and press any other button. The screen goes to the
  card as a PNG, in `screenshots/`, numbered `x3-0001.png` on, and a note says which.

There is no Wi-Fi, search, bookmarks or dictionary yet.

## Build and flash

You need Python 3.11 and Git. The build downloads its own toolchain into the project.

```sh
./scripts/build.sh
./scripts/flash.sh /dev/cu.usbmodemXXXX
```

Flashing replaces what the X3 runs now. Copy its flash first with `esptool read-flash`. If
that stops partway with "Serial data stream stopped", add `--no-stub`.

It keeps its own folder on the memory card, `.xteink-x3-reader-os`: settings, places, covers
and laid-out pages. Deleting the folder loses only those.

## Working in this repo

- `./scripts/walk_through.sh` runs the whole app on a computer with made-up books, checks where
  presses lead, and saves every screen to `build/screens/`. Run it after any change. It builds
  with the address sanitizer, which has found mistakes that would be random crashes on the X3.
  `build/run_app build/card build/screens 3 1 '?'` tries presses of your own.
- `src/app.*` is which screen is showing and what each button does. `src/ui.*` draws the parts
  every screen is made of, on `src/canvas.*`, with the screen upright at 528 x 792.
- `src/reader.*` is an open book. `src/library.*` is the list of them. `src/pictures.*` turns
  covers and pictures into dots. `src/card.*` is the memory card, or a folder on a computer.
- `src/main.cpp` is everything that needs the device: start-up, screen, buttons, sleep, USB.
  It turns power held with another button into a screenshot, which `src/screenshot.*` writes
  as an uncompressed PNG a row at a time. `tools/check_screenshot.py` checks one, dot by dot.
- `fonts/` holds each font as a grid of `#` and `.`. `tools/build_fonts.py` turns them into
  `src/generated/font_data.cpp` before each build. A font has one size, so a size is a font.
- `third_party/freeink-sdk/` is the SDK for the screen, buttons, battery, card and books.
  `VENDORED.md` there has the version and what was left out.
- `scripts/device.py` presses buttons, reads timings and takes screenshots over USB. Run it
  with `.venv/bin/python` from the main checkout. Give `--port` when more than one device is
  attached. `try` opens every book on the card, lays out some of it and draws its pictures,
  without changing anyone's place. `sleep 8` sleeps and wakes by itself after 8 seconds.
- A task of its own reads the buttons, so presses made during a screen refresh are kept.
- An update takes about 0.45 s: 0.38 s for the screen's own fast waveform, 0.06 s to send the
  picture, and 0.01 s to draw it. The slower half refresh, 0.72 s, is only for clearing ghosts.
- Memory is the tight part. About 180 KB is free at start-up, and laying out a chapter needs
  108 KB in two blocks. So `src/memory.*` sets 110 KB aside at the start for the large, short
  jobs. Before that, the Library's small strings split the heap and every book failed. The
  Library and an open book are never in memory together.
- The log never waits for USB. The Arduino core's default is to wait for room, up to 20 tries a
  line, and a computer whose cable is in but has no program reading never makes room.
- Covers have their contrast stretched and their edges sharpened, and use Atkinson's dots. The
  book engine reads a progressive JPEG at an eighth of its size, so asleep those look soft.
  The finished sleep screen is kept on the card, because a large PNG takes about 15 s to draw.
- The book engine keeps a reference to its `LayoutParams`, so they have to outlive the layout.

Never commit flash backups, device identifiers, logs, or screenshots of real books.

## Credits

MIT. The fonts come from [PxOS](https://github.com/lubelski/pxos). The hardware and book
libraries are the [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk), whose license and
notices are in `third_party/freeink-sdk/`. The start-up order follows
[CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader), MIT.
