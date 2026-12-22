//! LinkoArts: an RP server's pages of Home for a newcomer and for applying (15 Dec 2026, the video
//! K3i6OW8iWxA's items 3, 10 and 18; `РП-новичок-каталог-заявки-договор-15.12.md`).
//!
//! * «Кем быть»: the server's paths (`[rp_career]`), each with what one does, what it pays, what
//!   it needs and its first step (the step after the licence once it is held), «Показать на
//!   карте» for that step's place (the nearest of its kind), and for a service its catalog's page
//!   and the application.
//! * «Службы»: the catalog (`[rp_service]`): the station, the area, what it needs, the rank one
//!   enters at, who is on duty and online; the station marked; the application.
//! * The application: a form of three lines (why, experience, time online), from the place of
//!   applications or from the catalog; «Моё заявление»: its state, the interview (when by the
//!   player's clock, where, set by whom, marked), taking it back, and for a day the decision with
//!   its reason.
//! * A leader's «Заявления»: each with its form, an interview set (when, then where) or moved,
//!   accepting, refusing with a reason typed.
//!
//! The texts of the paths and services are the server's: F10 shows nothing of them till they come.

use super::*;

/// How long ahead an interview may be set from the menu, minutes.
const INTERVIEW_IN: [i64; 5] = [15, 30, 60, 120, 1440];

/// The places of a faction's own: where a leader may hold an interview besides its place of
/// applications.
fn faction_kinds(faction: &str) -> &'static [&'static str] {
    match faction {
        "police" => &["police"],
        "ems" => &["hospital"],
        "lawyer" => &["court"],
        _ => &[],
    }
}

/// A newcomer: no faction, no shift, no home, no property.
pub(super) fn newcomer(rp: &Rp) -> bool {
    rp.faction.id.is_empty() && !rp.job.active && rp.home.id.is_empty() && rp.owned.is_empty()
}

/// The place to mark: the nearest of `kind` on the RP map, else `place` (its name from the map, or
/// none known: the id). `None`: neither.
fn mark_place(rp: &Rp, kind: &str, place: &str) -> Option<(String, String)> {
    if !kind.is_empty()
        && let Some(p) = rp.places.iter().filter(|p| p.kind == kind).min_by_key(|p| p.dist_m.unwrap_or(i64::MAX))
    {
        return Some((p.id.clone(), p.name.clone()));
    }
    if place.is_empty() {
        return None;
    }
    let name = rp.places.iter().find(|p| p.id == place).map_or_else(|| place.to_owned(), |p| p.name.clone());
    Some((place.to_owned(), name))
}

fn mark_row(label: String, id: &str, name: &str, what: &str) -> Row {
    Row { icon: "pin", ..row(label, name.to_owned(), act("rp_mark", vec![("what", what.to_owned()), ("id", id.to_owned())], false, tf("rp.mark.set", &[&name]))) }
}

/// Lines of a text of the server's under `head`, wrapped.
fn text_rows(out: &mut Vec<Row>, head: &str, text: &str) {
    let mut head = Some(t(head).to_owned());
    for line in super::paragraphs(text) {
        out.push(Row { head: head.take(), ..row(line, "", Kind::Info) });
    }
}

/// The application to `faction` may be filed: why not, else `None`.
fn apply_refusal(rp: &Rp, faction: &str) -> Option<String> {
    if rp.faction.id == faction {
        Some(t("rp.service.yours").to_owned())
    } else if !rp.faction.id.is_empty() {
        Some(t("rp.refused.in_faction").to_owned())
    } else if !rp.applied.is_empty() {
        Some(t("rp.refused.applied").to_owned())
    } else {
        None
    }
}

/// «Подать заявление» to a service (its faction, and the police's department it is): its form, or
/// dim with why not.
fn apply_row(rp: &Rp, s: &linkomods::RpService) -> Row {
    let why = apply_refusal(rp, &s.faction);
    let form = Write::Apply { faction: s.faction.clone(), dept: s.dept.clone(), title: s.title.clone(), step: 0, why: String::new(), exp: String::new() };
    let kind = if why.is_some() { Kind::Info } else { Kind::WriteTo(form) };
    Row { icon: "shield", value_tone: Some(ACCENT_FG), dim: why.is_some(), reason: why, ..row(t("rp.service.apply"), "", kind) }
}

