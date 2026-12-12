//! LinkoArts: the Linkomods page of the classic F10 panel.
//!
//! LinkoArts Launcher writes `mods\linkomods.ini` at every Play: the mods switched on for this
//! start, in the launcher's order, each with its keys and the settings this page may change
//! (the mod's own ini file, a key, its choices, and whether the mod takes a change at once or
//! at the next start). The page lists exactly those mods: with only the multiplayer on, only
//! its settings are here. A change is written into the mod's file at once; a mod that rereads
//! its file (Kerosene Multi does, once a second) takes it while playing.
//!
//! The file, one section per mod and per setting, a setting belonging to the mod before it:
//!
//! ```ini
//! [mod]
//! id = kerosene-multi
//! name = Kerosene Multi
//! keys.ru = 1 - меню лобби
//! keys.en = 1: the lobby menu
//! [setting]
//! file = C:\...\mods\Multi\settings.ini
//! key = enabled
//! label.ru = Онлайн
//! label.en = Online
//! about.ru = ...
//! about.en = ...
//! when = now
//! default = 0
//! choices = 0:выкл:off|1:вкл:on
//! ```

use std::path::{Path, PathBuf};

use super::*;

/// The page's place among the tabs.
pub(super) const TAB_MODS: usize = 3;

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Choice {
    pub(in crate::settings) value: String,
    ru: String,
    en: String,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Setting {
    file: PathBuf,
    key: String,
    pub(in crate::settings) label: [String; 2],
    pub(in crate::settings) about: [String; 2],
    /// Taken while playing (`now`) or at the next start.
    pub(in crate::settings) now: bool,
    default: String,
    pub(in crate::settings) choices: Vec<Choice>,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Mod {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) keys: [String; 2],
    pub(in crate::settings) settings: Vec<Setting>,
}

/// One line of the page.
#[derive(Debug, Clone, Copy, PartialEq)]
enum Line {
    /// No manifest, or no mod on.
    Nothing,
    Mod(usize),
    Setting(usize, usize),
}

/// The text in the menu's language: `[ru, en]`, English when the Russian is missing.
pub(in crate::settings) fn pick_text(texts: &[String; 2]) -> &str {
    if russian() && !texts[0].is_empty() {
        &texts[0]
    } else {
        &texts[1]
    }
}

/// Where the launcher writes the manifest: the package's `mods` folder, beside the runner's
/// own folder or in it (as the runner looks for mods, `apps/larp/src/mods.rs`).
fn manifest_path() -> Option<PathBuf> {
    let exe = std::env::current_exe().ok()?;
    let bin = exe.parent()?;
    [
        bin.parent().map(|root| root.join("mods")),
        Some(bin.join("mods")),
    ]
    .into_iter()
    .flatten()
    .map(|dir| dir.join("linkomods.ini"))
    .find(|p| p.is_file())
}

/// The manifest's mods, in its order.
fn parse(text: &str) -> Vec<Mod> {
    let mut mods: Vec<Mod> = Vec::new();
    let mut in_setting = false;
    for raw in text.trim_start_matches('\u{feff}').lines() {
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') || line.starts_with(';') {
            continue;
        }
        match line {
            "[mod]" => {
                mods.push(Mod::default());
                in_setting = false;
                continue;
            }
            "[setting]" => {
                if let Some(m) = mods.last_mut() {
                    m.settings.push(Setting::default());
                    in_setting = true;
                }
                continue;
            }
            _ => {}
        }
        let Some((key, value)) = line.split_once('=') else {
            continue;
        };
        let (key, value) = (key.trim(), value.trim().to_owned());
        let Some(m) = mods.last_mut() else { continue };
        if in_setting {
            let Some(s) = m.settings.last_mut() else {
                continue;
            };
            match key {
                "file" => s.file = PathBuf::from(value),
                "key" => s.key = value,
                "label.ru" => s.label[0] = value,
                "label.en" => s.label[1] = value,
                "about.ru" => s.about[0] = value,
                "about.en" => s.about[1] = value,
                "when" => s.now = value.eq_ignore_ascii_case("now"),
                "default" => s.default = value,
                "choices" => {
                    s.choices = value
                        .split('|')
                        .filter_map(|c| {
                            let mut parts = c.splitn(3, ':');
                            let value = parts.next()?.trim().to_owned();
                            let ru = parts.next().unwrap_or("").trim().to_owned();
                            let en = parts.next().unwrap_or("").trim().to_owned();
                            (!value.is_empty()).then(|| {
                                let en = if en.is_empty() { value.clone() } else { en };
                                let ru = if ru.is_empty() { en.clone() } else { ru };
                                Choice { value, ru, en }
                            })
                        })
                        .collect()
                }
                _ => {}
            }
        } else {
            match key {
                "id" => m.id = value,
                "name" => m.name = value,
                "keys.ru" => m.keys[0] = value,
                "keys.en" => m.keys[1] = value,
                _ => {}
            }
        }
    }
    for m in &mut mods {
        m.settings.retain(|s| {
            !s.key.is_empty() && !s.choices.is_empty() && !s.file.as_os_str().is_empty()
        });
    }
    mods.retain(|m| !m.name.is_empty());
    mods
}

