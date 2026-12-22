//! LinkoArts: an RP server's windows over the game (РП-0: `LinkoArts-Online-план.md`, «Этап 3» and
//! «РП-0, окна билда»), drawn like the welcome window. Only on an RP server: the online mod writes
//! `[rp]` in its status there and nowhere else.
//!
//! * «Новый персонаж»: the first name, the last name, the date of birth and the sex, checked here
//!   the way the server will (two to sixteen letters of one alphabet, one «-» between two of
//!   them, a real date), then
//!   `rp_char_create`; the server's refusal in plain words. Once made: the passport's number, and
//!   «Внешность» opens the character editor. It opens by itself while the account has no character
//!   (after the greeting), and again a minute after Esc shut it.
//! * «Без сознания»: the time left until the hospital, «Вызвать медика», «В больницу — $600» once
//!   the time is up (a medic raises for $300); then what came of it and what it cost. It opens by
//!   itself over anything but the chat (T opens the chat from it; it comes back after).
//! * Cash offered by another player: «Принять» or «Отказаться».
//! * The admin jail: a band at the top, «Вы в админ-тюрьме: 12:30» and the reason, while it lasts
//!   (the time runs only online); a raising under way (`[rp_reviving]`) in its place while it
//!   goes: «Вас поднимает Анна Смирнова: 7 с» or «Вы поднимаете Ивана Петрова: 7 с».
//!
//! The server lets no one without a character into a lobby: the mod signs in and writes `[rp]`
//! with `need_char = 1` before it connects, so «Новый персонаж» does not wait for `connected`.

use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use super::super::menu::linkomods::{self, Lobby, Rp, RpNear, RpOffer, RpStart, RpStay};
use super::super::welcome;
use super::*;

/// Which face of the window.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(in crate::settings) enum Face {
    #[default]
    Create,
    Created,
    Downed,
    Result,
    Offer,
    /// LinkoArts RP: what can be done with a player near (Y), in the server's style.
    Near,
    /// LinkoArts RP's start (RP start's `rpstart.rs`): which of the two characters to play, the
    /// editor step by step, where one arrives.
    Slots,
    Editor,
    Story,
    /// The guide's word and the hotels near with rooms free (`[rp_guide]`), a trailer's or an
    /// abandoned house's page (`[rp_shack]`), one's own shack being broken into (`shack_alarm`).
    Guide,
    Shack,
    Alarm,
}

/// The faces drawn on the start's plate (`paint_start`).
fn plated(f: Face) -> bool {
    starting(f) || matches!(f, Face::Guide | Face::Shack)
}

/// What a shack's page offers, in its order: the server's `can` the mod takes an order for.
const SHACK_DOS: [&str; 6] = ["enter", "take", "claim", "break", "alarm_call", "leave"];

/// An act on a shack's page: an op of `SHACK_DOS`, or taking back a thing kept from one's old shack
/// (its place in `[rp_frozen]`).
#[derive(Debug, Clone, PartialEq, Eq)]
enum ShackAct {
    Do(&'static str),
    Frozen(usize),
}

fn shack_acts(w: &Win) -> Vec<ShackAct> {
    let Some(h) = &w.stay.shack else { return Vec::new() };
    let mut out: Vec<ShackAct> = SHACK_DOS.iter().filter(|d| h.can.iter().any(|c| c == *d)).map(|d| ShackAct::Do(d)).collect();
    out.extend((0..w.stay.frozen.len()).map(ShackAct::Frozen));
    out
}

/// The editor's steps in order (`char_step`).
const STEPS: [&str; 5] = ["sex", "base", "tattoo", "clothes", "save"];
/// The most tattoos (RP start's rule), and the clothes one must wear.
const TATTOO_MOST: usize = 4;
const WEAR_NEEDED: [&str; 3] = ["top", "legs", "shoes"];
/// A whole look of the base (the server's `look` slot, «Образ N»): top, legs and shoes in one.
const WEAR_WHOLE: &str = "look";

/// The clothes step may go on: a whole look picked, or a top, legs and shoes each.
fn wear_enough(wear: &[(String, String)]) -> bool {
    wear.iter().any(|(sl, _)| sl == WEAR_WHOLE) || WEAR_NEEDED.iter().all(|n| wear.iter().any(|(sl, _)| sl == n))
}

/// The faces of the start.
fn starting(f: Face) -> bool {
    matches!(f, Face::Slots | Face::Editor | Face::Story)
}

/// The editor's step shown.
fn step_of(w: &Win) -> &str {
    w.start.step.as_str()
}

/// The bases of the sex picked (all, with none picked).
fn bases_of(st: &RpStart) -> Vec<&(String, String, String, bool)> {
    st.bases.iter().filter(|b| st.sex.is_empty() || b.2.is_empty() || b.2 == st.sex).collect()
}

/// What the keyboard goes through on the editor's step: its choices, then «Далее» where the step
/// has one (tattoos and clothes are picked first, then sent; the save's three fields, then
/// «Сохранить»).
fn editor_places(w: &Win) -> usize {
    match step_of(w) {
        "sex" => 2,
        "base" => bases_of(&w.start).len().max(1),
        "tattoo" => w.start.tattoos.len() + 1,
        "clothes" => w.start.wardrobe.len() + 1,
        "save" => 4,
        _ => 1,
    }
}

/// The value a step sends (`rp_char_step {step, value}`) as it stands now.
fn step_value(w: &Win, step: &str) -> String {
    match step {
        "sex" => w.start.sex.clone(),
        "base" => w.start.base.clone(),
        "tattoo" => w.tat_on.join(","),
        // A whole look's id is already `look:N` (the mod's own form): sent as it is, not `look:look:N`.
        "clothes" => w.wear.iter().map(|(a, b)| if a == WEAR_WHOLE { b.clone() } else { format!("{a}:{b}") }).collect::<Vec<_>>().join(","),
        _ => String::new(),
    }
}

/// Enter on a face of the start.
fn press_start(s: &mut State, now: Instant) {
    let w = &mut s.menu.look.rp;
    if w.asked.is_some() {
        return;
    }
    let i = w.focus;
    match w.face {
        Face::Slots => {
            let Some(slot) = w.start.slots.get(i).map(|x| x.0.clone()) else { return };
            send(s, "rp_slot_pick", &[("slot", &slot)], now);
        }
        Face::Story => {
            let Some(id) = w.start.spawns.get(i).map(|x| x[0].clone()) else { return };
            send(s, "rp_spawn_pick", &[("id", &id)], now);
        }
        Face::Editor => match step_of(w).to_owned().as_str() {
            "sex" => {
                let v = if i == 0 { "f" } else { "m" };
                send(s, "rp_char_step", &[("step", "sex"), ("value", v)], now);
            }
            "base" => {
                let Some(id) = bases_of(&w.start).get(i).map(|b| b.0.clone()) else { return };
                send(s, "rp_char_step", &[("step", "base"), ("value", &id)], now);
            }
            "tattoo" => {
                if let Some(id) = w.start.tattoos.get(i).map(|x| x[0].clone()) {
                    if let Some(at) = w.tat_on.iter().position(|t| *t == id) {
                        w.tat_on.remove(at);
                    } else if w.tat_on.len() < TATTOO_MOST {
                        w.tat_on.push(id);
                    } else {
                        w.note = Some(tf("rp.start.tattoo.most", &[&TATTOO_MOST]));
                    }
                    return;
                }
                let v = step_value(w, "tattoo");
                send(s, "rp_char_step", &[("step", "tattoo"), ("value", &v)], now);
            }
            "clothes" => {
                if let Some([id, _, slot]) = w.start.wardrobe.get(i).cloned() {
                    if w.wear.iter().any(|(sl, x)| *sl == slot && *x == id) {
                        w.wear.retain(|(sl, _)| *sl != slot);
                    } else {
                        w.wear.retain(|(sl, _)| *sl != slot);
                        w.wear.push((slot, id));
                    }
                    return;
                }
                if !wear_enough(&w.wear) {
                    w.note = Some(t("rp.start.wear.needed").to_owned());
                    return;
                }
                let v = step_value(w, "clothes");
                send(s, "rp_char_step", &[("step", "clothes"), ("value", &v)], now);
            }
            "save" => {
                if i < 3 {
                    w.focus += 1;
                    return;
                }
                w.checked = true;
                let f = faults(w);
                if let Some(at) = f[..3].iter().position(Option::is_some) {
                    w.focus = at;
                    return;
                }
                let (first, last, slot, role) = (w.first.clone(), w.last.clone(), w.start.char_slot.clone(), w.start.char_role.clone());
                let born = born_iso(&w.born).unwrap_or_default();
                send(s, "rp_char_save", &[("slot", &slot), ("first_name", &first), ("last_name", &last), ("born", &born), ("role", &role)], now);
            }
            _ => {}
        },
        _ => {}
    }
    let w = &mut s.menu.look.rp;
    if w.asked.is_some() {
        w.note = Some(t("rp.near.sending").to_owned());
    }
}

/// Esc in the editor: the step before, with what was picked at it (the mod lets one go back).
fn editor_back(s: &mut State, now: Instant) {
    let w = &s.menu.look.rp;
    let Some(at) = STEPS.iter().position(|x| *x == step_of(w)).filter(|at| *at > 0) else { return };
    let prev = STEPS[at - 1];
    let v = step_value(w, prev);
    send(s, "rp_char_step", &[("step", prev), ("value", &v)], now);
}

/// The places of «Новый персонаж» the keyboard goes through, in order.
const FIRST: usize = 0;
const LAST: usize = 1;
const BORN: usize = 2;
const SEX: usize = 3;
const GO: usize = 4;

/// A part of a name: this many letters at least and at most, and one hyphen between two of them
/// (the server's rule, narrower than the mod's: world-sync 6e802b7).
const NAME_LEAST: usize = 2;
const NAME_MOST: usize = 16;

/// The sign a name may have between its letters (Анна-Мария), once.
fn name_sign(c: char) -> bool {
    c == '-'
}
/// How long the server's answer is waited for.
const ANSWER_WAIT: Duration = Duration::from_secs(15);
/// How long cash offered to a player is waited for: the player has 30 s to take it, and the mod
/// waits 40 s for the server to say what came of it.
pub(in crate::settings) const OFFER_WAIT: Duration = Duration::from_secs(45);
/// How long `cmd`'s answer is waited for.
fn answer_wait(cmd: &str) -> Duration {
    if cmd == "rp_give_cash" { OFFER_WAIT } else { ANSWER_WAIT }
}
/// «Новый персонаж» shut with Esc opens again after this.
const AGAIN_AFTER: Duration = Duration::from_secs(60);
/// What came of a press on «Без сознания» stays this long, then the server's line comes back.
const NOTE_FOR: Duration = Duration::from_secs(8);
/// What came of a knock-out stays this long.
const RESULT_FOR: Duration = Duration::from_secs(8);
/// What a medic and the hospital cost when the server does not say (the owner's prices).
const MEDIC_PRICE: i64 = 300;
const HOSPITAL_PRICE: i64 = 600;

/// What the windows keep.
#[derive(Debug, Default)]
pub(in crate::settings) struct Win {
    pub(in crate::settings) open: bool,
    pub(in crate::settings) face: Face,
    /// The window is to open now (`poll` says, the menu opens it).
    pub(in crate::settings) due: bool,
    /// The picture changed since it was shown.
    pub(in crate::settings) dirty: bool,
    /// The window shut by itself (the result shown long enough, an offer taken back, the server
    /// left): the menu it was is to shut too.
    pub(in crate::settings) shut_self: bool,
    focus: usize,
    first: String,
    last: String,
    /// The date's digits as typed: `ДДММГГГГ`.
    born: String,
    /// The sex picked: `Some(true)` female.
    female: Option<bool>,
    /// «Далее» was pressed: each field says what is wrong with it.
    checked: bool,
    /// An order waiting for the server: its id, its command, since when.
    asked: Option<(u64, &'static str, Instant)>,
    note: Option<String>,
    /// The passport given (on «Персонаж создан»).
    passport: String,
    /// When «Новый персонаж» was shut without a character made.
    shut_at: Option<Instant>,
    /// Knocked out: the seconds left as last read, and when.
    left: Option<(u64, Instant)>,
    medic_called: bool,
    can_hospital: bool,
    prices: (i64, i64),
    /// Knocked out: the server's line (`aid_text`: the injury, who helps), whether the player is
    /// taken somewhere (the window is a strip then), and the note shown with since when.
    aid: String,
    carried: bool,
    noted: Option<(String, Instant)>,
    /// `life_end` as it was when the knock-out began, and what came of it (title, text, since).
    life_end: Option<String>,
    result: Option<(String, String, Instant)>,
    /// The offer shown, and those answered.
    offer: Option<RpOffer>,
    answered: Vec<String>,
    /// The jail: the seconds left as last read and when, its kind, its reason; the band painted.
    jail: Option<(u64, Instant, String, String)>,
    /// A raising under way: the seconds left as last read and when, whether this player is the one
    /// raised, the other's name.
    reviving: Option<(u64, Instant, bool, String)>,
    band: String,
    /// The knock-out's seconds as last shown.
    shown_left: u64,
    /// «Взаимодействие»: the players near as they were when Y was pressed, the one picked, and
    /// whether this player has the police's tablet (cuffs and the rest are offered then).
    near: Vec<RpNear>,
    near_at: usize,
    police: bool,
    /// Whether the cuffs are this player's to handle (`cuff_right`; without it, the tablet's), and
    /// those near whose cuffs come off only with a reason (typed in Home, on their case).
    cuffs: bool,
    reasons: Vec<String>,
    /// The start as the mod last said it, the editor's step last seen, and what is picked on the
    /// steps that are sent with «Далее» (tattoos, clothes: slot, id).
    start: RpStart,
    step_seen: String,
    tat_on: Vec<String>,
    wear: Vec<(String, String)>,
    /// The place stood in when Y was pressed (`[rp] here_*`: id, kind, name, what is done there):
    /// its acts come first; `None` once «Игроки рядом» is picked, or with none.
    place: Option<[String; 4]>,
    /// The guide, the hotels and the shacks as the mod last said them; what of the guide and of a
    /// shack's page was last seen (a window opens when the server sends one again); a face waiting
    /// to be opened; the alarm answered (its shack) and its seconds as shown.
    stay: RpStay,
    guide_seen: Option<String>,
    shack_seen: Option<String>,
    stay_due: Option<Face>,
    alarm_done: String,
    alarm_left: Option<u64>,
}

/// What can be done with a player near (`Face::Near`): the mod's orders, each to the player's uid.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Act {
    /// The place stood in done as its key would (`rp_place_use`).
    Use,
    /// From the place to the players near.
    People,
    Passport,
    Cash(i64),
    Revive,
    Cuff,
    Uncuff,
    Escort,
    Seat,
    /// The next player near.
    Next,
}

/// The sums offered to hand over at once (any other: Home's «Передать деньги»).
const CASH_STEPS: [i64; 3] = [100, 500, 1000];

/// The acts on the player picked, in the window's order.
fn acts(w: &Win) -> Vec<Act> {
    if w.place.is_some() {
        let mut out = vec![Act::Use];
        if !w.near.is_empty() {
            out.push(Act::People);
        }
        return out;
    }
    let Some(p) = w.near.get(w.near_at) else { return Vec::new() };
    let mut out = vec![Act::Passport];
    out.extend(CASH_STEPS.map(Act::Cash));
    if p.down == Some(true) {
        out.push(Act::Revive);
    }
    if w.cuffs {
        out.extend([Act::Cuff, Act::Uncuff]);
    }
    if w.police {
        out.extend([Act::Escort, Act::Seat]);
    }
    if w.near.len() > 1 {
        out.push(Act::Next);
    }
    out
}

/// An act's stencil icon and words.
fn act_face(w: &Win, a: Act) -> (&'static str, String) {
    match a {
        Act::Use => {
            let (kind, what) = w.place.as_ref().map_or(("", ""), |p| (p[1].as_str(), p[3].as_str()));
            (kind_icon(kind), if what.is_empty() { t("rp.near.use").to_owned() } else { what.to_owned() })
        }
        Act::People => ("hand", tf("rp.near.people", &[&w.near.len()])),
        Act::Passport => ("id", t("rp.near.passport").to_owned()),
        Act::Cash(n) => ("cash", tf("rp.near.cash", &[&super::player::grouped(n)])),
        Act::Revive => ("medic", t("rp.near.revive").to_owned()),
        Act::Cuff => ("cuff", t("rp.near.cuff").to_owned()),
        Act::Uncuff => ("cuff", t("rp.near.uncuff").to_owned()),
        Act::Escort => ("hand", t("rp.near.escort").to_owned()),
        Act::Seat => ("car", t("rp.near.seat").to_owned()),
        Act::Next => ("talk", t("rp.near.next").to_owned()),
    }
}

/// What a face of the start shows.
#[derive(Clone, Default)]
struct StartView {
    title: String,
    step: Option<usize>,
    cards: Vec<(&'static str, String, String, String, String)>,
    rows: Vec<(String, String, Option<bool>)>,
    button: Option<String>,
    /// The rows are the save's fields (typed, a fault under each).
    fields: bool,
    /// The base's model being put on, or why it could not be (`char_model`).
    model: Option<String>,
    /// Lines under the head (the guide's hello; what the shack is and who holds it), and the
    /// guide's advice (title, text) in a column at the left, the cards then stacked at the right.
    lead: Vec<String>,
    notes: Vec<(String, String)>,
    /// The line at the foot while nothing was answered.
    hint: Option<String>,
}

/// `850 м`, `3,2 км`.
fn dist_words(m: f32) -> String {
    if m < 1000.0 { tf("rp.guide.dist_m", &[&format!("{m:.0}")]) } else { tf("rp.guide.dist_km", &[&format!("{:.1}", m / 1000.0).replace('.', ",")]) }
}

/// The guide's face: its hello, its advice, the hotels near as cards (Enter rents a room for a
/// week).
fn guide_view(w: &Win) -> StartView {
    let Some(g) = &w.stay.guide else { return StartView::default() };
    let money = |n: Option<i64>| n.map_or_else(|| "—".to_owned(), super::player::grouped);
    let cards = g
        .hotels
        .iter()
        .map(|h| {
            let mut sub = tf("rp.guide.hotel.stars", &[&h.stars]);
            if let Some(d) = h.dist {
                sub = format!("{sub} · {}", dist_words(d));
            }
            if !g.mark.is_empty() && g.mark == h.id {
                sub = format!("{sub} · {}", t("rp.guide.hotel.marked"));
            }
            let text = tf("rp.guide.hotel.text", &[&money(h.day), &money(h.week), &h.free.unwrap_or(0)]);
            let tag = if h.free.unwrap_or(1) > 0 { t("rp.guide.hotel.rent") } else { t("rp.guide.hotel.full") };
            ("house", h.name.clone(), sub, text, tag.to_owned())
        })
        .collect();
    let mut lead = Vec::new();
    if !g.hello.is_empty() {
        lead.push(g.hello.clone());
    }
    if g.hotels.is_empty() {
        lead.push(t("rp.guide.none").to_owned());
    }
    StartView {
        title: if g.title.is_empty() { t("rp.guide.title").to_owned() } else { g.title.clone() },
        cards,
        lead,
        notes: g.steps.iter().map(|s| (s[1].clone(), s[2].clone())).collect(),
        hint: Some(t("rp.guide.hint").to_owned()),
        ..StartView::default()
    }
}

/// A shack's face: what it is and who holds it, then what can be done there (rows).
fn shack_view(w: &Win) -> StartView {
    let Some(h) = &w.stay.shack else { return StartView::default() };
    let kind = t(if h.kind == "house" { "rp.shack.kind.house" } else { "rp.shack.kind.trailer" }).to_owned();
    let held = if !w.stay.own.is_empty() && w.stay.own == h.id {
        t("rp.shack.own").to_owned()
    } else if h.state == "taken" && !h.owner.is_empty() {
        let mut s = tf("rp.shack.taken", &[&h.owner]);
        if h.asleep {
            s = format!("{s} · {}", t("rp.shack.asleep"));
        }
        s
    } else if h.state == "taken" {
        t("rp.shack.taken_some").to_owned()
    } else {
        t("rp.shack.free").to_owned()
    };
    let mut lead = vec![format!("{kind} · {held}")];
    if let Some(n) = h.break_left_s.filter(|n| *n > 0) {
        lead.push(tf("rp.shack.breaking", &[&n]));
    }
    if h.blocked {
        lead.push(t("rp.shack.blocked").to_owned());
    }
    let locks = if h.locks.is_empty() { &w.stay.locks } else { &h.locks };
    if !locks.is_empty() && locks != "0" {
        lead.push(tf("rp.shack.locks", &[locks]));
    }
    let rows: Vec<(String, String, Option<bool>)> = shack_acts(w)
        .into_iter()
        .map(|a| match a {
            ShackAct::Do(d) => (t(&format!("rp.shack.do.{d}")).to_owned(), t(&format!("rp.shack.do.{d}.hint")).to_owned(), None),
            ShackAct::Frozen(i) => {
                let (_, _, name, n) = &w.stay.frozen[i];
                (tf("rp.shack.frozen", &[name, n]), t("rp.shack.frozen.hint").to_owned(), None)
            }
        })
        .collect();
    if rows.is_empty() {
        lead.push(t("rp.shack.nothing").to_owned());
    }
    StartView {
        title: if h.name.is_empty() { kind } else { h.name.clone() },
        rows,
        lead,
        hint: Some(t("rp.shack.hint").to_owned()),
        ..StartView::default()
    }
}

/// A slot's role in words (`crime`, `state`, none).
fn role_words(role: &str) -> String {
    match role {
        "crime" => t("rp.start.role.crime").to_owned(),
        "state" => t("rp.start.role.state").to_owned(),
        _ => t("rp.start.role.any").to_owned(),
    }
}

fn start_view(w: &Win) -> StartView {
    let st = &w.start;
    match w.face {
        Face::Slots => StartView {
            title: t("rp.start.slots").to_owned(),
            cards: st
                .slots
                .iter()
                .map(|(slot, name, role, used)| {
                    let icon = if role == "crime" { "skull" } else if role == "state" { "crest" } else { "id" };
                    let title = if *used && !name.is_empty() { name.clone() } else { t("rp.start.slot.free").to_owned() };
                    let text = if *used { t("rp.start.slot.play").to_owned() } else { t("rp.start.slot.make").to_owned() };
                    (icon, title, tf("rp.start.slot.n", &[slot]), text, role_words(role))
                })
                .collect(),
            ..StartView::default()
        },
        Face::Story => StartView {
            title: t("rp.start.story").to_owned(),
            cards: st
                .spawns
                .iter()
                .map(|x| {
                    let icon = match x[4].as_str() {
                        "crest" => "crest",
                        "bag" => "bag",
                        "house" => "house",
                        "skull" => "skull",
                        "cash" => "cash",
                        _ => "id",
                    };
                    (icon, x[1].clone(), x[2].clone(), x[3].clone(), String::new())
                })
                .collect(),
            ..StartView::default()
        },
        Face::Editor => {
            let step = STEPS.iter().position(|x| *x == st.step);
            let model = match st.model.as_str() {
                "going" => Some(t("rp.start.model.going").to_owned()),
                m => m.strip_prefix("error:").map(|why| tf("rp.start.model.error", &[&why])),
            };
            let mut v = StartView { title: t("rp.start.editor").to_owned(), step, model, ..StartView::default() };
            match st.step.as_str() {
                "sex" => {
                    v.cards = vec![
                        ("id", t("rp.create.female").to_owned(), String::new(), String::new(), String::new()),
                        ("id", t("rp.create.male").to_owned(), String::new(), String::new(), String::new()),
                    ];
                }
                "base" => {
                    v.rows = bases_of(st)
                        .into_iter()
                        .map(|b| (b.1.clone(), if b.3 { t("rp.start.preset").to_owned() } else { String::new() }, Some(b.0 == st.base)))
                        .collect();
                }
                "tattoo" => {
                    v.rows = st.tattoos.iter().map(|x| (x[1].clone(), x[2].clone(), Some(w.tat_on.contains(&x[0])))).collect();
                    v.button = Some(tf("rp.start.tattoo.next", &[&w.tat_on.len(), &TATTOO_MOST]));
                }
                "clothes" => {
                    v.rows = st
                        .wardrobe
                        .iter()
                        .map(|x| {
                            let slot = t(&format!("rp.start.wear.{}", x[2])).to_owned();
                            (x[1].clone(), slot, Some(w.wear.iter().any(|(sl, id)| *sl == x[2] && *id == x[0])))
                        })
                        .collect();
                    v.button = Some(t("rp.start.next").to_owned());
                }
                "save" => {
                    let f = if w.checked { faults(w) } else { [None, None, None, None] };
                    let (typed, rest) = born_mask(&w.born);
                    v.rows = vec![
                        (t("rp.create.first").to_owned(), w.first.clone(), None),
                        (t("rp.create.last").to_owned(), w.last.clone(), None),
                        (t("rp.create.born").to_owned(), format!("{typed}{rest}"), None),
                    ];
                    for (r, fault) in v.rows.iter_mut().zip(f) {
                        if let Some(fault) = fault {
                            r.1 = format!("{} — {fault}", r.1);
                        }
                    }
                    v.fields = true;
                    v.button = Some(t("rp.start.save").to_owned());
                }
                _ => {}
            }
            v
        }
        Face::Guide => guide_view(w),
        Face::Shack => shack_view(w),
        _ => StartView::default(),
    }
}

/// Enter on the guide's hotel or a shack's act.
fn press_stay(s: &mut State, now: Instant) {
    let w = &mut s.menu.look.rp;
    if w.asked.is_some() {
        return;
    }
    let i = w.focus;
    match w.face {
        Face::Guide => {
            let Some(h) = w.stay.guide.as_ref().and_then(|g| g.hotels.get(i)).cloned() else { return };
            if h.free == Some(0) {
                w.note = Some(t("rp.guide.hotel.full").to_owned());
                return;
            }
            send(s, "rp_rent_week", &[("id", &h.id)], now);
        }
        Face::Shack => {
            let Some(id) = w.stay.shack.as_ref().map(|h| h.id.clone()) else { return };
            match shack_acts(w).get(i).cloned() {
                Some(ShackAct::Do(d)) => send(s, "rp_shack", &[("do", d), ("id", &id)], now),
                Some(ShackAct::Frozen(at)) => {
                    let Some((from, item, _, n)) = w.stay.frozen.get(at).cloned() else { return };
                    send(s, "rp_shack", &[("do", "frozen_take"), ("id", &from), ("item", &item), ("n", &n.to_string())], now);
                }
                None => return,
            }
        }
        _ => return,
    }
    let w = &mut s.menu.look.rp;
    if w.asked.is_some() {
        w.note = Some(t("rp.near.sending").to_owned());
    }
}

/// The mod's order for an act on `uid`, with its fields.
fn act_order(a: Act, uid: &str) -> Option<(&'static str, Vec<(&'static str, String)>)> {
    let to = |k: &'static str| vec![(k, uid.to_owned())];
    Some(match a {
        Act::Passport => ("rp_show_passport", to("uid")),
        Act::Cash(n) => ("rp_give_cash", vec![("to", uid.to_owned()), ("amount", n.to_string())]),
        Act::Revive => ("rp_revive", to("uid")),
        Act::Cuff => ("rp_cuff", to("uid")),
        Act::Uncuff => ("rp_uncuff", to("uid")),
        Act::Escort => ("rp_escort", vec![("uid", uid.to_owned()), ("on", "1".to_owned())]),
        Act::Seat => ("rp_seat", to("uid")),
        Act::Use => ("rp_place_use", to("id")),
        Act::Next | Act::People => return None,
    })
}

/// A place's stencil icon by its kind as the map has it (`places::map_kind` of the mod).
fn kind_icon(kind: &str) -> &'static str {
    match kind {
        "bank" => "cash",
        "job" => "wrench",
        "rent" | "property" | "home" | "shack" | "hotel" => "house",
        "ems" => "hosp",
        "police" | "jail" => "crest",
        "shop" | "pawn" => "bag",
        "garage" | "taxi" | "taxi_call" => "car",
        "fire" | "call" => "medic",
        "ranger" => "bear",
        _ => "talk",
    }
}

