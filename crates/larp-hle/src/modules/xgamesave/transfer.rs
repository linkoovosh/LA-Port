//! `vodka saves`: list the saves, back them up, and move them between PC
//! ports of the title, which all keep them in the layout this runtime writes
//! (`<data>/7952987A/saves/<user>/<configuration>/<container>/v<N>/`). A
//! saves profile of the runtime (`runtime::saves_profile`, online play) is the
//! same tree in `saves-<profile>` beside `saves`.
//!
//! Reading here follows the runtime's own rules (`layout::complete_manifest`,
//! the highest complete version is the container) without its cleanup:
//! nothing in this module removes or changes an existing file. A new version
//! is written by the runtime's own `commit` under a number nothing uses yet,
//! so it is staged, flushed and renamed exactly as an update of the title is.
//!
//! A story save's data blob starts with an open header ([`Header`]); the rest
//! is the title's own encrypted data, copied as it is and never read.

use std::collections::BTreeSet;
use std::fmt;
use std::fs;
use std::io::{self, Read as _, Write as _};
use std::path::{Path, PathBuf};

use super::layout::{self, BLOB_COUNT, MANIFEST, QUOTA, container_dir, linked, version_number};
use super::{Source, commit, valid_container, versioned_folder};
use crate::modules::xuser;
use crate::runtime;

/// The title, as the folder of its data is named (`{:08X}`).
pub const TITLE_ID: u32 = 0x7952_987A;
/// Story saves are the containers `SARC0000`…`SARC0015`; the rest is the profile.
pub const STORY_PREFIX: &str = "SARC";
/// The blob of a story save that starts with the open header.
pub const DATA_BLOB: &str = "Save Game Data";
/// The open header's size in a PC save.
pub const HEADER_SIZE: usize = 0x170;
/// Programs that hold the saves while they run.
pub const GAME_PROCESSES: [&str; 3] = ["vodka.exe", "LinkoArts-VI.exe", "larp.exe"];
/// Backups go here, beside the saves folder.
pub const BACKUPS: &str = "save-backups";

#[derive(Debug)]
pub enum Error {
    /// The tool declines; the message says why. Nothing existing was changed.
    Refused(String),
    Io { what: String, source: io::Error },
    /// What is on disk is not what was read or written a moment before.
    Mismatch(String),
}

impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        match self {
            Error::Refused(why) | Error::Mismatch(why) => f.write_str(why),
            Error::Io { what, source } => write!(f, "{what}: {source}"),
        }
    }
}

impl std::error::Error for Error {
    fn source(&self) -> Option<&(dyn std::error::Error + 'static)> {
        match self {
            Error::Io { source, .. } => Some(source),
            _ => None,
        }
    }
}

fn io_at<'a>(doing: &'a str, path: &'a Path) -> impl FnOnce(io::Error) -> Error + 'a {
    move |source| Error::Io { what: format!("{doing} {}", path.display()), source }
}

fn refused<T>(why: String) -> Result<T, Error> {
    Err(Error::Refused(why))
}

/// The guard every writer of game-derived data goes through: never into a
/// source tree.
fn guard(path: &Path) -> Result<(), Error> {
    larp_core::policy::ensure_outside_repo(path).map_err(|e| Error::Refused(e.to_string()))
}

/// The open header of a story save. All integers are little-endian.
#[derive(Debug, Clone, PartialEq)]
pub struct Header {
    /// 2 on Xbox and PC, 1 on PS5.
    pub version: u32,
    pub flags: u32,
    pub header_size: u32,
    /// Seconds since the Unix epoch.
    pub time: u64,
    pub title: String,
    pub slot: String,
    pub percent: f32,
}

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum HeaderError {
    /// Shorter than a header.
    TooShort,
    /// Does not start with `ASAV`.
    BadMagic,
}

impl Header {
    pub fn parse(blob: &[u8]) -> Result<Header, HeaderError> {
        match blob.get(..4) {
            None => return Err(HeaderError::TooShort),
            Some(magic) if magic != b"ASAV" => return Err(HeaderError::BadMagic),
            Some(_) => {}
        }
        let head = blob.get(..HEADER_SIZE).ok_or(HeaderError::TooShort)?;
        let word = |at: usize| u32::from_le_bytes([head[at], head[at + 1], head[at + 2], head[at + 3]]);
        let title: Vec<u16> = head[0x28..0x128]
            .chunks_exact(2)
            .map(|c| u16::from_le_bytes([c[0], c[1]]))
            .take_while(|&unit| unit != 0)
            .collect();
        let slot = head[0x128..0x158]
            .iter()
            .take_while(|&&b| b != 0)
            .map(|&b| if b.is_ascii_graphic() || b == b' ' { b as char } else { '?' })
            .collect();
        Ok(Header {
            version: word(0x04),
            flags: word(0x10),
            header_size: word(0x14),
            time: u64::from(word(0x20)) | (u64::from(word(0x24)) << 32),
            title: String::from_utf16_lossy(&title),
            slot,
            percent: f32::from_bits(word(0x158)),
        })
    }

