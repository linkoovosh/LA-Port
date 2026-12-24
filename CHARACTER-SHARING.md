# Saving and sharing characters

0.42.4. Use the same build on both sides for edited NPCs. Tests used disposable profiles and simulated actors. Gameplay verification is pending.

## F5 → Saved characters

1. **Choose the character.** On Character, choose Lucia, Jason or an adult NPC. For a nearby copy choose Any person → NPC variants → Capture nearest adult, check the preview and choose Use in NPC editor. Finish edits on the private copy. Save variant and Export original only in the browser refer to the original capture.
2. **Save current character.** Type a name or paste one short line and press Enter. Esc leaves the saved copy under its previous name. F2 renames a story slot. For NPCs it saves a separately named copy. Identical NPC files reuse the existing entry. A six-digit identifier helps distinguish similar names.
3. **Share.** Select a saved row and press Ctrl+C or click Share. Paste the file into chat yourself. Story files use `.txt`. An edited NPC uses a single `.mmchar` file containing both the source snapshot and the supported edits. The original snapshot remains separately recoverable. NPC records never need Apply to all.
4. **Import.** Copy one downloaded local `.txt`, `.mmchar` or `.mmnpc` file in Explorer and press Ctrl+V on Saved characters. Finish naming first. You can also select a file in the shared folder list. Import creates a local record and tells you where to find it. The displayed character stays unchanged.
5. **Load.** For a story character, use Character to select the indicated lead. Open Saved characters, set Load from saved character to All, highlight the saved slot and press Enter. Choosing just one section intentionally leaves other sections alone. For an NPC, highlight its saved NPC row and press Enter. Wait for the private preview and partial status. Selecting a shared file again imports it again. Use the local row to load.

**Outfit presets** are separate. Choose the compatible body, open F5 → Outfits, highlight a saved outfit and press Enter. This selects clothing and accessories. If a file changed or disappeared, reselect a readable entry after refresh. Loading still needs the corresponding game content. A successful local load message reports editor state. The game's visible result can take longer.

## Locations and recovery

* Save uses `modmee_saved` beside the mod. Share tries the Windows Documents known folder under `Modmee/Characters`, including redirected paths. If lookup or writing fails it tries `modmee_characters` beside the mod. Check the message for the full path. If the clipboard is busy, choose Show last export and drag the file yourself. If both destinations fail, local saves remain available. Check free space, folder access and whether the file is downloaded locally.
* On Saved characters select **Recovery copies**. Select the intended lead first for story backups. Highlight a copy and press Enter to restore it into an available slot or the private NPC library. Press Enter on the restored row to load it. Recovery leaves unrelated saves and the currently displayed appearance alone. Story slots are limited to 40 per lead. Full libraries refuse new slots. The old removed folder remains available.
* Local recovery records include new saves, imports, story state before Load, the previous slot before rename or removal, NPC drafts before switching or closing, the original NPC snapshot, and the previous world preset before a confirmed replacement. Identical data is reused. Copies remain on disk until removed by the owner. This build does not prune them.
* When a draft backup fails, stay in the editor and retry after fixing local storage. If offered, **Retry unsaved NPC backups** writes memory copies. Closing twice after a warning can leave a memory-only copy, or discard an unreadable preview as indicated. Memory copies cannot survive unloading or a crash. No continuous crash journal is provided.
* Import and Load never update all world NPCs. Only confirming **Apply to all** twice within four seconds changes all eligible NPCs of a model. A new edit cancels the confirmation.

## Compatibility and limits

Existing story slots, the shared folder, original variant folders and legacy person files remain readable. A legacy person file with no snapshot cannot reconstruct an original procedural identity. An embedded rc.2 snapshot is checked as a whole. Missing or malformed snapshot data is refused when marked as present. Newer story settings require a compatible reader. Keep the original attachment if game content is unavailable.

NPC previews are partial. Stock colour IDs are comparison data. Hidden face seeds, unsupported materials, motion, body limits, missing controls and unavailable items can change the result. Check the preview and status. Missing wearable items are logged by ID. No assets or live game saves are bundled in the character files.
