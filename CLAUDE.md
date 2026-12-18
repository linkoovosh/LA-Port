# LinkoArts Launcher: notes for agents

A fork of VILauncher 1.2.2 cut down to one build, LinkoArts build. What was changed from VILauncher: CHANGES.md.

## Checking a build

Run the same checks as CI, locally, before you say a change works:

- `pnpm ci:check` runs typecheck, the translation check, the UI tests, vite build, `cargo fmt --check`, clippy and `cargo test --locked`, stopping at the first failure.
- `node scripts/ci.mjs --only typecheck,vite,test --json` runs a subset and writes `.ci/last-run.json`.
- `pnpm tauri build --no-bundle` makes `src-tauri/target/release/LinkoArts-Launcher.exe`.

## Where it is published

The code is the `launcher` branch of `linkoovosh/LinkoArts-build` (the build's own code is that repository's `main`). A release is a tag `launcher-v<version>` on that branch: the workflow builds the exe and publishes it with that version's section of CHANGELOG.md as its notes. The version is in three places that must agree: `package.json`, `src-tauri/Cargo.toml` (and its entry in `Cargo.lock`) and `src-tauri/tauri.conf.json`. The updater takes the newest `launcher-v` release that has `LinkoArts-Launcher.exe`; the build's releases (`v0.10`) are another series in the same list.

On a failure, each failing step prints its last 40 lines with colour codes removed. Fix the first error, then rerun only the failing step with `--only`.

Only Windows is built and released. The platform code for macOS and Linux (`src-tauri/src/platform/`) is VILauncher's and is kept so the tree still compiles there; it is not tested.

## Two editions

One code, two products (`src-tauri/src/brand.rs`): the RP/MP launcher (the default build, "LinkoArts Launcher": online, co-op, RP, MurCHAT, the newest build) and the single-player launcher (`--features sp`, "LinkoArts Launcher SP": no online, its own folder `LinkoArts-Launcher-SP`, its own saves folder `<data>-sp`, its own releases `launcher-sp-v<version>` with `LinkoArts-Launcher-SP.exe`, and the build named in `sp-channel.txt` of this branch). A change for one edition is gated by `brand::SP`; check both: `cargo clippy --features sp -- -D warnings` beside the usual checks.

## The build

- `src-tauri/src/launcher/linko.rs` is everything about LinkoArts build: its release on GitHub, the download and its check, the unpacker, the mode, and the settings a start gets.
- The settings are a table, `src-tauri/linkoarts/build-0.10.json`. It must set exactly what the build's own `scripts\play.ps1` sets. `src-tauri/linkoarts/play-0.10-settings.txt` is that script's `-Dry` output for 264 combinations of its switches, and a test compares the two. When the script changes, make the fixture again from the new script and change the table until the test passes; never change the fixture by hand.
- A later build may bring its own table as `linkoarts.json` at the top of its ZIP. A table that cannot be read is an error, not a fall back to the built-in one: a newer build is never started with older settings.
- F10's files (`settings.ini`, `menu_style.ini`, `controls.ini`): the import and export (`launcher/linko_share.rs`) write each key as the build reads it, by the build's own lists in `src-tauri/linkoarts/f10-build-<build>.json`. For a new build run `node scripts/build-link.mjs --larp <build repo> --tag <tag> --copy <folder outside the repo> --target <your cargo target>`: it dumps that file from the build (a detached worktree; the build's checkout is not touched) and has the build read the launcher's files with its own code. Point `CONTRACT` in `linko_share.rs` at the new file and make the tests pass.
- `LinkoArts-Launcher.exe --print-launch` prints what Play would start (runner, arguments, every variable) without starting it. Use it, not a real start, to check a change to the settings.
- Do not start the game to test the launcher unless the player asked for it.

## Working tree

Do not revert or reformat files you did not change in this task, and do not commit unless asked.

## Languages

The window speaks English and Russian (docs/I18N.md). UI text goes through `t` / `<Trans>` from `@/i18n` with its English in `src/i18n/messages/en/<namespace>.ts` and its Russian in `src/i18n/messages/ru/`; launcher messages that reach the window are marked `msg!` / `msg_str!` in Rust and translated in `src-tauri/locales/ru/*.json`. `pnpm i18n:check` and `cargo test` fail on a missing translation or English left in UI code. Logs and problem reports stay English. The English legal notice in `src/i18n/messages/en/legal.ts` must match LEGAL.md word for word.

## Layout

- `src/` React UI. `src/dev/mock.ts` is the browser mock backend (`pnpm dev`, then `http://localhost:1420/?state=fresh|ready|update|job|nonvidia&lang=ru|en`); keep it in step with `src/lib/types.ts`.
- `src-tauri/src/` Rust launcher. `brand.rs` has the names, links and folders; `launcher.rs` the jobs (install, Play, shader preparation); `launcher/actions.rs` what the window can ask; `launcher/view.rs` what it is shown.
- Code of VILauncher that this launcher no longer reaches (Git and Cargo installs, ZIP import, add-ons, presets, the known-problem fixers) is still in the tree. Leave it unless a task is about removing it.

## Texts

The game is never named in the launcher's texts or code: it is "the game". Frame rates are stated only as measured, with the scene and the PC.
