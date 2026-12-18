//! The window's WebView2 kept alive.
//!
//! 16 Dec 2026, the owner's PC: after WebView2 Runtime 159.0.4402.55 came (15 Dec, 22:54), its
//! browser process ended about 3 s after every start of the window, which stayed grey; with 158
//! the same launcher ran. Its dumps: the GPU process at an access violation and the page's process
//! at an illegal instruction, both in `msedge.dll` 159 where the code in memory differed from the
//! file (whose signature was good), then the browser's own end ("GPU process isn't usable").
//!
//! - A page's process that ended or hangs: the page is loaded again (at most [`RELOADS`] times in
//!   a minute).
//! - The browser that ended: the window is made again, in this process (a game it watches goes on
//!   being watched). The same runtime failing twice, the next one installed is tried
//!   (`WEBVIEW2_BROWSER_EXECUTABLE_FOLDER`, a folder `<version>` under `EdgeWebView\Application`).
//! - A runtime that served the page is kept (`webview-runtime.json`) while the newest one that
//!   failed is still the newest: the next start uses it at once; a newer runtime is tried again.
//! - None served it: a message box (the player's language) says what to do, with Microsoft's
//!   page; the log has it, and so does a MurCHAT report (as the player's report choice allows).

use std::path::PathBuf;
use std::sync::atomic::{AtomicBool, AtomicU32, Ordering};
use std::sync::Mutex;
use std::time::{Duration, Instant};

use serde::{Deserialize, Serialize};

/// The variable WebView2's loader takes the runtime's folder from.
const FOLDER_VAR: &str = "WEBVIEW2_BROWSER_EXECUTABLE_FOLDER";

/// Page reloads allowed in [`RELOAD_SPAN`] before the window is made again.
const RELOADS: usize = 3;
const RELOAD_SPAN: Duration = Duration::from_secs(60);

/// Failures of the browser on one runtime before the next is tried.
const FAILS_PER_RUNTIME: u32 = 2;

/// A runtime of WebView2 installed on the PC: its version and folder.
#[derive(Clone, Debug, PartialEq, Eq)]
pub(crate) struct Runtime {
    pub version: Vec<u32>,
    pub folder: PathBuf,
}

impl Runtime {
    pub fn version_text(&self) -> String {
        self.version
            .iter()
            .map(u32::to_string)
            .collect::<Vec<_>>()
            .join(".")
    }
}

/// A version folder's name as numbers (`159.0.4402.55`); none for another folder.
fn version_of(name: &str) -> Option<Vec<u32>> {
    let parts: Option<Vec<u32>> = name.split('.').map(|p| p.parse().ok()).collect();
    parts.filter(|p| p.len() == 4)
}

/// The runtimes in `roots` (each an `EdgeWebView\Application`), newest first: a version folder
/// with `msedgewebview2.exe` in it.
pub(crate) fn runtimes_in(roots: &[PathBuf]) -> Vec<Runtime> {
    let mut out: Vec<Runtime> = roots
        .iter()
        .filter_map(|root| std::fs::read_dir(root).ok())
        .flatten()
        .flatten()
        .filter_map(|entry| {
            let folder = entry.path();
            let version = version_of(&entry.file_name().to_string_lossy())?;
            folder
                .join("msedgewebview2.exe")
                .is_file()
                .then_some(Runtime { version, folder })
        })
        .collect();
    out.sort_by(|a, b| b.version.cmp(&a.version));
    out.dedup_by(|a, b| a.version == b.version);
    out
}

/// Where WebView2's runtimes are installed: for every user (Program Files) and for this one.
fn roots() -> Vec<PathBuf> {
    let mut roots = Vec::new();
    for var in ["ProgramFiles(x86)", "ProgramFiles"] {
        if let Some(base) = std::env::var_os(var) {
            roots.push(
                PathBuf::from(base)
                    .join("Microsoft")
                    .join("EdgeWebView")
                    .join("Application"),
            );
        }
    }
    if let Some(local) = std::env::var_os("LOCALAPPDATA") {
        roots.push(
            PathBuf::from(local)
                .join("Microsoft")
                .join("EdgeWebView")
                .join("Application"),
        );
    }
    roots
}