/// LinkoArts Launcher's MurCHAT friends (`mods\murchat.ini`, rewritten while the launcher is
/// connected to MurCHAT for PC): who can be invited to the game from here.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Friend {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    /// The name MurCHAT gives them in the multiplayer (how the lobby lists them).
    pub(in crate::settings) handle: String,
    /// `online`, `idle`, `dnd`, `offline`.
    pub(in crate::settings) status: String,
    pub(in crate::settings) playing: bool,
    /// What became of the invite: `pending`, `sent`, `joining`, `declined`, `expired`,
    /// `failed:...`, or empty.
    pub(in crate::settings) invite: String,
    /// Their lobby is open to them (they play online with friends).
    pub(in crate::settings) joinable: bool,
    /// Not a friend: from this shared MurCHAT server, playing now.
    pub(in crate::settings) via: String,
    /// Asking to join their lobby: `asking`, `granted`, `denied`, `expired`, `failed:...`.
    pub(in crate::settings) join: String,
}

impl Friend {
    /// Their lobby can be asked to join.
    pub(in crate::settings) fn open(&self) -> bool {
        self.joinable && (self.playing || !self.via.is_empty())
    }
}

/// The friends file's friends and the lobby, `None` without the file (no MurCHAT link).
pub(in crate::settings) fn friends() -> Option<(Vec<Friend>, String)> {
    let path = manifest_path()?.with_file_name("murchat.ini");
    let text = std::fs::read_to_string(path).ok()?;
    Some(parse_friends(&text))
}

fn parse_friends(text: &str) -> (Vec<Friend>, String) {
    let mut out: Vec<Friend> = Vec::new();
    let mut lobby = String::new();
    for raw in text.trim_start_matches('\u{feff}').lines() {
        let line = raw.trim();
        if line == "[friend]" {
            out.push(Friend::default());
            continue;
        }
        let Some((k, v)) = line.split_once('=') else {
            continue;
        };
        let (k, v) = (k.trim(), v.trim().to_owned());
        match out.last_mut() {
            None if k == "lobby" => lobby = v,
            Some(f) => match k {
                "id" => f.id = v,
                "name" => f.name = v,
                "handle" => f.handle = v,
                "status" => f.status = v,
                "playing" => f.playing = v == "1",
                "invite" => f.invite = v,
                "joinable" => f.joinable = v == "1",
                "via" => f.via = v,
                "join" => f.join = v,
                _ => {}
            },
            None => {}
        }
    }
    out.retain(|f| !f.id.is_empty());
    (out, lobby)
}

/// A player of the lobby, as Kerosene Multi (LinkoArts' version) writes them in its status file:
/// `playing`, `connecting`, `lost` or `left`.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Member {
    pub(in crate::settings) name: String,
    pub(in crate::settings) state: String,
}

/// The multiplayer as it stands now (`mods\Multi\status.ini`, rewritten every second while the
/// mod runs): its state (`connected`, `connecting`, `error`, `off`), the lobby's code, this
/// player's name and the other players. `None` when the mod writes nothing (not running).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Lobby {
    pub(in crate::settings) state: String,
    pub(in crate::settings) code: String,
    pub(in crate::settings) me: String,
    pub(in crate::settings) players: u32,
    pub(in crate::settings) members: Vec<Member>,
}

pub(in crate::settings) fn lobby() -> Option<Lobby> {
    let path = manifest_path()?.with_file_name("Multi").join("status.ini");
    let age = std::fs::metadata(&path).ok()?.modified().ok()?.elapsed().ok()?;
    if age > std::time::Duration::from_secs(5) {
        return None;
    }
    Some(parse_lobby(&std::fs::read_to_string(path).ok()?))
}

