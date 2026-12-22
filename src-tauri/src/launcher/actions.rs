//! Everything the window can ask the launcher to do. Each action answers
//! with a value (often nothing) or a message for the player when it can't.

use super::presets::{self, PlayPresetPicker};
use super::*;
use crate::addons;
use crate::i18n::localize;
use crate::save_zip;
use serde::{Deserialize, Serialize};
use serde_json::{json, Value};

/// The build's program went missing (an antivirus, as a rule) and the player was told which file:
/// said once, until Retry.
static DAMAGE_SAID: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);
/// The player pressed Retry after that: the pass installs the build again (the owner, 22 Dec
/// 2026: the launcher says which file is gone and offers Retry; it turns no protection off).
static REPAIR_ASKED: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

#[derive(Deserialize)]
#[serde(tag = "type", rename_all = "snake_case")]
pub(crate) enum Action {
    Select {
        repo: Option<String>,
    },
    RefreshProjects,
    ResetPersonalFps {
        repo: String,
    },
    SetIncludeExact60Fps {
        include: bool,
    },
    SetGpuFilter {
        value: usize,
    },
    SetListOptions {
        show_nuked: bool,
        sort: usize,
        tier: usize,
    },
    SetSpec {
        ram_gb: Option<f64>,
        vram_gb: Option<f64>,
    },
    Report {
        repo: String,
    },
    /// The plain-text diagnostic summary for a bug report (report.rs).
    DiagnosticSummary {
        repo: String,
    },
    OpenLink {
        url: String,
    },
    /// Windows Security's App & browser control page (Smart App Control's switch is there).
    OpenAppControl,
    CheckRepo {
        repo: String,
    },
    /// Install, update or reinstall.
    Install {
        repo: String,
    },
    Later {
        repo: String,
        remote: String,
    },
    /// The first step of Play: answers what to ask before the game starts.
    Play {
        repo: String,
    },
    /// A launch preset picked (or none: the current settings), then on to the saves.
    ConfirmPreset {
        repo: String,
        index: Option<usize>,
    },
    StartWithSave {
        repo: String,
        choice: SaveChoice,
    },
    Warm {
        repo: String,
    },
    /// Check the installed build for known problems, fix what can be fixed and verify it.
    Fix {
        repo: String,
    },
    /// The player's opt-in: delete the project's shader cache and check it is empty.
    ClearShaderCache {
        repo: String,
    },
    /// Swap the installed build with the one before the last update.
    Rollback {
        repo: String,
    },
    /// Show the warning before an update (false: from now on, not again).
    SetUpdateWarning {
        show: bool,
    },
    /// Turns the keyboard-as-controller keys on or off (controller_keys.rs).
    SetControllerKeys {
        on: bool,
    },
    /// Gives a controller control another key; `key` None goes back to the layer's own.
    SetControllerKey {
        control: String,
        key: Option<u16>,
    },
    /// Let AI agents help with builds (off by default; turning it on needs the "agent-access" warning first).
    SetSaveProtection {
        enabled: bool,
    },
    SetAgentAccess {
        enabled: bool,
    },
    /// The player accepted one of the responsibility warnings (only the known ids are kept).
    Acknowledge {
        id: String,
    },
    /// The player trusts this project's author: asked once per project, before its first install.
    TrustProject {
        repo: String,
    },
    Uninstall {
        repo: String,
    },
    /// Disk use per project and in total, for the Storage section of Settings.
    StorageScan,
    /// "Get NVIDIA's files": downloads and checks NVIDIA's Streamline files for DLSS (only on the player's press).
    GetNvidiaFiles,
    /// "Get AMD's FSR files": downloads AMD's FidelityFX runtime for FSR (fidelityfx.rs).
    GetAmdFiles,
    /// Sets (or clears, with none) the FSR upscaler DLL the title's FidelityFX path uses.
    SetFsrDll {
        path: Option<String>,
    },
    /// Windows builds on a Mac: the runner, and DLSS through MetalFX (runner.rs).
    SetMacRunner {
        runner: crate::runner::Choice,
    },
    /// Deletes a project's shader cache. Its saves and sources stay.
    ClearCache {
        repo: String,
    },
    /// Deletes the build kept for rollback, if there is one.
    ClearPrevious {
        repo: String,
    },
    /// Empties the graphics drivers' own shader caches (NVIDIA, AMD, Direct3D); returns the bytes freed.
    ClearDriverCache,
    Stop,
    RemoveCustom {
        repo: String,
    },
    AddRepoLink {
        link: String,
    },
    ImportBuildZip {
        path: String,
    },
    DismissImportError,
    /// The player closed the advice after a crash of LinkoArts build.
    DismissCrash,
    /// The Mods tab: the catalogue, what is installed and on, and the Multiplayer panel
    /// (`mods::view`).
    Mods,
    /// Installs or updates a mod (and those it needs) in the background, and turns it on.
    InstallMod {
        id: String,
    },
    /// Turns a mod on (with those it needs) or off (with those that need it).
    SetModEnabled {
        id: String,
        enabled: bool,
    },
    /// Removes a mod from the launcher and from the build.
    RemoveMod {
        id: String,
    },
    /// The Mods page's list from PortWatch with pictures (`again`: read the site now).
    PortwatchMods {
        #[serde(default)]
        again: bool,
    },
    /// Settings: Clearing: the parts of the build's cache and their sizes (`cleanup::view`).
    Cleanup,
    /// Clears one part (`old`, `images`, `dstorage`, `shaders`, `pipelines`, `all`, `logs`).
    ClearPart {
        part: String,
    },
    /// MurCHAT: `connect`, `disconnect`, `nick` (`on`), `invite` (`ids`), `clear_party`.
    Murchat {
        what: String,
        #[serde(default)]
        on: bool,
        #[serde(default)]
        ids: Vec<String>,
    },
    /// Signing in to MurCHAT through the browser (murchat_web.rs): `browser`, `code` (a short
    /// code to type on MurCHAT's page), `cancel`, `sign_out`.
    MurchatWeb {
        what: String,
    },
    /// Kerosene Multi: its switch, the lobby code and the player's name.
    SetMulti {
        enabled: bool,
        lobby_code: String,
        name: String,
    },
    /// The online server the multiplayer joins: `host[:port]` of a LinkoArts server, or empty
    /// for the shared ROCKNITE nodes.
    SetMultiServer {
        server: String,
    },
    /// Starts (or stops) LinkoArts Online's own server on this PC (`host`).
    HostServer {
        on: bool,
        code: String,
        #[serde(default)]
        port: u16,
    },
    /// The host panel: whether this PC's server runs, and who is on it.
    HostStatus,
    /// The servers to pick from at Play when online is on.
    OnlineServers,
    /// Programs our server at `server` would not let in (a trainer, a menu put in by hand).
    ForeignMods {
        server: String,
    },
    /// Puts those aside in `<workspace>\disabled-mods` (back at a start elsewhere).
    PutForeignModsAside {
        server: String,
    },
    /// Makes the RP pack of the server picked in «Where to play?» ready (in the background).
    PreparePack {
        server: String,
    },
    /// How making that pack ready goes.
    PackStatus {
        server: String,
    },
    /// The sidebar's Retry: a pass of making everything ready, at once (ready.rs).
    RetryReady,
    /// Adds a server to the player's list.
    AddOnlineServer {
        name: String,
        address: String,
        #[serde(default)]
        code: String,
    },
    RemoveOnlineServer {
        address: String,
    },
    /// A server's account panel: who the player is there, the balance, the server's greeting
    /// (`refresh`: asked again of the server, in the background).
    OnlineAccount {
        address: String,
        #[serde(default)]
        refresh: bool,
    },
    /// Signs in to a server with a name and a password (`register`: a new account). The
    /// password goes only to that server; it is never kept or logged.
    OnlineSignIn {
        address: String,
        name: String,
        password: String,
        #[serde(default)]
        register: bool,
    },
    /// Forgets the token kept for a server.
    OnlineSignOut {
        address: String,
    },
    /// The Online page: the official server, the account there, the prices, how to play.
    /// `refresh`: ask the server again (its welcome and the balance).
    OnlinePage {
        #[serde(default)]
        refresh: bool,
    },
    /// «Top up»: MurCHAT's window (its shop sells the tokens), or its site without it.
    OnlineTopUp,
    OpenMurchat,
    InstallTools,
    SetGameDir {
        path: String,
    },
    FindGameFiles,
    CancelFindGameFiles,
    SetSettings {
        patch: SettingsPatch,
    },
    SetDefaultGraphics {
        graphics: GraphicsSettings,
    },
    SetProjectGraphics {
        repo: String,
        graphics: Option<GraphicsSettings>,
    },
    /// Keeps the game's own F1 settings for resolution, render scale and upscaler (see launcher.rs).
    SetProjectKeepGameSettings {
        repo: String,
        value: bool,
    },
    SetProjectArgs {
        repo: String,
        value: Option<String>,
    },
    /// The branch a git project is built from; `None` goes back to the feed's branch.
    SetProjectBranch {
        repo: String,
        value: Option<String>,
    },
    SetProjectSwitches {
        repo: String,
        value: Option<String>,
    },
    /// The player pressed Apply on a piece of advice: sets its one switch on the project.
    ApplyAdvice {
        repo: String,
        id: String,
    },
    /// The add-ons the player can turn on for a project, with whether each is on and
    /// whether its patches were made for this project.
    Addons {
        repo: String,
    },
    /// Turns an add-on on or off for a project. Turning on needs `confirmed`.
    AddonSet {
        repo: String,
        id: String,
        on: bool,
        #[serde(default)]
        confirmed: bool,
    },
    SetScriptOption {
        repo: String,
        option: String,
        enabled: bool,
    },
    SetProjectNotes {
        repo: String,
        notes: String,
    },
    SavePreset {
        repo: String,
        name: String,
        include_switches: bool,
    },
    ApplyPreset {
        repo: String,
        name: Option<String>,
    },
    DeletePreset {
        repo: String,
        name: String,
    },
    ImportPresetFile {
        repo: String,
        path: String,
    },
    ImportPresetText {
        repo: String,
        text: String,
    },
    ExportPreset {
        name: String,
        path: String,
    },
    PresetText {
        name: String,
    },
    DetectedPreset {
        repo: String,
    },
    ChooseInstallDir {
        path: String,
    },
    UseDefaultInstallDir,
    /// Settings: Shader cache folder. Each build keeps its own folder inside.
    ChooseCacheDir {
        path: String,
    },
    UseDefaultCacheDir,
    /// Settings: Saves folder, shared by every build.
    ChooseSavesDir {
        path: String,
    },
    UseDefaultSavesDir,
    /// The answer to "move the installed projects?": "move", "keep" or "cancel".
    ConfirmMove {
        answer: String,
    },
    Open {
        what: String,
        repo: Option<String>,
    },
    ExportLog {
        path: String,
        repo: Option<String>,
    },
    CheckUpdate,
    DownloadUpdate,
    RestartToUpdate,
    SavesList {
        repo: String,
    },
    Checkpoint {
        name: String,
        source: String,
    },
    ImportSaveZip {
        path: String,
    },
    ExportSave {
        source: String,
        path: String,
    },
    DeleteSave {
        path: String,
    },
    /// The player agreed to the legal notice.
    AcceptNotice,
    /// The window's language: a tag ("en", "zh-TW", "zh-CN"), or none to follow the system.
    SetLanguage {
        language: Option<String>,
    },
    /// The system's languages in order of preference (the window's `navigator.languages`).
    SetSystemLanguages {
        languages: Vec<String>,
    },
    /// How LinkoArts build is started: DLSS, frame generation and the build's other switches.
    SetLinkoMode {
        mode: linko::Mode,
    },
    /// LinkoArts build's F1 settings for the Mode tab, in `language` (`ru`, `en`): its rows and
    /// what each is set to (`linko_menu::view`).
    LinkoMenu {
        language: String,
    },
    /// Sets one F1 setting in the menu's file (`value` None: back to the build's own).
    SetLinkoMenu {
        var: String,
        value: Option<String>,
    },
    /// Takes every F1 setting back to the build's own.
    ResetLinkoMenu,
    /// RTX 20/30: keeps the MFG Unlocker DLL the player chose (`path`), or (None) removes it.
    SetLinkoMfgUnlocker {
        path: Option<String>,
    },
    /// The kept MFG Unlocker DLL: name, size, SHA-256.
    LinkoMfgStatus,
    /// How the player plays a build on larp, their answer at Play: `controls` and `prompts` in
    /// its F10 menu's own file (`linko_menu::set_larp_input`).
    SetLinkoInput {
        controls: String,
        prompts: String,
    },
    /// The key layout of a build on larp its `controls.ini` names (`classic`, `modern`,
    /// `custom`; null: none named yet).
    LinkoProfile,
    /// Picks a key layout of a build on larp (`classic`, `modern`), as F10 does.
    SetLinkoProfile {
        profile: String,
    },
    /// The Keys page (keymap.rs): the game's controls, the mods' and the build's keys, the nitro.
    Keymap,
    /// The Keys page as it would be with the changes it holds saved; nothing is written.
    KeymapPreview {
        edits: Vec<super::keymap::KeyEdit>,
    },
    /// Saves the Keys page's changes, a copy of `controls.ini` kept first.
    SaveKeys {
        edits: Vec<super::keymap::KeyEdit>,
    },
    /// Puts a kept copy of the key layout back (`controls.*.bak.ini`, by its file's name).
    RestoreKeys {
        name: String,
    },
    /// Opens the other edition of the launcher (the online one from the single-player one, and
    /// back): its program when it was started on this PC, else the page with its download. The
    /// online launcher has none before its first release: then nothing is opened (`soon`).
    OpenOtherEdition,
    /// The player plays online: the online part stays in this single-player launcher until the
    /// online launcher is out (`solo.rs`).
    KeepOnline,
    /// The online launcher: the single-player launcher's save, taken as a checkpoint of its own
    /// ("Single player <when>", `when` the window's local time "2026-12-19 21-32-05"; UTC when
    /// it gives none), never over the saves it has. Returns the checkpoint's name.
    ImportSpSaves {
        #[serde(default)]
        when: Option<String>,
    },
    /// Clears the old shader caches (`storage::clear_stale`): the drivers' files and the caches of
    /// builds no longer played, not written for two weeks. Returns the bytes freed.
    ClearStaleCaches,
    /// Whether the launcher clears them by itself, once a day.
    SetCacheAutoclean {
        on: bool,
    },
    /// F10's settings from a file the player picked (`linko_share`): what it would change, and
    /// with `apply` that written into `settings.ini`.
    /// A ZIP is a whole profile (`linko_profile`): `settings`, `keys` and `saves` say which of its
    /// parts are taken (left out: every part it has).
    LinkoSettingsImport {
        path: String,
        apply: bool,
        #[serde(default)]
        settings: Option<bool>,
        #[serde(default)]
        keys: Option<bool>,
        #[serde(default)]
        saves: Option<bool>,
    },
    /// The launcher's sets apply again over F10's settings an import set (a ready-made set picked).
    ForgetF10Import,
    /// F10's settings into a file at `path`, as F10's own export writes it.
    /// With `profile`, a whole profile instead (`linko_profile`): F10's settings, the game's own
    /// settings file, the key layout and the save, in one ZIP.
    LinkoSettingsExport {
        path: String,
        #[serde(default)]
        profile: bool,
    },
    /// NVIDIA's shader heap for the build (`again`: read it again).
    LinkoNvStatus {
        again: bool,
    },
    /// Sets NVIDIA's shader heap for the build to `mb` (1024 or 2048), or (None) removes it:
    /// Windows asks the player for administrator rights.
    SetLinkoNvHeap {
        mb: Option<u32>,
    },
    /// Raises Windows' GPU timeout to 10 s (Windows asks for administrator rights).
    RaiseLinkoTdr,
    /// Where raising Windows' GPU timeout stands.
    LinkoTdrStatus,
    /// Gives a control of LinkoArts build another key (`key` None: its own again); a control
    /// that had the key takes the old one.
    SetLinkoKey {
        control: String,
        key: Option<u16>,
    },
    /// A whole layout of LinkoArts build's keys (a ready-made one): control id to key; a
    /// control left out keeps the build's own.
    SetLinkoKeys {
        keys: std::collections::BTreeMap<String, u16>,
    },
    /// Which release of LinkoArts build Install and Update take: a tag, or none for the newest.
    SetLinkoVersion {
        tag: Option<String>,
    },
    /// Makes a copy of a listed save (a checkpoint, an earlier save) the one the next Play
    /// continues from. The save played until now stays, as an earlier save.
    UseSave {
        repo: String,
        path: String,
    },
    /// The copies of the game saves the launcher made (save_backups.rs), the newest first.
    SaveBackups,
    /// Puts the saves of a listed copy back, after a copy of what is there now.
    RestoreSaveBackup {
        name: String,
    },
}

