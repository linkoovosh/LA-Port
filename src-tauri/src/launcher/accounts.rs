//! Accounts on LinkoArts Online's servers, as `LinkoArts-Online-план.md` agrees them («Протокол»,
//! «Валюта онлайна» and MurCHAT's corrections in «Вопросы к протоколу»).
//!
//! Two ways in, like a big RP server's launcher:
//! - **MurCHAT** (LinkoArts' own servers only: the official one and the RP one): at Play the
//!   launcher asks the MurCHAT app on this PC for a one-time game token for that server
//!   (`linkoarts.game_token { server: "official" }`, or `"rp"`: one server's token is not taken
//!   by the other) and writes it into the online mod's `Multi\settings.ini` as `mur_token=`, with
//!   `mur_token_server=` the server it is for; the mod signs in with it. It is cleared when the
//!   game closes, or when it would have run out.
//! - **A name and a password**, for players without MurCHAT: the launcher itself says
//!   `register` / `login` to the server, over the WebSocket the online mod dials (`nodes_url` →
//!   its node → `/ws`), and keeps the 30-day `token` the server answers with, per server. The
//!   password is never kept or logged. At Play the token goes into the mod's settings as `token=`
//!   (with `token_server=`, the server it is for).
//!
//! The tokens are kept in `online-accounts.bin` beside the player's server list, sealed with
//! Windows' DPAPI for this Windows user only (as the MurCHAT key is).
//!
//! The window is shown, per server: who the player is signed in as, the Mur-token balance
//! (`auth_ok` / `profile`), the server's `welcome` (its message of the day and rules), and
//! «Sign out», which forgets the token.

use serde::{Deserialize, Serialize};
use serde_json::{json, Value};
use std::collections::BTreeMap;
use std::io::{Read, Write};
use std::path::{Path, PathBuf};
use std::sync::Mutex;
use std::time::Duration;

/// The RP server's name in MurCHAT's game tokens.
pub(crate) const RP_SERVER: &str = "rp";

/// The official server's name in MurCHAT's game tokens.
pub(crate) const OFFICIAL_SERVER: &str = "official";

// ---------------------------------------------------------------------------------------------
// The store.

/// What the launcher knows of one server: the account signed in there (if any) and the server's
/// own greeting, as last seen.
#[derive(Clone, Default, Serialize, Deserialize, PartialEq)]
pub(crate) struct Entry {
    /// The account's name on the server (empty: not signed in).
    #[serde(default)]
    pub name: String,
    #[serde(default)]
    pub account: Option<u64>,
    /// `player` or `admin`.
    #[serde(default)]
    pub role: String,
    /// The 30-day token `auth_ok` gave (empty: none).
    #[serde(default)]
    pub token: String,
    /// How the account came: `password` (this launcher's form) or `game` (the mod signed in,
    /// with MurCHAT's token or its own; the launcher only saw it in the mod's status).
    #[serde(default)]
    pub via: String,
    #[serde(default)]
    pub mur_tokens: Option<i64>,
    #[serde(default)]
    pub money: Option<i64>,
    /// The server's `welcome`: its name, message of the day, rules and whether it keeps
    /// accounts (`off`, `optional`, `required`; empty: not known yet).
    #[serde(default)]
    pub server: String,
    #[serde(default)]
    pub motd: String,
    #[serde(default)]
    pub rules: Vec<String>,
    #[serde(default)]
    pub accounts: String,
    /// What the server sells for Mur tokens (`welcome.shop`, MurCHAT's catalogue and prices).
    #[serde(default)]
    pub shop: Vec<ShopItem>,
    /// The oldest of LinkoArts' releases of the online mod the server lets in
    /// (`welcome.min_release`; 0: any, or not said).
    #[serde(default)]
    pub min_release: u32,
    /// The mods the server lets in (`welcome.mods_allowed`: the launcher's mod ids, names or
    /// file names); none: not said, the launcher's default for our servers.
    #[serde(default)]
    pub mods_allowed: Option<Vec<String>>,
    /// The server's RP pack (`welcome.pack`), made ready before a start there (rp_pack.rs).
    #[serde(default)]
    pub pack: Option<super::rp_pack::Pack>,
}

/// One thing a server sells: its id in MurCHAT's catalogue, its name there and its price.
#[derive(Clone, Debug, Default, Serialize, Deserialize, PartialEq)]
pub(crate) struct ShopItem {
    pub id: String,
    pub title: String,
    pub price: u32,
}

/// `welcome.shop` as kept: ids as MurCHAT's catalogue writes them (`[a-z0-9_]{2,40}`), prices
/// 1 to 1000 (its range), at most 50; anything else is left out.
fn shop_of(shop: &Value) -> Vec<ShopItem> {
    shop.as_array()
        .into_iter()
        .flatten()
        .filter_map(|item| {
            let id = item["id"].as_str()?;
            let id_ok = (2..=40).contains(&id.len())
                && id
                    .bytes()
                    .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b == b'_');
            let price = item["price"].as_u64().filter(|p| (1..=1000).contains(p))?;
            id_ok.then(|| ShopItem {
                id: id.to_owned(),
                title: one_line(item["title"].as_str().unwrap_or_default(), 60),
                price: price as u32,
            })
        })
        .take(50)
        .collect()
}

impl std::fmt::Debug for Entry {
    // (Never the token.)
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.debug_struct("Entry")
            .field("name", &self.name)
            .field("account", &self.account)
            .field("role", &self.role)
            .field("token", &(!self.token.is_empty()).then_some("<kept>"))
            .field("via", &self.via)
            .field("mur_tokens", &self.mur_tokens)
            .field("money", &self.money)
            .field("server", &self.server)
            .field("accounts", &self.accounts)
            .finish()
    }
}

impl Entry {
    pub(crate) fn signed_in(&self) -> bool {
        !self.name.is_empty()
    }

    /// A `profile` (or the one in `auth_ok`): only the keys it has change.
    fn take_profile(&mut self, profile: &Value) {
        if !profile.is_object() {
            return;
        }
        if let Some(money) = profile.get("money") {
            self.money = money.as_i64();
        }
        if let Some(tokens) = profile.get("mur_tokens") {
            self.mur_tokens = tokens.as_i64();
        }
    }

    fn take_welcome(&mut self, welcome: &Value) {
        self.server = one_line(welcome["server"].as_str().unwrap_or_default(), 60);
        self.motd = welcome["motd"]
            .as_str()
            .unwrap_or_default()
            .chars()
            .filter(|c| *c == '\n' || !c.is_control())
            .take(1000)
            .collect();
        self.rules = welcome["rules"]
            .as_array()
            .into_iter()
            .flatten()
            .filter_map(Value::as_str)
            .map(|r| one_line(r, 300))
            .filter(|r| !r.is_empty())
            .take(30)
            .collect();
        self.accounts = match welcome["accounts"].as_str() {
            Some(a @ ("optional" | "required")) => a.to_owned(),
            _ => "off".to_owned(),
        };
        self.shop = shop_of(&welcome["shop"]);
        self.min_release = welcome["min_release"]
            .as_u64()
            .map_or(0, |n| n.min(u64::from(u32::MAX)) as u32);
        self.mods_allowed = mods_allowed_of(&welcome["mods_allowed"]);
        self.pack = super::rp_pack::pack_of(&welcome["pack"]);
    }

    fn sign_out(&mut self) {
        self.name.clear();
        self.account = None;
        self.role.clear();
        self.token.clear();
        self.via.clear();
        self.mur_tokens = None;
        self.money = None;
    }
}

/// Every server's [`Entry`], by its address (as [`super::mods::server_address`] writes it).
#[derive(Clone, Debug, Default, Serialize, Deserialize, PartialEq)]
pub(crate) struct Store {
    #[serde(default)]
    servers: BTreeMap<String, Entry>,
}

/// A token as servers give them: one word of printable ASCII, not too long.
fn valid_token(token: &str) -> bool {
    !token.is_empty() && token.len() <= 512 && token.bytes().all(|b| b.is_ascii_graphic())
}

/// `text` on one line, without control characters, at most `max` characters.
fn one_line(text: &str, max: usize) -> String {
    text.chars()
        .map(|c| if c.is_control() { ' ' } else { c })
        .take(max)
        .collect::<String>()
        .trim()
        .to_owned()
}

impl Store {
    pub(crate) fn get(&self, address: &str) -> Option<&Entry> {
        self.servers.get(address)
    }

    fn entry(&mut self, address: &str) -> &mut Entry {
        self.servers.entry(address.to_owned()).or_default()
    }