fn parse_lobby(text: &str) -> Lobby {
    let mut lobby = Lobby::default();
    let mut in_player = false;
    for raw in text.lines() {
        let line = raw.trim();
        if line == "[player]" {
            lobby.members.push(Member::default());
            in_player = true;
            continue;
        }
        let Some((k, v)) = line.split_once('=') else { continue };
        let (k, v) = (k.trim(), v.trim().to_owned());
        match (in_player, k) {
            (true, "name") => {
                if let Some(m) = lobby.members.last_mut() {
                    m.name = v;
                }
            }
            (true, "state") => {
                if let Some(m) = lobby.members.last_mut() {
                    m.state = v;
                }
            }
            (false, "state") => lobby.state = v,
            (false, "code") => lobby.code = v,
            (false, "me") => lobby.me = v,
            (false, "players") => lobby.players = v.parse().unwrap_or(0),
            _ => {}
        }
    }
    lobby.members.retain(|m| !m.name.is_empty());
    lobby
}

/// A lobby player's state in the menu's words.
pub(in crate::settings) fn member_state(state: &str) -> &'static str {
    match (state, russian()) {
        ("playing", true) => "в игре",
        ("playing", false) => "in the game",
        ("connecting", true) => "подключается, загрузка",
        ("connecting", false) => "joining, loading",
        ("lost", true) => "нет связи",
        ("lost", false) => "connection lost",
        ("left", true) => "вышел",
        ("left", false) => "left",
        (_, true) => "в лобби",
        (_, false) => "in the lobby",
    }
}

/// A mod F10 can ask LinkoArts Launcher to get and switch on (`mods\linkomods-offer.ini`):
/// `state` is `on`, `busy`, `failed:<why>`, `off` or `missing`.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Offer {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) state: String,
}

pub(in crate::settings) fn offers() -> Vec<Offer> {
    let Some(path) = manifest_path().map(|p| p.with_file_name("linkomods-offer.ini")) else {
        return Vec::new();
    };
    let text = std::fs::read_to_string(path).unwrap_or_default();
    let mut out: Vec<Offer> = Vec::new();
    for raw in text.lines() {
        let line = raw.trim();
        if line == "[offer]" {
            out.push(Offer::default());
            continue;
        }
        let (Some(o), Some((k, v))) = (out.last_mut(), line.split_once('=')) else { continue };
        match k.trim() {
            "id" => o.id = v.trim().to_owned(),
            "name" => o.name = v.trim().to_owned(),
            "state" => o.state = v.trim().to_owned(),
            _ => {}
        }
    }
    out.retain(|o| !o.id.is_empty());
    out
}

/// Asks the launcher to get and switch on mod `id` (`mods\linkomods-request.ini`).
pub(in crate::settings) fn ask_enable(id: &str) -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("linkomods-request.ini");
    std::fs::write(path, format!("enable = {id}\r\n")).map_err(|e| e.to_string())
}

/// Joins the private lobby `code` (6 letters and digits): it goes into the multiplayer's own
/// settings, which it reads again every second (a public lobby chosen before is let go).
pub(in crate::settings) fn join_code(code: &str) -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("Multi")
        .join("settings.ini");
    let mut text = std::fs::read_to_string(&path).map_err(|e| e.to_string())?;
    for (key, value) in [("lobby_public", "0"), ("lobby_room", ""), ("lobby_node", "")] {
        if ini_get(&text, key).is_some() {
            text = ini_set(&text, key, value);
        }
    }
    text = ini_set(&text, "lobby_code", code);
    text = ini_set(&text, "enabled", "1");
    std::fs::write(path, text).map_err(|e| e.to_string())
}

/// A public lobby of the multiplayer's list (`mods\Multi\lobbies.ini`, written by the mod when
/// asked with [`multi_command`] `refresh`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct PublicLobby {
    /// The full id to join with (`public::...`).
    pub(in crate::settings) room: String,
    pub(in crate::settings) node: String,
    pub(in crate::settings) players: u32,
    pub(in crate::settings) max: u32,
    pub(in crate::settings) open: bool,
    pub(in crate::settings) name: String,
    /// The lobby's class and region, as the nodes list them.
    pub(in crate::settings) class: String,
    pub(in crate::settings) region: String,
}

/// The public lobby list: its state (`ok`, `loading`, `error:<why>`, empty: never asked), when
/// it was made (Unix seconds) and the lobbies.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct PublicList {
    pub(in crate::settings) state: String,
    pub(in crate::settings) updated: u64,
    pub(in crate::settings) lobbies: Vec<PublicLobby>,
}

pub(in crate::settings) fn public_lobbies() -> PublicList {
    manifest_path()
        .map(|p| p.with_file_name("Multi").join("lobbies.ini"))
        .and_then(|p| std::fs::read_to_string(p).ok())
        .map(|t| parse_public(&t))
        .unwrap_or_default()
}

