# Optional colour and wardrobe observations

The editor reads two optional files once at core startup. No local scan is distributed or compiled. With no files, the body picker uses the existing tag order, shows no estimate and leaves manual tone and warmth available. Clothes retain their ordinary catalogue choices. The two files fail independently.

## First use

A stock installation by itself does **not** populate these options. This tool accepts your own verified observations or resolved local scans. It has no archive decoder, texture extractor or game connection. The editor's people list alone lacks the necessary pixels and alternate state evidence. Never use a guessed state, a list of possible states alone or files from an untrusted source.

Use Python 3.10 or later. Keep inputs and outputs outside source control. From the project root, run

    python tools/local_observations.py observations.json

The tool replaces only the requested files in `%LOCALAPPDATA%\Modmee\observations`. Use `--out PATH` to stage them elsewhere for inspection. The editor reads only its standard location. A supplied empty list clears that feature's observations. Omit a feature to leave it alone. After the next core start, check the log for counts and rejection reasons. Rename either file away to disable it. No change to saved picks is required.

## Direct input

The following invented values demonstrate the JSON format only. They do not identify usable items.

    {
      "build": "1.0.2.1",
      "skin": [["00000001", "00000002", 1, 150, 120, 95]],
      "states": [{
        "item": "00000005", "orig": "00000001", "state": "00000002",
        "slot": "00000003", "owner": "0", "kind": 1, "sex": 1,
        "source": "library", "title": "Trial fit",
        "evidence": ["male", "00000005", "00000002", "0000000000000002",
          "00000004", "test", null, null,
          [["00000001", "0000000000000001"], ["00000002", "0000000000000002"]]]
      }]
    }

- Each skin row contains the item, exact variant, zone (0 lower, 1 upper, 2 head) and measured median R, G and B. Use unmodified texture samples. The estimated shift is limited to 12 points. The result cannot predict rendered lighting or mesh fit.
- State fields describe an existing original, the observed replacement, its slot, owner, wardrobe kind and catalogue rig (1 male, 2 female). Source is catalogue, library or people. Only people rows take a nonzero owner, the original adult model's 16-digit hex key. All item, state, slot and layer keys use eight hex digits. An optional title accepts up to 64 ASCII letters, digits, spaces and hyphens.
- Evidence contains the rig, observed item and state, resolved 16-digit GUID, layer, drawable family, optional preset and colour tag, then the full state-to-GUID map. The selected state must resolve differently from the original. The tool groups compatible fits by rig, slot, kind, layer, drawable and the entire map.

## Importing local scans

    python tools/local_observations.py metadata.json --scan items.tsv stats.txt --stock outfits.json

Either option can run separately. Use the same build field as above. Supply lowercase hex in scans. Use only observations from this game build, and regenerate after changes.

- For skin, provide whitespace-separated item, parent, preset, state, texture key and GUID with an optional leading resource offset. Stats rows contain texture key, width, height, mip count, tile mode, valid pixel count and median RGB. Blank or ambiguous matches and insufficient samples are excluded. The tool reads existing KLVS and Z-ROX classifications from the source tree. Optional metadata field `zones` maps additional verified item IDs to zones. Omit `skin` in scan mode.
- For wardrobe, use `originals` instead of `states`. Each entry has the same original metadata as above without state, title or evidence. Verify the original against your adult catalogue or library, excluding composite kits. If the catalogue restricts variants, supply the permitted alternate IDs in `allowed`. Optional `titles` maps observed state IDs to verified captions. Supply a `resources` object mapping each unambiguous resource name to male or female. Repeat `--stock` for more scans.
- Each stock JSON file maps resource names to lists of outfits. Each outfit has an `items` list. Each resolved part provides item, state, guid, layer, drawable, state_guids (pairs as above) and optionally preset and colour_tag. Only sightings of a distinct fit are retained. Conflicting resolutions are skipped.

The reader checks format version, declared build, checksum, ordering, sizes, ranges and duplicate keys. The checksum detects corruption and cannot authenticate inputs or detect an incorrect build declaration. The editor rechecks availability, slot, kind, rig, original and ownership before offering states. The log's loaded count precedes those checks. A local measurement cannot create a donor or grant permission to edit an NPC.

Run `python tests/local_observations.py` with Clang and sanitizers for a synthetic round trip. The appearance and body preset tests also cover absent and populated colours.
