//! Clearing (Settings: Folders: Clearing): the parts of LinkoArts build's cache, each with what
//! it costs to have it made again, the caches older builds and other drivers left, and the
//! launcher's logs. Saves are never touched.
//!
//! The build's cache (`<VIctory>\cache-larp-NNN`, or in the folder the player chose) holds:
//! `images`, the copy of the title's program the build maps (made again in seconds);
//! `dstorage`, textures the build decoded (decoded again while playing); `shaders`, the
//! shaders the build translated, and `pipelines`, the pipelines the driver compiled from them
//! with the lists of what the title creates: these two are what makes the first start of a
//! build long, and play stutter in places not seen yet, until they are made again. The driver's
//! compiled pipelines are kept per graphics card and driver (`pipelines\blobs-…`), so after a
//! driver update the older folders are never read again.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::{Duration, Instant, SystemTime};

use serde_json::{json, Value};

use super::linko;

/// What can be cleared, in the order the Settings page lists them.
const PARTS: &[&str] = &[
    "old",
    "images",
    "dstorage",
    "shaders",
    "pipelines",
    "all",
    "logs",
];

/// The cache folders of LinkoArts build's versions; the one in use is left out of "old".
const CACHE_PREFIX: &str = "cache-larp-";
/// The driver's compiled pipelines inside `pipelines`: one folder per card and driver.
const BLOBS_PREFIX: &str = "blobs-";

/// The folders `part` clears, given the build's cache folder and the launcher's logs folder.
/// Each is inside the cache's parent folder (or is the logs folder); missing ones are skipped
/// when clearing.
fn targets(part: &str, cache: &Path, logs: &Path) -> Vec<PathBuf> {
    match part {
        "old" => old_caches(cache)
            .into_iter()
            .chain(old_blobs(&cache.join("pipelines")))
            .collect(),
        "images" | "dstorage" | "shaders" | "pipelines" => vec![cache.join(part)],
        "all" => std::iter::once(cache.to_path_buf())
            .chain(old_caches(cache))
            .collect(),
        "logs" => vec![logs.to_path_buf()],
        _ => Vec::new(),
    }
}

/// Cache folders of other versions of the build beside the one in use.
fn old_caches(cache: &Path) -> Vec<PathBuf> {
    let (Some(parent), Some(name)) = (cache.parent(), cache.file_name()) else {
        return Vec::new();
    };
    let Ok(entries) = std::fs::read_dir(parent) else {
        return Vec::new();
    };
    let mut found: Vec<PathBuf> = entries
        .flatten()
        .filter(|entry| entry.file_type().is_ok_and(|kind| kind.is_dir()))
        .filter(|entry| {
            let other = entry.file_name();
            other != name && other.to_string_lossy().starts_with(CACHE_PREFIX)
        })
        .map(|entry| entry.path())
        .collect();
    found.sort();
    found
}

/// The driver's compiled pipelines of every card and driver but the one written last: what an
/// earlier driver (or another card) left.
fn old_blobs(pipelines: &Path) -> Vec<PathBuf> {
    let Ok(entries) = std::fs::read_dir(pipelines) else {
        return Vec::new();
    };
    let mut found: Vec<(SystemTime, PathBuf)> = entries
        .flatten()
        .filter(|entry| entry.file_type().is_ok_and(|kind| kind.is_dir()))
        .filter(|entry| {
            entry
                .file_name()
                .to_string_lossy()
                .starts_with(BLOBS_PREFIX)
        })
        .map(|entry| (last_written(&entry.path()), entry.path()))
        .collect();
    if found.len() < 2 {
        return Vec::new();
    }
    found.sort();
    found.pop();
    found.into_iter().map(|(_, path)| path).collect()
}

