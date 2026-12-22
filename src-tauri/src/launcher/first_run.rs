//! A new player's launcher: everything there by itself (the owner's word of 15 Dec 2026: "a
//! person downloaded the launcher, and everything should be installed at once").
//!
//! A profile is new when, the first time this launcher runs, it has no LinkoArts build and no mod.
//! Then the background pass (ready.rs) also installs the build, gets and switches on the mods our
//! servers allow (Kerosene, Kerosene Multi, Modmee, VISE), and turns the online on, on the official
//! server, once: what the player turns off afterwards stays off (`mods::player_off`, and the online
//! is not turned on again). The game's own files are the only thing the player gives (its folder),
//! and only Play needs them. A profile that had a build or a mod is never new: its player's
//! choices stay as they are.
//!
//! Kept in `<workspace>\first-run.json`.

use std::path::PathBuf;
use std::sync::Mutex;

use serde::{Deserialize, Serialize};

#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub(crate) struct State {
    /// The profile was new the first time this launcher ran.
    pub fresh: bool,
    /// The online was turned on for it (once).
    pub online_done: bool,
}

static KEPT: Mutex<Option<State>> = Mutex::new(None);

fn file() -> PathBuf {
    super::workspace().join("first-run.json")
}

fn write(state: &State) {
    let path = file();
    if let Some(folder) = path.parent() {
        let _ = std::fs::create_dir_all(folder);
    }
    let _ = std::fs::write(
        path,
        serde_json::to_string_pretty(state).unwrap_or_default(),
    );
}

/// Whether a profile is new: no file of this kind yet, no build and no mod.
pub(crate) fn is_new(kept: bool, build: bool, mods: bool) -> bool {
    !kept && !build && !mods
}

/// The state, decided the first time it is asked (`build`: the build is installed now).
fn state(build: bool) -> State {
    let mut kept = KEPT.lock().unwrap_or_else(|e| e.into_inner());
    if let Some(state) = kept.as_ref() {
        return state.clone();
    }
    let read = std::fs::read_to_string(file())
        .ok()
        .and_then(|text| serde_json::from_str::<State>(&text).ok());
    let state = match read {
        Some(state) => state,
        None => {
            let state = State {
                fresh: is_new(false, build, super::mods::any_mods()),
                online_done: false,
            };
            write(&state);
            state
        }
    };
    *kept = Some(state.clone());
    state
}

/// Whether this is a new player's profile (decided once; `build`: the build is installed now).
pub(crate) fn fresh(build: bool) -> bool {
    state(build).fresh
}

/// For the window: a new player's profile, as decided (false before it was).
pub(crate) fn fresh_known() -> bool {
    KEPT.lock()
        .unwrap_or_else(|e| e.into_inner())
        .as_ref()
        .is_some_and(|s| s.fresh)
}

/// A new player's online, once: on, on the RP server and its lobby (the owner, 22 Dec 2026: a new
/// player downloads the online launcher and goes straight to the RP), with a name when the
/// online mod has none. Nothing when the online mod is not installed yet, was turned off by the
/// player, or this was done before. Says what it did.
pub(crate) fn online_default() -> Result<Option<String>, String> {
    let Some(now) = KEPT.lock().unwrap_or_else(|e| e.into_inner()).clone() else {
        return Ok(None);
    };
    if !now.fresh || now.online_done {
        return Ok(None);
    }
    if super::mods::player_off().contains("kerosene-multi")
        || super::mods::online_state() != "ready"
    {
        return Ok(None);
    }
    super::mods::set_enabled("kerosene-multi", true)?;
    let code = super::host::rp_code();
    super::mods::set_multi_server(&super::host::rp_address())?;
    let name = super::mods::multi_name().unwrap_or_else(super::mods::default_multi_name);
    super::mods::set_multi(true, &code, &name)?;
    // The launcher's one online switch (MurCHAT's side of it): on, as the switch turns it on.
    super::murchat::online(true)?;
    let done = State {
        online_done: true,
        ..now
    };
    write(&done);
    *KEPT.lock().unwrap_or_else(|e| e.into_inner()) = Some(done);
    Ok(Some(format!(
        "The online turned on for a new player: the RP server, lobby {code}, as {name}."
    )))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_a_profile_with_no_build_and_no_mod_is_new_and_only_the_first_time() {
        assert!(is_new(false, false, false));
        // A player of an older launcher: a build or a mod, their choices stay.
        assert!(!is_new(false, true, false));
        assert!(!is_new(false, false, true));
        // Decided before: the file says.
        assert!(!is_new(true, false, false));
    }
}
