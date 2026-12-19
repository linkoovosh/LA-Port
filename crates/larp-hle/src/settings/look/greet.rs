//! LinkoArts: a LinkoArts server's welcome window (`LinkoArts-Online-дизайн.md`, 2.1), a window of
//! its own over the game, not a tab of F10.
//!
//! * Step 1, «Добро пожаловать»: the server's name, its message of the day, its first rules, the
//!   keys (Home, F10, F5 when the server locks it), who is signed in with the balance and how many
//!   play, and «Далее». Esc does not shut it: only «Далее» answers the greeting (`welcome_done`).
//! * Step 2, «Изменить внешность?»: «Да» opens the character editor with its preview, always
//!   (`super::super::welcome::start_editor` says why when it cannot), «Позже» shuts the window.
//! * While a new look is being seen, Home opens the third face of the window: keep it (free, or
//!   bought with its price on the button), the editor again, or «Отмена».
//! * Refused for files the server does not allow (`auth_error = forbidden_mods`, the mod's
//!   `auth_message` names them): which they are, large, and what to do («Закройте игру и нажмите
//!   „Играть“ в лаунчере — он предложит убрать эти файлы»). It opens by itself, in any state of
//!   the lobby, once for each refusal.
//!
//! The window opens by itself once the player is in the world (`in_world` of the online mod's
//! status: past the loading screen, the ped settled), with no other menu open, and again at each
//! entry while the greeting is not answered (`welcome = 1`).

use std::sync::{Arc, Mutex};

use super::super::menu::linkomods::{self, Account, Lobby};
use super::super::welcome;
use super::*;
use super::brand::pal;

/// Which face of the window.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(in crate::settings) enum Step {
    #[default]
    Hello,
    Look,
    Keep,
    Forbidden,
}

/// What the window keeps while it is open.
#[derive(Debug, Default)]
pub(in crate::settings) struct Greet {
    pub(in crate::settings) open: bool,
    pub(in crate::settings) step: Step,
    /// The button the keyboard is on.
    focus: usize,
}

/// A button of the window.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Button {
    Next,
    Later,
    Yes,
    Cancel,
    Editor,
    Keep,
    Close,
}

/// The buttons of `step`, left to right; the last is the main one.
fn buttons(step: Step, a: &Account) -> Vec<Button> {
    match step {
        Step::Hello => vec![Button::Next],
        Step::Look => vec![Button::Later, Button::Yes],
        Step::Keep if a.preview => vec![Button::Cancel, Button::Editor, Button::Keep],
        Step::Keep | Step::Forbidden => vec![Button::Close],
    }
}

/// Opens the window at `step` (the menu's own state is the caller's, `super::super::menu`).
pub(in crate::settings) fn open(s: &mut State, step: Step) {
    let a = welcome::account().unwrap_or_default();
    s.menu.note = None;
    s.menu.look.greet = Greet { open: true, step, focus: buttons(step, &a).len().saturating_sub(1) };
}

/// Whether the window is to open by itself now: the greeting not answered, the player in the
/// world, nothing else open. A mod that does not say `in_world` (release 8) is given `waited`
/// (how long its greeting has been seen) of half a minute instead.
pub(in crate::settings) fn due(lobby: Option<&Lobby>, menu_open: bool, waited: std::time::Duration) -> bool {
    let Some(lobby) = lobby.filter(|l| l.state == "connected") else { return false };
    let Some(a) = lobby.account.as_ref() else { return false };
    if !a.welcome || menu_open || a.preview {
        return false;
    }
    match lobby.in_world {
        Some(in_world) => in_world,
        None => waited >= std::time::Duration::from_secs(30),
    }
}

/// The window's share of a press.
pub(in crate::settings) fn act_on(s: &mut State, act: u32) {
    let a = welcome::account().unwrap_or_default();
    act_with(s, act, &a);
}

fn act_with(s: &mut State, act: u32, a: &Account) {
    let g = &s.menu.look.greet;
    let list = buttons(g.step, a);
    let n = list.len().max(1);
    let at = g.focus.min(n - 1);
    if act & (LEFT | UP | PREV_PAGE) != 0 {
        s.menu.look.greet.focus = (at + n - 1) % n;
    } else if act & (RIGHT | DOWN | NEXT_PAGE) != 0 {
        s.menu.look.greet.focus = (at + 1) % n;
    } else if act & CONFIRM != 0 {
        press(s, list[at], a);
    } else if act & BACK != 0 {
        match g.step {
            // Only «Далее» answers the greeting.
            Step::Hello => {}
            Step::Look => press(s, Button::Later, a),
            Step::Keep | Step::Forbidden => super::super::menu::close(s),
        }
    }
}

