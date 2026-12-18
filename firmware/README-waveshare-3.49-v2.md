# Bap on Waveshare ESP32-S3 Touch LCD 3.49 V2

This target reuses XiaoZhi's upstream Waveshare ESP32-S3 Touch LCD 3.49 V2 board support and Bap's direct Gemini Live protocol. It is separate from the existing SenseCAP Watcher target.

## Hardware profile

- Board: Waveshare ESP32-S3 Touch LCD 3.49 V2 (portrait, 172 × 640).
- Display/touch: AXS15231B QSPI; the touch controller reports a 640 × 172 raw axis pair which is rotated to LVGL coordinates.
- Audio: ES8311 output + ES7210 input, using the XiaoZhi V2 board driver.
- Gemini audio: 24 kHz board I2S; Bap's Gemini Live protocol does its own PCM conversion.
- Device AEC is disabled for this half-duplex Bap path.
- LVGL task stack is increased to 12 KiB on this board and the timer period is 5 ms for the animated face.
- Portrait UI: native Bap face above six wrapped subtitle lines, with compact status, menu and keyboard layouts.

## Build

Run from the firmware directory:

```bash
export GEMINI_API_KEY='YOUR_REAL_API_KEY'
# If your Google API key is on a free plan without gemini-3.8-live, override the Live model:
# export GEMINI_MODEL='gemini-2.5-flash-native-audio-latest'

BOARD=waveshare-3.49-v2 MODE=gemini bash build.sh
BOARD=waveshare-3.49-v2 bash build_assets.sh
```

The build uses the pinned XiaoZhi checkout and its own config.json for this board. Upstream sdkconfig.defaults selects the 16 MiB partitions/v2/16m.csv layout. The board-specific build sets CONFIG_ESPTOOLPY_FLASHMODE_DIO=y, CONFIG_USE_DEVICE_AEC=n, CONFIG_USE_MULTILINE_CHAT_MESSAGE=y and Romanian as Bap's first-run assistant language.

The application image is written to:

../vendor/xiaozhi-esp32/build/bap-waveshare-3.49-v2.bin

The filesystem/assets image is written to:

build/assets.bin

The Romanian font generator is pinned to the Nunito source and the XiaoZhi CBIN converter. It generates a mutable 24 px LVGL font (non-`const`, so `InstallFontFallback()` can attach the CJK fallback at boot) and a 30 px CBIN asset font with U+0218–U+021B (ȘșȚț) under gitignored `build/ro-fonts/`, leaving tracked Watcher fonts untouched. The script uses Docker and downloads the pinned font source/converter on first run.

The Gemini API key is compiled into the application image. Do not publish or share the generated .bin file.

## Backup before flashing

Read the entire 16 MiB flash and produce a SHA256 file:

```bash
bash backup_waveshare.sh
```

The default backup is build/waveshare-3.49-v2-full-16mb-backup.bin with a sibling .sha256 file. A custom serial port and output path may be supplied:

```bash
bash backup_waveshare.sh /dev/ttyACM0 /path/to/waveshare-full-backup.bin
```

Keep this backup off the device. It contains the existing contents of flash, including Wi-Fi/NVS data.

## Flash

After both build commands and a verified full backup:

```bash
bash flash_waveshare.sh /dev/ttyACM0
```

The flasher validates the generated partition table before writing and refuses to proceed unless it finds:

| Partition | Offset | Size |
|---|---:|---:|
| ota_0 | 0x20000 | 0x3F0000 |
| assets | 0x800000 | 0x800000 |

It writes the built bootloader, partition table, initial OTA selector, app and assets. It does not write NVS at 0x9000. The script requires typing FLASH and will abort if the build outputs exceed their partition sizes.

To restore the saved original flash image (including NVS, Wi-Fi settings, bootloader, firmware and assets):

```bash
bash restore_waveshare_backup.sh /dev/ttyACM0
```

This is deliberately different from a normal firmware flash: it overwrites the full 16 MiB flash with the backup and requires typing `RESTORE`.

The existing Watcher flash.sh, flash_app.sh, flash_assets.sh, ota.sh and restore_stock.sh are blocked when the last build marker indicates Waveshare. Do not use the Watcher 32 MiB flash offsets for this board.

## First boot and network safety

Bap's local settings page uses plain HTTP. It has optional HTTP Basic authentication and starts without a password until one is set. Set a web password immediately after first boot (the UI requires at least four characters), keep the device on an isolated IoT VLAN, and do not expose the settings/API server to the public Internet.

Romanian is the initial Bap language on a clean configuration, with București as the initial weather/location default. All 11 embedded apps are translated into Romanian, and the live data/media sources use Romanian counterparts: Digi24 RSS news, BNR official exchange rates and gold price (`curs.bnr.ro`), Bucharest Stock Exchange (`BVB` BET / BET-TR / BET-NG), Loteria Română (Loto 6/49, Joker, 5/40, Noroc), SuperLiga României football (plus major European leagues), Romanian online radio stations (Radio România Actualități, Radio România Cultural, Europa FM, Digi FM, Pro FM, Kiss FM, Magic FM, Rock FM, Radio Guerrilla, Itsy Bitsy FM), the **Romanian Orthodox calendar** (`ro.orthodox_calendar` and `ro.orthodox_feast` replacing the Vietnamese lunar calendar: offline Meeus Easter, movable and fixed red-cross feasts, official BOR fasting/Harți rules, live Doxologia Sinaxar enrichment, and Orthodox feast/fasting status on the resting screen), and **free-tier on-device web search** (`web.search` supporting Exa.ai by default, plus Tavily and Brave Search API keys in **System -> Web Search** with automatic keyless Wikipedia + Google News RSS fallback — no paid Google Gemini API key required). Change the city and coordinates in the settings page to match the actual device location. Existing values in NVS take precedence; change the language or location there if they were previously set to something else.

Touch gestures follow Bap's current behaviour: one tap interrupts a speaking response, two taps end the session; a hold opens the menu while idle. A short press (< 1 s) of the BOOT button exits the menu/keyboard straight back to the home screen, and toggles conversation when on the home screen.

## Validation status

CI and local Docker builds validate syntax, host unit tests (including AXS15231B touch tracking and portrait 172 × 640 keyboard layout), idempotent XiaoZhi patching, mutable Romanian font generation (`font_chat_24` in `.data`), and full ESP-IDF firmware + assets compilation. On-device hardware validation (touch orientation/gestures, mic/speaker audio, face animation, battery reading, and alarm wake-up) still needs to be confirmed on the physical board before treating this port as production-ready.
