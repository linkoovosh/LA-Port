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
    super::mods::write_servers(&servers_ini());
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

pub(crate) fn servers_ini() -> String {
    let mut text = String::from("; LinkoArts Launcher's server list, for F10's Online tab\r\n");
    let others = saved()
        .into_iter()
        .filter(|s| s.address != OFFICIAL_ADDRESS);
    for s in std::iter::once(official()).chain(others) {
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
    list.push((official(), false));
    list.extend(
        saved()
            .into_iter()
            .filter(|s| s.address != OFFICIAL_ADDRESS)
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
