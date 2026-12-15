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

use super::super::menu::linkomods::{self, Lobby, Rp, RpOffer};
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
/// «Новый персонаж» shut with Esc opens again after this.
const AGAIN_AFTER: Duration = Duration::from_secs(60);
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
    // The order waiting.
    if let Some((id, cmd, since)) = w.asked {
        let got = answer_of(lobby, id, cmd).or_else(|| {
            // Made though the answer was missed: the passport is there.
            (cmd == "rp_char_create" && rp.has_char()).then_some(Ok(()))
        });
        match got {
            Some(Ok(())) => {
                w.asked = None;
                w.note = None;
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
            None if now.saturating_duration_since(since) >= ANSWER_WAIT => {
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
    // A character to make.
    let again = w.shut_at.is_none_or(|at| now.saturating_duration_since(at) >= AGAIN_AFTER);
    if rp.need_char && !rp.downed && in_world && !greeting && !menu_open && !chat_open && !w.open && again && w.offer.is_none() {
        if !matches!(w.face, Face::Create) {
            w.face = Face::Create;
            w.focus = FIRST;
            w.note = None;
        }
        w.due = true;
    }
    // The jail, and a raising.
    w.jail = (rp.jail_left_s > 0).then(|| (rp.jail_left_s, now, rp.jail_kind.clone(), rp.jail_reason.clone()));
    w.reviving = rp.reviving.as_ref().map(|r| {
        let me = rp.downed;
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

/// The jail's band at the top, painted again when what it says changes.
fn band(s: &mut State, now: Instant) {
    let w = &mut s.menu.look.rp;
    let left_of = |secs: u64, at: Instant| secs.saturating_sub(now.saturating_duration_since(at).as_secs());
    // A raising first (it lasts seconds), then the jail.
    let raising = w.reviving.as_ref().map(|(secs, at, me, other)| {
        let left = left_of(*secs, *at);
        (tf(if *me { "rp.reviving.me" } else { "rp.reviving.other" }, &[other, &left]), String::new())
    });
    let want = raising.or_else(|| {
        w.jail.as_ref().map(|(secs, at, kind, reason)| {
            let title = tf(if kind == "police" { "rp.jail.police" } else { "rp.jail.admin" }, &[&clock_of(left_of(*secs, *at))]);
            (title, reason.clone())
        })
    });
    let raising = w.reviving.is_some();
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
    }
    w.open = false;
}

/// How many places the keyboard goes through on the face shown.
fn places(w: &Win) -> usize {
    match w.face {
        Face::Create => GO + 1,
        Face::Created | Face::Result => 1,
        Face::Downed | Face::Offer => 2,
    }
}

/// The window's keys, newly down (`shift`: a Shift key held). Whether the picture changed. The
/// window shut itself when `open` is false after.
pub(in crate::settings) fn keys(s: &mut State, fresh: &[u8], shift: bool) -> bool {
    keys_with(s, fresh, shift, super::hud::typed_char, Instant::now())
}

fn keys_with(s: &mut State, fresh: &[u8], shift: bool, typed: fn(u8, bool) -> Option<char>, now: Instant) -> bool {
    let mut changed = false;
    for &vk in fresh {
        let w = &mut s.menu.look.rp;
        let n = places(w);
        match vk {
            0x1B => {
                shut(s, now);
                return true;
            }
            0x09 if shift => w.focus = (w.focus + n - 1) % n,
            0x09 | 0x28 => w.focus = (w.focus + 1) % n,
            0x26 => w.focus = (w.focus + n - 1) % n,
            0x25 | 0x27 if w.face == Face::Create && w.focus == SEX => w.female = Some(vk == 0x27),
            0x25 | 0x27 if w.face != Face::Create => w.focus = if vk == 0x25 { 0 } else { n - 1 },
            0x20 if w.face == Face::Create && w.focus == SEX => w.female = Some(!w.female.unwrap_or(true)),
            0x0D => {
                press(s, now);
            }
            0x08 if w.face == Face::Create => match w.focus {
                FIRST => drop(w.first.pop()),
                LAST => drop(w.last.pop()),
                BORN => drop(w.born.pop()),
                _ => {}
            },
            _ if w.face == Face::Create && w.asked.is_none() => match w.focus {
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
                        // The date done: on to the sex.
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
    text: f32,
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
        raised_by: w.reviving.as_ref().filter(|r| r.2).map(|(secs, at, _, by)| tf("rp.reviving.me", &[by, &secs.saturating_sub(now.saturating_duration_since(*at).as_secs())])),
        text: text_size(s).2,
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
    }
}

type Hits = Vec<([f32; 4], Spot)>;

fn paint_with_hits(v: &RView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Hits)> {
    if w < 64 || h < 36 {
        return None;
    }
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
                let red = mix_rgb(GROUND, (0x5A, 0x0E, 0x16), edge * edge);
                p.copy_from_slice(&[red.2, red.1, red.0, (150.0 + 70.0 * edge) as u8]);
            } else {
                p.copy_from_slice(&[GROUND.2, GROUND.1, GROUND.0, 148]);
            }
        }
    }
    let (ww, wh) = match v.face {
        Face::Create => (960.0, 700.0),
        Face::Created => (760.0, 580.0),
        Face::Downed => (820.0, 520.0),
        Face::Result | Face::Offer => (720.0, 400.0),
    };
    let (x0, y0) = (geo.x((1920.0 - ww) / 2.0), geo.y((1080.0 - wh) / 2.0));
    let (x1, y1) = (x0 + geo.s(ww), y0 + geo.s(wh));
    c.round_rect(x0, y0, x1, y1, geo.s(24.0), GLASS, 1.0);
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
            if focused { ACCENT_HOVER } else { ACCENT }
        } else if focused {
            (0x45, 0x43, 0x4C)
        } else {
            FILL3
        };
        c.round_rect(x, by, bx, by + bh, geo.s(12.0), fill, if *live { 1.0 } else { 0.55 });
        if focused {
            c.round_outline(x - geo.s(1.0), by - geo.s(1.0), bx + geo.s(1.0), by + bh + geo.s(1.0), geo.s(13.0), geo.s(2.0), FOCUS, 0.75);
        }
        let lw = c.width(label, font);
        c.text(x + (bw - lw) / 2.0, by + bh / 2.0, label, font, if *live { WHITE } else { DIM });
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
            c.text(left, y0 + geo.s(56.0), t("rp.create.step1"), caption, DIM);
            let bar = |c: &mut Canvas, x: f32, on: bool| c.capsule(x, y0 + geo.s(54.0), geo.s(40.0), geo.s(6.0), if on { ACCENT } else { FILL3 });
            bar(&mut c, right - geo.s(88.0), true);
            bar(&mut c, right - geo.s(40.0), false);
            c.text(left, y0 + geo.s(116.0), t("rp.create.title"), (TITLE_FACE, geo.px(40.0), 600), FG);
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
                c.text(x, y, &label.to_uppercase(), label_font, DIM);
                let (fy0, fy1) = (y + geo.s(18.0), y + geo.s(18.0) + geo.s(58.0));
                let focused = v.focus == place;
                let bad = v.faults[place].is_some();
                c.round_rect(x, fy0, x + col, fy1, geo.s(12.0), (0x14, 0x13, 0x1A), 1.0);
                c.round_outline(x, fy0, x + col, fy1, geo.s(12.0), geo.s(if focused { 2.0 } else { 1.0 }), if bad { BAD } else if focused { FOCUS } else { WHITE }, if focused || bad { 0.9 } else { 0.12 });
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
                    c.text(x + geo.s(18.0), mid, hint, field_font, FG4);
                } else {
                    c.text(x + geo.s(18.0), mid, value, field_font, FG);
                }
                if v.focus == place {
                    let cx = x + geo.s(18.0) + if value.is_empty() { 0.0 } else { c.width(value, field_font) } + geo.s(2.0);
                    c.rect(cx, mid - geo.s(14.0), cx + geo.s(2.0), mid + geo.s(14.0), FOCUS, 1.0, true);
                }
            }
            let yb = ya + geo.s(130.0);
            let (fy0, fy1) = field(&mut c, &mut hits, BORN, left, yb, t("rp.create.born"));
            let mid = (fy0 + fy1) / 2.0;
            // «12.05.19ГГ»: the digits typed, the rest of the mask dim.
            let (typed, rest) = born_mask(&v.born);
            let tx = left + geo.s(18.0);
            c.text(tx, mid, &typed, field_font, FG);
            let tw = c.width(&typed, field_font);
            c.text(tx + tw, mid, &rest, field_font, FG4);
            if v.focus == BORN {
                c.rect(tx + tw + geo.s(1.0), mid - geo.s(14.0), tx + tw + geo.s(3.0), mid + geo.s(14.0), FOCUS, 1.0, true);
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
                    c.round_rect(hx0, hy0, hx0 + half, hy1, geo.s(9.0), ACCENT, 1.0);
                }
                let label = t(key);
                let sf = (HEAD_FACE, geo.px(20.0), 600);
                let lw = c.width(label, sf);
                c.text(hx0 + (half - lw) / 2.0, (hy0 + hy1) / 2.0, label, sf, if on { WHITE } else { DIM });
                hits.push(([hx0, hy0, hx0 + half, hy1], Spot::Sex(female)));
            }
            if let Some(note) = &v.note {
                note_at(&mut c, note, if v.waiting { ACCENT_FG } else { BAD });
            } else {
                note_at(&mut c, t("rp.create.keys"), DIM);
            }
        }
        Face::Created => {
            c.text(left, y0 + geo.s(56.0), t("rp.create.step2"), caption, DIM);
            let bar = |c: &mut Canvas, x: f32| c.capsule(x, y0 + geo.s(54.0), geo.s(40.0), geo.s(6.0), ACCENT);
            bar(&mut c, right - geo.s(88.0));
            bar(&mut c, right - geo.s(40.0));
            c.text(left, y0 + geo.s(116.0), t("rp.created.title"), (TITLE_FACE, geo.px(40.0), 600), FG);
            let lead = (BODY_FACE, geo.px(21.0), 400);
            for (j, line) in c.wrap(t("rp.created.text"), lead, right - left).into_iter().take(2).enumerate() {
                c.text(left, y0 + geo.s(164.0) + geo.s(30.0) * j as f32, &line, lead, (0xC3, 0xC2, 0xC6));
            }
            paint_passport(&mut c, geo, left, y0 + geo.s(226.0), right, &v.name, &v.passport, &v.born_iso, v.female);
            if let Some(note) = &v.note {
                note_at(&mut c, note, BAD);
            }
        }
        Face::Downed => {
            let title = (TITLE_FACE, geo.px(40.0), 600);
            c.text(left, y0 + geo.s(70.0), t("rp.downed.title"), title, (0xFF, 0x8A, 0x8F));
            // The timer, large, at the right of the title.
            let big = (TITLE_FACE, geo.px(64.0), 600);
            let clock = clock_of(v.left);
            c.text_right(right, y0 + geo.s(78.0), &clock, big, if v.left == 0 { OK } else { FG });
            let ready = v.can_hospital || v.left == 0;
            let sub = if ready { t("rp.downed.ready").to_owned() } else { t("rp.downed.until").to_owned() };
            c.text_right(right, y0 + geo.s(128.0), &sub, caption, DIM);
            let body = (BODY_FACE, geo.px(22.0), 400);
            let text = tf("rp.downed.text", &[&super::player::grouped(v.prices.0), &super::player::grouped(v.prices.1)]);
            let mut y = y0 + geo.s(180.0);
            for line in c.wrap(&text, body, right - left).into_iter().take(4) {
                c.text(left, y, &line, body, (0xC3, 0xC2, 0xC6));
                y += geo.s(32.0);
            }
            // The bar of the time: full while it runs, gone when the hospital may be had.
            let (ty0, ty1) = (y + geo.s(10.0), y + geo.s(18.0));
            c.capsule(left, ty0, right - left, ty1 - ty0, FILL3);
            let total = 180.0_f32.max(v.left as f32);
            let part = (v.left as f32 / total).clamp(0.0, 1.0);
            if part > 0.0 {
                c.capsule(left, ty0, ((right - left) * part).max(ty1 - ty0), ty1 - ty0, BAD);
            }
            // Being raised, else what came of a press, else where the chat is.
            let (line, tone) = match (&v.raised_by, &v.note) {
                (Some(by), _) => (by.as_str(), OK),
                (None, Some(note)) => (note.as_str(), ACCENT_FG),
                (None, None) => (t("rp.downed.chat"), DIM),
            };
            let line = c.fitted(line, caption, right - left);
            c.text(left, ty1 + geo.s(34.0), &line, caption, tone);
        }
        Face::Result => {
            c.text(left, y0 + geo.s(80.0), &v.result.0, (TITLE_FACE, geo.px(36.0), 600), FG);
            if !v.result.1.is_empty() {
                c.text(left, y0 + geo.s(140.0), &v.result.1, (BODY_FACE, geo.px(24.0), 400), (0xC3, 0xC2, 0xC6));
            }
            c.text(left, y0 + geo.s(190.0), t("rp.result.kept"), (BODY_FACE, geo.px(20.0), 400), DIM);
        }
        Face::Offer => {
            c.text(left, y0 + geo.s(80.0), t("rp.offer.title"), (TITLE_FACE, geo.px(36.0), 600), FG);
            if let Some(o) = &v.offer {
                let text = tf("rp.offer.cash", &[&o.from, &super::player::grouped(o.amount)]);
                let body = (BODY_FACE, geo.px(24.0), 400);
                for (j, line) in c.wrap(&text, body, right - left).into_iter().take(2).enumerate() {
                    c.text(left, y0 + geo.s(140.0) + geo.s(34.0) * j as f32, &line, body, (0xC3, 0xC2, 0xC6));
                }
                let amount = format!("+ $ {}", super::player::grouped(o.amount));
                c.text(left, y0 + geo.s(232.0), &amount, (TITLE_FACE, geo.px(34.0), 600), OK);
                if let Some(left_s) = o.left_s {
                    c.text_right(right, y0 + geo.s(232.0), &tf("rp.offer.left", &[&left_s]), caption, DIM);
                }
            }
        }
    }
    let pixels: Vec<[u8; 4]> = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]).collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some(((w, h, pixels), hits))
}

