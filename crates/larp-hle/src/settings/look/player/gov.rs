//! LinkoArts: the RP state on Home: the city, the court, the documents (the server's `gov/`,
//! 15 Dec 2026; the contract `РП-государство-договор-15.12.md`).
//!
//! - «Город» (while the server sends `city = 1`): the treasury (its log on its own page, asked
//!   with `rp_gov_budget`), the rates, the newcomer's benefit, the laws and bills (a councillor
//!   votes; the mayor, a deputy or a councillor proposes an article's term and fine within its
//!   bounds), one's own office and the officials; for the mayor and deputies a panel: the rates
//!   stepped, an office given (its passport typed) or taken away, a bonus, a city expense.
//! - «Суд» (`court = 1`, asked with `rp_court`): the cases (one's own, those waiting, the decided);
//!   a case with its charges, evidence and record (`rp_court_case`), and what this player may do
//!   there by the role and the case's state; a claim, a prosecutor's charge, an appeal; the search
//!   warrants asked of a judge.
//! - «Документы мэрии» (`docs = 1`): one's registrations, permits and the weapon licence; at the
//!   city hall's window a business registered, a permit or the licence asked for; the requests
//!   waiting for this player's decision.
//!
//! Numbers are picked from steps (a row pressed goes to the next, or «Меньше» / «Больше»), text and
//! passports are typed on [`Page::Write`]. A row carries its whole order, so the pages keep only
//! what is being picked ([`Draft`]).

use super::*;

/// The amounts a sum is picked from (up to what the server allows).
const AMOUNTS: [i64; 9] = [100, 250, 500, 1000, 2500, 5000, 10_000, 25_000, 50_000];
/// In how many minutes a hearing is scheduled.
const SCHEDULE: [i64; 4] = [5, 15, 30, 60];
/// The offices the mayor gives (the contract's §1).
const OFFICES: [&str; 6] = ["deputy", "council", "chief_judge", "judge", "chief_prosecutor", "prosecutor"];
/// What the city spends on.
const SPEND: [&str; 3] = ["repair", "event", "equipment"];
/// The licences a guilty verdict may take away.
const REVOKE: [&str; 3] = ["car", "air", "weapon"];
/// The rates the mayor sets: `what`, the key of the rate now, the keys of its bounds without
/// `_min` / `_max`, the step.
const RATES: [(&str, &str, &str, i64); 4] = [("income", "tax_income", "tax_income", 1), ("business", "tax_business", "tax_business", 1), ("salary", "salary_pct", "salary", 5), ("benefit", "benefit", "benefit", 100)];
/// The kinds of evidence, and who may ask for each: any side, the judge and the prosecutor, those
/// and the defender, the judge alone.
const EVIDENCE: [(&str, &[&str]); 7] = [
    ("text", &["judge", "prosecutor", "defender", "defendant", "plaintiff"]),
    ("arrest", &["judge", "prosecutor", "defender", "defendant", "plaintiff"]),
    ("bodycam", &["judge", "prosecutor"]),
    ("fines", &["judge", "prosecutor", "defender"]),
    ("record", &["judge", "prosecutor", "defender"]),
    ("bank", &["judge"]),
    ("actions", &["judge"]),
];

/// A number picked on the pages.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(in crate::settings) enum Num {
    LawTerm,
    LawFine,
    Bonus,
    SpendKind,
    Spend,
    Schedule,
    Bail,
    Term,
    Fine,
    Amount,
    Claim,
}

/// What is written to the court on [`Page::CourtForm`].
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(in crate::settings) enum Form {
    #[default]
    Claim,
    Charge,
    Warrant,
}

/// What the pages keep.
#[derive(Debug, Clone, Default, PartialEq)]
pub(super) struct Draft {
    /// The numbers picked (`None`: as the server has it, or the first of the list).
    nums: [Option<i64>; 11],
    /// The article being changed.
    pub(super) law: String,
    /// Whom the bonus is for.
    pub(super) bonus_to: String,
    /// The case looked at, and its decision being made: the verdict, the licences taken away.
    pub(super) case: String,
    pub(super) verdict: String,
    pub(super) revoke: Vec<String>,
    /// What is written to the court: a claim, a charge or a warrant's request, with its passport,
    /// the charge's articles, the warrant's property, the text.
    pub(super) form: Form,
    pub(super) passport: String,
    pub(super) charges: Vec<String>,
    pub(super) property: String,
    pub(super) text: String,
}

impl Draft {
    fn num(&self, n: Num) -> Option<i64> {
        self.nums[n as usize]
    }

    fn set(&mut self, n: Num, v: Option<i64>) {
        self.nums[n as usize] = v;
    }
}

/// What is typed for the city, the court and the papers (on [`Page::Write`]). What goes with the
/// typed text into the order is here already.
#[derive(Debug, Clone, PartialEq)]
pub(in crate::settings) enum Field {
    /// The passport of the one given this office.
    Appoint(String),
    /// The bonus's passport (kept); its reason (sent with the passport and the amount).
    BonusTo,
    Bonus { passport: String, amount: i64 },
    /// What the city spends this on.
    Spend { kind: String, amount: i64 },
    /// A word for this case's record; evidence of this kind for it (a statement, or whose records).
    Say(String),
    Evidence { case: String, kind: String },
    /// The decision's reasons; the order's other keys are picked already.
    Verdict { case: String, keys: Vec<(&'static str, String)> },
    /// The form's passport, the warrant's property, the form's text (kept).
    Passport,
    Property,
    Text,
    /// Why not: a warrant, a permit, a weapon licence (the request's id).
    WarrantNo(String),
    PermitNo(String),
    GunNo(String),
    /// A business's name (its kind and the kind's title); a permit's text (likewise); why the
    /// weapon licence is asked for.
    Business(String, String),
    Permit(String, String),
    Gun,
}

/// What a row of the pages does.
#[derive(Debug, Clone, PartialEq)]
pub(in crate::settings) enum Do {
    /// An article's page, to propose its change.
    Law(String),
    /// A number picked: a step, or the next of a list.
    Set(Num, i64),
    /// A case opened (the server is asked for it).
    Case(String),
    /// The judge's decision begun; a verdict picked; a licence to take away ticked.
    Decide,
    Verdict(String),
    Revoke(String),
    /// A form begun; an article of the charge ticked.
    Form(Form),
    Charge(String),
    /// Evidence of this kind for this case: typed next, with whose records written in already.
    Evidence { case: String, kind: String, about: String },
    /// The form or the bill sent, and the page left.
    Send { cmd: &'static str, keys: Vec<(&'static str, String)>, done: String },
}

fn key<'a>(rp: &'a Rp, k: &str) -> &'a str {
    rp.gov_keys.iter().rev().find(|(n, _)| n == k).map_or("", |(_, v)| v.as_str())
}

fn num(rp: &Rp, k: &str) -> Option<i64> {
    key(rp, k).parse().ok()
}

fn flag(rp: &Rp, k: &str) -> bool {
    key(rp, k) == "1"
}

fn get<'a>(kv: &'a [(String, String)], k: &str) -> &'a str {
    kv.iter().find(|(n, _)| n == k).map_or("", |(_, v)| v.as_str())
}

fn get_num(kv: &[(String, String)], k: &str) -> Option<i64> {
    get(kv, k).parse().ok()
}

fn sections<'a>(rp: &'a Rp, name: &'a str) -> impl Iterator<Item = &'a [(String, String)]> + 'a {
    rp.gov_sections.iter().filter(move |(n, _)| n == name).map(|(_, kv)| kv.as_slice())
}

fn money(n: i64) -> String {
    format!("$ {}", grouped(n))
}

fn signed(n: i64) -> String {
    if n < 0 { format!("− $ {}", grouped(-n)) } else { format!("+ $ {}", grouped(n)) }
}

fn passport(number: &str) -> String {
    super::super::rp::passport_text(number)
}

fn minutes(n: i64) -> String {
    tf("rp.gov.min", &[&n])
}

/// «10 мин · $ 500», or the fine alone where there is no term.
fn sanction(term_min: i64, fine: i64) -> String {
    if term_min > 0 { format!("{} · {}", minutes(term_min), money(fine)) } else { money(fine) }
}

/// A text's beginning, for a row's value.
fn short(text: &str) -> String {
    if text.chars().count() > 30 { text.chars().take(30).collect::<String>() + "…" } else { text.to_owned() }
}

/// Whether a case's state still waits for its decision.
fn open(state: &str) -> bool {
    matches!(state, "filed" | "taken" | "scheduled" | "hearing")
}

/// `v` within `lo`…`hi` (bounds the wrong way round are the lower one).
fn within(v: i64, lo: i64, hi: i64) -> i64 {
    v.max(lo).min(hi.max(lo))
}

/// One step down to a round number, not under `lo`; and up, not over `hi`.
fn down(v: i64, step: i64, lo: i64) -> i64 {
    ((v - 1).div_euclid(step) * step).max(lo).min(v)
}

fn up(v: i64, step: i64, hi: i64) -> i64 {
    ((v.div_euclid(step) + 1) * step).min(hi).max(v)
}

fn term_step(lo: i64, hi: i64) -> i64 {
    if hi - lo > 20 { 5 } else { 1 }
}

fn fine_step(hi: i64) -> i64 {
    match hi {
        ..=1000 => 50,
        ..=5000 => 100,
        _ => 250,
    }
}

/// The one picked of `list`: `cur` when it is there, else the first.
fn pick(list: &[i64], cur: Option<i64>) -> Option<i64> {
    cur.filter(|c| list.contains(c)).or_else(|| list.first().copied())
}

/// The one after `cur` in `list`, round.
fn next(list: &[i64], cur: i64) -> i64 {
    let at = list.iter().position(|x| *x == cur).map_or(0, |i| (i + 1) % list.len().max(1));
    list.get(at).copied().unwrap_or(cur)
}

fn amounts(most: i64) -> Vec<i64> {
    AMOUNTS.iter().copied().filter(|a| *a <= most).collect()
}

/// A number with «Меньше» and «Больше» under it; both always there (dim at a bound), so the rows
/// keep their places while it is stepped.
fn stepper(out: &mut Vec<Row>, title: &str, n: Num, cur: i64, step: i64, lo: i64, hi: i64, show: &dyn Fn(i64) -> String) {
    out.push(Row { icon: "sliders", sub: tf("rp.gov.bounds", &[&show(lo), &show(hi)]), ..row(t(title), show(cur), Kind::Info) });
    for (label, to) in [("rp.gov.less", down(cur, step, lo)), ("rp.gov.more", up(cur, step, hi))] {
        let kind = if to == cur { Kind::Info } else { Kind::Gov(Do::Set(n, to)) };
        out.push(Row { icon: "arrow", dim: to == cur, ..row(tf(label, &[&show(to)]), "", kind) });
    }
}

/// A sum picked by pressing: the next of `list` each time.
fn cycle(title: &str, n: Num, list: &[i64], cur: i64, show: &dyn Fn(i64) -> String) -> Row {
    Row { icon: "wallet", sub: t("rp.gov.press").to_owned(), ..row(t(title), show(cur), Kind::Gov(Do::Set(n, next(list, cur)))) }
}

/// A row that types `f`.
fn write(f: Field) -> Kind {
    Kind::WriteTo(Write::Gov(f))
}

/// «Город», «Суд» and «Документы мэрии» in the RP group.
pub(super) fn main_rows(rp: &Rp) -> Vec<Row> {
    let mut out = Vec::new();
    if flag(rp, "city") {
        let value = num(rp, "city_budget").map_or_else(String::new, money);
        out.push(Row { icon: "building", sub: t("rp.gov.city.sub").to_owned(), ..row(t("rp.gov.city"), value, Kind::Go(Page::City)) });
    }
    if flag(rp, "court") {
        let judge = key(rp, "court_role") == "judge";
        let cases = sections(rp, "rp_court_case").filter(|c| open(get(c, "state")) && (!get(c, "mine").is_empty() || (judge && get(c, "state") == "filed"))).count();
        let warrants = sections(rp, "rp_warrant_request").filter(|w| judge && get(w, "state") == "asked" && get(w, "mine") != "1").count();
        let n = cases + warrants;
        let value = if n > 0 { tf("rp.gov.court.count", &[&n]) } else { String::new() };
        out.push(Row { icon: "book", sub: t("rp.gov.court.sub").to_owned(), value_tone: (n > 0).then_some(ACCENT_FG), ..row(t("rp.gov.court"), value, Kind::Go(Page::Court)) });
    }
    if flag(rp, "docs") {
        let n = sections(rp, "rp_permit_request").count() + sections(rp, "rp_gun_request").count();
        let value = if n > 0 { tf("rp.gov.docs.count", &[&n]) } else { String::new() };
        out.push(Row { icon: "card", sub: t("rp.gov.docs.sub").to_owned(), value_tone: (n > 0).then_some(ACCENT_FG), ..row(t("rp.gov.docs"), value, Kind::Go(Page::Papers)) });
    }
    out
}

/// The rows of the pages.
pub(super) fn rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    match m.page {
        Page::City => city_rows(rp),
        Page::CityBudget => budget_rows(m, rp),
        Page::CityLaws => laws_rows(rp),
        Page::CityLaw => law_rows(m, rp),
        Page::CityRule => rule_rows(m, rp),
        Page::Court => court_rows(m, rp),
        Page::CourtCase => case_rows(m, rp),
        Page::CourtVerdict => verdict_rows(m, rp),
        Page::CourtForm => form_rows(m, rp),
        Page::Papers => papers_rows(rp),
        _ => Vec::new(),
    }
}

/// A rate as it is said: percent, hundredths of a percent a day, or money.
fn rate_text(what: &str, n: i64) -> String {
    match what {
        "benefit" => money(n),
        "property" => tf("rp.gov.rate.per_day", &[&(n / 100), &format!("{:02}", n % 100)]),
        _ => format!("{n} %"),
    }
}

fn city_rows(rp: &Rp) -> Vec<Row> {
    let mut out = Vec::new();
    let budget = num(rp, "city_budget").map_or_else(String::new, money);
    out.push(Row { icon: "wallet", head: Some(t("rp.gov.treasury.head").to_owned()), sub: t("rp.gov.treasury.sub").to_owned(), ..row(t("rp.gov.treasury"), budget, Kind::Go(Page::CityBudget)) });
    let mut head = Some(t("rp.gov.rates.head").to_owned());
    for (what, k) in [("income", "tax_income"), ("business", "tax_business"), ("property", "tax_property"), ("salary", "salary_pct"), ("benefit", "benefit")] {
        let Some(n) = num(rp, k) else { continue };
        out.push(Row { head: head.take(), sub: t(&format!("rp.gov.rate.{what}.sub")).to_owned(), ..row(t(&format!("rp.gov.rate.{what}")), rate_text(what, n), Kind::Info) });
    }
    // The newcomer's benefit: taken at the city hall's window, or why not.
    let left = tf("rp.gov.benefit.left", &[&num(rp, "benefit_left").unwrap_or(0)]);
    let sum = num(rp, "benefit").map_or_else(String::new, money);
    if flag(rp, "benefit_can") {
        out.push(Row { icon: "wallet", rule_above: true, sub: left, value_tone: Some(ACCENT_FG), ..row(t("rp.gov.benefit.claim"), sum, act("rp_benefit_claim", Vec::new(), false, t("rp.gov.benefit.done").to_owned())) });
    } else {
        let why = Some(key(rp, "benefit_why")).filter(|w| !w.is_empty()).map(super::super::rp::refusal);
        out.push(Row { icon: "wallet", rule_above: true, dim: true, reason: why, sub: left, ..row(t("rp.gov.benefit.claim"), sum, Kind::Info) });
    }
    let bills = sections(rp, "rp_bill").count();
    let to_vote = flag(rp, "council") && sections(rp, "rp_bill").any(|b| get(b, "voted").is_empty());
    let value = if bills > 0 { tf("rp.gov.bills.count", &[&bills]) } else { String::new() };
    out.push(Row { icon: "book", sub: t("rp.gov.laws.sub").to_owned(), value_tone: to_vote.then_some(ACCENT_FG), ..row(t("rp.gov.laws"), value, Kind::Go(Page::CityLaws)) });
    if flag(rp, "city_staff") {
        out.push(Row { icon: "sliders", sub: t("rp.gov.rule.sub").to_owned(), value_tone: Some(ACCENT_FG), ..row(t("rp.gov.rule"), "", Kind::Go(Page::CityRule)) });
    }
    if !key(rp, "office").is_empty() {
        let title = if key(rp, "office_title").is_empty() { t(&format!("rp.gov.office.{}", key(rp, "office"))).to_owned() } else { key(rp, "office_title").to_owned() };
        out.push(Row { icon: "shield", head: Some(t("rp.gov.office.mine").to_owned()), value_tone: Some(ACCENT_FG), ..row(title, "", Kind::Info) });
        out.push(Row { icon: "logout", ..row(t("rp.gov.resign"), "", act("rp_gov_resign", Vec::new(), true, t("rp.gov.resigned").to_owned())) });
    }
    let mut head = Some(t("rp.gov.officials").to_owned());
    for o in sections(rp, "rp_official") {
        let online = get(o, "online") == "1";
        let sub = if online { tf("rp.gov.official.online", &[&passport(get(o, "passport"))]) } else { passport(get(o, "passport")) };
        out.push(Row { icon: "user", head: head.take(), dim: !online, sub, value_tone: online.then_some(OK), ..row(get(o, "name"), get(o, "title"), Kind::Info) });
    }
    if let Some(head) = head {
        out.push(Row { dim: true, head: Some(head), ..row(t("rp.gov.officials.none"), "", Kind::Info) });
    }
    out
}