/// The words for a place's kind in the window's head.
fn kind_words(kind: &str) -> String {
    let key = format!("rp.near.kind.{kind}");
    let words = t(&key);
    if words == key { t("rp.near.kind.place").to_owned() } else { words.to_owned() }
}

/// How near a player is to be dealt with (the mod lists them up to 10 m).
const NEAR_REACH: f32 = 5.0;

/// Whether this player handles handcuffs now: the mod's `cuff_right` (a ranger in their park too);
/// from a mod that does not say, whoever has the police's tablet.
fn cuffs_right(rp: &linkomods::Rp) -> bool {
    match rp.tablet.key("cuff_right") {
        "" => rp.tablet.flag("tablet"),
        right => right == "1",
    }
}

/// Y on an RP server: the window of what can be done with the player nearest. Whether it opened
/// (no one near: said in the corner).
pub(in crate::settings) fn open_near(s: &mut State, now: Instant) -> bool {
    let Some(rp) = linkomods::lobby().and_then(|l| l.rp) else { return false };
    if rp.need_char || rp.downed || s.menu.look.rp.open {
        return false;
    }
    let near: Vec<RpNear> = rp.near.iter().filter(|n| !n.uid.is_empty() && n.dist.is_none_or(|d| d <= NEAR_REACH)).cloned().collect();
    let place = Some(rp.here.clone()).filter(|h| !h[0].is_empty());
    if near.is_empty() && place.is_none() {
        super::hud::push(s, super::hud::Kind::Info, t("rp.near.none").to_owned(), String::new(), now);
        return false;
    }
    let w = &mut s.menu.look.rp;
    w.face = Face::Near;
    w.near = near;
    w.near_at = 0;
    w.place = place;
    w.police = rp.tablet.flag("tablet");
    w.cuffs = cuffs_right(&rp);
    w.reasons = rp.suspects.iter().filter(|x| x.uncuff == "reason").map(|x| x.uid.clone()).collect();
    w.focus = 0;
    w.note = None;
    w.asked = None;
    open(s);
    true
}

/// Enter on an act of «Взаимодействие».
fn press_near(s: &mut State, now: Instant) {
    let w = &mut s.menu.look.rp;
    if w.asked.is_some() {
        return;
    }
    let list = acts(w);
    let Some(&act) = list.get(w.focus) else { return };
    if act == Act::People {
        w.place = None;
        w.focus = 0;
        w.note = None;
        return;
    }
    if act == Act::Next {
        w.near_at = (w.near_at + 1) % w.near.len().max(1);
        w.focus = 0;
        w.note = None;
        return;
    }
    let uid = match (&w.place, act) {
        (Some(p), Act::Use) => p[0].clone(),
        _ => w.near.get(w.near_at).map(|p| p.uid.clone()).unwrap_or_default(),
    };
    // Nothing is typed in this window: the reason is asked for on their case, in Home.
    if act == Act::Uncuff && w.reasons.contains(&uid) {
        w.note = Some(t("rp.near.uncuff.reason").to_owned());
        return;
    }
    let Some((cmd, fields)) = act_order(act, &uid) else { return };
    let keys: Vec<(&str, &str)> = fields.iter().map(|(k, v)| (*k, v.as_str())).collect();
    send(s, cmd, &keys, now);
    let w = &mut s.menu.look.rp;
    if w.asked.is_some() {
        w.note = Some(t("rp.near.sending").to_owned());
    }
}

fn tf(key: &str, args: &[&dyn std::fmt::Display]) -> String {
    larp_core::i18n::format(key, args)
}

/// `2:14`, `12:30`, `1:05:00`.
pub(in crate::settings) fn clock_of(secs: u64) -> String {
    let (h, m, s) = (secs / 3600, secs % 3600 / 60, secs % 60);
    if h > 0 { format!("{h}:{m:02}:{s:02}") } else { format!("{m}:{s:02}") }
}

/// A passport's number as shown: `123 456`.
pub(in crate::settings) fn passport_text(number: &str) -> String {
    if number.chars().count() == 6 && number.chars().all(|c| c.is_ascii_digit()) {
        format!("{}\u{a0}{}", &number[..3], &number[3..])
    } else {
        number.to_owned()
    }
}

/// `1990-05-12` as `12.05.1990`.
pub(in crate::settings) fn born_text(iso: &str) -> String {
    let parts: Vec<&str> = iso.split('-').collect();
    match parts.as_slice() {
        [y, m, d] => format!("{d}.{m}.{y}"),
        _ => iso.to_owned(),
    }
}

/// Whether a name's letters are all Cyrillic (`Some(true)`) or all Latin (`Some(false)`).
fn alphabet(part: &str) -> Option<bool> {
    let cyrillic = |c: char| matches!(c, 'А'..='я' | 'Ё' | 'ё');
    let mut letters = part.chars().filter(|c| !name_sign(*c)).peekable();
    letters.peek()?;
    let letters: Vec<char> = letters.collect();
    if letters.iter().all(|c| cyrillic(*c)) {
        Some(true)
    } else if letters.iter().all(char::is_ascii_alphabetic) {
        Some(false)
    } else {
        None
    }
}

/// Why a part of the name is refused here, the way the server will (`None`: it will do).
pub(in crate::settings) fn name_fault(part: &str) -> Option<&'static str> {
    let n = part.chars().count();
    if n == 0 {
        return Some("rp.create.fault.empty");
    }
    // Letters, with one «-» between two of them.
    let chars: Vec<char> = part.chars().collect();
    let signs_inside = chars.iter().enumerate().all(|(i, c)| !name_sign(*c) || (i > 0 && i + 1 < chars.len() && !name_sign(chars[i - 1]) && !name_sign(chars[i + 1])));
    let signs = chars.iter().filter(|c| name_sign(**c)).count();
    if !chars.iter().all(|c| c.is_alphabetic() || name_sign(*c)) || !signs_inside || signs > 1 {
        return Some("rp.create.fault.letters");
    }
    if alphabet(part).is_none() {
        return Some("rp.create.fault.mixed");
    }
    if !(NAME_LEAST..=NAME_MOST).contains(&(n - signs)) {
        return Some("rp.create.fault.length");
    }
    None
}

/// The date typed (`ДДММГГГГ`) as the server takes it (`ГГГГ-ММ-ДД`), if it is a real date.
pub(in crate::settings) fn born_iso(digits: &str) -> Option<String> {
    if digits.len() != 8 || !digits.bytes().all(|b| b.is_ascii_digit()) {
        return None;
    }
    let (d, m, y): (u32, u32, u32) = (digits[..2].parse().ok()?, digits[2..4].parse().ok()?, digits[4..].parse().ok()?);
    let leap = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0;
    let days = match m {
        1 | 3 | 5 | 7 | 8 | 10 | 12 => 31,
        4 | 6 | 9 | 11 => 30,
        2 if leap => 29,
        2 => 28,
        _ => return None,
    };
    ((1900..=2100).contains(&y) && (1..=days).contains(&d)).then(|| format!("{y:04}-{m:02}-{d:02}"))
}

/// A name part as typed: each part's first letter capital (after «-»), the rest small.
fn name_case(part: &str) -> String {
    let mut out = String::new();
    let mut first = true;
    for c in part.chars() {
        if first {
            out.extend(c.to_uppercase());
        } else {
            out.extend(c.to_lowercase());
        }
        first = c == '-';
    }
    out
}

/// The date as typed so far and the rest of its mask: `("12.05", ".ГГГГ")`.
fn born_mask(digits: &str) -> (String, String) {
    let mask: Vec<char> = t("rp.create.born_mask").chars().filter(|c| *c != '.').collect();
    let mask = if mask.len() == 8 { mask } else { "DDMMYYYY".chars().collect() };
    let (mut typed, mut rest) = (String::new(), String::new());
    for i in 0..8 {
        let out = if i < digits.len() { &mut typed } else { &mut rest };
        if i == 2 || i == 4 {
            out.push('.');
        }
        out.push(digits.chars().nth(i).unwrap_or(mask[i]));
    }
    (typed, rest)
}

/// What is wrong with each field of «Новый персонаж» (first name, last name, date, sex).
fn faults(w: &Win) -> [Option<String>; 4] {
    let first = name_fault(&w.first).map(|k| t(k).to_owned());
    let mut last = name_fault(&w.last).map(|k| t(k).to_owned());
    if first.is_none() && last.is_none() && alphabet(&w.first) != alphabet(&w.last) {
        last = Some(t("rp.create.fault.same").to_owned());
    }
    let born = born_iso(&w.born).is_none().then(|| t("rp.create.fault.born").to_owned());
    let sex = w.female.is_none().then(|| t("rp.create.fault.sex").to_owned());
    [first, last, born, sex]
}

/// A refusal of the server's (or the mod's) in the player's words.
pub(in crate::settings) fn refusal(code: &str) -> String {
    let known = [
        "bad_name",
        "name_taken",
        "bad_age",
        "bad_born",
        "bad_sex",
        "slots_full",
        "has_char",
        "not_enough",
        "too_far",
        "no_passport",
        "self",
        "daily_limit",
        "bad_amount",
        "declined",
        "offer_gone",
        "not_downed",
        "too_soon",
        "in_jail",
        "rate_limited",
        "busy",
        "not_connected",
        "not_rp",
        "timeout",
        "downed",
        "expired",
        "cancelled",
        "no_player",
        "no_account",
        "bad_target",
        "day_limit",
        "not_alive",
        // LinkoArts: jobs and papers (server-core, 15 Dec 2026).
        "no_position",
        "on_job",
        "hour_cap",
        "no_job",
        "have_license",
        "bad_kind",
        "no_fine",
        "paid",
        "no_license",
        "unpaid_fines",
        // LinkoArts: taxi, factions, homes, phone (server-core, 15 Dec 2026).
        "called",
        "not_on_duty",
        "taken",
        "no_ride",
        "no_faction",
        "not_leader",
        "bad_rank",
        "refused",
        "not_police",
        "bad_fine",
        "cuffed",
        "not_medic",
        "have_home",
        "too_long",
        "bad_home",
        "no_number",
        "bad_text",
        // LinkoArts: property, garage, places (15 Dec 2026).
        "sold",
        "owned",
        "not_owner",
        "too_many",
        "tax_due",
        "bad_days",
        "no_property",
        "no_vehicle",
        "vehicle_out",
        "in_garage",
        "impounded",
        "no_room",
        "no_place",
        "in_vehicle",
        // LinkoArts: elections, tests, applications, arrests (15 Dec 2026).
        "no_election",
        "not_nominating",
        "not_voting",
        "nominated",
        "voted",
        "no_candidate",
        "self_vote",
        "not_mayor",
        "bad_tax",
        "no_exam",
        "exam_running",
        "bad_answer",
        "not_here",
        "applied",
        "in_faction",
        "no_application",
        "not_lawyer",
        "no_call",
        "not_held",
        "no_bail",
        "no_charges",
        "bad_charge",
        "not_suspect",
        "lawyer_asked",
        "bad_model",
        "too_fast",
        // LinkoArts: civil jobs (rp-civil-jobs, 15 Dec 2026).
        "on_foot",
        "auto",
        "hold",
        "low_level",
        "under_way",
        "empty",
        "waiting",
        "no_contract",
        "no_route",
        "no_kind",
        "broken",
        "bad_tariff",
        "bad_stars",
        "bad_tip",
        // LinkoArts: businesses, the inventory, supplies, robberies (15 Dec 2026).
        "no_business",
        "not_staff",
        "closed",
        "bad_good",
        "bad_qty",
        "bad_price",
        "orders_open",
        "too_many_orders",
        "loan_max",
        "no_loan",
        "max_level",
        "not_near",
        "staff_full",
        "has_job",
        "already_staff",
        "bad_role",
        "bad_wage",
        "no_shift",
        "no_item",
        "have",
        "vehicle_in",
        "in_vehicle_only",
        "no_order",
        "no_police",
        "cooldown",
        "rob_wait",
        "own",
        "on_duty",
        "robbing",
        // LinkoArts: the application's interview (15 Dec 2026).
        "bad_time",
        "bad_passport",
        "bad_plate",
        "low_rank",
        "no_bolo",
        "no_kit",
        "no_radio",
        "no_raid",
        "no_warrant",
        "not_yours",
        "raid_running",
        // LinkoArts: complaints about employees, internal affairs (15 Dec 2026).
        "not_employee",
        "self_complaint",
        "already",
        "bad_time",
        "no_complaint",
        "not_ia",
        "not_taken",
        "decided",
        "need_admin",
        "bad_verdict",
        "not_party",
        "no_appeal",
        "appeal_late",
        "in_court",
        // LinkoArts: the police's departments (15 Dec 2026).
        "off_duty",
        "car_out",
        "no_car_out",
        "no_car",
        "wrong_place",
        "no_division",
        "other_dept",
        "bad_dept",
        "no_officers",
        "no_case",
        "not_your_case",
        "wrong_station",
        "out_of_zone",
        // LinkoArts: the RP state: offices, laws, the treasury, the court, documents (15 Dec 2026).
        "not_city",
        "not_official",
        "not_judge",
        "not_prosecutor",
        "conflict",
        "office_full",
        "no_office",
        "bad_office",
        "bad_rate",
        "budget_empty",
        "budget_limit",
        "not_staff",
        "benefit_old",
        "benefit_rich",
        "benefit_employed",
        "benefit_wait",
        "benefit_done",
        "no_law",
        "bad_law",
        "law_wait",
        "no_bill",
        "not_council",
        "no_case",
        "not_party",
        "case_state",
        "case_taken",
        "no_appeal",
        "appealed",
        "bad_verdict",
        "bad_term",
        "not_jailed",
        "no_request",
        "by_application",
        "too_young",
        "gun_record",
        "no_doc",
        "doc_pending",
        "doc_wait",
        "doc_limit",
        "bad_request",
        // LinkoArts: the hotels and the shacks (RP start, 19 Dec 2026).
        "no_rooms",
        "no_lock",
        "fresh_lock",
        "cameras",
        "not_yet",
        "police_called",
        "frozen",
    ];
    if known.contains(&code) {
        t(&format!("rp.refused.{code}")).to_owned()
    } else {
        tf("rp.refused.other", &[&code])
    }
}

/// A refusal of the order `cmd`: the codes the mechanic's and the rating's orders share with the
/// taxi's and the garage's (`called`, `taken`, `busy`, `no_vehicle`, …) in their own words.
pub(in crate::settings) fn refusal_of(cmd: &str, code: &str) -> String {
    let own = match (cmd, code) {
        ("rp_mech_call", "called") => "rp.refused.mech_called",
        ("rp_mech_call", "on_job") => "rp.refused.mech_self",
        ("rp_mech_call", "no_vehicle") => "rp.refused.mech_no_vehicle",
        ("rp_mech_accept" | "rp_mech_cancel", "not_on_duty") => "rp.refused.mech_not_on_duty",
        ("rp_mech_accept", "taken") => "rp.refused.mech_taken",
        ("rp_mech_accept", "busy") => "rp.refused.mech_busy",
        ("rp_taxi_accept", "busy") => "rp.refused.taxi_busy",
        ("rp_job_vehicle", "no_vehicle") => "rp.refused.job_no_vehicle",
        ("rp_job_rate", "no_ride") => "rp.refused.rate_late",
        // An interview's time is `bad_time` too.
        (c, "bad_time") if c.starts_with("rp_complaint") => "rp.refused.complaint_bad_time",
        // The department's: a call another officer took, the parking far, a division's test.
        ("rp_dept_call_take", "taken") => "rp.refused.mech_taken",
        ("rp_dept_car_take", "too_far") => "rp.refused.dept_too_far",
        ("rp_division_set", "no_license") => "rp.refused.division_license",
        // The state's: a bonus to one not in the city's service (not a business's staff), a party to a
        // court case (not to a complaint).
        ("rp_gov_bonus", "not_staff") => "rp.refused.gov_not_staff",
        (c, "not_party") if c.starts_with("rp_court") || c.starts_with("rp_case_") => "rp.refused.court_not_party",
        _ => return refusal_for(cmd, code),
    };
    t(own).to_owned()
}

/// The codes the businesses' orders share with older ones but mean otherwise by: `too_far` is
/// from the sign (not from a player), `no_room` is a full store or inventory (not a car's place),
/// `taken` is a supply (not a taxi call), `empty` is a till with nothing to rob (not a job's load
/// with nothing to hand in).
const BUSINESS_CODES: [&str; 4] = ["too_far", "no_room", "taken", "empty"];

/// A refusal of the order `cmd` in the player's words: [`refusal`], but one of [`BUSINESS_CODES`]
/// to a business's order (`rp_biz*`, `rp_goods_buy`, `rp_item_use`, `rp_supply_*`) says what it
/// means there.
pub(in crate::settings) fn refusal_for(cmd: &str, code: &str) -> String {
    let business = ["rp_biz", "rp_goods_", "rp_item_", "rp_supply_"].iter().any(|p| cmd.starts_with(p));
    if business && BUSINESS_CODES.contains(&code) { t(&format!("rp.refused.biz.{code}")).to_owned() } else { refusal(code) }
}

/// What the server answered to `asked`: `Some(Ok(()))`, `Some(Err(why))`, or `None` while it
/// waits. The mod's own refusal is `command=<id>:error:<why>`, the server's `[rp] answer`.
pub(super) fn answer_of(lobby: &Lobby, id: u64, cmd: &str) -> Option<Result<(), String>> {
    let prefix = format!("{id}:");
    if let Some(why) = lobby.command.strip_prefix(&prefix).and_then(|r| r.strip_prefix("error:")) {
        return Some(Err(refusal_of(cmd, why)));
    }
    let rp = lobby.rp.as_ref()?;
    let rest = rp.answer.strip_prefix(&prefix)?;
    let rest = rest.strip_prefix(&format!("{cmd}:")).unwrap_or(rest);
    if rest == "ok" {
        return Some(Ok(()));
    }
    let code = rest.strip_prefix("error:").unwrap_or(rest);
    Some(Err(if rp.answer_text.is_empty() { refusal_of(cmd, code) } else { rp.answer_text.clone() }))
}

