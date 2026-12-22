//! Signing in to MurCHAT through the browser, without the MurCHAT app (the owner's word of 22 Dec
//! 2026: a newcomer downloads only the launcher). The app's own link (`murchat.rs`, the pipe)
//! stays first: this is for a PC where MurCHAT is not running.
//!
//! The way in is OAuth 2.0's code with PKCE (S256) and a loopback return (RFC 8252), on MurCHAT's
//! server (`server/src/http/launcherAuth.ts`):
//! 1. The launcher listens on `http://127.0.0.1:<random port>/cb` and opens the browser on
//!    `/launcher/authorize`; the player signs in (or signs up) on MurCHAT's web page and answers
//!    «Allow LinkoArts Launcher to sign in?» with this PC's name.
//! 2. The browser comes back to the launcher with a one-time code (two minutes); the launcher
//!    checks its `state` and trades the code and its verifier for the launcher's key.
//!
//! When the browser is on another device or did not open: a short code (`XXXX-XXXX`) the player
//! types on MurCHAT's page, while the launcher asks the server every few seconds.
//!
//! The key (`ml_…`) is kept with DPAPI for this Windows user, never logged. It gives only a
//! one-time game token (as the app's `linkoarts.game_token`) and the player's name: no chat,
//! messages or files. «Sign out» forgets it and asks the server to revoke it; the player can also
//! revoke it in MurCHAT's settings, and then the next token asked answers `revoked`.

use serde_json::{json, Value};
use std::io::{Read, Write};
use std::net::{TcpListener, TcpStream};
use std::path::PathBuf;
use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::Mutex;
use std::time::{Duration, Instant};

use super::murchat::{dpapi, GameToken};

/// MurCHAT's server. A test launcher can be pointed at a test copy (`LINKOARTS_MURCHAT_URL`).
fn base() -> String {
    #[cfg(any(test, feature = "testbuild"))]
    if let Ok(url) = std::env::var("LINKOARTS_MURCHAT_URL") {
        let url = url.trim().trim_end_matches('/');
        if url.starts_with("https://") || url.starts_with("http://127.") {
            return url.to_owned();
        }
    }
    "https://linkoarst-murchat.ru".to_owned()
}

const APP: &str = "linkoarts";
/// How long the browser's way in is waited for (the page there lives ten minutes).
const BROWSER_WAIT: Duration = Duration::from_secs(10 * 60);

/// Where the sign-in is: `off`, `browser` (waiting for the browser), `code` (the short code is
/// shown), `checking` (the code is being traded), `on`, `failed` (with `error`).
#[derive(Clone, Default)]
struct Web {
    stage: &'static str,
    error: String,
    user_code: String,
    verify_url: String,
    me: Option<Value>,
}

static WEB: Mutex<Option<Web>> = Mutex::new(None);
/// The sign-in under way; a new one or Cancel makes the old one's thread stop.
static RUN: AtomicU64 = AtomicU64::new(0);

fn with<T>(f: impl FnOnce(&mut Web) -> T) -> T {
    let mut guard = WEB.lock().unwrap_or_else(|e| e.into_inner());
    let web = guard.get_or_insert_with(|| {
        let me = load_me().filter(|_| key_file().is_file());
        Web {
            stage: if me.is_some() { "on" } else { "off" },
            me,
            ..Web::default()
        }
    });
    f(web)
}

fn key_file() -> PathBuf {
    super::murchat::folder().join("browser-key.bin")
}

fn me_file() -> PathBuf {
    super::murchat::folder().join("browser-me.json")
}

fn load_key() -> Option<String> {
    let sealed = std::fs::read(key_file()).ok()?;
    String::from_utf8(dpapi::open(&sealed)?).ok()
}

fn load_me() -> Option<Value> {
    serde_json::from_str(&std::fs::read_to_string(me_file()).ok()?).ok()
}

fn keep(key: &str, me: &Value) -> Result<(), String> {
    let sealed = dpapi::seal(key.as_bytes()).ok_or("the key could not be sealed")?;
    std::fs::create_dir_all(super::murchat::folder()).map_err(|e| e.to_string())?;
    std::fs::write(key_file(), sealed).map_err(|e| e.to_string())?;
    let _ = std::fs::write(me_file(), me.to_string());
    Ok(())
}