fn budget_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    if !flag(rp, "budget") {
        let loading = m.list_asked.is_some_and(|at| at.elapsed() < LIST_WAIT);
        return vec![Row { dim: true, ..row(t(if loading { "rp.list.loading" } else { "rp.gov.budget.none" }), "", Kind::Info) }];
    }
    let mut out = vec![Row { icon: "wallet", ..row(t("rp.gov.treasury"), num(rp, "city_budget").map_or_else(String::new, money), Kind::Info) }];
    if let Some(n) = num(rp, "budget_in_day") {
        out.push(Row { value_tone: Some(OK), ..row(t("rp.gov.budget.in_day"), signed(n.abs()), Kind::Info) });
    }
    if let Some(n) = num(rp, "budget_out_day") {
        out.push(Row { value_tone: Some(BAD), ..row(t("rp.gov.budget.out_day"), signed(-n.abs()), Kind::Info) });
    }
    let mut head = Some(t("rp.gov.budget.lines").to_owned());
    for l in sections(rp, "rp_budget_line") {
        let delta = get_num(l, "delta").unwrap_or(0);
        let mut under: Vec<String> = [get(l, "text"), get(l, "by")].iter().filter(|x| !x.is_empty()).map(|x| (*x).to_owned()).collect();
        if let Some(at) = get_num(l, "at").filter(|a| *a > 0) {
            under.push(when(at as u64));
        }
        let title = if get(l, "title").is_empty() { get(l, "kind") } else { get(l, "title") };
        out.push(Row { head: head.take(), sub: under.join(" · "), value_tone: Some(if delta < 0 { BAD } else { OK }), ..row(title, signed(delta), Kind::Info) });
    }
    if let Some(head) = head {
        out.push(Row { dim: true, head: Some(head), ..row(t("rp.gov.budget.no_lines"), "", Kind::Info) });
    }
    out
}

/// Whether this player may propose a change of the law (the mayor alone while the council is
/// small: the server says).
fn lawmaker(rp: &Rp) -> bool {
    flag(rp, "city_staff") || flag(rp, "council")
}

fn laws_rows(rp: &Rp) -> Vec<Row> {
    let mut out = Vec::new();
    let mut head = Some(t("rp.gov.bills").to_owned());
    for b in sections(rp, "rp_bill") {
        let id = get(b, "id").to_owned();
        let what = sanction(get_num(b, "term_s").unwrap_or(0) / 60, get_num(b, "fine").unwrap_or(0));
        let mut under = vec![tf("rp.gov.bill.what", &[&what, &get(b, "by")])];
        if let Some(s) = get_num(b, "left_s").filter(|s| *s > 0) {
            under.push(tf("rp.gov.left", &[&left_text(s)]));
        }
        match get(b, "voted") {
            "yes" => under.push(t("rp.gov.bill.voted_yes").to_owned()),
            "no" => under.push(t("rp.gov.bill.voted_no").to_owned()),
            _ => {}
        }
        let title = if get(b, "title").is_empty() { get(b, "code") } else { get(b, "title") };
        out.push(Row { icon: "flag", head: head.take(), sub: under.join(" · "), ..row(title, tf("rp.gov.bill.votes", &[&get(b, "yes"), &get(b, "no")]), Kind::Info) });
        if flag(rp, "council") && get(b, "voted").is_empty() {
            for (label, yes, said) in [("rp.gov.bill.yes", "1", "rp.gov.bill.voted_yes"), ("rp.gov.bill.no", "0", "rp.gov.bill.voted_no")] {
                let done = tf("rp.gov.bill.voted", &[&title, &t(said)]);
                out.push(Row { icon: if yes == "1" { "check" } else { "x" }, ..row(t(label), "", act("rp_law_vote", vec![("id", id.clone()), ("yes", yes.to_owned())], false, done)) });
            }
        }
    }
    let may = lawmaker(rp);
    for (kind, title) in [("crime", "rp.gov.laws.crime"), ("admin", "rp.gov.laws.admin")] {
        let mut head = Some(t(title).to_owned());
        for l in sections(rp, "rp_law").filter(|l| get(l, "kind") == kind) {
            let value = sanction(get_num(l, "term_s").unwrap_or(0) / 60, get_num(l, "fine").unwrap_or(0));
            let does = if may { Kind::Gov(Do::Law(get(l, "code").to_owned())) } else { Kind::Info };
            let first = head.take();
            out.push(Row { icon: "book", rule_above: first.is_some() && !out.is_empty(), head: first, ..row(get(l, "title"), value, does) });
        }
    }
    if out.is_empty() {
        out.push(Row { dim: true, ..row(t("rp.gov.laws.none"), "", Kind::Info) });
    } else if may {
        out.push(Row { dim: true, rule_above: true, ..row(t("rp.gov.laws.may"), "", Kind::Info) });
    }
    out
}

fn law_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let d = &m.gov;
    let Some(l) = sections(rp, "rp_law").find(|l| get(l, "code") == d.law) else {
        return vec![Row { dim: true, ..row(t("rp.gov.laws.none"), "", Kind::Info) }];
    };
    let n = |k: &str| get_num(l, k).unwrap_or(0);
    let (term_now, fine_now) = (n("term_s") / 60, n("fine"));
    let (t_lo, t_hi, f_lo, f_hi) = (n("term_min_s") / 60, n("term_max_s") / 60, n("fine_min"), n("fine_max"));
    let term = within(d.num(Num::LawTerm).unwrap_or(term_now), t_lo, t_hi);
    let fine = within(d.num(Num::LawFine).unwrap_or(fine_now), f_lo, f_hi);
    let mut out = vec![Row { icon: "book", head: Some(get(l, "title").to_owned()), ..row(t("rp.gov.law.now"), sanction(term_now, fine_now), Kind::Info) }];
    if t_hi > 0 {
        stepper(&mut out, "rp.gov.term", Num::LawTerm, term, term_step(t_lo, t_hi), t_lo, t_hi, &minutes);
    }
    stepper(&mut out, "rp.gov.fine", Num::LawFine, fine, fine_step(f_hi), f_lo, f_hi, &money);
    let changed = term != term_now || fine != fine_now;
    let kind = if changed {
        let keys = vec![("code", d.law.clone()), ("term_min", term.to_string()), ("fine", fine.to_string())];
        Kind::Gov(Do::Send { cmd: "rp_law_propose", keys, done: tf("rp.gov.law.proposed", &[&get(l, "title")]) })
    } else {
        Kind::Info
    };
    out.push(Row { icon: "check", rule_above: true, dim: !changed, sub: t("rp.gov.law.propose.sub").to_owned(), ..row(t("rp.gov.law.propose"), sanction(term, fine), kind) });
    out
}

fn rule_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    if !flag(rp, "city_staff") {
        return vec![Row { dim: true, ..row(super::super::rp::refusal("not_city"), "", Kind::Info) }];
    }
    let d = &m.gov;
    let mut out = Vec::new();
    // The rates: one step down or up, sent at once.
    let mut head = Some(t("rp.gov.rates.head").to_owned());
    for (what, now, bound, step) in RATES {
        let Some(cur) = num(rp, now) else { continue };
        let (lo, hi) = (num(rp, &format!("{bound}_min")), num(rp, &format!("{bound}_max")));
        let show = |n: i64| rate_text(what, n);
        let bounds = match (lo, hi) {
            (Some(lo), Some(hi)) => tf("rp.gov.bounds", &[&show(lo), &show(hi)]),
            _ => String::new(),
        };
        let title = t(&format!("rp.gov.rate.{what}")).to_owned();
        out.push(Row { icon: "sliders", head: head.take(), sub: bounds, ..row(title.clone(), show(cur), Kind::Info) });
        for (label, to) in [("rp.gov.less", down(cur, step, lo.unwrap_or(0))), ("rp.gov.more", up(cur, step, hi.unwrap_or(i64::MAX)))] {
            let kind = if to == cur { Kind::Info } else { act("rp_gov_rate", vec![("what", what.to_owned()), ("value", to.to_string())], false, tf("rp.gov.rate.set", &[&title, &show(to)])) };
            out.push(Row { icon: "arrow", dim: to == cur, ..row(tf(label, &[&show(to)]), "", kind) });
        }
    }
    // An office given: its passport typed.
    let mut head = Some(t("rp.gov.appoint").to_owned());
    for office in OFFICES {
        let held = sections(rp, "rp_official").filter(|o| get(o, "office") == office).count();
        let value = if held > 0 { tf("rp.gov.appoint.held", &[&held]) } else { String::new() };
        out.push(Row { icon: "user", head: head.take(), ..row(t(&format!("rp.gov.office.{office}")), value, write(Field::Appoint(office.to_owned()))) });
    }
    // An office taken away (pressed twice).
    let mut head = Some(t("rp.gov.dismiss").to_owned());
    for o in sections(rp, "rp_official").filter(|o| get(o, "office") != "mayor" && !get(o, "passport").is_empty()) {
        let done = tf("rp.gov.dismissed", &[&get(o, "name")]);
        out.push(Row { icon: "x", head: head.take(), sub: get(o, "title").to_owned(), ..row(get(o, "name"), passport(get(o, "passport")), act("rp_gov_dismiss", vec![("passport", get(o, "passport").to_owned())], true, done)) });
    }
    // A bonus and a city expense: out of what may still be spent today.
    let left = num(rp, "spend_left");
    let may_spend = left.map_or_else(String::new, |n| tf("rp.gov.spend.left", &[&money(n)]));
    let list = amounts(num(rp, "bonus_max").unwrap_or(5000).min(left.unwrap_or(i64::MAX)));
    out.push(Row { icon: "card", head: Some(t("rp.gov.bonus").to_owned()), sub: t("rp.gov.bonus.to.sub").to_owned(), ..row(t("rp.gov.bonus.to"), passport(&d.bonus_to), write(Field::BonusTo)) });
    match pick(&list, d.num(Num::Bonus)) {
        Some(amount) => {
            out.push(cycle("rp.gov.amount", Num::Bonus, &list, amount, &money));
            let ready = d.bonus_to.len() == 6;
            let kind = if ready { write(Field::Bonus { passport: d.bonus_to.clone(), amount }) } else { Kind::Info };
            out.push(Row { icon: "check", dim: !ready, sub: t("rp.gov.bonus.give.sub").to_owned(), ..row(t("rp.gov.bonus.give"), money(amount), kind) });
        }
        None => out.push(Row { dim: true, reason: Some(super::super::rp::refusal("budget_limit")), ..row(t("rp.gov.amount"), "", Kind::Info) }),
    }
    let list = amounts(left.unwrap_or(i64::MAX));
    let kind = within(d.num(Num::SpendKind).unwrap_or(0), 0, SPEND.len() as i64 - 1);
    out.push(Row { icon: "building", head: Some(t("rp.gov.spend").to_owned()), sub: may_spend, ..row(t("rp.gov.spend.kind"), t(&format!("rp.gov.spend.{}", SPEND[kind as usize])), Kind::Gov(Do::Set(Num::SpendKind, (kind + 1) % SPEND.len() as i64))) });
    match pick(&list, d.num(Num::Spend)) {
        Some(amount) => {
            out.push(cycle("rp.gov.amount", Num::Spend, &list, amount, &money));
            out.push(Row { icon: "check", sub: t("rp.gov.spend.do.sub").to_owned(), ..row(t("rp.gov.spend.do"), money(amount), write(Field::Spend { kind: SPEND[kind as usize].to_owned(), amount })) });
        }
        None => out.push(Row { dim: true, reason: Some(super::super::rp::refusal("budget_limit")), ..row(t("rp.gov.amount"), "", Kind::Info) }),
    }
    out
}

/// A role in the court in words (the server's `court_role` and a case's `mine`).
fn role_text(role: &str) -> String {
    if matches!(role, "judge" | "prosecutor" | "lawyer" | "defender" | "defendant" | "plaintiff") { t(&format!("rp.gov.role.{role}")).to_owned() } else { role.to_owned() }
}

fn court_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let role = key(rp, "court_role");
    let judge = role == "judge";
    let mut out = Vec::new();
    if !role.is_empty() {
        let here = t(if flag(rp, "court_here") { "rp.gov.court.here" } else { "rp.gov.court.not_here" });
        out.push(Row { icon: "shield", sub: here.to_owned(), value_tone: Some(ACCENT_FG), ..row(t("rp.gov.court.you"), role_text(role), Kind::Info) });
    }
    let fee = |k: &str| num(rp, k).filter(|n| *n > 0).map_or_else(String::new, money);
    out.push(Row { icon: "chat", sub: tf("rp.gov.claim.sub", &[&money(num(rp, "claim_max").unwrap_or(50_000))]), ..row(t("rp.gov.claim"), fee("court_fee"), Kind::Gov(Do::Form(Form::Claim))) });
    if role == "prosecutor" {
        out.push(Row { icon: "flag", sub: t("rp.gov.charge.sub").to_owned(), ..row(t("rp.gov.charge"), "", Kind::Gov(Do::Form(Form::Charge))) });
    }
    if flag(rp, "court_can_appeal") {
        out.push(Row { icon: "repeat", sub: t("rp.gov.appeal.booking.sub").to_owned(), ..row(t("rp.gov.appeal.booking"), fee("appeal_fee"), act("rp_court_appeal", Vec::new(), true, t("rp.gov.appealed").to_owned())) });
    }
    if flag(rp, "court_police") {
        out.push(Row { icon: "search", sub: t("rp.gov.warrant.ask.sub").to_owned(), ..row(t("rp.gov.warrant.ask"), "", Kind::Gov(Do::Form(Form::Warrant))) });
    }
    // The cases: one's own, those waiting, the decided.
    let groups: [(&str, fn(&[(String, String)]) -> bool); 3] = [
        ("rp.gov.cases.mine", |c| open(get(c, "state")) && !get(c, "mine").is_empty()),
        ("rp.gov.cases.waiting", |c| open(get(c, "state")) && get(c, "mine").is_empty()),
        ("rp.gov.cases.decided", |c| !open(get(c, "state"))),
    ];
    let mut any = false;
    for (title, fits) in groups {
        let mut head = Some(t(title).to_owned());
        for c in sections(rp, "rp_court_case").filter(|c| fits(c)) {
            any = true;
            let state = get(c, "state");
            let (value, tone) = match (state, get_num(c, "hearing_in_s")) {
                ("scheduled", Some(s)) if s > 0 => (tf("rp.gov.case.hearing_in", &[&left_text(s)]), Some(ACCENT_FG)),
                ("hearing", _) => (get(c, "state_title").to_owned(), Some(ACCENT_FG)),
                ("decided", _) if !get(c, "verdict_title").is_empty() => (get(c, "verdict_title").to_owned(), None),
                _ => (get(c, "state_title").to_owned(), None),
            };
            let mut under = vec![if get(c, "plaintiff").is_empty() { get(c, "defendant").to_owned() } else { tf("rp.gov.case.sides", &[&get(c, "plaintiff"), &get(c, "defendant")]) }];
            if !get(c, "charges").is_empty() {
                under.push(get(c, "charges").to_owned());
            }
            if !get(c, "mine").is_empty() {
                under.push(tf("rp.gov.case.you", &[&role_text(get(c, "mine"))]));
            }
            let needs = open(state) && (!get(c, "mine").is_empty() || (judge && state == "filed"));
            let first = head.take();
            out.push(Row { icon: if needs { "alert" } else { "book" }, rule_above: first.is_some(), head: first, sub: under.join(" · "), value_tone: tone, ..row(tf("rp.gov.case.title", &[&get(c, "id"), &get(c, "kind_title")]), value, Kind::Gov(Do::Case(get(c, "id").to_owned()))) });
        }
    }
    if !any {
        let loading = m.list_asked.is_some_and(|at| at.elapsed() < LIST_WAIT);
        out.push(Row { dim: true, rule_above: true, ..row(t(if loading { "rp.list.loading" } else { "rp.gov.cases.none" }), "", Kind::Info) });
    }
    // The search warrants asked of a judge: a judge's to decide, a policeman's own with their state.
    let mut head = Some(t("rp.gov.warrants").to_owned());
    for w in sections(rp, "rp_warrant_request") {
        let id = get(w, "id").to_owned();
        let who = if get(w, "name").is_empty() { passport(get(w, "passport")) } else { format!("{} · {}", get(w, "name"), passport(get(w, "passport"))) };
        let (value, tone) = match get(w, "state") {
            "asked" => (t("rp.gov.warrant.asked").to_owned(), Some(ACCENT_FG)),
            "approved" => (t("rp.gov.warrant.approved").to_owned(), Some(OK)),
            "declined" => (t("rp.gov.warrant.declined").to_owned(), Some(BAD)),
            other => (other.to_owned(), None),
        };
        let mut under = vec![tf("rp.gov.warrant.what", &[&get(w, "property"), &get(w, "reason")])];
        if get(w, "mine") != "1" && !get(w, "by").is_empty() {
            under.push(tf("rp.gov.warrant.by", &[&get(w, "by")]));
        }
        for k in ["judge", "note"] {
            if !get(w, k).is_empty() {
                under.push(get(w, k).to_owned());
            }
        }
        let first = head.take();
        out.push(Row { icon: "search", rule_above: first.is_some(), head: first, sub: under.join(" · "), value_tone: tone, ..row(who, value, Kind::Info) });
        if judge && get(w, "state") == "asked" && get(w, "mine") != "1" {
            out.push(Row { icon: "check", ..row(t("rp.gov.warrant.give"), "", act("rp_court_warrant_decide", vec![("id", id.clone()), ("ok", "1".to_owned())], false, t("rp.gov.warrant.given").to_owned())) });
            out.push(Row { icon: "x", sub: t("rp.gov.decline.sub").to_owned(), ..row(t("rp.gov.decline"), "", write(Field::WarrantNo(id))) });
        }
    }
    out
}

