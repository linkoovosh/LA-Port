//! Mods for LinkoArts build (a build on larp): a catalogue the launcher ships, each mod taken from
//! its author's GitHub release, kept in the launcher's own folder, and copied into the build when
//! the game starts.
//!
//! larp loads every `.dll` / `.asi` in `<package>\mods` (and leaves the `.asi` beside
//! `ViceHook.dll` to ViceHook), and a `winmm.dll` / `xinput1_4.dll` beside its program. An update
//! or a clean reinstall of the build replaces its folder, so the mods are not kept there: they are
//! kept in `<workspace>\mods\<id>\files\` as `runner\...` (beside the program) and `mods\...` (the
//! package's mods folder), and [`deploy`] copies the enabled ones in before every start and takes
//! out what it copied before for mods since turned off. A setting file a mod ships (`.ini`) is
//! copied only where none is, and [`harvest`] brings the player's changes to it back after the game.
//!
//! Nothing here runs a mod: the game loads them. Each download is checked against the SHA-256
//! GitHub lists for the file.

use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::collections::{BTreeMap, BTreeSet};
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::{Duration, SystemTime};

/// Where in the build a file goes.
#[derive(Clone, Copy, Debug, PartialEq)]
enum Place {
    /// Beside the build's program (`runner\`).
    Runner,
    /// The package's `mods` folder, which larp loads.
    Mods,
}

impl Place {
    fn word(self) -> &'static str {
        match self {
            Place::Runner => "runner",
            Place::Mods => "mods",
        }
    }
}

/// What is taken out of a mod's release file.
#[derive(Clone, Copy, Debug)]
enum Take {
    /// The ZIP's folder of this name (at any depth), with everything in it, into `place`.
    Folder { folder: &'static str, place: Place },
    /// The ZIP folder holding `anchor`, with everything in it, into `place`/`sub`; files with an
    /// extension in `skip` are left out (installers and readmes).
    FolderOf {
        anchor: &'static str,
        place: Place,
        sub: &'static str,
        skip: &'static [&'static str],
    },
    /// The ZIP's folder of this name (at any depth), with everything in it, as `place`/`sub`.
    FolderAs {
        folder: &'static str,
        place: Place,
        sub: &'static str,
    },
    /// One file of the ZIP (its path ends so), as `name` in `place`.
    File {
        ends: &'static str,
        place: Place,
        name: &'static str,
    },
    /// The release file is the mod itself, as `name` in `place`.
    Asset { place: Place, name: &'static str },
    /// A mod from PortWatch's list without a recipe of ours: a release `.asi` as it is, or from a
    /// ZIP the folder of its shallowest `.asi` (else `.dll`) with what is beside it, into the
    /// package's `mods` folder (see [`plugins_plan`]).
    Plugins,
}

/// A mod of the catalogue.
#[derive(Debug)]
pub(crate) struct ModDef {
    pub id: &'static str,
    pub name: &'static str,
    /// Where its source and its author's notes are.
    pub source: &'static str,
    /// The repository whose releases carry the file (the source, or ours for one GitHub builds
    /// for us from that source).
    release_repo: &'static str,
    /// Only releases whose tag starts so (empty: any).
    tag_prefix: &'static str,
    asset_prefix: &'static str,
    asset_suffix: &'static str,
    take: &'static [Take],
    /// Files moved after unpacking (from, to), relative to the mod's files: a part of the mod
    /// that does not fit this build is put where it is not loaded.
    moves: &'static [(&'static str, &'static str)],
    /// Mods it needs; turning it on turns them on.
    pub requires: &'static [&'static str],
    /// Whether it talks to a server while playing.
    pub network: bool,
    pub licence: &'static str,
    /// Mods that cannot be on with it (two menus with multiplayer of their own); turning it on
    /// turns them off.
    pub conflicts: &'static [&'static str],
    /// Lines of its settings files set at install (file, key, value): a key of the build taken
    /// by the mod's default moved elsewhere. Settings files are copied into the build only while
    /// missing there, so a player's own change stays.
    ini: &'static [(&'static str, &'static str, &'static str)],
    /// Whether it opens its menu on F5, which the build also uses (on-foot mode).
    pub frees_f5: bool,
    /// Its author (GitHub account), and their repository of it: the card says "<mod> by
    /// <author>" with that link (ViceMon's author asked for it, issue #128 of 12 Dec 2026).
    pub author: &'static str,
    pub author_url: &'static str,
}

/// The catalogue, in the order the Mods tab shows it.
pub(crate) const CATALOGUE: &[ModDef] = &[
    ModDef {
        id: "kerosene-multi",
        name: "Kerosene Multi",
        source: "https://github.com/linkoovosh/Kerosene-multiplayer",
        // LinkoArts' version of Satanas1275's mod (branch `linkoarts` of our fork, CC BY-NC-SA 4.0,
        // free): Kerosene spawns shared, players' states for F10's Party, the status line on F3.
        // Releases v<author's version>-linkoarts.<n>, built by GitHub from the fork. Before 0.6.5:
        // the author's own releases (1.0.0, 1.0.1), and before those our mod-kerosene-multi-*.
        release_repo: "linkoovosh/Kerosene-multiplayer",
        tag_prefix: "v",
        asset_prefix: "kerosene-multi-",
        asset_suffix: ".zip",
        // Only the mod (the author's own ZIPs also carried a Kerosene.asi and ViceHook.dll, which
        // the Kerosene mod brings in its own newest release).
        take: &[
            Take::File {
                ends: "Multi.asi",
                place: Place::Mods,
                name: "Multi.asi",
            },
            Take::FolderAs {
                folder: "Multi",
                place: Place::Mods,
                sub: "Multi",
            },
        ],
        moves: &[],
        requires: &["kerosene"],
        network: true,
        licence: "CC BY-NC-SA 4.0",
        conflicts: &["menyoo"],
        ini: &[],
        frees_f5: false,
        author: "Satanas1275",
        author_url: "https://github.com/Satanas1275/Kerosene-multiplayer",
    },
    ModDef {
        id: "kerosene",
        name: "Kerosene",
        source: "https://github.com/ACDevkit/Kerosene",
        // LinkoArts' edition (MIT fork): ACDevkit's Kerosene with a LinkoArts Online server's locks
        // and the build's language by default; its releases are the author's with those changes.
        release_repo: "linkoovosh/Kerosene",
        tag_prefix: "",
        asset_prefix: "Kerosene-",
        asset_suffix: "-larp.zip",
        // Only the mods folder: larp loads ViceHook.dll from there itself, so the zip's
        // `bin\xinput1_4.dll` loader is not needed (and VISE's loader has that name).
        take: &[Take::Folder {
            folder: "mods",
            place: Place::Mods,
        }],
        moves: &[],
        requires: &[],
        network: false,
        licence: "MIT",
        conflicts: &["menyoo"],
        ini: &[],
        frees_f5: true,
        author: "ACDevkit",
        author_url: "https://github.com/ACDevkit/Kerosene",
    },
    ModDef {
        id: "vise",
        name: "VISE",
        source: "https://github.com/letilav0/VISE",
        release_repo: "letilav0/VISE",
        tag_prefix: "",
        asset_prefix: "VISE-Runner-Bundle-",
        asset_suffix: "-windows-x64.zip",
        take: &[Take::FolderOf {
            anchor: "vise_core.dll",
            place: Place::Runner,
            sub: "",
            skip: &["cmd", "ps1", "py", "sh", "md"],
        }],
        // Its mouse and keyboard bridge makes a second pad of the keys: the build has its own.
        moves: &[(
            "runner/plugins/vise-mnk.asi",
            "runner/plugins/disabled/vise-mnk.asi",
        )],
        requires: &[],
        network: false,
        licence: "MIT",
        conflicts: &[],
        ini: &[],
        frees_f5: false,
        author: "letilav0",
        author_url: "https://github.com/letilav0/VISE",
    },
    ModDef {
        id: "modmee",
        name: "Modmee Character Editor",
        source: "https://github.com/Modmee/modmee-character-editor",
        release_repo: "Modmee/modmee-character-editor",
        tag_prefix: "",
        asset_prefix: "ModmeeCharacterEditor-",
        asset_suffix: ".zip",
        take: &[Take::FolderOf {
            anchor: "modmee.asi",
            place: Place::Runner,
            sub: "plugins",
            // Its .txt files are its own data (14 Dec 2026, Modmee 0.31.21): `modmee_people.txt`,
            // the list of "Any person" (about 1,400 models, the list was empty without it), and
            // `modmee_controls_default*.txt`, its sliders ("No slider list found" without them).
            skip: &["md", "cmd"],
        }],
        moves: &[],
        requires: &["vise"],
        network: false,
        licence: "GPL-3.0",
        conflicts: &[],
        ini: &[],
        frees_f5: true,
        author: "Modmee",
        author_url: "https://github.com/Modmee/modmee-character-editor",
    },
    ModDef {
        id: "protagonist-swap",
        name: "Protagonist Swap",
        source: "https://github.com/Sweet-Victory/protagonist-swap-mod",
        release_repo: "Sweet-Victory/protagonist-swap-mod",
        tag_prefix: "",
        asset_prefix: "ProtagonistSwapMod-",
        asset_suffix: ".zip",
        take: &[Take::File {
            ends: "for-CNF/winmm.dll",
            place: Place::Runner,
            name: "winmm.dll",
        }],
        moves: &[],
        requires: &[],
        network: false,
        licence: "GPL-3.0",
        conflicts: &[],
        ini: &[],
        frees_f5: true,
        author: "Sweet-Victory",
        author_url: "https://github.com/Sweet-Victory/protagonist-swap-mod",
    },
    ModDef {
        id: "vicemon",
        name: "ViceMon",
        source: "https://github.com/PEVsufferer/ViceMon",
        release_repo: "PEVsufferer/ViceMon",
        tag_prefix: "",
        // From 1.1.0 the plugin comes in a ZIP (ViceMon-v<version>-win64.zip, ViceMon.asi at its
        // root); 1.0.1 has the same ZIP next to its loose file.
        asset_prefix: "ViceMon-",
        asset_suffix: "-win64.zip",
        take: &[Take::File {
            ends: "ViceMon.asi",
            place: Place::Mods,
            name: "ViceMon.asi",
        }],
        moves: &[],
        requires: &[],
        network: false,
        licence: "GPL-3.0",
        conflicts: &[],
        ini: &[],
        frees_f5: false,
        author: "PEVsufferer",
        author_url: "https://github.com/PEVsufferer/ViceMon",
    },
    ModDef {
        id: "menyoo",
        name: "Menyoo DX12",
        source: "https://github.com/joeplenty/menyoo-dx12",
        release_repo: "joeplenty/menyoo-dx12",
        tag_prefix: "",
        asset_prefix: "Menyoo-DX12-",
        asset_suffix: "-Windows-x64.zip",
        // In the build's mods folder, as its author says for a runner's mods folder: the core
        // renamed (not a dxgi.dll proxy) and its menyooStuff folder beside it. The installer,
        // the preview program and the relay server are left out.
        take: &[
            Take::File {
                ends: "dxgi.dll",
                place: Place::Mods,
                name: "MenyooDX12.dll",
            },
            Take::FolderAs {
                folder: "menyooStuff",
                place: Place::Mods,
                sub: "menyooStuff",
            },
        ],
        moves: &[],
        requires: &[],
        network: true,
        // All of it MIT since its 4.x (its README of 20 Dec 2026: "100% open-source").
        licence: "MIT",
        conflicts: &["kerosene", "kerosene-multi"],
        // It opens on F7, which turns first person on and off in the build.
        ini: &[("mods/menyooStuff/menyooConfig.ini", "open_key", "F3")],
        frees_f5: false,
        author: "joeplenty",
        author_url: "https://github.com/joeplenty/menyoo-dx12",
    },
    ModDef {
        id: "meritline",
        name: "Meritline",
        source: "https://github.com/iamdopamine/Meritline",
        release_repo: "iamdopamine/Meritline",
        tag_prefix: "",
        asset_prefix: "Achievements",
        asset_suffix: ".dll",
        take: &[Take::Asset {
            place: Place::Mods,
            name: "Achievements.dll",
        }],
        moves: &[],
        requires: &[],
        network: false,
        // No licence in its repository (21 Dec 2026): the card says so.
        licence: "",
        conflicts: &[],
        ini: &[],
        frees_f5: false,
        author: "iamdopamine",
        author_url: "https://github.com/iamdopamine/Meritline",
    },
];

pub(crate) fn find(id: &str) -> Option<&'static ModDef> {
    CATALOGUE.iter().find(|m| m.id == id).or_else(|| {
        if id.starts_with(COMMUNITY_PREFIX) {
            super::portwatch::register_cached();
            COMMUNITY
                .lock()
                .unwrap()
                .iter()
                .copied()
                .find(|m| m.id == id)
        } else {
            None
        }
    })
}

/// The ids of mods taken from PortWatch's list start so.
pub(crate) const COMMUNITY_PREFIX: &str = "pw-";

/// Mods from PortWatch's list the launcher has made a definition for (each once, for the run).
static COMMUNITY: Mutex<Vec<&'static ModDef>> = Mutex::new(Vec::new());

/// The id of the mod in the GitHub repository `repo` (`owner/name`) from PortWatch's list.
pub(crate) fn community_id(repo: &str) -> String {
    let slug: String = repo
        .chars()
        .map(|c| {
            if c.is_ascii_alphanumeric() {
                c.to_ascii_lowercase()
            } else {
                '-'
            }
        })
        .collect();
    format!("{COMMUNITY_PREFIX}{slug}")
}

/// Whether one of the launcher's own mods comes from `repo` (it is shown with its own card).
pub(crate) fn ours(repo: &str) -> Option<&'static str> {
    let url = format!("https://github.com/{repo}").to_ascii_lowercase();
    CATALOGUE
        .iter()
        .find(|m| m.source.to_ascii_lowercase() == url || m.release_repo.eq_ignore_ascii_case(repo))
        .map(|m| m.id)
}

/// The definition of the mod of PortWatch's list in `repo`: its newest release's `.asi`, or the
/// `.asi` / `.dll` of its ZIP, into the package's mods folder ([`Take::Plugins`]).
pub(crate) fn community_def(
    repo: &str,
    name: &str,
    licence: &str,
    network: bool,
) -> &'static ModDef {
    let id = community_id(repo);
    let mut defs = COMMUNITY.lock().unwrap();
    if let Some(def) = defs.iter().find(|d| d.id == id) {
        return def;
    }
    let leak = |text: String| -> &'static str { Box::leak(text.into_boxed_str()) };
    let def: &'static ModDef = Box::leak(Box::new(ModDef {
        id: leak(id),
        name: leak(name.to_owned()),
        source: leak(format!("https://github.com/{repo}")),
        release_repo: leak(repo.to_owned()),
        tag_prefix: "",
        asset_prefix: "",
        asset_suffix: "",
        take: &[Take::Plugins],
        moves: &[],
        requires: &[],
        network,
        licence: leak(licence.to_owned()),
        conflicts: &[],
        ini: &[],
        frees_f5: false,
        author: leak(repo.split('/').next().unwrap_or_default().to_owned()),
        author_url: leak(format!("https://github.com/{repo}")),
    }));
    defs.push(def);
    def
}

/// Files a release ZIP of a PortWatch mod holds that are not the mod: notes, installers, scripts,
/// and the loaders the build does not need (it loads `.asi` itself).
fn not_plugin(rel: &str) -> bool {
    let lower = rel.to_ascii_lowercase();
    let file = lower.rsplit('/').next().unwrap_or(&lower);
    matches!(
        extension(&lower).as_str(),
        "exe" | "msi" | "md" | "txt" | "pdf" | "url" | "bat" | "cmd" | "ps1" | "sh" | "lnk" | "pdb"
    ) || matches!(
        file,
        "winmm.dll"
            | "dinput8.dll"
            | "version.dll"
            | "xinput1_4.dll"
            | "dsound.dll"
            | "d3d12.dll"
            | "dxgi.dll"
    )
}

/// What [`Take::Plugins`] takes from a ZIP of `names`: the folder of its shallowest `.asi` (or,
/// with none, `.dll`) and everything under it but [`not_plugin`] files, into `mods/`.
fn plugins_plan(names: &[String]) -> Vec<(String, String)> {
    let with = |ext: &str| {
        names
            .iter()
            .filter(|n| extension(n) == ext && !not_plugin(n))
            .min_by_key(|n| n.matches('/').count())
            .cloned()
    };
    let Some(anchor) = with("asi").or_else(|| with("dll")) else {
        return Vec::new();
    };
    let base = anchor
        .rsplit_once('/')
        .map(|(dir, _)| format!("{dir}/"))
        .unwrap_or_default();
    names
        .iter()
        .filter(|n| n.starts_with(&base) && !not_plugin(n))
        .map(|n| (format!("mods/{}", &n[base.len()..]), n.clone()))
        .collect()
}

/// Files a mod ships that the player (or the mod itself) changes: copied in only where none is,
/// never taken out, and brought back after the game.
fn is_setting(rel: &str) -> bool {
    let lower = rel.to_ascii_lowercase();
    lower.ends_with(".ini") || lower.ends_with(".cfg")
}

// ---------------------------------------------------------------------------------------------
// The launcher's own folder for mods.

fn root() -> PathBuf {
    super::workspace().join("mods")
}

/// Whether a mod is on and installed.
pub(crate) fn mod_on(id: &str) -> bool {
    enabled().contains(id) && installed(id)
}

fn files_dir(id: &str) -> PathBuf {
    root().join(id).join("files")
}

fn record_file(id: &str) -> PathBuf {
    root().join(id).join("mod.json")
}

fn enabled_file() -> PathBuf {
    root().join("enabled.json")
}

fn deployed_file() -> PathBuf {
    root().join("deployed.json")
}

/// The files the launcher's own mods put in the build at the last start (`mods/...`,
/// `runner/...`), lower case: none of them is a player's own.
pub(crate) fn deployed_files() -> std::collections::BTreeSet<String> {
    std::fs::read_to_string(deployed_file())
        .ok()
        .and_then(|text| serde_json::from_str::<Vec<String>>(&text).ok())
        .unwrap_or_default()
        .into_iter()
        .map(|rel| rel.replace('\\', "/").to_ascii_lowercase())
        .collect()
}

/// What is installed of a mod.
#[derive(Clone, Debug, Default, Serialize, Deserialize)]
struct Record {
    tag: String,
    asset: String,
    sha256: String,
    /// The files, as `runner/...` and `mods/...`.
    files: Vec<String>,
    /// What the launcher took of the mod's file when it was installed ([`take_revision`]): an
    /// older one is installed again before the next start, though its version is the newest.
    #[serde(default)]
    take: u32,
}

/// The launcher's way of taking a mod from its file, counted up when it takes more: 1, Modmee's
/// .txt files (14 Dec 2026: "Any person" was empty, its list left out); then every mod's licence
/// and notice files in `mods/licenses/<id>/` (0.8.37: ViceMon's author, issue #128 — GPL-3.0 and
/// Dear ImGui's MIT notice must go with every copy).
fn take_revision(id: &str) -> u32 {
    match id {
        "modmee" => 2,
        _ => 1,
    }
}

/// Where a mod's licence and notice files go, in the build and the launcher's copy of the mod.
fn licences_dir(id: &str) -> String {
    format!("mods/licenses/{id}")
}

/// Whether a file of a mod's ZIP or release is a licence or a notice: LICENSE, LICENCE, COPYING,
/// NOTICE, THIRD_PARTY / THIRD-PARTY, OFL (fonts' licence), as text or none.
fn is_licence_name(path: &str) -> bool {
    let file = path.rsplit('/').next().unwrap_or(path).to_ascii_lowercase();
    let text = matches!(
        extension(&file).as_str(),
        "" | "txt" | "md" | "rtf" | "html"
    );
    // `LICENSE` has no dot; `LICENSE-MinHook.txt` and `OFL-Oswald.txt` have one.
    let stem = if file.contains('.') && !extension(&file).is_empty() {
        file.rsplit_once('.')
            .map_or(file.as_str(), |(stem, _)| stem)
    } else {
        file.as_str()
    };
    text && [
        "license",
        "licence",
        "copying",
        "notice",
        "third_party",
        "third-party",
        "thirdparty",
        "ofl",
    ]
    .iter()
    .any(|word| stem.starts_with(word))
}

/// The licence and notice files of a mod's ZIP, each into `mods/licenses/<id>/` by its name (a
/// second of the same name gets its folder's name before it): (where it goes; the ZIP path).
fn licence_plan(id: &str, names: &[String]) -> Vec<(String, String)> {
    let mut out: Vec<(String, String)> = Vec::new();
    let mut taken = BTreeSet::new();
    let mut found: Vec<&String> = names.iter().filter(|n| is_licence_name(n)).collect();
    found.sort_by_key(|n| (n.matches('/').count(), n.to_ascii_lowercase()));
    for n in found {
        let file = n.rsplit('/').next().unwrap_or(n);
        let mut name = file.to_owned();
        if !taken.insert(name.to_ascii_lowercase()) {
            let folder = n.rsplit('/').nth(1).unwrap_or("more");
            name = format!("{folder}-{file}");
            if !taken.insert(name.to_ascii_lowercase()) {
                continue;
            }
        }
        out.push((format!("{}/{name}", licences_dir(id)), n.clone()));
    }
    out
}

fn record(id: &str) -> Option<Record> {
    let text = std::fs::read_to_string(record_file(id)).ok()?;
    serde_json::from_str(&text).ok()
}

fn installed(id: &str) -> bool {
    record(id).is_some() && files_dir(id).is_dir()
}

fn enabled() -> BTreeSet<String> {
    std::fs::read_to_string(enabled_file())
        .ok()
        .and_then(|text| serde_json::from_str::<Vec<String>>(&text).ok())
        .unwrap_or_default()
        .into_iter()
        .filter(|id| find(id).is_some() || (id.starts_with(COMMUNITY_PREFIX) && installed(id)))
        .collect()
}

fn save_enabled(set: &BTreeSet<String>) -> Result<(), String> {
    std::fs::create_dir_all(root()).map_err(|error| error.to_string())?;
    let list: Vec<&String> = set.iter().collect();
    std::fs::write(
        enabled_file(),
        serde_json::to_string_pretty(&list).unwrap_or_default(),
    )
    .map_err(|error| error.to_string())
}

// ---------------------------------------------------------------------------------------------
// GitHub: the newest release of a mod and its file.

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
    browser_download_url: String,
    #[serde(default)]
    digest: Option<String>,
}

/// A release file of a mod.
#[derive(Clone, Debug)]
struct Found {
    tag: String,
    asset: String,
    size: u64,
    url: String,
    sha256: Option<String>,
    /// Its name in the MurCHAT mirror's list (`mod:<name>`); empty: the mod's id.
    mirror: String,
    /// The repository it comes from (`owner/name`): its LICENSE at `tag` when the file has none.
    repo: String,
    /// The release's licence and notice files beside the mod's own (Meritline's LICENSE-MinHook,
    /// OFL-...): name, address, size.
    licences: Vec<(String, String, u64)>,
}

fn agent() -> ureq::Agent {
    ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(20))
        .timeout_read(Duration::from_secs(60))
        .user_agent(crate::brand::USER_AGENT)
        .build()
}

/// Which file of a release a PortWatch mod is taken from: a loose `.asi` first, then a ZIP that
/// is not the source code; none else (installers and the like are left to the player).
fn plugin_asset(assets: &[ApiAsset]) -> Option<usize> {
    let lower = |a: &ApiAsset| a.name.to_ascii_lowercase();
    assets
        .iter()
        .position(|a| lower(a).ends_with(".asi"))
        .or_else(|| {
            assets.iter().position(|a| {
                let n = lower(a);
                n.ends_with(".zip")
                    && !["source", "src", "corresponding", "symbols", "pdb"]
                        .iter()
                        .any(|w| n.contains(w))
            })
        })
}

/// The newest release of `def` that carries its file.
/// The newest release of `def` with its file, by version (`release_order`): GitHub's own order
/// is not the versions' (it listed the online mod's .9 before .12).
#[cfg(test)]
fn pick(def: &ModDef, releases: Vec<ApiRelease>) -> Option<Found> {
    pick_within(def, releases, None)
}

/// [`pick`] among the releases no newer than `ceiling` (the newest checked with the build).
fn pick_within(def: &ModDef, releases: Vec<ApiRelease>, ceiling: Option<&str>) -> Option<Found> {
    let generic = matches!(def.take, [Take::Plugins]);
    let found: Vec<(String, Found)> = releases
        .into_iter()
        .filter(|r| !r.draft && r.tag_name.starts_with(def.tag_prefix))
        .filter(|r| ceiling.is_none_or(|c| crate::release_order::not_newer(&r.tag_name, c)))
        .filter_map(|r| {
            let mut assets = r.assets;
            let at = if generic {
                plugin_asset(&assets)?
            } else {
                assets.iter().position(|a| {
                    a.name.starts_with(def.asset_prefix) && a.name.ends_with(def.asset_suffix)
                })?
            };
            let asset = assets.swap_remove(at);
            let sha256 = asset
                .digest
                .as_deref()
                .and_then(|d| d.strip_prefix("sha256:"))
                .map(str::to_ascii_lowercase);
            Some((
                r.created_at,
                Found {
                    tag: r.tag_name,
                    asset: asset.name,
                    size: asset.size,
                    url: asset.browser_download_url,
                    sha256,
                    mirror: String::new(),
                    repo: String::new(),
                    licences: assets
                        .iter()
                        .filter(|a| is_licence_name(&a.name) && a.size <= MAX_LICENCE)
                        .filter(|a| clean(&a.name).is_some_and(|n| !n.contains('/')))
                        .map(|a| (a.name.clone(), a.browser_download_url.clone(), a.size))
                        .collect(),
                },
            ))
        })
        .collect();
    crate::release_order::newest(found, |(_, f)| f.tag.as_str(), |(at, _)| at.as_str())
        .map(|(_, f)| f)
}

