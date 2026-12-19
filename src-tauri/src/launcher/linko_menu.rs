//! LinkoArts build's F1 menu in the launcher: its settings in the Mode tab, its restarts, and
//! NVIDIA's shader heap for the build's runner.
//!
//! - The settings are the menu's own rows as the build's runner lists them
//!   (`LinkoArts-VI.exe menu-items`, build 0.22 and newer), in the window's language. What each
//!   is set to comes from the same file F1 saves in ([`linko::menu_file`]), over what the build's
//!   launch table sets; a change in the window is written to that file the way F1 writes it, so
//!   the game's menu and the window always show one value.
//! - The menu's SAVE AND RESTART, PRELOAD SHADERS and CLEAR SHADER CACHE end the game and leave
//!   a word in [`restart_file`]; Play starts the game again after doing what it asks
//!   (`launcher::play_with_restarts`).
//! - NVIDIA's shader heap: `LinkoArts-VI.exe nv-profile` writes a driver profile for the runner
//!   (an administrator prompt), `--status` reads it.
//!
//! Running the runner takes the time Windows gives a large program to start: it is done on a
//! thread of its own, and the window asks again until the answer is there.

use std::collections::BTreeSet;

use super::linko;
use super::*;
use serde_json::{json, Value};
use std::collections::BTreeMap;
use std::sync::Mutex;

/// The file the F1 menu leaves its restart word in (`play`, `preload`, `clear`).
pub(crate) fn restart_file() -> PathBuf {
    project_state(linko::REPO).join("f1-restart.txt")
}

/// What the F1 menu asked the launcher to do before the game starts again.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum Restart {
    Play,
    /// Prepare every shader first.
    Preload,
    /// Delete the shaders and pipelines made so far first.
    Clear,
}

impl Restart {
    fn parse(word: &str) -> Option<Restart> {
        match word.trim() {
            "play" => Some(Restart::Play),
            "preload" => Some(Restart::Preload),
            "clear" => Some(Restart::Clear),
            _ => None,
        }
    }
}

/// The restart the F1 menu asked for, taken (the file is removed).
pub(crate) fn take_restart() -> Option<Restart> {
    let file = restart_file();
    let word = std::fs::read_to_string(&file).ok()?;
    let _ = std::fs::remove_file(&file);
    Restart::parse(&word)
}

/// A restart word left from before is not acted on.
pub(crate) fn forget_restart() {
    let _ = std::fs::remove_file(restart_file());
}

/// The answer of a run of the runner, kept for the window.
#[derive(Default)]
struct Kept {
    /// What it was run for (the runner, its time, the language).
    key: String,
    busy: bool,
    value: Option<Value>,
}

static ITEMS: Mutex<Kept> = Mutex::new(Kept {
    key: String::new(),
    busy: false,
    value: None,
});

/// The runner's time of change, so that a new build is asked again.
fn runner_key(exe: &Path) -> String {
    let time = std::fs::metadata(exe)
        .and_then(|meta| meta.modified())
        .ok()
        .and_then(|time| time.duration_since(std::time::UNIX_EPOCH).ok())
        .map_or(0, |since| since.as_secs());
    format!("{}|{time}", exe.display())
}

/// Runs the runner with `args` (no window); its output, or why there is none.
fn run_runner(exe: &Path, args: &[&str], env: &[(&str, &str)]) -> Result<String, String> {
    let mut command = std::process::Command::new(exe);
    command.args(args);
    for (name, value) in env {
        command.env(name, value);
    }
    if let Some(folder) = exe.parent() {
        command.current_dir(folder);
    }
    hide_window(&mut command);
    let output = command.output().map_err(|e| e.to_string())?;
    if !output.status.success() {
        return Err(String::from_utf8_lossy(&output.stderr).trim().to_owned());
    }
    Ok(String::from_utf8_lossy(&output.stdout).into_owned())
}

/// The F1 menu's rows in `language` (`ru`, `en`): `{"state": "ready", "items": [...]}`, or a
/// state the window explains: `loading`, `not_installed`, `old_build` (a build before 0.22,
/// which cannot list them).
fn items(language: &str) -> Value {
    let exe = linko::runner_exe();
    if !exe.is_file() {
        return json!({ "state": "not_installed" });
    }
    let key = format!("{}|{language}", runner_key(&exe));
    let mut kept = ITEMS.lock().unwrap();
    if kept.key == key {
        if let Some(value) = &kept.value {
            return value.clone();
        }
        if kept.busy {
            return json!({ "state": "loading" });
        }
    }
    kept.key = key.clone();
    kept.busy = true;
    kept.value = None;
    drop(kept);
    let language = language.to_owned();
    std::thread::spawn(move || {
        let value = match run_runner(
            &exe,
            &["menu-items"],
            &[("DARNER_MENU_LANGUAGE", &language)],
        ) {
            Ok(text) => match serde_json::from_str::<Value>(text.trim()) {
                Ok(Value::Object(mut list)) if list.get("items").is_some_and(Value::is_array) => {
                    list.insert("state".into(), json!("ready"));
                    Value::Object(list)
                }
                _ => json!({ "state": "old_build" }),
            },
            // A runner before 0.22 has no such command and says so.
            Err(_) => json!({ "state": "old_build" }),
        };
        let mut kept = ITEMS.lock().unwrap();
        if kept.key == key {
            kept.busy = false;
            kept.value = Some(value);
        }
    });
    json!({ "state": "loading" })
}

/// A name of the F1 menu's file under the name the runner's rows have (`DARNER_`).
fn row_name(name: &str) -> String {
    match name.trim().strip_prefix("VICTORY_") {
        Some(rest) => format!("DARNER_{rest}"),
        None => name.trim().to_owned(),
    }
}

/// The F1 menu file's lines (last of a name wins), under the rows' names.
fn file_lines(text: &str) -> BTreeMap<String, String> {
    text.lines()
        .filter(|line| !line.trim_start().starts_with('#'))
        .filter_map(|line| line.split_once('='))
        .map(|(name, value)| (row_name(name), value.trim().to_owned()))
        .filter(|(name, _)| name.starts_with("DARNER_"))
        .collect()
}

/// Whether the window lists a row: the launcher's own choices (DLSS, frame generation, the cap,
/// the panel, the mouse, the folders) are in the Mode tab already, set by the launcher.
fn listed(var: &str) -> bool {
    let old = match var.strip_prefix("DARNER_") {
        Some(rest) => format!("VICTORY_{rest}"),
        None => return false,
    };
    !linko::menu_is_launchers(&old)
}

/// The F1 settings for the Mode tab: the rows (those the launcher does not set itself), and for
/// each what the next start gives it and from where: `options` (the player's own lines in
/// Launch options, which win), `f1` (the menu's file), `build` (the launch table), `default`.
pub(crate) fn view(language: &str, mode: &linko::Mode, card: &linko::Card, extra: &str) -> Value {
    let mut list = items(language);
    if is_ini(&list) {
        return ini_view(list, mode, card, extra);
    }
    let Some(rows) = list.get_mut("items").and_then(Value::as_array_mut) else {
        return list;
    };
    rows.retain(|row| row.get("var").and_then(Value::as_str).is_some_and(listed));
    let file = file_lines(&std::fs::read_to_string(linko::menu_file()).unwrap_or_default());
    let table: BTreeMap<String, String> = linko::table_settings(mode, card)
        .into_iter()
        .map(|(name, value)| (row_name(&name), value))
        .collect();
    let own: BTreeMap<String, String> = extra
        .lines()
        .filter_map(|line| line.split_once('='))
        .map(|(name, value)| (row_name(name), value.trim().to_owned()))
        .collect();
    let mut values = serde_json::Map::new();
    for row in rows.iter() {
        let Some(var) = row.get("var").and_then(Value::as_str) else {
            continue;
        };
        let (value, from) = if let Some(value) = own.get(var) {
            (value.clone(), "options")
        } else if let Some(value) = file.get(var) {
            (value.clone(), "f1")
        } else if let Some(value) = table.get(var) {
            (value.clone(), "build")
        } else {
            (String::new(), "default")
        };
        values.insert(var.to_owned(), json!({ "value": value, "from": from }));
    }
    list["values"] = Value::Object(values);
    list
}

