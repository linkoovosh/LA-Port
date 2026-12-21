# What was changed from VILauncher

LinkoArts Launcher is a modified version of VILauncher 1.2.2 (commit `56b6080` of
https://github.com/dazacode/vilauncher), distributed under the same licence, GPL-3.0-or-later.
This file says what was changed, as the licence asks. The changes were made on 29 November 2026.

## One build in place of a library, and builds the player adds

- The project list is no longer read from VIPortLive or PortWatch. It holds one fixed entry:
  LinkoArts build (`linkoovosh/LinkoArts-build`). (The base it grew from was listed beside it
  from 0.1.2 to 0.8.6; 0.8.7 took it out and removes what it had installed once,
  `src-tauri/src/launcher/removed_base.rs`.) Nothing is asked of any server for the list
  (`src-tauri/src/launcher.rs`, `fetch_projects`).
- New module `src-tauri/src/launcher/linko.rs`:
  - **Install and update** download `LinkoArts-build.zip` from the newest release of the build's
    repository (pre-releases included), check its size and SHA-256 against what GitHub's API gives,
    and unpack it. Nothing is cloned with Git or built with Cargo. An update keeps the replaced
    build for one restore.
  - **The unpacker** accepts the ZIP as Windows' own archiver writes it (`\` between path parts),
    leaves out the ZIP's top folder and entries whose names are not ASCII (the package's
    double-click files), and refuses any path that would leave the destination, and symbolic links.
  - **Play** starts the build's runner through its `run` command with the settings the build's own
    `scripts\play.ps1` would set. They are kept as a table (`src-tauri/linkoarts/build-0.10.json`);
    a later build may bring its own as `linkoarts.json`. A test holds the table against what the
    script prints for 264 combinations of its switches (`src-tauri/linkoarts/play-0.10-settings.txt`).
  - **The mode** (DLSS, frame generation, fewer shadows, frame cap, numbers panel, mouse, start
    key, left-out passes) is a new saved setting, a new action (`set_linko_mode`) and a new part of
    the snapshot (`linko`).
- For this build the launcher does not use VILauncher's general machinery where it would change
  what the build was measured with: the known-problem fixers before Play, the watch on another
  fork's F1 menu file, that fork's DLSS switches, the build's own `play` command, launch presets,
  the launcher's graphics settings and memory saver, and the runner's `warm` step.
- The shaders are prepared once per runner with the runner's `shaders` over the four files the
  build's own `shaders.ps1` names, with `VICTORY_HOST_WAVE=32` on NVIDIA cards. A cache the
  build's scripts filled earlier is taken as it is.
- Saves and the shader cache default to the folders the build's own scripts use
  (`%LOCALAPPDATA%\VIctory\data-coolfox`, `...\cache-victory-nvidia-b2`); NVIDIA's files go to
  `...\nvidia-sdk\Streamline\bin\x64`. Uninstalling the build leaves the shader cache.
- No build tools are asked for LinkoArts build (its kind in the snapshot is `release`); a build
  added from a Git link asks for them as in VILauncher.
- The build's F1 menu (the runner's own): the launcher names it a file of its own
  (`VICTORY_MENU_FILE`, `f1-menu.txt` in its notes on the build) and reads it at every start
  (`launcher/linko.rs`: `menu_choices`, `menu_shown`; `launcher/view.rs`: `take_f1_menu`).
- New module `src-tauri/src/github.rs`: the repository's list of releases is asked for once for
  both the build and the launcher, kept for a few minutes in memory and on disk, and used again
  when GitHub refuses (its limit of 60 requests an hour without an account).
