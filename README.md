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

Katalogformat: `docs/catalog.example.json`. Die URL steht in `include/config.h` (`CATALOG_URL`) und ist ein Platzhalter.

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

Meshtastic speichert seine Konfiguration im LittleFS der Partition `spiffs`.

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

Noch nicht auf Hardware geprüft:

- Installation aus dem Online-Katalog
- WLAN-Verbindung, Uhrzeit per NTP, Akkuanzeige

Hinweis zu TFT_eSPI: Auf dem ESP32-S3 mit Arduino-Core 2.0.x ist `-D USE_FSPI_PORT` nötig, sonst stürzt
das Gerät beim Display-Start ab (schwarzes Display, Neustartschleife).

Die UI ist auf Englisch, weil die eingebauten LVGL-Schriften keine Umlaute enthalten
(für Deutsch: Schrift mit `lv_font_conv` inkl. äöüß erzeugen).