/// The F1 menu file's text with `var` set to `value` (`None`: its line taken out, so the build's
/// own value applies again), as the menu writes it: every other line kept in its place, a changed
/// row's line moved to the end, an empty value kept as "unset".
fn merged(previous: &str, var: &str, value: Option<&str>) -> String {
    let mut kept: Vec<(String, String)> = previous
        .lines()
        .filter(|line| !line.trim_start().starts_with('#'))
        .filter_map(|line| line.split_once('='))
        .map(|(name, value)| (row_name(name), value.trim().to_owned()))
        .filter(|(name, _)| name.starts_with("DARNER_") && name != var)
        .collect();
    if let Some(value) = value {
        kept.push((var.to_owned(), value.to_owned()));
    }
    let mut text = String::from(
        "# Saved by the F1 menu; applied over the play settings at every start (an empty value: unset).\r\n",
    );
    for (name, value) in &kept {
        text.push_str(&format!("{name}={value}\r\n"));
    }
    text
}

/// Sets one F1 row in the menu's file (`value` None: back to the build's own).
pub(crate) fn set(var: &str, value: Option<&str>) -> Result<(), String> {
    if let Some(rows) = ini_rows() {
        return ini_set(&rows, var, value);
    }
    if !var.starts_with("DARNER_")
        || !var
            .bytes()
            .all(|byte| byte.is_ascii_uppercase() || byte.is_ascii_digit() || byte == b'_')
        || !listed(var)
    {
        return Err(format!(
            "{var} is not a setting of the F1 menu the launcher changes."
        ));
    }
    if value.is_some_and(|value| value.contains(['\r', '\n'])) {
        return Err("A value is one line.".into());
    }
    let file = linko::menu_file();
    let previous = std::fs::read_to_string(&file).unwrap_or_default();
    if let Some(folder) = file.parent() {
        std::fs::create_dir_all(folder).map_err(|e| e.to_string())?;
    }
    std::fs::write(&file, merged(&previous, var, value)).map_err(|e| e.to_string())
}

/// Takes every setting changed in F1 back to the build's own (the menu's RESET): the file keeps
/// nothing but its heading.
pub(crate) fn reset() -> Result<(), String> {
    forget_import();
    if let Some(rows) = ini_rows() {
        let file = linko::larp_settings_file();
        let text = std::fs::read_to_string(&file).unwrap_or_default();
        let keys: Vec<&str> = rows.iter().map(|(key, _)| key.as_str()).collect();
        return write_ini(&file, &ini_without(&text, &keys));
    }
    let file = linko::menu_file();
    let previous = std::fs::read_to_string(&file).unwrap_or_default();
    let kept: Vec<(String, String)> = file_lines(&previous)
        .into_iter()
        .filter(|(name, _)| !listed(name))
        .collect();
    let mut text = merged("", "DARNER_", None);
    for (name, value) in kept {
        text.push_str(&format!("{name}={value}\r\n"));
    }
    std::fs::write(&file, text).map_err(|e| e.to_string())
}

/// Whether a runner's list is of a build on larp: its rows are keys of `settings.ini`.
fn is_ini(list: &Value) -> bool {
    list.get("format").and_then(Value::as_str) == Some("larp-ini")
}

/// The rows of the list last read, as (key, section), when it is a build on larp.
fn ini_rows() -> Option<Vec<(String, String)>> {
    let kept = ITEMS.lock().unwrap();
    let list = kept.value.as_ref()?;
    if !is_ini(list) {
        return None;
    }
    Some(
        list.get("items")?
            .as_array()?
            .iter()
            .filter_map(|row| {
                Some((
                    row.get("var")?.as_str()?.to_owned(),
                    row.get("section")?.as_str()?.to_owned(),
                ))
            })
            .collect(),
    )
}

/// A line of an ini as `key = value` (comments, sections and blank lines: none).
fn ini_entry(line: &str) -> Option<(&str, &str)> {
    let line = line.trim();
    if line.is_empty() || line.starts_with([';', '#', '[']) {
        return None;
    }
    let (key, value) = line.split_once('=')?;
    let value = value.split([';', '#']).next().unwrap_or("").trim();
    Some((key.trim(), value))
}

/// The values of an ini by key (the last of a key wins).
pub(crate) fn ini_values(text: &str) -> BTreeMap<String, String> {
    text.trim_start_matches('\u{feff}')
        .lines()
        .filter_map(ini_entry)
        .map(|(key, value)| (key.to_owned(), value.to_owned()))
        .collect()
}

/// The ini without the lines of `keys`; every other line kept.
pub(crate) fn ini_without(text: &str, keys: &[&str]) -> String {
    let mut out = String::new();
    for line in text.trim_start_matches('\u{feff}').lines() {
        if ini_entry(line).is_some_and(|(key, _)| keys.contains(&key)) {
            continue;
        }
        out.push_str(line);
        out.push_str("\r\n");
    }
    out
}

/// The ini with `key` set to `value` under `[section]`, where the build reads it: of a key written
/// more than once the build takes the last line (larp's `settings::load`, and F10 changes that
/// one), so the last line is changed in place and the others are taken out; a key the file does
/// not have goes at the end of its section (the section made when there is none). `None` takes
/// every line of it out.
pub(crate) fn ini_with(text: &str, section: &str, key: &str, value: Option<&str>) -> String {
    let Some(value) = value else {
        return ini_without(text, &[key]);
    };
    let lines: Vec<&str> = text.trim_start_matches('\u{feff}').lines().collect();
    let is_key = |line: &str| ini_entry(line).is_some_and(|(k, _)| k == key);
    let last = lines.iter().rposition(|line| is_key(line));
    let mut out: Vec<String> = Vec::with_capacity(lines.len() + 2);
    for (i, line) in lines.iter().enumerate() {
        if Some(i) == last {
            out.push(format!("{key} = {value}"));
        } else if !is_key(line) {
            out.push((*line).to_owned());
        }
    }
    if last.is_none() {
        let header = format!("[{section}]");
        match out
            .iter()
            .position(|line| line.trim().eq_ignore_ascii_case(&header))
        {
            Some(at) => {
                let mut end = out[at + 1..]
                    .iter()
                    .position(|line| line.trim_start().starts_with('['))
                    .map_or(out.len(), |n| at + 1 + n);
                while end > at + 1 && out[end - 1].trim().is_empty() {
                    end -= 1;
                }
                out.insert(end, format!("{key} = {value}"));
            }
            None => {
                if out.last().is_some_and(|line| !line.trim().is_empty()) {
                    out.push(String::new());
                }
                out.push(header);
                out.push(format!("{key} = {value}"));
            }
        }
    }
    let mut text = out.join("\r\n");
    text.push_str("\r\n");
    text
}

/// Writes one of F10's files (or a mod's settings) atomically, as the game writes them: the game
/// never reads half a file, and a change it reads again while it plays is whole (`f10_sync`).
pub(crate) fn write_ini(file: &Path, text: &str) -> Result<(), String> {
    super::f10_sync::write_atomic(file, text.as_bytes())
}

/// The other name of a key larp renamed (larp's `RENAMED_KEYS`, as the build dumped them,
/// `linko_share::contract`): larp main after v1.2.6-rc.2 (build 0.36) calls `lod_scale`
/// `object_detail_distance`, and later builds renamed the texture distances. The Mode tab's sets
/// name a key one way; a build lists it the other way when it is older or newer.
fn other_name(key: &str) -> Option<&'static str> {
    super::linko_share::renamed_to(key).or_else(|| super::linko_share::renamed_from(key))
}