/// Looks at the status file (about once a second): the answer waited for, the knock-out, an
/// offer, the jail, and whether the window is to open.
pub(in crate::settings) fn poll(s: &mut State, lobby: Option<&Lobby>, now: Instant) {
    // Not `connected` only: the character is made before the lobby.
    let Some(rp) = lobby.and_then(|l| l.rp.clone()) else {
        let w = &mut s.menu.look.rp;
        w.due = false;
        w.jail = None;
        w.left = None;
        if w.open {
            w.open = false;
            w.shut_self = true;
        }
        band(s, now);
        return;
    };
    let lobby = lobby.unwrap_or_else(|| unreachable!());
    let in_world = lobby.in_world.unwrap_or(true);
    // The greeting waits for «Далее» only once in the lobby: before it (no character, the server
    // lets no one in) the greeting cannot show, so «Новый персонаж» does not wait for it.
    let greeting = lobby.state == "connected" && lobby.account.as_ref().is_some_and(|a| a.welcome);
    let menu_open = crate::settings::menu_open();
    let chat_open = s.menu.look.hud.chat_open;
    let w = &mut s.menu.look.rp;
    // «Взаимодействие» open: the players in it as the status file has them now (one raised is no
    // longer «без сознания»; the run of 19.12 kept the word from the moment Y was pressed).
    if w.face == Face::Near {
        for p in &mut w.near {
            if let Some(now_p) = rp.near.iter().find(|n| n.uid == p.uid) {
                if p.down != now_p.down || p.dist != now_p.dist {
                    p.down = now_p.down;
                    p.dist = now_p.dist;
                    w.dirty = true;
                }
            }
        }
    }
    // The order waiting.
    if let Some((id, cmd, since)) = w.asked {
        let got = answer_of(lobby, id, cmd).or_else(|| {
            // Made though the answer was missed: the passport is there.
            (cmd == "rp_char_create" && rp.has_char()).then_some(Ok(()))
        });
        match got {
            Some(Ok(())) => {
                w.asked = None;
                w.note = match w.face {
                    Face::Near | Face::Shack => Some(t("rp.near.done").to_owned()),
                    Face::Guide => Some(t("rp.guide.rented").to_owned()),
                    _ => None,
                };
                // Raised: up at once, before the status file says so.
                if cmd == "rp_revive"
                    && let Some(p) = w.near.get_mut(w.near_at)
                {
                    p.down = Some(false);
                }
                // A place's page (a bank, the jobs) opens in Home: this window makes way.
                if cmd == "rp_place_use" && w.face == Face::Near {
                    w.open = false;
                    w.place = None;
                    w.near.clear();
                    w.shut_self = true;
                }
                if cmd == "rp_char_create" {
                    w.face = Face::Created;
                    w.focus = 0;
                }
                w.dirty = true;
            }
            Some(Err(why)) => {
                w.asked = None;
                w.note = Some(why);
                w.dirty = true;
            }
            None if now.saturating_duration_since(since) >= answer_wait(cmd) => {
                w.asked = None;
                w.note = Some(refusal("timeout"));
                w.dirty = true;
            }
            None => {}
        }
    }
    if w.face == Face::Created && w.passport != rp.passport {
        w.passport = rp.passport.clone();
        w.dirty = true;
    }
    // The knock-out.
    if rp.downed {
        let fresh = w.left.is_none();
        if fresh {
            w.life_end = Some(rp.life_end.clone());
            w.result = None;
        }
        let was = (w.medic_called, w.can_hospital);
        w.left = Some((rp.life_left_s, now));
        w.medic_called = rp.medic_called;
        w.can_hospital = rp.can_hospital;
        w.prices = (rp.medic_price.unwrap_or(MEDIC_PRICE), rp.hospital_price.unwrap_or(HOSPITAL_PRICE));
        if was != (w.medic_called, w.can_hospital) {
            w.dirty = true;
        }
        let (aid, carried) = (rp.ems.key("aid_text"), rp.carried != 0);
        if w.aid != aid || w.carried != carried {
            w.aid = aid.to_owned();
            w.carried = carried;
            w.dirty = true;
        }
        // What a press came to makes way for the server's line, where there is one.
        match (&w.note, &w.noted) {
            (Some(note), Some((seen, since))) if note == seen => {
                if !w.aid.is_empty() && now.saturating_duration_since(*since) >= NOTE_FOR {
                    w.note = None;
                    w.noted = None;
                    w.dirty = true;
                }
            }
            (note, _) => w.noted = note.clone().map(|n| (n, now)),
        }
        if !(w.open && w.face == Face::Downed) {
            w.face = Face::Downed;
            w.focus = usize::from(w.can_hospital);
            w.note = None;
            w.dirty = true;
            if w.open {
                // Over «Новый персонаж» or an offer: the knock-out comes first.
            } else if !chat_open {
                w.due = true;
            }
        }
    } else if w.left.take().is_some() {
        w.aid.clear();
        w.carried = false;
        w.noted = None;
        // Up again: what came of it.
        let (title, text) = life_result(&rp, w.life_end.as_deref());
        w.result = Some((title, text, now));
        w.face = Face::Result;
        w.focus = 0;
        w.dirty = true;
        if !w.open && !chat_open {
            w.due = true;
        }
    }
    if w.face == Face::Result
        && let Some((_, _, since)) = &w.result
        && now.saturating_duration_since(*since) >= RESULT_FOR
    {
        w.result = None;
        if w.open {
            w.open = false;
            w.shut_self = true;
        }
    }
    // An offer of cash: one at a time; one taken back (or gone) is not asked any more.
    if let Some(o) = &w.offer
        && !rp.offers.iter().any(|x| x.id == o.id)
    {
        w.offer = None;
        if w.open && w.face == Face::Offer {
            w.open = false;
            w.shut_self = true;
        }
    }
    if !w.open && !rp.downed && w.face != Face::Result {
        if w.offer.is_none()
            && let Some(o) = rp.offers.iter().find(|o| !w.answered.contains(&o.id))
        {
            w.offer = Some(o.clone());
            w.face = Face::Offer;
            w.focus = 1;
        }
        if w.face == Face::Offer && w.offer.is_some() && !menu_open && !chat_open && in_world {
            w.due = true;
        }
    }
    // The start: a character to pick, the editor, where to arrive (before «Новый персонаж»).
    let st = &rp.start;
    let start_face = if st.slot_need {
        Some(Face::Slots)
    } else if !st.step.is_empty() {
        Some(Face::Editor)
    } else if st.spawn_need {
        Some(Face::Story)
    } else {
        None
    };
    if let Some(f) = start_face {
        if w.start != *st {
            w.start = st.clone();
            w.dirty = true;
        }
        if w.step_seen != st.step {
            w.step_seen = st.step.clone();
            w.tat_on = st.tattoo.clone();
            w.wear = st.clothes.clone();
            w.focus = 0;
            w.note = None;
            w.dirty = true;
        }
        if w.face != f && (!w.open || starting(w.face)) {
            w.face = f;
            w.focus = 0;
            w.note = None;
            w.dirty = true;
        }
        if !st.refused.is_empty() && w.note.as_deref() != Some(st.refused.as_str()) && w.asked.is_none() {
            w.note = Some(st.refused.clone());
            w.dirty = true;
        }
        if !rp.downed && !greeting && !menu_open && !chat_open && !w.open {
            w.due = true;
        }
    } else if starting(w.face) && w.open {
        w.open = false;
        w.shut_self = true;
    }
    // A character to make.
    let again = w.shut_at.is_none_or(|at| now.saturating_duration_since(at) >= AGAIN_AFTER);
    if start_face.is_none() && rp.need_char && !rp.downed && in_world && !greeting && !menu_open && !chat_open && !w.open && again && w.offer.is_none() {
        if !matches!(w.face, Face::Create) {
            w.face = Face::Create;
            w.focus = FIRST;
            w.note = None;
        }
        w.due = true;
    }
    stay(w, &rp, start_face.is_none() && !rp.need_char && !rp.downed && in_world && !menu_open && !chat_open);
    // The jail, and a raising.
    w.jail = (rp.jail_left_s > 0).then(|| (rp.jail_left_s, now, rp.jail_kind.clone(), rp.jail_reason.clone()));
    // Done (0 s) it is not said; once up, one is still the one raised until the status says no more.
    w.reviving = rp.reviving.as_ref().filter(|r| r.left_s > 0).map(|r| {
        let me = rp.downed || r.name == rp.name();
        (r.left_s, now, me, if me { r.by_name.clone() } else { r.name.clone() })
    });
    // The offer's seconds, as they go.
    let shown_id = w.offer.as_ref().map(|o| o.id.clone());
    if let (Some(shown), Some(o)) = (w.offer.as_mut(), rp.offers.iter().find(|o| Some(&o.id) == shown_id.as_ref()))
        && shown.left_s != o.left_s
    {
        shown.left_s = o.left_s;
        w.dirty = true;
    }
    band(s, now);
}

/// What of the guide or a shack's page tells one sending from the next: the mod's count where it
/// keeps one, else all it says (the guide's distances change from one asking to the next).
fn seen_key<T: std::fmt::Debug>(seq: Option<u64>, what: Option<&T>) -> Option<String> {
    what.map(|x| seq.map_or_else(|| format!("{x:?}"), |n| format!("#{n}")))
}

/// The guide and the shacks: a page the server sent again opens (`free`: nothing else is in the
/// way), the one shown follows the status file, and the alarm asks for the police while one's own
/// shack is being broken into.
fn stay(w: &mut Win, rp: &Rp, free: bool) {
    let st = &rp.stay;
    if w.stay != *st {
        w.stay = st.clone();
        if w.open && matches!(w.face, Face::Guide | Face::Shack) {
            w.dirty = true;
        }
    }
    let guide = seen_key(st.guide_seq, st.guide.as_ref());
    if guide.is_some() && guide != w.guide_seen {
        w.stay_due = Some(Face::Guide);
    }
    w.guide_seen = guide;
    let shack = seen_key(st.shack_seq, st.shack.as_ref());
    if shack.is_some() && shack != w.shack_seen {
        w.stay_due = Some(Face::Shack);
    }
    w.shack_seen = shack;
    // A page gone from the status file: its window goes too.
    let gone = (w.face == Face::Guide && st.guide.is_none()) || (w.face == Face::Shack && st.shack.is_none());
    if gone && w.open {
        w.open = false;
        w.shut_self = true;
    }
    if let Some(f) = w.stay_due
        && free
        && (!w.open || matches!(w.face, Face::Guide | Face::Shack))
    {
        w.stay_due = None;
        w.face = f;
        w.focus = 0;
        w.note = None;
        w.dirty = true;
        if !w.open {
            w.due = true;
        }
    }
    // The alarm: once a break-in, while it lasts.
    if st.alarm.is_empty() {
        w.alarm_done.clear();
        w.alarm_left = None;
        if w.open && w.face == Face::Alarm {
            w.open = false;
            w.shut_self = true;
        }
        return;
    }
    if w.alarm_left != st.alarm_left_s {
        w.alarm_left = st.alarm_left_s;
        if w.open && w.face == Face::Alarm {
            w.dirty = true;
        }
    }
    if w.alarm_done != st.alarm && !w.open && free && w.face != Face::Result {
        w.face = Face::Alarm;
        w.focus = 1;
        w.note = None;
        w.due = true;
    }
}

/// What came of a knock-out, by `life_end` (`<n>:<how>:<paid>`) if it changed since it began.
fn life_result(rp: &Rp, began: Option<&str>) -> (String, String) {
    let changed = began != Some(rp.life_end.as_str()) && !rp.life_end.is_empty();
    let mut parts = rp.life_end.splitn(3, ':').skip(1);
    let (how, paid) = (parts.next().unwrap_or(""), parts.next().and_then(|p| p.parse::<i64>().ok()));
    if !changed {
        return (t("rp.result.up").to_owned(), String::new());
    }
    let title = t(match how {
        "medic" => "rp.result.medic",
        "hospital" => "rp.result.hospital",
        _ => "rp.result.up",
    })
    .to_owned();
    let text = match paid {
        Some(0) => t("rp.result.free").to_owned(),
        Some(n) => tf("rp.result.paid", &[&super::player::grouped(n)]),
        None => String::new(),
    };
    (title, text)
}

/// The seconds left of the knock-out now.
fn left_now(w: &Win, now: Instant) -> u64 {
    w.left.map_or(0, |(secs, at)| secs.saturating_sub(now.saturating_duration_since(at).as_secs()))
}

/// Between two looks at the status file: the knock-out's timer and the jail's band as the seconds
/// go. Whether the window is to be shown again.
pub(in crate::settings) fn tick(s: &mut State, now: Instant) -> bool {
    band(s, now);
    let w = &mut s.menu.look.rp;
    if w.open && w.face == Face::Downed {
        let left = left_now(w, now);
        if left != w.shown_left {
            w.shown_left = left;
            return true;
        }
    }
    if w.open && w.face == Face::Result && w.result.as_ref().is_some_and(|(_, _, since)| now.saturating_duration_since(*since) >= RESULT_FOR) {
        w.result = None;
        w.open = false;
        w.shut_self = true;
        return false;
    }
    std::mem::take(&mut w.dirty) && w.open
}

/// A place's act («Взаимодействие») answered with a page of Home's (a bank's, a dealer's): the
/// window that asked for it makes way, so the page is not lost behind it. Whether it did.
pub(in crate::settings) fn made_way(s: &mut State) -> bool {
    let w = &mut s.menu.look.rp;
    if !(w.open && w.face == Face::Near && w.asked.is_some_and(|(_, cmd, _)| cmd == "rp_place_use")) {
        return false;
    }
    w.open = false;
    w.asked = None;
    w.place = None;
    w.near.clear();
    true
}

/// Whether «Без сознания» (or its strip) says the server's line now: the mod's own is not drawn.
pub(in crate::settings) fn says_aid(s: &State) -> bool {
    let w = &s.menu.look.rp;
    w.open && w.face == Face::Downed && !w.aid.is_empty()
}

/// The jail's band at the top, painted again when what it says changes.
fn band(s: &mut State, now: Instant) {
    let w = &mut s.menu.look.rp;
    let left_of = |secs: u64, at: Instant| secs.saturating_sub(now.saturating_duration_since(at).as_secs());
    // A raising first (it lasts seconds), then the jail. Raised with «Без сознания» open: said there.
    let in_window = w.open && w.face == Face::Downed;
    let reviving = w.reviving.as_ref().filter(|r| !(r.2 && in_window) && left_of(r.0, r.1) > 0);
    let raising = reviving.map(|(secs, at, me, other)| {
        let left = left_of(*secs, *at);
        (tf(if *me { "rp.reviving.me" } else { "rp.reviving.other" }, &[other, &left]), String::new())
    });
    let want = raising.or_else(|| {
        w.jail.as_ref().map(|(secs, at, kind, reason)| {
            let title = tf(if kind == "police" { "rp.jail.police" } else { "rp.jail.admin" }, &[&clock_of(left_of(*secs, *at))]);
            (title, reason.clone())
        })
    });
    let raising = reviving.is_some();
    let key = want.as_ref().map_or(String::new(), |(a, b)| format!("{a}|{b}"));
    if key == w.band {
        return;
    }
    w.band = key;
    let text = text_size(s).2;
    match want {
        Some((title, reason)) => larp_gpu::overlay::show_painted_top_middle(Arc::new(move |_w, h| paint_band(&title, &reason, raising, text, h))),
        None => larp_gpu::overlay::hide_top_middle(),
    }
}

/// Opens the window as `poll` asked (the menu's own state is the caller's).
pub(in crate::settings) fn open(s: &mut State) {
    let w = &mut s.menu.look.rp;
    w.due = false;
    w.open = true;
    w.dirty = false;
    if w.face == Face::Create && w.asked.is_none() {
        w.checked = false;
    }
}

/// Esc, or a click beside: «Новый персонаж» shuts (it comes back in a minute), an offer is
/// left for later, the result goes; the knock-out stays.
fn shut(s: &mut State, now: Instant) {
    let w = &mut s.menu.look.rp;
    match w.face {
        Face::Downed => return,
        Face::Create => w.shut_at = Some(now),
        Face::Created => {}
        Face::Result => w.result = None,
        Face::Offer => {
            if let Some(o) = w.offer.take() {
                w.answered.push(o.id);
            }
        }
        Face::Near => {
            w.near.clear();
            w.place = None;
            w.asked = None;
        }
        Face::Guide | Face::Shack => w.asked = None,
        // Not now: the alarm is not asked again for this break-in.
        Face::Alarm => w.alarm_done = w.stay.alarm.clone(),
        // The start is picked, not shut; Esc in the editor goes a step back.
        Face::Slots | Face::Story => return,
        Face::Editor => {
            editor_back(s, now);
            return;
        }
    }
    w.open = false;
}

/// How many places the keyboard goes through on the face shown.
fn places(w: &Win) -> usize {
    match w.face {
        Face::Create => GO + 1,
        Face::Created | Face::Result => 1,
        Face::Downed | Face::Offer => 2,
        Face::Near => acts(w).len().max(1),
        Face::Slots => w.start.slots.len().max(1),
        Face::Story => w.start.spawns.len().max(1),
        Face::Editor => editor_places(w),
        Face::Guide => w.stay.guide.as_ref().map_or(0, |g| g.hotels.len()).max(1),
        Face::Shack => shack_acts(w).len().max(1),
        Face::Alarm => 2,
    }
}

/// The window's keys, newly down (`shift`: a Shift key held). Whether the picture changed. The
/// window shut itself when `open` is false after.
pub(in crate::settings) fn keys(s: &mut State, fresh: &[u8], shift: bool) -> bool {
    keys_with(s, fresh, shift, super::hud::typed_char, Instant::now())
}

fn keys_with(s: &mut State, fresh: &[u8], shift: bool, typed: fn(u8, bool) -> Option<char>, now: Instant) -> bool {
    // The strip has nothing to press.
    if s.menu.look.rp.face == Face::Downed && s.menu.look.rp.carried {
        return false;
    }
    let mut changed = false;
    for &vk in fresh {
        let w = &mut s.menu.look.rp;
        let n = places(w);
        match vk {
            0x1B => {
                shut(s, now);
                return true;
            }
            // «Взаимодействие»: Y shuts it as it opened it; a digit does the act of its number.
            0x59 if w.face == Face::Near => {
                shut(s, now);
                return true;
            }
            0x31..=0x39 | 0x61..=0x69 if w.face == Face::Near => {
                let i = usize::from(if vk >= 0x61 { vk - 0x61 } else { vk - 0x31 });
                if i < n {
                    w.focus = i;
                    press(s, now);
                }
            }
            0x09 if shift => w.focus = (w.focus + n - 1) % n,
            0x09 | 0x28 => w.focus = (w.focus + 1) % n,
            0x26 => w.focus = (w.focus + n - 1) % n,
            0x25 | 0x27 if w.face == Face::Create && w.focus == SEX => w.female = Some(vk == 0x27),
            0x25 | 0x27 if w.face != Face::Create && w.face != Face::Near => w.focus = if vk == 0x25 { 0 } else { n - 1 },
            0x20 if w.face == Face::Create && w.focus == SEX => w.female = Some(!w.female.unwrap_or(true)),
            0x0D => {
                press(s, now);
            }
            0x08 if w.face == Face::Create || (w.face == Face::Editor && step_of(w) == "save") => match w.focus {
                FIRST => drop(w.first.pop()),
                LAST => drop(w.last.pop()),
                BORN => drop(w.born.pop()),
                _ => {}
            },
            _ if (w.face == Face::Create || (w.face == Face::Editor && step_of(w) == "save" && w.focus < SEX)) && w.asked.is_none() => match w.focus {
                FIRST | LAST => {
                    let Some(c) = typed(vk, shift).filter(|c| c.is_alphabetic() || name_sign(*c)) else { continue };
                    let field = if w.focus == FIRST { &mut w.first } else { &mut w.last };
                    // Sixteen letters and the hyphen.
                    if field.chars().count() < NAME_MOST + 1 {
                        field.push(c);
                        *field = name_case(field);
                    }
                }
                BORN => {
                    let digit = match vk {
                        0x30..=0x39 => Some(vk - 0x30),
                        0x60..=0x69 => Some(vk - 0x60),
                        _ => None,
                    };
                    let Some(d) = digit else { continue };
                    if w.born.len() < 8 {
                        w.born.push((b'0' + d) as char);
                        // The date done: on to the sex (the editor's save: to «Сохранить»).
                        if w.born.len() == 8 {
                            w.focus = SEX;
                        }
                    }
                }
                SEX => match typed(vk, false) {
                    Some('м' | 'm') => w.female = Some(false),
                    Some('ж' | 'f' | 'w') => w.female = Some(true),
                    _ => continue,
                },
                _ => continue,
            },
            _ => continue,
        }
        changed = true;
        if !s.menu.look.rp.open {
            break;
        }
    }
    changed
}

/// Enter on the place picked.
fn press(s: &mut State, now: Instant) {
    let w = &mut s.menu.look.rp;
    match w.face {
        Face::Create => {
            if w.focus < GO {
                w.focus += 1;
                return;
            }
            submit(s, now);
        }
        Face::Created => {
            match welcome::start_editor() {
                Ok(()) => s.menu.look.rp.open = false,
                Err(e) => s.menu.look.rp.note = Some(e),
            }
        }
        Face::Result => {
            w.result = None;
            w.open = false;
        }
        Face::Downed => {
            if w.focus == 0 {
                if w.medic_called {
                    w.note = Some(t("rp.downed.medic_waiting").to_owned());
                    return;
                }
                send(s, "rp_medic", &[], now);
                let w = &mut s.menu.look.rp;
                if w.asked.is_some() {
                    w.medic_called = true;
                    w.note = Some(t("rp.downed.medic_sent").to_owned());
                }
            } else {
                let left = left_now(w, now);
                if !w.can_hospital && left > 0 {
                    w.note = Some(tf("rp.downed.hospital_wait", &[&clock_of(left)]));
                    return;
                }
                send(s, "rp_hospital", &[], now);
                let w = &mut s.menu.look.rp;
                if w.asked.is_some() {
                    w.note = Some(t("rp.downed.hospital_going").to_owned());
                }
            }
        }
        Face::Near => press_near(s, now),
        Face::Slots | Face::Story | Face::Editor => press_start(s, now),
        Face::Guide | Face::Shack => press_stay(s, now),
        Face::Alarm => {
            w.alarm_done = w.stay.alarm.clone();
            if w.focus == 0 {
                w.open = false;
                return;
            }
            let id = w.stay.alarm.clone();
            send(s, "rp_shack", &[("do", "alarm_call"), ("id", &id)], now);
            let w = &mut s.menu.look.rp;
            if w.asked.is_some() {
                w.note = Some(t("rp.alarm.calling").to_owned());
            }
        }
        Face::Offer => {
            let Some(o) = w.offer.take() else {
                w.open = false;
                return;
            };
            let yes = w.focus == 1;
            w.answered.push(o.id.clone());
            w.open = false;
            // `offer=`: the order's own `id=` is its number (world-sync 3fcb33a).
            if let Err(e) = linkomods::multi_command("rp_offer_answer", &[("offer", &o.id), ("yes", if yes { "1" } else { "0" })]) {
                super::hud::push(s, super::hud::Kind::Bad, t("hud.failed").to_owned(), e, now);
            }
        }
    }
}

/// An order to the mod, its answer then waited for; the mod not reached is said at once.
fn send(s: &mut State, cmd: &'static str, keys: &[(&str, &str)], now: Instant) {
    let w = &mut s.menu.look.rp;
    match linkomods::multi_command(cmd, keys) {
        Ok(id) => {
            w.asked = Some((id, cmd, now));
            w.note = None;
        }
        Err(e) => w.note = Some(e),
    }
}

