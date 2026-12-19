//! The online part in the single-player launcher, until the online launcher is out.
//!
//! The owner's word of 19 Dec 2026: the single-player launcher takes the place of the launcher
//! every player has, and the launcher for online is a program of its own, downloaded from it
//! (`brand.rs`). The launcher of 0.8.29 and before updates itself to the single-player one, and
//! until the online launcher is released there is nowhere else to play with others. So a player
//! whose launcher was set for online keeps that part here, as it was: the Online page, the online
//! mods, MurCHAT, the RP pack, the newest build, and the same saves at Play. Nobody else has it,
//! and a new player's launcher is single player only.
//!
//! Decided once, the first time this launcher runs on a profile, and kept in
//! `<workspace>\online-kept.txt` (`yes` or `no`, and why). A player the launcher did not take for
//! one who plays online says so themself ([`keep`]). The online launcher's own release ends this:
//! the single-player launcher released with it drops this module.

use std::path::PathBuf;
use std::sync::atomic::{AtomicU8, Ordering};

use crate::brand;

const UNKNOWN: u8 = 0;
const NO: u8 = 1;
const YES: u8 = 2;

static KEPT: AtomicU8 = AtomicU8::new(UNKNOWN);

fn file() -> PathBuf {
    super::workspace().join("online-kept.txt")
}

/// What a profile is given. `kept`: the file's word, when it was decided before. Else the online
/// part stays when the next Play would have been an online one (`online_on`), an account on a
/// server is signed in, or a server's RP pack is on this PC.
pub(crate) fn decide(
    kept: Option<&str>,
    online_on: bool,
    signed_in: bool,
    pack: bool,
) -> (bool, &'static str) {
    match kept.map(|text| text.lines().next().unwrap_or("").trim()) {
        Some("yes") => (true, "decided before"),
        Some("no") => (false, "decided before"),
        _ if online_on => (true, "online was switched on in this launcher"),
        _ if signed_in => (true, "an account on a server is signed in"),
        _ if pack => (true, "a server's RP pack is on this PC"),
        _ => (false, "online was not in use"),
    }
}

fn write(yes: bool, why: &str) {
    let path = file();
    if let Some(folder) = path.parent() {
        let _ = std::fs::create_dir_all(folder);
    }
    let _ = std::fs::write(path, format!("{}\n{why}\n", if yes { "yes" } else { "no" }));
}

/// A server's RP pack was downloaded here (`rp_pack.rs` keeps them in `online\packs`).
fn pack_here() -> bool {
    std::fs::read_dir(super::workspace().join("online").join("packs"))
        .map(|entries| entries.flatten().next().is_some())
        .unwrap_or(false)
}

/// Whether this single-player launcher keeps the online part (never in the online launcher,
/// which simply has it). Decided the first time it is asked.
pub(crate) fn kept() -> bool {
    if !brand::SP || cfg!(test) {
        return false;
    }
    match KEPT.load(Ordering::Relaxed) {
        YES => return true,
        NO => return false,
        _ => {}
    }
    let before = std::fs::read_to_string(file()).ok();
    let (yes, why) = decide(
        before.as_deref(),
        super::mods::online_switched_on(),
        super::accounts::any_signed_in(),
        pack_here(),
    );
    if why != "decided before" {
        write(yes, why);
    }
    KEPT.store(if yes { YES } else { NO }, Ordering::Relaxed);
    yes
}

/// Whether this launcher has the online part: the online launcher, and a single-player one that
/// keeps it.
pub(crate) fn online() -> bool {
    !brand::SP || kept()
}

/// The player's own word: they play online, so the online part stays here until the online
/// launcher is out.
pub(crate) fn keep() -> Result<(), String> {
    if !brand::SP {
        return Ok(());
    }
    write(true, "the player asked for it");
    KEPT.store(YES, Ordering::Relaxed);
    Ok(())
}

/// For the log, at the start.
pub(crate) fn note() -> Option<String> {
    brand::SP.then(|| {
        let yes = kept();
        let why = std::fs::read_to_string(file())
            .ok()
            .and_then(|text| text.lines().nth(1).map(str::to_owned))
            .unwrap_or_default();
        format!(
            "The online part of this single-player launcher: {} ({why}).",
            if yes { "kept" } else { "off" }
        )
    })
}

#[cfg(test)]
mod tests {
    use super::decide;

    #[test]
    fn a_player_who_was_online_keeps_it_and_nobody_else_has_it() {
        // A new profile, or one whose online was off: single player only.
        assert!(!decide(None, false, false, false).0);
        // The next Play would have been an online one: it still is.
        assert!(decide(None, true, false, false).0);
        // Online switched off for now, but an account or an RP pack says the player plays there.
        assert!(decide(None, false, true, false).0);
        assert!(decide(None, false, false, true).0);
    }

    #[test]
    fn what_was_decided_stays() {
        // Decided once: turning online off later does not take the page away,
        assert!(
            decide(
                Some("yes\nonline was switched on in this launcher\n"),
                false,
                false,
                false
            )
            .0
        );
        // and a profile that was single player is not given online by a later sign of it.
        assert!(
            !decide(
                Some(
                    "no
online was not in use
"
                ),
                true,
                true,
                true
            )
            .0
        );
        // A file that says neither is decided again.
        assert!(decide(Some(""), true, false, false).0);
    }
}