/// The newest release of `def`: from GitHub, or when GitHub could not be read, from the MurCHAT
/// mirror's signed list (`url` empty: [`download`] takes it from the mirror).
fn look_up(def: &ModDef) -> Result<Found, String> {
    // LinkoArts' Kerosene where there is online, and under the online mod, which needs it.
    let ours = super::solo::online() || (installed(MULTI) && enabled().contains(MULTI));
    let (repo, name) = source(def, ours);
    let ceiling = ceiling(name);
    let mut found = match look_up_github(def, repo, ceiling.as_deref()) {
        Ok(found) => found.ok_or_else(|| {
            msg!(
                "{name} has no release file for this build yet.",
                name = def.name
            )
        }),
        Err(error) => match crate::mirror::item(&format!("mod:{name}")) {
            // Only a file this launcher takes the mod from (an older mirror list may still name
            // a file of another shape, e.g. ViceMon's loose .asi of 1.0.1), and no newer than
            // the newest checked with the build.
            Ok(item)
                if item.size <= MAX_DOWNLOAD
                    && item.file.starts_with(def.asset_prefix)
                    && item.file.ends_with(def.asset_suffix)
                    && ceiling
                        .as_deref()
                        .is_none_or(|c| crate::release_order::not_newer(&item.tag, c)) =>
            {
                Ok(Found {
                    tag: item.tag,
                    asset: item.file,
                    size: item.size,
                    url: String::new(),
                    sha256: Some(item.sha256),
                    mirror: String::new(),
                    repo: String::new(),
                    licences: Vec::new(),
                })
            }
            _ => Err(error),
        },
    }?;
    found.mirror = format!("mod:{name}");
    found.repo = repo.to_owned();
    Ok(found)
}

/// GitHub's newest release of `def` in `repo` (no newer than `ceiling`): an error when GitHub
/// could not be read, none when it has no release with the mod's file.
fn look_up_github(
    def: &ModDef,
    repo: &str,
    ceiling: Option<&str>,
) -> Result<Option<Found>, String> {
    let url = format!("https://api.github.com/repos/{repo}/releases?per_page=30");
    let body = release_list(&url)?;
    let releases: Vec<ApiRelease> = serde_json::from_str(&body)
        .map_err(|error| msg!("GitHub sent something unreadable: {error}."))?;
    Ok(pick_within(def, releases, ceiling))
}

/// Kerosene's author's own releases: the single-player launcher's Kerosene.
const KEROSENE_AUTHOR: &str = "ACDevkit/Kerosene";

/// Where a mod is taken from here: the repository of its releases and its name in the MurCHAT
/// mirror's list (`mod:<name>`) and in the table of checked versions. Kerosene of a launcher
/// without online (and without the online mod on: `ours` false) is its author's (the owner's
/// word of 20 Dec 2026): LinkoArts' edition is for our servers (their locks) and the online mod
/// (its wear_item), as `kerosene-solo`.
fn source(def: &ModDef, ours: bool) -> (&'static str, &'static str) {
    if def.id == "kerosene" && !ours {
        (KEROSENE_AUTHOR, "kerosene-solo")
    } else {
        (def.release_repo, def.id)
    }
}

/// The newest version of each mod checked with a series of the build, by its name in the
/// mirror (`source`): the launcher installs none newer (the owner's word of 20 Dec 2026: a new
/// version reaches players only once checked). The MurCHAT mirror's signed list carries this
/// table (`tested`) and is taken over this one when it can be read; this one is for when it
/// cannot. A mod not named has none: LinkoArts' own (the online mod, our Kerosene), released
/// for the build already.
const TESTED: &[(&str, &[(&str, &str)])] = &[(
    "v0.49",
    &[
        ("kerosene-solo", "v0.11.1-alpha"),
        ("vise", "v0.9.1"),
        ("modmee", "v0.41.1"),
        ("protagonist-swap", "alpha-2.3"),
        ("vicemon", "v1.2.0"),
        ("menyoo", "v4.3.2"),
        ("meritline", "v1.7.0"),
    ],
)];

/// The ceiling of the mod named `name` for the installed build: the mirror's table, else ours.
fn ceiling(name: &str) -> Option<String> {
    let built_in: crate::mirror::Tested = TESTED
        .iter()
        .map(|(series, mods)| {
            let mods = mods
                .iter()
                .map(|(n, t)| ((*n).to_owned(), (*t).to_owned()))
                .collect();
            ((*series).to_owned(), mods)
        })
        .collect();
    let table = crate::mirror::tested().unwrap_or(built_in);
    ceiling_in(&table, super::linko::installed_tag().as_deref(), name)
}

/// The ceiling of `name` in `table` for the build `build`: the series the build's tag is of
/// (`v0.49` for `v0.49.6`); else the newest series older than the build (a new build keeps
/// what was checked before until its own list is out); with no build, the newest series.
fn ceiling_in(table: &crate::mirror::Tested, build: Option<&str>, name: &str) -> Option<String> {
    let of_build =
        |series: &str| build.is_some_and(|b| b == series || b.starts_with(&format!("{series}.")));
    let series = table.keys().find(|series| of_build(series)).or_else(|| {
        let older: Vec<&String> = table
            .keys()
            .filter(|series| build.is_none_or(|b| crate::release_order::not_newer(series, b)))
            .collect();
        crate::release_order::newest(older, |s| s.as_str(), |_| "")
    })?;
    table.get(series)?.get(name).cloned()
}

/// A repository's list of releases as GitHub last sent it, with its ETag.
#[derive(Clone, Debug, Default, Serialize, Deserialize)]
#[serde(default)]
struct Listed {
    etag: String,
    body: String,
    /// When it was asked for (seconds since 1970).
    at: u64,
}

/// The lists by their address, kept in `mods\github-lists.json` (so the launcher started again
/// asks with their ETags too).
static LISTS: Mutex<Option<BTreeMap<String, Listed>>> = Mutex::new(None);

/// A list asked for this recently is taken as it is: the look-ups of one pass ask once a repository.
const LIST_REUSE_SECS: u64 = 60;

fn lists_file() -> PathBuf {
    root().join("github-lists.json")
}

fn unix_now() -> u64 {
    SystemTime::now()
        .duration_since(SystemTime::UNIX_EPOCH)
        .map_or(0, |since| since.as_secs())
}

fn listed(url: &str) -> Option<Listed> {
    let mut lists = LISTS.lock().unwrap();
    lists
        .get_or_insert_with(|| {
            std::fs::read_to_string(lists_file())
                .ok()
                .and_then(|text| serde_json::from_str(&text).ok())
                .unwrap_or_default()
        })
        .get(url)
        .cloned()
}

fn keep_listed(url: &str, list: Listed) {
    let mut lists = LISTS.lock().unwrap();
    let all = lists.get_or_insert_with(BTreeMap::new);
    all.insert(url.to_owned(), list);
    let _ = std::fs::create_dir_all(root());
    let _ = std::fs::write(lists_file(), serde_json::to_string(all).unwrap_or_default());
}

/// Whether a list asked for at `at` is still taken as it is at `now`.
fn list_still_new(at: u64, now: u64) -> bool {
    at <= now && now - at < LIST_REUSE_SECS
}

/// The releases of a repository on GitHub (its JSON). GitHub answers 60 requests an hour to anyone
/// not signed in: the list is asked for with the ETag of the one kept, and GitHub's "not
/// modified" (304), which it does not count, gives the kept one again.
fn release_list(url: &str) -> Result<String, String> {
    let now = unix_now();
    let known = listed(url);
    if let Some(known) = known.as_ref().filter(|k| list_still_new(k.at, now)) {
        return Ok(known.body.clone());
    }
    let mut request = agent()
        .get(url)
        .set("Accept", "application/vnd.github+json");
    if let Some(known) = known.as_ref().filter(|k| !k.etag.is_empty()) {
        request = request.set("If-None-Match", &known.etag);
    }
    let response = request
        .call()
        .map_err(|error| msg!("GitHub could not be reached: {error}."))?;
    let list = match known {
        Some(known) if response.status() == 304 => Listed { at: now, ..known },
        _ => {
            let etag = response
                .header("ETag")
                .filter(|tag| tag.len() <= 200)
                .unwrap_or_default()
                .to_owned();
            let body = response
                .into_string()
                .map_err(|error| msg!("GitHub sent something unreadable: {error}."))?;
            Listed {
                etag,
                body,
                at: now,
            }
        }
    };
    keep_listed(url, list.clone());
    Ok(list.body)
}

/// The newest tags last looked up, and when: asked at most every ten minutes.
static LATEST: Mutex<Option<(SystemTime, BTreeMap<String, String>)>> = Mutex::new(None);
static LOOKING: Mutex<bool> = Mutex::new(false);

fn refresh_latest() {
    {
        let fresh = LATEST
            .lock()
            .unwrap()
            .as_ref()
            .is_some_and(|(at, _)| at.elapsed().unwrap_or_default() < Duration::from_secs(600));
        let mut looking = LOOKING.lock().unwrap();
        if fresh || *looking {
            return;
        }
        *looking = true;
    }
    std::thread::spawn(|| {
        let mut tags = BTreeMap::new();
        let community: Vec<&'static ModDef> = COMMUNITY
            .lock()
            .unwrap()
            .iter()
            .copied()
            .filter(|d| installed(d.id))
            .collect();
        let online = super::solo::online();
        for def in CATALOGUE
            .iter()
            .filter(|d| offered(d.id, online, installed))
            .chain(community)
        {
            if let Ok(found) = look_up(def) {
                tags.insert(def.id.to_owned(), found.tag);
            }
        }
        *LATEST.lock().unwrap() = Some((SystemTime::now(), tags));
        *LOOKING.lock().unwrap() = false;
    });
}

// ---------------------------------------------------------------------------------------------
// Installing.

/// What a mod is doing now: installing, or the last error.
static WORK: Mutex<BTreeMap<String, Work>> = Mutex::new(BTreeMap::new());

#[derive(Clone, Debug)]
enum Work {
    Busy,
    Failed(String),
}

const MAX_DOWNLOAD: u64 = 200 * 1024 * 1024;

/// The mod whose file is coming in now, and how much of it: for the sidebar (ready.rs).
static FETCHING: Mutex<Option<(String, u64, u64)>> = Mutex::new(None);

/// The mod being downloaded now: its name, the bytes in and of all.
pub(crate) fn fetching() -> Option<(String, u64, u64)> {
    FETCHING.lock().unwrap().clone()
}

/// `found`'s file: from GitHub, or from the MurCHAT mirror when GitHub failed (or was not read
/// at all), only the same file as its signed list says.
fn download(id: &str, found: &Found) -> Result<Vec<u8>, String> {
    let name = find(id).map_or(id, |d| d.name).to_owned();
    *FETCHING.lock().unwrap() = Some((name, 0, found.size));
    let result = download_from(id, found);
    *FETCHING.lock().unwrap() = None;
    result
}

fn download_from(id: &str, found: &Found) -> Result<Vec<u8>, String> {
    let mirrored = || {
        crate::mirror::item(&if found.mirror.is_empty() {
            format!("mod:{id}")
        } else {
            found.mirror.clone()
        })
        .ok()
        .filter(|item| {
            item.tag == found.tag
                && item.file == found.asset
                && found.sha256.as_deref() == Some(item.sha256.as_str())
        })
    };
    // The online launcher: the mirror first when its signed list has this very file, GitHub
    // when it cannot give it at once (crate::mirror::first).
    if crate::mirror::first() && !found.url.is_empty() {
        if let Some(item) = mirrored() {
            return crate::mirror::fetch_patient(&item, crate::mirror::Patience::Quick).or_else(
                |mirror| {
                    download_github(found)
                        .map_err(|error| msg!("{error}; the MurCHAT mirror: {mirror}"))
                },
            );
        }
    }
    let from_github = if found.url.is_empty() {
        Err("GitHub could not be read".to_owned())
    } else {
        download_github(found)
    };
    match from_github {
        Ok(bytes) => Ok(bytes),
        Err(error) => match crate::mirror::item(&if found.mirror.is_empty() {
            format!("mod:{id}")
        } else {
            found.mirror.clone()
        }) {
            Ok(item)
                if item.tag == found.tag
                    && item.file == found.asset
                    && found.sha256.as_deref() == Some(item.sha256.as_str()) =>
            {
                crate::mirror::fetch(&item)
                    .map_err(|mirror| msg!("{error}; the MurCHAT mirror: {mirror}"))
            }
            _ => Err(error),
        },
    }
}

fn download_github(found: &Found) -> Result<Vec<u8>, String> {
    if found.size > MAX_DOWNLOAD {
        return Err(msg!("{asset} is too big for a mod.", asset = found.asset));
    }
    let mut bytes = Vec::with_capacity(found.size as usize);
    let mut chunk = vec![0u8; 64 * 1024];
    // A download that breaks off goes on from where it stopped (as the build's, linko.rs).
    let mut breaks = 0u32;
    let mut reader: Box<dyn Read> = Box::new(std::io::empty());
    let mut open = true;
    loop {
        if open {
            open = false;
            let mut request = agent().get(&found.url);
            if !bytes.is_empty() {
                request = request.set("Range", &format!("bytes={}-", bytes.len()));
            }
            let response = request
                .call()
                .map_err(|error| msg!("GitHub could not be reached: {error}."))?;
            if !bytes.is_empty() && response.status() != 206 {
                bytes.clear();
            }
            reader = Box::new(
                response
                    .into_reader()
                    .take(MAX_DOWNLOAD + 1 - bytes.len() as u64),
            );
        }
        let n = match reader.read(&mut chunk) {
            Ok(n) => n,
            Err(_) if breaks < super::linko::RESUMES => {
                breaks += 1;
                std::thread::sleep(std::time::Duration::from_secs(2));
                open = true;
                continue;
            }
            Err(error) => return Err(msg!("The download broke off: {error}.")),
        };
        if n == 0 {
            break;
        }
        bytes.extend_from_slice(&chunk[..n]);
        if let Some((_, got, _)) = FETCHING.lock().unwrap().as_mut() {
            *got = bytes.len() as u64;
        }
    }
    if bytes.len() as u64 != found.size {
        return Err(
            msg_str!("The download did not match GitHub’s size and SHA-256 checksum.").into(),
        );
    }
    if let Some(want) = &found.sha256 {
        let got = ring::digest::digest(&ring::digest::SHA256, &bytes);
        if hex(got.as_ref()) != *want {
            return Err(
                msg_str!("The download did not match GitHub’s size and SHA-256 checksum.").into(),
            );
        }
    }
    Ok(bytes)
}

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

/// A ZIP entry's path with `/` only, or none when any part of it is unsafe.
fn clean(name: &str) -> Option<String> {
    let name = name.replace('\\', "/");
    let parts: Vec<&str> = name.split('/').filter(|p| !p.is_empty()).collect();
    if parts.is_empty() || !parts.iter().all(|p| crate::build_zip::valid_component(p)) {
        return None;
    }
    Some(parts.join("/"))
}

fn extension(rel: &str) -> String {
    rel.rsplit_once('.')
        .map(|(_, ext)| ext.to_ascii_lowercase())
        .unwrap_or_default()
}

/// The files `def` takes from a ZIP: (where it goes, as `runner/...` or `mods/...`; the ZIP path).
fn plan(def: &ModDef, names: &[String]) -> Vec<(String, String)> {
    let mut out = Vec::new();
    for take in def.take {
        match *take {
            Take::Folder { folder, place } | Take::FolderAs { folder, place, .. } => {
                let into = match *take {
                    Take::FolderAs { sub, .. } => format!("{}/{sub}", place.word()),
                    _ => place.word().to_owned(),
                };
                // The shallowest folder of that name.
                let prefix = names
                    .iter()
                    .filter_map(|n| {
                        let parts: Vec<&str> = n.split('/').collect();
                        let at = parts.iter().position(|p| p.eq_ignore_ascii_case(folder))?;
                        (at + 1 < parts.len()).then(|| parts[..=at].join("/") + "/")
                    })
                    .min_by_key(|p| p.matches('/').count());
                if let Some(prefix) = prefix {
                    for n in names.iter().filter(|n| n.starts_with(&prefix)) {
                        out.push((format!("{into}/{}", &n[prefix.len()..]), n.clone()));
                    }
                }
            }
            Take::FolderOf {
                anchor,
                place,
                sub,
                skip,
            } => {
                let base = names
                    .iter()
                    .filter(|n| {
                        n.rsplit('/')
                            .next()
                            .is_some_and(|f| f.eq_ignore_ascii_case(anchor))
                    })
                    .min_by_key(|n| n.matches('/').count())
                    .map(|n| {
                        n.rsplit_once('/')
                            .map(|(dir, _)| format!("{dir}/"))
                            .unwrap_or_default()
                    });
                if let Some(base) = base {
                    for n in names.iter().filter(|n| n.starts_with(&base)) {
                        let rel = &n[base.len()..];
                        if skip.contains(&extension(rel).as_str()) && !rel.contains('/') {
                            continue;
                        }
                        let to = if sub.is_empty() {
                            format!("{}/{rel}", place.word())
                        } else {
                            format!("{}/{sub}/{rel}", place.word())
                        };
                        out.push((to, n.clone()));
                    }
                }
            }
            Take::File { ends, place, name } => {
                if let Some(n) = names.iter().find(|n| {
                    n.eq_ignore_ascii_case(ends)
                        || n.to_ascii_lowercase()
                            .ends_with(&format!("/{}", ends.to_ascii_lowercase()))
                }) {
                    out.push((format!("{}/{name}", place.word()), n.clone()));
                }
            }
            Take::Asset { .. } => {}
            Take::Plugins => out.extend(plugins_plan(names)),
        }
    }
    out.retain(|(to, _)| !left_out(def.id, to));
    out
}

/// Unpacks what `def` takes into `to` (a new folder) and returns the files, moved as it says.
fn unpack(def: &ModDef, found: &Found, bytes: &[u8], to: &Path) -> Result<Vec<String>, String> {
    let write = |rel: &str, data: &[u8]| -> Result<(), String> {
        let path = to.join(rel);
        if let Some(parent) = path.parent() {
            std::fs::create_dir_all(parent).map_err(|error| error.to_string())?;
        }
        let mut file = std::fs::File::create(&path).map_err(|error| error.to_string())?;
        file.write_all(data).map_err(|error| error.to_string())
    };
    let mut files = Vec::new();
    let loose_plugin = matches!(def.take, [Take::Plugins])
        && extension(&found.asset) == "asi"
        && clean(&found.asset).is_some_and(|n| !n.contains('/'));
    if let Some(Take::Asset { place, name }) =
        def.take.iter().find(|t| matches!(t, Take::Asset { .. }))
    {
        let rel = format!("{}/{name}", place.word());
        write(&rel, bytes)?;
        files.push(rel);
    } else if loose_plugin {
        let rel = format!("mods/{}", found.asset);
        write(&rel, bytes)?;
        files.push(rel);
    } else {
        let mut zip = zip::ZipArchive::new(std::io::Cursor::new(bytes))
            .map_err(|error| msg!("{asset} is not a ZIP: {error}", asset = found.asset))?;
        if zip.len() > 5000 {
            return Err(msg_str!("The build ZIP contains too many entries.").into());
        }
        let mut names = Vec::new();
        let mut index = BTreeMap::new();
        for i in 0..zip.len() {
            let entry = zip.by_index(i).map_err(|error| error.to_string())?;
            if entry.is_dir() || entry.is_symlink() {
                continue;
            }
            let Ok(raw) = entry.name() else { continue };
            if let Some(name) = clean(&raw) {
                index.insert(name.clone(), i);
                names.push(name);
            }
        }
        let mut wanted = plan(def, &names);
        if wanted.is_empty() {
            return Err(msg!(
                "{asset} does not hold the files the launcher installs from it.",
                asset = found.asset
            ));
        }
        // Its licence and notice files go with it (GPL-3.0 §4/§6, MIT: with every copy).
        wanted.extend(licence_plan(def.id, &names));
        let mut total = 0u64;
        for (rel, name) in wanted {
            let mut entry = zip
                .by_index(index[&name])
                .map_err(|error| error.to_string())?;
            let mut data = Vec::new();
            entry
                .by_ref()
                .take(MAX_DOWNLOAD + 1)
                .read_to_end(&mut data)
                .map_err(|error| error.to_string())?;
            total += data.len() as u64;
            if total > MAX_DOWNLOAD {
                return Err(msg!("{asset} is too big for a mod.", asset = found.asset));
            }
            write(&rel, &data)?;
            files.push(rel);
        }
    }
    for (from, into) in def.moves {
        if let Some(at) = files.iter().position(|f| f.eq_ignore_ascii_case(from)) {
            let target = to.join(into);
            if let Some(parent) = target.parent() {
                std::fs::create_dir_all(parent).map_err(|error| error.to_string())?;
            }
            std::fs::rename(to.join(&files[at]), &target).map_err(|error| error.to_string())?;
            files[at] = (*into).to_owned();
        }
    }
    for (file, key, value) in def.ini {
        let path = to.join(file);
        if let Ok(text) = std::fs::read_to_string(&path) {
            std::fs::write(&path, with_ini_value(&text, key, value))
                .map_err(|error| error.to_string())?;
        }
    }
    files.sort();
    Ok(files)
}

/// `text` (an ini) with `key`'s line set to `value`, its other lines kept; added at the end when
/// the key is not there.
fn with_ini_value(text: &str, key: &str, value: &str) -> String {
    let mut found = false;
    let mut out: Vec<String> = text
        .lines()
        .map(|line| {
            let named = line
                .split_once('=')
                .is_some_and(|(k, _)| k.trim().eq_ignore_ascii_case(key))
                && !line.trim_start().starts_with([';', '#']);
            if named && !found {
                found = true;
                format!("{key} = {value}")
            } else {
                line.to_owned()
            }
        })
        .collect();
    if !found {
        out.push(format!("{key} = {value}"));
    }
    let mut joined = out.join("\r\n");
    joined.push_str("\r\n");
    joined
}

fn install_now(def: &ModDef) -> Result<(), String> {
    let found = look_up(def)?;
    let bytes = download(def.id, &found)?;
    let dir = root().join(def.id);
    let fresh = dir.join("files.new");
    let _ = std::fs::remove_dir_all(&fresh);
    std::fs::create_dir_all(&fresh).map_err(|error| error.to_string())?;
    let mut files = match unpack(def, &found, &bytes, &fresh) {
        Ok(files) => files,
        Err(error) => {
            let _ = std::fs::remove_dir_all(&fresh);
            return Err(error);
        }
    };
    files.extend(fetch_licences(def.id, &found, &files, &fresh));
    files.sort();
    files.dedup();
    // The player's settings of the version before stay.
    let old = files_dir(def.id);
    for rel in files.iter().filter(|r| is_setting(r)) {
        let kept = old.join(rel);
        if kept.is_file() {
            let _ = std::fs::copy(&kept, fresh.join(rel));
        }
    }
    let _ = std::fs::remove_dir_all(&old);
    std::fs::rename(&fresh, &old).map_err(|error| error.to_string())?;
    let sha256 = found
        .sha256
        .clone()
        .unwrap_or_else(|| hex(ring::digest::digest(&ring::digest::SHA256, &bytes).as_ref()));
    let record = Record {
        tag: found.tag,
        asset: found.asset,
        sha256,
        files,
        take: take_revision(def.id),
    };
    std::fs::write(
        record_file(def.id),
        serde_json::to_string_pretty(&record).unwrap_or_default(),
    )
    .map_err(|error| error.to_string())
}

/// The largest licence or notice file taken from a release or a repository.
const MAX_LICENCE: u64 = 1024 * 1024;

/// A small text file from GitHub (a licence): none when it cannot be had or is too big.
fn fetch_small(url: &str) -> Option<Vec<u8>> {
    let response = agent().get(url).call().ok()?;
    let mut data = Vec::new();
    response
        .into_reader()
        .take(MAX_LICENCE + 1)
        .read_to_end(&mut data)
        .ok()?;
    (!data.is_empty() && data.len() as u64 <= MAX_LICENCE).then_some(data)
}

/// The mod's licence files that are not in its own file, into `to`: the release's (Meritline's
/// beside its .dll), else, when the mod brought none at all, its repository's LICENSE at the
/// release's tag (VISE's bundle has none). Returns them as `mods/licenses/<id>/...`. Nothing is
/// a failure here: the mod is installed either way, and the next update tries again.
fn fetch_licences(id: &str, found: &Found, files: &[String], to: &Path) -> Vec<String> {
    let put = |name: &str, data: &[u8]| -> Option<String> {
        let rel = format!("{}/{name}", licences_dir(id));
        let path = to.join(&rel);
        std::fs::create_dir_all(path.parent()?).ok()?;
        std::fs::write(&path, data).ok()?;
        Some(rel)
    };
    let mut got: Vec<String> = found
        .licences
        .iter()
        .filter(|(_, _, size)| *size <= MAX_LICENCE)
        .filter_map(|(name, url, _)| put(name, &fetch_small(url)?))
        .collect();
    let prefix = format!("{}/", licences_dir(id));
    let has_one = files.iter().chain(&got).any(|f| f.starts_with(&prefix));
    if !has_one && !found.repo.is_empty() && !found.tag.is_empty() {
        for name in ["LICENSE", "LICENSE.md", "LICENSE.txt", "COPYING"] {
            let url = format!(
                "https://raw.githubusercontent.com/{}/{}/{name}",
                found.repo, found.tag
            );
            if let Some(rel) = fetch_small(&url).and_then(|data| put(name, &data)) {
                got.push(rel);
                break;
            }
        }
    }
    got
}

/// Installs (or updates) a mod and those it needs in the background, and turns them on.
pub(crate) fn install(id: &str) -> Result<(), String> {
    let def = find(id).ok_or_else(|| msg!("No mod {id}."))?;
    let mut chain: Vec<&'static ModDef> = def.requires.iter().filter_map(|r| find(r)).collect();
    chain.push(def);
    {
        let mut work = WORK.lock().unwrap();
        for d in &chain {
            work.insert(d.id.to_owned(), Work::Busy);
        }
    }
    std::thread::spawn(move || {
        for d in chain {
            // A mod it needs that is already there is not downloaded again.
            if d.id != def.id && installed(d.id) {
                WORK.lock().unwrap().remove(d.id);
                continue;
            }
            match install_now(d) {
                Ok(()) => {
                    WORK.lock().unwrap().remove(d.id);
                    let mut on = enabled();
                    on.insert(d.id.to_owned());
                    let _ = save_enabled(&on);
                }
                Err(error) => {
                    WORK.lock()
                        .unwrap()
                        .insert(d.id.to_owned(), Work::Failed(error));
                    // What needs it cannot go on.
                    if d.id != def.id {
                        WORK.lock().unwrap().insert(
                            def.id.to_owned(),
                            Work::Failed(msg!("{name} could not be installed.", name = d.name)),
                        );
                    }
                    return;
                }
            }
            // Our core for it, when there is one for its version (a failure: the next
            // background pass tries again).
            if d.id == "modmee" {
                let _ = fetch_our_modmee();
            }
        }
    });
    Ok(())
}

