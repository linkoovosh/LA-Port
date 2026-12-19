//! F10's settings to and from a file, on the Mode tab of a build on larp (the owner's word of
//! 14 Dec 2026: "import and export of settings, like these files").
//!
//! The file is the one F10's own export writes (`larp_hle::settings::share`): `[larp-settings]`
//! with `format = larp-settings` and `version = 1`, then `[settings]` (the options of
//! `settings.ini`), `[menu]` (F10's own file, `menu_style.ini`: its look and the start options)
//! and `[controls]` (the key layout and the mouse, `controls.ini`). Read by the same rules as
//! F10's import: the last line of a key counts; a value a key does not take (by its text, any
//! case, or as a number of one of its values) is skipped; so is anything machine-specific
//! (folders, paths, DLLs, devices, memory budgets), even when a hand-made file has it.
//!
//! Every value is written the way the build itself writes it (15 Dec 2026, players: "some of the
//! imported settings do not apply"): a key's canonical text, a key layout's keys by the build's
//! names, a binding's other names taken out, a key written once and where the build reads it (the
//! last line of `settings.ini`'s key counts). A key the build does not have is kept as written (a
//! newer build reads it). What the build reads from `[menu]` and `[controls]`, and which of its
//! values it takes, is the build's own, dumped from it (`linkoarts/f10-build-<build>.json`, made
//! by `scripts/build-link.mjs`); the keys and values of `[settings]` come from the installed
//! build's `menu-items` list (`linko_menu::larp_rows_with_values`). The keys of `[settings]` are
//! kept as imported, so the build's table leaves them at Play (`linko_menu::imported_keys`).

use std::collections::{BTreeMap, BTreeSet};
use std::path::Path;
use std::sync::OnceLock;

use serde::{Deserialize, Serialize};

use super::keymap;
use super::linko_menu::F10Row;

/// The format's name and the version read and written.
const FORMAT: &str = "larp-settings";
const VERSION: u32 = 1;
const HEADER: &str = "larp-settings";
const SETTINGS: &str = "settings";
const MENU: &str = "menu";
const CONTROLS: &str = "controls";
/// Where `settings.ini` gets a key this build does not have (the build reads a key in any section).
const KEPT_SECTION: &str = "imported";

/// Frame generation (how many pictures to each frame, and what makes them): a `default` of the
/// file is no choice of its own, so what the player has in F10 stays. Left to the launcher's set
/// it became the set's 2x where the player had 3x: 52 pictures a second shown instead of 100 in
/// the same place (measured on an RTX 4060 at 1920x1080, 19 Dec 2026). With nothing in F10 the
/// set's is put at Play, as for the other settings of the Mode tab.
const F10_KEEPS: [&str; 2] = ["frame_generation", "frame_generator"];
/// A file larger than this is no settings file.
const MAX_BYTES: u64 = 1 << 20;

/// F10's own words at the top of an export.
const HEAD: &str = "; LarpCity settings export (F10 menu). Share this file and import it with\n\
; F10 > Import settings (Picture tab; Display tab in the new look).\n\
; Never in it: folders (pipeline cache), paths, DLLs, device names,\n\
; memory budgets. Unknown keys are ignored and invalid values skipped.\n";

/// What the build reads from F10's files besides `[settings]`' options, as the build dumped it.
const CONTRACT: &str = include_str!("../../linkoarts/f10-build-0.48.36.json");

/// A start option of F10 (larp's `settings::extra::STARTS`).
#[derive(Debug, Deserialize)]
pub(crate) struct Start {
    pub key: String,
    /// Where the build keeps it: `Menu` (F10's own file), else the controls' file.
    pub store: String,
    /// Its values as kept; `default` is the one it has without a line.
    pub values: Vec<String>,
    pub default: usize,
    /// The variable (or command-line option) that goes first and fixes it.
    pub first: Option<String>,
}

/// An option of `settings.ini` as the build reads it: its choices' texts and the numbers each is.
#[derive(Debug, Deserialize)]
pub(crate) struct SettingOption {
    pub key: String,
    #[cfg_attr(not(test), allow(dead_code))]
    pub section: String,
    #[cfg_attr(not(test), allow(dead_code))]
    pub env: Option<String>,
    /// When a change takes effect in a game that runs: `now`, `reset`, `start`.
    #[serde(default)]
    pub when: String,
    pub choices: Vec<(String, f64)>,
}

/// The build's contract, the parts the launcher acts on.
#[derive(Debug, Deserialize)]
pub(crate) struct Contract {
    /// The build these are of.
    #[cfg_attr(not(test), allow(dead_code))]
    pub build: String,
    /// `settings.ini`'s options (the installed build's own list, `menu-items`, goes first).
    pub settings: Vec<SettingOption>,
    /// Keys of `settings.ini` larp renamed (old, new): an older build's file has the old ones.
    pub renamed: Vec<(String, String)>,
    /// The layer's own keys (folders): never in a file.
    pub layer_keys: Vec<String>,
    pub starts: Vec<Start>,
    /// The new look's see-through choices and text sizes (`[menu] see`, `text`).
    pub sees: Vec<u8>,
    pub texts: Vec<String>,
    /// The look sensitivity the import takes (`[controls] sensitivity`).
    pub sens: (f32, f32),
    /// The controls of `controls.ini` (larp's `CONTROLS`), the binding lines without a row
    /// (`INI_ONLY_BINDINGS`) and the Classic PC layout (`CLASSIC_PRESET`).
    pub controls: Vec<Control>,
    pub ini_only: Vec<String>,
    pub classic: Vec<(String, String)>,
}

/// A control of `controls.ini`: its key, its other names, every name in the order the build looks
/// for its line (the first found counts), its built-in key.
#[derive(Debug, Deserialize)]
pub(crate) struct Control {
    pub key: String,
    pub aliases: Vec<String>,
    pub names: Vec<String>,
    pub default: String,
}

pub(crate) fn contract() -> &'static Contract {
    static ONE: OnceLock<Contract> = OnceLock::new();
    ONE.get_or_init(|| serde_json::from_str(CONTRACT).expect("the build's F10 contract"))
}

/// The new name of a key larp renamed, if it is an old one.
pub(crate) fn renamed_to(key: &str) -> Option<&'static str> {
    contract()
        .renamed
        .iter()
        .find(|(old, _)| old == key)
        .map(|(_, new)| new.as_str())
}

/// The old name of a key larp renamed, if it has one.
pub(crate) fn renamed_from(key: &str) -> Option<&'static str> {
    contract()
        .renamed
        .iter()
        .find(|(_, new)| new == key)
        .map(|(old, _)| old.as_str())
}

