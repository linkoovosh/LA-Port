//! The title's screens, for the pad's stick response (`gameinput::sticks`): whether the game is
//! in the world and not on its map, frontend, pause, shop or modal screens or the weapon wheel.
//!
//! This is the screen check of VODKA's `mouselook.rs` (its port of Darner's `mousehook.rs`,
//! v2026.12.04.01, for retail b99f876b; RVAs from the preferred base `0x140000000`), which read
//! the title's globals as Darner does. It is kept on its own because the pad side needs it with
//! or without mouse hooks; the mouse hooks themselves are `crate::mousehook` and
//! `crate::mapmouse`, and the map is asked of the latter.

use std::sync::atomic::{AtomicUsize, Ordering};

/// The build these offsets are of.
pub const BUILD: &str = "b99f876b74d4a77f03af5f878223b27bd647b5c35a79d5decd9f716504239e93";

const UI_FRONTEND_ACTIVE: usize = 0x0984_8c01;
const USER_PAUSE: usize = 0x0abb_e2e0;
const MENU_PAUSE: usize = 0x0abb_e2e1;
const SYS_PAUSE: usize = 0x0744_6278;
const EXTRA_PAUSE: usize = 0x0745_3ed0;
const UI_MODAL_MGR: usize = 0x09e2_4df8;
const LOCAL_PLAYER: usize = 0x0ab5_6e38;
const UI_HUD_MGR: usize = 0x0999_abd8;
const HUD_STD_STATE_VFN: usize = 0x04df_8430;
// HUD component hashes (the title's own, as Darner's port reads them).
const HUD_QUICK_SELECT: u32 = 0x2c79_0e9c;
const HUD_PAUSE_MENU: u32 = 0x01c4_6ad2;
const HUD_SHOP_MENU: u32 = 0x4ce0_2008;

/// The title's image, when it is of [`BUILD`]; 0 otherwise.
static SCREENS: AtomicUsize = AtomicUsize::new(0);

fn ptr_ok(at: u64) -> bool {
    at >= 0x1_0000 && (at >> 47) == 0 && (at & 3) == 0
}

/// Says where the title's image is, for the screen check: read only if the image
/// (`blake3_hex`) is [`BUILD`]. Nothing is patched. Call before the title runs.
pub fn install_for(blake3_hex: &str, base: usize) {
    SCREENS.store(if blake3_hex == BUILD { base } else { 0 }, Ordering::Release);
}

/// Whether the title's screens can be read on this build.
pub(crate) fn supported() -> bool {
    SCREENS.load(Ordering::Acquire) != 0
}

/// Require positive evidence of gameplay. The map hook is optional, so
/// also check the frontend, pause flags and pause HUD on controller-only runs.
pub(crate) fn gameplay() -> bool {
    let base = SCREENS.load(Ordering::Acquire);
    base != 0 && screen_shown(base, true).is_none()
}

/// Whether a HUD component of `hash` shows, in the HUD manager's sorted
/// table (`entries`, `count` 16-byte entries), as the title's
/// `0x1452295a0` judges it. Missing or unrecognized components return None.
///
/// # Safety
/// `entries` points at `count` entries of the live table.
unsafe fn hud_comp_visible(base: usize, entries: u64, count: usize, hash: u32) -> Option<bool> {
    let (mut lo, mut hi) = (0usize, count);
    while lo < hi {
        let mid = lo + (hi - lo) / 2;
        let entry = entries + (mid * 16) as u64;
        // SAFETY: inside the table (the caller).
        let entry_hash = unsafe { (entry as *const u32).read_unaligned() };
        match entry_hash.cmp(&hash) {
            std::cmp::Ordering::Less => lo = mid + 1,
            std::cmp::Ordering::Greater => hi = mid,
            std::cmp::Ordering::Equal => {
                // SAFETY: pointers checked before each read.
                unsafe {
                    let comp = ((entry + 8) as *const u64).read_unaligned();
                    if !ptr_ok(comp) {
                        return None;
                    }
                    let vtbl = (comp as *const u64).read_unaligned();
                    if !ptr_ok(vtbl) || ((vtbl + 0x28) as *const u64).read_unaligned() != (base + HUD_STD_STATE_VFN) as u64 {
                        return None;
                    }
                    if ((comp + 0x3a) as *const u8).read() != 2 || ((comp + 0x38) as *const u16).read_unaligned() != 0 {
                        return Some(false);
                    }
                    let vis = ((comp + 0x34) as *const u32).read_unaligned();
                    return Some((vis & 2) != 0 || (vis & 1) == 0);
                }
            }
        }
    }
    None
}

/// The HUD manager's table: (entries, count), where it reads.
///
/// # Safety
/// `base` is the title's image of [`BUILD`].
unsafe fn hud_table(base: usize) -> Option<(u64, usize)> {
    // SAFETY: the image's data (the caller), pointers checked.
    unsafe {
        let mgr = ((base + UI_HUD_MGR) as *const u64).read_unaligned();
        if !ptr_ok(mgr) {
            return None;
        }
        let entries = ((mgr + 0x20) as *const u64).read_unaligned();
        let count = ((mgr + 0x28) as *const u16).read_unaligned() as usize;
        ((1..=4096).contains(&count) && ptr_ok(entries)).then_some((entries, count))
    }
}

