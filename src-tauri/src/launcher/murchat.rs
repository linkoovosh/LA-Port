//! MurCHAT and the launcher: the player's MurCHAT for PC on this computer, through its local
//! channel `\\.\pipe\murchat-rpc`, as agreed with the MurCHAT project (its
//! `docs/launcher-integration.md`, §2 and §4a). The launcher never sees the account's password
//! or token: MurCHAT asks the player once ("Allow LinkoArts Launcher?") and gives this launcher
//! its own key, kept here with Windows' DPAPI for this Windows user only.
//!
//! What it gives the player:
//! - the MurCHAT name as the multiplayer name (`handle`, Latin, 2-20 characters);
//! - the friends and whether they are online or playing;
//! - a party: friends picked in the launcher (or in F10) are invited as soon as the game has a
//!   lobby; the invite comes to them in MurCHAT with a Join button, which hands the lobby to
//!   their launcher (`invite.accepted`) or opens `linkoarts://join?lobby=...`;
//! - the status in MurCHAT: "Playing LinkoArts build · Lobby 3/8".
//!
//! The channel is lines of JSON: `{id, cmd, args}` -> `{id, ok, data | error}`, and events
//! `{evt, data}`. Everything here runs on one thread of its own; the window reads [`view`].

use serde_json::{json, Value};
use std::collections::BTreeMap;
use std::path::PathBuf;
use std::sync::Mutex;
use std::time::{Duration, Instant};

#[cfg(not(feature = "testbuild"))]
const PIPE: &str = r"\\.\pipe\murchat-rpc";
#[cfg(not(feature = "testbuild"))]
const SCHEME: &str = "linkoarts";
// A test launcher talks to a test MurCHAT (its own channel) and has its own links.
#[cfg(feature = "testbuild")]
const PIPE: &str = r"\\.\pipe\murchat-rpc-test";
#[cfg(feature = "testbuild")]
const SCHEME: &str = "linkoarts-test";
const GAME: &str = "LinkoArts build";

/// One friend, as MurCHAT says and as the party has them.
#[derive(Clone, Debug, Default, PartialEq)]
struct Friend {
    id: String,
    name: String,
    handle: String,
    /// `online`, `idle`, `dnd` or `offline`.
    status: String,
    /// Playing LinkoArts build now.
    playing: bool,
    joinable: bool,
    /// Changes when the friend changes their picture (`None`: none).
    avatar_hash: Option<String>,
    /// Not a friend: someone from a MurCHAT server both are on, playing now (the server's name).
    via: String,
}

/// An invite taken in MurCHAT, as it goes: `ask` (the window asks the player), `installing`
/// (what the multiplayer needs is being got), `ready` (the lobby is in; the window starts the
/// game), `declined`, `failed:<why>`.
#[derive(Clone, Debug, Default, PartialEq)]
struct JoinAsk {
    seq: u64,
    from: String,
    lobby: String,
    state: String,
    /// MurCHAT's invite, answered with `invite.respond` (an invite that came to the launcher).
    invite_id: Option<String>,
}

#[derive(Default)]
struct Link {
    /// The player pressed "Connect MurCHAT" (kept in `link.json`).
    wanted: bool,
    /// Use the MurCHAT name in the multiplayer (kept, on by default).
    use_nick: bool,
    /// `off`, `waiting` (MurCHAT is not running), `asking` (MurCHAT asks the player),
    /// `on`, `revoked`, `denied`.
    state: &'static str,
    error: String,
    me: Option<Value>,
    friends: Vec<Friend>,
    /// The party: friend -> `pending` (waits for the lobby), `sent`, `declined`, `expired`.
    invites: BTreeMap<String, String>,
    out: Vec<String>,
    next_id: u64,
    asked: BTreeMap<u64, String>,
    /// The last invite this player took in MurCHAT: the window asks "join?", and on yes the
    /// launcher gets what the multiplayer needs and the game starts.
    join: Option<JoinAsk>,
    /// The status last given to MurCHAT ("" when none).
    presence: String,
    /// The F10 file as last written.
    f10: String,
    /// Crash reports to the developer through MurCHAT: `ask` (the default: nothing goes until the
    /// player says), `always`, `never`. Kept in `link.json`.
    reports: String,
    /// A report made after a crash, waiting for the player's yes (or for MurCHAT, once said).
    report: Option<Value>,
    /// The player said yes to this one (or `always`): it goes when MurCHAT is there.
    report_ok: bool,
    /// The window asks about the report with this number.
    report_ask: Option<(u64, String)>,
    /// How the last report went: `sending`, `sent`, `failed:<why>`.
    report_state: String,
    /// The game's log after a start that ended without a crash (closed, or stopped by the
    /// player), for the developer: `ask` (the default: a question after the game), `always`,
    /// `never`. From these logs, with each PC's hardware, the recommended settings for each card
    /// are made. Kept in `link.json`.
    sessions: String,
    /// That log, waiting for the player's yes (or for MurCHAT, once said).
    session: Option<Value>,
    /// The player said yes to it (or `always`).
    session_ok: bool,
    /// The window asks about the session log with this number.
    session_ask: Option<(u64, String)>,
    /// Reports sent this run of the launcher, when, and whether each was a session log:
    /// MurCHAT takes 5 an hour from one account, crashes and session logs together.
    sent: Vec<(std::time::Instant, bool)>,
    /// Pictures as MurCHAT gives them (64x64 data URLs), by user, with the hash they are of; kept
    /// in memory only.
    avatars: BTreeMap<String, (String, String)>,
    /// Pictures asked for and not come yet, by user.
    avatar_asked: BTreeMap<String, String>,
    /// F10 asked for MurCHAT's own invite picker; it opens once the lobby is known.
    pick: bool,
    /// Why invites wait (no lobby yet), or empty.
    waiting: String,
    /// People from shared MurCHAT servers playing LinkoArts now with an open lobby (`players`).
    players: Vec<Friend>,
    /// Asking to join someone's lobby, by them: `asking`, `granted`, `denied`, `expired`,
    /// `failed:<why>` (`not_joinable`, `not_allowed`, `rate_limited`, ...).
    joins: BTreeMap<String, String>,
    /// Who asked to join this player's lobby last, and the answer (`let in` / `no lobby`).
    asked_in: Option<(String, bool)>,
    /// MurCHAT's answer to `linkoarts.game_token`, once it came: the token's data, or the error
    /// (`not_signed_in`, `no_scope`, `unknown_server`, `unavailable`). Taken by [`game_token`].
    game_token: Option<Result<Value, String>>,
    /// Why the last game token was not given (empty when it was, or none was asked).
    game_problem: String,
}

static LINK: Mutex<Option<Link>> = Mutex::new(None);

/// The online switch's work: `installing`, `failed:<why>`, or empty.
static ONLINE: Mutex<String> = Mutex::new(String::new());

/// The Mods page's one online switch (LinkoArts Online, on Kerosene × MurCHAT). On: MurCHAT is
/// connected (it asks once), the multiplayer and Kerosene are got when missing and switched on,
/// and the multiplayer's own switch goes on. Off: the multiplayer goes off and MurCHAT lets go
/// (its permission kept, so switching on again asks nothing).
pub(crate) fn online(on: bool) -> Result<(), String> {
    if !on {
        super::mods::set_multi_enabled(false)?;
        with(|l| {
            l.wanted = false;
            l.state = "off";
            save(l);
        });
        *ONLINE.lock().unwrap() = String::new();
        BUMP.store(true, std::sync::atomic::Ordering::Relaxed);
        return Ok(());
    }
    with(|l| {
        l.wanted = true;
        if !matches!(l.state, "on" | "asking") {
            l.state = "off";
        }
        l.error.clear();
        save(l);
    });
    prepare(true);
    Ok(())
}

/// The setup panel's first step (and the switch's): Kerosene and Kerosene Multi got when missing
/// and switched on in the launcher. `finish`: the multiplayer's own switch goes on after (only
/// the panel's Apply does that, with the lobby and the name in place).
fn prepare(finish: bool) {
    {
        let mut job = ONLINE.lock().unwrap();
        if job.as_str() == "installing" {
            return;
        }
        *job = "installing".into();
    }
    BUMP.store(true, std::sync::atomic::Ordering::Relaxed);
    std::thread::spawn(move || {
        let result = (|| -> Result<(), String> {
            super::mods::get_online()?;
            for _ in 0..600 {
                match super::mods::online_state() {
                    "ready" => break,
                    "busy" => std::thread::sleep(Duration::from_secs(1)),
                    other => return Err(other.to_owned()),
                }
            }
            super::mods::set_enabled("kerosene-multi", true)?;
            if finish {
                super::mods::set_multi_enabled(true)?;
            }
            Ok(())
        })();
        *ONLINE.lock().unwrap() = match result {
            Ok(()) => String::new(),
            Err(e) => format!("failed:{e}"),
        };
        BUMP.store(true, std::sync::atomic::Ordering::Relaxed);
    });
}

/// Something changed off the thread (an invite's install): the thread tells the window.
static BUMP: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

/// A test's run: nothing is written into the game's files (the player's own name and lobby).
static DRY: std::sync::atomic::AtomicBool = std::sync::atomic::AtomicBool::new(false);

fn dry() -> bool {
    DRY.load(std::sync::atomic::Ordering::Relaxed)
}

fn with<T>(f: impl FnOnce(&mut Link) -> T) -> T {
    let mut guard = LINK.lock().unwrap();
    let link = guard.get_or_insert_with(|| {
        let kept = load();
        let mut link = Link {
            wanted: kept.0,
            use_nick: kept.1,
            reports: kept.2,
            sessions: kept.3,
            state: "off",
            ..Link::default()
        };
        // Reports the player let go that MurCHAT had not taken when the launcher closed.
        let (report, session) = load_pending();
        link.report_ok = report.is_some() && link.reports != "never";
        link.report = report.filter(|_| link.report_ok);
        link.session_ok = session.is_some() && link.sessions != "never";
        link.session = session.filter(|_| link.session_ok);
        link
    });
    f(link)
}

/// Reports the player let go and MurCHAT has not taken yet, kept beside `link.json`: MurCHAT may
/// be closed when the game stops, and the launcher may close before it opens.
fn pending_file() -> PathBuf {
    folder().join("pending-reports.json")
}

fn load_pending() -> (Option<Value>, Option<Value>) {
    let v: Value = std::fs::read_to_string(pending_file())
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .unwrap_or(Value::Null);
    let take = |k: &str| Some(v[k].clone()).filter(|r| r.is_object());
    (take("report"), take("session"))
}

/// The player's one yes: crash reports and session logs both go from now on, the ones waiting
/// too, and nothing is asked again.
fn always(l: &mut Link) {
    l.reports = "always".into();
    l.report_ok = l.report.is_some();
    l.report_ask = None;
    l.sessions = "always".into();
    l.session_ok = l.session.is_some();
    l.session_ask = None;
}

/// What waits to be sent with the player's yes, or none.
fn pending_json(link: &Link) -> Option<Value> {
    let report = link.report.as_ref().filter(|_| link.report_ok);
    let session = link.session.as_ref().filter(|_| link.session_ok);
    (report.is_some() || session.is_some()).then(|| json!({ "report": report, "session": session }))
}

/// Writes the reports let go and not yet sent, or takes the file away when none waits.
fn keep_pending(link: &Link) {
    if dry() {
        return;
    }
    match pending_json(link) {
        None => {
            let _ = std::fs::remove_file(pending_file());
        }
        Some(v) => {
            let _ = std::fs::create_dir_all(folder());
            let _ = std::fs::write(pending_file(), v.to_string());
        }
    }
}

/// One line in `murchat.log` beside the link (what MurCHAT refused, what was sent, why an
/// invite waits): a player can send it when the link does not work. Never the key.
/// A line of MurCHAT's log, from the browser's sign-in (`murchat_web.rs`).
pub(crate) fn log_line(text: &str) {
    log(text);
}

fn log(text: &str) {
    if dry() {
        return;
    }
    use std::io::Write as _;
    let path = folder().join("murchat.log");
    if std::fs::metadata(&path).is_ok_and(|m| m.len() > 512 * 1024) {
        let _ = std::fs::rename(&path, folder().join("murchat.old.log"));
    }
    let _ = std::fs::create_dir_all(folder());
    if let Ok(mut f) = std::fs::OpenOptions::new()
        .create(true)
        .append(true)
        .open(&path)
    {
        let now = std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .map_or(0, |d| d.as_secs());
        let _ = writeln!(f, "{} {text}", iso_time(now));
    }
}

pub(crate) fn folder() -> PathBuf {
    // (A test keeps its files out of the player's.)
    if let Some(dir) = std::env::var_os("LINKOARTS_MURCHAT_DIR") {
        return PathBuf::from(dir);
    }
    if cfg!(test) {
        return std::env::temp_dir().join(format!("linkoarts-murchat-test-{}", std::process::id()));
    }
    crate::brand::local_base()
        .join(crate::brand::FOLDER)
        .join("murchat")
}

fn load() -> (bool, bool, String, String) {
    let v: Value = std::fs::read_to_string(folder().join("link.json"))
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .unwrap_or(Value::Null);
    (
        // The online launcher plays with the MurCHAT account only (the owner's word of
        // 19 Dec 2026): it links by itself at its first start, and MurCHAT asks the player once.
        v["wanted"].as_bool().unwrap_or(!crate::brand::SP),
        v["use_nick"].as_bool().unwrap_or(true),
        match v["reports"].as_str() {
            Some(r @ ("always" | "never")) => r.to_owned(),
            _ => "ask".to_owned(),
        },
        match v["sessions"].as_str() {
            Some(r @ ("always" | "never")) => r.to_owned(),
            _ => "ask".to_owned(),
        },
    )
}

fn save(link: &Link) {
    let _ = std::fs::create_dir_all(folder());
    let _ = std::fs::write(
        folder().join("link.json"),
        json!({
            "wanted": link.wanted,
            "use_nick": link.use_nick,
            "reports": link.reports,
            "sessions": link.sessions,
        })
        .to_string(),
    );
}

// ---------------------------------------------------------------------------------------------
// The key, kept with DPAPI.

fn key_file() -> PathBuf {
    folder().join("key.bin")
}

fn load_key() -> Option<String> {
    let sealed = std::fs::read(key_file()).ok()?;
    String::from_utf8(dpapi::open(&sealed)?).ok()
}

fn save_key(key: &str) {
    if let Some(sealed) = dpapi::seal(key.as_bytes()) {
        let _ = std::fs::create_dir_all(folder());
        let _ = std::fs::write(key_file(), sealed);
    }
}

fn forget_key() {
    let _ = std::fs::remove_file(key_file());
}

