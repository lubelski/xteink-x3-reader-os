#!/bin/sh
# Build the firmware with a toolchain kept inside the project. Never touches a device.
# A git worktree shares the main checkout's .venv/ and .pio-core/.
set -eu
cd "$(dirname "$0")/.."
MAIN=$(dirname "$(cd "$(git rev-parse --git-common-dir)" && pwd -P)")
if [ ! -x "$MAIN/.venv/bin/pio" ]; then
  "${PYTHON:-python3.11}" -m venv "$MAIN/.venv"
  "$MAIN/.venv/bin/pip" install --disable-pip-version-check -r requirements.txt
fi
mkdir -p "$MAIN/.pio-core"
export PLATFORMIO_CORE_DIR="$MAIN/.pio-core"
exec "$MAIN/.venv/bin/pio" run "$@"
