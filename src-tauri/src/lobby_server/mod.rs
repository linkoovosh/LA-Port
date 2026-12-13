//! LinkoArts Online's own lobby server (a copy of `LinkoArts-Server`, run inside the launcher when
//! the player hosts): the host runs it on their PC and up to 30 players join it.
//!
//! It speaks the protocol the online mod (LinkoArts' Kerosene Multi) already speaks to the
//! ROCKNITE nodes: one JSON envelope `{v, op, payload}` per WebSocket text frame (`hello`,
//! `create_lobby`, `join`, `relay`, `ping`; `hello_ack`, `lobby_created`, `lobby_info`,
//! `data_relay`, `player_joined`, `player_left`, `pong`, `error`). The mod is pointed at it by
//! its `nodes_url` (`http://<host>:<port>/nodes.json`), so nothing else in the mod changes.
//!
//! What it adds for 30 players: a lobby holds up to [`Hub::max`] whatever the mod asks for, and
//! a player's position packets reach the players far from them at a quarter of the rate
//! ([`FAR`], [`FAR_EVERY`]): 30 players at the mod's rate would otherwise be 30 × 29 packets
//! per tick out of the host's upload.
//!
//! This file is the lobby logic (tested without sockets); `main.rs` is the network.

pub mod net;

use serde_json::{json, Value};
use std::collections::HashMap;
use std::sync::mpsc::Sender;

pub const PROTOCOL: i64 = 1;
/// Beyond this distance (metres) a player's position packets are sent at a quarter of the rate.
pub const FAR: f32 = 350.0;
pub const FAR_EVERY: u32 = 4;

/// One connection's id, given by the network side.
pub type Conn = u64;

/// `{"v":1,"op":…,"payload":…}`.
/// What a player whose online mod is too old is told (shown in F10 and the status line).
pub const OUTDATED: &str = "Онлайн-мод устарел: перезапустите игру через LinkoArts Launcher, он обновит мод. / The online mod is out of date: start the game again from LinkoArts Launcher, which updates it.";

pub fn envelope(op: &str, payload: Value) -> String {
    json!({ "v": PROTOCOL, "op": op, "payload": payload }).to_string()
}

fn error(code: &str, message: &str) -> String {
    envelope("error", json!({ "code": code, "message": message }))
}

struct Member {
    conn: Conn,
    uid: String,
    name: String,
    /// Where its last position packet put it, and how many it has sent.
    at: Option<[f32; 3]>,
    states: u32,
}

pub struct Lobby {
    pub id: String,
    pub code: String,
    pub public: bool,
    pub game_id: String,
    members: Vec<Member>,
    /// A lobby the server keeps open with nobody in it (the host's, when the host does not play).
    pub lasting: bool,
    /// The member whose game owns the world the others copy (time, weather, the street): who
    /// created the lobby, else the first in it, and the next one when that one leaves.
    owner: Option<String>,
}

impl Lobby {
    pub fn players(&self) -> usize {
        self.members.len()
    }

    fn people(&self) -> Value {
        Value::Array(
            self.members
                .iter()
                .map(|m| json!({ "player_uid": m.uid, "username": m.name }))
                .collect(),
        )
    }
}

struct Peer {
    out: Sender<String>,
    hello: bool,
    /// The lobby it is in and its uid there.
    lobby: Option<(String, String)>,
}

/// Every lobby and connection of the server.
pub struct Hub {
    pub node_id: String,
    pub max: usize,
    /// The code the first private lobby gets (the host's), if one was set.
    pub fixed_code: Option<String>,
    lobbies: HashMap<String, Lobby>,
    peers: HashMap<Conn, Peer>,
    next: u64,
    seed: u64,
    /// What happened, for the server's log: lobbies made, players in and out, hosts passed on,
    /// kills. Taken with [`Hub::take_notes`].
    notes: Vec<String>,
    /// The oldest of LinkoArts' releases of the online mod let in (`linkoarts` in its `hello`;
    /// 0: any, and a mod that does not say). A lobby whose players run different releases of the
    /// mod sees each other wrongly, so a server may ask for the newest the launcher hands out.
    pub min_release: u32,
}

impl Hub {
    /// The log lines since the last call.
    pub fn take_notes(&mut self) -> Vec<String> {
        std::mem::take(&mut self.notes)
    }

    fn note(&mut self, line: String) {
        if self.notes.len() < 256 {
            self.notes.push(line);
        }
    }