fn press(s: &mut State, b: Button, a: &Account) {
    match b {
        Button::Next => match linkomods::multi_command("welcome_done", &[]) {
            Ok(_) => {
                s.menu.note = None;
                s.menu.look.welcome.answered = Some(std::time::Instant::now());
                // An RP server with no character yet: «Новый персонаж» next (its own window,
                // the look after it), not «Изменить внешность?».
                if linkomods::lobby().and_then(|l| l.rp).is_some_and(|r| r.need_char) {
                    super::super::menu::close(s);
                    return;
                }
                s.menu.look.greet.step = Step::Look;
                s.menu.look.greet.focus = 1;
            }
            Err(e) => s.menu.note = Some(e),
        },
        // An RP newcomer: «Кем быть» in Home next, the greeting's «Позже» being its end.
        Button::Later if super::player::careers_after_greeting(s) => {}
        Button::Later | Button::Close => super::super::menu::close(s),
        Button::Yes | Button::Editor => match welcome::start_editor() {
            Ok(()) => super::super::menu::close(s),
            Err(e) => s.menu.note = Some(e),
        },
        Button::Cancel => {
            welcome::act(s, Item::Cancel);
            s.menu.look.greet.focus = 0;
        }
        Button::Keep => {
            welcome::act(s, Item::Keep);
            // Nothing to pay and not signed in: the look stays in this game, the preview is over.
            if !matches!(a.edit.as_str(), "paid" | "free" | "bought") {
                super::super::menu::close(s);
            }
        }
    }
}

/// Where a button of the last picture is, for the mouse.
static HITS: Mutex<Vec<([f32; 4], usize)>> = Mutex::new(Vec::new());

/// The mouse over the window. Whether the picture changed.
pub(in crate::settings) fn mouse(s: &mut State, ev: MouseEvent) -> bool {
    let at = |x: f32, y: f32| HITS.lock().ok().and_then(|h| h.iter().rev().find(|(r, _)| x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]).map(|(_, i)| *i));
    match ev {
        MouseEvent::Back => {
            act_on(s, BACK);
            true
        }
        MouseEvent::Wheel(_) => false,
        MouseEvent::Move { x, y } => match at(x, y) {
            Some(i) if i != s.menu.look.greet.focus => {
                s.menu.look.greet.focus = i;
                true
            }
            _ => false,
        },
        MouseEvent::Click { x, y } => match at(x, y) {
            Some(i) => {
                s.menu.look.greet.focus = i;
                act_on(s, CONFIRM);
                true
            }
            None => false,
        },
    }
}

/// The tokens a number is, in the menu's language ("42 токена").
pub(in crate::settings) fn tokens_text(n: i64) -> String {
    counted("greet.tokens", n)
}

/// `{key}.one`, `.few` or `.many` with `n` put in: Russian and Polish count 1, 2–4, 5+ apart
/// (and 11–14 with the many), the others one and many.
pub(in crate::settings) fn counted(key: &str, n: i64) -> String {
    let lang = larp_core::i18n::language();
    let (ten, hundred) = (n.abs() % 10, n.abs() % 100);
    let form = if lang == "ru" || lang == "pl" {
        if (ten == 1 && hundred != 11 && lang == "ru") || n.abs() == 1 {
            "one"
        } else if (2..=4).contains(&ten) && !(12..=14).contains(&hundred) {
            "few"
        } else {
            "many"
        }
    } else if n.abs() == 1 {
        "one"
    } else {
        "many"
    };
    larp_core::i18n::format(&format!("{key}.{form}"), &[&n])
}

/// What the picture shows.
#[derive(Clone)]
struct GView {
    /// LinkoArts RP's look of the server (`None`: not an RP server).
    style: Option<super::brand::Style>,
    step: Step,
    server: String,
    motd: String,
    rules: Vec<String>,
    name: String,
    tokens: Option<i64>,
    players: u32,
    f5_locked: bool,
    edit: String,
    price: i64,
    preview: bool,
    /// The server's words on the files it does not allow.
    forbidden: String,
    buttons: Vec<Button>,
    focus: usize,
    note: Option<String>,
    waiting: bool,
    text: f32,
    /// What Home opens ([`home_key`]).
    home_key: String,
}

/// What Home opens, in the server's words: an RP server's pages, or the shop without the teleport
/// a server does not sell.
fn home_key(lobby: &Lobby, a: &Account) -> String {
    t(if lobby.rp.is_some() {
        "greet.key.home_rp"
    } else if a.price("teleport_place").is_none() && a.price("teleport_waypoint").is_none() {
        "greet.key.home_no_teleport"
    } else {
        "greet.key.home"
    })
    .to_owned()
}