fn parse_public(text: &str) -> PublicList {
    let mut list = PublicList::default();
    let mut in_lobby = false;
    for raw in text.lines() {
        let line = raw.split(';').next().unwrap_or("").trim();
        match line {
            "[list]" => {
                in_lobby = false;
                continue;
            }
            "[lobby]" => {
                list.lobbies.push(PublicLobby::default());
                in_lobby = true;
                continue;
            }
            _ => {}
        }
        let Some((k, v)) = line.split_once('=') else { continue };
        let (k, v) = (k.trim(), v.trim());
        if !in_lobby {
            match k {
                "state" => list.state = v.to_owned(),
                "updated" => list.updated = v.parse().unwrap_or(0),
                _ => {}
            }
            continue;
        }
        let Some(l) = list.lobbies.last_mut() else { continue };
        match k {
            "room" => l.room = v.to_owned(),
            "node" => l.node = v.to_owned(),
            "players" => l.players = v.parse().unwrap_or(0),
            "max" => l.max = v.parse().unwrap_or(0),
            "open" => l.open = v == "1",
            "name" => l.name = v.to_owned(),
            "class" => l.class = v.to_owned(),
            "region" => l.region = v.to_owned(),
            _ => {}
        }
    }
    list.lobbies.retain(|l| !l.room.is_empty() && !l.node.is_empty());
    list
}

/// LinkoArts: a server of the player's list (`mods\Multi\servers.ini`, written by LinkoArts
/// Launcher from Where to play?): its name, `host:port` and lobby code.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Server {
    pub(in crate::settings) name: String,
    pub(in crate::settings) address: String,
    pub(in crate::settings) code: String,
}

pub(in crate::settings) fn servers() -> Vec<Server> {
    manifest_path()
        .map(|p| p.with_file_name("Multi").join("servers.ini"))
        .and_then(|p| std::fs::read_to_string(p).ok())
        .map(|t| parse_servers(&t))
        .unwrap_or_default()
}

fn parse_servers(text: &str) -> Vec<Server> {
    let mut list: Vec<Server> = Vec::new();
    for raw in text.lines() {
        let line = raw.trim();
        if line == "[server]" {
            list.push(Server::default());
            continue;
        }
        let Some((k, v)) = line.split_once('=') else { continue };
        let Some(s) = list.last_mut() else { continue };
        let v = v.trim().to_owned();
        match k.trim() {
            "name" => s.name = v,
            "address" => s.address = v,
            "code" => s.code = v,
            _ => {}
        }
    }
    list.retain(|s| !s.address.is_empty() && s.code.chars().count() == 6);
    list
}

/// Tells the multiplayer to do `command` (`create_private`, `create_public`, `join_code`,
/// `join_room`, `leave`, `refresh`) with its `keys` (`mods\Multi\command.ini`, which the mod
/// reads within half a second, does once per id and deletes; the Lobby row shows what came
/// of it). The id it was given.
pub(in crate::settings) fn multi_command(command: &str, keys: &[(&str, &str)]) -> Result<u64, String> {
    let dir = manifest_path().ok_or("LinkoArts Launcher is not here")?.with_file_name("Multi");
    let id = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_millis() as u64);
    let mut text = format!("id = {id}\r\ncommand = {command}\r\n");
    for (k, v) in keys {
        text.push_str(&format!("{k} = {v}\r\n"));
    }
    // Whole or not at all: the mod may read at any moment.
    let tmp = dir.join("command.ini.tmp");
    std::fs::write(&tmp, text).map_err(|e| e.to_string())?;
    std::fs::rename(&tmp, dir.join("command.ini")).map_err(|e| e.to_string())?;
    Ok(id)
}

/// Asks the launcher to open MurCHAT's own picker of friends to invite (`pick = 1`).
pub(in crate::settings) fn invite_pick() -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("murchat-invite.ini");
    let mut text = std::fs::read_to_string(&path).unwrap_or_default();
    text.push_str("pick = 1\r\n");
    std::fs::write(path, text).map_err(|e| e.to_string())
}

/// Asks the launcher to invite friend `id` (`mods\murchat-invite.ini`, taken within two seconds).
pub(in crate::settings) fn invite(id: &str) -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("murchat-invite.ini");
    let mut text = std::fs::read_to_string(&path).unwrap_or_default();
    text.push_str(&format!("invite = {id}\r\n"));
    std::fs::write(path, text).map_err(|e| e.to_string())
}

/// Asks the launcher to ask `id` (a friend, or someone from a shared MurCHAT server) to let this
/// player into their open lobby; on yes the game moves there by itself.
pub(in crate::settings) fn ask_join(id: &str) -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("murchat-invite.ini");
    let mut text = std::fs::read_to_string(&path).unwrap_or_default();
    text.push_str(&format!("join = {id}\r\n"));
    std::fs::write(path, text).map_err(|e| e.to_string())
}

