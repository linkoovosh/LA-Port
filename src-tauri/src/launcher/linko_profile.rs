//! A player's whole profile in one file (the owner, 19 Dec 2026: "a full export and import of
//! three things: the graphics and engine settings, the saves, the key layouts").
//!
//! A ZIP with, each part there only when asked for:
//!
//! - `linkoarts-profile.json`: what it is and which parts it has;
//! - `f10/larp-settings.ini`: F10's settings, its menu and the key layout, the file F10's own
//!   export writes (`linko_share`), so F10 in the game imports it as well when taken out;
//! - `title/settings.xml`: the game's own settings (its pause menu's graphics). F10's file says
//!   `default` for every option left to the game, and the game's value is in this file: without
//!   it the same F10 file gives another picture and frame rate on another PC;
//! - `7952987A/saves/...`: the save, laid out as the Saves tab's own ZIP (`save_zip`), so that
//!   tab imports the same file too.
//!
//! An import takes the parts the player ticks: the F10 part goes through `linko_share`'s plan
//! (shown first, nothing lost); the game's own settings replace the ones in every mode's data
//! folder, the old file kept beside as `settings.before-import-<time>.xml`; the save becomes a
//! checkpoint of the Saves tab under the file's name, and no save is written over.

use std::io::{Read, Write};
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};

pub(crate) const MANIFEST: &str = "linkoarts-profile.json";
const F10: &str = "f10/larp-settings.ini";
const TITLE: &str = "title/settings.xml";
const FORMAT: &str = "linkoarts-profile";
/// The game's own settings file is a few kilobytes; more is not one.
const TITLE_MAX: u64 = 1 << 20;

/// The parts of a profile.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
pub(crate) struct Parts {
    /// F10's settings and menu, and the game's own settings file.
    pub settings: bool,
    /// The key layout and the mouse (`[controls]`).
    pub keys: bool,
    /// The save.
    pub saves: bool,
}

#[derive(Debug, Serialize, Deserialize)]
struct Manifest {
    format: String,
    version: u32,
    launcher: String,
    #[serde(default)]
    build: String,
    #[serde(default)]
    pc: String,
    parts: Parts,
}

/// `text` (an export of F10's settings) with only the sections of the parts asked for:
/// `[settings]` and `[menu]` for the settings, `[controls]` for the keys; the head stays.
pub(crate) fn sections(text: &str, settings: bool, keys: bool) -> String {
    let mut out = String::new();
    let mut keep = true;
    for line in text.lines() {
        let t = line.trim();
        if let Some(name) = t.strip_prefix('[').and_then(|r| r.strip_suffix(']')) {
            keep = match name.trim().to_ascii_lowercase().as_str() {
                "settings" | "menu" => settings,
                "controls" => keys,
                _ => true,
            };
        }
        if keep {
            out.push_str(line);
            out.push('\n');
        }
    }
    out
}

/// What goes into a profile.
pub(crate) struct Source<'a> {
    /// F10's export text (`linko_share::export`).
    pub f10: &'a str,
    /// The game's own settings file, when there is one.
    pub title: Option<Vec<u8>>,
    /// The save's folder (`<data>\7952987A\saves`), when there is one.
    pub saves: Option<&'a Path>,
    pub build: &'a str,
    pub pc: &'a str,
}

/// Writes a profile to `destination` with the parts asked for; returns the parts it has (a part
/// with nothing to write is left out: no save yet, no settings file of the game yet).
pub(crate) fn export(destination: &Path, want: Parts, source: &Source) -> Result<Parts, String> {
    let options = zip::write::SimpleFileOptions::default();
    let mut archive = zip::ZipWriter::new(std::io::Cursor::new(Vec::new()));
    let mut have = Parts::default();
    let err = |e: zip::result::ZipError| e.to_string();
    if want.settings || want.keys {
        archive.start_file(F10, options).map_err(err)?;
        archive
            .write_all(sections(source.f10, want.settings, want.keys).as_bytes())
            .map_err(|e| e.to_string())?;
        have.settings = want.settings;
        have.keys = want.keys;
    }
    if want.settings {
        if let Some(title) = &source.title {
            archive.start_file(TITLE, options).map_err(err)?;
            archive.write_all(title).map_err(|e| e.to_string())?;
        }
    }
    if want.saves {
        if let Some(saves) = source.saves.filter(|s| s.is_dir()) {
            let mut limits = (0, 0);
            crate::save_zip::write_tree(&mut archive, saves, "7952987A/saves", &mut limits)
                .map_err(|e| e.to_string())?;
            have.saves = limits.0 > 0;
        }
    }
    let manifest = Manifest {
        format: FORMAT.to_owned(),
        version: 1,
        launcher: env!("CARGO_PKG_VERSION").to_owned(),
        build: source.build.to_owned(),
        pc: source.pc.chars().filter(|c| !c.is_control()).collect(),
        parts: have,
    };
    archive.start_file(MANIFEST, options).map_err(err)?;
    archive
        .write_all(
            serde_json::to_string_pretty(&manifest)
                .unwrap_or_default()
                .as_bytes(),
        )
        .map_err(|e| e.to_string())?;
    let bytes = archive.finish().map_err(err)?.into_inner();
    std::fs::write(destination, bytes)
        .map_err(|e| format!("cannot write {}: {e}", destination.display()))?;
    Ok(have)
}