fn view(s: &State, lobby: &Lobby, a: &Account) -> GView {
    let g = &s.menu.look.greet;
    let list = buttons(g.step, a);
    GView {
        style: lobby.rp.as_ref().map(|r| super::brand::style(Some(&r.ui_style))),
        step: g.step,
        server: if a.server.is_empty() { t("welcome.server.unnamed").to_owned() } else { a.server.clone() },
        motd: a.motd.clone(),
        // An RP server's rules are its pack's (`linkomods::lobby` puts their titles in the account's;
        // a pack the status file was read without is read here); its player is the character.
        rules: if a.rules.is_empty() && lobby.rp.is_some() {
            linkomods::rp_rules().into_iter().map(|(title, _)| title).take(3).collect()
        } else {
            a.rules.iter().take(3).cloned().collect()
        },
        home_key: home_key(lobby, a),
        name: lobby.rp.as_ref().filter(|r| r.has_char()).map_or_else(|| a.signed_in.clone(), |r| r.name()),
        tokens: a.mur_tokens,
        players: lobby.players.max(1),
        f5_locked: !a.locks.is_empty(),
        edit: a.edit.clone(),
        price: a.edit_price.or_else(|| a.price("character_edit")).unwrap_or(0),
        preview: a.preview,
        forbidden: a.auth_message.clone(),
        focus: g.focus.min(list.len().saturating_sub(1)),
        buttons: list,
        note: s.menu.note.clone(),
        waiting: s.menu.look.welcome.waiting(),
        text: text_size(s).2,
    }
}

/// Whether the window paints as it stands over `lobby` (tests).
#[cfg(test)]
pub(in crate::settings) fn paints(s: &State, lobby: &Lobby) -> bool {
    let a = lobby.account.clone().unwrap_or_default();
    paint(&view(s, lobby, &a), 1920, 1080).is_some()
}

/// Shows the window as it stands.
pub(in crate::settings) fn show(s: &mut State) -> bool {
    let lobby = linkomods::lobby().unwrap_or_default();
    let a = lobby.account.clone().unwrap_or_default();
    let v = view(s, &lobby, &a);
    if paint(&v, 320, 180).is_none() {
        return false;
    }
    larp_gpu::overlay::show_painted(Arc::new(move |w, h| paint(&v, w, h)));
    true
}

fn button_label(b: Button, v: &GView) -> String {
    match b {
        Button::Next => t("greet.next").to_owned(),
        Button::Later => t("greet.later").to_owned(),
        Button::Yes => t("greet.yes").to_owned(),
        Button::Cancel => t("greet.keep.cancel").to_owned(),
        Button::Editor => t("greet.keep.editor").to_owned(),
        Button::Close if v.step == Step::Forbidden => t("greet.forbidden.ok").to_owned(),
        Button::Close => t("greet.close").to_owned(),
        Button::Keep if v.waiting => t("greet.keep.waiting").to_owned(),
        Button::Keep => match v.edit.as_str() {
            "paid" => larp_core::i18n::format("greet.keep.buy", &[&v.price]),
            "free" | "bought" => t("greet.keep.save").to_owned(),
            _ => t("greet.keep.done").to_owned(),
        },
    }
}

fn paint(v: &GView, w: u32, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let ((w, h, px), hits) = paint_with_hits(v, w, h)?;
    if let Ok(mut kept) = HITS.lock() {
        *kept = hits;
    }
    Some((w, h, px))
}