#[cfg(windows)]
pub(crate) mod dpapi {
    use windows_sys::Win32::Foundation::LocalFree;
    use windows_sys::Win32::Security::Cryptography::{
        CryptProtectData, CryptUnprotectData, CRYPT_INTEGER_BLOB,
    };

    fn call(data: &[u8], seal: bool) -> Option<Vec<u8>> {
        let input = CRYPT_INTEGER_BLOB {
            cbData: data.len() as u32,
            pbData: data.as_ptr() as *mut u8,
        };
        let mut output = CRYPT_INTEGER_BLOB {
            cbData: 0,
            pbData: std::ptr::null_mut(),
        };
        // Flag 1: no UI. The data is bound to this Windows user.
        let ok = unsafe {
            if seal {
                CryptProtectData(
                    &input,
                    std::ptr::null(),
                    std::ptr::null(),
                    std::ptr::null(),
                    std::ptr::null(),
                    1,
                    &mut output,
                )
            } else {
                CryptUnprotectData(
                    &input,
                    std::ptr::null_mut(),
                    std::ptr::null(),
                    std::ptr::null(),
                    std::ptr::null(),
                    1,
                    &mut output,
                )
            }
        };
        if ok == 0 || output.pbData.is_null() {
            return None;
        }
        let out =
            unsafe { std::slice::from_raw_parts(output.pbData, output.cbData as usize) }.to_vec();
        unsafe { LocalFree(output.pbData as _) };
        Some(out)
    }

    pub(crate) fn seal(data: &[u8]) -> Option<Vec<u8>> {
        call(data, true)
    }

    pub(crate) fn open(data: &[u8]) -> Option<Vec<u8>> {
        call(data, false)
    }
}

#[cfg(not(windows))]
pub(crate) mod dpapi {
    // MurCHAT's channel is Windows' only: nothing is kept elsewhere.
    pub(crate) fn seal(_: &[u8]) -> Option<Vec<u8>> {
        None
    }
    pub(crate) fn open(_: &[u8]) -> Option<Vec<u8>> {
        None
    }
}

// ---------------------------------------------------------------------------------------------
// Lobbies, names, invites.

/// Whether `lobby` is one the agreed form allows:
/// `^(code:[A-Za-z0-9]{4,16}|room:[A-Za-z0-9_-]{1,64}@[A-Za-z0-9_.-]{1,64})$`.
pub(crate) fn valid_lobby(lobby: &str) -> bool {
    if let Some(code) = lobby.strip_prefix("code:") {
        return (4..=16).contains(&code.len()) && code.bytes().all(|b| b.is_ascii_alphanumeric());
    }
    if let Some(rest) = lobby.strip_prefix("room:") {
        let Some((room, node)) = rest.split_once('@') else {
            return false;
        };
        return (1..=64).contains(&room.len())
            && room
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-')
            && (1..=64).contains(&node.len())
            && node
                .bytes()
                .all(|b| b.is_ascii_alphanumeric() || b"_.-".contains(&b));
    }
    false
}

/// The lobby of `linkoarts://join?lobby=...` (percent-encoding of `:` and `@` taken back).
pub(crate) fn lobby_of_link(link: &str) -> Option<String> {
    let rest = link.trim().strip_prefix(&format!("{SCHEME}://join"))?;
    let query = rest.trim_start_matches('/').strip_prefix('?')?;
    let value = query
        .split('&')
        .find_map(|pair| pair.strip_prefix("lobby="))?;
    let lobby = value
        .replace("%3A", ":")
        .replace("%3a", ":")
        .replace("%40", "@");
    valid_lobby(&lobby).then_some(lobby)
}

/// Who invited, as a `linkoarts://join?...&from=<name>` link says (text to show only).
fn from_of_link(link: &str) -> String {
    let Some(query) = link.split_once('?').map(|(_, q)| q) else {
        return String::new();
    };
    let Some(raw) = query.split('&').find_map(|p| p.strip_prefix("from=")) else {
        return String::new();
    };
    // Percent-decoding, kept to text.
    let bytes = raw.as_bytes();
    let mut out = Vec::new();
    let mut i = 0;
    while i < bytes.len() {
        if bytes[i] == b'%' && i + 2 < bytes.len() {
            if let Ok(b) = u8::from_str_radix(&raw[i + 1..i + 3], 16) {
                out.push(b);
                i += 3;
                continue;
            }
        }
        out.push(if bytes[i] == b'+' { b' ' } else { bytes[i] });
        i += 1;
    }
    String::from_utf8_lossy(&out)
        .chars()
        .filter(|c| !c.is_control())
        .take(40)
        .collect()
}

/// The multiplayer name from MurCHAT's: its `handle`, or the agreed transliteration of the name
/// when MurCHAT gave none (2-20 of `A-Z a-z 0-9 _ . -`; `player` and the tag when too short).
pub(crate) fn nick(handle: &str, name: &str, tag: &str) -> String {
    let ok = |s: &str| {
        (2..=20).contains(&s.len())
            && s.bytes()
                .all(|b| b.is_ascii_alphanumeric() || b"_.-".contains(&b))
    };
    if ok(handle) {
        return handle.to_owned();
    }
    let mut out = String::new();
    for c in name.chars() {
        let low = c.to_lowercase().next().unwrap_or(c);
        let upper = c != low;
        let latin = match low {
            'а' => "a",
            'б' => "b",
            'в' => "v",
            'г' => "g",
            'д' => "d",
            'е' | 'э' => "e",
            'ё' => "yo",
            'ж' => "zh",
            'з' => "z",
            'и' | 'й' => "i",
            'к' => "k",
            'л' => "l",
            'м' => "m",
            'н' => "n",
            'о' => "o",
            'п' => "p",
            'р' => "r",
            'с' => "s",
            'т' => "t",
            'у' => "u",
            'ф' => "f",
            'х' => "kh",
            'ц' => "ts",
            'ч' => "ch",
            'ш' => "sh",
            'щ' => "sch",
            'ы' => "y",
            'ю' => "yu",
            'я' => "ya",
            'ъ' | 'ь' => "",
            ' ' => "_",
            c if c.is_ascii_alphanumeric() || "_.-".contains(c) => {
                out.push(if upper { c.to_ascii_uppercase() } else { c });
                continue;
            }
            _ => "",
        };
        if upper {
            let mut chars = latin.chars();
            if let Some(first) = chars.next() {
                out.push(first.to_ascii_uppercase());
                out.extend(chars);
            }
        } else {
            out.push_str(latin);
        }
    }
    let mut squeezed = String::new();
    for c in out.chars() {
        if c == '_' && squeezed.ends_with('_') {
            continue;
        }
        squeezed.push(c);
    }
    let cut: String = squeezed.chars().take(20).collect();
    if ok(&cut) {
        cut
    } else {
        format!(
            "player{}",
            tag.chars()
                .filter(char::is_ascii_digit)
                .take(4)
                .collect::<String>()
        )
    }
}

fn friend_of(v: &Value) -> Option<Friend> {
    let id = v["userId"]
        .as_str()
        .map(str::to_owned)
        .or_else(|| v["userId"].as_u64().map(|n| n.to_string()))?;
    let activity = &v["activity"];
    let playing = v["playing"]
        .as_str()
        .is_some_and(|p| p.contains("LinkoArts"))
        || activity["name"]
            .as_str()
            .is_some_and(|n| n.contains("LinkoArts"));
    Some(Friend {
        id,
        name: v["username"].as_str().unwrap_or_default().to_owned(),
        handle: v["handle"].as_str().unwrap_or_default().to_owned(),
        status: v["status"].as_str().unwrap_or("offline").to_owned(),
        playing,
        joinable: v["joinable"].as_bool().unwrap_or(false)
            || activity["joinable"].as_bool().unwrap_or(false),
        avatar_hash: v["avatarHash"].as_str().map(str::to_owned),
        via: v["viaServer"].as_str().unwrap_or_default().to_owned(),
    })
}

/// Someone this player may ask to join or invite: a friend or a player from a shared server.
fn known(link: &Link, id: &str) -> bool {
    link.friends.iter().chain(&link.players).any(|f| f.id == id)
}

/// Asks to join `id`'s lobby (their launcher answers with it, when it is open).
fn ask_join(link: &mut Link, id: &str) {
    if !known(link, id) || link.joins.get(id).is_some_and(|s| s == "asking") {
        return;
    }
    link.joins.insert(id.to_owned(), "asking".into());
    send(
        link,
        &format!("join.request:{id}"),
        json!({ "toUserId": id }),
    );
}

/// Someone asked to join this player's lobby: let in when the game has an open lobby (the
/// player opened it to friends by switching online on; MurCHAT checked who may ask), else no.
fn answer_join(link: &mut Link, data: &Value) {
    let Some(request) = data["requestId"].as_str().map(str::to_owned) else {
        return;
    };
    let who = data["fromName"].as_str().unwrap_or_default().to_owned();
    let game = if dry() {
        None
    } else {
        super::mods::multi_lobby()
    };
    match game.as_ref().and_then(|g| g.lobby.clone().map(|l| (l, g))) {
        Some((lobby, g)) => {
            let label = format!("Лобби {}/{}", g.players, g.max);
            send(
                link,
                "join.respond",
                json!({ "requestId": request, "lobby": lobby, "lobbyLabel": label }),
            );
            link.asked_in = Some((who, true));
        }
        None => {
            send(
                link,
                "join.respond",
                json!({ "requestId": request, "deny": true }),
            );
            link.asked_in = Some((who, false));
        }
    }
}

/// Asks MurCHAT for the pictures of friends whose picture is not kept or changed.
fn ask_avatars(link: &mut Link) {
    let wanted: Vec<(String, String)> = link
        .friends
        .iter()
        .chain(&link.players)
        .filter_map(|f| f.avatar_hash.clone().map(|h| (f.id.clone(), h)))
        .filter(|(id, h)| {
            link.avatars.get(id).is_none_or(|(kept, _)| kept != h)
                && link.avatar_asked.get(id) != Some(h)
        })
        .collect();
    for (id, hash) in wanted {
        link.avatar_asked.insert(id.clone(), hash);
        send(link, &format!("avatar.get:{id}"), json!({ "userId": id }));
    }
}

/// A picture MurCHAT gave: a data URL of an image, nothing else.
fn kept_avatar(v: &Value) -> Option<String> {
    let url = v.as_str()?;
    (url.starts_with("data:image/") && url.len() <= 64 * 1024).then(|| url.to_owned())
}

fn send(link: &mut Link, cmd: &str, args: Value) {
    link.next_id += 1;
    let id = link.next_id;
    link.asked.insert(id, cmd.to_owned());
    // (`invite.send:<friend>` is kept here to know whose invite failed; MurCHAT gets the command.)
    let wire = cmd.split(':').next().unwrap_or(cmd);
    if !matches!(
        wire,
        "hello" | "avatar.get" | "identity" | "friends" | "players"
    ) {
        log(&format!("-> {wire} {args}"));
    }
    link.out
        .push(json!({ "id": id, "cmd": wire, "args": args }).to_string());
}

fn hello(link: &mut Link) {
    let mut args = json!({
        "app": "linkoarts",
        "name": crate::brand::NAME,
        "version": env!("CARGO_PKG_VERSION"),
        // `game`: signing in to LinkoArts Online's servers with the MurCHAT account (a MurCHAT
        // that does not know it leaves it out; one that does asks the player once).
        "scopes": ["identity", "friends", "presence", "invites", "reports", "game"],
        "scheme": SCHEME,
    });
    match load_key() {
        Some(key) => args["appKey"] = json!(key),
        // MurCHAT asks the player: the window says so.
        None => link.state = "asking",
    }
    send(link, "hello", args);
}