/// The passport as a card: its number large, the name, the date of birth and the sex.
#[allow(clippy::too_many_arguments)]
pub(super) fn paint_passport(c: &mut Canvas, geo: Geo, x0: f32, y0: f32, x1: f32, name: &str, passport: &str, born: &str, female: Option<bool>) -> f32 {
    let y1 = y0 + geo.s(200.0);
    c.round_rect(x0, y0, x1, y1, geo.s(18.0), (0x22, 0x1E, 0x34), 1.0);
    c.gradient(x0 + geo.s(1.0), y0 + geo.s(1.0), x1 - geo.s(1.0), y0 + geo.s(56.0), (0x3A, 0x2C, 0x7A), (0x22, 0x1E, 0x34));
    c.round_outline(x0, y0, x1, y1, geo.s(18.0), geo.s(1.0), ACCENT_FG, 0.35);
    let pad = geo.s(24.0);
    let head = (HEAD_FACE, geo.px(15.0), 700);
    c.text(x0 + pad, y0 + geo.s(30.0), &t("rp.passport.head").to_uppercase(), head, ACCENT_FG);
    let number = if passport.is_empty() { "—".to_owned() } else { format!("№ {}", passport_text(passport)) };
    c.text_right(x1 - pad, y0 + geo.s(30.0), &number, (HEAD_FACE, geo.px(22.0), 600), FG);
    // The photo's place, the initials in it.
    let (px0, py0) = (x0 + pad, y0 + geo.s(72.0));
    let ps = geo.s(104.0);
    c.round_rect(px0, py0, px0 + ps * 0.8, py0 + ps, geo.s(10.0), (0x2E, 0x28, 0x48), 1.0);
    let ini = super::player::initials(name);
    let ini_font = (HEAD_FACE, geo.px(30.0), 600);
    let iw = c.width(&ini, ini_font);
    c.text(px0 + (ps * 0.8 - iw) / 2.0, py0 + ps / 2.0, &ini, ini_font, ACCENT_FG);
    let tx = px0 + ps * 0.8 + geo.s(24.0);
    let label = (BODY_FACE, geo.px(15.0), 400);
    let value = (HEAD_FACE, geo.px(22.0), 600);
    let room = x1 - pad - tx;
    let name = c.fitted(name, value, room);
    c.text(tx, py0 + geo.s(10.0), t("rp.passport.name"), label, DIM);
    c.text(tx, py0 + geo.s(36.0), &name, value, FG);
    c.text(tx, py0 + geo.s(70.0), t("rp.passport.born"), label, DIM);
    let born = if born.is_empty() { "—".to_owned() } else { born_text(born) };
    c.text(tx, py0 + geo.s(96.0), &born, value, FG);
    let sx = tx + room * 0.55;
    c.text(sx, py0 + geo.s(70.0), t("rp.passport.sex"), label, DIM);
    let sex = match female {
        Some(true) => t("rp.create.female"),
        Some(false) => t("rp.create.male"),
        None => "—",
    };
    c.text(sx, py0 + geo.s(96.0), sex, value, FG);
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
        s.menu.look.rp = Win { open: true, face: Face::Downed, left: Some((134, now)), prices: (300, 600), medic_called: true, note: Some(t("rp.downed.medic_sent").into()), ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-downed", paint(&v, 1920, 1080).unwrap());
        s.menu.look.rp = Win { open: true, face: Face::Downed, left: Some((0, now)), can_hospital: true, prices: (300, 600), focus: 1, ..Win::default() };
        let mut v = view(&s, Some(&rp), now);
        v.text = 1.0;
        save("rp-downed-ready", paint(&v, 1920, 1080).unwrap());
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
        larp_core::i18n::set_language(None);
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
