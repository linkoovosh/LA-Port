//! LinkoArts build on larp: what our launcher and scripts give a start.
//!
//! LinkoArts Launcher and the build's own scripts set the runner's switches
//! under the names our earlier bases read (`VICTORY_X`, then `DARNER_X`).
//! [`our_names`] runs first thing in `main`: each such name is also `LARP_X`,
//! unless that is set, so the launcher's table and a player's own lines reach
//! larp's switches of the same name. A name larp does not read changes nothing.

/// The prefixes our launcher and scripts use, oldest first.
const OURS: [&str; 2] = ["VICTORY_", "DARNER_"];
const LARP: &str = "LARP_";

/// The `LARP_` name for one of ours, if it is one.
pub fn larp_name(name: &str) -> Option<String> {
    OURS.iter()
        .find_map(|prefix| name.strip_prefix(prefix))
        .filter(|rest| !rest.is_empty())
        .map(|rest| format!("{LARP}{rest}"))
}

/// Copies `VICTORY_X` and `DARNER_X` to `LARP_X` where that is not set
/// (`DARNER_X` wins over `VICTORY_X`, as it is the newer name).
///
/// Call before any other thread is started and before anything reads a switch.
pub fn our_names() {
    let mut found: Vec<(String, std::ffi::OsString)> = Vec::new();
    for prefix in OURS {
        for (key, value) in std::env::vars_os() {
            let Some(key) = key.to_str() else { continue };
            if !key.starts_with(prefix) {
                continue;
            }
            if let Some(name) = larp_name(key) {
                found.retain(|(n, _)| *n != name);
                found.push((name, value));
            }
        }
    }
    // The launcher asks for the menu's language by Darner's name for it.
    if let Some((_, value)) = found.iter().find(|(n, _)| n == "LARP_MENU_LANGUAGE") {
        let value = value.clone();
        found.push(("LARP_LANGUAGE".to_owned(), value));
    }
    for (name, value) in found {
        if std::env::var_os(&name).is_none() {
            // SAFETY: called before any other thread is started.
            unsafe { std::env::set_var(name, value) };
        }
    }
}

#[cfg(test)]
mod tests {
    use super::larp_name;

    #[test]
    fn our_names_map_to_larps() {
        assert_eq!(
            larp_name("VICTORY_DATA_DIR").as_deref(),
            Some("LARP_DATA_DIR")
        );
        assert_eq!(
            larp_name("DARNER_CONTROLS").as_deref(),
            Some("LARP_CONTROLS")
        );
        assert_eq!(larp_name("LARP_CONTROLS"), None);
        assert_eq!(larp_name("VICTORY_"), None);
        assert_eq!(larp_name("PATH"), None);
    }
}
