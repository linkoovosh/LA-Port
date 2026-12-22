//! The Keys page («Раскладка»): every key the player presses in LinkoArts build, in one place.
//!
//! * The game's controls: the build's `controls.ini` (`VICTORY_CONTROLS_INI`, F10 → Controls),
//!   read and written the way larp does (`larp-hle` `modules/gameinput/mouse.rs`: its `CONTROLS`,
//!   `CLASSIC_PRESET`, `parse_vk`, `vk_name`, `upsert_ini_key`). A key changed here makes the
//!   layout Custom, as a change in F10 does; a Classic PC layout is written out in full first.
//! * Our mods' keys: Kerosene's hotkeys (`mods\Kerosene\settings.ini`) and the online mod's
//!   (`mods\Multi\settings.ini`), changeable; the build's own (F5-F10, Home, T), VISE's menu,
//!   Modmee's editor and the RP server's "hold E" at a place, which cannot be changed here.
//! * The nitro: the online mod's (`mods\Multi\settings.ini` `nitro`, `nitro_key`), in single player,
//!   a lobby and the RP; launcher 0.8.25's VISE script (`linkoarts_nitro.luau`) is taken out.
//! * VISE's own example scripts when one was put in `runner\scripts` by hand.
//!
//! The window finds the clashes (`src/lib/keymap.ts`): a key two things use at the same time.

use std::collections::BTreeMap;
use std::path::{Path, PathBuf};

use serde::{Deserialize, Serialize};
use serde_json::{json, Value};

/// When a binding acts: always, on foot, at the wheel, in a pilot's seat.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub(crate) enum When {
    Any,
    Foot,
    Car,
    Air,
}

impl When {
    fn as_str(self) -> &'static str {
        match self {
            When::Any => "any",
            When::Foot => "foot",
            When::Car => "car",
            When::Air => "air",
        }
    }
}

/// One control of larp's `controls.ini`, by its key there (named by the pad button it presses).
pub(crate) struct GameControl {
    pub id: &'static str,
    pub aliases: &'static [&'static str],
    /// The built-in key (the Modern PC layout), as larp's `CONTROLS` has it.
    pub default_text: &'static str,
    /// The Keys page's group.
    pub group: &'static str,
    pub when: When,
}

const fn control(
    id: &'static str,
    aliases: &'static [&'static str],
    default_text: &'static str,
    group: &'static str,
    when: When,
) -> GameControl {
    GameControl {
        id,
        aliases,
        default_text,
        group,
        when,
    }
}

/// larp's `CONTROLS` (LinkoArts build 0.48.31), in its order, with the page's groups.
pub(crate) const GAME: &[GameControl] = &[
    control("move_up", &["moveup"], "W", "move", When::Any),
    control("move_down", &["movedown"], "S", "move", When::Any),
    control("move_left", &["moveleft"], "A", "move", When::Any),
    control("move_right", &["moveright"], "D", "move", When::Any),
    control("sprint", &["a"], "Shift", "move", When::Any),
    control("jump", &["x"], "Space", "act", When::Any),
    control("reload", &["b"], "R", "move", When::Any),
    control("enter_vehicle", &["y"], "F", "act", When::Any),
    control("interact", &[], "E", "act", When::Any),
    control("weapon_wheel", &["lb"], "Tab", "fight", When::Any),
    control("cover", &["rb"], "Q", "fight", When::Any),
    control("crouch", &["ls"], "Ctrl", "move", When::Any),
    control("look_behind", &["rs"], "C", "act", When::Any),
    control("focus", &[], "CapsLock", "act", When::Any),
    control("menu", &["start"], "Esc", "menus", When::Any),
    control("view", &["back", "select"], "V", "menus", When::Any),
    control("dpad_up", &["dpadup"], "Up", "menus", When::Any),
    control("dpad_down", &["dpaddown"], "Down", "menus", When::Any),
    control("dpad_left", &["dpadleft"], "Left", "menus", When::Any),
    control("dpad_right", &["dpadright"], "Right", "menus", When::Any),
    control("shoot_key", &["rt"], "X", "fight", When::Any),
    control("aim_key", &["lt"], "Z", "fight", When::Any),
    control("handbrake", &[], "Space", "car", When::Car),
    control(
        "right_stick_mouse",
        &["rightstickmouse"],
        "Alt",
        "camera",
        When::Any,
    ),
    control(
        "right_stick_up",
        &["rightstickup"],
        "I",
        "camera",
        When::Any,
    ),
    control(
        "right_stick_down",
        &["rightstickdown"],
        "K",
        "camera",
        When::Any,
    ),
    control(
        "right_stick_left",
        &["rightstickleft"],
        "J",
        "camera",
        When::Any,
    ),
    control(
        "right_stick_right",
        &["rightstickright"],
        "L",
        "camera",
        When::Any,
    ),
    control("walk", &[], "none", "move", When::Any),
    control("horn", &[], "G", "car", When::Car),
    control("radio_wheel", &[], "none", "car", When::Car),
    control("headlights", &[], "H", "car", When::Car),
    // Build 0.48.36: the hit out of the vehicle (the pad's X at the wheel) has a row of its own;
    // the headlights' key presses B, the game's real headlights.
    control("vehicle_melee", &[], "B", "car", When::Car),
    control("nitrous", &[], "N", "car", When::Car),
    control("left_stick_drag", &[], "none", "camera", When::Any),
    control("right_stick_drag", &[], "none", "camera", When::Any),
    control(
        "flight_throttle_up",
        &["flightthrottleup"],
        "none",
        "air",
        When::Air,
    ),
    control(
        "flight_throttle_down",
        &["flightthrottledown"],
        "none",
        "air",
        When::Air,
    ),
    control(
        "flight_yaw_left",
        &["flightyawleft"],
        "none",
        "air",
        When::Air,
    ),
    control(
        "flight_yaw_right",
        &["flightyawright"],
        "none",
        "air",
        When::Air,
    ),
    control(
        "flight_pitch_down",
        &["flightpitchdown"],
        "none",
        "air",
        When::Air,
    ),
    control(
        "flight_pitch_up",
        &["flightpitchup"],
        "none",
        "air",
        When::Air,
    ),
    control(
        "flight_roll_left",
        &["flightrollleft"],
        "none",
        "air",
        When::Air,
    ),
    control(
        "flight_roll_right",
        &["flightrollright"],
        "none",
        "air",
        When::Air,
    ),
    control("flight_fire", &["flightfire"], "none", "air", When::Air),
    control("flight_gear", &["flightgear"], "none", "air", When::Air),
];

/// larp's `CLASSIC_PRESET`: the Classic PC layout (larp's default), as it writes it.
pub(crate) const CLASSIC: &[(&str, &str)] = &[
    ("move_up", "W"),
    ("move_down", "S"),
    ("move_left", "A"),
    ("move_right", "D"),
    ("walk", "G"),
    ("sprint", "SPACE"),
    ("jump", "B"),
    ("crouch", "SHIFT"),
    ("reload", "CTRL"),
    ("enter_vehicle", "F, E"),
    ("interact", "none"),
    ("weapon_wheel", "TAB"),
    ("cover", "Q, MOUSE3"),
    ("look_behind", "C"),
    ("focus", "CAPSLOCK"),
    ("confirm", "ENTER"),
    ("cancel", "BACKSPACE"),
    ("view", "V, M"),
    ("menu", "ESC"),
    ("pause", "P"),
    ("map", "none"),
    ("dpad_up", "UP, T"),
    ("dpad_down", "DOWN"),
    ("dpad_left", "LEFT"),
    ("dpad_right", "RIGHT"),
    ("aim_key", "Z"),
    ("shoot_key", "X"),
    ("handbrake", "SPACE"),
    ("right_stick_mouse", "ALT"),
    ("horn", "G"),
    ("radio_wheel", "Q"),
    ("headlights", "H"),
    ("vehicle_melee", "B"),
    ("nitrous", "N"),
    ("left_stick_drag", "MOUSE4"),
    ("right_stick_drag", "R, MOUSE5"),
    ("flight_throttle_up", "W, NUMADD"),
    ("flight_throttle_down", "S, NUMSUBTRACT"),
    ("flight_yaw_left", "A, NUM7"),
    ("flight_yaw_right", "D, NUM9"),
    ("flight_pitch_down", "NUM8, I"),
    ("flight_pitch_up", "NUM5, K"),
    ("flight_roll_left", "NUM4, J"),
    ("flight_roll_right", "NUM6, L"),
    ("flight_fire", "SPACE, NUM0"),
    ("flight_gear", "G"),
];