    /// The 30-day token kept for `address`, if any.
    pub(crate) fn token(&self, address: &str) -> Option<&str> {
        self.get(address)
            .map(|e| e.token.as_str())
            .filter(|t| !t.is_empty())
    }

    /// `auth_ok` from `address`: the account and its token are kept.
    pub(crate) fn take_auth(&mut self, address: &str, auth: &Value) -> Result<(), String> {
        let token = auth["token"].as_str().unwrap_or_default();
        if !valid_token(token) {
            return Err("the server's answer has no token".into());
        }
        let name = one_line(auth["name"].as_str().unwrap_or_default(), 40);
        if name.is_empty() {
            return Err("the server's answer has no name".into());
        }
        let e = self.entry(address);
        e.name = name;
        e.account = auth["account"].as_u64();
        e.role = match auth["role"].as_str() {
            Some("admin") => "admin".into(),
            _ => "player".into(),
        };
        e.token = token.to_owned();
        e.via = "password".into();
        e.take_profile(&auth["profile"]);
        Ok(())
    }

    pub(crate) fn take_profile(&mut self, address: &str, profile: &Value) {
        self.entry(address).take_profile(profile);
    }

    pub(crate) fn take_welcome(&mut self, address: &str, welcome: &Value) {
        self.entry(address).take_welcome(welcome);
    }

    /// What the online mod says in its status (its `[account]` lines) while it plays on
    /// `address`: who it signed in as (with MurCHAT's token or the kept one), the money and the
    /// Mur tokens, and the server's greeting. The kept token is not touched.
    pub(crate) fn take_status(&mut self, address: &str, status: &BTreeMap<String, String>) {
        let get = |k: &str| status.get(k).map(String::as_str).unwrap_or_default();
        let e = self.entry(address);
        if !get("server").is_empty() {
            e.server = one_line(get("server"), 60);
        }
        if !get("motd").is_empty() {
            e.motd = one_line(get("motd"), 1000);
        }
        if let a @ ("off" | "optional" | "required") = get("accounts") {
            e.accounts = a.to_owned();
        }
        let name = one_line(get("signed_in"), 40);
        if name.is_empty() {
            return;
        }
        if e.name != name {
            e.account = None;
            // Another account than the kept token's: that token is not this one's.
            if !e.token.is_empty() {
                e.token.clear();
            }
            e.via = "game".into();
        } else if e.via.is_empty() {
            e.via = "game".into();
        }
        e.name = name;
        e.role = match get("account_role") {
            "admin" => "admin".into(),
            _ => "player".into(),
        };
        e.money = get("money").parse().ok();
        e.mur_tokens = get("mur_tokens").parse().ok();
    }

    /// The 30-day token the online mod wrote into its settings after it signed in itself
    /// (`token=`, `token_server=`; with MurCHAT's one-time token too): kept as `address`'s, for
    /// the account `name` (the mod's status), or the one already kept there. A token for another
    /// server than `token_server` names, or for nobody known, is not taken. Whether it was.
    pub(crate) fn take_mod_token(
        &mut self,
        address: &str,
        token: &str,
        token_server: &str,
        name: Option<&str>,
    ) -> bool {
        let token = token.trim();
        if !valid_token(token)
            || super::mods::server_address(token_server).as_deref() != Some(address)
            || self.token(address) == Some(token)
        {
            return false;
        }
        let e = self.entry(address);
        let name = name.map(|n| one_line(n, 40)).filter(|n| !n.is_empty());
        match name {
            Some(n) if n != e.name => {
                e.name = n;
                e.account = None;
                e.via = "game".into();
            }
            Some(_) => {}
            None if e.signed_in() => {}
            None => return false,
        }
        if e.via.is_empty() {
            e.via = "game".into();
        }
        e.token = token.to_owned();
        true
    }

    /// «Sign out»: the account and its token are forgotten; the server's greeting stays.
    pub(crate) fn sign_out(&mut self, address: &str) {
        if let Some(e) = self.servers.get_mut(address) {
            e.sign_out();
        }
    }

    fn to_bytes(&self) -> Vec<u8> {
        serde_json::to_vec(self).unwrap_or_default()
    }

    fn from_bytes(bytes: &[u8]) -> Store {
        serde_json::from_slice(bytes).unwrap_or_default()
    }
}

fn store_file() -> PathBuf {
    if cfg!(test) {
        return std::env::temp_dir().join(format!(
            "linkoarts-accounts-test-{}.bin",
            std::process::id()
        ));
    }
    super::workspace().join("online-accounts.bin")
}

/// The store at `path`, opened with DPAPI; empty when there is none or it is not this user's.
fn load_from(path: &Path) -> Store {
    std::fs::read(path)
        .ok()
        .and_then(|sealed| super::murchat::dpapi::open(&sealed))
        .map(|bytes| Store::from_bytes(&bytes))
        .unwrap_or_default()
}

/// Seals `store` with DPAPI into `path`. Nothing is written where DPAPI is not (not Windows).
fn save_to(path: &Path, store: &Store) -> Result<(), String> {
    let Some(sealed) = super::murchat::dpapi::seal(&store.to_bytes()) else {
        return Err("the accounts cannot be kept on this system".into());
    };
    if let Some(dir) = path.parent() {
        std::fs::create_dir_all(dir).map_err(|e| e.to_string())?;
    }
    let part = path.with_extension("part");
    std::fs::write(&part, sealed).map_err(|e| e.to_string())?;
    std::fs::rename(&part, path).map_err(|e| e.to_string())
}

static STORE: Mutex<Option<Store>> = Mutex::new(None);

/// Whether an account is signed in on any server (solo.rs: such a player plays online). Asked
/// once, at the start; read from the disk when the store is held right now, never waited for.
pub(crate) fn any_signed_in() -> bool {
    let signed_in = |store: &Store| store.servers.values().any(Entry::signed_in);
    match STORE.try_lock() {
        Ok(mut guard) => signed_in(guard.get_or_insert_with(|| load_from(&store_file()))),
        Err(_) => signed_in(&load_from(&store_file())),
    }
}

/// Works on the store (read from the disk the first time); kept again when `f` changed it.
fn with_store<T>(f: impl FnOnce(&mut Store) -> T) -> T {
    let mut guard = STORE.lock().unwrap();
    let store = guard.get_or_insert_with(|| load_from(&store_file()));
    let before = store.clone();
    let out = f(store);
    if *store != before {
        if let Err(e) = save_to(&store_file(), store) {
            log(&format!("the accounts were not kept: {e}"));
        }
    }
    out
}

/// A line in the job's log of the launcher (stderr): never a password or a token.
fn log(text: &str) {
    eprintln!("accounts: {text}");
}

/// A line of this module's log, from another of the online modules.
pub(crate) fn log_line(text: &str) {
    log(text);
}

/// The RP pack the server at `address` names in its `welcome`: asked again of the server with
/// `fresh` (when the player picks it), else as last seen (asked only when never seen). None on
/// this PC's own server.
pub(crate) fn pack_for(address: &str, fresh: bool) -> Result<Option<super::rp_pack::Pack>, String> {
    let address = address_of(address)?;
    if is_own(&address) {
        return Ok(None);
    }
    let known = with_store(|s| s.get(&address).map(|e| e.pack.clone()));
    if !fresh {
        if let Some(pack) = known {
            return Ok(pack);
        }
    }
    let t = talk(&address, None)?;
    if let Some(w) = &t.welcome {
        with_store(|s| s.take_welcome(&address, w));
    }
    Ok(with_store(|s| s.get(&address).and_then(|e| e.pack.clone())))
}

// ---------------------------------------------------------------------------------------------
// The WebSocket to a server.

trait Stream: Read + Write + Send {}
impl<T: Read + Write + Send> Stream for T {}

/// A WebSocket client, enough for a few JSON messages: text frames, ping, close.
struct Ws {
    io: Box<dyn Stream>,
    /// The same socket, for its read timeout.
    tcp: std::net::TcpStream,
}

/// Standard base64 with padding.
fn base64(data: &[u8]) -> String {
    const T: &[u8; 64] = b"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    let mut out = String::new();
    for chunk in data.chunks(3) {
        let b = [
            chunk[0],
            *chunk.get(1).unwrap_or(&0),
            *chunk.get(2).unwrap_or(&0),
        ];
        let n = (u32::from(b[0]) << 16) | (u32::from(b[1]) << 8) | u32::from(b[2]);
        for i in 0..4 {
            if i <= chunk.len() {
                out.push(T[(n >> (18 - 6 * i) & 63) as usize] as char);
            } else {
                out.push('=');
            }
        }
    }
    out
}

