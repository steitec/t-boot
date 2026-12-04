# T-Boot – Mini-OS für das LilyGO T-Deck

Launcher mit LVGL-Oberfläche, 2 Firmware-Slots, Online-Katalog, SD-Installation
und Datenbereichen pro Slot. Umgesetzt nach `spec.odt`.

## Bauen & Flashen

```bash
pio run                 # bauen
pio run -t upload       # Bootloader + Partitionstabelle + leeres otadata + Launcher flashen
pio device monitor
```

Benötigt PlatformIO (espressif32 6.9.0, Arduino-Core 2.0.17). Bibliotheken:
LVGL 9.2, TFT_eSPI, ArduinoJson 7.

`scripts/tboot_flash.py` passt den Upload an die Partitionstabelle an:
- Launcher wird nach `0x20000` (factory) geflasht.
- Statt des Arduino-Bootloaders wird der T-Boot-Bootloader (`bootloader/prebuilt/`) nach `0x0` geschrieben.
- Statt `boot_app0.bin` (läge bei `0xE000` mitten in `nvs` und würde `ota_0` als Boot-Slot setzen)
  wird ein leeres otadata nach `0xF000` geschrieben, damit der Bootloader den Launcher startet.

## Partitionen (16 MB)

| Partition | Offset | Größe | Inhalt |
|---|---|---|---|
| nvs | 0x9000 | 24 KB | System-NVS (WLAN, Settings, Slot-Metadaten) |
| otadata | 0xF000 | 8 KB | Boot-Zeiger |
| factory | 0x20000 | 1.5 MB | T-Boot (aktuell ~85 % belegt) |
| ota_0/1 | 0x1A0000 / 0x6A0000 | je 5 MB | Firmware-Slots 1–2 |
| spiffs | 0xBA0000 | 1 MB | LittleFS der gestarteten Firmware (z. B. Meshtastic), siehe unten |
| storage | 0xCA0000 | ~3.4 MB | LittleFS: `/system`, `/slot0..1`, `/shared` |

Die Partitionstabelle wurde am 2026-12-04 von 3 Slots à 3.5 MB auf 2 Slots à 5 MB umgestellt. Wer von der
alten Tabelle kommt: `pio run -t upload` schreibt die neue Tabelle; installierte Slots und `storage` sind danach
weg (T-Boot formatiert `storage` beim ersten Start).

Subtyp von `storage` ist `spiffs` (so erwartet es der LittleFS-Treiber von Arduino); Label ist `storage`.

## Projektstruktur

```
src/app/        App (Ablauf), BootManager (Slots + Boot-Zeiger), Settings
src/ui/         UIManager, components/ (Statusleiste, Dialoge), screens/
src/net/        WiFiManager, CatalogClient (JSON-Katalog + Cache)
src/storage/    LittleFSManager, SlotStorage (Isolation)
src/installer/  FirmwareInstaller (SD/HTTP(S) -> esp_ota_* in Slot)
src/hardware/   Display (ST7789 + LVGL), Input (Touch GT911, Tastatur, Trackball), Power
lib/TBootApi/   Header für Firmwares, die mit T-Boot zusammenarbeiten
bootloader/     eigener Bootloader (ESP-IDF 4.4.7) + fertiges Image in prebuilt/
examples/slot-test/  kleine Test-Firmware für die Slots (nutzt TBootApi)
include/        config.h (Pins, URLs, Tunables), lv_conf.h
```

## Bedienung

- **Dashboard:** 2 Slot-Kacheln. Tippen/Trackball-Klick startet, langes Drücken öffnet das Menü
  (Start, Update, Delete, Info). Unten: Catalog, SD, Slots, Settings.
- **Catalog:** Suche + Kategorie-Filter, Detailseite mit Changelog und „Slot 1/2“.
- **SD:** `.bin`-Dateien auswählen → Slot wählen → installieren.
- **Slots:** Belegung (Flash + Datenordner), Start/Ersetzen/Löschen/Daten löschen.
- **Settings:** WLAN (Scan + Passwort über die Tastatur), Auto-Boot + Timeout, Dark/Light, Storage formatieren.
- Trackball hoch/links = vorheriges, runter/rechts = nächstes Element, Klick = Enter.

Der Installer nimmt reine App-Images und „merged“-Images (Bootloader + Partitionstabelle + App ab `0x10000`)
an; bei letzteren wird nur die App geschrieben. Enthält der Katalog einen `sha256`, wird die Datei damit geprüft
und bei Abweichung verworfen. TLS-Zertifikate werden **nicht** geprüft, die Integrität hängt also am `sha256`.

Slots, die nicht aus dem Katalog installiert wurden (SD-Karte, esptool), zeigen trotzdem Name und Version aus dem
Katalog, wenn ihr Image per sha256 zu einem Eintrag passt. T-Boot prüft das beim Start, nach jedem Katalog-Abruf
und nach einer Installation; bei Images ohne Treffer nur einmal pro Image (bis zum nächsten Katalog-Abruf).

Katalogformat: `docs/catalog.example.json`. Die URL steht in `include/config.h` (`CATALOG_URL`).

