//! LinkoArts: what a LinkoArts server shows over the game outside the menus
//! (`LinkoArts-Online-дизайн.md`, 2.5 and 2.6).
//!
//! * At the top right: the notices (a purchase and its refusal, players coming and going, the
//!   admin mode, the server's word: the online mod's `[notice]` sections), at most three, the
//!   newest on top, the same one twice as «×2»; four seconds each, a refusal six. Above them the
//!   token balance for five seconds after it changes (with «−5» or «+N» beside it, and all the
//!   while Home is open), and «АДМИН» while the admin mode is on.
//! * On the left: the lobby's chat (`[chat]`, `[chat_line]`). At rest its last lines, each gone
//!   ten seconds after it came (first to 55 %, then wholly); open with T: the last lines on a
//!   ground, a field with «Всем | Рядом» (Tab), the text and «15/200», Enter sends, ↑ the last
//!   message again, Esc shuts. The server's refusals (too often, muted) are a red line.
//!
//! The mod writes the status file once a second; what changed is painted again then, and as the
//! notices and lines age (`tick`).

use std::sync::Arc;
use std::time::{Duration, Instant};

use super::super::menu::linkomods::{self, Chat, Lobby};
use super::greet::tokens_text;
use super::*;

/// How long a notice stays: a refusal longer.
const NOTICE_FOR: Duration = Duration::from_secs(4);
const REFUSAL_FOR: Duration = Duration::from_secs(6);
/// The most notices at once.
const NOTICES: usize = 3;
/// How long the balance shows after it changed.
const BALANCE_FOR: Duration = Duration::from_secs(5);
/// A chat line at rest: whole for this long, then dimmed for two seconds, then gone.
const LINE_FOR: u64 = 10;
const LINE_DIM: u64 = 2;
/// The most a message may be (the server's limit).
const CHAT_MOST: usize = 200;
/// Lines shown at rest, and in the open window.
const AT_REST: usize = 8;

/// A notice's kind: its colour and its sign.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(in crate::settings) enum Kind {
    Info,
    Ok,
    Warn,
    Bad,
}

impl Kind {
    fn parse(word: &str) -> Kind {
        match word {
            "ok" => Kind::Ok,
            "warn" => Kind::Warn,
            "bad" => Kind::Bad,
            _ => Kind::Info,
        }
    }

    fn colour(self) -> Rgb {
        match self {
            Kind::Info => ACCENT,
            Kind::Ok => OK,
            Kind::Warn => WARN,
            Kind::Bad => BAD,
        }
    }

    fn sign(self) -> &'static str {
        match self {
            Kind::Info => "i",
            Kind::Ok => "✓",
            Kind::Warn => "!",
            Kind::Bad => "✕",
        }
    }
}

#[derive(Debug, Clone, PartialEq)]
struct Toast {
    kind: Kind,
    title: String,
    text: String,
    times: u32,
    at: Instant,
}

/// What the HUD keeps.
#[derive(Debug, Default)]
pub(in crate::settings) struct Hud {
    /// The chat's field is open (T): the keys are its.
    pub(in crate::settings) chat_open: bool,
    input: String,
    near: bool,
    /// What this player sent, newest last, and which ↑ is on.
    sent: Vec<String>,
    recall: Option<usize>,
    toasts: Vec<Toast>,
    /// The newest `[notice]` shown; `None` before the first look (the old ones are not shown).
    notice_n: Option<u64>,
    /// The balance last seen, and the change shown with since when.
    balance: Option<i64>,
    change: Option<(i64, Instant)>,
    /// The game money the same way (bought with tokens: «+60 000»).
    money: Option<i64>,
    money_change: Option<(i64, Instant)>,
    admin: Option<bool>,
    /// The chat as the status file said last, and a refusal of the mod's own (an order's).
    chat: Option<Chat>,
    asked: Option<u64>,
    own_error: Option<(String, u64)>,
    /// Whether the HUD is for this game now (a LinkoArts server with accounts).
    on: bool,
    /// Home is open: the balance shows.
    pub(in crate::settings) home: bool,
    /// What was painted last at the top right and on the left, by what they show.
    right: String,
    left: String,
    ticked: Option<Instant>,
}

impl Hud {
    /// The notices' titles and texts, for tests.
    #[cfg(test)]
    pub(in crate::settings) fn toasts_for_test(&self) -> Vec<String> {
        self.toasts.iter().map(|t| format!("{} {}", t.title, t.text)).collect()
    }
}

/// The time now in unix seconds.
fn unix_now() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs())
}

/// A notice for the top right (a purchase, the admin mode): the same one again counts «×2».
pub(in crate::settings) fn push(s: &mut State, kind: Kind, title: String, text: String, now: Instant) {
    let h = &mut s.menu.look.hud;
    if let Some(t) = h.toasts.iter_mut().find(|t| t.title == title && t.text == text) {
        t.times += 1;
        t.at = now;
    } else {
        h.toasts.push(Toast { kind, title, text, times: 1, at: now });
    }
    h.toasts.sort_by_key(|t| t.at);
    while h.toasts.len() > NOTICES {
        h.toasts.remove(0);
    }
}

