//! LinkoArts Online's RP pack: the data a server's role play needs (lists, places, jobs, texts,
//! icons, settings), fetched from the MurCHAT server when the player picks that server, before the
//! game starts (the owner's decision of 14 Dec 2026).
//!
//! The server's `welcome` says `pack { id, version, url, sha256, size, sig }`. The launcher takes
//! it only if `sig` holds: ed25519 with a MurCHAT mirror's key (`mirror::PUBLIC_KEYS`, whose
//! private half only the build repository's Actions have, `MIRROR_SIGNING_KEY`), over the text
//! [`signed_text`]: the pack's id, version, SHA-256 and size. So the file itself is checked by its
//! size and SHA-256 while it comes in, and a pack of one version cannot be passed off as another.
//! The signing side: `printf 'linkoarts-pack\n%s\n%s\n%s\n%s\n' ID VERSION SHA256 SIZE > signed`,
//! then `openssl pkeyutl -sign -inkey key.pem -rawin -in signed | base64 -w0`, as the mirror's
//! list is signed.
//!
//! The pack is a ZIP of data only: `pack.json` at its top (`{"id", "version", "roots": [...]}`,
//! the same id and version) and files under its roots, each one of [`ROOTS`]
//! (`mods/Multi/rp` always). A program, a script or anything else not on [`DATA_EXTENSIONS`],
//! a path outside the roots, and a link refuse the whole pack. It is kept in the launcher's own
//! folder by version (an update of the build replaces the build's folder) and put in whole: each
//! root is unpacked into a folder beside it, then the old one is swapped out. `pack.json` goes
//! into `mods\Multi\rp\`, where the online mod reads the version it has.
//!
//! Nothing here touches single player: only a start on a server that names a pack needs it.

use std::collections::BTreeMap;
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::Duration;

use serde::{Deserialize, Serialize};
use serde_json::{json, Value};

/// The folders of the build a pack may fill, each replaced whole. The first holds `pack.json`.
pub(crate) const ROOTS: [&str; 2] = ["mods/Multi/rp", "runner/rp"];

/// What a pack may hold: data, never code.
pub(crate) const DATA_EXTENSIONS: &[&str] = &[
    "json", "ini", "txt", "csv", "tsv", "xml", "toml", "cfg", "md", "png", "jpg", "jpeg", "webp",
    "dds", "ogg", "wav", "mp3", "ttf", "otf",
];

/// The largest pack: the MurCHAT mirror serves packs up to 100 MB.
const MAX_SIZE: u64 = 100 << 20;
/// What one may unpack to, and how many files.
const MAX_UNPACKED: u64 = 4 << 30;
const MAX_ENTRIES: usize = 20_000;

/// How long a busy MurCHAT server (503) is waited for in all, in its seconds: as the mirror's.
const MOST_WAIT_SECONDS: u32 = 15 * 60;
/// A second of waiting (a hundredth of one in the tests).
#[cfg(not(test))]
const SECOND: Duration = Duration::from_secs(1);
#[cfg(test)]
const SECOND: Duration = Duration::from_millis(10);

/// The installed pack's own mark beside its `pack.json`: the SHA-256 of the ZIP it came from.
const MARK: &str = ".pack-sha256";

/// A pack a server's `welcome` names, its fields checked as the server checks them.
#[derive(Clone, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub(crate) struct Pack {
    pub id: String,
    pub version: u32,
    pub url: String,
    pub sha256: String,
    pub size: u64,
    /// The ed25519 signature, base64 of 64 bytes.
    pub sig: String,
}

/// `welcome.pack`, or none when the server names none or names one this launcher cannot take
/// (then [`ensure`] is never asked, and the server's own check stops a game without it).
pub(crate) fn pack_of(value: &Value) -> Option<Pack> {
    let id = value["id"].as_str()?;
    let version = u32::try_from(value["version"].as_u64()?).ok()?;
    let url = value["url"].as_str()?;
    let sha256 = value["sha256"].as_str()?.to_ascii_lowercase();
    let size = value["size"].as_u64()?;
    let sig = value["sig"].as_str()?;
    let id_ok = (1..=40).contains(&id.len())
        && id
            .bytes()
            .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b"-_.".contains(&b));
    let sha_ok = sha256.len() == 64 && sha256.bytes().all(|b| b.is_ascii_hexdigit());
    let sig_ok = crate::mirror::base64(sig).is_some_and(|bytes| bytes.len() == 64);
    (id_ok && version >= 1 && url_ok(url) && sha_ok && (1..=MAX_SIZE).contains(&size) && sig_ok)
        .then(|| Pack {
            id: id.to_owned(),
            version,
            url: url.to_owned(),
            sha256,
            size,
            sig: sig.to_owned(),
        })
}

/// HTTPS, or HTTP to this PC only (a test server).
fn url_ok(url: &str) -> bool {
    url.len() <= 500
        && !url.chars().any(char::is_whitespace)
        && (url.starts_with("https://")
            || url.starts_with("http://127.0.0.1:")
            || url.starts_with("http://localhost:"))
}

/// What the signature covers.
pub(crate) fn signed_text(pack: &Pack) -> String {
    format!(
        "linkoarts-pack\n{}\n{}\n{}\n{}\n",
        pack.id, pack.version, pack.sha256, pack.size
    )
}