### Online-Katalog

Der Katalog liegt im öffentlichen Repo https://github.com/steitec/t-boot-catalog (dieses Repo bleibt privat):
`catalog.json` auf `main`, die Images als Release-Assets, ein Release pro Firmware-Version. Neue Version
eintragen (lokaler Klon in `~/t-boot-catalog`, `gh` angemeldet):

```bash
scripts/catalog_add.py firmware.bin --id meshtastic-mui --name "Meshtastic (MUI)" --category Meshtastic \
    --version 2.8.3 --license GPL-3.0 --source https://github.com/meshtastic/firmware/tree/v2.8.3.65961e2
```

Das Skript prüft das Image (erstes Byte `0xE9`), lädt es hoch, schreibt Größe und sha256 in `catalog.json`,
committet und pusht. Ein Eintrag mit derselben `--id` wird ersetzt. Liegt das Image schon beim Hersteller,
verlinkt `--url <URL>` es, statt es hochzuladen. Bei GPL-Firmware immer `--source` angeben (Pflicht bei
Weitergabe der Binaries).

## Boot-Ablauf und eigener Bootloader

T-Boot bringt einen eigenen Second-Stage-Bootloader mit (`bootloader/`, ESP-IDF v4.4.7). Er entscheidet
nach dem Reset-Grund:

| Ereignis | Start |
|---|---|
| Einschalten, Brownout, USB-Reset (harter Reset) | **T-Boot** |
| `esp_restart()`, Absturz, Watchdog, Aufwachen aus Deep Sleep (weicher Reset) | Slot laut otadata |

Damit gilt:

- Nach dem Einschalten startet immer T-Boot. Mit Auto-Boot (Standard: an) startet nach dem Countdown die
  zuletzt genutzte Firmware; eine Taste oder Berührung bricht ab und zeigt das Dashboard.
- T-Boot startet einen Slot, indem es otadata setzt und neu startet.
- Eine gestartete Firmware übersteht ihre eigenen Neustarts und Abstürze, ohne angepasst zu werden.
- T-Boot setzt otadata beim eigenen Start zurück, damit ein Neustart aus T-Boot wieder in T-Boot landet.
- `tbootReturnToLauncher()` (TBootApi) springt aus einer Firmware sofort zurück.

Auf dem T-Deck geprüft (2026-12-03) mit `examples/slot-test`: Einschalten → T-Boot → Countdown → Slot;
`esp_restart()` und `abort()` in der Firmware → bleibt im Slot; Trackball-Klick → T-Boot.
Der Einschalter liefert bei angestecktem USB den Reset-Grund `0x15` (USB), nicht `0x01`; beide gelten als hart.

Einschränkung: Firmwares mit eigenem OTA-Update setzen selbst otadata und schreiben in den nächsten Slot.
Sie können so eine andere installierte Firmware überschreiben. Updates daher über T-Boot installieren.

### Bootloader bauen

Das fertige Image liegt in `bootloader/prebuilt/tboot_bootloader.bin` und wird von `pio run -t upload`
automatisch an `0x0` geschrieben. Neu bauen nur bei Änderungen an `bootloader/`:

```bash
git clone --depth 1 -b v4.4.7 https://github.com/espressif/esp-idf.git ~/esp/esp-idf-v4.4.7
git -C ~/esp/esp-idf-v4.4.7 submodule update --init --depth 1
python3 -m venv ~/esp/venv-idf44
~/esp/venv-idf44/bin/pip install kconfiglib==13.7.1 future pyparsing==2.3.1 bitstring pyserial reedsolo ecdsa cryptography
IDF_PATH=~/esp/esp-idf-v4.4.7 TBOOT_PYTHON=~/esp/venv-idf44/bin/python bootloader/build.sh
```

Der Compiler kommt aus PlatformIO (`toolchain-xtensa-esp32s3`, esp-2021r2-patch5 – dieselbe Version, die
IDF 4.4 erwartet).

## Meshtastic

Die offizielle Meshtastic-Firmware läuft unverändert, auch mit der grafischen Oberfläche MUI.

1. Von https://github.com/meshtastic/firmware/releases `firmware-esp32s3-<version>.zip` laden.
2. Daraus `firmware-t-deck-tft-<version>.bin` (MUI) oder `firmware-t-deck-<version>.bin` (Text-UI) auf die
   SD-Karte kopieren (`.factory.bin` geht auch).
3. In T-Boot unter **SD** die Datei wählen und in einen Slot installieren.

Ohne Kartenleser geht es auch per USB, z. B. für Slot 1:
`esptool.py --chip esp32s3 write_flash 0x1A0000 firmware-t-deck-tft-<version>.bin` (Slot 2: `0x6A0000`).
T-Boot zeigt dann den Namen aus dem Image an („workspace“).

### Daten in `spiffs` und Sicherung auf SD

Meshtastic (und viele andere Firmwares) speichert seine Daten im LittleFS der Partition `spiffs`. Davon gibt es
nur eine, sie gehört immer dem zuletzt gestarteten Slot. T-Boot hält die Daten pro Slot getrennt:

