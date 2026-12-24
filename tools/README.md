# Import a playable character

[AutoFit setup](clothing/README.md) enables **Clothes → Import clothing** for regular leads. Open **TattooStudio.html** from the extracted tools folder to layer PNGs on a texture or an imported character’s embedded GLB material.


This experimental importer fits a whole model to the FR1 skeleton and builds a separate texture pack for it. Start as Lucia or Jason on game build 1.0.2.1 with VISE hooks, natives and script ticks available. Leave any earlier test importer out of this installation. Save a backup before testing. Use only your own trusted files.

## Set up

1. Extract the Universal ZIP and run **Install Modmee.exe**. To install manually, merge `payload\editor\plugins` into the VISE folder. Keep `character.bin` beside `modmee_core.dll`. The regular editor runs independently of the optional importer.
2. Install 64-bit Python 3.12 with NumPy, SciPy and Pillow. Run these commands in the extracted release folder. Use the actual paths to your plugins and reference files.

```powershell
py -3.12 -m pip install "numpy>=2" "scipy>=1.13" "Pillow>=12"
$plugins = "D:\Games\VISE\plugins"
$rig = "D:\Models\FR1"
```

3. Put these six decoded 1.0.2.1 resources from your local installation into the rig folder. Use raw system and graphics blocks concatenated without an RSC8 header. The importer checks the SHA-256 values in [autofit.py](characters/gta6imp/autofit.py) before using them. No game files, reference meshes, models or extraction tools are distributed here.

```text
feet_fr1_000_nude_cull+hi.zdd
hand_fr1_000_nude_cull+hi.zdd
player_story000_00_head_fr1_lat_000_m+hi.zdd
giletlifevest_mr1_000_regular_c_full_ws20.zdd
giletlifevest_mr1_000_regular_c_full_ws20+hi.zdd
giletlifevest_mr1_000_regular_c_full_ws20+lo.zdd
```

## Fit and play

If your model uses a different name for a joint, add an explicit mapping such as `--joint root=Hips` when that joint is the pelvis. Repeat for other joints. See `pack.py --help` for target names. You can also test a replacement texture without installing a slot using `--check --texture 2=shirt.png`.


Use a rigged humanoid GLB, glTF with local resources, or compatible VRM. Keep the mesh under 65,536 usable triangles and within the vertex budget. Use opaque base colours and textures. Transparent hair, unsupported shaders, unusual joint names, poses or texture layouts can fail or need changes in the source model. For a neutral, unskinned mesh try `--static`. All playable imports use the same FR1 profile.

```powershell
py -3.12 -IB tools/characters/pack.py hero.glb --rig $rig --check
py -3.12 -IB tools/characters/pack.py hero.glb --rig $rig --plugins $plugins
```

The first command verifies the fit, mesh readback and texture pack in a temporary folder. The second installs a fresh numbered slot. In free roam as Lucia or Jason, open **F5 → Character → Imported characters**, pick an entry, then choose **Play as [name]**. Stay still and keep the game in focus during both camera views. Use **Cancel** or Esc to cancel. After loading the regular F5 controls open on **Body**.

- **Body** includes height, weight, fat and muscle. Adjust a region in its own tab. Overall fat and muscle set all corresponding regions together and display their average. **Proportions** includes independent left and right adjustments. **Fit** adds torso depth, shoulder width, arm length and seven rig adjustments. Missing bones are dimmed.
- **Face** uses the model’s landmarks for local edits. This requires compatible geometry and orientation. Iris size, pupil size and the three teeth sliders require dedicated geometry with separate materials named `Iris`, `Pupil` or `Teeth`. Side names such as `Iris.L` and `Teeth upper` work. A single painted texture does not contain that geometry. Native skin effects are unavailable on imports. Face edits and changes to the body can also move attached clothing, hair and accessories. Check for distortion. The editor refuses unverified meshes.
- **Clothes → Game wardrobe** previews game items on the visual copy. Clear them with **Remove game layers**. These items are temporary and can clip through the imported outfit. The [multi-material experiment](characters/MATERIALS.md) runs offline only.
- Drag or use the arrows to adjust a slider. Right-click or press Delete to reset it. On first use the editor reads the active lead’s body values. **Use Lucia body** or **Use Jason body** copies height, fat, muscle and proportions again, keeping your face, weight, depth and rig settings. Mesh edits use the original positions with displacement limited by the packed bounds.
- **Character → Save fit** stores `body-lucia-v2.txt` or `body-jason-v2.txt` in the slot with a manifest fingerprint. Each model and lead has a separate fit. Press F5 or Esc to play with the model active, then F5 to resume editing. **Character → Return to Lucia** or **Return to Jason** ends the session. A replacement model needs its own fit.
- Refresh existing numbered modules for 0.38.0 retries and Jason support. Close the game and run `py -3.12 -IB tools/characters/pack.py --plugins $plugins --refresh-slot 0` for slot 0, substituting the installed slot number. This backs up the module and keeps the existing mesh and texture files.

