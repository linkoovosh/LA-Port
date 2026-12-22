// The launcher's snapshot, as src-tauri/src/launcher/view.rs sends it.

export type OutputResolution = "Default" | "P720" | "P936" | "P1080" | "P1440" | "P2160" | "Screen"

/** How hard the game is asked to give memory back (src-tauri/src/launcher.rs MemorySaver). */
export type MemorySaver = "Normal" | "Light" | "VeryLight"

export interface Graphics {
  series_s: boolean
  render_scale: number
  fix_8gb: boolean
  bright_shadows: boolean
  fullscreen: boolean
  output: OutputResolution
  memory: MemorySaver
}

/** One control VIctory reads from the keyboard (src-tauri/src/controller_keys.rs). */
export interface ControllerControl {
  id: string
  label: string
  /** The Windows virtual-key code VIctory reads for it. */
  default_key: number
  /** The key the player chose, or the default. */
  key: number
}

/** Where a key acts (keymap.rs): single player, our online server, the RP server. */
export type KeyMode = "solo" | "online" | "rp"
/** When: always, on foot, at the wheel, in a pilot's seat. */
export type KeyWhen = "any" | "foot" | "car" | "air"

/** One binding of the Keys page (src-tauri/src/launcher/keymap.rs). */
export interface KeyBinding {
  /** `game.<control>`, `mod.<mod>.<key>`, `build.f5`, `rp.place`, `vise.menu`, `script.<file>.<what>`, `nitro`. */
  id: string
  /** Whose: `game`, a mod's id, `build`, `rp`, `vise`, `modmee`, `script`, `nitro`. */
  source: string
  /** A control of the game's group on the page. */
  group?: string
  /** Its keys (virtual-key codes); none: no key. */
  keys: number[]
  modes: KeyMode[]
  when: KeyWhen
  /** Whether it is in the game now (its mod on). */
  on: boolean
  /** Whether the page can change it. */
  change: boolean
}

export interface Keymap {
  /** The game's key layout in `controls.ini`. */
  layout: "classic" | "modern" | "custom"
  file: string
  bindings: KeyBinding[]
  /** The online mod's nitro (`mods\\Multi\\settings.ini`): `multi` — Kerosene Multi is on. */
  nitro: { on: boolean; key: number; multi: boolean; default_key: number }
  /** The copies of the layout kept beside `controls.ini`, newest first. */
  copies: LayoutCopy[]
}

/** A copy of the key layout (`controls.*.bak.ini`). */
export interface LayoutCopy {
  name: string
  /** `saved`: kept before a save or a restore; `reset`: kept by a launcher 0.7.7-0.8.25 that put the layout back to Classic PC at a build's first start. */
  kind: "saved" | "reset"
  /** The build whose first start it was (`reset`). */
  build: string | null
  /** When it was kept, in seconds since 1970. */
  at: number
  layout: "classic" | "modern" | "custom"
}

/** A change on the Keys page, held until Save (`keymap.rs` `KeyEdit`). */
export type KeyEdit =
  | { kind: "game"; control: string; key: number }
  | { kind: "mod"; id: string; key: number | null }
  | { kind: "nitro"; on?: boolean; key?: number }
  | { kind: "profile"; profile: "classic" | "modern" }

export interface ControllerKeys {
  on: boolean
  controls: ControllerControl[]
}

export interface ScriptOptions {
  ray_tracing: boolean
  probe_rays: boolean
  hooks: boolean
}

export interface LaunchPreset {
  name: string
  args: string
  switches: string | null
  script_options: ScriptOptions | null
  projects?: string[]
  repo_script?: string | null
}

/** The game's own graphics settings, highest first (the build's `detail` steps). */
export type LinkoDetail = "game" | "high" | "medium" | "low" | "potato"

/** How LinkoArts build is started (src-tauri/src/launcher/linko.rs, `Mode`): the switches of its play.ps1. */
export type LinkoMemory = "normal" | "ram" | "all"

/** One F1 menu setting as the build's runner lists it (`menu-items`), in the window's language. */
export interface LinkoMenuRow {
  var: string
  page: string
  page_label: string
  label: string
  /** A change applies in a running game at once (in F1); else at the next start. */
  live: boolean
  values: { value: string; label: string }[]
  /** The menu's help lines for it. */
  help: string[]
}

/** What the next start gives an F1 setting, and from where. */
export interface LinkoMenuValue {
  value: string
  from: "options" | "f1" | "build" | "default"
}

/** The F1 settings for the Mode tab. */
export interface LinkoMenuView {
  state: "ready" | "loading" | "not_installed" | "old_build"
  /** "larp-ini": a build on larp (0.30 and newer), whose F10 menu keeps the rows in settings.ini. */
  format?: string
  items?: LinkoMenuRow[]
  values?: Record<string, LinkoMenuValue>
}

/** The MFG Unlocker DLL kept for RTX 20/30 (empty when none). */
export interface LinkoMfgView {
  file?: string
  size?: number
  sha256?: string
}

/** NVIDIA's shader heap for the build, as `nv-profile --status` says. */
export interface LinkoNvView {
  state: "ready" | "busy" | "not_installed" | "old_build" | "failed"
  lines?: string[]
  /** The heap the runner gets, MiB (512: the driver's own). */
  mb?: number | null
  /** How the last change went. */
  note?: "done" | "cancelled" | "failed" | null
  error?: string
}

