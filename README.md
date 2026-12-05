# T-Boot – a mini OS for the LilyGO T-Deck

Launcher with an LVGL UI, 2 firmware slots, an online catalog, installation from SD card and data areas per slot.
Built after `spec.odt`. Works on the T-Deck and T-Deck Plus.

<img src="https://raw.githubusercontent.com/wiki/steitec/t-boot/images/dashboard.png" alt="Dashboard" width="320">

**Install from the browser: [Web flasher](https://steitec.github.io/t-boot/)** · **Documentation with screenshots: [Wiki](https://github.com/steitec/t-boot/wiki)** · **[Changelog](CHANGELOG.md)**

## Install without building

Download the images from the [latest release](https://github.com/steitec/t-boot/releases/latest):

```bash
esptool.py --chip esp32s3 write_flash 0x0 t-boot-<version>-full.bin        # first install (erases WiFi/settings)
esptool.py --chip esp32s3 write_flash 0x20000 t-boot-<version>-update.bin  # update, keeps everything
```

## Build & flash

```bash
pio run                 # build
pio run -t upload       # flash bootloader + partition table + blank otadata + launcher
pio device monitor
```

Needs PlatformIO (espressif32 6.9.0, Arduino core 2.0.17). Libraries: LVGL 9.2, TFT_eSPI, ArduinoJson 7.

`scripts/tboot_flash.py` adapts the upload to the partition table:
- The launcher is flashed to `0x20000` (factory).
- Instead of the Arduino bootloader, the T-Boot bootloader (`bootloader/prebuilt/`) is written to `0x0`.
- Instead of `boot_app0.bin` (which would land at `0xE000` in the middle of `nvs` and select `ota_0` as boot slot),
  a blank otadata is written to `0xF000` so that the bootloader starts the launcher.

## Versioning

[Semantic versioning](https://semver.org/) with git tags `vMAJOR.MINOR.PATCH`; changes are listed in
`CHANGELOG.md`. `scripts/tboot_version.py` takes the version from `git describe` at build time: a tagged commit
builds as `0.1.0`, later commits as `0.1.0-3-gabc1234` (plus `-dirty` with uncommitted changes). T-Boot shows it on
the boot screen and under Settings → About.

Making a release:

```bash
# update CHANGELOG.md, commit, then
git tag -a v0.2.0 -m "T-Boot 0.2.0"
git push origin v0.2.0 && git push nas v0.2.0
```

Release images: `scripts/make_release.sh v0.2.0` builds the tag in a temporary worktree and writes
`t-boot-v0.2.0-full.bin`, `t-boot-v0.2.0-update.bin` and `SHA256SUMS` to `release-v0.2.0/`; then
`gh release create v0.2.0 release-v0.2.0/* --title "T-Boot 0.2.0" --notes-file …`.
Then `scripts/publish_web_flasher.sh v0.2.0` updates the [web flasher](https://steitec.github.io/t-boot/) (`gh-pages` branch, page in `web/`).

## Partitions (16 MB)

| Partition | Offset | Size | Contents |
|---|---|---|---|
| nvs | 0x9000 | 24 KB | system NVS (WiFi, settings, slot metadata) |
| otadata | 0xF000 | 8 KB | boot pointer |
| factory | 0x20000 | 1.5 MB | T-Boot (currently ~87 % used) |
| ota_0/1 | 0x1A0000 / 0x6A0000 | 5 MB each | firmware slots 1–2 |
| spiffs | 0xBA0000 | 1 MB | LittleFS of the running firmware (e.g. Meshtastic), see below |
| storage | 0xCA0000 | ~3.4 MB | LittleFS: `/system`, `/slot0..1`, `/shared` |

On 2026-12-04 the partition table changed from 3 slots of 3.5 MB to 2 slots of 5 MB. Coming from the old table:
`pio run -t upload` writes the new one; installed slots and `storage` are gone afterwards (T-Boot formats `storage`
on its first start).

The subtype of `storage` is `spiffs` (as the Arduino LittleFS driver expects); its label is `storage`.

## Project layout

```
src/app/        App (flow), BootManager (slots + boot pointer), Settings
src/ui/         UIManager, Theme (colours), DebugConsole, components/ (status bar, dialogs), screens/
src/net/        WiFiManager, CatalogClient (JSON catalog + cache)
src/storage/    LittleFSManager, SlotStorage (isolation), SpiffsVault (spiffs backups)
src/installer/  FirmwareInstaller (SD/HTTP(S) -> esp_ota_* into a slot)
src/hardware/   Display (ST7789 + LVGL), Input (GT911 touch, keyboard, trackball), Power
lib/TBootApi/   header for firmwares that cooperate with T-Boot
lib/SpiffsVaultPlan/  decision logic of the spiffs backups (host tests: pio test -e native)
bootloader/     own bootloader (ESP-IDF 4.4.7) + ready image in prebuilt/
examples/slot-test/  small test firmware for the slots (uses TBootApi)
include/        config.h (pins, URLs, tunables), lv_conf.h
scripts/        flash adjustments, catalog_add.py, screenshot.py
```

## Usage

- **Dashboard:** 2 slot tiles. Tap/trackball click starts, long press opens the menu (Start, Update, Delete, Info).
  At the bottom: Catalog, SD, Slots, Settings.
- **Catalog:** search + category filter, detail page with changelog and "Slot 1/2".
- **SD:** pick a `.bin` file → pick a slot → install.
- **Slots:** usage (flash + data folder), start/replace/delete/clear data.
- **Settings:** WiFi (scan + password via the keyboard), auto-boot + delay, dark/light, format storage.
- Trackball up/left = previous, down/right = next element, click = Enter.

The installer accepts plain app images and merged images (bootloader + partition table + app at `0x10000`); for the
latter only the app is written. If the catalog has a `sha256`, the file is checked against it and discarded on
mismatch. TLS certificates are **not** verified, so integrity relies on the `sha256`.

Slots installed outside the catalog (SD card, esptool) still show name and version from the catalog when their image
matches an entry by sha256. T-Boot checks this at startup, after every catalog download and after an install; images
without a match are checked only once per image (until the next catalog download).

Catalog format: `docs/catalog.example.json`. The URL is in `include/config.h` (`CATALOG_URL`).

### Online catalog

The catalog lives in the public repository https://github.com/steitec/t-boot-catalog: `catalog.json` on `main`, the
images as release assets, one release per firmware version. Adding a new version (local clone in
`~/t-boot-catalog`, `gh` logged in):

```bash
scripts/catalog_add.py firmware.bin --id meshtastic-mui --name "Meshtastic (MUI)" --category Meshtastic \
    --version 2.8.3 --license GPL-3.0 --source https://github.com/meshtastic/firmware/tree/v2.8.3.65961e2
```

The script checks the image (first byte `0xE9`), uploads it, writes size and sha256 into `catalog.json`, commits and
pushes. An entry with the same `--id` is replaced. If the image is already hosted by its project, `--url <URL>` links
it instead of uploading. For GPL firmware always pass `--source` (required when redistributing the binaries).

## Boot process and own bootloader

T-Boot ships its own second-stage bootloader (`bootloader/`, ESP-IDF v4.4.7). It decides by reset reason:

| Event | Starts |
|---|---|
| power-on, brown-out, USB reset (hard reset) | **T-Boot** |
| `esp_restart()`, crash, watchdog, wake from deep sleep (soft reset) | slot in otadata |

So:

- After power-on T-Boot always starts. With auto-boot (default: on) the last used firmware starts after the
  countdown; a key or touch cancels and shows the dashboard.
- T-Boot starts a slot by setting otadata and restarting.
- A started firmware survives its own restarts and crashes without being modified.
- T-Boot resets otadata when it starts, so a restart from T-Boot lands in T-Boot again.
- `tbootReturnToLauncher()` (TBootApi) jumps from a firmware straight back.

Tested on the T-Deck (2026-12-03) with `examples/slot-test`: power-on → T-Boot → countdown → slot; `esp_restart()`
and `abort()` in the firmware → stays in the slot; trackball click → T-Boot. With USB connected the power switch
reports reset reason `0x15` (USB), not `0x01`; both count as hard.

Limitation: firmwares with their own OTA update set otadata themselves and write into the next slot. They can
overwrite another installed firmware that way. Install updates through T-Boot.

### Building the bootloader

The ready image is `bootloader/prebuilt/tboot_bootloader.bin`; `pio run -t upload` writes it to `0x0`
automatically. Rebuild only after changes in `bootloader/`:

```bash
git clone --depth 1 -b v4.4.7 https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v4.4.7
git -C ~/esp/esp-idf-v4.4.7 submodule update --init --depth 1
python3 -m venv ~/esp/venv-idf44
~/esp/venv-idf44/bin/pip install kconfiglib==13.7.1 future pyparsing==2.3.1 bitstring pyserial reedsolo ecdsa cryptography
IDF_PATH=~/esp/esp-idf-v4.4.7 TBOOT_PYTHON=~/esp/venv-idf44/bin/python bootloader/build.sh
```

The compiler comes from PlatformIO (`toolchain-xtensa-esp32s3`, esp-2021r2-patch5 – the same version IDF 4.4
expects).

## Meshtastic

The official Meshtastic firmware runs unmodified, including the graphical MUI. The easiest way is the online
catalog. By hand:

1. Download `firmware-esp32s3-<version>.zip` from https://github.com/meshtastic/firmware/releases.
2. Copy `firmware-t-deck-tft-<version>.bin` (MUI) or `firmware-t-deck-<version>.bin` (text UI) from it to the SD
   card (`.factory.bin` works too).
3. In T-Boot open **SD**, pick the file and install it into a slot.

Without a card reader, USB works too, e.g. for slot 1:
`esptool.py --chip esp32s3 write_flash 0x1A0000 firmware-t-deck-tft-<version>.bin` (slot 2: `0x6A0000`).

### Data in `spiffs` and backups on SD

Meshtastic (and many other firmwares) keeps its data in the LittleFS of the `spiffs` partition. There is only one;
it always belongs to the slot that ran last. T-Boot keeps the data separate per slot:

- At power-on T-Boot backs up the contents to `/tboot/spiffs/slotN.bin` on the SD card if the slot ran since the
  last backup ("Saving data of slot N...", about 3.6 s for 1 MB).
- When another slot starts, T-Boot restores its backup or empties the partition.
- Without an SD card a switch is only possible if nothing gets lost. Otherwise "Insert the SD card…" appears and the
  slot does not start. The last used slot always starts.
- T-Boot keeps this state in `/system/spiffs_vault` (partition `storage`), not in NVS. Data whose slot cannot be
  determined ends up as `orphan.bin` on the SD card.
- "Data" (clear data) of a slot also deletes its backup; "Format storage" erases `spiffs` and all backups.

Limitations:

- Do not use Meshtastic's own update (app, BLE, WiFi). It switches to `ota_1` and overwrites slot 2. Install new
  versions through T-Boot; the data is kept.
- Meshtastic's factory reset erases the whole NVS, including T-Boot's WiFi credentials and settings.
- The LittleFS image from the release (`littlefs-t-deck-tft-…bin`) is not installed; MUI runs without it.
- Back to T-Boot: switch off and on.

Tested on the T-Deck (2026-12-04, Meshtastic 2.8.3 MUI): MUI runs from slot 1, region and channel survive restarts;
backup at power-on; switching to slot 2 (`examples/slot-test`) and back keeps the Meshtastic settings; without an SD
card the switch is refused, slot 1 still starts. Not yet tested on hardware: Meshtastic factory reset, clearing
data, an interrupted backup.

## Data isolation

- LittleFS folder `/slotN` per slot, `/shared` for shared data.
- NVS namespace `nvs_slotN` per slot (erased with "clear data").
- Before a start, T-Boot writes the active slot to NVS (`tboot/active`) and `/system/active_slot`.

This only works for firmwares that cooperate (`lib/TBootApi/src/TBootApi.h`: `tbootDataDir()`,
`tbootNvsNamespace()`). Unmodified firmwares keep using the default NVS and their own filesystem; for `spiffs`
T-Boot backs up and restores the data per slot (see above). Transparent NVS isolation without changes to the
firmware is – as the spec says – the hardest part and not implemented yet.

## Status

Tested on a T-Deck on 2026-12-03: start up to the dashboard, display colours, touch alignment, trackball navigation,
formatting the storage on first start, bootloader and auto-boot (see above), installing from SD card and starting
the installed firmware. On 2026-12-04 (T-Deck Plus): WiFi connection, loading the online catalog and installing
from it (Bruce 1.17, merged image from a GitHub release with redirect, sha256 checked) and starting it from slot 2.

Not yet tested on hardware:

- time via NTP, battery level
- the other catalog entries (MeshCore, Saitama, CAIRN, RNode, Meshtastic text UI)

Note on TFT_eSPI: on the ESP32-S3 with Arduino core 2.0.x, `-D USE_FSPI_PORT` is required; otherwise the device
crashes when the display starts (black screen, boot loop).

Colours: `src/ui/Theme.cpp` (dark and light scheme, flat accents; slot 1 blue, slot 2 violet).
Screenshots over USB (T-Boot must be running, e.g. on the dashboard):
`~/.platformio/penv/bin/python scripts/screenshot.py out.png --show 1 --scale 2`; the serial commands are listed in
`src/ui/DebugConsole.h`.

The UI is in English because the built-in LVGL fonts have no umlauts (for German: generate a font with
`lv_font_conv` including äöüß).

## License

MIT, see `LICENSE`. Exceptions: `bootloader/bootloader_components/main/bootloader_start.c` is based on an ESP-IDF
example, and `bootloader/prebuilt/tboot_bootloader.bin` contains ESP-IDF code; both are Apache-2.0 (Espressif
Systems). PlatformIO fetches the libraries (LVGL, TFT_eSPI, ArduinoJson) with their own licenses.
