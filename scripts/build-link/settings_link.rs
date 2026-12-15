//! LinkoArts Launcher's link check, settings side (put into a copy of the build by
//! `scripts/build-link.mjs` as `crates/larp-hle/src/settings/launcher_link.rs`; never part of the
//! build). Two tests, run on their own:
//!
//! - `launcher_link_dump`: what the build reads from `settings.ini` and `menu_style.ini` and what
//!   F10's import takes, as JSON, into `$LAUNCHER_LINK_OUT/settings.json`.
//! - `launcher_link_check`: `settings.ini` and `menu_style.ini` the launcher wrote
//!   (`$LAUNCHER_LINK_DIR`), read the way the build reads them at its start, against
//!   `expect.txt` (`settings|menu <TAB> key <TAB> value`, `-` for the build's default).

use std::collections::BTreeMap;
use std::fmt::Write as _;
use std::path::PathBuf;

use larp_game::settings::{RENAMED_KEYS, SETTINGS};

use super::extra::{STARTS, Store};

fn text(s: &str) -> String {
    let mut out = String::from("\"");
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            c if (c as u32) < 0x20 => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('"');
    out
}

fn list<T>(items: impl IntoIterator<Item = T>, f: impl Fn(T) -> String) -> String {
    format!("[{}]", items.into_iter().map(f).collect::<Vec<_>>().join(","))
}

/// The value a start option has when the menu's file names none (extra.rs `default_of`).
fn default_of(key: &str, values: &[(&str, &str)]) -> usize {
    if key == "panel_scale" { values.iter().position(|(v, _)| *v == "100").unwrap_or(0) } else { 0 }
}

#[test]
#[ignore = "run by scripts/build-link.mjs"]
fn launcher_link_dump() {
    let out = PathBuf::from(std::env::var_os("LAUNCHER_LINK_OUT").expect("LAUNCHER_LINK_OUT"));
    std::fs::create_dir_all(&out).unwrap();
    let mut json = String::from("{");
    let settings = list(SETTINGS.iter(), |s| {
        format!(
            "{{\"key\":{},\"section\":{},\"env\":{},\"when\":{},\"label\":{},\"choices\":{}}}",
            text(s.key),
            text(super::file::section(s.page)),
            s.env.map_or("null".to_owned(), text),
            text(match s.when {
                larp_game::settings::When::Now => "now",
                larp_game::settings::When::Reset => "reset",
                larp_game::settings::When::Start(_) => "start",
            }),
            text(s.label),
            list(s.choices.iter(), |c| format!("[{},{}]", text(c.text), c.value)),
        )
    });
    write!(json, "\"settings\":{settings},").unwrap();
    write!(json, "\"renamed\":{},", list(RENAMED_KEYS.iter(), |(o, n)| format!("[{},{}]", text(o), text(n)))).unwrap();
    write!(json, "\"layer_keys\":{},", list(super::LAYER_KEYS.iter(), |k| text(k))).unwrap();
    let starts = list(STARTS.iter(), |o| {
        format!(
            "{{\"key\":{},\"store\":{},\"values\":{},\"default\":{},\"first\":{}}}",
            text(o.key),
            text(&format!("{:?}", o.store)),
            list(o.values.iter(), |(v, _)| text(v)),
            default_of(o.key, o.values),
            o.first.map_or("null".to_owned(), text),
        )
    });
    write!(json, "\"starts\":{starts},").unwrap();
    write!(json, "\"sees\":{},", list(super::menu::SEES.iter(), |v| v.to_string())).unwrap();
    write!(json, "\"texts\":{}", list(super::look::text_names(), text)).unwrap();
    json.push('}');
    std::fs::write(out.join("settings.json"), json).unwrap();
}

/// `expect.txt`'s lines of `section`: key and the value the build is to read (`None`: default).
fn expected(dir: &std::path::Path, section: &str) -> Vec<(String, Option<String>)> {
    std::fs::read_to_string(dir.join("expect.txt"))
        .expect("expect.txt")
        .lines()
        .filter_map(|l| {
            let mut parts = l.splitn(3, '\t');
            let (s, k, v) = (parts.next()?, parts.next()?, parts.next()?);
            (s == section).then(|| (k.to_owned(), (v != "-").then(|| v.to_owned())))
        })
        .collect()
}

