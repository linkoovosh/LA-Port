//! LinkoArts: the player menu of a LinkoArts server, on Home (the mockup's "variant A").
//!
//! While the game is on a LinkoArts server that keeps accounts (the online mod's `[account]` in
//! `mods\Multi\status.ini`, `accounts` not `off`), Home opens a panel on the left, drawn like the
//! new F10 (the same canvas, fonts and colours): at the top the player's initials, name, the
//! server with how many play, and two chips, «Mur-токены N» and «$ N»; then the rows:
//!
//! * «Персонаж»: the character editor with its preview and purchase (`super::super::welcome`);
//! * «Магазин»: what the server sells;
//! * «Игроки онлайн»;
//! * «Правила сервера»: the message of the day and the rules;
//! * «Пожаловаться»: a player, then why (`report` for the mod: `player`, `text`);
//! * «Настройки»: F10's own menu;
//! * «Выйти с сервера» (`leave`).
//!
//! Mouse and keyboard; Esc goes back a page and shuts it from the first, Home shuts it. In solo
//! play and on a host's own server (no accounts) Home is left alone. A small «Home — меню» sits in
//! the bottom left corner while the game is on such a server ([`hint`]).

use std::sync::{Arc, Mutex};

use super::super::menu::linkomods::{self, Account, Lobby};
use super::super::welcome;
use super::*;

/// The pages of the menu.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(in crate::settings) enum Page {
    #[default]
    Main,
    Character,
    Shop,
    Players,
    Rules,
    ReportWho,
    ReportWhy,
}

/// What the menu keeps while it is open.
#[derive(Debug, Default)]
pub(in crate::settings) struct Menu {
    pub(in crate::settings) open: bool,
    pub(in crate::settings) page: Page,
    row: usize,
    /// Who is being reported.
    who: Option<String>,
    /// The hint shown, by what it says (empty: none).
    hint: String,
}