/// The memory budgets: never in a file (share.rs `EXCLUDED`, beside the layer's keys).
const EXCLUDED: &[&str] = &["stream_budget", "card_budget"];

/// Whether `key` is machine-specific: by name, or by looking like a folder, a path, a library or
/// a device (share.rs `excluded`).
fn excluded(key: &str) -> bool {
    let k = key.to_ascii_lowercase();
    contract().layer_keys.contains(&k)
        || EXCLUDED.contains(&k.as_str())
        || k.ends_with("_dir")
        || k.ends_with("_id")
        || ["path", "folder", "dll", "device", "guid", "serial"]
            .iter()
            .any(|w| k.contains(w))
}

/// Whether `value` is a path (a drive, a UNC path or a slash; share.rs `looks_like_path`).
fn looks_like_path(value: &str) -> bool {
    value.contains(":\\")
        || value.contains(":/")
        || value.starts_with("\\\\")
        || value.starts_with('/')
        || value.contains('\\')
}

/// One `key = value` of a file, with its section.
#[derive(Debug, PartialEq, Eq)]
struct Line {
    section: String,
    key: String,
    value: String,
}

/// A file's lines, or why it is no settings file (share.rs `parse`).
fn parse(text: &str) -> Result<Vec<Line>, String> {
    let text = text.trim_start_matches('\u{feff}');
    let mut section = String::new();
    let mut lines = Vec::new();
    for raw in text.lines() {
        let t = raw.split([';', '#']).next().unwrap_or("").trim();
        if t.is_empty() {
            continue;
        }
        if let Some(name) = t.strip_prefix('[').and_then(|r| r.strip_suffix(']')) {
            section = name.trim().to_ascii_lowercase();
            continue;
        }
        if let Some((k, v)) = t.split_once('=') {
            lines.push(Line {
                section: section.clone(),
                key: k.trim().to_ascii_lowercase(),
                value: v.trim().to_owned(),
            });
        }
    }
    let header = |key: &str| {
        lines
            .iter()
            .rev()
            .find(|l| l.section == HEADER && l.key == key)
            .map(|l| l.value.as_str())
    };
    let version = header("version")
        .and_then(|v| v.parse::<u32>().ok())
        .filter(|_| header("format").is_none_or(|f| f.eq_ignore_ascii_case(FORMAT)))
        .ok_or_else(|| "not_settings".to_owned())?;
    if version == 0 || version > VERSION {
        return Err("newer".to_owned());
    }
    Ok(lines)
}

/// The value F10 takes for `value` among `values` (its choices' texts): the text itself, any
/// case, one of the title's sizes by its shorthand, or a number one of them is (the number the
/// build has for the choice, `1` for texture detail's `1 level down`; else its text read as one);
/// `Some(None)` for `default`, `None` if it takes none (larp's `settings::parse`).
fn value_for(key: &str, value: &str, values: &[String]) -> Option<Option<String>> {
    if value.eq_ignore_ascii_case("default") {
        return Some(None);
    }
    let alias = match value.to_ascii_lowercase().as_str() {
        "4k" | "2160p" => "3840x2160",
        "1440p" => "2560x1440",
        "1080p" => "1920x1080",
        "936p" => "1664x936",
        "720p" => "1280x720",
        _ => value,
    };
    if let Some(found) = values.iter().find(|v| v.eq_ignore_ascii_case(alias)) {
        return Some(Some(found.clone()));
    }
    let n = value.parse::<f64>().ok()?;
    let numbered = contract()
        .settings
        .iter()
        .find(|o| o.key == key)
        .and_then(|o| o.choices.iter().find(|(_, m)| (m - n).abs() < 1e-4))
        .and_then(|(text, _)| values.iter().find(|v| v.eq_ignore_ascii_case(text)));
    if let Some(found) = numbered {
        return Some(Some(found.clone()));
    }
    values
        .iter()
        .find(|v| v.parse::<f64>().is_ok_and(|m| (m - n).abs() < 1e-4))
        .map(|v| Some(v.clone()))
}

/// A row an import changes: its key and section, the value now and the one it gets (`None`:
/// back to the build's default, its line taken out).
#[derive(Clone, Debug, PartialEq, Eq, Serialize)]
pub(crate) struct Change {
    pub key: String,
    /// The file: `settings` (`settings.ini`), `menu` (`menu_style.ini`), `controls`.
    pub place: &'static str,
    #[serde(skip)]
    pub section: String,
    pub from: Option<String>,
    pub to: Option<String>,
}

