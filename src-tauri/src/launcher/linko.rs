//! LinkoArts build: the one project this launcher manages.
//!
//! The build is published as a ZIP in the releases of `linkoovosh/LA-Port` on GitHub: the
//! runner (`runner\LinkoArts-VI.exe`), its launch scripts and its sources. Install downloads the
//! newest release's ZIP, checks it against the size and SHA-256 GitHub gives for it, and unpacks it
//! into the launcher's own folder. Nothing of any game is in it; nothing is built on this PC.
//!
//! Play starts the runner the way the build's own `scripts\play.ps1` does. What that script sets is
//! written down as a table ([`Manifest`]): the launcher carries the table of build 0.10
//! (`linkoarts/build-0.10.json`), and a later build may bring its own as `linkoarts.json` in its
//! ZIP, so a new build does not need a new launcher. A test holds the table of 0.10 against what
//! the script itself prints for 264 combinations of its switches (`linkoarts/play-0.10-settings.txt`).
//!
//! The saves and the shader cache are the folders the scripts use (`%LOCALAPPDATA%\VIctory\...`),
//! so a player who started with `Играть.cmd` keeps both.

use super::*;
use std::collections::BTreeMap;
use std::io::{Read, Write};

/// The build's name in this launcher (`owner/name` as it was on GitHub): the project's id, its
/// folders (`repos\linkoovosh_LinkoArts-build`) and its settings. It stays when the repository
/// moves, so a player's installed build, saves and settings stay where they are.
pub(crate) const REPO: &str = "linkoovosh/LinkoArts-build";
/// The build's repository on GitHub now: its page, its releases, the launcher's own (the owner's
/// word of 21 Dec 2026: "L/A Port"). The old one, [`REPO`], stays as a bridge for older launchers.
pub(crate) const GITHUB: &str = "linkoovosh/LA-Port";

/// `repo` as GitHub knows it: the build's moved repository for [`REPO`], any other as it is.
pub(crate) fn on_github(repo: &str) -> &str {
    if repo.eq_ignore_ascii_case(REPO) {
        GITHUB
    } else {
        repo
    }
}
pub(crate) const NAME: &str = "LinkoArts build";
/// The download in a release.
const ASSET: &str = "LinkoArts-build.zip";
/// The largest download accepted (build 0.10 is 7 MB).
const MAX_ZIP_BYTES: u64 = 256 * 1024 * 1024;
/// The most the ZIP may unpack to.
const MAX_UNPACKED_BYTES: u64 = 1024 * 1024 * 1024;
const BUILTIN: &str = include_str!("../../linkoarts/build-0.10.json");
/// A build's own table, at the top of its ZIP.
const MANIFEST_FILE: &str = "linkoarts.json";

pub(crate) fn is(repo: &str) -> bool {
    repo.eq_ignore_ascii_case(REPO)
}

/// The project as the list carries it. Its texts are messages: the window shows them translated.
pub(crate) fn project() -> Project {
    Project {
        listing: Listing::default(),
        name: NAME.into(),
        repo: REPO.into(),
        branch: None,
        gpu: vec!["NVIDIA".into()],
        fps: None,
        render: None,
        verified: false,
        summary: msg_str!(
            "A test build on larp (CNF build), tuned for NVIDIA cards; AMD and Intel cards get memory settings of their own (not checked by us). It needs a lot of memory: PortWatch's testers report over 18 GB of RAM with larp. It needs your own copy of the game."
        )
        .into(),
        custom: false,
        local_exe: None,
        archive_exe: None,
        highlights: vec![
            msg_str!("The settings are in the game's F10 menu: DLSS on its Upscaling tab, frame generation on its Frames tab. The Mode tab holds the same settings and a recommendation for your PC.").into(),
            msg_str!("Keys of the build: F5 on-foot mode, F6 lets the mouse go and takes it back, F7 first person, F8 a car's steering auto-centre, F9 the frame counter, F10 the menu.").into(),
        ],
        blockers: vec![
            msg_str!("After every build update the first start translates and compiles the shaders again: minutes on a weak CPU. Then a plain grey or blue screen waits for Enter (Start on a controller).").into(),
            msg_str!("A test build: the game can crash. Save your open work before you play.").into(),
        ],
    }
}

/// DLSS in place of the title's own upscaler.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub(crate) enum Dlss {
    Off,
    Quality,
    #[default]
    Balanced,
    Performance,
}

impl Dlss {
    fn word(self) -> &'static str {
        match self {
            Dlss::Off => "off",
            Dlss::Quality => "quality",
            Dlss::Balanced => "balanced",
            Dlss::Performance => "performance",
        }
    }
}

/// DLSS frame generation: not prepared at all, prepared and off (F6 turns it on), or on from the start.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub(crate) enum FrameGen {
    #[default]
    Off,
    Keys,
    On,
}

impl FrameGen {
    fn word(self) -> &'static str {
        match self {
            FrameGen::Off => "off",
            FrameGen::Keys => "keys",
            FrameGen::On => "on",
        }
    }
}

/// The title's own graphics settings (build 0.21 and newer: `detail` steps of the table, after the
/// presets of lobomfz/VIctory-xmem): as the title has them, or one of four lower sets. Builds
/// without such steps ignore it.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub(crate) enum Detail {
    #[default]
    Game,
    High,
    Medium,
    Low,
    Potato,
}

impl Detail {
    fn word(self) -> &'static str {
        match self {
            Detail::Game => "game",
            Detail::High => "high",
            Detail::Medium => "medium",
            Detail::Low => "low",
            Detail::Potato => "potato",
        }
    }
}

/// Memory saving (build 0.22 and newer: `memory` steps of the table; older builds ignore it):
/// none, the computer's memory (made-ahead pipelines the game has not asked for are let go), or
/// that and the card's (less of it for textures).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize, Deserialize)]
#[serde(rename_all = "lowercase")]
pub(crate) enum Memory {
    #[default]
    Normal,
    Ram,
    All,
}

impl Memory {
    fn word(self) -> &'static str {
        match self {
            Memory::Normal => "normal",
            Memory::Ram => "ram",
            Memory::All => "all",
        }
    }
}

/// How the player wants the build started: the switches of `play.ps1`, with its defaults.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize, Deserialize)]
#[serde(default)]
pub(crate) struct Mode {
    pub dlss: Dlss,
    pub framegen: FrameGen,
    /// Without the second and third square of the sun's shadow map (`-LessShadows`).
    pub less_shadows: bool,
    /// The title's own graphics settings (`-Detail`).
    pub detail: Detail,
    /// A frame-rate cap; 0: none (`-Fps`).
    pub fps_cap: u32,
    /// The numbers panel from the start (off: `-NoPanel`; F3 shows it either way).
    pub panel: bool,
    /// The mouse given to the title as a device instead of bound to the camera (`-Mouse`).
    pub mouse: bool,
    /// The runner presses A on the start screen by itself (off: `-NoStartKey`).
    pub start_key: bool,
    /// The passes the build leaves out, put back (`-Skinning`, `-Rays`): slower.
    pub skinning: bool,
    pub rays: bool,
    /// The mouse's camera speed in percent of the runner's own (`VICTORY_MOUSE_SENS`, 0.06 at 100).
    pub mouse_sens: u32,
    /// Up and down of the mouse turned over (`VICTORY_MOUSE_INVERT_Y=1`).
    pub mouse_invert_y: bool,
    /// The least push on the camera once the mouse moves, in percent (`VICTORY_MOUSE_FLOOR`,
    /// the runner's own 25): lower aims finer at slow moves, higher turns sooner.
    pub mouse_floor: u32,
    /// Memory saving (`-Memory`).
    pub memory: Memory,
}

/// The runner's own mouse speed and least push (gameinput.rs `LookConfig`).
const MOUSE_SENS: f64 = 0.06;
const MOUSE_FLOOR: u32 = 25;

/// A number as the runner reads it, without a tail of float noise ("0.075", not "0.07500000000000001").
fn short(value: f64) -> String {
    let text = format!("{value:.5}");
    text.trim_end_matches('0').trim_end_matches('.').to_owned()
}

impl Default for Mode {
    fn default() -> Self {
        Mode {
            dlss: Dlss::Balanced,
            framegen: FrameGen::Off,
            less_shadows: false,
            detail: Detail::Game,
            fps_cap: 0,
            panel: true,
            mouse: false,
            start_key: true,
            skinning: false,
            rays: false,
            mouse_sens: 100,
            mouse_invert_y: false,
            mouse_floor: MOUSE_FLOOR,
            memory: Memory::Normal,
        }
    }
}

impl Mode {
    /// The mode with a cap the runner can take (`play.ps1` accepts 0 to 1000).
    pub(crate) fn checked(mut self) -> Mode {
        self.fps_cap = self.fps_cap.min(1000);
        self.mouse_sens = self.mouse_sens.clamp(10, 500);
        self.mouse_floor = self.mouse_floor.min(90);
        self
    }
}

/// The file the build's F1 menu saves a change in (the runner is told by `VICTORY_MENU_FILE`).
/// The launcher's own, in its notes on the build: what another launcher's menu saved (in
/// `%LOCALAPPDATA%\victory`) is not taken for this build's, and an update of the build keeps it.
pub(crate) fn menu_file() -> PathBuf {
    project_state(REPO).join("f1-menu.txt")
}

/// The settings file of a build on larp (0.30 and newer): its F10 menu keeps the title's and
/// the layer's settings there, under the build's data folder (`<data>\7952987A\settings.ini`);
/// the Mode tab reads and writes the same file.
pub(crate) fn larp_settings_file() -> PathBuf {
    larp_data_dir().join("7952987A").join("settings.ini")
}

/// The F10 menu's own file of a build on larp, beside its settings file (`menu_style.ini`): the
/// menu's look and the start options, among them how the player plays (`controls`) and which
/// buttons the game shows (`prompts`).
pub(crate) fn larp_menu_style_file() -> PathBuf {
    larp_data_dir().join("7952987A").join("menu_style.ini")
}

/// The key layout of a build on larp (`controls.ini`: the F10 Controls tab's profile and keys),
/// beside its settings. The runner would keep it in the build's own folder, which an update
/// replaces; the launcher names this file to it instead (`VICTORY_CONTROLS_INI`).
pub(crate) fn larp_controls_file() -> PathBuf {
    project_data(REPO).join("7952987A").join("controls.ini")
}

/// Makes sure the key layout file has its folder, and takes over once a layout the runner kept
/// in the build's own folder before the launcher named this one.
fn keep_larp_controls() -> PathBuf {
    let controls = larp_controls_file();
    if let Some(folder) = controls.parent() {
        let _ = std::fs::create_dir_all(folder);
    }
    if !controls.exists() {
        let old = package_dir().join("runner").join("controls.ini");
        if old.is_file() {
            let _ = std::fs::copy(&old, &controls);
        }
    }
    controls
}

/// RTX 20 and 30: an external MFG Unlocker DLL (`winmm.dll` or `MFGUnlocker.dll`) the player
/// chose in Settings. Never downloaded by the launcher: the player picks the file they checked,
/// the launcher keeps a copy in its notes on the build and hands it to every start of a build
/// on larp (`VICTORY_MFG_UNLOCKER_DLL`, read as `LARP_MFG_UNLOCKER_DLL`), which loads it with
/// NVIDIA Streamline's files (the ones Settings gets from NVIDIA's GitHub).
pub(crate) fn mfg_dir() -> PathBuf {
    project_state(REPO).join("mfg")
}

/// The kept MFG Unlocker DLL, if one was chosen.
pub(crate) fn mfg_unlocker() -> Option<PathBuf> {
    std::fs::read_dir(mfg_dir())
        .ok()?
        .flatten()
        .map(|entry| entry.path())
        .find(|path| {
            path.is_file()
                && path
                    .extension()
                    .is_some_and(|ext| ext.eq_ignore_ascii_case("dll"))
        })
}

/// Keeps `from` as the MFG Unlocker DLL in place of any kept before; `None` removes it.
pub(crate) fn set_mfg_unlocker(from: Option<&Path>) -> Result<(), String> {
    let dir = mfg_dir();
    let bytes = match from {
        Some(from) => {
            let name = from
                .file_name()
                .and_then(|name| name.to_str())
                .unwrap_or_default();
            if !name.to_ascii_lowercase().ends_with(".dll") {
                return Err(msg_str!("Choose the unlocker's .dll file.").into());
            }
            let bytes = std::fs::read(from).map_err(|e| e.to_string())?;
            if bytes.len() < 1024 || bytes.len() > 64 << 20 || !bytes.starts_with(b"MZ") {
                return Err(msg_str!("That file is not a Windows library (.dll).").into());
            }
            Some((name.to_owned(), bytes))
        }
        None => None,
    };
    if let Ok(entries) = std::fs::read_dir(&dir) {
        for entry in entries.flatten() {
            let _ = std::fs::remove_file(entry.path());
        }
    }
    if let Some((name, bytes)) = bytes {
        std::fs::create_dir_all(&dir).map_err(|e| e.to_string())?;
        std::fs::write(dir.join(name), bytes).map_err(|e| e.to_string())?;
    }
    Ok(())
}

/// What Settings shows of the kept DLL: its name, size and SHA-256 (to compare with the file
/// the player checked), or nothing.
pub(crate) fn mfg_status() -> serde_json::Value {
    let Some(path) = mfg_unlocker() else {
        return serde_json::json!({});
    };
    let bytes = std::fs::read(&path).unwrap_or_default();
    let digest = ring::digest::digest(&ring::digest::SHA256, &bytes);
    let sha256: String = digest
        .as_ref()
        .iter()
        .map(|byte| format!("{byte:02x}"))
        .collect();
    serde_json::json!({
        "file": path.file_name().map(|name| name.to_string_lossy().into_owned()),
        "size": bytes.len(),
        "sha256": sha256,
    })
}

/// What the F1 menu's file holds, told apart.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub(crate) struct MenuChoices {
    /// The mode with the launcher's own choices among them put in (DLSS, frame generation, the
    /// frame-rate cap, the panel, the mouse).
    pub mode: Mode,
    /// The runner's switches: set to the value, or (an empty one) taken away.
    pub switches: Vec<(String, String)>,
    /// The file's text with the switches alone: what stays in it.
    pub rest: String,
    /// Whether the file held more than switches, and is to be written again as `rest`.
    pub folded: bool,
}

/// Names in the F1 menu's file that are not switches for the runner: the launcher's own
/// choices (which it turns into switches itself), what only the base's own launcher acts on
/// (the frame-generation mod it downloads), and the folders the launcher alone decides.
pub(crate) fn menu_is_launchers(name: &str) -> bool {
    // The menu's language is the runner's own (it reads it at the start): it stays a switch.
    (name.starts_with("VICTORY_MENU_") && name != "VICTORY_MENU_LANGUAGE")
        || matches!(
            name,
            "VICTORY_PANEL"
                | "VICTORY_MOUSE_CAPTURE"
                | "VICTORY_MFG_UNLOCKER"
                | "VICTORY_FORCE_MFG_RTX40"
                | "VICTORY_CACHE_DIR"
                | "VICTORY_DATA_DIR"
                | "VICTORY_STREAMLINE_DIR"
                | "VICTORY_HOME"
        )
}

/// Reads the F1 menu's file (`VICTORY_NAME=value` lines; the runner writes one for every
/// setting changed in the menu) over `mode`.
pub(crate) fn menu_choices(text: &str, mode: Mode) -> MenuChoices {
    let mut choices = MenuChoices {
        mode,
        ..MenuChoices::default()
    };
    for line in text.lines() {
        let line = line.trim();
        if line.starts_with('#') {
            // Its heading stays.
            choices.rest.push_str(line);
            choices.rest.push_str("\r\n");
            continue;
        }
        let Some((name, value)) = line.split_once('=') else {
            continue;
        };
        let (written, value) = (name.trim(), value.trim());
        // Builds on Darner (0.20 and newer) write `DARNER_` names; they are the same switches
        // as the old `VICTORY_` ones (the runner reads both), and the launch table names them
        // `VICTORY_`: taken under that name, so that a choice made in F1 goes over the table's
        // and an empty one takes the table's away. Until 0.4.3 these lines were passed over,
        // and nothing changed in F1 applied at the next start.
        let canonical = written
            .strip_prefix("DARNER_")
            .map(|rest| format!("VICTORY_{rest}"));
        let name = canonical.as_deref().unwrap_or(written);
        if !name.starts_with("VICTORY_") || !script_preset::is_switch_name(name) {
            continue;
        }
        if !menu_is_launchers(name) {
            // The file keeps the name the menu wrote, so the menu reads it back as it was.
            choices.rest.push_str(written);
            choices.rest.push('=');
            choices.rest.push_str(value);
            choices.rest.push_str("\r\n");
            choices.switches.push((name.to_owned(), value.to_owned()));
            continue;
        }
        choices.folded = true;
        match name {
            "VICTORY_MENU_DLSS" => {
                choices.mode.dlss = match value {
                    "off" => Dlss::Off,
                    // The build has no DLAA: its sharpest mode instead.
                    "quality" | "dlaa" => Dlss::Quality,
                    "balanced" => Dlss::Balanced,
                    "performance" => Dlss::Performance,
                    _ => choices.mode.dlss,
                };
            }
            // Turned off in the menu it stays ready, so that F6 still turns it on in the game.
            "VICTORY_MENU_FRAMEGEN" => {
                choices.mode.framegen = match (value.parse::<u32>(), choices.mode.framegen) {
                    (Ok(0), FrameGen::On) => FrameGen::Keys,
                    (Ok(0), other) => other,
                    (Ok(_), _) => FrameGen::On,
                    (Err(_), other) => other,
                };
            }
            // The menu's "none" is a cap of 1000.
            "VICTORY_MENU_FPS" => {
                if let Ok(cap) = value.parse::<u32>() {
                    choices.mode.fps_cap = if cap >= 1000 { 0 } else { cap };
                }
            }
            "VICTORY_PANEL" => choices.mode.panel = value == "1",
            "VICTORY_MOUSE_CAPTURE" => choices.mode.mouse = value == "1",
            // The console and its picture size (the build is Series S, sized by the DLSS mode),
            // and the rest of the list above: not this build's to change.
            _ => {}
        }
    }
    choices
}

/// What the F1 menu shows as the launcher's own choices: it reads them from these variables,
/// so they are given what the start really sets.
fn menu_shown(mode: &Mode, settings: &BTreeMap<String, String>) -> Vec<(&'static str, String)> {
    let dlss = settings
        .get("VICTORY_DLSS_MODE")
        .filter(|_| settings.get("VICTORY_DLSS").is_some_and(|on| on == "1"))
        .map_or("off", String::as_str);
    let size = match dlss {
        "balanced" => "626",
        "performance" => "540",
        _ => "720",
    };
    let generated = settings
        .get("VICTORY_FRAMEGEN_X")
        .map_or("0", String::as_str);
    let cap = if mode.fps_cap == 0 {
        1000
    } else {
        mode.fps_cap
    };
    vec![
        ("VICTORY_MENU_DLSS", dlss.to_owned()),
        ("VICTORY_MENU_S_RES", size.to_owned()),
        ("VICTORY_MENU_FRAMEGEN", generated.to_owned()),
        ("VICTORY_MENU_FPS", cap.to_string()),
    ]
}

#[derive(Clone, Debug, Default, Deserialize)]
struct LeaveOut {
    #[serde(default)]
    always: Vec<String>,
    #[serde(default)]
    skinning: Vec<String>,
    #[serde(default)]
    rays: Vec<String>,
}

/// One step of the table: where `when` holds, `set` is set and `unset` is taken away.
#[derive(Clone, Debug, Default, Deserialize)]
struct Step {
    #[serde(default)]
    when: BTreeMap<String, serde_json::Value>,
    #[serde(default)]
    set: BTreeMap<String, String>,
    #[serde(default)]
    unset: Vec<String>,
}

/// What a build's start needs: its runner, the runner's arguments, its folders and its switches.
#[derive(Clone, Debug, Deserialize)]
pub(crate) struct Manifest {
    format: u32,
    /// The build's number, for the log ("0.10").
    #[serde(default)]
    pub build: String,
    /// The runner, from the build's folder.
    runner: String,
    /// The runner's arguments; `{game}` is the title's program.
    args: Vec<String>,
    /// The shader cache and the saves, as folder names under `%LOCALAPPDATA%\VIctory`.
    cache: String,
    data: String,
    /// NVIDIA's files, from `%LOCALAPPDATA%\VIctory`.
    nvidia: String,
    #[serde(default)]
    leave_out: LeaveOut,
    steps: Vec<Step>,
}

/// A path inside a folder: parts of plain names only, never up or absolute.
fn inside(path: &str) -> bool {
    !path.is_empty() && path.split('/').all(crate::build_zip::valid_component)
}

