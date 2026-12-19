//! Everything the online and the RP need, made ready in the background (the owner's word of
//! 14 Dec 2026: "at the launcher's start, download everything the online and the RP need, so that
//! there are no problems"), so that Play waits for no download and no player keeps an old version.
//!
//! A pass, at the launcher's start and then every half hour while it is open:
//!
//! 1. LinkoArts build: a newer release (by version) is installed as the Update button does, as a
//!    job of the launcher, unless the player put it off ("Later") or chose another release.
//! 2. The mods that are on (the online mod, Kerosene, Modmee and the others): each brought to its
//!    newest release, in the launcher's own folder (Play puts them in the game).
//! 3. The RP server's pack, when the online is on: the RP server is asked for it, as picking its
//!    card does, and it is put in the build.
//! 4. NVIDIA's files for DLSS, or AMD's for FSR, by the card, unless the upscaler is off.
//!
//! One download at a time (the MurCHAT mirror serves one to an address). Nothing while a job of the
//! launcher or the game runs: a pass due then starts when it ends. A failed pass is tried again
//! after 5, 15, then 30 minutes; the player's Retry starts one at once. A failure is said, never
//! fatal: the launcher and Play go on with what is there. Play waits for a pass at work
//! ([`wait_idle`]), and so does an install of the build: neither changes the build under the other.

use std::path::PathBuf;
use std::sync::Mutex;
use std::time::{Duration, Instant};

use serde::Serialize;

use crate::notify::Ctx;

/// How often a pass runs while the launcher is open.
pub(crate) const EVERY: Duration = Duration::from_secs(30 * 60);
/// The pauses after one, two, three and more failed passes in a row, in minutes.
const PAUSES_MIN: [u64; 3] = [5, 15, 30];
/// The first pass waits this long after the launcher opened: the window and its look at GitHub
/// come first.
pub(crate) const FIRST_AFTER: Duration = Duration::from_secs(8);

/// What the sidebar says (`linko.ready` in the window's state).
#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize)]
pub(crate) struct Status {
    /// "" (no pass yet), "working", "after_game" (due, waits for the game to close), "ready",
    /// "failed".
    pub state: &'static str,
    /// What is being done, or failed: "build", "mod", "pack", "nvidia", "amd".
    pub what: &'static str,
    /// Its name: the build's tag, the mod's name, the pack's id and version.
    pub name: String,
    pub got: u64,
    pub total: u64,
    pub error: String,
    /// The build a pass installed by itself ("v0.48.2"), until the next start: its first start
    /// prepares the shaders again (the owner's word of 15 Dec 2026: say so in the sidebar).
    pub built: String,
}

#[derive(Debug)]
struct Sched {
    /// When the last pass began.
    last: Option<Instant>,
    /// Failed passes in a row.
    failures: u32,
    /// The player's Retry: the next look begins a pass.
    asked: bool,
    /// A pass's thread is at work.
    running: bool,
    /// The build's tag a pass began installing (a job of the launcher).
    build: Option<String>,
}

static SCHED: Mutex<Sched> = Mutex::new(Sched {
    last: None,
    failures: 0,
    asked: false,
    running: false,
    build: None,
});

static STATUS: Mutex<Status> = Mutex::new(Status {
    state: "",
    what: "",
    name: String::new(),
    got: 0,
    total: 0,
    error: String::new(),
    built: String::new(),
});

/// The build a pass installed, kept apart from the pass's own state (which each step replaces).
static BUILT: Mutex<String> = Mutex::new(String::new());

/// The pass installed LinkoArts build `tag`: the sidebar says so until the next start.
pub(crate) fn built(tag: &str) {
    *BUILT.lock().unwrap_or_else(|e| e.into_inner()) = tag.to_owned();
}

/// A start: the note on a build installed by itself has been read.
pub(crate) fn started() {
    BUILT.lock().unwrap_or_else(|e| e.into_inner()).clear();
}

/// The pause before the next pass after `failures` failed ones in a row.
pub(crate) fn pause_after(failures: u32) -> Duration {
    match failures {
        0 => EVERY,
        n => Duration::from_secs(60 * PAUSES_MIN[(n as usize - 1).min(PAUSES_MIN.len() - 1)]),
    }
}

/// Whether a pass is due: `since_last`, the time since the last began (none: no pass yet);
/// `since_open`, since the launcher opened; `asked`, the player's Retry.
pub(crate) fn due(
    since_last: Option<Duration>,
    since_open: Duration,
    failures: u32,
    asked: bool,
) -> bool {
    asked
        || match since_last {
            None => since_open >= FIRST_AFTER,
            Some(since) => since >= pause_after(failures),
        }
}

fn sched() -> std::sync::MutexGuard<'static, Sched> {
    SCHED.lock().unwrap_or_else(|e| e.into_inner())
}

fn status_mut() -> std::sync::MutexGuard<'static, Status> {
    STATUS.lock().unwrap_or_else(|e| e.into_inner())
}

