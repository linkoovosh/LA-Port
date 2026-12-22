//! LinkoArts Online's own server on this PC: the player who hosts turns it on from the Mods page,
//! and it runs inside the launcher (no game needed) until turned off or the launcher closes. Up
//! to 30 players join it by this PC's address and the lobby code (`crate::lobby_server`).
use serde_json::{json, Value};
use std::sync::{Arc, Mutex};

static RUNNING: Mutex<Option<(crate::lobby_server::net::Running, String)>> = Mutex::new(None);
static LOG: Mutex<Vec<String>> = Mutex::new(Vec::new());

/// The port players reach the server on, unless the host picks another.
pub(crate) const PORT: u16 = 7790;

fn note(line: &str) {
    let mut log = LOG.lock().unwrap();
    log.push(line.to_string());
    let n = log.len();
    if n > 40 {
        log.drain(..n - 40);
    }
}

/// Starts the server with the lobby `code` on `port`, or stops it.
pub(crate) fn set(on: bool, code: &str, port: u16) -> Result<(), String> {
    let mut running = RUNNING.lock().unwrap();
    if let Some((server, _)) = running.take() {
        server.stop();
        note("server: stopped");
    }
    if !on {
        return Ok(());
    }
    let code = code.trim().to_ascii_uppercase();
    if code.len() != 6 || !code.bytes().all(|b| b.is_ascii_alphanumeric()) {
        return Err(msg_str!("A lobby code is 6 letters and digits.").into());
    }
    let settings = crate::lobby_server::net::Settings {
        port: if port == 0 { PORT } else { port },
        code: code.clone(),
        // Like a big server: the players come in on the host's release of the online mod or a
        // newer one (the launcher brings it up to date at each Play).
        min_release: super::mods::multi_release(),
        ..Default::default()
    };
    let log: Arc<dyn Fn(&str) + Send + Sync> = Arc::new(note);
    let server = crate::lobby_server::net::start(settings, log)
        .map_err(|why| msg!("The server could not start: {why}", why = why))?;
    *running = Some((server, code));
    Ok(())
}

/// This PC's addresses on its own network, for the players at home and for the router's port
/// forwarding.
fn local_addresses() -> Vec<String> {
    // The address a connection out would leave by: no packet is sent.
    std::net::UdpSocket::bind("0.0.0.0:0")
        .and_then(|s| {
            s.connect("192.0.2.1:9")?;
            s.local_addr()
        })
        .map(|a| vec![a.ip().to_string()])
        .unwrap_or_default()
}

/// The Mods page's host panel: whether the server runs, its port, code and players.
pub(crate) fn view() -> Value {
    let running = RUNNING.lock().unwrap();
    let log = LOG
        .lock()
        .unwrap()
        .iter()
        .rev()
        .take(6)
        .cloned()
        .collect::<Vec<_>>();
    match running.as_ref() {
        Some((server, code)) => json!({
            "running": true,
            "port": server.port(),
            "code": code,
            "players": server.players(),
            "max": 30,
            "local": local_addresses(),
            "log": log,
        }),
        None => {
            json!({ "running": false, "port": PORT, "code": null, "players": 0, "max": 30, "local": local_addresses(), "log": log })
        }
    }
}

// ---------------------------------------------------------------------------------------------
// The servers a player picks from at Play when online is on.

/// A server the player keeps in their list: a name, its `host:port` and its lobby code.
#[derive(Clone, Debug, serde::Serialize, serde::Deserialize, PartialEq)]
pub(crate) struct Saved {
    pub name: String,
    pub address: String,
    pub code: String,
}

fn saved_file() -> std::path::PathBuf {
    super::workspace().join("online-servers.json")
}

fn saved() -> Vec<Saved> {
    std::fs::read_to_string(saved_file())
        .ok()
        .and_then(|t| serde_json::from_str(&t).ok())
        .unwrap_or_default()
}

fn save(list: &[Saved]) -> Result<(), String> {
    if let Some(dir) = saved_file().parent() {
        std::fs::create_dir_all(dir).map_err(|e| e.to_string())?;
    }
    std::fs::write(
        saved_file(),
        serde_json::to_string_pretty(list).unwrap_or_default(),
    )
    .map_err(|e| e.to_string())?;
    super::mods::write_servers(&servers_ini(
        super::accounts::mods_allowed_for_run().is_some(),
    ));
    Ok(())
}

/// The list as F10's Online tab reads it (`mods\Multi\servers.ini`): one `[server]` each.
/// LinkoArts' own server, on MurCHAT's: always in the list, first, not removable.
pub(crate) const OFFICIAL_NAME: &str = "LinkoArts · MurCHAT";
pub(crate) const OFFICIAL_ADDRESS: &str = "https://linkoarst-murchat.ru/linkoarts/online";
pub(crate) const OFFICIAL_CODE: &str = "ONLINE";

