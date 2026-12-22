//! The launcher itself, without a window: the project list, installs,
//! builds, Play, saves, the settings and the background job. The window
//! (src/main.rs and the web UI in ../src) asks it for a snapshot and sends
//! it actions (src/commands.rs); it says when something changed through
//! [`Ctx`].
//!
//! No game files are included or downloaded: the player supplies their own.

use crate::notify::Ctx;
use crate::{
    brand, build_activity, build_zip, diagnose, fullscreen, job_log, patches, previous,
    rust_project, saves, script_preset, tools, updater,
};
use serde::{Deserialize, Serialize};
use std::io::{BufRead, BufReader};
use std::path::{Component, Path, PathBuf};
use std::process::{Command, Stdio};
use std::sync::{Arc, Mutex};
use std::time::Instant;

pub(crate) mod accounts;
mod actions;
pub(crate) mod cleanup;
pub(crate) mod crash;
pub(crate) mod f10_sync;
mod first_run;
pub(crate) mod host;
pub(crate) mod keymap;
pub(crate) mod linko;
pub(crate) mod linko_menu;
pub(crate) mod linko_profile;
pub(crate) mod linko_share;
pub(crate) mod linkomods;
mod mgv;
pub(crate) mod mod_log;
pub(crate) mod mods;
pub(crate) mod murchat;
pub(crate) mod murchat_web;
pub(crate) mod online;
#[cfg(all(test, windows))]
mod parallel_install_tests;
pub(crate) mod portwatch;
mod presets;
mod ready;
mod removed_base;
mod reported;
pub(crate) mod rp_pack;
pub(crate) mod solo;
pub(crate) mod vicemon_guard;
mod view;

pub(crate) use actions::{Action, Outcome};
pub(crate) use view::{LogView, Snapshot};

pub(crate) const EXE_NAME: &str = "game_scarlett_master.exe";
/// What a game folder must hold: the executable, its config and the main archives.
const REQUIRED: &[&str] = &[
    EXE_NAME,
    "MicrosoftGame.Config",
    "common.rpf",
    "data.rpf",
    "levels.rpf",
    "script.rpf",
    "shaders.rpf",
    "textures.rpf",
];

/// The game's versions LinkoArts build was made and checked on (its `MicrosoftGame.Config`
/// `Identity Version`; larp knows Series X 1.0.2.1 by its exe). Another one is said before Play:
/// it stops at the start with "bytes at 0x… expected" (crash kind `game_version`).
pub(crate) const GAME_VERSIONS: &[&str] = &["1.0.2.1"];

/// The game's version as its `MicrosoftGame.Config` names it (`<Identity … Version="1.0.2.1"/>`).
fn game_version(dir: &Path) -> Option<String> {
    version_in_config(&std::fs::read_to_string(dir.join("MicrosoftGame.Config")).ok()?)
}

fn version_in_config(text: &str) -> Option<String> {
    let identity = &text[text.find("<Identity")?..];
    let identity = &identity[..identity.find('>')?];
    let rest = &identity[identity.find("Version=\"")? + "Version=\"".len()..];
    let version = &rest[..rest.find('"')?];
    (!version.is_empty() && version.len() <= 32).then(|| version.to_owned())
}

/// What VIPortLive's list says about a project beyond the play data: its id (its page is
/// viportlive.com/projects/<id>), whether it was taken down (and why), its tier and activity.
#[derive(Clone, Debug, Default, Serialize, Deserialize)]
pub(crate) struct Listing {
    pub id: Option<String>,
    pub nuked: Option<String>,
    pub tier: Option<String>,
    pub stars: Option<u64>,
    pub commits7d: Option<u64>,
}

/// A project the player can pick.
#[derive(Clone, Debug, Serialize, Deserialize)]
pub(crate) struct Project {
    #[serde(default)]
    pub listing: Listing,
    name: String,
    /// `owner/name` on GitHub.
    repo: String,
    branch: Option<String>,
    gpu: Vec<String>,
    fps: Option<f64>,
    render: Option<f64>,
    verified: bool,
    summary: String,
    custom: bool,
    /// A build already on this PC (not downloaded or built by the launcher).
    #[serde(default)]
    local_exe: Option<String>,
    #[serde(default)]
    archive_exe: Option<PathBuf>,
    /// What works, from the tracker.
    #[serde(default)]
    highlights: Vec<String>,
    /// What still stops it, from the tracker.
    #[serde(default)]
    blockers: Vec<String>,
}

impl Project {
    fn is_git(&self) -> bool {
        self.local_exe.is_none() && self.archive_exe.is_none()
    }

    /// A source tree imported from a ZIP: built in its folder, with no git remote.
    fn is_source_archive(&self) -> bool {
        self.repo.starts_with("archive://") && self.is_git()
    }

    fn archive_program(&self) -> Option<PathBuf> {
        self.archive_exe
            .as_ref()
            .map(|exe| repo_dir(&self.repo).join(exe))
    }

    fn runs_standalone(&self) -> bool {
        self.archive_exe
            .as_deref()
            .is_some_and(|exe| !build_zip::is_victory(exe))
            || rust_install(&self.repo).is_some_and(|install| !install.victory)
    }

    fn web_url(&self) -> String {
        if self.repo.contains("://") {
            self.repo.clone()
        } else {
            format!("https://github.com/{}", linko::on_github(&self.repo))
        }
    }

    fn clone_url(&self) -> String {
        if self.repo.contains("://") {
            self.repo.clone()
        } else {
            format!("https://github.com/{}.git", linko::on_github(&self.repo))
        }
    }
}

/// What is kept between runs.
#[derive(Default, Serialize, Deserialize)]
#[serde(default)]
pub(crate) struct Saved {
    game_dir: String,
    /// Optional HTTP proxy for network access, applied when the launcher starts.
    proxy_url: String,
    /// "8 GB graphics card fix": smaller textures and a grey stand-in for missing ones.
    fix_8gb: bool,
    /// "Brighter shadows": a constant ambient light where ray tracing does not run.
    bright_shadows: bool,
    /// Whether the defaults above were set once.
    defaults_set: bool,
    /// The FSR upscaler DLL the player chose (Settings › Graphics), for the title's FidelityFX path.
    fsr_dll: Option<String>,
    /// Windows builds on a Mac: the compatibility runner and MetalFX (runner.rs).
    mac_runner: crate::runner::Choice,
    /// Play in borderless fullscreen (off: a normal window). Off by default.
    fullscreen: bool,
    /// Default output resolution for projects without their own graphics settings.
    output: OutputResolution,
    /// Default memory saver for projects without their own graphics settings.
    memory: MemorySaver,
    /// Where projects are downloaded and built (empty: the default folder).
    install_dir: String,
    /// Where the shader and pipeline caches go, one folder per build (empty: `<install folder>\cache`).
    cache_dir: String,
    /// The launcher leaves old shader caches alone (false, the default: it clears them by itself
    /// once a day, `storage::clear_stale`).
    #[serde(default)]
    keep_old_caches: bool,
    /// One saves folder every build plays from (empty: each build its own, `<install folder>\data\<build>`).
    saves_dir: String,
    /// Updates put off with "Later": (repo, the new version's commit).
    later: Vec<(String, String)>,
    /// The branch a git project is built from when the player chose one (repo, branch).
    /// Without one, the project's own branch from the feed is used.
    branches: Vec<(String, String)>,
    selected: Option<String>,
    custom: Vec<Project>,
    /// Installed projects as the list last had them, kept after VIPortLive drops or takes them down.
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    kept: Vec<Project>,
    series_s: bool,
    render_scale: f32,
    extra_env: String,
    gpu_filter: usize,
    /// Show the projects VIPortLive took down. Off: hidden; on: listed, and they open VIPortLive's page.
    show_nuked: bool,
    /// The list's order: catalog, name, reported FPS, stars, recent commits, personal FPS.
    list_sort: usize,
    /// Which projects to list: 0 all, 1 tracked, 2 watchlist.
    list_tier: usize,
    /// The player's PC, where it differs from what the launcher found (advanced "By PC spec"): GB.
    spec_ram_gb: Option<f64>,
    spec_vram_gb: Option<f64>,
    /// Translate the shaders into the cache (`victory translate --cache`) before each Play.
    warm_before_play: bool,
    /// With the warm-up, also build the GPU pipelines (`--pipelines`; can take hours).
    warm_pipelines: bool,
    /// Extra arguments for `victory run`; the game's own go after `--`.
    launch_args: String,
    project_launch: std::collections::BTreeMap<String, ProjectLaunch>,
    launch_presets: Vec<LaunchPreset>,
    play_stats: crate::play_stats::History,
    include_exact_60_fps: bool,
    /// The version of the legal notice the player agreed to (0: not yet).
    notice_accepted: u32,
    /// Skip the warning shown before an update replaces a build (off: it is shown).
    skip_update_warning: bool,
    save_protection: bool,
    /// Let AI agents read logs and, when the player confirms each step, apply patches. Off by default.
    agent_access: bool,
    /// Keyboard keys drive the game's controller controls (controller_keys.rs). Off by default.
    controller_keys_on: bool,
    /// The key the player chose for a controller control, by control id; absent: the layer's own.
    controller_key_bindings: std::collections::BTreeMap<String, u16>,
    /// Ids of the responsibility warnings the player accepted ("import-repo", "agent-access", "agent-patch").
    acknowledged: Vec<String>,
    /// Projects (repo) the player said they trust before their first install: the launcher
    /// builds and runs their code, and does not vouch for it.
    #[serde(skip_serializing_if = "Vec::is_empty")]
    trusted: Vec<String>,
    /// The window's language as a tag ("en", "ru"); none: the system's.
    pub(crate) language: Option<String>,
    /// How LinkoArts build is started: DLSS, frame generation and the build's other switches.
    linko_mode: linko::Mode,
    /// LinkoArts build's keys the player moved, by control (controller_keys.rs
    /// `LINKO_CONTROLS`); absent: the build's own. Used only while its runner is in front.
    linko_keys: std::collections::BTreeMap<String, u16>,
}

impl Saved {
    /// The saved proxy, which `main` sets for the whole process before any thread starts.
    pub(crate) fn proxy_url(&self) -> &str {
        &self.proxy_url
    }

    /// The folders the player chose (install, cache, saves, game), for
    /// [`crate::report::private_text`]: none of them leaves the PC.
    pub(crate) fn chosen_dirs(&self) -> Vec<String> {
        vec![
            self.install_dir.clone(),
            self.cache_dir.clone(),
            self.saves_dir.clone(),
            self.game_dir.clone(),
        ]
    }
}

/// The legal notice's version: raised when its text changes in a way that needs a new yes.
pub(crate) const NOTICE_VERSION: u32 = 3;

#[derive(Clone, Serialize, Deserialize)]
pub(crate) struct LaunchPreset {
    name: String,
    args: String,
    switches: Option<String>,
    #[serde(default)]
    script_options: Option<script_preset::Options>,
    #[serde(default, skip_serializing_if = "Vec::is_empty")]
    projects: Vec<String>,
    #[serde(default, skip_serializing_if = "Option::is_none")]
    repo_script: Option<String>,
}

impl LaunchPreset {
    fn apply(&self, launch: &mut ProjectLaunch) {
        launch.args = Some(self.args.clone());
        if let Some(switches) = &self.switches {
            launch.switches = Some(switches.clone());
            launch.script_options = self.script_options;
        }
    }
}

#[derive(Default, Serialize, Deserialize)]
#[serde(default)]
pub(crate) struct ProjectLaunch {
    args: Option<String>,
    switches: Option<String>,
    script_options: Option<script_preset::Options>,
    selected_preset: Option<String>,
    preset_choice_confirmed: bool,
    /// Records a custom script accepted by an earlier build.
    confirmed_repo_script: Option<String>,
    graphics: Option<GraphicsSettings>,
    notes: String,
    /// Keep the game's own F1 settings for resolution, render scale and upscaler: the
    /// launcher then does not send those settings on each start (they would overwrite F1).
    #[serde(default)]
    keep_game_settings: bool,
    /// Add-ons turned on for this project, with what turning them off puts back (addons.rs).
    #[serde(default, skip_serializing_if = "std::collections::BTreeMap::is_empty")]
    addons: std::collections::BTreeMap<String, crate::addons::Applied>,
}

impl ProjectLaunch {
    fn has_confirmed_preset(&self) -> bool {
        self.preset_choice_confirmed
            || self.selected_preset.is_some()
            || self.confirmed_repo_script.is_some()
    }
}

#[derive(Clone, Copy, PartialEq, Serialize, Deserialize)]
pub(crate) struct GraphicsSettings {
    series_s: bool,
    render_scale: f32,
    fix_8gb: bool,
    bright_shadows: bool,
    fullscreen: bool,
    #[serde(default)]
    output: OutputResolution,
    #[serde(default)]
    memory: MemorySaver,
}

/// How hard the game is asked to give memory back (after VIctory-LITE's low-memory launcher by
/// vix0e0e, GPL-3.0, as KLBF Lab's "Memory Light" carries it). Each switch is set under both names
/// a fork may read it by: `VICTORY_` (VIctory-LITE and the forks with its code) and `KLBF_`
/// (KLBF Lab's port). A fork without them ignores them.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, PartialOrd, Ord, Serialize, Deserialize)]
pub(crate) enum MemorySaver {
    #[default]
    Normal,
    /// For 16 GB of RAM: idle memory given back sooner. Mostly against out-of-memory crashes.
    Light,
    /// For 8 GB of video memory too: also fewer slots and smaller texture uploads, and textures
    /// capped at 512 pixels (a softer picture).
    VeryLight,
}

impl MemorySaver {
    /// The switches, without a prefix ([`Self::lines`] adds both).
    fn switches(self) -> &'static [(&'static str, &'static str)] {
        // LITE's POOL_BLOCK_MB=4 is left out: KLBF Lab found Light crashing with it at the first
        // uploads on an RX 9070 XT.
        const LIGHT: &[(&str, &str)] = &[
            ("LIBRARY_IDLE_MS", "15000"),
            ("SNAPSHOT_POOL_MB", "128"),
            ("EXACT_TRIM", "1"),
            ("DSTORAGE_RAM_ACCOUNTING", "1"),
            ("SCRATCH_SPARE_MB", "32"),
            ("POOL_IDLE_BLOCKS", "2"),
            ("STAGING_SPARES", "2"),
            ("STAGING_PACK", "1"),
            ("TILE_IDLE_RELEASE", "1"),
            ("WINDOW_IDLE_MS", "2500"),
            ("SEND_SPARE_MB", "32"),
        ];
        const VERY_LIGHT: &[(&str, &str)] = &[
            ("LIBRARY_IDLE_MS", "15000"),
            ("SNAPSHOT_POOL_MB", "128"),
            ("EXACT_TRIM", "1"),
            ("DSTORAGE_RAM_ACCOUNTING", "1"),
            ("SCRATCH_SPARE_MB", "32"),
            ("POOL_IDLE_BLOCKS", "2"),
            ("STAGING_SPARES", "2"),
            ("STAGING_PACK", "1"),
            ("TILE_IDLE_RELEASE", "1"),
            ("WINDOW_IDLE_MS", "1500"),
            ("SEND_SPARE_MB", "16"),
            ("DYNAMIC_SLOTS", "262144"),
            ("TEXTURE_STAGE_MB", "64"),
            ("CARD_BUFFERS_MB", "128"),
            ("TEXTURE_MAX_DIM", "512"),
            ("TEXTURE_MAX_DIM_AUX", "256"),
            ("TEXTURE_PRESSURE_CAP", "1"),
        ];
        match self {
            Self::Normal => &[],
            Self::Light => LIGHT,
            Self::VeryLight => VERY_LIGHT,
        }
    }

    /// The switches as Launch options lines, each under both prefixes.
    fn lines(self) -> String {
        self.switches()
            .iter()
            .flat_map(|(name, value)| {
                crate::script_preset::SWITCH_PREFIXES
                    .iter()
                    .map(move |prefix| format!("\n{prefix}{name}={value}"))
            })
            .collect()
    }
}

#[derive(Clone, Copy, Debug, Default, PartialEq, Serialize, Deserialize)]
pub(crate) enum OutputResolution {
    #[default]
    Default,
    P720,
    P936,
    P1080,
    P1440,
    P2160,
    /// 16:9 at the main display's height, no wider than it: the whole height used, no stretching
    /// (5120x1440 gives 2560x1440). 1920x1080 when the display is not known.
    Screen,
}

impl OutputResolution {
    fn dimensions(self) -> Option<String> {
        match self {
            Self::Default => None,
            Self::P720 => Some("1280x720".into()),
            Self::P936 => Some("1664x936".into()),
            Self::P1080 => Some("1920x1080".into()),
            Self::P1440 => Some("2560x1440".into()),
            Self::P2160 => Some("3840x2160".into()),
            Self::Screen => {
                let (width, height) = screen_16_9(crate::platform::primary_screen());
                Some(format!("{width}x{height}"))
            }
        }
    }

    /// The output's height in pixels, `None` for the game's own.
    fn height(self) -> Option<u32> {
        let size = self.dimensions()?;
        size.split_once('x')?.1.parse().ok()
    }
}

/// A 16:9 size at the screen's height, no wider than the screen (KLBF Lab's choice for its
/// presets): 2560x1080 gives 1920x1080, 1920x1200 gives 1920x1080. No screen: 1920x1080.
fn screen_16_9(screen: Option<(u32, u32)>) -> (u32, u32) {
    let Some((width, height)) = screen.filter(|(w, h)| *w > 0 && *h > 0) else {
        return (1920, 1080);
    };
    let mut out = ((height as f64 * 16.0 / 9.0).round() as u32, height);
    if out.0 > width {
        out = (width, (width as f64 * 9.0 / 16.0).round() as u32);
    }
    // Even sizes: some upscalers refuse odd ones.
    (out.0 & !1, out.1 & !1)
}

#[cfg(test)]
#[test]
fn a_report_takes_the_last_start_only_even_after_the_log_dropped_lines() {
    let mut j = Job {
        log: (0..10).map(|i| format!("first {i}")).collect(),
        ..Job::default()
    };
    j.run_start = j.omitted_log_lines + j.log.len();
    j.log.extend((0..5).map(|i| format!("second {i}")));
    assert_eq!(this_run(&j).first().map(String::as_str), Some("second 0"));
    assert_eq!(this_run(&j).len(), 5);
    // The log dropped its oldest lines meanwhile: still this start's from where it began.
    j.log.drain(..3);
    j.omitted_log_lines += 3;
    assert_eq!(this_run(&j).len(), 5);
    // Dropped past the start: what is left of it.
    j.log.drain(..9);
    j.omitted_log_lines += 9;
    assert_eq!(this_run(&j).len(), 3);
}

#[cfg(test)]
#[test]
fn screen_output_fits_the_screen_height_at_16_9() {
    assert_eq!(screen_16_9(Some((1920, 1080))), (1920, 1080));
    assert_eq!(screen_16_9(Some((5120, 1440))), (2560, 1440));
    assert_eq!(screen_16_9(Some((3440, 1440))), (2560, 1440));
    assert_eq!(screen_16_9(Some((1920, 1200))), (1920, 1080));
    assert_eq!(screen_16_9(Some((1366, 768))), (1364, 768));
    assert_eq!(screen_16_9(None), (1920, 1080));
}

#[cfg(test)]
#[test]
fn the_memory_saver_sets_each_switch_under_both_names() {
    assert!(MemorySaver::Normal.lines().is_empty());
    let light = MemorySaver::Light.lines();
    assert!(light.contains("\nVICTORY_EXACT_TRIM=1") && light.contains("\nKLBF_EXACT_TRIM=1"));
    assert!(!light.contains("POOL_BLOCK_MB"));
    assert!(!light.contains("TEXTURE_MAX_DIM"));
    let very = MemorySaver::VeryLight.lines();
    assert!(
        very.contains("\nVICTORY_TEXTURE_MAX_DIM=512")
            && very.contains("\nKLBF_WINDOW_IDLE_MS=1500")
    );
    assert!(MemorySaver::Light < MemorySaver::VeryLight);
}

impl Saved {
    fn default_graphics(&self) -> GraphicsSettings {
        GraphicsSettings {
            series_s: self.series_s,
            render_scale: self.render_scale,
            fix_8gb: self.fix_8gb,
            bright_shadows: self.bright_shadows,
            fullscreen: self.fullscreen,
            output: self.output,
            memory: self.memory,
        }
    }

    fn set_default_graphics(&mut self, graphics: GraphicsSettings) {
        self.series_s = graphics.series_s;
        self.render_scale = graphics.render_scale;
        self.fix_8gb = graphics.fix_8gb;
        self.bright_shadows = graphics.bright_shadows;
        self.fullscreen = graphics.fullscreen;
        self.output = graphics.output;
        self.memory = graphics.memory;
    }

    fn graphics_for(&self, repo: &str) -> GraphicsSettings {
        self.project_launch
            .get(&project_key(repo))
            .and_then(|project| project.graphics)
            .unwrap_or_else(|| self.default_graphics())
    }

    fn launch_overrides(&self, repo: &str) -> (Vec<String>, String) {
        let graphics = self.graphics_for(repo);
        let project = self.project_launch.get(&project_key(repo));
        let args = project
            .and_then(|p| p.args.as_deref())
            .unwrap_or(&self.launch_args);
        let switches = project.and_then(|p| p.switches.as_deref());
        // LinkoArts build brings its own measured settings: the launcher's general graphics
        // fixes are not added to them, only the player's own lines.
        if linko::is(repo) {
            return (split_args(args), switches.unwrap_or_default().to_owned());
        }
        let mut extra = switches.map_or_else(|| self.extra_env.clone(), |_| String::new());
        if graphics.fix_8gb {
            extra.push_str("\nVICTORY_TEXTURE_DROP_MIPS=2\nVICTORY_NULL_COLOR=grey");
        }
        if graphics.bright_shadows {
            extra.push_str("\nVICTORY_AMBIENT=0.6");
        }
        extra.push_str(&graphics.memory.lines());
        if let Some(switches) = switches {
            extra.push('\n');
            extra.push_str(switches);
        }
        (split_args(args), extra)
    }
}

