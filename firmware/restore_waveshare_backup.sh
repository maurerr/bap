#!/usr/bin/env bash
# Restore a complete Waveshare 3.49 V2 flash backup (including the original NVS and firmware).
# Usage: ./restore_waveshare_backup.sh [serial-port]
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
PORT="${1:-${PORT:-}}"
BACKUP="${BACKUP:-$HERE/build/waveshare-3.49-v2-full-16mb-backup.bin}"

if [[ -z "$PORT" ]]; then
  mapfile -t PORTS < <(for p in /dev/ttyACM* /dev/ttyUSB*; do [[ -e "$p" ]] && printf '%s\n' "$p"; done)
  if [[ "${#PORTS[@]}" -ne 1 ]]; then
    echo "Set PORT=/dev/tty... or pass a serial port; detected ${#PORTS[@]} candidates." >&2
    printf '  %s\n' "${PORTS[@]}" >&2
    exit 2
  fi
  PORT="${PORTS[0]}"
fi

[[ -s "$BACKUP" && -s "$BACKUP.sha256" ]] || {
  echo "Full backup and checksum not found: $BACKUP" >&2
  exit 2
}
[[ "$(stat -c '%s' "$BACKUP")" -eq $((0x1000000)) ]] || {
  echo "Backup must be exactly 16 MiB." >&2
  exit 2
}
sha256sum --check "$BACKUP.sha256"

echo "This will replace the entire 16 MiB flash, including NVS, Wi-Fi settings, bootloader,"
echo "partition table, firmware and assets with the contents of:"
echo "  $BACKUP"
read -r -p "Type RESTORE to continue: " CONFIRM
[[ "$CONFIRM" == "RESTORE" ]] || { echo "Cancelled."; exit 1; }

uv run -q --with esptool esptool --chip esp32s3 --port "$PORT" --baud 921600 \
  --before default-reset --after hard-reset write-flash \
  --flash-size 16MB \
  0x0 "$BACKUP"

echo "Full flash restore completed."