/// The row of `key` in a build's list, as (key, section): under its own name or, for a key larp
/// renamed, under the name this build lists.
fn ini_row<'a>(rows: &'a [(String, String)], key: &str) -> Option<&'a (String, String)> {
    rows.iter().find(|(k, _)| k == key).or_else(|| {
        let other = other_name(key)?;
        rows.iter().find(|(k, _)| k == other)
    })
}

/// Sets one row of a build on larp in its `settings.ini` (`None`: back to its default).
fn ini_set(rows: &[(String, String)], key: &str, value: Option<&str>) -> Result<(), String> {
    let Some((key, section)) = ini_row(rows, key) else {
        return Err(format!("{key} is not a setting of the build's menu."));
    };
    if value.is_some_and(|value| value.contains(['\r', '\n', ';', '#'])) {
        return Err("A value is one line, without ; or #.".into());
    }
    let file = linko::larp_settings_file();
    let mut text = std::fs::read_to_string(&file).unwrap_or_default();
    // A line under the key's other name (from an older build) would say the setting twice.
    if let Some(other) = other_name(key) {
        if ini_values(&text).contains_key(other) {
            text = ini_without(&text, &[other]);
        }
    }
    let value = value.filter(|value| !value.trim().is_empty());
    write_ini(&file, &ini_with(&text, section, key, value))
}

/// A row of F10 as the launcher writes it: key, section, the values it takes, and the variable
/// that would fix it (`LARP_...`), if one does.
pub(crate) type F10Row = (String, String, Vec<String>, Option<String>);

/// The rows of a build on larp with the values each takes (its `values[].value`) and its
/// variable: from the list the window read, else asked of the runner now. None for a build
/// before larp or one that cannot list them.
pub(crate) fn larp_rows_with_values() -> Option<Vec<F10Row>> {
    static ASKED: Mutex<Option<(String, Value)>> = Mutex::new(None);
    let cached = ITEMS.lock().unwrap().value.clone();
    let list = match cached {
        Some(list) if is_ini(&list) => list,
        _ => {
            // Asked of the runner once for each runner (the start asks more than once).
            let exe = linko::runner_exe();
            let key = runner_key(&exe);
            let mut asked = ASKED.lock().unwrap();
            match asked.as_ref() {
                Some((k, list)) if *k == key => list.clone(),
                _ => {
                    let text = run_runner(&exe, &["menu-items"], &[("DARNER_MENU_LANGUAGE", "en")])
                        .ok()?;
                    let list = serde_json::from_str::<Value>(text.trim()).ok()?;
                    *asked = Some((key, list.clone()));
                    list
                }
            }
        }
    };
    if !is_ini(&list) {
        return None;
    }
    Some(
        list.get("items")?
            .as_array()?
            .iter()
            .filter_map(|row| {
                let values = row
                    .get("values")?
                    .as_array()?
                    .iter()
                    .filter_map(|v| v.get("value")?.as_str().map(str::to_owned))
                    .filter(|v| !v.is_empty())
                    .collect();
                Some((
                    row.get("var")?.as_str()?.to_owned(),
                    row.get("section")?.as_str()?.to_owned(),
                    values,
                    row.get("env").and_then(Value::as_str).map(str::to_owned),
                ))
            })
            .collect(),
    )
}

/// The variables (`LARP_X`) that fix one of F10's settings or start options of a build on larp,
/// so that neither F10 nor its file changes it: a row's own, and the start options' (the build's
/// contract). None for a build before larp.
pub(crate) fn larp_fixing_vars() -> Option<BTreeSet<String>> {
    let rows = larp_rows_with_values()?;
    let mut vars: BTreeSet<String> = rows.into_iter().filter_map(|(.., env)| env).collect();
    vars.extend(
        super::linko_share::contract()
            .starts
            .iter()
            .filter(|s| s.store == "Menu")
            .filter_map(|s| s.first.clone())
            .filter(|f| f.starts_with("LARP_")),
    );
    Some(vars)
}

/// The value F10 writes for a switch's value of the launch table: one of the row's own values
/// (by its text, any case), or for the upscaler's render size a number as larp's own sizes
/// name it (0.58 is `balanced`). None when F10 has no such value: the switch then stays a
/// variable of the start, as before.
fn ini_value_for(key: &str, table_value: &str, values: &[String]) -> Option<String> {
    let wanted = table_value.trim();
    if let Some(found) = values.iter().find(|v| v.eq_ignore_ascii_case(wanted)) {
        return Some(found.clone());
    }
    // Numbers the table may use where F10 has words: `3` for frame generation's `3x`, `1` for
    // the texture detail one level down.
    let named = match (key, wanted) {
        ("frame_generation", n) if n.parse::<u8>().is_ok() => Some(format!("{n}x")),
        ("texture_detail", "0") => Some("full".to_owned()),
        ("texture_detail", "1") => Some("1 level down".to_owned()),
        ("texture_detail", "2") => Some("2 levels down".to_owned()),
        _ => None,
    };
    if let Some(named) = named {
        return values
            .iter()
            .find(|v| v.eq_ignore_ascii_case(&named))
            .cloned();
    }
    if key == "upscaler_mode" {
        let number: f64 = wanted.parse().ok()?;
        let named = [
            ("native", 1.0),
            ("ultra quality", 0.77),
            ("quality", 2.0 / 3.0),
            ("balanced", 0.58),
            ("performance", 0.5),
            ("ultra performance", 1.0 / 3.0),
        ];
        let (name, _) = named
            .iter()
            .min_by(|a, b| (a.1 - number).abs().total_cmp(&(b.1 - number).abs()))?;
        return values
            .iter()
            .find(|v| v.eq_ignore_ascii_case(name))
            .cloned();
    }
    None
}

/// One line for `settings.ini`: key, section, value (`None`: back to F10's default).
type IniWrite = (String, String, Option<String>);

/// What to write into `settings.ini` for the launch table's switches F10 shows (every row with a
/// variable, `LARP_X` for the table's `VICTORY_X`). F10 always wins: a row it has a value of keeps
/// it and the switch goes nowhere; a row it has none of gets the table's value, once, when F10
/// has such a value; anything else stays a variable of the start, as before. Nothing the player
/// saved is ever changed. Returns the lines to write as (key, section, value) and the switches
/// handled, which the start leaves out.
pub(crate) fn table_into_ini(
    table: &BTreeMap<String, String>,
    rows: &[F10Row],
    file: &BTreeMap<String, String>,
    imported: &BTreeSet<String>,
) -> (Vec<IniWrite>, Vec<String>) {
    let mut writes = Vec::new();
    let mut handled = Vec::new();
    for (key, section, values, env) in rows {
        let Some(rest) = env.as_deref().and_then(|e| e.strip_prefix("LARP_")) else {
            continue;
        };
        let name = format!("VICTORY_{rest}");
        let Some(value) = table.get(&name) else {
            continue;
        };
        // Set by an import of F10's settings, `default` too: the file's, not the table's.
        if imported.contains(key) {
            handled.push(name);
            continue;
        }
        let now = file
            .get(key)
            .or_else(|| other_name(key).and_then(|other| file.get(other)))
            .map(String::as_str)
            .unwrap_or("");
        if !now.is_empty() && !now.eq_ignore_ascii_case("default") {
            handled.push(name);
            continue;
        }
        if let Some(text) = ini_value_for(key, value, values) {
            writes.push((key.clone(), section.clone(), Some(text)));
            handled.push(name);
        }
    }
    (writes, handled)
}