/// «Далее» on «Новый персонаж»: checked here first, then `rp_char_create`.
fn submit(s: &mut State, now: Instant) {
    let w = &mut s.menu.look.rp;
    if w.asked.is_some() {
        return;
    }
    w.checked = true;
    let faults = faults(w);
    if let Some(at) = faults.iter().position(Option::is_some) {
        w.focus = at;
        w.note = None;
        return;
    }
    let (first, last) = (w.first.clone(), w.last.clone());
    let born = born_iso(&w.born).unwrap_or_default();
    let sex = if w.female == Some(true) { "f" } else { "m" };
    send(s, "rp_char_create", &[("first_name", &first), ("last_name", &last), ("born", &born), ("sex", sex)], now);
    let w = &mut s.menu.look.rp;
    if w.asked.is_some() {
        w.note = Some(t("rp.create.sending").to_owned());
    }
}

/// Where a thing of the last picture is, for the mouse.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Spot {
    Place(usize),
    Sex(bool),
}

static HITS: Mutex<Vec<([f32; 4], Spot)>> = Mutex::new(Vec::new());

/// The mouse over the window. Whether the picture changed.
pub(in crate::settings) fn mouse(s: &mut State, ev: MouseEvent) -> bool {
    let at = |x: f32, y: f32| HITS.lock().ok().and_then(|h| h.iter().rev().find(|(r, _)| x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]).map(|(_, i)| *i));
    let now = Instant::now();
    match ev {
        MouseEvent::Back => {
            shut(s, now);
            true
        }
        MouseEvent::Wheel(_) => false,
        MouseEvent::Move { x, y } => match at(x, y) {
            Some(Spot::Place(i)) if i != s.menu.look.rp.focus && is_button(&s.menu.look.rp, i) => {
                s.menu.look.rp.focus = i;
                true
            }
            _ => false,
        },
        MouseEvent::Click { x, y } => match at(x, y) {
            Some(Spot::Place(i)) => {
                s.menu.look.rp.focus = i;
                if is_button(&s.menu.look.rp, i) {
                    press(s, now);
                }
                true
            }
            Some(Spot::Sex(female)) => {
                let w = &mut s.menu.look.rp;
                w.female = Some(female);
                w.focus = SEX;
                true
            }
            None => false,
        },
    }
}

/// Whether place `i` of the face shown is a button (not a field to type in).
fn is_button(w: &Win, i: usize) -> bool {
    w.face != Face::Create || i == GO
}

/// What the picture shows.
#[derive(Clone)]
struct RView {
    face: Face,
    focus: usize,
    first: String,
    last: String,
    born: String,
    female: Option<bool>,
    faults: [Option<String>; 4],
    waiting: bool,
    note: Option<String>,
    passport: String,
    name: String,
    born_iso: String,
    left: u64,
    medic_called: bool,
    can_hospital: bool,
    prices: (i64, i64),
    result: (String, String),
    offer: Option<RpOffer>,
    /// Knocked out and being raised: «Вас поднимает Анна Смирнова: 7 с».
    raised_by: Option<String>,
    /// The server's line to the one knocked out, and whether they are taken somewhere (the strip).
    aid: String,
    carried: bool,
    text: f32,
    /// LinkoArts RP's style of the window, as the server says.
    style: super::brand::Style,
    /// «Взаимодействие»: the head's icon, the player's or place's name, the line under it (how far
    /// and whether lying, or what the place is), the acts (icon, words).
    near_icon: &'static str,
    near_title: String,
    /// The start's faces: the title, the editor's step (0-4), the cards (icon, title, where, text,
    /// tag; picked with Enter), the rows (label, value, picked: a box ticked or not), «Далее».
    start: StartView,
    near_sub: String,
    acts: Vec<(&'static str, String)>,
    /// The alarm: the shack broken into, the seconds left of it.
    alarm: (String, Option<u64>),
}

fn view(s: &State, rp: Option<&Rp>, now: Instant) -> RView {
    let w = &s.menu.look.rp;
    let faults = if w.checked { faults(w) } else { [None, None, None, None] };
    RView {
        face: w.face,
        focus: w.focus.min(places(w) - 1),
        first: w.first.clone(),
        last: w.last.clone(),
        born: w.born.clone(),
        female: w.female.or_else(|| match rp.map(|r| r.sex.as_str()) {
            Some("f") => Some(true),
            Some("m") => Some(false),
            _ => None,
        }),
        faults,
        waiting: w.asked.is_some(),
        note: w.note.clone(),
        passport: rp.map_or_else(|| w.passport.clone(), |r| if r.passport.is_empty() { w.passport.clone() } else { r.passport.clone() }),
        name: rp.map(Rp::name).filter(|n| !n.is_empty()).unwrap_or_else(|| format!("{} {}", w.first, w.last)),
        born_iso: rp.map(|r| r.born.clone()).filter(|b| !b.is_empty()).unwrap_or_else(|| born_iso(&w.born).unwrap_or_default()),
        left: left_now(w, now),
        medic_called: w.medic_called,
        can_hospital: w.can_hospital,
        prices: w.prices,
        result: w.result.as_ref().map(|(a, b, _)| (a.clone(), b.clone())).unwrap_or_default(),
        offer: w.offer.clone(),
        raised_by: w.reviving.as_ref().filter(|r| r.2 && now.saturating_duration_since(r.1).as_secs() < r.0).map(|(secs, at, _, by)| tf("rp.reviving.me", &[by, &secs.saturating_sub(now.saturating_duration_since(*at).as_secs())])),
        aid: w.aid.clone(),
        carried: w.carried,
        text: text_size(s).2,
        style: super::brand::style(rp.map(|r| r.ui_style.as_str())),
        near_icon: w.place.as_ref().map_or("hand", |p| kind_icon(&p[1])),
        near_title: match &w.place {
            Some(p) => p[2].clone(),
            None => w.near.get(w.near_at).map(|p| p.name.clone()).unwrap_or_default(),
        },
        near_sub: if let Some(p) = &w.place { kind_words(&p[1]) } else { w.near.get(w.near_at).map_or(String::new(), |p| {
            let far = p.dist.map_or(String::new(), |d| tf("rp.near.dist", &[&format!("{d:.0}")]));
            let who = t("rp.near.player").to_uppercase();
            if p.down == Some(true) { format!("{who} · {far} · {}", t("rp.near.down")) } else { format!("{who} · {far}") }
        }) },
        acts: acts(w).into_iter().map(|a| act_face(w, a)).collect(),
        start: start_view(w),
        alarm: (
            w.stay
                .shack
                .as_ref()
                .filter(|h| h.id == w.stay.alarm && !h.name.is_empty())
                .map_or_else(|| t("rp.alarm.yours").to_owned(), |h| h.name.clone()),
            w.alarm_left,
        ),
    }
}

/// Shows the window as it stands.
pub(in crate::settings) fn show(s: &mut State) -> bool {
    let lobby = linkomods::lobby();
    let v = view(s, lobby.as_ref().and_then(|l| l.rp.as_ref()), Instant::now());
    if paint(&v, 320, 180).is_none() {
        return false;
    }
    larp_gpu::overlay::show_painted(Arc::new(move |w, h| paint(&v, w, h)));
    true
}

fn paint(v: &RView, w: u32, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let ((w, h, px), hits) = paint_with_hits(v, w, h)?;
    if let Ok(mut kept) = HITS.lock() {
        *kept = hits;
    }
    Some((w, h, px))
}

/// The buttons of the face, left to right, with their place numbers: label, main, can be pressed.
fn buttons(v: &RView) -> Vec<(usize, String, bool, bool)> {
    match v.face {
        Face::Create => vec![(GO, t(if v.waiting { "rp.create.sending_button" } else { "rp.create.next" }).to_owned(), true, !v.waiting)],
        Face::Created => vec![(0, t("rp.created.look").to_owned(), true, true)],
        Face::Result => vec![(0, t("rp.result.ok").to_owned(), true, true)],
        Face::Downed => {
            let medic = if v.medic_called { t("rp.downed.medic_called").to_owned() } else { t("rp.downed.medic").to_owned() };
            let ready = v.can_hospital || v.left == 0;
            let hospital = if ready {
                tf("rp.downed.hospital", &[&super::player::grouped(v.prices.1)])
            } else {
                tf("rp.downed.hospital_in", &[&clock_of(v.left)])
            };
            vec![(0, medic, false, !v.medic_called), (1, hospital, ready, ready)]
        }
        Face::Offer => vec![(0, t("rp.offer.no").to_owned(), false, true), (1, t("rp.offer.yes").to_owned(), true, true)],
        Face::Alarm => vec![(0, t("rp.alarm.later").to_owned(), false, true), (1, t("rp.alarm.call").to_owned(), true, !v.waiting)],
        Face::Near | Face::Slots | Face::Editor | Face::Story | Face::Guide | Face::Shack => Vec::new(),
    }
}

type Hits = Vec<([f32; 4], Spot)>;

fn paint_with_hits(v: &RView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Hits)> {
    if w < 64 || h < 36 {
        return None;
    }
    if v.face == Face::Downed {
        return if v.carried { paint_carried(v, w, h) } else { paint_downed(v, w, h) };
    }
    if v.face == Face::Near {
        return paint_near(v, w, h);
    }
    if plated(v.face) {
        return paint_start(v, w, h);
    }
    // The server's look (`brand`): orange and black, as the RP's other windows.
    super::brand::set_pal(Some(v.style));
    let pal = super::brand::pal();
    let mut c = Canvas::new(w, h, false)?;
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0);
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: (h as f32 - 1080.0 * k) / 2.0, text: v.text };
    // The game under the window, darkened; red at the edges while knocked out.
    let downed = v.face == Face::Downed;
    {
        let (fw, fh) = (w as f32, h as f32);
        let px = c.px();
        for (i, p) in px.chunks_exact_mut(4).enumerate() {
            if downed {
                let (x, y) = ((i % w as usize) as f32 / fw - 0.5, (i / w as usize) as f32 / fh - 0.5);
                let edge = ((x * x + y * y).sqrt() * 2.0).clamp(0.0, 1.0);
                let red = mix_rgb(pal.ground, (0x5A, 0x0E, 0x16), edge * edge);
                p.copy_from_slice(&[red.2, red.1, red.0, (150.0 + 70.0 * edge) as u8]);
            } else {
                p.copy_from_slice(&[pal.ground.2, pal.ground.1, pal.ground.0, 148]);
            }
        }
    }
    let (ww, wh) = match v.face {
        Face::Create => (960.0, 700.0),
        Face::Created => (760.0, 580.0),
        Face::Downed => (820.0, 520.0),
        Face::Result | Face::Offer | Face::Alarm | Face::Near | Face::Slots | Face::Editor | Face::Story | Face::Guide | Face::Shack => (720.0, 400.0),
    };
    let (x0, y0) = (geo.x((1920.0 - ww) / 2.0), geo.y((1080.0 - wh) / 2.0));
    let (x1, y1) = (x0 + geo.s(ww), y0 + geo.s(wh));
    c.round_rect(x0, y0, x1, y1, geo.s(24.0), pal.glass, 1.0);
    c.round_outline(x0, y0, x1, y1, geo.s(24.0), geo.s(1.5).max(1.0), if downed { (0x6A, 0x24, 0x2C) } else { (0x3A, 0x38, 0x42) }, 1.0);
    let pad = geo.s(56.0);
    let (left, right) = (x0 + pad, x1 - pad);
    let caption = (BODY_FACE, geo.px(20.0), 400);
    let small = (BODY_FACE, geo.px(22.0), 400);
    let mut hits: Hits = Vec::new();
    // The buttons along the foot, the main one last at the right.
    let list = buttons(v);
    let (bh, by) = (geo.s(56.0), y1 - geo.s(40.0) - geo.s(56.0));
    let font = (HEAD_FACE, geo.px(24.0), 600);
    let mut bx = right;
    let mut leftmost = right;
    for (place, label, main, live) in list.iter().rev() {
        let bw = (c.width(label, font) + geo.s(56.0)).max(geo.s(if *main { 240.0 } else { 180.0 }));
        let x = bx - bw;
        let focused = v.focus == *place;
        let fill = if *main && *live {
            if focused { pal.accent_hover } else { pal.accent }
        } else if focused {
            (0x45, 0x43, 0x4C)
        } else {
            pal.fill3
        };
        c.round_rect(x, by, bx, by + bh, geo.s(12.0), fill, if *live { 1.0 } else { 0.55 });
        if focused {
            c.round_outline(x - geo.s(1.0), by - geo.s(1.0), bx + geo.s(1.0), by + bh + geo.s(1.0), geo.s(13.0), geo.s(2.0), pal.focus, 0.75);
        }
        let lw = c.width(label, font);
        c.text(x + (bw - lw) / 2.0, by + bh / 2.0, label, font, if *live && *main { pal.on_accent } else if *live { pal.fg } else { pal.dim });
        hits.push(([x, by, bx, by + bh], Spot::Place(*place)));
        leftmost = x;
        bx = x - geo.s(16.0);
    }
    // What came of the last step, above the buttons (or beside them on the left).
    let note_at = |c: &mut Canvas, note: &str, tone: Rgb| {
        let line = c.fitted(note, small, leftmost - left - geo.s(24.0));
        c.text(left, by + bh / 2.0, &line, small, tone);
    };
    match v.face {
        Face::Create => {
            c.text(left, y0 + geo.s(56.0), t("rp.create.step1"), caption, pal.dim);
            let bar = |c: &mut Canvas, x: f32, on: bool| c.capsule(x, y0 + geo.s(54.0), geo.s(40.0), geo.s(6.0), if on { pal.accent } else { pal.fill3 });
            bar(&mut c, right - geo.s(88.0), true);
            bar(&mut c, right - geo.s(40.0), false);
            c.text(left, y0 + geo.s(116.0), t("rp.create.title"), (pal.title_face, geo.px(40.0), 600), pal.fg);
            let lead = (BODY_FACE, geo.px(21.0), 400);
            for (j, line) in c.wrap(t("rp.create.text"), lead, right - left).into_iter().take(2).enumerate() {
                c.text(left, y0 + geo.s(164.0) + geo.s(30.0) * j as f32, &line, lead, (0xC3, 0xC2, 0xC6));
            }
            // Two columns of fields: the names, then the date and the sex.
            let gap = geo.s(24.0);
            let col = (right - left - gap) / 2.0;
            let label_font = (HEAD_FACE, geo.px(15.0), 700);
            let field_font = (BODY_FACE, geo.px(24.0), 400);
            let fault_font = (BODY_FACE, geo.px(16.0), 400);
            let field = |c: &mut Canvas, hits: &mut Hits, place: usize, x: f32, y: f32, label: &str| {
                c.text(x, y, &label.to_uppercase(), label_font, pal.dim);
                let (fy0, fy1) = (y + geo.s(18.0), y + geo.s(18.0) + geo.s(58.0));
                let focused = v.focus == place;
                let bad = v.faults[place].is_some();
                c.round_rect(x, fy0, x + col, fy1, geo.s(12.0), pal.field, 1.0);
                c.round_outline(x, fy0, x + col, fy1, geo.s(12.0), geo.s(if focused { 2.0 } else { 1.0 }), if bad { BAD } else if focused { pal.focus } else { WHITE }, if focused || bad { 0.9 } else { 0.12 });
                hits.push(([x, fy0, x + col, fy1], Spot::Place(place)));
                if let Some(why) = &v.faults[place] {
                    let why = c.fitted(why, fault_font, col);
                    c.text(x, fy1 + geo.s(16.0), &why, fault_font, BAD);
                }
                (fy0, fy1)
            };
            let ya = y0 + geo.s(250.0);
            for (place, x, label, value, hint) in [
                (FIRST, left, t("rp.create.first"), &v.first, t("rp.create.first_hint")),
                (LAST, left + col + gap, t("rp.create.last"), &v.last, t("rp.create.last_hint")),
            ] {
                let (fy0, fy1) = field(&mut c, &mut hits, place, x, ya, label);
                let mid = (fy0 + fy1) / 2.0;
                if value.is_empty() {
                    c.text(x + geo.s(18.0), mid, hint, field_font, pal.fg4);
                } else {
                    c.text(x + geo.s(18.0), mid, value, field_font, pal.fg);
                }
                if v.focus == place {
                    let cx = x + geo.s(18.0) + if value.is_empty() { 0.0 } else { c.width(value, field_font) } + geo.s(2.0);
                    c.rect(cx, mid - geo.s(14.0), cx + geo.s(2.0), mid + geo.s(14.0), pal.focus, 1.0, true);
                }
            }
            let yb = ya + geo.s(130.0);
            let (fy0, fy1) = field(&mut c, &mut hits, BORN, left, yb, t("rp.create.born"));
            let mid = (fy0 + fy1) / 2.0;
            // «12.05.19ГГ»: the digits typed, the rest of the mask dim.
            let (typed, rest) = born_mask(&v.born);
            let tx = left + geo.s(18.0);
            c.text(tx, mid, &typed, field_font, pal.fg);
            let tw = c.width(&typed, field_font);
            c.text(tx + tw, mid, &rest, field_font, pal.fg4);
            if v.focus == BORN {
                c.rect(tx + tw + geo.s(1.0), mid - geo.s(14.0), tx + tw + geo.s(3.0), mid + geo.s(14.0), pal.focus, 1.0, true);
            }
            // The sex: two halves.
            let sx = left + col + gap;
            let (sy0, sy1) = field(&mut c, &mut hits, SEX, sx, yb, t("rp.create.sex"));
            let half = (col - geo.s(12.0)) / 2.0;
            for (j, (female, key)) in [(false, "rp.create.male"), (true, "rp.create.female")].into_iter().enumerate() {
                let hx0 = sx + geo.s(6.0) + (half) * j as f32;
                let (hy0, hy1) = (sy0 + geo.s(6.0), sy1 - geo.s(6.0));
                let on = v.female == Some(female);
                if on {
                    c.round_rect(hx0, hy0, hx0 + half, hy1, geo.s(9.0), pal.accent, 1.0);
                }
                let label = t(key);
                let sf = (HEAD_FACE, geo.px(20.0), 600);
                let lw = c.width(label, sf);
                c.text(hx0 + (half - lw) / 2.0, (hy0 + hy1) / 2.0, label, sf, if on { pal.on_accent } else { pal.dim });
                hits.push(([hx0, hy0, hx0 + half, hy1], Spot::Sex(female)));
            }
            if let Some(note) = &v.note {
                note_at(&mut c, note, if v.waiting { pal.accent_fg } else { BAD });
            } else {
                note_at(&mut c, t("rp.create.keys"), pal.dim);
            }
        }
        Face::Created => {
            c.text(left, y0 + geo.s(56.0), t("rp.create.step2"), caption, pal.dim);
            let bar = |c: &mut Canvas, x: f32| c.capsule(x, y0 + geo.s(54.0), geo.s(40.0), geo.s(6.0), pal.accent);
            bar(&mut c, right - geo.s(88.0));
            bar(&mut c, right - geo.s(40.0));
            c.text(left, y0 + geo.s(116.0), t("rp.created.title"), (pal.title_face, geo.px(40.0), 600), pal.fg);
            let lead = (BODY_FACE, geo.px(21.0), 400);
            for (j, line) in c.wrap(t("rp.created.text"), lead, right - left).into_iter().take(2).enumerate() {
                c.text(left, y0 + geo.s(164.0) + geo.s(30.0) * j as f32, &line, lead, (0xC3, 0xC2, 0xC6));
            }
            let card_end = paint_passport(&mut c, geo, left, y0 + geo.s(226.0), right, &v.name, &v.passport, &v.born_iso, v.female);
            // Why the editor did not open can be long («Редактор … выключен. Лаунчер …»): the whole
            // width between the card and the button, two lines, not one cut beside the button (the
            // F10 session's run, 19.12).
            if let Some(note) = &v.note {
                let font = (BODY_FACE, geo.px(18.0), 400);
                for (j, line) in c.wrap(note, font, right - left).into_iter().take(2).enumerate() {
                    c.text(left, card_end + geo.s(20.0) + geo.s(23.0) * j as f32, &line, font, BAD);
                }
            }
        }
        Face::Downed => {
            let title = (pal.title_face, geo.px(40.0), 600);
            c.text(left, y0 + geo.s(70.0), t("rp.downed.title"), title, (0xFF, 0x8A, 0x8F));
            // The timer, large, at the right of the title.
            let big = (pal.title_face, geo.px(64.0), 600);
            let clock = clock_of(v.left);
            c.text_right(right, y0 + geo.s(78.0), &clock, big, if v.left == 0 { OK } else { pal.fg });
            let ready = v.can_hospital || v.left == 0;
            let sub = if ready { t("rp.downed.ready").to_owned() } else { t("rp.downed.until").to_owned() };
            c.text_right(right, y0 + geo.s(128.0), &sub, caption, pal.dim);
            let body = (BODY_FACE, geo.px(22.0), 400);
            let text = tf("rp.downed.text", &[&super::player::grouped(v.prices.0), &super::player::grouped(v.prices.1)]);
            let mut y = y0 + geo.s(180.0);
            for line in c.wrap(&text, body, right - left).into_iter().take(4) {
                c.text(left, y, &line, body, (0xC3, 0xC2, 0xC6));
                y += geo.s(32.0);
            }
            // The bar of the time: full while it runs, gone when the hospital may be had.
            let (ty0, ty1) = (y + geo.s(10.0), y + geo.s(18.0));
            c.capsule(left, ty0, right - left, ty1 - ty0, pal.fill3);
            let total = 180.0_f32.max(v.left as f32);
            let part = (v.left as f32 / total).clamp(0.0, 1.0);
            if part > 0.0 {
                c.capsule(left, ty0, ((right - left) * part).max(ty1 - ty0), ty1 - ty0, BAD);
            }
            // Being raised, else what came of a press, else where the chat is.
            let (line, tone) = match (&v.raised_by, &v.note) {
                (Some(by), _) => (by.as_str(), OK),
                (None, Some(note)) => (note.as_str(), pal.accent_fg),
                (None, None) => (t("rp.downed.chat"), pal.dim),
            };
            let line = c.fitted(line, caption, right - left);
            c.text(left, ty1 + geo.s(34.0), &line, caption, tone);
        }
        Face::Result => {
            c.text(left, y0 + geo.s(80.0), &v.result.0, (pal.title_face, geo.px(36.0), 600), pal.fg);
            if !v.result.1.is_empty() {
                c.text(left, y0 + geo.s(140.0), &v.result.1, (BODY_FACE, geo.px(24.0), 400), (0xC3, 0xC2, 0xC6));
            }
            c.text(left, y0 + geo.s(190.0), t("rp.result.kept"), (BODY_FACE, geo.px(20.0), 400), pal.dim);
        }
        Face::Offer => {
            c.text(left, y0 + geo.s(80.0), t("rp.offer.title"), (pal.title_face, geo.px(36.0), 600), pal.fg);
            if let Some(o) = &v.offer {
                let text = tf("rp.offer.cash", &[&o.from, &super::player::grouped(o.amount)]);
                let body = (BODY_FACE, geo.px(24.0), 400);
                for (j, line) in c.wrap(&text, body, right - left).into_iter().take(2).enumerate() {
                    c.text(left, y0 + geo.s(140.0) + geo.s(34.0) * j as f32, &line, body, (0xC3, 0xC2, 0xC6));
                }
                let amount = format!("+ $ {}", super::player::grouped(o.amount));
                c.text(left, y0 + geo.s(232.0), &amount, (pal.title_face, geo.px(34.0), 600), OK);
                if let Some(left_s) = o.left_s {
                    c.text_right(right, y0 + geo.s(232.0), &tf("rp.offer.left", &[&left_s]), caption, pal.dim);
                }
            }
        }
        Face::Alarm => {
            c.text(left, y0 + geo.s(80.0), t("rp.alarm.title"), (pal.title_face, geo.px(36.0), 600), (0xFF, 0x8A, 0x8F));
            let text = tf("rp.alarm.text", &[&v.alarm.0]);
            let body = (BODY_FACE, geo.px(24.0), 400);
            for (j, line) in c.wrap(&text, body, right - left).into_iter().take(3).enumerate() {
                c.text(left, y0 + geo.s(140.0) + geo.s(34.0) * j as f32, &line, body, (0xC3, 0xC2, 0xC6));
            }
            if let Some(left_s) = v.alarm.1 {
                c.text(left, y0 + geo.s(260.0), &tf("rp.alarm.left", &[&left_s]), (pal.title_face, geo.px(30.0), 600), pal.accent_fg);
            }
            if let Some(note) = &v.note {
                note_at(&mut c, note, if v.waiting { pal.accent_fg } else { BAD });
            }
        }
        // Painted by `paint_near` and `paint_start`.
        Face::Near | Face::Slots | Face::Editor | Face::Story | Face::Guide | Face::Shack => {}
    }
    let pixels: Vec<[u8; 4]> = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]).collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some(((w, h, pixels), hits))
}