/// The verdicts a case of this kind may end with (an appeal of a claim has no charges).
fn verdicts(kind: &str, charged: bool) -> &'static [&'static str] {
    match kind {
        "criminal" | "complaint" => &["guilty", "acquit", "dismiss"],
        "review" => &["guilty", "acquit", "uphold", "dismiss"],
        "appeal" if charged => &["guilty", "acquit", "uphold", "dismiss"],
        "appeal" => &["award", "uphold", "dismiss"],
        _ => &["award", "dismiss"],
    }
}

/// The case looked at is the one the server sent (else it is on its way, or not this player's).
fn case_here(m: &Menu, rp: &Rp) -> Result<(), Vec<Row>> {
    if !m.gov.case.is_empty() && key(rp, "case_id") == m.gov.case {
        return Ok(());
    }
    let loading = m.list_asked.is_some_and(|at| at.elapsed() < LIST_WAIT);
    Err(vec![Row { dim: true, ..row(t(if loading { "rp.list.loading" } else { "rp.gov.case.gone" }), "", Kind::Info) }])
}

fn case_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    if let Err(rows) = case_here(m, rp) {
        return rows;
    }
    let d = &m.gov;
    let id = d.case.clone();
    let (kind, state, mine, role) = (key(rp, "case_kind"), key(rp, "case_state"), key(rp, "case_mine"), key(rp, "court_role"));
    let n = |k: &str| num(rp, k).unwrap_or(0);
    let mut out = Vec::new();
    // What it is and who is in it.
    let mut under = Vec::new();
    if let Some(at) = num(rp, "case_hearing_at").filter(|a| *a > 0 && open(state)) {
        under.push(tf("rp.gov.case.hearing_at", &[&when(at as u64)]));
    }
    if !mine.is_empty() {
        under.push(tf("rp.gov.case.you", &[&role_text(mine)]));
    }
    out.push(Row { icon: "book", head: Some(tf("rp.gov.case.title", &[&id, &key(rp, "case_kind_title")])), sub: under.join(" · "), value_tone: (state == "hearing").then_some(ACCENT_FG), ..row(t("rp.gov.case.state"), key(rp, "case_state_title"), Kind::Info) });
    let defendant = if key(rp, "case_defendant_passport").is_empty() { key(rp, "case_defendant").to_owned() } else { format!("{} · {}", key(rp, "case_defendant"), passport(key(rp, "case_defendant_passport"))) };
    out.push(Row { icon: "user", ..row(t(if kind == "civil" { "rp.gov.case.respondent" } else { "rp.gov.case.defendant" }), defendant, Kind::Info) });
    for (label, k) in [("rp.gov.role.plaintiff", "case_plaintiff"), ("rp.gov.role.judge", "case_judge"), ("rp.gov.role.prosecutor", "case_prosecutor"), ("rp.gov.role.defender", "case_lawyer")] {
        if !key(rp, k).is_empty() {
            out.push(Row { icon: "user", ..row(t(label), key(rp, k), Kind::Info) });
        }
    }
    if n("case_amount") > 0 {
        out.push(Row { icon: "wallet", ..row(t("rp.gov.case.amount"), money(n("case_amount")), Kind::Info) });
    }
    let mut head = Some(t("rp.gov.case.text").to_owned());
    for line in paragraphs(key(rp, "case_text")) {
        out.push(Row { head: head.take(), ..row(line, "", Kind::Info) });
    }
    let mut head = Some(t("rp.gov.case.charges").to_owned());
    for c in sections(rp, "rp_case_charge") {
        out.push(Row { icon: "book", head: head.take(), ..row(get(c, "title"), sanction(get_num(c, "term_s").unwrap_or(0) / 60, get_num(c, "fine").unwrap_or(0)), Kind::Info) });
    }
    if n("case_booked_term_s") > 0 || n("case_booked_fine") > 0 {
        out.push(Row { icon: "shield", ..row(t("rp.gov.case.booked"), sanction(n("case_booked_term_s") / 60, n("case_booked_fine")), Kind::Info) });
    }
    // The decision.
    if !key(rp, "case_verdict").is_empty() {
        let value = match key(rp, "case_verdict") {
            "guilty" => sanction(n("case_term_s") / 60, n("case_fine")),
            "acquit" | "award" if n("case_amount") > 0 => money(n("case_amount")),
            _ => String::new(),
        };
        let title = if flag(rp, "case_absent") { tf("rp.gov.case.absent", &[&key(rp, "case_verdict_title")]) } else { key(rp, "case_verdict_title").to_owned() };
        out.push(Row { icon: "check", head: Some(t("rp.gov.case.decision").to_owned()), value_tone: Some(ACCENT_FG), ..row(title, value, Kind::Info) });
        for line in paragraphs(key(rp, "case_verdict_text")) {
            out.push(row(line, "", Kind::Info));
        }
        if flag(rp, "case_appealed") {
            out.push(Row { dim: true, ..row(t("rp.gov.case.appealed"), "", Kind::Info) });
        }
    }
    // The evidence and the record, as the server keeps them.
    let mut head = Some(t("rp.gov.case.evidence").to_owned());
    for e in sections(rp, "rp_case_evidence") {
        let kind = get(e, "kind");
        let title = if EVIDENCE.iter().any(|(k, _)| *k == kind) { t(&format!("rp.gov.ev.{kind}")).to_owned() } else { kind.to_owned() };
        let at = get_num(e, "at").filter(|a| *a > 0).map_or_else(String::new, |a| when(a as u64));
        out.push(Row { icon: "card", head: head.take(), sub: get(e, "by").to_owned(), ..row(title, at, Kind::Info) });
        let lines = paragraphs(get(e, "text"));
        let more = lines.len() > 5;
        for line in lines.into_iter().take(5) {
            out.push(Row { dim: true, ..row(line, "", Kind::Info) });
        }
        if more {
            out.push(Row { dim: true, ..row("…", "", Kind::Info) });
        }
    }
    let mut head = Some(t("rp.gov.case.record").to_owned());
    for l in sections(rp, "rp_case_line") {
        let who = if get(l, "role_title").is_empty() { role_text(get(l, "role")) } else { get(l, "role_title").to_owned() };
        let at = get_num(l, "at").filter(|a| *a > 0).map_or_else(String::new, |a| when(a as u64));
        out.push(Row { icon: "chat", head: head.take(), sub: who, ..row(get(l, "who"), at, Kind::Info) });
        for line in paragraphs(get(l, "text")) {
            out.push(Row { dim: true, ..row(line, "", Kind::Info) });
        }
    }
    // What this player may do.
    let mut first = true;
    let mut rule = || std::mem::replace(&mut first, false);
    let one = |cmd: &'static str, done: String| act(cmd, vec![("id", id.clone())], false, done);
    let in_court = t("rp.gov.in_court").to_owned();
    if role == "judge" && state == "filed" && mine.is_empty() {
        out.push(Row { icon: "check", rule_above: rule(), ..row(t("rp.gov.case.take"), "", one("rp_court_take", tf("rp.gov.case.taken", &[&id]))) });
    }
    if mine == "judge" && matches!(state, "taken" | "scheduled") {
        let min = pick(&SCHEDULE, d.num(Num::Schedule)).unwrap_or(SCHEDULE[0]);
        out.push(Row { icon: "clock", rule_above: rule(), sub: t("rp.gov.press").to_owned(), ..row(t("rp.gov.case.schedule_in"), minutes(min), Kind::Gov(Do::Set(Num::Schedule, next(&SCHEDULE, min)))) });
        out.push(Row { icon: "clock", ..row(t("rp.gov.case.schedule"), minutes(min), act("rp_court_schedule", vec![("id", id.clone()), ("min", min.to_string())], false, tf("rp.gov.case.scheduled", &[&id, &min]))) });
        out.push(Row { icon: "flag", sub: in_court.clone(), ..row(t("rp.gov.case.open"), "", one("rp_court_open", tf("rp.gov.case.opened", &[&id]))) });
    }
    if mine == "judge" && open(state) && kind != "civil" {
        // The bail of the one held: an amount within the server's bounds, or none.
        let mut list = vec![0];
        list.extend(AMOUNTS.iter().copied().filter(|a| *a >= n("bail_min") && *a <= num(rp, "bail_max").unwrap_or(50_000)));
        let amount = pick(&list, d.num(Num::Bail)).unwrap_or(0);
        let show = |a: i64| if a > 0 { money(a) } else { t("rp.gov.case.no_bail").to_owned() };
        out.push(Row { rule_above: rule(), ..cycle("rp.gov.case.bail", Num::Bail, &list, amount, &show) });
        out.push(Row { icon: "wallet", sub: t("rp.gov.case.bail_set.sub").to_owned(), ..row(t("rp.gov.case.bail_set"), show(amount), act("rp_court_bail", vec![("id", id.clone()), ("amount", amount.to_string())], false, tf("rp.gov.case.bail_done", &[&show(amount)]))) });
    }
    if mine == "judge" && state == "hearing" {
        out.push(Row { icon: "check", rule_above: rule(), sub: in_court.clone(), value_tone: Some(ACCENT_FG), ..row(t("rp.gov.case.decide"), "", Kind::Gov(Do::Decide)) });
    }
    if mine.is_empty() && open(state) && ((role == "prosecutor" && kind != "civil" && key(rp, "case_prosecutor").is_empty()) || (role == "lawyer" && key(rp, "case_lawyer").is_empty())) {
        let label = if role == "prosecutor" { "rp.gov.case.join_prosecutor" } else { "rp.gov.case.join_defender" };
        out.push(Row { icon: "check", rule_above: rule(), ..row(t(label), "", one("rp_court_join", tf("rp.gov.case.joined", &[&id]))) });
    }
    if !mine.is_empty() && state == "hearing" {
        out.push(Row { icon: "chat", rule_above: rule(), sub: in_court, ..row(t("rp.gov.case.say"), "", write(Field::Say(id.clone()))) });
    }
    if !mine.is_empty() && open(state) {
        let mut head = Some(t("rp.gov.case.attach").to_owned());
        for (ev, who) in EVIDENCE.iter().filter(|(_, who)| who.contains(&mine)) {
            // A statement is typed; the records are of the passport typed (the defendant's written in).
            let (kind, sub) = match *ev {
                "text" => (write(Field::Evidence { case: id.clone(), kind: "text".to_owned() }), String::new()),
                "arrest" => (Kind::Gov(Do::Evidence { case: id.clone(), kind: (*ev).to_owned(), about: String::new() }), t("rp.gov.ev.arrest.sub").to_owned()),
                _ => (Kind::Gov(Do::Evidence { case: id.clone(), kind: (*ev).to_owned(), about: key(rp, "case_defendant_passport").to_owned() }), t("rp.gov.ev.records.sub").to_owned()),
            };
            let first = head.take();
            out.push(Row { icon: "card", rule_above: first.is_some() && rule(), head: first, sub, ..row(t(&format!("rp.gov.ev.{ev}")), if who.len() == 1 { t("rp.gov.ev.judge_only") } else { "" }, kind) });
        }
    }
    // Taken back by who brought it: the plaintiff, or the prosecutor of a charge with no arrest.
    let brought = mine == "plaintiff" || (mine == "prosecutor" && kind == "criminal" && n("case_booked_term_s") == 0 && n("case_booked_fine") == 0 && key(rp, "case_plaintiff").is_empty());
    if brought && open(state) {
        out.push(Row { icon: "x", rule_above: rule(), ..row(t("rp.gov.case.drop"), "", act("rp_court_drop", vec![("id", id.clone())], true, tf("rp.gov.case.dropped", &[&id]))) });
    }
    // A decision appealed once: by its sides, or by a prosecutor (not a claim's).
    let side = matches!(mine, "defendant" | "plaintiff") || (role == "prosecutor" && kind != "civil");
    if state == "decided" && kind != "appeal" && !flag(rp, "case_appealed") && side {
        let fee = if role == "prosecutor" { String::new() } else { num(rp, "appeal_fee").filter(|f| *f > 0).map_or_else(String::new, money) };
        out.push(Row { icon: "repeat", rule_above: rule(), sub: t("rp.gov.case.appeal.sub").to_owned(), ..row(t("rp.gov.case.appeal"), fee, act("rp_court_appeal", vec![("case", id.clone())], true, tf("rp.gov.case.appeal_done", &[&id]))) });
    }
    out
}

fn verdict_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    if let Err(rows) = case_here(m, rp) {
        return rows;
    }
    let d = &m.gov;
    let n = |k: &str| num(rp, k).unwrap_or(0);
    let fits = verdicts(key(rp, "case_kind"), sections(rp, "rp_case_charge").next().is_some());
    let mut out = Vec::new();
    let mut head = Some(tf("rp.gov.verdict.head", &[&d.case]));
    for v in fits {
        let on = d.verdict == *v;
        out.push(Row { icon: if on { "check" } else { "arrow" }, head: head.take(), value_tone: on.then_some(ACCENT_FG), ..row(t(&format!("rp.gov.verdict.{v}")), if on { t("rp.gov.picked") } else { "" }, Kind::Gov(Do::Verdict((*v).to_owned()))) });
    }
    let mut keys = vec![("id", d.case.clone()), ("verdict", d.verdict.clone())];
    match d.verdict.as_str() {
        "guilty" if fits.contains(&"guilty") => {
            // Within the bounds of the case's articles; as the law has them until stepped.
            let sum = |k: &str| sections(rp, "rp_case_charge").filter_map(|c| get_num(c, k)).sum::<i64>();
            let (t_lo, t_hi, f_lo, f_hi) = (n("case_term_min_s") / 60, n("case_term_max_s") / 60, n("case_fine_min"), n("case_fine_max"));
            let term = within(d.num(Num::Term).unwrap_or(sum("term_s") / 60), t_lo, t_hi);
            let fine = within(d.num(Num::Fine).unwrap_or(sum("fine")), f_lo, f_hi);
            if t_hi > 0 {
                stepper(&mut out, "rp.gov.term", Num::Term, term, term_step(t_lo, t_hi), t_lo, t_hi, &minutes);
            }
            if f_hi > 0 {
                stepper(&mut out, "rp.gov.fine", Num::Fine, fine, fine_step(f_hi), f_lo, f_hi, &money);
            }
            let mut head = Some(t("rp.gov.revoke").to_owned());
            for k in REVOKE {
                let on = d.revoke.iter().any(|x| x == k);
                out.push(Row { icon: if on { "x" } else { "card" }, head: head.take(), value_tone: on.then_some(BAD), ..row(t(&format!("rp.license.{k}")), if on { t("rp.gov.revoke.on") } else { "" }, Kind::Gov(Do::Revoke(k.to_owned()))) });
            }
            keys.extend([("term_min", term.to_string()), ("fine", fine.to_string())]);
            let revoke: Vec<&str> = REVOKE.iter().copied().filter(|k| d.revoke.iter().any(|x| x == k)).collect();
            if !revoke.is_empty() {
                keys.push(("revoke", revoke.join(",")));
            }
        }
        "acquit" if fits.contains(&"acquit") => {
            // A compensation out of the treasury, or none.
            let mut list = vec![0];
            list.extend(amounts(n("case_comp_max")));
            let amount = pick(&list, d.num(Num::Amount)).unwrap_or(0);
            let show = |a: i64| if a > 0 { money(a) } else { t("rp.gov.verdict.no_comp").to_owned() };
            out.push(cycle("rp.gov.verdict.comp", Num::Amount, &list, amount, &show));
            if amount > 0 {
                keys.push(("amount", amount.to_string()));
            }
        }
        "award" if fits.contains(&"award") => {
            // The whole claim, or less.
            let most = n("case_amount");
            let mut list = vec![most];
            list.extend(AMOUNTS.iter().rev().copied().filter(|a| *a < most));
            let amount = pick(&list, d.num(Num::Amount)).unwrap_or(most);
            out.push(cycle("rp.gov.verdict.award_sum", Num::Amount, &list, amount, &money));
            keys.push(("amount", amount.to_string()));
        }
        _ => {}
    }
    let ready = fits.contains(&d.verdict.as_str());
    let kind = if ready { write(Field::Verdict { case: d.case.clone(), keys }) } else { Kind::Info };
    out.push(Row { icon: "check", rule_above: true, dim: !ready, sub: t("rp.gov.verdict.write.sub").to_owned(), ..row(t("rp.gov.verdict.write"), "", kind) });
    out
}