/// What an import will do, checked; nothing is written yet.
#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize)]
pub(crate) struct Plan {
    /// The rows whose value changes.
    pub changes: Vec<Change>,
    /// Rows the file sets to what they have already.
    pub same: usize,
    /// Keys left out and why: `machine` (machine-specific), `path`, `value` (not a value it
    /// takes).
    pub skipped: Vec<(String, &'static str)>,
    /// Keys of sections F10's files do not have: nowhere to keep them.
    pub ignored: Vec<String>,
    /// Keys this build does not have (a newer build's), kept in F10's files as written.
    pub kept: Vec<String>,
    /// What something else fixes at the start, so that the file's value waits: the player's own
    /// lines («Ваши параметры»), the launcher's MFG Unlocker, the way the player plays (the mouse
    /// switch is read only with "auto").
    pub fixed: Vec<String>,
    /// The changes a game that runs takes only at its next start (the build's `When::Reset` and
    /// `Start`, the start options it reads at its start, keys it does not have): what an import
    /// while playing says (the game takes the rest at once, build 0.48.33 and newer).
    pub later: Vec<String>,
    /// The game runs now (set by the action).
    pub playing: bool,
    /// Of the changes a game that runs takes at once, the build's untested options (its
    /// `untested` page): given to the game while it plays, one of them ended it (0x7b5799, tinted
    /// see-through shadows, 15 Dec 2026). The window says so for an import while playing.
    pub untested_now: Vec<String>,
    /// The frame generation the file leaves F10 with: (`frame_generator`, `frame_generation`),
    /// `None` for the build's own. The window warns of MVFG above 2x on an RTX 20 or 30.
    pub frames: (Option<String>, Option<String>),
    /// Options the file leaves at `default` that the launcher's own set (the Mode tab: DLSS, frame
    /// generation, texture detail) fills at the next Play, as after an import in F10 itself.
    pub table: Vec<String>,
    /// Options of [`F10_KEEPS`] the file leaves at `default` while F10 has a value: left as F10
    /// has them.
    pub yours: Vec<String>,
    /// Every key of `[settings]` the file sets to a value of its own, kept as imported: the build's
    /// table leaves them at Play. A `default` is not one: F10's export writes `default` for an
    /// option a variable of the start fixed when it was made (the launcher's DLSS, frame
    /// generation, texture detail), and F10's own import leaves such an option to the variable.
    /// Taken as the player's choice (0.8.12 to 0.8.29), it turned DLSS off at the next start: the
    /// picture drawn at full size, half the frames (players, 19 Dec 2026: "20-30 fps, after the
    /// launcher's import 10-18 on the same PC").
    #[serde(skip)]
    pub imported: Vec<String>,
    /// Every line of `[controls]` taken, as the build's import takes it (key, value; `None`: its
    /// line out), in the order the build applies them: the layout, the options, the keys.
    #[serde(skip)]
    pub controls: Vec<(String, Option<String>)>,
}

/// What the launcher has now: F10's three files' values, and the variables (`LARP_X`) that will
/// fix a setting at the start (the player's own lines, the launcher's own).
#[derive(Debug, Default)]
pub(crate) struct Now {
    pub settings: BTreeMap<String, String>,
    pub menu: BTreeMap<String, String>,
    /// `controls.ini`'s text.
    pub controls: String,
    pub fixed_vars: Vec<String>,
}

/// A key of `[menu]` or `[controls]`: lower-case letters, digits, `_`, a letter first.
fn flat_key_ok(key: &str) -> bool {
    (1..=40).contains(&key.len())
        && key.starts_with(|c: char| c.is_ascii_lowercase())
        && key
            .bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_')
}

/// A value kept as written (a key this build does not have): a word, a number, a key's name or
/// a list of them, one short line.
fn flat_value_ok(value: &str) -> bool {
    (1..=80).contains(&value.len())
        && value == value.trim()
        && value
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || b"._+-, %".contains(&b))
}

/// The value a row has in `settings.ini` now (`None`: the build's default).
fn now_of(current: &BTreeMap<String, String>, key: &str) -> Option<String> {
    current
        .get(key)
        .or_else(|| renamed_from(key).and_then(|old| current.get(old)))
        .filter(|v| !v.trim().is_empty() && !v.eq_ignore_ascii_case("default"))
        .cloned()
}

/// On or off as the build's import reads it (share.rs `flag`), written as the build writes it.
fn flag(value: &str) -> Option<&'static str> {
    match value.to_ascii_lowercase().as_str() {
        "1" | "on" | "true" | "yes" => Some("1"),
        "0" | "off" | "false" | "no" => Some("0"),
        _ => None,
    }
}

/// The car camera's alignment as the build reads it (`AutoCenterMode::parse`), as it writes it.
fn auto_center(value: &str) -> Option<&'static str> {
    match value.trim().to_ascii_lowercase().as_str() {
        "auto" | "delay" | "pc" => Some("auto"),
        "0" | "off" | "false" | "no" => Some("0"),
        "1" | "on" | "true" | "yes" => Some("1"),
        _ => None,
    }
}

/// A binding's keys as the build checks and writes them (`clean_binding`): every name one it
/// knows, `none` for none; none when a name is not a key.
fn clean_binding(value: &str) -> Option<String> {
    let t = value.trim();
    if t.eq_ignore_ascii_case("none") || t.eq_ignore_ascii_case("unbound") {
        return Some("none".to_owned());
    }
    // A key the build has no name for is written as its number (`0x07`), as the build does.
    let names: Option<Vec<String>> = t
        .split(',')
        .map(|p| {
            let vk = keymap::larp_vk(p.trim())?;
            Some(keymap::larp_name(vk).unwrap_or_else(|| format!("0x{vk:02X}")))
        })
        .collect();
    names.filter(|n| !n.is_empty()).map(|n| n.join(", "))
}

/// A binding's canonical key and its other names: a control (by its key or one of its other
/// names: the build's import takes the key alone, a file's other name is taken for it) or one of
/// the lines without a row of their own.
fn binding(key: &str) -> Option<(&'static str, Vec<&'static str>)> {
    let c = contract();
    c.controls
        .iter()
        .find(|m| m.key == key || m.aliases.iter().any(|a| a == key))
        .map(|m| {
            (
                m.key.as_str(),
                m.aliases.iter().map(String::as_str).collect(),
            )
        })
        .or_else(|| {
            c.ini_only
                .iter()
                .find(|k| *k == key)
                .map(|k| (k.as_str(), Vec::new()))
        })
}

/// Every line name of `controls.ini` that binds a key (`binding_key_names`).
fn binding_names() -> Vec<&'static str> {
    let c = contract();
    c.controls
        .iter()
        .flat_map(|m| std::iter::once(&m.key).chain(m.aliases.iter()))
        .chain(c.ini_only.iter())
        .map(String::as_str)
        .collect()
}

/// A binding's keys in `entries` now, by the first of its names the file has (the build's order),
/// as the build would write them.
fn binding_now(entries: &BTreeMap<String, String>, key: &str) -> Option<String> {
    let c = contract();
    let names: Vec<&str> = match c.controls.iter().find(|m| m.key == key) {
        Some(m) => m.names.iter().map(String::as_str).collect(),
        None => vec![key],
    };
    names
        .into_iter()
        .find_map(|n| entries.get(n).filter(|v| !v.is_empty()))
        .map(|v| clean_binding(v).unwrap_or_else(|| v.clone()))
}

/// The layout `controls.ini` is now, as the build reads it (`infer_profile`, simplified):
/// `classic` when it names Classic PC (or none) and has no key of its own beside the layout's,
/// `modern` when it names Modern PC and has no key line, else `custom`.
fn profile_now(text: &str) -> &'static str {
    let e = keymap::entries(text);
    let names = binding_names();
    let bound: Vec<&str> = names
        .iter()
        .copied()
        .filter(|n| e.contains_key(*n))
        .collect();
    let classic_keys = || {
        bound.iter().all(|n| {
            contract()
                .classic
                .iter()
                .find(|(k, _)| k == n)
                .is_some_and(|(_, v)| clean_binding(v) == e.get(*n).and_then(|x| clean_binding(x)))
        })
    };
    match e.get("profile").map(|p| p.to_ascii_lowercase()).as_deref() {
        Some("classic") | None if bound.is_empty() || classic_keys() => "classic",
        Some("modern") | Some("default") if bound.is_empty() => "modern",
        _ => "custom",
    }
}

