//! The server's network: one TCP port for both the HTTP the mod asks first (`/nodes.json`, the
//! public lobby list) and the WebSocket it then plays over (`/ws`). A thread reads each
//! connection, another writes to it; the lobbies are one [`Hub`] behind a lock.

use super::{lobbies_json, nodes_json, Conn, Hub};
use std::io::{BufRead, BufReader, Read, Write};
use std::net::{Shutdown, TcpListener, TcpStream};
use std::sync::atomic::{AtomicBool, AtomicU64, Ordering};
use std::sync::mpsc::channel;
use std::sync::{Arc, Mutex};
use std::time::{Duration, SystemTime, UNIX_EPOCH};

/// What the server is set up with.
#[derive(Clone, Debug)]
pub struct Settings {
    pub port: u16,
    pub max: usize,
    pub name: String,
    /// The code the host's lobby gets (empty: a random one).
    pub code: String,
    /// The address listened on: every interface for players from outside; `127.0.0.1` for a test
    /// on this PC alone (Windows asks nothing about the firewall then).
    pub bind: String,
    /// The oldest release of LinkoArts' online mod let in ([`super::Hub::min_release`]; 0: any).
    pub min_release: u32,
}

impl Default for Settings {
    fn default() -> Self {
        Settings {
            port: 7790,
            max: 30,
            name: "LinkoArts".into(),
            code: String::new(),
            bind: "0.0.0.0".into(),
            min_release: 0,
        }
    }
}

/// A running server: how many play on it, and a switch to stop it.
pub struct Running {
    pub hub: Arc<Mutex<Hub>>,
    stop: Arc<AtomicBool>,
    port: u16,
}

impl Running {
    pub fn players(&self) -> usize {
        self.hub.lock().map(|h| h.players()).unwrap_or(0)
    }

    pub fn port(&self) -> u16 {
        self.port
    }

    /// Stops taking players and closes the listener (players connected are dropped as their
    /// threads next read).
    pub fn stop(&self) {
        self.stop.store(true, Ordering::Relaxed);
        // Wakes the accept loop.
        let _ = TcpStream::connect(("127.0.0.1", self.port));
    }
}

fn now_secs() -> u64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map(|d| d.as_secs())
        .unwrap_or(0)
}

/// Starts the server on `settings.port` (all interfaces) in threads of its own.
pub fn start(settings: Settings, log: Arc<dyn Fn(&str) + Send + Sync>) -> Result<Running, String> {
    let listener = TcpListener::bind((settings.bind.as_str(), settings.port))
        .map_err(|e| format!("port {} could not be opened: {e}", settings.port))?;
    let code = (!settings.code.trim().is_empty()).then(|| settings.code.clone());
    let seed = now_secs() ^ u64::from(std::process::id()) << 20;
    let mut lasting = Hub::new("linkoarts-host", settings.max, code.clone(), seed);
    lasting.min_release = settings.min_release;
    // A host who does not play: the server keeps the lobby open under its code itself.
    if let Some(code) = &code {
        lasting.open_lasting(code, false);
    }
    let hub = Arc::new(Mutex::new(lasting));
    let stop = Arc::new(AtomicBool::new(false));
    let running = Running {
        hub: hub.clone(),
        stop: stop.clone(),
        port: settings.port,
    };
    log(&format!(
        "server: listening on port {} for up to {} players",
        settings.port, settings.max
    ));
    let next = Arc::new(AtomicU64::new(1));
    std::thread::spawn(move || {
        for stream in listener.incoming() {
            if stop.load(Ordering::Relaxed) {
                break;
            }
            let Ok(stream) = stream else { continue };
            let (hub, settings, log, stop) =
                (hub.clone(), settings.clone(), log.clone(), stop.clone());
            let conn = next.fetch_add(1, Ordering::Relaxed);
            std::thread::spawn(move || {
                let _ = serve(conn, stream, &hub, &settings, &*log, &stop);
            });
        }
        log("server: stopped");
    });
    Ok(running)
}