/// Whether the pack's signature holds for `key` (ed25519, raw).
fn signed_by(pack: &Pack, key: &[u8]) -> Result<(), String> {
    let sig = crate::mirror::base64(&pack.sig).unwrap_or_default();
    ring::signature::UnparsedPublicKey::new(&ring::signature::ED25519, key)
        .verify(signed_text(pack).as_bytes(), &sig)
        .map_err(|_| msg_str!("The server's RP pack is not signed by LinkoArts.").to_owned())
}

/// Where the launcher keeps packs, by id and version.
fn cache_dir() -> PathBuf {
    super::workspace().join("online").join("packs")
}

fn cached_name(pack: &Pack) -> String {
    format!("{}-{}-{}.zip", pack.id, pack.version, &pack.sha256[..12])
}

/// Whether `file` is the pack: its size and SHA-256.
fn holds(file: &Path, pack: &Pack) -> bool {
    let Ok(meta) = std::fs::metadata(file) else {
        return false;
    };
    if meta.len() != pack.size {
        return false;
    }
    let Ok(mut f) = std::fs::File::open(file) else {
        return false;
    };
    let mut hash = ring::digest::Context::new(&ring::digest::SHA256);
    let mut buffer = vec![0u8; 256 * 1024];
    loop {
        match f.read(&mut buffer) {
            Ok(0) => break,
            Ok(n) => hash.update(&buffer[..n]),
            Err(_) => return false,
        }
    }
    hex(hash.finish().as_ref()) == pack.sha256
}

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

/// Downloads the pack into `to`, checking its size and SHA-256 as it comes in: nothing is left at
/// `to` unless it is the pack (a broken or wrong download leaves no file). `progress` gets the
/// bytes so far and the size; `stopped` ends it.
fn download(
    pack: &Pack,
    to: &Path,
    stopped: &dyn Fn() -> bool,
    progress: &mut dyn FnMut(u64, u64),
) -> Result<(), String> {
    let part = to.with_extension("part");
    let result = download_into(pack, &part, stopped, progress);
    match result {
        Ok(()) => std::fs::rename(&part, to).map_err(|error| {
            let _ = std::fs::remove_file(&part);
            msg!("The server's RP pack could not be kept: {error}")
        }),
        Err(error) => {
            let _ = std::fs::remove_file(&part);
            Err(error)
        }
    }
}

fn download_into(
    pack: &Pack,
    part: &Path,
    stopped: &dyn Fn() -> bool,
    progress: &mut dyn FnMut(u64, u64),
) -> Result<(), String> {
    if let Some(folder) = part.parent() {
        std::fs::create_dir_all(folder)
            .map_err(|error| msg!("The server's RP pack could not be kept: {error}"))?;
    }
    let agent = ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(20))
        .timeout_read(Duration::from_secs(60))
        .user_agent(crate::brand::USER_AGENT)
        .build();
    // The MurCHAT server serves two downloads at a time: a 503 waits the turn its Retry-After says.
    let started = std::time::Instant::now();
    let response = loop {
        if stopped() {
            return Err("stopped".into());
        }
        match agent.get(&pack.url).call() {
            Ok(response) => break response,
            Err(ureq::Error::Status(503, response)) => {
                let wait = response
                    .header("Retry-After")
                    .and_then(|v| v.trim().parse::<u32>().ok())
                    .unwrap_or(15)
                    .clamp(1, 60);
                if started.elapsed() + SECOND * wait > SECOND * MOST_WAIT_SECONDS {
                    return Err(msg_str!(
                        "The MurCHAT server stayed busy: try again in a few minutes."
                    )
                    .into());
                }
                for _ in 0..wait {
                    if stopped() {
                        return Err("stopped".into());
                    }
                    std::thread::sleep(SECOND);
                }
            }
            Err(error) => {
                return Err(msg!(
                    "The server's RP pack could not be downloaded: {error}"
                ))
            }
        }
    };
    let mut file = std::fs::File::create(part)
        .map_err(|error| msg!("The server's RP pack could not be kept: {error}"))?;
    let mut reader = response.into_reader().take(pack.size + 1);
    let mut hash = ring::digest::Context::new(&ring::digest::SHA256);
    let mut got = 0u64;
    let mut buffer = vec![0u8; 256 * 1024];
    loop {
        if stopped() {
            return Err("stopped".into());
        }
        let n = reader
            .read(&mut buffer)
            .map_err(|error| msg!("The server's RP pack could not be downloaded: {error}"))?;
        if n == 0 {
            break;
        }
        got += n as u64;
        if got > pack.size {
            return Err(
                msg_str!("The server's RP pack did not match its size and checksum.").into(),
            );
        }
        hash.update(&buffer[..n]);
        file.write_all(&buffer[..n])
            .map_err(|error| msg!("The server's RP pack could not be kept: {error}"))?;
        progress(got, pack.size);
    }
    if got < pack.size {
        return Err(msg!(
            "The download of the server's RP pack broke off at {got} of {size} bytes.",
            size = pack.size
        ));
    }
    if hex(hash.finish().as_ref()) != pack.sha256 {
        return Err(msg_str!("The server's RP pack did not match its size and checksum.").into());
    }
    file.sync_all()
        .map_err(|error| msg!("The server's RP pack could not be kept: {error}"))
}

/// The pack's own list, `pack.json` at its top.
#[derive(Debug, Deserialize, Serialize)]
struct Manifest {
    id: String,
    version: u32,
    roots: Vec<String>,
}