/// What the status file says now (about once a second): new notices, the balance, the admin
/// mode, the chat.
pub(in crate::settings) fn poll(s: &mut State, lobby: Option<&Lobby>, now: Instant) {
    let on = super::player::available(lobby);
    s.menu.look.hud.on = on;
    let Some(lobby) = lobby.filter(|_| on) else {
        let h = &mut s.menu.look.hud;
        h.chat = None;
        h.chat_open = false;
        repaint(s, now);
        return;
    };
    let newest = lobby.notices.iter().map(|n| n.n).max();
    let seen = s.menu.look.hud.notice_n;
    for n in lobby.notices.iter().filter(|n| seen.is_some_and(|seen| n.n > seen)) {
        push(s, Kind::parse(&n.kind), n.title.clone(), n.text.clone(), now);
    }
    if let Some(newest) = newest {
        s.menu.look.hud.notice_n = Some(seen.map_or(newest, |seen| seen.max(newest)));
    } else if seen.is_none() {
        s.menu.look.hud.notice_n = Some(0);
    }
    if let Some(a) = lobby.account.as_ref() {
        let h = &mut s.menu.look.hud;
        if let (Some(was), Some(is)) = (h.balance, a.mur_tokens)
            && was != is
        {
            h.change = Some((is - was, now));
        }
        h.balance = a.mur_tokens;
        if let (Some(was), Some(is)) = (h.money, a.money)
            && was != is
        {
            h.money_change = Some((is - was, now));
        }
        h.money = a.money;
        let admin = a.admin_mode;
        let was = h.admin.replace(admin);
        if was.is_some_and(|was| was != admin) {
            let (title, text) = if admin { ("hud.admin.on", "hud.admin.on_text") } else { ("hud.admin.off", "") };
            push(s, Kind::Warn, t(title).to_owned(), t(text).to_owned(), now);
        }
    }
    let h = &mut s.menu.look.hud;
    // An order the mod refused at once (too long, muted…).
    if let Some(id) = h.asked {
        let prefix = format!("{id}:");
        if let Some(rest) = lobby.command.strip_prefix(&prefix) {
            if let Some(why) = rest.strip_prefix("error:") {
                h.own_error = Some((chat_refusal(why, None), unix_now()));
            }
            h.asked = None;
        }
    }
    h.chat = lobby.chat.clone();
    if h.chat.is_none() {
        h.chat_open = false;
    }
    repaint(s, now);
}

/// Between two looks at the status file: notices and lines that age are painted again.
pub(in crate::settings) fn tick(s: &mut State, now: Instant) {
    let h = &mut s.menu.look.hud;
    h.home = s.menu.look.player.open;
    // Four times a second is enough for what ages (a notice's bar, a line going away).
    if h.on && h.ticked.is_none_or(|at| now.saturating_duration_since(at) >= Duration::from_millis(250)) {
        h.ticked = Some(now);
        repaint(s, now);
    }
}

/// A chat refusal in the player's words: the server's own text when it gave one.
fn chat_refusal(code: &str, retry_ms: Option<u64>) -> String {
    match code {
        "rate_limited" | "chat_rate" => larp_core::i18n::format("chat.refused.rate_limited", &[&retry_ms.map_or(1, |ms| ms.div_ceil(1000).max(1))]),
        "chat_empty" => t("chat.refused.chat_empty").to_owned(),
        "chat_too_long" => t("chat.refused.chat_too_long").to_owned(),
        "muted" => t("chat.refused.muted").to_owned(),
        "not_connected" => t("chat.refused.not_connected").to_owned(),
        other => larp_core::i18n::format("chat.refused.other", &[&other]),
    }
}

/// The chat's field opened (T).
pub(in crate::settings) fn open_chat(s: &mut State) -> bool {
    let h = &mut s.menu.look.hud;
    if !h.on || h.chat.is_none() {
        return false;
    }
    h.chat_open = true;
    h.recall = None;
    repaint(s, Instant::now());
    true
}

pub(in crate::settings) fn close_chat(s: &mut State) {
    s.menu.look.hud.chat_open = false;
    repaint(s, Instant::now());
}

/// The field's keys, newly down (`shift`: a Shift key is held). Whether the chat is still open.
pub(in crate::settings) fn chat_keys(s: &mut State, fresh: &[u8], shift: bool) -> bool {
    chat_keys_with(s, fresh, shift, typed_char, |text, near| {
        linkomods::multi_command("chat", &[("ch", if near { "near" } else { "all" }), ("text", text)])
    })
}

fn chat_keys_with(
    s: &mut State,
    fresh: &[u8],
    shift: bool,
    typed: fn(u8, bool) -> Option<char>,
    send: impl Fn(&str, bool) -> Result<u64, String>,
) -> bool {
    let h = &mut s.menu.look.hud;
    for &vk in fresh {
        match vk {
            0x1B => {
                h.chat_open = false;
                break;
            }
            0x0D => {
                let text = h.input.trim().to_owned();
                if !text.is_empty() {
                    match send(&text, h.near) {
                        Ok(id) => {
                            h.asked = Some(id);
                            h.own_error = None;
                        }
                        Err(e) => h.own_error = Some((e, unix_now())),
                    }
                    h.sent.retain(|m| m != &text);
                    h.sent.push(text);
                    if h.sent.len() > 20 {
                        h.sent.remove(0);
                    }
                }
                h.input.clear();
                h.chat_open = false;
                break;
            }
            0x09 => h.near = !h.near,
            0x08 => {
                h.input.pop();
            }
            0x26 => {
                // ↑: the messages sent, newest first.
                let at = h.recall.unwrap_or(h.sent.len()).saturating_sub(1);
                if let Some(m) = h.sent.get(at) {
                    h.input = m.clone();
                    h.recall = Some(at);
                }
            }
            _ => {
                if let Some(c) = typed(vk, shift)
                    && h.input.chars().count() < CHAT_MOST
                {
                    h.input.push(c);
                }
            }
        }
    }
    let open = h.chat_open;
    repaint(s, Instant::now());
    open
}

