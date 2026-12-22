//! The MurCHAT mirror of LinkoArts' newest files: taken only when GitHub failed.
//!
//! The MurCHAT server keeps one copy of the newest launcher, build and mods, as the signed list
//! `mirror-manifest.json` says (made and signed by GitHub Actions in linkoovosh/LA-Port
//! with a key only it has; the public half is below). A file is taken from the mirror only when
//! its download from GitHub (or GitHub's list of releases) failed, only if the list's ed25519
//! signature holds, the list is not older than one this launcher already saw, and the file's
//! size and SHA-256 are the list's. The server serves two downloads at a time and one per
//! address: files are fetched one at a time, a 503 waits its Retry-After, and a broken
//! download goes on from where it stopped (Range).

use std::io::Read;
use std::path::Path;
use std::sync::Mutex;
use std::time::{Duration, Instant};

use serde_json::Value;

/// Where the mirror is.
pub(crate) const BASE: &str = "https://linkoarst-murchat.ru/linkoarts/mirror/";

/// The public keys a list may be signed for (ed25519, raw); each private half is the secret
/// MIRROR_SIGNING_KEY of a repository of the build, which only its Actions read:
/// linkoovosh/LinkoArts-build's (the lists before the move), and linkoovosh/LA-Port's, made for
/// the move of 21 Dec 2026 (the old private half was not at hand to copy).
pub(crate) const PUBLIC_KEYS: [&str; 2] = [
    "Ey4XA/GoaVrfe//hjEB/xT63UwJ8qh2hKiu9B2JDbR4=",
    "0pb8ekQn4LA/xdUl4LIcXzOVYHa+WULiXygNO5PU3KI=",
];

/// [`PUBLIC_KEYS`], raw.
pub(crate) fn public_keys() -> Vec<Vec<u8>> {
    PUBLIC_KEYS
        .iter()
        .map(|key| base64(key).expect("the public key is base64"))
        .collect()
}

/// Whether `sig` is an ed25519 signature of `message` by one of `keys`.
pub(crate) fn signed_by_one_of(message: &[u8], sig: &[u8], keys: &[Vec<u8>]) -> bool {
    keys.iter().any(|key| {
        ring::signature::UnparsedPublicKey::new(&ring::signature::ED25519, key)
            .verify(message, sig)
            .is_ok()
    })
}

/// How long a waiting turn at the mirror may last in all (it serves two at a time).
const MOST_WAIT: Duration = Duration::from_secs(15 * 60);

/// A file the mirror keeps.
#[derive(Clone, Debug, PartialEq)]
pub(crate) struct Item {
    pub id: String,
    pub tag: String,
    pub file: String,
    pub size: u64,
    pub sha256: String,
}

impl Item {
    fn url(&self) -> String {
        format!("{BASE}{}/{}", self.id.replace(':', "%3A"), self.file)
    }
}

/// The list last read and checked, and when.
static LIST: Mutex<Option<(Instant, Vec<Item>)>> = Mutex::new(None);

/// The newest version of each mod checked with a series of the build (`"v0.49"`), by the mod's
/// name in the list (`kerosene-solo`, `vise`): the list's `tested`, the owner's word of 20 Dec
/// 2026 ("the launcher installs nothing newer"). Lists made before it have none.
pub(crate) type Tested =
    std::collections::BTreeMap<String, std::collections::BTreeMap<String, String>>;

/// The `tested` of the list last read, and when it was asked for (a failure too: the mirror is
/// not asked again for ten minutes, a start does not wait on it every time).
static TESTED: Mutex<Option<(Instant, Option<Tested>)>> = Mutex::new(None);

/// How long the `tested` read (or a failure to read it) is taken as it is.
const TESTED_FRESH: Duration = Duration::from_secs(600);

/// The list's `tested`, from a list whose signature held: series to (name, tag), with only plain
/// names and tags; anything else in it is left out.
fn tested_of(value: &Value) -> Tested {
    let plain = |s: &str| {
        !s.is_empty()
            && s.len() <= 60
            && s.bytes()
                .all(|b| b.is_ascii_alphanumeric() || b"._-".contains(&b))
    };
    let mut tested = Tested::new();
    for (series, mods) in value["tested"].as_object().into_iter().flatten() {
        let Some(mods) = mods.as_object() else {
            continue;
        };
        let mods: std::collections::BTreeMap<String, String> = mods
            .iter()
            .filter_map(|(name, tag)| Some((name.clone(), tag.as_str()?.to_owned())))
            .filter(|(name, tag)| plain(name) && plain(tag))
            .collect();
        if plain(series) {
            tested.insert(series.clone(), mods);
        }
    }
    tested
}

