//! The import and export of F10's settings, against what the build reads.
//!
//! `build` below reads F10's three files the way the build does at its start (larp-hle
//! `settings::load`, `settings::menu_values` and `extra::selection`, `gameinput::mouse`'s `load`),
//! with the build's own lists (`linkoarts/f10-build-<build>.json`, dumped from it by
//! `scripts/build-link.mjs`). The same files and what each key is meant to be are written for the
//! build's own check when `LAUNCHER_LINK_DIR` is set (`scripts/build-link.mjs`).

use super::*;
use std::collections::BTreeMap;

/// The build's options of `settings.ini` as the launcher gets them from `menu-items`.
fn rows() -> Vec<F10Row> {
    contract()
        .settings
        .iter()
        .map(|o| {
            (
                o.key.clone(),
                o.section.clone(),
                o.choices.iter().map(|(t, _)| t.clone()).collect(),
                o.env.clone(),
            )
        })
        .collect()
}

/// F10's rows of build 0.48.16 (`menu-items`, the keys, sections and values only).
fn rows_0_48_16() -> Vec<F10Row> {
    let list: serde_json::Value =
        serde_json::from_str(include_str!("../../linkoarts/f10-rows-0.48.16.json")).unwrap();
    list["items"]
        .as_array()
        .unwrap()
        .iter()
        .map(|row| {
            (
                row["var"].as_str().unwrap().to_owned(),
                row["section"].as_str().unwrap().to_owned(),
                row["values"]
                    .as_array()
                    .unwrap()
                    .iter()
                    .map(|v| v["value"].as_str().unwrap().to_owned())
                    .filter(|v| !v.is_empty())
                    .collect(),
                row["env"].as_str().map(str::to_owned),
            )
        })
        .collect()
}

/// The three files as the build reads them at its start.
mod build {
    use super::super::{contract, keymap};
    use std::collections::BTreeMap;

    /// What the build reads from `settings.ini`: each option's choice (`None`: its default), the
    /// keys it does not have, the lines it refuses.
    pub type Read = (
        BTreeMap<String, Option<String>>,
        BTreeMap<String, String>,
        Vec<String>,
    );

    /// `settings.ini`: every `key = value` line in any section, the last of a key counting, an old
    /// key read as its new one; each option's choice by its text (any case) or by its number.
    pub fn settings(text: &str) -> Read {
        let mut wanted = BTreeMap::new();
        let mut unknown = BTreeMap::new();
        let mut refused = Vec::new();
        for line in text.trim_start_matches('\u{feff}').lines() {
            let t = line.trim();
            if t.is_empty() || t.starts_with([';', '#', '[']) {
                continue;
            }
            let Some((key, value)) = t.split_once('=') else {
                continue;
            };
            let key = key.trim();
            let value = value.split([';', '#']).next().unwrap_or("").trim();
            let key = super::super::renamed_to(key).unwrap_or(key);
            if contract().layer_keys.iter().any(|k| k == key) {
                continue;
            }
            let Some(o) = contract().settings.iter().find(|o| o.key == key) else {
                unknown.insert(key.to_owned(), value.to_owned());
                continue;
            };
            if value.eq_ignore_ascii_case("default") {
                wanted.insert(key.to_owned(), None);
                continue;
            }
            let by_text = o
                .choices
                .iter()
                .find(|(t, _)| t.eq_ignore_ascii_case(value));
            let by_number = || {
                let n = value.parse::<f64>().ok()?;
                o.choices.iter().find(|(_, v)| (v - n).abs() < 1e-4)
            };
            match by_text.or_else(by_number) {
                Some((t, _)) => {
                    wanted.insert(key.to_owned(), Some(t.clone()));
                }
                None => refused.push(format!("{key} = {value}")),
            }
        }
        (wanted, unknown, refused)
    }

    /// `menu_style.ini`: `key = value` lines, the last counting; what each `[menu]` key comes to.
    pub fn menu(text: &str, key: &str) -> Option<String> {
        let values: BTreeMap<String, String> = text
            .trim_start_matches('\u{feff}')
            .lines()
            .filter_map(|l| {
                let (k, v) = l.split_once('=')?;
                Some((k.trim().to_owned(), v.trim().to_owned()))
            })
            .filter(|(k, v)| !k.is_empty() && !v.is_empty())
            .collect();
        let have = values.get(key).map(String::as_str);
        let c = contract();
        Some(match key {
            "style" => if have == Some("classic") {
                "classic"
            } else {
                "new"
            }
            .to_owned(),
            "see" => have
                .and_then(|v| v.parse::<u8>().ok())
                .filter(|v| c.sees.contains(v))
                .unwrap_or(20)
                .to_string(),
            "text" => c
                .texts
                .iter()
                .find(|t| Some(t.as_str()) == have)
                .unwrap_or(&c.texts[0])
                .clone(),
            "console" => {
                return have
                    .filter(|v| ["series-s", "series-x"].contains(v))
                    .map(str::to_owned)
            }
            other => match c
                .starts
                .iter()
                .find(|s| s.key == other && s.store == "Menu")
            {
                Some(s) => {
                    let i = have
                        .and_then(|k| s.values.iter().position(|v| v == k))
                        .unwrap_or(s.default);
                    s.values[i].clone()
                }
                None => return have.map(str::to_owned),
            },
        })
    }

    /// `controls.ini`: the layout the build takes it for (Classic PC's keys filled in), and each
    /// control's keys by the first of its names the file has, as the build names them.
    pub struct Controls {
        pub profile: &'static str,
        pub entries: BTreeMap<String, String>,
    }

    pub fn controls(text: &str) -> Controls {
        let mut entries: BTreeMap<String, String> = keymap::entries(text)
            .into_iter()
            .filter(|(_, v)| !v.is_empty())
            .collect();
        let profile = super::super::profile_now(text);
        if profile == "classic" {
            for (k, v) in &contract().classic {
                let bound = contract()
                    .controls
                    .iter()
                    .find(|m| &m.key == k)
                    .map_or(entries.contains_key(k), |m| {
                        m.names.iter().any(|n| entries.contains_key(n))
                    });
                if !bound {
                    entries.insert(k.clone(), v.clone());
                }
            }
        }
        Controls { profile, entries }
    }

