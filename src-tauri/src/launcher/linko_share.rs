//! F10's settings to and from a file, on the Mode tab of a build on larp (the owner's word of
//! 14 Dec 2026: "import and export of settings, like these files").
//!
//! The file is the one F10's own export writes (`larp_hle::settings::share`): `[larp-settings]`
//! with `format = larp-settings` and `version = 1`, then `[settings] key = value`. Read by the
//! same rules as F10's import: the last line of a key counts; a key F10 does not have is ignored;
//! a value it does not take (by its text, any case, or as a number of one of its values) is
//! skipped; so is anything machine-specific (folders, paths, DLLs, devices, memory budgets),
//! even when a hand-made file has it. The keys and values are the build's own, from its
//! `menu-items` list (`linko_menu::larp_rows_with_values`). Only `[settings]` is the launcher's
//! to write (`settings.ini`); `[menu]` and `[controls]` are F10's own import's.

use std::collections::BTreeMap;
use std::path::Path;

use serde::Serialize;

use super::linko_menu::F10Row;

/// The format's name and the version read and written.
const FORMAT: &str = "larp-settings";
const VERSION: u32 = 1;
const HEADER: &str = "larp-settings";
const SETTINGS: &str = "settings";
/// A file larger than this is no settings file.
const MAX_BYTES: u64 = 1 << 20;

/// F10's own words at the top of an export.
const HEAD: &str = "; LarpCity settings export (F10 menu). Share this file and import it with\n\
; F10 > Import settings (Picture tab; Display tab in the new look).\n\
; Never in it: folders (pipeline cache), paths, DLLs, device names,\n\
; memory budgets. Unknown keys are ignored and invalid values skipped.\n";

/// The layer's own keys (folders) and the memory budgets: never in a file (larp's `LAYER_KEYS`
/// and share.rs `EXCLUDED`).
const EXCLUDED: &[&str] = &[
    "pipeline_cache_dir",
    "keep_graphics_pipelines",
    "preload_threads",
    "stream_budget",
    "card_budget",
];

/// Keys larp renamed (old, new), as its `RENAMED_KEYS` lists them: a file of an older build
/// names them the old way.
const RENAMED: &[(&str, &str)] = &[
    ("lod_scale", "object_detail_distance"),
    ("tex_lod_scale_global", "texture_distance_all"),
    ("tex_lod_scale_mat_high", "texture_distance_high_mat"),
    ("tex_lod_scale_mat_med", "texture_distance_medium_mat"),
    ("tex_lod_scale_mat_low", "texture_distance_low_mat"),
    ("tex_lod_scale_buildings", "texture_distance_buildings"),
    ("tex_lod_scale_objects", "texture_distance_objects"),
    ("tex_lod_scale_hd", "texture_distance_hd_models"),
    ("tex_lod_scale_orphan_hd", "texture_distance_lone_hd"),
    ("tex_lod_scale_lod", "texture_distance_distant"),
    ("tex_lod_scale_slod1", "texture_distance_far_1"),
    ("tex_lod_scale_slod2", "texture_distance_far_2"),
    ("tex_lod_scale_slod3", "texture_distance_far_3"),
    ("tex_lod_scale_slod4", "texture_distance_far_4"),
    ("max_tex_upgrades_per_frame", "texture_upgrades_a_frame"),
    ("decoration_resolution_shift", "decoration_texture_shift"),
    ("manual_mip_bias", "texture_level_bias"),
];