/// When anything directly in `dir` (or `dir` itself) was last written.
fn last_written(dir: &Path) -> SystemTime {
    let of = |path: &Path| {
        std::fs::metadata(path)
            .and_then(|meta| meta.modified())
            .unwrap_or(SystemTime::UNIX_EPOCH)
    };
    let mut newest = of(dir);
    if let Ok(entries) = std::fs::read_dir(dir) {
        for entry in entries.flatten().take(100_000) {
            newest = newest.max(of(&entry.path()));
        }
    }
    newest
}

/// Whether `path` may be cleared: inside the cache's parent folder and named as the build's
/// cache names its folders, or the launcher's logs folder.
fn allowed(path: &Path, cache: &Path, logs: &Path) -> bool {
    if path == logs {
        return true;
    }
    let Some(parent) = cache.parent() else {
        return false;
    };
    if !crate::shader_cache::is_inside(parent, path) {
        return false;
    }
    // The cache folder itself, a part of it, or another version's cache folder.
    path.starts_with(cache)
        || path.file_name().is_some_and(|name| {
            name.to_string_lossy().starts_with(CACHE_PREFIX) && path.parent() == Some(parent)
        })
}

fn cache_dir() -> PathBuf {
    super::project_cache(linko::REPO)
}

fn logs_dir() -> PathBuf {
    super::workspace().join("logs")
}

// ---------------------------------------------------------------------------------------------
// Sizes, measured in the background (the pipelines hold tens of thousands of files).

static SIZES: Mutex<Option<(Instant, BTreeMap<String, u64>)>> = Mutex::new(None);
static MEASURING: Mutex<bool> = Mutex::new(false);

fn measure() {
    {
        let mut measuring = MEASURING.lock().unwrap();
        if *measuring {
            return;
        }
        *measuring = true;
    }
    std::thread::spawn(|| {
        let (cache, logs) = (cache_dir(), logs_dir());
        let mut sizes = BTreeMap::new();
        for part in PARTS {
            let size = targets(part, &cache, &logs)
                .iter()
                .map(|dir| crate::storage::dir_size(dir))
                .sum();
            sizes.insert((*part).to_owned(), size);
        }
        *SIZES.lock().unwrap() = Some((Instant::now(), sizes));
        *MEASURING.lock().unwrap() = false;
    });
}

// ---------------------------------------------------------------------------------------------
// Free space on the cache's drive, for the sidebar's Ready to play? list: a nearly full drive
// leaves the build unable to write its cache (the error "creating …\images", or every start
// compiling everything again). Asked of Windows in the background (`fsutil`), at most twice a
// minute.

/// Room for a download of `size` bytes into `to`'s folder, said before it begins (a new player of
/// 22 Dec 2026 got "cannot write …" halfway instead): the ZIP, its unpacked files beside it and
/// half a gigabyte to spare. Unknown free space lets it go on.
pub(crate) fn enough_room(to: &Path, size: u64) -> Result<(), String> {
    let dir = to.parent().unwrap_or(to);
    let need = size.saturating_mul(3).saturating_add(512 * 1024 * 1024);
    match crate::platform::free_bytes(dir) {
        Some(free) if free < need => Err(msg!(
            "Not enough free space on {drive} for the download: {need} GB needed, {free} GB free. Free up space on the drive, then press Retry.",
            drive = drive_of(dir),
            need = gigabytes(need),
            free = gigabytes(free),
        )),
        _ => Ok(()),
    }
}

fn gigabytes(bytes: u64) -> String {
    format!("{:.1}", bytes as f64 / 1_073_741_824.0)
}