    /// A save as the PC and Xbox builds write it; a console save of another
    /// format has to be converted before any PC port reads it.
    pub fn is_pc(&self) -> bool {
        self.version == 2 && self.header_size == HEADER_SIZE as u32
    }
}

/// A blob of a version: the file `i` of its folder, `i` its place in `blobs`.
#[derive(Debug, Clone, PartialEq, Eq)]
pub struct Blob {
    pub name: String,
    pub size: u64,
}

/// A complete committed version of a container.
#[derive(Debug, Clone)]
pub struct Version {
    pub number: u64,
    pub dir: PathBuf,
    /// The exact name, from the manifest.
    pub name: String,
    pub display: String,
    pub blobs: Vec<Blob>,
}

impl Version {
    pub fn bytes(&self) -> u64 {
        self.blobs.iter().map(|b| b.size).sum()
    }

    /// The open header of the data blob (the first blob if none has that
    /// name), read from its first bytes only.
    pub fn header(&self) -> io::Result<Result<Header, HeaderError>> {
        let named = self.blobs.iter().position(|b| b.name == DATA_BLOB);
        let Some(i) = named.or((!self.blobs.is_empty()).then_some(0)) else {
            return Ok(Err(HeaderError::TooShort));
        };
        let mut head = Vec::with_capacity(HEADER_SIZE);
        fs::File::open(self.dir.join(i.to_string()))?
            .take(HEADER_SIZE as u64)
            .read_to_end(&mut head)?;
        Ok(Header::parse(&head))
    }
}

#[derive(Debug, Clone)]
pub enum State {
    /// The version the runtime loads.
    Live(Version),
    /// Versions exist, none of them complete: the runtime loads nothing.
    Incomplete,
    /// A record the runtime refuses (a link, a folder where a file belongs).
    Unreadable(String),
}

/// A container's folder under `<saves>/<user>/<config>/`.
#[derive(Debug, Clone)]
pub struct Entry {
    pub user: String,
    pub config: String,
    /// From the live version's manifest, else from the folder's name.
    pub name: String,
    pub dir: PathBuf,
    /// The highest version number in the folder, complete or not.
    pub highest: u64,
    pub state: State,
    /// Committed versions above the live one that the runtime passes over.
    pub incomplete: Vec<u64>,
}

impl Entry {
    pub fn story(&self) -> bool {
        self.name.starts_with(STORY_PREFIX)
    }

    pub fn live(&self) -> Option<&Version> {
        match &self.state {
            State::Live(version) => Some(version),
            _ => None,
        }
    }
}

#[derive(Debug, Clone, Default)]
pub struct Scan {
    /// By user, configuration and name.
    pub entries: Vec<Entry>,
    /// Folders in the old one-file-per-blob layout, which the runtime
    /// converts when the title opens its saves. Not read here.
    pub legacy: Vec<PathBuf>,
}

impl Scan {
    pub fn is_empty(&self) -> bool {
        self.entries.is_empty() && self.legacy.is_empty()
    }
}

/// `<data>/7952987A/saves`: where the runtime keeps the saves in its data
/// directory (`runtime::Title::saves`); with a saves profile,
/// `saves-<profile>` there, by the runtime's own naming
/// ([`runtime::saves_folder`]).
pub fn saves_in(data: &Path, profile: Option<&str>) -> PathBuf {
    data.join(format!("{TITLE_ID:08X}")).join(runtime::saves_folder(profile))
}

/// The existing saves folder `dir` names: a data folder (it holds
/// `7952987A/saves`), the title's folder in one (it holds `saves`), or a
/// saves folder itself (it holds `<user>/<configuration>`), whatever its
/// name. In the first two, `profile` picks `saves-<profile>` instead.
pub fn locate(dir: &Path, profile: Option<&str>) -> Option<PathBuf> {
    let folder = runtime::saves_folder(profile);
    let title = |p: &Path| {
        p.file_name().is_some_and(|n| n.eq_ignore_ascii_case(format!("{TITLE_ID:08X}")))
    };
    let users = |p: &Path| {
        folders(p).is_ok_and(|inside| {
            let user = |name: &str| name.len() == 16 && name.bytes().all(|b| b.is_ascii_hexdigit());
            inside.iter().any(|(name, _)| user(name))
        })
    };
    let nested = saves_in(dir, profile);
    let inner = dir.join(&folder);
    if nested.is_dir() {
        Some(nested)
    } else if inner.is_dir() && (title(dir) || users(&inner)) {
        Some(inner)
    } else if dir.is_dir()
        && (users(dir) || (dir.ends_with(&folder) && dir.parent().is_some_and(title)))
    {
        Some(dir.to_owned())
    } else {
        None
    }
}

/// Where saves written for `dir` go: its saves folder ([`locate`]), or the
/// one of a data folder there that does not have one yet.
pub fn destination(dir: &Path, profile: Option<&str>) -> PathBuf {
    locate(dir, profile).unwrap_or_else(|| saves_in(dir, profile))
}

