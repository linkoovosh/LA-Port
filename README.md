<p align="center">
  <img src="assets/banner.png" alt="Modmee Character Editor" width="860">
</p>
<p align="center">Back up your saves before using Modmee.</p>

  <p align="center"><a href="https://github.com/Modmee/modmee-character-editor/releases/latest"><img alt="Latest release" src="https://img.shields.io/github/v/release/Modmee/modmee-character-editor?style=for-the-badge&color=8df3d6&labelColor=0b0c0e"></a>
  <a href="https://github.com/Modmee/modmee-character-editor/releases"><img alt="Downloads" src="https://img.shields.io/github/downloads/Modmee/modmee-character-editor/total?style=for-the-badge&color=ff96d6&labelColor=0b0c0e"></a>
  <img alt="Needs VISE" src="https://img.shields.io/badge/needs-VISE-ff96d6?style=for-the-badge&labelColor=0b0c0e">
  <a href="LICENSE"><img alt="Licence" src="https://img.shields.io/badge/licence-GPL--3.0-8df3d6?style=for-the-badge&labelColor=0b0c0e"></a>
</p>

## 0.42.4 · The converter is rebuilt, and your eye colour gets more tries

**[Download the Universal ZIP for Windows x64](https://github.com/Modmee/modmee-character-editor/releases/download/v0.42.4/ModmeeCharacterEditor-0.42.4-Universal.zip)** · [Release notes and checksum](https://github.com/Modmee/modmee-character-editor/releases/tag/v0.42.4) · [Install or upgrade](#install)

**New in 0.42.4**

- **The program that virus scanners warned about is rebuilt** ([#116](https://github.com/Modmee/modmee-character-editor/issues/116), [#131](https://github.com/Modmee/modmee-character-editor/issues/131), [#132](https://github.com/Modmee/modmee-character-editor/issues/132)). Several scanners, Microsoft's among them, called `modmee_garment.exe` a trojan. It turns the clothes and characters you import into files for the game. We traced every web address and every group of Windows functions in it to where it comes from, and believe that this was a false alarm. The program did two jobs: it converted files, and it searched, signed in and downloaded at Sketchfab. Now it only converts and has no network code. The search, the sign-in and the downloads are in a program of their own, `modmee_online.exe`. Each program of Modmee also shows its name, version and licence under **Properties → Details**. The release page says what Microsoft Defender found in this version. A scanner can still change its mind about any file.
- **Modmee asks for your eye colour again** ([#138](https://github.com/Modmee/modmee-character-editor/issues/138)). The game makes the eyes new with every change of the look: clothes, a mask, glasses, or a switch between Lucia and Jason. Up to 0.42.3 Modmee tried once to put your colour back. When that try came too early, the eyes stayed brown until something else changed. Now it tries up to eight times in a little more than a minute. On our PC the colour stayed on with 0.42.3 too, so please tell us if your eyes still turn brown. `eye_again=0` restores the behaviour of 0.42.3.
- **A look you choose again goes on.** The game had put other clothes on your character, and you choose your saved outfit, saved character or GTAFits look once more in F5. Up to 0.42.3 that choice was lost when you then looked at another piece, picked a tattoo or makeup, used a body preset or copied a face, and your character left F5 in the game's clothes. Now the look goes on when F5 closes. `look_stays=0` restores the behaviour of 0.42.3.
- The [release page](https://github.com/Modmee/modmee-character-editor/releases/tag/v0.42.4) says what was tried in the game and what was not.

**New in 0.42.3**

- **F5 opens without the long stop, and costs less while it is open.** The places in the game's code that F5 needs are now written in one short stop instead of several long ones, and files are read and written beside the game. We measured one start with each version on one PC on 23 December (1 ms = a thousandth of a second). When F5 opened for the first time, the longest pause between two pictures was 150 ms with 0.42.2 and 31 ms with 0.42.3; the street around the character had not loaded yet in the second run, which helps that number a little. With F5 open, Modmee's own work for one picture went from 4.8 ms to 0.6 ms, and the longest single piece of it from 129 ms to 10 ms.
- **The view and the lists of F5 move evenly**, also when the number of pictures per second goes up and down.
- **One error no longer ends Modmee.** An error in one part, such as the eye colours or the hair, now stops only that part, and Modmee tries it again after a moment. Up to 0.42.2 one such error could switch all of Modmee off until the next start of the game, with the F5 window still on top. We found this in the code; no log we have shows it.
- **F5 listens to its key.** A short press also counts while the game is slow. F5 also closes when it was waiting for an outfit the game refuses, and its window goes away while the game loads.
- **Beside other mods** (experimental, [#127](https://github.com/Modmee/modmee-character-editor/issues/127)). Face sliders, body height, bounce, clothes fit, hair colour and the outfit guard also work when another mod changes the same place in the game. We only tested this outside the game, not with real mods.
- **Looks of the other sex** (experimental, [#137](https://github.com/Modmee/modmee-character-editor/issues/137)). A woman's look on Jason, or a man's on Lucia, keeps its own head and eyes and goes on again after a load. We only tested this outside the game. With `body_swap=1` the story still does not know the character; use `body_swap=0` for missions.
- **Dressing.** Your character is no longer dressed a second time after F5 closes when only layers under the clothes differ. **Take off** of an imported garment puts back what it had replaced.
- **What you can still feel.** When you open F5 again, there can be one or two pauses of about 50 ms while the game loads the clothes. An imported garment can hold the game for a moment when it goes on.
- **Every change has a switch.** `0` in `modmee.ini` brings the behaviour of 0.42.2 back, for each of the 23 new switches in the table under [Settings](#settings). One of them, `early_hooks`, is off until you switch it on. The [release page](https://github.com/Modmee/modmee-character-editor/releases/tag/v0.42.3) says what was tried in the game and what was not.

**New in 0.42.2**

- **Imported clothes fit Jason** (experimental). In 0.42.1 his upper arms, his armpits and his waist came through a jacket, and trousers and shoes from one file stood beside his legs. The game shapes Jason and Lucia with many small muscle joints under the skin, and a garment now follows all of them. In our game test on 23 December a denim jacket, trousers, shoes and a shirt sat on him with no skin coming through. A ragged edge at the back of the hem is still there. **Garments you saved keep their old fit:** choose **Edit the fit** and save once, or import them again. `garment_muscles=0` makes garments as 0.42.1 did.
- **Saved outfits are complete** (by thedarkthrust, [#112](https://github.com/Modmee/modmee-character-editor/pull/112)). An outfit you save from what your character is wearing now also takes off what is not part of it, such as the cap or the glasses of the outfit before. Outfits you saved with an older version load as before; save one again to get this.
- **Jewellery no longer undresses** (by thedarkthrust, #112). When Modmee put a necklace or a bracelet back on, the game could take off a top or a dress for it. Modmee now puts the garment back and leaves that one piece of jewellery off while the garment is on. In our game test of 23 December a top and a dress stayed on.
- **An outfit with a piece the game refuses.** One such piece, for example from a mod that is gone, and the whole outfit stays off. Closing F5 then leaves your character in the clothes F5 shows, or in those worn before if anything would come off. Our first repair failed in the game test, this second one passed it with 0.42.3. `refused_outfit=0` always keeps the clothes worn before F5.
- **More pieces go together.** A bra stays on under a bodysuit, a dress or a coverall (by thedarkthrust, #112). A swimsuit, a coverall or a dress can be picked together with trousers or leggings while the character wears a dress or a uniform of the game.
- **GTAFits: Starred and Save as a Modmee outfit** (by Yeager28, [#93](https://github.com/Modmee/modmee-character-editor/pull/93)). Click the star on a picture, or press <kbd>Insert</kbd>, to keep an outfit under **Starred**. **Save as a Modmee outfit** keeps the pieces under **Clothes → Outfits** without putting them on. If such an outfit has no trousers, shoes or underwear, yours stay on. In outfits for two, Modmee takes a garment in your character's cut.
- **Menu size** (by Yeager28, #93). **F5 → Settings → Menu size** makes the F5 menu smaller or larger, from 60 to 140 percent.
- **Their height too** (after an idea by melth-cmd, [#59](https://github.com/Modmee/modmee-character-editor/pull/59)). **Copy → Body** can bring the person's height as well. The switch is off by default. Jason never gets smaller than he is. As with any copy of a body, Modmee has to know that person's body first (**Saved characters → Read everyone once**, more than half an hour for everybody). The height itself was not seen in the game yet.
- **Eye colours on drives G: and T:** ([#135](https://github.com/Modmee/modmee-character-editor/issues/135)). F5 said `engine refused the pool file` when the launcher's folder was on a drive with one of these letters, or had letters outside English in its name. Eye colours, the own colours of imported clothes and imported characters should now load from there too. The new way worked in our game test, but on another drive: we have none with these letters. `hidden_drives=0` restores the 0.42.1 behaviour.
- **The F5 view stays on your character** ([#133](https://github.com/Modmee/modmee-character-editor/issues/133)). After a load or a mission with F5 open, the view could stay on an empty place or on somebody else until the game was started again. Modmee now lets go of that place and makes a new copy of your character. We could not make this happen ourselves, so please tell us if you still see it. `editor_copy_watch=0` restores the 0.42.1 behaviour.
- **Starred hairstyles stay in the list** ([#136](https://github.com/Modmee/modmee-character-editor/issues/136)). A starred piece that has only a number for a name, such as `Hairstyle 85CF0F27`, was gone after a restart when the game had not loaded it. It now stays in the list. If the game has not loaded it when you click it, nothing changes and F5 says so. A star from an earlier version comes back the first time the game has the piece loaded. In our game test with 0.42.3 two such hairstyles stood in the list after the start of the game and could be worn. `favorite_rows=0` restores the 0.42.1 behaviour.
- **Preview motion** ([#87](https://github.com/Modmee/modmee-character-editor/issues/87)) **is not fixed.** **Walk** and **Run** no longer switch off after a third of a second, but in our game test the model in F5 still stood there. F5 says so after two seconds. `walk_preview=0` restores the 0.42.1 behaviour.
- **Watches on Jason** ([#128](https://github.com/Modmee/modmee-character-editor/issues/128)) are not fixed. `modmee.log` now notes whether a watch you put on was taken off again, has no model or is hidden. Please attach the log if you see it.
- **Smaller fixes.** People whose label is in another script, such as Korean, Russian or Chinese, can be changed again and reset. The head of a copied person is found for more people, so changes from the barber stay with that look. The importer knows the two neck bones of Character Creator and iClone figures. A backup that was cut off, for example by a full disk, no longer blocks the next run of the character and picture tools. A character's place that failed saves in 0.42.0 had blocked, for example on a full disk, can be saved to again, two minutes after the last failed save at the earliest.
- The [release page](https://github.com/Modmee/modmee-character-editor/releases/tag/v0.42.2) says what was tried in the game and what was not.

**New in 0.42.1**

- **Imported clothes follow arms and legs.** The sleeves and trouser legs of a file without a skeleton are laid onto the character's arms and legs, and the cloth is lifted where skin would show through. Shorts, hats, glasses and shoes get their size and place from the body. A garment that lies on its back in its file is set upright. In the game this fitted Lucia; on Jason skin still came through, which 0.42.2 changes. `garment_fit=0` places clothes as 0.42.0 did.
- **Imported clothes keep their own colours** (experimental). A garment is worn with the colours and patterns of its file. If the game does not take its picture, the garment goes on in one colour, as in 0.42.0, and `modmee.log` says why. `garment_picture=0` always wears it in one colour.
- **Clothes you saved earlier stay as they are.** For the new fit and the colours, open the garment under **Custom clothing**, choose **Edit the fit**, save it and wear it again.
- **Gym locker and item wheel** (experimental, [#125](https://github.com/Modmee/modmee-character-editor/issues/125)). After some game starts they changed Lucia's clothes but no longer Jason's. Modmee now lets the game finish dressing both while it loads, and your look goes on after that. `start_dress=0` restores the 0.42.0 behaviour.
- **Eye colours next to other mods** ([#124](https://github.com/Modmee/modmee-character-editor/issues/124)). With ExtendedShops installed, F5 said "Unsupported pool loader". Eye colours and the own colours of imported clothes now also work next to mods that hook the game's texture search. When something else blocks them, F5 names the file it comes from. Imported characters still need ExtendedShops 1.2 switched off. `lookup_front=0` restores the 0.42.0 behaviour. The two mods were not tried together in the game yet.
- **Modmee next to another mod** ([#127](https://github.com/Modmee/modmee-character-editor/issues/127), [#129](https://github.com/Modmee/modmee-character-editor/issues/129)). When no key opens F5 and `modmee.log` says "leave mismatch", another mod has changed one of the game's functions Modmee checks. `lock_leave_front=1` lets Modmee start anyway. It is off by default. When the log says "enter mismatch" because another mod put an ordinary hook on that function, Modmee now starts by itself. Neither was tried in the game.
- **Tights under a dress** (by thedarkthrust, [#82](https://github.com/Modmee/modmee-character-editor/pull/82)). Dresses, rompers and jumpsuits can be worn together with tights, leggings and bikini bottoms, when the game keeps the two pieces in separate places.
- **Korean, and more Simplified Chinese** (by bscyn, [#121](https://github.com/Modmee/modmee-character-editor/pull/121), and BaiQiangLei, [#106](https://github.com/Modmee/modmee-character-editor/pull/106)). F5 has a Korean menu and a much larger Simplified Chinese one: **F5 → Settings → Language**. More of F5's labels now go through the language packs.
- **Sights on taller characters** (experimental, off by default, by thatcardoe, [#130](https://github.com/Modmee/modmee-character-editor/pull/130)). On a body taller than the original, the sights sat too high while you aim in first person. `ads_lift_down=1` lowers the body while you aim; the knees may bend.
- **Photo mode** ([#126](https://github.com/Modmee/modmee-character-editor/issues/126)) is not fixed. `modmee.log` now notes which rule of the game and which pieces of the outfit belong to an "unavailable". Please attach the log if you see it.
- **Smaller fixes.** A character you restore from **Recovery copies** shows their own picture again, not the one of the character who had the slot before. A piece of a FurrVI Studio look that you do not select no longer empties its place: what you wear there stays. Shared characters keep the name of a copied face in any script, such as Korean or Chinese. Saves that failed, for example on a full disk, no longer block a character's place for good. A character with a full stack of tattoos from a very old version can be saved again.
- The [release page](https://github.com/Modmee/modmee-character-editor/releases/tag/v0.42.1) says what was tried in the game and what was not.

<p align="center">
  <img src="assets/clothes-fit.png" alt="Imported boots, hats and shorts: 0.42.0 above, 0.42.1 below, where they sit on the body" width="860">
</p>
<p align="center"><sub>0.42.0 above, 0.42.1 below. Calculated outside the game, not game screenshots.</sub></p>

**New in 0.42.0**

- **Import more characters.** Modmee reads skeletons from Blender (Rigify), Daz, Maya, 3ds Max (Biped), MMD, VRChat, Valve games and Quaternius, hanging or bent arms, models in several parts, see-through materials, WebP pictures and compressed files. Of our 52 test characters 51 come in; 0.41.2 took 21. Models with up to 500,000 triangles are made lighter instead of refused. Character import still needs the optional setup below.
- **More clothes files open.** STL, PLY, compressed GLB and very heavy meshes: 80 of our 81 test files open; 0.41.2 opened 74. The importer also reads the colours of many files that came in white: progressive and CMYK JPEG, TGA, BMP and DDS pictures, pictures up to 8192 x 8192, pictures in folders beside an OBJ file and colours painted onto the points. In 0.42.0 the game showed these clothes in the wrong colours. [Formats and limits](GARMENT-STUDIO.md)
- **Imports seen from far away** (experimental). Imported characters and clothes tell the game their real size and which way their surfaces face. Before, the game could squeeze them into a small box from about 15 m on, or leave out patches. For older imports, save the garment again, or remove the character and import it again.
- **FurrVI Studio and VicePeds.** With one of them on your PC, **F5 → Clothes** has a row for it. Try on the looks you saved in FurrVI Studio and keep them as Modmee outfits. Open your Workshop projects and VicePeds characters in Modmee's importer. **Export** saves an import as a `.glb` file for the Studio or Blender. `furrvi_studio=0` turns this off.
- **The game's shops work over a look.** Hair, make-up, beards, nails, tattoos, piercings and earrings you buy show on the look and stay on. **F5 → Wardrobe** lists them. `salon_picks=0` restores the 0.41.2 behaviour.
- **Face sliders on more versions.** The jaw, chin, cheek, nose and lip sliders work on LMB 0.7 and 0.8, Vodka 0.9 and versions Modmee has not met before. `face_any_runner=0` uses only the versions it knows.
- **Your changes come back.** Body sliders come back after a load, at the start of a mission and when F5 opens ([#29](https://github.com/Modmee/modmee-character-editor/issues/29), [#36](https://github.com/Modmee/modmee-character-editor/issues/36), [#55](https://github.com/Modmee/modmee-character-editor/issues/55)), and stay while Jason or Lucia sleeps or has a shower. A copied head stays after a load and after switching characters. Hair and body no longer flicker around going to bed ([#46](https://github.com/Modmee/modmee-character-editor/issues/46)). Switches: `slider_return`, `rest_sliders`, `copied_head`, `sleep_look`.
- **Cutscenes.** For a save in which Lucia or Jason shows only hair, teeth and clothes ([#40](https://github.com/Modmee/modmee-character-editor/issues/40)), play that character for a few seconds with F5 closed: Modmee writes a backup file and stores their own body again. People of the world you changed keep their face, hair and body in the scene's clothes. Switches: `both_leads`, `npc_scenes`, `npc_own_face`.
- **Eye colours** work on LMB 0.7 and later and where the game's locked texture lookup was changed ([#104](https://github.com/Modmee/modmee-character-editor/issues/104)). ExtendedShops still stopped them; 0.42.1 changes that.
- **F5.** Modmee starts again on LMB and VIctory Suspect builds that stopped it with "outfit pool MISMATCH". Choose the controller buttons for F5, or none, under **Settings → Controller** ([#98](https://github.com/Modmee/modmee-character-editor/issues/98)). The mouse pointer stays visible when another mod hides it ([#111](https://github.com/Modmee/modmee-character-editor/issues/111)). The people list is no longer empty when only the program files were copied ([#109](https://github.com/Modmee/modmee-character-editor/issues/109)).
- **Experimental, off by default.** **Clothes → Custom clothing** can hang your imported clothes in the game's own wardrobe at home. It needs VISE 0.9.5 or newer and Clothing fit **Layered**. Back up your saves first.
- Most of these changes have a switch in `modmee.ini`: `0` brings back 0.41.2's behaviour. [Settings](#settings) lists them. The [release page](https://github.com/Modmee/modmee-character-editor/releases/tag/v0.42.0) says what was tried in the game and what was not.

<p align="center">
  <img src="assets/import-characters.png" alt="Six characters 0.41.2 refused and 0.42.0 imports, and the size and surfaces stored for the view from far away" width="860">
</p>
<p align="center"><sub>Drawn from what the importer writes, not game screenshots.</sub></p>

<p align="center">
  <img src="assets/game-salon.jpg" alt="A haircut bought in the salon over another person's look, in the game" width="860">
</p>
<p align="center"><sub>In the game: a haircut bought in the salon over someone else's look.</sub></p>

**Fixed in 0.41.2**

- **Swapped characters keep their look.** With Jason or Lucia in another person's look, the one you are not playing could go back to their own look when clothes changed, until you switched to them. Modmee now notices when the game re-dresses them while it dresses the one you play, and puts the look back. `own_target=0` in `modmee.ini` restores the 0.41.1 behaviour.
- **Jason keeps the look's hair.** When clothes changed on Jason in a whole look, for example a hat or glasses from the item wheel or a story outfit, the look's hair could come off and stay off from the second change on. It now goes back on. `look_redress=0` restores the 0.41.1 behaviour.
- **The other character keeps the look's hair.** After a swap, the main character you are not playing could show the look's face and clothes with their own short stock haircut. When the look has its own hair, Modmee now checks the hair as well and puts the look back. A haircut you chose on F5's Hair page still wins. `companion_hair=0` restores the 0.41.1 behaviour.
- **Wear in Custom clothing.** A garment you chose **Wear** for on Jason was dropped when F5 closed. It now goes on Jason as it does on Lucia. A **Wear** chosen more than 30 seconds before closing F5 is no longer dropped, and two garments worn in one visit both go on. If closing F5 also puts a changed outfit or a look on, the garment waits for that first, at most 10 seconds. `wear_waits=0` restores the 0.41.1 behaviour for that wait. Every result of **Wear** is shown the next time F5 opens and written to `modmee.log`, and Modmee looks again 5 seconds later and says if the game took the garment off. A **Wear** that waits for a loading screen, a save, a cutscene or an imported character now says why. Region colours now go on the worn garment.
- **Saving in Custom clothing.** Right after a save the page offers **Wear now**. With Clothing fit Classic or Solo, each saved garment offers **Switch to Layered and wear**, which switches to Layered and wears it in one press. Saving again after **Edit the fit** replaces that garment instead of adding a second one, unless it is worn. **Put back the last deleted** brings the old one back.
- **Game files.** Modmee also finds the game folder from Vodka's run command and from the Vodka launcher's settings in `%APPDATA%`. A folder you pick with **Choose the game folder** now comes before the folder Vodka reports. When vicerpf cannot extract a file, the message ends with vicerpf's own reason.
- These fixes were made from the code, players' reports and a video, and have not been tried in the game yet. If something still happens, attach `modmee.log` to an issue.

**Fixed in 0.41.1**

- **Custom clothing → Game files** finds the game folder when Vodka runs the game. **Choose the game folder** picks the folder with `packs.rpf` yourself; Modmee keeps it as `game_dir=` in `modmee.ini`.
- **Read them with my vicerpf.exe** calls vicerpf the way vicerpf expects and works without vicerpf's name list. When vicerpf fails, the message ends with vicerpf's own error. If your vicerpf is older than 0.2.1, the message says so. If the running game keeps `packs.rpf` locked, Modmee says so and writes `set-up-game-files.cmd` in `plugins\modmee_garments` to run once with the game closed.
- A missing garment carrier file, or one from another game version, is named in the message.
- Character import without its optional setup says what is missing in plain words. A saved garment that cannot be worn yet says to set up **Game files** once.

**New in 0.41.0**

- **Story and mission outfits.** A story or mission outfit could leave Jason or Lucia hollow, without a face, head or body ([#54](https://github.com/Modmee/modmee-character-editor/issues/54), [#40](https://github.com/Modmee/modmee-character-editor/issues/40), [#35](https://github.com/Modmee/modmee-character-editor/issues/35)). Modmee now adds only the missing parts after the game's garments, so the mission clothes stay on. `hollow_fix=0` in `modmee.ini` restores the previous behaviour.
- **Vodka 0.8.1.** The face sliders recognise the Vodka 0.8.1 renderer again, so face edits can refresh live.
- **New F5 layout.** Pages are grouped on one rail with a single status line and a shorter top bar. Esc or B steps back one level. Every slider shows its value. Saved outfits and saved characters appear as tiles. `ui3=0` in `modmee.ini` restores the previous layout.
- **F5 → Models.** Import a permitted local model as a playable character or as clothing, or search Sketchfab. **Your imported characters** lists each slot with its picture and credit. **Remove** moves a character out of the plugins folder without deleting it. At 8 of 8, **Import as character** asks which character to replace. Adding the character needs the optional character setup below. [Models guide](GARMENT-STUDIO.md#browse-models)
- **GTAFits.** A shirt can go over a bra, and other pairs the game wears in separate places stay together, such as a jacket over a dress. Whole looks now include hair, makeup, nails and tattoos. Couple looks preselect the pieces the page tags for your character.
- **Phone on taller bodies** ([#38](https://github.com/Modmee/modmee-character-editor/issues/38)). With `phone_cam=1` in `modmee.ini`, the camera keeps the phone in view on a body taller than the character's own. It is off by default.
- **Saved characters.** Includes the 0.40.1 fix: a full character loaded under **F5 → Saved characters** keeps its saved clothes when F5 closes.

**Character import needs an optional setup.** **I have permission / Add character** runs the character tools from this release's `tools` folder. They need 64-bit Python 3.12 with NumPy, SciPy and Pillow, the six decoded rig files and three user environment variables: `MODMEE_MODEL_PYTHON`, `MODMEE_CHARACTER_PACK` and `MODMEE_FR1_RIG`. Without them the import stops with `Could not finish: Character import needs its optional setup (Python with the character tools and six decoded rig files): see Playable characters in GARMENT-STUDIO.md. Garments work without it.` The character preview, clothing import and fitting work without this setup. [Playable character setup](GARMENT-STUDIO.md#playable-characters)

**Experimental.** Sketchfab sign-in opens in Modmee's own window. Signed-in downloads use the download the Sketchfab website offers, not Sketchfab's Download API. They have been checked in the game for clothing: downloaded models were fitted and saved as clothing. `remove_now=1` in `modmee.ini` frees a loaded imported character's slot at once. It is off by default, works only for characters imported with 0.41.0 and is untested in the game.

**Known issues.** A garment saved with 0.42.1 or older keeps its old fit, and one saved with 0.42.0 or older its one colour too, until you open **Edit the fit** and save it again. At the back of a jacket's hem a ragged edge of the trousers can show through, and a strip of the shoe at the inner ankle. **Preview motion** does not make the model in F5 walk ([#87](https://github.com/Modmee/modmee-character-editor/issues/87)). Life jackets, stiff vests and tops with a very wide hem can show a little more skin than in 0.42.0. Imported cloth is never see-through, and an imported garment has to be worn again after each game start ([details](GARMENT-STUDIO.md#limits-and-live-checks-still-needed)). If `modmee.log` says `IRIS: layout check failed`, eye colours do not change on that version of the game or runner. The **Default** card always gives Lucia the gold earrings ([#100](https://github.com/Modmee/modmee-character-editor/issues/100)). A removed imported character that the game has already loaded keeps its slot until the next game start.

Open **F5 → Clothes**. Browse community outfits, pick just the pieces you like, or fit your own model to Lucia or Jason.

| [GTAFits](https://gtafits.com/) | [Garment Studio](GARMENT-STUDIO.md) |
| --- | --- |
| ![F5 title search for blue across the Latest feed](assets/fits-search.png) | ![Custom clothing fit controls and a synthetic striped shirt](assets/studio-fit.png) |
| **GTAFits** → Latest, Jason, Lucia or Starred. Type `blue` to find titles like *Boardwalk Blues* across every page of that feed. Open a result, resolve conflicts and choose **Try on selected**. **Save as a Modmee outfit** keeps the pieces under **Clothes → Outfits**. | **Custom clothing** → Import a garment file. Choose the meshes, fit the garment, adjust its shape and recolour up to eight regions (the game does not show these colours yet). Save it in the selected lead’s library. |

*Offline F5 panel captures with synthetic examples. Actual listings change. Live fit, colours and clipping still need in-game verification.*

**Search stays local.** It matches partial titles, ignoring ASCII case, including handles written into titles. Only the loaded public feed is searched. **Paste outfit link** opens a specific public GTAFits outfit. Back to outfits keeps the query and page. Click the star on a picture, or press <kbd>Insert</kbd>, to keep an outfit under **Starred**. Use **Undo** before closing F5 to revert a try-on. [Review and try-on guide](EDITOR-GUIDE.md#gtafits) · [See a conflict selection in the offline panel](assets/fits-review.png)

**Bringing your own clothes?** Start with a self-contained GLB. Fit, preview and save locally. Wear needs Layered fit, free roam, a spare slot and matching files from your own game. FBX imports need local Blender. [Game file setup and format limits](GARMENT-STUDIO.md)

**LMB users** should [review the launch settings](#more-in-0410) before installing. Setup disables three optimizations and FPS may drop.

**Upgrading from a previous version?** Close the game and launcher, back up saves and profiles, and extract the whole ZIP to a new folder. Run **Install Modmee.exe** against the existing VISE folder. Install the complete editor so the garment helper and host list match the core. Keep the extracted folder for **Undo last install**. The picture builder can retry in software and switch between Edge and Chrome.

**Credits.** Public outfit listings and thumbnails come from [GTAFits](https://gtafits.com/) and its community. This is an independent integration with no implied endorsement. Garment fitting and colour work adapt [Vice City Studio by DVS-code](https://github.com/DVS-code/Vice-City-Studio) under GPLv3. [Adaptation notice](NOTICE-vicecitystudio.md) The importers for characters and clothes build on [VicePeds by FrosttysBots](https://github.com/FrosttysBots/VicePeds) (MIT). [Notice](NOTICE-vicepeds.md)

<p align="center">
  <b>An in-game character editor for GTA VI.</b><br>
  Press <kbd>F5</kbd> (on a controller: hold <kbd>RB</kbd>, then press D-pad <kbd>Right</kbd>) and reshape the character you play:<br>
  body sliders with the game's own names, size, bounce, clothes fit, skin tone, the game's own hair,<br>
  makeup, tattoos, clothes and jewellery, or the whole look of another adult of the game. People of the world too.
</p>

<p align="center">
  <a href="#install">Install</a> ·
  <a href="#what-it-does">Features</a> ·
  <a href="#the-f5-panel">The F5 panel</a> ·
  <a href="#with-a-controller">Controller</a> ·
  <a href="#settings">Settings</a> ·
  <a href="#found-a-bug">Report a bug</a> ·
  <a href="#build-from-source">Build</a> ·
  <a href="#licence-and-credits">Credits</a>
</p>

## More in 0.41.0

**Thank you to [worldsmith by worldsmithh](https://git.gtahub.st/WorldSmith/WorldSmithTrainerVI) and the WorldSmith contributors.** Their camera and distance targeting, tracking of displaced clothing, multilingual search, numeric entry and step controls, regional shape weighting and checks for module dependencies and exports inspired all six changes. Modmee implements these methods with its own editor, actor checks and packaging tools. No WorldSmith artwork or binaries are included. See the [full notice](NOTICE-worldsmith.md) and **F5 → Settings → Credits**.

[Read the editor guide](EDITOR-GUIDE.md) for Ctrl+K search, F3 numeric entry, F6 step size, regional shaping, nearby adult selection, wardrobe diagnostics and package checks.

**LMB performance warning.** Installing or repairing on supported LMB setups disables the bundled lock, job queue and frame heap optimizations for **every launch from the selected folder** until reverted. Setup may also disable conflicting recomp sync. FPS may drop. This release has no FPS fix or live performance results.

- **[Sharing and recovery](CHARACTER-SHARING.md)** — Save an edited NPC as one `.mmchar` file with its original snapshot and supported edits. Import adds a local copy. Press Enter on that copy to preview it. Recovery copies let you restore earlier versions.
- **NPC outfits** — Wardrobe edits keep the NPC's head and eyes when a shared item would have triggered the player fallback. The editor checks actor identity and outfit reads again before applying queued changes.
- **Companions and skin** — Each lead keeps separate saved proportions across switches. Scaling pauses when the companion is ambiguous. The editor discards late skin results if the selection changed.
- **LMB installer** — Applies local prelaunch lock settings on supported installations and preserves custom input on upgrade. Startup and missing clothing reports remain open ([#75](https://github.com/Modmee/modmee-character-editor/issues/75), [#76](https://github.com/Modmee/modmee-character-editor/issues/76), [#85](https://github.com/Modmee/modmee-character-editor/issues/85)).
- **[NPC variants](NPC-VARIANTS.md)** — Open F5 → Character → Any person → NPC variants. Preview a stock outfit or capture a nearby adult. Save multiple looks for the same model and outfit. Use [Saved characters](CHARACTER-SHARING.md) to share the original and private edits together.
- **Match limits** — Hidden face data can vary. Hair colour IDs are compared only. Partial means some fields were unavailable or different. Check the preview before applying a look to the whole model.
- **Jason's whole look.** With `body_meshes=0`, Everything keeps Jason's verified native torso and legs for same-rig looks, with or without donor clothes. Incompatible rigs are refused. The saved donor and default `body_meshes=1` stay unchanged.
- **Height.** Jason's slider now uses his native lower limit (at least 0.942). With a base of 1.000 the midpoint is 1.125. Saved heights remain absolute.
- **Barber mirror.** A compatible F5 haircut or dye can survive a stale preview when the mirror and player match the same look. Mixed or incompatible previews are still rejected.
- **VISE.** Built against the [0.8.0 SDK](https://github.com/letilav0/VISE/releases/tag/v0.8.0). The editor still supports ABI 1.1 with script ticks and natives. Imported characters require ABI 1.6 or later, the hooks capability and both hook functions. If a hook is missing, the editor remains available.

**Already included** from stable are Bounce recovery, barber previews, iris and face compatibility, wardrobe tools and closed-editor performance improvements.

**Limits.** In 110 of 540 simulated cases, outfit records were still incomplete. Those records cannot tell us whether a part disappeared on screen. Native weight and strength levels have no verified mapping to body presets. Offline checks cover both leads and simulated VISE hosts. Live rendering, barber purchases, cutscenes and police radio descriptions remain unverified. This build adds no dispatch changes, separate head on a Jason whole look, or extra chest or definition controls.

**Install and undo.** Use game build 1.0.2.1 on Windows x64. Close the game and launcher, back up saves and profiles, and extract the whole Universal ZIP into a fresh folder. Run **Install Modmee.exe**, check the destination and leave the optional VISE box clear. The optional upgrade includes VISE 0.8.0. Keep the extracted folder. To revert, close the game and launcher and choose **Undo last install** in the same installer. This restores installer changes only. See **START HERE.txt** for recovery and backup details.

## 0.38.5 · Barber, eyes, face sliders and gameplay performance

- Barber previews on swapped characters can now show compatible haircuts and dyes while keeping the selected body. Leave `dress_gate=1` enabled and set Hair to **Follow game hairstyle**. Explicit F5 choices still take priority.
- The editor recognises additional renderer layouts for iris colour and facial edits, including jaw adjustments. F5 warns when the renderer cannot refresh the face.
- Modmee skips redundant script lookups with F5 closed and waits for the game image during startup. Diagnostics now separate script lookup, body layers, menu controls and ViceNet.

The regression suite checks barber previews, face updates and camera release offline. Mouse smoothness while driving and in-game barber purchases still need confirmation.

## 0.38.4 · Bounce recovery when bones load late

If Bounce is enabled and finds no bones, Modmee now checks again once a second. When the bones load, Bounce can start without a slider change. This fix covers empty bindings only. It passed offline tests and still needs in-game verification.

## 0.38.3 · Save outfits to the GTA wardrobe

**Experimental.** Back up your saves before trying this. The slot checks passed offline. In-game saving and persistence after a reload still need confirmation.

1. Play as Lucia or Jason. In F5, choose **Clothes → Clothing fit → Classic**. Put on an outfit or load a Modmee preset. Keep the clothes you want and wait for the fitting to finish.
2. Open **Outfits → Save to GTA wardrobe**. This first press checks the ten personal slots for the character you are playing. It leaves the wardrobe unchanged.
3. Check the character and slot, then choose **Confirm GTA wardrobe save** within six seconds. Leave the page to cancel. A full wardrobe, duplicate outfit or changed selection stops the save.
4. Check the outfit at the in-game wardrobe before your next normal story save. Modmee checks the slot immediately after writing and never forces a story save. An interruption may leave a partial slot. If verification fails, Modmee blocks further wardrobe writes for the session.

The slot stores supported game clothes, accessories and their variants. Imported models, extra layers, custom dyes and body edits are excluded. Modmee presets remain separate shareable files.

## 0.38.2 · Faster character discovery

Modmee now reads just the character slots it needs when looking for Jason and Lucia. This removes a costly memory check that could run every script tick, even with F5 closed. Existing 0.38.1 colour and wardrobe observations still work.

The local diagnostic report shows the time per table read, completed scans, failed reads and controller searches. If the mouse still skips, save a report after driving with F5 closed and include your runner version. The performance fix passed offline tests. Its effect on mouse movement still needs in-game confirmation.

## 0.38.1 · Wardrobe and character performance

Wardrobe indexing and sorting now run in small batches. The full list can take longer to appear after loading. Body and face updates share a scan of Jason and Lucia's world copies. New copies may take several ticks to appear in a busy scene.

Hair collision and rig fitting stay active. Skeleton measurement logging is off by default. Add `rig_check=1` to `modmee.ini` only while collecting measurements. The local diagnostic report separates wardrobe work, lead discovery and updates, hair collision, rig checks and fitting. These times measure script work. Compare frame times separately when testing mouse movement.

## 0.38.0 · Wardrobe previews, body swaps and custom characters

- **Classic is the default.** It uses the game's clothing slots. A saved clothing mode still takes precedence. On a clothing card, click once to try on the piece. Choose **Keep** before closing F5 to apply it. Closing F5 during a try-on cancels the preview.
- **Lucia and Jason** are available under **Story Bodies** in the body picker. Preview the body, then choose **Apply body** or cancel.
- **Imported characters** prefer a working copy when a replacement has no usable meshes. If an existing numbered module needs updating, close the game and [refresh that slot](tools/README.md#import-a-playable-character). Keep a backup of your models.
- **Experimental layering is off by default.** Enable it under **F5 → Settings → Wardrobe → Layered clothing**. Up to four extra garments can follow a regular lead. A tee over a dress can clip at the waist and separate from the back while walking. Extra layers can reduce FPS. Switch back to **Off** to hide extra garments and keep your saved picks.
- **Build pictures** includes the 0.37.2 [download fix](tools/previews/README.md). Verified downloads can be reused.
- **Tattoos** can try a pair of compatible single designs in the same placement on a regular lead. Select the second design in F5 and close the editor to apply. The editor checks the preview before reusing the pair. Opaque designs can still hide each other. Saved selections stay separate.
- **[AutoFit](tools/clothing/README.md)** is an optional local converter for **Clothes → Import clothing**. Set it up separately with Python and your own game data. Imported pieces use the game's fabric. Standard clothing choices now work with the import controls enabled.
- **[Tattoo Studio](tools/TattooStudio.html)** opens locally in your browser from the extracted ZIP. Layer transparent PNGs on a texture or an embedded GLB material. Export a copy or save just the ink. Import the edited GLB as a custom character. The tool cannot draw directly on a stock character.

- Preview the selected walking style on the F5 model under **Preview motion** beside Walking style or in **Face → Preview studio**. Walk and Run request six seconds of motion. Stop, leaving the page or closing F5 ends the preview. The game may keep a frozen model still.
- A cancelled import or failed check before setup can be retried when the slot is still clean. The updated character module applies to new or reloaded modules.

### Clothing modes

In **Clothes → Clothing fit**, choose **Classic**, **Layered** or **Solo**. Solo hides outerwear during previews. In Layered mode, try a top with a shirt. Picking another shirt replaces the shirt. The game can still reject an outfit. During a pending fit check, allow up to three seconds before closing F5 again.

Imported characters have a separate **Clothes → Game wardrobe → Clothing fit** control. It starts in Classic. Game wardrobe changes on a custom model last for that session and are excluded from Save fit.

### Movement and tattoos

- **Movement** releases a borrowed walk on attack input and waits for a quiet interval before resuming it. This also runs while a custom visual model follows the player. Live combat transitions still need testing.
- **Tattoos** uses the same category bar as Clothes. With a card selected, use LB/RB, Left/Right or the arrows on the bar to browse body areas. The bar shows counts and marks areas with selected designs. Search across areas with terms such as `upper back` or `torso front`. Clear the search to return to your area.
- Different tattoo IDs can share a placement. Select the same style again to remove only that layer. **None** clears the whole tattoo category. Opaque artwork can cover other layers. The editor saves up to 64 tattoo selections per character. **Not confirmed** means the editor has no matching item in the preview. If the game drops a design during a fit check on a regular lead, the editor requests the previous look again. Some placements only accept one design.

The editor reduces repeated skeleton checks when a preview copy lacks facial bones. To test for stutter, repeat the same route on the same save with F5 closed, then with F5 open. If a hitch persists, use **Save local diagnostic report** and include the runner version and the action that triggered it. Live frame pacing still needs testing.

In free roam as Lucia or Jason, open **F5 → Character → Imported characters**, choose your model, then select **Play as [name]**. The panel shows progress and opens directly on **Body**. Esc cancels a pending load. Existing numbered modules need an [update](tools/README.md#import-a-playable-character) for same-session retries and Jason.

- Open **Face**, **Body**, the regional tabs, **Proportions**, **Fit** or **Clothes**. Drag a slider and right-click to reset it. The standard set includes 33 face controls, regional fat and muscle, proportions, height, shoulder width and arm length. Compatible models add iris, pupil, teeth and garment sliders. It changes the imported mesh from its original positions. Missing landmarks or bones limit which edits can be made. The results can differ from the original character’s morphs.
- A new fit starts with the active lead’s body settings. **Use Lucia body** or **Use Jason body** copies those values again. **Character → Save fit** stores changes separately for this model and lead. Undo and Redo affect this session. F5 or Esc closes the controls and keeps the model in play. Press F5 to resume or choose **Character → Return to Lucia** or **Return to Jason** to end the session.
- Models with named, separate iris, pupil or teeth geometry gain those size and position controls after conversion. Native skin effects remain unsupported on imports. Check the fit in motion and at different distances.
- **Clothes → Game wardrobe** lets you try game clothing and accessories over an imported outfit. Pick a category, open a style and choose a colour. Use **Remove game layers** to clear the preview. **Save fit** omits these temporary items. Some combinations can clip.
- The picker shows names, load stages and reasons for interruptions. After a save or a nearby outfit change interrupts the preview, the editor checks that the previous preview is gone and the model is safe to reuse. It can retry once automatically. Choose **Retry [name]** to try again. A character with unresolved ownership stays unavailable.
- The [local importer](tools/README.md#fit-clothing-and-accessories) supports layered textures, clothing, joint attachments and experimental fitting of selected local decoded items. Clothes become part of that model during conversion. Under **Clothes**, change the overall fit or adjust each mapped garment separately. Rigid accessories keep their joint binding. Clipping, weight changes and missing materials remain possible.
- On regular characters choose **Cards → Large** or **Styles**. Open grouped variants with the count on a card. **Failed fits → Show** brings back failed items for another try. Local picture generation saves partial progress and preserves a complete installed pack.
- **Face → Preview studio** offers camera directions, independent model turns and an eight-choice pose wheel for the preview.
- The editor has an experimental ScriptHook VI C interface. The normal installer uses VISE. Imported characters still need VISE hooks. See [build notes](REBUILD.md) for test coverage.

## 0.38.0-rc.4 · Proportions and skin

Open **F5 → Body → Proportions and skin** on Lucia’s or Jason’s regular body. Expand the row to preview changes. Use Undo to roll back a drag, or reset an individual slider to its original value. Character profiles and the Body section of saved looks keep these settings. Older profiles start with game defaults.

- **Bone proportions** adjusts waist size and each hip, thigh and calf separately. Lucia also has separate left and right chest controls. The range is 75–135%. The animation still controls limb length.
- **Clothes follow shape** adjusts available garment supports as you change proportions. Set it to 0% to use only the existing manual fit adjustments. Clothes without matching supports may still clip.
- **Muscle definition** selects the game’s own surface shading independently of shape. Game follows the original selection. Auto uses the muscle and body fat sliders. Both leads can select Smooth, Athletic, Six-Pack and Heavy. Lucia can also select Ripped and Bodybuilder. If the stronger definition is unavailable the editor tries Six-Pack, then keeps the original texture.
- **Stretch marks**, **Cellulite** and **Tan lines** adjust the opacity of built-in skin layers. Tan lines use the tank and shorts pattern. Matching stock layers are preserved. The editor waits for the game to request the masks.
- **Match head, torso and legs** uses measured colours to bring the upper and lower body closer to the head. It skips uncertain matches and respects a saved skin match from a copied body. The existing neck correction remains available with the slider at zero.

These controls are experimental on 1.0.2.1. Definition uses the IDs of native body pieces. Copies wearing the same pieces can share the shading, and a copied body may lack the required textures. The preview refreshes once after a choice settles. After leaving F5, the played character may need an outfit change before new textures appear. RC4 does not edit game archives or ship skin textures. In-game appearance and frame times still need verification.

### Blend imported body presets

1. After installing Modmee, select **Import shapes** in the installer. Choose one or more local JSON presets for [VICBBE by fxceless](https://github.com/fxceless/VICBBE/tree/c31e6df47184e6727af84181ffeb3f693c222311). The original files stay unchanged.
2. On the matching protagonist’s regular body, open **F5 → Body → Load shape library**. Use **Refresh shape library** to pick up later imports.
3. Set **Blend from current shape** to 25%, 50%, 75% or 100%, then choose a preset. Half strength moves halfway from your current sliders to the supported targets. Each click starts from the current shape. Use **Undo** once before comparing another strength. Save the result as usual.

The importer understands version 1 JSON with a name, gender and morph map. It translates 35 shared controls, including paired positive and negative values. Female-only sliders are excluded for male presets. Sliders missing from the file stay as they were. Values are limited to ±1.5 on import and to the available slider range on application. The importer also reads waist, butt, thigh, calf and compatible chest bone scales, the normal tier and the three supported detail strengths. It maps each paired scale to both sides. Numeric inputs blend with the existing settings. The definition is a discrete choice and switches at any blend strength. Jason uses Six-Pack for Ripped and Bodybuilder. Custom texture files, unsupported bones and unrelated settings are skipped. Reimport the original JSON to include these fields in an older shape. The old library entry stays available. Existing Modmee presets, full saves and alternate-body editing keep their own controls.

The [VICBBE source by fxceless](https://github.com/fxceless/VICBBE/tree/c31e6df47184e6727af84181ffeb3f693c222311/crates/vi-body/src) documents the native body piece, texture tier, garment helper and overlay identifiers used here.

The library holds up to 256 presets per character under `plugins/modmee_shapes`. Importing the same normalized preset again reuses its file. Loading the library is manual so ordinary gameplay never scans this folder. No VICBBE runtime, presets or game assets are bundled for this feature.

## 0.38.0-rc.2 · Saved characters, recovery and performance

On **F5 → Saved characters**, choose **Load from saved character** before selecting a slot. **All** restores the whole character. **Face** uses the saved face sliders and copied face, **Body** includes skin and body controls, **Hair** includes beard and dyes, **Cosmetics** includes nails and tattoos. **Clothes** and **Accessories** are separate. These controls use the regular body. Only All switches the base look. Missing selections in the chosen section return to that section's defaults. Undo reverses the change.

- Under **Surprise me locks**, choose **Keep** on any of seven sections. This also keeps the current base look so switching donors cannot replace a locked part. Settings are separate for the two protagonists for this session.
- **Restore last checked appearance** returns to the last F5 opening where Modmee could read the played character and verify the equipped body. Each character has a separate checkpoint in memory. Loading a save or passing a loading transition invalidates it. Keep named saves for long-term recovery.
- **Show → Recent** filters wardrobe cards to the last 64 distinct styles picked this session. The category, fit and search filters still apply.
- A failed look can release the editor and controls. An incompatible outfit pool stops clothing operations and writes a local compatibility report. Mission recovery checks once more after a change settles in case the body disappeared late.
- Background catalogue reads run in smaller batches. Gameplay timing excludes the editor and its camera. **Save local diagnostic report** writes build checks and timing totals to `plugins/modmee_diagnostics.txt` without names, paths or raw log contents. Nothing is sent. Script timing is different from FPS. Mouse smoothness still needs live testing.
- **Build pictures** uses the Windows TLS defaults and can retry a failed negotiation with TLS 1.2. It checks certificates and file hashes. A failure names the host. A retry reuses previously verified downloads.

### Appearance persistence

This is a test build. Keep a separate save. The editor uses existing profiles and does not require a reset.

- Salon previews now include makeup, nails, brows and facial hair where supported. Accept or cancel in the game as usual. The game controls purchases.
- After a character switch, the companion can use saved styles and body sliders while retaining the game’s outfit. A new outfit or load invalidates pending changes.
- The editor keeps the models needed for saved NPC hairstyles available while the game controls clothing. A newer haircut or headwear can take priority.
- Fully clothed copied looks skip automatic extra body layers. This is an experimental change for the reported NPC reactions. Its effect on NPC behaviour needs a live check.

[Verification steps and limits](REBUILD.md#appearance-persistence-checks)

## Changes in 0.37.1

* **Build pictures** in the Windows installer renders item cards locally. After installing Modmee, close the game and launcher, select the game data folder and confirm the tool downloads. Allow 20 GiB of free space and tens of minutes for the first run. Run it again to resume. [Local picture guide](tools/previews/README.md)
* The wardrobe reads verified cards on a background thread. No new screen captures are taken, even with an older configuration. The ZIP includes no pre-generated card pack.
* Search for an item to see available ways to wear it. Supported tops can have separate style choices. Star a particular style with **Insert**. Each choice must pass the wardrobe’s fit, slot and single-piece checks. One illustration may cover multiple styles.
* Closing the panel reduces desktop polling. For a stutter report, include the `gameplay timing` line in `modmee.log`, whether F5 was open, and whether the camera was controlled by a mouse or gamepad. Script tick timings measure Modmee work separately from displayed FPS.

### Wardrobe and installation changes from 0.37.0

- The [open-source installer](installer/) finds existing VISE installations, backs up changed files and supports Undo. The optional VISE update is included for offline installation.
- Click the star on a wardrobe card or press <kbd>Insert</kbd> to favorite the displayed style. Select **Show → Favorites** to see your picks. Stars are shared across characters and saved locally in `plugins\modmee_favorites.txt`. A starred piece stays in the list after a restart; what the list needs for that is kept in `plugins\modmee_favorite_rows.txt`. If the game has not loaded the piece, a click changes nothing and says so. Selecting a star leaves the outfit alone.
- Type words in any order, such as `gold ring`, or enter an eight-digit item ID. An empty category lists matches elsewhere on the page. Choose **All** to leave the favorites filter.
- Use **Local item pictures** to show or hide the stock pack. Missing pictures keep their category labels.
- Surprise Me, the clothing preview and saved looks share garment defaults for clothes that require a specific style. Explicit styles from the game are preserved.
- The editor checks profile data before restoring it and shares more of the preview, save and recovery code across characters.
- The importer supports two ways to play a custom character on compatible VISE builds. See [import instructions](tools/README.md) and [build and test notes](REBUILD.md).

### Universal Windows download

1. Close the game and extract the whole **Universal** ZIP into its own folder. Run **Install Modmee.exe**. The installer works offline with an existing Windows x64 VISE installation.
2. Check the detected folder. If needed, drag a runner folder onto the installer or choose **Browse**. Pick one destination when several are found.
3. The default keeps your current VISE runtime. Select **Also update VISE to 0.8.0** to upgrade an older supported runtime. Confirm the file list. The installer keeps the launcher, input proxy, saves and numbered character slots in place. On supported LMB versions, review the local lock settings below.
4. Start the game, check F4, then try F5 in free roam. For a manual editor-only copy, merge `payload\editor\plugins` into the folder containing `vise_core.dll`. Manual copies have no automatic backup.

To undo, close the game and reopen the same installer. Choose the same folder and **Undo last install**. Backups are under `Modmee-backups`. **Recover** resumes an interrupted rollback. Later edits are protected. The ZIP includes the complete Modmee source in `Modmee-source.zip`.

### Larp More Better (LMB)

LMB 0.5.1 and 0.5.3 experimental ship VISE 0.3.1 in `bin\vise`. The base editor uses ABI 1.1. Imported characters require ABI 1.6 or later with hooks. The optional upgrade uses [VISE 0.8.0](https://github.com/letilav0/VISE/releases/tag/v0.8.0).

1. Close LMB and select the folder containing `larp-launcher.exe`. Install VISE separately if necessary. Check the active location in `vise.log`. Supported layouts are [VISE directly in `bin`](https://github.com/letilav0/VISE/blob/v0.8.0/docs/launcher-integration.md) with `xinput1_4.dll` or `bin\vise` with `bin\mods\vise_loader.dll`. Setup also checks `bin\larp.exe` and `bin\version.json`.
2. Review the confirmation. **Install Modmee** backs up and applies `LARP_TTAS_SPINFIX=0` before the next launch, including on a repair or optional VISE upgrade. If the active config opts into recomp sync, the installer also sets `LARP_RECOMP_SYNC=0` without changing other modules. Conflicting values are replaced. This disables queue and frame heap optimizations as well. Performance may change for all launches in this folder.
3. Launch normally. Reopen the installer after resetting settings or changing LMB versions. Nothing runs in the background. Manual plugin copies, direct engine launches, external wrappers and unrecognized layouts are outside automatic support. Close the VISE menu before pressing F5.

| Detected LMB | Settings beside `bin` |
| --- | --- |
| 0.6.0 and 0.6.3 | [Desktop](https://github.com/larp-more-better/larp-more-better/blob/v0.6.3/launcher/apps/larp-launcher/src/frontier.rs#L676-L685) and [stock launcher.cmd](https://github.com/larp-more-better/larp-more-better/blob/v0.6.3/packaging/frontier-launcher/bin/launch.ps1#L1488-L1513) apply `env.ini` overrides last. |
| 0.7.0 experimental, hotfix1 and hotfix2 | Desktop reads [schema 1 lmb.toml](https://github.com/larp-more-better/larp-more-better/blob/v0.7.0-experimental/launcher/apps/larp-launcher/src/frontier.rs#L1603-L1616). Setup writes `LARP_TTAS_SPINFIX = "0"` in `[overrides]`. Finish any pending settings migration first. Hotfix support is based on package metadata and guides. |

**Undo last install** restores unchanged settings or removes a file created by setup. If the launcher has since rewritten that file, Undo leaves the later edits intact and reports the path. Compare with the original in `0.bak` when present and restore only the affected keys. See [START HERE](installer/START.txt) for conflicts and manual recovery. No launcher or game binary is modified.

If F5 fails after core initialization, check the active `plugins\modmee_diagnostics.txt`. An **enter mismatch** can result from [LMB's default lock optimization](https://github.com/larp-more-better/larp-more-better/blob/v0.6.3/apps/larp/src/hooks.rs#L3817-L3849). Check the matching runner log and follow the [reversible configuration steps](installer/START.txt) before launch. An optional [sync optimization](https://github.com/larp-more-better/larp-more-better/blob/v0.6.3/crates/larp-recomp/src/sync.rs#L1017-L1047) can also change either lock. The editor still stops on any failed validation. These settings need in-game confirmation.

For a short list, save diagnostics under Saved characters after indexing. Include the version numbers, scan status, counts and one missing item. A partial scan retains verified rows. An unavailable scan provides no extra rows. Ready describes indexing health, not coverage of every pack or filter.

With a verified custom slot installed, open **F5 → Character** as Lucia or Jason. **Play as [name]** keeps the story player in control and mirrors the pose. **Switch bodies** switches control and has no story inventory or imported model sliders. Use Esc to cancel a pending load. To update an existing module close the game and run the local importer with `--refresh-slot N` for its slot.

## Compatibility

Modmee tries each feature on the running game. There is no list of allowed builds.
Face edits use the renderer's refresh interface when available, with a fallback for compatible renderers.
If an interface or data layout differs, the affected feature can be unavailable. Check `modmee.log` for the reason.

## New in 0.36.4

- Jason keeps the selected person's appearance when his outfit changes or the person leaves the area. A retry uses the recorded look, even when someone else uses the same model.
- Open **F5** to reselect the look or choose **Back to the original Jason**. Automatic retries stop after six attempts. If the game refuses the change, you can try again.

## New in 0.36.3

- Select a saved outfit to put it back on, even when the character file already lists it. Outfit fit rules still apply. A later shop change can replace it.
- Clicking a haircut selects it. A preview alone does not save a haircut.
- During a character switch, a brief press of the editor key can open the panel once the new character is confirmed. If the handoff takes longer than two seconds, press the key again.
- Eye colour checks the launcher’s game directory and game packs. Retry Preview after the game data becomes available. Unknown renderer layouts still disable eye changes.
- If the people list is missing, restore `modmee_people.txt` beside `modmee.asi`. The editor retries automatically.
- World appearance updates avoid repeating full crowd searches for an absent person. Reordering the same outfit pieces no longer restarts character appearance retries.

## New in 0.36.2

### Clothing filter

Open **F5 → Settings → Wardrobe → Clothing filter**. You can also use the switch in **Outfits** or at the top of **Clothes**. If Clothes opens on the item you are wearing, scroll up to see the switch.

- **Fits body** shows compatible cuts for the current body, including a copied body. It uses the game’s catalogue and cannot guarantee a perfect fit on a reshaped character.
- **All clothes** prefers matching cuts and lets you try other cuts. Incompatible pieces may clip or leave gaps around the body. This remains the default for new installations.

Changing the filter leaves your outfit on. The choice applies across characters and persists as `wear_any` in `modmee.ini`. Saved outfits keep their body restrictions.

## New in 0.36.1

### Iris colour for Lucia and Jason

Open **F5 → Face → Iris Colour** while playing either character. Each character keeps a separate colour, including when wearing a supported copied head.

1. Release the colour wheel to preview a shade, or set **Red**, **Green** and **Blue** and choose **Preview RGB**.
2. Choose **Apply to the irises**. Wait for the saved message, then close F5 to see the colour on your character.
3. **Reset preview** shows the original eyes in the editor and keeps your saved choice. **Reset irises** clears that character’s saved choice. Close F5 to restore the original eyes in gameplay.

The editor checks the eye texture on the current character before saving. A copied head can use a different eye texture. If the texture is unrecognised, shared or unavailable, the editor leaves it alone. This feature was tested in game on build 1.0.2.1.

Each game session can load up to six new preview textures and up to sixteen new iris textures in total. Once previews run out, **Apply to the irises** can still check and save a colour while space remains. Reusing a loaded texture uses no additional slot. Modmee stores colours in `plugins/modmee_iris.tsv` and generates local texture files in `plugins/modmee_iris/`. It leaves game archives unchanged.

## New in 0.36.0

### Copy one part of a look

Open **F5 → Someone's look**, choose a **Copy** mode, then select an adult from the list or choose **The nearest person** within four metres. The line below the choices shows which parts you have on.

| Copy mode | What changes |
|---|---|
| Everything | The person's whole look, outfit and available walking style. |
| Clothes | Their outfit and accessories. Your head and body stay in place. |
| Body | Their body shape and skin. Your head, hair and clothes stay in place. Turn on **Their height too** to bring their height as well. |
| Head | Their head and face. The head must match the body's sex. |
| Hair | Hairstyle, hair colour, beard and eyebrows. |
| Makeup & tattoos | Makeup, nails and tattoos. |
| Walk | Walking style. You can also choose your own walk under **Fit and motion**. |

Press **Ctrl+Z** to undo the last copy. Use the character's own row to restore one part. **Back to the original** restores the original character. Clothes changes no longer reapply a copied body after you restore the original.

### Fine-tune the fit

- **Skin match** follows the head and body you actually wear. Choose **Body to head**, **Head to body** or **Off**. Adjust **Match strength** if the neck still shows a seam. Skin match adjusts brightness, so undertones can still differ.
- **Face → Teeth** adds automatic fitting for a copied head and manual position controls.
- **Body → More** uses the included slider lists or an existing personal list. The editor loads these automatically.
- **Fit and motion** has the fit of the clothes, the build and the walking style. Use the clothing filter to limit the wardrobe to matching cuts.
- **Walking style** uses speed settings by default. Full walk animations are experimental and off by default. Combat transitions still need in-game verification.

## Fixed in 0.35.2

- Switching from a one-piece to separates restores a compatible top or bottom from wardrobe history or the character's original outfit when available. The editor also checks that a new top leaves existing pants in place.
- Custom waits for saves and fitting to finish. It can follow a clothing kit to a single editable component. Fixed textures and kits with several possible targets still need stock colours.
- Saved NPC looks check the selected head, torso and legs before applying a replacement. The editor keeps the previous outfit if a required mesh is missing from the loaded collection.

## Fixed in 0.35.1

- Custom is on individual clothing and accessory cards. Click the button to equip the displayed style and check its colour layers. Hover over the button on a supported worn item for a compact wheel.
- The Clothes list refreshes when an item becomes editable. A layer refresh no longer discards clicks on Surprise me. Random outfits use the same fitting checks as individual picks.

## New in 0.35.0

- Hover over **Custom** on an equipped garment to reveal its live colour wheel. Click **Custom** for RGB sliders and the original colour.
- The wardrobe resolves competing layers before equipping a piece. A saved bra can no longer displace a newly chosen T-shirt when the outfit order changes.
- When fitting a garment on the current story character, Modmee checks the worn pieces. If the game drops the new garment, the editor requests the previous outfit again. A pending fitting keeps the earlier outfit for character autosave.

## Fixed in 0.34.2

Click a fitted clothing card or swatch once to wear it on Lucia or Jason. Keyboard and controller navigation still previews items. Press **Enter** or **A** to keep the preview. Undo restores the previous selection.

Picking a separate top or bottom clears a conflicting one-piece outfit. A new dress, swimsuit, coverall or uniform replaces incompatible separates. If an older profile has both saved, choose the piece you want once to resolve the conflict.

F5 reads `plugins/modmee_thumbs/stock.msc`. See the [current local picture guide](tools/previews/README.md).

## Fixed in 0.34.1

Clothes now offers Garment RGB only when an equipped piece has editable colour layers. Shared texture controls have been removed from Clothes.

Choosing a new item in Tops takes off a hoodie or sweatshirt. Picking a top or shirt also takes off a custom-dyed outer layer that would cover it. Cancelling the preview puts your outfit back. You can put the outer layer on again with its session colour.

## New in 0.34.0

[Save shared colours in F5](tools/README.md#shared-colours-in-f5). Set up the profile once, pick eye colours in Face or set fabric colours in the helper, then apply it to a separate test installation with the game closed. Shared maps load at startup and affect matching NPCs. The helper keeps backups and supports restoring the originals. Live Garment RGB remains available for editable layers.

## New in 0.33.0

[Export stock eye and fabric colours](tools/README.md#export-stock-colours) with a local Python tool and the F5 wheel or RGB sliders. These shared texture copies require separate installation after closing the game. They may affect matching NPCs. Offline checks cover file integrity and protected pixels. In-game use remains unverified.

The playable importer now accepts explicit skeleton joint names and checks replacement textures before installation. An accessory update that is still loading when you close F5 now preserves the player's jacket.

## New in 0.32.0

**[Import a playable character](tools/README.md#import-a-playable-character)** with the included Windows module and Python tools. Fit a compatible GLB, glTF or VRM, replace its textures and select it in F5. This experimental feature requires six local game reference files, the FR1 rig, Lucia and a compatible VISE host on 1.0.2.1.

## Clothing colours and imported textures

### Dye an equipped piece

On Lucia or Jason, open **F5 → Clothes** or **Jewellery and accessories**. Click **Custom** on an item card. This equips that style and checks its colour layers. If Modmee finds an editable layer, it opens the wheel and RGB sliders for that piece. If the game has no matching layer, the item stays equipped and a message explains why the wheel is unavailable.

On an equipped item with an editable layer, hover over **Custom** for a compact wheel. Drag the outer ring for hue and the centre square for saturation and brightness. The preview updates as you drag. Click **Custom** for the larger wheel, exact RGB values from 0 to 255 and **Restore original colour**. Choose **Done** to return to the list. Close F5 and give the player a few seconds to finish dressing.

- The dye lasts for this session. It is separate from the outfit file. The preview under **Any person** stays on the editor copy and is discarded on close.
- Only pieces with editable colour layers support live dye. The wheel sets the layer colour. Lighting, fabric detail and patterns can change how it looks. Some layers have little visible effect. The editor skips ambiguous matches, and pauses changes during saves and character transitions.
- For other designs, select a named item under **Clothes** or **Jewellery and accessories** and open **Colours & patterns**. Its wheel sorts existing presets by their colour names. Pick one to try it on. **Default** restores catalogue order.

### Work on a custom model

The [GLB colour tool](tools/README.md#edit-imported-materials) connects to **F5 → Character → Imported materials**. Replace a base texture or give irises, shirts and other regions on one texture independent RGB controls using masks. Use **Face → Imported Iris RGB** for materials or regions named Iris. Export writes a new GLB. The included `pack.py --edit` command converts that copy for play. Stock eyes do not expose the garment colour layer. Use the separate stock export tool for supported game eye maps.

### Wardrobe fixes since v0.31.21

Accessory Undo and Redo now keep the most recent colour when a previous change lands late. Closing F5 preserves the pending choice through partial outfit reads. Retrying a missing accessory waits for a clear jacket read and keeps newer jacket and watch choices.

## New in 0.31.21

- **Shirts and jackets.** Undo now restores the original shirt on the editor copy after consecutive picks. Keeping a shirt and quickly trying an accessory is less likely to leave your jacket or hoodie hidden.
- **Accessory previews.** Back now finishes cancelling the previous try-on when you switch categories. Caps and helmets remember the headwear they displaced. Returning a temporary wrist edit to Own lets the game choose your watch again.
- **Known issue.** Angular Lines can still float above Lucia's scalp.

## Previously in 0.31.20

- **Body presets for Lucia and Jason.** Open **Body presets** from the Body page to preview a different build with your current head, hair, makeup and outfit. Choose **Apply body** or **Cancel preview**. Check the neckline in the preview and adjust skin tone manually if needed.
- **Haircuts.** Select **Follow game hairstyle** on the Hair page to clear just the cut. Keeping a haircut now saves the choice. Switching colour back to **Own** is less likely to bring a previous haircut back. Modmee pauses fit changes while the game controls sleepwear.
- **Tattoos.** Removing one tattoo now leaves the others in place. Individual removals survive closing F5, saving and reloading.
- **Clothes and accessories.** Cancelling a shirt preview by removing a watch now restores the outer layer, even when another shirt is loading. Undo and Redo handle more wrist, cap and helmet combinations.
- **Outfits.** Browse saved outfits 40 at a time, with room for up to 99,999 files. If a file changes after you open the list, Modmee refuses to remove the changed file.
- **Nearby people.** Copying a person now checks that the same person is still there. If Modmee loses track of them, stand beside them and try again. Saved NPC edits share a single search through the character list.

**Known issues.** Angular Lines can still float above Lucia’s head. Check the preview before keeping a cut. Some clothing combinations can clip, and a wrist item can still disappear after a later outfit change. Undo can also miss a previous shirt. Reports of invisible characters in cutscenes and Lucia’s outfit resetting when Jason changes accessories remain open. See the [optional local observations guide](tools/local_observations.md) for colour estimates and alternative states. No measurements are bundled for those options.

## New in 0.31.19

- **Watches and bracelets.** Remove a watch, then immediately try a bracelet on the other wrist. Cancelling the preview keeps the watch off and restores the original bracelet. You can still pick the watch again.
- **Keeping a try-on.** If the preview shows only your new watch or bracelet, keeping it saves that choice. When both pieces fit, you keep both.
- **Clothing resets.** Resetting a different category while a wrist change is loading keeps your wrist choice. A reset that changes the wrist itself still takes effect.
- **Stalled previews.** If the wrist selection is already empty but the preview still shows the removed item after three attempts, press **Default** in Watches to request one more update. Repeated presses during that retry do not queue more changes.

## New in 0.31.18

- **Items wheel.** Undoing an accessory change while the next outfit is loading now restores the pieces you had equipped. Older requests are discarded when you make a newer choice.
- **Watches and bracelets.** Remove a watch in F5 while keeping a bracelet on the other wrist. Cancelling another watch preview or quickly changing clothes now keeps the watch off, even if you close F5 straight away. You can still select it again.
- **Jason in shops.** Modmee skips a redundant outfit change that could override a newer watch preview or cancellation.
- **Jewellery after F5.** If the game leaves a piece out of the outfit you confirmed, Modmee no longer requests it again while that outfit is current.
- **Cutscene diagnostics (#40).** Outfit logs now distinguish characters and loading sessions to help investigate missing pieces on Lucia. She can still appear incomplete during cutscenes.

## New in 0.31.17

- **Body sliders (#41).** Open **Body** in the player or NPC editor to find all seven groups again when the control list is loaded.
- **Items wheel (#36).** Armour, gloves, bags and belt attachments now keep your selected body. If the game resets saved sliders, Modmee waits for the last queued outfit to settle before trying to restore them.
- **Story looks (#35).** Automatic body repairs preserve the selected look so a temporary fallback can no longer clear that selection. A separate session-load problem could still affect how the face appears.
- **Lucia after cutscenes (partial progress on #40).** When the game leaves Lucia's world copy incomplete, Modmee can restore missing body parts while keeping her mission clothing. Recovery needs consistent outfit readings and stops if the actor or outfit changes. Lucia can still appear incomplete during the scene.
- **NPC editor.** Changing the selected character or closing the editor clears pending confirmations. Old clicks and slider drags no longer carry over to a different character or control list.
- **Wardrobe and hair.** Cancelling a try-on restores the previous outfit more reliably, including when switching caps or hair fit. Filtered previews respect Undo and Redo. **Surprise me** clears the wardrobe search, and hair search can show matching styles when no colour preset matches.
- **Mullet fit** appears under Hairstyle and Hats when the saved Platinum Undercut Mullet would float on a female body. **Fit to head** shows Choppy Mullet with or without a hat and leaves your saved cut and colour settings intact. Choose **Original cut** to see the saved style for the rest of this session. Lucia and Jason have separate switches.

## New in 0.31.16

- **Items wheel.** Changing a hat, glasses or face covering could bring back Jason's or Lucia's original appearance. Modmee now keeps the selected look when the game sends an outdated outfit with an accessory change. If you change your mind while an item loads, the last successful choice stays in effect until the new one is accepted.
- **Wardrobe.** Jason's selected look now survives more clothing changes, including cases where the game reports the head late.
- **Hair colour.** In **Hair and beard → Hair colour → Custom**, choose a **Base**, select **Separate tips** and pick a colour under **Tips**. **Linked tips** follows the base colour. Adjust **Streaks** from 0 to 100% to change how strongly the strands differ. **Advanced** lets you edit individual groups and sections. The effect depends on which groups the hairstyle uses.
- In **F5 → Someone's look**, search for **M7 Mara**. Choose **Everyone** to see both men, the guard, the leader and the woman. You can also search by model name. These are model choices. The game still has to supply a usable adult appearance for each one.
- On **Face**, select **Freeze pose** to hold the editor copy still. Adjust sliders or rotate the camera, then select **Resume movement**. Closing F5 or replacing the copy releases it. This option requires a ready preview and is unavailable when editing the player directly.
- More wardrobe pieces appear as the game checks them in an empty outfit. In the relevant category, search by name or enter the eight-digit item ID with or without `0x`. For example, **Chase Fox**, `C69879C5` and `0xC69879C5` all find the same mask. Body and outfit restrictions still apply. Belt attachments are under **Clothes → Other**.

F5 imports saved Modmee characters. The experimental [GLB preparation tool](tools/README.md#prepare-a-character-for-offline-fitting) runs separately and prepares a copy for offline fitting. For a playable GLB, use the [character importer](tools/README.md#import-a-playable-character) and choose **Play as [name]** in F5.

## New in 0.31.15

- **Missing body parts in bed.** Modmee checks what the player and companion actually have equipped. If it recognises a story character missing their head, torso and legs, it restores the missing body parts while keeping the game's sleep outfit.
- **Custom looks.** A temporary hide or an incomplete outfit record could switch a character back to their original appearance. Modmee now keeps a verified custom look, including Mandy on Lucia.
- **Jewellery.** Saved necklaces, watches, bracelets and rings can return after a wardrobe change or reload. Modmee respects explicit removals and leaves a new item or variant in place.

Back up your saves before updating. These fixes passed offline tests. The test build loaded in Vodka, and the reported bed and wardrobe transitions still need in-game confirmation.

## New in 0.31.14

- **Hair and beard** now includes game hair colour presets. Choose **All hair** or a strand group, then **Full length**, **Roots**, **Upper**, **Lower** or **Tips**. The effect depends on which groups the hairstyle uses. Some cuts offer a better match for the current body or hat.
- In **Clothes**, pick a piece and open **Colours & patterns** to browse the game's variants. This also fixes the missing waist on the Worn Casual Shirt when its default state was invalid.
- Search **Masks** for **Mascot** to try the extra mask entries. Some pieces only fit particular heads or outfits.
- **Body** follows **Face**. Saving a custom character leaves other people alone. To update matching NPCs, use **Apply to all** in the NPC editor and confirm.
- Improved phone grip for swapped characters and corrected the thumbnail status when picture creation is disabled.

Some cuts made for another head can still float.

## New in 0.31.13

- **Face sliders on LarpCity.** Some renderers upload the edited face in two steps. Modmee now handles both upload paths for the 17 jaw, chin, cheek, nose and lip controls. It checks that the current character still wears the same head immediately before writing. The other 19 controls use the skeleton.
- **Hair under hats and helmets.** The head collision shape now scales along its length as well as its width. Gameplay and F5 use separate collision sizes. The standing height adjustment now follows changing animation buffers and waits when the skeleton and animation disagree.
- **Keep the F5 startup fix.** Close the game and merge the release's `plugins` folder beside `vise_core.dll`. Replace both `modmee.asi` and `modmee_core/modmee_core.dll`. Keep your settings and saved characters.

Offline checks covered all 36 controls and eight Windows renderer variants, including LarpCity 1.3.0 and 1.3.1, CNF-Larp 1.2.0 and Vodka 0.6.3. Visible results still need in-game checks on each build. If the face stays unchanged, include the `face display:` lines from either log and your launcher and VISE versions. For hair or hat alignment, include `height sync:` and `hair hit:` lines from `plugins/modmee.log` and the outfit and height used.

## New in 0.31.12

**F5 startup fix for Vodka and LarpCity.** Some ZIP tools give the extracted DLL a local time in the future. Earlier loaders could then wait hours before starting the editor. The plugin log stopped at `loader started` and a fresh install never created `modmee.ini`.

The loader now checks that the file has finished copying using elapsed time. It retries a busy file and reports missing files in the log.

Close the game before updating. Merge the release's **plugins** folder into the folder containing `vise_core.dll`. Replace **both** `plugins\modmee.asi` and `plugins\modmee_core\modmee_core.dll`. Keep your settings and saved characters. After launching, look for `core loaded, init=0` in `vise.log` or `init=0` in `plugins\modmee.log`.

This update changes startup only. We are investigating reports about face morphs on LarpCity 1.3.0.

## New in 0.31.11

- **Someone's look** brings the selected person's face, body and outfit together by default. Use **Copy clothes** to change just the outfit. Selecting the same person again also requests their clothes again.
- **After sleep**, an explicit outfit change can replace the bed outfit for the current character. Opening F5 alone leaves sleep and shower clothing under game control.
- **F5 input** now covers menu controls and keeps blocking game shortcuts while the preview waits for its script. On close, held controller buttons are released individually.
- **Body dots** start off. Click **Dots** to enable them.
- **Jaw and chin sliders** move the skin less near the teeth. Height changes reach the clothing update sooner.

## New in 0.31.10

- **Face sliders on Vodka 0.6.3** now refresh the close-up face after an edit. This fixes a case where moving the jaw slider changed the mesh but left the screen unchanged. Existing LarpCity support stays in place.
- **Jason's F5 preview** now carries the selected look into the game when the game supplies the clothing. Previously the editor could reapply Jason's old face and hair instead, then repeatedly try to put the selected look back.
- **Controllers on Vodka** can now open and navigate F5 with a PlayStation controller. Modmee also asks the game to ignore overlapping actions while the editor is open.

We tested the jaw slider, Jason wearing Noah's look and a Bluetooth DualSense Edge in-game on Vodka 0.6.3. LarpCity 1.3.1-rc.4 passed the offline renderer check. Other builds and looks may behave differently.

## New in 0.31.9

**Experimental. Back up your saves before using Modmee.**

- Jason and Lucia now keep separate slider reset histories. The editor checks the active character, model and equipped body parts before learning new slider defaults.
- F5 skips a preview outfit if it contains the other protagonist’s head, face, torso or legs. Shared accessories still work with Surprise Me and manual picks.
- Resetting an unplayed character in F5 clears their editor choices. It no longer queues a body repair for a later switch.

If a story switch leaves a character looking wrong, play as that character in free roam, open F5, choose **Repair body** for that character and close F5. Keep your earlier save. Check the result before saving in a new slot.

**Known issues**

We reproduced the incorrect slider defaults in an offline replay. The original forced cutscene and recovery after reloading a save still need in-game verification. This update does not clear existing settings or guarantee recovery of an affected save.

If a face slider moves without changing the visible face, include the runner and version, the character and look, the slider name, and the `face mesh:` and `face display:` lines from `modmee.log` in your report.

## New in 0.31.8

- **Surprise Me and manual picks on Jason** now check the look he is wearing before replacing it. This fixes a false character-switch warning when changing from Marco and other looks with shared accessories.
- **Small switch portraits** now request a fresh picture from the game after an edit or character switch, once the outfit settles. If a picture is already current, Modmee reuses it.
- **Jason & Lucia** in the pause menu now uses the equipped looks to correct mixed or outdated character appearances.
- **Height** updates when the detailed character loads after a switch. You no longer need to open and close F5. Hair and lashes follow the standing adjustment.
- **Character switching** avoids applying Jason's default shape before his selected look and waits for the switch camera before binding a new height adjustment.
- **Face sliders** now try the renderer's refresh interface on any build. The editor has no build allowlist or administrator requirement. Individual sliders can still depend on renderer support.

After a switch, allow a few seconds for the character and picture to load. If jaw or other face edits still fail, include the `face mesh:` and `face display:` lines from `modmee.log` when reporting it.

**Known issues**

The small portrait can still lag behind and a look may retry briefly when F5 closes. A player reported that Lucia appeared with Jason's body after a forced story switch and that reverting failed. Keep a separate save before story missions. If this happens, keep the earlier save and include the Modmee version and the relevant part of `modmee.log` in your report.

## New in 0.31.7

- **Jaw sliders now update the close-up face on screen.** This also refreshes cheek, chin, nose and lip edits and resets. In 0.31.6 the slider could move and the mesh could change in memory while the renderer kept showing an older copy.
- The original jaw fix was tested in-game on Jason wearing Marco’s look.
- Use **F5 → Face** and the close-up camera. Allow eight seconds after a load or character switch. No administrator privileges are required by the editor.

## New in 0.31.6

- **Face edits** recover when the detailed head loads late or moves between memory regions. A new edit takes priority while the face is loading. A reset retries if the game is busy.
- **Character switching** now checks the visible head before automatically repairing Jason's outfit when a selected look still has its matching torso and legs. The editor blocks face edits while another character is loading.
- **F5 previews** tell you which character you are editing if a preview fails to load.
- **Skin warmth** and **Butt height** have their own sliders. **Copy clothes** on Someone's look copies a supported outfit without replacing your character's face.
- **Saved characters** support names in more writing systems. To translate menu labels, copy `plugins/modmee_language.example.tsv` to `plugins/modmee_language.tsv` and edit the text after each tab. Save as UTF-8.
- **Watch previews** can be undone. Rapid changes to accessories cancel outdated requests.

If the game cannot create a separate preview, F5 can still edit your active character directly. Switch characters in the game to edit the other protagonist. Face edits pause on a swapped body. For jaw, cheek, chin, nose and lip edits, use the close-up Face camera and allow at least eight seconds after a load or switch.

## New in 0.31.5

- **Name your character** in F5 → Saved characters. Choose **Save current character**, type a name and press Enter. Use **Rename** or F2 on an existing character. Names stay on the card, in search and inside the shared file.
- **Share** or Ctrl+C copies a file ready to paste into chat. **Show last export** selects the file in Explorer. Enter always wears a saved character.
- **Import copied file** or Ctrl+V adds a downloaded character to a free slot. Duplicate names keep separate files.
- Clothing fit adjustments and freckle and mole settings now survive sharing.
- Older imports can recover their names. When a game cannot identify pieces from a previous outfit, those references stay in the file for sharing without being equipped.

## New in 0.31.4

- **Back to the original** and **Own look** use the current clothing on Lucia or Jason. This keeps mission outfits and changes made by the game. The Default button in a clothing category still resets that category.
- The other protagonist follows their own height slider and standing knee adjustment independently of changes to their outfit.
- Completed wardrobe edits hand control back to the game so it can remove individual hats and glasses.
- Scripted clothing now takes priority when entering a cutscene or loading the editor. A selected appearance can follow either protagonist through a fade when the actor and game outfit still match. A new game outfit cancels older requests.
- Animation updates now preserve adjustments on individual axes. Returning to normal height releases Modmee's height and hair collision adjustments.
- Wardrobe previews use the game's clothing choices and your selected body. A temporary outfit shown while clothes load no longer cancels the new selection. The editor now reads the catalogue as soon as the game marks it ready.
- Shower and sleep outfit changes keep clothing separate from your selected appearance. The editor also checks for later outfit changes during wake-up.
- Merman and Kent Paul get the matching legs when their source look is missing them. A shared accessory in a selected look no longer causes Jason to reject that look as Lucia's.
- Changing categories cancels the previous try-on. Exported character files can store the full wardrobe history.
- **Repair body** and **Back to the original** check the stored body separately from clothes. If a custom look replaces a verified body during play, Modmee can restore the last clean body for that character once per load.

## New in 0.31.3

- Modmee now checks for missing body parts before an outfit appears on Lucia or Jason, including shop previews and cutscene copies. When the new outfit needs time to load, it can keep the previous complete outfit visible.
- This targets the brief disappearance after the 0.31.2 repair. The existing repair still runs when a safe replacement is unavailable. No reset or save conversion is required.

## New in 0.31.2

- **Character switching** now checks the whole outfit for body parts left over from the other character. Modmee skips mixed outfits and checks again after the game finishes loading.
- **Taller characters** move more naturally in loose shorts. Knees are less likely to poke through the fabric when walking or running.
- **F5** reduces flicker when you open the editor, adjust a face slider or try on clothes.
- **Closing F5** with the keyboard releases controls on the same game thread that locked them. Body sliders can still take a few seconds to settle after a switch.
- **Invisible Lucia or Jason** gets an automatic check when you load a save or the game dresses them again. If their saved outfit is missing body parts, Modmee tries to restore their original body. You don't need to reset your character.

Existing card pictures stay available. The old picture rack was retired in 0.37.1.

## New in 0.31.1

- **Fixed:** the character no longer flickers while card pictures are taken. One frame from the picture camera could show for a moment after each picture; the view now holds until the camera is really back.
- **Known limit:** while you are idle and a long batch of pictures runs, the view can stand still for a few seconds. Any key, mouse move or controller button brings it back at once.

## New in 0.31.0

- **Your character stays in view while the card pictures are taken:** a small "Taking card pictures" line at the top instead of a still picture over the view. Any key, mouse move or controller button brings the live view back at once and pauses the pictures until you stop for 2 s; the pictures are taken in short moments between live frames.
- **Card pictures show the character:** the copies the pictures are taken of are no longer hidden by the editor (no more cards of the empty sky).
- **New:** freckles and moles per zone on the Body page ([#6](https://github.com/Modmee/modmee-character-editor/issues/6)); People's outfits on the Outfits page, a person's own clothes as one pick ([#16](https://github.com/Modmee/modmee-character-editor/issues/16)); one shared "Return to Defaults" row at the top of every category page.
- **Fixes:** Surprise me makes one whole change per press; no empty eye sockets after a look; after "Back to the original" and closing the editor the character shows already dressed; the game takes no controls from the player while the editor is open ([#15](https://github.com/Modmee/modmee-character-editor/issues/15)); the colour wheel no longer traps the keys; Lucia keeps her look when the game re-dresses her while you play Jason ([#17](https://github.com/Modmee/modmee-character-editor/issues/17)); the loader says why it did not start ([#18](https://github.com/Modmee/modmee-character-editor/issues/18)); the Outfits page names saved outfits that are hidden because they were saved on the other body, and a piece the game never takes no longer makes the look flicker ([#7](https://github.com/Modmee/modmee-character-editor/issues/7)).
- **Face shape in cutscenes:** the head, eye, ear and neck sliders now also stay on the copies the game uses in cutscenes and on the main character you are not playing, and come back by themselves after loading a save.

## New in 0.30.1

- **Import and export characters:** share a saved character, or a changed person of the world, as one text file, and bring other people's files into your game ([Import / export](#import--export)).
- **Pictures about 7x faster:** the wardrobe cards are taken six at a time, the cards on the screen first (76 ms a picture in our game, 685 ms before).
- **Fixes:** the colour wheel moves with the arrow keys; with `body_swap=1` the other body is removed after the way back and the character you play can be hurt again.

## New in 0.30.0

- **A new editor:** a Character page with picture cards, a top bar, an icon rail, and a wardrobe of picture cards taken in your game.
- **A colour wheel** for hair, beard and eyebrows: any colour, with strength and brightness.
- **Back to the original Lucia and Jason** with one row or RESET ([#14](https://github.com/Modmee/modmee-character-editor/issues/14)).
- **Hair collision follows the character's size:** long hair no longer sinks into a tall character's shoulders.
- **Fixes:** the menu shows what the character wears, no deformed Jason after closing the editor, and the character you play cannot be hurt while the editor is open.

The full list is in the [release notes](https://github.com/Modmee/modmee-character-editor/releases/latest).

> **Found a bug?** [Open an issue](https://github.com/Modmee/modmee-character-editor/issues/new) and drag your
> `modmee.log` into it. The log shows what the mod did and why, and that is usually what it takes to fix it:
> [where to find it and what to include](#found-a-bug).

<p align="center">
  <img src="assets/editor.jpg" alt="The F5 editor: the Clothes page as a grid of picture cards on the left, Jason on the right trying on a tank top" width="920">
  <br><sub>Press <kbd>F5</kbd>: the pages and their choices on the left, as picture cards, your character on the right. Rest on a piece to try it on, <kbd>Enter</kbd> keeps it, Undo takes it back. Every change shows on the character at once.</sub>
</p>

---

## What it does

| | |
|---|---|
| **The F5 editor** | <kbd>F5</kbd> opens the editor over the game, in the style of the game's own shops: the camera turns onto the character (Face, Upper body, Legs, Feet and Whole body views, its own lamps) and frames what you are choosing; the pages and their choices are in one panel on the left, as an icon rail down its edge. The Character page comes first: cards for Lucia, Jason, any person, the nearest person and your saved characters. A top bar holds Undo, Redo, RESET, WEAR and SAVE LOOK. Rest on a piece to try it on. |
| **Wardrobe** | Over 6,000 of the game's own pieces on five pages: hair, beards, eyebrows and chest hair; makeup and nails; tattoos; clothes; jewellery, hats, glasses and accessories. Shown as a grid of picture cards, three a line, with a piece's colours and styles as swatches on its card. Search by name, narrow by kind; every kind starts with a None card and a Default card (new in 0.30.0). Tattoos are grouped by the place they take. Tattoos, makeup, nails, jewellery and piercings stack: click a piece again to take it off. |
| **Body sliders, properly named** | The game's own body controls: fat and muscle per body part, chest, belly, hips, butt, legs, arms, back and neck. Each one says what it does ("Butt fat: more", "Belly muscle", "Hip width"). |
| **Skin tone and wet skin** | One slider on the page "Body" makes the skin darker or lighter, through the game's own skin shading (face, body, arms and hands together). It stays on the character in the world and is saved with the character; for a person of the world it goes onto everyone of that person. A second slider makes the skin wet. |
| **Item pictures** | F5 reads your local card pack and cached previews in `modmee_thumbs`. Use Build pictures with the game closed. |
| **Hair and beard colour wheel** | New in 0.30.0: any colour for hair, beard and eyebrows, with strength and brightness, on a colour wheel (mouse, keys or controller). It stays with the character and works on strand hair. |
| **Face and head** | Head, jaw, chin, cheeks, eyes, ears, teeth and neck sliders, with a random face and a reset. Jaw, chin, cheeks, nose and lips reshape the face itself (up close: at a distance the game draws a simpler head without the change). |
| **Whole looks** | Give Lucia the head, skin and body of another adult of the game. Her wardrobe, shops and missions keep working. |
| **Back to the original** | Restore Lucia or Jason’s own appearance while keeping their current clothes. Undo brings your choices back. |
| **Hair collision by size** | New in 0.30.0: the shapes the game's hair pushes out of grow with the character's size, so long hair stays on the shoulders of a tall character instead of sinking in. `hair_hit=0` switches it off. |
| **The other sex on their own body** | Off by default (`body_swap=1` in `modmee.ini` turns it on): a woman's whole look on Jason, or a man's on Lucia, plays on that person's own body, so hair, nails and clothes sit as made. The game still counts you as your character (money, phone, story). Weapons stay with your own body: open the weapon wheel and it takes over with them. |
| **People of the world** | "Any person" puts an adult of the game into the editor: their body, size, another person's look and their own wardrobe. Confirm **Apply to all** to update everyone who uses that model. |
| **Appearance and clothes** | Your selected appearance follows the character you play. The game can change clothes for wardrobe previews, showers and sleep. When it dresses the other protagonist, that outfit takes priority. |
| **Every character their own** | Lucia and Jason each keep their own settings and files. Switching character in the game loads the right one. |
| **Surprise me** | One click for a random pick on every page: a hairstyle with its colours, tattoos, a whole outfit that goes together, accessories, a body part's sliders. "Surprise me: everything" (or the SURPRISE ME button at the top) makes a whole random character: another person's look, face, body, size, skin tone and clothes. One Undo takes it back. |
| **Saved characters** | Save a whole character (person, body, face) under a name and put it back on later. |
| **Outfits** | Save supported clothing and accessories to a free GTA wardrobe slot for the active story character. Save a Modmee preset to share an outfit or reuse it on another character with the same body type. |
| **Bounce** | Breast and butt bounce on springs, with softness and settling. Clothes swing along. |
| **Clothes fit** | Move the clothes outward or inward at chest, waist, hips, legs and shoulders, in centimetres. |
| **Controller** | Hold <kbd>RB</kbd>, then press D-pad <kbd>Right</kbd> to open or close the editor. The D-pad moves and changes, A picks (hold A on a slider to reset it), B closes, LB and RB change the page, the right stick turns and zooms, R3 changes the view. [Every button](#with-a-controller). |
| **Safe to install** | No game file is changed. Lucia stays Lucia until you choose something. On another game version, each part whose game code is different is switched off before it touches anything. |
| **No restart needed** | Settings are read again whenever you save them, and what you set on F5 comes back after loading a save. |

<p align="center">
  <img src="assets/skin-tone.jpg" alt="Skin tone: lighter 60 %, as the game made him, darker 40 %, darker 100 %" width="920">
  <br><sub>Skin tone, from left: lighter 60 %, as the game made him, darker 40 %, darker 100 %.</sub>
</p>

<table>
  <tr>
    <td width="50%"><img src="assets/character-page.jpg" alt="The Character page: cards for Lucia, Jason, any person, the nearest person and saved characters"><br><sub>The Character page comes first.</sub></td>
    <td width="50%"><img src="assets/colour-wheel.jpg" alt="The Hair page with the colour wheel"><br><sub>Hair colour on the colour wheel.</sub></td>
  </tr>
  <tr>
    <td width="50%"><img src="assets/back-to-the-original.jpg" alt="Someone's look with the row Back to the original Jason at the top"><br><sub>Back to the original, at the top of Someone's look.</sub></td>
    <td width="50%"><img src="assets/body-swap.jpg" alt="Jason in Alicia's whole look, on her own body, in the world"><br><sub>With <code>body_swap=1</code>: a woman's whole look on Jason, on her own body.</sub></td>
  </tr>
</table>
<p align="center"><sub>Pictures from the game's own frame (0.30.0).</sub></p>

## Needs

- **GTA VI** with a working VISE installation.
- **[VISE](https://github.com/letilav0/VISE)** (VI Script Extender), already installed and working:
  <kbd>F4</kbd> opens its menu in the game. Checked with VISE 0.3.0 and 0.3.1.

The mod is a VISE plugin, so it goes wherever your VISE is. How you run the game does not matter to
it, as long as VISE runs there.

## Install

If VISE is already installed, follow the [universal installer instructions](#universal-windows-download). Otherwise, [install VISE first](https://github.com/letilav0/VISE#install-30-seconds) and confirm that <kbd>F4</kbd> opens its menu. Close the game before installing Modmee.

For a manual install, back up the destination first. Extract the ZIP and merge only `payload\editor\plugins` into the folder containing `vise_core.dll`. That folder can be the runner root, `bin` or `bin\vise`. Use real files, as VISE 0.4.0 and newer skip symlinked plugins. Check that `plugins\modmee.asi` is beside `vise-menu.asi` and `plugins\modmee_core\modmee_core.dll` is present. Keep `modmee_garment.exe`, `modmee_online.exe` and `additem-hosts.txt` beside the DLL. Leave the runtime payload alone.

Start the game and press <kbd>F5</kbd>, or hold <kbd>RB</kbd> and press D-pad <kbd>Right</kbd> on a controller.

The settings file `modmee.ini` and the log `modmee.log` are written into that `plugins` folder on the
first start. If nothing happens on F5:

- No `modmee.log` in `plugins` at all: the mod was not loaded. It sits in the wrong folder (see step 4),
  or it is a symbolic link (step 5). VISE's own `vise.log`, next to `vise_core.dll`, lists every plugin it
  loaded; `loaded plugin 'modmee.asi'` should be in it.
- `modmee.log` is there and says `NOT STARTED`: the line says which part of VISE is missing and which VISE
  version you have. Update VISE.
- With VISE's plugin watch on (`enable_plugin_watch = true` in `vise.ini`), versions up to 0.30.1 looked for
  their files in VISE's `plugins\.vise-hot` copy folder and wrote their log there as `modmee.<numbers>.log`,
  so F5 did nothing. Update Modmee, or set `enable_plugin_watch = false`.

**Coming from 0.19.1 or older?** Those versions were called `lucia_mandy`. Copy the new files in as
above; nothing has to be deleted by hand. The mod switches the old `lucia_mandy.asi` off, removes the
old `lucia_mandy_core` folder, and takes your settings, own choices and saved looks over under the new
names (`lucia_mandy.ini` becomes `modmee.ini`, and so on). If the old version was still installed, the
first start of the game still runs it; from the second start on it is the new one.

<details>
<summary><b>Uninstall</b></summary>

Removing the plugin stops future changes. The game can remember a damaged outfit in an existing save. Keep a separate backup of your previous saves and plugin folder.

1. Keep an untouched save. Export any looks you want to keep. Play each character you edited in free roam, choose **Back to the original** in F5, then close F5. **Repair body** checks the played character’s body without resetting every slider.
2. If the stored appearance is damaged, these actions can replace it with the last verified appearance for this character in the current session, or the original story body if none was seen. A reset may remove custom hair, makeup and tattoos. Before replacement, Modmee writes a verified text backup named `modmee_appearance_*.txt` beside the plugin. Keep your full game save backup too. Undo restores editor choices only.
3. Wait in free roam. Open the Character page and look for **Stored and equipped bodies checked**. If no check appears, choose a standard outfit in the game, use **Repair body**, close F5 and try again. Keep your backup and the plugin until both characters pass.
4. Make a new save in a separate slot. Close the game and move Modmee out of the plugins folder. Test that save, a change of clothes and both characters before replacing any older save.

The check reads the current game records. Only loading the new save can confirm what the game wrote to disk.

</details>

## The F5 panel

<kbd>F5</kbd> opens the Modmee panel on the left side of the screen (on a controller: <kbd>RB</kbd> + D-pad
<kbd>Right</kbd>, see [With a controller](#with-a-controller)), in the style of the game's own
shops. While it is open the game gets no keys, and the character you play cannot be hurt.
The first page, **Character**, chooses who you edit: cards for **Lucia**, **Jason**, **Any person** (an adult of
the world, see below), **The nearest person** and your saved characters; type to search, and a click or
<kbd>Enter</kbd> switches. A curtain shows the steps while the new one is made and dressed. The pages sit in a
rail of icons down the panel's left edge (<kbd>PgUp</kbd>/<kbd>PgDn</kbd>, <kbd>LB</kbd>/<kbd>RB</kbd>, a click,
or the mouse wheel over the rail), in the order you build a character: a person, the face, the body, the
wardrobe, fit, saving. The top bar holds Undo, Redo, **RESET** (press twice: everything back to the character's own
or original look), **WEAR** (keeps the piece you are trying on) and **SAVE LOOK**. The keys for what you can do
are at the bottom right.

| Page | What is on it |
|---|---|
| **Character** | Who you edit (see above). |
| **1 Someone's look** | Pick a [Copy mode](#copy-one-part-of-a-look) and select an adult. Search by name or filter by sex, age group or skin type. Restore one part with the character's own row, or choose **Back to the original**. |
| **2 Face** | Head, jaw, chin, cheeks, eyes, ears, teeth and neck, in sections (jaw, chin, cheeks, nose and lips reshape the face itself), plus "Surprise me: a random face shape" and a reset. |
| **3 Body** | "Body fat" and "Muscle" for the whole body at once, body size, skin tone, wet skin, a random body and a reset. Under it one page per part: Chest, Belly and waist, Hips and butt, Legs, Arms and shoulders, Back, Neck and head. |
| **4 Hair and beard** | Hairstyles, hair colour presets, strand groups and lengths, beards, eyebrows and chest hair. |
| **5 Makeup and nails** | Makeup and nails (they stack). |
| **6 Tattoos** | Tattoos (they stack). |
| **7 Clothes** | Tops, shirts, hoodies, jackets, dresses, trousers, shorts, skirts, swimwear, shoes, socks, gloves, bags and more. |
| **8 Jewellery and accessories** | Necklaces, watches, bracelets, rings, piercings, grills, hats, helmets, masks, glasses and headphones. |
| **9 Outfits** | **Save to GTA wardrobe** checks for a free slot and asks for confirmation. Manage those outfits at the in-game wardrobe. Under **Modmee presets**, use <kbd>Enter</kbd> to wear a saved outfit or <kbd>Del</kbd> to move the preset file to `modmee_saved\removed` after confirmation. Presets are stored as `modmee_saved\outfit_1.txt` and so on. |
| **10 Fit and motion** | Walking style, bounce, clothes fit and build. |
| **11 Saved characters** | Save what is on now as a character (person, body and face together), put a saved one back on, or remove it (it asks twice and moves the file into `modmee_saved\removed`). Lucia and Jason each have their own list. |
| **More sliders** | Body controls the game has no public name for yet. Their names are guessed from the bones they moved when the list was measured, so expect some wrong ones. |
| **12 Settings** | The two look switches of the menu (a person's look, keep shop haircuts and tattoos), each with a line on what it does, plus **Language** when a language pack sits next to the plugin. |

On every wardrobe page the kinds sit in a strip at the top (click one, or <kbd>Left</kbd>/<kbd>Right</kbd>), each
with how many pieces it has; a gold mark shows the kinds you picked something in. The pieces are a grid of
picture cards, three a line: one card per piece, with its colours or styles as swatches on it (up to 6, then
"+N"; click a swatch for that style). ON NOW marks what is worn, TRYING ON what you rest on, and a band says which
worn piece it replaces. Click a fitted garment or swatch once to wear it. Pictures come from the local pack
and the cache in `modmee_thumbs`. Every kind starts with
two cards: **None** (that kind off; not for Hairstyle, Hair colour, Beard colour and Eyebrows) and **Default**
(the game's default outfit pieces of that kind for Lucia and Jason, the person's own piece for a person of the
world); <kbd>Del</kbd> is None, <kbd>Home</kbd> is Default, and Undo takes either back. Tattoos are grouped by body area
and placement. Choose an area on the category bar. **Rest on a piece to try it on** where hover previews are available.
Press <kbd>Enter</kbd> (<kbd>A</kbd>) to keep it. Moving off it or closing the editor cancels the preview. Tattoos, makeup, nails,
jewellery and piercings stack: <kbd>Enter</kbd> on a piece adds it or takes it off. The search box finds a
piece by name; with no hits it lists the kinds on the page that have some. "Jason's own" (or Lucia's) puts back what the
character wore in that kind before you picked anything, and "None" takes that kind off. The page opens on
what is worn, and the panel marks it. "Surprise me" at the top of each wardrobe page picks for that page: a hairstyle with its colours (and a beard on a man), tattoos, a whole outfit (a top with trousers, shorts or a skirt, or a dress, and shoes) or accessories. Each body part page has one for its sliders.

Keys and mouse: drag a slider or use <kbd>Left</kbd>/<kbd>Right</kbd>; <kbd>Del</kbd> puts a slider
back to its start (the small mark on the bar); <kbd>Ctrl</kbd>+<kbd>Z</kbd> and
<kbd>Ctrl</kbd>+<kbd>Y</kbd> undo and redo, sliders and wardrobe picks alike (also buttons at the top); hold "Hold: before" to see the
character without your changes; <kbd>F5</kbd> or <kbd>Esc</kbd> closes.

**The colour wheel** works with hair, beards and eyebrows. Drag the ring to set the colour and the square to set strength and brightness. With the wheel selected, use Left/Right for colour, Shift+Up/Down for brightness and Shift+Left/Right for strength. Home returns to the game preset.

**Back to the original** and RESET restore the character's own head, body, size and hair colour.
Lucia and Jason keep their current clothes, including outfits the game gives them during missions.
Undo brings your choices back. Use Default in a specific clothing category to reset that category.
The view buttons at the bottom right
(Face, Upper body, Legs, Feet, Whole body) move the camera; dragging turns the character and the wheel zooms.
Resets ask twice: the first press shows "PRESS AGAIN" and says what would be lost, and after 4 seconds it lapses.

Use the **Face** camera to check a slider up close. Jaw, chin, cheek, nose and lip edits need the
detailed head. After a load, pause or character switch, the editor waits eight seconds before
checking that head again. Head size, eyes, ears, teeth and neck use the skeleton and can update
separately. Face edits pause when Body swap shows another person's body.

If a slider moves but the face stays the same, report which character and look you used, the
slider name and whether the number changed. Include the `face slider`, `face mesh`, `fm find`
`face display` and `face shape` lines from `modmee.log` around that edit.

**No set-up needed:** the slider lists for Lucia and Jason come with the mod, so the body pages work from the first start.

### With a controller

The editor works with a controller, with nothing to set up (which controllers: see below the table).

**Open and close: hold <kbd>RB</kbd>, then press D-pad <kbd>Right</kbd>.** The same again closes it, and so
does <kbd>B</kbd>. Press them in that order: <kbd>RB</kbd> first, then <kbd>Right</kbd>. The other way round
(D-pad Right held first, then RB) belongs to the game and does not open the editor. The game window has to
be in front.

| Button | In the editor |
|---|---|
| D-pad <kbd>Up</kbd> / <kbd>Down</kbd> | Move through the rows. Hold to keep going. |
| D-pad <kbd>Left</kbd> / <kbd>Right</kbd> | On a slider: move it (hold to keep going). On a switch or a row of choices: the previous or next choice. On a wardrobe list: the previous or next kind (hair, beards, eyebrows and so on). |
| <kbd>A</kbd> | Pick the row. On a wardrobe piece you rest on: keep it (tattoos, makeup, nails, jewellery and piercings: add it or take it off). Hold <kbd>A</kbd> for half a second on a slider to put it back to its start. |
| <kbd>B</kbd> | Close the editor. With text in the search box, the first press empties the search. |
| <kbd>LB</kbd> / <kbd>RB</kbd> | On a wardrobe card, switch categories or tattoo areas. Move up to the controls above the cards to switch pages. |
| Right stick | Left and right turn the camera around the character; up and down zoom in and out. |
| <kbd>R3</kbd> (press the right stick) | The next camera view: Face, Upper body, Legs, Feet, Whole body. |

Once you use the controller, the button hints at the bottom of the panel show controller buttons; touch the
keyboard and they show keys again.

Still on the keyboard or mouse: typing in the search box, Undo and Redo (<kbd>Ctrl</kbd>+<kbd>Z</kbd> /
<kbd>Ctrl</kbd>+<kbd>Y</kbd> or the buttons at the top), "Hold: before", the dots on the body, and deleting a
saved character or outfit (kept off the controller on purpose, so a slipped button cannot delete one).

**PlayStation controllers** use <kbd>R1</kbd> + D-pad <kbd>Right</kbd> to open and close F5.
Cross selects, Circle goes back, and L1 and R1 switch pages.

Modmee uses the runner's trainer page when available. Otherwise it checks XInput and then reads
DualSense, DualSense Edge and DualShock 4 controllers through Windows HID. Check `modmee.log`
for `pad: Windows controller source` or `pad: the trainer page is there` to see which path is active.

With the default `pad_lock=1`, Modmee asks the game to pause player controls while F5 is open.
Without a trainer page it also suppresses common actions such as moving, looking around and opening
the phone each frame. These extra requests stop when you close F5.

**Another button combination, or none:** choose it under **F5 → Settings → Controller** (new in 0.42.0). For any
other buttons set `pad_open` in `modmee.ini`, for example `pad_open=LB+RIGHT` or
`pad_open=L3+R3`: hold the first buttons, then press the last one (at least two buttons; names: A B X Y LB
RB L3 R3 UP DOWN LEFT RIGHT START VIEW). `pad_open=off` leaves only <kbd>F5</kbd>, and `pad=0` switches the
controller off in the editor. The file is read again when you save it, so no restart is needed.

**Another key:** set `editor_key` in `modmee.ini`, for example `editor_key=F11`, when <kbd>F5</kbd> is taken by
another program (new in 0.26.3). It takes <kbd>F1</kbd> to <kbd>F24</kbd> except <kbd>F4</kbd> (the trainer menu's),
`INSERT`, `HOME`, `END`, `PAUSE`, `SCROLLLOCK` or a virtual-key code such as `0x7A`. Letters, digits and the keys
the editor uses itself (arrows, <kbd>Enter</kbd>, <kbd>Esc</kbd> and so on) are not taken: <kbd>F5</kbd> stays
then, and the log says so in a line that starts with `config: editor_key=`. With another key set, <kbd>F5</kbd> no
longer opens the editor, and the Close prompt at the bottom of the panel names your key. This file too is read
again when you save it.

**The controller does nothing?** Check that it is connected (a Bluetooth controller can drop off without
notice) and that the game window is in front. Then look in `modmee.log` for the lines that start with `pad:`.
`pad: first buttons seen` means the mod sees your controller, and `pad: RB+RIGHT opens and closes the
editor` shows the combination in use. Still stuck: [open an issue](#found-a-bug) with the log.

### Drag on the body

With the panel open, dots sit on the character's body: neck, shoulders, chest, belly, hips, butt,
arms and legs. Hover a dot to see what it changes, then drag it:

- Drag sideways or up and down: each direction is one body slider.
- Hold <kbd>Shift</kbd> while you grab a dot for its second pair of sliders.
- Right-click a dot to reset everything it controls.

Dots start off. Use the **Dots** button at the top right to turn them on or off.

<details>
<summary><b>Body sliders in detail</b></summary>

- The game shapes a body with named controls. Many have two inputs: one for more and one for
  less. The panel shows such a pair as one slider with the start in the middle ("Belly fat"):
  right is more, left is less.
- Sliders work on top of the character's own body. Jason's own shape is remembered in
  `modmee_shape_072b3ff4.txt`.
- "Body size" only goes up from the character's own size.

</details>

<details>
<summary><b>Each character has their own settings</b></summary>

What you set while playing Lucia stays hers (`modmee_character.txt`). Jason gets his own file
(`modmee_character_072b3ff4.txt`) and his own slider list (`modmee_controls_072b3ff4.txt`).
Switching character loads the right ones. Delete a character's file to go back to their base look.

"Pick a person" works for Lucia and Jason. A direct selection includes the person's outfit by default.
Choose "Back to the original" to restore the character. The list starts on women for Lucia and on men
for Jason. The separate "Modmee: Become someone" menu is for Lucia only.

The mod takes a look only from a person the game's own data marks as an adult: the game names every
head with an age letter, and a look is taken when the person's head carries one of the adult letters.
Children are never offered. A few adults whose head has no known name are still refused with
"adults only".

</details>

<details>
<summary><b>Bounce, clothes fit and build</b></summary>

- **Bounce:** "Breast bounce" and "Butt bounce" (off = the game's own motion, up to 200 %),
  "Bounce softness" (how slowly it swings) and "Bounce settling" (how long it keeps swinging).
  They put those bones on a spring that follows the body. The bra and the chest and butt rings of
  the clothes swing along with it.
- **Clothes fit**, in centimetres: "Clothes at the chest", "at the waist", "at the hips",
  "at the legs", "at the shoulders and neck" and "Bust of the clothes" move the clothes outward or
  inward from the body (0 = the game's own fit). They move the bones a garment hangs on, so loose
  cloth follows them and tight cloth mostly does not: it depends on what is worn.
- **Build:** "Shoulder width (each side)" and "Arm length", upward only. They move body bones, so
  the body and what is worn on it move together. Meant for a man's look in Lucia's clothes.

</details>

<details>
<summary><b>Whole looks</b></summary>

- By default Lucia wears her own look. Pick another one on F5 ("Pick a person"), or in the
  menu: "Modmee: Become someone" lists the adults of the game, and "Modmee: Look" switches the
  picked person's look off and on again. The look goes on a few seconds later and comes back after cutscenes and outfit
  changes. Clothes stay Lucia's own: wardrobe, shops and saves work as for any played character. The menu switch "Wear their clothes too" (off by default) holds the person's clothes on her instead; the wardrobe cannot change them while it is on.
- If a person cannot be put on (refused, or the model does not load), the character goes back to
  Lucia's own look.
- **A look of the other sex** (a woman's on Jason, a man's on Lucia) plays on that person's own
  body when `body_swap=1` is set (new in 0.25.0, off by default), so hair, nails and clothes sit as made. Off, the
  look stays on your character's own body, where hair, nails and clothes made for the other body can sit off. With it on: once you stand still
  on foot for 2 seconds, the game hands you a body of that person in their look, and your character's own body
  waits hidden where you stood. Your own body takes over again, where you are, for cutscenes, loading screens,
  the editor (F5), the game's own character switch and an arrest, and when you reach for a weapon (the weapon
  wheel or aiming): the weapons stay with it. The other body comes back once you stand still for 2 seconds
  again with no weapon in hand. Health goes over and back; if the other body dies, your character takes the
  death.
- **With a person's look on, haircuts, hair colours, make-up, nails and tattoos from the game's shops
  stay.** Lucia's stock hair means "no choice made" and shows the person's hair; any other hair style
  you pick replaces it, and a piece of the person's steps aside only for a piece of the same kind.
  Eyebrows, eyelashes and teeth always stay the person's. Pieces the mod's tables do not know (Lucia's
  own barber styles, jewellery) are learned the moment a shop swaps one in for a piece of the person's,
  and remembered in `modmee_own.txt`. Switch: `custom_looks` in `modmee.ini` (0: always
  the person's own look).

</details>

<details>
<summary><b>People of the world</b></summary>

Click **Any person** at the top of the panel, then pick someone from the list (or the adult standing
nearest to you). They are edited on a copy of them: **Their look** (another adult's whole look),
the five wardrobe pages, the body sliders and the skin tone. Save a private copy under **Saved characters**. To change all NPCs of the same model, choose **Apply to all** and confirm. Closing the editor backs up eligible edited drafts locally.

When the game dresses them anew (a cutscene, a mission, a change of clothes), they keep the chosen person's
face, hair, skin and body in the clothes the game gave them, with your wardrobe picks on top. During a cutscene the
clothes are the scene's; your clothing picks go back on after it. The mod tells a
look's clothes from its body the way the game does, by reading a body wearing it, and keeps what it learnt in
`modmee_pieces.txt` (deleted, it is learnt again). Until then a look can go on whole, with its own clothes.

</details>

<details>
<summary><b>Skin tone: how it works</b></summary>

- The game shades skin with its own overlay layers (the ones it uses for blush and tan). The slider adds
  one such layer without a mask over the face, the body, the arms and the hands, at the strength you set:
  right is darker, left is lighter, the middle is the character as the game made them.
- A body zone (head, upper body, lower body) takes at most three such layers, in the order they come.
  The slider's layer goes in first, so the tone covers the whole body also on a person whose own look
  brings layers of its own.
- It is kept as a `skin` line in the character's file (and in a saved person's `modmee_npc_` file), put
  on as soon as the game is loaded, and put back whenever the game builds the character's look anew
  (clothes, a whole look, a reload).
- Hair, beards and eyebrows are not changed.

</details>

<details>
<summary><b>Wardrobe: how it stays on</b></summary>

- What you pick is kept per kind in the character's file (`wear` lines in `modmee_character.txt`, and in
  Jason's file for him) and laid over whatever the character wears: their own look or another person's.
- When the game dresses the character (a shop's preview or purchase, the wardrobe, the bed, a cutscene, a
  reload), the look and the picked pieces go into the game's outfit before it goes on.
- A piece the game shows new in a kind you picked (a shop's, the wardrobe's, a cutscene's) is shown instead
  of your pick while the game shows it; when the game goes back to its usual pieces (the shop left without
  buying, the cutscene over), your pick is back. Buy or get a piece in a kind you picked, and it becomes
  your pick for that kind. Kinds you never picked are left to the game.

</details>

> [!IMPORTANT]
> **Adults only, fixed in the code.** Only adult heads and adult people are offered, the size cannot
> go below the character's own, head and eye growth are capped, and the game's age and head-scale
> body controls are never offered. This has no setting and must not be removed or loosened in
> versions made from this source.

## Import / export

Open **F5 → Saved characters**. Choose **Save current character**, name it and press Enter. Highlight the saved row and press Ctrl+C to share one file. Copy a received file in Explorer and press Ctrl+V to import it. Select the local row and press Enter to load. Choose the indicated story lead and All for a whole story character. NPCs open in a private preview.

See [character sharing and recovery](CHARACTER-SHARING.md) for original captures, edited NPCs, outfit presets, export fallback paths and backup restoration.

## The menu (F4)

Press <kbd>F4</kbd> (the VISE trainer menu), then Extensions & Custom Menus:

- **Modmee: Look**: "A person's look" (off, the default, is Lucia's own look; it needs a person picked once), and "Keep shop haircuts
  and tattoos".
- **Modmee: Become someone**: the adults of the game, for Lucia, and the switch "Wear their clothes
  too" (off by default).

The first two switches write `enabled` and `custom_looks` in the ini file, so the menu and the file
always agree.

## Settings

`modmee.ini` in your VISE plugins folder, read again whenever you save it:

| Key | Meaning |
|---|---|
| `enabled` | 0 (the default) keeps Lucia's own look; 1 gives her the look of the person you picked. The F5 editor works either way. |
| `source_model` | The person whose look is on (written by the panel and the menu). |
| `source_clothes` | 1: the person's clothes are held on Lucia too (the menu switch "Wear their clothes too"). 0, the default, keeps her own wardrobe. |
| `body_meshes` | Only with a look on. 0 keeps Lucia's body. |
| `shape` | Only with a look on. 0 keeps Lucia's body shape. |
| `frame` | Only with a look on. 0 keeps Lucia's smaller size; 1 gives her the person's size. |
| `custom_looks` | 0: always the person's own look, shop choices ignored. |
| `glasses` | 0 leaves the look's sunglasses off (also a row on page 1 of the panel). |
| `head_model` | A compatible head for Lucia while she is wearing another person's look. Zero switches it off. |
| `copy_height` | 1 lets **Copy → Body** bring the person's height too (**Their height too**). Defaults to 0. Jason never gets smaller than he is. |
| `skin_match`, `skin_match_gain` | 1 matches the body to the head, 2 matches the head to the body and 0 switches matching off. Strength defaults to 100 percent. |
| `skin_owner` | 1 (the default; new in 0.42.0): the skin match also works for a face that came with a picked person's look, by that person's own body tone. 0 gives 0.41.2's behaviour, where most of these faces were not matched. |
| `layered_clothing` | 0 uses Classic (default), 1 enables experimental layers, 2 uses Solo previews. |
| `walk_style`, `walk_motion` | Choose a walking style with `walk_style=1`. Experimental animation changes require `walk_motion=1`. Both characters start with their own walk. |
| `wear_any` | 1 allows clothing made for a different build. 0 limits the wardrobe to matching cuts. |
| `furrvi_studio` | 1 (the default; new in 0.42.0): when FurrVI's Studio or [VicePeds](https://github.com/FrosttysBots/VicePeds) is on the PC, the Clothes page lists your saved Studio looks, your Workshop projects and your VicePeds characters. Next to the Studio it also saves what you imported into Modmee as a `.glb` file for the Studio or Blender. Without them nothing shows. 0 switches it off. |
| `furrvi_looks_file`, `furrvi_workshop` | Full paths, empty by default (new in 0.42.0): another file of saved Studio looks, and the folder with your Workshop projects. Modmee remembers the Workshop folder when you open the first project yourself. |
| `knee_fix` | 1 adjusts loose clothes to match taller legs. 0 restores the previous cloth motion. |
| `f5_clean_cards` | Retired. The editor blocks new window captures. |
| `f5_lamp_tls`, `f5_face_hold`, `f5_reveal` | 1 keeps the lights and face steadier and gives the character time to finish loading. Each can be disabled with 0. |
| `f5_slider_ms` | Wait 85 ms after a face slider change before refreshing the shape. 0 disables the delay. |
| `f5_tryon_still` | 1 avoids switching between copies during try-ons when the twin and view cover are enabled. With clean pictures on, the editor uses one live character. |
| `f5_body_calm`, `f5_session_yield` | 1 lets the game keep control of animated body movements. Moving a slider manually asks for that value again. |
| `f5_thread_release`, `close_unfreeze` | 1 releases controls on the opening game thread and checks whether the same character could move when the editor opened. |
| `stand` | 1 (the default): a body taller than the character's own stands and walks on straight legs. 0 switches that off; the game then keeps the hips at the old height and the knees bend. |
| `ads_lift_down` | 0 (the default; new in 0.42.1). Experimental: 1 temporarily removes the standing hip lift while aiming in first person, to align the sights on a taller character. The lift returns when leaving first-person aim. Knees may bend while aiming. |
| `dress_gate` | 1 (the default): when the game dresses the played character, the look and the picks go into its outfit before it shows. 0 switches that off: the look is put back after the game's change, as before 0.24.0. |
| `body_swap` | 1: a whole look of the other sex plays on that person's own body (see Whole looks; new in 0.25.0). 0, the default, keeps it on your character's own body. |
| `hair_hit` | 1 (the default; new in 0.30.0): the shapes the game's hair collides with grow with the played character's size, so long hair stays on the shoulders and back of a tall character. 0 leaves the game's own hair collision. On another game version it checks the game's code first and stays off when it differs (one log line: `hair hit: off - ...`). |
| `hollow_fix` | 1 (the default; new in 0.41.0): when a story or mission outfit leaves Jason or Lucia without a face, head or body, Modmee adds only the missing parts after the game's garments. 0 switches that off. |
| `both_leads` | 1 (the default; new in 0.42.0): for a save that kept Lucia (or Jason) with pieces of both characters and no body, so that cutscenes show only hair, teeth and clothes. Play that character for a few seconds in free roam with F5 closed: Modmee writes a backup file and stores their own body again. 0 switches that off. Not yet tried in the game. |
| `own_target` | 1 (the default; new in 0.41.2): while Modmee dresses one character, a change of clothes the game makes on the other main character is still seen, so the look you picked for that character goes back on. 0 gives 0.41.1's behaviour. Experimental: made from the code and a player's video, not yet tried in the game. |
| `look_redress` | 1 (the default; new in 0.41.2): when Jason's clothes change while he wears a whole look, a piece of the look that came off with them, such as the hair, goes back on. 0 gives 0.41.1's behaviour, where a piece that went off twice stayed off until the next load. Experimental: not yet tried in the game. |
| `companion_hair` | 1 (the default; new in 0.41.2): in a swap, when the look you picked has its own hair, the main character you are not playing keeps that hair after the game re-dresses them, instead of showing their own stock haircut with the look's face. A haircut you chose for them on F5's Hair page still wins. 0 gives 0.41.1's behaviour. Experimental: made from the code and a player's video, not yet tried in the game. |
| `start_dress` | 1 (the default; new in 0.42.1): while the game loads, it finishes dressing Jason or Lucia in the outfit it asked for, and your look or clothes go on right after. 0 gives 0.42.0's behaviour, where Modmee's outfit could be put in halfway through. In one player's log the game then no longer changed Jason's clothes: the gym locker and the item wheel only reached Lucia. Experimental: made from that log. |
| `lock_leave_front` | 0 (the default; new in 0.42.1): Modmee does not start when another mod has put its own function in front of the one with which the game gives a lock back. No key opens the editor then, and `modmee.log` says "leave mismatch". 1 lets Modmee start next to such a mod. If that mod has also changed how the game poses characters, the face sliders, body height, bounce and clothes fit work beside it since 0.42.3 (`hook_chain`, which says what it accepts); with `hook_chain=0` they stay off. Read when the game starts. Not yet tried in the game. |
| `wear_waits` | 1 (the default; new in 0.41.2): a garment you chose Wear for in Custom clothing goes on when F5 closes. If closing F5 also puts a changed outfit or a look on the character, the garment now waits for that first (at most 10 seconds), so the outfit going on does not take it off again. 0 gives 0.41.1's behaviour, where the garment was put on at once. Experimental: made from the code, not yet tried in the game. |
| `garment_picture` | 1 (the default; new in 0.42.1): a garment you import and save in Custom clothing from this version on is worn in its own colours, with the picture it came with. If the game does not take that picture, the garment goes on in one colour, as in 0.42.0, and `modmee.log` says why. 0 always does that, and so does `game_wardrobe=1`. Experimental: the release page says what was tried in the game. |
| `garment_fit` | 1 (the default; new in 0.42.1): when you import a garment in Custom clothing, or change one with **Edit**, its sleeves and trouser legs are laid onto the character's arms and legs, and the cloth is lifted where skin would show through. Shorts, hats, glasses and shoes get their size and place from the body, and a garment that lies on its back in its file is set upright. 0 places it as 0.42.0 did. It counts for the next import or **Edit**; garments you saved stay as they are. |
| `garment_muscles` | 1 (the default; new in 0.42.2): a garment you import, or change with **Edit**, follows the muscles of Jason and Lucia as well as their arms and legs. The game shapes both of them with many small joints under the skin; in 0.42.1 a garment knew only some of these, so skin could come through a jacket at the upper arms and shoulders. 0 makes garments as 0.42.1 did. It counts for the next import or **Edit**; garments you saved stay as they are. `garment_fit=0` switches it off too. Experimental: tried in the game on Jason, not yet on Lucia. |
| `game_wardrobe` | 0 (the default; new in 0.42.0). 1 is F5's **Show my imported clothes in the game's wardrobe** on the Custom clothing page: the garments you saved for Jason and for Lucia are added, with their names, to that character's wardrobe at home. Needs VISE 0.9.5 or newer, game version 1.0.2.1 and Clothing fit **Layered**. The game saves these items with your progress. In a saved outfit that contains one of them, Modmee writes one of the game's own garments in its place, so the save also loads without Modmee. Back at 0, the garments leave the wardrobe when the game starts again. Experimental: made from the code, not yet tried in the game. |
| `game_wardrobe_back` | Only used with `game_wardrobe=1`. 1 (the default; new in 0.42.0): an imported garment that was worn when the game saved goes back on after that save is loaded. 0: the character keeps the game's own garment from the save. 2: Modmee also asks the game to put the garment into its stored outfit. Experimental: not yet tried in the game. |
| `npc_scenes` | 1 (the default; new in 0.42.0): people you changed keep the chosen face, hair, skin and body in cutscenes, in the clothes the scene gives them. 0 gives the behaviour of 0.39.0 to 0.41.2, where they looked like themselves until the scene was over. Not yet tried in the game. |
| `npc_own_face` | 1 (the default; new in 0.42.0): a person of the world you gave a beard, hair or clothes keeps their own face. Modmee never puts an outfit on them that has lost their head or eyes, and keeps the outfit these belong to in memory. 0 gives 0.41.2's behaviour. Experimental: made from the code, not yet tried in the game. |
| `face_any_runner` | 1 (the default; new in 0.42.0): the jaw, chin, cheek, nose and lip sliders also show on runner versions Modmee has not met before, such as LMB 0.7 and 0.8 and Vodka 0.9. Modmee follows what the runner's own code does and stays out of it if a step is not the expected one. 0 gives 0.41.2's behaviour: only the versions it knows. Not yet tried in the game. |
| `salon_picks` | 1 (the default; new in 0.42.0): with a look on, the hair, make-up, beard, nails, tattoos, piercings and earrings you choose in the game's own shops show in the shop's preview and stay on after you buy them. F5's Wardrobe lists them like picks of its own, so you can take them off there. 0 gives 0.41.2's behaviour: only the haircut and its colour showed, and the look's hair came back at the next save. Not yet tried in the game. |
| `slider_return` | 1 (the default; new in 0.42.0): body sliders, and the body of a look, that the game sets back while it dresses a character (loading a save, the start of a mission, opening F5) come back as soon as the game is done. What the game animates stays with the game. Before, such a slider was gone until you restarted the game. 0 turns this off, as before 0.42.0. |
| `rest_sliders` | 1 (the default; new in 0.42.0): Jason and Lucia keep their body sliders while one of them sleeps or has a shower. 0 turns this off, as before 0.42.0: the game's body until the next change of clothes. |
| `copied_head` | 1 (the default; new in 0.42.0): a copied head stays after loading a save and after switching between Jason and Lucia. The game dresses the character before the copied head is loaded; Modmee puts it on as soon as it is there. 0 turns this off, as before 0.42.0: their own head until the next change of clothes. |
| `iris_own_lookup` | 1 (the default; new in 0.42.0): eye colours also work when another mod or the runner has changed the game's texture lookup. Before, Modmee refused them with `layout check failed at texture lookup`. 0 gives 0.41.2's behaviour. Not yet tried in the game. |
| `lookup_front` | 1 (the default; new in 0.42.1): eye colours and the own colours of imported clothes also work next to a mod that hooks the game's texture search, such as ExtendedShops. Before, F5 said `Unsupported pool loader` until that mod was taken out. Modmee goes past the other mod's hook to the game's own code. Any other change there is still refused, and F5 names the file it comes from. Imported characters need a second part of the game that ExtendedShops 1.2 also hooks: start the game without that mod to use them (`plugins\modmee_characters\<number>\modmee.log` then says so). 0 gives 0.42.0's behaviour. Not yet tried in the game. |
| `iris_find_folder` | 1 (the default; new in 0.42.0): eye colours find the game's folder with more launchers: from the runner's start command, `lmb.toml`, and the folder chosen in **Custom clothing → Game files** (`game_dir=`). 0 looks only in the places of 0.41.2. |
| `hidden_drives` | 1 (the default; new in 0.42.2): eye colours, the own colours of imported clothes and imported characters also load when the launcher's folder is on a drive with the letter `G:` or `T:`, or has letters outside English in its name. The console has drives of its own under those two letters, so the game never saw a folder of yours there, and F5 said `engine refused the pool file`. When the game refuses a file, Modmee now offers it once more under a second name, and if that is refused too, as a copy in Windows' temp folder (`Temp\Modmee`, made only then). Folders that worked before are not touched. 0 gives 0.42.1's behaviour. The second name was tried in the game on a drive `D:`, not on `G:` or `T:`. |
| `editor_copy_watch` | 1 (the default; new in 0.42.2): the F5 view no longer stays on somebody else. F5 shows a copy of your character, and the game can drop that copy when one of its own scripts ends, for example around a mission or a cutscene. Modmee then kept looking at the old place in memory, where the next person could stand, and later visits got no copy either. Now it leaves that place and makes a new copy. 0 gives 0.42.1's behaviour. Not yet seen at work in the game. |
| `refused_outfit` | 1 (the default; new in 0.42.2): when the game refuses a piece of an outfit, for example one from a mod that is no longer installed, the character in F5 goes on wearing the clothes from before, and closing F5 leaves your character in the clothes F5 shows. If something you wear now would come off that way, nothing changes. 0: closing F5 then leaves your character in the clothes worn before F5 was opened. The first form of this repair failed in the game, this one passed there with 0.42.3 (one outfit on Lucia). |
| `favorite_rows` | 1 (the default; new in 0.42.2): a starred piece stays in the lists of F5 after a restart. The list only had pieces without a name of their own, such as `Hairstyle 85CF0F27`, while the game had them loaded. Now the row is kept with the star, in `plugins\modmee_favorite_rows.txt`. Nothing is asked of the game before you click such a row. If the game has not loaded the piece then, nothing changes and F5 says so. 0 gives 0.42.1's behaviour, and that file is neither read nor written. In the game two starred hairstyles stood in the list after the start and could be worn (0.42.3). |
| `hooks_together` | 1 (the default; new in 0.42.3): the places in the game's code that Modmee needs together are written with one short stop of the game. Up to 0.42.2 each place had a stop of its own, 35 to 65 ms each: two when F5 was opened for the first time, three with the first standing height. 0 = one stop each. |
| `early_hooks` | 0 (the default; new in 0.42.3): 0 = the two places the camera of F5 needs are written when F5 opens for the first time. In our game test that held the game for 3 ms, once per game start. 1 = for players who have used F5 before (a character is saved) they are written while the game loads. **Not tried in the game yet.** |
| `fast_checks` | 1 (the default; new in 0.42.3): before Modmee looks at a place in memory it asks whether it is there. 1: it reads the bytes themselves through Windows, which says no without an error. 0 = it asks for the whole region around them, which took 1 to 3 ms in every picture with F5 open. |
| `save_worker` | 1 (the default; new in 0.42.3): the character's file and the list of seen pieces are written beside the game, not inside a picture. Closing the game waits until they are on the disk. 0 = inside the picture (up to 30 ms). |
| `ini_once` | 1 (the default; new in 0.42.3): several settings that change at once are one write of `modmee.ini`, beside the game. 0 = one write each, inside the picture. |
| `rows_once` | 1 (the default; new in 0.42.3): the rows of F5 are built when something changed: a key, a click, a new picture of a card, and ten times a second for lines that change by themselves. 0 = twice in every picture. |
| `studio_worker` | 1 (the default; new in 0.42.3): **Custom clothing** looks through its garments and reference files beside the game; until it is done the page says so. 0 = inside the picture (50 to 110 ms with 2 garments). |
| `import_steps` | 1 (the default; new in 0.42.3): the files of an imported garment are read, checked and copied beside the game before it goes on. 0 = all in the picture in which it goes on (50 to 80 ms). |
| `eye_worker` | 1 (the default; new in 0.42.3): the picture of an eye colour is made beside the game; the eyes change a moment later. 0 = inside the picture (about 40 ms). |
| `eye_again` | 1 (the default; new in 0.42.4): Modmee asks for your own eye colour again when the game has put its own eyes back: after a mask, glasses or other clothes, a switch of character or a load ([#138](https://github.com/Modmee/modmee-character-editor/issues/138)). Up to 0.42.3 each change gave the colour one try; if that came too early, the eyes stayed brown until F5 was opened and closed. Now Modmee tries again after a moment, then after longer pauses, at most eight times, and anew when the look changes. The preview in F5 does the same. `modmee.log` then says `IRIS: player #RRGGBB: asked again`. **Not tried in the game yet.** 0 gives 0.42.3's behaviour. |
| `panel_dirty` | 1 (the default; new in 0.42.3): only the part of F5 that changed is handed to Windows, and nothing when nothing changed. 0 = the whole window for every change, as large as the game's picture. |
| `smooth_motion` | 1 (the default; new in 0.42.3): the camera, the lists and the highlights of F5 move by time: the same at 30 and at 120 pictures a second. 0 = a fixed part of the way in every picture. |
| `one_budget` | 1 (the default; new in 0.42.3): work that is done in small steps (the list of clothes, the names of an imported garment) takes half a step in a picture that has already cost 4 ms. 0 = always a whole step. |
| `walk_preview` | 1 (the default; new in 0.42.2): **Preview motion** in F5 (Walk, Run) is judged by the model's legs. Before, Modmee ended it after a third of a second because the game reported no walking speed for the model, which stands in one place. Now it goes on for its six seconds when the legs move, and ends after two when they do not. In our game test they did not move: the preview does not work yet. 0 gives 0.42.1's behaviour. |
| `pose_front` | 1 (the default; new in 0.42.0): the face sliders, body height, bounce and clothes fit also work when another mod has posed a character through VISE first. 0 gives 0.41.2's behaviour, where they stayed off until the game was started again. Read when the game starts. Not yet tried in the game. |
| `panel_pointer` | 1 (the default; new in 0.42.0): when another mod hides the mouse pointer over the F5 editor, as mods that turn the mouse into camera control can do, Modmee shows it again. 0 gives 0.41.2's behaviour, where it stayed hidden. Not yet tried in the game. |
| `sleep_look` | 1 (the default; new in 0.42.0): while Lucia or Jason goes to bed, sleeps or wakes up, the hair and body you chose stay on. 0 gives 0.41.2's behaviour, where they could flicker between yours and the game's. Not yet tried in the game. |
| `fault_guard` | 1 (the default; new in 0.42.3): an error in one part of Modmee, such as the eye colours or the hair, stops only that part. It rests for a moment and tries again; a part that keeps failing stays off until the game is started again, and `modmee.log` names it (`error in "..."`). Up to 0.42.2 one such error ended all of Modmee: F5 was dead until the game was started again, and an error in one of Modmee's threads could close the game. **Not tried in the game yet.** 0 gives 0.42.2's behaviour. |
| `panel_guard` | 1 (the default; new in 0.42.3): the F5 window goes away while the game loads or does not run Modmee, so you can always reach the game, and comes back by itself. Up to 0.42.2 it stayed on top and no key closed it. **Not tried in the game yet.** 0 gives 0.42.2's behaviour. |
| `f5_key_sure` | 1 (the default; new in 0.42.3): a short press of the F5 key also counts when the game is slow at that moment. 0 = as in 0.42.2, where such a press could be missed. |
| `f5_close_sure` | 1 (the default; new in 0.42.3): F5 also closes when an outfit it waited for does not go on, or while the game stands between two pictures. 0 gives 0.42.2's behaviour. |
| `f5_lock_free` | 1 (the default; new in 0.42.3): F5 opens again when the mission or save it was closed in has ended before the game gave the controls back. 0 = as in 0.42.2: F5 then stayed shut until the game was started again. **Not tried in the game yet.** |
| `hook_chain` | 1 (the default; new in 0.42.3): face sliders, body height, bounce, clothes fit, hair colour and the outfit guard also work beside other mods that change the same places of the game ([#127](https://github.com/Modmee/modmee-character-editor/issues/127)). Modmee goes in front of the other mod's jump and calls it afterwards. Only plain jumps whose target is program code are accepted; any other change is still refused, and `modmee.log` says so. **Experimental: not tried in the game beside those mods yet.** 0 gives 0.42.2's behaviour: Modmee stays out and those parts do nothing. |
| `still_layers` | 1 (the default; new in 0.42.3): Lucia is not dressed a second time shortly after F5 closes when only body layers under her clothes differ. 0 gives 0.42.2's behaviour. |
| `take_off_back` | 1 (the default; new in 0.42.3): **Take off** of imported clothes puts back what they had replaced. **Not tried in the game yet.** 0 = as in 0.42.2: the place stayed bare. |
| `look_head` | 1 (the default; new in 0.42.3): a woman's look on Jason, or a man's on Lucia, keeps its own head and eyes ([#137](https://github.com/Modmee/modmee-character-editor/issues/137)). Up to 0.42.2 Modmee could take such a look for a leftover of the other character, put the wrong head in, and then stop because the outfit did not match. **Not tried in the game yet.** 0 gives 0.42.2's behaviour. |
| `look_after_load` | 1 (the default; new in 0.42.3): another person's look goes on again after a load, also when the save brought only some of its pieces back (#137). **Not tried in the game yet.** 0 gives 0.42.2's behaviour, where Modmee could give the look up after six tries. |
| `hurt_back` | 1 (the default; new in 0.42.3): with `body_swap=1` your character can be hurt again after F5 was opened on the other body (#137). **Not tried in the game yet.** 0 gives 0.42.2's behaviour. |
| `look_stays` | 1 (the default; new in 0.42.4): a GTAFits look, a saved outfit or a saved character you choose again while the game shows other clothes goes on when F5 closes, also when you look at other pieces, pick or undo a tattoo or makeup, apply a body preset or copy a face before you close it. Undoing the choice itself still ends it. **Not tried in the game yet.** 0 gives 0.42.3's behaviour: any later change, even a card the cursor only rested on, left the game's clothes on. |
| `walk_hold` | 1 (the default; new in 0.42.0): when you have picked another walking style and shoot from a mounted gun or a car, your character's own walk stays on until they get up, instead of changing with every burst. 0 gives 0.41.2's behaviour. Not yet tried in the game. |
| `phone_cam` | 0 (the default; new in 0.41.0). 1: while the phone is out on a body taller than the character's own, the camera moves with the body so the phone stays in view. 2: the hips come down while the phone is out. 3: the camera rises with the hips only. |
| `ui3` | 1 (the default; new in 0.41.0): the grouped F5 layout. 0 restores the previous layout. |
| `character_limbs` | 0 (the default; new in 0.42.0): the arms and legs of an imported character sit where 0.41.2 placed them. 1 lets them turn on the game's own joints, for elbows and knees that bend in the right place. It counts for the next import: after changing it, remove the character under **Models → Your imported characters** and import it again. Experimental: made from the game's skeleton. |
| `remove_now` | 0 (the default). Experimental, new in 0.41.0: 1 lets **Remove** free a loaded imported character's slot at once. Works only for characters imported with 0.41.0. Untested in the game. |
| `pad_lock` | The default value of 1 asks the game to pause player controls while F5 is open. Set it to 0 to disable Modmee's game input lock and per-frame action requests. |
| `close_hold` | New in 0.31.0: after the editor closes, the played character stays hidden at most this many seconds (default 1.5; up to 4 after "Back to the original") until what the close puts on is on, so they show already dressed. 0: shown at once. |
| `look_clothes` | Set to 1 (default) to include the person's outfit when picking their look. Set to 0 to keep your wardrobe on compatible bodies. |
| `view_cover` | Legacy picture rack setting. Inactive in 0.37.1. |
| `edit_twin` | 0 (the default). Experimental, new in 0.31.0: 1 = a second, unseen copy shows the look before while the copy changes; 2 = the still view holds during a try-on. |
| `pad` | 1 (the default): the editor works with a controller (see [With a controller](#with-a-controller)). 0 switches that off. |
| `pad_open` | The buttons that open and close the editor: hold the first ones, then press the last (default `RB+RIGHT`, for example `LB+RIGHT`; names: A B X Y LB RB L3 R3 UP DOWN LEFT RIGHT START VIEW; `off`: none). Also under F5 → Settings → Controller. |
| `editor_key` | The key that opens and closes the editor (default `F5`; new in 0.26.3): `F1` to `F24` except `F4`, `INSERT`, `HOME`, `END`, `PAUSE`, `SCROLLLOCK` or a virtual-key code such as `0x7A`. Letters, digits and the keys the editor uses itself are not taken (F5 stays, and the log says so). |
| `ui_scale` | Size of the F5 menu (default `1.0`, which fits the game's window; `0.3` to `2.0`). Use `0.6`–`0.75` on 4K displays where the menu looks too large. The menu grows only as far as its parts have room in the window. Also under F5 → Settings → Menu size. |
| `language` | The editor's menu language: `en` for the built-in English text, or the code of a pack next to the plugin (`plugins/modmee_language.<code>.tsv`, so `zh-CN` for the bundled `modmee_language.zh-CN.tsv` and `ko-KR` for the Korean one). `file` is the older single `plugins/modmee_language.tsv`, which the editor picks on its own while this line is missing. **Settings > Language** in the editor writes it. |
| `add`, `remove`, `keep`, `skip` | Lists for single items (hex ids as the log shows them). |

### Menu language

The editor draws English unless a language pack is next to the plugin. A pack is
`plugins/modmee_language.<code>.tsv`: one `English<tab>translated` row per line, UTF-8, with an
optional `#name: ...` line giving the name the editor shows for it. The mod ships with Simplified Chinese
(`modmee_language.zh-CN.tsv`) and Korean (`modmee_language.ko-KR.tsv`). To start another language,
copy `plugins/modmee_language.example.tsv` and check the current menus for additional labels.
A pack can contain up to 8,192 entries in a 1 MiB file. For wardrobe counts, use
`{count} PIECE   /   RECENT` and `{count} PIECES   /   RECENT`, or the matching favorites headings.
Include `{count}` in the translation. Exact labels take priority.

Pick a pack in the editor with **F5 → Settings → Language** — it changes the text straight away and
writes `language` to the ini. **Look for language packs again** on the same page re-reads the folder,
for a pack you added or edited while the game runs. Only the words the editor draws are translated:
searching, saved character names and file paths keep their English keys.

## In this repository

| | |
|---|---|
| [`plugins/`](plugins) | The data files that ship next to the mod: the people list, the slider lists for Lucia and Jason, a measured body shape, and the menu language packs (`modmee_language.*.tsv`). The people list and the slider lists are inside the mod too, for launchers that copy only the program files; a list beside `modmee.asi` comes first. |
| [`source/`](source) | The full source of the loader (`modmee.asi`), the mod (`modmee_core.dll`), the converter (`modmee_garment.exe`) and the program behind **F5 → Models** (`modmee_online.exe`). |
| [`assets/`](assets) | Pictures for this page. |
| [Releases](https://github.com/Modmee/modmee-character-editor/releases) | The built mod, ready to copy into VISE's `plugins` folder. |

## Not in this package

- Any voice change: Lucia keeps her own voice.
- Any game file.

## Known limits

- The public build is tested less than its source suggests: report what breaks, with the log (see
  [Found a bug?](#found-a-bug)).
- Standing height for taller bodies (`stand`) is new in 0.21.0: checked standing still; walking, chairs and
  cars less so. Set `stand=0` if it looks wrong and report it.
- **Copy → Head** needs a compatible adult head. On Jason, return to his own look before copying a head. On Lucia, an existing whole look can also take a compatible head from the list. If you see a seam, include the donor name and the `copy face:` lines from `modmee.log` in your report.
- Some body controls are still unnamed (see the page "More sliders").
- New in 0.23.0: the wardrobe, people of the world, the full-screen view and the skin tone. A mission
  outfit that stays on for a few seconds while you have control can be taken for a shop pick; pick the
  kind again to fix it.
- Known issue since 0.23.0: the wardrobe pages do not always put a piece on yet. A fix follows.
- Reported, not reproduced yet: a hairstyle picked on F5 that falls out after the menu closes
  ([#3](https://github.com/Modmee/modmee-character-editor/issues/3)). If it happens to you, add your `modmee.log`
  to the issue.
- New in 0.24.0: the dress fix for shops, the wardrobe, the bed and cutscenes, the face sliders on the face
  itself, wet skin and the controller. Not tested yet: story cutscenes, Lucia in shops, wet skin and the
  controller. If the dress fix misbehaves, `dress_gate=0` switches it off.
- New in 0.24.1: changed people of the world keep their look in every outfit the game gives them.
  Not yet seen in a story cutscene. `dress_gate=0` switches the outfit hook off; the mod's once-a-second check
  stays and puts the look back (at most 4 times a minute a person).
- New in 0.25.0, off by default (`body_swap=1`): the other body for a look of the other sex. Tested as Jason in a woman's look:
  walking, running, the phone, getting in and out of a car, the pause menu, the weapon wheel, the editor and
  saves (a save made on the other body loads as Jason, with his own body, clothes, weapons and health); as Lucia
  in a man's look (0.25.1): walking, the weapon wheel, the editor and changing the look. Not tested yet: driving,
  fights, shops and the game's wardrobe, missions and story cutscenes on the other body. While your own body has the controls (a few seconds after the weapon wheel or the
  editor, or in a vehicle until you get out), it shows the look on your own body. Shops and the game's wardrobe
  may dress the other body in your character's clothes. `body_swap=0` switches it off again.
- Fixed in 0.25.2: a crash a few seconds after a save loaded, or after the played character changed, while face
  sliders were set (the face was written into a head the game had already unloaded: the mod now waits 8 s and
  finds the head again); body and clothes twitching in the F5 editor (a look was put on again and again for
  pieces the game does not show on that body: those are now remembered in `modmee_noshow.txt`, and pieces picked
  on the wardrobe pages are left to the wardrobe); and, after the editor's Lucia | Jason switch, one moment in
  which a character took the other one's sliders and wardrobe.
- New in 0.25.2, for players who also run ViceNet (AI people): the mod can tell ViceNet which people are its own
  (the editor's stand-in, the hidden body of a body swap) and ask it to rest its keys while the F5 editor is open.
  This needs a ViceNet build that has an interface for other mods, which ViceNet's releases do not have yet; until
  then nothing changes, and typing an `n` in the editor's search box can start ViceNet's push-to-talk. The log
  says which case applies ("ViceNet runs in this game ...").
- Fixed in 0.25.3: the jaw, chin, cheek, nose and lip sliders did nothing while a look was on (they went into the
  character's own head, which nobody showed): they now shape the head the body in the editor really wears, also
  after the look changes; tall bodies standing with slightly bent knees (the lift left out the height of the ankle,
  and caught up too slowly on bodies the game poses seldom, like the editor's stand-in); a tall body raised off the
  seat of a motorbike or a car (no lift in or on a vehicle now); and, with a look on Jason, the whole look going on
  again each time nails, makeup or a similar piece was picked (tattoos, face colour and body shape jumped).
- New in 0.25.3: a look of the other sex (a woman's on Jason, a man's on Lucia) brings that person's own clothes
  and has a wardrobe of its own. The picks made for the character's own body (a jacket, a beard) wait until the
  look is off, what is picked with the look on is kept for it, and the character's own clothes come back with a
  look of their own sex or their own look. On every wardrobe page the new switch "Pieces for this body |
  Everything, both sexes" also lists the pieces made for the other sex (a beard on a woman, a dress on a man); how
  those sit is the game's doing: some sit loosely or cut into the body, a few do not show. Little tested so far:
  a man's look on Lucia, and her way back to her own clothes.
- Fixed in 0.25.4: a skin tone that showed on the legs only, with the face, the body and the arms left as the
  game made them ([#2](https://github.com/Modmee/modmee-character-editor/issues/2)). The game takes at most three
  tint layers in each body zone, in the order they come. The slider's layer came last, so on a person whose own
  look already brings three to the head and the upper body it was left out there. It now goes in first, and a
  character the game built without it is built again within a second. If a tone still stops at the waist for
  you, add your `modmee.log` to the issue.
- New in 0.26.0: "Surprise me" and the Outfits page are the newest parts of the editor and have had the least
  testing. Makeup and nails are listed on a man's body too (the page says so), where the game may not show them. Hair
  sinking into the shoulders of a body made much larger than the game's own is what `hair_hit` (0.30.0) fixes; on
  bodies made much smaller, hair can still sit off them.
- New in 0.26.3: "Lucia's own hair" is a row of its own at the top of Hairstyles (for Lucia in any look and, with
  "Show pieces: both sexes", for Jason and for people of the world). What the people of the game wear is in the
  wardrobe: 3,220 pieces of 244 adults that no shop of the game sells, in the lists after the shops' pieces and
  named after their owner ("Artim's hair"). <kbd>Enter</kbd> (<kbd>A</kbd>) puts one on; they are not tried on at
  rest, and the first time one can take a few seconds to show. More than 800 of them show in a list so far: the
  others sit in places of the body the wardrobe has no kind for yet (bags, badges, aprons and more). 332 unnamed
  people of the game's events and jobs are on the "Any person" list besides the 385 named ones.
- Fixed in 0.26.3: a crash while "Read everyone once" (Jason's "Saved characters" page) worked through the list
  (the hidden copies it reads people from were not always removed; each one now is, before the next person is
  read); "The nearest person" giving the saved look of someone read before instead of the person next to you
  ([#7](https://github.com/Modmee/modmee-character-editor/issues/7)); a hairstyle, beard or tattoo picked for the
  character you play not staying on them in the world after the game's own switch to the other character
  ([#9](https://github.com/Modmee/modmee-character-editor/issues/9)); the character's own look showing for a
  moment under a whole look when the game dressed them again; and a whole look going on again every 22 seconds.
  Limit of the fix for #9: while another person's whole look is on the character, what you pick does not follow
  them into the world yet. Tested as built from `source/` alone, from a fresh start of the game on the files of a
  0.26.2 install, for 15 minutes at Height 1.25 (the editor by <kbd>F5</kbd>, by another key and by controller,
  a vehicle, the game's own switch both ways with looks on, a save, a respawn): no fault in the log. Not reached
  in that test: a shop visit, a cutscene and a mission start.
- New in 0.30.0: the Character page, the icon rail, picture cards, None and Default, tattoo places, the colour
  wheel, Back to the original and hair collision by size. 26 of 109 tattoo places are shown by area and number
  until they have a name. Pictures may be framed too tight or too wide. A haircut bought before a person's look beats
  the look's hair ([#8](https://github.com/Modmee/modmee-character-editor/issues/8)); Settings "Keep shop haircuts
  and tattoos" off is the way back. Not addressed yet: a controller's presses reaching the game while the menu is
  open ([#15](https://github.com/Modmee/modmee-character-editor/issues/15)). The colour wheel's key and controller
  moves are less tested than the mouse: once the hair changed while the wheel still showed the old colour (Undo takes
  it back). The Dunk whole look misses 2 body pieces on the editor's copy. After sleeping, the character may wake in a
  different T-shirt. With `body_swap=1`: in our 0.30.0 test, once after a swap and the way back (the editor) the
  character you play could no longer be hurt; two other swaps kept it, and the cause is not found yet. That is why
  it stays off by default. Tested as built from `source/` in a running game: the build loads with `body_swap=0` and
  hair collision on, with no fault in the log; with `body_swap=1`, Jason went into Alicia's look in 0.05 s, came back
  for a weapon and saved on her body. Not reached in that test: walking, a vehicle, a cutscene and a mission on the
  other body.
- New in 0.30.1: import / export of characters, faster pictures (six at a time, the cards on the screen first). In
  our game 2 of 584 tops got a picture of the empty backdrop without the character. With `body_swap=1`, 0.30.1 reads
  "can be hurt" before the swap and puts it back after it (the 0.30.0 problem above: 4 of 4 swaps kept it in our
  test), and removes the other body after the way back. It stays off by default: walking and a car on the other body
  were not run for this release. Tested as built from `source/` in a running game: loads with `body_swap=0` and hair
  collision on, about a minute with no fault in the log.
- New in 0.31.1: while a picture is taken the view now holds until the game's camera is really back on the
  character, so no frame from the picture camera shows. While you are idle and a long batch of pictures runs, the
  view can therefore stand still for a few seconds; any key, mouse move or controller button brings it back at once.
  The fix was measured on our test build, which has the same picture code: no frame from the picture camera in 16
  screen captures of the editor while pictures were taken (the build before showed one per picture batch). Tested
  as built from `source/` in a running game: the build loads with hair collision on and ran for over a minute with
  no fault in the log.
- New in 0.31.0: the card pictures are still taken through the game's own camera, so while they are taken the
  view leaves the character for short moments (about 0.3 s on average, sometimes up to about 0.8 s); the line at
  the top shows when. About a quarter of the cards show the character off-centre. People's outfits lists only the
  people whose clothes the game has loaded in this session. The face shape on the character you are not playing
  covers the head, eye, ear and neck sliders, not yet the nose, jaw and cheek sliders; it was tested on copies the
  game made, not in a story cutscene. With the editor open, the controller no longer moves the character (tested);
  turning the view with the right stick was not tested with a real controller for this release. `edit_twin=1` is
  an experiment and stays off by default. Tested as built from `source/` in a running game: the build
  loads with `body_swap=0` and hair collision on, and ran for over a minute with no fault in the log.
- Fixed in 0.30.0: the menu's clothes not being what the character wears (each open put the editor copy's default
  T-shirt and shorts back); a deformed Jason after closing the editor; a helmet tried on just before closing going
  on the played Lucia; vehicles hidden after the editor; the character you play being hurt while the editor is open; twitching
  (body controls are written only where they differ, animated values are left to the game, and a piece goes on again
  only on a real change); a salon cut under a person's look (#8); skin tone layer order (#2).
- The game's own wardrobe shows "Not wearing" next to the outfit the character has on while a look or picks are
  on it (the label only).
- After the game's wardrobe changes the clothes, the F5 editor's picture can show other clothes than the character
  wears in the world. Closing the editor leaves the world's clothes as they are.
- The face sliders change the close-up head only; at a distance the game draws a simpler head without the change.
- If the game responds to a controller while F5 is open, check `pad_lock=1` and include the `pad:` and
  `pad lock:` lines from `modmee.log` in your report. See [With a controller](#with-a-controller).
- Clothing can occasionally twitch while standing still outside F5. The cause is still under investigation.
- A hair style that a story mission gives Lucia counts as a choice of yours and replaces the person's
  hair. Put its id (the log names it: "learned as her own (Hair styles)") into `remove=` in
  `modmee.ini`, or set `custom_looks=0`.

## Found a bug?

[Open an issue](https://github.com/Modmee/modmee-character-editor/issues/new) and attach your log. A report with
the log is one that can be fixed: it shows what the mod did, step by step, and why.

1. Make it happen once more if you can.
2. Find `modmee.log` in your VISE `plugins` folder, next to `modmee.asi`, and drag it into the issue (zip it
   first if GitHub says it is too big).
3. Say what you did and what you saw instead: Lucia or Jason, the look or person on, what you changed on F5,
   and a screenshot if you can.

The log says which version runs, your settings, the look, every piece the mod put on or took off, and why it
refused something. It also names folders on your PC, which can include your Windows user name: edit that out
if you like.

## Build from source

Use Visual Studio 2022 Build Tools (C++), CMake 3.20+ and the VISE SDK headers. The character module needs hooks (SDK ABI 1.6). If building the editor against older headers, supply the newer headers separately with `-DCHARACTER_SDK=<path>`. Place `character.bin`, `modmee_garment.exe`, `modmee_online.exe` and `tools/clothing/app/additem-hosts.txt` beside `modmee_core.dll`. See [rebuild instructions](REBUILD.md).

    cmake -S source -B build -DVISE_SDK=<path to VISE>/sdk/include
    cmake --build build --config Release

`modmee.asi` is a small loader; `modmee_core.dll` is the mod and goes into the folder `modmee_core`
next to it. Versions before 0.20.0 were called `lucia_mandy`; the code that still names it takes
their files over.

## Licence and credits

The combined release uses GPLv3. Individual files retain their own terms. See [Vice City Studio attribution](NOTICE-vicecitystudio.md) and the source in [`source/`](source). Made by **Modmee**.

- **[worldsmith by worldsmithh](https://git.gtahub.st/WorldSmith/WorldSmithTrainerVI)** and the WorldSmith contributors inspired the six rc.5 improvements. See [NOTICE-worldsmith.md](NOTICE-worldsmith.md).
- **KLVS and Z-ROX**: the research and data this mod is built on (see [`NOTICE.md`](NOTICE.md) and
  [`NOTICE-Z-ROX.md`](NOTICE-Z-ROX.md)).
- **SixNG** by holdmysocks and **OpenVI** by TheoBIET (GPL-3.0): the names of the game's body
  controls.
- **VISE** by letilav0: the script extender this runs on.
- **VISE** by letilav0 and **Kerosene** by ACDevkit and the Kerosene contributors (MIT): the wardrobe
  catalog (see [`NOTICE-wardrobe.md`](NOTICE-wardrobe.md)).
- **[VicePeds](https://github.com/FrosttysBots/VicePeds)** by FrosttysBots (MIT): bone names of many tools, the boxes the game
  draws far-away pieces in and the groups of triangles it leaves out, for the character and clothes importers (see
  [`NOTICE-vicepeds.md`](NOTICE-vicepeds.md)).
- **[Villain Wear](https://github.com/Villain-GH/Villain-Wear)** by Villain (GPL-3.0-or-later): two ideas that keep Modmee
  running, each part failing on its own and a hook that goes in front of another mod's (see
  [`NOTICE-villain-wear.md`](NOTICE-villain-wear.md)).
- The protagonist-swap mod by **Sweet-Victory** (GPL-3.0): first mapped the game's dress routine and outfit
  composer that the dress fix works with (no code of it is used).
- **Z-ROX** (Zettrox's controller hold, GPL-3.0): the trainer page the controller support reads (no code of it
  is used).
- **FurrVI** (FurrVI Studio and its F4 menu) and **[VicePeds](https://github.com/FrosttysBots/VicePeds)** by
  FrosttysBots (MIT): the layout of their files, which Modmee reads, and the main joints of the models it saves (from
  VicePeds). No code or files of FurrVI are used. See
  [NOTICE-furrvi-viceped.md](NOTICE-furrvi-viceped.md).

Not affiliated with or endorsed by Rockstar Games or Take-Two Interactive. This package contains no
game files, no game audio and no game animations.