/// The other binding lines larp knows (`INI_ONLY_BINDINGS`): no row of their own.
pub(crate) const INI_ONLY: &[&str] = &["melee", "confirm", "cancel", "pause", "map"];

pub(crate) fn game_control(id: &str) -> Option<&'static GameControl> {
    GAME.iter().find(|c| c.id == id)
}

/// A key's virtual-key code from larp's name for it (its `parse_vk`).
pub(crate) fn larp_vk(name: &str) -> Option<u16> {
    let s = name.trim().to_ascii_uppercase();
    if s.len() == 1 {
        let b = s.as_bytes()[0];
        if b.is_ascii_alphanumeric() {
            return Some(u16::from(b));
        }
    }
    if let Some(hex) = s.strip_prefix("0X") {
        return u8::from_str_radix(hex, 16).ok().map(u16::from);
    }
    if let Some(n) = s.strip_prefix('F').and_then(|n| n.parse::<u16>().ok()) {
        if (1..=12).contains(&n) {
            return Some(0x6F + n);
        }
    }
    for prefix in ["NUMPAD", "NUM"] {
        if let Some(d) = s.strip_prefix(prefix).and_then(|n| n.parse::<u16>().ok()) {
            if d <= 9 && s.len() == prefix.len() + 1 {
                return Some(0x60 + d);
            }
        }
    }
    Some(match s.as_str() {
        "MOUSE1" | "LMB" | "LEFTMOUSE" => 0x01,
        "MOUSE2" | "RMB" | "RIGHTMOUSE" => 0x02,
        "MOUSE3" | "MMB" => 0x04,
        "MOUSE4" | "XBUTTON1" => 0x05,
        "MOUSE5" | "XBUTTON2" => 0x06,
        "SPACE" | "SPACEBAR" => 0x20,
        "SHIFT" => 0x10,
        "LSHIFT" | "LEFT_SHIFT" | "LEFTSHIFT" => 0xA0,
        "RSHIFT" | "RIGHT_SHIFT" | "RIGHTSHIFT" => 0xA1,
        "CTRL" | "CNTRL" | "CONTROL" => 0x11,
        "LCTRL" | "LCONTROL" | "LEFT_CTRL" | "LEFTCTRL" => 0xA2,
        "RCTRL" | "RCONTROL" | "RIGHT_CTRL" | "RIGHTCTRL" => 0xA3,
        "ALT" | "MENU" => 0x12,
        "LALT" | "LMENU" | "LEFT_ALT" | "LEFTALT" => 0xA4,
        "RALT" | "RMENU" | "RIGHT_ALT" | "RIGHTALT" => 0xA5,
        "TAB" => 0x09,
        "ENTER" | "RETURN" => 0x0D,
        "ESC" | "ESCAPE" => 0x1B,
        "BACKSPACE" | "BACK" => 0x08,
        "UP" | "ARROW_UP" => 0x26,
        "DOWN" | "ARROW_DOWN" => 0x28,
        "LEFT" | "ARROW_LEFT" => 0x25,
        "RIGHT" | "ARROW_RIGHT" => 0x27,
        "CAPSLOCK" | "CAPS" => 0x14,
        "INSERT" | "INS" => 0x2D,
        "DELETE" | "DEL" => 0x2E,
        "HOME" => 0x24,
        "END" => 0x23,
        "PAGEUP" | "PGUP" => 0x21,
        "PAGEDOWN" | "PGDN" => 0x22,
        "NUMMULTIPLY" | "NUMPADMULTIPLY" | "NUM*" => 0x6A,
        "NUMADD" | "NUMPADADD" | "NUMPLUS" | "NUM+" => 0x6B,
        "NUMSUBTRACT" | "NUMPADSUBTRACT" | "NUMMINUS" | "NUM-" => 0x6D,
        "NUMDECIMAL" | "NUMPADDECIMAL" | "NUM." => 0x6E,
        "NUMDIVIDE" | "NUMPADDIVIDE" | "NUM/" => 0x6F,
        "MINUS" | "-" => 0xBD,
        "EQUALS" | "PLUS" | "=" => 0xBB,
        "COMMA" | "," => 0xBC,
        "PERIOD" | "DOT" | "." => 0xBE,
        "SLASH" | "/" => 0xBF,
        "SEMICOLON" | ";" => 0xBA,
        "LBRACKET" | "[" => 0xDB,
        "RBRACKET" | "]" => 0xDD,
        "BACKSLASH" | "\\" => 0xDC,
        "GRAVE" | "TILDE" | "`" => 0xC0,
        "QUOTE" | "'" => 0xDE,
        _ => return None,
    })
}

/// larp's name for a key (its `vk_name`), none for a code it cannot name.
pub(crate) fn larp_name(vk: u16) -> Option<String> {
    let b = u8::try_from(vk).ok().filter(|b| *b != 0)?;
    if b.is_ascii_uppercase() || b.is_ascii_digit() {
        return Some((b as char).to_string());
    }
    Some(
        match b {
            0x01 => "Mouse1",
            0x02 => "Mouse2",
            0x04 => "Mouse3",
            0x05 => "Mouse4",
            0x06 => "Mouse5",
            0x20 => "Space",
            0x10 => "Shift",
            0xA0 => "LShift",
            0xA1 => "RShift",
            0x11 => "Ctrl",
            0xA2 => "LCtrl",
            0xA3 => "RCtrl",
            0x12 => "Alt",
            0xA4 => "LAlt",
            0xA5 => "RAlt",
            0x09 => "Tab",
            0x0D => "Enter",
            0x1B => "Esc",
            0x08 => "Backspace",
            0x26 => "Up",
            0x28 => "Down",
            0x25 => "Left",
            0x27 => "Right",
            0x14 => "CapsLock",
            0x2D => "Insert",
            0x2E => "Delete",
            0x24 => "Home",
            0x23 => "End",
            0x21 => "PageUp",
            0x22 => "PageDown",
            0x70..=0x7B => return Some(format!("F{}", b - 0x6F)),
            0x60..=0x69 => return Some(format!("Num{}", b - 0x60)),
            0x6A => "NumMultiply",
            0x6B => "NumAdd",
            0x6D => "NumSubtract",
            0x6E => "NumDecimal",
            0x6F => "NumDivide",
            0xBD => "Minus",
            0xBB => "Equals",
            0xBC => "Comma",
            0xBE => "Period",
            0xBF => "Slash",
            0xBA => "Semicolon",
            0xDB => "LBracket",
            0xDD => "RBracket",
            0xDC => "Backslash",
            0xC0 => "Grave",
            0xDE => "Quote",
            _ => return None,
        }
        .to_owned(),
    )
}

/// A binding's keys (`F, E` → F and E; `none` → none); names larp does not know are left out.
fn keys_of(text: &str) -> Vec<u16> {
    let t = text.trim();
    if t.eq_ignore_ascii_case("none") || t.eq_ignore_ascii_case("unbound") || t.is_empty() {
        return Vec::new();
    }
    let mut keys: Vec<u16> = Vec::new();
    for vk in t.split(',').filter_map(larp_vk) {
        if !keys.contains(&vk) {
            keys.push(vk);
        }
    }
    keys
}

