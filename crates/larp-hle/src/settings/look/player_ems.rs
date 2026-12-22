//! LinkoArts: EMS deeper in F10 (server `ems.rs`, «РП-EMS-глубже-договор-15.12.md», 15 Dec 2026).
//!
//! * «EMS» (a medic on duty, the server's part `ems`): the crew's status, the kit and its restock,
//!   the calls by priority (one call: take, close; the dispatcher, rank 4+: priority, assign), the
//!   hurt near (one patient: exam, the diagnosis, the kit's items, revive, stretcher, the car, a bed,
//!   the operation, discharge), the crews, the reports.
//! * «Здоровье» (the one hurt, part `health`): blood, bleeding, the leg, the wounds, the bed and the
//!   bill so far; leaving the hospital.
//!
//! * A treatment under way (`ems_treating*`: anyone's, a medic or not): what, whom or by whom, how
//!   long is left, and for the one treating «Прервать лечение» ([`treating_rows`]).
//!
//! The orders go through the mod as they are (`rp_ems_*`); the server's refusals are its own texts.

use crate::settings::menu::rpems::{EmsRow, RpEms};
use super::*;

/// The crew's statuses (server `STATUSES`).
const STATUSES: [&str; 6] = ["free", "enroute", "onscene", "transport", "hospital", "break"];

/// The treatment under way, with «Прервать лечение» for the one treating; nothing without one (the
/// mod writes `ems_treating*` only while it goes on).
fn treating_rows(e: &RpEms) -> Vec<Row> {
    if e.key("ems_treating").is_empty() {
        return Vec::new();
    }
    let mine = e.key("ems_treating_mine") == "1";
    let who = match e.key("ems_treating_name") {
        "" => String::new(),
        name => tf(if mine { "rp.ems.treating.whom" } else { "rp.ems.treating.by" }, &[&name]),
    };
    let left = e.key("ems_treating_s").parse::<i64>().map_or_else(|_| String::new(), left_text);
    let mut out = vec![Row { icon: "clock", sub: who, value_tone: Some(ACCENT_FG), ..row(e.key("ems_treating"), left, Kind::Info) }];
    if mine {
        out.push(Row { icon: "x", ..row(t("rp.ems.cancel"), "", act("rp_ems_cancel", Vec::new(), false, t("rp.ems.cancelled").to_owned())) });
    }
    out
}

/// The help offered to the one near (or to oneself: `aid_to` empty), as the mod's key gives it.
fn aid_row(e: &RpEms) -> Option<Row> {
    let offered = e.key("aid_act") == "1" && !e.key("aid_text").is_empty() && e.key("ems_treating").is_empty();
    offered.then(|| Row { icon: "cross", ..row(e.key("aid_text"), "", act("rp_aid", vec![("uid", e.key("aid_to").to_owned())], false, t("admin.done").to_owned())) })
}

/// The main page's rows: a treatment under way or the help offered, «EMS» for a medic on duty,
/// «Здоровье» when hurt.
pub(super) fn main_rows(rp: &Rp, out: &mut Vec<Row>) {
    let e = &rp.ems;
    out.extend(treating_rows(e));
    out.extend(aid_row(e));
    if e.on_duty() {
        let urgent = e.calls.iter().filter(|c| c.num("priority") == Some(1)).count();
        let value = if e.calls.is_empty() { status_text(e.key("ems_status")) } else { tf("rp.ems.calls_count", &[&e.calls.len()]) };
        out.push(Row {
            icon: "cross",
            sub: t("rp.ems.sub").to_owned(),
            value_tone: (urgent > 0).then_some(BAD),
            ..row(t("rp.ems"), value, Kind::Go(Page::Ems))
        });
    }
    if e.hurt() {
        let blood = e.key("inj_blood").parse::<i64>().unwrap_or(100);
        let bad = blood < 60 || e.key("inj_bleeding").parse::<i64>().unwrap_or(0) >= 2 || e.key("inj_cardiac") == "1";
        out.push(Row {
            icon: "cross",
            sub: t("rp.health.sub").to_owned(),
            value_tone: bad.then_some(BAD),
            ..row(t("rp.health"), format!("{blood} %"), Kind::Go(Page::Health))
        });
    }
}

fn status_text(s: &str) -> String {
    if s.is_empty() { String::new() } else { t(&format!("rp.ems.st.{s}")).to_owned() }
}

fn level(n: i64) -> String {
    t(&format!("rp.health.lvl.{}", n.clamp(0, 3))).to_owned()
}

fn dist(r: &EmsRow) -> String {
    r.num("dist_m").map_or_else(String::new, |d| tf("rp.give.dist", &[&d]))
}