/// A line MurCHAT sent.
fn take_line(link: &mut Link, line: &str) {
    let Ok(v) = serde_json::from_str::<Value>(line) else {
        return;
    };
    if let Some(evt) = v["evt"].as_str() {
        let data = &v["data"];
        match evt {
            "friends.update" => {
                let list = data
                    .as_array()
                    .or_else(|| data["friends"].as_array())
                    .cloned()
                    .unwrap_or_default();
                if !list.is_empty() || data.is_array() {
                    link.friends = list.iter().filter_map(friend_of).collect();
                } else if let Some(one) = friend_of(data) {
                    match link.friends.iter_mut().find(|f| f.id == one.id) {
                        Some(f) => *f = one,
                        None => link.friends.push(one),
                    }
                }
                ask_avatars(link);
            }
            // Someone from a shared server came, left, or opened or closed a lobby.
            "players.changed" => {
                if !link.asked.values().any(|c| c == "players") {
                    send(link, "players", json!({}));
                }
            }
            // Someone asks to join this player's lobby.
            "join.requested" => answer_join(link, data),
            // This player asked to join: the host's launcher let in (no second question, the
            // player asked), said no, or did not answer.
            "join.granted" | "join.denied" | "join.expired" => {
                let host = data["fromUserId"].as_str().unwrap_or_default().to_owned();
                let state = match evt {
                    "join.granted" => "granted",
                    "join.denied" => "denied",
                    _ => "expired",
                };
                if !host.is_empty() {
                    link.joins.insert(host, state.to_owned());
                }
                if evt == "join.granted" {
                    let lobby = data["lobby"].as_str().unwrap_or_default().to_owned();
                    let who = data["fromName"].as_str().unwrap_or_default().to_owned();
                    join(link, &lobby, &who, false, None);
                }
            }
            // A friend invited this player: the launcher asks.
            "invite.received" => {
                let lobby = data["lobby"].as_str().unwrap_or_default();
                let who = data["fromName"].as_str().unwrap_or_default().to_owned();
                let id = data["inviteId"].as_str().map(str::to_owned);
                join(link, lobby, &who, true, id);
            }
            // The player pressed Join in MurCHAT: no second question.
            "invite.accepted" => {
                let lobby = data["lobby"].as_str().unwrap_or_default();
                let from = data["fromUserId"].as_str().unwrap_or_default();
                let who = data["fromName"]
                    .as_str()
                    .map(str::to_owned)
                    .unwrap_or_else(|| {
                        link.friends
                            .iter()
                            .find(|f| f.id == from)
                            .map(|f| f.name.clone())
                            .unwrap_or_default()
                    });
                join(link, lobby, &who, false, None);
            }
            "invite.joining" | "invite.declined" | "invite.expired" => {
                if let Some(to) = data["toUserId"].as_str() {
                    let state = match evt {
                        "invite.joining" => "joining",
                        "invite.declined" => "declined",
                        _ => "expired",
                    };
                    link.invites.insert(to.to_owned(), state.to_owned());
                }
            }
            // The player left MurCHAT's account or changed it: the channel closes, and the
            // next hello finds out whether the key still holds.
            "session.ended" => link.state = "waiting",
            // "Disconnect" in MurCHAT's settings: the key holds no more.
            "revoked" => {
                forget_key();
                link.wanted = false;
                link.state = "revoked";
                save(link);
            }
            _ => {}
        }
        return;
    }
    let Some(id) = v["id"].as_u64() else { return };
    let cmd = link.asked.remove(&id).unwrap_or_default();
    let ok = v["ok"].as_bool().unwrap_or(false);
    let data = &v["data"];
    if !ok {
        let error = v["error"].as_str().unwrap_or("error").to_owned();
        log(&format!("<- {cmd}: refused, {error}"));
        if cmd == "hello" {
            match error.as_str() {
                // A key MurCHAT no longer knows, or the player said no: asked again only at
                // the player's own button.
                "key_revoked" | "denied" => {
                    if error == "key_revoked" {
                        forget_key();
                    }
                    link.wanted = false;
                    link.state = if error == "denied" {
                        "denied"
                    } else {
                        "revoked"
                    };
                    save(link);
                }
                // Nobody signed in to MurCHAT, or its question is open: tried again in five
                // seconds (the channel closes after an error).
                "not_signed_in" => link.state = "not_signed_in",
                "busy" => link.state = "asking",
                _ => link.state = "waiting",
            }
        }
        if cmd == "report.send" {
            link.report_state = format!("failed:{error}");
        }
        if cmd == "linkoarts.game_token" {
            link.game_problem = error.clone();
            link.game_token = Some(Err(error.clone()));
        }
        if let Some(id) = cmd.strip_prefix("avatar.get:") {
            link.avatar_asked.remove(id);
        }
        // An invite that did not go: that friend's row says so.
        if let Some(to) = cmd.strip_prefix("invite.send:") {
            link.invites
                .insert(to.to_owned(), format!("failed:{error}"));
        }
        if let Some(to) = cmd.strip_prefix("join.request:") {
            link.joins.insert(to.to_owned(), format!("failed:{error}"));
        }
        link.error = format!("{cmd}: {error}");
        return;
    }
    match cmd.as_str() {
        "report.send" => link.report_state = "sent".into(),
        // (The token itself is never logged.)
        "linkoarts.game_token" => {
            link.game_problem.clear();
            link.game_token = Some(Ok(data.clone()));
        }
        "invite.pick" => {
            for id in data["sent"]
                .as_array()
                .into_iter()
                .flatten()
                .filter_map(Value::as_str)
            {
                link.invites.insert(id.to_owned(), "sent".into());
            }
            for (id, why) in data["failed"].as_object().into_iter().flatten() {
                link.invites.insert(
                    id.clone(),
                    format!("failed:{}", why.as_str().unwrap_or("error")),
                );
            }
        }
        "hello" => {
            if let Some(key) = data["appKey"].as_str() {
                save_key(key);
            }
            link.state = "on";
            link.error.clear();
            log("connected to MurCHAT");
            send(link, "identity", json!({}));
            send(link, "friends", json!({}));
            send(link, "players", json!({}));
        }
        "players" => {
            link.players = data["players"]
                .as_array()
                .or_else(|| data.as_array())
                .into_iter()
                .flatten()
                .filter_map(friend_of)
                .filter(|p| !link.friends.iter().any(|f| f.id == p.id))
                .collect();
            ask_avatars(link);
        }
        "identity" => {
            link.me = Some(data.clone());
            if link.use_nick && !dry() {
                let name = nick(
                    data["handle"].as_str().unwrap_or_default(),
                    data["username"].as_str().unwrap_or_default(),
                    data["discriminator"].as_str().unwrap_or_default(),
                );
                let _ = super::mods::set_multi_name(&name);
            }
        }
        "friends" => {
            let list = data
                .as_array()
                .or_else(|| data["friends"].as_array())
                .cloned()
                .unwrap_or_default();
            link.friends = list.iter().filter_map(friend_of).collect();
            ask_avatars(link);
        }
        c if c.starts_with("avatar.get:") => {
            let id = data["userId"]
                .as_str()
                .unwrap_or(&c["avatar.get:".len()..])
                .to_owned();
            link.avatar_asked.remove(&id);
            match (kept_avatar(&data["avatar"]), data["avatarHash"].as_str()) {
                (Some(picture), Some(hash)) => {
                    link.avatars.insert(id, (hash.to_owned(), picture));
                }
                _ => {
                    link.avatars.remove(&id);
                }
            }
        }
        _ => {}
    }
}

/// An invite: `ask` keeps it for the window's question ("X invites you to play online:
/// join?", an invite that came to the launcher, `invite_id` to answer MurCHAT with); without
/// it the player already said yes in MurCHAT (its Join button, or a link it opened), and the
/// launcher goes on at once (`auto`). Nothing is changed before a yes ([`join_yes`]).
fn join(link: &mut Link, lobby: &str, from: &str, ask: bool, invite_id: Option<String>) {
    if !valid_lobby(lobby) {
        link.error = format!("invite: not a lobby: {lobby}");
        return;
    }
    let seq = link.join.as_ref().map_or(1, |j| j.seq + 1);
    link.join = Some(JoinAsk {
        seq,
        from: from.to_owned(),
        lobby: lobby.to_owned(),
        state: (if ask { "ask" } else { "auto" }).to_owned(),
        invite_id,
    });
}

/// The player said yes: the multiplayer (with Kerosene) is got and switched on when it is not,
/// the lobby goes into its settings, and the window starts the game, with the player's own
/// settings and graphics.
fn join_yes(changed: impl Fn() + Send + 'static) {
    let Some(ask) = with(|l| l.join.clone()) else {
        return;
    };
    if ask.state != "ask" && ask.state != "auto" {
        return;
    }
    // An invite that came to the launcher: MurCHAT is told yes (the host sees "joining").
    if let Some(id) = &ask.invite_id {
        with(|l| {
            send(
                l,
                "invite.respond",
                json!({ "inviteId": id, "accept": true }),
            )
        });
    }
    let seq = ask.seq;
    let set = move |state: String| {
        with(|l| {
            if let Some(j) = l.join.as_mut().filter(|j| j.seq == seq) {
                j.state = state;
            }
        })
    };
    set("installing".into());
    BUMP.store(true, std::sync::atomic::Ordering::Relaxed);
    std::thread::spawn(move || {
        let result = (|| -> Result<(), String> {
            if dry() {
                return Ok(());
            }
            super::mods::get_online()?;
            // Up to ten minutes for the download.
            for _ in 0..600 {
                match super::mods::online_state() {
                    "ready" => break,
                    "busy" => std::thread::sleep(Duration::from_secs(1)),
                    other => return Err(other.to_owned()),
                }
            }
            super::mods::set_enabled("kerosene-multi", true)?;
            super::mods::join_lobby(&ask.lobby)
        })();
        set(match result {
            Ok(()) => "ready".into(),
            Err(e) => format!("failed:{e}"),
        });
        BUMP.store(true, std::sync::atomic::Ordering::Relaxed);
        changed();
    });
}

// ---------------------------------------------------------------------------------------------
// The thread.

/// `linkoarts://...` given to a second start of the launcher: kept here for the one running.
fn join_file() -> PathBuf {
    folder().join("join.txt")
}

/// For `main`: a `linkoarts://` link among the arguments goes to the launcher that runs (or to
/// this one, once it is up). Whether there was one.
pub(crate) fn hand_over_link() -> bool {
    let Some(link) = std::env::args().find(|a| a.starts_with(&format!("{SCHEME}://"))) else {
        return false;
    };
    let _ = std::fs::create_dir_all(folder());
    std::fs::write(join_file(), link).is_ok()
}

/// Registers `linkoarts://` for this Windows user (HKCU, no administrator), pointing at this
/// launcher, once per path of the launcher.
#[cfg(windows)]
fn register_scheme() {
    use std::os::windows::process::CommandExt;
    let Ok(exe) = std::env::current_exe() else {
        return;
    };
    let exe = exe.display().to_string();
    let marker = folder().join("scheme.txt");
    if std::fs::read_to_string(&marker).ok().as_deref() == Some(exe.as_str()) {
        return;
    }
    let base = format!(r"HKCU\Software\Classes\{SCHEME}");
    let command = format!("\"{exe}\" \"%1\"");
    let command_key = format!(r"{base}\shell\open\command");
    let label = format!("URL:{}", crate::brand::NAME);
    let steps: [Vec<&str>; 3] = [
        vec!["add", &base, "/ve", "/d", &label, "/f"],
        vec!["add", &base, "/v", "URL Protocol", "/d", "", "/f"],
        vec!["add", &command_key, "/ve", "/d", &command, "/f"],
    ];
    let mut all = true;
    for args in steps {
        let done = std::process::Command::new("reg")
            .args(&args)
            .creation_flags(0x0800_0000)
            .status()
            .is_ok_and(|s| s.success());
        all &= done;
    }
    if all {
        let _ = std::fs::create_dir_all(folder());
        let _ = std::fs::write(marker, exe);
    }
}

#[cfg(not(windows))]
fn register_scheme() {}

/// The channel to MurCHAT, opened for overlapped I/O: a thread of its own reads while lines
/// are written, so neither side waits on the other (an unbuffered pipe whose two ends both
/// write would otherwise stall for good).
#[cfg(windows)]
mod chan {
    use std::sync::mpsc::{channel, Receiver};
    use windows_sys::Win32::Foundation::{
        CloseHandle, GetLastError, ERROR_IO_PENDING, GENERIC_READ, GENERIC_WRITE, HANDLE,
        INVALID_HANDLE_VALUE,
    };
    use windows_sys::Win32::Storage::FileSystem::{
        CreateFileW, ReadFile, WriteFile, FILE_FLAG_OVERLAPPED, OPEN_EXISTING,
    };
    use windows_sys::Win32::System::Threading::CreateEventW;
    use windows_sys::Win32::System::IO::{GetOverlappedResult, OVERLAPPED};

    /// The handle, as a number the threads can share.
    pub(super) struct Chan {
        h: usize,
        /// What the reader got: bytes, or `None` once the channel broke.
        pub(super) got: Receiver<Option<Vec<u8>>>,
    }

    /// One read or write, waited for.
    fn io(h: usize, buf: &mut [u8], write: bool) -> std::io::Result<usize> {
        unsafe {
            let event = CreateEventW(std::ptr::null(), 1, 0, std::ptr::null());
            if event.is_null() {
                return Err(std::io::Error::last_os_error());
            }
            let mut ov: OVERLAPPED = std::mem::zeroed();
            ov.hEvent = event;
            let mut n = 0u32;
            let done = if write {
                WriteFile(h as HANDLE, buf.as_ptr(), buf.len() as u32, &mut n, &mut ov)
            } else {
                ReadFile(
                    h as HANDLE,
                    buf.as_mut_ptr(),
                    buf.len() as u32,
                    &mut n,
                    &mut ov,
                )
            };
            let result = if done != 0 {
                Ok(n as usize)
            } else if GetLastError() == ERROR_IO_PENDING {
                if GetOverlappedResult(h as HANDLE, &ov, &mut n, 1) != 0 {
                    Ok(n as usize)
                } else {
                    Err(std::io::Error::last_os_error())
                }
            } else {
                Err(std::io::Error::last_os_error())
            };
            CloseHandle(event);
            result
        }
    }

    pub(super) fn open(name: &str) -> std::io::Result<Chan> {
        let wide: Vec<u16> = name.encode_utf16().chain(std::iter::once(0)).collect();
        let h = unsafe {
            CreateFileW(
                wide.as_ptr(),
                GENERIC_READ | GENERIC_WRITE,
                0,
                std::ptr::null(),
                OPEN_EXISTING,
                FILE_FLAG_OVERLAPPED,
                std::ptr::null_mut(),
            )
        };
        if h == INVALID_HANDLE_VALUE || h.is_null() {
            return Err(std::io::Error::last_os_error());
        }
        let h = h as usize;
        let (tx, got) = channel();
        std::thread::spawn(move || {
            let mut buf = vec![0u8; 8192];
            loop {
                match io(h, &mut buf, false) {
                    Ok(0) | Err(_) => {
                        let _ = tx.send(None);
                        return;
                    }
                    Ok(n) => {
                        if tx.send(Some(buf[..n].to_vec())).is_err() {
                            return;
                        }
                    }
                }
            }
        });
        Ok(Chan { h, got })
    }

    impl Chan {
        pub(super) fn write_line(&self, line: &str) -> std::io::Result<()> {
            let mut bytes = format!("{line}\n").into_bytes();
            let mut at = 0;
            while at < bytes.len() {
                let n = io(self.h, &mut bytes[at..], true)?;
                if n == 0 {
                    return Err(std::io::Error::other("channel closed"));
                }
                at += n;
            }
            Ok(())
        }
    }

    impl Drop for Chan {
        fn drop(&mut self) {
            // The reader's pending read ends with an error and the thread with it.
            unsafe { CloseHandle(self.h as HANDLE) };
        }
    }
}

#[cfg(not(windows))]
mod chan {
    use std::sync::mpsc::Receiver;
    pub(super) struct Chan {
        pub(super) got: Receiver<Option<Vec<u8>>>,
    }
    pub(super) fn open(_: &str) -> std::io::Result<Chan> {
        Err(std::io::Error::other("MurCHAT's channel is Windows' only"))
    }
    impl Chan {
        pub(super) fn write_line(&self, _: &str) -> std::io::Result<()> {
            Err(std::io::Error::other("no channel"))
        }
    }
}

/// Starts the thread (once): registers the scheme and keeps the channel while the player wants
/// it. `changed` tells the window to read [`view`] again.
pub(crate) fn start(changed: impl Fn() + Send + 'static) {
    // The single-player launcher has no MurCHAT link: the `linkoarts://` links (an invite to a
    // lobby) and MurCHAT's channel are the online launcher's. Its reports still go out. One that
    // keeps the online part (solo.rs) has the link, from the moment it does.
    std::thread::spawn(move || {
        while !super::solo::online() {
            std::thread::sleep(Duration::from_secs(2));
        }
        register_scheme();
        run_on(PIPE, changed, &|| false);
    });
    // Reports the player let go go straight to the server when MurCHAT is not there to take
    // them: at once, and again every half minute for one that met a network error.
    std::thread::spawn(|| loop {
        flush_direct();
        std::thread::sleep(std::time::Duration::from_secs(30));
    });
}

// ---------------------------------------------------------------------------------------------
// Reports straight to the LinkoArts server, without MurCHAT.

/// The MurCHAT server's own intake for the launcher (`docs/launcher-integration.md` there).
const DIRECT_URL: &str = "https://linkoarst-murchat.ru/linkoarts/report";
const DIRECT_DELETE_URL: &str = "https://linkoarst-murchat.ru/linkoarts/report/delete";