export interface LinkoMode {
  dlss: "off" | "quality" | "balanced" | "performance"
  /** Not prepared; prepared and off (F6 turns it on while playing); on from the start. */
  framegen: "off" | "keys" | "on"
  /** Without the second and third square of the sun's shadow map. */
  less_shadows: boolean
  /** The game's own graphics settings (build 0.21 and newer): as the game has them, or a lower set. */
  detail: LinkoDetail
  /** A frame-rate cap; 0: none. */
  fps_cap: number
  /** The numbers panel from the start (F3 shows it either way). */
  panel: boolean
  /** The mouse given to the game as a device instead of bound to the camera. */
  mouse: boolean
  /** The runner presses A on the start screen by itself. */
  start_key: boolean
  /** Passes the build leaves out, put back: slower. */
  skinning: boolean
  rays: boolean
  /** The mouse's camera speed in percent of the runner's own (100). */
  mouse_sens: number
  /** Up and down of the mouse turned over. */
  mouse_invert_y: boolean
  /** The least push on the camera once the mouse moves, in percent (the runner's own: 25). */
  mouse_floor: number
  /** Memory saving (build 0.22 and newer): none, the computer's memory, or that and the card's. */
  memory: LinkoMemory
}

/** LinkoArts build's keys (src-tauri/src/controller_keys.rs `LINKO_CONTROLS`), used only while its runner is in front. */
export interface LinkoKeys {
  /** The runner's program name ("linkoarts-vi.exe"). */
  exe: string
  controls: ControllerControl[]
}

/** The player's PC, as the launcher found it (src-tauri/src/system.rs). */
export interface SystemInfo {
  gpus: { name: string; vendor: "NVIDIA" | "AMD" | "Intel" | "Apple" | "Other"; vram_gb: number | null }[]
  ram_gb: number | null
  cpu: string | null
  cpu_cores: number | null
  /** Running under Rosetta 2 (a translated process on Apple silicon). */
  translated?: boolean
  /** Windows only (null elsewhere): the most memory programs may commit (RAM plus page file), in GB. */
  commit_limit_gb?: number | null
  /** Windows only: the memory committed right now, in GB. */
  commit_used_gb?: number | null
  /** Instructions of the console's processor this one lacks (AVX2, FMA, BMI1, BMI2, LZCNT): the builds cannot run without them. */
  cpu_missing?: string[]
  /** Windows only: the driver version of the card the game runs on; a new one rebuilds the shaders. */
  gpu_driver?: string | null
}

/** A possible setting for this PC (src-tauri/src/known_problems.rs). `recommended` only for two-machine A/B evidence. */
export interface AdviceItem {
  id: string
  switch: string
  summary: string
  source: string
  recommended: boolean
}

export interface Project {
  name: string
  repo: string
  owner: string | null
  gpu: string[]
  fps: number | null
  personal_fps: number | null
  playtime: string | null
  build_job: Snapshot["job"] | null
  render: number | null
  verified: boolean
  summary: string
  /** What works, from the tracker. */
  highlights: string[]
  /** What still stops it, from the tracker. */
  blockers: string[]
  /** The branch a git project is built from: the player's choice, else the feed's. */
  branch: string | null
  /** Whether the player chose `branch`. */
  branch_chosen: boolean
  /** Possible settings for this PC (known_problems.rs); only Apply sets one. */
  advice: AdviceItem[]
  listing: {
    id: string | null
    /** Why VIPortLive took it down, when it did. */
    nuked: string | null
    tier: string | null
    stars: number | null
    commits7d: number | null
  }
  /** Memory the author reported it using, read from the summary; null when not said. */
  reported: { ram_gb: number | null; vram_gb: number | null; commit_gb: number | null }
  /** Whether the PC's commit limit is short of the author's peak commit plus the margin; null when either is not known. */
  commit_short: boolean | null
  custom: boolean
  /** "release": LinkoArts build (ready-made, from its releases). The rest are builds the player added. */
  kind: "release" | "git" | "zip" | "local"
  /** The program's format, when there is one: a Windows program needs a runner on a Mac. */
  binary: "windows" | "native" | "script" | "unknown" | null
  web_url: string | null
  installed: boolean
  checking: boolean
  built: string | null
  update: string | null
  /** The build before the last update, when it can be restored: its commit ("" if not recorded). */
  previous_build: string | null
  standalone: boolean
  runnable: boolean
  activity: {
    updated_ago: string
    /** Only how long ago ("3 days ago"), for a row already labelled Updated. */
    updated_when: string
    pending: string | null
    new_install: boolean
    last_run: string | null
    /** The build has not run since it was made: its first minutes are slow while shaders compile. */
    warm_up: boolean
  } | null
  launch: {
    args: string | null
    switches: string | null
    script_options: ScriptOptions | null
    script_state: ScriptOptions
    selected_preset: string | null
    graphics: Graphics
    graphics_override: boolean
    keep_game_settings: boolean
    notes: string
  }
}

/** Which compatibility runner starts Windows builds on a Mac. */
export type RunnerKind = "none" | "crossover" | "wine"

