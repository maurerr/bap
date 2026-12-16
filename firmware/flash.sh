#!/usr/bin/env bash
# Flash XiaoZhi assistant firmware + custom assets to the Watcher (ESP32-S3 port).
# Does NOT touch 0x9000 (nvsfactory: device EUI/keys). Restore stock with ./restore_stock.sh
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

B="$HERE/../vendor/xiaozhi-esp32/build"
source "$HERE/scripts/find_port.sh"
ASSETS="${ASSETS:-$HERE/build/assets.bin}"
uv run -q --with esptool esptool --chip esp32s3 --port "$PORT" --baud 921600 \
  --before default-reset --after hard-reset write-flash \
  --flash-mode dio --flash-freq 80m --flash-size 32MB \
  0x0      "$B/bootloader/bootloader.bin" \
  0x8000   "$B/partition_table/partition-table.bin" \
  0x10d000 "$B/ota_data_initial.bin" \
  0x200000 "$B/bap.bin" \
  0xa00000 "$ASSETS"
