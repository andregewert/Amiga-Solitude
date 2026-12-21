# Solitude (Repository Amiga-Solitaire) – Hinweise für Claude

Patiencen (Klondike, Pyramide, Gaps …) für die Workbench von AmigaOS 3.2, cross-kompiliert mit
bebbos amiga-gcc. Kein ReAction: ein Intuition-Fenster, in das direkt gezeichnet wird, Menüs
mit gadtools. Überblick, Tooltypes und Format der Regeldateien in `README.de.md`.

Gemeinsame Regeln aller Amiga-Projekte (Zeichensatz, Bauen, Testen, Versionen, Aminet-Paket,
Icons) kommen aus dem Submodule `amiga-devkit`:

@amiga-devkit/docs/Amiga-Regeln.md

Regeln für Dokumentationskommentare (Doxygen, `make docs`):

@amiga-devkit/docs/Dokumentation.md

## Aufbau

| Datei | Inhalt |
|---|---|
| `src/rules.c/.h` | portabel: Parser der Regeldateien (`[Game]`, `[Score]` + Stapel-Abschnitte, `[Option]` in einem ersten Durchgang), erweitert `Count`/`Rows`/`Columns` zu einzelnen Stapeln; Liste der Auswahl für die Tooltypes `OPTIONS.<Spiel>` |
| `src/game.c/.h` | portabel: Geben, Züge, Undo (Schnappschüsse), Punkte, Gewinnprüfung; die drei Engines Tableau, Pairs, Gaps |
| `src/layout.c/.h` | portabel: Raster (halbe Einheiten) → Pixel, Mindest-/Wunschgröße, Fächer stauchen, Treffertest, Ablageziel |
| `src/cardset.c/.h` | Kartensatz per picture.datatype (V43-Modus, Remap auf den Screen), Transparenz ohne Maske |
| `src/view.c/.h` | Fenster, Offscreen-Puffer mit Layern (Clipping), Statuszeile, Zeichnen, Maus (Ziehen, Klick-Klick, Doppelklick) |
| `src/backdrop.c/.h` | Tischbild per picture.datatype (V43-Modus, Remap), kleine Bilder zu einer Kachel von etwa 256 × 256 vervielfacht, `backdrop_fill()` kachelt ab (0, 0) des Puffers; Menü *Projekt → Tischbild*, `BACKDROP` |
| `src/colorwin.c/.h` | Fenster „Tischfarbe“ (GadTools: drei Regler, Vorschau), blockiert das Spielfenster und bedient dessen Refresh (`view_service()`) |
| `src/numberwin.c/.h` | Fenster „Spielnummer“ (GadTools: Zahlenfeld, OK/Abbrechen), gebaut wie `colorwin`; die Nummer ist der Seed von `game_deal()` |
| `src/main.c` | Start, Tooltypes/Argumente, Menüs, Verzeichnis-Scan von `Rules/` und `Cards/`, Kartensatz per ASL, Tischfarbe übernehmen, Event-Schleife |
| `src/help.c/.h` | Hilfe: startet `MultiView` abgekoppelt (`SystemTags()`, `SYS_Asynch`, Befehlspfad der Workbench per `NP_Path` wie in TinyDev) mit `Solitude.guide` neben dem Programm (Hauptseite, MultiView 3.2 kennt kein NODE); Menü *Hilfe…* und Help-Taste |
| `guide/Solitude.guide` | zweisprachige AmigaGuide-Anleitung (ISO-8859-1, von Hand geschrieben), `make` kopiert sie nach `bin/`; je Spiel ein Knoten `en_<Regeldatei>`/`de_<Regeldatei>`. Neue Spiele, Optionen, Menüpunkte, Tooltypes und Regel-Schlüssel auch hier eintragen; `$VER` folgt dem Release |
| `src/sound.c/.h` | Klänge (optional, Menü *Projekt → Klänge*, `SOUND`): 8SVX aus `PROGDIR:Sounds` ganz ins Chip-RAM, ein Paula-Kanal per `audio.device` mit niedriger Priorität (`ADIOF_NOWAIT`, gestohlen → beim nächsten Klang neu belegen), `BeginIO()` statt `SendIO()` (sonst fehlt `ADIOF_PERVOL`); welcher Klang zu einem Zug gehört, entscheidet `change_sound()` in `view.c` |
| `src/solvable.c/.h` | Option *Optionen → Nur lösbare Spiele* (`SOLVABLE`): Liste lösbarer Spielnummern aus `PROGDIR:Solvable/<Regeldatei>.solvable` passend zu `rules_fingerprint()`, Reihenfolge ohne Wiederholung, Stand in `ENV:`/`ENVARC:Solitude.solvable` |
| `src/solver.c/.h` | portabel, nur Host: Löser (Bestensuche über die Züge von `game.c`, kennt die verdeckten Karten); für das Amiga zu langsam (rund 100 Stellungen/s auf 68030/50) |
| `tools/mksolvable.c`, `solvable/*.solvable` | Host-Werkzeug (Threads, fortsetzbar): `make solvable` sucht je Regeldatei und Fingerabdruck der Optionen bis `SOLVE_TARGET` lösbare Nummern; Listen **erzeugt** und eingecheckt, `make` kopiert sie nach `bin/Solvable/`; `make solvebench` misst den Löser (`test/solvebench.c`) |
| `src/settings.c/.h` | Tooltypes des Programm-Icons lesen und schreiben |
| `src/stats.c/.h` | Statistik je Spiel und Optionen (Schlüssel `Klondike:2,1,1,1`), Textdatei in `ENV:`/`ENVARC:Solitude.stats`, nach jedem gezählten Spiel geschrieben |
| `src/scores.c/.h` | portabel: Bestenliste eines Spiels (10 Einträge: Punkte, Zeit, Züge), Einordnen, Textform der Datei |
| `src/scorefile.c/.h` | Bestenlisten in `ENV:`/`ENVARC:Solitude.scores` (Schlüssel wie Statistik); Speichern übernimmt die Zeilen der anderen Spiele |
| `src/scorewin.c/.h` | Fenster für den Namen (GadTools, gebaut wie `numberwin`) und die Liste als Tafel im Spielfenster (in `work` gezeichnet, Fläche als `v->overlay` vermerkt, eigene Nachrichtenschleife) |
| `src/locale.c` | Kataloge, `S()`, `str_format()` (ohne stdio) |
| `src/strings.h` | **erzeugt** aus `catalogs/Solitude.cd` (`catcomp.py`), eingecheckt |
| `rules/*.rules` | die Spielvarianten; `make` kopiert sie nach `bin/Rules/` |
| `cards/*.iff` | Kartensätze, **erzeugt** von `tools/mkcards.py` (`make cards`; `HiRes4`/`LoRes4` in den vier Workbench-Farben über `use_four_colours()`, von `default_cards()` bei höchstens 8 Farben gewählt), eingecheckt; `make` kopiert sie nach `bin/Cards/` |
| `sounds/*.8svx` | Klänge, **erzeugt** von `tools/mksounds.py` (`make sounds`, synthetisch, fester Seed, WAV-Kopien in `build/sounds/`), eingecheckt; `make` kopiert sie nach `bin/Sounds/` |
| `backdrops/*.iff` | Tischbilder, **erzeugt** von `tools/mkbackdrop.py` (`make backdrops`: Filz in Grün/Blau/Rot, Holz, Leinen, Schiefer, Marmor; nahtlose Kacheln 128 × 128 in 16 Farben, fester Seed je Bild, PNG-Vorschau in `build/backdrops/`), eingecheckt; `make` kopiert sie nach `bin/Backdrops/` |
| `tools/importcards.py` | baut `cards/Classic.iff` (80 × 116) aus Byron Knolls gemeinfreien SVGs (`make classic`: Download nach `build/knoll/`, rsvg-convert, Pillow); Rahmen, Rückseite und Marker aus `mkcards.py` |
| `masonicons/` | Icons von Martin „Mason“ Merz (GlowIcons mit planarem Bild, fertige Dateien aus `~/Dokumente/Mason`, nicht MIT): `Solitude.info` = Paket-Schublade, darunter `Solitude/` im Aufbau des Archivs (jedes Icon dort, wo seine Datei liegt). Nicht mit Icons aus `amigaicons.py` mischen; Rules/Cards/Sounds/Backdrops/Catalogs/deutsch tragen Masons leere Schublade (`Masonicons/Masonicons/C.info`, Position entfernt) |
| `tools/mkicon.py` | Programm-Icon: Vorgabe Masons Bild mit unseren Tooltypes (`with_tooltypes()` tauscht nur die Tooltypes), `--classic` das eigene klassische (4 Farben, Motiv `cards`: drei aufgefächerte Karten); alle Tooltypes mit Vorgabe in Klammern (`TOOLTYPES`, bei neuen Tooltypes ergänzen), `--preview` schreibt ein PNG des klassischen |
| `package/Solitude.readme`, `tools/mkdist.py` | Aminet-Readme (englisch/deutsch, knapp); `make dist` baut `dist/Solitude.lha` (Programm mit Rules/Cards/Sounds/Backdrops/Catalogs, Docs, Source mit Devkit, Icons: Mason-Satz neben den Dateien, beide Sätze (`mkdist.py` prüft, dass sie dieselben Dateien abdecken) in `Icons/Mason` und `Icons/Classic` mit Skripten `Use<Satz>Icons`; das Programm-Icon schreibt `mkicon.py` frisch mit allen Tooltypes in Klammern, denn `bin/Solitude.info` trägt oft die Einstellungen eines Testlaufs) |
| `test/hosttest.c` | Host-Test (ASan/UBSan) von rules/game/layout: Geben, Einzelfälle, 200 Zufallsspiele je Variante mit Undo-Prüfung |