    fn lobby_name(&self, id: &str) -> String {
        match self.lobbies.get(id) {
            Some(l) if !l.code.is_empty() => format!("lobby {}", l.code),
            Some(l) => format!("lobby {}", l.id),
            None => format!("lobby {id}"),
        }
    }

    pub fn new(node_id: &str, max: usize, fixed_code: Option<String>, seed: u64) -> Hub {
        Hub {
            node_id: node_id.into(),
            max: max.clamp(2, 64),
            fixed_code: fixed_code
                .map(|c| c.trim().to_ascii_uppercase())
                .filter(|c| !c.is_empty()),
            lobbies: HashMap::new(),
            peers: HashMap::new(),
            next: 1,
            seed: seed | 1,
            notes: Vec::new(),
            min_release: 0,
        }
    }

    pub fn connect(&mut self, conn: Conn, out: Sender<String>) {
        self.peers.insert(
            conn,
            Peer {
                out,
                hello: false,
                lobby: None,
            },
        );
    }

    pub fn players(&self) -> usize {
        self.lobbies.values().map(Lobby::players).sum()
    }

    /// The public lobbies, for the list the mod's F10 shows.
    pub fn public_lobbies(&self) -> Vec<&Lobby> {
        let mut list: Vec<&Lobby> = self.lobbies.values().filter(|l| l.public).collect();
        list.sort_by(|a, b| a.id.cmp(&b.id));
        list
    }

    fn send(&self, conn: Conn, text: String) {
        if let Some(p) = self.peers.get(&conn) {
            let _ = p.out.send(text);
        }
    }

    fn random(&mut self) -> u64 {
        // xorshift: codes and ids only need to differ, not to be secret.
        let mut x = self.seed;
        x ^= x << 13;
        x ^= x >> 7;
        x ^= x << 17;
        self.seed = x;
        x
    }