/// What a row does.
#[derive(Debug, Clone, PartialEq)]
enum Kind {
    Go(Page),
    Back,
    /// A row of the welcome page's character section.
    Welcome(Item),
    Buy(String),
    Player(String),
    Reason(&'static str),
    Settings,
    Leave,
    /// Text only.
    Info,
}

#[derive(Debug, Clone, PartialEq)]
struct Row {
    label: String,
    value: String,
    kind: Kind,
    dim: bool,
    pending: bool,
}

fn row(label: impl Into<String>, value: impl Into<String>, kind: Kind) -> Row {
    Row { label: label.into(), value: value.into(), kind, dim: false, pending: false }
}

/// The reasons a player is reported for: their text key, and what the server is told.
const REASONS: [(&str, &str); 4] = [
    ("player.report.cheats", "cheats"),
    ("player.report.insults", "insults"),
    ("player.report.dm", "dm"),
    ("player.report.other", "other"),
];

/// Whether the game is on a LinkoArts server the menu is for: one that keeps accounts.
pub(in crate::settings) fn available(lobby: Option<&Lobby>) -> bool {
    lobby
        .filter(|l| l.state == "connected")
        .and_then(|l| l.account.as_ref())
        .is_some_and(|a| !a.accounts.is_empty() && a.accounts != "off")
}

/// The rows of `page`.
fn rows(page: Page, lobby: &Lobby, a: &Account, who: Option<&str>) -> Vec<Row> {
    let back = || row(t("player.back"), "", Kind::Back);
    let others: Vec<&linkomods::Member> = lobby.members.iter().filter(|m| m.name != lobby.me).collect();
    match page {
        Page::Main => vec![
            row(t("player.character"), "", Kind::Go(Page::Character)),
            row(t("player.shop"), "", Kind::Go(Page::Shop)),
            row(t("player.players"), lobby.players.max(1).to_string(), Kind::Go(Page::Players)),
            row(t("player.rules"), "", Kind::Go(Page::Rules)),
            row(t("player.report"), "", Kind::Go(Page::ReportWho)),
            row(t("player.settings"), "F10", Kind::Settings),
            row(t("player.leave"), "", Kind::Leave),
        ],
        Page::Character => {
            let mut out = vec![back()];
            let items = if a.preview { [Item::Editor, Item::Keep, Item::Cancel].to_vec() } else { [Item::Editor, Item::SaveCharacter].to_vec() };
            for item in items {
                if let Some((label, value, dim, pending)) = welcome::row(item, a, &welcome::Page::default()) {
                    out.push(Row { label, value, kind: Kind::Welcome(item), dim, pending });
                }
            }
            out
        }
        Page::Shop => {
            let mut out = vec![back()];
            for item in &a.shop {
                out.push(row(item.title.clone(), larp_core::i18n::format("player.shop.price", &[&item.price]), Kind::Buy(item.id.clone())));
            }
            if a.shop.is_empty() {
                out.push(Row { dim: true, ..row(t("player.shop.none"), "", Kind::Info) });
            }
            out
        }
        Page::Players => {
            let mut out = vec![back()];
            let me = if lobby.me.is_empty() { a.signed_in.clone() } else { lobby.me.clone() };
            out.push(row(me, t("player.players.you"), Kind::Info));
            for m in &others {
                out.push(Row {
                    pending: m.state == "connecting" || m.state == "lost",
                    dim: m.state == "left",
                    ..row(m.name.clone(), linkomods::member_state(&m.state), Kind::Player(m.name.clone()))
                });
            }
            out
        }
        Page::Rules => {
            let mut out = vec![back()];
            if !a.motd.is_empty() {
                out.push(row(a.motd.clone(), "", Kind::Info));
            }
            for (i, r) in a.rules.iter().enumerate() {
                out.push(row(format!("{}. {r}", i + 1), "", Kind::Info));
            }
            if a.motd.is_empty() && a.rules.is_empty() {
                out.push(Row { dim: true, ..row(t("player.rules.none"), "", Kind::Info) });
            }
            out
        }
        Page::ReportWho => {
            let mut out = vec![back()];
            for m in others.iter().filter(|m| m.state != "left") {
                out.push(row(m.name.clone(), t("player.report.pick"), Kind::Player(m.name.clone())));
            }
            if out.len() == 1 {
                out.push(Row { dim: true, ..row(t("player.report.nobody"), "", Kind::Info) });
            }
            out
        }
        Page::ReportWhy => {
            let mut out = vec![back()];
            for (key, _) in REASONS {
                out.push(row(t(key), who.unwrap_or_default().to_owned(), Kind::Reason(key)));
            }
            out
        }
    }
}

/// The page's title.
fn title(page: Page) -> &'static str {
    t(match page {
        Page::Main => "player.title",
        Page::Character => "player.character",
        Page::Shop => "player.shop",
        Page::Players => "player.players",
        Page::Rules => "player.rules",
        Page::ReportWho | Page::ReportWhy => "player.report",
    })
}

/// Opens the menu at its first page.
pub(in crate::settings) fn open(s: &mut State) {
    s.menu.look.player = Menu { open: true, hint: std::mem::take(&mut s.menu.look.player.hint), ..Menu::default() };
}

/// One step back: the page before, or the menu shut from the first.
fn back(s: &mut State) {
    let m = &mut s.menu.look.player;
    m.row = 0;
    m.page = match m.page {
        Page::Main => {
            super::super::menu::close(s);
            return;
        }
        Page::ReportWhy => Page::ReportWho,
        _ => Page::Main,
    };
}

/// The menu's share of a press.
pub(in crate::settings) fn act_on(s: &mut State, act: u32) {
    let lobby = linkomods::lobby().unwrap_or_default();
    let a = lobby.account.clone().unwrap_or_default();
    act_with(s, act, &lobby, &a);
}