/// One connection: an HTTP request, or a WebSocket for as long as it lasts.
fn serve(
    conn: Conn,
    stream: TcpStream,
    hub: &Arc<Mutex<Hub>>,
    settings: &Settings,
    log: &(dyn Fn(&str) + Send + Sync),
    stop: &AtomicBool,
) -> Result<(), String> {
    stream.set_nodelay(true).ok();
    stream.set_read_timeout(Some(Duration::from_secs(15))).ok();
    let mut reader = BufReader::new(stream.try_clone().map_err(|e| e.to_string())?);
    let mut first = String::new();
    reader.read_line(&mut first).map_err(|e| e.to_string())?;
    let path = first.split_whitespace().nth(1).unwrap_or("/").to_string();
    let mut host = String::new();
    let mut key = String::new();
    loop {
        let mut line = String::new();
        if reader.read_line(&mut line).map_err(|e| e.to_string())? == 0 {
            break;
        }
        let line = line.trim_end();
        if line.is_empty() {
            break;
        }
        if let Some((k, v)) = line.split_once(':') {
            match k.trim().to_ascii_lowercase().as_str() {
                "host" => host = v.trim().to_string(),
                "sec-websocket-key" => key = v.trim().to_string(),
                _ => {}
            }
        }
    }
    let mut out = stream;
    if path.starts_with("/ws") && !key.is_empty() {
        return websocket(conn, reader, out, &key, hub, log, stop);
    }
    let body = if path.starts_with("/nodes.json") {
        let host = if host.is_empty() {
            format!("127.0.0.1:{}", settings.port)
        } else {
            host
        };
        let players = hub.lock().map(|h| h.players()).unwrap_or(0);
        Some(nodes_json(
            "linkoarts-host",
            &settings.name,
            &format!("ws://{host}"),
            settings.max,
            players,
            now_secs(),
        ))
    } else if path.starts_with("/v1/online/lobbies") {
        hub.lock().ok().map(|h| lobbies_json(&h, now_secs()))
    } else if path == "/" || path.starts_with("/status") {
        let players = hub.lock().map(|h| h.players()).unwrap_or(0);
        Some(format!(
            r#"{{"success":true,"server":"linkoarts","players":{players},"max":{}}}"#,
            settings.max
        ))
    } else {
        None
    };
    let (status, body) = match body {
        Some(b) => ("200 OK", b),
        None => ("404 Not Found", r#"{"success":false}"#.to_string()),
    };
    let reply = format!(
        "HTTP/1.1 {status}\r\nContent-Type: application/json\r\nContent-Length: {}\r\nConnection: close\r\n\r\n{body}",
        body.len()
    );
    out.write_all(reply.as_bytes()).map_err(|e| e.to_string())?;
    let _ = out.shutdown(Shutdown::Both);
    Ok(())
}

/// The `Sec-WebSocket-Accept` for a key.
pub fn accept_key(key: &str) -> String {
    let mut ctx = ring::digest::Context::new(&ring::digest::SHA1_FOR_LEGACY_USE_ONLY);
    ctx.update(key.as_bytes());
    ctx.update(b"258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    base64(ctx.finish().as_ref())
}

/// Standard base64 with padding (the handshake's only use of it).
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

/// A server frame: unmasked, final.
pub fn frame(opcode: u8, data: &[u8]) -> Vec<u8> {
    let mut f = vec![0x80 | opcode];
    match data.len() {
        n if n < 126 => f.push(n as u8),
        n if n <= 0xFFFF => {
            f.push(126);
            f.extend_from_slice(&(n as u16).to_be_bytes());
        }
        n => {
            f.push(127);
            f.extend_from_slice(&(n as u64).to_be_bytes());
        }
    }
    f.extend_from_slice(data);
    f
}

/// The largest message a player may send (a state packet is a few hundred bytes).
const MAX_MESSAGE: usize = 256 * 1024;

/// Reads one frame: its opcode, whether it is the last of its message, and its (unmasked) data.
pub fn read_frame(r: &mut impl Read) -> Result<(u8, bool, Vec<u8>), String> {
    let mut h = [0u8; 2];
    r.read_exact(&mut h).map_err(|e| e.to_string())?;
    let fin = h[0] & 0x80 != 0;
    let opcode = h[0] & 0x0F;
    let masked = h[1] & 0x80 != 0;
    let mut len = u64::from(h[1] & 0x7F);
    if len == 126 {
        let mut b = [0u8; 2];
        r.read_exact(&mut b).map_err(|e| e.to_string())?;
        len = u64::from(u16::from_be_bytes(b));
    } else if len == 127 {
        let mut b = [0u8; 8];
        r.read_exact(&mut b).map_err(|e| e.to_string())?;
        len = u64::from_be_bytes(b);
    }
    if len as usize > MAX_MESSAGE {
        return Err("message too big".into());
    }
    let mut mask = [0u8; 4];
    if masked {
        r.read_exact(&mut mask).map_err(|e| e.to_string())?;
    }
    let mut data = vec![0u8; len as usize];
    r.read_exact(&mut data).map_err(|e| e.to_string())?;
    if masked {
        for (i, b) in data.iter_mut().enumerate() {
            *b ^= mask[i % 4];
        }
    }
    Ok((opcode, fin, data))
}

fn websocket(
    conn: Conn,
    mut reader: BufReader<TcpStream>,
    mut out: TcpStream,
    key: &str,
    hub: &Arc<Mutex<Hub>>,
    log: &(dyn Fn(&str) + Send + Sync),
    stop: &AtomicBool,
) -> Result<(), String> {
    let accept = accept_key(key);
    let reply = format!(
        "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: {accept}\r\n\r\n"
    );
    out.write_all(reply.as_bytes()).map_err(|e| e.to_string())?;
    // A player who says nothing for this long is gone (the mod pings every 20 s).
    reader
        .get_ref()
        .set_read_timeout(Some(Duration::from_secs(60)))
        .ok();
    let (tx, rx) = channel::<String>();
    let mut writer = out.try_clone().map_err(|e| e.to_string())?;
    std::thread::spawn(move || {
        for text in rx {
            if writer.write_all(&frame(1, text.as_bytes())).is_err() {
                break;
            }
        }
        let _ = writer.shutdown(Shutdown::Both);
    });
    if let Ok(mut h) = hub.lock() {
        h.connect(conn, tx);
    }
    let peer = out
        .peer_addr()
        .map(|a| a.ip().to_string())
        .unwrap_or_default();
    log(&format!("server: player connected from {peer}"));
    let mut message: Vec<u8> = Vec::new();
    let result = loop {
        if stop.load(Ordering::Relaxed) {
            break Ok(());
        }
        let (opcode, fin, data) = match read_frame(&mut reader) {
            Ok(f) => f,
            Err(e) => break Err(e),
        };
        match opcode {
            0x8 => break Ok(()),
            0x9 => {
                let _ = out.write_all(&frame(0xA, &data));
            }
            0xA => {}
            0x1 | 0x0 => {
                message.extend_from_slice(&data);
                if message.len() > MAX_MESSAGE {
                    break Err("message too big".into());
                }
                if fin {
                    let text = String::from_utf8_lossy(&message).to_string();
                    message.clear();
                    let notes = match hub.lock() {
                        Ok(mut h) => {
                            h.message(conn, &text);
                            h.take_notes()
                        }
                        Err(_) => Vec::new(),
                    };
                    for n in notes {
                        log(&format!("server: {n}"));
                    }
                }
            }
            _ => {}
        }
    };
    let (notes, players) = match hub.lock() {
        Ok(mut h) => {
            h.disconnect(conn);
            (h.take_notes(), h.players())
        }
        Err(_) => (Vec::new(), 0),
    };
    for n in notes {
        log(&format!("server: {n}"));
    }
    match &result {
        Ok(()) => log(&format!(
            "server: player from {peer} disconnected ({players} on the server)"
        )),
        Err(why) => log(&format!(
            "server: player from {peer} dropped: {why} ({players} on the server)"
        )),
    }
    let _ = out.shutdown(Shutdown::Both);
    result
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_accept_key_is_the_one_rfc_6455_gives() {
        assert_eq!(
            accept_key("dGhlIHNhbXBsZSBub25jZQ=="),
            "s3pPLMBiTxaQ9kYGzzhZRbK+xOo="
        );
    }

    #[test]
    fn frames_go_out_and_masked_ones_come_back_in() {
        assert_eq!(frame(1, b"hi"), vec![0x81, 2, b'h', b'i']);
        let long = vec![b'x'; 300];
        let f = frame(1, &long);
        assert_eq!(&f[..4], &[0x81, 126, 1, 44]);
        // A client's masked "hi".
        let mask = [1u8, 2, 3, 4];
        let wire = [
            0x81,
            0x80 | 2,
            mask[0],
            mask[1],
            mask[2],
            mask[3],
            b'h' ^ 1,
            b'i' ^ 2,
        ];
        let (op, fin, data) = read_frame(&mut &wire[..]).unwrap();
        assert_eq!((op, fin, data), (1, true, b"hi".to_vec()));
    }
}
