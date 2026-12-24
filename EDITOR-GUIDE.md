# Modmee 0.42.4 editor guide

**Thank you to [worldsmith by worldsmithh](https://git.gtahub.st/WorldSmith/WorldSmithTrainerVI) and the WorldSmith contributors.** Their camera and distance targeting, tracking of displaced clothing, multilingual search, numeric entry and step controls, regional shape weighting and checks for module dependencies and exports inspired all six changes. Modmee implements these methods with its own editor, actor checks and packaging tools. No WorldSmith artwork or binaries are included.

Open **F5 → Settings → Credits** to see the credit in the editor. The [full notice](https://github.com/Modmee/modmee-character-editor/blob/v0.42.4/NOTICE-worldsmith.md) is also in `Licenses/NOTICE-worldsmith.md` in the Universal ZIP. Modmee retains the research credits for **KLVS and Z-ROX**. The importers for characters and clothes build on **[VicePeds](https://github.com/FrosttysBots/VicePeds) by FrosttysBots** (MIT, `Licenses/NOTICE-vicepeds.md`).

**LMB performance warning.** Installing or repairing on supported LMB setups disables the bundled lock, job queue and frame heap optimizations for **every launch from the selected folder** until reverted. Setup may also disable conflicting recomp sync. FPS may drop. This release has no FPS fix or live performance results.

## Models

Use **F5 → Models** for a playable character or a wearable mesh. **Import local file** and public Sketchfab search work without an account. Review credits, permissions and capacity on the result. A slot is replaced only when you choose **Replace** at 8 of 8. Sketchfab sign-in and direct downloads are experimental. VRoid Hub sign-in is unavailable in this build. See [the Models guide and the character rig checklist](GARMENT-STUDIO.md#browse-models). The original Clothes route still works.

## GTAFits

Open **F5 → Clothes → GTAFits** with Jason or Lucia in free roam. **Latest**, **Jason** and **Lucia** each fetch one public listing. **Starred** shows the outfits you marked and needs no connection for its list. Type `blue` in the native search box to match *Blue Hour* or *Boardwalk Blues*. Matches include any creator handle in the title. Search uses partial ASCII case-insensitive text across the whole loaded feed (up to 60 outfits, six per page). The feed is a subset of the site. There is no separate creator index.

- Clear or press Esc to remove the query. Refresh or a new feed resets search and paging. **Back to outfits** restores the query, page and selection.
- **Paste outfit link** accepts only `https://gtafits.com/outfit/` followed by a numeric ID. It reads the clipboard only on request.
- Open an outfit to review it. Unavailable pieces, unknown slots and unsupported categories stay off. For a pair of conflicting items select one or neither. Couple outfits start unselected. A named alternate cut must match the same category, name and colour for your lead.
- **Try on selected** replaces the chosen categories. Incompatible pieces may come off too. **Undo** before closing F5 to revert. Accepted changes can persist in your profile. This action does not write a GTA wardrobe slot.
- **Star.** Click the star on a picture, press Insert on a selected outfit or use **Star this outfit** in its review. The same step removes the star. The list is kept in `modmee_gtafits_stars.txt` beside the plugin. An outfit starred from a pasted link has no picture in **Starred**.
- **Save as a Modmee outfit** keeps the selected pieces under **Clothes → Outfits** without putting them on. It holds clothes and accessories only, no hair, makeup or tattoos. When you put such an outfit on, your trousers, shoes and underwear stay on if it has none of its own. An outfit you saved from what your character was wearing is complete: pieces that are not part of it come off.

Opening the browser requests public pages from [GTAFits](https://gtafits.com/) and thumbnails from its CDN over HTTPS. Queries stay local. No account or cookies are used. Text navigation still works when an image fails. If a page changes or is unavailable, retry or return to Clothes.

## Garment Studio

Open **F5 → Clothes → Custom clothing**. See [the garment guide](GARMENT-STUDIO.md) for model formats, fitting, colours and the local files required for Wear.

## F5 shortcuts

* **Ctrl+K** opens Find. Type words in any order, or paste one Unicode line with **Ctrl+V**. Search combines English with labels from the active language pack. Try “bridge nose”, “hair color” or “鼻梁” with Simplified Chinese active. Arrows or D-pad move the highlight. Enter or A jumps to the destination. It takes a separate action to use the row. Esc or B cancels. This is keyboard-opened search with Unicode paste, without direct IME composition. Case folding covers ASCII. Results reflect available pages, settings, face, fit and body controls, wardrobe kinds, saved lead slots and people. Duplicate names show a slot number or model. Choosing a person clears the page filters. Private NPC drafts have fewer destinations. Finish a pending name, measurement, preview or character transition first.
* **F3** opens numeric entry for an available story character's face, clothing fit or body slider. Type or paste a signed decimal with a period or comma. Enter or A commits one edit. Esc or B cancels. Values use the displayed unit and clamp to the editor range. Face distances round to 0.5 mm, face scale to 1%, fit to 0.5 cm. Individual body controls use offsets from the base. **F6** cycles arrow and D-pad increments through 1×, 2×, 5× and 10×. Toggles, definition presets, NPC drafts, imported-model sliders and unrelated tools retain their previous input. These ranges describe the editor, with no guarantee of visible results.
* **Body → Regional fat / Regional muscle** adds a weighted change to the current shape. The regular whole-body sliders still set all parts together. Mixed means that individual values differ. The fraction reports available members. Both inputs must exist for a native fat pair. Delete or reset to zero removes the regional change while retaining later fine adjustments within the bounds. Undo and Redo include the offset. The separate imported model Body panel uses its own integer fit slots and mesh preview. Save fit keeps the resulting individual controls. Saved profiles store the shape only. On a fresh load that shape becomes the new starting point. This is visual shaping and does not change native fitness stats.
* **Character → Any person → NPC variants → Choose nearby adult** freezes up to eight eligible adults from the closest twelve candidates inside 4 m. The Camera label suggests an angle within about 20 degrees of the final camera direction. Walls and nearer people can obscure it. Select a numbered person, then confirm the private preview. The list shows distance and outfit ID. Rescan if the person changed, moved away or became unreadable. Capture nearest adult remains available. See [NPC variants](NPC-VARIANTS.md) for saving, sharing and preview limitations.
* **Saved characters → Save local diagnostic report** writes modmee_diagnostics.txt beside the plugin. The latest 32 distinct consecutive wardrobe events identify lead, actor handle, load, wardrobe revision and dress sequence. Item and variant IDs are hexadecimal. Selected and requested pairs can differ from observed ones. A variant means the same item was seen in a different state. Cleared entries and empty kinds represent explicit removals. Pending and incomplete records do not infer absence. At most 256 pair fields appear per record. The trace cannot restore anything. The existing checked wardrobe code retains control of recovery.

## F5 menu scale

**F5 → Settings → Menu size** makes the menu smaller or larger: 60, 75, 100, 125 or 140 percent. 100 percent fits the game's window. For another value set `ui_scale` in `modmee.ini` (default `1.0`, from `0.3` to `2.0`). The file is read again when saved. On 4K displays where the menu looks too large, `0.6`–`0.75` suits most. Fonts, rows and click areas follow the same size. The menu grows only as far as its parts have room in the window, and it does not get smaller than half its size at 1080p.

## Package checks

The Universal and LMB packagers check the x64 loader, core and character module before packaging and again inside the ZIP. They reject unexpected dependencies, missing exports and swapped or truncated modules. These checks run at build time. Players need no extra tools.

## Verification

The offline suite uses simulated actors and disposable profiles. Live rendering, transitions, clipboard input and controller timing still need testing. Run `python tools/check_editor.py --all` for the regression suite. See [REBUILD.md](REBUILD.md) for the Windows build.