/// Whether `name` (a ZIP entry, `/` between its parts) is a plain path inside: no root, drive,
/// `..`, `.` or empty part, no `\`.
fn plain(name: &str) -> bool {
    !name.is_empty()
        && !name.contains('\\')
        && !name.contains(':')
        && !name.starts_with('/')
        && name
            .split('/')
            .all(|part| !part.is_empty() && part != "." && part != ".." && !part.ends_with('.'))
}

fn data_file(name: &str) -> bool {
    let file = name.rsplit('/').next().unwrap_or_default();
    file.rsplit_once('.').is_some_and(|(stem, ext)| {
        !stem.is_empty() && DATA_EXTENSIONS.contains(&ext.to_ascii_lowercase().as_str())
    })
}

/// The pack's files by root (`root` → entries as (index in the ZIP, path under the root)), after
/// every check, and its `pack.json` as it is.
type Planned = (Manifest, Vec<u8>, BTreeMap<String, Vec<(usize, String)>>);

fn plan(zip: &mut zip::ZipArchive<std::fs::File>, pack: &Pack) -> Result<Planned, String> {
    let damaged = |error: zip::result::ZipError| msg!("The server's RP pack is damaged: {error}");
    if zip.len() > MAX_ENTRIES {
        return Err(msg_str!("The server's RP pack holds too many files.").into());
    }
    let mut manifest_bytes = None;
    let mut files = Vec::new();
    let mut total = 0u64;
    for index in 0..zip.len() {
        let entry = zip.by_index(index).map_err(damaged)?;
        let name = String::from_utf8_lossy(entry.name_raw()).into_owned();
        if entry.is_symlink() || !plain(name.trim_end_matches('/')) {
            return Err(msg!(
                "The server's RP pack holds a path outside its folders: {name}"
            ));
        }
        if entry.is_dir() {
            continue;
        }
        total = total.saturating_add(entry.size());
        if total > MAX_UNPACKED {
            return Err(msg_str!("The server's RP pack unpacks to more than it may.").into());
        }
        if name == "pack.json" {
            let mut bytes = Vec::new();
            entry
                .take(64 * 1024)
                .read_to_end(&mut bytes)
                .map_err(|error| msg!("The server's RP pack is damaged: {error}"))?;
            manifest_bytes = Some(bytes);
            continue;
        }
        if !data_file(&name) {
            return Err(msg!(
                "The server's RP pack holds a file that is not data: {name}"
            ));
        }
        files.push((index, name));
    }
    let bytes = manifest_bytes.ok_or(msg_str!("The server's RP pack has no pack.json."))?;
    let manifest: Manifest = serde_json::from_slice(&bytes)
        .map_err(|error| msg!("The server's RP pack is damaged: {error}"))?;
    if manifest.id != pack.id || manifest.version != pack.version {
        return Err(
            msg_str!("The server's RP pack is of another version than the server says.").into(),
        );
    }
    let roots: Vec<&str> = manifest
        .roots
        .iter()
        .map(|r| r.trim_end_matches('/'))
        .collect();
    if roots.first() != Some(&ROOTS[0]) || roots.iter().any(|r| !ROOTS.contains(r)) {
        return Err(
            msg_str!("The server's RP pack names folders the launcher does not fill.").into(),
        );
    }
    let mut by_root: BTreeMap<String, Vec<(usize, String)>> = roots
        .iter()
        .map(|r| ((*r).to_owned(), Vec::new()))
        .collect();
    for (index, name) in files {
        let Some((root, rest)) = roots
            .iter()
            .find_map(|r| name.strip_prefix(&format!("{r}/")).map(|rest| (*r, rest)))
        else {
            return Err(msg!(
                "The server's RP pack holds a path outside its folders: {name}"
            ));
        };
        by_root
            .get_mut(root)
            .expect("every root has a list")
            .push((index, rest.to_owned()));
    }
    Ok((manifest, bytes, by_root))
}

fn path_in(base: &Path, rel: &str) -> PathBuf {
    rel.split('/')
        .fold(base.to_path_buf(), |p, part| p.join(part))
}

/// The folder beside `root` a new pack is unpacked into, and the one the old goes to.
fn beside(root: &Path, what: &str) -> PathBuf {
    let name = root.file_name().unwrap_or_default().to_string_lossy();
    root.with_file_name(format!("{name}.{what}"))
}

