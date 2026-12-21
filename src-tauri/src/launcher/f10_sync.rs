//! F10's files kept one for every mode and in step with the game, at once (the owner, 15 Dec
//! 2026: "and what is applied, synced at once, instantly with the launcher!").
//!
//! - Single player, online and RP play from data folders of their own (`linko::mode_data`), each
//!   with its `settings.ini` and `menu_style.ini`; `controls.ini` is one for all
//!   (`VICTORY_CONTROLS_INI`). A watcher looks at them twice a second: a copy that changed goes
//!   into the other folders, so the three are always the same (until 0.8.27 the mode's copy was
//!   taken in at a start and given back at its end).
//! - Of copies that differ, the newest counts; a copy whose bytes are those of the others is
//!   never written, so a copy made here is no change the next round and nothing goes round in a
//!   circle. Both sides write only on the player's action (the game as F10 takes a pick: at once
//!   from build 0.48.36, on «Применить изменения» before it; the launcher
//!   on a change in its window), as agreed with the build (0.48.33).
//! - Every write is atomic: a new file in the same folder (`<name>.launcher.new`), put in place of
//!   the old one; the game never reads half a file, and skips its own `.new` files as this one is
//!   skipped by the game.
//! - The window is told at once (`launcher://changed`) and shows "Synced with the game" for a
//!   change made in the game, or one of its own that reached a game reading the files while it
//!   runs: every build from 0.48.33 on looks at its three files every ~1.5 s and reads a change
//!   it did not make itself (agreed with the build, 15 Dec 2026), so the build's number says it.

use std::collections::HashMap;
use std::hash::{Hash, Hasher};
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

use serde::Serialize;

/// F10's files a mode's data folder has of its own.
pub(crate) const MODE_FILES: [&str; 2] = ["7952987A/settings.ini", "7952987A/menu_style.ini"];

/// The first build that reads F10's files again while it plays.
const LIVE_FROM: [u32; 3] = [0, 48, 33];

fn part(root: &Path, file: &str) -> PathBuf {
    file.split('/').fold(root.to_path_buf(), |p, s| p.join(s))
}

fn digest(bytes: &[u8]) -> u64 {
    let mut h = std::collections::hash_map::DefaultHasher::new();
    bytes.hash(&mut h);
    h.finish()
}

/// What the launcher itself last wrote to each file: its bytes' digest and the file's time and
/// length right after. A change found with these bytes and that time is the launcher's own; the
/// same bytes written again later (the game putting a value back) are the game's.
static OWN: Mutex<Option<HashMap<PathBuf, (u64, Stamp)>>> = Mutex::new(None);

fn note_own(file: &Path, bytes: &[u8]) {
    OWN.lock()
        .unwrap()
        .get_or_insert_with(HashMap::new)
        .insert(file.to_path_buf(), (digest(bytes), stamp(file)));
}

fn is_own(file: &Path, bytes: &[u8]) -> bool {
    OWN.lock()
        .unwrap()
        .as_ref()
        .and_then(|own| own.get(file))
        .is_some_and(|(d, at)| *d == digest(bytes) && *at == stamp(file))
}

/// Writes `bytes` to `file` atomically: a new file beside it, put in its place (a game reading it
/// at that moment is waited for a little).
pub(crate) fn write_atomic(file: &Path, bytes: &[u8]) -> Result<(), String> {
    let folder = file.parent().ok_or("no folder")?;
    std::fs::create_dir_all(folder).map_err(|e| e.to_string())?;
    let name = file
        .file_name()
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    let new = folder.join(format!("{name}.launcher.new"));
    std::fs::write(&new, bytes).map_err(|e| e.to_string())?;
    let mut tries = 0;
    loop {
        match std::fs::rename(&new, file) {
            Ok(()) => break,
            Err(_) if tries < 20 => {
                tries += 1;
                std::thread::sleep(Duration::from_millis(25));
            }
            Err(e) => {
                let _ = std::fs::remove_file(&new);
                return Err(format!("{}: {e}", file.display()));
            }
        }
    }
    note_own(file, bytes);
    Ok(())
}

