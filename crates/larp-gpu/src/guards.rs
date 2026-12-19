//! LinkoArts: how the switches of its stability guards are read.
//!
//! A guard ported from LinkoArts either acts only where the call it stops
//! is invalid or fatal on the host, and is then on unless its switch says
//! off ([`on_unless_off`]: `LARP_BIND_GUARDS`, `LARP_LIST_GUARDS`), or it
//! changes something this runtime does on purpose, and is then off unless
//! its switch says on ([`off_unless_on`]). Either way the switch at its
//! other value records exactly what the runtime recorded before the port.
//!
//! The words are `larp_core::switch`'s: `1`, `on`, `true`, `yes` and `0`,
//! `off`, `false`, `no`, any case, surrounding whitespace ignored (cmd keeps
//! it: `set LARP_X=0 && ...` stores `"0 "`). Unset, empty or any other value
//! keeps the default, the other value with a warning. Every such switch is
//! listed in `crate::pipeline::manifest`'s `RUNTIME_ONLY`: none changes a
//! pipeline.

use std::ffi::OsStr;

const OFF: [&str; 4] = ["0", "off", "false", "no"];
const ON: [&str; 4] = ["1", "on", "true", "yes"];

/// What the switch `name` says: `Some(true)` for an on word, `Some(false)`
/// for an off word, `None` when unset, empty or anything else (warned).
fn said(name: &str, value: Option<&OsStr>) -> Option<bool> {
    let words: [&str; 8] = [OFF[0], OFF[1], OFF[2], OFF[3], ON[0], ON[1], ON[2], ON[3]];
    let word = larp_core::switch::word_in(name, value, &words)?;
    Some(ON.contains(&word))
}

/// A guard on by default: off only for an off word.
pub(crate) fn on_unless_off(name: &str) -> bool {
    said(name, std::env::var_os(name).as_deref()).unwrap_or(true)
}

/// A change off by default: on only for an on word.
pub(crate) fn off_unless_on(name: &str) -> bool {
    said(name, std::env::var_os(name).as_deref()).unwrap_or(false)
}

#[cfg(test)]
mod tests {
    use super::said;
    use std::ffi::OsStr;

    fn of(value: &str) -> Option<bool> {
        said("LARP_TEST_GUARD", Some(OsStr::new(value)))
    }

    #[test]
    fn a_guard_switch_takes_the_switch_words_and_keeps_its_default_otherwise() {
        for off in ["0", "off", "OFF", "false", "No", " 0", "0 ", "0\r"] {
            assert_eq!(of(off), Some(false), "{off:?}");
        }
        for on in ["1", "on", "On", "true", "YES", " 1 "] {
            assert_eq!(of(on), Some(true), "{on:?}");
        }
        // Unset, blanked, or not a switch word: the default stands.
        assert_eq!(said("LARP_TEST_GUARD", None), None);
        for other in ["", "  ", "2", "auto", "\"0\""] {
            assert_eq!(of(other), None, "{other:?}");
        }
    }
}