#[derive(Deserialize)]
#[serde(tag = "kind", rename_all = "snake_case")]
pub(crate) enum SaveChoice {
    Continue,
    Fresh,
    Copy { path: String },
}

#[derive(Deserialize, Default)]
#[serde(default)]
pub(crate) struct SettingsPatch {
    proxy_url: Option<String>,
    warm_before_play: Option<bool>,
    warm_pipelines: Option<bool>,
    launch_args: Option<String>,
    extra_env: Option<String>,
}

/// What an action may ask of the window itself.
pub(crate) enum Outcome {
    Value(Value),
    /// The update is in place: close so the new version runs.
    Exit,
}

impl App {
    pub(crate) fn act(&mut self, action: Action) -> Result<Outcome, String> {
        let ctx = self.ctx.clone();
        let value = match action {
            Action::Select { repo } => {
                self.saved.selected = repo;
                Value::Null
            }
            Action::RefreshProjects => {
                self.refresh_projects(&ctx);
                Value::Null
            }
            Action::ResetPersonalFps { repo } => {
                self.project(&repo)?;
                self.saved.play_stats.reset_fps(&project_key(&repo));
                Value::Null
            }
            Action::SetIncludeExact60Fps { include } => {
                self.saved.include_exact_60_fps = include;
                Value::Null
            }
            Action::SetGpuFilter { value } => {
                self.saved.gpu_filter = value.min(2);
                Value::Null
            }
            Action::OpenLink { url } => {
                open_link(&url)?;
                Value::Null
            }
            Action::OpenAppControl => {
                crate::platform::open_url(APP_CONTROL_PAGE)?;
                Value::Null
            }
            Action::Report { repo } => {
                // Nothing is sent: the report is text, and the links open GitHub's issue form.
                let p = self.project(&repo)?;
                let (stage, log) = {
                    self.project_job(&repo)
                        .map(|job| {
                            let job = job.lock().unwrap();
                            (job.stage.clone(), job.log.clone())
                        })
                        .unwrap_or_default()
                };
                let system = self.system.lock().unwrap().clone().unwrap_or_default();
                let report = crate::report::make(&crate::report::Facts {
                    project: &p.name,
                    repo: &p.repo,
                    stage: &stage,
                    log: &log,
                    gpus: system.gpus.iter().map(|g| g.name.clone()).collect(),
                    cpu: system.cpu.clone(),
                    ram_gb: system.ram_gb,
                    private: self.private_text(),
                });
                serde_json::to_value(report).map_err(|error| error.to_string())?
            }
            Action::DiagnosticSummary { repo } => {
                // Nothing is probed here: only what the launcher already knows, and the
                // project's last job log (already scrubbed when it was written).
                let p = self.project(&repo)?;
                let system = self.system.lock().unwrap().clone().unwrap_or_default();
                let (_, switches) = self.saved.launch_overrides(&p.repo);
                let text = crate::report::diagnostic_summary(&crate::report::SummaryFacts {
                    launcher_version: env!("CARGO_PKG_VERSION"),
                    project: &p.name,
                    slug: &slug(&p.repo),
                    commit: std::fs::read_to_string(built_file(&p.repo))
                        .ok()
                        .map(|commit| commit.trim().to_string())
                        .filter(|commit| !commit.is_empty()),
                    switches: &switches,
                    gpus: system.gpus.clone(),
                    ram_gb: system.ram_gb,
                    log_tail: crate::job_log::read_tail(
                        &workspace(),
                        &slug(&p.repo),
                        crate::report::SUMMARY_LOOK_LINES,
                    ),
                    private: self.private_text(),
                });
                serde_json::to_value(text).map_err(|error| error.to_string())?
            }
            Action::SetListOptions {
                show_nuked,
                sort,
                tier,
            } => {
                self.saved.show_nuked = show_nuked;
                self.saved.list_sort = sort.min(5);
                self.saved.list_tier = tier.min(2);
                Value::Null
            }
            Action::SetSpec { ram_gb, vram_gb } => {
                // Only plausible amounts are kept; anything else goes back to what the launcher found.
                let keep = |v: Option<f64>| v.filter(|g| g.is_finite() && *g > 0.0 && *g <= 1024.0);
                self.saved.spec_ram_gb = keep(ram_gb);
                self.saved.spec_vram_gb = keep(vram_gb);
                Value::Null
            }
            Action::CheckRepo { repo } => {
                let p = self.project(&repo)?;
                self.check_repo(&ctx, &p);
                Value::Null
            }
            Action::Install { repo } => {
                let p = self.project(&repo)?;
                // A taken-down project is not installed or updated again; its installed copy still plays.
                if p.listing.nuked.is_some() {
                    return Err(msg!(
                        "This project was taken down, so it cannot be installed or updated. An installed copy can still be played."
                    ));
                }
                if self.job.lock().unwrap().running
                    || self
                        .builds
                        .get(&p.repo)
                        .is_some_and(|job| job.lock().unwrap().running)
                {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                // An update resets the project's code, which would drop an add-on's patches
                // while its switches stayed on. Turn the add-ons off first.
                let on = self
                    .saved
                    .project_launch
                    .get(&project_key(&p.repo))
                    .map(|launch| launch.addons.keys().cloned().collect::<Vec<_>>())
                    .unwrap_or_default();
                if !on.is_empty() {
                    let addons = on.join(", ");
                    return Err(msg!(
                        "Turn off {addons} before updating this project: an update resets its code, and the add-on's patches would be lost."
                    ));
                }
                self.start(&ctx, p, Kind::Install);
                Value::Null
            }
            Action::Later { repo, remote } => {
                self.saved.later.retain(|(r, _)| r != &repo);
                self.saved.later.push((repo, remote));
                Value::Null
            }
            Action::Play { repo } => {
                let p = self.project(&repo)?;
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                if super::cleanup::busy() {
                    return Err(msg_str!("Wait until clearing finishes.").into());
                }
                if linko::is(&p.repo) {
                    self.before_linko_play(&ctx)?;
                }
                let launch = self.saved.project_launch.get(&project_key(&p.repo));
                // LinkoArts build has its mode (the Mode tab) in place of launch presets.
                let picker = if linko::is(&p.repo) {
                    None
                } else {
                    PlayPresetPicker::for_project(&p, &self.saved.launch_presets, launch)
                };
                match picker {
                    Some(picker) => json!({ "next": "presets", "choice": picker.describe() }),
                    None => self.continue_play(&p),
                }
            }
            Action::ConfirmPreset { repo, index } => {
                let p = self.project(&repo)?;
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                let launch = self.saved.project_launch.get(&project_key(&p.repo));
                let preset = PlayPresetPicker::for_project(&p, &self.saved.launch_presets, launch)
                    .and_then(|picker| index.and_then(|i| picker.options.into_iter().nth(i)));
                let key = project_key(&p.repo);
                let launch = self.saved.project_launch.entry(key.clone()).or_default();
                if let Some(preset) = preset {
                    presets::apply_to_profile(&mut self.saved.launch_presets, launch, &key, preset)
                        .map_err(|error| msg!("Could not apply the launch preset: {error}"))?;
                }
                launch.preset_choice_confirmed = true;
                self.continue_play(&p)
            }
            Action::StartWithSave { repo, choice } => {
                let p = self.project(&repo)?;
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                // Looked at right now: the drive may have been unplugged since the last check.
                self.files_checked = None;
                self.check_files();
                if !self.files_ok() {
                    if self.unplugged {
                        return Err(msg_str!("The drive with your game files is not connected. Plug it in and press Play again.").into());
                    }
                    return Err(msg_str!("Choose the folder with your game files first.").into());
                }
                let choice = match choice {
                    SaveChoice::Continue => saves::LaunchSave::Continue,
                    SaveChoice::Fresh => saves::LaunchSave::Fresh,
                    SaveChoice::Copy { path } => saves::LaunchSave::Copy(PathBuf::from(path)),
                };
                self.start(&ctx, p, Kind::Play(choice));
                Value::Null
            }
            Action::Warm { repo } => {
                let p = self.project(&repo)?;
                self.start(&ctx, p, Kind::Warm);
                Value::Null
            }
            Action::Rollback { repo } => {
                let p = self.project(&repo)?;
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                let kept = if linko::is(&p.repo) {
                    linko::previous_tag()
                } else {
                    previous::previous_commit(&previous_dir(&p.repo))
                };
                if kept.is_none() {
                    return Err(msg_str!(
                        "There is no previous build to restore for this project."
                    )
                    .into());
                }
                self.start(&ctx, p, Kind::Rollback);
                Value::Null
            }
            Action::SetUpdateWarning { show } => {
                self.saved.skip_update_warning = !show;
                Value::Null
            }
            Action::SetControllerKeys { on } => {
                self.saved.controller_keys_on = on;
                crate::controller_keys::configure(on, &self.saved.controller_key_bindings);
                Value::Null
            }
            Action::SetControllerKey { control, key } => {
                if crate::controller_keys::control(&control).is_none() {
                    return Err(format!("There is no controller control {control}."));
                }
                match key {
                    Some(key) => {
                        crate::controller_keys::check_key(
                            &self.saved.controller_key_bindings,
                            &control,
                            key,
                        )?;
                        self.saved.controller_key_bindings.insert(control, key);
                    }
                    None => {
                        self.saved.controller_key_bindings.remove(&control);
                    }
                }
                crate::controller_keys::configure(
                    self.saved.controller_keys_on,
                    &self.saved.controller_key_bindings,
                );
                Value::Null
            }
            Action::SetSaveProtection { enabled } => {
                self.saved.save_protection = enabled;
                Value::Null
            }
            Action::SetAgentAccess { enabled } => {
                self.saved.agent_access = enabled;
                Value::Null
            }
            Action::Acknowledge { id } => {
                let id = known_responsibility(&id).ok_or_else(|| msg!("Unknown warning: {id}"))?;
                if !self.saved.acknowledged.iter().any(|a| a == id) {
                    self.saved.acknowledged.push(id.to_string());
                }
                Value::Null
            }
            Action::TrustProject { repo } => {
                let p = self.project(&repo)?;
                if !self.saved.trusted.contains(&p.repo) {
                    self.saved.trusted.push(p.repo);
                }
                Value::Null
            }
            Action::Fix { repo } => {
                let p = self.project(&repo)?;
                self.start(&ctx, p, Kind::Fix);
                Value::Null
            }
            Action::ClearShaderCache { repo } => {
                let p = self.project(&repo)?;
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                self.start(&ctx, p, Kind::ClearCache);
                Value::Null
            }
            Action::Uninstall { repo } => {
                let p = self.project(&repo)?;
                self.start(&ctx, p, Kind::Uninstall);
                Value::Null
            }
            Action::StorageScan => {
                let ws = workspace();
                let projects = self.all_projects();
                let slugs: Vec<String> = projects.iter().map(|p| slug(&p.repo)).collect();
                let mut view = crate::storage::scan(&ws, &cache_root(), &slugs);
                for (row, p) in view.projects.iter_mut().zip(&projects) {
                    row.repo = p.repo.clone();
                    row.label = p.name.clone();
                    // LinkoArts build keeps its cache and saves where its own scripts do, outside
                    // the launcher's folder: they are sized there and added to the total.
                    if linko::is(&p.repo) {
                        row.cache = crate::storage::dir_size(&project_cache(&p.repo));
                        // With online's and RP's data folders (linko::mode_data).
                        row.saves = [None, Some(accounts::ONLINE_SAVES), Some(accounts::RP_SAVES)]
                            .into_iter()
                            .map(|profile| crate::storage::dir_size(&linko::mode_data(profile)))
                            .sum();
                        view.total_bytes += row.cache + row.saves;
                    }
                }
                view.free_bytes = free_bytes(&ws);
                view.driver_cache_bytes = crate::storage::driver_cache_dirs()
                    .iter()
                    .map(|dir| crate::storage::dir_size(dir))
                    .sum();
                let (driver, builds) = App::stale_caches();
                view.stale_driver_bytes = driver.iter().map(|(_, size)| size).sum();
                view.stale_builds_bytes = builds.iter().map(|(_, size)| size).sum();
                view.stale_builds = builds
                    .iter()
                    .filter_map(|(dir, _)| Some(dir.file_name()?.to_string_lossy().into_owned()))
                    .collect();
                view.autoclean = !self.saved.keep_old_caches;
                view.page_file_bytes = crate::storage::page_file_bytes();
                serde_json::to_value(view).map_err(|error| error.to_string())?
            }
            Action::ClearCache { repo } => {
                let p = self.project(&repo)?;
                self.clear_folder(&p, "cache")?;
                Value::Null
            }
            Action::GetNvidiaFiles => {
                crate::streamline::start(&self.streamline, &ctx, linko::nvidia_dir());
                Value::Null
            }
            Action::GetAmdFiles => {
                crate::fidelityfx::start(&self.fidelityfx, &ctx, linko::amd_dir());
                Value::Null
            }
            Action::SetFsrDll { path } => {
                let path = path.map(|p| p.trim().to_string()).filter(|p| !p.is_empty());
                if let Some(path) = &path {
                    let file = std::path::Path::new(path);
                    if !file.is_file() {
                        return Err(msg!("The upscaler DLL {path} is not a file."));
                    }
                    if !file
                        .extension()
                        .is_some_and(|ext| ext.eq_ignore_ascii_case("dll"))
                    {
                        return Err(msg_str!("The upscaler must be a .dll file.").into());
                    }
                }
                self.saved.fsr_dll = path;
                Value::Null
            }
            Action::SetMacRunner { runner } => {
                self.saved.mac_runner = runner;
                crate::runner::apply(&self.saved.mac_runner);
                Value::Null
            }
            Action::ClearDriverCache => {
                // The game holds the driver's cache files while it runs: not while it plays.
                if self.job.lock().unwrap().running {
                    return Err(msg_str!(
                        "Close the game first: it uses the driver's shader cache."
                    )
                    .into());
                }
                serde_json::to_value(crate::storage::clear_driver_caches())
                    .map_err(|error| error.to_string())?
            }
            Action::ClearPrevious { repo } => {
                let p = self.project(&repo)?;
                self.clear_folder(&p, "previous")?;
                Value::Null
            }
            Action::Stop => {
                self.stop_job();
                Value::Null
            }
            Action::RemoveCustom { repo } => {
                if self
                    .builds
                    .get(&repo)
                    .is_some_and(|job| job.lock().unwrap().running)
                {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                self.builds.0.remove(&ProjectBuilds::key(&repo));
                self.saved.custom.retain(|q| q.repo != repo);
                if self.saved.selected.as_deref() == Some(repo.as_str()) {
                    self.saved.selected = None;
                }
                Value::Null
            }
            Action::AddRepoLink { link } => {
                let repo = parse_git_repo(&link).ok_or(msg_str!(
                    "Enter an HTTPS, HTTP, SSH or Git clone link without a password in it."
                ))?;
                // LinkoArts: a link to this launcher's own build (its repository, or a release
                // page of it such as .../releases/tag/v0.12) is not another build. Added, it
                // stood in the list a second time and installed the newest release all the same
                // (a tester's report of 2026-12-01).
                if linko::is(&repo) {
                    return Err(msg_str!(
                        "That link is LinkoArts build itself, and it is already in the list. The launcher installs its newest release; an older one cannot be chosen by a link."
                    )
                    .into());
                }
                self.add_custom(repo.clone());
                json!(repo)
            }
            Action::ImportBuildZip { path } => {
                self.import_build_zip(&ctx, PathBuf::from(path));
                Value::Null
            }
            Action::DismissImportError => {
                self.job.lock().unwrap().import_error = None;
                Value::Null
            }
            Action::DismissCrash => {
                self.job.lock().unwrap().crash = None;
                Value::Null
            }
            Action::Mods => super::mods::view(),
            Action::PortwatchMods { again } => super::portwatch::view(again),
            Action::InstallMod { id } => {
                super::mods::install(&id)?;
                super::mods::view()
            }
            Action::SetModEnabled { id, enabled } => {
                super::mods::set_enabled(&id, enabled)?;
                // The player's own choice: a mod turned off is not turned on again by itself.
                super::mods::note_player_choice(&id, enabled);
                if id == "vicemon" && enabled {
                    super::vicemon_guard::note_turned_on();
                }
                super::mods::view()
            }
            Action::RemoveMod { id } => {
                if self.job.lock().unwrap().running {
                    return Err(msg_str!("Close the game first.").into());
                }
                super::mods::remove(&id)?;
                super::mods::note_player_choice(&id, false);
                super::mods::view()
            }
            Action::SetMulti {
                enabled,
                lobby_code,
                name,
            } => {
                super::mods::set_multi(enabled, &lobby_code, &name)?;
                super::mods::view()
            }
            Action::SetMultiServer { server } => {
                super::mods::set_multi_server(&server)?;
                super::mods::view()
            }
            Action::HostServer { on, code, port } => {
                super::host::set(on, &code, port)?;
                super::host::view()
            }
            Action::HostStatus => super::host::view(),
            Action::OnlineServers => super::host::servers(),
            Action::ForeignMods { server } => {
                json!({ "files": super::mods::foreign_files(&server) })
            }
            Action::PutForeignModsAside { server } => {
                json!({ "moved": super::mods::put_foreign_aside(&server)? })
            }
            Action::PreparePack { server } => super::rp_pack::prepare(&server)?,
            Action::PackStatus { server } => super::rp_pack::status(&server),
            Action::RetryReady => {
                REPAIR_ASKED.store(true, std::sync::atomic::Ordering::Relaxed);
                super::ready::retry();
                Value::Null
            }
            Action::AddOnlineServer {
                name,
                address,
                code,
            } => {
                super::host::add(&name, &address, &code)?;
                super::host::servers()
            }
            Action::RemoveOnlineServer { address } => {
                super::host::remove(&address)?;
                super::host::servers()
            }
            Action::OnlineAccount { address, refresh } => {
                super::accounts::account(&address, refresh)?
            }
            Action::OnlineSignIn {
                address,
                name,
                password,
                register,
            } => super::accounts::sign_in(&address, &name, &password, register)?,
            Action::OnlineSignOut { address } => super::accounts::sign_out(&address)?,
            Action::OnlinePage { refresh } => super::online::view(refresh),
            Action::OnlineTopUp => super::online::top_up()?,
            Action::OpenMurchat => super::online::open_murchat()?,
            Action::Murchat { what, on, ids } => {
                super::murchat::act(&what, on, &ids)?;
                super::mods::view()
            }
            Action::MurchatWeb { what } => {
                let ctx = self.ctx.clone();
                let changed = move || ctx.request_repaint();
                match what.as_str() {
                    "browser" => super::murchat_web::begin_browser(changed)?,
                    "code" => super::murchat_web::begin_code(changed)?,
                    "cancel" => super::murchat_web::cancel(),
                    "sign_out" => super::murchat_web::sign_out(),
                    _ => return Err(format!("{what} is not a step of the browser's sign-in")),
                }
                super::mods::view()
            }
            Action::Cleanup => super::cleanup::view(),
            Action::ClearPart { part } => {
                if self.job_running().0 {
                    return Err(msg_str!("Close the game first.").into());
                }
                super::cleanup::clear(&part)?;
                super::cleanup::view()
            }
            Action::InstallTools => {
                self.start_tools(&ctx);
                Value::Null
            }
            Action::SetGameDir { path } => {
                self.saved.game_dir = path;
                self.files.clear();
                Value::Null
            }
            Action::FindGameFiles => {
                self.start_find(&ctx);
                Value::Null
            }
            Action::CancelFindGameFiles => {
                super::cancel_find();
                Value::Null
            }
            Action::SetSettings { patch } => {
                if let Some(value) = patch.proxy_url {
                    let value = value.trim();
                    if !value.is_empty() && !crate::proxy::valid(value) {
                        return Err(msg_str!("Enter an HTTP proxy URL with a host and port, such as http://127.0.0.1:7890, without credentials.").into());
                    }
                    self.saved.proxy_url = value.to_string();
                }
                if let Some(v) = patch.warm_before_play {
                    self.saved.warm_before_play = v;
                }
                if let Some(v) = patch.warm_pipelines {
                    self.saved.warm_pipelines = v;
                }
                if let Some(v) = patch.launch_args {
                    self.saved.launch_args = v;
                }
                if let Some(v) = patch.extra_env {
                    self.saved.extra_env = v;
                }
                Value::Null
            }
            Action::SetDefaultGraphics { graphics } => {
                self.saved.set_default_graphics(graphics);
                Value::Null
            }
            Action::SetProjectGraphics { repo, graphics } => {
                self.launch_mut(&repo).graphics = graphics;
                self.tidy_launch(&repo);
                Value::Null
            }
            Action::SetProjectBranch { repo, value } => {
                let value = value.map(|v| v.trim().to_owned()).filter(|v| !v.is_empty());
                if let Some(branch) = &value {
                    if !crate::launcher::valid_branch(branch) {
                        return Err(msg_str!("That is not a branch name.").into());
                    }
                }
                self.saved.branches.retain(|(saved, _)| {
                    crate::launcher::project_key(saved) != crate::launcher::project_key(&repo)
                });
                if let Some(branch) = value {
                    self.saved.branches.push((repo, branch));
                }
                Value::Null
            }
            Action::SetProjectKeepGameSettings { repo, value } => {
                self.launch_mut(&repo).keep_game_settings = value;
                self.tidy_launch(&repo);
                Value::Null
            }
            Action::SetProjectArgs { repo, value } => {
                self.launch_mut(&repo).args = value;
                self.tidy_launch(&repo);
                Value::Null
            }
            Action::ApplyAdvice { repo, id } => {
                self.apply_advice(&repo, &id)?;
                Value::Null
            }
            Action::SetProjectSwitches { repo, value } => {
                let launch = self.launch_mut(&repo);
                if value.is_none() {
                    launch.script_options = None;
                }
                launch.switches = value;
                self.tidy_launch(&repo);
                Value::Null
            }
            Action::Addons { repo } => json!(self.addons_for(&repo)?),
            Action::AddonSet {
                repo,
                id,
                on,
                confirmed,
            } => {
                self.set_addon(&repo, &id, on, confirmed)?;
                Value::Null
            }
            Action::SetScriptOption {
                repo,
                option,
                enabled,
            } => {
                use script_preset::{set_enabled, HOOKS, PROBE_RAYS, RAY_TRACING};
                let global = self.saved.extra_env.clone();
                let launch = self.launch_mut(&repo);
                let options = launch.script_options.unwrap_or_default();
                let mut switches = launch.switches.clone().unwrap_or(global);
                match option.as_str() {
                    "ray_tracing" => {
                        set_enabled(&mut switches, RAY_TRACING, enabled);
                        if enabled && options.probe_rays {
                            set_enabled(&mut switches, PROBE_RAYS, false);
                        }
                    }
                    "probe_rays" => set_enabled(&mut switches, PROBE_RAYS, enabled),
                    "hooks" => set_enabled(&mut switches, HOOKS, enabled),
                    _ => return Err(msg!("Unknown switch {option}.")),
                }
                launch.switches = Some(switches);
                Value::Null
            }
            Action::SetProjectNotes { repo, notes } => {
                self.launch_mut(&repo).notes = notes;
                self.tidy_launch(&repo);
                Value::Null
            }
            Action::SavePreset {
                repo,
                name,
                include_switches,
            } => {
                let p = self.project(&repo)?;
                let standalone = p.runs_standalone();
                let key = project_key(&repo);
                let (global_args, global_switches) =
                    (self.saved.launch_args.clone(), self.saved.extra_env.clone());
                let launch = self.saved.project_launch.get(&key);
                let inherited_args = if standalone {
                    String::new()
                } else {
                    global_args
                };
                let include_switches = include_switches && !standalone;
                let preset = LaunchPreset {
                    name: name.trim().to_owned(),
                    args: launch
                        .and_then(|l| l.args.clone())
                        .unwrap_or(inherited_args),
                    switches: include_switches.then(|| {
                        launch
                            .and_then(|l| l.switches.clone())
                            .unwrap_or(global_switches)
                    }),
                    script_options: if include_switches {
                        launch.and_then(|l| l.script_options)
                    } else {
                        None
                    },
                    projects: vec![key],
                    repo_script: None,
                };
                let index = presets::store(&mut self.saved.launch_presets, preset)?;
                json!(self.saved.launch_presets[index].name)
            }
            Action::ApplyPreset { repo, name } => {
                let p = self.project(&repo)?;
                let preset = match name {
                    Some(name) => self
                        .saved
                        .launch_presets
                        .iter()
                        .find(|x| x.name == name)
                        .cloned(),
                    None => presets::detected_preset(&p),
                }
                .ok_or(msg_str!("That preset is gone."))?;
                let key = project_key(&repo);
                let launch = self.saved.project_launch.entry(key.clone()).or_default();
                let applied = presets::apply_to_profile(
                    &mut self.saved.launch_presets,
                    launch,
                    &key,
                    preset,
                )?;
                json!(applied)
            }
            Action::DeletePreset { repo, name } => {
                self.saved
                    .launch_presets
                    .retain(|preset| preset.name != name);
                if let Some(launch) = self.saved.project_launch.get_mut(&project_key(&repo)) {
                    if launch.selected_preset.as_deref() == Some(&name) {
                        launch.selected_preset = None;
                    }
                }
                Value::Null
            }
            Action::ImportPresetFile { repo, path } => {
                let imported = presets::import_file(Path::new(&path));
                json!(self.accept_import(&repo, imported)?)
            }
            Action::ImportPresetText { repo, text } => {
                let imported = presets::decode(&text);
                json!(self.accept_import(&repo, imported)?)
            }
            Action::ExportPreset { name, path } => {
                let preset = self
                    .saved
                    .launch_presets
                    .iter()
                    .find(|p| p.name == name)
                    .ok_or(msg_str!("That preset is gone."))?;
                let json = presets::encode(preset)?;
                std::fs::write(&path, json)
                    .map_err(|error| msg!("Could not export the preset: {error}"))?;
                Value::Null
            }
            Action::PresetText { name } => {
                let preset = self
                    .saved
                    .launch_presets
                    .iter()
                    .find(|p| p.name == name)
                    .ok_or(msg_str!("That preset is gone."))?;
                json!(presets::encode(preset)?)
            }
            Action::DetectedPreset { repo } => {
                let p = self.project(&repo)?;
                let key = project_key(&repo);
                let detected = (!p.runs_standalone())
                    .then(|| presets::detected_preset(&p))
                    .flatten()
                    .filter(|candidate| {
                        !self.saved.launch_presets.iter().any(|saved| {
                            saved.repo_script == candidate.repo_script
                                && saved.projects.contains(&key)
                        })
                    });
                json!(detected.map(|d| d.name))
            }
            Action::ChooseInstallDir { path } => {
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                self.choose_install_dir(PathBuf::from(path).join(brand::FOLDER));
                Value::Null
            }
            Action::UseDefaultInstallDir => {
                self.choose_install_dir(default_workspace());
                Value::Null
            }
            Action::ChooseCacheDir { path } => {
                refuse_while_job(self.job_running().0)?;
                // The shaders built so far go to the new place with it.
                let old = project_cache(linko::REPO);
                self.saved.cache_dir = path.trim().to_string();
                set_cache_dir(&self.saved.cache_dir);
                self.start_cache_move(&ctx, old, project_cache(linko::REPO));
                Value::Null
            }
            Action::UseDefaultCacheDir => {
                refuse_while_job(self.job_running().0)?;
                let old = project_cache(linko::REPO);
                self.saved.cache_dir.clear();
                set_cache_dir("");
                self.start_cache_move(&ctx, old, project_cache(linko::REPO));
                Value::Null
            }
            Action::OpenOtherEdition => match brand::other_edition() {
                Some(exe) => {
                    let mut command = std::process::Command::new(&exe);
                    if let Some(folder) = exe.parent() {
                        command.current_dir(folder);
                    }
                    command
                        .spawn()
                        .map_err(|error| format!("{}: {error}", exe.display()))?;
                    json!({ "opened": "program" })
                }
                None if brand::SP => match crate::updater::online_release() {
                    // Its exe straight away (the owner's word of 22 Dec 2026), from L/A Port's
                    // newest launcher-online release; the window says where to put it.
                    Some(tag) => {
                        crate::platform::open_url(&crate::updater::online_download(&tag))?;
                        json!({ "opened": "page" })
                    }
                    None => json!({ "opened": "soon" }),
                },
                None => {
                    crate::platform::open_url(brand::RELEASES_PAGE)?;
                    json!({ "opened": "page" })
                }
            },
            Action::KeepOnline => {
                super::solo::keep()?;
                Value::Null
            }
            Action::ImportSpSaves { when } => {
                refuse_while_job(self.job_running().0)?;
                let source = linko::sp_save_folder().ok_or(msg_str!(
                    "The single-player launcher has no saves on this PC."
                ))?;
                let secs = std::time::SystemTime::now()
                    .duration_since(std::time::UNIX_EPOCH)
                    .map(|d| d.as_secs())
                    .unwrap_or(0);
                // The window's local time, else "2026-12-19T21:05:07Z" -> "2026-12-19 21-05-07" (UTC).
                let when = when
                    .filter(|w| {
                        (1..=19).contains(&w.len())
                            && w.bytes()
                                .all(|b| b.is_ascii_digit() || b == b'-' || b == b' ')
                    })
                    .unwrap_or_else(|| {
                        super::murchat::iso_time(secs)
                            .trim_end_matches('Z')
                            .replace('T', " ")
                            .replace(':', "-")
                    });
                let name = format!("Single player {when}");
                let root = workspace().join("checkpoints");
                saves::checkpoint(&root, &name, &source)
                    .map_err(|error| msg!("Could not import the save: {error}"))?;
                json!(name)
            }
            Action::ClearStaleCaches => {
                // The game holds its own caches' files while it runs; the old ones are not its,
                // but nothing is deleted under a job.
                refuse_while_job(self.job_running().0)?;
                let (driver, builds) = App::stale_caches();
                *STALE_OFFER.lock().unwrap() = None;
                json!(crate::storage::clear_stale(&driver, &builds))
            }
            Action::SetCacheAutoclean { on } => {
                self.saved.keep_old_caches = !on;
                Value::Null
            }
            Action::ChooseSavesDir { path } => {
                refuse_while_job(self.job_running().0)?;
                self.saved.saves_dir = path.trim().to_string();
                set_saves_dir(&self.saved.saves_dir);
                Value::Null
            }
            Action::UseDefaultSavesDir => {
                refuse_while_job(self.job_running().0)?;
                self.saved.saves_dir.clear();
                set_saves_dir("");
                Value::Null
            }
            Action::ConfirmMove { answer } => {
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                if let Some((old, new)) = self.pending_move.take() {
                    match answer.as_str() {
                        "move" => {
                            self.apply_install_dir(&new);
                            self.start_move(&ctx, old, new);
                        }
                        "keep" => self.apply_install_dir(&new),
                        _ => {}
                    }
                }
                Value::Null
            }
            Action::Open { what, repo } => {
                let path = match (what.as_str(), repo.as_deref()) {
                    ("project_folder", Some(repo)) => {
                        let p = self.project(repo)?;
                        p.local_exe
                            .as_deref()
                            .and_then(|exe| Path::new(exe).parent())
                            .map_or_else(|| repo_dir(&p.repo), Path::to_path_buf)
                    }
                    ("backgrounds", _) => crate::backgrounds::folder(),
                    ("workspace", _) => workspace(),
                    ("cache", _) => project_cache(linko::REPO),
                    ("saves", _) => project_data(linko::REPO),
                    ("update", _) => match &self.updater.state {
                        updater::State::Downloaded(update) => update
                            .path
                            .parent()
                            .map(Path::to_path_buf)
                            .ok_or(msg_str!("No update folder."))?,
                        _ => return Err(msg_str!("No update has been downloaded.").into()),
                    },
                    _ => return Err(msg!("Nothing to open for {what}.")),
                };
                let _ = std::fs::create_dir_all(&path);
                // A build's folder opens with its program selected where the
                // system can (Finder); everything else opens the folder itself.
                match repo.as_deref().and_then(|repo| self.project(repo).ok()) {
                    Some(p) if what == "project_folder" => match p.local_exe.as_deref() {
                        Some(exe) if Path::new(exe).is_file() => reveal(Path::new(exe))?,
                        _ => open_folder(&path)?,
                    },
                    _ => open_folder(&path)?,
                }
                Value::Null
            }
            Action::ExportLog { path, repo } => {
                std::fs::write(&path, self.whole_log(repo.as_deref()))
                    .map_err(|error| msg!("Could not export the log: {error}"))?;
                Value::Null
            }
            Action::CheckUpdate => {
                self.updater.check(&ctx);
                Value::Null
            }
            Action::DownloadUpdate => {
                self.updater.download(&ctx);
                Value::Null
            }
            Action::RestartToUpdate => {
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish first.").into());
                }
                let updater::State::Downloaded(update) = &self.updater.state else {
                    return Err(msg_str!("No update is ready.").into());
                };
                match updater::restart_with(update) {
                    Ok(()) => return Ok(Outcome::Exit),
                    Err(error) => {
                        self.updater.restart_error = Some(error.clone());
                        return Err(error);
                    }
                }
            }
            Action::SavesList { repo } => {
                let p = self.project(&repo)?;
                saves_list(&p)
            }
            Action::Checkpoint { name, source } => {
                let root = workspace().join("checkpoints");
                saves::checkpoint(&root, &name, Path::new(&source))
                    .map_err(|error| msg!("Could not save the checkpoint: {error}"))?;
                Value::Null
            }
            Action::ImportSaveZip { path } => {
                let root = workspace().join("checkpoints");
                let (name, _) = save_zip::import(&root, Path::new(&path))
                    .map_err(|error| msg!("Could not import the save: {error}"))?;
                json!(name)
            }
            Action::ExportSave { source, path } => {
                let destination = PathBuf::from(path);
                let destination = if destination.extension().is_none() {
                    destination.with_extension("zip")
                } else {
                    destination
                };
                save_zip::export(Path::new(&source), &destination)
                    .map_err(|error| msg!("Could not export the save: {error}"))?;
                json!(destination.display().to_string())
            }
            Action::AcceptNotice => {
                self.saved.notice_accepted = NOTICE_VERSION;
                Value::Null
            }
            Action::SetLanguage { language } => {
                if let Some(tag) = &language {
                    let locale = crate::i18n::Locale::from_tag(tag)
                        .ok_or_else(|| msg!("Unknown language: {tag}"))?;
                    self.saved.language = Some(locale.tag().to_owned());
                } else {
                    self.saved.language = None;
                }
                self.apply_language();
                Value::Null
            }
            Action::SetLinkoMode { mode } => {
                self.saved.linko_mode = mode.checked();
                Value::Null
            }
            Action::LinkoMenu { language } => {
                let hardware = self.hardware();
                let card = linko::Card {
                    nvidia: hardware
                        .gpus
                        .iter()
                        .any(|(vendor, _)| *vendor == Some("nvidia")),
                    vendor: linko::card_vendor(hardware.gpus.iter().map(|(vendor, _)| *vendor)),
                    vram_gb: hardware.vram_gb,
                };
                let (_, extra) = self.saved.launch_overrides(linko::REPO);
                super::linko_menu::view(&language, &self.saved.linko_mode.checked(), &card, &extra)
            }
            Action::SetLinkoMenu { var, value } => {
                refuse_while_playing(self.game_running() && !super::f10_sync::live())?;
                super::linko_menu::set(&var, value.as_deref())?;
                Value::Null
            }
            Action::SetLinkoMfgUnlocker { path } => {
                super::linko::set_mfg_unlocker(path.as_deref().map(Path::new))?;
                super::linko::mfg_status()
            }
            Action::LinkoMfgStatus => super::linko::mfg_status(),
            Action::SetLinkoInput { controls, prompts } => {
                refuse_while_playing(self.game_running() && !super::f10_sync::live())?;
                super::linko_menu::set_larp_input(&controls, &prompts)?;
                Value::Null
            }
            Action::LinkoProfile => json!({ "profile": super::linko_menu::larp_profile() }),
            Action::SetLinkoProfile { profile } => {
                refuse_while_playing(self.game_running() && !super::f10_sync::live())?;
                super::linko_menu::set_larp_profile(&profile)?;
                json!({ "profile": super::linko_menu::larp_profile() })
            }
            Action::Keymap => super::keymap::view(),
            Action::KeymapPreview { edits } => super::keymap::preview(&edits)?,
            Action::SaveKeys { edits } => {
                refuse_while_playing(self.game_running() && !super::f10_sync::live())?;
                super::keymap::save(&edits)?
            }
            Action::RestoreKeys { name } => {
                refuse_while_playing(self.game_running() && !super::f10_sync::live())?;
                super::keymap::restore(&name)?
            }
            Action::ResetLinkoMenu => {
                refuse_while_playing(self.game_running() && !super::f10_sync::live())?;
                super::linko_menu::reset()?;
                Value::Null
            }
            Action::LinkoSettingsImport {
                path,
                apply,
                settings,
                keys,
                saves,
            } => {
                let rows = super::linko_menu::larp_rows_with_values().ok_or("not_larp")?;
                // A whole profile (a ZIP): the parts the player ticked of those it has.
                let file = Path::new(&path);
                let profile = if super::linko_profile::is_profile(file) {
                    Some(super::linko_profile::read(file)?)
                } else {
                    None
                };
                let take = profile.as_ref().map(|p| super::linko_profile::Parts {
                    settings: p.parts.settings && settings.unwrap_or(true),
                    keys: p.parts.keys && keys.unwrap_or(true),
                    saves: p.parts.saves && saves.unwrap_or(true),
                });
                let text = match (&profile, take) {
                    (Some(p), Some(take)) => super::linko_profile::sections(
                        p.f10.as_deref().unwrap_or("[larp-settings]\nversion = 1\n"),
                        take.settings,
                        take.keys,
                    ),
                    _ => super::linko_share::read_file(file)?,
                };
                let read = |p: PathBuf| std::fs::read_to_string(p).unwrap_or_default();
                let (_, extra) = self.saved.launch_overrides(linko::REPO);
                let mut fixed_vars = linko::player_vars(&extra);
                // The launcher's own: the MFG Unlocker chosen in Settings.
                if linko::mfg_unlocker().is_some() {
                    fixed_vars.push("LARP_MFG_UNLOCKER".to_owned());
                }
                let now = super::linko_share::Now {
                    settings: super::linko_menu::ini_values(&read(linko::larp_settings_file())),
                    menu: super::linko_menu::menu_style_values(
                        &read(linko::larp_menu_style_file()),
                    ),
                    controls: read(linko::larp_controls_file()),
                    fixed_vars,
                };
                let mut plan = super::linko_share::plan_with(&text, &rows, &now)?;
                plan.playing = self.game_running();
                if apply {
                    // While the game plays: a build that reads F10's files again takes the import
                    // (what it takes only at its next start, the window said); an older one would
                    // write over it. Any other job (an install, the shaders) is waited for.
                    if plan.playing {
                        refuse_while_playing(!super::f10_sync::live())?;
                    } else {
                        refuse_while_job(self.job_running().0)?;
                    }
                    super::linko_share::apply(&plan, &text)?;
                }
                let mut out = serde_json::to_value(&plan).map_err(|e| e.to_string())?;
                if let (Some(p), Some(take)) = (&profile, take) {
                    let title = p.title.as_deref().filter(|_| take.settings);
                    let mut checkpoint = None;
                    if apply {
                        // The game's own settings: it writes them itself when it closes.
                        if let Some(title) = title {
                            refuse_while_playing(plan.playing)?;
                            let stamp = std::time::SystemTime::now()
                                .duration_since(std::time::UNIX_EPOCH)
                                .map_or(0, |d| d.as_secs());
                            let folders: Vec<PathBuf> =
                                linko::save_places().into_iter().map(|(_, f)| f).collect();
                            super::linko_profile::put_title(&folders, title, stamp)?;
                        }
                        if take.saves {
                            let root = workspace().join("checkpoints");
                            let (name, _) = save_zip::import(&root, file)
                                .map_err(|error| msg!("Could not import the save: {error}"))?;
                            checkpoint = Some(name);
                        }
                    }
                    out["profile"] = json!({
                        "has": p.parts,
                        "take": take,
                        "title": title.is_some(),
                        "checkpoint": checkpoint,
                    });
                }
                out
            }
            Action::ForgetF10Import => {
                super::linko_menu::forget_import();
                Value::Null
            }
            Action::LinkoSettingsExport { path, profile } => {
                let rows = super::linko_menu::larp_rows_with_values().ok_or("not_larp")?;
                let read = |p: PathBuf| std::fs::read_to_string(p).unwrap_or_default();
                let current = super::linko_menu::ini_values(&read(linko::larp_settings_file()));
                let menu =
                    super::linko_menu::menu_style_values(&read(linko::larp_menu_style_file()));
                let controls = read(linko::larp_controls_file());
                let system = crate::system::known_or_detect();
                let pc = super::linko_share::pc_line(&system, linko::installed_tag().as_deref());
                let text = super::linko_share::export(&rows, &current, &menu, &controls, &pc);
                if profile {
                    let data = linko::larp_data_dir();
                    let saves = data.join("7952987A").join("saves");
                    let build = linko::installed_tag().unwrap_or_default();
                    let have = super::linko_profile::export(
                        Path::new(&path),
                        super::linko_profile::Parts {
                            settings: true,
                            keys: true,
                            saves: true,
                        },
                        &super::linko_profile::Source {
                            f10: &text,
                            title: super::linko_profile::title_of(&data),
                            saves: Some(&saves),
                            build: &build,
                            pc: &pc,
                        },
                    )?;
                    json!({ "parts": have })
                } else {
                    std::fs::write(&path, text.replace('\n', "\r\n"))
                        .map_err(|e| format!("cannot write {path}: {e}"))?;
                    Value::Null
                }
            }
            Action::LinkoNvStatus { again } => super::linko_menu::nv_status(again),
            Action::SetLinkoNvHeap { mb } => {
                refuse_while_job(self.job_running().0)?;
                super::linko_menu::nv_change(mb)?;
                Value::Null
            }
            Action::RaiseLinkoTdr => {
                super::linko_menu::tdr_raise()?;
                Value::Null
            }
            Action::LinkoTdrStatus => super::linko_menu::tdr_status(),
            Action::SetLinkoKey { control, key } => {
                let mut keys = self.saved.linko_keys.clone();
                crate::controller_keys::set_linko_key(&mut keys, &control, key)?;
                self.saved.linko_keys = keys;
                crate::controller_keys::configure_linko(
                    &self.saved.linko_keys,
                    &linko::runner_file_name(),
                );
                Value::Null
            }
            Action::SetLinkoKeys { keys } => {
                self.saved.linko_keys = crate::controller_keys::linko_layout(&keys)?;
                crate::controller_keys::configure_linko(
                    &self.saved.linko_keys,
                    &linko::runner_file_name(),
                );
                Value::Null
            }
            Action::SetLinkoVersion { tag } => {
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                linko::set_wanted(tag.as_deref())?;
                // The list shows the chosen release as the one to install: looked at anew.
                let p = self.project(linko::REPO)?;
                self.check_repo(&ctx, &p);
                Value::Null
            }
            Action::UseSave { repo, path } => {
                let p = self.project(&repo)?;
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                // Only a save the list offers: never a folder named by the window alone.
                let listed = saves_list(&p);
                let offered = ["this_build", "other_builds", "favorites"]
                    .iter()
                    .filter_map(|group| listed[*group].as_array())
                    .flatten()
                    .any(|option| option["path"].as_str() == Some(path.as_str()));
                if !offered {
                    return Err(msg_str!("That save is no longer in the list.").into());
                }
                let root = project_data(&p.repo);
                let before = saves::active_data(&root).unwrap_or_else(|_| root.clone());
                let data = saves::prepare(&root, &saves::LaunchSave::Copy(PathBuf::from(path)))
                    .map_err(|error| msg!("Could not make that save the current one: {error}"))?;
                if linko::is(&p.repo) {
                    linko::carry_title_settings(&before, &data);
                }
                Value::Null
            }
            Action::SetSystemLanguages { languages } => {
                self.system_languages = languages.into_iter().take(16).collect();
                self.apply_language();
                Value::Null
            }
            Action::SaveBackups => {
                let list: Vec<Value> = crate::save_backups::list(&save_backups_root())
                    .into_iter()
                    .map(|b| {
                        json!({
                            "name": b.name,
                            "time": crate::platform::local_time(b.time),
                            "reason": b.reason,
                            "folders": b.modes(),
                            "bytes": b.bytes,
                        })
                    })
                    .collect();
                json!(list)
            }
            Action::RestoreSaveBackup { name } => {
                if self.job_running().0 {
                    return Err(msg_str!("Wait for the current job to finish.").into());
                }
                let restored = crate::save_backups::restore(
                    &linko::save_places(),
                    &save_backups_root(),
                    &name,
                    || copy_saves("restore").map(|_| ()),
                )
                .map_err(|error| msg!("Could not restore the saves: {error}"))?;
                json!(restored.len())
            }
            Action::DeleteSave { path } => {
                // The build's saves are outside the launcher's folder (where its own scripts keep
                // them): that folder is where a save may be moved away from.
                let saves_root = project_data(linko::REPO);
                saves::delete_save(&workspace(), Some(&saves_root), Path::new(&path))
                    .map_err(|error| msg!("Could not delete the save: {error}"))?;
                Value::Null
            }
        };
        ctx.request_repaint();
        Ok(Outcome::Value(value))
    }

    /// Shows the window in the player's language: their choice, else the system's.
    pub(crate) fn apply_language(&self) {
        crate::i18n::set_current(crate::i18n::resolve(
            self.saved.language.as_deref(),
            &self.system_languages,
        ));
    }

    /// Looks for the game's folder on another thread (Find, and once by itself at a new start).
    pub(crate) fn start_find(&mut self, ctx: &crate::notify::Ctx) {
        self.find_error = None;
        *self.finding.lock().unwrap() = Some(None);
        let (slot, notify) = (self.finding.clone(), ctx.clone());
        std::thread::spawn(move || {
            let r = search_drives();
            *slot.lock().unwrap() = Some(Some(r));
            notify.request_repaint();
        });
    }

    /// Deletes `p`'s folder under the workspace's `part` folder (`cache` or `previous`).
    /// Saves (`data`) and sources are never touched.
    /// Before LinkoArts build starts: what it needs and the launcher can fetch is fetched, and
    /// what would make it fail at once is said instead of starting. The build itself, the game's
    /// files and the save are checked on the way as before.
    /// Everything the online and the RP need, made ready in the background (ready.rs): at the
    /// launcher's start and every half hour, never while a job of the launcher or the game runs.
    pub(crate) fn keep_ready(&mut self, ctx: &crate::notify::Ctx) {
        let Some(p) = self.all_projects().into_iter().find(|p| linko::is(&p.repo)) else {
            return;
        };
        // Nothing is fetched before the notice was agreed to: it says the launcher downloads the
        // build at the player's request (a new player's first window showed the downloads under
        // the notice, 22 Dec 2026).
        if self.saved.notice_accepted < NOTICE_VERSION {
            return;
        }
        let installed = project_installed(&p.repo);
        // A new player's profile (first_run.rs): the build is installed by the pass too. A build
        // whose folder is there with its list but without its program (an antivirus took it;
        // Uninstall takes the whole folder) is said with the file's name, and installed again
        // by the pass when the player presses Retry.
        let damaged = !installed && linko::package_dir().join("linkoarts.json").is_file();
        let new_player = super::first_run::fresh(installed);
        // Installed again (or never gone): a program gone later is said again.
        if installed {
            REPAIR_ASKED.store(false, std::sync::atomic::Ordering::Relaxed);
            DAMAGE_SAID.store(false, std::sync::atomic::Ordering::Relaxed);
        }
        if damaged && !new_player && !REPAIR_ASKED.load(std::sync::atomic::Ordering::Relaxed) {
            if !DAMAGE_SAID.swap(true, std::sync::atomic::Ordering::Relaxed) {
                super::ready::fail(
                    "build",
                    "",
                    msg!(
                        "The build's program {file} is gone: an antivirus takes it, as a rule. Press Retry: the launcher installs the build again.",
                        file = linko::runner_exe().display()
                    ),
                );
            }
            return;
        }
        let fresh = new_player || damaged;
        if (!installed && !fresh) || super::ready::running() {
            return;
        }
        let since_open = self.started.elapsed();
        let (job, game) = {
            let j = self.job.lock().unwrap();
            (j.running, j.running && j.pid.is_some())
        };
        if job || self.builds.running() > 0 {
            super::ready::wait_for(game, since_open);
            return;
        }
        // A build update the pass began: installed now, or said why not.
        let after_build = match super::ready::take_build() {
            Some(tag) if !installed || self.update_for(&p).as_deref() == Some(tag.as_str()) => {
                super::ready::fail(
                    "build",
                    &tag,
                    msg_str!("LinkoArts build was not installed: the job's log says why.")
                        .to_string(),
                );
                return;
            }
            Some(tag) => {
                super::ready::built(&linko::installed_tag().unwrap_or(tag));
                true
            }
            None => false,
        };
        if !after_build && !super::ready::due_now(since_open) {
            super::ready::wait_for(false, since_open);
            return;
        }
        // The game started otherwise (its runner is running): nothing changes under it.
        if linko::runner_in_use() {
            super::ready::wait_for(true, since_open);
            return;
        }
        super::ready::wait_for(false, since_open);
        // The build's newest release is looked up first (auto_check): a pass begun before that
        // would not see a newer build until the next one, half an hour later.
        if !after_build && installed && self.state_of(&p.repo).is_none_or(|s| s.checking) {
            return;
        }
        if !after_build {
            if !super::ready::begin(since_open) {
                return;
            }
            // A new player's first build (or a damaged one again): the newest release, as Install
            // does.
            if !installed {
                super::ready::building("");
                self.start(ctx, p, Kind::Install);
                return;
            }
            // A newer build, not put off and not another release chosen: installed as the
            // Update button does, then the rest of the pass.
            if let Some(tag) = self.update_for(&p).filter(|_| p.listing.nuked.is_none()) {
                super::ready::building(&tag);
                self.start(ctx, p, Kind::Install);
                return;
            }
        }
        let hardware = self.hardware();
        let nvidia = hardware
            .gpus
            .iter()
            .any(|(vendor, _)| *vendor == Some("nvidia"));
        let other = !nvidia
            && hardware
                .gpus
                .iter()
                .any(|(vendor, _)| matches!(*vendor, Some("amd" | "intel")));
        let upscaler = self.saved.linko_mode.dlss != linko::Dlss::Off;
        // AMD's FidelityFX: on a card without DLSS the upscaler, and on every card without DLSS-G
        // (RTX 20 and 30, GTX) the frame generation, so fetched once for all of them.
        let fsr = (other && upscaler) || linko::wants_fsr(&hardware.gpus);
        super::ready::spawn(super::ready::Plan {
            ctx: ctx.clone(),
            fresh: new_player,
            nvidia: (nvidia && upscaler).then(|| (self.streamline.clone(), linko::nvidia_dir())),
            amd: fsr.then(|| (self.fidelityfx.clone(), linko::amd_dir())),
        });
    }

    fn before_linko_play(&self, ctx: &crate::notify::Ctx) -> Result<(), String> {
        // A drive this full cannot take the shader cache: the build stops at "creating …".
        let (drive, free) = super::cleanup::cache_free();
        if let Some(free) = free.filter(|free| *free < super::cleanup::TOO_LITTLE) {
            return Err(msg!(
                "Only {free} MB is free on {drive}: the build cannot write its shader cache there. Free some space, or choose a cache folder on another drive in Settings, Folders and disk space.",
                free = free >> 20
            ));
        }
        // NVIDIA's files for DLSS, on a card that uses them: fetched now when they are not there.
        let nvidia = self
            .hardware()
            .gpus
            .iter()
            .any(|(vendor, _)| *vendor == Some("nvidia"));
        if nvidia && self.saved.linko_mode.dlss != linko::Dlss::Off && !linko::nvidia_ready() {
            let busy = self.streamline.lock().unwrap().busy;
            if !busy {
                crate::streamline::start(&self.streamline, ctx, linko::nvidia_dir());
            }
            return Err(msg_str!("NVIDIA's files for DLSS are not downloaded yet, so the launcher is downloading them now (Settings, Game shows how far). Press Play again when it is done.").into());
        }
        // AMD's files for FSR, on a card without DLSS (AMD, Intel) and an upscaler chosen: fetched
        // now when they are not there, as NVIDIA's are.
        let other = !nvidia
            && self
                .hardware()
                .gpus
                .iter()
                .any(|(vendor, _)| matches!(*vendor, Some("amd" | "intel")));
        if other && self.saved.linko_mode.dlss != linko::Dlss::Off && !linko::amd_ready() {
            let busy = self.fidelityfx.lock().unwrap().busy;
            if !busy {
                crate::fidelityfx::start(&self.fidelityfx, ctx, linko::amd_dir());
            }
            return Err(msg_str!("AMD's files for FSR are not downloaded yet, so the launcher is downloading them now (Settings, Game shows how far). Press Play again when it is done.").into());
        }
        // On an NVIDIA card without DLSS-G (RTX 20, 30, GTX) FSR's runtime is the frame
        // generation: fetched now when the background pass has not, without holding Play (DLSS
        // itself works without it).
        if linko::wants_fsr(&self.hardware().gpus) && !linko::amd_ready() {
            let busy = self.fidelityfx.lock().unwrap().busy;
            if !busy {
                crate::fidelityfx::start(&self.fidelityfx, ctx, linko::amd_dir());
            }
        }
        Ok(())
    }

    fn clear_folder(&self, p: &Project, part: &str) -> Result<(), String> {
        if self.job_running().0 {
            return Err(msg_str!("Wait until the current job finishes.").into());
        }
        // The shader cache can be in a folder of its own (Settings: Shader cache folder).
        let (root, dir) = if part == "cache" {
            let dir = project_cache(&p.repo);
            (cache_parent(&p.repo, &dir), dir)
        } else {
            let root = workspace().join(part);
            let dir = root.join(slug(&p.repo));
            (root, dir)
        };
        let inside = if part == "cache" {
            crate::shader_cache::is_inside(&root, &dir)
        } else {
            crate::storage::may_clear(&workspace(), &dir)
        };
        if !inside {
            return Err(msg_str!("That folder is outside the install folder.").into());
        }
        if !dir.exists() {
            return Ok(());
        }
        remove_tree_forcibly(&dir, &|_: String| {})
            .map_err(|error| msg!("Could not clear it: {error}"))
    }

    /// The project with this repo, listed or added.
    /// Text that must not leave the PC in a report: the user's name and folders.
    fn private_text(&self) -> Vec<String> {
        crate::report::private_text(&workspace(), self.saved.chosen_dirs())
    }

    fn project(&self, repo: &str) -> Result<Project, String> {
        self.all_projects()
            .into_iter()
            .find(|p| p.repo == repo)
            .ok_or_else(|| msg_str!("That project is no longer in the list.").to_owned())
    }

    /// The add-ons for a project, as the Launch tab lists them. The shipped add-ons' texts
    /// are translated; a player's own manifest shows as its author wrote it.
    fn addons_for(&self, repo: &str) -> Result<Vec<AddonView>, String> {
        let p = self.project(repo)?;
        let dir = repo_dir(&p.repo);
        let launch = self.saved.project_launch.get(&project_key(repo));
        let (catalog, _) = addons::catalog(&workspace().join("add-ons"));
        Ok(catalog
            .into_iter()
            .map(|addon| AddonView {
                on: launch.is_some_and(|launch| launch.addons.contains_key(&addon.id)),
                fits: addons::fits(&dir, &addon),
                name: localize(&addon.name),
                summary: localize(&addon.summary),
                warning: localize(&addon.warning),
                source: addon.source.repo.clone(),
                source_url: addons::source_page(&addon, None),
                guide_url: addon
                    .guide
                    .as_deref()
                    .and_then(|guide| addons::source_page(&addon, Some(guide))),
                base: addon.patches.as_ref().and_then(|p| p.base.clone()),
                switches: addon
                    .switches
                    .iter()
                    .map(|(key, value)| format!("{key}={value}"))
                    .collect(),
                id: addon.id,
            })
            .collect())
    }

    /// Turns an add-on on or off for a project (addons.rs). Turning on runs the add-on's
    /// patches on the project's code, so it needs the player's confirmation.
    fn set_addon(&mut self, repo: &str, id: &str, on: bool, confirmed: bool) -> Result<(), String> {
        if self.job_running().0 {
            return Err(msg_str!("Wait for the current job to finish.").into());
        }
        let p = self.project(repo)?;
        let dir = repo_dir(&p.repo);
        let key = project_key(repo);
        let turned_on = self
            .saved
            .project_launch
            .get(&key)
            .is_some_and(|launch| launch.addons.contains_key(id));
        if on {
            if turned_on {
                return Ok(());
            }
            let (catalog, _) = addons::catalog(&workspace().join("add-ons"));
            let addon = catalog
                .into_iter()
                .find(|a| a.id == id)
                .ok_or_else(|| msg!("There is no add-on {id}."))?;
            if !confirmed {
                let warning = &addon.warning;
                return Err(msg!("{warning} Confirm to turn it on."));
            }
            if !dir.join(".git").is_dir() {
                return Err(msg_str!("Install the project first.").into());
            }
            let source =
                addons::fetch_source(&addon, &workspace().join("add-on-sources").join(id))?;
            let mut applied = addons::apply(&dir, &addon, &source)?;
            // Remember what the player had, so turning the add-on off gives it back.
            let switches = self.effective_switches(repo);
            let args = self.effective_args(repo);
            let words: Vec<&str> = args.split_whitespace().collect();
            applied.added_args = addon
                .args
                .iter()
                .filter(|arg| !words.contains(&arg.as_str()))
                .cloned()
                .collect();
            applied.prior = addon
                .switches
                .keys()
                .map(|key| (key.clone(), addons::switch_value(&switches, key)))
                .collect();
            let new_switches = addons::with_switches(&switches, &addon.switches, true);
            let new_args = addons::with_args(&args, &applied.added_args, true);
            let launch = self.launch_mut(repo);
            launch.switches = Some(new_switches);
            if !applied.added_args.is_empty() {
                launch.args = Some(new_args);
            }
            launch.addons.insert(id.to_string(), applied);
        } else {
            if !turned_on {
                return Ok(());
            }
            let applied = self
                .launch_mut(repo)
                .addons
                .get(id)
                .cloned()
                .unwrap_or_default();
            addons::remove(&dir, &applied)?;
            let switches = self.effective_switches(repo);
            let args = self.effective_args(repo);
            let new_switches = addons::restore_switches(&switches, &applied.prior);
            let new_args = addons::with_args(&args, &applied.added_args, false);
            let launch = self.launch_mut(repo);
            launch.switches = Some(new_switches);
            if !applied.added_args.is_empty() {
                launch.args = Some(new_args);
            }
            launch.addons.remove(id);
            self.tidy_launch(repo);
        }
        Ok(())
    }

    /// What the launcher knows about this PC, for advice (unknown when it has not looked yet).
    pub(crate) fn hardware(&self) -> crate::known_problems::Hardware {
        self.system
            .lock()
            .unwrap()
            .as_ref()
            .map(|system| crate::known_problems::Hardware::from_system(system, cfg!(windows)))
            .unwrap_or_default()
    }

    /// Sets one advice switch on the project. Only that switch changes; the advice must still
    /// apply to this PC and the project, and no job may be running.
    fn apply_advice(&mut self, repo: &str, id: &str) -> Result<(), String> {
        refuse_while_job(self.job_running().0)?;
        self.project(repo)?;
        let manifest = crate::known_problems::shipped()?;
        let effective = self.effective_switches(repo);
        let entry =
            crate::known_problems::advice_for(&manifest, repo, &self.hardware(), &effective)
                .into_iter()
                .find(|entry| entry.id == id)
                .ok_or_else(|| msg!("That setting does not apply to this PC any more."))?;
        let Some(advice) = &entry.advice else {
            return Err(msg!("That setting does not apply to this PC any more."));
        };
        let text = with_advice_switch(&effective, &advice.switch)?;
        self.launch_mut(repo).switches = Some(text);
        Ok(())
    }

    /// The switches a project launches with: its own, else the shared ones.
    fn effective_switches(&self, repo: &str) -> String {
        self.saved
            .project_launch
            .get(&project_key(repo))
            .and_then(|launch| launch.switches.clone())
            .unwrap_or_else(|| self.saved.extra_env.clone())
    }

    /// The launch arguments a project uses: its own, else the shared ones.
    fn effective_args(&self, repo: &str) -> String {
        self.saved
            .project_launch
            .get(&project_key(repo))
            .and_then(|launch| launch.args.clone())
            .unwrap_or_else(|| self.saved.launch_args.clone())
    }

    fn launch_mut(&mut self, repo: &str) -> &mut ProjectLaunch {
        self.saved
            .project_launch
            .entry(project_key(repo))
            .or_default()
    }

    /// A project's settings that hold nothing are dropped, so it follows the global ones.
    fn tidy_launch(&mut self, repo: &str) {
        let key = project_key(repo);
        if self.saved.project_launch.get(&key).is_some_and(|launch| {
            launch.args.is_none()
                && launch.switches.is_none()
                && launch.graphics.is_none()
                && launch.notes.is_empty()
                && launch.addons.is_empty()
                && !launch.keep_game_settings
                && !launch.has_confirmed_preset()
        }) {
            self.saved.project_launch.remove(&key);
        }
    }

    /// After the preset question: a standalone program starts; a game build asks for a save first,
    /// but LinkoArts build's start online or on the RP server (asks_for_save).
    fn continue_play(&mut self, p: &Project) -> Value {
        let online = linko::is(&p.repo) && accounts::saves_profile().0.is_some();
        if !asks_for_save(p.runs_standalone(), online) {
            let ctx = self.ctx.clone();
            self.start(&ctx, p.clone(), Kind::Play(saves::LaunchSave::Continue));
            json!({ "next": "started" })
        } else {
            json!({ "next": "saves" })
        }
    }

    fn accept_import(
        &mut self,
        repo: &str,
        imported: Result<LaunchPreset, String>,
    ) -> Result<String, String> {
        let mut preset = imported?;
        preset.projects = vec![project_key(repo)];
        preset.repo_script = None;
        let index = presets::store(&mut self.saved.launch_presets, preset)?;
        Ok(self.saved.launch_presets[index].name.clone())
    }

    /// Ends the running warm-up (its process and the workers it started).
    fn stop_job(&self) {
        let pid = {
            let mut j = self.job.lock().unwrap();
            j.stopped = true;
            j.pid
        };
        if let Some(pid) = pid {
            // A close first, so the game can save; forced only if it is still running later.
            crate::platform::stop_program(pid);
            // On a Mac the pid is the runner's: the game is a Windows program in its bottle or prefix.
            // Still there after the close and the forced stop: end what runs there.
            let through_runner = self.job.lock().unwrap().through_runner;
            if let (true, Some(runner)) = (through_runner, crate::runner::current()) {
                let job = self.job.clone();
                std::thread::spawn(move || {
                    std::thread::sleep(std::time::Duration::from_secs(10));
                    if job.lock().unwrap().pid == Some(pid) {
                        runner.end_all();
                    }
                });
            }
        }
    }

    /// Puts a repo added by link at the top of the list and picks it.
    fn add_custom(&mut self, repo: String) {
        let name = repo
            .split('/')
            .next_back()
            .unwrap_or(&repo)
            .trim_end_matches(".git")
            .to_string();
        self.saved.custom.retain(|p| p.repo != repo);
        self.saved.custom.insert(
            0,
            Project {
                name,
                repo: repo.clone(),
                branch: None,
                gpu: Vec::new(),
                fps: None,
                render: None,
                verified: false,
                summary: String::new(),
                custom: true,
                local_exe: None,
                archive_exe: None,
                highlights: Vec::new(),
                blockers: Vec::new(),
                listing: Default::default(),
            },
        );
        self.saved.selected = Some(repo);
    }
}

/// The responsibility warnings the player can accept. Anything else is refused.
const RESPONSIBILITY_IDS: [&str; 3] = ["import-repo", "agent-access", "agent-patch"];

/// The id as the fixed list spells it, or None for an unknown id.
fn known_responsibility(id: &str) -> Option<&'static str> {
    RESPONSIBILITY_IDS
        .iter()
        .copied()
        .find(|known| *known == id)
}