/// «Взаимодействие» in LinkoArts RP's own look: a plate at the right of the screen, the player's
/// name in its head, the acts as rows with their number keys; the game stays seen around it.
/// Style A: an orange band with the name in stencil capitals, square rows, the one picked marked
/// at its left. Style C: an orange plate for a head, rounded rows.
fn paint_near(v: &RView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Hits)> {
    use super::brand::{self, ASH, BLACK, ORANGE, ORANGE_HI, PAPER, PICKED, RULE, Style};
    let mut c = Canvas::new(w, h, false)?;
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0);
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: (h as f32 - 1080.0 * k) / 2.0, text: v.text };
    let mut hits: Hits = Vec::new();
    let (pw, row_h, head_h) = (480.0, 58.0, 92.0);
    let n = v.acts.len().max(1) as f32;
    let ph = head_h + row_h * n + 74.0;
    let (x0, y0) = (geo.x(1920.0 - 120.0 - pw), geo.y((1080.0 - ph) / 2.0));
    let (x1, y1) = (x0 + geo.s(pw), y0 + geo.s(ph));
    let pad = geo.s(24.0);
    let row_font = (BODY_FACE, geo.px(21.0), 600);
    let key_font = (HEAD_FACE, geo.px(15.0), 700);
    let small = (BODY_FACE, geo.px(17.0), 400);
    let state = v.style == Style::State;
    let r = if state { geo.s(16.0) } else { 0.0 };
    // The plate and its head.
    let hy1 = y0 + geo.s(head_h);
    if state {
        c.round_rect(x0, y0, x1, y1, r, (0x0D, 0x0D, 0x0E), 0.96);
        c.round_rect(x0, y0, x1, hy1, r, ORANGE, 1.0);
        c.rect(x0, hy1 - r, x1, hy1, ORANGE, 1.0, true);
    } else {
        c.rect(x0, y0, x1, y1, BLACK, 0.96, true);
        brand::cut_plate(&mut c, x0, y0, x1, hy1, geo.s(18.0), ORANGE);
    }
    let hm = y0 + geo.s(38.0);
    brand::icon(&mut c, v.near_icon, x0 + pad + geo.s(16.0), hm, geo.s(32.0), BLACK, ORANGE);
    let name_font = if state { (TITLE_FACE, geo.px(26.0), 800) } else { (STENCIL_FACE, geo.px(30.0), 400) };
    let name = if state { v.near_title.clone() } else { v.near_title.to_uppercase() };
    let name = c.fitted(&name, name_font, x1 - x0 - pad * 2.0 - geo.s(46.0));
    c.text(x0 + pad + geo.s(46.0), hm, &name, name_font, BLACK);
    let sub = v.near_sub.clone();
    let sub = c.fitted(&sub, small, x1 - x0 - pad * 2.0 - geo.s(46.0));
    c.text(x0 + pad + geo.s(46.0), y0 + geo.s(70.0), &sub, small, (0x2A, 0x14, 0x00));
    // The acts.
    for (i, (icon, label)) in v.acts.iter().enumerate() {
        let ry0 = hy1 + geo.s(row_h) * i as f32;
        let ry1 = ry0 + geo.s(row_h);
        let mid = (ry0 + ry1) / 2.0;
        let on = v.focus == i;
        let under = if on { PICKED } else if state { (0x0D, 0x0D, 0x0E) } else { BLACK };
        if state {
            if on {
                c.round_rect(x0 + geo.s(10.0), ry0 + geo.s(4.0), x1 - geo.s(10.0), ry1 - geo.s(4.0), geo.s(10.0), PICKED, 1.0);
            }
        } else {
            if on {
                c.rect(x0, ry0, x1, ry1, PICKED, 1.0, true);
                c.rect(x0, ry0, x0 + geo.s(6.0), ry1, ORANGE, 1.0, true);
            }
            c.rect(x0, ry1 - geo.s(1.0), x1, ry1, RULE, 1.0, true);
        }
        let ink = if on { ORANGE_HI } else { PAPER };
        brand::icon(&mut c, icon, x0 + pad + geo.s(14.0), mid, geo.s(26.0), ORANGE, under);
        let room = x1 - x0 - pad * 2.0 - geo.s(46.0) - geo.s(44.0);
        let label = c.fitted(label, row_font, room);
        c.text(x0 + pad + geo.s(44.0), mid, &label, row_font, ink);
        // Its number key, boxed.
        if i < 9 {
            let key = (i + 1).to_string();
            let (kx1, kh) = (x1 - pad, geo.s(26.0));
            let kx0 = kx1 - geo.s(26.0);
            if state {
                c.round_rect(kx0, mid - kh / 2.0, kx1, mid + kh / 2.0, geo.s(6.0), (0x26, 0x26, 0x29), 1.0);
            } else {
                c.outline(kx0, mid - kh / 2.0, kx1, mid + kh / 2.0, geo.s(2.0), ASH, 1.0);
            }
            let kw = c.width(&key, key_font);
            c.text(kx0 + (geo.s(26.0) - kw) / 2.0, mid, &key, key_font, ASH);
        }
        hits.push(([x0, ry0, x1, ry1], Spot::Place(i)));
    }
    // The answer, else how it is used.
    let (line, tone) = match &v.note {
        Some(note) => (note.clone(), if v.waiting { ASH } else { ORANGE_HI }),
        None => (t("rp.near.hint").to_owned(), ASH),
    };
    let fy = y1 - geo.s(37.0);
    if !state {
        c.rect(x0, fy - geo.s(37.0), x1, fy - geo.s(35.0), RULE, 1.0, true);
    }
    let line = c.fitted(&line, small, x1 - x0 - pad * 2.0);
    c.text(x0 + pad, fy, &line, small, tone);
    // Around the plate the game is seen: nothing painted there is let through.
    let pixels: Vec<[u8; 4]> =
        c.px().chunks_exact(4).map(|p| if p[3] == 0 && (p[0] | p[1] | p[2]) == 0 { [0, 0, 0, 0] } else { [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }] }).collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some(((w, h, pixels), hits))
}

/// The start's faces in LinkoArts RP's look: a plate in the middle, its head (A: an orange band
/// and stencil capitals; C: an orange plate), the editor's five steps under it, then cards side by
/// side (the slots, where one arrives, the sex) or rows (the bases, the tattoos, the clothes, the
/// save's fields), «Далее» at the foot, the mod's answer beside it.
fn paint_start(v: &RView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Hits)> {
    use super::brand::{self, ASH, BLACK, ORANGE, ORANGE_HI, PAPER, PICKED, PLATE, RULE, Style};
    let mut c = Canvas::new(w, h, false)?;
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0);
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: (h as f32 - 1080.0 * k) / 2.0, text: v.text };
    {
        let px = c.px();
        for p in px.chunks_exact_mut(4) {
            p.copy_from_slice(&[BLACK.2, BLACK.1, BLACK.0, 200]);
        }
    }
    let sv = &v.start;
    let state = v.style == Style::State;
    let mut hits: Hits = Vec::new();
    // A shack's page has a few rows: a lower plate.
    let (ww, wh) = if v.face == Face::Shack { (1040.0, 600.0) } else { (1240.0, 760.0) };
    let head_h = geo.s(if state { 84.0 } else { 92.0 });
    let body = (BODY_FACE, geo.px(19.0), 400);
    let sub_font = (HEAD_FACE, geo.px(17.0), 700);
    // Cards alone (the slots, where one arrives): the plate is as high as the longest needs.
    let sub_rows = {
        let n = sv.cards.len().max(1) as f32;
        let room = geo.s((ww - 88.0 - 20.0 * (n - 1.0)) / n - 52.0);
        let subs = sv.cards.iter().map(|x| two_lines(&mut c, &x.2, sub_font, room).len()).max().unwrap_or(0);
        let texts = sv.cards.iter().map(|x| c.wrap(&x.3, body, room).len().min(6)).max().unwrap_or(0);
        let tag = if sv.cards.iter().any(|x| !x.4.is_empty()) { 44.0 } else { 0.0 };
        (subs, 26.0 + 128.0 + if subs > 0 { 10.0 + 24.0 * subs as f32 } else { 0.0 } + 27.0 * texts as f32 + tag + 26.0)
    };
    let alone = !sv.cards.is_empty() && sv.notes.is_empty() && sv.lead.is_empty() && sv.step.is_none();
    let plate_h = if alone { (head_h + geo.s(36.0 + sub_rows.1 + 20.0 + 96.0)).min(geo.s(wh)) } else { geo.s(wh) };
    let (x0, y0) = (geo.x((1920.0 - ww) / 2.0), geo.y(540.0) - plate_h / 2.0);
    let (x1, y1) = (x0 + geo.s(ww), y0 + plate_h);
    let r = if state { geo.s(18.0) } else { 0.0 };
    if state {
        c.round_rect(x0, y0, x1, y1, r, (0x0D, 0x0D, 0x0E), 1.0);
        c.round_rect(x0, y0, x1, y0 + head_h, r, ORANGE, 1.0);
        c.rect(x0, y0 + head_h - r, x1, y0 + head_h, ORANGE, 1.0, true);
    } else {
        c.rect(x0, y0, x1, y1, BLACK, 1.0, true);
        c.rect(x0, y0, x1, y0 + geo.s(8.0), ORANGE, 1.0, true);
    }
    let pad = geo.s(44.0);
    let (left, right) = (x0 + pad, x1 - pad);
    let hm = y0 + head_h / 2.0 + geo.s(if state { 0.0 } else { 4.0 });
    let (title_font, title_ink) = if state { ((TITLE_FACE, geo.px(32.0), 800), BLACK) } else { ((STENCIL_FACE, geo.px(46.0), 400), PAPER) };
    let title = if state { sv.title.clone() } else { sv.title.to_uppercase() };
    c.text(left, hm, &title, title_font, title_ink);
    c.text_right(right, hm, t("rp.brand.tag"), (HEAD_FACE, geo.px(15.0), 700), if state { BLACK } else { ORANGE });
    let mut y = y0 + head_h + geo.s(26.0);
    // The editor's steps: five segments, the done ones orange, their names under.
    if let Some(at) = sv.step {
        let seg = (right - left - geo.s(12.0) * 4.0) / 5.0;
        for (i, name) in STEPS.iter().enumerate() {
            let sx = left + (seg + geo.s(12.0)) * i as f32;
            let on = i <= at;
            c.rect(sx, y, sx + seg, y + geo.s(6.0), if on { ORANGE } else { RULE }, 1.0, true);
            let words = t(&format!("rp.start.step.{name}")).to_owned();
            let words = if state { words } else { words.to_uppercase() };
            c.text(sx, y + geo.s(26.0), &words, (HEAD_FACE, geo.px(16.0), 700), if i == at { ORANGE_HI } else if on { PAPER } else { ASH });
        }
        y += geo.s(64.0);
    }
    let foot = y1 - geo.s(96.0);
    // The lines under the head: the first one larger.
    for (j, line) in sv.lead.iter().enumerate() {
        let font = if j == 0 { (BODY_FACE, geo.px(22.0), 600) } else { body };
        for l in c.wrap(line, font, right - left).into_iter().take(2) {
            c.text(left, y + geo.s(14.0), &l, font, if j == 0 { PAPER } else { (0xC9, 0xC4, 0xBA) });
            y += geo.s(if j == 0 { 32.0 } else { 28.0 });
        }
        y += geo.s(6.0);
    }
    if !sv.lead.is_empty() {
        y += geo.s(10.0);
    }
    // The guide's advice in a column at the left, the cards stacked at its right.
    if !sv.notes.is_empty() {
        let split = left + (right - left) * 0.5;
        let col = split - left - geo.s(28.0);
        let mut ny = y + geo.s(10.0);
        let head = (HEAD_FACE, geo.px(17.0), 700);
        let note_font = (BODY_FACE, geo.px(18.0), 400);
        for (title, text) in &sv.notes {
            if ny > foot - geo.s(60.0) {
                break;
            }
            c.rect(left, ny - geo.s(9.0), left + geo.s(4.0), ny + geo.s(9.0), ORANGE, 1.0, true);
            let tt = if state { title.clone() } else { title.to_uppercase() };
            let tt = c.fitted(&tt, head, col - geo.s(16.0));
            c.text(left + geo.s(16.0), ny, &tt, head, ORANGE);
            ny += geo.s(28.0);
            for line in c.wrap(text, note_font, col - geo.s(16.0)).into_iter().take(3) {
                c.text(left + geo.s(16.0), ny, &line, note_font, (0xC9, 0xC4, 0xBA));
                ny += geo.s(25.0);
            }
            ny += geo.s(14.0);
        }
        let n = sv.cards.len().max(1) as f32;
        let gap = geo.s(14.0);
        let (top, bottom) = (y, foot - geo.s(10.0));
        let ch = ((bottom - top - gap * (n - 1.0)) / n).min(geo.s(170.0));
        for (i, (icon, ctitle, sub, text, tag)) in sv.cards.iter().enumerate() {
            let (cx0, cx1) = (split, right);
            let cy0 = top + (ch + gap) * i as f32;
            let cy1 = cy0 + ch;
            let on = v.focus == i;
            let ground = if on { PICKED } else { PLATE };
            if state {
                c.round_rect(cx0, cy0, cx1, cy1, geo.s(14.0), ground, 1.0);
                if on {
                    c.round_outline(cx0, cy0, cx1, cy1, geo.s(14.0), geo.s(2.5), ORANGE, 1.0);
                }
            } else {
                brand::cut_plate(&mut c, cx0, cy0, cx1, cy1, geo.s(18.0), if on { ORANGE } else { RULE });
                brand::cut_plate(&mut c, cx0 + geo.s(3.0), cy0 + geo.s(3.0), cx1 - geo.s(3.0), cy1 - geo.s(3.0), geo.s(16.0), ground);
            }
            let ip = geo.s(20.0);
            brand::icon(&mut c, icon, cx0 + ip + geo.s(22.0), cy0 + ip + geo.s(22.0), geo.s(44.0), ORANGE, ground);
            let tx = cx0 + ip + geo.s(62.0);
            let room = cx1 - ip - tx;
            let tfont = if state { (TITLE_FACE, geo.px(24.0), 800) } else { (STENCIL_FACE, geo.px(27.0), 400) };
            let tt = if state { ctitle.clone() } else { ctitle.to_uppercase() };
            let tt = c.fitted(&tt, tfont, room - geo.s(30.0));
            c.text(tx, cy0 + ip + geo.s(12.0), &tt, tfont, if on { ORANGE_HI } else { PAPER });
            let sf = (HEAD_FACE, geo.px(16.0), 700);
            let sub = c.fitted(sub, sf, room);
            c.text(tx, cy0 + ip + geo.s(44.0), &sub, sf, ORANGE);
            let mut ty = cy0 + ip + geo.s(74.0);
            for line in c.wrap(text, (BODY_FACE, geo.px(18.0), 400), room).into_iter().take(2) {
                c.text(tx, ty, &line, (BODY_FACE, geo.px(18.0), 400), (0xC9, 0xC4, 0xBA));
                ty += geo.s(24.0);
            }
            if !tag.is_empty() {
                let tf_ = (HEAD_FACE, geo.px(15.0), 700);
                let tag = if state { tag.clone() } else { tag.to_uppercase() };
                let tw = c.width(&tag, tf_) + geo.s(20.0);
                let (gx1, gy1) = (cx1 - ip, cy1 - geo.s(14.0));
                // A hotel with no room: the tag grey.
                let full = tag.to_lowercase() == t("rp.guide.hotel.full").to_lowercase();
                let fill = if full { RULE } else if on { ORANGE_HI } else { ORANGE };
                c.rect(gx1 - tw, gy1 - geo.s(26.0), gx1, gy1, fill, 1.0, true);
                c.text(gx1 - tw + geo.s(10.0), gy1 - geo.s(13.0), &tag, tf_, if full { ASH } else { BLACK });
            }
            if i < 9 {
                c.text_right(cx1 - ip, cy0 + ip + geo.s(12.0), &(i + 1).to_string(), (HEAD_FACE, geo.px(18.0), 700), ASH);
            }
            hits.push(([cx0, cy0, cx1, cy1], Spot::Place(i)));
        }
    }
    // Cards side by side.
    if !sv.cards.is_empty() && sv.notes.is_empty() {
        let n = sv.cards.len() as f32;
        let gap = geo.s(20.0);
        let cw = (right - left - gap * (n - 1.0)) / n;
        let (cy0, cy1) = (y + geo.s(10.0), foot - geo.s(20.0));
        for (i, (icon, ctitle, sub, text, tag)) in sv.cards.iter().enumerate() {
            let cx0 = left + (cw + gap) * i as f32;
            let cx1 = cx0 + cw;
            let on = v.focus == i;
            let ground = if on { PICKED } else { PLATE };
            if state {
                c.round_rect(cx0, cy0, cx1, cy1, geo.s(14.0), ground, 1.0);
                if on {
                    c.round_outline(cx0, cy0, cx1, cy1, geo.s(14.0), geo.s(2.5), ORANGE, 1.0);
                }
            } else {
                brand::cut_plate(&mut c, cx0, cy0, cx1, cy1, geo.s(26.0), if on { ORANGE } else { RULE });
                brand::cut_plate(&mut c, cx0 + geo.s(3.0), cy0 + geo.s(3.0), cx1 - geo.s(3.0), cy1 - geo.s(3.0), geo.s(24.0), ground);
            }
            let ip = geo.s(26.0);
            brand::icon(&mut c, icon, cx0 + ip + geo.s(30.0), cy0 + ip + geo.s(30.0), geo.s(60.0), ORANGE, ground);
            let tfont = if state { (TITLE_FACE, geo.px(28.0), 800) } else { (STENCIL_FACE, geo.px(32.0), 400) };
            let tt = if state { ctitle.clone() } else { ctitle.to_uppercase() };
            let tt = c.fitted(&tt, tfont, cw - ip * 2.0);
            c.text(cx0 + ip, cy0 + ip + geo.s(100.0), &tt, tfont, if on { ORANGE_HI } else { PAPER });
            let mut ty = cy0 + ip + geo.s(140.0);
            for (j, line) in two_lines(&mut c, sub, sub_font, cw - ip * 2.0).iter().enumerate() {
                c.text(cx0 + ip, ty + geo.s(24.0) * j as f32, line, sub_font, ORANGE);
            }
            // The texts start level, whichever card's line took two.
            if sub_rows.0 > 0 {
                ty += geo.s(10.0 + 24.0 * sub_rows.0 as f32);
            }
            for line in c.wrap(text, body, cw - ip * 2.0).into_iter().take(6) {
                c.text(cx0 + ip, ty, &line, body, (0xC9, 0xC4, 0xBA));
                ty += geo.s(27.0);
            }
            if !tag.is_empty() {
                let tf_ = (HEAD_FACE, geo.px(15.0), 700);
                let tw = c.width(tag, tf_) + geo.s(20.0);
                c.rect(cx0 + ip, cy1 - ip - geo.s(28.0), cx0 + ip + tw, cy1 - ip, ORANGE, 1.0, true);
                c.text(cx0 + ip + geo.s(10.0), cy1 - ip - geo.s(14.0), tag, tf_, BLACK);
            }
            if i < 9 {
                let key = (i + 1).to_string();
                c.text_right(cx1 - ip, cy0 + ip + geo.s(10.0), &key, (HEAD_FACE, geo.px(18.0), 700), ASH);
            }
            hits.push(([cx0, cy0, cx1, cy1], Spot::Place(i)));
        }
    }
    // Rows: two columns for a long list, the one picked and the ticked ones marked.
    if !sv.rows.is_empty() {
        let rh = geo.s(if sv.fields { 76.0 } else { 54.0 });
        let room = ((foot - geo.s(16.0) - y) / rh).floor().max(1.0) as usize;
        let two = !sv.fields && sv.rows.len() > room;
        let per_col = if two { room } else { sv.rows.len() };
        let shown = if two { (room * 2).min(sv.rows.len()) } else { sv.rows.len().min(room) };
        // Slide so the row picked shows.
        let first = if v.focus < sv.rows.len() && v.focus >= shown { v.focus + 1 - shown } else { 0 };
        let colw = if two { (right - left - geo.s(20.0)) / 2.0 } else { right - left };
        for (j, i) in (first..sv.rows.len()).take(shown).enumerate() {
            let (label, value, tick) = &sv.rows[i];
            let col = j / per_col.max(1);
            let rx0 = left + (colw + geo.s(20.0)) * col as f32;
            let rx1 = rx0 + colw;
            let ry0 = y + rh * (j % per_col.max(1)) as f32;
            let ry1 = ry0 + rh - geo.s(6.0);
            let mid = (ry0 + ry1) / 2.0;
            let on = v.focus == i;
            if state {
                c.round_rect(rx0, ry0, rx1, ry1, geo.s(10.0), if on { PICKED } else { PLATE }, 1.0);
            } else {
                c.rect(rx0, ry0, rx1, ry1, if on { PICKED } else { PLATE }, 1.0, true);
                if on {
                    c.rect(rx0, ry0, rx0 + geo.s(6.0), ry1, ORANGE, 1.0, true);
                }
            }
            let mut tx = rx0 + geo.s(22.0);
            if let Some(ticked) = tick {
                let b = geo.s(22.0);
                if *ticked {
                    c.rect(tx, mid - b / 2.0, tx + b, mid + b / 2.0, ORANGE, 1.0, true);
                    c.line((tx + b * 0.22, mid), (tx + b * 0.43, mid + b * 0.22), geo.s(3.0), BLACK);
                    c.line((tx + b * 0.43, mid + b * 0.22), (tx + b * 0.8, mid - b * 0.25), geo.s(3.0), BLACK);
                } else {
                    c.outline(tx, mid - b / 2.0, tx + b, mid + b / 2.0, geo.s(2.0), ASH, 1.0);
                }
                tx += b + geo.s(16.0);
            }
            let lf = (BODY_FACE, geo.px(21.0), 600);
            if sv.fields {
                c.text(tx, ry0 + geo.s(22.0), label, (HEAD_FACE, geo.px(15.0), 700), ASH);
                let caret = if on { "▏" } else { "" };
                let line = c.fitted(&format!("{value}{caret}"), lf, rx1 - tx - geo.s(20.0));
                c.text(tx, ry0 + geo.s(50.0), &line, lf, if on { ORANGE_HI } else { PAPER });
            } else {
                let line = c.fitted(label, lf, rx1 - tx - geo.s(200.0));
                c.text(tx, mid, &line, lf, if on { ORANGE_HI } else { PAPER });
                if !value.is_empty() {
                    c.text_right(rx1 - geo.s(20.0), mid, value, (BODY_FACE, geo.px(17.0), 400), ASH);
                }
            }
            hits.push(([rx0, ry0, rx1, ry1], Spot::Place(i)));
        }
    }
    // The foot: the mod's answer or how it goes, «Далее» at the right.
    let fm = y1 - geo.s(48.0);
    let mut room_right = right;
    if let Some(label) = &sv.button {
        let place = sv.rows.len();
        let on = v.focus == place;
        let font = (HEAD_FACE, geo.px(21.0), 700);
        let label = if state { label.clone() } else { label.to_uppercase() };
        let bw = c.width(&label, font) + geo.s(64.0);
        let (bx0, by0, bx1, by1) = (right - bw, fm - geo.s(28.0), right, fm + geo.s(28.0));
        let fill = if on { ORANGE_HI } else { ORANGE };
        if state {
            c.round_rect(bx0, by0, bx1, by1, geo.s(12.0), fill, 1.0);
        } else {
            brand::cut_plate(&mut c, bx0, by0, bx1, by1, geo.s(14.0), fill);
        }
        c.text(bx0 + geo.s(32.0), fm, &label, font, BLACK);
        hits.push(([bx0, by0, bx1, by1], Spot::Place(place)));
        room_right = bx0 - geo.s(24.0);
    }
    let (line, tone) = match (&v.note, &sv.model) {
        (Some(note), _) => (note.clone(), ORANGE_HI),
        (None, Some(model)) => (model.clone(), ORANGE_HI),
        (None, None) => match &sv.hint {
            Some(hint) => (hint.clone(), ASH),
            None => (t(if sv.step.is_some() { "rp.start.hint.editor" } else { "rp.start.hint" }).to_owned(), ASH),
        },
    };
    let small = (BODY_FACE, geo.px(18.0), 400);
    let line = c.fitted(&line, small, room_right - left);
    c.text(left, fm, &line, small, tone);
    let pixels: Vec<[u8; 4]> = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]).collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some(((w, h, pixels), hits))
}

