# Rebuilding Modmee 0.42.4

## GTAFits

Run `python -B tests/gtafits.py` with Clang, ASan, UBSan and Pillow with WebP, then `python -B tests/check-gtafits-match.py`. Generate synthetic feeds with `python -B tests/gtafits.py --export NEW_FOLDER`. From that folder run the Windows Release `panel_test.exe --gtafits` built with `MODMEE_PANEL_TEST=ON`. This mode uses file fixtures, never the network. The separate optional `gtafits_test.exe` contacts GTAFits and its CDN. It checks feed reads, image decoding, review, cancellation and errors. The production core links Windows WinHTTP.

## Garment Studio

Custom clothing adds two programs beside the core, both without the game SDK, and `tools/clothing/app/additem-hosts.txt` as `modmee_core/additem-hosts.txt`. `modmee_garment.exe` (CMake target `modmee_garment`) reads, fits and saves files and has no network code. `modmee_online.exe` (target `modmee_online`) searches Sketchfab and VRoid Hub, signs in and downloads; it links WinHTTP and, for the Sketchfab sign-in window, the Microsoft Edge WebView2 loader from `source/third_party/webview2`. Both packagers and `tools/release_pe.py` include them. `release_pe.py` also refuses a package whose converter imports anything but `kernel32.dll`, or whose files do not name the product, their version, the licence and their own file name (`source/res/version.rc.in`). `python -B tests/program_parts.py out\Release` checks the same on a fresh build. The Universal package includes 13 editor files, including the Korean menu pack. See [GARMENT-STUDIO.md](GARMENT-STUDIO.md) for use and limits.