/// The character a key writes on the game window's keyboard layout, Shift as held.
#[cfg(windows)]
fn typed_char(vk: u8, shift: bool) -> Option<char> {
    use windows_sys::Win32::UI::Input::KeyboardAndMouse::{GetKeyboardLayout, MAPVK_VK_TO_VSC, MapVirtualKeyExW, ToUnicodeEx};
    use windows_sys::Win32::UI::WindowsAndMessaging::{GetForegroundWindow, GetWindowThreadProcessId};
    if !matches!(vk, 0x20 | 0x30..=0x39 | 0x41..=0x5A | 0x60..=0x6F | 0xBA..=0xC0 | 0xDB..=0xDF | 0xE2) {
        return None;
    }
    let mut state = [0u8; 256];
    if shift {
        state[0x10] = 0x80;
    }
    // SAFETY: plain queries; the state and the buffer are ours. Flag 4 leaves the keyboard's
    // dead-key state alone.
    let c = unsafe {
        let layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), std::ptr::null_mut()));
        let scan = MapVirtualKeyExW(u32::from(vk), MAPVK_VK_TO_VSC, layout);
        let mut out = [0u16; 4];
        let n = ToUnicodeEx(u32::from(vk), scan, state.as_ptr(), out.as_mut_ptr(), out.len() as i32, 4, layout);
        (n == 1).then(|| char::from_u32(u32::from(out[0]))).flatten()
    };
    c.filter(|c| !c.is_control())
}

#[cfg(not(windows))]
fn typed_char(vk: u8, shift: bool) -> Option<char> {
    match vk {
        0x20 => Some(' '),
        0x30..=0x39 => Some(vk as char),
        0x41..=0x5A if shift => Some(vk as char),
        0x41..=0x5A => Some((vk as char).to_ascii_lowercase()),
        _ => None,
    }
}

/// What the top right shows now, and when it next changes by itself.
#[derive(Clone, PartialEq)]
struct RightView {
    toasts: Vec<(Kind, String, String, u32, String, f32)>,
    balance: Option<i64>,
    change: Option<i64>,
    money: Option<i64>,
    money_change: Option<i64>,
    admin: bool,
    text: f32,
}

/// One chat line as shown: its tag, the name and its tone, the text, how solid.
#[derive(Clone, PartialEq)]
struct ChatShown {
    tag: Option<(String, Rgb)>,
    name: String,
    name_tone: Rgb,
    text: String,
    tone: Rgb,
    alpha: f32,
}

#[derive(Clone, PartialEq)]
struct LeftView {
    open: bool,
    lines: Vec<ChatShown>,
    input: String,
    near: bool,
    muted: Option<String>,
    text: f32,
}

fn right_view(s: &State, now: Instant) -> RightView {
    let h = &s.menu.look.hud;
    let toasts = h
        .toasts
        .iter()
        .rev()
        .filter(|n| now.saturating_duration_since(n.at) < if n.kind == Kind::Bad { REFUSAL_FOR } else { NOTICE_FOR })
        .map(|n| {
            let span = if n.kind == Kind::Bad { REFUSAL_FOR } else { NOTICE_FOR };
            // The bar of the time left, in quarters, so it is not painted every frame.
            let left = 1.0 - (now.saturating_duration_since(n.at).as_secs_f32() / span.as_secs_f32());
            (n.kind, n.title.clone(), n.text.clone(), n.times, t("hud.now").to_owned(), (left * 4.0).ceil() / 4.0)
        })
        .collect();
    let change = h.change.filter(|(_, at)| now.saturating_duration_since(*at) < BALANCE_FOR);
    let money_change = h.money_change.filter(|(_, at)| now.saturating_duration_since(*at) < BALANCE_FOR);
    RightView {
        money: h.money.filter(|_| money_change.is_some()),
        money_change: money_change.map(|(d, _)| d),
        toasts,
        balance: h.balance.filter(|_| change.is_some() || h.home),
        change: change.map(|(d, _)| d),
        admin: h.admin == Some(true),
        text: text_size(s).2,
    }
}