fn is_due(s: &Sched, since_open: Duration) -> bool {
    due(
        s.last.map(|at| at.elapsed()),
        since_open,
        s.failures,
        s.asked,
    )
}

/// Whether a pass is due now.
pub(crate) fn due_now(since_open: Duration) -> bool {
    is_due(&sched(), since_open)
}

/// A pass's thread is at work.
pub(crate) fn running() -> bool {
    sched().running
}

/// What the sidebar says now, with the download in progress.
pub(crate) fn status() -> Status {
    let mut now = status_mut().clone();
    now.built = BUILT.lock().unwrap_or_else(|e| e.into_inner()).clone();
    if now.state == "working" && now.what == "mod" {
        if let Some((name, got, total)) = super::mods::fetching() {
            now.name = name;
            now.got = got;
            now.total = total;
        }
    }
    now
}

/// A job or the game runs: nothing starts. With the game running and a pass due, the sidebar
/// says it comes after the game.
pub(crate) fn wait_for(game: bool, since_open: Duration) {
    let due = is_due(&sched(), since_open);
    let mut status = status_mut();
    if game && due && status.state != "working" {
        status.state = "after_game";
    } else if !game && status.state == "after_game" {
        status.state = "";
    }
}

/// Begins a pass when one is due: true, and the next is counted from now.
pub(crate) fn begin(since_open: Duration) -> bool {
    let mut s = sched();
    if s.running || !is_due(&s, since_open) {
        return false;
    }
    s.last = Some(Instant::now());
    s.asked = false;
    true
}

/// The player's Retry: a pass at the next look.
pub(crate) fn retry() {
    sched().asked = true;
}

fn working(what: &'static str, name: &str) {
    *status_mut() = Status {
        state: "working",
        what,
        name: name.to_owned(),
        ..Status::default()
    };
}

/// The pass installs LinkoArts build `tag` (a job of the launcher).
pub(crate) fn building(tag: &str) {
    sched().build = Some(tag.to_owned());
    working("build", tag);
}

/// The build's tag the pass was installing, once its job ended.
pub(crate) fn take_build() -> Option<String> {
    sched().build.take()
}

/// The pass ended in a failure: said, and tried again after a pause.
pub(crate) fn fail(what: &'static str, name: &str, error: String) {
    {
        let mut s = sched();
        s.failures += 1;
        s.running = false;
    }
    log(&format!("{what} {name}: {error}"));
    *status_mut() = Status {
        state: "failed",
        what,
        name: name.to_owned(),
        error,
        ..Status::default()
    };
}

fn done() {
    {
        let mut s = sched();
        s.failures = 0;
        s.running = false;
    }
    *status_mut() = Status {
        state: "ready",
        ..Status::default()
    };
}

/// A line of the launcher's own log (stderr).
fn log(text: &str) {
    eprintln!("ready: {text}");
}

/// What a pass fetches besides the mods and the pack: NVIDIA's files or AMD's, when the card
/// takes them and the upscaler is on.
pub(crate) struct Plan {
    pub ctx: Ctx,
    /// A new player's profile (first_run.rs): the mods our servers allow are got and switched on,
    /// and the online turned on, once.
    pub fresh: bool,
    pub nvidia: Option<(crate::streamline::Shared, PathBuf)>,
    pub amd: Option<(crate::fidelityfx::Shared, PathBuf)>,
}

/// Starts the pass's thread: the mods, the RP pack, NVIDIA's or AMD's files, one after another.
pub(crate) fn spawn(plan: Plan) {
    {
        let mut s = sched();
        if s.running {
            return;
        }
        s.running = true;
    }
    std::thread::spawn(move || {
        let ctx = plan.ctx.clone();
        let outcome = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| pass(plan)));
        match outcome {
            Ok(None) => done(),
            Ok(Some((what, name, error))) => fail(what, &name, error),
            Err(_) => fail(
                "mod",
                "",
                msg_str!("The background download stopped unexpectedly.").to_string(),
            ),
        }
        ctx.request_repaint();
    });
}