impl Manifest {
    fn parse(text: &str) -> Result<Manifest, String> {
        let manifest: Manifest = serde_json::from_str(text.trim_start_matches('\u{feff}'))
            .map_err(|error| format!("the build's launch table cannot be read: {error}"))?;
        if manifest.format != 1 {
            return Err(format!(
                "the build's launch table has format {}, and this launcher reads format 1: update the launcher",
                manifest.format
            ));
        }
        if !inside(&manifest.runner) || !manifest.runner.to_ascii_lowercase().ends_with(".exe") {
            return Err("the build's launch table names no runner inside the build".into());
        }
        for folder in [&manifest.cache, &manifest.data] {
            if !crate::build_zip::valid_component(folder) {
                return Err(
                    "the build's launch table names a folder that is not a plain name".into(),
                );
            }
        }
        if !inside(&manifest.nvidia) {
            return Err("the build's launch table names NVIDIA's folder outside its place".into());
        }
        if manifest.args.is_empty() {
            return Err("the build's launch table gives the runner no arguments".into());
        }
        let hash =
            |text: &String| text.len() == 16 && text.bytes().all(|byte| byte.is_ascii_hexdigit());
        let out = &manifest.leave_out;
        if !out
            .always
            .iter()
            .chain(&out.skinning)
            .chain(&out.rays)
            .all(hash)
        {
            return Err("the build's launch table lists a pass that is not a shader hash".into());
        }
        for step in &manifest.steps {
            for name in step.set.keys().chain(&step.unset) {
                if !script_preset::is_switch_name(name) {
                    return Err(format!(
                        "the build's launch table sets {name}, which is not a switch"
                    ));
                }
            }
        }
        Ok(manifest)
    }

    fn builtin() -> Manifest {
        Manifest::parse(BUILTIN).expect("the launcher's own launch table is valid")
    }

    /// The table of the build in `package`: its own `linkoarts.json`, else the one of build 0.10.
    /// A table that cannot be used is an error, so a newer build is never started with older settings.
    fn of_package(package: &Path) -> Result<Manifest, String> {
        match std::fs::read_to_string(package.join(MANIFEST_FILE)) {
            Ok(text) => Manifest::parse(&text),
            Err(error) if error.kind() == std::io::ErrorKind::NotFound => Ok(Manifest::builtin()),
            Err(error) => Err(format!("{MANIFEST_FILE} cannot be read: {error}")),
        }
    }

    fn runner(&self, package: &Path) -> PathBuf {
        self.runner
            .split('/')
            .fold(package.to_path_buf(), |path, part| path.join(part))
    }

    /// The switches for a start in `mode` on a card of unknown video memory ([`Manifest::settings_for`]).
    #[cfg(test)]
    pub(crate) fn settings(
        &self,
        mode: &Mode,
        nvidia_dir: Option<&str>,
    ) -> BTreeMap<String, String> {
        self.settings_for(mode, nvidia_dir, None)
    }

    /// [`Self::settings_on`] for a card whose maker is not known: only its video memory.
    #[cfg(test)]
    pub(crate) fn settings_for(
        &self,
        mode: &Mode,
        nvidia_dir: Option<&str>,
        vram_gb: Option<f64>,
    ) -> BTreeMap<String, String> {
        let card = Card {
            nvidia: false,
            vendor: None,
            vram_gb,
        };
        self.settings_on(mode, nvidia_dir, &card)
    }

    /// The switches for a start in `mode`. `nvidia_dir` is NVIDIA's folder when its files are there:
    /// without them DLSS and frame generation stay off, as `play.ps1` leaves them. A step may name
    /// the card's video memory as `vram` ([`vram_tier`]) and its maker as `vendor` (`nvidia`,
    /// `amd`, `intel` or `unknown`).
    pub(crate) fn settings_on(
        &self,
        mode: &Mode,
        nvidia_dir: Option<&str>,
        card: &Card,
    ) -> BTreeMap<String, String> {
        let vram_gb = card.vram_gb;
        let dlss = if nvidia_dir.is_some() {
            mode.dlss
        } else {
            Dlss::Off
        };
        let flag = serde_json::Value::Bool;
        let context: BTreeMap<&str, serde_json::Value> = [
            ("dlss", serde_json::Value::String(dlss.word().into())),
            (
                "framegen",
                serde_json::Value::String(mode.framegen.word().into()),
            ),
            ("less_shadows", flag(mode.less_shadows)),
            (
                "detail",
                serde_json::Value::String(mode.detail.word().into()),
            ),
            ("panel", flag(mode.panel)),
            ("mouse", flag(mode.mouse)),
            ("start_key", flag(mode.start_key)),
            ("skinning", flag(mode.skinning)),
            ("rays", flag(mode.rays)),
            ("vram", serde_json::Value::String(vram_tier(vram_gb).into())),
            (
                "memory",
                serde_json::Value::String(mode.memory.word().into()),
            ),
            (
                "vendor",
                serde_json::Value::String(card.vendor.unwrap_or("unknown").into()),
            ),
        ]
        .into_iter()
        .collect();
        let mut out: Vec<&str> = self.leave_out.always.iter().map(String::as_str).collect();
        if !mode.skinning {
            out.extend(self.leave_out.skinning.iter().map(String::as_str));
        }
        if !mode.rays {
            out.extend(self.leave_out.rays.iter().map(String::as_str));
        }
        // As PowerShell rounds: to the nearest whole number, a half to the even one.
        let interval = match mode.fps_cap {
            0 => 1000,
            cap => (1_000_000.0 / f64::from(cap)).round_ties_even() as u64,
        };
        let fill = |value: &str| {
            value
                .replace("{leave_out}", &out.join(","))
                .replace("{frame_interval_us}", &interval.to_string())
                .replace("{dlss}", dlss.word())
                .replace("{nvidia_dir}", nvidia_dir.unwrap_or_default())
        };
        let holds = |step: &Step| {
            step.when.iter().all(|(name, wanted)| {
                let Some(have) = context.get(name.as_str()) else {
                    // A condition this launcher does not know never holds.
                    return false;
                };
                match wanted {
                    serde_json::Value::Array(any) => any.contains(have),
                    one => one == have,
                }
            })
        };
        let mut settings = BTreeMap::new();
        for step in self.steps.iter().filter(|step| holds(step)) {
            for (name, value) in &step.set {
                settings.insert(name.clone(), fill(value));
            }
            for name in &step.unset {
                settings.remove(name);
            }
        }
        // The mouse, from the launcher's settings: only what differs from the runner's own.
        let mode = mode.checked();
        if mode.mouse_sens != 100 {
            settings.insert(
                "VICTORY_MOUSE_SENS".into(),
                short(MOUSE_SENS * f64::from(mode.mouse_sens) / 100.0),
            );
        }
        if mode.mouse_invert_y {
            settings.insert("VICTORY_MOUSE_INVERT_Y".into(), "1".into());
        }
        if mode.mouse_floor != MOUSE_FLOOR {
            settings.insert(
                "VICTORY_MOUSE_FLOOR".into(),
                short(f64::from(mode.mouse_floor) / 100.0),
            );
        }
        settings
    }
}

/// The card's video memory as a launch table's `vram` condition names it: `small` under 7.5 GB
/// (6 GB cards), `8gb` up to 11.5 GB (8 and 10 GB cards; Windows reports 8 GB as 7.9-8.0),
/// `big` from there (12 GB and more), `unknown` when no card said. A launcher older than the
/// condition never takes a step that names it, so a table keeps its 8 GB settings in steps
/// without one and changes them for the other sizes.
pub(crate) fn vram_tier(vram_gb: Option<f64>) -> &'static str {
    match vram_gb {
        None => "unknown",
        Some(gb) if gb < 7.5 => "small",
        Some(gb) if gb < 11.5 => "8gb",
        Some(_) => "big",
    }
}

/// The card a start is for: whether it is NVIDIA's (the shaders are translated for its 32-lane
/// waves then), its maker as a launch table's `vendor` names it, and its video memory.
#[derive(Clone, Copy, Debug, Default)]
pub(crate) struct Card {
    pub nvidia: bool,
    pub vendor: Option<&'static str>,
    pub vram_gb: Option<f64>,
}

/// The maker of the card a build runs on: NVIDIA when there is an NVIDIA card (the build is
/// made for it), else AMD's, else Intel's; None when no card says (`vendor` is then `unknown`).
pub(crate) fn card_vendor(
    makers: impl IntoIterator<Item = Option<&'static str>> + Clone,
) -> Option<&'static str> {
    ["nvidia", "amd", "intel"]
        .into_iter()
        .find(|want| makers.clone().into_iter().any(|maker| maker == Some(*want)))
}

/// `%LOCALAPPDATA%\VIctory`: where the build's own scripts keep the saves, the cache and NVIDIA's files.
fn victory_base() -> PathBuf {
    brand::local_base().join("VIctory")
}

/// Where the build's saves and F10 files go: a test launcher (`testbuild`) has its own, so the
/// player's are never touched (the shader cache and NVIDIA's files stay shared: they are only
/// read and filled, and a cold cache would take half an hour).
fn data_base() -> PathBuf {
    if cfg!(feature = "testbuild") {
        brand::local_base().join("VIctory-LinkoTest")
    } else {
        victory_base()
    }
}

/// The online launcher's saves folder beside the single-player launcher's (`<data>-mp`): a newer
/// build of the online launcher never opens the single-player saves. Not `<data>-online`: that is
/// the single-player launcher's folder of online play (`mode_data`), and its RP one `<data>-rp`.
/// `None` in the single-player launcher, whose folder is the one every player has.
fn own_data_name(data: &str) -> Option<String> {
    (!brand::SP).then(|| format!("{data}-mp"))
}

/// What the online launcher takes over at its first start, as (from, to) folder names beside each
/// other: the single-player data, and the data of online and of RP play, each into its own.
pub(crate) fn takeover_names(data: &str) -> Vec<(String, String)> {
    let own = format!("{data}-mp");
    let mut out = vec![(data.to_owned(), own.clone())];
    for mode in [super::accounts::ONLINE_SAVES, super::accounts::RP_SAVES] {
        out.push((format!("{data}-{mode}"), format!("{own}-{mode}")));
    }
    out
}

/// Once, at the online launcher's first start: the player's saves, F10 files and the game's own
/// settings and storage are copied (not moved) into its own folders: those of single player, of
/// online play and of RP play (a player of RP keeps the RP saves, the RP character's storage and
/// what the game was told once, as the terms of its first start). Each folder is taken only while
/// the online launcher has none of its own. Says what it did.
pub(crate) fn take_saves() -> Option<String> {
    if brand::SP {
        return None;
    }
    let name = manifest().unwrap_or_else(|_| Manifest::builtin()).data;
    let mut notes = Vec::new();
    for (from, to) in takeover_names(&name) {
        let (from, to) = (data_base().join(from), data_base().join(to));
        if to.exists() || !from.join("7952987A").is_dir() {
            continue;
        }
        notes.push(match crate::saves::copy_tree(&from, &to) {
            Ok(()) => format!(
                "Copied to the online launcher's own folder: {} (the ones in {} are left as they are).",
                to.display(),
                from.display()
            ),
            Err(error) => {
                let _ = std::fs::remove_dir_all(&to);
                format!("Could not copy {} to {}: {error}", from.display(), to.display())
            }
        });
    }
    (!notes.is_empty()).then(|| notes.join(" "))
}

/// The single-player launcher's save the next start of it continues, for the online launcher to
/// take it (the owner's word of 19 Dec 2026: "import of saves from SP"). None in the
/// single-player launcher, or when it has none on this PC.
pub(crate) fn sp_save_folder() -> Option<PathBuf> {
    if brand::SP {
        return None;
    }
    let name = manifest().unwrap_or_else(|_| Manifest::builtin()).data;
    crate::saves::save_folder(&data_base().join(name))
}

/// The SP edition's stable build: the tag its channel named last (kept in the workspace), else
/// the one it was made with.
pub(crate) fn sp_stable_tag() -> String {
    std::fs::read_to_string(workspace().join("sp-channel.txt"))
        .ok()
        .map(|t| t.trim().to_owned())
        .filter(|t| valid_tag(t))
        .unwrap_or_else(|| brand::SP_BUILD.to_owned())
}

/// Reads the SP edition's channel (a thread at the launcher's start) and keeps the tag it names.
pub(crate) fn sp_follow_channel() {
    if !brand::SP {
        return;
    }
    std::thread::spawn(|| {
        let agent = ureq::AgentBuilder::new()
            .timeout(std::time::Duration::from_secs(20))
            .user_agent(brand::USER_AGENT)
            .build();
        let Some(text) = agent
            .get(brand::SP_CHANNEL)
            .call()
            .ok()
            .and_then(|r| r.into_string().ok())
        else {
            return;
        };
        let tag = text
            .lines()
            .map(str::trim)
            .find(|l| !l.is_empty() && !l.starts_with('#'));
        if let Some(tag) = tag.filter(|t| valid_tag(t)) {
            let _ = std::fs::create_dir_all(workspace());
            let _ = std::fs::write(workspace().join("sp-channel.txt"), tag);
        }
    });
}

/// The build's folder: the ZIP's contents.
pub(crate) fn package_dir() -> PathBuf {
    repo_dir(REPO)
}

/// What the installed build's launch table sets for `mode` on `card` (`VICTORY_` names), before
/// the F1 menu's lines and the player's own: what the Mode tab's F1 settings show as the build's.
pub(crate) fn table_settings(mode: &Mode, card: &Card) -> BTreeMap<String, String> {
    let Ok(manifest) = manifest() else {
        return BTreeMap::new();
    };
    let nvidia = nvidia_dir().display().to_string();
    manifest.settings_on(mode, nvidia_ready().then_some(nvidia.as_str()), card)
}

/// The table of the installed build (of build 0.10 while none is installed).
fn manifest() -> Result<Manifest, String> {
    Manifest::of_package(&package_dir())
}

/// The runner's program name in lower case ("linkoarts-vi.exe"): the window LinkoArts build's
/// own keys are for.
pub(crate) fn runner_file_name() -> String {
    runner_exe()
        .file_name()
        .map(|name| name.to_string_lossy().to_ascii_lowercase())
        .unwrap_or_default()
}

/// The runner of the installed build; where it would be when the table cannot be read.
pub(crate) fn runner_exe() -> PathBuf {
    let package = package_dir();
    manifest()
        .unwrap_or_else(|_| Manifest::builtin())
        .runner(&package)
}

/// Whether the build's runner is running (the game, started by this launcher or not): Windows
/// does not let a program it runs be opened for writing. Nothing is written.
pub(crate) fn runner_in_use() -> bool {
    let exe = runner_exe();
    if !exe.is_file() {
        return false;
    }
    #[cfg(windows)]
    {
        const SHARING_VIOLATION: i32 = 32;
        matches!(
            std::fs::OpenOptions::new().write(true).open(&exe),
            Err(error) if error.raw_os_error() == Some(SHARING_VIOLATION)
        )
    }
    #[cfg(not(windows))]
    {
        false
    }
}

/// The shader cache: in the folder the player chose, else where the build's scripts keep it.
pub(crate) fn cache_dir(chosen: Option<PathBuf>) -> PathBuf {
    let name = manifest().unwrap_or_else(|_| Manifest::builtin()).cache;
    chosen.unwrap_or_else(victory_base).join(name)
}

/// The saves, where the build's scripts keep them.
pub(crate) fn data_dir() -> PathBuf {
    let data = manifest().unwrap_or_else(|_| Manifest::builtin()).data;
    data_base().join(own_data_name(&data).unwrap_or(data))
}

/// NVIDIA's folder (where `Скачать DLSS (один раз).cmd` and the launcher's own download put the files).
pub(crate) fn nvidia_dir() -> PathBuf {
    manifest()
        .unwrap_or_else(|_| Manifest::builtin())
        .nvidia
        .split('/')
        .fold(victory_base(), |path, part| path.join(part))
}

/// AMD's FidelityFX runtime for FSR (`fidelityfx.rs`): the launcher's own folder, by the SDK's
/// version, beside NVIDIA's.
pub(crate) fn amd_dir() -> PathBuf {
    victory_base()
        .join("amd-fidelityfx")
        .join(crate::fidelityfx::VERSION)
}

/// Whether AMD's FidelityFX runtime is there: FSR upscaling and FSR frame generation work.
pub(crate) fn amd_ready() -> bool {
    crate::fidelityfx::ready(&amd_dir())
}

/// Whether a card makes NVIDIA's own frame generation (DLSS-G): the RTX 40 and 50 series, their
/// laptop cards, and the workstation cards of those generations (`RTX 4000 Ada`, `RTX PRO 6000
/// Blackwell`). Not the RTX 20 and 30 series, the GTX, an Ampere or Turing workstation card
/// (`RTX A4000`, `Quadro RTX 4000`).
pub(crate) fn has_dlss_g(name: &str) -> bool {
    let n = name.to_ascii_uppercase();
    if !n.contains("RTX") || n.contains("QUADRO") {
        return false;
    }
    if n.contains(" ADA") || n.contains("BLACKWELL") {
        return true;
    }
    n.split(|c: char| !c.is_ascii_alphanumeric()).any(|word| {
        word.len() == 4
            && word.bytes().all(|b| b.is_ascii_digit())
            && matches!(&word[..2], "40" | "50")
    })
}

/// Whether this PC gets AMD's FidelityFX runtime (`fidelityfx.rs`): no card of it makes DLSS-G, so
/// frame generation is FSR's (and on a card without DLSS the upscaler too). 20 of 22 reports of
/// 0.49.0 from RTX 20 and 30 cards had no frame generation at all: "FSR not there: LARP_FSR_PATH
/// unset" (20 Dec 2026), the runtime being fetched for AMD and Intel cards only. Not while the
/// cards are not known yet.
pub(crate) fn wants_fsr(gpus: &[(Option<&str>, String)]) -> bool {
    !gpus.is_empty()
        && !gpus
            .iter()
            .any(|(vendor, name)| *vendor == Some("nvidia") && has_dlss_g(name))
}

/// FSR in place of DLSS on a card without it (AMD, Intel): with AMD's runtime there and an upscaler
/// chosen in the Mode tab, the start's switches name FSR, at the render size the Mode tab's choice
/// is for, and FSR's frame generation when frame generation is on (FSR makes one frame between
/// two). The build's table, made for NVIDIA, turns the upscaler off without NVIDIA's files.
fn fsr_in_place_of_dlss(settings: &mut BTreeMap<String, String>, mode: &Mode) {
    let scale = match mode.dlss {
        Dlss::Off => return,
        Dlss::Quality => "0.667",
        Dlss::Balanced => "0.58",
        Dlss::Performance => "0.5",
    };
    settings.insert("VICTORY_UPSCALER".into(), "fsr".into());
    settings.insert("VICTORY_UPSCALER_SCALE".into(), scale.into());
    settings.remove("VICTORY_DLSS_PATH");
    settings.remove("VICTORY_STREAMLINE_DIR");
    if mode.framegen == FrameGen::On {
        settings.insert("VICTORY_FRAME_GENERATOR".into(), "fsr".into());
        settings.insert("VICTORY_FRAME_GENERATION".into(), "2x".into());
    }
}

/// Whether NVIDIA's files are there, as `play.ps1` asks it: by the interposer.
pub(crate) fn nvidia_ready() -> bool {
    nvidia_dir().join("sl.interposer.dll").is_file()
}

/// The title's own settings file inside a data folder (its picture settings, among them the ones
/// the build's frame rates were measured with).
const TITLE_SETTINGS: &str = "7952987A/storage/settings/settings.xml";

/// The settings a save profile keeps besides its saves: the title's own, and on larp the F10
/// menu's (`settings.ini`) and its start options (`menu_style.ini`: gamepad or keyboard, prompts).
const PROFILE_SETTINGS: [&str; 3] = [
    TITLE_SETTINGS,
    "7952987A/settings.ini",
    "7952987A/menu_style.ini",
];

/// Which of `settings.ini`'s keys an import set (`linko_menu::imported_keys`): it goes with that
/// `settings.ini` only. Without it, at the new profile's first Play the build's table would put
/// its own over the imported `default`s.
const IMPORTED_KEYS: &str = "7952987A/linkoarts-imported.txt";

/// Gives a new save profile the settings of the one played before. A profile made for "Start
/// fresh" or from a copied save holds only the saves; without this the title would start it with
/// its default settings (slower than the ones the build was measured with) and F10 with none of
/// the player's or the Mode tab's choices. Nothing is overwritten. Returns the files written.
pub(crate) fn carry_title_settings(from: &Path, to: &Path) -> Vec<PathBuf> {
    let part = |root: &Path, file: &str| {
        file.split('/')
            .fold(root.to_path_buf(), |path, part| path.join(part))
    };
    if from == to {
        return Vec::new();
    }
    let copy = |file: &str| {
        let (source, target) = (part(from, file), part(to, file));
        if !source.is_file() || target.exists() {
            return None;
        }
        std::fs::create_dir_all(target.parent()?).ok()?;
        std::fs::copy(&source, &target).ok()?;
        Some(target)
    };
    let mut copied: Vec<PathBuf> = PROFILE_SETTINGS
        .iter()
        .filter_map(|file| copy(file))
        .collect();
    if copied.iter().any(|p| p.ends_with("settings.ini")) {
        copied.extend(copy(IMPORTED_KEYS));
    }
    copied
}

