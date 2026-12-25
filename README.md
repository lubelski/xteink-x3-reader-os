# Xteink X3 reader OS

Our own reading software for the Xteink X3, a small e-reader with buttons and no touch
screen. It is an early working title and an early build: so far there is only a test
program that draws a page, a list and one chapter of a book from the memory card.

The plan is a small reader built around left and right: a Library, a drawer of menus inside
a book, and pixel fonts drawn exactly, with no gray edges.

## Build and flash

You need Python 3.11 and Git. The build downloads its own toolchain into the project.

```sh
./scripts/build.sh
./scripts/flash.sh /dev/cu.usbmodemXXXX
```

Flashing replaces what the X3 runs now. Copy its flash first with `esptool read-flash`. If
that stops partway with "Serial data stream stopped", add `--no-stub`.

The program writes one folder on the memory card, `.xteink-x3-reader-os`, for laid-out pages.

## Working in this repo

- `src/canvas.*` draws, with the screen upright at 528 x 792. `src/pixel_font.*` measures and
  finds glyphs. Neither knows about the device, so `./scripts/draw_screens.sh` draws the test
  screens on a computer, to `build/screens/`.
- `src/main.cpp` is everything that needs the device: start-up, buttons, the memory card and
  the book engine.
- `fonts/` holds each font as a grid of `#` and `.`. `tools/build_fonts.py` turns them into
  `src/generated/font_data.cpp` before each build. A font has one size, so a size is a font.
- `third_party/freeink-sdk/` is the SDK for the screen, buttons, battery, card and books.
  `VENDORED.md` there has the version and what was left out.
- `scripts/device.py` presses buttons, reads timings and takes screenshots over USB. Run it
  with `.venv/bin/python` from the main checkout. Give `--port` when more than one
  device is attached.
- A task of its own reads the buttons, so presses made during a screen refresh are kept.
- An update takes about 0.45 s: 0.38 s for the screen's own fast waveform, 0.06 s to send the
  picture, and 0.01 s to draw it. The slower half refresh, 0.72 s, is only for clearing ghosts.
- The X3 has about 320 KB of memory and no more to add. The screen takes 52 KB. Laying out a
  chapter needs two blocks of about 52 KB for as long as it takes.

Never commit flash backups, device identifiers, logs, or screenshots of real books.

## Credits

MIT. The fonts come from [PxOS](https://github.com/lubelski/pxos). The hardware and book
libraries are the [FreeInk SDK](https://github.com/Free-Ink/freeink-sdk), whose license and
notices are in `third_party/freeink-sdk/`. The start-up order follows
[CrossPoint](https://github.com/crosspoint-reader/crosspoint-reader), MIT.
