//! LinkoArts Launcher: installs, updates and starts LinkoArts build, a runner
//! for an Xbox Series game on PC. A fork of LinkoArts Launcher by the VIPortLive team
//! (itself forked from Mandyhub by Zettrox), cut down to that one build. This
//! is the window: a Tauri shell around the web UI in ../src, with the launcher
//! (src/launcher.rs) behind three commands.
//!
//! No game files are included or downloaded: the player supplies their own.
#![cfg_attr(not(debug_assertions), windows_subsystem = "windows")]

// First, so its `msg!` and `msg_str!` are there for every module below.
#[macro_use]
mod i18n;
mod addons;
mod backgrounds;
mod brand;
mod build_activity;
mod build_zip;
mod controller_keys;
mod diagnose;
mod fidelityfx;
mod fullscreen;
mod github;
mod job_log;
mod known_problems;
mod launcher;
mod lobby_server;
mod mirror;
mod notify;
mod patches;
mod platform;
mod play_stats;
mod previous;
mod proxy;
mod release_order;
mod report;
mod runner;
mod rust_project;
mod save_backups;
mod save_zip;
mod saves;
mod script_preset;
mod settings_store;
mod shader_cache;
mod start_error;
mod storage;
mod streamline;
mod system;
mod tools;
mod update_notes;
mod updater;
mod webview_guard;

pub(crate) use launcher::{default_workspace, hide_window};
use launcher::{Action, App};
use std::sync::Mutex;
use tauri::{Emitter, Manager};

struct Shared {
    app: Mutex<App>,
    /// The settings as last written, so unchanged ones are not written again.
    written: Mutex<String>,
}

impl Shared {
    fn persist(&self, app: &App) {
        settings_store::save(&app.saved, &mut self.written.lock().unwrap());
    }
}

#[tauri::command]
fn snapshot(state: tauri::State<'_, Shared>) -> launcher::Snapshot {
    // The page asks for this first: from here on the window runs.
    start_error::window_up();
    webview_guard::ready();
    let mut app = state.app.lock().unwrap();
    let snapshot = app.snapshot();
    state.persist(&app);
    snapshot
}

#[tauri::command]
fn act(
    action: Action,
    state: tauri::State<'_, Shared>,
    handle: tauri::AppHandle,
) -> Result<serde_json::Value, String> {
    let mut app = state.app.lock().unwrap();
    let outcome = app.act(action);
    state.persist(&app);
    // The launcher's messages are English; the window shows them in the player's language.
    match outcome.map_err(|error| i18n::localize(&error))? {
        launcher::Outcome::Value(value) => Ok(value),
        launcher::Outcome::Exit => {
            handle.exit(0);
            Ok(serde_json::Value::Null)
        }
    }
}

#[tauri::command]
fn log(from: usize, repo: Option<String>, state: tauri::State<'_, Shared>) -> launcher::LogView {
    state
        .app
        .lock()
        .unwrap()
        .project_log_from(repo.as_deref(), from)
}

#[tauri::command]
async fn project_update_notes(
    repo: String,
    state: tauri::State<'_, Shared>,
) -> Result<update_notes::Notes, String> {
    let key = state
        .app
        .lock()
        .unwrap()
        .update_notes_key(&repo)
        .ok_or("unavailable")?;
    tauri::async_runtime::spawn_blocking(move || update_notes::get(key))
        .await
        .map_err(|_| "unavailable".to_string())?
}