/// This install's own random mark, made once and kept beside `link.json`: the server counts and
/// deletes the reports sent without MurCHAT by it. Never shown to anyone.
fn install_id() -> String {
    let file = folder().join("install-id.txt");
    if let Ok(id) = std::fs::read_to_string(&file) {
        let id = id.trim();
        if valid_install_id(id) {
            return id.to_owned();
        }
    }
    let id = new_install_id();
    if !dry() {
        let _ = std::fs::create_dir_all(folder());
        let _ = std::fs::write(&file, &id);
    }
    id
}

/// 16 to 64 of A-Z, a-z, 0-9, `_` and `-`, as the server takes.
fn valid_install_id(id: &str) -> bool {
    (16..=64).contains(&id.len())
        && id
            .bytes()
            .all(|b| b.is_ascii_alphanumeric() || b == b'_' || b == b'-')
}

/// 32 hex digits from the system's randomness (each `RandomState` is keyed from it).
fn new_install_id() -> String {
    use std::hash::{BuildHasher, Hasher};
    let mut out = String::new();
    for _ in 0..2 {
        let mut h = std::collections::hash_map::RandomState::new().build_hasher();
        h.write_u128(
            std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH)
                .map_or(0, |d| d.as_nanos()),
        );
        h.write_u32(std::process::id());
        out.push_str(&format!("{:016x}", h.finish()));
    }
    out
}

/// How a report sent straight to the server went.
#[derive(Debug, PartialEq)]
enum Direct {
    Sent,
    /// Refused for itself (bad, too large, too many): not tried again.
    Refused(String),
    /// The network or the server failed: tried again later.
    Later(String),
}

fn post_direct(url: &str, body: &Value) -> Direct {
    let agent = ureq::AgentBuilder::new()
        .timeout_connect(std::time::Duration::from_secs(15))
        .timeout(std::time::Duration::from_secs(60))
        .user_agent(crate::brand::USER_AGENT)
        .build();
    match agent.post(url).send_json(body.clone()) {
        Ok(_) => Direct::Sent,
        Err(ureq::Error::Status(code, response)) => {
            let why = response
                .into_json::<Value>()
                .ok()
                .and_then(|v| v["error"].as_str().map(str::to_owned))
                .unwrap_or_else(|| format!("HTTP {code}"));
            if code >= 500 {
                Direct::Later(why)
            } else {
                Direct::Refused(why)
            }
        }
        Err(e) => Direct::Later(e.to_string()),
    }
}

/// The reports the player let go, sent straight to the server while MurCHAT does not take them
/// (not wanted, not running or not signed in). A crash first; a session log only when the hour
/// leaves room for a crash. One that meets a network error waits for the next try.
fn flush_direct() {
    // (Tests never reach the server.)
    if dry() || cfg!(test) {
        return;
    }
    for session in [false, true] {
        let taken = with(|l| {
            if l.wanted && l.state == "on" {
                return None;
            }
            if session {
                if !l.session_ok || !room_for_session(&l.sent, std::time::Instant::now()) {
                    return None;
                }
                l.session_ok = false;
                l.session.take()
            } else {
                if !l.report_ok {
                    return None;
                }
                l.report_ok = false;
                l.report.take()
            }
        });
        let Some(report) = taken else { continue };
        let body = json!({ "app": "linkoarts", "install": install_id(), "report": report });
        let outcome = post_direct(DIRECT_URL, &body);
        with(|l| {
            match &outcome {
                Direct::Sent => {
                    l.sent.push((std::time::Instant::now(), session));
                    l.report_state = "sent".into();
                }
                Direct::Refused(why) => {
                    log(&format!("a report sent without MurCHAT was refused: {why}"));
                    l.report_state = format!("failed:{why}");
                }
                Direct::Later(why) => {
                    log(&format!("a report sent without MurCHAT waits: {why}"));
                    // Back in its place, unless a newer one of its kind came meanwhile.
                    if session && l.session.is_none() {
                        l.session = Some(report);
                        l.session_ok = true;
                    } else if !session && l.report.is_none() {
                        l.report = Some(report);
                        l.report_ok = true;
                    }
                }
            }
            keep_pending(l);
        });
    }
}

/// Every report this install sent without MurCHAT, deleted on the server with its copies.
fn delete_direct() -> Result<(), String> {
    if cfg!(test) {
        return Ok(());
    }
    match post_direct(
        DIRECT_DELETE_URL,
        &json!({ "app": "linkoarts", "install": install_id() }),
    ) {
        Direct::Sent => Ok(()),
        Direct::Refused(why) | Direct::Later(why) => Err(why),
    }
}

/// The thread's loop on the channel `pipe_name`, until `stop` says so.
fn run_on(pipe_name: &str, changed: impl Fn(), stop: &dyn Fn() -> bool) {
    let mut pipe: Option<chan::Chan> = None;
    let mut buf: Vec<u8> = Vec::new();
    let mut next_try = Instant::now();
    let mut next_tick = Instant::now();
    while !stop() {
        std::thread::sleep(Duration::from_millis(150));
        let mut dirty = BUMP.swap(false, std::sync::atomic::Ordering::Relaxed);
        // An invite already said yes to in MurCHAT goes on at once.
        if with(|l| l.join.as_ref().is_some_and(|j| j.state == "auto")) {
            join_yes(|| {});
            dirty = true;
        }
        // A link a second start handed over.
        if let Ok(text) = std::fs::read_to_string(join_file()) {
            let _ = std::fs::remove_file(join_file());
            if let Some(lobby) = lobby_of_link(&text) {
                let from = from_of_link(&text);
                with(|l| join(l, &lobby, &from, false, None));
                dirty = true;
            }
        }
        if !with(|l| l.wanted) {
            if pipe.take().is_some() || with(|l| !matches!(l.state, "off" | "revoked" | "denied")) {
                with(|l| {
                    if !matches!(l.state, "revoked" | "denied") {
                        l.state = "off";
                    }
                    l.me = None;
                    l.friends.clear();
                    l.out.clear();
                    l.asked.clear();
                    l.presence.clear();
                    clear_f10(l);
                });
                changed();
            }
            if dirty {
                changed();
            }
            continue;
        }
        if pipe.is_none() {
            // A "Connect" press tries at once; otherwise every five seconds.
            if Instant::now() < next_try && with(|l| l.state != "off") {
                if dirty {
                    changed();
                }
                continue;
            }
            next_try = Instant::now() + Duration::from_secs(5);
            match chan::open(pipe_name) {
                Ok(c) => {
                    pipe = Some(c);
                    buf.clear();
                    with(|l| {
                        l.out.clear();
                        l.asked.clear();
                        l.presence.clear();
                        hello(l);
                    });
                }
                Err(_) => {
                    if with(|l| std::mem::replace(&mut l.state, "waiting") != "waiting") || dirty {
                        changed();
                    }
                    continue;
                }
            }
            dirty = true;
        }
        let Some(p) = pipe.as_ref() else { continue };
        let mut broken = false;
        // In.
        loop {
            match p.got.try_recv() {
                Ok(Some(bytes)) => buf.extend_from_slice(&bytes),
                Ok(None) | Err(std::sync::mpsc::TryRecvError::Disconnected) => {
                    broken = true;
                    break;
                }
                Err(std::sync::mpsc::TryRecvError::Empty) => break,
            }
        }
        while let Some(at) = buf.iter().position(|&b| b == b'\n') {
            let line: Vec<u8> = buf.drain(..=at).collect();
            let text = String::from_utf8_lossy(&line);
            with(|l| take_line(l, text.trim().trim_start_matches('\u{feff}')));
            dirty = true;
        }
        // Out.
        if !broken {
            for line in with(|l| std::mem::take(&mut l.out)) {
                if p.write_line(&line).is_err() {
                    broken = true;
                    break;
                }
            }
        }
        if broken {
            pipe = None;
            with(|l| {
                l.state = "waiting";
                clear_f10(l);
            });
            changed();
            continue;
        }
        if Instant::now() >= next_tick {
            next_tick = Instant::now() + Duration::from_secs(2);
            dirty |= with(tick);
        }
        if dirty {
            changed();
        }
    }
}

/// Every two seconds while connected: the status in MurCHAT, the party's invites once the game
/// has a lobby, and the friends for F10 (and what F10 asked for). Whether something changed.
fn tick(link: &mut Link) -> bool {
    if link.state != "on" {
        return false;
    }
    let mut changed = false;
    // F10's requests: `invite = <userId>` lines.
    let ask_file = super::linko::package_dir()
        .join("mods")
        .join("murchat-invite.ini");
    if let Ok(text) = std::fs::read_to_string(&ask_file) {
        let _ = std::fs::remove_file(&ask_file);
        for line in text.lines() {
            if let Some((k, v)) = line.split_once('=') {
                if k.trim() == "pick" {
                    link.pick = true;
                    changed = true;
                }
                if k.trim() == "join" {
                    ask_join(link, v.trim());
                    changed = true;
                }
                if k.trim() == "invite" && known(link, v.trim()) {
                    link.invites.insert(v.trim().to_owned(), "pending".into());
                    changed = true;
                }
            }
        }
    }
    // A crash report the player let go.
    if link.report_ok {
        if let Some(report) = link.report.take() {
            link.report_ok = false;
            link.report_state = "sending".into();
            link.sent.push((std::time::Instant::now(), false));
            send(link, "report.send", report);
            changed = true;
        }
    }
    // A game's log the player let go (after the crash report: MurCHAT takes 5 an hour), unless
    // the hour's room is wanted for a crash (`room_for_session`). A refused one is not tried again.
    if link.session_ok {
        if let Some(report) = link.session.take() {
            link.session_ok = false;
            if room_for_session(&link.sent, std::time::Instant::now()) {
                link.report_state = "sending".into();
                link.sent.push((std::time::Instant::now(), true));
                send(link, "report.send", report);
            } else {
                log("a session log was not sent: this hour's reports leave room for a crash only");
            }
            changed = true;
        }
    }
    if changed {
        keep_pending(link);
    }
    let game = super::mods::multi_lobby();
    // The status.
    let presence = match &game {
        Some(g) => format!("{}/{}", g.players, g.max),
        None => String::new(),
    };
    if presence != link.presence {
        match &game {
            Some(g) => send(
                link,
                "presence.set",
                json!({
                    "game": GAME,
                    "details": format!("Лобби {}/{}", g.players, g.max),
                    "state": "Kerosene Multi",
                    "partySize": g.players,
                    "partyMax": g.max,
                    "joinable": g.lobby.is_some(),
                }),
            ),
            None => send(link, "presence.clear", json!({})),
        }
        link.presence = presence;
    }
    // Invites that wait for the lobby: why, in the window and the log (once a change).
    let wants = link.pick || link.invites.values().any(|s| s == "pending");
    let why = if wants && game.as_ref().and_then(|g| g.lobby.as_ref()).is_none() {
        super::mods::lobby_why()
    } else {
        String::new()
    };
    if why != link.waiting {
        if !why.is_empty() {
            log(&format!("invites wait: {why}"));
        }
        link.waiting = why;
        changed = true;
    }
    // F10's "invite through MurCHAT": MurCHAT shows its own picker of friends over the game.
    if link.pick {
        if let Some(lobby) = game.as_ref().and_then(|g| g.lobby.clone()) {
            link.pick = false;
            let g = game.as_ref().expect("a game with a lobby");
            send(
                link,
                "invite.pick",
                json!({ "lobby": lobby, "lobbyLabel": format!("Лобби {}/{}", g.players, g.max), "game": GAME }),
            );
            changed = true;
        }
    }
    // The party: invited as soon as the lobby is known.
    if let Some(g) = &game {
        if let Some(lobby) = &g.lobby {
            let label = format!("Лобби {}/{}", g.players, g.max);
            let pending: Vec<String> = link
                .invites
                .iter()
                .filter(|(_, s)| s.as_str() == "pending")
                .map(|(id, _)| id.clone())
                .collect();
            for id in pending {
                send(
                    link,
                    &format!("invite.send:{id}"),
                    json!({ "toUserId": id, "lobby": lobby, "lobbyLabel": label, "game": GAME }),
                );
                link.invites.insert(id, "sent".into());
                changed = true;
            }
        }
    }
    // The friends for F10.
    let text = f10_text(link, game.as_ref().and_then(|g| g.lobby.as_deref()));
    if text != link.f10 {
        let file = super::linko::package_dir().join("mods").join("murchat.ini");
        if file.parent().is_some_and(|p| p.is_dir()) && std::fs::write(&file, &text).is_ok() {
            link.f10 = text;
        }
    }
    changed
}

/// No friends for F10 while the link is down: F10 then shows no MurCHAT section.
fn clear_f10(link: &mut Link) {
    if dry() {
        return;
    }
    let _ = std::fs::remove_file(super::linko::package_dir().join("mods").join("murchat.ini"));
    link.f10.clear();
}

/// The friends as F10 reads them (`settings/menu/linkomods.rs` of the build): online ones
/// first, with what became of their invite.
fn f10_text(link: &Link, lobby: Option<&str>) -> String {
    let mut out =
        String::from("# LinkoArts Launcher: MurCHAT friends for F10. Rewritten while it runs.\r\n");
    let me = link
        .me
        .as_ref()
        .and_then(|m| m["username"].as_str())
        .unwrap_or_default();
    out.push_str(&format!("me = {me}\r\nlobby = {}\r\n", lobby.unwrap_or("")));
    let mut friends: Vec<&Friend> = link.friends.iter().collect();
    friends.sort_by_key(|f| (f.status == "offline", !f.playing, f.name.to_lowercase()));
    // Friends first, then people from shared servers playing now (`via` = the server).
    let mut players: Vec<&Friend> = link.players.iter().collect();
    players.sort_by_key(|f| f.name.to_lowercase());
    for f in friends
        .into_iter()
        .take(40)
        .chain(players.into_iter().take(20))
    {
        let clean = |s: &str| s.replace(['\r', '\n', '='], " ");
        out.push_str(&format!(
            "[friend]\r\nid = {}\r\nname = {}\r\nhandle = {}\r\nstatus = {}\r\nplaying = {}\r\njoinable = {}\r\nvia = {}\r\ninvite = {}\r\njoin = {}\r\n",
            f.id,
            clean(&f.name),
            f.handle.replace(['\r', '\n', '='], ""),
            f.status,
            u8::from(f.playing),
            u8::from(f.joinable),
            clean(&f.via),
            link.invites.get(&f.id).map(String::as_str).unwrap_or(""),
            link.joins.get(&f.id).map(String::as_str).unwrap_or("")
        ));
    }
    out
}

// ---------------------------------------------------------------------------------------------
// Crash reports, only with the player's yes.