fn forget() {
    let _ = std::fs::remove_file(key_file());
    let _ = std::fs::remove_file(me_file());
}

fn log(text: &str) {
    super::murchat::log_line(&format!("browser sign-in: {text}"));
}

/// Base64 without padding, URL-safe (PKCE's verifier, challenge and state).
pub(crate) fn b64url(bytes: &[u8]) -> String {
    const A: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    let mut out = String::new();
    for chunk in bytes.chunks(3) {
        let n = chunk
            .iter()
            .enumerate()
            .fold(0u32, |n, (i, b)| n | (u32::from(*b) << (16 - 8 * i)));
        for i in 0..=chunk.len() {
            out.push(A[((n >> (18 - 6 * i)) & 63) as usize] as char);
        }
    }
    out
}

fn random(bytes: usize) -> String {
    use ring::rand::SecureRandom;
    let mut buf = vec![0u8; bytes];
    ring::rand::SystemRandom::new()
        .fill(&mut buf)
        .expect("the system's random numbers");
    b64url(&buf)
}

/// PKCE's challenge for a verifier: SHA-256, base64url.
pub(crate) fn challenge_of(verifier: &str) -> String {
    b64url(ring::digest::digest(&ring::digest::SHA256, verifier.as_bytes()).as_ref())
}

/// `%`-encoding of a query's value.
fn enc(text: &str) -> String {
    text.bytes()
        .map(|b| match b {
            b'A'..=b'Z' | b'a'..=b'z' | b'0'..=b'9' | b'-' | b'_' | b'.' | b'~' => {
                (b as char).to_string()
            }
            _ => format!("%{b:02X}"),
        })
        .collect()
}

fn dec(text: &str) -> String {
    let bytes = text.as_bytes();
    let hex = |b: u8| (b as char).to_digit(16).map(|d| d as u8);
    let mut out = Vec::with_capacity(bytes.len());
    let mut i = 0;
    while i < bytes.len() {
        match bytes[i] {
            b'%' if i + 2 < bytes.len() => match (hex(bytes[i + 1]), hex(bytes[i + 2])) {
                (Some(h), Some(l)) => {
                    out.push(h * 16 + l);
                    i += 3;
                    continue;
                }
                _ => out.push(b'%'),
            },
            b'+' => out.push(b' '),
            b => out.push(b),
        }
        i += 1;
    }
    String::from_utf8_lossy(&out).into_owned()
}

/// The query of a request's target (`/cb?code=…&state=…`) as pairs.
fn query(target: &str) -> Vec<(String, String)> {
    target
        .split_once('?')
        .map(|(_, q)| q)
        .unwrap_or_default()
        .split('&')
        .filter_map(|p| p.split_once('='))
        .map(|(k, v)| (dec(k), dec(v)))
        .collect()
}

/// This PC's name for MurCHAT's question («Computer: …»).
fn device() -> String {
    std::env::var("COMPUTERNAME")
        .ok()
        .filter(|n| !n.trim().is_empty())
        .unwrap_or_else(|| "PC".to_owned())
}

fn agent() -> ureq::Agent {
    ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(15))
        .timeout(Duration::from_secs(30))
        .user_agent(crate::brand::USER_AGENT)
        .build()
}

/// A POST to MurCHAT's launcher API: the answer, or the server's error word (`invalid_grant`,
/// `authorization_pending`, `revoked`…), else what failed.
fn post(path: &str, body: &Value, key: Option<&str>) -> Result<Value, String> {
    let mut req = agent().post(&format!("{}/api/launcher/v1/{path}", base()));
    if let Some(key) = key {
        req = req.set("Authorization", &format!("Bearer {key}"));
    }
    match req.send_json(body.clone()) {
        Ok(r) => r.into_json::<Value>().map_err(|e| e.to_string()),
        // A MurCHAT server without the launcher's sign-in yet (its launcherAuth not turned on):
        // said as such, not as "Not found".
        Err(ureq::Error::Status(404, _)) => Err("unavailable".to_owned()),
        Err(ureq::Error::Status(code, r)) => Err(r
            .into_json::<Value>()
            .ok()
            .and_then(|v| v["error"].as_str().map(str::to_owned))
            .unwrap_or_else(|| format!("HTTP {code}"))),
        Err(e) => Err(format!("no connection to MurCHAT ({e})")),
    }
}