/** The player's runner settings, as the launcher saves them (runner.rs). */
export interface MacRunnerChoice {
  kind: RunnerKind
  /** CrossOver: the bottle's name. */
  bottle: string
  /** Wine: its program and prefix folder. */
  wine: string
  prefix: string
  /** Let the game's DLSS run through the runner's MetalFX. */
  metalfx: boolean
  /** NVIDIA's Streamline files for that DLSS path, from the player's own download. */
  streamline_dir: string
}

export interface MacRunner extends MacRunnerChoice {
  /** Why the chosen runner cannot start anything, or null. */
  problem: string | null
  crossover: boolean
  bottles: string[]
  found_wine: string | null
  streamline_ok: boolean
}

export interface Snapshot {
  version: string
  /** The language the launcher's messages in this snapshot are in (src/i18n/locales.ts). */
  locale: string
  notice_accepted: boolean
  brand: { name: string; team: string; site: string; site_label: string; source: string; platform: "windows" | "macos" | string; /** `sp`: the single-player launcher, the one every player has; `mp`: the online launcher (multiplayer, RP, MurCHAT). */ edition?: "sp" | "mp"; /** The other edition was started on this PC. */ other_edition?: boolean; /** This launcher has the online part: the online launcher, and a single-player one whose player was playing online before the two were split. */ online?: boolean; /** That single-player case: the online part is here only until the online launcher is out. */ online_kept?: boolean; /** The online launcher, for the single-player one: on this PC, with a release to download, or not out yet. */ online_launcher?: "installed" | "available" | "soon"; /** The online launcher: the single-player launcher has a save on this PC to import. */ sp_saves?: boolean }
  list: { status: "loading" | "error" | "ready"; error: string | null; items: Project[] }
  custom: Project[]
  selected: string | null
  settings: {
    proxy_url: string
    game_dir: string
    workspace: string
    install_dir_custom: boolean
    /** Where the shader and pipeline caches are; each build has its own folder inside. */
    cache_dir: string
    cache_dir_custom: boolean
    /** Where builds play their saves from: the shared folder, or the install folder's data (one per build). */
    saves_dir: string
    saves_shared: boolean
    warm_before_play: boolean
    warm_pipelines: boolean
    launch_args: string
    extra_env: string
    graphics: Graphics
    nvidia: { busy: boolean; status: string | null; ready: boolean; got_mb: number; total_mb: number; dir: string }
    /** AMD's FidelityFX runtime for FSR upscaling and frame generation (fidelityfx.rs), as NVIDIA's files. */
    amd: { busy: boolean; status: string | null; ready: boolean; got_mb: number; total_mb: number; dir: string }
    fsr_dll: string | null
    fsr_ok: boolean
    /** Windows builds on a Mac: the compatibility runner and MetalFX. Empty off macOS. */
    mac_runner: MacRunner
    gpu_filter: number
    show_nuked: boolean
    /** 0 VIPortLive's order, 1 name, 2 frame rate, 3 stars, 4 recent commits. */
    list_sort: number
    include_exact_60_fps: boolean
    /** 0 all, 1 tracked, 2 watchlist. */
    list_tier: number
    spec_ram_gb: number | null
    spec_vram_gb: number | null
    backgrounds_dir: string
    skip_update_warning: boolean
    /** Off by default. Turning it on needs the "agent-access" warning first. */
    save_protection: boolean
    agent_access: boolean
    /** Warnings the player accepted. */
    acknowledged: ResponsibilityId[]
    /** Projects (repo) the player said they trust, asked before each one's first install. */
    trusted: string[]
    /** The player's language ("en", "ru"); null follows the system. */
    language: string | null
    /** Off by default: the keyboard drives the game's controller controls while victory.exe is in front. */
    controller_keys: ControllerKeys
    /** LinkoArts build's own keys. */
    linko_keys: LinkoKeys
  }
  files: {
    chosen: boolean
    ok: boolean
    empty: boolean
    unplugged: boolean
    missing: string[]
    searching: boolean
    find_error: string | null
    /** The game's version (its MicrosoftGame.Config), and whether the build was checked on it. */
    version: string | null
    version_ok: boolean
    /** The versions the build was checked on ("1.0.2.1"). */
    tested: string
  }
  tools: { ready: boolean; missing: string[] } | null
  job: {
    running: boolean
    generation: number
    repo: string | null
    /** What the job is doing, in the player's language. */
    stage: string
    /** The stage as a fixed word to act on; `stage` is only for showing. */
    stage_kind: StageKind
    failed: boolean
    stoppable: boolean
    log_lines: number
    import_error: string | null
    /** LinkoArts build's last start that ended badly, with what to do (launcher/crash.rs). */
    crash: Crash | null
    /** The game's shader preparation while it runs: how much of its queue is made (0 to 100), what is left, the most queued (launcher/linko.rs PipelineBuild). */
    pipelines?: { percent: number; queued: number; peak: number; done: boolean } | null
  }
  active_builds: number
  updater: {
    state: "idle" | "checking" | "current" | "available" | "downloading" | "downloaded" | "failed"
    tag: string | null
    error: string | null
    restart_error: string | null
    releases: string
  }
  pending_move: [string, string] | null
  presets: LaunchPreset[]
  backgrounds: string[]
  /** Null while the launcher is still looking. */
  system: SystemInfo | null
  /** LinkoArts build: how it is started, and what that needs. */
  /** MurCHAT on this PC (absent in older snapshots). */
  murchat?: MurchatView
  /** F10's files kept in step with the game (launcher/f10_sync.rs): the last change and by whom. */
  f10_sync?: F10Sync
  /** Old shader caches the launcher found (once a day): the window offers to clear them and waits for the player. */
  stale_caches?: { driver_bytes: number; builds_bytes: number; builds: string[] } | null
  linko: {
    mode: LinkoMode
    /** NVIDIA's files are there: without them DLSS and frame generation stay off. */
    nvidia_ready: boolean
    /** AMD's FSR files are there: FSR upscaling and frame generation work. */
    amd_ready: boolean
    /** No card of this PC makes DLSS-G (RTX 20, 30, GTX, AMD, Intel): frame generation is FSR's, and the launcher fetches its files. */
    fsr_needed?: boolean
    /** The installed build's release ("v0.10"); null when none is installed. */
    installed: string | null
    /** The installed build has not reached the world on this PC yet: its first start prepares the shaders, minutes of it. */
    cold?: boolean
    /** The releases the player can choose among, newest first (empty until GitHub was asked). */
    versions: string[]
    /** The release chosen instead of the newest one; null: the newest. */
    wanted: string | null
    /** The mods that are on (their names), for the sidebar. */
    mods: string[]
    /** The drive of the build's cache ("C:") and its free bytes (null until Windows answered). */
    cache_drive: string
    cache_free: number | null
    /** Below this many free bytes the sidebar warns. */
    low_free: number
    /** Everything the online and the RP need, made ready in the background (launcher/ready.rs). */
    ready: ReadyStatus
    /** A new player's profile: everything is got by itself, the first-run screen shows it (launcher/first_run.rs). */
    first_run: boolean
    /** The online is on (the online mod in and switched on). */
    online: boolean
    /** The mods our servers allow are in and on (or turned off by the player). */
    defaults_ready: boolean
  }
}