/// What is kept between starts: the newest runtime that failed and the one that served instead.
#[derive(Clone, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
pub(crate) struct Kept {
    /// The version that failed (`159.0.4402.55`).
    pub failed: String,
    /// The version that served the page instead.
    pub works: String,
}

fn kept_file() -> PathBuf {
    crate::brand::local_base()
        .join(crate::brand::FOLDER)
        .join("webview-runtime.json")
}

fn read_kept() -> Option<Kept> {
    serde_json::from_str(&std::fs::read_to_string(kept_file()).ok()?).ok()
}

/// The runtime a start uses (`None`: WebView2's own choice, the newest): the one kept, while
/// the newest installed is the one that failed and the kept one is still there.
pub(crate) fn start_choice(installed: &[Runtime], kept: Option<&Kept>) -> Option<Runtime> {
    let kept = kept?;
    let newest = installed.first()?;
    if newest.version_text() != kept.failed {
        return None;
    }
    installed
        .iter()
        .find(|r| r.version_text() == kept.works)
        .cloned()
}

/// The runtime to try after `now` (`None`: WebView2's own) failed: the next older one installed.
/// `None` when none is left.
pub(crate) fn next_choice(installed: &[Runtime], now: Option<&Runtime>) -> Option<Option<Runtime>> {
    // WebView2's own choice is the newest.
    let now_version = now
        .map(|r| r.version.clone())
        .or_else(|| installed.first().map(|r| r.version.clone()))?;
    installed
        .iter()
        .find(|r| r.version < now_version)
        .cloned()
        .map(Some)
}

/// The guard's state in this run.
struct State {
    installed: Vec<Runtime>,
    /// The runtime in use (`None`: WebView2's own).
    choice: Option<Runtime>,
    /// Failures of the browser on it.
    fails: u32,
    /// The page's reloads lately.
    reloads: Vec<Instant>,
}

static STATE: Mutex<Option<State>> = Mutex::new(None);
/// The page served on the choice now ([`ready`]).
static SERVED: AtomicBool = AtomicBool::new(false);
/// The window is being made again: the app does not end because none is open.
static REMAKING: AtomicBool = AtomicBool::new(false);
static WINDOWS: AtomicU32 = AtomicU32::new(0);

fn log(line: &str) {
    let file = crate::brand::local_base()
        .join(crate::brand::FOLDER)
        .join("logs")
        .join("webview.log");
    if let Some(folder) = file.parent() {
        let _ = std::fs::create_dir_all(folder);
    }
    let stamp = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_secs());
    use std::io::Write;
    if let Ok(mut f) = std::fs::OpenOptions::new()
        .create(true)
        .append(true)
        .open(&file)
    {
        let _ = writeln!(f, "{stamp} {line}");
    }
    eprintln!("webview: {line}");
}

fn use_runtime(choice: Option<&Runtime>) {
    // SAFETY (set_var): called on the window's thread before a webview is made, as at the start.
    match choice {
        Some(r) => unsafe { std::env::set_var(FOLDER_VAR, &r.folder) },
        None => unsafe { std::env::remove_var(FOLDER_VAR) },
    }
}

/// Before the window is made: the runtime kept as working, when the newest one failed before.
/// A folder the player set themself (the variable already there) is left as it is.
pub(crate) fn choose_at_start() {
    if std::env::var_os(FOLDER_VAR).is_some() {
        log(&format!(
            "{FOLDER_VAR} set outside the launcher: left as it is"
        ));
        *STATE.lock().unwrap() = Some(State {
            installed: Vec::new(),
            choice: None,
            fails: 0,
            reloads: Vec::new(),
        });
        return;
    }
    let installed = runtimes_in(&roots());
    let choice = start_choice(&installed, read_kept().as_ref());
    if let Some(r) = &choice {
        log(&format!(
            "the newest runtime {} failed before: {} is used, as at the last start",
            installed
                .first()
                .map(Runtime::version_text)
                .unwrap_or_default(),
            r.version_text()
        ));
    }
    use_runtime(choice.as_ref());
    *STATE.lock().unwrap() = Some(State {
        installed,
        choice,
        fails: 0,
        reloads: Vec::new(),
    });
}