fn act_with(s: &mut State, act: u32, lobby: &Lobby, a: &Account) {
    let m = &s.menu.look.player;
    let list = rows(m.page, lobby, a, m.who.as_deref());
    let n = list.len().max(1);
    let at = m.row.min(n - 1);
    s.menu.note = None;
    if act & UP != 0 {
        s.menu.look.player.row = (at + n - 1) % n;
    } else if act & DOWN != 0 {
        s.menu.look.player.row = (at + 1) % n;
    } else if act & (BACK | LEFT) != 0 {
        back(s);
    } else if act & (CONFIRM | RIGHT) != 0
        && let Some(r) = list.get(at)
    {
        let m = &mut s.menu.look.player;
        match r.kind.clone() {
            Kind::Go(page) => {
                m.page = page;
                m.row = 0;
            }
            Kind::Back => back(s),
            Kind::Welcome(item) => {
                welcome::act(s, item);
            }
            Kind::Buy(id) => {
                if id == "character_edit" {
                    // A change of look is bought after it is seen: the character page.
                    m.page = Page::Character;
                    m.row = 0;
                    s.menu.note = Some(t("player.shop.through_character").to_owned());
                } else {
                    s.menu.note = Some(match linkomods::multi_command("buy", &[("item", &id)]) {
                        Ok(_) => t("player.shop.buying").to_owned(),
                        Err(e) => e,
                    });
                }
            }
            Kind::Player(name) => {
                m.who = Some(name);
                m.page = Page::ReportWhy;
                m.row = 1;
            }
            Kind::Reason(key) => {
                let reason = REASONS.iter().find(|(k, _)| *k == key).map_or("other", |(_, r)| r);
                let who = m.who.clone().unwrap_or_default();
                s.menu.note = Some(match linkomods::multi_command("report", &[("player", &who), ("text", reason)]) {
                    Ok(_) => larp_core::i18n::format("player.report.sent", &[&who]),
                    Err(e) => e,
                });
                m.page = Page::Main;
                m.row = 0;
                m.who = None;
            }
            Kind::Settings => {
                // F10's own menu, in place of this one.
                m.open = false;
                m.page = Page::Main;
            }
            Kind::Leave => {
                let note = linkomods::multi_command("leave", &[]).err();
                super::super::menu::close(s);
                s.menu.note = note;
            }
            Kind::Info => {}
        }
    }
}

/// Where a row of the last picture is, for the mouse.
static HITS: Mutex<Vec<([f32; 4], usize)>> = Mutex::new(Vec::new());

/// The mouse over the menu. Whether the picture changed.
pub(in crate::settings) fn mouse(s: &mut State, ev: MouseEvent) -> bool {
    let at = |x: f32, y: f32| HITS.lock().ok().and_then(|h| h.iter().rev().find(|(r, _)| x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]).map(|(_, i)| *i));
    match ev {
        MouseEvent::Back => {
            act_on(s, BACK);
            true
        }
        MouseEvent::Wheel(d) if d != 0 => {
            act_on(s, if d > 0 { UP } else { DOWN });
            true
        }
        MouseEvent::Wheel(_) => false,
        MouseEvent::Move { x, y } => match at(x, y) {
            Some(i) if i != s.menu.look.player.row => {
                s.menu.look.player.row = i;
                true
            }
            _ => false,
        },
        MouseEvent::Click { x, y } => match at(x, y) {
            Some(i) => {
                s.menu.look.player.row = i;
                act_on(s, CONFIRM);
                true
            }
            // A click beside the panel shuts it.
            None if x > PANEL_W / 1920.0 => {
                super::super::menu::close(s);
                true
            }
            None => false,
        },
    }
}

/// What the picture shows.
#[derive(Clone)]
struct PView {
    name: String,
    server: String,
    players: u32,
    tokens: Option<i64>,
    money: Option<i64>,
    page_title: String,
    rows: Vec<Row>,
    picked: usize,
    note: Option<String>,
    foot: String,
    text: f32,
}

fn view(s: &State, lobby: &Lobby, a: &Account) -> PView {
    let m = &s.menu.look.player;
    let list = rows(m.page, lobby, a, m.who.as_deref());
    let name = if !a.signed_in.is_empty() { a.signed_in.clone() } else { lobby.me.clone() };
    PView {
        name,
        server: if a.server.is_empty() { t("welcome.server.unnamed").to_owned() } else { a.server.clone() },
        players: lobby.players.max(1),
        tokens: a.mur_tokens,
        money: a.money,
        page_title: title(m.page).to_owned(),
        picked: m.row.min(list.len().saturating_sub(1)),
        rows: list,
        note: s.menu.note.clone(),
        foot: t("player.foot").to_owned(),
        text: text_size(s).2,
    }
}

/// Shows the menu as it stands.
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

/// The two letters of a name the avatar shows.
fn initials(name: &str) -> String {
    let words: Vec<&str> = name.split(|c: char| c.is_whitespace() || c == '_' || c == '.' || c == '-').filter(|w| !w.is_empty()).collect();
    let first = |w: &str| w.chars().next().map(|c| c.to_uppercase().collect::<String>()).unwrap_or_default();
    match words.as_slice() {
        [] => "?".to_owned(),
        [one] => one.chars().take(2).flat_map(char::to_uppercase).collect(),
        [a, b, ..] => format!("{}{}", first(a), first(b)),
    }
}

