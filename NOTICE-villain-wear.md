# Villain Wear notice

**Two safety ideas in Modmee 0.42.3 come from [Villain Wear](https://github.com/Villain-GH/Villain-Wear) by Villain (Villain-GH).** Thank you to Villain for publishing the complete source under the GPL. Villain Wear itself credits Modmee for several of its parts.

Reviewed revision: `2cd0415` (v0.2.3-beta.3). Only source files were read. No Villain Wear binaries, assets, data or scripts are included or run.

## What Modmee adapted

- **Each part of the mod fails on its own** (`mods/villain-wear/windows/src/guard.rs`, `windows/src/vise_link_logic.rs`, `src/script_host.rs`): an error in one feature is caught there, the feature rests or stops after a few errors in a row, and everything else goes on. In Modmee this is `source/src/core/fault.hpp`, `source/src/core/steady.hpp` and `source/src/steady.inc`. Villain Wear catches a memory fault with a handler of its own; Modmee uses the exception handling of the Windows compiler. No code was copied.
- **A hook goes in front of another mod's hook** (`mods/villain-wear/windows/src/hook.rs`, `hook_entry_chainable` and `hook_entry_after_chainable`): when another mod already stands at the start of a game function with a plain jump, that jump is kept and called instead of refusing to install. In Modmee this is `source/src/entry.inc` with `steady::jump_at` in `source/src/core/steady.hpp`, for its own hooks and its own kinds of jumps, written new in C++.

Nothing was taken from the files of Villain Wear that name ExtendedShops as their source (`windows/src/vodka_guard.rs`, `windows/src/vodka_guard_logic.rs`).

## Licence

Villain Wear: Copyright (c) 2026 Villain (Villain-GH), GNU General Public License v3.0 or later. Modmee is distributed under the GPL v3 as well; the text is in [LICENSE](LICENSE).