fn main() {
    // A failed start's message, shown by a fresh process of the launcher (start_error.rs).
    let args: Vec<String> = std::env::args().collect();
    if let Some(at) = args.iter().position(|a| a == start_error::START_ERROR_ARG) {
        start_error::show_from_args(&args[at + 1..]);
        return;
    }
    // Before anything else: Finder and the Dock give an app a bare PATH, and an
    // AppImage's libraries must not reach the programs the launcher starts.
    platform::init_environment();
    // Also before any thread: the saved proxy goes in the environment, where ureq,
    // Git and Cargo read it. A changed proxy applies at the next start.
    proxy::apply(settings_store::load().proxy_url());
    // Fix and verify without a window, for a tool that drives the launcher:
    // `--fix <repo>` prints the job's log and a STAGE line. Debug and release builds alike.
    // It refuses (exit 1) unless AI agent access is on, and while another launcher window runs.
    if let Some(at) = std::env::args().position(|a| a == "--fix") {
        let Some(repo) = std::env::args().nth(at + 1) else {
            eprintln!("--fix needs a repo");
            return;
        };
        if let Err(reason) = fix_allowed() {
            eprintln!("refused: {reason}");
            std::process::exit(1);
        }
        let mut app = App::new(notify::Ctx::new(|| {}), settings_store::load());
        for _ in 0..100 {
            if app.list_ready() {
                break;
            }
            std::thread::sleep(std::time::Duration::from_millis(200));
        }
        if let Err(error) = app.act(Action::Fix { repo }) {
            eprintln!("could not start the fix: {error}");
            return;
        }
        loop {
            let _ = app.snapshot();
            let (running, stage) = app.job_running();
            if !running {
                let _ = app.snapshot();
                settings_store::save(&app.saved, &mut String::new());
                println!("STAGE: {stage}");
                println!("{}", app.log_from(0).lines.join("\n"));
                return;
            }
            std::thread::sleep(std::time::Duration::from_millis(200));
        }
    }
    // Without a window: update the launcher itself to the newest release, if there is a newer one
    // (downloaded, checked against GitHub's SHA-256, put in this program's place and started).
    if std::env::args().any(|a| a == "--update") {
        match updater::update_now() {
            Ok(done) => println!("{done}"),
            Err(error) => {
                eprintln!("{}", i18n::localize(&error));
                std::process::exit(3);
            }
        }
        return;
    }
    // Without a window: what Play would start the build with (the runner, its arguments and every
    // variable), one per line. Nothing is started. The build's own `play.ps1 -Dry` prints the like.
    if std::env::args().any(|a| a == "--print-launch") {
        let app = App::new(notify::Ctx::new(|| {}), settings_store::load());
        match app.linko_preview() {
            Ok(lines) => println!("{}", lines.join("\n")),
            Err(error) => {
                eprintln!("{error}");
                std::process::exit(3);
            }
        }
        return;
    }
    // Without a window: install the build, or update it to the newest release, printing the job's
    // log. Refuses while a launcher window runs (it may hold the build's files).
    if std::env::args().any(|a| a == "--install-build") {
        if other_launcher_running().unwrap_or(true) {
            eprintln!("refused: LinkoArts Launcher is running. Close it first.");
            std::process::exit(1);
        }
        let mut app = App::new(notify::Ctx::new(|| {}), settings_store::load());
        for _ in 0..100 {
            if app.list_ready() {
                break;
            }
            std::thread::sleep(std::time::Duration::from_millis(200));
        }
        let repo = launcher::linko::REPO.to_string();
        if let Err(error) = app.act(Action::Install { repo: repo.clone() }) {
            eprintln!("could not start the install: {error}");
            std::process::exit(3);
        }
        loop {
            let _ = app.snapshot();
            let (running, _) = app.job_running();
            if !running {
                let _ = app.snapshot();
                settings_store::save(&app.saved, &mut String::new());
                let log = app.project_log_from(Some(&repo), 0).lines;
                println!("{}", log.join("\n"));
                let failed = log.iter().any(|line| line.starts_with("ERROR: "));
                std::process::exit(if failed { 3 } else { 0 });
            }
            std::thread::sleep(std::time::Duration::from_millis(200));
        }
    }
    // Check without a window: the launcher's first snapshot, as JSON.
    if std::env::args().any(|a| a == "--dump-snapshot") {
        let mut app = App::new(notify::Ctx::new(|| {}), settings_store::load());
        for tries in 0..40 {
            std::thread::sleep(std::time::Duration::from_millis(250));
            let snapshot = serde_json::to_value(app.snapshot()).unwrap();
            // The list, and the PC's look unless it takes almost all the time.
            if snapshot["list"]["status"] != "loading"
                && (!snapshot["system"].is_null() || tries >= 36)
            {
                println!("{}", serde_json::to_string_pretty(&snapshot).unwrap());
                return;
            }
        }
        eprintln!("the project list did not arrive in 10 s");
        return;
    }
    // `linkoarts://join?lobby=...` (an invite taken in MurCHAT): it goes to the launcher that
    // runs, which takes it within a second; this start then ends.
    if launcher::murchat::hand_over_link() && other_launcher_running().unwrap_or(false) {
        return;
    }
    // A window that cannot start says why, instead of ending without a word.
    start_error::guard();
    // WebView2's runtime: the one that served the window, when the newest failed before.
    webview_guard::choose_at_start();
    launcher::migrate_old_folders();
    updater::remove_previous();
    tauri::Builder::default()
        // The edition's look is known before the page's own code runs (src/lib/theme.ts), so the
        // single-player launcher never opens in the RP/MP launcher's colours.
        .append_invoke_initialization_script(format!(
            "window.__LINKO_EDITION__ = '{}';",
            brand::edition()
        ))
        .plugin(tauri_plugin_dialog::init())
        .plugin(tauri_plugin_clipboard_manager::init())
        .plugin(tauri_plugin_window_state::Builder::default().build())
        .plugin(tauri_plugin_opener::init())
        .setup(|tauri_app| {
            // WKWebView has no edit shortcuts of its own: Cmd+C/V/X/A/Z and
            // Cmd+Q/H/W only work through a native menu with these items.
            #[cfg(target_os = "macos")]
            install_macos_menu(&tauri_app.handle().clone())?;
            let handle = tauri_app.handle().clone();
            let ctx = notify::Ctx::new(move || {
                let _ = handle.emit("launcher://changed", ());
            });
            // Each edition says where it is, for the other to open it; the single-player one
            // follows its stable channel, the online one takes its own copy of the saves once.
            brand::note_edition();
            launcher::linko::sp_follow_channel();
            if let Some(note) = launcher::linko::take_saves() {
                eprintln!("{note}");
            }
            if let Some(note) = launcher::solo::note() {
                eprintln!("{note}");
            }
            let app = App::new(ctx, settings_store::load());
            // F10's Linkomods may ask for the multiplayer mod.
            launcher::mods::start_offers();
            // MurCHAT on this PC: its channel, while the player wants it.
            let murchat_handle = tauri_app.handle().clone();
            launcher::murchat::start(move || {
                let _ = murchat_handle.emit("launcher://changed", ());
            });
            // F10's files of every mode in step, and the window told at once of a change.
            let sync_handle = tauri_app.handle().clone();
            launcher::f10_sync::start(move || {
                let _ = sync_handle.emit("launcher://changed", ());
            });
            tauri_app.manage(Shared {
                app: Mutex::new(app),
                written: Mutex::new(String::new()),
            });
            if let Some(window) = tauri_app.get_webview_window("main") {
                glass(&window);
                // A failed process of WebView2: the page loaded again, the window made again,
                // another runtime tried (webview_guard.rs).
                webview_guard::watch(&window);
            }
            // The launcher looks for updates of installed projects on its own, every few minutes.
            let handle = tauri_app.handle().clone();
            std::thread::spawn(move || loop {
                std::thread::sleep(std::time::Duration::from_secs(60));
                let state = handle.state::<Shared>();
                let mut app = state.app.lock().unwrap();
                let ctx = app.ctx.clone();
                app.auto_check(&ctx);
            });
            Ok(())
        })
        .invoke_handler(tauri::generate_handler![
            snapshot,
            act,
            log,
            project_update_notes
        ])
        .build(context())
        .expect("LinkoArts Launcher could not start")
        .run(|_app, event| {
            // The window made again after WebView2's browser ended: the app is not ended for
            // having no window for that moment.
            if let tauri::RunEvent::ExitRequested {
                api, code: None, ..
            } = event
            {
                if webview_guard::remaking() {
                    api.prevent_exit();
                }
            }
        });
}

