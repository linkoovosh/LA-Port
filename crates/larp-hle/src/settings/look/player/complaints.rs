//! LinkoArts: complaints about faction employees and internal affairs on Home (the server's
//! `complaints.rs`, 15 Dec 2026; the contract `РП-жалобы-договор-15.12.md`).
//!
//! - «Жалобы» in the RP group (while the server sends `complaint_days`): one's own complaints,
//!   those about one, and for internal affairs (rank 4–5 of another faction, admins) and leaders
//!   the queue; «Подать жалобу», «Статистика департаментов».
//! - Filing: the employee's passport (typed: the server is asked what its journal would attach,
//!   `rp_complaint_check`), when (pressed: now, 5 min … a day ago), what happened and the evidence
//!   (typed), then `rp_complaint_file`.
//! - A complaint: the employee, the complainant, the time, the text and evidence, the deadline,
//!   the server's journal (the events about this player lit), the decision and the appeal; the
//!   buttons the server's `can` allows: take, decide (a verdict, a fine's amount, then the reason
//!   typed), appeal (typed), judge the appeal (keep or another verdict, then the reason).

use super::*;

/// How long ago, minutes, «Когда» steps through.
pub(super) const AGO: [i64; 8] = [0, 5, 15, 30, 60, 120, 360, 1440];
/// A fine's amounts internal affairs pick from (up to the server's `complaint_fine_max`).
const FINES: [i64; 5] = [250, 500, 1000, 2500, 5000];

/// What the complaints' pages keep.
#[derive(Debug, Clone, Default, PartialEq)]
pub(super) struct Draft {
    /// The complaint looked at.
    pub(super) id: String,
    /// The complaint being written: the employee's passport, «Когда» (its place in [`AGO`]), what
    /// happened, the evidence.
    pub(super) passport: String,
    pub(super) ago: usize,
    pub(super) text: String,
    pub(super) evidence: String,
    /// The decision being written: the verdict (`keep` on an appeal), the fine, whether it is the
    /// appeal's.
    pub(super) verdict: Option<(String, i64, bool)>,
}

/// What is typed for a complaint (on [`Page::Write`]).
#[derive(Debug, Clone, PartialEq)]
pub(in crate::settings) enum Field {
    Passport,
    Text,
    Evidence,
    Appeal,
    Reason,
}

/// What a row of the complaints' pages does.
#[derive(Debug, Clone, PartialEq)]
pub(in crate::settings) enum Do {
    /// A new complaint (the draft emptied).
    New,
    Pick(String),
    /// «Когда»: the next step of [`AGO`].
    When,
    /// A verdict picked (the reason is typed next): verdict, fine, the appeal's.
    Verdict(String, i64, bool),
    File,
}

fn key<'a>(rp: &'a Rp, k: &str) -> &'a str {
    rp.complaint_keys.iter().rev().find(|(n, _)| n == k).map_or("", |(_, v)| v.as_str())
}

fn num(rp: &Rp, k: &str) -> Option<i64> {
    key(rp, k).parse().ok()
}

fn get<'a>(kv: &'a [(String, String)], k: &str) -> &'a str {
    kv.iter().find(|(n, _)| n == k).map_or("", |(_, v)| v.as_str())
}

fn get_num(kv: &[(String, String)], k: &str) -> Option<i64> {
    get(kv, k).parse().ok()
}

fn sections<'a>(rp: &'a Rp, name: &'a str) -> impl Iterator<Item = &'a [(String, String)]> + 'a {
    rp.complaint_sections.iter().filter(move |(n, _)| n == name).map(|(_, kv)| kv.as_slice())
}

/// Whether the server has complaints.
pub(super) fn on(rp: &Rp) -> bool {
    !key(rp, "complaint_days").is_empty()
}

/// «Жалобы» in the RP group.
pub(super) fn main_row(rp: &Rp) -> Option<Row> {
    if !on(rp) {
        return None;
    }
    let queue = num(rp, "complaint_queue").unwrap_or(0);
    let mine = sections(rp, "rp_complaint").filter(|c| matches!(get(c, "role"), "from" | "about") && matches!(get(c, "state"), "open" | "review" | "appealed")).count();
    let (value, tone) = if queue > 0 {
        (tf("rp.complaint.queue", &[&queue]), Some(ACCENT_FG))
    } else if mine > 0 {
        (tf("rp.complaint.open_count", &[&mine]), None)
    } else {
        (String::new(), None)
    };
    Some(Row { icon: "flag", sub: t("rp.complaint.sub").to_owned(), value_tone: tone, ..row(t("rp.complaint"), value, Kind::Go(Page::Complaints)) })
}