/// Windows Security's App & browser control page, where Smart App Control is turned off: the one
/// link of another scheme the window may open.
const APP_CONTROL_PAGE: &str = "windowsdefender://appbrowser";

/// Opens an https link in the player's browser. Only plain https links are accepted, and no shell
/// is involved: the link is passed to Explorer as one argument.
fn open_link(url: &str) -> Result<(), String> {
    let plain = url.len() <= 2048
        && url.starts_with("https://")
        && !url.chars().any(|c| c.is_control() || c.is_whitespace());
    if !plain {
        return Err(msg_str!("Only https links can be opened from the launcher.").into());
    }
    crate::platform::open_url(url)
}

fn open_folder(path: &Path) -> Result<(), String> {
    crate::platform::open_folder(path)
}

fn reveal(path: &Path) -> Result<(), String> {
    crate::platform::reveal(path)
}

/// The saves a project can start from: this build's, other builds' and the favourites.
fn saves_list(project: &Project) -> Value {
    let ws = workspace();
    // Builds' own saves stay in `<workspace>\data`; with a shared saves folder this
    // build plays from that one, and the builds' own saves are offered to copy from.
    let data = ws.join("data");
    let project_data = project_data(&project.repo);
    let checkpoint_root = ws.join("checkpoints");
    let current = saves::save_folder(&project_data);
    // The details, and the titles the launcher makes itself, in the player's language.
    // Other builds' and checkpoints' names are shown as they are.
    let option =
        |title: String, detail: &str, kind: &str, path: Option<&Path>, source: Option<&Path>| {
            json!({
                "title": title,
                "detail": localize(detail),
                "kind": kind,
                "path": path.map(|p| p.display().to_string()),
                "source": source.map(|p| p.display().to_string()),
            })
        };
    let mut this_build = vec![
        option(
            localize(msg_str!("Continue")),
            msg_str!("Use this build's active save."),
            "continue",
            None,
            current.as_deref(),
        ),
        option(
            localize(msg_str!("Start fresh")),
            msg_str!("Begin a new game in a separate save profile."),
            "fresh",
            None,
            None,
        ),
    ];
    for (name, path) in saves::previous_saves(&project_data) {
        this_build.push(option(
            localize(&name),
            msg_str!("Starts from a copy of an earlier save."),
            "copy",
            Some(&path),
            Some(&path),
        ));
    }
    let mut other_builds = Vec::new();
    for entry in std::fs::read_dir(&data).into_iter().flatten().flatten() {
        if entry.path() != project_data {
            if let Some(path) = saves::save_folder(&entry.path()) {
                let name = entry.file_name().to_string_lossy().replacen('_', "/", 1);
                other_builds.push((name, path));
            }
        }
    }
    if !linko::is(&project.repo) {
        if let Some(path) = saves::save_folder(&super::project_data(linko::REPO)) {
            if !other_builds.iter().any(|(_, other)| *other == path) {
                other_builds.push((linko::NAME.to_owned(), path));
            }
        }
    }
    other_builds.sort();
    let mut favorites = Vec::new();
    for entry in std::fs::read_dir(&checkpoint_root)
        .into_iter()
        .flatten()
        .flatten()
    {
        let filename = entry.file_name();
        if let Some(name) = filename
            .to_str()
            .and_then(|name| name.strip_prefix("Checkpoint - "))
        {
            if entry.path().is_dir() {
                favorites.push((name.to_owned(), entry.path()));
            }
        }
    }
    favorites.sort();
    json!({
        "has_current": current.is_some(),
        "this_build": this_build,
        "other_builds": other_builds.iter().map(|(n, p)| option(n.clone(), msg_str!("Copies this build's active save."), "copy", Some(p), Some(p))).collect::<Vec<_>>(),
        "favorites": favorites.iter().map(|(n, p)| option(n.clone(), msg_str!("Starts from a copy of this checkpoint."), "copy", Some(p), None)).collect::<Vec<_>>(),
    })
}

