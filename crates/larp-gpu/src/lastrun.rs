//! How the last run ended, for the next one to act on (`linkoarts-last-run.txt` in the cache
//! folder, beside `pipelines`). Ported from LinkoArts 0.48.35 (`larp-gpu` `lastrun.rs`).
//!
//! The file is written when a run first asks how the one before ended ([`previous`], [`start`]:
//! "running"), and again when the run is told something of itself: that the game shows the world
//! ([`in_world`]), that the host device was found removed ([`removed`]: whether pipelines were
//! being made then, whether Windows' GPU timeout, `TdrDelay`, was short, whether the card hung),
//! that the title's lists are written down for threads of ours ([`deferred_lists`]), that it ends
//! in an unhandled exception ([`crashed`]). The next run reads it before writing its own, and the
//! file answers:
//!
//! - lost while pipelines were being made, before the world ([`Outcome::lost_while_building`],
//!   [`hold_workers`]): for holding the pipeline workers to [`CAUTIOUS_WORKERS`], the driver's
//!   compiler under less load, until a run reaches the world (players' reports of 14 Dec 2026:
//!   an RTX 3060 lost 17 minutes into a cold rebuild of 57,000 pipelines on six workers);
//! - lost with a short GPU timeout ([`Outcome::lost_with_short_tdr`]): the game offers to raise
//!   it (`larp_hle` `tdr_ask`);
//! - lost with the card hung (`DXGI_ERROR_DEVICE_HUNG`, `0x887A0006`; [`Outcome::lost_hung`],
//!   [`dred_due`]): for device-removed data on the next run, so another loss names the command it
//!   stopped at; on an RTX 50 with a driver older than 621 the game asks to update the driver
//!   instead of raising the timeout ([`old_blackwell_driver`]; players' reports of 15 Dec 2026:
//!   six of seven hangs of an RTX 50 were on drivers 616 and 617, and a timeout of 10 s did not
//!   help);
//! - ended in a crash or a GPU loss while the title's lists were written down for threads of ours
//!   ([`deferred_lists_held`]): for doing without them the next run.
//!
//! Who calls it in this runtime: the host device's creation for a game ([`game_run`] before the
//! device-removed data's settings, which ask [`dred_due`]; [`start`] once the device is made),
//! the host's report of a removed device ([`removed`]), its frame line ([`in_world`], from
//! [`WORLD_DRAWS`] draws a frame), the lists' switch (`list::thin`: [`deferred_lists_held`],
//! [`deferred_lists`]), the pipeline workers' sizing (`pipeline::make`: [`hold_workers`]) and the
//! runner's unhandled-exception report (`larp_loader::on_unhandled`: [`crashed`]). The game's
//! questions (`larp_hle` `tdr_ask`) read [`previous`].
//!
//! Only a game's run has such a file. The host device is also made by the offline commands
//! (`prepare-shaders`, `translate --pipelines`), in the same cache folder; a process that never
//! says [`game_run`] reads nothing, writes nothing and gets "no" to every question here, so an
//! offline run neither acts on the game's last run nor hides it from the game's next one.
//!
//! How the run before ended, and what this run does about it, is one line near the log's start
//! (`last run`, [`start`]), so a crash report, which keeps only the start's first lines, has it.
//!
//! Written whole to a temporary name and renamed, so a run killed mid-write leaves the last
//! whole file; a crash alone is written over the file's own text, of the same length, through
//! a handle kept open for it ([`crashed`]). Nothing here can stop a start: a file that cannot
//! be read or written is as none.

use std::path::PathBuf;
use std::sync::OnceLock;
use std::sync::atomic::{AtomicBool, Ordering};

/// The pipeline workers of a run after one lost while making them, before the world.
pub const CAUTIOUS_WORKERS: usize = 2;

