//! LinkoArts (server-core's city's life, rp-city-life, 15 Dec 2026): the phone's apps — the news
//! and ads («Новости»), the news desk of the faction `news` («Редакция»), the bank's loans,
//! savings and credit history («Банк»), the calls of one's service («Работа») and the navigator
//! («Навигатор»). What they show is the server's `rp_panel` parts (`linkomods::RpCity`); what they
//! do goes as `rp_<op>` through the mod («РП-город-СМИ-банк-договор-15.12.md»).

use super::*;
use linkomods::CityRow;

/// What is typed for the city's life (on [`Page::Write`]).
#[derive(Debug, Clone, PartialEq)]
pub(super) enum CityWrite {
    /// An ad of this category.
    Ad { cat: String },
    /// An ad corrected and published, or turned down with the reason typed.
    AdFix { id: String },
    AdReject { id: String },
    /// A news item: «Заголовок: текст»; from where the reporter stands.
    News { here: bool },
    /// A loan of `days` (against `pledge`, or none), up to `max`: the amount.
    Loan { days: i64, pledge: String, max: i64 },
    /// Savings of `days`: the amount.
    Savings { days: i64 },
}

impl CityWrite {
    pub(super) fn home(&self) -> Page {
        match self {
            CityWrite::Ad { .. } => Page::News,
            CityWrite::AdFix { .. } | CityWrite::AdReject { .. } | CityWrite::News { .. } => Page::NewsDesk,
            CityWrite::Loan { .. } | CityWrite::Savings { .. } => Page::Bank,
        }
    }

    /// What the typing line is for.
    pub(super) fn what(&self) -> String {
        match self {
            CityWrite::Ad { cat } => tf("rp.city.write.ad", &[&cat_title(cat)]),
            CityWrite::AdFix { .. } => t("rp.city.write.ad_fix").to_owned(),
            CityWrite::AdReject { .. } => t("rp.city.write.ad_reject").to_owned(),
            CityWrite::News { here: true } => t("rp.city.write.report").to_owned(),
            CityWrite::News { here: false } => t("rp.city.write.news").to_owned(),
            CityWrite::Loan { days, max, .. } => tf("rp.city.write.loan", &[days, &grouped(*max)]),
            CityWrite::Savings { days } => tf("rp.city.write.savings", &[days]),
        }
    }
}

const CATS: [&str; 5] = ["sale", "buy", "work", "service", "other"];

fn cat_title(cat: &str) -> String {
    t(&format!("rp.city.cat.{}", if CATS.contains(&cat) { cat } else { "other" })).to_owned()
}

fn money(n: i64) -> String {
    format!("$ {}", grouped(n))
}

/// Metres or kilometres.
fn dist(d: Option<i64>) -> String {
    match d {
        Some(m) if m >= 1000 => tf("rp.city.km", &[&format!("{:.1}", m as f64 / 1000.0)]),
        Some(m) => tf("rp.give.dist", &[&m]),
        None => String::new(),
    }
}

fn pick(page: Page, r: &CityRow) -> Kind {
    Kind::CityPick(page, r.clone())
}

fn mark(what: &str, id: &str, name: &str) -> Kind {
    act("rp_mark", vec![("what", what.to_owned()), ("id", id.to_owned())], false, tf("rp.city.marked", &[&name]))
}

