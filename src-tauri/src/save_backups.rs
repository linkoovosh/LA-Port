//! Copies of the game saves the launcher makes by itself: before every online and RP start and
//! once a day, into `<workspace>\backups\saves\<date-time>`, the last [`KEEP`] kept.
//!
//! The game plays from one data folder per mode (single player, online, RP: `places`). A copy
//! holds, of each, what is the player's under `<TitleId>`: the saves folders (`saves`,
//! `saves-online`, ...), `storage`, and F10's `settings.ini` and `menu_style.ini`, as
//! `<mode>\<TitleId>\<name>`; not `temp` (the game's crash logs). A restore puts a copy's parts
//! back where they came from, after a copy of what is there now.
//!
//! Launcher 0.8.19 made copies of the single-player folder only, as `<TitleId>\<saves folder>`
//! at the top: those are read as single player's, but for `saves-online` (online's) and
//! `saves-rp` (RP's), which lived in the single-player folder then.

use std::collections::BTreeMap;
use std::fs;
use std::io::{self, ErrorKind};
use std::path::{Path, PathBuf};

/// How many copies are kept: the oldest go when there are more.
pub const KEEP: usize = 10;

/// A day: a start makes a copy when the newest is older than this.
pub const DAILY_SECONDS: u64 = 24 * 60 * 60;

/// The file in a copy that says when and why it was made.
const ABOUT: &str = "backup.json";

/// The single-player mode, the one a 0.8.19 copy is read as.
pub const SINGLE: &str = "single";

/// One copy, as the list shows it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Backup {
    /// The copy's folder name (its date and time).
    pub name: String,
    /// When it was made, in seconds since 1970.
    pub time: u64,
    /// Why: `online`, `rp`, `daily` or `restore`.
    pub reason: String,
    /// What is in it, as `<mode>/<TitleId>/<name>`.
    pub parts: Vec<String>,
    pub bytes: u64,
}

impl Backup {
    /// The modes it has parts of (`single`, `online`, `rp`), each once, in the order of the parts.
    pub fn modes(&self) -> Vec<String> {
        let mut out: Vec<String> = Vec::new();
        for part in &self.parts {
            let mode = part.split('/').next().unwrap_or_default().to_owned();
            if !out.contains(&mode) {
                out.push(mode);
            }
        }
        out
    }
}

/// Whether `name` is a title's folder (its id: 8 hex digits).
fn title_folder(name: &str) -> bool {
    name.len() == 8 && name.bytes().all(|b| b.is_ascii_hexdigit())
}

/// Whether a copy takes the entry `name` of a title's folder: the saves folders (`saves`, a
/// profile's `saves-<profile>`) and `storage`; F10's two files.
fn taken(name: &str, dir: bool) -> bool {
    if dir {
        name == "saves" || name == "storage" || (name.starts_with("saves-") && !name.contains('.'))
    } else {
        name == "settings.ini" || name == "menu_style.ini"
    }
}

fn entries(path: &Path) -> Vec<(String, PathBuf, bool)> {
    let mut out: Vec<_> = fs::read_dir(path)
        .into_iter()
        .flatten()
        .flatten()
        .filter_map(|e| {
            let kind = e.file_type().ok()?;
            if !(kind.is_dir() || kind.is_file()) {
                return None;
            }
            Some((e.file_name().into_string().ok()?, e.path(), kind.is_dir()))
        })
        .collect();
    out.sort();
    out
}

fn dirs(path: &Path) -> Vec<(String, PathBuf)> {
    entries(path)
        .into_iter()
        .filter(|(_, _, dir)| *dir)
        .map(|(name, path, _)| (name, path))
        .collect()
}

/// What a copy takes of the data folder `data`, as (`<TitleId>/<name>`, its path).
fn parts_in(data: &Path) -> Vec<(String, PathBuf)> {
    dirs(data)
        .into_iter()
        .filter(|(name, _)| title_folder(name))
        .flat_map(|(title, path)| {
            entries(&path)
                .into_iter()
                .filter(|(name, path, dir)| taken(name, *dir) && (!dir || has_files(path)))
                .map(move |(name, path, _)| (format!("{title}/{name}"), path))
        })
        .collect()
}