fn random_bytes<const N: usize>() -> [u8; N] {
    use ring::rand::SecureRandom as _;
    let mut b = [0u8; N];
    let _ = ring::rand::SystemRandom::new().fill(&mut b);
    b
}

/// A client frame: final, masked.
fn client_frame(opcode: u8, data: &[u8]) -> Vec<u8> {
    let mut f = vec![0x80 | opcode];
    match data.len() {
        n if n < 126 => f.push(0x80 | n as u8),
        n if n <= 0xFFFF => {
            f.push(0x80 | 126);
            f.extend_from_slice(&(n as u16).to_be_bytes());
        }
        n => {
            f.push(0x80 | 127);
            f.extend_from_slice(&(n as u64).to_be_bytes());
        }
    }
    let mask = random_bytes::<4>();
    f.extend_from_slice(&mask);
    f.extend(data.iter().enumerate().map(|(i, b)| b ^ mask[i % 4]));
    f
}

fn tls(host: &str, tcp: std::net::TcpStream) -> Result<Box<dyn Stream>, String> {
    use std::sync::Arc;
    let roots = rustls::RootCertStore {
        roots: webpki_roots::TLS_SERVER_ROOTS.to_vec(),
    };
    let config = rustls::ClientConfig::builder_with_provider(Arc::new(
        rustls::crypto::ring::default_provider(),
    ))
    .with_safe_default_protocol_versions()
    .map_err(|e| e.to_string())?
    .with_root_certificates(roots)
    .with_no_client_auth();
    let name =
        rustls::pki_types::ServerName::try_from(host.to_owned()).map_err(|e| e.to_string())?;
    let conn = rustls::ClientConnection::new(Arc::new(config), name).map_err(|e| e.to_string())?;
    Ok(Box::new(rustls::StreamOwned::new(conn, tcp)))
}

impl Ws {
    fn connect(url: &str, timeout: Duration) -> Result<Ws, String> {
        use std::net::ToSocketAddrs as _;
        let u = url::Url::parse(url).map_err(|e| e.to_string())?;
        let secure = match u.scheme() {
            "ws" => false,
            "wss" => true,
            other => return Err(format!("not a WebSocket address ({other})")),
        };
        let host = u.host_str().ok_or("no host")?.to_owned();
        let port = u
            .port_or_known_default()
            .unwrap_or(if secure { 443 } else { 80 });
        let addr = (host.as_str(), port)
            .to_socket_addrs()
            .map_err(|e| e.to_string())?
            .next()
            .ok_or("no address")?;
        let tcp =
            std::net::TcpStream::connect_timeout(&addr, timeout).map_err(|e| e.to_string())?;
        tcp.set_read_timeout(Some(timeout)).ok();
        tcp.set_write_timeout(Some(timeout)).ok();
        tcp.set_nodelay(true).ok();
        let control = tcp.try_clone().map_err(|e| e.to_string())?;
        let mut io: Box<dyn Stream> = if secure {
            tls(&host, tcp)?
        } else {
            Box::new(tcp)
        };
        let key = base64(&random_bytes::<16>());
        let mut path = u.path().to_owned();
        if let Some(q) = u.query() {
            path.push('?');
            path.push_str(q);
        }
        let host_header = match u.port() {
            Some(p) => format!("{host}:{p}"),
            None => host.clone(),
        };
        let ask = format!(
            "GET {path} HTTP/1.1\r\nHost: {host_header}\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: {key}\r\nSec-WebSocket-Version: 13\r\nUser-Agent: {}/{}\r\n\r\n",
            crate::brand::NAME.replace(' ', "-"),
            env!("CARGO_PKG_VERSION")
        );
        io.write_all(ask.as_bytes()).map_err(|e| e.to_string())?;
        io.flush().map_err(|e| e.to_string())?;
        // The answer's head, byte by byte (the frames follow it at once).
        let mut head = Vec::new();
        let mut b = [0u8; 1];
        while !head.ends_with(b"\r\n\r\n") {
            if head.len() > 16 * 1024 {
                return Err("the server's answer is too long".into());
            }
            io.read_exact(&mut b).map_err(|e| e.to_string())?;
            head.push(b[0]);
        }
        let head = String::from_utf8_lossy(&head);
        let status = head.lines().next().unwrap_or_default();
        if !status.split_whitespace().nth(1).is_some_and(|c| c == "101") {
            return Err(format!("the server answered {}", one_line(status, 80)));
        }
        let accept = crate::lobby_server::net::accept_key(&key);
        let accepted = head.lines().any(|l| {
            l.split_once(':').is_some_and(|(k, v)| {
                k.trim().eq_ignore_ascii_case("sec-websocket-accept") && v.trim() == accept
            })
        });
        if !accepted {
            return Err("the server's WebSocket answer is wrong".into());
        }
        Ok(Ws { io, tcp: control })
    }

    /// How long [`Ws::recv`] waits from now on.
    fn wait(&self, timeout: Duration) {
        self.tcp.set_read_timeout(Some(timeout)).ok();
    }

    fn send(&mut self, op: &str, payload: Value) -> Result<(), String> {
        let text = json!({ "v": 1, "op": op, "payload": payload }).to_string();
        self.io
            .write_all(&client_frame(1, text.as_bytes()))
            .and_then(|()| self.io.flush())
            .map_err(|e| e.to_string())
    }

    /// The next message, as `(op, payload)`.
    fn recv(&mut self) -> Result<(String, Value), String> {
        let mut message = Vec::new();
        loop {
            let (opcode, fin, data) =
                crate::lobby_server::net::read_frame(&mut self.io).map_err(|e| {
                    if e.contains("timed out") || e.contains("os error 10060") {
                        "timeout".to_string()
                    } else {
                        e
                    }
                })?;
            match opcode {
                0x8 => return Err("closed".into()),
                0x9 => {
                    let _ = self.io.write_all(&client_frame(0xA, &data));
                }
                0x1 | 0x0 => {
                    message.extend_from_slice(&data);
                    if fin {
                        let v: Value = serde_json::from_slice(&message).unwrap_or(Value::Null);
                        let op = v["op"].as_str().unwrap_or_default().to_owned();
                        return Ok((op, v["payload"].clone()));
                    }
                }
                _ => {}
            }
        }
    }

    fn close(mut self) {
        let _ = self
            .io
            .write_all(&client_frame(0x8, &1000u16.to_be_bytes()));
    }
}

/// The WebSocket address of the server at `address`: its `nodes.json` names its node (the online
/// mod dials the same), and the node's `/ws` is it.
fn ws_url(address: &str) -> Result<String, String> {
    let agent = ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(4))
        .timeout_read(Duration::from_secs(4))
        .build();
    let body: Value = agent
        .get(&format!("{}/nodes.json", super::mods::server_base(address)))
        .call()
        .map_err(|e| e.to_string())?
        .into_json()
        .map_err(|e| e.to_string())?;
    node_ws_url(&body).ok_or_else(|| "the server's nodes.json names no node".into())
}

/// `nodes.json` → the first node's WebSocket address (`<url>/ws`).
fn node_ws_url(nodes: &Value) -> Option<String> {
    let list = nodes["data"]["nodes"]
        .as_array()
        .or_else(|| nodes["nodes"].as_array())?;
    list.iter()
        .filter_map(|n| n["url"].as_str())
        .find(|u| u.starts_with("ws://") || u.starts_with("wss://"))
        .map(|u| format!("{}/ws", u.trim_end_matches('/')))
}

/// What one talk with a server brought.
#[derive(Default)]
struct Talk {
    welcome: Option<Value>,
    auth: Option<Value>,
    profile: Option<Value>,
}

/// A server's refusal, for the player.
fn refusal(code: &str, message: &str) -> String {
    match code {
        "name_taken" => msg_str!("This name is taken on this server.").into(),
        "bad_login" => msg_str!("Wrong name or password.").into(),
        "banned" if !message.is_empty() => msg!(
            "You are banned on this server: {why}",
            why = one_line(message, 200)
        ),
        "banned" => msg_str!("You are banned on this server.").into(),
        "mod_outdated" => msg_str!(
            "This server wants a newer online mod: press Play once (the launcher updates it), then sign in."
        )
        .into(),
        "timeout" => msg_str!("The server did not answer in time.").into(),
        _ if !message.is_empty() => msg!(
            "The server said no: {why}",
            why = one_line(message, 200)
        ),
        _ => msg!("The server said no: {why}", why = one_line(code, 60)),
    }
}

