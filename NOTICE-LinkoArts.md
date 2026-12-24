# LinkoArts' build of Modmee

This is a modified build of **Modmee Character Editor** by Modmee
(https://github.com/Modmee/modmee-character-editor), version 0.42.4 (tag `v0.42.4`), released under the GNU General
Public License, version 3 or later (see `LICENSE`). Modmee's own notices (`NOTICE.md` and the `NOTICE-*.md` files beside
it, among them Z-ROX's) apply unchanged.

LinkoArts changed it on 15, 23, 24 and 25 December 2026 (branches `linkoarts-editor`, `two-windows` and `two-windows-players`). The changes, also under
GPL-3.0-or-later:

- `source/src/editapi.inc`, `source/src/core/editor_link.hpp` (new): the editor worked from outside. LinkoArts' own
  window (its menu, GPL-3.0) asks for pages, pieces and sliders, tries them on, keeps them, undoes them and moves the
  camera with JSON commands; they are carried out on Modmee's own tick by the functions its panel uses. The table is
  found through the process environment variable `MODMEE_EDITOR_API`. `tests/editor_link.cpp` tests the part that needs
  no game.
- `source/src/creator.inc`, `source/src/plugin.cpp`: Modmee's own panel, its key (F5), its pad combination and its
  pages in the trainer menu are off and no setting brings them back. Only the build made with `LINKOARTS_OWN_WINDOW` has
  that window, as Modmee made it, and there LinkoArts' server says to whom it opens. Players are not given that build.
- `source/src/thumbcap.cpp`: written anew. Pictures of pieces are no longer taken from the screen or the game's window;
  LinkoArts gives a part of its frame (`LARP_FRAME_API`), and without that there are none. `source/src/thumbs.inc`:
  pictures are taken only when the window asks.
- `source/src/edpeers.inc` (new), `source/src/skin.inc`, `source/src/haircol_game.inc`: the skin tone and the hair colour
  of other players' bodies, by the body and not by its model.
- `source/src/lookapi.inc` (new, 15 December): a way in for another mod to put a saved character on from the text of its
  file and to have the look on now written out in that text (`MODMEE_LOOK_API`, and the exports `modmee_wear_text`,
  `modmee_current_text`, `modmee_look_poll`). `cc_slot_load` puts a slot's file on through `cc_wear_path(file, label)`.
- `source/src/plugin.cpp` (24 December): a ped is its script thread's, whichever of the game's programs that thread runs
  (`in_owner_script`). `source/src/editapi.inc`: nothing is changed or saved while the editor's copy is let go of.
- `source/src/wear.inc`, `source/src/wear_ui.inc`, `source/src/wardrobe_backend_1021.inc`: a saved set goes on without the pieces the
  game refuses, and whose they are is looked for and called in.
- `source/src/old_look.inc` (new): a character kept by an older LinkoArts server made a whole text of a saved character.
- The build for players is made with `LINKOARTS_LEAN`: without imported garments and models, GTAFits and their helper programs, and
  without the anatomy part. Its sources (branch `two-windows-players`) have no switch that undresses the character
  (`naked.inc`, `anatomy.inc`, `bare.inc` are taken out).

`modmee.asi`, the loader, is built from Modmee's `source/src/loader.cpp` without a change.

The full source of this build is the source tree this file is in; a release has it as `modmee-linkoarts-source.zip`. This build is not made or endorsed by Modmee.