/// The page asked for its first snapshot: the runtime in use serves it. A fallback is kept.
pub(crate) fn ready() {
    if SERVED.swap(true, Ordering::Relaxed) {
        return;
    }
    let state = STATE.lock().unwrap();
    let Some(s) = state.as_ref() else { return };
    let newest = s.installed.first().map(Runtime::version_text);
    match (&s.choice, newest) {
        (Some(r), Some(newest)) if r.version_text() != newest => {
            let kept = Kept {
                failed: newest,
                works: r.version_text(),
            };
            let _ = std::fs::write(
                kept_file(),
                serde_json::to_string(&kept).unwrap_or_default(),
            );
            log(&format!(
                "runtime {} serves the window: kept for the next starts",
                kept.works
            ));
        }
        (None, _) => {
            // The newest serves again: nothing to keep.
            let _ = std::fs::remove_file(kept_file());
        }
        _ => {}
    }
}

/// Whether the app should stay when its last window closes: one is being made again.
pub(crate) fn remaking() -> bool {
    REMAKING.load(Ordering::Relaxed)
}

/// What to do after a failure of `kind` (WebView2's `COREWEBVIEW2_PROCESS_FAILED_KIND`).
#[derive(Debug, PartialEq, Eq)]
pub(crate) enum Step {
    /// The page's process: load the page again.
    Reload,
    /// The browser: make the window again on this runtime (`None`: WebView2's own).
    Remake(Option<Runtime>),
    /// Nothing is left to try.
    GiveUp,
    /// Nothing to do (a process WebView2 starts again itself).
    Nothing,
}

/// Kinds of `COREWEBVIEW2_PROCESS_FAILED_KIND` (WebView2's own numbers).
pub(crate) const BROWSER_EXITED: i32 = 0;
pub(crate) const RENDER_EXITED: i32 = 1;
pub(crate) const RENDER_UNRESPONSIVE: i32 = 2;
pub(crate) const FRAME_RENDER_EXITED: i32 = 3;

/// The step for a failure of `kind` at `now`, the state moved on.
fn step(s: &mut State, kind: i32, now: Instant) -> Step {
    match kind {
        RENDER_EXITED | RENDER_UNRESPONSIVE | FRAME_RENDER_EXITED => {
            s.reloads.retain(|t| now.duration_since(*t) < RELOAD_SPAN);
            if s.reloads.len() < RELOADS {
                s.reloads.push(now);
                return Step::Reload;
            }
            s.reloads.clear();
            browser_failed(s)
        }
        BROWSER_EXITED => browser_failed(s),
        _ => Step::Nothing,
    }
}

fn browser_failed(s: &mut State) -> Step {
    s.fails += 1;
    if s.fails < FAILS_PER_RUNTIME {
        return Step::Remake(s.choice.clone());
    }
    match next_choice(&s.installed, s.choice.as_ref()) {
        Some(next) => {
            s.choice = next.clone();
            s.fails = 0;
            Step::Remake(next)
        }
        None => Step::GiveUp,
    }
}