/// Says hello to the server at `address`, takes its `welcome`, and, with `ask`, signs in
/// (`register` or `login`) and takes the answer.
fn talk(address: &str, ask: Option<(&str, Value)>) -> Result<Talk, String> {
    let url = ws_url(address).map_err(|why| {
        log(&format!("{address}: no node ({why})"));
        msg!("The server does not answer: {why}", why = why)
    })?;
    let mut ws = Ws::connect(&url, Duration::from_secs(6)).map_err(|why| {
        log(&format!("{address}: no connection ({why})"));
        msg!("The server does not answer: {why}", why = why)
    })?;
    ws.send(
        "hello",
        json!({
            "version": 1,
            "build": env!("CARGO_PKG_VERSION"),
            // Which of LinkoArts' releases of the online mod this PC has (a server may let in only
            // new ones).
            "linkoarts": super::mods::multi_release(),
            "client_kind": "launcher",
        }),
    )?;
    let mut talk = Talk::default();
    let deadline = std::time::Instant::now() + Duration::from_secs(10);
    let mut acked = false;
    let mut asked = false;
    loop {
        if std::time::Instant::now() > deadline {
            return Err(refusal("timeout", ""));
        }
        let (op, payload) = match ws.recv() {
            Ok(m) => m,
            // A server without accounts says no `welcome`: after `hello_ack` nothing more comes.
            Err(e) if e == "timeout" && acked && ask.is_none() => break,
            // An old server: no `welcome`, so no accounts.
            Err(e) if e == "timeout" && acked && !asked => {
                return Err(msg_str!(
                    "This server has no accounts: you play there under your name."
                )
                .into())
            }
            Err(e) if e == "timeout" => return Err(refusal("timeout", "")),
            Err(e) => return Err(msg!("The server does not answer: {why}", why = e)),
        };
        match op.as_str() {
            "hello_ack" => {
                acked = true;
                // The welcome comes right after; a server without one is not waited for long.
                ws.wait(Duration::from_secs(3));
            }
            "welcome" => {
                talk.welcome = Some(payload);
                let accounts = talk
                    .welcome
                    .as_ref()
                    .map_or("off", |w| w["accounts"].as_str().unwrap_or("off"));
                match &ask {
                    None => break,
                    Some(_) if accounts == "off" => {
                        return Err(msg_str!(
                            "This server has no accounts: you play there under your name."
                        )
                        .into())
                    }
                    Some((op, payload)) if !asked => {
                        asked = true;
                        ws.wait(Duration::from_secs(8));
                        ws.send(op, payload.clone())?;
                    }
                    Some(_) => {}
                }
            }
            "auth_ok" => {
                talk.auth = Some(payload);
                break;
            }
            "profile" => talk.profile = Some(payload),
            "error" => {
                let code = payload["code"].as_str().unwrap_or_default();
                let message = payload["message"].as_str().unwrap_or_default();
                log(&format!("{address}: refused ({code})"));
                return Err(refusal(code, message));
            }
            "kicked" => {
                let why = payload["reason"].as_str().unwrap_or_default();
                return Err(refusal("banned", why));
            }
            _ => {}
        }
    }
    // A `profile` sent right after `auth_ok` (the balance as MurCHAT has it now).
    if talk.auth.is_some() {
        ws.wait(Duration::from_millis(400));
        if let Ok(("profile", p)) = ws.recv().as_ref().map(|(o, p)| (o.as_str(), p.clone())) {
            talk.profile = Some(p);
        }
    }
    ws.close();
    Ok(talk)
}

// ---------------------------------------------------------------------------------------------
// What the window asks.

/// Per server: a talk under way, and the last one's error for the player.
#[derive(Clone, Default)]
struct Work {
    busy: bool,
    error: Option<String>,
    /// The server answered the last talk.
    reachable: Option<bool>,
}

static WORK: Mutex<BTreeMap<String, Work>> = Mutex::new(BTreeMap::new());

fn address_of(address: &str) -> Result<String, String> {
    super::mods::server_address(address)
        .ok_or_else(|| msg_str!("A server address is like 95.12.34.56 or 95.12.34.56:7790.").into())
}

/// `welcome.mods_allowed` as kept: up to 100 names of up to 64 characters; none when the
/// server did not say a list.
fn mods_allowed_of(value: &Value) -> Option<Vec<String>> {
    let list = value.as_array()?;
    Some(
        list.iter()
            .filter_map(Value::as_str)
            .map(str::trim)
            .filter(|m| !m.is_empty() && m.len() <= 64 && !m.chars().any(char::is_control))
            .map(str::to_owned)
            .take(100)
            .collect(),
    )
}

/// The mods our servers let in until a server says its own list (`LinkoArts-Online-план.md`,
/// «Решение владельца: на наших серверах никаких чит-меню», 14 Dec 2026): Kerosene, Kerosene
/// Multi, Modmee and VISE. (ViceHook is the build's own, not a mod of the launcher.)
pub(crate) const DEFAULT_MODS_ALLOWED: &[&str] = &["kerosene", "kerosene-multi", "modmee", "vise"];

/// Whether `address` is one of our servers (with accounts, its own rules for mods): the official
/// one and the RP one. On them no cheat menu: only the allowed mods run, F5 and ViceHook's
/// console are off.
pub(crate) fn our_server(address: &str) -> bool {
    is_official(address) || super::host::is_rp(address)
}

/// The mods the coming start may run, when it is on one of our servers (online on, pointed at
/// it): the server's `mods_allowed`, else [`DEFAULT_MODS_ALLOWED`]. None anywhere else: single
/// player, a host's server, ROCKNITE's, as before.
pub(crate) fn mods_allowed_for_run() -> Option<Vec<String>> {
    // The online mod in the start, whatever its update before it did (a failed update left
    // online_on() false while the mod went in and joined: no filter then).
    let address = super::mods::current_server().filter(|_| super::mods::online_mod_runs())?;
    our_server(&address).then(|| allowed_on(&address))
}

/// The mods the server at `address` lets in: its `mods_allowed`, else [`DEFAULT_MODS_ALLOWED`].
pub(crate) fn allowed_on(address: &str) -> Vec<String> {
    with_store(|s| s.get(address).and_then(|e| e.mods_allowed.clone())).unwrap_or_else(|| {
        DEFAULT_MODS_ALLOWED
            .iter()
            .map(|m| (*m).to_owned())
            .collect()
    })
}

/// The server's name in MurCHAT's game tokens: LinkoArts' own two only, each its own (none: no
/// MurCHAT sign-in there).
fn murchat_server(address: &str) -> Option<&'static str> {
    if is_official(address) {
        Some(OFFICIAL_SERVER)
    } else if super::host::is_rp(address) {
        Some(RP_SERVER)
    } else {
        None
    }
}

fn is_official(address: &str) -> bool {
    super::mods::same_server(address, super::host::OFFICIAL_ADDRESS)
}

/// This PC's own server (the launcher runs it): it has no accounts.
fn is_own(address: &str) -> bool {
    address.starts_with("127.0.0.1:") || address.starts_with("localhost:")
}

/// Starts `job` for `address` on a thread of its own, unless one runs there.
fn spawn(address: String, job: impl FnOnce(&str) -> Result<(), String> + Send + 'static) {
    {
        let mut work = WORK.lock().unwrap();
        let w = work.entry(address.clone()).or_default();
        if w.busy {
            return;
        }
        w.busy = true;
        w.error = None;
    }
    std::thread::spawn(move || {
        let result = job(&address);
        let mut work = WORK.lock().unwrap();
        let w = work.entry(address).or_default();
        w.busy = false;
        w.reachable = Some(match &result {
            Ok(()) => true,
            Err(e) => !e.starts_with("The server does not answer"),
        });
        w.error = result.err();
    });
}