If a save or a nearby outfit change interrupts a preview, wait for the checks to finish. After the preview is safely removed, the editor can retry the same character once. **Retry [name]** keeps that selection for a manual retry. **Unavailable** means the editor could not confirm that it is safe to continue with that character. You can still choose another ready character. Check `modmee.log` in the plugin folder and the slot folder. The module declines unsupported game versions and waits through saves and transitions.

Each installation writes a numbered folder under `plugins/modmee_characters` and a matching `plugins/modmee_character_N.asi`. Choose a name in **Imported characters** to select an installed character, or select one with `py -3.12 -IB tools/characters/pack.py --plugins $plugins --select 0`. Up to eight slots can coexist. To free one, open **F5 → Models → Your imported characters**, pick it and press **Remove** twice (the Character page list has the same Remove). Both files move to `plugins/modmee_characters/removed/<stamp>-slotN`; a slot the game has loaded frees at the next game start. By hand: close the game and move both the numbered folder and its matching module to a backup outside the plugins folder. Keep each slot intact while the game is running. The model and textures can stay resident for the session.

## Fit clothing and accessories

Begin with `--check`. These examples use local files and leave the installation unchanged.

```powershell
py -3.12 -IB tools/characters/pack.py hero.glb --rig $rig --check --fit-clothing jacket.glb --accessory Head=cap.glb --overlay 0=patch.png
py -3.12 -IB tools/characters/pack.py hero.glb --rig $rig --check --fit-native 3056,0=vest.zdd --native-texture 0=vest.png
```

- Use `--clothing` for a piece already aligned with the model in its rest pose. A rigged piece must share the skeleton. Static clothing inherits weights from nearby triangles. Use `--fit-clothing` for an aligned static piece or to map another compatible humanoid rig onto this one. Large differences in pose and proportions need manual preparation.
- Use `--accessory Hand_R=watch.glb` for a static attachment. Put its origin on the attachment point in the base model’s units and orientation. Run `--help` for joint names.
- `--fit-native` takes the decoded virtual block size in bytes, a zero-based geometry number and the path to one local decoded ZDD in game bind space. The numbers in the example apply only to that example file. Supply the correct metadata for each item. This tool does not open game archives. Supply an optional opaque base PNG with `--native-texture` or the item uses grey. For rigid pieces use e.g. `--native-anchor 0=Head` to pin the first native item to its joint. Only compatible body-space meshes are supported.
- Use `--overlay INDEX=ART.png` for a same-size RGBA overlay on an existing base material. Repeat for up to sixteen overlays. The finished atlas is opaque.
- For independent garment edits run the updated converter with your clothing layers. It writes `regions.bin` next to the meshes when it can identify separate editable surfaces. Refreshing an old slot module alone does not create this map. Use **Play as [name] → Clothes** to set how much the layers follow body edits, adjust six overall fit regions and edit six offsets per garment. Only sliders that overlap a garment can move it. The original unedited positions return on reset. A mismatched map leaves only the standard geometry controls available.
- Up to eight pieces share the character’s vertex, triangle and atlas budgets. Aligned pieces are processed first, then decoded items, fitted custom garments and rigid accessories. Fitting checks crossings against the model and earlier layers, and keeps the lowest crossing count among the tested adjustments. Rigid attachments retain their binding. A nonzero count means some surfaces intersect. Even zero crossings cannot guarantee a fit during movement.
- `--smooth-weights` optionally softens sharp weight changes along short connected edges. Check movement before keeping a repair.

After checking the fit, close the game. Replace `--check` with `--plugins $plugins` for a fresh installation. To reuse an existing number, first upgrade the module if needed, then specify `--replace-slot N`. The original directory stays in a separate backup under `modmee_characters`. Replacements are selected only after verification. Do not launch the game during these operations.

