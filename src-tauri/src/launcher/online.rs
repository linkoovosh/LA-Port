//! The Online page (stage 2 of `LinkoArts-Online-план.md`): LinkoArts' own server, whether it
//! works and who is on it (its `/status`), the player's account there with the Mur-token
//! balance, what the server sells and for how much (`welcome.shop`, MurCHAT's catalogue),
//! «Top up» in MurCHAT, and the online mod a server of ours lets in.

use serde_json::{json, Value};
use std::sync::Mutex;
use std::time::{Duration, Instant};

use super::accounts::{self, ShopItem};
use super::host::{OFFICIAL_ADDRESS, OFFICIAL_NAME, RP_NAME};

/// While the page is open, the official server's `/status` is asked again after this long.
const STATUS_EVERY: Duration = Duration::from_secs(15);

/// MurCHAT's site (its downloads), for «Top up» on a PC without MurCHAT.
const MURCHAT_SITE: &str = "https://linkoarst-murchat.ru/";

/// What «Top up» opens: MurCHAT's own link, which brings its window up (MurCHAT sells the tokens
/// in its shop). MurCHAT takes in only invites by link and shows its window for any other; the
/// shop itself may open by this link once MurCHAT knows it (asked in «Вопросы к протоколу»).
const MURCHAT_TOP_UP: &str = "murchat://tokens";

/// A server's `/status`: asked in the background, kept between the page's asks.
struct Status {
    asked: Option<Instant>,
    busy: bool,
    /// Asked at least once.
    known: bool,
    /// Players and the most it takes; none: it did not answer.
    answer: Option<(u64, u64)>,
}

const UNASKED: Status = Status {
    asked: None,
    busy: false,
    known: false,
    answer: None,
};

/// The official server's and the RP server's, in that order.
static STATUS: Mutex<[Status; 2]> = Mutex::new([UNASKED, UNASKED]);
const OFFICIAL: usize = 0;
const RP: usize = 1;

fn refresh_status(which: usize, address: String, now: bool) {
    {
        let mut all = STATUS.lock().unwrap();
        let s = &mut all[which];
        if s.busy || (!now && s.asked.is_some_and(|at| at.elapsed() < STATUS_EVERY)) {
            return;
        }
        s.busy = true;
        s.asked = Some(Instant::now());
    }
    std::thread::spawn(move || {
        let answer = super::host::status_of(&address);
        let mut all = STATUS.lock().unwrap();
        let s = &mut all[which];
        s.busy = false;
        s.known = true;
        s.answer = answer;
    });
}

fn status_json(which: usize) -> Value {
    let all = STATUS.lock().unwrap();
    let s = &all[which];
    json!({
        "state": if s.answer.is_some() { "up" } else if s.known { "down" } else { "checking" },
        "players": s.answer.map(|a| a.0),
        "max": s.answer.map(|a| a.1),
        "checking": s.busy,
    })
}

/// The prices shown until the server has said its own: the ones agreed for stage 2
/// («Решения владельца (14.12)» and MurCHAT's default for the look). The page's order, too.
const PLANNED: &[(&str, u32)] = &[
    ("character_edit", 50),
    ("spawn_car", 5),
    ("spawn_air", 10),
    ("teleport_place", 5),
    ("teleport_waypoint", 15),
];

/// The price list: the server's own (its catalogue), the known things first in the page's
/// order; until it has said one, the planned prices. And whether it is the server's.
fn prices(shop: &[ShopItem]) -> (Vec<Value>, bool) {
    if shop.is_empty() {
        let planned = PLANNED
            .iter()
            .map(|(id, price)| json!({ "id": id, "title": "", "price": price }))
            .collect();
        return (planned, false);
    }
    let rank = |id: &str| {
        PLANNED
            .iter()
            .position(|(known, _)| *known == id)
            .unwrap_or(PLANNED.len())
    };
    let mut items = shop.to_vec();
    items.sort_by_key(|i| rank(&i.id));
    let items = items
        .iter()
        .map(|i| json!({ "id": i.id, "title": i.title, "price": i.price }))
        .collect();
    (items, true)
}

/// Whether the online mod here is older than what a server of ours lets in, as far as is known:
/// older than the server's `min_release`, or not the newest release when the server has not
/// said one.
fn mod_is_old(installed: Option<&str>, latest: Option<&str>, release: u32, min: u32) -> bool {
    let Some(installed) = installed else {
        return false;
    };
    if min > 0 {
        return release < min;
    }
    latest.is_some_and(|latest| latest != installed)
}