/// The profile a saves folder is named after: `saves-<profile>`, as the
/// runtime names one. None for the usual saves and for any other folder.
pub fn profile_of(saves: &Path) -> Option<&str> {
    let name = saves.file_name()?.to_str()?;
    let profile = name.strip_prefix(runtime::USUAL_SAVES)?.strip_prefix('-')?;
    (runtime::saves_folder(Some(profile)) == name).then_some(profile)
}

/// The real folders in `dir` (no links), by name; none if `dir` is missing.
fn folders(dir: &Path) -> io::Result<Vec<(String, PathBuf)>> {
    let entries = match fs::read_dir(dir) {
        Ok(entries) => entries,
        Err(e) if e.kind() == io::ErrorKind::NotFound => return Ok(Vec::new()),
        Err(e) => return Err(e),
    };
    let mut out = Vec::new();
    for entry in entries {
        let entry = entry?;
        let path = entry.path();
        if fs::symlink_metadata(&path).is_ok_and(|m| m.is_dir() && !linked(&m)) {
            out.push((entry.file_name().to_string_lossy().into_owned(), path));
        }
    }
    out.sort();
    Ok(out)
}

struct Inspected {
    /// The highest number any entry uses, a staged leftover included.
    occupied: u64,
    highest: u64,
    /// None: no version at all, which is no container to the runtime.
    state: Option<State>,
    incomplete: Vec<u64>,
}

/// What the runtime's `current` finds in a container's folder, without its
/// cleanup: the highest committed version that is complete is live, a
/// broken newer one keeps its number, not its priority.
fn inspect(dir: &Path) -> io::Result<Inspected> {
    let mut seen = Inspected { occupied: 0, highest: 0, state: None, incomplete: Vec::new() };
    let mut committed = Vec::new();
    for entry in fs::read_dir(dir)? {
        let entry = entry?;
        let file = entry.file_name();
        let file = file.to_string_lossy();
        if let Some(n) = version_number(&file) {
            seen.highest = seen.highest.max(n);
            if entry.file_type()?.is_dir() {
                committed.push(n);
            }
        } else if let Some(n) = file.strip_suffix(".new").and_then(version_number) {
            seen.occupied = seen.occupied.max(n);
        }
    }
    seen.occupied = seen.occupied.max(seen.highest);
    committed.sort_unstable_by(|a, b| b.cmp(a));
    for number in committed {
        let path = dir.join(format!("v{number}"));
        match layout::complete_manifest(&path) {
            Ok(Some(layout::Manifest { name, display, blobs, blob_sizes })) => {
                let blobs = blobs.into_iter().zip(blob_sizes);
                let blobs = blobs.map(|(name, size)| Blob { name, size }).collect();
                seen.state = Some(State::Live(Version { number, dir: path, name, display, blobs }));
                return Ok(seen);
            }
            Ok(None) => seen.incomplete.push(number),
            // The runtime gives up on the container here, too.
            Err(e) => {
                seen.state = Some(State::Unreadable(e.to_string()));
                return Ok(seen);
            }
        }
    }
    if seen.highest != 0 {
        seen.state = Some(State::Incomplete);
    }
    Ok(seen)
}

/// The container a folder is named after, if its name still says so.
fn name_of(folder: &str) -> String {
    let readable = folder.rsplit_once('~').map_or(folder, |(name, _)| name);
    match layout::decode(readable) {
        Some(name)
            if container_dir(Path::new(""), &name)
                .file_name()
                .is_some_and(|f| f.eq_ignore_ascii_case(folder)) =>
        {
            name
        }
        _ => folder.to_owned(),
    }
}

/// Every container under a saves folder, as the runtime would find it. A
/// missing folder has none. Reads only.
pub fn scan(saves: &Path) -> Result<Scan, Error> {
    let mut out = Scan::default();
    for (user, user_dir) in folders(saves).map_err(io_at("reading", saves))? {
        for (config, root) in folders(&user_dir).map_err(io_at("reading", &user_dir))? {
            for (file, dir) in folders(&root).map_err(io_at("reading", &root))? {
                if versioned_folder(&file) {
                    let seen = inspect(&dir).map_err(io_at("reading", &dir))?;
                    let Some(state) = seen.state else { continue };
                    let name = match &state {
                        State::Live(version) => version.name.clone(),
                        _ => name_of(&file),
                    };
                    out.entries.push(Entry {
                        user: user.clone(),
                        config: config.clone(),
                        name,
                        dir,
                        highest: seen.highest,
                        state,
                        incomplete: seen.incomplete,
                    });
                } else if layout::legacy_name(&file).is_some()
                    && layout::legacy_contents(&dir).is_ok_and(|old| !old.blobs.is_empty())
                {
                    out.legacy.push(dir);
                }
            }
        }
    }
    out.entries.sort_by(|a, b| (&a.user, &a.config, &a.name).cmp(&(&b.user, &b.config, &b.name)));
    Ok(out)
}