/// A start option kept in F10's own file, by its key.
fn menu_start(key: &str) -> Option<&'static Start> {
    contract().starts.iter().find(|s| {
        s.key == key && s.store == "Menu" && !matches!(key, "panel_shown" | "graphics_preset")
    })
}

/// The value F10's own file keeps for a `[menu]` line (`Some(None)`: no line, the build's own),
/// as the build's import takes it and its menu writes it; `None` when it is not one it takes.
/// The keys it does not have are not here.
fn menu_value(key: &str, value: &str) -> Option<Option<Option<String>>> {
    let c = contract();
    let v = value.to_ascii_lowercase();
    let default = v == "default";
    let out = match key {
        "style" => match v.as_str() {
            "classic" | "new" => Some(Some(v)),
            _ if default => Some(None),
            _ => None,
        },
        "see" => match v.parse::<u8>() {
            Ok(n) if c.sees.contains(&n) => Some(Some(n.to_string())),
            _ if default => Some(None),
            _ => None,
        },
        "text" => match c.texts.iter().position(|t| t.eq_ignore_ascii_case(&v)) {
            // The first size is the build's own: it writes no line for it.
            Some(0) => Some(None),
            Some(i) => Some(Some(c.texts[i].clone())),
            None if default => Some(None),
            None => None,
        },
        "console" => match v.as_str() {
            "series-s" | "series-x" => Some(Some(v)),
            _ if default => Some(None),
            _ => None,
        },
        other => {
            let start = menu_start(other)?;
            match start.values.iter().position(|s| s.eq_ignore_ascii_case(&v)) {
                // As the menu sets it: its own value is no line.
                Some(i) if i == start.default => Some(None),
                Some(i) => Some(Some(start.values[i].clone())),
                None if default => Some(None),
                None => None,
            }
        }
    };
    Some(out)
}

/// What the build makes of a `[menu]` key with `value` in its file (`None`: no line): the value
/// in force, so that a line naming the build's own value is no change.
fn menu_effective(key: &str, value: Option<&str>) -> Option<String> {
    let c = contract();
    match key {
        "style" => Some(
            if value == Some("classic") {
                "classic"
            } else {
                "new"
            }
            .to_owned(),
        ),
        "see" => Some(
            value
                .and_then(|v| v.parse::<u8>().ok())
                .filter(|v| c.sees.contains(v))
                .unwrap_or(SEE_DEFAULT)
                .to_string(),
        ),
        "text" => Some(
            c.texts
                .iter()
                .find(|t| Some(t.as_str()) == value)
                .unwrap_or(&c.texts[0])
                .clone(),
        ),
        "console" => value
            .filter(|v| ["series-s", "series-x"].contains(v))
            .map(str::to_owned),
        other => match menu_start(other) {
            Some(s) => {
                let i = value
                    .and_then(|v| s.values.iter().position(|x| x == v))
                    .unwrap_or(s.default);
                Some(s.values[i].clone())
            }
            None => value.map(str::to_owned),
        },
    }
}

/// How much of the game the new look shows through without a line (larp's `SEE_DEFAULT`).
const SEE_DEFAULT: u8 = 20;

/// Checks a file's text against the build's rows and `settings.ini` now (share.rs `plan`).
#[cfg(test)]
pub(crate) fn plan(
    text: &str,
    rows: &[F10Row],
    current: &BTreeMap<String, String>,
) -> Result<Plan, String> {
    plan_with(
        text,
        rows,
        &Now {
            settings: current.clone(),
            ..Now::default()
        },
    )
}