/// An interview's time: the player's clock, and how far ahead.
fn interview_when(at: u64) -> String {
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    if at > now { format!("{} · {}", when(at), left_text((at - now) as i64)) } else { when(at) }
}

/// The rows of the main page for these: «Кем быть», «Службы», «Моё заявление» (each `None` while
/// the server sends nothing of it).
pub(super) fn main_rows(rp: &Rp) -> (Option<Row>, Option<Row>, Option<Row>) {
    let careers = (!rp.careers.is_empty()).then(|| Row {
        icon: "flag",
        sub: t("rp.careers.sub").to_owned(),
        value_tone: newcomer(rp).then_some(ACCENT_FG),
        ..row(t("rp.careers"), "", Kind::Go(Page::Careers))
    });
    let services = (!rp.services.is_empty()).then(|| {
        // Each faction once (the police's departments share one).
        let mut seen: Vec<&str> = Vec::new();
        let mut duty = 0;
        for s in &rp.services {
            if !seen.contains(&s.faction.as_str()) {
                seen.push(&s.faction);
                duty += s.on_duty.unwrap_or(0);
            }
        }
        Row { icon: "shield", sub: t("rp.services.sub").to_owned(), ..row(t("rp.services"), tf("rp.services.on_duty", &[&duty]), Kind::Go(Page::Services)) }
    });
    let a = &rp.my_apply;
    let mine = if !rp.applied.is_empty() {
        let value = match a.interview_at {
            Some(at) if a.state == "interview" => tf("rp.myapply.interview", &[&when(at)]),
            _ => t("rp.apply.sent_state").to_owned(),
        };
        Some(Row { icon: "book", value_tone: Some(ACCENT_FG), sub: t("rp.myapply.sub").to_owned(), ..row(t("rp.myapply"), value, Kind::Go(Page::MyApply)) })
    } else if !a.result.is_empty() {
        let yes = a.result == "accepted";
        let value = t(if yes { "rp.myapply.accepted" } else { "rp.myapply.rejected" }).to_owned();
        Some(Row { icon: "book", value_tone: Some(if yes { OK } else { BAD }), sub: a.result_title.clone(), ..row(t("rp.myapply"), value, Kind::Go(Page::MyApply)) })
    } else {
        None
    };
    (careers, services, mine)
}