fn form_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let d = &m.gov;
    let typed = |text: &str| if text.is_empty() { String::new() } else { short(text) };
    let who = |label: &str| Row { icon: "card", sub: t("rp.gov.passport.sub").to_owned(), ..row(t(label), passport(&d.passport), write(Field::Passport)) };
    let text = |label: &str, sub: &str| Row { icon: "chat", sub: t(sub).to_owned(), ..row(t(label), typed(&d.text), write(Field::Text)) };
    let said = d.passport.len() == 6 && d.text.chars().count() >= 5;
    let send = |label: &str, value: String, ready: bool, cmd: &'static str, keys: Vec<(&'static str, String)>, done: &str| {
        let kind = if ready { Kind::Gov(Do::Send { cmd, keys, done: t(done).to_owned() }) } else { Kind::Info };
        Row { icon: "check", rule_above: true, dim: !ready, ..row(t(label), value, kind) }
    };
    match d.form {
        Form::Claim => {
            let list = amounts(num(rp, "claim_max").unwrap_or(50_000));
            let amount = pick(&list, d.num(Num::Claim)).unwrap_or(0);
            let fee = num(rp, "court_fee").filter(|f| *f > 0).map_or_else(String::new, money);
            let keys = vec![("passport", d.passport.clone()), ("amount", amount.to_string()), ("text", d.text.clone())];
            vec![
                Row { head: Some(t("rp.gov.claim").to_owned()), ..who("rp.gov.claim.who") },
                cycle("rp.gov.claim.amount", Num::Claim, &list, amount, &money),
                text("rp.gov.claim.text", "rp.gov.form.text.sub"),
                send("rp.gov.claim.send", fee, said && amount > 0, "rp_court_claim", keys, "rp.gov.claim.sent"),
            ]
        }
        Form::Charge => {
            let mut out = vec![Row { head: Some(t("rp.gov.charge").to_owned()), ..who("rp.gov.charge.who") }, text("rp.gov.charge.text", "rp.gov.form.text.sub")];
            let mut head = Some(t("rp.gov.charge.articles").to_owned());
            let mut picked = Vec::new();
            for l in sections(rp, "rp_law").filter(|l| get(l, "kind") == "crime") {
                let code = get(l, "code");
                let on = d.charges.iter().any(|c| c == code);
                if on {
                    picked.push(code);
                }
                let value = sanction(get_num(l, "term_s").unwrap_or(0) / 60, get_num(l, "fine").unwrap_or(0));
                out.push(Row { icon: if on { "check" } else { "book" }, head: head.take(), value_tone: on.then_some(ACCENT_FG), ..row(get(l, "title"), value, Kind::Gov(Do::Charge(code.to_owned()))) });
            }
            let keys = vec![("passport", d.passport.clone()), ("charges", picked.join(",")), ("text", d.text.clone())];
            let count = if picked.is_empty() { String::new() } else { tf("rp.gov.charge.count", &[&picked.len()]) };
            out.push(send("rp.gov.charge.send", count, said && !picked.is_empty(), "rp_court_file", keys, "rp.gov.charge.sent"));
            out
        }
        Form::Warrant => {
            let keys = vec![("passport", d.passport.clone()), ("property", d.property.clone()), ("reason", d.text.clone())];
            vec![
                Row { head: Some(t("rp.gov.warrant.ask").to_owned()), ..who("rp.gov.warrant.who") },
                Row { icon: "building", sub: t("rp.gov.warrant.property.sub").to_owned(), ..row(t("rp.gov.warrant.property"), d.property.clone(), write(Field::Property)) },
                text("rp.gov.warrant.reason", "rp.gov.form.text.sub"),
                send("rp.gov.warrant.send", String::new(), said && !d.property.is_empty(), "rp_court_warrant_ask", keys, "rp.gov.warrant.sent"),
            ]
        }
    }
}

fn papers_rows(rp: &Rp) -> Vec<Row> {
    let here = flag(rp, "doc_here");
    let go_there = t("rp.gov.docs.go").to_owned();
    let mut out = Vec::new();
    if !here {
        out.push(Row { icon: "pin", dim: true, ..row(go_there.clone(), "", Kind::Info) });
    }
    // What this player holds.
    let mut head = Some(t("rp.gov.biz.mine").to_owned());
    let mut held = 0;
    for b in sections(rp, "rp_business_reg") {
        held += 1;
        let id = get(b, "id").to_owned();
        out.push(Row { icon: "building", head: head.take(), sub: get(b, "kind_title").to_owned(), ..row(get(b, "name"), tf("rp.gov.biz.number", &[&get(b, "number")]), Kind::Info) });
        out.push(Row { icon: "x", ..row(tf("rp.gov.biz.close", &[&get(b, "name")]), "", act("rp_doc_business_close", vec![("id", id)], true, tf("rp.gov.biz.closed", &[&get(b, "name")]))) });
    }
    let mut head = Some(t("rp.gov.permit.mine").to_owned());
    for p in sections(rp, "rp_permit") {
        let (value, tone) = match (get(p, "state"), get_num(p, "left_s")) {
            ("approved", Some(s)) if s > 0 => (tf("rp.gov.permit.approved_left", &[&left_text(s)]), Some(OK)),
            ("approved", _) => (t("rp.gov.permit.approved").to_owned(), Some(OK)),
            ("declined", _) => (t("rp.gov.permit.declined").to_owned(), Some(BAD)),
            ("asked", _) => (t("rp.gov.permit.asked").to_owned(), Some(ACCENT_FG)),
            (other, _) => (other.to_owned(), None),
        };
        let under: Vec<&str> = [get(p, "text"), get(p, "note")].into_iter().filter(|x| !x.is_empty()).collect();
        let title = if get(p, "title").is_empty() { get(p, "kind") } else { get(p, "title") };
        out.push(Row { icon: "card", head: head.take(), sub: under.join(" · "), value_tone: tone, ..row(title, value, Kind::Info) });
    }
    // The weapon licence: by application.
    let gun = key(rp, "gun");
    let (value, tone) = match gun {
        "approved" => (t("rp.license.have").to_owned(), Some(OK)),
        "pending" => (t("rp.gov.gun.pending").to_owned(), Some(ACCENT_FG)),
        "declined" => (t("rp.gov.permit.declined").to_owned(), Some(BAD)),
        _ => (t("rp.gov.gun.none").to_owned(), None),
    };
    out.push(Row { icon: "shield", head: Some(t("rp.gov.gun").to_owned()), sub: key(rp, "gun_text").to_owned(), value_tone: tone, ..row(t("rp.license.weapon"), value, Kind::Info) });
    if !matches!(gun, "approved" | "pending") {
        let fee = num(rp, "gun_fee").filter(|f| *f > 0).map_or_else(String::new, money);
        let sub = if here { tf("rp.gov.gun.ask.sub", &[&num(rp, "gun_age").unwrap_or(21)]) } else { go_there.clone() };
        out.push(Row { icon: "chat", dim: !here, sub, ..row(t("rp.gov.gun.ask"), fee, if here { write(Field::Gun) } else { Kind::Info }) });
    }
    // At the city hall's window: a business registered, a permit asked for.
    let most = num(rp, "biz_max").unwrap_or(i64::MAX);
    let full = held >= most;
    let mut head = Some(t("rp.gov.biz.new").to_owned());
    for k in sections(rp, "rp_doc_kind").filter(|k| get(k, "what") == "business") {
        let fee = get_num(k, "fee").or(num(rp, "biz_fee")).filter(|f| *f > 0).map_or_else(String::new, money);
        let may = here && !full;
        let kind = if may { write(Field::Business(get(k, "id").to_owned(), get(k, "title").to_owned())) } else { Kind::Info };
        let sub = if !here { go_there.clone() } else if full { tf("rp.gov.biz.full", &[&most]) } else { String::new() };
        out.push(Row { icon: "building", head: head.take(), dim: !may, sub, ..row(get(k, "title"), fee, kind) });
    }
    let mut head = Some(t("rp.gov.permit.new").to_owned());
    for k in sections(rp, "rp_doc_kind").filter(|k| get(k, "what") == "permit") {
        let fee = get_num(k, "fee").map_or_else(String::new, |f| if f > 0 { money(f) } else { t("rp.gov.free").to_owned() });
        let hours = get_num(k, "hours").filter(|h| *h > 0).map_or_else(String::new, |h| tf("rp.gov.permit.hours", &[&h]));
        let kind = if here { write(Field::Permit(get(k, "id").to_owned(), get(k, "title").to_owned())) } else { Kind::Info };
        out.push(Row { icon: "card", head: head.take(), dim: !here, sub: if here { hours } else { go_there.clone() }, ..row(get(k, "title"), fee, kind) });
    }
    // What waits for this player's decision.
    let decide = |out: &mut Vec<Row>, id: &str, cmd: &'static str, no: Field, name: &str| {
        out.push(Row { icon: "check", ..row(t("rp.gov.approve"), "", act(cmd, vec![("id", id.to_owned()), ("ok", "1".to_owned())], false, tf("rp.gov.approved", &[&name]))) });
        out.push(Row { icon: "x", sub: t("rp.gov.decline.sub").to_owned(), ..row(t("rp.gov.decline"), "", write(no)) });
    };
    let mut head = Some(t("rp.gov.permit.requests").to_owned());
    for r in sections(rp, "rp_permit_request") {
        let id = get(r, "id");
        let at = get_num(r, "at").filter(|a| *a > 0).map_or_else(String::new, |a| when(a as u64));
        let first = head.take();
        out.push(Row { icon: "user", rule_above: first.is_some(), head: first, sub: [get(r, "title"), get(r, "text"), at.as_str()].into_iter().filter(|x| !x.is_empty()).collect::<Vec<_>>().join(" · "), ..row(get(r, "name"), passport(get(r, "passport")), Kind::Info) });
        decide(&mut out, id, "rp_doc_permit_decide", Field::PermitNo(id.to_owned()), get(r, "name"));
    }
    let mut head = Some(t("rp.gov.gun.requests").to_owned());
    for r in sections(rp, "rp_gun_request") {
        let id = get(r, "id");
        let mut under = Vec::new();
        if !get(r, "age").is_empty() {
            under.push(tf("rp.gov.gun.age", &[&get(r, "age")]));
        }
        if !get(r, "cases").is_empty() {
            under.push(tf("rp.gov.gun.cases", &[&get(r, "cases")]));
        }
        if !get(r, "text").is_empty() {
            under.push(get(r, "text").to_owned());
        }
        let first = head.take();
        out.push(Row { icon: "user", rule_above: first.is_some(), head: first, sub: under.join(" · "), value_tone: (get_num(r, "cases").unwrap_or(0) > 0).then_some(BAD), ..row(get(r, "name"), passport(get(r, "passport")), Kind::Info) });
        decide(&mut out, id, "rp_doc_gun_decide", Field::GunNo(id.to_owned()), get(r, "name"));
    }
    out
}

/// What [`Page::Write`] says it is typing.
pub(super) fn write_what(f: &Field, rp: &Rp) -> String {
    match f {
        Field::Appoint(office) => tf("rp.gov.write.appoint", &[&t(&format!("rp.gov.office.{office}"))]),
        Field::BonusTo => t("rp.gov.write.bonus_to").to_owned(),
        Field::Bonus { passport: p, amount } => tf("rp.gov.write.bonus", &[&money(*amount), &passport(p)]),
        Field::Spend { kind, amount } => tf("rp.gov.write.spend", &[&money(*amount), &t(&format!("rp.gov.spend.{kind}"))]),
        Field::Say(case) => tf("rp.gov.write.say", &[case]),
        Field::Evidence { case, kind } => match kind.as_str() {
            "text" => tf("rp.gov.write.ev_text", &[case]),
            "arrest" => tf("rp.gov.write.ev_arrest", &[case]),
            _ => tf("rp.gov.write.ev_records", &[&t(&format!("rp.gov.ev.{kind}")), case]),
        },
        Field::Verdict { case, keys } => {
            let of = |k: &str| keys.iter().find(|(n, _)| *n == k).map_or("", |(_, v)| v.as_str());
            let n = |k: &str| of(k).parse::<i64>().unwrap_or(0);
            let mut what = t(&format!("rp.gov.verdict.{}", of("verdict"))).to_owned();
            match of("verdict") {
                "guilty" => what = format!("{what}, {}", sanction(n("term_min"), n("fine"))),
                "acquit" | "award" if n("amount") > 0 => what = format!("{what}, {}", money(n("amount"))),
                _ => {}
            }
            tf("rp.gov.write.verdict", &[case, &what])
        }
        Field::Passport => t("rp.gov.write.passport").to_owned(),
        Field::Property => t("rp.gov.write.property").to_owned(),
        Field::Text => t("rp.gov.write.text").to_owned(),
        Field::WarrantNo(_) | Field::PermitNo(_) | Field::GunNo(_) => t("rp.gov.write.decline").to_owned(),
        Field::Business(_, title) => match num(rp, "biz_fee").filter(|f| *f > 0) {
            Some(fee) => tf("rp.gov.write.business_fee", &[title, &money(fee)]),
            None => tf("rp.gov.write.business", &[title]),
        },
        Field::Permit(_, title) => tf("rp.gov.write.permit", &[title]),
        Field::Gun => match num(rp, "gun_fee").filter(|f| *f > 0) {
            Some(fee) => tf("rp.gov.write.gun_fee", &[&money(fee)]),
            None => t("rp.gov.write.gun").to_owned(),
        },
    }
}

/// The page a typing was opened from, and Esc goes back to.
pub(super) fn home(f: &Field) -> Page {
    match f {
        Field::Appoint(_) | Field::BonusTo | Field::Bonus { .. } | Field::Spend { .. } => Page::CityRule,
        Field::Say(_) | Field::Evidence { .. } => Page::CourtCase,
        Field::Verdict { .. } => Page::CourtVerdict,
        Field::Passport | Field::Property | Field::Text => Page::CourtForm,
        Field::WarrantNo(_) => Page::Court,
        Field::PermitNo(_) | Field::GunNo(_) | Field::Business(..) | Field::Permit(..) | Field::Gun => Page::Papers,
    }
}

/// The text key of a page's title.
pub(super) fn title(page: Page) -> &'static str {
    match page {
        Page::CityBudget => "rp.gov.treasury",
        Page::CityLaws | Page::CityLaw => "rp.gov.laws",
        Page::CityRule => "rp.gov.rule",
        Page::Court | Page::CourtCase | Page::CourtVerdict | Page::CourtForm => "rp.gov.court",
        Page::Papers => "rp.gov.docs",
        _ => "rp.gov.city",
    }
}