/// The mirror's `tested` (none when the mirror cannot be read or its list has none).
pub(crate) fn tested() -> Option<Tested> {
    if let Some((at, tested)) = TESTED.lock().unwrap().as_ref() {
        if at.elapsed() < TESTED_FRESH {
            return tested.clone();
        }
    }
    let tested = list().ok().and_then(|_| {
        TESTED
            .lock()
            .unwrap()
            .as_ref()
            .and_then(|(_, tested)| tested.clone())
    });
    TESTED
        .lock()
        .unwrap()
        .replace((Instant::now(), tested.clone()));
    tested
}

fn agent() -> ureq::Agent {
    ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(20))
        .timeout_read(Duration::from_secs(90))
        .user_agent(crate::brand::USER_AGENT)
        .build()
}

/// The mirror's file `id` (`launcher`, `build`, `mod:<id>`), from its checked list.
pub(crate) fn item(id: &str) -> Result<Item, String> {
    let items = list()?;
    items
        .into_iter()
        .find(|item| item.id == id)
        .ok_or_else(|| format!("the MurCHAT mirror has no {id}"))
}

fn list() -> Result<Vec<Item>, String> {
    if let Some((at, items)) = LIST.lock().unwrap().as_ref() {
        if at.elapsed() < Duration::from_secs(60) {
            return Ok(items.clone());
        }
    }
    let json = get_small(&format!("{BASE}mirror-manifest.json"))?;
    let sig = get_small(&format!("{BASE}mirror-manifest.sig"))?;
    let items = checked(&json, &sig, seen().as_deref())?;
    LIST.lock()
        .unwrap()
        .replace((Instant::now(), items.1.clone()));
    // Its `tested`, now that the signature held.
    let tested = serde_json::from_slice::<Value>(&json)
        .ok()
        .map(|value| tested_of(&value))
        .filter(|tested| !tested.is_empty());
    TESTED.lock().unwrap().replace((Instant::now(), tested));
    remember_seen(&items.0);
    Ok(items.1)
}

fn get_small(url: &str) -> Result<Vec<u8>, String> {
    let response = agent()
        .get(url)
        .call()
        .map_err(|error| format!("the MurCHAT mirror could not be reached: {error}"))?;
    let mut bytes = Vec::new();
    response
        .into_reader()
        .take(256 * 1024)
        .read_to_end(&mut bytes)
        .map_err(|error| format!("the MurCHAT mirror's list broke off: {error}"))?;
    Ok(bytes)
}

/// The list's items, if its signature holds and it is well formed and not older than `seen`
/// (a mirror handing out an older list is refused: no going back to an older build). Returns
/// the list's `generated` too.
fn checked(json: &[u8], sig: &[u8], seen: Option<&str>) -> Result<(String, Vec<Item>), String> {
    let sig = std::str::from_utf8(sig).map_err(|_| "the mirror's signature is not text")?;
    let sig = base64(sig.trim()).ok_or("the mirror's signature is not base64")?;
    if !signed_by_one_of(json, &sig, &public_keys()) {
        return Err(msg_str!("the MurCHAT mirror's list is not signed by LinkoArts").into());
    }
    let value: Value =
        serde_json::from_slice(json).map_err(|error| format!("the mirror's list: {error}"))?;
    if value["version"].as_u64() != Some(1) {
        return Err(msg_str!("the mirror's list is of another version").into());
    }
    let generated = value["generated"].as_str().unwrap_or_default().to_owned();
    if generated.len() != 20 || !generated.ends_with('Z') {
        return Err(msg_str!("the mirror's list has no date").into());
    }
    if seen.is_some_and(|seen| generated.as_str() < seen) {
        return Err(msg_str!("the MurCHAT mirror's list is older than one already seen").into());
    }
    let mut items = Vec::new();
    for v in value["items"]
        .as_array()
        .ok_or("the mirror's list has no items")?
    {
        let item = Item {
            id: v["id"].as_str().unwrap_or_default().to_owned(),
            tag: v["tag"].as_str().unwrap_or_default().to_owned(),
            file: v["file"].as_str().unwrap_or_default().to_owned(),
            size: v["size"].as_u64().unwrap_or(0),
            sha256: v["sha256"].as_str().unwrap_or_default().to_owned(),
        };
        let id_ok = item.id == "launcher"
            || item.id == "build"
            || item.id.strip_prefix("mod:").is_some_and(|m| {
                !m.is_empty()
                    && m.len() <= 40
                    && m.bytes()
                        .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'-')
            });
        let file_ok = !item.file.is_empty()
            && item.file.len() <= 120
            && !item.file.starts_with('.')
            && item
                .file
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b"._-".contains(&b));
        let sha_ok = item.sha256.len() == 64
            && item
                .sha256
                .bytes()
                .all(|b| b.is_ascii_digit() || (b'a'..=b'f').contains(&b));
        if !id_ok || !file_ok || !sha_ok || item.size == 0 || item.size > 1 << 30 {
            return Err(msg!("the mirror's list has a bad item: {id}", id = item.id));
        }
        items.push(item);
    }
    Ok((generated, items))
}

