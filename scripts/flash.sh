#!/bin/sh
# Build, then write the firmware to an X3: ./scripts/flash.sh /dev/cu.usbmodemXXXX
# It replaces what the X3 runs now. Keep a copy of the flash first.
set -eu
cd "$(dirname "$0")/.."
PORT=${1:?usage: ./scripts/flash.sh PORT}
./scripts/build.sh
MAIN=$(dirname "$(cd "$(git rev-parse --git-common-dir)" && pwd -P)")
CHIP=$("$MAIN/.pio-core/penv/bin/esptool" --port "$PORT" chip-id 2>&1) || { echo "$CHIP" >&2; exit 1; }
case "$CHIP" in
  *ESP32-C3*) ;;
  *) echo "The device at $PORT is not an ESP32-C3, so it is not an X3. Nothing was written." >&2; exit 1 ;;
esac
exec ./scripts/build.sh -t upload --upload-port "$PORT"