## Regeln

- `rules.c`, `game.c`, `layout.c`, `scores.c` bleiben reines ANSI-C ohne Amiga-Header (Host-Test).
  Neue Spiellogik dort und in `test/hosttest.c` prüfen.
- Neue Regel-Schlüssel: Feld in `struct PileRule`/`struct Rules`, Vorgabe in
  `section_default()`, Auswertung in `pile_key()`/`game_key()`, Tabelle in beiden READMEs.
- Neue Engine-Logik gehört in `game_can_drag()`, `game_can_drop()`, `game_move()`,
  `game_click()`/`game_dblclick()`, `game_won()` und für Hinweise in `useful()`/`stock_helps()`
  (hinter `game_hint()`); die Oberfläche fragt nur diese Funktionen.
- Kartensatz-Raster: 13 × 5, Zeile 4 = Rückseite, Marker und ab Spalte 5 weitere Rückseiten
  (`CS_...`, `CS_BACKCOL()` in `cardset.h`, `BACKS` in `mkcards.py`), Farbe
  des Pixels oben links ist transparent. Bei Änderungen `tools/mkcards.py` und den Kopf von
  `cardset.c` gemeinsam anpassen.

## Technical notes

`TECHNICAL.md` (englisch) hält, was mehrere Module betrifft; es wird nicht mit `@` geladen.
Vor Änderungen am Zeichnen, an der Transparenz der Karten oder an der Fenstergröße
„Drawing and transparency“ bzw. „Window size“ lesen, vor Änderungen an Optionen oder Menüs
„Game options“, vor Änderungen an `game_deal()`, an der Reihenfolge der Stapel in
Regeldateien oder am Löser „Solvable game numbers“ (die Listen lösbarer Nummern hängen davon ab).