/// A complaint's state in a few words.
fn state_text(c: &[(String, String)]) -> (String, Option<Rgb>) {
    let fin = get(c, "final_title");
    match get(c, "state") {
        _ if get(c, "overdue") == "1" => (t("rp.complaint.state.overdue").to_owned(), Some(BAD)),
        "open" => (t("rp.complaint.state.open").to_owned(), None),
        "review" => (tf("rp.complaint.state.review", &[&get(c, "reviewer")]), None),
        "appealed" => (t("rp.complaint.state.appealed").to_owned(), Some(ACCENT_FG)),
        "closed" if get(c, "appeal_result") == "overturned" => (tf("rp.complaint.state.changed", &[&fin]), None),
        _ => (fin.to_owned(), None),
    }
}

fn verdict_title(rp: &Rp, v: &str) -> String {
    if v == "keep" {
        return t("rp.complaint.keep").to_owned();
    }
    sections(rp, "rp_complaint_verdict").find(|x| get(x, "id") == v).map_or_else(|| v.to_owned(), |x| get(x, "title").to_owned())
}

fn money(n: i64) -> String {
    format!("$ {}", grouped(n))
}

/// The rows of the complaints' pages.
pub(super) fn rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    match m.page {
        Page::Complaints => list_rows(rp),
        Page::Complaint => one_rows(m, rp),
        Page::ComplaintNew => new_rows(m, rp),
        Page::ComplaintStats => stats_rows(rp),
        _ => Vec::new(),
    }
}

fn list_rows(rp: &Rp) -> Vec<Row> {
    let mut out = vec![
        Row { icon: "chat", sub: tf("rp.complaint.new.sub", &[&num(rp, "complaint_window_h").unwrap_or(48)]), ..row(t("rp.complaint.new"), "", Kind::Complaint(Do::New)) },
        Row { icon: "info", ..row(t("rp.complaint.stats"), "", Kind::Go(Page::ComplaintStats)) },
    ];
    let groups: [(&str, &[&str]); 3] = [("rp.complaint.group.ia", &["review", "appeal"]), ("rp.complaint.group.mine", &["from"]), ("rp.complaint.group.about", &["about"])];
    let mut any = false;
    for (head_key, roles) in groups {
        let mut head = Some(t(head_key).to_owned());
        for c in sections(rp, "rp_complaint").filter(|c| roles.contains(&get(c, "role"))) {
            any = true;
            let (value, tone) = state_text(c);
            let who = if get(c, "role") == "about" { get(c, "from_name") } else { get(c, "about_name") };
            let sub = format!("{} · {}", get(c, "faction_title"), get(c, "text").chars().take(60).collect::<String>());
            let icon = if get(c, "can").is_empty() { "user" } else { "alert" };
            let first = head.take();
            out.push(Row { icon, head: first.clone(), rule_above: first.is_some(), sub, value_tone: tone, ..row(tf("rp.complaint.title", &[&get(c, "id"), &who]), value, Kind::Complaint(Do::Pick(get(c, "id").to_owned()))) });
        }
    }
    if !any {
        out.push(Row { dim: true, rule_above: true, ..row(t("rp.complaint.none"), "", Kind::Info) });
    }
    out
}