- New commands without a window: `--print-launch` (what Play would start, nothing is started),
  `--install-build` and `--update` (the launcher's own update).
- The launcher's own updates come from the build's repository: its code is that repository's
  `launcher` branch, and its releases are the ones tagged `launcher-v<version>`. The updater
  reads the list of releases and takes the newest of those (`updater.rs`, `newest`), where
  VILauncher asks for `releases/latest`.
- `src-tauri/src/platform`: `free_ram_gb` (Windows), for the note before Play when memory is short.

## The window

- The sidebar's search, filters and PC-spec fields are replaced by a list of what a start needs
  (the build, the game files, NVIDIA's files). The list of builds is shown once the player has
  added one; "Import a repo or build" is kept as "Add a build" (since 0.1.1; 0.1.0 had none).
- For LinkoArts build the Graphics tab is replaced by the Mode tab
  (`src/features/library/graphics-tab.tsx`); a build the player added keeps VILauncher's own
  (`generic-graphics-tab.tsx`, `generic-launch-tab.tsx`, unchanged but for their names).
- New Saves tab (`src/features/library/saves-tab.tsx`): export of the current save, import of a
  ZIP, checkpoints, and "Make current" (new action `use_save`), which makes a copy of a listed
  save the one the next Play continues from without starting the game. VILauncher has import and
  export only inside the dialog Play opens; that dialog is kept.
- A new save profile ("Start fresh", a copied save, "Make current") is given the game's own
  settings file of the profile played before (`linko::carry_title_settings`): VILauncher copies
  only the saves, and the game would start such a profile with its default picture settings.
- A save of this build can be moved to `deleted-saves` although it is outside the launcher's
  folder (the saves folder is the one the build's scripts use).
- LinkoArts build's Launch options tab keeps only the player's own switches and arguments.
- Settings: the Mac runner and AI agents sections are left out; the build tools, default
  graphics, FSR DLL, pipelines, default launch options and controller keys are shown only once the
  player has added a build, under "For builds you added".
- The legal notice (`LEGAL.md`, `src/i18n/messages/*/legal.ts`) is rewritten for one build; its
  seventh point is now about NVIDIA's files.
- New messages namespace `linko` (English and Russian).
- The accent colour is violet in place of pink.

## Names, links, pictures

- The name, team, folders, links, updater asset names and report links are LinkoArts Launcher's
  (`src-tauri/src/brand.rs`, `tauri.conf.json`, `Cargo.toml`, `package.json`). The version starts
  again at 0.1.0. Settings are not carried over from VILauncher's or Mandyhub's folders.
- VIPortLive's logo, banner and screenshots are removed; the icon is LinkoArts' own
  (`assets/icon-1024.png`, `src-tauri/icons`; the yellow and black LA ARTS logo since 21 Dec 2026).
- The obfuscated list of the game's names used to clean the tracker's texts is removed with the
  code that read the tracker.

## Languages

- The window speaks English and Russian. The Traditional Chinese, Simplified Chinese, French and
  Spanish catalogues are left out, because the texts changed here have no translation in them.

## Taken from VILauncher after 1.2.2

- In 0.2.0, as cherry-picks of VILauncher's commits: the update card kept through a download
  and a failure (#74), save protection (#85), the HTTP proxy setting (#108), short issue links
  (#109), folders scrubbed from saved logs and reports (#113, #125, without the benchmark's
  parts) and a runner under another program name (#92).
- Not taken: the library over the game's artwork (`public/gta6`), the community benchmark and
  its telemetry, the mods catalogue, the splash picture, the community link, the PS4/PS5 pad
  bridge, and the Polish, Hungarian and Brazilian Portuguese catalogues.
- In 0.3.0, the same way: the Changes tab with going back to the previous build (#86, opened to
  this launcher's own build as well), What's new under an update notice (#103, its tests cut to the
  two languages kept here) and the trust question before a project's first install (#100).
- Not taken from VILauncher 2.1.1: builds added from download links (file hosts), and its memory
  saver's `VICTORY_CARD_WINDOWS_MB=0` for 8 GB cards.

## Left out

- `scripts/vilauncher-agent.mjs` (the AI-agent tool), `scripts/sign-windows.mjs` and the signing
  step, `docs/MACOS.md`, `docs/FALSE-POSITIVES.md`, and the macOS and Linux jobs of the CI
  workflow. The platform code for macOS and Linux is kept, but only Windows is built and released.

VILauncher's code for builds the player adds (installing from Git, building with Cargo, ZIP
import, add-ons, presets, the known-problem fixers) is in the tree, unchanged, and is what such a
build is installed and played with.
