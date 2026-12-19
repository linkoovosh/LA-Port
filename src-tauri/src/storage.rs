//! How much disk the launcher's projects use, read from the workspace folders.
//! Only reads here; clearing is done by the launcher, inside the workspace.

use serde::Serialize;
use std::path::Path;

/// The bytes one project uses in each of its folders under the workspace.
#[derive(Serialize, Clone, Debug, PartialEq)]
pub(crate) struct ProjectUse {
    pub(crate) slug: String,
    /// The repo the project was added from; the slug until the launcher fills it in.
    pub(crate) repo: String,
    /// The name shown to the player; the slug until the launcher fills it in.
    pub(crate) label: String,
    /// `repos\<slug>`: the downloaded sources.
    pub(crate) sources: u64,
    /// `target\<slug>`: the build output.
    pub(crate) builds: u64,
    /// `previous\<slug>`: the build kept for rollback.
    pub(crate) previous: u64,
    /// `cache\<slug>`, or `<shader cache folder>\<slug>`: the shader cache.
    pub(crate) cache: u64,
    /// `data\<slug>`: saves and profiles. Never cleared.
    pub(crate) saves: u64,
}

/// What the Storage section shows.
#[derive(Serialize, Clone, Debug, PartialEq)]
pub(crate) struct StorageView {
    /// Everything under the workspace.
    pub(crate) total_bytes: u64,
    /// What is in the workspace but not in any project's folders (checkpoints, logs, ...).
    pub(crate) other_bytes: u64,
    /// Free space on the drive, when it could be read.
    pub(crate) free_bytes: Option<u64>,
    pub(crate) projects: Vec<ProjectUse>,
    /// The graphics drivers' own shader caches ([`driver_cache_dirs`]), outside the launcher:
    /// every shader build of the game adds to them (43 GB on the developer's PC on 12 Dec 2026),
    /// and the launcher's Clear shader cache does not touch them.
    pub(crate) driver_cache_bytes: u64,
    /// Of the drivers' caches, what was not written for [`STALE_DAYS`] days: cleared without
    /// any shader of the build played now being built again.
    pub(crate) stale_driver_bytes: u64,
    /// The shader caches of builds no longer played: their size and names.
    pub(crate) stale_builds_bytes: u64,
    pub(crate) stale_builds: Vec<String>,
    /// Whether the launcher offers to clear the old caches by itself (it never clears unasked).
    pub(crate) autoclean: bool,
    /// Windows' page file on the system drive, when it could be read: one Windows sizes itself
    /// grows by tens of GB while the game builds its shaders (players' reports of 12 Dec 2026).
    pub(crate) page_file_bytes: Option<u64>,
}

/// The graphics drivers' shader caches: NVIDIA's, AMD's, and Direct3D's own.
pub(crate) fn driver_cache_dirs() -> Vec<std::path::PathBuf> {
    let Some(local) = std::env::var_os("LOCALAPPDATA").map(std::path::PathBuf::from) else {
        return Vec::new();
    };
    [
        "NVIDIA\\DXCache",
        "AMD\\DxCache",
        "AMD\\DxcCache",
        "D3DSCache",
    ]
    .iter()
    .map(|dir| local.join(dir))
    .collect()
}

/// Deletes what the drivers' shader caches hold, file by file; a file in use (the game or the
/// driver has it open) is left. Returns the bytes freed.
pub(crate) fn clear_driver_caches() -> u64 {
    let mut freed = 0u64;
    for root in driver_cache_dirs() {
        let mut stack = vec![root];
        while let Some(dir) = stack.pop() {
            let Ok(entries) = std::fs::read_dir(&dir) else {
                continue;
            };
            for entry in entries.flatten() {
                let Ok(kind) = entry.file_type() else {
                    continue;
                };
                if kind.is_symlink() {
                    continue;
                }
                if kind.is_dir() {
                    stack.push(entry.path());
                } else {
                    let size = entry.metadata().map(|m| m.len()).unwrap_or(0);
                    if std::fs::remove_file(entry.path()).is_ok() {
                        freed += size;
                    }
                }
            }
        }
    }
    freed
}

/// Files or folders to delete, each with its size.
pub(crate) type Sized = Vec<(std::path::PathBuf, u64)>;