/// The rows of these pages.
pub(super) fn rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let loading = || {
        let loading = m.list_asked.is_some_and(|at| at.elapsed() < LIST_WAIT);
        Row { dim: true, ..row(t(if loading { "rp.list.loading" } else { "rp.services.none" }), "", Kind::Info) }
    };
    match m.page {
        Page::Careers => {
            let mut out: Vec<Row> = rp
                .careers
                .iter()
                .map(|c| {
                    let value = if c.open { String::new() } else { t("rp.careers.soon").to_owned() };
                    Row { icon: "arrow", sub: c.pay.clone(), dim: !c.open, ..row(c.title.clone(), value, Kind::CareerPick(c.clone())) }
                })
                .collect();
            if out.is_empty() {
                out.push(loading());
            }
            out
        }
        Page::Career => {
            let Some(c) = &m.career else { return Vec::new() };
            let c = rp.careers.iter().find(|x| x.id == c.id).unwrap_or(c);
            let mut out = Vec::new();
            text_rows(&mut out, "rp.career.what", &c.what);
            text_rows(&mut out, "rp.career.pay", &c.pay);
            text_rows(&mut out, "rp.career.needs", &c.needs);
            // The licence held: the step after it.
            let licensed = !c.exam.is_empty() && !c.then.is_empty() && rp.licenses.contains(&c.exam);
            let (step, kind, place) = if licensed { (&c.then, &c.then_kind, &c.then_place) } else { (&c.first, &c.place_kind, &c.place) };
            text_rows(&mut out, if licensed { "rp.career.licensed" } else { "rp.career.first" }, step);
            if let Some((id, name)) = mark_place(rp, kind, place) {
                out.push(Row { rule_above: true, ..mark_row(t("rp.mark").to_owned(), &id, &name, "place") });
            }
            if let Some(s) = rp.services.iter().find(|s| s.id == c.service) {
                out.push(Row { icon: "shield", ..row(t("rp.career.service"), s.title.clone(), Kind::ServicePick(s.clone())) });
                if s.open && licensed {
                    out.push(apply_row(rp, s));
                }
            }
            out
        }
        Page::Services => {
            let mut out = Vec::new();
            for s in &rp.services {
                let mut sub = vec![s.area.clone()];
                if !s.station.is_empty() && s.station != s.area {
                    sub.push(s.station.clone());
                }
                if let Some(d) = s.dist_m {
                    sub.push(tf("rp.give.dist", &[&d]));
                }
                let value = if s.open { tf("rp.services.on_duty", &[&s.on_duty.unwrap_or(0)]) } else { t("rp.careers.soon").to_owned() };
                let mine = rp.faction.id == s.faction;
                out.push(Row {
                    icon: "shield",
                    dim: !s.open,
                    sub: sub.into_iter().filter(|x| !x.is_empty()).collect::<Vec<_>>().join(" · "),
                    value_tone: mine.then_some(ACCENT_FG),
                    ..row(s.title.clone(), value, Kind::ServicePick(s.clone()))
                });
            }
            if out.is_empty() {
                out.push(loading());
            }
            out
        }
        Page::Service => {
            let Some(s) = &m.service else { return Vec::new() };
            let s = rp.services.iter().find(|x| x.id == s.id).unwrap_or(s);
            let mut out = Vec::new();
            text_rows(&mut out, "rp.service.about", &s.about);
            let station = if s.station.is_empty() { t("rp.service.no_station").to_owned() } else { s.station.clone() };
            out.push(Row { icon: "building", rule_above: true, ..row(t("rp.service.station"), station, Kind::Info) });
            if !s.area.is_empty() {
                out.push(Row { icon: "map", ..row(t("rp.service.area"), s.area.clone(), Kind::Info) });
            }
            if !s.rank.is_empty() {
                out.push(Row { icon: "user", ..row(t("rp.service.rank"), s.rank.clone(), Kind::Info) });
            }
            if s.open {
                out.push(Row { icon: "clock", ..row(t("rp.service.on_duty"), s.on_duty.unwrap_or(0).to_string(), Kind::Info) });
                out.push(Row { icon: "users", ..row(t("rp.service.members"), s.members.unwrap_or(0).to_string(), Kind::Info) });
            }
            text_rows(&mut out, "rp.service.needs", &s.needs);
            // The station a place of the map; else, a position the server gave (the mod's `service`).
            if !s.place.is_empty() {
                let name = if s.station.is_empty() { s.title.clone() } else { s.station.clone() };
                out.push(Row { rule_above: true, ..mark_row(t("rp.service.mark").to_owned(), &s.place, &name, "place") });
            } else if s.dist_m.is_some() {
                out.push(Row { rule_above: true, ..mark_row(t("rp.service.mark").to_owned(), &s.id, &s.title, "service") });
            }
            if s.open {
                out.push(apply_row(rp, s));
            } else {
                out.push(Row { dim: true, ..row(t("rp.service.closed"), "", Kind::Info) });
            }
            out
        }
        Page::MyApply => {
            let a = &rp.my_apply;
            let mut out = Vec::new();
            if !rp.applied.is_empty() {
                let title = if a.title.is_empty() { rp.applied.clone() } else { a.title.clone() };
                let state = if a.state == "interview" { t("rp.myapply.when").to_owned() } else { t("rp.apply.sent_state").to_owned() };
                out.push(Row { icon: "book", head: Some(title), value_tone: Some(ACCENT_FG), ..row(t("rp.myapply.state"), state, Kind::Info) });
                if let Some(at) = a.interview_at.filter(|_| a.state == "interview") {
                    out.push(Row { icon: "clock", ..row(t("rp.myapply.when"), interview_when(at), Kind::Info) });
                    let place = if a.interview_place_name.is_empty() { a.interview_place.clone() } else { a.interview_place_name.clone() };
                    out.push(Row { icon: "building", ..row(t("rp.myapply.place"), place.clone(), Kind::Info) });
                    if !a.interview_by.is_empty() {
                        out.push(Row { icon: "user", ..row(t("rp.myapply.by"), a.interview_by.clone(), Kind::Info) });
                    }
                    if !a.interview_place.is_empty() {
                        out.push(mark_row(t("rp.mark").to_owned(), &a.interview_place, &place, "place"));
                    }
                }
                out.push(Row { icon: "x", rule_above: true, ..row(t("rp.myapply.withdraw"), "", act("rp_application_withdraw", Vec::new(), true, t("rp.myapply.withdrawn").to_owned())) });
            } else if !a.result.is_empty() {
                let yes = a.result == "accepted";
                let value = t(if yes { "rp.myapply.accepted" } else { "rp.myapply.rejected" }).to_owned();
                let mut sub = a.result_title.clone();
                if let Some(at) = a.result_at {
                    sub = format!("{sub} · {}", when(at));
                }
                out.push(Row { icon: if yes { "check" } else { "x" }, head: Some(t("rp.myapply.result").to_owned()), sub, value_tone: Some(if yes { OK } else { BAD }), ..row(t("rp.myapply.state"), value, Kind::Info) });
                if !a.result_reason.is_empty() {
                    text_rows(&mut out, "rp.myapply.reason", &a.result_reason);
                }
            } else {
                out.push(Row { dim: true, ..row(t("rp.myapply.none"), "", Kind::Info) });
            }
            out
        }
        Page::Applications => {
            let mut out: Vec<Row> = rp
                .applications
                .iter()
                .map(|a| {
                    let (value, tone) = match a.interview_at {
                        Some(at) if a.state == "interview" => (tf("rp.myapply.interview", &[&when(at)]), Some(ACCENT_FG)),
                        _ => (t("rp.apply.new").to_owned(), None),
                    };
                    Row { icon: "user", sub: a.text.clone(), value_tone: tone, ..row(a.name.clone(), value, Kind::ApplicationPick(a.clone())) }
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.apply.none"), "", Kind::Info) });
            }
            out
        }
        Page::Application => {
            let Some(a) = &m.application else { return Vec::new() };
            let Some(a) = rp.applications.iter().find(|x| x.id == a.id) else {
                return vec![Row { dim: true, ..row(t("rp.apply.done"), "", Kind::Info) }];
            };
            let mut out = vec![Row { icon: "user", head: Some(a.name.clone()), ..row(t("rp.apply.passport"), super::super::rp::passport_text(&a.passport), Kind::Info) }];
            let via = match a.via.as_str() {
                "catalog" => t("rp.apply.via_catalog").to_owned(),
                "place" => t("rp.apply.via_place").to_owned(),
                _ => String::new(),
            };
            let filed = if a.at > 0 { when(a.at) } else { String::new() };
            out.push(Row { icon: "clock", sub: via, ..row(t("rp.apply.filed"), filed, Kind::Info) });
            text_rows(&mut out, "rp.apply.why", &a.text);
            if !a.exp.is_empty() {
                text_rows(&mut out, "rp.apply.exp", &a.exp);
            }
            if !a.hours.is_empty() {
                out.push(Row { icon: "clock", ..row(t("rp.apply.hours"), a.hours.clone(), Kind::Info) });
            }
            let set = a.state == "interview" && a.interview_at.is_some();
            if let Some(at) = a.interview_at.filter(|_| set) {
                let place = if a.interview_place_name.is_empty() { a.interview_place.clone() } else { a.interview_place_name.clone() };
                out.push(Row { icon: "clock", head: Some(t("rp.myapply.when").to_owned()), sub: place, ..row(interview_when(at), a.interview_by.clone(), Kind::Info) });
            }
            out.push(Row { icon: "clock", rule_above: true, value_tone: Some(ACCENT_FG), ..row(t(if set { "rp.apply.interview_move" } else { "rp.apply.interview" }), "", Kind::Go(Page::InterviewWhen)) });
            out.push(Row { icon: "check", ..row(t("rp.apply.accept"), "", act("rp_application_accept", vec![("id", a.id.clone())], false, tf("rp.apply.accepted", &[&a.name]))) });
            out.push(Row { icon: "x", ..row(t("rp.apply.reject"), "", Kind::WriteTo(Write::Reject { id: a.id.clone(), name: a.name.clone() })) });
            out
        }
        Page::InterviewWhen => {
            let Some(a) = &m.application else { return Vec::new() };
            let mut head = Some(tf("rp.apply.when_head", &[&a.name]));
            INTERVIEW_IN
                .iter()
                .map(|&min| {
                    let label = match min {
                        1440 => t("rp.apply.tomorrow").to_owned(),
                        m if m >= 60 => tf("rp.apply.in_hours", &[&(m / 60)]),
                        m => tf("rp.apply.in_min", &[&m]),
                    };
                    Row { icon: "clock", head: head.take(), ..row(label, "", Kind::InterviewWhen(min)) }
                })
                .collect()
        }
        Page::InterviewWhere => {
            let Some(a) = &m.application else { return Vec::new() };
            let min = m.interview_min.to_string();
            let send = |place: Option<&str>, name: &str| {
                let mut keys = vec![("id", a.id.clone()), ("in_min", min.clone())];
                if let Some(p) = place {
                    keys.push(("place", p.to_owned()));
                }
                act("rp_application_interview", keys, false, tf("rp.apply.interview_set", &[&a.name, &name]))
            };
            let mine = rp.faction.id.as_str();
            let office = format!("apply_{mine}");
            let office_name = rp.places.iter().find(|p| p.id == office).map_or_else(|| t("rp.apply.where_default").to_owned(), |p| p.name.clone());
            let mut out = vec![Row { icon: "pin", head: Some(t("rp.apply.where").to_owned()), sub: t("rp.apply.where_default").to_owned(), ..row(office_name.clone(), "", send(None, &office_name)) }];
            let kinds = faction_kinds(mine);
            for p in rp.places.iter().filter(|p| kinds.contains(&p.kind.as_str()) && p.id != office) {
                let dist = p.dist_m.map_or_else(String::new, |d| tf("rp.give.dist", &[&d]));
                out.push(Row { icon: "building", ..row(p.name.clone(), dist, send(Some(&p.id), &p.name)) });
            }
            out
        }
        _ => Vec::new(),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn the_mark_is_on_the_nearest_place_of_its_kind_else_on_the_place_named() {
        let place = |id: &str, kind: &str, d: i64| linkomods::RpPlace { id: id.into(), kind: kind.into(), name: id.to_uppercase(), dist_m: Some(d), ..Default::default() };
        let rp = Rp { places: vec![place("motel_far", "home", 900), place("motel_near", "home", 40), place("exam_taxi", "exam", 10)], ..Rp::default() };
        assert_eq!(mark_place(&rp, "home", "motel_far"), Some(("motel_near".into(), "MOTEL_NEAR".into())));
        assert_eq!(mark_place(&rp, "", "exam_taxi"), Some(("exam_taxi".into(), "EXAM_TAXI".into())));
        // Not on the map the mod wrote: the id, for the mod to look up among the server's places.
        assert_eq!(mark_place(&rp, "courier", "courier_ocean"), Some(("courier_ocean".into(), "courier_ocean".into())));
        assert_eq!(mark_place(&rp, "", ""), None);
    }

    #[test]
    fn an_application_is_filed_only_by_one_in_no_faction_with_none_open() {
        let mut rp = Rp::default();
        assert_eq!(apply_refusal(&rp, "police"), None);
        rp.applied = "ems".into();
        assert_eq!(apply_refusal(&rp, "police"), Some(t("rp.refused.applied").to_owned()));
        rp.applied.clear();
        rp.faction.id = "police".into();
        assert_eq!(apply_refusal(&rp, "police"), Some(t("rp.service.yours").to_owned()));
        assert_eq!(apply_refusal(&rp, "ems"), Some(t("rp.refused.in_faction").to_owned()));
        // A newcomer: nothing of the city's yet.
        assert!(!newcomer(&rp));
        assert!(newcomer(&Rp::default()));
    }
}