/// What became of asking to join, in the menu's language (empty: not asked).
pub(in crate::settings) fn join_state(f: &Friend) -> String {
    let ru = russian();
    let (state, why) = f.join.split_once(':').unwrap_or((f.join.as_str(), ""));
    match (state, why, ru) {
        ("", _, _) => String::new(),
        ("asking", _, true) => "просимся…".into(),
        ("asking", _, false) => "asking…".into(),
        ("granted", _, true) => "пустил - заходим".into(),
        ("granted", _, false) => "let in - joining".into(),
        ("denied", _, true) => "не пустил: лобби закрыто".into(),
        ("denied", _, false) => "said no: lobby closed".into(),
        ("expired", _, true) => "не ответил".into(),
        ("expired", _, false) => "no answer".into(),
        ("failed", "not_joinable", true) => "лобби закрыто".into(),
        ("failed", "not_joinable", false) => "lobby closed".into(),
        ("failed", "not_allowed", true) => "нельзя: не друзья и нет общего сервера".into(),
        ("failed", "not_allowed", false) => "not allowed".into(),
        ("failed", "rate_limited", true) => "слишком часто, подождите".into(),
        ("failed", "rate_limited", false) => "too often, wait".into(),
        (_, why, true) => format!("не вышло: {why}"),
        (_, why, false) => format!("did not work: {why}"),
    }
}

/// A friend's line in F10: what they are doing, or what became of the invite.
pub(in crate::settings) fn friend_state(f: &Friend) -> String {
    let joining = join_state(f);
    if !joining.is_empty() {
        return joining;
    }
    let ru = russian();
    let invite = f.invite.split(':').next().unwrap_or("");
    let text = match (invite, ru) {
        ("pending", true) => "позовём, когда будет лобби",
        ("pending", false) => "invited once the lobby is up",
        ("sent", true) => "приглашение отправлено",
        ("sent", false) => "invite sent",
        ("joining", true) => "подключается",
        ("joining", false) => "joining",
        ("declined", true) => "отказался",
        ("declined", false) => "said no",
        ("expired", true) => "приглашение истекло",
        ("expired", false) => "invite expired",
        ("failed", true) => "не отправлено",
        ("failed", false) => "not sent",
        _ if !f.via.is_empty() => {
            return if ru {
                format!("с сервера {} - в игре", f.via)
            } else {
                format!("from {} - playing", f.via)
            };
        }
        _ if f.open() => {
            return (if ru { "в игре, лобби открыто" } else { "playing, lobby open" }).to_owned();
        }
        _ => match (f.playing, f.status.as_str(), ru) {
            (true, _, true) => "играет в LinkoArts",
            (true, _, false) => "playing LinkoArts",
            (_, "online", true) => "в сети - позвать",
            (_, "online", false) => "online - invite",
            (_, "idle", true) => "отошёл - позвать",
            (_, "idle", false) => "away - invite",
            (_, "dnd", true) => "не беспокоить",
            (_, "dnd", false) => "do not disturb",
            (_, _, true) => "не в сети",
            (_, _, false) => "offline",
        },
    };
    text.to_owned()
}

pub(in crate::settings) fn mods() -> Vec<Mod> {
    manifest_path()
        .and_then(|p| std::fs::read_to_string(p).ok())
        .map(|text| parse(&text))
        .unwrap_or_default()
}

fn lines(mods: &[Mod]) -> Vec<Line> {
    let mut out = Vec::new();
    for (i, m) in mods.iter().enumerate() {
        out.push(Line::Mod(i));
        for j in 0..m.settings.len() {
            out.push(Line::Setting(i, j));
        }
    }
    if out.is_empty() {
        out.push(Line::Nothing);
    }
    out
}

/// `key`'s value in an ini text (`key=value`, spaces around either allowed; comments skipped).
fn ini_get(text: &str, key: &str) -> Option<String> {
    text.lines().find_map(|line| {
        let line = line.trim();
        if line.starts_with(['#', ';', '[']) {
            return None;
        }
        let (k, v) = line.split_once('=')?;
        (k.trim() == key).then(|| v.trim().to_owned())
    })
}