- Beim Einschalten sichert T-Boot den Inhalt nach `/tboot/spiffs/slotN.bin` auf der SD-Karte, wenn der Slot seit
  der letzten Sicherung lief (Hinweis „Saving data of slot N...“, etwa 3,6 s für 1 MB).
- Beim Start eines anderen Slots spielt T-Boot dessen Sicherung zurück oder leert die Partition.
- Ohne SD-Karte ist ein Wechsel nur möglich, wenn dabei nichts verloren geht. Sonst kommt
  „Insert the SD card…“ und der Slot startet nicht. Der zuletzt genutzte Slot startet immer.
- Den Zustand merkt sich T-Boot in `/system/spiffs_vault` (Partition `storage`), nicht in NVS. Daten, deren Slot
  sich nicht bestimmen lässt, landen als `orphan.bin` auf der SD-Karte.
- „Clear data“ eines Slots löscht auch seine Sicherung; „Format storage“ löscht `spiffs` und alle Sicherungen.

Einschränkungen:

- Meshtastics eigenes Update (App, BLE, WLAN) nicht benutzen. Es schaltet auf `ota_1` um und überschreibt Slot 2.
  Neue Versionen über T-Boot installieren; die Daten bleiben dabei erhalten.
- Meshtastics Werksreset löscht die ganze NVS, damit auch WLAN-Zugang und Einstellungen von T-Boot.
- Das LittleFS-Image aus dem Release (`littlefs-t-deck-tft-…bin`) wird nicht eingespielt; MUI läuft ohne.
- Zurück zu T-Boot: aus- und wieder einschalten.

Auf dem T-Deck geprüft (2026-12-04, Meshtastic 2.8.3 MUI): MUI läuft aus Slot 1, Region und Kanal überstehen
Neustarts; Sicherung beim Einschalten; Wechsel zu Slot 2 (`examples/slot-test`) und zurück behält die
Meshtastic-Einstellungen; ohne SD-Karte wird der Wechsel verweigert, Slot 1 startet trotzdem.
Noch nicht auf Hardware geprüft: Meshtastic-Werksreset, „Clear data“, unterbrochene Sicherung.

## Datenisolation

- LittleFS-Ordner `/slotN` pro Slot, `/shared` für gemeinsame Daten.
- NVS-Namespace `nvs_slotN` pro Slot (wird bei „Daten löschen“ mitgelöscht).
- Vor dem Start schreibt T-Boot den aktiven Slot nach NVS (`tboot/active`) und `/system/active_slot`.

Das wirkt nur bei Firmwares, die mitspielen (`lib/TBootApi/src/TBootApi.h`: `tbootDataDir()`,
`tbootNvsNamespace()`). Unveränderte Firmwares nutzen weiter den Standard-NVS und ihr eigenes Dateisystem-Label
(oft `spiffs`, das es hier nicht gibt). Transparente Isolation ohne Firmware-Anpassung ist – wie im Dokument
beschrieben – der schwierigste Teil und noch nicht umgesetzt.

## Stand

Am 2026-12-03 auf einem T-Deck geprüft: Start bis zum Dashboard, Display-Farben, Touch-Ausrichtung,
Trackball-Navigation, Formatieren des Speichers beim ersten Start, Bootloader und Auto-Boot (siehe oben),
Installation von SD-Karte und Start der installierten Firmware.
Am 2026-12-04 (T-Deck Plus): WLAN-Verbindung, Laden des Online-Katalogs und Installation daraus
(Bruce 1.17, merged image von einem GitHub-Release mit Redirect, sha256 geprüft) und Start aus Slot 2.

Noch nicht auf Hardware geprüft:

- Uhrzeit per NTP, Akkuanzeige
- die übrigen Katalog-Einträge (MeshCore, Saitama, RNode, Meshtastic Text-UI)

Hinweis zu TFT_eSPI: Auf dem ESP32-S3 mit Arduino-Core 2.0.x ist `-D USE_FSPI_PORT` nötig, sonst stürzt
das Gerät beim Display-Start ab (schwarzes Display, Neustartschleife).

Farben: `src/ui/Theme.cpp` (dunkles und helles Schema, flächige Akzente; Slot 1 blau, Slot 2 violett).
Screenshots per USB (T-Boot muss laufen, z. B. Dashboard): `~/.platformio/penv/bin/python scripts/screenshot.py out.png --show 1`;
die seriellen Befehle stehen in `src/ui/DebugConsole.h`.

Die UI ist auf Englisch, weil die eingebauten LVGL-Schriften keine Umlaute enthalten
(für Deutsch: Schrift mit `lv_font_conv` inkl. äöüß erzeugen).

## Lizenz

MIT, siehe `LICENSE`. Ausnahmen: `bootloader/bootloader_components/main/bootloader_start.c` beruht auf einem
ESP-IDF-Beispiel, und `bootloader/prebuilt/tboot_bootloader.bin` enthält ESP-IDF-Code; beides steht unter
Apache-2.0 (Espressif Systems). Bibliotheken (LVGL, TFT_eSPI, ArduinoJson) lädt PlatformIO mit ihren eigenen Lizenzen.
