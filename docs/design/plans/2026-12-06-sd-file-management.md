# SD-Browser: Dateien verschieben und löschen – Umsetzungsplan

**Ziel:** Der SD-Browser zeigt alle Dateien und kann Dateien/Ordner verschieben und (rekursiv, mit Nachfrage)
löschen; `/tboot` ist schreibgeschützt.

**Architektur:** Die Pfadregeln (Schutz, erlaubtes Ziel) kommen als reine C++-Bibliothek ohne Arduino nach
`lib/SdPathRules` und werden mit `pio test -e native` geprüft (Muster wie `lib/SpiffsVaultPlan`). Die SD-Operationen
(`removeTree`, `move`) kommen in `SdCard` und prüfen dort die Regeln. `FileBrowserScreen` bekommt Aktionsmenü,
Nachfrage, Fortschritt und Ausschneiden/Einfügen.

**Technik:** Arduino-ESP32, SD-Bibliothek, LVGL 9.2, Unity (native).

**Spec:** `docs/design/specs/2026-12-06-sd-file-management-design.md`

## Globale Vorgaben

- Geschützt: `/tboot` und alles darunter (`/tboot`, `/tboot/...`); nicht `/tbootx`.
- Nachfrage-Text: `Delete <Pfad>?` (Datei) bzw. `Delete <Pfad> and everything in it?` (Ordner); Buttons
  `Cancel`, `Delete`; Cancel zuerst.
- Liste höchstens 200 Einträge, darunter `... and N more`.
- Fortschritt beim Löschen alle 50 Einträge.
- UI-Texte englisch.

## Review-Fokus

- Pfade mit Schrägstrich am Ende oder doppelten Schrägstrichen (`/tboot/`, `//tboot`) müssen ebenfalls als
  geschützt gelten → Test in Task 1.
- Groß-/Kleinschreibung: FAT ist case-insensitiv, `/TBOOT` ist derselbe Ordner → geschützt, Test in Task 1.
- Ordner in eigenen Unterordner verschieben (`/a` nach `/a/b`) und in denselben Ordner (`/a/x` nach `/a`) →
  abgelehnt, Test in Task 1.
- SD-Karte während des Löschens gezogen → Löschen bricht mit Meldung ab, kein Hänger; Gerätetest in Task 3.
- Sehr großer Ordner (Kartenkacheln) → kein Watchdog-Reset, Anzeige zählt hoch; Gerätetest in Task 3.

---

### Task 1: Pfadregeln (`lib/SdPathRules`)

**Dateien:**
- Neu: `lib/SdPathRules/library.json`, `lib/SdPathRules/src/SdPathRules.h`, `lib/SdPathRules/src/SdPathRules.cpp`
- Test: `test/test_sd_path_rules/test_main.cpp`

**Schnittstellen (Produces), Namespace `sdpath`, nur `std::string`:**
- `std::string normalize(const std::string& p)` – führender `/`, doppelte `/` zusammengefasst, kein `/` am Ende
  (außer Wurzel `/`).
- `std::string join(const std::string& dir, const std::string& name)`
- `std::string parent(const std::string& p)` – `/a/b` → `/a`, `/a` → `/`
- `std::string baseName(const std::string& p)`
- `bool isProtected(const std::string& p)` – normalisiert, Vergleich ohne Groß-/Kleinschreibung gegen `/tboot`
  und `/tboot/…`.
- `enum class Verdict { Ok, Root, Protected, IntoItself, SameFolder };`
- `Verdict checkDelete(const std::string& p)` – `/` → Root, geschützt → Protected.
- `Verdict checkMove(const std::string& src, const std::string& destDir)` – src `/` → Root; src oder Ziel
  `join(destDir, baseName(src))` geschützt → Protected; destDir == src oder unter src → IntoItself;
  `parent(src) == destDir` → SameFolder. Vergleiche ohne Groß-/Kleinschreibung.
- `const char* message(Verdict v)` – `"Protected: T-Boot backups"`, `"Cannot move a folder into itself"`,
  `"Already in this folder"`, `"Not allowed on the root folder"`, `""` für Ok.

- [ ] **Schritt 1: Tests schreiben** (`test/test_sd_path_rules/test_main.cpp`, Unity wie
  `test/test_vault_plan`):
  - `normalize("tboot//spiffs/")` == `"/tboot/spiffs"`; `normalize("/")` == `"/"`
  - `parent("/a/b")` == `"/a"`, `parent("/a")` == `"/"`; `baseName("/a/b.bin")` == `"b.bin"`
  - `isProtected` wahr für `/tboot`, `/tboot/`, `//tboot`, `/TBoot/spiffs/slot1.bin`; falsch für `/tbootx`,
    `/maps/tboot`, `/`
  - `checkDelete("/")` == Root; `checkDelete("/tboot/spiffs")` == Protected; `checkDelete("/maps/dark-matter-brown")` == Ok
  - `checkMove("/tboot", "/old")` == Protected; `checkMove("/x.bin", "/tboot")` == Protected;
    `checkMove("/a", "/a/b")` == IntoItself; `checkMove("/a", "/A")` == IntoItself;
    `checkMove("/a/x", "/a")` == SameFolder; `checkMove("/maps/dark-matter-brown", "/old")` == Ok;
    `checkMove("/ab", "/a")` == Ok (Präfix ohne `/` ist kein Unterordner)
- [ ] **Schritt 2:** `~/.platformio/penv/bin/pio test -e native -f test_sd_path_rules` → schlägt fehl (Header fehlt).
- [ ] **Schritt 3:** Bibliothek mit obigen Signaturen umsetzen; `library.json` wie bei `SpiffsVaultPlan`.
- [ ] **Schritt 4:** `~/.platformio/penv/bin/pio test -e native` → alle Tests PASSED (auch `test_vault_plan`).
- [ ] **Schritt 5:** Commit `SD path rules: protect /tboot, validate move targets`.