/// Puts the pack at `zip_path` into the build at `package`, whole: every root is unpacked beside
/// itself first, and only when all are, the old ones are swapped out. A root the pack before had
/// and this one has not is taken out.
fn install(zip_path: &Path, pack: &Pack, package: &Path) -> Result<(), String> {
    let file = std::fs::File::open(zip_path)
        .map_err(|error| msg!("The server's RP pack is damaged: {error}"))?;
    let mut zip = zip::ZipArchive::new(file)
        .map_err(|error| msg!("The server's RP pack is damaged: {error}"))?;
    let (manifest, manifest_bytes, by_root) = plan(&mut zip, pack)?;
    let put =
        |error: std::io::Error| msg!("The server's RP pack could not be put in the build: {error}");
    let mut made: Vec<(PathBuf, PathBuf)> = Vec::new();
    let unpacked = (|| -> Result<(), String> {
        for (root, entries) in &by_root {
            let target = path_in(package, root);
            let new = beside(&target, "new");
            let _ = std::fs::remove_dir_all(&new);
            std::fs::create_dir_all(&new).map_err(put)?;
            made.push((target, new.clone()));
            for (index, rest) in entries {
                let mut entry = zip
                    .by_index(*index)
                    .map_err(|error| msg!("The server's RP pack is damaged: {error}"))?;
                let output = path_in(&new, rest);
                if let Some(parent) = output.parent() {
                    std::fs::create_dir_all(parent).map_err(put)?;
                }
                let mut out = std::fs::OpenOptions::new()
                    .write(true)
                    .create_new(true)
                    .open(&output)
                    .map_err(put)?;
                let size = entry.size();
                let written = std::io::copy(&mut Read::take(&mut entry, size + 1), &mut out)
                    .map_err(|error| msg!("The server's RP pack is damaged: {error}"))?;
                if written != size {
                    return Err(msg_str!(
                        "The server's RP pack did not match its size and checksum."
                    )
                    .into());
                }
            }
            if root == ROOTS[0] {
                std::fs::write(new.join("pack.json"), &manifest_bytes).map_err(put)?;
                std::fs::write(new.join(MARK), &pack.sha256).map_err(put)?;
            }
        }
        Ok(())
    })();
    if let Err(error) = unpacked {
        for (_, new) in &made {
            let _ = std::fs::remove_dir_all(new);
        }
        return Err(error);
    }
    let before = installed_manifest(package);
    for (target, new) in &made {
        let old = beside(target, "old");
        let _ = std::fs::remove_dir_all(&old);
        if target.exists() {
            std::fs::rename(target, &old).map_err(put)?;
        }
        std::fs::rename(new, target).map_err(put)?;
        let _ = std::fs::remove_dir_all(&old);
    }
    if let Some(before) = before {
        for root in before.roots.iter().map(|r| r.trim_end_matches('/')) {
            if ROOTS.contains(&root)
                && !manifest
                    .roots
                    .iter()
                    .any(|r| r.trim_end_matches('/') == root)
            {
                let _ = std::fs::remove_dir_all(path_in(package, root));
            }
        }
    }
    Ok(())
}

fn installed_manifest(package: &Path) -> Option<Manifest> {
    let text = std::fs::read(path_in(package, ROOTS[0]).join("pack.json")).ok()?;
    serde_json::from_slice(&text).ok()
}

/// Whether the build at `package` has this pack in.
fn installed(package: &Path, pack: &Pack) -> bool {
    let mark = std::fs::read_to_string(path_in(package, ROOTS[0]).join(MARK)).unwrap_or_default();
    mark.trim() == pack.sha256
        && installed_manifest(package).is_some_and(|m| m.id == pack.id && m.version == pack.version)
}

/// The pack in the build at `package`: its signature checked first (for `key`), then taken from
/// the launcher's folder `cache` if it holds it, else downloaded there, then put in. Older packs of
/// the same id in `cache` are taken away. Says what was done, for the log.
fn ensure_with(
    pack: &Pack,
    key: &[u8],
    cache: &Path,
    package: &Path,
    stopped: &dyn Fn() -> bool,
    progress: &mut dyn FnMut(u64, u64),
) -> Result<String, String> {
    signed_by(pack, key)?;
    if installed(package, pack) {
        return Ok(format!(
            "RP pack {} v{}: in the build",
            pack.id, pack.version
        ));
    }
    let file = cache.join(cached_name(pack));
    let fetched = if holds(&file, pack) {
        false
    } else {
        let _ = std::fs::remove_file(&file);
        download(pack, &file, stopped, progress)?;
        true
    };
    install(&file, pack, package)?;
    if let Ok(list) = std::fs::read_dir(cache) {
        let keep = cached_name(pack);
        for entry in list.flatten() {
            let name = entry.file_name().to_string_lossy().into_owned();
            if name != keep && name.starts_with(&format!("{}-", pack.id)) {
                let _ = std::fs::remove_file(entry.path());
            }
        }
    }
    Ok(format!(
        "RP pack {} v{}: {} and put in the build",
        pack.id,
        pack.version,
        if fetched {
            "downloaded"
        } else {
            "taken from the launcher's folder"
        }
    ))
}

/// The mirror's key that signed `pack` (old or L/A Port's, `mirror::PUBLIC_KEYS`); the first when
/// none did, which `signed_by` then refuses.
fn key(pack: &Pack) -> Vec<u8> {
    let keys = crate::mirror::public_keys();
    keys.iter()
        .find(|key| signed_by(pack, key).is_ok())
        .cloned()
        .unwrap_or_else(|| keys[0].clone())
}

/// One pack put in the build at a time: the card's «Where to play?», Play and the background pass
/// (ready.rs) may each ask for it.
static ENSURING: Mutex<()> = Mutex::new(());

/// [`ensure_with`] for the build and the launcher's folder.
pub(crate) fn ensure(
    pack: &Pack,
    stopped: &dyn Fn() -> bool,
    progress: &mut dyn FnMut(u64, u64),
) -> Result<String, String> {
    let _one = ENSURING.lock().unwrap_or_else(|e| e.into_inner());
    ensure_with(
        pack,
        &key(pack),
        &cache_dir(),
        &super::linko::package_dir(),
        stopped,
        progress,
    )
}

// ---------------------------------------------------------------------------------------------
// The window's side: «Where to play?» makes the pack ready before the game starts.

#[derive(Clone, Debug, Default)]
struct State {
    /// `checking`, `downloading`, `ready`, `none` (the server has no pack), `failed`.
    state: &'static str,
    got: u64,
    total: u64,
    version: u32,
    error: String,
}

