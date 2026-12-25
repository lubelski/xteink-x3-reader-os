# Vendored FreeInk SDK

From https://github.com/Free-Ink/freeink-sdk at `4aee76c9d865acfadceb27cd3d44c725b46d9f57`
(2026-12-24), MIT, see `LICENSE` and `NOTICE`.

Changed here, each marked "Local change" in FreeInkBook. All belong upstream.

- `src/layout/ChapterLayout.cpp`: a page finished by a picture that did not fit could put the
  page cache's index in memory that was then released, and the chapter's pages were unreadable.
- `src/render/ImageRenderer.cpp`: the probe's memory is released before the picture is decoded.
- `src/render/ImageRenderer.cpp` and `third_party/pngle/pngle.c`: the PNG decoder's 44 KB comes
  from the arena and not the heap, which has no block that large while a book is open.
- The same two files: fewer divisions, which made a 1200 x 1800 PNG take 30 s on the X3.

Copied: `BoardConfig`, `XteinkDetect`, `InputManager`, `BatteryMonitor`, `PowerManager`,
`SDCardManager`, `FreeInkDisplay`, `FreeInkBook`, `FreeInkFont`.

Left out: every other library, the tests and tools, and FreeInkFont's FreeType engine
(`FtFont`, `src/freetype` and `third_party/freetype`). This project draws its own bitmap fonts.