/** The background pass of launcher/ready.rs, for the sidebar's one line. */
export interface ReadyStatus {
  /** "" before the first pass; "after_game": due, waits for the game to close. */
  state: "" | "working" | "after_game" | "ready" | "failed"
  /** What is being done, or failed. */
  what: "" | "build" | "mod" | "pack" | "nvidia" | "amd"
  /** The build's tag, the mod's name, the pack's id and version. */
  name: string
  got: number
  total: number
  error: string
  /** The build the pass installed by itself ("v0.48.2"), until the next start; "" otherwise. */
  built: string
}

/** A mod of the launcher's catalogue (src-tauri/src/launcher/mods.rs). */
export interface ModView {
  id: string
  name: string
  /** Its source and its author's notes. */
  source: string
  licence: string
  /** Mods it needs: turning it on turns them on. */
  requires: string[]
  /** It talks to a server while playing. */
  network: boolean
  /** The release installed; null: not installed. */
  installed: string | null
  /** The newest release, once GitHub was asked. */
  latest: string | null
  /** Its author (GitHub account) and their repository of it: "<mod> by <author>" on the card. */
  author?: string
  author_url?: string
  /** Whether the newest releases were looked up: a mod with none then could not be. */
  checked?: boolean
  enabled: boolean
  busy: boolean
  error: string | null
}

/** What Kerosene Multi is doing, as its status file says while the game runs. */
export interface MultiStatus {
  state: "off" | "connecting" | "connected" | "error" | string
  role: string
  node: string
  code: string
  players: number
  ping: number
  note: string
}

/** A part of the build's cache Settings can clear (src-tauri/src/launcher/cleanup.rs). */
export type CleanupPart = "old" | "images" | "dstorage" | "shaders" | "pipelines" | "all" | "logs"

export interface CleanupView {
  /** Each part with its size in bytes; null while it is measured. */
  parts: { id: CleanupPart; size: number | null }[]
  cache_dir: string
  logs_dir: string
  measuring: boolean
  /** The part being cleared now. */
  clearing: CleanupPart | null
  /** The part the last clearing finished without an error. */
  done: CleanupPart | null
  error: { part: CleanupPart; text: string } | null
}

/** A MurCHAT friend (src-tauri/src/launcher/murchat.rs). */
export interface MurchatFriend {
  id: string
  name: string
  handle: string
  status: "online" | "idle" | "dnd" | "offline" | string
  playing: boolean
  joinable: boolean
  /** The party invite: pending (waits for the lobby), sent, joining, declined, expired, failed:<why>. */
  invite: string | null
  /** Their picture (a 64x64 data URL from MurCHAT), once it came. */
  avatar?: string | null
  /** Not a friend: from this shared MurCHAT server, playing now. */
  via?: string
  /** Asking to join their lobby: asking, granted, denied, expired, failed:<why>. */
  join?: string | null
}