/// [`plan`] with all three of F10's files and what fixes a setting at the start.
pub(crate) fn plan_with(text: &str, rows: &[F10Row], now: &Now) -> Result<Plan, String> {
    let current = &now.settings;
    let lines = parse(text)?;
    // Of a key written twice the last line counts.
    let mut seen = std::collections::HashSet::new();
    let mut kept: Vec<&Line> = lines
        .iter()
        .rev()
        .filter(|l| seen.insert((l.section.as_str(), l.key.as_str())))
        .collect();
    kept.reverse();
    let fixed_by = |var: &str| now.fixed_vars.iter().any(|v| v.eq_ignore_ascii_case(var));
    let controls_now = keymap::entries(&now.controls);
    let mut plan = Plan::default();
    let mut binds = Vec::new();
    let mut options = Vec::new();
    let mut other = Vec::new();
    let mut profile = None;
    for l in kept {
        if l.section == HEADER {
            continue;
        }
        let name = format!("{}.{}", l.section, l.key);
        if excluded(&l.key) {
            plan.skipped.push((name, "machine"));
            continue;
        }
        if looks_like_path(&l.value) {
            plan.skipped.push((name, "path"));
            continue;
        }
        let change = |plan: &mut Plan,
                      place,
                      section: &str,
                      key: &str,
                      from: Option<String>,
                      to: Option<String>| {
            if from.as_deref().map(str::to_ascii_lowercase)
                == to.as_deref().map(str::to_ascii_lowercase)
            {
                plan.same += 1;
            } else {
                plan.changes.push(Change {
                    key: key.to_owned(),
                    place,
                    section: section.to_owned(),
                    from,
                    to,
                });
            }
        };
        match l.section.as_str() {
            SETTINGS => {
                let key = renamed_to(&l.key).unwrap_or(&l.key);
                let Some((key, section, values, env)) = rows.iter().find(|(k, ..)| k == key) else {
                    // A key this build does not have: kept as written, for a build that has it.
                    if !flat_key_ok(&l.key) || !flat_value_ok(&l.value) {
                        plan.skipped.push((name, "value"));
                        continue;
                    }
                    plan.kept.push(name);
                    change(
                        &mut plan,
                        "settings",
                        KEPT_SECTION,
                        &l.key,
                        current.get(&l.key).cloned(),
                        Some(l.value.clone()),
                    );
                    continue;
                };
                let Some(to) = value_for(key, &l.value, values) else {
                    plan.skipped.push((name, "value"));
                    continue;
                };
                if to.is_none()
                    && F10_KEEPS.contains(&key.as_str())
                    && now_of(current, key).is_some()
                {
                    plan.yours.push(key.clone());
                    plan.same += 1;
                    continue;
                }
                if to.is_some() {
                    plan.imported.push(key.clone());
                } else if super::linko_menu::table_key(key) {
                    plan.table.push(key.clone());
                }
                if env.as_deref().is_some_and(fixed_by) {
                    plan.fixed.push(key.clone());
                }
                change(
                    &mut plan,
                    "settings",
                    section,
                    key,
                    now_of(current, key),
                    to,
                );
            }
            MENU => {
                if !flat_key_ok(&l.key) {
                    plan.skipped.push((name, "value"));
                    continue;
                }
                let from = now.menu.get(&l.key).cloned();
                match menu_value(&l.key, &l.value) {
                    Some(Some(to)) => {
                        if let Some(var) = menu_start(&l.key).and_then(|s| s.first.as_deref()) {
                            if fixed_by(var) {
                                plan.fixed.push(name);
                            }
                        }
                        if menu_effective(&l.key, from.as_deref())
                            == menu_effective(&l.key, to.as_deref())
                        {
                            plan.same += 1;
                        } else {
                            change(&mut plan, "menu", "", &l.key, from, to);
                        }
                    }
                    Some(None) => plan.skipped.push((name, "value")),
                    None if flat_value_ok(&l.value) => {
                        plan.kept.push(name);
                        change(&mut plan, "menu", "", &l.key, from, Some(l.value.clone()));
                    }
                    None => plan.skipped.push((name, "value")),
                }
            }
            CONTROLS => {
                if !flat_key_ok(&l.key) {
                    plan.skipped.push((name, "value"));
                    continue;
                }
                let value = l.value.as_str();
                let taken = match l.key.as_str() {
                    "profile" => match value.to_ascii_lowercase().as_str() {
                        "modern" | "default" => Some(Some("modern".to_owned())),
                        "classic" => Some(Some("classic".to_owned())),
                        "custom" => Some(Some("custom".to_owned())),
                        _ => None,
                    },
                    "enabled" | "invert_y" | "wheel_invert" | "keyboard_driving" => {
                        flag(value).map(|v| Some(v.to_owned()))
                    }
                    "sensitivity" => value
                        .parse::<f32>()
                        .ok()
                        .filter(|v| (contract().sens.0..=contract().sens.1).contains(v))
                        .map(|v| Some(format!("{v:.2}"))),
                    "vehicle_auto_center" => auto_center(value).map(|v| Some(v.to_owned())),
                    key => match binding(key) {
                        Some((id, _))
                            if contract().ini_only.iter().any(|k| k == id)
                                && value.eq_ignore_ascii_case("default") =>
                        {
                            Some(None)
                        }
                        Some(_) => clean_binding(value).map(Some),
                        None => {
                            if !flat_value_ok(value) {
                                plan.skipped.push((name, "value"));
                                continue;
                            }
                            plan.kept.push(name);
                            other.push((l.key.clone(), Some(value.to_owned())));
                            let from = controls_now.get(&l.key).cloned();
                            change(
                                &mut plan,
                                "controls",
                                "",
                                &l.key,
                                from,
                                Some(value.to_owned()),
                            );
                            continue;
                        }
                    },
                };
                let Some(to) = taken else {
                    plan.skipped.push((name, "value"));
                    continue;
                };
                match binding(&l.key) {
                    Some((id, _)) => {
                        let from = binding_now(&controls_now, id);
                        change(&mut plan, "controls", "", id, from, to.clone());
                        binds.push((id.to_owned(), to));
                    }
                    None if l.key == "profile" => profile = to,
                    None => {
                        let from = controls_now
                            .get(&l.key)
                            .or_else(|| {
                                (l.key == "sensitivity")
                                    .then(|| controls_now.get("mouse_sensitivity"))
                                    .flatten()
                            })
                            .map(|v| match l.key.as_str() {
                                "sensitivity" => v
                                    .parse::<f32>()
                                    .map_or_else(|_| v.clone(), |n| format!("{n:.2}")),
                                "vehicle_auto_center" => {
                                    auto_center(v).map_or_else(|| v.clone(), str::to_owned)
                                }
                                "enabled" | "invert_y" | "wheel_invert" | "keyboard_driving" => {
                                    flag(v).map_or_else(|| v.clone(), str::to_owned)
                                }
                                _ => v.clone(),
                            });
                        change(&mut plan, "controls", "", &l.key, from, to.clone());
                        options.push((l.key.clone(), to));
                    }
                }
            }
            _ => plan.ignored.push(name),
        }
    }
    // The layout: a key of the file's own makes it Custom, as in the build's import.
    let layout_to = if binds.is_empty() {
        profile.clone()
    } else {
        Some("custom".to_owned())
    };
    if let Some(to) = layout_to {
        let from = Some(profile_now(&now.controls).to_owned());
        if from.as_deref() == Some(to.as_str()) {
            plan.same += 1;
        } else {
            plan.changes.push(Change {
                key: "profile".to_owned(),
                place: "controls",
                section: String::new(),
                from,
                to: Some(to),
            });
        }
    }
    if let Some(p) = profile {
        plan.controls.push(("profile".to_owned(), Some(p)));
    }
    plan.controls.extend(options);
    plan.controls.extend(binds);
    plan.controls.extend(other);
    // More than one key of settings.ini changed at once: the build takes its untested options of
    // such a batch only at its next start (0.48.33).
    let batch = plan
        .changes
        .iter()
        .filter(|c| c.place == "settings")
        .count()
        > 1;
    plan.later = plan
        .changes
        .iter()
        .filter(|c| !taken_while_playing(c, batch))
        .map(|c| match c.place {
            "settings" => c.key.clone(),
            place => format!("{place}.{}", c.key),
        })
        .collect();
    plan.untested_now = plan
        .changes
        .iter()
        .filter(|c| {
            c.place == "settings" && c.section == "untested" && taken_while_playing(c, batch)
        })
        .map(|c| c.key.clone())
        .collect();
    let frame = |key: &str| {
        plan.changes
            .iter()
            .find(|c| c.place == "settings" && c.key == key)
            .map_or_else(|| now_of(current, key), |c| c.to.clone())
    };
    plan.frames = (frame("frame_generator"), frame("frame_generation"));
    // The mouse's on/off is read only while the way to play is "auto": with the mouse and keys or
    // a gamepad chosen, that choice decides (larp's `controls_mode`; the launcher's table chooses
    // the mouse and keys where F10's file has none).
    if plan.controls.iter().any(|(k, _)| k == "enabled") {
        let way = plan
            .changes
            .iter()
            .find(|c| c.place == "menu" && c.key == "controls")
            .map(|c| c.to.clone())
            .unwrap_or_else(|| now.menu.get("controls").cloned());
        if way.as_deref() != Some("auto") {
            plan.fixed.push("controls.enabled".to_owned());
        }
    }
    Ok(plan)
}