/// A profile read from its file.
#[derive(Debug)]
pub(crate) struct Profile {
    pub parts: Parts,
    /// F10's export text, when the profile has settings or keys.
    pub f10: Option<String>,
    /// The game's own settings file.
    pub title: Option<Vec<u8>>,
}

/// Whether `path` is a profile by its name (a ZIP; an `.ini` is F10's own export).
pub(crate) fn is_profile(path: &Path) -> bool {
    path.extension()
        .is_some_and(|e| e.eq_ignore_ascii_case("zip"))
}

/// Reads a profile: its list of parts and the two settings files (the save stays in the ZIP for
/// `save_zip::import`). A ZIP of the Saves tab (no list of parts) is a profile with a save alone.
pub(crate) fn read(path: &Path) -> Result<Profile, String> {
    let file =
        std::fs::File::open(path).map_err(|e| format!("cannot read {}: {e}", path.display()))?;
    let mut archive = zip::ZipArchive::new(file).map_err(|_| "not_settings".to_owned())?;
    let mut text = |name: &str, max: u64| -> Result<Option<Vec<u8>>, String> {
        let Ok(mut entry) = archive.by_name(name) else {
            return Ok(None);
        };
        if entry.size() > max {
            return Err("not_settings".to_owned());
        }
        let mut bytes = Vec::new();
        (&mut entry)
            .take(max + 1)
            .read_to_end(&mut bytes)
            .map_err(|e| e.to_string())?;
        Ok(Some(bytes))
    };
    let manifest = match text(MANIFEST, 64 << 10)? {
        Some(bytes) => {
            let m: Manifest =
                serde_json::from_slice(&bytes).map_err(|_| "not_settings".to_owned())?;
            if m.format != FORMAT {
                return Err("not_settings".to_owned());
            }
            if m.version == 0 || m.version > 1 {
                return Err("newer".to_owned());
            }
            Some(m)
        }
        None => None,
    };
    let f10 = text(F10, 1 << 20)?
        .map(|b| String::from_utf8(b).map_err(|_| "not_settings".to_owned()))
        .transpose()?;
    let title = text(TITLE, TITLE_MAX)?;
    let saves = (0..archive.len()).any(|i| {
        archive.by_index(i).ok().is_some_and(|e| {
            let name = e.name().map(|n| n.to_ascii_lowercase()).unwrap_or_default();
            name.contains("7952987a/saves/") || name.starts_with("saves/")
        })
    });
    let parts = match manifest {
        Some(m) => Parts {
            settings: m.parts.settings && f10.is_some(),
            keys: m.parts.keys && f10.is_some(),
            saves: m.parts.saves && saves,
        },
        // The Saves tab's own ZIP.
        None if saves => Parts {
            saves: true,
            ..Parts::default()
        },
        None => return Err("not_settings".to_owned()),
    };
    Ok(Profile { parts, f10, title })
}

/// The game's own settings file inside a data folder.
fn title_file(data: &Path) -> PathBuf {
    data.join("7952987A")
        .join("storage")
        .join("settings")
        .join("settings.xml")
}

/// The game's own settings of a data folder, when it has them.
pub(crate) fn title_of(data: &Path) -> Option<Vec<u8>> {
    let file = title_file(data);
    (std::fs::metadata(&file).ok()?.len() <= TITLE_MAX)
        .then(|| std::fs::read(&file).ok())
        .flatten()
}

