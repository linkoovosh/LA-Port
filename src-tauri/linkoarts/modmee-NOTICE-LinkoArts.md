# LinkoArts' build of Modmee

This is a modified build of **Modmee Character Editor** by Modmee
(https://github.com/Modmee/modmee-character-editor), version 0.35.2 (commit 744dc73), released under the
GNU General Public License, version 3 or later (see `LICENSE`). Modmee's own notices (`NOTICE.md`,
`NOTICE-Z-ROX.md`, `NOTICE-wardrobe.md`) apply unchanged.

LinkoArts changed it on 15 December 2026 (branch `linkoarts-look-api`). The changes, also under GPL-3.0-or-later:

- `source/src/lookapi.inc` (new): a way in for another mod. It can put a saved character on from the text of a
  saved character's file, and it can have the look on now written out in that text. Requests are queued and carried
  out on Modmee's own tick by the same path as Enter on «Saved characters». Another mod finds the table through the
  process environment variable `MODMEE_LOOK_API`. The DLL also exports `modmee_wear_text`, `modmee_current_text`
  and `modmee_look_poll`.
- `source/src/creator.inc`: `cc_slot_load` puts a slot's file on through the new `cc_wear_path(file, label)`, which
  does what it did before for any file.
- `source/src/plugin.cpp`: includes `lookapi.inc`, runs `lookapi::tick()` in `on_tick`, publishes the table in
  `core_init` and withdraws it in `core_shutdown`, and adds the three exports.

The full source of this build is in this folder (the branch's commits, or `linkoarts-look-api.patch` against
744dc73). LinkoArts' online (LinkoArts-build) uses the way in to wear a player's saved looks from its F10 menu.
This build is not made or endorsed by Modmee.