fn left_view(s: &State, now_unix: u64) -> Option<LeftView> {
    let h = &s.menu.look.hud;
    let chat = h.chat.as_ref()?;
    let mut lines: Vec<(u64, ChatShown)> = chat
        .lines
        .iter()
        .map(|l| {
            let (tag, name_tone) = if l.admin {
                (Some((t("chat.tag.admin").to_owned(), WARN)), WARN)
            } else if l.ch == "near" {
                (Some((t("chat.tag.near").to_owned(), OK)), if l.mine { WHITE } else { ACCENT_FG })
            } else {
                (None, if l.mine { WHITE } else { ACCENT_FG })
            };
            (l.at, ChatShown { tag, name: l.name.clone(), name_tone, text: l.text.clone(), tone: FG, alpha: 1.0 })
        })
        .collect();
    // The server's refusal (once, for the line it came with), or the mod's own.
    if !chat.error_code.is_empty() {
        let text = if chat.error_text.is_empty() { chat_refusal(&chat.error_code, chat.retry_ms) } else { chat.error_text.clone() };
        let at = chat.lines.last().map_or(now_unix, |l| l.at.max(now_unix.saturating_sub(LINE_FOR)));
        lines.push((at, ChatShown { tag: None, name: String::new(), name_tone: BAD, text, tone: BAD, alpha: 1.0 }));
    }
    if let Some((why, at)) = &h.own_error {
        lines.push((*at, ChatShown { tag: None, name: String::new(), name_tone: BAD, text: why.clone(), tone: BAD, alpha: 1.0 }));
    }
    let open = h.chat_open;
    let shown: Vec<ChatShown> = lines
        .into_iter()
        .filter_map(|(at, mut l)| {
            if open {
                return Some(l);
            }
            let age = now_unix.saturating_sub(at);
            l.alpha = if age < LINE_FOR {
                1.0
            } else if age < LINE_FOR + LINE_DIM {
                0.55
            } else {
                return None;
            };
            Some(l)
        })
        .collect();
    let keep = if open { 30 } else { AT_REST };
    let shown = shown[shown.len().saturating_sub(keep)..].to_vec();
    let muted = match chat.muted_until.as_str() {
        "" => None,
        "perm" => Some(t("chat.muted_perm").to_owned()),
        until => {
            let left = until.parse::<u64>().unwrap_or(0).saturating_sub(now_unix);
            (left > 0).then(|| larp_core::i18n::format("chat.muted", &[&left.div_ceil(60)]))
        }
    };
    Some(LeftView { open, lines: shown, input: h.input.clone(), near: h.near, muted, text: text_size(s).2 })
}

/// Paints again what changed.
fn repaint(s: &mut State, now: Instant) {
    let on = s.menu.look.hud.on;
    let right = on.then(|| right_view(s, now)).filter(|v| !v.toasts.is_empty() || v.balance.is_some() || v.money.is_some() || v.admin);
    let key = right.as_ref().map_or(String::new(), |v| {
        format!("{:?}|{:?}|{:?}|{:?}|{:?}|{}", v.toasts.iter().map(|t| (&t.1, &t.2, t.3, t.5)).collect::<Vec<_>>(), v.balance, v.change, v.money, v.money_change, v.admin)
    });
    if key != s.menu.look.hud.right {
        s.menu.look.hud.right = key;
        match right {
            Some(v) => larp_gpu::overlay::show_painted_top_right(Arc::new(move |_w, h| paint_right(&v, h))),
            None => larp_gpu::overlay::hide_top_right(),
        }
    }
    let left = if on { left_view(s, unix_now()) } else { None }.filter(|v| v.open || !v.lines.is_empty());
    let key = left.as_ref().map_or(String::new(), |v| {
        format!(
            "{}|{}|{}|{:?}|{:?}",
            v.open,
            v.input,
            v.near,
            v.muted,
            v.lines.iter().map(|l| (&l.name, &l.text, (l.alpha * 100.0) as u32)).collect::<Vec<_>>()
        )
    });
    if key != s.menu.look.hud.left {
        s.menu.look.hud.left = key;
        match left {
            Some(v) => larp_gpu::overlay::show_painted_left(Arc::new(move |_w, h| paint_left(&v, h))),
            None => larp_gpu::overlay::hide_left(),
        }
    }
}

/// A painted picture with see-through ground: what was never painted stays clear.
fn clear_where_unpainted(c: &mut Canvas) -> Vec<[u8; 4]> {
    c.px().chunks_exact(4).map(|p| if p[3] == 0 && (p[0] | p[1] | p[2]) == 0 { [0, 0, 0, 0] } else { [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }] }).collect()
}

