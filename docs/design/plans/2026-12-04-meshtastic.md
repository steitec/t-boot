# Meshtastic in T-Boot – Implementation Plan

**Goal:** Meshtastic MUI (`firmware-t-deck-tft-*.bin`) läuft unverändert in einem T-Boot-Slot. Seine Daten in der Partition `spiffs` überstehen Neustarts und Firmware-Wechsel und werden pro Slot auf SD gesichert.

**Architecture:** Neue Partitionstabelle mit 2 Slots à 5 MiB und einer 1-MiB-Partition `spiffs`. Ein Modul `SpiffsVault` verwaltet, welchem Slot `spiffs` gehört. Vor jedem Start sichert es den Inhalt roh auf SD bzw. spielt ihn zurück, beim Start von T-Boot sichert es ihn. Die Entscheidungslogik liegt als reine C++-Bibliothek ohne Arduino vor und wird mit `pio test -e native` getestet. Die Geräteteile werden auf Hardware geprüft.

**Tech Stack:** PlatformIO, espressif32@6.9.0, Arduino-Core 2.0.17, ESP-IDF `esp_partition_*`, LittleFS, SD, LVGL 9.2, Unity (native Tests).

**Spec:** `docs/design/specs/2026-12-04-meshtastic-design.md`

## Global Constraints

- Meshtastic-Image wird nicht verändert, kein eigener Build.
- Partitionen: `ota_0` 0x1A0000/0x500000, `ota_1` 0x6A0000/0x500000, `spiffs` (data/spiffs) 0xBA0000/0x100000, `storage` (data/spiffs) 0xCA0000/0x360000. `nvs`, `otadata`, `phy_init`, `factory` unverändert.
- `SLOT_COUNT` = 2.
- SD-Sicherungen: `/tboot/spiffs/slotN.bin` (N = 0-basierter Slot-Index). Erst `.tmp` schreiben, dann umbenennen.
- Vault-Zustand liegt in `/system/spiffs_vault` auf `storage` (nicht in NVS, weil Meshtastics Werksreset die ganze NVS löscht).
- Besitzerwechsel, der Sichern oder Wiederherstellen braucht, geht nur mit SD. Sonst startet T-Boot nicht und meldet das.
- UI-Texte auf Englisch (LVGL-Schriften ohne Umlaute), README auf Deutsch.
- Partitionsgrößen im Code aus `esp_partition_t::size` lesen, nicht fest einbauen.

## Review Focus

1. **`storage` nicht gemountet** (Vault-Zustand unbekannt): Der Vault darf `spiffs` weder löschen noch überschreiben. Der Start läuft ohne Vault-Aktion weiter, mit Logzeile. → Planner-Test `unknown_state_is_noop` (Task 2).
2. **SD-Schreibfehler oder SD während des Sicherns gezogen**: Die alte Sicherung bleibt erhalten (`.tmp` + rename), der Zustand bleibt „ungesichert“, ein nachfolgender Wechsel wird verweigert. → Planner-Test `failed_backup_keeps_dirty` (Task 2) plus Hardware-Prüfung (Task 5).
3. **Sicherungsdatei mit falscher Größe oder unlesbar**: Sie wird nicht eingespielt, der Start bricht mit Meldung ab. Geht die Wiederherstellung mittendrin schief, ist der alte Besitzer bereits gesichert, der Besitzer wird -1. → Größenprüfung in `restore()` (Task 4), Hardware-Prüfung.
4. **„Format storage“ in den Settings**: Danach ist auch `spiffs` gelöscht und der Vault-Zustand zurückgesetzt. Sonst würde der nächste Start die Sicherungen auf SD mit frischen Daten überschreiben. → Task 4.
5. **Erster Start nach der Migration** (alte NVS-Einträge für Slot-Index 2, Partition `spiffs` mit 0xFF gefüllt): Keine Abstürze, und die Slot-3-Metadaten werden entfernt. → Task 1.

---

### Task 1: Partitionstabelle, 2 Slots, Hardware-Gate

**Files:**
- Modify: `partitions.csv`
- Modify: `include/config.h` (`SLOT_COUNT`)
- Modify: `src/app/App.cpp` (einmaliges `BootManager::clearMeta(2)`)
- Modify: `src/storage/SlotStorage.h` (Kommentar `/slot0 .. /slot1`)
- Modify: `README.md` (Partitionstabelle, Hinweis Migration)

**Interfaces:**
- Produces: Partition mit Label `spiffs` (für Task 4), `SLOT_COUNT == 2`.

