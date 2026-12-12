# T-Boot 0.3.0: größerer NVS und Auto-Update – Umsetzungsplan

**Ziel:** T-Boot aktualisiert sich nach Bestätigung selbst über WLAN, kann auf die vorige Version zurück, und der NVS
wächst von 24 auf 48 KB, ohne dass beim Umstieg Daten verloren gehen.

**Architektur:** Zwei T-Boot-Plätze (`factory`, `tboot2`). Eine C-Bibliothek ohne Abhängigkeiten wertet den Merker
`tbstate` aus; Bootloader und T-Boot nutzen sie gemeinsam. Der Bootloader zieht den NVS um und wählt den Platz, T-Boot
zieht den Storage um, sucht, prüft und schreibt Updates.

**Technik:** ESP-IDF 4.4.7 (Bootloader), Arduino-ESP32 2.0.17, LVGL 9.2, mbedtls, LittleFS, Unity (native).

**Spec:** `docs/design/specs/2026-12-12-nvs-and-auto-update-design.md`

## Globale Vorgaben

- Aufteilung genau nach der Tabelle der Spec. `tbstate` 0x12000, `nvs` 0x14000/0xC000, `storage` 0xCA0000/0x1E0000,
  `tboot2` (app/test) 0xE80000/0x180000.
- Kein Formatieren von `storage` ohne geprüfte Kopie. Der alte NVS bei 0x9000 wird nie beschrieben.
- Bootloader höchstens 32 KB (0x8000), T-Boot höchstens 1.572.864 Byte.
- 3 Startversuche je Update. `CONFIRM` nach 3 s Hauptschleife, spätestens vor dem Start eines Slots.
- UI-Texte, README und Wiki englisch. Privater Schlüssel nie im Repo, nie in Logs.
- Arbeit auf dem Branch `release-0.3.0`. Veröffentlicht wird erst nach ausdrücklicher Freigabe.

## Review-Fokus

- Merker-Sektor voller Reste einer früheren Firmware → Platz 1 startet, der NVS-Umzug läuft trotzdem (Task 1, 2).
- Stromausfall beim Anhängen eines Eintrags → der halbe Eintrag wird übersprungen, der nächste kommt dahinter (Task 1).
- Nutzer schaltet während des Probestarts mehrfach aus und ein → höchstens Rückfall auf die alte Version (Task 3).
- WLAN reißt mitten im Download ab → laufende Version bleibt, der inaktive Platz wird wieder gefüllt (Task 7).
- Antwort ist eine Anmeldeseite (Hotel-WLAN) statt JSON → keine Meldung, kein Absturz (Task 6).

---

### Task 1: Merker-Logik (`lib/BootState`)

**Dateien:** neu `lib/BootState/library.json`, `lib/BootState/src/boot_state.h`, `boot_state.c`;
Test `test/test_boot_state/test_main.cpp`. Reines C99, kein malloc.

**Produces:**
- `enum { BS_TRIAL = 1, BS_ATTEMPT, BS_CONFIRM, BS_REJECT, BS_NVS_DONE = 16, BS_STORAGE_DONE }`
- `BS_SECTOR 4096`, `BS_RECORD 32`, `BS_MAX_ATTEMPTS 3`
- `void bs_encode(uint8_t type, uint8_t place, uint8_t out[32])`
- `typedef struct { uint8_t active, trial, attempts, rejected; bool nvs_done, storage_done; uint32_t valid, free_offset; } bs_state_t;`
  (`active` 1 oder 2; `trial`, `rejected` 0 = keiner; `free_offset` 4096 = voll)
- `void bs_scan(const uint8_t *sector, bs_state_t *out)`
- `typedef struct { uint8_t place; uint8_t append; } bs_choice_t;` und `bs_choice_t bs_choose(const bs_state_t *s)`
  (`append`: 0, `BS_ATTEMPT` oder `BS_REJECT`)