Run `python -B tests/garment_studio.py` with Clang, NumPy and the AddressSanitizer and UndefinedBehaviorSanitizer runtimes. It builds the converter with `-DMGS_TEST_PINS`, which lets synthetic stand-ins replace the pinned game files in this build only. It then generates its own fixtures and checks reading, fitting, colours, the clean install, game-file setup, the automatic setup from an AutoFit converter named by `import_conv`, the kit, isolation (put back keeps each lead's garments apart), cancellation, stale plans, the Layered requirement for Wear and the F5 replay. The kit is read back with the original Python decoders in `tools/clothing/app/gta6imp`. Set `MODMEE_EVIDENCE` to a new folder to keep the preview PNGs and a JSON report.

On Windows, build `modmee_garment` and `modmee_online` in Release with the other targets. Export fixtures on Linux with `python -B tests/garment_studio.py --export NEW_FOLDER`, copy them over and run `tests\garment_studio_windows.ps1 out\Release\modmee_garment.exe FIXTURES NEW_SCRATCH`. The release converter must inspect, fit and save on a clean folder, refuse the synthetic stand-ins by their SHA-256 pins and leave every fixture unchanged. With `MODMEE_PANEL_TEST=ON`, run `panel_test.exe --clothing` in a new disposable directory. It drives the real Custom clothing rows, presses and game frame (`gs_tick`), the file picker (models and folders only, a stale press refused, into a folder and up), the Meshes page (mesh toggles, type and lead chips), sliders, region wheel and preview painter on a synthetic fit, a job left alone while F5 is closed, and a lead change that drops a stale press and closes the unsaved fit. It writes `studio-home.png`, `studio-browse.png`, `studio-meshes.png`, `studio-adjust.png` and `studio-colours.png`. It uses no game and no converter. The picker sees only the test's mock Documents folder, never the tester's own. Each step is named on stdout as it starts. A failed check prints its code, the studio's state, the picker folder and the rows to stdout, with one line to stderr. A crash prints its exception code and step.

For an in-game check on a disposable save, set up the game files once, then import a rigged GLB with a mannequin, a textured OBJ and a JPEG-textured garment for each lead. Check the preview, each slider, a region colour, Save, Wear after closing F5, Take off, Delete and Put back. Check the garment while walking, sitting and in a vehicle. Check that the other lead and nearby people wearing the donor piece are unchanged, and check region colours on the worn piece. Record `modmee.log` lines starting with `garment studio:` and `additem:`.

## Editor checks

Run `python -B tools/check_editor.py character_sharing companion_fit skin_definition npc_head_owner world_authority` for the focused offline cases. On Windows, use a fresh temporary profile directory and keep it across the six separate invocations of `panel_test --sharing MODE`. Run write, restart, import, blocked, unresolved and both in that order. See [Sharing and recovery](CHARACTER-SHARING.md) for the file formats and preview limits.

Compile `tests/lmb_layout.cs` with `installer/Installation.cs`, reference System.Web.Extensions.dll and embed the staged payload manifest as the resource `files`. Pass the staged payload folder, fixture directory and a new scratch directory to the executable. Both LMB fixtures need their loader markers. These checks cover installer behaviour only.

Compile `tests/lmb_config.cs` as an x64 console program next to the staged installer, referencing `Install Modmee.exe`, `System.Drawing.dll` and `System.Windows.Forms.dll`. Run it from an empty scratch directory. It creates marker files, tests backup and recovery and starts only a hidden copy of the test program with mock launcher settings. Never use a real install for these tests.

Run `python -B tests/npc_variants.py` for stock selection, capture, sharing and replay with synthetic actors. See [NPC variants](NPC-VARIANTS.md) for limitations and pending in-game checks.

Run `python -B tools/check_editor.py appearance jason_retry barber_swaps` for the native mesh, height and mirror cases. With the game closed, run the Windows tests below in isolated folders. The host test simulates ABI 1.1, 1.6 and the selected SDK, including truncated tables, missing registration or removal and a failed capability query. To check a current runtime and editor rollback, pass a disposable extracted VISE 0.8.0 Windows runtime folder as the optional second argument to InstallerTests.exe after the standard fixtures directory. Never pass a live installation.

The SDK changed for building the editor. The optional Universal runtime is pinned to 0.8.0. No pose service, overlay text extension or shop integration is required.

## 0.38.4 verification

Run `python -B tools/check_editor.py bounce_retry` with Clang and the address and undefined behaviour sanitizers. The replay keeps the skeleton and slot count fixed, withholds all four bones for 600 frames and compares 240 recovered poses with a fresh binding. It also checks that disabling Bounce stops retries. In-game verification remains pending.

## 0.38.3 verification

Run `python -B tools/check_editor.py native_wardrobe isolation wardrobe_dispatch library garment` and the Windows panel test. The fixture uses simulated game collections and the real F5 confirmation code. It tests every occupancy pattern for both protagonists. The game writes the collection, number and label separately. A failed readback after any of these can leave a partial slot.

For live verification use a disposable story profile with known existing outfits and a free slot. Cancel once and check for no change. Save a distinct outfit. Check the new entry, previous slots and active outfit before equipping the new entry. Verify it again after a normal save and reload. Repeat for the other lead.

## Renderer and closed-editor regressions

Run `python -B tools/check_editor.py` for the default checks and `python -B tools/check_editor.py --all` before packaging.
`face_refresh` drives all 17 mesh controls on two synthetic heads through the production sculptor and display code.
Its second buffer changes only when the simulated renderer accepts a submission. The independent samples in
`tests/face_layouts.txt` keep one example per distinct layout from nine Windows hosts, including Vodka 0.7.7.
Pairs of dots mark relocations. Keep previously supported fixtures when adding a layout. Test a new host against
the old build first and keep a failing case. Run the Windows panel soak and simulated host with the intended loader.

`gameplay_idle` checks that startup waits for the game image before looking for a script.
`camera_release` calls the production camera and input functions with simulated frames. It proves that the
controls and camera change while editing, then checks the original camera bytes and look actions after closing.
It covers the regular and imported panels, both controller sources, and held buttons or stale samples on close.

Use `python -B tools/check_live_editor.py PATH_TO_MODMEE_LOG --version VERSION` to check the newest core load.
Use the exact version in the load marker, including any private suffix. The default checks require the face and
iris layout messages. Exit 1 indicates a failure or wrong session. Exit 2 indicates missing evidence.

For an in-game check, use a fixed close-up angle. Try jaw width first, then reset it. Apply an iris colour and
close F5. Drive for at least a minute with F5 closed. Compare smooth mouse pans and right-stick pans on the
same route, with the same settings. Repeat on foot. Run the log check again with
`--require face-layout iris-layout jaw iris-apply timing`, adding `--lead jason` for Jason.
The log only reports a refresh when the status changes. A previous successful upload cannot verify a later
edit. Mark missing evidence as unverified. Check the face, reset, eyes and camera visually. A logged renderer
submission alone cannot prove a frame changed or that the mouse moved smoothly.

## 0.38.2 verification

Repeat the same drive and mouse pans on 0.38.1 and 0.38.2 with F5 closed, the same runner, controller settings, save, frame cap and warmed wardrobe. After each drive, open F5 and save a local diagnostic report. Compare lead discovery per tick, lead table time per read, failed reads, completed passes, input and profile, and Windows controller searches. A pass can span multiple ticks. The table read is included in discovery. The controller search runs on a separate thread. Neither timing measures mouse delivery.

If the mouse still skips, repeat with only Modmee's `pad=0` setting changed in `plugins/modmee.ini`. Restore its previous value and repeat. The controller line reports the last source and the number of searches during the sample. Check both leads after switching or a cutscene. Run `panel_test --soak` for the Windows range and guard checks.

## 0.38.1 verification

Run `python -B tools/check_editor.py lead_scan world_copy wardrobe_slices library tick_timing` for the performance changes. The wardrobe pipeline shares a soft deadline of 0.5 ms in gameplay and 2 ms in F5. A single operation can overrun it. Lead discovery examines up to 48 occupied slots or 2,048 slot flags per tick with a 0.25 ms time target. Only complete passes become visible. Rare post-cutscene repairs still check for duplicate actors in the live pool before proceeding.

Compare with 0.38.0 on the same route and save. Record cold-load and warmed-up frame times separately. Try a mouse pan, reopen F5, change an outfit, switch leads and return from a cutscene. Check the other lead's appearance, hair collision, and hand placement. Save a diagnostic report after each run and compare long script ticks with the timing of visible hitches.

The VISE entry point requires the VISE 1.1 table through `resolve_native_name`, script ticks and natives. It reports this minimum even when built with a newer SDK. The numbered character module still requires the full hook interface. The runtime capability check matters because the bundle metadata alone cannot establish hook support.

Character imports use one request for both modes. The requested mode is fixed when the slot is armed. The editor waits for the outgoing copy to release the player before starting, verifies two views, and drains cancelled requests. The regular wardrobe skips imported bodies. The visual mode mirrors the mapped joints onto a disposable copy. The separate-body mode returns the change in health points after a swap. The packer checks the catalogue at installation and selection. Standalone asset conversion remains independent of the game installation.

## Developer slider diagnostics

Normal builds load the included slider lists or an existing personal list. For a diagnostic build only, configure CMake with `-DMODMEE_SLIDER_DIAGNOSTICS=ON`. **Body → More** then offers a scan of unnamed controls. Back up personal slider lists before scanning. A completed scan writes the current character’s local list. Stand still with Bounce off. Click the stop row, press Esc or B, or close F5 to cancel without saving the scan.

## 0.38.0 verification

Start once without a configuration file and once with an older configuration missing `layered_clothing`. Check that Settings shows Off and Clothing fit shows Classic. Try on a single item and cancel, then keep it and close F5. Check the result after reopening. Confirm that a custom model starts in Classic. Enable layering explicitly for the following tests. Turn it off again and confirm that the base outfit remains visible and the mode persists after reloading.

Try a dress with a tee and a jersey, change order, switch focus while fitting and resume. Check that removing the jersey leaves the other pieces. Try two single tattoos on the same area and remove one again. Check both the F5 preview and the player. See [AutoFit](tools/clothing/README.md) for the optional setup. Test a local garment for both leads in separate output folders. For Tattoo Studio check that an exported GLB keeps the original mesh, rig and animations and that an ink PNG retains its transparent background.

Run the garment and walkstyle replays. In free roam, try Tops and Shirts in both orders, change just the shirt, then close F5 immediately. Check the player after closing and reopening. Test several overlapping tattoos, removal, Undo and a save reload. Compare the preview and player inventory messages in the log with the visible layers. Repeat on both leads and on an imported visual model. Try single and repeated melee inputs on keyboard and controller before, during and after changing walks. Check that the normal walk returns. The simulated host cannot validate visual results or native input timing.

Run `python -B tools/check_editor.py --all -j 5` with the importer dependencies installed. On Windows, run the panel soak, host and file contract tests. The alternate ScriptHook VI entry accepts a compatible 1.5 or later 1.x C table with the required callbacks. The Windows host tests simulate ticks, native calls and unloading. Real host behaviour still needs a game test. For a manual editor-only test, keep the loader and its adjacent `modmee_core` folder from `payload/editor/plugins` together in the host plugin directory. Use one host at a time.

Open Character > Imported characters and choose Play as [name]. Confirm that the panel remains visible from selection through progress to the Body page. Check that a stale cancel cannot close a new request. Run `tests/model_editor.py` to replay panel events, 92 standard slider bindings, 5 optional face adjustments and 55 clothing adjustments and both profile paths. Test a failed attempt, a save interruption, a changed bystander outfit during the preview, delayed mesh residency and a normal return. Use the same session for all retries. Check that Retry keeps the same slot and does not register new files. Repeat F5 while moving and while in a vehicle. Repeat with both leads. Check each fit group, Use lead body, Undo, Save fit, reopen, return to the same lead and reload. Check the saved fits stay separate. Exercise both sides at a seam and each detail level. Run `tests/model_body.py` with optional `MODMEE_TEST_MESH` pointing at a local converted whole-model +hi ZDD. Point `MODMEE_TEST_LAYER` at a converted slot’s `kits/additem-arm3-f` directory with two garment layers and no other mapped regions. This replay checks packed edits on three simulated blocks and verifies isolation of each layer. It cannot confirm that the renderer uses those blocks. Check frame times in gameplay and during previews separately. A repeated animation sample is distinct from a slow frame.

Under Models, check **Your imported characters** against the plugins folder: names, `#N` on duplicates and the N/8 line. Remove a character the game has not loaded (press twice; folder and module go to `modmee_characters\removed`), then one it has loaded (frees at the next game start; **Keep it** undoes it), and confirm the played character offers no Remove. At 8/8, **Import as character** must open the chooser for both Sketchfab and local files. Offline: `tests/model_slots.py` and `tests/model_browser.py`.

Test fitted layers in the bind pose, walking and seated. The converter measures triangle intersections before packing. This check cannot predict all animated collisions. Keep local meshes, game files, presets and generated pictures outside the release.

## RC4 verification

Run `python -B tools/check_editor.py appearance body_presets skin_definition finish_panel shape_library isolation`. The synthetic tests cover held and partially animated poses, stale bone mappings, independent sides, garment response, unloaded masks, stock layers, catalogue fallback, profile sections and snapshots. They do not exercise live game rendering.

For each lead, compare with RC3 on the same save and outfit. Record frame times during idle gameplay, F5 scrolling, a slider drag and gameplay after closing. Repeat using these checks.

1. Change the left calf and right thigh, walk, crouch, then hold the preview pose. Verify limb length, clothing fit at 0% and 100%, and reset. Repeat with tight and loose clothing.
2. Try every available definition, including Auto at different muscle levels. Check the preview and played character after the next wardrobe change. Compare a copy wearing the same native body pieces.
3. Set three different detail strengths. Check both zones after changing outfits. Confirm Undo removes only the added layers and preserves the original skin tone, warmth and marks. Compare known and unknown skin samples at the neck and waist.
4. Import a local JSON preset with both numeric scales and a definition. Check the half blend and one Undo. Save, switch leads, reload just Body and try a pre-RC4 profile. Confirm that hair, outfit and face remain independent.

## RC3 verification

Run `python -B tools/check_editor.py shape_library` to check the JSON allowlist against the native reader and the Modmee controls. The Windows installer tests exercise local conversion. The panel harness checks that one click creates one undo step for multiple changes and rejects selections from an older list. In game, check a 50% blend on each regular body, compare with Undo, save and reload. Verify that unrelated sliders, clothing, hair and skin remain intact. Test alternate bodies with the original preset controls.

## RC2 verification

Run `python -B tools/check_editor.py editor_options body_presets surprise bodyback jason_wardrobe library`. The panel test also checks the real item decoder, profile ownership, diagnostic output and timing reset.

In free roam, pan with the mouse for a minute without opening the editor. Repeat with the right stick. Save a diagnostic report from Saved characters after each trial and compare the two copies. Measure frame times independently. Repeat after closing F5 and after a mission change. Confirm that a checked restore, a single-section slot load and Undo preserve unrelated settings for both leads. Try locked and unlocked random rolls, then switch characters. A late outfit read may establish missing parts but cannot prove that skin rendered or explain NPC reactions.

## Appearance persistence checks

The profile mirror supplies the saved controls for each character. The style rules in `source/src/story_style.inc` combine that character’s cosmetics with the incoming game outfit. The wardrobe repair in `garment.inc` reuses the existing transaction and checks that the live outfit still matches before applying. Companion controls take two samples, leave moving controls alone and check the result of a write once.

Run `python -B tools/check_editor.py persistence lucia_style world_copy file_contracts wheel slider_yield` for focused checks. The full suite also needs NumPy, SciPy and Pillow.

For live verification, use a separate save on 1.0.2.1. Record the character, look, runner, VISE version and steps for each result.

1. With a copied look, preview a haircut and two makeup variants. Cancel and check the original. Purchase one in game, leave the shop, switch characters, then reload the save. Check the purchased and cancelled choices separately.
2. Give each protagonist different hair, tattoos and body sliders. Switch in both directions, including a load while playing the other character. Check both people in the world. Repeat with a stock appearance.
3. Change a hat, glasses and outfit. Check the sliders after the outfit settles. Try a saved NPC hairstyle before and after a load, then choose another at a barber. Check that the old cut stays off.
4. Enter and exit a mission with a costume change and a cutscene. Check the face, arms and legs visually, and check that the mission still supplies the outfit. A list of equipped parts cannot establish that the meshes rendered.
5. Try a top with trousers and a one-piece outfit on a copied look. Compare nearby NPC reactions with the original character in the same location. The layer check alone does not establish why NPCs reacted.

## Build and verify

Use the build instructions in README with the VISE 0.8.0 SDK for the editor. Use the 0.5.2 SDK for `CHARACTER_SDK` to retain ABI 1.6 compatibility. Set `VISE_TEST_SDK` to the 0.8.0 headers and `MODMEE_PANEL_TEST=ON`. Build `vise_test`, `file_contracts` and `panel_test` in Release. Run them in a new disposable directory. Pass `--soak` to the panel test. The optional argument to `vise_test` is a verified slot 2 data folder. It uses only the newly built plugin binaries.

Run `python -B tools/check_editor.py --all -j 5` for offline replays.

### Universal Windows package

Build from a clean Git checkout or the extracted source archive. Use Python 3.11+ for packaging and the Windows x64 .NET Framework 4.8 compiler for the installer. The GUI and installation logic are in [installer](installer/). Editor installation runs offline. The optional [local picture builder](tools/previews/README.md) fetches pinned tools on first use. It needs neither Python nor an elevated terminal for a user-writable installation.

Download the official [VISE 0.8.0 Windows runner bundle](https://github.com/letilav0/VISE/releases/tag/v0.8.0). Set `$vise` to its local path. Run these PowerShell commands from the project folder with a new staging directory and the compiled x64 files in `out/Release`.

```powershell
$vise = "VISE-Runner-Bundle-0.8.0-windows-x64.zip"
python -B tools/package_universal.py stage out/Release $vise out/Universal
installer\build.cmd out\Universal test
python -B tools/package_universal.py finish out/Release $vise out/Universal Modmee-Universal.zip
```

The packager verifies the pinned VISE SHA-256, includes the runtime licenses, and embeds the allowed paths and content hashes in the installer. It takes the editor files from the Release directory and the shipped catalogue from the source tree. It never packages installed models, personal profiles or user settings. `finish` includes the source and tests and excludes the test executable. To check an extracted release without installing, run `(Start-Process '.\Install Modmee.exe' -ArgumentList '--verify' -Wait -PassThru).ExitCode`. Zero means every payload file matched. Check the distribution ZIP's published SHA-256 separately.

The `test` argument also compiles [InstallerTests.exe](tests/installer_windows.cs). From a new disposable directory run the test executable with a fixture directory argument. Provide its four subfolders `stock031` and `stock052` (the unpacked VISE runtime roots), `lmb051` and `lmb053` (LMB roots with the 0.5.1 and 0.5.3 experimental VISE layouts). Only the VISE files, launcher and loader markers are needed. The harness uses disposable copies, creates a Vodka layout with a placeholder, renders the window offscreen and leaves the fixtures intact. No game or runner is executed.

The optional update is limited to older Windows bundles for 1.0.2.1. It updates existing VISE plugins alongside the runtime, compatibility library and profiles. Existing input proxies, loader files, scripts, localization, settings and other plugins stay in place. The install journal records only the changed files. Undo verifies the saved and installed hashes first. A newer edit stops restoration.

### Developer-only layout checks

The earlier LMB packer is retained for testing the LMB layout in isolation.

```text
python tools/package_lmb.py out/Release Modmee-LMB.zip
python tools/package_lmb.py out/Release Modmee-LMB-full.zip --vise VISE-Runner-Bundle-0.8.0-windows-x64.zip
```

The second command verifies the official archive and includes selected runtime files with their licenses. It omits the standalone input proxy, settings, scripts and mouse plugin. Both packages exclude personal slots and game files.

The SDK offline host lacks game natives. Check for successful registration with the simulated hosts, then test in game. Verify F4, F5, both import modes, preview cancellation, return, player visibility, movement, inventory, vehicle entry, appearance after loading and repeated switches. Test a salon purchase and NPC switching separately. Offline checks cannot establish these outcomes.

## Earlier private rebuild 4

The earlier candidate builds on a5957d9 and keeps the 0.36.4 plugin interface. The Windows archive has the plugin folder layout and matching Python tools. It contains no game, profiles, third-party loader, SDK or imported models. It has not been tested inside the game.

## Changes since a5957d9

* Jason's selected look and the inventory kept for restoration now travel together. The player and companion use the same parser. A new save records its character, record type and a checksum for accidental changes. The loader still accepts legacy text. It rejects a missing model, empty selection, missing restoration list, malformed entries and incomplete new files.
* The Windows writer flushes a sibling staging file, closes it, reopens it and checks the document before requesting replacement. Failed saves leave the previous file and revision intact. An applied look can therefore differ from the disk copy after a save failure. The editor reports that condition. The world copy also uses staged replacement and retries failed follow updates after a stable observation.
* An unplayed character's size, face, body controls and hair colour now come from a shared profile snapshot. Lucia's companion cosmetics use that same snapshot. A transient read failure during a manual edit can retain the last valid snapshot within one load and revision. A new load or a changed saved revision invalidates it. A file that is absent clears the snapshot. Readers refresh on a save or load, and check external edits at two-second intervals while active.
* Saved face donors, NPC slot application, NPC edits, naming, sharing and import now use complete documents. A new character slot cannot overwrite one claimed after scanning. The legacy text format cannot identify every truncated file. Profile validation checks structure and wardrobe syntax. Individual feature readers still interpret other fields.
* The Python installer and Windows character module both check the three FR1 mesh records, sizes and SHA-256 digests. The module does this during startup, outside the drawing loop. It accepts the existing packer's ASCII manifest with an optional in-range joaat_at per record. A digest checks file consistency, not provenance. Keep installed files unchanged during play. Previously installed numbered modules retain their previous code.
* Run the full offline suite and catalogue comparison as described below. With MODMEE_PANEL_TEST enabled, also build and run file_contracts.exe in a fresh disposable directory. This tests actual Windows file replacement under a sharing violation, an occupied slot and a retry, plus same-size changes in each of three synthetic mesh files.

## Validation limits

The in-game checklist below remains open. In particular, shop previews do not establish a purchase. A new native haircut or tattoo may be previewed, but the game controls the purchase and subsequent load. Neither captured inventory IDs nor a simulated replay identify the face seen on screen. The native UI, hooks, animation and game-specific code described below remain part of this build.

## Previous integration at a5957d9

The private branch starts at fa727d0. It retains the 0.36.4 file names, settings and plugin ABI. This is an incremental rebuild. It has no changes to the installed game, saves or public releases.

## What runs where

| Boundary | New owner | Guarantees and limits |
|---|---|---|
| Panel publication | core/view.hpp | Script publishes complete rows and action bindings under the existing lock. Comparisons include invisible changes such as the preview transaction and material. |
| Input | core/menu.hpp | A bounded queue coalesces motion. Release and Close can displace ordinary input. Slider, wheel and reset captures expire on incompatible views. Dye actions use the item independently of the thumbnail. |
| Layout and presentation | core/panel.hpp, shopui.inc | One measured layout supplies card lines, swatches, scrolling, hit testing and visible ranges. Only a presented frame accepts mouse actions. Device failure retries with a bounded delay. The camera reads a single atomic panel correction. |
| Native requests | native_outfit_1021.inc, stream_backend_1021.inc, core/stream.hpp | Collection writes check both halves of the request ID at apply. World copies, NPC edits and restoration also check actor, load, original inventory, deadline and build completeness. Owner-specific adapters still manage collections. The dress gate receives game-owned events and checks those independently. |
| Whole looks | look_backend_1021.inc, wear_ui.inc | The last verified body stays subject to verification until clothing settles. NPC kit checks include hair, dye, tattoos and supported clothing categories. An outfit may be refused if the game silently normalizes the requested state. |
| Material delivery | core/material.hpp | Preview and world edits share a commit check. Confirm the same owner, part, route, donor and parameter state before accepting a changed material block. This verifies a block transition. Actual RGB still needs visual inspection. |
| Clothing geometry | core/mesh.hpp, clothmesh.inc | Prepare all detail levels, check ownership before each write and verify again at the end. On failure, reverse completed writes only where ownership still matches. Failed verification remains visible and retryable. This cannot hide individual interim frames or guarantee recovery from a partial native write. |
| Face and lifetime | face_backend_1021.inc, facemesh.inc, core/worker.hpp | Check the resulting face positions. Join mesh and thumbnail jobs before unload. Slow file operations can still delay a clean unload. |

## Jason preview recovery

The editor watches a player's body and an F5 copy separately. When Jason's own body reappears on his matching editor copy, the copy can now recover without treating the reset as a tolerated accessory for 20 seconds. Only the matching actor, editor selection and player are eligible. Cross-character copies and busy story, wardrobe and save operations do not get this exception. A matching preview never becomes proof of a successful change on the player. Existing retry limits remain in force.

Run `python -B tests/jason_timeline.py` to replay the elapsed timing of the Basketball Casual report. Two synthetic outfits stand in for the NPCs. The test monitors the 28 times at which the original log reported failures in each of five update intervals. The reference arm introduces a partial torso and leg reset. A separate stress arm also forces 21 complete native redresses at reported recovery times. Those full resets are simulated inputs. The log alone cannot establish that the game performed them. It is possible to see the previous body while a switch is in flight. The checks require recovery, a responsive selector, a successful follow-up request and an unchanged player profile.

## Reproduce

Run `python -B tools/check_editor.py --all -j 5` in the project environment. The new runtime and mesh tests use Clang with AddressSanitizer and UndefinedBehaviorSanitizer. The extra private outfit corpus is optional and excluded from the source archive. The catalogue comparison reads the local Kerosene reference data using the tool described below.

For the Windows panel test, configure the usual CMake SDK paths and add `-DMODMEE_PANEL_TEST=ON`. Build target `panel_test` in Release. Run `panel_test.exe --soak` in an empty output directory. The process calls the real Direct2D painter with synthetic slider and wardrobe rows. It writes two transparent PNGs. It never starts the game or initializes the plugin. Timings cover repeated bitmap drawing only. They exclude live game work, screen presentation, real thumbnail streaming, input and controller latency. The same ordinary drawing workload was also run against 0.36.4 on KL. The stress loop runs only on the candidate.

## Remaining work

The production UI still uses Win32, Direct2D, the original page builders and parts of the input dispatch. The version-specific plugin still owns game hooks, equipment calls, sculpt math, wardrobe probes and story coordination. These paths have not all moved behind independent interfaces. The renderer tests cover a synthetic panel and simulated resources. Live NPC identity, salon purchases, companion appearance, animation, mesh seams, frame times and long-session behavior require in-game checks. Use the live checklist below with isolated profiles before any rollout.

## Previous integration at fa727d0

This candidate extends the private 43e4c4f branch. The 0.36.4 binary interface and file names remain in place. The review archive contains the changes, offline results and Windows checks. No public release or in-game validation is implied.

### Changes in the previous build

* **Saving**. The editor stages and validates a complete profile before applying a saved slot or changing Undo. It checks flush, close, re-read and replacement before advancing a saved revision. Each destination gets its own temporary file. After a failed replacement the script keeps a verified snapshot for that path and retries when the character is active. Unreadable live profiles pause autosave. Slots remain available for saving to a different file.
* **Menu and controller**. A value-only event in `core/menu.hpp` records the actor session, tab, action, argument, row kind and relevant preview or material identity. Rebuilding the menu can invalidate a queued slider, button, delete or colour event. A held controller reset checks the same binding. Closing and releasing Compare remain available.
* **Faces and presentation**. A donor face needs the last equipped variant of each requested head, eye and optional teeth slot. A loading row cannot authorize Keep. Keep checks the live inventory again. Slider-only choices remain local. The 1.0.2.1 adapter checks a head's attachment on both sides of a read. Renderer retry tracks the full actor, character, copy, load and visit.
* **Bodies and full looks**. The body picker freezes its requested list separately from the mutable collection. A rollback starts a separate delivery. Copy Everything defers character saves during selection and restores the body, skin zones and walk it changed on cancellation if those values still belong to the draft. Jason invalidates a pending collection on wardrobe edits. Lucia's queued path checks request acceptance, ownership, expiry and the built collection. The late reselect fallback checks explicit non-default garment variants. Empty and truncated collections cannot authorize a wardrobe write.
* **Importer**. Python checks the manifest, all three mesh hashes, slot kit, five texture keys, bank length and CRC before publishing or selecting. Installation reserves the slot, publishes the directory then the module and finally changes selection. An ordinary failure reverses publication in the temporary staging area. This assumes a closed game and an unmodified plugin directory during install.

### Scope at fa727d0

The architecture is still incremental. Existing Windows UI drawing, native game hooks, mesh deformation, garment rendering, import conversion, shop integration and long-running story loops remain in use. The new core controls specific decisions inside them. There is no claim of complete replacement, live feature parity or compatibility with another game version.

Profile comments delimit new files. The reader accepts legacy text, which lacks an end marker and cannot always reveal truncation. The format is editable and has no checksum. Existing readers still interpret individual cosmetic fields. A failed write before a complete temporary file exists leaves the previous file intact, but unsaved edits can be lost on exit or handoff. Pending snapshots are session-local. The importer rollback covers ordinary errors, not interruption by power loss or a second program changing the slot. Old hand-made packs missing manifests may need conversion before reselection.

## Live test plan

Use a disposable profile with the existing game dependencies and independent saves. Keep the installed copy unchanged until the candidate is accepted.

1. Save two distinct looks and reload. Run the Basketball Casual double selection 0.61 seconds apart, then a different NPC, undo and restart. Record requested, built and worn inventories alongside front and side screenshots. Check that the last confirmed selection survives a refused or partial request.
2. Change Lucia's haircut, dye and two tattoos in one region. Cancel and purchase separately. Remove one tattoo, switch protagonists, inspect the companion before playing her and reload. Confirm shop persistence and visible geometry.
3. While browsing faces and bodies, press Keep during loading, switch copies, reopen, undo and cancel. Check hair under hats, seams, face redraw and unchanged sliders. Hold controller reset across a page change. Verify walk and skin after a cancelled whole look.
4. Test a self-owned imported model through check, installation, selection, handoff, cancellation and return. Observe texture resolution, clipping, device reset and retained resources over repeated switches. Compare frame times with 0.36.4 on the same machine.
5. Exercise disk failures in a disposable folder. Check the previous profile, the error note and successful retry. Repeat when switching actors and with an incomplete saved slot.

## First integration at 43e4c4f

The original refactor kept the 0.36.4 plugin interface and file names. It replaces the first part of the editor behind those interfaces. It does not replace the whole editor, and it has not been tested in the game.

### Original architecture

The game-independent C++20 headers live in `source/src/core`. The standalone test only needs a C++20 compiler and the standard library. Run it from the checkout with `clang++ -std=c++20 -Isource/src tests/core.cpp -o /tmp/modmee-core-test && /tmp/modmee-core-test`.

* `appearance.hpp` resolves single-occupant layers. Order matters inside one slot. A change of variant is significant even when the piece ID stays the same. Each host maps its own slot identifiers.
* `preview.hpp` holds the pre-preview snapshot, accepts menu events and returns the next action. Saving during a preview reads the committed snapshot for its owner. The host retains control of game calls and its draft.
* `delivery.hpp` freezes each submitted draft under an owner key. Native acceptance moves it into readback. Only a matching observation for the current key can confirm delivery. A pending observation leaves the request open. The host releases collections and decides which confirmed operations can persist.
* `wardrobe.hpp` defines symmetric category conflicts, including suits and layered garments. Physical slot and kit checks remain in the adapter. Stacked decorations can share a region.
* `profile.hpp` parses a complete saved row before replacing state. Invalid rows leave the supplied state alone. The host still owns whole-file I/O. A file interrupted during writing can still be incomplete.

### Original integration

The wardrobe binds a ticket to an actor, character, body, load, generation and request sequence. A mutable UI cache cannot change the outfit against which a delivery is checked. Jason's look and restore paths use the same delivery protocol with the player or editor copy, load and visit. The companion uses the native dress event and per-handle state. Changes to a queued outfit, handle, active profile or dress event invalidate old work. A stale or timed-out companion collection loses its cache reference and waits for fresh evidence. There is no loop reapplying an old look.

The game still owns the final render. Confirmation means the requested layers are present in the reported inventory. It cannot establish morph weights, visible strands, tattoo projection, mesh clipping or purchase persistence. Some native records may normalize a state or omit a displayed layer. The stricter checks may reject those looks. Preserve any failing case and compare its requested, built and equipped rows before relaxing a rule.

## Reference checks

The following projects informed separate tests and decisions. No external executable or source tree is required at runtime.

* [Kerosene](https://github.com/ACDevkit/Kerosene/tree/ed2c0613067c97b11d9ae04e0d80580c20121819) supplies an offline comparison for categories, kit variations and named slots. Modmee's original catalogue shares ancestry with this project, so agreement is a compatibility check. Use `python tools/check_appearance_reference.py PATH_TO_KEROSENE`. This reads text and JSON only. We retain Modmee's fit policy and catalogue indices. Two formerly unnamed category 42 records migrate to tattoos while retaining previous selections.
* [Chomp](https://github.com/dhannyell/chomp/blob/3f60906c858a8ca0eed33a88ed75327efd563e2c/crates/chomp-vfs/src/characters.rs) distinguishes the outfit's shape and colour presets from the visible pieces. Modmee checks available shape and colour records separately. The historical face constant identifies the eyes slot.
* [SixNG](https://github.com/holdmysocks/SixNG/blob/9e3d3a557b955dde3de81055cb379f2f63e112c9/crates/sixng-core/src/pedlook.rs) describes multiple variations for a model. A model name alone cannot prove that the intended variation was delivered.
* [OpenSix](https://github.com/cyberpulse2077/OpenSix/releases) reports partial hairstyles in name-based assembly. The editor checks the parts recorded by its native kit probe. These are inventory items, a different level of data from strand geometry.
* [forge9](https://github.com/nineforge0/forge9/blob/4381033b41de3bcddb2ef2c267ceaa14a5ccf5e6/src/formats/wardrobe.rs) distinguishes a part from its texture bindings. Tests vary state under the same ID. No archive replacement or texture streaming changes are included.

## Offline validation

Run `python -B tools/check_editor.py --all -j 5` with the project dependencies. The standalone suite runs with synthetic values and the baked adult table. When available, the separate local capture at `../deepdive-places/a/modmee_places.txt` also exercises complete outfits. Do not distribute that capture.

## Offline picture check

Base new builds on the patched main or current experimental branch. Run `python -I -B tests/preview_retry.py` before packaging. Universal staging and final assembly also run this test. Keep the matched preview scripts and installer manifest together. Check a 64-card batch on a machine with the game and launcher closed, including a software retry, before reporting real wardrobe coverage.