- [ ] **Step 1:** Tabelle in `partitions.csv` laut Global Constraints ersetzen. Die Zeile `spiffs` steht vor `storage`.
- [ ] **Step 2:** `SLOT_COUNT 2`. In `App::setup()` nach `SlotStorage::ensureLayout()` `BootManager::clearMeta(2)` aufrufen. Das ist billig und idempotent, ein Migrationsflag ist nicht nötig. Den alten Ordner `/slot2` in `storage` per `LittleFSManager::removeRecursive("/slot2")` entfernen, falls vorhanden.
- [ ] **Step 3:** Bauen: `pio run`. Erwartet: `SUCCESS`, und die Ausgabe zeigt Flash-Belegung < 1 572 864 B (factory).
- [ ] **Step 4:** Grep, dass kein Code noch 3 Slots annimmt: `grep -rn "ota_2\|slot2\|Slot 3" src lib include` → keine Treffer außer dem Migrationscode aus Step 2.
- [ ] **Step 5:** README: Partitionstabelle aktualisieren und neuen Abschnitt „Meshtastic“ anlegen (Installation: `firmware-t-deck-tft-<version>.bin` oder `.factory.bin` aus `firmware-esp32s3-<version>.zip` auf SD kopieren, über SD-Browser in einen Slot installieren). Hinweis: Das Flashen der neuen Tabelle löscht alle Slots und `storage`.
- [ ] **Step 6:** Commit `Two 5 MB slots and a spiffs partition for Meshtastic`.
- [ ] **Step 7: HARDWARE-GATE (Nutzer).** Flashen (`pio run -t upload`), MUI-Image installieren, Meshtastic einrichten (Region, Kanalname), aus- und einschalten, Slot erneut starten. Fragen an den Nutzer: Läuft MUI? Ist die Konfiguration nach dem Neustart noch da? Gibt es Fehler im seriellen Log (`pio device monitor`) zum Dateisystem? **Erst weitermachen, wenn das bestätigt ist.** Reicht 1 MiB nicht oder fehlen Dateien aus Meshtastics LittleFS-Image: stoppen und mit dem Nutzer klären (Spec, „Reihenfolge der Umsetzung“).

---

### Task 2: Entscheidungslogik `SpiffsVaultPlan` (native getestet)

**Files:**
- Create: `lib/SpiffsVaultPlan/library.json`, `lib/SpiffsVaultPlan/src/SpiffsVaultPlan.h`, `lib/SpiffsVaultPlan/src/SpiffsVaultPlan.cpp`
- Create: `test/test_vault_plan/test_main.cpp`
- Modify: `platformio.ini` (neues `[env:native]`: `platform = native`, `test_framework = unity`, `build_flags = -std=gnu++17`. `default_envs` bleibt `t-deck`. In `[env:t-deck]` `test_ignore = *` setzen.)

**Interfaces:**
- Produces (kein Arduino, nur `<cstdint>`, `<string>`):

```cpp
namespace vault {
constexpr int kNone = -1;
struct State {
    bool known = false;        // false: /system/spiffs_vault not readable (storage not mounted)
    int owner = kNone;         // slot whose data is in the spiffs partition
    int lastLaunched = kNone;  // slot launched since the last successful backup, else kNone
    uint8_t backupMask = 0;    // bit n: /tboot/spiffs/slot<n>.bin exists and is valid
};
bool dirty(const State& s);                 // known && owner >= 0 && lastLaunched == owner
bool needsBootBackup(const State& s);       // == dirty(s)
struct LaunchPlan {
    bool refuse = false;       // needs SD, but none present
    bool backupOwner = false;  // write partition -> /tboot/spiffs/slot<owner>.bin first
    bool restore = false;      // write slot<target>.bin -> partition
    bool erase = false;        // erase partition (target has no backup)
};
LaunchPlan planLaunch(const State& s, int target, bool sdPresent);
// Mutations after successful actions (pure, return new state):
State afterBackup(State s);                    // set bit owner, lastLaunched = kNone
State afterSwitch(State s, int target);        // owner = target, lastLaunched = target
State afterSameSlotLaunch(State s, int target);// lastLaunched = target
State afterWipe(State s, int slot);            // clear bit; if owner == slot: owner = kNone, lastLaunched = kNone
std::string serialize(const State& s);         // "owner lastLaunched mask", e.g. "0 0 1"
State parse(const std::string& text);          // known = true on 3 ints, else known = false
}
```

Regeln für `planLaunch` (Kern, nicht aus der Signatur ableitbar):
- `!known` → alles false (kein Eingriff).
- `owner == target` → alles false.
- `backupOwner = dirty(s)`, `restore = bit target gesetzt`, `erase = !restore`.
- `refuse = (backupOwner || restore) && !sdPresent`. Bei `refuse` sind alle anderen Felder false.

