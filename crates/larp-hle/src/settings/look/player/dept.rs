//! LinkoArts: the police's department on «Фракция» (the contract «РП-департаменты-договор-15.12.md»,
//! §9). The RP server sends the parts `zone` and `department` of `rp_panel`, the online mod writes
//! them into `[rp]` and its sections as they are, and these pages read them by name
//! ([`linkomods::RpDept`]).
//!
//! * «Фракция»: the department, its station (a mark), the zone the officer stands in and whether it
//!   is theirs; the rows below go to the pages here.
//! * «Подразделение»: the divisions (`rp_division_use`); a leader assigns their officers to one or
//!   takes them out (`rp_division_set`).
//! * «Автопарк»: the station's cars and boats (`rp_dept_car_take car=<id>`), the one out
//!   (`rp_dept_car_return`), a mark to the parking.
//! * «Вызовы 911»: the department's calls (take, close) and passing one to another department
//!   (`rp_dept_call_pass`); a case on «Задержанные и розыск» is passed the same way
//!   (`rp_case_handover`).

use super::*;

/// The department's pages.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(in crate::settings) enum View {
    Divisions,
    Member,
    Fleet,
    Calls,
    /// The departments a call or a case may be passed to ([`Pick`]).
    Pass,
}

/// What a row of these pages picked, for the page it opens.
#[derive(Debug, Clone, PartialEq)]
pub(in crate::settings) enum Pick {
    /// An officer of the department, for a leader to assign.
    Member { passport: String, name: String },
    /// A 911 call to pass to another department.
    Call { id: String },
    /// A suspect's case to pass to another department.
    Case { uid: String, name: String },
}

impl View {
    /// Where «Назад» goes from `self`, with what was picked.
    pub(super) fn back(self, pick: Option<&Pick>) -> Page {
        match self {
            View::Divisions | View::Fleet | View::Calls => Page::Faction,
            View::Member => Page::Dept(View::Divisions),
            View::Pass => match pick {
                Some(Pick::Case { .. }) => Page::Case,
                _ => Page::Dept(View::Calls),
            },
        }
    }