/// At Play on a build on larp: the launch table's switches F10 shows go into its own files
/// (`settings.ini`, and `menu_style.ini` for how the game is played, its key prompts and the
/// window) where F10 has nothing yet, instead of the start's variables. A variable fixes a
/// setting so that F10 can neither change nor reset it ("Set by the variable LARP_UPSCALER: not
/// changed here"); in the file F10 changes it at once, and keeps it: a later start, an update of
/// the build or another set of the table changes nothing the player saved. Returns the switches
/// handled so, which the start leaves out, and notes for the log.
pub(crate) fn larp_table_into_ini(table: &BTreeMap<String, String>) -> (Vec<String>, Vec<String>) {
    let mut handled = Vec::new();
    let mut notes = Vec::new();
    if let Some(rows) = larp_rows_with_values() {
        let file_path = linko::larp_settings_file();
        let mut text = std::fs::read_to_string(&file_path).unwrap_or_default();
        let (writes, done) = table_into_ini(table, &rows, &ini_values(&text), &imported_keys());
        for (key, section, value) in &writes {
            text = ini_with(&text, section, key, value.as_deref());
        }
        if !writes.is_empty() {
            if let Err(error) = write_ini(&file_path, &text) {
                notes.push(format!("Could not write F10's settings: {error}"));
                return (Vec::new(), notes);
            }
            notes.push(format!(
                "Into F10's settings, where it had none (changeable while playing): {}.",
                writes
                    .iter()
                    .map(|(k, _, v)| format!("{k} = {}", v.as_deref().unwrap_or("default")))
                    .collect::<Vec<_>>()
                    .join(", ")
            ));
        }
        handled.extend(done);
    }
    // The menu's own file: how the game is played, its key prompts, the window.
    let menu_path = linko::larp_menu_style_file();
    let menu_text = std::fs::read_to_string(&menu_path).unwrap_or_default();
    let menu = menu_style_values(&menu_text);
    let mut set: Vec<(&str, &str)> = Vec::new();
    for (name, key) in LARP_MENU_FIRST {
        let Some(value) = table.get(name) else {
            continue;
        };
        if !menu.get(key).is_some_and(|v| !v.is_empty()) {
            set.push((key, value.as_str()));
        }
        handled.push(name.to_owned());
    }
    if !set.is_empty() {
        if let Some(folder) = menu_path.parent() {
            let _ = std::fs::create_dir_all(folder);
        }
        match write_ini(&menu_path, &menu_style_with(&menu_text, &set)) {
            Ok(()) => notes.push(format!(
                "Into F10's menu file, where it had none: {}.",
                set.iter()
                    .map(|(k, v)| format!("{k} = {v}"))
                    .collect::<Vec<_>>()
                    .join(", ")
            )),
            Err(error) => {
                notes.push(format!("Could not write F10's menu file: {error}"));
                handled.retain(|h| !LARP_MENU_FIRST.iter().any(|(n, _)| n == h));
            }
        }
    }
    // The key layout's file: what F10's Controls tab keeps there (the car camera's alignment).
    let controls_path = linko::larp_controls_file();
    let controls_text = std::fs::read_to_string(&controls_path).unwrap_or_default();
    let (controls_new, controls_done) = controls_with_table(&controls_text, table);
    if let Some(text) = controls_new {
        if let Some(folder) = controls_path.parent() {
            let _ = std::fs::create_dir_all(folder);
        }
        match write_ini(&controls_path, &text) {
            Ok(()) => notes.push(format!(
                "Into F10's controls file, where it had none: {}.",
                controls_done.join(", ")
            )),
            Err(error) => {
                notes.push(format!("Could not write F10's controls file: {error}"));
                return (handled, notes);
            }
        }
    }
    handled.extend(controls_done.iter().map(|s| (*s).to_owned()));
    (handled, notes)
}

/// [`larp_table_into_ini`] on texts instead of the player's files, for a start made by hand from
/// the same settings (the import's measurement in the game, `linko::tests::import_lab`): F10's
/// three files as Play leaves them, and the table's switches that stay variables of the start.
#[cfg(test)]
pub(crate) fn table_into_texts(
    table: &BTreeMap<String, String>,
    rows: &[F10Row],
    files: (&str, &str, &str),
    imported: &BTreeSet<String>,
) -> ((String, String, String), BTreeMap<String, String>) {
    let (mut s, m, c) = (files.0.to_owned(), files.1.to_owned(), files.2.to_owned());
    let mut out: BTreeSet<String> = chosen_in(&s, &m, imported)
        .into_iter()
        .map(str::to_owned)
        .collect();
    let (writes, handled) = table_into_ini(table, rows, &ini_values(&s), imported);
    for (key, section, value) in &writes {
        s = ini_with(&s, section, key, value.as_deref());
    }
    out.extend(handled);
    let menu = menu_style_values(&m);
    let set: Vec<(&str, &str)> = LARP_MENU_FIRST
        .iter()
        .filter_map(|(name, key)| {
            let value = table.get(*name)?;
            out.insert((*name).to_owned());
            (!menu.get(*key).is_some_and(|v| !v.is_empty())).then_some((*key, value.as_str()))
        })
        .collect();
    let m = if set.is_empty() {
        m
    } else {
        menu_style_with(&m, &set)
    };
    let (controls, done) = controls_with_table(&c, table);
    out.extend(done.iter().map(|d| (*d).to_owned()));
    let env = table
        .iter()
        .filter(|(name, _)| !out.contains(*name))
        .map(|(name, value)| (name.clone(), value.clone()))
        .collect();
    ((s, m, controls.unwrap_or(c)), env)
}

/// Once, when FSR first stands in for DLSS on this PC (a card without DLSS, AMD's runtime there):
/// an `upscaler = off` in F10's file goes, so the start's FSR goes in where F10 has none. The
/// launcher wrote that `off` itself at earlier starts, from the build's table, which turns the
/// upscaler off without NVIDIA's files. Says what it did; the mark is kept beside the file.
pub(crate) fn fsr_once() -> Option<String> {
    let file = linko::larp_settings_file();
    let mark = file.with_file_name("linkoarts-fsr-default.txt");
    if mark.is_file() {
        return None;
    }
    let text = std::fs::read_to_string(&file).unwrap_or_default();
    // An `off` the player imported is theirs, not the launcher's.
    if imported_keys().contains("upscaler") {
        return None;
    }
    let (new, changed) = without_upscaler_off(&text);
    if changed && write_ini(&file, &new).is_err() {
        return None;
    }
    let _ = std::fs::write(
        &mark,
        "FSR in place of DLSS: F10's upscaler = off taken out once\r\n",
    );
    changed.then(|| "F10's upscaler was off (the launcher wrote it without NVIDIA's files): FSR from now on, once; F10 can turn it off again.".to_owned())
}

/// `text` without an `upscaler = off` line, and whether it had one.
fn without_upscaler_off(text: &str) -> (String, bool) {
    let off = ini_values(text)
        .get("upscaler")
        .is_some_and(|v| v.eq_ignore_ascii_case("off"));
    if off {
        (ini_without(text, &["upscaler"]), true)
    } else {
        (text.to_owned(), false)
    }
}

/// The launch table's switches a build on larp keeps in its key layout's file (`controls.ini`,
/// F10 → Controls): a variable there fixed the row ("Set by LARP_VEHICLE_AUTO_CENTER"), so the
/// player could not turn the car camera's alignment on or off.
const LARP_CONTROLS_FIRST: [(&str, &str); 1] =
    [("VICTORY_VEHICLE_AUTO_CENTER", "vehicle_auto_center")];

/// `controls.ini` with the table's [`LARP_CONTROLS_FIRST`] values added where it has none
/// (`None`: nothing to add), and the table's switches it now holds (left out of the start).
fn controls_with_table(
    text: &str,
    table: &BTreeMap<String, String>,
) -> (Option<String>, Vec<&'static str>) {
    let have = menu_style_values(text);
    let eol = if text.contains("\r\n") { "\r\n" } else { "\n" };
    let mut out = text.to_owned();
    let mut added = false;
    let mut done = Vec::new();
    for (name, key) in LARP_CONTROLS_FIRST {
        let Some(value) = table.get(name) else {
            continue;
        };
        if !have.get(key).is_some_and(|v| !v.is_empty()) {
            if !out.is_empty() && !out.ends_with('\n') {
                out.push_str(eol);
            }
            out.push_str(&format!("{key} = {value}{eol}"));
            added = true;
        }
        done.push(name);
    }
    (added.then_some(out), done)
}

