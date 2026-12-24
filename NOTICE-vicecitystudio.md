# Vice City Studio notice

**Custom clothing in Modmee 0.40.0 is inspired by [Vice City Studio](https://github.com/DVS-code/Vice-City-Studio) by DVS-code.** Thank you to DVS-code for publishing the outfit editor and its garment pipeline under the GPL-3.0.

Reviewed revision: `a4d5a7ef85ecdc10bc4aae551194da0930841b69` (`docs/11-outfits.md`, `backend/src/garment.rs`, `backend/src/garment_source.rs`). Only those files were read. No Vice City Studio binaries, assets or scripts are included or run.

## What Modmee adapted

These parts of `backend/src/garment.rs` were ported to C++ and adapted to Modmee's clothing space (z up, the body facing −y). They live in `source/src/garment_studio/gs_fit.hpp` and `source/src/garment_studio/gs_colour.hpp`, which are marked GPL-3.0 with this attribution.

- Telling a bone's joint and side from its name (`joint`), including its test vectors.
- Mapping each bone's part of a rigged garment onto the body's joints (`ways`, `Way`), with the fallbacks along each limb.
- Per-triangle colour from the source texture at seven points (`colour_of`), splitting triangles over which the picture changes (`refine`), clustering colours in Oklab into at most eight regions and cleaning single-triangle islands (`seen`, `paint`).
- Marking each vertex's region in the second byte of its first colour as `4 × region + 2`.
- Weights from the nearest body points of the same limb (`weigh`), and the idea of a small downsampled picture for colour sampling (`garment_source.rs` `Picture`).

The F5 workflow follows the ideas in `docs/11-outfits.md`: pick a model file and its kind, leave out meshes such as a mannequin, then adjust size, width, depth, place and turn.

## What is different

- Vice City Studio replaces a game garment for everyone who wears it. Modmee never replaces a garment: it adds a **new** wardrobe piece (a copy of a donor catalogue entry under a new name) for the lead it was fitted to. The donor, other people wearing it and the game's files stay unchanged. No archive is edited.
- Modmee writes the garment into a kit of loose files with its existing additem codec (`tools/clothing/app/gta6imp`, now also in C++), binds it to a spare host slot and checks every file it wrote by reading it back.
- The fitting, colour and binding code runs in a hidden helper started from F5. There is no separate application.
- The file reader, image decoders, drawable codec, body model, clearance solver, preview and F5 pages are Modmee's own.

## Licences

Vice City Studio is distributed under the GNU General Public License version 3. The two adapted files are therefore GPL-3.0. Modmee as a whole is distributed under the GPL-3.0; see [LICENSE](LICENSE). The other Garment Studio files are GPL-3.0-or-later like the rest of Modmee.

F5 shows this credit under **Settings → Credits**.