/// What «Без сознания» says of now: being raised, else what came of a press, else the server's line
/// (the injury, who helps), else where the chat is.
fn downed_status(v: &RView) -> (String, Rgb) {
    use super::brand::{ASH, ORANGE_HI, PAPER};
    match (&v.raised_by, &v.note) {
        (Some(by), _) => (by.clone(), OK),
        (None, Some(note)) => (note.clone(), ORANGE_HI),
        (None, None) if !v.aid.is_empty() => (v.aid.clone(), PAPER),
        (None, None) => (t("rp.downed.chat").to_owned(), ASH),
    }
}

/// `text` on two lines at most, the second cut with «…» when there is more.
fn two_lines(c: &mut Canvas, text: &str, font: Font, room: f32) -> Vec<String> {
    let mut lines = c.wrap(text, font, room);
    if lines.len() > 2 {
        let rest = lines.split_off(1).join(" ");
        lines.push(c.fitted(&rest, font, room));
    }
    lines
}

/// «Без сознания» while the player is taken somewhere: a strip at the top edge with the time and
/// the server's line, the road clear under it. Nothing in it is pressed.
fn paint_carried(v: &RView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Hits)> {
    use super::brand::{self, ASH, BLACK, ORANGE, PAPER, RULE, Style};
    let mut c = Canvas::new(w, h, false)?;
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0);
    // At the top edge itself on a picture taller than 16:9.
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: 0.0, text: v.text };
    // Clear: an alpha of 0 is what the text's drawing leaves, read as opaque below.
    for p in c.px().chunks_exact_mut(4) {
        p.copy_from_slice(&[0, 0, 0, 1]);
    }
    let ready = v.can_hospital || v.left == 0;
    let (x0, y0) = (geo.x(480.0), geo.y(20.0));
    let (x1, y1) = (x0 + geo.s(960.0), y0 + geo.s(88.0));
    let mid = (y0 + y1) / 2.0;
    match v.style {
        Style::Stencil => {
            c.rect(x0, y0, x1, y1, BLACK, 1.0, true);
            c.rect(x0, y0, x1, y0 + geo.s(5.0), ORANGE, 1.0, true);
        }
        Style::State => {
            c.round_rect(x0, y0, x1, y1, geo.s(16.0), BLACK, 1.0);
            c.round_outline(x0, y0, x1, y1, geo.s(16.0), geo.s(2.0), ORANGE, 1.0);
        }
    }
    brand::icon(&mut c, "medic", x0 + geo.s(44.0), mid, geo.s(38.0), ORANGE, BLACK);
    let clock_font = match v.style {
        Style::Stencil => (STENCIL_FACE, geo.px(40.0), 400),
        Style::State => (TITLE_FACE, geo.px(34.0), 800),
    };
    let cx = x0 + geo.s(82.0);
    c.text(cx, y0 + geo.s(37.0), &clock_of(v.left), clock_font, if ready { OK } else { ORANGE });
    let until_font = (HEAD_FACE, geo.px(13.0), 700);
    let until = t(if ready { "rp.downed.ready" } else { "rp.downed.until" }).to_uppercase();
    let until = c.fitted(&until, until_font, geo.s(170.0));
    c.text(cx, y0 + geo.s(69.0), &until, until_font, ASH);
    let rule = x0 + geo.s(266.0);
    c.rect(rule, y0 + geo.s(20.0), rule + geo.s(2.0), y1 - geo.s(16.0), RULE, 1.0, true);
    // The server's line, else the window's title.
    let (line, tone) = match (&v.raised_by, v.aid.is_empty()) {
        (Some(by), _) => (by.as_str(), OK),
        (None, false) => (v.aid.as_str(), PAPER),
        (None, true) => (t("rp.downed.title"), PAPER),
    };
    let font = (BODY_FACE, geo.px(20.0), 600);
    let (left, right) = (rule + geo.s(24.0), x1 - geo.s(24.0));
    let lines = two_lines(&mut c, line, font, right - left);
    let top = mid + geo.s(2.0) - geo.s(13.0) * (lines.len().max(1) - 1) as f32;
    for (j, line) in lines.iter().enumerate() {
        c.text(left, top + geo.s(26.0) * j as f32, line, font, tone);
    }
    let pixels: Vec<[u8; 4]> = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]).collect();
    Some(((w, h, pixels), Vec::new()))
}

/// «Без сознания» in LinkoArts RP's own look ([`super::brand`]): style A, a black plate under an
/// orange band with the time large in orange and square buttons along its foot; style C, an orange
/// plate for a head, the time in a ring and rounded buttons.
fn paint_downed(v: &RView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Hits)> {
    use super::brand::{self, ASH, BLACK, ORANGE, ORANGE_HI, PAPER, PICKED, PLATE, RULE, Style};
    let mut c = Canvas::new(w, h, false)?;
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0);
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: (h as f32 - 1080.0 * k) / 2.0, text: v.text };
    // The game under the window, darkened, red at the edges.
    {
        let (fw, fh) = (w as f32, h as f32);
        let px = c.px();
        for (i, p) in px.chunks_exact_mut(4).enumerate() {
            let (x, y) = ((i % w as usize) as f32 / fw - 0.5, (i / w as usize) as f32 / fh - 0.5);
            let edge = ((x * x + y * y).sqrt() * 2.0).clamp(0.0, 1.0);
            let red = mix_rgb(BLACK, (0x5A, 0x0E, 0x16), edge * edge);
            p.copy_from_slice(&[red.2, red.1, red.0, (140.0 + 80.0 * edge) as u8]);
        }
    }
    let ready = v.can_hospital || v.left == 0;
    let clock = clock_of(v.left);
    let part = (v.left as f32 / 180.0_f32.max(v.left as f32)).clamp(0.0, 1.0);
    let text = tf("rp.downed.text", &[&super::player::grouped(v.prices.0), &super::player::grouped(v.prices.1)]);
    let (status, tone) = downed_status(v);
    let list = buttons(v);
    let mut hits: Hits = Vec::new();
    let body = (BODY_FACE, geo.px(21.0), 400);
    let small = (BODY_FACE, geo.px(19.0), 400);
    let tag = t("rp.brand.tag");
    match v.style {
        Style::Stencil => {
            let (ww, wh) = (860.0, 500.0);
            let (x0, y0) = (geo.x((1920.0 - ww) / 2.0), geo.y((1080.0 - wh) / 2.0));
            let (x1, y1) = (x0 + geo.s(ww), y0 + geo.s(wh));
            c.rect(x0, y0, x1, y1, BLACK, 1.0, true);
            c.rect(x0, y0, x1, y0 + geo.s(8.0), ORANGE, 1.0, true);
            let pad = geo.s(40.0);
            let (left, right) = (x0 + pad, x1 - pad);
            // The head: the medic's cross, the title in capitals, the server's tag.
            let hy = y0 + geo.s(62.0);
            brand::icon(&mut c, "medic", left + geo.s(20.0), hy, geo.s(40.0), ORANGE, BLACK);
            c.text(left + geo.s(56.0), hy, &t("rp.downed.title").to_uppercase(), (STENCIL_FACE, geo.px(44.0), 400), PAPER);
            let tag_font = (HEAD_FACE, geo.px(15.0), 700);
            let tw = c.width(tag, tag_font) + geo.s(20.0);
            c.rect(right - tw, hy - geo.s(14.0), right, hy + geo.s(14.0), ORANGE, 1.0, true);
            c.text(right - tw + geo.s(10.0), hy, tag, tag_font, BLACK);
            // The time, large; what it is the time to, under it.
            let ty = y0 + geo.s(160.0);
            c.text(left, ty, &clock, (STENCIL_FACE, geo.px(110.0), 400), if ready { OK } else { ORANGE });
            let until = if ready { t("rp.downed.ready") } else { t("rp.downed.until") };
            c.text_right(right, ty + geo.s(30.0), &until.to_uppercase(), (HEAD_FACE, geo.px(18.0), 700), ASH);
            // The bar of the time, square.
            let (by0, by1) = (ty + geo.s(70.0), ty + geo.s(78.0));
            c.rect(left, by0, right, by1, RULE, 1.0, true);
            if part > 0.0 {
                c.rect(left, by0, left + (right - left) * part, by1, ORANGE, 1.0, true);
            }
            let mut y = by1 + geo.s(34.0);
            for line in c.wrap(&text, body, right - left).into_iter().take(3) {
                c.text(left, y, &line, body, (0xC9, 0xC4, 0xBA));
                y += geo.s(30.0);
            }
            for (j, line) in two_lines(&mut c, &status, small, right - left).iter().enumerate() {
                c.text(left, y + geo.s(6.0) + geo.s(25.0) * j as f32, line, small, tone);
            }
            // The buttons: the plate's foot, edge to edge, the main one orange.
            let (fy0, fy1) = (y1 - geo.s(76.0), y1);
            c.rect(x0, fy0 - geo.s(2.0), x1, fy0, RULE, 1.0, true);
            let n = list.len().max(1) as f32;
            let bw = (x1 - x0) / n;
            let font = (HEAD_FACE, geo.px(21.0), 700);
            for (j, (place, label, main, live)) in list.iter().enumerate() {
                let bx0 = x0 + bw * j as f32;
                let bx1 = bx0 + bw;
                let focused = v.focus == *place;
                let fill = match (*main && *live, focused) {
                    (true, true) => ORANGE_HI,
                    (true, false) => ORANGE,
                    (false, true) => PICKED,
                    (false, false) => BLACK,
                };
                c.rect(bx0, fy0, bx1, fy1, fill, 1.0, true);
                if j > 0 {
                    c.rect(bx0 - geo.s(1.0), fy0, bx0 + geo.s(1.0), fy1, RULE, 1.0, true);
                }
                if focused && !*main {
                    c.rect(bx0, fy0, bx0 + geo.s(6.0), fy1, ORANGE, 1.0, true);
                }
                let ink = if *main && *live { BLACK } else if *live { PAPER } else { ASH };
                // The call is the medic's, the other the hospital's (`buttons`: 0 and 1).
                let icon = if *place == 0 { "medic" } else { "hosp" };
                let label = label.to_uppercase();
                let room = bw - geo.s(96.0);
                let label = c.fitted(&label, font, room);
                let lw = c.width(&label, font) + geo.s(36.0);
                let lx = bx0 + (bw - lw) / 2.0;
                brand::icon(&mut c, icon, lx + geo.s(12.0), (fy0 + fy1) / 2.0, geo.s(24.0), ink, fill);
                c.text(lx + geo.s(36.0), (fy0 + fy1) / 2.0, &label, font, ink);
                hits.push(([bx0, fy0, bx1, fy1], Spot::Place(*place)));
            }
        }
        Style::State => {
            let (ww, wh) = (820.0, 470.0);
            let (x0, y0) = (geo.x((1920.0 - ww) / 2.0), geo.y((1080.0 - wh) / 2.0));
            let (x1, y1) = (x0 + geo.s(ww), y0 + geo.s(wh));
            let r = geo.s(18.0);
            c.round_rect(x0, y0, x1, y1, r, (0x0D, 0x0D, 0x0E), 1.0);
            // The orange plate of the head, its lower corners square.
            let hy1 = y0 + geo.s(76.0);
            c.round_rect(x0, y0, x1, hy1, r, ORANGE, 1.0);
            c.rect(x0, hy1 - r, x1, hy1, ORANGE, 1.0, true);
            let pad = geo.s(34.0);
            let (left, right) = (x0 + pad, x1 - pad);
            let hm = (y0 + hy1) / 2.0;
            brand::icon(&mut c, "medic", left + geo.s(16.0), hm, geo.s(32.0), BLACK, ORANGE);
            c.text(left + geo.s(46.0), hm, &t("rp.downed.title").to_uppercase(), (TITLE_FACE, geo.px(32.0), 800), BLACK);
            c.text_right(right, hm, tag, (HEAD_FACE, geo.px(15.0), 700), BLACK);
            // The time in a ring: orange while it runs, empty when the hospital may be had.
            let (rx, ry, rr, rt) = (left + geo.s(80.0), hy1 + geo.s(118.0), geo.s(74.0), geo.s(14.0));
            c.ring(rx, ry, rr, rt, RULE);
            if part > 0.0 {
                let tone = if ready { OK } else { ORANGE };
                c.shape((rx - rr - rt, ry - rr - rt, rx + rr + rt, ry + rr + rt), tone, 1.0, true, |px, py| {
                    let a = ((px - rx).atan2(-(py - ry)) / std::f32::consts::TAU).rem_euclid(1.0);
                    let ring = (((px - rx).powi(2) + (py - ry).powi(2)).sqrt() - rr).abs() - rt / 2.0;
                    if a <= part { ring } else { 1.0 }
                });
            }
            let cf = (TITLE_FACE, geo.px(36.0), 800);
            let cw = c.width(&clock, cf);
            c.text(rx - cw / 2.0, ry, &clock, cf, if ready { OK } else { PAPER });
            let tx = rx + rr + geo.s(40.0);
            let until = if ready { t("rp.downed.ready") } else { t("rp.downed.until") };
            c.text(tx, ry - geo.s(70.0), &until.to_uppercase(), (HEAD_FACE, geo.px(16.0), 700), ORANGE);
            let mut y = ry - geo.s(36.0);
            for line in c.wrap(&text, body, right - tx).into_iter().take(4) {
                c.text(tx, y, &line, body, (0xC9, 0xC4, 0xBA));
                y += geo.s(29.0);
            }
            // The buttons, side by side, rounded; the main one orange.
            let (fy0, fy1) = (y1 - geo.s(108.0), y1 - geo.s(40.0));
            let lines = two_lines(&mut c, &status, small, right - left);
            for (j, line) in lines.iter().rev().enumerate() {
                c.text(left, fy0 - geo.s(26.0) - geo.s(25.0) * j as f32, line, small, tone);
            }
            let gap = geo.s(14.0);
            let n = list.len().max(1) as f32;
            let bw = (right - left - gap * (n - 1.0)) / n;
            let font = (HEAD_FACE, geo.px(20.0), 700);
            for (j, (place, label, main, live)) in list.iter().enumerate() {
                let bx0 = left + (bw + gap) * j as f32;
                let bx1 = bx0 + bw;
                let focused = v.focus == *place;
                let fill = match (*main && *live, focused) {
                    (true, true) => ORANGE_HI,
                    (true, false) => ORANGE,
                    (false, true) => PICKED,
                    (false, false) => PLATE,
                };
                c.round_rect(bx0, fy0, bx1, fy1, geo.s(12.0), fill, if *live { 1.0 } else { 0.6 });
                if focused {
                    c.round_outline(bx0 - geo.s(2.0), fy0 - geo.s(2.0), bx1 + geo.s(2.0), fy1 + geo.s(2.0), geo.s(14.0), geo.s(2.0), ORANGE, 0.9);
                }
                let ink = if *main && *live { BLACK } else if *live { PAPER } else { ASH };
                let mid = (fy0 + fy1) / 2.0;
                brand::icon(&mut c, if *place == 0 { "medic" } else { "hosp" }, bx0 + geo.s(34.0), mid, geo.s(26.0), ink, fill);
                let label = c.fitted(label, font, bw - geo.s(72.0));
                c.text(bx0 + geo.s(60.0), mid, &label, font, ink);
                hits.push(([bx0, fy0, bx1, fy1], Spot::Place(*place)));
            }
        }
    }
    let pixels: Vec<[u8; 4]> = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]).collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some(((w, h, pixels), hits))
}

/// Style A's face for a title and the time: narrow and heavy, as a stencil's letters.
pub(super) const STENCIL_FACE: &str = "Impact";

/// The passport as a card: its number large, the name, the date of birth and the sex.
#[allow(clippy::too_many_arguments)]
pub(super) fn paint_passport(c: &mut Canvas, geo: Geo, x0: f32, y0: f32, x1: f32, name: &str, passport: &str, born: &str, female: Option<bool>) -> f32 {
    // In the colours of the picture it is painted in (`brand::set_pal`: Home's, the RP window's).
    let pal = super::brand::pal();
    let y1 = y0 + geo.s(200.0);
    c.round_rect(x0, y0, x1, y1, geo.s(18.0), pal.card, 1.0);
    c.gradient(x0 + geo.s(1.0), y0 + geo.s(1.0), x1 - geo.s(1.0), y0 + geo.s(56.0), pal.card_head, pal.card);
    c.round_outline(x0, y0, x1, y1, geo.s(18.0), geo.s(1.0), pal.accent_fg, 0.35);
    let pad = geo.s(24.0);
    let head = (HEAD_FACE, geo.px(15.0), 700);
    c.text(x0 + pad, y0 + geo.s(30.0), &t("rp.passport.head").to_uppercase(), head, pal.accent_fg);
    let number = if passport.is_empty() { "—".to_owned() } else { format!("№ {}", passport_text(passport)) };
    c.text_right(x1 - pad, y0 + geo.s(30.0), &number, (HEAD_FACE, geo.px(22.0), 600), pal.fg);
    // The photo's place, the initials in it.
    let (px0, py0) = (x0 + pad, y0 + geo.s(72.0));
    let ps = geo.s(104.0);
    c.round_rect(px0, py0, px0 + ps * 0.8, py0 + ps, geo.s(10.0), pal.photo, 1.0);
    let ini = super::player::initials(name);
    let ini_font = (HEAD_FACE, geo.px(30.0), 600);
    let iw = c.width(&ini, ini_font);
    c.text(px0 + (ps * 0.8 - iw) / 2.0, py0 + ps / 2.0, &ini, ini_font, pal.accent_fg);
    let tx = px0 + ps * 0.8 + geo.s(24.0);
    let label = (BODY_FACE, geo.px(15.0), 400);
    let value = (HEAD_FACE, geo.px(22.0), 600);
    let room = x1 - pad - tx;
    let name = c.fitted(name, value, room);
    c.text(tx, py0 + geo.s(10.0), t("rp.passport.name"), label, pal.dim);
    c.text(tx, py0 + geo.s(36.0), &name, value, pal.fg);
    c.text(tx, py0 + geo.s(70.0), t("rp.passport.born"), label, pal.dim);
    let born = if born.is_empty() { "—".to_owned() } else { born_text(born) };
    c.text(tx, py0 + geo.s(96.0), &born, value, pal.fg);
    let sx = tx + room * 0.55;
    c.text(sx, py0 + geo.s(70.0), t("rp.passport.sex"), label, pal.dim);
    let sex = match female {
        Some(true) => t("rp.create.female"),
        Some(false) => t("rp.create.male"),
        None => "—",
    };
    c.text(sx, py0 + geo.s(96.0), sex, value, pal.fg);
    y1
}

/// The jail's band, 760 wide, for an output `h` high.
fn paint_band(title: &str, reason: &str, raising: bool, text: f32, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let k = h as f32 / 1080.0;
    let geo = Geo { k, ox: 0.0, oy: 0.0, text };
    let (pw, ph) = (geo.s(760.0).ceil() as u32, geo.s(if reason.is_empty() { 64.0 } else { 92.0 }).ceil() as u32);
    let mut c = Canvas::new(pw, ph, false)?;
    let (w, hh) = (pw as f32, ph as f32);
    // The jail red; a raising green, with a cross.
    let (ground, tone, icon) = if raising { ((0x14, 0x2A, 0x22), OK, "cross") } else { ((0x2A, 0x16, 0x1A), BAD, "shield") };
    c.round_rect(0.0, 0.0, w, hh, geo.s(16.0), ground, 0.96);
    c.round_outline(0.0, 0.0, w, hh, geo.s(16.0), geo.s(1.5), tone, 0.7);
    let tile = geo.s(40.0);
    let (tx, ty) = (geo.s(14.0), (hh - tile) / 2.0);
    c.round_rect(tx, ty, tx + tile, ty + tile, geo.s(10.0), tone, 0.2);
    super::icons::draw(&mut c, icon, tx + tile / 2.0, ty + tile / 2.0, tile * 0.55, tone);
    let x = tx + tile + geo.s(16.0);
    let room = w - x - geo.s(16.0);
    let title_font = (HEAD_FACE, geo.px(22.0), 600);
    let title = c.fitted(title, title_font, room);
    if reason.is_empty() {
        c.text(x, hh / 2.0, &title, title_font, FG);
    } else {
        c.text(x, geo.s(30.0), &title, title_font, FG);
        let line = c.fitted(&tf("rp.jail.reason", &[&reason]), (BODY_FACE, geo.px(18.0), 400), room);
        c.text(x, geo.s(62.0), &line, (BODY_FACE, geo.px(18.0), 400), (0xE0, 0xC8, 0xCA));
    }
    let px: Vec<[u8; 4]> = c.px().chunks_exact(4).map(|p| if p[3] == 0 && (p[0] | p[1] | p[2]) == 0 { [0, 0, 0, 0] } else { [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }] }).collect();
    Some((pw, ph, px))
}