    fn new_code(&mut self) -> String {
        if let Some(code) = self.fixed_code.clone() {
            if !self.lobbies.values().any(|l| l.code == code) {
                return code;
            }
        }
        const LETTERS: &[u8] = b"ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        loop {
            let mut r = self.random();
            let code: String = (0..6)
                .map(|_| {
                    let c = LETTERS[(r % LETTERS.len() as u64) as usize] as char;
                    r /= LETTERS.len() as u64;
                    c
                })
                .collect();
            if !self.lobbies.values().any(|l| l.code == code) {
                return code;
            }
        }
    }

    /// One text frame from `conn`.
    pub fn message(&mut self, conn: Conn, text: &str) {
        let Ok(msg) = serde_json::from_str::<Value>(text) else {
            self.send(conn, error("bad_message", "not JSON"));
            return;
        };
        let op = msg
            .get("op")
            .and_then(Value::as_str)
            .unwrap_or_default()
            .to_string();
        let payload = msg.get("payload").cloned().unwrap_or(Value::Null);
        let text_of = |field: &str| {
            payload
                .get(field)
                .and_then(Value::as_str)
                .unwrap_or_default()
                .to_string()
        };
        match op.as_str() {
            "hello" => {
                let release = payload
                    .get("linkoarts")
                    .and_then(Value::as_u64)
                    .unwrap_or(0);
                if self.min_release > 0 && release < u64::from(self.min_release) {
                    self.note(format!(
                        "a player with the online mod's release {release} turned away (this server asks for {} or newer)",
                        self.min_release
                    ));
                    self.send(conn, error("mod_outdated", OUTDATED));
                    return;
                }
                if let Some(p) = self.peers.get_mut(&conn) {
                    p.hello = true;
                }
                let node = self.node_id.clone();
                self.send(
                    conn,
                    envelope("hello_ack", json!({ "node_id": node, "version": PROTOCOL })),
                );
            }
            "ping" => {
                let ts = payload.get("ts").cloned().unwrap_or(Value::Null);
                self.send(conn, envelope("pong", json!({ "ts": ts })));
            }
            "create_lobby" | "join" => {
                if !self.peers.get(&conn).is_some_and(|p| p.hello) {
                    self.send(conn, error("no_hello", "say hello first"));
                    return;
                }
                self.leave(conn);
                let name = clean_name(&text_of("username"));
                let game_id = text_of("game_id");
                if op == "create_lobby" {
                    let public = payload
                        .get("public")
                        .and_then(Value::as_bool)
                        .unwrap_or(false);
                    let code = if public {
                        String::new()
                    } else {
                        self.new_code()
                    };
                    let n = self.next;
                    self.next += 1;
                    let id = if public {
                        format!("public::{}::{n}", self.node_id)
                    } else {
                        format!("lobby::{n}")
                    };
                    self.lobbies.insert(
                        id.clone(),
                        Lobby {
                            id: id.clone(),
                            code,
                            public,
                            game_id,
                            members: Vec::new(),
                            lasting: false,
                            owner: None,
                        },
                    );
                    let shown = self.lobby_name(&id);
                    self.note(format!(
                        "{shown} made by {}",
                        if name.is_empty() { "a player" } else { &name }
                    ));
                    self.enter(conn, &id, &name, "lobby_created");
                } else {
                    let code = text_of("code").trim().to_ascii_uppercase();
                    let room = text_of("room_id");
                    let found = self
                        .lobbies
                        .values()
                        .find(|l| {
                            (!room.is_empty() && l.id == room)
                                || (!code.is_empty() && l.code == code)
                        })
                        .map(|l| l.id.clone());
                    match found {
                        None => {
                            self.note(format!(
                                "{name} asked for lobby {code}{room}: there is none"
                            ));
                            self.send(conn, error("lobby_not_found", "no such lobby"))
                        }
                        Some(id) if self.lobbies[&id].players() >= self.max => {
                            let shown = self.lobby_name(&id);
                            self.note(format!(
                                "{name} turned away from {shown}: full ({} players)",
                                self.max
                            ));
                            self.send(conn, error("lobby_full", "the lobby is full"))
                        }
                        Some(id) => self.enter(conn, &id, &name, "lobby_info"),
                    }
                }
            }
            "relay" => self.relay(conn, payload.get("data").cloned().unwrap_or(Value::Null)),
            "leave" | "leave_lobby" => self.leave(conn),
            _ => {}
        }
    }

    /// Opens a lobby that stays when empty, with `code` (and listed when `public`): the one a host
    /// who does not play keeps for the others. Its id.
    pub fn open_lasting(&mut self, code: &str, public: bool) -> String {
        let code = code.trim().to_ascii_uppercase();
        let id = if public {
            format!("public::{}::main", self.node_id)
        } else {
            "lobby::main".to_string()
        };
        self.lobbies.insert(
            id.clone(),
            Lobby {
                id: id.clone(),
                code,
                public,
                game_id: "america".into(),
                members: Vec::new(),
                lasting: true,
                owner: None,
            },
        );
        id
    }

    fn enter(&mut self, conn: Conn, id: &str, name: &str, answer: &str) {
        let n = self.random();
        let uid = format!("p_{:010x}", n & 0xFF_FFFF_FFFF);
        let name = if name.is_empty() {
            format!("player{}", n % 1000)
        } else {
            name.to_string()
        };
        let Some(lobby) = self.lobbies.get_mut(id) else {
            return;
        };
        // Two players of one name are told apart, as each one's copy is named after it.
        let mut shown = name.clone();
        let mut k = 2;
        while lobby.members.iter().any(|m| m.name == shown) {
            shown = format!("{name}{k}");
            k += 1;
        }
        lobby.members.push(Member {
            conn,
            uid: uid.clone(),
            name: shown.clone(),
            at: None,
            states: 0,
        });
        // The world's owner: who created it, or the first in a lobby without one. A mod reads
        // `host` on a join as having created the lobby (LinkoArts' Kerosene Multi 1.1.1-linkoarts.3).
        let owns = lobby.owner.is_none();
        if owns {
            lobby.owner = Some(uid.clone());
        }
        let reply = envelope(
            answer,
            json!({
                "lobby_id": lobby.id,
                "code": lobby.code,
                "player_uid": uid,
                "players": lobby.people(),
                "max_players": self.max,
                "host": owns,
            }),
        );
        let others: Vec<Conn> = lobby
            .members
            .iter()
            .filter(|m| m.conn != conn)
            .map(|m| m.conn)
            .collect();
        let count = lobby.members.len();
        let joined = envelope(
            "player_joined",
            json!({ "player": { "player_uid": uid, "username": shown } }),
        );
        let where_ = self.lobby_name(id);
        let max = self.max;
        self.note(format!(
            "{shown} joined {where_} ({count}/{max}){}",
            if owns { ", owns its world" } else { "" }
        ));
        if let Some(p) = self.peers.get_mut(&conn) {
            p.lobby = Some((id.to_string(), uid));
        }
        self.send(conn, reply);
        for other in others {
            self.send(other, joined.clone());
        }
    }

    fn relay(&mut self, conn: Conn, data: Value) {
        let Some((id, _)) = self.peers.get(&conn).and_then(|p| p.lobby.clone()) else {
            return;
        };
        let Some(lobby) = self.lobbies.get_mut(&id) else {
            return;
        };
        let Some(from) = lobby.members.iter().position(|m| m.conn == conn) else {
            return;
        };
        // A position packet: where the player is now, and whether far players skip this one.
        let state = data.get("t").and_then(Value::as_str) == Some("s");
        let mut skip_far = false;
        if state {
            let m = &mut lobby.members[from];
            m.states = m.states.wrapping_add(1);
            skip_far = m.states % FAR_EVERY != 0;
            if let Some(p) = data
                .get("p")
                .and_then(Value::as_array)
                .filter(|p| p.len() == 3)
            {
                let v: Vec<f32> = p.iter().map(|x| x.as_f64().unwrap_or(0.0) as f32).collect();
                m.at = Some([v[0], v[1], v[2]]);
            }
        }
        let sender = &lobby.members[from];
        // A kill (`t` = "k", the killer's id): logged with both names.
        let kill = (data.get("t").and_then(Value::as_str) == Some("k")).then(|| {
            let by = data.get("by").and_then(Value::as_str).unwrap_or_default();
            let killer = lobby
                .members
                .iter()
                .find(|m| m.uid == by)
                .map_or("?", |m| m.name.as_str());
            format!(
                "{killer} killed {} in {}",
                sender.name,
                if lobby.code.is_empty() {
                    &lobby.id
                } else {
                    &lobby.code
                }
            )
        });
        let text = envelope("data_relay", json!({ "from": sender.uid, "data": data }));
        let targets: Vec<Conn> = lobby
            .members
            .iter()
            .filter(|m| m.conn != conn)
            .filter(|m| !(skip_far && far(sender.at, m.at)))
            .map(|m| m.conn)
            .collect();
        for t in targets {
            self.send(t, text.clone());
        }
        if let Some(line) = kill {
            self.note(line);
        }
    }

    /// Takes `conn` out of its lobby (the others are told); an empty lobby is gone.
    pub fn leave(&mut self, conn: Conn) {
        let Some((id, uid)) = self.peers.get_mut(&conn).and_then(|p| p.lobby.take()) else {
            return;
        };
        let Some(lobby) = self.lobbies.get_mut(&id) else {
            return;
        };
        let name = lobby
            .members
            .iter()
            .find(|m| m.uid == uid)
            .map(|m| m.name.clone())
            .unwrap_or_default();
        lobby.members.retain(|m| m.conn != conn);
        let others: Vec<Conn> = lobby.members.iter().map(|m| m.conn).collect();
        // The world's owner left: the next one in owns it now, and is told.
        let mut promoted = None;
        if lobby.owner.as_deref() == Some(uid.as_str()) {
            lobby.owner = lobby.members.first().map(|m| m.uid.clone());
            promoted = lobby.members.first().map(|m| m.conn);
        }
        let next_name = promoted
            .and_then(|c| lobby.members.iter().find(|m| m.conn == c))
            .map(|m| m.name.clone());
        let left_count = others.len();
        let gone = others.is_empty() && !lobby.lasting;
        let where_ = self.lobby_name(&id);
        self.note(format!(
            "{name} left {where_} ({left_count} left){}",
            if gone { ", the lobby is closed" } else { "" }
        ));
        if let Some(next_name) = next_name {
            self.note(format!("{next_name} owns the world of {where_} now"));
        }
        if gone {
            self.lobbies.remove(&id);
        }
        if let Some(next) = promoted {
            self.send(next, envelope("promote", json!({ "role": "host" })));
        }
        let left = envelope(
            "player_left",
            json!({ "player": { "player_uid": uid, "username": name } }),
        );
        for other in others {
            self.send(other, left.clone());
        }
    }

    pub fn disconnect(&mut self, conn: Conn) {
        self.leave(conn);
        self.peers.remove(&conn);
    }
}

