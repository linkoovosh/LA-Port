//! Who this launcher is and where it talks to: one place for the names, links
//! and folders.
//!
//! LinkoArts Launcher is a fork of VILauncher by the VIPortLive team (itself a
//! fork of Mandyhub by Zettrox), cut down to one build: LinkoArts build. The
//! build itself is described in `launcher/linko.rs`.

/// Two products from one code (the owner's plan of 19 Dec 2026):
///
/// - the RP/MP launcher (this code without `sp`, "LinkoArts Launcher"): multiplayer, co-op, the
///   RP server, MurCHAT; it follows the newest build;
/// - the single-player launcher (`--features sp`, "LinkoArts Launcher SP"): the stable port of
///   the single-player game with the base mods and the trainer. Nothing of the RP/MP launcher's
///   updates reaches it: its own launcher releases (`launcher-sp-v...`), its own folder and
///   settings, its own saves folder (a copy of the player's single-player saves, made once), and
///   a build that changes only when the stable channel names another one ([`SP_CHANNEL`]).
///
/// Each says where it is (`editions.json` beside the builds' shared folder), so one opens the
/// other: a single-player player who wants to play with others is sent to the RP/MP launcher.
pub const SP: bool = cfg!(feature = "sp");

/// The stable channel of the single-player edition: a file of the `launcher` branch with one
/// build tag in it. The owner changes it to move every SP launcher to another build.
pub const SP_CHANNEL: &str =
    "https://raw.githubusercontent.com/linkoovosh/LinkoArts-build/launcher/sp-channel.txt";
/// The build the SP edition keeps until its channel has been read.
pub const SP_BUILD: &str = "v0.48.31";

/// The launcher's name, in the title bar and the updater.
#[cfg(all(not(feature = "testbuild"), not(feature = "sp")))]
pub const NAME: &str = "LinkoArts Launcher";
#[cfg(all(not(feature = "testbuild"), feature = "sp"))]
pub const NAME: &str = "LinkoArts Launcher SP";
/// A test launcher (`testbuild`) says so.
#[cfg(feature = "testbuild")]
pub const NAME: &str = "LinkoArts Launcher Test";
/// Who makes it.
pub const TEAM: &str = msg_str!("LinkoArts");
/// The page the launcher belongs to: the build's repository.
pub const SITE: &str = "https://github.com/linkoovosh/LinkoArts-build";
pub const SITE_LABEL: &str = "github.com/linkoovosh/LinkoArts-build";
/// The repository on GitHub (`owner/name`) that holds the launcher's code and releases. It is the
/// build's repository: the launcher's code is its `launcher` branch, and the launcher's releases
/// are the ones tagged `launcher-v<version>`, beside the build's own (`v<number>`).
pub const REPOSITORY: &str = "linkoovosh/LinkoArts-build";
#[cfg(test)]
pub const SOURCE_BRANCH: &str = "launcher";
pub const SOURCE_URL: &str = "https://github.com/linkoovosh/LinkoArts-build/tree/launcher";
/// What a launcher release's tag starts with, before its `v<version>`. The SP edition has a
/// series of its own, so a release of the RP/MP launcher never replaces it.
#[cfg(not(feature = "sp"))]
pub const RELEASE_TAG_PREFIX: &str = "launcher-";
#[cfg(feature = "sp")]
pub const RELEASE_TAG_PREFIX: &str = "launcher-sp-";
/// The release download the updater looks for, for this system. Windows ships a
/// portable exe; the other names are kept so the tree still builds off Windows.
#[cfg(all(windows, not(feature = "sp")))]
pub const RELEASE_ASSET: &str = "LinkoArts-Launcher.exe";
#[cfg(all(windows, feature = "sp"))]
pub const RELEASE_ASSET: &str = "LinkoArts-Launcher-SP.exe";
#[cfg(target_os = "macos")]
pub const RELEASE_ASSET: &str = "LinkoArts-Launcher-macos.app.tar.gz";
#[cfg(all(unix, not(target_os = "macos")))]
pub const RELEASE_ASSET: &str = "LinkoArts-Launcher.AppImage";

/// The folder under the system's data folder: the build, pictures and
/// settings. Windows: `%LOCALAPPDATA%` / `%APPDATA%`. macOS: both are
/// `~/Library/Application Support`, the app's own folder there.
#[cfg(all(not(feature = "testbuild"), not(feature = "sp")))]
pub const FOLDER: &str = "LinkoArts-Launcher";
/// The SP edition's own: its build, mods and settings are apart from the RP/MP launcher's.
#[cfg(all(not(feature = "testbuild"), feature = "sp"))]
pub const FOLDER: &str = "LinkoArts-Launcher-SP";
/// A test launcher keeps everything apart from the player's own launcher.
#[cfg(feature = "testbuild")]
pub const FOLDER: &str = "LinkoArts-Launcher-Test";
/// Earlier names of this launcher, whose folders would be carried over. It has none.
pub const LEGACY_FOLDERS: &[&str] = &[];