/// Refuses an Apply while a job runs (the window shows the same rule).
/// F10's files while the game runs: a game that reads them again while it plays (build 0.48.33
/// and newer, `f10_sync::live`) takes a change at once; an older one read them at its start and writes them
/// whole when F10 changes a setting, over anything written meanwhile, so there a change waits
/// until the game is closed.
fn refuse_while_playing(playing: bool) -> Result<(), String> {
    if playing {
        Err(msg!(
            "Close the game first: while it runs it keeps F10's settings and writes them over this change."
        ))
    } else {
        Ok(())
    }
}

fn refuse_while_job(running: bool) -> Result<(), String> {
    if running {
        Err(msg!("Wait for the current job to finish."))
    } else {
        Ok(())
    }
}

/// The project's switch text with the one advice switch set (its line replaced, or added).
/// Every other line is kept as it is.
fn with_advice_switch(current: &str, switch: &str) -> Result<String, String> {
    let (name, value) = switch
        .split_once('=')
        .ok_or_else(|| msg!("The advice switch is not NAME=value."))?;
    let mut pairs = std::collections::BTreeMap::new();
    pairs.insert(name.to_string(), value.to_string());
    Ok(addons::with_switches(current, &pairs, true))
}

/// One add-on for the Launch tab (`addons`).
#[derive(Serialize)]
struct AddonView {
    id: String,
    name: String,
    summary: String,
    /// What turning it on changes, shown before the player confirms.
    warning: String,
    /// The source's clone address, and its page at the pinned commit (GitHub only).
    source: String,
    source_url: Option<String>,
    /// The porting guide at the pinned commit, for a project the patches don't fit.
    guide_url: Option<String>,
    /// The commit the patches were cut against.
    base: Option<String>,
    /// The switches it sets, as `NAME=value` lines.
    switches: Vec<String>,
    on: bool,
    /// Whether the project's history has `base`; null when that can't be told.
    fits: Option<bool>,
}