    /// The page's title.
    pub(super) fn title(self) -> &'static str {
        match self {
            View::Divisions | View::Member => "rp.dept.divisions",
            View::Fleet => "rp.dept.fleet",
            View::Calls => "rp.dept.calls",
            View::Pass => "rp.dept.pass",
        }
    }

    /// The page opened for `pick`.
    pub(super) fn of(pick: &Pick) -> Page {
        Page::Dept(match pick {
            Pick::Member { .. } => View::Member,
            Pick::Call { .. } | Pick::Case { .. } => View::Pass,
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

fn view(v: View) -> Kind {
    Kind::Go(Page::Dept(v))
}

/// Whether the player serves in a department (the police, with the part `department`).
pub(super) fn has(rp: &Rp) -> bool {
    !rp.dept.key("dept").is_empty()
}

/// The department's rows on «Фракция», under the rank: the department, the station, the zone, and
/// the rows to these pages.
pub(super) fn faction_rows(rp: &Rp) -> Vec<Row> {
    let d = &rp.dept;
    if !has(rp) {
        return Vec::new();
    }
    let name = if d.key("dept_name").is_empty() { d.key("dept") } else { d.key("dept_name") };
    let mut out = vec![Row { icon: "shield", head: Some(name.to_owned()), sub: d.key("dept_note").to_owned(), ..info(t("rp.dept.short"), d.key("dept_title")) }];
    if !d.key("dept_station").is_empty() {
        let station = d.key("dept_station");
        out.push(Row { icon: "pin", ..row(t("rp.dept.station"), "", act("rp_mark", vec![("what", "place".to_owned()), ("id", station.to_owned())], false, tf("rp.mark.set", &[&t("rp.dept.station")]))) });
    }
    if !d.key("zone").is_empty() {
        let mine = d.flag("in_zone");
        let zone = if d.key("zone_title").is_empty() { d.key("zone") } else { d.key("zone_title") };
        out.push(Row {
            icon: "map",
            sub: zone.to_owned(),
            value_tone: (!mine).then_some(BAD),
            ..info(t("rp.dept.zone"), t(if mine { "rp.dept.zone.mine" } else { "rp.dept.zone.out" }))
        });
    }
    let division = if d.key("division_title").is_empty() { d.key("division") } else { d.key("division_title") };
    out.push(Row { icon: "users", ..row(t("rp.dept.divisions"), division, view(View::Divisions)) });
    let car = [d.key("car_title"), d.key("car_plate")].iter().filter(|s| !s.is_empty()).copied().collect::<Vec<_>>().join(" · ");
    out.push(Row { icon: "car", ..row(t("rp.dept.fleet"), car, view(View::Fleet)) });
    let open = d.section("rp_dept_call").filter(|c| val(c, "taken") != "1").count();
    out.push(Row { icon: "alert", value_tone: (open > 0).then_some(ACCENT_FG), ..row(t("rp.dept.calls"), open.to_string(), view(View::Calls)) });
    out
}

/// A refusal code the server put in a row (`why`), in the player's words.
fn why(code: &str) -> String {
    super::super::rp::refusal(code)
}

pub(super) fn rows(v: View, rp: &Rp, pick: Option<&Pick>) -> Vec<Row> {
    let d = &rp.dept;
    if !has(rp) {
        return vec![nothing("rp.dept.none")];
    }
    let lead = d.flag("dept_lead");
    match v {
        View::Divisions => {
            let mut out = Vec::new();
            let mut head = Some(t("rp.dept.divisions.mine").to_owned());
            for x in d.section("rp_division") {
                let (id, title) = (val(x, "id"), val(x, "title"));
                let active = val(x, "active") == "1";
                let member = val(x, "member") == "1";
                let can = val(x, "can") == "1";
                let mut sub = Vec::new();
                if let Ok(rank) = val(x, "rank").parse::<i64>() {
                    sub.push(tf("rp.dept.from_rank", &[&rank]));
                }
                if !val(x, "license").is_empty() {
                    sub.push(t("rp.dept.test").to_owned());
                }
                let kind = if member && can && !active { act("rp_division_use", vec![("division", id.to_owned())], false, tf("rp.dept.division_used", &[&title])) } else { Kind::Info };
                let reason = (!member).then(|| t("rp.dept.not_assigned").to_owned());
                out.push(Row { icon: "users", head: head.take(), toggle: Some(active), dim: !member || !can, sub: sub.join(" · "), reason, ..row(title, "", kind) });
            }
            if out.is_empty() {
                out.push(nothing("rp.dept.divisions.none"));
            }
            if lead {
                let mut head = Some(t("rp.dept.members").to_owned());
                for x in d.section("rp_dept_member") {
                    let mut value = val(x, "rank_title").to_owned();
                    if val(x, "on_duty") == "1" {
                        value = format!("{value} · {}", t("rp.faction.on_duty")).trim_start_matches(" · ").to_owned();
                    }
                    let pick = Pick::Member { passport: val(x, "passport").to_owned(), name: val(x, "name").to_owned() };
                    out.push(Row { icon: "user", head: head.take(), sub: val(x, "division").to_owned(), ..row(val(x, "name"), value, Kind::DeptPick(pick)) });
                }
            }
            out
        }
        View::Member => {
            let Some(Pick::Member { passport, name }) = pick else { return Vec::new() };
            let member = d.section("rp_dept_member").find(|x| val(x, "passport") == passport.as_str());
            let theirs: Vec<&str> = member.map_or("", |x| val(x, "divisions")).split(',').map(str::trim).filter(|s| !s.is_empty()).collect();
            let mut out = vec![Row { head: Some(name.clone()), ..info(t("rp.apply.passport"), super::super::rp::passport_text(passport)) }];
            for x in d.section("rp_division") {
                let (id, title) = (val(x, "id"), val(x, "title"));
                if id == "patrol" {
                    continue;
                }
                let on = theirs.contains(&id);
                let keys = vec![("passport", passport.clone()), ("division", id.to_owned()), ("on", u8::from(!on).to_string())];
                let done = tf(if on { "rp.dept.division_out" } else { "rp.dept.division_in" }, &[name, &title]);
                out.push(Row { icon: "users", toggle: Some(on), ..row(title, "", act("rp_division_set", keys, false, done)) });
            }
            out
        }
        View::Fleet => {
            let mut out = Vec::new();
            if !d.key("car").is_empty() {
                let title = if d.key("car_title").is_empty() { d.key("car_model") } else { d.key("car_title") };
                out.push(Row { icon: "car", head: Some(t("rp.dept.fleet.out").to_owned()), sub: d.key("car_plate").to_owned(), ..info(title, "") });
                out.push(Row { icon: "x", ..row(t("rp.dept.fleet.return"), "", act("rp_dept_car_return", Vec::new(), false, t("rp.dept.fleet.returned").to_owned())) });
            }
            let mut head = Some(t("rp.dept.fleet.station").to_owned());
            for c in d.section("rp_fleet_car") {
                let ok = val(c, "ok") == "1";
                let name = val(c, "name");
                let mut sub = Vec::new();
                if let Ok(rank) = val(c, "rank").parse::<i64>() {
                    sub.push(tf("rp.dept.from_rank", &[&rank]));
                }
                if val(c, "ghost") == "1" {
                    sub.push(t("rp.dept.fleet.ghost").to_owned());
                }
                let kind = if ok { act("rp_dept_car_take", vec![("car", val(c, "id").to_owned())], false, tf("rp.dept.fleet.taken", &[&name])) } else { Kind::Info };
                let reason = (!ok).then(|| why(val(c, "why")));
                let icon = if matches!(val(c, "class"), "boat") { "anchor" } else { "car" };
                out.push(Row { icon, head: head.take(), dim: !ok, sub: sub.join(" · "), reason, ..row(name, if ok { t("rp.dept.fleet.take") } else { "" }, kind) });
            }
            if head.is_some() {
                out.push(nothing("rp.dept.fleet.none"));
            }
            out.push(Row { dim: true, rule_above: true, ..info(t("rp.dept.fleet.how"), "") });
            if !d.key("dept_station").is_empty() {
                let parking = format!("parking_{}", d.key("dept_station"));
                out.push(Row { icon: "pin", ..row(t("rp.dept.fleet.parking"), "", act("rp_mark", vec![("what", "place".to_owned()), ("id", parking)], false, tf("rp.mark.set", &[&t("rp.dept.fleet.parking")]))) });
            }
            out
        }
        View::Calls => {
            let mut out: Vec<Row> = Vec::new();
            for c in d.section("rp_dept_call") {
                let id = val(c, "id").to_owned();
                let ids = || vec![("id", id.clone())];
                let (value, kind) = if val(c, "mine") == "1" {
                    (t("rp.tablet.call.mine").to_owned(), act("rp_dept_call_close", ids(), false, t("rp.tablet.call.closed").to_owned()))
                } else if val(c, "taken") == "1" {
                    (tf("rp.tablet.call.taken", &[&val(c, "taken_by")]), Kind::Info)
                } else {
                    (t("rp.tablet.call.free").to_owned(), act("rp_dept_call_take", ids(), false, t("rp.tablet.call.took").to_owned()))
                };
                let mut sub = val(c, "text").to_owned();
                if !val(c, "zone_title").is_empty() {
                    sub = format!("{sub} · {}", val(c, "zone_title")).trim_start_matches(" · ").to_owned();
                }
                let out_of_zone = val(c, "out_of_zone") == "1";
                if out_of_zone {
                    sub = format!("{sub} · {}", t("rp.dept.call.out_of_zone")).trim_start_matches(" · ").to_owned();
                }
                out.push(Row { icon: "alert", sub, value_tone: out_of_zone.then_some(BAD), ..row(val(c, "name"), value, kind) });
                if val(c, "taken") != "1" || val(c, "mine") == "1" {
                    out.push(Row { icon: "arrow", ..row(tf("rp.dept.call.pass", &[&val(c, "name")]), "", Kind::DeptPick(Pick::Call { id })) });
                }
            }
            if out.is_empty() {
                out.push(nothing("rp.tablet.none"));
            }
            out
        }
        View::Pass => {
            let Some(pick) = pick else { return Vec::new() };
            let mut out = Vec::new();
            for x in d.section("rp_dept").filter(|x| val(x, "mine") != "1") {
                let on: i64 = val(x, "on_duty").parse().unwrap_or(0);
                let title = val(x, "title");
                let label = if val(x, "short").is_empty() { title.to_owned() } else { format!("{} · {title}", val(x, "short")) };
                let dept = ("dept", val(x, "id").to_owned());
                let kind = match (on > 0, pick) {
                    (false, _) | (_, Pick::Member { .. }) => Kind::Info,
                    (true, Pick::Call { id }) => act("rp_dept_call_pass", vec![("id", id.clone()), dept], false, tf("rp.dept.passed", &[&title])),
                    (true, Pick::Case { uid, .. }) => act("rp_case_handover", vec![("uid", uid.clone()), dept], false, tf("rp.dept.passed", &[&title])),
                };
                out.push(Row { icon: "shield", dim: on <= 0, reason: (on <= 0).then(|| t("rp.dept.nobody").to_owned()), ..row(label, tf("rp.dept.on_duty", &[&on]), kind) });
            }
            if out.is_empty() {
                out.push(nothing("rp.dept.pass.none"));
            }
            out
        }
    }
}

#[cfg(test)]
mod tests {
    use super::super::super::super::menu::linkomods::RpDept;
    use super::*;

    fn dept(keys: &[(&str, &str)], rows: &[(&str, &[(&str, &str)])]) -> Rp {
        let own = |kv: &[(&str, &str)]| kv.iter().map(|(k, v)| ((*k).to_owned(), (*v).to_owned())).collect::<Vec<_>>();
        Rp { dept: RpDept { keys: own(keys), rows: rows.iter().map(|(n, kv)| ((*n).to_owned(), own(kv))).collect() }, ..Rp::default() }
    }

    fn orders(rows: &[Row]) -> Vec<(&'static str, Vec<(&'static str, String)>)> {
        rows.iter().filter_map(|r| if let Kind::RpAct { cmd, keys, .. } = &r.kind { Some((*cmd, keys.clone())) } else { None }).collect()
    }

    #[test]
    fn no_department_no_rows() {
        let _g = crate::settings::test_globals();
        assert!(faction_rows(&Rp::default()).is_empty(), "not the police: «Фракция» as it was");
        assert_eq!(rows(View::Fleet, &Rp::default(), None).len(), 1);
    }

    #[test]
    fn faction_says_the_zone_and_marks_the_station() {
        let _g = crate::settings::test_globals();
        let rp = dept(&[("dept", "pd_capri"), ("dept_name", "Полиция Капри"), ("dept_station", "pd_capri"), ("zone", "lhp"), ("zone_title", "LHP"), ("in_zone", "0")], &[("rp_dept_call", &[("id", "1")]), ("rp_dept_call", &[("id", "2"), ("taken", "1")])]);
        let out = faction_rows(&rp);
        assert_eq!(out[0].head.as_deref(), Some("Полиция Капри"));
        assert_eq!(orders(&out), vec![("rp_mark", vec![("what", "place".to_owned()), ("id", "pd_capri".to_owned())])]);
        let zone = out.iter().find(|r| r.label == t("rp.dept.zone")).unwrap();
        assert_eq!((zone.value.as_str(), zone.value_tone), (t("rp.dept.zone.out"), Some(BAD)), "out of one's own zone is said");
        let calls = out.iter().find(|r| r.label == t("rp.dept.calls")).unwrap();
        assert_eq!(calls.value, "1", "the open calls, not the taken ones");
    }

    #[test]
    fn a_division_is_used_only_where_assigned_and_allowed() {
        let _g = crate::settings::test_globals();
        let rp = dept(
            &[("dept", "vcpd")],
            &[
                ("rp_division", &[("id", "patrol"), ("title", "Патруль"), ("member", "1"), ("can", "1"), ("active", "1")]),
                ("rp_division", &[("id", "k9"), ("title", "K9"), ("rank", "2"), ("license", "k9"), ("member", "1"), ("can", "1"), ("active", "0")]),
                ("rp_division", &[("id", "swat"), ("title", "SWAT"), ("member", "0"), ("can", "0"), ("active", "0")]),
                ("rp_dept_member", &[("passport", "123456"), ("name", "Иван")]),
            ],
        );
        let out = rows(View::Divisions, &rp, None);
        assert_eq!(orders(&out), vec![("rp_division_use", vec![("division", "k9".to_owned())])], "not the active one, not one not assigned");
        assert!(!out.iter().any(|r| matches!(r.kind, Kind::DeptPick(_))), "the members only to a leader");
        let mut lead = rp.clone();
        lead.dept.keys.push(("dept_lead".to_owned(), "1".to_owned()));
        let out = rows(View::Divisions, &lead, None);
        let pick = out.iter().find_map(|r| if let Kind::DeptPick(p) = &r.kind { Some(p.clone()) } else { None }).expect("a leader picks an officer");
        assert_eq!(View::of(&pick), Page::Dept(View::Member));
        let set = |d: &str| ("rp_division_set", vec![("passport", "123456".to_owned()), ("division", d.to_owned()), ("on", "1".to_owned())]);
        assert_eq!(orders(&rows(View::Member, &lead, Some(&pick))), vec![set("k9"), set("swat")], "not the patrol, which is everyone's");
    }

    #[test]
    fn a_car_is_taken_by_its_id_and_one_not_allowed_says_why() {
        let _g = crate::settings::test_globals();
        let rp = dept(
            &[("dept", "vcpd"), ("dept_station", "vcpd_tequesta"), ("car", "c1"), ("car_title", "Buffalo"), ("car_plate", "VC123")],
            &[("rp_fleet_car", &[("id", "c2"), ("name", "Lowline"), ("ok", "1")]), ("rp_fleet_car", &[("id", "c3"), ("name", "Coquette"), ("ok", "0"), ("why", "low_rank")])],
        );
        let out = rows(View::Fleet, &rp, None);
        assert_eq!(
            orders(&out),
            vec![
                ("rp_dept_car_return", Vec::new()),
                ("rp_dept_car_take", vec![("car", "c2".to_owned())]),
                ("rp_mark", vec![("what", "place".to_owned()), ("id", "parking_vcpd_tequesta".to_owned())]),
            ]
        );
        let no = out.iter().find(|r| r.label == "Coquette").unwrap();
        assert_eq!((no.dim, no.reason.clone()), (true, Some(super::super::super::rp::refusal("low_rank"))));
    }

    #[test]
    fn a_call_or_a_case_is_passed_to_a_department_with_someone_on_duty() {
        let _g = crate::settings::test_globals();
        let rp = dept(
            &[("dept", "pd_capri")],
            &[
                ("rp_dept_call", &[("id", "7"), ("name", "Анна"), ("text", "Драка"), ("out_of_zone", "1")]),
                ("rp_dept_call", &[("id", "8"), ("name", "Пётр"), ("taken", "1"), ("taken_by", "Олег")]),
                ("rp_dept", &[("id", "pd_capri"), ("short", "CPD"), ("title", "Полиция Капри"), ("on_duty", "2"), ("mine", "1")]),
                ("rp_dept", &[("id", "so_vicedale"), ("short", "VDSO"), ("title", "Шериф"), ("on_duty", "1")]),
                ("rp_dept", &[("id", "lhp"), ("short", "LHP"), ("title", "LHP"), ("on_duty", "0")]),
            ],
        );
        let calls = rows(View::Calls, &rp, None);
        assert_eq!(orders(&calls), vec![("rp_dept_call_take", vec![("id", "7".to_owned())])]);
        let picks: Vec<&Kind> = calls.iter().map(|r| &r.kind).filter(|k| matches!(k, Kind::DeptPick(_))).collect();
        assert_eq!(picks.len(), 1, "a call taken by another is not passed");
        let call = Pick::Call { id: "7".to_owned() };
        let pass = rows(View::Pass, &rp, Some(&call));
        assert_eq!(pass.len(), 2, "not one's own department");
        assert_eq!(orders(&pass), vec![("rp_dept_call_pass", vec![("id", "7".to_owned()), ("dept", "so_vicedale".to_owned())])], "nobody on duty: not passed");
        let case = Pick::Case { uid: "12".to_owned(), name: "Иван".to_owned() };
        assert_eq!(orders(&rows(View::Pass, &rp, Some(&case))), vec![("rp_case_handover", vec![("uid", "12".to_owned()), ("dept", "so_vicedale".to_owned())])]);
        assert_eq!((View::Pass.back(Some(&case)), View::Pass.back(Some(&call))), (Page::Case, Page::Dept(View::Calls)));
    }
}