```powershell
py -3.12 -IB tools/characters/pack.py --plugins $plugins --refresh-slot 2
py -3.12 -IB tools/characters/pack.py hero.glb --rig $rig --fit-clothing jacket.glb --plugins $plugins --replace-slot 2
```

F5 fit edits reuse the active model. Changing meshes, attachments or the baked atlas requires conversion and a new game session.

## Change colours and textures

To edit an existing model, use its source file again. Imports use a new slot by default. The following commands illustrate different ways to edit it. Replace the indices with the ones in your model.

```powershell
py -3.12 tools/material_colours.py hero.glb
py -3.12 -IB tools/characters/pack.py hero.glb --rig $rig --plugins $plugins --set 1=4C73ED --set 4=0B1220
py -3.12 -IB tools/characters/pack.py hero.glb --rig $rig --plugins $plugins --texture 2=shirt.png
py -3.12 -IB tools/characters/pack.py hero.glb --rig $rig --plugins $plugins --edit hero-edited.glb --region 2:Shirt=shirt-mask.png --region 3:Iris=iris-mask.png
```

The last command waits for **F5 → Character → Imported materials**. Use the wheel or RGB sliders and choose **Export colours**. A region or material named **Iris** or **Irises** is also accessible under **Face**. The command writes a new GLB and fits it automatically. The original file stays intact. Use **Play as [name]** to see the result after conversion. This works on imported textures only.

New imports share identical colour sources and allocate larger tiles according to surface area and texture resolution. For a full replacement use `--atlas diffuse.png` with the exact layout of the slot's baked atlas. Add `--legacy-layout` for atlases painted on the previous fixed grid. The atlas is stored at 2048² with BC1 compression, including when the supplied PNG is 4096². Small features can lose detail.

The importer uses fitted mesh normals, preserves matching smoothing groups across UV seams and suppresses the carrier garment's bump and wrinkle detail. All surfaces still share one shader with reduced specular strength. Source normal, metallic and roughness maps and unlit effects are not imported.

# Shared colours in F5

Save a reusable iris colour profile in **Face**. Set fabric colours with the helper using `--set`. A shared change affects everyone using that texture, including NPCs. **The game loads these textures at startup.** The wheel shows your selection immediately. For a live change on a layered piece use **Clothes → Garment RGB** instead.

Use game build 1.0.2.1, Python 3.12 x64, NumPy 2 and Pillow 12 or newer. The example uses two separate installations. Keep your original game folder untouched. The test installation must have independent copies of the pedestrian texture banks. Never point the test path at your original installation. Back up saves and reserve about 1 GB per changed bank per revision for backups, plus space for staging. No game data comes with Modmee.

From the extracted release folder, create the profile once. Use the plugins folder for the test installation.

```powershell
$plugins = "D:\Test\VISE\plugins"
$original = "D:\Games\Game\data\ttdb\peds"
$test = "D:\Test\Game\data\ttdb\peds"
py -3.12 -IB tools/shared_colours.py init $plugins
```

1. Open F5 on the player. Under **Face → Shared Iris RGB**, choose the map with **Next material** or **Previous material**. The map name identifies a texture, not the character in view. Close Garment RGB, search or the preset picker if open. One-time export requests temporarily take priority.
2. Set the wheel or RGB sliders. **Save shared colours** records all selections in the local profile, including existing fabric settings. Use the wheel's default action to clear a map, then save again.
3. Close the game fully. Run the following command and launch the test installation after it succeeds.

```powershell
py -3.12 -IB tools/shared_colours.py apply $plugins $original $test
```

Repeat after each group of edits. The tool rebuilds from the original banks, checks the installed copies and keeps the previous files under a unique folder next to the test peds folder. It refuses unexpected versions and linked target files. Keep the test installation's modmee_shared.json receipt with those files. To restore the original banks, close the game and run the following command. This keeps your F5 selections for future use.

```powershell
py -3.12 -IB tools/shared_colours.py restore $original $test
```