/// 64-bit FNV-1a, the content check of a copy.
fn fnv(data: &[u8]) -> u64 {
    data.iter().fold(0xcbf2_9ce4_8422_2325, |h, b| (h ^ u64::from(*b)).wrapping_mul(0x100_0000_01b3))
}

/// Whether anything, a dangling link included, has this path.
fn taken(path: &Path) -> bool {
    !matches!(fs::symlink_metadata(path), Err(e) if e.kind() == io::ErrorKind::NotFound)
}

/// `path` with its existing part resolved, to compare two paths.
fn resolved(path: &Path) -> PathBuf {
    let path = std::path::absolute(path).unwrap_or_else(|_| path.to_owned());
    let mut rest = Vec::new();
    let mut existing = path.as_path();
    loop {
        if let Ok(mut out) = fs::canonicalize(existing) {
            out.extend(rest.into_iter().rev());
            return out;
        }
        match (existing.parent(), existing.file_name()) {
            (Some(parent), Some(last)) => {
                rest.push(last);
                existing = parent;
            }
            _ => return path.clone(),
        }
    }
}

/// A blob whose size is no longer the one its version was checked with.
fn changed(path: &Path) -> Error {
    Error::Mismatch(format!("{} changed while it was read; is the game running?", path.display()))
}

/// Copies one plain file to a path nothing has yet, flushed, and reads the
/// copy back: the same size and the same content hash, or it is no copy.
fn copy_verified(from: &Path, to: &Path, expected: Option<u64>) -> Result<u64, Error> {
    let meta = fs::symlink_metadata(from).map_err(io_at("reading", from))?;
    if !meta.is_file() || linked(&meta) {
        return refused(format!("{} is not a plain file", from.display()));
    }
    let data = fs::read(from).map_err(io_at("reading", from))?;
    if expected.is_some_and(|size| size != data.len() as u64) {
        return Err(changed(from));
    }
    let mut file = fs::File::create_new(to).map_err(io_at("creating", to))?;
    file.write_all(&data).and_then(|()| file.sync_all()).map_err(io_at("writing", to))?;
    drop(file);
    let copy = fs::read(to).map_err(io_at("reading back", to))?;
    if copy.len() != data.len() || fnv(&copy) != fnv(&data) {
        return Err(Error::Mismatch(format!("{} does not match {}", to.display(), from.display())));
    }
    Ok(data.len() as u64)
}

/// Copies the plain files of one folder (no subfolders, no links).
fn copy_plain(from: &Path, to: &Path) -> Result<(usize, u64), Error> {
    fs::create_dir_all(to).map_err(io_at("creating", to))?;
    let mut names = Vec::new();
    for entry in fs::read_dir(from).map_err(io_at("reading", from))? {
        let entry = entry.map_err(io_at("reading", from))?;
        if fs::symlink_metadata(entry.path()).is_ok_and(|m| m.is_file() && !linked(&m)) {
            names.push(entry.file_name());
        }
    }
    names.sort();
    let mut done = (0, 0);
    for name in names {
        done.1 += copy_verified(&from.join(&name), &to.join(&name), None)?;
        done.0 += 1;
    }
    Ok(done)
}

/// One container (or old-layout folder) of a backup.
#[derive(Debug, Clone)]
pub struct Copied {
    pub name: String,
    /// The live version; none for what was copied as it is.
    pub version: Option<u64>,
    pub files: usize,
    pub bytes: u64,
    pub note: Option<&'static str>,
}

#[derive(Debug, Clone)]
pub struct Backup {
    /// A data folder of its own: `<folder>/7952987A/saves/…`, or
    /// `saves-<profile>` there for a profile's saves.
    pub folder: PathBuf,
    pub copied: Vec<Copied>,
    /// What could not be read, and why.
    pub left: Vec<String>,
}

impl Backup {
    pub fn files(&self) -> usize {
        self.copied.iter().map(|c| c.files).sum()
    }

    pub fn bytes(&self) -> u64 {
        self.copied.iter().map(|c| c.bytes).sum()
    }
}

fn partial(folder: &Path) -> PathBuf {
    let mut name = folder.file_name().unwrap_or_default().to_owned();
    name.push(".partial");
    folder.with_file_name(name)
}

/// Copies the saves into a new folder named after the local time,
/// `<to>/<YYYY-MM-DD_HH-MM-SS>` (`to`: `save-backups` beside the saves folder
/// unless given), and checks each copied file by size and content hash.
/// Every container's live version is copied with its records; a container
/// without a complete version and a folder in the old layout are copied as
/// they are, and so are the files at the top of a profile's saves (the
/// version of its base). An existing folder is never written to: a second
/// backup in the same second gets `_2`.
pub fn backup(saves: &Path, to: Option<&Path>) -> Result<Backup, Error> {
    let parent = match (to, saves.parent()) {
        (Some(dir), _) => dir.to_owned(),
        (None, Some(beside)) if !beside.as_os_str().is_empty() => beside.join(BACKUPS),
        _ => return refused(format!("{} has no folder to keep backups beside it", saves.display())),
    };
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH);
    let stamp = stamp(now.map_or(0, |d| d.as_secs()));
    let mut folder = parent.join(&stamp);
    let mut n = 1_u32;
    while taken(&folder) || taken(&partial(&folder)) {
        n += 1;
        folder = parent.join(format!("{stamp}_{n}"));
    }
    backup_into(saves, &folder)
}