/// Draws a frame, over a line of the host's frame rate (a second), from which the game shows
/// the world: the session watch's figure for it in LinkoArts 0.48.35 (`sessionwatch.rs`
/// `WORLD_DRAWS`), which this runtime has no session watch to keep.
pub(crate) const WORLD_DRAWS: f64 = 1000.0;

/// Whether this process runs the game ([`game_run`]).
static GAME: AtomicBool = AtomicBool::new(false);

/// This process runs the game: said by the host device's creation for one, before anything
/// here is asked. Without it [`previous`] is none and nothing is read or written. A test's
/// process is never one, whatever device its tests make: no test reads or writes the file of
/// the cache folder it happens to run with.
pub(crate) fn game_run() {
    GAME.store(!cfg!(test), Ordering::Relaxed);
}

const FILE: &str = "linkoarts-last-run.txt";

/// How a run ended, as its file says.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub struct Outcome {
    /// When the run began (unix seconds): which run a refusal of the timeout question was for.
    pub started: u64,
    /// The game showed the world at least once.
    pub in_world: bool,
    /// The host device was found removed.
    pub removed: bool,
    /// Pipelines were being made (queued or under way) when it was.
    pub building: bool,
    /// Windows' GPU timeout was shorter than [`crate::tdr::ROOMY_DELAY`] when it was.
    pub short_tdr: bool,
    /// The removal's reason was the card hung (`DXGI_ERROR_DEVICE_HUNG`). A file written before
    /// 0.48.19 has no such line: false.
    pub hung: bool,
    /// The title's lists were written down for threads of ours (`list::thin`). Before 0.48.21:
    /// false.
    pub deferred: bool,
    /// The run ended in an unhandled exception (a crash). Before 0.48.21: false.
    pub crashed: bool,
}

impl Outcome {
    /// Lost while pipelines were being made, before the game showed the world.
    pub fn lost_while_building(&self) -> bool {
        self.removed && self.building && !self.in_world
    }

    /// Lost with Windows' GPU timeout short.
    pub fn lost_with_short_tdr(&self) -> bool {
        self.removed && self.short_tdr
    }

    /// Lost with the card hung.
    pub fn lost_hung(&self) -> bool {
        self.removed && self.hung
    }

    /// Crashed or lost the GPU while the lists were written down for threads of ours.
    pub fn ended_badly_with_deferred_lists(&self) -> bool {
        self.deferred && (self.removed || self.crashed)
    }

    fn text(&self) -> String {
        let mut text = String::new();
        let _ = self.write_text(&mut text);
        text
    }

    /// The file's text into `out` ([`crashed`] writes it into fixed storage).
    fn write_text(&self, out: &mut impl std::fmt::Write) -> std::fmt::Result {
        let b = |v: bool| if v { 1 } else { 0 };
        write!(
            out,
            "linkoarts-last-run=1\nstarted={}\nin_world={}\nremoved={}\nbuilding={}\nshort_tdr={}\nhung={}\ndeferred={}\ncrashed={}\n",
            self.started,
            b(self.in_world),
            b(self.removed),
            b(self.building),
            b(self.short_tdr),
            b(self.hung),
            b(self.deferred),
            b(self.crashed)
        )
    }

    /// The file's text; `None` for one that is not ours or not whole.
    fn parse(text: &str) -> Option<Outcome> {
        let mut lines = text.lines();
        if lines.next()?.trim() != "linkoarts-last-run=1" {
            return None;
        }
        let mut o = Outcome::default();
        let mut seen = 0;
        for line in lines {
            let Some((k, v)) = line.split_once('=') else { continue };
            let on = v.trim() == "1";
            match k.trim() {
                "started" => o.started = v.trim().parse().ok()?,
                "in_world" => o.in_world = on,
                "removed" => o.removed = on,
                "building" => o.building = on,
                "short_tdr" => o.short_tdr = on,
                // Not counted: a file of 0.48.18 has none.
                "hung" => {
                    o.hung = on;
                    continue;
                }
                // Not counted either: none before 0.48.21.
                "deferred" => {
                    o.deferred = on;
                    continue;
                }
                "crashed" => {
                    o.crashed = on;
                    continue;
                }
                _ => continue,
            }
            seen += 1;
        }
        (seen == 5).then_some(o)
    }
}