/// How long a start waits for the newest versions of its mods to be looked up (all at once).
const PLAY_LOOK_UP: Duration = Duration::from_secs(12);
/// Newest versions looked up this recently are taken as they are, not asked for again: a player
/// who starts again and again (after a crash) would use up GitHub's 60 requests an hour.
const PLAY_LOOK_UP_FRESH: Duration = Duration::from_secs(120);

/// Before a start, as a server's own launcher does: every mod of the catalogue that is on is
/// brought to its newest release, so the players of a lobby run the same online mod (a lobby of
/// 13 Dec 2026 had players on three versions of it; updates were only by a button). GitHub is
/// asked, the MurCHAT mirror when it fails; a mod that cannot be looked up or installed stays as
/// it is and the start goes on with it. Says what it did, for the start's log.
pub(crate) fn update_before_play() -> Vec<String> {
    let on = enabled();
    let defs: Vec<&'static ModDef> = CATALOGUE
        .iter()
        .filter(|d| on.contains(d.id) && installed(d.id))
        .filter(|d| !matches!(WORK.lock().unwrap().get(d.id), Some(Work::Busy)))
        .collect();
    if defs.is_empty() {
        return Vec::new();
    }
    let known: BTreeMap<String, String> = LATEST
        .lock()
        .unwrap()
        .as_ref()
        .filter(|(at, _)| at.elapsed().unwrap_or(Duration::MAX) < PLAY_LOOK_UP_FRESH)
        .map(|(_, tags)| tags.clone())
        .unwrap_or_default();
    // Every look-up at once, each on its own thread; those not back in time are left.
    let (send, got) = std::sync::mpsc::channel();
    let mut asked = 0;
    let mut newest: BTreeMap<&'static str, Result<String, String>> = BTreeMap::new();
    for &def in &defs {
        if let Some(tag) = known.get(def.id) {
            newest.insert(def.id, Ok(tag.clone()));
            continue;
        }
        asked += 1;
        let send = send.clone();
        std::thread::spawn(move || {
            let _ = send.send((def.id, look_up(def).map(|found| found.tag)));
        });
    }
    let until = std::time::Instant::now() + PLAY_LOOK_UP;
    for _ in 0..asked {
        let left = until.saturating_duration_since(std::time::Instant::now());
        match got.recv_timeout(left) {
            Ok((id, tag)) => {
                newest.insert(id, tag);
            }
            Err(_) => break,
        }
    }
    let mut notes = Vec::new();
    let mut tags = known;
    for def in defs {
        let kept = record(def.id).unwrap_or_default();
        let have = kept.tag.clone();
        // Installed by an older launcher, which took less of the mod's file: again.
        let stale = kept.take < take_revision(def.id);
        let tag = match newest.remove(def.id) {
            Some(Ok(tag)) => tag,
            Some(Err(error)) => {
                notes.push(format!(
                    "Mod {}: its newest version could not be looked up ({error}); started with {have}.",
                    def.name
                ));
                continue;
            }
            None => {
                notes.push(format!(
                    "Mod {}: its newest version was not looked up in time; started with {have}.",
                    def.name
                ));
                continue;
            }
        };
        tags.insert(def.id.to_owned(), tag.clone());
        if tag == have && !stale {
            continue;
        }
        WORK.lock().unwrap().insert(def.id.to_owned(), Work::Busy);
        match install_now(def) {
            Ok(()) => {
                WORK.lock().unwrap().remove(def.id);
                notes.push(format!(
                    "Mod {} updated before the start: {have} -> {tag}.",
                    def.name
                ));
            }
            Err(error) => {
                WORK.lock()
                    .unwrap()
                    .insert(def.id.to_owned(), Work::Failed(error.clone()));
                notes.push(format!(
                    "Mod {} was not updated to {tag} ({error}); started with {have}.",
                    def.name
                ));
            }
        }
    }
    let mut latest = LATEST.lock().unwrap();
    let mut all = latest.take().map(|(_, t)| t).unwrap_or_default();
    all.extend(tags);
    *latest = Some((SystemTime::now(), all));
    drop(latest);
    // Our Modmee core for the version this start has, once (a few MB).
    if enabled().contains("modmee") {
        notes.extend(fetch_our_modmee());
    }
    notes
}

/// The background's pass (ready.rs): every mod of the catalogue that is on and installed, brought
/// to its newest release one after another (one download at a time: the MurCHAT mirror serves one
/// to an address). `now` is told each mod as it is looked at. What the player turned off is not
/// touched, nor a mod the window is installing. Says what it did, and the first mod that failed.
pub(crate) fn bring_up_to_date(now: &dyn Fn(&str)) -> (Vec<String>, Option<(String, String)>) {
    let on = enabled();
    let defs: Vec<&'static ModDef> = CATALOGUE
        .iter()
        .filter(|d| on.contains(d.id) && installed(d.id))
        .collect();
    let mut notes = Vec::new();
    let mut failed = None;
    let mut tags = BTreeMap::new();
    for def in defs {
        if matches!(WORK.lock().unwrap().get(def.id), Some(Work::Busy)) {
            continue;
        }
        now(def.name);
        let kept = record(def.id).unwrap_or_default();
        let found = match look_up(def) {
            Ok(found) => found,
            Err(error) => {
                failed.get_or_insert((def.name.to_owned(), error));
                continue;
            }
        };
        tags.insert(def.id.to_owned(), found.tag.clone());
        if found.tag == kept.tag && kept.take >= take_revision(def.id) {
            continue;
        }
        WORK.lock().unwrap().insert(def.id.to_owned(), Work::Busy);
        match install_now(def) {
            Ok(()) => {
                WORK.lock().unwrap().remove(def.id);
                notes.push(format!(
                    "Mod {} updated in the background: {} -> {}.",
                    def.name, kept.tag, found.tag
                ));
            }
            Err(error) => {
                WORK.lock()
                    .unwrap()
                    .insert(def.id.to_owned(), Work::Failed(error.clone()));
                failed.get_or_insert((def.name.to_owned(), error));
            }
        }
    }
    let mut latest = LATEST.lock().unwrap();
    let mut all = latest.take().map(|(_, t)| t).unwrap_or_default();
    all.extend(tags);
    *latest = Some((SystemTime::now(), all));
    drop(latest);
    if on.contains("modmee") {
        notes.extend(fetch_our_modmee());
    }
    (notes, failed)
}

// ---------------------------------------------------------------------------------------------
// A new player's mods (first_run.rs): the set our servers allow, got and switched on by
// themselves, never against the player's own choice.

fn player_off_file() -> PathBuf {
    root().join("player-off.json")
}

/// The mods the player turned off or removed themselves: the launcher never turns them on again.
pub(crate) fn player_off() -> BTreeSet<String> {
    std::fs::read_to_string(player_off_file())
        .ok()
        .and_then(|text| serde_json::from_str(&text).ok())
        .unwrap_or_default()
}

/// The player turned `id` on (`on`) or off or removed it.
pub(crate) fn note_player_choice(id: &str, on: bool) {
    let mut off = player_off();
    let changed = if on {
        off.remove(id)
    } else {
        off.insert(id.to_owned())
    };
    if changed {
        let _ = std::fs::create_dir_all(root());
        let _ = std::fs::write(
            player_off_file(),
            serde_json::to_string(&off).unwrap_or_default(),
        );
    }
}

/// Whether the launcher has any mod of a player: installed, or a list of those on.
pub(crate) fn any_mods() -> bool {
    enabled_file().is_file() || CATALOGUE.iter().any(|d| installed(d.id))
}

/// Of `wanted`, those still to get or to switch on: not turned off by the player, and not both
/// installed and on.
fn defaults_left<'a>(
    wanted: &[&'a str],
    off: &BTreeSet<String>,
    installed: impl Fn(&str) -> bool,
    on: &BTreeSet<String>,
) -> Vec<&'a str> {
    wanted
        .iter()
        .copied()
        .filter(|id| !off.contains(*id))
        .filter(|id| !(installed(id) && on.contains(*id)))
        .collect()
}

/// The mods a new player gets: the set our servers allow, without the online mod in a
/// single-player launcher that has no online (solo.rs): it is the online launcher's.
fn default_mods(online: bool) -> Vec<&'static str> {
    super::accounts::DEFAULT_MODS_ALLOWED
        .iter()
        .copied()
        .filter(|id| online || *id != MULTI)
        .collect()
}

/// Whether a mod of the catalogue is offered here: the online mod only where there is online, or
/// where it is already installed (its single player keeps Home's Jason and Lucia).
fn offered(id: &str, online: bool, installed: impl Fn(&str) -> bool) -> bool {
    id != MULTI || online || installed(MULTI)
}

/// Whether the set our servers allow is in and on (or turned off by the player).
pub(crate) fn defaults_ready() -> bool {
    defaults_left(
        &default_mods(super::solo::online()),
        &player_off(),
        installed,
        &enabled(),
    )
    .is_empty()
}

/// The set our servers allow (Kerosene, Kerosene Multi, Modmee, VISE; no Kerosene Multi in a
/// single-player launcher without online), each got when missing
/// (with what it needs) and switched on, one download at a time; `now` is told each. What the
/// player turned off is left. The first that failed.
pub(crate) fn install_defaults(now: &dyn Fn(&str)) -> Option<(String, String)> {
    let left = defaults_left(
        &default_mods(super::solo::online()),
        &player_off(),
        installed,
        &enabled(),
    );
    let mut failed = None;
    for id in left {
        let Some(def) = find(id) else {
            continue;
        };
        let chain: Vec<&'static ModDef> = def
            .requires
            .iter()
            .filter_map(|r| find(r))
            .chain([def])
            .collect();
        let mut got = true;
        for d in chain {
            if installed(d.id) || matches!(WORK.lock().unwrap().get(d.id), Some(Work::Busy)) {
                continue;
            }
            now(d.name);
            WORK.lock().unwrap().insert(d.id.to_owned(), Work::Busy);
            match install_now(d) {
                Ok(()) => {
                    WORK.lock().unwrap().remove(d.id);
                }
                Err(error) => {
                    WORK.lock()
                        .unwrap()
                        .insert(d.id.to_owned(), Work::Failed(error.clone()));
                    failed.get_or_insert((d.name.to_owned(), error));
                    got = false;
                    break;
                }
            }
        }
        if got && installed(id) {
            if let Err(error) = set_enabled(id, true) {
                failed.get_or_insert((def.name.to_owned(), error));
            }
        }
    }
    failed
}

/// A name for the online mod when it has none: `Player` and four digits (not the Windows user,
/// which can be a real name).
pub(crate) fn default_multi_name() -> String {
    let nanos = SystemTime::now()
        .duration_since(SystemTime::UNIX_EPOCH)
        .map_or(0, |d| d.subsec_nanos());
    format!("Player{:04}", nanos % 10_000)
}

// ---------------------------------------------------------------------------------------------
// F10 asks for a mod (Linkomods).

/// The mods F10's Linkomods tab may ask the launcher to get and switch on: the multiplayer (and
/// so what it needs).
const OFFERED: [&str; 1] = [MULTI];

fn offer_dir() -> PathBuf {
    super::linko::package_dir().join("mods")
}

/// Where each offered mod stands, as F10 shows it: `on` (on: in the game from its next start
/// when it was not deployed yet), `busy`, `failed:<why>`, `off` (installed, switched off) or
/// `missing`.
fn offer_state(id: &str) -> String {
    let busy = WORK.lock().unwrap().get(id).map(|w| match w {
        Work::Busy => "busy".to_owned(),
        Work::Failed(e) => format!(
            "failed:{}",
            crate::i18n::localize(e).replace(['\r', '\n', '='], " ")
        ),
    });
    if let Some(state) = busy {
        return state;
    }
    match (installed(id), enabled().contains(id)) {
        (true, true) => "on".into(),
        (true, false) => "off".into(),
        _ => "missing".into(),
    }
}

fn offers_text() -> String {
    let mut out =
        String::from("# LinkoArts Launcher: mods F10 can switch on. Rewritten while it runs.\r\n");
    for id in OFFERED {
        let name = find(id).map_or(id, |d| d.name);
        out.push_str(&format!(
            "[offer]\r\nid = {id}\r\nname = {name}\r\nstate = {}\r\n",
            offer_state(id)
        ));
    }
    out
}

/// Watches F10's requests (`mods\linkomods-request.ini`: `enable = <id>`) while the launcher runs:
/// an offered mod is downloaded (with what it needs) and switched on; `mods\linkomods-offer.ini`
/// says how it stands. The game takes it at its next start (F10's Restart).
pub(crate) fn start_offers() {
    std::thread::spawn(|| {
        let mut wanted: Vec<String> = Vec::new();
        let mut last = String::new();
        loop {
            std::thread::sleep(Duration::from_secs(2));
            let dir = offer_dir();
            if !dir.is_dir() {
                continue;
            }
            let ask = dir.join("linkomods-request.ini");
            if let Ok(text) = std::fs::read_to_string(&ask) {
                let _ = std::fs::remove_file(&ask);
                for line in text.lines() {
                    if let Some((k, v)) = line.split_once('=') {
                        let id = v.trim();
                        if k.trim() == "enable"
                            && OFFERED.contains(&id)
                            && !wanted.iter().any(|w| w == id)
                        {
                            wanted.push(id.to_owned());
                            let all_there = find(id).is_some_and(|d| {
                                installed(d.id) && d.requires.iter().all(|r| installed(r))
                            });
                            if !all_there {
                                let _ = install(id);
                            }
                        }
                    }
                }
            }
            // Installed: switched on, with what it needs and without what clashes with it.
            wanted.retain(|id| {
                if WORK.lock().unwrap().contains_key(id.as_str()) {
                    return !matches!(WORK.lock().unwrap().get(id.as_str()), Some(Work::Failed(_)));
                }
                let _ = set_enabled(id, true);
                false
            });
            let text = offers_text();
            if text != last && std::fs::write(dir.join("linkomods-offer.ini"), &text).is_ok() {
                last = text;
            }
        }
    });
}

/// Turns a mod on (with those it needs) or off (with those that need it).
pub(crate) fn set_enabled(id: &str, on: bool) -> Result<(), String> {
    let def = find(id).ok_or_else(|| msg!("No mod {id}."))?;
    let mut set = enabled();
    if on {
        for need in def.requires {
            if !installed(need) {
                return Err(msg!(
                    "Install {name} first.",
                    name = find(need).map_or(*need, |d| d.name)
                ));
            }
            set.insert((*need).to_owned());
        }
        if !installed(id) {
            return Err(msg!("Install {name} first.", name = def.name));
        }
        // What cannot be on with it goes off, and with it what needs that.
        let clashing: Vec<&str> = CATALOGUE
            .iter()
            .filter(|m| def.conflicts.contains(&m.id) || m.conflicts.contains(&def.id))
            .map(|m| m.id)
            .collect();
        for off in &clashing {
            set.remove(*off);
            for other in CATALOGUE.iter().filter(|m| m.requires.contains(off)) {
                set.remove(other.id);
            }
        }
        set.insert(id.to_owned());
    } else {
        set.remove(id);
        for other in CATALOGUE.iter().filter(|m| m.requires.contains(&id)) {
            set.remove(other.id);
        }
    }
    save_enabled(&set)
}

/// Whether a mod that is on opens its menu on F5 (the build then leaves the key to it).
pub(crate) fn frees_f5() -> bool {
    let (on, _) = on_for_run();
    CATALOGUE
        .iter()
        .any(|m| m.frees_f5 && on.contains(m.id) && installed(m.id))
}

/// Removes a mod from the launcher (and, at the next start, from the build).
pub(crate) fn remove(id: &str) -> Result<(), String> {
    let def = find(id).ok_or_else(|| msg!("No mod {id}."))?;
    set_enabled(def.id, false)?;
    let dir = root().join(def.id);
    if dir.exists() {
        std::fs::remove_dir_all(&dir).map_err(|error| error.to_string())?;
    }
    for other in CATALOGUE.iter().filter(|m| m.requires.contains(&def.id)) {
        let _ = std::fs::remove_dir_all(root().join(other.id));
    }
    // Out of the build now, when the game is not running.
    let _ = deploy();
    WORK.lock().unwrap().remove(def.id);
    Ok(())
}

// ---------------------------------------------------------------------------------------------
// Into the build and back.

fn target(rel: &str) -> Option<PathBuf> {
    let (place, rest) = rel.split_once('/')?;
    let base = match place {
        "runner" => super::linko::runner_exe().parent()?.to_path_buf(),
        "mods" => super::linko::package_dir().join("mods"),
        _ => return None,
    };
    Some(rest.split('/').fold(base, |path, part| path.join(part)))
}

fn same(a: &Path, b: &Path) -> bool {
    match (std::fs::metadata(a), std::fs::metadata(b)) {
        (Ok(ma), Ok(mb)) if ma.len() == mb.len() => std::fs::read(a).ok() == std::fs::read(b).ok(),
        _ => false,
    }
}

/// Files of a mod the build never gets, though its release carries them: (mod, file).
///
/// VISE's runner bundle has a `ViceHook.dll` of its own beside `vise_core.dll`: a clean-room
/// bridge for ViceHook plugins put in VISE's `plugins` folder. None of the mods here is one there
/// (VISE's plugins and Modmee import no ViceHook.dll; Kerosene goes to the package's `mods`
/// folder, where the real ViceHook loads it). In the game it was a second module named
/// ViceHook.dll beside the real one: Kerosene warned «ViceHook is loaded 2 times … every plugin
/// may run twice» (the owner's log, 14 Dec 2026), and Kerosene's import of ViceHook.dll could go
/// to either. Left out, it is also taken out of a build it was put in before.
const LEFT_OUT: &[(&str, &str)] = &[("vise", "runner/ViceHook.dll")];

fn left_out(id: &str, rel: &str) -> bool {
    LEFT_OUT
        .iter()
        .any(|(mod_id, file)| *mod_id == id && file.eq_ignore_ascii_case(rel))
}

/// What a start puts into the build: every file of the mods that are on (`(id, files)`), but
/// [`LEFT_OUT`] ones, with the mod each is of.
fn deploy_files(records: &[(String, Vec<String>)]) -> BTreeMap<String, String> {
    let mut wanted = BTreeMap::new();
    for (id, files) in records {
        for rel in files.iter().filter(|rel| !left_out(id, rel)) {
            wanted.insert(rel.clone(), id.clone());
        }
    }
    wanted
}

/// LinkoArts' release of the online mod that has its own single player (v1.1.1-linkoarts.19): with
/// the saves profile set and empty it never goes online, takes no F10 online orders and only
/// passes four times a second, for Home's Jason or Lucia. Older ones go out of a single-player
/// start ([`for_this_start`]).
const MULTI_SOLO_RELEASE: u32 = 19;

/// Whether the online mod of `release` (multi_release) goes in a single-player start.
pub(crate) fn multi_in_single_player(release: u32) -> bool {
    release >= MULTI_SOLO_RELEASE
}

/// The mods a start puts in the build: `on`, but the online mod in single player (`single`) when
/// it is older than its own single player (`release` below [`MULTI_SOLO_RELEASE`]), and
/// whether it was left out. The owner's word of 15 Dec 2026: "so that single player is fine, the
/// online mods are simply off in it": the online mod read its own state some 90-185 ms a second
/// with nobody to play with. It stays on in the launcher; its files go out of the build as those of
/// any mod turned off (its settings stay, they are the player's), and come back at an online start.
fn for_this_start(
    mut on: BTreeSet<String>,
    single: bool,
    release: u32,
) -> (BTreeSet<String>, bool) {
    let left_out = single && !multi_in_single_player(release) && on.remove(MULTI);
    (on, left_out)
}

/// What a start takes out of the build: the files it put there before (`previous`) that it does
/// not put now, but the settings files (the player's).
fn taken_out<T>(previous: &BTreeSet<String>, wanted: &BTreeMap<String, T>) -> Vec<String> {
    previous
        .iter()
        .filter(|r| !wanted.contains_key(*r) && !is_setting(r))
        .cloned()
        .collect()
}

/// Copies the enabled mods into the installed build and takes out the files it copied before for
/// mods now off. Returns lines for the play log.
pub(crate) fn deploy() -> Vec<String> {
    let mut notes = Vec::new();
    if !super::linko::package_dir().is_dir() {
        return notes;
    }
    // On one of our servers only the allowed mods go in for this start; the others stay on in
    // the launcher and are back at the next start elsewhere (`on_for_run`).
    let (on, off) = on_for_run();
    if !off.is_empty() {
        notes.push(format!(
            "mods: off for this start on our server, where only the allowed mods run: {}",
            off.join(", ")
        ));
    }
    // Single player (online off, or «Single player» picked): the online mod in its own single
    // player (the saves profile empty, launcher.rs), or out when it is older than that.
    let single = !online_on();
    let release = multi_release();
    let (on, multi_out) = for_this_start(on, single, release);
    if multi_out {
        notes.push(format!(
            "Single player: the online mod (LinkoArts release {release}, older than {MULTI_SOLO_RELEASE}, which has its own single player) is off for this start (Multi.asi out of the build; its settings stay, and it is back at an online start)."
        ));
    } else if single && on.contains(MULTI) {
        notes.push(format!(
            "Single player: the online mod (LinkoArts release {release}) is in for Home's Jason or Lucia only: the saves profile is empty, so it has no network, lobby or F10 online orders."
        ));
    }
    let previous: BTreeSet<String> = std::fs::read_to_string(deployed_file())
        .ok()
        .and_then(|text| serde_json::from_str::<Vec<String>>(&text).ok())
        .unwrap_or_default()
        .into_iter()
        .collect();
    let records: Vec<(String, Vec<String>)> = on
        .iter()
        .filter_map(|id| record(id).map(|rec| (id.clone(), rec.files)))
        .collect();
    let mut wanted: BTreeMap<String, PathBuf> = BTreeMap::new();
    let ours = super::accounts::mods_allowed_for_run().is_some();
    for (rel, id) in deploy_files(&records) {
        // On our servers a mod's cheat menu stays out (VISE's, `OUR_SERVER_LEFT_OUT`).
        if ours && left_out_on_our_server(&id, &rel) {
            continue;
        }
        // A test launcher takes a file of `mods\overrides` over the mod's own (LinkoArts'
        // Kerosene Multi over its author's, say).
        let over = root().join("overrides").join(&rel);
        let from = if cfg!(feature = "testbuild") && over.is_file() {
            over
        } else {
            files_dir(&id).join(&rel)
        };
        wanted.insert(rel, from);
    }
    // LinkoArts' Modmee core over Modmee's own, for the version it was made from.
    if on.contains("modmee") && wanted.contains_key(MODMEE_CORE) {
        let tag = record("modmee").map(|r| r.tag).unwrap_or_default();
        let (core, note) = modmee_core_for_start(&tag, our_modmee_here(&tag));
        if let Some((dll, notice)) = core {
            wanted.insert(MODMEE_CORE.to_owned(), dll);
            wanted.insert(MODMEE_NOTICE.to_owned(), notice);
        }
        notes.push(note);
    }
    for rel in taken_out(&previous, &wanted) {
        if let Some(path) = target(&rel) {
            if path.is_file() {
                match std::fs::remove_file(&path) {
                    Ok(()) => notes.push(format!("mods: took out {rel}")),
                    Err(error) => notes.push(format!("mods: could not take out {rel}: {error}")),
                }
            }
        }
    }
    let mut placed = Vec::new();
    for (rel, from) in &wanted {
        let Some(to) = target(rel) else { continue };
        if to.is_file() {
            if is_setting(rel) || same(from, &to) {
                placed.push(rel.clone());
                continue;
            }
            if !previous.contains(rel) {
                notes.push(format!(
                    "mods: {rel} is already in the build and is not the launcher's: left as it is"
                ));
                continue;
            }
        }
        if let Some(parent) = to.parent() {
            let _ = std::fs::create_dir_all(parent);
        }
        match std::fs::copy(from, &to) {
            Ok(_) => placed.push(rel.clone()),
            Err(error) => notes.push(format!("mods: could not copy {rel}: {error}")),
        }
    }
    if !on.is_empty() {
        notes.push(format!(
            "mods on: {}",
            on.iter()
                .filter_map(|id| find(id).map(|d| d.name))
                .collect::<Vec<_>>()
                .join(", ")
        ));
    }
    for (id, folder, keys) in PRESET_KEYS {
        if on.iter().any(|on| on == id) {
            if let Some(note) = preset_keys(folder, keys) {
                notes.push(note);
            }
        }
    }
    // The player's LinkoArts servers, for F10's Online tab (a fresh build has none); ours only
    // when this start is on one of them (`host::servers_ini`).
    if on.contains(MULTI) {
        write_servers(&super::host::servers_ini(ours));
    }
    // The character editor opens on F5 by its author, as Kerosene's menu does (the online mod
    // needs Kerosene): with both on, the editor goes to F2 unless the player chose a key. Home
    // was its key until LinkoArts servers took Home for the player's menu (the menu's
    // «Персонаж» opens the editor with whatever key is here); a Home of ours moves to F2.
    // Not F6: the build lets the mouse go on F6.
    if on.contains("modmee") && on.contains("kerosene") {
        if let Some(runner) = super::linko::runner_exe().parent() {
            let file = runner.join("plugins").join("modmee.ini");
            let original = std::fs::read_to_string(&file).unwrap_or_default();
            let text = editor_off_home(&original);
            let moved = text != original;
            let (text, mut set) = with_keys(&text, &[("editor_key", MODMEE_KEY)]);
            if moved {
                set.push(format!("editor_key={MODMEE_KEY} (was Home or F5)"));
            }
            if !set.is_empty() && file.parent().is_some_and(Path::is_dir) {
                match std::fs::write(&file, text) {
                    Ok(()) => notes.push(
                        "mods: Modmee's editor on F2 (F5 is Kerosene's menu, Home the server's)"
                            .to_owned(),
                    ),
                    Err(error) => notes.push(format!("mods: could not set Modmee's key: {error}")),
                }
            }
        }
    }
    // Modmee in Russian when the game or the launcher speaks it (the owner's word of 14 Dec 2026).
    if let Some(runner) = super::linko::runner_exe().parent() {
        let russian = crate::i18n::current() == crate::i18n::Locale::Ru
            || super::linko_menu::game_language()
                .is_some_and(|l| l.to_ascii_lowercase().starts_with("ru"));
        if let Some(note) = put_modmee_language(
            &runner.join("plugins"),
            &root().join(MODMEE_LANGUAGE_MARK),
            on.contains("modmee") && russian,
        ) {
            notes.push(note);
        }
    }
    // ViceHook's plugin reload off unless the player chose a key (whatever mods are on: the
    // build's own ViceHook loads the online mod too).
    let package_mods = super::linko::package_dir().join("mods");
    // An update or a clean reinstall of the build replaced its folder: the player's
    // ViceHook.ini (their keys) comes back from the launcher's copy first.
    if let Some(note) = bring_back_vicehook_ini(&package_mods, &kept_vicehook_ini()) {
        notes.push(note);
    }
    // A start before that ended without the launcher seeing it (closed meanwhile): the player's
    // own ViceHook.ini comes back before anything else is looked at.
    if let Some(note) = unlock_vicehook_keys(&package_mods, &locked_vicehook_ini()) {
        notes.push(note);
    }
    if let Some(note) = reload_key_off(&package_mods) {
        notes.push(note);
    }
    // Programs put aside before a start on one of our servers come back for a start elsewhere.
    if super::accounts::mods_allowed_for_run().is_none() {
        notes.extend(bring_back_foreign(&Places::now(), &disabled_dir()));
    }
    // Launcher 0.8.25's VISE nitro script out of the build: the online mod does the nitro now
    // (keymap.rs), in single player and on servers alike.
    if let Some(note) =
        super::keymap::take_out_vise_nitro(&super::linko::package_dir().join("runner"))
    {
        notes.push(note);
    }
    // On one of our servers VISE runs no Luau script (freecam and the like) and keeps no copy of
    // its menu to load: the scripts go aside with the programs put in by hand, back at a start
    // elsewhere.
    if ours {
        let runner = super::linko::package_dir().join("runner");
        let scripts = luau_scripts(&runner);
        if !scripts.is_empty() {
            match move_aside(&Places::now(), &disabled_dir(), &scripts) {
                Ok(n) => notes.push(format!(
                    "mods: {n} Luau scripts of VISE aside for this start on our server"
                )),
                Err(error) => {
                    notes.push(format!("mods: VISE's Luau scripts not put aside: {error}"))
                }
            }
        }
        for copy in vise_menu_copies(&runner) {
            let _ = std::fs::remove_file(copy);
        }
        // A file left out on our servers that the launcher did not put there (VISE put in by
        // hand, or found "already in the build"): deploy takes out only its own, and the check
        // for programs put in by hand takes it for VISE's. 14 Dec 2026: a player's vise-menu.asi
        // stayed, and the official server turned them away. Aside as those programs are.
        let left = left_out_present(&Places::now());
        if !left.is_empty() {
            match move_aside(&Places::now(), &disabled_dir(), &left) {
                Ok(n) => notes.push(format!(
                    "mods: {n} file(s) our servers do not allow, not the launcher's, aside for this start: {}",
                    left.join(", ")
                )),
                Err(error) => notes.push(format!(
                    "mods: {} not put aside: {error}",
                    left.join(", ")
                )),
            }
        }
    }
    // On one of our servers ViceHook's console and plugin reload are off for this start.
    if super::accounts::mods_allowed_for_run().is_some() {
        if let Some(note) = lock_vicehook_keys(&package_mods, &locked_vicehook_ini()) {
            notes.push(note);
        }
    }
    // Linkomods: what is on, in the Mods page's order, for the build's F10 tab.
    let community: Vec<&'static ModDef> = COMMUNITY.lock().unwrap().clone();
    let listed: Vec<(&str, &str)> = CATALOGUE
        .iter()
        .chain(community)
        .filter(|d| on.contains(d.id) && installed(d.id))
        .map(|d| (d.id, d.name))
        .collect();
    if let Some(note) = super::linkomods::write(&listed) {
        notes.push(note);
    }
    let _ = std::fs::create_dir_all(root());
    let _ = std::fs::write(
        deployed_file(),
        serde_json::to_string_pretty(&placed).unwrap_or_default(),
    );
    notes
}

