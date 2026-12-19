//! LinkoArts: «Планшет», the tablet of the police on duty (the coordinator, 15 Dec 2026; the contract
//! «РП-полиция-инструменты-договор-15.12.md»). The RP server sends it as parts of `rp_panel`, the
//! online mod writes them into `[rp]` and its sections as they are, and this page reads them by
//! name ([`linkomods::RpTablet`]): no struct a section here.
//!
//! * «Пробить номер», «Пробить паспорт»: typed, sent (`rp_plate_check`, `rp_passport_check`), and
//!   the answer is the page under it (`plate_*`; `person_*` with the record, the fines, the cars and
//!   the property). From a passport: a wanted notice (`rp_bolo_add`) and, for a lieutenant, a
//!   search warrant for a property of that person (`rp_warrant_issue`).
//! * «Розыск», «Вызовы 911» (take, close), «Ордера» (serve at the door, revoke), «Угоны», «Штурм»
//!   (what was found, who is inside the perimeter, the end).
//! * «Снаряжение и рация»: the kit, the body camera, a line on the radio; «Журнал бодикамеры».
//!
//! The mod opens it on the tablet's key (`open = police`).

use super::*;
use super::super::super::menu::linkomods::RpTablet;

/// The tablet's pages.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(in crate::settings) enum View {
    #[default]
    Home,
    Wanted,
    Calls,
    Warrants,
    Stolen,
    Plate,
    Person,
    Raid,
    Gear,
    Journal,
}

impl View {
    pub(super) fn back(self) -> Page {
        if self == View::Home { Page::Main } else { Page::Police(View::Home) }
    }
}

/// What is typed for the tablet (on [`Page::Write`]).
#[derive(Debug, Clone, PartialEq)]
pub(super) enum Ask {
    Plate,
    Passport,
    Bolo { passport: String, name: String },
    Warrant { passport: String, name: String, property: String, title: String },
    Radio { dept: bool },
    Journal,
}

type Order = (&'static str, Vec<(&'static str, String)>, String);

fn six_digits(text: &str) -> Result<String, String> {
    let number: String = text.chars().filter(|c| !c.is_whitespace()).collect();
    if number.len() != 6 || !number.bytes().all(|b| b.is_ascii_digit()) {
        return Err(t("rp.write.bad_number").to_owned());
    }
    Ok(number)
}

impl Ask {
    /// The page the answer is shown on.
    pub(super) fn home(&self) -> Page {
        Page::Police(match self {
            Ask::Plate => View::Plate,
            Ask::Passport => View::Person,
            Ask::Bolo { .. } => View::Wanted,
            Ask::Warrant { .. } => View::Warrants,
            Ask::Radio { .. } => View::Gear,
            Ask::Journal => View::Journal,
        })
    }

    pub(super) fn prompt(&self) -> String {
        match self {
            Ask::Plate => t("rp.write.tablet.plate").to_owned(),
            Ask::Passport => t("rp.write.tablet.passport").to_owned(),
            Ask::Bolo { name, .. } => tf("rp.write.tablet.bolo", &[name]),
            Ask::Warrant { name, title, .. } => tf("rp.write.tablet.warrant", &[name, title]),
            Ask::Radio { .. } => t("rp.write.tablet.radio").to_owned(),
            Ask::Journal => t("rp.write.tablet.journal").to_owned(),
        }
    }

    /// The order the typed `text` makes, and what to say when it is done.
    pub(super) fn order(&self, text: String) -> Result<Order, String> {
        Ok(match self {
            Ask::Plate => {
                let plate: String = text.chars().filter(|c| c.is_alphanumeric()).flat_map(char::to_uppercase).collect();
                if plate.is_empty() {
                    return Err(t("rp.write.empty").to_owned());
                }
                ("rp_plate_check", vec![("plate", plate)], t("rp.tablet.sent").to_owned())
            }
            Ask::Passport => ("rp_passport_check", vec![("passport", six_digits(&text)?)], t("rp.tablet.sent").to_owned()),
            Ask::Bolo { passport, .. } => ("rp_bolo_add", vec![("passport", passport.clone()), ("reason", text)], t("rp.tablet.person.bolo_done").to_owned()),
            Ask::Warrant { passport, property, .. } => (
                "rp_warrant_issue",
                vec![("passport", passport.clone()), ("property", property.clone()), ("reason", text)],
                t("rp.tablet.warrant.issued").to_owned(),
            ),
            Ask::Radio { dept } => ("rp_radio", vec![("ch", if *dept { "d" } else { "f" }.to_owned()), ("text", text)], t("rp.tablet.gear.said").to_owned()),
            Ask::Journal => ("rp_bodycam_log", vec![("passport", six_digits(&text)?)], t("rp.tablet.journal.asked").to_owned()),
        })
    }
}

