//! VIctory-NVIDIA (`trustno1-coder/VIctory-NVIDIA`), which the launcher listed beside LinkoArts
//! build until 0.8.6 to compare the two: taken out of the launcher (the owner's word of 14 Dec
//! 2026), and what it had put on a player's PC removed once, at the first start of a launcher
//! without it.
//!
//! Only what was its alone goes, by the launcher's own paths for a project (`repo_dir`,
//! `target_dir`, `previous_dir`, `project_state`, `project_cache`, the job logs and the patches
//! saved before an update, each under its folder name `trustno1-coder_VIctory-NVIDIA`), and its
//! entries in the player's settings. LinkoArts build's shader cache
//! (`%LOCALAPPDATA%\VIctory\cache-victory-nvidia-b2`, `linko::cache_dir`) and saves
//! (`data-coolfox`, `linko::data_dir`) are other paths and are never touched, nor a saves folder
//! the player chose for every build. A folder that cannot be removed yet (a program of it still
//! running) is tried again at the next start: the mark that it is done is written only when all
//! is gone.

use std::path::{Path, PathBuf};

use super::{project_key, slug, Saved};

/// The project taken out.
pub(crate) const REPO: &str = "trustno1-coder/VIctory-NVIDIA";

/// The mark in the launcher's folder that the removal was done.
const MARK: &str = "victory-nvidia-removed.txt";

/// The folders that were its alone: under the launcher's folder `ws` (sources, build, previous
/// build, its own data with its saves and the launcher's notes) and the caches' folder `caches`
/// (its shader cache).
fn folders(ws: &Path, caches: &Path) -> Vec<PathBuf> {
    let name = slug(REPO);
    let mut list: Vec<PathBuf> = ["repos", "target", "previous", "data"]
        .iter()
        .map(|part| ws.join(part).join(&name))
        .collect();
    list.push(caches.join(&name));
    list
}

/// Its files: its job logs, and the patches the launcher saved from its folder before an update.
fn files(ws: &Path) -> Vec<PathBuf> {
    let name = slug(REPO);
    let mut list = vec![
        ws.join("logs").join(format!("{name}.log")),
        ws.join("logs").join("play").join(format!("{name}.log")),
    ];
    if let Ok(entries) = std::fs::read_dir(ws.join("patches")) {
        for entry in entries.flatten() {
            if entry.file_name().to_string_lossy().starts_with(&name) && entry.path().is_file() {
                list.push(entry.path());
            }
        }
    }
    list
}

/// Its entries in the player's settings taken out: a link to it, the install kept for the list,
/// its branch, a put-off update, its launch settings, the presets' mention of it, its play time,
/// the trust given to it, and the selection when it was selected. What was taken, for the log.
pub(crate) fn forget(saved: &mut Saved) -> usize {
    let key = project_key(REPO);
    let is = |repo: &str| project_key(repo) == key;
    let before = saved.custom.len()
        + saved.kept.len()
        + saved.branches.len()
        + saved.later.len()
        + saved.project_launch.len()
        + saved.trusted.len();
    saved.custom.retain(|p| !is(&p.repo));
    saved.kept.retain(|p| !is(&p.repo));
    saved.branches.retain(|(repo, _)| !is(repo));
    saved.later.retain(|(repo, _)| !is(repo));
    saved.project_launch.retain(|repo, _| !is(repo));
    saved.trusted.retain(|repo| !is(repo));
    let mut taken = before
        - (saved.custom.len()
            + saved.kept.len()
            + saved.branches.len()
            + saved.later.len()
            + saved.project_launch.len()
            + saved.trusted.len());
    for preset in &mut saved.launch_presets {
        let had = preset.projects.len();
        preset.projects.retain(|repo| !is(repo));
        taken += had - preset.projects.len();
    }
    if saved.play_stats.forget(&key) {
        taken += 1;
    }
    if saved.selected.as_deref().is_some_and(is) {
        saved.selected = None;
        taken += 1;
    }
    taken
}

/// Whether the removal is still to be done in the launcher's folder `ws`.
pub(crate) fn due(ws: &Path) -> bool {
    !ws.join(MARK).exists()
}

/// Removes its folders and files (`remove` deletes a folder, as uninstall does: read-only files
/// and programs still running from it too) and, when all are gone, writes the mark. What was
/// done, for the log.
pub(crate) fn remove(
    ws: &Path,
    caches: &Path,
    remove: &dyn Fn(&Path) -> Result<(), String>,
) -> Vec<String> {
    let mut notes = Vec::new();
    let mut left = false;
    for dir in folders(ws, caches) {
        if !dir.exists() {
            continue;
        }
        match remove(&dir) {
            Ok(()) => notes.push(format!("VIctory-NVIDIA removed: {}", dir.display())),
            Err(error) => {
                left = true;
                notes.push(format!(
                    "VIctory-NVIDIA: {error}; tried again at the next start"
                ));
            }
        }
    }
    for file in files(ws) {
        if file.is_file() {
            match std::fs::remove_file(&file) {
                Ok(()) => notes.push(format!("VIctory-NVIDIA removed: {}", file.display())),
                Err(error) => {
                    left = true;
                    notes.push(format!(
                        "VIctory-NVIDIA: {} not removed: {error}",
                        file.display()
                    ));
                }
            }
        }
    }
    if !left {
        let _ = std::fs::create_dir_all(ws);
        let _ = std::fs::write(
            ws.join(MARK),
            "VIctory-NVIDIA was taken out of LinkoArts Launcher (0.8.7); what it had installed here was removed.\n",
        );
    }
    notes
}