/// The account panel of the server at `address`. With `refresh`, the server is asked again in
/// the background: its `welcome`, and with a kept token, the account (the balance); the window
/// asks again while `busy`.
pub(crate) fn account(address: &str, refresh: bool) -> Result<Value, String> {
    let address = address_of(address)?;
    if refresh && !is_own(&address) {
        // The game plays on it now: its own session is not disturbed (the mod's status says).
        let playing = super::mods::multi_lobby().is_some();
        spawn(address.clone(), move |address| {
            let token = with_store(|s| s.token(address).map(str::to_owned));
            let ask = token
                .filter(|_| !playing)
                .map(|t| ("login", json!({ "token": t })));
            let had_token = ask.is_some();
            match talk(address, ask) {
                Ok(t) => {
                    with_store(|s| {
                        if let Some(w) = &t.welcome {
                            s.take_welcome(address, w);
                        }
                        if let Some(a) = &t.auth {
                            let _ = s.take_auth(address, a);
                        }
                        if let Some(p) = &t.profile {
                            s.take_profile(address, p);
                        }
                    });
                    Ok(())
                }
                // A token the server no longer takes (30 days, or signed out elsewhere).
                Err(e) if had_token && e == refusal("bad_login", "") => {
                    with_store(|s| s.sign_out(address));
                    Err(msg_str!("The sign-in ran out: sign in again.").into())
                }
                Err(e) => Err(e),
            }
        });
    }
    Ok(view(&address))
}

/// The form's «Sign in» (`register`: «Create an account»): done in the background; the window
/// asks [`account`] while `busy`. The password is only sent to the server.
pub(crate) fn sign_in(
    address: &str,
    name: &str,
    password: &str,
    register: bool,
) -> Result<Value, String> {
    let address = address_of(address)?;
    if is_own(&address) {
        return Err(
            msg_str!("This server has no accounts: you play there under your name.").into(),
        );
    }
    let name = name.trim().to_owned();
    if !(2..=20).contains(&name.chars().count())
        || !name
            .chars()
            .all(|c| c.is_ascii_alphanumeric() || "_.-".contains(c))
    {
        return Err(msg_str!("A name is 2 to 20 letters, digits, _ . or -.").into());
    }
    if password.is_empty() || password.chars().count() > 128 {
        return Err(msg_str!("A password is 1 to 128 characters.").into());
    }
    if register && password.chars().count() < 6 {
        return Err(msg_str!("A new password is at least 6 characters.").into());
    }
    let password = password.to_owned();
    spawn(address.clone(), move |address| {
        let op = if register { "register" } else { "login" };
        let t = talk(
            address,
            Some((op, json!({ "name": name, "password": password }))),
        )?;
        let auth = t
            .auth
            .ok_or_else(|| msg_str!("The server did not answer the sign-in.").to_owned())?;
        with_store(|s| {
            if let Some(w) = &t.welcome {
                s.take_welcome(address, w);
            }
            s.take_auth(address, &auth)?;
            if let Some(p) = &t.profile {
                s.take_profile(address, p);
            }
            Ok::<(), String>(())
        })?;
        log(&format!("{address}: signed in ({op})"));
        // The token goes to the mod now when the game is pointed at this server.
        if super::mods::current_server().as_deref() == Some(address) {
            put_sign_in(address, None);
        }
        Ok(())
    });
    Ok(view(&address))
}

/// «Sign out»: the token kept for `address` is forgotten, and taken out of the mod's settings.
pub(crate) fn sign_out(address: &str) -> Result<Value, String> {
    let address = address_of(address)?;
    with_store(|s| s.sign_out(&address));
    if let Some(w) = WORK.lock().unwrap().get_mut(&address) {
        w.error = None;
    }
    let (_, token_server) = super::mods::settings_token();
    if super::mods::current_server().as_deref() == Some(address.as_str())
        || super::mods::server_address(&token_server).as_deref() == Some(address.as_str())
    {
        let _ = super::mods::write_sign_in(&super::mods::SignIn::default());
    }
    log(&format!("{address}: signed out"));
    Ok(view(&address))
}

/// Why MurCHAT gave no game token, for the player; none when it is no problem.
fn murchat_problem(error: &str) -> Option<String> {
    Some(match error {
        "" | "not_connected" => return None,
        "no_scope" => msg_str!(
            "MurCHAT has not allowed signing in to games: in MurCHAT, allow LinkoArts Launcher to sign in to LinkoArts games, then press Play again."
        )
        .into(),
        "not_signed_in" => {
            msg_str!("MurCHAT is not signed in: sign in to MurCHAT, then press Play again.").into()
        }
        "unavailable" => msg_str!(
            "MurCHAT's server cannot be reached now: the sign-in with MurCHAT waits for it."
        )
        .into(),
        "unknown_server" => msg_str!("MurCHAT does not know this server.").into(),
        // A MurCHAT older than 1.5.2 has no game sign-in: the password's is used meanwhile.
        "unknown_cmd" => msg_str!(
            "This MurCHAT cannot sign in to games yet: update MurCHAT to 1.5.2 or newer. Until then, sign in with a password."
        )
        .into(),
        "rate_limited" => msg_str!(
            "MurCHAT gives at most 10 game sign-ins a minute: wait a minute, then press Play again."
        )
        .into(),
        "timeout" => msg_str!("MurCHAT did not answer in time.").into(),
        other => msg!("MurCHAT gave no sign-in: {why}", why = one_line(other, 60)),
    })
}

/// The window's panel for one server.
pub(crate) fn view(address: &str) -> Value {
    // What the mod says while it plays here (it signed in by itself, e.g. with MurCHAT).
    if super::mods::current_server().as_deref() == Some(address) {
        if let Some(status) = super::mods::multi_account_status() {
            with_store(|s| s.take_status(address, &status));
        }
    }
    let entry = with_store(|s| s.get(address).cloned()).unwrap_or_default();
    let work = WORK
        .lock()
        .unwrap()
        .get(address)
        .cloned()
        .unwrap_or_default();
    let official = is_official(address);
    let murchat = murchat_server(address).is_some();
    let (murchat_on, problem) = super::murchat::game_link();
    json!({
        "address": address,
        "official": official,
        "own": is_own(address),
        "busy": work.busy,
        "error": work.error.as_deref().map(crate::i18n::localize),
        "reachable": work.reachable,
        "server": (!entry.accounts.is_empty()).then(|| json!({
            "name": entry.server,
            "motd": entry.motd,
            "rules": entry.rules,
            "accounts": entry.accounts,
        })),
        "account": entry.signed_in().then(|| json!({
            "name": entry.name,
            "role": entry.role,
            "via": entry.via,
            "token": !entry.token.is_empty(),
            "mur_tokens": entry.mur_tokens,
            "money": entry.money,
        })),
        "murchat": {
            // Only LinkoArts' own servers sign in with MurCHAT.
            "used": murchat,
            "connected": murchat_on,
            "problem": if murchat { murchat_problem(&problem).map(|p| crate::i18n::localize(&p)) } else { None },
        },
    })
}

/// A line of the «Where to play?» list: who the player is there, and the balance.
pub(crate) fn summary(address: &str) -> Value {
    with_store(|s| {
        s.get(address)
            .filter(|e| e.signed_in())
            .map(|e| json!({ "name": e.name, "mur_tokens": e.mur_tokens }))
    })
    .unwrap_or(Value::Null)
}

/// What is kept of the server at `address` (nothing yet: an empty one).
pub(crate) fn kept(address: &str) -> Entry {
    with_store(|s| s.get(address).cloned()).unwrap_or_default()
}

// ---------------------------------------------------------------------------------------------
// Play.

/// Writes the sign-in for the server the mod is pointed at (`address`): the kept token, and the
/// MurCHAT token `mur` for the official server.
/// The `mur_token_server=` the online mod takes a MurCHAT token by: the word MurCHAT gave it
/// for (`official`, `rp`) while the server is at the address the mod knows by that word, else the
/// server's own address. The mod sends a token named `rp` only to
/// `https://linkoarst-murchat.ru/linkoarts/rp` and one named `official` only to the official
/// server (Kerosene Multi, `account::named_address`): an RP server at another address (MurCHAT's
/// `rp-server.json`, a test one) got no sign-in at all (the online launcher's check of
/// 20 Dec 2026: `auth_error=no_token`, the token in the mod's settings).
fn token_server_name(word: &str, address: &str) -> String {
    let known = match word {
        OFFICIAL_SERVER => Some(super::host::OFFICIAL_ADDRESS),
        RP_SERVER => Some(super::host::RP_ADDRESS),
        _ => None,
    };
    match known {
        Some(at) if super::mods::same_server(address, at) => word.to_owned(),
        _ => address.to_owned(),
    }
}

fn put_sign_in(address: &str, mur: Option<&super::murchat::GameToken>) {
    let token = with_store(|s| s.token(address).map(str::to_owned));
    let sign = super::mods::SignIn {
        token: token.map(|t| (t, address.to_owned())),
        mur: mur.map(|g| (g.token.clone(), token_server_name(&g.server, address))),
    };
    if let Err(e) = super::mods::write_sign_in(&sign) {
        log(&format!("the sign-in was not written: {e}"));
    }
}

