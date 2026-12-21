//! MGV's Russian voice-over, a mod the player buys and installs themself (the launcher neither
//! ships, downloads, copies nor reads anything of it). MGV 1.21's installer puts it in
//! `mgv_voice\` of the game's folder (`voices.idx`, `voices.pak`, `voices_patch_00N.pak`,
//! `tv_patch_001.pak`, `mgv_voice.asi`), and its tool writes `%LOCALAPPDATA%\MGV\gta6_voice.path`
//! (the full path of that folder) and puts the plugin in the mods folders of the builds it knows;
//! LinkoArts' is not among them. So before a start, when the game's folder has the voices, this
//! launcher writes that path file itself where it is missing or names no voices: in
//! `%LOCALAPPDATA%\MGV`, as MGV's tool does (checked on the owner's install, 21 Dec 2026), and in
//! `%APPDATA%\MGV`, where the plugin also looks; and, when the player has put the plugin in the
//! build, `mgv_game_dir.cfg` and `gta6_voice.path` beside it, as MGV's tool does for the builds it
//! knows. The plugin it leaves to the player: the start's log asks them to copy `mgv_voice.asi`
//! into the build's mods folder when it is not there.
//!
//! The file: one line, the full path of the `mgv_voice` folder, UTF-8 without a BOM and without a
//! line break.

use std::path::{Path, PathBuf};

/// The voices' folder in the game's folder, when it has the voices' index.
fn voices_in(game_dir: &Path) -> Option<PathBuf> {
    let dir = game_dir.join("mgv_voice");
    dir.join("voices.idx").is_file().then_some(dir)
}

/// Whether `text` (a path file's) names a folder that has the voices' index.
fn names_voices(text: &str) -> bool {
    let path = text.trim().trim_start_matches('\u{feff}').trim_matches('"');
    !path.is_empty() && Path::new(path).join("voices.idx").is_file()
}

/// Whether `dir` has MGV's plugin (`mgv_voice.asi`, any case).
fn has_plugin(dir: &Path) -> bool {
    std::fs::read_dir(dir)
        .map(|entries| {
            entries.flatten().any(|e| {
                e.file_name()
                    .to_string_lossy()
                    .eq_ignore_ascii_case("mgv_voice.asi")
            })
        })
        .unwrap_or(false)
}

/// Before a start: MGV's path file names the game's `mgv_voice` folder, in `%LOCALAPPDATA%\MGV`
/// and `%APPDATA%\MGV`, where it is missing or names no voices. Lines for the start's log; none
/// when the game's folder has no MGV voices.
pub(crate) fn prepare(game_dir: &Path, package: &Path) -> Vec<String> {
    let homes: Vec<PathBuf> = ["LOCALAPPDATA", "APPDATA"]
        .iter()
        .filter_map(|name| std::env::var_os(name).map(PathBuf::from))
        .collect();
    prepare_with(game_dir, package, &homes)
}

/// `file` names `voices` when it is missing or names no voices; a line for the start's log.
fn name_voices(file: &Path, voices: &Path) -> String {
    let kept = std::fs::read_to_string(file).ok();
    if kept.as_deref().is_some_and(names_voices) {
        return format!(
            "MGV voice-over found — on ({} names {})",
            file.display(),
            kept.unwrap_or_default().trim()
        );
    }
    let written = file
        .parent()
        .map_or(Ok(()), std::fs::create_dir_all)
        .and_then(|()| std::fs::write(file, voices.display().to_string()));
    match written {
        Ok(()) => format!(
            "MGV voice-over found — on ({} now names {})",
            file.display(),
            voices.display()
        ),
        Err(error) => format!(
            "MGV voice-over found, but {} could not be written: {error}",
            file.display()
        ),
    }
}

