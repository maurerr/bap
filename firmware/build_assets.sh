#!/usr/bin/env bash
# Build a custom assets.bin: Bap Nunito font, optional face GIFs and wake-word model.
# Requires a firmware build first (./build.sh) for sdkconfig and esp-sr models.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
SRC="$HERE/../vendor/xiaozhi-esp32"
STAGE="$HERE/build/assets-stage"
BOARD="${BOARD:-sensecap-watcher}"

case "$BOARD" in
  waveshare|waveshare-3.49-v2|esp32-s3-touch-lcd-3.49-v2)
    ASSETS_MAX_SIZE="${ASSETS_MAX_SIZE:-0x800000}"
    bash "$HERE/scripts/generate_ro_fonts.sh"
    BODY_FONT="$HERE/build/ro-fonts/font_nunito_ro_30_4.bin"
    ;;
  sensecap-watcher)
    ASSETS_MAX_SIZE="${ASSETS_MAX_SIZE:-0x1000000}"
    BODY_FONT="$HERE/assets/fonts/font_nunito_vi_30_4.bin"
    ;;
  *)
    echo "error: unsupported BOARD=$BOARD" >&2
    exit 2
    ;;
esac

rm -rf "$STAGE"; mkdir -p "$STAGE/cbin" "$STAGE/gif" "$HERE/build"
cp "$BODY_FONT" "$STAGE/cbin/font_noto_sans_common_30_4.bin"
cp "$SRC/managed_components/78__xiaozhi-fonts/manifest.json" "$STAGE/manifest.json"
# Faces are drawn natively on the device; the assets only carry two small avatars per character
# for the web UI (every emoji-collection entry costs internal RAM at boot).
# Korean/Chinese fallback font for subtitles, loaded by assistant_fonts.cc
mkdir -p "$STAGE/extra"
cp "$HERE/assets/fonts/font_cjk_24_4.bin" "$STAGE/extra/"
mkdir -p "$STAGE/gif/faces"
# Face GIFs are optional; the ESP32 face renderer is native LVGL code.
shopt -s nullglob
for f in "$HERE"/assets/faces/*_happy.gif "$HERE"/assets/faces/*_relaxed.gif; do
  cp "$f" "$STAGE/gif/faces/"
done
shopt -u nullglob
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$SRC":/project -v "$HERE":/fw -w /project \
  espressif/idf:release-v6.1 python scripts/build_default_assets.py \
    --sdkconfig /project/sdkconfig \
    --builtin_text_font font_noto_sans_basic_30_4 \
    --emoji_collection faces \
    --extra_files /fw/build/assets-stage/extra \
    --noto_fonts_path /fw/build/assets-stage \
    --esp_sr_model_path /project/managed_components/espressif__esp-sr/model \
    --max_size "$ASSETS_MAX_SIZE" \
    --output /fw/build/assets.bin
ls -la "$HERE/build/assets.bin"