/// `controls.ini`'s lines as larp reads them: `key = value`, the key lowercased, comments and
/// sections left out, a later line over an earlier one.
pub(crate) fn entries(text: &str) -> BTreeMap<String, String> {
    let mut out = BTreeMap::new();
    for raw in text.trim_start_matches('\u{feff}').lines() {
        let code = raw.split([';', '#']).next().unwrap_or("").trim();
        if code.is_empty() || code.starts_with('[') {
            continue;
        }
        if let Some((key, value)) = code.split_once('=') {
            out.insert(key.trim().to_ascii_lowercase(), value.trim().to_owned());
        }
    }
    out
}

fn binding_names() -> impl Iterator<Item = &'static str> {
    GAME.iter()
        .flat_map(|c| std::iter::once(c.id).chain(c.aliases.iter().copied()))
        .chain(INI_ONLY.iter().copied())
}

/// The layout the file is (larp's `infer_profile`, simplified): `classic` when it names Classic PC
/// or has no binding line at all, `modern` when it names Modern PC and has none, else `custom`
/// (a layout of the player's own: its lines, the built-in keys for the rest).
pub(crate) fn layout(text: &str) -> &'static str {
    let e = entries(text);
    let has_bindings = binding_names().any(|n| e.contains_key(n));
    match e.get("profile").map(|p| p.to_ascii_lowercase()).as_deref() {
        Some("classic") | Some("gta5") | None if !has_bindings => "classic",
        Some("modern") | Some("default") if !has_bindings => "modern",
        _ => "custom",
    }
}

/// A control's key text in the file: its own line (or an alias's), else the layout's.
fn binding_text(e: &BTreeMap<String, String>, layout: &str, c: &GameControl) -> String {
    if let Some(v) = std::iter::once(c.id)
        .chain(c.aliases.iter().copied())
        .find_map(|n| e.get(n))
    {
        return v.clone();
    }
    if layout == "classic" {
        if let Some((_, v)) = CLASSIC.iter().find(|(k, _)| *k == c.id) {
            return (*v).to_owned();
        }
    }
    c.default_text.to_owned()
}

/// Every control's keys in `text` (a `controls.ini`), with the layout it is.
pub(crate) fn game_keys(text: &str) -> (&'static str, Vec<(&'static GameControl, Vec<u16>)>) {
    let e = entries(text);
    let layout = layout(text);
    let list = GAME
        .iter()
        .map(|c| (c, keys_of(&binding_text(&e, layout, c))))
        .collect();
    (layout, list)
}

/// larp's `upsert_ini_key`: `key = value` in place of its line (and of its aliases' lines), or
/// added at the end; comments, sections and the other lines kept.
pub(crate) fn upsert(text: &str, key: &str, aliases: &[&str], value: &str) -> String {
    let target =
        |k: &str| k.eq_ignore_ascii_case(key) || aliases.iter().any(|a| k.eq_ignore_ascii_case(a));
    let eol = if text.contains("\r\n") { "\r\n" } else { "\n" };
    let mut out: Vec<String> = Vec::new();
    let mut replaced = false;
    for raw in text.trim_start_matches('\u{feff}').lines() {
        let code = raw.trim().split([';', '#']).next().unwrap_or("").trim();
        let ours = !code.is_empty()
            && !code.starts_with('[')
            && code
                .split_once('=')
                .is_some_and(|(lhs, _)| target(lhs.trim()));
        if ours {
            if !replaced {
                out.push(format!("{key} = {value}"));
                replaced = true;
            }
            continue;
        }
        out.push(raw.to_owned());
    }
    if !replaced {
        if out.is_empty() {
            out.push(
                "# Mouse & Keyboard controls for larp (editable live via F10 -> Controls)"
                    .to_owned(),
            );
        }
        out.push(format!("{key} = {value}"));
    }
    let mut joined = out.join(eol);
    joined.push_str(eol);
    if text.starts_with('\u{feff}') {
        joined.insert(0, '\u{feff}');
    }
    joined
}

/// `text` with the control `id` on `keys` (none: unbound), the layout Custom as a change in F10
/// makes it. A Classic PC layout is written out first, so every other key stays where it was.
pub(crate) fn with_game_key(text: &str, id: &str, keys: &[u16]) -> Result<String, String> {
    let c = game_control(id).ok_or_else(|| format!("{id} is not a control of the game"))?;
    let names: Vec<String> = keys
        .iter()
        .map(|vk| {
            larp_name(*vk).ok_or_else(|| {
                let code = format!("0x{vk:02X}");
                msg!("The game cannot use the key {code}.")
            })
        })
        .collect::<Result<_, _>>()?;
    let mut out = text.to_owned();
    if layout(text) == "classic" {
        for (key, value) in CLASSIC {
            let aliases = game_control(key).map_or(&[][..], |c| c.aliases);
            out = upsert(&out, key, aliases, value);
        }
    }
    let value = if names.is_empty() {
        "none".to_owned()
    } else {
        names.join(", ")
    };
    out = upsert(&out, c.id, c.aliases, &value);
    Ok(upsert(&out, "profile", &[], "custom"))
}

// ---------------------------------------------------------------------------------------------
// Our mods' keys.

/// A key of a mod's own settings file the page can change.
struct ModKey {
    id: &'static str,
    /// The mod (the Mods page's id).
    owner: &'static str,
    /// Its file under the package's `mods` folder, and the line's key.
    file: &'static str,
    key: &'static str,
    /// Its key when the file has none (the launcher's, else the mod's own).
    default: u16,
    modes: &'static [&'static str],
    when: When,
    /// Whether a mod key may be none.
    may_be_none: bool,
}

const SOLO: &[&str] = &["solo"];
const RP: &[&str] = &["rp"];
const SERVERS: &[&str] = &["online", "rp"];
const EVERYWHERE: &[&str] = &["solo", "online", "rp"];

/// Kerosene's hotkeys as the launcher gives them (mods.rs `KEROSENE_KEYS`): its menu is locked on
/// our servers, so its keys count in single player. The online mod's: on servers.
const MOD_KEYS: &[ModKey] = &[
    ModKey {
        id: "kerosene.menu",
        owner: "kerosene",
        file: "Kerosene/settings.ini",
        key: "menu_key",
        default: 0x74,
        modes: SOLO,
        when: When::Any,
        may_be_none: false,
    },
    ModKey {
        id: "kerosene.ghost",
        owner: "kerosene",
        file: "Kerosene/settings.ini",
        key: "ghost_key",
        default: 0x21,
        modes: SOLO,
        when: When::Any,
        may_be_none: true,
    },
    ModKey {
        id: "kerosene.noclip",
        owner: "kerosene",
        file: "Kerosene/settings.ini",
        key: "noclip_key",
        default: 0x7A,
        modes: SOLO,
        when: When::Any,
        may_be_none: true,
    },
    ModKey {
        id: "kerosene.first_person",
        owner: "kerosene",
        file: "Kerosene/settings.ini",
        key: "first_person_key",
        default: 0x7B,
        modes: SOLO,
        when: When::Any,
        may_be_none: true,
    },
    ModKey {
        id: "kerosene.clean",
        owner: "kerosene",
        file: "Kerosene/settings.ini",
        key: "clean_key",
        default: 0x23,
        modes: SOLO,
        when: When::Any,
        may_be_none: true,
    },
    ModKey {
        id: "multi.hud",
        owner: "kerosene-multi",
        file: "Multi/settings.ini",
        key: "hud_key",
        default: 0x72,
        modes: SERVERS,
        when: When::Any,
        may_be_none: true,
    },
    ModKey {
        id: "multi.players",
        owner: "kerosene-multi",
        file: "Multi/settings.ini",
        key: "players_key",
        default: 0x12,
        modes: SERVERS,
        when: When::Any,
        may_be_none: true,
    },
    // The RP's one key for the hurt (asked for by the medics, 22.12): held beside one lying, it
    // looks them over, gives first aid, lifts them, takes a stretcher, a bed; held on oneself, it
    // presses one's own wound; a medic sitting in the ambulance loads the one on the stretcher
    // with it, so it is not a key on foot only; held over one's own work, it stops it. Empty in
    // settings.ini: the server's, Y (Kerosene Multi `config.rs` `aid_key`, `rpems::key_of`;
    // server `ems.rs` `AID_KEY`).
    ModKey {
        id: "multi.aid",
        owner: "kerosene-multi",
        file: "Multi/settings.ini",
        key: "aid_key",
        default: 0x59,
        modes: RP,
        when: When::Any,
        may_be_none: false,
    },
];