/// What a copy takes of the data folders `places` (mode, folder), as
/// (`<mode>/<TitleId>/<name>`, its path).
fn parts_of(places: &[(&str, PathBuf)]) -> Vec<(String, PathBuf)> {
    places
        .iter()
        .flat_map(|(mode, data)| {
            parts_in(data)
                .into_iter()
                .map(move |(part, path)| (format!("{mode}/{part}"), path))
        })
        .collect()
}

/// The mode a part of a 0.8.19 copy belongs to (see the module's notes).
fn old_mode(name: &str) -> &'static str {
    match name {
        "saves-online" => "online",
        "saves-rp" => "rp",
        _ => SINGLE,
    }
}

/// The parts of the copy in `copy`, as (`<mode>/<TitleId>/<name>`, its path in the copy).
fn parts_of_copy(copy: &Path) -> Vec<(String, PathBuf)> {
    let top = dirs(copy);
    if top.iter().any(|(name, _)| title_folder(name)) {
        return parts_in(copy)
            .into_iter()
            .map(|(part, path)| {
                let name = part.rsplit('/').next().unwrap_or_default();
                (format!("{}/{part}", old_mode(name)), path)
            })
            .collect();
    }
    top.into_iter()
        .filter(|(mode, _)| !mode.starts_with('.'))
        .flat_map(|(mode, path)| {
            parts_in(&path)
                .into_iter()
                .map(move |(part, path)| (format!("{mode}/{part}"), path))
        })
        .collect()
}

fn has_files(path: &Path) -> bool {
    fs::read_dir(path).into_iter().flatten().flatten().any(|e| {
        e.file_type()
            .is_ok_and(|t| t.is_file() || (t.is_dir() && has_files(&e.path())))
    })
}

fn size(path: &Path) -> u64 {
    fs::read_dir(path)
        .into_iter()
        .flatten()
        .flatten()
        .map(|e| match e.file_type() {
            Ok(t) if t.is_dir() => size(&e.path()),
            Ok(t) if t.is_file() => e.metadata().map(|m| m.len()).unwrap_or(0),
            _ => 0,
        })
        .sum()
}

/// What a part holds: a folder file by file, a file as itself.
fn print(path: &Path) -> io::Result<crate::saves::SaveFingerprint> {
    if fs::symlink_metadata(path)?.is_dir() {
        return crate::saves::fingerprint(path);
    }
    let digest = ring::digest::digest(&ring::digest::SHA256, &fs::read(path)?);
    let mut hash = [0; 32];
    hash.copy_from_slice(digest.as_ref());
    Ok(BTreeMap::from([(PathBuf::new(), Some(hash))]))
}

type Content = BTreeMap<String, crate::saves::SaveFingerprint>;

fn content(parts: &[(String, PathBuf)]) -> io::Result<Content> {
    parts
        .iter()
        .map(|(part, path)| Ok((part.clone(), print(path)?)))
        .collect()
}

fn copy_part(from: &Path, to: &Path) -> io::Result<()> {
    if fs::symlink_metadata(from)?.is_dir() {
        crate::saves::copy_tree(from, to)
    } else {
        fs::create_dir_all(to.parent().unwrap_or(to))?;
        fs::copy(from, to).map(|_| ())
    }
}

fn remove_part(path: &Path) {
    let _ = fs::remove_dir_all(path).or_else(|_| fs::remove_file(path));
}

fn joined(root: &Path, part: &str) -> PathBuf {
    part.split('/').fold(root.to_path_buf(), |p, s| p.join(s))
}