#[cfg(test)]
mod tests {
    use super::*;
    use super::super::super::menu::linkomods::{Account, RpOffer};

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

    fn lobby(rp: Rp) -> Lobby {
        Lobby {
            state: "connected".into(),
            in_world: Some(true),
            account: Some(Account { accounts: "required".into(), signed_in: "Linko".into(), ..Account::default() }),
            rp: Some(rp),
            ..Lobby::default()
        }
    }

    fn ascii(vk: u8, shift: bool) -> Option<char> {
        match vk {
            0x41..=0x5A if shift => Some(vk as char),
            0x41..=0x5A => Some((vk as char).to_ascii_lowercase()),
            _ => None,
        }
    }

    #[test]
    fn a_name_is_two_to_sixteen_letters_of_one_alphabet_and_the_date_is_a_real_one() {
        assert_eq!(name_fault("Иван"), None);
        assert_eq!(name_fault("John"), None);
        assert_eq!(name_fault(""), Some("rp.create.fault.empty"));
        assert_eq!(name_fault("Я"), Some("rp.create.fault.length"));
        assert_eq!(name_fault("Абвгдеёжзийклмноп"), Some("rp.create.fault.length"), "17 letters");
        assert_eq!(name_fault("Абвгдеёж-зийклмно"), None, "16 letters and the hyphen");
        assert_eq!(name_fault("Анна-Мария-Луиза"), Some("rp.create.fault.letters"), "one hyphen only");
        assert_eq!(name_fault("Ivан"), Some("rp.create.fault.mixed"));
        assert_eq!(name_fault("Ivan2"), Some("rp.create.fault.letters"));
        assert_eq!(name_fault("Анна-Мария"), None);
        assert_eq!(name_fault("O'Neil"), Some("rp.create.fault.letters"), "the server takes no «'»");
        assert_eq!(name_fault("-Анна"), Some("rp.create.fault.letters"));
        assert_eq!(name_fault("Ан--на"), Some("rp.create.fault.letters"));
        assert_eq!(name_case("анна-мария"), "Анна-Мария");
        assert_eq!(born_iso("12051990").as_deref(), Some("1990-05-12"));
        assert_eq!(born_iso("29022000").as_deref(), Some("2000-02-29"));
        assert_eq!(born_iso("29021900"), None, "1900 is not a leap year");
        assert_eq!(born_iso("31041990"), None);
        assert_eq!(born_iso("1205199"), None);
        assert_eq!(name_case("иВАН"), "Иван");
        assert_eq!(passport_text("123456"), "123\u{a0}456");
        assert_eq!(born_text("1990-05-12"), "12.05.1990");
        assert_eq!(clock_of(134), "2:14");
        assert_eq!(clock_of(750), "12:30");
        // The names of two alphabets: the last name says so.
        let w = Win { first: "Ivan".into(), last: "Петров".into(), born: "12051990".into(), female: Some(false), ..Win::default() };
        assert_eq!(faults(&w)[1].as_deref(), Some(t("rp.create.fault.same")));
    }