- [ ] **Step 1: Tests schreiben** in `test/test_vault_plan/test_main.cpp` (Unity), mindestens:
  - `unknown_state_is_noop`: `State{}` (known=false), target 0, sd=false → alle Felder false.
  - `same_slot_needs_nothing`: `{true,0,0,0}`, target 0, sd=false → alle false.
  - `fresh_device_starts_without_sd`: `{true,-1,-1,0}`, target 0, sd=false → `erase`, nicht `refuse`.
  - `switch_from_dirty_owner_without_sd_refused`: `{true,0,0,0}`, target 1, sd=false → nur `refuse`.
  - `switch_from_dirty_owner_with_sd`: `{true,0,0,0b10}`, target 1, sd=true → `backupOwner`, `restore`, nicht `erase`.
  - `switch_from_clean_owner_without_sd_no_backup`: `{true,0,-1,0b01}`, target 1, sd=false → `erase`, nicht `refuse`.
  - `target_backup_without_sd_refused`: `{true,-1,-1,0b10}`, target 1, sd=false → `refuse`.
  - `failed_backup_keeps_dirty`: Zustand ohne `afterBackup` → `needsBootBackup` bleibt true. Nach `afterBackup` → false, Bit gesetzt.
  - `wipe_owner_resets`: `afterWipe({true,1,1,0b11},1)` → owner -1, lastLaunched -1, mask 0b01.
  - `roundtrip_serialize`: `parse(serialize(s))` == s. `parse("")` → known=false. `parse("x y z")` → known=false.
- [ ] **Step 2:** `pio test -e native` → FAIL (Header fehlt / Linkerfehler).
- [ ] **Step 3:** `SpiffsVaultPlan.cpp` implementieren.
- [ ] **Step 4:** `pio test -e native` → alle PASS. `pio run` (t-deck) → SUCCESS.
- [ ] **Step 5:** Commit `Spiffs vault decision logic with native tests`.

---

### Task 3: Gemeinsamer SD-Zugriff

**Files:**
- Create: `src/storage/SdCard.h`, `src/storage/SdCard.cpp`
- Modify: `src/ui/screens/FileBrowserScreen.cpp` (eigenes `mountSd()`/`sdReady` entfernen, `SdCard::mount()` / `SdCard::invalidate()` nutzen)

**Interfaces:**
- Produces: `namespace SdCard { bool mount(); void invalidate(); }`. `mount()` enthält die heutige Logik aus `FileBrowserScreen::mountSd()` (SpiBus::Guard, `SD.begin(PIN_SD_CS, Display::spi(), 10000000)`, erneuter Versuch wenn `cardType()==CARD_NONE`). `invalidate()` setzt das ready-Flag zurück (für den Retry-Button). Wer danach `SD.*` aufruft, hält selbst `SpiBus::Guard`.

- [ ] **Step 1:** Modul anlegen, FileBrowser umstellen.
- [ ] **Step 2:** `pio run` → SUCCESS.
- [ ] **Step 3:** Commit `Share SD card mounting`.

(Verhalten unverändert. Prüfung in Task 5: SD-Browser listet weiterhin Dateien, Retry funktioniert.)

---

### Task 4: `SpiffsVault` auf dem Gerät und Einbindung

**Files:**
- Create: `src/storage/SpiffsVault.h`, `src/storage/SpiffsVault.cpp`
- Modify: `src/app/App.cpp` (Sicherung beim Start)
- Modify: `src/app/BootManager.cpp` (`launch()` ruft `SpiffsVault::prepareLaunch`)
- Modify: `src/storage/SlotStorage.cpp` (`wipeSlotData` → `SpiffsVault::wipe`)
- Modify: `src/ui/screens/SettingsScreen.cpp` (Format → `SpiffsVault::reset()`)
- Modify: `include/config.h` (`SPIFFS_LABEL "spiffs"`, `VAULT_STATE_FILE "/system/spiffs_vault"`, `VAULT_SD_DIR "/tboot/spiffs"`)

**Interfaces:**
- Consumes: `vault::*` (Task 2), `SdCard::mount()` (Task 3), `LittleFSManager::mounted()`.
- Produces:

```cpp
namespace SpiffsVault {
// Called once in App::setup() after LittleFS is mounted. Backs up the owner's
// data if it ran since the last backup and an SD card is present. Returns false
// only on a failed backup attempt (logged; state stays dirty).
bool bootBackup();
// Called by BootManager::launch() before setting otadata. On false, `error`
// holds a user-facing English message and nothing was launched.
bool prepareLaunch(int slot, String& error);
// Deletes the slot's SD backup (if SD present) and, if it owns the partition, erases it.
void wipe(int slot);
// Erase partition + delete state file (after "Format storage").
void reset();
}
```