fn seen_file() -> std::path::PathBuf {
    if cfg!(test) {
        return std::env::temp_dir().join(format!("linkoarts-mirror-seen-{}", std::process::id()));
    }
    crate::default_workspace().join("mirror-seen.txt")
}

fn seen() -> Option<String> {
    std::fs::read_to_string(seen_file())
        .ok()
        .map(|s| s.trim().to_owned())
        .filter(|s| !s.is_empty())
}

fn remember_seen(generated: &str) {
    if seen().as_deref().is_none_or(|s| generated > s) {
        let _ = std::fs::write(seen_file(), generated);
    }
}

/// Whether downloads ask the mirror first and GitHub only when it cannot give the file at once:
/// the online launcher (the owner, 22 Dec 2026: a new player gets everything from the mirror).
/// The single-player launcher keeps GitHub first, the mirror when GitHub fails.
pub(crate) fn first() -> bool {
    !crate::brand::SP
}

/// How a download from the mirror takes a busy or slow mirror: `Wait` its turn (the fallback
/// after GitHub failed), or give up `Quick`ly so GitHub is asked instead (mirror first): a busy
/// mirror (503) at once, one slower than [`QUICK_SLOWEST`] after [`QUICK_JUDGED_AFTER`].
#[derive(Clone, Copy, PartialEq, Eq)]
pub(crate) enum Patience {
    Wait,
    Quick,
}

/// A mirror-first download slower than this (bytes a second, on average) goes to GitHub.
const QUICK_SLOWEST: f64 = 300.0 * 1024.0;
const QUICK_JUDGED_AFTER: Duration = Duration::from_secs(30);

/// Fetches `item` from the mirror into memory: one download at a time, waiting a busy
/// mirror's turn, going on from where a broken one stopped; its size and SHA-256 checked.
pub(crate) fn fetch(item: &Item) -> Result<Vec<u8>, String> {
    fetch_patient(item, Patience::Wait)
}

/// [`fetch`] with its [`Patience`].
pub(crate) fn fetch_patient(item: &Item, patience: Patience) -> Result<Vec<u8>, String> {
    let mut bytes = Vec::with_capacity(item.size as usize);
    fetch_with(item, patience, &|| false, &mut |chunk, _| {
        bytes.extend_from_slice(chunk);
        Ok(())
    })?;
    Ok(bytes)
}

/// [`fetch`] into the file `to` (the build's ZIP), saying how far it got; `stopped` ends it.
pub(crate) fn fetch_to(
    item: &Item,
    to: &Path,
    patience: Patience,
    stopped: &dyn Fn() -> bool,
    progress: &mut dyn FnMut(u64, u64),
) -> Result<(), String> {
    use std::io::Write;
    let mut file = std::fs::File::create(to)
        .map_err(|error| crate::launcher::cleanup::cannot_write(to, &error))?;
    let size = item.size;
    fetch_with(item, patience, stopped, &mut |chunk, got| {
        file.write_all(chunk)
            .map_err(|error| crate::launcher::cleanup::cannot_write(to, &error))?;
        progress(got, size);
        Ok(())
    })?;
    file.sync_all()
        .map_err(|error| crate::launcher::cleanup::cannot_write(to, &error))
}

/// What takes each piece of a download, and how much has come in all.
type Take<'a> = dyn FnMut(&[u8], u64) -> Result<(), String> + 'a;

/// One download at a time across the launcher: the mirror counts one per address.
static ONE_AT_A_TIME: Mutex<()> = Mutex::new(());

