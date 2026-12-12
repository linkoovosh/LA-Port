//! The mods of PortWatch's list (portwatch-vi.xyz, a fan-made tracker of the ports and their
//! mods), for the Mods page: every mod but the launchers, with its picture, its author's words,
//! stars, licence, newest release and what PortWatch's testers say it works on.
//!
//! The list is read from `https://portwatch-vi.xyz/data/mods.json` at most every three hours and
//! kept in the launcher's mods folder, so the page shows the last one read when the site cannot
//! be reached. Pictures are fetched once each into `%LOCALAPPDATA%\LinkoArts-Launcher\mod-pictures`
//! (the window shows local files only) and are checked to be PNG, JPEG, GIF or WebP.
//!
//! A mod the launcher has no recipe of its own for is installed by [`super::mods::community_def`]:
//! its newest release's `.asi`, or the `.asi` / `.dll` of its ZIP. Nothing here runs a mod.
use serde::Deserialize;
use serde_json::{json, Value};
use std::io::Read;
use std::path::PathBuf;
use std::sync::Mutex;
use std::time::{Duration, SystemTime};

const URL: &str = "https://portwatch-vi.xyz/data/mods.json";
/// How long a list read is used before it is read again.
const FRESH: Duration = Duration::from_secs(3 * 60 * 60);
/// The largest list and picture taken.
const MAX_LIST: u64 = 8 * 1024 * 1024;
const MAX_PICTURE: u64 = 4 * 1024 * 1024;

#[derive(Deserialize, Default)]
struct List {
    #[serde(default)]
    updated: Option<String>,
    #[serde(default)]
    mods: Vec<RawMod>,
}

#[derive(Deserialize)]
struct RawMod {
    #[serde(default)]
    name: String,
    #[serde(default)]
    repo: String,
    #[serde(default)]
    category: String,
    #[serde(default)]
    works: Vec<RawWorks>,
    #[serde(default)]
    gh: Option<RawGh>,
    #[serde(default)]
    today: i64,
    #[serde(default)]
    likes: i64,
}

#[derive(Deserialize)]
struct RawWorks {
    #[serde(default)]
    name: String,
    #[serde(default)]
    yes: i64,
    #[serde(default)]
    n: i64,
}

#[derive(Deserialize, Default)]
struct RawGh {
    #[serde(default)]
    description: Option<String>,
    #[serde(default)]
    lead: Option<String>,
    #[serde(default)]
    image: Option<String>,
    #[serde(default)]
    avatar: Option<String>,
    #[serde(default)]
    stars: i64,
    #[serde(default)]
    licence: Option<String>,
    #[serde(default)]
    archived: bool,
    #[serde(default)]
    release: Option<RawRelease>,
    #[serde(default, rename = "pushedAt")]
    pushed_at: Option<String>,
}

#[derive(Deserialize)]
struct RawRelease {
    #[serde(default)]
    tag: String,
}

fn cache_file() -> PathBuf {
    super::workspace().join("mods").join("portwatch.json")
}

fn pictures_dir() -> PathBuf {
    crate::brand::local_base()
        .join(crate::brand::FOLDER)
        .join("mod-pictures")
}

/// Whether `repo` is a plain `owner/name` of GitHub.
fn valid_repo(repo: &str) -> bool {
    let mut parts = repo.split('/');
    let ok = |p: Option<&str>| {
        p.is_some_and(|p| {
            !p.is_empty()
                && p.len() <= 100
                && p != "."
                && p != ".."
                && p.chars()
                    .all(|c| c.is_ascii_alphanumeric() || matches!(c, '-' | '_' | '.'))
        })
    };
    ok(parts.next()) && ok(parts.next()) && parts.next().is_none()
}

/// Mods of a list, without the launchers and without entries that are not plain GitHub repositories.
fn usable(list: &List) -> impl Iterator<Item = &RawMod> {
    list.mods
        .iter()
        .filter(|m| m.category != "launchers" && valid_repo(&m.repo))
}

fn read_cache() -> Option<(SystemTime, List)> {
    let path = cache_file();
    let at = std::fs::metadata(&path).ok()?.modified().ok()?;
    let text = std::fs::read_to_string(&path).ok()?;
    Some((at, serde_json::from_str(&text).ok()?))
}

/// The last error reading the list, and whether a read is running.
static STATE: Mutex<(Option<String>, bool)> = Mutex::new((None, false));
static REGISTERED: std::sync::Once = std::sync::Once::new();

/// Makes the definitions of the mods of the list kept on disk, once a run: an installed mod of
/// the list is found (and deployed) without the list being read again.
pub(crate) fn register_cached() {
    REGISTERED.call_once(|| {
        if let Some((_, list)) = read_cache() {
            for m in usable(&list) {
                register(m);
            }
        }
    });
}