#[cfg(test)]
#[test]
fn default_graphics_round_trip_and_respect_project_overrides() {
    // Settings written by older versions have no output field.
    let mut saved: Saved = serde_json::from_str(r#"{"fullscreen":true}"#).unwrap();
    assert_eq!(saved.default_graphics().output, OutputResolution::Default);
    assert!(saved.default_graphics().fullscreen);
    let mut graphics = saved.default_graphics();
    graphics.series_s = true;
    graphics.render_scale = 0.75;
    graphics.fix_8gb = true;
    graphics.bright_shadows = true;
    graphics.fullscreen = false;

    let mut local = graphics;
    local.output = OutputResolution::P720;
    saved.project_launch.insert(
        "owner/custom".into(),
        ProjectLaunch {
            graphics: Some(local),
            ..ProjectLaunch::default()
        },
    );

    for output in [
        OutputResolution::P720,
        OutputResolution::P936,
        OutputResolution::P1080,
        OutputResolution::P1440,
        OutputResolution::P2160,
        OutputResolution::Default,
    ] {
        graphics.output = output;
        saved.set_default_graphics(graphics);
        assert!(saved.default_graphics() == graphics);
        let json = serde_json::to_string(&saved).unwrap();
        saved = serde_json::from_str(&json).unwrap();
        assert!(saved.default_graphics() == graphics);
        assert!(saved.graphics_for("owner/inherited") == graphics);
        assert!(saved.graphics_for("Owner/Custom") == local);
    }

    saved
        .project_launch
        .get_mut("owner/custom")
        .unwrap()
        .graphics = None;
    assert!(saved.graphics_for("owner/custom") == graphics);
}

#[cfg(test)]
#[test]
fn the_game_program_must_start_like_a_windows_program() {
    let root = std::env::temp_dir().join(format!("vl-game-magic-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    std::fs::create_dir_all(&root).unwrap();
    assert!(
        game_program_problem(&root).is_none(),
        "a missing file is not this check's"
    );
    std::fs::write(root.join(EXE_NAME), b"PKzip archive").unwrap();
    let problem = game_program_problem(&root).expect("a zip under the game's name");
    assert!(problem.contains("not a Windows program"));
    std::fs::write(root.join(EXE_NAME), b"MZ\x90\x00").unwrap();
    assert!(game_program_problem(&root).is_none());
    std::fs::remove_dir_all(root).unwrap();
}

#[cfg(test)]
#[test]
fn keeping_the_game_settings_leaves_the_render_variables_unset() {
    let root = std::env::temp_dir().join(format!("vl-keep-f1-{}", std::process::id()));
    let mut launch = test_launch(root.clone());
    launch.series_s = true;
    launch.output = OutputResolution::P1080;
    let project = test_project();
    let names = |launch: &Launch| {
        let mut c = Command::new("victory");
        victory_env(&mut c, &project, launch);
        c.get_envs()
            .map(|(key, _)| key.to_string_lossy().into_owned())
            .collect::<Vec<_>>()
    };
    assert!(names(&launch)
        .iter()
        .any(|key| key == "VICTORY_RENDER_SCALE"));
    launch.keep_game_settings = true;
    let kept = names(&launch);
    assert!(!kept.iter().any(|key| key == "VICTORY_RENDER_SCALE"
        || key == "VICTORY_OUTPUT"
        || key == "VICTORY_OWN_UPSCALER"));
}

#[cfg(test)]
#[test]
fn a_repo_with_no_rust_source_says_so() {
    // A repo that ships only ready-made programs has no Cargo.toml to build.
    let root = std::env::temp_dir().join(format!("vl-no-cargo-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    std::fs::create_dir_all(&root).unwrap();
    std::fs::write(root.join("program.exe"), b"MZ").unwrap();
    let error = cargo_workspace(&root).unwrap_err();
    assert!(error.contains("no Rust source"), "{error}");
    std::fs::remove_dir_all(root).unwrap();
}

#[cfg(test)]
#[test]
fn a_chosen_branch_must_be_a_plain_git_branch_name() {
    for good in [
        "dev",
        "main",
        "feat/auto-vram",
        "release-1.2",
        "v2026.11.27",
    ] {
        assert!(valid_branch(good), "{good}");
    }
    for bad in [
        "", "-x", "a..b", "a//b", "/a", "a/", "a.lock", "a b", "a;rm", "a$b", "x.", "é",
    ] {
        assert!(!valid_branch(bad), "{bad}");
    }
}

#[cfg(test)]
#[test]
fn a_program_without_victory_symbols_is_not_a_victory_fork() {
    // RAZDA4A_XEN.exe exports D3D12SDKVersion and D3D12SDKPath and has a `run` command; a
    // program without them (or one that is not a program at all) is run as it always was.
    let root = std::env::temp_dir().join(format!("vl-fork-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    std::fs::create_dir_all(&root).unwrap();
    let plain = root.join("game.exe");
    std::fs::write(&plain, b"MZ\x90\x00 no symbols").unwrap();
    assert!(!is_victory_fork(&plain));
    let symbols = root.join("fork.exe");
    std::fs::write(&symbols, b"MZ\x90\x00D3D12SDKVersion\0D3D12SDKPath\0").unwrap();
    assert!(!is_victory_fork(&symbols));
    std::fs::remove_dir_all(root).unwrap();
}

#[cfg(test)]
#[test]
fn project_launch_overrides_are_independent_and_can_be_empty() {
    let mut saved = Saved {
        launch_args: "--strict".into(),
        extra_env: "VICTORY_GLOBAL=1".into(),
        ..Saved::default()
    };
    saved.project_launch.insert(
        "owner/test".into(),
        ProjectLaunch {
            args: Some(String::new()),
            switches: None,
            ..ProjectLaunch::default()
        },
    );
    assert_eq!(
        saved.launch_overrides("Owner/Test"),
        (Vec::new(), "VICTORY_GLOBAL=1".into())
    );
    saved.project_launch.get_mut("owner/test").unwrap().switches = Some("VICTORY_LOCAL=1".into());
    assert_eq!(
        saved.launch_overrides("owner/test"),
        (Vec::new(), "\nVICTORY_LOCAL=1".into())
    );
    assert_eq!(
        saved.launch_overrides("owner/other"),
        (vec!["--strict".into()], "VICTORY_GLOBAL=1".into())
    );
    let mut graphics = saved.default_graphics();
    graphics.series_s = true;
    graphics.render_scale = 0.5;
    graphics.fix_8gb = true;
    graphics.fullscreen = true;
    saved.project_launch.get_mut("owner/test").unwrap().graphics = Some(graphics);
    assert!(saved.graphics_for("Owner/Test").fullscreen);
    assert!(!saved.graphics_for("owner/other").fullscreen);
    assert!(saved
        .launch_overrides("owner/test")
        .1
        .contains("VICTORY_TEXTURE_DROP_MIPS=2"));
    assert!(!saved
        .launch_overrides("owner/other")
        .1
        .contains("VICTORY_TEXTURE_DROP_MIPS"));
}

/// Shared state of the background job (download, build, play).
#[derive(Default)]
pub(crate) struct Job {
    running: bool,
    play_stats: Option<crate::play_stats::History>,
    session: Option<crate::play_stats::Session>,
    generation: u64,
    /// The project the job works on.
    repo: Option<String>,
    stage: String,
    log: Vec<String>,
    omitted_log_lines: usize,
    /// The first lines of the game's output this start (its settings, card and budget), kept
    /// when the log drops its oldest lines: the session log for the developer needs them.
    run_head: Vec<String>,
    /// What this start plays at, for its reports: the start's variables, F10's settings and
    /// options, the key layout and the keys changed (`linko_share::report_lines`).
    run_settings: Vec<String>,
    /// This start's pipeline build, as its lines tell it (the window's bar of the first start).
    run_pipelines: linko::PipelineBuild,
    /// This start's speed, memory, warning and error lines over the whole run, thinned when
    /// many (murchat::keep_for_session): the job's log keeps its last 4000 lines, and a game
    /// log of 11 Dec (4 h 28 min) said nothing of its first three hours.
    run_kept: Vec<String>,
    /// This start's lines about NVIDIA's shader heap after its first ones (the game's question,
    /// the player's answer, how `nv-profile` went: murchat::keep_noted), for a crash report.
    run_noted: Vec<String>,
    /// Where this start's output begins in the job's log, counted with the lines already
    /// dropped (`omitted_log_lines`): the log holds every start since the launcher opened, and a
    /// report of 11 Dec mixed two games (the first one's play time in the second one's report).
    run_start: usize,
    imported_project: Option<Project>,
    removed_archive: Option<String>,
    import_error: Option<String>,
    failed: bool,
    /// The process running now, while the player may stop it (a warm-up).
    pid: Option<u32>,
    stoppable: bool,
    /// The player pressed Stop.
    stopped: bool,
    /// The program runs through a runner on a Mac (runner.rs), so Stop can end it in its bottle.
    through_runner: bool,
    /// The last job's output, for a finding that is fixed before the next Play.
    last_log: Vec<String>,
    /// LinkoArts build's last start that ended badly, until the player closes its advice.
    crash: Option<crash::Crash>,
    /// A game folder the fixer found: the window moves the setting to it.
    fixed_game_dir: Option<String>,
    /// Settings a fixer lowered, applied to the saved project on the next look.
    adjusted_graphics: Option<(String, GraphicsSettings)>,
    /// Switches a repo's own docs recommend: merged into the saved project on the next look.
    adjusted_switches: Option<(String, Vec<(String, String)>)>,
}

/// How a project is started, read from the settings when its job starts.
/// The warm-up and Play share it, so the warm-up fills the cache Play reads.
#[derive(Clone)]
struct Launch {
    save_protection: bool,
    game_dir: PathBuf,
    /// The player's FSR upscaler DLL, if one is set (see [`set_streamline_switches`]).
    fsr_dll: Option<PathBuf>,
    /// On a Mac through a runner with MetalFX on: the player's Streamline folder, for DLSS through MetalFX.
    metalfx: Option<PathBuf>,
    series_s: bool,
    scale: f32,
    output: OutputResolution,
    /// `VICTORY_*` lines: the player's switches and the graphics fixes.
    extra: String,
    use_script_defaults: bool,
    foxhound_preset: bool,
    keep_game_settings: bool,
    fullscreen: bool,
    warm_first: bool,
    pipelines: bool,
    args: Vec<String>,
    program_args: Vec<String>,
    /// The project's settings, so a fix can lower them and have them saved.
    graphics: GraphicsSettings,
    /// The first video card's maker, for the driver page.
    gpu_vendor: Option<&'static str>,
    /// What the PC is, for the advice conditions (known_problems.rs).
    hardware: crate::known_problems::Hardware,
    /// How LinkoArts build is started (linko.rs).
    linko: linko::Mode,
}

/// How long the game files are trusted before they are looked at again.
const FILES_RECHECK: std::time::Duration = std::time::Duration::from_secs(3);

/// The game files `victory translate --cache` reads shaders from (those that exist are passed).
const WARM_FILES: &[&str] = &[
    "shaders.rpf",
    EXE_NAME,
    "XboxBvhBuilder.dll",
    "amd_fidelityfx_upscaler_xbox.dll",
];

/// Launch arguments as the player typed them: split at spaces, "double quotes" keeping one together.
fn split_args(s: &str) -> Vec<String> {
    let (mut out, mut cur, mut quoted, mut any) = (Vec::new(), String::new(), false, false);
    for ch in s.chars() {
        match ch {
            '"' => {
                quoted = !quoted;
                any = true;
            }
            c if c.is_whitespace() && !quoted => {
                if any {
                    out.push(std::mem::take(&mut cur));
                    any = false;
                }
            }
            c => {
                cur.push(c);
                any = true;
            }
        }
    }
    if any {
        out.push(cur);
    }
    out
}

#[cfg(test)]
mod tests {
    use super::split_args;

    #[test]
    fn the_search_passes_over_a_folder_with_the_exe_alone() {
        let root = std::env::temp_dir().join(format!("linko-find-{}", std::process::id()));
        let lone = root.join("a-copy");
        let game = root.join("b-games").join("Game");
        std::fs::create_dir_all(&lone).unwrap();
        std::fs::create_dir_all(&game).unwrap();
        std::fs::write(lone.join(super::EXE_NAME), "x").unwrap();
        assert_eq!(super::find_game_in(&root, 3), None);
        // Every name there, every file empty: no game either.
        let empty = root.join("a-empty");
        std::fs::create_dir_all(&empty).unwrap();
        for name in super::REQUIRED {
            std::fs::write(empty.join(name), "").unwrap();
        }
        assert_eq!(super::find_game_in(&root, 3), None);
        for name in super::REQUIRED {
            std::fs::write(game.join(name), "x").unwrap();
        }
        assert_eq!(super::find_game_in(&root, 3), Some(game.clone()));
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn the_games_version_is_its_configs_identity() {
        let config = "<?xml version=\"1.0\"?>\n<Game configVersion=\"1\">\n  <Identity Name=\"RockstarGamesInc.28872443D20A7\" Publisher=\"CN=3164F9C2\" Version=\"1.0.2.1\" />\n</Game>";
        assert_eq!(super::version_in_config(config).as_deref(), Some("1.0.2.1"));
        assert!(super::GAME_VERSIONS.contains(&"1.0.2.1"));
        // The XML header's version is not the game's; no Identity, no version.
        assert_eq!(
            super::version_in_config("<?xml version=\"1.0\"?><Game/>"),
            None
        );
        assert_eq!(super::version_in_config("<Identity Name=\"x\" />"), None);
    }

    #[test]
    fn f1_menu_lines_are_the_switches_that_apply_at_the_next_play() {
        let text = "VICTORY_DLSS=1\nVICTORY_DLSS_MODE=quality\nnot a switch\nvictory_lower=1\nVICTORY_FRAMEGEN_X=2\n";
        assert_eq!(
            super::f1_menu_switches(text),
            vec![
                ("VICTORY_DLSS".to_string(), "1".to_string()),
                ("VICTORY_DLSS_MODE".to_string(), "quality".to_string()),
                ("VICTORY_FRAMEGEN_X".to_string(), "2".to_string()),
            ]
        );
    }

    #[test]
    fn rtx_generation_reads_the_card_name_as_neptune_does() {
        use super::rtx_generation;
        assert_eq!(rtx_generation("NVIDIA GeForce RTX 4060"), 40);
        assert_eq!(rtx_generation("NVIDIA GeForce RTX 5090"), 50);
        assert_eq!(rtx_generation("NVIDIA GeForce RTX 3050 Ti"), 30);
        assert_eq!(rtx_generation("NVIDIA GeForce GTX 1080"), 0);
        assert_eq!(rtx_generation("RTX 4060x"), 0);
        assert_eq!(rtx_generation("AMD Radeon RX 7900 XT"), 0);
    }

    #[test]
    fn streamline_switches_are_set_only_where_neptune_would_set_them() {
        use super::streamline_switches;
        let rtx40 = [(Some("nvidia"), "NVIDIA GeForce RTX 4060".to_string())];
        let menu = |text: &str| super::f1_menu_switches(text);
        let dir = std::env::temp_dir().join(format!("vl-streamline-test-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();

        // DLSS asked, NVIDIA's files not there: off, and the note names the missing file.
        let dlss = menu("VICTORY_DLSS=1\nVICTORY_DLSS_MODE=quality\n");
        let (env, notes) = streamline_switches(&dlss, "", &rtx40, true, true, false, &dir);
        assert!(env.is_empty());
        assert!(
            notes
                .iter()
                .any(|n| n.contains("sl.interposer.dll is not in")),
            "{notes:?}"
        );

        // With the files: DLSS on, with the menu's mode.
        let files = crate::streamline::needed(true, true);
        for file in &files {
            std::fs::write(dir.join(file), b"").unwrap();
        }
        crate::streamline::record_for_tests(&dir, &files);
        let (env, _) = streamline_switches(&dlss, "", &rtx40, true, true, false, &dir);
        assert!(env.contains(&("VICTORY_DLSS".to_string(), "1".to_string())));
        assert!(env.contains(&("VICTORY_DLSS_MODE".to_string(), "quality".to_string())));
        assert!(env.iter().any(|(name, _)| name == "VICTORY_STREAMLINE_DIR"));
        assert!(!env.iter().any(|(name, _)| name == "VICTORY_FRAMEGEN"));

        // Frame generation needs draw threads; without them it is off.
        let frames = menu("VICTORY_FRAMEGEN=1\nVICTORY_FRAMEGEN_X=3\n");
        let (env, notes) = streamline_switches(&frames, "", &rtx40, true, true, false, &dir);
        assert!(env.is_empty());
        assert!(
            notes.iter().any(|n| n.contains("Extra draw threads")),
            "{notes:?}"
        );

        // With draw threads, an RTX 40 card gets 2x (3x needs RTX 50).
        let (env, notes) =
            streamline_switches(&frames, "VICTORY_THIN=1", &rtx40, true, true, false, &dir);
        assert!(env.contains(&("VICTORY_FRAMEGEN".to_string(), "1".to_string())));
        assert!(env.contains(&("VICTORY_FRAMEGEN_X".to_string(), "2".to_string())));
        assert!(
            notes
                .iter()
                .any(|n| n.contains("more than 2x needs an RTX 50")),
            "{notes:?}"
        );

        // No NVIDIA card, or the player's own Launch options name the switches: nothing is set.
        let amd = [(Some("amd"), "AMD Radeon RX 7900 XT".to_string())];
        let (env, notes) = streamline_switches(&dlss, "", &amd, true, true, false, &dir);
        assert!(env.is_empty());
        assert!(
            notes.iter().any(|n| n.contains("no NVIDIA RTX card")),
            "{notes:?}"
        );
        let (env, _) =
            streamline_switches(&dlss, "VICTORY_DLSS=0", &rtx40, true, true, false, &dir);
        assert!(env.is_empty());

        // The menu's DLSS off and frame generation off: nothing to do, no note.
        let off = menu("VICTORY_DLSS=0\nVICTORY_FRAMEGEN=0\n");
        let (env, notes) = streamline_switches(&off, "", &rtx40, true, true, false, &dir);
        assert!(env.is_empty() && notes.is_empty());

        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn dlss_runs_through_metalfx_on_a_mac_with_the_players_own_files() {
        use super::streamline_switches;
        let apple = [(Some("apple"), "Apple M5 (Unified Memory)".to_string())];
        let menu = |text: &str| super::f1_menu_switches(text);
        let dir = std::env::temp_dir().join(format!("vl-metalfx-test-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let dlss = menu("VICTORY_DLSS=1\nVICTORY_DLSS_MODE=balanced\nVICTORY_FRAMEGEN=1\n");

        // Without MetalFX, a Mac gets nothing (NVIDIA's files are checked on Windows only).
        let (env, notes) = streamline_switches(&dlss, "", &apple, false, true, false, &dir);
        assert!(env.is_empty());
        assert!(
            notes.iter().any(|n| n.contains("checked on Windows only")),
            "{notes:?}"
        );

        // With MetalFX but an empty folder: off, and the note names the missing file.
        let (env, notes) = streamline_switches(&dlss, "", &apple, false, true, true, &dir);
        assert!(env.is_empty());
        assert!(notes.iter().any(|n| n.contains("is not in")), "{notes:?}");

        // With the files there (no record needed): DLSS on with the menu's mode; frame generation off.
        for file in crate::streamline::needed(false, true) {
            std::fs::write(dir.join(file), b"").unwrap();
        }
        let (env, notes) = streamline_switches(&dlss, "", &apple, false, true, true, &dir);
        assert!(env.contains(&("VICTORY_DLSS".to_string(), "1".to_string())));
        assert!(env.contains(&("VICTORY_DLSS_MODE".to_string(), "balanced".to_string())));
        assert!(!env.iter().any(|(name, _)| name == "VICTORY_FRAMEGEN"));
        assert!(
            notes
                .iter()
                .any(|n| n.contains("frame generation does not run through MetalFX")),
            "{notes:?}"
        );
        assert!(
            notes
                .iter()
                .any(|n| n.contains("through MetalFX, with the Streamline files")),
            "{notes:?}"
        );

        std::fs::remove_dir_all(&dir).ok();
    }

    #[test]
    fn launch_arguments_split_at_spaces_and_keep_quotes_together() {
        assert_eq!(split_args(""), Vec::<String>::new());
        assert_eq!(split_args("  --strict   "), ["--strict"]);
        assert_eq!(
            split_args("--strict -- -windowed"),
            ["--strict", "--", "-windowed"]
        );
        assert_eq!(
            split_args(r#"-- -name "two words" """#),
            ["--", "-name", "two words", ""]
        );
    }
}

/// The project list as the background fetch leaves it: not yet, or the list or why not.
type ProjectsSlot = Arc<Mutex<Option<Result<Vec<Project>, String>>>>;
/// The drive search: not started, running, or its result.
type FindingSlot = Arc<Mutex<Option<Option<Result<String, String>>>>>;

pub(crate) struct App {
    pub(crate) saved: Saved,
    pub(crate) updater: updater::Updater,
    /// "Get NVIDIA's files": the background download and its last status.
    pub(crate) streamline: crate::streamline::Shared,
    /// "Get AMD's FSR files": the background download and its last status (fidelityfx.rs).
    pub(crate) fidelityfx: crate::fidelityfx::Shared,
    projects: ProjectsSlot,
    pub(crate) job: Arc<Mutex<Job>>,
    builds: ProjectBuilds,
    next_generation: u64,
    files: Vec<(&'static str, bool)>,
    files_for: String,
    /// A new install folder waiting for "move the projects there?" (from, to).
    pub(crate) pending_move: Option<(PathBuf, PathBuf)>,
    /// The folder the files were checked in was empty.
    empty: bool,
    /// The chosen game's version (its `MicrosoftGame.Config`), when it names one.
    game_version: Option<String>,
    /// The game's drive is not connected (an external SSD that is unplugged).
    unplugged: bool,
    /// When the game files were last looked at.
    files_checked: Option<Instant>,
    /// Whether the kept installs were checked against the list that is loaded now.
    kept_synced: bool,
    /// The drive search: `None` idle, `Some(None)` searching, `Some(Some(r))` done.
    finding: FindingSlot,
    /// What is known about each project's install, by repo.
    repos: Arc<Mutex<std::collections::HashMap<String, RepoState>>>,
    /// When every installed project was last checked for updates.
    last_auto_check: Option<Instant>,
    /// When the old shader caches were last cleared by the launcher itself.
    last_cache_clean: Option<Instant>,
    started: Instant,
    /// Why the last drive search found no game.
    pub(crate) find_error: Option<String>,
    /// Says that something changed, so the window asks for a new snapshot.
    pub(crate) ctx: Ctx,
    /// Which projects are on disk, and when that was looked at.
    installed_cache: Mutex<std::collections::HashMap<String, (Instant, bool)>>,
    /// The memory each project's text reports, with a hash of that text: read again only when it changes.
    reported_cache: Mutex<std::collections::HashMap<String, (u64, reported::Reported)>>,
    /// The player's PC, once it was looked at (in the background at start).
    pub(crate) system: Arc<Mutex<Option<crate::system::SystemInfo>>>,
    /// The system's languages in order of preference, as the window reported them.
    pub(crate) system_languages: Vec<String>,
}

#[derive(Default)]
struct ProjectBuilds(std::collections::BTreeMap<String, Arc<Mutex<Job>>>);

impl ProjectBuilds {
    fn key(repo: &str) -> String {
        // Use the install folder identity, including Windows' case insensitivity.
        slug(repo).to_ascii_lowercase()
    }

    fn get(&self, repo: &str) -> Option<&Arc<Mutex<Job>>> {
        self.0.get(&Self::key(repo))
    }

    fn start(&mut self, repo: &str, generation: u64) -> Option<Arc<Mutex<Job>>> {
        if self
            .get(repo)
            .is_some_and(|job| job.lock().unwrap().running)
        {
            return None;
        }
        let job = Arc::new(Mutex::new(Job {
            running: true,
            generation,
            repo: Some(repo.to_owned()),
            ..Job::default()
        }));
        self.0.insert(Self::key(repo), job.clone());
        Some(job)
    }

    fn running(&self) -> usize {
        self.0
            .values()
            .filter(|job| job.lock().unwrap().running)
            .count()
    }
}

#[test]
fn parallel_builds_reserve_each_install_folder_and_keep_separate_logs() {
    let mut builds = ProjectBuilds::default();
    let first = builds.start("owner/example", 1).unwrap();
    let second = builds.start("owner/other", 2).unwrap();
    assert!(builds.start("Owner/EXAMPLE", 3).is_none());
    first.lock().unwrap().log.push("first".into());
    second.lock().unwrap().log.push("second".into());
    assert_eq!(builds.running(), 2);
    assert_eq!(
        builds.get("owner/example").unwrap().lock().unwrap().log,
        ["first"]
    );
    assert_eq!(
        builds.get("owner/other").unwrap().lock().unwrap().log,
        ["second"]
    );
    first.lock().unwrap().running = false;
    assert_eq!(builds.running(), 1);
    assert!(builds.start("owner/example", 3).is_some());
}

/// How often installed projects are checked for updates: every 15 minutes.
const AUTO_CHECK_SECS: f64 = 15.0 * 60.0;

/// A project's install on this PC and the newest version online.
#[derive(Clone, Default)]
pub(crate) struct RepoState {
    checking: bool,
    /// Built and ready to play.
    installed: bool,
    /// The commit the installed build was made from.
    built: Option<String>,
    /// The newest commit online (`None` while unknown or unreachable).
    remote: Option<String>,
    activity: Option<build_activity::BuildActivity>,
}

/// What the background job does.
#[derive(Clone, PartialEq)]
pub(crate) enum Kind {
    Install,
    Play(saves::LaunchSave),
    Uninstall,
    /// Shaders into the cache ahead of time, without playing.
    Warm,
    /// Known problems: fix and verify them without playing.
    Fix,
    /// The player's "Clear shader cache" (opt-in), through the same fix step as Fix.
    ClearCache,
    /// Swap the installed build with the previous one (previous.rs).
    Rollback,
}

/// Whether `name` is a branch a player may build: letters, digits and `._/-`, in git's
/// rules for branch names (no `..`, no empty parts, no leading `-`), checked before git sees it.
pub(crate) fn valid_branch(name: &str) -> bool {
    !name.is_empty()
        && name.len() <= 200
        && !name.starts_with(['-', '/'])
        && !name.ends_with(['/', '.'])
        && !name.ends_with(".lock")
        && !name.contains("..")
        && !name.contains("//")
        && name
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || b"._/-".contains(&byte))
}

fn project_key(repo: &str) -> String {
    if repo.contains("://") {
        repo.to_owned()
    } else {
        repo.to_ascii_lowercase()
    }
}

fn slug(repo: &str) -> String {
    if repo.contains("://") {
        let hash = ring::digest::digest(&ring::digest::SHA256, repo.as_bytes());
        let hex: String = hash.as_ref()[..16]
            .iter()
            .map(|byte| format!("{byte:02x}"))
            .collect();
        return format!("git-{hex}");
    }
    repo.replace('/', "_")
}

#[derive(Serialize, Deserialize)]
struct RustInstall {
    executable: Option<PathBuf>,
    /// The program is a VIctory build under its own name (`valhalla`): played as one.
    #[serde(default)]
    victory: bool,
}

fn rust_install_file(repo: &str) -> PathBuf {
    target_dir(repo).join("mandyhub-rust.json")
}

fn record_rust_install(repo: &str, install: &RustInstall) -> Result<(), String> {
    let marker = rust_install_file(repo);
    let temporary = marker.with_extension("tmp");
    let record = serde_json::to_vec(install).map_err(|error| error.to_string())?;
    std::fs::write(&temporary, record)
        .and_then(|_| std::fs::rename(&temporary, &marker))
        .map_err(|error| format!("Could not record the installed Rust project: {error}"))
}

fn rust_install(repo: &str) -> Option<RustInstall> {
    serde_json::from_slice(&std::fs::read(rust_install_file(repo)).ok()?).ok()
}

fn project_installed(repo: &str) -> bool {
    if linko::is(repo) {
        return linko::runner_exe().is_file();
    }
    match rust_install(repo) {
        Some(install) => install
            .executable
            .is_none_or(|exe| target_dir(repo).join(exe).is_file()),
        None => built_exe(repo).is_file(),
    }
}
fn repo_dir(repo: &str) -> PathBuf {
    workspace().join("repos").join(slug(repo))
}
fn target_dir(repo: &str) -> PathBuf {
    workspace().join("target").join(slug(repo))
}
fn built_exe(repo: &str) -> PathBuf {
    if linko::is(repo) {
        return linko::runner_exe();
    }
    let dir = repo_dir(repo);
    let workspace = cargo_workspace(&dir).unwrap_or_else(|_| dir.clone());
    let target = target_dir(repo);
    let executable = victory_program(&target.join(detect_build_profile(&workspace)));
    let previous = victory_program(&target.join("release"));
    if workspace != dir && !executable.is_file() && previous.is_file() {
        return previous;
    }
    executable
}

/// The program a victory build leaves in `dir`: the native name (`victory`),
/// else the `.exe` a Windows build made, else the native name for the error.
fn victory_program(dir: &Path) -> PathBuf {
    let native = dir.join(crate::platform::exe_name("victory"));
    if native.is_file() {
        return native;
    }
    #[cfg(not(windows))]
    {
        let windows = dir.join("victory.exe");
        if windows.is_file() {
            return windows;
        }
    }
    native
}

/// Most projects build at the root. Some wrap a Cargo workspace one level down.
fn cargo_workspace(repo: &Path) -> Result<PathBuf, String> {
    if repo.join("Cargo.toml").is_file() {
        return Ok(repo.to_owned());
    }
    let entries = std::fs::read_dir(repo)
        .map_err(|error| format!("Could not inspect {}: {error}", repo.display()))?;
    let mut nested = Vec::new();
    let mut victory = Vec::new();
    for entry in entries {
        let entry =
            entry.map_err(|error| format!("Could not inspect {}: {error}", repo.display()))?;
        let path = entry.path();
        if entry.file_type().is_ok_and(|kind| kind.is_dir()) && path.join("Cargo.toml").is_file() {
            if path.join("apps/victory/Cargo.toml").is_file() {
                victory.push(path.clone());
            }
            nested.push(path);
        }
    }
    let candidates = if victory.is_empty() {
        &nested
    } else {
        &victory
    };
    match candidates.as_slice() {
        [workspace] => Ok(workspace.clone()),
        [] => Err(format!(
            "No Cargo.toml found at {} or one folder down. The launcher builds Rust source only. This repo has no Rust source, so it cannot be built here: it may ship ready-made programs instead. Ask its maker for the source.",
            repo.display()
        )),
        _ => Err(format!("Multiple nested Cargo projects found in {}. Put a workspace manifest at the repository root.", repo.display())),
    }
}

#[cfg(test)]
#[test]
fn finds_a_unique_nested_victory_workspace_and_prefers_the_root() {
    let root = std::env::temp_dir().join(format!("vilauncher-workspace-{}", std::process::id()));
    std::fs::create_dir(&root).unwrap();
    let nested = root.join("cool_fox");
    std::fs::create_dir_all(nested.join("apps/victory")).unwrap();
    std::fs::write(nested.join("Cargo.toml"), "[profile.diag]").unwrap();
    std::fs::write(nested.join("apps/victory/Cargo.toml"), "").unwrap();
    assert_eq!(cargo_workspace(&root).unwrap(), nested);
    assert_eq!(detect_build_profile(&nested), "release");
    let other = root.join("other");
    std::fs::create_dir_all(other.join("apps/victory")).unwrap();
    std::fs::write(other.join("Cargo.toml"), "").unwrap();
    std::fs::write(other.join("apps/victory/Cargo.toml"), "").unwrap();
    assert!(cargo_workspace(&root).is_err());
    std::fs::write(root.join("Cargo.toml"), "").unwrap();
    assert_eq!(cargo_workspace(&root).unwrap(), root);
    std::fs::remove_dir_all(root).unwrap();
}

fn documented_scarlet_script(root: &Path) -> Option<&'static str> {
    let readme = std::fs::read_to_string(root.join("README.md"))
        .ok()?
        .to_ascii_lowercase()
        .replace('/', "\\");
    if !readme
        .lines()
        .any(|line| line.trim() == "cargo build --release --bin victory")
    {
        return None;
    }
    ["scarlet-fps", "play-3070"].into_iter().find(|stem| {
        let argument = format!(".\\scripts\\{stem}.ps1");
        root.join("scripts").join(format!("{stem}.ps1")).is_file()
            && readme.lines().any(|line| {
                let mut words = line.split_whitespace();
                matches!(words.next(), Some("powershell" | "powershell.exe" | "pwsh"))
                    && words.any(|word| word.trim_matches(['"', '\'']) == argument)
            })
    })
}

/// Chooses the project's build profile, honoring a documented Scarlet release build.
fn detect_build_profile(repo_dir: &Path) -> &'static str {
    // Players get the plain release build. A project's `diag` profile is its development
    // build (slower, with diagnostics) and is not what a player should run by default.
    let _ = repo_dir;
    "release"
}

/// Reads VICTORY_* environment variables from a project's scripts/play.ps1.
fn detect_launch_env(repo_dir: &Path) -> Vec<(String, String)> {
    let script = repo_dir.join("scripts").join("play.ps1");
    let Ok(text) = std::fs::read_to_string(&script) else {
        return Vec::new();
    };
    // Only what the script sets when run with no arguments: not both sides of `if ($Safe)`,
    // and never a value it fills from a variable (`VICTORY_GAME_DIR = $Game`).
    script_preset::default_settings(&text)
}
/// The commit an installed build was made from, written after a build.
fn built_file(repo: &str) -> PathBuf {
    target_dir(repo).join("built-from.txt")
}

/// The build an update replaced, kept for one restore (previous.rs). Not the saves.
fn previous_dir(repo: &str) -> PathBuf {
    workspace().join("previous").join(slug(repo))
}

/// The program the installed build runs: a Rust project's recorded exe, else victory.exe.
fn installed_exe(repo: &str) -> PathBuf {
    match rust_install(repo).and_then(|install| install.executable) {
        Some(exe) => target_dir(repo).join(exe),
        None => built_exe(repo),
    }
}

/// The newest commit of `p`'s branch online (`git ls-remote`, no download).
fn remote_head(p: &Project) -> Option<String> {
    let url = p.clone_url();
    let mut c = tools::git();
    c.args(["ls-remote", "--"]).arg(&url);
    match &p.branch {
        Some(b) => c.arg(format!("refs/heads/{b}")),
        None => c.arg("HEAD"),
    };
    hide_window(&mut c);
    let out = c.output().ok()?;
    let text = String::from_utf8_lossy(&out.stdout);
    text.split_whitespace()
        .next()
        .filter(|hash| {
            matches!(hash.len(), 40 | 64) && hash.bytes().all(|byte| byte.is_ascii_hexdigit())
        })
        .map(str::to_string)
}

fn repo_state(p: &Project) -> RepoState {
    if let Some(exe) = p.archive_program() {
        return RepoState {
            installed: crate::platform::is_program(&exe),
            activity: build_activity::BuildActivity::read(&target_dir(&p.repo)),
            ..RepoState::default()
        };
    }
    if let Some(exe) = &p.local_exe {
        return RepoState {
            installed: Path::new(exe).is_file(),
            built: Some("local".into()),
            ..RepoState::default()
        };
    }
    RepoState {
        checking: false,
        installed: project_installed(&p.repo),
        built: std::fs::read_to_string(built_file(&p.repo))
            .ok()
            .map(|s| s.trim().to_string()),
        // A taken-down project is not fetched from its repo again: its copy stays as it is.
        remote: if linko::is(&p.repo) {
            // The newest release's tag stands where a git project has its newest commit.
            linko::latest().ok().map(|release| release.tag)
        } else if p.is_source_archive() || p.listing.nuked.is_some() {
            None
        } else {
            remote_head(p)
        },
        activity: build_activity::BuildActivity::read(&target_dir(&p.repo)),
    }
}

/// The note on a kept install the list no longer carries. Settings only; the window shows its own wording.
const REMOVED_NOTE: &str = "Removed from VIPortLive. The installed copy is kept.";

/// The installs to keep, given the list: each installed project the list has, as it has it now;
/// and each earlier kept project the list no longer has, while it is still installed (marked removed).
/// A project that is no longer installed is dropped.
fn keep_installed(
    previous: &[Project],
    list: &[Project],
    installed: impl Fn(&str) -> bool,
) -> Vec<Project> {
    let mut kept: Vec<Project> = list
        .iter()
        .filter(|p| installed(&p.repo))
        .cloned()
        .collect();
    for old in previous {
        let key = project_key(&old.repo);
        let listed = list.iter().any(|p| project_key(&p.repo) == key);
        let already = kept.iter().any(|k| project_key(&k.repo) == key);
        if listed || already || !installed(&old.repo) {
            continue;
        }
        let mut gone = old.clone();
        if gone.listing.nuked.is_none() {
            gone.listing.nuked = Some(REMOVED_NOTE.into());
        }
        kept.push(gone);
    }
    kept
}

/// A folder from what the player typed or picked: quotes and spaces off, and
/// the folder of a file if a file was given (the game's exe, say).
fn normalize_dir(s: &str) -> PathBuf {
    let t = s.trim().trim_matches('"').trim();
    let p = PathBuf::from(t);
    if p.is_file() {
        p.parent().map(Path::to_path_buf).unwrap_or(p)
    } else {
        p
    }
}

/// The folder holding the whole game (every [`REQUIRED`] file): `dir` itself or a folder under
/// it, at most `depth` levels down. A folder with the exe alone (a copy of the program kept
/// apart, as a player of 22 Dec 2026 had on the desktop) is passed over and the walk goes on.
fn find_game_in(dir: &Path, depth: u32) -> Option<PathBuf> {
    if game_files_ok(dir) {
        return Some(dir.to_path_buf());
    }
    if depth == 0 || find_stopped() {
        return None;
    }
    let entries = std::fs::read_dir(dir).ok()?;
    for e in entries.flatten() {
        let name = e.file_name().to_string_lossy().to_lowercase();
        // Not worth walking into.
        let skip = [
            "windows",
            "program files",
            "program files (x86)",
            "programdata",
            "appdata",
            // macOS
            "library",
            "system",
            "private",
            "applications",
            "volumes",
        ];
        if name.starts_with('$') || name.starts_with('.') || skip.contains(&name.as_str()) {
            continue;
        }
        if e.file_type().map(|t| t.is_dir()).unwrap_or(false) {
            if let Some(found) = find_game_in(&e.path(), depth - 1) {
                return Some(found);
            }
        }
    }
    None
}

/// The part of a saved folder after its drive: `Games\Scarlett` for `E:\Games\Scarlett`.
fn folder_tail(saved: &Path) -> Option<PathBuf> {
    let tail: PathBuf = saved
        .components()
        .skip_while(|c| matches!(c, Component::Prefix(_) | Component::RootDir))
        .collect();
    (!tail.as_os_str().is_empty()).then_some(tail)
}

/// The same folder on another connected drive or volume that holds the game,
/// for when the drive letter or volume name changed (an external SSD that
/// came back as F: instead of E:, a volume that remounted under another name).
fn find_moved_game(saved: &Path) -> Option<PathBuf> {
    let tail = folder_tail(saved)?;
    crate::platform::moved_folder_candidates(saved, &tail)
        .into_iter()
        .find(|candidate| candidate.join(EXE_NAME).is_file())
}

fn drive_connected(dir: &Path) -> bool {
    crate::platform::drive_connected(dir)
}

/// The drives' search ([`search_drives`]) stopped by the player (Cancel).
static FIND_CANCEL: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);
/// When the drives' search gives up: at most a minute (the owner, 22 Dec 2026).
static FIND_DEADLINE: Mutex<Option<Instant>> = Mutex::new(None);
const FIND_AT_MOST: std::time::Duration = std::time::Duration::from_secs(60);

fn find_stopped() -> bool {
    FIND_CANCEL.load(std::sync::atomic::Ordering::Relaxed)
        || FIND_DEADLINE
            .lock()
            .unwrap()
            .is_some_and(|deadline| Instant::now() >= deadline)
}

/// Stops the drives' search under way (the window's Cancel).
pub(crate) fn cancel_find() {
    FIND_CANCEL.store(true, std::sync::atomic::Ordering::Relaxed);
}

/// The player's own folder first (a copy on the desktop, in Downloads or OneDrive's desktop is
/// three or four levels under it: `Desktop\GTA\Game`), then every drive's or volume's folders,
/// four levels down, for the game's exe (a new player of 22 Dec 2026: three levels from a drive
/// never reached a copy on the desktop).
fn search_drives() -> Result<String, String> {
    let home = std::env::var_os("USERPROFILE")
        .or_else(|| std::env::var_os("HOME"))
        .map(PathBuf::from)
        .filter(|h| h.is_dir());
    FIND_CANCEL.store(false, std::sync::atomic::Ordering::Relaxed);
    *FIND_DEADLINE.lock().unwrap() = Some(Instant::now() + FIND_AT_MOST);
    let found = home
        .into_iter()
        .chain(crate::platform::game_search_roots())
        .find_map(|root| find_game_in(&root, 4));
    let timed_out = FIND_DEADLINE
        .lock()
        .unwrap()
        .take()
        .is_some_and(|deadline| Instant::now() >= deadline);
    if let Some(found) = found {
        return Ok(found.display().to_string());
    }
    if FIND_CANCEL.swap(false, std::sync::atomic::Ordering::Relaxed) {
        return Err(
            msg_str!("The search was stopped. Choose the game's folder with Browse.").into(),
        );
    }
    if timed_out {
        return Err(msg_str!(
            "The search took a minute and was stopped. Choose the game's folder with Browse."
        )
        .into());
    }
    Err(msg_str!("The game was not found on any drive. Choose its folder with Browse.").into())
}

/// Where the launcher keeps repos it downloads: `%LOCALAPPDATA%\LinkoArts-Launcher` unless moved.
fn workspace() -> PathBuf {
    INSTALL_DIR
        .lock()
        .unwrap()
        .clone()
        .unwrap_or_else(default_workspace)
}

/// `%LOCALAPPDATA%\LinkoArts-Launcher`: where projects go unless the player chose
/// another folder (Settings: Install folder).
pub(crate) fn default_workspace() -> PathBuf {
    brand::local_base().join(brand::FOLDER)
}

/// The install folder the player chose, if any.
static INSTALL_DIR: Mutex<Option<PathBuf>> = Mutex::new(None);

fn set_install_dir(dir: &str) {
    let d = dir.trim();
    *INSTALL_DIR.lock().unwrap() = (!d.is_empty()).then(|| PathBuf::from(d));
}

/// The old shader caches the launcher found by itself, for the window to offer their clearing:
/// the drivers' bytes, the old builds' bytes and their folders' names. Nothing is deleted until
/// the player says so (the owner, 19 Dec 2026: "it must not silently delete 53 GB at the first
/// start: it shows what and how much, and waits for the player").
pub(crate) static STALE_OFFER: Mutex<Option<(u64, u64, Vec<String>)>> = Mutex::new(None);

/// The shader cache folder the player chose, if any (Settings: Shader cache folder).
static CACHE_DIR: Mutex<Option<PathBuf>> = Mutex::new(None);
/// The shared saves folder the player chose, if any (Settings: Saves folder).
static SAVES_DIR: Mutex<Option<PathBuf>> = Mutex::new(None);

fn set_cache_dir(dir: &str) {
    let d = dir.trim();
    *CACHE_DIR.lock().unwrap() = (!d.is_empty()).then(|| PathBuf::from(d));
}

fn set_saves_dir(dir: &str) {
    let d = dir.trim();
    *SAVES_DIR.lock().unwrap() = (!d.is_empty()).then(|| PathBuf::from(d));
}

/// Where every build's shader and pipeline cache lives: the chosen folder, else
/// `<workspace>\cache`. Each build has its own folder inside ([`project_cache`]).
fn cache_root() -> PathBuf {
    CACHE_DIR
        .lock()
        .unwrap()
        .clone()
        .unwrap_or_else(|| workspace().join("cache"))
}

/// The folder a build's shader cache is in: the caches' folder, and for LinkoArts build the
/// folder its own scripts keep the cache in.
fn cache_parent(repo: &str, cache: &Path) -> PathBuf {
    if linko::is(repo) {
        cache.parent().map(Path::to_path_buf).unwrap_or_default()
    } else {
        cache_root()
    }
}

/// The build's shader cache (`VICTORY_CACHE_DIR`).
fn project_cache(repo: &str) -> PathBuf {
    if linko::is(repo) {
        return linko::cache_dir(CACHE_DIR.lock().unwrap().clone());
    }
    cache_root().join(slug(repo))
}

/// The shared saves folder, when the player chose one.
fn shared_saves() -> Option<PathBuf> {
    SAVES_DIR.lock().unwrap().clone()
}

/// The folder a build plays from (`VICTORY_DATA_DIR`, its save profiles): the shared
/// saves folder when one is set, else the build's own `<workspace>\data\<build>`.
fn project_data(repo: &str) -> PathBuf {
    if linko::is(repo) {
        return shared_saves().unwrap_or_else(linko::data_dir);
    }
    shared_saves().unwrap_or_else(|| project_state(repo))
}

/// F10's files of every mode put in step now (`f10_sync`), as lines for the log.
fn linko_f10_sync_now() -> Vec<String> {
    f10_sync::sync_now()
        .into_iter()
        .map(|s| {
            format!(
                "F10's {} from {} into {}: one for every mode.",
                s.file,
                s.from.display(),
                s.to.iter()
                    .map(|t| t.display().to_string())
                    .collect::<Vec<_>>()
                    .join(", ")
            )
        })
        .collect()
}

/// The launcher's own notes on a build (`last-run.txt`): always `<workspace>\data\<build>`,
/// so builds that share a saves folder still keep their own.
fn project_state(repo: &str) -> PathBuf {
    workspace().join("data").join(slug(repo))
}

/// The parts of an install folder that belong to projects.
const PROJECT_PARTS: &[&str] = &[
    "repos",
    "target",
    "cache",
    "data",
    "checkpoints",
    "deleted-saves",
];

/// Whether `dir` holds any installed project.
fn has_projects(dir: &Path) -> bool {
    std::fs::read_dir(dir.join("repos"))
        .map(|mut d| d.next().is_some())
        .unwrap_or(false)
}

/// Moves a folder: a rename on the same drive, else a copy and a delete.
fn move_dir(from: &Path, to: &Path, log: &dyn Fn(String)) -> std::io::Result<()> {
    if !from.exists() {
        return Ok(());
    }
    if let Some(parent) = to.parent() {
        std::fs::create_dir_all(parent)?;
    }
    if !to.exists() && std::fs::rename(from, to).is_ok() {
        return Ok(());
    }
    copy_dir(from, to, log)?;
    std::fs::remove_dir_all(from)
}

fn copy_dir(from: &Path, to: &Path, log: &dyn Fn(String)) -> std::io::Result<()> {
    std::fs::create_dir_all(to)?;
    for e in std::fs::read_dir(from)? {
        let e = e?;
        let target = to.join(e.file_name());
        if e.file_type()?.is_dir() {
            copy_dir(&e.path(), &target, log)?;
        } else {
            std::fs::copy(e.path(), &target)?;
        }
    }
    log(format!("copied {}", from.display()));
    Ok(())
}

/// The launcher had other names before (Mandyhub, VI Launcher). On the first
/// start, the newest of their settings folders is copied, not moved, so the
/// old launcher keeps working beside this one. Projects are not copied: see
/// `legacy_workspace`.
pub(crate) fn migrate_old_folders() {
    let base = brand::roaming_base();
    let new = base.join(brand::FOLDER);
    if new.exists() {
        return;
    }
    if let Some(old) = brand::LEGACY_FOLDERS
        .iter()
        .map(|name| base.join(name))
        .find(|old| old.is_dir())
    {
        if copy_dir(&old, &new, &|_| {}).is_err() {
            let _ = std::fs::remove_dir_all(&new);
        }
    }
}

/// An install folder of the launcher's earlier names that holds projects:
/// used in place of a new, empty one, so nothing has to be built again.
fn legacy_workspace() -> Option<PathBuf> {
    let base = brand::local_base();
    brand::LEGACY_FOLDERS
        .iter()
        .map(|name| base.join(name))
        .find(|dir| has_projects(dir))
}

/// `owner/name` from a GitHub link or `owner/name` itself.
fn parse_git_repo(link: &str) -> Option<String> {
    let link = link.trim();
    let normalized;
    let link = if !link.contains("://")
        && link.split('/').next()?.contains('.')
        && !link.starts_with("github.com/")
    {
        normalized = format!("https://{link}");
        &normalized
    } else {
        link
    };
    if !link.contains("://") {
        return parse_repo(link);
    }
    let mut url = url::Url::parse(link).ok()?;
    if !matches!(url.scheme(), "https" | "http" | "ssh" | "git")
        || url.host_str().is_none()
        || (url.scheme() != "ssh" && !url.username().is_empty())
        || url.password().is_some()
        || url.query().is_some()
        || url.fragment().is_some()
    {
        return None;
    }
    let path = url.path().trim_end_matches('/').to_owned();
    if path.is_empty() {
        return None;
    }
    if url.host_str() == Some("github.com")
        && matches!(url.scheme(), "https" | "http")
        && url.port().is_none()
    {
        return parse_repo(url.as_str());
    }
    url.set_path(&path);
    Some(url.into())
}

#[cfg(test)]
#[test]
fn custom_git_links_preserve_non_github_paths_and_old_github_ids() {
    assert_eq!(
        parse_git_repo("https://github.com/Owner/Project.git").as_deref(),
        Some("Owner/Project")
    );
    assert_eq!(
        parse_git_repo("Owner/Project").as_deref(),
        Some("Owner/Project")
    );
    assert_eq!(
        parse_git_repo("gitlab.example.org/group/SubGroup/Project.git").as_deref(),
        Some("https://gitlab.example.org/group/SubGroup/Project.git")
    );
    assert_eq!(
        parse_git_repo("ssh://git@192.0.2.1:2222/group/project.git").as_deref(),
        Some("ssh://git@192.0.2.1:2222/group/project.git")
    );
    for invalid in [
        "file:///C:/",
        "ext::cmd/path",
        "https://user:password@git.example/repo",
        "https://git.example/",
    ] {
        assert!(parse_git_repo(invalid).is_none(), "{invalid}");
    }
}

fn parse_repo(link: &str) -> Option<String> {
    let s = link.trim().trim_end_matches('/').trim_end_matches(".git");
    let s = s
        .strip_prefix("https://github.com/")
        .or_else(|| s.strip_prefix("http://github.com/"))
        .or_else(|| s.strip_prefix("github.com/"))
        .unwrap_or(s);
    let mut parts = s.split('/');
    let (owner, name) = (parts.next()?, parts.next()?);
    let ok = |p: &str| {
        p.chars().any(|c| c.is_ascii_alphanumeric())
            && p.chars()
                .all(|c| c.is_ascii_alphanumeric() || "-_.".contains(c))
    };
    (ok(owner) && ok(name)).then(|| format!("{owner}/{name}"))
}

/// The list: LinkoArts build, and the base it grew from to compare it with. Nothing is asked of
/// any server for the list itself.
fn fetch_projects() -> Result<Vec<Project>, String> {
    Ok(vec![linko::project()])
}

/// Runs a spawned program without a console window opening (Windows).
pub(crate) fn hide_window(c: &mut Command) {
    crate::platform::configure_background_command(c);
}

impl App {
    fn import_build_zip(&mut self, ctx: &Ctx, input: PathBuf) {
        if self.builds.running() > 0 {
            return;
        }
        let name = input
            .file_stem()
            .and_then(|name| name.to_str())
            .unwrap_or("Imported build")
            .to_owned();
        let job = self.job.clone();
        let ctx = ctx.clone();
        {
            let mut state = job.lock().unwrap();
            if state.running {
                return;
            }
            *state = Job {
                running: true,
                stage: msg_str!("Extracting build ZIP").into(),
                ..Job::default()
            };
        }
        std::thread::spawn(move || {
            let result = (|| -> Result<Project, String> {
                use ring::rand::{SecureRandom, SystemRandom};
                let mut id = [0; 16];
                SystemRandom::new()
                    .fill(&mut id)
                    .map_err(|_| msg_str!("Could not create a build ID."))?;
                let hex: String = id.iter().map(|byte| format!("{byte:02x}")).collect();
                let repo = format!("archive://{hex}");
                std::fs::create_dir_all(workspace().join("repos"))
                    .map_err(|error| error.to_string())?;
                let folder = repo_dir(&repo);
                // A program is ready to play. A source tree is not built yet: Install builds it,
                // as it builds a linked repo, so nothing is recorded as built here.
                let executable = match build_zip::extract(&input, &folder)? {
                    build_zip::Extracted::Program(exe) => Some(exe),
                    build_zip::Extracted::Source => {
                        let is_victory = cargo_workspace(&folder).is_ok_and(|workspace| {
                            workspace.join("apps/victory/Cargo.toml").is_file()
                        });
                        if !is_victory {
                            let _ = std::fs::remove_dir_all(&folder);
                            return Err(msg_str!("The ZIP contains no program.").into());
                        }
                        job.lock().unwrap().log.push(
                            "Source imported. Press Install to build it (the first build takes several minutes)."
                                .into(),
                        );
                        None
                    }
                };
                if executable.is_some() {
                    let target = target_dir(&repo);
                    if let Err(error) = std::fs::create_dir_all(&target)
                        .and_then(|_| std::fs::write(built_file(&repo), "zip"))
                        .and_then(|_| build_activity::BuildActivity::record_build(&target, false))
                    {
                        job.lock()
                            .unwrap()
                            .log
                            .push(format!("Could not record the import date: {error}"));
                    }
                }
                Ok(Project {
                    name,
                    repo,
                    archive_exe: executable,
                    custom: true,
                    branch: None,
                    gpu: Vec::new(),
                    fps: None,
                    render: None,
                    verified: false,
                    summary: String::new(),
                    local_exe: None,
                    highlights: Vec::new(),
                    blockers: Vec::new(),
                    listing: Default::default(),
                })
            })();
            let mut state = job.lock().unwrap();
            state.running = false;
            match result {
                Ok(project) => {
                    state.stage = msg_str!("Build imported").into();
                    state.imported_project = Some(project);
                }
                Err(error) => {
                    state.stage = msg_str!("Build import failed").into();
                    state.failed = true;
                    state.log.push(format!("ERROR: {error}"));
                    state.import_error = Some(error);
                }
            }
            ctx.request_repaint();
        });
    }

    pub(crate) fn new(ctx: Ctx, mut saved: Saved) -> App {
        crate::controller_keys::configure(saved.controller_keys_on, &saved.controller_key_bindings);
        crate::controller_keys::configure_linko(&saved.linko_keys, &linko::runner_file_name());
        if saved.render_scale <= 0.0 {
            saved.render_scale = 0.5;
        }
        let mut app = App {
            saved,
            updater: updater::Updater::default(),
            streamline: Arc::new(Mutex::new(crate::streamline::Fetch::default())),
            fidelityfx: Arc::new(Mutex::new(crate::fidelityfx::Fetch::default())),
            projects: Arc::new(Mutex::new(None)),
            job: Arc::new(Mutex::new(Job::default())),
            builds: ProjectBuilds::default(),
            next_generation: 0,
            files: Vec::new(),
            files_for: String::new(),
            pending_move: None,
            empty: false,
            game_version: None,
            unplugged: false,
            files_checked: None,
            kept_synced: false,
            finding: Arc::new(Mutex::new(None)),
            repos: Arc::new(Mutex::new(std::collections::HashMap::new())),
            last_auto_check: None,
            last_cache_clean: None,
            started: Instant::now(),
            find_error: None,
            ctx: ctx.clone(),
            installed_cache: Mutex::new(std::collections::HashMap::new()),
            reported_cache: Mutex::new(std::collections::HashMap::new()),
            system: Arc::new(Mutex::new(None)),
            system_languages: Vec::new(),
        };
        app.apply_language();
        if !app.saved.defaults_set {
            app.saved.defaults_set = true;
            app.saved.fix_8gb = true;
            app.saved.bright_shadows = true;
            app.saved.series_s = true;
            app.saved.render_scale = 0.5;
        }
        if app.saved.install_dir.trim().is_empty() && !has_projects(&default_workspace()) {
            if let Some(old) = legacy_workspace() {
                app.saved.install_dir = old.display().to_string();
            }
        }
        set_install_dir(&app.saved.install_dir);
        set_cache_dir(&app.saved.cache_dir);
        set_saves_dir(&app.saved.saves_dir);
        // VIctory-NVIDIA was taken out of the launcher (0.8.7, removed_base.rs): its entries leave
        // the settings, and what it had installed on this PC is removed once, in the background.
        let forgotten = removed_base::forget(&mut app.saved);
        if forgotten > 0 {
            app.job.lock().unwrap().log.push(format!(
                "VIctory-NVIDIA was taken out of the launcher: {forgotten} entries of it left the settings."
            ));
        }
        let ws = workspace();
        if removed_base::due(&ws) {
            let (caches, job) = (cache_root(), app.job.clone());
            std::thread::spawn(move || {
                let notes = removed_base::remove(&ws, &caches, &|dir: &Path| {
                    remove_tree_forcibly(dir, &|_| {})
                });
                for note in &notes {
                    eprintln!("{note}");
                }
                job.lock().unwrap().log.extend(notes);
            });
        }
        app.updater.check(&ctx);
        app.refresh_projects(&ctx);
        let (system, system_ctx) = (app.system.clone(), ctx.clone());
        std::thread::spawn(move || {
            let info = crate::system::detect();
            *system.lock().unwrap() = Some(info);
            system_ctx.request_repaint();
        });
        let job = app.job.clone();
        std::thread::spawn(move || {
            let _ = tools::detect();
            job.lock().unwrap().stage = String::new();
            ctx.request_repaint();
        });
        app
    }

    fn refresh_projects(&mut self, ctx: &Ctx) {
        *self.projects.lock().unwrap() = None;
        self.kept_synced = false;
        let (slot, ctx) = (self.projects.clone(), ctx.clone());
        std::thread::spawn(move || {
            let r = fetch_projects();
            *slot.lock().unwrap() = Some(r);
            ctx.request_repaint();
        });
    }

    fn check_files(&mut self) {
        // Looked at again every few seconds, so a drive pulled out while the launcher is open shows up.
        let fresh = self
            .files_checked
            .is_some_and(|at| at.elapsed() < FILES_RECHECK);
        let same = self.files_for == self.saved.game_dir && !self.files.is_empty();
        if same && fresh {
            return;
        }
        // Walking the folder tree only when the folder changed or Play asked; the drive-letter lookup is cheap.
        let walk = !same || self.files_checked.is_none();
        self.files_checked = Some(Instant::now());
        let chosen = !self.saved.game_dir.trim().is_empty();
        let mut dir = normalize_dir(&self.saved.game_dir);
        // The exe in a folder under the one given: that folder is the game's.
        // Or the same folder on another drive, when the drive letter changed.
        if chosen && !dir.join(EXE_NAME).is_file() {
            let below = if walk { find_game_in(&dir, 2) } else { None };
            if let Some(found) = below.or_else(|| find_moved_game(&dir)) {
                dir = found;
            }
        }
        let text = dir.display().to_string();
        if chosen && text != self.saved.game_dir {
            self.saved.game_dir = text;
        }
        self.unplugged = chosen && !drive_connected(&dir);
        self.empty = chosen
            && !self.unplugged
            && std::fs::read_dir(&dir)
                .map(|mut d| d.next().is_none())
                .unwrap_or(true);
        self.files = REQUIRED
            .iter()
            .map(|f| {
                (
                    *f,
                    chosen && !self.unplugged && game_file_here(&dir.join(f)),
                )
            })
            .collect();
        if walk {
            self.game_version = (chosen && !self.unplugged)
                .then(|| game_version(&dir))
                .flatten();
        }
        self.files_for = self.saved.game_dir.clone();
    }

    fn files_ok(&self) -> bool {
        !self.files.is_empty() && self.files.iter().all(|f| f.1)
    }

    fn all_projects(&self) -> Vec<Project> {
        let guard = self.projects.lock().unwrap();
        let list: &[Project] = match &*guard {
            Some(Ok(list)) => list,
            _ => &[],
        };
        // (A saved entry that is this launcher's own build, added by a link before 0.3.1, is
        // left out: the build is in the list already.)
        let mut v: Vec<Project> = self
            .saved
            .custom
            .iter()
            .filter(|p| !linko::is(&p.repo))
            .cloned()
            .collect();
        v.extend(list.iter().cloned());
        v.extend(self.kept_missing(list));
        // A branch the player chose replaces the feed's, for install, update and the version check.
        for p in v.iter_mut().filter(|p| p.is_git()) {
            if let Some(chosen) = self.chosen_branch(&p.repo) {
                p.branch = Some(chosen.to_owned());
            }
        }
        v
    }

    /// Takes the installs the list has now into `saved.kept`, as the list has them.
    fn sync_kept(&mut self, list: &[Project]) {
        self.saved.kept = keep_installed(&self.saved.kept, list, project_installed);
    }

    /// Kept installs the list does not carry (dropped, or taken down and left out).
    fn kept_missing(&self, list: &[Project]) -> Vec<Project> {
        self.saved
            .kept
            .iter()
            .filter(|k| {
                !list
                    .iter()
                    .any(|p| project_key(&p.repo) == project_key(&k.repo))
            })
            .cloned()
            .collect()
    }

    /// The branch the player chose for `repo`, if any.
    fn chosen_branch(&self, repo: &str) -> Option<&str> {
        self.saved
            .branches
            .iter()
            .find(|(saved, _)| project_key(saved) == project_key(repo))
            .map(|(_, branch)| branch.as_str())
    }

    /// Looks again at `p`'s install and the newest version online.
    fn check_repo(&self, ctx: &Ctx, p: &Project) {
        {
            let mut m = self.repos.lock().unwrap();
            let e = m.entry(p.repo.clone()).or_default();
            if e.checking {
                return;
            }
            e.checking = true;
        }
        let (repos, ctx, p) = (self.repos.clone(), ctx.clone(), p.clone());
        std::thread::spawn(move || {
            let st = repo_state(&p);
            repos.lock().unwrap().insert(p.repo.clone(), st);
            ctx.request_repaint();
        });
    }

    fn state_of(&self, repo: &str) -> Option<RepoState> {
        self.repos.lock().unwrap().get(repo).cloned()
    }

    /// Resolve endpoints here, never trust a webview-supplied base or head.
    pub(crate) fn update_notes_key(&self, repo: &str) -> Option<crate::update_notes::Key> {
        let p = self.all_projects().into_iter().find(|p| p.repo == repo)?;
        let head = self.update_for(&p)?;
        let base = std::fs::read_to_string(built_file(repo))
            .ok()?
            .trim()
            .to_owned();
        Some((p.repo, p.branch, base, head))
    }

    /// A newer version online than the one installed, and not put off.
    fn update_for(&self, p: &Project) -> Option<String> {
        if !p.is_git() {
            return None;
        }
        // Not while this project is being installed or updated.
        if self
            .builds
            .get(&p.repo)
            .is_some_and(|job| job.lock().unwrap().running)
        {
            return None;
        }
        {
            let j = self.job.lock().unwrap();
            if j.running && j.repo.as_deref() == Some(p.repo.as_str()) {
                return None;
            }
        }
        let remote = self.state_of(&p.repo)?.remote?;
        // What is installed now, from disk: a check that started before the
        // last update finished must not bring the old version back.
        if !project_installed(&p.repo) {
            return None;
        }
        let built = std::fs::read_to_string(built_file(&p.repo))
            .ok()
            .map(|s| s.trim().to_string());
        let newer = built.as_deref() != Some(remote.as_str());
        let later = self
            .saved
            .later
            .iter()
            .any(|(r, c)| r == &p.repo && c == &remote);
        (newer && !later).then_some(remote)
    }

    /// What Play would start LinkoArts build with, for `--print-launch` (nothing is started).
    pub(crate) fn linko_preview(&self) -> Result<Vec<String>, String> {
        let (args, extra) = self.saved.launch_overrides(linko::REPO);
        // The window's look at the PC may still be running: look here, as a start would.
        let system = crate::system::detect();
        let hardware = crate::known_problems::Hardware::from_system(&system, cfg!(windows));
        let card = linko::Card {
            nvidia: hardware
                .gpus
                .iter()
                .any(|(vendor, _)| *vendor == Some("nvidia")),
            vendor: linko::card_vendor(hardware.gpus.iter().map(|(vendor, _)| *vendor)),
            vram_gb: hardware.vram_gb,
        };
        linko::preview(
            Path::new(self.saved.game_dir.trim()),
            &args,
            &self.saved.linko_mode.checked(),
            &extra,
            card,
        )
    }

    /// Development only: whether the current job runs, and its stage.
    /// Whether the game itself is running (a start with its play session), not another job.
    pub(crate) fn game_running(&self) -> bool {
        let job = self.job.lock().unwrap();
        job.running && job.session.is_some()
    }

    pub(crate) fn job_running(&self) -> (bool, String) {
        let job = self.job.lock().unwrap();
        (job.running || self.builds.running() > 0, job.stage.clone())
    }

    fn project_job(&self, repo: &str) -> Option<&Arc<Mutex<Job>>> {
        if let Some(build) = self.builds.get(repo) {
            return Some(build);
        }
        (self.job.lock().unwrap().repo.as_deref() == Some(repo)).then_some(&self.job)
    }

    /// Development only: whether the project list has arrived.
    pub(crate) fn list_ready(&self) -> bool {
        self.projects
            .lock()
            .unwrap()
            .as_ref()
            .is_some_and(|list| list.is_ok())
    }

    fn start(&mut self, ctx: &Ctx, p: Project, kind: Kind) {
        if self.job.lock().unwrap().running {
            return;
        }
        self.next_generation += 1;
        let job = if kind == Kind::Install {
            let Some(job) = self.builds.start(&p.repo, self.next_generation) else {
                return;
            };
            job
        } else {
            if self.builds.running() > 0 {
                return;
            }
            self.builds.0.remove(&ProjectBuilds::key(&p.repo));
            self.job.clone()
        };
        let updating = kind == Kind::Install && project_installed(&p.repo);
        let skip_save_io = (updating || kind == Kind::Rollback) && !self.saved.save_protection;
        {
            let mut j = job.lock().unwrap();
            let last: Vec<String> =
                if j.log.is_empty() || j.repo.as_deref() != Some(p.repo.as_str()) {
                    if skip_save_io {
                        Vec::new()
                    } else {
                        // After a restart, the last run's output is read from where the crash saved it.
                        std::fs::read_to_string(project_state(&p.repo).join("last-run.txt"))
                            .map(|text| text.lines().map(str::to_owned).collect())
                            .unwrap_or_default()
                    }
                } else {
                    j.log.iter().rev().take(800).rev().cloned().collect()
                };
            *j = Job {
                running: true,
                generation: self.next_generation,
                stage: msg_str!("Starting").into(),
                repo: Some(p.repo.clone()),
                play_stats: matches!(kind, Kind::Play(_)).then(|| self.saved.play_stats.clone()),
                last_log: last,
                ..Default::default()
            };
        }
        let settings = self.saved.project_launch.get(&project_key(&p.repo));
        let (args, extra) = self.saved.launch_overrides(&p.repo);
        let graphics = self.saved.graphics_for(&p.repo);
        let gpu_vendor = self
            .system
            .lock()
            .unwrap()
            .as_ref()
            .and_then(|system| system.gpus.first())
            .map(|gpu| match gpu.vendor {
                crate::system::Vendor::Nvidia => "nvidia",
                crate::system::Vendor::Amd => "amd",
                crate::system::Vendor::Intel => "intel",
                _ => "other",
            });
        let mut launch = Launch {
            save_protection: self.saved.save_protection,
            game_dir: PathBuf::from(&self.saved.game_dir),
            series_s: graphics.series_s,
            scale: graphics.render_scale,
            output: graphics.output,
            extra,
            use_script_defaults: settings.is_some_and(|settings| {
                settings.switches.is_some() && settings.script_options.is_some()
            }),
            foxhound_preset: settings.is_some_and(|settings| {
                settings.confirmed_repo_script.as_deref() == Some("play-foxhound")
            }),
            keep_game_settings: self
                .saved
                .project_launch
                .get(&project_key(&p.repo))
                .is_some_and(|launch| launch.keep_game_settings),
            fullscreen: graphics.fullscreen,
            warm_first: self.saved.warm_before_play,
            pipelines: self.saved.warm_pipelines,
            args,
            program_args: settings
                .and_then(|settings| settings.args.as_deref())
                .map(split_args)
                .unwrap_or_default(),
            graphics,
            gpu_vendor,
            hardware: self.hardware(),
            linko: self.saved.linko_mode.checked(),
            fsr_dll: self.saved.fsr_dll.as_ref().map(PathBuf::from),
            metalfx: {
                crate::runner::apply(&self.saved.mac_runner);
                crate::runner::metalfx_dir()
            },
        };
        let (ctx, repos) = (ctx.clone(), self.repos.clone());
        // What the saved log must not hold: the folders the player chose, and a local program's.
        let mut chosen = self.saved.chosen_dirs();
        chosen.extend(
            p.local_exe
                .as_deref()
                .and_then(|exe| Path::new(exe).parent())
                .map(|dir| dir.to_string_lossy().into_owned()),
        );
        std::thread::spawn(move || {
            // LinkoArts build's shaders are translated for the card's maker: a start made before
            // the window's look at the PC finished looks here.
            if linko::is(&p.repo)
                && launch.hardware.gpus.is_empty()
                && matches!(kind, Kind::Play(_) | Kind::Warm)
            {
                launch.hardware = crate::known_problems::Hardware::from_system(
                    &crate::system::detect(),
                    cfg!(windows),
                );
            }
            let r = match &kind {
                Kind::Install => install(&job, &ctx, &p, updating, &mut launch),
                Kind::Play(choice) => play_with_restarts(&job, &ctx, &p, &mut launch, choice),
                Kind::Uninstall => uninstall(&job, &ctx, &p),
                Kind::Warm => warm(&job, &ctx, &p, &launch),
                Kind::Fix => fix_known_problems(&job, &ctx, &p, &mut launch),
                Kind::ClearCache => clear_shader_cache_job(&job, &ctx, &p, &mut launch),
                Kind::Rollback => rollback(&job, &ctx, &p, launch.save_protection),
            };
            {
                let mut j = job.lock().unwrap();
                j.pid = None;
                j.stoppable = false;
                match r {
                    _ if j.stopped => j.stage = msg_str!("Stopped").into(),
                    Ok(()) => {
                        if kind == Kind::Uninstall && p.archive_exe.is_some() {
                            j.removed_archive = Some(p.repo.clone());
                        }
                        j.stage = match kind {
                            Kind::Install if updating => msg_str!("Updated: ready to play").into(),
                            Kind::Install => msg_str!("Installed: ready to play").into(),
                            Kind::Play(_) => {
                                if p.runs_standalone() {
                                    msg_str!("Program closed").into()
                                } else {
                                    msg_str!("Game closed").into()
                                }
                            }
                            Kind::Uninstall => msg_str!("Uninstalled").into(),
                            Kind::Warm => msg_str!("Shaders warmed up: ready to play").into(),
                            Kind::Fix => {
                                msg_str!("Checked: everything a known fix covers is in place")
                                    .into()
                            }
                            Kind::Rollback => {
                                msg_str!("Restored the previous build: ready to play").into()
                            }
                            Kind::ClearCache => msg_str!("Shader cache cleared").into(),
                        }
                    }
                    Err(e) => {
                        j.failed = true;
                        j.stage = match kind {
                            Kind::Install if updating => msg_str!(
                                "Update failed: the old version is still installed (see the log)"
                            )
                            .into(),
                            Kind::Install => msg_str!("Install failed (see the log)").into(),
                            Kind::Warm => msg_str!("Warm-up failed (see the log)").into(),
                            Kind::Fix => msg_str!("Fix and verify failed (see the log)").into(),
                            Kind::Rollback => msg_str!("Restore failed (see the log)").into(),
                            Kind::ClearCache => {
                                msg_str!("Clearing the shader cache failed (see the log)").into()
                            }
                            _ => msg_str!("Failed").into(),
                        };
                        j.log.push(format!("ERROR: {e}"));
                    }
                }
            }
            // The output stays on disk for `log <repo>` after the window closes (logs\<slug>.log).
            let (final_stage, output) = {
                let j = job.lock().unwrap();
                (j.stage.clone(), j.log.clone())
            };
            // The game folder the job used, which a fixer may have moved from the saved one.
            chosen.push(launch.game_dir.to_string_lossy().into_owned());
            let private = crate::report::private_text(&workspace(), chosen);
            job_log::write(
                &workspace(),
                &slug(&p.repo),
                &final_stage,
                &output,
                &private,
                matches!(kind, Kind::Play(_)),
            );
            if matches!(kind, Kind::Install | Kind::Uninstall | Kind::Rollback) {
                let st = repo_state(&p);
                repos.lock().unwrap().insert(p.repo.clone(), st);
            } else if matches!(kind, Kind::Play(_)) && p.local_exe.is_none() {
                if let Some(state) = repos.lock().unwrap().get_mut(&p.repo) {
                    state.activity = build_activity::BuildActivity::read(&target_dir(&p.repo));
                }
            }
            job.lock().unwrap().running = false;
            ctx.request_repaint();
        });
    }
}

fn stage(job: &Arc<Mutex<Job>>, ctx: &Ctx, s: &str) {
    let mut j = job.lock().unwrap();
    j.stage = s.to_string();
    j.log.push(format!("== {s}"));
    ctx.request_repaint();
}

/// Fetches a project's git submodules (when it has a `.gitmodules`), shallowly, so the
/// build finds their sources. A plain clone or fetch leaves them empty.
fn init_submodules(job: &Arc<Mutex<Job>>, ctx: &Ctx, dir: &std::path::Path) -> Result<(), String> {
    if !dir.join(".gitmodules").is_file() {
        return Ok(());
    }
    stage(job, ctx, "Downloading the project's submodules");
    run(
        job,
        ctx,
        tools::git()
            .args([
                "submodule",
                "update",
                "--init",
                "--recursive",
                "--depth",
                "1",
            ])
            .current_dir(dir),
    )
}

/// Where the launcher's own copies of the game saves are (save_backups.rs).
fn save_backups_root() -> PathBuf {
    workspace().join("backups").join("saves")
}

fn unix_now() -> u64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map(|d| d.as_secs())
        .unwrap_or_default()
}

/// A new copy of the game saves of every mode (save_backups.rs), named by the player's clock.
fn copy_saves(reason: &str) -> std::io::Result<Option<PathBuf>> {
    let now = unix_now();
    let name = crate::save_backups::folder_name(crate::platform::local_time(now).as_deref(), now);
    crate::save_backups::make(
        &linko::save_places(),
        &save_backups_root(),
        &name,
        now,
        reason,
    )
}

/// Before a start of LinkoArts build: a copy of the game saves of every mode before every online
/// start (`profile`: `online` or `rp`) and once a day. A copy that fails is said and the game
/// starts. Whether what is there now is in a copy (made now, or the newest one has it).
fn back_up_saves(job: &Arc<Mutex<Job>>, profile: Option<&str>) -> bool {
    let reason = match profile {
        Some(profile) => profile,
        None if crate::save_backups::daily_due(&save_backups_root(), unix_now()) => "daily",
        None => return false,
    };
    let (line, kept) = match copy_saves(reason) {
        Ok(Some(path)) => (
            format!(
                "Saves copied ({reason}) to {}; the last {} copies are kept (Saves tab: restore).",
                path.display(),
                crate::save_backups::KEEP
            ),
            true,
        ),
        Ok(None) => (
            format!("Saves copy ({reason}): no saves yet, or none changed since the last copy."),
            true,
        ),
        Err(error) => (
            format!("Could not copy the saves ({reason}): {error}. The game starts anyway."),
            false,
        ),
    };
    job.lock().unwrap().log.push(line);
    kept
}

/// Protect the active managed save before an update or rollback.
fn backup_before_port_change(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    operation: &str,
) -> Result<(), String> {
    if p.runs_standalone() {
        job.lock()
            .unwrap()
            .log
            .push("Standalone program: save location unknown; back up its saves manually.".into());
        return Ok(());
    }
    let data = project_data(&p.repo);
    if shared_saves().is_some() && !data.is_dir() {
        return Err(msg!(
            "Save backup failed: the shared saves folder is unavailable."
        ));
    }
    job.lock()
        .unwrap()
        .log
        .push("Checking active save before changing the build.".into());
    ctx.request_repaint();
    let line = match saves::before_change(&workspace(), &data, operation) {
        Ok(Some(path)) => format!("Verified save checkpoint: {}", path.display()),
        Ok(None) => "No active save files to back up.".into(),
        Err(error) => {
            return Err(msg!(
                "Stopped before changing build: save backup failed: {error}"
            ))
        }
    };
    job.lock().unwrap().log.push(line);
    ctx.request_repaint();
    Ok(())
}

/// Downloads `p` (or its newest version) and builds it, once; it stays
/// installed until the player updates it.
fn install(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    updating: bool,
    l: &mut Launch,
) -> Result<(), String> {
    if updating && l.save_protection {
        backup_before_port_change(job, ctx, p, "update")?;
    }
    if linko::is(&p.repo) {
        return linko::install(job, ctx, updating);
    }
    let ws = workspace();
    std::fs::create_dir_all(ws.join("repos"))
        .map_err(|e| format!("cannot make {}: {e}", ws.display()))?;
    // Where the build being replaced runs from, read before the download changes anything.
    let replaced = updating.then(|| installed_exe(&p.repo));
    let dir = repo_dir(&p.repo);
    let url = p.clone_url();
    if p.is_source_archive() {
        // The source tree is already in its folder (imported from a ZIP): nothing to download.
        if !dir.is_dir() {
            return Err("the imported source folder is missing; import the ZIP again".into());
        }
    } else if dir.join(".git").is_dir() {
        stage(job, ctx, msg_str!("Downloading the new version"));
        let refspec = p.branch.clone().unwrap_or_else(|| "HEAD".into());
        run(
            job,
            ctx,
            tools::git()
                .args(["fetch", "--depth", "1", "origin", &refspec])
                .current_dir(&dir),
        )?;
        // Uncommitted edits in the folder are saved as a patch before the reset discards them.
        let patches_dir = ws.join("patches");
        match patches::save(&dir, &patches_dir, &slug(&p.repo)) {
            Ok(None) => {}
            Ok(Some(saved)) => {
                job.lock().unwrap().log.push(format!(
                    "Your uncommitted changes were saved to {} before the update.",
                    saved.display()
                ));
                if let Err(error) = patches::rotate(&patches_dir, &slug(&p.repo), patches::KEEP) {
                    job.lock()
                        .unwrap()
                        .log
                        .push(format!("Could not remove old patch files: {error}"));
                }
            }
            Err(error) => {
                return Err(format!(
                    "The update stopped before the project folder was changed, because your uncommitted changes could not be saved to {}: {error}",
                    patches_dir.display()
                ));
            }
        }
        run(
            job,
            ctx,
            tools::git()
                .args(["reset", "--hard", "FETCH_HEAD"])
                .current_dir(&dir),
        )?;
        init_submodules(job, ctx, &dir)?;
    } else {
        stage(job, ctx, msg_str!("Downloading the project"));
        let mut c = tools::git();
        c.args(["clone", "--depth", "1"]);
        if let Some(b) = &p.branch {
            c.args(["--branch", b]);
        }
        c.arg("--").arg(&url).arg(&dir);
        run(job, ctx, &mut c)?;
        init_submodules(job, ctx, &dir)?;
    }
    stage(
        job,
        ctx,
        msg_str!("Building (the first time takes several minutes)"),
    );
    let target = target_dir(&p.repo);
    // An update keeps the build it replaces, so a failed build can be put back (previous.rs).
    let previous = previous_dir(&p.repo);
    if let Some(old) = &replaced {
        previous::keep_for_update(old, &built_file(&p.repo), &previous)?;
    }
    if let Err(error) = build_project(job, ctx, p, &dir, &target) {
        if replaced.is_some() {
            if let Err(restore) = previous::restore_failed(&previous) {
                job.lock()
                    .unwrap()
                    .log
                    .push(format!("Could not put the old version back: {restore}"));
            }
        }
        return Err(error);
    }
    // The runtime loads Microsoft's D3D12 Agility files from D3D12\ next to its exe. Put them
    // there now and check them, so the new build is playable as soon as it finishes.
    // Other Rust programs need none of that.
    let runtime = project_exe(p)
        .ok()
        .filter(|exe| !p.runs_standalone() || diagnose::exe_names_agility(exe));
    if let Some(exe) = runtime {
        let data = project_data(&p.repo);
        let cache = project_cache(&p.repo);
        let check = diagnose::Check {
            exe: &exe,
            game_dir: &l.game_dir,
            repo_dir: &repo_dir(&p.repo),
            data: &data,
            cache: &cache,
            last_log: &[],
            switches: &l.extra,
            installed: true,
            game_ok: game_files_ok(&l.game_dir),
            unplugged: !drive_connected(&l.game_dir),
            slow: false,
            free_bytes: None,
            gpu: l.gpu_vendor,
            hardware: Some(&l.hardware),
        };
        for finding in diagnose::preflight_with_permissions(&check, !updating || l.save_protection)
        {
            if finding.heavy {
                continue;
            }
            match apply_finding(job, ctx, p, l, &exe, &finding) {
                Ok(Some(done)) => job
                    .lock()
                    .unwrap()
                    .log
                    .push(format!("Fixed after building: {done}")),
                Ok(None) => {}
                Err(error) => job.lock().unwrap().log.push(format!(
                    "Could not fix it after building: {error}. Play tries again before starting."
                )),
            }
            ctx.request_repaint();
        }
    }
    // The commit built; a source tree has none, so it is marked as built from its ZIP.
    let stamp = if p.is_source_archive() {
        Some("source".to_owned())
    } else {
        let mut c = tools::git();
        c.args(["rev-parse", "HEAD"]).current_dir(&dir);
        hide_window(&mut c);
        c.output()
            .ok()
            .filter(|out| out.status.success())
            .map(|out| String::from_utf8_lossy(&out.stdout).trim().to_owned())
    };
    if let Some(stamp) = stamp {
        let record = std::fs::write(built_file(&p.repo), stamp)
            .and_then(|_| build_activity::BuildActivity::record_build(&target, updating));
        if let Err(error) = record {
            job.lock()
                .unwrap()
                .log
                .push(format!("Could not record the update: {error}"));
        }
    }
    Ok(())
}

fn build_project(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    dir: &Path,
    target: &Path,
) -> Result<(), String> {
    let workspace = cargo_workspace(dir)?;
    let metadata = rust_project::metadata(&workspace)?;
    // A listed project is built by name only when its workspace has the `victory` program
    // (under any name); otherwise the whole workspace is built and its program found from
    // Cargo's output.
    let victory = rust_project::victory_program(&metadata)
        .filter(|_| !p.custom || rust_project::is_victory(&workspace, &metadata));
    let profile = if victory.is_some() {
        detect_build_profile(&workspace)
    } else {
        "release"
    };
    let has_lockfile = workspace.join("Cargo.lock").is_file();
    let mut cargo = tools::cargo();
    cargo.args(["build", "--profile", profile, "--target-dir"]);
    cargo.arg(target);
    if has_lockfile {
        cargo.arg("--locked");
    }
    cargo.current_dir(&workspace);
    if let Some(program) = victory {
        let renamed = program != "victory";
        cargo.args(["-p", "victory"]);
        if renamed || documented_scarlet_script(&workspace).is_some() {
            cargo.args(["--bin", program]);
        }
        run(job, ctx, &mut cargo)?;
        let dir = target.join(profile);
        let executable = if renamed {
            dir.join(crate::platform::exe_name(program))
        } else {
            victory_program(&dir)
        };
        if !executable.is_file() {
            return Err(format!("the build made no {}", executable.display()));
        }
        let marker = rust_install_file(&p.repo);
        if renamed {
            let executable = Path::new(profile).join(crate::platform::exe_name(program));
            record_rust_install(
                &p.repo,
                &RustInstall {
                    executable: Some(executable),
                    victory: true,
                },
            )?;
        } else if marker.exists() {
            std::fs::remove_file(marker).map_err(|error| error.to_string())?;
        }
    } else {
        cargo.args(["--workspace", "--message-format=json-render-diagnostics"]);
        let artifacts = Arc::new(Mutex::new(Vec::new()));
        let captured = artifacts.clone();
        run_with_output(
            job,
            ctx,
            &mut cargo,
            |_| {},
            move |line| {
                let Ok(message) = serde_json::from_str::<serde_json::Value>(&line) else {
                    return Some(line);
                };
                if message["reason"] == "compiler-artifact" && message["executable"].is_string() {
                    captured.lock().unwrap().push(message);
                    return None;
                }
                message["message"]["rendered"].as_str().map(str::to_owned)
            },
        )?;
        let artifacts = artifacts.lock().unwrap();
        let executable = rust_project::select_executable(&metadata, &artifacts)
            .map(|exe| Path::new(exe).strip_prefix(target).map(Path::to_owned))
            .transpose()
            .map_err(|_| "Cargo reported an executable outside the install folder")?;
        record_rust_install(
            &p.repo,
            &RustInstall {
                executable,
                victory: false,
            },
        )?;
    }
    Ok(())
}

/// Deletes `p`'s download and build (and its shader cache); its saves stay.
/// Swaps the installed build with the previous one (the one before the last update).
fn rollback(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    save_protection: bool,
) -> Result<(), String> {
    if save_protection {
        backup_before_port_change(job, ctx, p, "rollback")?;
    }
    stage(job, ctx, msg_str!("Restoring the previous build"));
    if linko::is(&p.repo) {
        return linko::rollback(job);
    }
    previous::swap(&previous_dir(&p.repo), &built_file(&p.repo))
}

fn uninstall(job: &Arc<Mutex<Job>>, ctx: &Ctx, p: &Project) -> Result<(), String> {
    if p.local_exe.is_some() {
        return Err("this build was not installed by LinkoArts Launcher".into());
    }
    stage(job, ctx, msg_str!("Uninstalling"));
    // LinkoArts build's shader cache is the one its own scripts use too: it stays (Settings clears
    // it); the build kept for a restore goes with the build.
    let last = if linko::is(&p.repo) {
        previous_dir(&p.repo)
    } else {
        project_cache(&p.repo)
    };
    for dir in [repo_dir(&p.repo), target_dir(&p.repo), last] {
        if dir.exists() {
            job.lock()
                .unwrap()
                .log
                .push(format!("removing {}", dir.display()));
            ctx.request_repaint();
            remove_tree_forcibly(&dir, &|line| job.lock().unwrap().log.push(line))?;
        }
    }
    Ok(())
}

/// Deletes `dir` even when a program still runs from it or its files are read-only (git's objects are, on Windows).
/// Each try stops the programs running from `dir`, clears read-only flags and deletes; it retries before giving up.
fn remove_tree_forcibly(dir: &Path, log: &dyn Fn(String)) -> Result<(), String> {
    let mut last = None;
    for attempt in 1..=10u64 {
        stop_programs_under(dir);
        clear_read_only(dir);
        match std::fs::remove_dir_all(dir) {
            Ok(()) => return Ok(()),
            Err(_) if !dir.exists() => return Ok(()),
            Err(error) => {
                log(format!("still busy ({attempt}/10): {error}"));
                last = Some(error);
                std::thread::sleep(std::time::Duration::from_millis(400 * attempt));
            }
        }
    }
    // Also the answer to Clear in Settings: Storage, so the window shows it translated.
    Err(msg!(
        "could not remove {path}: {error}",
        path = dir.display(),
        error = last.map(|e| e.to_string()).unwrap_or_default()
    ))
}

#[test]
fn uninstall_removes_read_only_files_too() {
    let root = std::env::temp_dir().join(format!("vilauncher-uninstall-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    let objects = root.join("repo").join(".git").join("objects");
    std::fs::create_dir_all(&objects).unwrap();
    let file = objects.join("pack.idx");
    std::fs::write(&file, b"object").unwrap();
    let mut perm = std::fs::metadata(&file).unwrap().permissions();
    perm.set_readonly(true);
    std::fs::set_permissions(&file, perm).unwrap();

    remove_tree_forcibly(&root.join("repo"), &|_| {}).unwrap();
    assert!(!root.join("repo").exists());
    std::fs::remove_dir_all(root).ok();
}

#[cfg(test)]
fn listed_project(repo: &str) -> Project {
    Project {
        custom: false,
        repo: repo.into(),
        ..test_project()
    }
}

#[test]
fn an_installed_project_stays_when_the_list_drops_or_takes_it_down() {
    let installed = |repo: &str| repo != "owner/uninstalled";
    let list = [
        listed_project("owner/kept"),
        listed_project("owner/uninstalled"),
    ];
    // First look: only the installed one is kept, as the list has it.
    let first = keep_installed(&[], &list, installed);
    assert_eq!(first.len(), 1);
    assert_eq!(first[0].repo, "owner/kept");
    assert!(first[0].listing.nuked.is_none());
    // VIPortLive drops it: the copy stays, marked removed, so it can be played but not updated.
    let dropped = keep_installed(&first, &[], installed);
    assert_eq!(dropped.len(), 1);
    assert_eq!(dropped[0].repo, "owner/kept");
    assert_eq!(dropped[0].listing.nuked.as_deref(), Some(REMOVED_NOTE));
    // It is listed again: the list's own entry replaces the copy.
    let back = keep_installed(&dropped, &[listed_project("owner/kept")], installed);
    assert_eq!(back.len(), 1);
    assert!(back[0].listing.nuked.is_none());
    // Uninstalled: nothing is kept any more.
    let gone = keep_installed(&dropped, &[], |_| false);
    assert!(gone.is_empty());
}

#[cfg(test)]
fn test_project() -> Project {
    Project {
        listing: Listing::default(),
        name: "Test".into(),
        repo: "owner/test".into(),
        branch: None,
        gpu: Vec::new(),
        fps: None,
        render: None,
        verified: false,
        summary: String::new(),
        local_exe: None,
        archive_exe: None,
        custom: true,
        highlights: Vec::new(),
        blockers: Vec::new(),
    }
}

#[test]
fn existing_settings_default_to_unprotected_saves() {
    let settings: Saved = serde_json::from_str(r#"{"agent_access":true}"#).unwrap();
    assert!(!settings.save_protection);
    assert!(!Saved::default().save_protection);
}

#[test]
fn build_changes_only_read_the_active_save_when_enabled() {
    // Install and shared save folders are process-wide settings.
    const CHILD: &str = "VILAUNCHER_TEST_SAVE_PROTECTION";
    if std::env::var_os(CHILD).is_none() {
        let root =
            std::env::temp_dir().join(format!("vilauncher-save-opt-in-{}", std::process::id()));
        std::fs::create_dir(&root).unwrap();
        let result = Command::new(std::env::current_exe().unwrap())
            .env(CHILD, &root)
            .args([
                "--exact",
                "launcher::build_changes_only_read_the_active_save_when_enabled",
                "--nocapture",
            ])
            .output()
            .unwrap();
        std::fs::remove_dir_all(root).unwrap();
        assert!(
            result.status.success() && String::from_utf8_lossy(&result.stdout).contains("1 passed"),
            "{}",
            String::from_utf8_lossy(&result.stderr)
        );
        return;
    }
    let root = PathBuf::from(std::env::var_os(CHILD).unwrap());
    set_install_dir(root.to_str().unwrap());
    let project = Project {
        repo: "archive://fixture".into(),
        ..test_project()
    };
    let data = project_data(&project.repo);
    std::fs::create_dir_all(&data).unwrap();
    std::fs::write(data.join("active-save"), b"invalid").unwrap();
    let ctx = Ctx::new(|| {});
    let job = Arc::new(Mutex::new(Job::default()));
    let mut launch = test_launch(root.join("no-game"));
    for enabled in [false, true] {
        launch.save_protection = enabled;
        let update = install(&job, &ctx, &project, true, &mut launch).unwrap_err();
        let revert = rollback(&job, &ctx, &project, enabled).unwrap_err();
        if enabled {
            assert!(update.contains("Invalid active save profile"), "{update}");
            assert_eq!(update, revert);
        } else {
            assert!(
                update.contains("imported source folder is missing"),
                "{update}"
            );
            assert_eq!(revert, "No previous build is kept for this project.");
        }
    }
    assert!(!root.join("checkpoints").exists());
}

#[cfg(test)]
fn test_launch(dir: PathBuf) -> Launch {
    Launch {
        save_protection: false,
        game_dir: dir,
        keep_game_settings: false,
        series_s: true,
        scale: 0.5,
        output: OutputResolution::Default,
        extra: String::new(),
        use_script_defaults: false,
        foxhound_preset: false,
        fullscreen: false,
        warm_first: false,
        pipelines: false,
        args: Vec::new(),
        program_args: Vec::new(),
        graphics: GraphicsSettings {
            series_s: true,
            render_scale: 0.5,
            fix_8gb: true,
            bright_shadows: true,
            fullscreen: false,
            output: OutputResolution::Default,
            memory: MemorySaver::Normal,
        },
        gpu_vendor: Some("nvidia"),
        hardware: Default::default(),
        linko: linko::Mode::default(),
        fsr_dll: None,
        metalfx: None,
    }
}

#[test]
fn the_game_folder_is_found_again_with_every_file() {
    let root = std::env::temp_dir().join(format!("vilauncher-find-game-{}", std::process::id()));
    let _ = std::fs::remove_dir_all(&root);
    let real = root.join("real");
    std::fs::create_dir_all(&real).unwrap();
    for name in REQUIRED {
        std::fs::write(real.join(name), b"file").unwrap();
    }
    let mut launch = test_launch(root.clone());
    assert!(!game_files_ok(&launch.game_dir));
    fix_game_files(&mut launch, &|_| {}).unwrap();
    assert_eq!(launch.game_dir, real);
    assert!(game_files_ok(&launch.game_dir));
    std::fs::remove_dir_all(root).unwrap();
}

#[test]
fn an_out_of_memory_fix_lowers_and_records_the_settings() {
    let job = Arc::new(Mutex::new(Job::default()));
    let p = test_project();
    let mut launch = test_launch(PathBuf::from("x"));
    launch.graphics.series_s = false;
    launch.graphics.fix_8gb = false;
    launch.graphics.render_scale = 0.75;
    launch.graphics.output = OutputResolution::P2160;
    launch.series_s = false;
    launch.scale = 0.75;
    launch.output = OutputResolution::P2160;

    fix_graphics(&job, &p, &mut launch, true).unwrap();
    assert_eq!(launch.graphics.render_scale, 0.25);
    assert!(launch.graphics.fix_8gb && launch.graphics.series_s);
    assert_eq!(launch.graphics.output, OutputResolution::P1080);
    assert!(launch.extra.contains("VICTORY_TEXTURE_DROP_MIPS"));
    let saved = job.lock().unwrap().adjusted_graphics.take();
    assert_eq!(saved.map(|(_, g)| g.render_scale), Some(0.25));
}

#[test]
fn a_repo_switch_replaces_a_players_value_and_keeps_other_lines() {
    let merged = merge_switches(
        "VICTORY_OTHER=1\nVICTORY_BVH_BUILDER=1\nVICTORY_LAST=2",
        &[("VICTORY_BVH_BUILDER".into(), "0".into())],
    );
    assert_eq!(
        merged,
        "VICTORY_OTHER=1\nVICTORY_BVH_BUILDER=0\nVICTORY_LAST=2"
    );
    assert!(merged.contains("VICTORY_OTHER=1"));
}

#[test]
fn a_broken_cache_is_deleted_and_checked() {
    let p = Project {
        repo: format!("test/broken-cache-{}", std::process::id()),
        ..test_project()
    };
    let dir = workspace().join("cache").join(slug(&p.repo));
    let _ = std::fs::remove_dir_all(&dir);
    std::fs::create_dir_all(dir.join("pipelines")).unwrap();
    std::fs::write(dir.join("pipelines").join("host-pipelines.bin"), b"bad").unwrap();
    let job = Arc::new(Mutex::new(Job::default()));

    let done = fix_cache(&p, &job).unwrap();
    assert!(done.contains("Deleted"));
    assert!(!dir.exists());
}

/// Clears the read-only flag on every file under `dir`, so it can be deleted.
/// Windows needs this for git's read-only objects; `set_readonly(false)` is only ever applied to our own folders.
#[allow(clippy::permissions_set_readonly_false)]
fn clear_read_only(dir: &Path) {
    let Ok(entries) = std::fs::read_dir(dir) else {
        return;
    };
    for entry in entries.flatten() {
        let path = entry.path();
        if let Ok(meta) = std::fs::symlink_metadata(&path) {
            if meta.file_type().is_symlink() {
                continue;
            }
            if meta.is_dir() {
                clear_read_only(&path);
            }
            let mut perm = meta.permissions();
            if perm.readonly() {
                perm.set_readonly(false);
                let _ = std::fs::set_permissions(&path, perm);
            }
        }
    }
    if let Ok(meta) = std::fs::metadata(dir) {
        let mut perm = meta.permissions();
        if perm.readonly() {
            perm.set_readonly(false);
            let _ = std::fs::set_permissions(dir, perm);
        }
    }
}

/// Ends every process whose program lives under `dir` (the game and the runner).
fn stop_programs_under(dir: &Path) {
    crate::platform::stop_programs_under(dir);
}

/// Checks a program can run here: a native or script file, with its execute
/// bit, not under quarantine. Fixes what it can and says what the player can
/// do when it cannot. A macOS `.app` bundle is handed back as it is.
fn runnable(path: PathBuf) -> Result<PathBuf, String> {
    let bundle = path.extension().is_some_and(|ext| ext == "app") && path.is_dir();
    if !bundle && !path.is_file() {
        return Err(format!(
            "{} is missing: install the build again.",
            path.display()
        ));
    }
    if !bundle {
        if crate::platform::binary_kind(&path) == crate::platform::Binary::Windows
            && cfg!(target_os = "macos")
            && crate::runner::current().is_none()
        {
            let program = path.display();
            return Err(msg!(
                "{program} is a Windows program. Choose a runner (CrossOver or Wine) in Settings under Windows builds on this Mac, or build the project from source on macOS."
            ));
        }
        crate::platform::make_executable(&path);
        if crate::platform::is_quarantined(&path) {
            crate::platform::clear_quarantine(&path);
            if crate::platform::is_quarantined(&path) {
                return Err(format!(
                    "macOS still holds {} in quarantine. Allow it in System Settings > Privacy & Security, or run: xattr -dr com.apple.quarantine \"{}\"",
                    path.display(),
                    path.display()
                ));
            }
        }
    }
    Ok(path)
}

/// The program `p` runs with: its build (under whatever name the project gives it), or a
/// build already on this PC.
fn project_exe(p: &Project) -> Result<PathBuf, String> {
    let exe = p
        .archive_program()
        .or_else(|| p.local_exe.as_ref().map(PathBuf::from))
        .unwrap_or_else(|| installed_exe(&p.repo));
    if crate::platform::is_program(&exe) {
        Ok(exe)
    } else {
        Err("this project is not installed yet: press Install".into())
    }
}

/// Whether the PC has an NVIDIA card (the shaders are translated for its 32-lane waves then).
fn nvidia_card(l: &Launch) -> bool {
    l.hardware
        .gpus
        .iter()
        .any(|(vendor, _)| *vendor == Some("nvidia"))
}

/// The card LinkoArts build starts on: NVIDIA's or not, and its video memory.
fn linko_card(l: &Launch) -> linko::Card {
    linko::Card {
        nvidia: nvidia_card(l),
        vendor: linko::card_vendor(l.hardware.gpus.iter().map(|(vendor, _)| *vendor)),
        vram_gb: l.hardware.vram_gb,
    }
}

/// The environment victory.exe runs with, the same for the warm-up and for
/// Play: the project's own env vars (from its scripts/play.ps1) first, then
/// the mode, its data and cache folders, and the player's switches.
fn victory_env(c: &mut Command, p: &Project, l: &Launch) {
    if linko::is(&p.repo) {
        // The runner's `shaders`: as the build's shaders.ps1 sets it. Play sets its own (see `play`).
        let _ = linko::environment(c, false, &l.linko, &l.extra, linko_card(l));
        return;
    }
    if let Some(program) = p.archive_program() {
        if let Some(directory) = program.parent() {
            c.current_dir(directory);
            if !l.use_script_defaults {
                for (key, value) in build_zip::launch_defaults(directory) {
                    c.env(key, value);
                }
                // A fork's own launch .bat (RAZDA4A XEN.bat) carries its tuned settings.
                for (key, value) in build_zip::batch_defaults(directory) {
                    c.env(key, value);
                }
            }
        }
    }
    // The game's folder is always named, so the runtime never has to guess it (the player's own VICTORY_ lines below still win).
    c.env("VICTORY_GAME_DIR", &l.game_dir);
    if !l.use_script_defaults {
        for (k, v) in detect_launch_env(&repo_dir(&p.repo)) {
            c.env(&k, &v);
        }
    }
    if !l.keep_game_settings {
        if l.series_s {
            c.env("VICTORY_OWN_UPSCALER", "1");
            c.env("VICTORY_RENDER_SCALE", format!("{:.2}", l.scale));
        }
        if let Some(size) = l.output.dimensions() {
            c.env("VICTORY_OUTPUT", size);
        }
    }
    let data = project_data(&p.repo);
    let _ = std::fs::create_dir_all(&data);
    c.env("VICTORY_DATA_DIR", &data);
    c.env("VICTORY_CACHE_DIR", project_cache(&p.repo));
    for line in l.extra.lines() {
        if let Some((k, v)) = line.split_once('=') {
            let k = k.trim();
            // KLBF Lab's own switches (KLBF_FPS_CAP, KLBF_DSTORAGE_CACHE_MB...) as well as VICTORY_ ones.
            if script_preset::has_switch_prefix(k) && k != script_preset::OWN_STARTER_ONLY {
                c.env(k, v.trim());
            }
        }
    }
}

/// The F1 menu's file. The game writes it when a choice applies at the next Play; Neptune's own
/// launcher reads it the same way (`%LOCALAPPDATA%\ProjectNeptune\menu.txt`).
fn f1_menu_file() -> Option<PathBuf> {
    std::env::var_os("LOCALAPPDATA")
        .map(PathBuf::from)
        // On a Mac the game runs in a runner's bottle or prefix, and keeps the file there.
        .or_else(|| crate::runner::current().and_then(|runner| runner.local_app_data()))
        .map(|dir| dir.join("ProjectNeptune").join("menu.txt"))
}

fn f1_menu_text() -> Option<String> {
    std::fs::read_to_string(f1_menu_file()?).ok()
}

/// The `VICTORY_NAME=value` lines of the F1 menu's file, in order.
fn f1_menu_switches(text: &str) -> Vec<(String, String)> {
    text.lines()
        .filter_map(|line| {
            let (name, value) = line.trim().split_once('=')?;
            let valid = name.starts_with("VICTORY_")
                && name
                    .bytes()
                    .all(|b| b.is_ascii_uppercase() || b.is_ascii_digit() || b == b'_');
            valid.then(|| (name.to_string(), value.trim().to_string()))
        })
        .collect()
}

/// The RTX generation of a card's name (`NVIDIA GeForce RTX 4060` is 40); 0 when it names none.
fn rtx_generation(name: &str) -> u32 {
    let lower = name.to_ascii_lowercase();
    let Some(at) = lower.find("rtx") else {
        return 0;
    };
    if lower[..at]
        .chars()
        .last()
        .is_some_and(|c| c.is_ascii_alphanumeric())
    {
        return 0;
    }
    let rest = lower[at + 3..].trim_start();
    let digits: String = rest.chars().take_while(|c| c.is_ascii_digit()).collect();
    if rest[digits.len()..]
        .chars()
        .next()
        .is_some_and(|c| c.is_ascii_alphanumeric())
    {
        return 0;
    }
    let b = digits.as_bytes();
    match b {
        [g @ b'2'..=b'9', b'0', b'5'..=b'9', b'0'] => u32::from(g - b'0') * 10,
        _ => 0,
    }
}

fn extra_sets(extra: &str, name: &str, value: &str) -> bool {
    extra.lines().any(|line| {
        line.split_once('=')
            .is_some_and(|(k, v)| k.trim() == name && v.trim() == value)
    })
}

/// The DLSS and frame-generation switches for one run, set the way Neptune's own launcher sets them:
/// the F1 menu's saved choice, only on NVIDIA RTX cards, with NVIDIA's files in `dir`. The player's own
/// Launch options that name these switches win (nothing is set then). Returns the switches and, for the
/// run's log, why any were left off.
fn streamline_switches(
    menu: &[(String, String)],
    extra: &str,
    gpus: &[(Option<&str>, String)],
    windows: bool,
    series_s: bool,
    metalfx: bool,
    dir: &Path,
) -> (Vec<(String, String)>, Vec<String>) {
    let mut notes = Vec::new();
    let names_own = ["VICTORY_STREAMLINE_DIR", "VICTORY_DLSS", "VICTORY_FRAMEGEN"]
        .iter()
        .any(|name| {
            extra
                .lines()
                .any(|line| line.split_once('=').is_some_and(|(k, _)| k.trim() == *name))
        });
    if names_own {
        return (Vec::new(), notes);
    }
    let value = |name: &str| {
        menu.iter()
            .rev()
            .find(|(k, _)| k == name)
            .map(|(_, v)| v.as_str())
    };
    let dlss = value("VICTORY_DLSS") == Some("1");
    let mut frames: u32 = if value("VICTORY_FRAMEGEN") == Some("1") {
        value("VICTORY_FRAMEGEN_X")
            .and_then(|x| x.trim().parse::<u32>().ok())
            .filter(|x| *x >= 2)
            .map_or(1, |x| (x - 1).min(5))
    } else {
        0
    };
    if !dlss && frames == 0 {
        return (Vec::new(), notes);
    }
    let gen = gpus
        .iter()
        .filter(|(vendor, _)| *vendor == Some("nvidia"))
        .map(|(_, name)| rtx_generation(name))
        .max()
        .unwrap_or(0);
    let mut why: Option<String> = None;
    if metalfx {
        // A Mac through a runner: its D3DMetal runs DLSS upscaling on MetalFX, on any Apple GPU.
        if frames > 0 {
            notes.push("frame generation does not run through MetalFX: off".into());
            frames = 0;
        }
        if !dlss {
            why = Some("nothing left to turn on".into());
        }
    } else if !windows {
        why = Some("NVIDIA's files are checked on Windows only".into());
    } else if gen < 20 {
        why = Some("no NVIDIA RTX card found".into());
    } else {
        if frames > 0 && gen < 40 {
            notes.push("frame generation needs an RTX 40 or 50 card: off".into());
            frames = 0;
        }
        if frames > 1 && gen < 50 {
            notes.push("more than 2x needs an RTX 50 card: 2x".into());
            frames = 1;
        }
        let draw_threads = extra_sets(extra, "VICTORY_THIN", "1")
            || extra_sets(extra, "VICTORY_ASYNC_SUBMIT", "1");
        if frames > 0 && !draw_threads {
            notes.push(
                "frame generation needs Extra draw threads (VICTORY_THIN=1 in Launch options): off"
                    .into(),
            );
            frames = 0;
        }
        if frames > 0 && !dlss && !series_s {
            notes.push("frame generation on Series X needs DLSS upscaling as well: off".into());
            frames = 0;
        }
        if frames == 0 && !dlss {
            why = Some("nothing left to turn on".into());
        }
    }
    if why.is_none() {
        let files = crate::streamline::needed(frames > 0, dlss);
        // The player's own folder on a Mac has no Windows signature check behind it: the files must be there.
        why = if metalfx {
            crate::streamline::present(dir, &files)
        } else {
            crate::streamline::missing(dir, &files)
        };
    }
    if let Some(why) = why {
        notes.push(format!("DLSS and frame generation off: {why}"));
        return (Vec::new(), notes);
    }
    let mut env = vec![(
        "VICTORY_STREAMLINE_DIR".to_string(),
        dir.display().to_string(),
    )];
    if frames > 0 {
        env.push(("VICTORY_FRAMEGEN".into(), "1".into()));
        env.push(("VICTORY_FRAMEGEN_FRAMES".into(), frames.to_string()));
        env.push(("VICTORY_FRAMEGEN_X".into(), (frames + 1).to_string()));
    }
    if dlss {
        env.push(("VICTORY_DLSS".into(), "1".into()));
        if let Some(mode) = value("VICTORY_DLSS_MODE") {
            env.push(("VICTORY_DLSS_MODE".into(), mode.to_string()));
        }
    }
    if metalfx {
        notes.push(format!(
            "DLSS upscaling through MetalFX, with the Streamline files in {}; the runner's DLSS setting must be on (in CrossOver: the bottle's DLSS)",
            dir.display()
        ));
        return (env, notes);
    }
    let frame_gen = if frames > 0 {
        format!("{}x", frames + 1)
    } else {
        "off".into()
    };
    notes.push(format!(
        "using NVIDIA's Streamline: DLSS upscaling {}, frame generation {frame_gen}, NVIDIA's files in {}",
        if dlss { "on" } else { "off" },
        dir.display()
    ));
    (env, notes)
}

/// Sets this run's Streamline switches on `c` from the F1 menu's file `menu` (see [`streamline_switches`]),
/// logs why any are off, and returns the names it set so the next start can clear them.
fn set_streamline_switches(
    c: &mut Command,
    job: &Arc<Mutex<Job>>,
    l: &Launch,
    menu: &str,
) -> Vec<String> {
    // NVIDIA's files as "Get NVIDIA's files" keeps them (LinkoArts build's folder), when they are
    // there and checked; else the folder VILauncher and Neptune's launcher use.
    let dir = l.metalfx.clone().unwrap_or_else(|| {
        let ours = linko::nvidia_dir();
        let checked = crate::streamline::missing(&ours, &crate::streamline::needed(false, false));
        if checked.is_none() {
            ours
        } else {
            crate::streamline::default_dir()
        }
    });
    let (mut env, notes) = streamline_switches(
        &f1_menu_switches(menu),
        &l.extra,
        &l.hardware.gpus,
        l.hardware.windows,
        l.series_s,
        l.metalfx.is_some(),
        &dir,
    );
    // The FSR upscaler DLL (Settings › Graphics): only when DLSS upscaling is off, as in Neptune's launcher,
    // and not when the player's own Launch options name it. The runtime does not say when its DLL is
    // missing, so the launcher does.
    let dlss_on = env
        .iter()
        .any(|(name, value)| name == "VICTORY_DLSS" && value == "1")
        || extra_sets(&l.extra, "VICTORY_DLSS", "1");
    let names_fsr = l
        .extra
        .lines()
        .filter_map(|line| line.split_once('='))
        .any(|(k, _)| k.trim() == "VICTORY_FSR_DLL");
    let mut notes = notes;
    if let Some(path) = l.fsr_dll.as_ref() {
        if names_fsr {
            // The player's own line wins.
        } else if dlss_on {
            notes.push("the FSR upscaler DLL is not used while DLSS upscaling is on".into());
        } else if path.is_file() {
            env.push(("VICTORY_FSR_DLL".into(), path.display().to_string()));
        } else {
            notes.push(format!(
                "the upscaler DLL {} is not there: the title's FidelityFX upscaler has no file this run",
                path.display()
            ));
        }
    }
    let mut j = job.lock().unwrap();
    for note in notes {
        j.log.push(note);
    }
    drop(j);
    env.into_iter()
        .map(|(name, value)| {
            c.env(&name, value);
            name
        })
        .collect()
}

/// Runs the game. When the F1 menu saves a choice that applies at the next Play, the game is
/// closed (it saves first) and started again, so the player does not have to restart it.
/// At most a few restarts in one Play. Each start gets the menu's current Streamline switches.
fn run_until_f1_restart(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    c: &mut Command,
    l: &Launch,
    spawned: impl Fn(u32),
) -> Result<(), String> {
    use std::sync::atomic::{AtomicBool, Ordering};
    const RESTARTS_AT_MOST: u32 = 3;
    let history = job.lock().unwrap().play_stats.clone();
    let mut restarts = 0;
    let mut set_here: Vec<String> = Vec::new();
    loop {
        let menu = f1_menu_text();
        let before = menu.clone();
        for name in set_here.drain(..) {
            c.env_remove(name);
        }
        set_here = set_streamline_switches(c, job, l, menu.as_deref().unwrap_or(""));
        let finished = Arc::new(AtomicBool::new(false));
        let changed = Arc::new(AtomicBool::new(false));
        let watcher = {
            let (job, finished, changed) = (job.clone(), finished.clone(), changed.clone());
            std::thread::spawn(move || {
                while !finished.load(Ordering::Relaxed) {
                    std::thread::sleep(std::time::Duration::from_millis(500));
                    let pid = job.lock().unwrap().pid;
                    if let Some(pid) = pid {
                        if f1_menu_text() != before {
                            // Give the game time to finish writing the file, and check it still differs.
                            std::thread::sleep(std::time::Duration::from_millis(1500));
                            if finished.load(Ordering::Relaxed) || f1_menu_text() == before {
                                continue;
                            }
                            changed.store(true, Ordering::Relaxed);
                            crate::platform::stop_program(pid);
                            break;
                        }
                    }
                }
            })
        };
        let result = run_with(job, ctx, c, &spawned);
        // The process has exited: no pid is left for the watcher to end.
        job.lock().unwrap().pid = None;
        finished.store(true, Ordering::Relaxed);
        let _ = watcher.join();
        let stopped = job.lock().unwrap().stopped;
        if !changed.load(Ordering::Relaxed) {
            return result;
        }
        // The launcher closed the game for the F1 menu: that is not a crash, so nothing is reported for it.
        if stopped || restarts >= RESTARTS_AT_MOST {
            return Ok(());
        }
        restarts += 1;
        job.lock().unwrap().play_stats = history.clone();
        stage(
            job,
            ctx,
            msg_str!("Restarting the game to apply the F1 menu's choice"),
        );
    }
}

fn victory_help(exe: &Path, subcommand: &str) -> Option<String> {
    let mut command = Command::new(exe);
    command.args([subcommand, "--help"]);
    crate::runner::adapt(&mut command);
    hide_window(&mut command);
    let output = command.output().ok()?;
    output
        .status
        .success()
        .then(|| String::from_utf8_lossy(&output.stdout).into_owned())
}

/// Whether a program is a VIctory fork under any name: it exports the Agility SDK symbols
/// and its `run` command answers `--help`. Only then is it started with `run`.
fn is_victory_fork(exe: &Path) -> bool {
    crate::diagnose::exe_names_agility(exe) && victory_help(exe, "run").is_some()
}

/// Some forks open their pipeline bookkeeping files even before the first game run.
fn prepare_pipeline_cache(command: &Command) -> Result<(), String> {
    let Some(cache) = command.get_envs().find_map(|(key, value)| {
        (key == "VICTORY_CACHE_DIR")
            .then_some(value)
            .flatten()
            .filter(|path| !path.is_empty())
    }) else {
        return Ok(());
    };
    let cache = Path::new(cache);
    let folder = command
        .get_current_dir()
        .unwrap_or(Path::new("."))
        .join(cache)
        .join("pipelines");
    std::fs::create_dir_all(&folder).map_err(|error| {
        format!(
            "Could not create the pipeline cache folder {}: {error}",
            folder.display()
        )
    })
}

#[cfg(test)]
#[test]
fn pipeline_warm_up_creates_the_configured_cache_on_first_use() {
    let root =
        std::env::temp_dir().join(format!("vilauncher-pipeline-cache-{}", std::process::id()));
    let mut command = Command::new("victory.exe");
    command
        .current_dir(&root)
        .env("VICTORY_CACHE_DIR", "custom cache");
    prepare_pipeline_cache(&command).unwrap();
    prepare_pipeline_cache(&command).unwrap();
    assert!(root.join("custom cache").join("pipelines").is_dir());
    std::fs::remove_dir(root.join("custom cache").join("pipelines")).unwrap();
    std::fs::remove_dir(root.join("custom cache")).unwrap();
    std::fs::remove_dir(root).unwrap();
}

#[cfg(all(test, windows))]
#[test]
fn a_moved_game_folder_keeps_its_path_under_the_drive() {
    assert_eq!(
        folder_tail(Path::new(r"E:\Games\Scarlett")),
        Some(PathBuf::from(r"Games\Scarlett"))
    );
    assert_eq!(folder_tail(Path::new(r"E:\")), None);
    assert!(drive_connected(Path::new(r"C:\")));
    assert!(drive_connected(Path::new("relative")));
    assert_eq!(
        drive_connected(Path::new(r"Z:\Games\Scarlett")),
        Path::new(r"Z:\").exists()
    );
}

/// Fills the same shader cache as Play, using the commands the installed fork exposes.
fn warm(job: &Arc<Mutex<Job>>, ctx: &Ctx, p: &Project, l: &Launch) -> Result<(), String> {
    let (exe, _) = crate::platform::program_for(&runnable(project_exe(p)?)?);
    let files: Vec<PathBuf> = WARM_FILES
        .iter()
        .map(|f| l.game_dir.join(f))
        .filter(|f| f.is_file())
        .collect();
    if files.is_empty() {
        return Err("the game files were not found: choose their folder in Settings".into());
    }
    let translate = victory_help(&exe, "translate");
    let supports_flag = |help: &str, flag: &str| help.split_whitespace().any(|word| word == flag);
    let translate_cache = translate
        .as_deref()
        .filter(|help| supports_flag(help, "--cache"));
    let mut commands = Vec::new();
    let mut shaders = Command::new(&exe);
    if let Some(help) = translate_cache {
        shaders.args(["translate", "--cache"]);
        if l.pipelines && supports_flag(help, "--pipelines") {
            shaders.arg("--pipelines");
        }
    } else if victory_help(&exe, "shaders").is_some() {
        shaders.arg("shaders");
    } else {
        return Err(
            "This build offers neither translate --cache nor shaders for shader warm-up.".into(),
        );
    }
    shaders.args(&files);
    commands.push(shaders);
    if l.pipelines && !translate_cache.is_some_and(|help| supports_flag(help, "--pipelines")) {
        if victory_help(&exe, "warm").is_some_and(|help| supports_flag(&help, "--used")) {
            let mut pipelines = Command::new(&exe);
            pipelines.args(["warm", "--used"]);
            commands.push(pipelines);
        } else {
            job.lock().unwrap().log.push(
                "This build does not expose a supported pipeline warm-up. Warming shaders only."
                    .into(),
            );
        }
    }
    stage(
        job,
        ctx,
        if l.pipelines {
            msg_str!("Warming up shaders and pipelines (this can take hours)")
        } else {
            msg_str!("Warming up shaders (the first time takes minutes)")
        },
    );
    for mut command in commands {
        victory_env(&mut command, p, l);
        if command.get_args().next().is_some_and(|arg| arg == "warm") {
            prepare_pipeline_cache(&command)?;
        }
        job.lock().unwrap().stoppable = true;
        let result = run_with(job, ctx, &mut command, |pid| {
            job.lock().unwrap().pid = Some(pid)
        });
        let stopped = {
            let mut j = job.lock().unwrap();
            j.stoppable = false;
            j.pid = None;
            j.stopped
        };
        if stopped {
            return Err("stopped".into());
        }
        result?;
    }
    Ok(())
}

/// The mark of the last translation ahead, in the project's cache: the [`shader_stamp`] it was made for.
const SHADERS_AHEAD_MARK: &str = "shaders-ahead.txt";
/// The pipelines runs wrote down (`VICTORY_PIPELINE_BOOK=1`), and the mark of the last `victory warm`
/// that made them, both in the cache's `pipelines` folder (where `victory warm` keeps its own files).
const PIPELINE_BOOK: &str = "known-pipelines.bin";
const PIPELINES_WARMED_MARK: &str = "warmed.txt";

/// The preparation KLBF Lab's play.ps1 does before each start, for any build that offers its commands:
/// the game's shaders translated ahead once per translator (`victory shaders`), then the pipelines earlier
/// runs wrote down made ahead into the driver's cache (`victory warm`), only when runs wrote down new ones.
/// Without it the game translates and compiles while it plays: stutter, and on KLBF Lab black screens.
/// A step that fails or is missing is logged and Play goes on; the player's Stop stops Play.
fn prepare_ahead(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    l: &Launch,
    exe: &Path,
) -> Result<(), String> {
    let cache = project_cache(&p.repo);
    let rpf = l.game_dir.join("shaders.rpf");
    let ours = linko::is(&p.repo);
    // The player's own warm-up (Settings) translated them already for this Play.
    if !l.warm_first && rpf.is_file() && victory_help(exe, "shaders").is_some() {
        let mut command = Command::new(exe);
        command.arg("shaders");
        if ours {
            // The four files the build's own shaders.ps1 gives the runner.
            command.args(
                WARM_FILES
                    .iter()
                    .map(|f| l.game_dir.join(f))
                    .filter(|f| f.is_file()),
            );
        } else {
            command.arg(&rpf);
        }
        victory_env(&mut command, p, l);
        let stamp = shader_stamp(exe, &command);
        let mark = cache.join(SHADERS_AHEAD_MARK);
        let mut have = std::fs::read_to_string(&mark).unwrap_or_default();
        // A cache the build's own scripts filled before the launcher was used has no mark: it is
        // taken as made for this runner, so the first Play does not translate everything again.
        if ours && have.is_empty() && cache.join("shaders").is_dir() {
            if let Some(stamp) = &stamp {
                let _ = std::fs::write(&mark, stamp);
                have = stamp.clone();
                job.lock().unwrap().log.push(format!(
                    "The shader cache in {} was made earlier: it is used as it is.",
                    cache.display()
                ));
            }
        }
        if stamp.as_deref() != Some(have.trim()) {
            stage(
                job,
                ctx,
                msg_str!("Preparing the game's shaders for this build (once per build)"),
            );
            match run_stoppable(job, ctx, &mut command)? {
                Ok(()) => {
                    if let Some(stamp) = stamp {
                        let _ = std::fs::create_dir_all(&cache);
                        let _ = std::fs::write(&mark, stamp);
                    }
                }
                Err(error) => job.lock().unwrap().log.push(format!(
                    "Translating the shaders ahead failed ({error}); they are translated while playing instead."
                )),
            }
        }
    }
    let pipelines = cache.join("pipelines");
    // LinkoArts build was measured without the runner's `warm`: that step is left out for it.
    if !ours
        && warm_needed(
            &pipelines.join(PIPELINE_BOOK),
            &pipelines.join(PIPELINES_WARMED_MARK),
        )
        && victory_help(exe, "warm").is_some()
    {
        stage(
            job,
            ctx,
            msg_str!("Preparing the pipelines of earlier runs (only new ones)"),
        );
        let mut command = Command::new(exe);
        command.arg("warm");
        victory_env(&mut command, p, l);
        prepare_pipeline_cache(&command)?;
        match run_stoppable(job, ctx, &mut command)? {
            Ok(()) => {
                // Only its time counts (warm_needed).
                let _ = std::fs::write(pipelines.join(PIPELINES_WARMED_MARK), "warmed\n");
            }
            Err(error) => job.lock().unwrap().log.push(format!(
                "Making the pipelines ahead stopped early ({error}); the rest are made while playing."
            )),
        }
    }
    Ok(())
}

/// Runs `command` as a step the player may stop. The outer error is the player's Stop (Play ends
/// there); the inner one is the step's own failure.
fn run_stoppable(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    command: &mut Command,
) -> Result<Result<(), String>, String> {
    job.lock().unwrap().stoppable = true;
    let result = run_with(job, ctx, command, |pid| job.lock().unwrap().pid = Some(pid));
    let stopped = {
        let mut j = job.lock().unwrap();
        j.stoppable = false;
        j.pid = None;
        j.stopped
    };
    if stopped {
        return Err("stopped".into());
    }
    Ok(result)
}

/// What the translations ahead depend on, as KLBF Lab's play.ps1 keys them: the build's translator
/// (`victory shader-fingerprint` where the build has it, else the program's size and time), and the two
/// switches that change what is translated. `None` when the program cannot be read.
fn shader_stamp(exe: &Path, command: &Command) -> Option<String> {
    let translator = victory_output(exe, &["shader-fingerprint"])
        .map(|out| out.trim().to_owned())
        .filter(|id| {
            (1..=64).contains(&id.len()) && id.bytes().all(|byte| byte.is_ascii_hexdigit())
        })
        .map(|id| format!("translator|{id}"))
        .or_else(|| {
            let meta = std::fs::metadata(exe).ok()?;
            let modified = meta
                .modified()
                .ok()?
                .duration_since(std::time::UNIX_EPOCH)
                .ok()?;
            Some(format!("{}|{}", meta.len(), modified.as_nanos()))
        })?;
    let switch = |name: &str| {
        command
            .get_envs()
            .find(|(key, _)| *key == name)
            .and_then(|(_, value)| value)
            .map(|value| value.to_string_lossy().into_owned())
            .unwrap_or_default()
    };
    Some(format!(
        "{translator}|probe={}|rays={}",
        switch("VICTORY_PROBE_RAYS"),
        switch("VICTORY_BVH_BUILDER")
    ))
}

/// Whether `victory warm` has work: runs wrote down pipelines (`book`) after the last warm (`mark`).
fn warm_needed(book: &Path, mark: &Path) -> bool {
    let modified = |path: &Path| std::fs::metadata(path).and_then(|meta| meta.modified());
    match (modified(book), modified(mark)) {
        (Err(_), _) => false,
        (Ok(_), Err(_)) => true,
        (Ok(book), Ok(mark)) => book > mark,
    }
}

/// The output of `exe args`, when it ran and succeeded. No window.
fn victory_output(exe: &Path, args: &[&str]) -> Option<String> {
    let mut command = Command::new(exe);
    command.args(args).stdin(Stdio::null());
    crate::runner::adapt(&mut command);
    hide_window(&mut command);
    let output = command.output().ok()?;
    output
        .status
        .success()
        .then(|| String::from_utf8_lossy(&output.stdout).into_owned())
}

#[cfg(test)]
#[test]
fn pipelines_are_made_ahead_only_after_runs_wrote_new_ones() {
    let dir = std::env::temp_dir().join(format!("vilauncher-warm-needed-{}", std::process::id()));
    std::fs::create_dir_all(&dir).unwrap();
    let (book, mark) = (dir.join(PIPELINE_BOOK), dir.join(PIPELINES_WARMED_MARK));
    assert!(!warm_needed(&book, &mark), "no book: nothing to make");
    std::fs::write(&book, b"1").unwrap();
    assert!(warm_needed(&book, &mark), "a book never warmed");
    std::fs::write(&mark, b"1").unwrap();
    let later = std::time::SystemTime::now() + std::time::Duration::from_secs(60);
    std::fs::File::options()
        .write(true)
        .open(&mark)
        .unwrap()
        .set_modified(later)
        .unwrap();
    assert!(!warm_needed(&book, &mark), "warmed after the book");
    std::fs::File::options()
        .write(true)
        .open(&book)
        .unwrap()
        .set_modified(later + std::time::Duration::from_secs(60))
        .unwrap();
    assert!(warm_needed(&book, &mark), "runs wrote new pipelines since");
    std::fs::remove_dir_all(dir).unwrap();
}

/// Every required game file is in `dir`.
/// The game's program must be a Windows program, which starts with "MZ". A damaged copy, or
/// another file under the game's name, does not; the game's loader then fails with
/// "malformed image". Returns the message for the player when it does not. A missing file
/// is left to the file check.
fn game_program_problem(dir: &Path) -> Option<String> {
    let path = dir.join(EXE_NAME);
    let mut magic = [0u8; 2];
    let read = std::fs::File::open(&path)
        .and_then(|mut file| std::io::Read::read_exact(&mut file, &mut magic));
    match read {
        Ok(()) if &magic == b"MZ" => None,
        Ok(()) => Some(msg!(
            "The game's program {path} is not a Windows program, so the game cannot load it. Copy the game files again from your own copy, then press Play.",
            path = path.display()
        )),
        Err(_) => None,
    }
}

fn game_files_ok(dir: &Path) -> bool {
    REQUIRED.iter().all(|name| game_file_here(&dir.join(name)))
}

/// A file of the game that is there and not empty: a folder of empty files with the game's
/// names (found on the desktop by the search, 23 Dec 2026, before the real copy) is no game.
fn game_file_here(path: &Path) -> bool {
    std::fs::metadata(path).is_ok_and(|m| m.is_file() && m.len() > 0)
}

/// Finds the game folder again: in the chosen folder, under it, on another drive under
/// the same path, else anywhere on the drives. Accepts only a folder with every file.
fn fix_game_files(l: &mut Launch, log: &dyn Fn(String)) -> Result<String, String> {
    let chosen = l.game_dir.clone();
    log(format!(
        "Searching for the game files from {} onwards.",
        chosen.display()
    ));
    let mut candidates = Vec::new();
    if chosen.is_dir() {
        candidates.extend(find_game_in(&chosen, 3));
    }
    candidates.extend(find_moved_game(&chosen));
    for root in crate::platform::game_search_roots() {
        candidates.extend(find_game_in(&root, 3));
    }
    for candidate in candidates {
        if game_files_ok(&candidate) {
            l.game_dir = candidate.clone();
            log(format!(
                "Every required file is in {}.",
                candidate.display()
            ));
            return Ok(format!(
                "Found the game in {} and checked every required file.",
                candidate.display()
            ));
        }
    }
    Err(
        msg_str!("No folder with every required game file was found. Choose it with Browse.")
            .into(),
    )
}

/// Installs the missing build tools with the system's own installer and looks again.
fn install_missing_tools(job: &Arc<Mutex<Job>>, ctx: &Ctx) -> Result<(), String> {
    let have = tools::detect();
    if have.ready() {
        return Ok(());
    }
    if !tools::has_manager() {
        return Err(install_by_hand());
    }
    for step in tools::install_steps(&have) {
        let what = step.what;
        stage(job, ctx, &msg!("Installing {what} (this can take a while)"));
        if step.program == "winget" {
            install_with_winget(job, ctx, what, &step.args)?;
            continue;
        }
        let mut c = Command::new(step.program);
        c.args(&step.args);
        run(job, ctx, &mut c).map_err(|error| format!("{what}: {error}"))?;
        if step.opens_installer {
            // Apple's installer returns at once and asks the player in its own window;
            // wait for the tools to answer rather than for the command.
            stage(
                job,
                ctx,
                msg_str!("Waiting for the Command Line Tools installer"),
            );
            if !tools::wait_until_installed(what, 900) {
                return Err(msg!(
                    "the {what} installer was not finished (its window may still be open). Run Install missing tools again when it is."
                ));
            }
        }
    }
    // Rustup can be present while its stable toolchain is not, and then cargo never appears.
    if tools::detect().cargo.is_none() {
        if let Some(rustup) = tools::rustup() {
            stage(job, ctx, "Setting up the stable Rust toolchain");
            let mut c = Command::new(rustup);
            c.args(["default", "stable"]);
            run(job, ctx, &mut c).map_err(|error| format!("Rust: {error}"))?;
        }
    }
    Ok(())
}

/// One winget install. "Already installed" is not a failure (the look-again decides), and
/// a damaged package list is reset and the install tried once more.
fn install_with_winget(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    what: &str,
    args: &[String],
) -> Result<(), String> {
    let mut c = Command::new("winget");
    c.args(args);
    match run(job, ctx, &mut c) {
        Ok(()) => Ok(()),
        Err(error) if tools::winget_already_installed(&error) => {
            job.lock()
                .unwrap()
                .log
                .push(format!("{what} is already installed; checking it."));
            Ok(())
        }
        Err(error) => {
            job.lock()
                .unwrap()
                .log
                .push(format!("{what}: winget failed ({error}); retrying once."));
            stage(
                job,
                ctx,
                "Resetting winget's package list, then trying again",
            );
            let mut reset = Command::new("winget");
            reset.args(["source", "reset", "--force"]);
            let _ = run(job, ctx, &mut reset);
            let mut again = Command::new("winget");
            again.args(args);
            match run(job, ctx, &mut again) {
                Ok(()) => Ok(()),
                Err(error) if tools::winget_already_installed(&error) => Ok(()),
                Err(error) => Err(format!(
                    "{what}: {error}. Install {what} by hand from {} and press Fix again.",
                    tools::manual_install_page(what)
                )),
            }
        }
    }
}

/// What to install by hand, on this system.
fn install_by_hand() -> String {
    #[cfg(windows)]
    {
        "winget (the Windows package manager) is not on this PC. Install them by hand: git-scm.com, rustup.rs and the Visual Studio Build Tools (Desktop development with C++).".into()
    }
    #[cfg(target_os = "macos")]
    {
        "Install them by hand: `xcode-select --install` in Terminal, then GitHub Desktop or Homebrew's git, then rustup from rustup.rs.".into()
    }
    #[cfg(all(unix, not(target_os = "macos")))]
    {
        "Install git, Rust and a C++ toolchain with the system's package manager.".into()
    }
}

fn fix_tools(job: &Arc<Mutex<Job>>, ctx: &Ctx) -> Result<String, String> {
    install_missing_tools(job, ctx)?;
    let have = tools::detect();
    if have.ready() {
        Ok(format!(
            "Git, Rust and the {} are installed and answer{}. The installed git is {}.",
            tools::BUILD_TOOLS,
            if cfg!(windows) { "" } else { " on this Mac" },
            tools::git_version().unwrap_or_else(|| "git".into())
        ))
    } else {
        let missing = have.missing();
        Err(format!(
            "these tools still do not answer: {}. {}",
            missing.join(", "),
            tools::by_hand_hint(&missing)
        ))
    }
}

fn fix_build(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    l: &mut Launch,
) -> Result<String, String> {
    if project_exe(p).is_ok() {
        return Ok("The build and its program are still there.".into());
    }
    stage(job, ctx, msg_str!("Rebuilding the missing program"));
    install(job, ctx, p, project_installed(&p.repo), l)?;
    // The build just ran, so a missing program is not "not installed": the file is gone
    // (antivirus often removes a new program) or the build left it elsewhere.
    let expected = installed_exe(&p.repo);
    let found = project_exe(p).map_err(|_| {
        format!(
            "The build finished, but its program is not at {}. Check whether antivirus removed it, then press Fix and verify again.",
            expected.display()
        )
    })?;
    let (exe, _) = crate::platform::program_for(&found);
    let mut c = Command::new(&exe);
    c.arg("--version");
    hide_window(&mut c);
    let answers = c.output().is_ok_and(|out| out.status.success());
    if !answers {
        return Err(format!(
            "{} was rebuilt but did not answer --version.",
            exe.display()
        ));
    }
    Ok(format!(
        "Rebuilt and checked that {} answers.",
        exe.display()
    ))
}

/// The opt-in "Clear shader cache": the one fix the player asked for, run through the
/// same step as Fix and verify (`apply_finding`), so its log and result read the same.
fn clear_shader_cache_job(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    l: &mut Launch,
) -> Result<(), String> {
    stage(job, ctx, msg_str!("Clearing the shader cache"));
    // The fix does not need the program; a missing one is passed as an empty path.
    let exe = project_exe(p).unwrap_or_default();
    let finding = diagnose::Finding {
        title: "The player asked to clear the shader cache.".to_string(),
        detail: "Deletes what is inside the project's cache folder and checks that it is empty; the next Play fills it again.".to_string(),
        fix: Some(diagnose::FIX_CLEAR_SHADER_CACHE),
        heavy: false,
        data: None,
        advice: None,
    };
    apply_finding(job, ctx, p, l, &exe, &finding).map(|_| ())
}

/// Clears the project's shader cache folder (the one `VICTORY_CACHE_DIR` names) and checks it.
fn clear_shader_cache(p: &Project) -> Result<String, String> {
    let dir = project_cache(&p.repo);
    let root = cache_parent(&p.repo, &dir);
    let bytes = crate::shader_cache::clear(&root, &dir)?;
    Ok(format!(
        "Cleared {:.1} MB from {} and checked it is empty; the next Play fills it again.",
        bytes as f64 / 1_000_000.0,
        dir.display()
    ))
}

fn fix_cache(p: &Project, job: &Arc<Mutex<Job>>) -> Result<String, String> {
    let dir = project_cache(&p.repo);
    if !dir.exists() {
        return Ok("The cache folder was already gone.".into());
    }
    remove_tree_forcibly(&dir, &|line| job.lock().unwrap().log.push(line))?;
    if dir.exists() && std::fs::read_dir(&dir).is_ok_and(|mut d| d.next().is_some()) {
        return Err(format!("{} is still not empty.", dir.display()));
    }
    Ok(format!(
        "Deleted {}; it is rebuilt on the next Play.",
        dir.display()
    ))
}

/// Clears macOS's quarantine flag from the build and checks it is gone.
fn fix_quarantine(exe: &Path) -> Result<String, String> {
    if !crate::platform::is_quarantined(exe) {
        return Ok(format!("{} is no longer in quarantine.", exe.display()));
    }
    crate::platform::clear_quarantine(exe);
    if crate::platform::is_quarantined(exe) {
        return Err(format!(
            "{} is still in quarantine. Allow it in System Settings > Privacy & Security, or run: xattr -dr com.apple.quarantine \"{}\"",
            exe.display(),
            exe.display()
        ));
    }
    Ok(format!(
        "Cleared the quarantine flag from {} and checked it.",
        exe.display()
    ))
}

/// Sets the execute bit on the build and checks the system sees it.
fn fix_exec_bit(exe: &Path) -> Result<String, String> {
    #[cfg(unix)]
    {
        crate::platform::make_executable(exe);
        use std::os::unix::fs::PermissionsExt;
        let mode = exe
            .metadata()
            .map_err(|error| error.to_string())?
            .permissions()
            .mode();
        if mode & 0o111 == 0 {
            return Err(format!(
                "{} still is not executable (mode {mode:o}).",
                exe.display()
            ));
        }
        Ok(format!(
            "Set the execute bit on {} and checked it.",
            exe.display()
        ))
    }
    #[cfg(not(unix))]
    {
        let _ = exe;
        Ok("The system has no execute bit.".into())
    }
}

/// Clears read-only flags and proves both folders can be written.
fn fix_permissions(p: &Project) -> Result<String, String> {
    let data = project_data(&p.repo);
    let cache = project_cache(&p.repo);
    clear_read_only(&data);
    clear_read_only(&cache);
    if !diagnose::writable(&data) {
        return Err(format!("{} is still not writable.", data.display()));
    }
    if !diagnose::writable(&cache) {
        return Err(format!("{} is still not writable.", cache.display()));
    }
    Ok(format!(
        "Cleared read-only flags and wrote a probe in {} and {}.",
        data.display(),
        cache.display()
    ))
}

fn free_bytes(dir: &Path) -> Option<u64> {
    crate::platform::free_bytes(dir)
}

fn fix_disk(p: &Project, job: &Arc<Mutex<Job>>) -> Result<String, String> {
    let ws = workspace();
    let before = free_bytes(&ws);
    let keep = slug(&p.repo);
    let mut freed = Vec::new();
    if let Ok(entries) = std::fs::read_dir(cache_root()) {
        for entry in entries.flatten() {
            let name = entry.file_name().to_string_lossy().to_string();
            if name == keep || name == "agility" || !entry.file_type().is_ok_and(|t| t.is_dir()) {
                continue;
            }
            remove_tree_forcibly(&entry.path(), &|line| job.lock().unwrap().log.push(line))?;
            freed.push(name);
        }
    }
    let Some(after) = free_bytes(&ws) else {
        return Ok(format!("Removed {} old shader cache(s).", freed.len()));
    };
    let minimum = 6 * 1024 * 1024 * 1024u64;
    if after < minimum && before.is_some_and(|before| after <= before) {
        return Err(format!(
            "the install drive still has only {:.1} GB free.",
            after as f64 / 1024.0 / 1024.0 / 1024.0
        ));
    }
    Ok(format!(
        "Removed {} old shader cache(s); the install drive now has {:.1} GB free.",
        freed.len(),
        after as f64 / 1024.0 / 1024.0 / 1024.0
    ))
}

/// Sets `K=V` lines in a switch block, replacing an existing value of the same name.
fn merge_switches(existing: &str, pairs: &[(String, String)]) -> String {
    let mut lines: Vec<String> = existing
        .lines()
        .filter(|line| !line.trim().is_empty())
        .map(str::to_string)
        .collect();
    for (name, value) in pairs {
        let wanted = format!("{name}={value}");
        let prefix = format!("{name}=");
        if let Some(line) = lines
            .iter_mut()
            .find(|line| line.trim_start().starts_with(&prefix))
        {
            *line = wanted;
        } else {
            lines.push(wanted);
        }
    }
    lines.join("\n")
}

/// Adds a switch the project's own docs recommend, then reads it back from the launch block.
fn fix_repo_switch(
    job: &Arc<Mutex<Job>>,
    p: &Project,
    l: &mut Launch,
    data: Option<&str>,
) -> Result<String, String> {
    let pairs: Vec<(String, String)> = data
        .unwrap_or("")
        .lines()
        .filter_map(|line| line.split_once('='))
        .map(|(name, value)| (name.to_string(), value.to_string()))
        .collect();
    if pairs.is_empty() {
        return Err("the repo's switch line could not be read.".into());
    }
    l.extra = merge_switches(&l.extra, &pairs);
    let mut added = Vec::new();
    for (name, value) in &pairs {
        let wanted = format!("{name}={value}");
        if !l.extra.lines().any(|line| line.trim() == wanted) {
            return Err(format!("{wanted} did not stay in the launch switches."));
        }
        added.push(wanted);
    }
    {
        let mut job = job.lock().unwrap();
        match &mut job.adjusted_switches {
            Some((repo, pending)) if repo == &p.repo => {
                for (name, value) in &pairs {
                    if let Some(slot) = pending.iter_mut().find(|(have, _)| have == name) {
                        slot.1 = value.clone();
                    } else {
                        pending.push((name.clone(), value.clone()));
                    }
                }
            }
            slot => *slot = Some((p.repo.clone(), pairs.clone())),
        }
    }
    Ok(format!(
        "Set {} from the project's own notes and read it back; saved for the next Play.",
        added.join(", ")
    ))
}

/// Lowers the settings a crash needs, then checks that the result is below the limits.
fn fix_graphics(
    job: &Arc<Mutex<Job>>,
    p: &Project,
    l: &mut Launch,
    memory: bool,
) -> Result<String, String> {
    let before = l.graphics;
    let mut g = before;
    if memory {
        g.render_scale = g.render_scale.min(0.25);
        if g.output.height().is_some_and(|height| height > 1080) {
            g.output = OutputResolution::P1080;
        }
        // The memory saver gives idle memory back sooner: what out-of-memory crashes need.
        g.memory = g.memory.max(MemorySaver::Light);
    } else {
        g.render_scale = (g.render_scale - 0.15).max(0.25);
    }
    g.fix_8gb = true;
    g.series_s = true;
    if g == before {
        return Ok(format!(
            "The settings were already safe (render scale {:.2}).",
            g.render_scale
        ));
    }
    if g.render_scale > before.render_scale || !g.fix_8gb || !g.series_s {
        return Err("The lowered settings did not pass the check.".into());
    }
    l.graphics = g;
    l.series_s = g.series_s;
    l.scale = g.render_scale;
    l.output = g.output;
    if !l.extra.contains("VICTORY_TEXTURE_DROP_MIPS") {
        l.extra
            .push_str("\nVICTORY_TEXTURE_DROP_MIPS=2\nVICTORY_NULL_COLOR=grey");
    }
    if g.memory != before.memory {
        // This run's switches were made from the old level: add the new one's (later lines win).
        l.extra.push_str(&g.memory.lines());
    }
    job.lock().unwrap().adjusted_graphics = Some((p.repo.clone(), g));
    Ok(format!(
        "Render scale {:.2} -> {:.2}, Series S, texture fix on, output {:?}, memory saver {:?}; saved for the next Play.",
        before.render_scale, g.render_scale, g.output, g.memory
    ))
}

fn open_driver_page(vendor: Option<&str>) -> Result<String, String> {
    let url = match vendor {
        Some("nvidia") => "https://www.nvidia.com/Download/index.aspx",
        Some("amd") => "https://www.amd.com/en/support",
        Some("intel") => "https://www.intel.com/content/www/us/en/download-center/home.html",
        _ => "https://www.microsoft.com/en-us/windows/windows-update",
    };
    open_url(url)?;
    Ok(format!("Opened {url}; install what the maker offers."))
}

fn open_url(url: &str) -> Result<(), String> {
    crate::platform::open_url(url)
}

/// Runs one finding's fix with every check logged. `Ok(None)` is a finding with no automatic fix.
fn apply_finding(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    l: &mut Launch,
    exe: &Path,
    finding: &diagnose::Finding,
) -> Result<Option<String>, String> {
    let Some(id) = finding.fix else {
        job.lock()
            .unwrap()
            .log
            .push(format!("Warning: {} {}", finding.title, finding.detail));
        return Ok(None);
    };
    job.lock().unwrap().log.push(format!(
        "Fix and verify: {} {}",
        finding.title, finding.detail
    ));
    ctx.request_repaint();
    let logger = |line: String| {
        job.lock().unwrap().log.push(line);
        ctx.request_repaint();
    };
    let done = match id {
        diagnose::FIX_AGILITY => diagnose::fix_logging(
            id,
            exe,
            &repo_dir(&p.repo),
            &workspace().join("cache").join("agility"),
            &logger,
        ),
        diagnose::FIX_GAME_FILES => fix_game_files(l, &logger),
        diagnose::FIX_TOOLS => fix_tools(job, ctx),
        diagnose::FIX_BUILD => fix_build(job, ctx, p, l),
        diagnose::FIX_CACHE => fix_cache(p, job),
        diagnose::FIX_CLEAR_SHADER_CACHE => clear_shader_cache(p),
        diagnose::FIX_PERMISSIONS => fix_permissions(p),
        diagnose::FIX_DISK => fix_disk(p, job),
        diagnose::FIX_GRAPHICS_MEMORY => fix_graphics(job, p, l, true),
        diagnose::FIX_GRAPHICS_DEVICE => fix_graphics(job, p, l, false),
        diagnose::FIX_DRIVER_PAGE => open_driver_page(l.gpu_vendor),
        diagnose::FIX_REPO_SWITCH => fix_repo_switch(job, p, l, finding.data.as_deref()),
        diagnose::FIX_QUARANTINE => fix_quarantine(exe),
        diagnose::FIX_EXEC_BIT => fix_exec_bit(exe),
        _ => Err(format!("There is no fix called {id}.")),
    }
    .map(Some)
    .map_err(|error| format!("{} {error}", finding.title));
    if let Err(error) = &done {
        job.lock()
            .unwrap()
            .log
            .push(format!("Could not fix: {error}"));
    }
    done
}

/// Checks `p` for every known problem, runs each fix that `all` allows and checks the result.
fn run_fixes(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    l: &mut Launch,
    all: bool,
) -> Result<(), String> {
    let exe = project_exe(p)?;
    let ws = workspace();
    let data = project_data(&p.repo);
    let cache = project_cache(&p.repo);
    let last_log = job.lock().unwrap().last_log.clone();
    let check = diagnose::Check {
        exe: &exe,
        game_dir: &l.game_dir,
        repo_dir: &repo_dir(&p.repo),
        data: &data,
        cache: &cache,
        last_log: &last_log,
        switches: &l.extra,
        installed: true,
        game_ok: game_files_ok(&l.game_dir),
        unplugged: !drive_connected(&l.game_dir),
        slow: all,
        free_bytes: all.then(|| free_bytes(&ws)).flatten(),
        gpu: l.gpu_vendor,
        hardware: Some(&l.hardware),
    };
    let findings = diagnose::preflight(&check);
    if findings.is_empty() {
        job.lock()
            .unwrap()
            .log
            .push("No known problem was found.".to_string());
        return Ok(());
    }
    let mut tried = 0;
    let mut failures = Vec::new();
    for finding in &findings {
        if finding.heavy && !all {
            job.lock().unwrap().log.push(format!(
                "Left for Fix and verify (heavy): {}",
                finding.title
            ));
            continue;
        }
        // A standalone program can run without the game folder, and without the Agility
        // SDK when it does not name it; the others cannot.
        if p.runs_standalone()
            && (finding.fix == Some(diagnose::FIX_GAME_FILES)
                || (finding.fix == Some(diagnose::FIX_AGILITY)
                    && !diagnose::exe_names_agility(&exe)))
        {
            continue;
        }
        tried += 1;
        match apply_finding(job, ctx, p, l, &exe, finding) {
            Ok(Some(done)) => job
                .lock()
                .unwrap()
                .log
                .push(format!("Fixed and checked: {done}")),
            Ok(None) => {}
            Err(error) => failures.push(error),
        }
        ctx.request_repaint();
    }
    if failures.is_empty() {
        job.lock().unwrap().log.push(format!(
            "Verified: {tried} problem(s) fixed or checked; every check passed."
        ));
        Ok(())
    } else {
        Err(failures.join(" | "))
    }
}

/// Full Fix and verify: rebuild first if the program is gone, then every other fix.
fn fix_known_problems(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    l: &mut Launch,
) -> Result<(), String> {
    stage(job, ctx, msg_str!("Checking every known problem"));
    if linko::is(&p.repo) {
        if project_exe(p).is_err() {
            linko::install(job, ctx, false)?;
        }
        return linko_check(job, l);
    }
    if project_exe(p).is_err() {
        let done = fix_build(job, ctx, p, l)?;
        job.lock()
            .unwrap()
            .log
            .push(format!("Fixed and checked: {done}"));
    }
    run_fixes(job, ctx, p, l, true)
}

/// Whether a build's `play --help` is the play command of VIctory's NVIDIA builds and the forks
/// with their code: the one that applies the F1 menu's `victory-settings.txt` at every start and restarts the
/// game for it. Told from the program itself, so a build from git, a ZIP or one beside the game
/// is played the same way.
fn has_native_play(help: &str) -> bool {
    [
        "--series-s",
        "--res",
        "--dlss",
        "--set",
        "--no-framegen-ready",
    ]
    .into_iter()
    .all(|flag| help.split_whitespace().any(|word| word == flag))
}

/// The `victory play` arguments for this start, and notes for the log. Err: a launch argument
/// `play` does not take, so the start goes through `run`, where the F1 menu's choices do not apply.
fn native_nvidia_args(l: &Launch, help: &str) -> Result<(Vec<String>, Vec<String>), String> {
    let supports = |flag: &str| help.split_whitespace().any(|word| word == flag);
    let mut notes = Vec::new();
    let mut given: Vec<String> = Vec::new();
    let mut args = l.args.iter();
    while let Some(arg) = args.next() {
        let (flag, inline) = arg
            .split_once('=')
            .map_or((arg.as_str(), None), |(flag, value)| (flag, Some(value)));
        // `run`'s console choice, as `play` says it.
        if flag == "--console" {
            let value = inline.map(str::to_owned).or_else(|| args.next().cloned());
            match value.as_deref() {
                Some("series-s") => given.push("--series-s".into()),
                Some("series-x") => {}
                _ => return Err(format!("{arg} names no console")),
            }
            continue;
        }
        if !supports(flag) {
            return Err(format!(
                "the launch argument {flag} is one `play` does not take"
            ));
        }
        given.push(arg.clone());
        match flag {
            "--series-s" | "--no-framegen-ready" | "--framegen-ready" | "--preload"
                if inline.is_none() => {}
            "--res" | "--dlss" | "--framegen" | "--fg-type" | "--fps" | "--set" => {
                if inline.is_none() {
                    match args.next() {
                        Some(value) if !value.starts_with("--") => given.push(value.clone()),
                        _ => return Err(format!("the launch argument {flag} has no value")),
                    }
                }
            }
            _ => {
                return Err(format!(
                    "the launch argument {arg} is one `play` does not take"
                ))
            }
        }
    }
    let has = |flag: &str| given.iter().any(|arg| arg.split('=').next() == Some(flag));
    let mut native = Vec::new();
    if l.series_s && !has("--series-s") {
        native.push("--series-s".into());
    }
    if !has("--res") {
        // The F1 menu's own picture size wins over this one; it is only the first start's.
        match l.output {
            OutputResolution::Default | OutputResolution::P1440 => {}
            OutputResolution::P1080 => native.extend(["--res".into(), "1080to1440".into()]),
            OutputResolution::P2160 => native.extend(["--res".into(), "4k".into()]),
            other => notes.push(format!(
                "this build's play has no {other:?} output: it uses its own picture size (F1 menu, else 1440p)"
            )),
        }
    }
    native.extend(given);
    Ok((native, notes))
}

/// The file the F1 menu of `victory play` saves its choices in: `victory-settings.txt` in
/// `VICTORY_HOME`, else in `%LOCALAPPDATA%\victory` (the runtime's own home).
fn victory_menu_file() -> Option<PathBuf> {
    // Tests never read the player's own file.
    if cfg!(test) {
        return None;
    }
    let home = std::env::var_os("VICTORY_HOME")
        .filter(|home| !home.is_empty())
        .map(PathBuf::from)
        .or_else(|| {
            std::env::var_os("LOCALAPPDATA").map(|dir| PathBuf::from(dir).join("victory"))
        })?;
    Some(home.join("victory-settings.txt"))
}

/// Drops from `switches` every one the F1 menu's file (`menu`) holds, with a value or
/// empty (empty: the player turned it off there).
fn without_f1_saved(switches: &mut std::collections::BTreeMap<&str, &str>, menu: &str) {
    for (name, _) in f1_menu_switches(menu) {
        switches.remove(name.as_str());
    }
}

#[test]
fn switches_saved_in_f1_are_left_to_the_menu() {
    let mut switches: std::collections::BTreeMap<&str, &str> = [
        ("VICTORY_RELAY", "2"),
        ("VICTORY_AMBIENT_SPECULAR", "1"),
        ("VICTORY_CARD_CPU_HEAP", "1"),
        ("VICTORY_FULLSCREEN", "1"),
    ]
    .into_iter()
    .collect();
    let menu = "# Saved by the F1 menu
VICTORY_RELAY=0
VICTORY_AMBIENT_SPECULAR=
VICTORY_FULLSCREEN=1
not a switch
";
    without_f1_saved(&mut switches, menu);
    assert_eq!(
        switches.into_iter().collect::<Vec<_>>(),
        vec![("VICTORY_CARD_CPU_HEAP", "1")]
    );
}

fn native_nvidia_command(
    exe: &Path,
    root: &Path,
    p: &Project,
    l: &Launch,
    args: &[String],
) -> Command {
    let baseline = if l.foxhound_preset {
        std::fs::read_to_string(root.join("scripts/play-foxhound.ps1"))
            .ok()
            .and_then(|script| script_preset::parse(&script).ok())
            .map(|(switches, _)| switches)
            .unwrap_or_default()
    } else {
        String::new()
    };
    let defaults: std::collections::BTreeMap<_, _> = baseline
        .lines()
        .filter_map(|line| line.split_once('='))
        .collect();
    let mut command = Command::new(exe);
    command
        .current_dir(root)
        .stdin(Stdio::null())
        .arg("play")
        .arg(l.game_dir.join(EXE_NAME));
    let mut switches = std::collections::BTreeMap::new();
    switches.insert("VICTORY_FULLSCREEN", if l.fullscreen { "1" } else { "0" });
    for (key, value) in l.extra.lines().filter_map(|line| line.split_once('=')) {
        let (key, value) = (key.trim(), value.trim());
        if key.starts_with("VICTORY_")
            && !matches!(
                key,
                "VICTORY_GAME_DIR" | "VICTORY_CACHE_DIR" | "VICTORY_DATA_DIR"
            )
            && !key.starts_with("VICTORY_MENU_")
        {
            if defaults.get(key).copied() == Some(value) {
                switches.remove(key);
            } else {
                switches.insert(key, value);
            }
        }
    }
    // `victory play` puts `--set` over what the F1 menu saved, so a switch the player
    // chose in F1 would be undone at every start: those are left to the menu.
    let saved = victory_menu_file()
        .and_then(|file| std::fs::read_to_string(file).ok())
        .unwrap_or_default();
    without_f1_saved(&mut switches, &saved);
    command
        .env("VICTORY_GAME_DIR", &l.game_dir)
        .env("VICTORY_DATA_DIR", project_data(&p.repo))
        .env("VICTORY_CACHE_DIR", project_cache(&p.repo));
    let streamline = root.join("nvidia-sdk/Streamline/bin/x64");
    if std::env::var_os("VICTORY_STREAMLINE_DIR").is_none()
        && streamline.join("sl.interposer.dll").is_file()
    {
        command.env("VICTORY_STREAMLINE_DIR", streamline);
    }
    for (key, value) in switches {
        command.arg("--set").arg(format!("{key}={value}"));
    }
    command.args(args);
    command
}

#[test]
fn native_nvidia_play_keeps_f1_defaults_and_passes_profile_overrides() {
    let root = std::env::temp_dir().join(format!("vilauncher-nvidia-play-{}", std::process::id()));
    std::fs::create_dir_all(root.join("scripts")).unwrap();
    let script = root.join("scripts/play-foxhound.ps1");
    std::fs::write(&script, "$settings = @{\nVICTORY_DLSS = 'quality'\n}").unwrap();
    let mut launch = test_launch(root.clone());
    launch.foxhound_preset = true;
    launch.extra = "VICTORY_DLSS=quality\nVICTORY_AMBIENT=0.6".into();
    let help = "--series-s --res --dlss --set --no-framegen-ready";
    assert!(has_native_play(help) && !has_native_play("--series-s --res"));
    let (args, _) = native_nvidia_args(&launch, help).unwrap();
    let command = native_nvidia_command(
        &root.join("victory.exe"),
        &root,
        &test_project(),
        &launch,
        &args,
    );
    let command_args: Vec<_> = command
        .get_args()
        .map(|arg| arg.to_string_lossy())
        .collect();
    assert_eq!(command_args[0], "play");
    assert!(command_args.iter().any(|arg| arg == "--series-s"));
    assert!(command_args.iter().any(|arg| arg == "VICTORY_AMBIENT=0.6"));
    assert!(!command_args
        .iter()
        .any(|arg| arg.starts_with("VICTORY_DLSS=")));
    launch.args = vec!["--strict".into()];
    assert!(native_nvidia_args(&launch, help)
        .unwrap_err()
        .contains("--strict"));
    // `run`'s console flag is said the `play` way, and no output refuses `play`.
    launch.series_s = false;
    launch.args = vec!["--console".into(), "series-s".into()];
    for output in [
        OutputResolution::P720,
        OutputResolution::P936,
        OutputResolution::Screen,
    ] {
        launch.output = output;
        let (args, notes) = native_nvidia_args(&launch, help).unwrap();
        assert_eq!(args, ["--series-s"]);
        assert_eq!(notes.len(), 1, "{output:?}");
    }
    launch.args = vec!["--console=series-x".into(), "--dlss".into(), "dlaa".into()];
    launch.output = OutputResolution::P1080;
    let (args, notes) = native_nvidia_args(&launch, help).unwrap();
    assert_eq!(args, ["--res", "1080to1440", "--dlss", "dlaa"]);
    assert!(notes.is_empty());
    std::fs::remove_file(script).unwrap();
    std::fs::remove_dir(root.join("scripts")).unwrap();
    std::fs::remove_dir(root).unwrap();
}

/// Starts the installed build of `p`, warming its shaders first when the player asked for that.
/// [`play`], and for LinkoArts build again for as long as the game's F1 menu asks for a restart
/// (build 0.22 and newer, `linko_menu::restart_file`): SAVE AND RESTART starts it again, PRELOAD
/// SHADERS prepares every shader and pipeline first, CLEAR SHADER CACHE clears it first.
fn play_with_restarts(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    l: &mut Launch,
    choice: &saves::LaunchSave,
) -> Result<(), String> {
    let ours = linko::is(&p.repo);
    // Each start takes the play statistics for its own session: a start the F1 menu asked for
    // gets them again, or it has no play time or frame rate (its game log would say only
    // "session ended").
    let history = job.lock().unwrap().play_stats.clone();
    loop {
        if ours {
            linko_menu::forget_restart();
        }
        job.lock().unwrap().play_stats = history.clone();
        play(job, ctx, p, l, choice)?;
        if !ours || job.lock().unwrap().stopped {
            return Ok(());
        }
        let Some(restart) = linko_menu::take_restart() else {
            return Ok(());
        };
        job.lock().unwrap().log.push(format!(
            "The game's F1 menu asked for a restart ({restart:?})."
        ));
        match restart {
            linko_menu::Restart::Play => {}
            linko_menu::Restart::Preload => {
                l.pipelines = true;
                warm(job, ctx, p, l)?;
            }
            linko_menu::Restart::Clear => clear_shader_cache_job(job, ctx, p, l)?,
        }
        if job.lock().unwrap().stopped {
            return Err("stopped".into());
        }
        stage(
            job,
            ctx,
            msg_str!("Starting the game again, as its F1 menu asked"),
        );
    }
}

fn play(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    p: &Project,
    l: &mut Launch,
    choice: &saves::LaunchSave,
) -> Result<(), String> {
    // A Victory fork shipped under another name (RAZDA4A_XEN.exe) is played the Victory way,
    // not run bare: it exports the Agility symbols and has a `run` command.
    let fork = p.archive_program().is_some_and(|exe| is_victory_fork(&exe));
    if p.runs_standalone() && !fork {
        let raw = if let Some(exe) = p.archive_program() {
            exe
        } else {
            let exe = rust_install(&p.repo)
                .and_then(|install| install.executable)
                .ok_or("This Rust workspace has no runnable binary.")?;
            target_dir(&p.repo).join(exe)
        };
        // A `.app` runs its own program; anything else is checked first.
        let (exe, dir) = crate::platform::program_for(&runnable(raw)?);
        let mut command = Command::new(exe);
        if let Some(dir) = dir {
            command.current_dir(dir);
        }
        command.args(&l.program_args);
        stage(job, ctx, msg_str!("Checking known problems"));
        run_fixes(job, ctx, p, l, false)?;
        stage(job, ctx, msg_str!("Playing"));
        job.lock().unwrap().stoppable = true;
        job.lock().unwrap().last_log.clear();
        let _ = std::fs::remove_file(project_state(&p.repo).join("last-run.txt"));
        let result = run_with(job, ctx, &mut command, |pid| {
            record_play_spawn(job, p, pid);
            if let Err(error) = build_activity::BuildActivity::record_run(&target_dir(&p.repo)) {
                job.lock()
                    .unwrap()
                    .log
                    .push(format!("Could not record the launch: {error}"));
            }
        });
        {
            let mut j = job.lock().unwrap();
            j.stoppable = false;
            j.pid = None;
        }
        return result;
    }
    let (exe, _) = crate::platform::program_for(&runnable(project_exe(p)?)?);
    let ours = linko::is(&p.repo);
    // Quick known problems are repaired and checked before the game starts; one that cannot
    // be repaired stops the launch here, rather than starting a game that will fail. Heavy ones
    // (a tool install, a rebuild) are left to Fix and verify.
    stage(job, ctx, msg_str!("Checking known problems"));
    if ours {
        // The general fixers are written for builds made from source here (tools, rebuilds, the
        // launcher's graphics settings): this build has its own short check.
        linko_check(job, l)?;
    } else {
        run_fixes(job, ctx, p, l, false)?;
    }
    // A damaged or missing game program stops Play now, before minutes of shader work it would waste.
    if let Some(problem) = game_program_problem(&l.game_dir) {
        return Err(problem);
    }
    // LinkoArts build (larp) has no shader warm-up command: it translates shaders in the game.
    if l.warm_first && !ours {
        if let Err(e) = warm(job, ctx, p, l) {
            if job.lock().unwrap().stopped {
                return Err("stopped".into());
            }
            job.lock()
                .unwrap()
                .log
                .push(format!("Warm-up failed: {e}. Starting the game anyway."));
        }
    }
    prepare_ahead(job, ctx, p, l, &exe)?;
    stage(job, ctx, msg_str!("Playing"));
    // The build's folder: its repo for a build made here, else the program's own folder.
    let root = repo_dir(&p.repo);
    let root = if root.is_dir() {
        cargo_workspace(&root).unwrap_or(root)
    } else {
        exe.parent().map_or(root, Path::to_path_buf)
    };
    // A build whose own `play` applies the F1 menu's saved choices is started through it: through
    // `run`, those choices would never apply, and its "save and restart" could not restart.
    // LinkoArts build is always started through `run` with its own measured settings: its
    // runner's `play` would start it with the base's.
    let native = match victory_help(&exe, "play").filter(|help| !ours && has_native_play(help)) {
        None => None,
        Some(help) => match native_nvidia_args(l, &help) {
            Ok((args, notes)) => {
                job.lock().unwrap().log.extend(notes);
                Some(native_nvidia_command(&exe, &root, p, l, &args))
            }
            Err(reason) => {
                job.lock().unwrap().log.push(format!(
                    "Not starting through this build's own play, so the F1 menu's saved choices do not apply this time: {reason}. Remove it from Launch options to use them."
                ));
                None
            }
        },
    };
    let mut c = if let Some(command) = native {
        job.lock()
            .unwrap()
            .log
            .push("Using native NVIDIA Play for saved F1 settings.".into());
        command
    } else if ours {
        // The mods that are on are brought to their newest versions first (all players of a
        // lobby on the same online mod), then go into the build (an update replaced its folder),
        // and those turned off come out.
        job.lock()
            .unwrap()
            .log
            .push("Checking the mods for newer versions...".into());
        // A background pass at work (ready.rs) is waited for: it may be putting a mod or the RP
        // pack in place.
        // The online launcher plays with a MurCHAT account only (the owner's word of 19 Dec 2026):
        // the window offers "Sign in with MurCHAT" instead of Play until one is signed in.
        if !brand::SP && !murchat::signed_in() {
            return Err(msg_str!(
                "Sign in with MurCHAT first: the online launcher plays with a MurCHAT account only. Open MurCHAT on this PC, sign in and allow LinkoArts Launcher."
            )
            .into());
        }
        ready::wait_idle(&|line| job.lock().unwrap().log.push(line));
        ready::started();
        let notes = mods::update_before_play();
        job.lock().unwrap().log.extend(notes);
        let notes = mods::deploy();
        job.lock().unwrap().log.extend(notes);
        // MGV's voice-over (bought by the player): its plugin told where the game's voices are.
        let notes = mgv::prepare(&l.game_dir, &linko::package_dir());
        job.lock().unwrap().log.extend(notes);
        // The sign-in for the online server the mod joins (MurCHAT's one-time token for the
        // official server, the kept token of a password account); nothing for any other.
        let notes = accounts::before_play();
        job.lock().unwrap().log.extend(notes);
        // The RP pack of the server the online mod joins, in the build; without it the game is
        // not started there (rp_pack.rs). Single player needs none.
        rp_pack::before_play(&|line| job.lock().unwrap().log.push(line))?;
        if let Some(note) = linko::keep_console_choice() {
            job.lock().unwrap().log.push(note);
        }
        let mut command = Command::new(&exe);
        command.args(linko::play_args(&l.game_dir)?);
        // The player's own: more `run` flags, and after `--` the game's. A `NAME=value` among them
        // is a variable written where arguments go: it goes into this start's variables instead.
        let (args, moved) = linko::switches_in_args(&l.args);
        command.args(&args);
        let notes = linko::environment(&mut command, true, &l.linko, &l.extra, linko_card(l))?;
        job.lock().unwrap().log.extend(notes);
        if !moved.is_empty() {
            for (name, value) in &moved {
                command.env(name, value);
            }
            job.lock().unwrap().log.push(format!(
                "Launch arguments that are variables, put in this start's variables instead (write them in your own settings next time): {}.",
                moved
                    .iter()
                    .map(|(name, value)| format!("{name}={value}"))
                    .collect::<Vec<_>>()
                    .join(", ")
            ));
        }
        // An online start plays on game saves of their own, so the online character and the
        // single-player game never write over each other (accounts.rs).
        // Single player: the profile set and empty (the single-player saves), so the online mod
        // (19 on) knows it is a single-player start; left unset it takes the launcher for an
        // old one.
        let (profile, note) = accounts::saves_profile();
        command.env("VICTORY_SAVES_PROFILE", profile.unwrap_or(""));
        job.lock().unwrap().log.extend(note);
        // The RP's texts and icons over the game's files: on the RP server only, never left over
        // from the launcher's own environment.
        match accounts::rp_files(profile, &linko::package_dir()) {
            Some(file) => {
                job.lock().unwrap().log.push(format!(
                    "RP files of this start: LARP_RP_FILES={}",
                    file.display()
                ));
                command.env("LARP_RP_FILES", file);
            }
            None => {
                command.env_remove("LARP_RP_FILES");
            }
        }
        // A mod that opens its menu on F5 gets the key: the build's F5 would also turn keyboard
        // driving and flight off (build 0.38 and newer read this; older ones ignore it).
        if mods::frees_f5() {
            command.env("VICTORY_F5_ON_FOOT", "0");
            job.lock()
                .unwrap()
                .log
                .push("F5 is left to a mod's menu (VICTORY_F5_ON_FOOT=0).".into());
        }
        command
    } else {
        let mut command = Command::new(&exe);
        command
            .arg("run")
            .arg(l.game_dir.join(EXE_NAME))
            .arg("--execute");
        let explicit_console = l
            .args
            .iter()
            .take_while(|arg| arg.as_str() != "--")
            .any(|arg| arg == "--console" || arg.starts_with("--console="));
        // A fork's own launch .bat runs it as Series S; the player's output choice still wins.
        let fork_series_s = fork && l.output == OutputResolution::Default;
        let series_s = l.series_s || fork_series_s;
        if !explicit_console && (series_s || l.output != OutputResolution::Default) {
            command.args(["--console", if series_s { "series-s" } else { "series-x" }]);
        }
        // The player's own: more `run` flags, and after `--` the game's.
        command.args(&l.args);
        victory_env(&mut command, p, l);
        command
    };
    let project_data = project_data(&p.repo);
    let played_before = saves::active_data(&project_data).unwrap_or_else(|_| project_data.clone());
    let data = saves::prepare(&project_data, choice)
        .map_err(|error| format!("Could not prepare saves: {error}"))?;
    if ours {
        for file in linko::carry_title_settings(&played_before, &data) {
            job.lock().unwrap().log.push(format!(
                "Settings were copied to the new save profile: {}",
                file.display()
            ));
        }
    }
    // Online and RP play from data folders of their own (linko::mode_data); F10's files are
    // one for every mode: in from the single-player folder now, back after the game.
    let profile = if ours {
        accounts::saves_profile().0
    } else {
        None
    };
    let copied = ours && back_up_saves(job, profile);
    // The folder the game plays from, for F10's files kept in step with it (`f10_sync`).
    let mut playing_in = data.clone();
    if let Some(profile) = profile {
        let mode = linko::mode_data(Some(profile));
        if copied {
            let mut singles = vec![data.clone()];
            if project_data != data {
                singles.push(project_data.clone());
            }
            match linko::move_profile_saves(&singles, &mode, profile) {
                Ok(moved) => {
                    for to in moved {
                        job.lock().unwrap().log.push(format!(
                            "The {profile} saves moved to their own data folder: {}",
                            to.display()
                        ));
                    }
                }
                Err(error) => job.lock().unwrap().log.push(format!(
                    "Could not move the {profile} saves to their own data folder: {error}"
                )),
            }
        } else {
            job.lock().unwrap().log.push(format!(
                "The {profile} saves are not moved to their own data folder until a copy is made."
            ));
        }
        // F10's files are one for every mode: put in step now (the watcher keeps them so while
        // the launcher runs; this is for a folder made just now, or changes made while it did not).
        let _ = std::fs::create_dir_all(&mode);
        for synced in linko_f10_sync_now() {
            job.lock().unwrap().log.push(synced);
        }
        job.lock().unwrap().log.push(format!(
            "Data folder of this start ({profile}): {}; saves, storage and achievements of its own, the shader cache shared.",
            mode.display()
        ));
        playing_in = mode.clone();
        c.env("VICTORY_DATA_DIR", mode);
    } else if data != project_data {
        c.env("VICTORY_DATA_DIR", &data);
    }
    // What this start plays at, for its reports (session log, crash): taken now, as the game gets it.
    let run_settings = if ours {
        let read = |path: PathBuf| std::fs::read_to_string(path).unwrap_or_default();
        let vars: Vec<(String, String)> = c
            .get_envs()
            .filter_map(|(name, value)| {
                Some((name.to_str()?.to_owned(), value?.to_str()?.to_owned()))
            })
            .collect();
        linko_share::report_lines(
            &read(linko::larp_settings_file()),
            &read(linko::larp_menu_style_file()),
            &read(linko::larp_controls_file()),
            &vars,
        )
    } else {
        Vec::new()
    };
    let fullscreen = l.fullscreen;
    job.lock().unwrap().stoppable = true;
    job.lock().unwrap().last_log.clear();
    {
        let mut j = job.lock().unwrap();
        j.run_head.clear();
        j.run_settings = run_settings;
        j.run_pipelines = linko::PipelineBuild::default();
        j.run_kept.clear();
        j.run_noted.clear();
        j.run_start = j.omitted_log_lines + j.log.len();
    }
    job.lock().unwrap().crash = None;
    let _ = std::fs::remove_file(project_state(&p.repo).join("last-run.txt"));
    let spawned = |pid: u32| {
        record_play_spawn(job, p, pid);
        if p.local_exe.is_none() {
            if let Err(error) = build_activity::BuildActivity::record_run(&target_dir(&p.repo)) {
                job.lock()
                    .unwrap()
                    .log
                    .push(format!("Could not record the launch: {error}"));
            }
        }
        if fullscreen {
            fullscreen::keep_borderless(pid);
        }
    };
    // The watch on another fork's F1 menu file (it closes and restarts the game) and that fork's
    // DLSS switches are not for this build: its settings are all set above.
    if ours {
        f10_sync::playing_in(Some(&playing_in), linko::installed_tag().as_deref());
    }
    let result = if ours {
        run_with(job, ctx, &mut c, spawned)
    } else {
        run_until_f1_restart(job, ctx, &mut c, l, spawned)
    };
    if ours {
        f10_sync::playing_in(None, None);
        // What F10 changed at the very end, in step everywhere (the watcher did the rest).
        for synced in linko_f10_sync_now() {
            job.lock().unwrap().log.push(synced);
        }
        // The player's changes to the mods' settings files, kept for the next update.
        mods::harvest();
        // MurCHAT's one-time token goes out of the mod's settings.
        accounts::after_play();
    }
    // The player's Stop is not a crash: nothing is reported for it.
    let stopped = {
        let mut j = job.lock().unwrap();
        j.stoppable = false;
        j.pid = None;
        j.stopped
    };
    // LinkoArts build ended from outside (Windows' end of a game that stopped responding, Task
    // Manager, another program) is no crash: it ends as a close of the game, with no crash window
    // and no crash report, and its session report says how it ended (crash::closed_from_outside).
    let outside = match &result {
        Err(error) if ours && !stopped => {
            let mut j = job.lock().unwrap();
            let code = crash::closed_from_outside(error, &crash::tail(this_run(&j), 400));
            if let Some(code) = &code {
                let line = crash::outside_end(code);
                j.log.push(format!("Ended: {line}."));
            }
            code
        }
        _ => None,
    };
    let result = if outside.is_some() { Ok(()) } else { result };
    if result.is_err() && !stopped && !ours {
        report_known_problems(job, p);
    }
    // A start of LinkoArts build that ended well (or that the player stopped) takes the
    // device-removed data of the next start off again, once it reached the world: a start
    // stopped or closed before that leaves it on (linko::dred_next_after).
    if ours && (result.is_ok() || stopped) {
        let reached = linko::reached_world(this_run(&job.lock().unwrap()));
        if let Some(on) = linko::dred_next_after(false, reached) {
            linko::set_dred_next(on);
        }
    }
    // A start that reached the world: this build's shaders are built here, and the next starts
    // keep the game's start watchdog (linko.rs).
    if ours {
        let j = job.lock().unwrap();
        linko::note_warm(this_run(&j));
    }
    // A start that ended without a crash: no early GPU loss in a row for ViceMon's guard.
    if ours && result.is_ok() {
        let _ = vicemon_guard::note_start(false, false);
    }
    // LinkoArts build that ended without a crash (closed, or stopped by the player, as after a
    // start that never showed its window): its log for the developer, only with the player's
    // yes (MurCHAT), for the recommended settings of each card and for what went wrong.
    if ours && (result.is_ok() || stopped) {
        let j = job.lock().unwrap();
        let ended = match outside {
            Some(code) => murchat::Ended::Outside(code),
            None if stopped => murchat::Ended::Stopped,
            None => murchat::Ended::Closed,
        };
        murchat::session(
            ended,
            &l.extra,
            &j.run_settings,
            &j.run_head,
            &j.run_kept,
            this_run(&j),
        );
    }
    // LinkoArts build: what the crash was and what to do, shown at once (crash.rs). A Stop the
    // player pressed is no crash.
    if let (Err(error), false, true) = (&result, stopped, ours) {
        let mut j = job.lock().unwrap();
        let tail = crash::tail(this_run(&j), 400);
        let mut crash = crash::read(error, &tail);
        // A GPU lost before the first frame with mods in: the window names the mods (crash.rs).
        crash.before_first_frame = crash::before_first_frame(this_run(&j));
        crash.mods = crash::mods_loaded(&j.run_head);
        // ViceMon in a start that lost the GPU before the world: off in the launcher for the next
        // start (vicemon_guard.rs); lost as early again without it: not ViceMon's.
        let early = vicemon_guard::early_loss(
            crash.kind,
            crash.code.as_deref(),
            crash.before_first_frame,
            linko::reached_world(this_run(&j)),
        );
        let vicemon_in = crash.mods.iter().any(|m| m.eq_ignore_ascii_case("ViceMon"));
        match vicemon_guard::note_start(early, vicemon_in) {
            vicemon_guard::Verdict::TurnOff => {
                crash.vicemon_off = true;
                j.log.push("ViceMon turned off in the launcher: the game lost the GPU at the start with it in. Mods turns it on again.".into());
            }
            vicemon_guard::Verdict::NotTheCause => crash.vicemon_not_cause = true,
            vicemon_guard::Verdict::Nothing => {}
        }
        // The report also takes the game's own crash log (its state at the crash), if it wrote one.
        let mut tail = tail;
        // A start Windows refused wrote nothing: the report says why instead of an empty log.
        if tail.is_empty() {
            tail.push(crash::launcher_line(&crash));
        }
        tail.extend(linko::game_crash_log());
        if let Some(on) = linko::dred_next_after(
            crash.kind == "device_lost",
            linko::reached_world(this_run(&j)),
        ) {
            linko::set_dred_next(on);
        }
        j.log.push(format!(
            "The game stopped: {} (exit code {}); the window says what to do.",
            crash.kind,
            crash.code.as_deref().unwrap_or("none")
        ));
        // MurCHAT: a report for the developer, sent only with the player's yes. Not for a start
        // Windows' Smart App Control refused: that is the PC's setting, the window says so.
        if !crash::reportable(crash.kind) {
            j.log.push(
                "Windows' application control (Smart App Control) refused the game's program: no crash report.".into(),
            );
        } else {
            murchat::crash(
                crash.kind,
                crash.code.as_deref(),
                crash.detail.as_deref(),
                &j.run_settings,
                &j.run_head,
                &j.run_noted,
                &tail,
            );
        }
        j.crash = Some(crash);
        drop(j);
        ctx.request_repaint();
    }
    result
}

/// LinkoArts build's check before a start: the game's folder (found again when it moved) and
/// what the PC has free. Nothing is changed but the remembered game folder.
fn linko_check(job: &Arc<Mutex<Job>>, l: &mut Launch) -> Result<(), String> {
    let log = |line: String| job.lock().unwrap().log.push(line);
    if !game_files_ok(&l.game_dir) {
        let found = fix_game_files(l, &log)?;
        log(found);
    }
    if let Some(free) = crate::platform::free_ram_gb() {
        if free < 20.0 {
            log(format!(
                "Only {free:.1} GB of memory is free, and the game needs about 24 GB: close the browser and other heavy programs."
            ));
        }
    }
    Ok(())
}

/// After the game stopped badly, names the known problems in its last output lines and
/// keeps those lines for the next start, even across a launcher restart. Nothing is
/// restarted: a fix that can be repaired runs before the next Play.
fn report_known_problems(job: &Arc<Mutex<Job>>, p: &Project) {
    let mut j = job.lock().unwrap();
    let tail: Vec<String> = j.log.iter().rev().take(400).rev().cloned().collect();
    let data = project_state(&p.repo);
    let kept = std::fs::create_dir_all(&data)
        .and_then(|_| std::fs::write(data.join("last-run.txt"), tail.join("\n")));
    if let Err(error) = kept {
        j.log
            .push(format!("Could not keep the last output: {error}"));
    }
    for finding in diagnose::from_log(&tail) {
        let action = if finding.fix.is_some() {
            " It is repaired automatically before the next Play."
        } else {
            ""
        };
        j.log.push(format!(
            "Found in the game's output: {} {}{action}",
            finding.title, finding.detail
        ));
    }
}

/// Runs `c`, its output lines into the job's log.
fn run(job: &Arc<Mutex<Job>>, ctx: &Ctx, c: &mut Command) -> Result<(), String> {
    run_with(job, ctx, c, |_| {})
}

/// [`run`], telling `spawned` the process id once it started.
/// The job log's lines of the last start only (see [`Job::run_start`]).
fn this_run(j: &Job) -> &[String] {
    let from = j
        .run_start
        .saturating_sub(j.omitted_log_lines)
        .min(j.log.len());
    &j.log[from..]
}

/// How many of a start's first output lines are kept for the session log.
const SESSION_HEAD_LINES: usize = 160;

fn run_with(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    c: &mut Command,
    spawned: impl FnOnce(u32),
) -> Result<(), String> {
    run_with_output(job, ctx, c, spawned, Some)
}

fn record_play_spawn(job: &Arc<Mutex<Job>>, p: &Project, pid: u32) {
    let mut job = job.lock().unwrap();
    job.pid = Some(pid);
    // A Stop pressed while the program was starting found no pid to end: end it now.
    if job.stopped {
        crate::platform::stop_program(pid);
    }
    job.session = job
        .play_stats
        .take()
        .map(|history| history.start(project_key(&p.repo)));
}

fn run_with_output(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    c: &mut Command,
    spawned: impl FnOnce(u32),
    filter: impl Fn(String) -> Option<String> + Send + Sync + 'static,
) -> Result<(), String> {
    if let Some(runner) = crate::runner::adapt(c) {
        let mut j = job.lock().unwrap();
        j.through_runner = true;
        j.log.push(format!(
            "Starting the Windows program through {}.",
            runner.describe()
        ));
    }
    c.stdout(Stdio::piped()).stderr(Stdio::piped());
    hide_window(c);
    let mut child = c
        .spawn()
        .map_err(|e| format!("could not start {:?}: {e}", c.get_program()))?;
    spawned(child.id());
    let (out, err) = (child.stdout.take(), child.stderr.take());
    let filter = Arc::new(filter);
    let pipe = |r: Box<dyn std::io::Read + Send>, filter_stdout: bool| {
        let (job, ctx) = (job.clone(), ctx.clone());
        let filter = filter.clone();
        std::thread::spawn(move || {
            for bytes in BufReader::new(r).split(b'\n').map_while(Result::ok) {
                let line = String::from_utf8_lossy(bytes.strip_suffix(b"\r").unwrap_or(&bytes))
                    .into_owned();
                let Some(line) = (if filter_stdout {
                    filter(line)
                } else {
                    Some(line)
                }) else {
                    continue;
                };
                let mut j = job.lock().unwrap();
                if let Some(session) = &j.session {
                    session.observe(&line);
                }
                if j.run_head.len() < SESSION_HEAD_LINES {
                    j.run_head.push(line.clone());
                }
                j.run_pipelines.take(&line);
                murchat::keep_for_session(&mut j.run_kept, &line);
                murchat::keep_noted(&mut j.run_noted, &line);
                j.log.push(line);
                if j.log.len() > 4000 {
                    j.log.drain(..1000);
                    j.omitted_log_lines += 1000;
                }
                drop(j);
                ctx.request_repaint();
            }
        })
    };
    let a = out.map(|o| pipe(Box::new(o), true));
    let b = err.map(|e| pipe(Box::new(e), false));
    let status = child.wait().map_err(|e| e.to_string());
    if let Some(session) = &job.lock().unwrap().session {
        session.stop_clock();
    }
    for t in [a, b].into_iter().flatten() {
        let _ = t.join();
    }
    let mut j = job.lock().unwrap();
    if let Some(session) = j.session.take() {
        j.log.push(session.summary());
    }
    drop(j);
    let status = status?;
    if status.success() {
        return Ok(());
    }
    // A build that fails because the project uses Windows-only libraries says so in the
    // log, where the player reads why it failed.
    let mut j = job.lock().unwrap();
    let recent: Vec<String> = j.log.iter().rev().take(400).cloned().collect();
    if let Some(hint) = windows_only_hint(&recent, cfg!(windows)) {
        j.log.push(hint.to_string());
    }
    drop(j);
    Err(format!("{:?} ended with {status}", c.get_program()))
}

/// The line the log gets when a build failed because the project's code uses a crate
/// that only builds for Windows (`windows_sys`): the games are Windows-only, so the
/// project cannot be built on this system. None on Windows, or when the log does not
/// show that error.
fn windows_only_hint(lines: &[String], windows: bool) -> Option<&'static str> {
    if windows {
        return None;
    }
    let names_windows_crate = lines.iter().any(|line| {
        line.contains("`windows_sys`")
            && (line.contains("cannot find") || line.contains("unresolved"))
    });
    names_windows_crate.then_some(
        "This project's code uses Windows-only libraries (windows_sys), so it cannot be built on this system. VIctory games are Windows-only: build and play them on Windows.",
    )
}

impl App {
    /// Installs what is missing with winget, then looks again.
    fn start_tools(&mut self, ctx: &Ctx) {
        if self.builds.running() > 0 {
            return;
        }
        let job = self.job.clone();
        {
            let mut j = job.lock().unwrap();
            if j.running {
                return;
            }
            *j = Job {
                running: true,
                stage: msg_str!("Installing tools (Windows will ask for permission)").into(),
                ..Default::default()
            };
        }
        let ctx = ctx.clone();
        std::thread::spawn(move || {
            let result = install_missing_tools(&job, &ctx);
            let now = tools::detect();
            let mut j = job.lock().unwrap();
            j.running = false;
            match result {
                Ok(()) if now.ready() => {
                    j.stage = msg_str!("Tools installed: ready to install projects").into()
                }
                Ok(()) => {
                    j.failed = true;
                    j.stage = msg!(
                        "Still missing: {tools}. A restart of Windows can help.",
                        tools = now.missing().join(", ")
                    );
                }
                Err(e) => {
                    j.failed = true;
                    j.stage = msg_str!("Tools not installed (see the log)").into();
                    j.log.push(format!("ERROR: {e}"));
                }
            }
            ctx.request_repaint();
        });
    }

    /// A new install folder: asks first if projects are installed in the old one.
    fn choose_install_dir(&mut self, new: PathBuf) {
        let old = workspace();
        if new == old {
            return;
        }
        if has_projects(&old) {
            self.pending_move = Some((old, new));
        } else {
            self.apply_install_dir(&new);
        }
    }

    fn apply_install_dir(&mut self, new: &Path) {
        self.saved.install_dir = if new == default_workspace() {
            String::new()
        } else {
            new.display().to_string()
        };
        set_install_dir(&self.saved.install_dir);
        // What is installed where is looked at again.
        self.repos.lock().unwrap().clear();
        self.last_auto_check = None;
    }

    /// Moves every installed project from `old` to `new`, then uses `new`.
    fn start_move(&mut self, ctx: &Ctx, old: PathBuf, new: PathBuf) {
        if self.builds.running() > 0 {
            return;
        }
        let job = self.job.clone();
        {
            let mut j = job.lock().unwrap();
            if j.running {
                return;
            }
            *j = Job {
                running: true,
                stage: msg_str!("Moving installed projects").into(),
                ..Default::default()
            };
        }
        let (ctx, repos) = (ctx.clone(), self.repos.clone());
        std::thread::spawn(move || {
            let log = |line: String| {
                job.lock().unwrap().log.push(line);
                ctx.request_repaint();
            };
            let mut result = Ok(());
            for part in PROJECT_PARTS {
                log(format!("moving {}", old.join(part).display()));
                if let Err(e) = move_dir(&old.join(part), &new.join(part), &log) {
                    result = Err(format!("could not move {}: {e}", old.join(part).display()));
                    break;
                }
            }
            let mut j = job.lock().unwrap();
            j.running = false;
            match result {
                Ok(()) => j.stage = msg_str!("Moved: projects are in the new folder").into(),
                Err(e) => {
                    j.failed = true;
                    j.stage = msg_str!("Failed").into();
                    j.log.push(format!("ERROR: {e}"));
                }
            }
            repos.lock().unwrap().clear();
            ctx.request_repaint();
        });
    }

    /// Moves LinkoArts build's shader cache from `old` to `new` (the player chose another folder
    /// or drive for it): the shaders built so far go along, so the game does not build them again
    /// (25 minutes to more than an hour). A cache already at the new place is left as it is.
    pub(crate) fn start_cache_move(&mut self, ctx: &Ctx, old: PathBuf, new: PathBuf) {
        if old == new || !old.is_dir() || new.exists() || self.builds.running() > 0 {
            return;
        }
        let job = self.job.clone();
        {
            let mut j = job.lock().unwrap();
            if j.running {
                return;
            }
            *j = Job {
                running: true,
                stage: msg_str!("Moving the shader cache").into(),
                ..Default::default()
            };
        }
        let ctx = ctx.clone();
        std::thread::spawn(move || {
            let log = |line: String| {
                job.lock().unwrap().log.push(line);
                ctx.request_repaint();
            };
            log(format!("moving {} to {}", old.display(), new.display()));
            let result = move_dir(&old, &new, &log);
            let mut j = job.lock().unwrap();
            j.running = false;
            match result {
                Ok(()) => j.stage = msg_str!("Moved: the shader cache is in the new folder").into(),
                Err(e) => {
                    j.failed = true;
                    j.stage = msg_str!("Failed").into();
                    j.log.push(format!(
                        "ERROR: could not move the shader cache: {e}. What was copied stays in {}; the old cache is still in {}.",
                        new.display(),
                        old.display()
                    ));
                }
            }
            ctx.request_repaint();
        });
    }

    /// The old shader caches: the drivers' files and the caches of builds no longer played, not
    /// written for [`crate::storage::STALE_DAYS`] days.
    pub(crate) fn stale_caches() -> (crate::storage::Sized, crate::storage::Sized) {
        let current = project_cache(linko::REPO);
        // Nothing of the build that is played, however long ago: its own cache folder is never
        // listed, and the drivers' files of its last day of play are kept (`stale_cutoff`).
        let cutoff = crate::storage::stale_cutoff(
            std::time::SystemTime::now(),
            crate::storage::last_written(&current),
        );
        let bases: Vec<PathBuf> = [current.parent(), linko::cache_dir(None).parent()]
            .into_iter()
            .flatten()
            .map(Path::to_path_buf)
            .collect();
        (
            crate::storage::stale_driver_files(&crate::storage::driver_cache_dirs(), cutoff),
            crate::storage::stale_build_caches(&bases, &current, cutoff),
        )
    }

    /// Once a day while the launcher runs (and a minute after its start), unless the player
    /// turned it off or something runs: the old caches are looked for, on a thread of its own, and
    /// the window offers to clear them. The launcher deletes none by itself.
    fn auto_clean_caches(&mut self) {
        if self.saved.keep_old_caches || self.job.lock().unwrap().running {
            return;
        }
        let due = match self.last_cache_clean {
            None => self.started.elapsed().as_secs() > 60,
            Some(at) => at.elapsed().as_secs() > 86_400,
        };
        if !due {
            return;
        }
        self.last_cache_clean = Some(Instant::now());
        let ctx = self.ctx.clone();
        std::thread::spawn(move || {
            let (driver, builds) = Self::stale_caches();
            let names = builds
                .iter()
                .filter_map(|(dir, _)| Some(dir.file_name()?.to_string_lossy().into_owned()))
                .collect();
            *STALE_OFFER.lock().unwrap() = Some((
                driver.iter().map(|(_, size)| size).sum(),
                builds.iter().map(|(_, size)| size).sum(),
                names,
            ));
            ctx.request_repaint();
        });
    }

    /// At start and every 15 minutes: every installed project is checked for
    /// a newer version online (no download; `git ls-remote`).
    pub(crate) fn auto_check(&mut self, ctx: &Ctx) {
        self.auto_clean_caches();
        let listed = self.projects.lock().unwrap().is_some();
        let due = match self.last_auto_check {
            None => listed || self.started.elapsed().as_secs_f64() > 10.0,
            Some(at) => at.elapsed().as_secs_f64() > AUTO_CHECK_SECS,
        };
        if !due {
            return;
        }
        self.last_auto_check = Some(Instant::now());
        for p in self.all_projects() {
            if p.is_git() && project_installed(&p.repo) {
                self.check_repo(ctx, &p);
            }
        }
    }
}

#[cfg(test)]
mod windows_only_hint_tests {
    use super::windows_only_hint;

    #[test]
    fn a_windows_only_crate_error_explains_the_failed_build_off_windows() {
        // The log from the Linux reports: the project uses windows_sys without a Windows guard.
        let lines = vec![
            "error[E0433]: cannot find module or crate `windows_sys` in this scope".to_string(),
            "error: could not compile `victory-loader` (lib) due to 8 previous errors".to_string(),
        ];
        assert!(windows_only_hint(&lines, false).is_some());
        // On Windows the same text is not a hint; the build fails for another reason.
        assert!(windows_only_hint(&lines, true).is_none());
        // An ordinary build failure gets no hint.
        let other = vec!["error[E0425]: cannot find function `host_resource`".to_string()];
        assert!(windows_only_hint(&other, false).is_none());
    }
}