/// Whether a game that runs (build 0.48.33 and newer: it reads F10's files again while it plays)
/// takes a change at once, as the build does when it reads a file again (agreed with the build,
/// 15 Dec 2026, after 0x7b5799): an option of `settings.ini` whose `When` is `now`, of its
/// picture page, or of its untested page when it is the one key changed (`batch`: more than one,
/// and the untested ones wait); `reset` and `start` at the next start (a frame reset in play
/// ended the game; the build applies it at the next start); of its own file the look at once and the start options it applies while playing
/// (`extra::live_now`); the keys and the mouse at once (`mouse::reload_controls`), the car
/// camera's alignment at the next start (its hook is put in at the start). A key the build does
/// not have does nothing now.
fn taken_while_playing(c: &Change, batch: bool) -> bool {
    match c.place {
        "settings" => contract()
            .settings
            .iter()
            .find(|o| o.key == c.key)
            .is_some_and(|o| o.when == "now" && (o.section == "picture" || !batch)),
        "menu" => {
            matches!(
                c.key.as_str(),
                "style"
                    | "see"
                    | "text"
                    | "display_mode"
                    | "ds_trigger_strength"
                    | "ds_lightbar"
                    | "haptics_gain"
            ) || c.key.starts_with("panel_")
        }
        _ => c.key != "vehicle_auto_center" && (c.key == "profile" || contract_control(&c.key)),
    }
}

/// Whether `key` is a line of `controls.ini` the build reads again while playing: a control's or
/// one of the mouse's options.
fn contract_control(key: &str) -> bool {
    binding(key).is_some()
        || matches!(
            key,
            "enabled" | "sensitivity" | "invert_y" | "wheel_invert" | "keyboard_driving"
        )
}

/// The text of an export: F10's own head, a line on the PC it came from (`pc`), every row of the
/// build with its value in `settings.ini` (`default` where it has none) and the keys it keeps
/// there that this build does not have, then F10's own file and the key layout, as F10's own
/// export writes them.
pub(crate) fn export(
    rows: &[F10Row],
    current: &BTreeMap<String, String>,
    menu: &BTreeMap<String, String>,
    controls: &str,
    pc: &str,
) -> String {
    let mut out = String::from(HEAD);
    out.push_str(";\n");
    let pc: String = pc.chars().filter(|c| !c.is_control()).collect();
    out.push_str(&format!("; LinkoArts: {pc}\n\n"));
    out.push_str(&format!(
        "[{HEADER}]\nformat = {FORMAT}\nversion = {VERSION}\n\n[{SETTINGS}]\n"
    ));
    let known: BTreeSet<&str> = rows.iter().map(|(k, ..)| k.as_str()).collect();
    for (key, _, _, _) in rows {
        if excluded(key) {
            continue;
        }
        let value = now_of(current, key).filter(|v| !looks_like_path(v));
        out.push_str(&format!(
            "{key} = {}\n",
            value.as_deref().unwrap_or("default")
        ));
    }
    for (key, value) in current {
        let old = renamed_to(key).is_some_and(|new| known.contains(new));
        if known.contains(key.as_str())
            || old
            || excluded(key)
            || looks_like_path(value)
            || !flat_key_ok(key)
            || !flat_value_ok(value)
        {
            continue;
        }
        out.push_str(&format!("{key} = {value}\n"));
    }
    out.push_str(&format!("\n[{MENU}]\n"));
    for (key, value) in export_menu(menu) {
        out.push_str(&format!("{key} = {value}\n"));
    }
    out.push_str(&format!("\n[{CONTROLS}]\n"));
    for (key, value) in export_controls(controls) {
        out.push_str(&format!("{key} = {value}\n"));
    }
    out
}

/// F10's own file as its export writes it (share.rs `snapshot`): the look, the console when one
/// was chosen, and every start option it keeps with its value now.
fn export_menu(menu: &BTreeMap<String, String>) -> Vec<(String, String)> {
    let c = contract();
    let mut out = vec![
        (
            "style".to_owned(),
            if menu.get("style").map(String::as_str) == Some("classic") {
                "classic"
            } else {
                "new"
            }
            .to_owned(),
        ),
        (
            "see".to_owned(),
            menu.get("see")
                .and_then(|v| v.parse::<u8>().ok())
                .filter(|v| c.sees.contains(v))
                .unwrap_or(SEE_DEFAULT)
                .to_string(),
        ),
        (
            "text".to_owned(),
            c.texts
                .iter()
                .find(|t| menu.get("text") == Some(*t))
                .unwrap_or(&c.texts[0])
                .clone(),
        ),
    ];
    if let Some(console) = menu
        .get("console")
        .filter(|v| ["series-s", "series-x"].contains(&v.as_str()))
    {
        out.push(("console".to_owned(), console.clone()));
    }
    for start in &c.starts {
        if menu_start(&start.key).is_none() || excluded(&start.key) {
            continue;
        }
        let i = menu
            .get(&start.key)
            .and_then(|v| start.values.iter().position(|s| s == v))
            .unwrap_or(start.default);
        out.push((start.key.clone(), start.values[i].clone()));
    }
    out
}

/// The key layout as F10's export writes it: the layout, the mouse's options, and a layout of the
/// player's own key by key.
fn export_controls(text: &str) -> Vec<(String, String)> {
    let e = keymap::entries(text);
    let layout = profile_now(text);
    let on = |key: &str, default: &str| {
        e.get(key)
            .and_then(|v| flag(v))
            .unwrap_or(default)
            .to_owned()
    };
    let mut out = vec![
        ("profile".to_owned(), layout.to_owned()),
        ("enabled".to_owned(), on("enabled", "1")),
        (
            "sensitivity".to_owned(),
            format!(
                "{:.2}",
                e.get("sensitivity")
                    .or_else(|| e.get("mouse_sensitivity"))
                    .and_then(|v| v.parse::<f32>().ok())
                    .filter(|v| v.is_finite() && *v >= 0.01)
                    .unwrap_or(1.0)
            ),
        ),
        ("invert_y".to_owned(), on("invert_y", "0")),
        ("wheel_invert".to_owned(), on("wheel_invert", "0")),
        (
            "vehicle_auto_center".to_owned(),
            e.get("vehicle_auto_center")
                .and_then(|v| auto_center(v))
                .unwrap_or("1")
                .to_owned(),
        ),
        (
            "keyboard_driving".to_owned(),
            on(
                "keyboard_driving",
                if layout == "classic" { "1" } else { "0" },
            ),
        ),
    ];
    if layout == "custom" {
        let c = contract();
        for m in &c.controls {
            let text = binding_now(&e, &m.key)
                .unwrap_or_else(|| clean_binding(&m.default).unwrap_or_else(|| m.default.clone()));
            out.push((m.key.clone(), text));
        }
        for key in &c.ini_only {
            out.push((
                key.clone(),
                binding_now(&e, key).unwrap_or_else(|| "default".to_owned()),
            ));
        }
    }
    out
}