/// How old a cache is before it is "old": not written for two weeks. A build's own caches are
/// written at every start of the game, so nothing of the build that is played is that old.
pub(crate) const STALE_DAYS: u64 = 14;

/// When a cache folder was last written: the newest time of the folder and two levels of folders
/// below it (a file added to a folder moves the folder's own time). None when it is not there.
pub(crate) fn last_written(dir: &Path) -> Option<std::time::SystemTime> {
    let mut newest = None;
    let mut look = vec![(dir.to_path_buf(), 0u8)];
    while let Some((dir, depth)) = look.pop() {
        if let Ok(t) = std::fs::metadata(&dir).and_then(|m| m.modified()) {
            newest = newest.max(Some(t));
        }
        if depth < 2 {
            for e in std::fs::read_dir(&dir).into_iter().flatten().flatten() {
                if e.file_type().is_ok_and(|k| k.is_dir()) {
                    look.push((e.path(), depth + 1));
                }
            }
        }
    }
    newest
}

/// What counts as old at `now`: not written for [`STALE_DAYS`] days, and, so that nothing of the
/// build that is played is ever taken, written more than a day before that build's own cache was
/// last written (`played`: the last time the game ran). A player back after a month keeps the
/// driver's files of that last day of play, and no shader is built again.
pub(crate) fn stale_cutoff(
    now: std::time::SystemTime,
    played: Option<std::time::SystemTime>,
) -> std::time::SystemTime {
    let day = std::time::Duration::from_secs(86_400);
    let by_age = now - day * STALE_DAYS as u32;
    match played {
        Some(played) => by_age.min(played - day),
        None => by_age,
    }
}

/// Old files of the drivers' shader caches in `roots`: a file right in a cache's folder not
/// written since `cutoff` (NVIDIA's `DXCache` keeps one heap file of 256 MB to 8 GB for every
/// program and never takes one away: on the owner's PC, 19 Dec 2026, 51.6 GB, 37 GB of it not
/// written for two weeks, the heaps of builds and games long replaced), and every file of a
/// program's own folder (`D3DSCache\<program>`) none of whose files was written since. The
/// caches of what is played now are left, so no shader is built again.
pub(crate) fn stale_driver_files(
    roots: &[std::path::PathBuf],
    cutoff: std::time::SystemTime,
) -> Vec<(std::path::PathBuf, u64)> {
    let written = |m: &std::fs::Metadata| m.modified().unwrap_or(std::time::SystemTime::now());
    let mut out = Vec::new();
    for root in roots {
        for entry in std::fs::read_dir(root).into_iter().flatten().flatten() {
            let Ok(kind) = entry.file_type() else {
                continue;
            };
            if kind.is_symlink() {
                continue;
            }
            if kind.is_file() {
                if let Ok(m) = entry.metadata() {
                    if written(&m) < cutoff {
                        out.push((entry.path(), m.len()));
                    }
                }
                continue;
            }
            // A program's folder: old only when everything in it is.
            let mut files = Vec::new();
            let mut fresh = false;
            let mut stack = vec![entry.path()];
            while let Some(dir) = stack.pop() {
                for e in std::fs::read_dir(&dir).into_iter().flatten().flatten() {
                    match (e.file_type(), e.metadata()) {
                        (Ok(k), _) if k.is_dir() => stack.push(e.path()),
                        (Ok(k), Ok(m)) if k.is_file() => {
                            fresh |= written(&m) >= cutoff;
                            files.push((e.path(), m.len()));
                        }
                        _ => {}
                    }
                }
            }
            if !fresh {
                out.extend(files);
            }
        }
    }
    out
}