/// The player as the server says (`{ userId, username, discriminator, handle, avatarHash }`).
fn me_of(v: &Value) -> Option<Value> {
    let name = v["username"].as_str()?;
    Some(json!({
        "userId": v["userId"],
        "username": name,
        "discriminator": v["discriminator"],
        "handle": v["handle"],
    }))
}

fn signed(run: u64, answer: Result<Value, String>) {
    if RUN.load(Ordering::SeqCst) != run {
        return;
    }
    let done = answer.and_then(|v| {
        let key = v["key"]
            .as_str()
            .filter(|k| k.starts_with("ml_"))
            .ok_or("bad_answer")?;
        let me = me_of(&v["user"]).ok_or("bad_answer")?;
        keep(key, &me)?;
        Ok(me)
    });
    with(|w| match done {
        Ok(me) => {
            log("signed in");
            *w = Web {
                stage: "on",
                me: Some(me),
                ..Web::default()
            };
        }
        Err(error) => {
            log(&format!("failed: {error}"));
            w.stage = "failed";
            w.error = error;
        }
    });
}

/// The page the browser shows after coming back here.
fn page(ok: bool) -> String {
    let ru = crate::i18n::current() == crate::i18n::Locale::Ru;
    let (title, text) = match (ok, ru) {
        (true, true) => (
            "Готово",
            "Лаунчер LinkoArts входит в MurCHAT. Эту вкладку можно закрыть.",
        ),
        (true, false) => (
            "Done",
            "LinkoArts Launcher is signing in to MurCHAT. You can close this tab.",
        ),
        (false, true) => (
            "Вход отменён",
            "Лаунчер не вошёл. Эту вкладку можно закрыть.",
        ),
        (false, false) => (
            "Sign-in cancelled",
            "The launcher did not sign in. You can close this tab.",
        ),
    };
    format!(
        "<!doctype html><meta charset=\"utf-8\"><title>{title}</title><body style=\"font:16px system-ui;background:#111;color:#eee;padding:40px\"><h2>{title}</h2><p>{text}</p></body>"
    )
}

fn answer(stream: &mut TcpStream, status: &str, body: &str) {
    let _ = write!(
        stream,
        "HTTP/1.1 {status}\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: {}\r\nCache-Control: no-store\r\nReferrer-Policy: no-referrer\r\nConnection: close\r\n\r\n{body}",
        body.len()
    );
}

/// One request to the loopback port: its target (`/cb?…`), if it is a GET.
fn read_target(stream: &mut TcpStream) -> Option<String> {
    stream.set_read_timeout(Some(Duration::from_secs(5))).ok()?;
    let mut buf = Vec::new();
    let mut chunk = [0u8; 1024];
    while !buf.windows(4).any(|w| w == b"\r\n\r\n") && buf.len() < 8192 {
        let n = stream.read(&mut chunk).ok()?;
        if n == 0 {
            break;
        }
        buf.extend_from_slice(&chunk[..n]);
    }
    let text = String::from_utf8_lossy(&buf);
    let line = text.lines().next()?;
    let mut parts = line.split(' ');
    (parts.next()? == "GET").then(|| parts.next().map(str::to_owned))?
}

/// Opens MurCHAT's page in the player's browser. A test (or a test launcher with
/// `LINKOARTS_BROWSER_URL_FILE`) writes the address to that file instead, for a browser it drives.
fn open(url: &str) -> Result<(), String> {
    #[cfg(any(test, feature = "testbuild"))]
    if let Some(file) = std::env::var_os("LINKOARTS_BROWSER_URL_FILE") {
        return std::fs::write(file, url).map_err(|e| e.to_string());
    }
    crate::platform::open_url(url)
}

