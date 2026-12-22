//! XGameSave: the user's game saves, kept on the host under the title's
//! data directory, next to persistent local storage (`runtime::Title::
//! saves`), never in the cache. A provider is a folder per user and
//! service configuration, a container a folder in it.
//!
//! An update is all or nothing, as documented: each one writes a complete
//! new version of the container (`v<N>.new/`, unchanged blobs hard-linked
//! from the previous version), flushed to disk, and one directory rename
//! commits it (`v<N>`); the highest committed version is the container.
//! A crash leaves the old version or the new one, never a mix; leftovers
//! are removed on sight. Deleting a container renames it away first.
//!
//! Names are exact: a version's `manifest` holds the container's name, its
//! display name and the blob names (blob `i` is the file `i`), so case,
//! characters the host forbids, reserved device names and length never
//! reach a file name. A container's folder is its name made safe (and
//! shortened) plus a hash of the exact name, so names differing only in
//! case get different folders. Offline there is no cloud copy, so nothing
//! ever needs a sync.
#![allow(clippy::not_unsafe_ptr_arg_deref)]

use std::ffi::{CString, c_char, c_void};
use std::io::Write as _;
use std::path::{Path, PathBuf};
use std::sync::{Arc, LazyLock};

use super::xasync::{self, AsyncBlock, E_INVALIDARG};
use super::xgameruntime::{
    Guid, HRESULT, Interface, Methods, Object, S_OK, add_ref, missing, put, text,
};
use super::{storage, xuser};
use crate::runtime;

mod journal;
mod layout;
mod order;
pub mod transfer;
#[cfg(test)]
mod async_tests;
#[cfg(test)]
mod read_tests;
use layout::{BLOB_COUNT, MANIFEST, QUOTA, container_dir, file_name, legacy_name, linked, manifest, version_number};

pub const PROVIDER: Guid = Guid::new(
    0x704c_3f58,
    0xe629,
    0x4cc2,
    [0xb1, 0x97, 0x30, 0x51, 0x1b, 0x99, 0x6f, 0xe2],
);
/// As the title (2026) asks for it; every slot it calls takes
/// the public API's arguments in the same order as under the provider's
/// own id (older titles).
pub const IID_2026: Guid = Guid::new(
    0x1bff_f3af,
    0xf14a,
    0x40a3,
    [0x8e, 0x35, 0x9a, 0xda, 0x90, 0x65, 0x93, 0xf9],
);

pub static OBJECT: Object = Object::new("game save", &VTABLE);
pub const INTERFACES: &[Interface] =
    &[(PROVIDER, PROVIDER, &OBJECT), (PROVIDER, IID_2026, &OBJECT)];

// The public API's error codes.
pub const INVALID_CONTAINER_NAME: HRESULT = 0x8083_0001_u32 as i32;
pub const NO_ACCESS: HRESULT = 0x8083_0002_u32 as i32;
pub const OUT_OF_LOCAL_STORAGE: HRESULT = 0x8083_0003_u32 as i32;
pub const UPDATE_TOO_BIG: HRESULT = 0x8083_0005_u32 as i32;
pub const QUOTA_EXCEEDED: HRESULT = 0x8083_0006_u32 as i32;
pub const BUFFER_TOO_SMALL: HRESULT = 0x8083_0007_u32 as i32;
pub const BLOB_NOT_FOUND: HRESULT = 0x8083_0008_u32 as i32;

/// What one update may write in all, as documented.
const MAX_UPDATE: usize = 16 << 20;
static SAVES: LazyLock<Arc<order::Order>> = LazyLock::new(Arc::default);

fn saves_lock() -> order::Turn<'static> {
    SAVES.enter()
}

pub(super) fn flush_on_console_event() {
    if !SAVES.flush(std::time::Duration::from_secs(3)) {
        tracing::warn!("game save: console close timed out waiting for pending updates");
    }
}

/// Allow accepted commits a shared grace period across orderly exit paths.
/// A stalled writer can leave a .new directory. The previous committed
/// version stays readable until the atomic rename publishes its replacement.
pub(crate) fn shutdown() {
    const GRACE: std::time::Duration = std::time::Duration::from_secs(3);
    if !SAVES.shutdown(GRACE) {
        tracing::warn!(
            operation = "shutdown",
            category = "commit_timeout",
            "game save: shutdown grace expired, pending updates may be lost"
        );
    }
}

// Discovery and quota checks can revisit the same bad slot on every poll.
// Warn once per failure site. Only log fixed labels, ErrorKind and public codes.
macro_rules! save_warning {
    ($operation:literal, $category:expr $(, $hr:expr)?) => {{
        use std::sync::atomic::{AtomicBool, Ordering};
        static REPORTED: AtomicBool = AtomicBool::new(false);
        if !REPORTED.swap(true, Ordering::Relaxed) {
            tracing::warn!(
                operation = $operation,
                category = %$category,
                $(hresult = format_args!("0x{:08X}", $hr as u32),)?
                "game save: operation failed"
            );
        }
    }};
}

/// Documented: the path part (up to the last `/`) letters, digits, `_` and
/// `/`; the file part letters, digits, `_`, `.` and `-`, not empty, not
/// ending in `.`, no `..`; 256 characters at most.
fn valid_container(name: &str) -> bool {
    let (path, file) = name.rsplit_once('/').unwrap_or(("", name));
    name.len() <= 256
        && path
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'/')
        && !file.is_empty()
        && !file.ends_with('.')
        && !file.contains("..")
        && file
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || matches!(b, b'_' | b'.' | b'-'))
}

/// A committed version of a container.
struct Version {
    dir: PathBuf,
    /// Includes occupied newer numbers whose version could not be read.
    highest: u64,
    name: String,
    display: String,
    /// Blob names; blob `i` is the file `i`.
    blobs: Vec<String>,
    blob_sizes: Vec<u64>,
}

impl Version {
    fn blob(&self, i: usize) -> PathBuf {
        self.dir.join(i.to_string())
    }

    fn summary(self) -> Summary {
        Summary {
            dir: self.dir,
            name: self.name,
            display: self.display,
            count: self.blobs.len() as u32,
            bytes: self.blob_sizes.iter().sum(),
        }
    }

    fn replaced_bytes(&self, changes: &[(String, Option<Vec<u8>>)]) -> u64 {
        self.blobs.iter().zip(&self.blob_sizes)
            .filter(|(n, _)| changes.iter().any(|(c, _)| c == *n))
            .map(|(_, size)| size)
            .sum()
    }
}

// Only the current container's blob list needs to be resident during a scan.
struct Summary {
    dir: PathBuf,
    name: String,
    display: String,
    count: u32,
    bytes: u64,
}

/// VIctory's recovery rule: establish a readable version before pruning
/// any older one. A broken newer directory keeps its number, not its priority.
fn current(dir: &Path) -> std::io::Result<Option<Version>> {
    let mut committed = Vec::new();
    let mut highest = 0;
    for entry in std::fs::read_dir(dir)? {
        let entry = entry?;
        let file = entry.file_name();
        let file = file.to_string_lossy();
        if let Some(n) = version_number(&file) {
            highest = highest.max(n);
            if entry.file_type()?.is_dir() { committed.push(n); }
        } else if file.strip_suffix(".new").and_then(version_number).is_some() {
            let _ = std::fs::remove_dir_all(entry.path());
        }
    }
    committed.sort_unstable_by(|a, b| b.cmp(a));
    for (i, number) in committed.iter().enumerate() {
        let path = dir.join(format!("v{number}"));
        let Some(layout::Manifest { name, display, blobs, blob_sizes }) = layout::complete_manifest(&path)? else {
            continue;
        };
        for old in &committed[i + 1..] {
            let _ = std::fs::remove_dir_all(dir.join(format!("v{old}")));
        }
        return Ok(Some(Version { dir: path, highest, name, display, blobs, blob_sizes }));
    }
    if highest == 0 { Ok(None) } else {
        Err(std::io::Error::new(std::io::ErrorKind::InvalidData, "no complete committed save version"))
    }
}

/// The version of container `name` in `dir`; none for a missing container
/// or another name that hashes alike.
fn current_named(dir: &Path, name: &str) -> std::io::Result<Option<Version>> {
    match current(dir) {
        Ok(v) => Ok(v.filter(|v| v.name == name)),
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => Ok(None),
        Err(e) => Err(e),
    }
}

/// A blob of a new version: new data, or the previous version's file.
enum Source<'a> {
    Data(&'a [u8]),
    Kept(PathBuf),
}