fn far(a: Option<[f32; 3]>, b: Option<[f32; 3]>) -> bool {
    match (a, b) {
        (Some(a), Some(b)) => {
            let d = [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
            (d[0] * d[0] + d[1] * d[1] + d[2] * d[2]).sqrt() > FAR
        }
        _ => false,
    }
}

/// A name as it is shown over a player: letters, digits and `_.-`, at most 20.
fn clean_name(name: &str) -> String {
    name.chars()
        .filter(|c| c.is_alphanumeric() || "_.-".contains(*c))
        .take(20)
        .collect()
}

/// `nodes.json` for the mod: this server as its only node, at `url` (`ws://host:port`).
pub fn nodes_json(
    node_id: &str,
    name: &str,
    url: &str,
    max: usize,
    players: usize,
    now: u64,
) -> String {
    json!({
        "success": true,
        "data": {
            "generated_at": now,
            "ttl": 30,
            "nodes": [{
                "id": node_id,
                "name": name,
                "url": url,
                "region": "eu",
                "games": ["generic"],
                "lobby_classes": ["crack"],
                "trust": "official",
                "max_players": max,
                "current_players": players,
                "version": 1,
                "ttl": 30,
            }],
        },
    })
    .to_string()
}

/// The public lobby list the mod's F10 asks for.
pub fn lobbies_json(hub: &Hub, now: u64) -> String {
    let lobbies: Vec<Value> = hub
        .public_lobbies()
        .iter()
        .map(|l| {
            json!({
                "lobby_id": l.id,
                "node_id": hub.node_id,
                "game_id": l.game_id,
                "class": "crack",
                "status": "open",
                "players": l.players(),
                "max_players": hub.max,
                "full": l.players() >= hub.max,
                "region": "eu",
                "version": 1,
            })
        })
        .collect();
    json!({ "success": true, "data": { "generated_at": now, "ttl": 10, "lobbies": lobbies } })
        .to_string()
}

#[cfg(test)]
mod tests {
    use super::*;
    use std::sync::mpsc::{channel, Receiver};

    fn client(hub: &mut Hub, conn: Conn) -> Receiver<String> {
        let (tx, rx) = channel();
        hub.connect(conn, tx);
        hub.message(
            conn,
            &envelope("hello", json!({ "version": 1, "game_id": "america" })),
        );
        assert!(rx.recv().unwrap().contains("hello_ack"));
        rx
    }

    fn op(text: &str) -> (String, Value) {
        let v: Value = serde_json::from_str(text).unwrap();
        (v["op"].as_str().unwrap().to_string(), v["payload"].clone())
    }

    fn drain(rx: &Receiver<String>) -> Vec<(String, Value)> {
        rx.try_iter().map(|t| op(&t)).collect()
    }

    #[test]
    fn the_host_creates_the_lobby_with_its_code_and_friends_join_by_it() {
        let mut hub = Hub::new("home", 30, Some("linko".into()), 7);
        let host = client(&mut hub, 1);
        hub.message(
            1,
            &envelope(
                "create_lobby",
                json!({ "game_id": "america", "max_players": 8, "username": "Host" }),
            ),
        );
        let (o, p) = op(&host.recv().unwrap());
        assert_eq!(o, "lobby_created");
        assert_eq!(p["code"], "LINKO");
        assert_eq!(p["max_players"], 30);

        let friend = client(&mut hub, 2);
        hub.message(
            2,
            &envelope("join", json!({ "code": "linko", "username": "Host" })),
        );
        let (o, p) = op(&friend.recv().unwrap());
        assert_eq!(o, "lobby_info");
        assert_eq!(p["players"].as_array().unwrap().len(), 2);
        // The same name twice is told apart.
        assert_eq!(p["players"][1]["username"], "Host2");
        let (o, _) = op(&host.recv().unwrap());
        assert_eq!(o, "player_joined");
    }

    #[test]
    fn a_relay_reaches_the_others_not_the_sender_and_a_full_lobby_says_so() {
        let mut hub = Hub::new("home", 2, None, 9);
        let a = client(&mut hub, 1);
        hub.message(1, &envelope("create_lobby", json!({ "username": "a" })));
        let code = op(&a.recv().unwrap()).1["code"]
            .as_str()
            .unwrap()
            .to_string();
        let b = client(&mut hub, 2);
        hub.message(
            2,
            &envelope("join", json!({ "code": code, "username": "b" })),
        );
        drain(&a);
        drain(&b);
        hub.message(
            1,
            &envelope(
                "relay",
                json!({ "lobby_id": "x", "data": { "t": "w", "w": ["01"] } }),
            ),
        );
        let got = drain(&b);
        assert_eq!(got.len(), 1);
        assert_eq!(got[0].0, "data_relay");
        assert_eq!(got[0].1["data"]["t"], "w");
        assert!(drain(&a).is_empty());
        let c = client(&mut hub, 3);
        hub.message(3, &envelope("join", json!({ "code": code })));
        assert_eq!(op(&c.recv().unwrap()).1["code"], "lobby_full");
    }

    #[test]
    fn far_players_get_a_quarter_of_the_position_packets_and_near_ones_all() {
        let mut hub = Hub::new("home", 30, None, 3);
        let a = client(&mut hub, 1);
        hub.message(1, &envelope("create_lobby", json!({ "username": "a" })));
        let code = op(&a.recv().unwrap()).1["code"]
            .as_str()
            .unwrap()
            .to_string();
        let near = client(&mut hub, 2);
        let far_one = client(&mut hub, 3);
        for c in [2, 3] {
            hub.message(c, &envelope("join", json!({ "code": code })));
        }
        hub.message(
            2,
            &envelope(
                "relay",
                json!({ "data": { "t": "s", "p": [10.0, 0.0, 0.0] } }),
            ),
        );
        hub.message(
            3,
            &envelope(
                "relay",
                json!({ "data": { "t": "s", "p": [5000.0, 0.0, 0.0] } }),
            ),
        );
        drain(&near);
        drain(&far_one);
        for _ in 0..8 {
            hub.message(
                1,
                &envelope(
                    "relay",
                    json!({ "data": { "t": "s", "p": [0.0, 0.0, 0.0] } }),
                ),
            );
        }
        assert_eq!(drain(&near).len(), 8);
        assert_eq!(drain(&far_one).len(), 8 / FAR_EVERY as usize);
    }

    #[test]
    fn a_player_who_leaves_is_said_and_an_empty_lobby_is_gone() {
        let mut hub = Hub::new("home", 30, None, 5);
        let a = client(&mut hub, 1);
        hub.message(
            1,
            &envelope("create_lobby", json!({ "public": true, "username": "a" })),
        );
        let id = op(&a.recv().unwrap()).1["lobby_id"]
            .as_str()
            .unwrap()
            .to_string();
        assert!(lobbies_json(&hub, 0).contains(&id));
        let b = client(&mut hub, 2);
        hub.message(2, &envelope("join", json!({ "room_id": id })));
        drain(&a);
        hub.disconnect(2);
        assert_eq!(op(&a.recv().unwrap()).0, "player_left");
        drop(b);
        hub.disconnect(1);
        assert_eq!(hub.players(), 0);
        assert!(!lobbies_json(&hub, 0).contains(&id));
    }

    #[test]
    fn a_lasting_lobby_has_no_game_at_the_host_the_first_player_owns_the_world_and_the_next_takes_over(
    ) {
        let mut hub = Hub::new("home", 30, None, 11);
        hub.open_lasting("linko", false);
        let a = client(&mut hub, 1);
        hub.message(
            1,
            &envelope("join", json!({ "code": "LINKO", "username": "a" })),
        );
        let (o, p) = op(&a.recv().unwrap());
        assert_eq!(
            (o.as_str(), p["host"].as_bool()),
            ("lobby_info", Some(true))
        );
        let b = client(&mut hub, 2);
        hub.message(
            2,
            &envelope("join", json!({ "code": "LINKO", "username": "b" })),
        );
        assert_eq!(op(&b.recv().unwrap()).1["host"], false);
        hub.disconnect(1);
        let got = drain(&b);
        assert!(got.iter().any(|(o, _)| o == "player_left"));
        assert!(got
            .iter()
            .any(|(o, p)| o == "promote" && p["role"] == "host"));
        // Empty, it stays open.
        hub.disconnect(2);
        let c = client(&mut hub, 3);
        hub.message(3, &envelope("join", json!({ "code": "LINKO" })));
        assert_eq!(op(&c.recv().unwrap()).1["host"], true);
    }

    #[test]
    fn the_node_list_names_this_server_at_the_address_it_was_asked_on() {
        let text = nodes_json("home", "LinkoArts", "ws://1.2.3.4:7790", 30, 3, 0);
        let v: Value = serde_json::from_str(&text).unwrap();
        assert_eq!(v["data"]["nodes"][0]["url"], "ws://1.2.3.4:7790");
        assert_eq!(v["data"]["nodes"][0]["lobby_classes"][0], "crack");
    }
}