/// The file's place: the launcher's cache folder (`LARP_CACHE_DIR`), else the one the pipelines
/// are kept beside.
fn path() -> Option<PathBuf> {
    if let Some(dir) = std::env::var_os("LARP_CACHE_DIR").filter(|d| !d.is_empty()) {
        return Some(PathBuf::from(dir).join(FILE));
    }
    crate::pipeline::kept_dir().and_then(|p| p.parent()).map(|d| d.join(FILE))
}

/// The run so far, as last written, and its file open for [`crashed`].
struct Now {
    outcome: Outcome,
    /// The file as [`write_at`] left it, open for writing: a crash's report opens nothing (in
    /// this runtime's crash handler nothing takes memory from a heap, and opening a path does).
    file: Option<std::fs::File>,
}

static NOW: std::sync::Mutex<Option<Now>> = std::sync::Mutex::new(None);

/// Writes `o` as the file at `path`, whole: to a temporary name beside it, renamed into its
/// place. The file open for writing after, for [`write_in_place`]; none if it was not written.
fn write_at(path: &std::path::Path, o: &Outcome) -> Option<std::fs::File> {
    let tmp = path.with_extension("tmp");
    std::fs::write(&tmp, o.text()).ok()?;
    std::fs::rename(&tmp, path).ok()?;
    std::fs::OpenOptions::new().write(true).open(path).ok()
}

/// [`write_at`] of this run's file ([`path`]). Whoever holds the file open from the last write
/// closes it first: a file is put in the place of one nobody has open.
fn write(o: &Outcome) -> Option<std::fs::File> {
    write_at(&path()?, o)
}

/// `o` over the text `file` holds, from its start, for [`crashed`]: nothing is opened and no
/// memory taken. The text of one run is always of one length (its flags are a digit each and
/// its `started` does not change), so the file is whole after as before.
fn write_in_place(file: &mut std::fs::File, o: &Outcome) -> bool {
    use std::io::{Seek, Write};
    let mut text = Fixed { bytes: [0; 192], len: 0 };
    o.write_text(&mut text).is_ok()
        && file.seek(std::io::SeekFrom::Start(0)).is_ok()
        && file.write_all(&text.bytes[..text.len]).is_ok()
}

/// The file's text in fixed storage (it is 122 bytes at its longest).
struct Fixed {
    bytes: [u8; 192],
    len: usize,
}

impl std::fmt::Write for Fixed {
    fn write_str(&mut self, s: &str) -> std::fmt::Result {
        let room = self.bytes.get_mut(self.len..self.len + s.len()).ok_or(std::fmt::Error)?;
        room.copy_from_slice(s.as_bytes());
        self.len += s.len();
        Ok(())
    }
}

/// How the run before this one ended (read once, before this run first writes the file); none
/// in a process that does not run the game ([`game_run`]), which reads and writes nothing.
pub fn previous() -> Option<Outcome> {
    static PREVIOUS: OnceLock<Option<Outcome>> = OnceLock::new();
    if !GAME.load(Ordering::Relaxed) {
        return None;
    }
    *PREVIOUS.get_or_init(|| {
        let before = path().and_then(|p| std::fs::read_to_string(p).ok()).and_then(|t| Outcome::parse(&t));
        let started = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
        let outcome = Outcome { started, ..Outcome::default() };
        let file = write(&outcome);
        *NOW.lock().unwrap_or_else(|e| e.into_inner()) = Some(Now { outcome, file });
        if let Some(b) = before.filter(|b| b.removed) {
            tracing::info!(
                in_world = b.in_world,
                building = b.building,
                short_tdr = b.short_tdr,
                "last run: the GPU was lost (linkoarts-last-run.txt)"
            );
        }
        before
    })
}

