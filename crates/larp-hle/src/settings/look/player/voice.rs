//! LinkoArts: «Голос», the RP server's voice and calls on Home (the contract
//! «РП-голос-договор-F10-и-значок-22.12.md»). The online mod does the talking: it writes its
//! settings, the devices and the call into `[voice]` and `[voice_dev]` of its status file, and the
//! microphone's level and who is heard now into `voice.ini`, ten times a second while there is
//! anything to hear. The orders are the mod's own (`voice_*`, `call*`), answered at once in
//! `command=<id>:ok` or `error:<code>`; what the pages show meanwhile is what was picked
//! ([`Draft::want`]).
//!
//! An incoming call over the game is drawn by the mod; Home shows the same call on its own page.
//! A mod without voice (no `[voice]`, or `state=off`) has none of these rows.

use super::super::super::menu::linkomods::{Voice, VoiceLive};
use super::*;

/// The pages of «Голос».
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(in crate::settings) enum View {
    Home,
    Range,
    Volume,
    Gain,
    Input,
    Output,
    Players,
    /// Waiting for the key pressed next.
    Key(Which),
    Call,
}

/// Which key is being set.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(in crate::settings) enum Which {
    Talk,
    Answer,
    Decline,
}

impl View {
    pub(super) fn back(self) -> Page {
        match self {
            View::Home => Page::Main,
            View::Call => Page::Phone,
            _ => Page::Voice(View::Home),
        }
    }

    pub(super) fn title(self) -> &'static str {
        match self {
            View::Home => "rp.voice",
            View::Range => "rp.voice.range",
            View::Volume => "rp.voice.volume",
            View::Gain => "rp.voice.gain",
            View::Input => "rp.voice.in",
            View::Output => "rp.voice.out",
            View::Players => "rp.voice.players",
            View::Key(w) => w.label(),
            View::Call => "rp.call",
        }
    }
}

impl Which {
    fn label(self) -> &'static str {
        match self {
            Which::Talk => "rp.voice.key",
            Which::Answer => "rp.voice.key.answer",
            Which::Decline => "rp.voice.key.decline",
        }
    }

    /// The status key it is in.
    fn status(self) -> &'static str {
        match self {
            Which::Talk => "key",
            Which::Answer => "answer_key",
            Which::Decline => "decline_key",
        }
    }
}