/// The top right: the capsules, then the notices, 420 wide.
fn paint_right(v: &RightView, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let k = h as f32 / 1080.0;
    let geo = Geo { k, ox: 0.0, oy: 0.0, text: v.text };
    let title = (HEAD_FACE, geo.px(20.0), 600);
    let body = (BODY_FACE, geo.px(17.0), 400);
    let small = (BODY_FACE, geo.px(14.0), 400);
    let width = geo.s(420.0);
    let scratch = &mut Canvas::new(8, 8, false)?;
    // The notices' heights: a text of two lines makes one taller.
    let wrapped: Vec<Vec<String>> = v.toasts.iter().map(|t| scratch.wrap(&t.2, body, width - geo.s(110.0)).into_iter().take(2).collect()).collect();
    let tall: Vec<f32> = wrapped.iter().map(|l| geo.s(84.0) + geo.s(22.0) * (l.len().max(1) - 1) as f32).collect();
    let top = if v.balance.is_some() || v.money.is_some() || v.admin { geo.s(64.0) } else { 0.0 };
    let height = top + tall.iter().map(|t| t + geo.s(12.0)).sum::<f32>();
    let (pw, ph) = (width.ceil() as u32, height.ceil().max(geo.s(44.0)) as u32);
    let mut c = Canvas::new(pw, ph, false)?;
    // The capsules, from the right: the balance, its change, «АДМИН».
    let mut x = width;
    let cap = geo.s(44.0);
    if let Some(n) = v.balance {
        let font = (HEAD_FACE, geo.px(22.0), 600);
        let text = n.to_string();
        let w = c.width(&text, font) + geo.s(58.0);
        c.capsule(x - w, 0.0, w, cap, GLASS);
        c.text(x - w + geo.s(18.0), cap / 2.0, "◆", (BODY_FACE, geo.px(18.0), 400), ACCENT_FG);
        c.text(x - w + geo.s(40.0), cap / 2.0, &text, font, FG);
        x -= w + geo.s(10.0);
        if let Some(d) = v.change {
            let text = if d < 0 { format!("−{}", -d) } else { format!("+{d}") };
            let w = c.width(&text, font);
            c.text(x - w, cap / 2.0, &text, font, if d < 0 { BAD } else { OK });
            x -= w + geo.s(14.0);
        }
    }
    if let Some(n) = v.money {
        let font = (HEAD_FACE, geo.px(22.0), 600);
        let text = format!("$ {}", super::player::grouped(n));
        let w = c.width(&text, font) + geo.s(36.0);
        c.capsule(x - w, 0.0, w, cap, GLASS);
        c.text(x - w + geo.s(18.0), cap / 2.0, &text, font, FG);
        x -= w + geo.s(10.0);
        if let Some(d) = v.money_change {
            let text = if d < 0 { super::player::grouped(d) } else { format!("+{}", super::player::grouped(d)) };
            let w = c.width(&text, font);
            c.text(x - w, cap / 2.0, &text, font, if d < 0 { BAD } else { OK });
            x -= w + geo.s(14.0);
        }
    }
    if v.admin {
        let font = (HEAD_FACE, geo.px(18.0), 700);
        let text = t("player.chip.admin");
        let w = c.width(text, font) + geo.s(40.0);
        c.capsule(x - w, 0.0, w, cap, (0x3A, 0x2C, 0x14));
        c.round_outline(x - w, 0.0, x, cap, cap / 2.0, geo.s(1.5), WARN, 0.8);
        c.text(x - w + geo.s(20.0), cap / 2.0, text, font, WARN);
    }
    let mut y = top;
    for (i, ((kind, head, _, times, when, left), lines)) in v.toasts.iter().zip(&wrapped).enumerate() {
        let th = tall[i];
        let col = kind.colour();
        c.round_rect(0.0, y, width, y + th, geo.s(16.0), GLASS, 0.96);
        c.rect(0.0, y + geo.s(8.0), geo.s(5.0), y + th - geo.s(8.0), col, 1.0, true);
        // The tile with the sign.
        let (tx, ty) = (geo.s(20.0), y + geo.s(18.0));
        c.round_rect(tx, ty, tx + geo.s(36.0), ty + geo.s(36.0), geo.s(10.0), col, 0.16);
        let sign_font = (HEAD_FACE, geo.px(20.0), 700);
        let sw = c.width(kind.sign(), sign_font);
        c.text(tx + (geo.s(36.0) - sw) / 2.0, ty + geo.s(18.0), kind.sign(), sign_font, col);
        let room = width - geo.s(70.0) - geo.s(70.0);
        let head = if *times > 1 { format!("{head} ×{times}") } else { head.clone() };
        let head = c.fitted(&head, title, room);
        c.text(geo.s(70.0), y + geo.s(30.0), &head, title, FG);
        for (j, line) in lines.iter().enumerate() {
            c.text(geo.s(70.0), y + geo.s(56.0) + geo.s(22.0) * j as f32, line, body, (0xC3, 0xC2, 0xC6));
        }
        c.text_right(width - geo.s(18.0), y + geo.s(26.0), when, small, FG4);
        // The newest: the time it has left.
        if i == 0 {
            c.rect(geo.s(8.0), y + th - geo.s(3.0), geo.s(8.0) + (width - geo.s(16.0)) * left, y + th - geo.s(1.0), col, 0.8, true);
        }
        y += th + geo.s(12.0);
    }
    Some((pw, ph, clear_where_unpainted(&mut c)))
}