/// Whether Play asks which save to start from (Continue, Start fresh, a copy): not for a
/// standalone program, nor for a start of LinkoArts build online or on the RP server, which plays
/// from a data folder of its own (linko::mode_data): the question is about the single-player saves,
/// and its «Start fresh» would move them aside for a start that does not use them (the owner's
/// test of 0.8.23, 15 Dec 2026).
fn asks_for_save(standalone: bool, online: bool) -> bool {
    !standalone && !online
}

#[cfg(test)]
mod save_question_tests {
    use super::asks_for_save;

    #[test]
    fn only_a_single_player_start_of_a_game_build_asks_for_a_save() {
        assert!(asks_for_save(false, false));
        assert!(!asks_for_save(false, true), "online or RP: its own saves");
        assert!(!asks_for_save(true, false), "a standalone program");
    }
}

#[cfg(test)]
mod advice_tests {
    use super::{refuse_while_job, with_advice_switch};

    #[test]
    fn apply_writes_only_the_one_switch() {
        let current = "VICTORY_A=0\nVICTORY_B=1";
        assert_eq!(
            with_advice_switch(current, "VICTORY_INPLACE=1").unwrap(),
            "VICTORY_A=0\nVICTORY_B=1\nVICTORY_INPLACE=1"
        );
        // A switch already set is replaced; its line moves to the end (order of switches does not matter).
        assert_eq!(
            with_advice_switch(current, "VICTORY_A=1").unwrap(),
            "VICTORY_B=1\nVICTORY_A=1"
        );
        assert_eq!(
            with_advice_switch("", "VICTORY_X=2").unwrap(),
            "VICTORY_X=2"
        );
        assert!(with_advice_switch(current, "VICTORY_A").is_err());
    }

    #[test]
    fn apply_is_refused_while_a_job_runs() {
        assert!(refuse_while_job(true).is_err());
        assert!(refuse_while_job(false).is_ok());
    }
}

#[cfg(test)]
mod responsibility_tests {
    use super::known_responsibility;

    #[test]
    fn only_the_fixed_warning_ids_are_accepted() {
        assert_eq!(known_responsibility("import-repo"), Some("import-repo"));
        assert_eq!(known_responsibility("agent-access"), Some("agent-access"));
        assert_eq!(known_responsibility("agent-patch"), Some("agent-patch"));
        assert_eq!(known_responsibility(""), None);
        assert_eq!(known_responsibility("Import-Repo"), None);
        assert_eq!(known_responsibility("import-repo "), None);
        assert_eq!(known_responsibility("../settings"), None);
    }
}