    impl Controls {
        /// A control's keys (`none`: none; `None`: the built-in ones, no line).
        pub fn keys(&self, key: &str) -> Option<String> {
            let c = contract();
            let names: Vec<&str> = match c.controls.iter().find(|m| m.key == key) {
                Some(m) => m.names.iter().map(String::as_str).collect(),
                None => vec![key],
            };
            for name in names {
                let Some(raw) = self.entries.get(name) else {
                    continue;
                };
                let t = raw.trim();
                if t.eq_ignore_ascii_case("none") || t.eq_ignore_ascii_case("unbound") {
                    return Some("none".to_owned());
                }
                let mut keys: Vec<String> = Vec::new();
                for part in t.split(',') {
                    if let Some(vk) = keymap::larp_vk(part.trim()) {
                        let name = keymap::larp_name(vk).unwrap_or_else(|| format!("0x{vk:02X}"));
                        if !keys.contains(&name) {
                            keys.push(name);
                        }
                    }
                }
                if !keys.is_empty() {
                    return Some(keys.join(", "));
                }
            }
            None
        }

        /// An option as the build reads it, written as it writes it.
        pub fn option(&self, key: &str) -> Option<String> {
            let v = self.entries.get(key)?;
            let on = |v: &str| {
                v == "1" || v.eq_ignore_ascii_case("true") || v.eq_ignore_ascii_case("on")
            };
            Some(match key {
                "sensitivity" => format!("{:.2}", v.parse::<f32>().ok()?),
                "invert_y" | "wheel_invert" | "keyboard_driving" | "flight_mouse" => {
                    if on(v) { "1" } else { "0" }.to_owned()
                }
                "enabled" => {
                    if v == "0" || v.eq_ignore_ascii_case("false") || v.eq_ignore_ascii_case("off")
                    {
                        "0"
                    } else {
                        "1"
                    }
                    .to_owned()
                }
                "vehicle_auto_center" => super::super::auto_center(v)?.to_owned(),
                _ => v.clone(),
            })
        }
    }
}

