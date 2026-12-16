#!/usr/bin/env bash
# Flash only the application (fast). Use ./flash.sh for a full flash including assets.
# Also resets otadata so the device boots ota_0 even after earlier Wi-Fi (OTA) updates to ota_1.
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

source "$HERE/scripts/find_port.sh"
uv run -q --with esptool esptool --chip esp32s3 --port "$PORT" --baud 921600 write-flash \
  0x10d000 "$HERE/../vendor/xiaozhi-esp32/build/ota_data_initial.bin" \
  0x200000 "$HERE/../vendor/xiaozhi-esp32/build/bap.bin"
