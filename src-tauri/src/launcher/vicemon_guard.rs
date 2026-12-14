//! ViceMon turned off by the launcher after a GPU lost at the start with it in (the owner's word of
//! 14 Dec 2026: "yes, turn ViceMon off by itself").
//!
//! A player's four starts in a row (RTX 4060 Laptop, driver 621.47, heap 1024, TdrDelay 10): the
//! GPU lost 6-9 s in, before the first frame, ViceMon.asi loaded; an RTX 5070 before it, ~3 s
//! after the device was made. So a start that ends in a GPU loss early (before the world, or
//! before the first frame) with ViceMon in turns ViceMon off in the launcher (not removed): the
//! crash window says so, and the next Play goes without it. A loss as early again with ViceMon
//! off by the launcher is not ViceMon's: the window says the cause is likely elsewhere (the shader
//! heap, the GPU's timeout, the driver), and ViceMon stays off. Turned on again by the player, it
//! is turned off again only after two such losses in a row. Kept in `<workspace>\mods\`.

use serde::{Deserialize, Serialize};

/// What the guard keeps between starts.
#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub(crate) struct Guard {
    /// ViceMon is off because the launcher turned it off.
    pub off_by_launcher: bool,
    /// The player turned it on again after that: two losses in a row before it goes off again.
    pub back_by_hand: bool,
    /// Early GPU losses with ViceMon in, in a row.
    pub losses: u32,
}

/// What a start's end means for ViceMon.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Verdict {
    /// Turn it off now: the next start goes without it.
    TurnOff,
    /// It was off by the launcher and the GPU was lost as early again: not ViceMon's.
    NotTheCause,
    Nothing,
}

/// After a start: `early_loss`, it ended in a GPU loss before the world; `vicemon_in`, ViceMon was
/// loaded in it.
pub(crate) fn after_start(guard: &mut Guard, early_loss: bool, vicemon_in: bool) -> Verdict {
    if !early_loss {
        guard.losses = 0;
        return Verdict::Nothing;
    }
    if vicemon_in {
        guard.losses += 1;
        let needed = if guard.back_by_hand { 2 } else { 1 };
        if guard.losses >= needed {
            *guard = Guard {
                off_by_launcher: true,
                back_by_hand: false,
                losses: 0,
            };
            return Verdict::TurnOff;
        }
        return Verdict::Nothing;
    }
    if guard.off_by_launcher {
        Verdict::NotTheCause
    } else {
        Verdict::Nothing
    }
}

/// The player turned ViceMon on again.
pub(crate) fn turned_on_by_hand(guard: &mut Guard) {
    if guard.off_by_launcher {
        *guard = Guard {
            off_by_launcher: false,
            back_by_hand: true,
            losses: 0,
        };
    }
}

/// Whether a crash is an early GPU loss: the GPU lost (device removed, or `0x887A002B`) before the
/// game's world or before its first frame.
pub(crate) fn early_loss(
    kind: &str,
    code: Option<&str>,
    before_first_frame: bool,
    reached_world: bool,
) -> bool {
    let lost = kind == "device_lost" || code.is_some_and(|c| c.eq_ignore_ascii_case("0x887a002b"));
    lost && (before_first_frame || !reached_world)
}

fn file() -> std::path::PathBuf {
    super::workspace().join("mods").join("vicemon-guard.json")
}

fn read() -> Guard {
    std::fs::read_to_string(file())
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .unwrap_or_default()
}

fn write(guard: &Guard) {
    let path = file();
    if let Some(folder) = path.parent() {
        let _ = std::fs::create_dir_all(folder);
    }
    let _ = std::fs::write(
        path,
        serde_json::to_string_pretty(guard).unwrap_or_default(),
    );
}

/// [`after_start`] with the kept guard; turns ViceMon off in the launcher for [`Verdict::TurnOff`].
pub(crate) fn note_start(early_loss: bool, vicemon_in: bool) -> Verdict {
    let mut guard = read();
    let before = guard.clone();
    let mut verdict = after_start(&mut guard, early_loss, vicemon_in);
    if verdict == Verdict::TurnOff && super::mods::set_enabled("vicemon", false).is_err() {
        verdict = Verdict::Nothing;
        guard = before.clone();
    }
    if guard != before {
        write(&guard);
    }
    verdict
}

/// The player turned ViceMon on in the launcher.
pub(crate) fn note_turned_on() {
    let mut guard = read();
    let before = guard.clone();
    turned_on_by_hand(&mut guard);
    if guard != before {
        write(&guard);
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn one_early_loss_with_vicemon_turns_it_off() {
        let mut g = Guard::default();
        assert_eq!(after_start(&mut g, true, true), Verdict::TurnOff);
        assert!(g.off_by_launcher);
        // Lost as early again without it: not ViceMon's; it stays off.
        assert_eq!(after_start(&mut g, true, false), Verdict::NotTheCause);
        assert!(g.off_by_launcher);
        // A start that went well changes nothing of that.
        assert_eq!(after_start(&mut g, false, false), Verdict::Nothing);
        assert!(g.off_by_launcher);
    }

    #[test]
    fn turned_on_by_hand_it_goes_off_again_only_after_two_losses_in_a_row() {
        let mut g = Guard::default();
        after_start(&mut g, true, true);
        turned_on_by_hand(&mut g);
        assert!(!g.off_by_launcher && g.back_by_hand);
        assert_eq!(after_start(&mut g, true, true), Verdict::Nothing);
        // A start that went well in between: the count starts again.
        assert_eq!(after_start(&mut g, false, true), Verdict::Nothing);
        assert_eq!(after_start(&mut g, true, true), Verdict::Nothing);
        assert_eq!(after_start(&mut g, true, true), Verdict::TurnOff);
        assert!(g.off_by_launcher && !g.back_by_hand);
        // Turned on by hand when the launcher had not turned it off: nothing changes.
        let mut fresh = Guard::default();
        turned_on_by_hand(&mut fresh);
        assert_eq!(fresh, Guard::default());
    }

    #[test]
    fn nothing_without_vicemon_or_for_a_late_or_other_crash() {
        let mut g = Guard::default();
        assert_eq!(after_start(&mut g, true, false), Verdict::Nothing);
        assert_eq!(after_start(&mut g, false, true), Verdict::Nothing);
        assert_eq!(g, Guard::default());
        // What an early loss is.
        assert!(early_loss("device_lost", Some("0x887a0005"), true, false));
        assert!(early_loss("device_lost", None, false, false));
        assert!(early_loss("unknown", Some("0x887A002B"), true, false));
        assert!(!early_loss("device_lost", Some("0x887a0005"), false, true));
        assert!(!early_loss("game_files", Some("0x80000003"), true, false));
    }
}