/// The launch table's switches a build on larp takes from its `settings.ini` instead: a value
/// chosen in F10 or on the Mode tab's list (not `default`) wins over the table's, as a player's
/// own choice should (the frame generation they picked, 6x say, over the set's 2x).
const LARP_INI_FIRST: [(&str, &str); 8] = [
    ("VICTORY_FRAME_GENERATION", "frame_generation"),
    ("VICTORY_FRAME_GENERATOR", "frame_generator"),
    ("VICTORY_UPSCALER", "upscaler"),
    ("VICTORY_UPSCALER_SCALE", "upscaler_mode"),
    ("VICTORY_REFLEX", "reflex"),
    ("VICTORY_TEXTURE_DETAIL", "texture_detail"),
    ("VICTORY_FRAME_RATE", "frame_rate"),
    ("VICTORY_LANGUAGE", "language"),
];

/// Whether `key` of `settings.ini` is one the launch table sets (the Mode tab's sets).
pub(crate) fn table_key(key: &str) -> bool {
    LARP_INI_FIRST.iter().any(|(_, k)| *k == key)
}

/// The launch table's switches a build on larp takes from its menu's own file
/// (`menu_style.ini`) when a value is there: how the player plays and which buttons the game
/// shows, chosen in F10 or in the launcher's question at Play. The table says keyboard and key
/// prompts; without this a player with a gamepad saw keys whatever they chose in F10, because a
/// variable of the start wins over the menu.
const LARP_MENU_FIRST: [(&str, &str); 3] = [
    ("VICTORY_CONTROLS", "controls"),
    ("VICTORY_PROMPTS", "prompts"),
    ("VICTORY_DISPLAY_MODE", "display_mode"),
];

/// The table's switches to leave out of a start of a build on larp, as [`LARP_INI_FIRST`] and
/// [`LARP_MENU_FIRST`] say.
pub(crate) fn larp_ini_chosen() -> Vec<&'static str> {
    let settings = std::fs::read_to_string(linko::larp_settings_file()).unwrap_or_default();
    let menu = std::fs::read_to_string(linko::larp_menu_style_file()).unwrap_or_default();
    let mut chosen = chosen_in(&settings, &menu, &imported_keys());
    // And what F10 keeps in the key layout's file.
    let controls = menu_style_values(
        &std::fs::read_to_string(linko::larp_controls_file()).unwrap_or_default(),
    );
    chosen.extend(
        LARP_CONTROLS_FIRST
            .iter()
            .filter(|(_, key)| controls.get(*key).is_some_and(|v| !v.is_empty()))
            .map(|(name, _)| *name),
    );
    chosen
}

/// The game's language as chosen in F10 (`language` of the build's `settings.ini`); none when
/// not chosen (the build's own).
pub(crate) fn game_language() -> Option<String> {
    let settings = std::fs::read_to_string(linko::larp_settings_file()).unwrap_or_default();
    ini_values(&settings)
        .remove("language")
        .filter(|v| !v.is_empty() && !v.eq_ignore_ascii_case("default"))
}

/// [`larp_ini_chosen`] from the texts of the settings file and the menu's own file.
pub(crate) fn chosen_in(
    settings: &str,
    menu: &str,
    imported: &BTreeSet<String>,
) -> Vec<&'static str> {
    let values = ini_values(settings);
    let mut chosen: Vec<&'static str> = LARP_INI_FIRST
        .iter()
        .filter(|(_, key)| {
            imported.contains(*key)
                || values.get(*key).is_some_and(|value| {
                    !value.is_empty() && !value.eq_ignore_ascii_case("default")
                })
        })
        .map(|(name, _)| *name)
        .collect();
    let menu = menu_style_values(menu);
    chosen.extend(
        LARP_MENU_FIRST
            .iter()
            .filter(|(_, key)| menu.get(*key).is_some_and(|value| !value.is_empty()))
            .map(|(name, _)| *name),
    );
    chosen
}

/// The keys of `settings.ini` an import of F10's settings set (`default` among them), kept beside
/// it: the build's table leaves them as the file has them at Play, and fixes none of them by a
/// variable (14 Dec 2026: "import through the launcher does not work", 62 of 115 keys were
/// `default`, and the table put its own in their place). Until a ready-made set is picked in the
/// Mode tab, or F10's settings are reset.
fn imported_file() -> PathBuf {
    linko::larp_settings_file().with_file_name("linkoarts-imported.txt")
}

pub(crate) fn imported_keys() -> BTreeSet<String> {
    std::fs::read_to_string(imported_file())
        .unwrap_or_default()
        .lines()
        .map(str::trim)
        .filter(|key| !key.is_empty() && !key.starts_with('#'))
        .map(str::to_owned)
        .collect()
}

pub(crate) fn set_imported_keys(keys: &BTreeSet<String>) -> Result<(), String> {
    let mut text = String::from(
        "# Keys of settings.ini an import of F10's settings set: kept as they are at Play.\r\n",
    );
    for key in keys {
        text.push_str(key);
        text.push_str("\r\n");
    }
    write_ini(&imported_file(), &text)
}

/// The launcher's sets apply again (a ready-made set picked, F10's settings reset).
pub(crate) fn forget_import() {
    let _ = std::fs::remove_file(imported_file());
}

/// A flat `key = value` file (`menu_style.ini`, `controls.ini`) with `key` set to `value` (none:
/// taken out): its line replaced, else one added at the end; every other line kept.
pub(crate) fn flat_with(text: &str, key: &str, value: Option<&str>) -> String {
    let eol = if text.contains("\r\n") { "\r\n" } else { "\n" };
    let mut out = String::new();
    let mut done = false;
    for line in text.trim_start_matches('\u{feff}').lines() {
        let this = line
            .split_once('=')
            .is_some_and(|(k, _)| k.trim().eq_ignore_ascii_case(key));
        if this {
            if let (Some(value), false) = (value, done) {
                out.push_str(&format!("{key} = {value}{eol}"));
                done = true;
            }
            continue;
        }
        out.push_str(line);
        out.push_str(eol);
    }
    if let (Some(value), false) = (value, done) {
        out.push_str(&format!("{key} = {value}{eol}"));
    }
    out
}

/// The menu's own file as larp reads it (`larp_hle::settings::menu_values`): each line
/// `key = value`, both trimmed, lines without a key or a value left out.
pub(crate) fn menu_style_values(text: &str) -> BTreeMap<String, String> {
    text.trim_start_matches('\u{feff}')
        .lines()
        .filter_map(|line| {
            let (key, value) = line.split_once('=')?;
            Some((key.trim().to_owned(), value.trim().to_owned()))
        })
        .filter(|(key, value)| !key.is_empty() && !value.is_empty())
        .collect()
}

/// The menu's own file with `set` in it, written as larp's menu writes it: every key once, in
/// order, `key = value` lines.
fn menu_style_with(text: &str, set: &[(&str, &str)]) -> String {
    let mut values = menu_style_values(text);
    for (key, value) in set {
        values.insert((*key).to_owned(), (*value).to_owned());
    }
    values
        .iter()
        .map(|(key, value)| format!("{key} = {value}\n"))
        .collect()
}

/// The binding names of larp's `controls.ini` (its `binding_key_names`: each control's key and
/// aliases, and five older names): what a profile replaces, as F10 does when one is picked.
const LARP_BINDINGS: &[&str] = &[
    "move_up",
    "move_down",
    "move_left",
    "move_right",
    "sprint",
    "jump",
    "reload",
    "enter_vehicle",
    "interact",
    "weapon_wheel",
    "cover",
    "crouch",
    "look_behind",
    "focus",
    "menu",
    "view",
    "dpad_up",
    "dpad_down",
    "dpad_left",
    "dpad_right",
    "shoot_key",
    "aim_key",
    "handbrake",
    "right_stick_mouse",
    "walk",
    "horn",
    "radio_wheel",
    "headlights",
    "nitrous",
    "left_stick_drag",
    "right_stick_drag",
    "flight_throttle_up",
    "flight_throttle_down",
    "flight_yaw_left",
    "flight_yaw_right",
    "flight_pitch_down",
    "flight_pitch_up",
    "flight_roll_left",
    "flight_roll_right",
    "flight_fire",
    "flight_gear",
    "moveup",
    "movedown",
    "moveleft",
    "moveright",
    "a",
    "x",
    "b",
    "y",
    "lb",
    "rb",
    "ls",
    "rs",
    "start",
    "back",
    "select",
    "dpadup",
    "dpaddown",
    "dpadleft",
    "dpadright",
    "rt",
    "lt",
    "rightstickmouse",
    "melee",
    "confirm",
    "cancel",
    "pause",
    "map",
];

