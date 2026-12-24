# NPC variants in 0.42.4

For game build 1.0.2.1. Keep the usual people file, editor data and loader layout. Back up your saves and profiles. Gameplay testing is pending.

## Using the browser

Open F5 → Character → Any person → NPC variants before entering an NPC edit. The existing model picker and nearest-person editor are still available. Search by label or model name, including prefixes such as g_m. Select a model to query all readable stock outfit IDs. Each ID opens an individual 3D preview on a disposable editor copy. “No pick hint” means the list did not mark that outfit as a pick. The game may refuse it.

* **Direct selection** requests the chosen outfit and passes its ID to the existing stand-in spawn. The editor checks the equipped ID before revealing a new stock selection. A missing or mismatched selection fails. There is no loop spawning random people. The first verified snapshot for that ID is reused within this F5 visit. Save it for other visits. A model plus outfit can still produce more than one face or body.
* **Capture nearest adult** reads the closest eligible candidate within 4 m of the played character. The original person's appearance is never written by capture. Check the label and preview. On a failed preview the last successful read can still be saved from the model list. “Partial” means some fields could not be read or did not match. No face seed or full list of procedural combinations is assumed.
* **Save variant** and **Export original only** keep the original capture. Legacy `.mmnpc` files remain supported. Use **Use in NPC editor** to edit a draft, then [Saved characters](CHARACTER-SHARING.md) to save the edits with that capture and share them as a single file.
* **Cancel preview** or Esc returns to browsing. Only double-confirming **Apply to all** updates matching NPCs. Use Saved characters → Recovery copies to restore an earlier draft privately.

## Format and limits

The model catalogue is the existing adult-filtered flat list. The outfit interface provides a hash and a pick hint per record, with a 1,024-record sanity bound. Zero IDs are omitted. Duplicate IDs merge only within that model's list. Partial list reads are rejected. There is no category or individual face ID in that interface. An outfit ID alone cannot guarantee the same generated appearance after a reload.

MMNPC 1 stores model, equipped kit if readable, equipped and appearance item/variant pairs in order, model frame, measured size, body control IDs and float bits, configured Modmee NPC skin tint and readable stock strand colour-set IDs. A bounded canonical reader checks the entire record, including a corruption checksum. This checksum does not authenticate the sender. Names and paths come from the local editor. Saving uses staged reread and no replacement. A confirmed world profile includes its own snapshot, independent of the library and the model-only cache. Legacy profiles remain readable. Older releases cannot replay the variant extension.

Replay streams the stored pieces to one stand-in and verifies the equipped set including variants and multiplicities. A saved look can use a default *base* when its kit is absent. It must still apply the stored pieces. Existing adult, control, height and animation safeguards take precedence. Only available, supported controls are written. Size can increase within editor limits. Stock strand colour IDs are compared on readback, with no separate colour override. The skin tint is a setting, not measured rendered pixels. Separate material changes, unsupported colour states, transient expressions and private procedural state may differ. Hidden details and visual equality need live verification even when readable fields match.

## Verification

Run `python -B tests/npc_variants.py` with Clang C++20 and the sanitizers. Run `python -B tools/check_editor.py --all` with the normal editor dependencies. Build and test on Windows as described in REBUILD.md. The Windows panel test renders synthetic variant rows and rejects a stale selection. No game is required for these checks.

Live checks remain pending. With a disposable profile, verify two non-first outfits on the same adult model and check the front, profile, hair, skin, clothes and size. Check cancel during loading, after reveal and on close. Capture two nearby adults of one model and kit with different appearances. Verify the originals stay unchanged. Save and export both, restart with an empty library and import both. Compare each to the original under the same lighting. Check the draft, double-confirmed model-wide edit, reload and reset. Repeat on VISE 0.5.2 and a newer host. Verify Jason and Lucia, including wardrobe changes, barber, game save and cutscene transitions.

Choose nearby adult freezes a numbered list. The camera label is an angle hint, with no visibility test. Select the number and confirm to reread that specific adult. A changed handle, load, outfit, appearance or range cancels the selection. See [the editor guide](EDITOR-GUIDE.md). Workflow credit **worldsmith by worldsmithh**.