/// What came back to the loopback port, as the sign-in takes it.
#[derive(Debug, PartialEq)]
pub(crate) enum Back {
    /// Not the return (another path, another `state`): ignored, the wait goes on.
    Other,
    Denied,
    Code(String),
}

pub(crate) fn back_of(target: &str, state: &str) -> Back {
    let path = target.split('?').next().unwrap_or_default();
    if path != "/cb" {
        return Back::Other;
    }
    let q = query(target);
    let get = |k: &str| q.iter().find(|(n, _)| n == k).map(|(_, v)| v.as_str());
    if get("state") != Some(state) {
        return Back::Other;
    }
    if get("error").is_some() {
        return Back::Denied;
    }
    match get("code") {
        Some(code) if !code.is_empty() && code.len() <= 256 => Back::Code(code.to_owned()),
        _ => Back::Other,
    }
}

/// «Sign in in the browser»: opens MurCHAT's page and waits for the browser to come back.
pub(crate) fn begin_browser(changed: impl Fn() + Send + 'static) -> Result<(), String> {
    let run = RUN.fetch_add(1, Ordering::SeqCst) + 1;
    let listener = TcpListener::bind("127.0.0.1:0").map_err(|e| e.to_string())?;
    let port = listener.local_addr().map_err(|e| e.to_string())?.port();
    listener.set_nonblocking(true).map_err(|e| e.to_string())?;
    let verifier = random(32);
    let state = random(24);
    let redirect = format!("http://127.0.0.1:{port}/cb");
    let url = format!(
        "{}/launcher/authorize?app={APP}&redirect_uri={}&state={state}&code_challenge={}&code_challenge_method=S256&device={}",
        base(),
        enc(&redirect),
        challenge_of(&verifier),
        enc(&device()),
    );
    with(|w| {
        w.stage = "browser";
        w.error.clear();
        w.user_code.clear();
    });
    open(&url)?;
    log(&format!("the browser opened, waiting on port {port}"));
    std::thread::spawn(move || {
        let until = Instant::now() + BROWSER_WAIT;
        while Instant::now() < until && RUN.load(Ordering::SeqCst) == run {
            let Ok((mut stream, _)) = listener.accept() else {
                std::thread::sleep(Duration::from_millis(200));
                continue;
            };
            let _ = stream.set_nonblocking(false);
            let Some(target) = read_target(&mut stream) else {
                continue;
            };
            match back_of(&target, &state) {
                Back::Other => answer(&mut stream, "404 Not Found", ""),
                Back::Denied => {
                    answer(&mut stream, "200 OK", &page(false));
                    if RUN.load(Ordering::SeqCst) == run {
                        with(|w| {
                            w.stage = "failed";
                            w.error = "denied".into();
                        });
                    }
                    changed();
                    return;
                }
                Back::Code(code) => {
                    answer(&mut stream, "200 OK", &page(true));
                    with(|w| w.stage = "checking");
                    changed();
                    let body = json!({
                        "grant_type": "authorization_code",
                        "code": code,
                        "code_verifier": verifier,
                        "redirect_uri": redirect,
                    });
                    signed(run, post("token", &body, None));
                    changed();
                    return;
                }
            }
        }
        if RUN.load(Ordering::SeqCst) == run {
            with(|w| {
                w.stage = "failed";
                w.error = "expired".into();
            });
            changed();
        }
    });
    Ok(())
}

