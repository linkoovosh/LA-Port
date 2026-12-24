# Credits

**Thank you to [worldsmith by worldsmithh](https://git.gtahub.st/WorldSmith/WorldSmithTrainerVI) and the WorldSmith contributors.** Their camera and distance targeting, tracking of displaced clothing, multilingual search, numeric entry and step controls, regional shape weighting and checks for module dependencies and exports inspired all six changes. Modmee implements these methods with its own editor, actor checks and packaging tools. No WorldSmith artwork or binaries are included. See NOTICE-worldsmith.md for the original notice. Changes dated 18 December 2026.

**Modmee Character Editor** is built on research and data from **Z-ROX**: the outfit pool layout, the item
tables (wardrobe, appearance, heads, body layers), the body-control store chain and the item
definition look-up. Credit: **KLVS and Z-ROX**. Z-ROX is GPL-3.0-or-later; its attribution notice is
kept in `NOTICE-Z-ROX.md` and applies to this mod and to anything made from it.

It runs as a plugin of **VISE** (VI Script Extender, by letilav0, MIT licence) and adds its pages to
the VISE trainer menu.

Modmee reads files of **FurrVI Studio** and of **VicePeds** (FrosttysBots, MIT licence) and saves its own imports as files
for FurrVI Studio. What was learned from them, and the licence text, are in `NOTICE-furrvi-viceped.md`. No code or files of
FurrVI are included.

The files `zrox_tables.hpp` and `zrox_appear.hpp` in `source/src` are generated from
Z-ROX trainer data.

The wardrobe catalog `wardrobe.inc` in `source/src` is generated from the wardrobe catalog of **VISE**
(letilav0, MIT), which comes from **Kerosene** (ACDevkit and the Kerosene contributors, MIT). Their notices
are in `NOTICE-wardrobe.md`.

The names of the game's body controls (the labels of the body sliders) come from **SixNG** by
holdmysocks (`crates/sixng-core/src/bodyshape.rs`, GPL-3.0), the library behind **OpenVI** by
TheoBIET (GPL-3.0).

The skin tone slider rests on **SixNG** too: its reading of the game's skin overlay data
(`crates/sixng-core/src/skinoverlay.rs` and its tool for the game's data files, GPL-3.0) showed how the
game's overlay presets, layers and materials are laid out and how the skin shader uses them.

The dress fix (the game's own outfit changes get the look before they show) works with the game's dress routine
and outfit composer, which the protagonist-swap mod by **Sweet-Victory** (GPL-3.0) mapped first. No code of it
is used.

The controller support reads the trainer page of **Z-ROX** (Zettrox's controller hold, GPL-3.0): its layout and
its menu-open flag. No code of it is used.

The importers for characters and clothes use the bone word lists of **VicePeds** by FrosttysBots (MIT) and its notes on the
boxes and triangle groups of the game's pieces. Its notice is in `NOTICE-vicepeds.md`.

Two ideas that keep Modmee running come from [Villain Wear](https://github.com/Villain-GH/Villain-Wear) by Villain (GPL-3.0-or-later): each part
fails on its own, and a hook goes in front of another mod's hook. No code was copied. Its notice is in `NOTICE-villain-wear.md`.

The combined release is distributed under GPLv3 (see `LICENSE`). Existing GPL-3.0-or-later files retain their terms. See `NOTICE-vicecitystudio.md` for the GPL-3.0-only adaptations by Modmee from Vice City Studio by DVS-code. Public outfit data comes from [GTAFits](https://gtafits.com/) at the user’s request. No endorsement is implied. The full source is in `source/`.

This package contains no game files, no game audio and no game animations.

## Character import

The drawable and texture readers in `tools/characters` follow SixNG (holdmysocks, GPL-3.0) and the format documentation in vicerpf. The texture pool codecs in `tools/characters/pool.py` and `source/src/iris_any.hpp` adapt the Xbox 2D BC layout from RageLib / SparkIV revision 3fed303, including TtpfPool.cs and Rpf9TextureDictionary.cs from rpf9-explorer. It is distributed under GPL-3.0-or-later. See [LICENSE](LICENSE). The name hashing implementation follows MurmurHash3 by Austin Appleby.

## Microsoft Edge WebView2

`modmee_online.exe` links the Microsoft Edge WebView2 loader (Microsoft.Web.WebView2 1.0.4402.50, static x64 loader) for the Sketchfab sign-in window. Its licence:

```
Copyright (C) Microsoft Corporation. All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are
met:

   * Redistributions of source code must retain the above copyright
notice, this list of conditions and the following disclaimer.
   * Redistributions in binary form must reproduce the above
copyright notice, this list of conditions and the following disclaimer
in the documentation and/or other materials provided with the
distribution.
   * The name of Microsoft Corporation, or the names of its contributors 
may not be used to endorse or promote products derived from this
software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
"AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```
