//! NVIDIA's CPU-visible VRAM heaps (NVAPI "CVV") as the settings ask for them: this runtime has
//! none.
//!
//! LinkoArts 0.48.35 could make its mapped card memory from such heaps on cards without D3D12
//! GPU upload heaps (its `nvapi.rs`), and its settings give the option's value to [`ask`] and show
//! [`status`] under its row. Nothing of that is in this runtime: `nvapi64.dll` is not loaded for
//! it and no heap is made so. The ask is kept only so that the row can say that what it asks for
//! is not there.

use std::sync::atomic::{AtomicBool, Ordering::Relaxed};

/// What the settings ask for; off until they ask.
static ASKED: AtomicBool = AtomicBool::new(false);

/// Notes that the settings ask for CVV heaps (`on`) or not. Nothing takes it: see [`status`].
pub fn ask(on: bool) {
    ASKED.store(on, Relaxed);
}

/// For the settings menu: how CVV stands. Empty while it is not asked for; asked for, that it
/// is not there.
pub fn status() -> String {
    said(ASKED.load(Relaxed))
}

fn said(asked: bool) -> String {
    if asked { "Not there: this runtime has no NVAPI CPU-visible VRAM heaps.".to_owned() } else { String::new() }
}

#[cfg(test)]
mod tests {
    use super::said;

    /// Asked for, the row says it is not there; not asked for, it says nothing.
    #[test]
    fn an_ask_is_answered_with_its_absence() {
        assert_eq!(said(false), "");
        assert!(said(true).starts_with("Not there: "));
    }
}