fn fetch_with(
    item: &Item,
    patience: Patience,
    stopped: &dyn Fn() -> bool,
    take: &mut Take<'_>,
) -> Result<(), String> {
    let _turn = ONE_AT_A_TIME.lock().unwrap_or_else(|e| e.into_inner());
    let started = Instant::now();
    let mut hash = ring::digest::Context::new(&ring::digest::SHA256);
    let mut got = 0u64;
    let mut breaks = 0;
    let mut etag: Option<String> = None;
    let mut buffer = vec![0u8; 256 * 1024];
    while got < item.size {
        if stopped() {
            return Err("stopped".into());
        }
        let mut request = agent().get(&item.url());
        if got > 0 {
            request = request.set("Range", &format!("bytes={got}-"));
            // The same file only: a mirror that moved to a newer one sends it whole (200).
            if let Some(tag) = &etag {
                request = request.set("If-Range", tag);
            }
        }
        let response = match request.call() {
            Ok(response) => response,
            // Busy, mirror first: GitHub at once instead of a wait.
            Err(ureq::Error::Status(503, _)) if patience == Patience::Quick => {
                return Err(msg_str!("the MurCHAT mirror is busy").into());
            }
            Err(ureq::Error::Status(503, response)) => {
                // Two are downloading: wait the turn the mirror says.
                let wait = response
                    .header("Retry-After")
                    .and_then(|v| v.trim().parse::<u64>().ok())
                    .unwrap_or(15)
                    .clamp(5, 60);
                if started.elapsed() + Duration::from_secs(wait) > MOST_WAIT {
                    return Err(msg_str!("the MurCHAT mirror stayed busy").into());
                }
                for _ in 0..wait {
                    if stopped() {
                        return Err("stopped".into());
                    }
                    std::thread::sleep(Duration::from_secs(1));
                }
                continue;
            }
            Err(error) => return Err(msg!("the MurCHAT mirror could not be reached: {error}")),
        };
        if got > 0 && response.status() != 206 {
            // It did not go on from where it stopped (the file changed): the next try starts over.
            return Err(msg_str!("the MurCHAT mirror did not resume the download").into());
        }
        if etag.is_none() {
            etag = response.header("ETag").map(str::to_owned);
        }
        let mut reader = response.into_reader().take(item.size - got);
        loop {
            match reader.read(&mut buffer) {
                Ok(0) => break,
                Ok(n) => {
                    hash.update(&buffer[..n]);
                    got += n as u64;
                    take(&buffer[..n], got)?;
                    if stopped() {
                        return Err("stopped".into());
                    }
                    let elapsed = started.elapsed();
                    if patience == Patience::Quick
                        && elapsed >= QUICK_JUDGED_AFTER
                        && (got as f64) < QUICK_SLOWEST * elapsed.as_secs_f64()
                    {
                        return Err(msg!(
                            "the MurCHAT mirror is too slow here ({speed} KB/s)",
                            speed = format!("{:.0}", got as f64 / 1024.0 / elapsed.as_secs_f64())
                        ));
                    }
                }
                Err(_) => {
                    breaks += 1;
                    if breaks > 5 {
                        return Err(msg_str!(
                            "the download from the MurCHAT mirror kept breaking off"
                        )
                        .into());
                    }
                    break;
                }
            }
        }
    }
    let sha = hex(hash.finish().as_ref());
    if got != item.size || sha != item.sha256 {
        // The mirror may have just moved to a newer list: read it again next time.
        LIST.lock().unwrap().take();
        return Err(
            msg_str!("the file from the MurCHAT mirror did not match the signed list").into(),
        );
    }
    Ok(())
}

fn hex(bytes: &[u8]) -> String {
    bytes.iter().map(|b| format!("{b:02x}")).collect()
}