fn register(m: &RawMod) {
    if super::mods::ours(&m.repo).is_some() {
        return;
    }
    let licence =
        m.gh.as_ref()
            .and_then(|g| g.licence.clone())
            .unwrap_or_default();
    super::mods::community_def(&m.repo, &m.name, &licence, m.category == "multiplayer");
}

fn agent() -> ureq::Agent {
    ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(15))
        .timeout_read(Duration::from_secs(45))
        .user_agent(crate::brand::USER_AGENT)
        .build()
}

fn fetch(url: &str, max: u64) -> Result<Vec<u8>, String> {
    let response = agent()
        .get(url)
        .call()
        .map_err(|error| msg!("PortWatch could not be reached: {error}."))?;
    let mut bytes = Vec::new();
    response
        .into_reader()
        .take(max + 1)
        .read_to_end(&mut bytes)
        .map_err(|error| error.to_string())?;
    if bytes.len() as u64 > max {
        return Err(msg_str!("The file is too big.").into());
    }
    Ok(bytes)
}

/// Reads the list again when the one kept is older than [`FRESH`] (or `again`), in the
/// background, then fetches the pictures missing.
fn refresh(again: bool) {
    let stale =
        read_cache().is_none_or(|(at, _)| again || at.elapsed().unwrap_or_default() > FRESH);
    {
        let mut state = STATE.lock().unwrap();
        if state.1 || !stale && !again {
            if !state.1 {
                drop(state);
                fetch_pictures_in_background();
            }
            return;
        }
        state.1 = true;
    }
    std::thread::spawn(|| {
        let result = fetch(URL, MAX_LIST).and_then(|bytes| {
            let list: List = serde_json::from_slice(&bytes)
                .map_err(|error| msg!("PortWatch sent something unreadable: {error}."))?;
            if list.mods.is_empty() {
                return Err(msg_str!("PortWatch sent an empty list.").into());
            }
            let path = cache_file();
            if let Some(dir) = path.parent() {
                let _ = std::fs::create_dir_all(dir);
            }
            std::fs::write(&path, &bytes).map_err(|error| error.to_string())?;
            for m in usable(&list) {
                register(m);
            }
            Ok(())
        });
        {
            let mut state = STATE.lock().unwrap();
            state.0 = result.err();
            state.1 = false;
        }
        fetch_pictures_in_background();
    });
}

static PICTURES_BUSY: Mutex<bool> = Mutex::new(false);

/// The file a picture's address is kept in (without its extension).
fn picture_stem(url: &str) -> String {
    let digest = ring::digest::digest(&ring::digest::SHA256, url.as_bytes());
    digest.as_ref()[..12]
        .iter()
        .map(|b| format!("{b:02x}"))
        .collect()
}

/// The extension a picture's first bytes say it is, or none when it is not one.
fn picture_kind(bytes: &[u8]) -> Option<&'static str> {
    if bytes.starts_with(&[0x89, b'P', b'N', b'G']) {
        Some("png")
    } else if bytes.starts_with(&[0xFF, 0xD8, 0xFF]) {
        Some("jpg")
    } else if bytes.starts_with(b"GIF8") {
        Some("gif")
    } else if bytes.len() > 12 && &bytes[..4] == b"RIFF" && &bytes[8..12] == b"WEBP" {
        Some("webp")
    } else {
        None
    }
}

/// The picture kept for `url`, if it was fetched.
fn kept_picture(url: &str) -> Option<PathBuf> {
    let stem = picture_stem(url);
    ["png", "jpg", "gif", "webp"]
        .iter()
        .map(|ext| pictures_dir().join(format!("{stem}.{ext}")))
        .find(|p| p.is_file())
}

/// The picture of a mod: its own, else its author's avatar.
fn picture_url(m: &RawMod) -> Option<String> {
    let gh = m.gh.as_ref()?;
    gh.image
        .clone()
        .or_else(|| gh.avatar.clone())
        .filter(|u| u.starts_with("https://") && u.len() < 2048)
}

fn fetch_pictures_in_background() {
    {
        let mut busy = PICTURES_BUSY.lock().unwrap();
        if *busy {
            return;
        }
        *busy = true;
    }
    std::thread::spawn(|| {
        if let Some((_, list)) = read_cache() {
            let _ = std::fs::create_dir_all(pictures_dir());
            // A picture that failed is not asked for again this run.
            static FAILED: Mutex<Vec<String>> = Mutex::new(Vec::new());
            for url in usable(&list).filter_map(picture_url) {
                if kept_picture(&url).is_some() || FAILED.lock().unwrap().contains(&url) {
                    continue;
                }
                let kept = fetch(&url, MAX_PICTURE).ok().and_then(|bytes| {
                    let kind = picture_kind(&bytes)?;
                    let path = pictures_dir().join(format!("{}.{kind}", picture_stem(&url)));
                    std::fs::write(&path, &bytes).ok()
                });
                if kept.is_none() {
                    FAILED.lock().unwrap().push(url);
                }
            }
        }
        *PICTURES_BUSY.lock().unwrap() = false;
    });
}