/// What the player is told when a file could not be written: a full disk and a refused access (an
/// antivirus holding or taking the file, as a rule) in plain words, else the system's.
pub(crate) fn cannot_write(path: &Path, error: &std::io::Error) -> String {
    let path = path.display();
    // ERROR_HANDLE_DISK_FULL (39), ERROR_DISK_FULL (112); ERROR_ACCESS_DENIED (5),
    // ERROR_SHARING_VIOLATION (32), ERROR_LOCK_VIOLATION (33), ERROR_VIRUS_INFECTED (225).
    match error.raw_os_error() {
        Some(39 | 112) => msg!(
            "The disk is full: {path} could not be written. Free up space on the drive, then press Retry."
        ),
        Some(5 | 32 | 33 | 225) => msg!(
            "{path} could not be written: access was refused. An antivirus or another program may be holding it: look in the antivirus's quarantine, then press Retry."
        ),
        _ if error.kind() == std::io::ErrorKind::PermissionDenied => msg!(
            "{path} could not be written: access was refused. An antivirus or another program may be holding it: look in the antivirus's quarantine, then press Retry."
        ),
        _ => msg!("{path} could not be written: {error}."),
    }
}

/// Below this the sidebar warns: the build's cache alone is some 5 GB and grows while playing.
pub(crate) const LOW_FREE: u64 = 10 * 1024 * 1024 * 1024;
/// Below this Play is refused: the build would stop at once, unable to write its cache.
pub(crate) const TOO_LITTLE: u64 = 3 * 1024 * 1024 * 1024;

static FREE: Mutex<Option<(Instant, Option<u64>)>> = Mutex::new(None);
static ASKING_FREE: Mutex<bool> = Mutex::new(false);

/// The drive the cache is on ("C:"), and its free bytes as last asked (none until known).
pub(crate) fn cache_free() -> (String, Option<u64>) {
    let cache = cache_dir();
    let drive = drive_of(&cache);
    let (fresh, known) = match FREE.lock().unwrap().as_ref() {
        Some((at, free)) => (at.elapsed() < Duration::from_secs(30), *free),
        None => (false, None),
    };
    if !fresh {
        let mut asking = ASKING_FREE.lock().unwrap();
        if !*asking {
            *asking = true;
            std::thread::spawn(move || {
                let free = crate::platform::free_bytes(&existing_part(&cache));
                *FREE.lock().unwrap() = Some((Instant::now(), free));
                *ASKING_FREE.lock().unwrap() = false;
            });
        }
    }
    (drive, known)
}

/// "C:" for a path on drive C (the path itself when it names no drive).
fn drive_of(path: &Path) -> String {
    match path.components().next() {
        Some(std::path::Component::Prefix(prefix)) => {
            prefix.as_os_str().to_string_lossy().into_owned()
        }
        _ => path.display().to_string(),
    }
}

/// The nearest folder of `path` that is there (the cache folder is made at the first start).
fn existing_part(path: &Path) -> PathBuf {
    let mut at = path.to_path_buf();
    while !at.exists() {
        match at.parent() {
            Some(parent) => at = parent.to_path_buf(),
            None => break,
        }
    }
    at
}

// ---------------------------------------------------------------------------------------------
// Clearing.

/// The part being cleared now, and how the last clearing ended.
static CLEARING: Mutex<Option<String>> = Mutex::new(None);
static LAST: Mutex<Option<(String, Result<(), String>)>> = Mutex::new(None);

/// Whether a clearing is running (Play waits for it).
pub(crate) fn busy() -> bool {
    CLEARING.lock().unwrap().is_some()
}

/// Clears `part` in the background. The caller makes sure the game is not running.
pub(crate) fn clear(part: &str) -> Result<(), String> {
    if !PARTS.contains(&part) {
        return Err(msg!("Nothing to clear called {part}."));
    }
    {
        let mut clearing = CLEARING.lock().unwrap();
        if clearing.is_some() {
            return Err(msg_str!("Clearing is already running.").into());
        }
        *clearing = Some(part.to_owned());
    }
    *LAST.lock().unwrap() = None;
    let part = part.to_owned();
    std::thread::spawn(move || {
        let (cache, logs) = (cache_dir(), logs_dir());
        let result = clear_now(&targets(&part, &cache, &logs), &cache, &logs);
        *LAST.lock().unwrap() = Some((part, result));
        *CLEARING.lock().unwrap() = None;
        *SIZES.lock().unwrap() = None;
        measure();
    });
    Ok(())
}