/// What a file sets, key by key, and what the build is to read for each: (`settings`, `menu`,
/// `controls`) → key → value (`None`: the build's own).
type Meant = BTreeMap<(&'static str, String), Option<String>>;

/// A file that sets every option of the build to something other than its own, written in the
/// ways a hand-made or an older file writes them (another case, a number for a choice, a key's
/// other name), with keys this build does not have; and what each is meant to come to.
fn everything() -> (String, Meant) {
    let c = contract();
    let mut text =
        String::from("[larp-settings]\nformat = larp-settings\nversion = 1\n\n[settings]\n");
    let mut meant: Meant = BTreeMap::new();
    for (i, o) in c.settings.iter().enumerate() {
        let (target, value) = o.choices.last().unwrap();
        let unique = o.choices.iter().filter(|(_, v)| v == value).count() == 1
            && o.choices.iter().position(|(_, v)| v == value) == Some(o.choices.len() - 1);
        let written = match i % 3 {
            0 => target.to_ascii_uppercase(),
            1 if unique && target.parse::<f64>().is_err() => format!("{value}"),
            _ => target.clone(),
        };
        text.push_str(&format!("{} = {written}\n", o.key));
        meant.insert(("settings", o.key.clone()), Some(target.clone()));
    }
    text.push_str("future_option = 7\n");
    meant.insert(("settings", "future_option".into()), Some("7".into()));
    text.push_str(
        "\n[menu]\nstyle = Classic\nsee = 40\ntext = LARGE\nconsole = series-x\nnewer_switch = 2\n",
    );
    for (k, v) in [
        ("style", "classic"),
        ("see", "40"),
        ("text", "large"),
        ("console", "series-x"),
        ("newer_switch", "2"),
    ] {
        meant.insert(("menu", k.into()), Some(v.into()));
    }
    for (i, s) in c.starts.iter().enumerate() {
        if s.store != "Menu"
            || matches!(
                s.key.as_str(),
                "panel_shown" | "graphics_preset" | "stream_budget" | "card_budget"
            )
        {
            continue;
        }
        let v = &s.values[(s.default + 1) % s.values.len()];
        let written = if i % 2 == 0 {
            v.to_ascii_uppercase()
        } else {
            v.clone()
        };
        text.push_str(&format!("{} = {written}\n", s.key));
        meant.insert(("menu", s.key.clone()), Some(v.clone()));
    }
    text.push_str(
        "\n[controls]\nprofile = Classic\nenabled = off\nsensitivity = 1.5\ninvert_y = on\n\
         wheel_invert = yes\nvehicle_auto_center = PC\nkeyboard_driving = 0\nflight_mouse = 0\n",
    );
    for (k, v) in [
        ("enabled", "0"),
        ("sensitivity", "1.50"),
        ("invert_y", "1"),
        ("wheel_invert", "1"),
        ("vehicle_auto_center", "auto"),
        ("keyboard_driving", "0"),
        ("flight_mouse", "0"),
        // A key of the file's own makes the layout Custom, as in the build's import.
        ("profile", "custom"),
    ] {
        meant.insert(("controls", k.into()), Some(v.into()));
    }
    let names: Vec<&str> = c
        .controls
        .iter()
        .flat_map(|_| {
            [
                "F1", "mouse4", "NUM7", "Lbracket", "0x07", "space", "q", "PageUp",
            ]
        })
        .collect();
    for (i, m) in c.controls.iter().enumerate() {
        // Every other control under one of its other names, as an older file has it.
        let line = if i % 2 == 1 {
            m.aliases.first().unwrap_or(&m.key)
        } else {
            &m.key
        };
        let (written, keys) = if i % 7 == 3 {
            ("none".to_owned(), "none".to_owned())
        } else {
            let (a, b) = (names[i % 8], names[(i + 3) % 8]);
            let canon = |n: &str| {
                let vk = keymap::larp_vk(n).unwrap();
                keymap::larp_name(vk).unwrap_or_else(|| format!("0x{vk:02X}"))
            };
            (format!("{a},{b}"), format!("{}, {}", canon(a), canon(b)))
        };
        text.push_str(&format!("{line} = {written}\n"));
        meant.insert(("controls", m.key.clone()), Some(keys));
    }
    for (k, written, keys) in [
        ("confirm", "Enter, F8", Some("Enter, F8")),
        ("map", "none", Some("none")),
        ("melee", "default", None),
    ] {
        text.push_str(&format!("{k} = {written}\n"));
        meant.insert(("controls", k.into()), keys.map(str::to_owned));
    }
    (text, meant)
}

/// What a player's files can look like before an import: a key twice (the build reads the last
/// line), a key under its old name, a menu line in another case, a Classic PC layout with a key
/// under its other name and one the build's import does not know.
const SETTINGS_BEFORE: &str = "[picture]\r\nupscaler = off\r\nframe_generation = 2x\r\n\r\n[untested]\r\nlod_scale = 0.5\r\nupscaler = dlss\r\n";
const MENU_BEFORE: &str = "controls = mnk\nprompts = keys\nstyle = new\n";
const CONTROLS_BEFORE: &str =
    "profile = classic\nmoveup = Q\nsensitivity = 0.75\nwalk_scale = 0.5\n";

#[test]
fn every_setting_of_an_import_reaches_the_build() {
    let (text, meant) = everything();
    let now = Now {
        settings: super::super::linko_menu::ini_values(SETTINGS_BEFORE),
        menu: super::super::linko_menu::menu_style_values(MENU_BEFORE),
        controls: CONTROLS_BEFORE.to_owned(),
        fixed_vars: vec!["LARP_PANEL_SCALE".into(), "LARP_REFLEX".into()],
    };
    let plan = plan_with(&text, &rows(), &now).unwrap();
    assert!(plan.skipped.is_empty(), "{:?}", plan.skipped);
    assert!(plan.ignored.is_empty(), "{:?}", plan.ignored);
    assert_eq!(
        plan.kept,
        [
            "settings.future_option",
            "menu.newer_switch",
            "controls.flight_mouse"
        ]
    );
    assert_eq!(plan.imported.len(), contract().settings.len());
    // Fixed at the start: the player's own lines, and the mouse switch with the mouse and keys.
    assert_eq!(
        plan.fixed,
        ["reflex", "menu.panel_scale", "controls.enabled"]
    );
    let (s, m, c) = applied_texts(&plan, SETTINGS_BEFORE, MENU_BEFORE, CONTROLS_BEFORE);
    let (wanted, unknown, refused) = build::settings(&s);
    let controls = build::controls(&c);
    let mut wrong = Vec::new();
    wrong.extend(
        refused
            .iter()
            .map(|r| format!("settings.ini: the build refuses {r}")),
    );
    for ((place, key), value) in &meant {
        let read = match *place {
            "settings" if contract().settings.iter().any(|o| &o.key == key) => {
                wanted.get(key).cloned().flatten()
            }
            "settings" => unknown.get(key).cloned(),
            "menu" => build::menu(&m, key),
            _ if key == "profile" => Some(controls.profile.to_owned()),
            _ => controls.option(key).or_else(|| controls.keys(key)),
        };
        if &read != value {
            wrong.push(format!(
                "{place}.{key}: the build reads {read:?}, the file meant {value:?}"
            ));
        }
    }
    assert!(wrong.is_empty(), "\n{}", wrong.join("\n"));
    // Each key once, where the build reads it: no second line, no line under the old name.
    assert_eq!(s.matches("upscaler = ").count(), 1, "{s}");
    assert!(!s.contains("lod_scale"), "{s}");
    assert!(!c.contains("moveup = Q"), "{c}");
    // A key the build's import does not have stays as it was.
    assert!(c.contains("walk_scale = 0.5"), "{c}");
    // For the build's own check (scripts/build-link.mjs).
    if let Some(dir) = std::env::var_os("LAUNCHER_LINK_DIR") {
        let dir = std::path::PathBuf::from(dir);
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("settings.ini"), &s).unwrap();
        std::fs::write(dir.join("menu_style.ini"), &m).unwrap();
        std::fs::write(dir.join("controls.ini"), &c).unwrap();
        let expect: String = meant
            .iter()
            .map(|((place, key), value)| {
                format!("{place}\t{key}\t{}\n", value.as_deref().unwrap_or("-"))
            })
            .collect();
        std::fs::write(dir.join("expect.txt"), expect).unwrap();
    }
}

/// The test above fails when a key does not reach the build: a launcher that drops a binding of
/// two keys, as 0.8.26 did, is caught.
#[test]
fn a_key_that_does_not_arrive_fails() {
    let (text, meant) = everything();
    let plan = plan_with(&text, &rows(), &Now::default()).unwrap();
    for key in ["move_up", "enter_vehicle", "soft_trigger"] {
        let mut broken = plan.clone();
        broken.controls.retain(|(k, _)| k != key);
        let (_, _, c) = applied_texts(&broken, "", "", "");
        let read = build::controls(&c).keys(key);
        assert_ne!(&read, &meant[&("controls", key.to_owned())], "{key}: {c}");
    }
    let mut broken = plan.clone();
    broken.changes.retain(|c| c.key != "frame_generation");
    let (s, _, _) = applied_texts(&broken, "", "", "");
    assert_ne!(
        build::settings(&s)
            .0
            .get("frame_generation")
            .cloned()
            .flatten(),
        meant[&("settings", "frame_generation".to_owned())]
    );
}

