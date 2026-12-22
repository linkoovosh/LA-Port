**English** · [Русский ниже](#русский)

> **0.51.0: the RP server's windows.**
> - Home on the RP server: voice (microphone, key, distance, volume, devices) and phone calls; your own property with its
>   storage and keys; the employer's window; the police's fine, frisk and handcuffs; the medics' treatment under way.
> - «Unconscious» says who raises you once; on a stretcher or in an ambulance it is a narrow strip, the road stays seen.
> - Lists that came from the server show at once, long texts and names are whole.
> - On the RP server the traffic is the server's share; your own F10 choice comes back after it.
> - RP starts from a finished game: districts and doors are open, the story does not get in the way. The server keeps the
>   character, money and items; single player and its saves are not changed.
> - With LinkoArts Launcher 0.8.46 the RP server's own words and cash machine mark on the game's map. The game's files
>   on the disk are not changed, single player is as it was.
> - The «Home — menu» hint goes 30 seconds after entering the world.
> - From 0.50.0 the shaders are not rebuilt. The base (VODKA 0.9.0) and its settings are the same.

> **0.50.0: on VODKA 0.9.0 — smoother frames, Reflex, streaming, rain.**
> - ⚠ **The first start after the update rebuilds the shaders** (about 30 minutes on an RTX 4060; the bar at the top
>   says «Loading shaders from the cache»). Do not close the game until the bar is full: the next starts take minutes.
> - Smooth frame pacing (VODKA 0.9.0): evenly spaced frames in the dense city and at speed when the game runs below its
>   frame cap (VODKA measured 1% lows +20–25%). A new F10 row, «Smooth frame pacing»; it turns itself off with frame
>   generation. `LARP_FRAME_PACING=0` turns it off.
> - Reflex decides over 16 frames instead of 4 (VODKA 0.8.2: +3% fps and a shorter worst hitch when the CPU limits).
> - VODKA 0.9.0's streaming and drawing defaults: steadier texture streaming at speed, lighter descriptor work, a precise
>   frame-cap timer and three back buffers. Without `LARP_FRAME_SPIN=1` the CPU still does not spin while waiting.
> - The NVIDIA driver cache is warmed at the start only with enough free RAM (`LARP_DRIVER_CACHE_WARM=auto`), so 16 GB
>   PCs do not hang there.
> - Picture: rain matches the sky by default (Rain Fix), no clothing or hair flicker on NVIDIA, no headlight speckles on
>   wet roads, no blinking windows at night, no shimmer on fabric and bridges.
> - LinkoArts' F10, keyboard and mouse, launcher and everything from 0.49.x stay; recommended settings and autosave as in
>   0.49.11.

> **0.49.11: no flicker from the recommended settings.**
> - Recommended settings for RTX 20 and 30 no longer put shadows, lighting, reflections, water, mirrors and volumetrics
>   on Low: in 0.49.10 a run with exactly these on Low showed textures flickering fast. The upscaler on Performance and
>   the Undo button stay. If you took 0.49.10's recommendations and see flicker, press Undo in the recommendations
>   window or set these back in F10.
> - The package carries NOTICE.md (LinkoArts' copyright and brand) and licenses\ (other projects' licences).

> **0.49.10: RTX 20 and 30 cards: more frames of their own; the new icon; no pauses from autosave in RP.**
> - DLSS on RTX 20 and 30 (Turing, Ampere) takes the older CNN model by default (preset E): on these cards it is
>   clearly lighter than the new transformer model (K). RTX 40 and 50 keep K. LARP_DLSS_PRESET=K brings K back.
> - Recommended settings for RTX 20 and 30 aim at 30-40 frames of their own, without frame generation: the upscaler on
>   Performance; shadows, global illumination, volumetrics, reflections, water, lighting and mirrors on Low. A new
>   «Undo» button puts back everything that was there before the recommendations were applied.
> - The game and its window carry the new LinkoArts icon (the yellow-and-black LA ARTS).
> - In RP and online play (the server's saves profile) the game's own autosave is off: the server keeps the progress,
>   and a failed autosave («Couldn't save the game») paused the game. Single-player keeps the player's setting.
> - LARP_EARLY_COPY_KB sets the early copy threshold (default unchanged); LARP_AUTO_USER=1 (tests only, off by
>   default) passes the start screen without the keyboard.

> **0.49.9: the online mod found in F10 without the launcher's list.**
> - The welcome window, the server page and the online mod's files in F10 are found where the mods are (as the mod
>   loader finds them), not only through the list the launcher writes when you press Play.
> - RP character creator, Clothes step: a picked «Look N» counts as a whole outfit, so Next no longer asks for a top,
>   bottoms and shoes and new players get into the world.
> - RP places on the map are named («Hospital», «Hotel», the server's names): the game's text labels look up our words for
>   the online mod's marks.
> - The welcome window closes by itself once the online mod no longer waits for it, and the mod's plates stay on screen.

> **0.49.8: the game's own monitor in F10, and one crash guarded.**
> - F10 → Resolution lists the sizes of the monitor the game's window is on (the primary one before the window
>   appears), so a game on a second monitor is offered that monitor's sizes.
> - A command list whose draw state turns up at an impossible address (freed or overwritten) is left out with one log
>   line instead of crashing the game (a 0.49.4 crash in the draw code, writing to 0x890).

> **0.49.7: no paging on 16 GB PCs.**
> - When less than 1.5 GB of RAM is free, far textures stream two levels coarser at once (three under 768 MB) and the
>   game's streamed texture pool stops growing and shrinks to what it uses, so a 16 GB PC no longer runs out of memory
>   and pages (`LARP_RAM_PRESSURE=0` turns it off).

> **0.49.6: the F10 fullscreen choice in every language.**
> - «Fullscreen» in Window mode is translated in all the menu's languages (0.49.5 had it in English and Russian only).

> **0.49.5: screen settings in F10, and no false memory alerts.**
> - F10 → Display: «Resolution» lists the sizes your monitor supports and is saved in settings.ini (from the next start;
>   the game's 1920x1080 stays the default, the desktop's size is listed first). «Window mode» adds Fullscreen: a
>   borderless window with the monitor switched to the picture's size while the game is in front (DLSS, FSR and frame
>   generation work as in borderless).
> - «VRAM NEARLY FULL» shows only when the card itself is at 90% of its budget or past it; «LOW MEMORY» only when both
>   the commit headroom and the free RAM are low, and says both. No alerts while the start builds its pipelines and for
>   3 minutes after; with «auto» each alert shows once a session, and F11 on an alert hides them for the session.

> **0.49.4: fewer freezes and less CPU load on mid-range PCs.**
> - Defaults back to 0.48.36's where 0.49 cost the CPU more: deferred command lists stay off in a run that starts with
>   frame generation; the frame-rate cap sleeps instead of spinning its last 1.5 ms; the driver's shader cache is no
>   longer pushed out of memory; translated shaders are kept after warm-up; background threads are no longer pinned to
>   the E-cores of 12th–14th gen Intel CPUs. Each has a key for 0.49.3's behaviour (see CHANGES.txt).
> - On a PC with 16 GB of RAM or less, texture detail defaults to one level down; a choice made in F10 stands.
> - When less than about 1.2 GB of RAM is free, far textures stream one or two levels coarser (the near ones keep their
>   detail), so a 16 GB PC at full texture detail no longer runs out of memory and pages (`LARP_RAM_PRESSURE=0` turns it off).

> **0.49.3: F10 in a window of its own.**
> - F10 is a window over the game in LinkoArts' colours, with the logo beside its title.
> - A search among the settings: press / or Ctrl+F in F10 and type part of a name.

> **0.49.2: two crashes at the start fixed.**
> - A crash a few seconds into the start on some PCs (an RTX 5070 Ti laptop: every start of 0.49.0 and 0.49.1): the
>   memory allocator's settings the new base changed («commit pages on demand», a faster purge) are back to 0.48's.
>   Crashes inside the allocator and the shader translator seen on 0.49.0 come from the same allocator.
> - A start on «Series X» chosen in F10 that crashes before the world (an RTX 5070) makes the next starts Series S,
>   said in the log, until Series X is chosen in F10 again.
> - The log says when the game waits at its start screen for a key with every shader made, so that is not taken for
>   a long load.

> **0.49.1: VODKA 0.8.1 inside; a first start that is not cut short; frame generation on RTX 20 and 30 again.**
> - The base is VODKA 0.8.1 now: its crash fixes (a pool of draw records running out, compute work over D3D12's
>   limit, textures evicted in batches on long drives, ray tracing kept off unfinished structures), its CPU and
>   video-memory pass, black ground on AMD RDNA, reflections and distant street lights, native DLSS frame generation
>   on RTX 50 and 2x on RTX 40. LinkoArts' menu, controls and panels are as they were.
> - Our measurement (RTX 4060 8 GB, Ryzen 5 7500F, 1080p, DLSS Performance, no cap, no frame generation), the same
>   walk from the same save in one sitting: 42.5 fps against 40.4 in 0.49.0; the 99th percentile frame 32 ms against
>   36; hitches of 50 ms and more in 5 of 24 windows against 7 of 27. (0.48.36 on the same walk, 19 Dec: 33.5 fps.)
> - The first start of a build the PC has not played yet is no longer ended by the game's own watchdog while shaders
>   are prepared (an RTX 5070 Ti laptop's first starts of 0.49.0 ended after a minute without a frame).
> - Frame generation on an RTX 20 or 30: FSR's. 0.49.0 looked for AMD's FidelityFX runtime only where the launcher
>   pointed, which it did not do on NVIDIA cards; the build now finds it beside itself and in the launcher's folder.
> - A settings.ini kept from 0.48 is read without warnings: larp's own frame generation (mvfg) and DittoSR are read
>   as the default, 5x and 6x as 4x, and options this base does not have are passed over.
> - MFG Unlocker: the DLL chosen in the launcher is loaded (0.49.0 looked for a file named «1»).
> - The log says, every 30 s, how much of the PC the driver's background shader compiling takes, while it does, and
>   how far the shader preparation has got (each batch, made of all, loaded from the cache, made anew).
> - The first start after this update prepares shaders again (4-8 minutes here); the cache is kept.

> **0.49.0: a new base, VODKA 0.7.7: more frames and fewer hitches. For single player; RP on this build is still being finished.**
> - The build is rebuilt on [VODKA](https://github.com/skuza-oss/vodka) 0.7.7 (skuza's fork of larp) with all of
>   LinkoArts on top: our F10 menu, keyboard-and-mouse controls, the frame counter and the panels, Linkomods, Home.
>   Your saves and settings stay where they are: the data folder is the same.
> - Our measurement on an RTX 4060 8 GB with a Ryzen 5 7500F (1080p, DLSS Performance, no frame cap, no frame
>   generation), a walk along one route: 38 fps against 33 in 0.48.36, the 99th percentile frame 36 ms against 47 ms,
>   less than half as many hitches of 50 ms and more, about 0.8 GB less video memory. One PC and one route: yours
>   will differ.
> - **The first start after this update takes 8–10 minutes on the start screen.** The shader cache is a new one
>   (`cache-vodka-077`) and the build prepares every pipeline it knows; do not close the game while the counter runs.
>   The starts after it take about 2 minutes. The first start after a later update of the build may be long again.
> - RTX 50: render targets are placed in a heap of their own, as in 0.48. We have no RTX 50 to check it on.
> - Frame generation is the base's: DLSS (RTX 40 and 50), FSR or XeSS. larp's own MVFG, which the launcher's
>   presets picked, and the 5x and 6x modes are not in this base: such a setting is read as the default. On an RTX 40
>   DLSS gives 2x (3x and 4x only with an MFG Unlocker DLL chosen in the launcher; the built-in unlocker of 0.48 is
>   not in this base yet). Pick the generator again in F10 if the frames look different.
> - Not in this build yet: the HUD's position and size rows of F10, and the safe mode after a bad exit.
> - Known: the game's «Autosave failed» screen may, rarely, stay and not close (seen after a trainer's teleport;
>   0.48.36 has it too). Restart the game: what was played since the last autosave is lost.
> - Known, online: the online mod's script may, rarely, stop when you enter the world (no MULTI bar, no RP windows).
>   Restart the game.

> **0.48.36: F10 settings work the moment you pick them; real headlights on H.**
> - F10: a setting is taken as soon as it is picked: the «Apply changes» button, its counter and the question on
>   leaving are gone. What works only after a restart (the risky shadow switches, the upscaler and its mode) is saved,
>   marked on its row, and F10 says «Applies at the next start: …».
> - Controls: the «Headlights (in vehicle)» key pressed X, which in the game is the hit out of the vehicle (a car's
>   door, a kick from a bike). H now presses B, the game's own headlights button: each short press steps the lights
>   (on, high beam, off). The hit has a row of its own, «Vehicle melee (in vehicle)», B by default. A layout of your
>   own keeps H on the headlights; bind the hit's row in F10 → Controls.
> - The row for D-pad Left at the wheel (Q in Classic PC) is named «Left indicator / character swap (at the wheel)»:
>   the game's own control scheme calls that button the left indicator.

> **0.48.35: a refused purchase says why.** Buying a car or an aircraft for tokens without a licence (or with unpaid fines) said
> «something went wrong (code no_license)»; it now says to buy the licence (Home → City documents) or pay the fines.

> **0.48.34: the game's nitrous on a key of its own; headlights and horn have keys in Modern PC too.**
> - F10 → Controls: «Nitrous (in vehicle, with the throttle)», N by default. The game's own nitrous (a car tuned with it at a
>   mod shop: Performance, Boost) fires on LS with the throttle held, the horn's button; now it has a key of its own.
> - In the Modern PC layout the headlights and the horn had no key at all, so a car's lights could not be turned on.
>   Now H is the headlights and G the horn by default, as in Classic PC. A layout of the player's own is not changed;
>   both can be rebound in F10 → Controls and on the launcher's Keys page. The nitro's key is in F10 → Mods (launcher 0.8.29).

> **0.48.33: all of RP in Home — jobs, businesses, the newcomer's catalog, the city, the police and its departments, complaints, crime, the fire service, EMS, the state.**
> - «Job»: the server's jobs with your level, pay bonus and rating at each; orders, contracts and bus routes; the
>   mechanic (repair, tow to the garage); the taxi's tariffs; a ride or a repair rated with 1–5 stars and a tip.
> - «Businesses»: buy one, its shop and goods, the owner's management (stock, staff, orders, upgrades, the log), the
>   inventory, supplies for truckers, a robbery.
> - «Who to be»: the services and paths, who is on duty now; an application with an interview; a leader rejects one
>   with a reason.
> - The phone: news and the newsroom, ads, the bank (loans, savings, credit score), work calls, the navigator.
> - The police: «Tablet» (plates, passports, wanted, 911 calls, warrants, stolen cars, raids, kit and radio, the
>   bodycam's log), and the department on «Faction»: whose zone you stand in, the divisions, the station's cars and
>   boats, the department's 911 calls and passing a call or a suspect's case to another department.
> - Complaints about employees and internal affairs; «Crime» (gangs, turf, the market, heists, laundering); the fire
>   service and the rangers; EMS (the medic's page and «Health»); the state (the city, the court, the city hall's
>   papers).
> - In all 11 languages. Each page shows once the RP server offers it and the online mod passes it on.
> - The launcher's write or «Apply changes» of several settings gives untested settings at the next start too.
> - F10 settings: a value you pick is marked «changed» and is taken with **«Apply changes»** (the first row of the
>   tab, with the count) or Ctrl+S; what needs a restart is named, and leaving F10 with changes not applied asks
>   Apply / Discard / Stay. Settings, the menu style and keys changed in LinkoArts Launcher while the game runs are
>   taken within about two seconds.

> **0.48.32.1: no crash when the upscaler is changed while playing.**
> - F10: «Upscaler» and «Upscaler mode» now take effect at the next start (F10 says so). Changing them while playing
>   asked the game for a frame reset, after which it crashed, even after a single change.

> **0.48.32: no crash when shadows are switched while playing; your own key layout is kept.**
> - Fixed a crash right after switching «Tinted see-through shadows», «Long shadows» or «Particle shadows» in F10
>   while playing: they, and the untested ray-tracing, queue and buffer switches of their kind, now take effect at
>   the next start (F10 says so). An import or a preset gives untested settings at the next start too.
> - A key layout of your own no longer goes back to Classic PC. Launcher 0.7.7 to 0.8.25 did that at the first start
>   of every new build (with the window «Keys back to Classic PC»); launcher **0.8.26** no longer does. If your
>   layout has Space on melee and Shift on jump (the pad names read as actions: «the punch key jumps»), the build puts
>   right only that pair, once: Space jumps, Shift runs, melee goes to B (or the middle mouse button if B is taken),
>   and a short notice says so in the game. A layout you put back yourself from `controls.<build>.bak.ini` is left
>   as it is.
> - F10, Controls: the vehicle key Classic PC puts on Q is named «Character swap (at the wheel)», not «Radio /
>   vehicle menu»: at the wheel it swaps Jason and Lucia. A layout of your own does not get it by itself; there Q at
>   the wheel stays RB, as on a gamepad, until you bind the row.

> **0.48.31: RP lists say they are loading; the map mark is set at once.**
> - «Property», «Garage» and the car dealer in Home say «Loading the list from the server…» until the server's list
>   comes (it is asked for each time the page opens), not «Nothing is for sale» while it is on its way.
> - «Show on the map» says the mark is set right away: the mod sets it itself, nothing waits for the server; only its
>   refusal is said.

> **0.48.30: the greeting says what Home has on this server; RP rules from the pack.**
> - The greeting's «Home» line names what Home opens here: on an RP server «job, papers, money, transport», on a
>   server that sells no teleport «transport, balance» (it promised the teleport everywhere).
> - On an RP server the rules in the greeting, the welcome page and the menu are the RP pack's (`rp.toml`), even when
>   the server sends rules of its own.

> **0.48.29: car dealers and the jail on the RP map.**
> - «RP map» names car dealers and the jail in your language (they showed as `dealer` and `jail`); a delivery handed in
>   too fast says why.

> **0.48.28: a place's menu opens Home, the car dealer, the convoy.**
> - Holding E at a bank, the licence office or a car dealer opens Home on that page («Money», «Papers», «Car dealer»).
> - «Car dealer»: cars by group for $ (second press), sell your own; a full garage buys none. «Garage» says how many
>   places are taken.
> - The police: «Lead them», «Seat them in the car», «Take them out» on a suspect's case.

> **0.48.27: elections, licence tests, applications, arrests and lawyers in Home.**
> - F10 → Home on an RP server: «Elections» (the stage and time left, candidates with their programs, stand for mayor
>   for a fee, vote with a second press, the results; the mayor's panel: the tax within bounds, an announcement, the
>   chief of police), «Licence test» at its point (questions one by one, answers, progress, the result), «Apply» at a
>   faction's point and «Applications» for ranks 4–5 (accept, reject).
> - Held by the police: the time left and the charges, «Ask for a lawyer», «Right to remain silent», bail. Lawyers see
>   the calls, take one, ask for bail or a shorter term. The police on duty open a suspect's case (stars, reason), pick
>   the charges, book or release.
> - Each shows once the server offers it and the online mod passes it on.

> **0.48.26: property, garage, the RP map and how to play, in Home.**
> - F10 → Home on an RP server: «Property» (what is for sale with its price, area and «Show on the map»; what you own,
>   its tax paid ahead or owed, pay it, sell), «Garage» (your vehicles: call one, get it back from the impound, put it
>   away, find it on the map), «RP map» (places by kind, nearest first, each sets a map mark), «How to play RP» (keys
>   and where to start).
> - «Job» says what to do next: drive to the mark, hold E in the circle, come back for a new order.
> - Each shows once the server offers it and the online mod passes it on («How to play RP» always on RP).

> **0.48.25: licences and rent priced in $ only.**
> - F10 → Home → «Documents» and «Home»: licences and rental days showed a token mark (◆) beside their $ price, as if
>   sold for Mur tokens too. They are paid in game $; the mark is gone.

> **0.48.24: taxi, factions, homes and the phone in Home.**
> - F10 → Home on an RP server: «Taxi» (call one and see its state and fare, or drive one: on duty, the open calls,
>   the ride's end; also under «Job»), «Faction» (rank, duty, members online; ranks 4–5 take in, promote, demote and
>   remove), «Home» (rent a motel or hotel for 1–14 days, extend, move out), «Phone» (your number, calls to the police,
>   EMS and taxi, contacts, SMS received and answered, calls to your service). Messages are typed in the line above the
>   list.
> - Each shows once the server offers it and the online mod passes it on.

> **0.48.23: RP jobs and papers in Home.**
> - F10 → Home on an RP server: «Job» (start or end a shift, where to go, what it pays, what the shift earned and what
>   may still be earned this hour); in «Documents», licences (driving, pilot's, firearms) bought for $ and fines paid,
>   each with a second press; «Show your passport» to one near; a passport shown to you appears on screen.
> - Each shows once the server offers it (server-core's jobs and papers) and the online mod passes it on.

> **0.48.22: online starts with no money of its own, saved looks in Home.**
> - The online and RP start (the shared base, version 2): $1 cash and $1 stashed, no bank, instead of $19,550 and
>   $2,480 from the story (the game keeps no less than $1; the server's money is put on it). Every online and RP
>   profile takes the new base at its next start; the player's game settings stay.
> - Online and RP play from data folders of their own (launcher 0.8.20): a new profile there takes the player's
>   language, sound and controls from single player's folder.
> - F10 → Home → Character → «My looks»: the looks this account saved, worn again for free. Shown once the server
>   keeps such a list.

> **0.48.21: multithreaded command recording without frame generation, the whole program optimised at once.**
> - From VODKA (skuza-oss/vodka, GPL-3.0): the game's command lists are written by threads of ours, beside the game's
>   (VODKA measured +6.8 % in the city). On by default while frame generation is off; off for a run that starts with
>   MVFG or DLSS FG (with MVFG 2x it had halved the game's frames on an RTX 4060), and the game's threads take over
>   again if frame generation is turned on while playing. After a crash or a GPU loss with it on, the next start does
>   without it. F10 → Frames → «Multithreaded command recording» (Auto / On / Off; `LARP_DEFER_LISTS`), changing it
>   does not rebuild the kept shaders. The log says whether it is on and why; the `last run` line says a crash.
> - The build: whole-program optimisation in one unit (`lto = "fat"`, `codegen-units = 1`), as VODKA builds, without
>   AVX2-only code.

> **0.48.20: the character swap in a car no longer turns the radio on.**
> - Q at the wheel (D-pad Left) swapped Jason and Lucia, but the one swapped into, a passenger, was still taken for the
>   driver, so Q went on being D-pad Left from the passenger's seat, which is the radio. The driver is now kept only for
>   the character who drove; the horn, radio and headlights keys keep, until let go, what their press began as, and a
>   key held while the seat changes presses nothing until it is let go (no radio, no RB from Q).

> **0.48.19: fewer GPU losses and glitches from larp's fixes, the graphics card's hang said, vertical sync.**
> - From larp (each on by default, each can be switched off): frame generation's lists (MVFG, DLSS FG) no longer let
>   the textures they read be freed before they run (#6189, `LARP_FG_FLIGHT=0`); unset root views and view heap
>   tables read zeros, vertex and index views are cut to their copy (#6324, #6367, `LARP_BIND_GUARDS=0`); invalid
>   self-copies, empty depth clears, out-of-range indirect calls and query resolves are skipped (#6533,
>   `LARP_LIST_GUARDS=0`); on an RTX 50, render targets are placed in a heap of their own, against the memory growth
>   and early losses there (#4573/#3285; `LARP_COMMITTED_RT_PLACED_TEST=0` off, `=1` on other cards).
> - After a crash where the card hung (`0x887A0006`), the next start records device-removed data, so another such crash
>   says where. On an RTX 50 with an NVIDIA driver older than 621 the game then says to update the driver (a clean
>   installation) instead of offering to raise Windows' GPU timeout: six of seven such hangs in players' reports were on
>   drivers 616 and 617. The timeout is never asked about once it is 10 s.
> - F10 → Output → «Vertical sync» (off by default): no tearing on a screen without G-SYNC or FreeSync.
> - The new switches, vertical sync and device-removed data no longer make the next start rebuild the kept shaders.
> - A `last run` line near the log's start says how the last run ended, so a crash report has it.

> **0.48.18: a safer start after a crash.**
> - If the game went down while it was building shaders, the next start builds them on 2 threads, not all of them.
> - After a crash from the graphics card's short timeout (Windows' `TdrDelay`, 2 s by default), the game offers to raise
>   it to 10 s (administrator rights; it takes effect from the next start of Windows). «Not now» and it does not ask
>   again until another such crash.

> **0.48.17: no cheat menus on LinkoArts' servers, the RP server's windows, switching the character.**
> - On a server whose locks hold `menu`, F10's Linkomods (the mods' settings changed from the game) says «disabled on the
>   server»; the picture, the controls, the FPS and the camera stay. A server that refuses the game for files it does not
>   allow says which, large, and what to do.
> - The RP server: a new character (first and last name, date of birth, sex, then the look) made before the lobby, the
>   passport; the RP chat (/me, /do, /s, /w, /b, /try); Home → «Money» (cash and bank, the log, handing cash over, a
>   transfer by account number, paying in and taking out, each confirmed) and «Documents»; «Unconscious» with its timer,
>   a medic or the hospital; raising another player; the admin jail's band. The RP save profile starts from the shared base.
> - Home → «Character»: switching between Jason and Lucia.
> - The shader heap window's answer and how nv-profile went are in the log.

> **0.48.16: the game itself offers to raise a small NVIDIA shader cache.** In players' reports a 512 MB shader heap
> gave 21 "device lost" crashes in 10 sessions (2048 MB: 10 in 173), and most such players run an old launcher that never
> asks. Now on NVIDIA, when the heap is below 2048 MB (1024 MB for cards under 12 GB), a window in the game offers to
> raise it with administrator rights; it takes effect from the next start. Two «Not now» and it stops asking.

> **0.48.15: no more `+0x4aad563` crash when a vehicle without a known model is looked at.** The game's search for
> entities near a point read the model of a vehicle whose model it did not know (a trainer's half-made plane) and
> crashed; now, only there and only on the known 1.0.2.1 code, that entity is skipped the function's own way.
> `LARP_ENTITY_FAULT=1` keeps the old crash.

> **0.48.14: no more `+0x3de5030` / `+0x3de5cea` crash in some story scenes.** The game's script interpreter read an
> empty pointer in a call the game itself made (prison scenes, a cutscene loading); the same players crashed on the
> same scene every time. Now, only in exactly that call and only when the code is the known 1.0.2.1 code, that one
> script call is ended the interpreter's own way and the game goes on; the log says how often. A cutscene or a mission
> step may be skipped then. `LARP_SCRIPT_FAULT=1` keeps the old crash.

> **0.48.13: the shared online start, cleaned.** The save every player starts online from keeps only the game's own
> two blocks and is numbered from 1; nothing of mods, no personal data in it. Players who already have it keep theirs.

> **0.48.12: LinkoArts Online, stage 2.** A greeting window of its own when you are in the world (not on the loading
> screen), with «Далее» and then «Изменить внешность?». A new **Home** menu: vehicles (5 Mur tokens, helicopters and
> planes 10), teleports (places 5, map waypoint 15, the spawn point free), balance with game $ for tokens, players,
> rules, report, and an admin panel for admins. Notifications top right, the balance by the corner, lobby chat on **T**.
> On a server with accounts the game plays on saves of its own (`LARP_SAVES_PROFILE=online`), started for everyone from
> one shared save (`runner\online-base`); single-player saves are never read for it or changed. With LinkoArts Launcher
> 0.8.1 and Kerosene Multi linkoarts.9.

> **0.48.11: LinkoArts Online (test).** The LinkoArts server is now a full online server for 50: a greeting with the
> server's text and rules when you join, sign-in by nick and password, a character that is kept, and a player menu on
> **Home** (character with a preview, shop, players online, rules, report a player, settings, leave the server).
> «Home — меню» is shown bottom-left while you are on such a server. With LinkoArts Launcher 0.8.0 and Kerosene Multi
> linkoarts.8. You can ride as a passenger in another player's car (F at their car). Other servers and solo play are
> unchanged.

> **0.48.10: Series X can be chosen in F10 again.** LinkoArts Launcher starts the build with `--console series-s`, and a
> console on the command line greyed the F10 Console row out, so players could not switch to Series X. The row now
> always switches; the choice is saved, and the launcher (0.7.10 and newer) starts the next run with it. Launcher 0.7.15
> leaves `--console` out once F10 has a choice.

> **0.48.9: no more `+0x2279daa` stop while a place streams in.** That crash is the game's own deadlock check: while it
> holds itself to stream in the place around you it decides the streaming is stuck and stops (an `int3` followed only by a
> return). 0.48.8 let the pool grow then, but a 6 GB card still stopped there with the pool growing. Now that one check is
> stepped over and the game goes on waiting for the place to load; the log says how often. `LARP_STREAM_BREAK=1` keeps
> the old stop.

> **0.48.8: the `+0x2279daa` crash on 6-8 GB cards.** While the game holds itself to stream in the place around you,
> the pool of streamed memory was held to what the card had free; with the card full nothing could come in and the
> game broke off (`0x80000003 +0x2279daa`): all 14 such crashes in players' logs on 0.48.x were that. Now in that pause
> the pool may always grow to the lowered budget and 256 MB past its use, into the PC's memory when the card is full:
> a moment slower while the place loads, and no crash. `LARP_PAUSE_SPILL=0` brings back the old rule.

> **0.48.7: no more 30 frames a second by default.** The game's own frame-rate cap is 30. In players' logs, 30 of 64
> sessions where the cap was left unset (37 players) sat at exactly 30 frames a second, cards that make far more among
> them; none of 107 sessions with the cap at 60 did. An unset cap is now 60 (F10 shows "default (60)"); a cap chosen
> in F10 or `LARP_FRAME_RATE` still wins. Measured on an RTX 4060 with the cap unset: 30.0 → 34.0 frames a second.

> **0.48.6: three of larp's fixes against GPU resets.** GPU memory is let go only after the locks that guard it (#6276),
> the present's wait drains only the queue that presents, not ones whose work is not published yet (#6286), and copies
> of a texture rectangle wait for the piece of memory they come from to stay (#6285). Device losses (`0x887A0005`/`6`)
> were the most frequent crash on 0.48.3, mostly while shaders are built at the start. Measured on an RTX 4060: the
> same frame rate as 0.48.4.

> **0.48.5: a crash in one part of the map.** With the Series S profile the game keeps a small pool of 48-byte graphics
> records; in a dense part of the map it can run out, and the game then wrote the new record at address 0 and closed
> (`0xc0000005 +0x4f3fc13`, larp#6419: one player's RTX 4080 ten times, 2-17 minutes in, always the same streets). Now
> such a record waits for one to be freed and the game goes on (the log says how often).

> **0.48.4: frame generation follows the game.** 0.48.3 held frame generation to what a display shows with the game at
> 30 real frames a second, but most players' games make 15-25: on 59-75 Hz displays it went from 3x to 2x for nothing (the
> game made the same 16-21 frames either way, and a third fewer pictures were shown), which read as the update losing fps.
> Now it starts from a game of 20 real frames (60-75 Hz: 3x) and follows what the game makes while playing, every 3 s:
> one step down only when the game is held at the display's refresh, one step back up (to what was asked at most) when
> there is room. Each step is in the log; `LARP_FG_ANY_RATE=1` still lifts it.

> **0.48.3: mouse and keyboard.** With mouse and keyboard chosen, the game takes the mouse as soon as its window is the
> active one (at the start, after Alt+Tab, after a click on the title bar), not only after a click inside it; never over
> F10, the map or a key being rebound. The game's window is also brought to the front once when it first shows, so the
> keyboard and the mouse go to the game and not to the launcher behind it. A wheel, pedals, a flight stick or a pad
> with a drifting stick no longer turns the keyboard and mouse off: a device counts as used only while it moves, not
> while it just sits off its rest. **AMD Radeon:** an RX 6700 XT on 0.48.2 still had its card hang for 25 s and reset; the
> two loop and edge translations AMD's own release line uses against that hang (`LARP_LOOP_EXIT`, `LARP_JOIN_EDGES`) are
> now on with an AMD card too, so on AMD the shaders are built once more (`=0` turns either off). NVIDIA and Intel keep
> 0.48.2's shader cache. **Frame generation on a 60 Hz display:** a picture past the display's refresh is not shown but costs
> one of the game's own frames, so 3x on 60 Hz left the game 15 real frames a second (45 shown). Frame generation is now
> held to what keeps the game at 30 real frames at the display's refresh (60 Hz: 2x, 120-144 Hz: 4x); the start log says
> the refresh and the limit, `LARP_FG_ANY_RATE=1` lifts it.

> **0.48.2: AMD Radeon cards.** On an AMD card under Windows, larp's two fixes for device losses (`LARP_NO_LIVE_QUADS`,
> `LARP_HEAP_FIRST_LANE`) are now on by default: every RX 6000 player's GPU was reset within the first minutes in the world
> (`0x887A0006`, a page fault past the view heap). NVIDIA and Intel are unchanged and keep their shader cache; on AMD the
> shaders are built again. `LARP_NO_LIVE_QUADS=0` / `LARP_HEAP_FIRST_LANE=0` turn them off.

> **0.48.1: larp's automatic safe mode is off.** In 0.48, after a crash or the launcher's Stop, the next start ran in larp's
> safe mode: no mods or online play, no frame generation, windowed, and a pipeline cache of its own (the shaders built
> again). It now runs only when asked (`--safe`, `LARP_SAFE_MODE=1`; `LARP_SAFE_AUTO=1` brings the automatic one back).
> The shader cache is the same as 0.48's. Everything else is 0.48, below.

> **0.48: the base is larp main 8a86de912 of 12 Dec 2026 (419 changes), with fixes from players' logs of 0.47.** larp:
> the frame generation pacer no longer ends a wait early (an RTX 5060 Ti's driver crashed there three times on 0.47),
> a safe mode after crashes at the start, about 7 % faster shader translation, ray tracing, texture memory and
> streaming fixes. The frame rates of 0.47 stay (players' same-settings logs: +12-30 % where the card is the limit).
> The shader cache is built again at the first start; with launcher **0.7.10** the game's own watchdog stays off until
> the build has reached the world, so a long first build no longer ends in `watchdog_start`. Checked on NVIDIA only.

> **0.47: about 10 % more frames, from VODKA and a newer larp.** Measured on an RTX 4060 + Ryzen 5 7500F, one save, no
> frame generation, the same scenes: 0.46 35.3 fps, 0.47 about 38.9. From VODKA (github.com/skuza-oss/vodka, GPL-3.0):
> 16-bit float results in shaders made by one card operation instead of 43 (`LARP_F16_NATIVE=1` for the exact short
> form, `=0` for the old one), fast math on float arithmetic outside position, depth and NaN tests (`LARP_FAST_MATH=0`
> turns it off), DLSS preset K by default
> (`LARP_DLSS_PRESET=M` for M); its deferred command lists are in, off (`LARP_DEFER_LISTS=1`: no frames gained here,
> and with MVFG 2x they halved the title's frames). The base is larp main c2f2cc121 (evening of 11 Dec, 99 changes). The shader cache is
> made anew: the first start waits about 25 minutes. Any of these lines goes into the launcher's launch options.
> Checked on NVIDIA only (also with DLSS frame generation and MVFG 2x). **Frame generation: pick DLSS-FG.** With this
> build and preset MVFG 2x runs worse; DLSS-FG (in F10, the frame generator DLSS) is the better choice on RTX 40/50.
> Everything else is 0.46, below.

> **0.46: settings the game applies by a frame reset change at the next start.** Sun shadows, sync interval,
> reflections and the like, changed in F10 during play, stopped the game twice in players' logs of 11 Dec (20 s with
> no frame and the game's watchdog; an access violation within a second). They now take effect at the next start;
> `LARP_LIVE_FRAME_RESET=1` changes them in play again. With launcher **0.7.7**, a key layout of your own carried over
> from earlier builds goes back to Classic PC at the first start of 0.46 (your file is kept as
> `controls.<build>.bak.ini`): such layouts crossed actions ("the punch key jumps"). Set your own keys again in F10,
> Controls. **Not checked in a real game yet.** Everything else is 0.45, below.

> **0.45: the base is larp main 792dc65 of 11 Dec 2026 (322 changes since 0.44), with fixes from players' logs.**
> larp: the automatic streaming budget is at least 2400 MB (a smaller one on 6-8 GB cards ended at `+0x2279daa`),
> streaming pressure every frame on 6 GB cards, 32 MB texture heaps under 10 GB, waits for the card bounded to 60 s,
> keyboard driving live in F10, KB/M presses kept through hitches, right stick on keys, recommended settings for this
> PC at the first start, many shader and GPU fixes. Ours kept with it: #2203's pause loan, #4097, 0.43's growth,
> #4256, 0.44's sticky driver, mouse flight, Linkomods and lobbies in F10. **A processor without AVX2, FMA, BMI or
> LZCNT** (Intel before Haswell) is now refused at the start with the reason instead of hanging with no window (two
> PCs hung 6 and 16 minutes on 11 Dec); `LARP_ALLOW_OLD_CPU=1` starts anyway. About 40% of shaders are translated
> again: **the first start after the update builds them for 15 to 25 minutes at the main menu**, with the count on
> top; do not close the game. Use launcher **0.7.6**. **Not checked in a real game yet.**

> **0.44: keyboard driving keeps the keys at the wheel.** With F10 Keyboard driving on, the build read who sits at
> the wheel anew on every frame, and one misread frame gave gas and brake back to the mouse buttons (players: "the
> gas jumps between W and the mouse"). Now the player stays the driver of the car they drive until they leave it,
> and seat changes are written to the log. The game's own crash handler tries to send its dump to an outside service
> after a crash; that connection is refused (only this PC is reachable), and the log now says so. Use launcher
> **0.7.5**: it names the `+0x2279daa` crash (out of streaming memory) and sends game logs and crash reports with one
> yes. **Not checked in a real game yet.** Everything else is 0.43, below.

> **0.43: fewer hangs on cards under 10 GB.** The automatic streaming budget (a third of the card) now grows while
> the pool is full and the card has room: by what is needed and 64 MB, one step at a time, keeping 512 MB of the card
> free, at most to the game's own budget; it steps back when the card runs short. A budget set in F10 does not move.
> From a player's log (laptop RTX 4060 8 GB): the pool sat at 2396 of 2396 MB, refused 52 million times a minute with
> 2 GB of the card free, until the game stopped in a wait the loan of 0.40 does not cover. **Not checked in a real
> game yet.** Everything else is 0.42, below.

> **0.42: the base is larp main a844865 of 10 Dec 2026 (38 changes since 0.41), with fewer crashes.** larp fixed
> writes and reads of freed memory and thread races that can end the game with `0xc0000005` (#5488, #5461, #5490,
> #5470, #5466), the order of ray-tracing barriers and GPU queues (#5464, #5484, #5507, against NVIDIA hangs), squares
> in the sky and clouds while the camera turns (#5522). LinkoArts adds larp PRs #5124 and #4620 (not in larp main yet):
> when the PC is short of memory for a moment, command lists and heaps are tried again instead of ending the game;
> #4097, a 128 MB reserve above the lowered stream budget for small pieces (on cards under 10 GB; its author measured
> 21.4 -> 25.0 fps median on 8 GB), joined with 0.40's loans; and #4256, empty texture heaps kept mapped while the card
> has room, so a late read of a freed texture no longer loses the device.
> **The shader translator did not change: 0.41's shader cache is kept;** pipelines are built once more.
> **LinkoArts Online** with Kerosene Multi 1.1.1-linkoarts.1: the lobby is run from F10 → Linkomods → «Пати» (create a
> private or public lobby, the public lobby list, leave), players' names are drawn above their heads, the MULTI bar can
> be hidden for good. **Not checked in a real game yet** (neither this nor the memory changes above).

> **0.41 fixes square shadows on NVIDIA cards, above all the RTX 50 series:** dark 16x16 squares on sunlit
> ground and grass with soft shadows on (reports from an RTX 5080 at ultra). The sun shadow's min/max mips were
> built one texel off on NVIDIA; LinkoArts takes larp's fix from its PR #4426 (not in larp main yet). **The shader
> translator changed: the first start of 0.41 translates the shaders again.** Everything else is 0.40, below.

> **0.40: the crash at +0x2279daa is fixed, and the base is larp main of 10 Dec 2026** (64 changes since 0.39).

### New in 0.40

- **The crash `0x80000003` at `+0x2279daa` is fixed** (the game stopped by itself after 15-40 minutes, mostly on cards
  under 10 GB; larp #1523, #3453, #5372). The streaming pool filled up, the game paused to stream and could not finish
  the pause. LinkoArts takes larp's fix from its PR #2203 (not in larp main yet): while the game waits on streaming, the
  pool may grow past its budget, never past the card's free room.
- **Button prompts follow the device you used last, live** (larp): keys, Xbox or PlayStation, prompts already on
  screen too. LinkoArts' "Live" setting now does the same.
- **larp:** saves are sturdier (a torn write no longer replaces the last whole save), the pipeline cache is written
  more safely, DirectStorage stops before the drive fills, F7 stays the first-person switch, a known crash's log line
  names its cause; small sound, menu and log fixes.
- **No new shader translation:** the shader cache of 0.39 fits, the first start is not longer than usual.
- **Not checked yet:** all of it in a real game, speed. The crash fix is larp's PR, not yet reviewed by larp.

> **0.39.1 fixes two things of 0.39.** Helicopters and planes: in the pilot's seat the mouse now pitches (forward /
> back) and rolls, as in the classic PC version (F10 → Controls → "Fly with the mouse", on by default); with the
> Classic PC keys W/S are the throttle, A/D the rudder, I/K or Numpad 8/5 forward / back, J/L or Numpad 4/6 the roll.
> And the car camera's alignment can be changed in F10 again (Controls → the car
> camera row: on / auto / off). The start's `LARP_VEHICLE_AUTO_CENTER` (set by LinkoArts Launcher and Играть.cmd) had
> locked the row ("Set by LARP_VEHICLE_AUTO_CENTER"); it is now only the default, F10's choice goes into controls.ini
> and is kept, and the row shows the mode in force (F8 changes it too). Everything else is 0.39, below.

> **0.39 updates the base to larp main after v1.3.1-rc** (about 30 changes since 0.38; larp's v1.3.0 is now all in
> main), with LinkoArts' own changes on top. A test build: **the author tried it before the release with LinkoArts
> Launcher 0.6.5 and MurCHAT (online setup, F10's Party, invites); speed not measured.**
> If it runs worse for you, LinkoArts Launcher's Changes tab goes back to 0.38.

### New in 0.39

- **A wait inside the game no longer spins the CPU:** the fence at +0x4FB0AD0 is waited on with WaitOnAddress (larp #4477).
- **DirectStorage:** urgent reads keep their priority (larp #4014); after a failed open the store stops writing (#3292);
  common source errors are explained in the log (#4668).
- **NVIDIA's shader heap** is read from the profile that applies to the program's path (larp #4313).
- **Shader translation fixes:** half-precision interpolation (#4584), large VALU destination codes refused instead of a
  crash (#4293).
- **The pipelines' warm manifest** is kept when a diagnostic switch is set and knows modules by their content (#3772, #3062).
- **Shaders are translated once more at the first start:** the translator changed again.
- **F10 in LinkoArts Launcher's style, with the mouse:** the "new look" is now the default, in the launcher's dark
  colours with its violet accent and Segoe UI, words as written. Point and click tabs, rows, the arrows of a value,
  a value in the list on the right and the buttons at the foot; the wheel moves through the rows; the right mouse
  button goes back. Pads work as before (LB/RB, A/B/X/Y). The classic panel is still one row away (Menu style).
- **The camera following a car and the mouse rows change at once in the new look too** (they said "at the next start").
- **Linkomods, a new F10 tab** (both looks): the mods switched on in LinkoArts Launcher (0.6.5 or newer), in its
  order, with their keys and the settings that can be changed in game; with only the multiplayer on, only its
  settings are there. A change goes into the mod's own file at once; Kerosene Multi takes "Online" and the
  position rate while playing, the rest at the next start (the tab says which).
- **Join a friend in F10** (Party): those playing now with an open lobby — MurCHAT friends and people from shared
  MurCHAT servers — are listed; Enter asks to join, the friend's launcher lets you in and the game moves to their lobby.
- **Join by code in F10** (Party): type a private lobby's code right in the menu (letters and digits, Enter); the
  game moves to that lobby within a second.
- **Invite through MurCHAT from F10** (Party): MurCHAT opens over the game with your friends to pick; each gets a
  Join button, and their launcher asks "join?", gets what is missing and starts the game into your lobby.
- **Keys in the new F10:** Controls → "Keys": the layout (Classic PC, Modern PC, Custom), every control's key with
  its name in Russian (Enter or a click, then the new key or mouse button), and reset every key. Kept in controls.ini,
  which LinkoArts Launcher keeps outside the build's folder: an update does not reset it.
- **The party in F10** (Linkomods, first section): switch the multiplayer on when it is missing or off (the launcher
  gets it; restart from the same place), the lobby (code, connection, players), every player of it and where they
  are (in the game, joining, connection lost, left; with LinkoArts' Kerosene Multi), invite every friend online at
  once, and each MurCHAT friend with their invite or, once in, their state in the lobby.
- **Invite MurCHAT friends from the game:** with LinkoArts Launcher linked to MurCHAT for PC, F10 → Linkomods lists
  your friends (online first) with what became of each invite; Enter or a click invites one, and their MurCHAT gets
  a Join button that brings their game into your lobby. The lobby code is shown there too.
- **The camera following a car can be turned off and on while playing:** F10 → Controls → «Выравнивание камеры»
  (on / auto 1.5 s / off), or F8. Before, it needed a restart when the game started with it on and the mouse not
  hooked (a pad player always); now it is hooked from the start and the row is in Russian.
- **Not checked yet:** speed; joining a friend from a shared MurCHAT server (only friends were tried).

### Earlier, in 0.38

> **0.38 updates the base to larp main after v1.3.0** (10 changes since 0.37), with LinkoArts' own changes on top.
> A test build: **not started by us before the release, speed not measured.** If it runs worse for you, LinkoArts
> Launcher's Changes tab goes back to 0.37.

### New in 0.38

- **The first start compiles less twice over:** pipeline workers no longer compile the same new shader at once
  (larp #4434; larp's A/B on NVIDIA with a cold driver cache: 14 % less CPU time for the whole world load).
- **DLSS frame generation is given up, not retried, when the NVIDIA driver refuses it** (larp #4418), and two frame
  generation fixes from v1.3.0 are on main now (larp #4420).
- **A warning in the log when a stream budget set at launch is too small** for the world to stream in (larp #4320).
- **Ray-traced reflections:** a negative ray start is clamped before it is used (larp #3586).
- **Buffer formats the card cannot use are checked** before a view is made (larp #4179).
- **Two shader optimisation passes** (larp #3758, #3883).
- **F5 can be left to mods:** with `LARP_F5_ON_FOOT=0` (LinkoArts Launcher sets it while Kerosene, Modmee's editor or
  Protagonist Swap is on) F5 opens the mod's menu only and no longer also turns keyboard driving and flight off.
- **Shaders are translated once more at the first start:** the shader translator changed, so the cache of 0.37
  does not match. The first start is long again, as after every such update; later starts are quick. The driver's own
  cache keeps what it can.
- **Not checked yet:** all of it in a real game on our PC, speed.

### Earlier, in 0.37

> **0.37 updates the base to larp v1.3.0 and larp main after it** (27 changes since 0.36), with LinkoArts' own changes
> on top. A test build: **not started by us before the release, speed not measured.** If it runs worse for you,
> LinkoArts Launcher's Changes tab goes back to 0.36.

### New in 0.37

- **Black and flickering objects on NVIDIA fixed** (stale data in mesh-shader pipelines, larp #2811).
- **DLSS frame generation gets the game's camera again:** a driven car's bumper and wheels no longer flicker in
  generated frames (larp #3838).
- **Tiled shadows translate exactly on 32-lane cards** (NVIDIA).
- **Aircraft throttle on W and S** with the Classic PC layout.
- **Crash reports say more:** the bytes of the faulting instruction and the memory at the registers; the log starts with
  the build, the system and the card.
- **Shaders are translated once more at the first start:** larp narrowed the shader cache's key, so the old entries do
  not match. The first minutes may stutter; the driver's own cache stays.
- **Not checked yet:** all of it in a real game on our PC, speed.

### Earlier, in 0.36

> **0.36 updates the base to larp main after v1.2.6-rc.2** (4 changes since 0.35), with LinkoArts' own changes on top.
> A test build: **not started by us before the release, speed not measured.** If it runs worse for you, LinkoArts
> Launcher's Changes tab goes back to 0.35.

### New in 0.36

- **The game's archives are read about 4x faster:** each DirectStorage worker reads through a file handle of its own
  instead of queueing behind the others (larp's A/B on NVMe: p99 from request to completion 329 -> 89 ms). Drives that
  seek (hard disks) keep reading one at a time. This may cut the hitches while the world streams in; not measured by us.
- **Stair-stepped edges of tiled shadows on NVIDIA fixed** (ten shadow shaders translated as lane pairs). These ten may
  be translated again at the first start.
- **Pipeline blobs with static samplers from larp 1.2.2-1.2.3** (our 0.31-0.33) are no longer read; those pipelines are
  compiled once more, while the driver's own shader cache keeps serving what it holds.
- **Not checked yet:** all of it in a real game on our PC, speed, how much is compiled again.

### Earlier, in 0.35

> **0.35 updates the base to larp main after v1.2.6-rc.1** (15 changes since 0.34), with LinkoArts' own changes on top.
> A test build: **not started by us before the release, speed not measured.** If it runs worse for you, LinkoArts
> Launcher's Changes tab goes back to 0.34.

### New in 0.35

- **Reflections no longer break into 4x4 squares** on water, boats and glass on NVIDIA cards: a reciprocal in the
  translated shaders is rounded correctly. This changes the shader translation, so **the shaders may be compiled once
  more** at the first start (not checked).
- **The draw distance holds.** The game reset `lod_scale` about 40 seconds into a run, so lowering it did nothing after
  that; it now stays at what was asked.
- **A warning in the log when frame generation makes frames larger than the screen** (a 4K output on a 1080p or 1440p
  monitor costs frames), naming the resolution to set.
- `LARP_DSP_REVERB=0` bypasses the reverb on the CPU (for comparing audio stutter); the pipeline cache no longer fails
  when two runs write the same file; mods: an `.asi` beside ViceHook is left to ViceHook; `LARP_STACKS` guarded.
- **Not checked yet:** all of it in a real game on our PC, speed, whether the shaders are rebuilt.

### Earlier, in 0.34

> **0.34 updates the base to larp main after v1.2.5** (141 changes since 0.33), with LinkoArts' own changes on top.
> A test build: **not started by us before the release, speed not measured.** If it runs worse for you, LinkoArts
> Launcher's Changes tab goes back to 0.33.

### New in 0.34 (from larp v1.2.4 – v1.2.5 and main after it)

- **GPU-side fixes:** held queue waits and signals keep their fence alive; a sampler written into a heap of views
  becomes a null view; sparse unmaps wait for copy-queue writes; a readback race; the 64-byte resource description;
  packed index buffers for ray tracing sized from every record; texture copies checked first. Whether they lower the
  0x887A0005 crashes is not known yet.
- **Frame generation:** Streamline reprojection and history resets fixed, Streamline checks the card the game runs on;
  an unknown `LARP_DLSS_PRESET` number falls back to preset M.
- **play.log says NVIDIA's shader heap size at the start**, and frame reports show peak GPU memory.
- **Settings:** a settings.ini that is not UTF-8 is read instead of wiped; controls.ini in UTF-16 or a code page is read;
  F10's controls rows show the value the game uses.
- **Controls:** alternative movement keys, headlights on Xbox X, Raw Input follows the mouse capture, flight triggers
  and IJKL no longer leak into throttle and camera.
- **Audio:** a working spatial endpoint when spatial audio fails to start; a failed XMA decoder is reported.
- **Saves:** duplicate containers left by a crash during migration are removed.
- Italian translation, loader hardening, small speedups (frame interval, memory ranges, DirectStorage).
- Left out: larp's project service (PR checks, Radicle mirror, PR grouper) and the LarpCity name in the window title.
  `LARP_HOST_FLOAT` was taken back by larp itself until 1.3.0.
- **Not checked yet:** all of it in a real game on our PC, speed, whether part of the shaders is rebuilt once.

### Earlier, in 0.33

> **0.33 updates the base to larp main after v1.2.3** (64 changes since 0.32), with LinkoArts' own changes on top.
> A test build: **not started by us before the release, speed not measured.** If it runs worse for you, LinkoArts
> Launcher's Changes tab goes back to 0.32.

### New in 0.33

- **Faster:** shader translation about 27–34% less work, quicker pipeline preparation (warm manifest, cached root
  signatures), a faster present path, fewer redundant GPU calls, the mimalloc allocator. Frame rate in the world not
  measured.
- **Fixed:** input stuck after closing F10 with a key held or a drifting stick; async-call and GPU-wait races; a memory
  error in big blocks; loader guards; zip-logs keeps both of two same-named logs; the logged fps line covers the whole
  interval.
- **DualSense and DualShock 4 touchpad**, and DualSense adaptive trigger strength in F10.
- **Classic PC is the default keyboard layout** (Shift runs, Space jumps, Ctrl crouches, F or E gets in and interacts,
  T is the phone, W and S drive). Modern PC, the layout of 0.30–0.32, is one pick away in F10 → Controls or in
  LinkoArts Launcher 0.5.0, which also keeps the layout through updates.
- Opt-in pipeline prewarms: `LARP_QUAD_PREWARM`, `LARP_KEEP_WORLD_LOAD`.
- Left out: larp's own project service (CI checks for pull requests, the PR grouper, governance documents).
- **Not checked yet:** all of it in a real game on our PC, speed.

### Earlier, in 0.32

> **0.32: button prompts that follow what you play with.** Same base as 0.31 (larp v1.2.3). A test build: **not
> started by us before the release.** If it runs worse for you, LinkoArts Launcher's Changes tab goes back to 0.31.

### New in 0.32

- **Live button prompts** (F10 → Controls → Button prompts → **Live**, or `LARP_PROMPTS=live`; LinkoArts Launcher 0.4.9
  turns it on with its "Buttons follow what you play with" switch): pick up the gamepad and the game shows its
  buttons, touch the keyboard or the mouse and it shows keys — PlayStation symbols for a DualSense or DualShock 4,
  Xbox letters for another pad. A screen already on display changes its buttons the next time it opens.
- A drifting stick does not count as using the pad; a mouse bump of one or two counts does not count as the mouse.
- **Not checked yet:** in a real game. GitHub built it and ran the tests.

### Earlier, in 0.31

> **0.31 updates the base to larp v1.2.3** (CNF build, Community Enhanced Fork, now github.com/larpcity/larp,
> main after v1.2.3), with LinkoArts' own changes on top as in 0.30. A test build: **not started by us before the
> release, speed not measured.** If it runs worse for you, LinkoArts Launcher's Changes tab goes back to 0.30 or 0.22.1.

### New in 0.31 (from larp v1.2.0 – v1.2.3, 158 changes)

- **Square shadows and dark patches after a restart on NVIDIA fixed** (larp fixes the order of the game's static
  samplers). Square reflections on NVIDIA fixed too.
- **One-time partial rebuild:** the first start after 0.30 rebuilds the pipelines that use static samplers once
  (larp measured ~31 min on an RTX 3070 Ti, ~10 min on an RTX 5090 Laptop; later starts as quick as before).
- **Shader translation about 40% faster**, fewer multi-second freezes (`quad_mask`), DirectStorage stall fixed,
  many GPU-side speedups, crash fixes (async calls, descriptor slots, heap caches), safer audio decoding.
- **larp's own Russian translation** (by the larp community) for the F10 menu, the F9 overlay, the pipeline banner
  and the advisor replaces ours; the F10 title still says LinkoArts.
- Map zoom with the mouse wheel (`LARP_MAP_MOUSE=wheel`), Alt+Enter remembered, the cursor hidden in gamepad-only
  mode, DualShock 4 light bar, live DualSense light bar and haptics in F10, F9's 1% lows agree.
- Everything LinkoArts added in 0.30 stays: the window's name and number, LinkoArts Launcher's switches and Mode tab,
  F10 Restart through the launcher, MFG Unlocker for RTX 20/30 from the launcher.
- **Not checked yet:** all of it in a real game on our PC, speed, AMD and Intel (no FSR library in the package yet),
  Windows 10.

---

## Русский

> **0.51.0: окна РП-сервера.**
> - Home на РП-сервере: голос (микрофон, клавиша, дальность, громкость, устройства) и звонки по телефону; своя
>   недвижимость с хранилищем и ключами; окно работодателя; штраф, обыск и наручники у полиции; ход лечения у медиков.
> - «Без сознания»: кто вас поднимает, сказано один раз; на носилках и в скорой окно становится узкой полосой и не
>   закрывает дорогу.
> - Списки с сервера показываются сразу, длинные тексты и названия видны целиком.
> - Поток машин на РП-сервере задаёт сервер; ваш выбор в F10 возвращается после выхода с него.
> - РП начинается с пройденной игры: районы и двери открыты, сюжет не мешает. Персонаж, деньги и вещи хранит сервер,
>   одиночная игра и её сохранения не меняются.
> - С LinkoArts Launcher 0.8.46 на карте игры слова РП-сервера и наш значок банкомата. Файлы игры на диске не
>   меняются, одиночная игра прежняя.
> - Подсказка «Home — меню» уходит через 30 секунд после входа в мир.
> - ⚠ Первый запуск после обновления дольше обычного: готовые шейдеры 0.50.0 берутся из кэша, но проверяются заново
>   (может занять до получаса, полоса вверху экрана). Не закрывайте игру: следующие запуски обычные. Основа
>   (VODKA 0.9.0) и её настройки те же.

> **0.50.0: основа VODKA 0.9.0 — ровнее кадры, Reflex, подгрузка, дождь.**
> - ⚠ **Первый запуск после обновления заново собирает шейдеры** (на RTX 4060 — около 30 минут, полоса вверху
>   «Loading shaders from the cache»). Не закрывайте игру, пока полоса не дойдёт до конца: следующие запуски — минуты.
> - Плавная подача кадров (VODKA 0.9.0): ровные промежутки между кадрами в плотном городе и на скорости, когда игра идёт
>   ниже предела fps (по замерам VODKA 1% низких кадров +20–25%). Новая строка F10 «Плавная подача кадров»; с генерацией
>   кадров выключается сама. `LARP_FRAME_PACING=0` — выключить.
> - Reflex решает по 16 кадрам, а не по 4 (VODKA 0.8.2: +3% fps и короче худший рывок, когда упирается процессор).
> - Подгрузка и отрисовка VODKA 0.9.0 по умолчанию: ровнее подгрузка текстур на скорости, легче работа с дескрипторами,
>   точный таймер ограничителя кадров и три буфера. Без `LARP_FRAME_SPIN=1` процессор по-прежнему не крутится в ожидании.
> - Кэш драйвера NVIDIA прогревается на старте, только если хватает свободной ОЗУ (`LARP_DRIVER_CACHE_WARM=auto`): на
>   16 ГБ старт не зависает.
> - Картинка: дождь по умолчанию совпадает с небом (Rain Fix), нет мерцания одежды и волос на NVIDIA, нет искр от фар на
>   мокрой дороге, окна ночью не мигают, нет ряби на ткани и мостах.
> - Меню F10 LinkoArts, клавиатура и мышь, лаунчер и всё из 0.49.x — на месте; рекомендуемые настройки и автосохранение —
>   как в 0.49.11.

> **0.49.11: без мерцания от «Рекомендуемых настроек».**
> - «Рекомендуемые настройки» для RTX 20 и 30 больше не ставят тени, освещение, отражения, воду, зеркала и объёмные
>   эффекты на «Низко»: на 0.49.10 в заходе ровно с этими «Низко» текстуры быстро мерцали. «Производительность»
>   апскейлера и кнопка «Вернуть как было» остаются. Если вы приняли рекомендации 0.49.10 и видите мерцание — нажмите
>   «Вернуть как было» в окне рекомендаций или верните эти настройки в F10.
> - В пакете — NOTICE.md (авторские права и бренд LinkoArts) и licenses\ (лицензии чужих проектов).

> **0.49.10: RTX 20 и 30 — больше своих кадров; новая иконка; в РП нет пауз от автосохранения.**
> - DLSS на RTX 20 и 30 (Turing, Ampere) по умолчанию берёт прежнюю модель CNN (пресет E): на этих картах она заметно
>   легче новой (transformer, K). На RTX 40 и 50 — K, как было. LARP_DLSS_PRESET=K — вернуть новую модель.
> - «Рекомендуемые настройки» для RTX 20 и 30 настроены на 30–40 своих кадров без генерации: апскейлер
>   «Производительность»; тени, глобальное освещение, объёмные эффекты, отражения, вода, свет и зеркала — «Низко».
>   Новая кнопка «Вернуть как было» восстанавливает всё, что было до применения рекомендаций.
> - Игра и её окно — с новой иконкой LinkoArts (жёлто-чёрная LA ARTS).
> - В РП и онлайне (профиль сохранений сервера) автосохранение самой игры выключено: прогресс хранит сервер, а неудачное
>   автосохранение («Не удалось сохранить игру») ставило игру на паузу. Одиночная игра — как настроил игрок.
> - LARP_EARLY_COPY_KB — порог ранней отправки копий (умолчание прежнее); LARP_AUTO_USER=1 (только для тестов, по
>   умолчанию выкл.) проходит стартовый экран без клавиатуры.

> **0.49.9: онлайн-мод в F10 находится и без списка лаунчера.**
> - Окно приветствия, страница сервера и файлы онлайн-мода в F10 ищутся там же, где моды ищет загрузчик модов, а не
>   только через список, который лаунчер пишет при «Играть».
> - Редактор персонажа РП, шаг «Одежда»: выбранный «Образ N» считается полным комплектом — «Далее» больше не требует
>   верх, низ и обувь, и новый игрок попадает в мир.
> - Места РП на карте подписаны («Больница», «Отель», названия с сервера): игра берёт для меток онлайн-мода наши слова.
> - Окно приветствия закрывается само, как только онлайн-мод его больше не ждёт, и плашки мода не прячутся.

> **0.49.8: монитор игры в F10 и защита от одного вылета.**
> - F10 → «Разрешение» показывает размеры того монитора, где стоит окно игры (до появления окна — основного): игра на
>   втором мониторе предлагает его размеры.
> - Список команд, у которого состояние отрисовки оказалось по невозможному адресу (освобождённый или затёртый),
>   пропускается с одной строкой в журнале, а не роняет игру (вылет 0.49.4 в коде отрисовки, запись по 0x890).

> **0.49.7: ПК с 16 ГБ больше не уходят в подкачку.**
> - Когда свободной оперативной памяти меньше 1,5 ГБ, дальние текстуры сразу грузятся на 2 уровня грубее (меньше 768 МБ —
>   на 3), а пул потоковых текстур игры перестаёт расти и ужимается до занятого: на ПК с 16 ГБ память больше не кончается
>   и Windows не уходит в подкачку (`LARP_RAM_PRESSURE=0` — выключить).

> **0.49.6: пункт «полноэкранный» в F10 на всех языках.**
> - «Полноэкранный» в «Режиме окна» переведён на все языки меню (в 0.49.5 он был только на английском и русском).

> **0.49.5: экран в F10 и предупреждения о памяти без ложных тревог.**
> - F10 → Экран: «Разрешение» — список размеров, которые умеет монитор, сохраняется в settings.ini (со следующего
>   запуска; по умолчанию игровое 1920x1080, размер рабочего стола — первым пунктом). «Режим окна»: добавлен
>   полноэкранный — окно без рамки, монитор переключается на размер картинки, пока игра впереди (DLSS, FSR и генерация
>   кадров работают как без рамки).
> - «VRAM NEARLY FULL» — только когда видеокарта сама занята на 90% бюджета и больше; «LOW MEMORY» — только когда мало и
>   commit, и свободной ОЗУ, в строке обе цифры. Пока на старте собираются пайплайны и 3 минуты после — предупреждений
>   нет; в «auto» каждое — один раз за сеанс, F11 на предупреждении скрывает их до конца сеанса.

> **0.49.4: меньше фризов и нагрузки на процессор на средних ПК.**
> - Умолчания, как в 0.48.36, там, где 0.49 нагружала процессор сильнее: отложенные списки выключены в запуске, где
>   генерация кадров включена с начала; предел кадров спит, а не крутит процессор последние 1,5 мс; кэш шейдеров
>   драйвера больше не выталкивается из памяти; переведённые шейдеры не сбрасываются после прогрева; фоновые потоки
>   больше не прибиваются к E-ядрам Intel 12–14 поколений. У каждого есть ключ, возвращающий 0.49.3 (см. CHANGES.txt).
> - На ПК с 16 ГБ ОЗУ и меньше детализация текстур по умолчанию — на уровень ниже; выбор в F10 остаётся.
> - Когда свободной оперативной памяти меньше ~1,2 ГБ, дальние текстуры грузятся на 1–2 уровня грубее (ближние как
>   были): на ПК с 16 ГБ при текстурах «full» память больше не кончается и Windows не уходит в подкачку
>   (`LARP_RAM_PRESSURE=0` — выключить).

> **0.49.3: F10 в своём окне.**
> - F10 — окно поверх игры в цветах LinkoArts, с логотипом у заголовка.
> - Поиск по настройкам: в F10 нажмите / или Ctrl+F и наберите часть названия.

> **0.49.2: исправлены два вылета на старте.**
> - Вылет через несколько секунд после запуска на некоторых ПК (ноутбук с RTX 5070 Ti: каждый запуск 0.49.0 и
>   0.49.1): настройки распределителя памяти, которые поменяла новая основа («выделение страниц по требованию» и
>   быстрый возврат памяти), снова как в 0.48. Туда же — вылеты внутри распределителя и переводчика шейдеров на 0.49.0.
> - Если запуск на «Series X», выбранной в F10, падает до появления мира (RTX 5070), следующие запуски идут на
>   Series S — это пишется в журнал, — пока Series X не выбрана в F10 снова.
> - Журнал пишет, когда игра со всеми готовыми шейдерами ждёт нажатия на заставке, чтобы это не путали с загрузкой.

> **0.49.1: внутри VODKA 0.8.1; первый запуск не обрывается; генерация кадров на RTX 20 и 30 снова есть.**
> - Основа теперь VODKA 0.8.1: её исправления вылетов (кончался пул записей отрисовки, вычисления за пределом D3D12,
>   выгрузка текстур партиями на долгих поездках, трассировка лучей не берёт недостроенное), её проход по процессору
>   и видеопамяти, чёрная земля на AMD RDNA, отражения и дальние фонари, нативная генерация кадров DLSS на RTX 50
>   и 2x на RTX 40. Меню, управление и панели LinkoArts — как были.
> - Наш замер (RTX 4060 8 ГБ, Ryzen 5 7500F, 1080p, DLSS «Производительность», без ограничения и без генерации),
>   одна и та же прогулка с одного сейва в одном заходе: 42,5 кадра/с против 40,4 в 0.49.0; 99-й процентиль кадра
>   32 мс против 36; рывков от 50 мс в 5 окнах из 24 против 7 из 27. (0.48.36 на той же прогулке 19.12: 33,5 кадра/с.)
> - Первый запуск сборки, которую ПК ещё не запускал, больше не обрывает сторож самой игры, пока готовятся шейдеры
>   (у ноутбука с RTX 5070 Ti первые запуски 0.49.0 обрывались после минуты без кадра).
> - Генерация кадров на RTX 20 и 30 — от FSR. 0.49.0 искала рантайм AMD FidelityFX только там, куда указывал лаунчер,
>   а на картах NVIDIA он не указывал; теперь сборка находит его рядом с собой и в папке лаунчера.
> - settings.ini из 0.48 читается без предупреждений: собственная генерация larp (mvfg) и DittoSR — как «по
>   умолчанию», 5x и 6x — как 4x, настройки, которых в основе нет, пропускаются.
> - MFG Unlocker: загружается DLL, выбранная в лаунчере (0.49.0 искала файл с именем «1»).
> - В журнале раз в 30 с — сколько ПК занимает фоновая перекомпиляция шейдеров драйвером, пока она идёт, и как
>   идёт подготовка шейдеров (каждая партия: сколько из скольких, из кэша, заново).
> - Первый запуск после обновления снова готовит шейдеры (у нас 4–8 минут); кэш сохраняется.

> **0.49.0: новая основа, VODKA 0.7.7: кадров больше, рывков меньше. Для одиночной игры; РП на этой сборке ещё доделывается.**
> - Сборка пересобрана на [VODKA](https://github.com/skuza-oss/vodka) 0.7.7 (форк larp от skuza), сверху — всё от
>   LinkoArts: наше меню F10, управление с клавиатуры и мыши, счётчик кадров и панели, Linkomods, Home.
>   Сохранения и настройки остаются на месте: папка данных та же.
> - Наш замер на RTX 4060 8 ГБ с Ryzen 5 7500F (1080p, DLSS «Производительность», без ограничения кадров и без
>   генерации), прогулка по одному маршруту: 38 кадров/с против 33 в 0.48.36, 99-й процентиль кадра 36 мс против
>   47 мс, рывков от 50 мс более чем вдвое меньше, видеопамяти нужно примерно на 0,8 ГБ меньше. Один ПК и один
>   маршрут: у вас цифры будут другими.
> - **Первый запуск после этого обновления идёт 8–10 минут на экране запуска.** Кэш шейдеров новый
>   (`cache-vodka-077`), и сборка готовит все известные ей пайплайны; не закрывайте игру, пока идёт счётчик.
>   Следующие запуски — около 2 минут. Первый запуск после следующего обновления сборки может снова быть долгим.
> - RTX 50: цели отрисовки лежат в отдельной куче, как в 0.48. Проверить на RTX 50 нам не на чем.
> - Генерация кадров — от основы: DLSS (RTX 40 и 50), FSR или XeSS. Собственной генерации larp (MVFG), которую
>   ставили пресеты лаунчера, и режимов 5x и 6x в этой основе нет: такая настройка читается как «по умолчанию». На
>   RTX 40 DLSS даёт 2x (3x и 4x — только с DLL MFG Unlocker, выбранной в лаунчере; встроенного разблокировщика из
>   0.48 в основе пока нет). Если кадры стали другими, выберите генератор заново в F10.
> - Пока нет в этой сборке: строк положения и размера HUD в F10 и безопасного режима после нештатного выхода.
> - Известно: экран игры «Автосохранение не удалось» изредка остаётся и не закрывается (видели после телепорта
>   трейнером; в 0.48.36 это тоже есть). Перезапустите игру: сыгранное после последнего автосохранения пропадёт.
> - Известно, онлайн: скрипт онлайн-мода изредка останавливается при входе в мир (нет полосы MULTI и РП-окон).
>   Перезапустите игру.

> **0.48.36: настройки F10 работают сразу при выборе; настоящие фары на H.**
> - F10: настройка применяется сразу, как только выбрана: кнопки «Применить изменения», её счётчика и вопроса при
>   выходе больше нет. То, что работает только после перезапуска (рискованные переключатели теней, апскейлер и его
>   режим), сохраняется, отмечается в строке, и F10 пишет «Применится при следующем запуске: …».
> - Управление: клавиша «Фары (в машине)» жала кнопку X, а это в игре удар из машины (дверью, ногой с мотоцикла).
>   Теперь H жмёт B — настоящую кнопку фар: каждое короткое нажатие переключает свет (ближний, дальний, выключено).
>   Удар получил свою строку «Ближний бой в авто» (B по умолчанию). Своя раскладка: H остаётся на фарах, строку удара
>   можно назначить в F10 → «Управление».
> - Строка крестовины влево за рулём (Q в Classic PC) называется «Левый поворотник / смена персонажа (за рулём)»:
>   в схеме управления самой игры эта кнопка — левый поворотник.

> **0.48.35: отказ в покупке говорит почему.** Покупка машины или авиа за токены без прав (или с неоплаченными штрафами) писала
> «Что-то пошло не так (код no_license)»; теперь — купить лицензию (Home → Документы мэрии) или оплатить штрафы.

> **0.48.34: нитро самой игры на своей клавише; у фар и гудка есть клавиши и в Modern PC.**
> - F10 → «Управление»: «Нитро (в машине, с газом)», по умолчанию N. Нитро самой игры (машина, протюнингованная им в
>   автомастерской: Производительность → Boost) включается кнопкой гудка (LS) с зажатым газом; теперь у него своя клавиша.
> - В раскладке Modern PC у фар и гудка не было клавиши вовсе, поэтому фары в машине было не включить. Теперь по умолчанию
>   фары — H, гудок — G, как в Classic PC. Своя раскладка игрока не меняется; обе клавиши можно сменить в F10 → «Управление»
>   и в «Раскладке» лаунчера. Клавиша нитро — в F10 → «Моды» (лаунчер 0.8.29).

> **0.48.33: весь РП в Home — работы, бизнесы, каталог новичка, город, полиция и её департаменты, жалобы, криминал, пожарные, EMS, государство.**
> - «Работа»: работы сервера с вашим уровнем, надбавкой и рейтингом в каждой; заказы, контракты и маршруты автобуса;
>   механик (ремонт, эвакуация в гараж); тарифы такси; поездку или ремонт можно оценить от 1 до 5 звёзд и чаевыми.
> - «Бизнесы»: покупка, магазин и товары, управление владельца (склад, сотрудники, заказы, улучшения, журнал),
>   инвентарь, поставки для дальнобойщиков, ограбление.
> - «Кем быть»: службы и пути, кто сейчас на службе; заявление с собеседованием; начальник отклоняет его с причиной.
> - Телефон: новости и редакция, объявления, банк (кредиты, вклады, кредитный рейтинг), рабочие вызовы, навигатор.
> - Полиция: «Планшет» (номера, паспорта, розыск, вызовы 911, ордера, угоны, штурм, снаряжение и рация, журнал
>   бодикамеры) и департамент на странице «Фракция»: чья зона вокруг, подразделения, машины и катера станции, вызовы
>   911 департамента, передача вызова или дела задержанного другому департаменту.
> - Жалобы на сотрудников и служба собственной безопасности; «Криминал» (банды, территории, рынок, ограбления,
>   отмывание); пожарные и рейнджеры; EMS (страница медика и «Здоровье»); государство (город, суд, документы мэрии).
> - На всех 11 языках. Каждая страница появляется, когда РП-сервер её предлагает и онлайн-мод передаёт.
> - Запись лаунчера и «Применить изменения» нескольких настроек тоже передают непроверенные только при следующем запуске.
> - Настройки F10: выбранное значение отмечено «изменено» и вступает в силу по кнопке **«Применить изменения»**
>   (первая строка вкладки, со счётчиком) или Ctrl+S; что требует перезапуска, названо, а выход из F10 с
>   неприменёнными правками спрашивает «Применить / Отменить / Остаться». Настройки, стиль меню и клавиши, изменённые в
>   LinkoArts Launcher во время игры, подхватываются примерно за две секунды.

> **0.48.32.1: нет вылета при смене апскейлера на ходу.**
> - F10: «Апскейлер» и «Режим апскейлера» теперь применяются при следующем запуске (F10 так и пишет). Смена на ходу
>   просила у игры сброс кадра, после которого она вылетала, даже после одной смены.

> **0.48.32: нет вылета при переключении теней на ходу; ваша раскладка клавиш остаётся.**
> - Исправлен вылет сразу после переключения в F10 «Тонированных теней прозрачного», «Длинных теней» или «Теней
>   частиц» во время игры: они и такие же непроверенные переключатели трассировки, очередей и буферов теперь
>   применяются при следующем запуске (F10 так и пишет). Импорт или пресет тоже передают непроверенные настройки
>   только при следующем запуске.
> - Своя раскладка больше не возвращается к Classic PC. Лаунчер с 0.7.7 до 0.8.25 делал это при первом запуске
>   каждого нового билда (с окном «Клавиши возвращены к раскладке Classic PC»); лаунчер **0.8.26** так больше не
>   делает. Если в вашей раскладке удар на Space, а прыжок на Shift (названия кнопок геймпада прочитаны как действия:
>   «удар прыгает»), билд один раз исправляет только эту пару: Space — прыжок, Shift — бег, удар — B (или средняя
>   кнопка мыши, если B занята), и в игре появляется короткое уведомление. Раскладку, которую вы сами вернули из
>   `controls.<билд>.bak.ini`, билд не трогает.
> - F10 → «Управление»: клавиша машины, которую Classic PC ставит на Q, называется «Смена персонажа (за рулём)», а не
>   «Радио / меню машины»: за рулём она меняет Джейсона и Люсию. Своей раскладке она сама не добавляется: там Q за
>   рулём остаётся RB, как на геймпаде, пока вы не назначите эту строку.

> **0.48.31: списки РП пишут, что загружаются; метка на карте ставится сразу.**
> - «Недвижимость», «Гараж» и автосалон в Home пишут «Загружаем список с сервера…», пока список сервера не пришёл
>   (его спрашивают при каждом открытии страницы), а не «Сервер пока ничего не продаёт», пока он в пути.
> - «Показать на карте» сразу говорит, что метка стоит: её ставит сам мод, сервера ждать нечего; говорится только
>   отказ.

> **0.48.30: приветствие называет, что есть в Home на этом сервере; правила РП из пакета.**
> - Строка «Home» в приветствии говорит, что откроется здесь: на РП-сервере «работа, документы, деньги, транспорт», на
>   сервере без телепорта — «транспорт, баланс» (раньше телепорт обещался везде).
> - На РП-сервере правила в приветствии, на странице приветствия и в меню берутся из РП-пакета (`rp.toml`), даже если
>   сервер прислал свои.

> **0.48.29: автосалоны и тюрьма на карте РП.**
> - «Карта РП» подписывает автосалоны и тюрьму по-русски (раньше было `dealer` и `jail`); если заказ сдан слишком
>   быстро, F10 говорит почему.

> **0.48.28: меню мест открывает Home, автосалон, конвой.**
> - Зажатая E у банка, пункта лицензий или автосалона открывает Home на нужной странице («Деньги», «Документы»,
>   «Автосалон»).
> - «Автосалон»: машины по группам за $ (по второму нажатию), продать свою; при полном гараже купить нельзя. В «Гараже»
>   видно, сколько мест занято.
> - Полиции в деле подозреваемого: «Вести за собой», «Посадить в машину», «Высадить».

> **0.48.27: выборы, тест на лицензию, заявления, задержание и адвокат в Home.**
> - F10 → Home на РП-сервере: «Выборы» (этап и сколько осталось, кандидаты с программой, «Выдвинуться» за взнос,
>   «Голосовать» по второму нажатию, итоги; панель мэра: налог в пределах, объявление городу, начальник полиции),
>   «Тест на лицензию» на его точке (вопросы по одному, варианты, прогресс, результат), заявление во фракцию на её
>   точке и «Заявления» для рангов 4–5 («Принять», «Отклонить»).
> - Задержанному: срок и статьи, «Потребовать адвоката», «Право молчать», залог. Адвокату: вызовы, «Взять дело»,
>   «Освободить под залог», «Снизить срок». Полицейскому на службе: «Дела» подозреваемых (звёзды, причина), статьи,
>   «Оформить», «Отпустить».
> - Каждый пункт появится, когда его даст сервер и передаст онлайн-мод.

> **0.48.26: недвижимость, гараж, карта РП и «Как играть» в Home.**
> - F10 → Home на РП-сервере: «Недвижимость» (что продаётся, с ценой, районом и кнопкой «Показать на карте»; что
>   ваше, на сколько оплачен налог или какой долг, оплатить, продать), «Гараж» (ваши машины: вызвать, забрать со
>   штрафстоянки, убрать в гараж, найти на карте), «Карта РП» (места по видам, ближние первыми, каждое ставит метку),
>   «Как играть на РП» (клавиши и с чего начать).
> - В «Работе» видно, что делать дальше: ехать к метке, зажать E в круге, вернуться за новым заказом.
> - Каждый пункт появится, когда его даст сервер и передаст онлайн-мод («Как играть на РП» есть на РП всегда).

> **0.48.25: лицензии и аренда только в $.**
> - F10 → Home → «Документы» и «Жильё»: рядом с ценой в $ у лицензий и дней аренды стоял значок токенов (◆), будто их
>   продают и за Mur-токены. Платят за них игровыми $, значок убран.

> **0.48.24: такси, фракции, жильё и телефон в Home.**
> - F10 → Home на РП-сервере: «Такси» (вызвать и видеть, где водитель и сколько на счётчике, или возить самому: выйти
>   на линию, принять вызов, завершить поездку; есть и в «Работе»), «Фракция» (ранг, служба, кто в игре; ранги 4–5
>   принимают, повышают, понижают и исключают), «Жильё» (снять мотель или отель на 1–14 дней, продлить, съехать),
>   «Телефон» (ваш номер, вызов полиции, EMS и такси, контакты, полученные SMS и ответ на них, вызовы вашей службе).
>   Текст набирается в строке над списком.
> - Каждый пункт появится, когда его даст сервер и передаст онлайн-мод.

> **0.48.23: работа и документы РП в Home.**
> - F10 → Home на РП-сервере: «Работа» (начать или закончить смену, куда ехать, сколько платят, сколько заработано за
>   смену и сколько ещё можно в этот час); в «Документах» — лицензии (права, пилот, оружие) за $ и оплата штрафов, с
>   повторным нажатием; «Показать паспорт» тому, кто рядом; показанный вам паспорт появляется на экране.
> - Каждый пункт появится, когда его даст сервер (работы и документы server-core) и передаст онлайн-мод.

> **0.48.22: онлайн начинается без своих денег, сохранённые облики в Home.**
> - Старт онлайна и РП (общая база, версия 2): $1 наличных и $1 в тайнике, банка нет, вместо $19 550 и $2 480 из
>   сюжета (меньше $1 игра не оставляет; сверху ставятся деньги сервера). Каждый профиль онлайна и РП берёт новую базу
>   при следующем запуске; настройки игры игрока остаются.
> - Онлайн и РП играют из своих папок данных (лаунчер 0.8.20): новый профиль там берёт язык, звук и управление игрока
>   из папки одиночной игры.
> - F10 → Home → «Персонаж» → «Мои облики»: облики, которые аккаунт сохранил, надеваются снова бесплатно. Пункт
>   появится, когда сервер начнёт вести такой список.

> **0.48.21: многопоточная запись команд без генерации кадров, вся программа оптимизируется целиком.**
> - Из VODKA (skuza-oss/vodka, GPL-3.0): списки команд игры записывают наши потоки рядом с потоками игры (у VODKA
>   +6,8 % в городе). По умолчанию включено, пока генерация кадров выключена; запуск с MVFG или DLSS FG обходится без
>   неё (с MVFG 2x она вдвое роняла кадры игры на RTX 4060), а если генерацию включить во время игры, запись снова
>   берут потоки игры. После вылета или потери видеокарты с ней следующий запуск обходится без неё. F10 → «Кадры» →
>   «Многопоточная запись команд» (Авто / Вкл. / Выкл.; `LARP_DEFER_LISTS`), смена не пересобирает удержанные
>   шейдеры. В журнале — включена ли и почему; строка `last run` говорит о вылете.
> - Сборка: вся программа оптимизируется целиком, одним блоком (`lto = "fat"`, `codegen-units = 1`), как у VODKA, без
>   кода только для AVX2.

> **0.48.20: смена персонажа в машине больше не включает радио.**
> - Q за рулём (крестовина влево) меняла Джейсона и Люсию, но персонаж, в которого переключились (пассажир), всё ещё
>   считался водителем, и Q с места пассажира оставалась крестовиной влево, то есть радио. Теперь водителем остаётся
>   только тот персонаж, который вёл машину; клавиши гудка, радио и фар до отпускания значат то, с чего началось
>   нажатие, а клавиша, зажатая во время смены места, ничего не нажимает, пока её не отпустят (ни радио, ни RB с Q).

> **0.48.19: меньше вылетов видеокарты и глитчей (исправления larp), совет при зависании, вертикальная синхронизация.**
> - Из larp (всё включено по умолчанию, каждое можно выключить): списки генерации кадров (MVFG, DLSS FG) больше не дают
>   освободить текстуры, которые они ещё читают (#6189, `LARP_FG_FLIGHT=0`); незаданные привязки читают нули, буферы
>   вершин и индексов обрезаются по копии (#6324, #6367, `LARP_BIND_GUARDS=0`); недопустимые копирования в себя, пустые
>   очистки глубины, косвенные вызовы и чтения запросов за границей буфера пропускаются (#6533, `LARP_LIST_GUARDS=0`); на
>   RTX 50 рендер-таргеты размещаются в своей куче — против роста памяти и вылетов в первые минуты (#4573/#3285;
>   `LARP_COMMITTED_RT_PLACED_TEST=0` выключает, `=1` включает на других картах).
> - После вылета, где видеокарта зависла (`0x887A0006`), следующий запуск записывает данные о потере видеокарты, и
>   следующий такой вылет покажет, где это случилось. На RTX 50 с драйвером NVIDIA старше 621 игра после этого советует
>   обновить драйвер (чистая установка), а не поднять таймаут Windows: в отчётах шесть из семи таких зависаний были на
>   драйверах 616 и 617. Если таймаут уже 10 с, игра о нём не спрашивает.
> - F10 → «Вывод» → «Вертикальная синхронизация» (по умолчанию выкл.): без разрывов картинки на мониторе без G-SYNC и
>   FreeSync.
> - Новые переключатели, вертикальная синхронизация и запись данных о потере видеокарты больше не заставляют следующий
>   запуск заново собирать удержанные шейдеры.
> - Строка `last run` в начале журнала: как закончился прошлый запуск; её видно в отчёте о вылете.

> **0.48.18: безопаснее запуск после вылета.**
> - Если игра упала во время сборки шейдеров, следующий запуск собирает их в 2 потока.
> - После вылета из-за короткого таймаута видеокарты (`TdrDelay` в Windows, по умолчанию 2 с) игра предложит поднять
>   его до 10 с (с правами администратора; действует со следующего запуска Windows). После «Не сейчас» не спрашивает
>   до следующего такого вылета.

> **0.48.17: без чит-меню на серверах LinkoArts, окна РП-сервера, смена персонажа.**
> - На сервере с замком `menu` вкладка Linkomods в F10 (настройки модов из игры) показывает «отключено на сервере»;
>   графика, управление, FPS и камера остаются. Если сервер не пустил из-за посторонних файлов, игра крупно называет их
>   и говорит, что делать.
> - РП-сервер: создание персонажа (имя, фамилия, дата рождения, пол, затем внешность) ещё до лобби, паспорт; РП-чат
>   (/me, /do, /s, /w, /b, /try); Home → «Деньги» (наличные и банк, журнал, передать наличные, перевод по номеру счёта,
>   положить на счёт и снять, всё с подтверждением) и «Документы»; «Без сознания» с таймером, медиком и больницей;
>   помощь лежащему; полоса админ-тюрьмы. Сохранения РП начинаются с общей базы.
> - Home → «Персонаж»: смена Джейсона и Люсии.
> - Ответ окна кэша шейдеров и итог nv-profile пишутся в журнал.

> **0.48.16: игра сама предлагает поднять маленький кэш шейдеров NVIDIA.** В отчётах игроков кэш 512 МБ дал 21 вылет
> «видеокарта отвалилась» на 10 сессий (2048 МБ — 10 на 173), и почти у всех таких игроков старый лаунчер, который не
> спрашивает. Теперь на NVIDIA, если кэш меньше 2048 МБ (1024 МБ для карт меньше 12 ГБ), окно в игре предлагает поднять
> его с правами администратора; действует со следующего запуска. После двух «Не сейчас» больше не спрашивает.

> **0.48.15: вылет `+0x4aad563` при поиске машин рядом.** Игра читала модель машины, которую не знает (недоделанный
> самолёт стороннего тренера), и вылетала; теперь, только в этом месте и только на известном коде 1.0.2.1, такая
> машина пропускается штатным выходом функции. `LARP_ENTITY_FAULT=1` возвращает прежний вылет.

> **0.48.14: вылет `+0x3de5030` / `+0x3de5cea` в некоторых сценах сюжета.** Интерпретатор скриптов игры читал
> пустой указатель в вызове, который сделала сама игра (тюремные сцены, загрузка ролика), и одни и те же игроки
> вылетали на одной и той же сцене. Теперь, только в этом вызове и только на известном коде 1.0.2.1, этот один вызов
> скрипта завершается штатным выходом интерпретатора, и игра идёт дальше; в журнале видно, сколько раз. Ролик или
> шаг миссии при этом может пропуститься. `LARP_SCRIPT_FAULT=1` возвращает прежний вылет.

> **0.48.13: общий старт онлайна почищен.** В сохранении, с которого все начинают онлайн, только два блока самой
> игры, версии с 1; данных модов и личных данных нет. У кого он уже есть, остаётся прежний.

> **0.48.12: онлайн LinkoArts, этап 2.** Отдельное окно приветствия, когда вы уже в мире (не на загрузке), с «Далее»
> и «Изменить внешность?». Новое меню **Home**: транспорт (машины 5 Mur-токенов, вертолёты и самолёты 10), телепорт
> (места 5, метка карты 15, точка появления бесплатно), баланс с покупкой игровых $ за токены, игроки, правила,
> жалоба и админ-панель для админов. Уведомления справа сверху, баланс в углу, чат лобби на **T**. На сервере с
> аккаунтами игра пишет свои сохранения (`LARP_SAVES_PROFILE=online`), и у всех один общий старт
> (`runner\online-base`); одиночные сохранения онлайн не читает и не меняет. Вместе с LinkoArts Launcher 0.8.1 и
> Kerosene Multi linkoarts.9.

> **0.48.11: онлайн LinkoArts (тест).** Сервер LinkoArts теперь полноценный онлайн на 50 человек: при входе
> приветствие с текстом и правилами сервера, вход по нику и паролю, персонаж сохраняется, меню игрока на **Home**
> (персонаж с предпросмотром, магазин, игроки онлайн, правила, пожаловаться, настройки, выйти с сервера). Пока вы на
> таком сервере, слева внизу видно «Home — меню». Нужны лаунчер LinkoArts 0.8.0 и Kerosene Multi linkoarts.8. Можно
> ездить пассажиром в машине другого игрока (F у его машины). Другие серверы и одиночная игра не изменились.

> **0.48.10: Series X снова можно выбрать в F10.** Лаунчер LinkoArts запускает билд с `--console series-s`, а консоль
> из командной строки делала строку «Консоль» в F10 серой, и переключиться на Series X было нельзя. Теперь строка
> переключается всегда; выбор сохраняется, и лаунчер (0.7.10 и новее) запускает с ним следующую игру. Лаунчер 0.7.15
> не передаёт `--console`, если в F10 уже есть выбор.

> **0.48.9: больше нет остановки `+0x2279daa` во время подгрузки места.** Этот вылет — собственная проверка игры:
> пока она подгружает место вокруг игрока, она решает, что подгрузка зависла, и останавливается. 0.48.8 разрешила пулу
> расти, но карта на 6 ГБ всё равно останавливалась. Теперь эта одна проверка пропускается, и игра продолжает ждать,
> пока место загрузится; в журнале видно, сколько раз. `LARP_STREAM_BREAK=1` возвращает прежнюю остановку.

> **0.48.8: вылет `+0x2279daa` на картах 6-8 ГБ.** Пока игра останавливается, чтобы подгрузить место вокруг игрока,
> пул подгрузки держался в пределах свободной памяти видеокарты; когда она была занята целиком, ничего не могло
> подгрузиться, и игра падала (`0x80000003 +0x2279daa`) — так было во всех 14 таких вылетах в журналах игроков на 0.48.x.
> Теперь в этой паузе пул всегда может вырасти до сниженного бюджета и на 256 МБ сверх занятого, при полной видеокарте —
> в память ПК: место грузится чуть медленнее, но без вылета. `LARP_PAUSE_SPILL=0` возвращает старое правило.

> **0.48.7: больше никаких 30 кадров по умолчанию.** У самой игры ограничение 30 кадров. По журналам игроков в 30 из
> 64 сессий, где ограничение не было выбрано (37 игроков), игра стояла ровно на 30 кадрах, в том числе на видеокартах,
> которые могут намного больше; при ограничении 60 — ни в одной из 107. Теперь невыбранное ограничение равно 60 (F10
> показывает «default (60)»); выбранное в F10 или `LARP_FRAME_RATE` по-прежнему главнее. Замер на RTX 4060 без
> выбранного ограничения: 30,0 → 34,0 кадра.

> **0.48.6: три исправления larp против сброса видеокарты.** Память видеокарты освобождается только после снятия
> охраняющих её блокировок (#6276), ожидание при выводе кадра касается только своей очереди, а не тех, чья работа ещё не
> готова (#6286), копии участков текстур ждут, пока их память не отпущена (#6285). Сброс видеокарты (`0x887A0005`/`6`)
> был самым частым вылетом 0.48.3, чаще всего во время сборки шейдеров на старте. Замер на RTX 4060: кадров столько же,
> сколько в 0.48.4.

> **0.48.5: вылет в одной части карты.** В профиле Series S у игры маленький пул графических записей; в плотной части
> карты он может кончиться, и игра писала новую запись по адресу 0 и закрывалась (`0xc0000005 +0x4f3fc13`, larp#6419:
> у одного игрока с RTX 4080 десять раз, через 2-17 минут, всегда на одних и тех же улицах). Теперь такая запись ждёт,
> пока освободится место, и игра продолжается (в журнале видно, сколько раз).

> **0.48.4: генерация кадров подстраивается под игру.** В 0.48.3 генерация ограничивалась так, будто игра даёт 30
> настоящих кадров, а у большинства 15-25: на мониторах 59-75 Гц она без пользы снижалась с 3x до 2x (настоящих кадров
> столько же, 16-21, а показанных на треть меньше) — это и выглядело как «после обновления упал FPS». Теперь генерация
> начинает с расчёта на 20 настоящих кадров (60-75 Гц: 3x) и раз в 3 секунды подстраивается: на ступень ниже, только
> если игра упёрлась в частоту монитора, и обратно (не выше выбранного), когда есть запас. Каждый шаг пишется в журнал;
> `LARP_FG_ANY_RATE=1` по-прежнему снимает ограничение.

> **0.48.3: мышь и клавиатура.** С выбранным управлением «мышь и клавиатура» игра захватывает мышь, как только её окно
> становится активным (запуск, Alt+Tab, щелчок по заголовку), а не только после щелчка внутри окна; не над F10, картой
> и при переназначении клавиши. Окно игры при первом показе один раз выходит на передний план, чтобы клавиатура и мышь
> шли в игру, а не в лаунчер. Руль, педали, джойстик или геймпад с дрейфом стика больше не отключают клавиатуру и мышь:
> устройство считается занятым, только пока оно двигается, а не пока просто стоит не в нуле. Кэш шейдеров тот же, что у 0.48.2.

> **0.48.2: видеокарты AMD Radeon.** На AMD под Windows теперь по умолчанию включены два исправления larp от сброса
> видеокарты (`LARP_NO_LIVE_QUADS`, `LARP_HEAP_FIRST_LANE`): у всех игроков с RX 6000 видеокарта сбрасывалась в первые
> минуты в мире (`0x887A0006`, page fault за концом view heap). На NVIDIA и Intel ничего не меняется, кэш шейдеров тот же;
> на AMD шейдеры соберутся заново. `LARP_NO_LIVE_QUADS=0` / `LARP_HEAP_FIRST_LANE=0` выключают их.

> **0.48.1: автоматический «безопасный режим» larp выключен.** В 0.48 после вылета или кнопки «Стоп» в лаунчере
> следующий запуск шёл в безопасном режиме: без модов и онлайна, без генерации кадров, в окне и со своим кэшем шейдеров
> (сборка заново). Теперь он включается только по просьбе (`--safe`, `LARP_SAFE_MODE=1`; `LARP_SAFE_AUTO=1` возвращает
> автоматический). Кэш шейдеров тот же, что у 0.48. Всё остальное — как в 0.48, ниже.

> **0.48: основа — larp main 8a86de912 от 12.12.2026 (419 правок) и исправления по журналам игроков 0.47.** larp: вывод
> кадров генерации больше не завершает ожидание раньше времени (на одной RTX 5060 Ti драйвер падал там трижды на 0.47),
> безопасный режим после вылетов при запуске, перевод шейдеров примерно на 7 % быстрее, правки трассировки лучей, памяти
> текстур и подгрузки. Прирост кадров 0.47 сохраняется (по журналам игроков +12–30 % там, где упор в видеокарту). Кэш
> шейдеров собирается заново при первом запуске; с лаунчером **0.7.10** сторож игры выключен, пока билд впервые не дошёл
> до мира, — вылета `watchdog_start` на долгой сборке больше нет. Проверено только на NVIDIA.

> **0.47: примерно на 10 % больше кадров — из VODKA и свежего larp.** Замер на RTX 4060 + Ryzen 5 7500F, одно сохранение,
> без генерации кадров, одинаковые сцены: 0.46 — 35,3 кадра/с, 0.47 — около 38,9. Из VODKA (github.com/skuza-oss/vodka,
> GPL-3.0): 16-битные числа в шейдерах — одной операцией видеокарты вместо 43 (`LARP_F16_NATIVE=1` — точная короткая
> форма, `=0` — прежняя), быстрая математика вне позиции, глубины и проверок NaN (`LARP_FAST_MATH=0` выключает),
> DLSS пресет K по умолчанию (`LARP_DLSS_PRESET=M` — прежний M); отложенные списки команд есть, но выключены
> (`LARP_DEFER_LISTS=1`: здесь кадров не прибавили, а с MVFG 2x вдвое роняли кадры игры). Основа — larp main c2f2cc121 (вечер 11.12, 99 правок). Кэш шейдеров собирается заново: первый запуск
> ждёт около 25 минут. Любую из этих строк можно вписать в параметры запуска лаунчера. Проверено только на NVIDIA
> (в том числе с генерацией кадров DLSS и MVFG 2x). **Генерация кадров: выбирайте DLSS-FG.** С этим билдом и пресетом
> MVFG 2x работает хуже; DLSS-FG (в F10 — генератор кадров DLSS) — лучший выбор на RTX 40/50. Всё остальное — как в 0.46, ниже.

> **0.46: настройки, которые игра применяет «сбросом кадра», меняются со следующего запуска.** Тени от солнца,
> синхронизация, отражения и подобное, изменённые в F10 прямо в игре, дважды останавливали её по журналам игроков
> 11.12 (20 с без кадра и сторож игры; вылет меньше чем через секунду). Теперь они вступают в силу со следующего
> запуска; `LARP_LIVE_FRAME_RESET=1` возвращает смену на ходу. С лаунчером **0.7.7** своя раскладка клавиш из
> прошлых билдов при первом запуске 0.46 вернётся к Classic PC (ваш файл сохранится как `controls.<билд>.bak.ini`):
> такие раскладки путали действия («удар прыгает»). Свои клавиши можно заново настроить в F10 → «Управление».
> **В настоящей игре ещё не проверено.** Всё остальное — как в 0.45, ниже.

> **0.45: основа — larp main 792dc65 от 11.12.2026 (322 правки после 0.44) и исправления по журналам игроков.**
> larp: автоматический лимит подгрузки не ниже 2400 МБ (меньший на картах 6–8 ГБ вёл к вылету `+0x2279daa`),
> подгрузка подстраивается каждый кадр на картах 6 ГБ, кучи текстур по 32 МБ на картах до 10 ГБ, ожидание видеокарты
> не дольше 60 с, «Вождение с клавиатуры» в F10 без перезапуска, нажатия не теряются при подтормаживании, правый стик
> на клавишах, рекомендуемые настройки под ПК при первом запуске, много правок шейдеров и видеокарты. Наши правки
> совмещены с новым: заём подгрузки в паузе, рост лимита из 0.43, пустые кучи текстур, водитель из 0.44, полёт мышью,
> Linkomods и лобби в F10. **Процессор без AVX2, FMA, BMI или LZCNT** (Intel до Haswell) теперь останавливается
> сразу с причиной, а не виснет без окна (два ПК 11.12 висели 6 и 16 минут); `LARP_ALLOW_OLD_CPU=1` запускает всё
> равно. Около 40% шейдеров переводятся заново: **первый запуск после обновления собирает их 15–25 минут в главном
> меню**, счётчик сверху; игру не закрывайте. Лаунчер — **0.7.6**. **В настоящей игре ещё не проверено.**

> **0.44: газ и тормоз остаются на W/S.** С включённым в F10 «Вождением с клавиатуры» билд каждый кадр заново читал,
> кто сидит за рулём, и один неверный кадр возвращал газ и тормоз на кнопки мыши (игроки: «газ то на W, то на
> мышке»). Теперь в той же машине игрок остаётся водителем, пока из неё не выйдет, а смена места пишется в журнал.
> После вылета собственный обработчик игры пытается отправить файл вылета на внешний сервис; подключение отклоняется
> (доступен только этот ПК), и теперь это видно в журнале. Ставьте лаунчер **0.7.5**: он узнаёт вылет `+0x2279daa`
> (не хватило памяти под подгрузку) и отправляет журналы игр и отчёты о вылетах по одному согласию. **В настоящей
> игре ещё не проверено.** Всё остальное — как в 0.43, ниже.

> **0.43: меньше зависаний на картах до 10 ГБ.** Автоматический лимит подгрузки (треть видеопамяти) теперь растёт,
> когда пул полон, а на видеокарте есть место: на нужное и ещё 64 МБ, шаг за шагом, оставляя 512 МБ видеопамяти
> свободными, не выше собственного лимита игры; когда места мало — возвращается обратно. Лимит из F10 не меняется.
> По журналу игрока (ноутбук RTX 4060 8 ГБ): пул стоял на 2396 из 2396 МБ, 52 млн отказов в минуту при 2 ГБ свободной
> видеопамяти, пока игра не встала в ожидании, которое заём из 0.40 не покрывает. **В настоящей игре ещё не
> проверено.** Всё остальное — как в 0.42, ниже.

> **0.42: основа — larp main a844865 от 10.12.2026 (38 правок после 0.41), меньше вылетов.** larp исправил запись
> и чтение уже освобождённой памяти и гонки потоков, которые могут ронять игру с `0xc0000005` (#5488, #5461, #5490,
> #5470, #5466), порядок барьеров трассировки лучей и очередей видеокарты (#5464, #5484, #5507, против зависаний
> NVIDIA), квадраты на небе и облаках при повороте камеры (#5522). LinkoArts добавляет PR larp #5124 и #4620 (ещё
> не в их main): когда на миг не хватает памяти, запись команд и рост куч повторяются, а не роняют игру;
> #4097 — запас 128 МБ сверх сниженного бюджета для мелких кусков подгрузки (карты до 10 ГБ; у автора на 8 ГБ медиана
> 21,4 → 25,0 кадра/с), совмещённый с исправлением из 0.40; и #4256 — пустые кучи текстур остаются, пока на видеокарте
> есть место, и позднее чтение освобождённой текстуры больше не «теряет» видеокарту.
> **Переводчик шейдеров не менялся: кэш шейдеров с 0.41 подходит;** конвейеры один раз собираются заново.
> **LinkoArts Online** с Kerosene Multi 1.1.1-linkoarts.1: лобби — в F10 → Linkomods → «Пати» (создать закрытое или
> публичное лобби, список публичных лобби, выйти), ники игроков видны над головой, полоску MULTI можно скрыть насовсем.
> **В настоящей игре ещё не проверено** (ни это, ни изменения памяти выше).

> **0.41 исправляет квадратные тени на видеокартах NVIDIA, прежде всего RTX 50:** тёмные квадраты 16×16 на
> освещённой земле и траве при включённых мягких тенях (жалобы с RTX 5080 на ультра). Мип-уровни солнечной тени
> строились на NVIDIA со сдвигом на один тексель; взято исправление larp из их PR #4426 (ещё не принято в их main).
> **Переводчик шейдеров изменился: при первом запуске 0.41 шейдеры переводятся заново.** Остальное — как в 0.40, ниже.

> **0.40: исправлен вылет на +0x2279daa, основа — larp main от 10.12.2026** (64 правки после 0.39).

### Что нового в 0.40

- **Исправлен вылет `0x80000003` на `+0x2279daa`** (игра сама останавливалась через 15–40 минут, чаще на картах до
  10 ГБ; larp #1523, #3453, #5372). Пул подгрузки текстур заполнялся, игра вставала на паузу подгрузки и не могла её
  закончить. Взято исправление larp из их PR #2203 (ещё не принято в их main): пока игра ждёт подгрузку, пулу дают
  место сверх бюджета, но не больше, чем свободно на видеокарте.
- **Подсказки кнопок переключаются на ходу** (larp): клавиатура, Xbox или PlayStation — по последнему устройству, и
  уже показанные на экране тоже. Настройка LinkoArts «На ходу» теперь делает то же самое.
- **larp:** сохранения надёжнее (оборванная запись больше не затирает последнее целое сохранение), кэш конвейеров
  пишется надёжнее, DirectStorage не забивает диск, F7 остаётся видом от первого лица, при известном вылете журнал
  называет причину; мелкие исправления звука, меню и журнала.
- **Шейдеры заново не переводятся:** кэш шейдеров с 0.39 подходит, первый запуск не дольше обычного.
- **Ещё не проверено:** всё это в настоящей игре, скорость. Исправление вылета — PR larp, их авторы его ещё не проверили.

> **0.39.1 исправляет две вещи в 0.39.** Вертолёт и самолёт: в кресле пилота мышь теперь наклоняет нос (вперёд /
> назад) и даёт крен, как в классической PC-версии (F10 → «Управление» → «Полёт мышью», по умолчанию вкл); на
> раскладке Classic PC W/S — газ, A/D — поворот, I/K или Numpad 8/5 — вперёд/назад, J/L или Numpad 4/6 — крен.
> И выравнивание камеры за машиной снова переключается в F10 («Управление» →
> «Автоцентр камеры в авто»: вкл / авто / выкл). Переменная `LARP_VEHICLE_AUTO_CENTER`, которую ставят LinkoArts
> Launcher и Играть.cmd, блокировала строку («Задано через LARP_VEHICLE_AUTO_CENTER»); теперь это только значение по
> умолчанию, выбор в F10 записывается в controls.ini и сохраняется, а строка показывает режим, который действует
> сейчас (F8 его тоже меняет). Остальное — как в 0.39, ниже.

> **0.39 — основа обновлена до larp main после v1.3.1-rc** (около 30 правок после 0.38; v1.3.0 теперь целиком в
> main), правки LinkoArts сверху. Тестовая сборка: **до выпуска автор попробовал её с LinkoArts Launcher 0.6.5 и
> MurCHAT (настройка онлайна, «Пати» в F10, приглашения); скорость не измерена.** Если у вас
> стало хуже, во вкладке «Изменения» LinkoArts Launcher можно вернуться на 0.38.

### Что нового в 0.39

- **Ожидание внутри игры больше не крутит процессор вхолостую:** ограда на +0x4FB0AD0 ждётся через WaitOnAddress (larp #4477).
- **DirectStorage:** срочные чтения сохраняют приоритет (#4014); после неудачного открытия хранилище больше не пишет (#3292);
  частые ошибки источника объясняются в журнале (#4668).
- **Кэш шейдеров NVIDIA** читается из профиля, который действует для пути программы (#4313).
- **Исправления перевода шейдеров:** интерполяция половинной точности (#4584), большие коды VALU отклоняются вместо вылета (#4293).
- **Манифест предзагрузки конвейеров** не теряется при диагностических переключателях и узнаёт модули по содержимому (#3772, #3062).
- **При первом запуске шейдеры снова переводятся заново:** переводчик опять изменился.
- **F10 в стиле LinkoArts Launcher и с мышью:** «новый вид» теперь по умолчанию, в тёмных цветах лаунчера с его
  фиолетовым акцентом, шрифт Segoe UI, без капса. Мышью: вкладки, строки, стрелки значения, вариант в списке справа и
  кнопки внизу; колесо листает строки, правая кнопка — назад. Геймпад как раньше (LB/RB, A/B/X/Y). Классическая
  панель — в строке «Стиль меню».
- **Выравнивание камеры и настройки мыши в «новом виде» тоже меняются сразу** (там было «при следующем запуске»).
- **Linkomods — новая вкладка F10** (в обоих видах): моды, включённые в LinkoArts Launcher (0.6.5 и новее),
  по его порядку, с их клавишами и настройками, которые можно менять в игре; если включён только мультиплеер — там
  только его настройки. Изменение сразу пишется в файл мода; Kerosene Multi берёт «Онлайн» и частоту позиций прямо
  в игре, остальное — со следующего запуска (вкладка это показывает).
- **«Присоединиться к другу…» в F10** («Пати»): кто сейчас играет с открытым лобби — друзья из MurCHAT и люди
  с общих серверов MurCHAT; Enter — попроситься, лаунчер друга пускает, и игра сама переходит в его лобби.
- **«Присоединиться по коду…» в F10** («Пати»): код закрытого лобби набирается прямо в меню (буквы и цифры, Enter),
  игра переходит в это лобби за секунду.
- **«Позвать через MurCHAT…» в F10** («Пати»): поверх игры открывается MurCHAT с выбором друзей; у каждого
  кнопка «Присоединиться», его лаунчер спрашивает «присоединиться?», ставит недостающее и запускает игру в ваше лобби.
- **Клавиши в новом F10:** «Управление» → «Клавиши»: раскладка (Classic PC, Modern PC, Custom), клавиша каждого
  действия по-русски (Enter или клик, затем новая клавиша или кнопка мыши) и сброс всех клавиш. Хранятся в controls.ini,
  который LinkoArts Launcher держит вне папки билда: обновление их не сбрасывает.
- **Пати в F10** (Linkomods, первый раздел): включить мультиплеер, если он не скачан или выключен (лаунчер скачает,
  перезапуск — там же), лобби (код, связь, игроки), каждый игрок лобби и его состояние (в игре, подключается, нет
  связи, вышел; с Kerosene Multi от LinkoArts), «Позвать всех друзей в сети» и каждый друг из MurCHAT с его
  приглашением или, когда он уже в лобби, его состоянием там.
- **Позвать друзей из MurCHAT прямо из игры:** если LinkoArts Launcher связан с MurCHAT для ПК, в F10 → Linkomods
  список друзей (сначала те, кто в сети) и что стало с приглашением; Enter или клик зовёт друга, у него в MurCHAT
  появляется кнопка «Присоединиться», и его игра подключается к вашему лобби. Там же код лобби.
- **Выравнивание камеры за машиной включается и выключается прямо в игре:** F10 → Controls → «Выравнивание
  камеры» (вкл / авто 1.5 с / выкл) или F8. Раньше без мыши в режиме захвата (и всегда на геймпаде) это требовало
  перезапуска; теперь перехват ставится сразу, строка по-русски.
- **Ещё не проверено:** скорость; вход к человеку с общего сервера MurCHAT (проверяли только с друзьями).

### Раньше, в 0.38

> **0.38 — основа обновлена до larp main после v1.3.0** (10 правок после 0.37), правки LinkoArts сверху.
> Тестовая сборка: **до выпуска у нас не запускалась, скорость не измерена.** Если у вас стало хуже, во вкладке
> «Изменения» LinkoArts Launcher можно вернуться на 0.37.

### Что нового в 0.38

- **Первый запуск компилирует меньше лишнего:** потоки сборки конвейеров больше не компилируют один и тот же новый
  шейдер одновременно (larp #4434; замер larp на NVIDIA с пустым кэшем драйвера: на 14 % меньше работы процессора
  за всю загрузку мира).
- **Генерация кадров DLSS отключается, а не пробуется снова, если драйвер NVIDIA её не даёт** (larp #4418), и две
  правки генерации кадров из v1.3.0 теперь и в main (larp #4420).
- **Предупреждение в журнале, если заданный при запуске бюджет подгрузки слишком мал** и мир не успевает
  подгружаться (larp #4320).
- **Отражения с трассировкой:** отрицательное начало луча теперь обрезается до использования (larp #3586).
- **Проверяются форматы буферов**, которые видеокарта не умеет, до создания вида (larp #4179).
- **Два прохода оптимизации шейдеров** (larp #3758, #3883).
- **F5 можно отдать модам:** с `LARP_F5_ON_FOOT=0` (LinkoArts Launcher ставит его, пока включён Kerosene, редактор
  Modmee или Protagonist Swap) F5 открывает только меню мода и больше не выключает заодно езду и полёт с клавиатуры.
- **При первом запуске шейдеры один раз переводятся заново:** переводчик шейдеров изменился, кэш от 0.37 не подходит.
  Первый запуск снова долгий, как после каждого такого обновления, следующие быстрые. Собственный кэш драйвера
  сохраняет что может.
- **Ещё не проверено:** всё это в настоящей игре на нашем ПК, скорость.

### Раньше, в 0.37

> **0.37 — основа обновлена до larp v1.3.0 и larp main после него** (27 правок после 0.36), правки LinkoArts сверху.
> Тестовая сборка: **до выпуска у нас не запускалась, скорость не измерена.** Если у вас стало хуже, во вкладке
> «Изменения» LinkoArts Launcher можно вернуться на 0.36.

### Что нового в 0.37

- **Исправлены чёрные и мерцающие объекты на NVIDIA** (устаревшие данные в конвейерах mesh-шейдеров, larp #2811).
- **Генерация кадров DLSS снова получает камеру игры:** бампер и колёса машины в сгенерированных кадрах больше не
  мерцают (larp #3838).
- **Мозаичные тени на картах с 32 дорожками переводятся точно** (NVIDIA).
- **Газ самолёта на W и S** на раскладке Classic PC.
- **При вылете в журнале больше сведений:** байты команды, на которой упало, и память по регистрам; журнал начинается
  со сборки, системы и видеокарты.
- **При первом запуске шейдеры один раз переводятся заново:** larp сузил ключ кэша шейдеров, старые записи не
  подходят. Первые минуты возможны подтормаживания; кэш драйвера сохраняется.
- **Ещё не проверено:** всё это в настоящей игре на нашем ПК, скорость.

### Раньше, в 0.36

> **0.36 — основа обновлена до larp main после v1.2.6-rc.2** (4 правки после 0.35), правки LinkoArts сверху.
> Тестовая сборка: **до выпуска у нас не запускалась, скорость не измерена.** Если у вас стало хуже, во вкладке
> «Изменения» LinkoArts Launcher можно вернуться на 0.35.

### Что нового в 0.36

- **Архивы игры читаются примерно в 4 раза быстрее:** у каждого потока чтения свой дескриптор файла, и они больше не
  ждут друг друга (замер larp на NVMe: худшие задержки подгрузки 329 -> 89 мс). На HDD чтение остаётся по одному.
  Это может уменьшить подтормаживания при подгрузке мира; у нас не измерено.
- **Ступенчатые края мозаичных теней на NVIDIA исправлены** (десять шейдеров теней переводятся парами дорожек). Эти
  десять при первом запуске могут перевестись заново.
- **Заготовки конвейеров со статическими сэмплерами от larp 1.2.2–1.2.3** (наши 0.31–0.33) больше не читаются: эти
  конвейеры один раз соберутся заново, а кэш шейдеров драйвера при этом сохраняется.
- **Ещё не проверено:** всё это в настоящей игре на нашем ПК, скорость, сколько соберётся заново.

### Раньше, в 0.35

> **0.35 — основа обновлена до larp main после v1.2.6-rc.1** (15 правок после 0.34), правки LinkoArts сверху.
> Тестовая сборка: **до выпуска у нас не запускалась, скорость не измерена.** Если у вас стало хуже, во вкладке
> «Изменения» LinkoArts Launcher можно вернуться на 0.34.

### Что нового в 0.35

- **Отражения больше не рассыпаются на квадраты 4x4** на воде, лодках и стекле на картах NVIDIA: обратная величина в
  переведённых шейдерах теперь округляется верно. Это меняет перевод шейдеров, поэтому **при первом запуске шейдеры,
  возможно, соберутся ещё раз** (не проверено).
- **Дальность прорисовки держится.** Игра сбрасывала `lod_scale` примерно через 40 секунд после старта, и снижение
  дальности дальше ничего не давало; теперь она остаётся такой, как задано.
- **Предупреждение в журнале, когда генерация кадров делает кадры больше экрана** (вывод 4K на мониторе 1080p или
  1440p отнимает кадры), с разрешением, которое стоит поставить.
- `LARP_DSP_REVERB=0` выключает эхо звука на процессоре (чтобы сравнить заикания звука); кэш конвейеров не падает, когда
  два запуска пишут один файл; моды: `.asi` рядом с ViceHook оставлен ViceHook; защита `LARP_STACKS`.
- **Ещё не проверено:** всё это в настоящей игре на нашем ПК, скорость, пересобираются ли шейдеры.

### Раньше, в 0.34

> **0.34 — основа обновлена до larp main после v1.2.5** (141 правка после 0.33), правки LinkoArts сверху.
> Тестовая сборка: **до выпуска мы её не запускали, скорость не замерена.** Если у вас хуже, на вкладке «Изменения»
> LinkoArts Launcher можно вернуться на 0.33.

### Что нового в 0.34 (из larp v1.2.4 – v1.2.5 и main после неё)

- **Исправления на стороне видеокарты:** ожидания и сигналы очереди держат свой забор; сэмплер, записанный в кучу
  представлений, становится пустым видом; освобождение памяти ждёт копирований; гонка при чтении с видеокарты;
  описание ресурсов; размер буферов индексов для трассировки лучей; проверки перед копированием текстур. Уменьшат ли
  они вылеты 0x887A0005, пока неизвестно.
- **Генерация кадров:** исправлены перепроецирование и сброс истории в Streamline, Streamline проверяет ту видеокарту,
  на которой идёт игра; неизвестный номер `LARP_DLSS_PRESET` заменяется пресетом M.
- **play.log при старте пишет размер кучи шейдеров NVIDIA**, отчёты о кадрах показывают пик видеопамяти.
- **Настройки:** settings.ini не в UTF-8 читается, а не стирается; controls.ini в UTF-16 или другой кодировке
  читается; строки управления в F10 показывают значение, с которым работает игра.
- **Управление:** другие клавиши движения, фары на Xbox X, Raw Input следует за захватом мыши, курки в полёте и IJKL
  больше не задевают газ и камеру.
- **Звук:** если пространственный звук не запустился — рабочее устройство вместо тишины; о сбое декодера XMA
  сообщается.
- **Сохранения:** дубли контейнеров после сбоя при переносе убираются.
- Итальянский язык, защита загрузчика, мелкие ускорения (интервал кадра, диапазоны памяти, DirectStorage).
- Не взято: служебное larp (проверки PR, зеркало Radicle, группировщик PR) и имя LarpCity в заголовке окна.
  `LARP_HOST_FLOAT` larp сам отложил до 1.3.0.
- **Ещё не проверено:** всё это в настоящей игре на нашем ПК, скорость, пересобирается ли один раз часть шейдеров.

### Раньше, в 0.33

> **0.33 — основа обновлена до larp main после v1.2.3** (64 правки после 0.32), правки LinkoArts сверху. Тестовая
> сборка: **до выпуска мы её не запускали, скорость не замерена.** Если у вас хуже, на вкладке «Изменения» LinkoArts
> Launcher можно вернуться на 0.32.

### Что нового в 0.33

- **Быстрее:** перевод шейдеров примерно на 27–34% меньше работы, быстрее подготовка конвейеров (тёплый манифест,
  кэш корневых сигнатур), быстрее вывод кадра, меньше лишних вызовов видеокарты, распределитель памяти mimalloc.
  Кадры в мире не замерены.
- **Исправлено:** залипание управления после закрытия F10 с зажатой клавишей или дрейфом стика; гонки в асинхронных
  вызовах и ожидании видеокарты; ошибка памяти в больших блоках; защита загрузчика; zip-logs не теряет одноимённые
  логи; строка fps в логе — за весь промежуток.
- **Тачпад DualSense и DualShock 4** и сила адаптивных курков DualSense в F10.
- **Раскладка Classic PC по умолчанию** (Shift — бег, пробел — прыжок, Ctrl — присесть, F или E — машина
  и взаимодействие, T — телефон, W и S — газ и тормоз). Прежняя Modern PC выбирается в F10 → «Управление» или
  в LinkoArts Launcher 0.5.0, который к тому же сохраняет раскладку при обновлениях.
- Прогревы конвейеров по желанию: `LARP_QUAD_PREWARM`, `LARP_KEEP_WORLD_LOAD`.
- Не взято: служебное самого larp (проверки CI для PR, группировщик PR, правила проекта).
- **Ещё не проверено:** всё это в настоящей игре на нашем ПК, скорость.

### Раньше, в 0.32

> **0.32: подсказки кнопок по тому, чем вы играете.** Основа та же, что в 0.31 (larp v1.2.3). Тестовая сборка: **до
> выпуска мы её не запускали.** Если у вас хуже, на вкладке «Изменения» LinkoArts Launcher можно вернуться на 0.31.

### Что нового в 0.32

- **Подсказки кнопок «На ходу»** (F10 → «Управление» → «Иконки кнопок» → **«На ходу»** или `LARP_PROMPTS=live`;
  LinkoArts Launcher 0.4.9 включает это переключателем «Подсказки на ходу»): взяли геймпад — игра показывает его
  кнопки, тронули клавиатуру или мышь — клавиши. Символы PlayStation для DualSense и DualShock 4, буквы Xbox для
  других геймпадов. Экран, который уже показан, меняет подсказки при следующем открытии.
- Дрейф стика не считается игрой на геймпаде, а сдвиг мыши на пару точек не считается игрой мышью.
- **Ещё не проверено:** в настоящей игре. GitHub собрал билд и прогнал тесты.

### Раньше, в 0.31

> **0.31 — основа обновлена до larp v1.2.3** (CNF build, Community Enhanced Fork, теперь github.com/larpcity/larp,
> main после v1.2.3), правки LinkoArts сверху те же, что в 0.30. Тестовая сборка: **до выпуска мы её не запускали,
> скорость не замерена.** Если у вас хуже, на вкладке «Изменения» LinkoArts Launcher можно вернуться на 0.30 или 0.22.1.

### Что нового в 0.31 (из larp v1.2.0 – v1.2.3, 158 правок)

- **Исправлены квадратные тени и тёмные пятна после перезапуска на NVIDIA** (larp задаёт порядок статических
  сэмплеров игры). Исправлены и квадраты в отражениях на NVIDIA.
- **Один раз частичная пересборка:** первый запуск после 0.30 один раз заново собирает конвейеры со статическими
  сэмплерами (у авторов larp около 31 минуты на RTX 3070 Ti и около 10 минут на RTX 5090 Laptop; дальше запуски
  такие же быстрые, как раньше). Не закрывайте игру, пока идёт полоса вверху.
- **Перевод шейдеров примерно на 40% быстрее**, меньше многосекундных зависаний, исправлен застой DirectStorage,
  много ускорений на стороне видеокарты, исправления вылетов (асинхронные вызовы, слоты дескрипторов, кэши куч),
  безопаснее декодирование звука.
- **Русский перевод самого larp** (от сообщества larp) для меню F10, панели F9, полосы сборки конвейеров и советчика
  заменил наш; в заголовке F10 по-прежнему LinkoArts.
- Зум карты колесом мыши (`LARP_MAP_MOUSE=wheel`), Alt+Enter запоминается, курсор скрыт в режиме только геймпада,
  подсветка DualShock 4, подсветка и вибрация DualSense в F10, «1% low» в панелях F9 совпадают.
- Всё, что LinkoArts добавил в 0.30, осталось: имя и номер в заголовке окна, переключатели и вкладка «Режим»
  LinkoArts Launcher, перезапуск из F10 через лаунчер, MFG Unlocker для RTX 20/30 из лаунчера.
- **Ещё не проверено:** всё это в настоящей игре на нашем ПК, скорость, AMD и Intel (библиотеки FSR в архиве
  пока нет), Windows 10.

Архив без файлов игры и NVIDIA. Раннер собран GitHub Actions из исходников этого репозитория по тегу.
