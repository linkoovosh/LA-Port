//! LinkoArts Launcher's link check, controls side (put into a copy of the build by
//! `scripts/build-link.mjs` as `crates/larp-hle/src/modules/gameinput/mouse/launcher_link.rs`;
//! never part of the build):
//!
//! - `launcher_link_dump`: the controls the build reads from `controls.ini`, their aliases, the
//!   Classic PC layout and the key names, as JSON, into `$LAUNCHER_LINK_OUT/controls.json`.
//! - `launcher_link_check`: the `controls.ini` the launcher wrote (`$LAUNCHER_LINK_DIR`), read the
//!   way the build reads it at its start, against `expect.txt` (`controls <TAB> key <TAB> value`).

use std::collections::HashMap;
use std::fmt::Write as _;
use std::path::PathBuf;

use super::{
    AutoCenterMode, CLASSIC_PRESET, CONTROLS, INI_ONLY_BINDINGS, MAX_SENS, MIN_SENS, PRESET_ADDITIONS, configured_keys,
    load_profile, parse_ini_text, parse_vk, vk_name,
};

fn text(s: &str) -> String {
    format!("\"{}\"", s.replace('\\', "\\\\").replace('"', "\\\""))
}

fn list<T>(items: impl IntoIterator<Item = T>, f: impl Fn(T) -> String) -> String {
    format!("[{}]", items.into_iter().map(f).collect::<Vec<_>>().join(","))
}

#[test]
#[ignore = "run by scripts/build-link.mjs"]
fn launcher_link_dump() {
    let out = PathBuf::from(std::env::var_os("LAUNCHER_LINK_OUT").expect("LAUNCHER_LINK_OUT"));
    std::fs::create_dir_all(&out).unwrap();
    let mut json = String::from("{");
    let controls = list(CONTROLS.iter(), |m| {
        format!(
            "{{\"key\":{},\"aliases\":{},\"names\":{},\"default\":{}}}",
            text(m.key),
            list(m.aliases.iter(), |a| text(a)),
            list(m.binding_names(), text),
            text(m.default_text),
        )
    });
    write!(json, "\"controls\":{controls},").unwrap();
    write!(json, "\"ini_only\":{},", list(INI_ONLY_BINDINGS.iter(), |k| text(k))).unwrap();
    write!(json, "\"classic\":{},", list(CLASSIC_PRESET.iter(), |(k, v)| format!("[{},{}]", text(k), text(v)))).unwrap();
    write!(json, "\"additions\":{},", list(PRESET_ADDITIONS.iter(), |k| text(k))).unwrap();
    write!(json, "\"sens\":[{MIN_SENS},{MAX_SENS}],").unwrap();
    // Every key code the build names, with its name.
    let names = list((1u8..=255).filter(|vk| parse_vk(&vk_name(*vk)) == Some(*vk)), |vk| {
        format!("[{vk},{}]", text(&vk_name(vk)))
    });
    write!(json, "\"keys\":{names}").unwrap();
    json.push('}');
    std::fs::write(out.join("controls.json"), json).unwrap();
}

fn on_off(v: &str) -> bool {
    v == "1" || v.eq_ignore_ascii_case("true") || v.eq_ignore_ascii_case("on")
}

#[test]
#[ignore = "run by scripts/build-link.mjs"]
fn launcher_link_check() {
    let dir = PathBuf::from(std::env::var_os("LAUNCHER_LINK_DIR").expect("LAUNCHER_LINK_DIR"));
    let mut raw = super::decode_controls(&std::fs::read(dir.join("controls.ini")).expect("controls.ini"));
    let mut entries: HashMap<String, String> = parse_ini_text(&raw);
    // As the start reads it (`load` in mouse.rs): the profile first, Classic PC's keys filled in.
    let profile = load_profile(&mut raw, &mut entries);
    let expect = std::fs::read_to_string(dir.join("expect.txt")).expect("expect.txt");
    let mut failed = Vec::new();
    let mut checked = 0;
    for line in expect.lines() {
        let mut parts = line.splitn(3, '\t');
        let (Some("controls"), Some(key), Some(value)) = (parts.next(), parts.next(), parts.next()) else {
            continue;
        };
        checked += 1;
        let got: Option<String> = match key {
            "profile" => Some(profile.as_str().to_owned()),
            "sensitivity" => entries
                .get("sensitivity")
                .or_else(|| entries.get("mouse_sensitivity"))
                .and_then(|s| s.parse::<f32>().ok())
                .filter(|v| v.is_finite() && *v >= 0.01)
                .map(|v| format!("{v:.2}")),
            "invert_y" | "wheel_invert" | "keyboard_driving" | "flight_mouse" => {
                entries.get(key).map(|v| if on_off(v) { "1" } else { "0" }.to_owned())
            }
            "enabled" => entries
                .get(key)
                .map(|v| if v == "0" || v.eq_ignore_ascii_case("false") || v.eq_ignore_ascii_case("off") { "0" } else { "1" }.to_owned()),
            "vehicle_auto_center" => entries.get(key).and_then(|v| AutoCenterMode::parse(v)).map(|m| m.ini_value().to_owned()),
            key => match CONTROLS.iter().find(|m| m.key == key) {
                Some(m) => configured_keys(&entries, m.binding_names()).map(|keys| {
                    if keys.is_empty() { "none".to_owned() } else { keys.into_iter().map(vk_name).collect::<Vec<_>>().join(", ") }
                }),
                None if INI_ONLY_BINDINGS.contains(&key) => configured_keys(&entries, [key]).map(|keys| {
                    if keys.is_empty() { "none".to_owned() } else { keys.into_iter().map(vk_name).collect::<Vec<_>>().join(", ") }
                }),
                // Any other line: kept as written.
                None => entries.get(key).cloned(),
            },
        };
        let meant = (value != "-").then(|| value.to_owned());
        if got != meant {
            failed.push(format!("controls.{key}: the build reads {got:?}, the launcher meant {meant:?}"));
        }
    }
    println!("launcher link, controls: {checked} keys checked, {} wrong", failed.len());
    assert!(failed.is_empty(), "\n{}", failed.join("\n"));
}