#[test]
#[ignore = "run by scripts/build-link.mjs"]
fn launcher_link_check() {
    let dir = PathBuf::from(std::env::var_os("LAUNCHER_LINK_DIR").expect("LAUNCHER_LINK_DIR"));
    let settings_path = dir.join("settings.ini");
    let text = super::read_text(&settings_path).expect("settings.ini");
    let file = super::file::File::parse(&text);
    // As `load` reads it: every line in turn, the last of a key counting.
    let mut wanted: BTreeMap<&str, Option<&str>> = BTreeMap::new();
    let mut refused = Vec::new();
    for e in file.entries() {
        if super::LAYER_KEYS.contains(&e.key) {
            continue;
        }
        let Some(def) = SETTINGS.iter().find(|d| d.key == e.key) else {
            continue;
        };
        match super::parse(def, e.value) {
            Some(pick) => {
                wanted.insert(def.key, pick.map(|i| def.choices[i].text));
            }
            None => refused.push(format!("{} = {}", e.key, e.value)),
        }
    }
    let mut failed = Vec::new();
    failed.extend(refused.iter().map(|r| format!("settings.ini: the build refuses `{r}`")));
    let mut checked = 0;
    for (key, value) in expected(&dir, "settings") {
        checked += 1;
        let Some(def) = SETTINGS.iter().find(|d| d.key == key) else {
            // A key this build does not have: it is to be in the file as written.
            let there = file.entries().any(|e| e.key == key && Some(e.value) == value.as_deref());
            if !there {
                failed.push(format!("settings.{key}: an unknown key is not kept as `{value:?}`"));
            }
            continue;
        };
        let read = wanted.get(def.key).copied().flatten();
        if read != value.as_deref() {
            failed.push(format!("settings.{key}: the build reads {read:?}, the launcher meant {value:?}"));
        }
    }
    // menu_style.ini, as the menu and `larp run` read it.
    let menu = super::menu_values(&settings_path);
    for (key, value) in expected(&dir, "menu") {
        checked += 1;
        let have = menu.get(&key).map(String::as_str);
        let read: Option<String> = match key.as_str() {
            "style" => Some(if have == Some("classic") { "classic" } else { "new" }.to_owned()),
            "see" => Some(
                have.and_then(|v| v.parse::<u8>().ok())
                    .filter(|v| super::menu::SEES.contains(v))
                    .unwrap_or(super::menu::SEE_DEFAULT)
                    .to_string(),
            ),
            "text" => Some(
                super::look::text_names()
                    .into_iter()
                    .find(|t| Some(*t) == have)
                    .unwrap_or(super::look::text_names()[0])
                    .to_owned(),
            ),
            "console" => have.filter(|v| ["series-s", "series-x"].contains(v)).map(str::to_owned),
            other => match STARTS.iter().find(|o| o.key == other && o.store == Store::Menu) {
                Some(o) => {
                    let i = have
                        .and_then(|k| o.values.iter().position(|(v, _)| *v == k))
                        .unwrap_or_else(|| default_of(o.key, o.values));
                    Some(o.values[i].0.to_owned())
                }
                // Unknown to this build: kept as written.
                None => have.map(str::to_owned),
            },
        };
        // `-`: the build's own value (the option's default, or nothing written).
        let meant = match (&value, key.as_str()) {
            (Some(v), _) => Some(v.clone()),
            (None, "style") => Some("new".to_owned()),
            (None, "see") => Some(super::menu::SEE_DEFAULT.to_string()),
            (None, "text") => Some(super::look::text_names()[0].to_owned()),
            (None, other) => STARTS
                .iter()
                .find(|o| o.key == other && o.store == Store::Menu)
                .map(|o| o.values[default_of(o.key, o.values)].0.to_owned()),
        };
        if read != meant {
            failed.push(format!("menu.{key}: the build reads {read:?}, the launcher meant {meant:?}"));
        }
    }
    println!("launcher link, settings and menu: {checked} keys checked, {} wrong", failed.len());
    assert!(failed.is_empty(), "\n{}", failed.join("\n"));
}