/// The order of the page opened: the server's parts as they are now.
pub(super) fn ask(page: Page) -> &'static str {
    match page {
        Page::City | Page::Papers => "rp_gov",
        Page::CityBudget => "rp_gov_budget",
        Page::Court => "rp_court",
        _ => "",
    }
}

/// What is said for the second press of an order that cannot be taken back (`None`: it pays).
pub(super) fn confirm(cmd: &str) -> Option<&'static str> {
    matches!(cmd, "rp_gov_resign" | "rp_gov_dismiss" | "rp_court_drop" | "rp_doc_business_close").then_some("rp.gov.confirm")
}

/// One page back from a page of these; the server is told when a case is left.
pub(super) fn back(m: &mut Menu) {
    let to = match m.page {
        Page::CityLaw => Page::CityLaws,
        Page::CourtCase => {
            let _ = linkomods::multi_command("rp_court_case", &[("id", "0")]);
            Page::Court
        }
        Page::CourtVerdict => Page::CourtCase,
        Page::CourtForm => Page::Court,
        _ => Page::City,
    };
    go(m, to);
}

fn send(s: &mut State, cmd: &'static str, keys: Vec<(&'static str, String)>, done: String) {
    let m = &mut s.menu.look.player;
    let pairs: Vec<(&str, &str)> = keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
    s.menu.note = Some(match linkomods::multi_command(cmd, &pairs) {
        Ok(id) => rp_sent(m, id, cmd, done),
        Err(e) => e,
    });
}

fn toggle(list: &mut Vec<String>, x: String) {
    match list.iter().position(|c| *c == x) {
        Some(at) => {
            list.remove(at);
        }
        None => list.push(x),
    }
}

/// Enter on a row of these pages.
pub(super) fn choose(s: &mut State, d: Do) {
    let m = &mut s.menu.look.player;
    match d {
        Do::Law(code) => {
            m.gov.law = code;
            m.gov.set(Num::LawTerm, None);
            m.gov.set(Num::LawFine, None);
            go(m, Page::CityLaw);
        }
        Do::Set(n, v) => m.gov.set(n, Some(v)),
        Do::Case(id) => {
            m.gov.case = id.clone();
            go(m, Page::CourtCase);
            if linkomods::multi_command("rp_court_case", &[("id", id.as_str())]).is_ok() {
                m.list_asked = Some(Instant::now());
            }
        }
        Do::Decide => {
            m.gov.verdict.clear();
            m.gov.revoke.clear();
            for n in [Num::Term, Num::Fine, Num::Amount] {
                m.gov.set(n, None);
            }
            go(m, Page::CourtVerdict);
        }
        Do::Verdict(v) => {
            m.gov.verdict = v;
            m.gov.set(Num::Amount, None);
        }
        Do::Revoke(k) => toggle(&mut m.gov.revoke, k),
        Do::Form(f) => {
            m.gov = Draft { form: f, nums: m.gov.nums, law: std::mem::take(&mut m.gov.law), bonus_to: std::mem::take(&mut m.gov.bonus_to), case: std::mem::take(&mut m.gov.case), ..Draft::default() };
            m.gov.set(Num::Claim, None);
            go(m, Page::CourtForm);
        }
        Do::Charge(code) => toggle(&mut m.gov.charges, code),
        Do::Evidence { case, kind, about } => {
            m.write = Some(Write::Gov(Field::Evidence { case, kind }));
            go(m, Page::Write);
            m.search = about;
        }
        Do::Send { cmd, keys, done } => {
            let to = if m.page == Page::CityLaw { Page::CityLaws } else { Page::Court };
            (m.gov.passport, m.gov.property, m.gov.text) = Default::default();
            m.gov.charges.clear();
            go(m, to);
            send(s, cmd, keys, done);
        }
    }
}

/// What comes of what was typed: kept in the draft, or an order (with the page to go to).
#[derive(Debug, PartialEq)]
enum Typed {
    Keep,
    Send(&'static str, Vec<(&'static str, String)>, String, Page),
}

/// What typing `typed` into `f` does (the draft keeps a passport, a property and a text
/// itself); or why not.
fn typed_order(f: &Field, d: &mut Draft, typed: &str) -> Result<Typed, String> {
    let raw = typed.trim();
    if raw.is_empty() {
        return Err(t("rp.write.empty").to_owned());
    }
    // The keyboard writes small letters only: the first of a text a capital.
    let mut chars = raw.chars();
    let text = chars.next().map(|c| c.to_uppercase().chain(chars).collect::<String>()).unwrap_or_default();
    let number = || -> Result<String, String> {
        let n: String = raw.chars().filter(|c| !c.is_whitespace()).collect();
        if n.len() == 6 && n.bytes().all(|b| b.is_ascii_digit()) { Ok(n) } else { Err(t("rp.gov.bad_passport").to_owned()) }
    };
    let long = |least: usize, most: usize| -> Result<String, String> {
        if text.chars().count() < least { Err(tf("rp.gov.short", &[&least])) } else { Ok(text.chars().take(most).collect()) }
    };
    let decline = |cmd: &'static str, id: &String, to: Page| -> Result<Typed, String> {
        Ok(Typed::Send(cmd, vec![("id", id.clone()), ("ok", "0".to_owned()), ("text", long(3, 200)?)], t("rp.gov.declined").to_owned(), to))
    };
    Ok(match f {
        Field::Appoint(office) => {
            let title = t(&format!("rp.gov.office.{office}")).to_owned();
            Typed::Send("rp_gov_appoint", vec![("passport", number()?), ("office", office.clone())], tf("rp.gov.appointed", &[&title]), Page::CityRule)
        }
        Field::BonusTo => {
            d.bonus_to = number()?;
            Typed::Keep
        }
        Field::Bonus { passport, amount } => {
            let keys = vec![("passport", passport.clone()), ("amount", amount.to_string()), ("reason", long(3, WRITE_MOST)?)];
            d.bonus_to.clear();
            Typed::Send("rp_gov_bonus", keys, tf("rp.gov.bonus.given", &[&money(*amount)]), Page::CityRule)
        }
        Field::Spend { kind, amount } => {
            let keys = vec![("kind", kind.clone()), ("amount", amount.to_string()), ("text", long(3, WRITE_MOST)?)];
            Typed::Send("rp_gov_spend", keys, tf("rp.gov.spend.done", &[&money(*amount)]), Page::CityRule)
        }
        Field::Say(case) => Typed::Send("rp_court_say", vec![("id", case.clone()), ("text", text.clone())], t("rp.gov.case.said").to_owned(), Page::CourtCase),
        Field::Evidence { case, kind } => {
            let mut keys = vec![("id", case.clone()), ("kind", kind.clone())];
            match kind.as_str() {
                "text" => keys.push(("text", long(3, WRITE_MOST)?)),
                // The booking's number.
                "arrest" => {
                    let n: String = raw.chars().filter(|c| !c.is_whitespace()).collect();
                    if n.is_empty() || !n.bytes().all(|b| b.is_ascii_digit()) {
                        return Err(t("rp.gov.bad_number").to_owned());
                    }
                    keys.push(("ref", n));
                }
                _ => keys.push(("ref", number()?)),
            }
            Typed::Send("rp_court_evidence", keys, t("rp.gov.case.attached").to_owned(), Page::CourtCase)
        }
        Field::Verdict { case, keys } => {
            let mut keys = keys.clone();
            keys.push(("text", text.clone()));
            Typed::Send("rp_court_verdict", keys, tf("rp.gov.verdict.done", &[case]), Page::CourtCase)
        }
        Field::Passport => {
            d.passport = number()?;
            Typed::Keep
        }
        Field::Property => {
            d.property = raw.chars().filter(|c| !c.is_whitespace()).take(64).collect();
            Typed::Keep
        }
        Field::Text => {
            d.text = long(5, if d.form == Form::Warrant { 200 } else { WRITE_MOST })?;
            Typed::Keep
        }
        Field::WarrantNo(id) => decline("rp_court_warrant_decide", id, Page::Court)?,
        Field::PermitNo(id) => decline("rp_doc_permit_decide", id, Page::Papers)?,
        Field::GunNo(id) => decline("rp_doc_gun_decide", id, Page::Papers)?,
        Field::Business(kind, _) => Typed::Send("rp_doc_business", vec![("name", long(3, 40)?), ("kind", kind.clone())], t("rp.gov.biz.sent").to_owned(), Page::Papers),
        Field::Permit(kind, title) => Typed::Send("rp_doc_permit", vec![("kind", kind.clone()), ("text", long(3, WRITE_MOST)?)], tf("rp.gov.permit.sent", &[title]), Page::Papers),
        Field::Gun => Typed::Send("rp_doc_gun", vec![("text", long(3, WRITE_MOST)?)], t("rp.gov.gun.sent").to_owned(), Page::Papers),
    })
}