/// The data folder the next start of LinkoArts build plays from: the active save profile's, else
/// the build's own. F10's files are read from there, so the launcher reads and writes them there.
pub(crate) fn larp_data_dir() -> PathBuf {
    let base = project_data(REPO);
    crate::saves::active_data(&base).unwrap_or(base)
}

/// The data folder of a start (`VICTORY_DATA_DIR`) by its saves profile (accounts.rs): single
/// player's `base`, else `<base>-<profile>` beside it (`data-coolfox-online`, `-rp`). Online and
/// RP have folders of their own, with their own saves, storage and achievements, so nothing of a
/// server's character reaches the single-player game; the shader cache stays one.
pub(crate) fn mode_data_in(base: &Path, profile: Option<&str>) -> PathBuf {
    match profile {
        None => base.to_path_buf(),
        Some(profile) => {
            let name = base
                .file_name()
                .map(|n| n.to_string_lossy().into_owned())
                .unwrap_or_else(|| "data".to_owned());
            base.with_file_name(format!("{name}-{profile}"))
        }
    }
}

/// [`mode_data_in`] of the build's data folder.
pub(crate) fn mode_data(profile: Option<&str>) -> PathBuf {
    mode_data_in(&project_data(REPO), profile)
}

/// The data folders a copy of the saves takes (save_backups.rs): single player's (the active
/// save profile's), online's and RP's.
pub(crate) fn save_places() -> Vec<(&'static str, PathBuf)> {
    vec![
        (crate::save_backups::SINGLE, larp_data_dir()),
        (
            super::accounts::ONLINE_SAVES,
            mode_data(Some(super::accounts::ONLINE_SAVES)),
        ),
        (
            super::accounts::RP_SAVES,
            mode_data(Some(super::accounts::RP_SAVES)),
        ),
    ]
}

/// Launcher 0.8.19 and older kept a profile's saves (`saves-online`, `saves-rp`) in the
/// single-player data folders (`singles`): they move, once, to the profile's own folder `mode`,
/// under the same name. A profile already there is not overwritten (the old one stays where it
/// is). Returns the folders moved.
pub(crate) fn move_profile_saves(
    singles: &[PathBuf],
    mode: &Path,
    profile: &str,
) -> std::io::Result<Vec<PathBuf>> {
    let saves = format!("saves-{profile}");
    let mut moved = Vec::new();
    for single in singles {
        let titles = std::fs::read_dir(single).into_iter().flatten().flatten();
        for title in titles {
            let name = title.file_name().to_string_lossy().into_owned();
            let from = title.path().join(&saves);
            if !(name.len() == 8 && name.bytes().all(|b| b.is_ascii_hexdigit())) || !from.is_dir() {
                continue;
            }
            let to = mode.join(&name).join(&saves);
            if to.exists() {
                continue;
            }
            std::fs::create_dir_all(mode.join(&name))?;
            if std::fs::rename(&from, &to).is_err() {
                // Another drive: a whole copy first, under a name the game does not read.
                let part = mode.join(&name).join(format!(".moving-{saves}"));
                let _ = std::fs::remove_dir_all(&part);
                crate::saves::copy_tree(&from, &part)?;
                std::fs::rename(&part, &to)?;
                std::fs::remove_dir_all(&from)?;
            }
            moved.push(to);
        }
    }
    Ok(moved)
}

/// The tag of the installed build ("v0.10"); none when none is installed or it was not recorded.
pub(crate) fn installed_tag() -> Option<String> {
    std::fs::read_to_string(built_file(REPO))
        .ok()
        .map(|tag| tag.trim().to_string())
        .filter(|tag| !tag.is_empty())
}

/// Sets `command`'s environment for a start of the title (`playing`), else for the runner's
/// `shaders` and `warm`, as the build's `play.ps1` and `shaders.ps1` set it. Every `VICTORY_`
/// variable the launcher itself was started with is taken away first, as the scripts do.
pub(crate) fn environment(
    command: &mut Command,
    playing: bool,
    mode: &Mode,
    extra: &str,
    card: Card,
) -> Result<Vec<String>, String> {
    let manifest = manifest()?;
    let mut notes = Vec::new();
    // (Builds on Darner, the base's new name, read `DARNER_` as well as the old `VICTORY_`.)
    for (name, _) in std::env::vars_os() {
        let name_text = name.to_string_lossy();
        if name_text.starts_with("VICTORY_") || name_text.starts_with("DARNER_") {
            command.env_remove(name);
        }
    }
    let runner = manifest.runner(&package_dir());
    if let Some(folder) = runner.parent() {
        command.current_dir(folder);
    }
    command.env("VICTORY_CACHE_DIR", project_cache(REPO));
    if !playing {
        // NVIDIA runs waves 32 lanes wide; the shaders are translated for that, and the cache must match the game's.
        if card.nvidia {
            command.env("VICTORY_HOST_WAVE", "32");
        }
        // The start's own switches too: some of them pick the form of a translation and are part
        // of the shader cache's key (`VICTORY_EARLY_DEPTH`, and from build 0.20 `VICTORY_NAN_SCRUB`,
        // `VICTORY_BVH_MISS`, `VICTORY_EXACT64`, `VICTORY_SAMPLED_MARKS`). Without them every
        // shader translated ahead was made under another key than the game asks for, and the
        // game translated them all again while it was played. The rest change no translation.
        let settings = manifest.settings_on(mode, None, &card);
        for (name, value) in &settings {
            if !matches!(name.as_str(), "VICTORY_CACHE_DIR" | "VICTORY_HOST_WAVE") {
                command.env(name, value);
            }
        }
        return Ok(notes);
    }
    // What the player changed in the F1 menu: the launcher's own choices among it go over the
    // mode here (the window takes them into its settings as well, `App::take_f1_menu`), and
    // the runner's switches are set below.
    let menu = menu_choices(
        &std::fs::read_to_string(menu_file()).unwrap_or_default(),
        *mode,
    );
    let mode = &menu.mode;
    let nvidia = nvidia_dir();
    let ready = nvidia_ready();
    let nvidia_text = nvidia.display().to_string();
    let mut settings = manifest.settings_on(mode, ready.then_some(nvidia_text.as_str()), &card);
    // AMD's FidelityFX runtime, when it is there: FSR in F10 works on any card, and on a card
    // without DLSS it is the upscaler (14 Dec 2026: "FSR not there: LARP_FSR_PATH unset").
    let amd = amd_ready();
    let fsr = amd && !card.nvidia && mode.dlss != Dlss::Off;
    if amd {
        settings.insert("VICTORY_FSR_PATH".into(), amd_dir().display().to_string());
    }
    if fsr {
        fsr_in_place_of_dlss(&mut settings, mode);
        if let Some(note) = super::linko_menu::fsr_once() {
            notes.push(note);
        }
        notes.push(format!(
            "FSR in place of DLSS on this card ({}): AMD's FidelityFX runtime from {}.",
            card.vendor.unwrap_or("unknown"),
            amd_dir().display()
        ));
    } else if !card.nvidia && mode.dlss != Dlss::Off {
        notes.push(format!(
            "No upscaler: AMD's FSR files are not in {}. Get them in Settings (from AMD's GitHub).",
            amd_dir().display()
        ));
    }
    notes.push(format!(
        "LinkoArts build {}: {} switches; DLSS {}; frame generation {}.",
        manifest.build,
        settings.len(),
        if ready { mode.dlss.word() } else { "off" },
        match (
            settings.get("VICTORY_FRAMEGEN_X").map(String::as_str),
            mode.framegen
        ) {
            (Some("0"), _) => "ready and off (F6 turns it on, F5 off)",
            (Some(_), _) => "on (F5 turns it off, F6 on)",
            (None, FrameGen::Off) => "off",
            (None, _) => "off: it needs DLSS",
        }
    ));
    if !ready && mode.dlss != Dlss::Off && card.nvidia {
        notes.push(format!(
            "DLSS is not on: NVIDIA's files are not in {nvidia_text}. Get them in Settings (from NVIDIA's GitHub); the game is 2-3 fps faster with DLSS."
        ));
    }
    // A build on larp: what the player chose in F10 (its settings.ini) wins over the table.
    let chosen = super::linko_menu::larp_ini_chosen();
    // And what F10 also shows goes into its file instead of a variable, so F10 changes it while
    // playing (a variable would fix it there).
    let (in_file, file_notes) = super::linko_menu::larp_table_into_ini(&settings);
    notes.extend(file_notes);
    for (name, value) in &settings {
        if chosen.contains(&name.as_str()) || in_file.iter().any(|n| n == name) {
            continue;
        }
        command.env(name, value);
    }
    if !chosen.is_empty() {
        notes.push(format!(
            "Chosen in F10 and kept over the build's table: {}.",
            chosen.join(", ")
        ));
    }
    // The F1 menu: what it shows as chosen, where it saves a change, and the switches changed
    // in it earlier, over the build's own.
    for (name, value) in menu_shown(mode, &settings) {
        command.env(name, value);
    }
    // RTX 20 and 30: the MFG Unlocker the player chose in Settings, with NVIDIA Streamline's
    // files when Settings has got them (a build on larp loads it; others pass it by).
    if let Some(dll) = mfg_unlocker() {
        command.env("VICTORY_MFG_UNLOCKER", "1");
        command.env("VICTORY_MFG_UNLOCKER_DLL", &dll);
        if ready {
            command.env("VICTORY_STREAMLINE_DIR", &nvidia);
        }
        notes.push(format!(
            "MFG Unlocker: {} (chosen in Settings){}.",
            dll.file_name()
                .map(|name| name.to_string_lossy().into_owned())
                .unwrap_or_default(),
            if ready {
                ""
            } else {
                "; NVIDIA's Streamline files are not there yet: get them in Settings"
            }
        ));
    }
    let _ = std::fs::create_dir_all(project_state(REPO));
    command.env("VICTORY_MENU_FILE", menu_file());
    // F1's restarts (save and restart, shader preparation, clearing the cache) are asked of the
    // launcher through this file from build 0.22 on: it starts the game again itself
    // (`launcher::play_with_restarts`).
    command.env(
        "VICTORY_MENU_RESTART_FILE",
        super::linko_menu::restart_file(),
    );
    // A build on larp keeps its settings in F10's files: a switch an older build's F1 menu left
    // in its file would fix one of them (F10 greys it out, an import of it does not apply).
    let fixing = super::linko_menu::larp_fixing_vars().unwrap_or_default();
    let (menu_switches, stale): (Vec<_>, Vec<_>) = menu.switches.iter().partition(|(name, _)| {
        name.strip_prefix("VICTORY_")
            .is_none_or(|rest| !fixing.contains(&format!("LARP_{rest}")))
    });
    if !stale.is_empty() {
        notes.push(format!(
            "Left out, an older build's F1 menu choice that would fix a setting of F10: {}.",
            stale
                .iter()
                .map(|(name, value)| format!("{name}={value}"))
                .collect::<Vec<_>>()
                .join(", ")
        ));
    }
    for (name, value) in &menu_switches {
        if value.is_empty() {
            command.env_remove(name);
        } else {
            command.env(name, value);
        }
    }
    if !menu_switches.is_empty() {
        notes.push(format!(
            "Changed in the F1 menu and kept, over the build's own settings ({}): {}. The menu's RESET line takes them back.",
            menu_switches.len(),
            menu_switches
                .iter()
                .map(|(name, value)| if value.is_empty() {
                    format!("{name} unset")
                } else {
                    format!("{name}={value}")
                })
                .collect::<Vec<_>>()
                .join(", ")
        ));
    }
    let data = project_data(REPO);
    let _ = std::fs::create_dir_all(&data);
    command.env("VICTORY_DATA_DIR", &data);
    command.env("VICTORY_CONTROLS_INI", keep_larp_controls());
    // After a start that lost the GPU (0x887a0005), the next one records device-removed data:
    // a new loss then names the command each list stopped at and the faulting address, in the
    // log and in the crash report (a small CPU cost, for this start only).
    // Until a start of this build has reached the world, its shaders are still being built
    // (25 minutes to more than an hour): the title's 30-second watchdog then takes a long
    // pipeline build for a hang and ends the run (`watchdog_start`, players of 12 Dec on 0.47).
    if !manifest.build.is_empty() && !warm_for(&manifest.build) {
        command.env("VICTORY_TITLE_WATCHDOG", "0");
        notes.push(format!(
            "Build {} has not reached the world on this PC yet: its shaders are still being built, so the game's own 30-second watchdog is off for this start (LARP_TITLE_WATCHDOG=0).",
            manifest.build
        ));
    }
    // The A/B of 15 Dec 2026 (`LARP_KEEP_DRAWN_PIPELINES=0` with NVIDIA's shader heap at 512 MiB
    // and its raise refused twice) is gone: the same players' starts with and without it had the
    // 1% lows at 7.2 against 23.4 fps (RTX 3090), 3.2 against 16 (3060) and 0.8 against 27 (5080),
    // and older launchers set it with 2048 MiB too. The variable is never set, and the mark an
    // older launcher left is taken away.
    forget_heap_fallback_in(&project_state(REPO));
    if dred_next() {
        command.env("VICTORY_D3D12_DRED", "1");
        notes.push(
            "The last start lost the GPU: device-removed data is on for this one (LARP_D3D12_DRED=1), so another loss names where it happened."
                .into(),
        );
    }
    // The player's own lines last, as the script's -More: they win.
    for (name, value) in extra.lines().filter_map(player_switch) {
        command.env(name, value);
    }
    Ok(notes)
}

/// The file naming the last build that reached the world on this PC ([`note_warm`]).
fn warm_file() -> PathBuf {
    project_state(REPO).join("warm-build.txt")
}

/// Whether a start of `build` has reached the world here, its shaders built.
fn warm_for(build: &str) -> bool {
    std::fs::read_to_string(warm_file()).is_ok_and(|s| s.trim() == build)
}

/// Whether the next start of the installed build is its first on this PC: the game prepares its
/// shaders, minutes with a counter of pipelines "being made" and the picture standing. The window
/// says so before Play and while it runs (a player of 0.49.0 closed the game after a minute of it,
/// 19 Dec 2026, taking it for a hang).
pub(crate) fn cold_start() -> bool {
    manifest().is_ok_and(|m| !m.build.is_empty() && !warm_for(&m.build))
}

/// The pipeline build of a start, as the game's lines tell it (`larp_gpu`): the most pipelines
/// queued at once, the queued now, and whether every queued one is made. The window shows it as a
/// bar while the game prepares its shaders (a player of 0.49.0 closed the game after a minute of
/// it, taking it for a hang).
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq, Serialize)]
pub(crate) struct PipelineBuild {
    pub peak: u64,
    pub queued: u64,
    pub done: bool,
}

impl PipelineBuild {
    /// Takes one line of the game's: `pipelines: those of the title's creations ... queued=83616`
    /// (the queue at its start), `pipelines since the last line: 580 made, ... 52569 queued`
    /// (every 5 s), `pipelines: every queued one is made` (the end); on the builds of the new base
    /// (0.49, which have neither), the renderer's line every 5 s: `... 1 draws/frame; dropped per
    /// frame: 0 without a host pipeline (8175 being made), ...`.
    pub(crate) fn take(&mut self, line: &str) {
        if let Some(made) = line.split_once(" being made)") {
            let queued = made
                .0
                .rsplit('(')
                .next()
                .and_then(|n| n.trim().parse::<u64>().ok());
            if let Some(queued) = queued {
                self.queued = queued;
                self.peak = self.peak.max(queued);
                self.done = queued == 0 && self.peak > 0;
            }
            return;
        }
        if !line.contains("pipelines") {
            return;
        }
        if line.contains("every queued one is made") {
            self.queued = 0;
            self.done = true;
            return;
        }
        let number = |digits: &str| digits.parse::<u64>().ok();
        let queued = if line.contains("pipelines since the last line:") {
            // "..., 9 workers making one, 52569 queued"
            line.trim_end()
                .strip_suffix(" queued")
                .and_then(|rest| rest.rsplit([' ', ',']).next())
                .and_then(number)
        } else if line.contains("pipelines: those of the title's creations") {
            line.split_whitespace()
                .find_map(|word| word.strip_prefix("queued="))
                .and_then(number)
        } else {
            None
        };
        if let Some(queued) = queued {
            self.queued = queued;
            self.peak = self.peak.max(queued);
            if queued > 0 {
                self.done = false;
            }
        }
    }

    /// How much of the queue is made, 0 to 100; none before a queue of some size was seen.
    pub(crate) fn percent(&self) -> Option<u8> {
        if self.done {
            return Some(100);
        }
        (self.peak >= 100)
            .then(|| ((self.peak - self.queued.min(self.peak)) * 100 / self.peak) as u8)
    }
}

/// Whether a run's lines show the world with no pipeline still being made: a renderer
/// line of a thousand draws or more and `(0 being made)`.
pub(crate) fn reached_world(lines: &[String]) -> bool {
    lines.iter().any(|line| {
        line.contains("larp_gpu::host")
            && line.contains("(0 being made)")
            && line
                .split_once(" draws/frame")
                .and_then(|(before, _)| {
                    before
                        .rsplit(|c: char| !c.is_ascii_digit())
                        .next()?
                        .parse::<u64>()
                        .ok()
                })
                .is_some_and(|draws| draws >= 1000)
    })
}

/// After a start of the build: when it reached the world, its build is kept as warm, and the
/// next starts keep the game's own watchdog.
pub(crate) fn note_warm(lines: &[String]) {
    if !reached_world(lines) {
        return;
    }
    if let Ok(m) = manifest() {
        if !m.build.is_empty() {
            let _ = std::fs::create_dir_all(project_state(REPO));
            let _ = std::fs::write(warm_file(), format!("{}\n", m.build));
        }
    }
}

/// The game's own crash log (`<game>-<date>-<pid>.crash.log`, written to its temp folder in
/// the data folder by its crash handler) of a crash in the last ten minutes, as lines for the
/// crash report: the game state, its memory pools and streaming at the crash, which the
/// runner's log does not have. Identifiers of the console and the session are left out.
pub(crate) fn game_crash_log() -> Vec<String> {
    let mut newest: Option<(std::time::SystemTime, PathBuf)> = None;
    // Online's and RP's data folders too: a crash there is written in theirs.
    let mut look: Vec<(PathBuf, u32)> = [
        None,
        Some(super::accounts::ONLINE_SAVES),
        Some(super::accounts::RP_SAVES),
    ]
    .into_iter()
    .map(|profile| (mode_data(profile), 0u32))
    .collect();
    while let Some((dir, depth)) = look.pop() {
        let Ok(entries) = std::fs::read_dir(&dir) else {
            continue;
        };
        for entry in entries.flatten() {
            let path = entry.path();
            let Ok(meta) = entry.metadata() else { continue };
            if meta.is_dir() {
                if depth < 4 && !path.ends_with("saves") && !path.ends_with("storage") {
                    look.push((path, depth + 1));
                }
                continue;
            }
            let name = path
                .file_name()
                .map(|n| n.to_string_lossy().to_string())
                .unwrap_or_default();
            if !name.ends_with(".crash.log") {
                continue;
            }
            let Ok(when) = meta.modified() else { continue };
            if when
                .elapsed()
                .map_or(true, |age| age > std::time::Duration::from_secs(600))
            {
                continue;
            }
            if newest.as_ref().is_none_or(|(t, _)| when > *t) {
                newest = Some((when, path));
            }
        }
    }
    let Some((_, path)) = newest else {
        return Vec::new();
    };
    let Ok(text) = std::fs::read(&path) else {
        return Vec::new();
    };
    let text = String::from_utf8_lossy(&text);
    let mut lines = vec!["== The game's own crash log".to_owned()];
    let mut size = 0;
    for line in text.lines() {
        let l = line.trim_end();
        if l.is_empty()
            || ["SharedId", "PlSesId", "Telemetry", "xbox.id", "ConsoleId"]
                .iter()
                .any(|k| l.contains(k))
        {
            continue;
        }
        size += l.len() + 1;
        if size > 6 * 1024 {
            lines.push("(cut at 6 KB)".into());
            break;
        }
        lines.push(l.to_owned());
    }
    lines
}

/// The mark of the A/B of 15 Dec 2026 an older launcher kept in the build's state folder: taken
/// away, as nothing reads it any more.
fn forget_heap_fallback_in(state: &Path) {
    let _ = std::fs::remove_file(state.join("heap-fallback.txt"));
}

/// The file that says the next start records device-removed data ([`set_dred_next`]).
fn dred_next_file() -> PathBuf {
    project_state(REPO).join("dred-next.txt")
}