/// The shader caches of builds no longer played in `bases` (each a folder that holds the builds'
/// cache folders): a folder named as LinkoArts build names its caches (`cache-larp-...`,
/// `cache-victory-nvidia...`; every build with other shaders has a cache of its own name) that is
/// not `current` and where nothing was written since `cutoff`, with its size. Caches of other
/// programs in the same folder are not the launcher's to clear.
pub(crate) fn stale_build_caches(
    bases: &[std::path::PathBuf],
    current: &Path,
    cutoff: std::time::SystemTime,
) -> Vec<(std::path::PathBuf, u64)> {
    let mut out: Vec<(std::path::PathBuf, u64)> = Vec::new();
    for base in bases {
        for entry in std::fs::read_dir(base).into_iter().flatten().flatten() {
            let path = entry.path();
            let name = entry.file_name().to_string_lossy().to_ascii_lowercase();
            let ours = name.starts_with("cache-larp-") || name.starts_with("cache-victory-nvidia");
            if !ours || !path.is_dir() || path == current || out.iter().any(|(p, _)| *p == path) {
                continue;
            }
            if last_written(&path).is_some_and(|newest| newest < cutoff) {
                let size = dir_size(&path);
                out.push((path, size));
            }
        }
    }
    out
}

/// Deletes old driver cache files and old builds' caches (the two lists above); what is in use is
/// left. Returns the bytes freed.
pub(crate) fn clear_stale(
    driver: &[(std::path::PathBuf, u64)],
    builds: &[(std::path::PathBuf, u64)],
) -> u64 {
    let mut freed = 0;
    for (file, size) in driver {
        if std::fs::remove_file(file).is_ok() {
            freed += size;
            // A program's folder left empty goes too.
            if let Some(dir) = file.parent() {
                let _ = std::fs::remove_dir(dir);
            }
        }
    }
    for (dir, size) in builds {
        if std::fs::remove_dir_all(dir).is_ok() {
            freed += size;
        }
    }
    freed
}

/// The size of the page file on the system drive (`pagefile.sys`), when Windows lets it be read.
pub(crate) fn page_file_bytes() -> Option<u64> {
    if !cfg!(windows) {
        return None;
    }
    let drive = std::env::var("SystemDrive").unwrap_or_else(|_| "C:".to_owned());
    std::fs::metadata(format!("{drive}\\pagefile.sys"))
        .ok()
        .map(|m| m.len())
        .filter(|len| *len > 0)
}

/// Total size of the files under `path`, recursively. Symlinks are skipped and
/// anything unreadable counts as zero, so a folder in use never stops the scan.
pub(crate) fn dir_size(path: &Path) -> u64 {
    let mut total = 0u64;
    let mut stack = vec![path.to_path_buf()];
    while let Some(dir) = stack.pop() {
        let Ok(entries) = std::fs::read_dir(&dir) else {
            continue;
        };
        for entry in entries.flatten() {
            let Ok(kind) = entry.file_type() else {
                continue;
            };
            if kind.is_symlink() {
                continue;
            }
            if kind.is_dir() {
                stack.push(entry.path());
            } else if let Ok(meta) = entry.metadata() {
                total += meta.len();
            }
        }
    }
    total
}

/// Sizes every project in `slugs` and the workspace as a whole. `cache_root` is where the
/// shader caches are (`<workspace>\cache` unless the player chose another folder); one
/// outside the workspace is added to the total.
/// `free_bytes` is left empty; the launcher fills it from the drive.
pub(crate) fn scan(workspace: &Path, cache_root: &Path, slugs: &[String]) -> StorageView {
    let outside_cache = !cache_root.starts_with(workspace);
    let mut total_bytes = dir_size(workspace);
    let mut projects_total = 0u64;
    let projects = slugs
        .iter()
        .map(|slug| {
            let folder = |name: &str| dir_size(&workspace.join(name).join(slug));
            let project = ProjectUse {
                slug: slug.clone(),
                repo: slug.clone(),
                label: slug.clone(),
                sources: folder("repos"),
                builds: folder("target"),
                previous: folder("previous"),
                cache: dir_size(&cache_root.join(slug)),
                saves: folder("data"),
            };
            projects_total +=
                project.sources + project.builds + project.previous + project.cache + project.saves;
            project
        })
        .collect::<Vec<_>>();
    if outside_cache {
        total_bytes += projects.iter().map(|p| p.cache).sum::<u64>();
    }
    StorageView {
        total_bytes,
        other_bytes: total_bytes.saturating_sub(projects_total),
        free_bytes: None,
        projects,
        driver_cache_bytes: 0,
        stale_driver_bytes: 0,
        stale_builds_bytes: 0,
        stale_builds: Vec::new(),
        autoclean: false,
        page_file_bytes: None,
    }
}