/// This run begins: the run before is read, then this one's file written; the `last run` line
/// says how it ended and what this run does about it (once): the pipeline workers held, if
/// whoever sizes them has asked by now ([`hold_workers`]), and device-removed data on
/// (`LARP_D3D12_DRED`).
pub fn start() {
    static SAID: AtomicBool = AtomicBool::new(false);
    let before = previous();
    if SAID.swap(true, Ordering::Relaxed) {
        return;
    }
    let file = path().map_or_else(|| "no folder for it".to_owned(), |p| p.display().to_string());
    let held = WORKERS_HELD.load(Ordering::Relaxed);
    println!("last run       {}", said(before, held, crate::host::dred_on(), &file));
}

/// Whether [`hold_workers`] said the pipeline workers are to be held this run.
static WORKERS_HELD: AtomicBool = AtomicBool::new(false);

/// For whoever sizes the pipeline workers: whether they are to be held to [`CAUTIOUS_WORKERS`]
/// this run, the run before having lost the GPU while pipelines were being made, before the
/// world. Asking notes it for the `last run` line ([`start`]).
pub fn hold_workers() -> bool {
    let due = previous().is_some_and(|p| p.lost_while_building());
    if due {
        WORKERS_HELD.store(true, Ordering::Relaxed);
    }
    due
}

/// The `last run` line's words: how the run before ended (`before`: its file, if there is a whole
/// one), and what this run does about it: its pipeline workers held (`held`), device-removed
/// data on (`dred`).
fn said(before: Option<Outcome>, held: bool, dred: bool, file: &str) -> String {
    let Some(b) = before else {
        return format!("not known (no whole {FILE}; {file})");
    };
    let with_lists = if b.deferred { ", the lists written by threads of ours" } else { "" };
    if !b.removed {
        return if b.crashed {
            format!("crashed (an unhandled exception){with_lists}")
        } else {
            "ended without losing the GPU".to_owned()
        };
    }
    let mut out = format!(
        "lost the GPU ({}), {}, {}, the GPU timeout {}",
        if b.hung { "the card hung, 0x887A0006" } else { "removed" },
        if b.in_world { "in the world" } else { "before the world" },
        if b.building { "pipelines being made" } else { "no pipelines being made" },
        if b.short_tdr { "short" } else { "10 s or more" }
    );
    out.push_str(with_lists);
    let mut now = Vec::new();
    if held {
        now.push(format!("pipeline workers held to {CAUTIOUS_WORKERS}"));
    }
    if dred {
        now.push("device-removed data on".to_owned());
    }
    if !now.is_empty() {
        out.push_str("; this run: ");
        out.push_str(&now.join(", "));
    }
    out
}

/// The NVIDIA driver's version (`61742`: 617.42) when this run's card is an RTX 50 (Blackwell) and
/// its driver older than 621, for the game's question after a hang (`larp_hle` `tdr_ask`); `None`
/// otherwise, under Wine, or with no host device yet (the host's policy keeps the driver's
/// version for such a card only: `crate::vendor::blackwell_driver`).
pub fn old_blackwell_driver() -> Option<u32> {
    old_driver(crate::vendor::blackwell_driver())
}

/// [`old_blackwell_driver`] of such a card's driver version as DXGI gives it
/// (`CheckInterfaceSupport`'s user-mode driver version: `32.0.16.1742` is NVIDIA's 617.42), read
/// as the host's policy reads it for its own driver rule (`crate::vendor`).
fn old_driver(umd: Option<u64>) -> Option<u32> {
    let umd = umd?;
    let (build, revision) = (((umd >> 16) & 0xffff) as u32, (umd & 0xffff) as u32);
    if revision >= 10_000 {
        return None;
    }
    let version = (build % 10) * 10_000 + revision;
    (version < OLDEST_GOOD_BLACKWELL_DRIVER).then_some(version)
}