fn paint_with_hits(v: &GView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Vec<([f32; 4], usize)>)> {
    if w < 64 || h < 36 {
        return None;
    }
    super::brand::set_pal(v.style);
    let mut c = Canvas::new(w, h, false)?;
    // The 16:9 area in the middle, as the menu keeps it.
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0);
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: (h as f32 - 1080.0 * k) / 2.0, text: v.text };
    // The game under the window, darkened by 55 %.
    for p in c.px().chunks_exact_mut(4) {
        p.copy_from_slice(&[pal().ground.2, pal().ground.1, pal().ground.0, 148]);
    }
    let (ww, wh) = match v.step {
        Step::Hello => (960.0, if v.f5_locked { 660.0 } else { 620.0 }),
        Step::Forbidden => (900.0, 560.0),
        _ => (720.0, 420.0),
    };
    let (x0, y0) = (geo.x((1920.0 - ww) / 2.0), geo.y((1080.0 - wh) / 2.0));
    let (x1, y1) = (x0 + geo.s(ww), y0 + geo.s(wh));
    c.round_rect(x0, y0, x1, y1, geo.s(24.0), pal().glass, 1.0);
    c.round_outline(x0, y0, x1, y1, geo.s(24.0), geo.s(1.5).max(1.0), (0x3A, 0x38, 0x42), 1.0);
    let pad = geo.s(56.0);
    let (left, right) = (x0 + pad, x1 - pad);
    let caption = (BODY_FACE, geo.px(20.0), 400);
    // The step, and its bars.
    let step = match v.step {
        Step::Hello => t("greet.step1"),
        Step::Look => t("greet.step2"),
        Step::Keep => t("greet.keep.step"),
        Step::Forbidden => t("greet.forbidden.step"),
    };
    if v.step == Step::Hello {
        // The brand, and how many play.
        let by0 = y0 + geo.s(57.0);
        c.round_rect(left, by0 - geo.s(17.0), left + geo.s(34.0), by0 + geo.s(17.0), geo.s(9.0), pal().accent, 1.0);
        let lf = (HEAD_FACE, geo.px(19.0), 700);
        let lw = c.width("L", lf);
        c.text(left + (geo.s(34.0) - lw) / 2.0, by0, "L", lf, WHITE);
        let brand = (BODY_FACE, geo.px(18.0), 400);
        c.text(left + geo.s(46.0), by0, "LinkoArts Online", brand, pal().dim);
        let bx = left + geo.s(46.0) + c.width("LinkoArts Online", brand) + geo.s(14.0);
        let online = counted("greet.online", i64::from(v.players));
        let of = (HEAD_FACE, geo.px(15.0), 600);
        let ow = c.width(&online, of) + geo.s(38.0);
        c.capsule(bx, by0 - geo.s(15.0), ow, geo.s(30.0), (0x1B, 0x3A, 0x2E));
        c.disc(bx + geo.s(15.0), by0, geo.s(4.0), OK);
        c.text(bx + geo.s(26.0), by0, &online, of, OK);
        let sw = c.width(step, caption);
        c.text(right - geo.s(100.0) - sw, by0, step, caption, pal().dim);
    } else {
        c.text(left, y0 + geo.s(56.0), step, caption, pal().dim);
    }
    if !matches!(v.step, Step::Keep | Step::Forbidden) {
        let bar = |c: &mut Canvas, x: f32, on: bool| c.capsule(x, y0 + geo.s(54.0), geo.s(40.0), geo.s(6.0), if on { pal().accent } else { pal().fill3 });
        bar(&mut c, right - geo.s(88.0), true);
        bar(&mut c, right - geo.s(40.0), v.step == Step::Look);
    }
    let small = (BODY_FACE, geo.px(22.0), 400);
    let mut hits = Vec::new();
    // The buttons along the foot, the main one last at the right.
    let (bh, by) = (geo.s(56.0), y1 - geo.s(40.0) - geo.s(56.0));
    let mut bx = right;
    let mut placed = Vec::new();
    for (i, b) in v.buttons.iter().enumerate().rev() {
        let label = button_label(*b, v);
        let font = (HEAD_FACE, geo.px(24.0), 600);
        let bw = (c.width(&label, font) + geo.s(56.0)).max(geo.s(if *b == Button::Next { 240.0 } else if i + 1 == v.buttons.len() { 180.0 } else { 140.0 }));
        placed.push((i, *b, label, bx - bw, bw));
        bx -= bw + geo.s(16.0);
    }
    for (i, b, label, x, bw) in placed.iter().cloned() {
        let main = i + 1 == v.buttons.len();
        let focused = i == v.focus;
        let fill = if main { if focused { pal().accent_hover } else { pal().accent } } else if focused { (0x45, 0x43, 0x4C) } else { pal().fill3 };
        c.round_rect(x, by, x + bw, by + bh, geo.s(12.0), fill, if main && v.waiting { 0.5 } else { 1.0 });
        if focused {
            c.round_outline(x - geo.s(1.0), by - geo.s(1.0), x + bw + geo.s(1.0), by + bh + geo.s(1.0), geo.s(13.0), geo.s(2.0), pal().focus, 0.75);
        }
        let font = (HEAD_FACE, geo.px(24.0), 600);
        let lw = c.width(&label, font);
        if b == Button::Next {
            // «Далее →» and its key inside the button.
            let kf = (HEAD_FACE, geo.px(14.0), 600);
            let kw = c.width("Enter", kf) + geo.s(16.0);
            let total = lw + geo.s(40.0) + kw;
            let tx = x + (bw - total) / 2.0;
            c.text(tx, by + bh / 2.0, &label, font, WHITE);
            super::icons::draw(&mut c, "arrow", tx + lw + geo.s(18.0), by + bh / 2.0, geo.s(20.0), WHITE);
            let kx = tx + lw + geo.s(40.0);
            c.round_rect(kx, by + bh / 2.0 - geo.s(12.0), kx + kw, by + bh / 2.0 + geo.s(12.0), geo.s(6.0), WHITE, 0.2);
            c.text(kx + geo.s(8.0), by + bh / 2.0, "Enter", kf, WHITE);
        } else {
            c.text(x + (bw - lw) / 2.0, by + bh / 2.0, &label, font, if b == Button::Cancel && !focused { pal().fg } else { WHITE });
        }
        hits.push(([x, by, x + bw, by + bh], i));
    }
    let leftmost = placed.last().map_or(right, |p| p.3);
    match v.step {
        Step::Hello => {
            let title = larp_core::i18n::format("greet.title", &[&v.server]);
            let title_font = (TITLE_FACE, geo.px(40.0), 600);
            let title = c.fitted(&title, title_font, right - left);
            c.text(left, y0 + geo.s(124.0), &title, title_font, pal().fg);
            let motd_font = (BODY_FACE, geo.px(21.0), 400);
            let mut y = y0 + geo.s(172.0);
            for line in c.wrap(&v.motd, motd_font, right - left).into_iter().take(3) {
                c.text(left, y, &line, motd_font, (0xC3, 0xC2, 0xC6));
                y += geo.s(30.0);
            }
            // Two cards side by side: the main rules, and how to play.
            let mut keys = vec![("Home", v.home_key.as_str()), ("T", t("greet.key.chat")), ("F10", t("greet.key.f10"))];
            if v.f5_locked {
                keys.push(("F5", t("greet.key.f5")));
            }
            let (cy0, cy1) = (y0 + geo.s(246.0), by - geo.s(64.0));
            let gap = geo.s(20.0);
            let half = (right - left - gap) * 0.47;
            let (ax0, ax1, bx0, bx1) = (left, left + half, left + half + gap, right);
            for (x0c, x1c) in [(ax0, ax1), (bx0, bx1)] {
                c.round_rect(x0c, cy0, x1c, cy1, geo.s(18.0), WHITE, 0.04);
                c.round_outline(x0c, cy0, x1c, cy1, geo.s(18.0), geo.s(1.0), WHITE, 0.08);
            }
            let head = (HEAD_FACE, geo.px(15.0), 700);
            let item = (BODY_FACE, geo.px(19.0), 400);
            let pad = geo.s(22.0);
            c.text(ax0 + pad, cy0 + geo.s(30.0), &t("greet.rules").to_uppercase(), head, pal().dim);
            let mut ry = cy0 + geo.s(66.0);
            for (n, r) in v.rules.iter().enumerate() {
                let sq = geo.s(26.0);
                c.round_rect(ax0 + pad, ry - sq / 2.0, ax0 + pad + sq, ry + sq / 2.0, geo.s(7.0), pal().soft, 1.0);
                let nf = (HEAD_FACE, geo.px(14.0), 700);
                let num = (n + 1).to_string();
                let nw = c.width(&num, nf);
                c.text(ax0 + pad + (sq - nw) / 2.0, ry, &num, nf, pal().accent_fg);
                let line = c.fitted(r, item, ax1 - ax0 - pad * 2.0 - sq - geo.s(12.0));
                c.text(ax0 + pad + sq + geo.s(12.0), ry, &line, item, pal().fg);
                ry += geo.s(38.0);
            }
            let link = c.fitted(t("greet.rules_more"), (BODY_FACE, geo.px(16.0), 400), ax1 - ax0 - pad * 2.0);
            c.text(ax0 + pad, cy1 - geo.s(30.0), &link, (BODY_FACE, geo.px(16.0), 400), pal().accent_fg);
            c.text(bx0 + pad, cy0 + geo.s(30.0), &t("greet.how").to_uppercase(), head, pal().dim);
            let key_font = (HEAD_FACE, geo.px(15.0), 700);
            let row_h = (cy1 - cy0 - geo.s(56.0)) / keys.len() as f32;
            for (j, (key, what)) in keys.iter().enumerate() {
                let mid = cy0 + geo.s(50.0) + row_h * j as f32 + row_h / 2.0;
                let kw = geo.s(62.0);
                c.round_rect(bx0 + pad, mid - geo.s(15.0), bx0 + pad + kw, mid + geo.s(15.0), geo.s(7.0), (0x3A, 0x38, 0x42), 1.0);
                let tw = c.width(key, key_font);
                c.text(bx0 + pad + (kw - tw) / 2.0, mid, key, key_font, pal().fg);
                let what = c.fitted(what, item, bx1 - bx0 - pad * 2.0 - kw - geo.s(14.0));
                c.text(bx0 + pad + kw + geo.s(14.0), mid, &what, item, (0xC3, 0xC2, 0xC6));
            }
            // Who is signed in, with the balance.
            let mid = by + bh / 2.0;
            if let Some(note) = &v.note {
                let line = c.fitted(note, small, leftmost - left - geo.s(30.0));
                c.text(left, mid, &line, small, pal().accent_fg);
            } else if v.name.is_empty() {
                let line = c.fitted(t("greet.not_signed"), small, leftmost - left - geo.s(30.0));
                c.text(left, mid, &line, small, WARN);
            } else {
                c.ring(left + geo.s(24.0), mid, geo.s(26.0), geo.s(2.0), pal().ring);
                c.disc(left + geo.s(24.0), mid, geo.s(24.0), pal().accent);
                let ini = super::player::initials(&v.name);
                let ini_font = (HEAD_FACE, geo.px(18.0), 700);
                let iw = c.width(&ini, ini_font);
                c.text(left + geo.s(24.0) - iw / 2.0, mid, &ini, ini_font, pal().on_accent);
                let room = leftmost - left - geo.s(90.0);
                let who = c.fitted(&v.name, (HEAD_FACE, geo.px(19.0), 600), room);
                c.text(left + geo.s(62.0), mid - geo.s(11.0), &who, (HEAD_FACE, geo.px(19.0), 600), pal().fg);
                // The separator only before a balance: signed in with the server's own token there is
                // no MurCHAT profile and no balance (the F10 session's run, 19.12).
                let signed = if v.tokens.is_some() { format!("{} · ", t("greet.signed_short")) } else { t("greet.signed_short").to_owned() };
                let sf = (BODY_FACE, geo.px(16.0), 400);
                c.text(left + geo.s(62.0), mid + geo.s(13.0), &signed, sf, pal().dim);
                if let Some(n) = v.tokens {
                    let sx = left + geo.s(62.0) + c.width(&signed, sf);
                    super::icons::draw(&mut c, "gem", sx + geo.s(7.0), mid + geo.s(13.0), geo.s(14.0), pal().accent_fg);
                    c.text(sx + geo.s(20.0), mid + geo.s(13.0), &tokens_text(n), sf, pal().dim);
                }
            }
        }
        Step::Forbidden => {
            c.text(left, y0 + geo.s(110.0), t("greet.forbidden.title"), (TITLE_FACE, geo.px(36.0), 600), pal().fg);
            // The server's words in a red card, large: which files.
            let (cy0, cy1) = (y0 + geo.s(150.0), y0 + geo.s(330.0));
            c.round_rect(left, cy0, right, cy1, geo.s(16.0), BAD, 0.14);
            c.round_outline(left, cy0, right, cy1, geo.s(16.0), geo.s(1.5), BAD, 0.6);
            let big = (HEAD_FACE, geo.px(26.0), 600);
            let words = if v.forbidden.is_empty() { t("greet.forbidden.none") } else { v.forbidden.as_str() };
            for (j, line) in c.wrap(words, big, right - left - geo.s(48.0)).into_iter().take(4).enumerate() {
                c.text(left + geo.s(24.0), cy0 + geo.s(40.0) + geo.s(36.0) * j as f32, &line, big, (0xFF, 0xB4, 0xB8));
            }
            // What to do.
            let mut y = cy1 + geo.s(44.0);
            for line in c.wrap(t("greet.forbidden.advice"), small, right - left).into_iter().take(3) {
                c.text(left, y, &line, small, (0xC3, 0xC2, 0xC6));
                y += geo.s(30.0);
            }
        }
        Step::Look | Step::Keep => {
            let (title, text) = match v.step {
                Step::Look => (t("greet.look.title"), t("greet.look.text")),
                _ if v.preview => (t("greet.keep.title"), t("greet.keep.text")),
                _ => (t("greet.keep.over"), ""),
            };
            c.text(left, y0 + geo.s(110.0), title, (TITLE_FACE, geo.px(34.0), 600), pal().fg);
            let mut y = y0 + geo.s(160.0);
            for line in c.wrap(text, small, right - left).into_iter().take(2) {
                c.text(left, y, &line, small, (0xC3, 0xC2, 0xC6));
                y += geo.s(30.0);
            }
            // What the look costs; a note (two lines above the buttons) stands in its place.
            if (v.step == Step::Look || v.preview) && v.note.is_none() {
                let (plate, tone) = match v.edit.as_str() {
                    "paid" => (larp_core::i18n::format("greet.look.paid", &[&tokens_text(v.price)]), WARN),
                    "bought" => (t("greet.look.bought").to_owned(), OK),
                    "free" => (t("greet.look.free").to_owned(), OK),
                    _ => (t("greet.look.local").to_owned(), pal().dim),
                };
                let pf = (HEAD_FACE, geo.px(22.0), 600);
                let pw = c.width(&plate, pf).min(right - left - geo.s(40.0)) + geo.s(36.0);
                let py = y + geo.s(4.0);
                c.round_rect(left, py, left + pw, py + geo.s(44.0), geo.s(22.0), tone, 0.16);
                let plate = c.fitted(&plate, pf, pw - geo.s(36.0));
                c.text(left + geo.s(18.0), py + geo.s(22.0), &plate, pf, tone);
            }
            if v.step == Step::Look {
                let hint = c.fitted(t("greet.look.hint"), caption, leftmost - left - geo.s(16.0));
                c.text(left, by + bh / 2.0, &hint, caption, pal().dim);
            }
            // What came of the last step (a refusal, the server's answer), above the buttons.
            if let Some(note) = &v.note {
                for (j, line) in c.wrap(note, small, right - left).into_iter().take(2).rev().enumerate() {
                    c.text(left, by - geo.s(26.0) - geo.s(28.0) * j as f32, &line, small, pal().accent_fg);
                }
            }
        }
    }
    let pixels: Vec<[u8; 4]> = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]).collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some(((w, h, pixels), hits))
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn home_says_what_this_server_has_and_rp_rules_are_the_packs() {
        let _g = crate::settings::test_globals();
        let mut l = lobby(Some(true), true);
        let shop = |ids: &[&str]| ids.iter().map(|id| linkomods::ShopItem { id: (*id).into(), title: String::new(), price: 5 }).collect::<Vec<_>>();
        l.account.as_mut().unwrap().shop = shop(&["spawn_car", "teleport_place"]);
        let a = l.account.clone().unwrap();
        assert_eq!(home_key(&l, &a), t("greet.key.home"));
        let a = Account { shop: shop(&["spawn_car"]), ..a };
        assert_eq!(home_key(&l, &a), t("greet.key.home_no_teleport"), "no teleport sold: none said");
        // An RP server: its pages, teleport or not; its pack's rules, not the server's.
        l.rp = Some(linkomods::Rp::default());
        assert_eq!(home_key(&l, &a), t("greet.key.home_rp"));
        l.account.as_mut().unwrap().rules = vec!["Из server.toml".into()];
        let pack = vec![("Без DM".to_owned(), "Не убивайте без причины".to_owned()), ("Без NonRP".to_owned(), String::new()), ("Без читов".to_owned(), String::new())];
        linkomods::rp_pack_rules(&mut l, &pack);
        assert_eq!(l.account.as_ref().unwrap().rules, vec!["Без DM", "Без NonRP", "Без читов"]);
        let mut s = state();
        s.menu.look.greet.step = Step::Hello;
        let a = l.account.clone().unwrap();
        assert_eq!(view(&s, &l, &a).rules, vec!["Без DM", "Без NonRP", "Без читов"]);
        // Without a pack, or off RP, the server's as they are.
        let mut off = lobby(Some(true), true);
        off.account.as_mut().unwrap().rules = vec!["Из server.toml".into()];
        linkomods::rp_pack_rules(&mut off, &pack);
        assert_eq!(off.account.as_ref().unwrap().rules, vec!["Из server.toml"]);
        let mut rp_no_pack = off.clone();
        rp_no_pack.rp = Some(linkomods::Rp::default());
        linkomods::rp_pack_rules(&mut rp_no_pack, &[]);
        assert_eq!(rp_no_pack.account.as_ref().unwrap().rules, vec!["Из server.toml"]);
    }

    fn lobby(in_world: Option<bool>, welcome: bool) -> Lobby {
        Lobby {
            state: "connected".into(),
            players: 17,
            in_world,
            account: Some(Account {
                server: "LinkoArts Online".into(),
                motd: "Добро пожаловать на тестовый сервер".into(),
                accounts: "required".into(),
                welcome,
                signed_in: "Linko".into(),
                mur_tokens: Some(42),
                edit: "paid".into(),
                edit_price: Some(50),
                rules: vec!["Без читов".into(), "Уважайте других".into(), "Не мешайте играть".into(), "Четвёртое".into()],
                locks: vec!["god".into()],
                ..Account::default()
            }),
            ..Lobby::default()
        }
    }

    #[test]
    fn the_window_waits_for_the_world_and_comes_back_until_next_is_pressed() {
        let zero = std::time::Duration::ZERO;
        assert!(!due(Some(&lobby(Some(false), true)), false, zero), "the loading screen");
        assert!(due(Some(&lobby(Some(true), true)), false, zero));
        assert!(!due(Some(&lobby(Some(true), true)), true, zero), "another menu is open");
        assert!(!due(Some(&lobby(Some(true), false)), false, zero), "«Далее» was pressed");
        // An older mod that does not say: half a minute after the greeting.
        assert!(!due(Some(&lobby(None, true)), false, std::time::Duration::from_secs(5)));
        assert!(due(Some(&lobby(None, true)), false, std::time::Duration::from_secs(30)));
        let mut seeing = lobby(Some(true), true);
        seeing.account.as_mut().unwrap().preview = true;
        assert!(!due(Some(&seeing), false, zero), "the editor is open");
        assert!(!due(None, false, zero));
    }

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

    #[test]
    fn esc_does_not_shut_the_first_step() {
        let mut s = state();
        let a = lobby(Some(true), true).account.unwrap();
        open(&mut s, Step::Hello);
        act_with(&mut s, BACK, &a);
        assert!(s.menu.look.greet.open);
        assert_eq!(s.menu.look.greet.step, Step::Hello);
        // Step 2: Esc is «Позже», Enter is «Да».
        s.menu.look.greet.step = Step::Look;
        s.menu.look.greet.focus = 1;
        assert_eq!(buttons(Step::Look, &a)[1], Button::Yes);
        act_with(&mut s, LEFT, &a);
        assert_eq!(s.menu.look.greet.focus, 0);
        assert_eq!(buttons(Step::Keep, &Account { preview: true, ..a.clone() }).len(), 3);
        assert_eq!(buttons(Step::Keep, &a), [Button::Close], "the preview is over");
    }

    #[test]
    fn counts_are_said_as_russian_says_them() {
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        assert_eq!(tokens_text(1), "1 токен");
        assert_eq!(tokens_text(42), "42 токена");
        assert_eq!(tokens_text(11), "11 токенов");
        assert_eq!(tokens_text(25), "25 токенов");
        assert_eq!(counted("greet.players", 21), "21 игрок онлайн");
        larp_core::i18n::set_language(None);
    }

    #[test]
    fn each_face_of_the_window_paints() {
        let _g = crate::settings::test_globals();
        let l = lobby(Some(true), true);
        let a = l.account.clone().unwrap();
        for (step, preview) in [(Step::Hello, false), (Step::Look, false), (Step::Keep, true), (Step::Keep, false), (Step::Forbidden, false)] {
            let a = Account { preview, ..a.clone() };
            let list = buttons(step, &a);
            let v = GView {
                style: None,
                step,
                server: a.server.clone(),
                motd: a.motd.clone(),
                rules: a.rules.iter().take(3).cloned().collect(),
                name: a.signed_in.clone(),
                tokens: a.mur_tokens,
                players: 17,
                f5_locked: true,
                edit: a.edit.clone(),
                price: 50,
                preview,
                forbidden: "Отключите на нашем сервере: cptntrainer.dll, vicemenu.asi".into(),
                focus: list.len() - 1,
                buttons: list.clone(),
                note: Some("Сохранено".into()),
                waiting: false,
                text: 1.0,
                home_key: t("greet.key.home").to_owned(),
            };
            let ((w, h, px), hits) = paint_with_hits(&v, 1920, 1080).expect("painted");
            assert_eq!(px.len(), (w * h) as usize);
            assert_eq!(hits.len(), list.len(), "{step:?}: every button can be clicked");
            assert_eq!(px[(20 * w + 20) as usize][3], 148, "the game shows, darkened");
            assert_eq!(px[(540 * w + 960) as usize][3], 255, "the window is solid");
        }
    }

    /// The window's faces, into `LARP_MENU_SHOT` (a folder).
    #[test]
    #[ignore = "writes pictures; run with LARP_MENU_SHOT"]
    fn greet_pictures() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let dir = std::path::PathBuf::from(dir);
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        let l = lobby(Some(true), true);
        for (name, step, preview, edit) in
            [("greet-1", Step::Hello, false, "paid"), ("greet-2-free", Step::Look, false, "free"), ("greet-2-paid", Step::Look, false, "paid"), ("greet-keep", Step::Keep, true, "paid"), ("greet-forbidden", Step::Forbidden, false, "paid")]
        {
            let a = Account { preview, edit: edit.into(), ..l.account.clone().unwrap() };
            let list = buttons(step, &a);
            let v = GView {
                style: None,
                step,
                server: a.server.clone(),
                motd: a.motd.clone(),
                rules: a.rules.iter().take(3).cloned().collect(),
                name: a.signed_in.clone(),
                tokens: a.mur_tokens,
                players: 17,
                f5_locked: true,
                edit: a.edit.clone(),
                price: 50,
                preview,
                forbidden: "Отключите на нашем сервере: cptntrainer.dll, vicemenu.asi".into(),
                focus: list.len() - 1,
                buttons: list,
                note: None,
                waiting: false,
                text: 1.0,
                home_key: t("greet.key.home").to_owned(),
            };
            let ((w, h, px), _) = paint_with_hits(&v, 1920, 1080).expect("painted");
            let shown: Vec<[u8; 4]> = px
                .iter()
                .map(|&[r, g, b, a]| {
                    let m = |c: u8| ((u32::from(c) * u32::from(a) + 70 * (255 - u32::from(a))) / 255) as u8;
                    [m(r), m(g), m(b), 255]
                })
                .collect();
            std::fs::write(dir.join(format!("{name}.bmp")), super::super::tests::bmp(w, h, &shown)).unwrap();
        }
        larp_core::i18n::set_language(None);
    }
}