pub(crate) fn base64(text: &str) -> Option<Vec<u8>> {
    let mut out = Vec::new();
    let mut acc = 0u32;
    let mut bits = 0;
    for c in text.bytes() {
        let v = match c {
            b'A'..=b'Z' => c - b'A',
            b'a'..=b'z' => c - b'a' + 26,
            b'0'..=b'9' => c - b'0' + 52,
            b'+' => 62,
            b'/' => 63,
            b'=' => break,
            b'\r' | b'\n' => continue,
            _ => return None,
        };
        acc = (acc << 6) | v as u32;
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push((acc >> bits) as u8);
            acc &= (1 << bits) - 1;
        }
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn a_list_signed_by_either_key_holds_and_by_another_does_not() {
        use ring::signature::KeyPair as _;
        let rng = ring::rand::SystemRandom::new();
        let pair = |_: u8| {
            let pkcs8 = ring::signature::Ed25519KeyPair::generate_pkcs8(&rng).unwrap();
            ring::signature::Ed25519KeyPair::from_pkcs8(pkcs8.as_ref()).unwrap()
        };
        let (old, new, stranger) = (pair(0), pair(1), pair(2));
        let keys = vec![
            old.public_key().as_ref().to_vec(),
            new.public_key().as_ref().to_vec(),
        ];
        let list = br#"{"version":1}"#;
        for signer in [&old, &new] {
            assert!(signed_by_one_of(list, signer.sign(list).as_ref(), &keys));
            // A changed list does not hold.
            assert!(!signed_by_one_of(b"{}", signer.sign(list).as_ref(), &keys));
        }
        assert!(!signed_by_one_of(list, stranger.sign(list).as_ref(), &keys));
        // The list of the old key still holds with both keys known (the test files).
        assert!(checked(JSON.as_bytes(), SIG.as_bytes(), None).is_ok());
    }

    #[test]
    fn the_lists_tested_keeps_plain_names_and_tags_only() {
        let value: Value = serde_json::from_str(
            r#"{"version":1,"tested":{"v0.49":{"vise":"v0.9.1","kerosene-solo":"v0.11.1-alpha","bad name":"v1","x":"../up","n":3},"../x":{"a":"b"},"v0.50":"no"}}"#,
        )
        .unwrap();
        let tested = tested_of(&value);
        assert_eq!(tested.len(), 1);
        let mods = &tested["v0.49"];
        assert_eq!(mods.len(), 2);
        assert_eq!(mods["vise"], "v0.9.1");
        assert_eq!(mods["kerosene-solo"], "v0.11.1-alpha");
        // A list made before it: none.
        assert!(tested_of(&serde_json::from_str(r#"{"version":1}"#).unwrap()).is_empty());
    }

    /// A list signed by the real key in GitHub Actions (taken from the first run).
    const JSON: &str = include_str!("../tests/mirror-manifest.json");
    const SIG: &str = include_str!("../tests/mirror-manifest.sig");

    #[test]
    fn the_signed_list_holds_and_a_changed_one_does_not() {
        let (generated, items) = checked(JSON.as_bytes(), SIG.as_bytes(), None).unwrap();
        assert!(generated.ends_with('Z'));
        assert!(items
            .iter()
            .any(|i| i.id == "build" && i.file == "LinkoArts-build.zip"));
        assert!(items.iter().any(|i| i.id == "launcher"));
        assert!(!items.iter().any(|i| i.id == "mod:menyoo"));
        let changed = JSON.replacen("LinkoArts-build.zip", "LinkoArts-build.zap", 1);
        assert!(checked(changed.as_bytes(), SIG.as_bytes(), None).is_err());
        assert!(checked(JSON.as_bytes(), b"AAAA", None).is_err());
    }

    #[test]
    fn an_older_list_than_one_seen_is_refused() {
        assert!(checked(
            JSON.as_bytes(),
            SIG.as_bytes(),
            Some("2099-01-01T00:00:00Z")
        )
        .is_err());
        assert!(checked(
            JSON.as_bytes(),
            SIG.as_bytes(),
            Some("2020-01-01T00:00:00Z")
        )
        .is_ok());
    }

    #[test]
    fn an_item_url_escapes_the_mod_colon() {
        let item = Item {
            id: "mod:kerosene".into(),
            tag: "v1".into(),
            file: "Kerosene-1-larp.zip".into(),
            size: 1,
            sha256: "0".repeat(64),
        };
        assert_eq!(
            item.url(),
            format!("{BASE}mod%3Akerosene/Kerosene-1-larp.zip")
        );
    }

    /// The live mirror: its signed list holds and a small file comes whole (by hand: it uses
    /// the network and a turn at the MurCHAT server).
    #[test]
    #[ignore = "uses the live MurCHAT mirror"]
    fn the_live_mirror_hands_out_a_checked_file() {
        let item = item("mod:vicemon").expect("the mirror's list");
        let bytes = fetch(&item).expect("the file");
        assert_eq!(bytes.len() as u64, item.size);
        for id in ["launcher", "build", "mod:kerosene", "mod:kerosene-multi"] {
            assert!(super::item(id).is_ok(), "{id}");
        }
        assert!(super::item("mod:menyoo").is_err());
    }

    #[test]
    fn base64_reads_the_key() {
        for key in PUBLIC_KEYS {
            assert_eq!(base64(key).unwrap().len(), 32, "{key}");
        }
        assert_eq!(public_keys().len(), 2);
        assert_eq!(base64("Zm9vYmFy").unwrap(), b"foobar");
    }
}