fn official() -> Saved {
    Saved {
        name: OFFICIAL_NAME.into(),
        address: OFFICIAL_ADDRESS.into(),
        code: OFFICIAL_CODE.into(),
    }
}

/// LinkoArts' RP server, on MurCHAT's too (the owner's decision of 14 Dec 2026: role play is a
/// server of its own, with its own saves, pack and lobby): always in the list, after the official
/// one, not removable. Its address and lobby code are `<workspace>\rp-server.json`
/// (`{"address": ..., "code": ...}`) once MurCHAT gives them, else the placeholder below.
pub(crate) const RP_NAME: &str = "LinkoArts RP";
pub(crate) const RP_ADDRESS: &str = "https://linkoarst-murchat.ru/linkoarts/rp";
const RP_CODE: &str = "ONLINE";

fn rp_file() -> std::path::PathBuf {
    super::workspace().join("rp-server.json")
}

/// The RP server's address and lobby code from `text` (the file), each falling back to the
/// placeholder when missing or not one.
fn rp_of(text: Option<&str>) -> (String, String) {
    let v: Value = text
        .and_then(|t| serde_json::from_str(t).ok())
        .unwrap_or(Value::Null);
    let address = v["address"]
        .as_str()
        .and_then(super::mods::server_address)
        .filter(|a| a != OFFICIAL_ADDRESS)
        .unwrap_or_else(|| RP_ADDRESS.to_owned());
    let code = v["code"]
        .as_str()
        .map(|c| c.trim().to_ascii_uppercase())
        .filter(|c| c.len() == 6 && c.bytes().all(|b| b.is_ascii_alphanumeric()))
        .unwrap_or_else(|| RP_CODE.to_owned());
    (address, code)
}

/// The RP server as the list has it.
fn rp() -> Saved {
    let (address, code) = rp_of(std::fs::read_to_string(rp_file()).ok().as_deref());
    Saved {
        name: RP_NAME.into(),
        address,
        code,
    }
}

/// The RP server's address.
pub(crate) fn rp_address() -> String {
    rp().address
}

/// The RP server's lobby code.
pub(crate) fn rp_code() -> String {
    rp().code
}

/// Whether `address` is the RP server (as [`super::mods::same_server`] compares them).
pub(crate) fn is_rp(address: &str) -> bool {
    super::mods::same_server(address, &rp_address())
}

/// Whether `address` is one of LinkoArts' own servers (the official one or the RP one): never in
/// the player's own list.
fn is_ours(address: &str, rp: &str) -> bool {
    super::mods::same_server(address, OFFICIAL_ADDRESS) || super::mods::same_server(address, rp)
}

/// F10's list. Our servers (the official one and the RP one) are in it only when the start is on
/// one of them (`ours`): the online mod joins a server from F10 while the game runs (14 Dec 2026:
/// a player started elsewhere with VISE's menu loaded, picked the official server in F10, and was
/// turned away every minute). From another start the way to them is «Where to play?», where the
/// launcher makes the start fit them.
pub(crate) fn servers_ini(ours: bool) -> String {
    let mut text = String::from("; LinkoArts Launcher's server list, for F10's Online tab\r\n");
    let rp = rp();
    let others = saved()
        .into_iter()
        .filter(|s| !is_ours(&s.address, &rp.address));
    let mine = if ours {
        vec![official(), rp.clone()]
    } else {
        Vec::new()
    };
    for s in mine.into_iter().chain(others) {
        let name: String = s.name.chars().filter(|c| !c.is_control()).collect();
        text.push_str(&format!(
            "[server]\r\nname = {name}\r\naddress = {}\r\ncode = {}\r\n",
            s.address, s.code
        ));
    }
    text
}

/// Adds (or renames) a server in the player's list.
pub(crate) fn add(name: &str, address: &str, code: &str) -> Result<(), String> {
    let address = super::mods::server_address(address).ok_or(msg_str!(
        "A server address is like 95.12.34.56 or 95.12.34.56:7790."
    ))?;
    let code = code.trim().to_ascii_uppercase();
    if !code.is_empty() && (code.len() != 6 || !code.bytes().all(|b| b.is_ascii_alphanumeric())) {
        return Err(msg_str!("A lobby code is 6 letters and digits.").into());
    }
    let name: String = name.trim().chars().take(40).collect();
    let name = if name.is_empty() {
        address.clone()
    } else {
        name
    };
    let mut list = saved();
    list.retain(|s| s.address != address);
    list.push(Saved {
        name,
        address,
        code,
    });
    save(&list)
}

pub(crate) fn remove(address: &str) -> Result<(), String> {
    let mut list = saved();
    list.retain(|s| s.address != address);
    save(&list)
}

