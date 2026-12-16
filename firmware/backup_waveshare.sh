#!/usr/bin/env bash
# Read and checksum the complete 16 MiB flash before any firmware write.
# Usage: ./backup_waveshare.sh [serial-port] [output-file]
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
PORT="${1:-${PORT:-}}"
OUT="${2:-$HERE/build/waveshare-3.49-v2-full-16mb-backup.bin}"

if [[ -z "$PORT" ]]; then
  mapfile -t PORTS < <(for p in /dev/ttyACM* /dev/ttyUSB*; do [[ -e "$p" ]] && printf '%s\n' "$p"; done)
  if [[ "${#PORTS[@]}" -ne 1 ]]; then
    echo "Set PORT=/dev/tty... or pass a serial port; detected ${#PORTS[@]} candidates." >&2
    printf '  %s\n' "${PORTS[@]}" >&2
    exit 2
  fi
  PORT="${PORTS[0]}"
fi

mkdir -p "$(dirname "$OUT")"
OUT="$(cd "$(dirname "$OUT")" && pwd)/$(basename "$OUT")"
TMP="$OUT.partial"
if [[ -e "$OUT" || -e "$OUT.sha256" || -e "$TMP" ]]; then
  echo "Refusing to overwrite an existing backup: $OUT" >&2
  exit 2
fi

trap 'rm -f "$TMP" "$OUT" "$OUT.sha256"' ERR
uv run -q --with esptool esptool --chip esp32s3 --port "$PORT" --baud 921600 \
  --before default-reset --after hard-reset read-flash 0 0x1000000 "$TMP"

[[ "$(stat -c '%s' "$TMP")" -eq $((0x1000000)) ]] || {
  rm -f "$TMP"
  echo "Backup size is not 16 MiB; refusing to create a checksum." >&2
  exit 1
}
mv "$TMP" "$OUT"
sha256sum "$OUT" > "$OUT.sha256"
trap - ERR
echo "Full flash backup: $OUT"
echo "SHA256: $OUT.sha256"