- [ ] Tests: leer (0xFF) → aktiv 1, `free_offset` 0; nur Reste → aktiv 1, `valid` 0, voll; TRIAL(2) → Platz 2 mit
  `BS_ATTEMPT`; TRIAL + 3 ATTEMPT → Platz 1 mit `BS_REJECT`; CONFIRM(2) → Platz 2 ohne Eintrag; CONFIRM(2), TRIAL(1),
  REJECT(1) → aktiv 2; halber Eintrag wird übersprungen, `free_offset` liegt dahinter; jedes gekippte Bit macht den
  Eintrag ungültig; TRIAL bei vollem Sektor → der aktive Platz.
- [ ] Test schlägt fehl, umsetzen, `pio test -e native` grün, Commit.

### Task 2: Bootloader, Aufteilung, NVS-Umzug

**Dateien:** `bootloader/bootloader_components/main/bootloader_start.c`, dessen `CMakeLists.txt`, `partitions.csv`,
`scripts/tboot_flash.py`, `bootloader/prebuilt/tboot_bootloader.bin`.

**Consumes:** Task 1. **Produces:** Log `tboot-bl: nvs moved`, `tboot-bl: T-Boot place N`.

- [ ] Umzug: ohne `BS_NVS_DONE` in Sektor 1 Ziel löschen, 6 Sektoren kopieren, vergleichen, Eintrag anhängen. Enthält
  Sektor 1 keinen gültigen Eintrag und ist nicht leer, wird er vorher gelöscht. Gültig ist der alte NVS, wenn mindestens
  ein Seitenkopf eine stimmende CRC hat. Fehlt `tbstate` in der Tabelle, passiert nichts.
- [ ] Platzwahl: `bs_choose`, `append` schreiben; lässt es sich nicht schreiben, den aktiven Platz nehmen. Nur wenn
  wirklich T-Boot gestartet wird, nicht beim Neustart eines Slots.
- [ ] Image des Platzes mit `esp_image_verify` prüfen, sonst den anderen; dann `bs.factory`/`bs.test` setzen.
- [ ] `tboot_flash.py` schreibt zusätzlich einen leeren Sektor nach 0x12000.
- [ ] Bauen, Größe unter 32 KB, Commit. **Noch nicht aufs Gerät:** Ohne Task 5 würde T-Boot den verkleinerten Storage
  formatieren.
- [ ] Nach Task 5, Gerät: erst kompletten Flash sichern, dann flashen. WLAN und Einstellungen bleiben,
  `0x1105` ist weg, t-64 startet. Reset während des Umzugs. Commit.

### Task 3: T-Boot kennt seinen Platz (`src/app/SelfState`)

**Produces:** `bool SelfState::layoutOk()`, `int place()`, `const esp_partition_t* inactive()`, `bool trialPending()`,
`int rejectedPlace()`, `void confirm()`, `bool startTrial(int place)`, `bool storageDone()`, `void markStorageDone()`,
`void clearOtadata()`.

- [ ] `App::setup` nutzt `clearOtadata()` statt `esp_ota_set_boot_partition(factory)`; `App::loop` bestätigt nach 3 s,
  `BootManager::launch` vorher. `startTrial` schreibt Sektor 0 neu, wenn weniger als 8 Einträge frei sind.
- [ ] Nach Task 5, Gerät: T-Boot von Hand nach Platz 2 flashen und TRIAL setzen → startet und bestätigt; Testbuild mit `abort()` →
  nach 3 Versuchen zurück; aus t-64 zurück zu Platz 2. Commit.

### Task 4: Archiv und Platzsuche (`lib/StorageArchive`)

**Produces:** `std::vector<uint8_t> pack(const std::vector<Entry>&)`, `bool unpack(const uint8_t*, size_t,
std::vector<Entry>&)` mit `struct Entry { std::string path; bool dir; std::vector<uint8_t> data; }`;
`int findFreeRun(const std::vector<bool>& used, int from, int to, int count)` (-1 = keiner). SHA-256 wird als Funktion
übergeben.

- [ ] Tests: Hin und zurück mit leeren Dateien und Ordnern; abgeschnitten oder verändert → `false`; Platzsuche ohne
  Treffer, genau passend, am Bereichsende. Umsetzen, Commit.

### Task 5: Storage-Umzug (`src/storage/StorageMigration`, `lib/LfsReadOnly`)

**Produces:** `enum class Result { Done, NeedSd, Partial, Failed }`, `Result StorageMigration::run(String& detail)`.