/// The app's context. A test launcher (`testbuild`) has an identifier of its own, so its WebView2
/// data (the window's localStorage) and its window's place (`.window-state.json`), which Tauri keeps
/// under the identifier in the system's folders, are apart from the player's own launcher's (a
/// test exe of 15 Dec 2026 shared both). A release keeps its identifier.
fn context() -> tauri::Context<tauri::Wry> {
    let mut context = tauri::generate_context!();
    if cfg!(feature = "testbuild") {
        let identifier = test_identifier(&context.config().identifier);
        context.config_mut().identifier = identifier;
    }
    // The online launcher is another program: its own WebView2 data and window place, its own
    // name on the window. (The single-player one keeps those of the launcher it took over.)
    if !brand::SP {
        let identifier = format!("{}-online", context.config().identifier);
        context.config_mut().identifier = identifier;
        for window in &mut context.config_mut().app.windows {
            window.title = brand::NAME.to_owned();
        }
    }
    context
}

/// The test launcher's identifier beside the release's.
fn test_identifier(release: &str) -> String {
    format!("{release}-test")
}

/// Why `--fix` may not run now, or `Ok` when it may: AI agent access must be on in
/// settings.json, and no other LinkoArts-Launcher.exe (the window) may be running.
fn fix_allowed() -> Result<(), String> {
    let text = std::fs::read_to_string(settings_store::file()).unwrap_or_default();
    let settings: serde_json::Value =
        serde_json::from_str(&text).unwrap_or(serde_json::Value::Null);
    if settings.get("agent_access") != Some(&serde_json::Value::Bool(true)) {
        return Err("AI agent access is off. Ask the player to turn on 'AI agent access' in LinkoArts Launcher Settings. Nothing was changed.".into());
    }
    if other_launcher_running()? {
        return Err(
            "LinkoArts Launcher is running. Close it first: Fix may need the files it holds."
                .into(),
        );
    }
    Ok(())
}