/// Whether `dir` may be deleted: it must be strictly inside `workspace` and not in `data`.
pub(crate) fn may_clear(workspace: &Path, dir: &Path) -> bool {
    dir.starts_with(workspace) && dir != workspace && !dir.starts_with(workspace.join("data"))
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A fresh folder under the system temp dir; never the real workspace.
    fn temp_root(name: &str) -> std::path::PathBuf {
        let nanos = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .map(|d| d.as_nanos())
            .unwrap_or(0);
        let dir = std::env::temp_dir().join(format!(
            "vilauncher-storage-{name}-{}-{nanos}",
            std::process::id()
        ));
        std::fs::create_dir_all(&dir).unwrap();
        dir
    }

    fn write(path: &Path, bytes: usize) {
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(path, vec![7u8; bytes]).unwrap();
    }

    #[test]
    fn dir_size_adds_up_nested_files() {
        let root = temp_root("size");
        write(&root.join("a.bin"), 10);
        write(&root.join("sub").join("b.bin"), 25);
        write(&root.join("sub").join("deeper").join("c.bin"), 7);
        assert_eq!(dir_size(&root), 42);
        assert_eq!(dir_size(&root.join("missing")), 0);
        let _ = std::fs::remove_dir_all(&root);
    }

    #[cfg(unix)]
    #[test]
    fn dir_size_skips_symlinks() {
        let root = temp_root("symlink");
        let outside = temp_root("symlink-target");
        write(&outside.join("big.bin"), 1000);
        write(&root.join("small.bin"), 5);
        std::os::unix::fs::symlink(&outside, root.join("link")).unwrap();
        assert_eq!(dir_size(&root), 5);
        let _ = std::fs::remove_dir_all(&root);
        let _ = std::fs::remove_dir_all(&outside);
    }

    #[test]
    fn scan_splits_projects_and_other() {
        let ws = temp_root("scan");
        write(&ws.join("repos").join("a_b").join("src.rs"), 100);
        write(&ws.join("target").join("a_b").join("victory.exe"), 200);
        write(&ws.join("cache").join("a_b").join("shaders.bin"), 30);
        write(&ws.join("data").join("a_b").join("save.json"), 4);
        write(&ws.join("previous").join("a_b").join("victory.exe"), 50);
        write(&ws.join("repos").join("other_c").join("x.rs"), 11);
        write(&ws.join("checkpoints").join("note.txt"), 9);

        let slugs = vec!["a_b".to_string(), "missing_proj".to_string()];
        let view = scan(&ws, &ws.join("cache"), &slugs);

        assert_eq!(view.total_bytes, 100 + 200 + 30 + 4 + 50 + 11 + 9);
        assert_eq!(view.other_bytes, 11 + 9);
        assert_eq!(view.free_bytes, None);
        assert_eq!(view.projects.len(), 2);
        let a = &view.projects[0];
        assert_eq!(a.slug, "a_b");
        assert_eq!(a.label, "a_b");
        assert_eq!(a.sources, 100);
        assert_eq!(a.builds, 200);
        assert_eq!(a.previous, 50);
        assert_eq!(a.cache, 30);
        assert_eq!(a.saves, 4);
        let missing = &view.projects[1];
        assert_eq!(
            missing.sources + missing.builds + missing.cache + missing.saves,
            0
        );
        let _ = std::fs::remove_dir_all(&ws);
    }

    #[test]
    fn may_clear_only_inside_workspace_and_never_data() {
        let ws = Path::new(if cfg!(windows) { "C:\\ws" } else { "/ws" });
        assert!(may_clear(ws, &ws.join("cache").join("a_b")));
        assert!(may_clear(ws, &ws.join("previous").join("a_b")));
        assert!(!may_clear(ws, ws));
        assert!(!may_clear(ws, &ws.join("data").join("a_b")));
        assert!(!may_clear(ws, &ws.join("data")));
        assert!(!may_clear(
            ws,
            &ws.parent().unwrap().join("ws2").join("cache")
        ));
    }
}

#[cfg(test)]
mod stale_tests {
    use super::*;
    use std::time::{Duration, SystemTime};

    fn old(path: &Path, days: u64) {
        let when = SystemTime::now() - Duration::from_secs(days * 86_400);
        let file = std::fs::OpenOptions::new().write(true).open(path).unwrap();
        file.set_modified(when).unwrap();
    }