/// Watches the window's WebView2 (Windows): a failed process handled as the notes say.
#[cfg(windows)]
pub(crate) fn watch(window: &tauri::WebviewWindow) {
    use tauri::Manager;
    use webview2_com::Microsoft::Web::WebView2::Win32::COREWEBVIEW2_PROCESS_FAILED_KIND;
    use webview2_com::ProcessFailedEventHandler;
    let app = window.app_handle().clone();
    let label = window.label().to_owned();
    let _ = window.with_webview(move |platform| {
        // SAFETY: the controller and the webview are WebView2's COM objects, used on the window's
        // thread as WebView2 asks.
        unsafe {
            let Ok(core) = platform.controller().CoreWebView2() else {
                return;
            };
            let handler = ProcessFailedEventHandler::create(Box::new(move |sender, args| {
                let mut kind = COREWEBVIEW2_PROCESS_FAILED_KIND(-1);
                let mut code = 0i32;
                if let Some(args) = &args {
                    let _ = args.ProcessFailedKind(&mut kind);
                    if let Ok(more) = windows_core::Interface::cast::<
                        webview2_com::Microsoft::Web::WebView2::Win32::ICoreWebView2ProcessFailedEventArgs2,
                    >(args)
                    {
                        let _ = more.ExitCode(&mut code);
                    }
                }
                let decided = {
                    let mut state = STATE.lock().unwrap();
                    state.as_mut().map(|s| step(s, kind.0, Instant::now()))
                };
                log(&format!(
                    "{label}: process failed, kind {} exit code {code:#x}: {decided:?}",
                    kind.0
                ));
                match decided {
                    Some(Step::Reload) => {
                        if let Some(core) = &sender {
                            let _ = core.Reload();
                        }
                    }
                    Some(Step::Remake(choice)) => remake(&app, &label, choice),
                    Some(Step::GiveUp) => give_up(&app, kind.0, code),
                    _ => {}
                }
                Ok(())
            }));
            let mut token = 0i64;
            if core.add_ProcessFailed(&handler, &mut token).is_err() {
                log("could not watch the window's processes");
            }
        }
    });
}

#[cfg(not(windows))]
pub(crate) fn watch(_window: &tauri::WebviewWindow) {}

/// Makes the main window again on `choice`: the old one closed first (WebView2 takes another
/// runtime only once no webview of the old one is left), the app kept meanwhile.
fn remake(app: &tauri::AppHandle, old: &str, choice: Option<Runtime>) {
    let app2 = app.clone();
    let old = old.to_owned();
    let _ = app.run_on_main_thread(move || {
        use tauri::Manager;
        REMAKING.store(true, Ordering::Relaxed);
        SERVED.store(false, Ordering::Relaxed);
        if let Some(window) = app2.get_webview_window(&old) {
            let _ = window.destroy();
        }
        use_runtime(choice.as_ref());
        let n = WINDOWS.fetch_add(1, Ordering::Relaxed) + 1;
        let made = {
            let mut config = app2.config().app.windows[0].clone();
            config.label = format!("main-{n}");
            tauri::WebviewWindowBuilder::from_config(&app2, &config).and_then(|b| b.build())
        };
        REMAKING.store(false, Ordering::Relaxed);
        match made {
            Ok(window) => {
                log(&format!(
                    "window made again ({}) on runtime {}",
                    window.label(),
                    choice
                        .as_ref()
                        .map_or("of WebView2's own choice".to_owned(), Runtime::version_text)
                ));
                crate::glass(&window);
                watch(&window);
            }
            Err(error) => {
                log(&format!("the window could not be made again: {error}"));
                give_up(&app2, BROWSER_EXITED, 0);
            }
        }
    });
}

/// Nothing served the window: the log, a MurCHAT report and the player's message, then the end.
fn give_up(app: &tauri::AppHandle, kind: i32, code: i32) {
    let installed = STATE
        .lock()
        .unwrap()
        .as_ref()
        .map(|s| {
            s.installed
                .iter()
                .map(Runtime::version_text)
                .collect::<Vec<_>>()
                .join(", ")
        })
        .unwrap_or_default();
    let detail = format!(
        "WebView2's processes kept failing (kind {kind}, exit code {code:#x}) on every runtime installed: {installed}"
    );
    log(&detail);
    crate::launcher::murchat::launcher_problem(
        "The launcher's window: WebView2 failed on every runtime",
        std::slice::from_ref(&detail),
    );
    crate::start_error::tell_webview_broken(&detail);
    app.exit(1);
}

