#!/usr/bin/env bash
# Regenerate both Bap Nunito fonts with Romanian comma-below glyphs U+0218..U+021B.
# Outputs stay under gitignored firmware/build/ro-fonts/ so Watcher's tracked fonts stay clean.
# Pinned Google Fonts source + pinned CBIN converter make the output reproducible.
set -euo pipefail

HERE="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$HERE/build/ro-fonts"
FONT_COMMIT="8c6a9bb9732545b9ed53f29ec5e1ab0ff53c4e6f"
CBIN_COMMIT="c420999fe79adb0bc2a480c4a64fd33fc6e34519"
mkdir -p "$OUT"

MARKER="$OUT/.generated-version"
VERSION="nunito-$FONT_COMMIT-cbin-$CBIN_COMMIT-ro-comma-below-v2-mutable"
if [[ "${FORCE_RO_FONT_REBUILD:-0}" != "1" &&
      -f "$MARKER" &&
      "$(cat "$MARKER")" == "$VERSION" &&
      -s "$OUT/font_chat_24.c" &&
      -s "$OUT/font_nunito_ro_30_4.bin" ]]; then
  echo "Romanian Nunito fonts are already generated."
  exit 0
fi

FONT_URL="https://raw.githubusercontent.com/googlefonts/nunito/$FONT_COMMIT/fonts/variable/Nunito%5Bwght%5D.ttf"
FONT_VAR="$OUT/Nunito-variable.ttf"
curl -fL --retry 3 "$FONT_URL" -o "$FONT_VAR"

# Instantiate the same rounded Nunito family for the assistant's 24 px semi-bold
# labels and 30 px regular body font. Nunito's Latin-ext outlines include U+0218..U+021B.
cat > "$OUT/instantiate_nunito.py" <<'PY'
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont

source = TTFont("/work/Nunito-variable.ttf")
cmap = set().union(*(table.cmap.keys() for table in source["cmap"].tables))
required = {0x0218, 0x0219, 0x021A, 0x021B}
missing = required - cmap
if missing:
    raise SystemExit("Pinned Nunito font lacks required Romanian glyphs: " +
                     ", ".join(f"U+{code:04X}" for code in sorted(missing)))
source.close()

for weight, name in ((400, "Nunito-Regular.ttf"), (650, "Nunito-SemiBold650.ttf")):
    font = TTFont("/work/Nunito-variable.ttf")
    instantiateVariableFont(font, {"wght": weight}, inplace=True)
    font.save("/work/" + name)
    font.close()
PY

docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -v "$OUT":/work -w /work python:3.12-slim \
  sh -ec 'pip -q install --no-cache-dir --target /tmp/pydeps fonttools && PYTHONPATH=/tmp/pydeps python /work/instantiate_nunito.py'

RANGE="0x20-0x7E,0xA0-0xFF,0x100-0x17F,0x1A0-0x1B0,0x0218-0x021B,0x300-0x303,0x309,0x323,0x1EA0-0x1EF9,0x2010-0x2027,0x2030-0x203A,0x20AB,0x20AC,0x2122"

# Use the exact upstream CBIN converter revision used by 78/xiaozhi-fonts.
docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -e npm_config_cache=/tmp/.npm \
  -v "$OUT":/work -w /work node:22-bookworm bash -ec "
  rm -rf /tmp/cbin-converter
  git clone --quiet https://github.com/78/lv_font_conv.git /tmp/cbin-converter
  git -C /tmp/cbin-converter checkout --quiet '$CBIN_COMMIT'
  cd /tmp/cbin-converter
  npm ci --omit=dev --ignore-scripts
  cd /work
  node /tmp/cbin-converter/lv_font_conv.js \\
    --no-compress --no-prefilter --force-fast-kern-format \\
    --font Nunito-Regular.ttf --format cbin --bpp 4 --size 30 \\
    -r '$RANGE' -o /work/font_nunito_ro_30_4.bin
  npx --yes lv_font_conv@1.5.3 \\
    --no-compress --no-prefilter --force-fast-kern-format \\
    --font Nunito-SemiBold650.ttf --format lvgl --bpp 4 --size 24 \\
    -r '$RANGE' --lv-include lvgl.h --lv-font-name font_chat_24 \\
    -o /work/font_chat_24.c
"

# assistant_fonts.cc mutates font_chat_24.fallback at boot; keeping it `const` puts it in
# read-only flash (.rodata) and crashes immediately with StoreProhibited at startup.
python3 - "$OUT/font_chat_24.c" <<'PY'
from pathlib import Path
import re
import sys

path = Path(sys.argv[1])
text = path.read_text(encoding="utf-8")
pattern = re.compile(
    r"#if LVGL_VERSION_MAJOR >= 8\s*\nconst lv_font_t font_chat_24 = \{\s*\n#else\s*\nlv_font_t font_chat_24 = \{\s*\n#endif",
    re.MULTILINE,
)
replacement = (
    "/* Not const: assistant_fonts.cc sets .fallback to the Korean/Chinese font at boot. */\n"
    "lv_font_t font_chat_24 = {"
)
updated, count = pattern.subn(replacement, text)
if count != 1:
    # Fallback for lv_font_conv variants emitting a bare `const lv_font_t font_chat_24 = {`.
    updated, count = re.subn(
        r"^const lv_font_t font_chat_24 = \{",
        replacement,
        text,
        flags=re.MULTILINE,
    )
if count != 1 or "const lv_font_t font_chat_24" in updated or "\nlv_font_t font_chat_24 = {" not in updated:
    raise SystemExit(f"{path}: failed to make font_chat_24 non-const (matches={count})")
path.write_text(updated, encoding="utf-8")
PY

printf '%s\n' "$VERSION" > "$MARKER"
echo "Generated $OUT/font_chat_24.c (mutable) and $OUT/font_nunito_ro_30_4.bin with Romanian ȘșȚț."