#[test]
fn a_layout_picked_by_name_is_the_builds_and_keys_of_two_are_taken() {
    let rows = rows();
    let file = "[larp-settings]\nversion = 1\n[controls]\nprofile = modern\n";
    let plan = plan_with(
        file,
        &rows,
        &Now {
            controls: CONTROLS_BEFORE.into(),
            ..Now::default()
        },
    )
    .unwrap();
    let (_, _, c) = applied_texts(&plan, "", "", CONTROLS_BEFORE);
    let read = build::controls(&c);
    assert_eq!(read.profile, "modern", "{c}");
    assert_eq!(read.keys("move_up"), None, "the built-in key, no line: {c}");
    assert!(c.contains("sensitivity = 0.75"), "options stay: {c}");
    // Classic PC: its keys written out, so a file with keys of its own stays Classic.
    let file = "[larp-settings]\nversion = 1\n[controls]\nprofile = classic\n";
    let plan = plan_with(
        file,
        &rows,
        &Now {
            controls: "profile = custom\ncover = F\n".into(),
            ..Now::default()
        },
    )
    .unwrap();
    let (_, _, c) = applied_texts(&plan, "", "", "profile = custom\ncover = F\n");
    let read = build::controls(&c);
    assert_eq!(read.profile, "classic", "{c}");
    assert_eq!(read.keys("cover").as_deref(), Some("Q, Mouse3"));
    assert_eq!(read.keys("enter_vehicle").as_deref(), Some("F, E"));
    // F10's own export of a layout of the player's own: every key, two of them in a line.
    let file = "[larp-settings]\nversion = 1\n[controls]\nprofile = custom\ncover = Q, Mouse3\nenter_vehicle = F, E\n";
    let plan = plan_with(file, &rows, &Now::default()).unwrap();
    assert!(plan.skipped.is_empty(), "{:?}", plan.skipped);
    let (_, _, c) = applied_texts(&plan, "", "", "");
    let read = build::controls(&c);
    assert_eq!(read.keys("cover").as_deref(), Some("Q, Mouse3"), "{c}");
    assert_eq!(read.keys("enter_vehicle").as_deref(), Some("F, E"));
    // A key name the build does not know: not one it takes.
    let plan = plan_with(
        "[larp-settings]\nversion = 1\n[controls]\ncover = Q, Banana\n",
        &rows,
        &Now::default(),
    )
    .unwrap();
    assert_eq!(plan.skipped, [("controls.cover".to_owned(), "value")]);
}

#[test]
fn the_menus_values_are_written_as_the_build_reads_them() {
    let rows = rows();
    let file = "[larp-settings]\nversion = 1\n[menu]\nPROMPTS = x\nprompts = PlayStation\npanel_scale = 100\ntext = small\nperf_overlay = huge\n";
    let now = Now {
        menu: super::super::linko_menu::menu_style_values("panel_scale = 120\ntext = large\n"),
        ..Now::default()
    };
    let plan = plan_with(file, &rows, &now).unwrap();
    let (_, m, _) = applied_texts(&plan, "", "panel_scale = 120\ntext = large\n", "");
    assert_eq!(build::menu(&m, "prompts").as_deref(), Some("playstation"));
    // The build's own value is no line, as its menu writes it.
    assert!(!m.contains("panel_scale") && !m.contains("text"), "{m}");
    assert_eq!(build::menu(&m, "panel_scale").as_deref(), Some("100"));
    assert_eq!(plan.skipped, [("menu.perf_overlay".to_owned(), "value")]);
}

#[test]
fn the_launchers_tables_are_the_builds() {
    let c = contract();
    assert_eq!(c.build, "0.48.36");
    // The Keys page's controls are the build's, by key, other names and built-in key.
    for g in keymap::GAME {
        let m = c
            .controls
            .iter()
            .find(|m| m.key == g.id)
            .unwrap_or_else(|| panic!("{} is not the build's", g.id));
        assert_eq!(m.aliases, g.aliases, "{}", g.id);
        assert_eq!(
            clean_binding(&m.default),
            clean_binding(g.default_text),
            "{}",
            g.id
        );
    }
    let missing: Vec<&str> = c
        .controls
        .iter()
        .filter(|m| keymap::game_control(&m.key).is_none())
        .map(|m| m.key.as_str())
        .collect();
    // Not on the Keys page yet (the import and export take it from the build's list).
    assert_eq!(missing, ["soft_trigger"]);
    let classic: Vec<(String, String)> = keymap::CLASSIC
        .iter()
        .map(|(k, v)| ((*k).to_owned(), (*v).to_owned()))
        .collect();
    assert_eq!(classic, c.classic);
    assert_eq!(keymap::INI_ONLY, c.ini_only.as_slice());
    // The key names: the launcher reads and writes every one the build has.
    let keys: serde_json::Value = serde_json::from_str(CONTRACT).unwrap();
    for pair in keys["keys"].as_array().unwrap() {
        let (vk, name) = (pair[0].as_u64().unwrap() as u16, pair[1].as_str().unwrap());
        assert_eq!(keymap::larp_vk(name), Some(vk), "{name}");
        assert_eq!(clean_binding(name).as_deref(), Some(name), "{name}");
    }
    // The layer's keys are never imported, nor the budgets.
    for key in c
        .layer_keys
        .iter()
        .map(String::as_str)
        .chain(EXCLUDED.iter().copied())
    {
        assert!(excluded(key), "{key}");
    }
    // Every switch of the launch table that F10 also shows is handled in F10's files.
    for (name, key) in [
        ("VICTORY_CONTROLS", "controls"),
        ("VICTORY_PROMPTS", "prompts"),
        ("VICTORY_DISPLAY_MODE", "display_mode"),
    ] {
        let s = c.starts.iter().find(|s| s.key == key).unwrap();
        assert_eq!(
            s.first.as_deref(),
            Some(name.replace("VICTORY_", "LARP_").as_str())
        );
    }
}

