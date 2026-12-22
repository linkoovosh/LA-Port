//! LinkoArts: what covers the game now, told to the multiplayer mod (Kerosene Multi, loaded in
//! the same process), so the mod's own drawings (players' name tags, its status strip, a place's
//! «Зажмите E») are not drawn over larp's windows or the game's map (the F10 session's run of
//! 19.12: name tags over Home and over the map).
//!
//! One `u32` in a block of the page file named `Local\LinkoArts-Cover.<pid>`; whichever side
//! comes first makes it, the other opens the same one. Bits: [`WINDOW`] (larp's menu, Home,
//! the RP windows), [`MAP`] (the game's pause map), [`DOWNED`] (the server's line to a player
//! knocked out is in larp's window). Its layout is fixed: the mod reads it.

use std::sync::atomic::{AtomicU32, AtomicUsize, Ordering};

/// One of larp's windows is open.
pub const WINDOW: u32 = 1;
/// The game's pause map is open.
pub const MAP: u32 = 2;
/// «Без сознания» (or its strip) says the server's line (`aid_text`), so the mod need not.
pub const DOWNED: u32 = 4;

/// The block's view (`0` until made; `1`: it could not be made).
static VIEW: AtomicUsize = AtomicUsize::new(0);

/// The block's name: the process's own.
pub fn name(pid: u32) -> String {
    format!("Local\\LinkoArts-Cover.{pid}")
}

/// The bits of what covers the game: `window`, `map`, `downed`.
pub fn bits(window: bool, map: bool, downed: bool) -> u32 {
    (if window { WINDOW } else { 0 }) | (if map { MAP } else { 0 }) | (if downed { DOWNED } else { 0 })
}

#[cfg(windows)]
fn view() -> Option<&'static AtomicU32> {
    use windows_sys::Win32::Foundation::INVALID_HANDLE_VALUE;
    use windows_sys::Win32::System::Memory::{CreateFileMappingW, FILE_MAP_READ, FILE_MAP_WRITE, MapViewOfFile, PAGE_READWRITE};
    use windows_sys::Win32::System::Threading::GetCurrentProcessId;
    match VIEW.load(Ordering::Acquire) {
        0 => {}
        1 => return None,
        // SAFETY: a view of at least four bytes, mapped for the life of the process.
        at => return Some(unsafe { &*(at as *const AtomicU32) }),
    }
    let wide: Vec<u16> = name(unsafe { GetCurrentProcessId() }).encode_utf16().chain(Some(0)).collect();
    // SAFETY: plain kernel32 calls; the handle stays open, so the block lives as long as the game.
    let at = unsafe {
        let mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, std::ptr::null(), PAGE_READWRITE, 0, 4, wide.as_ptr());
        if mapping.is_null() {
            0
        } else {
            MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 4).Value as usize
        }
    };
    VIEW.store(if at == 0 { 1 } else { at }, Ordering::Release);
    // SAFETY: as above.
    (at != 0).then(|| unsafe { &*(at as *const AtomicU32) })
}

#[cfg(not(windows))]
fn view() -> Option<&'static AtomicU32> {
    None
}

/// What covers the game now (called every frame on a LinkoArts server; written only on a change).
pub fn set(window: bool, map: bool, downed: bool) {
    let want = bits(window, map, downed);
    if let Some(v) = view()
        && v.load(Ordering::Relaxed) != want
    {
        v.store(want, Ordering::Release);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_block_is_named_after_the_process_and_its_bits_are_fixed() {
        // The mod (`Kerosene-multiplayer` `src/cover.rs`) reads the same name and bits.
        assert_eq!(name(42), "Local\\LinkoArts-Cover.42");
        assert_eq!((bits(false, false, false), bits(true, false, false), bits(false, true, false), bits(true, true, false)), (0, 1, 2, 3));
        assert_eq!((bits(false, false, true), bits(true, false, true)), (4, 5));
    }

    #[cfg(windows)]
    #[test]
    fn what_is_set_is_what_the_block_holds() {
        set(true, false, false);
        assert_eq!(view().map(|v| v.load(Ordering::Acquire)), Some(WINDOW));
        set(false, true, false);
        assert_eq!(view().map(|v| v.load(Ordering::Acquire)), Some(MAP));
        set(true, false, true);
        assert_eq!(view().map(|v| v.load(Ordering::Acquire)), Some(WINDOW | DOWNED));
        set(false, false, false);
    }
}
