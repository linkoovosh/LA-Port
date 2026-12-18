//! AMD Radeon Anti-Lag 2 as the settings ask for it: this runtime has none.
//!
//! LinkoArts 0.48.35 asked the AMD driver to pace each game tick (its `antilag.rs`), and its
//! settings give the option's value to [`set`] and show [`status`] under its row. Nothing of that
//! is in this runtime: no driver interface is looked for, loaded or called. The ask is kept only
//! so that the row can say that what it asks for is not there.

use std::sync::atomic::{AtomicBool, Ordering::Relaxed};

/// What the settings ask for; off until they ask.
static WANTED: AtomicBool = AtomicBool::new(false);

/// Notes that the settings ask for Anti-Lag 2 (`on`) or for it off. Nothing takes it: see
/// [`status`].
pub fn set(on: bool) {
    WANTED.store(on, Relaxed);
}

/// For the settings menu: how Anti-Lag 2 stands. Empty while it is not asked for; asked for,
/// that it is not there.
pub fn status() -> String {
    said(WANTED.load(Relaxed))
}

fn said(wanted: bool) -> String {
    if wanted { "Not there: this runtime has no AMD Anti-Lag 2.".to_owned() } else { String::new() }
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