#[test]
fn a_settings_key_written_twice_is_changed_where_the_build_reads_it() {
    use super::super::linko_menu::ini_with;
    let before = "[picture]\r\nupscaler = off ; mine\r\n[untested]\r\nupscaler = dlss\r\n";
    let after = ini_with(before, "picture", "upscaler", Some("fsr"));
    assert_eq!(
        build::settings(&after).0.get("upscaler"),
        Some(&Some("fsr".to_owned())),
        "{after}"
    );
    assert_eq!(after.matches("upscaler").count(), 1, "{after}");
}

const BALANCE: &str = include_str!("../../linkoarts/f10/rtx4060-balance.ini");
const MAX_FPS: &str = include_str!("../../linkoarts/f10/rtx4060-max-fps.ini");

/// The `[settings]` lines of a file, as written.
fn settings_of(text: &str) -> Vec<(String, String)> {
    parse(text)
        .unwrap()
        .into_iter()
        .filter(|l| l.section == SETTINGS)
        .map(|l| (l.key, l.value))
        .collect()
}

/// `settings.ini` after a plan is written (as `apply` does).
fn applied(current: &BTreeMap<String, String>, plan: &Plan) -> BTreeMap<String, String> {
    let mut out = current.clone();
    for c in plan.changes.iter().filter(|c| c.place == "settings") {
        match &c.to {
            Some(v) => out.insert(c.key.clone(), v.clone()),
            None => out.remove(&c.key),
        };
    }
    out
}

#[test]
fn the_owners_two_files_import_whole() {
    for rows in [rows_0_48_16(), rows()] {
        for file in [BALANCE, MAX_FPS] {
            let plan = plan(file, &rows, &BTreeMap::new()).unwrap();
            assert!(plan.skipped.is_empty(), "{:?}", plan.skipped);
            assert!(
                plan.ignored.is_empty() && plan.kept.is_empty(),
                "{:?} {:?}",
                plan.ignored,
                plan.kept
            );
            let settings = settings_of(file);
            assert_eq!(settings.len(), 29);
            // Every line is a change, but those that say `default` to a file with nothing.
            let defaults = settings.iter().filter(|(_, v)| v == "default").count();
            assert_eq!(plan.changes.len() + plan.same, settings.len());
            assert_eq!(plan.same, defaults);
            let after = applied(&BTreeMap::new(), &plan);
            for (key, value) in &settings {
                if value != "default" {
                    assert_eq!(after.get(key), Some(value), "{key}");
                }
            }
        }
    }
    let max = plan(MAX_FPS, &rows(), &BTreeMap::new()).unwrap();
    let change = |k: &str| max.changes.iter().find(|c| c.key == k).unwrap().to.clone();
    assert_eq!(change("grass_lod").as_deref(), Some("0.5"));
    assert_eq!(change("texture_detail").as_deref(), Some("2 levels down"));
    assert_eq!(change("frame_generation").as_deref(), Some("3x"));
}

#[test]
fn junk_paths_and_dlls_are_left_out() {
    let rows = rows();
    let file = "\u{feff}[larp-settings]\nformat = larp-settings\nversion = 1\n\n[settings]\n\
        upscaler_mode = Balanced\n\
        grass_lod = 0.50\n\
        resolution = 1440p\n\
        frame_rate = 61\n\
        no_such_option = 3\n\
        pipeline_cache_dir = D:\\cache\n\
        stream_budget = 4096\n\
        dlss_dll = nvngx.dll\n\
        texture_detail = C:\\Windows\\evil\n\
        water_quality = medium ; a comment\n\
        water_quality = high\n\
        [menu]\nstyle = classic\n[controls]\nprofile = modern\n[other]\nx = 1\n";
    let mut current = BTreeMap::new();
    current.insert("upscaler_mode".to_owned(), "balanced".to_owned());
    let plan = plan(file, &rows, &current).unwrap();
    let to = |k: &str| {
        plan.changes
            .iter()
            .find(|c| c.key == k)
            .map(|c| c.to.clone())
    };
    // Any case, a number written another way, a size by its shorthand; the last line wins.
    assert_eq!(plan.same, 1, "upscaler_mode is balanced already");
    assert_eq!(to("grass_lod"), Some(Some("0.5".into())));
    assert_eq!(to("resolution"), Some(Some("2560x1440".into())));
    assert_eq!(to("water_quality"), Some(Some("high".into())));
    // A key of a newer build: kept as written.
    assert_eq!(to("no_such_option"), Some(Some("3".into())));
    assert_eq!(plan.kept, ["settings.no_such_option"]);
    // And the menu's and the controls' keys, into F10's own files.
    let place = |k: &str| plan.changes.iter().find(|c| c.key == k).map(|c| c.place);
    assert_eq!(place("style"), Some("menu"));
    assert_eq!(place("profile"), Some("controls"));
    assert_eq!(plan.changes.len(), 6);
    let skipped: BTreeMap<&str, &str> = plan
        .skipped
        .iter()
        .map(|(k, why)| (k.as_str(), *why))
        .collect();
    assert_eq!(skipped.get("settings.frame_rate"), Some(&"value"));
    assert_eq!(skipped.get("settings.pipeline_cache_dir"), Some(&"machine"));
    assert_eq!(skipped.get("settings.stream_budget"), Some(&"machine"));
    assert_eq!(skipped.get("settings.dlss_dll"), Some(&"machine"));
    assert_eq!(skipped.get("settings.texture_detail"), Some(&"path"));
    assert_eq!(plan.ignored, ["other.x"]);
    // Not a settings file, or a newer one.
    assert_eq!(
        parse("[settings]\nwater_quality = high\n").unwrap_err(),
        "not_settings"
    );
    assert_eq!(
        parse("[larp-settings]\nformat = other\nversion = 1\n").unwrap_err(),
        "not_settings"
    );
    assert_eq!(
        parse("[larp-settings]\nversion = 2\n").unwrap_err(),
        "newer"
    );
    // An older build's key under its old name.
    let old = "[larp-settings]\nversion = 1\n[settings]\nlod_scale = 0.75\ntex_lod_scale_hd = 2\n";
    let keys: Vec<String> = super::plan(old, &rows, &BTreeMap::new())
        .unwrap()
        .changes
        .into_iter()
        .map(|c| c.key)
        .collect();
    assert_eq!(
        keys,
        ["object_detail_distance", "texture_distance_hd_models"]
    );
}