/// Kerosene's hotkeys in a LinkoArts build. Kerosene picks them by the name of the program it
/// runs in, and the build's `LinkoArts-VI.exe` is neither `larp` nor `darner`: it took
/// VIctory's keys, the menu on F7 (the build's first-person view), the ghost on F9 (its fps
/// panel) and clean mode on F8 (its camera switch). These are its keys for larp (F5 is freed by
/// the launcher while Kerosene is on), with the ghost on Page Up (F4 is VISE's menu) and clean
/// mode on End. A key the player set stays; `auto` or none is set.
const KEROSENE_KEYS: [(&str, &str); 5] = [
    ("menu_key", "F5"),
    ("ghost_key", "Page Up"),
    ("noclip_key", "F11"),
    ("first_person_key", "F12"),
    ("clean_key", "End"),
];

/// Kerosene Multi's status line, on F8 by its author, which is the build's car camera switch:
/// F3 (read by LinkoArts' Kerosene Multi; the author's version does not know the key yet).
const MULTI_KEYS: [(&str, &str); 1] = [("hud_key", "f3")];

/// One key of a mod's settings file and the value the launcher gives it.
type IniKey = (&'static str, &'static str);

/// The keys the launcher gives a mod while it is on: (mod, its folder under `mods`, keys).
const PRESET_KEYS: [(&str, &str, &[IniKey]); 2] = [
    ("kerosene", "Kerosene", &KEROSENE_KEYS),
    ("kerosene-multi", "Multi", &MULTI_KEYS),
];

/// `keys` into `mods\<folder>\settings.ini`, where they are not set; a note for the log.
fn preset_keys(folder: &str, keys: &[(&str, &str)]) -> Option<String> {
    let file = super::linko::package_dir()
        .join("mods")
        .join(folder)
        .join("settings.ini");
    let text = std::fs::read_to_string(&file).unwrap_or_default();
    let (text, set) = with_keys(&text, keys);
    if set.is_empty() {
        return None;
    }
    if let Some(folder) = file.parent() {
        let _ = std::fs::create_dir_all(folder);
    }
    match std::fs::write(&file, text) {
        Ok(()) => Some(format!(
            "mods: {folder}'s keys for this build: {}",
            set.join(", ")
        )),
        Err(error) => Some(format!("mods: could not set {folder}'s keys: {error}")),
    }
}

/// `text` with the `keys` it lacks (or has as `auto`), and which were set.
/// ViceHook reloads every plugin on Insert by default: a press by mistake broke the game (the
/// online mod lives through it since its release .10, but the server still loses the player for
/// a few seconds). `none` is ViceHook's own word for no key (0.3.4 `keyFromText`: `none`, `off`,
/// `0` or nothing; it writes `none` itself), in `[keys]` of `ViceHook.ini` beside `ViceHook.dll`.
const RELOAD_KEY_OFF: &str = "reload_key=none";

/// `mods\ViceHook.ini` with `reload_key=none` when ViceHook is in `mods` and the file has no
/// `reload_key` in `[keys]` (no file at all included); a key the player set (in Kerosene's
/// hotkeys, which write the file, or by hand) is left. A note for the log when it was written.
fn reload_key_off(mods: &Path) -> Option<String> {
    if !mods.join("ViceHook.dll").is_file() {
        return None;
    }
    let file = mods.join("ViceHook.ini");
    let bytes = match std::fs::read(&file) {
        Ok(bytes) => bytes,
        Err(error) if error.kind() == std::io::ErrorKind::NotFound => Vec::new(),
        Err(error) => return Some(format!("mods: could not read ViceHook.ini: {error}")),
    };
    let text = ini_with_reload_key_off(&bytes)?;
    Some(match std::fs::write(&file, text) {
        Ok(()) => "mods: ViceHook's plugin reload key off (ViceHook.ini [keys] reload_key=none)"
            .to_owned(),
        Err(error) => format!("mods: could not turn ViceHook's reload key off: {error}"),
    })
}

/// The launcher's copy of the build's `mods\ViceHook.ini`, which no mod ships: ViceHook writes
/// it itself when a key changes (Kerosene's Settings > Hotkeys), and the launcher its
/// `reload_key=none`. An update or a clean reinstall of the build replaces the folder.
fn kept_vicehook_ini() -> PathBuf {
    root().join("ViceHook.ini")
}

/// Before the game: the kept `ViceHook.ini` into `mods` where ViceHook is and the build has no
/// file of its own (a file there is the newer one: the game wrote it). A note for the log.
fn bring_back_vicehook_ini(mods: &Path, kept: &Path) -> Option<String> {
    let file = mods.join("ViceHook.ini");
    if file.exists() || !kept.is_file() || !mods.join("ViceHook.dll").is_file() {
        return None;
    }
    Some(match std::fs::copy(kept, &file) {
        Ok(_) => {
            "mods: ViceHook.ini put back (the player's keys, kept from the build before)".to_owned()
        }
        Err(error) => format!("mods: could not put ViceHook.ini back: {error}"),
    })
}

/// After the game: the build's `ViceHook.ini`, whole, to the launcher's copy when it changed.
fn keep_vicehook_ini(mods: &Path, kept: &Path) {
    let file = mods.join("ViceHook.ini");
    if file.is_file() && !same(&file, kept) {
        if let Some(folder) = kept.parent() {
            let _ = std::fs::create_dir_all(folder);
        }
        let _ = std::fs::copy(&file, kept);
    }
}

/// The mods on for the coming start: the ones on, and on one of our servers only those its list
/// lets in (`accounts::mods_allowed_for_run`); and the names of those left off for it. Nothing in
/// the launcher's own choice changes.
fn on_for_run() -> (BTreeSet<String>, Vec<String>) {
    let allowed = super::accounts::mods_allowed_for_run();
    split_for_run(&enabled(), allowed.as_deref(), &|id| {
        let name = find(id).map_or_else(|| id.to_owned(), |d| d.name.to_owned());
        (name, record(id).map(|r| r.files).unwrap_or_default())
    })
}

/// [`on_for_run`] with what is known of a mod (`about`: its name and its files).
fn split_for_run(
    on: &BTreeSet<String>,
    allowed: Option<&[String]>,
    about: &dyn Fn(&str) -> (String, Vec<String>),
) -> (BTreeSet<String>, Vec<String>) {
    let Some(allowed) = allowed else {
        return (on.clone(), Vec::new());
    };
    let mut kept = BTreeSet::new();
    let mut off = Vec::new();
    for id in on {
        let (name, files) = about(id);
        if mod_allowed(id, &name, &files, allowed) {
            kept.insert(id.clone());
        } else {
            off.push(name);
        }
    }
    (kept, off)
}

/// Whether a server's list lets the mod `id` in: an entry naming its id, its name or one of its
/// files (`Multi.asi`, `mods/Multi.asi`, `Multi`), without case.
fn mod_allowed(id: &str, name: &str, files: &[String], allowed: &[String]) -> bool {
    allowed.iter().any(|entry| {
        let entry = entry.trim().to_ascii_lowercase();
        entry == id.to_ascii_lowercase()
            || entry == name.to_ascii_lowercase()
            || files.iter().any(|file| {
                let file = file.to_ascii_lowercase();
                let base = file.rsplit('/').next().unwrap_or(&file);
                let stem = base.rsplit_once('.').map_or(base, |(stem, _)| stem);
                entry == file || entry == base || entry == stem
            })
    })
}

// ---------------------------------------------------------------------------------------------
// Programs in the build that are neither the build's nor a mod of the launcher's (a trainer, a
// menu put in by hand: CptnTrainer.dll and Menyoo in players' reports): our servers do not let
// them in, so before a start there the player is asked to put them aside.

/// Where they are put aside, each at its place in the build, with the list of what was moved.
fn disabled_dir() -> PathBuf {
    super::workspace().join("disabled-mods")
}

/// The names an ASI loader takes beside a program: a DLL of such a name in the runner's folder
/// loads plugins.
const LOADER_NAMES: &[&str] = &[
    "dinput8.dll",
    "version.dll",
    "winmm.dll",
    "xinput1_3.dll",
    "xinput1_4.dll",
    "xinput9_1_0.dll",
    "d3d9.dll",
    "d3d10.dll",
    "d3d11.dll",
    "dsound.dll",
    "msacm32.dll",
    "winhttp.dll",
    "wininet.dll",
    "dxgi.dll",
    "vorbisfile.dll",
    "binkw64.dll",
];

/// Where the places [`foreign_in`] names are: the build's folder (`mods/...`, `runner/...`) and
/// `%LOCALAPPDATA%` (`LOCALAPPDATA/larp/mods/...`: larp loads the mods there too).
struct Places {
    package: PathBuf,
    local: Option<PathBuf>,
}

impl Places {
    fn now() -> Places {
        Places {
            package: super::linko::package_dir(),
            local: std::env::var_os("LOCALAPPDATA").map(PathBuf::from),
        }
    }

    /// The file a place names; none for `LOCALAPPDATA/...` without one.
    fn path(&self, rel: &str) -> Option<PathBuf> {
        let (base, rest) = match rel.strip_prefix("LOCALAPPDATA/") {
            Some(rest) => (self.local.clone()?, rest),
            None => (self.package.clone(), rel),
        };
        Some(rest.split('/').fold(base, |p, part| p.join(part)))
    }
}

/// The files a game started from the build loads as a plugin, in the folders larp and the
/// plugin hosts look in (world-sync 22740a8: the online mod sees them too, and the server refuses
/// by them), that neither `known` (the launcher's mods' files, `mods/...` and `runner/...`, lower
/// case) nor the server's `allowed` list (a file's name or its name without extension, as
/// `mods_allowed` has `achievements`, `winmm`) names: `.asi` and `.dll` in the build's `mods\`
/// (larp loads every one), `runner\mods\` (beside the program) and `%LOCALAPPDATA%\larp\mods\`;
/// `.asi` and the loaders' names in `runner\`; `.asi` and `.dll` in `runner\plugins\` and
/// `runner\scripts\`. As `mods/...`, `runner/...`, `LOCALAPPDATA/larp/mods/...`.
fn foreign_in(places: &Places, known: &BTreeSet<String>, allowed: &[String]) -> Vec<String> {
    let allowed: Vec<String> = allowed
        .iter()
        .map(|a| a.trim().to_ascii_lowercase())
        .collect();
    let mut found = Vec::new();
    let mut look = |dir: &Path, rel: &str, take: &dyn Fn(&str) -> bool| {
        let Ok(entries) = std::fs::read_dir(dir) else {
            return;
        };
        for entry in entries.flatten() {
            if !entry.file_type().is_ok_and(|t| t.is_file()) {
                continue;
            }
            let name = entry.file_name().to_string_lossy().into_owned();
            let lower = name.to_ascii_lowercase();
            let stem = lower
                .rsplit_once('.')
                .map_or(lower.as_str(), |(stem, _)| stem);
            let path = format!("{rel}/{name}");
            if take(&lower)
                && !known.contains(&path.to_ascii_lowercase())
                && !allowed.iter().any(|a| *a == lower || a == stem)
            {
                found.push(path);
            }
        }
    };
    let plugin = |n: &str| n.ends_with(".asi") || n.ends_with(".dll");
    let package = &places.package;
    look(&package.join("mods"), "mods", &plugin);
    look(&package.join("runner"), "runner", &|n| {
        n.ends_with(".asi") || LOADER_NAMES.contains(&n)
    });
    look(&package.join("runner").join("mods"), "runner/mods", &plugin);
    look(
        &package.join("runner").join("plugins"),
        "runner/plugins",
        &plugin,
    );
    look(
        &package.join("runner").join("scripts"),
        "runner/scripts",
        &plugin,
    );
    if let Some(local) = &places.local {
        look(
            &local.join("larp").join("mods"),
            "LOCALAPPDATA/larp/mods",
            &plugin,
        );
    }
    found.sort();
    found
}

/// Every file of the launcher's mods (installed, on or off), what was put in at the last start,
/// and the build's own ViceHook, lower case.
fn known_files() -> BTreeSet<String> {
    let mut known: BTreeSet<String> = BTreeSet::new();
    if let Ok(entries) = std::fs::read_dir(root()) {
        for entry in entries.flatten() {
            let id = entry.file_name().to_string_lossy().into_owned();
            if let Some(rec) = record(&id) {
                known.extend(rec.files.iter().map(|f| f.to_ascii_lowercase()));
            }
        }
    }
    if let Ok(text) = std::fs::read_to_string(deployed_file()) {
        if let Ok(list) = serde_json::from_str::<Vec<String>>(&text) {
            known.extend(list.iter().map(|f| f.to_ascii_lowercase()));
        }
    }
    known.insert("mods/vicehook.dll".to_owned());
    known
}

/// The programs our server at `server` would not let in (see [`foreign_in`]): not the launcher's
/// mods, nor in its list of allowed mods.
pub(crate) fn foreign_files(server: &str) -> Vec<String> {
    foreign_in(
        &Places::now(),
        &known_files(),
        &super::accounts::allowed_on(server),
    )
}

/// Moves `files` (as [`foreign_in`] names them) from their `places` into `store`, each at its
/// place, and adds them to its list. Nothing is deleted; a file already in `store` under that
/// name is kept and the new one put beside it as `name (2).ext`. How many were moved.
fn move_aside(places: &Places, store: &Path, files: &[String]) -> Result<usize, String> {
    let list_file = store.join("moved.json");
    let mut list: Vec<(String, String)> = std::fs::read_to_string(&list_file)
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .unwrap_or_default();
    let mut moved = 0;
    for rel in files {
        if !rel
            .split('/')
            .all(|p| !p.is_empty() && p != ".." && p != ".")
        {
            continue;
        }
        let Some(from) = places.path(rel) else {
            continue;
        };
        if !from.is_file() {
            continue;
        }
        let mut kept_as = rel.clone();
        let mut to = rel
            .split('/')
            .fold(store.to_path_buf(), |p, part| p.join(part));
        let mut n = 2;
        while to.exists() {
            let (stem, ext) = rel.rsplit_once('.').unwrap_or((rel.as_str(), ""));
            kept_as = format!("{stem} ({n}).{ext}");
            to = kept_as
                .split('/')
                .fold(store.to_path_buf(), |p, part| p.join(part));
            n += 1;
        }
        if let Some(parent) = to.parent() {
            std::fs::create_dir_all(parent).map_err(|e| e.to_string())?;
        }
        std::fs::rename(&from, &to)
            .or_else(|_| std::fs::copy(&from, &to).and_then(|_| std::fs::remove_file(&from)))
            .map_err(|e| msg!("Could not move {file}: {e}", file = rel))?;
        list.push((rel.clone(), kept_as));
        moved += 1;
    }
    std::fs::create_dir_all(store).map_err(|e| e.to_string())?;
    std::fs::write(
        &list_file,
        serde_json::to_string_pretty(&list).unwrap_or_default(),
    )
    .map_err(|e| e.to_string())?;
    Ok(moved)
}

/// Before a start that is not on one of our servers: what was put aside goes back to its place,
/// unless a file is there now (then it stays aside, said). Notes for the log.
fn bring_back_foreign(places: &Places, store: &Path) -> Vec<String> {
    let list_file = store.join("moved.json");
    let Some(list) = std::fs::read_to_string(&list_file)
        .ok()
        .and_then(|t| serde_json::from_str::<Vec<(String, String)>>(&t).ok())
    else {
        return Vec::new();
    };
    let mut notes = Vec::new();
    let mut left = Vec::new();
    for (rel, kept_as) in list {
        let from = kept_as
            .split('/')
            .fold(store.to_path_buf(), |p, part| p.join(part));
        let Some(to) = places.path(&rel) else {
            left.push((rel, kept_as));
            continue;
        };
        if !from.is_file() {
            continue;
        }
        if to.exists() {
            notes.push(format!(
                "mods: {rel} stays in disabled-mods: there is a file of that name there now"
            ));
            left.push((rel, kept_as));
            continue;
        }
        let back = to
            .parent()
            .map_or(Ok(()), std::fs::create_dir_all)
            .and_then(|_| std::fs::rename(&from, &to));
        match back {
            Ok(()) => notes.push(format!("mods: {rel} back from disabled-mods")),
            Err(error) => {
                notes.push(format!("mods: {rel} not back from disabled-mods: {error}"));
                left.push((rel, kept_as));
            }
        }
    }
    if left.is_empty() {
        let _ = std::fs::remove_file(&list_file);
    } else {
        let _ = std::fs::write(
            &list_file,
            serde_json::to_string_pretty(&left).unwrap_or_default(),
        );
    }
    notes
}

/// «Убрать их в отдельную папку»: the programs [`foreign_files`] finds now go aside. How many.
pub(crate) fn put_foreign_aside(server: &str) -> Result<usize, String> {
    let files = foreign_files(server);
    move_aside(&Places::now(), &disabled_dir(), &files)
}

/// A mod's files a start on one of our servers does not get: VISE's menu, a trainer of its own
/// (world-sync, 14 Dec 2026); Modmee needs only VISE's core, xinput1_4.dll, vise-luau and vise-vfs.
const OUR_SERVER_LEFT_OUT: &[(&str, &str)] = &[("vise", "runner/plugins/vise-menu.asi")];

/// The files of [`OUR_SERVER_LEFT_OUT`] in the build now, whoever put them there.
fn left_out_present(places: &Places) -> Vec<String> {
    OUR_SERVER_LEFT_OUT
        .iter()
        .map(|(_, rel)| (*rel).to_owned())
        .filter(|rel| places.path(rel).is_some_and(|p| p.is_file()))
        .collect()
}

fn left_out_on_our_server(id: &str, rel: &str) -> bool {
    OUR_SERVER_LEFT_OUT
        .iter()
        .any(|(mod_id, file)| *mod_id == id && file.eq_ignore_ascii_case(rel))
}

/// The Luau scripts VISE runs by itself: the `.luau` files at the top of `runner\scripts\`
/// (its Luau plugin does not look in the folders under it: `examples\`, `lib\`). As `runner/...`.
fn luau_scripts(runner: &Path) -> Vec<String> {
    let mut found: Vec<String> = std::fs::read_dir(runner.join("scripts"))
        .into_iter()
        .flatten()
        .flatten()
        .filter(|e| e.file_type().is_ok_and(|t| t.is_file()))
        .map(|e| e.file_name().to_string_lossy().into_owned())
        .filter(|name| name.to_ascii_lowercase().ends_with(".luau"))
        .map(|name| format!("runner/scripts/{name}"))
        .collect();
    found.sort();
    found
}

/// VISE's copies of its menu in `plugins\.vise-hot\` (`vise-menu.<pid>.<n>.asi`, made when it
/// loads a plugin): none is to be left for a start on our server.
fn vise_menu_copies(runner: &Path) -> Vec<PathBuf> {
    std::fs::read_dir(runner.join("plugins").join(".vise-hot"))
        .into_iter()
        .flatten()
        .flatten()
        .map(|e| e.path())
        .filter(|p| {
            p.file_name()
                .map(|n| n.to_string_lossy().to_ascii_lowercase())
                .is_some_and(|n| n.starts_with("vise-menu.") && n.ends_with(".asi"))
        })
        .collect()
}

/// ViceHook's keys a start on one of our servers has: no console, no plugin reload.
const LOCKED_KEYS: [(&str, &str); 2] = [("console_key", "none"), ("reload_key", "none")];

/// The player's own `ViceHook.ini` while a start on one of our servers has its keys off (a file
/// of that name ending `.none`: the player had none).
fn locked_vicehook_ini() -> PathBuf {
    root().join("ViceHook.ini.player")
}

fn no_file_mark(kept: &Path) -> PathBuf {
    kept.with_extension("none")
}

/// Before a start on one of our servers: the player's `ViceHook.ini` kept at `kept`, and the
/// build's has [`LOCKED_KEYS`]. A copy already kept (a start whose end the launcher did not see)
/// is the player's and stays. A note for the log.
fn lock_vicehook_keys(mods: &Path, kept: &Path) -> Option<String> {
    if !mods.join("ViceHook.dll").is_file() {
        return None;
    }
    let file = mods.join("ViceHook.ini");
    let bytes = std::fs::read(&file).ok();
    if !kept.exists() && !no_file_mark(kept).exists() {
        if let Some(folder) = kept.parent() {
            let _ = std::fs::create_dir_all(folder);
        }
        let saved = match &bytes {
            Some(bytes) => std::fs::write(kept, bytes),
            None => std::fs::write(no_file_mark(kept), b""),
        };
        if let Err(error) = saved {
            return Some(format!(
                "mods: ViceHook's keys left as they are (the player's file not kept: {error})"
            ));
        }
    }
    let text = ini_edited(&bytes.unwrap_or_default(), &|t| {
        Some(with_keys_set(t, &LOCKED_KEYS))
    })?;
    Some(match std::fs::write(&file, text) {
        Ok(()) => {
            "mods: ViceHook's console and plugin reload off for this start on our server".to_owned()
        }
        Err(error) => format!("mods: could not turn ViceHook's console off: {error}"),
    })
}

/// After a start on one of our servers (or before the next, when the launcher did not see its
/// end): the player's own `ViceHook.ini` back as it was. A note for the log.
fn unlock_vicehook_keys(mods: &Path, kept: &Path) -> Option<String> {
    let file = mods.join("ViceHook.ini");
    if kept.is_file() {
        let bytes = std::fs::read(kept).ok()?;
        std::fs::write(&file, bytes).ok()?;
        let _ = std::fs::remove_file(kept);
    } else if no_file_mark(kept).is_file() {
        let _ = std::fs::remove_file(&file);
        let _ = std::fs::remove_file(no_file_mark(kept));
    } else {
        return None;
    }
    Some("mods: the player's own ViceHook keys back".to_owned())
}

/// `bytes` of an ini edited as text by `edit`, in the file's own encoding: UTF-16 after its
/// byte-order mark, else byte for byte (the names edited are ASCII). None when `edit` says so.
fn ini_edited(bytes: &[u8], edit: &dyn Fn(&str) -> Option<String>) -> Option<Vec<u8>> {
    if let Some(body) = bytes.strip_prefix(&[0xff, 0xfe]) {
        let units: Vec<u16> = body
            .chunks_exact(2)
            .map(|pair| u16::from_le_bytes([pair[0], pair[1]]))
            .collect();
        let text = edit(&String::from_utf16_lossy(&units))?;
        let mut out = vec![0xff, 0xfe];
        out.extend(text.encode_utf16().flat_map(u16::to_le_bytes));
        return Some(out);
    }
    // Each byte as the character of the same number, and back: nothing but ASCII changes.
    let text: String = bytes.iter().map(|&byte| char::from(byte)).collect();
    let text = edit(&text)?;
    Some(text.chars().map(|c| c as u8).collect())
}