static STATES: Mutex<BTreeMap<String, State>> = Mutex::new(BTreeMap::new());

fn set(address: &str, f: impl FnOnce(&mut State)) {
    f(STATES
        .lock()
        .unwrap()
        .entry(address.to_owned())
        .or_default());
}

/// Starts making the pack of the server at `address` ready (its `welcome` asked again), in the
/// background; [`status`] says how it goes.
pub(crate) fn prepare(address: &str) -> Result<Value, String> {
    let busy = STATES
        .lock()
        .unwrap()
        .get(address)
        .is_some_and(|s| matches!(s.state, "checking" | "downloading"));
    if !busy {
        set(address, |s| {
            *s = State {
                state: "checking",
                ..State::default()
            }
        });
        let address = address.to_owned();
        std::thread::spawn(move || {
            let result = super::accounts::pack_for(&address, true).and_then(|pack| match pack {
                None => Ok(None),
                Some(pack) => {
                    set(&address, |s| {
                        s.state = "downloading";
                        s.total = pack.size;
                        s.version = pack.version;
                    });
                    ensure(&pack, &|| false, &mut |got, total| {
                        set(&address, |s| {
                            s.got = got;
                            s.total = total;
                        })
                    })
                    .map(Some)
                }
            });
            set(&address, |s| match result {
                Ok(None) => s.state = "none",
                Ok(Some(note)) => {
                    super::accounts::log_line(&format!("{address}: {note}"));
                    s.state = "ready";
                }
                Err(error) => {
                    s.state = "failed";
                    s.error = error;
                }
            });
        });
    }
    Ok(status(address))
}

/// How making the pack of the server at `address` ready goes.
pub(crate) fn status(address: &str) -> Value {
    let s = STATES
        .lock()
        .unwrap()
        .get(address)
        .cloned()
        .unwrap_or_default();
    json!({
        "state": if s.state.is_empty() { "none" } else { s.state },
        "got": s.got,
        "total": s.total,
        "version": s.version,
        "error": s.error,
    })
}