/// Kerosene's names for the keys it takes as hotkeys (its `kKeyNames`): F1-F12, letters but W A
/// S D, digits, a few others.
fn kerosene_name(vk: u16) -> Option<String> {
    let b = u8::try_from(vk).ok()?;
    if ((b'B'..=b'Z').contains(&b) && !matches!(b, b'W' | b'S' | b'D')) || b.is_ascii_digit() {
        return Some((b as char).to_string());
    }
    Some(
        match vk {
            0x70..=0x7B => return Some(format!("F{}", vk - 0x6F)),
            0x2D => "Insert",
            0x24 => "Home",
            0x23 => "End",
            0x21 => "Page Up",
            0x22 => "Page Down",
            0x2E => "Delete",
            0x6A => "Num *",
            0x6F => "Num /",
            0x6D => "Num -",
            0x6B => "Num +",
            0x91 => "Scroll Lock",
            0x13 => "Pause",
            0x69 => "Num 9",
            0x6E => "Num .",
            0xBA => ";",
            0xDE => "'",
            0xBC => ",",
            0xBE => ".",
            0xBF => "/",
            0xDB => "[",
            0xDD => "]",
            0xBB => "=",
            _ => return None,
        }
        .to_owned(),
    )
}

fn kerosene_vk(name: &str) -> Option<u16> {
    let n = name.trim();
    if let Some(hex) = n.strip_prefix("0x").or_else(|| n.strip_prefix("0X")) {
        return u16::from_str_radix(hex, 16)
            .ok()
            .filter(|vk| kerosene_name(*vk).is_some());
    }
    (1..=0xFE).find(|vk| kerosene_name(*vk).is_some_and(|k| k.eq_ignore_ascii_case(n)))
}

/// The online mod's name for a key (its `config::key_code` reads it back): the side of Shift,
/// Ctrl or Alt is not told apart.
fn multi_name(vk: u16) -> Option<String> {
    let b = u8::try_from(vk).ok().filter(|b| *b != 0)?;
    if b.is_ascii_uppercase() || (b'1'..=b'9').contains(&b) {
        return Some((b as char).to_ascii_lowercase().to_string());
    }
    Some(
        match vk {
            0x70..=0x7B => return Some(format!("f{}", vk - 0x6F)),
            0x12 | 0xA4 | 0xA5 => "alt",
            0x10 | 0xA0 | 0xA1 => "shift",
            0x11 | 0xA2 | 0xA3 => "ctrl",
            0x09 => "tab",
            0x20 => "space",
            0x2D => "insert",
            0x2E => "delete",
            0x24 => "home",
            0x23 => "end",
            0x21 => "pageup",
            0x22 => "pagedown",
            0x13 => "pause",
            _ => return Some(format!("0x{vk:02x}")),
        }
        .to_owned(),
    )
}

fn multi_vk(name: &str) -> Option<u16> {
    let n = name.trim().to_ascii_lowercase();
    if let Some(hex) = n.strip_prefix("0x") {
        return u16::from_str_radix(hex, 16).ok().filter(|vk| *vk != 0);
    }
    (1..=0xFE).find(|vk| multi_name(*vk).is_some_and(|k| k == n))
}

/// A mod key's value in its file's text: `Some(None)` for no key, `None` when the file names
/// none (the default then).
fn mod_key_in(text: &str, k: &ModKey) -> Option<Option<u16>> {
    let values = super::linko_menu::menu_style_values(text);
    let value = values
        .iter()
        .find(|(key, _)| key.eq_ignore_ascii_case(k.key))
        .map(|(_, v)| v.trim().to_owned())?;
    if value.is_empty() || value.eq_ignore_ascii_case("auto") {
        return None;
    }
    if matches!(value.to_ascii_lowercase().as_str(), "none" | "0" | "off") {
        return Some(None);
    }
    let vk = if k.owner == "kerosene" {
        kerosene_vk(&value)
    } else {
        multi_vk(&value)
    };
    vk.map(Some)
}

fn mod_file(k: &ModKey) -> PathBuf {
    super::linko::package_dir().join("mods").join(k.file)
}

/// `text` with a mod's key set (none: no key), in its own way of naming keys.
fn with_mod_key(text: &str, k: &ModKey, vk: Option<u16>) -> Result<String, String> {
    let name = match vk {
        None if k.may_be_none => "none".to_owned(),
        None => return Err(format!("{} needs a key", k.id)),
        Some(vk) => {
            let named = if k.owner == "kerosene" {
                kerosene_name(vk)
            } else {
                multi_name(vk)
            };
            named.ok_or_else(|| {
                let code = format!("0x{vk:02X}");
                msg!("Kerosene cannot take the key {code} as a hotkey: it takes F1-F12, the letters but W, A, S and D, the digits, Home, End, Page Up, Page Down and a few others.")
            })?
        }
    };
    Ok(super::linko_menu::flat_with(text, k.key, Some(&name)))
}

// ---------------------------------------------------------------------------------------------
// Changes held on the page until Save, and the copies of the layout.

/// One change on the Keys page. The page holds them until the player saves them ([`save`]) or
/// throws them away; until then nothing is written ([`preview`] shows them).
#[derive(Clone, Debug, PartialEq, Eq, Deserialize)]
#[serde(tag = "kind", rename_all = "snake_case")]
pub(crate) enum KeyEdit {
    /// A control of the game on another key (the layout Custom, as in F10).
    Game { control: String, key: u16 },
    /// A mod's key (none: no key, where the mod allows it).
    Mod { id: String, key: Option<u16> },
    /// The nitro: on or off, its key.
    Nitro { on: Option<bool>, key: Option<u16> },
    /// A layout picked whole: `classic` or `modern` (as F10 picks one).
    Profile { profile: String },
}

/// What the page's files hold: `controls.ini`, each mod's settings file (by its name under
/// `mods`; the nitro is the online mod's, in `Multi/settings.ini`).
#[derive(Clone, Debug, PartialEq, Eq)]
struct Files {
    controls: String,
    mods: BTreeMap<&'static str, String>,
}

/// The online mod's settings file, under `mods` (the nitro's).
const MULTI_FILE: &str = "Multi/settings.ini";

impl Files {
    fn nitro(&self) -> Nitro {
        nitro_in(self.mods.get(MULTI_FILE).map_or("", String::as_str))
    }
}

fn read_files() -> Files {
    let mut mods = BTreeMap::new();
    for k in MOD_KEYS {
        mods.entry(k.file)
            .or_insert_with(|| std::fs::read_to_string(mod_file(k)).unwrap_or_default());
    }
    Files {
        controls: std::fs::read_to_string(super::linko::larp_controls_file()).unwrap_or_default(),
        mods,
    }
}