/// The variables of a start a report names: the build's (`LARP_`) and the runner's (`VICTORY_`).
/// None that is a folder, a file or a sign-in, nor any value that looks like a path: a report never
/// carries the player's folders or user name.
fn report_var(name: &str, value: &str) -> bool {
    let n = name.to_ascii_uppercase();
    (n.starts_with("LARP_") || n.starts_with("VICTORY_"))
        && ![
            "DIR",
            "PATH",
            "FILE",
            "INI",
            "EXE",
            "TOKEN",
            "USER",
            "ACCOUNT",
            "PASSWORD",
            "SECRET",
            "NAME",
            "PROFILE_ID",
        ]
        .iter()
        .any(|w| n.contains(w))
        && !looks_like_path(value)
        && flat_value_ok(value)
}

/// Joins `key=value` pairs into one line of a report, under `title`; `none` when there are none.
fn report_line(title: &str, pairs: &[(String, String)]) -> String {
    if pairs.is_empty() {
        return format!("{title}: none");
    }
    let list: Vec<String> = pairs.iter().map(|(k, v)| format!("{k}={v}")).collect();
    format!("{title}: {}", list.join(", "))
}

/// What a start plays at, in a few lines for the reports (session log and crash), the owner's word
/// of 19 Dec 2026: "collect their controls and settings: what they play at". The start's variables
/// (the launcher's Mode tab and the player's own lines: upscaler, frame generation, resolution,
/// frame limit, memory), the options F10's `settings.ini` sets (a `default` is none), F10's start
/// options that differ from the build's (how the player plays: `controls`, `prompts`, the memory
/// budgets), the key layout and only the keys changed from it. Nothing that is a folder, a path,
/// a device's name or a sign-in.
pub(crate) fn report_lines(
    settings: &str,
    menu: &str,
    controls: &str,
    vars: &[(String, String)],
) -> Vec<String> {
    let c = contract();
    let mut out = Vec::new();
    // The start's own variables, sorted, each once (the last one counts, as in a start).
    let mut start: BTreeMap<String, String> = BTreeMap::new();
    for (name, value) in vars {
        if report_var(name, value) {
            start.insert(name.clone(), value.clone());
        }
    }
    out.push(report_line(
        "Start variables",
        &start.into_iter().collect::<Vec<_>>(),
    ));
    // settings.ini: the build's options in its order, then the keys it does not know.
    let current = super::linko_menu::ini_values(settings);
    let known: BTreeSet<&str> = c.settings.iter().map(|o| o.key.as_str()).collect();
    let skip = |key: &str, value: &str| {
        let k = key.to_ascii_lowercase();
        c.layer_keys.contains(&k)
            || k.ends_with("_dir")
            || k.ends_with("_id")
            || [
                "path", "folder", "dll", "device", "guid", "serial", "token", "user",
            ]
            .iter()
            .any(|w| k.contains(w))
            || looks_like_path(value)
            || !flat_value_ok(value)
    };
    let mut set: Vec<(String, String)> = c
        .settings
        .iter()
        .filter_map(|o| {
            now_of(&current, &o.key)
                .filter(|v| !skip(&o.key, v))
                .map(|v| (o.key.clone(), v))
        })
        .collect();
    for (key, value) in &current {
        let old = renamed_to(key).is_some_and(|new| known.contains(new));
        if known.contains(key.as_str())
            || old
            || !flat_key_ok(key)
            || value.trim().is_empty()
            || value.eq_ignore_ascii_case("default")
            || skip(key, value)
        {
            continue;
        }
        set.push((key.clone(), value.clone()));
    }
    out.push(report_line("F10 settings (set in settings.ini)", &set));
    // F10's own file: the look, and each start option that is not the build's default.
    let menu = super::linko_menu::menu_style_values(menu);
    let mut options: Vec<(String, String)> = Vec::new();
    if menu.get("style").map(String::as_str) == Some("classic") {
        options.push(("style".to_owned(), "classic".to_owned()));
    }
    for start in c.starts.iter().filter(|s| s.store == "Menu") {
        if let Some(v) = menu
            .get(&start.key)
            .filter(|v| start.values.iter().any(|x| x == *v))
        {
            if *v != start.values[start.default] {
                options.push((start.key.clone(), v.clone()));
            }
        }
    }
    out.push(report_line("F10 options (changed)", &options));
    // How the player plays: the device F10 is set for (`auto`: the game follows the last input),
    // the layout, the mouse, and only the keys changed from the layout's.
    let device = menu
        .get("controls")
        .filter(|v| ["auto", "mnk", "pad"].contains(&v.as_str()))
        .map_or("auto", String::as_str);
    let device = match device {
        "mnk" => "keyboard and mouse",
        "pad" => "gamepad",
        _ => "auto (the last input used)",
    };
    let general = export_controls(controls);
    let layout = profile_now(controls);
    let mut mouse: Vec<(String, String)> = general
        .iter()
        .filter(|(k, _)| {
            matches!(
                k.as_str(),
                "enabled"
                    | "sensitivity"
                    | "invert_y"
                    | "wheel_invert"
                    | "vehicle_auto_center"
                    | "keyboard_driving"
            )
        })
        .cloned()
        .collect();
    mouse.insert(0, ("layout".to_owned(), layout.to_owned()));
    out.push(format!(
        "{} (device: {device})",
        report_line("Controls", &mouse)
    ));
    let mut changed: Vec<(String, String)> = Vec::new();
    if layout == "custom" {
        let e = keymap::entries(controls);
        for m in &c.controls {
            let Some(now) = binding_now(&e, &m.key) else {
                continue;
            };
            let built_in = clean_binding(&m.default).unwrap_or_else(|| m.default.clone());
            if now != built_in {
                changed.push((m.key.clone(), now));
            }
        }
        for key in &c.ini_only {
            if let Some(now) = binding_now(&e, key) {
                changed.push((key.clone(), now));
            }
        }
    }
    out.push(report_line("Keys changed from the layout", &changed));
    out
}

