# T-Boot – technical documentation

Building, flashing, releases, partitions, the bootloader, data handling and test status. For an overview see the
[README](../README.md); for usage with screenshots the [wiki](https://github.com/steitec/t-boot/wiki).

## Install without building

Download the images from the [latest release](https://github.com/steitec/t-boot/releases/latest):

```bash
# first install (erases WiFi and settings)
esptool.py --chip esp32s3 write_flash 0x0 t-boot-<version>-full.bin
# update, keeps everything, also from 0.2.0 and older
esptool.py --chip esp32s3 write_flash 0x0 t-boot-<version>-bootloader.bin 0x8000 t-boot-<version>-partitions.bin \
    0x12000 t-boot-<version>-bootstate.bin 0x20000 t-boot-<version>-update.bin
```

Always write all four files: without `bootstate.bin` the T-Deck may keep starting the T-Boot in place 2 (see
[Updates](#updates-of-t-boot)), without `partitions.bin` a T-Boot from 0.3.0 on runs on the old partition table and asks
for the update over USB.

Going back to 0.2.0 is only possible with its `full.bin`; WiFi, settings and the data in `storage` are lost.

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
- A blank sector is written to `0x12000` (first sector of `tbstate`), so that the bootloader starts the T-Boot just
  flashed even if place 2 was active.

## Versioning

[Semantic versioning](https://semver.org/) with git tags `vMAJOR.MINOR.PATCH`; changes are listed in
[`CHANGELOG.md`](../CHANGELOG.md). `scripts/tboot_version.py` takes the version from `git describe` at build time: a tagged commit
builds as `0.1.0`, later commits as `0.1.0-3-gabc1234` (plus `-dirty` with uncommitted changes). T-Boot shows it on
the boot screen and under Settings → About.

Making a release:

```bash
# update CHANGELOG.md, commit, then
git tag -a v0.2.0 -m "T-Boot 0.2.0"
git push origin v0.2.0 && git push nas v0.2.0
```

Release images: `scripts/make_release.sh v0.3.0` builds the tag in a temporary worktree and writes the images
(`-full`, `-update`, `-bootloader`, `-partitions`, `-bootstate`) and `SHA256SUMS` to `release-v0.3.0/`; then
`gh release create v0.3.0 release-v0.3.0/*.bin release-v0.3.0/SHA256SUMS --title "T-Boot 0.3.0" --notes-file …`.

Then `scripts/publish_web_flasher.sh v0.3.0 NOTES` updates the [web flasher](https://steitec.github.io/t-boot/)
(`gh-pages` branch, page in `web/`) and puts the signed `update.json` next to it. **From then on every T-Boot from 0.3.0
on offers this version.** `NOTES` is the text T-Boot shows before updating (plain ASCII, about four short lines). The
script asks for the passphrase of the signing key. With `RELEASE_DIR=… SITE_DIR=…` it builds the site without
publishing.

## Partitions (16 MB)

| Partition | Offset | Size | Contents |
|---|---|---|---|
| – | 0x9000 | 24 KB | NVS up to 0.2.0; no longer used, left untouched |
| otadata | 0xF000 | 8 KB | boot pointer |
| phy_init | 0x11000 | 4 KB | radio calibration |
| tbstate | 0x12000 | 8 KB | records of the bootloader and T-Boot: active place, finished moves |
| nvs | 0x14000 | 48 KB | system NVS (WiFi, settings, slot metadata) |
| factory | 0x20000 | 1.5 MB | T-Boot, place 1 (currently ~91 % used) |
| ota_0/1 | 0x1A0000 / 0x6A0000 | 5 MB each | firmware slots 1–2 |
| spiffs | 0xBA0000 | 1 MB | LittleFS of the running firmware (e.g. Meshtastic), see [Meshtastic](#meshtastic) |
| storage | 0xCA0000 | ~1.9 MB | LittleFS: `/system`, `/slot0..1`, `/shared` |
| tboot2 | 0xE80000 | 1.5 MB | T-Boot, place 2 |

This is layout 2, since 0.3.0. Up to 0.2.0 the NVS had 24 KB at `0x9000` and `storage` 3.4 MB; there was no second
place. The first start after the update moves both:

- The bootloader copies the old NVS to `0x14000` and records it.
- T-Boot reads the old `storage` (read-only LittleFS, `lib/LfsReadOnly`), packs the files into an archive
  (`lib/StorageArchive`) in the free part of the flash or on the SD card, formats the smaller partition and unpacks.
  If the power fails, the next start continues. Files that no longer fit are named in a message, and the complete
  old contents are then on the SD card.

On 2026-12-04 the partition table changed from 3 slots of 3.5 MB to 2 slots of 5 MB. Coming from the old table:
`pio run -t upload` writes the new one; installed slots and `storage` are gone afterwards (T-Boot formats `storage`
on its first start).

The subtype of `storage` is `spiffs` (as the Arduino LittleFS driver expects); its label is `storage`.

## Project layout

```
src/app/        App (flow), BootManager (slots + boot pointer), SelfState (places of T-Boot), Settings
src/ui/         UIManager, Theme (colours), DebugConsole, components/ (status bar, dialogs), screens/
src/net/        WiFiManager, CatalogClient (JSON catalog + cache), UpdateCheck, UpdateSignature
src/storage/    LittleFSManager, SlotStorage (isolation), SpiffsVault (spiffs backups), StorageMigration
src/installer/  FirmwareInstaller (SD/HTTP(S) -> slot), SelfUpdater (T-Boot into its other place)
src/hardware/   Display (ST7789 + LVGL), Input (GT911 touch, keyboard, trackball), Power
lib/TBootApi/   header for firmwares that cooperate with T-Boot
lib/SpiffsVaultPlan/  decision logic of the spiffs backups (host tests: pio test -e native)
lib/BootState/  records in tbstate, shared by the bootloader and T-Boot (host tests)
lib/ImageWriter/ writes an app image with its first sector last (host tests)
lib/UpdateInfo/ reads update.json, compares versions (host tests)
lib/StorageArchive/, lib/LfsReadOnly/  for moving the old storage partition
bootloader/     own bootloader (ESP-IDF 4.4.7) + ready image in prebuilt/
examples/slot-test/  small test firmware for the slots (uses TBootApi)
include/        config.h (pins, URLs, tunables), lv_conf.h
scripts/        flash adjustments, catalog_add.py, screenshot.py, sign_update.py, release scripts
```

## Usage

- **Dashboard:** 2 slot tiles. Tap/trackball click starts, long press opens the menu (Start, Update, Delete, Info).
  At the bottom: Catalog, SD, Slots, Settings.
- **Catalog:** search + category filter, detail page with changelog and "Slot 1/2".
- **SD:** pick a `.bin` file → pick a slot → install.
- **Slots:** usage (flash + data folder), start/replace/delete/clear data.
- **Settings:** WiFi (on/off, scan + password via the keyboard; also off during sleep), auto-boot + delay, dark/light, format storage,
  T-Boot updates.
- Trackball up/left = previous, down/right = next element, click = Enter.

The installer accepts plain app images and merged images (bootloader + partition table + app at `0x10000`); for the
latter only the app is written. If the catalog has a `sha256`, the file is checked against it and discarded on
mismatch. TLS certificates are **not** verified, so integrity relies on the `sha256`.
The first sector of the app is written last, after the `sha256` check. If an installation fails or the power is lost
while the slot is being written, the slot is empty; the firmware that was in it before is gone.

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

New upstream versions are added automatically: the workflow `update.yml` in t-boot-catalog checks the projects once a
day, using the rules in its `sources.json`. Add a rule there for every new firmware.

The workflow `wiki-catalog.yml` writes the updated list into the README and the wiki page Online-Catalog (between the
`CATALOG` markers). `catalog_add.py` starts it; it also runs every 6 hours. It commits to `main`, so run
`git pull --rebase` before pushing. To update the README by hand, use `scripts/readme_catalog.py`.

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

## Updates of T-Boot

T-Boot exists twice in flash, place 1 (`factory`) and place 2 (`tboot2`). One is active, the other one is the reserve.

1. **Check:** once per start, as soon as WiFi is connected, T-Boot loads `https://steitec.github.io/t-boot/update.json`
   (version, size, sha256, URL, notes, signature). No data about the device is sent. Settings → About has a switch for
   this and *Check now*. A found update is kept in `/system/update.json`, because with auto-boot T-Boot often runs only
   for a few seconds.
2. **Signature:** ECDSA P-256 over layout, version, size and sha256. The public key is in `include/update_key.h`. Only
   newer releases are offered; with another partition layout T-Boot refers to the web flasher.
3. **Install:** the image is written to the inactive place, its first sector last. sha256 and image format are checked.
   If anything fails, T-Boot copies itself into that place, so that there is a reserve again. If the power fails while
   place 1 is being written, the next start repairs it, because `tbootReturnToLauncher()` relies on place 1.
4. **Trial:** T-Boot appends a "trial" record to `tbstate` and restarts. The bootloader counts the attempts. The new
   T-Boot confirms itself after its main loop has run for 3 seconds, or before it starts a slot. After three attempts
   without confirmation, or if the image is damaged, the bootloader returns to the other place.

The slots are not touched. The place's partition has the subtype `test`, so that the OTA functions of other firmwares
do not write to it.

### Signing key

`scripts/sign_update.py new-key` creates the key once: the private key, protected with a passphrase, in
`~/.config/t-boot/update-key.pem`, the public key in `include/update_key.h`. The private key never belongs into the
repository, a GitHub secret or a log. If it is lost or stolen, every device needs one update over USB with a new key.

For tests use an own key and server: `TBOOT_UPDATE_KEY` and `TBOOT_UPDATE_URL` can be set as build flags.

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
- The MUI version contains both UIs and shows the text UI if the saved settings say so. This happens after a switch
  in MUI itself (reboot menu, long press on the Bluetooth/programming button) or after the text version ran with the
  same data. Back to MUI: **System** page, press the trackball, **Reboot/Shutdown** > **Switch to MUI**. Settings are
  kept, Bluetooth is switched off. The text version does not have this entry.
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

On 2026-12-12 (T-Deck Plus, 0.3.0): update from 0.2.0 with the parts of the web flasher, also with resets during both
moves; updates over WiFi from place 1 to 2 and back; changed image, changed description, lost connection and reset
during the download; return from a crashing and from a damaged version; install on 0.2.0, on 0.3.0 and on empty
storage.

On 2026-12-24 (T-Deck Plus, 0.3.1): installing from the catalog with a lost connection and with a reset during the
download, the slot is empty afterwards; complete install; update over WiFi with a lost connection (reserve copy
restored and started), with a reset (place 1 repaired) and complete from place 2 to 1.

Not yet tested on hardware:

- battery level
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

MIT, see [`LICENSE`](../LICENSE). Exceptions: `bootloader/bootloader_components/main/bootloader_start.c` is based on an ESP-IDF
example, and `bootloader/prebuilt/tboot_bootloader.bin` contains ESP-IDF code; both are Apache-2.0 (Espressif
Systems). PlatformIO fetches the libraries (LVGL, TFT_eSPI, ArduinoJson) with their own licenses.