/// Staged as `<folder>.partial` and renamed when every file is verified, so
/// a folder with a backup's name is a whole backup.
fn backup_into(saves: &Path, folder: &Path) -> Result<Backup, Error> {
    guard(folder)?;
    let staged = partial(folder);
    if taken(folder) || taken(&staged) {
        return refused(format!("{} already exists; a backup is never overwritten", folder.display()));
    }
    if resolved(folder).starts_with(resolved(saves)) {
        return refused(format!("{} is inside the saves folder", folder.display()));
    }
    let found = scan(saves)?;
    if found.is_empty() {
        return refused(format!("no saves in {}", saves.display()));
    }
    if let Some(parent) = folder.parent() {
        fs::create_dir_all(parent).map_err(io_at("creating", parent))?;
    }
    fs::create_dir(&staged).map_err(io_at("creating", &staged))?;
    let root = saves_in(&staged, profile_of(saves));
    let mut done = Backup { folder: folder.to_owned(), copied: Vec::new(), left: Vec::new() };
    for entry in &found.entries {
        let base = root.join(&entry.user).join(&entry.config);
        let base = base.join(entry.dir.file_name().unwrap_or_default());
        let name = entry.name.clone();
        let mut copied = Copied { name, version: None, files: 0, bytes: 0, note: None };
        match &entry.state {
            State::Live(version) => {
                let to = base.join(format!("v{}", version.number));
                fs::create_dir_all(&to).map_err(io_at("creating", &to))?;
                for (i, blob) in version.blobs.iter().enumerate() {
                    let file = i.to_string();
                    let from = version.dir.join(&file);
                    copied.bytes += copy_verified(&from, &to.join(&file), Some(blob.size))?;
                    copied.files += 1;
                }
                // A version from before the blob count has no `blobs` record.
                for record in [MANIFEST, BLOB_COUNT] {
                    let from = version.dir.join(record);
                    if taken(&from) {
                        copied.bytes += copy_verified(&from, &to.join(record), None)?;
                        copied.files += 1;
                    }
                }
                copied.version = Some(version.number);
            }
            State::Incomplete => {
                for (file, dir) in folders(&entry.dir).map_err(io_at("reading", &entry.dir))? {
                    if version_number(&file).is_some() {
                        let (files, bytes) = copy_plain(&dir, &base.join(&file))?;
                        copied.files += files;
                        copied.bytes += bytes;
                    }
                }
                copied.note = Some("no complete version, copied as it is");
            }
            State::Unreadable(why) => {
                done.left.push(format!("{}: {why}", entry.name));
                continue;
            }
        }
        done.copied.push(copied);
    }
    for old in &found.legacy {
        let Ok(relative) = old.strip_prefix(saves) else { continue };
        let (files, bytes) = copy_plain(old, &root.join(relative))?;
        let name = old.file_name().unwrap_or_default().to_string_lossy().into_owned();
        let note = Some("old layout, copied as it is");
        done.copied.push(Copied { name, version: None, files, bytes, note });
    }
    // What the runtime keeps beside the users' folders: a profile's base version.
    let (files, bytes) = copy_plain(saves, &root)?;
    if files != 0 {
        let name = "(files beside the saves)".to_owned();
        let note = Some("copied as they are");
        done.copied.push(Copied { name, version: None, files, bytes, note });
    }
    fs::rename(&staged, folder).map_err(io_at("finishing", folder))?;
    Ok(done)
}

/// Which containers to move.
#[derive(Debug, Clone, Default)]
pub struct Selection {
    /// By exact name.
    pub slots: Vec<String>,
    /// Every story save; also what is moved when no slot is named.
    pub all_story: bool,
    /// Every other container, too. Without it a profile container is refused.
    pub with_profile: bool,
}

pub struct Request<'a> {
    /// The saves folder read ([`locate`]).
    pub from: &'a Path,
    /// The saves folder written ([`destination`]); it may not exist yet.
    pub to: &'a Path,
    pub selection: &'a Selection,
    /// Plan only: nothing is created or written, no backup either.
    pub dry_run: bool,
    /// Go on although `running` names a program.
    pub force: bool,
    /// The programs holding the saves that run now ([`game_processes`]).
    pub running: &'a [String],
}

/// One container to write, or written.
#[derive(Debug, Clone)]
pub struct Step {
    pub name: String,
    pub config: String,
    /// The version read.
    pub source: u64,
    /// The version written: one above every number the destination uses.
    pub version: u64,
    /// The destination's live version before, which stays as it is.
    pub replaces: Option<u64>,
    pub blobs: usize,
    pub bytes: u64,
    /// The container's folder in the destination.
    pub dir: PathBuf,
}