/// Whether the last start lost the GPU, so this one records device-removed data.
fn dred_next() -> bool {
    dred_next_file().is_file()
}

/// What a start's end means for the next one's device-removed data: on after a GPU loss
/// (`lost`), off again after a start that reached the world (`reached_world`) without one, and
/// as it was after a start that did not get there (stopped, closed or crashed early). A player
/// of 15 Dec 2026 (d335d3, RTX 5060 Ti) lost the GPU, and the next loss came with it off: a
/// start between them that never reached the world had taken it off, though the launcher's
/// other notes of that first start (warm-build.txt beside it) were read.
pub(crate) fn dred_next_after(lost: bool, reached_world: bool) -> Option<bool> {
    if lost {
        Some(true)
    } else if reached_world {
        Some(false)
    } else {
        None
    }
}

/// After a start of the build: `lost` when it ended in a GPU loss (the next start then records
/// device-removed data), else the next start goes without it again.
pub(crate) fn set_dred_next(lost: bool) {
    let file = dred_next_file();
    if lost {
        let _ = std::fs::create_dir_all(project_state(REPO));
        let _ = std::fs::write(&file, "the last start lost the GPU (0x887a0005)\n");
    } else {
        let _ = std::fs::remove_file(&file);
    }
}

/// A line of the player's own («Ваши параметры») as the switch it sets, or none. Besides
/// `VICTORY_NAME=value`, the names the build's own log and error messages advise are taken:
/// `LARP_NAME=value` (builds on larp, 0.30 and newer) and `DARNER_NAME=value` (0.20 to 0.22),
/// either of them also after `--set ` and between backticks, as copied from the log. They are
/// passed as the `VICTORY_` switch of the same name, which those builds read as their own, so
/// the line still goes over the build's table of the same switch. Until 0.5.2 such lines were
/// passed over without a word, and a player who wrote what the log said changed nothing.
fn player_switch(line: &str) -> Option<(String, String)> {
    let line = line.trim().trim_matches('`').trim();
    let line = line.strip_prefix("--set ").map_or(line, str::trim_start);
    let (name, value) = line.split_once('=')?;
    let name = name.trim();
    let name = ["LARP_", "DARNER_"]
        .iter()
        .find_map(|prefix| name.strip_prefix(prefix))
        .map_or_else(|| name.to_owned(), |rest| format!("VICTORY_{rest}"));
    script_preset::is_switch_name(&name).then(|| (name, value.trim().to_owned()))
}

/// The build's variables (`LARP_X`) the player's own lines («Ваши параметры») set.
pub(crate) fn player_vars(extra: &str) -> Vec<String> {
    extra
        .lines()
        .filter_map(player_switch)
        .filter_map(|(name, _)| {
            name.strip_prefix("VICTORY_")
                .map(|rest| format!("LARP_{rest}"))
        })
        .collect()
}

/// The player's launch arguments with any `NAME=value` among them taken out: a variable written
/// where arguments go. A player of 14 Dec 2026 wrote `LARP_D3D12_DRED=1` there, and the build
/// refused to start at all ("unexpected argument"). A word is one when its name is upper case
/// (letters, digits, `_`, a letter first); `LARP_` and `DARNER_` become the `VICTORY_` name the
/// build reads as its own, as a line of «Ваши параметры» does. Returns the arguments left and the
/// variables, as (name, value).
pub(crate) fn switches_in_args(args: &[String]) -> (Vec<String>, Vec<(String, String)>) {
    let mut left = Vec::new();
    let mut moved = Vec::new();
    for arg in args {
        let word = arg.trim().trim_matches('`');
        let named = word.split_once('=').filter(|(name, _)| {
            let mut chars = name.chars();
            chars.next().is_some_and(|c| c.is_ascii_uppercase())
                && chars.all(|c| c.is_ascii_uppercase() || c.is_ascii_digit() || c == '_')
        });
        match named {
            Some((name, value)) => moved.push(
                player_switch(word).unwrap_or_else(|| (name.to_owned(), value.trim().to_owned())),
            ),
            None => left.push(arg.clone()),
        }
    }
    (left, moved)
}

/// The runner's arguments for a start of the title in `game_dir`.
pub(crate) fn play_args(game_dir: &Path) -> Result<Vec<std::ffi::OsString>, String> {
    let game = game_dir.join(EXE_NAME);
    let chosen = std::fs::read_to_string(larp_menu_style_file())
        .ok()
        .and_then(|text| menu_console(&text));
    Ok(with_console(manifest()?.args, chosen)
        .iter()
        .map(|arg| {
            if arg == "{game}" {
                game.clone().into_os_string()
            } else {
                arg.into()
            }
        })
        .collect())
}

/// Before a start: the table's console (`--console series-s`) becomes the F10 menu's choice
/// when the player has made none, so the start can leave the console to the menu
/// (`with_console`) and the menu's Console row stays one the player can change. Says what it
/// did; nothing when the menu already has a choice or the table names no console.
pub(crate) fn keep_console_choice() -> Option<String> {
    let file = larp_menu_style_file();
    // An unreadable file is left alone: writing it would lose the player's other choices.
    let text = match std::fs::read_to_string(&file) {
        Ok(text) => text,
        Err(e) if e.kind() == std::io::ErrorKind::NotFound => String::new(),
        Err(_) => return None,
    };
    if menu_console(&text).is_some() {
        return None;
    }
    let console = table_console(&manifest().ok()?.args)?;
    let mut new = text.trim_start_matches('\u{feff}').to_owned();
    if !new.is_empty() && !new.ends_with('\n') {
        new.push('\n');
    }
    new.push_str(&format!("console = {console}\n"));
    let written = super::linko_menu::write_ini(&file, &new);
    Some(match written {
        Ok(()) => format!("The F10 menu's console is the build's default ({console}): it can be changed in F10 now."),
        Err(e) => format!("The F10 menu's console was not written ({e}): the build's --console {console} stays."),
    })
}

/// The console the table's arguments name (`--console series-s` or `--console=series-s`).
fn table_console(args: &[String]) -> Option<String> {
    args.iter().enumerate().find_map(|(i, arg)| {
        if arg == "--console" {
            args.get(i + 1).cloned()
        } else {
            arg.strip_prefix("--console=").map(str::to_owned)
        }
    })
}

/// The console the player chose in the F10 menu (`console = series-x` in `menu_style.ini`).
fn menu_console(text: &str) -> Option<&'static str> {
    text.trim_start_matches('\u{feff}')
        .lines()
        .find_map(|line| {
            let (key, value) = line.split_once('=')?;
            if key.trim() != "console" {
                return None;
            }
            match value.trim() {
                "series-x" => Some("series-x"),
                "series-s" => Some("series-s"),
                _ => None,
            }
        })
}

/// The build's arguments with the console left to the F10 menu once the player has one there:
/// a console on the command line wins over the menu's and greys its Console row out, so a
/// player could neither start Series X (a player's question of 12 Dec 2026) nor choose it in
/// F10 (13 Dec 2026). Without a choice in the menu the table's console stays.
fn with_console(args: Vec<String>, chosen: Option<&str>) -> Vec<String> {
    if chosen.is_none() {
        return args;
    }
    let mut out = Vec::with_capacity(args.len());
    let mut it = args.into_iter();
    while let Some(arg) = it.next() {
        if arg == "--console" {
            it.next();
        } else if !arg.starts_with("--console=") {
            out.push(arg);
        }
    }
    out
}

/// What a start would be, without starting anything: the runner, its arguments, its folder and
/// every variable it would be given, one per line. The same calls as Play makes (`play_args`,
/// `environment`), so it is what Play does; the build's own `play.ps1 -Dry` prints the like.
pub(crate) fn preview(
    game_dir: &Path,
    args: &[String],
    mode: &Mode,
    extra: &str,
    card: Card,
) -> Result<Vec<String>, String> {
    let runner = runner_exe();
    let mut command = Command::new(&runner);
    command.args(play_args(game_dir)?);
    // As a start does: a `NAME=value` among the arguments is a variable of the start.
    let (args, moved) = switches_in_args(args);
    command.args(&args);
    let mut notes = environment(&mut command, true, mode, extra, card)?;
    for (name, value) in &moved {
        command.env(name, value);
    }
    if !moved.is_empty() {
        notes.push(format!(
            "Launch arguments that are variables, put in the start's variables instead: {}.",
            moved
                .iter()
                .map(|(name, value)| format!("{name}={value}"))
                .collect::<Vec<_>>()
                .join(", ")
        ));
    }
    // The game saves' profile, as Play sets it (launcher.rs; nothing is asked of a server here).
    let (profile, note) = super::accounts::saves_profile();
    command.env("VICTORY_SAVES_PROFILE", profile.unwrap_or(""));
    match super::accounts::rp_files(profile, &package_dir()) {
        Some(file) => {
            command.env("LARP_RP_FILES", file);
        }
        None => {
            command.env_remove("LARP_RP_FILES");
        }
    }
    if let Some(profile) = profile {
        command.env("VICTORY_DATA_DIR", mode_data(Some(profile)));
    }
    notes.extend(note);
    let text = |value: &std::ffi::OsStr| value.to_string_lossy().into_owned();
    let mut lines = vec![
        format!(
            "runner: {} [{}]",
            runner.display(),
            if runner.is_file() { "there" } else { "MISSING" }
        ),
        format!(
            "arguments: {}",
            command.get_args().map(text).collect::<Vec<_>>().join(" ")
        ),
        format!(
            "folder: {}",
            command
                .get_current_dir()
                .map(|dir| dir.display().to_string())
                .unwrap_or_default()
        ),
    ];
    lines.extend(notes);
    let mut set: Vec<String> = command
        .get_envs()
        .filter_map(|(name, value)| Some(format!("{}={}", text(name), text(value?))))
        .collect();
    set.sort();
    lines.extend(set);
    Ok(lines)
}

/// A release of the build on GitHub that has the ZIP.
pub(crate) struct Release {
    pub tag: String,
    size: u64,
    sha256: String,
}

#[derive(Deserialize)]
struct ApiRelease {
    tag_name: String,
    #[serde(default)]
    draft: bool,
    /// When it was made (ISO 8601): between two of the same version, the later is newer.
    #[serde(default)]
    created_at: String,
    #[serde(default)]
    assets: Vec<ApiAsset>,
}

#[derive(Deserialize)]
struct ApiAsset {
    name: String,
    size: u64,
    digest: Option<String>,
}

fn agent() -> ureq::Agent {
    ureq::AgentBuilder::new()
        .timeout_connect(std::time::Duration::from_secs(20))
        .timeout_read(std::time::Duration::from_secs(60))
        .user_agent(brand::USER_AGENT)
        .build()
}

/// A tag that is safe in a link and in a folder name.
fn valid_tag(tag: &str) -> bool {
    !tag.is_empty()
        && tag.len() <= 64
        && !tag.starts_with('.')
        && tag
            .bytes()
            .all(|byte| byte.is_ascii_alphanumeric() || b"._-".contains(&byte))
}

/// How old the kept list of releases may be for a look at whether a newer build is out, and for
/// an install (see `github.rs`: the list is asked for sparingly).
const LOOK_AGE: std::time::Duration = std::time::Duration::from_secs(300);
const INSTALL_AGE: std::time::Duration = std::time::Duration::from_secs(60);

/// The newest release that carries the ZIP, pre-releases included (the test builds are marked so).
pub(crate) fn latest() -> Result<Release, String> {
    latest_within(LOOK_AGE)
}

fn latest_within(max_age: std::time::Duration) -> Result<Release, String> {
    let from_github = crate::github::releases(max_age).and_then(|list| {
        serde_json::from_str::<Vec<ApiRelease>>(&list)
            .map_err(|error| msg!("GitHub sent something unreadable: {error}."))
    });
    match from_github {
        Ok(releases) => {
            remember(&releases);
            pick(releases, wanted_tag().as_deref())
        }
        // GitHub could not be read: the newest build as the MurCHAT mirror's signed list says,
        // unless the player chose another release (the mirror keeps the newest only).
        Err(error) => match (crate::mirror::item("build"), wanted_tag()) {
            (Ok(item), wanted)
                if item.size <= MAX_ZIP_BYTES
                    && wanted
                        .as_deref()
                        .is_none_or(|tag| tag.eq_ignore_ascii_case(&item.tag)) =>
            {
                Ok(Release {
                    tag: item.tag,
                    size: item.size,
                    sha256: item.sha256,
                })
            }
            _ => Err(error),
        },
    }
}

/// The tags of the releases that carry the ZIP (pre-releases too: every build is one), newest
/// version first (not GitHub's order, which is by date: L/A Port's copies of the old releases were
/// published after the newer ones): what the player can choose among, the first the newest. Kept
/// for the window, which does not wait for GitHub.
static VERSIONS: Mutex<Vec<String>> = Mutex::new(Vec::new());

fn remember(releases: &[ApiRelease]) {
    *VERSIONS.lock().unwrap() = version_list(releases);
}

/// [`remember`]'s list.
fn version_list(releases: &[ApiRelease]) -> Vec<String> {
    let mut found: Vec<(&str, &str)> = releases
        .iter()
        .filter(|release| !release.draft && valid_tag(&release.tag_name))
        .filter(|release| release.assets.iter().any(|asset| asset.name == ASSET))
        .map(|release| (release.tag_name.as_str(), release.created_at.as_str()))
        .collect();
    crate::release_order::sort_newest_first(&mut found, |r| r.0, |r| r.1);
    found.into_iter().map(|(tag, _)| tag.to_owned()).collect()
}

/// The releases the player can choose among: from the list read in this run, else from the one
/// kept from an earlier look (empty when GitHub was never reached).
pub(crate) fn versions() -> Vec<String> {
    let known = VERSIONS.lock().unwrap().clone();
    if !known.is_empty() {
        return known;
    }
    if let Some(releases) = crate::github::kept_releases()
        .and_then(|list| serde_json::from_str::<Vec<ApiRelease>>(&list).ok())
    {
        remember(&releases);
    }
    VERSIONS.lock().unwrap().clone()
}

fn wanted_file() -> PathBuf {
    workspace().join("wanted-release.txt")
}

/// The release the player chose instead of the newest one ("v0.12"); none: the newest.
pub(crate) fn wanted_tag() -> Option<String> {
    std::fs::read_to_string(wanted_file())
        .ok()
        .map(|tag| tag.trim().to_string())
        .filter(|tag| valid_tag(tag))
        // The single-player launcher never follows the newest build: its stable channel's, unless
        // the player picked a version themself, or keeps the online part, which did (solo.rs).
        .or_else(|| (brand::SP && !super::solo::kept()).then(sp_stable_tag))
}

/// Keeps the player's choice of a release; `None`: the newest again.
pub(crate) fn set_wanted(tag: Option<&str>) -> Result<(), String> {
    let file = wanted_file();
    match tag {
        None => {
            let _ = std::fs::remove_file(&file);
            Ok(())
        }
        Some(tag) if valid_tag(tag) => {
            if let Some(folder) = file.parent() {
                std::fs::create_dir_all(folder)
                    .map_err(|error| format!("cannot make {}: {error}", folder.display()))?;
            }
            std::fs::write(&file, tag)
                .map_err(|error| format!("cannot write {}: {error}", file.display()))
        }
        Some(_) => Err(msg_str!("That is not a release of LinkoArts build.").into()),
    }
}

/// The newest release with the ZIP, by version (`release_order`: GitHub's own order is not the
/// versions'), is the build to install, or the one the player asked for by its tag (`wanted`),
/// and no other in its place.
fn pick(releases: Vec<ApiRelease>, wanted: Option<&str>) -> Result<Release, String> {
    let eligible: Vec<ApiRelease> = releases
        .into_iter()
        .filter(|r| !r.draft && valid_tag(&r.tag_name))
        .filter(|r| wanted.is_none_or(|tag| r.tag_name.eq_ignore_ascii_case(tag)))
        .filter(|r| r.assets.iter().any(|asset| asset.name == ASSET))
        .collect();
    if let Some(release) =
        crate::release_order::newest(eligible, |r| r.tag_name.as_str(), |r| r.created_at.as_str())
    {
        let Some(asset) = release.assets.iter().find(|asset| asset.name == ASSET) else {
            return Err(msg_str!("No release of LinkoArts build has a download yet.").into());
        };
        let sha256 = asset
            .digest
            .as_deref()
            .and_then(|digest| digest.strip_prefix("sha256:"))
            .filter(|hex| hex.len() == 64 && hex.bytes().all(|byte| byte.is_ascii_hexdigit()))
            .ok_or(msg_str!(
                "GitHub did not provide a SHA-256 checksum for the download."
            ))?
            .to_ascii_lowercase();
        if asset.size == 0 || asset.size > MAX_ZIP_BYTES {
            return Err(msg_str!("The download size is outside the supported limit.").into());
        }
        return Ok(Release {
            tag: release.tag_name,
            size: asset.size,
            sha256,
        });
    }
    if let Some(tag) = wanted {
        return Err(msg!("Release {tag} of LinkoArts build has no download."));
    }
    Err(msg_str!("No release of LinkoArts build has a download yet.").into())
}

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|byte| format!("{byte:02x}")).collect()
}

/// How many times a download from GitHub that broke off goes on from where it stopped (a
/// `Range` request) before it is given up.
pub(crate) const RESUMES: u32 = 5;

/// Downloads the release's ZIP to `to`, checking its size and SHA-256 as it comes. A download
/// that breaks off goes on from where it stopped, up to [`RESUMES`] times (a new player's
/// download of 22 Dec 2026 began again from nothing at each break).
fn download(job: &Arc<Mutex<Job>>, ctx: &Ctx, release: &Release, to: &Path) -> Result<(), String> {
    let url = format!(
        "https://github.com/{GITHUB}/releases/download/{}/{ASSET}",
        release.tag
    );
    super::cleanup::enough_room(to, release.size)?;
    let mut file =
        std::fs::File::create(to).map_err(|error| super::cleanup::cannot_write(to, &error))?;
    let mut hash = ring::digest::Context::new(&ring::digest::SHA256);
    let mut buffer = vec![0u8; 256 * 1024];
    let (mut got, mut said) = (0u64, 0u64);
    let started = std::time::Instant::now();
    let mut slow_checked = false;
    let mut breaks = 0u32;
    let mut reader: Box<dyn Read> = Box::new(std::io::empty());
    let mut open = true;
    loop {
        if job.lock().unwrap().stopped {
            return Err("stopped".into());
        }
        if open {
            open = false;
            let mut request = agent().get(&url);
            if got > 0 {
                request = request.set("Range", &format!("bytes={got}-"));
            }
            let response = request
                .call()
                .map_err(|error| msg!("GitHub could not be reached: {error}."))?;
            // A server that sends the whole file again: it is taken from its start.
            if got > 0 && response.status() != 206 {
                got = 0;
                hash = ring::digest::Context::new(&ring::digest::SHA256);
                file = std::fs::File::create(to)
                    .map_err(|error| super::cleanup::cannot_write(to, &error))?;
            }
            reader = Box::new(response.into_reader().take(release.size + 1 - got));
        }
        let count = match reader.read(&mut buffer) {
            Ok(count) => count,
            Err(error) if breaks < RESUMES => {
                breaks += 1;
                job.lock().unwrap().log.push(format!(
                    "the download broke off at {:.1} MB ({error}); going on from there",
                    got as f64 / 1048576.0
                ));
                ctx.request_repaint();
                std::thread::sleep(std::time::Duration::from_secs(2));
                open = true;
                continue;
            }
            Err(error) => return Err(msg!("The download broke off: {error}.")),
        };
        if count == 0 {
            break;
        }
        // A download from GitHub that would take far too long (some providers slow GitHub's
        // files to a crawl without breaking them off) goes to the MurCHAT mirror instead, when
        // it keeps this very file: asked once, after the first stretch.
        if !slow_checked && too_slow(got, release.size, started.elapsed()) {
            slow_checked = true;
            let mirrored = crate::mirror::item("build")
                .is_ok_and(|item| item.tag == release.tag && item.sha256 == release.sha256);
            if mirrored {
                return Err(msg!(
                    "GitHub is too slow here ({speed} KB/s)",
                    speed = format!(
                        "{:.0}",
                        got as f64 / 1024.0 / started.elapsed().as_secs_f64().max(1.0)
                    )
                ));
            }
        }
        hash.update(&buffer[..count]);
        file.write_all(&buffer[..count])
            .map_err(|error| super::cleanup::cannot_write(to, &error))?;
        got += count as u64;
        let quarter = got * 4 / release.size.max(1);
        if quarter > said {
            said = quarter;
            job.lock().unwrap().log.push(format!(
                "downloaded {:.1} of {:.1} MB",
                got as f64 / 1048576.0,
                release.size as f64 / 1048576.0
            ));
            ctx.request_repaint();
        }
    }
    file.sync_all()
        .map_err(|error| super::cleanup::cannot_write(to, &error))?;
    if got != release.size || hex(hash.finish().as_ref()) != release.sha256 {
        return Err(
            msg_str!("The download did not match GitHub’s size and SHA-256 checksum.").into(),
        );
    }
    Ok(())
}