/// The rows of the EMS's pages and of «Здоровье».
pub(super) fn rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let e = &rp.ems;
    let mut out = if matches!(m.page, Page::Ems | Page::EmsPatient | Page::Health) { treating_rows(e) } else { Vec::new() };
    out.extend(page_rows(m, e));
    out
}

fn page_rows(m: &Menu, e: &RpEms) -> Vec<Row> {
    match m.page {
        Page::Ems => ems_rows(e),
        Page::EmsStatus => STATUSES
            .iter()
            .map(|s| {
                let on = e.key("ems_status") == *s;
                Row { toggle: Some(on), ..row(status_text(s), "", act("rp_ems_status", vec![("status", s.to_string())], false, tf("rp.ems.status_set", &[&status_text(s)]))) }
            })
            .collect(),
        Page::EmsCall => call_rows(m, e),
        Page::EmsPatient => patient_rows(m, e),
        Page::EmsReports => {
            let mut out = vec![Row { icon: "repeat", ..row(t("rp.ems.reports.ask"), "", act("rp_ems_reports", Vec::new(), false, t("rp.ems.reports.asked").to_owned())) }];
            if e.reports.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.ems.reports.none"), "", Kind::Info) });
            }
            for r in &e.reports {
                let paid = r.num("paid").unwrap_or(0);
                let sub = format!("{} · {}", r.get("medics"), r.get("summary"));
                out.push(Row { icon: "book", sub, ..row(format!("№ {} · {}", r.get("id"), r.get("patient")), format!("$ {}", grouped(paid)), Kind::Info) });
                if !r.get("note").is_empty() {
                    out.push(Row { dim: true, ..row(r.get("note").to_owned(), "", Kind::Info) });
                }
            }
            out
        }
        Page::Health => health_rows(e),
        _ => Vec::new(),
    }
}

fn ems_rows(e: &RpEms) -> Vec<Row> {
    let mut out = vec![Row { icon: "flag", ..row(t("rp.ems.status"), status_text(e.key("ems_status")), Kind::Go(Page::EmsStatus)) }];
    let kit: Vec<String> = e.items.iter().map(|i| format!("{} {}", i.get("title"), i.get("n"))).collect();
    out.push(Row { icon: "card", sub: kit.join(" · "), ..row(t("rp.ems.kit"), "", Kind::Info) });
    out.push(Row { icon: "repeat", ..row(t("rp.ems.restock"), "", act("rp_ems_restock", Vec::new(), false, t("rp.ems.restocked").to_owned())) });
    if !e.key("ems_hospital").is_empty() {
        out.push(row(tf("rp.ems.beds", &[&e.key("ems_hospital")]), e.key("ems_beds_free").to_owned(), Kind::Info));
    }
    let mut head = Some(t("rp.ems.calls").to_owned());
    for c in &e.calls {
        let p = c.num("priority").unwrap_or(2);
        let mut sub = vec![tf("rp.ems.priority", &[&p])];
        if !c.get("text").is_empty() {
            sub.push(c.get("text").to_owned());
        }
        if c.flag("taken") {
            sub.push(tf("rp.ems.call.by", &[&c.get("by")]));
        }
        out.push(Row {
            head: head.take(),
            icon: "pin",
            sub: sub.join(" · "),
            value_tone: (p == 1).then_some(BAD),
            ..row(format!("{} · {}", c.get("id"), c.get("name")), dist(c), Kind::EmsCall(c.get("id").to_owned()))
        });
    }
    if head.is_some() {
        out.push(Row { head: head.take(), dim: true, ..row(t("rp.ems.calls_none"), "", Kind::Info) });
    }
    let mut head = Some(t("rp.ems.patients").to_owned());
    for p in &e.patients {
        let state = if p.get("state") == "down" { t("rp.ems.p.down") } else { t("rp.ems.p.up") };
        let sub = format!("{} · {} %{}", state, p.get("blood"), if p.get("title").is_empty() { String::new() } else { format!(" · {}", p.get("title")) });
        let bad = p.flag("cardiac") || p.num("bleeding").unwrap_or(0) >= 2;
        out.push(Row { head: head.take(), icon: "user", sub, value_tone: bad.then_some(BAD), ..row(p.get("name").to_owned(), dist(p), Kind::EmsPatient(p.get("uid").to_owned())) });
    }
    if head.is_some() {
        out.push(Row { head: head.take(), dim: true, ..row(t("rp.ems.patients_none"), "", Kind::Info) });
    }
    let mut head = Some(t("rp.ems.crew").to_owned());
    for c in &e.crew {
        let mut value = status_text(c.get("status"));
        if !c.get("call").is_empty() {
            value = format!("{value} · {}", c.get("call"));
        }
        out.push(Row { head: head.take(), icon: "users", sub: c.get("rank_title").to_owned(), ..row(c.get("name").to_owned(), value, Kind::Info) });
    }
    out.push(Row { icon: "book", rule_above: true, ..row(t("rp.ems.reports"), "", Kind::Go(Page::EmsReports)) });
    out
}

