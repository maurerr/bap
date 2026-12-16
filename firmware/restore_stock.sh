#!/usr/bin/env bash
# Restore the original SenseCraft firmware from the full 32MB backup taken on 2026-11-16.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
BAP_BUILD_DIR="$HERE/../vendor/xiaozhi-esp32/build"
TARGET_MARKER="$BAP_BUILD_DIR/.bap-board-family"
IS_WAVESHARE=0
case "${BOARD:-}" in
  waveshare|waveshare-3.49-v2|esp32-s3-touch-lcd-3.49-v2) IS_WAVESHARE=1 ;;
esac
if [[ -r "$TARGET_MARKER" && "$(cat "$TARGET_MARKER")" == "waveshare" ]]; then
  IS_WAVESHARE=1
fi
if [[ "$IS_WAVESHARE" == "1" ]]; then
  echo "error: this script uses the SenseCAP Watcher 32 MB flash layout; it is blocked for Waveshare." >&2
  echo "       Use the separate Waveshare 16 MB backup and deployment procedure." >&2
  exit 2
fi

IMG="$HERE/../backup/watcher-w1a-esp32s3-full-32MB.bin"
source "$HERE/scripts/find_port.sh"
( cd "$(dirname "$IMG")" && sha256sum -c --ignore-missing "$(basename "$IMG").sha256" )
uv run -q --with esptool esptool --chip esp32s3 --port "$PORT" --baud 921600 write-flash 0x0 "$IMG"