/// The owner's file of 14 Dec 2026 (115 settings, 62 of them `default`, 22 of the menu, 7 of
/// the controls): "import through the launcher does not work".
const OWNER: &str = include_str!("../../linkoarts/f10/min-distance-water-cars.ini");

#[test]
fn every_key_of_an_import_is_in_f10s_files_and_stays_at_play() {
    use super::super::linko_menu::{chosen_in, ini_values, menu_style_values, table_into_ini};
    let rows = rows();
    // What the launcher had written from the build's table before.
    let before =
        "[picture]\r\nupscaler = off\r\nframe_generation = 2x\r\ntexture_detail = 1 level down\r\n";
    let now = Now {
        settings: ini_values(before),
        ..Now::default()
    };
    let plan = plan_with(OWNER, &rows, &now).unwrap();
    assert!(
        plan.skipped.is_empty() && plan.ignored.is_empty() && plan.kept.is_empty(),
        "{:?} {:?} {:?}",
        plan.skipped,
        plan.ignored,
        plan.kept
    );
    // Only the keys with a value of their own: `default` is left to the build's table (DLSS).
    assert_eq!(plan.imported.len(), 115 - 62);
    assert_eq!(plan.table, ["upscaler"]);
    let (s, m, c) = applied_texts(&plan, before, "", "");
    let (settings, menu) = (ini_values(&s), menu_style_values(&m));
    let controls = build::controls(&c);
    let mut section = "";
    for line in OWNER.lines() {
        let t = line.split(';').next().unwrap().trim();
        if let Some(name) = t.strip_prefix('[').and_then(|r| r.strip_suffix(']')) {
            section = match name {
                "settings" => "s",
                "menu" => "m",
                "controls" => "c",
                _ => "",
            };
            continue;
        }
        let Some((k, v)) = t.split_once('=') else {
            continue;
        };
        let (k, v) = (k.trim(), v.trim());
        match section {
            "s" if v == "default" => {
                let have = settings.get(k);
                assert!(have.is_none_or(|h| h == "default"), "{k} = {have:?}");
            }
            "s" => assert_eq!(settings.get(k).map(String::as_str), Some(v), "settings {k}"),
            // The build's own values are no line in its menu file, as its menu writes them.
            "m" => assert_eq!(build::menu(&m, k).as_deref(), Some(v), "menu {k}"),
            "c" if k == "profile" => assert_eq!(controls.profile, v),
            "c" => assert_eq!(controls.option(k).as_deref(), Some(v), "controls {k}"),
            _ => {}
        }
    }
    assert!(menu.len() <= 22);
    assert_eq!(controls.profile, "classic");
    // At Play, the build's table for this card and mode: nothing of it goes over a value the file
    // has, and it fills what the file leaves at `default` (its DLSS: the export was made with it).
    let table: BTreeMap<String, String> = [
        ("VICTORY_UPSCALER", "dlss"),
        ("VICTORY_UPSCALER_SCALE", "0.58"),
        ("VICTORY_FRAME_GENERATION", "2x"),
        ("VICTORY_TEXTURE_DETAIL", "1"),
        ("VICTORY_REFLEX", "on"),
    ]
    .iter()
    .map(|(k, v)| ((*k).to_owned(), (*v).to_owned()))
    .collect();
    let imported: std::collections::BTreeSet<String> = plan.imported.iter().cloned().collect();
    let (writes, handled) = table_into_ini(&table, &rows, &settings, &imported);
    assert_eq!(
        writes,
        [(
            "upscaler".to_owned(),
            "picture".to_owned(),
            Some("dlss".to_owned())
        )],
        "the file's `upscaler = default` with `upscaler_mode = balanced`: DLSS, as when exported"
    );
    let chosen = chosen_in(&s, &m, &imported);
    for name in table.keys() {
        assert!(
            handled.contains(name) || chosen.contains(&name.as_str()),
            "{name} would be a variable of the start, fixing F10's row"
        );
    }
    // The file's own values stay: its MVFG 3x, its textures two levels down.
    for (key, value) in [
        ("frame_generation", "3x"),
        ("frame_generator", "mvfg"),
        ("texture_detail", "2 levels down"),
        ("upscaler_mode", "balanced"),
    ] {
        assert_eq!(settings.get(key).map(String::as_str), Some(value), "{key}");
        assert!(!writes.iter().any(|(k, ..)| k == key), "{key}");
    }
}