/// How long a download from GitHub runs before its speed is judged ([`too_slow`]).
const SLOW_AFTER: std::time::Duration = std::time::Duration::from_secs(40);
/// A download from GitHub that, at the speed of its first [`SLOW_AFTER`], would take longer than
/// this in all is too slow: the mirror is asked for the same file.
const SLOW_TOTAL: std::time::Duration = std::time::Duration::from_secs(8 * 60);

/// Whether a download of `size` bytes that has `got` after `elapsed` is too slow to go on with:
/// judged only from [`SLOW_AFTER`] on, by the time all of it would take at its speed so far.
fn too_slow(got: u64, size: u64, elapsed: std::time::Duration) -> bool {
    if elapsed < SLOW_AFTER || got >= size {
        return false;
    }
    let speed = got as f64 / elapsed.as_secs_f64();
    speed <= 0.0 || size as f64 / speed > SLOW_TOTAL.as_secs_f64()
}

/// The build's ZIP from the MurCHAT mirror, after its download from GitHub failed (`error`):
/// only the same file (the mirror's signed list names this tag with this SHA-256).
fn from_mirror(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    release: &Release,
    to: &Path,
    error: String,
) -> Result<(), String> {
    if error == "stopped" {
        return Err(error);
    }
    job.lock().unwrap().log.push(format!(
        "GitHub failed ({error}); downloading the same file from the MurCHAT mirror"
    ));
    ctx.request_repaint();
    mirror_fetch(job, ctx, release, to, crate::mirror::Patience::Wait)
        .map_err(|mirror| msg!("{error}; the MurCHAT mirror: {mirror}"))
}

/// The build's ZIP from the MurCHAT mirror, when its signed list names this very file (this tag
/// with this SHA-256); a list without it, a busy or slow mirror (`Quick`) is an error at once.
fn mirror_fetch(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    release: &Release,
    to: &Path,
    patience: crate::mirror::Patience,
) -> Result<(), String> {
    let item = match crate::mirror::item("build") {
        Ok(item) if item.tag == release.tag && item.sha256 == release.sha256 => item,
        Ok(item) => {
            return Err(msg!(
                "the MurCHAT mirror's list has another file of the build ({tag}, SHA-256 {sha})",
                tag = item.tag,
                sha = item.sha256
            ))
        }
        Err(error) => return Err(error),
    };
    let stop_job = job.clone();
    let mut said = 0u64;
    crate::mirror::fetch_to(
        &item,
        to,
        patience,
        &move || stop_job.lock().unwrap().stopped,
        &mut |got, size| {
            let quarter = got * 4 / size.max(1);
            if quarter > said {
                said = quarter;
                job.lock().unwrap().log.push(format!(
                    "downloaded {:.1} of {:.1} MB (MurCHAT mirror)",
                    got as f64 / 1048576.0,
                    size as f64 / 1048576.0
                ));
                ctx.request_repaint();
            }
        },
    )
}

/// Unpacks the build's ZIP into the new folder `to`. The ZIP has one folder at its top, which is
/// left out, and Windows' own archiver writes its paths with `\`. Entries are plain files and
/// folders under `to`; anything else refuses the whole ZIP. The package's double-click files with
/// Russian names are for a start without the launcher and are not unpacked: their names are not
/// stored as Unicode. Returns how many entries were left out for that.
fn unpack(zip_path: &Path, to: &Path) -> Result<usize, String> {
    let file = std::fs::File::open(zip_path).map_err(|error| error.to_string())?;
    let mut zip = zip::ZipArchive::new(file).map_err(|error| error.to_string())?;
    if zip.len() > 20_000 {
        return Err(msg_str!("The build ZIP contains too many entries.").into());
    }
    let mut names = Vec::with_capacity(zip.len());
    for index in 0..zip.len() {
        let entry = zip.by_index(index).map_err(|error| error.to_string())?;
        if entry.is_symlink() {
            return Err(msg_str!("The build ZIP contains an unsafe file path.").into());
        }
        let name = entry
            .name()
            .map_err(|error| error.to_string())?
            .replace('\\', "/");
        names.push((name, entry.is_dir() || entry.name_raw().ends_with(b"\\")));
    }
    // One folder at the top of every entry is the ZIP's own wrapper.
    let top = names
        .first()
        .and_then(|(name, _)| name.split('/').next())
        .unwrap_or_default()
        .to_string();
    let wrapped = crate::build_zip::valid_component(&top)
        && names.iter().all(|(name, _)| {
            name.trim_end_matches('/') == top || name.starts_with(&format!("{top}/"))
        });
    std::fs::create_dir(to).map_err(|error| format!("cannot make {}: {error}", to.display()))?;
    let mut remaining = MAX_UNPACKED_BYTES;
    let mut skipped = 0;
    for (index, (name, is_dir)) in names.iter().enumerate() {
        let name = name.trim_end_matches('/');
        let name = if wrapped {
            name.strip_prefix(top.as_str())
                .unwrap_or(name)
                .trim_start_matches('/')
        } else {
            name
        };
        if name.is_empty() {
            continue;
        }
        if !name.is_ascii() {
            skipped += 1;
            continue;
        }
        if !inside(name) {
            return Err(msg_str!("The build ZIP contains an unsafe file path.").into());
        }
        let output = name
            .split('/')
            .fold(to.to_path_buf(), |path, part| path.join(part));
        if *is_dir {
            std::fs::create_dir_all(&output).map_err(|error| error.to_string())?;
            continue;
        }
        let mut entry = zip.by_index(index).map_err(|error| error.to_string())?;
        if entry.size() > remaining {
            return Err(
                msg_str!("The build ZIP unpacks to more than this launcher accepts.").into(),
            );
        }
        if let Some(parent) = output.parent() {
            std::fs::create_dir_all(parent).map_err(|error| error.to_string())?;
        }
        let mut file = std::fs::OpenOptions::new()
            .write(true)
            .create_new(true)
            .open(&output)
            .map_err(|error| format!("cannot write {}: {error}", output.display()))?;
        let written = std::io::copy(&mut Read::take(&mut entry, remaining + 1), &mut file)
            .map_err(|error| error.to_string())?;
        remaining = remaining.checked_sub(written).ok_or(msg_str!(
            "The build ZIP unpacks to more than this launcher accepts."
        ))?;
    }
    Ok(skipped)
}

/// The build an update replaced: its folder and its tag, for one restore.
fn previous_package() -> PathBuf {
    previous_dir(REPO).join("package")
}

fn previous_tag_file() -> PathBuf {
    previous_dir(REPO).join("built-from.txt")
}

/// The tag of the build an update replaced, when it can be restored (empty if it was not recorded).
pub(crate) fn previous_tag() -> Option<String> {
    let package = previous_package();
    let runner = Manifest::of_package(&package).ok()?.runner(&package);
    runner.is_file().then(|| {
        std::fs::read_to_string(previous_tag_file())
            .map(|tag| tag.trim().to_string())
            .unwrap_or_default()
    })
}

/// Downloads the newest release, or the one the player chose ([`wanted_tag`]), and puts it in
/// place. An update keeps the build it replaces for one restore.
pub(crate) fn install(job: &Arc<Mutex<Job>>, ctx: &Ctx, updating: bool) -> Result<(), String> {
    // A background pass at work may be putting the RP pack in the build (ready.rs).
    super::ready::wait_idle(&|line| job.lock().unwrap().log.push(line));
    // A test launcher installs the build of `test-build.zip` in its folder when there is one (a
    // build not released yet), the same way as a downloaded release.
    if cfg!(feature = "testbuild") {
        let local = workspace().join("test-build.zip");
        if local.is_file() {
            let tag = std::fs::read_to_string(workspace().join("test-build-tag.txt"))
                .map(|t| t.trim().to_owned())
                .unwrap_or_else(|_| "v0.39-test".to_owned());
            job.lock().unwrap().log.push(format!(
                "test launcher: installing {} as {tag}",
                local.display()
            ));
            return place(job, ctx, &local, &tag, updating);
        }
    }
    stage(job, ctx, msg_str!("Downloading LinkoArts build"));
    let release = latest_within(INSTALL_AGE)?;
    job.lock().unwrap().log.push(format!(
        "release {} of {REPO}: {ASSET}, {} bytes, SHA-256 {}",
        release.tag, release.size, release.sha256
    ));
    ctx.request_repaint();
    let downloads = workspace().join("downloads");
    std::fs::create_dir_all(&downloads)
        .map_err(|error| format!("cannot make {}: {error}", downloads.display()))?;
    let zip_path = downloads.join(format!("{}-{ASSET}", release.tag));
    // The online launcher asks the mirror first and GitHub when the mirror cannot give this very
    // file at once (busy, slow, another file in its list, unreachable); the single-player one
    // GitHub first and the mirror when GitHub fails.
    let fetched = if crate::mirror::first() {
        job.lock()
            .unwrap()
            .log
            .push("downloading from the MurCHAT mirror first".to_owned());
        mirror_fetch(
            job,
            ctx,
            &release,
            &zip_path,
            crate::mirror::Patience::Quick,
        )
        .or_else(|mirror| {
            if mirror == "stopped" {
                return Err(mirror);
            }
            job.lock().unwrap().log.push(format!(
                "the MurCHAT mirror: {mirror}; downloading from GitHub"
            ));
            ctx.request_repaint();
            download(job, ctx, &release, &zip_path)
                .map_err(|error| msg!("{error}; the MurCHAT mirror: {mirror}"))
        })
    } else {
        download(job, ctx, &release, &zip_path)
            .or_else(|error| from_mirror(job, ctx, &release, &zip_path, error))
    };
    let result = fetched.and_then(|()| place(job, ctx, &zip_path, &release.tag, updating));
    let _ = std::fs::remove_file(&zip_path);
    result
}

/// Unpacks the checked ZIP beside the build's folder and swaps it in: the installed build is
/// kept for one restore when this is an update, and stays installed when anything fails.
fn place(
    job: &Arc<Mutex<Job>>,
    ctx: &Ctx,
    zip_path: &Path,
    tag: &str,
    updating: bool,
) -> Result<(), String> {
    let log = |line: String| {
        job.lock().unwrap().log.push(line);
        ctx.request_repaint();
    };
    stage(job, ctx, msg_str!("Extracting build ZIP"));
    let package = package_dir();
    if let Some(parent) = package.parent() {
        std::fs::create_dir_all(parent)
            .map_err(|error| format!("cannot make {}: {error}", parent.display()))?;
    }
    let fresh = package.with_extension("new");
    if fresh.exists() {
        remove_tree_forcibly(&fresh, &log)?;
    }
    let placed = unpack(zip_path, &fresh).and_then(|skipped| {
        if skipped > 0 {
            log(format!(
                "{skipped} files with names outside ASCII were not unpacked (the package's own double-click files; the launcher does not use them)"
            ));
        }
        let manifest = Manifest::of_package(&fresh)?;
        if !crate::platform::is_program(&manifest.runner(&fresh)) {
            return Err(format!("the ZIP has no runner at {}", manifest.runner));
        }
        // What the new build itself has where plugins go, kept for the next update: its own
        // files are not a player's.
        let new_own = plugin_places_files(&fresh);
        // The player's own plugins (MGV's voice-over, a ReShade, any .asi or .dll the player put
        // in) go into the new build too: an update replaces the build's folder (the owner's word
        // of 21 Dec 2026). The old build's own files and the launcher's mods' stay out.
        if package.exists() {
            let build_own = std::fs::read_to_string(package_files_file())
                .map(|text| text.lines().map(|l| l.trim().to_ascii_lowercase()).collect())
                .unwrap_or_default();
            let kept = players_own_files(
                &package,
                &fresh,
                &build_own,
                &super::mods::deployed_files(),
            );
            let mut copied = Vec::new();
            for rel in &kept {
                let to = fresh.join(rel);
                if to.parent().is_some_and(|p| std::fs::create_dir_all(p).is_ok())
                    && std::fs::copy(package.join(rel), &to).is_ok()
                {
                    copied.push(rel.as_str());
                }
            }
            if !copied.is_empty() {
                log(format!(
                    "Your own files kept in the new build: {}",
                    copied.join(", ")
                ));
            }
        }
        // Out with the old build: kept for one restore when this is an update.
        let previous = previous_dir(REPO);
        if package.exists() {
            stop_programs_under(&package);
            if previous.exists() {
                remove_tree_forcibly(&previous, &log)?;
            }
            if updating {
                std::fs::create_dir_all(&previous).map_err(|error| error.to_string())?;
                rename_patiently(&package, &previous_package(), &log, &|| {
                    stop_programs_under(&package)
                })
                .map_err(|error| still_open(&package, &error))?;
                let _ = std::fs::write(previous_tag_file(), installed_tag().unwrap_or_default());
            } else {
                remove_tree_forcibly(&package, &log)?;
            }
        }
        if let Err(error) = rename_patiently(&fresh, &package, &log, &|| {}) {
            // Put the old build back, so a failed update leaves it installed.
            if updating && previous_package().is_dir() {
                let _ = std::fs::rename(previous_package(), &package);
            }
            return Err(format!("could not put the build in place: {error}"));
        }
        Ok((manifest.build, new_own))
    });
    if placed.is_err() && fresh.exists() {
        let _ = remove_tree_forcibly(&fresh, &log);
    }
    let (build, new_own) = placed?;
    let target = target_dir(REPO);
    std::fs::create_dir_all(&target).map_err(|error| error.to_string())?;
    // The new build's own files, taken before a player's were put in beside them.
    let _ = std::fs::write(
        package_files_file(),
        new_own.into_iter().collect::<Vec<_>>().join("\n"),
    );
    std::fs::write(built_file(REPO), tag).map_err(|error| error.to_string())?;
    if let Err(error) = build_activity::BuildActivity::record_build(&target, updating) {
        log(format!("Could not record the install date: {error}"));
    }
    log(format!(
        "LinkoArts build {build} ({tag}) is in {}",
        package.display()
    ));
    Ok(())
}

/// Where plugins are put in a build: its `mods`, beside its program, and the program's `plugins`.
const PLUGIN_PLACES: [&str; 3] = ["mods", "runner", "runner/plugins"];

/// The build's own files where plugins go, as `mods/x.dll` (lower case), from a freshly unpacked
/// build. Kept in `package-files.txt` beside the build, for the next update.
fn plugin_places_files(package: &Path) -> std::collections::BTreeSet<String> {
    let mut out = std::collections::BTreeSet::new();
    for place in PLUGIN_PLACES {
        for entry in std::fs::read_dir(package.join(place))
            .into_iter()
            .flatten()
            .flatten()
        {
            if entry.file_type().is_ok_and(|t| t.is_file()) {
                let name = entry.file_name().to_string_lossy().to_ascii_lowercase();
                out.insert(format!("{place}/{name}"));
            }
        }
    }
    out
}

/// The list of the installed build's own files where plugins go (written when it was placed).
fn package_files_file() -> PathBuf {
    target_dir(REPO).join("package-files.txt")
}

/// The player's own files in the installed build `old` that the new one (`fresh`) lacks: every
/// .asi and .dll in its `mods`, beside its program and in the program's `plugins`, with its
/// settings beside it (the same name with .ini, .cfg, .txt or .json), that is neither the old
/// build's own (`build_own`, as `package-files.txt` lists it) nor put in by the launcher's mods
/// (`launchers`). As `runner/x.asi`, in the old build's own case. Without the list (a build put
/// in by a launcher before 0.8.41) a .dll beside the program may be the old build's own, which the
/// new one dropped: then only .asi go from there.
fn players_own_files(
    old: &Path,
    fresh: &Path,
    build_own: &std::collections::BTreeSet<String>,
    launchers: &std::collections::BTreeSet<String>,
) -> Vec<String> {
    let mut out = Vec::new();
    for place in PLUGIN_PLACES {
        let names: Vec<String> = std::fs::read_dir(old.join(place))
            .into_iter()
            .flatten()
            .flatten()
            .filter(|e| e.file_type().is_ok_and(|t| t.is_file()))
            .map(|e| e.file_name().to_string_lossy().into_owned())
            .collect();
        let theirs = |name: &str| {
            let rel = format!("{place}/{name}");
            let lower = rel.to_ascii_lowercase();
            !fresh.join(&rel).exists() && !build_own.contains(&lower) && !launchers.contains(&lower)
        };
        let ext = |name: &str| {
            name.rsplit_once('.')
                .map(|(_, e)| e.to_ascii_lowercase())
                .unwrap_or_default()
        };
        let stem = |name: &str| {
            name.rsplit_once('.')
                .map_or(name, |(s, _)| s)
                .to_ascii_lowercase()
        };
        let dll_too = !build_own.is_empty() || place != "runner";
        let plugins: Vec<&String> = names
            .iter()
            .filter(|n| {
                let e = ext(n);
                (e == "asi" || (e == "dll" && dll_too)) && theirs(n)
            })
            .collect();
        for plugin in &plugins {
            out.push(format!("{place}/{plugin}"));
            for other in &names {
                if stem(other) == stem(plugin)
                    && matches!(ext(other).as_str(), "ini" | "cfg" | "txt" | "json")
                    && theirs(other)
                {
                    out.push(format!("{place}/{other}"));
                }
            }
        }
    }
    out.sort();
    out.dedup();
    out
}

/// How many times a rename Windows refuses is tried, and the pause before the first try again
/// (each one longer): some twenty seconds in all.
#[cfg(not(test))]
const RENAME_TRIES: u64 = 10;
#[cfg(not(test))]
const RENAME_PAUSE: std::time::Duration = std::time::Duration::from_millis(400);
#[cfg(test)]
const RENAME_TRIES: u64 = 6;
#[cfg(test)]
const RENAME_PAUSE: std::time::Duration = std::time::Duration::from_millis(60);

/// Whether Windows refused because a program has a file in the folder open (access denied, or
/// the file in use), which ends when that program lets go.
fn held(error: &std::io::Error) -> bool {
    matches!(error.raw_os_error(), Some(5 | 32))
        || error.kind() == std::io::ErrorKind::PermissionDenied
}

/// `from` renamed to `to`, tried again while a program still holds a file in it: the game's runner
/// just stopped and not gone yet, an antivirus looking at the files, a folder window. `before_again`
/// runs before each try again (stopping the programs of the folder). A player's update of
/// 15 Dec 2026 failed at the first refusal ("access denied", os error 5) and kept nothing new.
fn rename_patiently(
    from: &Path,
    to: &Path,
    log: &dyn Fn(String),
    before_again: &dyn Fn(),
) -> std::io::Result<()> {
    let mut last = None;
    for attempt in 1..=RENAME_TRIES {
        match std::fs::rename(from, to) {
            Ok(()) => return Ok(()),
            Err(error) if held(&error) && attempt < RENAME_TRIES => {
                log(format!(
                    "{} is still in use ({attempt}/{RENAME_TRIES}): {error}",
                    from.display()
                ));
                std::thread::sleep(RENAME_PAUSE * attempt as u32);
                before_again();
                last = Some(error);
            }
            Err(error) => return Err(error),
        }
    }
    Err(last.unwrap_or_else(|| std::io::Error::other("not renamed")))
}

/// The files under `dir` a program has open (up to `most`, by their paths under it): Windows does
/// not let them be opened alone. None elsewhere.
fn open_files(dir: &Path, most: usize) -> Vec<String> {
    let mut found = Vec::new();
    #[cfg(windows)]
    {
        use std::os::windows::fs::OpenOptionsExt;
        const SHARING_VIOLATION: i32 = 32;
        let mut stack = vec![dir.to_path_buf()];
        let mut seen = 0usize;
        while let Some(folder) = stack.pop() {
            let Ok(entries) = std::fs::read_dir(&folder) else {
                continue;
            };
            for entry in entries.flatten() {
                seen += 1;
                if seen > 50_000 || found.len() >= most {
                    return found;
                }
                let path = entry.path();
                match entry.file_type() {
                    Ok(kind) if kind.is_dir() => stack.push(path),
                    Ok(kind) if kind.is_file() => {
                        let alone = std::fs::OpenOptions::new()
                            .read(true)
                            .share_mode(0)
                            .open(&path);
                        if matches!(&alone, Err(error) if error.raw_os_error() == Some(SHARING_VIOLATION))
                        {
                            let rel = path.strip_prefix(dir).unwrap_or(&path);
                            found.push(rel.display().to_string());
                        }
                    }
                    _ => {}
                }
            }
        }
    }
    #[cfg(not(windows))]
    let _ = (dir, most);
    found
}