/** MurCHAT on this PC, through its local channel. */
export interface MurchatView {
  /** off, waiting (MurCHAT not running), asking (MurCHAT asks), not_signed_in, on, revoked, denied. */
  state: string
  wanted: boolean
  use_nick: boolean
  error: string
  me: { name: string; tag: string; handle: string; avatar?: string | null } | null
  friends: MurchatFriend[]
  /** People from shared MurCHAT servers playing now with an open lobby (not friends). */
  players?: MurchatFriend[]
  /** Who last asked to join this player's lobby, and whether the launcher let them in. */
  asked_in?: { from: string; let_in: boolean } | null
  /** The last invite the player took in MurCHAT: the window starts the game for it. */
  join: { seq: number; from: string; lobby: string; state: string } | null
  /** Crash reports to the developer: ask (nothing goes until the player says), always, never. */
  reports: "ask" | "always" | "never"
  /** A report made after a crash, waiting for the player's yes. */
  report_ask: { seq: number; summary: string } | null
  /** sending, sent, deleted, failed:<why>, or empty. */
  report_state: string
  /** The game's log after a start without a crash, to the developer: ask, always, never. */
  sessions?: "ask" | "always" | "never"
  /** That log, waiting for the player's yes. */
  session_ask?: { seq: number; summary: string } | null
  /** A test launcher (built with `testbuild`): it can simulate a crash. */
  test?: boolean
  /** Why invites wait for the lobby (empty: they do not). */
  waiting?: string
  /** The one online switch (LinkoArts Online): on, and its work (installing, failed:<why>). */
  online?: boolean
  online_job?: string
  /** Signed in at all: through the MurCHAT app (`state` on) or the browser (`web`). */
  signed_in?: boolean
  /** Signing in through the browser, without the MurCHAT app (murchat_web.rs). */
  web?: MurchatWeb
}

/** The browser's sign-in: where it is, the short code and its page, who signed in. */
export interface MurchatWeb {
  /** off, browser (waiting for the browser), code (the short code shown), checking, on, failed. */
  stage: "off" | "browser" | "code" | "checking" | "on" | "failed"
  /** Why it failed: denied, expired, revoked, or the server's word. */
  error: string
  user_code?: string | null
  verify_url?: string | null
  me?: { name: string; tag: string; handle: string } | null
}

/** A mod of PortWatch's list (src-tauri/src/launcher/portwatch.rs). */
export interface PortwatchMod {
  /** The id the launcher installs it by; one of the catalogue's when `ours`. */
  id: string
  ours: boolean
  name: string
  repo: string
  category: string
  lead: string | null
  /** The picture kept on disk, once fetched. */
  picture: string | null
  stars: number
  likes: number
  today: number
  licence: string | null
  release: string | null
  archived: boolean
  pushed: string | null
  works: { name: string; yes: number; n: number }[]
  /** Where it stands in the launcher (null for ours, whose own card says it). */
  state: { installed: string | null; latest: string | null; enabled: boolean; busy: boolean; error: string | null } | null
}

export interface PortwatchView {
  mods: PortwatchMod[]
  busy: boolean
  error: string | null
  updated: string | null
  read_at?: number
}

/** Making a server's RP pack ready before a start there (src-tauri/src/launcher/rp_pack.rs `status`). */
export interface PackStatus {
  state: "none" | "checking" | "downloading" | "ready" | "failed"
  got: number
  total: number
  version: number
  error: string
}

/** A server to pick at Play with online on (src-tauri/src/launcher/host.rs `servers`). */
export interface OnlineServer {
  name: string
  address: string
  code: string
  /** This PC's own server. */
  own: boolean
  /** LinkoArts' own server on MurCHAT's: always listed, not removable. */
  official?: boolean
  /** LinkoArts' RP server on MurCHAT's: always listed after it, not removable. */
  rp?: boolean
  online: boolean
  players: number | null
  max: number | null
  /** Who the player is signed in as there, and the Mur-token balance (`null`: not signed in). */
  account?: { name: string; mur_tokens: number | null } | null
}

/** A LinkoArts server's account panel (src-tauri/src/launcher/accounts.rs `view`). */
export interface OnlineAccountView {
  address: string
  official: boolean
  own: boolean
  /** The server is being asked (a sign-in or a refresh): ask again shortly. */
  busy: boolean
  /** Why the last sign-in or refresh failed, for the player. */
  error: string | null
  reachable: boolean | null
  /** The server's `welcome`, as last seen (`null`: not seen yet). */
  server: { name: string; motd: string; rules: string[]; accounts: "off" | "optional" | "required" } | null
  account: {
    name: string
    role: "player" | "admin"
    /** `password`: this launcher's form; `game`: the mod signed in (MurCHAT's token or its own). */
    via: "password" | "game" | ""
    /** A 30-day token is kept for it. */
    token: boolean
    mur_tokens: number | null
    money: number | null
  } | null
  murchat: { used: boolean; connected: boolean; problem: string | null }
}

/** The Online page (src-tauri/src/launcher/online.rs `view`). */
/** One of LinkoArts' servers on the Online page. */
export interface OnlineServerCard {
  name: string
  address: string
  /** Its `/status`: `up` answered, `down` did not, `checking` not asked yet. */
  status: { state: "up" | "down" | "checking"; players: number | null; max: number | null; checking: boolean }
  /** The game is pointed at it. */
  chosen: boolean
}