/// `files` with `edits` made, in order.
fn with_edits(files: &Files, edits: &[KeyEdit]) -> Result<Files, String> {
    let mut out = files.clone();
    for edit in edits {
        match edit {
            KeyEdit::Game { control, key } => {
                out.controls = with_game_key(&out.controls, control, &[*key])?;
            }
            KeyEdit::Mod { id, key } => {
                let k = MOD_KEYS
                    .iter()
                    .find(|k| k.id == id)
                    .ok_or_else(|| format!("{id} is not a mod key"))?;
                let text = out.mods.get(k.file).cloned().unwrap_or_default();
                out.mods.insert(k.file, with_mod_key(&text, k, *key)?);
            }
            KeyEdit::Nitro { on, key } => {
                let text = out.mods.get(MULTI_FILE).cloned().unwrap_or_default();
                out.mods.insert(MULTI_FILE, with_nitro(&text, *on, *key)?);
            }
            KeyEdit::Profile { profile } => {
                if !["classic", "modern"].contains(&profile.as_str()) {
                    return Err(format!("{profile} is not a key layout (classic, modern)."));
                }
                out.controls = super::linko_menu::with_profile(&out.controls, profile);
            }
        }
    }
    Ok(out)
}

/// The page as it would be with `edits` saved; nothing is written.
pub(crate) fn preview(edits: &[KeyEdit]) -> Result<Value, String> {
    let after = with_edits(&read_files(), edits)?;
    Ok(view_files(&after))
}

/// Writes `edits`, a copy of `controls.ini` as it was kept first when they change it. The page
/// as it is now.
pub(crate) fn save(edits: &[KeyEdit]) -> Result<Value, String> {
    let now = read_files();
    let after = with_edits(&now, edits)?;
    if after.controls != now.controls {
        let file = super::linko::larp_controls_file();
        keep_copy(&file)?;
        super::linko_menu::write_ini(&file, &after.controls)?;
    }
    for k in MOD_KEYS {
        if after.mods.get(k.file) != now.mods.get(k.file) {
            let text = after.mods.get(k.file).cloned().unwrap_or_default();
            super::linko_menu::write_ini(&mod_file(k), &text)?;
        }
    }
    Ok(view())
}

/// How many copies made by saves (`controls.saved-<seconds>.bak.ini`) are kept; the copies an
/// older launcher made at a build's first start (`controls.<build>.bak.ini`) are never removed.
const SAVED_COPIES: usize = 20;

/// A copy of the key layout beside `controls.ini`.
#[derive(Clone, Debug, PartialEq, Eq, Serialize)]
pub(crate) struct LayoutCopy {
    /// Its file's name (what a restore names).
    pub name: String,
    /// `saved`: kept before a save or a restore here; `reset`: kept by a launcher 0.7.7-0.8.25
    /// when it put the layout back to Classic PC at a build's first start.
    pub kind: &'static str,
    /// The build whose first start it was (`reset` copies).
    pub build: Option<String>,
    /// When it was kept, in seconds since 1970.
    pub at: u64,
    /// The layout it holds: `classic`, `modern` or `custom`.
    pub layout: &'static str,
}

fn now_secs() -> u64 {
    std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_secs())
}

/// The copy's kind, build and time from its name (`controls.<middle>.bak.ini`), none for another
/// file. `modified`: the file's time, for a copy whose name has none.
fn copy_of_name(name: &str, modified: u64) -> Option<(&'static str, Option<String>, u64)> {
    let middle = name.strip_prefix("controls.")?.strip_suffix(".bak.ini")?;
    if middle.is_empty() || middle.contains(['/', '\\']) {
        return None;
    }
    if let Some(rest) = middle.strip_prefix("saved-") {
        let secs = rest.split('-').next().and_then(|s| s.parse().ok());
        return Some(("saved", None, secs.unwrap_or(modified)));
    }
    Some(("reset", Some(middle.to_owned()), modified))
}

/// The copies beside `file`, newest first.
fn copies_beside(file: &Path) -> Vec<LayoutCopy> {
    let Some(dir) = file.parent() else {
        return Vec::new();
    };
    let Ok(list) = std::fs::read_dir(dir) else {
        return Vec::new();
    };
    let mut out: Vec<LayoutCopy> = list
        .flatten()
        .filter_map(|e| {
            let name = e.file_name().to_string_lossy().into_owned();
            let modified = e
                .metadata()
                .and_then(|m| m.modified())
                .ok()
                .and_then(|t| t.duration_since(std::time::UNIX_EPOCH).ok())
                .map_or(0, |d| d.as_secs());
            let (kind, build, at) = copy_of_name(&name, modified)?;
            let text = std::fs::read_to_string(e.path()).ok()?;
            Some(LayoutCopy {
                name,
                kind,
                build,
                at,
                layout: layout(&text),
            })
        })
        .collect();
    // Two kept in the same second: `-2`, `-10` after the first, by the length then the name.
    out.sort_by(|a, b| {
        b.at.cmp(&a.at)
            .then_with(|| b.name.len().cmp(&a.name.len()))
            .then_with(|| b.name.cmp(&a.name))
    });
    out
}

/// Keeps `file` as it is now beside it (`controls.saved-<seconds>.bak.ini`) before it is
/// written, unless it is missing, empty or already kept as it is. Old saved copies past
/// [`SAVED_COPIES`] go. The copy's path, when one was made.
pub(crate) fn keep_copy(file: &Path) -> Result<Option<PathBuf>, String> {
    let text = std::fs::read_to_string(file).unwrap_or_default();
    if text.trim().is_empty() {
        return Ok(None);
    }
    let dir = file.parent().ok_or("the key layout's file has no folder")?;
    let copies = copies_beside(file);
    let same = copies
        .iter()
        .any(|c| std::fs::read_to_string(dir.join(&c.name)).is_ok_and(|t| t == text));
    if same {
        return Ok(None);
    }
    let secs = now_secs();
    let mut path = dir.join(format!("controls.saved-{secs}.bak.ini"));
    let mut n = 1;
    while path.exists() {
        path = dir.join(format!("controls.saved-{secs}-{n}.bak.ini"));
        n += 1;
    }
    std::fs::write(&path, &text).map_err(|e| e.to_string())?;
    for old in copies
        .iter()
        .filter(|c| c.kind == "saved")
        .skip(SAVED_COPIES.saturating_sub(1))
    {
        let _ = std::fs::remove_file(dir.join(&old.name));
    }
    Ok(Some(path))
}

/// Puts the copy `name` back as the key layout, the layout as it was kept first. The page as it
/// is now.
pub(crate) fn restore(name: &str) -> Result<Value, String> {
    let file = super::linko::larp_controls_file();
    let copy = copies_beside(&file)
        .into_iter()
        .find(|c| c.name == name)
        .ok_or_else(|| msg_str!("That copy of the key layout is not there any more.").to_owned())?;
    let dir = file.parent().ok_or("the key layout's file has no folder")?;
    let text = std::fs::read_to_string(dir.join(&copy.name)).map_err(|e| e.to_string())?;
    keep_copy(&file)?;
    super::linko_menu::write_ini(&file, &text)?;
    Ok(view())
}

// ---------------------------------------------------------------------------------------------
// The nitro: the online mod's (Kerosene Multi `src/nitro.rs`, the contract
// «нитро-система-договор-15.12.md»), in single player, a lobby and the RP alike.

/// The nitro's settings: on, and its key (`mods\Multi\settings.ini`: `nitro`, `nitro_key`).
#[derive(Clone, Copy, Debug, PartialEq, Eq, Serialize, Deserialize)]
pub(crate) struct Nitro {
    pub on: bool,
    pub key: u16,
}

/// Left Shift (the owner's choice). Not E: E gets in and out of a car in Classic PC and is an RP
/// place's action; the mod refuses it too.
pub(crate) const NITRO_KEY: u16 = 0xA0;

impl Default for Nitro {
    fn default() -> Self {
        Nitro {
            on: true,
            key: NITRO_KEY,
        }
    }
}

/// Launcher 0.8.25's VISE script, taken out at every start: the mod does the nitro now.
pub(crate) const NITRO_SCRIPT: &str = "linkoarts_nitro.luau";