/// The line on the PC an export came from: the card and its memory, the processor and the
/// memory, as the launcher read them; no paths, no names of the player's devices.
pub(crate) fn pc_line(system: &crate::system::SystemInfo, build: Option<&str>) -> String {
    let gb = |v: Option<f64>| v.map(|v| format!(" {:.0} GB", v.round()));
    let gpu = system
        .gpus
        .iter()
        .max_by(|a, b| {
            a.vram_gb
                .unwrap_or(0.0)
                .total_cmp(&b.vram_gb.unwrap_or(0.0))
        })
        .map(|g| format!("{}{}", g.name.trim(), gb(g.vram_gb).unwrap_or_default()));
    let mut parts: Vec<String> = Vec::new();
    parts.extend(gpu);
    parts.extend(system.cpu.as_deref().map(|c| c.trim().to_owned()));
    let mut line = parts.join(" + ");
    if let Some(ram) = system.ram_gb {
        line.push_str(&format!(", {:.0} GB RAM", ram.round()));
    }
    let made = match build {
        Some(build) => format!(
            "from LinkoArts Launcher {} and build {build}",
            env!("CARGO_PKG_VERSION")
        ),
        None => format!("from LinkoArts Launcher {}", env!("CARGO_PKG_VERSION")),
    };
    if line.is_empty() {
        format!("exported {made}.")
    } else {
        format!("{line}; exported {made}.")
    }
}

/// Writes a plan into F10's three files, at once: from the next start (the build reads them at
/// the game's start). The file itself is kept beside them (`linkoarts-last-import.ini`), so
/// nothing of it is lost.
pub(crate) fn apply(plan: &Plan, text: &str) -> Result<(), String> {
    let settings = super::linko::larp_settings_file();
    let menu = super::linko::larp_menu_style_file();
    let controls = super::linko::larp_controls_file();
    let read = |p: &Path| std::fs::read_to_string(p).unwrap_or_default();
    let (s, m, c) = applied_texts(plan, &read(&settings), &read(&menu), &read(&controls));
    super::linko_menu::write_ini(&settings, &s)?;
    if plan.changes.iter().any(|c| c.place == "menu") {
        super::linko_menu::write_ini(&menu, &m)?;
    }
    if plan.changes.iter().any(|c| c.place == "controls") {
        super::keymap::keep_copy(&controls)?;
        super::linko_menu::write_ini(&controls, &c)?;
    }
    let _ = std::fs::write(settings.with_file_name("linkoarts-last-import.ini"), text);
    super::linko_menu::set_imported_keys(&plan.imported.iter().cloned().collect())
}

/// `controls.ini` without the lines of `names` (any case; comments and the rest stay), as the
/// build's `remove_ini_keys`.
fn without_keys(text: &str, names: &[&str]) -> String {
    let eol = if text.contains("\r\n") { "\r\n" } else { "\n" };
    let mut out = String::new();
    for raw in text.trim_start_matches('\u{feff}').lines() {
        let code = raw.split([';', '#']).next().unwrap_or("").trim();
        let drop = !code.is_empty()
            && !code.starts_with('[')
            && code
                .split_once('=')
                .is_some_and(|(k, _)| names.iter().any(|n| k.trim().eq_ignore_ascii_case(n)));
        if !drop {
            out.push_str(raw);
            out.push_str(eol);
        }
    }
    out
}

/// `controls.ini` with an import's lines in, the way the build's import puts them
/// (`import_controls`): a layout other than Custom replaces every key with its own first, the
/// options next, then the file's keys, which make the layout Custom.
fn controls_applied(text: &str, lines: &[(String, Option<String>)]) -> String {
    let mut c = text.to_owned();
    let mut keys = false;
    for (key, value) in lines {
        match (key.as_str(), value.as_deref()) {
            ("profile", Some(p)) => {
                if p != "custom" {
                    c = without_keys(&c, &binding_names());
                    if p == "classic" {
                        for (k, v) in &contract().classic {
                            c = keymap::upsert(&c, k, &[], v);
                        }
                    }
                }
                c = keymap::upsert(&c, "profile", &[], p);
            }
            ("sensitivity", Some(v)) => {
                c = keymap::upsert(&c, "sensitivity", &["mouse_sensitivity"], v)
            }
            (key, value) => match binding(key) {
                Some((id, aliases)) => {
                    keys = true;
                    c = match value {
                        Some(v) => keymap::upsert(&c, id, &aliases, v),
                        None => {
                            let names: Vec<&str> = std::iter::once(id).chain(aliases).collect();
                            without_keys(&c, &names)
                        }
                    };
                }
                None => {
                    if let Some(v) = value {
                        c = keymap::upsert(&c, key, &[], v);
                    }
                }
            },
        }
    }
    if keys {
        c = keymap::upsert(&c, "profile", &[], "custom");
    }
    c
}

/// F10's three files' texts with a plan's changes in: `settings.ini` (a `default` written as F10
/// writes one), `menu_style.ini`, `controls.ini`.
pub(crate) fn applied_texts(
    plan: &Plan,
    settings: &str,
    menu: &str,
    controls: &str,
) -> (String, String, String) {
    use super::linko_menu::{flat_with, ini_values, ini_with, ini_without};
    let mut s = settings.to_owned();
    let mut m = menu.to_owned();
    for ch in &plan.changes {
        match ch.place {
            "menu" => m = flat_with(&m, &ch.key, ch.to.as_deref()),
            "controls" => {}
            _ => {
                // A line under the key's old name would say the setting twice.
                if let Some(old) = renamed_from(&ch.key) {
                    if ini_values(&s).contains_key(old) {
                        s = ini_without(&s, &[old]);
                    }
                }
                s = ini_with(
                    &s,
                    &ch.section,
                    &ch.key,
                    Some(ch.to.as_deref().unwrap_or("default")),
                );
            }
        }
    }
    let c = controls_applied(controls, &plan.controls);
    (s, m, c)
}

/// A file the player picked, as text (at most [`MAX_BYTES`]).
pub(crate) fn read_file(path: &Path) -> Result<String, String> {
    let size = std::fs::metadata(path)
        .map_err(|e| format!("cannot read {}: {e}", path.display()))?
        .len();
    if size > MAX_BYTES {
        return Err("not_settings".to_owned());
    }
    let bytes = std::fs::read(path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
    String::from_utf8(bytes).map_err(|_| "not_settings".to_owned())
}

#[cfg(test)]
#[path = "linko_share_tests.rs"]
mod tests;