The initial list covers ten recognised eye maps and one high-visibility vest. For a custom list use repeated options during initial setup, for example `--target lucia --target alternate --target vest --target 0123456789abcdef`. Replace the example key with a known diffuse texture key. You can also supply initial colours with `--set lucia=13A7D5`. The limit is 16 maps. To replace a profile, close the game and move `modmee_shared.tsv` out of the plugins folder before running `init` again. Unknown keys are treated as fabric and can recolour a whole atlas. For masks, supported formats and other limitations see [Export stock colours](#export-stock-colours).

# Export stock colours

This experimental tool writes **separate copies** of the local pedestrian texture banks for game build 1.0.2.1. A bank is a file containing many textures. Changes to a shared texture can show up on **everyone using it**, including NPCs. The wheels in this mode select colours for export. They cannot preview the new texture in the running game. For live dye on a layered piece use **F5 → Clothes → Garment RGB**.

Use Python 3.12 x64 with NumPy 2 and Pillow 12 or newer. Keep the original banks untouched. Reserve about 1 GB for each affected bank. Run the following from the extracted release folder and substitute your own paths. The output folder must be new and its parent must exist.

```powershell
py -3.12 -m pip install "numpy>=2" "Pillow>=12"
$peds = "D:\Games\Game\data\ttdb\peds"
$plugins = "D:\Games\VISE\plugins"
py -3.12 -IB tools/stock_colours.py $peds D:\Models\MyColours --plugins $plugins --target lucia --target jason --target alternate --target vest
```

1. Leave the command running. Open F5 on the player. Close any open Garment RGB panel, search or preset picker.
2. Open **Face → Stock Iris RGB** or **Character → Stock Texture RGB**. **Character** shows all requested maps together. Choose a map and adjust the wheel or the three RGB sliders. **Default** clears an edit.
3. Choose **Export colours** once for all edits. The command waits up to 15 minutes. Check the terminal for completion. Untouched maps keep their original bytes. Only one stock or imported material session can run at a time.
4. The new folder contains `checksums.json` and the affected files under `data/ttdb/peds`. Check the original SHA-256 against the receipt before trying a copy. Keep the output local because it contains game data. No game data comes with Modmee.

The exporter does not install anything. For a private offline test, close the game and use a separate, independent copy of the matching installation. Keep the original banks from that copy in a backup outside its game directory and put the exported files at the corresponding paths in the copy. Avoid linked or shared game folders. To undo, close the game, move the exports aside and return the backed-up originals. Verify their hashes. **The exported banks have only been tested by offline readback. In-game appearance and load compatibility are unverified.**

## Choose the right map

The short names refer to observed texture maps. They do not track a particular actor. `lucia` and `jason` refer to their usual story eye maps, `alternate` to a different eye map seen on a Lucia preview, and `vest` to a high-visibility garment map. Different outfits or heads may use other maps. Use the actual 16-digit hexadecimal diffuse key when known. The ten recognised eye keys in [stock_colours.py](stock_colours.py) require exact decoded fingerprints. The tool applies a conservative ring around the resting pupil. It leaves mixed edge blocks untouched, including at lower detail levels. Animation and lighting can affect the result.

For other keys the tool treats the selected map as fabric. Use a known colour map only. To preserve a logo or trim, provide a grayscale PNG of the same size using `--mask KEY=mask.png`. White selects the area. Without a mask, the entire visible map is eligible. The tool accepts supported power-of-two BC1, BC3 and BC7 sRGB maps up to 4096 pixels per side with the recognised tiled layout and zlib streams. It skips channel-rotated BC7 blocks and partially transparent boundaries with invisible pixels. A piece with neither a dye layer nor a supported colour map cannot be recoloured this way.

For direct export without opening F5 use a new folder for each combination. Start from the original banks and request all desired edits together.

```powershell
py -3.12 -IB tools/stock_colours.py $peds D:\Models\Teal --set lucia=13A7D5 --set jason=12BB73 --set vest=7435DE
```

The tool decodes every edited mip level, checks protected pixels and transparency, and compares the remaining streams with the originals. The receipt records requested colours, decoded medians and changed pixel counts. Compression can move the final colour away from the requested RGB value.

# Check the editor offline

Run these checks from the project root with Python 3 and a C++20 compiler. The Linux tests use Clang and its AddressSanitizer and UndefinedBehaviorSanitizer runtimes.

```sh
python3 tools/check_editor.py
python3 tools/check_editor.py wheel palettes
```

The first command runs 17 checks covering wardrobe changes, previews, colours, NPC isolation, pose freeze, copy modes, body restoration, Skin Match and sliders. It exits with a failure if any check fails. Use `-j 1` to run them sequentially.

The wheel replay checks equipped pieces, variants and character identity for both protagonists with male and female looks. It covers immediate and delayed outfit changes, missed callbacks and conditions that should leave the request to the game. The tests simulate the game's responses. Check actual animation, clipping and timing in the game before shipping.

# Edit imported materials

Use Python 3.10 or newer. Textured models need NumPy and Pillow. Start with a GLB 2.0 file containing embedded resources and explicit materials. List the material indices and their initial colour factors with this command.

```sh
python tools/material_colours.py outfit.glb
```

For F5, build and run the editor from this branch. Point the command at the same plugins folder as the loaded editor. Choose a new output filename.

```sh
python tools/material_colours.py outfit.glb edited.glb --plugins "path/to/plugins"
```

1. Leave the tool running. Open **F5 → Character → Imported materials** within 15 minutes.
2. Choose a material using **Next material** or **Previous material**. Adjust the wheel or the 0–255 RGB sliders. The swatch previews your colour. **Default** on the wheel discards the edit for that material.
3. Repeat for other materials, then choose **Export colours**. The tool writes the new GLB and leaves your source intact. Check the tool's output before importing the copy. The editor does not replace the current player or modify game textures.

The tool exchanges a short list of material names and colours with F5. One session can edit up to 96 materials. If a previous session was interrupted, close it and move any leftover `modmee_materials.tsv` out of the plugins folder before starting another.

You can also edit the GLB directly without the game. These examples assume the listed material indices match your file.

```sh
python tools/material_colours.py outfit.glb new-outfit.glb --set 3=7794D8 --set 4=E86507
python tools/material_colours.py head.glb new-eyes.glb --set 1=36B9DE --mask 1=iris.png
python tests/material_colours.py
```

Solid materials use the selected sRGB colour. For an embedded PNG or JPEG up to 4096 × 4096, the tool makes a new base map for the edited material, centres its brightness variation on the chosen colour and preserves alpha. Other materials using the original texture keep their original map. Lighting, vertex colours and other maps can affect the final appearance.

Every surface using one material changes together. For an iris or garment sharing an atlas, pass `--mask INDEX=FILE.png` with either mode and edit that material. Use a grayscale PNG the same size as the base map. Values of 128 and above select the area to colour. Leave the pupils and eye whites black in an iris mask. The tool cannot infer these boundaries from a model name.

### Several colours on one texture

Give each region on a shared base map a name and its own grayscale mask. For example, if material 0 covers the whole character, this gives F5 three separate selections.

```sh
python tools/material_colours.py model.glb edited.glb --plugins "path/to/plugins" --region 0:Iris=eyes.png --region 0:Shirt=shirt.png --region 0:Denim=jeans.png
```

Use **Next material** to move between the regions. Only the regions you edit are dyed. Masks for edited regions must not overlap on visible pixels. A region replaces the whole-material choice for that index. All other materials remain selectable. To use the command line, replace `--plugins "path/to/plugins"` with one or more choices such as `--set 0:Iris=20BAEB --set 0:Shirt=43AD4D`.

To replace an existing base map with your own PNG or JPEG, run the following command. The copy keeps the material's UV coordinates and sampler. The new image supplies its own alpha and RGB, with the original material opacity retained. Use a matching UV layout. Each image must be at most 32 MiB and 4096 pixels per side. When combined with regions, masks must match the new image dimensions.

```sh
python tools/material_colours.py model.glb new-texture.glb --texture 0=custom.png
```

# Prepare a character for offline fitting

This experimental command makes a new rest-pose GLB for a single humanoid. It supports embedded GLB 2.0 files with one scene, one skeleton and unique joints named Head and Chest. It was tested with the Mage and Knight from [Kay Lousberg's CC0 Adventurers pack](https://github.com/KayKit-Game-Assets/KayKit-Character-Pack-Adventures-1.0).

Use Python 3 with NumPy and SciPy installed. Choose an output filename that does not exist.

```sh
python tools/prepare_character.py Mage.glb Mage-rest.glb
python tests/prepare_character.py
```

- If the head connects directly to the chest and the rig has no neck, the tool splits that segment to add a neck. It keeps the existing bind pose and joint indices.
- It binds rigid meshes attached directly to Head or Chest, such as hats, helmets and capes. Accessories attached to HandSlot.L and HandSlot.R are left out of the scene. Check the printed list of changes.
- The prepared copy omits animations. Keep the original for animation work. The tool refuses to overwrite files and does not access the game.

This step prepares geometry only. The result still needs fitting, motion checks and an in-game importer. F5's character import accepts saved character text files. It cannot load the GLB.