/// «Enter a code on the site»: a short code to type on MurCHAT's page; the server is asked until
/// it is answered there.
pub(crate) fn begin_code(changed: impl Fn() + Send + 'static) -> Result<(), String> {
    let run = RUN.fetch_add(1, Ordering::SeqCst) + 1;
    let v = post("device", &json!({ "app": APP, "device": device() }), None)?;
    let device_code = v["device_code"].as_str().ok_or("bad_answer")?.to_owned();
    let user_code = v["user_code"].as_str().ok_or("bad_answer")?.to_owned();
    let verify_url = v["verification_uri"]
        .as_str()
        .unwrap_or_default()
        .to_owned();
    let mut interval = v["interval"].as_u64().unwrap_or(5).clamp(2, 30);
    let lives = v["expires_in"].as_u64().unwrap_or(300).clamp(30, 900);
    with(|w| {
        w.stage = "code";
        w.error.clear();
        w.user_code = user_code;
        w.verify_url = verify_url;
    });
    std::thread::spawn(move || {
        let until = Instant::now() + Duration::from_secs(lives);
        while Instant::now() < until {
            std::thread::sleep(Duration::from_secs(interval));
            if RUN.load(Ordering::SeqCst) != run {
                return;
            }
            let body = json!({ "grant_type": "device_code", "device_code": device_code });
            match post("token", &body, None) {
                Err(e) if e == "authorization_pending" => {}
                Err(e) if e == "slow_down" => interval += 5,
                Err(e) if e.starts_with("no connection") => {}
                other => {
                    signed(run, other);
                    changed();
                    return;
                }
            }
        }
        if RUN.load(Ordering::SeqCst) == run {
            with(|w| {
                w.stage = "failed";
                w.error = "expired".into();
                w.user_code.clear();
            });
            changed();
        }
    });
    Ok(())
}

/// Cancel: the sign-in under way stops.
pub(crate) fn cancel() {
    RUN.fetch_add(1, Ordering::SeqCst);
    with(|w| {
        if w.stage != "on" {
            *w = Web {
                stage: "off",
                ..Web::default()
            };
        }
    });
}

/// Sign out: the key is forgotten here and revoked on the server.
pub(crate) fn sign_out() {
    RUN.fetch_add(1, Ordering::SeqCst);
    if let Some(key) = load_key() {
        std::thread::spawn(move || {
            let _ = post("revoke", &json!({}), Some(&key));
        });
    }
    forget();
    with(|w| {
        *w = Web {
            stage: "off",
            ..Web::default()
        }
    });
    log("signed out");
}

/// Whether the launcher signed in through the browser.
pub(crate) fn signed_in() -> bool {
    with(|w| w.stage == "on" && w.me.is_some())
}

/// A one-time game token for `server` with the launcher's key. `not_signed_in` without one;
/// `revoked` when the player took it away in MurCHAT (the launcher is signed out then).
pub(crate) fn game_token(server: &str) -> Result<GameToken, String> {
    let key = load_key().ok_or("not_signed_in")?;
    match post("game_token", &json!({ "server": server }), Some(&key)) {
        Ok(v) => super::murchat::game_token_of(&v, server),
        Err(e) if e == "revoked" => {
            forget();
            with(|w| {
                *w = Web {
                    stage: "failed",
                    error: "revoked".into(),
                    ..Web::default()
                }
            });
            Err(e)
        }
        Err(e) => Err(e),
    }
}