/// The key layout `controls.ini` names (`profile = classic|modern|custom`; the alias `gta5`
/// and `default` as larp reads them), or none when it names none.
pub(crate) fn larp_profile() -> Option<&'static str> {
    let text = std::fs::read_to_string(linko::larp_controls_file()).unwrap_or_default();
    profile_in(&text)
}

fn profile_in(text: &str) -> Option<&'static str> {
    let value = menu_style_values(text).remove("profile")?;
    match value.to_ascii_lowercase().as_str() {
        "classic" | "gta5" => Some("classic"),
        "modern" | "default" => Some("modern"),
        "custom" => Some("custom"),
        _ => None,
    }
}

/// `controls.ini` with `profile` picked as F10 picks it: every binding line taken out (the
/// runner puts in the profile's own at the next start), the profile named, the mouse and other
/// options kept.
pub(crate) fn with_profile(text: &str, profile: &str) -> String {
    let eol = if text.contains("\r\n") { "\r\n" } else { "\n" };
    let mut out = String::new();
    for line in text.trim_start_matches('\u{feff}').lines() {
        let key = line
            .split_once('=')
            .map(|(key, _)| key.trim().to_ascii_lowercase());
        if key
            .as_deref()
            .is_some_and(|key| key == "profile" || LARP_BINDINGS.contains(&key))
        {
            continue;
        }
        out.push_str(line);
        out.push_str(eol);
    }
    out.push_str(&format!("profile = {profile}{eol}"));
    out
}

/// The player's key layout for a build on larp: `classic` (Classic PC, larp's default from
/// 0.33) or `modern` (Modern PC, the layout of 0.30-0.32), written as F10 writes a pick.
pub(crate) fn set_larp_profile(profile: &str) -> Result<(), String> {
    if !["classic", "modern"].contains(&profile) {
        return Err(format!("{profile} is not a key layout (classic, modern)."));
    }
    let file = linko::larp_controls_file();
    let text = std::fs::read_to_string(&file).unwrap_or_default();
    let new = with_profile(&text, profile);
    if new == text {
        return Ok(());
    }
    // A pick takes every key of the player's own away: the layout as it was is kept first.
    super::keymap::keep_copy(&file)?;
    write_ini(&file, &new)
}

/// The player's answer to "gamepad or keyboard?" for a build on larp, kept where its F10 menu
/// keeps the same start options: `controls` (`auto`, `mnk`, `pad`) and `prompts` (`auto`,
/// `xbox`, `playstation`, `keys`, `live`: the device used last, builds 0.32 and newer; an older
/// build takes it as `auto`). The next start takes them over the build's table.
pub(crate) fn set_larp_input(controls: &str, prompts: &str) -> Result<(), String> {
    if !["auto", "mnk", "pad"].contains(&controls) {
        return Err(format!("{controls} is not a way to play (auto, mnk, pad)."));
    }
    if !["auto", "xbox", "playstation", "keys", "live"].contains(&prompts) {
        return Err(format!(
            "{prompts} is not a kind of button prompts (auto, xbox, playstation, keys, live)."
        ));
    }
    let file = linko::larp_menu_style_file();
    let text = std::fs::read_to_string(&file).unwrap_or_default();
    let text = menu_style_with(&text, &[("controls", controls), ("prompts", prompts)]);
    write_ini(&file, &text)
}

/// The Mode tab's view of a build on larp: every row, its value from the player's own lines in
/// Launch options (`options`, by the row's environment name), the launch table (`build`), the
/// settings file (`f1`), else its default.
fn ini_view(mut list: Value, mode: &linko::Mode, card: &linko::Card, extra: &str) -> Value {
    let file =
        ini_values(&std::fs::read_to_string(linko::larp_settings_file()).unwrap_or_default());
    // The launcher's and the player's names (VICTORY_X, DARNER_X) as larp's (LARP_X).
    let larp = |name: &str| -> String {
        let name = name.trim();
        for prefix in ["VICTORY_", "DARNER_"] {
            if let Some(rest) = name.strip_prefix(prefix) {
                return format!("LARP_{rest}");
            }
        }
        name.to_owned()
    };
    let table: BTreeMap<String, String> = linko::table_settings(mode, card)
        .into_iter()
        .map(|(name, value)| (larp(&name), value))
        .collect();
    let own: BTreeMap<String, String> = extra
        .lines()
        .filter_map(|line| line.split_once('='))
        .map(|(name, value)| (larp(name), value.trim().to_owned()))
        .collect();
    let mut values = serde_json::Map::new();
    if let Some(rows) = list.get("items").and_then(Value::as_array) {
        for row in rows {
            let Some(key) = row.get("var").and_then(Value::as_str) else {
                continue;
            };
            let env = row.get("env").and_then(Value::as_str);
            let chosen = file
                .get(key)
                .filter(|value| !value.is_empty() && !value.eq_ignore_ascii_case("default"));
            let (value, from) = if let Some(value) = env.and_then(|env| own.get(env)) {
                (value.clone(), "options")
            } else if let Some(value) = chosen {
                (value.clone(), "f1")
            } else if let Some(value) = env.and_then(|env| table.get(env)) {
                (value.clone(), "build")
            } else {
                (String::new(), "default")
            };
            values.insert(key.to_owned(), json!({ "value": value, "from": from }));
        }
    }
    list["values"] = Value::Object(values);
    list
}

/// NVIDIA's shader heap: the last answer of `nv-profile --status`, and whether a change is being
/// made (the administrator prompt is open).
static NV: Mutex<Kept> = Mutex::new(Kept {
    key: String::new(),
    busy: false,
    value: None,
});

/// What `nv-profile --status` said, read on a thread; `{"state": "loading"}` until then.
pub(crate) fn nv_status(again: bool) -> Value {
    let exe = linko::runner_exe();
    if !exe.is_file() {
        return json!({ "state": "not_installed" });
    }
    let mut kept = NV.lock().unwrap();
    if kept.busy {
        return json!({ "state": "busy" });
    }
    if !again {
        if let Some(value) = &kept.value {
            return value.clone();
        }
    }
    kept.busy = true;
    drop(kept);
    std::thread::spawn(move || {
        let value = nv_read(&exe, None);
        let mut kept = NV.lock().unwrap();
        kept.busy = false;
        kept.value = Some(value);
    });
    json!({ "state": "busy" })
}

/// `--status` now: the lines it printed, and the heap it names for the runner (MiB; 512 when
/// it is the driver's own).
fn nv_read(exe: &Path, note: Option<&str>) -> Value {
    match run_runner(exe, &["nv-profile", "--status"], &[]) {
        Ok(text) => {
            let lines: Vec<&str> = text
                .lines()
                .map(str::trim)
                .filter(|line| !line.is_empty())
                .collect();
            let mb = lines.iter().find_map(|line| {
                let at = line.find("shader heap")?;
                line[at..]
                    .split(|c: char| !c.is_ascii_digit())
                    .find(|part| !part.is_empty())
                    .and_then(|part| part.parse::<u32>().ok())
            });
            json!({ "state": "ready", "lines": lines, "mb": mb, "note": note })
        }
        Err(error) if error.contains("unrecognized subcommand") || error.contains("nv-profile") => {
            json!({ "state": "old_build" })
        }
        Err(error) => json!({ "state": "failed", "error": error, "note": note }),
    }
}