fn one_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let Some(c) = sections(rp, "rp_complaint").find(|c| get(c, "id") == m.complaint.id) else {
        return vec![Row { dim: true, ..row(t("rp.complaint.gone"), "", Kind::Info) }];
    };
    let id = get(c, "id").to_owned();
    let mut out = Vec::new();
    let (state, tone) = state_text(c);
    let mut about = format!("{} · {}", get(c, "about_name"), super::super::rp::passport_text(get(c, "about_passport")));
    if get_num(c, "about_warnings").unwrap_or(0) > 0 {
        about = format!("{about} · {}", tf("rp.complaint.warnings", &[&get(c, "about_warnings")]));
    }
    out.push(Row { icon: "shield", head: Some(tf("rp.complaint.title", &[&id, &get(c, "faction_title")])), sub: get(c, "about_rank_title").to_owned(), ..row(t("rp.complaint.employee"), about, Kind::Info) });
    out.push(Row { icon: "user", ..row(t("rp.complaint.from"), format!("{} · {}", get(c, "from_name"), super::super::rp::passport_text(get(c, "from_passport"))), Kind::Info) });
    if let Some(at) = get_num(c, "happened") {
        out.push(Row { icon: "clock", ..row(t("rp.complaint.when"), when(at.max(0) as u64), Kind::Info) });
    }
    let mut head = Some(t("rp.complaint.what").to_owned());
    for line in paragraphs(get(c, "text")) {
        out.push(Row { head: head.take(), ..row(line, "", Kind::Info) });
    }
    if !get(c, "evidence").is_empty() {
        out.push(Row { icon: "card", sub: get(c, "evidence").to_owned(), ..row(t("rp.complaint.evidence"), "", Kind::Info) });
    }
    let due = match (get(c, "state"), get_num(c, "due_left_s")) {
        ("open" | "review", Some(s)) if s > 0 => tf("rp.complaint.due", &[&left_text(s)]),
        _ => String::new(),
    };
    out.push(Row { icon: "flag", sub: due, value_tone: tone, ..row(t("rp.complaint.state"), state, Kind::Info) });
    // The server's journal.
    let events: Vec<&[(String, String)]> = sections(rp, "rp_complaint_event").filter(|e| get(e, "complaint") == id).collect();
    let total = get_num(c, "events_total").unwrap_or(events.len() as i64);
    let mut head = Some(tf("rp.complaint.journal", &[&events.len(), &total]));
    for e in &events {
        let mut label = get(e, "title").to_owned();
        if !get(e, "target_name").is_empty() {
            label = format!("{label}: {}", get(e, "target_name"));
        }
        let mut under: Vec<String> = Vec::new();
        for k in ["detail", "place"] {
            if !get(e, k).is_empty() {
                under.push(get(e, k).to_owned());
            }
        }
        if !get(e, "witnesses").is_empty() {
            under.push(tf("rp.complaint.witnesses", &[&get(e, "witnesses")]));
        }
        if get(e, "duty") == "0" {
            under.push(t("rp.complaint.off_duty").to_owned());
        }
        let at = get_num(e, "at").map_or_else(String::new, |a| when(a.max(0) as u64));
        let me = get(e, "me") == "1";
        let cam_off = get(e, "cam") == "0";
        out.push(Row { icon: if get(e, "source") == "bodycam" { "alert" } else { "arrow" }, reason: cam_off.then(|| t("rp.complaint.cam_off").to_owned()), head: head.take(), sub: under.join(" · "), value_tone: me.then_some(ACCENT_FG), ..row(label, at, Kind::Info) });
    }
    if events.is_empty() {
        out.push(Row { dim: true, head: head.take(), ..row(t("rp.complaint.journal_none"), "", Kind::Info) });
    }
    // The decision and the appeal.
    if !get(c, "verdict").is_empty() {
        let mut value = get(c, "verdict_title").to_owned();
        if get(c, "verdict") == "fine" {
            value = format!("{value} · {}", money(get_num(c, "amount").unwrap_or(0)));
        }
        out.push(Row { icon: "check", head: Some(t("rp.complaint.decision").to_owned()), sub: get(c, "verdict_text").to_owned(), value_tone: Some(ACCENT_FG), ..row(get(c, "reviewer").to_owned(), value, Kind::Info) });
    }
    if !get(c, "appeal_text").is_empty() {
        let by = if get(c, "appeal_by") == "about" { t("rp.complaint.appeal_by_about") } else { t("rp.complaint.appeal_by_from") };
        out.push(Row { icon: "chat", head: Some(t("rp.complaint.appeal").to_owned()), sub: get(c, "appeal_text").to_owned(), ..row(by, "", Kind::Info) });
        if !get(c, "appeal_result").is_empty() {
            let value = if get(c, "appeal_result") == "overturned" {
                let mut v = get(c, "appeal_verdict_title").to_owned();
                if get(c, "appeal_verdict") == "fine" {
                    v = format!("{v} · {}", money(get_num(c, "appeal_amount").unwrap_or(0)));
                }
                v
            } else {
                t("rp.complaint.keep").to_owned()
            };
            out.push(Row { icon: "check", sub: get(c, "appeal_reason").to_owned(), value_tone: Some(ACCENT_FG), ..row(get(c, "judge").to_owned(), value, Kind::Info) });
        }
    }
    // What this player may do.
    let can: Vec<&str> = get(c, "can").split(',').filter(|x| !x.is_empty()).collect();
    let mut first = true;
    let mut rule = || std::mem::replace(&mut first, false);
    if can.contains(&"take") {
        out.push(Row { icon: "check", rule_above: rule(), ..row(t("rp.complaint.take"), "", act("rp_complaint_take", vec![("id", id.clone())], false, tf("rp.complaint.taken", &[&id]))) });
    }
    let verdicts = |judge: bool| -> Vec<Row> {
        let mut rows = Vec::new();
        let max = num(rp, "complaint_fine_max").unwrap_or(5000);
        let mut list: Vec<(String, String)> = sections(rp, "rp_complaint_verdict").map(|v| (get(v, "id").to_owned(), get(v, "title").to_owned())).collect();
        if judge {
            list.insert(0, ("keep".to_owned(), t("rp.complaint.keep").to_owned()));
        }
        let mut head = Some(t(if judge { "rp.complaint.judge" } else { "rp.complaint.decide" }).to_owned());
        for (v, title) in list {
            if v == "fine" {
                for amount in FINES.iter().copied().filter(|a| *a <= max) {
                    rows.push(Row { icon: "wallet", head: head.take(), ..row(title.clone(), money(amount), Kind::Complaint(Do::Verdict(v.clone(), amount, judge))) });
                }
            } else {
                let tone = matches!(v.as_str(), "demote" | "dismiss").then_some(BAD);
                rows.push(Row { icon: "arrow", head: head.take(), value_tone: tone, ..row(title, "", Kind::Complaint(Do::Verdict(v, 0, judge))) });
            }
        }
        rows
    };
    if can.contains(&"decide") {
        let mut v = verdicts(false);
        if let Some(r) = v.first_mut() {
            r.rule_above = rule();
        }
        out.extend(v);
    }
    if can.contains(&"judge") {
        let mut v = verdicts(true);
        if let Some(r) = v.first_mut() {
            r.rule_above = rule();
        }
        out.extend(v);
    }
    if !get(c, "court_at").is_empty() {
        out.push(Row { icon: "book", sub: get(c, "court_by").to_owned(), value_tone: Some(ACCENT_FG), ..row(t("rp.complaint.in_court"), get_num(c, "court_at").map_or_else(String::new, |a| when(a.max(0) as u64)), Kind::Info) });
    }
    if can.contains(&"court") {
        out.push(Row { icon: "book", rule_above: rule(), sub: t("rp.complaint.court.sub").to_owned(), ..row(t("rp.complaint.court"), "", act("rp_complaint_court", vec![("id", id.clone())], true, tf("rp.complaint.courted", &[&id]))) });
    }
    if can.contains(&"appeal") {
        let left = get_num(c, "appeal_left_s").filter(|s| *s > 0).map_or_else(String::new, |s| tf("rp.complaint.appeal_left", &[&left_text(s)]));
        out.push(Row { icon: "chat", rule_above: rule(), sub: left, ..row(t("rp.complaint.appeal_do"), "", Kind::WriteTo(Write::Complaint(Field::Appeal))) });
    }
    out
}