/// The Mods page's list from PortWatch (`again`: read it now). Each entry carries the id the
/// launcher installs it by and where it stands (`state`), or `ours` when the launcher's own
/// card is that mod; `picture` is a local file.
pub(crate) fn view(again: bool) -> Value {
    refresh(again);
    let (error, busy) = STATE.lock().unwrap().clone();
    let Some((at, list)) = read_cache() else {
        return json!({ "mods": [], "busy": busy, "error": error, "updated": null });
    };
    let mods: Vec<Value> = usable(&list)
        .map(|m| {
            let gh = m.gh.as_ref();
            let ours = super::mods::ours(&m.repo);
            let id = ours.map_or_else(|| super::mods::community_id(&m.repo), str::to_owned);
            let release = gh.and_then(|g| g.release.as_ref()).map(|r| r.tag.clone());
            json!({
                "id": id,
                "ours": ours.is_some(),
                "name": m.name,
                "repo": m.repo,
                "category": m.category,
                "lead": gh.and_then(|g| g.lead.clone().or_else(|| g.description.clone())),
                "picture": picture_url(m).and_then(|u| kept_picture(&u)).map(|p| p.to_string_lossy().into_owned()),
                "stars": gh.map_or(0, |g| g.stars),
                "likes": m.likes,
                "today": m.today,
                "licence": gh.and_then(|g| g.licence.clone()),
                "release": release,
                "archived": gh.is_some_and(|g| g.archived),
                "pushed": gh.and_then(|g| g.pushed_at.clone()),
                "works": m.works.iter().map(|w| json!({ "name": w.name, "yes": w.yes, "n": w.n })).collect::<Vec<_>>(),
                "state": if ours.is_some() { Value::Null } else { super::mods::community_state(&id) },
            })
        })
        .collect();
    let read = at
        .duration_since(SystemTime::UNIX_EPOCH)
        .map(|d| d.as_secs())
        .unwrap_or_default();
    json!({ "mods": mods, "busy": busy, "error": error, "updated": list.updated, "read_at": read })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn only_plain_github_repositories_are_taken() {
        assert!(valid_repo("vyksav/4PlayersCoop"));
        assert!(valid_repo("a.b/c_d-e"));
        assert!(!valid_repo("vyksav"));
        assert!(!valid_repo("a/b/c"));
        assert!(!valid_repo("../x"));
        assert!(!valid_repo("a/.."));
        assert!(!valid_repo("a/b?x=1"));
    }

    #[test]
    fn a_picture_is_known_by_its_first_bytes() {
        assert_eq!(picture_kind(&[0x89, b'P', b'N', b'G', 0, 0]), Some("png"));
        assert_eq!(picture_kind(&[0xFF, 0xD8, 0xFF, 0xE0]), Some("jpg"));
        assert_eq!(picture_kind(b"RIFF\0\0\0\0WEBPVP8 "), Some("webp"));
        assert_eq!(picture_kind(b"<html>"), None);
    }

    /// Reads the live list (network: run with `--ignored`).
    #[test]
    #[ignore]
    fn the_live_list_reads_and_its_pictures_are_pictures() {
        let bytes = fetch(URL, MAX_LIST).unwrap();
        let list: List = serde_json::from_slice(&bytes).unwrap();
        let mods: Vec<&RawMod> = usable(&list).collect();
        assert!(mods.len() > 30, "{}", mods.len());
        let urls: Vec<String> = mods.iter().filter_map(|m| picture_url(m)).take(5).collect();
        let kinds: Vec<Option<&str>> = urls
            .iter()
            .map(|u| fetch(u, MAX_PICTURE).ok().and_then(|b| picture_kind(&b)))
            .collect();
        eprintln!("{} mods; pictures {kinds:?}", mods.len());
        assert!(kinds.iter().filter(|k| k.is_some()).count() >= 3);
    }

    #[test]
    fn the_launchers_are_left_out_of_the_list() {
        let list: List = serde_json::from_str(
            r#"{"mods":[{"name":"L","repo":"a/l","category":"launchers"},{"name":"M","repo":"a/m","category":"menus"},{"name":"X","repo":"bad","category":"fun"}]}"#,
        )
        .unwrap();
        let names: Vec<&str> = usable(&list).map(|m| m.name.as_str()).collect();
        assert_eq!(names, ["M"]);
    }
}