/// A copy of a file: its bytes and when it was written.
type FileCopy = (Vec<u8>, SystemTime);

/// One file put in step: which copy was taken, which were written.
#[derive(Debug, PartialEq, Eq)]
pub(crate) struct Synced {
    pub file: &'static str,
    pub from: PathBuf,
    pub to: Vec<PathBuf>,
}

/// One round over `folders` (single player's first): for each of [`MODE_FILES`] whose copies
/// differ, the newest goes into the others (a missing one too); copies the same as it are left.
/// Only folders that are there take part.
pub(crate) fn sync_folders(folders: &[PathBuf]) -> Vec<Synced> {
    let mut out = Vec::new();
    let folders: Vec<&PathBuf> = folders.iter().filter(|f| f.is_dir()).collect();
    for file in MODE_FILES {
        let copies: Vec<(&PathBuf, Option<FileCopy>)> = folders
            .iter()
            .map(|f| {
                let path = part(f, file);
                let read = std::fs::read(&path).ok().map(|bytes| {
                    let time = std::fs::metadata(&path)
                        .and_then(|m| m.modified())
                        .unwrap_or(UNIX_EPOCH);
                    (bytes, time)
                });
                (*f, read)
            })
            .collect();
        // The newest; of the same time, the first (single player's).
        let Some((from, (bytes, _))) = copies
            .iter()
            .filter_map(|(f, c)| c.as_ref().map(|c| (*f, c)))
            .fold(
                None::<(&PathBuf, &(Vec<u8>, SystemTime))>,
                |best, (f, c)| match best {
                    Some((_, b)) if b.1 >= c.1 => best,
                    _ => Some((f, c)),
                },
            )
        else {
            continue;
        };
        let mut to = Vec::new();
        for (f, c) in &copies {
            if c.as_ref().is_some_and(|(b, _)| b == bytes) {
                continue;
            }
            if write_atomic(&part(f, file), bytes).is_ok() {
                to.push((*f).clone());
            }
        }
        if !to.is_empty() {
            out.push(Synced {
                file,
                from: from.clone(),
                to,
            });
        }
    }
    out
}

/// Where the game plays from now, and whether its build reads F10's files again while it plays
/// (set at a start, cleared at its end).
static PLAYING: Mutex<Option<(PathBuf, bool)>> = Mutex::new(None);

pub(crate) fn playing_in(folder: Option<&Path>, build: Option<&str>) {
    *PLAYING.lock().unwrap() = folder.map(|f| (f.to_path_buf(), build.is_some_and(reads_live)));
}

/// Whether the game that runs reads F10's files again while it plays.
pub(crate) fn live() -> bool {
    PLAYING
        .lock()
        .unwrap()
        .as_ref()
        .is_some_and(|(_, live)| *live)
}

/// Whether a build (its tag, `v0.48.33`) reads F10's files again while it plays: 0.48.33 and newer.
fn reads_live(tag: &str) -> bool {
    let numbers: Option<Vec<u32>> = tag
        .trim()
        .trim_start_matches(['v', 'V'])
        .split(['.', '-'])
        .take(3)
        .map(|n| n.parse().ok())
        .collect();
    numbers.is_some_and(|mut n| {
        n.resize(3, 0);
        n.as_slice() >= LIVE_FROM.as_slice()
    })
}

/// What the window is told of the last change.
#[derive(Clone, Debug, Default, Serialize)]
pub(crate) struct View {
    /// Goes up with every change of F10's files: the window reads them again.
    pub generation: u64,
    /// `game` (the game or anything but the launcher), `launcher`.
    pub from: &'static str,
    /// The file (`settings.ini`, `menu_style.ini`, `controls.ini`).
    pub file: String,
    /// The game that runs takes changes while it plays.
    pub live: bool,
}