    #[test]
    fn the_new_character_window_opens_by_itself_is_typed_checked_and_made() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        let need = Rp { need_char: true, ..Rp::default() };
        // Before the lobby too: the mod writes `[rp]` while it signs in, the greeting not answered
        // (it shows only in the lobby, which the server keeps until the character is made).
        let mut before = lobby(need.clone());
        before.state = "connecting".into();
        before.account.as_mut().unwrap().welcome = true;
        poll(&mut s, Some(&before), now);
        assert!(s.menu.look.rp.due);
        s.menu.look.rp.due = false;
        // Not while the greeting waits.
        let mut greeting = lobby(need.clone());
        greeting.account.as_mut().unwrap().welcome = true;
        poll(&mut s, Some(&greeting), now);
        assert!(!s.menu.look.rp.due);
        poll(&mut s, Some(&lobby(need.clone())), now);
        assert!(s.menu.look.rp.due && s.menu.look.rp.face == Face::Create);
        open(&mut s);
        // «Далее» with nothing typed: each field says what is missing, nothing is sent.
        s.menu.look.rp.focus = GO;
        assert!(keys_with(&mut s, &[0x0D], false, ascii, now));
        assert_eq!(s.menu.look.rp.focus, FIRST);
        assert!(s.menu.look.rp.asked.is_none());
        assert!(faults(&s.menu.look.rp).iter().all(Option::is_some));
        // «ivan», Tab, «petrov», Tab, the date (the focus moves on by itself), «Ж».
        keys_with(&mut s, &[0x49, 0x56, 0x41, 0x4E, 0x09, 0x50, 0x45, 0x54, 0x52, 0x4F, 0x56, 0x09], false, ascii, now);
        assert_eq!((s.menu.look.rp.first.as_str(), s.menu.look.rp.last.as_str()), ("Ivan", "Petrov"));
        keys_with(&mut s, &[0x31, 0x32, 0x30, 0x35, 0x31, 0x39, 0x39, 0x30], false, ascii, now);
        assert_eq!(s.menu.look.rp.focus, SEX);
        keys_with(&mut s, &[0x27], false, ascii, now);
        assert_eq!(s.menu.look.rp.female, Some(true));
        assert!(faults(&s.menu.look.rp).iter().all(Option::is_none));
        // Esc shuts it; it comes back a minute later.
        keys_with(&mut s, &[0x1B], false, ascii, now);
        assert!(!s.menu.look.rp.open);
        s.menu.look.rp.due = false;
        poll(&mut s, Some(&lobby(need.clone())), now + Duration::from_secs(10));
        assert!(!s.menu.look.rp.due);
        poll(&mut s, Some(&lobby(need.clone())), now + AGAIN_AFTER);
        assert!(s.menu.look.rp.due);
        assert_eq!(s.menu.look.rp.first, "Ivan", "what was typed is kept");
        // The server's refusal in plain words, then the character made: its passport.
        open(&mut s);
        s.menu.look.rp.asked = Some((7, "rp_char_create", now));
        poll(&mut s, Some(&lobby(Rp { answer: "7:rp_char_create:error:name_taken".into(), ..need.clone() })), now);
        assert_eq!(s.menu.look.rp.note.as_deref(), Some(t("rp.refused.name_taken")));
        s.menu.look.rp.asked = Some((8, "rp_char_create", now));
        let made = Rp { passport: "123456".into(), first_name: "Ivan".into(), last_name: "Petrov".into(), answer: "8:rp_char_create:ok".into(), ..Rp::default() };
        poll(&mut s, Some(&lobby(made.clone())), now);
        assert_eq!((s.menu.look.rp.face, s.menu.look.rp.passport.as_str()), (Face::Created, "123456"));
        let v = view(&s, Some(&made), now);
        assert_eq!(v.name, "Ivan Petrov");
        assert!(paint(&v, 1920, 1080).is_some());
    }

    #[test]
    fn knocked_out_the_window_counts_down_and_says_what_it_cost_after() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        let base = Rp { passport: "123456".into(), life_end: "3:medic:300".into(), ..Rp::default() };
        poll(&mut s, Some(&lobby(base.clone())), now);
        assert!(!s.menu.look.rp.due);
        let down = Rp { downed: true, life_left_s: 180, medic_price: Some(300), hospital_price: Some(600), ..base.clone() };
        poll(&mut s, Some(&lobby(down.clone())), now);
        assert!(s.menu.look.rp.due && s.menu.look.rp.face == Face::Downed);
        open(&mut s);
        assert_eq!(left_now(&s.menu.look.rp, now + Duration::from_secs(46)), 134);
        let v = view(&s, Some(&down), now + Duration::from_secs(46));
        assert_eq!(buttons(&v)[1].1, tf("rp.downed.hospital_in", &[&"2:14"]));
        assert!(!buttons(&v)[1].3, "not before the time is up");
        // Enter on «В больницу» too soon: said, not sent.
        s.menu.look.rp.focus = 1;
        keys_with(&mut s, &[0x0D], false, ascii, now + Duration::from_secs(46));
        assert!(s.menu.look.rp.asked.is_none());
        assert!(s.menu.look.rp.note.is_some());
        // Esc does not shut it.
        keys_with(&mut s, &[0x1B], false, ascii, now);
        assert!(s.menu.look.rp.open);
        // Time up: the hospital at its price.
        poll(&mut s, Some(&lobby(Rp { life_left_s: 0, can_hospital: true, ..down.clone() })), now + Duration::from_secs(180));
        let v = view(&s, Some(&down), now + Duration::from_secs(180));
        assert_eq!(buttons(&v)[1].1, tf("rp.downed.hospital", &[&"600"]));
        assert!(paint(&v, 1920, 1080).is_some());
        // Raised in the hospital: what it cost.
        poll(&mut s, Some(&lobby(Rp { life_end: "4:hospital:600".into(), ..base.clone() })), now + Duration::from_secs(181));
        assert_eq!(s.menu.look.rp.face, Face::Result);
        let (title, text, _) = s.menu.look.rp.result.clone().unwrap();
        assert_eq!(title, t("rp.result.hospital"));
        assert_eq!(text, tf("rp.result.paid", &[&"600"]));
        assert!(!tick(&mut s, now + Duration::from_secs(181) + RESULT_FOR));
        assert!(!s.menu.look.rp.open && s.menu.look.rp.shut_self, "the result goes by itself, the menu with it");
    }

    #[test]
    fn knocked_out_the_window_alone_says_who_raises_and_is_a_strip_while_carried() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        let after = |secs| now + Duration::from_secs(secs);
        let aid = |text: &str, carried| {
            let mut rp = Rp { downed: true, life_left_s: 180, carried, ..Rp::default() };
            assert!(rp.ems.rp_key("aid_text", text.to_owned()));
            rp
        };
        poll(&mut s, Some(&lobby(aid("Травма туловища, тяжёлая.", 0))), now);
        assert!(!says_aid(&s), "the window is not open yet: the mod's line stays");
        open(&mut s);
        assert!(says_aid(&s));
        let status = |s: &State| downed_status(&view(s, None, now)).0;
        assert_eq!(status(&s), "Травма туловища, тяжёлая.");
        // Raised: in the window, not at the top as well; the chat over it: at the top.
        let reviving = Some(linkomods::RpReviving { uid: "1".into(), name: "Иван".into(), by: "5".into(), by_name: "Анна".into(), left_s: 7 });
        poll(&mut s, Some(&lobby(Rp { reviving, ..aid("Травма туловища, тяжёлая.", 0) })), now);
        assert_eq!(status(&s), tf("rp.reviving.me", &[&"Анна", &7]));
        assert_eq!(s.menu.look.rp.band, "");
        s.menu.look.rp.open = false;
        band(&mut s, now);
        assert!(s.menu.look.rp.band.starts_with(&tf("rp.reviving.me", &[&"Анна", &7])));
        s.menu.look.rp.open = true;
        // What a press came to stays its time, then the server's line is back.
        s.menu.look.rp.note = Some("Вызов отправлен".into());
        poll(&mut s, Some(&lobby(aid("Вам помогает Анна.", 0))), after(1));
        assert_eq!(status(&s), "Вызов отправлен");
        poll(&mut s, Some(&lobby(aid("Вам помогает Анна.", 0))), after(1) + NOTE_FOR);
        assert_eq!(status(&s), "Вам помогает Анна.");
        // On a stretcher: a strip, the middle of the picture clear, and Enter calls no one.
        poll(&mut s, Some(&lobby(aid("Вас везёт Анна.", 1))), after(20));
        let v = view(&s, None, after(20));
        let ((w, h, px), hits) = paint_with_hits(&v, 1280, 720).unwrap();
        assert!(hits.is_empty() && px[(h / 2 * w + w / 2) as usize][3] <= 1);
        assert_eq!(px[(40 * w + w / 2) as usize][3], 255, "the strip itself");
        assert!(!keys_with(&mut s, &[0x0D], false, ascii, after(20)));
        assert!(s.menu.look.rp.open && s.menu.look.rp.note.is_none() && !s.menu.look.rp.medic_called);
        // Set down again: the window; up: none of it is kept.
        poll(&mut s, Some(&lobby(aid("Вас везёт Анна.", 0))), after(21));
        assert!(!paint_with_hits(&view(&s, None, after(21)), 1280, 720).unwrap().1.is_empty());
        poll(&mut s, Some(&lobby(Rp::default())), after(22));
        assert!(!says_aid(&s) && s.menu.look.rp.aid.is_empty() && !s.menu.look.rp.carried);
    }

    fn near(uid: &str, name: &str, dist: f32, down: bool) -> RpNear {
        RpNear { uid: uid.into(), name: name.into(), dist: Some(dist), down: Some(down) }
    }

    #[test]
    fn near_a_player_the_acts_are_the_mods_orders_to_their_uid() {
        let mut w = Win { face: Face::Near, near: vec![near("u2", "Анна Смирнова", 2.0, true), near("u4", "Cid", 4.0, false)], ..Win::default() };
        // Anyone: the passport, three sums; lying: raise them; two near: the next one.
        assert_eq!(acts(&w), vec![Act::Passport, Act::Cash(100), Act::Cash(500), Act::Cash(1000), Act::Revive, Act::Next]);
        assert_eq!(act_order(Act::Passport, "u2"), Some(("rp_show_passport", vec![("uid", "u2".to_owned())])));
        assert_eq!(act_order(Act::Cash(500), "u2"), Some(("rp_give_cash", vec![("to", "u2".to_owned()), ("amount", "500".to_owned())])));
        assert_eq!(act_order(Act::Revive, "u2"), Some(("rp_revive", vec![("uid", "u2".to_owned())])));
        assert_eq!(act_order(Act::Next, "u2"), None);
        // The police's tablet: the cuffs, the escort, the car.
        w.police = true;
        w.cuffs = true;
        w.near_at = 1;
        assert_eq!(acts(&w), vec![Act::Passport, Act::Cash(100), Act::Cash(500), Act::Cash(1000), Act::Cuff, Act::Uncuff, Act::Escort, Act::Seat, Act::Next]);
        assert_eq!(act_order(Act::Escort, "u4"), Some(("rp_escort", vec![("uid", "u4".to_owned()), ("on", "1".to_owned())])));
        assert_eq!(places(&w), 9);
        // One near: no «next».
        w.near.truncate(1);
        w.near_at = 0;
        assert!(!acts(&w).contains(&Act::Next));
    }

    /// The cuffs are offered to whom the mod says (a ranger without the tablet too); with a reason
    /// wanted, the way to where it is typed is said and nothing is sent.
    #[test]
    fn the_cuffs_are_offered_by_right_and_a_reason_is_asked_for_in_home() {
        let _g = crate::settings::test_globals();
        let rp = |keys: &str| linkomods::tests_parse(&format!("state=connected\n[account]\nserver=RP\n[rp]\npassport=123456\n{keys}")).rp.unwrap();
        assert!(cuffs_right(&rp("cuff_right=1\n")) && !cuffs_right(&rp("tablet=1\ncuff_right=0\n")));
        assert!(cuffs_right(&rp("tablet=1\n")) && !cuffs_right(&rp("")), "a mod that does not say: the tablet's");

        let mut s = state();
        let w = Win { open: true, face: Face::Near, near: vec![near("u2", "Анна", 1.0, false)], cuffs: true, reasons: vec!["u2".into()], ..Win::default() };
        let list = acts(&w);
        assert!(list.contains(&Act::Uncuff) && !list.contains(&Act::Escort), "without the tablet no escort");
        let focus = list.iter().position(|a| *a == Act::Uncuff).unwrap();
        s.menu.look.rp = Win { focus, ..w };
        press_near(&mut s, Instant::now());
        assert_eq!(s.menu.look.rp.note.as_deref(), Some(t("rp.near.uncuff.reason")));
        assert!(s.menu.look.rp.asked.is_none(), "nothing was sent");
    }

    #[test]
    fn cash_offered_is_waited_for_as_long_as_the_player_has_to_take_it() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        let here = lobby(Rp { passport: "123456".into(), near: vec![near("u2", "Анна", 2.0, false)], ..Rp::default() });
        let asked = |cmd| Win { open: true, face: Face::Near, near: vec![near("u2", "Анна", 2.0, false)], asked: Some((7, cmd, now)), ..Win::default() };
        // The server takes the offer back after 30 s and the mod says so within 40 s: no «Сервер не
        // ответил» before that.
        s.menu.look.rp = asked("rp_give_cash");
        poll(&mut s, Some(&here), now + Duration::from_secs(40));
        assert!(s.menu.look.rp.asked.is_some() && s.menu.look.rp.note.is_none());
        poll(&mut s, Some(&here), now + OFFER_WAIT);
        assert_eq!((s.menu.look.rp.asked, s.menu.look.rp.note.as_deref()), (None, Some(t("rp.refused.timeout"))));
        // Another order of the window's is given up on sooner.
        s.menu.look.rp = asked("rp_show_passport");
        poll(&mut s, Some(&here), now + ANSWER_WAIT);
        assert_eq!((s.menu.look.rp.asked, s.menu.look.rp.note.as_deref()), (None, Some(t("rp.refused.timeout"))));
    }

    #[test]
    fn a_places_act_makes_way_for_the_page_it_opens() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let atm = Some(["atm_3".to_owned(), "bank".to_owned(), "Банкомат".to_owned(), "Деньги и счёт".to_owned()]);
        let asked = |cmd| Some((7, cmd, Instant::now()));
        // The place's act is waiting for its answer: the window goes, with what it asked.
        s.menu.look.rp = Win { open: true, face: Face::Near, place: atm.clone(), asked: asked("rp_place_use"), ..Win::default() };
        assert!(made_way(&mut s));
        assert!(!s.menu.look.rp.open && s.menu.look.rp.asked.is_none() && s.menu.look.rp.place.is_none());
        assert!(!made_way(&mut s), "shut already");
        // Another order of the window's, or another window: it stays.
        s.menu.look.rp = Win { open: true, face: Face::Near, near: vec![near("u2", "Анна", 2.0, false)], asked: asked("rp_give_cash"), ..Win::default() };
        assert!(!made_way(&mut s) && s.menu.look.rp.open);
        s.menu.look.rp = Win { open: true, face: Face::Downed, ..Win::default() };
        assert!(!made_way(&mut s) && s.menu.look.rp.open);
    }

    #[test]
    fn at_a_place_its_act_comes_first_then_the_players_near() {
        let atm = || Some(["atm_3".to_owned(), "bank".to_owned(), "Банкомат".to_owned(), "Деньги и счёт".to_owned()]);
        let mut w = Win { face: Face::Near, place: atm(), near: vec![near("u2", "Анна", 2.0, false)], ..Win::default() };
        assert_eq!(acts(&w), vec![Act::Use, Act::People]);
        assert_eq!(act_face(&w, Act::Use), ("cash", "Деньги и счёт".to_owned()));
        assert_eq!(act_order(Act::Use, "atm_3"), Some(("rp_place_use", vec![("id", "atm_3".to_owned())])));
        assert_eq!(kind_icon("job"), "wrench");
        // No one near: the place's act alone.
        w.near.clear();
        assert_eq!(acts(&w), vec![Act::Use]);
        // «Игроки рядом» turns the window to the players.
        let _g = crate::settings::test_globals();
        let mut s = state();
        s.menu.look.rp = Win { open: true, face: Face::Near, place: atm(), near: vec![near("u2", "Анна", 2.0, false)], focus: 1, ..Win::default() };
        assert!(keys_with(&mut s, &[0x0D], false, ascii, Instant::now()));
        assert!(s.menu.look.rp.place.is_none() && s.menu.look.rp.open);
        assert_eq!(acts(&s.menu.look.rp)[0], Act::Passport);
    }

    fn start() -> RpStart {
        RpStart {
            slots: vec![("1".into(), "Иван Петров".into(), "crime".into(), true), ("2".into(), String::new(), "state".into(), false)],
            char_slot: "2".into(),
            char_role: "state".into(),
            spawns: vec![
                ["visa", "Рабочая виза", "Аэропорт Вайс-Сити, выход «Прибытие»", "Госслужащий в командировке: город ждёт по делу.", "crest"].map(str::to_owned),
                ["tourist", "Турист", "Паром, туристический остров", "Приехал отдохнуть — и решил остаться.", "bag"].map(str::to_owned),
                ["slums", "Бедолага из трущоб", "Трущобы", "Из грязи в князи: трейлер, замок из ломбарда и своя история.", "house"].map(str::to_owned),
            ],
            bases: vec![("mandy".into(), "Мэнди".into(), "f".into(), true), ("kate".into(), "Кейт".into(), "f".into(), false), ("artem".into(), "Артём".into(), "m".into(), true)],
            wardrobe: vec![["top_tee", "Футболка", "top"].map(str::to_owned), ["legs_jeans", "Джинсы", "legs"].map(str::to_owned), ["shoes_kicks", "Кеды", "shoes"].map(str::to_owned), ["hat_cap", "Кепка", "hat"].map(str::to_owned)],
            tattoos: vec![["arm_anchor", "Якорь", "arm"].map(str::to_owned), ["neck_star", "Звезда", "neck"].map(str::to_owned)],
            sex: "f".into(),
            ..RpStart::default()
        }
    }

    #[test]
    fn where_one_arrives_is_said_whole_and_the_cards_are_as_high_as_their_words() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        s.menu.look.rp = Win { open: true, face: Face::Story, start: start(), ..Win::default() };
        let mut v = view(&s, None, Instant::now());
        v.text = 1.0;
        for style in [super::super::brand::Style::Stencil, super::super::brand::Style::State] {
            v.style = style;
            let (_, hits) = paint_with_hits(&v, 1920, 1080).unwrap();
            assert_eq!(hits.len(), 3);
            // A card's room for words as painted: its width less the padding at both sides.
            let ([x0, y0, x1, y1], _) = hits[0];
            let mut c = Canvas::new(64, 64, false).unwrap();
            let geo = Geo { k: 1.0, ox: 0.0, oy: 0.0, text: 1.0 };
            let lines = two_lines(&mut c, &v.start.cards[0].2, (HEAD_FACE, geo.px(17.0), 700), (x1 - x0) * 1920.0 - 52.0);
            assert_eq!(lines.join(" "), "Аэропорт Вайс-Сити, выход «Прибытие»");
            let texts = c.wrap(&v.start.cards[2].3, (BODY_FACE, geo.px(19.0), 400), (x1 - x0) * 1920.0 - 52.0).len();
            let words = 26.0 + 140.0 + 34.0 + 24.0 + 27.0 * texts as f32;
            let high = (y1 - y0) * 1080.0;
            assert!(high >= words && high <= words + 60.0, "{high} for {words}");
        }
    }

    /// 0.49.7, 21.12: «Образ 6» picked and «Далее» said «Нужны верх, низ и обувь»: a whole look
    /// (the `look` slot) is the whole outfit.
    #[test]
    fn a_picked_whole_look_is_enough_for_the_clothes_step() {
        let p = |v: &[(&str, &str)]| v.iter().map(|(a, b)| (a.to_string(), b.to_string())).collect::<Vec<_>>();
        assert!(wear_enough(&p(&[("look", "6")])));
        assert!(wear_enough(&p(&[("top", "t"), ("legs", "l"), ("shoes", "s")])));
        assert!(!wear_enough(&p(&[("top", "t"), ("legs", "l")])));
        assert!(!wear_enough(&p(&[("hat", "h")])));
        assert!(!wear_enough(&[]));
        // A look goes to the mod as its own id, `look:6` (0.49.9 sent `look:look:6`, refused, 21.12).
        let w = Win { face: Face::Editor, start: RpStart { step: "clothes".into(), ..start() }, wear: p(&[("look", "look:6")]), ..Win::default() };
        assert_eq!(step_value(&w, "clothes"), "look:6");
    }

    #[test]
    fn the_editor_goes_by_its_steps_and_sends_what_is_picked() {
        let mut w = Win { face: Face::Editor, start: RpStart { step: "base".into(), ..start() }, ..Win::default() };
        // Only the sex picked: Мэнди and Кейт.
        assert_eq!(bases_of(&w.start).len(), 2);
        assert_eq!(places(&w), 2);
        w.start.step = "tattoo".into();
        w.tat_on = vec!["arm_anchor".into()];
        assert_eq!(places(&w), 3, "two tattoos and «Далее»");
        assert_eq!(step_value(&w, "tattoo"), "arm_anchor");
        w.start.step = "clothes".into();
        w.wear = vec![("top".into(), "top_tee".into()), ("legs".into(), "legs_jeans".into())];
        assert_eq!(step_value(&w, "clothes"), "top:top_tee,legs:legs_jeans");
        // Clothes: shoes are needed before «Далее» (no mod here: said under, nothing sent).
        let _g = crate::settings::test_globals();
        let mut s = state();
        s.menu.look.rp = Win { open: true, ..w };
        s.menu.look.rp.focus = 4;
        assert!(keys_with(&mut s, &[0x0D], false, ascii, Instant::now()));
        assert_eq!(s.menu.look.rp.note.as_deref(), Some(t("rp.start.wear.needed")));
        // Picking the shoes, then a second top in place of the first.
        s.menu.look.rp.focus = 2;
        keys_with(&mut s, &[0x0D], false, ascii, Instant::now());
        assert!(s.menu.look.rp.wear.contains(&("shoes".into(), "shoes_kicks".into())));
        // Esc does not shut the editor.
        keys_with(&mut s, &[0x1B], false, ascii, Instant::now());
        assert!(s.menu.look.rp.open);
        // A slot and an arrival are picked, not shut.
        s.menu.look.rp = Win { open: true, face: Face::Story, start: start(), ..Win::default() };
        keys_with(&mut s, &[0x1B], false, ascii, Instant::now());
        assert!(s.menu.look.rp.open);
        assert_eq!(places(&s.menu.look.rp), 3);
    }

    #[test]
    fn the_next_player_and_y_and_esc_on_the_acts() {
        let _g = crate::settings::test_globals();
        let now = Instant::now();
        let mut s = state();
        s.menu.look.rp = Win { open: true, face: Face::Near, near: vec![near("u2", "Анна", 2.0, false), near("u4", "Cid", 4.0, false)], ..Win::default() };
        // «Следующий рядом» is the last act, digit 5.
        assert!(keys_with(&mut s, &[0x35], false, ascii, now));
        assert_eq!((s.menu.look.rp.near_at, s.menu.look.rp.focus), (1, 0));
        assert!(s.menu.look.rp.open);
        // Y shuts it as it opened it.
        assert!(keys_with(&mut s, &[0x59], false, ascii, now));
        assert!(!s.menu.look.rp.open && s.menu.look.rp.near.is_empty());
        s.menu.look.rp = Win { open: true, face: Face::Near, near: vec![near("u2", "Анна", 2.0, false)], ..Win::default() };
        assert!(keys_with(&mut s, &[0x1B], false, ascii, now));
        assert!(!s.menu.look.rp.open);
    }

    /// The windows as the game would show them, into `LARP_MENU_SHOT` (a folder).
    #[test]
    #[ignore = "writes pictures; run with LARP_MENU_SHOT"]
    fn rp_pictures() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let dir = std::path::PathBuf::from(dir);
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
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
        let now = Instant::now();
        let mut s = state();
        let rp = Rp { first_name: "Иван".into(), last_name: "Петров".into(), born: "1990-05-12".into(), sex: "m".into(), passport: "123456".into(), ..Rp::default() };
        s.menu.look.rp = Win { open: true, face: Face::Create, focus: LAST, first: "Иван".into(), last: "Pe".into(), born: "120519".into(), checked: true, ..Win::default() };
        let mut v = view(&s, None, now);
        v.text = 1.0;
        save("rp-create", paint(&v, 1920, 1080).unwrap());
        s.menu.look.rp = Win { open: true, face: Face::Create, focus: FIRST, ..Win::default() };
        let mut v = view(&s, None, now);
        v.text = 1.0;
        save("rp-create-empty", paint(&v, 1920, 1080).unwrap());
        s.menu.look.rp = Win { open: true, face: Face::Created, passport: "123456".into(), ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-created", paint(&v, 1920, 1080).unwrap());
        v.note = Some("Редактор Modmee выключен. Лаунчер включает его на странице «Моды» — включите и перезапустите игру.".into());
        save("rp-created-note", paint(&v, 1920, 1080).unwrap());
        s.menu.look.rp = Win { open: true, face: Face::Downed, left: Some((134, now)), prices: (300, 600), medic_called: true, note: Some(t("rp.downed.medic_sent").into()), ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-downed", paint(&v, 1920, 1080).unwrap());
        s.menu.look.rp = Win { open: true, face: Face::Downed, left: Some((0, now)), can_hospital: true, prices: (300, 600), focus: 1, ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-downed-ready", paint(&v, 1920, 1080).unwrap());
        // LinkoArts RP's style C («Штат»), both faces again.
        v.style = super::super::brand::Style::State;
        save("rp-downed-ready-state", paint(&v, 1920, 1080).unwrap());
        s.menu.look.rp = Win { open: true, face: Face::Downed, left: Some((134, now)), prices: (300, 600), medic_called: true, note: Some(t("rp.downed.medic_sent").into()), ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        v.style = super::super::brand::Style::State;
        save("rp-downed-state", paint(&v, 1920, 1080).unwrap());
        // The server's line on two lines, in both styles; taken somewhere: the strip.
        s.menu.look.rp = Win { open: true, face: Face::Downed, left: Some((134, now)), prices: (300, 600), aid: "Травма туловища, тяжёлая. Медиков на службе нет: вас поднимет любой игрок рядом, или дождитесь времени и езжайте в больницу сами.".into(), ..Win::default() };
        for (name, carried) in [("rp-downed-aid", false), ("rp-carried", true)] {
            s.menu.look.rp.carried = carried;
            let mut v = view(&s, Some(&rp), now);
            v.text = 1.0;
            save(name, paint(&v, 1920, 1080).unwrap());
            v.style = super::super::brand::Style::State;
            save(&format!("{name}-state"), paint(&v, 1920, 1080).unwrap());
        }
        // «Взаимодействие», a policeman by two players, the first lying: A and C.
        s.menu.look.rp = Win { open: true, face: Face::Near, near: vec![near("u2", "Анна Смирнова", 2.0, true), near("u4", "Cid", 4.0, false)], police: true, focus: 1, ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-near", paint(&v, 1920, 1080).unwrap());
        v.style = super::super::brand::Style::State;
        v.note = Some(t("rp.near.done").into());
        save("rp-near-state", paint(&v, 1920, 1080).unwrap());
        // At an ATM with a player near.
        s.menu.look.rp = Win { open: true, face: Face::Near, place: Some(["atm_3".into(), "bank".into(), "Банкомат · Вайс-Сити Бич".into(), "Деньги и счёт".into()]), near: vec![near("u2", "Анна Смирнова", 2.0, false)], ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-place", paint(&v, 1920, 1080).unwrap());
        v.style = super::super::brand::Style::State;
        save("rp-place-state", paint(&v, 1920, 1080).unwrap());
        // The start: the slots, the arrival, the editor's steps.
        for (name, face, step, focus) in [("rp-slots", Face::Slots, "", 1), ("rp-story", Face::Story, "", 0), ("rp-edit-base", Face::Editor, "base", 0), ("rp-edit-clothes", Face::Editor, "clothes", 1), ("rp-edit-save", Face::Editor, "save", 1)] {
            s.menu.look.rp = Win { open: true, face, start: RpStart { step: step.into(), ..start() }, focus, first: "Анна".into(), last: "Смир".into(), born: "1205".into(), wear: vec![("top".into(), "top_tee".into())], ..Win::default() };
            let mut v = view(&s, Some(&rp), now);
            v.text = 1.0;
            save(name, paint(&v, 1920, 1080).unwrap());
            v.style = super::super::brand::Style::State;
            save(&format!("{name}-state"), paint(&v, 1920, 1080).unwrap());
        }
        s.menu.look.rp = Win { open: true, face: Face::Result, result: Some((t("rp.result.hospital").into(), tf("rp.result.paid", &[&"600"]), now)), ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-result", paint(&v, 1920, 1080).unwrap());
        s.menu.look.rp = Win { open: true, face: Face::Offer, focus: 1, offer: Some(RpOffer { id: "9".into(), kind: "cash".into(), from: "Анна Смирнова".into(), amount: 500, from_uid: "5".into(), left_s: Some(25) }), ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-offer", paint(&v, 1920, 1080).unwrap());
        save("rp-jail", paint_band(&tf("rp.jail.admin", &[&"12:30"]), "DM в зелёной зоне", false, 1.0, 1080).unwrap());
        save("rp-reviving", paint_band(&tf("rp.reviving.other", &[&"Анна Смирнова", &7]), "", true, 1.0, 1080).unwrap());
        // The guide, a trailer's page, the alarm: A and C.
        for (name, face, focus) in [("rp-guide", Face::Guide, 0), ("rp-shack", Face::Shack, 1), ("rp-alarm", Face::Alarm, 1)] {
            s.menu.look.rp = Win { open: true, face, focus, stay: stay_sample(), alarm_left: Some(64), ..Win::default() };
            let mut v = view(&s, Some(&rp), now);
            v.text = 1.0;
            save(name, paint(&v, 1920, 1080).unwrap());
            v.style = super::super::brand::Style::State;
            save(&format!("{name}-state"), paint(&v, 1920, 1080).unwrap());
        }
        larp_core::i18n::set_language(None);
    }

    /// The guide as the RP start's server sends it, a taken trailer with its owner asleep, a thing
    /// kept from one's old trailer, and one's own trailer broken into.
    fn stay_sample() -> RpStay {
        use linkomods::{RpGuide, RpHotel, RpShack};
        let hotel = |id: &str, name: &str, stars: u8, day: i64, free: i64, dist: f32| RpHotel { id: id.into(), name: name.into(), stars, day: Some(day), week: Some(day * 7), free: Some(free), dist: Some(dist) };
        RpStay {
            guide: Some(RpGuide {
                title: "Гид штата Леонида".into(),
                hello: "Добро пожаловать в Вайс-Сити. Я покажу, где переночевать и с чего начать.".into(),
                mark: "marbelle".into(),
                steps: vec![
                    ["sleep".into(), "Где переночевать".into(), "Ближайшие отели со свободными номерами — справа. Номер берут на неделю, платят сразу.".into()],
                    ["money".into(), "Деньги и связь".into(), "Наличные при себе, остальное в банке: банкоматы и отделения отмечены на карте.".into()],
                    ["city".into(), "Чем живёт город".into(), "Службы, бизнесы, суд и мэрия здесь держатся на людях. Посмотрите «Кем быть» в меню.".into()],
                    ["story".into(), "Ваша история".into(), "Никто не скажет, кем вам стать. Знакомьтесь, договаривайтесь, ищите своё место.".into()],
                ],
                hotels: vec![
                    hotel("marbelle", "Отель «Марбелл»", 3, 179, 24, 850.0),
                    hotel("ocean_view", "Оушен Вью", 4, 262, 6, 1700.0),
                    hotel("pink_motel", "Мотель «Пинк»", 2, 150, 0, 3200.0),
                ],
            }),
            shack: Some(RpShack {
                id: "pg_trailer_1".into(),
                name: "Трейлер №1 · Порт-Геллхорн".into(),
                kind: "trailer".into(),
                state: "taken".into(),
                owner: "Анна Ли".into(),
                asleep: true,
                break_left_s: Some(42),
                can: vec!["break".into(), "claim".into(), "enter".into()],
                ..RpShack::default()
            }),
            frozen: vec![("pg_trailer_3".into(), "lockpick".into(), "Отмычка".into(), 2)],
            locks: "1".into(),
            alarm: "pg_trailer_1".into(),
            alarm_left_s: Some(64),
            ..RpStay::default()
        }
    }

    #[test]
    fn the_guide_and_a_shacks_page_open_when_sent_again_and_send_their_orders() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        let mut stay = stay_sample();
        stay.alarm.clear();
        stay.shack = None;
        let rp = Rp { passport: "123456".into(), stay: stay.clone(), ..Rp::default() };
        poll(&mut s, Some(&lobby(rp.clone())), now);
        assert!(s.menu.look.rp.due && s.menu.look.rp.face == Face::Guide);
        open(&mut s);
        assert_eq!(places(&s.menu.look.rp), 3, "a card a hotel");
        assert_eq!(start_view(&s.menu.look.rp).cards[0].2, format!("{} · {} · {}", tf("rp.guide.hotel.stars", &[&3]), tf("rp.guide.dist_m", &[&"850"]), t("rp.guide.hotel.marked")));
        assert_eq!(start_view(&s.menu.look.rp).cards[1].2, format!("{} · {}", tf("rp.guide.hotel.stars", &[&4]), tf("rp.guide.dist_km", &[&"1,7"])));
        // A full hotel is not rented; Enter on another orders a week (no mod here: said at the foot).
        s.menu.look.rp.focus = 2;
        keys_with(&mut s, &[0x0D], false, ascii, now);
        assert_eq!(s.menu.look.rp.note.as_deref(), Some(t("rp.guide.hotel.full")));
        // Shut; the same guide again does not open it, the guide sent again does.
        keys_with(&mut s, &[0x1B], false, ascii, now);
        assert!(!s.menu.look.rp.open);
        s.menu.look.rp.due = false;
        poll(&mut s, Some(&lobby(rp.clone())), now);
        assert!(!s.menu.look.rp.due);
        let again = Rp { stay: RpStay { guide_seq: Some(2), ..stay.clone() }, ..rp.clone() };
        poll(&mut s, Some(&lobby(again)), now);
        assert!(s.menu.look.rp.due && s.menu.look.rp.face == Face::Guide);
        // A trailer's page: what the server allows that the mod takes, then the thing kept.
        let shack = Rp { stay: RpStay { shack: stay_sample().shack, guide_seq: Some(2), ..stay.clone() }, ..rp.clone() };
        s.menu.look.rp.due = false;
        poll(&mut s, Some(&lobby(shack)), now);
        assert!(s.menu.look.rp.due && s.menu.look.rp.face == Face::Shack);
        assert_eq!(shack_acts(&s.menu.look.rp), vec![ShackAct::Do("enter"), ShackAct::Do("claim"), ShackAct::Do("break"), ShackAct::Frozen(0)]);
        let v = start_view(&s.menu.look.rp);
        assert_eq!(v.lead[0], format!("{} · {} · {}", t("rp.shack.kind.trailer"), tf("rp.shack.taken", &[&"Анна Ли"]), t("rp.shack.asleep")));
        assert_eq!(v.lead[1], tf("rp.shack.breaking", &[&42]));
        assert_eq!(v.rows[3].0, tf("rp.shack.frozen", &[&"Отмычка", &2]));
        // The page gone from the status file: its window goes.
        open(&mut s);
        poll(&mut s, Some(&lobby(Rp { stay: RpStay { shack: None, guide_seq: Some(2), ..stay.clone() }, ..rp.clone() })), now);
        assert!(!s.menu.look.rp.open && s.menu.look.rp.shut_self);
    }

    #[test]
    fn ones_own_shack_broken_into_asks_for_the_police_once() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        let stay = RpStay { guide: None, shack: None, ..stay_sample() };
        let rp = Rp { passport: "123456".into(), stay, ..Rp::default() };
        poll(&mut s, Some(&lobby(rp.clone())), now);
        assert!(s.menu.look.rp.due && s.menu.look.rp.face == Face::Alarm && s.menu.look.rp.focus == 1);
        open(&mut s);
        let v = view(&s, Some(&rp), now);
        assert_eq!(v.alarm, (t("rp.alarm.yours").to_owned(), Some(64)));
        assert_eq!(buttons(&v).iter().map(|b| b.1.clone()).collect::<Vec<_>>(), [t("rp.alarm.later"), t("rp.alarm.call")]);
        // «Не звонить»: not asked again for this break-in.
        s.menu.look.rp.focus = 0;
        keys_with(&mut s, &[0x0D], false, ascii, now);
        assert!(!s.menu.look.rp.open);
        s.menu.look.rp.due = false;
        poll(&mut s, Some(&lobby(rp.clone())), now);
        assert!(!s.menu.look.rp.due);
        // Over: the next one is asked.
        poll(&mut s, Some(&lobby(Rp { stay: RpStay::default(), ..rp.clone() })), now);
        poll(&mut s, Some(&lobby(rp)), now);
        assert!(s.menu.look.rp.due && s.menu.look.rp.face == Face::Alarm);
    }

    #[test]
    fn an_offer_of_cash_is_asked_once_and_the_jail_band_counts() {
        let _g = crate::settings::test_globals();
        let mut s = state();
        let now = Instant::now();
        let offer = RpOffer { id: "9".into(), kind: "cash".into(), from: "Анна Смирнова".into(), from_uid: "5".into(), amount: 500, left_s: Some(25) };
        let rp = Rp { passport: "123456".into(), offers: vec![offer.clone()], jail_left_s: 750, jail_kind: "admin".into(), jail_reason: "DM".into(), ..Rp::default() };
        poll(&mut s, Some(&lobby(rp.clone())), now);
        assert!(s.menu.look.rp.due && s.menu.look.rp.face == Face::Offer);
        open(&mut s);
        let v = view(&s, Some(&rp), now);
        assert!(paint(&v, 1920, 1080).is_some());
        // «Отказаться» (no mod here: said in the corner); not asked again.
        s.menu.look.rp.focus = 0;
        keys_with(&mut s, &[0x0D], false, ascii, now);
        assert!(!s.menu.look.rp.open);
        s.menu.look.rp.due = false;
        poll(&mut s, Some(&lobby(rp.clone())), now);
        assert!(!s.menu.look.rp.due);
        // The band: «12:30», then «12:20» ten seconds on.
        assert!(s.menu.look.rp.band.contains("12:30"));
        band(&mut s, now + Duration::from_secs(10));
        assert!(s.menu.look.rp.band.contains("12:20"));
        assert!(paint_band("Вы в админ-тюрьме: 12:20", "DM", false, 1.0, 1080).is_some());
        // A raising takes the band's place while it goes.
        let raised = Rp { reviving: Some(linkomods::RpReviving { uid: "1".into(), name: "Иван".into(), by: "5".into(), by_name: "Анна".into(), left_s: 7 }), ..rp.clone() };
        poll(&mut s, Some(&lobby(raised)), now);
        assert!(s.menu.look.rp.band.starts_with(&tf("rp.reviving.other", &[&"Иван", &7])));
        // Oneself raised, up again before the status says no more: not «Вы поднимаете» oneself, and
        // nothing at 0 s.
        let mine = Rp { jail_left_s: 0, first_name: "Иван".into(), last_name: "Петров".into(), ..rp.clone() };
        let me = |left_s| linkomods::RpReviving { uid: "1".into(), name: mine.name(), by: "5".into(), by_name: "Анна".into(), left_s };
        poll(&mut s, Some(&lobby(Rp { reviving: Some(me(3)), ..mine.clone() })), now);
        assert!(s.menu.look.rp.band.starts_with(&tf("rp.reviving.me", &[&"Анна", &3])));
        poll(&mut s, Some(&lobby(Rp { reviving: Some(me(0)), ..mine.clone() })), now);
        assert!(s.menu.look.rp.band.is_empty(), "done");
        poll(&mut s, Some(&lobby(Rp { jail_left_s: 0, ..rp })), now);
        assert!(s.menu.look.rp.band.is_empty());
    }

    #[test]
    fn a_business_orders_refusal_is_said_in_words_and_of_the_business() {
        let _g = crate::settings::test_globals();
        let other = |code: &str| tf("rp.refused.other", &[&code]);
        // Every code a business's order may be refused with has words of its own.
        let codes = [
            "no_business", "sold", "too_many", "not_owner", "not_staff", "closed", "bad_good", "bad_qty", "bad_price", "no_room", "orders_open", "too_many_orders",
            "tax_due", "loan_max", "no_loan", "max_level", "not_near", "staff_full", "has_job", "already_staff", "bad_role", "bad_wage", "no_shift", "no_item",
            "have", "vehicle_in", "in_vehicle_only", "no_order", "taken", "no_police", "cooldown", "rob_wait", "own", "on_duty", "empty", "robbing",
            "not_enough", "too_far", "no_position", "downed", "cuffed", "rate_limited", "no_license", "unpaid_fines", "no_vehicle", "on_job", "too_fast",
        ];
        for code in codes {
            assert_ne!(refusal_for("rp_biz_buy", code), other(code), "{code}");
            assert!(!refusal_for("rp_biz_buy", code).is_empty(), "{code}");
        }
        assert_eq!(refusal_for("rp_biz_buy", "no_such_code"), other("no_such_code"), "the control: one F10 does not know");
        // What other orders are refused with too means another thing at a business: the sign is
        // far, the store or the inventory is full, another trucker took the order, the till is empty.
        for code in ["too_far", "no_room", "taken", "empty"] {
            let here = t(&format!("rp.refused.biz.{code}")).to_owned();
            assert_ne!(here, refusal(code), "{code}");
            for cmd in ["rp_biz", "rp_biz_buy", "rp_biz_order", "rp_goods_buy", "rp_item_use", "rp_supply_take"] {
                assert_eq!(refusal_for(cmd, code), here, "{cmd} {code}");
            }
            for cmd in ["rp_give", "rp_vehicle_spawn", "rp_taxi_accept", "rp_property_buy", "rp_mark"] {
                assert_eq!(refusal_for(cmd, code), refusal(code), "{cmd} {code}");
            }
        }
        assert_eq!(refusal_for("rp_goods_buy", "not_enough"), refusal("not_enough"), "the others are said as everywhere");
        // The server's answer to such an order is said so.
        let l = lobby(Rp { answer: "7:rp_goods_buy:error:no_room".into(), ..Rp::default() });
        assert_eq!(answer_of(&l, 7, "rp_goods_buy"), Some(Err(t("rp.refused.biz.no_room").to_owned())));
        let l = lobby(Rp { answer: "7:rp_vehicle_spawn:error:no_room".into(), ..Rp::default() });
        assert_eq!(answer_of(&l, 7, "rp_vehicle_spawn"), Some(Err(refusal("no_room"))));
        let l = lobby(Rp { answer: "7:rp_goods_buy:ok".into(), ..Rp::default() });
        assert_eq!(answer_of(&l, 7, "rp_goods_buy"), Some(Ok(())));
    }
}
