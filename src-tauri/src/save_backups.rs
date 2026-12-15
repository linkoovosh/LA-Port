//! Copies of the game saves the launcher makes by itself: before every online and RP start and
//! once a day, into `<workspace>\backups\saves\<date-time>`, the last [`KEEP`] kept. A copy holds
//! every saves folder of the data the game plays from (`<TitleId>\saves`, `saves-online`,
//! `saves-rp`, ...), not the settings or the storage beside them. A restore puts a copy's folders
//! back, after a copy of what is there now.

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

/// One copy, as the list shows it.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Backup {
    /// The copy's folder name (its date and time).
    pub name: String,
    /// When it was made, in seconds since 1970.
    pub time: u64,
    /// Why: `online`, `rp`, `daily` or `restore`.
    pub reason: String,
    /// The saves folders in it, as `<TitleId>/<folder>`.
    pub folders: Vec<String>,
    pub bytes: u64,
}

/// Whether `name` is a title's folder (its id: 8 hex digits).
fn title_folder(name: &str) -> bool {
    name.len() == 8 && name.bytes().all(|b| b.is_ascii_hexdigit())
}

/// Whether `name` is a saves folder: `saves`, or a profile's `saves-<profile>`.
fn saves_folder(name: &str) -> bool {
    name == "saves" || (name.starts_with("saves-") && !name.contains('.'))
}

fn dirs(path: &Path) -> Vec<(String, PathBuf)> {
    let mut out: Vec<_> = fs::read_dir(path)
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| e.file_type().is_ok_and(|t| t.is_dir()))
        .filter_map(|e| Some((e.file_name().into_string().ok()?, e.path())))
        .collect();
    out.sort();
    out
}

