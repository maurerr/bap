#!/usr/bin/env bash
# Flash a Bap build to the Waveshare ESP32-S3 Touch LCD 3.49 V2.
# It verifies the 16 MiB partition table and a complete backup before writing.
# Usage: ./flash_waveshare.sh [serial-port]
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../vendor/xiaozhi-esp32"
BUILD="$SRC/build"
PORT="${1:-${PORT:-}}"
BACKUP="${BACKUP:-$HERE/build/waveshare-3.49-v2-full-16mb-backup.bin}"
APP="$BUILD/bap-waveshare-3.49-v2.bin"
ASSETS="$HERE/build/assets.bin"
BOOTLOADER="$BUILD/bootloader/bootloader.bin"
PARTITION="$BUILD/partition_table/partition-table.bin"
OTADATA="$BUILD/ota_data_initial.bin"

if [[ -z "$PORT" ]]; then
  mapfile -t PORTS < <(for p in /dev/ttyACM* /dev/ttyUSB*; do [[ -e "$p" ]] && printf '%s\n' "$p"; done)
  if [[ "${#PORTS[@]}" -ne 1 ]]; then
    echo "Set PORT=/dev/tty... or pass a serial port; detected ${#PORTS[@]} candidates." >&2
    printf '  %s\n' "${PORTS[@]}" >&2
    exit 2
  fi
  PORT="${PORTS[0]}"
fi

[[ -r "$BUILD/.bap-board-family" && "$(cat "$BUILD/.bap-board-family")" == "waveshare" ]] || {
  echo "No Waveshare build marker found. Run BOARD=waveshare-3.49-v2 ./build.sh first." >&2
  exit 2
}
for f in "$APP" "$ASSETS" "$BOOTLOADER" "$PARTITION" "$OTADATA"; do
  [[ -s "$f" ]] || { echo "Required build artifact missing or empty: $f" >&2; exit 2; }
done
[[ -s "$BACKUP" && -s "$BACKUP.sha256" ]] || {
  echo "A full 16 MiB backup and its SHA256 file are required. Run ./backup_waveshare.sh first." >&2
  exit 2
}
[[ "$(stat -c '%s' "$BACKUP")" -eq $((0x1000000)) ]] || {
  echo "Backup must be exactly 16 MiB." >&2
  exit 2
}
sha256sum --check "$BACKUP.sha256"

# Parse the generated partition table and fail closed unless it matches the V2 16 MiB layout.
python3 - "$PARTITION" "$APP" "$ASSETS" <<'PY'
import os
import struct
import sys

table_path, app_path, assets_path = sys.argv[1:4]
data = open(table_path, "rb").read()
parts = {}
for offset in range(0, len(data) - 31, 32):
    magic = struct.unpack_from("<H", data, offset)[0]
    if magic == 0xEBEB:
        break
    if magic != 0x50AA:
        continue
    ptype, subtype = data[offset + 2], data[offset + 3]
    address, size = struct.unpack_from("<II", data, offset + 4)
    label = data[offset + 12:offset + 28].split(b"\0", 1)[0].decode("ascii", "replace")
    parts[label] = (ptype, subtype, address, size)

ota0 = parts.get("ota_0")
assets = parts.get("assets")
if ota0 != (0x00, 0x10, 0x20000, 0x3F0000):
    raise SystemExit(f"Unexpected ota_0 partition: {ota0!r}; expected 0x20000 / 0x3f0000")
if assets != (0x01, 0x82, 0x800000, 0x800000):
    raise SystemExit(f"Unexpected assets partition: {assets!r}; expected 0x800000 / 0x800000")
if os.path.getsize(app_path) > ota0[3]:
    raise SystemExit(f"Application image exceeds ota_0 size ({os.path.getsize(app_path):#x} > {ota0[3]:#x})")
if os.path.getsize(assets_path) > assets[3]:
    raise SystemExit(f"Assets image exceeds assets partition ({os.path.getsize(assets_path):#x} > {assets[3]:#x})")
print(f"Verified ota_0 @ {ota0[2]:#x}, size {ota0[3]:#x}")
print(f"Verified assets @ {assets[2]:#x}, size {assets[3]:#x}")
PY

echo "About to flash the Waveshare V2 firmware to $PORT."
echo "This writes: bootloader, partition table, ota_data, ota_0 app and assets."
echo "It does NOT write the NVS partition at 0x9000."
read -r -p "Type FLASH to continue: " CONFIRM
[[ "$CONFIRM" == "FLASH" ]] || { echo "Cancelled."; exit 1; }

uv run -q --with esptool esptool --chip esp32s3 --port "$PORT" --baud 921600 \
  --before default-reset --after hard-reset write-flash \
  --flash-mode dio --flash-freq 80m --flash-size 16MB \
  0x0 "$BOOTLOADER" \
  0x8000 "$PARTITION" \
  0xd000 "$OTADATA" \
  0x20000 "$APP" \
  0x800000 "$ASSETS"

echo "Flash completed. NVS at 0x9000 was left untouched."