    fn put(path: &Path, days: u64) {
        std::fs::create_dir_all(path.parent().unwrap()).unwrap();
        std::fs::write(path, vec![0u8; 10]).unwrap();
        old(path, days);
    }

    /// A player back after a month: the drivers' files of the last day of play are not old, so
    /// the shaders of the build that is played are never built again; what is older still is.
    #[test]
    fn the_last_day_of_play_is_never_old_however_long_ago() {
        let now = SystemTime::now();
        let day = Duration::from_secs(86_400);
        // Played yesterday: two weeks by age.
        assert_eq!(
            stale_cutoff(now, Some(now - day)),
            now - day * STALE_DAYS as u32
        );
        assert_eq!(stale_cutoff(now, None), now - day * STALE_DAYS as u32);
        // Played 30 days ago: files of that day (and the day before) stay.
        let cutoff = stale_cutoff(now, Some(now - day * 30));
        assert!(now - day * 30 >= cutoff, "written on the last day of play");
        assert!(
            now - day * 30 - Duration::from_secs(3600 * 20) >= cutoff,
            "written earlier that day"
        );
        assert!(now - day * 40 < cutoff, "of a build replaced long before");
    }

    #[test]
    fn only_caches_not_written_for_two_weeks_are_old_and_the_played_builds_stay() {
        let root = std::env::temp_dir().join(format!("stale-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&root);
        let cutoff = SystemTime::now() - Duration::from_secs(STALE_DAYS * 86_400);
        // NVIDIA's heaps: one of a build long replaced, one written yesterday.
        let nv = root.join("NVIDIA").join("DXCache");
        put(&nv.join("32e6a938old.nvph"), 40);
        put(&nv.join("0002a938now.nvph"), 1);
        // Direct3D's: a program's folder is old only when all of it is.
        let d3d = root.join("D3DSCache");
        put(&d3d.join("aaaa").join("x.dxcache"), 30);
        put(&d3d.join("aaaa").join("x.idx"), 30);
        put(&d3d.join("bbbb").join("y.dxcache"), 30);
        put(&d3d.join("bbbb").join("y.idx"), 2);
        let stale = stale_driver_files(&[nv.clone(), d3d.clone(), root.join("none")], cutoff);
        let mut names: Vec<String> = stale
            .iter()
            .map(|(p, _)| p.file_name().unwrap().to_string_lossy().into_owned())
            .collect();
        names.sort();
        assert_eq!(names, ["32e6a938old.nvph", "x.dxcache", "x.idx"]);
        // The builds' caches: the one played and a fresh one stay, another program's is not ours.
        let base = root.join("VIctory");
        for (name, days) in [
            ("cache-larp-030", 0),
            ("cache-victory-nvidia-b2", 20),
            ("cache-larp-029", 3),
            ("cache-pareto", 60),
            ("data-coolfox", 90),
        ] {
            put(&base.join(name).join("shaders").join("a.bin"), days);
            for dir in [base.join(name).join("shaders"), base.join(name)] {
                let when = SystemTime::now() - Duration::from_secs(days * 86_400);
                std::fs::File::open(&dir)
                    .and_then(|f| f.set_modified(when))
                    .ok();
            }
        }
        let current = base.join("cache-larp-030");
        let builds = stale_build_caches(&[base.clone(), base.clone()], &current, cutoff);
        // Where the folder's time cannot be set (some file systems), nothing is taken for old.
        assert!(builds.len() <= 1);
        assert!(builds
            .iter()
            .all(|(p, _)| p.ends_with("cache-victory-nvidia-b2")));
        let freed = clear_stale(&stale, &builds);
        assert_eq!(freed, 30 + builds.iter().map(|(_, s)| s).sum::<u64>());
        assert!(nv.join("0002a938now.nvph").is_file() && !nv.join("32e6a938old.nvph").exists());
        assert!(!d3d.join("aaaa").exists() && d3d.join("bbbb").join("y.dxcache").is_file());
        assert!(
            current.join("shaders").join("a.bin").is_file() && base.join("cache-pareto").is_dir()
        );
        let _ = std::fs::remove_dir_all(&root);
    }
}