/// The copies in `root`, the newest first. A folder without its note (one being made, or not
/// the launcher's) is not a copy.
pub fn list(root: &Path) -> Vec<Backup> {
    let mut out: Vec<Backup> = dirs(root)
        .into_iter()
        .filter(|(name, _)| !name.starts_with('.'))
        .filter_map(|(name, path)| {
            let about: serde_json::Value =
                serde_json::from_str(&fs::read_to_string(path.join(ABOUT)).ok()?).ok()?;
            Some(Backup {
                time: about["time"].as_u64()?,
                reason: about["reason"].as_str().unwrap_or_default().to_owned(),
                parts: parts_of_copy(&path).into_iter().map(|(p, _)| p).collect(),
                bytes: size(&path),
                name,
            })
        })
        .collect();
    out.sort_by(|a, b| b.time.cmp(&a.time).then_with(|| b.name.cmp(&a.name)));
    out
}

/// Whether a copy is due for the day: none yet, or the newest older than [`DAILY_SECONDS`].
pub fn daily_due(root: &Path, now: u64) -> bool {
    list(root)
        .first()
        .is_none_or(|newest| now.saturating_sub(newest.time) >= DAILY_SECONDS)
}

/// A folder name from a time as the player's clock shows it (`2026-12-15 14:05` →
/// `2026-12-15_14-05`), else the seconds.
pub fn folder_name(local: Option<&str>, time: u64) -> String {
    let name: String = local
        .unwrap_or_default()
        .chars()
        .map(|c| match c {
            ' ' => '_',
            ':' => '-',
            c => c,
        })
        .filter(|c| c.is_ascii_alphanumeric() || "-_".contains(*c))
        .collect();
    if name.is_empty() {
        time.to_string()
    } else {
        name
    }
}

/// Copies what is the player's in the data folders `places` (mode, folder) into a new copy in
/// `root` named `name` (`-2`, `-3`, ... after it when taken), then keeps the last [`KEEP`].
/// Nothing is made when there is nothing, or when it is as the newest copy has it: `None`.
pub fn make(
    places: &[(&str, PathBuf)],
    root: &Path,
    name: &str,
    time: u64,
    reason: &str,
) -> io::Result<Option<PathBuf>> {
    let parts = parts_of(places);
    if parts.is_empty() {
        return Ok(None);
    }
    let now = content(&parts)?;
    if let Some(newest) = list(root).first() {
        if content(&parts_of_copy(&root.join(&newest.name)))
            .ok()
            .as_ref()
            == Some(&now)
        {
            return Ok(None);
        }
    }
    fs::create_dir_all(root)?;
    let pending = root.join(format!(".pending-{}-{time}", std::process::id()));
    let _ = fs::remove_dir_all(&pending);
    let result = (|| {
        for (part, path) in &parts {
            copy_part(path, &joined(&pending, part))?;
        }
        if content(&parts_of_copy(&pending))? != now {
            return Err(io::Error::new(
                ErrorKind::InvalidData,
                "the saves changed while they were copied",
            ));
        }
        fs::write(
            pending.join(ABOUT),
            serde_json::json!({ "time": time, "reason": reason }).to_string(),
        )?;
        let mut destination = root.join(name);
        let mut n = 2;
        while destination.try_exists()? {
            destination = root.join(format!("{name}-{n}"));
            n += 1;
        }
        fs::rename(&pending, &destination)?;
        Ok(destination)
    })();
    if result.is_err() {
        let _ = fs::remove_dir_all(&pending);
    }
    let made = result?;
    prune(root, KEEP);
    Ok(Some(made))
}

/// Removes all but the newest `keep` copies.
pub fn prune(root: &Path, keep: usize) {
    for old in list(root).into_iter().skip(keep) {
        let _ = fs::remove_dir_all(root.join(old.name));
    }
}