/// `text` (an ini) with each of `keys` set in `[keys]`: its lines there replaced (every one, as
/// Windows reads the first), the ones missing put first in the first `[keys]`, or a `[keys]` of
/// their own at the end. Every other line stays.
fn with_keys_set(text: &str, keys: &[(&str, &str)]) -> String {
    let newline = if text.contains('\n') && !text.contains("\r\n") {
        "\n"
    } else {
        "\r\n"
    };
    let mut out = String::with_capacity(text.len() + 64);
    let mut section = String::new();
    let mut seen = vec![false; keys.len()];
    let mut keys_at = None;
    for line in text.split_inclusive('\n') {
        let trimmed = line.trim();
        if let Some(name) = trimmed.strip_prefix('[') {
            section = name
                .split(']')
                .next()
                .unwrap_or("")
                .trim()
                .to_ascii_lowercase();
            out.push_str(line);
            if section == "keys" && keys_at.is_none() {
                if !line.ends_with('\n') {
                    out.push_str(newline);
                }
                keys_at = Some(out.len());
            }
            continue;
        }
        let named = (section == "keys")
            .then(|| trimmed.split_once('='))
            .flatten()
            .and_then(|(key, _)| {
                keys.iter()
                    .position(|(k, _)| key.trim().eq_ignore_ascii_case(k))
            });
        match named {
            Some(i) => {
                seen[i] = true;
                let end = if line.ends_with("\r\n") {
                    "\r\n"
                } else if line.ends_with('\n') {
                    "\n"
                } else {
                    ""
                };
                out.push_str(&format!("{}={}{end}", keys[i].0, keys[i].1));
            }
            None => out.push_str(line),
        }
    }
    let missing: String = keys
        .iter()
        .zip(&seen)
        .filter(|(_, seen)| !**seen)
        .map(|((k, v), _)| format!("{k}={v}{newline}"))
        .collect();
    if !missing.is_empty() {
        match keys_at {
            Some(at) => out.insert_str(at, &missing),
            None => {
                if !out.is_empty() && !out.ends_with('\n') {
                    out.push_str(newline);
                }
                out.push_str(&format!("[keys]{newline}{missing}"));
            }
        }
    }
    out
}

/// The bytes of a `ViceHook.ini` with [`RELOAD_KEY_OFF`] put in `[keys]`, every other byte kept;
/// `None` when `[keys]` has a `reload_key` already. Windows reads the file (ViceHook uses
/// `GetPrivateProfileStringW`) as UTF-16 after its byte-order mark, else in the ANSI code page:
/// the first is kept UTF-16, the second is edited byte for byte (its names are ASCII).
fn ini_with_reload_key_off(bytes: &[u8]) -> Option<Vec<u8>> {
    ini_edited(bytes, &with_reload_key_off)
}

/// `text` (an ini) with [`RELOAD_KEY_OFF`] as the first line of its first `[keys]` section, or a
/// `[keys]` section of its own at the end; `None` when a `[keys]` section has `reload_key`.
/// Section and key names are matched as Windows does, without case.
fn with_reload_key_off(text: &str) -> Option<String> {
    let mut section = String::new();
    let mut keys_at = None;
    let mut at = 0;
    for line in text.split_inclusive('\n') {
        at += line.len();
        let trimmed = line.trim();
        if let Some(name) = trimmed.strip_prefix('[') {
            section = name
                .split(']')
                .next()
                .unwrap_or("")
                .trim()
                .to_ascii_lowercase();
            if section == "keys" && keys_at.is_none() {
                keys_at = Some(at);
            }
        } else if section == "keys"
            && trimmed
                .split_once('=')
                .is_some_and(|(key, _)| key.trim().eq_ignore_ascii_case("reload_key"))
        {
            return None;
        }
    }
    // The file's own line breaks; Windows' where it has none yet.
    let newline = if text.contains('\n') && !text.contains("\r\n") {
        "\n"
    } else {
        "\r\n"
    };
    let mut out = text.to_owned();
    match keys_at {
        Some(at) => {
            // A `[keys]` line at the very end of the file has no line break of its own yet.
            let lead = if out[..at].ends_with('\n') {
                ""
            } else {
                newline
            };
            out.insert_str(at, &format!("{lead}{RELOAD_KEY_OFF}{newline}"));
        }
        None => {
            if !out.is_empty() && !out.ends_with('\n') {
                out.push_str(newline);
            }
            out.push_str(&format!("[keys]{newline}{RELOAD_KEY_OFF}{newline}"));
        }
    }
    Some(out)
}

/// LinkoArts' Russian of Modmee's texts, in the format of its `modmee_language.example.tsv`:
/// Modmee reads `runner\plugins\modmee_language.tsv`.
const MODMEE_RU: &[u8] = include_bytes!("../../linkoarts/modmee_language.ru.tsv");

/// The SHA-256 of the translation the launcher last put in (in its own folder): a file there of
/// another hash is the player's own and is left.
const MODMEE_LANGUAGE_MARK: &str = "modmee_language.sha256";

/// Modmee's translation in `plugins` (Modmee's folder in the build): ours put in when `wanted`
/// (Modmee on and Russian spoken) and taken out when not, a file of the player's own left either
/// way. `mark` keeps the hash of the one put in. A note for the log when something changed.
/// The translations of ours the launcher put in before (their SHA-256): one of them is ours to
/// replace even without the mark (a mark lost, or the file put in by hand from our own copy).
/// 164 lines (fcea6ee1), 603 lines (7864f467).
const MODMEE_RU_EARLIER: &[&str] = &[
    "67de38ea0613fe4e5a5c542b9da591468965e2e8558d441f71ccc4352f2cc428",
    "4aef8485b25b937a3329ecb58935217c2da459a81729fd29331356dff1ed37bd",
];

/// Whether a translation of `hash` is ours: the one now (`ours`), the one the mark says was put
/// in (`put`), or an earlier one of ours.
fn modmee_language_is_ours(hash: &str, ours: &str, put: &str) -> bool {
    hash == ours || hash == put || MODMEE_RU_EARLIER.contains(&hash)
}

fn put_modmee_language(plugins: &Path, mark: &Path, wanted: bool) -> Option<String> {
    let file = plugins.join("modmee_language.tsv");
    let ours = hex(ring::digest::digest(&ring::digest::SHA256, MODMEE_RU).as_ref());
    let put = std::fs::read_to_string(mark)
        .unwrap_or_default()
        .trim()
        .to_owned();
    let there = std::fs::read(&file)
        .ok()
        .map(|bytes| hex(ring::digest::digest(&ring::digest::SHA256, &bytes).as_ref()));
    // The player's own: not ours now, nor one we put in before.
    if there
        .as_ref()
        .is_some_and(|h| !modmee_language_is_ours(h, &ours, &put))
    {
        return None;
    }
    if !wanted {
        if there.is_some() {
            let _ = std::fs::remove_file(&file);
            let _ = std::fs::remove_file(mark);
            return Some("mods: Modmee's Russian taken out".to_owned());
        }
        return None;
    }
    if !plugins.is_dir() {
        return None;
    }
    let _ = std::fs::create_dir_all(mark.parent().unwrap_or(plugins));
    let _ = std::fs::write(mark, &ours);
    if there.as_deref() == Some(ours.as_str()) {
        return None;
    }
    Some(match std::fs::write(&file, MODMEE_RU) {
        Ok(()) => "mods: Modmee in Russian (runner\\plugins\\modmee_language.tsv)".to_owned(),
        Err(error) => format!("mods: could not put Modmee's Russian in: {error}"),
    })
}

// ---------------------------------------------------------------------------------------------
// LinkoArts' build of Modmee's core: Modmee's own `modmee_core.dll` of one version with a way in
// for the online mod to put a player's saved look on (`MODMEE_LOOK_API`; modmee-src, branch
// `linkoarts-look-api`, GPL-3.0-or-later as Modmee). It goes over the core of the Modmee version
// it was made from and no other: with another version the player keeps Modmee's own, and looks
// from the online menu are not worn.

/// One build of ours of Modmee's core, published in a release of the build's repository (LA-Port).
struct OurModmee {
    /// Modmee's release it is made from (its tag).
    modmee_tag: &'static str,
    /// Our release in the build's repository that has it as `modmee_core.dll`.
    release: &'static str,
    sha256: &'static str,
    size: u64,
}

const OUR_MODMEE: &[OurModmee] = &[OurModmee {
    modmee_tag: "v0.35.2",
    release: "modmee-linkoarts-0.35.2-1",
    sha256: "38cc8dc37e67ad6cacecab3d9d011e238f7ece2e30c0fa529400d8b5e4a228d3",
    size: 3_909_632,
}];

/// Modmee's core in the build, and the notice that goes beside ours.
const MODMEE_CORE: &str = "runner/plugins/modmee_core/modmee_core.dll";
const MODMEE_NOTICE: &str = "runner/plugins/modmee_core/NOTICE-LinkoArts.md";
const MODMEE_NOTICE_TEXT: &[u8] = include_bytes!("../../linkoarts/modmee-NOTICE-LinkoArts.md");

/// Our build of the core for Modmee's release `tag`, if there is one.
fn our_modmee_for(tag: &str) -> Option<&'static OurModmee> {
    OUR_MODMEE
        .iter()
        .find(|o| o.modmee_tag.eq_ignore_ascii_case(tag.trim()))
}

fn our_modmee_dir(ours: &OurModmee) -> PathBuf {
    root().join("modmee-linkoarts").join(ours.release)
}

/// Whether `path` is `ours`, byte for byte as published.
fn is_our_modmee(path: &Path, ours: &OurModmee) -> bool {
    std::fs::read(path).is_ok_and(|bytes| {
        bytes.len() as u64 == ours.size
            && hex(ring::digest::digest(&ring::digest::SHA256, &bytes).as_ref()) == ours.sha256
    })
}

/// Our core for the installed Modmee and its notice, when there is one and it is here and whole.
fn our_modmee_here(tag: &str) -> Option<(&'static OurModmee, PathBuf, PathBuf)> {
    let ours = our_modmee_for(tag)?;
    let dir = our_modmee_dir(ours);
    let dll = dir.join("modmee_core.dll");
    if !is_our_modmee(&dll, ours) {
        return None;
    }
    let notice = dir.join("NOTICE-LinkoArts.md");
    if std::fs::read(&notice).ok().as_deref() != Some(MODMEE_NOTICE_TEXT) {
        std::fs::write(&notice, MODMEE_NOTICE_TEXT).ok()?;
    }
    Some((ours, dll, notice))
}

/// Gets our core for the installed Modmee when there is one for its version and it is not here
/// yet: from our release on GitHub, else the MurCHAT mirror (only the same file, by its SHA-256).
/// A line for the log when something was done or failed.
pub(crate) fn fetch_our_modmee() -> Option<String> {
    let tag = record("modmee").filter(|_| installed("modmee"))?.tag;
    let ours = our_modmee_for(&tag)?;
    if our_modmee_here(&tag).is_some() {
        return None;
    }
    let found = Found {
        tag: ours.release.to_owned(),
        asset: "modmee_core.dll".to_owned(),
        size: ours.size,
        url: format!(
            "https://github.com/{}/releases/download/{}/modmee_core.dll",
            super::linko::GITHUB,
            ours.release
        ),
        sha256: Some(ours.sha256.to_owned()),
        mirror: String::new(),
        repo: String::new(),
        licences: Vec::new(),
    };
    let bytes = match download("modmee-linkoarts", &found) {
        Ok(bytes) => bytes,
        Err(error) => {
            return Some(format!(
                "mods: LinkoArts' Modmee core {} could not be downloaded: {error}",
                ours.release
            ))
        }
    };
    let dir = our_modmee_dir(ours);
    let part = dir.join("modmee_core.dll.part");
    let put = std::fs::create_dir_all(&dir)
        .and_then(|()| std::fs::write(&part, &bytes))
        .and_then(|()| std::fs::rename(&part, dir.join("modmee_core.dll")));
    Some(match put {
        Ok(()) => format!(
            "mods: LinkoArts' Modmee core {} downloaded (for Modmee {tag})",
            ours.release
        ),
        Err(error) => {
            let _ = std::fs::remove_file(&part);
            format!(
                "mods: LinkoArts' Modmee core {} could not be kept: {error}",
                ours.release
            )
        }
    })
}

/// What a start puts as Modmee's core (`deploy`): ours over Modmee `tag`'s own when it is here,
/// with its notice beside it, and a line for the log.
fn modmee_core_for_start(
    tag: &str,
    here: Option<(&'static OurModmee, PathBuf, PathBuf)>,
) -> (Option<(PathBuf, PathBuf)>, String) {
    match (our_modmee_for(tag), here) {
        (Some(_), Some((ours, dll, notice))) => (
            Some((dll, notice)),
            format!(
                "mods: Modmee {tag} with LinkoArts' core {} (looks from the online menu)",
                ours.release
            ),
        ),
        (Some(ours), None) => (
            None,
            format!(
                "mods: LinkoArts' core {} for Modmee {tag} is not downloaded yet: Modmee's own this start (looks from the online menu are not worn)",
                ours.release
            ),
        ),
        (None, _) => (
            None,
            format!(
                "mods: no LinkoArts core for Modmee {tag}: Modmee's own (looks from the online menu are not worn)"
            ),
        ),
    }
}

/// Modmee's editor key with Kerosene on (see `deploy`).
const MODMEE_KEY: &str = "F2";

/// `text` (Modmee's ini) with an editor key of Home put on [`MODMEE_KEY`]; anything else kept.
/// Also an editor on F5, Kerosene's menu (locked on our servers): it would never open there.
fn editor_off_home(text: &str) -> String {
    let home = text
        .lines()
        .map(str::trim)
        .filter(|line| !line.starts_with(['#', ';', '[']))
        .filter_map(|line| line.split_once('='))
        .any(|(k, v)| {
            k.trim() == "editor_key"
                && (v.trim().eq_ignore_ascii_case("HOME") || v.trim().eq_ignore_ascii_case("F5"))
        });
    if home {
        with_ini_value(text, "editor_key", MODMEE_KEY)
    } else {
        text.to_owned()
    }
}

fn with_keys(text: &str, keys: &[(&str, &str)]) -> (String, Vec<String>) {
    let mut out = text.to_owned();
    let mut set = Vec::new();
    for &(key, value) in keys {
        let now = text
            .lines()
            .map(str::trim)
            .filter(|line| !line.starts_with(['#', ';', '[']))
            .find_map(|line| {
                let (k, v) = line.split_once('=')?;
                (k.trim() == key).then(|| v.trim().to_owned())
            });
        if now
            .as_deref()
            .is_some_and(|v| !v.is_empty() && !v.eq_ignore_ascii_case("auto"))
        {
            continue;
        }
        out = with_ini_value(&out, key, value);
        set.push(format!("{key}={value}"));
    }
    (out, set)
}

/// After the game: the player's changes to the setting files of the enabled mods come back to
/// the launcher's copy, so an update of the build does not lose them.
pub(crate) fn harvest() {
    for id in enabled() {
        let Some(rec) = record(&id) else { continue };
        for rel in rec.files.iter().filter(|r| is_setting(r)) {
            if let Some(from) = target(rel) {
                let to = files_dir(&id).join(rel);
                if from.is_file() && !same(&from, &to) {
                    let _ = std::fs::copy(&from, &to);
                }
            }
        }
    }
    // The player's own ViceHook.ini back after a start on one of our servers, then kept.
    let _ = unlock_vicehook_keys(
        &super::linko::package_dir().join("mods"),
        &locked_vicehook_ini(),
    );
    // ViceHook's keys, whatever mods are on (see `deploy`).
    keep_vicehook_ini(
        &super::linko::package_dir().join("mods"),
        &kept_vicehook_ini(),
    );
}

// ---------------------------------------------------------------------------------------------
// Kerosene Multi's settings and status, for the launcher's Multiplayer panel.

const MULTI: &str = "kerosene-multi";
const MULTI_SETTINGS: &str = "mods/Multi/settings.ini";
const MULTI_STATUS: &str = "mods/Multi/status.ini";

fn ini_lines(text: &str) -> BTreeMap<String, String> {
    text.lines()
        .filter(|l| !l.trim_start().starts_with('#'))
        .filter_map(|l| l.split_once('='))
        .map(|(k, v)| (k.trim().to_owned(), v.trim().to_owned()))
        .collect()
}

/// `text` with `key=value` set: the line replaced where it is, else added at the end.
fn ini_put(text: &str, key: &str, value: &str) -> String {
    let mut found = false;
    let mut out: Vec<String> = text
        .lines()
        .map(|line| {
            let is_key = !line.trim_start().starts_with('#')
                && line.split_once('=').is_some_and(|(k, _)| k.trim() == key);
            if is_key && !found {
                found = true;
                format!("{key}={value}")
            } else {
                line.to_owned()
            }
        })
        .collect();
    if !found {
        out.push(format!("{key}={value}"));
    }
    out.join("\n") + "\n"
}

/// The settings file the game reads now (the build's), else the launcher's copy.
/// LinkoArts' release of the online mod installed here (6 for `v1.1.1-linkoarts.6`); 0 when it
/// is not installed or is older than the releases that tell the server theirs (6).
pub(crate) fn multi_release() -> u32 {
    record(MULTI)
        .and_then(|r| {
            r.tag
                .rsplit_once("-linkoarts.")
                .and_then(|(_, n)| n.parse().ok())
        })
        .filter(|&n| n >= 6)
        .unwrap_or(0)
}

/// The name this player goes by online (`name=` of the online mod's settings), if set.
pub(crate) fn multi_name() -> Option<String> {
    ini_lines(&multi_settings_text())
        .get("name")
        .map(|n| n.trim().to_owned())
        .filter(|n| !n.is_empty())
}

fn multi_settings_text() -> String {
    target(MULTI_SETTINGS)
        .and_then(|p| std::fs::read_to_string(p).ok())
        .or_else(|| std::fs::read_to_string(files_dir(MULTI).join(MULTI_SETTINGS)).ok())
        .unwrap_or_default()
}

fn valid_code(code: &str) -> bool {
    code.is_empty() || (code.len() == 6 && code.bytes().all(|b| b.is_ascii_alphanumeric()))
}

fn valid_name(name: &str) -> bool {
    name.is_empty()
        || ((2..=20).contains(&name.len())
            && name
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b"_.-".contains(&b)))
}

/// Sets the Multiplayer switch, the lobby code and the name, in the build (the game reads the
/// file again every second) and in the launcher's copy.
pub(crate) fn set_multi(enabled: bool, code: &str, name: &str) -> Result<(), String> {
    let code = code.trim().to_ascii_uppercase();
    let name = name.trim();
    if !valid_code(&code) {
        return Err(msg_str!("A lobby code is 6 letters and digits.").into());
    }
    if !valid_name(name) {
        return Err(msg_str!("A name is 2 to 20 letters, digits, _ . or -.").into());
    }
    if !installed(MULTI) {
        return Err(msg!("Install {name} first.", name = "Kerosene Multi"));
    }
    let mut text = multi_settings_text();
    // A new code is a private lobby: the public one picked in the game (F10 Party) is let go, or
    // the mod would go back to it.
    let before = ini_lines(&text)
        .get("lobby_code")
        .cloned()
        .unwrap_or_default();
    if before != code {
        text = without_public_lobby(&text);
    }
    text = ini_put(&text, "enabled", if enabled { "1" } else { "0" });
    text = ini_put(&text, "lobby_code", &code);
    text = ini_put(&text, "name", name);
    for path in [
        target(MULTI_SETTINGS),
        Some(files_dir(MULTI).join(MULTI_SETTINGS)),
    ]
    .into_iter()
    .flatten()
    {
        if path.parent().is_some_and(Path::is_dir) {
            std::fs::write(&path, &text).map_err(|error| error.to_string())?;
        }
    }
    Ok(())
}

/// The player's LinkoArts servers into the build, where F10's Online tab lists them.
pub(crate) fn write_servers(text: &str) {
    if let Some(path) = target("mods/Multi/servers.ini") {
        if path.parent().is_some_and(Path::is_dir) {
            let _ = std::fs::write(path, text);
        }
    }
}

/// The shared ROCKNITE node list, the online mod's own default.
const ROCKNITE_NODES: &str = "https://online-services.rocknite-studio.com/nodes.json";

/// `host[:port]` of a LinkoArts server as typed (a port is added when missing), or none when it
/// is not one.
pub(crate) fn server_address(text: &str) -> Option<String> {
    // A server behind a web server (MurCHAT's): its whole https address, kept as it is.
    if let Some(rest) = text.trim().strip_prefix("https://") {
        let rest = rest.trim_end_matches('/');
        let rest = rest.strip_suffix("/nodes.json").unwrap_or(rest);
        let host = rest.split('/').next().unwrap_or_default();
        let ok = !host.is_empty()
            && rest.len() <= 100
            && rest
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b".-/_:".contains(&b));
        return ok.then(|| format!("https://{rest}"));
    }
    let text = text
        .trim()
        .trim_start_matches("http://")
        .trim_start_matches("ws://")
        .trim_end_matches('/');
    let text = text.strip_suffix("/nodes.json").unwrap_or(text);
    if text.is_empty() || text.len() > 100 {
        return None;
    }
    let (host, port) = match text.rsplit_once(':') {
        Some((h, p)) => (h, p.parse::<u16>().ok().filter(|p| *p > 0)?),
        None => (text, super::host::PORT),
    };
    let ok = !host.is_empty()
        && host
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'.' || b == b'-');
    ok.then(|| format!("{host}:{port}"))
}

/// Whether two server addresses name the same server: case, the scheme (https, http, wss, ws),
/// a slash at the end and a `/nodes.json` or `/ws` after it set aside.
pub(crate) fn same_server(a: &str, b: &str) -> bool {
    fn key(address: &str) -> String {
        let lower = address.trim().to_ascii_lowercase();
        let rest = ["https://", "http://", "wss://", "ws://"]
            .iter()
            .find_map(|scheme| lower.strip_prefix(scheme))
            .unwrap_or(&lower);
        let rest = rest.trim_end_matches('/');
        let rest = rest
            .strip_suffix("/nodes.json")
            .or_else(|| rest.strip_suffix("/ws"))
            .unwrap_or(rest);
        rest.trim_end_matches('/').to_owned()
    }
    let (a, b) = (key(a), key(b));
    !a.is_empty() && a == b
}

/// Whether the online mod goes into the coming start: installed, on in the launcher and in its
/// own settings ([`online_on`] without the state of an update before the start).
pub(crate) fn online_mod_runs() -> bool {
    installed(MULTI)
        && enabled().contains(MULTI)
        && ini_lines(&multi_settings_text())
            .get("enabled")
            .is_some_and(|v| v == "1")
}

/// Where a server's HTTP is: a whole https address as it is, `host:port` over http.
pub(crate) fn server_base(address: &str) -> String {
    if address.starts_with("https://") {
        address.trim_end_matches('/').to_string()
    } else {
        format!("http://{address}")
    }
}

/// The server the multiplayer joins: a LinkoArts server at `server` (`host[:port]`), or the
/// shared ROCKNITE nodes when empty. A LinkoArts server holds 30 in a lobby.
pub(crate) fn set_multi_server(server: &str) -> Result<(), String> {
    if !installed(MULTI) {
        return Err(msg!("Install {name} first.", name = "Kerosene Multi"));
    }
    let mut text = multi_settings_text();
    if server.trim().is_empty() {
        text = ini_put(&text, "nodes_url", ROCKNITE_NODES);
        text = ini_put(&text, "max_players", "8");
    } else {
        let address = server_address(server).ok_or(msg_str!(
            "A server address is like 95.12.34.56 or 95.12.34.56:7790."
        ))?;
        text = ini_put(
            &text,
            "nodes_url",
            &format!("{}/nodes.json", server_base(&address)),
        );
        text = ini_put(&text, "max_players", "30");
        // On a LinkoArts server everyone sees what the others wear (the online mod's outfit sync).
        text = ini_put(&text, "outfit_sync", "1");
        // A server's lobby is joined by its code, not picked from a list.
        text = without_public_lobby(&text);
    }
    write_multi(&text)
}

/// Writes the multiplayer settings `text` into the build and the launcher's copy.
fn write_multi(text: &str) -> Result<(), String> {
    for path in [
        target(MULTI_SETTINGS),
        Some(files_dir(MULTI).join(MULTI_SETTINGS)),
    ]
    .into_iter()
    .flatten()
    {
        if path.parent().is_some_and(Path::is_dir) {
            std::fs::write(&path, text).map_err(|error| error.to_string())?;
        }
    }
    Ok(())
}

/// The LinkoArts server the online mod joins (as [`server_address`] writes it), from its
/// `nodes_url`; none for ROCKNITE's shared servers.
pub(crate) fn current_server() -> Option<String> {
    server_of_nodes(ini_lines(&multi_settings_text()).get("nodes_url")?)
}

fn server_of_nodes(nodes_url: &str) -> Option<String> {
    let url = nodes_url.trim();
    if url.is_empty() || url == ROCKNITE_NODES {
        return None;
    }
    if !(url.starts_with("http://") || url.starts_with("https://")) {
        return None;
    }
    server_address(url)
}

/// The sign-in the online mod gets for a start: the 30-day `token` of a server's account with
/// the server it is for, and MurCHAT's one-time `mur_token` with the server it is for
/// (`official`). What is none is taken out.
#[derive(Default)]
pub(crate) struct SignIn {
    pub token: Option<(String, String)>,
    pub mur: Option<(String, String)>,
}

/// The sign-in's keys of the online mod's settings.
const SIGN_IN_KEYS: [&str; 4] = ["token", "token_server", "mur_token", "mur_token_server"];

/// `text` (the online mod's settings) with `sign`'s keys set; a key to empty that the file does
/// not have stays out.
fn with_sign_in(text: &str, sign: &SignIn) -> String {
    let (token, token_server) = sign.token.clone().unwrap_or_default();
    let (mur, mur_server) = sign.mur.clone().unwrap_or_default();
    let lines = ini_lines(text);
    let mut text = text.to_owned();
    for (key, value) in SIGN_IN_KEYS
        .into_iter()
        .zip([token, token_server, mur, mur_server])
    {
        // (A value with a line break would make a key of its own.)
        let value: String = value.chars().filter(|c| !c.is_control()).collect();
        if !value.is_empty() || lines.get(key).is_some_and(|v| !v.is_empty()) {
            text = ini_put(&text, key, &value);
        }
    }
    text
}