type Failure = (&'static str, String, String);

/// One pass; the first failure, after every step was tried.
fn pass(plan: Plan) -> Option<Failure> {
    let mut first: Option<Failure> = None;
    // A new player's mods and online (first_run.rs).
    if plan.fresh {
        if let Some((name, error)) = super::mods::install_defaults(&|name| {
            working("mod", name);
            plan.ctx.request_repaint();
        }) {
            first.get_or_insert(("mod", name, error));
        }
        // (The single-player launcher turns no online on.)
        match super::solo::online().then(super::first_run::online_default) {
            Some(Ok(Some(note))) => log(&note),
            Some(Ok(None)) | None => {}
            Some(Err(error)) => {
                first.get_or_insert(("mod", "Kerosene Multi".to_owned(), error));
            }
        }
    }
    // The mods that are on, each to its newest release.
    let (notes, failed) = super::mods::bring_up_to_date(&|name| {
        working("mod", name);
        plan.ctx.request_repaint();
    });
    for note in notes {
        log(&note);
    }
    if let Some((name, error)) = failed {
        first.get_or_insert(("mod", name, error));
    }
    // The RP pack of the server the online mod joins, if it is one of ours.
    if super::solo::online() {
        if let Err(failure) = pack(&plan.ctx) {
            first.get_or_insert(failure);
        }
    }
    // NVIDIA's files for DLSS, or AMD's for FSR.
    if let Some((shared, dir)) = &plan.nvidia {
        if !super::linko::nvidia_ready() {
            working("nvidia", "");
            crate::streamline::start(shared, &plan.ctx, dir.clone());
            let said = follow(|| {
                let f = shared.lock().unwrap_or_else(|e| e.into_inner());
                (f.busy, f.got, f.total, f.status.clone())
            });
            if !super::linko::nvidia_ready() {
                first.get_or_insert(("nvidia", String::new(), said));
            }
        }
    }
    if let Some((shared, dir)) = &plan.amd {
        if !super::linko::amd_ready() {
            working("amd", "");
            crate::fidelityfx::start(shared, &plan.ctx, dir.clone());
            let said = follow(|| {
                let f = shared.lock().unwrap_or_else(|e| e.into_inner());
                (f.busy, f.got, f.total, f.status.clone())
            });
            if !super::linko::amd_ready() {
                first.get_or_insert(("amd", String::new(), said));
            }
        }
    }
    first
}

/// Follows a download of its own thread until it ends: its bytes into the status. What it said
/// at the end.
fn follow(look: impl Fn() -> (bool, u64, u64, Option<String>)) -> String {
    // Its thread marks itself busy before it starts; a download is given an hour at most.
    for _ in 0..(60 * 60 * 4) {
        let (busy, got, total, said) = look();
        {
            let mut status = status_mut();
            status.got = got;
            status.total = total;
        }
        if !busy {
            return said.unwrap_or_default();
        }
        std::thread::sleep(Duration::from_millis(250));
    }
    msg_str!("The download did not finish in an hour.").to_string()
}

/// The RP server's pack (the «LinkoArts RP» card's), when the online is on: whichever server the
/// player picks later, the RP is ready and its card waits for no download (a build has one pack in
/// at a time, which the other servers do not use).
fn pack(ctx: &Ctx) -> Result<(), Failure> {
    if !super::mods::online_on() {
        return Ok(());
    }
    let address = super::host::rp_address();
    working("pack", "");
    ctx.request_repaint();
    let pack = match super::accounts::pack_for(&address, true) {
        Ok(Some(pack)) => pack,
        Ok(None) => return Ok(()),
        Err(error) => return Err(("pack", String::new(), error)),
    };
    let name = format!("{} v{}", pack.id, pack.version);
    working("pack", &name);
    status_mut().total = pack.size;
    super::rp_pack::ensure(&pack, &|| false, &mut |got, total| {
        let mut status = status_mut();
        status.got = got;
        status.total = total;
    })
    .map(|note| log(&format!("{address}: {note}")))
    .map_err(|error| ("pack", name, error))
}

/// Before Play, and before the build is installed or put back: a pass at work is waited for, so
/// that nothing changes the build or the mods under the other. Says so once, for the job's log.
pub(crate) fn wait_idle(log: &dyn Fn(String)) {
    let mut said = false;
    // A pass takes as long as its downloads; an hour at most.
    for _ in 0..(60 * 60 * 4) {
        if !running() {
            return;
        }
        if !said {
            let now = status();
            log(format!(
                "Waiting for the background download ({} {}) to finish.",
                now.what, now.name
            ));
            said = true;
        }
        std::thread::sleep(Duration::from_millis(250));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_build_installed_by_itself_is_said_until_the_next_start() {
        built("v0.48.2");
        // The pass's next steps and its end do not take the note away.
        working("mod", "Kerosene");
        assert_eq!(status().built, "v0.48.2");
        done();
        assert_eq!(status().built, "v0.48.2");
        // The next start does.
        started();
        assert_eq!(status().built, "");
    }

    #[test]
    fn a_pass_at_the_start_then_every_half_hour_and_after_a_failure_with_a_pause() {
        let min = |m: u64| Duration::from_secs(60 * m);
        // The first: a few seconds after the launcher opened.
        assert!(!due(None, Duration::from_secs(2), 0, false));
        assert!(due(None, FIRST_AFTER, 0, false));
        // Then every half hour.
        assert!(!due(Some(min(29)), min(60), 0, false));
        assert!(due(Some(min(30)), min(60), 0, false));
        // After failures: 5, 15, then 30 minutes, never sooner and never in a loop.
        assert_eq!(pause_after(1), min(5));
        assert_eq!(pause_after(2), min(15));
        assert_eq!(pause_after(3), min(30));
        assert_eq!(pause_after(9), min(30));
        assert!(!due(Some(min(4)), min(60), 1, false));
        assert!(due(Some(min(5)), min(60), 1, false));
        assert!(!due(Some(min(14)), min(60), 2, false));
        // The player's Retry: at once.
        assert!(due(Some(Duration::ZERO), min(60), 3, true));
    }
}