/// Puts the parts of the copy `name` back into the data folders `places`, each where it came
/// from. `before` runs once the copy is read and staged beside them, before anything is replaced
/// (the launcher makes a copy of what is there now in it); an error from it stops the restore. A
/// part the copy does not have stays as it is. Returns the parts put back.
pub fn restore(
    places: &[(&str, PathBuf)],
    root: &Path,
    name: &str,
    before: impl FnOnce() -> io::Result<()>,
) -> io::Result<Vec<String>> {
    let Some(backup) = list(root).into_iter().find(|b| b.name == name) else {
        return Err(io::Error::new(ErrorKind::NotFound, "no such copy"));
    };
    let parts = parts_of_copy(&root.join(&backup.name));
    if parts.is_empty() {
        return Err(io::Error::new(ErrorKind::NotFound, "the copy is empty"));
    }
    let stamp = std::process::id();
    // (part, in the copy, where it goes, staged beside it, the one there now kept aside)
    let mut moves = Vec::new();
    for (part, from) in parts {
        let (mode, rest) = part.split_once('/').unwrap_or((&part, ""));
        let Some((_, data)) = places.iter().find(|(m, _)| *m == mode) else {
            return Err(io::Error::new(
                ErrorKind::InvalidData,
                format!("the copy has a part of an unknown mode: {part}"),
            ));
        };
        let to = joined(data, rest);
        let parent = to.parent().map(Path::to_path_buf).unwrap_or_default();
        let file = to.file_name().unwrap_or_default().to_string_lossy();
        let staged = parent.join(format!(".restoring-{stamp}-{file}"));
        let aside = parent.join(format!(".replaced-{stamp}-{file}"));
        moves.push((part.clone(), from, to, staged, aside));
    }
    let clean = |moves: &[(String, PathBuf, PathBuf, PathBuf, PathBuf)]| {
        for (_, _, _, staged, _) in moves {
            remove_part(staged);
        }
    };
    let staging = (|| {
        for (_, from, _, staged, _) in &moves {
            remove_part(staged);
            copy_part(from, staged)?;
            if print(staged)? != print(from)? {
                return Err(io::Error::new(
                    ErrorKind::InvalidData,
                    "the copy could not be read back as it is",
                ));
            }
        }
        before()
    })();
    if let Err(error) = staging {
        clean(&moves);
        return Err(error);
    }
    for (_, _, to, staged, aside) in &moves {
        remove_part(aside);
        if to.try_exists()? {
            fs::rename(to, aside)?;
        }
        if let Err(error) = fs::rename(staged, to) {
            let _ = fs::rename(aside, to);
            clean(&moves);
            return Err(error);
        }
        remove_part(aside);
    }
    Ok(moves.into_iter().map(|(part, ..)| part).collect())
}

#[cfg(test)]
mod tests {
    use super::*;

    fn scratch(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!(
            "linkoarts-save-backups-{name}-{}",
            std::process::id()
        ));
        let _ = fs::remove_dir_all(&dir);
        fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn write(path: &Path, text: &str) {
        fs::create_dir_all(path.parent().unwrap()).unwrap();
        fs::write(path, text).unwrap();
    }

    fn read(path: &Path) -> String {
        fs::read_to_string(path).unwrap()
    }

    fn places(dir: &Path) -> Vec<(&'static str, PathBuf)> {
        vec![
            (SINGLE, dir.join("data")),
            ("online", dir.join("data-online")),
            ("rp", dir.join("data-rp")),
        ]
    }

    fn names(path: &Path) -> Vec<String> {
        entries(path).into_iter().map(|(n, _, _)| n).collect()
    }