/// What the player reads when the installed build could not be moved aside: which files are held,
/// and what to do. The installed build is as it was.
fn still_open(package: &Path, error: &std::io::Error) -> String {
    let files = open_files(package, 3);
    let files = if files.is_empty() {
        String::new()
    } else {
        format!(" ({})", files.join(", "))
    };
    msg!(
        "The installed build could not be moved aside: a program still has its files open{files}. Close the game and any window of the build's folder, then press Update again; the installed build is as it was. ({error})"
    )
}

/// Swaps the installed build with the one the last update replaced.
pub(crate) fn rollback(job: &Arc<Mutex<Job>>) -> Result<(), String> {
    super::ready::wait_idle(&|line| job.lock().unwrap().log.push(line));
    let package = package_dir();
    let kept = previous_package();
    if previous_tag().is_none() {
        return Err("No previous build is kept for this project.".into());
    }
    stop_programs_under(&package);
    let aside = previous_dir(REPO).join("package.swap");
    let had = package.is_dir();
    if had {
        std::fs::rename(&package, &aside)
            .map_err(|error| format!("could not move the installed build aside: {error}"))?;
    }
    if let Err(error) = std::fs::rename(&kept, &package) {
        if had {
            let _ = std::fs::rename(&aside, &package);
        }
        return Err(format!("could not put the previous build back: {error}"));
    }
    if had {
        std::fs::rename(&aside, &kept).map_err(|error| error.to_string())?;
    }
    let installed = installed_tag().unwrap_or_default();
    let previous = std::fs::read_to_string(previous_tag_file()).unwrap_or_default();
    std::fs::write(built_file(REPO), previous.trim()).map_err(|error| error.to_string())?;
    std::fs::write(previous_tag_file(), &installed).map_err(|error| error.to_string())?;
    job.lock().unwrap().log.push(format!(
        "restored {}; {} is kept",
        previous.trim(),
        if installed.is_empty() {
            "the replaced build"
        } else {
            &installed
        }
    ));
    Ok(())
}

#[cfg(test)]
mod tests {
    /// FSR's runtime is fetched for every PC whose cards make no DLSS-G: RTX 20 and 30, GTX,
    /// AMD, Intel; never for one with an RTX 40 or 50.
    #[test]
    fn fsr_is_fetched_where_no_card_makes_dlss_frame_generation() {
        for yes in [
            "NVIDIA GeForce RTX 4060",
            "NVIDIA GeForce RTX 4070 Ti SUPER",
            "NVIDIA GeForce RTX 4090 Laptop GPU",
            "NVIDIA GeForce RTX 5050",
            "NVIDIA GeForce RTX 5090",
            "NVIDIA RTX 4000 Ada Generation",
            "NVIDIA RTX 2000 Ada Generation Laptop GPU",
            "NVIDIA RTX PRO 6000 Blackwell Workstation Edition",
        ] {
            assert!(has_dlss_g(yes), "{yes}");
        }
        for no in [
            "NVIDIA GeForce RTX 3060",
            "NVIDIA GeForce RTX 3090 Ti",
            "NVIDIA GeForce RTX 2080 SUPER",
            "NVIDIA GeForce RTX 2060",
            "NVIDIA GeForce GTX 1660 SUPER",
            "NVIDIA GeForce GTX 1080 Ti",
            "NVIDIA RTX A4000",
            "Quadro RTX 4000",
            "AMD Radeon RX 7800 XT",
            "Intel(R) Arc(TM) A770 Graphics",
        ] {
            assert!(!has_dlss_g(no), "{no}");
        }
        let pc = |cards: &[(Option<&'static str>, &str)]| {
            cards
                .iter()
                .map(|(v, n)| (*v, (*n).to_owned()))
                .collect::<Vec<_>>()
        };
        assert!(wants_fsr(&pc(&[(
            Some("nvidia"),
            "NVIDIA GeForce RTX 3070"
        )])));
        assert!(wants_fsr(&pc(&[(Some("amd"), "AMD Radeon RX 6700 XT")])));
        assert!(wants_fsr(&pc(&[
            (Some("intel"), "Intel(R) UHD Graphics 770"),
            (Some("nvidia"), "NVIDIA GeForce GTX 1650"),
        ])));
        assert!(!wants_fsr(&pc(&[
            (Some("intel"), "Intel(R) UHD Graphics 770"),
            (Some("nvidia"), "NVIDIA GeForce RTX 4060 Laptop GPU"),
        ])));
        // The cards not known yet: nothing is fetched on a guess.
        assert!(!wants_fsr(&[]));
    }

    /// The bar of the first start follows the game's own lines (a log of 19 Dec 2026).
    #[test]
    fn the_pipeline_build_is_read_from_the_game_s_lines() {
        let host = |made: u32, queued: u64| {
            format!("2026-12-19T04:08:06Z \u{1b}[32m INFO\u{1b}[0m larp_gpu::host:   pipelines since the last line: {made} made, 1 waits for one ended, 71.9 ms waited, the longest 71.9 ms; under way now: 0 title threads waiting, 0 of them making it, 9 workers making one, {queued} queued")
        };
        let mut b = PipelineBuild::default();
        assert_eq!(b.percent(), None);
        b.take("2026-12-19T04:08:00Z  INFO larp_gpu::pipeline::make: pipelines: graphics pipeline residency keep_graphics_pipelines=false");
        assert_eq!(b, PipelineBuild::default());
        b.take(&host(580, 52569));
        b.take("2026-12-19T04:08:08Z  INFO larp_gpu::pipeline::make: pipelines: those of the title's creations in earlier runs are queued catalog_bytes=248406902 catalog_mmap=true listed=83616 queued=83616 quad_mask_variants=449");
        assert_eq!((b.peak, b.queued, b.percent()), (83616, 83616, Some(0)));
        b.take(&host(56, 31790));
        assert_eq!(b.percent(), Some(61));
        // `queued_at_its_start=0` is no queue.
        b.take("2026-12-19T05:01:34Z  INFO larp_gpu::pipeline::make: pipelines: the title's render phases are built, it was held until every queued pipeline was made queued_at_its_start=0 ms=0");
        assert_eq!(b.queued, 31790);
        b.take("2026-12-19T04:09:05Z  INFO larp_gpu::pipeline::make: pipelines: every queued one is made, the title gets its input made=84065");
        assert!(b.done);
        assert_eq!(b.percent(), Some(100));
        // The new base's builds (0.49) say it on the renderer's line only (a run of 20 Dec 2026).
        let frame = |left: u32| {
            format!("2026-12-20T04:07:38Z \u{1b}[32m INFO\u{1b}[0m \u{1b}[2mlarp_gpu::host\u{1b}[0m: 60.0 fps, 16.7 ms/frame (0.2 ms preparing: copies 0.0 ms 0.0 MB; 0.0 ms on the GPU; 0.0 ms copying back 0.0 MB), 1 draws/frame; dropped per frame: 0 without a host pipeline ({left} being made), 0 indirect executions")
        };
        let mut new = PipelineBuild::default();
        new.take(&frame(8760));
        new.take(&frame(8175));
        assert_eq!((new.peak, new.queued, new.percent()), (8760, 8175, Some(6)));
        new.take(&frame(0));
        assert!(new.done);
        assert_eq!(new.percent(), Some(100));
        // A run whose shaders are all there never had a queue: no bar.
        let mut warm = PipelineBuild::default();
        warm.take(&frame(0));
        assert_eq!(warm.percent(), None);
        // A queue of a few is no build to show.
        let mut small = PipelineBuild::default();
        small.take(&host(1, 12));
        assert_eq!(small.percent(), None);
    }

    /// The online launcher's folders never are the single-player launcher's: its online play is
    /// `<data>-online` and its RP `<data>-rp`; the online launcher takes each into one of its own.
    #[test]
    fn the_online_launcher_takes_every_folder_into_one_of_its_own() {
        let names = takeover_names("data-coolfox");
        assert_eq!(
            names,
            [
                ("data-coolfox", "data-coolfox-mp"),
                ("data-coolfox-online", "data-coolfox-mp-online"),
                ("data-coolfox-rp", "data-coolfox-mp-rp"),
            ]
            .map(|(a, b)| (a.to_owned(), b.to_owned()))
        );
        let ours: Vec<&str> = names.iter().map(|(_, to)| to.as_str()).collect();
        for (from, _) in &names {
            assert!(
                !ours.contains(&from.as_str()),
                "{from} is the online launcher's too"
            );
        }
    }

    #[test]
    fn the_f10_menus_console_takes_the_tables_place() {
        let table = |v: &[&str]| v.iter().map(|s| (*s).to_owned()).collect::<Vec<_>>();
        let args = table(&["run", "{game}", "--console", "series-s", "--execute"]);
        // A choice in the menu: no console on the command line, so the build takes the menu's
        // and its row stays changeable.
        for menu in ["prompts = live\nconsole = series-x\n", "console = series-s"] {
            assert_eq!(
                super::with_console(args.clone(), super::menu_console(menu)),
                table(&["run", "{game}", "--execute"])
            );
        }
        // No choice, or one the build does not know: the table's.
        assert_eq!(
            super::with_console(args.clone(), super::menu_console("prompts = live\n")),
            args
        );
        assert_eq!(
            super::with_console(args.clone(), super::menu_console("console = ps5\n")),
            args
        );
        assert_eq!(
            super::with_console(
                table(&["run", "--console=series-x", "--execute"]),
                Some("series-s")
            ),
            table(&["run", "--execute"])
        );
        assert_eq!(super::table_console(&args).as_deref(), Some("series-s"));
        assert_eq!(
            super::table_console(&table(&["run", "--console=series-x"])).as_deref(),
            Some("series-x")
        );
        assert_eq!(super::table_console(&table(&["run", "--execute"])), None);
    }

    #[test]
    fn a_download_is_too_slow_only_after_its_first_stretch_and_at_a_crawl() {
        use std::time::Duration;
        const MB: u64 = 1 << 20;
        // Before 40 s nothing is judged, however slow.
        assert!(!super::too_slow(0, 33 * MB, Duration::from_secs(39)));
        // 33 MB at 1 MB/s or 250 KB/s: well under eight minutes.
        assert!(!super::too_slow(40 * MB, 330 * MB, Duration::from_secs(40)));
        assert!(!super::too_slow(10 * MB, 33 * MB, Duration::from_secs(40)));
        // 33 MB at 50 KB/s: about 11 minutes; and nothing at all after 40 s.
        assert!(super::too_slow(2 * MB, 33 * MB, Duration::from_secs(40)));
        assert!(super::too_slow(0, 33 * MB, Duration::from_secs(41)));
        // A finished one is never too slow.
        assert!(!super::too_slow(33 * MB, 33 * MB, Duration::from_secs(600)));
    }

    use super::*;

    #[test]
    fn a_players_own_plugins_go_into_the_new_build_and_nothing_else_does() {
        let root = std::env::temp_dir().join(format!("linkoarts-own-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let (old, fresh) = (root.join("package"), root.join("package.new"));
        let put = |at: &Path, rel: &str| {
            let path = at.join(rel);
            std::fs::create_dir_all(path.parent().unwrap()).unwrap();
            std::fs::write(path, rel).unwrap();
        };
        for rel in [
            "mods/mgv_voice.asi",        // MGV, put in by the player
            "mods/mgv_game_dir.cfg",     // the launcher writes it again at the start
            "runner/dxgi.dll",           // a ReShade
            "runner/dxgi.ini",           // its settings, beside it
            "runner/plugins/mine.asi",   // a VISE plugin of the player's
            "mods/Kerosene.asi",         // the launcher's mod: back at the next start
            "runner/vcruntime140.dll",   // the build's own, in the new one too
            "runner/old_build_only.dll", // the old build's own, gone from the new one
            "runner/LinkoArts-VI.exe",
        ] {
            put(&old, rel);
        }
        put(&fresh, "runner/vcruntime140.dll");
        put(&fresh, "runner/LinkoArts-VI.exe");
        let build_own: std::collections::BTreeSet<String> = [
            "runner/vcruntime140.dll",
            "runner/old_build_only.dll",
            "runner/linkoarts-vi.exe",
        ]
        .into_iter()
        .map(str::to_owned)
        .collect();
        let launchers: std::collections::BTreeSet<String> = ["mods/kerosene.asi"]
            .into_iter()
            .map(str::to_owned)
            .collect();
        let kept = players_own_files(&old, &fresh, &build_own, &launchers);
        assert_eq!(
            kept,
            [
                "mods/mgv_voice.asi",
                "runner/dxgi.dll",
                "runner/dxgi.ini",
                "runner/plugins/mine.asi"
            ]
        );
        // Installed by a launcher before 0.8.41 (no list): a .dll beside the program may be the old
        // build's own, so only .asi go from there; mods and plugins as before.
        let kept = players_own_files(&old, &fresh, &Default::default(), &launchers);
        assert_eq!(kept, ["mods/mgv_voice.asi", "runner/plugins/mine.asi"]);
        // The list kept of a build: its own files where plugins go, lower case.
        let own = plugin_places_files(&fresh);
        assert_eq!(
            own.into_iter().collect::<Vec<_>>(),
            ["runner/linkoarts-vi.exe", "runner/vcruntime140.dll"]
        );
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn the_versions_to_choose_are_every_build_newest_by_number_first() {
        let release = |tag: &str, at: &str, draft: bool, asset: &str| ApiRelease {
            tag_name: tag.into(),
            draft,
            created_at: at.into(),
            assets: vec![ApiAsset {
                name: asset.into(),
                size: 1,
                digest: None,
            }],
        };
        // L/A Port's list in GitHub's order (by date: the old ones copied last).
        let list = vec![
            release("v0.10", "2026-12-21T12:00:00Z", false, ASSET),
            release(
                "launcher-v0.8.37",
                "2026-12-21T11:50:00Z",
                false,
                "LinkoArts-Launcher.exe",
            ),
            release("v0.48.36", "2026-12-21T11:00:00Z", false, ASSET),
            release("v0.49.11", "2026-12-21T10:30:00Z", true, ASSET),
            release("v0.49.10", "2026-12-21T10:00:00Z", false, ASSET),
            release("v0.49.8", "2026-12-21T09:00:00Z", false, ASSET),
        ];
        // A draft and a release without the build's ZIP are not versions to choose.
        assert_eq!(
            version_list(&list),
            ["v0.49.10", "v0.49.8", "v0.48.36", "v0.10"]
        );
    }

    #[test]
    fn the_build_moved_to_la_port_and_keeps_its_name_here() {
        // Its folders and settings stay under the old name; GitHub is asked at the new one.
        assert_eq!(REPO, "linkoovosh/LinkoArts-build");
        assert_eq!(on_github(REPO), "linkoovosh/LA-Port");
        assert_eq!(
            on_github("Linkoovosh/LinkoArts-Build"),
            "linkoovosh/LA-Port"
        );
        assert_eq!(on_github("ACDevkit/Kerosene"), "ACDevkit/Kerosene");
        assert_eq!(crate::brand::REPOSITORY, GITHUB);
    }

    #[test]
    fn the_world_is_reached_once_a_big_frame_has_no_pipeline_waiting() {
        let line = |draws: u32, made: u32| {
            format!(
                "2026-12-12T03:09:38Z \u{1b}[32m INFO\u{1b}[0m \u{1b}[2mlarp_gpu::host\u{1b}[0m: 30.2 fps, 33.1 ms/frame (0.3 ms preparing: copies 0.0 ms 0.0 MB), {draws} draws/frame; dropped per frame: 0 without a host pipeline ({made} being made), 0 indirect executions"
            )
        };
        // The menu while shaders are built, then the menu with none left: not the world.
        assert!(!super::reached_world(&[line(14, 92843), line(14, 0)]));
        // The world while pipelines are still made: not yet.
        assert!(!super::reached_world(&[line(5200, 310)]));
        assert!(super::reached_world(&[line(14, 92843), line(5200, 0)]));
    }

    #[test]
    fn the_players_lines_take_the_names_the_log_advises() {
        let take = player_switch;
        let set = |name: &str, value: &str| Some((name.to_owned(), value.to_owned()));
        assert_eq!(take("VICTORY_D3D12_DRED=1"), set("VICTORY_D3D12_DRED", "1"));
        assert_eq!(take("LARP_D3D12_DRED=1"), set("VICTORY_D3D12_DRED", "1"));
        assert_eq!(
            take("  DARNER_ARCHIVE_CHECK = 0 "),
            set("VICTORY_ARCHIVE_CHECK", "0")
        );
        assert_eq!(
            take("--set LARP_TITLE_WATCHDOG=0"),
            set("VICTORY_TITLE_WATCHDOG", "0")
        );
        assert_eq!(
            take("`--set DARNER_ARCHIVE_CHECK=0`"),
            set("VICTORY_ARCHIVE_CHECK", "0")
        );
        assert_eq!(take("VICTORY_LOD_SCALE="), set("VICTORY_LOD_SCALE", ""));
        // What sets nothing stays out.
        assert_eq!(take("LARP_=1"), None);
        assert_eq!(take("larp_d3d12_dred=1"), None);
        assert_eq!(take("PATH=C:\\"), None);
        assert_eq!(take("LARP_D3D12_DRED"), None);
        assert_eq!(take(""), None);
        assert_eq!(take("KLBF_LAUNCHER=1"), None);
    }

    /// A case line of the fixture: `case dlss=balanced framegen=off nvidia=1 ...`.
    fn case(line: &str) -> (Mode, bool) {
        let mut mode = Mode::default();
        let mut nvidia = false;
        for pair in line.split_whitespace().skip(1) {
            let (name, value) = pair.split_once('=').unwrap();
            let on = value == "1";
            match name {
                "dlss" => mode.dlss = serde_json::from_value(value.into()).unwrap(),
                "framegen" => mode.framegen = serde_json::from_value(value.into()).unwrap(),
                "nvidia" => nvidia = on,
                "shadows" => mode.less_shadows = on,
                "detail" => mode.detail = serde_json::from_value(value.into()).unwrap(),
                "fps" => mode.fps_cap = value.parse().unwrap(),
                "panel" => mode.panel = on,
                "mouse" => mode.mouse = on,
                "startkey" => mode.start_key = on,
                "skinning" => mode.skinning = on,
                "rays" => mode.rays = on,
                other => panic!("the fixture has an unknown switch {other}"),
            }
        }
        (mode, nvidia)
    }

    #[test]
    fn the_table_of_build_0_10_sets_what_its_play_script_sets() {
        let fixture = include_str!("../../linkoarts/play-0.10-settings.txt");
        let manifest = Manifest::builtin();
        let mut cases = 0;
        let mut current: Option<(String, BTreeMap<String, String>)> = None;
        let check = |current: &Option<(String, BTreeMap<String, String>)>| {
            let Some((line, wanted)) = current else {
                return;
            };
            let (mode, nvidia) = case(line);
            let got = manifest.settings(&mode, nvidia.then_some("{nvidia_dir}"));
            assert_eq!(&got, wanted, "{line}");
        };
        for line in fixture.lines() {
            if line.starts_with("case ") {
                check(&current);
                cases += 1;
                current = Some((line.to_string(), BTreeMap::new()));
            } else if let Some((name, value)) = line.split_once('=') {
                current
                    .as_mut()
                    .unwrap()
                    .1
                    .insert(name.to_string(), value.to_string());
            }
        }
        check(&current);
        assert_eq!(cases, 264);
    }

    #[test]
    fn a_step_can_name_the_cards_video_memory() {
        assert_eq!(vram_tier(None), "unknown");
        assert_eq!(vram_tier(Some(6.0)), "small");
        assert_eq!(vram_tier(Some(7.99)), "8gb");
        assert_eq!(vram_tier(Some(10.0)), "8gb");
        assert_eq!(vram_tier(Some(12.0)), "big");
        let manifest = Manifest::parse(
            r#"{"format": 1, "runner": "runner/a.exe", "args": ["run"], "cache": "c", "data": "d", "nvidia": "n",
                "steps": [{"set": {"VICTORY_A": "8"}},
                          {"when": {"vram": "big"}, "set": {"VICTORY_A": "16"}},
                          {"when": {"vram": ["small", "8gb"]}, "set": {"VICTORY_B": "1"}}]}"#,
        )
        .unwrap();
        let on = |gb| manifest.settings_for(&Mode::default(), None, gb);
        assert_eq!(on(Some(16.0))["VICTORY_A"], "16");
        assert!(!on(Some(16.0)).contains_key("VICTORY_B"));
        assert_eq!(on(Some(8.0))["VICTORY_A"], "8");
        assert_eq!(on(Some(8.0))["VICTORY_B"], "1");
        // A card that says nothing takes neither: the table's own steps.
        assert_eq!(on(None)["VICTORY_A"], "8");
        assert!(!on(None).contains_key("VICTORY_B"));
        // `settings` is the unknown card's.
        assert_eq!(manifest.settings(&Mode::default(), None), on(None));
    }

    #[test]
    fn a_step_can_name_the_cards_maker() {
        // An NVIDIA card wins over the processor's own graphics; then AMD's, then Intel's.
        assert_eq!(card_vendor([Some("intel"), Some("nvidia")]), Some("nvidia"));
        assert_eq!(card_vendor([Some("intel"), Some("amd")]), Some("amd"));
        assert_eq!(card_vendor([Some("intel")]), Some("intel"));
        assert_eq!(card_vendor([None]), None);
        let manifest = Manifest::parse(
            r#"{"format": 1, "runner": "runner/a.exe", "args": ["run"], "cache": "c", "data": "d", "nvidia": "n",
                "steps": [{"set": {"VICTORY_A": "84"}},
                          {"when": {"vendor": ["amd", "intel"]}, "unset": ["VICTORY_A"], "set": {"VICTORY_B": "1"}}]}"#,
        )
        .unwrap();
        let on = |vendor| {
            let card = Card {
                nvidia: vendor == Some("nvidia"),
                vendor,
                vram_gb: Some(8.0),
            };
            manifest.settings_on(&Mode::default(), None, &card)
        };
        assert_eq!(on(Some("nvidia"))["VICTORY_A"], "84");
        assert!(!on(Some("nvidia")).contains_key("VICTORY_B"));
        assert!(!on(Some("amd")).contains_key("VICTORY_A"));
        assert_eq!(on(Some("amd"))["VICTORY_B"], "1");
        // A card whose maker is not known keeps the table's own steps.
        assert_eq!(on(None)["VICTORY_A"], "84");
    }

    #[test]
    fn the_titles_graphics_are_set_only_when_a_lower_set_is_chosen() {
        let manifest = Manifest::parse(
            r#"{"format": 1, "runner": "runner/a.exe", "args": ["run"], "cache": "c", "data": "d", "nvidia": "n",
                "steps": [{"set": {"VICTORY_A": "1"}},
                          {"when": {"detail": "low"}, "set": {"VICTORY_LOD_SCALE": "0.10"}},
                          {"when": {"detail": "high"}, "set": {"VICTORY_LOD_SCALE": "0.5"}}]}"#,
        )
        .unwrap();
        let with = |detail| {
            manifest.settings_for(
                &Mode {
                    detail,
                    ..Mode::default()
                },
                None,
                None,
            )
        };
        // As the title has them: no step of theirs.
        assert!(!with(Detail::Game).contains_key("VICTORY_LOD_SCALE"));
        assert_eq!(with(Detail::Low)["VICTORY_LOD_SCALE"], "0.10");
        assert_eq!(with(Detail::High)["VICTORY_LOD_SCALE"], "0.5");
        // A set the table has no step for changes nothing (a build before 0.21 has none).
        assert!(!with(Detail::Potato).contains_key("VICTORY_LOD_SCALE"));
        // Saved settings of an older launcher, without the field, read as the title's own.
        let old: Mode = serde_json::from_str(r#"{"dlss": "balanced"}"#).unwrap();
        assert_eq!(old.detail, Detail::Game);
    }

    #[test]
    fn the_mouse_is_set_only_where_it_differs() {
        let manifest = Manifest::builtin();
        let own = manifest.settings(&Mode::default(), None);
        assert!(!own.contains_key("VICTORY_MOUSE_SENS"));
        assert!(!own.contains_key("VICTORY_MOUSE_INVERT_Y"));
        assert!(!own.contains_key("VICTORY_MOUSE_FLOOR"));
        let mine = manifest.settings(
            &Mode {
                mouse_sens: 125,
                mouse_invert_y: true,
                mouse_floor: 15,
                ..Mode::default()
            },
            None,
        );
        assert_eq!(mine["VICTORY_MOUSE_SENS"], "0.075");
        assert_eq!(mine["VICTORY_MOUSE_INVERT_Y"], "1");
        assert_eq!(mine["VICTORY_MOUSE_FLOOR"], "0.15");
        let wild = Mode {
            mouse_sens: 0,
            mouse_floor: 400,
            ..Mode::default()
        }
        .checked();
        assert_eq!((wild.mouse_sens, wild.mouse_floor), (10, 90));
    }

    #[test]
    fn a_frame_cap_rounds_as_the_script_does() {
        let manifest = Manifest::builtin();
        let interval = |fps_cap| {
            manifest.settings(
                &Mode {
                    fps_cap,
                    ..Mode::default()
                },
                None,
            )["VICTORY_FRAME_INTERVAL_US"]
                .clone()
        };
        assert_eq!(interval(0), "1000");
        assert_eq!(interval(30), "33333");
        assert_eq!(interval(60), "16667");
        // 7812.5: PowerShell rounds a half to the even number.
        assert_eq!(interval(128), "7812");
    }

    #[test]
    fn what_the_f1_menu_saved_is_told_apart() {
        let heading = "# Saved by the F1 menu; applied over the play settings at every start (an empty value: unset).";
        let text = format!(
            "{heading}\r\nVICTORY_MENU_DLSS=performance\r\nVICTORY_MENU_S_RES=540\r\nVICTORY_AMBIENT=1\r\nVICTORY_MENU_FRAMEGEN=2\r\nVICTORY_MENU_FPS=60\r\nVICTORY_PANEL=0\r\nVICTORY_WATER_LIGHT=\r\nVICTORY_MFG_UNLOCKER=1\r\nnot a line\r\n"
        );
        let choices = menu_choices(&text, Mode::default());
        assert_eq!(
            choices.mode,
            Mode {
                dlss: Dlss::Performance,
                framegen: FrameGen::On,
                fps_cap: 60,
                panel: false,
                ..Mode::default()
            }
        );
        assert_eq!(
            choices.switches,
            vec![
                ("VICTORY_AMBIENT".to_owned(), "1".to_owned()),
                ("VICTORY_WATER_LIGHT".to_owned(), String::new()),
            ]
        );
        assert!(choices.folded);
        assert_eq!(
            choices.rest,
            format!("{heading}\r\nVICTORY_AMBIENT=1\r\nVICTORY_WATER_LIGHT=\r\n")
        );
        // What stays in the file is switches alone: nothing more to take from it.
        let again = menu_choices(&choices.rest, choices.mode);
        assert!(!again.folded);
        assert_eq!(again.mode, choices.mode);
        assert_eq!(again.switches, choices.switches);
    }

    #[test]
    fn the_f1_menus_choices_the_build_has_no_like_of_change_nothing() {
        let on = Mode {
            framegen: FrameGen::On,
            ..Mode::default()
        };
        // Turned off in the menu, frame generation stays ready for F6.
        let off = "VICTORY_MENU_FRAMEGEN=0";
        assert_eq!(menu_choices(off, on).mode.framegen, FrameGen::Keys);
        assert_eq!(
            menu_choices(off, Mode::default()).mode.framegen,
            FrameGen::Off
        );
        let capped = Mode {
            fps_cap: 60,
            ..Mode::default()
        };
        assert_eq!(
            menu_choices("VICTORY_MENU_FPS=1000", capped).mode.fps_cap,
            0
        );
        assert_eq!(
            menu_choices("VICTORY_MENU_DLSS=dlaa", Mode::default())
                .mode
                .dlss,
            Dlss::Quality
        );
        // No Series X, and no folder of the launcher's from a file.
        let other = menu_choices(
            "VICTORY_MENU_CONSOLE=series-x\nVICTORY_DATA_DIR=C:\\elsewhere\nVICTORY_MENU_DLSS=8k",
            Mode::default(),
        );
        assert_eq!(other.mode, Mode::default());
        assert!(other.switches.is_empty());
        assert!(other.folded);
        assert!(other.rest.is_empty());
    }

    #[test]
    fn darner_names_from_the_f1_menu_are_taken() {
        // What the F1 menu of a build on Darner (0.20, 0.21) writes, as on the author's PC.
        let text = "# Saved by the F1 menu\r\nDARNER_TEXTURE_QUALITY=low\r\nDARNER_REFLEX=on\r\nDARNER_AMBIENT=\r\nDARNER_MENU_DLSS=performance\r\nDARNER_MENU_FRAMEGEN=2\r\nDARNER_FORCE_MFG_RTX40=1\r\n";
        let choices = menu_choices(text, Mode::default());
        assert_eq!(
            choices.switches,
            vec![
                ("VICTORY_TEXTURE_QUALITY".to_owned(), "low".to_owned()),
                ("VICTORY_REFLEX".to_owned(), "on".to_owned()),
                // Empty: the table's value is taken away.
                ("VICTORY_AMBIENT".to_owned(), String::new()),
            ]
        );
        // The launcher's own choices go into the mode.
        assert_eq!(choices.mode.dlss, Dlss::Performance);
        assert_eq!(choices.mode.framegen, FrameGen::On);
        // The file keeps the menu's own names for the switches; the launcher's choices fold out.
        assert!(choices.folded);
        assert!(choices.rest.contains("DARNER_TEXTURE_QUALITY=low"));
        assert!(!choices.rest.contains("MENU_DLSS"));
        assert!(!choices.rest.contains("FORCE_MFG"));
        // The menu's language stays, and reaches the runner.
        let lang = menu_choices(
            "DARNER_MENU_LANGUAGE=ru
",
            Mode::default(),
        );
        assert_eq!(
            lang.switches,
            vec![("VICTORY_MENU_LANGUAGE".to_owned(), "ru".to_owned())]
        );
    }

    #[test]
    fn the_f1_menu_is_shown_what_the_start_sets() {
        let manifest = Manifest::builtin();
        let mode = Mode {
            dlss: Dlss::Performance,
            framegen: FrameGen::Keys,
            fps_cap: 60,
            ..Mode::default()
        };
        let shown = menu_shown(&mode, &manifest.settings(&mode, Some("D:\\nvidia")));
        assert_eq!(
            shown,
            vec![
                ("VICTORY_MENU_DLSS", "performance".to_owned()),
                ("VICTORY_MENU_S_RES", "540".to_owned()),
                ("VICTORY_MENU_FRAMEGEN", "0".to_owned()),
                ("VICTORY_MENU_FPS", "60".to_owned()),
            ]
        );
        // Without NVIDIA's files DLSS and frame generation are off whatever the mode says.
        let shown = menu_shown(&mode, &manifest.settings(&mode, None));
        assert_eq!(shown[0].1, "off");
        assert_eq!(shown[1].1, "720");
        assert_eq!(shown[2].1, "0");
        let free = Mode::default();
        let shown = menu_shown(&free, &manifest.settings(&free, Some("D:\\nvidia")));
        assert_eq!(shown[0].1, "balanced");
        assert_eq!(shown[1].1, "626");
        assert_eq!(shown[3].1, "1000");
    }

    #[test]
    fn without_nvidias_files_dlss_and_frame_generation_stay_off() {
        let manifest = Manifest::builtin();
        let mode = Mode {
            framegen: FrameGen::On,
            ..Mode::default()
        };
        let settings = manifest.settings(&mode, None);
        assert!(!settings.contains_key("VICTORY_DLSS"));
        assert!(!settings.contains_key("VICTORY_FRAMEGEN"));
        assert_eq!(settings["VICTORY_TEXTURE_ROOM_PERCENT"], "84");
        let settings = manifest.settings(&mode, Some("D:\\nvidia"));
        assert_eq!(settings["VICTORY_STREAMLINE_DIR"], "D:\\nvidia");
        assert_eq!(settings["VICTORY_FRAMEGEN_X"], "2");
        assert!(!settings.contains_key("VICTORY_CARD_WINDOWS_MB"));
    }

    #[test]
    fn a_builds_own_table_is_checked_before_it_is_used() {
        let with = |from: &str, to: &str| Manifest::parse(&BUILTIN.replacen(from, to, 1));
        assert!(Manifest::parse(BUILTIN).is_ok());
        assert!(with("\"format\": 1", "\"format\": 2").is_err());
        assert!(with("runner/LinkoArts-VI.exe", "../LinkoArts-VI.exe").is_err());
        assert!(with("runner/LinkoArts-VI.exe", "C:/Windows/notepad.exe").is_err());
        assert!(with("runner/LinkoArts-VI.exe", "runner/start.cmd").is_err());
        assert!(with("\"VICTORY_THIN\"", "\"PATH\"").is_err());
        assert!(with("cache-victory-nvidia-b2", "..").is_err());
        assert!(with("02384a60fda6f2d0", "02384a60fda6f2d0,x").is_err());
    }

    /// The upscaler's steps of a build on larp's launch table (linkoarts.json, 0.48.16).
    const LARP_TABLE: &str = r#"{"format":1,"build":"0.48.16","runner":"runner/LinkoArts-VI.exe","args":["run","{game}","--console","series-s","--execute"],"cache":"cache-larp-030","data":"data-coolfox","nvidia":"nvidia-sdk/Streamline/bin/x64","steps":[
        {"when":{"dlss":["quality","balanced","performance"]},"set":{"VICTORY_UPSCALER":"dlss","VICTORY_DLSS_PATH":"{nvidia_dir}","VICTORY_STREAMLINE_DIR":"{nvidia_dir}"}},
        {"when":{"dlss":"balanced"},"set":{"VICTORY_UPSCALER_SCALE":"0.58"}},
        {"when":{"dlss":"off"},"set":{"VICTORY_UPSCALER":"off"}},
        {"when":{"dlss":["quality","balanced","performance"],"framegen":"on"},"set":{"VICTORY_FRAME_GENERATION":"2x"}}]}"#;