#[test]
fn an_export_imports_back_to_the_same() {
    let rows = rows();
    let (file, _) = everything();
    let plan0 = plan_with(&file, &rows, &Now::default()).unwrap();
    let (s, m, c) = applied_texts(&plan0, "", "", "");
    let mut current = super::super::linko_menu::ini_values(&s);
    // A path or a budget in settings.ini by hand never goes out.
    current.insert("pipeline_cache_dir".into(), "D:\\cache".into());
    current.insert("stream_budget".into(), "4096".into());
    let menu = super::super::linko_menu::menu_style_values(&m);
    let pc = "NVIDIA GeForce RTX 4060 8 GB + AMD Ryzen 5 7500F, 32 GB RAM; exported from LinkoArts Launcher 0.8.27 and build v0.48.31.";
    let text = export(&rows, &current, &menu, &c, pc);
    assert!(text.starts_with(HEAD));
    assert!(text
        .contains("\n; LinkoArts: NVIDIA GeForce RTX 4060 8 GB + AMD Ryzen 5 7500F, 32 GB RAM;"));
    assert!(
        !text.contains("D:\\")
            && !text.contains("stream_budget")
            && !text.contains("pipeline_cache_dir")
    );
    assert!(
        text.contains("\nfuture_option = 7\n"),
        "a key this build does not have goes out too"
    );
    assert!(text.contains("\n[menu]\n") && text.contains("\n[controls]\nprofile = custom\n"));
    // Into fresh files: the same as the build reads them; into the ones it came from: nothing.
    let back = plan_with(&text, &rows, &Now::default()).unwrap();
    assert!(
        back.skipped.is_empty() && back.ignored.is_empty(),
        "{:?} {:?}",
        back.skipped,
        back.ignored
    );
    let (s2, m2, c2) = applied_texts(&back, "", "", "");
    assert_eq!(build::settings(&s2).0, build::settings(&s).0);
    for start in &contract().starts {
        assert_eq!(
            build::menu(&m2, &start.key),
            build::menu(&m, &start.key),
            "{}",
            start.key
        );
    }
    let (a, b) = (build::controls(&c2), build::controls(&c));
    assert_eq!(a.profile, b.profile);
    for k in contract().controls.iter().map(|m| m.key.as_str()).chain([
        "sensitivity",
        "invert_y",
        "enabled",
    ]) {
        assert_eq!(
            a.option(k).or_else(|| a.keys(k)),
            b.option(k).or_else(|| b.keys(k)),
            "{k}"
        );
    }
    let again = plan_with(
        &text,
        &rows,
        &Now {
            settings: current.clone(),
            menu: menu.clone(),
            controls: c.clone(),
            fixed_vars: Vec::new(),
        },
    )
    .unwrap();
    assert!(again.changes.is_empty(), "{:?}", again.changes);
}

#[test]
fn the_pc_line_names_the_card_processor_and_memory() {
    let system = crate::system::SystemInfo {
        gpus: vec![
            crate::system::Gpu {
                name: "Intel(R) UHD Graphics 770".into(),
                vendor: crate::system::Vendor::Intel,
                vram_gb: Some(0.1),
            },
            crate::system::Gpu {
                name: "NVIDIA GeForce RTX 4060".into(),
                vendor: crate::system::Vendor::Nvidia,
                vram_gb: Some(7.6),
            },
        ],
        ram_gb: Some(31.8),
        cpu: Some("AMD Ryzen 5 7500F 6-Core Processor ".into()),
        ..Default::default()
    };
    let line = pc_line(&system, Some("v0.48.16"));
    assert!(line.starts_with("NVIDIA GeForce RTX 4060 8 GB + AMD Ryzen 5 7500F 6-Core Processor, 32 GB RAM; exported from LinkoArts Launcher "), "{line}");
    assert!(line.ends_with(" and build v0.48.16."));
    let line = pc_line(&crate::system::SystemInfo::default(), None);
    assert!(line.starts_with("exported from LinkoArts Launcher "));
}

#[test]
fn an_import_while_playing_says_what_waits_for_the_next_start() {
    let when = |key: &str| {
        contract()
            .settings
            .iter()
            .find(|o| o.key == key)
            .unwrap()
            .when
            .clone()
    };
    // The build's own words for when each takes effect, as it gives them in a game that runs.
    assert_eq!(when("frame_generation"), "now");
    assert_eq!(when("resolution"), "start");
    let file = "[larp-settings]\nversion = 1\n[settings]\nresolution = 1080p\nframe_generation = 4x\n\
        frame_generator = mvfg\nfuture_option = 1\n[menu]\nprompts = xbox\npanel_scale = 120\nstyle = classic\n\
        [controls]\ncover = Q, Mouse3\nsensitivity = 2\nvehicle_auto_center = auto\n";
    let plan = plan_with(file, &rows(), &Now::default()).unwrap();
    let mut later = plan.later.clone();
    later.sort();
    assert_eq!(
        later,
        [
            "controls.vehicle_auto_center",
            "future_option",
            "menu.prompts",
            "resolution"
        ]
    );
    assert!(plan.untested_now.is_empty(), "{:?}", plan.untested_now);
    // The tinted see-through shadows wait for the next start (0x7b5799), even alone.
    assert_eq!(when("shadow_alpha_tinted_shadows"), "start");
    let tinted = plan_with(
        "[larp-settings]\nversion = 1\n[settings]\nshadow_alpha_tinted_shadows = on\n",
        &rows(),
        &Now::default(),
    )
    .unwrap();
    assert!(tinted.untested_now.is_empty());
    assert_eq!(tinted.later, ["shadow_alpha_tinted_shadows"]);
    // An untested option taken at once: alone it goes in at once (and the window says so); in a
    // batch with another key, at the next start.
    let untested = contract()
        .settings
        .iter()
        .find(|o| o.section == "untested" && o.when == "now")
        .unwrap();
    let value = &untested.choices.last().unwrap().0;
    let alone = format!(
        "[larp-settings]\nversion = 1\n[settings]\n{} = {value}\n",
        untested.key
    );
    let alone = plan_with(&alone, &rows(), &Now::default()).unwrap();
    assert_eq!(alone.untested_now, std::slice::from_ref(&untested.key));
    assert!(alone.later.is_empty());
    let batch = format!(
        "[larp-settings]\nversion = 1\n[settings]\n{} = {value}\nreflex = on\n",
        untested.key
    );
    let batch = plan_with(&batch, &rows(), &Now::default()).unwrap();
    assert!(batch.untested_now.is_empty());
    assert_eq!(batch.later, std::slice::from_ref(&untested.key));
    // What it leaves F10's frame generation at, for the window's warning on an RTX 20 or 30.
    assert_eq!(
        plan.frames,
        (Some("mvfg".to_owned()), Some("4x".to_owned()))
    );
    let plan = plan_with(
        "[larp-settings]\nversion = 1\n[settings]\nreflex = on\n",
        &rows(),
        &Now {
            settings: [("frame_generation".to_owned(), "3x".to_owned())].into(),
            ..Now::default()
        },
    )
    .unwrap();
    assert_eq!(plan.frames, (None, Some("3x".to_owned())));
}