/// The panel's width in the 1920 × 1080 reference.
const PANEL_W: f32 = 600.0;

fn paint(v: &PView, w: u32, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let ((w, h, px), hits) = paint_with_hits(v, w, h)?;
    if let Ok(mut kept) = HITS.lock() {
        *kept = hits;
    }
    Some((w, h, px))
}

fn paint_with_hits(v: &PView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Vec<([f32; 4], usize)>)> {
    if w < 64 || h < 36 {
        return None;
    }
    let mut c = Canvas::new(w, h, false)?;
    let k = h as f32 / 1080.0;
    let geo = Geo { k, ox: 0.0, oy: 0.0, text: v.text };
    let panel_x1 = geo.x(PANEL_W).min(w as f32);
    // The panel: the plum gradient, nearly solid, a violet edge on its right.
    {
        let (fh, x1) = ((h.max(2) - 1) as f32, panel_x1.ceil() as usize);
        let px = c.px();
        for y in 0..h as usize {
            let t = y as f32 / fh;
            let (l, r) = (mix_rgb(PLUM_TL, PLUM_BL, t), mix_rgb(PLUM_TR, PLUM_BR, t));
            for x in 0..x1.min(w as usize) {
                let col = mix_rgb(l, r, x as f32 / x1.max(1) as f32);
                let i = (y * w as usize + x) * 4;
                px[i..i + 4].copy_from_slice(&[col.2, col.1, col.0, 240]);
            }
        }
    }
    c.rect(panel_x1 - geo.s(3.0), 0.0, panel_x1, h as f32, PINK, 1.0, true);
    let left = geo.x(40.0);
    let right = panel_x1 - geo.s(40.0);
    // The player: initials in a disc, the name, the server and how many play.
    let (ax, ay, ar) = (left + geo.s(44.0), geo.y(92.0), geo.s(44.0));
    c.disc(ax, ay, ar, LILAC);
    let ini = initials(&v.name);
    let ini_font = (HEAD_FACE, geo.px(34.0), 600);
    let iw = c.width(&ini, ini_font);
    c.text(ax - iw / 2.0, ay, &ini, ini_font, WHITE);
    let name_x = ax + ar + geo.s(22.0);
    let name_font = (TITLE_FACE, geo.px(34.0), 400);
    let shown_name = c.fitted(&v.name, name_font, right - name_x);
    c.text(name_x, geo.y(74.0), &shown_name, name_font, WHITE);
    let sub_font = (BODY_FACE, geo.px(22.0), 400);
    let sub = larp_core::i18n::format("player.server_line", &[&v.server, &v.players]);
    let sub = c.fitted(&sub, sub_font, right - name_x);
    c.text(name_x, geo.y(114.0), &sub, sub_font, DIM);
    // The chips: Mur tokens and money.
    let chip_font = (HEAD_FACE, geo.px(22.0), 400);
    let mut x = left;
    let chips = [
        larp_core::i18n::format("player.chip.tokens", &[&v.tokens.map_or_else(|| "—".to_owned(), |n| n.to_string())]),
        larp_core::i18n::format("player.chip.money", &[&v.money.map_or_else(|| "—".to_owned(), |n| n.to_string())]),
    ];
    let (cy0, ch) = (geo.y(160.0), geo.s(44.0));
    for (i, chip) in chips.iter().enumerate() {
        let cw = c.width(chip, chip_font) + geo.s(36.0);
        c.capsule(x, cy0, cw, ch, if i == 0 { LILAC } else { (0x2A, 0x24, 0x3E) });
        c.text(x + geo.s(18.0), cy0 + ch / 2.0, chip, chip_font, WHITE);
        x += cw + geo.s(14.0);
    }
    // The page's title and its rows.
    let head_font = (HEAD_FACE, geo.px(30.0), 400);
    c.text(left, geo.y(262.0), &v.page_title, head_font, WHITE);
    c.rect(left, geo.y(286.0), right, geo.y(286.0) + geo.s(1.5).max(1.0), WHITE, 0.25, true);
    let label_font = (BODY_FACE, geo.px(25.0), 400);
    let value_font = (BODY_FACE, geo.px(22.0), 400);
    let wrap_font = (BODY_FACE, geo.px(22.0), 400);
    let mut hits = Vec::new();
    let mut y = geo.y(300.0);
    let bottom = geo.y(980.0);
    for (i, r) in v.rows.iter().enumerate() {
        // Text rows (the rules) wrap; the others are one line with their value at the right.
        let lines = if r.kind == Kind::Info && r.value.is_empty() {
            c.wrap(&r.label, wrap_font, right - left - geo.s(32.0))
        } else {
            vec![r.label.clone()]
        };
        // The character's rows: the label, and what it costs or does under it.
        let two = matches!(r.kind, Kind::Welcome(_)) && !r.value.is_empty();
        let tall = if lines.len() > 1 {
            geo.s(18.0) + geo.s(30.0) * lines.len() as f32
        } else if two {
            geo.s(84.0)
        } else {
            geo.s(62.0)
        };
        if y + tall > bottom {
            break;
        }
        let picked = i == v.picked;
        if picked {
            c.gradient(left - geo.s(12.0), y, right + geo.s(12.0), y + tall, IVORY, LILAC);
        }
        let tone = if r.dim && !picked { DIM } else { WHITE };
        if two {
            let label = c.fitted(&r.label, label_font, right - left - geo.s(16.0));
            c.text(left + geo.s(4.0), y + geo.s(30.0), &label, label_font, tone);
            let value = c.fitted(&r.value, value_font, right - left - geo.s(16.0));
            c.text(left + geo.s(4.0), y + geo.s(60.0), &value, value_font, if picked { WHITE } else { DIM });
            if r.pending {
                c.disc(right + geo.s(4.0), y + tall / 2.0, geo.s(4.0), PINK);
            }
        } else if lines.len() > 1 {
            for (j, line) in lines.iter().enumerate() {
                c.text(left + geo.s(4.0), y + geo.s(24.0) + geo.s(30.0) * j as f32, line, wrap_font, tone);
            }
        } else {
            let mid = y + tall / 2.0;
            let value_w = if r.value.is_empty() { 0.0 } else { c.width(&r.value, value_font).min((right - left) * 0.45) };
            let label = c.fitted(&r.label, if r.kind == Kind::Info { wrap_font } else { label_font }, right - left - value_w - geo.s(40.0));
            if r.kind == Kind::Back {
                c.chevron(left + geo.s(8.0), mid, geo.s(18.0), false, tone);
                c.text(left + geo.s(28.0), mid, &label, label_font, tone);
            } else {
                c.text(left + geo.s(4.0), mid, &label, if r.kind == Kind::Info { wrap_font } else { label_font }, tone);
            }
            if !r.value.is_empty() {
                let value = c.fitted(&r.value, value_font, (right - left) * 0.45);
                c.text_right(right - if matches!(r.kind, Kind::Go(_)) { geo.s(24.0) } else { 0.0 }, mid, &value, value_font, if picked { WHITE } else { DIM });
            }
            if matches!(r.kind, Kind::Go(_) | Kind::Player(_)) {
                c.chevron(right - geo.s(6.0), mid, geo.s(16.0), true, if picked { WHITE } else { DIM });
            }
            if r.pending {
                c.disc(right + geo.s(4.0), mid, geo.s(4.0), PINK);
            }
        }
        if r.kind != Kind::Info {
            hits.push(([left - geo.s(12.0), y, right + geo.s(12.0), y + tall], i));
        }
        y += tall + geo.s(4.0);
    }
    // What came of the last step, and the keys.
    if let Some(note) = &v.note {
        for (j, line) in c.wrap(note, value_font, right - left).into_iter().take(2).enumerate() {
            c.text(left, geo.y(990.0) + geo.s(28.0) * j as f32, &line, value_font, PINK);
        }
    }
    c.text(left, geo.y(1050.0), &v.foot, (BODY_FACE, geo.px(20.0), 400), DIM);
    // Beside the panel: nothing (the game shows through).
    let x1 = panel_x1.ceil() as usize;
    let pixels: Vec<[u8; 4]> = c
        .px()
        .chunks_exact(4)
        .enumerate()
        .map(|(i, p)| {
            if i % w as usize >= x1 {
                [0, 0, 0, 0]
            } else {
                [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]
            }
        })
        .collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some(((w, h, pixels), hits))
}