/// The saves folders under `data` that hold a file, as `<TitleId>/<folder>`.
fn saves_in(data: &Path) -> Vec<String> {
    dirs(data)
        .into_iter()
        .filter(|(name, _)| title_folder(name))
        .flat_map(|(title, path)| {
            dirs(&path)
                .into_iter()
                .filter(|(name, path)| saves_folder(name) && has_files(path))
                .map(move |(name, _)| format!("{title}/{name}"))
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

/// What the saves folders `folders` under `base` hold, file by file.
fn content(
    base: &Path,
    folders: &[String],
) -> io::Result<BTreeMap<String, crate::saves::SaveFingerprint>> {
    folders
        .iter()
        .map(|f| Ok((f.clone(), crate::saves::fingerprint(&base.join(f))?)))
        .collect()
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
                folders: saves_in(&path),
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

/// Copies the saves folders of `data` into a new copy in `root` named `name` (`-2`, `-3`, ...
/// after it when taken), then keeps the last [`KEEP`]. Nothing is made when there are no saves,
/// or when they are as the newest copy has them: `None`.
pub fn make(
    data: &Path,
    root: &Path,
    name: &str,
    time: u64,
    reason: &str,
) -> io::Result<Option<PathBuf>> {
    let folders = saves_in(data);
    if folders.is_empty() {
        return Ok(None);
    }
    let now = content(data, &folders)?;
    if let Some(newest) = list(root).first() {
        if newest.folders == folders && content(&root.join(&newest.name), &folders)? == now {
            return Ok(None);
        }
    }
    fs::create_dir_all(root)?;
    let pending = root.join(format!(".pending-{}-{time}", std::process::id()));
    let _ = fs::remove_dir_all(&pending);
    let result = (|| {
        for folder in &folders {
            crate::saves::copy_tree(&data.join(folder), &pending.join(folder))?;
        }
        if content(&pending, &folders)? != now {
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

/// Puts the saves folders of the copy `name` back into `data`. `before` runs once the copy is
/// read and staged beside the saves, before anything is replaced (the launcher makes a copy of
/// what is there now in it); an error from it stops the restore. A saves folder the copy does not
/// have stays as it is.
pub fn restore(
    data: &Path,
    root: &Path,
    name: &str,
    before: impl FnOnce() -> io::Result<()>,
) -> io::Result<Vec<String>> {
    let Some(backup) = list(root).into_iter().find(|b| b.name == name) else {
        return Err(io::Error::new(ErrorKind::NotFound, "no such copy"));
    };
    if backup.folders.is_empty() {
        return Err(io::Error::new(ErrorKind::NotFound, "the copy is empty"));
    }
    let source = root.join(&backup.name);
    let wanted = content(&source, &backup.folders)?;
    let stamp = std::process::id();
    // Beside the saves, named so that no copy takes them for saves (`.` first).
    let beside = |folder: &str, what: &str| {
        let (title, name) = folder.split_once('/').unwrap_or(("", folder));
        data.join(title).join(format!(".{what}-{stamp}-{name}"))
    };
    let staged = |folder: &str| beside(folder, "restoring");
    let replaced = |folder: &str| beside(folder, "replaced");
    let clean = |folders: &[String]| {
        for f in folders {
            let _ = fs::remove_dir_all(staged(f));
        }
    };
    let staging = (|| {
        for folder in &backup.folders {
            let _ = fs::remove_dir_all(staged(folder));
            crate::saves::copy_tree(&source.join(folder), &staged(folder))?;
            if crate::saves::fingerprint(&staged(folder))? != wanted[folder] {
                return Err(io::Error::new(
                    ErrorKind::InvalidData,
                    "the copy could not be read back as it is",
                ));
            }
        }
        before()
    })();
    if let Err(error) = staging {
        clean(&backup.folders);
        return Err(error);
    }
    for folder in &backup.folders {
        let live = data.join(folder);
        let old = replaced(folder);
        let _ = fs::remove_dir_all(&old);
        if live.try_exists()? {
            fs::rename(&live, &old)?;
        }
        if let Err(error) = fs::rename(staged(folder), &live) {
            let _ = fs::rename(&old, &live);
            clean(&backup.folders);
            return Err(error);
        }
        let _ = fs::remove_dir_all(&old);
    }
    Ok(backup.folders)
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

    #[test]
    fn a_copy_holds_every_saves_folder_but_not_the_settings_beside_them() {
        let dir = scratch("folders");
        let (data, root) = (dir.join("data"), dir.join("backups"));
        write(&data.join("7952987A/saves/slot1/data.bin"), "single");
        write(&data.join("7952987A/saves-online/slot1/data.bin"), "online");
        write(&data.join("7952987A/saves-rp/slot1/data.bin"), "rp");
        write(&data.join("7952987A/storage/s.bin"), "storage");
        write(&data.join("7952987A/settings.ini"), "f10");
        fs::create_dir_all(data.join("7952987A/saves-empty")).unwrap();
        write(&data.join("notatitle/saves/x"), "x");

        let made = make(&data, &root, "2026-12-15_14-05", 1000, "online")
            .unwrap()
            .unwrap();
        assert_eq!(made, root.join("2026-12-15_14-05"));
        let listed = list(&root);
        assert_eq!(listed.len(), 1);
        assert_eq!(listed[0].reason, "online");
        assert_eq!(listed[0].time, 1000);
        assert_eq!(
            listed[0].folders,
            [
                "7952987A/saves",
                "7952987A/saves-online",
                "7952987A/saves-rp"
            ]
        );
        assert_eq!(
            fs::read_to_string(made.join("7952987A/saves-rp/slot1/data.bin")).unwrap(),
            "rp"
        );
        assert!(!made.join("7952987A/storage").exists());
        assert!(!made.join("7952987A/settings.ini").exists());
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn nothing_is_copied_twice_and_only_the_last_ten_are_kept() {
        let dir = scratch("keep");
        let (data, root) = (dir.join("data"), dir.join("backups"));
        // No saves yet: no copy.
        assert_eq!(make(&data, &root, "a", 1, "daily").unwrap(), None);
        write(&data.join("7952987A/saves/slot"), "0");
        assert!(make(&data, &root, "same", 10, "daily").unwrap().is_some());
        // As the newest copy has them: no new one.
        assert_eq!(make(&data, &root, "same", 11, "online").unwrap(), None);
        for i in 1..=12u64 {
            write(&data.join("7952987A/saves/slot"), &i.to_string());
            make(&data, &root, "same", 100 + i, "online")
                .unwrap()
                .unwrap();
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
        let (data, root) = (dir.join("data"), dir.join("backups"));
        assert!(daily_due(&root, 5000));
        write(&data.join("7952987A/saves/slot"), "1");
        make(&data, &root, "x", 5000, "daily").unwrap().unwrap();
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
    fn a_restore_puts_the_copy_back_after_a_copy_of_what_is_there_now() {
        let dir = scratch("restore");
        let (data, root) = (dir.join("data"), dir.join("backups"));
        write(&data.join("7952987A/saves/slot"), "good single");
        write(&data.join("7952987A/saves-online/slot"), "good online");
        make(&data, &root, "good", 100, "online").unwrap().unwrap();
        // The single-player saves get spoilt, an extra file comes in; a profile the copy does
        // not have appears.
        write(&data.join("7952987A/saves/slot"), "spoilt");
        write(&data.join("7952987A/saves/extra"), "extra");
        write(&data.join("7952987A/saves-rp/slot"), "rp since");
        write(&data.join("7952987A/settings.ini"), "f10");

        let mut before_ran = false;
        let restored = restore(&data, &root, "good", || {
            before_ran = true;
            make(&data, &root, "before", 200, "restore").map(|_| ())
        })
        .unwrap();
        assert!(before_ran);
        assert_eq!(restored, ["7952987A/saves", "7952987A/saves-online"]);
        assert_eq!(
            fs::read_to_string(data.join("7952987A/saves/slot")).unwrap(),
            "good single"
        );
        assert!(!data.join("7952987A/saves/extra").exists());
        assert_eq!(
            fs::read_to_string(data.join("7952987A/saves-rp/slot")).unwrap(),
            "rp since"
        );
        assert_eq!(
            fs::read_to_string(data.join("7952987A/settings.ini")).unwrap(),
            "f10"
        );
        // What was there before the restore is a copy of its own, and nothing is left behind.
        let before = list(&root)
            .into_iter()
            .find(|b| b.reason == "restore")
            .unwrap();
        assert_eq!(
            fs::read_to_string(root.join(&before.name).join("7952987A/saves/slot")).unwrap(),
            "spoilt"
        );
        let left: Vec<_> = dirs(&data.join("7952987A"))
            .into_iter()
            .map(|(n, _)| n)
            .collect();
        assert_eq!(left, ["saves", "saves-online", "saves-rp"]);
        let _ = fs::remove_dir_all(dir);
    }

    #[test]
    fn a_failed_copy_before_the_restore_changes_nothing() {
        let dir = scratch("restore-fail");
        let (data, root) = (dir.join("data"), dir.join("backups"));
        write(&data.join("7952987A/saves/slot"), "old");
        make(&data, &root, "old", 100, "daily").unwrap().unwrap();
        write(&data.join("7952987A/saves/slot"), "now");
        let error = restore(&data, &root, "old", || Err(io::Error::other("disk full")));
        assert!(error.is_err());
        assert_eq!(
            fs::read_to_string(data.join("7952987A/saves/slot")).unwrap(),
            "now"
        );
        let left: Vec<_> = dirs(&data.join("7952987A"))
            .into_iter()
            .map(|(n, _)| n)
            .collect();
        assert_eq!(left, ["saves"]);
        assert!(restore(&data, &root, "../data", || Ok(())).is_err());
        let _ = fs::remove_dir_all(dir);
    }
}