/// The apps on the phone's page (only those the server has).
pub(super) fn apps(rp: &Rp) -> Vec<Row> {
    let c = &rp.city;
    let mut out = Vec::new();
    let mut head = Some(t("rp.city.apps").to_owned());
    if !c.get("news_seq").is_empty() {
        let events = c.num("event").unwrap_or(0);
        let value = if events > 0 { tf("rp.city.events_now", &[&events]) } else { String::new() };
        out.push(Row { icon: "book", head: head.take(), sub: t("rp.city.news.sub").to_owned(), value_tone: (events > 0).then_some(ACCENT_FG), ..row(t("rp.city.news"), value, Kind::Go(Page::News)) });
    }
    if c.flag("bank_app") {
        let value = format!("{} · {}", c.get("bank_grade"), c.get("bank_score"));
        let late = c.num("loan_overdue").unwrap_or(0) > 0;
        out.push(Row { icon: "card", head: head.take(), sub: t("rp.city.bank.sub").to_owned(), value_tone: late.then_some(BAD), ..row(t("rp.city.bank"), value, Kind::Go(Page::Bank)) });
    }
    let calls = c.num("work_calls").unwrap_or(0);
    if !c.get("work_service").is_empty() || !c.get("my_call").is_empty() {
        let value = if calls > 0 { calls.to_string() } else { String::new() };
        out.push(Row { icon: "alert", head: head.take(), sub: t("rp.city.work.sub").to_owned(), value_tone: (calls > 0).then_some(BAD), ..row(t("rp.city.work"), value, Kind::Go(Page::Work)) });
    }
    if c.num("nav").is_some() {
        out.push(Row { icon: "map", head: head.take(), sub: t("rp.city.nav.sub").to_owned(), ..row(t("rp.city.nav"), "", Kind::Go(Page::Nav)) });
    }
    if !c.get("news_seq").is_empty() {
        out.push(Row { icon: "chat", sub: t("rp.city.call_news.sub").to_owned(), ..row(t("rp.city.call_news"), "", Kind::WriteTo(Write::Call { service: "news" })) });
    }
    out
}

/// «Деньги»: the bank's app (loans and savings), when the server has it.
pub(super) fn money_rows(rp: &Rp) -> Vec<Row> {
    if !rp.city.flag("bank_app") {
        return Vec::new();
    }
    vec![Row { icon: "card", sub: t("rp.city.bank.sub").to_owned(), ..row(t("rp.city.bank"), "", Kind::Go(Page::Bank)) }]
}

