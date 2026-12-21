# Solitude

Patiencen für die Workbench von AmigaOS 3.2. ([English](README.md))

![Screenshot unter AmigaOS](screenshot.png)

- 21 Spiele: Baker's Dozen, Beleaguered Castle, Canfield, Doppel-Klondike, Easthaven, Eight Off,
  Festung, FreeCell (auch Baker's Game), Gaps (Montana), Golf, Klondike (eine oder drei Karten),
  König Albert (auch Raglan), Pyramide, Scorpion, Seahaven Towers, Simple Simon, Spider und Spiderette (eine, zwei oder vier Farben),
  Streets and Alleys, Vierzig Räuber (auch Streets und Josephine), Yukon (auch Russian Solitaire und Alaska)
- Jede Variante ist eine kleine Textdatei in `Rules/`; neue Varianten brauchen keinen neuen Code
- Spieloptionen aus der Regeldatei im Menü *Optionen* (Klondike: eine oder drei Karten, Neugeben, was ein leerer Stapel nimmt, Punkte)
- Kartensätze sind einzelne Bilder in `Cards/`, geladen per Datatypes und an die Palette des
  Bildschirms angepasst; sechs Sätze liegen bei (HiRes für quadratische Pixel, LoRes für 640×256, Large und Classic für große RTG-Bildschirme, HiRes4 und LoRes4 in den vier Workbench-Farben für Bildschirme mit wenigen Farben), jeder mit sechs Rückseiten (*Karten → Rückseite*)
- Der Tisch ist eine Farbe oder ein gekacheltes Bild: Filz in Grün, Blau und Rot, Holz, Leinen, Schiefer und Marmor liegen in `Backdrops/` bei, jedes Datatypes-Bild lässt sich laden (*Projekt → Tischbild*)
- Fenster in der Größe veränderbar: mehr Platz heißt breitere Abstände und längere Fächer,
  die Karten werden nicht skaliert
- Ziehen und Ablegen mit Markierung des Ziels, Klick-Klick, Doppelklick legt auf die Ablage, Rückgängig und Wiederholen über bis zu 500 Züge
- Hinweis auf einen sinnvollen Zug; Meldung, wenn keiner mehr möglich ist
- Karten, die anderswo nicht mehr gebraucht werden, wandern von selbst auf die Ablage (*Projekt → Automatisch ablegen*)
- Nicht gezogene Karten fliegen an ihren Platz: Doppelklick, Klick-Klick, Hinweis, Talon, automatisches Ablegen, Rückgängig und Wiederholen (*Projekt → Züge animieren*)
- Ein gewonnenes Spiel endet mit einer von vier zufällig gewählten Animationen: springende Karten, Stern, Spirale, Fontäne (*Projekt → Gewinnanimation*, ein Klick bricht ab)
- Auf Wunsch Klänge beim Aufnehmen, Ablegen, Geben und Mischen der Karten und für ein gewonnenes Spiel (*Projekt → Klänge*, anfangs aus); kurze 8SVX-Samples in `Sounds/`, die sich durch eigene ersetzen lassen (8 Bit, unkomprimiert)
- Statistik je Spiel und Optionen: gespielt, gewonnen, Siege in Folge, beste Zeit und Punkte (*Projekt → Statistik…*, gespeichert in `ENVARC:Solitude.stats`)
- Bestenliste: die zehn besten Siege je Spiel und Optionen mit Name, Punkten, Zeit, Zügen, Datum und Spielnummer (*Projekt → Bestenliste…*, gespeichert in `ENVARC:Solitude.scores`)
- Talon und Abwurf deuten an, wie viele Karten sie enthalten
- Punkte aus der Regeldatei: Klondike mit Standard- oder Vegas-Wertung, Pyramide, Gaps
- Jedes Spiel hat eine Nummer von 1 bis 999999; *Projekt → Spielnummer…* gibt ein Spiel noch einmal oder eines, das jemand anders gespielt hat
- *Optionen → Nur lösbare Spiele* gibt nur Spiele, die sich gewinnen lassen: Tausende Nummern je Spiel und Wahl der Optionen, vorab von einem Löser auf dem PC gefunden (Listen in `Solvable/`); jede Nummer einer Liste kommt einmal, bevor sich eine wiederholt
- Statuszeile mit Spiel und Nummer, Zügen, verbleibendem Neugeben, Punkten und Spielzeit (pausiert, solange das Fenster inaktiv ist)
- Ikonifizieren (Gadget in der Titelleiste oder *Projekt → Ikonifizieren*, Amiga+I): Das Fenster wird zum Icon auf der Workbench, ein Doppelklick holt das Spiel zurück
- Anleitung als AmigaGuide auf Deutsch und Englisch (`Solitude.guide`): *Projekt → Hilfe…* oder die Help-Taste zeigen sie in MultiView
- Läuft auf jedem öffentlichen Bildschirm, auch RTG; Deutsch und Englisch

## Voraussetzungen

- AmigaOS 3.2 (bisher nur auf 3.2.3 getestet; theoretisch sollten auch OS 3.5 oder 3.9 funktionieren)
- Bildschirm mit mindestens 8 Farben (besser 16 oder mehr)

Solitude ist darauf ausgelegt, auf *echter* Hardware (nicht nur im Emulator) zu laufen. Getestete Konfigurationen:

- Amiga 1200 / TF1260 / P-Vision RTG
- Amiga 1200 / Warp1240 / RTG
- Amiga 1200 / Trinity 1260 / AGA
- Amiga 1200 / PiStorm32 lite + CM4 / RTG
- Amiga 2000 / TF536 (68030) / GBAPII++ RTG

## Bedienung

| Aktion | Wirkung |
|---|---|
| Karte ziehen | auf einen anderen Stapel legen (Klondike: auch eine Folge) |
| Klick, Klick | erste Karte wählen, dann den Zielstapel bzw. die Partnerkarte anklicken |
| Doppelklick | Klondike: auf die Ablage; Pyramide: König entfernen |
| Klick auf den Talon | Karten aufdecken bzw. den Abwurf zurücklegen (Gaps: neu mischen) |
| Gaps | Karte ziehen oder anklicken und dann die Lücke anklicken |
| Amiga+Z | Rückgängig |
| Amiga+Y | zurückgenommenen Zug wiederholen (bis zum nächsten Zug) |
| Help | die Anleitung (`Solitude.guide`) in MultiView |
| Amiga+H | Hinweis: markiert einen sinnvollen Zug (ein Klick auf den markierten Stapel führt ihn aus) oder den Talon |

## Tooltypes

| Tooltype | Bedeutung |
|---|---|
| `GAME=<Name>` | Spiel beim Start (Datei in `Rules/` ohne `.rules`), Vorgabe `Klondike` |
| `CARDS=<Name>` | Kartensatz (Datei in `Cards/` ohne Endung, oder ein vollständiger Pfad); ohne Angabe nach dem Bildschirm (`Classic` ab 1024×768, passt das Spiel nicht, `Large` und dann `HiRes`; `HiRes4` oder `LoRes4` bei 8 Farben oder weniger) |
| `TABLECOLOR=RRGGBB` | Farbe des Tisches (auch `#RRGGBB`, `$RRGGBB` oder drei Stellen `RGB`), Vorgabe `006A2A`; grau, wenn der Bildschirm keine ähnliche Farbe hat |
| `SELECTCOLOR=RRGGBB` | Farbe des Rahmens um die ausgewählte Karte (Schreibweisen wie `TABLECOLOR`), Vorgabe `0090FF` |
| `BACKDROP=<Name>` | Bild, gekachelt auf dem Tisch (Datei in `Backdrops/` ohne Endung, oder ein vollständiger Pfad), z. B. `Felt`; ohne Angabe die Tischfarbe |
| `AUTOPLAY=YES\|NO` | sichere Karten von selbst auf die Ablage legen, Vorgabe `YES` |
| `ANIMATION=YES\|NO` | Gewinnanimation, Vorgabe `YES` |
| `ANIMATEMOVES=YES\|NO` | Züge animieren, Vorgabe `YES` |
| `SOUND=YES\|NO` | Klänge, Vorgabe `NO` |
| `SOLVABLE=YES\|NO` | nur lösbare Spiele, Vorgabe `NO` |
| `BACK=<n>` | Kartenrückseite, gezählt ab 1, Vorgabe `1` |
| `PUBSCREEN=<Name>` | öffentlicher Bildschirm, Vorgabe der Standard-Bildschirm |
| `LEFT=`, `TOP=` | Fensterposition |
| `WIDTH=`, `HEIGHT=` | Größe der Spielfläche (Fensterinneres), innerhalb der Grenzen des Spiels |
| `OPTIONS.<Spiel>=` | gewählte Spieloptionen, z. B. `OPTIONS.Klondike=2,1,1` (ab 1 gezählt, in der Reihenfolge des Menüs) |

*Projekt → Tischfarbe…* und *Projekt → Rahmenfarbe…* wählen die Farben von Tisch und Auswahlrahmen mit Reglern, *Karten → Kartensatz laden…* einen
Kartensatz auch außerhalb von `Cards/`. *Projekt → Tischbild* kachelt ein Bild aus `Backdrops/` oder, mit *Bild laden…*, ein beliebiges anderes auf den Tisch
(*Keins* holt die Farbe zurück). *Projekt → Einstellungen speichern* schreibt Spiel, Kartensatz, Tischfarbe und -bild, Rahmenfarbe, automatisches Ablegen, Klänge, nur lösbare Spiele, Spieloptionen, Fensterposition und -größe ins Icon.
Aus der Shell: `Solitude [GAME] [CARDS=<Name>] [PUBSCREEN=<Name>]`.

## Regeldateien

Eine Regeldatei hat einen Abschnitt `[Game]` und je Stapel(-gruppe) einen Abschnitt, dessen
Name der Stapeltyp ist: `[Stock]`, `[Waste]`, `[Foundation]`, `[Tableau]`, `[Cell]`,
`[Pyramid]`, `[Grid]`. Positionen in Rastereinheiten (Karte plus Abstand), halbe Werte
erlaubt. Kommentare beginnen mit `;`. Beispiele in `Rules/`.

| `[Game]` | Werte |
|---|---|
| `Name`, `Name.<Sprache>` | angezeigter Name; `Name.deutsch` gilt bei deutschem Katalog |
| `Engine` | `Tableau` (Bauen, Ablage), `Pairs` (Paare mit fester Summe), `Gaps` (Lücken im Raster) |
| `Decks` | `1` oder `2` |
| `Suits` | Farben im Spiel: `4`, `2` (Pik, Herz) oder `1` (Pik); die Decks werden damit aufgefüllt |
| `Sum` | Pairs: Summe eines Paars (Vorgabe 13) |
| `Remove`, `First` | Gaps: nach dem Geben entfernter Rang (`A`), Rang der ersten Spalte (`2`) |
| `AutoFill` | Gaps: Klick auf Lücke oder Karte zieht sofort (`yes`/`no`, Vorgabe `no`) |
| `Win` | `Foundations`, `Pyramid`, `All`, `Gaps`, `Tableau` (die Tableau-Stapel leer, Golf); Vorgabe nach Engine |

| `[Score]` | Werte |
|---|---|
| `Von>Nach` | Punkte für einen Zug zwischen Stapeltypen (Abschnittsnamen), z. B. `Waste>Tableau = 5`, `Grid>Grid = -1`; `*` für jeden Typ, spätere Zeilen gewinnen; Pairs: je Karte |
| `Start`, `Flip`, `Redeal`, `Undo`, `Win` | Punkte beim Geben, für das Aufdecken einer Karte, das Zurücklegen des Abwurfs (oder Neumischen), ein Rückgängig (Wiederholen erstattet sie nicht), den Gewinn |
| `Min` | niedrigster Punktestand (`none`: keine Grenze) |
| `Enabled` | `no` schaltet die Punkte ab (für eine Option) |

| `[Option]` | Werte |
|---|---|
| `Name`, `Name.<Sprache>` | Name der Option im Menü |
| `Choice`, `Choice.<Sprache>` | beginnt eine Auswahl; die erste ist die Vorgabe |
| `Set` | `Abschnitt.Schlüssel = Wert`, gilt für jeden Abschnitt dieses Typs (oder `[Game]`, `[Score]`), wenn die Auswahl gilt |

| Stapel | Werte |
|---|---|
| `Position` | `x,y` |
| `Count`, `Step` | mehrere Stapel nebeneinander, Abstand `dx,dy` (Vorgabe `1,0`) |
| `Rows`, `Columns` | Pyramide: Reihen; Raster: Reihen und Spalten |
| `Deal` | `rest`, `up`, `down` oder Liste wie `0+1 down, 1 up` (je Stapel eine verdeckte Karte mehr) |
| `DealMax` | höchstens so viele Karten auf einen Stapel des Abschnitts, offene Karten fallen zuerst weg (Raglan: `7`) |
| `Fan`, `Show` | `None`, `Down`, `Right`; bei `Right` Zahl der gefächerten Karten |
| `Stack` | Höhe eines nicht nach unten gefächerten Stapels andeuten: eine Kartenkante je so viele Karten (höchstens drei) |
| `Build` | `None`, `Down`, `Up`, `UpDown`, `Any` |
| `Suit` | `Any`, `Same`, `Alternate`, `Different` |
| `MoveSuit` | Farbregel einer als Ganzes bewegten Folge, wenn sie von `Suit` abweicht (Spider: `Same`) |
| `Base` | Karte für einen leeren Stapel: `Any`, `None`, `A` … `K`, `First` (Rang der ersten auf eine Ablage gegebenen Karte, Canfield) |
| `Wrap` | das Bauen geht vom König zum Ass weiter und zurück (`yes`/`no`) |
| `Move` | `None`, `Top`, `Sequence`, `Any`, `Limited` (Folge, so lang es freie Zellen und leere Stapel erlauben, FreeCell) |
| `Max`, `AutoFlip` | höchste Kartenzahl; oberste verdeckte Karte aufdecken (`yes`/`no`) |
| `Draw`, `Redeals` | Talon: Karten je Klick; wie oft der Abwurf zurück darf (`unlimited`) |
| `DealToEmpty` | Talon ohne Abwurf, der jedem Tableau-Stapel eine Karte gibt: auch, wenn ein Stapel leer ist (`yes`/`no`, Vorgabe `yes`) |
| `Runs` | Ablage: nimmt nur vollständige Folgen vom König bis zum Ass in einer Farbe, von selbst (`yes`/`no`) |
| `DealTo` | Talon: `Auto` (der Abwurf, ohne ihn das Tableau) oder `Foundation` (Golf) |
| `Start` | eine Karte dieses Rangs kommt vor dem Geben aus dem Spiel auf den Stapel (Beleaguered Castle: `A`) |
| `Bottom` | Karten dieses Rangs kommen nach dem Geben nach unten in den Stapel (Baker's Dozen: `K`) |

## Kartensätze

Ein Kartensatz ist ein Bild (beliebiges Datatypes-Format) mit 13 Spalten und 5 Zeilen; die
Kartengröße ergibt sich aus der Bildgröße. Zeilen 0–3: Kreuz, Karo, Herz, Pik von Ass bis
König; Zeile 4: Rückseite, leerer Platz, Ablage, Talon (neu geben), Talon (leer), danach bis zu
acht weitere Rückseiten in den Spalten 5–12 (ein leeres Feld beendet sie). Die Farbe des
Pixels oben links ist transparent.

## Bauen

Mit bebbos amiga-gcc unter `/opt/amiga`:

```
git submodule update --init
make            # bin/ mit Programm, Icon, Regeln, Kartensätzen, Klängen, Katalogen
make check      # Host-Test der Spiellogik
make cards      # Kartensätze neu zeichnen (Python)
make classic    # Classic aus Byron Knolls SVGs bauen (Download, rsvg-convert, Pillow)
make sounds     # Klänge neu erzeugen (Python)
make dist       # Aminet-Archiv dist/Solitude.lha
```

## Autor

**André Gewert**  
Elisenstraße 4  
23554 Lübeck  
[agewert@ubergeek.de](mailto:agewert@ubergeek.de) · [www.ubergeek.de](https://www.ubergeek.de)

Wer sich bedanken oder mich unterstützen möchte, schickt mir bitte eine Postkarte an die
genannte Adresse.

Der Code wurde weitgehend mit [Claude Code](https://claude.com/claude-code) (Anthropic)
geschrieben. Konzept, Entscheidungen und Tests auf dem Amiga: André Gewert.

## Lizenz

MIT, © 2026 André Gewert. Siehe `LICENSE`.

Der Kartensatz Classic entsteht aus den gemeinfreien
[Vector Playing Cards](https://github.com/notpeter/Vector-Playing-Cards) von Byron Knoll.

Die Workbench-Icons stammen von [Martin „Mason“ Merz](http://masonicons.info/) und werden mit seiner
freundlichen Genehmigung verwendet. Das Archiv enthält auch klassische Vierfarb-Icons: `Icons/UseClassicIcons`
kopiert sie über die anderen (`UseMasonIcons` zurück); dabei wird auch das Programm-Icon ersetzt, darin
gespeicherte Einstellungen gehen verloren.