    #[test]
    fn device_removed_data_stays_on_until_a_start_reaches_the_world_without_a_loss() {
        // A GPU loss, early or late: on for the next start.
        assert_eq!(dred_next_after(true, false), Some(true));
        assert_eq!(dred_next_after(true, true), Some(true));
        // A start stopped, closed or crashed otherwise before the world: left as it was.
        assert_eq!(dred_next_after(false, false), None);
        // One that reached the world without a loss: off again.
        assert_eq!(dred_next_after(false, true), Some(false));
    }

    #[test]
    fn the_mark_of_the_heap_ab_an_older_launcher_left_is_taken_away() {
        let state = std::env::temp_dir().join(format!("linko-heap-ab-{}", std::process::id()));
        std::fs::create_dir_all(&state).unwrap();
        std::fs::write(
            state.join("heap-fallback.txt"),
            "NVIDIA shader heap 512 MiB\n",
        )
        .unwrap();
        forget_heap_fallback_in(&state);
        assert!(!state.join("heap-fallback.txt").exists());
        // Nothing there: nothing to do.
        forget_heap_fallback_in(&state);
        let _ = std::fs::remove_dir_all(state);
    }

    #[test]
    fn fsr_stands_in_for_dlss_on_a_card_without_it() {
        // The build's table without NVIDIA's files turns the upscaler off (an AMD card's start).
        let amd = Card {
            nvidia: false,
            vendor: Some("amd"),
            vram_gb: Some(16.0),
        };
        let mode = Mode {
            framegen: FrameGen::On,
            ..Mode::default()
        };
        // The steps of a build on larp's own table (linkoarts.json of 0.48.16) about the upscaler.
        let larp = Manifest::parse(LARP_TABLE).unwrap();
        let mut settings = larp.settings_on(&mode, None, &amd);
        assert_eq!(
            settings.get("VICTORY_UPSCALER").map(String::as_str),
            Some("off")
        );
        fsr_in_place_of_dlss(&mut settings, &mode);
        let get = |k: &str| settings.get(k).map(String::as_str);
        assert_eq!(get("VICTORY_UPSCALER"), Some("fsr"));
        assert_eq!(get("VICTORY_UPSCALER_SCALE"), Some("0.58"));
        assert_eq!(get("VICTORY_FRAME_GENERATOR"), Some("fsr"));
        assert_eq!(get("VICTORY_FRAME_GENERATION"), Some("2x"));
        assert_eq!(get("VICTORY_DLSS_PATH"), None);
        // The render size follows the Mode tab's choice; no frame generation unless it is on.
        for (dlss, scale) in [(Dlss::Quality, "0.667"), (Dlss::Performance, "0.5")] {
            let mode = Mode {
                dlss,
                framegen: FrameGen::Off,
                ..Mode::default()
            };
            let mut s = BTreeMap::new();
            fsr_in_place_of_dlss(&mut s, &mode);
            assert_eq!(
                s.get("VICTORY_UPSCALER_SCALE").map(String::as_str),
                Some(scale)
            );
            assert!(!s.contains_key("VICTORY_FRAME_GENERATOR"));
        }
        // No upscaler chosen: nothing changes.
        let off = Mode {
            dlss: Dlss::Off,
            ..Mode::default()
        };
        let mut s = larp.settings_on(&off, None, &amd);
        let before = s.clone();
        fsr_in_place_of_dlss(&mut s, &off);
        assert_eq!(s, before);
    }

    #[test]
    fn a_variable_among_the_launch_arguments_becomes_a_variable_of_the_start() {
        // 14 Dec 2026, 21:19: LARP_D3D12_DRED=1 in the arguments, and the build did not start.
        let args: Vec<String> = [
            "--fps",
            "60",
            "LARP_D3D12_DRED=1",
            "`DARNER_THIN=1`",
            "VICTORY_X=a=b",
            "MY_VAR=2",
            "--",
            "-windowed",
            "lower=1",
            "Mixed_Case=1",
        ]
        .iter()
        .map(|s| (*s).to_owned())
        .collect();
        let (left, moved) = switches_in_args(&args);
        assert_eq!(
            left,
            ["--fps", "60", "--", "-windowed", "lower=1", "Mixed_Case=1"]
        );
        assert_eq!(
            moved,
            [
                ("VICTORY_D3D12_DRED".to_owned(), "1".to_owned()),
                ("VICTORY_THIN".to_owned(), "1".to_owned()),
                ("VICTORY_X".to_owned(), "a=b".to_owned()),
                ("MY_VAR".to_owned(), "2".to_owned()),
            ]
        );
        assert_eq!(switches_in_args(&[]), (Vec::new(), Vec::new()));
        assert_eq!(switches_in_args(&["=1".to_owned()]).1, []);
    }

    #[test]
    fn the_newest_release_with_the_zip_is_picked() {
        let release =
            |tag: &str, draft: bool, asset: Option<(&str, u64, Option<&str>)>| ApiRelease {
                tag_name: tag.into(),
                draft,
                created_at: String::new(),
                assets: asset
                    .into_iter()
                    .map(|(name, size, digest)| ApiAsset {
                        name: name.into(),
                        size,
                        digest: digest.map(str::to_string),
                    })
                    .collect(),
            };
        let digest = format!("sha256:{}", "AB".repeat(32));
        let picked = pick(
            vec![
                release("v0.12", true, Some((ASSET, 5, Some(&digest)))),
                release("v0.11-notes", false, None),
                release("../v0.11", false, Some((ASSET, 5, Some(&digest)))),
                release("v0.10", false, Some((ASSET, 5, Some(&digest)))),
                release("v0.9", false, Some((ASSET, 5, Some(&digest)))),
            ],
            None,
        )
        .ok()
        .unwrap();
        assert_eq!(picked.tag, "v0.10");
        assert_eq!(picked.sha256, "ab".repeat(32));
        // A download GitHub gives no checksum for is not taken, and neither is an older one in its place.
        assert!(pick(
            vec![
                release("v0.11", false, Some((ASSET, 5, None))),
                release("v0.10", false, Some((ASSET, 5, Some(&digest)))),
            ],
            None
        )
        .is_err());
        assert!(pick(
            vec![release(
                "v0.10",
                false,
                Some((ASSET, MAX_ZIP_BYTES + 1, Some(&digest)))
            )],
            None
        )
        .is_err());
        assert!(pick(Vec::new(), None).is_err());
        // A release the player asked for is taken instead of the newest one, and when it is not
        // there another is not taken in its place.
        let wanted = pick(
            vec![
                release("v0.12", false, Some((ASSET, 5, Some(&digest)))),
                release("v0.10", false, Some((ASSET, 5, Some(&digest)))),
            ],
            Some("v0.10"),
        )
        .ok()
        .unwrap();
        assert_eq!(wanted.tag, "v0.10");
        assert!(pick(
            vec![release("v0.12", false, Some((ASSET, 5, Some(&digest))))],
            Some("v0.11")
        )
        .is_err());
        // By version, not by where GitHub lists it (the online mod's .9 came before .12).
        let newest = pick(
            vec![
                release("v0.48.9", false, Some((ASSET, 5, Some(&digest)))),
                release("v0.48.16", false, Some((ASSET, 5, Some(&digest)))),
                release("v0.48.15", false, Some((ASSET, 5, Some(&digest)))),
                release("v0.48.10", false, Some((ASSET, 5, Some(&digest)))),
            ],
            None,
        )
        .ok()
        .unwrap();
        assert_eq!(newest.tag, "v0.48.16");
    }

    /// A build's ZIP as its releases carry it, with `mark` in a file to tell builds apart.
    fn build_zip(path: &Path, mark: &str, runner: bool) {
        let options = zip::write::SimpleFileOptions::default();
        let mut writer = zip::ZipWriter::new(std::fs::File::create(path).unwrap());
        if runner {
            writer
                .start_file("LinkoArts-build\\runner\\LinkoArts-VI.exe", options)
                .unwrap();
            writer.write_all(b"MZ").unwrap();
        }
        writer
            .start_file("LinkoArts-build\\README.md", options)
            .unwrap();
        writer.write_all(mark.as_bytes()).unwrap();
        writer.finish().unwrap();
    }