fn call_rows(m: &Menu, e: &RpEms) -> Vec<Row> {
    let Some(id) = &m.ems_call else { return Vec::new() };
    let Some(c) = e.calls.iter().find(|c| c.get("id") == id) else {
        return vec![Row { dim: true, ..row(t("rp.ems.call.gone"), "", Kind::Info) }];
    };
    let p = c.num("priority").unwrap_or(2);
    let mut out = vec![Row { head: Some(format!("{} · {}", c.get("id"), c.get("name"))), value_tone: (p == 1).then_some(BAD), ..row(t("rp.ems.priority_title"), p.to_string(), Kind::Info) }];
    if !c.get("text").is_empty() {
        out.push(row(c.get("text").to_owned(), "", Kind::Info));
    }
    if let Some(age) = c.num("age_s") {
        out.push(row(t("rp.ems.call.when"), left_text(age), Kind::Info));
    }
    if !dist(c).is_empty() {
        out.push(row(t("rp.lawyer.dist"), dist(c), Kind::Info));
    }
    if c.flag("taken") {
        out.push(row(t("rp.ems.call.taken_by"), c.get("by").to_owned(), Kind::Info));
    }
    let key = || vec![("id", id.clone())];
    if !c.flag("mine") {
        out.push(Row { icon: "check", rule_above: true, ..row(t("rp.ems.call.take"), "", act("rp_ems_call_take", key(), false, tf("rp.ems.call.taken", &[id]))) });
    }
    out.push(Row { icon: "logout", ..row(t("rp.ems.call.close"), "", act("rp_ems_call_close", key(), false, tf("rp.ems.call.closed", &[id]))) });
    // The dispatcher: rank 4 and above.
    if e.key("ems_rank").parse::<i64>().unwrap_or(0) >= 4 {
        let mut head = Some(t("rp.ems.dispatch").to_owned());
        for n in 1..=3 {
            let keys = vec![("id", id.clone()), ("priority", n.to_string())];
            out.push(Row { head: head.take(), toggle: Some(n == p), ..row(tf("rp.ems.call.set_priority", &[&n]), "", act("rp_ems_call_priority", keys, false, t("rp.ems.call.priority_set").to_owned())) });
        }
        for w in &e.crew {
            let keys = vec![("id", id.clone()), ("uid", w.get("uid").to_owned())];
            out.push(Row { icon: "users", sub: status_text(w.get("status")), ..row(tf("rp.ems.call.assign", &[&w.get("name")]), "", act("rp_ems_call_assign", keys, false, tf("rp.ems.call.assigned", &[&w.get("name")]))) });
        }
    }
    out
}