/// The macOS application menu: App (about, services, hide, quit), Edit
/// (undo, redo, cut, copy, paste, select all) and Window (minimise, zoom,
/// close). Without it, the standard keyboard shortcuts do nothing.
#[cfg(target_os = "macos")]
fn install_macos_menu(app: &tauri::AppHandle) -> tauri::Result<()> {
    use tauri::menu::{AboutMetadata, Menu, PredefinedMenuItem, Submenu};

    let name = brand::NAME;
    let app_menu = Submenu::with_items(
        app,
        name,
        true,
        &[
            &PredefinedMenuItem::about(
                app,
                Some(&format!("About {name}")),
                Some(AboutMetadata::default()),
            )?,
            &PredefinedMenuItem::separator(app)?,
            &PredefinedMenuItem::services(app, None)?,
            &PredefinedMenuItem::separator(app)?,
            &PredefinedMenuItem::hide(app, Some(&format!("Hide {name}")))?,
            &PredefinedMenuItem::hide_others(app, None)?,
            &PredefinedMenuItem::show_all(app, None)?,
            &PredefinedMenuItem::separator(app)?,
            &PredefinedMenuItem::quit(app, Some(&format!("Quit {name}")))?,
        ],
    )?;
    let edit = Submenu::with_items(
        app,
        "Edit",
        true,
        &[
            &PredefinedMenuItem::undo(app, None)?,
            &PredefinedMenuItem::redo(app, None)?,
            &PredefinedMenuItem::separator(app)?,
            &PredefinedMenuItem::cut(app, None)?,
            &PredefinedMenuItem::copy(app, None)?,
            &PredefinedMenuItem::paste(app, None)?,
            &PredefinedMenuItem::select_all(app, None)?,
        ],
    )?;
    let window = Submenu::with_items(
        app,
        "Window",
        true,
        &[
            &PredefinedMenuItem::minimize(app, None)?,
            &PredefinedMenuItem::maximize(app, Some("Zoom"))?,
            &PredefinedMenuItem::separator(app)?,
            &PredefinedMenuItem::close_window(app, None)?,
        ],
    )?;
    let menu = Menu::with_items(app, &[&app_menu, &edit, &window])?;
    app.set_menu(menu)?;
    Ok(())
}

/// Whether another launcher runs besides this process (tasklist on Windows, ps on macOS,
/// /proc on Linux).
/// A `--dump-snapshot` run is a check, not a window, so it never counts as one.
fn other_launcher_running() -> Result<bool, String> {
    if std::env::args().any(|a| a == "--dump-snapshot" || a == "--print-launch") {
        return Ok(false);
    }
    platform::other_launcher_running(std::process::id())
}

/// The system's own glass behind the window: Mica on Windows 11 (Acrylic on
/// Windows 10), the sidebar material on macOS. The UI keeps its own dark
/// ground where none is available.
fn glass(window: &tauri::WebviewWindow) {
    #[cfg(windows)]
    {
        if window_vibrancy::apply_mica(window, Some(true)).is_err() {
            let _ = window_vibrancy::apply_acrylic(window, Some((12, 10, 18, 200)));
        }
    }
    #[cfg(target_os = "macos")]
    {
        let _ = window_vibrancy::apply_vibrancy(
            window,
            window_vibrancy::NSVisualEffectMaterial::HudWindow,
            None,
            Some(12.0),
        );
    }
    let _ = window;
}

#[cfg(test)]
mod context_tests {
    #[test]
    fn a_test_launcher_keeps_its_window_data_apart_and_a_release_keeps_its_own() {
        let conf: serde_json::Value =
            serde_json::from_str(include_str!("../tauri.conf.json")).unwrap();
        let release = conf["identifier"].as_str().unwrap();
        assert_eq!(release, "io.github.linkoovosh.linkoarts-launcher");
        assert_eq!(
            super::test_identifier(release),
            "io.github.linkoovosh.linkoarts-launcher-test"
        );
    }
}