#[derive(Debug, Default)]
pub struct Outcome {
    pub steps: Vec<Step>,
    /// Containers of the selection left out, and why.
    pub skipped: Vec<String>,
    /// The destination as it was; none if it held nothing.
    pub backup: Option<Backup>,
    /// False for a dry run.
    pub written: bool,
}

/// A container with its blobs read, by name as the runtime orders them.
struct Load<'a> {
    entry: &'a Entry,
    version: &'a Version,
    blobs: Vec<(String, Vec<u8>)>,
}

fn usable(entry: &Entry) -> Result<&Version, String> {
    let name = &entry.name;
    match &entry.state {
        State::Live(_) if !valid_container(name) => {
            Err(format!("{name}: not a container name the title can open"))
        }
        State::Live(version) => Ok(version),
        State::Incomplete => Err(format!("{name}: no complete version")),
        State::Unreadable(why) => Err(format!("{name}: {why}")),
    }
}

fn select<'a>(
    found: &'a Scan,
    selection: &Selection,
    from: &Path,
) -> Result<(Vec<(&'a Entry, &'a Version)>, Vec<String>), Error> {
    let mut chosen: Vec<(&Entry, &Version)> = Vec::new();
    let mut skipped = Vec::new();
    for slot in &selection.slots {
        let named: Vec<&Entry> = found.entries.iter().filter(|e| e.name == *slot).collect();
        if named.is_empty() {
            return refused(format!("{slot}: no such container in {}", from.display()));
        }
        for entry in named {
            if !entry.story() && !selection.with_profile {
                return refused(format!("{slot} is a profile container; pass --with-profile to move it"));
            }
            let version = usable(entry).map_err(Error::Refused)?;
            if !chosen.iter().any(|(e, _)| std::ptr::eq(*e, entry)) {
                chosen.push((entry, version));
            }
        }
    }
    let story = selection.all_story || selection.slots.is_empty();
    for entry in &found.entries {
        let wanted = if entry.story() { story } else { selection.with_profile };
        if !wanted || chosen.iter().any(|(e, _)| std::ptr::eq(*e, entry)) {
            continue;
        }
        match usable(entry) {
            Ok(version) => chosen.push((entry, version)),
            Err(why) => skipped.push(why),
        }
    }
    if chosen.is_empty() {
        let mut why = format!("nothing to move from {}", from.display());
        for line in &skipped {
            why.push_str(&format!("\n  skipped {line}"));
        }
        return refused(why);
    }
    Ok((chosen, skipped))
}

/// Why a story save cannot go to a PC port as it is.
fn console_save(name: &str, blobs: &[(String, Vec<u8>)]) -> Option<String> {
    let data = blobs.iter().find(|(n, _)| n == DATA_BLOB).or(blobs.first());
    match data.map(|(_, data)| Header::parse(data)) {
        Some(Ok(header)) if header.is_pc() => None,
        Some(Ok(header)) => Some(format!(
            "{name}: ASAV version {}, header size {:#x}: a console save (a PC save is version 2, \
             header size {HEADER_SIZE:#x}). It needs conversion first; this tool does not convert",
            header.version, header.header_size
        )),
        _ => Some(format!(
            "{name}: no ASAV header in \"{DATA_BLOB}\": not a story save a PC port reads"
        )),
    }
}