fn new_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let d = &m.complaint;
    let mut out = Vec::new();
    let passport = if d.passport.is_empty() { String::new() } else { super::super::rp::passport_text(&d.passport) };
    out.push(Row { icon: "card", head: Some(t("rp.complaint.new").to_owned()), sub: t("rp.complaint.passport.sub").to_owned(), ..row(t("rp.complaint.passport"), passport, Kind::WriteTo(Write::Complaint(Field::Passport))) });
    let ago = AGO[d.ago.min(AGO.len() - 1)];
    out.push(Row { icon: "clock", sub: t("rp.complaint.when.sub").to_owned(), ..row(t("rp.complaint.when"), ago_text(ago), Kind::Complaint(Do::When)) });
    // What the server would attach (asked when the passport is typed and «Когда» changes).
    if !d.passport.is_empty() && key(rp, "preview_passport") == d.passport {
        let who = format!("{} · {}, {}", key(rp, "preview_name"), key(rp, "preview_faction_title"), key(rp, "preview_rank_title"));
        out.push(Row { icon: "shield", head: Some(t("rp.complaint.employee").to_owned()), ..row(who, "", Kind::Info) });
        let total = num(rp, "preview_total").unwrap_or(0);
        let mine = num(rp, "preview_mine").unwrap_or(0);
        out.push(Row { icon: "info", value_tone: (total > 0).then_some(ACCENT_FG), ..row(t("rp.complaint.attach"), tf("rp.complaint.attach_n", &[&total, &mine]), Kind::Info) });
        for e in sections(rp, "rp_complaint_preview") {
            let at = get_num(e, "at").map_or_else(String::new, |a| when(a.max(0) as u64));
            out.push(Row { icon: "arrow", sub: get(e, "detail").to_owned(), ..row(get(e, "title").to_owned(), at, Kind::Info) });
        }
    }
    let min = num(rp, "complaint_text_min").unwrap_or(10);
    let text = if d.text.is_empty() { String::new() } else { d.text.chars().take(30).collect::<String>() + "…" };
    out.push(Row { icon: "chat", head: Some(t("rp.complaint.what").to_owned()), sub: tf("rp.complaint.text.sub", &[&min]), ..row(t("rp.complaint.text"), text, Kind::WriteTo(Write::Complaint(Field::Text))) });
    let ev = if d.evidence.is_empty() { String::new() } else { d.evidence.chars().take(30).collect::<String>() + "…" };
    out.push(Row { icon: "card", sub: t("rp.complaint.evidence.sub").to_owned(), ..row(t("rp.complaint.evidence"), ev, Kind::WriteTo(Write::Complaint(Field::Evidence))) });
    let ready = d.passport.len() == 6 && d.text.chars().count() as i64 >= min;
    out.push(Row { icon: "check", rule_above: true, dim: !ready, sub: tf("rp.complaint.file.sub", &[&num(rp, "complaint_days").unwrap_or(3)]), ..row(t("rp.complaint.file"), "", if ready { Kind::Complaint(Do::File) } else { Kind::Info }) });
    out
}