/// Writes version `number` of the container in `dir` and commits it.
fn commit(
    dir: &Path,
    number: u64,
    name: &str,
    display: &str,
    blobs: &[(&str, Source<'_>)],
) -> std::io::Result<()> {
    let staged = dir.join(format!("v{number}.new"));
    if staged.exists() {
        std::fs::remove_dir_all(&staged)?;
    }
    std::fs::create_dir_all(&staged)?;
    let write = |path: PathBuf, data: &[u8]| -> std::io::Result<()> {
        let mut file = std::fs::File::create(path)?;
        file.write_all(data)?;
        file.sync_all()
    };
    for (i, (_, source)) in blobs.iter().enumerate() {
        let path = staged.join(i.to_string());
        match source {
            Source::Data(data) => write(path, data)?,
            // Files are never changed in place, so sharing one is safe.
            Source::Kept(from) => std::fs::hard_link(from, &path)
                .or_else(|_| copy_flushed(from, &path))?,
        }
    }
    let names: Vec<&str> = blobs.iter().map(|(n, _)| *n).collect();
    write(staged.join(BLOB_COUNT), &(names.len() as u32).to_le_bytes())?;
    write(staged.join(MANIFEST), &manifest(name, display, &names))?;
    std::fs::rename(&staged, dir.join(format!("v{number}")))?;
    Ok(())
}

// As with a new blob, flush an independent copy before committing it: the
// previous version may be removed immediately on a volume without hard links.
fn copy_flushed(from: &Path, to: &Path) -> std::io::Result<()> {
    let mut source = std::fs::File::open(from)?;
    let mut target = std::fs::File::create_new(to)?;
    std::io::copy(&mut source, &mut target)?;
    target.sync_all()
}

fn versioned_folder(file: &str) -> bool {
    file.rsplit_once('~').is_some_and(|(_, suffix)| {
        suffix.len() == 16 && suffix.bytes().all(|b| b.is_ascii_hexdigit())
    })
}

/// The containers under a provider's root, by exact name; containers in
/// the old one-file-per-blob layout are converted first.
/// Keep the validated totals for this locked operation. Reopening every
/// manifest and blob for quota calculations can hold up a waiting frame.
fn summaries(root: &Path) -> Vec<Summary> {
    let mut out = Vec::new();
    let entries = match std::fs::read_dir(root) {
        Ok(entries) => entries,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => return out,
        Err(e) => {
            save_warning!("scan_provider", e.kind());
            return out;
        }
    };
    for entry in entries {
        let entry = match entry {
            Ok(entry) => entry,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => continue,
            Err(e) => {
                save_warning!("scan_provider_entry", e.kind());
                continue;
            }
        };
        let path = entry.path();
        let file = entry.file_name().to_string_lossy().into_owned();
        if !std::fs::symlink_metadata(&path).is_ok_and(|m| m.is_dir() && !linked(&m)) {
            continue;
        }
        if file.strip_suffix(".gone").is_some_and(versioned_folder) {
            let _ = std::fs::remove_dir_all(&path);
        } else if versioned_folder(&file) {
            match current(&path) {
                Ok(Some(v)) => out.push(v.summary()),
                Ok(None) => {}
                Err(e) if e.kind() == std::io::ErrorKind::NotFound => {}
                Err(e) => save_warning!("discover_container", e.kind()),
            }
        } else if let Some(name) = legacy_name(&file) {
            match migrate(root, &name, &path) {
                Ok(Some(dir)) => match current_named(&dir, &name) {
                    Ok(Some(v)) => out.push(v.summary()),
                    Ok(None) => {}
                    Err(e) => save_warning!("recheck_container", e.kind()),
                },
                Ok(None) => {}
                Err(e) => save_warning!("migrate_legacy", e.kind()),
            }
        }
    }
    // A directory created during migration can also appear in read_dir.
    out.sort_by(|a, b| a.name.cmp(&b.name).then_with(|| a.dir.parent().cmp(&b.dir.parent())));
    out.dedup_by(|a, b| a.name == b.name && a.dir.parent() == b.dir.parent());
    out
}

/// Convert an old save only if every blob and its optional display name are
/// readable. An existing committed save is not proof that these are its files.
fn migrate(root: &Path, name: &str, old: &Path) -> std::io::Result<Option<PathBuf>> {
    use std::fs;
    use std::io::{Error, ErrorKind};

    let dir = container_dir(root, name);
    if dir.try_exists()? && (linked(&fs::symlink_metadata(&dir)?) || current(&dir)?.is_some()) {
        return Ok(None);
    }
    let legacy = layout::legacy_contents(old)?;
    if legacy.blobs.is_empty() {
        return Ok(None); // Leftover files like save.bak must not recreate a deleted slot.
    }
    let display = legacy.display;
    let display_path = old.join(".display");
    let mut blobs = Vec::with_capacity(legacy.blobs.len());
    for (blob, path, size) in legacy.blobs {
        let data = fs::read(&path)?;
        if data.len() as u64 != size {
            return Err(Error::new(ErrorKind::InvalidData, "legacy blob changed while reading"));
        }
        blobs.push((blob, path, data));
    }
    let sources: Vec<_> = blobs.iter().map(|(n, _, data)| (n.as_str(), Source::Data(data))).collect();
    commit(&dir, 1, name, display.as_deref().unwrap_or(""), &sources)?;

    // Never recursively remove a legacy folder. Leave unrelated files and any
    // input that changed while writing the new version in the original place.
    for (_, path, data) in blobs {
        if fs::read(&path).is_ok_and(|bytes| bytes == data) {
            let _ = fs::remove_file(path);
        }
    }
    if let Some(display) = display
        && fs::read_to_string(&display_path).is_ok_and(|s| s == display)
    {
        let _ = fs::remove_file(display_path);
    }
    let _ = fs::remove_dir(old);
    Ok(Some(dir))
}

fn used_bytes(root: &Path) -> u64 {
    summaries(root).iter().map(|v| v.bytes).sum()
}

struct Provider {
    root: PathBuf,
}
struct Container {
    name: String,
    dir: PathBuf,
}
// An opaque update handle owns an Arc. Submit retains an immutable snapshot
// in O(1); only changing a still-in-flight update needs a private copy.
#[derive(Clone)]
struct Update {
    name: String,
    dir: PathBuf,
    display: Option<String>,
    /// Blob writes (`Some`) and deletions (`None`), in order.
    changes: Vec<(String, Option<Vec<u8>>)>,
}

/// A handle we gave out.
fn get<'a, T>(handle: *const T) -> Option<&'a T> {
    // SAFETY: handles are boxes we created and the title has not closed.
    unsafe { handle.as_ref() }
}
fn give<T>(value: T) -> *mut T {
    Box::into_raw(Box::new(value))
}
fn take<T>(handle: *mut T) {
    if !handle.is_null() {
        // SAFETY: as in `get`; closing ends the handle.
        drop(unsafe { Box::from_raw(handle) });
    }
}

impl Provider {
    /// The provider for the only user and `config` (the service
    /// configuration id), under `saves`. An empty id names no
    /// configuration, like none: as a folder name it would be the user's
    /// folder itself, where the other configurations' folders are.
    fn open(saves: &Path, config: Option<&str>) -> Result<Provider, HRESULT> {
        let config = config.filter(|c| !c.is_empty()).unwrap_or("default");
        let root = saves
            .join(format!("{:016X}", xuser::XUID))
            .join(file_name(config));
        std::fs::create_dir_all(&root).map_err(|e| {
            save_warning!("create_provider", e.kind(), NO_ACCESS);
            NO_ACCESS
        })?;
        let _saves = saves_lock();
        summaries(&root); // converts old containers now
        Ok(Provider { root })
    }

    fn remaining(&self) -> u64 {
        let _saves = saves_lock();
        remaining(&self.root)
    }

    fn container(&self, name: &str) -> Container {
        Container {
            name: name.to_owned(),
            dir: container_dir(&self.root, name),
        }
    }
}

fn disk_free(root: &Path) -> u64 {
    let free = storage::disk_free(root);
    if free == u64::MAX {
        save_warning!("query_disk_space", "unknown");
    }
    free
}

/// Quota left under a provider's root, or less if the host disk is fuller.
fn remaining(root: &Path) -> u64 {
    QUOTA
        .saturating_sub(used_bytes(root))
        .min(disk_free(root))
}

/// Why an update writing `written` bytes, `replaced` of them over blobs it
/// replaces, does not fit: past the per-user quota (`used` bytes kept), or
/// past the host disk's `free` bytes, which is not the user's quota (the
/// new version is written before the old one goes, so nothing it replaces
/// counts there).
fn no_room(written: u64, replaced: u64, used: u64, free: u64) -> Option<HRESULT> {
    if written > QUOTA.saturating_sub(used) + replaced {
        save_warning!("submit_update", "quota_exceeded", QUOTA_EXCEEDED);
        Some(QUOTA_EXCEEDED)
    } else if written > free {
        save_warning!("submit_update", "insufficient_disk_space", OUT_OF_LOCAL_STORAGE);
        Some(OUT_OF_LOCAL_STORAGE)
    } else {
        None
    }
}

macro_rules! io_error {
    ($operation:literal, $e:ident) => {{
        let hr = if $e.kind() == std::io::ErrorKind::StorageFull {
            OUT_OF_LOCAL_STORAGE
        } else {
            NO_ACCESS
        };
        save_warning!($operation, $e.kind(), hr);
        hr
    }};
}

impl Update {
    #[cfg(test)]
    fn submit(&self) -> HRESULT {
        self.apply(saves_lock())
    }

    /// Apply as one new version. Returning releases the turn before
    /// publishing status, which can run title code immediately.
    fn apply(&self, _turn: order::Turn<'_>) -> HRESULT {
        let mut current = match current(&self.dir) {
            Ok(v) => v,
            Err(e) if e.kind() == std::io::ErrorKind::NotFound => None,
            Err(e) => return io_error!("load_update_base", e),
        };
        // A temporary failure at provider open must not let a partial update
        // establish a new, empty base that shadows the unresolved legacy save.
        if current.is_none() && let Some(root) = self.dir.parent() {
            let legacy = match legacy_dir(root, &self.name) {
                Ok(path) => path,
                Err(e) => return io_error!("find_legacy", e),
            };
            if let Some(old) = legacy {
                match migrate(root, &self.name, &old) {
                    Ok(Some(dir)) => match current_named(&dir, &self.name) {
                        Ok(Some(v)) => current = Some(v),
                        _ => return NO_ACCESS,
                    },
                    Ok(None) => {}
                    Err(e) => return io_error!("migrate_update_base", e),
                }
            }
        }
        if current.as_ref().is_some_and(|v| v.name != self.name) {
            // Another container's name hashes alike: never mix the two.
            return NO_ACCESS;
        }
        // The blobs after the update: name → new data or the kept file.
        let mut blobs: Vec<(&str, Source<'_>)> = current
            .iter()
            .flat_map(|v| {
                let kept = v.blobs.iter().enumerate();
                kept.map(|(i, n)| (n.as_str(), Source::Kept(v.blob(i))))
            })
            .collect();
        for (name, data) in &self.changes {
            blobs.retain(|(n, _)| n != name);
            if let Some(data) = data {
                blobs.push((name, Source::Data(data)));
            }
        }
        blobs.sort_by(|a, b| a.0.cmp(b.0));
        let written: usize = blobs
            .iter()
            .map(|(_, s)| match s {
                Source::Data(d) => d.len(),
                Source::Kept(_) => 0,
            })
            .sum();
        if written > MAX_UPDATE {
            save_warning!("submit_update", "update_too_big", UPDATE_TOO_BIG);
            return UPDATE_TOO_BIG;
        }
        let replaced = current.as_ref().map_or(0, |v| v.replaced_bytes(&self.changes));
        let root = self.dir.parent().unwrap_or(&self.dir);
        let free = disk_free(root);
        if let Some(hr) = no_room(written as u64, replaced, used_bytes(root), free) {
            return hr;
        }
        let display = self.display.as_deref();
        let display = display.or(current.as_ref().map(|v| v.display.as_str()));
        let Some(number) = current.as_ref().map_or(Some(1), |v| v.highest.checked_add(1)) else { return NO_ACCESS };
        if let Err(e) = commit(&self.dir, number, &self.name, display.unwrap_or(""), &blobs) {
            return io_error!("commit_update", e);
        }
        // The old version is garbage now; a crash here leaves it for later.
        if let Some(old) = &current {
            let _ = std::fs::remove_dir_all(&old.dir);
        }
        S_OK
    }
}

/// Every file under `dir` with its bytes, for comparing a folder before and
/// after.
#[cfg(test)]
fn snapshot(dir: &Path) -> Vec<(PathBuf, Vec<u8>)> {
    let mut out = Vec::new();
    for entry in std::fs::read_dir(dir).into_iter().flatten().flatten() {
        let path = entry.path();
        if path.is_dir() {
            out.extend(snapshot(&path));
        } else {
            out.push((path.clone(), std::fs::read(&path).unwrap()));
        }
    }
    out.sort();
    out
}

/// The online profile starts from the package's shared base only, the same
/// for every player, and is replaced by a new base; the player's
/// single-player saves are never read into it nor changed by it.
#[cfg(test)]
#[test]
fn the_online_profile_starts_from_the_shared_base_and_never_from_single_player_saves() {
    let unique = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
    let dir = std::env::temp_dir().join(format!("larp-profile-{}-{unique}", std::process::id()));
    let usual = dir.join(runtime::saves_folder(None));
    let online = dir.join(runtime::saves_folder(Some("online")));
    let package = dir.join("runner").join("online-base");

    // The player's single-player game (a decoy: never to be seen online).
    let story = Provider::open(&usual, None).unwrap();
    let slot = story.container("slot1");
    commit(&slot.dir, 1, "slot1", "Story", &[("data", Source::Data(b"chapter 3, $20 000"))]).unwrap();
    let before = snapshot(&usual);

    // No base in the package yet: the profile starts empty, as a new game.
    let first = seed_profile(Some(&package), &online).unwrap();
    assert!(first.contains("no shared base"), "{first}");
    let net = Provider::open(&online, None).unwrap();
    assert!(summaries(&net.root).is_empty());

    // The package's base, version 1: the profile becomes it (a save made
    // before is replaced, the progress being the server's).
    let shipped = Provider::open(&package, None).unwrap();
    commit(&shipped.container("slot1").dir, 1, "slot1", "Base", &[("data", Source::Data(b"base 1"))]).unwrap();
    std::fs::write(package.join(BASE_VERSION), "1\n").unwrap();
    let update = Update { dir: net.container("slot1").dir, name: "slot1".into(), display: None,
        changes: vec![("data".into(), Some(b"empty start".to_vec()))] };
    assert_eq!(update.submit(), S_OK);
    let put = seed_profile(Some(&package), &online).unwrap();
    assert!(put.contains("shared base 1"), "{put}");
    assert_eq!(read(&net.container("slot1"), None).unwrap()[0].1, b"base 1");

    // Online saves stay online; the same base is not put again.
    let update = Update { dir: net.container("slot1").dir, name: "slot1".into(), display: None,
        changes: vec![("data".into(), Some(b"online autosave".to_vec()))] };
    assert_eq!(update.submit(), S_OK);
    assert_eq!(seed_profile(Some(&package), &online), None);
    assert_eq!(read(&net.container("slot1"), None).unwrap()[0].1, b"online autosave");

    // A new base (version 2) replaces the profile at the next start.
    commit(&shipped.container("slot1").dir, 2, "slot1", "Base", &[("data", Source::Data(b"base 2"))]).unwrap();
    std::fs::remove_dir_all(shipped.container("slot1").dir.join("v1")).unwrap();
    std::fs::write(package.join(BASE_VERSION), "2").unwrap();
    let put = seed_profile(Some(&package), &online).unwrap();
    assert!(put.contains("shared base 2"), "{put}");
    assert_eq!(read(&net.container("slot1"), None).unwrap()[0].1, b"base 2");
    assert!(!online.with_extension("seed").exists() && !online.with_extension("old").exists());

    // The single-player saves: byte for byte as they were, never in the profile.
    assert_eq!(snapshot(&usual), before);
    assert!(snapshot(&online).iter().all(|(_, bytes)| bytes != b"chapter 3, $20 000"));
    std::fs::remove_dir_all(dir).unwrap();
}

/// The player's game settings (language, audio, controls) come into the
/// online profile once, when it has none; then they are the profile's own,
/// kept through a new base. Nothing else of the single-player saves comes
/// along, and they are not changed.
#[cfg(test)]
#[test]
fn the_players_game_settings_come_into_the_online_profile_once_and_then_stay_its_own() {
    let unique = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
    let dir = std::env::temp_dir().join(format!("larp-settings-{}-{unique}", std::process::id()));
    let usual = dir.join(runtime::saves_folder(None));
    let online = dir.join(runtime::saves_folder(Some("online")));
    let package = dir.join("online-base");

    // The single-player saves: the title's settings and a story slot (a decoy).
    let story = Provider::open(&usual, Some("cfg")).unwrap();
    commit(&story.container(SETTINGS).dir, 3, SETTINGS, "", &[("data", Source::Data(b"ru, mnk"))]).unwrap();
    commit(&story.container("SARC0000").dir, 1, "SARC0000", "", &[("data", Source::Data(b"chapter 3"))]).unwrap();
    let before = snapshot(&usual);

    // The first online start (no base yet): the settings come, the story does not.
    seed_profile(Some(&package), &online);
    assert_eq!(carry_settings(&usual, &online), 1);
    let net = Provider::open(&online, Some("cfg")).unwrap();
    assert_eq!(read(&net.container(SETTINGS), None).unwrap()[0].1, b"ru, mnk");
    let names: Vec<String> = summaries(&net.root).into_iter().map(|c| c.name).collect();
    assert_eq!(names, [SETTINGS]);

    // Changed online: kept, and not taken again from the single-player saves.
    let update = Update { dir: net.container(SETTINGS).dir, name: SETTINGS.into(), display: None,
        changes: vec![("data".into(), Some(b"en, pad".to_vec()))] };
    assert_eq!(update.submit(), S_OK);
    assert_eq!(carry_settings(&usual, &online), 0);
    assert_eq!(read(&net.container(SETTINGS), None).unwrap()[0].1, b"en, pad");

    // A base comes: the story is the base's, the settings still the profile's own.
    let shipped = Provider::open(&package, Some("cfg")).unwrap();
    commit(&shipped.container("SARC0000").dir, 1, "SARC0000", "", &[("data", Source::Data(b"base story"))]).unwrap();
    std::fs::write(package.join(BASE_VERSION), "1").unwrap();
    seed_profile(Some(&package), &online).unwrap();
    assert_eq!(carry_settings(&usual, &online), 0);
    assert_eq!(read(&net.container("SARC0000"), None).unwrap()[0].1, b"base story");
    assert_eq!(read(&net.container(SETTINGS), None).unwrap()[0].1, b"en, pad");
    assert!(!online.join("settings.seed").exists());

    assert_eq!(snapshot(&usual), before);
    std::fs::remove_dir_all(dir).unwrap();
}

/// LinkoArts: the RP server's profile (`rp`) starts from the package's
/// `online-base` when the package has no `rp-base`, and from its own when it
/// has one; the online profile from `online-base` either way.
#[cfg(test)]
#[test]
fn a_profile_without_a_base_of_its_own_starts_from_the_shared_one() {
    let unique = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
    let runner = std::env::temp_dir().join(format!("larp-base-in-{unique}"));
    std::fs::create_dir_all(runner.join("online-base")).unwrap();
    assert_eq!(base_in(&runner, "rp"), runner.join("online-base"));
    assert_eq!(base_in(&runner, "online"), runner.join("online-base"));
    // A file of that name is no base.
    std::fs::write(runner.join("rp-base"), b"").unwrap();
    assert_eq!(base_in(&runner, "rp"), runner.join("online-base"));
    std::fs::remove_file(runner.join("rp-base")).unwrap();
    std::fs::create_dir_all(runner.join("rp-base")).unwrap();
    assert_eq!(base_in(&runner, "rp"), runner.join("rp-base"));
    // And the profile seeded from the shared base holds it.
    std::fs::write(runner.join("online-base").join(BASE_VERSION), "1\n").unwrap();
    std::fs::remove_dir_all(runner.join("rp-base")).unwrap();
    let profile = runner.join("saves-rp");
    let said = seed_profile(Some(&base_in(&runner, "rp")), &profile).unwrap();
    assert!(said.contains("shared base 1 put in"), "{said}");
    assert_eq!(std::fs::read_to_string(profile.join(BASE_VERSION)).unwrap(), "1\n");
    std::fs::remove_dir_all(runner).unwrap();
}

/// The base the package ships (`linkoarts/online-base`, `runner\online-base`
/// in the ZIP): a profile made from it opens, and the title reads its story
/// slot and its player whole.
/// Base 2 (15 Dec 2026, world-sync): the money of the online start made
/// nothing: $1 cash and $1 stashed (the title keeps no less), no bank. It holds no game settings (the player's own
/// come in), and opening the profile leaves the base as it is.
#[cfg(test)]
#[test]
fn the_shipped_online_base_opens_as_a_profile_the_title_reads() {
    const CONFIG: &str = "00000000-0000-0000-0000-00007952987a";
    let shipped = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../linkoarts/online-base");
    let before = snapshot(&shipped);
    let unique = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
    let dir = std::env::temp_dir().join(format!("larp-shipped-{}-{unique}", std::process::id()));
    let online = dir.join(runtime::saves_folder(Some("online")));

    let put = seed_profile(Some(&shipped), &online).unwrap();
    assert!(put.contains("shared base 2 put in (8 files)"), "{put}");
    let net = Provider::open(&online, Some(CONFIG)).unwrap();
    let mut names: Vec<String> = summaries(&net.root).into_iter().map(|c| c.name).collect();
    names.sort();
    assert_eq!(names, ["Player", "SARC0015"]);
    for (slot, size) in [("SARC0015", 325_216), ("Player", 2012)] {
        let blobs = read(&net.container(slot), None).unwrap();
        let got: Vec<(&str, usize)> = blobs.iter().map(|(n, d)| (n.as_str(), d.len())).collect();
        assert_eq!(got, [("Save Game Data", size), ("Save Game Header", 296)], "{slot}");
        assert_eq!(&blobs[0].1[..4], b"ASAV", "{slot}");
    }
    assert_eq!(seed_profile(Some(&shipped), &online), None);

    assert_eq!(snapshot(&shipped), before);
    std::fs::remove_dir_all(dir).unwrap();
}

/// The RP server's base the package ships (`linkoarts/rp-base`): a player's `rp` profile on an
/// older base takes it whole and keeps its own game settings; the profile then opens, and the
/// single player's saves beside it stay byte for byte.
#[cfg(test)]
#[test]
fn an_rp_profile_on_the_old_base_moves_to_the_shipped_finished_game() {
    const CONFIG: &str = "00000000-0000-0000-0000-00007952987a";
    let package = Path::new(env!("CARGO_MANIFEST_DIR")).join("../../linkoarts");
    let version = |dir: &Path| std::fs::read_to_string(dir.join(BASE_VERSION)).unwrap().trim().to_owned();
    let unique = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
    let dir = std::env::temp_dir().join(format!("larp-shipped-rp-{}-{unique}", std::process::id()));
    let single = dir.join(runtime::saves_folder(None));
    copy_tree(&package.join("online-base"), &single).unwrap();
    let before = snapshot(&single);

    // The player's profile of the build before: the old base, played on, with settings of its own.
    let rp = dir.join(runtime::saves_folder(Some("rp")));
    seed_profile(Some(&package.join("online-base")), &rp).unwrap();
    {
        let old = Provider::open(&rp, Some(CONFIG)).unwrap();
        for (name, data) in [("SARC0015", &b"played"[..]), (SETTINGS, b"ru, pad")] {
            let update = Update { dir: old.container(name).dir, name: name.into(), display: None, changes: vec![("own".into(), Some(data.to_vec()))] };
            assert_eq!(update.submit(), S_OK, "{name}");
        }
    }

    let shipped = package.join("rp-base");
    assert_ne!(version(&shipped), version(&package.join("online-base")), "else the old profile stays");
    let put = seed_profile(Some(&shipped), &rp).unwrap();
    assert!(put.contains(&format!("shared base {} put in", version(&shipped))), "{put}");
    let net = Provider::open(&rp, Some(CONFIG)).unwrap();
    for (slot, size) in [("SARC0015", 637_504), ("Player", 2012)] {
        let blobs = read(&net.container(slot), None).unwrap();
        let got: Vec<(&str, usize)> = blobs.iter().map(|(n, d)| (n.as_str(), d.len())).collect();
        assert_eq!(got, [("Save Game Data", size), ("Save Game Header", 296)], "{slot}");
        assert_eq!(&blobs[0].1[..4], b"ASAV", "{slot}");
    }
    assert_eq!(read(&net.container(SETTINGS), None).unwrap()[0].1, b"ru, pad");
    assert_eq!(seed_profile(Some(&shipped), &rp), None, "once");

    // The base before this one had the same slots: a profile on it, played on, moves too.
    let save = read(&net.container("SARC0015"), None).unwrap()[0].1.clone();
    let slot = net.container("SARC0015");
    let update = Update { dir: slot.dir, name: slot.name, display: None, changes: vec![("Save Game Data".into(), Some(b"played".to_vec()))] };
    assert_eq!(update.submit(), S_OK);
    std::fs::write(rp.join(BASE_VERSION), "102").unwrap();
    assert!(seed_profile(Some(&shipped), &rp).is_some(), "the profile on base 102 stays");
    let net = Provider::open(&rp, Some(CONFIG)).unwrap();
    assert!(read(&net.container("SARC0015"), None).unwrap()[0].1 == save, "the played save is left in place");
    assert_eq!(read(&net.container(SETTINGS), None).unwrap()[0].1, b"ru, pad");
    assert_eq!(seed_profile(Some(&shipped), &rp), None, "once");
    assert_eq!(snapshot(&single), before);
    std::fs::remove_dir_all(dir).unwrap();
}

#[cfg(test)]
#[test]
fn a_bad_newer_version_does_not_displace_the_last_complete_save() {
    let unique = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
    let root = std::env::temp_dir().join(format!("larp-recover-{}-{unique}", std::process::id()));
    let dir = container_dir(&root, "test");
    commit(&dir, 1, "test", "", &[("checkpoint", Source::Data(b"last good"))]).unwrap();
    std::fs::create_dir(dir.join("v2")).unwrap();
    std::fs::write(dir.join("v2/manifest"), b"torn").unwrap();
    std::fs::create_dir(dir.join("v3")).unwrap();
    std::fs::write(dir.join("v3/manifest"), manifest("test", "", &["missing"])).unwrap();
    commit(&dir, 4, "another slot", "", &[("checkpoint", Source::Data(b"wrong slot"))]).unwrap();
    std::fs::create_dir(dir.join("v09")).unwrap();
    let c = Container { dir: dir.clone(), name: "test".into() };
    assert_eq!(read(&c, None).unwrap()[0].1, b"last good");
    let update = Update { dir: dir.clone(), name: "test".into(), display: None,
        changes: vec![("checkpoint".into(), Some(b"next".to_vec()))] };
    assert_eq!(update.submit(), S_OK);
    assert!(dir.join("v5/manifest").is_file());
    assert_eq!(read(&c, None).unwrap()[0].1, b"next");
    assert!(dir.join("v09").is_dir());
    std::fs::remove_dir_all(root).unwrap();
}

#[cfg(test)]
mod legacy_tests {
    use super::*;
    use std::fs;
    use std::sync::Mutex;

    fn containers(root: &Path) -> Vec<(String, PathBuf)> {
        summaries(root).into_iter().map(|v| (v.name, v.dir.parent().unwrap().to_owned())).collect()
    }

    #[test]
    fn quota_uses_only_complete_versions_and_refreshes_between_operations() {
        let fixture = Fixture::new();
        let root = &fixture.0;
        let first = container_dir(root, "first");
        let second = container_dir(root, "second");
        commit(&first, 1, "first", "", &[("one", Source::Data(b"123")), ("two", Source::Data(b"45"))]).unwrap();
        commit(&second, 1, "second", "", &[("three", Source::Data(b"abc"))]).unwrap();
        fs::create_dir(first.join("v2")).unwrap();
        fs::write(first.join("v2/manifest"), manifest("first", "", &["torn"])).unwrap();
        assert_eq!(used_bytes(root), 8);
        let update = Update {
            dir: first.clone(), name: "first".into(), display: None,
            changes: vec![("one".into(), Some(b"6".to_vec()))],
        };
        let old = current(&first).unwrap().unwrap();
        let credit = old.replaced_bytes(&update.changes);
        assert_eq!(credit, 3);
        assert_eq!(no_room(3, credit, QUOTA, 3), None);
        assert_eq!(update.submit(), S_OK);
        assert_eq!(used_bytes(root), 6);
        let reported: Vec<_> = summaries(root).into_iter().map(|v| (v.name, v.count, v.bytes)).collect();
        assert_eq!(reported, [("first".to_owned(), 2, 3), ("second".to_owned(), 1, 3)]);
        assert_eq!(current(&first).unwrap().unwrap().blob_sizes, [1, 2]);
        fs::write(second.join("v1/0"), b"abcd").unwrap();
        assert_eq!(used_bytes(root), 7);
    }

    pub(super) struct Fixture(pub(super) PathBuf);

    impl Fixture {
        pub(super) fn new() -> Self {
            use std::sync::atomic::{AtomicUsize, Ordering};
            static NEXT: AtomicUsize = AtomicUsize::new(0);
            let id = NEXT.fetch_add(1, Ordering::Relaxed);
            let unique = std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
            let path = std::env::temp_dir().join(format!("larp-legacy-{}-{unique}-{id}", std::process::id()));
            fs::create_dir(&path).unwrap();
            Self(path)
        }
    }

    impl Drop for Fixture {
        fn drop(&mut self) {
            let _ = fs::remove_dir_all(&self.0);
        }
    }

    // Capture the actual fields on this test thread without installing a global logger.
    #[derive(Clone, Default)]
    struct Warnings(std::sync::Arc<Mutex<Vec<String>>>);

    impl tracing::Subscriber for Warnings {
        fn enabled(&self, _: &tracing::Metadata<'_>) -> bool { true }
        fn new_span(&self, _: &tracing::span::Attributes<'_>) -> tracing::span::Id {
            tracing::span::Id::from_u64(1)
        }
        fn record(&self, _: &tracing::span::Id, _: &tracing::span::Record<'_>) {}
        fn record_follows_from(&self, _: &tracing::span::Id, _: &tracing::span::Id) {}
        fn enter(&self, _: &tracing::span::Id) {}
        fn exit(&self, _: &tracing::span::Id) {}
        fn event(&self, event: &tracing::Event<'_>) {
            let mut line = event.metadata().level().to_string();
            event.record(&mut |field: &tracing::field::Field, value: &dyn std::fmt::Debug| {
                line.push_str(&format!(" {}={value:?}", field.name()));
            });
            self.0.lock().unwrap().push(line);
        }
    }

    #[test]
    fn discovery_warns_only_when_no_committed_version_is_readable() {
        extern "system" fn count(_: *const BlobInfo, context: *mut c_void) -> bool {
            // SAFETY: enumerate passes a live, exclusive counter for this call.
            unsafe { *context.cast::<usize>() += 1 };
            true
        }
        let fixture = Fixture::new();
        let root = &fixture.0;
        let name = "private_slot";
        let dir = container_dir(root, name);
        let c = Container { dir: dir.clone(), name: name.into() };
        let enumerate = || {
            let mut calls = 0_usize;
            let null = std::ptr::null();
            let context = (&raw mut calls).cast();
            assert_eq!(enumerate_blobs(null, &c, null.cast(), context, Some(count)), S_OK);
            calls
        };
        let log = Warnings::default();
        let _guard = tracing::subscriber::set_default(log.clone());
        assert_eq!(enumerate(), 0);
        fs::create_dir(&dir).unwrap();
        assert!(containers(root).is_empty());
        assert_eq!(enumerate(), 0);
        commit(&dir, 1, name, "private_display", &[]).unwrap();
        assert_eq!(enumerate(), 0);
        commit(&dir, 2, name, "", &[("private_blob", Source::Data(b"kept"))]).unwrap();
        fs::create_dir(dir.join("v3")).unwrap();
        assert_eq!(containers(root).len(), 1);
        assert_eq!(enumerate(), 1);
        assert!(log.0.lock().unwrap().is_empty());

        fs::remove_file(dir.join("v2/0")).unwrap();
        for _ in 0..3 {
            assert!(containers(root).is_empty());
            assert_eq!(enumerate(), 0);
        }
        assert!(dir.join("v2/manifest").exists());
        let lines = log.0.lock().unwrap();
        assert_eq!(lines.len(), 2, "{lines:?}");
        for (line, op) in lines.iter().zip(["discover_container", "enumerate_blobs"]) {
            assert!(line.starts_with("WARN") && line.contains(op) && line.contains("category="));
            assert!(!line.contains("private") && !line.contains("larp-legacy-"));
            assert!(!line.contains("no complete committed") && !line.contains("hresult"));
        }
    }

    #[test]
    fn provider_and_update_failures_keep_their_codes_and_hide_private_data() {
        let fixture = Fixture::new();
        let root = &fixture.0;
        let blocked = root.join("private.file");
        fs::write(&blocked, b"keep").unwrap();
        let log = Warnings::default();
        let _guard = tracing::subscriber::set_default(log.clone());
        assert!(matches!(Provider::open(&blocked, Some("private_config")), Err(NO_ACCESS)));
        assert_eq!(fs::read(blocked).unwrap(), b"keep");
        assert_eq!(no_room(1, 1, QUOTA, 1), None);
        assert_eq!(no_room(1, 0, QUOTA, 0), Some(QUOTA_EXCEEDED));
        assert_eq!(no_room(1, 1, QUOTA, 0), Some(OUT_OF_LOCAL_STORAGE));

        let mut update = Arc::new(Update {
            name: "private_slot".into(), dir: container_dir(root, "private_slot"),
            display: None, changes: Vec::new(),
        });
        let mut bytes = vec![0; MAX_UPDATE + 1];
        let hr = write_blob(
            std::ptr::null(), &mut update, c"private_blob".as_ptr(), bytes.as_ptr(), bytes.len(),
        );
        assert_eq!(hr, UPDATE_TOO_BIG);
        let update = Arc::make_mut(&mut update);
        assert!(update.changes.is_empty());
        bytes.pop();
        update.changes.push(("private_blob".into(), Some(bytes)));
        update.changes.push(("extra".into(), Some(vec![0])));
        assert_eq!(update.submit(), UPDATE_TOO_BIG);
        assert!(!update.dir.exists());

        let lines = log.0.lock().unwrap();
        assert_eq!(lines.len(), 5, "{lines:?}");
        for (line, (label, hr)) in lines.iter().zip([
            ("create_provider", NO_ACCESS), ("quota_exceeded", QUOTA_EXCEEDED),
            ("insufficient_disk_space", OUT_OF_LOCAL_STORAGE), ("write_blob", UPDATE_TOO_BIG),
            ("submit_update", UPDATE_TOO_BIG),
        ]) {
            assert!(line.starts_with("WARN") && line.contains("operation=") && line.contains("category="));
            assert!(line.contains(label) && line.contains(&format!("hresult=0x{:08X}", hr as u32)));
            assert!(!line.contains("private") && !line.contains("larp-legacy-"));
        }
    }

    #[test]
    fn migration_waits_for_every_blob_and_preserves_unrelated_files() {
        let fixture = Fixture::new();
        let root = &fixture.0;
        let old = root.join("SARC0001");
        let dir = container_dir(root, "SARC0001");
        fs::create_dir(&old).unwrap();
        fs::write(old.join("save"), b"story").unwrap();
        fs::write(old.join("save.bak"), b"personal backup").unwrap();
        fs::write(old.join("my notes"), b"personal notes").unwrap();
        fs::create_dir(root.join("notes.gone")).unwrap();
        fs::write(old.join(".display"), b"Slot 1").unwrap();
        fs::create_dir(old.join("checkpoint")).unwrap();
        fs::write(old.join("checkpoint/inside"), b"more").unwrap();
        assert!(containers(root).is_empty());
        let update = Update { dir: dir.clone(), name: "SARC0001".into(), display: None,
            changes: vec![("note".into(), Some(b"new".to_vec()))] };
        assert_eq!(update.submit(), NO_ACCESS);
        assert!(!dir.exists());
        assert_eq!(fs::read(old.join("save")).unwrap(), b"story");
        assert_eq!(fs::read(old.join("checkpoint/inside")).unwrap(), b"more");

        fs::rename(old.join("checkpoint"), old.join("kept.folder")).unwrap();
        fs::write(old.join("checkpoint"), b"more").unwrap();
        for _ in 0..2 {
            assert_eq!(containers(root), [("SARC0001".to_string(), dir.clone())]);
        }
        let c = Container { name: "SARC0001".into(), dir };
        assert_eq!(read(&c, None).unwrap(), [
            ("checkpoint".to_string(), b"more".to_vec()),
            ("save".to_string(), b"story".to_vec()),
        ]);
        assert_eq!(current(&c.dir).unwrap().unwrap().display, "Slot 1");
        assert!(!old.join("save").exists());
        assert_eq!(delete(root, "SARC0001"), S_OK);
        assert!(containers(root).is_empty());
        assert_eq!(fs::read(old.join("save.bak")).unwrap(), b"personal backup");
        assert_eq!(fs::read(old.join("my notes")).unwrap(), b"personal notes");
        assert!(root.join("notes.gone").is_dir());
        assert_eq!(fs::read(old.join("kept.folder/inside")).unwrap(), b"more");
    }

    #[test]
    fn coexistence_and_invalid_display_do_not_erase_legacy_data() {
        let fixture = Fixture::new();
        let root = &fixture.0;
        let old = root.join("slot");
        let dir = container_dir(root, "slot");
        fs::create_dir(&old).unwrap();
        fs::write(old.join("save"), b"legacy").unwrap();
        fs::write(old.join(".display"), b"\xff\xfe").unwrap();
        assert!(containers(root).is_empty());
        assert!(!dir.exists());
        fs::write(old.join(".display"), "Slot").unwrap();
        commit(&dir, 1, "slot", "", &[("save", Source::Data(b"current"))]).unwrap();
        assert_eq!(containers(root), [("slot".to_owned(), dir.clone())]);
        assert_eq!(fs::read(old.join("save")).unwrap(), b"legacy");
        assert_eq!(fs::read(dir.join("v1/0")).unwrap(), b"current");
        assert_eq!(delete(root, "slot"), S_OK);
        for _ in 0..2 {
            assert!(containers(root).is_empty());
        }
        let backup = dir.with_extension("legacy");
        assert_eq!(fs::read(backup.join("save")).unwrap(), b"legacy");
        assert_eq!(fs::read(backup.join(".display")).unwrap(), b"Slot");
        assert!(!old.exists());
    }

    #[test]
    fn deleting_a_slot_with_partial_cleanup_keeps_prior_backups_and_starts_fresh() {
        let fixture = Fixture::new();
        let root = &fixture.0;
        let dir = container_dir(root, "slot");
        let old = root.join("slot");
        fs::create_dir(&old).unwrap();
        fs::write(old.join("checkpoint"), b"leftover").unwrap();
        fs::write(old.join("save.bak"), b"personal backup").unwrap();
        let backup = dir.with_extension("legacy");
        fs::create_dir(&backup).unwrap();
        fs::write(backup.join("save"), b"previous backup").unwrap();
        commit(&dir, 1, "slot", "", &[
            ("checkpoint", Source::Data(b"leftover")),
            ("save", Source::Data(b"complete")),
        ]).unwrap();
        assert_eq!(delete(root, "slot"), S_OK);
        assert!(containers(root).is_empty());
        assert_eq!(fs::read(backup.join("save")).unwrap(), b"previous backup");
        let retained = dir.with_extension("legacy.1");
        assert_eq!(fs::read(retained.join("checkpoint")).unwrap(), b"leftover");
        assert_eq!(fs::read(retained.join("save.bak")).unwrap(), b"personal backup");

        // A subsequent update also probes the old name without enumeration.
        let update = Update { dir: dir.clone(), name: "slot".into(), display: None,
            changes: vec![("save".into(), Some(b"new".to_vec()))] };
        assert_eq!(update.submit(), S_OK);
        assert_eq!(read(&Container { name: "slot".into(), dir }, None).unwrap(),
            [("save".to_string(), b"new".to_vec())]);
        assert_eq!(delete(root, "slot"), S_OK);
        assert!(containers(root).is_empty());
        assert_eq!(fs::read(retained.join("checkpoint")).unwrap(), b"leftover");
    }

    #[test]
    fn deleting_an_unmigrated_slot_keeps_it_out_of_later_enumerations() {
        let fixture = Fixture::new();
        let root = &fixture.0;
        let old = root.join("slot");
        fs::create_dir(&old).unwrap();
        fs::write(old.join("save"), b"recoverable").unwrap();
        fs::write(old.join(".display"), b"\xff\xfe").unwrap();
        assert!(containers(root).is_empty());
        let dir = container_dir(root, "slot");
        assert!(!dir.exists());
        assert_eq!(delete(root, "slot"), S_OK);
        let backup = dir.with_extension("legacy");
        assert_eq!(fs::read(backup.join("save")).unwrap(), b"recoverable");
        fs::write(backup.join(".display"), "Readable again").unwrap();
        assert!(containers(root).is_empty());
        assert_eq!(delete(root, "slot"), S_OK);
        assert!(!old.exists());
        let missing = root.join("missing");
        assert_eq!(delete(&missing, "slot"), S_OK);
        assert!(!missing.exists());
    }

    #[test]
    fn new_slots_never_probe_overlong_or_case_folded_legacy_paths() {
        let fixture = Fixture::new();
        let root = &fixture.0;
        let old = root.join("Slot");
        fs::create_dir(&old).unwrap();
        fs::write(old.join("save"), b"other case").unwrap();
        // Keep provider-wide quota accounting from migrating this slot.
        fs::write(old.join(".display"), b"\xff\xfe").unwrap();
        let long = format!("{}x", "a.".repeat(127));
        assert!(valid_container(&long) && file_name(&long).len() > 255);
        for name in ["slot", long.as_str()] {
            assert!(legacy_dir(root, name).unwrap().is_none());
            let dir = container_dir(root, name);
            let update = Update { dir: dir.clone(), name: name.into(), display: None,
                changes: vec![("new".into(), Some(b"fresh".to_vec()))] };
            assert_eq!(update.submit(), S_OK);
            assert_eq!(read(&Container { name: name.into(), dir }, None).unwrap(),
                [("new".to_string(), b"fresh".to_vec())]);
            assert_eq!(delete(root, name), S_OK);
            assert_eq!(fs::read(old.join("save")).unwrap(), b"other case");
        }
        assert_eq!(legacy_dir(root, "Slot").unwrap(), Some(old));
    }

    #[test]
    fn a_conflicting_legacy_path_does_not_count_as_a_missing_save() {
        let fixture = Fixture::new();
        let old = fixture.0.join("slot");
        fs::write(&old, b"personal file").unwrap();
        let dir = container_dir(&fixture.0, "slot");
        let update = Update { dir: dir.clone(), name: "slot".into(), display: None,
            changes: vec![("save".into(), Some(b"new".to_vec()))] };
        assert_eq!(update.submit(), NO_ACCESS);
        assert!(!dir.exists());
        assert_eq!(delete(&fixture.0, "slot"), NO_ACCESS);
        assert_eq!(fs::read(old).unwrap(), b"personal file");
    }

    #[cfg(windows)]
    #[test]
    fn a_failed_quarantine_leaves_the_current_version_live() {
        use std::os::windows::fs::OpenOptionsExt;
        let fixture = Fixture::new();
        let root = &fixture.0;
        let old = root.join("slot");
        let dir = container_dir(root, "slot");
        fs::create_dir(&old).unwrap();
        fs::write(old.join("save"), b"old").unwrap();
        commit(&dir, 1, "slot", "", &[("save", Source::Data(b"active"))]).unwrap();
        // Open a directory without FILE_SHARE_DELETE to exercise a real rename failure.
        let lock = fs::OpenOptions::new().read(true).share_mode(3)
            .custom_flags(0x0200_0000).open(&old).unwrap();
        assert_eq!(delete(root, "slot"), NO_ACCESS);
        assert_eq!(fs::read(dir.join("v1/0")).unwrap(), b"active");
        assert_eq!(fs::read(old.join("save")).unwrap(), b"old");
        drop(lock);
        assert_eq!(delete(root, "slot"), S_OK);
        assert!(containers(root).is_empty());
    }

    #[cfg(windows)]
    #[test]
    fn a_locked_blob_is_retryable_without_shadowing_the_old_save() {
        use std::os::windows::fs::OpenOptionsExt;
        let fixture = Fixture::new();
        let old = fixture.0.join("slot");
        fs::create_dir(&old).unwrap();
        let save = old.join("save");
        fs::write(&save, b"locked").unwrap();
        let lock = fs::OpenOptions::new().read(true).share_mode(0).open(&save).unwrap();
        assert!(containers(&fixture.0).is_empty());
        assert!(!container_dir(&fixture.0, "slot").exists());
        drop(lock);
        assert_eq!(fs::read(&save).unwrap(), b"locked");
        let dir = container_dir(&fixture.0, "slot");
        let update = Update { dir: dir.clone(), name: "slot".into(), display: None,
            changes: vec![("note".into(), Some(b"new".to_vec()))] };
        assert_eq!(update.submit(), S_OK);
        assert_eq!(read(&Container { name: "slot".into(), dir }, None).unwrap(), [
            ("note".to_string(), b"new".to_vec()), ("save".to_string(), b"locked".to_vec())
        ]);
        assert!(!old.exists());
    }

    #[test]
    fn copied_blob_survives_removal_of_its_source() {
        let fixture = Fixture::new();
        let source = fixture.0.join("source");
        let target = fixture.0.join("target");
        fs::write(&source, b"kept").unwrap();
        copy_flushed(&source, &target).unwrap();
        fs::remove_file(&source).unwrap();
        assert_eq!(fs::read(&target).unwrap(), b"kept");
        assert!(copy_flushed(&source, &target).is_err());
    }
}

/// Do not construct root.join(file_name(name)): a valid new name may exceed
/// the old filesystem component limit, and a case-insensitive lookup could
/// consume a different slot. Only a missing provider or no exact match is absent.
fn legacy_dir(root: &Path, name: &str) -> std::io::Result<Option<PathBuf>> {
    use std::io::{Error, ErrorKind};
    let entries = match std::fs::read_dir(root) {
        Ok(entries) => entries,
        Err(e) if e.kind() == ErrorKind::NotFound => return Ok(None),
        Err(e) => return Err(e),
    };
    let mut matched = None;
    for entry in entries {
        let entry = entry?;
        if entry.file_name().to_str().and_then(legacy_name).as_deref() != Some(name) {
            continue;
        }
        let meta = entry.metadata()?;
        if linked(&meta) || !meta.is_dir() || matched.is_some() {
            return Err(Error::new(ErrorKind::InvalidData, "invalid or ambiguous legacy save folder"));
        }
        matched = Some(entry.path());
    }
    Ok(matched)
}

/// A conflicting old slot or a blob left after incomplete cleanup must not
/// become the live save again when the versioned slot is deleted. Keep the
/// whole old folder recoverable under a name ignored by both save scanners.
/// This happens first: a failed rename cannot lose the committed version.
fn quarantine_legacy(root: &Path, name: &str, dir: &Path) -> std::io::Result<()> {
    use std::fs;
    use std::io::ErrorKind;

    let Some(old) = legacy_dir(root, name)? else {
        return Ok(());
    };
    let mut has_blob = false;
    for child in fs::read_dir(&old)? {
        if child?.file_name().to_str().and_then(legacy_name).is_some() {
            has_blob = true;
            break;
        }
    }
    if !has_blob {
        return Ok(()); // Leave a folder with only unrelated files in place.
    }
    let mut backup = dir.with_extension("legacy");
    let mut suffix = 0_u64;
    loop {
        match fs::symlink_metadata(&backup) {
            Err(e) if e.kind() == ErrorKind::NotFound => break,
            Err(e) => return Err(e),
            Ok(_) => {
                suffix += 1;
                backup = dir.with_extension(format!("legacy.{suffix}"));
            }
        }
    }
    fs::rename(&old, &backup)?;
    Ok(())
}

/// Deletes a container: renamed away (one step), then removed.
fn delete(root: &Path, name: &str) -> HRESULT {
    let _saves = saves_lock();
    let dir = container_dir(root, name);
    let committed = match current_named(&dir, name) {
        Ok(version) => version.is_some(),
        Err(e) => return io_error!("load_delete_base", e),
    };
    // A legacy-only slot may have failed to migrate at provider open.
    if let Err(e) = quarantine_legacy(root, name, &dir) {
        return io_error!("quarantine_legacy", e);
    }
    if !committed {
        return S_OK;
    }
    let gone = dir.with_extension("gone");
    let _ = std::fs::remove_dir_all(&gone);
    if let Err(e) = std::fs::rename(&dir, &gone) {
        return io_error!("delete_container", e);
    }
    let _ = std::fs::remove_dir_all(&gone);
    S_OK
}

/// The public blob records have a 32-bit size even on a 64-bit host.
/// Size and bounded read checks adapted from borxR's PR #1324.
fn blob_size(bytes: u64) -> Result<u32, HRESULT> {
    u32::try_from(bytes).map_err(|_| {
        save_warning!("blob_size", "size_out_of_range", NO_ACCESS);
        NO_ACCESS
    })
}

fn read_payload(path: &Path, expected: u64) -> Result<Vec<u8>, HRESULT> {
    use std::io::Read;

    let size = blob_size(expected)?;
    let file = std::fs::File::open(path).map_err(|e| io_error!("read_blob", e))?;
    // Discovery and the read share the save lock, but an external writer
    // can still change the file. Probe one extra byte to catch growth.
    let mut data = Vec::new();
    data.try_reserve_exact(size as usize + 1)
        .map_err(|_| NO_ACCESS)?;
    file.take(expected + 1)
        .read_to_end(&mut data)
        .map_err(|e| io_error!("read_blob", e))?;
    if data.len() != size as usize {
        save_warning!("read_blob", "size_changed", NO_ACCESS);
        return Err(NO_ACCESS);
    }
    Ok(data)
}

/// Reads the named blobs (all of them for `None`) of a container.
fn read(c: &Container, names: Option<Vec<String>>) -> Result<Vec<(String, Vec<u8>)>, HRESULT> {
    let _saves = saves_lock();
    let version = current_named(&c.dir, &c.name)
        .map_err(|e| io_error!("load_read_base", e))?
        .ok_or(BLOB_NOT_FOUND)?;
    read_version(&version, names)
}

fn read_version(
    version: &Version,
    names: Option<Vec<String>>,
) -> Result<Vec<(String, Vec<u8>)>, HRESULT> {
    let read_at = |i, name| {
        let data = read_payload(&version.blob(i), version.blob_sizes[i])?;
        Ok((name, data))
    };
    match names {
        // Like enumeration, read every manifest entry by index even if names repeat.
        None => version
            .blobs
            .iter()
            .enumerate()
            .map(|(i, name)| read_at(i, name.clone()))
            .collect(),
        Some(names) => names
            .into_iter()
            .map(|name| {
                let i = version
                    .blobs
                    .iter()
                    .position(|b| *b == name)
                    .ok_or(BLOB_NOT_FOUND)?;
                read_at(i, name)
            })
            .collect(),
    }
}

/// One blob as the public API lays it out: name, size, data.
const BLOB: usize = 24;

/// Blobs laid out as the title reads them: the blob array, then each name
/// (NUL-terminated) and its data, with pointers `base` plus offset.
fn layout(blobs: &[(String, Vec<u8>)], base: usize) -> Result<Vec<u8>, HRESULT> {
    let headers = blobs.len().checked_mul(BLOB).ok_or(NO_ACCESS)?;
    let total = blobs
        .iter()
        .try_fold(headers, |len, (name, data)| {
            len.checked_add(name.len() + 1)?.checked_add(data.len())
        })
        .ok_or(NO_ACCESS)?;
    let mut out = Vec::new();
    out.try_reserve_exact(total).map_err(|_| NO_ACCESS)?;
    out.resize(headers, 0);
    for (i, (name, data)) in blobs.iter().enumerate() {
        let size = blob_size(data.len() as u64)?;
        let name_at = base + out.len();
        out.extend_from_slice(name.as_bytes());
        out.push(0);
        let data_at = base + out.len();
        out.extend_from_slice(data);
        let entry = &mut out[i * BLOB..(i + 1) * BLOB];
        entry[..8].copy_from_slice(&name_at.to_le_bytes());
        entry[8..12].copy_from_slice(&size.to_le_bytes());
        entry[16..].copy_from_slice(&data_at.to_le_bytes());
    }
    Ok(out)
}

/// The names a title passes (`count` strings, or all blobs if null).
fn names(names: *const *const c_char, count: u32) -> Option<Vec<String>> {
    if names.is_null() {
        return None;
    }
    // SAFETY: the title passes `count` strings.
    let names = unsafe { std::slice::from_raw_parts(names, count as usize) };
    Some(names.iter().map(|&n| text(n).unwrap_or_default()).collect())
}

type This = *const Object;
type ContainerCallback = extern "system" fn(*const ContainerInfo, *mut c_void) -> bool;
type BlobCallback = extern "system" fn(*const BlobInfo, *mut c_void) -> bool;

#[repr(C)]
pub struct ContainerInfo {
    pub name: *const c_char,
    pub display_name: *const c_char,
    pub blob_count: u32,
    pub total_size: u64,
    pub last_modified: i64,
    pub needs_sync: bool,
}

#[repr(C)]
pub struct BlobInfo {
    pub name: *const c_char,
    pub size: u32,
}

/// Calls `callback` with the information of each container that passes
/// `keep` until it returns false; never under our lock (it may call us).
fn report(root: &Path, keep: impl Fn(&str) -> bool, context: *mut c_void, callback: ContainerCallback) {
    let infos: Vec<(CString, CString, u32, u64, i64)> = {
        let _saves = saves_lock();
        summaries(root)
            .into_iter()
            .filter(|v| keep(&v.name))
            .map(|v| {
                let modified = std::fs::metadata(v.dir.join(MANIFEST))
                    .and_then(|m| m.modified())
                    .ok()
                    .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
                    .map_or(0, |d| d.as_secs() as i64);
                (cstring(&v.name), cstring(&v.display), v.count, v.bytes, modified)
            })
            .collect()
    };
    for (name, display, blob_count, total_size, last_modified) in &infos {
        let info = ContainerInfo {
            name: name.as_ptr(),
            display_name: display.as_ptr(),
            blob_count: *blob_count,
            total_size: *total_size,
            last_modified: *last_modified,
            needs_sync: false,
        };
        if !callback(&info, context) {
            break;
        }
    }
}

fn cstring(s: &str) -> CString {
    CString::new(s.replace('\0', "")).unwrap_or_default()
}

static INIT: u8 = 0;
static QUOTA_CALL: u8 = 0;
static DELETE: u8 = 0;
static READ: u8 = 0;
static SUBMIT: u8 = 0;

/// The version of a shared base: a file at its top (and, once put in, at the
/// profile's top, naming the base it holds). Not a save folder's name.
const BASE_VERSION: &str = "base-version.txt";

/// The shared base of a saves profile in the package: `<profile>-base` beside
/// the runner (`online-base`), a saves folder as the title writes one
/// (`<XUID>/<config>/<container>/v<N>/…`; the user is the same for every
/// player) and its [`BASE_VERSION`].
fn base_dir(profile: &str) -> Option<PathBuf> {
    let exe = std::env::current_exe().ok()?;
    Some(base_in(exe.parent()?, profile))
}

/// The base every saves profile without one of its own starts from.
const SHARED_BASE: &str = "online-base";

/// LinkoArts: `<profile>-base` in `runner` when the package has one, else the
/// shared [`SHARED_BASE`]: a profile of another server of ours (the RP
/// server's `rp`) starts the same as the online one without a copy of the
/// base of its own.
fn base_in(runner: &Path, profile: &str) -> PathBuf {
    let own = runner.join(format!("{profile}-base"));
    if own.is_dir() { own } else { runner.join(SHARED_BASE) }
}

/// What a saves profile holds at its start: the package's shared `base` and
/// nothing else, so every player starts the same. The single-player saves are
/// never read here. A profile whose base version differs from the package's
/// (a new base, or none put in yet) is replaced by the base: the player's
/// online progress is the server's, not the profile's. Without a base the
/// profile starts empty, as a new game, and is kept. The base goes to
/// `<profile>.seed` first and takes the profile's place when whole (the old
/// one through `<profile>.old`), so a crash midway leaves a whole profile or
/// none. What it did, for the log; none when the profile was kept as it is.
fn seed_profile(base: Option<&Path>, profile: &Path) -> Option<String> {
    let base_version = |dir: &Path| {
        std::fs::read_to_string(dir.join(BASE_VERSION))
            .ok()
            .map(|v| v.trim().to_owned())
            .filter(|v| !v.is_empty())
    };
    let Some((base, version)) = base.and_then(|b| Some((b, base_version(b)?))) else {
        if profile.exists() {
            return None;
        }
        return Some("no shared base in the package: it starts empty, as a new game".to_owned());
    };
    if profile.is_dir() && base_version(profile).as_deref() == Some(version.as_str()) {
        return None;
    }
    let _saves = saves_lock();
    let seed = profile.with_extension("seed");
    let old = profile.with_extension("old");
    let _ = std::fs::remove_dir_all(&seed);
    let _ = std::fs::remove_dir_all(&old);
    let put = copy_tree(base, &seed).and_then(|files| {
        // The profile's own game settings stay through a new base.
        carry_settings(profile, &seed);
        if profile.exists() {
            std::fs::rename(profile, &old)?;
        }
        std::fs::rename(&seed, profile)?;
        let _ = std::fs::remove_dir_all(&old);
        Ok(files)
    });
    match put {
        Ok(files) => Some(format!("the shared base {version} put in ({files} files)")),
        Err(e) => {
            let _ = std::fs::remove_dir_all(&seed);
            if !profile.exists() && old.exists() {
                let _ = std::fs::rename(&old, profile);
            }
            Some(format!("the shared base {version} could not be put in ({e}); the profile is kept"))
        }
    }
}

/// LinkoArts: the single-player saves beside a profile's `saves` (`<data>/<title>/saves-<profile>`):
/// `<data>/<title>/saves`, or, where that is not there and the data folder is a mode's own
/// (launcher 0.8.20: `<data>-<profile>` beside single player's `<data>`), single player's
/// `<data>/<title>/saves`. Where the player's game settings are carried from.
fn single_player_saves(saves: &Path, profile: &str) -> PathBuf {
    let beside = saves.with_file_name(runtime::saves_folder(None));
    if beside.is_dir() {
        return beside;
    }
    let mode = (|| {
        let title = saves.parent()?;
        let data = title.parent()?;
        let single = data.file_name()?.to_str()?.strip_suffix(&format!("-{profile}"))?;
        Some(data.with_file_name(single).join(title.file_name()?).join(runtime::saves_folder(None)))
    })();
    mode.filter(|p| p.is_dir()).unwrap_or(beside)
}

#[cfg(test)]
#[test]
fn a_modes_own_data_folder_takes_settings_from_single_players() {
    let unique = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
    let root = std::env::temp_dir().join(format!("larp-modes-{}-{unique}", std::process::id()));
    let usual = runtime::saves_folder(None);
    let online = runtime::saves_folder(Some("online"));
    // Launcher 0.8.20: online plays from data-coolfox-online, single player from data-coolfox.
    let single = root.join("data-coolfox").join("7952987A").join(&usual);
    let saves = root.join("data-coolfox-online").join("7952987A").join(&online);
    std::fs::create_dir_all(&single).unwrap();
    std::fs::create_dir_all(&saves).unwrap();
    assert_eq!(single_player_saves(&saves, "online"), single);
    // Single player's saves beside it (launcher 0.8.19 and older): those.
    let beside = saves.with_file_name(&usual);
    std::fs::create_dir_all(&beside).unwrap();
    assert_eq!(single_player_saves(&saves, "online"), beside);
    // Neither: the one beside, which carries nothing.
    std::fs::remove_dir_all(&beside).unwrap();
    std::fs::remove_dir_all(&single).unwrap();
    assert_eq!(single_player_saves(&saves, "online"), beside);
    // Another profile's name is not stripped.
    std::fs::create_dir_all(&single).unwrap();
    assert_eq!(single_player_saves(&saves, "rp"), beside);
    std::fs::remove_dir_all(root).unwrap();
}

/// The title's settings container (language, audio, controls): not progress.
const SETTINGS: &str = "SettingsProfileSettings";

/// The player's game settings into a saves profile that has none: the
/// title's settings container of each user and configuration in `from` is
/// copied to `to` where `to` has none of its own; one it has is kept. `from`
/// is only read (its folders are found by the container's name, nothing in
/// them is opened for writing or pruned). The copy goes through
/// `<to>/settings.seed`, outside any provider's folder, and is renamed in
/// when whole. How many were copied.
fn carry_settings(from: &Path, to: &Path) -> usize {
    let mut copied = 0;
    let dirs = |dir: &Path| -> Vec<std::ffi::OsString> {
        std::fs::read_dir(dir)
            .into_iter()
            .flatten()
            .flatten()
            .filter(|e| e.file_type().is_ok_and(|t| t.is_dir()))
            .map(|e| e.file_name())
            .collect()
    };
    for user in dirs(from) {
        for config in dirs(&from.join(&user)) {
            let source = container_dir(&from.join(&user).join(&config), SETTINGS);
            let target = container_dir(&to.join(&user).join(&config), SETTINGS);
            if !source.is_dir() || target.exists() {
                continue;
            }
            let seed = to.join("settings.seed");
            let _ = std::fs::remove_dir_all(&seed);
            let done = copy_tree(&source, &seed).and_then(|_| {
                std::fs::create_dir_all(target.parent().unwrap_or(to))?;
                std::fs::rename(&seed, &target)
            });
            match done {
                Ok(()) => copied += 1,
                Err(e) => {
                    let _ = std::fs::remove_dir_all(&seed);
                    tracing::warn!(%e, "game saves: the game settings were not carried into the profile");
                }
            }
        }
    }
    copied
}

/// Copies the folder `from` into the new folder `to`, files and folders,
/// reading `from` only; its [`BASE_VERSION`] goes in too, naming what the
/// copy holds. The number of save files.
fn copy_tree(from: &Path, to: &Path) -> std::io::Result<usize> {
    std::fs::create_dir_all(to)?;
    let mut files = 0;
    for entry in std::fs::read_dir(from)? {
        let entry = entry?;
        let kind = entry.file_type()?;
        let target = to.join(entry.file_name());
        if kind.is_dir() {
            files += copy_tree(&entry.path(), &target)?;
        } else if kind.is_file() {
            std::fs::copy(entry.path(), &target)?;
            if entry.file_name() != BASE_VERSION {
                files += 1;
            }
        }
    }
    Ok(files)
}

extern "system" fn initialize_async(
    _: This,
    _user: *const c_void,
    config: *const c_char,
    _sync_on_demand: bool,
    block: *mut AsyncBlock,
) -> HRESULT {
    let saves = runtime::title().saves();
    let result = if saves.parent().is_none_or(|p| p.as_os_str().is_empty()) {
        save_warning!("open_provider", "missing_save_root", NO_ACCESS);
        Err(NO_ACCESS)
    } else {
        if let Some(profile) = runtime::saves_profile() {
            let seeded = seed_profile(base_dir(&profile).as_deref(), &saves);
            // The player's own language, audio and controls, once: settings
            // are not progress (the story, money and weapons are the base's).
            std::fs::create_dir_all(&saves).ok();
            let usual = single_player_saves(&saves, &profile);
            let settings = carry_settings(&usual, &saves);
            tracing::info!(
                profile,
                dir = %saves.display(),
                start = seeded.as_deref().unwrap_or("kept: it holds the package's base"),
                settings_from_single_player = settings,
                "game saves: a profile of their own, the same start for every player"
            );
        }
        Provider::open(&saves, text(config).as_deref()).map(|p| xasync::bytes(give(p)))
    };
    xasync::finished_with(block, (&raw const INIT).cast(), result)
}
extern "system" fn initialize_result(
    _: This,
    block: *mut AsyncBlock,
    out: *mut *mut Provider,
) -> HRESULT {
    xasync::result(block, (&raw const INIT).cast(), out)
}
extern "system" fn close_provider(_: This, provider: *mut Provider) {
    take(provider);
}

extern "system" fn quota_async(
    _: This,
    provider: *const Provider,
    block: *mut AsyncBlock,
) -> HRESULT {
    let result = get(provider)
        .ok_or(E_INVALIDARG)
        .map(|p| xasync::bytes(p.remaining() as i64));
    journal::note(|j, now| j.room_asked(now));
    xasync::finished_with(block, (&raw const QUOTA_CALL).cast(), result)
}
extern "system" fn quota_result(_: This, block: *mut AsyncBlock, out: *mut i64) -> HRESULT {
    xasync::result(block, (&raw const QUOTA_CALL).cast(), out)
}

extern "system" fn delete_async(
    _: This,
    provider: *const Provider,
    name: *const c_char,
    block: *mut AsyncBlock,
) -> HRESULT {
    let name = text(name);
    let hr = match (get(provider), &name) {
        (Some(p), Some(name)) if valid_container(name) => delete(&p.root, name),
        (Some(_), Some(_)) => INVALID_CONTAINER_NAME,
        _ => E_INVALIDARG,
    };
    if let Some(name) = &name {
        journal::note(|j, now| j.deleted(name, hr, now));
    }
    xasync::finished(block, (&raw const DELETE).cast(), hr)
}
extern "system" fn delete_result(_: This, block: *mut AsyncBlock) -> HRESULT {
    let none = std::ptr::null_mut();
    xasync::XAsyncGetResult(block, (&raw const DELETE).cast(), 0, none, none.cast())
}

/// Reports the container if it exists; a missing one is no error, the
/// callback just does not run.
extern "system" fn container_info(
    _: This,
    provider: *const Provider,
    name: *const c_char,
    context: *mut c_void,
    callback: Option<ContainerCallback>,
) -> HRESULT {
    let (Some(p), Some(name), Some(callback)) = (get(provider), text(name), callback) else {
        return E_INVALIDARG;
    };
    if !valid_container(&name) {
        return INVALID_CONTAINER_NAME;
    }
    report(&p.root, |n| n == name, context, callback);
    S_OK
}

extern "system" fn enumerate_containers(
    _: This,
    provider: *const Provider,
    context: *mut c_void,
    callback: Option<ContainerCallback>,
) -> HRESULT {
    let (Some(p), Some(callback)) = (get(provider), callback) else {
        return E_INVALIDARG;
    };
    report(&p.root, |_| true, context, callback);
    S_OK
}

/// The container exists once an update to it is submitted.
extern "system" fn create_container(
    _: This,
    provider: *const Provider,
    name: *const c_char,
    out: *mut *mut Container,
) -> HRESULT {
    let (Some(p), Some(name)) = (get(provider), text(name)) else {
        return E_INVALIDARG;
    };
    if !valid_container(&name) {
        return INVALID_CONTAINER_NAME;
    }
    journal::note(|j, now| j.opened(&name, now));
    put(out, give(p.container(&name)))
}
extern "system" fn close_container(_: This, container: *mut Container) {
    take(container);
}

extern "system" fn enumerate_blobs(
    _: This,
    container: *const Container,
    prefix: *const c_char,
    context: *mut c_void,
    callback: Option<BlobCallback>,
) -> HRESULT {
    let (Some(c), Some(callback)) = (get(container), callback) else {
        return E_INVALIDARG;
    };
    let prefix = text(prefix).unwrap_or_default();
    let version = {
        let _saves = saves_lock();
        match current_named(&c.dir, &c.name) {
            Ok(Some(v)) => v,
            Ok(None) => return S_OK,
            Err(e) => {
                save_warning!("enumerate_blobs", e.kind());
                return S_OK;
            }
        }
    };
    report_blobs(version, &prefix, context, callback)
}

fn report_blobs(
    version: Version,
    prefix: &str,
    context: *mut c_void,
    callback: BlobCallback,
) -> HRESULT {
    // Check the whole selection before invoking any callback. An oversized
    // match must not look like a successful, incomplete list.
    let matches = version
        .blobs
        .into_iter()
        .zip(version.blob_sizes)
        .filter(|(name, _)| name.starts_with(prefix))
        .map(|(name, size)| Ok((name, blob_size(size)?)))
        .collect::<Result<Vec<_>, HRESULT>>();
    let blobs = match matches {
        Ok(blobs) => blobs,
        Err(hr) => return hr,
    };
    for (name, size) in blobs {
        let name = cstring(&name);
        let info = BlobInfo {
            name: name.as_ptr(),
            size,
        };
        if !callback(&info, context) {
            break;
        }
    }
    S_OK
}

extern "system" fn read_blobs(
    _: This,
    container: *const Container,
    blob_names: *const *const c_char,
    count: *mut u32,
    size: usize,
    out: *mut u8,
) -> HRESULT {
    let Some(c) = get(container) else {
        return E_INVALIDARG;
    };
    // SAFETY: the title passes its count.
    let wanted = unsafe { count.as_ref() }.copied().unwrap_or(0);
    let blobs = match read(c, names(blob_names, wanted)) {
        Ok(blobs) => blobs,
        Err(hr) => return hr,
    };
    let bytes = match layout(&blobs, out as usize) {
        Ok(bytes) => bytes,
        Err(hr) => return hr,
    };
    if out.is_null() || size < bytes.len() {
        return BUFFER_TOO_SMALL;
    }
    // SAFETY: the buffer holds `size` bytes, checked above.
    unsafe { out.copy_from_nonoverlapping(bytes.as_ptr(), bytes.len()) };
    put(count, blobs.len() as u32)
}

/// Read at once; the result holds the layout with pointers relative to the
/// title's buffer, fixed up when the title takes it.
extern "system" fn read_async(
    _: This,
    container: *const Container,
    blob_names: *const *const c_char,
    count: u32,
    block: *mut AsyncBlock,
) -> HRESULT {
    let result = match get(container) {
        Some(c) => read(c, names(blob_names, count)).and_then(|blobs| layout(&blobs, 0)),
        None => Err(E_INVALIDARG),
    };
    xasync::finished_with(block, (&raw const READ).cast(), result)
}
extern "system" fn read_result(
    _: This,
    block: *mut AsyncBlock,
    size: usize,
    out: *mut u8,
    count: *mut u32,
) -> HRESULT {
    let mut used = 0;
    let hr = xasync::XAsyncGetResult(block, (&raw const READ).cast(), size, out.cast(), &mut used);
    // The documented error for a small buffer; the result stays for a
    // retry with a larger one.
    if hr == xasync::E_NOT_SUFFICIENT_BUFFER {
        return BUFFER_TOO_SMALL;
    }
    if hr < 0 {
        return hr;
    }
    // The first name follows the blob array, so its offset gives the count.
    let blobs = if used == 0 {
        0
    } else {
        // SAFETY: the result holds at least one blob entry.
        unsafe { out.cast::<usize>().read_unaligned() / BLOB }
    };
    for i in 0..blobs {
        for field in [0, 16] {
            // SAFETY: within the blob array just written.
            unsafe {
                let p = out.add(i * BLOB + field).cast::<usize>();
                p.write_unaligned(p.read_unaligned() + out as usize);
            }
        }
    }
    put(count, blobs as u32)
}

extern "system" fn create_update(
    _: This,
    container: *const Container,
    display: *const c_char,
    out: *mut *mut Arc<Update>,
) -> HRESULT {
    let Some(c) = get(container) else {
        return E_INVALIDARG;
    };
    put(
        out,
        give(Arc::new(Update {
            name: c.name.clone(),
            dir: c.dir.clone(),
            display: text(display),
            changes: Vec::new(),
        })),
    )
}
extern "system" fn close_update(_: This, update: *mut Arc<Update>) {
    take(update);
}

extern "system" fn write_blob(
    _: This,
    update: *mut Arc<Update>,
    name: *const c_char,
    data: *const u8,
    size: usize,
) -> HRESULT {
    // SAFETY: a handle we gave out; the title does not use it concurrently.
    let (Some(update), Some(name)) = (unsafe { update.as_mut() }, text(name)) else {
        return E_INVALIDARG;
    };
    if name.is_empty() || (data.is_null() && size > 0) {
        return E_INVALIDARG;
    }
    if size > MAX_UPDATE {
        save_warning!("write_blob", "update_too_big", UPDATE_TOO_BIG);
        return UPDATE_TOO_BIG;
    }
    let data = if size == 0 {
        Vec::new()
    } else {
        // SAFETY: the title passes `size` bytes.
        unsafe { std::slice::from_raw_parts(data, size) }.to_vec()
    };
    Arc::make_mut(update).changes.push((name, Some(data)));
    S_OK
}

extern "system" fn delete_blob(_: This, update: *mut Arc<Update>, name: *const c_char) -> HRESULT {
    // SAFETY: as in `write_blob`.
    match (unsafe { update.as_mut() }, text(name)) {
        (Some(update), Some(name)) if !name.is_empty() => {
            Arc::make_mut(update).changes.push((name, None));
            S_OK
        }
        _ => E_INVALIDARG,
    }
}

extern "system" fn submit_async(
    _: This,
    update: *const Arc<Update>,
    block: *mut AsyncBlock,
) -> HRESULT {
    let identity = (&raw const SUBMIT).cast();
    let Some(snapshot) = get(update).cloned() else {
        return xasync::finished(block, identity, E_INVALIDARG);
    };
    // Cancellation ends the wait, not the accepted commit. A callback
    // entering the FIFO must already be behind this snapshot.
    SAVES.schedule(
        || xasync::pending_status(block, identity),
        move |turn| {
            let started = std::time::Instant::now();
            let hr = snapshot.apply(turn);
            let bytes = snapshot.changes.iter().filter_map(|(_, d)| d.as_ref()).map(Vec::len).sum();
            journal::note(|j, now| {
                j.written(&snapshot.name, bytes, hr, now.saturating_duration_since(started), now)
            });
            hr
        },
    )
}
extern "system" fn submit_result(_: This, block: *mut AsyncBlock) -> HRESULT {
    let none = std::ptr::null_mut();
    xasync::XAsyncGetResult(block, (&raw const SUBMIT).cast(), 0, none, none.cast())
}

static VTABLE: Methods<30> = Methods([
    missing::<0> as *const (),
    add_ref as *const (),
    add_ref as *const (),
    missing::<3> as *const (),         // 0x18 initialize (blocking)
    initialize_async as *const (),     // 0x20
    initialize_result as *const (),    // 0x28
    close_provider as *const (),       // 0x30
    missing::<7> as *const (),         // 0x38 remaining quota (blocking)
    quota_async as *const (),          // 0x40
    quota_result as *const (),         // 0x48
    missing::<10> as *const (),        // 0x50 delete (blocking)
    delete_async as *const (),         // 0x58
    delete_result as *const (),        // 0x60
    container_info as *const (),       // 0x68
    enumerate_containers as *const (), // 0x70
    missing::<15> as *const (),        // 0x78 by name prefix
    create_container as *const (),     // 0x80
    close_container as *const (),      // 0x88
    missing::<18> as *const (),        // 0x90 all blob info
    enumerate_blobs as *const (),      // 0x98 by name prefix
    read_blobs as *const (),           // 0xa0
    read_async as *const (),           // 0xa8
    read_result as *const (),          // 0xb0
    create_update as *const (),        // 0xb8
    close_update as *const (),         // 0xc0
    write_blob as *const (),           // 0xc8
    delete_blob as *const (),          // 0xd0
    missing::<27> as *const (),        // 0xd8 submit (blocking)
    submit_async as *const (),         // 0xe0
    submit_result as *const (),        // 0xe8
]);

/// A newer version whose manifest lost its tail (#5210) does not displace
/// the last complete save. Cut at a string boundary, the manifest still
/// parses, with fewer blob names (or none) whose files the version holds,
/// and before the count it was read as the whole save, pruning the older one.
#[cfg(test)]
#[test]
fn a_newer_version_with_a_torn_manifest_does_not_displace_the_last_complete_save() {
    let unique = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let base = std::env::temp_dir().join(format!("larp-torn-{}-{unique}", std::process::id()));
    let full = manifest("slot", "Slot", &["a", "b", "c"]);
    let mut displaced = Vec::new();
    for cut in 0..full.len() {
        let root = base.join(cut.to_string());
        let dir = container_dir(&root, "slot");
        let old = [
            ("a", Source::Data(b"old a")),
            ("b", Source::Data(b"old b")),
            ("c", Source::Data(b"old c")),
        ];
        commit(&dir, 1, "slot", "Slot", &old).unwrap();
        let new = [
            ("a", Source::Data(b"new a")),
            ("b", Source::Data(b"new b")),
            ("c", Source::Data(b"new c")),
        ];
        commit(&dir, 2, "slot", "Slot", &new).unwrap();
        std::fs::write(dir.join("v2").join(MANIFEST), &full[..cut]).unwrap();
        let c = Container {
            dir: dir.clone(),
            name: "slot".into(),
        };
        let read = read(&c, None);
        if !dir.join("v1").is_dir()
            || read
                .as_ref()
                .map_or(true, |b| b.len() != 3 || b[0].1 != b"old a")
        {
            displaced.push(cut);
        }
    }
    let _ = std::fs::remove_dir_all(&base);
    assert_eq!(
        displaced,
        [0_usize; 0],
        "cuts of {} bytes that displaced v1",
        full.len()
    );
}

/// The count sits beside the manifest, which keeps its bytes, so a build
/// without the count still reads the saves this one writes. A version from
/// before the count (no `blobs` file) and an empty save still load; a count
/// that does not match, or was itself cut short, is skipped.
#[cfg(test)]
#[test]
fn the_blob_count_keeps_old_and_empty_saves_readable() {
    assert_eq!(
        manifest("s", "", &["ab"]),
        b"\x01\0\0\0s\0\0\0\0\x02\0\0\0ab"
    );
    let unique = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .unwrap()
        .as_nanos();
    let root = std::env::temp_dir().join(format!("larp-count-{}-{unique}", std::process::id()));
    let names = |dir: &Path, name: &str| {
        let c = Container {
            dir: dir.to_owned(),
            name: name.into(),
        };
        read(&c, None)
            .unwrap()
            .into_iter()
            .map(|(n, d)| (n, String::from_utf8(d).unwrap()))
            .collect::<Vec<_>>()
    };

    // Written before the count.
    let dir = container_dir(&root, "old");
    commit(&dir, 1, "old", "", &[("a", Source::Data(b"kept"))]).unwrap();
    assert_eq!(
        std::fs::read(dir.join("v1").join(BLOB_COUNT)).unwrap(),
        1_u32.to_le_bytes()
    );
    std::fs::remove_file(dir.join("v1").join(BLOB_COUNT)).unwrap();
    assert_eq!(names(&dir, "old"), [("a".to_owned(), "kept".to_owned())]);

    // An empty save is a whole one.
    let dir = container_dir(&root, "empty");
    commit(&dir, 1, "empty", "", &[("a", Source::Data(b"first"))]).unwrap();
    commit(&dir, 2, "empty", "", &[]).unwrap();
    assert!(names(&dir, "empty").is_empty());
    assert!(!dir.join("v1").exists());

    // A count that does not match the manifest, or is cut short.
    for count in [&2_u32.to_le_bytes()[..], &[1, 0][..], &[][..]] {
        let dir = container_dir(&root.join(count.len().to_string()), "bad");
        commit(&dir, 1, "bad", "", &[("a", Source::Data(b"good"))]).unwrap();
        commit(&dir, 2, "bad", "", &[("a", Source::Data(b"newer"))]).unwrap();
        std::fs::write(dir.join("v2").join(BLOB_COUNT), count).unwrap();
        assert_eq!(
            names(&dir, "bad"),
            [("a".to_owned(), "good".to_owned())],
            "count {count:?}"
        );
        assert!(dir.join("v1").is_dir());
    }
    std::fs::remove_dir_all(root).unwrap();
}