/// Writes the selected containers of `from` into `to`, each as a new version
/// one above every number its folder there uses: nothing existing is changed
/// or removed, and the runtime of the destination loads the new version as
/// the highest complete one. Story saves must be PC saves ([`Header::is_pc`]).
/// Everything is read and checked before the first write; then the
/// destination is backed up ([`backup`]) if it holds anything.
pub fn transfer(request: &Request<'_>) -> Result<Outcome, Error> {
    let Request { from, to, .. } = *request;
    guard(to)?;
    if !from.is_dir() {
        return refused(format!("no saves folder at {}", from.display()));
    }
    // One inside the other, too: a saves folder is no place for another one.
    let (read, written) = (resolved(from), resolved(to));
    if read.starts_with(&written) || written.starts_with(&read) {
        let (from, to) = (from.display(), to.display());
        return refused(format!("source and destination overlap: {from} and {to}"));
    }
    if !request.dry_run && !request.force && !request.running.is_empty() {
        return refused(format!(
            "{} is running and holds the saves; close it first (or pass --force)",
            request.running.join(", ")
        ));
    }
    let source = scan(from)?;
    let (chosen, skipped) = select(&source, request.selection, from)?;

    let mut loads = Vec::new();
    let mut console = Vec::new();
    for (entry, version) in chosen {
        // Nothing the title wrote is this large; do not read it to find out.
        if version.bytes() > QUOTA {
            return refused(format!("{}: larger than the title's quota of {QUOTA} bytes", entry.name));
        }
        let mut blobs = Vec::with_capacity(version.blobs.len());
        for (i, blob) in version.blobs.iter().enumerate() {
            let path = version.dir.join(i.to_string());
            let data = fs::read(&path).map_err(io_at("reading", &path))?;
            if data.len() as u64 != blob.size {
                return Err(changed(&path));
            }
            blobs.push((blob.name.clone(), data));
        }
        // As an update of the title orders them: blob `i` is the i-th name.
        blobs.sort_by(|a, b| a.0.cmp(&b.0));
        if entry.story() && let Some(why) = console_save(&entry.name, &blobs) {
            console.push(why);
        } else {
            loads.push(Load { entry, version, blobs });
        }
    }
    if !console.is_empty() {
        return refused(console.join("\n"));
    }

    let user = format!("{:016X}", xuser::XUID);
    let target = scan(to)?;
    let mut steps: Vec<Step> = Vec::new();
    for load in &loads {
        let Entry { name, config, .. } = load.entry;
        if steps.iter().any(|s| s.name == *name && s.config == *config) {
            return refused(format!("{name}: more than one user folder of the source has it"));
        }
        let dir = container_dir(&to.join(&user).join(config), name);
        let (occupied, replaces) = match fs::symlink_metadata(&dir) {
            Err(e) if e.kind() == io::ErrorKind::NotFound => (0, None),
            Err(e) => return Err(io_at("reading", &dir)(e)),
            Ok(meta) if !meta.is_dir() || linked(&meta) => {
                return refused(format!("{} is not a plain folder", dir.display()));
            }
            Ok(_) => {
                let seen = inspect(&dir).map_err(io_at("reading", &dir))?;
                match seen.state {
                    // Another name that hashes alike: never mix the two.
                    Some(State::Live(other)) if other.name != *name => {
                        return refused(format!("{} holds the container {}", dir.display(), other.name));
                    }
                    Some(State::Unreadable(why)) => return refused(format!("{}: {why}", dir.display())),
                    Some(State::Live(live)) => (seen.occupied, Some(live.number)),
                    _ => (seen.occupied, None),
                }
            }
        };
        let Some(version) = occupied.checked_add(1) else {
            return refused(format!("{name}: no version number left in {}", dir.display()));
        };
        steps.push(Step {
            name: name.clone(),
            config: config.clone(),
            source: load.version.number,
            version,
            replaces,
            blobs: load.blobs.len(),
            bytes: load.blobs.iter().map(|(_, data)| data.len() as u64).sum(),
            dir,
        });
    }
    // The title's quota is per user and configuration; past it, it could not save.
    for config in steps.iter().map(|s| &s.config).collect::<BTreeSet<_>>() {
        let written = |name: &str| steps.iter().any(|s| s.config == *config && s.name == name);
        let stays = |e: &&Entry| e.user == user && e.config == *config && !written(&e.name);
        let kept = target.entries.iter().filter(stays).filter_map(Entry::live);
        let kept: u64 = kept.map(Version::bytes).sum();
        let new: u64 = steps.iter().filter(|s| s.config == *config).map(|s| s.bytes).sum();
        if kept.saturating_add(new) > QUOTA {
            return refused(format!(
                "{config}: {} bytes of saves would be past the title's quota of {QUOTA}",
                kept.saturating_add(new)
            ));
        }
    }
    let mut outcome = Outcome { steps, skipped, backup: None, written: false };
    if request.dry_run {
        return Ok(outcome);
    }

    if !target.is_empty() {
        outcome.backup = Some(backup(to, None)?);
    }
    for (step, load) in outcome.steps.iter().zip(&loads) {
        write_version(step, &load.version.display, &load.blobs)?;
    }
    outcome.written = true;
    Ok(outcome)
}

