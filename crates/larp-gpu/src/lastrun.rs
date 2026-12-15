//! LinkoArts: how the last run ended, for the next one to act on (`linkoarts-last-run.txt` in the
//! cache folder, beside `pipelines`).
//!
//! The file is written at the start of each run ("running"), again the first time the game shows
//! the world, and once more when the host device is found removed: whether the run had reached
//! the world, whether pipelines were being made then, and whether Windows' GPU timeout
//! (`TdrDelay`) was short. The next run reads it before writing its own:
//!
//! - lost while pipelines were being made, before the world: the pipeline workers are held to
//!   [`CAUTIOUS_WORKERS`] this run (`pipeline::make`), the driver's compiler under less load,
//!   until a run reaches the world (players' reports of 14 Dec 2026: an RTX 3060 lost 17 minutes
//!   into a cold rebuild of 57,000 pipelines on six workers);
//! - lost with a short GPU timeout: the game offers to raise it (`larp_hle` `tdr_ask`);
//! - lost with the card hung (`DXGI_ERROR_DEVICE_HUNG`, `0x887A0006`): device-removed data is on
//!   this run ([`dred_due`], unless `LARP_D3D12_DRED` says otherwise), so another loss names the
//!   command it stopped at; on an RTX 50 with a driver older than 621 the game asks to update the
//!   driver instead of raising the timeout (players' reports of 15 Dec 2026: six of seven hangs
//!   of an RTX 50 were on drivers 616 and 617, and a timeout of 10 s did not help);
//! - ended in a crash (an unhandled exception, [`crashed`]) or a GPU loss while the title's lists
//!   were written down for threads of ours (`list::thin`, [`deferred_lists`]): this run does
//!   without, unless the player asked for them themselves ([`deferred_lists_held`]).
//!
//! How the run before ended, and what this run does about it, is one line near the log's start
//! (`last run`), so a crash report, which keeps only the start's first lines, has it.
//!
//! Written whole to a temporary name and renamed, so a run killed mid-write leaves the last
//! whole file. Nothing here can stop a start: a file that cannot be read or written is as none.

use std::path::PathBuf;
use std::sync::OnceLock;
use std::sync::atomic::{AtomicBool, Ordering};

/// The pipeline workers of a run after one lost while making them, before the world.
pub const CAUTIOUS_WORKERS: usize = 2;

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
        let b = |v: bool| if v { 1 } else { 0 };
        format!(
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

/// The run so far, as last written.
static NOW: std::sync::Mutex<Option<Outcome>> = std::sync::Mutex::new(None);

fn write(o: &Outcome) {
    let Some(path) = path() else { return };
    let tmp = path.with_extension("tmp");
    if std::fs::write(&tmp, o.text()).is_ok() {
        let _ = std::fs::rename(&tmp, &path);
    }
}

/// How the run before this one ended (read once, before this run first writes the file).
pub fn previous() -> Option<Outcome> {
    static PREVIOUS: OnceLock<Option<Outcome>> = OnceLock::new();
    *PREVIOUS.get_or_init(|| {
        let before = path().and_then(|p| std::fs::read_to_string(p).ok()).and_then(|t| Outcome::parse(&t));
        let started = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
        let now = Outcome { started, ..Outcome::default() };
        write(&now);
        *NOW.lock().unwrap_or_else(|e| e.into_inner()) = Some(now);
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
/// says how it ended and what this run does about it (once).
pub fn start() {
    static SAID: AtomicBool = AtomicBool::new(false);
    let before = previous();
    if SAID.swap(true, Ordering::Relaxed) {
        return;
    }
    let file = path().map_or_else(|| "no folder for it".to_owned(), |p| p.display().to_string());
    println!("last run       {}", said(before, crate::host::dred_on(), &file));
}

/// The `last run` line's words: how the run before ended (`before`: its file, if there is a whole
/// one), and what this run does about it.
fn said(before: Option<Outcome>, dred: bool, file: &str) -> String {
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
    if b.lost_while_building() {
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

/// The NVIDIA driver's version (`61742`: 617.42) when this run's card is an RTX 50 and its driver
/// older than 621, for the game's question after a hang (`larp_hle` `tdr_ask`).
pub fn old_blackwell_driver() -> Option<u32> {
    crate::host::old_blackwell_driver()
}

/// Whether device-removed data is to be on this run although nobody asked for it: the run before
/// lost the GPU with the card hung, and such a loss says nothing of where without it.
pub(crate) fn dred_due() -> bool {
    previous().is_some_and(|p| p.lost_hung())
}

fn update(change: impl FnOnce(&mut Outcome)) {
    let _ = previous();
    let mut now = NOW.lock().unwrap_or_else(|e| e.into_inner());
    let Some(o) = now.as_mut() else { return };
    let was = *o;
    change(o);
    if *o != was {
        write(o);
    }
}

/// Whether the lists are written down for threads of ours this run only if the player asked for
/// them: the run before crashed or lost the GPU with them (`list::thin`).
pub(crate) fn deferred_lists_held() -> bool {
    previous().is_some_and(|p| p.ended_badly_with_deferred_lists())
}

/// The title's lists are written down for threads of ours this run (`list::thin`).
pub(crate) fn deferred_lists() {
    update(|o| o.deferred = true);
}

/// The run ends in an unhandled exception (`larp_loader`'s crash report calls it, on the
/// faulting thread): said in the file if nothing else holds it now, never waiting.
pub fn crashed() {
    let Ok(mut now) = NOW.try_lock() else { return };
    let Some(o) = now.as_mut() else { return };
    if !o.crashed {
        o.crashed = true;
        write(o);
    }
}

/// The game shows the world (said once a run).
pub(crate) fn in_world() {
    static SAID: AtomicBool = AtomicBool::new(false);
    if SAID.swap(true, Ordering::Relaxed) {
        return;
    }
    update(|o| o.in_world = true);
}

/// The host device is found removed: whether pipelines were being made, whether the GPU timeout
/// was short, whether the card hung.
pub(crate) fn removed(building: bool, short_tdr: bool, hung: bool) {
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
        assert_eq!(said(Some(crashed), false, "x"), "crashed (an unhandled exception), the lists written by threads of ours");
        assert_eq!(said(Some(Outcome { crashed: true, ..base }), false, "x"), "crashed (an unhandled exception)");
        let lost = said(Some(Outcome { deferred: true, removed: true, ..base }), false, "x");
        assert!(lost.contains("10 s or more, the lists written by threads of ours"), "{lost}");
    }

    #[test]
    fn the_last_run_line_says_how_it_ended_and_what_this_run_does() {
        assert!(said(None, false, "x").starts_with("not known"));
        assert_eq!(said(Some(Outcome::default()), false, "x"), "ended without losing the GPU");
        let building = Outcome { removed: true, building: true, short_tdr: true, ..Outcome::default() };
        let line = said(Some(building), false, "x");
        assert!(line.contains("before the world") && line.contains("pipelines being made"), "{line}");
        assert!(line.ends_with(&format!("this run: pipeline workers held to {CAUTIOUS_WORKERS}")), "{line}");
        let hung = Outcome { removed: true, hung: true, in_world: true, ..Outcome::default() };
        let line = said(Some(hung), true, "x");
        assert!(line.contains("0x887A0006") && line.contains("10 s or more"), "{line}");
        assert!(line.ends_with("this run: device-removed data on"), "{line}");
    }
}