/// `text` with `key` set to `value`: its line changed in place, or one added at the end.
fn ini_set(text: &str, key: &str, value: &str) -> String {
    let mut done = false;
    let newline = if text.contains("\r\n") { "\r\n" } else { "\n" };
    let mut out: Vec<String> = text
        .lines()
        .map(|line| {
            let t = line.trim();
            let named = !t.starts_with(['#', ';', '['])
                && t.split_once('=').is_some_and(|(k, _)| k.trim() == key);
            if named && !done {
                done = true;
                format!("{key}={value}")
            } else {
                line.to_owned()
            }
        })
        .collect();
    if !done {
        out.push(format!("{key}={value}"));
    }
    let mut text = out.join(newline);
    text.push_str(newline);
    text
}

/// The index among its choices of what the setting's file says now.
pub(in crate::settings) fn current(s: &Setting) -> usize {
    let now = std::fs::read_to_string(&s.file)
        .ok()
        .and_then(|text| ini_get(&text, &s.key))
        .unwrap_or_else(|| s.default.clone());
    s.choices
        .iter()
        .position(|c| c.value.eq_ignore_ascii_case(&now))
        .or_else(|| {
            s.choices
                .iter()
                .position(|c| c.value.eq_ignore_ascii_case(&s.default))
        })
        .unwrap_or(0)
}

pub(in crate::settings) fn choice_text(c: &Choice) -> &str {
    if russian() { &c.ru } else { &c.en }
}

/// The index of the setting's default among its choices.
pub(in crate::settings) fn default_index(s: &Setting) -> usize {
    s.choices
        .iter()
        .position(|c| c.value.eq_ignore_ascii_case(&s.default))
        .unwrap_or(0)
}

pub(in crate::settings) fn write(s: &Setting, idx: usize) -> Result<(), String> {
    let Some(c) = s.choices.get(idx) else {
        return Err("no such choice".into());
    };
    let text = std::fs::read_to_string(&s.file).unwrap_or_default();
    if let Some(folder) = s.file.parent() {
        std::fs::create_dir_all(folder).map_err(|e| e.to_string())?;
    }
    std::fs::write(&s.file, ini_set(&text, &s.key, &c.value)).map_err(|e| e.to_string())
}

fn file_name(p: &Path) -> String {
    p.file_name()
        .unwrap_or_default()
        .to_string_lossy()
        .into_owned()
}

pub(super) fn act_on(s: &mut State, act: u32) {
    let mods = mods();
    let list = lines(&mods);
    let at = s.menu.cursor[TAB_MODS].min(list.len() - 1);
    let cur = list[at];
    s.menu.note = None;
    if let Some(e) = s.menu.edit {
        let Line::Setting(i, j) = cur else {
            s.menu.edit = None;
            return;
        };
        let setting = &mods[i].settings[j];
        let n = setting.choices.len().max(1);
        if act & (UP | LEFT) != 0 {
            s.menu.edit = Some((e + n - 1) % n);
        } else if act & (DOWN | RIGHT) != 0 {
            s.menu.edit = Some((e + 1) % n);
        } else if act & CONFIRM != 0 {
            s.menu.edit = None;
            let ru = russian();
            s.menu.note = Some(match write(setting, e) {
                Ok(()) => format!(
                    "{} -> {} ({}, {})",
                    pick_text(&setting.label),
                    choice_text(&setting.choices[e]),
                    file_name(&setting.file),
                    match (setting.now, ru) {
                        (true, true) => "сразу",
                        (true, false) => "at once",
                        (false, true) => "после перезапуска",
                        (false, false) => "at the next start",
                    }
                ),
                Err(error) => format!("{}: {error}", file_name(&setting.file)),
            });
        } else if act & BACK != 0 {
            s.menu.edit = None;
        }
        return;
    }
    if act & UP != 0 {
        s.menu.cursor[TAB_MODS] = (at + list.len() - 1) % list.len();
    } else if act & DOWN != 0 {
        s.menu.cursor[TAB_MODS] = (at + 1) % list.len();
    } else if act & (LEFT | PREV_PAGE) != 0 {
        s.menu.page = (TAB_MODS + PAGE_COUNT - 1) % PAGE_COUNT;
    } else if act & (RIGHT | NEXT_PAGE) != 0 {
        s.menu.page = (TAB_MODS + 1) % PAGE_COUNT;
    } else if act & CONFIRM != 0 {
        if let Line::Setting(i, j) = cur {
            s.menu.edit = Some(current(&mods[i].settings[j]));
        }
    } else if act & BACK != 0 {
        close(s);
        return;
    }
    keep_cursor_in_view(s);
}