/// Whether `key` is machine-specific: by name, or by looking like a folder, a path, a library or
/// a device (share.rs `excluded`).
fn excluded(key: &str) -> bool {
    let k = key.to_ascii_lowercase();
    EXCLUDED.contains(&k.as_str())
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
/// case, one of the title's sizes by its shorthand, or a number one of them is; `Some(None)` for
/// `default`, `None` if it takes none (larp's `settings::parse`).
fn value_for(value: &str, values: &[String]) -> Option<Option<String>> {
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
    values
        .iter()
        .find(|v| v.parse::<f64>().is_ok_and(|m| (m - n).abs() < 1e-4))
        .map(|v| Some(v.clone()))
}

/// A row an import changes: its key and section, the value now and the one it gets (`None`:
/// back to the build's default).
#[derive(Clone, Debug, PartialEq, Eq, Serialize)]
pub(crate) struct Change {
    pub key: String,
    #[serde(skip)]
    pub section: String,
    pub from: Option<String>,
    pub to: Option<String>,
}

/// What an import will do, checked; nothing is written yet.
#[derive(Debug, Default, PartialEq, Eq, Serialize)]
pub(crate) struct Plan {
    /// The rows whose value changes.
    pub changes: Vec<Change>,
    /// Rows the file sets to what they have already.
    pub same: usize,
    /// Keys left out and why: `machine` (machine-specific), `path`, `value` (not a value it
    /// takes), `f10_only` (`[menu]`, `[controls]`: F10's own import's).
    pub skipped: Vec<(String, &'static str)>,
    /// Keys this build does not have (a newer or older build's).
    pub ignored: Vec<String>,
}

/// The value a row has in `settings.ini` now (`None`: the build's default).
fn now_of(current: &BTreeMap<String, String>, key: &str) -> Option<String> {
    let old = RENAMED
        .iter()
        .find(|(_, new)| *new == key)
        .map(|(old, _)| *old);
    current
        .get(key)
        .or_else(|| old.and_then(|old| current.get(old)))
        .filter(|v| !v.trim().is_empty() && !v.eq_ignore_ascii_case("default"))
        .cloned()
}

/// Checks a file's text against the build's rows and `settings.ini` now (share.rs `plan`).
pub(crate) fn plan(
    text: &str,
    rows: &[F10Row],
    current: &BTreeMap<String, String>,
) -> Result<Plan, String> {
    let lines = parse(text)?;
    // Of a key written twice the last line counts.
    let mut seen = std::collections::HashSet::new();
    let mut kept: Vec<&Line> = lines
        .iter()
        .rev()
        .filter(|l| seen.insert((l.section.as_str(), l.key.as_str())))
        .collect();
    kept.reverse();
    let mut plan = Plan::default();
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
        if l.section != SETTINGS {
            plan.skipped.push((name, "f10_only"));
            continue;
        }
        let key = RENAMED
            .iter()
            .find(|(old, _)| *old == l.key)
            .map_or(l.key.as_str(), |(_, new)| *new);
        let Some((key, section, values, _)) = rows.iter().find(|(k, ..)| k == key) else {
            plan.ignored.push(name);
            continue;
        };
        let Some(to) = value_for(&l.value, values) else {
            plan.skipped.push((name, "value"));
            continue;
        };
        let from = now_of(current, key);
        if from.as_deref().map(str::to_ascii_lowercase)
            == to.as_deref().map(str::to_ascii_lowercase)
        {
            plan.same += 1;
        } else {
            plan.changes.push(Change {
                key: key.clone(),
                section: section.clone(),
                from,
                to,
            });
        }
    }
    Ok(plan)
}

/// The text of an export: F10's own head, a line on the PC it came from (`pc`), and every row of
/// the build with its value in `settings.ini` (`default` where it has none).
pub(crate) fn export(rows: &[F10Row], current: &BTreeMap<String, String>, pc: &str) -> String {
    let mut out = String::from(HEAD);
    out.push_str(";\n");
    let pc: String = pc.chars().filter(|c| !c.is_control()).collect();
    out.push_str(&format!("; LinkoArts: {pc}\n\n"));
    out.push_str(&format!(
        "[{HEADER}]\nformat = {FORMAT}\nversion = {VERSION}\n\n[{SETTINGS}]\n"
    ));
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

/// Writes a plan's changes into the build's `settings.ini` (F10's file), at once: from the next
/// start (F10 reads it at the game's start).
pub(crate) fn apply(plan: &Plan) -> Result<(), String> {
    use super::linko_menu::{ini_values, ini_with, ini_without, write_ini};
    let file = super::linko::larp_settings_file();
    let mut text = std::fs::read_to_string(&file).unwrap_or_default();
    for c in &plan.changes {
        // A line under the key's old name would say the setting twice.
        if let Some((old, _)) = RENAMED.iter().find(|(_, new)| *new == c.key) {
            if ini_values(&text).contains_key(*old) {
                text = ini_without(&text, &[old]);
            }
        }
        text = ini_with(&text, &c.section, &c.key, c.to.as_deref());
    }
    write_ini(&file, &text)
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
mod tests {
    use super::*;

    /// F10's rows of build 0.48.16 (`menu-items`, the keys, sections and values only).
    fn rows() -> Vec<F10Row> {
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
        for c in &plan.changes {
            match &c.to {
                Some(v) => out.insert(c.key.clone(), v.clone()),
                None => out.remove(&c.key),
            };
        }
        out
    }

    #[test]
    fn the_owners_two_files_import_whole() {
        let rows = rows();
        for file in [BALANCE, MAX_FPS] {
            let plan = plan(file, &rows, &BTreeMap::new()).unwrap();
            assert!(plan.skipped.is_empty(), "{:?}", plan.skipped);
            assert!(plan.ignored.is_empty(), "{:?}", plan.ignored);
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
        let max = plan(MAX_FPS, &rows, &BTreeMap::new()).unwrap();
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
            [menu]\nstyle = classic\n[controls]\nprofile = modern\n";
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
        assert_eq!(plan.changes.len(), 3);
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
        assert_eq!(skipped.get("menu.style"), Some(&"f10_only"));
        assert_eq!(skipped.get("controls.profile"), Some(&"f10_only"));
        assert_eq!(plan.ignored, ["settings.no_such_option"]);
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
        let old = "[larp-settings]\nversion = 1\n[settings]\nlod_scale = 0.75\n";
        assert_eq!(
            super::plan(old, &rows, &BTreeMap::new()).unwrap().changes[0].key,
            "object_detail_distance"
        );
    }

    #[test]
    fn an_export_imports_back_to_the_same() {
        let rows = rows();
        let imported = applied(
            &BTreeMap::new(),
            &plan(BALANCE, &rows, &BTreeMap::new()).unwrap(),
        );
        let mut current = imported.clone();
        // A path or a budget in settings.ini by hand never goes out.
        current.insert("pipeline_cache_dir".into(), "D:\\cache".into());
        current.insert("stream_budget".into(), "4096".into());
        let text = export(&rows, &current, "NVIDIA GeForce RTX 4060 8 GB + AMD Ryzen 5 7500F, 32 GB RAM; exported from LinkoArts Launcher 0.8.9 and build v0.48.16.");
        assert!(text.starts_with(HEAD));
        assert!(text.contains(
            "\n; LinkoArts: NVIDIA GeForce RTX 4060 8 GB + AMD Ryzen 5 7500F, 32 GB RAM;"
        ));
        assert!(
            !text.contains("D:\\")
                && !text.contains("stream_budget")
                && !text.contains("pipeline_cache_dir")
        );
        assert_eq!(
            text.lines().filter(|l| l.contains(" = ")).count(),
            rows.len() + 2
        );
        // Into a fresh settings.ini: the same values; into the one it came from: nothing changes.
        let back = plan(&text, &rows, &BTreeMap::new()).unwrap();
        assert!(back.skipped.is_empty() && back.ignored.is_empty());
        assert_eq!(applied(&BTreeMap::new(), &back), imported);
        let again = plan(&text, &rows, &imported).unwrap();
        assert!(again.changes.is_empty());
        assert_eq!(again.same, rows.len());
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
}