/// The pages of the city's life.
pub(super) fn rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let c = &rp.city;
    let picked = m.city_pick.as_ref();
    let mut out = Vec::new();
    match m.page {
        Page::News => {
            if c.flag("news_desk") {
                let n = c.num("news_ads").unwrap_or(0) + c.num("news_drafts").unwrap_or(0);
                out.push(Row { icon: "shield", value_tone: (n > 0).then_some(ACCENT_FG), ..row(t("rp.city.desk"), if n > 0 { n.to_string() } else { String::new() }, Kind::Go(Page::NewsDesk)) });
            }
            let price = c.num("news_ad_price").unwrap_or(0);
            let (sub, kind) = if c.flag("news_ad_waiting") {
                (t("rp.city.ad.waiting").to_owned(), Kind::Info)
            } else {
                (tf("rp.city.ad.sub", &[&grouped(price), &c.get("news_ad_wait_min")]), Kind::Go(Page::AdCat))
            };
            out.push(Row { icon: "chat", sub, dim: c.flag("news_ad_waiting"), ..row(t("rp.city.ad"), money(price), kind) });
            let mut head = Some(t("rp.city.events").to_owned());
            for e in c.rows("rp_event") {
                let left = e.num("left_s").map_or_else(String::new, left_text);
                let reward = e.num("reward").filter(|r| *r > 0).map_or_else(String::new, |r| format!(" · {}", money(r)));
                let me = match e.get("me") {
                    "paid" => format!(" · {}", t("rp.city.event.paid")),
                    "joined" => format!(" · {}", t("rp.city.event.joined")),
                    _ => String::new(),
                };
                out.push(Row {
                    icon: "flag",
                    head: head.take(),
                    sub: format!("{}{reward}{me}", e.get("place")),
                    value_tone: Some(ACCENT_FG),
                    ..row(e.get("title"), format!("{} {}", dist(e.num("dist_m")), left).trim().to_owned(), mark("place", e.get("id"), e.get("title")))
                });
            }
            let mut head = Some(t("rp.city.feed").to_owned());
            for n in c.rows("rp_news") {
                let (icon, label) = match n.get("kind") {
                    "ad" => ("chat", format!("{} · {}", t("rp.city.ad.one"), cat_title(n.get("cat")))),
                    "event" => ("flag", n.get("title").to_owned()),
                    "city" => ("building", n.get("title").to_owned()),
                    _ => ("book", n.get("title").to_owned()),
                };
                let at = n.num("at").map_or_else(String::new, |a| when(a as u64));
                out.push(Row { icon, head: head.take(), sub: n.get("text").chars().take(90).collect(), ..row(label, at, pick(Page::NewsItem, n)) });
            }
            if let Some(head) = head {
                out.push(Row { dim: true, head: Some(head), ..row(t("rp.city.feed.none"), "", Kind::Info) });
            }
        }
        Page::AdCat => {
            for cat in CATS {
                out.push(Row { icon: "chat", ..row(cat_title(cat), "", Kind::WriteTo(Write::City(CityWrite::Ad { cat: cat.to_owned() }))) });
            }
        }
        Page::NewsItem => {
            let Some(n) = picked else { return out };
            let title = if n.get("kind") == "ad" { cat_title(n.get("cat")) } else { n.get("title").to_owned() };
            let by = n.get("author");
            out.push(Row { head: Some(title), ..row(by, n.num("at").map_or_else(String::new, |a| when(a as u64)), Kind::Info) });
            for line in wrap(n.get("text"), 56) {
                out.push(row(line, "", Kind::Info));
            }
            if n.get("kind") == "ad" && !n.get("passport").is_empty() {
                let to = n.get("passport").to_owned();
                let name = if by.is_empty() { super::super::rp::passport_text(&to) } else { by.to_owned() };
                out.push(Row { icon: "chat", rule_above: true, ..row(t("rp.phone.write"), super::super::rp::passport_text(&to), Kind::WriteTo(Write::Sms { to, name })) });
            }
            if n.num("dist_m").is_some() {
                out.push(Row { icon: "pin", ..row(t("rp.city.show"), dist(n.num("dist_m")), mark("property", n.get("id"), n.get("title"))) });
            }
            if c.flag("news_editor") {
                out.push(Row { icon: "x", rule_above: true, ..row(t("rp.city.remove"), "", act("rp_news_remove", vec![("id", n.get("n").to_owned())], true, t("rp.city.removed").to_owned())) });
            }
        }
        Page::NewsDesk => {
            let rank = c.num("news_rank").unwrap_or(0);
            let can = c.flag("news_can_publish");
            out.push(Row { icon: "shield", ..row(t("rp.city.desk.rank"), tf("rp.faction.rank", &[&rank]), Kind::Info) });
            let pay = c.num("news_pay").unwrap_or(0);
            let sub = if can { tf("rp.city.desk.publish", &[&grouped(pay)]) } else { tf("rp.city.desk.to_editor", &[&grouped(pay)]) };
            out.push(Row { icon: "book", sub: sub.clone(), ..row(t("rp.city.desk.write"), "", Kind::WriteTo(Write::City(CityWrite::News { here: false }))) });
            out.push(Row { icon: "pin", sub: t("rp.city.desk.report.sub").to_owned(), ..row(t("rp.city.desk.report"), "", Kind::WriteTo(Write::City(CityWrite::News { here: true }))) });
            let mut head = Some(t("rp.city.desk.ads").to_owned());
            for a in c.rows("rp_ad_review") {
                let wait = a.num("wait_s").map_or_else(String::new, left_text);
                out.push(Row { icon: "chat", head: head.take(), sub: a.get("text").chars().take(90).collect(), ..row(format!("{} · {}", cat_title(a.get("cat")), a.get("name")), wait, pick(Page::AdOne, a)) });
            }
            if let Some(head) = head {
                out.push(Row { dim: true, head: Some(head), ..row(t("rp.city.desk.no_ads"), "", Kind::Info) });
            }
            let mut head = Some(t("rp.city.desk.drafts").to_owned());
            for d in c.rows("rp_news_review") {
                out.push(Row { icon: "book", head: head.take(), sub: d.get("text").chars().take(90).collect(), ..row(format!("{} · {}", d.get("title"), d.get("name")), "", pick(Page::AdOne, d)) });
            }
        }
        Page::AdOne => {
            let Some(a) = picked else { return out };
            let ad = a.section == "rp_ad_review";
            let (head, op) = if ad { (format!("{} · {}", cat_title(a.get("cat")), a.get("name")), "rp_ad_review") } else { (a.get("title").to_owned(), "rp_news_review") };
            out.push(Row { head: Some(head), ..row(a.get("name"), super::super::rp::passport_text(a.get("passport")), Kind::Info) });
            for line in wrap(a.get("text"), 56) {
                out.push(row(line, "", Kind::Info));
            }
            let id = a.get("id").to_owned();
            out.push(Row { icon: "check", rule_above: true, ..row(t("rp.city.desk.ok"), "", act(op, vec![("id", id.clone()), ("ok", "1".to_owned())], false, t("rp.city.desk.published").to_owned())) });
            if ad {
                out.push(Row { icon: "repeat", ..row(t("rp.city.desk.fix"), "", Kind::WriteTo(Write::City(CityWrite::AdFix { id: id.clone() }))) });
                out.push(Row { icon: "x", ..row(t("rp.city.desk.reject"), "", Kind::WriteTo(Write::City(CityWrite::AdReject { id }))) });
            } else {
                out.push(Row { icon: "x", ..row(t("rp.city.desk.reject"), "", act(op, vec![("id", id), ("ok", "0".to_owned())], true, t("rp.city.desk.rejected").to_owned())) });
            }
        }
        Page::Bank => {
            let grade = c.get("bank_grade");
            out.push(Row { icon: "gem", sub: t(&format!("rp.city.grade.{}", if grade.is_empty() { "c".to_owned() } else { grade.to_lowercase() })).to_owned(), ..row(t("rp.city.bank.score"), format!("{grade} · {}", c.get("bank_score")), Kind::Info) });
            if c.num("loan").is_some() {
                let left = c.num("loan_left").unwrap_or(0);
                let over = c.num("loan_overdue").unwrap_or(0);
                out.push(Row { icon: "card", head: Some(t("rp.city.loan").to_owned()), sub: tf("rp.city.loan.terms", &[&money(c.num("loan_amount").unwrap_or(0)), &c.get("loan_days"), &c.get("loan_rate")]), ..row(t("rp.city.loan.left"), money(left), Kind::Info) });
                if c.get("loan_state") == "default" {
                    out.push(Row { value_tone: Some(BAD), ..row(t("rp.city.loan.default"), "", Kind::Info) });
                }
                if over > 0 {
                    out.push(Row { value_tone: Some(BAD), sub: t("rp.city.loan.overdue.sub").to_owned(), ..row(t("rp.city.loan.overdue"), money(over), Kind::Info) });
                }
                if let (Some(next), Some(at)) = (c.num("loan_next"), c.num("loan_next_at")) {
                    out.push(Row { icon: "clock", ..row(t("rp.city.loan.next"), format!("{} · {}", money(next), when(at as u64)), Kind::Info) });
                }
                if !c.get("loan_pledge").is_empty() {
                    out.push(row(t("rp.city.loan.pledge"), c.get("loan_pledge"), Kind::Info));
                }
                out.push(Row { icon: "check", ..row(t("rp.city.loan.pay"), "", act("rp_loan_pay", Vec::new(), true, t("rp.city.loan.paid").to_owned())) });
                out.push(Row { icon: "check", ..row(t("rp.city.loan.pay_all"), money(left), act("rp_loan_pay", vec![("amount", left.to_string())], true, t("rp.city.loan.paid").to_owned())) });
                let mut head = Some(t("rp.city.loan.schedule").to_owned());
                for p in c.rows("rp_loan_pay") {
                    let paid = p.num("paid").unwrap_or(0);
                    let amount = p.num("amount").unwrap_or(0);
                    let state = if paid >= amount { t("rp.city.loan.done").to_owned() } else if p.flag("late") { t("rp.city.loan.late").to_owned() } else { String::new() };
                    let tone = if p.flag("late") && paid < amount { Some(BAD) } else if paid >= amount { Some(OK) } else { None };
                    out.push(Row { head: head.take(), value_tone: tone, sub: state, ..row(format!("{} · {}", p.get("n"), p.num("due").map_or_else(String::new, |d| when(d as u64))), money(amount - paid.min(amount)), Kind::Info) });
                }
            } else {
                out.push(Row { icon: "card", head: Some(t("rp.city.loan").to_owned()), sub: tf("rp.city.loan.take.sub", &[&money(c.num("bank_max").unwrap_or(0))]), ..row(t("rp.city.loan.take"), "", Kind::Go(Page::Loan)) });
            }
            out.push(Row { icon: "building", head: Some(t("rp.city.savings").to_owned()), sub: tf("rp.city.savings.sub", &[&money(c.num("savings_total").unwrap_or(0)), &money(c.num("savings_max").unwrap_or(0))]), ..row(t("rp.city.savings.open"), "", Kind::Go(Page::Savings)) });
            for sv in c.rows("rp_savings") {
                let until = sv.num("until").map_or_else(String::new, |u| when(u as u64));
                out.push(Row { icon: "clock", sub: tf("rp.city.savings.one", &[&money(sv.num("interest").unwrap_or(0)), &until]), ..row(money(sv.num("amount").unwrap_or(0)), t("rp.city.savings.close"), act("rp_savings_close", vec![("id", sv.get("n").to_owned())], true, t("rp.city.savings.closed").to_owned())) });
            }
            let mut head = Some(t("rp.city.history").to_owned());
            for h in c.rows("rp_credit") {
                let at = h.num("at").map_or_else(String::new, |a| when(a as u64));
                let tone = match h.get("what") {
                    "late" | "default" | "seized" => Some(BAD),
                    "paid" | "repaid" => Some(OK),
                    _ => None,
                };
                out.push(Row { head: head.take(), sub: at, value_tone: tone, ..row(h.get("text"), h.get("score"), Kind::Info) });
            }
        }
        Page::Loan => {
            out.push(Row { dim: true, ..row(t("rp.city.loan.where"), "", Kind::Info) });
            let max = c.num("bank_max").unwrap_or(0);
            let mut head = Some(t("rp.city.loan.unsecured").to_owned());
            for term in c.rows("rp_loan_term") {
                let days = term.num("days").unwrap_or(0);
                let rate = term.get("rate");
                let dim = max <= 0;
                let kind = if dim { Kind::Info } else { Kind::WriteTo(Write::City(CityWrite::Loan { days, pledge: String::new(), max })) };
                out.push(Row { icon: "card", head: head.take(), dim, sub: tf("rp.city.loan.upto", &[&money(max)]), ..row(tf("rp.city.loan.term", &[&days]), format!("{rate} %"), kind) });
            }
            for p in c.rows("rp_pledge") {
                let mut head = Some(tf("rp.city.loan.secured", &[&p.get("name")]));
                let pmax = p.num("max").unwrap_or(0);
                for term in c.rows("rp_loan_term") {
                    let days = term.num("days").unwrap_or(0);
                    let kind = Kind::WriteTo(Write::City(CityWrite::Loan { days, pledge: p.get("id").to_owned(), max: pmax }));
                    out.push(Row { icon: "building", head: head.take(), sub: tf("rp.city.loan.upto", &[&money(pmax)]), ..row(tf("rp.city.loan.term", &[&days]), format!("{} %", term.get("rate_secured")), kind) });
                }
            }
        }
        Page::Savings => {
            for term in c.rows("rp_savings_term") {
                let days = term.num("days").unwrap_or(0);
                let bp = term.num("rate_bp").unwrap_or(0);
                out.push(Row { icon: "building", sub: tf("rp.city.savings.min", &[&money(c.num("savings_min").unwrap_or(0))]), ..row(tf("rp.city.loan.term", &[&days]), format!("{}.{:02} %", bp / 100, bp % 100), Kind::WriteTo(Write::City(CityWrite::Savings { days }))) });
            }
        }
        Page::Work => {
            if !c.get("my_call").is_empty() {
                let state = if c.get("my_call_state") == "accepted" { tf("rp.city.work.accepted", &[&c.get("my_call_by")]) } else { t("rp.city.work.waiting").to_owned() };
                out.push(Row { icon: "alert", head: Some(t("rp.city.work.mine").to_owned()), sub: state, ..row(t(&format!("rp.write.call_{}", c.get("my_call"))), "", Kind::Info) });
                out.push(Row { icon: "x", ..row(t("rp.city.work.cancel"), "", act("rp_call_done", vec![("id", c.get("my_call_id").to_owned())], true, t("rp.city.work.closed").to_owned())) });
            }
            if !c.get("work_service").is_empty() {
                let mut head = Some(t("rp.city.work.calls").to_owned());
                for w in c.rows("rp_work_call") {
                    let state = if w.flag("mine") { t("rp.city.work.yours").to_owned() } else if !w.get("taken_by").is_empty() { w.get("taken_by").to_owned() } else { String::new() };
                    let tone = if w.flag("mine") { Some(ACCENT_FG) } else if w.get("taken_by").is_empty() { Some(BAD) } else { None };
                    out.push(Row { icon: "alert", head: head.take(), dim: !w.flag("mine") && !w.get("taken_by").is_empty(), value_tone: tone, sub: format!("{}{}", w.get("text"), if state.is_empty() { String::new() } else { format!(" · {state}") }), ..row(w.get("name"), dist(w.num("dist_m")), pick(Page::WorkCall, w)) });
                }
                if let Some(head) = head {
                    out.push(Row { dim: true, head: Some(head), ..row(t("rp.city.work.none"), "", Kind::Info) });
                }
                out.push(Row { icon: "repeat", rule_above: true, ..row(t("rp.city.refresh"), "", act("rp_calls", Vec::new(), false, t("rp.city.refreshed").to_owned())) });
            }
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.city.work.off"), "", Kind::Info) });
            }
        }
        Page::WorkCall => {
            let Some(w) = picked else { return out };
            out.push(Row { head: Some(w.get("name").to_owned()), ..row(super::super::rp::passport_text(w.get("passport")), w.num("at").map_or_else(String::new, |a| when(a as u64)), Kind::Info) });
            for line in wrap(w.get("text"), 56) {
                out.push(row(line, "", Kind::Info));
            }
            let n = w.get("n").to_owned();
            if w.get("taken_by").is_empty() && !w.flag("mine") {
                out.push(Row { icon: "check", rule_above: true, ..row(t("rp.city.work.accept"), "", act("rp_call_accept", vec![("id", n.clone())], false, t("rp.city.work.taken").to_owned())) });
            }
            out.push(Row { icon: "pin", ..row(t("rp.city.show"), dist(w.num("dist_m")), mark("property", w.get("id"), w.get("name"))) });
            if w.flag("mine") {
                out.push(Row { icon: "x", ..row(t("rp.city.work.close"), "", act("rp_call_done", vec![("id", n)], true, t("rp.city.work.closed").to_owned())) });
            }
        }
        Page::Nav => {
            let mut list: Vec<&CityRow> = c.rows("rp_nav").collect();
            list.sort_by_key(|r| r.num("dist_m").unwrap_or(i64::MAX));
            for r in list {
                out.push(Row { icon: "pin", sub: place_kind_of(r.get("kind")), ..row(r.get("name"), dist(r.num("dist_m")), mark("place", r.get("id"), r.get("name"))) });
            }
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.city.nav.none"), "", Kind::Info) });
            }
            out.push(Row { icon: "repeat", rule_above: true, ..row(t("rp.city.refresh"), "", act("rp_nav", Vec::new(), false, t("rp.city.refreshed").to_owned())) });
        }
        _ => {}
    }
    out
}