fn patient_rows(m: &Menu, e: &RpEms) -> Vec<Row> {
    let Some(uid) = &m.ems_patient else { return Vec::new() };
    let Some(p) = e.patients.iter().find(|p| p.get("uid") == uid) else {
        return vec![Row { dim: true, ..row(t("rp.ems.p.gone"), "", Kind::Info) }];
    };
    let name = p.get("name").to_owned();
    let down = p.get("state") == "down";
    let mut out = vec![Row { head: Some(name.clone()), ..row(t("rp.ems.p.state"), if down { t("rp.ems.p.down") } else { t("rp.ems.p.up") }, Kind::Info) }];
    let blood = p.num("blood").unwrap_or(100);
    out.push(Row { value_tone: (blood < 60).then_some(BAD), ..row(t("rp.health.blood"), format!("{blood} %"), Kind::Info) });
    if p.flag("cardiac") {
        out.push(Row { value_tone: Some(BAD), ..row(t("rp.ems.p.cardiac"), "", Kind::Info) });
    }
    if !p.get("title").is_empty() {
        out.push(row(p.get("title").to_owned(), "", Kind::Info));
    }
    if !p.get("bed").is_empty() {
        out.push(row(t("rp.health.bed"), p.get("bed").to_owned(), Kind::Info));
    }
    let who = || vec![("uid", uid.clone())];
    out.push(Row { icon: "search", rule_above: true, ..row(t("rp.ems.p.exam"), "", act("rp_ems_exam", who(), false, tf("rp.ems.p.examined", &[&name]))) });
    // The diagnosis: the wounds of the last examined, when it is this one.
    if e.key("ems_diag_uid") == uid.as_str() && p.flag("examined") {
        let mut head = Some(t("rp.ems.p.wounds").to_owned());
        for w in &e.diag {
            let needs: Vec<String> = w.get("needs").split(',').filter(|n| !n.is_empty()).map(|n| t(&format!("rp.ems.need.{n}")).to_owned()).collect();
            out.push(Row { head: head.take(), icon: "cross", sub: needs.join(" · "), value_tone: (w.num("bleed").unwrap_or(0) >= 2).then_some(BAD), ..row(w.get("title").to_owned(), "", Kind::Info) });
        }
        let mut head = Some(t("rp.ems.kit").to_owned());
        for i in &e.items {
            let n = i.num("n").unwrap_or(0);
            let keys = vec![("uid", uid.clone()), ("item", i.get("id").to_owned())];
            out.push(Row {
                head: head.take(),
                dim: n == 0,
                ..row(tf("rp.ems.p.use", &[&i.get("title")]), n.to_string(), act("rp_ems_treat", keys, false, tf("rp.ems.p.used", &[&i.get("title")])))
            });
        }
    } else {
        out.push(Row { dim: true, ..row(t("rp.ems.p.need_exam"), "", Kind::Info) });
    }
    if down {
        out.push(Row { icon: "cross", rule_above: true, ..row(t("rp.revive"), "", Kind::Revive(uid.clone(), name.clone())) });
    }
    let carried = p.flag("carried");
    out.push(Row {
        icon: "users",
        rule_above: !down,
        toggle: Some(carried),
        ..row(
            t("rp.ems.p.carry"),
            "",
            act("rp_ems_carry", vec![("uid", uid.clone()), ("on", if carried { "0" } else { "1" }.to_owned())], false, tf(if carried { "rp.ems.p.carry_off" } else { "rp.ems.p.carry_on" }, &[&name])),
        )
    });
    if p.flag("loaded") {
        out.push(Row { icon: "door", ..row(t("rp.ems.p.unload"), "", act("rp_ems_unload", who(), false, tf("rp.ems.p.unloaded", &[&name]))) });
    } else {
        out.push(Row { icon: "car", ..row(t("rp.ems.p.load"), "", act("rp_ems_load", who(), false, tf("rp.ems.p.loaded", &[&name]))) });
    }
    if p.get("bed").is_empty() {
        out.push(Row { icon: "building", ..row(t("rp.ems.p.admit"), "", act("rp_ems_admit", who(), false, tf("rp.ems.p.admitted", &[&name]))) });
    } else {
        out.push(Row { icon: "cross", ..row(t("rp.ems.p.surgery"), "", act("rp_ems_surgery", who(), false, tf("rp.ems.p.operating", &[&name]))) });
        out.push(Row { icon: "check", ..row(t("rp.ems.p.discharge"), "", act("rp_ems_discharge", who(), false, tf("rp.ems.p.discharged", &[&name]))) });
    }
    out
}