/// An order of these pages: the mod's command, and the status key that will say so, with its value.
#[derive(Debug, Clone, PartialEq)]
pub(super) struct Order {
    cmd: &'static str,
    keys: Vec<(&'static str, String)>,
    shown: Option<(&'static str, String)>,
}

/// What the pages keep.
#[derive(Debug, Default)]
pub(super) struct Draft {
    /// What was picked, by its status key, until the status says it.
    want: Option<(&'static str, String, Instant)>,
    asked: Option<(u64, Instant)>,
    /// The key taken for a setting: what it does in the menu is not done as well.
    taken: Option<Instant>,
    live: VoiceLive,
    live_at: Option<Instant>,
}

/// How long what was picked is shown over the status, which the menu reads once a second.
const WANT_FOR: Duration = Duration::from_millis(2500);
const LIVE_EVERY: Duration = Duration::from_millis(100);
const TAKEN_FOR: Duration = Duration::from_millis(250);

/// The volumes offered, in per cent.
const PERCENTS: [i64; 9] = [0, 25, 50, 75, 100, 125, 150, 175, 200];

/// The mod's codes for why there is no voice or an order was refused.
const WHY: [&str; 22] = [
    "no_server", "voice_off", "refused", "ticket", "lost", "no_mic", "dev_lost", "codec", "bad_key", "key_taken", "no_device", "no_call", "downed", "cuffed", "jailed", "in_call", "no_number", "no_phone",
    "busy", "offline", "no_answer", "declined",
];

/// A code in words; one not known by the mod's own text.
fn why(code: &str, text: &str) -> String {
    if WHY.contains(&code) {
        t(&format!("rp.voice.why.{code}")).to_owned()
    } else if text.is_empty() {
        tf("rp.voice.why.other", &[&code])
    } else {
        text.to_owned()
    }
}

/// The server's voice, when the mod has one.
fn of(lobby: &Lobby) -> Option<&Voice> {
    lobby.voice.as_ref().filter(|v| v.key("state") != "off")
}

/// A setting as it is to be shown: what was just picked, else the status'.
fn now_of<'a>(m: &'a Menu, v: &'a Voice, key: &str) -> &'a str {
    match &m.voice.want {
        Some((k, value, at)) if *k == key && at.elapsed() < WANT_FOR => value,
        _ => v.key(key),
    }
}

fn order(cmd: &'static str, keys: Vec<(&'static str, String)>, shown: Option<(&'static str, &str)>) -> Kind {
    Kind::Voice(Order { cmd, keys, shown: shown.map(|(k, v)| (k, v.to_owned())) })
}

/// A setting whose command says `value=`.
fn set(cmd: &'static str, key: &'static str, value: &str) -> Kind {
    order(cmd, vec![("value", value.to_owned())], Some((key, value)))
}

fn on_off(on: bool) -> &'static str {
    if on { "on" } else { "off" }
}

/// Whether a switch of the status is on (`on`, or `1`).
fn is_on(value: &str) -> bool {
    matches!(value, "on" | "1")
}

/// The voice's state in a few words, and whether it works.
fn state(m: &Menu, v: &Voice) -> (&'static str, bool) {
    match v.key("state") {
        "ready" if is_on(now_of(m, v, "mic")) => ("rp.voice.now.on", true),
        "ready" => ("rp.voice.now.off", true),
        "connecting" => ("rp.voice.now.connecting", true),
        _ => ("rp.voice.now.lost", false),
    }
}

/// «Голос» on the first page.
pub(super) fn main_row(m: &Menu, lobby: &Lobby) -> Option<Row> {
    let (value, works) = state(m, of(lobby)?);
    Some(Row { icon: "mic", sub: t("rp.voice.sub").to_owned(), value_tone: (!works).then_some(BAD), ..row(t("rp.voice"), t(value), Kind::Go(Page::Voice(View::Home))) })
}

/// The call there is, at the top of the first page and of «Телефон».
pub(super) fn call_row(lobby: &Lobby) -> Option<Row> {
    let v = of(lobby).filter(|v| going(v.key("call_state")))?;
    Some(Row { icon: "phone", sub: call_text(v), value_tone: Some(OK), ..row(who(lobby, v), t("rp.call"), Kind::Go(Page::Voice(View::Call))) })
}

/// «Позвонить» to a number, where there is voice to call with.
pub(super) fn dial_row(lobby: &Lobby, number: &str) -> Option<Row> {
    of(lobby).filter(|v| v.key("why_code") != "voice_off")?;
    Some(if number.is_empty() {
        Row { icon: "phone", ..row(t("rp.call.new"), "", Kind::WriteTo(Write::Dial)) }
    } else {
        Row { icon: "phone", ..row(t("rp.call.to"), "", order("call", vec![("number", number.to_owned())], None)) }
    })
}

/// Whether a call goes on (it can be answered or hung up).
fn going(state: &str) -> bool {
    matches!(state, "dialing" | "ringing_out" | "ringing_in" | "talking")
}

/// The other side: the contact's name, the mod's, the number.
fn who(lobby: &Lobby, v: &Voice) -> String {
    let number = v.key("call_number");
    let contact = lobby.rp.as_ref().and_then(|r| r.contacts.iter().find(|c| c.passport == number)).map(|c| if c.note.is_empty() { c.name.clone() } else { c.note.clone() });
    contact.filter(|n| !n.is_empty()).or_else(|| Some(v.key("call_name").to_owned()).filter(|n| !n.is_empty())).unwrap_or_else(|| super::super::rp::passport_text(number))
}

/// How the call goes, in words.
fn call_text(v: &Voice) -> String {
    match v.key("call_state") {
        "talking" => super::super::rp::clock_of(v.key("call_s").parse().unwrap_or(0)),
        s @ ("dialing" | "ringing_out" | "ringing_in") => t(&format!("rp.call.{s}")).to_owned(),
        s if v.key("call_why_code").is_empty() && !WHY.contains(&s) => t("rp.call.ended").to_owned(),
        s => why(if v.key("call_why_code").is_empty() { s } else { v.key("call_why_code") }, v.key("call_why")),
    }
}

/// A key's name as on the keyboard: `pageup` is «Page Up», `0xDB` is «[».
fn key_label(name: &str) -> String {
    let small = name.to_ascii_lowercase();
    let said = match small.as_str() {
        "" => "—",
        "pageup" | "pgup" => "Page Up",
        "pagedown" | "pgdn" => "Page Down",
        "alt" | "menu" => "Alt",
        "0xa4" => "Left Alt",
        "0xa5" => "Right Alt",
        "shift" => "Shift",
        "lshift" => "Left Shift",
        "rshift" => "Right Shift",
        "ctrl" | "control" => "Ctrl",
        "lctrl" => "Left Ctrl",
        "rctrl" => "Right Ctrl",
        "tab" => "Tab",
        "space" => "Space",
        "capslock" | "caps" => "Caps Lock",
        "insert" | "ins" => "Insert",
        "delete" | "del" => "Delete",
        "end" => "End",
        "pause" => "Pause",
        "numlock" => "Num Lock",
        "0x30" => "0",
        "0xba" => ";",
        "0xbb" => "=",
        "0xbc" => ",",
        "0xbd" => "-",
        "0xbe" => ".",
        "0xbf" => "/",
        "0xc0" => "`",
        "0xdb" => "[",
        "0xdc" => "\\",
        "0xdd" => "]",
        "0xde" => "'",
        "0x6a" => "Num *",
        "0x6b" => "Num +",
        "0x6d" => "Num -",
        "0x6e" => "Num .",
        "0x6f" => "Num /",
        _ => {
            let pad = small.strip_prefix("0x6").filter(|n| n.len() == 1 && n.bytes().all(|b| b.is_ascii_digit()));
            return pad.map_or_else(|| name.to_uppercase(), |n| format!("Num {n}"));
        }
    };
    said.to_owned()
}

/// The mod's name of a key that can be set; `None` for those the menus and the game's windows
/// need (Esc, Enter, the arrows, Home, F10, Backspace) and the mouse.
fn key_name(vk: u8) -> Option<String> {
    Some(match vk {
        0x41..=0x5A | 0x31..=0x39 => char::from(vk).to_string(),
        0x70..=0x78 | 0x7A..=0x87 => format!("F{}", vk - 0x6F),
        0x09 => "tab".into(),
        0x10 => "shift".into(),
        0x11 => "ctrl".into(),
        0x12 => "alt".into(),
        0x13 => "pause".into(),
        0x14 => "capslock".into(),
        0x20 => "space".into(),
        0x21 => "pageup".into(),
        0x22 => "pagedown".into(),
        0x23 => "end".into(),
        0x2D => "insert".into(),
        0x2E => "delete".into(),
        0x90 => "numlock".into(),
        0xA0 => "lshift".into(),
        0xA1 => "rshift".into(),
        0xA2 => "lctrl".into(),
        0xA3 => "rctrl".into(),
        0x30 | 0x60..=0x6F | 0xA4 | 0xA5 | 0xBA..=0xC0 | 0xDB..=0xDF | 0xE2 => format!("0x{vk:02X}"),
        _ => return None,
    })
}

/// The keys newly down while a key is being set: the first that can be is the setting. Whether the
/// picture changed.
pub(super) fn captured(s: &mut State, which: Which, fresh: &[u8]) -> bool {
    if fresh.contains(&0x08) {
        back(s);
        return true;
    }
    // Shift is down as itself and as its side: the side is said.
    let Some(name) = fresh.iter().rev().find_map(|vk| key_name(*vk)) else { return false };
    let o = key_order(which, name, linkomods::editor_key());
    let m = &mut s.menu.look.player;
    m.voice.taken = Some(Instant::now());
    go(m, Page::Voice(View::Home));
    send(s, o);
    true
}

/// The order that sets a key. The character menu's key (`editor`) goes with it: the mod refuses a
/// key that is taken, does not know that one by itself and would take it for Home.
fn key_order(which: Which, name: String, editor: String) -> Order {
    let (cmd, mut keys) = match which {
        Which::Talk => ("voice_key", Vec::new()),
        Which::Answer => ("call_key", vec![("which", "answer".to_owned())]),
        Which::Decline => ("call_key", vec![("which", "decline".to_owned())]),
    };
    keys.extend([("key", name.clone()), ("editor", editor)]);
    Order { cmd, keys, shown: Some((which.status(), name)) }
}

/// Whether this press was just taken for a key's setting.
pub(super) fn was_taken(m: &mut Menu) -> bool {
    m.voice.taken.take().is_some_and(|at| at.elapsed() < TAKEN_FOR)
}

/// The number typed for «Позвонить».
pub(super) fn typed(s: &mut State) {
    let m = &mut s.menu.look.player;
    let number: String = m.search.chars().filter(|c| !c.is_whitespace()).collect();
    if number.len() != 6 || !number.bytes().all(|b| b.is_ascii_digit()) {
        s.menu.note = Some(t("rp.call.bad_number").to_owned());
        return;
    }
    send(s, Order { cmd: "call", keys: vec![("number", number)], shown: None });
}

/// An order handed to the mod.
pub(super) fn send(s: &mut State, o: Order) {
    let pairs: Vec<(&str, &str)> = o.keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
    let sent = linkomods::multi_command(o.cmd, &pairs);
    let m = &mut s.menu.look.player;
    match sent {
        Ok(id) => {
            let now = Instant::now();
            m.voice.asked = Some((id, now));
            m.voice.want = o.shown.map(|(k, v)| (k, v, now));
            if matches!(o.cmd, "call" | "call_answer") {
                go(m, Page::Voice(View::Call));
            }
            s.menu.note = None;
        }
        Err(e) => s.menu.note = Some(e),
    }
}

/// The mod's answer to the last order, looked at with the status file: only a refusal is said, and
/// what was picked is then no longer shown.
pub(super) fn poll(s: &mut State, lobby: Option<&Lobby>, now: Instant) {
    let Some((id, since)) = s.menu.look.player.voice.asked else { return };
    let said = lobby.and_then(|l| l.command.strip_prefix(&format!("{id}:")).map(str::to_owned));
    let refused = match said.as_deref() {
        Some(rest) => rest.strip_prefix("error:").map(|code| why(code, "")),
        None if now.saturating_duration_since(since) >= ANSWER_WAIT => Some(super::super::rp::refusal("timeout")),
        None => return,
    };
    let m = &mut s.menu.look.player;
    m.voice.asked = None;
    let Some(text) = refused else { return };
    m.voice.want = None;
    if m.open {
        s.menu.note = Some(text);
    } else {
        super::super::hud::push(s, super::super::hud::Kind::Bad, t("hud.failed").to_owned(), text, now);
    }
}

/// The level and who talks, ten times a second on the pages that show them: whether they changed.
pub(in crate::settings) fn live(s: &mut State, now: Instant) -> bool {
    let m = &mut s.menu.look.player;
    if !m.open || !matches!(m.page, Page::Voice(View::Home | View::Players)) || m.voice.live_at.is_some_and(|at| now < at + LIVE_EVERY) {
        return false;
    }
    m.voice.live_at = Some(now);
    let is = linkomods::voice_live();
    let changed = is != m.voice.live;
    m.voice.live = is;
    changed
}

fn head(mut rows: Vec<Row>, key: &str) -> Vec<Row> {
    if let Some(r) = rows.first_mut() {
        r.head = Some(t(key).to_owned());
    }
    rows
}

/// The rows of these pages.
pub(super) fn rows(view: View, m: &Menu, lobby: &Lobby) -> Vec<Row> {
    let Some(v) = of(lobby) else { return vec![Row { dim: true, ..row(why("no_server", ""), "", Kind::Info) }] };
    match view {
        View::Home => home(m, lobby, v),
        View::Range => [("whisper", 3), ("normal", 15), ("shout", 30)]
            .into_iter()
            .map(|(id, metres)| pick(now_of(m, v, "range") == id, t(&format!("rp.voice.range.{id}")).to_owned(), tf("rp.give.dist", &[&metres]), set("voice_range", "range", id)))
            .collect(),
        View::Volume => percents(now_of(m, v, "volume"), "voice_volume", "volume"),
        View::Gain => percents(now_of(m, v, "mic_gain"), "voice_mic_gain", "mic_gain"),
        View::Input => devices(m, v, "in", "in_dev"),
        View::Output => devices(m, v, "out", "out_dev"),
        View::Players => players(m, lobby, v),
        View::Key(w) => vec![
            row(t(w.label()), key_label(v.key(w.status())), Kind::Info),
            Row { dim: true, ..row(t("rp.voice.key.press"), "", Kind::Info) },
        ],
        View::Call => call(m, lobby, v),
    }
}

/// One of a page's choices: the one there is now ticked.
fn pick(now: bool, label: String, value: String, kind: Kind) -> Row {
    Row { icon: if now { "check" } else { "" }, ..row(label, value, kind) }
}

fn percents(now: &str, cmd: &'static str, key: &'static str) -> Vec<Row> {
    PERCENTS.into_iter().map(|p| pick(now.parse() == Ok(p), format!("{p} %"), String::new(), set(cmd, key, &p.to_string()))).collect()
}

/// The device set: its name, the system's own, or its id when it is not here now.
fn device_name(v: &Voice, kind: &str, id: &str) -> String {
    if id.is_empty() || id == "default" {
        return t("rp.voice.dev.default").to_owned();
    }
    v.devs.iter().find(|d| d.kind == kind && d.id == id).map_or_else(|| id.to_owned(), |d| d.name.clone())
}

fn devices(m: &Menu, v: &Voice, kind: &'static str, key: &'static str) -> Vec<Row> {
    let now = now_of(m, v, key);
    let to = |id: &str| order("voice_device", vec![("kind", kind.to_owned()), ("id", id.to_owned())], Some((key, id)));
    let system = v.devs.iter().find(|d| d.kind == kind && d.default).map_or(String::new(), |d| d.name.clone());
    let mut out = vec![Row { sub: system, ..pick(now.is_empty() || now == "default", t("rp.voice.dev.default").to_owned(), String::new(), to("default")) }];
    out.extend(v.devs.iter().filter(|d| d.kind == kind).map(|d| pick(now == d.id, d.name.clone(), String::new(), to(&d.id))));
    out
}

fn home(m: &Menu, lobby: &Lobby, v: &Voice) -> Vec<Row> {
    let mut out: Vec<Row> = call_row(lobby).into_iter().collect();
    match v.key("state") {
        "ready" => {}
        "connecting" => out.push(Row { dim: true, ..row(t("rp.voice.connecting"), "", Kind::Info) }),
        _ => out.push(Row { dim: true, ..row(why(v.key("why_code"), v.key("why")), "", Kind::Info) }),
    }
    let mic = is_on(now_of(m, v, "mic"));
    let test = is_on(now_of(m, v, "test"));
    let always = now_of(m, v, "mode") == "always";
    let missing = |key: &str| (v.key(key) == "1").then(|| t("rp.voice.dev.missing").to_owned());
    let key = |w: Which| Row { icon: "sliders", ..row(t(w.label()), key_label(now_of(m, v, w.status())), Kind::Go(Page::Voice(View::Key(w)))) };
    let percent = |key: &str| format!("{} %", now_of(m, v, key).parse::<i64>().unwrap_or(100));
    let mut talk = vec![
        Row { icon: "mic", toggle: Some(mic), ..row(t("rp.voice.mic"), "", set("voice_mic", "mic", on_off(!mic))) },
        Row { icon: "chat", ..row(t("rp.voice.mode"), t(if always { "rp.voice.mode.always" } else { "rp.voice.mode.ptt" }), set("voice_mode", "mode", if always { "ptt" } else { "always" })) },
    ];
    if !always {
        talk.push(key(Which::Talk));
    }
    let range = match now_of(m, v, "range") {
        r @ ("whisper" | "shout") => r,
        _ => "normal",
    };
    talk.push(Row { icon: "users", ..row(t("rp.voice.range"), t(&format!("rp.voice.range.{range}")), Kind::Go(Page::Voice(View::Range))) });
    out.extend(head(talk, "rp.voice.head.talk"));
    let mut sound = vec![
        Row { icon: "mic", reason: missing("in_dev_missing"), ..row(t("rp.voice.in"), device_name(v, "in", now_of(m, v, "in_dev")), Kind::Go(Page::Voice(View::Input))) },
        Row { icon: "sliders", ..row(t("rp.voice.gain"), percent("mic_gain"), Kind::Go(Page::Voice(View::Gain))) },
        Row { icon: "repeat", toggle: Some(test), sub: t("rp.voice.test.sub").to_owned(), ..row(t("rp.voice.test"), "", set("voice_test", "test", on_off(!test))) },
    ];
    if test || (mic && m.voice.live.talking) {
        sound.push(Row { bar: Some(f32::from(m.voice.live.level.min(100)) / 100.0), ..row(t("rp.voice.level"), "", Kind::Info) });
    }
    sound.push(Row { icon: "volume", reason: missing("out_dev_missing"), ..row(t("rp.voice.out"), device_name(v, "out", now_of(m, v, "out_dev")), Kind::Go(Page::Voice(View::Output))) });
    sound.push(Row { icon: "volume", ..row(t("rp.voice.volume"), percent("volume"), Kind::Go(Page::Voice(View::Volume))) });
    sound.push(Row { icon: "users", sub: t("rp.voice.players.sub").to_owned(), ..row(t("rp.voice.players"), "", Kind::Go(Page::Voice(View::Players))) });
    out.extend(head(sound, "rp.voice.head.sound"));
    out.extend(head(vec![key(Which::Answer), key(Which::Decline)], "rp.voice.head.calls"));
    out
}

/// The others on the server: heard or muted for this player alone, and who talks now.
fn players(m: &Menu, lobby: &Lobby, v: &Voice) -> Vec<Row> {
    let muted: Vec<&str> = now_of(m, v, "muted").split('|').filter(|u| !u.is_empty()).collect();
    let mut out: Vec<Row> = lobby
        .members
        .iter()
        .filter(|p| !p.uid.is_empty() && p.state != "left")
        .map(|p| {
            let heard = !muted.contains(&p.uid.as_str());
            let mut then: Vec<&str> = muted.iter().copied().filter(|u| *u != p.uid).collect();
            if heard {
                then.push(&p.uid);
            }
            let talks = heard && m.voice.live.talkers.contains(&p.uid);
            Row {
                icon: if talks { "volume" } else { "user" },
                toggle: Some(heard),
                sub: if talks { t("rp.voice.talks").to_owned() } else { String::new() },
                ..row(p.name.clone(), "", order("voice_mute", vec![("uid", p.uid.clone()), ("value", on_off(heard).to_owned())], Some(("muted", &then.join("|")))))
            }
        })
        .collect();
    if out.is_empty() {
        out.push(Row { dim: true, ..row(t("rp.voice.nobody"), "", Kind::Info) });
    }
    out
}

/// The call: who, how it goes, and what can be done.
fn call(m: &Menu, lobby: &Lobby, v: &Voice) -> Vec<Row> {
    let (state, number) = (v.key("call_state"), v.key("call_number"));
    if state.is_empty() || state == "none" {
        // Just dialled, the mod has not said yet.
        let text = if m.voice.asked.is_some() { "rp.call.dialing" } else { "rp.call.none" };
        return vec![Row { dim: true, ..row(t(text), "", Kind::Info) }];
    }
    let id = || vec![("id", v.key("call_id").to_owned())];
    let mut out = vec![Row { icon: "user", sub: super::super::rp::passport_text(number), value_tone: Some(if going(state) { OK } else { BAD }), ..row(who(lobby, v), call_text(v), Kind::Info) }];
    match state {
        "ringing_in" => {
            out.push(Row { icon: "phone", rule_above: true, ..row(t("rp.call.answer"), "", order("call_answer", id(), None)) });
            out.push(Row { icon: "x", ..row(t("rp.call.decline"), "", order("call_decline", id(), None)) });
        }
        s if going(s) => {
            let mic = is_on(now_of(m, v, "mic"));
            out.push(Row { icon: "mic", rule_above: true, toggle: Some(mic), ..row(t("rp.voice.mic"), "", set("voice_mic", "mic", on_off(!mic))) });
            out.push(Row { icon: "x", ..row(t("rp.call.hangup"), "", order("call_hangup", Vec::new(), None)) });
        }
        _ if !number.is_empty() => out.push(Row { icon: "phone", rule_above: true, ..row(t("rp.call.again"), "", order("call", vec![("number", number.to_owned())], None)) }),
        _ => {}
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    const STATUS: &str = "state=connected\nme=Linko\n[player]\nname=Анна\nstate=playing\nuid=p_1\n[player]\nname=Пётр\nstate=playing\nuid=p_2\n[player]\nname=Старый\nstate=playing\n\
        [account]\nserver=RP\n[rp]\npassport=123456\nphone=1\n[rp_contact]\npassport=654321\nname=Анна Линко\nnote=Аня\n";
    const VOICE: &str = "[voice]\nstate=ready\nmic=off\nmode=ptt\nkey=N\nrange=normal\nin_dev=usb\nout_dev=default\nin_dev_missing=0\nvolume=100\nmic_gain=125\ntest=off\nmuted=p_2\nanswer_key=pageup\ndecline_key=0xDB\n";
    const DEVS: &str = "[voice_dev]\nkind=in\nid=usb\nname=Микрофон (USB = 2)\n[voice_dev]\nkind=in\nid=web\nname=Камера\ndefault=1\n[voice_dev]\nkind=out\nid=spk\nname=Колонки\ndefault=1\n";

    fn lobby(voice: &str) -> Lobby {
        linkomods::tests_parse(&format!("{STATUS}{voice}{DEVS}"))
    }

    fn with(call: &str) -> Lobby {
        lobby(&format!("{VOICE}{call}"))
    }

    fn sent(rows: &[Row], cmd: &str) -> Vec<Vec<(&'static str, String)>> {
        rows.iter().filter_map(|r| if let Kind::Voice(o) = &r.kind { (o.cmd == cmd).then(|| o.keys.clone()) } else { None }).collect()
    }

    fn by<'a>(rows: &'a [Row], label: &str) -> &'a Row {
        rows.iter().find(|r| r.label == label).unwrap_or_else(|| panic!("{label}"))
    }

    fn state_at(page: Page) -> State {
        let mut s = State { path: Default::default(), file: crate::settings::file::File::parse(""), opts: Vec::new(), menu: Default::default(), manager: None, live: false, applied: false };
        s.menu.look.player.open = true;
        s.menu.look.player.page = page;
        s
    }

    /// The settings as the mod's status has them; each press is the contract's command.
    /// A key is set with the character menu's own key beside it, for the mod's check.
    #[test]
    fn a_key_goes_with_the_editors_key() {
        for (which, cmd, first) in [(Which::Talk, "voice_key", None), (Which::Answer, "call_key", Some("answer")), (Which::Decline, "call_key", Some("decline"))] {
            let o = key_order(which, "F7".to_owned(), "F4".to_owned());
            let mut want: Vec<(&str, String)> = first.map(|w| ("which", w.to_owned())).into_iter().collect();
            want.extend([("key", "F7".to_owned()), ("editor", "F4".to_owned())]);
            assert!(o.cmd == cmd && o.keys == want, "{cmd}");
        }
    }

    #[test]
    fn the_voices_page_shows_the_mods_settings_and_sends_its_orders() {
        let _g = crate::settings::test_globals();
        let l = with("");
        let m = Menu::default();
        let home = rows(View::Home, &m, &l);
        assert_eq!(by(&home, t("rp.voice.mic")).toggle, Some(false));
        assert_eq!(sent(&home, "voice_mic"), [vec![("value", "on".to_owned())]]);
        assert_eq!(sent(&home, "voice_mode"), [vec![("value", "always".to_owned())]]);
        assert_eq!(by(&home, t("rp.voice.key")).value, "N");
        assert_eq!((by(&home, t("rp.voice.key.answer")).value.as_str(), by(&home, t("rp.voice.key.decline")).value.as_str()), ("Page Up", "["));
        assert_eq!(by(&home, t("rp.voice.in")).value, "Микрофон (USB = 2)");
        assert_eq!(by(&home, t("rp.voice.out")).value, t("rp.voice.dev.default"));
        assert_eq!((by(&home, t("rp.voice.gain")).value.as_str(), by(&home, t("rp.voice.volume")).value.as_str()), ("125 %", "100 %"));
        assert!(!home.iter().any(|r| r.bar.is_some()), "no level while nothing is heard");
        let ranges = rows(View::Range, &m, &l);
        assert_eq!(ranges.iter().map(|r| r.icon).collect::<Vec<_>>(), ["", "check", ""]);
        assert_eq!(sent(&ranges, "voice_range").len(), 3);
        let input = rows(View::Input, &m, &l);
        assert_eq!(input[0].sub, "Камера", "which one the system's own is");
        assert_eq!(sent(&input, "voice_device")[1], vec![("kind", "in".to_owned()), ("id", "usb".to_owned())]);
        assert_eq!(rows(View::Output, &m, &l).len(), 2);
        assert_eq!(sent(&rows(View::Volume, &m, &l), "voice_volume").last().unwrap()[0].1, "200");
        // Those the mod gave a uid: heard, or muted for this player.
        let who = rows(View::Players, &m, &l);
        assert_eq!(who.iter().map(|r| (r.label.as_str(), r.toggle)).collect::<Vec<_>>(), [("Анна", Some(true)), ("Пётр", Some(false))]);
        assert_eq!(sent(&who, "voice_mute"), [vec![("uid", "p_1".to_owned()), ("value", "on".to_owned())], vec![("uid", "p_2".to_owned()), ("value", "off".to_owned())]]);
        // Always talking needs no key; a device gone is said.
        let l = lobby(&VOICE.replace("mode=ptt", "mode=always").replace("in_dev_missing=0", "in_dev_missing=1"));
        let home = rows(View::Home, &m, &l);
        assert!(!home.iter().any(|r| r.label == t("rp.voice.key")));
        assert_eq!(by(&home, t("rp.voice.in")).reason.as_deref(), Some(t("rp.voice.dev.missing")));
    }

    /// Nothing of the voice with a mod that has none; why it does not work otherwise.
    #[test]
    fn without_voice_there_are_no_rows_of_it() {
        let _g = crate::settings::test_globals();
        let m = Menu::default();
        for l in [linkomods::tests_parse(STATUS), lobby(&VOICE.replace("state=ready", "state=off"))] {
            assert!(main_row(&m, &l).is_none() && call_row(&l).is_none() && dial_row(&l, "").is_none());
        }
        let l = lobby(&VOICE.replace("state=ready", "state=error\nwhy_code=voice_off"));
        assert!(main_row(&m, &l).is_some() && dial_row(&l, "654321").is_none());
        assert_eq!(rows(View::Home, &m, &l)[0].label, t("rp.voice.why.voice_off"));
        let l = lobby(&VOICE.replace("state=ready", "state=error\nwhy_code=new_code\nwhy=Своё = слово"));
        assert_eq!(rows(View::Home, &m, &l)[0].label, "Своё = слово", "a newer mod's reason in its words");
        for code in WHY {
            assert_ne!(t(&format!("rp.voice.why.{code}")), format!("rp.voice.why.{code}"));
        }
    }

    /// A call through its states: answered, declined, hung up, called again; the contact's name.
    #[test]
    fn a_call_is_answered_hung_up_and_made_again() {
        let _g = crate::settings::test_globals();
        let m = Menu::default();
        let l = with("call_state=ringing_in\ncall_id=9\ncall_number=654321\ncall_name=Анна Линко\n");
        let top = call_row(&l).unwrap();
        assert_eq!((top.label.as_str(), top.sub.as_str()), ("Аня", t("rp.call.ringing_in")));
        let list = rows(View::Call, &m, &l);
        let id = vec![("id", "9".to_owned())];
        assert_eq!((sent(&list, "call_answer"), sent(&list, "call_decline")), (vec![id.clone()], vec![id]));
        let list = rows(View::Call, &m, &with("call_state=talking\ncall_number=222222\ncall_s=65\n"));
        assert_eq!((list[0].label.as_str(), list[0].value.as_str()), ("222\u{a0}222", "1:05"));
        assert!(sent(&list, "call_hangup").len() == 1 && sent(&list, "voice_mic").len() == 1);
        let l = with("call_state=busy\ncall_number=654321\n");
        let list = rows(View::Call, &m, &l);
        assert_eq!(list[0].value, t("rp.voice.why.busy"));
        assert_eq!(sent(&list, "call"), [vec![("number", "654321".to_owned())]]);
        assert!(call_row(&l).is_none(), "it is over");
        assert_eq!(rows(View::Call, &m, &with("call_state=ended\n"))[0].value, t("rp.call.ended"));
        assert_eq!(rows(View::Call, &m, &with("call_state=none\n"))[0].label, t("rp.call.none"));
    }

    /// What was picked is shown until the status says it; a refusal takes it back and is said.
    #[test]
    fn a_refused_setting_goes_back() {
        let _g = crate::settings::test_globals();
        let mut s = state_at(Page::Voice(View::Home));
        let now = Instant::now();
        let mut l = with("");
        let key = |s: &State, l: &Lobby| by(&rows(View::Home, &s.menu.look.player, l), t("rp.voice.key")).value.clone();
        s.menu.look.player.voice.want = Some(("key", "Y".into(), now));
        s.menu.look.player.voice.asked = Some((5, now));
        assert_eq!(key(&s, &l), "Y");
        l.command = "4:error:key_taken".into();
        poll(&mut s, Some(&l), now);
        assert_eq!(key(&s, &l), "Y", "another order's answer");
        l.command = "5:error:key_taken".into();
        poll(&mut s, Some(&l), now);
        assert_eq!((key(&s, &l).as_str(), s.menu.note.as_deref()), ("N", Some(t("rp.voice.why.key_taken"))));
        assert!(s.menu.look.player.voice.asked.is_none());
    }

    /// The names the mod reads (`key_code`), for the keys that may be set only.
    #[test]
    fn a_key_is_named_as_the_mod_reads_it() {
        for (vk, name) in [(0x4E, "N"), (0x31, "1"), (0x30, "0x30"), (0x70, "F1"), (0x78, "F9"), (0x7A, "F11"), (0x87, "F24"), (0xA0, "lshift"), (0x21, "pageup"), (0x14, "capslock"), (0xC0, "0xC0"), (0x65, "0x65")] {
            assert_eq!(key_name(vk).as_deref(), Some(name));
        }
        for vk in [0x1B, 0x0D, 0x08, 0x25, 0x26, 0x27, 0x28, 0x24, 0x79, 0x01, 0x5B] {
            assert_eq!(key_name(vk), None, "{vk:#x}");
        }
        assert_eq!((key_label("0x65").as_str(), key_label("0xA4").as_str(), key_label("n").as_str(), key_label("f9").as_str()), ("Num 5", "Left Alt", "N", "F9"));
    }

    #[test]
    fn the_pages_go_back_and_paint() {
        let _g = crate::settings::test_globals();
        let l = with("call_state=talking\ncall_number=654321\ncall_s=65\n");
        let a = l.account.clone().unwrap();
        for view in [View::Home, View::Range, View::Volume, View::Gain, View::Input, View::Output, View::Players, View::Key(Which::Talk), View::Call] {
            let mut s = state_at(Page::Voice(view));
            assert!(paint_with_hits(&super::super::view(&s, &l, &a), 1920, 1080).is_some(), "{view:?}");
            back(&mut s);
            assert_eq!(s.menu.look.player.page, view.back());
        }
    }

    /// The pages as pictures, to look at (`LARP_MENU_SHOT`: the folder).
    #[test]
    #[ignore = "writes pictures for a person to look at"]
    fn rp_pictures_voice() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        let l = with("call_state=ringing_in\ncall_id=9\ncall_number=654321\n");
        let a = l.account.clone().unwrap();
        for (name, page) in [("home", Page::Voice(View::Home)), ("players", Page::Voice(View::Players)), ("key", Page::Voice(View::Key(Which::Talk))), ("call", Page::Voice(View::Call)), ("phone", Page::Phone)] {
            let mut s = state_at(page);
            s.menu.look.player.voice.want = Some(("test", "on".into(), Instant::now()));
            s.menu.look.player.voice.live = VoiceLive { level: 60, talking: true, talkers: vec!["p_1".into()] };
            let (((w, h, px), _), _) = paint_with_hits(&super::super::view(&s, &l, &a), 1920, 1080).unwrap();
            std::fs::write(std::path::Path::new(&dir).join(format!("rp-voice-{name}.bmp")), crate::settings::look::tests::bmp(w, h, &px)).unwrap();
        }
    }
}