/// The page. `refresh`: `/status` is asked again now. (The account panel on the page asks the
/// server for its welcome and the balance: `online_account`.)
pub(crate) fn view(refresh: bool) -> Value {
    let rp_address = super::host::rp_address();
    refresh_status(OFFICIAL, OFFICIAL_ADDRESS.to_owned(), refresh);
    refresh_status(RP, rp_address.clone(), refresh);
    let account = accounts::account(OFFICIAL_ADDRESS, false).unwrap_or(Value::Null);
    let kept = accounts::kept(OFFICIAL_ADDRESS);
    let (prices, from_server) = prices(&kept.shop);
    let status = status_json(OFFICIAL);
    let rp_kept = accounts::kept(&rp_address);
    let current = super::mods::current_server();
    let mut online_mod = super::mods::online_mod_state();
    let old = mod_is_old(
        online_mod["installed"].as_str(),
        online_mod["latest"].as_str(),
        online_mod["release"].as_u64().unwrap_or(0) as u32,
        kept.min_release,
    );
    online_mod["old"] = json!(old);
    online_mod["min_release"] = json!(kept.min_release);
    json!({
        "server": {
            "name": if kept.server.is_empty() { OFFICIAL_NAME.to_owned() } else { kept.server.clone() },
            "address": OFFICIAL_ADDRESS,
            "status": status,
            // The game is pointed at it (the Mods page's server, or «Where to play?»).
            "chosen": current.as_deref() == Some(OFFICIAL_ADDRESS),
        },
        // LinkoArts' RP server: a server of its own on MurCHAT (`host::rp`).
        "rp_server": {
            "name": if rp_kept.server.is_empty() { RP_NAME.to_owned() } else { rp_kept.server.clone() },
            "address": rp_address.clone(),
            "status": status_json(RP),
            "chosen": current.as_deref() == Some(rp_address.as_str()),
        },
        "account": account,
        "prices": prices,
        "prices_from_server": from_server,
        "mod": online_mod,
    })
}

/// Whether MurCHAT's link (`murchat://`) opens something on this PC: MurCHAT for PC is
/// installed for this Windows user or for all.
#[cfg(windows)]
fn murchat_installed() -> bool {
    use windows_sys::Win32::System::Registry::{
        RegCloseKey, RegOpenKeyExW, HKEY, HKEY_CLASSES_ROOT, KEY_READ,
    };
    let path: Vec<u16> = "murchat\\shell\\open\\command"
        .encode_utf16()
        .chain([0])
        .collect();
    let mut key: HKEY = std::ptr::null_mut();
    // SAFETY: the path is NUL-terminated and outlives the call; the key opened is closed.
    unsafe {
        if RegOpenKeyExW(HKEY_CLASSES_ROOT, path.as_ptr(), 0, KEY_READ, &mut key) != 0 {
            return false;
        }
        RegCloseKey(key);
    }
    true
}

#[cfg(not(windows))]
fn murchat_installed() -> bool {
    false
}

/// «Open MurCHAT» (the window «MurCHAT is not running»): MurCHAT for PC opened by its link when it
/// is installed here; `opened: false` when it is not, for the window to say so.
pub(crate) fn open_murchat() -> Result<Value, String> {
    if !murchat_installed() {
        return Ok(json!({ "opened": false }));
    }
    crate::platform::open_url("murchat://")?;
    Ok(json!({ "opened": true }))
}

/// «Top up»: MurCHAT's window when MurCHAT is here (linked now, or installed), else its site.
/// Which of the two opened (`murchat` or `site`), for the window to say.
pub(crate) fn top_up() -> Result<Value, String> {
    let (linked, _) = super::murchat::game_link();
    if linked || murchat_installed() {
        crate::platform::open_url(MURCHAT_TOP_UP)?;
        Ok(json!({ "opened": "murchat" }))
    } else {
        crate::platform::open_url(MURCHAT_SITE)?;
        Ok(json!({ "opened": "site" }))
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn item(id: &str, price: u32) -> ShopItem {
        ShopItem {
            id: id.into(),
            title: format!("«{id}»"),
            price,
        }
    }

    #[test]
    fn the_servers_prices_win_and_the_planned_ones_stand_in_until_it_says() {
        let (planned, from_server) = prices(&[]);
        assert!(!from_server);
        let planned: Vec<(String, u64)> = planned
            .iter()
            .map(|p| {
                (
                    p["id"].as_str().unwrap().to_owned(),
                    p["price"].as_u64().unwrap(),
                )
            })
            .collect();
        assert_eq!(
            planned,
            [
                ("character_edit", 50),
                ("spawn_car", 5),
                ("spawn_air", 10),
                ("teleport_place", 5),
                ("teleport_waypoint", 15)
            ]
            .map(|(id, p)| (id.to_owned(), p))
        );

        // The catalogue's prices and order of the known things; others after them, kept.
        let (items, from_server) = prices(&[
            item("hat", 3),
            item("teleport_waypoint", 20),
            item("character_edit", 40),
        ]);
        assert!(from_server);
        let ids: Vec<&str> = items.iter().map(|i| i["id"].as_str().unwrap()).collect();
        assert_eq!(ids, ["character_edit", "teleport_waypoint", "hat"]);
        assert_eq!(items[0]["price"], 40);
        assert_eq!(items[2]["title"], "«hat»");
    }

    #[test]
    fn an_old_online_mod_is_told_by_the_servers_least_release_or_the_newest() {
        // None installed: Play gets it (not "old").
        assert!(!mod_is_old(None, Some("v1.1.1-linkoarts.8"), 0, 8));
        // The server says the least it lets in.
        assert!(mod_is_old(Some("v1.1.1-linkoarts.7"), None, 7, 8));
        assert!(!mod_is_old(
            Some("v1.1.1-linkoarts.8"),
            Some("v1.1.1-linkoarts.9"),
            8,
            8
        ));
        // It has not: the newest release is what it wants.
        assert!(mod_is_old(
            Some("v1.1.1-linkoarts.7"),
            Some("v1.1.1-linkoarts.8"),
            7,
            0
        ));
        assert!(!mod_is_old(
            Some("v1.1.1-linkoarts.8"),
            Some("v1.1.1-linkoarts.8"),
            8,
            0
        ));
        assert!(!mod_is_old(Some("v1.1.1-linkoarts.8"), None, 8, 0));
    }
}