/// Sets NVIDIA's shader heap for the runner to `mb` MiB, or (None) removes the launcher's
/// profile: the runner runs as administrator (Windows asks the player), then the status is read
/// again. Not while the game runs: the driver reads the profile when the game starts.
pub(crate) fn nv_change(mb: Option<u32>) -> Result<(), String> {
    if let Some(mb) = mb {
        if mb != 1024 && mb != 2048 {
            return Err("The shader heap is 1024 or 2048 MiB.".into());
        }
    }
    let exe = linko::runner_exe();
    if !exe.is_file() {
        return Err("LinkoArts build is not installed.".into());
    }
    {
        let mut kept = NV.lock().unwrap();
        if kept.busy {
            return Ok(());
        }
        kept.busy = true;
    }
    std::thread::spawn(move || {
        let args = match mb {
            Some(mb) => format!("'nv-profile','--mb','{mb}'"),
            None => "'nv-profile','--remove'".to_owned(),
        };
        // The runner's path by a variable: a quote in it cannot break the command.
        let script = format!(
            "$ErrorActionPreference='Stop'; try {{ $p = Start-Process -FilePath $env:LINKO_RUNNER -ArgumentList {args} -Verb RunAs -WindowStyle Hidden -Wait -PassThru; exit $p.ExitCode }} catch {{ exit 1223 }}"
        );
        let mut command = std::process::Command::new("powershell.exe");
        command
            .args([
                "-NoProfile",
                "-ExecutionPolicy",
                "Bypass",
                "-Command",
                &script,
            ])
            .env("LINKO_RUNNER", &exe);
        hide_window(&mut command);
        let note = match command.status() {
            Ok(status) if status.success() => "done",
            // The prompt was answered No (or closed).
            Ok(status) if status.code() == Some(1223) => "cancelled",
            _ => "failed",
        };
        let value = nv_read(&exe, Some(note));
        let mut kept = NV.lock().unwrap();
        kept.busy = false;
        kept.value = Some(value);
    });
    Ok(())
}

/// Windows' GPU timeout: `None` until the player asked to raise it, then what the runner said.
static TDR: Mutex<Option<&'static str>> = Mutex::new(None);

/// Where raising Windows' GPU timeout stands: `{"state": null}` before it was asked, "busy"
/// while the administrator prompt is open, then "done", "cancelled", "old_build" or "failed".
pub(crate) fn tdr_status() -> Value {
    json!({ "state": *TDR.lock().unwrap() })
}

