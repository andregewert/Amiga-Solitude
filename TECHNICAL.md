# Technical notes

What spans several modules. Things that concern one module only are in its `@file` comment.

## Drawing and transparency

- The card set is loaded by `cardset.c` with picture.datatype in V43 mode (`PDTA_DestMode
  PMODE_V43`, `PDTA_Remap`, `PDTA_Screen`, friend bitmap), so the remapped bitmap matches the
  screen: planar on native screens, chunky on RTG. The datatype object stays alive as long as
  the set is used, because it owns the pens of the remapping.
- No mask plane is used. `BltMaskBitMapRastPort()` takes the mask modulo from the source
  bitmap, which does not fit interleaved or chunky bitmaps. Instead:
  - the transparent ends of the top and bottom rows of the first card are measured, and
    `cardset_draw()` blits each card in bands that leave them out (rounded corners);
  - the markers of row 4 are measured as rectangles of their opaque pixels (runs of a row,
    merged with equal runs below), and `cardset_draw_cell()` blits only those.
  - The original colours come from `PDTM_READPIXELARRAY` (RGB), independent of the remap.
    Only whole rows are read (left 0, full width): reading the marker cells alone failed on
    a native 8-colour screen (the markers were then blitted whole, with the transparent
    colour dithered to the screen's pens).
- Consequence: nothing of a card set depends on the table. The table is the table pen or a
  picture (`backdrop.c`, tool type `BACKDROP`), which `fill_table()` in `view.c` tiles from
  the top left corner of the buffer, so partial fills fit together. Code that draws a marker
  over something else than freshly filled table must fill the table below it first (the win
  animation does). A small picture is repeated into a tile of about 256 × 256 pixels, so a
  fill needs few blits.
- `view.c` draws into an off-screen friend bitmap with a layer (for clipping) and blits to
  a simple refresh window. Dragging uses a second buffer, see the `@file` comment of
  `view.c`.
- `view_redraw()` draws only the piles that changed since the last update (`struct
  DrawnPile` in `view.h`), under a clip region, and blits only those rectangles. Anything
  that changes what a pile looks like must therefore be part of `pile_state()`/
  `pile_changed()`, or force a full update with `drawn_valid = FALSE` (as a new card set,
  pen, back, rules, buffers and the win animation do). Code that draws into `work` itself
  must record the area in `overlay` or clear `drawn_valid`.

## Window size

- `layout_sizes()` gives the smallest size (smallest gaps, fans pushed together), the
  preferred size (full fans) and the largest useful width (gaps of half a card). The
  height is limited by the screen only: more height means longer fans.
- Cards are never scaled. `layout_arrange()` widens the gaps up to half a card and centres
  the rest, and pushes a fan together when it does not fit (`up[]`/`down[]` per pile).
- On a change of game or card set, `view_set_game()` first loosens the window limits, then
  calls `ChangeWindowBox()`; the real limits are set with the following `IDCMP_NEWSIZE`
  (`limits_pending`), because the old limits might not allow the new size.
- The status bar is part of the buffers: its height (screen font + 5) is added to the
  limits, the layout gets the table above it, and a clip region on the work layer keeps
  dragged cards off it. `view_status()` redraws only the bar.
- `view_fits()` estimates the borders before the window is open (title bar from the screen
  font, size gadget in the bottom border).

## Game options

- `[Option]` sections of a rule file are read by `rules_parse()` in a first pass; the
  choices taken come in as an array (from the tool types `OPTIONS.<game>`, collected into one list by `settings.c`, see
  `rules_choices_get()`/`rules_choices_put()`). The second pass applies the `Set` lines of
  those choices to each section before it is stored, so they win over the file and work
  with `Count`, `Rows` and `Deal`. `[Game]` and `[Score]` keys from `Set` are applied after the whole file.
- The engines never see options: a choice is just other rules. `main.c` reads the file
  again with the new choice (`select_option()`), checks that it fits and deals.
- The menu *Options* is built from the current rules, so `make_menu()` runs again on a
  change of game or choice (`rebuild_menu()`). After that the items of the menu selection
  being processed are freed; the loop over `NextSelect` stops (`menu_rebuilt`).

## Solvable game numbers

- The option *Solvable games only* takes new game numbers from lists made on the host:
  `tools/mksolvable.c` runs the solver (`src/solver.c`, best-first search over the moves of
  `game.c`) on the numbers 1, 2, 3 … of every rule file and every choice of options, until
  `SOLVE_TARGET` winnable ones are found. The lists are generated files in git
  (`solvable/<rules>.solvable`, format in the head of `mksolvable.c`); `make solvable`
  continues them, so a higher target only adds numbers.
- A list belongs to a `rules_fingerprint()`: the rule values that decide the deal and the
  moves, not the display or the points. Choices that differ only in scoring share a list;
  a changed rule file gets none (the menu item is ghosted) until `make solvable` runs again.
- **The deals must never change**: `game_deal()` (shuffle, warm-up, order of dealing) and the
  pile order of a rule file decide which cards a number gives. A change there makes every
  list wrong without the fingerprint noticing; then delete `solvable/` and run
  `make solvable` again (hours of CPU time).
- "Winnable" is for a player who can see the face-down cards (Klondike and friends). Numbers
  the solver left at its limit (`SOLVE_LIMIT` positions) count as not winnable, so the lists
  lean a little towards the easier deals.
- `mksolvable` stops a list after `SOLVE_TRIES` numbers per run, or when fewer than 1 % of
  the first 1000 are winnable (the solver is too weak there: Spider with four suits). Such
  a list is still written; Solitude ignores lists of fewer than 100 numbers (`MINCOUNT` in
  `solvable.c`), so the menu item is ghosted for them.
- `solvable.c` gives the numbers of a list in an order that visits each once before one
  comes again (index + step mod count, step coprime to count); where it stands is kept per
  fingerprint in `ENV:`/`ENVARC:Solitude.solvable`.
- On the Amiga the solver would be far too slow (about 100 positions a second on a 68030 at
  50 MHz, against 100,000 to 300,000 on a current PC), so it is not linked into Solitude.