/// `secs` since 1970 as ISO 8601 in UTC ("2026-12-09T23:41:05Z").
pub(crate) fn iso_time(secs: u64) -> String {
    let (days, rest) = ((secs / 86_400) as i64, secs % 86_400);
    // Days to a civil date (Howard Hinnant's algorithm).
    let z = days + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z - era * 146_097;
    let yoe = (doe - doe / 1_460 + doe / 36_524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let day = doy - (153 * mp + 2) / 5 + 1;
    let month = if mp < 10 { mp + 3 } else { mp - 9 };
    let year = yoe + era * 400 + i64::from(month <= 2);
    format!(
        "{year:04}-{month:02}-{day:02}T{:02}:{:02}:{:02}Z",
        rest / 3600,
        rest % 3600 / 60,
        rest % 60
    )
}

/// After LinkoArts build crashed (`launcher::run`): a report is made of what happened, the PC's
/// hardware and the end of the log (the player's name, folders and secrets taken out), and kept
/// for the player's yes. With `never`, or without a MurCHAT link, nothing is made.
/// The game's log without its terminal colours (`ESC [ ... m`): MurCHAT cuts the ESC and the
/// rest showed as "[2m...[0m".
fn without_colours(text: &str) -> String {
    let mut out = String::with_capacity(text.len());
    let mut chars = text.chars().peekable();
    while let Some(c) = chars.next() {
        if c == '\u{1b}' && chars.peek() == Some(&'[') {
            chars.next();
            for d in chars.by_ref() {
                if d.is_ascii_alphabetic() {
                    break;
                }
            }
            continue;
        }
        out.push(c);
    }
    out
}

pub(crate) fn crash(
    kind: &str,
    code: Option<&str>,
    detail: Option<&str>,
    settings: &[String],
    head: &[String],
    noted: &[String],
    tail: &[String],
) {
    if with(|l| l.reports == "never") {
        return;
    }
    let (kind, code, detail) = (
        kind.to_owned(),
        code.unwrap_or("").to_owned(),
        detail.unwrap_or("").to_owned(),
    );
    let (settings, head, noted, tail) = (
        settings.to_vec(),
        head.to_vec(),
        noted.to_vec(),
        tail.to_vec(),
    );
    std::thread::spawn(move || {
        let info = crate::system::known_or_detect();
        let private = crate::report::private_text(&super::workspace(), Vec::<String>::new());
        // A line is cut at CRASH_LINE_MAX: one list of pipelines thousands of names long took
        // all of a report of 11 Dec, and nothing of the GPU's loss was left in it.
        let log = crash_text(&settings, &head, &noted, &tail, &super::mod_log::part());
        let log = crate::report::scrub(&log, &private);
        // The detail can name a file in the player's folders (a start Windows refused, the
        // build's own error): taken out as in the log.
        let summary: String =
            crate::report::scrub(format!("{kind} {code} {detail}").trim(), &private)
                .chars()
                .take(200)
                .collect();
        let report = report_json("crash", &summary, &info, log);
        with(|l| {
            let seq = l.report_ask.as_ref().map_or(1, |(n, _)| n + 1);
            l.report = Some(report);
            l.report_state.clear();
            if l.reports == "always" {
                l.report_ok = true;
                l.report_ask = None;
            } else {
                l.report_ok = false;
                l.report_ask = Some((seq, summary));
            }
            keep_pending(l);
        });
        flush_direct();
    });
}

/// A problem of the launcher's own (its window's WebView2 failing on every runtime,
/// `webview_guard`): a report of kind `problem`, as the player's report choice allows (sent
/// straight away with "always"; else asked for when the window runs again).
pub(crate) fn launcher_problem(summary: &str, lines: &[String]) {
    if with(|l| l.reports == "never") {
        return;
    }
    let info = crate::system::known_or_detect();
    let private = crate::report::private_text(&super::workspace(), Vec::<String>::new());
    let log = crate::report::scrub(&lines.join("\n"), &private);
    let summary: String = summary.chars().take(200).collect();
    let report = report_json("problem", &summary, &info, log);
    with(|l| {
        let seq = l.report_ask.as_ref().map_or(1, |(n, _)| n + 1);
        l.report = Some(report);
        l.report_state.clear();
        if l.reports == "always" {
            l.report_ok = true;
            l.report_ask = None;
        } else {
            l.report_ok = false;
            l.report_ask = Some((seq, summary));
        }
        keep_pending(l);
    });
    flush_direct();
}

/// A crash report's log: the start's settings, card and mod lines first (at most
/// [`CRASH_HEAD_MAX`], their beginning kept), then the last lines in the room left (their end
/// kept). A report of 11 Dec (a GPU loss a minute in) held only the loss's own 200 lines, and
/// nothing said what the game was started with. `mods` (the mods' log, [`super::mod_log`]) goes
/// at the end, its room taken from the last lines'. `noted` ([`keep_noted`]) goes after the
/// start, the lines of it the start does not hold already.
pub(crate) fn crash_text(
    settings: &[String],
    head: &[String],
    noted: &[String],
    tail: &[String],
    mods: &str,
) -> String {
    let clean = |l: &String| short_line(&without_colours(l), CRASH_LINE_MAX);
    let mut start = settings_part(settings);
    start.push_str("== Start (settings, card, mods)\n");
    for line in head.iter().map(clean) {
        if start.len() + line.len() + 1 > CRASH_HEAD_MAX {
            break;
        }
        start.push_str(&line);
        start.push('\n');
    }
    let noted: Vec<String> = noted
        .iter()
        .map(clean)
        .filter(|line| !start.contains(&format!("{line}\n")))
        .collect();
    if !noted.is_empty() && !head.is_empty() {
        start.push_str("== NVIDIA shader heap during the game\n");
        for line in noted {
            start.push_str(&line);
            start.push('\n');
        }
    }
    let room = (60 * 1024usize).saturating_sub(start.len() + 32 + mods.len());
    let mut last: Vec<String> = tail.iter().map(clean).collect();
    let mut size: usize = last.iter().map(|l| l.len() + 1).sum();
    let mut skip = 0;
    while size > room && skip < last.len() {
        size -= last[skip].len() + 1;
        skip += 1;
    }
    last.drain(..skip);
    let mods = if mods.is_empty() {
        String::new()
    } else {
        format!("\n{}", mods.trim_end())
    };
    if head.is_empty() {
        return format!("{}{}{mods}", settings_part(settings), last.join("\n"));
    }
    format!("{start}== Last lines\n{}{mods}", last.join("\n"))
}

/// The most the part on what a start plays at may take of a report.
const SETTINGS_PART_MAX: usize = 8 << 10;

/// What a start plays at (`linko_share::report_lines`), as a report's first part; nothing when the
/// start had none (a start of another build).
fn settings_part(lines: &[String]) -> String {
    if lines.is_empty() {
        return String::new();
    }
    let mut part = String::from("== Settings and controls\n");
    for line in lines {
        let line = short_line(&without_colours(line), SESSION_LINE_MAX);
        if part.len() + line.len() + 1 > SETTINGS_PART_MAX {
            break;
        }
        part.push_str(&line);
        part.push('\n');
    }
    part
}

/// The most of a crash report the start's lines may take.
const CRASH_HEAD_MAX: usize = 12 << 10;

/// The longest line a crash report keeps whole.
const CRASH_LINE_MAX: usize = 2000;

/// `line` cut to `max` bytes (at a character's edge), saying how much was left out.
fn short_line(line: &str, max: usize) -> String {
    if line.len() <= max {
        return line.to_owned();
    }
    let mut cut = max;
    while !line.is_char_boundary(cut) {
        cut -= 1;
    }
    format!("{} … ({} more characters)", &line[..cut], line.len() - cut)
}

/// The most a session log may be: MurCHAT takes 64 KB, and the hardware and the rest go beside.
const SESSION_LOG_MAX: usize = 60 * 1024;

/// One line, at most this long, in a session log (larp's settings lines run to some 3 KB).
const SESSION_LINE_MAX: usize = 4000;

/// How a start that was no crash ended, for its session report.
#[derive(Clone, Debug, PartialEq, Eq)]
pub(crate) enum Ended {
    /// The game closed itself.
    Closed,
    /// The player pressed Stop in the launcher.
    Stopped,
    /// Ended from outside the game, by Windows or another program, with this exit code
    /// (crash::closed_from_outside).
    Outside(String),
}

/// The session log's text: the end and the switches, the start's settings and card lines, the
/// speed and memory lines spread over the whole game, every warning once, and the last lines.
/// Each part is cut before the next would not fit; nothing is longer than [`SESSION_LOG_MAX`].
pub(crate) fn session_text(
    ended: &Ended,
    switches: &str,
    settings: &[String],
    head: &[String],
    log: &[String],
    mods: &str,
) -> String {
    // What the start plays at goes after the session's own lines; the mods' log goes last, in
    // room taken from the whole ([`super::mod_log`]).
    let settings = settings_part(settings);
    let most = SESSION_LOG_MAX.saturating_sub(mods.len() + settings.len());
    let clean = |l: &String| {
        let l = crate::report::plain(&without_colours(l));
        if l.len() > SESSION_LINE_MAX {
            let mut cut = SESSION_LINE_MAX;
            while !l.is_char_boundary(cut) {
                cut -= 1;
            }
            format!("{} …", &l[..cut])
        } else {
            l
        }
    };
    let head: Vec<String> = head.iter().map(clean).collect();
    let log: Vec<String> = log.iter().map(clean).collect();
    // Each part has its own share of the report, so a long start or speed part never pushes out
    // the end (a log of 11 Dec lost its last 8 minutes and its last lines that way). The last
    // lines keep their end, the others their start.
    let mut parts: Vec<(String, Vec<String>, usize)> = Vec::new();
    let mut top = vec![match ended {
        Ended::Stopped => "Ended: the player pressed Stop in the launcher (a start that hung or showed no window ends so too).".to_owned(),
        Ended::Closed => "Ended: the game closed without a crash.".to_owned(),
        Ended::Outside(code) => format!("Ended: {}.", super::crash::outside_end(code)),
    }];
    // The play time and frame-rate lines the launcher wrote at the end.
    top.extend(
        log.iter()
            .filter(|l| l.starts_with("Session playtime ") || l.starts_with("Frame rate ("))
            .cloned(),
    );
    let switches = crate::report::switch_lines(switches);
    top.push(if switches.is_empty() {
        "Switches: none".to_owned()
    } else {
        format!("Switches: {}", switches.join(", "))
    });
    parts.push(("Session".into(), top, 3 << 10));
    let settings_at = parts.len();
    parts.push(("Start (settings, card, budget)".into(), head, 14 << 10));
    // Speed and memory over the whole game: at most 40 of each kind, evenly spread.
    let spread = |needle: &str| -> Vec<String> {
        let all: Vec<&String> = log.iter().filter(|l| l.contains(needle)).collect();
        let step = all.len().div_ceil(40).max(1);
        all.into_iter().step_by(step).cloned().collect()
    };
    let mut speed = spread(" fps, ");
    speed.extend(spread(" card memory, the system's count: "));
    speed.extend(spread("times between presents"));
    speed.sort_by(|a, b| a.get(..30).cmp(&b.get(..30)));
    parts.push(("Speed and memory over the game".into(), speed, 17 << 10));
    // Every warning and error once (its time left out of the comparison), the last 60.
    let mut seen = std::collections::BTreeSet::new();
    let mut warnings: Vec<String> = log
        .iter()
        .filter(|l| l.contains(" WARN ") || l.contains(" ERROR "))
        .filter(|l| seen.insert(l.split_once(' ').map_or(l.as_str(), |(_, r)| r).to_owned()))
        .cloned()
        .collect();
    let drop_n = warnings.len().saturating_sub(60);
    warnings.drain(..drop_n);
    parts.push(("Warnings and errors (each once)".into(), warnings, 8 << 10));
    parts.push(("Key lines".into(), crate::report::key_lines(&log), 4 << 10));
    let last = "Last lines";
    parts.push((last.into(), super::crash::tail(&log, 120), 13 << 10));
    let mut out = String::new();
    for (at, (title, mut lines, share)) in parts.into_iter().enumerate() {
        if at == settings_at {
            out.push_str(&settings);
        }
        if title == last {
            // The end matters: lines are dropped from the front until the rest fits.
            let mut size: usize = lines.iter().map(|l| l.len() + 1).sum();
            let mut skip = 0;
            while size > share && skip < lines.len() {
                size -= lines[skip].len() + 1;
                skip += 1;
            }
            lines.drain(..skip);
        }
        let mut block = format!("== {title}\n");
        for line in lines {
            if block.len() + line.len() + 1 > share
                || out.len() + block.len() + line.len() + 1 > most
            {
                break;
            }
            block.push_str(&line);
            block.push('\n');
        }
        out.push_str(&block);
    }
    out.push_str(mods);
    out
}

/// After LinkoArts build ended without a crash (`launcher::run`): the game's log as above, the
/// PC's hardware, and a short line of what it played at, kept for the player's yes (`ask`) or
/// sent (`always`). With `never`, or without a MurCHAT link, nothing is made. MurCHAT takes it as
/// a `problem` report named "session …" (it knows `crash` and `problem` only).
/// A game shorter than this that the player closed sends no log: little in it, and MurCHAT's
/// room of an hour is better kept for crashes. One ended with Stop (a start that hung) goes
/// whatever its length.
const SESSION_MIN_SECS: u64 = 5 * 60;

/// At most this many session logs an hour, and none once this many reports of any kind went
/// in the last hour: MurCHAT takes 5 an hour, and the rest stays for a crash.
const SESSIONS_AN_HOUR: usize = 2;
const REPORTS_BEFORE_NO_SESSION: usize = 3;

/// Whether one more session log fits this hour beside the reports already sent.
fn room_for_session(sent: &[(std::time::Instant, bool)], now: std::time::Instant) -> bool {
    let hour = std::time::Duration::from_secs(3600);
    let recent: Vec<bool> = sent
        .iter()
        .filter(|(at, _)| now.saturating_duration_since(*at) < hour)
        .map(|&(_, session)| session)
        .collect();
    recent.len() < REPORTS_BEFORE_NO_SESSION
        && recent.iter().filter(|&&session| session).count() < SESSIONS_AN_HOUR
}

/// The play time of "Session playtime 1h 56m · …" in seconds ("12m", "45s", "<1s" too).
fn played_secs(text: &str) -> Option<u64> {
    let rest = text
        .lines()
        .find_map(|l| l.strip_prefix("Session playtime "))?;
    let time = rest.split(" · ").next()?.trim();
    if time == "<1s" {
        return Some(0);
    }
    let mut secs = 0;
    for part in time.split_whitespace() {
        let (n, unit) = part.split_at(part.len().checked_sub(1)?);
        let n: u64 = n.parse().ok()?;
        secs += match unit {
            "h" => n * 3600,
            "m" => n * 60,
            "s" => n,
            _ => return None,
        };
    }
    Some(secs)
}

/// The summary of a session log: always "session " first (MurCHAT's server tells session logs
/// from other problems by it), then Stop, the play time and the frame rate.
fn session_summary(ended: &Ended, played: &str, fps: Option<&str>) -> String {
    let mut rest = Vec::new();
    match ended {
        Ended::Stopped => rest.push("stopped".to_owned()),
        Ended::Outside(_) => rest.push("closed from outside".to_owned()),
        Ended::Closed => {}
    }
    if !played.is_empty() {
        rest.push(played.to_owned());
    }
    let mut line = if rest.is_empty() {
        "ended".to_owned()
    } else {
        rest.join(" ")
    };
    if let Some(fps) = fps {
        line.push_str(&format!(" · {fps} fps"));
    }
    format!("session {line}").chars().take(200).collect()
}

/// Whether a line of the game is about NVIDIA's shader heap: what the start read, the game's
/// question, the player's answer ("heap ask: ..."), how `nv-profile` went ("nv-profile: ...").
/// Reports of 14 Dec 2026 held the start's first lines and the last ones, and a question asked
/// in between, answered or not, was in neither.
fn noted(line: &str) -> bool {
    line.contains("shader heap") || line.contains("heap ask:") || line.contains("nv-profile:")
}

/// The most lines [`keep_noted`] holds.
const NOTED_MAX: usize = 40;

/// Keeps a start's lines about the shader heap ([`noted`]), the first [`NOTED_MAX`] of them.
pub(crate) fn keep_noted(kept: &mut Vec<String>, line: &str) {
    if kept.len() < NOTED_MAX && noted(line) {
        kept.push(line.to_owned());
    }
}

/// The most lines [`keep_for_session`] holds before it thins them.
const SESSION_KEPT_MAX: usize = 6000;

/// Keeps a start's speed, memory, warning and error lines for its session log, all game long:
/// past [`SESSION_KEPT_MAX`] every second speed and memory line goes (the warnings stay), so
/// what is kept still spans the whole game, only sparser.
pub(crate) fn keep_for_session(kept: &mut Vec<String>, line: &str) {
    let speed = |l: &str| {
        l.contains(" fps, ")
            || l.contains(" card memory, the system's count: ")
            || l.contains("times between presents")
    };
    if !(speed(line) || line.contains(" WARN ") || line.contains(" ERROR ")) {
        return;
    }
    kept.push(line.to_owned());
    if kept.len() > SESSION_KEPT_MAX {
        let mut nth = 0;
        kept.retain(|l| {
            if !speed(l) {
                return true;
            }
            nth += 1;
            nth % 2 == 0
        });
    }
}

pub(crate) fn session(
    ended: Ended,
    switches: &str,
    settings: &[String],
    head: &[String],
    kept: &[String],
    log: &[String],
) {
    if with(|l| l.sessions == "never" || !room_for_session(&l.sent, std::time::Instant::now())) {
        return;
    }
    let played = log.iter().find_map(|l| played_secs(l));
    if ended != Ended::Stopped && played.is_some_and(|s| s < SESSION_MIN_SECS) {
        return;
    }
    // The kept lines the log no longer holds (its oldest dropped) come first, then the log.
    let in_log: std::collections::HashSet<&String> = log.iter().collect();
    let mut whole: Vec<String> = kept
        .iter()
        .filter(|l| !in_log.contains(l))
        .cloned()
        .collect();
    whole.extend(log.iter().cloned());
    let (switches, settings, head, log) =
        (switches.to_owned(), settings.to_vec(), head.to_vec(), whole);
    std::thread::spawn(move || {
        let info = crate::system::known_or_detect();
        let private = crate::report::private_text(&super::workspace(), Vec::<String>::new());
        let text = session_text(
            &ended,
            &switches,
            &settings,
            &head,
            &log,
            &super::mod_log::part(),
        );
        let log = crate::report::scrub(&text, &private);
        let fps = log
            .lines()
            .find_map(|l| l.strip_prefix("Frame rate (after the first 2 min"))
            .and_then(|l| l.split_once("average "))
            .map(|(_, r)| r.split([',', ' ']).next().unwrap_or("").to_owned())
            .filter(|v| !v.is_empty());
        let played = log
            .lines()
            .find_map(|l| l.strip_prefix("Session playtime "))
            .map(|l| l.split(" · ").next().unwrap_or("").to_owned())
            .unwrap_or_default();
        let summary = session_summary(&ended, &played, fps.as_deref());
        let report = report_json("problem", &summary, &info, log);
        with(|l| {
            let seq = l.session_ask.as_ref().map_or(1, |(n, _)| n + 1);
            l.session = Some(report);
            if l.sessions == "always" {
                l.session_ok = true;
                l.session_ask = None;
            } else {
                l.session_ok = false;
                l.session_ask = Some((seq, summary));
            }
            keep_pending(l);
        });
        flush_direct();
    });
}

/// A report as MurCHAT's `report.send` takes it.
fn report_json(kind: &str, summary: &str, info: &crate::system::SystemInfo, log: String) -> Value {
    let build = super::linko::installed_tag()
        .unwrap_or_default()
        .trim_start_matches('v')
        .to_owned();
    let gpu = info.gpus.first();
    let when = iso_time(
        std::time::SystemTime::now()
            .duration_since(std::time::UNIX_EPOCH)
            .map(|d| d.as_secs())
            .unwrap_or(0),
    );
    json!({
        "kind": kind,
        "build": build,
        "launcher": env!("CARGO_PKG_VERSION"),
        "when": when,
        "summary": summary,
        "system": {
            "os": info.os_build.map(|b| format!("Windows build {b}")).unwrap_or_default(),
            "cpu": info.cpu.clone().unwrap_or_default(),
            "threads": info.cpu_cores.unwrap_or(0),
            "gpu": gpu.map(|g| g.name.clone()).unwrap_or_default(),
            "vram_mb": gpu.and_then(|g| g.vram_gb).map_or(0, |v| (v * 1024.0).round() as u64),
            "ram_mb": info.ram_gb.map_or(0, |v| (v * 1024.0).round() as u64),
        },
        "log": log,
    })
}

// ---------------------------------------------------------------------------------------------
// The window's side.

/// What the Mods page shows: the link, the player, the friends and the party.
pub(crate) fn view() -> Value {
    with(|l| {
        let row = |f: &Friend| {
            json!({
            "id": f.id,
                "name": f.name,
                "handle": f.handle,
                "status": f.status,
                "playing": f.playing,
                "joinable": f.joinable,
                "invite": l.invites.get(&f.id),
                "avatar": l
                    .avatars
                    .get(&f.id)
                    .filter(|(hash, _)| f.avatar_hash.as_deref() == Some(hash.as_str()))
                    .map(|(_, picture)| picture),
                "via": f.via,
                "join": l.joins.get(&f.id),
            })
        };
        let friends: Vec<Value> = l.friends.iter().map(row).collect();
        let players: Vec<Value> = l.players.iter().map(row).collect();
        json!({
            "state": l.state,
            "wanted": l.wanted,
            "use_nick": l.use_nick,
            "error": l.error,
            "waiting": l.waiting,
            "me": l.me.as_ref().map(|m| json!({
                "name": m["username"],
                "tag": m["discriminator"],
                "handle": m["handle"],
                "avatar": kept_avatar(&m["avatar"]),
            })),
            // Signed in at all: through the MurCHAT app (`state` on) or the browser (`web`).
            "signed_in": (l.state == "on" && l.me.is_some()) || super::murchat_web::signed_in(),
            "web": super::murchat_web::view(),
            "friends": friends,
            "players": players,
            "asked_in": l.asked_in.as_ref().map(|(who, yes)| json!({ "from": who, "let_in": yes })),
            "join": l.join.as_ref().map(|j| json!({ "seq": j.seq, "from": j.from, "lobby": j.lobby, "state": j.state })),
            "reports": l.reports,
            "test": cfg!(feature = "testbuild"),
            // The one online switch: on, and the work it is doing.
            "online": l.wanted && super::mods::online_on(),
            "online_job": ONLINE.lock().unwrap().clone(),
            "report_ask": l.report.as_ref().and(l.report_ask.as_ref()).map(|(n, summary)| json!({ "seq": n, "summary": summary })),
            "report_state": l.report_state,
            "sessions": l.sessions,
            "session_ask": l.session.as_ref().and(l.session_ask.as_ref()).map(|(n, summary)| json!({ "seq": n, "summary": summary })),
        })
    })
}

/// A one-time token from MurCHAT for signing in to the LinkoArts Online server `server`
/// (`official`) with the MurCHAT account, and how long it lives, in seconds.
pub(crate) struct GameToken {
    pub token: String,
    pub server: String,
    pub expires_in: u64,
}

impl std::fmt::Debug for GameToken {
    // (Never the token itself, in a log or a test's failure.)
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        write!(f, "GameToken({}, {} s)", self.server, self.expires_in)
    }
}