pub(super) fn show(s: &State) {
    let mods = mods();
    let list = lines(&mods);
    let at = s.menu.cursor[TAB_MODS].min(list.len() - 1);
    let top = s.menu.top[TAB_MODS];
    let ru = russian();
    let mut rows = Vec::new();
    rows.push(title_row(TAB_MODS));
    rows.push(row(
        Band::Plain,
        vec![span(
            1,
            if ru {
                "Моды, включённые в LinkoArts Launcher, по порядку: их клавиши и настройки."
            } else {
                "The mods switched on in LinkoArts Launcher, in order: their keys and settings."
            },
            Tone::Dim,
        )],
    ));
    rows.push(rule());
    for slot in 0..VISIBLE {
        let Some(&line) = list.get(top + slot) else {
            rows.push(row(Band::Plain, Vec::new()));
            continue;
        };
        let selected = top + slot == at;
        let mut spans = Vec::new();
        match line {
            Line::Nothing => spans.push(span(
                LABEL_AT,
                if ru {
                    "Нет модов: включите их во вкладке «Моды» лаунчера."
                } else {
                    "No mods: switch them on on the launcher's Mods page."
                },
                Tone::Dim,
            )),
            Line::Mod(i) => {
                spans.push(span(LABEL_AT, mods[i].name.clone(), Tone::Heading));
                spans.push(span(
                    VALUE_AT,
                    if ru { "включён" } else { "on" },
                    Tone::Value,
                ));
            }
            Line::Setting(i, j) => {
                let setting = &mods[i].settings[j];
                spans.push(span(
                    LABEL_AT + 2,
                    pick_text(&setting.label).to_owned(),
                    if selected { Tone::Heading } else { Tone::Text },
                ));
                let value = match s.menu.edit.filter(|_| selected) {
                    Some(e) => format!(
                        "< {} >",
                        setting.choices.get(e).map(choice_text).unwrap_or("")
                    ),
                    None => setting
                        .choices
                        .get(current(setting))
                        .map(choice_text)
                        .unwrap_or("")
                        .to_owned(),
                };
                spans.push(span(VALUE_AT, value, Tone::Value));
                let (when, tone) = match (setting.now, ru) {
                    (true, true) => ("сразу", Tone::Now),
                    (true, false) => ("now", Tone::Now),
                    (false, true) => ("перезапуск", Tone::Later),
                    (false, false) => ("restart", Tone::Later),
                };
                spans.push(span(WHEN_AT, when, tone));
            }
        }
        rows.push(row(
            if selected {
                Band::Selected
            } else {
                Band::Plain
            },
            spans,
        ));
    }
    rows.push(rule());
    let about = match list[at] {
        Line::Mod(i) => pick_text(&mods[i].keys).to_owned(),
        Line::Setting(i, j) => pick_text(&mods[i].settings[j].about).to_owned(),
        Line::Nothing => String::new(),
    };
    let mut about = wrap(&about, (COLUMNS - 2) as usize);
    about.resize(ABOUT_ROWS + EFFECT_ROWS, String::new());
    for line in about.into_iter().take(ABOUT_ROWS + EFFECT_ROWS) {
        rows.push(row(Band::Plain, vec![span(1, line, Tone::Text)]));
    }
    let status = s.menu.note.clone().unwrap_or_default();
    rows.push(row(Band::Plain, vec![span(1, status, Tone::Later)]));
    rows.push(rule());
    let hints = match (s.menu.edit.is_some(), ru) {
        (true, true) => "Влево/Вправо выбор   A/Enter задать   B/Esc отмена",
        (true, false) => "Left/Right choose   A/Enter set   B/Esc cancel",
        (false, true) => "Вверх/Вниз   Влево/Вправо вкладка   Enter изменить   Esc закрыть",
        (false, false) => "Up/Down move  Left/Right tab  Enter edit  Esc close  F10 hide",
    };
    rows.push(row(Band::Plain, vec![span(1, hints, Tone::Dim)]));
    overlay::show(Panel {
        columns: COLUMNS,
        rows,
    });
}

#[cfg(test)]
mod tests {

    #[test]
    fn the_launchers_server_list_reads_and_drops_entries_without_an_address_or_code() {
        let text = "[server]\nname = Home\naddress = 95.12.34.56:7790\ncode = LINKO1\n[server]\nname = bad\naddress = 1.2.3.4:7790\ncode = X\n[server]\nname = none\n";
        let list = parse_servers(text);
        assert_eq!(list.len(), 1);
        assert_eq!(list[0].name, "Home");
        assert_eq!(list[0].address, "95.12.34.56:7790");
    }