/// The title's screen that is up, if one is. With `pad`, a HUD or modal state that cannot be
/// read counts as a screen and so does the weapon wheel: a pad must retain its full travel in
/// both cases. (Without it the wheel and incomplete HUD state are let through, as VODKA's mouse
/// aiming read them.)
fn screen_shown(base: usize, pad: bool) -> Option<&'static str> {
    if base == 0 {
        return None;
    }
    if crate::mapmouse::is_map_active() {
        return Some("map");
    }
    // SAFETY: both callers use only the mapped image of the supported build.
    unsafe {
        let byte = |rva: usize| *((base + rva) as *const u8);
        if byte(UI_FRONTEND_ACTIVE) != 0 {
            return Some("frontend");
        }
        if byte(USER_PAUSE) != 0 {
            return Some("user_pause");
        }
        if byte(MENU_PAUSE) != 0 {
            return Some("menu_pause");
        }
        if byte(SYS_PAUSE) != 0 {
            return Some("sys_pause");
        }
        let player = ((base + LOCAL_PLAYER) as *const u64).read_unaligned();
        if player == 0 || (pad && !ptr_ok(player)) {
            return Some("no_local_player");
        }
        if let Some((entries, count)) = hud_table(base) {
            let blocked = |hash| hud_comp_visible(base, entries, count, hash).unwrap_or(pad);
            if blocked(HUD_PAUSE_MENU) {
                return Some("pause_menu");
            }
            if blocked(HUD_SHOP_MENU) {
                return Some("shop_menu");
            }
            if blocked(HUD_QUICK_SELECT) {
                return pad.then_some("radial");
            }
        } else if pad {
            return Some("hud_unavailable");
        }
        if ((base + EXTRA_PAUSE) as *const u32).read_unaligned() != 0 {
            return Some("extra_pause");
        }
        let modal = ((base + UI_MODAL_MGR) as *const u64).read_unaligned();
        if pad && !ptr_ok(modal) {
            return Some("modal_unavailable");
        }
        if ptr_ok(modal) && ((modal + 0x14) as *const u32).read_unaligned() != 0 {
            return Some("modal");
        }
    }
    None
}

#[cfg(test)]
mod tests {
    #[test]
    fn pad_needs_clear_screens_even_without_mouse_hooks() {
        use super::*;
        use std::cell::Cell;
        // Only the span of image globals the screen check reads. The HUD
        // table, vtable and components are local to this test.
        let data = vec![Cell::new(0u8); MENU_PAUSE + 1 - SYS_PAUSE];
        let base = data.as_ptr() as usize - SYS_PAUSE;
        let mut vtable = [0u64; 6];
        vtable[5] = (base + HUD_STD_STATE_VFN) as u64;
        let components: [[Cell<u64>; 8]; 3] = Default::default();
        let entries: [[Cell<u64>; 2]; 3] = Default::default();
        for (i, hash) in [HUD_PAUSE_MENU, HUD_QUICK_SELECT, HUD_SHOP_MENU].into_iter().enumerate() {
            components[i][0].set(vtable.as_ptr() as u64);
            entries[i][0].set(u64::from(hash));
            entries[i][1].set(components[i].as_ptr() as u64);
        }
        let hud: [Cell<u64>; 6] = Default::default();
        hud[4].set(entries.as_ptr() as u64);
        hud[5].set(entries.len() as u64);
        let modal: [Cell<u32>; 6] = Default::default();
        let set = |rva: usize, value: u64| {
            for (i, byte) in value.to_ne_bytes().into_iter().enumerate() {
                data[rva - SYS_PAUSE + i].set(byte);
            }
        };
        let play = || screen_shown(base, true).is_none();
        assert!(!play());
        set(LOCAL_PLAYER, base as u64);
        assert!(!play());
        set(UI_HUD_MGR, hud.as_ptr() as u64);
        assert!(!play());
        set(UI_MODAL_MGR, modal.as_ptr() as u64);
        assert!(play());
        for flag in [UI_FRONTEND_ACTIVE, USER_PAUSE, MENU_PAUSE, SYS_PAUSE, EXTRA_PAUSE] {
            data[flag - SYS_PAUSE].set(1);
            assert!(!play());
            data[flag - SYS_PAUSE].set(0);
            assert!(play());
        }
        for (i, name) in ["pause_menu", "radial", "shop_menu"].into_iter().enumerate() {
            components[i][7].set(2 << 16); // visible state at +0x3a
            assert_eq!(screen_shown(base, true), Some(name));
            assert_eq!(screen_shown(base, false), (name != "radial").then_some(name));
            components[i][7].set(0);
            assert!(play());
        }
        // Enter the map through pause, navigate, then return to play.
        data[MENU_PAUSE - SYS_PAUSE].set(1);
        assert!(!play());
        components[0][7].set(2 << 16);
        data[MENU_PAUSE - SYS_PAUSE].set(0);
        assert!(!play());
        components[0][7].set(0);
        assert!(play());
        modal[5].set(1);
        assert!(!play());
        modal[5].set(0);
        assert!(play());
        hud[5].set(2); // missing shop component
        assert!(!play());
        hud[5].set(3);
        entries[1][1].set(0); // incomplete wheel entry
        assert!(!play());
    }
}