fn prepare_with(game_dir: &Path, package: &Path, homes: &[PathBuf]) -> Vec<String> {
    let Some(voices) = voices_in(game_dir) else {
        return Vec::new();
    };
    let mut notes: Vec<String> = homes
        .iter()
        .map(|home| name_voices(&home.join("MGV").join("gta6_voice.path"), &voices))
        .collect();
    // Beside the plugin in the build, as MGV's tool puts them beside it in the builds it knows
    // (vodka\mods on the owner's PC): mgv_game_dir.cfg and gta6_voice.path, both the voices' path.
    let with_plugin: Vec<PathBuf> = ["mods", "runner"]
        .iter()
        .map(|place| package.join(place))
        .filter(|dir| has_plugin(dir))
        .collect();
    for dir in &with_plugin {
        for name in ["mgv_game_dir.cfg", "gta6_voice.path"] {
            notes.push(name_voices(&dir.join(name), &voices));
        }
    }
    if with_plugin.is_empty() {
        notes.push(if has_plugin(&voices) {
            format!(
                "MGV voice-over: copy mgv_voice.asi from {} into the build's mods folder ({}) to hear it",
                voices.display(),
                package.join("mods").display()
            )
        } else {
            format!(
                "MGV voice-over: the build has no mgv_voice.asi: put it (from your MGV purchase) in the build's mods folder ({}) to hear it",
                package.join("mods").display()
            )
        });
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
    fn the_voices_folder_of_the_game_is_named_for_mgv_in_both_places() {
        let root = temp("write");
        let (game, package) = (root.join("Game"), root.join("pkg"));
        let homes = [root.join("Local"), root.join("Roaming")];
        // No voices: nothing written, nothing said.
        std::fs::create_dir_all(&game).unwrap();
        assert!(prepare_with(&game, &package, &homes).is_empty());
        assert!(!homes[0].join("MGV").exists());
        // Voices (and MGV's plugin beside them), none in the build: both path files written (one
        // line, no BOM, no line break), and the player asked to copy the plugin.
        let voices = game.join("mgv_voice");
        std::fs::create_dir_all(&voices).unwrap();
        std::fs::write(voices.join("voices.idx"), b"x").unwrap();
        std::fs::write(voices.join("mgv_voice.asi"), b"x").unwrap();
        let notes = prepare_with(&game, &package, &homes);
        for home in &homes {
            let bytes = std::fs::read(home.join("MGV").join("gta6_voice.path")).unwrap();
            assert_eq!(bytes, voices.display().to_string().as_bytes());
        }
        assert!(notes[0].contains("now names"), "{notes:?}");
        assert!(
            notes.iter().any(|n| n.contains("copy mgv_voice.asi from")),
            "{notes:?}"
        );
        // The plugin in the build's mods: no hint; mgv_game_dir.cfg and gta6_voice.path beside it
        // (as MGV's tool puts them: the voices' path, no line break); the others stand.
        std::fs::create_dir_all(package.join("mods")).unwrap();
        std::fs::write(package.join("mods").join("MGV_Voice.asi"), b"x").unwrap();
        let notes = prepare_with(&game, &package, &homes);
        assert_eq!(notes.len(), 4, "{notes:?}");
        assert!(!notes.iter().any(|n| n.contains("copy mgv_voice.asi")));
        for name in ["mgv_game_dir.cfg", "gta6_voice.path"] {
            let bytes = std::fs::read(package.join("mods").join(name)).unwrap();
            assert_eq!(bytes, voices.display().to_string().as_bytes(), "{name}");
        }
        assert_eq!(notes.iter().filter(|n| n.contains("now names")).count(), 2);
        // Nothing beside runner\, which has no plugin.
        assert!(!package.join("runner").join("mgv_game_dir.cfg").exists());
        let _ = std::fs::remove_dir_all(&root);
    }

    #[test]
    fn a_path_that_names_other_voices_stays_and_a_dead_one_is_written_over() {
        let root = temp("keep");
        let (game, home) = (root.join("Game"), root.join("Local"));
        let other = root.join("Elsewhere").join("mgv_voice");
        for dir in [game.join("mgv_voice"), other.clone()] {
            std::fs::create_dir_all(&dir).unwrap();
            std::fs::write(dir.join("voices.idx"), b"x").unwrap();
        }
        let file = home.join("MGV").join("gta6_voice.path");
        std::fs::create_dir_all(file.parent().unwrap()).unwrap();
        std::fs::write(&file, format!("{}\r\n", other.display())).unwrap();
        prepare_with(&game, &root, std::slice::from_ref(&home));
        assert_eq!(
            std::fs::read_to_string(&file).unwrap(),
            format!("{}\r\n", other.display())
        );
        std::fs::remove_file(other.join("voices.idx")).unwrap();
        prepare_with(&game, &root, std::slice::from_ref(&home));
        assert_eq!(
            std::fs::read_to_string(&file).unwrap(),
            game.join("mgv_voice").display().to_string()
        );
        let _ = std::fs::remove_dir_all(&root);
    }
}