/// Removes each folder, going on past one that cannot be removed; says which could not be.
fn clear_now(dirs: &[PathBuf], cache: &Path, logs: &Path) -> Result<(), String> {
    let mut failed = Vec::new();
    for dir in dirs {
        if !allowed(dir, cache, logs) {
            failed.push(msg!(
                "{dir} is not a folder of the cache.",
                dir = dir.display()
            ));
            continue;
        }
        if let Err(error) = remove(dir) {
            failed.push(format!("{}: {error}", dir.display()));
        }
    }
    if failed.is_empty() {
        Ok(())
    } else {
        Err(failed.join("\n"))
    }
}

/// Removes `dir`, trying again a few times while a file in it is briefly held (an antivirus
/// scan); a folder already gone is fine.
fn remove(dir: &Path) -> std::io::Result<()> {
    let mut tries = 0;
    loop {
        match std::fs::remove_dir_all(dir) {
            Ok(()) => return Ok(()),
            Err(error) if error.kind() == std::io::ErrorKind::NotFound => return Ok(()),
            Err(error) => {
                tries += 1;
                if tries >= 5 {
                    return Err(error);
                }
                std::thread::sleep(Duration::from_millis(400));
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------
// The view.

/// The Clearing group: each part with its size (`null` while measured), the folders, what is
/// being cleared and how the last clearing ended.
pub(crate) fn view() -> Value {
    let fresh = SIZES
        .lock()
        .unwrap()
        .as_ref()
        .is_some_and(|(at, _)| at.elapsed() < Duration::from_secs(60));
    if !fresh {
        measure();
    }
    let sizes = SIZES
        .lock()
        .unwrap()
        .as_ref()
        .map(|(_, sizes)| sizes.clone());
    let parts: Vec<Value> = PARTS
        .iter()
        .map(|part| json!({ "id": part, "size": sizes.as_ref().and_then(|s| s.get(*part)) }))
        .collect();
    let last = LAST.lock().unwrap().clone();
    json!({
        "parts": parts,
        "cache_dir": cache_dir().display().to_string(),
        "logs_dir": logs_dir().display().to_string(),
        "measuring": *MEASURING.lock().unwrap(),
        "clearing": *CLEARING.lock().unwrap(),
        "done": last.as_ref().filter(|(_, r)| r.is_ok()).map(|(part, _)| part.clone()),
        "error": last.and_then(|(part, r)| r.err().map(|error| json!({ "part": part, "text": error }))),
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_download_is_refused_without_room_and_a_write_says_why_plainly() {
        let to = std::env::temp_dir().join("linko-room-test.zip");
        assert!(enough_room(&to, 0).is_ok());
        let refused = enough_room(&to, u64::MAX / 4).unwrap_err();
        assert!(
            refused.starts_with("Not enough free space on "),
            "{refused}"
        );
        let full = cannot_write(&to, &std::io::Error::from_raw_os_error(112));
        assert!(full.starts_with("The disk is full: "), "{full}");
        let held = cannot_write(&to, &std::io::Error::from_raw_os_error(5));
        assert!(held.contains("antivirus"), "{held}");
        let other = cannot_write(&to, &std::io::Error::other("odd"));
        assert!(other.ends_with("could not be written: odd."), "{other}");
    }

    fn temp(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("linko-cleanup-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn file(path: &Path) {
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(path, b"x").unwrap();
    }

    #[test]
    fn old_lists_other_versions_but_not_the_one_in_use_nor_other_builds() {
        let root = temp("old");
        let cache = root.join("cache-larp-030");
        file(&cache.join("images/a"));
        file(&root.join("cache-larp-029/images/a"));
        file(&root.join("cache-victory-nvidia-b2/a"));
        file(&root.join("data-larp/saves"));
        let logs = root.join("logs");
        assert_eq!(
            targets("old", &cache, &logs),
            vec![root.join("cache-larp-029")]
        );
        let all = targets("all", &cache, &logs);
        assert_eq!(all, vec![cache.clone(), root.join("cache-larp-029")]);
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn old_blobs_keep_the_folder_written_last() {
        let root = temp("blobs");
        let pipelines = root.join("cache-larp-030/pipelines");
        file(&pipelines.join("blobs-windows-v1-aa-01-plain/x"));
        std::thread::sleep(Duration::from_millis(50));
        file(&pipelines.join("blobs-windows-v1-aa-02-plain/x"));
        file(&pipelines.join("created-pipelines.bin"));
        assert_eq!(
            old_blobs(&pipelines),
            vec![pipelines.join("blobs-windows-v1-aa-01-plain")]
        );
        std::fs::remove_dir_all(pipelines.join("blobs-windows-v1-aa-01-plain")).unwrap();
        assert!(
            old_blobs(&pipelines).is_empty(),
            "the one in use is never old"
        );
        let _ = std::fs::remove_dir_all(&root);
    }

    #[cfg(windows)]
    #[test]
    fn the_drive_is_the_paths_first_part() {
        let cache = Path::new(r"C:\Users\u\AppData\Local\VIctory\cache-larp-030");
        assert_eq!(drive_of(cache), "C:");
        assert_eq!(drive_of(Path::new(r"D:\LinkoCache")), "D:");
    }

    #[test]
    fn parts_are_folders_of_the_cache() {
        let cache = Path::new(r"C:\Users\u\AppData\Local\VIctory\cache-larp-030");
        let logs = Path::new(r"C:\Users\u\AppData\Local\LinkoArts\logs");
        for part in ["images", "dstorage", "shaders", "pipelines"] {
            assert_eq!(targets(part, cache, logs), vec![cache.join(part)]);
        }
        assert_eq!(targets("logs", cache, logs), vec![logs.to_path_buf()]);
        assert!(targets("saves", cache, logs).is_empty());
    }

    #[test]
    fn only_cache_folders_are_allowed() {
        let cache = Path::new(r"C:\Users\u\AppData\Local\VIctory\cache-larp-030");
        let logs = Path::new(r"C:\Users\u\AppData\Local\LinkoArts\logs");
        let base = cache.parent().unwrap();
        assert!(allowed(&cache.join("images"), cache, logs));
        assert!(allowed(cache, cache, logs));
        assert!(allowed(&base.join("cache-larp-029"), cache, logs));
        assert!(allowed(logs, cache, logs));
        assert!(!allowed(base, cache, logs));
        assert!(!allowed(&base.join("data-larp"), cache, logs));
        assert!(!allowed(&base.join("cache-victory-nvidia-b2"), cache, logs));
        assert!(!allowed(&cache.join(r"..\data-larp"), cache, logs));
        assert!(!allowed(Path::new(r"C:\Windows"), cache, logs));
    }

    #[test]
    fn clearing_removes_the_folders_and_keeps_the_rest() {
        let root = temp("clear");
        let cache = root.join("cache-larp-030");
        let logs = root.join("logs");
        file(&cache.join("images/a"));
        file(&cache.join("shaders/b"));
        file(&root.join("data-larp/save"));
        clear_now(&targets("images", &cache, &logs), &cache, &logs).unwrap();
        assert!(!cache.join("images").exists());
        assert!(cache.join("shaders/b").exists());
        clear_now(&targets("all", &cache, &logs), &cache, &logs).unwrap();
        assert!(!cache.exists());
        assert!(root.join("data-larp/save").exists(), "saves stay");
        clear_now(&targets("logs", &cache, &logs), &cache, &logs).unwrap();
        let _ = std::fs::remove_dir_all(&root);
    }
}