Gerätelogik (was die Signatur nicht festlegt):
- Zustand: `vault::parse` auf den Inhalt von `VAULT_STATE_FILE`. Datei fehlt, aber `storage` ist gemountet → `{known=true, -1, -1, 0}` (Erststart). `storage` nicht gemountet → `known=false`. Nach jeder Mutation sofort schreiben.
- Partition: `esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_SPIFFS, SPIFFS_LABEL)`. Fehlt sie: alles no-op, Log.
- Sichern: in 4-KiB-Blöcken `esp_partition_read` → `VAULT_SD_DIR/slotN.bin.tmp`, danach Größe prüfen (== `part->size`), alte Datei löschen, umbenennen, dann `vault::afterBackup`. `SD.mkdir` für `/tboot` und `/tboot/spiffs`. Jeder SD-Zugriff unter `SpiBus::Guard`.
- Wiederherstellen: Größe der Datei == `part->size`, sonst Fehler „Backup of slot N is damaged“ ohne Änderung an der Partition. `esp_partition_erase_range(part,0,size)`, dann in Blöcken schreiben. Fehler mittendrin: Besitzer -1, Fehler melden.
- `prepareLaunch` Ablauf: Plan holen. Bei `refuse`: `error = "Insert the SD card: data of slot <owner+1> / slot <target+1> must be saved or restored first."` (bei owner -1 nur der Ziel-Slot). Sonst: `backupOwner` → sichern (Fehler → abbrechen). `restore` oder `erase` ausführen, dann `afterSwitch`. Bei `owner == target`: `afterSameSlotLaunch`. `!known`: `true` zurückgeben, nichts tun.
- `bootBackup`: Bei `needsBootBackup` und `SdCard::mount()`: sichern. Vorher eine Zeile auf dem Splash anzeigen („Saving data of slot N...“), danach `lv_timer_handler()` aufrufen, damit sie sichtbar wird. Der Rest der Darstellung ist frei.
- App-Reihenfolge: `LittleFSManager::begin()` → `ensureLayout()` → `SpiffsVault::bootBackup()` → Rest wie gehabt.
- `BootManager::launch`: `prepareLaunch` nach der Gültigkeitsprüfung des Images und vor `markActive`.
- `SlotStorage::wipeSlotData(slot)`: zusätzlich `SpiffsVault::wipe(slot)`. Das gilt für „Daten löschen“ und „Slot löschen mit Daten“. Ein Slot, der nur ersetzt oder ohne Daten gelöscht wird, behält seine Sicherung.
- Settings → Format: nach `LittleFSManager::format()` `SpiffsVault::reset()`. Dialogtext: „Deletes ALL data of all slots, shared files, the catalog cache and the spiffs partition.“

- [ ] **Step 1:** Modul und Einbindung implementieren.
- [ ] **Step 2:** `pio test -e native` → PASS, `pio run` → SUCCESS, Flash-Belegung des Launchers weiter < 1 572 864 B.
- [ ] **Step 3:** Commit `Back up the spiffs partition per slot on SD`.

---

### Task 5: Hardware-Prüfung und README

**Files:**
- Modify: `README.md` (Abschnitt Meshtastic: Sicherung auf SD, SD-Pflicht beim Wechsel, kein Meshtastic-OTA, Meshtastic-Werksreset setzt WLAN/Einstellungen von T-Boot zurück, zurück zu T-Boot = aus/ein. Liste „auf Hardware geprüft“ ergänzen.)

- [ ] **Step 1: Hardware (Nutzer, Schritte vorlesen):**
  1. SD einlegen. Meshtastic in Slot 1, `examples/slot-test` in Slot 2.
  2. Meshtastic starten, Kanalname setzen, aus/ein → im Log „backup slot 0“, Datei `/tboot/spiffs/slot0.bin` (1 048 576 B) auf SD.
  3. Slot 2 starten, aus/ein, Slot 1 starten → Kanalname noch da.
  4. SD entfernen, direkt nach Meshtastic-Nutzung aus/ein, Slot 2 starten → Meldung „Insert the SD card…“, kein Start. Slot 1 startet ohne SD.
  5. Meshtastic-Werksreset → aus/ein → T-Boot sichert weiterhin Slot 1 (Zustand in `storage` intakt).
  6. „Clear data“ für Slot 1 → Meshtastic startet frisch, `slot0.bin` ist weg.
  7. SD-Browser listet Dateien, Retry funktioniert.
- [ ] **Step 2:** README mit Ergebnissen aktualisieren (nur das, was tatsächlich geprüft wurde).
- [ ] **Step 3:** Commit `README: Meshtastic in T-Boot`.