/// The game token's answer as MurCHAT gives it (`{ token, server, expires_in }`).
pub(crate) fn game_token_of(data: &Value, asked: &str) -> Result<GameToken, String> {
    let token = data["token"].as_str().unwrap_or_default().trim();
    if token.is_empty() || token.len() > 4096 || token.chars().any(char::is_whitespace) {
        return Err("bad_answer".into());
    }
    let server = data["server"].as_str().unwrap_or(asked);
    if server != asked {
        return Err("unknown_server".into());
    }
    Ok(GameToken {
        token: token.to_owned(),
        server: server.to_owned(),
        expires_in: data["expires_in"].as_u64().unwrap_or(600).clamp(1, 3600),
    })
}

/// Asks the MurCHAT app on this PC for a game token for `server` (`linkoarts.game_token`) and
/// waits up to `wait` for it. Errors: `not_connected` (no link to MurCHAT now), MurCHAT's own
/// (`not_signed_in`, `no_scope`: the player has not allowed `game`, `unknown_server`,
/// `unavailable`), `timeout`.
pub(crate) fn game_token(server: &str, wait: Duration) -> Result<GameToken, String> {
    let asked = with(|l| {
        if l.state != "on" {
            return false;
        }
        l.game_token = None;
        send(l, "linkoarts.game_token", json!({ "server": server }));
        true
    });
    if !asked {
        return Err("not_connected".into());
    }
    let until = Instant::now() + wait;
    while Instant::now() < until {
        std::thread::sleep(Duration::from_millis(50));
        if let Some(answer) = with(|l| l.game_token.take()) {
            return answer.and_then(|data| game_token_of(&data, server));
        }
    }
    with(|l| l.game_problem = "timeout".into());
    Err("timeout".into())
}

/// Whether a MurCHAT account is signed in here: the link is on and MurCHAT said who the player
/// is, or the launcher signed in through the browser (`murchat_web.rs`). The online launcher plays
/// only so (`launcher.rs`, Play).
pub(crate) fn signed_in() -> bool {
    with(|l| l.state == "on" && l.me.is_some()) || super::murchat_web::signed_in()
}

/// Whether the launcher is linked with MurCHAT now, and why the last game token was refused
/// (empty when it was not).
pub(crate) fn game_link() -> (bool, String) {
    with(|l| (l.state == "on", l.game_problem.clone()))
}