- [ ] `lib/LfsReadOnly`: littlefs (BSD-3, Lizenz beilegen) mit `LFS_READONLY` und Präfix `lfsro_`, damit es nicht mit der
  Arduino-Bibliothek kollidiert.
- [ ] Ablauf der Spec, vor `LittleFSManager::begin()`. Das Archiv beginnt an einer 4-KB-Grenze in `tboot2` und wird nach
  einem Neustart wiedergefunden. `LittleFSManager::begin()` formatiert nur noch nach `Done` oder auf altem Layout.
- [ ] Gerät: vorher in t-SSH eine Testverbindung anlegen. Reset vor und nach dem Formatieren; Dateien vorher und nachher
  vergleichen. Commit.

### Task 6: Update-Beschreibung und Signatur (`lib/UpdateInfo`, `scripts/sign_update.py`)

**Produces:** `bool parseVersion(const std::string&, Version&)`, `bool isNewer(candidate, running)`,
`std::string signedText(const Info&)` = `t-boot-update\n<layout>\n<version>\n<size>\n<sha256>\n`;
`bool UpdateCheck::verify(const Info&)` (ECDSA P-256, mbedtls).

- [ ] Tests: `0.3.1` neuer als `0.3.0`, `0.3.0-2-gabc`, `0.3.0-dirty`; `0.3.0` nicht neuer als `0.3.0-2-gabc`; `0.10.0`
  neuer als `0.9.0`; HTML, leere und unvollständige Antworten werden abgelehnt.
- [ ] Testschlüssel fürs Testen. Den echten Schlüssel erzeugt der Maintainer selbst mit einem Befehl, der die Passphrase
  im Terminal abfragt. Commit.

### Task 7: Suche und Installation (`src/net/UpdateCheck`, `src/installer/SelfUpdater`)

**Produces:** `UpdateCheck::startAsync(bool manual)`, `available()`, `info()`; `SelfUpdater::start(const Info&)`,
`state()`, `bytesDone()`, `message()`, `healInactive()`.

- [ ] `esp_ota_begin` lehnt den Untertyp `test` ab, daher direkt mit `esp_partition_*` schreiben und mit
  `esp_image_verify` prüfen. `HttpReader` aus `FirmwareInstaller` in eine eigene Datei ziehen und mitnutzen.
- [ ] `WiFiManager` zählt ein laufendes Update als Download. Das gefundene Update liegt in `/system/update.json` und wird beim Laden
  erneut geprüft; abgelehnte Version im NVS (`updbad`). Der erste Sektor wird zuletzt geschrieben. Beim Start wird nur
  Platz 1 repariert, nur ihn prüft `tbootReturnToLauncher()`.
- [ ] Gerät mit Test-URL und Testschlüssel: Update 1 → 2 → 1; WLAN mitten im Download aus; verändertes Image, falsche
  Signatur, ältere Version. Commit.

### Task 8: Oberfläche

- [ ] Dashboard-Hinweis, Dialog, Fortschritt, Meldungen nach Erfolg und Rückfall; Settings **Check for updates**
  (Standard an) und **Check now**; Hinweis auf den Web-Flasher bei altem Layout. Screenshots prüfen. Commit.
  Ergänzt: Hinweis auch auf dem Auto-Boot-Bildschirm; nach einem Update einmal Dashboard statt Auto-Boot.

### Task 9: Release- und Web-Flasher-Skripte

- [ ] `make_release.sh`: „full“ mit neuer Aufteilung. `publish_web_flasher.sh`: „Update“ mit vier Teilen (0x0, 0x8000,
  0x12000, 0x20000) und signierter `update.json`. Skript bricht ab, wenn die Signatur nicht zum Schlüssel im Quelltext
  passt. Gerät: 0.2.0 flashen, dann über die Teile von „Update“ auf 0.3.0. Commit.

### Task 10: Doku und Abnahme

- [ ] README, TECHNICAL, CHANGELOG, Wiki. Alle Gerätetests der Spec in einem Durchlauf, Ergebnisse nennen. Danach dem
  Maintainer zur Freigabe vorlegen.