/// 621.00, as [`old_blackwell_driver`] gives versions.
const OLDEST_GOOD_BLACKWELL_DRIVER: u32 = 62100;

/// Whether device-removed data is to be on this run although nobody asked for it: the run before
/// lost the GPU with the card hung, and such a loss says nothing of where without it.
pub fn dred_due() -> bool {
    previous().is_some_and(|p| p.lost_hung())
}

fn update(change: impl FnOnce(&mut Outcome)) {
    let _ = previous();
    let mut now = NOW.lock().unwrap_or_else(|e| e.into_inner());
    let Some(now) = now.as_mut() else { return };
    let was = now.outcome;
    change(&mut now.outcome);
    if now.outcome != was {
        // Closed, then written anew and opened again.
        now.file = None;
        now.file = write(&now.outcome);
    }
}

/// Whether the lists are written down for threads of ours this run only if the player asked for
/// them: the run before crashed or lost the GPU with them (`list::thin`).
pub fn deferred_lists_held() -> bool {
    previous().is_some_and(|p| p.ended_badly_with_deferred_lists())
}

/// The title's lists are written down for threads of ours this run (`list::thin`).
pub fn deferred_lists() {
    update(|o| o.deferred = true);
}

/// The run ends in an unhandled exception (for the crash report to call, on the faulting
/// thread): said in the file if nothing else holds it now, never waiting. Nothing here opens a
/// file or takes memory from a heap, as nothing in this runtime's crash report does (the
/// faulting thread may be inside an allocator): the text is made in fixed storage and written
/// over the file's own, through the handle kept from its last write ([`write_in_place`]).
pub fn crashed() {
    let Ok(mut now) = NOW.try_lock() else { return };
    let Some(now) = now.as_mut() else { return };
    if now.outcome.crashed {
        return;
    }
    now.outcome.crashed = true;
    if let Some(file) = now.file.as_mut() {
        write_in_place(file, &now.outcome);
    }
}

/// The game shows the world (said once a run).
pub fn in_world() {
    static SAID: AtomicBool = AtomicBool::new(false);
    if SAID.swap(true, Ordering::Relaxed) {
        return;
    }
    update(|o| o.in_world = true);
    if let Some(file) = GONE_IN_WORLD.get() {
        let _ = std::fs::remove_file(file);
    }
}

/// LinkoArts: a file to remove once the run reaches the world ([`remove_in_world`]).
static GONE_IN_WORLD: OnceLock<PathBuf> = OnceLock::new();

/// LinkoArts: `file` is removed when this run shows the world (the console's start mark,
/// `vodka::run`).
pub fn remove_in_world(file: PathBuf) {
    let _ = GONE_IN_WORLD.set(file);
}

/// LinkoArts: whether the run before, by its file in the cache folder `cache_dir`, ended in an
/// unhandled exception before it showed the world. Read before the game's device is made (the
/// console is chosen first), from the file as the run before left it.
pub fn crashed_before_world_in(cache_dir: &std::path::Path) -> bool {
    std::fs::read_to_string(cache_dir.join(FILE))
        .ok()
        .and_then(|text| Outcome::parse(&text))
        .is_some_and(|o| o.crashed && !o.in_world)
}