/// The «Home — меню» hint in the bottom left corner: shown while the game is on a LinkoArts
/// server and no menu is open, hidden otherwise. Called with the status file's lobby about once a
/// second.
pub(in crate::settings) fn hint(s: &mut State, lobby: Option<&Lobby>) {
    let want = if available(lobby) && !crate::settings::menu_open() { t("player.hint").to_owned() } else { String::new() };
    if want == s.menu.look.player.hint {
        return;
    }
    s.menu.look.player.hint = want.clone();
    if want.is_empty() {
        larp_gpu::overlay::hide_bottom_left();
    } else {
        larp_gpu::overlay::show_painted_bottom_left(Arc::new(move |_w, h| paint_hint(&want, h)));
    }
}

/// The hint's small picture for an output `h` high.
fn paint_hint(text: &str, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let k = h as f32 / 1080.0;
    let font = (HEAD_FACE, ((22.0 * k).round() as u32).max(10), 400);
    // Measured on a scratch canvas, then drawn on one its size.
    let tw = Canvas::new(8, 8, false)?.width(text, font);
    let (pw, ph) = ((tw + 36.0 * k).ceil() as u32, ((44.0 * k).ceil() as u32).max(14));
    let mut c = Canvas::new(pw, ph, false)?;
    c.capsule(0.0, 0.0, pw as f32, ph as f32, (0x17, 0x14, 0x24));
    c.text(18.0 * k, ph as f32 / 2.0, text, font, WHITE);
    let px = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 && (p[0] | p[1] | p[2]) == 0 { 0 } else if p[3] == 0 { 255 } else { (f32::from(p[3]) * 0.85) as u8 }]).collect();
    Some((pw, ph, px))
}