/// 19 Dec 2026: a file with `frame_generation = default` made the player's 3x the launcher's 2x
/// (52 pictures a second shown instead of 100 in the same place). What F10 has stays; with
/// nothing in F10 the launcher's set is put at Play, as before.
#[test]
fn a_default_frame_generation_of_an_import_leaves_what_f10_has() {
    use super::super::linko_menu::{chosen_in, ini_values, table_into_ini};
    let rows = rows();
    let file = OWNER
        .replace("frame_generation = 3x", "frame_generation = default")
        .replace("frame_generator = mvfg", "frame_generator = default");
    assert_ne!(file, OWNER);
    let table: BTreeMap<String, String> = [("VICTORY_FRAME_GENERATION", "2x")]
        .iter()
        .map(|(k, v)| ((*k).to_owned(), (*v).to_owned()))
        .collect();

    // The player chose 3x by DLSS in F10.
    let before = "[picture]\r\nframe_generation = 3x\r\nframe_generator = dlss\r\n";
    let now = Now {
        settings: ini_values(before),
        ..Now::default()
    };
    let plan = plan_with(&file, &rows, &now).unwrap();
    assert_eq!(plan.yours, ["frame_generation", "frame_generator"]);
    assert!(!plan.table.iter().any(|k| k.starts_with("frame_gen")));
    assert!(!plan.changes.iter().any(|c| c.key.starts_with("frame_gen")));
    let (s, m, _) = applied_texts(&plan, before, "", "");
    let settings = ini_values(&s);
    assert_eq!(
        settings.get("frame_generation").map(String::as_str),
        Some("3x")
    );
    assert_eq!(
        settings.get("frame_generator").map(String::as_str),
        Some("dlss")
    );
    let imported: std::collections::BTreeSet<String> = plan.imported.iter().cloned().collect();
    let (writes, _) = table_into_ini(&table, &rows, &settings, &imported);
    assert!(writes.is_empty(), "{writes:?}");
    assert!(chosen_in(&s, &m, &imported).contains(&"VICTORY_FRAME_GENERATION"));

    // Nothing chosen in F10: the launcher's set, at Play.
    let plan = plan_with(&file, &rows, &Now::default()).unwrap();
    assert!(plan.yours.is_empty());
    assert!(plan.table.contains(&"frame_generation".to_owned()));
    let (s, _, _) = applied_texts(&plan, "", "", "");
    let settings = ini_values(&s);
    let imported: std::collections::BTreeSet<String> = plan.imported.iter().cloned().collect();
    let (writes, _) = table_into_ini(&table, &rows, &settings, &imported);
    assert_eq!(
        writes,
        [(
            "frame_generation".to_owned(),
            "picture".to_owned(),
            Some("2x".to_owned())
        )]
    );
}

/// A report says what the start plays at: the variables of the start that are settings, what
/// F10 sets, F10's options that are not the build's, the device, the layout and only the keys
/// changed. Never a folder, a path, a sign-in or the player's name.
#[test]
fn a_report_says_what_the_start_plays_at_and_nothing_private() {
    let vars: Vec<(String, String)> = [
        ("LARP_UPSCALER", "dlss"),
        ("LARP_FRAME_GENERATION", "3x"),
        ("LARP_RESOLUTION", "1920x1080"),
        ("VICTORY_CARD_BUDGET", "6144"),
        ("VICTORY_GAME_DIR", "D:\\Games\\Game"),
        (
            "VICTORY_DATA_DIR",
            "C:\\Users\\Ivan\\AppData\\Local\\VIctory\\data-coolfox",
        ),
        ("VICTORY_CONTROLS_INI", "C:\\Users\\Ivan\\controls.ini"),
        ("VICTORY_SOME_TOKEN", "abc"),
        ("PATH", "C:\\Windows"),
        ("USERNAME", "Ivan"),
    ]
    .into_iter()
    .map(|(n, v)| (n.to_owned(), v.to_owned()))
    .collect();
    let settings = "[picture]\nupscaler = dlss\nupscaler_mode = balanced\nframe_rate = default\nresolution = 1920x1080\npipeline_cache_dir = C:\\Users\\Ivan\\cache\n[untested]\ntexture_quality = 2\n";
    let menu = "controls = pad\nprompts = playstation\ncard_budget = 6144\nperf_overlay = 0\n";
    let controls = "profile = custom\njump = X\nmove_up = W\nsensitivity = 1.5\n";
    let lines = report_lines(settings, menu, controls, &vars);
    let all = lines.join("\n");
    assert!(all.contains("LARP_UPSCALER=dlss") && all.contains("LARP_FRAME_GENERATION=3x"));
    assert!(all.contains("LARP_RESOLUTION=1920x1080") && all.contains("VICTORY_CARD_BUDGET=6144"));
    assert!(all.contains("upscaler=dlss") && all.contains("upscaler_mode=balanced"));
    assert!(all.contains("texture_quality=2"));
    // `default` is no setting of the player's; the build's own default of an option is not news.
    assert!(!all.contains("frame_rate="));
    assert!(!all.contains("perf_overlay"));
    assert!(all.contains("controls=pad") && all.contains("prompts=playstation"));
    assert!(all.contains("card_budget=6144"));
    assert!(all.contains("device: gamepad") && all.contains("layout=custom"));
    assert!(all.contains("sensitivity=1.50"));
    // Only the keys changed: W is move_up's own key.
    assert!(all.contains("jump=X") && !all.contains("move_up="));
    for private in [
        "Ivan",
        "Users",
        "Games",
        "TOKEN",
        "abc",
        "pipeline_cache_dir",
        "PATH=",
    ] {
        assert!(!all.contains(private), "{private} in {all}");
    }
    // Nothing set anywhere: each line says none, and the device is the game's choice.
    let empty = report_lines("", "", "", &[]).join("\n");
    assert!(empty.contains("Start variables: none") && empty.contains("device: auto"));
    assert!(empty.contains("Keys changed from the layout: none"));
}