    #[test]
    fn the_public_list_is_read_with_its_lobbies() {
        let l = parse_public(
            "[list]\nstate = ok\nupdated = 1733850000\n[lobby]\nroom = public::abc ; full id\nnode = rs-eu-fr-one\nplayers = 3\nmax = 8\nopen = 1\nname = Vice City\nclass = crack\nregion = eu-fr\n[lobby]\nroom = public::x\n",
        );
        assert_eq!(l.state, "ok");
        assert_eq!(l.updated, 1_733_850_000);
        assert_eq!(l.lobbies.len(), 1, "a lobby with no node is left out");
        let a = &l.lobbies[0];
        assert_eq!((a.room.as_str(), a.node.as_str(), a.players, a.max, a.open, a.name.as_str()), ("public::abc", "rs-eu-fr-one", 3, 8, true, "Vice City"));
        assert_eq!(parse_public(""), PublicList::default());
    }

    use super::*;

    const MANIFEST: &str = "# LinkoArts Launcher\r\n[mod]\r\nid = kerosene\r\nname = Kerosene\r\nkeys.ru = F5 - меню\r\nkeys.en = F5: the menu\r\n[mod]\r\nname = Kerosene Multi\r\n[setting]\r\nfile = C:\\g\\mods\\Multi\\settings.ini\r\nkey = enabled\r\nlabel.ru = Онлайн\r\nlabel.en = Online\r\nwhen = now\r\ndefault = 0\r\nchoices = 0:выкл:off|1:вкл:on\r\n[setting]\r\nkey = broken\r\n";

    #[test]
    fn the_manifest_lists_the_mods_in_order_with_their_settings() {
        let mods = parse(MANIFEST);
        assert_eq!(mods.len(), 2);
        assert_eq!(mods[0].name, "Kerosene");
        assert_eq!(mods[0].keys[1], "F5: the menu");
        assert!(mods[0].settings.is_empty());
        // The second setting has no file or choices: left out.
        assert_eq!(mods[1].settings.len(), 1);
        let s = &mods[1].settings[0];
        assert_eq!(s.key, "enabled");
        assert!(s.now);
        assert_eq!(
            s.choices[1],
            Choice {
                value: "1".into(),
                ru: "вкл".into(),
                en: "on".into()
            }
        );
        assert_eq!(
            lines(&mods),
            [Line::Mod(0), Line::Mod(1), Line::Setting(1, 0)]
        );
        assert_eq!(lines(&[]), [Line::Nothing]);
    }

    #[test]
    fn the_lobby_and_its_players_are_read() {
        let lobby = parse_lobby(
            "state=connected\nrole=host\ncode=ABC123\nplayers=3\nme=Linko\n[player]\nname=Ann\nstate=playing\n[player]\nname=Bob\nstate=lost\n",
        );
        assert_eq!(lobby.state, "connected");
        assert_eq!(lobby.code, "ABC123");
        assert_eq!(lobby.me, "Linko");
        assert_eq!(lobby.members.len(), 2);
        assert_eq!(lobby.members[1].state, "lost");
    }

    #[test]
    fn the_launchers_friends_file_is_read() {
        let (friends, lobby) = parse_friends(
            "# LinkoArts Launcher\r\nme = Linko\r\nlobby = code:ABC123\r\n[friend]\r\nid = 7\r\nname = Кира\r\nstatus = online\r\nplaying = 1\r\ninvite = sent\r\n[friend]\r\nname = no id\r\n",
        );
        assert_eq!(lobby, "code:ABC123");
        assert_eq!(friends.len(), 1);
        assert_eq!(friends[0].name, "Кира");
        assert!(friends[0].playing);
        assert_eq!(friends[0].invite, "sent");
        assert!(!friends[0].open());
        // Someone from a shared server, playing with an open lobby, asked to let us in.
        let (friends, _) = parse_friends(
            "[friend]\r\nid = 9\r\nname = Bob\r\nstatus = online\r\nplaying = 0\r\njoinable = 1\r\nvia = Cats\r\ninvite = \r\njoin = failed:not_joinable\r\n",
        );
        assert!(friends[0].open());
        assert_eq!(friends[0].via, "Cats");
        assert_eq!(friends[0].join, "failed:not_joinable");
        assert!(!join_state(&friends[0]).is_empty());
        assert_eq!(friend_state(&friends[0]), join_state(&friends[0]));
    }

    #[test]
    fn a_setting_is_changed_in_its_line_or_added() {
        let text = "# Kerosene Multi\r\nenabled=0\r\nname = Ann\r\n";
        assert_eq!(ini_get(text, "name").as_deref(), Some("Ann"));
        let changed = ini_set(text, "enabled", "1");
        assert_eq!(changed, "# Kerosene Multi\r\nenabled=1\r\nname = Ann\r\n");
        let added = ini_set("a=1\n", "hud_key", "f3");
        assert_eq!(added, "a=1\nhud_key=f3\n");
    }
}