/// The nitro's key as the online mod names it: the side of Shift and Ctrl kept.
fn nitro_name(vk: u16) -> Option<String> {
    match vk {
        0xA0 => Some("lshift".into()),
        0xA1 => Some("rshift".into()),
        0xA2 => Some("lctrl".into()),
        0xA3 => Some("rctrl".into()),
        _ => multi_name(vk),
    }
}

fn nitro_vk(name: &str) -> Option<u16> {
    match name.trim().to_ascii_lowercase().as_str() {
        "lshift" | "leftshift" => Some(0xA0),
        "rshift" | "rightshift" => Some(0xA1),
        "lctrl" | "leftctrl" => Some(0xA2),
        "rctrl" | "rightctrl" => Some(0xA3),
        other => multi_vk(other),
    }
}

/// The nitro as the online mod's settings say it (on and left Shift when they say nothing).
fn nitro_in(text: &str) -> Nitro {
    let values = super::linko_menu::menu_style_values(text);
    let get = |k: &str| {
        values
            .iter()
            .find(|(key, _)| key.eq_ignore_ascii_case(k))
            .map(|(_, v)| v.trim().to_ascii_lowercase())
    };
    let on = !get("nitro").is_some_and(|v| matches!(v.as_str(), "0" | "off" | "no" | "false"));
    let key = get("nitro_key")
        .and_then(|v| nitro_vk(&v))
        .filter(|vk| nitro_key_ok(*vk))
        .unwrap_or(NITRO_KEY);
    Nitro { on, key }
}

/// `text` (the online mod's settings) with the nitro turned on or off and its key.
fn with_nitro(text: &str, on: Option<bool>, key: Option<u16>) -> Result<String, String> {
    let mut text = text.to_owned();
    if let Some(on) = on {
        text = super::linko_menu::flat_with(&text, "nitro", Some(if on { "1" } else { "0" }));
    }
    if let Some(key) = key {
        if key == 0x45 {
            return Err(msg!(
                "The nitro cannot be on E: at the wheel E gets out of the car, and it is an RP place's action."
            ));
        }
        let name = nitro_name(key).filter(|_| nitro_key_ok(key)).ok_or_else(|| {
            let code = format!("0x{key:02X}");
            msg!(
                "The nitro cannot be held on the key {code}: choose a key of the keyboard other than Esc and F1-F12."
            )
        })?;
        text = super::linko_menu::flat_with(&text, "nitro_key", Some(&name));
    }
    Ok(text)
}

/// A key the nitro may be held on: a keyboard key larp can name (not a mouse button), not Esc,
/// Windows' or the build's F keys, not E.
fn nitro_key_ok(key: u16) -> bool {
    larp_name(key).is_some()
        && !(0x01..=0x06).contains(&key)
        && key != 0x1B
        && key != 0x45
        && !(0x70..=0x7B).contains(&key)
}

/// Before a start: launcher 0.8.25's VISE nitro script out of `runner\scripts` (two nitros on one
/// car otherwise). A note for the log when one was there.
pub(crate) fn take_out_vise_nitro(runner: &Path) -> Option<String> {
    let file = runner.join("scripts").join(NITRO_SCRIPT);
    if !file.exists() {
        return None;
    }
    Some(match std::fs::remove_file(&file) {
        Ok(()) => format!(
            "keys: the old VISE nitro script out ({NITRO_SCRIPT}): the online mod does the nitro"
        ),
        Err(error) => format!("keys: the old VISE nitro script could not be taken out: {error}"),
    })
}

// ---------------------------------------------------------------------------------------------
// VISE's own scripts, when one runs.

/// VISE's example scripts that bind keys, with them: (file, binding, key, when).
const VISE_SCRIPTS: &[(&str, &str, u16, When)] = &[
    ("vehicle_sandbox.luau", "boost", 0x45, When::Car),
    ("vehicle_sandbox.luau", "repair", 0x74, When::Car),
    ("vehicle_sandbox.luau", "flip", 0x47, When::Car),
    ("vehicle_sandbox.luau", "units", 0x55, When::Any),
    ("vise_trainer.luau", "god", 0x74, When::Any),
    ("vise_trainer.luau", "wanted", 0x75, When::Any),
    ("vise_trainer.luau", "repair", 0x76, When::Any),
    ("vise_trainer.luau", "clock", 0x77, When::Any),
    ("vise_trainer.luau", "up", 0x78, When::Any),
    ("vise_trainer.luau", "waypoint", 0x79, When::Any),
    ("vise_trainer.luau", "ammo", 0x7A, When::Any),
    ("vise_trainer.luau", "boost", 0x21, When::Car),
    ("vise_trainer.luau", "slowmo", 0x22, When::Any),
];

// ---------------------------------------------------------------------------------------------
// What the window is shown.

/// A binding the page shows but cannot change: (id, whose, key, modes, when, on).
type Fixed = (
    &'static str,
    &'static str,
    u16,
    &'static [&'static str],
    When,
    bool,
);

fn binding(
    id: &str,
    source: &str,
    keys: &[u16],
    modes: &[&str],
    when: When,
    on: bool,
    change: bool,
) -> Value {
    json!({
        "id": id,
        "source": source,
        "keys": keys,
        "modes": modes,
        "when": when.as_str(),
        "on": on,
        "change": change,
    })
}

/// The Keys page: the game's controls, the mods' and the build's keys, the nitro, the copies of
/// the layout.
pub(crate) fn view() -> Value {
    view_files(&read_files())
}

/// The page for what `files` hold.
fn view_files(files: &Files) -> Value {
    let mut v = view_of(
        &files.controls,
        &|id| super::mods::mod_on(id),
        &|file| files.mods.get(file).cloned().unwrap_or_default(),
        &super::linko::package_dir().join("runner").join("scripts"),
        files.nitro(),
    );
    v["copies"] = json!(copies_beside(&super::linko::larp_controls_file()));
    v
}