/// [`Kind::WriteSend`] of these pages' typing: kept in the draft, or sent.
pub(super) fn typed(s: &mut State, f: Field) {
    let m = &mut s.menu.look.player;
    let text = m.search.clone();
    match typed_order(&f, &mut m.gov, &text) {
        Err(why) => s.menu.note = Some(why),
        Ok(Typed::Keep) => go(m, home(&f)),
        Ok(Typed::Send(cmd, keys, done, to)) => {
            go(m, to);
            send(s, cmd, keys, done);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn kv(pairs: &[(&str, &str)]) -> Vec<(String, String)> {
        pairs.iter().map(|(k, v)| ((*k).to_owned(), (*v).to_owned())).collect()
    }

    fn set(rp: &mut Rp, k: &str, v: &str) {
        rp.gov_keys.push((k.to_owned(), v.to_owned()));
    }

    fn state() -> State {
        State { path: Default::default(), file: crate::settings::file::File::parse(""), opts: Vec::new(), menu: Default::default(), manager: None, live: false, applied: false }
    }

    /// The state as the server sends it to a citizen who stands away from the city hall.
    fn with_state(rp: &mut Rp) {
        rp.gov_keys = kv(&[
            ("city", "1"), ("city_budget", "50000"), ("tax_income", "5"), ("tax_business", "5"), ("tax_property", "20"), ("salary_pct", "100"), ("benefit", "500"),
            ("benefit_can", "0"), ("benefit_why", "benefit_wait"), ("benefit_left", "4"), ("office", ""), ("office_title", ""), ("city_staff", "0"), ("council", "0"),
            ("judge", "0"), ("prosecutor", "0"),
            ("docs", "1"), ("doc_here", "0"), ("gun", ""), ("gun_text", ""), ("gun_fee", "2000"), ("gun_age", "21"), ("biz_fee", "2500"), ("biz_max", "3"), ("doc_staff", "0"), ("doc_gun_staff", "0"),
            ("court", "1"), ("court_role", ""), ("court_here", "0"), ("court_fee", "300"), ("appeal_fee", "500"), ("court_can_appeal", "0"), ("court_police", "0"),
            ("claim_max", "50000"), ("bail_min", "500"), ("bail_max", "50000"),
        ]);
        rp.gov_sections = vec![
            ("rp_official".into(), kv(&[("office", "mayor"), ("title", "Мэр"), ("name", "Анна Мэр"), ("passport", "100001"), ("online", "1")])),
            ("rp_official".into(), kv(&[("office", "judge"), ("title", "Судья"), ("name", "Пётр Судья"), ("passport", "100002"), ("online", "0")])),
            ("rp_law".into(), kv(&[("code", "theft"), ("kind", "crime"), ("title", "Кража"), ("term_s", "600"), ("fine", "800"), ("term_min_s", "300"), ("term_max_s", "1200"), ("fine_min", "400"), ("fine_max", "1600")])),
            ("rp_law".into(), kv(&[("code", "murder"), ("kind", "crime"), ("title", "Убийство"), ("term_s", "1800"), ("fine", "3000"), ("term_min_s", "900"), ("term_max_s", "3600"), ("fine_min", "1500"), ("fine_max", "6000")])),
            ("rp_law".into(), kv(&[("code", "parking"), ("kind", "admin"), ("title", "Парковка"), ("term_s", "0"), ("fine", "150"), ("term_min_s", "0"), ("term_max_s", "0"), ("fine_min", "75"), ("fine_max", "300")])),
            ("rp_bill".into(), kv(&[("id", "4"), ("code", "theft"), ("title", "Кража"), ("term_s", "900"), ("fine", "1000"), ("by", "Анна Мэр"), ("yes", "1"), ("no", "0"), ("left_s", "3600"), ("voted", "")])),
            ("rp_business_reg".into(), kv(&[("id", "3"), ("number", "17"), ("name", "Кафе Оушен"), ("kind", "food"), ("kind_title", "Общепит"), ("state", "active")])),
            ("rp_permit".into(), kv(&[("id", "5"), ("kind", "trade"), ("title", "Уличная торговля"), ("state", "approved"), ("left_s", "7200"), ("text", "Лоток у пляжа"), ("note", "")])),
            ("rp_doc_kind".into(), kv(&[("what", "permit"), ("id", "event"), ("title", "Мероприятие"), ("fee", "300"), ("hours", "24")])),
            ("rp_doc_kind".into(), kv(&[("what", "permit"), ("id", "protest"), ("title", "Митинг"), ("fee", "0"), ("hours", "12")])),
            ("rp_doc_kind".into(), kv(&[("what", "business"), ("id", "shop"), ("title", "Магазин"), ("fee", "2500")])),
            ("rp_court_case".into(), kv(&[("id", "7"), ("kind", "criminal"), ("kind_title", "Уголовное дело"), ("state", "filed"), ("state_title", "Подано"), ("defendant", "Олег Вор"), ("defendant_passport", "222222"), ("plaintiff", ""), ("judge", ""), ("charges", "Кража"), ("hearing_in_s", ""), ("verdict", ""), ("mine", "")])),
            ("rp_court_case".into(), kv(&[("id", "8"), ("kind", "civil"), ("kind_title", "Иск"), ("state", "decided"), ("state_title", "Решено"), ("defendant", "Олег Вор"), ("plaintiff", "Иван Петров"), ("verdict", "award"), ("verdict_title", "Взыскано"), ("mine", "plaintiff")])),
        ];
    }

    /// The case №7 as the server sends it once opened.
    fn with_case(rp: &mut Rp, state: &str, mine: &str) {
        rp.gov_keys.retain(|(k, _)| !k.starts_with("case_"));
        rp.gov_keys.extend(kv(&[
            ("case_id", "7"), ("case_kind", "criminal"), ("case_kind_title", "Уголовное дело"), ("case_state", state), ("case_state_title", "Идёт заседание"),
            ("case_text", "Задержан при выходе из магазина с чужой сумкой, оформлен патрулём"), ("case_defendant", "Олег Вор"), ("case_defendant_passport", "222222"),
            ("case_plaintiff", ""), ("case_judge", "Пётр Судья"), ("case_prosecutor", ""), ("case_lawyer", ""), ("case_term_s", "0"), ("case_fine", "0"), ("case_amount", "0"),
            ("case_verdict", ""), ("case_verdict_title", ""), ("case_verdict_text", ""), ("case_absent", "0"), ("case_mine", mine), ("case_appealed", "0"), ("case_hearing_at", "1797249600"),
            ("case_booked_term_s", "1200"), ("case_booked_fine", "800"), ("case_comp_max", "5000"), ("case_term_min_s", "300"), ("case_term_max_s", "1200"), ("case_fine_min", "400"), ("case_fine_max", "1600"),
        ]));
        rp.gov_sections.retain(|(n, _)| !n.starts_with("rp_case_"));
        rp.gov_sections.extend([
            ("rp_case_charge".to_owned(), kv(&[("code", "theft"), ("title", "Кража"), ("term_s", "600"), ("fine", "800")])),
            ("rp_case_evidence".to_owned(), kv(&[("id", "1"), ("kind", "arrest"), ("by", "Сервер"), ("text", "Оформил Иван Патруль: кража, 20 мин, штраф $800; молчал; адвоката не было"), ("at", "1797249600")])),
            ("rp_case_line".to_owned(), kv(&[("at", "1797249700"), ("who", "Пётр Судья"), ("role", "judge"), ("text", "Заседание открыто.")])),
        ]);
    }

    fn act_of<'a>(list: &'a [Row], cmd: &str) -> Vec<&'a Row> {
        list.iter().filter(|r| matches!(&r.kind, Kind::RpAct { cmd: c, .. } if *c == cmd)).collect()
    }

    fn keys_of(r: &Row) -> Vec<(&'static str, String)> {
        match &r.kind {
            Kind::RpAct { keys, .. } | Kind::Gov(Do::Send { keys, .. }) => keys.clone(),
            other => panic!("no order: {other:?}"),
        }
    }

    fn pairs(list: &[(&'static str, &str)]) -> Vec<(&'static str, String)> {
        list.iter().map(|(k, v)| (*k, (*v).to_owned())).collect()
    }

    #[test]
    fn numbers_step_within_their_bounds_and_sums_go_round() {
        assert_eq!((down(150, 50, 75), down(100, 50, 75), down(75, 50, 75)), (100, 75, 75));
        assert_eq!((up(75, 50, 300), up(100, 50, 300), up(280, 50, 300), up(300, 50, 300)), (100, 150, 300, 300));
        assert_eq!((down(0, 1, 0), up(0, 5, 120), down(3, 5, 0), within(7, 10, 5)), (0, 5, 0, 10));
        assert_eq!((term_step(5, 20), term_step(15, 60), fine_step(300), fine_step(1600), fine_step(6000)), (1, 5, 50, 100, 250));
        let list = amounts(1000);
        assert_eq!(list, vec![100, 250, 500, 1000]);
        assert_eq!((pick(&list, None), pick(&list, Some(500)), pick(&list, Some(7)), pick(&[], Some(7))), (Some(100), Some(500), Some(100), None));
        assert_eq!((next(&list, 100), next(&list, 1000), next(&list, 7), next(&[], 7)), (250, 100, 100, 7));
        assert_eq!((rate_text("property", 20), rate_text("income", 5)), (tf("rp.gov.rate.per_day", &[&0, &"20"]), "5 %".to_owned()));
        assert_eq!(sanction(0, 150), money(150));
    }

    #[test]
    fn the_city_shows_the_treasury_the_rates_the_benefit_and_the_officials() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "123456".into(), ..Rp::default() };
        assert!(main_rows(&rp).is_empty(), "no state on the server: no rows");
        with_state(&mut rp);
        let home = main_rows(&rp);
        assert_eq!(home.iter().map(|r| r.kind.clone()).collect::<Vec<_>>(), vec![Kind::Go(Page::City), Kind::Go(Page::Court), Kind::Go(Page::Papers)]);
        assert_eq!((home[0].value.clone(), home[1].value.clone()), (money(50_000), String::new()));
        let m = Menu { page: Page::City, ..Menu::default() };
        let list = rows(&m, &rp);
        assert_eq!(list[0].kind, Kind::Go(Page::CityBudget));
        let value = |label: &str| list.iter().find(|r| r.label == t(label)).map(|r| r.value.clone());
        assert_eq!(value("rp.gov.rate.income"), Some("5 %".to_owned()));
        assert_eq!(value("rp.gov.rate.property"), Some(tf("rp.gov.rate.per_day", &[&0, &"20"])));
        assert_eq!(value("rp.gov.rate.benefit"), Some(money(500)));
        // The benefit: dim with the server's reason, then to take.
        let benefit = list.iter().find(|r| r.label == t("rp.gov.benefit.claim")).unwrap();
        assert!(benefit.dim && benefit.kind == Kind::Info);
        assert_eq!(benefit.reason, Some(super::super::super::rp::refusal("benefit_wait")));
        assert_eq!(benefit.sub, tf("rp.gov.benefit.left", &[&4]));
        set(&mut rp, "benefit_can", "1");
        assert_eq!(act_of(&rows(&m, &rp), "rp_benefit_claim").len(), 1);
        // A citizen: no panel, no office; the officials, the one online lit.
        assert!(!list.iter().any(|r| r.kind == Kind::Go(Page::CityRule)));
        assert!(act_of(&list, "rp_gov_resign").is_empty());
        let (mayor, judge) = (list.iter().find(|r| r.label == "Анна Мэр").unwrap(), list.iter().find(|r| r.label == "Пётр Судья").unwrap());
        assert!(!mayor.dim && mayor.value_tone == Some(OK) && judge.dim && judge.value == "Судья");
        // A judge: the office, and leaving it asks twice.
        set(&mut rp, "office", "judge");
        set(&mut rp, "office_title", "Судья");
        let list = rows(&m, &rp);
        assert!(matches!(&act_of(&list, "rp_gov_resign")[0].kind, Kind::RpAct { cost: true, .. }));
        assert_eq!(confirm("rp_gov_resign"), Some("rp.gov.confirm"));
        assert_eq!(confirm("rp_benefit_claim"), None);
        // The mayor or a deputy: the panel.
        set(&mut rp, "city_staff", "1");
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::Go(Page::CityRule)));
        // The treasury's log: asked for, then its lines with their signs.
        let mut m = Menu { page: Page::CityBudget, list_asked: Some(Instant::now()), ..Menu::default() };
        assert_eq!(rows(&m, &rp)[0].label, t("rp.list.loading"));
        m.list_asked = None;
        assert_eq!(rows(&m, &rp)[0].label, t("rp.gov.budget.none"));
        for (k, v) in [("budget", "1"), ("budget_in_day", "1200"), ("budget_out_day", "700")] {
            set(&mut rp, k, v);
        }
        rp.gov_sections.push(("rp_budget_line".into(), kv(&[("at", "1797249600"), ("kind", "fines"), ("title", "Штрафы"), ("delta", "300"), ("text", "Парковка"), ("by", "Иван Патруль")])));
        rp.gov_sections.push(("rp_budget_line".into(), kv(&[("at", "1797249700"), ("kind", "bonus"), ("title", "Премия"), ("delta", "-500"), ("text", "За службу"), ("by", "Анна Мэр")])));
        let list = rows(&m, &rp);
        let line = |label: &str| list.iter().find(|r| r.label == label).unwrap();
        assert_eq!((line("Штрафы").value.clone(), line("Штрафы").value_tone), (signed(300), Some(OK)));
        assert_eq!((line("Премия").value.clone(), line("Премия").value_tone), (signed(-500), Some(BAD)));
        assert!(line("Премия").sub.starts_with("За службу · Анна Мэр"));
        assert_eq!(list.iter().find(|r| r.label == t("rp.gov.budget.out_day")).unwrap().value, signed(-700));
        assert_eq!((ask(Page::CityBudget), ask(Page::Court), ask(Page::City), ask(Page::CourtCase)), ("rp_gov_budget", "rp_court", "rp_gov", ""));
    }

    #[test]
    fn the_laws_are_voted_and_proposed_within_their_bounds() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "123456".into(), ..Rp::default() };
        with_state(&mut rp);
        let mut m = Menu { page: Page::CityLaws, ..Menu::default() };
        // A citizen reads: two codes, the bill with its votes, nothing to press.
        let list = rows(&m, &rp);
        assert_eq!(list.iter().filter_map(|r| r.head.clone()).collect::<Vec<_>>(), vec![t("rp.gov.bills").to_owned(), t("rp.gov.laws.crime").to_owned(), t("rp.gov.laws.admin").to_owned()]);
        assert_eq!(list[0].value, tf("rp.gov.bill.votes", &[&"1", &"0"]));
        assert!(list[0].sub.contains(&sanction(15, 1000)), "{}", list[0].sub);
        assert_eq!(list.iter().find(|r| r.label == "Парковка").unwrap().value, money(150));
        assert!(list.iter().all(|r| r.kind == Kind::Info));
        // A councillor votes, and may propose.
        set(&mut rp, "council", "1");
        let list = rows(&m, &rp);
        let votes: Vec<_> = act_of(&list, "rp_law_vote").into_iter().map(keys_of).collect();
        assert_eq!(votes, vec![pairs(&[("id", "4"), ("yes", "1")]), pairs(&[("id", "4"), ("yes", "0")])]);
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Law("theft".into()))));
        // Voted: no more to press on the bill.
        rp.gov_sections.iter_mut().find(|(n, _)| n == "rp_bill").unwrap().1.push(("voted".into(), "yes".into()));
        rp.gov_sections.iter_mut().find(|(n, _)| n == "rp_bill").unwrap().1.retain(|(k, v)| k != "voted" || !v.is_empty());
        assert!(act_of(&rows(&m, &rp), "rp_law_vote").is_empty());
        // An article: as it is nothing is sent; stepped, the bill with minutes and the fine.
        m.page = Page::CityLaw;
        m.gov.law = "theft".into();
        let list = rows(&m, &rp);
        assert_eq!(list.last().unwrap().kind, Kind::Info);
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::LawTerm, 11))) && list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::LawTerm, 9))));
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::LawFine, 900))) && list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::LawFine, 700))));
        m.gov.set(Num::LawTerm, Some(20));
        m.gov.set(Num::LawFine, Some(9999));
        let list = rows(&m, &rp);
        assert_eq!(keys_of(list.last().unwrap()), pairs(&[("code", "theft"), ("term_min", "20"), ("fine", "1600")]));
        assert!(matches!(&list.last().unwrap().kind, Kind::Gov(Do::Send { cmd: "rp_law_propose", .. })));
        // At a bound the step is dim and does nothing, in its place.
        let more = list.iter().filter(|r| r.label == tf("rp.gov.more", &[&minutes(20)])).collect::<Vec<_>>();
        assert!(more.len() == 1 && more[0].dim && more[0].kind == Kind::Info);
        // An administrative article has no term.
        m.gov = Draft { law: "parking".into(), ..Draft::default() };
        let list = rows(&m, &rp);
        assert!(!list.iter().any(|r| r.label == t("rp.gov.term")));
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::LawFine, 200))) && list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::LawFine, 100))));
    }

    #[test]
    fn the_mayors_panel_sets_rates_gives_offices_bonuses_and_spends() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "100001".into(), ..Rp::default() };
        with_state(&mut rp);
        let mut m = Menu { page: Page::CityRule, ..Menu::default() };
        assert_eq!(rows(&m, &rp)[0].label, super::super::super::rp::refusal("not_city"), "not the mayor's or a deputy's");
        for (k, v) in [("city_staff", "1"), ("tax_income_min", "0"), ("tax_income_max", "5"), ("tax_business_min", "0"), ("tax_business_max", "15"), ("salary_min", "80"), ("salary_max", "130"), ("benefit_min", "200"), ("benefit_max", "1000"), ("bonus_max", "5000"), ("spend_left", "1000")] {
            set(&mut rp, k, v);
        }
        let list = rows(&m, &rp);
        // The rates, one step each way within the bounds (the income tax is at its most).
        let rates: Vec<_> = act_of(&list, "rp_gov_rate").into_iter().map(keys_of).collect();
        assert_eq!(
            rates,
            vec![
                pairs(&[("what", "income"), ("value", "4")]),
                pairs(&[("what", "business"), ("value", "4")]),
                pairs(&[("what", "business"), ("value", "6")]),
                pairs(&[("what", "salary"), ("value", "95")]),
                pairs(&[("what", "salary"), ("value", "105")]),
                pairs(&[("what", "benefit"), ("value", "400")]),
                pairs(&[("what", "benefit"), ("value", "600")]),
            ]
        );
        // An office: its passport typed.
        for office in OFFICES {
            assert!(list.iter().any(|r| r.kind == write(Field::Appoint(office.to_owned()))), "{office}");
        }
        assert_eq!(typed_order(&Field::Appoint("judge".into()), &mut m.gov, "12345"), Err(t("rp.gov.bad_passport").to_owned()));
        assert_eq!(
            typed_order(&Field::Appoint("judge".into()), &mut m.gov, "123 456"),
            Ok(Typed::Send("rp_gov_appoint", pairs(&[("passport", "123456"), ("office", "judge")]), tf("rp.gov.appointed", &[&t("rp.gov.office.judge")]), Page::CityRule))
        );
        // Taken away: the officials but the mayor, pressed twice.
        let gone = act_of(&list, "rp_gov_dismiss");
        assert_eq!(gone.len(), 1);
        assert_eq!(keys_of(gone[0]), pairs(&[("passport", "100002")]));
        assert!(matches!(&gone[0].kind, Kind::RpAct { cost: true, .. }));
        // A bonus: the passport, an amount of what may still be spent, then the reason.
        let give = |m: &Menu| rows(m, &rp).into_iter().find(|r| r.label == t("rp.gov.bonus.give")).unwrap();
        assert_eq!(give(&m).kind, Kind::Info);
        assert_eq!(typed_order(&Field::BonusTo, &mut m.gov, "100002"), Ok(Typed::Keep));
        assert_eq!(give(&m).kind, write(Field::Bonus { passport: "100002".into(), amount: 100 }));
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Bonus, 250))));
        m.gov.set(Num::Bonus, Some(1000));
        assert_eq!(give(&m).kind, write(Field::Bonus { passport: "100002".into(), amount: 1000 }));
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Bonus, 100))), "the most today: round to the least");
        assert_eq!(typed_order(&Field::Bonus { passport: "100002".into(), amount: 1000 }, &mut m.gov, "за"), Err(tf("rp.gov.short", &[&3])));
        assert_eq!(
            typed_order(&Field::Bonus { passport: "100002".into(), amount: 1000 }, &mut m.gov, "за службу"),
            Ok(Typed::Send("rp_gov_bonus", pairs(&[("passport", "100002"), ("amount", "1000"), ("reason", "За службу")]), tf("rp.gov.bonus.given", &[&money(1000)]), Page::CityRule))
        );
        assert!(m.gov.bonus_to.is_empty());
        // An expense: the kind and the amount pressed, the text typed.
        let list = rows(&m, &rp);
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::SpendKind, 1))));
        m.gov.set(Num::SpendKind, Some(2));
        m.gov.set(Num::Spend, Some(500));
        assert!(rows(&m, &rp).iter().any(|r| r.kind == write(Field::Spend { kind: "equipment".into(), amount: 500 })));
        assert_eq!(
            typed_order(&Field::Spend { kind: "equipment".into(), amount: 500 }, &mut m.gov, "рации патрулю"),
            Ok(Typed::Send("rp_gov_spend", pairs(&[("kind", "equipment"), ("amount", "500"), ("text", "Рации патрулю")]), tf("rp.gov.spend.done", &[&money(500)]), Page::CityRule))
        );
        // Nothing left to spend today: said, not pressed.
        set(&mut rp, "spend_left", "0");
        let list = rows(&m, &rp);
        assert_eq!(list.iter().filter(|r| r.reason == Some(super::super::super::rp::refusal("budget_limit"))).count(), 2);
        assert!(!list.iter().any(|r| matches!(&r.kind, Kind::WriteTo(Write::Gov(Field::Spend { .. } | Field::Bonus { .. })))));
    }

    #[test]
    fn the_court_lists_cases_and_takes_claims_charges_and_warrants() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "123456".into(), ..Rp::default() };
        with_state(&mut rp);
        let mut m = Menu { page: Page::Court, ..Menu::default() };
        // A citizen: a claim; the cases by their groups; no charge, no warrant, no appeal.
        let list = rows(&m, &rp);
        assert_eq!(list[0].kind, Kind::Gov(Do::Form(Form::Claim)));
        assert_eq!(list[0].value, money(300));
        assert!(!list.iter().any(|r| matches!(&r.kind, Kind::Gov(Do::Form(Form::Charge | Form::Warrant)))));
        assert!(act_of(&list, "rp_court_appeal").is_empty());
        let heads: Vec<String> = list.iter().filter_map(|r| r.head.clone()).collect();
        assert_eq!(heads, vec![t("rp.gov.cases.waiting").to_owned(), t("rp.gov.cases.decided").to_owned()]);
        let case = |list: &[Row], id: &str| list.iter().find(|r| r.kind == Kind::Gov(Do::Case(id.into()))).cloned().unwrap();
        assert_eq!((case(&list, "8").value, case(&list, "8").icon), ("Взыскано".to_owned(), "book"));
        assert_eq!(main_rows(&rp)[1].value, String::new(), "nothing of this player's is open");
        // An arrest to appeal: the fee on the row, pressed twice.
        set(&mut rp, "court_can_appeal", "1");
        let list = rows(&m, &rp);
        let appeal = act_of(&list, "rp_court_appeal");
        assert!(matches!(&appeal[0].kind, Kind::RpAct { keys, cost: true, .. } if keys.is_empty()));
        assert_eq!(appeal[0].value, money(500));
        // A judge: the filed case waits for them, and so do the warrants asked.
        set(&mut rp, "court_role", "judge");
        rp.gov_sections.push(("rp_warrant_request".into(), kv(&[("id", "2"), ("by", "Иван Патруль"), ("passport", "222222"), ("name", "Олег Вор"), ("property", "h12"), ("reason", "Склад краденого"), ("state", "asked"), ("judge", ""), ("note", ""), ("mine", "0")])));
        let list = rows(&m, &rp);
        assert_eq!(case(&list, "7").icon, "alert");
        assert_eq!(main_rows(&rp)[1].value, tf("rp.gov.court.count", &[&2]));
        assert_eq!(keys_of(act_of(&list, "rp_court_warrant_decide")[0]), pairs(&[("id", "2"), ("ok", "1")]));
        assert!(list.iter().any(|r| r.kind == write(Field::WarrantNo("2".into()))));
        assert_eq!(typed_order(&Field::WarrantNo("2".into()), &mut m.gov, "да"), Err(tf("rp.gov.short", &[&3])));
        assert_eq!(
            typed_order(&Field::WarrantNo("2".into()), &mut m.gov, "нет оснований"),
            Ok(Typed::Send("rp_court_warrant_decide", pairs(&[("id", "2"), ("ok", "0"), ("text", "Нет оснований")]), t("rp.gov.declined").to_owned(), Page::Court))
        );
        // The policeman who asked sees its state, and decides nothing.
        set(&mut rp, "court_role", "");
        set(&mut rp, "court_police", "1");
        rp.gov_sections.last_mut().unwrap().1 = kv(&[("id", "2"), ("passport", "222222"), ("name", "Олег Вор"), ("property", "h12"), ("reason", "Склад краденого"), ("state", "declined"), ("judge", "Пётр Судья"), ("note", "Нет оснований"), ("mine", "1")]);
        let list = rows(&m, &rp);
        let asked = list.iter().find(|r| r.head == Some(t("rp.gov.warrants").to_owned())).unwrap();
        assert_eq!((asked.value.clone(), asked.value_tone), (t("rp.gov.warrant.declined").to_owned(), Some(BAD)));
        assert!(asked.sub.ends_with("Пётр Судья · Нет оснований"), "{}", asked.sub);
        assert!(act_of(&list, "rp_court_warrant_decide").is_empty());
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Form(Form::Warrant))));
        // The warrant's request: all typed, sent when whole.
        m.page = Page::CourtForm;
        m.gov.form = Form::Warrant;
        let last = |m: &Menu, rp: &Rp| rows(m, rp).into_iter().last().unwrap();
        assert_eq!(last(&m, &rp).kind, Kind::Info);
        assert_eq!(typed_order(&Field::Passport, &mut m.gov, "222222"), Ok(Typed::Keep));
        assert_eq!(typed_order(&Field::Property, &mut m.gov, "h12"), Ok(Typed::Keep));
        assert_eq!(typed_order(&Field::Text, &mut m.gov, "скл"), Err(tf("rp.gov.short", &[&5])));
        assert_eq!(typed_order(&Field::Text, &mut m.gov, "склад краденого"), Ok(Typed::Keep));
        assert_eq!(last(&m, &rp).kind, Kind::Gov(Do::Send { cmd: "rp_court_warrant_ask", keys: pairs(&[("passport", "222222"), ("property", "h12"), ("reason", "Склад краденого")]), done: t("rp.gov.warrant.sent").to_owned() }));
        // A claim: the amount pressed up to the server's most, the fee on the row.
        m.gov.form = Form::Claim;
        set(&mut rp, "claim_max", "1000");
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Claim, 250))));
        m.gov.set(Num::Claim, Some(1000));
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Claim, 100))));
        let send = last(&m, &rp);
        assert_eq!(keys_of(&send), pairs(&[("passport", "222222"), ("amount", "1000"), ("text", "Склад краденого")]));
        assert!(matches!(&send.kind, Kind::Gov(Do::Send { cmd: "rp_court_claim", .. })) && send.value == money(300));
        // A prosecutor's charge: criminal articles ticked, in the law's order.
        m.gov.form = Form::Charge;
        assert_eq!(last(&m, &rp).kind, Kind::Info, "no articles yet");
        assert!(!rows(&m, &rp).iter().any(|r| r.kind == Kind::Gov(Do::Charge("parking".into()))), "criminal only");
        m.gov.charges = vec!["murder".into(), "theft".into()];
        let send = last(&m, &rp);
        assert_eq!(keys_of(&send), pairs(&[("passport", "222222"), ("charges", "theft,murder"), ("text", "Склад краденого")]));
        assert!(matches!(&send.kind, Kind::Gov(Do::Send { cmd: "rp_court_file", .. })));
    }

    #[test]
    fn a_case_offers_what_the_role_and_the_state_allow() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "123456".into(), ..Rp::default() };
        with_state(&mut rp);
        let mut m = Menu { page: Page::CourtCase, ..Menu::default() };
        m.gov.case = "7".into();
        // Asked and not here yet: loading; not this player's: gone.
        m.list_asked = Some(Instant::now());
        assert_eq!(rows(&m, &rp)[0].label, t("rp.list.loading"));
        m.list_asked = None;
        assert_eq!(rows(&m, &rp)[0].label, t("rp.gov.case.gone"));
        let orders = |rp: &Rp, m: &Menu| -> Vec<&'static str> { rows(m, rp).iter().filter_map(|r| if let Kind::RpAct { cmd, .. } = &r.kind { Some(*cmd) } else { None }).collect() };
        // A judge and a filed case: take it.
        set(&mut rp, "court_role", "judge");
        with_case(&mut rp, "filed", "");
        let list = rows(&m, &rp);
        assert!(list.iter().any(|r| r.label == "Кража" && r.value == sanction(10, 800)));
        assert!(list.iter().any(|r| r.label == t("rp.gov.case.booked") && r.value == sanction(20, 800)));
        assert!(list.iter().any(|r| r.label == "Заседание открыто."));
        assert_eq!(orders(&rp, &m), vec!["rp_court_take"]);
        assert_eq!(keys_of(act_of(&list, "rp_court_take")[0]), pairs(&[("id", "7")]));
        // Its judge: the hearing scheduled and opened, the bail; no verdict before the hearing.
        with_case(&mut rp, "taken", "judge");
        assert_eq!(orders(&rp, &m), vec!["rp_court_schedule", "rp_court_open", "rp_court_bail"]);
        let list = rows(&m, &rp);
        assert_eq!(keys_of(act_of(&list, "rp_court_schedule")[0]), pairs(&[("id", "7"), ("min", "5")]));
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Schedule, 15))));
        assert_eq!(keys_of(act_of(&list, "rp_court_bail")[0]), pairs(&[("id", "7"), ("amount", "0")]));
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Bail, 500))));
        m.gov.set(Num::Schedule, Some(60));
        m.gov.set(Num::Bail, Some(50_000));
        let list = rows(&m, &rp);
        assert_eq!(keys_of(act_of(&list, "rp_court_schedule")[0]), pairs(&[("id", "7"), ("min", "60")]));
        assert_eq!(keys_of(act_of(&list, "rp_court_bail")[0]), pairs(&[("id", "7"), ("amount", "50000")]));
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Schedule, 5))) && list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Bail, 0))));
        assert!(!list.iter().any(|r| r.kind == Kind::Gov(Do::Decide)));
        // Every kind of evidence is the judge's; the records are of the defendant unless typed over.
        let kinds: Vec<String> = list.iter().filter_map(|r| match &r.kind { Kind::Gov(Do::Evidence { kind, .. }) => Some(kind.clone()), Kind::WriteTo(Write::Gov(Field::Evidence { kind, .. })) => Some(kind.clone()), _ => None }).collect();
        assert_eq!(kinds, vec!["text", "arrest", "bodycam", "fines", "record", "bank", "actions"]);
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Evidence { case: "7".into(), kind: "bank".into(), about: "222222".into() })));
        // The hearing: the word, the decision.
        with_case(&mut rp, "hearing", "judge");
        let list = rows(&m, &rp);
        assert_eq!(orders(&rp, &m), vec!["rp_court_bail"]);
        assert!(list.iter().any(|r| r.kind == write(Field::Say("7".into()))) && list.iter().any(|r| r.kind == Kind::Gov(Do::Decide)));
        assert_eq!(typed_order(&Field::Say("7".into()), &mut m.gov, "слово защите"), Ok(Typed::Send("rp_court_say", pairs(&[("id", "7"), ("text", "Слово защите")]), t("rp.gov.case.said").to_owned(), Page::CourtCase)));
        let ev = |kind: &str| Field::Evidence { case: "7".into(), kind: kind.into() };
        assert_eq!(typed_order(&ev("text"), &mut m.gov, "видел сам"), Ok(Typed::Send("rp_court_evidence", pairs(&[("id", "7"), ("kind", "text"), ("text", "Видел сам")]), t("rp.gov.case.attached").to_owned(), Page::CourtCase)));
        assert_eq!(typed_order(&ev("bank"), &mut m.gov, "222 222"), Ok(Typed::Send("rp_court_evidence", pairs(&[("id", "7"), ("kind", "bank"), ("ref", "222222")]), t("rp.gov.case.attached").to_owned(), Page::CourtCase)));
        assert_eq!(typed_order(&ev("bank"), &mut m.gov, "олег"), Err(t("rp.gov.bad_passport").to_owned()));
        assert_eq!(typed_order(&ev("arrest"), &mut m.gov, "41"), Ok(Typed::Send("rp_court_evidence", pairs(&[("id", "7"), ("kind", "arrest"), ("ref", "41")]), t("rp.gov.case.attached").to_owned(), Page::CourtCase)));
        assert_eq!(typed_order(&ev("arrest"), &mut m.gov, "сорок"), Err(t("rp.gov.bad_number").to_owned()));
        // A prosecutor and a lawyer who are not in the case: join, nothing else.
        for (role, label) in [("prosecutor", "rp.gov.case.join_prosecutor"), ("lawyer", "rp.gov.case.join_defender")] {
            set(&mut rp, "court_role", role);
            with_case(&mut rp, "scheduled", "");
            let list = rows(&m, &rp);
            assert_eq!(orders(&rp, &m), vec!["rp_court_join"], "{role}");
            assert_eq!(act_of(&list, "rp_court_join")[0].label, t(label));
            assert!(!list.iter().any(|r| matches!(&r.kind, Kind::Gov(Do::Evidence { .. }) | Kind::WriteTo(_))), "{role}");
        }
        // The defender: a statement, the booking, fines and past cases; no bank, no police log.
        with_case(&mut rp, "scheduled", "defender");
        let kinds: Vec<String> = rows(&m, &rp).iter().filter_map(|r| match &r.kind { Kind::Gov(Do::Evidence { kind, .. }) => Some(kind.clone()), Kind::WriteTo(Write::Gov(Field::Evidence { kind, .. })) => Some(kind.clone()), _ => None }).collect();
        assert_eq!(kinds, vec!["text", "arrest", "fines", "record"]);
        assert!(orders(&rp, &m).is_empty());
        // The defendant: decided, appeals once (the fee on the row, pressed twice).
        set(&mut rp, "court_role", "");
        with_case(&mut rp, "decided", "defendant");
        for (k, v) in [("case_verdict", "guilty"), ("case_verdict_title", "Виновен"), ("case_verdict_text", "Вина доказана записью оформления"), ("case_term_s", "900"), ("case_fine", "1000")] {
            set(&mut rp, k, v);
        }
        let list = rows(&m, &rp);
        assert!(list.iter().any(|r| r.label == "Виновен" && r.value == sanction(15, 1000)));
        let appeal = act_of(&list, "rp_court_appeal");
        assert!(matches!(&appeal[0].kind, Kind::RpAct { keys, cost: true, .. } if keys == &pairs(&[("case", "7")])));
        assert_eq!(appeal[0].value, money(500));
        set(&mut rp, "case_appealed", "1");
        assert!(orders(&rp, &m).is_empty(), "appealed already");
        // The plaintiff of an open claim takes it back; a judge gives it no bail.
        with_case(&mut rp, "filed", "plaintiff");
        set(&mut rp, "case_kind", "civil");
        set(&mut rp, "case_amount", "4000");
        let list = rows(&m, &rp);
        assert_eq!(orders(&rp, &m), vec!["rp_court_drop"]);
        assert!(matches!(&act_of(&list, "rp_court_drop")[0].kind, Kind::RpAct { cost: true, .. }));
        assert!(list.iter().any(|r| r.label == t("rp.gov.case.respondent")) && list.iter().any(|r| r.label == t("rp.gov.case.amount") && r.value == money(4000)));
    }

    #[test]
    fn the_judges_decision_fits_the_case_and_its_bounds() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "100002".into(), ..Rp::default() };
        with_state(&mut rp);
        set(&mut rp, "court_role", "judge");
        with_case(&mut rp, "hearing", "judge");
        let mut m = Menu { page: Page::CourtVerdict, ..Menu::default() };
        m.gov.case = "7".into();
        assert_eq!((verdicts("criminal", true), verdicts("review", true), verdicts("civil", false)), (&["guilty", "acquit", "dismiss"][..], &["guilty", "acquit", "uphold", "dismiss"][..], &["award", "dismiss"][..]));
        assert_eq!((verdicts("appeal", true), verdicts("appeal", false)), (&["guilty", "acquit", "uphold", "dismiss"][..], &["award", "uphold", "dismiss"][..]));
        let last = |m: &Menu, rp: &Rp| rows(m, rp).into_iter().last().unwrap();
        let reasons = |m: &Menu, rp: &Rp| match last(m, rp).kind {
            Kind::WriteTo(Write::Gov(Field::Verdict { keys, .. })) => keys,
            other => panic!("{other:?}"),
        };
        // Nothing picked: the verdicts of a criminal case, no reasons yet.
        let list = rows(&m, &rp);
        assert_eq!(list.iter().filter_map(|r| if let Kind::Gov(Do::Verdict(v)) = &r.kind { Some(v.as_str()) } else { None }).collect::<Vec<_>>(), vec!["guilty", "acquit", "dismiss"]);
        assert!(last(&m, &rp).dim && last(&m, &rp).kind == Kind::Info);
        // Guilty: as the law has it until stepped, within the articles' bounds; licences ticked.
        m.gov.verdict = "guilty".into();
        assert_eq!(reasons(&m, &rp), pairs(&[("id", "7"), ("verdict", "guilty"), ("term_min", "10"), ("fine", "800")]));
        let list = rows(&m, &rp);
        assert!(list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Term, 11))) && list.iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Fine, 700))));
        assert_eq!(list.iter().filter(|r| matches!(&r.kind, Kind::Gov(Do::Revoke(_)))).count(), 3);
        m.gov.set(Num::Term, Some(500));
        m.gov.set(Num::Fine, Some(1));
        m.gov.revoke = vec!["weapon".into(), "car".into()];
        let keys = reasons(&m, &rp);
        assert_eq!(keys, pairs(&[("id", "7"), ("verdict", "guilty"), ("term_min", "20"), ("fine", "400"), ("revoke", "car,weapon")]));
        let f = Field::Verdict { case: "7".into(), keys };
        assert_eq!(write_what(&f, &rp), tf("rp.gov.write.verdict", &[&"7", &format!("{}, {}", t("rp.gov.verdict.guilty"), sanction(20, 400))]));
        assert_eq!(home(&f), Page::CourtVerdict);
        let Ok(Typed::Send(cmd, keys, _, to)) = typed_order(&f, &mut m.gov, "вина доказана") else { panic!() };
        assert_eq!((cmd, to, keys.last().cloned()), ("rp_court_verdict", Page::CourtCase, Some(("text", "Вина доказана".to_owned()))));
        // Acquitted: a compensation up to the server's most, or none.
        m.gov.verdict = "acquit".into();
        m.gov.set(Num::Amount, None);
        assert_eq!(reasons(&m, &rp), pairs(&[("id", "7"), ("verdict", "acquit")]));
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Amount, 100))));
        m.gov.set(Num::Amount, Some(5000));
        assert_eq!(reasons(&m, &rp), pairs(&[("id", "7"), ("verdict", "acquit"), ("amount", "5000")]));
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Amount, 0))));
        // Dismissed: the reasons only.
        m.gov.verdict = "dismiss".into();
        assert_eq!(reasons(&m, &rp), pairs(&[("id", "7"), ("verdict", "dismiss")]));
        // A claim: awarded whole or less; guilty does not fit it.
        set(&mut rp, "case_kind", "civil");
        set(&mut rp, "case_amount", "4000");
        rp.gov_sections.retain(|(n, _)| n != "rp_case_charge");
        m.gov.verdict = "guilty".into();
        assert!(last(&m, &rp).dim, "a verdict of another kind of case is not sent");
        m.gov.verdict = "award".into();
        m.gov.set(Num::Amount, None);
        assert_eq!(reasons(&m, &rp), pairs(&[("id", "7"), ("verdict", "award"), ("amount", "4000")]));
        assert!(rows(&m, &rp).iter().any(|r| r.kind == Kind::Gov(Do::Set(Num::Amount, 2500))));
    }

    #[test]
    fn the_papers_are_asked_for_at_the_window_and_decided_by_the_staff() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "123456".into(), ..Rp::default() };
        with_state(&mut rp);
        let mut m = Menu { page: Page::Papers, ..Menu::default() };
        // Away from the city hall: what is held, and dim rows that say where to go.
        let list = rows(&m, &rp);
        assert_eq!(list[0].label, t("rp.gov.docs.go"));
        assert!(list.iter().any(|r| r.label == "Кафе Оушен" && r.value == tf("rp.gov.biz.number", &[&"17"])));
        let close = act_of(&list, "rp_doc_business_close");
        assert!(matches!(&close[0].kind, Kind::RpAct { keys, cost: true, .. } if keys == &pairs(&[("id", "3")])));
        let permit = list.iter().find(|r| r.label == "Уличная торговля").unwrap();
        assert_eq!((permit.value.clone(), permit.value_tone, permit.sub.as_str()), (tf("rp.gov.permit.approved_left", &[&left_text(7200)]), Some(OK), "Лоток у пляжа"));
        for label in ["Магазин", "Мероприятие", "Митинг"] {
            let r = list.iter().find(|r| r.label == label).unwrap();
            assert!(r.dim && r.kind == Kind::Info && r.sub == t("rp.gov.docs.go"), "{label}");
        }
        let gun = list.iter().find(|r| r.label == t("rp.gov.gun.ask")).unwrap();
        assert!(gun.dim && gun.kind == Kind::Info && gun.value == money(2000));
        assert!(!list.iter().any(|r| matches!(&r.kind, Kind::WriteTo(_))));
        // At the window: each is typed.
        set(&mut rp, "doc_here", "1");
        let list = rows(&m, &rp);
        assert_ne!(list[0].label, t("rp.gov.docs.go"));
        let find = |label: &str| list.iter().find(|r| r.label == label).cloned().unwrap();
        assert_eq!((find("Магазин").kind, find("Магазин").value), (write(Field::Business("shop".into(), "Магазин".into())), money(2500)));
        assert_eq!((find("Мероприятие").kind, find("Мероприятие").value, find("Мероприятие").sub), (write(Field::Permit("event".into(), "Мероприятие".into())), money(300), tf("rp.gov.permit.hours", &[&24])));
        assert_eq!(find("Митинг").value, t("rp.gov.free"));
        assert_eq!((find(t("rp.gov.gun.ask")).kind, find(t("rp.gov.gun.ask")).sub), (write(Field::Gun), tf("rp.gov.gun.ask.sub", &[&21])));
        assert_eq!(typed_order(&Field::Business("shop".into(), "Магазин".into()), &mut m.gov, "у моря"), Ok(Typed::Send("rp_doc_business", pairs(&[("name", "У моря"), ("kind", "shop")]), t("rp.gov.biz.sent").to_owned(), Page::Papers)));
        assert_eq!(typed_order(&Field::Permit("event".into(), "Мероприятие".into()), &mut m.gov, "концерт на пляже"), Ok(Typed::Send("rp_doc_permit", pairs(&[("kind", "event"), ("text", "Концерт на пляже")]), tf("rp.gov.permit.sent", &[&"Мероприятие"]), Page::Papers)));
        assert_eq!(typed_order(&Field::Gun, &mut m.gov, "для охраны магазина"), Ok(Typed::Send("rp_doc_gun", pairs(&[("text", "Для охраны магазина")]), t("rp.gov.gun.sent").to_owned(), Page::Papers)));
        assert_eq!(typed_order(&Field::Gun, &mut m.gov, "  "), Err(t("rp.write.empty").to_owned()));
        // As many businesses as one may hold: no more.
        set(&mut rp, "biz_max", "1");
        let shop = rows(&m, &rp).into_iter().find(|r| r.label == "Магазин").unwrap();
        assert!(shop.dim && shop.kind == Kind::Info && shop.sub == tf("rp.gov.biz.full", &[&1]));
        // The licence asked for, then held: nothing to ask.
        for (state, value) in [("pending", t("rp.gov.gun.pending")), ("approved", t("rp.license.have"))] {
            set(&mut rp, "gun", state);
            let list = rows(&m, &rp);
            assert_eq!(list.iter().find(|r| r.label == t("rp.license.weapon")).unwrap().value, value);
            assert!(!list.iter().any(|r| r.label == t("rp.gov.gun.ask")), "{state}");
        }
        set(&mut rp, "gun", "declined");
        set(&mut rp, "gun_text", "Судимость за последние 7 суток");
        let list = rows(&m, &rp);
        let held = list.iter().find(|r| r.label == t("rp.license.weapon")).unwrap();
        assert_eq!((held.value_tone, held.sub.as_str()), (Some(BAD), "Судимость за последние 7 суток"));
        assert!(list.iter().any(|r| r.kind == write(Field::Gun)), "declined: asked again");
        // Those who decide: the requests, approved at a press, declined with a reason.
        assert!(act_of(&list, "rp_doc_permit_decide").is_empty() && act_of(&list, "rp_doc_gun_decide").is_empty());
        rp.gov_sections.push(("rp_permit_request".into(), kv(&[("id", "9"), ("kind", "event"), ("title", "Мероприятие"), ("name", "Ольга"), ("passport", "333333"), ("text", "Концерт"), ("at", "1797249600")])));
        rp.gov_sections.push(("rp_gun_request".into(), kv(&[("id", "6"), ("name", "Олег Вор"), ("passport", "222222"), ("text", "Для самообороны"), ("at", "1797249600"), ("age", "34"), ("cases", "2")])));
        let list = rows(&m, &rp);
        assert_eq!(main_rows(&rp)[2].value, tf("rp.gov.docs.count", &[&2]));
        assert_eq!(keys_of(act_of(&list, "rp_doc_permit_decide")[0]), pairs(&[("id", "9"), ("ok", "1")]));
        assert_eq!(keys_of(act_of(&list, "rp_doc_gun_decide")[0]), pairs(&[("id", "6"), ("ok", "1")]));
        let asks = list.iter().find(|r| r.label == "Олег Вор").unwrap();
        assert_eq!((asks.sub.clone(), asks.value_tone), (format!("{} · {} · Для самообороны", tf("rp.gov.gun.age", &[&"34"]), tf("rp.gov.gun.cases", &[&"2"])), Some(BAD)));
        assert!(list.iter().any(|r| r.kind == write(Field::PermitNo("9".into()))) && list.iter().any(|r| r.kind == write(Field::GunNo("6".into()))));
        assert_eq!(typed_order(&Field::PermitNo("9".into()), &mut m.gov, "площадь занята"), Ok(Typed::Send("rp_doc_permit_decide", pairs(&[("id", "9"), ("ok", "0"), ("text", "Площадь занята")]), t("rp.gov.declined").to_owned(), Page::Papers)));
        assert_eq!(typed_order(&Field::GunNo("6".into()), &mut m.gov, "две судимости"), Ok(Typed::Send("rp_doc_gun_decide", pairs(&[("id", "6"), ("ok", "0"), ("text", "Две судимости")]), t("rp.gov.declined").to_owned(), Page::Papers)));
        assert_eq!((home(&Field::Gun), home(&Field::WarrantNo("2".into())), home(&Field::Text), home(&Field::BonusTo), home(&Field::Say("7".into()))), (Page::Papers, Page::Court, Page::CourtForm, Page::CityRule, Page::CourtCase));
    }

    #[test]
    fn the_states_pages_paint_and_go_back_where_they_came_from() {
        let _g = crate::settings::test_globals();
        let mut rp = Rp { passport: "123456".into(), first_name: "Иван".into(), last_name: "Петров".into(), ..Rp::default() };
        with_state(&mut rp);
        for (k, v) in [("city_staff", "1"), ("council", "1"), ("office", "deputy"), ("office_title", "Заместитель мэра"), ("tax_income_min", "0"), ("tax_income_max", "15"), ("bonus_max", "5000"), ("spend_left", "12500"), ("court_role", "judge"), ("court_police", "1"), ("court_can_appeal", "1"), ("doc_here", "1"), ("budget", "1"), ("budget_in_day", "300"), ("budget_out_day", "0")] {
            set(&mut rp, k, v);
        }
        with_case(&mut rp, "hearing", "judge");
        rp.gov_sections.push(("rp_budget_line".into(), kv(&[("at", "1797249600"), ("kind", "fines"), ("title", "Штрафы"), ("delta", "300"), ("text", "Парковка"), ("by", "Иван Патруль")])));
        rp.gov_sections.push(("rp_warrant_request".into(), kv(&[("id", "2"), ("by", "Иван Патруль"), ("passport", "222222"), ("name", "Олег Вор"), ("property", "h12"), ("reason", "Склад краденого"), ("state", "asked"), ("mine", "0")])));
        rp.gov_sections.push(("rp_gun_request".into(), kv(&[("id", "6"), ("name", "Олег Вор"), ("passport", "222222"), ("text", "Для самообороны"), ("age", "34"), ("cases", "2")])));
        let l = Lobby { state: "connected".into(), rp: Some(rp), ..Lobby::default() };
        let a = Account { accounts: "required".into(), ..Account::default() };
        let mut s = state();
        s.menu.look.player = Menu { open: true, ..Menu::default() };
        let main = super::super::rows(&s.menu.look.player, &l, &a);
        for page in [Page::City, Page::Court, Page::Papers] {
            assert!(main.iter().any(|r| r.kind == Kind::Go(page)), "the RP group has {page:?}");
        }
        s.menu.look.player.gov = Draft { case: "7".into(), law: "theft".into(), verdict: "guilty".into(), ..Draft::default() };
        for form in [Form::Claim, Form::Charge, Form::Warrant] {
            s.menu.look.player.gov.form = form;
            for page in [Page::City, Page::CityBudget, Page::CityLaws, Page::CityLaw, Page::CityRule, Page::Court, Page::CourtCase, Page::CourtVerdict, Page::CourtForm, Page::Papers] {
                go(&mut s.menu.look.player, page);
                let v = PView { text: 1.0, ..view(&s, &l, &a) };
                assert!(!v.rows.is_empty() && !v.rows.iter().any(|r| r.label == t("rp.list.loading")), "{page:?}");
                assert!(paint_with_hits(&v, 1920, 1080).is_some(), "{page:?}");
                assert!(!super::super::title(page).is_empty() && !super::super::title(page).starts_with("rp."));
                // Every text of the page is there in the player's language (a key missing is shown as itself).
                for r in &v.rows {
                    for text in [Some(&r.label), Some(&r.value), Some(&r.sub), r.head.as_ref(), r.reason.as_ref()].into_iter().flatten() {
                        assert!(!text.contains("rp.gov.") && !text.contains("rp.refused."), "{page:?}: {text}");
                    }
                }
            }
        }
        // Back: each page to the one it was opened from.
        for (page, to) in [(Page::CityBudget, Page::City), (Page::CityLaws, Page::City), (Page::CityLaw, Page::CityLaws), (Page::CityRule, Page::City), (Page::CourtCase, Page::Court), (Page::CourtVerdict, Page::CourtCase), (Page::CourtForm, Page::Court), (Page::City, Page::Main), (Page::Court, Page::Main), (Page::Papers, Page::Main)] {
            go(&mut s.menu.look.player, page);
            super::super::back(&mut s);
            assert_eq!(s.menu.look.player.page, to, "{page:?}");
        }
        // An article opened as the law has it; a number pressed is kept.
        s.menu.look.player.gov.set(Num::LawTerm, Some(15));
        choose(&mut s, Do::Law("murder".into()));
        assert_eq!((s.menu.look.player.page, s.menu.look.player.gov.law.as_str(), s.menu.look.player.gov.num(Num::LawTerm)), (Page::CityLaw, "murder", None));
        choose(&mut s, Do::Set(Num::LawFine, 3250));
        assert_eq!(s.menu.look.player.gov.num(Num::LawFine), Some(3250));
        // The bill sent: back to the laws.
        choose(&mut s, Do::Send { cmd: "rp_law_propose", keys: pairs(&[("code", "murder"), ("term_min", "30"), ("fine", "3250")]), done: String::new() });
        assert_eq!(s.menu.look.player.page, Page::CityLaws);
        // A case opened, its decision begun afresh, a verdict and a licence ticked.
        choose(&mut s, Do::Case("7".into()));
        assert_eq!((s.menu.look.player.page, s.menu.look.player.gov.case.as_str()), (Page::CourtCase, "7"));
        s.menu.look.player.gov.set(Num::Term, Some(20));
        choose(&mut s, Do::Decide);
        assert_eq!((s.menu.look.player.page, s.menu.look.player.gov.verdict.as_str(), s.menu.look.player.gov.num(Num::Term)), (Page::CourtVerdict, "", None));
        choose(&mut s, Do::Verdict("guilty".into()));
        choose(&mut s, Do::Revoke("weapon".into()));
        choose(&mut s, Do::Revoke("car".into()));
        choose(&mut s, Do::Revoke("weapon".into()));
        assert_eq!((s.menu.look.player.gov.verdict.as_str(), s.menu.look.player.gov.revoke.clone()), ("guilty", vec!["car".to_owned()]));
        // The reasons are typed on the writing page, which says what for, and Esc goes back.
        let keys = pairs(&[("id", "7"), ("verdict", "guilty"), ("term_min", "10"), ("fine", "800")]);
        let f = Field::Verdict { case: "7".into(), keys };
        super::super::choose(&mut s, write(f.clone()), &a);
        assert_eq!((s.menu.look.player.page, s.menu.look.player.write.clone()), (Page::Write, Some(Write::Gov(f.clone()))));
        assert_eq!(super::super::rows(&s.menu.look.player, &l, &a)[0].label, write_what(&f, l.rp.as_ref().unwrap()));
        let v = PView { text: 1.0, ..view(&s, &l, &a) };
        assert!(paint_with_hits(&v, 1920, 1080).is_some());
        super::super::back(&mut s);
        assert_eq!(s.menu.look.player.page, Page::CourtVerdict);
        // Records asked for: the defendant's passport is written in already.
        choose(&mut s, Do::Evidence { case: "7".into(), kind: "fines".into(), about: "222222".into() });
        assert_eq!((s.menu.look.player.page, s.menu.look.player.search.as_str()), (Page::Write, "222222"));
        assert_eq!(s.menu.look.player.write, Some(Write::Gov(Field::Evidence { case: "7".into(), kind: "fines".into() })));
        // Typed and wrong: said, the page stays; typed and kept: back on the form.
        choose(&mut s, Do::Form(Form::Charge));
        assert_eq!((s.menu.look.player.page, s.menu.look.player.gov.form, s.menu.look.player.gov.case.as_str()), (Page::CourtForm, Form::Charge, "7"));
        super::super::choose(&mut s, write(Field::Passport), &a);
        s.menu.look.player.search = "12".into();
        super::super::choose(&mut s, Kind::WriteSend, &a);
        assert_eq!((s.menu.look.player.page, s.menu.note.clone()), (Page::Write, Some(t("rp.gov.bad_passport").to_owned())));
        s.menu.look.player.search = "222222".into();
        super::super::choose(&mut s, Kind::WriteSend, &a);
        assert_eq!((s.menu.look.player.page, s.menu.look.player.gov.passport.as_str()), (Page::CourtForm, "222222"));
        choose(&mut s, Do::Charge("theft".into()));
        choose(&mut s, Do::Charge("murder".into()));
        choose(&mut s, Do::Charge("theft".into()));
        assert_eq!(s.menu.look.player.gov.charges, vec!["murder".to_owned()]);
        // The form sent: emptied, back to the court.
        choose(&mut s, Do::Send { cmd: "rp_court_file", keys: Vec::new(), done: String::new() });
        assert_eq!((s.menu.look.player.page, s.menu.look.player.gov.passport.as_str(), s.menu.look.player.gov.charges.len()), (Page::Court, "", 0));
        // Every text of these pages is there in the player's language.
        for f in [Field::Appoint("judge".into()), Field::BonusTo, Field::Bonus { passport: "100002".into(), amount: 500 }, Field::Spend { kind: "repair".into(), amount: 500 }, Field::Say("7".into()), Field::Evidence { case: "7".into(), kind: "text".into() }, Field::Evidence { case: "7".into(), kind: "arrest".into() }, Field::Evidence { case: "7".into(), kind: "bank".into() }, Field::Passport, Field::Property, Field::Text, Field::WarrantNo("2".into()), Field::Business("shop".into(), "Магазин".into()), Field::Permit("event".into(), "Мероприятие".into()), Field::Gun] {
            let what = write_what(&f, l.rp.as_ref().unwrap());
            assert!(!what.is_empty() && !what.starts_with("rp."), "{f:?}: {what}");
        }
    }
}