#[cfg(test)]
mod tests {
    use super::*;
    use super::super::super::menu::linkomods::{Member, ShopItem};

    fn lobby(accounts: &str) -> Lobby {
        Lobby {
            state: "connected".into(),
            me: "Linko".into(),
            players: 3,
            members: vec![Member { name: "Ann".into(), state: "playing".into() }, Member { name: "Bob".into(), state: "left".into() }],
            account: Some(Account {
                server: "LinkoArts Online".into(),
                accounts: accounts.into(),
                signed_in: "Linko".into(),
                mur_tokens: Some(120),
                money: Some(300),
                edit: "paid".into(),
                edit_price: Some(50),
                rules: vec!["Без читов".into()],
                shop: vec![ShopItem { id: "character_edit".into(), title: "Смена внешности".into(), price: 50 }],
                ..Account::default()
            }),
            ..Lobby::default()
        }
    }

    #[test]
    fn the_menu_is_for_a_server_that_keeps_accounts() {
        assert!(available(Some(&lobby("required"))));
        assert!(available(Some(&lobby("optional"))));
        assert!(!available(Some(&lobby("off"))), "a host's own server");
        assert!(!available(None), "solo play");
        assert!(!available(Some(&Lobby { state: "connected".into(), ..Lobby::default() })), "a server that greets nobody");
        let mut out = lobby("required");
        out.state = "error".into();
        assert!(!available(Some(&out)));
    }

    #[test]
    fn each_page_has_its_rows() {
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let main = rows(Page::Main, &l, &a, None);
        assert_eq!(main.len(), 7);
        assert_eq!(main[2].value, "3");
        assert_eq!(main[5].kind, Kind::Settings);
        assert_eq!(main.last().unwrap().kind, Kind::Leave);
        let character = rows(Page::Character, &l, &a, None);
        assert_eq!(character.iter().map(|r| r.kind.clone()).collect::<Vec<_>>(), [Kind::Back, Kind::Welcome(Item::Editor), Kind::Welcome(Item::SaveCharacter)]);
        let seeing = Account { preview: true, ..a.clone() };
        assert_eq!(rows(Page::Character, &l, &seeing, None).len(), 4, "editor, buy, cancel");
        assert_eq!(rows(Page::Shop, &l, &a, None)[1].kind, Kind::Buy("character_edit".into()));
        let players = rows(Page::Players, &l, &a, None);
        assert_eq!(players.len(), 4, "back, you, Ann, Bob");
        let who = rows(Page::ReportWho, &l, &a, None);
        assert_eq!(who.iter().filter(|r| matches!(r.kind, Kind::Player(_))).count(), 1, "who left is not reported");
        assert_eq!(rows(Page::ReportWhy, &l, &a, Some("Ann")).len(), 1 + REASONS.len());
        assert_eq!(rows(Page::Rules, &l, &a, None).len(), 2);
    }