fn view_of(
    controls: &str,
    mod_on: &dyn Fn(&str) -> bool,
    mod_text: &dyn Fn(&str) -> String,
    scripts: &Path,
    nitro: Nitro,
) -> Value {
    let (layout, game) = game_keys(controls);
    let mut list: Vec<Value> = game
        .iter()
        .map(|(c, keys)| {
            json!({
                "id": format!("game.{}", c.id),
                "source": "game",
                "group": c.group,
                "keys": keys,
                "modes": EVERYWHERE,
                "when": c.when.as_str(),
                "on": true,
                "change": true,
            })
        })
        .collect();
    for k in MOD_KEYS {
        // The RP's keys: the RP/MP launcher's only, as the RP is.
        if crate::brand::SP && k.modes == RP {
            continue;
        }
        let text = mod_text(k.file);
        let keys: Vec<u16> = match mod_key_in(&text, k) {
            None => vec![k.default],
            Some(None) => vec![],
            Some(Some(vk)) => vec![vk],
        };
        list.push(binding(
            &format!("mod.{}", k.id),
            k.owner,
            &keys,
            k.modes,
            k.when,
            mod_on(k.owner),
            true,
        ));
    }
    let kerosene = mod_on("kerosene");
    let vise = mod_on("vise");
    // The build's own keys (F5 is Kerosene's menu while Kerosene is on: the launcher frees it).
    let fixed: [Fixed; 11] = [
        ("build.f5", "build", 0x74, EVERYWHERE, When::Any, !kerosene),
        ("build.f6", "build", 0x75, EVERYWHERE, When::Any, true),
        ("build.f7", "build", 0x76, EVERYWHERE, When::Any, true),
        ("build.f8", "build", 0x77, EVERYWHERE, When::Any, true),
        ("build.f9", "build", 0x78, EVERYWHERE, When::Any, true),
        ("build.f10", "build", 0x79, EVERYWHERE, When::Any, true),
        ("build.home", "build", 0x24, SERVERS, When::Any, true),
        ("build.chat", "build", 0x54, SERVERS, When::Any, true),
        ("rp.place", "rp", 0x45, &["rp"], When::Foot, true),
        ("vise.menu", "vise", 0x73, SOLO, When::Any, vise),
        ("vise.horn_boost", "vise", 0x45, SOLO, When::Car, vise),
    ];
    for (id, source, key, modes, when, on) in fixed {
        list.push(binding(id, source, &[key], modes, when, on, false));
    }
    list.push(binding(
        "modmee.editor",
        "modmee",
        &[0x71],
        EVERYWHERE,
        When::Any,
        mod_on("modmee"),
        false,
    ));
    for (file, name, key, when) in VISE_SCRIPTS {
        let present = vise && scripts.join(file).is_file();
        if present {
            let stem = file.trim_end_matches(".luau");
            list.push(binding(
                &format!("script.{stem}.{name}"),
                "script",
                &[*key],
                SOLO,
                *when,
                true,
                false,
            ));
        }
    }
    let multi = mod_on("kerosene-multi");
    list.push(binding(
        "nitro",
        "nitro",
        &[nitro.key],
        EVERYWHERE,
        When::Car,
        nitro.on && multi,
        true,
    ));
    json!({
        "layout": layout,
        "file": super::linko::larp_controls_file().display().to_string(),
        "bindings": list,
        "nitro": { "on": nitro.on, "key": nitro.key, "multi": multi, "default_key": NITRO_KEY },
    })
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn names_go_both_ways_as_larp_writes_them() {
        for vk in [
            0x41u16, 0x31, 0xA0, 0x20, 0x70, 0x7B, 0x60, 0x6B, 0xBA, 0x24, 0x04,
        ] {
            let name = larp_name(vk).unwrap();
            assert_eq!(larp_vk(&name), Some(vk), "{name}");
        }
        assert_eq!(larp_vk("SHIFT"), Some(0x10));
        assert_eq!(larp_vk("NUMADD"), Some(0x6B));
        assert_eq!(larp_vk("num7"), Some(0x67));
        assert_eq!(larp_vk("F13"), None);
        assert_eq!(larp_name(0x100), None);
        assert_eq!(keys_of("F, E"), vec![0x46, 0x45]);
        assert_eq!(keys_of("none"), Vec::<u16>::new());
    }

    #[test]
    fn a_file_without_keys_is_classic_pc_and_its_keys_are_the_presets() {
        let (layout, keys) = game_keys("enabled = 1\nsensitivity = 1.00\n");
        assert_eq!(layout, "classic");
        let of = |id: &str| keys.iter().find(|(c, _)| c.id == id).unwrap().1.clone();
        assert_eq!(of("enter_vehicle"), vec![0x46, 0x45]);
        assert_eq!(of("interact"), Vec::<u16>::new());
        assert_eq!(of("shoot_key"), vec![0x58]);
        // Not in the preset: the built-in key.
        assert_eq!(of("right_stick_up"), vec![0x49]);
        let (layout, keys) = game_keys("profile = modern\n");
        assert_eq!(layout, "modern");
        assert_eq!(
            keys.iter().find(|(c, _)| c.id == "interact").unwrap().1,
            vec![0x45]
        );
    }

    #[test]
    fn a_changed_key_writes_classic_pc_out_and_makes_the_layout_custom() {
        let text = "# Mouse & Keyboard controls\r\nenabled = 1\r\nprofile = classic\r\n";
        let out = with_game_key(text, "enter_vehicle", &[0x46]).unwrap();
        assert!(out.contains("enter_vehicle = F\r\n"), "{out}");
        assert!(out.contains("profile = custom\r\n"));
        assert!(out.contains("enabled = 1\r\n"));
        assert_eq!(out.matches("profile =").count(), 1);
        let (layout, keys) = game_keys(&out);
        assert_eq!(layout, "custom");
        let of = |id: &str| keys.iter().find(|(c, _)| c.id == id).unwrap().1.clone();
        // Every other key stays Classic PC's.
        assert_eq!(of("crouch"), vec![0x10]);
        assert_eq!(of("dpad_up"), vec![0x26, 0x54]);
        assert_eq!(of("enter_vehicle"), vec![0x46]);
        assert_eq!(
            entries(&out).get("confirm").map(String::as_str),
            Some("ENTER")
        );
        // An alias's line goes with it.
        let out = with_game_key("y = G\nprofile = custom\n", "enter_vehicle", &[0x48]).unwrap();
        assert!(!out.contains("y = G"));
        assert!(out.contains("enter_vehicle = H\n"));
        assert!(with_game_key("", "no_such", &[0x41]).is_err());
        assert!(with_game_key("", "jump", &[0x100]).is_err());
    }

    #[test]
    fn mod_keys_are_written_in_each_mods_words() {
        let k = MOD_KEYS.iter().find(|k| k.id == "kerosene.ghost").unwrap();
        let text = with_mod_key("menu_key=F5\nghost_key=auto\n", k, Some(0x22)).unwrap();
        assert!(text.contains("ghost_key = Page Down"), "{text}");
        assert_eq!(mod_key_in(&text, k), Some(Some(0x22)));
        assert_eq!(mod_key_in("ghost_key=auto\n", k), None);
        assert_eq!(mod_key_in("ghost_key=none\n", k), Some(None));
        // W, A, S, D are not Kerosene's hotkeys.
        assert!(with_mod_key("", k, Some(0x57)).is_err());
        let menu = MOD_KEYS.iter().find(|k| k.id == "kerosene.menu").unwrap();
        assert!(with_mod_key("", menu, None).is_err());
        let hud = MOD_KEYS.iter().find(|k| k.id == "multi.hud").unwrap();
        let text = with_mod_key("hud_key=f8\n", hud, Some(0x71)).unwrap();
        assert_eq!(mod_key_in(&text, hud), Some(Some(0x71)));
        let players = MOD_KEYS.iter().find(|k| k.id == "multi.players").unwrap();
        assert_eq!(mod_key_in("players_key=alt\n", players), Some(Some(0x12)));
        assert_eq!(mod_key_in("players_key=0\n", players), Some(None));
        // The medics' key: empty is the server's Y; a key of the player's own is written as the
        // mod names it, and it cannot be left without one.
        let aid = MOD_KEYS.iter().find(|k| k.id == "multi.aid").unwrap();
        assert_eq!(mod_key_in("aid_key=\n", aid), None);
        assert_eq!(mod_key_in("aid_key=u\n", aid), Some(Some(0x55)));
        let written = with_mod_key("hud_key=f3\n", aid, Some(0x55)).unwrap();
        assert_eq!(mod_key_in(&written, aid), Some(Some(0x55)));
        assert!(with_mod_key("", aid, None).is_err());
    }

    #[test]
    fn the_nitro_is_the_online_mods_on_left_shift_and_never_e() {
        assert_eq!(
            nitro_in(""),
            Nitro {
                on: true,
                key: 0xA0
            }
        );
        assert_eq!(
            nitro_in("nitro=0\nnitro_key=x\n"),
            Nitro {
                on: false,
                key: 0x58
            }
        );
        assert_eq!(
            nitro_in("nitro_key=e\n").key,
            0xA0,
            "E is refused, as the mod does"
        );
        let text = with_nitro("hud_key=f8\n", Some(false), Some(0xA1)).unwrap();
        assert!(
            text.contains("nitro = 0")
                && text.contains("nitro_key = rshift")
                && text.contains("hud_key=f8"),
            "{text}"
        );
        assert_eq!(
            nitro_in(&text),
            Nitro {
                on: false,
                key: 0xA1
            }
        );
        assert_eq!(
            nitro_in(&with_nitro(&text, Some(true), Some(0xA0)).unwrap()),
            Nitro::default()
        );
        for bad in [0x45, 0x1B, 0x79, 0x01] {
            assert!(with_nitro("", None, Some(bad)).is_err(), "0x{bad:02X}");
        }
        assert_eq!(
            nitro_in(&with_nitro("", None, Some(0x58)).unwrap()).key,
            0x58
        );
    }

    #[test]
    fn the_view_names_the_rp_e_the_nitro_and_vises_examples() {
        let dir = std::env::temp_dir().join(format!("linko-keymap-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        std::fs::write(dir.join("vehicle_sandbox.luau"), "--").unwrap();
        let on = |id: &str| id == "vise" || id == "kerosene" || id == "kerosene-multi";
        let v = view_of("", &on, &|_| String::new(), &dir, Nitro::default());
        let list = v["bindings"].as_array().unwrap();
        let get = |id: &str| list.iter().find(|b| b["id"] == id).cloned();
        assert_eq!(v["layout"], "classic");
        assert_eq!(get("rp.place").unwrap()["keys"], json!([0x45]));
        // The RP's Y: in the RP/MP launcher only, in the RP only.
        let aid = get("mod.multi.aid");
        assert_eq!(aid.is_some(), !crate::brand::SP);
        if let Some(y) = aid {
            assert_eq!(y["keys"], json!([0x59]));
            assert_eq!(y["modes"], json!(["rp"]));
            assert_eq!(y["when"], "any");
            assert_eq!(y["change"], true);
        }
        assert_eq!(
            get("game.enter_vehicle").unwrap()["keys"],
            json!([0x46, 0x45])
        );
        assert_eq!(get("nitro").unwrap()["on"], true);
        assert_eq!(
            get("nitro").unwrap()["modes"],
            json!(["solo", "online", "rp"])
        );
        assert_eq!(get("nitro").unwrap()["keys"], json!([0xA0]));
        assert_eq!(get("script.vehicle_sandbox.boost").unwrap()["when"], "car");
        assert!(get("script.vise_trainer.god").is_none());
        // Kerosene on: its menu has F5, not the build.
        assert_eq!(get("build.f5").unwrap()["on"], false);
        assert_eq!(get("mod.kerosene.menu").unwrap()["keys"], json!([0x74]));
        let v = view_of("", &|_| false, &|_| String::new(), &dir, Nitro::default());
        let list = v["bindings"].as_array().unwrap();
        assert!(!list
            .iter()
            .any(|b| b["id"] == "script.vehicle_sandbox.boost"));
        assert_eq!(
            list.iter().find(|b| b["id"] == "nitro").unwrap()["on"],
            false
        );
        let _ = std::fs::remove_dir_all(&dir);
    }

    fn files(controls: &str) -> Files {
        Files {
            controls: controls.to_owned(),
            mods: BTreeMap::new(),
        }
    }

    /// Players, 15 Dec 2026: a layout of their own was lost at an update and edits applied at
    /// once. Edits are held until Save: making them changes no file's text, only what is shown.
    #[test]
    fn edits_change_only_the_texts_they_are_made_on() {
        let now = files("profile = custom\njump = B\nsensitivity = 1.5\n");
        let after = with_edits(
            &now,
            &[
                KeyEdit::Game {
                    control: "enter_vehicle".into(),
                    key: 0x48,
                },
                KeyEdit::Nitro {
                    on: Some(false),
                    key: Some(0x5A),
                },
            ],
        )
        .unwrap();
        assert_eq!(
            now.controls,
            "profile = custom\njump = B\nsensitivity = 1.5\n"
        );
        assert!(after.controls.contains("enter_vehicle = H"));
        assert!(
            after.controls.contains("jump = B") && after.controls.contains("sensitivity = 1.5")
        );
        assert_eq!(
            after.nitro(),
            Nitro {
                on: false,
                key: 0x5A
            }
        );
        assert!(after.mods[MULTI_FILE].contains("nitro_key = z"));
        assert!(
            !now.mods.contains_key(MULTI_FILE),
            "nothing written to the files read"
        );
        // No edits: the same files, so a save writes nothing.
        assert_eq!(with_edits(&now, &[]).unwrap(), now);
        // A layout picked whole takes the keys out and keeps the options.
        let picked = with_edits(
            &now,
            &[KeyEdit::Profile {
                profile: "classic".into(),
            }],
        )
        .unwrap();
        assert!(!picked.controls.contains("jump") && picked.controls.contains("sensitivity = 1.5"));
        assert!(with_edits(
            &now,
            &[KeyEdit::Profile {
                profile: "mine".into()
            }]
        )
        .is_err());
        assert!(with_edits(
            &now,
            &[KeyEdit::Nitro {
                on: None,
                key: Some(0x1B)
            }]
        )
        .is_err());
    }

    #[test]
    fn copies_are_told_apart_by_their_names() {
        assert_eq!(
            copy_of_name("controls.0.48.19.bak.ini", 7),
            Some(("reset", Some("0.48.19".to_owned()), 7))
        );
        assert_eq!(
            copy_of_name("controls.saved-1765800000.bak.ini", 7),
            Some(("saved", None, 1_765_800_000))
        );
        assert_eq!(
            copy_of_name("controls.saved-1765800000-2.bak.ini", 7),
            Some(("saved", None, 1_765_800_000))
        );
        assert_eq!(copy_of_name("controls.ini", 7), None);
        assert_eq!(copy_of_name("settings.bak.ini", 7), None);
        assert_eq!(copy_of_name("controls..bak.ini", 7), None);
    }

    /// A copy is kept before each write; the same text is not kept twice; old saved copies go
    /// past [`SAVED_COPIES`], and an older launcher's copies of a reset layout always stay.
    #[test]
    fn a_copy_is_kept_before_a_write_and_reset_copies_stay() {
        let dir = std::env::temp_dir().join(format!("linko-copies-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        std::fs::create_dir_all(&dir).unwrap();
        let file = dir.join("controls.ini");
        assert_eq!(keep_copy(&file).unwrap(), None, "nothing to keep");
        std::fs::write(
            dir.join("controls.0.48.19.bak.ini"),
            "profile = custom\njump = B\n",
        )
        .unwrap();
        std::fs::write(&file, "profile = custom\njump = SPACE\n").unwrap();
        let kept = keep_copy(&file).unwrap().expect("a copy");
        assert_eq!(
            std::fs::read_to_string(&kept).unwrap(),
            "profile = custom\njump = SPACE\n"
        );
        assert_eq!(keep_copy(&file).unwrap(), None, "kept already");
        let copies = copies_beside(&file);
        assert_eq!(copies.len(), 2);
        let reset = copies.iter().find(|c| c.kind == "reset").unwrap();
        assert_eq!(
            (reset.build.as_deref(), reset.layout),
            (Some("0.48.19"), "custom")
        );
        for n in 0..SAVED_COPIES + 5 {
            std::fs::write(
                &file,
                format!("profile = custom\njump = B\nsensitivity = {n}\n"),
            )
            .unwrap();
            keep_copy(&file).unwrap();
        }
        let copies = copies_beside(&file);
        assert_eq!(
            copies.iter().filter(|c| c.kind == "saved").count(),
            SAVED_COPIES
        );
        assert!(dir.join("controls.0.48.19.bak.ini").is_file());
        let _ = std::fs::remove_dir_all(&dir);
    }

    #[test]
    fn the_old_vise_nitro_script_is_taken_out() {
        let dir = std::env::temp_dir().join(format!("linko-nitro-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let file = dir.join("scripts").join(NITRO_SCRIPT);
        assert_eq!(
            take_out_vise_nitro(&dir),
            None,
            "nothing to say when it was not there"
        );
        std::fs::create_dir_all(file.parent().unwrap()).unwrap();
        std::fs::write(&file, "old").unwrap();
        assert!(take_out_vise_nitro(&dir).unwrap().contains("out"));
        assert!(!file.exists());
        let _ = std::fs::remove_dir_all(&dir);
    }
}