#[cfg(test)]
mod tests {
    use super::*;

    fn file(path: &Path) {
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(path, b"x").unwrap();
    }

    fn remove_dir(dir: &Path) -> Result<(), String> {
        std::fs::remove_dir_all(dir).map_err(|e| e.to_string())
    }

    #[test]
    fn its_own_folders_and_files_go_and_the_shared_cache_and_saves_stay() {
        let root = std::env::temp_dir().join(format!("linko-removed-base-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let ws = root.join("LinkoArts-Launcher");
        let caches = ws.join("cache");
        let own = "trustno1-coder_VIctory-NVIDIA";
        for part in ["repos", "target", "previous", "data"] {
            file(&ws.join(part).join(own).join("a").join("b.txt"));
        }
        file(&caches.join(own).join("pipelines").join("p.bin"));
        file(&ws.join("logs").join(format!("{own}.log")));
        file(&ws.join("logs").join("play").join(format!("{own}.log")));
        file(&ws.join("patches").join(format!("{own}-20261214.patch")));
        // LinkoArts build's and another project's, and the shared cache and saves beside the
        // launcher's folder (%LOCALAPPDATA%\VIctory).
        let keep = [
            ws.join("repos")
                .join("linkoovosh_LinkoArts-build")
                .join("package")
                .join("x"),
            ws.join("data")
                .join("linkoovosh_LinkoArts-build")
                .join("last-run.txt"),
            ws.join("repos").join("skuza-oss_vodka").join("x"),
            caches.join("skuza-oss_vodka").join("x"),
            ws.join("logs").join("linkoovosh_LinkoArts-build.log"),
            ws.join("patches").join("skuza-oss_vodka-1.patch"),
            root.join("VIctory")
                .join("cache-victory-nvidia-b2")
                .join("shaders.bin"),
            root.join("VIctory")
                .join("data-coolfox")
                .join("7952987A")
                .join("saves")
                .join("s"),
        ];
        for path in &keep {
            file(path);
        }
        assert!(due(&ws));
        let notes = remove(&ws, &caches, &remove_dir);
        assert_eq!(notes.len(), 8, "{notes:#?}");
        for part in ["repos", "target", "previous", "data"] {
            assert!(!ws.join(part).join(own).exists(), "{part}");
        }
        assert!(!caches.join(own).exists());
        assert!(!ws.join("logs").join(format!("{own}.log")).exists());
        assert!(!ws
            .join("patches")
            .join(format!("{own}-20261214.patch"))
            .exists());
        for path in &keep {
            assert!(path.is_file(), "{}", path.display());
        }
        // Done once: the next start does nothing.
        assert!(!due(&ws));
        std::fs::remove_dir_all(&root).unwrap();
    }

    #[test]
    fn its_entries_leave_the_settings_and_the_builds_stay() {
        let base = super::super::Project {
            repo: REPO.into(),
            ..super::super::test_project()
        };
        let other = super::super::Project {
            repo: "skuza-oss/vodka".into(),
            ..super::super::test_project()
        };
        let mut saved = Saved {
            custom: vec![base.clone(), other.clone()],
            kept: vec![base.clone()],
            branches: vec![
                ("trustno1-coder/victory-nvidia".into(), "main".into()),
                ("skuza-oss/vodka".into(), "dev".into()),
            ],
            later: vec![(REPO.into(), "abc".into())],
            trusted: vec![REPO.into(), "skuza-oss/vodka".into()],
            selected: Some(REPO.into()),
            ..Saved::default()
        };
        saved
            .project_launch
            .insert(project_key(REPO), Default::default());
        saved.project_launch.insert(
            project_key("linkoovosh/LinkoArts-build"),
            Default::default(),
        );
        assert_eq!(forget(&mut saved), 7);
        assert_eq!(saved.custom.len(), 1);
        assert_eq!(saved.custom[0].repo, "skuza-oss/vodka");
        assert!(saved.kept.is_empty() && saved.later.is_empty());
        assert_eq!(
            saved.branches,
            [("skuza-oss/vodka".to_owned(), "dev".to_owned())]
        );
        assert_eq!(saved.trusted, ["skuza-oss/vodka"]);
        assert_eq!(saved.selected, None);
        assert_eq!(saved.project_launch.len(), 1);
        // Nothing of it left: a second start takes nothing.
        assert_eq!(forget(&mut saved), 0);
    }

    #[test]
    fn a_folder_still_in_use_is_tried_again_at_the_next_start() {
        let root = std::env::temp_dir().join(format!("linko-removed-busy-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let ws = root.join("ws");
        file(
            &ws.join("target")
                .join("trustno1-coder_VIctory-NVIDIA")
                .join("victory.exe"),
        );
        let busy = |_: &Path| Err("could not remove: in use".to_owned());
        let notes = remove(&ws, &ws.join("cache"), &busy);
        assert!(notes[0].contains("tried again"), "{notes:?}");
        assert!(due(&ws));
        // Then it goes, and only then is it marked done; after that nothing is left to do.
        remove(&ws, &ws.join("cache"), &remove_dir);
        assert!(!due(&ws));
        assert!(remove(&ws, &ws.join("cache"), &remove_dir).is_empty());
        std::fs::remove_dir_all(&root).unwrap();
    }
}