    #[test]
    fn a_player_is_reported_then_the_menu_goes_back_to_its_first_page() {
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let mut s = State {
            path: Default::default(),
            file: crate::settings::file::File::parse(""),
            opts: Vec::new(),
            menu: Default::default(),
            manager: None,
            live: false,
            applied: false,
        };
        open(&mut s);
        // The fifth row: «Пожаловаться».
        for _ in 0..4 {
            act_with(&mut s, DOWN, &l, &a);
        }
        act_with(&mut s, CONFIRM, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::ReportWho);
        act_with(&mut s, DOWN, &l, &a);
        act_with(&mut s, CONFIRM, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::ReportWhy);
        assert_eq!(s.menu.look.player.who.as_deref(), Some("Ann"));
        // Back goes to the player list, then to the first page.
        act_with(&mut s, BACK, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::ReportWho);
        act_with(&mut s, BACK, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::Main);
        // «Настройки»: F10's menu takes over.
        for _ in 0..5 {
            act_with(&mut s, DOWN, &l, &a);
        }
        act_with(&mut s, CONFIRM, &l, &a);
        assert!(!s.menu.look.player.open);
    }

    #[test]
    fn initials_of_a_name() {
        assert_eq!(initials("Linko"), "LI");
        assert_eq!(initials("Кира Смирнова"), "КС");
        assert_eq!(initials("big_bob"), "BB");
        assert_eq!(initials(""), "?");
    }

    #[test]
    fn the_menu_and_the_hint_paint() {
        let _g = crate::settings::test_globals();
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let v = PView {
            name: "Linko".into(),
            server: "LinkoArts Online".into(),
            players: 3,
            tokens: Some(120),
            money: Some(300),
            page_title: "Меню".into(),
            rows: rows(Page::Main, &l, &a, None),
            picked: 0,
            note: None,
            foot: "Esc".into(),
            text: 1.0,
        };
        let ((w, h, px), hits) = paint_with_hits(&v, 1920, 1080).expect("painted");
        assert_eq!(px.len(), (w * h) as usize);
        assert_eq!(hits.len(), 7, "every row can be clicked");
        assert_eq!(px[(500 * w + 1800) as usize][3], 0, "the game shows beside the panel");
        assert!(px[(500 * w + 100) as usize][3] > 200, "the panel is solid");
        let (hw, hh, hpx) = paint_hint("Home — меню", 1080).expect("hint");
        assert_eq!(hpx.len(), (hw * hh) as usize);
    }

    /// The menu as F10 would show it, into `LARP_MENU_SHOT` (a folder).
    #[test]
    #[ignore = "writes pictures; run with LARP_MENU_SHOT"]
    fn player_menu_pictures() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let dir = std::path::PathBuf::from(dir);
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        for (name, page, picked) in [("home-menu", Page::Main, 0), ("home-personazh", Page::Character, 1), ("home-pravila", Page::Rules, 0)] {
            let list = rows(page, &l, &a, None);
            let v = PView {
                name: "Linko".into(),
                server: "LinkoArts Online".into(),
                players: 3,
                tokens: Some(120),
                money: Some(300),
                page_title: title(page).to_owned(),
                rows: list,
                picked,
                note: None,
                foot: t("player.foot").to_owned(),
                text: 1.0,
            };
            let ((w, h, px), _) = paint_with_hits(&v, 1920, 1080).expect("painted");
            // Over a grey "game", so the see-through part shows.
            let shown: Vec<[u8; 4]> = px
                .iter()
                .map(|&[r, g, b, a]| {
                    let m = |c: u8| ((u32::from(c) * u32::from(a) + 70 * (255 - u32::from(a))) / 255) as u8;
                    [m(r), m(g), m(b), 255]
                })
                .collect();
            std::fs::write(dir.join(format!("{name}.bmp")), super::super::tests::bmp(w, h, &shown)).unwrap();
        }
        let (w, h, px) = paint_hint(t("player.hint"), 1080).unwrap();
        std::fs::write(dir.join("home-hint.bmp"), super::super::tests::bmp(w, h, &px)).unwrap();
        larp_core::i18n::set_language(None);
    }
}