/// Players and the most a server takes, as its `/status` says; none when it does not answer.
pub(crate) fn status_of(address: &str) -> Option<(u64, u64)> {
    let agent = ureq::AgentBuilder::new()
        .timeout_connect(std::time::Duration::from_millis(1500))
        .timeout_read(std::time::Duration::from_millis(1500))
        .build();
    let body: Value = agent
        .get(&format!("{}/status", super::mods::server_base(address)))
        .call()
        .ok()?
        .into_json()
        .ok()?;
    Some((body.get("players")?.as_u64()?, body.get("max")?.as_u64()?))
}

/// The list at Play: this PC's own server when it runs, then the player's; each with whether it
/// answers and who is on it. Asked in parallel, a second and a half at most.
pub(crate) fn servers() -> Value {
    let mut list: Vec<(Saved, bool)> = Vec::new();
    if let Some((server, code)) = RUNNING.lock().unwrap().as_ref() {
        list.push((
            Saved {
                name: "This PC".into(),
                address: format!("127.0.0.1:{}", server.port()),
                code: code.clone(),
            },
            true,
        ));
    }
    let rp = rp();
    let rp_address = rp.address.clone();
    list.push((official(), false));
    list.push((rp, false));
    list.extend(
        saved()
            .into_iter()
            .filter(|s| !is_ours(&s.address, &rp_address))
            .map(|s| (s, false)),
    );
    let handles: Vec<_> = list
        .into_iter()
        .map(|(s, own)| std::thread::spawn(move || (status_of(&s.address), s, own)))
        .collect();
    let rows: Vec<Value> = handles
        .into_iter()
        .filter_map(|h| h.join().ok())
        .map(|(status, s, own)| {
            json!({
                "name": s.name,
                "address": s.address,
                "code": s.code,
                "own": own,
                "official": s.address == OFFICIAL_ADDRESS,
                "rp": s.address == rp_address,
                "online": status.is_some(),
                "players": status.map(|s| s.0),
                "max": status.map(|s| s.1),
                // Who the player is signed in as there, and the Mur-token balance.
                "account": if own { Value::Null } else { super::accounts::summary(&s.address) },
            })
        })
        .collect();
    json!({ "servers": rows })
}

#[cfg(test)]
mod rp_tests {
    use super::*;

    #[test]
    fn the_rp_server_is_the_placeholder_until_its_file_names_one() {
        assert_eq!(rp_of(None), (RP_ADDRESS.to_owned(), RP_CODE.to_owned()));
        assert_eq!(
            rp_of(Some("not json")),
            (RP_ADDRESS.to_owned(), RP_CODE.to_owned())
        );
        assert_eq!(
            rp_of(Some(
                r#"{"address": "https://linkoarst-murchat.ru/linkoarts/rp1/", "code": "rplink"}"#
            )),
            (
                "https://linkoarst-murchat.ru/linkoarts/rp1".to_owned(),
                "RPLINK".to_owned()
            )
        );
        assert_eq!(
            rp_of(Some(r#"{"address": "95.12.34.56:7795"}"#)),
            ("95.12.34.56:7795".to_owned(), RP_CODE.to_owned())
        );
        // Not an address, the official server's, or a code that is not one: the placeholder.
        for text in [
            r#"{"address": "not an address!", "code": "ABC"}"#,
            &format!(r#"{{"address": "{OFFICIAL_ADDRESS}"}}"#),
        ] {
            assert_eq!(
                rp_of(Some(text)),
                (RP_ADDRESS.to_owned(), RP_CODE.to_owned()),
                "{text}"
            );
        }
    }

    #[test]
    fn our_two_servers_are_never_the_players_own() {
        assert!(is_ours(OFFICIAL_ADDRESS, RP_ADDRESS));
        assert!(is_ours(RP_ADDRESS, RP_ADDRESS));
        assert!(!is_ours("95.12.34.56:7790", RP_ADDRESS));
        let ini = servers_ini(true);
        let official = ini.find(OFFICIAL_ADDRESS).unwrap();
        let rp = ini.find(&format!("address = {}", rp_address())).unwrap();
        assert!(official < rp, "{ini}");
        // From a start that is not on our servers F10 does not list them: joining them while
        // the game runs would bring every mod of that start.
        let elsewhere = servers_ini(false);
        assert!(!elsewhere.contains(OFFICIAL_ADDRESS), "{elsewhere}");
        assert!(!elsewhere.contains(&rp_address()), "{elsewhere}");
        // Our servers are known however their address is written.
        for written in [
            "https://linkoarst-murchat.ru/linkoarts/online/",
            "HTTPS://LinkoArst-MurCHAT.ru/linkoarts/online",
            "wss://linkoarst-murchat.ru/linkoarts/online/ws",
            "https://linkoarst-murchat.ru/linkoarts/online/nodes.json",
        ] {
            assert!(is_ours(written, RP_ADDRESS), "{written}");
        }
        assert!(is_ours(
            "wss://linkoarst-murchat.ru/linkoarts/rp/ws",
            RP_ADDRESS
        ));
        assert!(!is_ours(
            "https://linkoarst-murchat.ru/linkoarts/online2",
            RP_ADDRESS
        ));
    }
}