/// `text` without MurCHAT's token: all of it, or only when it is still `only` (a newer one, of
/// another start, stays).
fn without_mur_token(text: &str, only: Option<&str>) -> Option<String> {
    let lines = ini_lines(text);
    let now = lines
        .get("mur_token")
        .map(String::as_str)
        .unwrap_or_default();
    if now.is_empty() || only.is_some_and(|t| t != now) {
        return None;
    }
    Some(ini_put(
        &ini_put(text, "mur_token", ""),
        "mur_token_server",
        "",
    ))
}

/// Writes the sign-in for the next start into the online mod's settings (when it is installed).
pub(crate) fn write_sign_in(sign: &SignIn) -> Result<(), String> {
    if !installed(MULTI) {
        return Ok(());
    }
    let text = multi_settings_text();
    let new = with_sign_in(&text, sign);
    if new == text {
        return Ok(());
    }
    write_multi(&new)
}

/// The 30-day token in the online mod's settings and the server it is for (`token=`,
/// `token_server=`): the launcher wrote them, or the mod did after a sign-in (MurCHAT's too).
pub(crate) fn settings_token() -> (String, String) {
    let lines = ini_lines(&multi_settings_text());
    let get = |k: &str| lines.get(k).cloned().unwrap_or_default();
    (get("token"), get("token_server"))
}

/// Takes MurCHAT's one-time token out of the online mod's settings (see [`without_mur_token`]).
pub(crate) fn clear_mur_token(only: Option<&str>) {
    if !installed(MULTI) {
        return;
    }
    // Both copies: the game's, and the launcher's (which the game's may have been copied to).
    for path in [
        target(MULTI_SETTINGS),
        Some(files_dir(MULTI).join(MULTI_SETTINGS)),
    ]
    .into_iter()
    .flatten()
    {
        if let Ok(text) = std::fs::read_to_string(&path) {
            if let Some(new) = without_mur_token(&text, only) {
                let _ = std::fs::write(&path, new);
            }
        }
    }
}

/// The `[account]` lines of the online mod's status (who it signed in as, the balance, the
/// server's greeting) while the game runs.
pub(crate) fn multi_account_status() -> Option<BTreeMap<String, String>> {
    multi_lobby()?;
    multi_account_status_any_age()
}

/// The same, however old the status is (after the game closed).
pub(crate) fn multi_account_status_any_age() -> Option<BTreeMap<String, String>> {
    let text = std::fs::read_to_string(target(MULTI_STATUS)?).ok()?;
    Some(account_section(&text)).filter(|m| !m.is_empty())
}

/// The keys of the status's `[account]` section only (its `[rule]` and `[shop]` sections have
/// keys of the same names).
fn account_section(text: &str) -> BTreeMap<String, String> {
    let mut inside = false;
    let mut out = BTreeMap::new();
    for line in text.lines() {
        let line = line.trim();
        if line.starts_with('[') {
            inside = line == "[account]";
            continue;
        }
        if let (true, Some((k, v))) = (inside, line.split_once('=')) {
            out.insert(k.trim().to_owned(), v.trim().to_owned());
        }
    }
    out
}

/// Where the multiplayer stands, for an invite taken in MurCHAT: `ready` (it and what it needs
/// are installed), `busy` (being installed), `missing`, or why its install failed.
pub(crate) fn online_state() -> &'static str {
    let Some(def) = find(MULTI) else {
        return "missing";
    };
    let chain: Vec<&str> = def.requires.iter().copied().chain([MULTI]).collect();
    let work = WORK.lock().unwrap();
    if chain
        .iter()
        .any(|id| matches!(work.get(*id), Some(Work::Busy)))
    {
        return "busy";
    }
    if chain
        .iter()
        .any(|id| matches!(work.get(*id), Some(Work::Failed(_))))
    {
        return "the multiplayer could not be installed";
    }
    if chain.iter().all(|id| installed(id)) {
        "ready"
    } else {
        "missing"
    }
}

/// Gets the multiplayer (with what it needs) when it is not installed; it is switched on once
/// it is ([`set_enabled`]).
pub(crate) fn get_online() -> Result<(), String> {
    if online_state() == "missing" {
        install(MULTI)?;
    }
    Ok(())
}

/// The multiplayer's switch alone (the online switch of the Mods page).
pub(crate) fn set_multi_enabled(on: bool) -> Result<(), String> {
    if !installed(MULTI) {
        return Ok(());
    }
    write_multi(&ini_put(
        &multi_settings_text(),
        "enabled",
        if on { "1" } else { "0" },
    ))
}

/// Whether online is on: the multiplayer (and what it needs) installed and switched on in the
/// launcher, and on in its own settings.
pub(crate) fn online_on() -> bool {
    // The single-player launcher has no online (playing with others is the online launcher's),
    // but for a player who was playing online before the two were split (solo.rs).
    super::solo::online() && online_switched_on()
}

/// The switch itself, whatever the edition.
pub(crate) fn online_switched_on() -> bool {
    online_state() == "ready"
        && enabled().contains(MULTI)
        && ini_lines(&multi_settings_text())
            .get("enabled")
            .is_some_and(|v| v == "1")
}

/// The multiplayer name, from MurCHAT (`murchat`), when it is a valid one.
pub(crate) fn set_multi_name(name: &str) -> Result<(), String> {
    if !valid_name(name) || name.is_empty() || !installed(MULTI) {
        return Err("not a multiplayer name".into());
    }
    let text = multi_settings_text();
    if ini_lines(&text).get("name").map(String::as_str) == Some(name) {
        return Ok(());
    }
    write_multi(&ini_put(&text, "name", name))
}

/// An invite taken in MurCHAT: its lobby (`code:ABC123` or `room:<id>@<node>`) becomes the
/// multiplayer's, switched on. The game reads it within a second when it runs.
pub(crate) fn join_lobby(lobby: &str) -> Result<(), String> {
    if !installed(MULTI) {
        return Err(msg!("Install {name} first.", name = "Kerosene Multi"));
    }
    let mut text = without_public_lobby(&multi_settings_text());
    if let Some(code) = lobby.strip_prefix("code:") {
        text = ini_put(&text, "lobby_code", &code.to_ascii_uppercase());
    } else if let Some((room, node)) = lobby.strip_prefix("room:").and_then(|r| r.split_once('@')) {
        // A public lobby (MurCHAT carries its id without Kerosene Multi's `public::`).
        let room = if room.contains("::") {
            room.to_owned()
        } else {
            format!("public::{room}")
        };
        text = ini_put(&text, "lobby_code", "");
        text = ini_put(&text, "lobby_public", "1");
        text = ini_put(&text, "lobby_room", &room);
        text = ini_put(&text, "lobby_node", node);
    } else {
        return Err(format!("not a lobby: {lobby}"));
    }
    text = ini_put(&text, "enabled", "1");
    write_multi(&text)
}

/// The game's lobby while the multiplayer runs: how many are in it, how many it takes, and the
/// lobby in the form MurCHAT carries (none until the node gave one).
pub(crate) struct Lobby {
    pub players: u32,
    pub max: u32,
    pub lobby: Option<String>,
}

pub(crate) fn multi_lobby() -> Option<Lobby> {
    let path = target(MULTI_STATUS)?;
    let age = std::fs::metadata(&path)
        .ok()?
        .modified()
        .ok()?
        .elapsed()
        .ok()?;
    if age > Duration::from_secs(5) {
        return None;
    }
    let status = ini_lines(&std::fs::read_to_string(&path).ok()?);
    let settings = ini_lines(&multi_settings_text());
    let lobby = lobby_of(&status, &settings);
    Some(Lobby {
        players: status
            .get("players")
            .and_then(|v| v.parse().ok())
            .unwrap_or(1)
            .max(1),
        max: settings
            .get("max_players")
            .and_then(|v| v.parse().ok())
            .unwrap_or(8),
        lobby: lobby.filter(|l| super::murchat::valid_lobby(l)),
    })
}

/// The lobby as MurCHAT carries it: `code:<code>` for a private one; for a public one (no
/// code) `room:<id>@<node>` from the status (LinkoArts' Kerosene Multi writes `room` and
/// `node_id` there; the settings' `lobby_room` / `lobby_node` before that), its id without
/// `public::`, which MurCHAT does not take and [`join_lobby`] puts back.
fn lobby_of(
    status: &BTreeMap<String, String>,
    settings: &BTreeMap<String, String>,
) -> Option<String> {
    let get = |map: &BTreeMap<String, String>, key: &str| map.get(key).cloned().unwrap_or_default();
    let code = get(status, "code");
    if !code.is_empty() {
        return Some(format!("code:{code}"));
    }
    let mut room = get(status, "room");
    let mut node = get(status, "node_id");
    if room.is_empty() || node.is_empty() {
        room = get(settings, "lobby_room");
        node = get(settings, "lobby_node");
    }
    let room = room.strip_prefix("public::").unwrap_or(&room).to_owned();
    (!room.is_empty() && !node.is_empty()).then(|| format!("room:{room}@{node}"))
}

/// Why the game has no lobby MurCHAT can carry now, in a few words (for the window and
/// murchat.log).
pub(crate) fn lobby_why() -> String {
    let Some(path) = target(MULTI_STATUS) else {
        return "the build is not installed".into();
    };
    let Ok(meta) = std::fs::metadata(&path) else {
        return "the multiplayer has not run yet (no Multi/status.ini): start the game with online on".into();
    };
    let age = meta
        .modified()
        .ok()
        .and_then(|m| m.elapsed().ok())
        .map_or(u64::MAX, |d| d.as_secs());
    if age > 5 {
        return format!("the game is not running (Multi/status.ini is {age} s old)");
    }
    let status = ini_lines(&std::fs::read_to_string(&path).unwrap_or_default());
    let settings = ini_lines(&multi_settings_text());
    let state = status.get("state").cloned().unwrap_or_default();
    let code = status.get("code").cloned().unwrap_or_default();
    if state != "connected" {
        let note = status.get("note").cloned().unwrap_or_default();
        return format!("the multiplayer is {state} {note}")
            .trim()
            .to_owned();
    }
    match lobby_of(&status, &settings) {
        Some(lobby) => format!("the lobby '{lobby}' is not one MurCHAT takes"),
        None if code.is_empty() => {
            "a public lobby whose room the multiplayer does not say (Kerosene Multi older than 1.0.1-linkoarts.2)".into()
        }
        None => format!("lobby code '{code}' is not one MurCHAT takes"),
    }
}

/// The settings with no public lobby chosen (Kerosene Multi 1.0 and newer keep it in
/// `lobby_public`, `lobby_room` and `lobby_node`); keys the file does not have stay out.
fn without_public_lobby(text: &str) -> String {
    let lines = ini_lines(text);
    let mut text = text.to_owned();
    for (key, value) in [
        ("lobby_public", "0"),
        ("lobby_room", ""),
        ("lobby_node", ""),
    ] {
        if lines.contains_key(key) {
            text = ini_put(&text, key, value);
        }
    }
    text
}

fn multi_view() -> Value {
    let settings = ini_lines(&multi_settings_text());
    // The status file is written every second while the game runs: an old one says nothing.
    let status = target(MULTI_STATUS).and_then(|path| {
        let age = std::fs::metadata(&path)
            .ok()?
            .modified()
            .ok()?
            .elapsed()
            .ok()?;
        (age < Duration::from_secs(5))
            .then(|| std::fs::read_to_string(&path).ok())
            .flatten()
    });
    let status = status.map(|text| ini_lines(&text));
    json!({
        "enabled": settings.get("enabled").is_some_and(|v| v == "1"),
        "lobby_code": settings.get("lobby_code").cloned().unwrap_or_default(),
        "name": settings.get("name").cloned().unwrap_or_default(),
        // LinkoArts' own server, when the mod is pointed at one (`host:port`; empty: ROCKNITE).
        "server": settings
            .get("nodes_url")
            .filter(|u| u.as_str() != ROCKNITE_NODES && u.starts_with("http://"))
            .and_then(|u| server_address(u))
            .unwrap_or_default(),
        // The LinkoArts server the mod joins, an https one too (its account panel).
        "account_server": settings.get("nodes_url").and_then(|u| server_of_nodes(u)),
        // A public lobby picked in the game (F10 Party): it has no code.
        "public_lobby": settings.get("lobby_room").is_some_and(|v| !v.is_empty())
            || settings.get("lobby_public").is_some_and(|v| v == "1"),
        "status": status.map(|s| json!({
            "state": s.get("state").cloned().unwrap_or_default(),
            "role": s.get("role").cloned().unwrap_or_default(),
            "node": s.get("node").cloned().unwrap_or_default(),
            "code": s.get("code").cloned().unwrap_or_default(),
            "players": s.get("players").and_then(|v| v.parse::<u32>().ok()).unwrap_or(0),
            "ping": s.get("ping").and_then(|v| v.parse::<u32>().ok()).unwrap_or(0),
            "note": s.get("note").cloned().unwrap_or_default(),
        })),
    })
}

// ---------------------------------------------------------------------------------------------
// The view.

/// The Mods tab: every mod of the catalogue and what the player has of it.
pub(crate) fn view() -> Value {
    // The single-player launcher shows no online (solo.rs): no MurCHAT, server or reports panel,
    // and the online mod only where it is already installed.
    let online = super::solo::online();
    refresh_latest();
    let on = enabled();
    let looked: Option<BTreeMap<String, String>> = LATEST
        .lock()
        .unwrap()
        .as_ref()
        .map(|(_, tags)| tags.clone());
    // Whether the newest versions were looked up at all: a mod without one then could not be.
    let checked = looked.is_some();
    let latest = looked.unwrap_or_default();
    let work = WORK.lock().unwrap().clone();
    let mods: Vec<Value> = CATALOGUE
        .iter()
        .filter(|def| offered(def.id, online, installed))
        .map(|def| {
            let rec = record(def.id).filter(|_| files_dir(def.id).is_dir());
            let error = match work.get(def.id) {
                Some(Work::Failed(e)) => Some(crate::i18n::localize(e)),
                _ => None,
            };
            json!({
                "id": def.id,
                "name": def.name,
                "source": def.source,
                "licence": def.licence,
                "author": def.author,
                "author_url": def.author_url,
                "requires": def.requires,
                "network": def.network,
                "installed": rec.as_ref().map(|r| r.tag.clone()),
                "latest": latest.get(def.id),
                "checked": checked,
                "enabled": on.contains(def.id),
                "busy": matches!(work.get(def.id), Some(Work::Busy)),
                "error": error,
            })
        })
        .collect();
    json!({
        "mods": mods,
        "build_installed": super::linko::package_dir().is_dir(),
        "multi": multi_view(),
        // Whether the online panels (MurCHAT, the server, the reports) are shown.
        "online": online,
        "murchat": super::murchat::view(),
    })
}

/// The online mod on this PC, for the Online page: its version, the newest one, and which of
/// LinkoArts' releases it is (0: none, or older than any with a number).
pub(crate) fn online_mod_state() -> Value {
    refresh_latest();
    let mut state = community_state(MULTI);
    state["release"] = json!(multi_release());
    state
}

/// The names of the mods that are on, for the sidebar.
pub(crate) fn enabled_names() -> Vec<String> {
    enabled()
        .iter()
        .filter(|id| installed(id))
        .map(|id| find(id).map_or_else(|| id.clone(), |d| d.name.to_owned()))
        .collect()
}