fn val<'a>(row: &'a [(String, String)], key: &str) -> &'a str {
    row.iter().find(|(k, _)| k == key).map_or("", |(_, v)| v.as_str())
}

fn info(label: impl Into<String>, value: impl Into<String>) -> Row {
    row(label, value, Kind::Info)
}

fn nothing(key: &str) -> Row {
    Row { dim: true, ..info(t(key), "") }
}

fn ask(a: Ask) -> Kind {
    Kind::WriteTo(Write::Police(a))
}

fn view(v: View) -> Kind {
    Kind::Go(Page::Police(v))
}

fn yes_no(on: bool) -> &'static str {
    t(if on { "rp.tablet.yes" } else { "rp.tablet.no" })
}

fn seconds(text: &str) -> Option<String> {
    text.parse::<i64>().ok().map(left_text)
}

fn who(name: &str, passport: &str) -> String {
    if passport.is_empty() { name.to_owned() } else { format!("{name} · {}", super::super::rp::passport_text(passport)) }
}

/// The main page's row: how many calls wait, or the raid.
pub(super) fn main_value(tb: &RpTablet) -> String {
    if tb.flag("raid") {
        return t("rp.tablet.raid").to_owned();
    }
    match tb.num("calls_open") {
        Some(n) if n > 0 => tf("rp.tablet.calls_wait", &[&n]),
        _ => String::new(),
    }
}