export interface OnlinePageView {
  server: OnlineServerCard
  /** LinkoArts' RP server (a server of its own: its saves, its RP pack). */
  rp_server: OnlineServerCard
  account: OnlineAccountView | null
  /** What the server sells, in the page's order: `title` is the server's own name (empty for the planned ones). */
  prices: { id: string; title: string; price: number }[]
  /** The prices are the server's catalogue (`false`: the planned ones, until it has said). */
  prices_from_server: boolean
  /** The online mod on this PC; `old`: older than a server of ours lets in. */
  mod: { installed: string | null; latest: string | null; release: number; min_release: number; old: boolean; enabled: boolean; busy: boolean; error: string | null }
}

/** LinkoArts Online's own server on this PC (src-tauri/src/launcher/host.rs). */
export interface HostView {
  running: boolean
  port: number
  code: string | null
  players: number
  max: number
  /** This PC's addresses on its own network. */
  local: string[]
  log: string[]
}

export interface ModsView {
  mods: ModView[]
  build_installed: boolean
  multi: { enabled: boolean; lobby_code: string; name: string; public_lobby?: boolean; server?: string; account_server?: string | null; status: MultiStatus | null }
  /** Whether the online panels are shown: not in a single-player launcher without online. */
  online?: boolean
  murchat: MurchatView
}

/** What a job's stage is about (src-tauri/src/launcher/view.rs, `stage_kind`). */
export type StageKind =
  | "none"
  | "playing"
  | "downloading"
  | "building"
  | "warming"
  | "installing_tools"
  | "uninstalling"
  | "moving"
  | "importing"
  | "other"

export interface LogView {
  from: number
  lines: string[]
  omitted: number
}

export interface SaveOption {
  title: string
  detail: string
  kind: "continue" | "fresh" | "copy"
  path: string | null
  source: string | null
}

export interface SavesList {
  has_current: boolean
  this_build: SaveOption[]
  other_builds: SaveOption[]
  favorites: SaveOption[]
}

/** A copy of the game saves the launcher made by itself (save_backups.rs), as `save_backups` lists it. */
export interface SaveBackup {
  name: string
  /** When, by the player's clock (null where the system cannot say). */
  time: string | null
  reason: "online" | "rp" | "daily" | "restore" | string
  /** The modes it has the saves of: `single`, `online`, `rp`. */
  folders: string[]
  bytes: number
}

export interface PlayChoice {
  options: { title: string; detail: string }[]
  recommended: number | null
}

export type PlayNext = { next: "presets"; choice: PlayChoice } | { next: "saves" } | { next: "started" }

export type SaveChoice = { kind: "continue" } | { kind: "fresh" } | { kind: "copy"; path: string }

/** Everything the window can ask the launcher to do (src-tauri/src/launcher/actions.rs). */
/** A problem report: the GitHub issue links and the full text (src-tauri/src/report.rs). */
export interface ReportView {
  title: string
  text: string
  launcher_url: string
  build_url: string | null
}

/** Disk use of the workspace (src-tauri/src/storage.rs). Sizes are in bytes. */
export interface StorageView {
  total_bytes: number
  other_bytes: number
  free_bytes: number | null
  projects: {
    slug: string
    /** The repo to pass back to clear_cache / clear_previous. */
    repo: string
    label: string
    sources: number
    builds: number
    previous: number
    cache: number
    /** Saves and profiles: kept, never cleared. */
    saves: number
  }[]
  /** The graphics drivers' own shader caches (NVIDIA, AMD, Direct3D), outside the launcher. */
  driver_cache_bytes?: number
  /** Of the drivers' caches, what was not written for two weeks: cleared without rebuilding the played build's shaders. */
  stale_driver_bytes?: number
  /** The shader caches of builds no longer played: their size and folder names. */
  stale_builds_bytes?: number
  stale_builds?: string[]
  /** Whether the launcher offers to clear the old caches by itself (it never clears unasked). */
  autoclean?: boolean
  /** Windows' page file on the system drive, when it could be read. */
  page_file_bytes?: number | null
}

/** An add-on for a project, as the `addons` action lists it (src-tauri/src/launcher/actions.rs, AddonView). */
export interface AddonView {
  id: string
  name: string
  summary: string
  /** What turning it on changes, shown before the player confirms. */
  warning: string
  source: string
  source_url: string | null
  /** The porting guide, for a project the patches don't fit. */
  guide_url: string | null
  /** The commit the patches were cut against. */
  base: string | null
  /** `NAME=value` lines. */
  switches: string[]
  on: boolean
  /** Whether the project's history has `base`; null when that can't be told (not installed). */
  fits: boolean | null
}

/** The warnings a player must accept before a risky step. Mirrors the Rust whitelist. */
export type ResponsibilityId = "import-repo" | "agent-access" | "agent-patch"