fn stats_rows(rp: &Rp) -> Vec<Row> {
    let mut out = Vec::new();
    let mut head = Some(t("rp.complaint.stats.head").to_owned());
    for s in sections(rp, "rp_complaint_stat") {
        let n = |k: &str| get_num(s, k).unwrap_or(0);
        let mut under = vec![
            tf("rp.complaint.stats.open", &[&(n("open") + n("review")), &n("overdue")]),
            tf("rp.complaint.stats.verdicts", &[&n("rejected"), &n("warning"), &n("fine"), &n("demote"), &n("dismiss")]),
            tf("rp.complaint.stats.appeals", &[&n("appealed"), &n("overturned")]),
        ];
        if !get(s, "avg_h").is_empty() {
            under.push(tf("rp.complaint.stats.avg", &[&get(s, "avg_h")]));
        }
        out.push(Row { icon: "shield", head: head.take(), sub: under.join(" · "), ..row(get(s, "title").to_owned(), tf("rp.complaint.stats.total", &[&n("total"), &n("month")]), Kind::Info) });
    }
    if out.is_empty() {
        out.push(Row { dim: true, ..row(t("rp.list.loading"), "", Kind::Info) });
    }
    out
}

/// «сейчас», «15 мин назад», «2 ч назад», «сутки назад».
pub(super) fn ago_text(min: i64) -> String {
    match min {
        0 => t("rp.complaint.ago.now").to_owned(),
        m if m < 60 => tf("rp.complaint.ago.min", &[&m]),
        m if m < 1440 => tf("rp.complaint.ago.h", &[&(m / 60)]),
        _ => t("rp.complaint.ago.day").to_owned(),
    }
}

/// What [`Page::Write`] says it is typing.
pub(super) fn write_what(f: &Field, m: &Menu, rp: &Rp) -> String {
    match f {
        Field::Passport => t("rp.complaint.write.passport").to_owned(),
        Field::Text => tf("rp.complaint.write.text", &[&num(rp, "complaint_text_min").unwrap_or(10), &num(rp, "complaint_text_max").unwrap_or(600)]),
        Field::Evidence => t("rp.complaint.write.evidence").to_owned(),
        Field::Appeal => tf("rp.complaint.write.appeal", &[&m.complaint.id]),
        Field::Reason => {
            let (v, amount, _) = m.complaint.verdict.clone().unwrap_or_default();
            let mut what = verdict_title(rp, &v);
            if v == "fine" {
                what = format!("{what} {}", money(amount));
            }
            tf("rp.complaint.write.reason", &[&m.complaint.id, &what])
        }
    }
}

