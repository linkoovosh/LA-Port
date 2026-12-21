//! MGV's Russian voice-over, a mod the player buys and installs themself (the launcher neither
//! ships, downloads nor reads anything of it). Its installer puts the voices in `mgv_voice\` of
//! the game's folder (`voices.idx`, `voices.pak`, `voices_patch*.pak`); its plugin
//! (`mgv_voice.asi`) looks for that folder in a few places, among them
//! `%APPDATA%\MGV\gta6_voice.path`, a file holding the folder's path. VODKA's own launcher tells it
//! the game's folder; this one does not run where the plugin looks, so before a start it writes
//! that file when the game's folder has the voices (the owner's word of 21 Dec 2026).
//!
//! The file's format is the plugin's, read from it, not checked in the game yet: one line, the
//! full path of the `mgv_voice` folder, UTF-8 without a BOM and without a line break.

use std::path::{Path, PathBuf};

/// The voices' folder in the game's folder, when it has the voices' index.
fn voices_in(game_dir: &Path) -> Option<PathBuf> {
    let dir = game_dir.join("mgv_voice");
    dir.join("voices.idx").is_file().then_some(dir)
}

/// Whether `text` (the path file's) names a folder that has the voices' index.
fn names_voices(text: &str) -> bool {
    let path = text.trim().trim_start_matches('\u{feff}').trim_matches('"');
    !path.is_empty() && Path::new(path).join("voices.idx").is_file()
}

/// Whether the build has MGV's plugin: `mgv_voice.asi` in its `mods` or beside its program.
fn plugin_in(package: &Path) -> bool {
    ["mods", "runner"].iter().any(|place| {
        std::fs::read_dir(package.join(place))
            .map(|entries| {
                entries.flatten().any(|e| {
                    e.file_name()
                        .to_string_lossy()
                        .eq_ignore_ascii_case("mgv_voice.asi")
                })
            })
            .unwrap_or(false)
    })
}

/// Before a start: `%APPDATA%\MGV\gta6_voice.path` names the game's `mgv_voice` folder when it
/// has the voices and the file does not name a folder with them already. Lines for the start's
/// log; none when the game's folder has no MGV voices.
pub(crate) fn prepare(game_dir: &Path, package: &Path) -> Vec<String> {
    let appdata = std::env::var_os("APPDATA").map(PathBuf::from);
    prepare_with(game_dir, package, appdata.as_deref())
}

fn prepare_with(game_dir: &Path, package: &Path, appdata: Option<&Path>) -> Vec<String> {
    let Some(voices) = voices_in(game_dir) else {
        return Vec::new();
    };
    let mut notes = Vec::new();
    match appdata {
        None => notes.push(
            "MGV voice-over: found, but %APPDATA% is not set: its path was not written".into(),
        ),
        Some(appdata) => {
            let file = appdata.join("MGV").join("gta6_voice.path");
            let kept = std::fs::read_to_string(&file).ok();
            if kept.as_deref().is_some_and(names_voices) {
                notes.push(format!(
                    "MGV voice-over found — on ({} already names {})",
                    file.display(),
                    kept.unwrap_or_default().trim()
                ));
            } else {
                let written = std::fs::create_dir_all(appdata.join("MGV"))
                    .and_then(|()| std::fs::write(&file, voices.display().to_string()));
                notes.push(match written {
                    Ok(()) => format!(
                        "MGV voice-over found — on ({} now names {})",
                        file.display(),
                        voices.display()
                    ),
                    Err(error) => format!(
                        "MGV voice-over found, but {} could not be written: {error}",
                        file.display()
                    ),
                });
            }
        }
    }
    if !plugin_in(package) {
        notes.push(
            "MGV voice-over: the build has no mgv_voice.asi: put it in the build's mods folder (from your MGV purchase) to hear it"
                .into(),
        );
    }
    notes
}

#[cfg(test)]
mod tests {
    use super::*;

    fn temp(name: &str) -> PathBuf {
        let dir = std::env::temp_dir().join(format!("linkoarts-mgv-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    #[test]
    fn the_voices_folder_of_the_game_is_named_for_mgv_once() {
        let root = temp("write");
        let (game, package, appdata) = (root.join("Game"), root.join("pkg"), root.join("AppData"));
        // No voices: nothing written, nothing said.
        std::fs::create_dir_all(&game).unwrap();
        assert!(prepare_with(&game, &package, Some(&appdata)).is_empty());
        assert!(!appdata.join("MGV").exists());
        // Voices, no plugin: the path written (one line, no BOM, no line break), and a hint.
        std::fs::create_dir_all(game.join("mgv_voice")).unwrap();
        std::fs::write(game.join("mgv_voice").join("voices.idx"), b"x").unwrap();
        let notes = prepare_with(&game, &package, Some(&appdata));
        let file = appdata.join("MGV").join("gta6_voice.path");
        let bytes = std::fs::read(&file).unwrap();
        assert_eq!(
            bytes,
            game.join("mgv_voice").display().to_string().as_bytes()
        );
        assert!(notes[0].contains("found — on"), "{notes:?}");
        assert!(
            notes.iter().any(|n| n.contains("no mgv_voice.asi")),
            "{notes:?}"
        );
        // With the plugin in the build's mods: no hint.
        std::fs::create_dir_all(package.join("mods")).unwrap();
        std::fs::write(package.join("mods").join("MGV_Voice.asi"), b"x").unwrap();
        let notes = prepare_with(&game, &package, Some(&appdata));
        assert_eq!(notes.len(), 1, "{notes:?}");
        assert!(notes[0].contains("already names"));
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn a_path_the_player_set_to_other_voices_stays() {
        let root = temp("keep");
        let (game, appdata) = (root.join("Game"), root.join("AppData"));
        let other = root.join("Elsewhere").join("mgv_voice");
        for dir in [game.join("mgv_voice"), other.clone()] {
            std::fs::create_dir_all(&dir).unwrap();
            std::fs::write(dir.join("voices.idx"), b"x").unwrap();
        }
        let file = appdata.join("MGV").join("gta6_voice.path");
        std::fs::create_dir_all(file.parent().unwrap()).unwrap();
        std::fs::write(&file, format!("{}\r\n", other.display())).unwrap();
        prepare_with(&game, &root, Some(&appdata));
        assert_eq!(
            std::fs::read_to_string(&file).unwrap(),
            format!("{}\r\n", other.display())
        );
        // A path that no longer has the voices is written over.
        std::fs::remove_file(other.join("voices.idx")).unwrap();
        prepare_with(&game, &root, Some(&appdata));
        assert_eq!(
            std::fs::read_to_string(&file).unwrap(),
            game.join("mgv_voice").display().to_string()
        );
        let _ = std::fs::remove_dir_all(&root);
    }
}
