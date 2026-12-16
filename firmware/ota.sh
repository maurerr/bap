#!/usr/bin/env bash
# Update the Watcher over Wi-Fi (no cable). Usage: ./ota.sh [host]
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

HOST="${1:?usage: ota.sh <device IP or bap-xxxx.local>}"
curl -sS -m 180 -X POST -H 'X-Bap: 1' -H 'Content-Type: application/octet-stream' \
  --data-binary @"$HERE/../vendor/xiaozhi-esp32/build/bap.bin" "http://$HOST/api/ota"; echo