/// The host device is found removed: whether pipelines were being made, whether the GPU timeout
/// was short, whether the card hung.
pub fn removed(building: bool, short_tdr: bool, hung: bool) {
    update(|o| {
        o.removed = true;
        o.building = building;
        o.short_tdr = short_tdr;
        o.hung = hung;
    });
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_file_says_how_a_run_ended_and_a_broken_one_is_none() {
        let o = Outcome { started: 1797264845, in_world: false, removed: true, building: true, short_tdr: false, hung: false, ..Outcome::default() };
        assert_eq!(Outcome::parse(&o.text()), Some(o));
        assert!(o.lost_while_building() && !o.lost_with_short_tdr());
        let played = Outcome { in_world: true, short_tdr: true, ..o };
        assert!(!played.lost_while_building() && played.lost_with_short_tdr());
        // A clean run (never removed): nothing to act on.
        let clean = Outcome { removed: false, short_tdr: true, building: true, ..Outcome::default() };
        assert!(!clean.lost_while_building() && !clean.lost_with_short_tdr());
        // Cut short, or another file: none.
        assert_eq!(Outcome::parse("linkoarts-last-run=1\nstarted=5\nin_world=1\n"), None);
        assert_eq!(Outcome::parse("hello"), None);
        assert_eq!(Outcome::parse(""), None);
        // Hung: said and read back; a file of 0.48.18 (no `hung` line) reads as not hung.
        let hung = Outcome { hung: true, in_world: true, building: false, ..o };
        assert_eq!(Outcome::parse(&hung.text()), Some(hung));
        assert!(hung.lost_hung() && !Outcome { removed: false, ..hung }.lost_hung());
        let old = "linkoarts-last-run=1\nstarted=5\nin_world=1\nremoved=1\nbuilding=0\nshort_tdr=1\n";
        assert_eq!(Outcome::parse(old).map(|o| (o.removed, o.hung, o.deferred, o.crashed)), Some((true, false, false, false)));
    }

    /// 0.48.21: a crash or a GPU loss with the lists written down for threads of ours holds them
    /// off the next run; a crash or loss without them, or them in a clean run, does not.
    #[test]
    fn a_crash_or_loss_with_deferred_lists_holds_them_off() {
        let base = Outcome { started: 7, in_world: true, ..Outcome::default() };
        let crashed = Outcome { deferred: true, crashed: true, ..base };
        assert_eq!(Outcome::parse(&crashed.text()), Some(crashed));
        assert!(crashed.ended_badly_with_deferred_lists());
        assert!(Outcome { deferred: true, removed: true, ..base }.ended_badly_with_deferred_lists());
        assert!(!Outcome { deferred: true, ..base }.ended_badly_with_deferred_lists());
        assert!(!Outcome { crashed: true, removed: true, ..base }.ended_badly_with_deferred_lists());
        assert_eq!(said(Some(crashed), false, false, "x"), "crashed (an unhandled exception), the lists written by threads of ours");
        assert_eq!(said(Some(Outcome { crashed: true, ..base }), false, false, "x"), "crashed (an unhandled exception)");
        let lost = said(Some(Outcome { deferred: true, removed: true, ..base }), false, false, "x");
        assert!(lost.contains("10 s or more, the lists written by threads of ours"), "{lost}");
    }

    #[test]
    fn the_last_run_line_says_how_it_ended_and_what_this_run_does() {
        assert!(said(None, false, false, "x").starts_with("not known"));
        assert_eq!(said(Some(Outcome::default()), false, false, "x"), "ended without losing the GPU");
        let building = Outcome { removed: true, building: true, short_tdr: true, ..Outcome::default() };
        let line = said(Some(building), true, false, "x");
        assert!(line.contains("before the world") && line.contains("pipelines being made"), "{line}");
        assert!(line.ends_with(&format!("this run: pipeline workers held to {CAUTIOUS_WORKERS}")), "{line}");
        // Only what this run does is said: workers nobody holds are not.
        let line = said(Some(building), false, false, "x");
        assert!(line.ends_with("the GPU timeout short"), "{line}");
        let hung = Outcome { removed: true, hung: true, in_world: true, ..Outcome::default() };
        let line = said(Some(hung), false, true, "x");
        assert!(line.contains("0x887A0006") && line.contains("10 s or more"), "{line}");
        assert!(line.ends_with("this run: device-removed data on"), "{line}");
    }

    /// The crash's write, which opens nothing and takes no memory, leaves the file any other
    /// change would: the same text, whole. That rests on a run's text being of one length.
    #[test]
    fn the_crash_is_written_over_the_open_file_and_leaves_it_whole() {
        let all = Outcome {
            started: u64::MAX,
            in_world: true,
            removed: true,
            building: true,
            short_tdr: true,
            hung: true,
            deferred: true,
            crashed: true,
        };
        let mut text = Fixed { bytes: [0; 192], len: 0 };
        all.write_text(&mut text).unwrap();
        assert_eq!(&text.bytes[..text.len], all.text().as_bytes());
        // The longest text there is fits with room to spare.
        assert_eq!(text.len, 122);
        // One length for a run, whatever it has been told.
        let run = Outcome { started: 1797264845, ..Outcome::default() };
        for told in [
            Outcome { in_world: true, ..run },
            Outcome { removed: true, building: true, short_tdr: true, hung: true, ..run },
            Outcome { deferred: true, crashed: true, ..run },
            Outcome { started: run.started, ..all },
        ] {
            assert_eq!(told.text().len(), run.text().len());
        }

        let unique = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_nanos();
        let dir = std::env::temp_dir().join(format!("larp-last-run-{}-{unique}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let path = dir.join(FILE);
        // A run in the world with the lists written down, as its file stood before the crash.
        let before = Outcome { in_world: true, deferred: true, ..run };
        let mut file = write_at(&path, &before).unwrap();
        assert_eq!(Outcome::parse(&std::fs::read_to_string(&path).unwrap()), Some(before));
        assert!(!path.with_extension("tmp").exists());
        let crashed = Outcome { crashed: true, ..before };
        assert!(write_in_place(&mut file, &crashed));
        let after = std::fs::read_to_string(&path).unwrap();
        assert_eq!(after, crashed.text());
        assert!(Outcome::parse(&after).unwrap().ended_badly_with_deferred_lists());
        // The next change of a run that went on (none does after a crash; a loss may come
        // after the world): the kept handle closed, the file put in its place again.
        drop(file);
        let lost = Outcome { removed: true, ..before };
        assert!(write_at(&path, &lost).is_some());
        assert_eq!(Outcome::parse(&std::fs::read_to_string(&path).unwrap()), Some(lost));
        // A folder that is not there: nothing written, nothing kept.
        assert!(write_at(&dir.join("gone").join(FILE), &run).is_none());
        std::fs::remove_dir_all(dir).unwrap();
    }

    /// A process that does not run the game (the offline commands make a host device too) has
    /// no last run: nothing is read, and nothing it is told is written.
    #[test]
    fn a_process_that_does_not_run_the_game_has_no_last_run() {
        // In a test's process saying it changes nothing (a test may make a host device).
        game_run();
        assert!(!GAME.load(Ordering::Relaxed));
        assert_eq!(previous(), None);
        assert!(!hold_workers() && !dred_due() && !deferred_lists_held());
        removed(true, true, true);
        deferred_lists();
        crashed();
        assert!(NOW.lock().unwrap().is_none());
    }

    /// The driver's version is read as NVIDIA numbers it (DXGI's `32.0.16.1742` is 617.42), and
    /// only a version older than 621 is given.
    #[test]
    fn an_old_driver_is_told_by_its_dxgi_version() {
        let umd = |build: u64, revision: u64| (32u64 << 48) | (15 << 32) | (build << 16) | revision;
        assert_eq!(old_driver(Some(umd(16, 1742))), Some(61742));
        assert_eq!(old_driver(Some(umd(16, 1692))), Some(61692));
        assert_eq!(old_driver(Some(umd(15, 7216))), Some(57216));
        // 621.00 and newer: not old.
        assert_eq!(old_driver(Some(umd(16, 2100))), None);
        assert_eq!(old_driver(Some(umd(16, 2542))), None);
        // No version (another card, Wine, no host yet), or one that is not numbered so.
        assert_eq!(old_driver(None), None);
        assert_eq!(old_driver(Some(umd(16, 10_000))), None);
    }
}