### Task 2: SD-Operationen in `SdCard`

**Dateien:** `src/storage/SdCard.h`, `src/storage/SdCard.cpp`

**Schnittstellen:**
- Consumes: `sdpath::checkDelete`, `sdpath::checkMove`, `sdpath::message`, `sdpath::join`, `sdpath::baseName`.
- Produces:
  - `using Progress = std::function<bool(uint32_t removed)>;` – Rückgabe false bricht ab.
  - `bool removeTree(const String& path, Progress progress, String& error);`
  - `bool move(const String& src, const String& destDir, String& error);`

- [ ] **Schritt 1: `removeTree`.** Erst `checkDelete`; bei Verdict ≠ Ok → `error = message(v)`, false. Iterativ
  mit eigenem Stapel (`std::vector<String>`): Ordner öffnen, Dateien löschen, Unterordner auf den Stapel; ein
  Ordner wird per `SD.rmdir` entfernt, sobald er leer ist (erneut aufnehmen, wenn er noch Kinder hatte).
  `SpiBus::Guard` nur je Verzeichnis-/Löschschritt halten, nicht über `progress`. `progress` nach je 50 Einträgen
  und am Ende aufrufen. Fehler von `SD.remove`/`SD.rmdir` oder nicht mehr öffnender Ordner (Karte gezogen) →
  `error = "Delete failed at <Pfad>"`, false.
- [ ] **Schritt 2: `move`.** `checkMove`; Ziel = `join(destDir, baseName(src))`; existiert es (`SD.exists`) →
  `error = "<Name> already exists here"`, false; sonst `SD.rename(src, ziel)`, bei Fehler
  `error = "Move failed"`.
- [ ] **Schritt 3:** `~/.platformio/penv/bin/pio run -e t-deck` → SUCCESS.
- [ ] **Schritt 4:** Commit `SdCard: recursive delete with progress and move, both honouring the path rules`.

### Task 3: Browser-UI

**Dateien:** `src/ui/screens/FileBrowserScreen.cpp`, `src/ui/components/Widgets.h/.cpp`

**Schnittstellen:**
- Consumes: `SdCard::removeTree`, `SdCard::move`, `sdpath::isProtected`, `sdpath::message`, `sdpath::checkMove`.
- Produces: `void Dialogs::busyText(lv_obj_t* dialog, const String& text);` – setzt den Text des Busy-Dialogs
  und zeichnet sofort (`lv_refr_now`).

- [ ] **Schritt 1: Liste.** Alle Dateien und Ordner (ohne `.`-Einträge), Dateien mit Größe; `.bin` mit
  `LV_SYMBOL_FILE`, andere Dateien mit `LV_SYMBOL_FILE` ebenso, Ordner `LV_SYMBOL_DIRECTORY`. `readDir` hört nach
  200 Einträgen auf zu speichern, zählt aber weiter; darunter `lv_list_add_text("... and N more")`. Sortierung:
  Ordner zuerst (nur über die gespeicherten 200). Den Hinweis „No .bin firmware files here“ entfernen.
- [ ] **Schritt 2: Menü.** Klick auf Datei und `LV_EVENT_LONG_PRESSED` auf Ordner oder Datei → `Dialogs::list`
  mit Titel = Name und Punkten `Install` (nur `.bin`), `Move`, `Delete`; bei `isProtected(pfad)` nur `Install`
  (falls `.bin`), sonst `Dialogs::message("Protected", "T-Boot backups cannot be changed.")`. Nach Long-Press darf
  der folgende CLICKED den Ordner nicht öffnen (Flag wie im Dashboard prüfen).
- [ ] **Schritt 3: Löschen.** `Dialogs::choice` mit dem Text aus den Globalen Vorgaben; bei `Delete`:
  `Dialogs::busy("Deleting...")`, `SdCard::removeTree` mit Progress, der `busyText(d, "Deleting... N")` setzt und
  `lv_timer_handler()` aufruft; danach Busy schließen, bei Fehler `Dialogs::message("Delete failed", error)`,
  dann `UIManager::show(ScreenId::FileBrowser)`.
- [ ] **Schritt 4: Verschieben.** Statische Variable `clip` (Pfad, leer = nichts gemerkt). „Move“ setzt `clip`
  und lädt den Screen neu. Ist `clip` gesetzt, stehen über der Liste zwei Buttons: `Paste <Name> here` (nur wenn
  `checkMove(clip, cwd) == Ok`, sonst als Text `message(v)`) und `Cancel move`. Paste → `SdCard::move`, bei Fehler
  Meldung; `clip` danach leeren. Die Paste-Zeile bekommt den Anfangsfokus.
- [ ] **Schritt 5:** `~/.platformio/penv/bin/pio run -e t-deck` und `pio test -e native` → SUCCESS/PASSED.
- [ ] **Schritt 6: Gerätetest** (flashen per esptool `--baud 115200 --no-stub`, siehe Speicherhinweis):
  - `/tboot`: Long-Press zeigt „Protected“; in `/tboot` kein Paste.
  - Testordner anlegen ist nicht möglich → mit vorhandener Datei: Move nach `/`, zurück; dann
    `/maps/dark-matter-brown` löschen, Zähler läuft, kein Neustart (serielles Log ohne Reset).
  - Ordner mit >200 Einträgen zeigt `... and N more`.
- [ ] **Schritt 7:** CHANGELOG nicht anfassen (erst beim Release). Commit
  `SD browser: show all files, move and delete with confirmation; /tboot is protected`.