/// Raises Windows' GPU timeout (`TdrDelay`) to 10 s with the runner's own `tdr --delay 10`,
/// run as administrator (Windows asks the player). It only raises, never lowers; Windows reads
/// it at boot, so it works after a restart. For the crashes the build names a short timeout in.
pub(crate) fn tdr_raise() -> Result<(), String> {
    let exe = linko::runner_exe();
    if !exe.is_file() {
        return Err("LinkoArts build is not installed.".into());
    }
    {
        let mut kept = TDR.lock().unwrap();
        if *kept == Some("busy") {
            return Ok(());
        }
        *kept = Some("busy");
    }
    std::thread::spawn(move || {
        // Builds before 0.47 have no `tdr`: they say so on its status.
        let old = matches!(run_runner(&exe, &["tdr"], &[]), Err(error) if error.contains("unrecognized subcommand"));
        let note = if old {
            "old_build"
        } else {
            let script = "$ErrorActionPreference='Stop'; try { $p = Start-Process -FilePath $env:LINKO_RUNNER -ArgumentList 'tdr','--delay','10' -Verb RunAs -WindowStyle Hidden -Wait -PassThru; exit $p.ExitCode } catch { exit 1223 }";
            let mut command = std::process::Command::new("powershell.exe");
            command
                .args([
                    "-NoProfile",
                    "-ExecutionPolicy",
                    "Bypass",
                    "-Command",
                    script,
                ])
                .env("LINKO_RUNNER", &exe);
            hide_window(&mut command);
            match command.status() {
                Ok(status) if status.success() => "done",
                Ok(status) if status.code() == Some(1223) => "cancelled",
                _ => "failed",
            }
        };
        *TDR.lock().unwrap() = Some(note);
    });
    Ok(())
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn an_upscaler_off_the_launcher_wrote_goes_once_for_fsr() {
        let text = "[picture]\r\nupscaler = off\r\nupscaler_mode = balanced\r\n";
        let (new, changed) = without_upscaler_off(text);
        assert!(changed);
        assert!(!new.contains("upscaler = off"));
        assert!(new.contains("upscaler_mode = balanced"));
        // Another choice of the player's stays.
        for kept in [
            "[picture]\r\nupscaler = fsr\r\n",
            "[picture]\r\nupscaler = dlss\r\n",
            "",
        ] {
            assert_eq!(without_upscaler_off(kept), (kept.to_owned(), false));
        }
    }

    #[test]
    fn a_profile_replaces_the_bindings_and_keeps_the_options() {
        let before = "; mine\nsensitivity = 1.5\nprofile = custom\nsprint = SHIFT\nMove_Up = E\nkeyboard_driving = 0\n";
        assert_eq!(
            with_profile(before, "modern"),
            "; mine\nsensitivity = 1.5\nkeyboard_driving = 0\nprofile = modern\n"
        );
        assert_eq!(with_profile("", "classic"), "profile = classic\n");
        assert_eq!(profile_in("profile = GTA5\n"), Some("classic"));
        assert_eq!(profile_in("profile = modern\r\n"), Some("modern"));
        assert_eq!(profile_in("sensitivity = 1\n"), None);
    }

    #[test]
    fn the_menu_file_keeps_its_other_lines_and_takes_the_answer() {
        let before = "style = new\nprompts = keys\nsee = 80\n";
        assert_eq!(
            menu_style_with(before, &[("controls", "auto"), ("prompts", "xbox")]),
            "controls = auto\nprompts = xbox\nsee = 80\nstyle = new\n"
        );
        assert_eq!(
            menu_style_with("", &[("controls", "mnk"), ("prompts", "keys")]),
            "controls = mnk\nprompts = keys\n"
        );
    }

    #[test]
    fn a_way_to_play_in_the_menu_file_wins_over_the_table() {
        assert_eq!(
            chosen_in(
                "",
                "controls = auto\nprompts = playstation\n",
                &BTreeSet::new()
            ),
            vec!["VICTORY_CONTROLS", "VICTORY_PROMPTS"]
        );
        assert_eq!(
            chosen_in("frame_generation = 6\n", "style = new\n", &BTreeSet::new()),
            vec!["VICTORY_FRAME_GENERATION"]
        );
        assert!(chosen_in("", "", &BTreeSet::new()).is_empty());
    }

    #[test]
    fn a_change_is_written_as_the_menu_writes_it() {
        let previous = "# heading\r\nDARNER_A=1\r\nVICTORY_B=2\r\nDARNER_C=3\r\n";
        assert_eq!(
            merged(previous, "DARNER_B", Some("")),
            "# Saved by the F1 menu; applied over the play settings at every start (an empty value: unset).\r\nDARNER_A=1\r\nDARNER_C=3\r\nDARNER_B=\r\n"
        );
        assert!(!merged(previous, "DARNER_A", None).contains("DARNER_A"));
    }

    #[test]
    fn the_file_is_read_under_the_rows_names() {
        let lines = file_lines(
            "# x\r\nVICTORY_TEXTURE_QUALITY=high\r\nDARNER_TEXTURE_QUALITY=low\r\nOTHER=1\r\n",
        );
        assert_eq!(
            lines.get("DARNER_TEXTURE_QUALITY").map(String::as_str),
            Some("low")
        );
        assert_eq!(lines.len(), 1);
    }

    #[test]
    fn the_launchers_own_choices_are_not_listed() {
        assert!(!listed("DARNER_MENU_DLSS"));
        assert!(!listed("DARNER_PANEL"));
        assert!(listed("DARNER_MENU_LANGUAGE"));
        assert!(listed("DARNER_TEXTURE_QUALITY"));
        assert!(!listed("VICTORY_TEXTURE_QUALITY"));
    }

    #[test]
    fn restart_words() {
        assert_eq!(Restart::parse("play\r\n"), Some(Restart::Play));
        assert_eq!(Restart::parse("preload"), Some(Restart::Preload));
        assert_eq!(Restart::parse("clear"), Some(Restart::Clear));
        assert_eq!(Restart::parse("other"), None);
    }

    #[test]
    fn a_larp_settings_file_is_changed_line_by_line() {
        let text = concat!(
            "; mine\r\n",
            "[picture]\r\n",
            "upscaler = dlss ; my note\r\n",
            "\r\n",
            "[untested]\r\n",
            "lod_scale = 0.5\r\n"
        );
        assert_eq!(
            ini_values(text).get("upscaler").map(String::as_str),
            Some("dlss")
        );
        let changed = ini_with(text, "picture", "upscaler", Some("fsr"));
        assert!(changed.contains("upscaler = fsr\r\n"), "{changed}");
        assert!(changed.starts_with("; mine\r\n[picture]\r\n"), "{changed}");
        let added = ini_with(text, "untested", "grass_lod", Some("0.75"));
        assert!(
            added.contains("lod_scale = 0.5\r\ngrass_lod = 0.75\r\n"),
            "{added}"
        );
        let new_section = ini_with("", "picture", "exposure", Some("-0.5"));
        assert_eq!(new_section, "[picture]\r\nexposure = -0.5\r\n");
        let removed = ini_with(text, "untested", "lod_scale", None);
        assert!(!removed.contains("lod_scale"), "{removed}");
        assert!(removed.contains("[untested]"), "{removed}");
        assert_eq!(
            ini_without(text, &["upscaler", "lod_scale"])
                .matches('=')
                .count(),
            0
        );
    }

    #[test]
    fn the_tables_switches_go_into_the_file_f10_changes() {
        let row = |key: &str, values: &[&str], env: &str| -> F10Row {
            (
                key.to_owned(),
                "picture".to_owned(),
                values.iter().map(|v| (*v).to_owned()).collect(),
                Some(env.to_owned()),
            )
        };
        let rows = vec![
            row("upscaler", &["off", "dlss", "fsr"], "LARP_UPSCALER"),
            row(
                "upscaler_mode",
                &["native", "quality", "balanced", "performance"],
                "LARP_UPSCALER_SCALE",
            ),
            row("frame_rate", &["30", "60"], "LARP_FRAME_RATE"),
        ];
        let table: BTreeMap<String, String> = [
            ("VICTORY_UPSCALER", "dlss"),
            ("VICTORY_UPSCALER_SCALE", "0.58"),
            ("VICTORY_FRAME_RATE", "45"),
        ]
        .into_iter()
        .map(|(k, v)| (k.to_owned(), v.to_owned()))
        .collect();
        let w = |key: &str, value: Option<&str>| -> IniWrite {
            (
                key.to_owned(),
                "picture".to_owned(),
                value.map(str::to_owned),
            )
        };
        // A fresh file: the table's values go in; 45 is no value of F10's, so it stays a variable.
        let (writes, handled) = table_into_ini(&table, &rows, &BTreeMap::new(), &BTreeSet::new());
        assert_eq!(
            writes,
            [
                w("upscaler", Some("dlss")),
                w("upscaler_mode", Some("balanced"))
            ]
        );
        assert_eq!(handled, ["VICTORY_UPSCALER", "VICTORY_UPSCALER_SCALE"]);
        // What F10 has stays, whatever the table says now (another set, an update of the build),
        // and its variable is not set either.
        let file: BTreeMap<String, String> = [
            ("upscaler", "fsr"),
            ("upscaler_mode", "quality"),
            ("frame_rate", "60"),
        ]
        .into_iter()
        .map(|(k, v)| (k.to_owned(), v.to_owned()))
        .collect();
        let mut newer = table.clone();
        newer.insert("VICTORY_UPSCALER_SCALE".into(), "0.5".into());
        let (writes, handled) = table_into_ini(&newer, &rows, &file, &BTreeSet::new());
        assert!(writes.is_empty());
        assert_eq!(
            handled,
            [
                "VICTORY_UPSCALER",
                "VICTORY_UPSCALER_SCALE",
                "VICTORY_FRAME_RATE"
            ]
        );
        // Numbers of the table that F10 names in words.
        let words = vec!["off".to_owned(), "2x".to_owned(), "3x".to_owned()];
        assert_eq!(
            ini_value_for("frame_generation", "3", &words).as_deref(),
            Some("3x")
        );
    }

    #[test]
    fn a_renamed_key_finds_the_row_the_build_lists() {
        let row = |key: &str| (key.to_owned(), "untested".to_owned());
        let newer = [row("grass_lod"), row("object_detail_distance")];
        let older = [row("grass_lod"), row("lod_scale")];
        assert_eq!(
            ini_row(&newer, "lod_scale").map(|(k, _)| k.as_str()),
            Some("object_detail_distance")
        );
        assert_eq!(
            ini_row(&older, "object_detail_distance").map(|(k, _)| k.as_str()),
            Some("lod_scale")
        );
        assert_eq!(
            ini_row(&newer, "grass_lod").map(|(k, _)| k.as_str()),
            Some("grass_lod")
        );
        assert!(ini_row(&newer, "texture_lod").is_none());
    }

    #[test]
    fn a_layout_pick_keeps_the_mouse_and_the_other_options() {
        let out = with_profile(
            "sensitivity = 1.5\nprofile = custom\njump = SPACE\nkeyboard_driving = 0\n",
            "classic",
        );
        assert!(out.contains("sensitivity = 1.5") && out.contains("keyboard_driving = 0"));
        assert!(!out.contains("jump") && out.contains("profile = classic"));
    }

    /// An update of the build never changes a line of the player's layout: the launch table's
    /// options go in only as lines the file lacks.
    #[test]
    fn the_launch_table_only_adds_lines_the_layout_lacks() {
        let table: BTreeMap<String, String> =
            [("VICTORY_VEHICLE_AUTO_CENTER".to_owned(), "0".to_owned())].into();
        let own = "profile = custom\r\njump = B\r\nsprint = SPACE\r\n";
        let (out, _) = controls_with_table(own, &table);
        let out = out.expect("the missing option added");
        assert!(out.starts_with(own), "{out}");
        assert_eq!(out.lines().count(), own.lines().count() + 1);
        let (again, _) = controls_with_table(&out, &table);
        assert_eq!(again, None, "nothing more once it is there");
    }

    #[test]
    fn the_car_camera_goes_into_the_controls_file_once_and_f10_keeps_it() {
        let table: BTreeMap<String, String> =
            [("VICTORY_VEHICLE_AUTO_CENTER".to_owned(), "0".to_owned())].into();
        // Nothing there yet: the build's value goes in, and the start leaves the variable out.
        let (text, done) = controls_with_table("profile = classic\r\njump = E\r\n", &table);
        assert_eq!(
            text.as_deref(),
            Some("profile = classic\r\njump = E\r\nvehicle_auto_center = 0\r\n")
        );
        assert_eq!(done, vec!["VICTORY_VEHICLE_AUTO_CENTER"]);
        // F10 changed it: kept, nothing written, the variable still left out.
        let (text, done) = controls_with_table("vehicle_auto_center = auto\n", &table);
        assert_eq!(text, None);
        assert_eq!(done, vec!["VICTORY_VEHICLE_AUTO_CENTER"]);
        // No file at all.
        let (text, _) = controls_with_table("", &table);
        assert_eq!(text.as_deref(), Some("vehicle_auto_center = 0\n"));
        // A table without it: nothing.
        let (text, done) = controls_with_table("", &BTreeMap::new());
        assert_eq!((text, done.len()), (None, 0));
    }
}