#[cfg(test)]
mod tests {
    use super::*;

    fn rt(v: &str) -> Runtime {
        Runtime {
            version: version_of(v).unwrap(),
            folder: PathBuf::from(v),
        }
    }

    fn state(installed: &[&str]) -> State {
        State {
            installed: installed.iter().map(|v| rt(v)).collect(),
            choice: None,
            fails: 0,
            reloads: Vec::new(),
        }
    }

    #[test]
    fn the_runtimes_are_found_newest_first() {
        let root = std::env::temp_dir().join(format!("wv2-roots-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        for v in ["158.0.4370.61", "159.0.4402.55", "99.0.1150.36"] {
            std::fs::create_dir_all(root.join(v)).unwrap();
            std::fs::write(root.join(v).join("msedgewebview2.exe"), "").unwrap();
        }
        // A folder that is no runtime, and a version without its exe.
        std::fs::create_dir_all(root.join("SetupMetrics")).unwrap();
        std::fs::create_dir_all(root.join("160.0.1.1")).unwrap();
        let found: Vec<String> = runtimes_in(std::slice::from_ref(&root))
            .iter()
            .map(Runtime::version_text)
            .collect();
        assert_eq!(found, ["159.0.4402.55", "158.0.4370.61", "99.0.1150.36"]);
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn a_browser_that_fails_twice_moves_to_the_next_runtime_and_then_gives_up() {
        let mut s = state(&["159.0.4402.55", "158.0.4370.61"]);
        // Once: the window made again on the same (WebView2's own, the newest).
        assert_eq!(
            step(&mut s, BROWSER_EXITED, Instant::now()),
            Step::Remake(None)
        );
        // Twice: the next older one.
        assert_eq!(
            step(&mut s, BROWSER_EXITED, Instant::now()),
            Step::Remake(Some(rt("158.0.4370.61")))
        );
        assert_eq!(
            step(&mut s, BROWSER_EXITED, Instant::now()),
            Step::Remake(Some(rt("158.0.4370.61")))
        );
        assert_eq!(step(&mut s, BROWSER_EXITED, Instant::now()), Step::GiveUp);
    }

    #[test]
    fn a_page_process_is_reloaded_three_times_a_minute_then_the_window_is_made_again() {
        let mut s = state(&["159.0.4402.55"]);
        let t = Instant::now();
        for _ in 0..RELOADS {
            assert_eq!(step(&mut s, RENDER_EXITED, t), Step::Reload);
        }
        assert_eq!(step(&mut s, RENDER_UNRESPONSIVE, t), Step::Remake(None));
        // A GPU process WebView2 starts again itself.
        assert_eq!(step(&mut s, 2_000, t), Step::Nothing);
    }

    #[test]
    fn a_working_runtime_is_kept_while_the_failed_one_is_the_newest() {
        let installed = vec![rt("159.0.4402.55"), rt("158.0.4370.61")];
        let kept = Kept {
            failed: "159.0.4402.55".into(),
            works: "158.0.4370.61".into(),
        };
        assert_eq!(
            start_choice(&installed, Some(&kept)),
            Some(rt("158.0.4370.61"))
        );
        // A newer runtime came: tried again.
        let newer = vec![rt("160.0.1.2"), rt("159.0.4402.55"), rt("158.0.4370.61")];
        assert_eq!(start_choice(&newer, Some(&kept)), None);
        // The kept one was removed (EdgeUpdate cleans old ones).
        assert_eq!(start_choice(&installed[..1], Some(&kept)), None);
        assert_eq!(start_choice(&installed, None), None);
        // After the kept one fails too, the one older than it; none older: none.
        assert_eq!(next_choice(&installed, Some(&rt("158.0.4370.61"))), None);
        assert_eq!(
            next_choice(&installed, None),
            Some(Some(rt("158.0.4370.61")))
        );
    }
}