pub(super) fn rows(v: View, rp: &Rp) -> Vec<Row> {
    let tb = &rp.tablet;
    if !tb.flag("tablet") {
        return vec![nothing("rp.tablet.off")];
    }
    let lead = tb.flag("police_lead");
    let count = |section: &str| tb.section(section).count();
    match v {
        View::Home => {
            let mut out = vec![
                Row { icon: "car", head: Some(t("rp.tablet.check").to_owned()), ..row(t("rp.tablet.plate"), "", ask(Ask::Plate)) },
                Row { icon: "card", ..row(t("rp.tablet.passport"), "", ask(Ask::Passport)) },
            ];
            if !tb.key("plate").is_empty() {
                out.push(Row { icon: "arrow", ..row(tf("rp.tablet.last", &[&tb.key("plate")]), "", view(View::Plate)) });
            }
            if !tb.key("person_passport").is_empty() {
                out.push(Row { icon: "arrow", ..row(tf("rp.tablet.last", &[&tb.key("person_name")]), "", view(View::Person)) });
            }
            let n = |section: &str| tf("rp.tablet.count", &[&count(section)]);
            out.push(Row { icon: "alert", head: Some(t("rp.tablet.lists").to_owned()), ..row(t("rp.tablet.calls"), n("rp_call"), view(View::Calls)) });
            out.push(Row { icon: "user", ..row(t("rp.tablet.wanted"), n("rp_wanted"), view(View::Wanted)) });
            out.push(Row { icon: "door", ..row(t("rp.tablet.warrants"), n("rp_warrant"), view(View::Warrants)) });
            out.push(Row { icon: "car", ..row(t("rp.tablet.stolen"), n("rp_stolen"), view(View::Stolen)) });
            if tb.flag("raid") {
                let left = seconds(tb.key("raid_left_s")).unwrap_or_default();
                out.push(Row { icon: "shield", sub: tb.key("raid_name").to_owned(), value_tone: Some(BAD), ..row(t("rp.tablet.raid"), left, view(View::Raid)) });
            }
            let anpr = tb.flag("anpr");
            let turn = act("rp_anpr", vec![("on", u8::from(!anpr).to_string())], false, t("rp.tablet.sent").to_owned());
            out.push(Row { icon: "map", rule_above: true, toggle: Some(anpr), sub: t("rp.tablet.anpr.sub").to_owned(), ..row(t("rp.tablet.anpr"), "", turn) });
            if !tb.key("anpr_plate").is_empty() {
                let hit = format!("{} · {}", tb.key("anpr_owner"), tb.key("anpr_text"));
                out.push(Row { icon: "alert", sub: hit, value_tone: Some(BAD), ..info(tf("rp.tablet.anpr.hit", &[&tb.key("anpr_plate")]), tb.key("anpr_name")) });
            }
            out.push(Row { icon: "sliders", rule_above: true, ..row(t("rp.tablet.gear"), "", view(View::Gear)) });
            out.push(Row { icon: "book", ..row(t("rp.tablet.journal"), "", view(View::Journal)) });
            out
        }
        View::Wanted => {
            let mut out = Vec::new();
            let mut drops = Vec::new();
            for w in tb.section("rp_wanted") {
                let stars: usize = val(w, "stars").parse().unwrap_or(0);
                let mut sub = val(w, "reason").to_owned();
                if !val(w, "by").is_empty() {
                    sub = format!("{sub} · {}", tf("rp.tablet.wanted.by", &[&val(w, "by")]));
                }
                let mut value = "★".repeat(stars.min(5));
                if val(w, "online") == "1" {
                    value = format!("{value} {}", t("rp.tablet.online")).trim().to_owned();
                }
                out.push(Row { icon: "user", sub, value_tone: Some(BAD), ..info(who(val(w, "name"), val(w, "passport")), value) });
                if val(w, "kind") == "bolo" {
                    let drop = act("rp_bolo_remove", vec![("id", val(w, "id").to_owned())], false, t("rp.tablet.wanted.dropped").to_owned());
                    drops.push(Row { icon: "x", rule_above: drops.is_empty(), ..row(tf("rp.tablet.wanted.drop", &[&val(w, "name")]), "", drop) });
                }
            }
            if out.is_empty() {
                out.push(nothing("rp.tablet.none"));
            }
            out.extend(drops);
            out
        }
        View::Calls => {
            let mut out: Vec<Row> = tb
                .section("rp_call")
                .map(|c| {
                    let id = || vec![("id", val(c, "id").to_owned())];
                    let (value, kind) = if val(c, "mine") == "1" {
                        (t("rp.tablet.call.mine").to_owned(), act("rp_police_call_close", id(), false, t("rp.tablet.call.closed").to_owned()))
                    } else if val(c, "taken") == "1" {
                        (tf("rp.tablet.call.taken", &[&val(c, "taken_by")]), Kind::Info)
                    } else {
                        (t("rp.tablet.call.free").to_owned(), act("rp_police_call_take", id(), false, t("rp.tablet.call.took").to_owned()))
                    };
                    let mut sub = val(c, "text").to_owned();
                    if let Ok(d) = val(c, "dist_m").parse::<i64>() {
                        sub = format!("{sub} · {}", tf("rp.give.dist", &[&d]));
                    }
                    if let Some(age) = seconds(val(c, "age_s")) {
                        sub = format!("{sub} · {age}");
                    }
                    Row { icon: "alert", sub, ..row(who(val(c, "name"), val(c, "passport")), value, kind) }
                })
                .collect();
            if out.is_empty() {
                out.push(nothing("rp.tablet.none"));
            }
            out
        }
        View::Warrants => {
            let mut out = Vec::new();
            let mut revokes = Vec::new();
            for w in tb.section("rp_warrant") {
                let id = || vec![("id", val(w, "id").to_owned())];
                let raid = val(w, "state") == "raid";
                let (value, kind) = if raid {
                    (t("rp.tablet.warrant.raid").to_owned(), view(View::Raid))
                } else {
                    (t("rp.tablet.warrant.serve").to_owned(), act("rp_warrant_serve", id(), false, t("rp.tablet.warrant.served").to_owned()))
                };
                let mut sub = format!("{}: {}", who(val(w, "name"), val(w, "passport")), val(w, "reason"));
                if let Some(left) = seconds(val(w, "left_s")).filter(|_| !raid) {
                    sub = format!("{sub} · {}", tf("rp.tablet.warrant.left", &[&left]));
                }
                if let Ok(d) = val(w, "dist_m").parse::<i64>() {
                    sub = format!("{sub} · {}", tf("rp.give.dist", &[&d]));
                }
                let name = if val(w, "property_name").is_empty() { val(w, "property") } else { val(w, "property_name") };
                out.push(Row { icon: "door", sub, value_tone: raid.then_some(BAD), ..row(format!("№{} · {name}", val(w, "id")), value, kind) });
                if !raid {
                    let revoke = act("rp_warrant_revoke", id(), false, t("rp.tablet.warrant.revoked").to_owned());
                    revokes.push(Row { icon: "x", rule_above: revokes.is_empty(), sub: val(w, "by").to_owned(), ..row(tf("rp.tablet.warrant.revoke", &[&val(w, "id")]), "", revoke) });
                }
            }
            if out.is_empty() {
                out.push(nothing("rp.tablet.none"));
            }
            out.extend(revokes);
            out.push(Row { dim: true, rule_above: true, ..info(t(if lead { "rp.tablet.warrant.how" } else { "rp.tablet.warrant.how_low" }), "") });
            out
        }
        View::Stolen => {
            let mut out: Vec<Row> = tb
                .section("rp_stolen")
                .map(|s| {
                    let check = act("rp_plate_check", vec![("plate", val(s, "plate").to_owned())], false, t("rp.tablet.sent").to_owned());
                    Row { icon: "car", sub: format!("{} · {}", val(s, "note"), val(s, "by")), ..row(val(s, "plate"), t("rp.tablet.stolen.check"), check) }
                })
                .collect();
            if out.is_empty() {
                out.push(nothing("rp.tablet.none"));
            }
            out
        }
        View::Plate => {
            let plate = tb.key("plate");
            if plate.is_empty() {
                return vec![nothing("rp.tablet.plate.none"), Row { icon: "car", ..row(t("rp.tablet.plate"), "", ask(Ask::Plate)) }];
            }
            let mut out = Vec::new();
            if !tb.flag("plate_found") {
                out.push(Row { head: Some(plate.to_owned()), dim: true, ..info(t("rp.tablet.plate.unknown"), "") });
            } else {
                let stolen = tb.flag("plate_stolen");
                out.push(Row { head: Some(plate.to_owned()), ..info(t("rp.tablet.plate.car"), tb.key("plate_name")) });
                out.push(info(t("rp.tablet.plate.owner"), who(tb.key("plate_owner"), tb.key("plate_passport"))));
                out.push(info(t("rp.tablet.plate.state"), t(&format!("rp.tablet.state.{}", tb.key("plate_state")))));
                out.push(Row { sub: tb.key("plate_stolen_note").to_owned(), value_tone: stolen.then_some(BAD), ..info(t("rp.tablet.plate.stolen"), yes_no(stolen)) });
                let wanted = tb.flag("plate_wanted");
                out.push(Row { sub: tb.key("plate_wanted_reason").to_owned(), value_tone: wanted.then_some(BAD), ..info(t("rp.tablet.person.wanted"), yes_no(wanted)) });
                out.push(info(t("rp.tablet.plate.license"), yes_no(tb.flag("plate_license"))));
                if let Some(due) = tb.num("plate_fines_due").filter(|d| *d > 0) {
                    out.push(Row { value_tone: Some(BAD), ..info(t("rp.tablet.plate.fines"), format!("$ {}", grouped(due))) });
                }
                let mark = act("rp_plate_stolen", vec![("plate", plate.to_owned()), ("on", u8::from(!stolen).to_string())], false, t("rp.tablet.plate.marked").to_owned());
                out.push(Row { icon: "alert", rule_above: true, toggle: Some(stolen), ..row(t("rp.tablet.plate.mark"), "", mark) });
                let owner = act("rp_passport_check", vec![("passport", tb.key("plate_passport").to_owned())], false, t("rp.tablet.sent").to_owned());
                out.push(Row { icon: "card", ..row(t("rp.tablet.plate.check_owner"), "", owner) });
            }
            out.push(Row { icon: "car", rule_above: true, ..row(t("rp.tablet.plate"), "", ask(Ask::Plate)) });
            out
        }
        View::Person => {
            let passport = tb.key("person_passport");
            if passport.is_empty() {
                return vec![nothing("rp.tablet.person.none"), Row { icon: "card", ..row(t("rp.tablet.passport"), "", ask(Ask::Passport)) }];
            }
            let name = tb.key("person_name");
            let wanted = tb.flag("person_wanted");
            let mut out = vec![Row { head: Some(name.to_owned()), ..info(t("rp.apply.passport"), super::super::rp::passport_text(passport)) }];
            out.push(info(t("rp.tablet.person.born"), tb.key("person_born")));
            if !tb.key("person_faction").is_empty() {
                out.push(info(t("rp.tablet.person.faction"), tb.key("person_faction")));
            }
            out.push(info(t("rp.tablet.person.licenses"), tb.key("person_licenses").replace(',', ", ")));
            out.push(Row { sub: tb.key("person_wanted_reason").to_owned(), value_tone: wanted.then_some(BAD), ..info(t("rp.tablet.person.wanted"), yes_no(wanted)) });
            if let Some(due) = tb.num("person_fines_due").filter(|d| *d > 0) {
                out.push(Row { value_tone: Some(BAD), ..info(t("rp.tablet.plate.fines"), format!("$ {}", grouped(due))) });
            }
            let mut head = Some(t("rp.tablet.person.cases").to_owned());
            for c in tb.section("rp_person_case") {
                let term = seconds(val(c, "term_s")).unwrap_or_default();
                out.push(Row { head: head.take(), sub: val(c, "by").to_owned(), ..info(val(c, "charges"), term) });
            }
            let mut head = Some(t("rp.tablet.person.fines").to_owned());
            for f in tb.section("rp_person_fine") {
                out.push(Row { head: head.take(), sub: val(f, "by").to_owned(), ..info(val(f, "reason"), format!("$ {}", val(f, "amount"))) });
            }
            let mut head = Some(t("rp.tablet.person.cars").to_owned());
            for c in tb.section("rp_person_vehicle") {
                let stolen = val(c, "stolen") == "1";
                let state = if stolen { t("rp.tablet.plate.stolen").to_owned() } else { t(&format!("rp.tablet.state.{}", val(c, "state"))).to_owned() };
                let check = act("rp_plate_check", vec![("plate", val(c, "plate").to_owned())], false, t("rp.tablet.sent").to_owned());
                out.push(Row { head: head.take(), icon: "car", sub: val(c, "name").to_owned(), value_tone: stolen.then_some(BAD), ..row(val(c, "plate"), state, check) });
            }
            let mut head = Some(t("rp.tablet.person.property").to_owned());
            for p in tb.section("rp_person_property") {
                let kind = if lead {
                    ask(Ask::Warrant { passport: passport.to_owned(), name: name.to_owned(), property: val(p, "id").to_owned(), title: val(p, "name").to_owned() })
                } else {
                    Kind::Info
                };
                let value = if lead { t("rp.tablet.warrant.issue").to_owned() } else { String::new() };
                out.push(Row { head: head.take(), icon: "building", ..row(val(p, "name"), value, kind) });
            }
            out.push(Row { icon: "alert", rule_above: true, ..row(t("rp.tablet.person.bolo"), "", ask(Ask::Bolo { passport: passport.to_owned(), name: name.to_owned() })) });
            out.push(Row { icon: "card", ..row(t("rp.tablet.passport"), "", ask(Ask::Passport)) });
            out
        }
        View::Raid => {
            if !tb.flag("raid") {
                return vec![nothing("rp.tablet.raid.none")];
            }
            let mut out = vec![Row { head: Some(tb.key("raid_name").to_owned()), ..info(t("rp.tablet.raid.left"), seconds(tb.key("raid_left_s")).unwrap_or_default()) }];
            out.push(Row { dim: true, ..info(t("rp.tablet.raid.search"), "") });
            let mut head = Some(t("rp.tablet.raid.found").to_owned());
            for f in tb.section("rp_raid_found") {
                let taken = val(f, "what") == "stolen";
                out.push(Row { head: head.take(), icon: "car", value_tone: taken.then_some(BAD), ..info(val(f, "text"), "") });
            }
            let mut head = Some(t("rp.tablet.raid.intruders").to_owned());
            for i in tb.section("rp_intruder") {
                let far = val(i, "dist_m").parse::<i64>().map_or_else(|_| String::new(), |d| tf("rp.give.dist", &[&d]));
                out.push(Row { head: head.take(), icon: "user", value_tone: Some(BAD), ..info(who(val(i, "name"), val(i, "passport")), far) });
            }
            out.push(Row { icon: "logout", rule_above: true, ..row(t("rp.tablet.raid.end"), "", act("rp_raid_end", Vec::new(), false, t("rp.tablet.raid.ended").to_owned())) });
            out
        }
        View::Gear => {
            let kit = tb.flag("kit");
            let mut out = Vec::new();
            if kit {
                out.push(Row { icon: "check", ..row(t("rp.tablet.gear.return"), t("rp.tablet.gear.has"), act("rp_kit_return", Vec::new(), false, t("rp.tablet.gear.returned").to_owned())) });
                let cam = tb.flag("bodycam");
                let turn = act("rp_bodycam", vec![("on", u8::from(!cam).to_string())], false, t("rp.tablet.gear.cam_done").to_owned());
                out.push(Row { icon: "sliders", toggle: Some(cam), ..row(t("rp.tablet.gear.cam"), "", turn) });
                out.push(Row { icon: "chat", rule_above: true, sub: t("rp.tablet.gear.radio_sub").to_owned(), ..row(t("rp.tablet.gear.radio"), "", ask(Ask::Radio { dept: false })) });
                out.push(Row { icon: "chat", ..row(t("rp.tablet.gear.radio_d"), "", ask(Ask::Radio { dept: true })) });
            } else {
                out.push(Row { icon: "shield", sub: t("rp.tablet.gear.take_sub").to_owned(), ..row(t("rp.tablet.gear.take"), "", act("rp_kit_take", Vec::new(), false, t("rp.tablet.gear.taken").to_owned())) });
            }
            out.push(Row { dim: true, rule_above: true, ..info(t("rp.tablet.gear.keys"), "") });
            out
        }
        View::Journal => {
            let mut out = vec![Row { icon: "repeat", ..row(t("rp.tablet.journal.load"), "", act("rp_bodycam_log", Vec::new(), false, t("rp.tablet.journal.asked").to_owned())) }];
            if lead {
                out.push(Row { icon: "card", ..row(t("rp.tablet.journal.of"), "", ask(Ask::Journal)) });
            }
            let mut head = (!tb.key("bodycam_of").is_empty()).then(|| tf("rp.tablet.journal.whose", &[&tb.key("bodycam_of")]));
            for j in tb.section("rp_bodycam") {
                let off = val(j, "cam") == "0";
                let mut sub = val(j, "text").to_owned();
                if off {
                    sub = format!("{sub} · {}", t("rp.tablet.journal.off")).trim_start_matches(" · ").to_owned();
                }
                out.push(Row { head: head.take(), sub, value_tone: off.then_some(BAD), ..info(val(j, "title"), val(j, "target")) });
            }
            out
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn tablet(keys: &[(&str, &str)], rows: &[(&str, &[(&str, &str)])]) -> Rp {
        let own = |kv: &[(&str, &str)]| kv.iter().map(|(k, v)| (k.to_string(), v.to_string())).collect::<Vec<_>>();
        Rp { tablet: RpTablet { keys: own(keys), rows: rows.iter().map(|(n, kv)| (n.to_string(), own(kv))).collect() }, ..Default::default() }
    }

    fn acts(list: &[Row]) -> Vec<(&'static str, Vec<(&'static str, String)>)> {
        list.iter().filter_map(|r| if let Kind::RpAct { cmd, keys, .. } = &r.kind { Some((*cmd, keys.clone())) } else { None }).collect()
    }

    #[test]
    fn the_tablet_is_the_police_on_duty_s_and_its_home_counts_the_lists() {
        assert_eq!(rows(View::Home, &Rp::default()).len(), 1);
        let rp = tablet(
            &[("tablet", "1"), ("anpr", "1"), ("calls_open", "2"), ("raid", "1"), ("raid_name", "Гараж Banner"), ("raid_left_s", "600"), ("anpr_plate", "LE00007"), ("plate", "LE00007")],
            &[("rp_call", &[("id", "3")]), ("rp_call", &[("id", "4")]), ("rp_wanted", &[("name", "Пётр")])],
        );
        let list = rows(View::Home, &rp);
        let by = |v: View| list.iter().find(|r| r.kind == view(v)).unwrap_or_else(|| panic!("{v:?}"));
        assert_eq!((by(View::Calls).value.as_str(), by(View::Wanted).value.as_str(), by(View::Stolen).value.as_str()), ("2", "1", "0"));
        assert_eq!(by(View::Raid).sub, "Гараж Banner");
        // The last plate looked up is a row; the reader is turned off with one press.
        assert!(list.iter().any(|r| r.kind == view(View::Plate)));
        assert_eq!(acts(&list), vec![("rp_anpr", vec![("on", "0".to_owned())])]);
        assert_eq!(main_value(&rp.tablet), t("rp.tablet.raid"));
        assert_eq!(View::Raid.back(), Page::Police(View::Home));
        assert_eq!(View::Home.back(), Page::Main);
    }

    #[test]
    fn a_call_is_taken_then_closed_and_a_warrant_served_or_revoked() {
        let rp = tablet(
            &[("tablet", "1"), ("police_lead", "1")],
            &[
                ("rp_call", &[("id", "3"), ("name", "Пётр"), ("text", "Ограбление"), ("taken", "0"), ("mine", "0")]),
                ("rp_call", &[("id", "4"), ("name", "Анна"), ("taken", "1"), ("mine", "1")]),
                ("rp_call", &[("id", "5"), ("name", "Олег"), ("taken", "1"), ("mine", "0"), ("taken_by", "Иван Петров")]),
                ("rp_warrant", &[("id", "7"), ("name", "Пётр"), ("property", "bert_house"), ("property_name", "Дом"), ("state", "active"), ("left_s", "3600"), ("reason", "Склад")]),
                ("rp_warrant", &[("id", "8"), ("name", "Анна"), ("property", "g"), ("state", "raid")]),
            ],
        );
        let id = |n: &str| vec![("id", n.to_owned())];
        assert_eq!(acts(&rows(View::Calls, &rp)), vec![("rp_police_call_take", id("3")), ("rp_police_call_close", id("4"))]);
        let w = rows(View::Warrants, &rp);
        assert_eq!(acts(&w), vec![("rp_warrant_serve", id("7")), ("rp_warrant_revoke", id("7"))]);
        assert!(w.iter().any(|r| r.kind == view(View::Raid)) && w[0].label == "№7 · Дом");
    }

    #[test]
    fn a_passport_looked_up_gives_a_notice_and_a_lieutenant_a_warrant() {
        let person: &[(&str, &[(&str, &str)])] = &[
            ("rp_person_vehicle", &[("plate", "LE00007"), ("name", "Vapid"), ("state", "garage"), ("stolen", "1")]),
            ("rp_person_property", &[("id", "bert_house"), ("name", "Дом на Пич-Палм")]),
        ];
        let keys = [("tablet", "1"), ("person_passport", "123456"), ("person_name", "Пётр Иванов"), ("person_wanted", "1")];
        let officer = rows(View::Person, &tablet(&keys, person));
        assert!(officer.iter().all(|r| !matches!(&r.kind, Kind::WriteTo(Write::Police(Ask::Warrant { .. })))));
        assert_eq!(acts(&officer), vec![("rp_plate_check", vec![("plate", "LE00007".to_owned())])]);
        let mut lead_keys = keys.to_vec();
        lead_keys.push(("police_lead", "1"));
        let lead = rows(View::Person, &tablet(&lead_keys, person));
        let warrant = Ask::Warrant { passport: "123456".into(), name: "Пётр Иванов".into(), property: "bert_house".into(), title: "Дом на Пич-Палм".into() };
        assert!(lead.iter().any(|r| r.kind == ask(warrant.clone())));
        assert_eq!(
            warrant.order("Скупка краденого".into()).unwrap().1,
            vec![("passport", "123456".to_owned()), ("property", "bert_house".to_owned()), ("reason", "Скупка краденого".to_owned())]
        );
        assert_eq!(warrant.home(), Page::Police(View::Warrants));
        let bolo = Ask::Bolo { passport: "123456".into(), name: "Пётр Иванов".into() };
        assert!(lead.iter().any(|r| r.kind == ask(bolo.clone())));
        assert_eq!(bolo.order("Грабёж".into()).unwrap().0, "rp_bolo_add");
    }

    #[test]
    fn what_is_typed_is_checked_before_it_is_sent() {
        assert_eq!(Ask::Plate.order("le-00007".into()).unwrap().1, vec![("plate", "LE00007".to_owned())]);
        assert!(Ask::Plate.order(" - ".into()).is_err());
        assert_eq!(Ask::Passport.order("123 456".into()).unwrap().1, vec![("passport", "123456".to_owned())]);
        assert!(Ask::Passport.order("12345".into()).is_err());
        assert!(Ask::Journal.order("abc".into()).is_err());
        assert_eq!(Ask::Radio { dept: true }.order("Приём".into()).unwrap(), ("rp_radio", vec![("ch", "d".to_owned()), ("text", "Приём".to_owned())], t("rp.tablet.gear.said").to_owned()));
        assert_eq!(Ask::Plate.home(), Page::Police(View::Plate));
    }

    #[test]
    fn the_gear_the_raid_and_the_journal() {
        let no_kit = rows(View::Gear, &tablet(&[("tablet", "1")], &[]));
        assert_eq!(acts(&no_kit), vec![("rp_kit_take", Vec::new())]);
        let kit = rows(View::Gear, &tablet(&[("tablet", "1"), ("kit", "1"), ("bodycam", "1")], &[]));
        assert_eq!(acts(&kit), vec![("rp_kit_return", Vec::new()), ("rp_bodycam", vec![("on", "0".to_owned())])]);
        assert!(kit.iter().any(|r| r.kind == ask(Ask::Radio { dept: false })));
        let raid = tablet(
            &[("tablet", "1"), ("raid", "1"), ("raid_name", "Дом")],
            &[("rp_raid_found", &[("what", "stolen"), ("text", "Vapid, номер LE00008: в угоне")]), ("rp_intruder", &[("name", "Анна"), ("passport", "654321")])],
        );
        let list = rows(View::Raid, &raid);
        assert_eq!(acts(&list), vec![("rp_raid_end", Vec::new())]);
        assert!(list.iter().any(|r| r.label.starts_with("Vapid")) && list.iter().any(|r| r.label.starts_with("Анна")));
        assert_eq!(rows(View::Raid, &tablet(&[("tablet", "1")], &[])).len(), 1);
        let journal = tablet(
            &[("tablet", "1"), ("police_lead", "1"), ("bodycam_of", "Иван Петров")],
            &[("rp_bodycam", &[("title", "Штраф"), ("target", "Пётр"), ("text", "$250"), ("cam", "0")])],
        );
        let list = rows(View::Journal, &journal);
        assert_eq!(acts(&list), vec![("rp_bodycam_log", Vec::new())]);
        assert!(list.iter().any(|r| r.kind == ask(Ask::Journal)));
        let entry = list.last().unwrap();
        assert!(entry.label == "Штраф" && entry.value == "Пётр" && entry.sub.starts_with("$250 · "));
    }
}