static VIEW: Mutex<Option<View>> = Mutex::new(None);

pub(crate) fn view() -> View {
    let mut v = VIEW.lock().unwrap().clone().unwrap_or_default();
    v.live = live();
    v
}

/// The files looked at: F10's two in every mode's folder, and the key layout.
fn watched() -> (Vec<PathBuf>, Vec<PathBuf>) {
    let folders = vec![
        super::linko::larp_data_dir(),
        super::linko::mode_data(Some(super::accounts::ONLINE_SAVES)),
        super::linko::mode_data(Some(super::accounts::RP_SAVES)),
    ];
    let mut files: Vec<PathBuf> = folders
        .iter()
        .flat_map(|f| MODE_FILES.iter().map(move |m| part(f, m)))
        .collect();
    files.push(super::linko::larp_controls_file());
    (folders, files)
}

/// A file's time, length and its bytes' digest. The digest too: two writes of the same length in
/// one tick of the system clock (some 15 ms on Windows) have the same time, and a change of a
/// value to another of the same width ("a = 2" to "a = 3") was then never seen (the watcher's
/// test failed on CI so, 21 Dec 2026). F10's files are a few KB, so reading them costs nothing.
type Stamp = Option<(SystemTime, u64, u64)>;

/// The largest file whose bytes go into its stamp (F10's are a few KB).
const STAMP_BYTES: u64 = 1024 * 1024;
/// Every watched file's stamp.
type Stamps = HashMap<PathBuf, Stamp>;
/// A change told: by whom (`game`, `launcher`) and the file.
type Change = (&'static str, String);

fn stamp(file: &Path) -> Stamp {
    let m = std::fs::metadata(file).ok()?;
    let content = if m.len() <= STAMP_BYTES {
        std::fs::read(file).map(|b| digest(&b)).unwrap_or(0)
    } else {
        0
    };
    Some((m.modified().unwrap_or(UNIX_EPOCH), m.len(), content))
}

/// One look: what changed since `last` (the stamps then); folders put in step. Returns the
/// change to tell, if any, and the stamps to compare the next look with: taken before the
/// copies (a write of the game's between the two is seen the next time), the launcher's copies'
/// own after them.
pub(crate) fn look(
    folders: &[PathBuf],
    files: &[PathBuf],
    last: &Stamps,
) -> (Option<Change>, Stamps) {
    let mut now: Stamps = files.iter().map(|f| (f.clone(), stamp(f))).collect();
    let changed: Vec<&PathBuf> = files
        .iter()
        .filter(|f| last.get(*f).copied().flatten() != now[*f])
        .collect();
    let first = last.is_empty();
    if changed.is_empty() && !first {
        return (None, now);
    }
    // Who made it: bytes the launcher wrote itself, or anyone else (the game, an editor).
    let from = if changed
        .iter()
        .all(|f| std::fs::read(f).is_ok_and(|b| is_own(f, &b)))
    {
        "launcher"
    } else {
        "game"
    };
    let file = changed
        .first()
        .and_then(|f| f.file_name())
        .map(|n| n.to_string_lossy().into_owned())
        .unwrap_or_default();
    for synced in sync_folders(folders) {
        for folder in synced.to {
            let path = part(&folder, synced.file);
            let s = stamp(&path);
            now.insert(path, s);
        }
    }
    // The first look only puts the folders in step: nothing is told.
    ((!first).then_some((from, file)), now)
}

/// Puts the folders in step now (at a start and at its end, besides the watcher).
pub(crate) fn sync_now() -> Vec<Synced> {
    sync_folders(&watched().0)
}

/// Starts the watcher: twice a second, the folders put in step and `changed` called on a change.
pub(crate) fn start(changed: impl Fn() + Send + 'static) {
    std::thread::spawn(move || {
        let mut last: Stamps = HashMap::new();
        loop {
            let (folders, files) = watched();
            let (event, now) = look(&folders, &files, &last);
            last = now;
            if let Some((from, file)) = event {
                {
                    let mut v = VIEW.lock().unwrap();
                    let v = v.get_or_insert_with(View::default);
                    v.generation += 1;
                    v.from = from;
                    v.file = file;
                }
                changed();
            }
            std::thread::sleep(Duration::from_millis(500));
        }
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    fn folders(name: &str) -> Vec<PathBuf> {
        let root = std::env::temp_dir().join(format!("f10-sync-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let list: Vec<PathBuf> = ["data", "data-online", "data-rp"]
            .iter()
            .map(|n| root.join(n))
            .collect();
        for f in &list {
            std::fs::create_dir_all(f.join("7952987A")).unwrap();
        }
        list
    }

    fn put(folder: &Path, file: &str, text: &str) {
        // As the game writes it: a new file put in place, at a later time than anything before.
        std::thread::sleep(Duration::from_millis(30));
        let path = part(folder, file);
        let new = path.with_extension("ini.new");
        std::fs::write(&new, text).unwrap();
        std::fs::rename(&new, &path).unwrap();
    }

    fn read(folder: &Path, file: &str) -> String {
        std::fs::read_to_string(part(folder, file)).unwrap_or_default()
    }

    const S: &str = "7952987A/settings.ini";
    const M: &str = "7952987A/menu_style.ini";

    #[test]
    fn a_change_in_any_mode_reaches_the_others_and_goes_no_further() {
        let f = folders("circle");
        put(&f[0], S, "upscaler = dlss\n");
        put(&f[0], M, "style = new\n");
        // The first round: the online and RP folders take single player's files.
        let first = sync_folders(&f);
        assert_eq!(first.len(), 2);
        for folder in &f {
            assert_eq!(read(folder, S), "upscaler = dlss\n");
        }
        // Nothing differs: nothing is written, however often it is looked at.
        assert!(sync_folders(&f).is_empty());
        // F10's Apply in the RP game: into single player and online at once, then still.
        put(&f[2], S, "upscaler = fsr\n");
        let rp = sync_folders(&f);
        assert_eq!(
            rp,
            [Synced {
                file: S,
                from: f[2].clone(),
                to: vec![f[0].clone(), f[1].clone()]
            }]
        );
        assert!(sync_folders(&f).is_empty());
        // A change in the launcher (single player's file): into the RP game's folder.
        write_atomic(&part(&f[0], S), b"upscaler = off\n").unwrap();
        sync_folders(&f);
        assert_eq!(read(&f[2], S), "upscaler = off\n");
        assert!(sync_folders(&f).is_empty());
        // No `.new` file of the launcher's is left.
        assert!(!part(&f[0], "7952987A/settings.ini.launcher.new").exists());
        let _ = std::fs::remove_dir_all(f[0].parent().unwrap());
    }

    #[test]
    fn a_change_of_the_same_length_in_the_same_tick_is_seen() {
        let f = folders("tick");
        let file = part(&f[0], S);
        put(&f[0], S, "a = 2\n");
        let before = stamp(&file);
        let time = std::fs::metadata(&file).unwrap().modified().unwrap();
        put(&f[0], S, "a = 3\n");
        // The clock's tick: the same time as before, as on Windows for two quick writes.
        std::fs::File::options()
            .write(true)
            .open(&file)
            .unwrap()
            .set_modified(time)
            .unwrap();
        let after = stamp(&file);
        assert_eq!(after.map(|s| (s.0, s.1)), before.map(|s| (s.0, s.1)));
        assert_ne!(
            after, before,
            "the same time and length, other bytes: a change"
        );
        let _ = std::fs::remove_dir_all(f[0].parent().unwrap());
    }

    #[test]
    fn the_watcher_tells_the_game_from_the_launcher_and_its_own_copies_are_no_change() {
        let f = folders("watch");
        let files: Vec<PathBuf> = f
            .iter()
            .flat_map(|d| MODE_FILES.iter().map(move |m| part(d, m)))
            .collect();
        put(&f[0], S, "a = 1\n");
        let (event, mut last) = look(&f, &files, &HashMap::new());
        assert!(
            event.is_none(),
            "the first look only puts the folders in step"
        );
        let (event, now) = look(&f, &files, &last);
        assert!(event.is_none(), "its own copies are no change: {event:?}");
        last = now;
        // The game writes: told as the game's, and the others take it.
        put(&f[1], S, "a = 2\n");
        let (event, now) = look(&f, &files, &last);
        assert_eq!(event, Some(("game", "settings.ini".to_owned())));
        assert_eq!(read(&f[0], S), "a = 2\n");
        last = now;
        let (event, now) = look(&f, &files, &last);
        assert!(event.is_none(), "{event:?}");
        last = now;
        // The launcher writes: told as its own.
        write_atomic(&part(&f[0], S), b"a = 3\n").unwrap();
        let (event, now) = look(&f, &files, &last);
        assert_eq!(event, Some(("launcher", "settings.ini".to_owned())));
        assert_eq!(read(&f[2], S), "a = 3\n");
        let (event, _) = look(&f, &files, &now);
        assert!(event.is_none(), "{event:?}");
        let _ = std::fs::remove_dir_all(f[0].parent().unwrap());
    }

    /// Build 0.48.36: F10 writes its file at every pick, with no «Применить изменения». Picks made
    /// one after another between two looks are one change, the last one's, everywhere; a pick
    /// made while the launcher was copying the one before is seen at the next look.
    #[test]
    fn picks_taken_at_once_in_f10_reach_every_mode_and_the_last_one_counts() {
        let f = folders("instant");
        let files: Vec<PathBuf> = f
            .iter()
            .flat_map(|d| MODE_FILES.iter().map(move |m| part(d, m)))
            .collect();
        put(&f[0], S, "shadows = high\n");
        let (_, mut last) = look(&f, &files, &HashMap::new());
        // Three picks in the RP game before the launcher looks again.
        for value in ["medium", "low", "off"] {
            put(&f[2], S, &format!("shadows = {value}\n"));
        }
        let (event, now) = look(&f, &files, &last);
        assert_eq!(event, Some(("game", "settings.ini".to_owned())));
        for folder in &f {
            assert_eq!(read(folder, S), "shadows = off\n");
        }
        last = now;
        // A pick right after the copies (the launcher's stamps are of its own copies): told as
        // the game's again, not taken for the launcher's own, and nothing goes back over it.
        put(&f[2], S, "shadows = high\n");
        let (event, now) = look(&f, &files, &last);
        assert_eq!(event, Some(("game", "settings.ini".to_owned())));
        assert_eq!(read(&f[0], S), "shadows = high\n");
        assert_eq!(read(&f[2], S), "shadows = high\n");
        let (event, _) = look(&f, &files, &now);
        assert!(event.is_none(), "{event:?}");
        let _ = std::fs::remove_dir_all(f[0].parent().unwrap());
    }

    #[test]
    fn a_build_from_0_48_33_on_reads_the_files_while_it_plays() {
        for (tag, live) in [
            ("v0.48.33", true),
            ("v0.48.40", true),
            ("v0.49", true),
            ("v1.0.0", true),
            ("v0.48.32", false),
            ("v0.48.31", false),
            ("v0.10", false),
            ("main", false),
        ] {
            assert_eq!(reads_live(tag), live, "{tag}");
        }
        playing_in(Some(Path::new("data-rp")), Some("v0.48.33"));
        assert!(live());
        playing_in(Some(Path::new("data")), Some("v0.48.31"));
        assert!(!live());
        playing_in(None, None);
        assert!(!live());
    }
}