/// Puts the game's own settings into every data folder of `folders` that the game has played from
/// (its `7952987A` is there; the first, single player's, always): the old file kept beside as
/// `settings.before-import-<stamp>.xml`. Returns the files written.
pub(crate) fn put_title(
    folders: &[PathBuf],
    title: &[u8],
    stamp: u64,
) -> Result<Vec<PathBuf>, String> {
    let mut written = Vec::new();
    for (i, data) in folders.iter().enumerate() {
        if i > 0 && !data.join("7952987A").is_dir() {
            continue;
        }
        let file = title_file(data);
        if std::fs::read(&file).ok().as_deref() == Some(title) {
            continue;
        }
        if let Some(folder) = file.parent() {
            std::fs::create_dir_all(folder).map_err(|e| e.to_string())?;
        }
        if file.is_file() {
            let kept = file.with_file_name(format!("settings.before-import-{stamp}.xml"));
            std::fs::copy(&file, &kept).map_err(|e| e.to_string())?;
        }
        super::f10_sync::write_atomic(&file, title)?;
        written.push(file);
    }
    Ok(written)
}

#[cfg(test)]
mod tests {
    use super::*;

    const F10_TEXT: &str = "; head\n[larp-settings]\nformat = larp-settings\nversion = 1\n\n[settings]\nreflex = on\n\n[menu]\nstyle = new\n\n[controls]\nprofile = classic\n";

    fn scratch(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("linko-profile-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    #[test]
    fn a_profile_carries_the_three_parts_and_each_can_be_left_out() {
        let dir = scratch("parts");
        let saves = dir.join("data").join("7952987A").join("saves");
        std::fs::create_dir_all(saves.join("0009000000000001")).unwrap();
        std::fs::write(saves.join("0009000000000001").join("manifest"), "m").unwrap();
        let source = Source {
            f10: F10_TEXT,
            title: Some(b"<settings/>".to_vec()),
            saves: Some(&saves),
            build: "v0.48.33",
            pc: "RTX 4060",
        };
        let all = Parts {
            settings: true,
            keys: true,
            saves: true,
        };
        let file = dir.join("My profile.zip");
        assert_eq!(export(&file, all, &source).unwrap(), all);
        let read_back = read(&file).unwrap();
        assert_eq!(read_back.parts, all);
        assert_eq!(read_back.f10.as_deref(), Some(F10_TEXT));
        assert_eq!(read_back.title.as_deref(), Some(&b"<settings/>"[..]));
        // The same file is one the Saves tab imports: a checkpoint under its name.
        let (name, at) = crate::save_zip::import(&dir.join("checkpoints"), &file).unwrap();
        assert_eq!(name, "My profile");
        assert!(at.join("0009000000000001").join("manifest").is_file());
        // The keys alone: no settings, no save, no file of the game.
        let keys = dir.join("keys.zip");
        let only = Parts {
            keys: true,
            ..Parts::default()
        };
        assert_eq!(export(&keys, only, &source).unwrap(), only);
        let k = read(&keys).unwrap();
        assert_eq!(k.parts, only);
        assert!(k.title.is_none());
        let text = k.f10.unwrap();
        assert!(
            text.contains("[controls]\nprofile = classic")
                && !text.contains("reflex")
                && !text.contains("[menu]"),
            "{text}"
        );
        // A save that is not there is not promised.
        let none = Source {
            saves: None,
            title: None,
            ..source
        };
        let got = export(&dir.join("no-save.zip"), all, &none).unwrap();
        assert_eq!(
            got,
            Parts {
                settings: true,
                keys: true,
                saves: false
            }
        );
        // Not a profile: another ZIP, another format.
        std::fs::write(dir.join("junk.zip"), b"not a zip").unwrap();
        assert_eq!(read(&dir.join("junk.zip")).unwrap_err(), "not_settings");
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn the_games_own_settings_go_to_every_mode_and_the_old_ones_are_kept() {
        let dir = scratch("title");
        let (single, online, rp) = (
            dir.join("data"),
            dir.join("data-online"),
            dir.join("data-rp"),
        );
        std::fs::create_dir_all(title_file(&single).parent().unwrap()).unwrap();
        std::fs::write(title_file(&single), "old").unwrap();
        // Online was played, RP never.
        std::fs::create_dir_all(online.join("7952987A")).unwrap();
        let folders = [single.clone(), online.clone(), rp.clone()];
        let written = put_title(&folders, b"new", 7).unwrap();
        assert_eq!(written, [title_file(&single), title_file(&online)]);
        assert_eq!(std::fs::read(title_file(&single)).unwrap(), b"new");
        assert_eq!(
            std::fs::read(title_file(&single).with_file_name("settings.before-import-7.xml"))
                .unwrap(),
            b"old"
        );
        assert!(!rp.exists());
        // The same again: nothing to write.
        assert!(put_title(&folders, b"new", 8).unwrap().is_empty());
        assert_eq!(title_of(&single).as_deref(), Some(&b"new"[..]));
        let _ = std::fs::remove_dir_all(dir);
    }
}