    #[test]
    fn a_copy_holds_the_saves_storage_and_f10_of_every_mode_but_not_the_crash_logs() {
        let dir = scratch("parts");
        let root = dir.join("backups");
        let p = places(&dir);
        write(&dir.join("data/7952987A/saves/slot1/data.bin"), "single");
        write(&dir.join("data/7952987A/storage/s.bin"), "single storage");
        write(&dir.join("data/7952987A/settings.ini"), "f10");
        write(&dir.join("data/7952987A/menu_style.ini"), "style");
        write(&dir.join("data/7952987A/temp/game.crash.log"), "crash");
        write(&dir.join("data/7952987A/other.txt"), "other");
        fs::create_dir_all(dir.join("data/7952987A/saves-empty")).unwrap();
        write(&dir.join("data/notatitle/saves/x"), "x");
        write(
            &dir.join("data-online/7952987A/saves-online/slot"),
            "online",
        );
        write(
            &dir.join("data-online/7952987A/storage/s.bin"),
            "online storage",
        );
        write(&dir.join("data-rp/7952987A/saves-rp/slot"), "rp");

        let made = make(&p, &root, "2026-12-15_14-05", 1000, "online")
            .unwrap()
            .unwrap();
        assert_eq!(made, root.join("2026-12-15_14-05"));
        let listed = list(&root);
        assert_eq!(listed.len(), 1);
        assert_eq!(
            (listed[0].reason.as_str(), listed[0].time),
            ("online", 1000)
        );
        assert_eq!(
            listed[0].parts,
            [
                "online/7952987A/saves-online",
                "online/7952987A/storage",
                "rp/7952987A/saves-rp",
                "single/7952987A/menu_style.ini",
                "single/7952987A/saves",
                "single/7952987A/settings.ini",
                "single/7952987A/storage",
            ]
        );
        assert_eq!(listed[0].modes(), ["online", "rp", "single"]);
        assert_eq!(read(&made.join("rp/7952987A/saves-rp/slot")), "rp");
        assert_eq!(read(&made.join("single/7952987A/settings.ini")), "f10");
        assert!(!made.join("single/7952987A/temp").exists());
        assert!(!made.join("single/7952987A/other.txt").exists());
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn nothing_is_copied_twice_and_only_the_last_ten_are_kept() {
        let dir = scratch("keep");
        let root = dir.join("backups");
        let p = places(&dir);
        // Nothing yet: no copy.
        assert_eq!(make(&p, &root, "a", 1, "daily").unwrap(), None);
        write(&dir.join("data-online/7952987A/saves-online/slot"), "0");
        assert!(make(&p, &root, "same", 10, "daily").unwrap().is_some());
        // As the newest copy has it: no new one.
        assert_eq!(make(&p, &root, "same", 11, "online").unwrap(), None);
        for i in 1..=12u64 {
            write(
                &dir.join("data-online/7952987A/saves-online/slot"),
                &i.to_string(),
            );
            make(&p, &root, "same", 100 + i, "online").unwrap().unwrap();
        }
        let listed = list(&root);
        assert_eq!(listed.len(), KEEP);
        // The newest first; a name taken gets -2, -3, ...
        assert_eq!(listed[0].time, 112);
        assert_eq!(listed[KEEP - 1].time, 103);
        assert!(listed.iter().all(|b| b.name.starts_with("same")));
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn a_copy_is_due_once_a_day() {
        let dir = scratch("daily");
        let root = dir.join("backups");
        assert!(daily_due(&root, 5000));
        write(&dir.join("data/7952987A/saves/slot"), "1");
        make(&places(&dir), &root, "x", 5000, "daily")
            .unwrap()
            .unwrap();
        assert!(!daily_due(&root, 5000 + DAILY_SECONDS - 1));
        assert!(daily_due(&root, 5000 + DAILY_SECONDS));
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn a_folder_name_is_the_local_time_without_signs_windows_refuses() {
        assert_eq!(folder_name(Some("2026-12-15 14:05"), 7), "2026-12-15_14-05");
        assert_eq!(folder_name(None, 7), "7");
        assert_eq!(folder_name(Some("../.."), 7), "7");
    }

    #[test]
    fn a_restore_puts_each_part_back_where_it_came_from_after_a_copy_of_what_is_there_now() {
        let dir = scratch("restore");
        let root = dir.join("backups");
        let p = places(&dir);
        write(&dir.join("data/7952987A/saves/slot"), "good single");
        write(&dir.join("data/7952987A/settings.ini"), "good f10");
        write(
            &dir.join("data-online/7952987A/saves-online/slot"),
            "good online",
        );
        write(&dir.join("data-online/7952987A/storage/s"), "good storage");
        make(&p, &root, "good", 100, "online").unwrap().unwrap();
        // Spoilt since; an extra file comes in; a mode the copy does not have appears.
        write(&dir.join("data/7952987A/saves/slot"), "spoilt");
        write(&dir.join("data/7952987A/saves/extra"), "extra");
        write(&dir.join("data/7952987A/settings.ini"), "new f10");
        write(
            &dir.join("data-online/7952987A/storage/s"),
            "spoilt storage",
        );
        write(&dir.join("data-rp/7952987A/saves-rp/slot"), "rp since");
        write(&dir.join("data/7952987A/temp/x.crash.log"), "crash");

        let mut before_ran = false;
        let restored = restore(&p, &root, "good", || {
            before_ran = true;
            make(&p, &root, "before", 200, "restore").map(|_| ())
        })
        .unwrap();
        assert!(before_ran);
        assert_eq!(restored.len(), 4);
        assert_eq!(read(&dir.join("data/7952987A/saves/slot")), "good single");
        assert!(!dir.join("data/7952987A/saves/extra").exists());
        assert_eq!(read(&dir.join("data/7952987A/settings.ini")), "good f10");
        assert_eq!(
            read(&dir.join("data-online/7952987A/storage/s")),
            "good storage"
        );
        assert_eq!(
            read(&dir.join("data-rp/7952987A/saves-rp/slot")),
            "rp since"
        );
        assert_eq!(read(&dir.join("data/7952987A/temp/x.crash.log")), "crash");
        // What was there before the restore is a copy of its own, and nothing is left behind.
        let before = list(&root)
            .into_iter()
            .find(|b| b.reason == "restore")
            .unwrap();
        assert_eq!(
            read(&root.join(&before.name).join("single/7952987A/saves/slot")),
            "spoilt"
        );
        assert_eq!(
            names(&dir.join("data/7952987A")),
            ["saves", "settings.ini", "temp"]
        );
        assert_eq!(
            names(&dir.join("data-online/7952987A")),
            ["saves-online", "storage"]
        );
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn a_copy_of_0_8_19_puts_the_online_and_rp_saves_back_into_their_own_folders() {
        let dir = scratch("old");
        let root = dir.join("backups");
        let p = places(&dir);
        // As 0.8.19 made one: the single-player folder's saves folders at the top.
        write(&root.join("old/7952987A/saves/slot"), "single");
        write(&root.join("old/7952987A/saves-online/slot"), "online");
        write(&root.join("old/7952987A/saves-rp/slot"), "rp");
        write(
            &root.join("old/backup.json"),
            r#"{"time":50,"reason":"online"}"#,
        );
        assert_eq!(
            list(&root)[0].parts,
            [
                "single/7952987A/saves",
                "online/7952987A/saves-online",
                "rp/7952987A/saves-rp"
            ]
        );
        restore(&p, &root, "old", || Ok(())).unwrap();
        assert_eq!(read(&dir.join("data/7952987A/saves/slot")), "single");
        assert_eq!(
            read(&dir.join("data-online/7952987A/saves-online/slot")),
            "online"
        );
        assert_eq!(read(&dir.join("data-rp/7952987A/saves-rp/slot")), "rp");
        assert!(!dir.join("data/7952987A/saves-online").exists());
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn a_failed_copy_before_the_restore_changes_nothing() {
        let dir = scratch("restore-fail");
        let root = dir.join("backups");
        let p = places(&dir);
        write(&dir.join("data/7952987A/saves/slot"), "old");
        make(&p, &root, "old", 100, "daily").unwrap().unwrap();
        write(&dir.join("data/7952987A/saves/slot"), "now");
        let error = restore(&p, &root, "old", || Err(io::Error::other("disk full")));
        assert!(error.is_err());
        assert_eq!(read(&dir.join("data/7952987A/saves/slot")), "now");
        assert_eq!(names(&dir.join("data/7952987A")), ["saves"]);
        assert!(restore(&p, &root, "../data", || Ok(())).is_err());
        let _ = fs::remove_dir_all(dir);
    }
}