/// The window's view: the stage, the short code and its page, who is signed in.
pub(crate) fn view() -> Value {
    with(|w| {
        json!({
            "stage": w.stage,
            "error": w.error,
            "user_code": (!w.user_code.is_empty()).then_some(&w.user_code),
            "verify_url": (!w.verify_url.is_empty()).then_some(&w.verify_url),
            "me": w.me.as_ref().map(|m| json!({
                "name": m["username"],
                "tag": m["discriminator"],
                "handle": m["handle"],
            })),
        })
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn pkce_challenge_is_rfc7636s() {
        // RFC 7636, appendix B.
        assert_eq!(
            challenge_of("dBjftJeZ4CVP-mB92K27uhbUJU1p1r_wW1gFWFOEjXk"),
            "E9Melhoa2OwvFrEMTJguCHaoeK1t8URWbuGJSstw-cM"
        );
        assert_eq!(b64url(b"f"), "Zg");
        assert_eq!(b64url(b"fo"), "Zm8");
        assert_eq!(b64url(b"foo"), "Zm9v");
        assert_eq!(random(32).len(), 43);
    }

    #[test]
    fn only_the_return_with_our_state_is_taken() {
        let state = "abcdefghijklmnopqrstuvwx";
        assert_eq!(
            back_of(&format!("/cb?code=xyz&state={state}"), state),
            Back::Code("xyz".into())
        );
        assert_eq!(
            back_of("/cb?code=xyz&state=someone_elses_state_123", state),
            Back::Other
        );
        assert_eq!(
            back_of(&format!("/other?code=xyz&state={state}"), state),
            Back::Other
        );
        assert_eq!(
            back_of(&format!("/cb?error=access_denied&state={state}"), state),
            Back::Denied
        );
        assert_eq!(back_of(&format!("/cb?state={state}"), state), Back::Other);
        assert_eq!(back_of("/favicon.ico", state), Back::Other);
    }

    #[test]
    fn query_values_are_decoded() {
        assert_eq!(
            query("/cb?a=1%2F2&b=x+y&c=%zz"),
            vec![
                ("a".into(), "1/2".into()),
                ("b".into(), "x y".into()),
                ("c".into(), "%zz".into())
            ]
        );
        assert_eq!(
            enc("http://127.0.0.1:5/cb"),
            "http%3A%2F%2F127.0.0.1%3A5%2Fcb"
        );
    }

    /// The whole way in against MurCHAT's test copy (D:\\claude-build\\murchat-browser-login, test/run.sh):
    /// `LINKOARTS_MURCHAT_URL=http://127.0.0.2:7795`, `LINKOARTS_TEST_SESSION=<a session token there>`,
    /// `cargo test -- --ignored the_browsers_way_in_against_the_test_copy`. The test plays the browser.
    #[test]
    #[ignore]
    fn the_browsers_way_in_against_the_test_copy() {
        let session =
            std::env::var("LINKOARTS_TEST_SESSION").expect("a session token of the test copy");
        let dir = std::env::temp_dir().join(format!("linko-web-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let url_file = dir.join("url.txt");
        std::env::set_var("LINKOARTS_BROWSER_URL_FILE", &url_file);
        begin_browser(|| {}).unwrap();
        let url = std::fs::read_to_string(&url_file).unwrap();
        assert!(
            url.contains("code_challenge_method=S256")
                && url.contains("redirect_uri=http%3A%2F%2F127.0.0.1%3A")
        );
        let browser = ureq::AgentBuilder::new().redirects(0).build();
        // MurCHAT checks the link and sends the browser to its web page.
        let to_web = browser.get(&url).call().unwrap();
        let location = to_web.header("location").unwrap().to_owned();
        let id = location.rsplit_once("#launcher=").unwrap().1.to_owned();
        // The player allows it there: the page sends the browser back here with the code.
        let approve: Value = browser
            .post(&format!("{}/api/launcher/v1/approve", base()))
            .set("Authorization", &format!("Bearer {session}"))
            .send_json(json!({ "id": id, "allow": true }))
            .unwrap()
            .into_json()
            .unwrap();
        let back = approve["redirect"].as_str().unwrap().to_owned();
        assert!(back.starts_with("http://127.0.0.1:"));
        // A return with another state is ignored, the wait goes on.
        let forged = back.replace("state=", "state=x");
        assert!(browser.get(&forged).call().is_err());
        assert_eq!(with(|w| w.stage), "browser");
        let page = browser.get(&back).call().unwrap().into_string().unwrap();
        assert!(page.contains("LinkoArts"));
        let until = Instant::now() + Duration::from_secs(20);
        while !signed_in() && Instant::now() < until {
            std::thread::sleep(Duration::from_millis(100));
        }
        assert!(signed_in(), "{}", with(|w| w.error.clone()));
        assert!(load_key().is_some_and(|k| k.starts_with("ml_")));
        // The key gets a game token; sign out revokes it.
        let token = game_token("official").unwrap();
        assert_eq!(token.server, "official");
        let key = load_key().unwrap();
        sign_out();
        std::thread::sleep(Duration::from_secs(2));
        assert_eq!(
            post("game_token", &json!({ "server": "official" }), Some(&key)).unwrap_err(),
            "revoked"
        );
        assert!(!signed_in());
    }
}