export type Action =
  | { type: "select"; repo: string | null }
  | { type: "refresh_projects" }
  | { type: "reset_personal_fps"; repo: string }
  | { type: "set_include_exact60_fps"; include: boolean }
  | { type: "set_gpu_filter"; value: number }
  | { type: "set_list_options"; show_nuked: boolean; sort: number; tier: number }
  | { type: "report"; repo: string }
  | { type: "diagnostic_summary"; repo: string }
  | { type: "open_link"; url: string }
  | { type: "open_app_control" }
  | { type: "set_spec"; ram_gb: number | null; vram_gb: number | null }
  | { type: "check_repo"; repo: string }
  | { type: "install"; repo: string }
  | { type: "later"; repo: string; remote: string }
  | { type: "play"; repo: string }
  | { type: "confirm_preset"; repo: string; index: number | null }
  | { type: "start_with_save"; repo: string; choice: SaveChoice }
  | { type: "warm"; repo: string }
  | { type: "fix"; repo: string }
  | { type: "clear_shader_cache"; repo: string }
  | { type: "rollback"; repo: string }
  | { type: "set_update_warning"; show: boolean }
  | { type: "set_save_protection"; enabled: boolean }
  | { type: "set_agent_access"; enabled: boolean }
  | { type: "set_controller_keys"; on: boolean }
  | { type: "set_controller_key"; control: string; key: number | null }
  | { type: "acknowledge"; id: ResponsibilityId }
  | { type: "trust_project"; repo: string }
  | { type: "uninstall"; repo: string }
  | { type: "stop" }
  | { type: "remove_custom"; repo: string }
  | { type: "add_repo_link"; link: string }
  | { type: "import_build_zip"; path: string }
  | { type: "dismiss_import_error" }
  | { type: "dismiss_crash" }
  | { type: "cleanup" }
  | { type: "clear_part"; part: CleanupPart }
  | { type: "mods" }
  | { type: "install_mod"; id: string }
  | { type: "set_mod_enabled"; id: string; enabled: boolean }
  | { type: "remove_mod"; id: string }
  | { type: "set_multi"; enabled: boolean; lobby_code: string; name: string }
  | { type: "set_multi_server"; server: string }
  | { type: "host_server"; on: boolean; code: string; port: number }
  | { type: "host_status" }
  | { type: "online_servers" }
  | { type: "foreign_mods"; server: string }
  | { type: "put_foreign_mods_aside"; server: string }
  | { type: "prepare_pack"; server: string }
  | { type: "pack_status"; server: string }
  | { type: "retry_ready" }
  | { type: "add_online_server"; name: string; address: string; code: string }
  | { type: "remove_online_server"; address: string }
  | { type: "online_account"; address: string; refresh?: boolean }
  | { type: "online_sign_in"; address: string; name: string; password: string; register: boolean }
  | { type: "online_sign_out"; address: string }
  | { type: "online_page"; refresh?: boolean }
  | { type: "online_top_up" }
  | { type: "open_murchat" }
  | {
      type: "murchat"
      what: "connect" | "disconnect" | "nick" | "invite" | "clear_party" | "report_send" | "report_drop" | "reports_ask" | "reports_always" | "reports_never" | "session_send" | "session_drop" | "sessions_ask" | "sessions_always" | "sessions_never" | "reports_delete" | "simulate_crash" | "join_yes" | "join_no" | "online" | "online_prepare" | "join_friend"
      on?: boolean
      ids?: string[]
    }
  /** Signing in through the browser (murchat_web.rs). */
  | { type: "murchat_web"; what: "browser" | "code" | "cancel" | "sign_out" }
  | { type: "install_tools" }
  | { type: "set_game_dir"; path: string }
  | { type: "find_game_files" }
  | { type: "cancel_find_game_files" }
  | {
      type: "set_settings"
      patch: Partial<{ warm_before_play: boolean; warm_pipelines: boolean; launch_args: string; extra_env: string; proxy_url: string }>
    }
  | { type: "set_default_graphics"; graphics: Graphics }
  | { type: "set_project_graphics"; repo: string; graphics: Graphics | null }
  | { type: "set_project_keep_game_settings"; repo: string; value: boolean }
  | { type: "set_project_args"; repo: string; value: string | null }
  | { type: "set_project_branch"; repo: string; value: string | null }
  | { type: "set_project_switches"; repo: string; value: string | null }
  | { type: "apply_advice"; repo: string; id: string }
  | { type: "set_script_option"; repo: string; option: keyof ScriptOptions; enabled: boolean }
  | { type: "addons"; repo: string }
  | { type: "addon_set"; repo: string; id: string; on: boolean; confirmed?: boolean }
  | { type: "set_project_notes"; repo: string; notes: string }
  | { type: "save_preset"; repo: string; name: string; include_switches: boolean }
  | { type: "apply_preset"; repo: string; name: string | null }
  | { type: "delete_preset"; repo: string; name: string }
  | { type: "import_preset_file"; repo: string; path: string }
  | { type: "import_preset_text"; repo: string; text: string }
  | { type: "export_preset"; name: string; path: string }
  | { type: "preset_text"; name: string }
  | { type: "detected_preset"; repo: string }
  | { type: "choose_install_dir"; path: string }
  | { type: "use_default_install_dir" }
  | { type: "choose_cache_dir"; path: string }
  | { type: "use_default_cache_dir" }
  | { type: "choose_saves_dir"; path: string }
  | { type: "use_default_saves_dir" }
  | { type: "confirm_move"; answer: "move" | "keep" | "cancel" }
  | { type: "open"; what: "project_folder" | "backgrounds" | "workspace" | "update" | "cache" | "saves"; repo?: string }
  | { type: "export_log"; path: string; repo?: string }
  | { type: "check_update" }
  | { type: "download_update" }
  | { type: "restart_to_update" }
  | { type: "saves_list"; repo: string }
  | { type: "checkpoint"; name: string; source: string }
  | { type: "import_save_zip"; path: string }
  | { type: "export_save"; source: string; path: string }
  | { type: "delete_save"; path: string }
  | { type: "accept_notice" }
  | { type: "storage_scan" }
  | { type: "clear_cache"; repo: string }
  | { type: "get_nvidia_files" }
  | { type: "get_amd_files" }
  | { type: "set_fsr_dll"; path: string | null }
  | { type: "set_mac_runner"; runner: MacRunnerChoice }
  | { type: "clear_previous"; repo: string }
  | { type: "clear_driver_cache" }
  | { type: "set_language"; language: string | null }
  | { type: "set_system_languages"; languages: string[] }
  | { type: "set_linko_mode"; mode: LinkoMode }
  | { type: "linko_menu"; language: string }
  | { type: "set_linko_menu"; var: string; value: string | null }
  | { type: "reset_linko_menu" }
  | { type: "linko_nv_status"; again: boolean }
  | { type: "linko_settings_import"; path: string; apply: boolean; settings?: boolean; keys?: boolean; saves?: boolean }
  | { type: "linko_settings_export"; path: string; profile?: boolean }
  | { type: "clear_stale_caches" }
  | { type: "open_other_edition" }
  | { type: "keep_online" }
  | { type: "import_sp_saves"; when?: string }
  | { type: "set_cache_autoclean"; on: boolean }
  | { type: "forget_f10_import" }
  | { type: "portwatch_mods"; again: boolean }
  | { type: "raise_linko_tdr" }
  | { type: "linko_tdr_status" }
  | { type: "set_linko_nv_heap"; mb: number | null }
  | { type: "set_linko_mfg_unlocker"; path: string | null }
  | { type: "linko_mfg_status" }
  | { type: "linko_profile" }
  | { type: "set_linko_profile"; profile: "classic" | "modern" }
  | { type: "keymap" }
  | { type: "keymap_preview"; edits: KeyEdit[] }
  | { type: "save_keys"; edits: KeyEdit[] }
  | { type: "restore_keys"; name: string }
  | { type: "set_linko_input"; controls: "auto" | "mnk" | "pad"; prompts: "auto" | "xbox" | "playstation" | "keys" | "live" }
  | { type: "set_linko_key"; control: string; key: number | null }
  | { type: "set_linko_keys"; keys: Record<string, number> }
  | { type: "set_linko_version"; tag: string | null }
  | { type: "use_save"; repo: string; path: string }
  | { type: "save_backups" }
  | { type: "restore_save_backup"; name: string }