fn health_rows(e: &RpEms) -> Vec<Row> {
    if !e.hurt() {
        return vec![Row { dim: true, ..row(t("rp.health.ok"), "", Kind::Info) }];
    }
    let mut out = Vec::new();
    if e.key("inj_cardiac") == "1" {
        out.push(Row { value_tone: Some(BAD), ..row(t("rp.ems.p.cardiac"), "", Kind::Info) });
    }
    let blood = e.key("inj_blood").parse::<i64>().unwrap_or(100);
    out.push(Row { value_tone: (blood < 60).then_some(BAD), sub: e.key("inj_title").to_owned(), ..row(t("rp.health.blood"), format!("{blood} %"), Kind::Info) });
    let bleeding = e.key("inj_bleeding").parse::<i64>().unwrap_or(0);
    out.push(Row { value_tone: (bleeding >= 2).then_some(BAD), ..row(t("rp.health.bleeding"), level(bleeding), Kind::Info) });
    let limp = e.key("inj_limp").parse::<i64>().unwrap_or(0);
    if limp > 0 {
        out.push(row(t("rp.health.limp"), t(&format!("rp.health.limp.{}", limp.min(2))), Kind::Info));
    }
    let treating = e.key("ems_treating");
    if !treating.is_empty() {
        out.push(Row { value_tone: Some(ACCENT_FG), ..row(treating.to_owned(), tf("rp.ems.treating_s", &[&e.key("ems_treating_s")]), Kind::Info) });
    }
    let mut head = Some(t("rp.health.wounds").to_owned());
    for w in &e.wounds {
        let mut sub = Vec::new();
        for (k, key) in [("bandaged", "rp.ems.need.bandage"), ("tourniquet", "rp.ems.need.tourniquet"), ("splinted", "rp.ems.need.splint")] {
            if w.flag(k) {
                sub.push(t(key).to_owned());
            }
        }
        out.push(Row { head: head.take(), icon: "cross", sub: sub.join(" · "), value_tone: (w.num("bleed").unwrap_or(0) >= 2).then_some(BAD), ..row(w.get("title").to_owned(), "", Kind::Info) });
    }
    if let Some(bill) = e.key("inj_case").parse::<i64>().ok().filter(|b| *b > 0) {
        out.push(Row { icon: "wallet", rule_above: true, ..row(t("rp.health.bill"), format!("$ {}", grouped(bill)), Kind::Info) });
    }
    if !e.key("inj_bed").is_empty() {
        out.push(Row { icon: "building", rule_above: true, ..row(t("rp.health.bed"), e.key("inj_bed").to_owned(), Kind::Info) });
        out.push(Row { icon: "logout", ..row(t("rp.health.leave"), "", act("rp_ems_leave", Vec::new(), false, t("rp.health.left").to_owned())) });
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    fn ems_from(text: &str) -> Rp {
        let lobby = crate::settings::menu::linkomods::tests_parse(text);
        lobby.rp.unwrap()
    }

    #[test]
    fn a_medic_sees_calls_patients_and_a_patient_its_wounds() {
        let rp = ems_from(
            "[rp]\nfirst_name=Иван\nems_status=enroute\nems_rank=4\nems_diag_uid=12\nems_hospital=Больница\nems_beds_free=7\n\
             [rp_ems_call]\nid=m1\npriority=1\nname=Ольга\ntext=Ранен в ногу\ntaken=1\nby=Иван\nmine=1\ndist_m=40\n\
             [rp_ems_patient]\nuid=12\nname=Ольга\nblood=55\nstate=down\ntitle=Огнестрел\nexamined=1\nbleeding=2\n\
             [rp_ems_diag]\nid=1\ntitle=Огнестрельное ранение ноги\nbleed=3\nneeds=tourniquet,bandage\n\
             [rp_ems_item]\nid=bandage\ntitle=Бинт\nn=10\n[rp_ems_item]\nid=defib\ntitle=Дефибриллятор\nn=0\n\
             [rp_ems_crew]\nuid=3\nname=Пётр\nstatus=free\n",
        );
        assert!(rp.ems.on_duty() && !rp.ems.hurt());
        let mut main = Vec::new();
        main_rows(&rp, &mut main);
        assert_eq!(main.len(), 1);
        assert_eq!(main[0].kind, Kind::Go(Page::Ems));
        let mut m = Menu::default();
        m.page = Page::Ems;
        let list = rows(&m, &rp);
        assert!(list.iter().any(|r| r.kind == Kind::EmsCall("m1".into()) && r.value_tone == Some(BAD)));
        assert!(list.iter().any(|r| r.kind == Kind::EmsPatient("12".into())));
        m.page = Page::EmsPatient;
        m.ems_patient = Some("12".into());
        let list = rows(&m, &rp);
        let treat: Vec<&Row> = list.iter().filter(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_ems_treat", .. })).collect();
        assert_eq!(treat.len(), 2);
        assert!(treat[1].dim, "no defibrillator charges left");
        assert!(list.iter().any(|r| matches!(&r.kind, Kind::Revive(u, _) if u == "12")));
        m.page = Page::EmsCall;
        m.ems_call = Some("m1".into());
        let list = rows(&m, &rp);
        assert!(list.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_ems_call_assign", .. })));
        assert!(!list.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_ems_call_take", .. })), "taken by me already");
    }

    #[test]
    fn the_hurt_see_their_wounds_and_may_leave_the_bed() {
        let rp = ems_from(
            "[rp]\nfirst_name=Ольга\ninj_blood=72\ninj_bleeding=0\ninj_limp=1\ninj_title=Перелом ноги\ninj_bed=Больница\ninj_case=430\n\
             [rp_wound]\nid=1\ntitle=Перелом ноги\nbleed=0\nsplinted=1\n",
        );
        let mut main = Vec::new();
        main_rows(&rp, &mut main);
        assert_eq!(main[0].kind, Kind::Go(Page::Health));
        let mut m = Menu::default();
        m.page = Page::Health;
        let list = rows(&m, &rp);
        assert!(list.iter().any(|r| r.label == "Перелом ноги"));
        assert!(list.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_ems_leave", .. })));
    }
}