/// At Play: the pack of the server the online mod joins, in the build, or the reason the game is
/// not started there. Nothing for single player, ROCKNITE's servers, this PC's own server or a
/// server without a pack.
pub(crate) fn before_play(log: &dyn Fn(String)) -> Result<(), String> {
    let Some(address) = super::mods::current_server().filter(|_| super::mods::online_on()) else {
        return Ok(());
    };
    let Some(pack) = super::accounts::pack_for(&address, false).unwrap_or_default() else {
        return Ok(());
    };
    let mut said = 0;
    match ensure(&pack, &|| false, &mut |got, total| {
        let quarter = got * 4 / total.max(1);
        if quarter > said {
            said = quarter;
            log(format!(
                "RP pack: downloaded {:.1} of {:.1} MB",
                got as f64 / 1048576.0,
                total as f64 / 1048576.0
            ));
        }
    }) {
        Ok(note) => {
            log(note);
            Ok(())
        }
        Err(error) => Err(msg!(
            "{error} The game is not started on this server; single player is not affected."
        )),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::net::TcpListener;

    /// A key made for the test, its public half, and a pack signed by it.
    fn keys() -> (ring::signature::Ed25519KeyPair, Vec<u8>) {
        let rng = ring::rand::SystemRandom::new();
        let doc = ring::signature::Ed25519KeyPair::generate_pkcs8(&rng).unwrap();
        let pair = ring::signature::Ed25519KeyPair::from_pkcs8(doc.as_ref()).unwrap();
        let public = ring::signature::KeyPair::public_key(&pair)
            .as_ref()
            .to_vec();
        (pair, public)
    }

    fn b64(bytes: &[u8]) -> String {
        const A: &[u8] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        let mut out = String::new();
        for chunk in bytes.chunks(3) {
            let n = (u32::from(chunk[0]) << 16)
                | (u32::from(*chunk.get(1).unwrap_or(&0)) << 8)
                | u32::from(*chunk.get(2).unwrap_or(&0));
            for i in 0..4 {
                if i <= chunk.len() {
                    out.push(A[(n >> (18 - 6 * i) & 63) as usize] as char);
                } else {
                    out.push('=');
                }
            }
        }
        out
    }

    fn zip_of(files: &[(&str, &[u8])]) -> Vec<u8> {
        let mut out = std::io::Cursor::new(Vec::new());
        {
            let mut zip = zip::ZipWriter::new(&mut out);
            let options = zip::write::SimpleFileOptions::default()
                .compression_method(zip::CompressionMethod::Deflated);
            for (name, bytes) in files {
                zip.start_file(*name, options).unwrap();
                zip.write_all(bytes).unwrap();
            }
            zip.finish().unwrap();
        }
        out.into_inner()
    }

    fn manifest(version: u32) -> String {
        format!(
            r#"{{"id":"linkoarts-rp","version":{version},"roots":["mods/Multi/rp","runner/rp"]}}"#
        )
    }

    fn good_zip(version: u32) -> Vec<u8> {
        zip_of(&[
            ("pack.json", manifest(version).as_bytes()),
            ("mods/Multi/rp/jobs.json", br#"{"jobs":["taxi"]}"#),
            ("mods/Multi/rp/icons/taxi.png", b"\x89PNG"),
            ("runner/rp/places.csv", b"name,x,y\n"),
        ])
    }

    fn sha(bytes: &[u8]) -> String {
        hex(ring::digest::digest(&ring::digest::SHA256, bytes).as_ref())
    }

    /// A pack of `bytes` at `url`, signed by `pair`.
    fn pack_of_bytes(
        pair: &ring::signature::Ed25519KeyPair,
        bytes: &[u8],
        version: u32,
        url: &str,
    ) -> Pack {
        let mut pack = Pack {
            id: "linkoarts-rp".into(),
            version,
            url: url.into(),
            sha256: sha(bytes),
            size: bytes.len() as u64,
            sig: String::new(),
        };
        pack.sig = b64(pair.sign(signed_text(&pack).as_bytes()).as_ref());
        pack
    }

    /// A server on this PC that answers once per connection with `body`, cut after `cut` bytes
    /// if given; counts the connections.
    fn serve(
        body: Vec<u8>,
        cut: Option<usize>,
    ) -> (String, std::sync::Arc<std::sync::atomic::AtomicUsize>) {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let url = format!(
            "http://127.0.0.1:{}/pack.zip",
            listener.local_addr().unwrap().port()
        );
        let hits = std::sync::Arc::new(std::sync::atomic::AtomicUsize::new(0));
        let count = hits.clone();
        std::thread::spawn(move || {
            for stream in listener.incoming() {
                let Ok(mut stream) = stream else { continue };
                count.fetch_add(1, std::sync::atomic::Ordering::SeqCst);
                let mut request = [0u8; 4096];
                let _ = stream.read(&mut request);
                let head = format!(
                    "HTTP/1.1 200 OK\r\nContent-Length: {}\r\nConnection: close\r\n\r\n",
                    body.len()
                );
                let _ = stream.write_all(head.as_bytes());
                let _ = stream.write_all(&body[..cut.unwrap_or(body.len()).min(body.len())]);
            }
        });
        (url, hits)
    }

    /// A server on this PC that is busy (503, Retry-After: 2) for its first `busy` connections,
    /// then answers with `body`; counts the connections.
    fn serve_busy(
        body: Vec<u8>,
        busy: usize,
    ) -> (String, std::sync::Arc<std::sync::atomic::AtomicUsize>) {
        let listener = TcpListener::bind("127.0.0.1:0").unwrap();
        let url = format!(
            "http://127.0.0.1:{}/pack.zip",
            listener.local_addr().unwrap().port()
        );
        let hits = std::sync::Arc::new(std::sync::atomic::AtomicUsize::new(0));
        let count = hits.clone();
        std::thread::spawn(move || {
            for stream in listener.incoming() {
                let Ok(mut stream) = stream else { continue };
                let n = count.fetch_add(1, std::sync::atomic::Ordering::SeqCst);
                let mut request = [0u8; 4096];
                let _ = stream.read(&mut request);
                if n < busy {
                    let _ = stream.write_all(b"HTTP/1.1 503 Service Unavailable\r\nRetry-After: 2\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
                    continue;
                }
                let head = format!(
                    "HTTP/1.1 200 OK\r\nContent-Length: {}\r\nConnection: close\r\n\r\n",
                    body.len()
                );
                let _ = stream.write_all(head.as_bytes());
                let _ = stream.write_all(&body);
            }
        });
        (url, hits)
    }

    #[test]
    fn a_busy_server_is_waited_for_as_its_retry_after_says() {
        let (pair, public) = keys();
        let bytes = good_zip(3);
        let (url, hits) = serve_busy(bytes.clone(), 2);
        let pack = pack_of_bytes(&pair, &bytes, 3, &url);
        let (base, cache, package) = folders("busy");
        let started = std::time::Instant::now();
        run(&pack, &public, &cache, &package).unwrap();
        // Two turns of 2 "seconds" waited, then the pack.
        assert_eq!(hits.load(std::sync::atomic::Ordering::SeqCst), 3);
        assert!(started.elapsed() >= SECOND * 4);
        assert!(installed(&package, &pack));
        // A server busy for longer than the whole wait: a clear refusal, nothing put in.
        std::fs::remove_dir_all(package.join("mods/Multi/rp")).unwrap();
        std::fs::remove_dir_all(&cache).unwrap();
        let (url, _) = serve_busy(bytes.clone(), usize::MAX);
        let pack = pack_of_bytes(&pair, &bytes, 3, &url);
        assert_eq!(
            run(&pack, &public, &cache, &package).unwrap_err(),
            "The MurCHAT server stayed busy: try again in a few minutes."
        );
        assert!(!package.join("mods/Multi/rp").exists());
        std::fs::remove_dir_all(base).unwrap();
    }

    /// A folder of its own for each test, with `cache` and `package` in it.
    fn folders(name: &str) -> (PathBuf, PathBuf, PathBuf) {
        let base = std::env::temp_dir().join(format!("linko-rp-{name}-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&base);
        let (cache, package) = (base.join("cache"), base.join("package"));
        std::fs::create_dir_all(package.join("mods").join("Multi")).unwrap();
        (base, cache, package)
    }

    fn run(pack: &Pack, key: &[u8], cache: &Path, package: &Path) -> Result<String, String> {
        ensure_with(pack, key, cache, package, &|| false, &mut |_, _| {})
    }

    #[test]
    fn a_signed_pack_is_downloaded_checked_and_put_in_whole() {
        let (pair, public) = keys();
        let bytes = good_zip(3);
        let (url, hits) = serve(bytes.clone(), None);
        let pack = pack_of_bytes(&pair, &bytes, 3, &url);
        let (base, cache, package) = folders("good");
        // Something the build had there before the pack goes with the old pack.
        std::fs::create_dir_all(package.join("mods/Multi/rp")).unwrap();
        std::fs::write(package.join("mods/Multi/rp/stale.txt"), b"old").unwrap();
        let note = run(&pack, &public, &cache, &package).unwrap();
        assert!(note.contains("downloaded"), "{note}");
        assert_eq!(
            std::fs::read(package.join("mods/Multi/rp/jobs.json")).unwrap(),
            br#"{"jobs":["taxi"]}"#
        );
        assert!(package.join("mods/Multi/rp/icons/taxi.png").is_file());
        assert!(package.join("runner/rp/places.csv").is_file());
        assert!(!package.join("mods/Multi/rp/stale.txt").exists());
        // The online mod reads the version here.
        let kept: Value = serde_json::from_slice(
            &std::fs::read(package.join("mods/Multi/rp/pack.json")).unwrap(),
        )
        .unwrap();
        assert_eq!(kept["version"], 3);
        assert!(
            !package.join("mods/Multi/rp.new").exists()
                && !package.join("mods/Multi/rp.old").exists()
        );
        // In the build already: nothing is downloaded again.
        assert!(run(&pack, &public, &cache, &package)
            .unwrap()
            .contains("in the build"));
        // An update of the build replaced its folder: the pack comes from the launcher's folder.
        std::fs::remove_dir_all(package.join("mods/Multi/rp")).unwrap();
        assert!(run(&pack, &public, &cache, &package)
            .unwrap()
            .contains("launcher's folder"));
        assert_eq!(hits.load(std::sync::atomic::Ordering::SeqCst), 1);
        std::fs::remove_dir_all(base).unwrap();
    }

    #[test]
    fn a_pack_not_signed_by_the_key_is_refused_before_it_is_downloaded() {
        let (pair, public) = keys();
        let (other, _) = keys();
        let bytes = good_zip(3);
        let (url, hits) = serve(bytes.clone(), None);
        let (base, cache, package) = folders("sig");
        // Signed by another key.
        let pack = pack_of_bytes(&other, &bytes, 3, &url);
        assert_eq!(
            run(&pack, &public, &cache, &package).unwrap_err(),
            "The server's RP pack is not signed by LinkoArts."
        );
        // Our signature, but the version (or checksum) changed after signing.
        let mut pack = pack_of_bytes(&pair, &bytes, 3, &url);
        pack.version = 4;
        assert!(run(&pack, &public, &cache, &package).is_err());
        assert_eq!(hits.load(std::sync::atomic::Ordering::SeqCst), 0);
        assert!(!package.join("mods/Multi/rp").exists());
        std::fs::remove_dir_all(base).unwrap();
    }

    #[test]
    fn a_forged_or_broken_download_leaves_nothing() {
        let (pair, public) = keys();
        let bytes = good_zip(3);
        let pack_url = |url: &str| pack_of_bytes(&pair, &bytes, 3, url);
        let (base, cache, package) = folders("forged");
        // Another file of the same size at the address: the checksum does not match.
        let mut forged = bytes.clone();
        let last = forged.len() - 1;
        forged[last] ^= 1;
        let (url, _) = serve(forged, None);
        assert_eq!(
            run(&pack_url(&url), &public, &cache, &package).unwrap_err(),
            "The server's RP pack did not match its size and checksum."
        );
        // The download breaks off half way.
        let (url, _) = serve(bytes.clone(), Some(bytes.len() / 2));
        let error = run(&pack_url(&url), &public, &cache, &package).unwrap_err();
        assert!(
            error.starts_with("The download of the server's RP pack broke off")
                || error.starts_with("The server's RP pack could not be downloaded"),
            "{error}"
        );
        // Nothing kept, nothing put in.
        assert_eq!(std::fs::read_dir(&cache).map(|d| d.count()).unwrap_or(0), 0);
        assert!(!package.join("mods/Multi/rp").exists());
        std::fs::remove_dir_all(base).unwrap();
    }

    #[test]
    fn a_pack_with_code_or_a_path_outside_is_refused_and_the_old_one_stays() {
        let (pair, public) = keys();
        let (base, cache, package) = folders("unsafe");
        // A pack in the build already.
        let good = good_zip(3);
        let (url, _) = serve(good.clone(), None);
        run(
            &pack_of_bytes(&pair, &good, 3, &url),
            &public,
            &cache,
            &package,
        )
        .unwrap();
        let m = manifest(4);
        for (files, why) in [
            (
                vec![
                    ("pack.json", m.as_bytes()),
                    ("mods/Multi/rp/evil.dll", b"MZ" as &[u8]),
                ],
                "not data",
            ),
            (
                vec![("pack.json", m.as_bytes()), ("mods/Multi/rp/run.ps1", b"x")],
                "not data",
            ),
            (
                vec![
                    ("pack.json", m.as_bytes()),
                    ("mods/Multi/rp/../../Kerosene.asi", b"x"),
                ],
                "outside",
            ),
            (
                vec![
                    ("pack.json", m.as_bytes()),
                    ("mods/Multi/rp/../../../../x.json", b"x"),
                ],
                "outside",
            ),
            (
                vec![("pack.json", m.as_bytes()), ("/abs/x.json", b"x")],
                "outside",
            ),
            (
                vec![
                    ("pack.json", m.as_bytes()),
                    ("mods/Multi/rp\\..\\x.json", b"x"),
                ],
                "outside",
            ),
            (
                vec![
                    ("pack.json", m.as_bytes()),
                    ("runner/shader-replace/x.json", b"x"),
                ],
                "outside",
            ),
            (vec![("mods/Multi/rp/a.json", b"x" as &[u8])], "pack.json"),
        ] {
            let bytes = zip_of(&files);
            let (url, _) = serve(bytes.clone(), None);
            let error = run(
                &pack_of_bytes(&pair, &bytes, 4, &url),
                &public,
                &cache,
                &package,
            )
            .unwrap_err();
            assert!(error.contains(why), "{why}: {error}");
            // The old pack is as it was; nothing landed outside.
            assert!(
                installed(&package, &pack_of_bytes(&pair, &good, 3, &url)),
                "{why}"
            );
            assert!(!package.join("mods/Multi/rp.new").exists());
            assert!(!base.join("x.json").exists() && !package.join("mods/Kerosene.asi").exists());
        }
        // Roots the launcher does not fill, and a version the server does not say.
        let bad_roots = br#"{"id":"linkoarts-rp","version":4,"roots":["runner"]}"#;
        let bytes = zip_of(&[("pack.json", bad_roots), ("runner/x.json", b"x")]);
        let (url, _) = serve(bytes.clone(), None);
        assert!(run(
            &pack_of_bytes(&pair, &bytes, 4, &url),
            &public,
            &cache,
            &package
        )
        .is_err());
        let bytes = zip_of(&[
            ("pack.json", manifest(5).as_bytes()),
            ("mods/Multi/rp/a.json", b"x"),
        ]);
        let (url, _) = serve(bytes.clone(), None);
        assert_eq!(
            run(
                &pack_of_bytes(&pair, &bytes, 4, &url),
                &public,
                &cache,
                &package
            )
            .unwrap_err(),
            "The server's RP pack is of another version than the server says."
        );
        std::fs::remove_dir_all(base).unwrap();
    }

    #[test]
    fn a_new_version_replaces_the_old_one_and_its_cache() {
        let (pair, public) = keys();
        let (base, cache, package) = folders("versions");
        let v3 = good_zip(3);
        let (url3, _) = serve(v3.clone(), None);
        run(
            &pack_of_bytes(&pair, &v3, 3, &url3),
            &public,
            &cache,
            &package,
        )
        .unwrap();
        // A damaged file in the cache under the new version's name is downloaded again.
        let v4 = zip_of(&[
            (
                "pack.json",
                br#"{"id":"linkoarts-rp","version":4,"roots":["mods/Multi/rp"]}"#,
            ),
            ("mods/Multi/rp/jobs.json", b"{}"),
        ]);
        let (url4, hits) = serve(v4.clone(), None);
        let p4 = pack_of_bytes(&pair, &v4, 4, &url4);
        std::fs::write(cache.join(cached_name(&p4)), b"not a zip").unwrap();
        run(&p4, &public, &cache, &package).unwrap();
        assert_eq!(hits.load(std::sync::atomic::Ordering::SeqCst), 1);
        assert!(installed(&package, &p4));
        assert_eq!(
            std::fs::read(package.join("mods/Multi/rp/jobs.json")).unwrap(),
            b"{}"
        );
        // v4 has no runner/rp: v3's goes.
        assert!(!package.join("runner/rp").exists());
        // Only v4 is kept.
        let kept: Vec<String> = std::fs::read_dir(&cache)
            .unwrap()
            .map(|e| e.unwrap().file_name().to_string_lossy().into_owned())
            .collect();
        assert_eq!(kept, [cached_name(&p4)]);
        std::fs::remove_dir_all(base).unwrap();
    }

    #[test]
    fn the_welcome_field_is_taken_only_when_well_formed() {
        let good = json!({"id":"linkoarts-rp","version":3,"url":"https://linkoarst-murchat.ru/linkoarts/online/pack/rp-3.zip","sha256":"AB".repeat(32),"size":1048576,"sig":"A".repeat(86) + "=="});
        let pack = pack_of(&good).unwrap();
        assert_eq!(pack.sha256, "ab".repeat(32));
        assert_eq!(pack_of(&Value::Null), None);
        for (key, value) in [
            ("id", json!("Bad Id")),
            ("version", json!(0)),
            ("url", json!("http://linkoarst-murchat.ru/rp.zip")),
            ("url", json!("file:///C:/x.zip")),
            ("sha256", json!("ab")),
            ("size", json!(0)),
            ("size", json!(5u64 << 30)),
            // The MurCHAT mirror serves packs up to 100 MB.
            ("size", json!((100u64 << 20) + 1)),
            ("sig", json!("AAAA")),
        ] {
            let mut v = good.clone();
            v[key] = value;
            assert_eq!(pack_of(&v), None, "{key}");
        }
        // HTTP to this PC is a test server.
        let mut v = good.clone();
        v["url"] = json!("http://127.0.0.1:8080/rp.zip");
        assert!(pack_of(&v).is_some());
    }

    #[test]
    fn the_signed_text_names_the_pack() {
        let pack = Pack {
            id: "linkoarts-rp".into(),
            version: 3,
            url: String::new(),
            sha256: "ab".repeat(32),
            size: 1048576,
            sig: String::new(),
        };
        assert_eq!(
            signed_text(&pack),
            format!(
                "linkoarts-pack\nlinkoarts-rp\n3\n{}\n1048576\n",
                "ab".repeat(32)
            )
        );
    }
}