/// The player's buttons: `connect`, `disconnect`, `nick` (on/off), `invite` (friends), and the
/// answer to an invite (`join_yes`, `join_no`).
pub(crate) fn act(what: &str, on: bool, ids: &[String]) -> Result<(), String> {
    if what == "join_yes" {
        join_yes(|| {});
        return Ok(());
    }
    if what == "online" {
        return online(on);
    }
    if what == "online_prepare" {
        prepare(false);
        return Ok(());
    }
    with(|l| {
        match what {
            "connect" => {
                l.wanted = true;
                l.state = "off";
                l.error.clear();
            }
            "disconnect" => {
                l.wanted = false;
                l.state = "off";
                forget_key();
            }
            "nick" => l.use_nick = on,
            "invite" => {
                for id in ids {
                    l.invites.insert(id.clone(), "pending".into());
                }
            }
            "clear_party" => l.invites.clear(),
            // Asks to join a friend's (or a server player's) open lobby.
            "join_friend" => {
                for id in ids {
                    ask_join(l, id);
                }
            }
            "join_no" => {
                let id = l.join.as_mut().and_then(|j| {
                    j.state = "declined".into();
                    j.invite_id.clone()
                });
                if let Some(id) = id {
                    send(
                        l,
                        "invite.respond",
                        json!({ "inviteId": id, "accept": false }),
                    );
                }
            }
            // The report waiting: this one goes / never, and the standing choice.
            "report_send" => {
                l.report_ok = l.report.is_some();
                l.report_ask = None;
            }
            "report_drop" => {
                l.report = None;
                l.report_ask = None;
            }
            "reports_ask" => l.reports = "ask".into(),
            // A test launcher: a report made as after a real crash, to see it reach MurCHAT.
            "simulate_crash" if cfg!(feature = "testbuild") => {
                let tail: Vec<String> = [
                    "LinkoArts Launcher Test: a crash simulated for a check of the reports.",
                    "ERROR larp_gpu: device removed (DXGI_ERROR_DEVICE_REMOVED 0x887A0005)",
                    "The game stopped: device_removed (exit code 0x887a0005).",
                ]
                .map(String::from)
                .to_vec();
                // (On a thread of its own: `crash` takes the lock this holds.)
                std::thread::spawn(move || {
                    crash(
                        "device_removed",
                        Some("0x887a0005"),
                        Some("тест: сымитированный вылет"),
                        &[],
                        &[],
                        &[],
                        &tail,
                    )
                });
            }
            // Every report this player sent, deleted in MurCHAT.
            // Through MurCHAT the ones it took, and straight on the server the ones this
            // install sent without it.
            "reports_delete" => {
                if l.state == "on" {
                    send(l, "report.deleteMine", json!({}));
                }
                l.report = None;
                l.session = None;
                l.report_state = "deleted".into();
                std::thread::spawn(|| {
                    if let Err(why) = delete_direct() {
                        log(&format!(
                            "direct delete of this install's reports failed: {why}"
                        ));
                    }
                });
            }
            // One yes is for both: a player who gives their logs is not asked again (the
            // owner, 11 Dec 2026); each can still be turned off on its own on the Mods page.
            "reports_always" | "sessions_always" => always(l),
            "reports_never" => {
                l.reports = "never".into();
                l.report = None;
                l.report_ask = None;
            }
            // The game's log after a start without a crash: this one / the standing choice.
            "session_send" => {
                l.session_ok = l.session.is_some();
                l.session_ask = None;
            }
            "session_drop" => {
                l.session = None;
                l.session_ask = None;
            }
            "sessions_ask" => l.sessions = "ask".into(),
            "sessions_never" => {
                l.sessions = "never".into();
                l.session = None;
                l.session_ask = None;
            }
            _ => return Err(format!("murchat: unknown action {what}")),
        }
        save(l);
        keep_pending(l);
        // A yes just given goes at once when MurCHAT will not take it (on a thread: this holds
        // the lock `flush_direct` takes).
        if (l.report_ok || l.session_ok) && !(l.wanted && l.state == "on") {
            std::thread::spawn(flush_direct);
        }
        Ok(())
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn report_times_are_iso() {
        assert_eq!(iso_time(0), "1970-01-01T00:00:00Z");
        assert_eq!(iso_time(1_796_861_465), "2026-12-10T00:11:05Z");
    }

    #[test]
    fn friends_pictures_are_asked_once_and_kept_by_hash() {
        let mut l = Link {
            state: "on",
            ..Link::default()
        };
        take_line(
            &mut l,
            r#"{"evt":"friends.update","data":[{"userId":"7","username":"Kira","avatarHash":"ab12cd34"},{"userId":"8","username":"Bob","avatarHash":null}]}"#,
        );
        // Only the friend with a picture is asked, once.
        let asks: Vec<&String> = l.out.iter().filter(|o| o.contains("avatar.get")).collect();
        assert_eq!(asks.len(), 1);
        assert!(asks[0].contains(r#""cmd":"avatar.get""#) && asks[0].contains(r#""userId":"7""#));
        let id = l.next_id;
        take_line(
            &mut l,
            &format!(
                r#"{{"id":{id},"ok":true,"data":{{"userId":"7","avatar":"data:image/webp;base64,AAAA","avatarHash":"ab12cd34"}}}}"#
            ),
        );
        assert_eq!(
            l.avatars.get("7").map(|(h, _)| h.as_str()),
            Some("ab12cd34")
        );
        // The same hash again: not asked again.
        l.out.clear();
        take_line(
            &mut l,
            r#"{"evt":"friends.update","data":[{"userId":"7","username":"Kira","avatarHash":"ab12cd34"}]}"#,
        );
        assert!(!l.out.iter().any(|o| o.contains("avatar.get")));
        // Not a picture: not kept.
        assert_eq!(kept_avatar(&json!("javascript:alert(1)")), None);
    }

    #[test]
    fn an_invite_that_comes_asks_and_one_taken_in_murchat_does_not() {
        let mut l = Link {
            state: "on",
            ..Link::default()
        };
        take_line(
            &mut l,
            r#"{"evt":"invite.received","data":{"inviteId":"i1","fromUserId":"7","fromName":"Kira#0042","lobby":"code:ABC123"}}"#,
        );
        let j = l.join.clone().unwrap();
        assert_eq!(
            (j.state.as_str(), j.from.as_str(), j.invite_id.as_deref()),
            ("ask", "Kira#0042", Some("i1"))
        );
        take_line(
            &mut l,
            r#"{"evt":"invite.accepted","data":{"fromUserId":"7","fromName":"Kira#0042","lobby":"code:ABC123"}}"#,
        );
        assert_eq!(l.join.as_ref().unwrap().state, "auto");
        assert_eq!(
            from_of_link("linkoarts://join?lobby=code%3AABC123&from=Kira%230042"),
            "Kira#0042"
        );
        assert_eq!(from_of_link("linkoarts://join?lobby=code%3AABC123"), "");
    }

    #[test]
    fn lobbies_are_the_agreed_forms_only() {
        assert!(valid_lobby("code:ABC123"));
        assert!(valid_lobby("room:r_1-2@node.eu-1"));
        assert!(!valid_lobby("code:AB"));
        assert!(!valid_lobby("code:ABC 12"));
        assert!(!valid_lobby("room:x"));
        assert!(!valid_lobby("http://evil"));
        assert_eq!(
            lobby_of_link("linkoarts://join?lobby=code%3AABC123").as_deref(),
            Some("code:ABC123")
        );
        assert_eq!(
            lobby_of_link("linkoarts://join/?lobby=room:r1@n1&x=1").as_deref(),
            Some("room:r1@n1")
        );
        assert_eq!(lobby_of_link("linkoarts://join?lobby=code:A;rm"), None);
        assert_eq!(lobby_of_link("murchat://join?lobby=code:ABC123"), None);
    }

    #[test]
    fn the_name_is_murchats_handle_or_its_transliteration() {
        assert_eq!(nick("Kira_99", "Кира", "1234"), "Kira_99");
        assert_eq!(nick("", "Женя Щукин", "1234"), "Zhenya_Schukin");
        assert_eq!(nick("", "Вася 🎮 Пупкин", "1"), "Vasya_Pupkin");
        assert_eq!(nick("", "Ъ", "0042"), "player0042");
        assert_eq!(nick("", "Очень длинное имя игрока", "1").len(), 20);
    }

    #[test]
    fn one_servers_game_token_is_not_taken_for_the_other() {
        // The RP server asked: an answer for the official server is refused, and the other way.
        assert!(game_token_of(&json!({ "token": "x", "server": "official" }), "rp").is_err());
        assert!(game_token_of(&json!({ "token": "x", "server": "rp" }), "official").is_err());
        assert_eq!(
            game_token_of(&json!({ "token": "x", "server": "rp" }), "rp")
                .unwrap()
                .server,
            "rp"
        );
    }

    #[test]
    fn a_game_token_is_asked_for_a_server_and_its_answer_or_refusal_kept() {
        let mut l = Link {
            state: "on",
            ..Link::default()
        };
        send(
            &mut l,
            "linkoarts.game_token",
            json!({ "server": "official" }),
        );
        assert!(l.out[0].contains(r#""cmd":"linkoarts.game_token""#));
        assert!(l.out[0].contains(r#""server":"official""#));
        let id = l.next_id;
        take_line(
            &mut l,
            &format!(
                r#"{{"id":{id},"ok":true,"data":{{"token":"abc.def","server":"official","expires_in":600}}}}"#
            ),
        );
        let data = l.game_token.take().unwrap().unwrap();
        let token = game_token_of(&data, "official").unwrap();
        assert_eq!((token.token.as_str(), token.expires_in), ("abc.def", 600));
        // Never the token in a log line.
        assert!(!format!("{token:?}").contains("abc.def"));
        // A token for another server is not taken; nor an empty one.
        assert!(game_token_of(&json!({ "token": "x", "server": "other" }), "official").is_err());
        assert!(game_token_of(&json!({ "token": "", "server": "official" }), "official").is_err());
        // The permission not given: the window says what to do.
        send(
            &mut l,
            "linkoarts.game_token",
            json!({ "server": "official" }),
        );
        let id = l.next_id;
        take_line(
            &mut l,
            &format!(r#"{{"id":{id},"ok":false,"error":"no_scope"}}"#),
        );
        assert_eq!(l.game_token.take(), Some(Err("no_scope".to_owned())));
        assert_eq!(l.game_problem, "no_scope");
        // The scope is asked for in hello.
        l.out.clear();
        hello(&mut l);
        assert!(l.out[0].contains(r#""game""#));
    }

    #[test]
    fn murchats_lines_change_the_link() {
        let mut l = Link {
            state: "asking",
            ..Link::default()
        };
        send(&mut l, "hello", json!({}));
        l.out.clear();
        take_line(&mut l, r#"{"id":1,"ok":true,"data":{}}"#);
        assert_eq!(l.state, "on");
        // identity, friends and players from shared servers were asked for.
        assert_eq!(l.out.len(), 3);
        take_line(
            &mut l,
            r#"{"id":3,"ok":true,"data":[{"userId":"7","username":"Кира","handle":"Kira","status":"online","activity":{"name":"LinkoArts build","joinable":true}}]}"#,
        );
        assert_eq!(l.friends.len(), 1);
        assert!(l.friends[0].playing && l.friends[0].joinable);
        take_line(
            &mut l,
            r#"{"evt":"invite.declined","data":{"toUserId":"7","lobby":"code:ABC123"}}"#,
        );
        assert_eq!(l.invites.get("7").map(String::as_str), Some("declined"));
        // An invite MurCHAT refused: the wire has the command, the friend's row the reason.
        l.out.clear();
        send(&mut l, "invite.send:7", json!({ "toUserId": "7" }));
        assert!(l.out[0].contains(r#""cmd":"invite.send""#));
        let id = l.next_id;
        take_line(
            &mut l,
            &format!(r#"{{"id":{id},"ok":false,"error":"rate_limited"}}"#),
        );
        assert_eq!(
            l.invites.get("7").map(String::as_str),
            Some("failed:rate_limited")
        );
        take_line(
            &mut l,
            r#"{"evt":"invite.joining","data":{"toUserId":"7"}}"#,
        );
        assert_eq!(l.invites.get("7").map(String::as_str), Some("joining"));
        // Not signed in: kept, tried again.
        let mut n = Link {
            wanted: true,
            ..Link::default()
        };
        send(&mut n, "hello", json!({}));
        take_line(&mut n, r#"{"id":1,"ok":false,"error":"not_signed_in"}"#);
        assert!(n.wanted);
        assert_eq!(n.state, "not_signed_in");
        // A refused key: asked again only at the player's button.
        let mut l = Link {
            wanted: true,
            ..Link::default()
        };
        send(&mut l, "hello", json!({}));
        take_line(&mut l, r#"{"id":1,"ok":false,"error":"key_revoked"}"#);
        assert!(!l.wanted);
        assert_eq!(l.state, "revoked");
    }

    #[test]
    fn f10_gets_online_friends_first_and_their_invites() {
        let mut l = Link {
            friends: vec![
                Friend {
                    id: "1".into(),
                    name: "Zed".into(),
                    status: "offline".into(),
                    ..Friend::default()
                },
                Friend {
                    id: "2".into(),
                    name: "Ann".into(),
                    status: "online".into(),
                    ..Friend::default()
                },
            ],
            ..Link::default()
        };
        l.invites.insert("2".into(), "sent".into());
        let text = f10_text(&l, Some("code:ABC123"));
        assert!(text.contains("lobby = code:ABC123\r\n"));
        let ann = text.find("name = Ann").unwrap();
        let zed = text.find("name = Zed").unwrap();
        assert!(ann < zed);
        assert!(text.contains("invite = sent\r\n"));
    }

    #[test]
    fn a_session_log_keeps_the_start_the_speed_over_the_game_and_the_end() {
        let head: Vec<String> = vec![
            "settings       settings.ini: 15 of 103 options set: resolution=1920x1080, frame_generation=3x".into(),
            "\u{1b}[2m2026-12-11T01:49:29Z\u{1b}[0m  INFO larp_gpu::pager: automatic budget 2396 MB".into(),
        ];
        let mut log: Vec<String> = Vec::new();
        for i in 0..2000 {
            log.push(format!(
                "2026-12-11T02:{:02}:{:02}Z  INFO larp_gpu::host: 4{}.0 fps, 23.3 ms/frame",
                i / 60 % 60,
                i % 60,
                i % 10
            ));
            log.push(format!(
                "2026-12-11T02:{:02}:{:02}Z  WARN larp_gpu::descriptor::host: null slot",
                i / 60 % 60,
                i % 60
            ));
        }
        log.push("Session playtime 1h 56m · 46.6 FPS average across 30 renderer readings\nFrame rate (after the first 2 min, 17 readings): average 46.4, median 44.3".into());
        let text = session_text(
            &Ended::Stopped,
            "VICTORY_HDR=1\nVICTORY_X=C:\\Users\\a",
            &[],
            &head,
            &log,
            "",
        );
        assert!(text.len() <= SESSION_LOG_MAX);
        assert!(text.contains("pressed Stop"));
        assert!(text.contains("frame_generation=3x"));
        assert!(text.contains("automatic budget 2396 MB") && !text.contains('\u{1b}'));
        assert!(text.contains("Session playtime 1h 56m"));
        assert!(text.contains("VICTORY_HDR=1") && text.contains("VICTORY_X=(value not shown)"));
        // The repeated warning once, the speed spread (at most 90 lines of it).
        assert!(text.contains("WARN larp_gpu::descriptor::host: null slot"));
        assert!(text.matches("== Warnings").count() == 1);
        let speed = text
            .split("== Speed and memory over the game")
            .nth(1)
            .unwrap()
            .split("== ")
            .next()
            .unwrap();
        assert!(speed.lines().filter(|l| l.contains(" fps, ")).count() <= 90);
        assert!(text.contains("== Last lines"));
        // A start of 160 lines of 4000 characters leaves the end its place.
        let fat: Vec<String> = (0..160)
            .map(|i| format!("settings {i} {}", "x".repeat(3990)))
            .collect();
        let mut long = log.clone();
        long.push("2026-12-11T11:07:00Z  INFO the very last line".into());
        let text = session_text(&Ended::Closed, "", &[], &fat, &long, "");
        assert!(text.len() <= SESSION_LOG_MAX, "{}", text.len());
        assert!(text.contains("the very last line"));
        assert!(text.contains("Ended: the game closed without a crash."));
        // Closed from outside: said as such, and no crash.
        let text = session_text(
            &Ended::Outside("0xcfffffff".into()),
            "",
            &[],
            &head,
            &log,
            "",
        );
        assert!(text.contains("closed from outside (exit code 0xcfffffff"));
        assert_eq!(
            session_summary(&Ended::Outside("1".into()), "1h 2m", Some("46.4")),
            "session closed from outside 1h 2m · 46.4 fps"
        );
        assert!(text.contains("== Speed and memory over the game\n2026"));
    }

    #[test]
    fn both_reports_say_what_the_start_played_at() {
        let settings = vec![
            "Start variables: LARP_UPSCALER=dlss".to_owned(),
            "Keys changed from the layout: jump=X".to_owned(),
        ];
        let head = vec!["start line".to_owned()];
        let crash = crash_text(&settings, &head, &[], &["last".into()], "");
        assert!(
            crash.starts_with("== Settings and controls\nStart variables: LARP_UPSCALER=dlss\n")
        );
        assert!(crash.contains("jump=X") && crash.contains("== Last lines\nlast"));
        // A start Windows refused has no start lines: the settings still go.
        let refused = crash_text(&settings, &[], &[], &["why".into()], "");
        assert!(refused.contains("LARP_UPSCALER=dlss") && refused.ends_with("why"));
        let session = session_text(&Ended::Closed, "", &settings, &head, &[], "");
        let at = session.find("== Settings and controls").unwrap();
        assert!(session[..at].starts_with("== Session\n"));
        assert!(at < session.find("== Start").unwrap());
        // No settings (another build): no part.
        assert!(!crash_text(&[], &head, &[], &[], "").contains("Settings and controls"));
    }

    #[test]
    fn a_crash_report_starts_with_the_start_and_keeps_the_end() {
        let head: Vec<String> = (0..2000).map(|i| format!("start line {i:05}")).collect();
        let tail: Vec<String> = (0..9000)
            .map(|i| format!("\u{1b}[31mlast line {i:05}\u{1b}[0m"))
            .collect();
        let text = crash_text(&[], &head, &[], &tail, "");
        assert!(text.len() <= 60 * 1024, "{}", text.len());
        assert!(text.starts_with("== Start (settings, card, mods)\nstart line 00000\n"));
        assert!(text.contains("\n== Last lines\n"));
        assert!(
            text.ends_with("last line 08999"),
            "{}",
            &text[text.len() - 40..]
        );
        assert!(!text.contains('\u{1b}'));
        let start = text.split("== Last lines").next().unwrap();
        assert!(start.len() <= CRASH_HEAD_MAX);
        // No head (a start that printed nothing): the last lines alone, as before.
        assert_eq!(
            crash_text(&[], &[], &[], &["a".into(), "b".into()], ""),
            "a\nb"
        );
    }

    #[test]
    fn a_crash_report_says_the_shader_heap_question_its_answer_and_how_it_went() {
        // 14 Dec 2026, 18:16: an 8 minute game, the start's lines ended before the world, and the
        // game's question (asked in the world) was in neither part of the report.
        let head: Vec<String> = vec![
            "nvidia         shader heap: 512 MiB, the driver's default".into(),
            "settings       menu: LARP_PROMPTS=live".into(),
        ];
        let mut noted = Vec::new();
        for line in [
            "nvidia         shader heap: 512 MiB, the driver's default",
            "2026-12-14T13:08:00Z  INFO larp_gpu::host: a frame",
            "settings       shader heap: 512 MiB, below the 2048 MiB this card wants: asked in the game",
            "settings       heap ask: raise",
            "settings       nv-profile: cancelled (UAC)",
        ] {
            keep_noted(&mut noted, line);
        }
        assert_eq!(noted.len(), 4);
        let tail: Vec<String> = vec!["ERROR larp_gpu::host: device removed".into()];
        let text = crash_text(&[], &head, &noted, &tail, "");
        let start = text.split("== Last lines").next().unwrap();
        assert!(start.contains("== NVIDIA shader heap during the game\nsettings       shader heap: 512 MiB, below the 2048 MiB this card wants: asked in the game\nsettings       heap ask: raise\nsettings       nv-profile: cancelled (UAC)\n"), "{start}");
        // The start's own line is not said twice.
        assert_eq!(text.matches("the driver's default").count(), 1);
        // Nothing noted: no section.
        assert!(!crash_text(&[], &head, &[], &tail, "").contains("during the game"));
        for _ in 0..100 {
            keep_noted(&mut noted, "settings       heap ask: esc");
        }
        assert_eq!(noted.len(), NOTED_MAX);
    }

    #[test]
    fn kept_session_lines_span_the_whole_game_and_keep_every_warning() {
        let mut kept = Vec::new();
        keep_for_session(
            &mut kept,
            "2026-12-11T14:00:00Z  INFO larp::mods: nothing to keep",
        );
        keep_for_session(
            &mut kept,
            "2026-12-11T14:00:01Z  WARN larp_gpu::host: early warning",
        );
        for i in 0..20_000 {
            keep_for_session(
                &mut kept,
                &format!("2026-12-11T14:00:02Z  INFO larp_gpu::host: 30.0 fps, reading {i:05}"),
            );
        }
        assert!(kept.len() <= SESSION_KEPT_MAX);
        assert_eq!(
            kept[0],
            "2026-12-11T14:00:01Z  WARN larp_gpu::host: early warning"
        );
        // Thinned, but still from the start of the game to its end.
        assert!(
            kept[1].ends_with("reading 00") || kept[1].contains("reading 000"),
            "{}",
            kept[1]
        );
        assert!(
            kept.last().unwrap().contains("reading 1999"),
            "{}",
            kept.last().unwrap()
        );
    }

    #[test]
    fn session_logs_leave_the_hours_room_for_a_crash() {
        let now = std::time::Instant::now();
        let ago = |m: u64| now - std::time::Duration::from_secs(m * 60);
        assert!(room_for_session(&[], now));
        assert!(room_for_session(&[(ago(10), true)], now));
        // Two session logs this hour: no third.
        assert!(!room_for_session(&[(ago(10), true), (ago(20), true)], now));
        // Three reports of any kind this hour: none.
        assert!(!room_for_session(
            &[(ago(1), false), (ago(2), false), (ago(3), true)],
            now
        ));
        // An hour on, they no longer count.
        assert!(room_for_session(
            &[(ago(61), true), (ago(62), true), (ago(70), false)],
            now
        ));
    }

    #[test]
    fn a_session_summary_starts_with_session_and_its_play_time_is_read() {
        assert_eq!(
            played_secs("Session playtime 1h 56m · 46.6 FPS average"),
            Some(6960)
        );
        assert_eq!(
            played_secs("Session playtime 12m · FPS unavailable"),
            Some(720)
        );
        assert_eq!(played_secs("Session playtime 45s · x"), Some(45));
        assert_eq!(played_secs("Session playtime <1s · x"), Some(0));
        assert_eq!(played_secs("nothing"), None);
        assert_eq!(
            session_summary(&Ended::Stopped, "1h 56m", Some("46.4")),
            "session stopped 1h 56m · 46.4 fps"
        );
        assert_eq!(session_summary(&Ended::Closed, "", None), "session ended");
        assert!(session_summary(&Ended::Closed, "3m", None).starts_with("session "));
    }

    #[test]
    fn one_yes_sends_both_kinds_and_what_waits_is_kept_until_sent() {
        let mut l = Link {
            reports: "ask".into(),
            sessions: "ask".into(),
            report: Some(json!({ "kind": "crash" })),
            report_ask: Some((1, "x".into())),
            ..Link::default()
        };
        // Asked, not yet let go: nothing kept.
        assert!(pending_json(&l).is_none());
        always(&mut l);
        assert_eq!(
            (l.reports.as_str(), l.sessions.as_str()),
            ("always", "always")
        );
        assert!(l.report_ok && l.report_ask.is_none() && !l.session_ok);
        let kept = pending_json(&l).unwrap();
        assert_eq!(kept["report"]["kind"], "crash");
        assert!(kept["session"].is_null());
    }

    #[test]
    fn an_install_mark_is_what_the_server_takes() {
        let id = new_install_id();
        assert_eq!(id.len(), 32);
        assert!(valid_install_id(&id));
        assert_ne!(id, new_install_id());
        assert!(!valid_install_id("short"));
        assert!(!valid_install_id("has space in it 123456"));
    }

    #[test]
    fn a_line_too_long_is_cut_and_says_so() {
        assert_eq!(short_line("short", 10), "short");
        let long = "я".repeat(3000);
        let cut = short_line(&long, 2001);
        assert!(
            cut.len() < 2100 && cut.ends_with("more characters)"),
            "{}",
            cut.len()
        );
    }

    #[test]
    fn a_crash_log_goes_without_its_colours() {
        assert_eq!(
            without_colours("\u{1b}[2m2026\u{1b}[0m \u{1b}[32m INFO\u{1b}[0m larp: 30 fps"),
            "2026  INFO larp: 30 fps"
        );
        assert_eq!(
            without_colours("no colours [2m here"),
            "no colours [2m here"
        );
    }

    #[test]
    fn asks_to_join_a_friend_or_a_server_player_and_goes_on_when_let_in() {
        DRY.store(true, std::sync::atomic::Ordering::Relaxed);
        let mut l = Link {
            state: "on",
            ..Link::default()
        };
        take_line(
            &mut l,
            r#"{"evt":"friends.update","data":[{"userId":"7","username":"Kira","status":"online","activity":{"name":"LinkoArts build","joinable":true}}]}"#,
        );
        // People from shared servers: friends among them are not listed twice.
        send(&mut l, "players", json!({}));
        let id = l.next_id;
        take_line(
            &mut l,
            &format!(
                r#"{{"id":{id},"ok":true,"data":{{"players":[{{"userId":"7","username":"Kira"}},{{"userId":"9","username":"Bob","viaServer":"Cats","joinable":true,"status":"online"}}]}}}}"#
            ),
        );
        assert_eq!(l.players.len(), 1);
        assert_eq!(l.players[0].via, "Cats");
        // Nobody unknown is asked for.
        l.out.clear();
        ask_join(&mut l, "42");
        assert!(l.out.is_empty());
        // Asking: once, until it is answered.
        ask_join(&mut l, "9");
        ask_join(&mut l, "9");
        assert_eq!(l.out.len(), 1);
        assert!(
            l.out[0].contains(r#""cmd":"join.request""#) && l.out[0].contains(r#""toUserId":"9""#)
        );
        assert_eq!(l.joins.get("9").map(String::as_str), Some("asking"));
        // MurCHAT refuses at once when there is no open lobby.
        ask_join(&mut l, "7");
        let id = l.next_id;
        take_line(
            &mut l,
            &format!(r#"{{"id":{id},"ok":false,"error":"not_joinable"}}"#),
        );
        assert_eq!(
            l.joins.get("7").map(String::as_str),
            Some("failed:not_joinable")
        );
        // Let in: the lobby goes on with no second question.
        take_line(
            &mut l,
            r#"{"evt":"join.granted","data":{"requestId":"r1","fromUserId":"9","fromName":"Bob","lobby":"code:QWE123"}}"#,
        );
        assert_eq!(l.joins.get("9").map(String::as_str), Some("granted"));
        let j = l.join.as_ref().unwrap();
        assert_eq!(
            (j.state.as_str(), j.lobby.as_str(), j.from.as_str()),
            ("auto", "code:QWE123", "Bob")
        );
        take_line(
            &mut l,
            r#"{"evt":"join.denied","data":{"requestId":"r2","fromUserId":"7","fromName":"Kira"}}"#,
        );
        assert_eq!(l.joins.get("7").map(String::as_str), Some("denied"));
        // F10 sees both, with what became of the asking.
        let text = f10_text(&l, None);
        assert!(text.contains("via = Cats\r\n") && text.contains("join = granted\r\n"));
        assert!(text.contains("joinable = 1\r\n"));
        // Someone asks to join this player, who has no lobby now: no.
        l.out.clear();
        take_line(
            &mut l,
            r#"{"evt":"join.requested","data":{"requestId":"r9","fromUserId":"9","fromName":"Bob","viaServer":"Cats"}}"#,
        );
        assert!(
            l.out[0].contains(r#""cmd":"join.respond""#) && l.out[0].contains(r#""deny":true"#)
        );
        assert_eq!(l.asked_in, Some(("Bob".to_owned(), false)));
        // players.changed asks again, once while an answer is awaited.
        l.out.clear();
        take_line(&mut l, r#"{"evt":"players.changed","data":{}}"#);
        take_line(&mut l, r#"{"evt":"players.changed","data":{}}"#);
        assert_eq!(l.out.len(), 1);
    }

    /// Talks to a stand-in MurCHAT (PowerShell's named pipe server, the agreed protocol) on a
    /// channel of its own; the files go to a temporary folder.
    #[test]
    #[ignore = "starts PowerShell; run by hand"]
    #[cfg(windows)]
    fn talks_to_a_stand_in_murchat() {
        let dir = std::env::temp_dir().join(format!("murchat-test-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::env::set_var("LINKOARTS_MURCHAT_DIR", &dir);
        DRY.store(true, std::sync::atomic::Ordering::Relaxed);
        let script = r#"
$s = New-Object System.IO.Pipes.NamedPipeServerStream($env:MC_PIPE,'InOut')
$s.WaitForConnection()
$enc = New-Object System.Text.UTF8Encoding($false)
$r = New-Object System.IO.StreamReader($s, $enc); $w = New-Object System.IO.StreamWriter($s, $enc); $w.AutoFlush = $true
while (($l = $r.ReadLine()) -ne $null) {
  $m = $l | ConvertFrom-Json
  Add-Content -Path $env:MC_LOG -Value $l -Encoding UTF8
  switch ($m.cmd) {
    'hello'    { $w.WriteLine('{"id":' + $m.id + ',"ok":true,"data":{"appKey":"k-0123456789"}}') }
    'identity' { $w.WriteLine('{"id":' + $m.id + ',"ok":true,"data":{"userId":"1","username":"Kira","discriminator":"0042","handle":"Kira"}}') }
    'friends'  { $w.WriteLine('{"id":' + $m.id + ',"ok":true,"data":[{"userId":"7","username":"Zhenya","handle":"Zhenya","status":"online"}]}')
                 $w.WriteLine('{"evt":"invite.accepted","data":{"fromUserId":"7","lobby":"code:QWE123"}}') }
    default    { $w.WriteLine('{"id":' + $m.id + ',"ok":true,"data":{}}') }
  }
}
"#;
        let log = dir.join("server.log");
        // A channel of this test's own: never a MurCHAT that runs on this PC.
        let pipe_name = format!("linkoarts-unit-{}", std::process::id());
        let mut server = std::process::Command::new("powershell")
            .args(["-NoProfile", "-Command", script])
            .env("MC_LOG", &log)
            .env("MC_PIPE", &pipe_name)
            .spawn()
            .unwrap();
        std::thread::sleep(Duration::from_millis(3000));
        with(|l| {
            l.wanted = true;
            l.state = "off";
        });
        let until = Instant::now() + Duration::from_secs(8);
        run_on(&format!(r"\\.\pipe\{pipe_name}"), || {}, &|| {
            Instant::now() > until
        });
        let _ = server.kill();
        let _ = server.wait();
        let sent = std::fs::read_to_string(&log).unwrap_or_default();
        let v = view();
        println!("sent:\n{sent}\nview: {v}");
        assert!(sent.contains(r#""cmd":"hello""#) && sent.contains(r#""scheme":"linkoarts""#));
        assert_eq!(v["state"], "on");
        assert_eq!(v["me"]["handle"], "Kira");
        assert_eq!(v["friends"][0]["name"], "Zhenya");
        // The key was kept (sealed with DPAPI), and the taken invite is there for the window.
        assert_eq!(load_key().as_deref(), Some("k-0123456789"));
        assert!(std::fs::read(dir.join("key.bin"))
            .is_ok_and(|b| !b.windows(12).any(|w| w == b"k-0123456789")));
        assert_eq!(v["join"]["from"], "Zhenya");
        assert_eq!(v["join"]["lobby"], "code:QWE123");
        let _ = std::fs::remove_dir_all(&dir);
    }
}