/// What [`Kind::WriteSend`] sends for the city's typing.
pub(super) fn write_order(w: &CityWrite, text: &str) -> Result<(&'static str, Vec<(&'static str, String)>, String), String> {
    let amount = || -> Result<i64, String> {
        let digits: String = text.chars().filter(|c| c.is_ascii_digit()).collect();
        digits.parse::<i64>().ok().filter(|n| *n > 0).ok_or_else(|| t("rp.city.write.bad_amount").to_owned())
    };
    Ok(match w {
        CityWrite::Ad { cat } => ("rp_ad_submit", vec![("cat", cat.clone()), ("text", text.to_owned())], t("rp.city.ad.sent").to_owned()),
        CityWrite::AdFix { id } => ("rp_ad_review", vec![("id", id.clone()), ("ok", "1".to_owned()), ("text", text.to_owned())], t("rp.city.desk.published").to_owned()),
        CityWrite::AdReject { id } => ("rp_ad_review", vec![("id", id.clone()), ("ok", "0".to_owned()), ("reason", text.to_owned())], t("rp.city.desk.rejected").to_owned()),
        CityWrite::News { here } => {
            let (title, body) = text.split_once(':').or_else(|| text.split_once(". ")).ok_or_else(|| t("rp.city.write.news_form").to_owned())?;
            let mut chars = body.trim().chars();
            let body = chars.next().map(|c| c.to_uppercase().chain(chars).collect::<String>()).unwrap_or_default();
            ("rp_news_post", vec![("title", title.trim().to_owned()), ("text", body), ("here", if *here { "1" } else { "0" }.to_owned())], t("rp.city.desk.sent").to_owned())
        }
        CityWrite::Loan { days, pledge, max } => {
            let n = amount()?;
            if n > *max {
                return Err(tf("rp.city.loan.upto", &[&money(*max)]));
            }
            let mut keys = vec![("amount", n.to_string()), ("days", days.to_string())];
            if !pledge.is_empty() {
                keys.push(("pledge", pledge.clone()));
            }
            ("rp_loan_take", keys, tf("rp.city.loan.taken", &[&money(n)]))
        }
        CityWrite::Savings { days } => {
            let n = amount()?;
            ("rp_savings_open", vec![("amount", n.to_string()), ("days", days.to_string())], tf("rp.city.savings.opened", &[&money(n)]))
        }
    })
}

/// A place's kind in words.
fn place_kind_of(kind: &str) -> String {
    if super::PLACE_KINDS.contains(&kind) {
        t(&format!("rp.place.{kind}")).to_owned()
    } else if ["atm", "news", "event", "court", "exam", "apply"].contains(&kind) {
        t(&format!("rp.city.place.{kind}")).to_owned()
    } else {
        kind.to_owned()
    }
}

/// The list each page asks the server for as it opens.
pub(super) fn asks(page: Page) -> &'static str {
    match page {
        Page::News => "rp_news",
        Page::NewsDesk => "rp_news_desk",
        Page::Bank => "rp_bank_info",
        Page::Work => "rp_calls",
        Page::Nav => "rp_nav",
        _ => "",
    }
}