export interface UpdateNotes {
  base: string
  head: string
  url: string
  total: number
  files: number
  partial: boolean
  category: "maintenance" | "other"
  commits: { sha: string; title: string; parent_count: number }[]
  /** LinkoArts build: its releases' texts (Markdown, RELEASE.md) after the installed one, newest first; `text` null when only the number is known. */
  releases?: { version: string; text: string | null }[]
}

/** What a crash of LinkoArts build was (src-tauri/src/launcher/crash.rs); its advice is `linko.crash.kinds.<kind>`. */
export interface Crash {
  /** The exit code as the runner's status names it ("0x887a0005", "1"); null when the program did not start. */
  code: string | null
  kind: CrashKind
  /** What the log names of it: the runner's Error line, or the address the game stopped at. */
  detail: string | null
  /** The NVIDIA driver's shader heap at its 512 MiB, as the build said at the start. */
  small_heap: boolean
  /** Windows reset the GPU at its short timeout (TdrDelay), as the build said after the removal. */
  short_tdr: boolean
  /** The GPU was lost before the game showed a frame. */
  before_first_frame: boolean
  /** The launcher turned ViceMon off for the next start: the GPU was lost at the start with it in. */
  vicemon_off: boolean
  /** ViceMon was off by the launcher and the GPU was lost as early again: the cause is elsewhere. */
  vicemon_not_cause: boolean
  /** The mods the build loaded at the start, by its names (`ViceMon`), but ViceHook. */
  mods: string[]
}

export type CrashKind =
  | "device_lost"
  | "game_files"
  | "game_exe"
  | "game_version"
  | "watchdog"
  | "watchdog_start"
  | "resolution"
  | "dlaa"
  | "water"
  | "no_rt"
  | "old_cpu"
  | "amd_shaders"
  | "memory"
  | "stream_memory"
  | "runner"
  | "no_start"
  | "app_control"
  | "foreign"
  | "overlay_loop"
  | "disk_lost"
  | "heap_corruption"
  | "heap_corruption_driver"
  | "unknown"

/** The last change of F10's files (`settings.ini`, `menu_style.ini`, `controls.ini`) the launcher saw. */
export interface F10Sync {
  /** Goes up with every change: the window reads F10's settings, the key layout and the sets again. */
  generation: number
  /** `game`: the game (F10's Apply) or anything but the launcher; `launcher`: a change of its own. */
  from: "game" | "launcher" | ""
  file: string
  /** The game that runs takes changes while it plays (build 0.48.33 and newer). */
  live: boolean
}
