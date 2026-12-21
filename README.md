# Solitude

Solitaire games for the Workbench of AmigaOS 3.2. ([Deutsch](README.de.md))

![Screenshot on AmigaOS](screenshot.png)

- 21 games: Baker's Dozen, Beleaguered Castle, Canfield, Double Klondike, Easthaven, Eight Off,
  FreeCell (also Baker's Game), Forty Thieves (also Streets and Josephine), Fortress, Gaps (Montana),
  Golf, King Albert (also Raglan), Klondike (one or three cards), Pyramid, Scorpion, Seahaven Towers, Simple Simon,
  Spider and Spiderette (one, two or four suits), Streets and Alleys, Yukon (also Russian Solitaire and Alaska)
- Every variant is a small text file in `Rules/`; new variants need no new code
- Game options from the rule file in the menu *Options* (Klondike: one or three cards, redeals, what an empty pile takes, scoring)
- Card sets are single pictures in `Cards/`, loaded with datatypes and remapped to the
  screen's palette; six sets come along (HiRes for square pixels, LoRes for 640×256, Large and Classic for big RTG screens, HiRes4 and LoRes4 in the four Workbench colours for screens with few colours), each with six card backs (*Cards → Card back*)
- The table is a colour or a tiled picture: felt in green, blue and red, wood, linen, slate and marble come along in `Backdrops/`, any datatypes picture can be loaded (*Project → Table picture*)
- Resizable window: more room means wider gaps and longer fans, the cards are not scaled
- Drag and drop with the target marked, click-click, double click to the foundation, undo and redo of up to 500 moves
- Hint for a useful move; a message when none is left
- Cards that are no longer needed elsewhere go to the foundations by themselves (*Project → Auto-move to foundations*)
- Cards that are not dragged fly to their place: double click, click-click, hint, stock, auto-move, undo and redo (*Project → Animated moves*)
- A won game ends with one of four animations taken by chance: cards bouncing off the table, a star, a spiral, a fountain (*Project → Win animation*, a click stops it)
- Optional sound effects when cards are taken, put down, dealt and shuffled, and for a won game (*Project → Sound effects*, off by default); short 8SVX samples in `Sounds/` that may be replaced by your own (8 bit, uncompressed)
- Statistics per game and options: games played and won, wins in a row, best time and points (*Project → Statistics…*, kept in `ENVARC:Solitude.stats`)
- High scores: the ten best wins per game and options with name, points, time, moves, date and game number (*Project → High scores…*, kept in `ENVARC:Solitude.scores`)
- Stock and waste show roughly how many cards they hold
- Points from the rule file: Klondike standard or Vegas scoring, Pyramid, Gaps
- Every deal has a number from 1 to 999999; *Project → Game number…* deals a game again or one somebody else played
- *Options → Solvable games only* deals only games that can be won: thousands of numbers per game and choice of options, found beforehand by a solver on the PC (lists in `Solvable/`); every number of a list comes once before one comes again
- Status bar with game and number, moves, redeals left, points and time played (pauses while the window is inactive)
- Iconify (gadget in the title bar or *Project → Iconify*, Amiga+I): the window becomes an icon on the Workbench, a double click brings the game back
- Help as an AmigaGuide in English and German (`Solitude.guide`): *Project → Help…* or the Help key show it in MultiView
- Runs on any public screen, RTG included; English and German

## Requirements

- AmigaOS 3.2 (so far only tested on 3.2.3; OS 3.5 or 3.9 should work in theory)
- A screen with at least 8 colours (16 or more look better)

Solitude is made to run on *real* hardware, not only in an emulator. Tested configurations:

- Amiga 1200 / TF1260 / P-Vision RTG
- Amiga 1200 / Warp1240 / RTG
- Amiga 1200 / Trinity 1260 / AGA
- Amiga 1200 / PiStorm32 lite + CM4 / RTG
- Amiga 2000 / TF536 (68030) / GBAPII++ RTG

## Playing

| Action | Effect |
|---|---|
| Drag a card | put it on another pile (Klondike: a sequence too) |
| Click, click | select a card, then click the target pile or the partner card |
| Double click | Klondike: to the foundation; Pyramid: remove a king |
| Click the stock | turn cards or turn the waste over (Gaps: reshuffle) |
| Gaps | drag the card, or click it and then the gap |
| Amiga+Z | undo |
| Amiga+Y | redo a move taken back (until the next move) |
| Help | the guide (`Solitude.guide`) in MultiView |
| Amiga+H | hint: marks a useful move (a click on the marked pile makes it) or the stock |

## Tool types

| Tool type | Meaning |
|---|---|
| `GAME=<name>` | game at start (file in `Rules/` without `.rules`), default `Klondike` |
| `CARDS=<name>` | card set (file in `Cards/` without extension, or a full path); chosen by the screen if not set (`Classic` from 1024×768, or `Large` and then `HiRes` if the game does not fit; `HiRes4` or `LoRes4` on screens with 8 colours or fewer) |
| `TABLECOLOR=RRGGBB` | colour of the table (also `#RRGGBB`, `$RRGGBB` or three digits `RGB`), default `006A2A`; grey if the screen has no similar colour |
| `SELECTCOLOR=RRGGBB` | colour of the frame around the selected card (written like `TABLECOLOR`), default `0090FF` |
| `BACKDROP=<name>` | picture tiled on the table (file in `Backdrops/` without extension, or a full path), e.g. `Felt`; the table colour if not set |
| `AUTOPLAY=YES\|NO` | move safe cards to the foundations by themselves, default `YES` |
| `ANIMATION=YES\|NO` | win animation, default `YES` |
| `ANIMATEMOVES=YES\|NO` | animated moves, default `YES` |
| `SOUND=YES\|NO` | sound effects, default `NO` |
| `SOLVABLE=YES\|NO` | solvable games only, default `NO` |
| `BACK=<n>` | card back, counted from 1, default `1` |
| `PUBSCREEN=<name>` | public screen, default the default one |
| `LEFT=`, `TOP=` | window position |
| `WIDTH=`, `HEIGHT=` | size of the table (inside of the window), within the limits of the game |
| `OPTIONS.<game>=` | choices of the game options, e.g. `OPTIONS.Klondike=2,1,1` (counted from 1, in the order of the menu) |

*Project → Table colour…* and *Project → Selection colour…* pick the colours of the table and the selection frame with sliders, *Cards → Load card set…* a card
set also outside `Cards/`. *Project → Table picture* tiles a picture of `Backdrops/` or, with *Load picture…*, any other on the table
(*None* brings the colour back). *Project → Save settings* writes game, card set, table colour and picture, selection colour, auto-move, sound effects, solvable games only, game options, window position and size into the icon.
From the Shell: `Solitude [GAME] [CARDS=<name>] [PUBSCREEN=<name>]`.

## Rule files

A rule file has a `[Game]` section and one section per pile (or group of piles), named
after the pile type: `[Stock]`, `[Waste]`, `[Foundation]`, `[Tableau]`, `[Cell]`,
`[Pyramid]`, `[Grid]`. Positions are grid units (a card plus the gap), halves allowed.
Comments start with `;`. See `Rules/` for examples.

| `[Game]` | Values |
|---|---|
| `Name`, `Name.<language>` | name shown; `Name.deutsch` is used with the German catalog |
| `Engine` | `Tableau` (building, foundations), `Pairs` (pairs with a fixed sum), `Gaps` (gaps in a grid) |
| `Decks` | `1` or `2` |
| `Suits` | suits in play: `4`, `2` (spades, hearts) or `1` (spades); the decks are filled up with them |
| `Sum` | Pairs: sum of a pair (default 13) |
| `Remove`, `First` | Gaps: rank removed after the deal (`A`), rank of the first column (`2`) |
| `AutoFill` | Gaps: a click on a gap or card moves at once (`yes`/`no`, default `no`) |
| `Win` | `Foundations`, `Pyramid`, `All`, `Gaps`, `Tableau` (the tableau piles empty, Golf); default by engine |

| `[Score]` | Values |
|---|---|
| `From>To` | points for a move between pile types (section names), e.g. `Waste>Tableau = 5`, `Grid>Grid = -1`; `*` for any type, later lines win; Pairs: per card |
| `Start`, `Flip`, `Redeal`, `Undo`, `Win` | points at the deal, for turning a card up, turning the waste over (or reshuffling), an undo (a redo keeps them), the win |
| `Min` | lowest score (`none`: no limit) |
| `Enabled` | `no` turns the points off (for an option) |

| `[Option]` | Values |
|---|---|
| `Name`, `Name.<language>` | name of the option in the menu |
| `Choice`, `Choice.<language>` | starts a choice; the first one is the default |
| `Set` | `Section.Key = Value`, applied to every section of that type (or `[Game]`, `[Score]`) when the choice is taken |

| Pile | Values |
|---|---|
| `Position` | `x,y` |
| `Count`, `Step` | several piles in a row, distance `dx,dy` (default `1,0`) |
| `Rows`, `Columns` | pyramid: rows; grid: rows and columns |
| `Deal` | `rest`, `up`, `down` or a list like `0+1 down, 1 up` (one face-down card more per pile) |
| `DealMax` | most cards dealt to one pile of the section, face-up cards left out first (Raglan: `7`) |
| `Fan`, `Show` | `None`, `Down`, `Right`; with `Right` the number of cards spread |
| `Stack` | show the height of a pile that is not fanned down: a card edge per this many cards (at most three) |
| `Build` | `None`, `Down`, `Up`, `UpDown`, `Any` |
| `Suit` | `Any`, `Same`, `Alternate`, `Different` |
| `MoveSuit` | suit rule of a sequence moved as a whole, if it differs from `Suit` (Spider: `Same`) |
| `Base` | card for an empty pile: `Any`, `None`, `A` … `K`, `First` (the rank of the first card dealt to a foundation, Canfield) |
| `Wrap` | building goes on from king to ace and back (`yes`/`no`) |
| `Move` | `None`, `Top`, `Sequence`, `Any`, `Limited` (a sequence as long as free cells and empty piles allow, FreeCell) |
| `Max`, `AutoFlip` | most cards; turn up a face-down top card (`yes`/`no`) |
| `Draw`, `Redeals` | stock: cards per click; how often the waste may go back (`unlimited`) |
| `DealToEmpty` | stock without waste, which deals one card to every tableau pile: also while a pile is empty (`yes`/`no`, default `yes`) |
| `Runs` | foundation: takes only complete runs from king to ace in one suit, by itself (`yes`/`no`) |
| `DealTo` | stock: `Auto` (the waste, without one the tableau) or `Foundation` (Golf) |
| `Start` | a card of this rank is taken from the deck onto the pile before dealing (Beleaguered Castle: `A`) |
| `Bottom` | cards of this rank go to the bottom of the pile after dealing (Baker's Dozen: `K`) |

## Card sets

A card set is a picture (any datatypes format) with 13 columns and 5 rows; the card size
follows from the picture size. Rows 0–3: clubs, diamonds, hearts, spades from ace to king;
row 4: back, empty place, foundation, stock (redeal), stock (empty), then up to eight more
backs in columns 5–12 (an empty cell ends them). The colour of the top left pixel is
transparent.

## Building

With bebbo's amiga-gcc in `/opt/amiga`:

```
git submodule update --init
make            # bin/ with program, icon, rules, card sets, sounds, catalogs
make check      # host test of the game logic
make cards      # draw the card sets again (Python)
make classic    # build Classic from Byron Knoll's SVGs (download, rsvg-convert, Pillow)
make sounds     # synthesise the sound effects again (Python)
make dist       # Aminet archive dist/Solitude.lha
```

## Author

**André Gewert**  
Elisenstraße 4  
23554 Lübeck, Germany  
[agewert@ubergeek.de](mailto:agewert@ubergeek.de) · [www.ubergeek.de](https://www.ubergeek.de)

If you like this software and want to say thank you or support me, please send a postcard
to the address above.

Most of the code was written with [Claude Code](https://claude.com/claude-code) (Anthropic).
Concept, decisions and tests on the Amiga: André Gewert.

## License

MIT, © 2026 André Gewert. See `LICENSE`.

The card set Classic is made from the public domain
[vector playing cards](https://github.com/notpeter/Vector-Playing-Cards) by Byron Knoll.

The Workbench icons are by [Martin "Mason" Merz](http://masonicons.info/), used with his kind
permission. The archive also has a set of classic four-colour icons: `Icons/UseClassicIcons` copies it over
(and `UseMasonIcons` back); the program icon is replaced too, settings saved in it are lost.