/// The data folder (the build, pictures): `%LOCALAPPDATA%` on Windows, the
/// platform's own data folder elsewhere.
pub fn local_base() -> std::path::PathBuf {
    #[cfg(windows)]
    {
        std::env::var_os("LOCALAPPDATA")
            .map(Into::into)
            .unwrap_or_else(data_base)
    }
    #[cfg(not(windows))]
    {
        data_base()
    }
}

/// The settings folder: `%APPDATA%` on Windows, the platform's own data
/// folder elsewhere.
pub fn roaming_base() -> std::path::PathBuf {
    #[cfg(windows)]
    {
        std::env::var_os("APPDATA")
            .map(Into::into)
            .unwrap_or_else(data_base)
    }
    #[cfg(not(windows))]
    {
        data_base()
    }
}

/// `~/Library/Application Support` on macOS, `$XDG_DATA_HOME` (else
/// `~/.local/share`) elsewhere.
fn data_base() -> std::path::PathBuf {
    let home = std::env::var_os("HOME").map(std::path::PathBuf::from);
    if cfg!(target_os = "macos") {
        return home
            .map(|h| h.join("Library").join("Application Support"))
            .unwrap_or_else(|| ".".into());
    }
    std::env::var_os("XDG_DATA_HOME")
        .map(Into::into)
        .or_else(|| home.map(|h| h.join(".local").join("share")))
        .unwrap_or_else(|| ".".into())
}

/// What the launcher calls itself to web servers.
pub const USER_AGENT: &str = concat!("LinkoArts-Launcher/", env!("CARGO_PKG_VERSION"));

/// Where each edition says where its program is, for the other to open it: the builds' shared
/// folder (`%LOCALAPPDATA%\VIctory\linkoarts-editions.json`).
fn editions_file() -> std::path::PathBuf {
    local_base().join("VIctory").join("linkoarts-editions.json")
}

/// This edition's key in that file.
pub fn edition() -> &'static str {
    if SP {
        "sp"
    } else {
        "mp"
    }
}

/// Notes this program's place for the other edition (at every start; a test launcher does not).
pub fn note_edition() {
    if cfg!(feature = "testbuild") {
        return;
    }
    let Ok(exe) = std::env::current_exe() else {
        return;
    };
    let file = editions_file();
    let mut all: std::collections::BTreeMap<String, String> = std::fs::read_to_string(&file)
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .unwrap_or_default();
    let here = exe.display().to_string();
    if all.get(edition()) == Some(&here) {
        return;
    }
    all.insert(edition().to_owned(), here);
    if let Some(folder) = file.parent() {
        let _ = std::fs::create_dir_all(folder);
    }
    let _ = std::fs::write(
        &file,
        serde_json::to_string_pretty(&all).unwrap_or_default(),
    );
}

/// The other edition's program, when it was started on this PC and is still there.
pub fn other_edition() -> Option<std::path::PathBuf> {
    let all: std::collections::BTreeMap<String, String> =
        serde_json::from_str(&std::fs::read_to_string(editions_file()).ok()?).ok()?;
    let other = if SP { "mp" } else { "sp" };
    all.get(other)
        .map(std::path::PathBuf::from)
        .filter(|exe| exe.is_file())
}

/// The page with the other edition's download: the launcher's releases.
pub const RELEASES_PAGE: &str = "https://github.com/linkoovosh/LinkoArts-build/releases";

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_settings_and_projects_folders_are_under_one_data_folder() {
        if cfg!(windows) {
            return;
        }
        // On macOS the roaming and local folders are the same Application
        // Support folder, so settings and projects never split apart.
        assert_eq!(local_base(), roaming_base());
        if cfg!(target_os = "macos") {
            assert!(local_base().ends_with("Library/Application Support"));
        }
    }

    #[test]
    fn the_release_asset_matches_the_system() {
        if cfg!(windows) {
            // Each edition updates from its own file of its own series of releases.
            let name = if SP {
                "LinkoArts-Launcher-SP.exe"
            } else {
                "LinkoArts-Launcher.exe"
            };
            assert_eq!(RELEASE_ASSET, name);
            assert_eq!(
                RELEASE_TAG_PREFIX,
                if SP { "launcher-sp-" } else { "launcher-" }
            );
            assert_eq!(FOLDER.ends_with("-SP"), SP);
        }
        if cfg!(target_os = "macos") {
            assert!(RELEASE_ASSET.ends_with(".app.tar.gz"));
        }
    }

    #[test]
    fn the_launcher_lives_on_a_branch_of_the_builds_repository() {
        assert_eq!(
            SOURCE_URL,
            format!("https://github.com/{REPOSITORY}/tree/{SOURCE_BRANCH}")
        );
        assert_eq!(REPOSITORY, crate::launcher::linko::REPO);
        assert_eq!(
            SITE,
            format!("https://github.com/{}", crate::launcher::linko::REPO)
        );
    }
}