/// The left: the chat, 600 wide and 400 high, its lines at the foot.
fn paint_left(v: &LeftView, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let k = h as f32 / 1080.0;
    let geo = Geo { k, ox: 0.0, oy: 0.0, text: v.text };
    let (pw, ph) = (geo.s(600.0).ceil() as u32, geo.s(400.0).ceil() as u32);
    let mut c = Canvas::new(pw, ph, false)?;
    let (w, hh) = (pw as f32, ph as f32);
    let font = (BODY_FACE, geo.px(19.0), 400);
    let name_font = (HEAD_FACE, geo.px(19.0), 600);
    let tag_font = (HEAD_FACE, geo.px(13.0), 600);
    let line_h = geo.s(26.0);
    let pad = geo.s(12.0);
    // The open window: its ground, the field and the keys at the foot.
    let lines_bottom = if v.open {
        let (y0, y1) = (geo.s(12.0), geo.s(360.0));
        {
            let px = c.px();
            for y in y0 as usize..(y1 as usize).min(ph as usize) {
                let a = 0.35 + 0.37 * (y as f32 - y0) / (y1 - y0);
                for x in 0..pw as usize {
                    let i = (y * pw as usize + x) * 4;
                    px[i..i + 4].copy_from_slice(&[GROUND.2, GROUND.1, GROUND.0, (a * 255.0) as u8]);
                }
            }
        }
        let (fy0, fy1) = (y1 - geo.s(70.0), y1 - geo.s(14.0));
        c.round_rect(pad, fy0, w - pad, fy1, geo.s(12.0), (0x1A, 0x18, 0x22), 1.0);
        c.round_outline(pad, fy0, w - pad, fy1, geo.s(12.0), geo.s(2.0), FOCUS, 0.75);
        // «Всем | Рядом».
        let mut x = pad + geo.s(10.0);
        let seg_font = (HEAD_FACE, geo.px(17.0), 600);
        for (near, key) in [(false, "chat.all"), (true, "chat.near")] {
            let label = t(key);
            let lw = c.width(label, seg_font) + geo.s(24.0);
            if v.near == near {
                c.round_rect(x, fy0 + geo.s(10.0), x + lw, fy1 - geo.s(10.0), geo.s(8.0), ACCENT, 1.0);
            }
            c.text(x + geo.s(12.0), (fy0 + fy1) / 2.0, label, seg_font, if v.near == near { WHITE } else { DIM });
            x += lw + geo.s(4.0);
        }
        let count = format!("{}/{}", v.input.chars().count(), CHAT_MOST);
        let small = (BODY_FACE, geo.px(14.0), 400);
        let cw = c.width(&count, small);
        c.text(w - pad - geo.s(12.0) - cw, (fy0 + fy1) / 2.0, &count, small, FG4);
        let room = w - pad - geo.s(24.0) - cw - x - geo.s(8.0);
        let (shown, tone) = match (&v.muted, v.input.is_empty()) {
            (Some(m), _) => (m.clone(), WARN),
            (None, true) => (t("chat.placeholder").to_owned(), FG4),
            (None, false) => (format!("{}▏", v.input), FG),
        };
        // The end of a long text, so what is typed shows.
        let mut shown = shown;
        while c.width(&shown, font) > room && shown.chars().count() > 1 {
            shown = shown.chars().skip(1).collect();
        }
        c.text(x + geo.s(6.0), (fy0 + fy1) / 2.0, &shown, font, tone);
        // The keys under the field.
        let keys = t("chat.keys");
        c.text(pad, y1 + geo.s(22.0), keys, (BODY_FACE, geo.px(15.0), 400), DIM);
        fy0 - geo.s(12.0)
    } else {
        hh - geo.s(8.0)
    };
    // The lines, the newest at the foot, long ones broken.
    let room = w - pad * 2.0;
    type Row = (f32, Vec<(f32, String, Font, Rgb)>, Option<(String, Rgb)>);
    let mut fixed: Vec<Row> = Vec::new();
    for l in &v.lines {
        let tag_w = l.tag.as_ref().map_or(0.0, |(t, _)| c.width(t, tag_font) + geo.s(18.0));
        let mut x = tag_w;
        let mut first = Vec::new();
        if !l.name.is_empty() {
            let name = format!("{}:", l.name);
            let nw = c.width(&name, name_font);
            first.push((x, name, name_font, l.name_tone));
            x += nw + geo.s(6.0);
        }
        let wrapped = c.wrap(&l.text, font, (room - x).max(geo.s(100.0)));
        if wrapped.is_empty() {
            fixed.push((l.alpha, std::mem::take(&mut first), l.tag.clone()));
        }
        for (j, line) in wrapped.into_iter().enumerate() {
            if j == 0 {
                first.push((x, line, font, l.tone));
                fixed.push((l.alpha, std::mem::take(&mut first), l.tag.clone()));
            } else {
                fixed.push((l.alpha, vec![(0.0, line, font, l.tone)], None));
            }
        }
    }
    let fit = ((lines_bottom - if v.open { geo.s(20.0) } else { 0.0 }) / line_h).floor().max(0.0) as usize;
    let start = fixed.len().saturating_sub(fit);
    let mut y = lines_bottom - line_h * (fixed.len() - start) as f32 + line_h / 2.0;
    let mut bands = Vec::new();
    for (alpha, pieces, tag) in &fixed[start..] {
        if let Some((text, col)) = tag {
            let tw = c.width(text, tag_font) + geo.s(12.0);
            c.round_rect(pad, y - geo.s(10.0), pad + tw, y + geo.s(10.0), geo.s(5.0), *col, 0.22);
            c.text(pad + geo.s(6.0), y, text, tag_font, *col);
        }
        for (x, text, f, tone) in pieces {
            if !v.open {
                // A shadow, so the text reads over the game.
                c.text(pad + x + geo.s(1.5), y + geo.s(1.5), text, *f, (1, 1, 1));
            }
            c.text(pad + x, y, text, *f, *tone);
        }
        bands.push((y - line_h / 2.0, y + line_h / 2.0, *alpha));
        y += line_h;
    }
    let mut px = clear_where_unpainted(&mut c);
    // Lines going away: less solid.
    for (y0, y1, alpha) in bands.into_iter().filter(|b| b.2 < 1.0) {
        for y in (y0.max(0.0) as usize)..(y1.min(hh) as usize) {
            for p in &mut px[y * pw as usize..(y + 1) * pw as usize] {
                p[3] = (f32::from(p[3]) * alpha) as u8;
            }
        }
    }
    Some((pw, ph, px))
}