    const PLACE_ROOT: &str = "LINKOARTS_TEST_PLACE_ROOT";
    const PLACE_TEST: &str =
        "launcher::linko::tests::an_update_keeps_the_replaced_build_and_a_restore_swaps_them";

    #[test]
    fn an_update_keeps_the_replaced_build_and_a_restore_swaps_them() {
        // The install folder is process-wide: this test runs in a process and a folder of its own.
        let Some(root) = std::env::var_os(PLACE_ROOT).map(PathBuf::from) else {
            let root = std::env::temp_dir().join(format!("linkoarts-place-{}", std::process::id()));
            let _ = std::fs::remove_dir_all(&root);
            std::fs::create_dir_all(&root).unwrap();
            let output = Command::new(std::env::current_exe().unwrap())
                .env(PLACE_ROOT, &root)
                .env("LOCALAPPDATA", &root)
                .args(["--exact", PLACE_TEST, "--nocapture"])
                .output()
                .unwrap();
            std::fs::remove_dir_all(&root).unwrap();
            let stdout = String::from_utf8_lossy(&output.stdout);
            assert!(
                output.status.success() && stdout.contains("1 passed"),
                "{stdout}\n{}",
                String::from_utf8_lossy(&output.stderr)
            );
            return;
        };
        set_install_dir(root.join("workspace").to_str().unwrap());
        let job = Arc::new(Mutex::new(Job::default()));
        let ctx = Ctx::new(|| {});
        let mark = || std::fs::read_to_string(package_dir().join("README.md")).unwrap();
        let zip = |name: &str, text: &str, runner: bool| {
            let path = root.join(name);
            build_zip(&path, text, runner);
            path
        };

        assert!(!project_installed(REPO));
        place(&job, &ctx, &zip("one.zip", "one", true), "v0.10", false).unwrap();
        assert!(project_installed(REPO));
        assert_eq!(installed_tag().as_deref(), Some("v0.10"));
        assert_eq!(mark(), "one");
        assert_eq!(previous_tag(), None);

        place(&job, &ctx, &zip("two.zip", "two", true), "v0.11", true).unwrap();
        assert_eq!(installed_tag().as_deref(), Some("v0.11"));
        assert_eq!(mark(), "two");
        assert_eq!(previous_tag().as_deref(), Some("v0.10"));

        // A ZIP without the runner is refused, and the installed build stays as it was.
        let error = place(&job, &ctx, &zip("bad.zip", "bad", false), "v0.12", true).unwrap_err();
        assert!(error.contains("no runner"), "{error}");
        assert_eq!(installed_tag().as_deref(), Some("v0.11"));
        assert_eq!(mark(), "two");
        assert_eq!(previous_tag().as_deref(), Some("v0.10"));
        assert!(!package_dir().with_extension("new").exists());

        rollback(&job).unwrap();
        assert_eq!(installed_tag().as_deref(), Some("v0.10"));
        assert_eq!(mark(), "one");
        assert_eq!(previous_tag().as_deref(), Some("v0.11"));
        rollback(&job).unwrap();
        assert_eq!(installed_tag().as_deref(), Some("v0.11"));
        assert_eq!(mark(), "two");

        // The folders a start uses are the build's own scripts', under the data folder.
        // (The online launcher's saves are in a folder of their own.)
        let data = if brand::SP {
            "data-coolfox"
        } else {
            "data-coolfox-mp"
        };
        assert_eq!(data_dir(), root.join("VIctory").join(data));
        assert_eq!(
            project_cache(REPO),
            root.join("VIctory").join("cache-victory-nvidia-b2")
        );
        assert!(!nvidia_ready());
        let mut command = Command::new(runner_exe());
        let notes = environment(
            &mut command,
            true,
            &Mode::default(),
            "VICTORY_PANEL=0\nPATH=x",
            Card {
                nvidia: true,
                vendor: Some("nvidia"),
                vram_gb: Some(8.0),
            },
        )
        .unwrap();
        let set: BTreeMap<String, String> = command
            .get_envs()
            .filter_map(|(name, value)| {
                Some((
                    name.to_string_lossy().into_owned(),
                    value?.to_string_lossy().into_owned(),
                ))
            })
            .collect();
        // Without NVIDIA's files DLSS stays off and the log says why; the player's own line wins;
        // a line that is not one of the runner's switches is not set.
        assert!(!set.contains_key("VICTORY_DLSS"));
        assert!(notes
            .iter()
            .any(|note| note.contains("NVIDIA's files are not in")));
        assert_eq!(set["VICTORY_PANEL"], "0");
        assert!(!set.contains_key("PATH"));
        assert_eq!(
            set["VICTORY_DATA_DIR"],
            root.join("VIctory").join(data).display().to_string()
        );
        assert_eq!(
            command.get_current_dir(),
            Some(package_dir().join("runner").as_path())
        );
        // The runner's `shaders` gets the cache, on an NVIDIA card the wave width, and the start's
        // switches, those of the shader cache's key among them (the game's own key, so the shaders
        // translated ahead are the ones it asks for).
        let mut shaders = Command::new(runner_exe());
        environment(
            &mut shaders,
            false,
            &Mode::default(),
            "",
            Card {
                nvidia: true,
                vendor: Some("nvidia"),
                vram_gb: None,
            },
        )
        .unwrap();
        let names: Vec<String> = shaders
            .get_envs()
            .filter(|(_, value)| value.is_some())
            .map(|(name, _)| name.to_string_lossy().into_owned())
            .collect();
        assert!(names.iter().any(|name| name == "VICTORY_CACHE_DIR"));
        assert!(names.iter().any(|name| name == "VICTORY_HOST_WAVE"));
        let played: Vec<String> = set.keys().cloned().collect();
        for keyed in ["VICTORY_EARLY_DEPTH", "VICTORY_THIN"] {
            assert_eq!(
                names.iter().any(|name| name == keyed),
                played.iter().any(|name| name == keyed),
                "{keyed} as in a start"
            );
        }
    }

    #[test]
    fn the_zip_unpacks_without_its_wrapper_and_refuses_paths_that_leave_it() {
        let root = std::env::temp_dir().join(format!("linkoarts-unpack-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        std::fs::create_dir_all(&root).unwrap();
        let options = zip::write::SimpleFileOptions::default();
        let good = root.join("good.zip");
        let mut writer = zip::ZipWriter::new(std::fs::File::create(&good).unwrap());
        // As Windows' own archiver writes them: `\` between the parts.
        writer
            .start_file("LinkoArts-build\\runner\\LinkoArts-VI.exe", options)
            .unwrap();
        writer.write_all(b"MZ").unwrap();
        writer
            .start_file("LinkoArts-build\\scripts\\play.ps1", options)
            .unwrap();
        writer.write_all(b"# play").unwrap();
        writer
            .start_file("LinkoArts-build\\Играть.cmd", options)
            .unwrap();
        writer.write_all(b"@echo off").unwrap();
        writer.finish().unwrap();
        let to = root.join("good");
        assert_eq!(unpack(&good, &to).unwrap(), 1);
        assert_eq!(
            std::fs::read(to.join("runner").join("LinkoArts-VI.exe")).unwrap(),
            b"MZ"
        );
        assert!(to.join("scripts").join("play.ps1").is_file());
        assert_eq!(std::fs::read_dir(&to).unwrap().count(), 2);

        for (number, name) in [
            "LinkoArts-build\\..\\..\\escape.exe",
            "C:\\escape.exe",
            "a/b/../../../escape.exe",
        ]
        .into_iter()
        .enumerate()
        {
            let bad = root.join(format!("bad{number}.zip"));
            let mut writer = zip::ZipWriter::new(std::fs::File::create(&bad).unwrap());
            writer.start_file(name, options).unwrap();
            writer.write_all(b"x").unwrap();
            writer.finish().unwrap();
            assert!(
                unpack(&bad, &root.join(format!("bad{number}"))).is_err(),
                "{name}"
            );
        }
        assert!(!root.join("escape.exe").exists());
        assert!(!root.parent().unwrap().join("escape.exe").exists());
        std::fs::remove_dir_all(&root).unwrap();
    }

    /// The import's measurement in the game (19 Dec 2026): from a folder with a player's three
    /// F10 files (`before\`), a file to import (`import.ini`), the build's launch table
    /// (`linkoarts.json`) and the Mode tab's choices (`mode.json`), writes what each start would
    /// be given: `run-before\` (no import), `run-old\` (an import as 0.8.12 to 0.8.29 kept it:
    /// every key of the file, its `default`s too, left out of the table) and `run-new\` (only keys
    /// with a value of their own): the three files and `env.txt` (the table's switches that stay
    /// variables). Run with `LINKO_IMPORT_LAB=<folder> cargo test import_lab -- --ignored`.
    #[test]
    #[ignore = "writes a measurement's files; run with LINKO_IMPORT_LAB"]
    fn import_lab() {
        use super::super::{linko_menu, linko_share};
        use std::collections::BTreeSet;
        let lab = PathBuf::from(std::env::var_os("LINKO_IMPORT_LAB").expect("LINKO_IMPORT_LAB"));
        let read = |name: &str| std::fs::read_to_string(lab.join(name)).unwrap_or_default();
        let manifest = Manifest::parse(&read("linkoarts.json")).unwrap();
        let mode: Mode = serde_json::from_str(&read("mode.json")).unwrap();
        let card = Card {
            nvidia: true,
            vendor: Some("nvidia"),
            vram_gb: Some(8.0),
        };
        let nvidia = read("nvidia-dir.txt");
        let table = manifest.settings_on(&mode, Some(nvidia.trim()), &card);
        let rows: Vec<linko_menu::F10Row> = linko_share::contract()
            .settings
            .iter()
            .map(|o| {
                (
                    o.key.clone(),
                    o.section.clone(),
                    o.choices.iter().map(|(t, _)| t.clone()).collect(),
                    o.env.clone(),
                )
            })
            .collect();
        let before = (
            read("before/settings.ini"),
            read("before/menu_style.ini"),
            read("before/controls.ini"),
        );
        let now = linko_share::Now {
            settings: linko_menu::ini_values(&before.0),
            menu: linko_menu::menu_style_values(&before.1),
            controls: before.2.clone(),
            fixed_vars: Vec::new(),
        };
        let plan = linko_share::plan_with(&read("import.ini"), &rows, &now).unwrap();
        let after = linko_share::applied_texts(&plan, &before.0, &before.1, &before.2);
        let new: BTreeSet<String> = plan.imported.iter().cloned().collect();
        // 0.8.12 to 0.8.29: every key of the file's [settings], `default` too.
        let old: BTreeSet<String> = new
            .iter()
            .chain(&plan.table)
            .cloned()
            .chain(
                plan.changes
                    .iter()
                    .filter(|c| c.place == "settings" && c.to.is_none())
                    .map(|c| c.key.clone()),
            )
            .collect();
        let none = BTreeSet::new();
        let mut report = format!(
            "table: {table:?}\nimport: {} changes, {} the same, skipped {:?}, kept {:?}, left to the set {:?}\n",
            plan.changes.len(),
            plan.same,
            plan.skipped,
            plan.kept,
            plan.table
        );
        for (name, files, imported) in [
            ("run-before", &before, &none),
            ("run-old", &after, &old),
            ("run-new", &after, &new),
        ] {
            let ((s, m, c), env) = linko_menu::table_into_texts(
                &table,
                &rows,
                (files.0.as_str(), files.1.as_str(), files.2.as_str()),
                imported,
            );
            let dir = lab.join(name);
            std::fs::create_dir_all(&dir).unwrap();
            std::fs::write(dir.join("settings.ini"), &s).unwrap();
            std::fs::write(dir.join("menu_style.ini"), &m).unwrap();
            std::fs::write(dir.join("controls.ini"), &c).unwrap();
            let lines: String = env.iter().map(|(k, v)| format!("{k}={v}\n")).collect();
            std::fs::write(dir.join("env.txt"), &lines).unwrap();
            let set: Vec<String> = linko_menu::ini_values(&s)
                .into_iter()
                .filter(|(_, v)| !v.eq_ignore_ascii_case("default"))
                .map(|(k, v)| format!("{k}={v}"))
                .collect();
            report.push_str(&format!(
                "{name}: env {env:?}\n  settings.ini: {}\n",
                set.join(", ")
            ));
        }
        std::fs::write(lab.join("report.txt"), report).unwrap();
    }

    #[test]
    fn a_new_profile_gets_the_settings_of_the_one_played_before() {
        let root = std::env::temp_dir().join(format!("linko-carry-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let (from, to) = (root.join("from"), root.join("to"));
        for file in PROFILE_SETTINGS {
            let path = file.split('/').fold(from.clone(), |p, part| p.join(part));
            std::fs::create_dir_all(path.parent().unwrap()).unwrap();
            std::fs::write(&path, file).unwrap();
        }
        // The new profile's own F10 file is kept.
        std::fs::create_dir_all(to.join("7952987A")).unwrap();
        std::fs::write(to.join("7952987A").join("settings.ini"), "mine").unwrap();
        let imported = IMPORTED_KEYS
            .split('/')
            .fold(from.clone(), |p, part| p.join(part));
        std::fs::write(&imported, "upscaler\r\n").unwrap();
        let copied = carry_title_settings(&from, &to);
        assert_eq!(copied.len(), 2);
        assert_eq!(
            std::fs::read_to_string(to.join("7952987A").join("settings.ini")).unwrap(),
            "mine"
        );
        // What an import set goes with its settings.ini only: not beside the profile's own.
        assert!(!to.join("7952987A").join("linkoarts-imported.txt").exists());
        let fresh = root.join("fresh");
        let copied = carry_title_settings(&from, &fresh);
        assert_eq!(copied.len(), 4);
        assert_eq!(
            std::fs::read_to_string(fresh.join("7952987A").join("linkoarts-imported.txt")).unwrap(),
            "upscaler\r\n"
        );
        assert!(to.join("7952987A").join("menu_style.ini").is_file());
        assert!(to.join("7952987A/storage/settings/settings.xml").is_file());
        assert!(carry_title_settings(&from, &from).is_empty());
        std::fs::remove_dir_all(&root).unwrap();
    }
}

#[cfg(all(test, windows))]
mod swap_tests {
    use super::*;

    /// A folder with one file held open without delete sharing, as a running program holds it.
    fn held_folder(name: &str) -> (PathBuf, std::fs::File) {
        use std::os::windows::fs::OpenOptionsExt;
        let root = std::env::temp_dir().join(format!("linko-swap-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let package = root.join("package");
        std::fs::create_dir_all(package.join("runner")).unwrap();
        std::fs::write(package.join("runner").join("larp.exe"), b"x").unwrap();
        const FILE_SHARE_READ: u32 = 1;
        let file = std::fs::OpenOptions::new()
            .read(true)
            .share_mode(FILE_SHARE_READ)
            .open(package.join("runner").join("larp.exe"))
            .unwrap();
        (root, file)
    }

    #[test]
    fn the_installed_build_is_moved_aside_once_the_program_holding_it_lets_go() {
        let (root, file) = held_folder("late");
        let (from, to) = (root.join("package"), root.join("previous"));
        // Held: Windows refuses at once, as on the player's PC.
        let refused = std::fs::rename(&from, &to).unwrap_err();
        assert!(held(&refused), "{refused:?}");
        assert_eq!(
            open_files(&from, 3),
            vec![format!("runner{}larp.exe", std::path::MAIN_SEPARATOR)]
        );
        // Let go a moment later (a stopped runner going away): the rename gets through.
        let letting_go = std::thread::spawn(move || {
            std::thread::sleep(std::time::Duration::from_millis(150));
            drop(file);
        });
        let again = std::sync::Mutex::new(0);
        rename_patiently(&from, &to, &|_| {}, &|| *again.lock().unwrap() += 1).unwrap();
        letting_go.join().unwrap();
        assert!(to.join("runner").join("larp.exe").is_file() && !from.exists());
        assert!(*again.lock().unwrap() >= 1);
        let _ = std::fs::remove_dir_all(root);
    }

    #[test]
    fn a_build_held_all_along_is_left_as_it_was_and_the_file_is_named() {
        let (root, file) = held_folder("held");
        let (from, to) = (root.join("package"), root.join("previous"));
        let error = rename_patiently(&from, &to, &|_| {}, &|| {}).unwrap_err();
        assert!(held(&error));
        assert!(from.join("runner").join("larp.exe").is_file() && !to.exists());
        let said = still_open(&from, &error);
        assert!(said.contains("larp.exe"), "{said}");
        drop(file);
        let _ = std::fs::remove_dir_all(root);
    }
}

#[cfg(test)]
mod mode_tests {
    use super::*;

    fn scratch(name: &str) -> PathBuf {
        let dir =
            std::env::temp_dir().join(format!("linkoarts-mode-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn write(path: &Path, text: &str) {
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(path, text).unwrap();
    }

    fn read(path: &Path) -> String {
        std::fs::read_to_string(path).unwrap()
    }

    #[test]
    fn online_and_rp_play_from_data_folders_beside_the_single_player_one() {
        let base = Path::new(r"C:\Users\p\AppData\Local\VIctory\data-coolfox");
        assert_eq!(mode_data_in(base, None), base);
        assert_eq!(
            mode_data_in(base, Some("online")),
            Path::new(r"C:\Users\p\AppData\Local\VIctory\data-coolfox-online")
        );
        assert_eq!(
            mode_data_in(base, Some("rp")),
            Path::new(r"C:\Users\p\AppData\Local\VIctory\data-coolfox-rp")
        );
    }

    #[test]
    fn the_old_profile_saves_move_once_to_their_own_folder_under_the_same_name() {
        let dir = scratch("move");
        let (single, active) = (dir.join("data"), dir.join("data/profiles/1"));
        let online = dir.join("data-online");
        write(&single.join("7952987A/saves/slot"), "single");
        write(&single.join("7952987A/saves-online/slot"), "online");
        write(&single.join("7952987A/saves-online/base-version.txt"), "3");
        write(&single.join("7952987A/saves-rp/slot"), "rp");
        let moved = move_profile_saves(&[active, single.clone()], &online, "online").unwrap();
        assert_eq!(moved, [online.join("7952987A/saves-online")]);
        assert_eq!(read(&online.join("7952987A/saves-online/slot")), "online");
        assert_eq!(
            read(&online.join("7952987A/saves-online/base-version.txt")),
            "3"
        );
        assert!(!single.join("7952987A/saves-online").exists());
        // The single-player saves and another profile's stay.
        assert_eq!(read(&single.join("7952987A/saves/slot")), "single");
        assert!(single.join("7952987A/saves-rp").is_dir());
        // Once: nothing more to move; a profile already in its folder is not overwritten.
        assert!(
            move_profile_saves(std::slice::from_ref(&single), &online, "online")
                .unwrap()
                .is_empty()
        );
        write(&single.join("7952987A/saves-online/slot"), "older");
        assert!(
            move_profile_saves(std::slice::from_ref(&single), &online, "online")
                .unwrap()
                .is_empty()
        );
        assert_eq!(read(&online.join("7952987A/saves-online/slot")), "online");
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn f10_is_one_for_every_mode_and_the_saves_stay_apart() {
        let dir = scratch("f10");
        let (single, online) = (dir.join("data"), dir.join("data-online"));
        write(&single.join("7952987A/settings.ini"), "dlss=1");
        write(&single.join("7952987A/menu_style.ini"), "style=a");
        write(&single.join("7952987A/saves/slot"), "single");
        std::fs::create_dir_all(&online).unwrap();
        let folders = [single.clone(), online.clone()];
        // Both of F10's files in, nothing else.
        let copied = super::super::f10_sync::sync_folders(&folders);
        assert_eq!(copied.len(), 2);
        assert!(!online.join("7952987A/saves").exists());
        assert!(super::super::f10_sync::sync_folders(&folders).is_empty());
        // F10 changes one in the game: it goes back, the other stays.
        std::thread::sleep(std::time::Duration::from_millis(30));
        write(&online.join("7952987A/settings.ini"), "dlss=0");
        let back = super::super::f10_sync::sync_folders(&folders);
        assert_eq!(back.len(), 1);
        assert_eq!(read(&single.join("7952987A/settings.ini")), "dlss=0");
        // What the Mode tab writes in the single-player one reaches the mode's at once.
        std::thread::sleep(std::time::Duration::from_millis(30));
        write(&single.join("7952987A/menu_style.ini"), "style=b");
        super::super::f10_sync::sync_folders(&folders);
        assert_eq!(read(&online.join("7952987A/menu_style.ini")), "style=b");
        let _ = std::fs::remove_dir_all(dir);
    }
}