/// The page a complaint's typing goes back to.
pub(super) fn home(f: &Field) -> Page {
    match f {
        Field::Passport | Field::Text | Field::Evidence => Page::ComplaintNew,
        Field::Appeal | Field::Reason => Page::Complaint,
    }
}

/// The order of the page opened (the server's lists as they are now).
pub(super) fn ask(page: Page) -> &'static str {
    match page {
        Page::Complaints => "rp_complaints",
        Page::ComplaintStats => "rp_complaint_stats",
        _ => "",
    }
}

fn send(s: &mut State, cmd: &'static str, keys: Vec<(&'static str, String)>, done: String) {
    let m = &mut s.menu.look.player;
    let pairs: Vec<(&str, &str)> = keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
    s.menu.note = Some(match linkomods::multi_command(cmd, &pairs) {
        Ok(id) => rp_sent(m, id, cmd, done),
        Err(e) => e,
    });
}

/// The server asked what its journal would attach (the passport and «Когда» as they are now).
fn check(s: &mut State) {
    let d = &s.menu.look.player.complaint;
    if d.passport.len() != 6 {
        return;
    }
    let keys = [("passport", d.passport.clone()), ("ago_min", AGO[d.ago.min(AGO.len() - 1)].to_string())];
    let pairs: Vec<(&str, &str)> = keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
    // Its answer is the preview itself; a refusal (no such employee) comes as the order's answer.
    if let Ok(id) = linkomods::multi_command("rp_complaint_check", &pairs) {
        s.menu.look.player.rp_asked = Some((id, "rp_complaint_check", t("rp.complaint.checked").to_owned(), Instant::now()));
    }
}

/// Enter on a complaints' row.
pub(super) fn choose(s: &mut State, d: Do) {
    let m = &mut s.menu.look.player;
    match d {
        Do::New => {
            m.complaint = Draft { id: m.complaint.id.clone(), ago: 2, ..Draft::default() };
            go(m, Page::ComplaintNew);
        }
        Do::Pick(id) => {
            m.complaint.id = id;
            go(m, Page::Complaint);
        }
        Do::When => {
            m.complaint.ago = (m.complaint.ago + 1) % AGO.len();
            check(s);
        }
        Do::Verdict(v, amount, judge) => {
            m.complaint.verdict = Some((v, amount, judge));
            m.write = Some(Write::Complaint(Field::Reason));
            go(m, Page::Write);
        }
        Do::File => {
            let d = m.complaint.clone();
            let mut keys = vec![("passport", d.passport.clone()), ("ago_min", AGO[d.ago.min(AGO.len() - 1)].to_string()), ("text", d.text.clone())];
            if !d.evidence.is_empty() {
                keys.push(("evidence", d.evidence.clone()));
            }
            m.complaint = Draft { id: d.id, ..Draft::default() };
            go(m, Page::Complaints);
            send(s, "rp_complaint_file", keys, t("rp.complaint.filed").to_owned());
        }
    }
}

