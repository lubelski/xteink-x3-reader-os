# Vendored FreeInk SDK

From https://github.com/Free-Ink/freeink-sdk at `4aee76c9d865acfadceb27cd3d44c725b46d9f57`
(2026-12-24), MIT, see `LICENSE` and `NOTICE`. Files are unmodified.

Copied: `BoardConfig`, `XteinkDetect`, `InputManager`, `BatteryMonitor`, `PowerManager`,
`SDCardManager`, `FreeInkDisplay`, `FreeInkBook`, `FreeInkFont`.

Left out: every other library, the tests and tools, and FreeInkFont's FreeType engine
(`FtFont`, `src/freetype` and `third_party/freetype`). This project draws its own bitmap fonts.