/// Commits one new version as the runtime does and reads it back the way the
/// runtime will: it has to be the live version, blob for blob.
fn write_version(step: &Step, display: &str, blobs: &[(String, Vec<u8>)]) -> Result<(), Error> {
    let Step { name, version, dir, .. } = step;
    // `commit` clears a staged folder in its way; ours is never in anyone's.
    for name in [format!("v{version}"), format!("v{version}.new")] {
        let path = dir.join(name);
        if taken(&path) {
            let path = path.display();
            return Err(Error::Mismatch(format!("{path} appeared meanwhile; is the game running?")));
        }
    }
    let sources: Vec<(&str, Source<'_>)> =
        blobs.iter().map(|(name, data)| (name.as_str(), Source::Data(data))).collect();
    commit(dir, *version, name, display, &sources).map_err(io_at("writing", dir))?;

    let differs =
        || Error::Mismatch(format!("{}: v{version} does not read back as written", dir.display()));
    let seen = inspect(dir).map_err(io_at("reading back", dir))?;
    let Some(State::Live(live)) = seen.state else { return Err(differs()) };
    let same = live.number == *version && live.name == *name && live.display == display;
    if !same || live.blobs.len() != blobs.len() {
        return Err(differs());
    }
    for (i, ((blob_name, data), blob)) in blobs.iter().zip(&live.blobs).enumerate() {
        let path = live.dir.join(i.to_string());
        let copy = fs::read(&path).map_err(io_at("reading back", &path))?;
        if blob.name != *blob_name || copy.len() != data.len() || fnv(&copy) != fnv(data) {
            return Err(differs());
        }
    }
    Ok(())
}

/// The programs of [`GAME_PROCESSES`] that run now, this one aside, as
/// `name (pid N)`. A process this user may not query is not seen.
pub fn game_processes() -> Vec<String> {
    use windows_sys::Win32::Foundation::CloseHandle;
    use windows_sys::Win32::System::ProcessStatus::EnumProcesses;
    use windows_sys::Win32::System::Threading::{
        OpenProcess, PROCESS_NAME_WIN32, PROCESS_QUERY_LIMITED_INFORMATION, QueryFullProcessImageNameW,
    };

    let mut ids = vec![0_u32; 16384];
    let mut used = 0_u32;
    // SAFETY: the buffer holds `ids.len()` ids and `used` is a live output.
    if unsafe { EnumProcesses(ids.as_mut_ptr(), (ids.len() * 4) as u32, &mut used) } == 0 {
        return Vec::new();
    }
    ids.truncate(used as usize / 4);
    let mut out = Vec::new();
    for id in ids {
        if id == 0 || id == std::process::id() {
            continue;
        }
        // SAFETY: plain calls; the handle is closed before the next process.
        let path = unsafe {
            let process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, 0, id);
            if process.is_null() {
                continue;
            }
            let mut path = [0_u16; 1024];
            let mut len = path.len() as u32;
            let buffer = path.as_mut_ptr();
            let ok = QueryFullProcessImageNameW(process, PROCESS_NAME_WIN32, buffer, &mut len);
            CloseHandle(process);
            if ok == 0 {
                continue;
            }
            String::from_utf16_lossy(&path[..len as usize])
        };
        let file = path.rsplit(['\\', '/']).next().unwrap_or_default();
        if GAME_PROCESSES.iter().any(|game| game.eq_ignore_ascii_case(file)) {
            out.push(format!("{file} (pid {id})"));
        }
    }
    out
}

/// Seconds since the Unix epoch as a date and time of day, with no zone:
/// year, month, day, hour, minute, second.
fn civil(secs: i64) -> [i64; 6] {
    let (days, time) = (secs.div_euclid(86_400), secs.rem_euclid(86_400));
    // Count from 1 March of year 0, in 400-year cycles of 146097 days, so
    // that the leap day is the last day of a year.
    let days = days + 719_468;
    let (cycle, day) = (days.div_euclid(146_097), days.rem_euclid(146_097));
    let year = (day - day / 1_460 + day / 36_524 - day / 146_096) / 365;
    let day = day - (365 * year + year / 4 - year / 100);
    let month = (5 * day + 2) / 153;
    let day = day - (153 * month + 2) / 5 + 1;
    let (month, carry) = if month < 10 { (month + 3, 0) } else { (month - 9, 1) };
    [year + cycle * 400 + carry, month, day, time / 3_600, time / 60 % 60, time % 60]
}

/// The local date and time `secs` after the Unix epoch (with the zone
/// offset of today, as the file times of Explorer are shown).
fn local(secs: u64) -> Option<[i64; 6]> {
    use windows_sys::Win32::Foundation::FILETIME;
    use windows_sys::Win32::Storage::FileSystem::FileTimeToLocalFileTime;

    /// From 1601 to 1970, in seconds; a file time counts 100 ns from 1601.
    const EPOCH: u64 = 11_644_473_600;
    const TICKS: u64 = 10_000_000;
    // Up to the year 9999.
    if secs >= 253_402_300_800 {
        return None;
    }
    let ticks = (secs + EPOCH) * TICKS;
    let utc = FILETIME { dwLowDateTime: ticks as u32, dwHighDateTime: (ticks >> 32) as u32 };
    let mut there = FILETIME { dwLowDateTime: 0, dwHighDateTime: 0 };
    // SAFETY: both point at file times that live through the call.
    if unsafe { FileTimeToLocalFileTime(&utc, &mut there) } == 0 {
        return None;
    }
    let ticks = (u64::from(there.dwHighDateTime) << 32) | u64::from(there.dwLowDateTime);
    Some(civil((ticks / TICKS) as i64 - EPOCH as i64))
}

/// `YYYY-MM-DD HH:MM:SS`, local; none for a time no calendar shows.
pub fn local_time(secs: u64) -> Option<String> {
    let [y, mo, d, h, mi, s] = local(secs)?;
    Some(format!("{y:04}-{mo:02}-{d:02} {h:02}:{mi:02}:{s:02}"))
}

/// A backup's folder name: `YYYY-MM-DD_HH-MM-SS`, local (UTC if the system
/// cannot say).
fn stamp(secs: u64) -> String {
    let [y, mo, d, h, mi, s] = local(secs).unwrap_or_else(|| civil(secs.min(i64::MAX as u64) as i64));
    format!("{y:04}-{mo:02}-{d:02}_{h:02}-{mi:02}-{s:02}")
}

#[cfg(test)]
mod tests;