/// Before the game starts (online on): the sign-in for the server the online mod joins goes into
/// its settings, and nothing for any other. What it did, for the job's log (no token in it).
pub(crate) fn before_play() -> Vec<String> {
    let mut notes = Vec::new();
    // (A game that closed while the launcher was not running left its token here.)
    keep_mod_token();
    let server = super::mods::current_server().filter(|_| super::mods::online_on());
    let Some(address) = server.filter(|a| !is_own(a)) else {
        // ROCKNITE's servers, this PC's own, or no online: no token goes anywhere.
        let _ = super::mods::write_sign_in(&super::mods::SignIn::default());
        return notes;
    };
    let mut mur = None;
    if let Some(server) = murchat_server(&address) {
        match super::murchat::game_token(server, Duration::from_secs(6)) {
            Ok(token) => {
                notes.push(format!("Signing in to the {server} server with MurCHAT."));
                mur = Some(token);
            }
            // No MurCHAT app here: the launcher's own key, when it signed in through the browser.
            Err(e) if e == "not_connected" && super::murchat_web::signed_in() => {
                match super::murchat_web::game_token(server) {
                    Ok(token) => {
                        notes.push(format!(
                            "Signing in to the {server} server with MurCHAT (signed in through the browser)."
                        ));
                        mur = Some(token);
                    }
                    Err(e) => notes.push(format!(
                        "MurCHAT gave no game sign-in through the browser's sign-in ({e})."
                    )),
                }
            }
            Err(e) if e == "not_connected" => {}
            Err(e) => {
                notes.push(format!("MurCHAT gave no game sign-in ({e})."));
                if let Some(problem) = murchat_problem(&e) {
                    notes.push(problem);
                }
            }
        }
    }
    if let Some(name) = with_store(|s| {
        s.get(&address)
            .filter(|e| !e.token.is_empty())
            .map(|e| e.name.clone())
    }) {
        notes.push(format!(
            "The server's account {name} signs in with the token the launcher keeps."
        ));
    }
    put_sign_in(&address, mur.as_ref());
    // The one-time MurCHAT token is taken out once it would have run out (or when the game
    // closes, `after_play`).
    if let Some(g) = mur {
        let wait = Duration::from_secs(g.expires_in);
        std::thread::spawn(move || {
            std::thread::sleep(wait);
            super::mods::clear_mur_token(Some(&g.token));
        });
    }
    notes
}

/// The game saves' profile of a start online (the build's `LARP_SAVES_PROFILE`): what the
/// online mod puts on the player there (money, weapons, a place) and the game's autosaves must
/// not reach the single-player saves, nor these the server's character.
pub(crate) const ONLINE_SAVES: &str = "online";

/// The saves profile of LinkoArts' RP server: apart from [`ONLINE_SAVES`] (an RP character is not
/// the official server's), from the same shared base.
pub(crate) const RP_SAVES: &str = "rp";

/// The saves profile of a start (`online`: the online mod is in it; `address`: the server it
/// joins, none for ROCKNITE's shared servers): [`RP_SAVES`] on LinkoArts' RP server,
/// [`ONLINE_SAVES`] on any other (the official one, one with or without accounts, this PC's own,
/// ROCKNITE's). Only a single-player start plays on the single-player saves: what a server puts on
/// the player (a place, money, a look) never reaches them.
fn saves_profile_for(online: bool, address: Option<&str>) -> Option<&'static str> {
    if !online {
        return None;
    }
    Some(if address.is_some_and(super::host::is_rp) {
        RP_SAVES
    } else {
        ONLINE_SAVES
    })
}

/// The saves profile of the coming start (see [`saves_profile_for`]), and a line for the job's
/// log.
pub(crate) fn saves_profile() -> (Option<&'static str>, Option<String>) {
    let profile = saves_profile_for(
        super::mods::online_on(),
        super::mods::current_server().as_deref(),
    );
    let note = Some(match profile {
        Some(p) => format!("Saves profile of this start (VICTORY_SAVES_PROFILE={p}): online saves of their own, from the build's shared base; the single-player saves are not touched."),
        None => "Saves profile of this start: none (VICTORY_SAVES_PROFILE set empty): the single-player saves; the online mod knows the start for a single-player one.".to_owned(),
    });
    (profile, note)
}

/// The RP pack's file of the game's own texts and icons for the RP (`runner\rp\rp-files.txt`,
/// signed and checked with the rest of the pack, rp_pack.rs), for the build's `LARP_RP_FILES`:
/// only on a start on the RP server (`profile` [`RP_SAVES`]) and only when the pack has it. The
/// build takes it only with the RP saves profile set too (agreed with the build's session,
/// 22 Dec 2026); an older build does not know the variable.
pub(crate) fn rp_files(
    profile: Option<&str>,
    package: &std::path::Path,
) -> Option<std::path::PathBuf> {
    let file = package.join("runner").join("rp").join("rp-files.txt");
    (profile == Some(RP_SAVES) && file.is_file()).then_some(file)
}

/// After the game closed: the MurCHAT token is taken out of the mod's settings, and what the
/// mod said of the account (the name, the balance) is kept for the window.
pub(crate) fn after_play() {
    super::mods::clear_mur_token(None);
    if let (Some(address), Some(status)) = (
        super::mods::current_server(),
        super::mods::multi_account_status_any_age(),
    ) {
        with_store(|s| s.take_status(&address, &status));
    }
    keep_mod_token();
}