/// The balance chip's words, for the purchase notice.
pub(in crate::settings) fn bought_text(price: i64, balance: Option<i64>) -> String {
    match balance {
        Some(n) => larp_core::i18n::format("hud.bought.text", &[&tokens_text(price), &n]),
        None => larp_core::i18n::format("hud.bought.text_short", &[&tokens_text(price)]),
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use super::super::super::menu::linkomods::{Account, ChatLine, Notice};

    fn state() -> State {
        State {
            path: Default::default(),
            file: crate::settings::file::File::parse(""),
            opts: Vec::new(),
            menu: Default::default(),
            manager: None,
            live: false,
            applied: false,
        }
    }

    fn lobby(notices: &[u64], tokens: i64, admin: bool) -> Lobby {
        Lobby {
            state: "connected".into(),
            account: Some(Account { accounts: "required".into(), mur_tokens: Some(tokens), admin_mode: admin, ..Account::default() }),
            notices: notices.iter().map(|&n| Notice { n, kind: "info".into(), title: format!("N{n}"), text: String::new() }).collect(),
            chat: Some(Chat {
                seq: 2,
                lines: vec![ChatLine { n: 1, at: unix_now(), ch: "near".into(), name: "Оля".into(), text: "я тут".into(), ..ChatLine::default() }],
                ..Chat::default()
            }),
            ..Lobby::default()
        }
    }

    #[test]
    fn notices_come_newest_on_top_at_most_three_and_twice_is_x2() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        // The ones already there when the game first looks are old news.
        poll(&mut s, Some(&lobby(&[1, 2], 40, false)), now);
        assert!(s.menu.look.hud.toasts.is_empty());
        poll(&mut s, Some(&lobby(&[1, 2, 3, 4, 5, 6], 40, false)), now);
        assert_eq!(s.menu.look.hud.toasts.len(), NOTICES);
        push(&mut s, Kind::Ok, "Куплено".into(), "x".into(), now);
        push(&mut s, Kind::Ok, "Куплено".into(), "x".into(), now + Duration::from_millis(1));
        assert_eq!(s.menu.look.hud.toasts.last().unwrap().times, 2);
        let v = right_view(&s, now + Duration::from_millis(2));
        assert_eq!(v.toasts[0].1, "Куплено", "the newest on top");
        assert!(right_view(&s, now + NOTICE_FOR + Duration::from_millis(5)).toasts.is_empty(), "gone after four seconds");
    }

    #[test]
    fn the_balance_shows_its_change_and_the_admin_mode_is_said() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        poll(&mut s, Some(&lobby(&[], 42, false)), now);
        assert_eq!(right_view(&s, now).balance, None, "not on the screen for nothing");
        poll(&mut s, Some(&lobby(&[], 37, true)), now);
        let v = right_view(&s, now);
        assert_eq!((v.balance, v.change, v.admin), (Some(37), Some(-5), true));
        assert!(s.menu.look.hud.toasts.iter().any(|t| t.title == t_("hud.admin.on")));
        assert_eq!(right_view(&s, now + BALANCE_FOR).balance, None);
        // Money bought: «+60 000» beside the «$».
        let mut rich = lobby(&[], 37, true);
        rich.account.as_mut().unwrap().money = Some(12_500);
        poll(&mut s, Some(&rich), now);
        rich.account.as_mut().unwrap().money = Some(72_500);
        poll(&mut s, Some(&rich), now);
        let v = right_view(&s, now);
        assert_eq!((v.money, v.money_change), (Some(72_500), Some(60_000)));
    }

    fn t_(key: &str) -> String {
        t(key).to_owned()
    }

    #[test]
    fn the_chat_is_typed_sent_and_its_lines_fade() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        poll(&mut s, Some(&lobby(&[], 40, false)), Instant::now());
        assert!(open_chat(&mut s));
        let sent = std::cell::RefCell::new(Vec::new());
        let typed = |vk: u8, shift: bool| typed_char_ascii(vk, shift);
        let send = |text: &str, near: bool| {
            sent.borrow_mut().push((text.to_owned(), near));
            Ok(9)
        };
        // «Hi», Tab to «Рядом», Enter.
        assert!(chat_keys_with(&mut s, &[0x48], true, typed, send));
        assert!(chat_keys_with(&mut s, &[0x49, 0x09], false, typed, send));
        assert!(!chat_keys_with(&mut s, &[0x0D], false, typed, send), "sent, the field shut");
        assert_eq!(sent.borrow().as_slice(), [("Hi".to_owned(), true)]);
        assert_eq!(s.menu.look.hud.asked, Some(9));
        // ↑ brings it back.
        open_chat(&mut s);
        chat_keys_with(&mut s, &[0x26], false, typed, send);
        assert_eq!(s.menu.look.hud.input, "Hi");
        chat_keys_with(&mut s, &[0x1B], false, typed, send);
        assert!(!s.menu.look.hud.chat_open);
        // At rest a line goes: dimmed after ten seconds, then gone.
        let now = unix_now();
        let at = |age: u64| left_view(&s, now + age).unwrap().lines.first().map(|l| l.alpha);
        assert_eq!(at(0), Some(1.0));
        assert_eq!(at(LINE_FOR), Some(0.55));
        assert_eq!(at(LINE_FOR + LINE_DIM), None);
        assert_eq!(left_view(&s, now).unwrap().lines[0].tag.as_ref().map(|t| t.0.clone()), Some(t_("chat.tag.near")));
    }

    fn typed_char_ascii(vk: u8, shift: bool) -> Option<char> {
        match vk {
            0x41..=0x5A if shift => Some(vk as char),
            0x41..=0x5A => Some((vk as char).to_ascii_lowercase()),
            _ => None,
        }
    }

    #[test]
    fn a_refusal_is_a_red_line_and_muted_is_said_in_the_field() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let mut l = lobby(&[], 40, false);
        l.chat.as_mut().unwrap().error_code = "rate_limited".into();
        l.chat.as_mut().unwrap().retry_ms = Some(1500);
        l.chat.as_mut().unwrap().muted_until = "perm".into();
        poll(&mut s, Some(&l), Instant::now());
        let v = left_view(&s, unix_now()).unwrap();
        assert_eq!(v.lines.last().unwrap().tone, BAD);
        assert_eq!(v.lines.last().unwrap().text, larp_core::i18n::format("chat.refused.rate_limited", &[&2]));
        assert_eq!(v.muted.as_deref(), Some(t("chat.muted_perm")));
    }

    #[test]
    fn both_corners_paint() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        poll(&mut s, Some(&lobby(&[], 42, false)), now);
        poll(&mut s, Some(&lobby(&[], 37, true)), now);
        push(&mut s, Kind::Bad, "Не вышло".into(), "Поставьте метку на карте. Токены не списаны.".into(), now);
        let (w, h, px) = paint_right(&right_view(&s, now), 1080).expect("painted");
        assert_eq!(px.len(), (w * h) as usize);
        assert_eq!(px[0][3], 0, "clear where nothing is");
        s.menu.look.hud.chat_open = true;
        let (w, h, px) = paint_left(&left_view(&s, unix_now()).unwrap(), 1080).expect("painted");
        assert_eq!(px.len(), (w * h) as usize);
    }

    /// The HUD as the game would show it, into `LARP_MENU_SHOT` (a folder).
    #[test]
    #[ignore = "writes pictures; run with LARP_MENU_SHOT"]
    fn hud_pictures() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let dir = std::path::PathBuf::from(dir);
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        let mut s = state();
        let now = Instant::now();
        let mut l = lobby(&[], 42, false);
        let at = unix_now();
        l.chat.as_mut().unwrap().lines = vec![
            ChatLine { n: 1, at, ch: "all".into(), name: "Миша".into(), text: "кто на пирс?".into(), ..ChatLine::default() },
            ChatLine { n: 2, at, ch: "near".into(), name: "Оля".into(), text: "я тут, жду у входа".into(), ..ChatLine::default() },
            ChatLine { n: 3, at, ch: "all".into(), name: "Linko".into(), admin: true, mine: true, text: "через 10 минут гонка от аэропорта, кто едет — пишите".into() },
        ];
        poll(&mut s, Some(&l), now);
        let mut l2 = l.clone();
        l2.account.as_mut().unwrap().mur_tokens = Some(37);
        l2.account.as_mut().unwrap().admin_mode = true;
        poll(&mut s, Some(&l2), now);
        push(&mut s, Kind::Bad, "Не вышло".into(), "Поставьте метку на карте. Токены не списаны.".into(), now);
        push(&mut s, Kind::Info, "Оля зашла на сервер".into(), "Сейчас онлайн: 18".into(), now);
        push(&mut s, Kind::Ok, "Куплено: Specter".into(), bought_text(5, Some(37)), now);
        let save = |name: &str, (w, h, px): (u32, u32, Vec<[u8; 4]>)| {
            let shown: Vec<[u8; 4]> = px
                .iter()
                .map(|&[r, g, b, a]| {
                    let m = |c: u8| ((u32::from(c) * u32::from(a) + 70 * (255 - u32::from(a))) / 255) as u8;
                    [m(r), m(g), m(b), 255]
                })
                .collect();
            std::fs::write(dir.join(format!("{name}.bmp")), super::super::tests::bmp(w, h, &shown)).unwrap();
        };
        save("hud-right", paint_right(&right_view(&s, now), 1080).unwrap());
        save("hud-chat-rest", paint_left(&left_view(&s, unix_now()).unwrap(), 1080).unwrap());
        s.menu.look.hud.chat_open = true;
        s.menu.look.hud.input = "где старт гонки?".into();
        save("hud-chat-open", paint_left(&left_view(&s, unix_now()).unwrap(), 1080).unwrap());
        larp_core::i18n::set_language(None);
    }
}