/// [`Kind::WriteSend`] of a complaint's typing: kept in the draft, or sent.
pub(super) fn typed(s: &mut State, f: Field) {
    let m = &mut s.menu.look.player;
    let text = m.search.trim().to_owned();
    let mut chars = text.chars();
    let text = chars.next().map(|c| c.to_uppercase().chain(chars).collect::<String>()).unwrap_or_default();
    if text.is_empty() {
        s.menu.note = Some(t("rp.write.empty").to_owned());
        return;
    }
    match f {
        Field::Passport => {
            let number: String = text.chars().filter(|c| !c.is_whitespace()).collect();
            if number.len() != 6 || !number.bytes().all(|b| b.is_ascii_digit()) {
                s.menu.note = Some(t("rp.write.bad_number").to_owned());
                return;
            }
            m.complaint.passport = number;
            go(m, Page::ComplaintNew);
            check(s);
        }
        Field::Text => {
            if text.chars().count() < 10 {
                s.menu.note = Some(tf("rp.complaint.text.short", &[&10]));
                return;
            }
            m.complaint.text = text.chars().take(600).collect();
            go(m, Page::ComplaintNew);
        }
        Field::Evidence => {
            m.complaint.evidence = text.chars().take(300).collect();
            go(m, Page::ComplaintNew);
        }
        Field::Appeal => {
            if text.chars().count() < 10 {
                s.menu.note = Some(tf("rp.complaint.text.short", &[&10]));
                return;
            }
            let id = m.complaint.id.clone();
            go(m, Page::Complaint);
            send(s, "rp_complaint_appeal", vec![("id", id.clone()), ("text", text)], tf("rp.complaint.appealed", &[&id]));
        }
        Field::Reason => {
            let Some((v, amount, judge)) = m.complaint.verdict.take() else { return };
            let id = m.complaint.id.clone();
            let mut keys = vec![("id", id.clone()), ("verdict", v), ("text", text.chars().take(300).collect())];
            if amount > 0 {
                keys.push(("amount", amount.to_string()));
            }
            go(m, Page::Complaint);
            let cmd = if judge { "rp_complaint_judge" } else { "rp_complaint_decide" };
            send(s, cmd, keys, tf("rp.complaint.decided", &[&id]));
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn kv(pairs: &[(&str, &str)]) -> Vec<(String, String)> {
        pairs.iter().map(|(k, v)| ((*k).to_owned(), (*v).to_owned())).collect()
    }

    fn with_complaints(rp: &mut Rp) {
        rp.complaint_keys = kv(&[("complaint_days", "3"), ("complaint_queue", "1"), ("complaint_fine_max", "1000"), ("complaint_window_h", "48")]);
        rp.complaint_sections = vec![
            ("rp_complaint".into(), kv(&[("id", "7"), ("role", "review"), ("state", "open"), ("can", "take"), ("faction_title", "Полиция"), ("about_name", "Иван Петров"), ("about_passport", "111111"), ("from_name", "Ольга"), ("from_passport", "222222"), ("text", "Надел наручники без причины"), ("happened", "1797249600"), ("due_left_s", "7200"), ("events_total", "2"), ("overdue", "0")])),
            ("rp_complaint".into(), kv(&[("id", "8"), ("role", "from"), ("state", "decided"), ("can", "appeal"), ("faction_title", "EMS"), ("about_name", "Павел"), ("text", "Не помог"), ("verdict", "warning"), ("verdict_title", "Предупреждение"), ("final_title", "Предупреждение"), ("appeal_left_s", "3600")])),
            ("rp_complaint_event".into(), kv(&[("complaint", "7"), ("at", "1797249600"), ("title", "надел наручники"), ("target_name", "Ольга"), ("me", "0"), ("duty", "1")])),
            ("rp_complaint_verdict".into(), kv(&[("id", "reject"), ("title", "Жалоба отклонена")])),
            ("rp_complaint_verdict".into(), kv(&[("id", "fine"), ("title", "Штраф")])),
            ("rp_complaint_verdict".into(), kv(&[("id", "dismiss"), ("title", "Увольнение")])),
            ("rp_complaint_stat".into(), kv(&[("faction", "police"), ("title", "Полиция"), ("total", "3"), ("warning", "1"), ("avg_h", "5.5")])),
        ];
    }

    #[test]
    fn the_complaints_pages_list_take_decide_appeal_and_file() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "123456".into(), ..Rp::default() };
        assert!(main_row(&rp).is_none(), "no complaints on the server: no row");
        with_complaints(&mut rp);
        assert_eq!(main_row(&rp).unwrap().value, tf("rp.complaint.queue", &[&1]));
        let mut m = Menu { page: Page::Complaints, ..Menu::default() };
        let list = rows(&m, &rp);
        assert!(list.iter().any(|r| r.kind == Kind::Complaint(Do::Pick("7".into()))));
        assert!(list.iter().any(|r| r.kind == Kind::Complaint(Do::Pick("8".into()))));
        // The one to review: the journal, take.
        m.page = Page::Complaint;
        m.complaint.id = "7".into();
        let one = rows(&m, &rp);
        assert!(one.iter().any(|r| r.label == "надел наручники: Ольга"));
        assert!(one.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_complaint_take", keys, .. } if keys == &vec![("id", "7".to_owned())])));
        // Taken: the verdicts, fines up to the server's most.
        rp.complaint_sections[0].1.retain(|(k, _)| k != "can");
        rp.complaint_sections[0].1.push(("can".into(), "decide".into()));
        let one = rows(&m, &rp);
        let fines: Vec<i64> = one.iter().filter_map(|r| if let Kind::Complaint(Do::Verdict(v, a, false)) = &r.kind { (v == "fine").then_some(*a) } else { None }).collect();
        assert_eq!(fines, vec![250, 500, 1000]);
        assert!(one.iter().any(|r| r.kind == Kind::Complaint(Do::Verdict("dismiss".into(), 0, false))));
        rp.complaint_sections[0].1.push(("court_at".into(), String::new()));
        rp.complaint_sections[0].1.retain(|(k, _)| k != "can");
        rp.complaint_sections[0].1.push(("can".into(), "decide,court".into()));
        assert!(rows(&m, &rp).iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_complaint_court", cost: true, .. })));
        // The decided one: appeal.
        m.complaint.id = "8".into();
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::WriteTo(Write::Complaint(Field::Appeal))));
        // Filing: ready only with the passport and enough words.
        m.page = Page::ComplaintNew;
        m.complaint = Draft { ago: 2, ..Draft::default() };
        let file = |m: &Menu| rows(m, &rp).into_iter().find(|r| r.label == t("rp.complaint.file")).unwrap();
        assert_eq!(file(&m).kind, Kind::Info);
        m.complaint.passport = "111111".into();
        m.complaint.text = "Надел наручники без причины".into();
        assert_eq!(file(&m).kind, Kind::Complaint(Do::File));
        assert_eq!(ago_text(15), tf("rp.complaint.ago.min", &[&15]));
        // The statistics.
        m.page = Page::ComplaintStats;
        let st = rows(&m, &rp);
        assert_eq!(st[0].label, "Полиция");
        assert!(st[0].sub.contains(&tf("rp.complaint.stats.avg", &[&"5.5"])), "{}", st[0].sub);
        assert_eq!((home(&Field::Reason), home(&Field::Text), ask(Page::Complaints)), (Page::Complaint, Page::ComplaintNew, "rp_complaints"));
    }

    #[test]
    fn the_complaints_pages_paint_and_go_back_to_the_list() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "123456".into(), first_name: "Иван".into(), last_name: "Петров".into(), ..Rp::default() };
        with_complaints(&mut rp);
        let l = Lobby { state: "connected".into(), rp: Some(rp), ..Lobby::default() };
        let a = Account { accounts: "required".into(), ..Account::default() };
        let mut s = State {
            path: Default::default(),
            file: crate::settings::file::File::parse(""),
            opts: Vec::new(),
            menu: Default::default(),
            manager: None,
            live: false,
            applied: false,
        };
        s.menu.look.player = Menu { open: true, ..Menu::default() };
        assert!(super::super::rows(&s.menu.look.player, &l, &a).iter().any(|r| r.kind == Kind::Go(Page::Complaints)), "the RP group has it");
        s.menu.look.player.complaint.id = "7".into();
        for page in [Page::Complaints, Page::Complaint, Page::ComplaintNew, Page::ComplaintStats] {
            go(&mut s.menu.look.player, page);
            let v = PView { text: 1.0, ..view(&s, &l, &a) };
            assert!(paint_with_hits(&v, 1920, 1080).is_some(), "{page:?}");
            assert!(!title(page).is_empty());
        }
        go(&mut s.menu.look.player, Page::Complaint);
        back(&mut s);
        assert_eq!(s.menu.look.player.page, Page::Complaints);
        // A verdict picked: its reason is typed, and the typing goes back to the complaint.
        choose(&mut s, Do::Verdict("warning".into(), 0, false));
        assert_eq!((s.menu.look.player.page, s.menu.look.player.write.clone()), (Page::Write, Some(Write::Complaint(Field::Reason))));
        let what = write_what(&Field::Reason, &s.menu.look.player, l.rp.as_ref().unwrap());
        assert_eq!(super::super::rows(&s.menu.look.player, &l, &a)[0].label, what);
        back(&mut s);
        assert_eq!(s.menu.look.player.page, Page::Complaint);
        // «Когда» steps round.
        s.menu.look.player.complaint.ago = AGO.len() - 1;
        choose(&mut s, Do::When);
        assert_eq!(s.menu.look.player.complaint.ago, 0);
    }
}