/// Where a mod of PortWatch's list stands, for its card: the version installed, the newest,
/// whether it is on, being installed, or its last error.
pub(crate) fn community_state(id: &str) -> Value {
    let rec = record(id).filter(|_| files_dir(id).is_dir());
    let work = WORK.lock().unwrap().get(id).cloned();
    let latest = LATEST
        .lock()
        .unwrap()
        .as_ref()
        .and_then(|(_, tags)| tags.get(id).cloned());
    json!({
        "installed": rec.map(|r| r.tag),
        "latest": latest,
        "enabled": enabled().contains(id),
        "busy": matches!(work, Some(Work::Busy)),
        "error": match work { Some(Work::Failed(e)) => Some(crate::i18n::localize(&e)), _ => None },
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn every_mods_licence_and_notice_files_go_with_it() {
        for yes in [
            "LICENSE",
            "THIRD_PARTY_NOTICES.md",
            "licenses/THIRD-PARTY.txt",
            "Licenses/NOTICE-Z-ROX.md",
            "LICENSE-MinHook.txt",
            "OFL-Oswald.txt",
            "COPYING",
            "Licence.txt",
        ] {
            assert!(is_licence_name(yes), "{yes}");
        }
        for no in [
            "ViceMon.asi",
            "licensed.dll",
            "notice.exe",
            "mods/Kerosene/settings.ini",
            "README.md",
        ] {
            assert!(!is_licence_name(no), "{no}");
        }
        let names = |n: &[&str]| n.iter().map(|s| (*s).to_owned()).collect::<Vec<_>>();
        // ViceMon 1.2.0's ZIP (issue #128): its GPL-3.0 and Dear ImGui's notice.
        let vicemon = licence_plan(
            "vicemon",
            &names(&["ViceMon.asi", "LICENSE", "THIRD_PARTY_NOTICES.md"]),
        );
        assert_eq!(
            vicemon,
            [
                (
                    "mods/licenses/vicemon/LICENSE".to_owned(),
                    "LICENSE".to_owned()
                ),
                (
                    "mods/licenses/vicemon/THIRD_PARTY_NOTICES.md".to_owned(),
                    "THIRD_PARTY_NOTICES.md".to_owned()
                ),
            ]
        );
        // Two of the same name: the second gets its folder's name.
        let two = licence_plan("x", &names(&["LICENSE", "sub/LICENSE"]));
        assert_eq!(two[1].0, "mods/licenses/x/sub-LICENSE");
        // ViceMon's recipe plus its licences, from the ZIP's names.
        let vm = find("vicemon").unwrap();
        let all = names(&["ViceMon.asi", "LICENSE", "THIRD_PARTY_NOTICES.md"]);
        let mut wanted = plan(vm, &all);
        wanted.extend(licence_plan(vm.id, &all));
        let to: Vec<&str> = wanted.iter().map(|(t, _)| t.as_str()).collect();
        assert_eq!(
            to,
            [
                "mods/ViceMon.asi",
                "mods/licenses/vicemon/LICENSE",
                "mods/licenses/vicemon/THIRD_PARTY_NOTICES.md"
            ]
        );
        // Every mod of the catalogue names its author and their repository.
        for def in CATALOGUE {
            assert!(
                !def.author.is_empty() && def.author_url.starts_with("https://github.com/"),
                "{}",
                def.id
            );
        }
        assert_eq!(
            find("vicemon").unwrap().author_url,
            "https://github.com/PEVsufferer/ViceMon"
        );
    }

    #[test]
    fn kerosene_is_its_authors_in_single_player_and_ours_with_online() {
        let kerosene = find("kerosene").unwrap();
        assert_eq!(
            source(kerosene, false),
            ("ACDevkit/Kerosene", "kerosene-solo")
        );
        assert_eq!(source(kerosene, true), ("linkoovosh/Kerosene", "kerosene"));
        let vise = find("vise").unwrap();
        assert_eq!(source(vise, false), ("letilav0/VISE", "vise"));
        assert_eq!(source(vise, true), ("letilav0/VISE", "vise"));
        // The author's file is of the same shape as ours.
        assert!("Kerosene-0.14.1-alpha-larp.zip".starts_with(kerosene.asset_prefix));
        assert!("Kerosene-0.14.1-alpha-larp.zip".ends_with(kerosene.asset_suffix));
    }

    #[test]
    fn no_mod_goes_past_the_version_checked_with_the_build() {
        let table: crate::mirror::Tested = [
            ("v0.48", [("vise", "v0.6.2")]),
            ("v0.49", [("vise", "v0.9.1")]),
        ]
        .into_iter()
        .map(|(s, m)| {
            let m = m
                .iter()
                .map(|(n, t)| ((*n).to_owned(), (*t).to_owned()))
                .collect();
            (s.to_owned(), m)
        })
        .collect();
        assert_eq!(
            ceiling_in(&table, Some("v0.49.6"), "vise").as_deref(),
            Some("v0.9.1")
        );
        assert_eq!(
            ceiling_in(&table, Some("v0.48.36"), "vise").as_deref(),
            Some("v0.6.2")
        );
        // A newer build without a list of its own keeps the newest one before it.
        assert_eq!(
            ceiling_in(&table, Some("v0.50.1"), "vise").as_deref(),
            Some("v0.9.1")
        );
        // No build installed: the newest list.
        assert_eq!(ceiling_in(&table, None, "vise").as_deref(), Some("v0.9.1"));
        // An older build than any list, and a mod not named: none.
        assert_eq!(ceiling_in(&table, Some("v0.10"), "vise"), None);
        assert_eq!(ceiling_in(&table, Some("v0.49.6"), "kerosene-multi"), None);
        // `v0.49` is not the series of `v0.490`.
        assert_eq!(
            ceiling_in(&table, Some("v0.490.1"), "vise").as_deref(),
            Some("v0.9.1")
        );

        // GitHub's VISE list of 20 Dec 2026 under the ceiling v0.9.0.
        let vise = find("vise").unwrap();
        let release = |tag: &str| ApiRelease {
            tag_name: tag.into(),
            draft: false,
            created_at: String::new(),
            assets: vec![ApiAsset {
                name: format!("VISE-Runner-Bundle-{}-windows-x64.zip", &tag[1..]),
                size: 1,
                browser_download_url: String::new(),
                digest: None,
            }],
        };
        let list = || vec![release("v0.9.1"), release("v0.9.0"), release("v0.8.0")];
        assert_eq!(
            pick_within(vise, list(), Some("v0.9.0")).unwrap().tag,
            "v0.9.0"
        );
        assert_eq!(pick_within(vise, list(), None).unwrap().tag, "v0.9.1");
        assert!(pick_within(vise, list(), Some("v0.7.1")).is_none());
        // The built-in table names every mod of the catalogue but LinkoArts' own.
        let named: Vec<&str> = TESTED[0].1.iter().map(|(n, _)| *n).collect();
        for def in CATALOGUE {
            let (_, name) = source(def, false);
            let ours = def.release_repo.starts_with("linkoovosh/");
            assert_eq!(
                named.contains(&name),
                !ours || name == "kerosene-solo",
                "{name}"
            );
        }
    }

    #[test]
    fn a_single_player_launcher_without_online_neither_gets_nor_shows_the_online_mod() {
        assert_eq!(default_mods(true), ["kerosene", MULTI, "modmee", "vise"]);
        assert_eq!(default_mods(false), ["kerosene", "modmee", "vise"]);
        let none = |_: &str| false;
        let multi = |id: &str| id == MULTI;
        assert!(offered(MULTI, true, none));
        assert!(!offered(MULTI, false, none));
        // Installed before: it stays, for its single player (Home's Jason and Lucia).
        assert!(offered(MULTI, false, multi));
        assert!(CATALOGUE
            .iter()
            .filter(|d| d.id != MULTI)
            .all(|d| offered(d.id, false, none)));
    }

    #[test]
    fn single_player_starts_without_the_online_mod_and_an_online_start_has_it_back() {
        let names = |n: &[&str]| n.iter().map(|s| (*s).to_owned()).collect::<Vec<String>>();
        let files = |id: &str| match id {
            "kerosene" => names(&["mods/ViceHook.dll", "mods/Kerosene.asi"]),
            MULTI => names(&["mods/Multi.asi", "mods/Multi/settings.ini"]),
            _ => names(&["mods/Modmee.asi"]),
        };
        let on: BTreeSet<String> = ["kerosene", MULTI, "modmee"]
            .iter()
            .map(|s| (*s).to_owned())
            .collect();
        let plan = |single: bool| {
            let (on, out) = for_this_start(on.clone(), single, 18);
            let records: Vec<(String, Vec<String>)> =
                on.iter().map(|id| (id.clone(), files(id))).collect();
            (deploy_files(&records), out)
        };
        // Online: Multi.asi goes in.
        let (online, out) = plan(false);
        assert!(online.contains_key("mods/Multi.asi") && !out);
        // Single player: it is out, the others are in as before.
        let (single, out) = plan(true);
        assert!(out);
        assert!(!single.contains_key("mods/Multi.asi"));
        assert!(single.contains_key("mods/Kerosene.asi") && single.contains_key("mods/Modmee.asi"));
        // The start after an online one takes Multi.asi out; its settings stay (the player's).
        let previous: BTreeSet<String> = online.keys().cloned().collect();
        assert_eq!(taken_out(&previous, &single), ["mods/Multi.asi"]);
        // Online again after single player: back in, nothing taken out.
        let previous: BTreeSet<String> = single.keys().cloned().collect();
        let (again, _) = plan(false);
        assert!(again.contains_key("mods/Multi.asi"));
        assert!(taken_out(&previous, &again).is_empty());
        // The launcher's own switch of the mod is not touched: only this start's list.
        assert!(on.contains(MULTI));
    }

    #[test]
    fn the_online_mod_with_its_own_single_player_stays_in_a_single_player_start() {
        let on: BTreeSet<String> = ["kerosene", MULTI]
            .iter()
            .map(|s| (*s).to_owned())
            .collect();
        // Release 19 on: in, single player or online.
        for release in [19, 20] {
            assert_eq!(
                for_this_start(on.clone(), true, release),
                (on.clone(), false)
            );
            assert_eq!(
                for_this_start(on.clone(), false, release),
                (on.clone(), false)
            );
        }
        // Older, or not ours (0): out of single player, as from launcher 0.8.17.
        for release in [0, 6, 18] {
            let (left, out) = for_this_start(on.clone(), true, release);
            assert!(
                out && !left.contains(MULTI) && left.contains("kerosene"),
                "{release}"
            );
        }
        // The mod off in the launcher: nothing to leave out.
        let without: BTreeSet<String> = ["kerosene".to_owned()].into();
        assert_eq!(for_this_start(without.clone(), true, 18), (without, false));
    }

    #[test]
    fn a_new_players_mods_are_got_and_switched_on_but_never_against_their_choice() {
        let wanted = ["kerosene", "kerosene-multi", "modmee", "vise"];
        let set = |ids: &[&str]| ids.iter().map(|s| (*s).to_owned()).collect::<BTreeSet<_>>();
        // Nothing yet: all four.
        assert_eq!(
            defaults_left(&wanted, &set(&[]), |_| false, &set(&[])),
            wanted.to_vec()
        );
        // Installed and on: done; installed but off (not by the player): switched on again.
        let in_ = |id: &str| id != "vise";
        assert_eq!(
            defaults_left(
                &wanted,
                &set(&[]),
                in_,
                &set(&["kerosene", "kerosene-multi"])
            ),
            vec!["modmee", "vise"]
        );
        // Turned off or removed by the player: left as it is.
        assert_eq!(
            defaults_left(
                &wanted,
                &set(&["modmee", "vise"]),
                in_,
                &set(&["kerosene", "kerosene-multi"])
            ),
            Vec::<&str>::new()
        );
    }

    #[test]
    fn a_release_list_is_asked_for_once_a_minute_at_most() {
        // Two mods of one pass: the second takes the list the first got.
        assert!(list_still_new(1000, 1000));
        assert!(list_still_new(1000, 1059));
        // Later: asked again (with its ETag, which GitHub answers with a free 304).
        assert!(!list_still_new(1000, 1060));
        // The clock set back: asked again.
        assert!(!list_still_new(2000, 1000));
    }

    fn names(list: &[&str]) -> Vec<String> {
        list.iter().map(|s| (*s).to_owned()).collect()
    }

    #[test]
    fn a_server_address_takes_a_port_when_it_has_none_and_refuses_anything_else() {
        assert_eq!(
            server_address("95.12.34.56").as_deref(),
            Some("95.12.34.56:7790")
        );
        assert_eq!(
            server_address(" 95.12.34.56:8000 ").as_deref(),
            Some("95.12.34.56:8000")
        );
        assert_eq!(
            server_address("https://linkoarst-murchat.ru/linkoarts/online/nodes.json").as_deref(),
            Some("https://linkoarst-murchat.ru/linkoarts/online")
        );
        assert_eq!(server_address("https://bad host/x"), None);
        assert_eq!(
            server_base("https://linkoarst-murchat.ru/linkoarts/online"),
            "https://linkoarst-murchat.ru/linkoarts/online"
        );
        assert_eq!(server_base("1.2.3.4:7790"), "http://1.2.3.4:7790");
        assert_eq!(
            server_address("http://my.host.ru:7790/nodes.json").as_deref(),
            Some("my.host.ru:7790")
        );
        assert_eq!(server_address("bad host"), None);
        assert_eq!(server_address("1.2.3.4:0"), None);
        assert_eq!(server_address(""), None);
    }

    #[test]
    fn a_portwatch_mod_takes_the_folder_of_its_plugin() {
        let names: Vec<String> = [
            "Readme.txt",
            "MyMod/MyMod.asi",
            "MyMod/MyMod.ini",
            "MyMod/data/a.json",
            "MyMod/install.exe",
            "MyMod/winmm.dll",
            "Other/thing.png",
        ]
        .iter()
        .map(|s| s.to_string())
        .collect();
        let plan = plugins_plan(&names);
        let to: Vec<&str> = plan.iter().map(|(to, _)| to.as_str()).collect();
        assert_eq!(to, ["mods/MyMod.asi", "mods/MyMod.ini", "mods/data/a.json"]);
        // A DLL plugin when there is no .asi; nothing when there is neither.
        let dll: Vec<String> = ["x/plugin.dll".to_owned(), "x/readme.md".to_owned()].to_vec();
        assert_eq!(
            plugins_plan(&dll),
            [("mods/plugin.dll".to_owned(), "x/plugin.dll".to_owned())]
        );
        assert!(plugins_plan(&["a/readme.md".to_owned()]).is_empty());
    }

    #[test]
    fn a_portwatch_mod_has_an_id_of_its_repository_and_is_found_by_it() {
        assert_eq!(
            community_id("vyksav/4PlayersCoop"),
            "pw-vyksav-4playerscoop"
        );
        let def = community_def("someone/Some.Mod", "Some Mod", "MIT", false);
        assert_eq!(def.id, "pw-someone-some-mod");
        assert!(std::ptr::eq(find("pw-someone-some-mod").unwrap(), def));
        assert_eq!(ours("ACDevkit/Kerosene"), Some("kerosene"));
        assert_eq!(ours("someone/Some.Mod"), None);
    }

    #[test]
    fn vicehook_reload_key_is_turned_off_where_the_player_set_none() {
        // No file: ViceHook would take Insert.
        assert_eq!(
            with_reload_key_off("").as_deref(),
            Some("[keys]\r\nreload_key=none\r\n")
        );
        // Other keys and sections stay as they are; the line goes first in [keys].
        let text = "[debug]\nperf_log=1\n\n[Keys]\nconsole_key=F1\n";
        assert_eq!(
            with_reload_key_off(text).as_deref(),
            Some("[debug]\nperf_log=1\n\n[Keys]\nreload_key=none\nconsole_key=F1\n")
        );
        // A [keys] header on the last line, with no line break.
        assert_eq!(
            with_reload_key_off("[keys]").as_deref(),
            Some("[keys]\r\nreload_key=none\r\n")
        );
        // A reload_key elsewhere, or commented out, is not ViceHook's.
        let text = "[debug]\r\nreload_key=F12\r\n[keys]\r\n;reload_key=F12\r\nconsole_key=`";
        assert_eq!(
            with_reload_key_off(text).as_deref(),
            Some(
                "[debug]\r\nreload_key=F12\r\n[keys]\r\nreload_key=none\r\n;reload_key=F12\r\nconsole_key=`"
            )
        );
        assert_eq!(
            with_reload_key_off("[other]\nx=1").as_deref(),
            Some("[other]\nx=1\n[keys]\nreload_key=none\n")
        );
    }

    #[test]
    fn vicehook_reload_key_the_player_chose_is_left() {
        for text in [
            "[keys]\r\nreload_key=Insert\r\n",
            "[keys]\r\nreload_key=F12\r\n",
            "[keys]\nconsole_key=`\nreload_key=none\n",
            " [ KEYS ] \n  RELOAD_KEY = Page Down\n",
            "[keys]\nreload_key=\n",
            "[debug]\nperf_log=1\n[keys]\nreload_key=0x2D",
        ] {
            assert_eq!(with_reload_key_off(text), None, "{text:?}");
        }
    }

    #[test]
    fn vicehook_ini_keeps_its_encoding_and_every_other_byte() {
        // ANSI with a byte that is not UTF-8 (cp1251's «я»).
        let ansi = b"; \xff\r\n[keys]\r\nconsole_key=F1\r\n";
        assert_eq!(
            ini_with_reload_key_off(ansi).unwrap(),
            b"; \xff\r\n[keys]\r\nreload_key=none\r\nconsole_key=F1\r\n"
        );
        // UTF-16 after its byte-order mark, as Notepad's Unicode.
        let utf16 = |text: &str| {
            let mut out = vec![0xff, 0xfe];
            out.extend(text.encode_utf16().flat_map(u16::to_le_bytes));
            out
        };
        assert_eq!(
            ini_with_reload_key_off(&utf16("[keys]\r\nconsole_key=\u{451}\r\n")).unwrap(),
            utf16("[keys]\r\nreload_key=none\r\nconsole_key=\u{451}\r\n")
        );
        assert_eq!(
            ini_with_reload_key_off(&utf16("[keys]\r\nreload_key=F12\r\n")),
            None
        );
    }

    #[test]
    fn vicehook_ini_is_written_at_play_only_beside_vicehook() {
        let mods = std::env::temp_dir().join(format!("linko-vicehook-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&mods);
        std::fs::create_dir_all(&mods).unwrap();
        let ini = mods.join("ViceHook.ini");
        // No ViceHook in the build: nothing.
        assert_eq!(reload_key_off(&mods), None);
        assert!(!ini.exists());
        std::fs::write(mods.join("ViceHook.dll"), b"MZ").unwrap();
        assert!(reload_key_off(&mods).is_some());
        assert_eq!(
            std::fs::read_to_string(&ini).unwrap(),
            "[keys]\r\nreload_key=none\r\n"
        );
        // Once is enough; a key the player sets afterwards is theirs.
        assert_eq!(reload_key_off(&mods), None);
        std::fs::write(&ini, "[keys]\r\nreload_key=F12\r\n").unwrap();
        assert_eq!(reload_key_off(&mods), None);
        assert_eq!(
            std::fs::read_to_string(&ini).unwrap(),
            "[keys]\r\nreload_key=F12\r\n"
        );
        std::fs::remove_dir_all(&mods).unwrap();
    }

    #[test]
    fn the_players_vicehook_keys_live_through_an_update_of_the_build() {
        let dir = std::env::temp_dir().join(format!("linko-vicehook-kept-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let mods = dir.join("package").join("mods");
        let kept = dir.join("launcher").join("ViceHook.ini");
        let ini = mods.join("ViceHook.ini");
        let fresh_build = || {
            let _ = std::fs::remove_dir_all(&mods);
            std::fs::create_dir_all(&mods).unwrap();
            std::fs::write(mods.join("ViceHook.dll"), b"MZ").unwrap();
        };
        let play = || {
            let back = bring_back_vicehook_ini(&mods, &kept);
            let off = reload_key_off(&mods);
            (back.is_some(), off.is_some())
        };

        // The first Play: nothing kept, the reload goes off.
        fresh_build();
        assert_eq!(play(), (false, true));
        // In the game the player puts it on F12 (ViceHook writes the file); after the game it is
        // kept, with every other line.
        let chosen = "[keys]\r\nreload_key=F12\r\nconsole_key=`\r\n[debug]\r\nperf_log=1\r\n";
        std::fs::write(&ini, chosen).unwrap();
        keep_vicehook_ini(&mods, &kept);
        assert_eq!(std::fs::read_to_string(&kept).unwrap(), chosen);

        // An update replaces the build's folder: the file comes back, and F12 stays.
        fresh_build();
        assert_eq!(play(), (true, false));
        assert_eq!(std::fs::read_to_string(&ini).unwrap(), chosen);

        // A file the build has is the newer one: left, and kept after the game.
        std::fs::write(&ini, "[keys]\r\nreload_key=none\r\n").unwrap();
        assert_eq!(play(), (false, false));
        assert_eq!(
            std::fs::read_to_string(&ini).unwrap(),
            "[keys]\r\nreload_key=none\r\n"
        );
        keep_vicehook_ini(&mods, &kept);
        assert_eq!(
            std::fs::read_to_string(&kept).unwrap(),
            "[keys]\r\nreload_key=none\r\n"
        );

        // No file after the game (no ViceHook): the copy stays as it was.
        std::fs::remove_file(&ini).unwrap();
        keep_vicehook_ini(&mods, &kept);
        assert!(kept.is_file());
        // Without ViceHook in the build nothing goes in.
        std::fs::remove_file(mods.join("ViceHook.dll")).unwrap();
        assert_eq!(bring_back_vicehook_ini(&mods, &kept), None);
        assert!(!ini.exists());
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn on_our_server_only_the_allowed_mods_go_in_for_the_start() {
        let on: BTreeSet<String> = [
            "kerosene",
            "kerosene-multi",
            "vicemon",
            "portwatch-cptn",
            "modmee",
        ]
        .iter()
        .map(|s| (*s).to_owned())
        .collect();
        let about = |id: &str| match id {
            "kerosene" => (
                "Kerosene".to_owned(),
                names(&["mods/Kerosene.asi", "mods/Kerosene/settings.ini"]),
            ),
            "kerosene-multi" => ("Kerosene Multi".to_owned(), names(&["mods/Multi.asi"])),
            "vicemon" => ("ViceMon".to_owned(), names(&["mods/ViceMon.asi"])),
            "modmee" => (
                "Modmee Character Editor".to_owned(),
                names(&["runner/plugins/modmee.asi"]),
            ),
            _ => ("CptnTrainer".to_owned(), names(&["mods/CptnTrainer.dll"])),
        };
        // Elsewhere: everything that is on.
        assert_eq!(split_for_run(&on, None, &about), (on.clone(), Vec::new()));
        // The default list of our servers.
        let default: Vec<String> = super::super::accounts::DEFAULT_MODS_ALLOWED
            .iter()
            .map(|s| (*s).to_owned())
            .collect();
        let (kept, off) = split_for_run(&on, Some(&default), &about);
        assert_eq!(
            kept.into_iter().collect::<Vec<_>>(),
            ["kerosene", "kerosene-multi", "modmee"]
        );
        assert_eq!(off, ["CptnTrainer", "ViceMon"]);
        // A server's own list, by file, name or stem, without case.
        let list = names(&["MULTI.ASI", "modmee character editor", "kerosene"]);
        let (kept, off) = split_for_run(&on, Some(&list), &about);
        assert_eq!(
            kept.into_iter().collect::<Vec<_>>(),
            ["kerosene", "kerosene-multi", "modmee"]
        );
        assert_eq!(off.len(), 2);
        assert!(mod_allowed(
            "x",
            "X",
            &names(&["mods/Multi.asi"]),
            &names(&["Multi"])
        ));
        assert!(!mod_allowed(
            "x",
            "X",
            &names(&["mods/Multi.asi"]),
            &names(&["Mult"])
        ));
        // An empty list lets nothing in.
        assert!(split_for_run(&on, Some(&[]), &about).0.is_empty());
    }

    #[test]
    fn vicehook_keys_are_set_and_the_rest_of_the_file_stays() {
        let text = "[keys]\r\nconsole_key=`\r\nRELOAD_KEY = F12\r\n[debug]\r\nperf_log=1\r\n";
        assert_eq!(
            with_keys_set(text, &LOCKED_KEYS),
            "[keys]\r\nconsole_key=none\r\nreload_key=none\r\n[debug]\r\nperf_log=1\r\n"
        );
        // Missing ones first in [keys]; a console key elsewhere is not ViceHook's.
        assert_eq!(
            with_keys_set(
                "[debug]\nconsole_key=F1\n[keys]\nreload_key=F12\n",
                &LOCKED_KEYS
            ),
            "[debug]\nconsole_key=F1\n[keys]\nconsole_key=none\nreload_key=none\n"
        );
        assert_eq!(
            with_keys_set("", &LOCKED_KEYS),
            "[keys]\r\nconsole_key=none\r\nreload_key=none\r\n"
        );
        assert_eq!(
            with_keys_set("[keys]", &LOCKED_KEYS),
            "[keys]\r\nconsole_key=none\r\nreload_key=none\r\n"
        );
    }

    #[test]
    fn the_players_vicehook_keys_come_back_after_a_start_on_our_server() {
        let dir = std::env::temp_dir().join(format!("linko-vicehook-lock-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let mods = dir.join("package").join("mods");
        let kept = dir.join("launcher").join("ViceHook.ini.player");
        std::fs::create_dir_all(&mods).unwrap();
        let ini = mods.join("ViceHook.ini");
        // No ViceHook in the build: nothing.
        assert_eq!(lock_vicehook_keys(&mods, &kept), None);
        std::fs::write(mods.join("ViceHook.dll"), b"MZ").unwrap();
        let players = b"; mine \xff\r\n[keys]\r\nconsole_key=F12\r\nreload_key=none\r\n";
        std::fs::write(&ini, players).unwrap();
        assert!(lock_vicehook_keys(&mods, &kept).is_some());
        assert_eq!(
            std::fs::read(&ini).unwrap(),
            b"; mine \xff\r\n[keys]\r\nconsole_key=none\r\nreload_key=none\r\n"
        );
        // After the game: byte for byte as it was, and nothing more to do.
        assert!(unlock_vicehook_keys(&mods, &kept).is_some());
        assert_eq!(std::fs::read(&ini).unwrap(), players);
        assert!(!kept.exists());
        assert_eq!(unlock_vicehook_keys(&mods, &kept), None);
        // A player without a file of their own: none again after.
        std::fs::remove_file(&ini).unwrap();
        lock_vicehook_keys(&mods, &kept).unwrap();
        assert!(std::fs::read_to_string(&ini)
            .unwrap()
            .contains("console_key=none"));
        unlock_vicehook_keys(&mods, &kept).unwrap();
        assert!(!ini.exists());
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn programs_put_in_by_hand_go_aside_for_our_server_and_come_back() {
        let dir = std::env::temp_dir().join(format!("linko-foreign-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let store = dir.join("disabled-mods");
        let places = Places {
            package: dir.join("package"),
            local: Some(dir.join("AppData-Local")),
        };
        let path = |rel: &str| places.path(rel).unwrap();
        let put = |rel: &str, text: &[u8]| {
            let path = path(rel);
            std::fs::create_dir_all(path.parent().unwrap()).unwrap();
            std::fs::write(path, text).unwrap();
        };
        for rel in [
            "mods/Kerosene.asi",
            "mods/ViceHook.dll",
            "mods/Kerosene/settings.ini",
            "runner/vcruntime140.dll",
            "runner/xinput1_4.dll",
            "runner/plugins/modmee.asi",
            "runner/LinkoArts-VI.exe",
            // What the server's list lets in, by name or by name without extension.
            "runner/winmm.dll",
            "mods/Achievements.dll",
            "LOCALAPPDATA/larp/mods/mgv_voice.dll",
            "LOCALAPPDATA/larp/mods/readme.txt",
        ] {
            put(rel, b"ours");
        }
        let foreign = [
            "LOCALAPPDATA/larp/mods/worldsmith.dll",
            "mods/CptnTrainer.dll",
            "runner/dinput8.dll",
            "runner/mods/Trainer.asi",
            "runner/plugins/MenyooDX12.asi",
            "runner/scripts/x.asi",
        ];
        for rel in foreign {
            put(rel, rel.as_bytes());
        }
        let known: BTreeSet<String> = [
            "mods/kerosene.asi",
            "mods/vicehook.dll",
            "runner/xinput1_4.dll",
            "runner/plugins/modmee.asi",
        ]
        .iter()
        .map(|s| (*s).to_owned())
        .collect();
        let allowed = names(&[
            "achievements",
            "button-icons-dxgi",
            "keyboardart",
            "mgv_voice",
            "mfgunlocker",
            "winmm",
        ]);
        let found = foreign_in(&places, &known, &allowed);
        assert_eq!(found, foreign);
        // Without the server's list, its files are foreign too.
        assert_eq!(foreign_in(&places, &known, &[]).len(), foreign.len() + 3);
        // Aside: out of their folders, kept whole in the store; nothing deleted.
        assert_eq!(move_aside(&places, &store, &found).unwrap(), 6);
        assert!(foreign_in(&places, &known, &allowed).is_empty());
        assert_eq!(
            std::fs::read(
                store
                    .join("LOCALAPPDATA")
                    .join("larp")
                    .join("mods")
                    .join("worldsmith.dll")
            )
            .unwrap(),
            b"LOCALAPPDATA/larp/mods/worldsmith.dll"
        );
        assert!(
            path("mods/Kerosene.asi").is_file()
                && path("LOCALAPPDATA/larp/mods/mgv_voice.dll").is_file()
        );
        // A second one of the same name later is kept beside the first.
        put("mods/CptnTrainer.dll", b"again");
        assert_eq!(
            move_aside(&places, &store, &names(&["mods/CptnTrainer.dll"])).unwrap(),
            1
        );
        assert_eq!(
            std::fs::read(store.join("mods").join("CptnTrainer (2).dll")).unwrap(),
            b"again"
        );
        // Back at a start elsewhere; where there is a file of that name now, it stays aside.
        put("runner/dinput8.dll", b"the build's own now");
        let notes = bring_back_foreign(&places, &store);
        assert!(
            notes.iter().any(|n| n.contains("runner/dinput8.dll stays")),
            "{notes:?}"
        );
        assert_eq!(
            std::fs::read(path("runner/plugins/MenyooDX12.asi")).unwrap(),
            b"runner/plugins/MenyooDX12.asi"
        );
        assert_eq!(
            std::fs::read(path("LOCALAPPDATA/larp/mods/worldsmith.dll")).unwrap(),
            b"LOCALAPPDATA/larp/mods/worldsmith.dll"
        );
        assert_eq!(
            std::fs::read(path("runner/mods/Trainer.asi")).unwrap(),
            b"runner/mods/Trainer.asi"
        );
        assert_eq!(
            std::fs::read(path("runner/dinput8.dll")).unwrap(),
            b"the build's own now"
        );
        assert!(store.join("runner").join("dinput8.dll").is_file());
        // The second CptnTrainer finds the first back in its place: it stays aside too.
        assert_eq!(
            std::fs::read(path("mods/CptnTrainer.dll")).unwrap(),
            b"mods/CptnTrainer.dll"
        );
        assert!(store.join("mods").join("CptnTrainer (2).dll").is_file());
        // Paths that leave their folders are never moved; without %LOCALAPPDATA% none is named.
        assert_eq!(
            move_aside(
                &places,
                &store,
                &names(&["../outside.dll", "mods/../x.dll"])
            )
            .unwrap(),
            0
        );
        assert_eq!(
            Places {
                package: dir.clone(),
                local: None
            }
            .path("LOCALAPPDATA/larp/mods/x.dll"),
            None
        );
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn our_modmee_core_goes_only_over_the_version_it_was_made_from() {
        // There is one for Modmee 0.35.2, none for another version.
        let ours = our_modmee_for("v0.35.2").unwrap();
        assert_eq!(
            our_modmee_for(" V0.35.2 ").map(|o| o.release),
            Some(ours.release)
        );
        assert!(our_modmee_for("v0.35.3").is_none());
        assert!(our_modmee_for("v0.35.1").is_none());
        // Here: ours and the notice go in, said in the log.
        let dll = PathBuf::from("ours.dll");
        let notice = PathBuf::from("NOTICE-LinkoArts.md");
        let (core, note) =
            modmee_core_for_start("v0.35.2", Some((ours, dll.clone(), notice.clone())));
        assert_eq!(core, Some((dll, notice)));
        assert!(note.contains(ours.release), "{note}");
        // Not downloaded yet: Modmee's own this start.
        let (core, note) = modmee_core_for_start("v0.35.2", None);
        assert!(core.is_none());
        assert!(note.contains("not downloaded yet"), "{note}");
        // Modmee updated to a version we have no core for: its own, whatever is here.
        let (core, note) = modmee_core_for_start(
            "v0.36.0",
            Some((ours, PathBuf::from("ours.dll"), PathBuf::from("n"))),
        );
        assert!(core.is_none());
        assert!(
            note.contains("no LinkoArts core for Modmee v0.36.0"),
            "{note}"
        );
        // Its notice is ours, the one of the release.
        assert!(std::str::from_utf8(MODMEE_NOTICE_TEXT)
            .unwrap()
            .contains("version 0.35.2 (commit 744dc73)"));
    }

    #[test]
    fn our_modmee_core_is_taken_only_byte_for_byte() {
        let dir =
            std::env::temp_dir().join(format!("linkoarts-modmee-core-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let file = dir.join("modmee_core.dll");
        let bytes = b"a core".to_vec();
        let sha = hex(ring::digest::digest(&ring::digest::SHA256, &bytes).as_ref());
        let sha: &'static str = Box::leak(sha.into_boxed_str());
        let ours = OurModmee {
            modmee_tag: "v1",
            release: "r",
            sha256: sha,
            size: bytes.len() as u64,
        };
        std::fs::write(&file, &bytes).unwrap();
        assert!(is_our_modmee(&file, &ours));
        std::fs::write(&file, b"a corf").unwrap();
        assert!(!is_our_modmee(&file, &ours));
        assert!(!is_our_modmee(&dir.join("none.dll"), &ours));
        let _ = std::fs::remove_dir_all(dir);
    }

    #[test]
    fn modmee_takes_our_earlier_translations_for_ours() {
        let ours = hex(ring::digest::digest(&ring::digest::SHA256, MODMEE_RU).as_ref());
        // 690 lines now; the 164- and 603-line ones of ours are replaced even with no mark.
        assert_eq!(std::str::from_utf8(MODMEE_RU).unwrap().lines().count(), 690);
        assert!(!MODMEE_RU_EARLIER.contains(&ours.as_str()));
        for earlier in MODMEE_RU_EARLIER {
            assert!(modmee_language_is_ours(earlier, &ours, ""));
        }
        assert!(modmee_language_is_ours(&ours, &ours, ""));
        assert!(modmee_language_is_ours("aa", &ours, "aa"));
        assert!(!modmee_language_is_ours("bb", &ours, "aa"));
        // The upper-case keys and the ready lines with Jason and Lucia are in.
        let text = std::str::from_utf8(MODMEE_RU).unwrap();
        assert!(text
            .lines()
            .filter(|l| !l.starts_with('#'))
            .all(|l| l.split('\t').count() == 2));
        assert!(text.contains("\nJason\tДжейсон\n") && text.contains("\nLucia\tЛусия\n"));
        assert!(text.contains("\nBODY\tТЕЛО\n"));
    }

    #[test]
    fn modmee_speaks_russian_unless_the_player_has_a_translation_of_their_own() {
        let dir = std::env::temp_dir().join(format!("linko-modmee-ru-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let plugins = dir.join("runner").join("plugins");
        let mark = dir.join("launcher").join(MODMEE_LANGUAGE_MARK);
        let file = plugins.join("modmee_language.tsv");
        // Our translation: every line of Modmee's example, the tab between the two.
        let text = std::str::from_utf8(MODMEE_RU).unwrap();
        assert!(text
            .lines()
            .filter(|l| !l.starts_with('#'))
            .all(|l| l.split('\t').count() == 2));
        assert!(text.contains("BODY\tТЕЛО"));
        // No Modmee in the build: nothing.
        assert_eq!(put_modmee_language(&plugins, &mark, true), None);
        std::fs::create_dir_all(&plugins).unwrap();
        assert!(put_modmee_language(&plugins, &mark, true).is_some());
        assert_eq!(std::fs::read(&file).unwrap(), MODMEE_RU);
        // Once in, nothing more to do.
        assert_eq!(put_modmee_language(&plugins, &mark, true), None);
        // An older translation of ours is replaced.
        std::fs::write(&file, b"BODY\tTELO\n").unwrap();
        let old = hex(ring::digest::digest(&ring::digest::SHA256, b"BODY\tTELO\n").as_ref());
        std::fs::write(&mark, &old).unwrap();
        assert!(put_modmee_language(&plugins, &mark, true).is_some());
        assert_eq!(std::fs::read(&file).unwrap(), MODMEE_RU);
        // English, or Modmee off: ours goes.
        assert!(put_modmee_language(&plugins, &mark, false).is_some());
        assert!(!file.exists());
        // The player's own stays, put in or taken out alike.
        std::fs::write(&file, b"BODY\tMy body\n").unwrap();
        assert_eq!(put_modmee_language(&plugins, &mark, true), None);
        assert_eq!(put_modmee_language(&plugins, &mark, false), None);
        assert_eq!(std::fs::read(&file).unwrap(), b"BODY\tMy body\n");
        // And it is no program: the check before our servers leaves it.
        assert!(foreign_in(
            &Places {
                package: dir.clone(),
                local: None
            },
            &BTreeSet::new(),
            &[]
        )
        .is_empty());
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn on_our_server_vise_runs_without_its_menu_and_scripts() {
        assert!(left_out_on_our_server(
            "vise",
            "runner/plugins/vise-menu.asi"
        ));
        assert!(left_out_on_our_server(
            "vise",
            "runner/plugins/VISE-MENU.asi"
        ));
        // What Modmee needs of VISE stays, and another mod's file of that name is not VISE's.
        for rel in [
            "runner/vise_core.dll",
            "runner/xinput1_4.dll",
            "runner/plugins/vise-luau.asi",
            "runner/plugins/vise-vfs.asi",
        ] {
            assert!(!left_out_on_our_server("vise", rel), "{rel}");
        }
        assert!(!left_out_on_our_server(
            "modmee",
            "runner/plugins/vise-menu.asi"
        ));
        let dir = std::env::temp_dir().join(format!("linko-vise-menu-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let runner = dir.join("runner");
        for rel in [
            "scripts/freecam.luau",
            "scripts/My Trainer.LUAU",
            "scripts/notes.txt",
            "scripts/examples/freecam.luau",
            "scripts/lib/ui_kit.luau",
            "plugins/.vise-hot/vise-menu.4242.1.asi",
            "plugins/.vise-hot/vise-luau.4242.1.asi",
        ] {
            let path = runner.join(rel);
            std::fs::create_dir_all(path.parent().unwrap()).unwrap();
            std::fs::write(path, b"x").unwrap();
        }
        // Only the scripts VISE runs by itself; the examples and the library are not run.
        assert_eq!(
            luau_scripts(&runner),
            [
                "runner/scripts/My Trainer.LUAU",
                "runner/scripts/freecam.luau"
            ]
        );
        assert_eq!(
            vise_menu_copies(&runner),
            [runner
                .join("plugins")
                .join(".vise-hot")
                .join("vise-menu.4242.1.asi")]
        );
        // The scripts go aside and come back as the programs put in by hand do.
        let places = Places {
            package: dir.clone(),
            local: None,
        };
        let store = dir.join("disabled-mods");
        assert_eq!(
            move_aside(&places, &store, &luau_scripts(&runner)).unwrap(),
            2
        );
        assert!(luau_scripts(&runner).is_empty());
        bring_back_foreign(&places, &store);
        assert_eq!(luau_scripts(&runner).len(), 2);
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn a_vise_menu_put_in_by_hand_goes_aside_on_our_servers_and_comes_back() {
        // 14 Dec 2026: the official server turned a player away for vise-menu.asi, which the
        // launcher had not put in (so deploy did not take it out) and the check for programs put
        // in by hand took for VISE's.
        let dir = std::env::temp_dir().join(format!("linko-vise-hand-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let plugins = dir.join("runner").join("plugins");
        std::fs::create_dir_all(&plugins).unwrap();
        std::fs::write(plugins.join("vise-menu.asi"), b"menu").unwrap();
        std::fs::write(plugins.join("vise-luau.asi"), b"luau").unwrap();
        let places = Places {
            package: dir.clone(),
            local: None,
        };
        assert_eq!(left_out_present(&places), ["runner/plugins/vise-menu.asi"]);
        let store = dir.join("disabled-mods");
        assert_eq!(
            move_aside(&places, &store, &left_out_present(&places)).unwrap(),
            1
        );
        assert!(!plugins.join("vise-menu.asi").exists());
        // What Modmee needs of VISE stays.
        assert!(plugins.join("vise-luau.asi").is_file());
        assert!(left_out_present(&places).is_empty());
        // Back at a start elsewhere.
        bring_back_foreign(&places, &store);
        assert_eq!(
            std::fs::read(plugins.join("vise-menu.asi")).unwrap(),
            b"menu"
        );
        std::fs::remove_dir_all(&dir).unwrap();
    }

    #[test]
    fn a_server_is_the_same_however_its_address_is_written() {
        let official = "https://linkoarst-murchat.ru/linkoarts/online";
        for written in [
            official,
            "https://linkoarst-murchat.ru/linkoarts/online/",
            "HTTPS://LINKOARST-MURCHAT.RU/linkoarts/online",
            "http://linkoarst-murchat.ru/linkoarts/online",
            "wss://linkoarst-murchat.ru/linkoarts/online/ws",
            "https://linkoarst-murchat.ru/linkoarts/online/nodes.json",
            " https://linkoarst-murchat.ru/linkoarts/online ",
        ] {
            assert!(same_server(written, official), "{written}");
        }
        for other in [
            "https://linkoarst-murchat.ru/linkoarts/rp",
            "https://linkoarst-murchat.ru/linkoarts",
            "95.12.34.56:7790",
            "",
        ] {
            assert!(!same_server(other, official), "{other}");
        }
        assert!(same_server(
            "127.0.0.2:7801",
            "http://127.0.0.2:7801/nodes.json"
        ));
        assert!(!same_server("", ""));
    }

    #[test]
    fn modmee_never_opens_on_kerosenes_f5() {
        assert!(editor_off_home("[keys]\neditor_key = F5\n").contains("editor_key = F2"));
        assert!(editor_off_home("editor_key=Home\n").contains("editor_key = F2"));
        assert_eq!(editor_off_home("editor_key = F4\n"), "editor_key = F4\n");
    }

    #[test]
    fn kerosene_takes_only_its_mods_folder() {
        let def = find("kerosene").unwrap();
        let zip = names(&[
            "install.bat",
            "INSTALL.txt",
            "bin/xinput1_4.dll",
            "mods/ViceHook.dll",
            "mods/Kerosene.asi",
            "mods/Kerosene/lang/en.json",
        ]);
        let plan = plan(def, &zip);
        let to: Vec<&str> = plan.iter().map(|(t, _)| t.as_str()).collect();
        assert_eq!(
            to,
            [
                "mods/ViceHook.dll",
                "mods/Kerosene.asi",
                "mods/Kerosene/lang/en.json"
            ]
        );
    }

    #[test]
    fn kerosene_multi_takes_only_the_mod_from_its_authors_zip() {
        let def = find("kerosene-multi").unwrap();
        let zip = names(&[
            "LIRE-MOI.txt",
            "LICENSE",
            "Kerosene.asi",
            "Multi.asi",
            "ViceHook-optionnel/ViceHook.dll",
            "ViceHook-optionnel/licenses/ViceHook-LICENSE.txt",
            "Multi/settings.ini",
        ]);
        let mut to: Vec<String> = plan(def, &zip).into_iter().map(|(t, _)| t).collect();
        to.sort();
        assert_eq!(to, ["mods/Multi.asi", "mods/Multi/settings.ini"]);
    }

    #[test]
    fn a_new_lobby_code_lets_the_public_lobby_go() {
        let text =
            "enabled=1\nlobby_code=\nlobby_public=1\nlobby_room=42\nlobby_node=eu-fr-1\nname=me\n";
        assert_eq!(
            without_public_lobby(text),
            "enabled=1\nlobby_code=\nlobby_public=0\nlobby_room=\nlobby_node=\nname=me\n"
        );
        // An older settings file without those keys is left as it is.
        assert_eq!(
            without_public_lobby("enabled=1\nname=me\n"),
            "enabled=1\nname=me\n"
        );
    }

    #[test]
    fn vise_goes_beside_the_program_without_its_installers() {
        let def = find("vise").unwrap();
        let zip = names(&[
            "VISE/xinput1_4.dll",
            "VISE/vise_core.dll",
            "VISE/vise.ini",
            "VISE/Install-VISE.cmd",
            "VISE/README.md",
            "VISE/plugins/vise-menu.asi",
            "VISE/scripts/vise-manage.ps1",
        ]);
        let to: Vec<String> = plan(def, &zip).into_iter().map(|(t, _)| t).collect();
        assert_eq!(
            to,
            [
                "runner/xinput1_4.dll",
                "runner/vise_core.dll",
                "runner/vise.ini",
                "runner/plugins/vise-menu.asi",
                "runner/scripts/vise-manage.ps1"
            ]
        );
    }

    #[test]
    fn vises_own_vicehook_is_left_out_so_the_game_has_one() {
        // A new install: the bundle's bridge is not kept.
        let def = find("vise").unwrap();
        let zip = names(&[
            "VISE/xinput1_4.dll",
            "VISE/vise_core.dll",
            "VISE/ViceHook.dll",
            "VISE/plugins/vise-menu.asi",
        ]);
        let to: Vec<String> = plan(def, &zip).into_iter().map(|(t, _)| t).collect();
        assert_eq!(
            to,
            [
                "runner/xinput1_4.dll",
                "runner/vise_core.dll",
                "runner/plugins/vise-menu.asi"
            ]
        );

        // An install from before, with Kerosene: at Play only Kerosene's ViceHook goes in, and
        // the bridge put in before is taken out.
        let records = vec![
            (
                "vise".to_owned(),
                names(&[
                    "runner/xinput1_4.dll",
                    "runner/vise_core.dll",
                    "runner/ViceHook.dll",
                ]),
            ),
            (
                "kerosene".to_owned(),
                names(&[
                    "mods/ViceHook.dll",
                    "mods/Kerosene.asi",
                    "mods/ViceHook.ini",
                ]),
            ),
        ];
        let wanted = deploy_files(&records);
        let vicehooks: Vec<&String> = wanted
            .keys()
            .filter(|rel| rel.to_ascii_lowercase().ends_with("/vicehook.dll"))
            .collect();
        assert_eq!(vicehooks, ["mods/ViceHook.dll"]);
        assert_eq!(wanted["runner/vise_core.dll"], "vise");
        let previous: BTreeSet<String> = names(&[
            "runner/ViceHook.dll",
            "runner/vise_core.dll",
            "mods/ViceHook.dll",
            "mods/Kerosene.asi",
            "mods/Old.ini",
        ])
        .into_iter()
        .collect();
        // (A settings file stays: it is the player's.)
        assert_eq!(taken_out(&previous, &wanted), ["runner/ViceHook.dll"]);

        // Only VISE's: Kerosene's own is the one that loads it.
        assert!(left_out("vise", "runner/vicehook.dll"));
        assert!(!left_out("kerosene", "mods/ViceHook.dll"));
        assert!(!left_out("vise", "runner/vise_core.dll"));
    }

    #[test]
    fn the_character_editor_goes_into_vise_plugins() {
        let def = find("modmee").unwrap();
        let zip = names(&[
            "ModmeeCharacterEditor/README.md",
            "ModmeeCharacterEditor/modmee.asi",
            "ModmeeCharacterEditor/modmee_core/x.dat",
        ]);
        let to: Vec<String> = plan(def, &zip).into_iter().map(|(t, _)| t).collect();
        assert_eq!(
            to,
            [
                "runner/plugins/modmee.asi",
                "runner/plugins/modmee_core/x.dat"
            ]
        );
    }

    #[test]
    fn modmee_gets_its_list_of_people_and_its_sliders() {
        // Modmee 0.31.21's release file, its plugins folder (14 Dec 2026: "Any person" empty and
        // "No slider list found" with only the .asi, the DLL and the example translation).
        let def = find("modmee").unwrap();
        let zip = names(&[
            "README.md",
            "plugins/modmee.asi",
            "plugins/modmee_controls_default.txt",
            "plugins/modmee_controls_default_072b3ff4.txt",
            "plugins/modmee_core/modmee_core.dll",
            "plugins/modmee_language.example.tsv",
            "plugins/modmee_people.txt",
            "plugins/modmee_src_shape.txt",
            "source/src/plugin.cpp",
        ]);
        let to: Vec<String> = plan(def, &zip).into_iter().map(|(t, _)| t).collect();
        assert_eq!(
            to,
            [
                "runner/plugins/modmee.asi",
                "runner/plugins/modmee_controls_default.txt",
                "runner/plugins/modmee_controls_default_072b3ff4.txt",
                "runner/plugins/modmee_core/modmee_core.dll",
                "runner/plugins/modmee_language.example.tsv",
                "runner/plugins/modmee_people.txt",
                "runner/plugins/modmee_src_shape.txt",
            ]
        );
        // Installed by a launcher that left them out: installed again before the next start.
        let old: Record =
            serde_json::from_str(r#"{"tag":"v0.31.21","asset":"a","sha256":"b","files":[]}"#)
                .unwrap();
        assert!(old.take < take_revision("modmee"));
        // 0.8.37 counts every mod up once more: their licence files (issue #128).
        assert_eq!(take_revision("vise"), 1);
        assert_eq!(take_revision("modmee"), 2);
    }

    #[test]
    fn the_swap_takes_the_larp_file_as_winmm() {
        let def = find("protagonist-swap").unwrap();
        let zip = names(&[
            "for-Darner/protagonist-swap.dll",
            "pkg/for-CNF/winmm.dll",
            "Install for CNF.cmd",
        ]);
        let plan = plan(def, &zip);
        assert_eq!(
            plan,
            [(
                "runner/winmm.dll".to_owned(),
                "pkg/for-CNF/winmm.dll".to_owned()
            )]
        );
    }

    #[test]
    fn unsafe_zip_paths_are_refused() {
        assert_eq!(clean("a\\b.dll").as_deref(), Some("a/b.dll"));
        assert_eq!(clean("../x.dll"), None);
        assert_eq!(clean("a/../../x"), None);
        assert_eq!(clean("C:/x"), None);
    }

    #[test]
    fn the_online_mods_newest_release_is_12_not_the_9_github_lists_first() {
        // GitHub's list of 14 Dec 2026, in its own order: the launcher took .9 and put it in
        // place of every player's newer online mod at each Play.
        let multi = find("kerosene-multi").unwrap();
        let release = |n: u32, at: &str| ApiRelease {
            tag_name: format!("v1.1.1-linkoarts.{n}"),
            draft: false,
            created_at: at.into(),
            assets: vec![ApiAsset {
                name: format!("kerosene-multi-1.1.1-linkoarts.{n}.zip"),
                size: 1,
                browser_download_url: String::new(),
                digest: None,
            }],
        };
        let list = vec![
            release(9, "2026-12-14T07:45:06Z"),
            release(12, "2026-12-14T11:59:44Z"),
            release(11, "2026-12-14T11:28:53Z"),
            release(10, "2026-12-14T10:02:47Z"),
        ];
        let found = pick(multi, list).unwrap();
        assert_eq!(found.tag, "v1.1.1-linkoarts.12");
        assert_eq!(found.asset, "kerosene-multi-1.1.1-linkoarts.12.zip");
    }

    #[test]
    fn the_newest_release_with_the_file_is_taken() {
        let def = find("kerosene").unwrap();
        let release = |tag: &str, assets: &[&str]| ApiRelease {
            tag_name: tag.into(),
            draft: false,
            created_at: String::new(),
            assets: assets
                .iter()
                .map(|a| ApiAsset {
                    name: (*a).into(),
                    size: 1,
                    browser_download_url: format!("https://x/{a}"),
                    digest: Some("sha256:AB".into()),
                })
                .collect(),
        };
        let found = pick(
            def,
            vec![
                release("v0.11.0", &["Kerosene-0.11.0-victory-darner.zip"]),
                release(
                    "v0.10.0-alpha",
                    &[
                        "Kerosene-0.10.0-alpha-victory-darner.zip",
                        "Kerosene-0.10.0-alpha-larp.zip",
                    ],
                ),
            ],
        )
        .unwrap();
        assert_eq!(found.tag, "v0.10.0-alpha");
        assert_eq!(found.asset, "Kerosene-0.10.0-alpha-larp.zip");
        assert_eq!(found.sha256.as_deref(), Some("ab"));
        let multi = find("kerosene-multi").unwrap();
        assert!(pick(multi, vec![release("v1.0.1-linkoarts.1", &["Archive.zip"])]).is_none());
        assert_eq!(
            pick(
                multi,
                vec![release(
                    "v1.0.1-linkoarts.1",
                    &["kerosene-multi-1.0.1-linkoarts.1.zip"]
                )]
            )
            .map(|found| found.asset)
            .as_deref(),
            Some("kerosene-multi-1.0.1-linkoarts.1.zip")
        );
        // Our release's ZIP: the mod and its folder, nothing else.
        let names: Vec<String> = [
            "LICENSE",
            "README.md",
            "SOURCE.txt",
            "mods/Multi.asi",
            "mods/Multi/settings.ini",
        ]
        .iter()
        .map(|n| n.to_string())
        .collect();
        let mut got = plan(multi, &names);
        got.sort();
        assert_eq!(
            got,
            vec![
                ("mods/Multi.asi".to_owned(), "mods/Multi.asi".to_owned()),
                (
                    "mods/Multi/settings.ini".to_owned(),
                    "mods/Multi/settings.ini".to_owned()
                ),
            ]
        );
    }

    #[test]
    fn a_public_lobby_goes_to_murchat_as_a_room_it_takes() {
        let map = |pairs: &[(&str, &str)]| -> BTreeMap<String, String> {
            pairs
                .iter()
                .map(|(k, v)| (k.to_string(), v.to_string()))
                .collect()
        };
        let none = BTreeMap::new();
        // Private: its code.
        assert_eq!(
            lobby_of(&map(&[("code", "ABC234")]), &none).as_deref(),
            Some("code:ABC234")
        );
        // Public, as LinkoArts' Kerosene Multi says it: the id without `public::`.
        let public = lobby_of(
            &map(&[
                ("code", ""),
                ("room", "public::abc"),
                ("node_id", "rs-eu-fr-one"),
            ]),
            &none,
        );
        assert_eq!(public.as_deref(), Some("room:abc@rs-eu-fr-one"));
        assert!(crate::launcher::murchat::valid_lobby(
            public.as_deref().unwrap()
        ));
        // An older version: the settings' room, if it chose one.
        assert_eq!(
            lobby_of(
                &map(&[("code", "")]),
                &map(&[("lobby_room", "public::xyz"), ("lobby_node", "n1")])
            )
            .as_deref(),
            Some("room:xyz@n1")
        );
        // Nothing known.
        assert_eq!(lobby_of(&map(&[("code", "")]), &none), None);
    }

    #[test]
    fn the_multiplayer_settings_are_changed_line_by_line() {
        let text = "# c\nenabled=0\nlobby_code=\nname=\nsync_hz=10\n";
        let out = ini_put(&ini_put(text, "enabled", "1"), "lobby_code", "ABC234");
        assert_eq!(
            out,
            "# c\nenabled=1\nlobby_code=ABC234\nname=\nsync_hz=10\n"
        );
        assert_eq!(ini_put("", "name", "me"), "name=me\n");
        assert!(
            valid_code("ABC234") && valid_code("") && !valid_code("ABC23") && !valid_code("ABC 34")
        );
        assert!(valid_name("Linko_1") && !valid_name("a") && !valid_name("bad name"));
    }

    #[test]
    fn the_sign_in_goes_into_the_settings_and_out_again() {
        let text = "# c\nenabled=1\nnodes_url=https://linkoarst-murchat.ru/linkoarts/online/nodes.json\nname=me\n";
        let sign = SignIn {
            token: Some((
                "t-30".into(),
                "https://linkoarst-murchat.ru/linkoarts/online".into(),
            )),
            mur: Some(("m.1".into(), "official".into())),
        };
        let with = with_sign_in(text, &sign);
        assert_eq!(
            with,
            "# c\nenabled=1\nnodes_url=https://linkoarst-murchat.ru/linkoarts/online/nodes.json\nname=me\n\
             token=t-30\ntoken_server=https://linkoarst-murchat.ru/linkoarts/online\nmur_token=m.1\nmur_token_server=official\n"
        );
        // Again with the same: nothing changes; a new token takes the old one's line.
        assert_eq!(with_sign_in(&with, &sign), with);
        // A start with nothing to sign in with takes every key out (to empty), the rest kept.
        let none = with_sign_in(&with, &SignIn::default());
        assert_eq!(
            none,
            "# c\nenabled=1\nnodes_url=https://linkoarst-murchat.ru/linkoarts/online/nodes.json\nname=me\n\
             token=\ntoken_server=\nmur_token=\nmur_token_server=\n"
        );
        // A file without them gets none.
        assert_eq!(with_sign_in(text, &SignIn::default()), text);
        // A line break in a value never makes a key of its own.
        let odd = SignIn {
            token: Some(("a\nenabled=0".into(), "x:1".into())),
            mur: None,
        };
        assert!(with_sign_in(text, &odd).contains("token=aenabled=0\n"));
        assert!(!with_sign_in(text, &odd).contains("\nenabled=0"));
    }

    #[test]
    fn murchats_token_is_taken_out_after_the_start_and_only_its_own() {
        let text = "enabled=1\ntoken=t-30\nmur_token=m.1\nmur_token_server=official\n";
        let out = without_mur_token(text, None).unwrap();
        assert_eq!(
            out,
            "enabled=1\ntoken=t-30\nmur_token=\nmur_token_server=\n"
        );
        assert_eq!(
            without_mur_token(text, Some("m.1")).as_deref(),
            Some(out.as_str())
        );
        // A newer start's token stays; nothing to take, nothing written.
        assert_eq!(without_mur_token(text, Some("m.0")), None);
        assert_eq!(without_mur_token(&out, None), None);
    }

    #[test]
    fn the_server_the_mod_joins_is_read_from_its_nodes_address() {
        assert_eq!(
            server_of_nodes("https://linkoarst-murchat.ru/linkoarts/online/nodes.json").as_deref(),
            Some(super::super::host::OFFICIAL_ADDRESS)
        );
        assert_eq!(
            server_of_nodes("http://95.12.34.56:7790/nodes.json").as_deref(),
            Some("95.12.34.56:7790")
        );
        assert_eq!(server_of_nodes(ROCKNITE_NODES), None);
        assert_eq!(server_of_nodes(""), None);
    }

    #[test]
    fn only_the_status_account_section_is_read() {
        let status = "state=connected\n[account]\nserver=LinkoArts\nsigned_in=Linko_1\nmur_tokens=120\n[rule]\ntext=Не читерить\n[shop]\nid=character_edit\nprice=50\n";
        let a = account_section(status);
        assert_eq!(a.get("signed_in").map(String::as_str), Some("Linko_1"));
        assert_eq!(a.get("mur_tokens").map(String::as_str), Some("120"));
        assert!(!a.contains_key("state") && !a.contains_key("price") && !a.contains_key("text"));
    }

    #[test]
    fn every_needed_mod_is_in_the_catalogue() {
        for def in CATALOGUE {
            for need in def.requires {
                assert!(find(need).is_some(), "{} needs {need}", def.id);
            }
            for clash in def.conflicts {
                assert!(find(clash).is_some(), "{} clashes with {clash}", def.id);
                assert!(
                    !def.requires.contains(clash),
                    "{} needs and clashes with {clash}",
                    def.id
                );
            }
        }
    }

    #[test]
    fn menyoo_goes_into_mods_without_its_programs() {
        let def = find("menyoo").unwrap();
        let zip = names(&[
            "Menyoo-DX12-v3.4.2-Windows-x64/dxgi.dll",
            "Menyoo-DX12-v3.4.2-Windows-x64/Install-Menyoo.cmd",
            "Menyoo-DX12-v3.4.2-Windows-x64/menyoo-preview.exe",
            "Menyoo-DX12-v3.4.2-Windows-x64/relay/menyoo-relay.exe",
            "Menyoo-DX12-v3.4.2-Windows-x64/config/menyooConfig.example.ini",
            "Menyoo-DX12-v3.4.2-Windows-x64/menyooStuff/menyooConfig.ini",
            "Menyoo-DX12-v3.4.2-Windows-x64/menyooStuff/plugins/a.dll",
        ]);
        let mut plan: Vec<String> = plan(def, &zip).into_iter().map(|(to, _)| to).collect();
        plan.sort();
        assert_eq!(
            plan,
            [
                "mods/MenyooDX12.dll",
                "mods/menyooStuff/menyooConfig.ini",
                "mods/menyooStuff/plugins/a.dll",
            ]
        );
    }

    #[test]
    fn a_settings_line_is_set_and_the_rest_kept() {
        let text = "; Open key\r\nopen_key = 118\r\nquick_hotkeys = true\r\n";
        assert_eq!(
            with_ini_value(text, "open_key", "F3"),
            "; Open key\r\nopen_key = F3\r\nquick_hotkeys = true\r\n"
        );
        assert_eq!(
            with_ini_value("a = 1\n", "open_key", "F3"),
            "a = 1\r\nopen_key = F3\r\n"
        );
        assert_eq!(
            with_ini_value("; open_key = 118\nopen_key=119\n", "open_key", "F3"),
            "; open_key = 118\r\nopen_key = F3\r\n"
        );
    }

    #[test]
    fn only_mods_with_a_menu_on_f5_take_the_key() {
        let f5: Vec<&str> = CATALOGUE
            .iter()
            .filter(|m| m.frees_f5)
            .map(|m| m.id)
            .collect();
        assert_eq!(f5, ["kerosene", "modmee", "protagonist-swap"]);
    }

    #[test]
    fn kerosene_gets_keys_that_miss_the_builds_own() {
        let (text, set) = with_keys(
            "freecam_cam_hash=0x019286A9\nghost_key=Home\nmenu_key=auto\n",
            &KEROSENE_KEYS,
        );
        assert!(text.contains("menu_key = F5"));
        assert!(text.contains("ghost_key=Home"));
        assert!(!text.contains("menu_key=auto"));
        assert_eq!(
            set,
            [
                "menu_key=F5",
                "noclip_key=F11",
                "first_person_key=F12",
                "clean_key=End"
            ]
        );
        let (_, again) = with_keys(&text, &KEROSENE_KEYS);
        assert!(again.is_empty());
    }

    #[test]
    fn modmee_leaves_home_to_the_servers_menu() {
        assert!(
            super::editor_off_home("[keys]\neditor_key = HOME\n").contains("editor_key=F2")
                || super::editor_off_home("[keys]\neditor_key = HOME\n")
                    .contains("editor_key = F2")
        );
        assert_eq!(super::editor_off_home("editor_key=F8\n"), "editor_key=F8\n");
        assert_eq!(super::editor_off_home("other=1\n"), "other=1\n");
    }
}