/// The token the mod wrote after it signed in (see [`Store::take_mod_token`]) goes into the
/// store, before the next start writes the settings again.
fn keep_mod_token() {
    let (token, token_server) = super::mods::settings_token();
    let Some(address) = super::mods::server_address(&token_server) else {
        return;
    };
    // Who it is: the mod's status says, when it played on that server last.
    let name = (super::mods::current_server().as_deref() == Some(address.as_str()))
        .then(super::mods::multi_account_status_any_age)
        .flatten()
        .and_then(|s| s.get("signed_in").cloned());
    if with_store(|s| s.take_mod_token(&address, &token, &token_server, name.as_deref())) {
        log(&format!("{address}: the token the game got is kept"));
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    /// A MurCHAT token goes to the online mod named so the mod gives it to that server: by the
    /// word where the server is at the mod's own address for it, else by its address.
    #[test]
    fn the_token_s_server_is_named_so_the_mod_takes_it() {
        assert_eq!(
            token_server_name("rp", super::super::host::RP_ADDRESS),
            "rp"
        );
        assert_eq!(
            token_server_name("rp", "https://linkoarst-murchat.ru/linkoarts/rp/"),
            "rp"
        );
        assert_eq!(
            token_server_name("official", super::super::host::OFFICIAL_ADDRESS),
            "official"
        );
        // An RP server MurCHAT moved, a test one: the mod matches the address with its node list.
        assert_eq!(token_server_name("rp", "127.0.0.2:7805"), "127.0.0.2:7805");
        assert_eq!(
            token_server_name("rp", "https://rp.example.org/linkoarts/rp"),
            "https://rp.example.org/linkoarts/rp"
        );
    }

    const A: &str = "95.12.34.56:7790";

    #[test]
    fn the_servers_list_of_allowed_mods_is_kept_or_the_default_stands() {
        assert_eq!(mods_allowed_of(&Value::Null), None);
        assert_eq!(mods_allowed_of(&json!("kerosene")), None);
        assert_eq!(
            mods_allowed_of(&json!([" kerosene ", "Multi.asi", "", 5, "x".repeat(65)])),
            Some(vec!["kerosene".to_owned(), "Multi.asi".to_owned()])
        );
        // An empty list is a list: nothing allowed.
        assert_eq!(mods_allowed_of(&json!([])), Some(Vec::new()));
        assert!(our_server(super::super::host::OFFICIAL_ADDRESS));
        assert!(our_server(&super::super::host::rp_address()));
        assert!(!our_server(A));
        assert!(!our_server("127.0.0.1:7790"));
    }

    #[test]
    fn every_online_start_plays_on_saves_of_its_own() {
        let official = super::super::host::OFFICIAL_ADDRESS;
        // Any online start, whatever the server: the official one, one with or without accounts,
        // one whose welcome was never seen, this PC's own, ROCKNITE's shared ones (no address).
        // Only a single-player start plays on the single-player saves.
        assert_eq!(saves_profile_for(true, Some(official)), Some(ONLINE_SAVES));
        assert_eq!(saves_profile_for(true, Some(A)), Some(ONLINE_SAVES));
        assert_eq!(
            saves_profile_for(true, Some("127.0.0.1:7790")),
            Some(ONLINE_SAVES)
        );
        assert_eq!(saves_profile_for(true, None), Some(ONLINE_SAVES));
        assert_eq!(saves_profile_for(false, Some(official)), None);
        assert_eq!(saves_profile_for(false, None), None);
    }

    #[test]
    fn murchat_is_asked_for_the_token_of_the_server_the_game_joins() {
        assert_eq!(
            murchat_server(super::super::host::OFFICIAL_ADDRESS),
            Some("official")
        );
        assert_eq!(
            murchat_server(&super::super::host::rp_address()),
            Some("rp")
        );
        assert_eq!(murchat_server(A), None);
        assert_eq!(murchat_server("127.0.0.1:7790"), None);
    }

    #[test]
    fn the_rp_files_go_only_to_a_start_on_the_rp_and_only_when_the_pack_has_them() {
        let package = std::env::temp_dir().join(format!("linko-rp-files-{}", std::process::id()));
        let rp = package.join("runner").join("rp");
        std::fs::create_dir_all(&rp).unwrap();
        assert_eq!(rp_files(Some(RP_SAVES), &package), None);
        std::fs::write(rp.join("rp-files.txt"), "x").unwrap();
        assert_eq!(
            rp_files(Some(RP_SAVES), &package),
            Some(rp.join("rp-files.txt"))
        );
        assert_eq!(rp_files(Some(ONLINE_SAVES), &package), None);
        assert_eq!(rp_files(None, &package), None);
        let _ = std::fs::remove_dir_all(&package);
    }

    #[test]
    fn the_rp_server_plays_on_saves_of_its_own() {
        let rp = super::super::host::rp_address();
        // Apart from the official server's.
        assert_eq!(saves_profile_for(true, Some(&rp)), Some(RP_SAVES));
        assert_eq!(saves_profile_for(false, Some(&rp)), None);
        assert_eq!(
            saves_profile_for(true, Some(super::super::host::OFFICIAL_ADDRESS)),
            Some(ONLINE_SAVES)
        );
        assert_ne!(RP_SAVES, ONLINE_SAVES);
        // A name the build takes as a profile of its own (1-32 of a-z, 0-9, - and _).
        assert!(
            (1..=32).contains(&RP_SAVES.len())
                && RP_SAVES
                    .bytes()
                    .all(|b| b.is_ascii_lowercase() || b.is_ascii_digit() || b"-_".contains(&b))
        );
    }

    #[test]
    fn a_sign_in_keeps_the_account_and_its_token_and_sign_out_forgets_them() {
        let mut s = Store::default();
        let auth = json!({ "account": 17, "name": "Linko_1", "token": "t-30-days", "role": "player", "new": true,
            "profile": { "money": 250, "character": null, "position": null, "playtime_s": 0, "mur_tokens": 120 } });
        s.take_auth(A, &auth).unwrap();
        let e = s.get(A).unwrap();
        assert_eq!(
            (e.name.as_str(), e.account, e.via.as_str()),
            ("Linko_1", Some(17), "password")
        );
        assert_eq!((e.money, e.mur_tokens), (Some(250), Some(120)));
        assert_eq!(s.token(A), Some("t-30-days"));
        // A later `profile` changes only what it has.
        s.take_profile(A, &json!({ "mur_tokens": 70 }));
        assert_eq!(
            (s.get(A).unwrap().money, s.get(A).unwrap().mur_tokens),
            (Some(250), Some(70))
        );
        s.take_profile(A, &json!({ "mur_tokens": null }));
        assert_eq!(s.get(A).unwrap().mur_tokens, None);
        // Another server is another account.
        assert_eq!(s.token("other:7790"), None);
        s.take_welcome(A, &json!({ "server": "LinkoArts", "motd": "Привет!\nПравила ниже.", "rules": ["Не читерить"], "accounts": "required" }));
        s.sign_out(A);
        let e = s.get(A).unwrap();
        assert!(!e.signed_in() && e.token.is_empty() && e.mur_tokens.is_none());
        assert_eq!(s.token(A), None);
        // The greeting stays.
        assert_eq!(
            (e.server.as_str(), e.accounts.as_str()),
            ("LinkoArts", "required")
        );
        assert_eq!(e.motd, "Привет!\nПравила ниже.");
        assert_eq!(e.rules, vec!["Не читерить".to_owned()]);
    }

    #[test]
    fn an_answer_without_a_good_token_is_not_kept() {
        let mut s = Store::default();
        assert!(s
            .take_auth(A, &json!({ "name": "a1", "token": "" }))
            .is_err());
        assert!(s
            .take_auth(A, &json!({ "name": "a1", "token": "two words" }))
            .is_err());
        assert!(s
            .take_auth(A, &json!({ "name": "", "token": "t" }))
            .is_err());
        assert_eq!(s.token(A), None);
        // An unknown role is a player's.
        s.take_auth(A, &json!({ "name": "a1", "token": "t", "role": "god" }))
            .unwrap();
        assert_eq!(s.get(A).unwrap().role, "player");
    }

    #[test]
    fn the_store_is_sealed_and_never_shows_its_tokens() {
        let mut s = Store::default();
        s.take_auth(
            A,
            &json!({ "name": "Linko_1", "token": "secret-token-123" }),
        )
        .unwrap();
        // Debug (a log, a failed test) never prints the token.
        assert!(!format!("{s:?}").contains("secret-token-123"));
        let path = std::env::temp_dir().join(format!(
            "linkoarts-accounts-roundtrip-{}.bin",
            std::process::id()
        ));
        let _ = std::fs::remove_file(&path);
        assert_eq!(load_from(&path), Store::default());
        if cfg!(windows) {
            save_to(&path, &s).unwrap();
            let raw = std::fs::read(&path).unwrap();
            // Sealed: neither the token nor the name is in the file as text.
            let text = String::from_utf8_lossy(&raw);
            assert!(!text.contains("secret-token-123") && !text.contains("Linko_1"));
            assert_eq!(load_from(&path), s);
            // A file that is not this user's sealed store is an empty store, not an error.
            std::fs::write(&path, b"{\"servers\":{}}").unwrap();
            assert_eq!(load_from(&path), Store::default());
        }
        let _ = std::fs::remove_file(&path);
    }

    #[test]
    fn what_the_mod_says_of_its_sign_in_is_shown() {
        let mut s = Store::default();
        let status: BTreeMap<String, String> = [
            ("server", "LinkoArts"),
            ("motd", "Добро пожаловать"),
            ("accounts", "optional"),
            ("signed_in", "Linko_1"),
            ("account_role", "player"),
            ("money", "100"),
            ("mur_tokens", "55"),
        ]
        .into_iter()
        .map(|(k, v)| (k.to_owned(), v.to_owned()))
        .collect();
        s.take_status(A, &status);
        let e = s.get(A).unwrap();
        assert_eq!(
            (e.name.as_str(), e.via.as_str(), e.mur_tokens),
            ("Linko_1", "game", Some(55))
        );
        assert_eq!(
            (e.motd.as_str(), e.accounts.as_str()),
            ("Добро пожаловать", "optional")
        );
        // Signed in with the form, then the game plays as another account: the kept token was
        // not that account's.
        s.take_auth(A, &json!({ "name": "Linko_1", "token": "t1" }))
            .unwrap();
        s.take_status(A, &status);
        assert_eq!(s.token(A), Some("t1"));
        let mut other = status.clone();
        other.insert("signed_in".into(), "Someone".into());
        s.take_status(A, &other);
        assert_eq!(s.token(A), None);
        assert_eq!(s.get(A).unwrap().name, "Someone");
        // Nobody signed in: the account kept is left as it is.
        let mut none = status;
        none.insert("signed_in".into(), String::new());
        s.take_status(A, &none);
        assert_eq!(s.get(A).unwrap().name, "Someone");
    }

    #[test]
    fn the_token_the_mod_got_is_kept_for_its_server_only() {
        let mut s = Store::default();
        // A MurCHAT sign-in in the game: the mod wrote its 30-day token and the server.
        let official = super::super::host::OFFICIAL_ADDRESS;
        assert!(s.take_mod_token(official, "t-game", official, Some("Linko")));
        let e = s.get(official).unwrap();
        assert_eq!((e.name.as_str(), e.via.as_str()), ("Linko", "game"));
        assert_eq!(s.token(official), Some("t-game"));
        // The same again: nothing new.
        assert!(!s.take_mod_token(official, "t-game", official, Some("Linko")));
        // Another server's token is not this one's; a bare `host:port` is normalised.
        assert!(!s.take_mod_token(A, "t-x", "88.1.2.3:7790", Some("Linko")));
        assert!(s.take_mod_token(A, "t-a", "95.12.34.56", Some("Linko")));
        // A token for nobody known is not kept; for the account kept there it is.
        let b = "10.0.0.2:7795";
        assert!(!s.take_mod_token(b, "t-b", b, None));
        s.take_auth(b, &json!({ "name": "Me_1", "token": "old" }))
            .unwrap();
        assert!(s.take_mod_token(b, "t-b", b, None));
        assert_eq!(
            (s.token(b), s.get(b).unwrap().via.as_str()),
            (Some("t-b"), "password")
        );
        // No good token: nothing.
        assert!(!s.take_mod_token(b, "", b, Some("Me_1")));
    }

    #[test]
    fn the_shop_and_the_least_mod_of_a_welcome_are_kept_and_bad_items_left_out() {
        let mut e = Entry::default();
        e.take_welcome(&json!({
            "server": "LinkoArts Online",
            "accounts": "optional",
            "min_release": 8,
            "shop": [
                { "id": "character_edit", "title": "Смена внешности", "price": 50 },
                { "id": "spawn_air", "title": "Вертолёт\nили самолёт", "price": 10 },
                { "id": "Bad Id", "title": "x", "price": 5 },
                { "id": "free", "title": "x", "price": 0 },
                { "id": "dear", "title": "x", "price": 5000 },
                { "id": "teleport_place", "price": 5 },
            ],
        }));
        assert_eq!(e.min_release, 8);
        let shop: Vec<(&str, &str, u32)> = e
            .shop
            .iter()
            .map(|i| (i.id.as_str(), i.title.as_str(), i.price))
            .collect();
        assert_eq!(
            shop,
            [
                ("character_edit", "Смена внешности", 50),
                ("spawn_air", "Вертолёт или самолёт", 10),
                ("teleport_place", "", 5),
            ]
        );
        // A welcome without them: none kept from before.
        e.take_welcome(&json!({ "accounts": "optional" }));
        assert!(e.shop.is_empty());
        assert_eq!(e.min_release, 0);
    }

    #[test]
    fn the_node_of_a_server_gives_its_websocket() {
        let nodes = json!({ "success": true, "data": { "nodes": [{ "id": "home", "url": "ws://1.2.3.4:7790" }] } });
        assert_eq!(node_ws_url(&nodes).as_deref(), Some("ws://1.2.3.4:7790/ws"));
        let behind = json!({ "data": { "nodes": [{ "url": "wss://linkoarst-murchat.ru/linkoarts/online/" }] } });
        assert_eq!(
            node_ws_url(&behind).as_deref(),
            Some("wss://linkoarst-murchat.ru/linkoarts/online/ws")
        );
        assert_eq!(
            node_ws_url(&json!({ "data": { "nodes": [{ "url": "http://x" }] } })),
            None
        );
        assert_eq!(base64(b"ab"), "YWI=");
        assert_eq!(base64(b"abc"), "YWJj");
    }

    /// A stand-in server with accounts on this PC: `nodes.json`, then the WebSocket, as the
    /// LinkoArts server speaks it (server-core's accounts are not there yet).
    fn stand_in(accounts: &'static str) -> (String, std::thread::JoinHandle<Vec<Value>>) {
        use crate::lobby_server::net::{accept_key, frame, read_frame};
        use std::io::BufRead as _;
        let listener = std::net::TcpListener::bind("127.0.0.1:0").unwrap();
        let port = listener.local_addr().unwrap().port();
        let handle = std::thread::spawn(move || {
            let mut seen = Vec::new();
            for stream in listener.incoming().take(2) {
                let stream = stream.unwrap();
                let mut reader = std::io::BufReader::new(stream.try_clone().unwrap());
                let mut out = stream;
                let mut first = String::new();
                reader.read_line(&mut first).unwrap();
                let mut key = String::new();
                loop {
                    let mut line = String::new();
                    reader.read_line(&mut line).unwrap();
                    if line.trim().is_empty() {
                        break;
                    }
                    if let Some((k, v)) = line.split_once(':') {
                        if k.eq_ignore_ascii_case("sec-websocket-key") {
                            key = v.trim().to_owned();
                        }
                    }
                }
                if first.starts_with("GET /nodes.json") {
                    let body = json!({ "success": true, "data": { "nodes": [{ "url": format!("ws://127.0.0.1:{port}") }] } }).to_string();
                    let _ = write!(out, "HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{body}", body.len());
                    continue;
                }
                assert!(first.starts_with("GET /ws "));
                let _ = write!(out, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: {}\r\n\r\n", accept_key(&key));
                let send = |out: &mut std::net::TcpStream, op: &str, p: Value| {
                    let text = json!({ "v": 1, "op": op, "payload": p }).to_string();
                    out.write_all(&frame(1, text.as_bytes())).unwrap();
                };
                while let Ok((opcode, _, data)) = read_frame(&mut reader) {
                    if opcode == 8 {
                        break;
                    }
                    let v: Value = serde_json::from_slice(&data).unwrap();
                    seen.push(v.clone());
                    match v["op"].as_str().unwrap() {
                        "hello" => {
                            send(
                                &mut out,
                                "hello_ack",
                                json!({ "node_id": "home", "version": 1 }),
                            );
                            send(
                                &mut out,
                                "welcome",
                                json!({ "server": "LinkoArts", "motd": "Привет", "rules": [], "accounts": accounts }),
                            );
                        }
                        "register" | "login" => {
                            if v["payload"]["password"] == "wrong" {
                                send(
                                    &mut out,
                                    "error",
                                    json!({ "code": "bad_login", "message": "" }),
                                );
                            } else {
                                send(
                                    &mut out,
                                    "auth_ok",
                                    json!({ "account": 3, "name": v["payload"]["name"], "token": "tok-abc", "role": "player", "new": true, "profile": { "money": 0, "mur_tokens": null } }),
                                );
                                send(&mut out, "profile", json!({ "money": 5 }));
                            }
                        }
                        _ => {}
                    }
                }
            }
            seen
        });
        (format!("127.0.0.1:{port}"), handle)
    }

    #[test]
    fn signs_in_to_a_stand_in_server_and_the_password_goes_only_there() {
        let (address, server) = stand_in("required");
        let t = talk(
            &address,
            Some((
                "register",
                json!({ "name": "Linko_1", "password": "pass-123" }),
            )),
        )
        .unwrap();
        let auth = t.auth.unwrap();
        assert_eq!(auth["token"], "tok-abc");
        assert_eq!(t.welcome.unwrap()["motd"], "Привет");
        assert_eq!(t.profile.unwrap()["money"], 5);
        let seen = server.join().unwrap();
        assert_eq!(seen[0]["op"], "hello");
        assert_eq!(seen[0]["payload"]["client_kind"], "launcher");
        assert_eq!(seen[1]["op"], "register");
        assert_eq!(seen[1]["payload"]["password"], "pass-123");
    }

    #[test]
    fn a_wrong_password_and_a_server_without_accounts_are_said_plainly() {
        let (address, server) = stand_in("optional");
        let e = talk(
            &address,
            Some(("login", json!({ "name": "a1", "password": "wrong" }))),
        );
        assert_eq!(e.err().as_deref(), Some("Wrong name or password."));
        server.join().unwrap();
        let (address, server) = stand_in("off");
        let e = talk(
            &address,
            Some(("login", json!({ "name": "a1", "password": "x" }))),
        );
        assert_eq!(
            e.err().as_deref(),
            Some("This server has no accounts: you play there under your name.")
        );
        // Asked for nothing, it only greets.
        server.join().unwrap();
        let (address, server) = stand_in("off");
        let t = talk(&address, None).unwrap();
        assert_eq!(t.welcome.unwrap()["accounts"], "off");
        assert!(t.auth.is_none());
        let seen = server.join().unwrap();
        assert_eq!(seen.len(), 1);
    }

    #[test]
    fn murchats_refusals_say_what_to_do() {
        assert!(murchat_problem("no_scope")
            .unwrap()
            .contains("allow LinkoArts Launcher"));
        assert!(murchat_problem("unknown_cmd").unwrap().contains("1.5.2"));
        assert!(murchat_problem("rate_limited")
            .unwrap()
            .contains("a minute"));
        assert!(murchat_problem("not_connected").is_none());
        assert!(murchat_problem("").is_none());
    }
}
