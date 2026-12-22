//! LinkoArts: «Криминал», the criminal world of an RP server on Home (the contract
//! «РП-криминал-договор-15.12.md»). The server sends it as parts of `rp_panel` (`crime`, `gang`,
//! `turfs`, `market`, `heist`; to the police on duty also `crimes`, `incident`, `frisk`), the online
//! mod writes them into `[rp]` and its sections as they are, and this page reads them by name
//! ([`RpCrime`]): no struct a section here.
//!
//! * The first page: what is under way (a bank, a till, a cargo), the stars and why, the dirty
//!   money, the mask, the bag (a thing dropped: `rp_item_drop`), the alarms of one's homes
//!   (`rp_alarm_buy`).
//! * «Банда»: an invitation and a new gang typed (`rp_gang_create`), or the gang: the fund (cash
//!   in, and out for a lead), the members (a lead: the rank, the gang handed over, a member put
//!   out, one who stands near invited), the stash of the base, the bases for sale, the log,
//!   leaving or disbanding.
//! * «Территории»: one's war, then who holds what; a lead declares a war (`rp_war_declare`).
//! * «Чёрный рынок»: what the dealer sells and buys once the player was at the dealer's, the
//!   laundering; before that, the paid tip where the dealer is.
//! * «Ограбление банка»: the stage, the alarm, the hostages, the talks (`rp_heist_talk`).
//! * «Происшествия», for the police on duty: the incidents, one opened (`rp_incident`), the
//!   wanted by evidence, the last frisk.
//!
//! What spends money or cannot be undone is pressed twice. A refusal is said in the server's own
//! words (`[rp] answer_text`).

use super::super::super::menu::linkomods::RpCrime;
use super::*;

/// The pages of «Криминал».
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(in crate::settings) enum View {
    #[default]
    Home,
    Gang,
    Members,
    /// A member of the gang, by the passport's number.
    Member(u32),
    Invite,
    Stash,
    Bases,
    Log,
    Turfs,
    Market,
    Heist,
    Police,
    /// An incident, by its number.
    Incident(u32),
    Frisk,
}

impl View {
    pub(super) fn back(self) -> Page {
        Page::Crime(match self {
            View::Home => return Page::Main,
            View::Gang | View::Turfs | View::Market | View::Heist | View::Police => View::Home,
            View::Members | View::Invite | View::Stash | View::Bases | View::Log => View::Gang,
            View::Member(_) => View::Members,
            View::Incident(_) | View::Frisk => View::Police,
        })
    }

    /// The key of the page's title.
    pub(super) fn title(self) -> &'static str {
        match self {
            View::Home => "rp.crime",
            View::Gang | View::Members | View::Member(_) | View::Invite | View::Bases | View::Log => "rp.crime.gang",
            View::Stash => "rp.crime.stash",
            View::Turfs => "rp.crime.turfs",
            View::Market => "rp.crime.market",
            View::Heist => "rp.crime.heist",
            View::Police | View::Incident(_) => "rp.crime.police",
            View::Frisk => "rp.crime.frisk",
        }
    }

    /// What the server is asked for when the page is opened: its parts again (`crime`), the
    /// incidents, one incident.
    fn asks(self) -> Option<(&'static str, Vec<(&'static str, String)>)> {
        match self {
            View::Home => Some(("rp_crime", Vec::new())),
            View::Police => Some(("rp_crimes", Vec::new())),
            View::Incident(id) => Some(("rp_incident", vec![("id", id.to_string())])),
            _ => None,
        }
    }

    /// The page a place's menu opens (`[rp] open`). `crime_market`, `crime_stash` and the like
    /// name it. `crime` alone is what both the dealer and the gang's stash answer: the page of the
    /// nearer of the two places (the key was held in its circle), else the one whose part is there.
    pub(super) fn opened(open: &str, rp: &Rp) -> View {
        let c = &rp.crime;
        match open.strip_prefix("crime_").unwrap_or_default() {
            "market" => return View::Market,
            "stash" => return View::Stash,
            "gang" => return View::Gang,
            "turfs" => return View::Turfs,
            "heist" => return View::Heist,
            "police" => return View::Police,
            _ => {}
        }
        let (market, base) = (!c.key("market").is_empty(), !c.key("gang_base").is_empty());
        let of = |kind: &str| if kind == "black_market" { View::Market } else { View::Stash };
        let near = rp
            .places
            .iter()
            .filter(|p| (p.kind == "black_market" && market) || (p.kind == "gang_base" && base))
            .filter_map(|p| p.dist_m.map(|d| (d, of(&p.kind))))
            .min_by_key(|(d, _)| *d);
        match (near, market, base) {
            (Some((_, v)), _, _) => v,
            (None, true, false) => View::Market,
            (None, false, true) => View::Stash,
            _ => View::Home,
        }
    }
}

/// A page of «Криминал» was opened: the server is asked for what it shows. No answer is waited
/// for (the parts come into the status file), so one that cannot be written is not said either.
pub(super) fn entered(v: View) {
    if let Some((cmd, keys)) = v.asks() {
        let pairs: Vec<(&str, &str)> = keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
        let _ = linkomods::multi_command(cmd, &pairs);
    }
}

/// What a row pressed once says, for the orders pressed twice that pay nothing.
pub(super) fn confirm(cmd: &str) -> &'static str {
    match cmd {
        "rp_gang_kick" => "rp.confirm_kick",
        "rp_gang_rank" => "rp.crime.confirm.handover",
        "rp_gang_leave" => "rp.crime.confirm.leave",
        "rp_gang_disband" => "rp.crime.confirm.disband",
        "rp_war_declare" => "rp.crime.confirm.war",
        "rp_heist_surrender" => "rp.crime.confirm.surrender",
        "rp_wanted_clear" => "rp.crime.confirm.clear",
        _ => "rp.confirm",
    }
}

/// What is typed for «Криминал» (on [`Page::Write`]).
#[derive(Debug, Clone, PartialEq)]
pub(super) enum Ask {
    /// A new gang's name and tag; `kind`: gang, mafia; what it costs.
    Create { kind: &'static str, price: i64 },
    /// Cash into the gang's fund, and out of it.
    Deposit,
    Withdraw,
    /// How many of a thing: `num` is the price of one for [`Count::Buy`], else how many there are.
    Count { what: Count, item: String, title: String, num: i64 },
    /// A line of the talks at a bank.
    Talk,
}

/// What is done with so many of a thing: bought at the market, taken from the stash, put into
/// it, dropped.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(super) enum Count {
    Buy,
    Take,
    Put,
    Drop,
}

type Order = (&'static str, Vec<(&'static str, String)>, String);

/// A row of a section: its keys.
type Line = [(String, String)];

/// A whole number above zero, as typed (spaces between the digits are let be).
fn count(text: &str) -> Result<i64, String> {
    let digits: String = text.chars().filter(|c| !c.is_whitespace()).collect();
    let n = if digits.bytes().all(|b| b.is_ascii_digit()) { digits.parse::<i64>().unwrap_or(0) } else { 0 };
    if n > 0 { Ok(n) } else { Err(t("rp.write.crime.bad_number").to_owned()) }
}

impl Ask {
    /// The page the typing was opened from, and goes back to.
    pub(super) fn home(&self) -> Page {
        Page::Crime(match self {
            Ask::Create { .. } | Ask::Deposit | Ask::Withdraw => View::Gang,
            Ask::Count { what: Count::Buy, .. } => View::Market,
            Ask::Count { what: Count::Take | Count::Put, .. } => View::Stash,
            Ask::Count { what: Count::Drop, .. } => View::Home,
            Ask::Talk => View::Heist,
        })
    }

    pub(super) fn prompt(&self) -> String {
        match self {
            Ask::Create { kind, price } => tf(if *kind == "mafia" { "rp.write.crime.mafia" } else { "rp.write.crime.gang" }, &[&grouped(*price)]),
            Ask::Deposit => t("rp.write.crime.deposit").to_owned(),
            Ask::Withdraw => t("rp.write.crime.withdraw").to_owned(),
            Ask::Count { what, title, num, .. } => {
                let key = match what {
                    Count::Buy => "rp.write.crime.buy",
                    Count::Take => "rp.write.crime.take",
                    Count::Put => "rp.write.crime.put",
                    Count::Drop => "rp.write.crime.drop",
                };
                tf(key, &[title, &grouped(*num)])
            }
            Ask::Talk => t("rp.write.crime.talk").to_owned(),
        }
    }

    /// The order the typed `text` makes, and what to say when it is done.
    pub(super) fn order(&self, text: String) -> Result<Order, String> {
        Ok(match self {
            Ask::Create { kind, .. } => {
                // «Vagos, VGS»; without a comma the last word is the tag.
                let (name, tag) = text.rsplit_once(',').or_else(|| text.rsplit_once(' ')).unwrap_or((text.as_str(), ""));
                let (name, tag) = (name.trim(), tag.trim().to_uppercase());
                if name.is_empty() || tag.is_empty() {
                    return Err(t("rp.write.crime.bad_gang").to_owned());
                }
                ("rp_gang_create", vec![("name", name.to_owned()), ("tag", tag), ("kind", (*kind).to_owned())], tf("rp.crime.gang.created", &[&name]))
            }
            Ask::Deposit => {
                let n = count(&text)?;
                ("rp_gang_deposit", vec![("amount", n.to_string())], tf("rp.crime.gang.deposited", &[&grouped(n)]))
            }
            Ask::Withdraw => {
                let n = count(&text)?;
                ("rp_gang_withdraw", vec![("amount", n.to_string())], tf("rp.crime.gang.withdrawn", &[&grouped(n)]))
            }
            Ask::Count { what, item, title, num } => {
                let n = count(&text)?;
                if *what != Count::Buy && n > *num {
                    return Err(tf("rp.write.crime.too_many", &[&grouped(*num)]));
                }
                let (cmd, done) = match what {
                    Count::Buy => ("rp_market_buy", "rp.crime.market.bought"),
                    Count::Take => ("rp_gang_stash_take", "rp.crime.stash.taken"),
                    Count::Put => ("rp_gang_stash_put", "rp.crime.stash.put_done"),
                    Count::Drop => ("rp_item_drop", "rp.crime.bag.dropped"),
                };
                (cmd, vec![("item", item.clone()), ("n", n.to_string())], tf(done, &[title, &grouped(n)]))
            }
            Ask::Talk => ("rp_heist_talk", vec![("text", text)], t("rp.crime.heist.said").to_owned()),
        })
    }
}

fn val<'a>(row: &'a Line, key: &str) -> &'a str {
    row.iter().find(|(k, _)| k == key).map_or("", |(_, v)| v.as_str())
}

fn int(row: &Line, key: &str) -> i64 {
    val(row, key).parse().unwrap_or(0)
}

/// A yes of a row: the mod writes a boolean as `1`.
fn yes(row: &Line, key: &str) -> bool {
    matches!(val(row, key), "1" | "true")
}

fn info(label: impl Into<String>, value: impl Into<String>) -> Row {
    row(label, value, Kind::Info)
}

fn nothing(key: &str) -> Row {
    Row { dim: true, ..info(t(key), "") }
}

fn ask(a: Ask) -> Kind {
    Kind::WriteTo(Write::Crime(a))
}

fn view(v: View) -> Kind {
    Kind::Go(Page::Crime(v))
}

fn seconds(text: &str) -> Option<String> {
    text.parse::<i64>().ok().map(left_text)
}

fn money(n: i64) -> String {
    format!("$ {}", grouped(n))
}

fn stars(n: i64) -> String {
    "★".repeat(usize::try_from(n.clamp(0, 5)).unwrap_or(0))
}

fn who(name: &str, passport: &str) -> String {
    if passport.is_empty() { name.to_owned() } else { format!("{name} · {}", super::super::rp::passport_text(passport)) }
}

/// How far the row's place is («120 м»), where the mod knows.
fn far(row: &Line) -> Option<String> {
    val(row, "dist_m").parse::<i64>().ok().map(|d| tf("rp.give.dist", &[&d]))
}

/// The parts that are not empty, with a dot between.
fn joined(parts: &[String]) -> String {
    parts.iter().filter(|p| !p.is_empty()).map(String::as_str).collect::<Vec<_>>().join(" · ")
}

/// How many of a thing a row has: «× 3», the dirty money in dollars.
fn amount(i: &Line) -> String {
    let n = int(i, "n");
    if val(i, "id") == "dirty" || val(i, "group") == "money" { money(n) } else { tf("rp.crime.times", &[&grouped(n)]) }
}

fn count_of(what: Count, i: &Line) -> Kind {
    ask(Ask::Count { what, item: val(i, "id").to_owned(), title: val(i, "title").to_owned(), num: int(i, "n") })
}

/// What the bag holds.
fn bag(c: &RpCrime) -> impl Iterator<Item = &Line> {
    c.section("rp_crime_item").filter(|i| int(i, "n") > 0)
}

fn gang_name(c: &RpCrime) -> String {
    let tag = c.key("gang_tag");
    if tag.is_empty() { c.key("gang").to_owned() } else { format!("{} [{tag}]", c.key("gang")) }
}

/// A war's stage and how long it lasts yet: «бой · 4 мин 30 с».
fn war_text(state: &str, left_s: &str) -> String {
    let stage = t(if state == "fight" { "rp.crime.turf.fight" } else { "rp.crime.turf.prep" });
    joined(&[stage.to_owned(), seconds(left_s).unwrap_or_default()])
}

/// An incident's state in words (`open`: the scene is fresh and its evidence not collected).
fn state_text(state: &str) -> String {
    if matches!(state, "open" | "collected" | "closed" | "stale") { t(&format!("rp.crime.incident.state.{state}")).to_owned() } else { state.to_owned() }
}

/// Whether the server sends this player what the police on duty see.
fn on_duty(c: &RpCrime) -> bool {
    c.flag("crimes")
        || c.section("rp_incident").next().is_some()
        || c.section("rp_crime_wanted").next().is_some()
        || !c.key("incident").is_empty()
        || !c.key("frisk_name").is_empty()
}

fn surrender() -> Row {
    let give_up = act("rp_heist_surrender", Vec::new(), true, t("rp.crime.heist.surrendered").to_owned());
    Row { icon: "logout", sub: t("rp.crime.heist.surrender.sub").to_owned(), ..row(t("rp.crime.heist.surrender"), "", give_up) }
}

/// Home's row, on a server that has the criminal world: what needs the player first (a bank, a
/// war, what one is busy with, the stars, an invitation), else the gang.
pub(super) fn main_row(rp: &Rp) -> Option<Row> {
    let c = &rp.crime;
    if !c.flag("crime") {
        return None;
    }
    let n = c.num("crime_stars").unwrap_or(0);
    let (value, tone) = if !c.key("heist").is_empty() {
        (c.key("heist_stage_title").to_owned(), Some(BAD))
    } else if c.flag("war") {
        (war_text(c.key("war_state"), c.key("war_left_s")), Some(BAD))
    } else if !c.key("crime_busy_title").is_empty() {
        (c.key("crime_busy_title").to_owned(), Some(ACCENT_FG))
    } else if n > 0 {
        (stars(n), Some(BAD))
    } else if !c.key("gang_invite").is_empty() {
        (t("rp.crime.gang.invited").to_owned(), Some(ACCENT_FG))
    } else {
        (gang_name(c), None)
    };
    Some(Row { icon: "gem", sub: t("rp.crime.sub").to_owned(), value_tone: tone, ..row(t("rp.crime"), value, view(View::Home)) })
}

pub(super) fn rows(v: View, rp: &Rp) -> Vec<Row> {
    let c = &rp.crime;
    if !c.flag("crime") {
        return vec![nothing("rp.crime.off")];
    }
    match v {
        View::Home => home(c),
        View::Gang => gang(c),
        View::Members => members(c),
        View::Member(passport) => member(c, passport),
        View::Invite => invite(rp),
        View::Stash => stash(c),
        View::Bases => bases(c),
        View::Log => journal(c),
        View::Turfs => turfs(c),
        View::Market => market(c),
        View::Heist => heist(c),
        View::Police => incidents(rp),
        View::Incident(id) => incident(c, id),
        View::Frisk => frisk(rp),
    }
}

fn home(c: &RpCrime) -> Vec<Row> {
    let mut out = Vec::new();
    // What is under way first: a bank, a till or a batch, a cargo.
    let (heist, busy) = (c.key("heist"), c.key("crime_busy"));
    if !heist.is_empty() {
        let left = seconds(c.key("heist_left_s")).unwrap_or_default();
        out.push(Row { icon: "alert", sub: c.key("heist_stage_title").to_owned(), value_tone: Some(BAD), ..row(tf("rp.crime.heist.at", &[&heist]), left, view(View::Heist)) });
    }
    if !busy.is_empty() && (busy != "heist" || heist.is_empty()) {
        let left = seconds(c.key("crime_busy_left_s")).unwrap_or_default();
        out.push(Row { icon: "clock", value_tone: Some(ACCENT_FG), ..info(c.key("crime_busy_title"), left) });
    }
    if matches!(busy, "store" | "jewelry") {
        out.push(surrender());
    }
    if !c.key("run_to").is_empty() {
        out.push(Row { icon: "pin", ..info(tf("rp.crime.run", &[&c.key("run_to")]), seconds(c.key("run_left_s")).unwrap_or_default()) });
    }
    // The stars, the dirty money, the mask.
    let n = c.num("crime_stars").unwrap_or(0);
    let wanted = if n > 0 { joined(&[stars(n), seconds(c.key("crime_wanted_left_s")).unwrap_or_default()]) } else { t("rp.crime.wanted.none").to_owned() };
    out.push(Row {
        icon: "alert",
        rule_above: !out.is_empty(),
        sub: if n > 0 { c.key("crime_wanted_reason").to_owned() } else { String::new() },
        value_tone: (n > 0).then_some(BAD),
        ..info(t("rp.crime.wanted"), wanted)
    });
    let pct = c.key("launder_pct");
    let sub = if pct.is_empty() { String::new() } else { tf("rp.crime.dirty.sub", &[&pct]) };
    out.push(Row { icon: "wallet", sub, ..info(t("rp.crime.dirty"), money(c.num("dirty").unwrap_or(0))) });
    let masked = c.flag("mask");
    if masked || bag(c).any(|i| val(i, "id") == "mask") {
        let turn = act("rp_mask", vec![("on", u8::from(!masked).to_string())], false, t(if masked { "rp.crime.mask.off" } else { "rp.crime.mask.on" }).to_owned());
        out.push(Row { icon: "user", toggle: Some(masked), sub: t("rp.crime.mask.sub").to_owned(), ..row(t("rp.crime.mask"), "", turn) });
    }
    // The other pages.
    let mut head = Some(t("rp.crime.parts").to_owned());
    if c.has("gang") {
        let (value, tone) = if !c.key("gang").is_empty() {
            (gang_name(c), None)
        } else if !c.key("gang_invite").is_empty() {
            (t("rp.crime.gang.invited").to_owned(), Some(ACCENT_FG))
        } else {
            (String::new(), None)
        };
        out.push(Row { head: head.take(), icon: "users", sub: t("rp.crime.gang.sub").to_owned(), value_tone: tone, ..row(t("rp.crime.gang"), value, view(View::Gang)) });
    }
    let turfs = c.section("rp_turf").count();
    if turfs > 0 {
        let war = c.flag("war");
        let mine = c.section("rp_turf").filter(|x| yes(x, "mine")).count();
        let value = if war { war_text(c.key("war_state"), c.key("war_left_s")) } else { tf("rp.crime.turfs.count", &[&mine, &turfs]) };
        out.push(Row { head: head.take(), icon: "flag", sub: t("rp.crime.turfs.sub").to_owned(), value_tone: war.then_some(BAD), ..row(t("rp.crime.turfs"), value, view(View::Turfs)) });
    }
    out.push(Row { head: head.take(), icon: "gem", sub: t("rp.crime.market.sub").to_owned(), ..row(t("rp.crime.market"), c.key("market"), view(View::Market)) });
    if on_duty(c) {
        let open = c.section("rp_incident").filter(|i| val(i, "state") == "open").count();
        let value = if open > 0 { tf("rp.crime.police.open", &[&open]) } else { String::new() };
        out.push(Row { icon: "shield", sub: t("rp.crime.police.sub").to_owned(), value_tone: (open > 0).then_some(BAD), ..row(t("rp.crime.police"), value, view(View::Police)) });
    }
    // The bag: a thing pressed is dropped, so many of it.
    let mut head = Some(t("rp.crime.bag").to_owned());
    for i in bag(c) {
        let sub = if yes(i, "illegal") { t("rp.crime.bag.illegal").to_owned() } else { String::new() };
        out.push(Row { head: head.take(), sub, ..row(val(i, "title"), amount(i), count_of(Count::Drop, i)) });
    }
    out.push(match head.take() {
        Some(head) => Row { head: Some(head), ..nothing("rp.crime.bag.none") },
        None => nothing("rp.crime.bag.how"),
    });
    // The alarms of one's homes.
    let mut head = Some(t("rp.crime.alarm").to_owned());
    for h in c.section("rp_home_alarm") {
        let name = val(h, "name");
        let r = if yes(h, "alarm") {
            info(name, t("rp.crime.alarm.on"))
        } else {
            let buy = act("rp_alarm_buy", vec![("property", val(h, "property").to_owned())], true, tf("rp.crime.alarm.bought", &[&name]));
            Row { sub: t("rp.crime.alarm.sub").to_owned(), ..row(name, money(int(h, "price")), buy) }
        };
        out.push(Row { head: head.take(), icon: "door", ..r });
    }
    out
}

fn gang(c: &RpCrime) -> Vec<Row> {
    let mut out = Vec::new();
    if c.key("gang").is_empty() {
        // No gang: an invitation, and a gang of one's own.
        let invite = c.key("gang_invite");
        if invite.is_empty() {
            out.push(nothing("rp.crime.gang.none"));
        } else {
            out.push(Row { head: Some(t("rp.crime.gang.invite_head").to_owned()), icon: "users", value_tone: Some(ACCENT_FG), ..info(t("rp.crime.gang.invite_from"), invite) });
            out.push(Row { icon: "check", ..row(t("rp.crime.gang.accept"), "", act("rp_gang_accept", Vec::new(), false, tf("rp.crime.gang.accepted", &[&invite]))) });
            out.push(Row { icon: "x", ..row(t("rp.crime.gang.decline"), "", act("rp_gang_decline", Vec::new(), false, t("rp.crime.gang.declined").to_owned())) });
        }
        let mut head = Some(t("rp.crime.gang.new").to_owned());
        for (kind, label, price) in [("gang", "rp.crime.gang.create", "gang_price"), ("mafia", "rp.crime.gang.create_mafia", "mafia_price")] {
            if let Some(price) = c.num(price) {
                out.push(Row { head: head.take(), icon: "flag", ..row(t(label), money(price), ask(Ask::Create { kind, price })) });
            }
        }
        return out;
    }
    let lead = c.flag("gang_lead");
    let rank = c.num("gang_rank").unwrap_or(0);
    let has_base = !c.key("gang_base").is_empty();
    out.push(Row { head: Some(gang_name(c)), icon: "users", ..info(t("rp.crime.gang.kind"), c.key("gang_kind_title")) });
    out.push(info(t("rp.faction.my_rank"), joined(&[c.key("gang_rank_title").to_owned(), tf("rp.faction.rank", &[&rank])])));
    out.push(Row { icon: "wallet", ..info(t("rp.crime.gang.bank"), money(c.num("gang_bank").unwrap_or(0))) });
    let base = if has_base { c.key("gang_base_name") } else { t("rp.crime.gang.base.none") };
    out.push(Row { icon: "building", ..info(t("rp.crime.gang.base"), base) });
    out.push(Row { icon: "flag", ..info(t("rp.crime.turfs"), tf("rp.crime.gang.income", &[&c.key("gang_turfs"), &grouped(c.num("gang_income_hour").unwrap_or(0))])) });
    // The fund: cash in from anyone, out for a lead.
    out.push(Row { icon: "arrow", rule_above: true, ..row(t("rp.crime.gang.deposit"), "", ask(Ask::Deposit)) });
    if lead {
        out.push(Row { icon: "arrow", ..row(t("rp.crime.gang.withdraw"), "", ask(Ask::Withdraw)) });
    }
    let people = tf("rp.crime.gang.members_value", &[&c.key("gang_members"), &c.key("gang_online")]);
    out.push(Row { icon: "users", rule_above: true, ..row(t("rp.crime.gang.members"), people, view(View::Members)) });
    if has_base {
        let things = c.section("rp_gang_stash").filter(|i| int(i, "n") > 0).count();
        out.push(Row { icon: "building", ..row(t("rp.crime.stash"), things.to_string(), view(View::Stash)) });
    } else if c.section("rp_gang_base").next().is_some() {
        out.push(Row { icon: "building", ..row(t("rp.crime.base"), "", view(View::Bases)) });
    }
    out.push(Row { icon: "book", ..row(t("rp.crime.log"), "", view(View::Log)) });
    // The leader hands the gang over or disbands it; the others leave.
    out.push(if rank >= 5 {
        let disband = act("rp_gang_disband", Vec::new(), true, t("rp.crime.gang.disbanded").to_owned());
        Row { icon: "x", rule_above: true, sub: t("rp.crime.gang.disband.sub").to_owned(), ..row(t("rp.crime.gang.disband"), "", disband) }
    } else {
        Row { icon: "logout", rule_above: true, ..row(t("rp.crime.gang.leave"), "", act("rp_gang_leave", Vec::new(), true, t("rp.crime.gang.left").to_owned())) }
    });
    out
}

fn members(c: &RpCrime) -> Vec<Row> {
    let lead = c.flag("gang_lead");
    let mine = c.num("gang_rank").unwrap_or(0);
    let mut out = Vec::new();
    if lead {
        out.push(Row { icon: "users", ..row(t("rp.crime.gang.invite"), "", view(View::Invite)) });
    }
    let mut first = lead;
    for mb in c.section("rp_gang_member") {
        let online = if yes(mb, "online") { t("rp.crime.online").to_owned() } else { String::new() };
        // A lead opens a member below: the rank, the gang handed over, out of the gang.
        let kind = match val(mb, "passport").parse::<u32>() {
            Ok(passport) if lead && int(mb, "rank") < mine => view(View::Member(passport)),
            _ => Kind::Info,
        };
        out.push(Row { icon: "user", rule_above: std::mem::take(&mut first), ..row(val(mb, "name"), joined(&[val(mb, "rank_title").to_owned(), online]), kind) });
    }
    if out.is_empty() {
        out.push(nothing("rp.crime.gang.members.none"));
    }
    out
}

fn member(c: &RpCrime, passport: u32) -> Vec<Row> {
    let Some(mb) = c.section("rp_gang_member").find(|mb| val(mb, "passport").parse::<u32>().ok() == Some(passport)) else {
        return vec![nothing("rp.crime.gang.member_gone")];
    };
    let (name, number, rank) = (val(mb, "name"), val(mb, "passport"), int(mb, "rank"));
    let mine = c.num("gang_rank").unwrap_or(0);
    let mut out = vec![Row { head: Some(name.to_owned()), icon: "card", ..info(t("rp.apply.passport"), super::super::rp::passport_text(number)) }];
    out.push(info(t("rp.crime.gang.rank"), joined(&[val(mb, "rank_title").to_owned(), tf("rp.faction.rank", &[&rank])])));
    if !c.flag("gang_lead") || rank >= mine {
        return out;
    }
    let to = |r: i64| vec![("passport", number.to_owned()), ("rank", r.to_string())];
    // What the rank is called in this gang (`gang_rank_<n>`), where the server says it.
    let called = |r: i64| c.key(&format!("gang_rank_{r}")).to_owned();
    let mut rule = true;
    if rank + 1 < mine {
        out.push(Row { icon: "arrow", sub: called(rank + 1), rule_above: std::mem::take(&mut rule), ..row(tf("rp.faction.up", &[&(rank + 1)]), "", act("rp_gang_rank", to(rank + 1), false, tf("rp.faction.ranked", &[&name, &(rank + 1)]))) });
    }
    if rank > 1 {
        out.push(Row { icon: "arrow", sub: called(rank - 1), rule_above: std::mem::take(&mut rule), ..row(tf("rp.faction.down", &[&(rank - 1)]), "", act("rp_gang_rank", to(rank - 1), false, tf("rp.faction.ranked", &[&name, &(rank - 1)]))) });
    }
    if mine >= 5 {
        let hand = act("rp_gang_rank", to(5), true, tf("rp.crime.gang.handed", &[&name]));
        out.push(Row { icon: "flag", rule_above: std::mem::take(&mut rule), sub: t("rp.crime.gang.handover.sub").to_owned(), ..row(t("rp.crime.gang.handover"), "", hand) });
    }
    out.push(Row { icon: "x", rule_above: true, ..row(t("rp.crime.gang.kick"), "", act("rp_gang_kick", vec![("passport", number.to_owned())], true, tf("rp.crime.gang.kicked", &[&name]))) });
    out
}

/// How near the one invited must stand (the contract's 10 m).
const INVITE_NEAR: f32 = 10.0;

fn invite(rp: &Rp) -> Vec<Row> {
    let mut out: Vec<Row> = rp
        .near
        .iter()
        .map(|n| {
            let far = n.dist.is_some_and(|d| d > INVITE_NEAR);
            let dist = n.dist.map_or_else(String::new, |d| tf("rp.give.dist", &[&format!("{d:.0}")]));
            let kind = if far { Kind::Info } else { act("rp_gang_invite", vec![("uid", n.uid.clone())], false, tf("rp.faction.invited", &[&n.name])) };
            Row { icon: "user", dim: far, reason: far.then(|| t("rp.crime.gang.invite_far").to_owned()), ..row(n.name.clone(), dist, kind) }
        })
        .collect();
    if out.is_empty() {
        out.push(nothing("rp.crime.gang.nobody"));
    }
    out
}

fn stash(c: &RpCrime) -> Vec<Row> {
    if c.key("gang").is_empty() || c.key("gang_base").is_empty() {
        return vec![nothing("rp.crime.stash.no_base")];
    }
    let mut out = Vec::new();
    let mut head = Some(t("rp.crime.stash.in").to_owned());
    for i in c.section("rp_gang_stash").filter(|i| int(i, "n") > 0) {
        out.push(Row { head: head.take(), ..row(val(i, "title"), amount(i), count_of(Count::Take, i)) });
    }
    if let Some(head) = head {
        out.push(Row { head: Some(head), ..nothing("rp.crime.stash.none") });
    }
    let mut head = Some(t("rp.crime.stash.put").to_owned());
    for i in bag(c) {
        out.push(Row { head: head.take(), ..row(val(i, "title"), amount(i), count_of(Count::Put, i)) });
    }
    out.push(Row { dim: true, rule_above: true, ..info(t("rp.crime.stash.how"), "") });
    out
}

fn bases(c: &RpCrime) -> Vec<Row> {
    let leader = c.num("gang_rank").unwrap_or(0) >= 5;
    let mut out: Vec<Row> = c
        .section("rp_gang_base")
        .map(|b| {
            let (name, taken) = (val(b, "name"), yes(b, "taken"));
            let value = if taken { t("rp.crime.base.taken").to_owned() } else { money(int(b, "price")) };
            let kind = if taken || !leader { Kind::Info } else { act("rp_gang_base_buy", vec![("id", val(b, "id").to_owned())], true, tf("rp.crime.base.bought", &[&name])) };
            Row { icon: "building", dim: taken, sub: far(b).unwrap_or_default(), ..row(name, value, kind) }
        })
        .collect();
    if out.is_empty() {
        return vec![nothing("rp.crime.base.none")];
    }
    out.push(Row { dim: true, rule_above: true, ..info(t("rp.crime.base.how"), "") });
    out
}

fn journal(c: &RpCrime) -> Vec<Row> {
    let mut out: Vec<Row> = c
        .section("rp_gang_log")
        .map(|l| {
            let at = val(l, "at");
            info(val(l, "text"), at.parse::<u64>().map_or_else(|_| at.to_owned(), when))
        })
        .collect();
    if out.is_empty() {
        out.push(nothing("rp.crime.log.none"));
    }
    out
}

fn turfs(c: &RpCrime) -> Vec<Row> {
    let lead = c.flag("gang_lead");
    let at_war = c.flag("war");
    let mut out = Vec::new();
    if at_war && !c.key("war_turf").is_empty() {
        let side = t(if c.key("war_side") == "attack" { "rp.crime.war.attack" } else { "rp.crime.war.defend" });
        let score = tf("rp.crime.war.score", &[&c.key("war_score_a"), &c.key("war_score_d")]);
        out.push(Row {
            head: Some(t("rp.crime.war").to_owned()),
            icon: "alert",
            sub: joined(&[side.to_owned(), score]),
            value_tone: Some(BAD),
            ..info(c.key("war_turf"), war_text(c.key("war_state"), c.key("war_left_s")))
        });
    }
    if c.section("rp_turf").next().is_none() {
        out.push(nothing("rp.crime.turfs.none"));
        return out;
    }
    let mut head = Some(t("rp.crime.turfs").to_owned());
    for x in c.section("rp_turf") {
        let (name, state, mine, tag) = (val(x, "name"), val(x, "state"), yes(x, "mine"), val(x, "owner_tag"));
        let war = matches!(state, "prep" | "fight");
        let owner = if mine {
            t("rp.crime.turf.mine").to_owned()
        } else if tag.is_empty() {
            t("rp.crime.turf.free").to_owned()
        } else {
            format!("[{tag}]")
        };
        let rest = int(x, "rest_s");
        let mut sub = Vec::new();
        if war {
            sub.push(owner.clone());
            sub.push(tf("rp.crime.turf.war_by", &[&val(x, "war_by"), &val(x, "score_a"), &val(x, "score_d")]));
        }
        sub.extend(far(x));
        if int(x, "income") > 0 {
            sub.push(tf("rp.crime.turf.income", &[&grouped(int(x, "income"))]));
        }
        if rest > 0 && !war {
            sub.push(tf("rp.crime.turf.rest", &[&left_text(rest)]));
        }
        // A lead declares a war for a territory that is not the gang's, when neither is at war.
        let kind = if lead && !at_war && !mine && !war && rest == 0 {
            act("rp_war_declare", vec![("turf", val(x, "id").to_owned())], true, tf("rp.crime.war.declared", &[&name]))
        } else {
            Kind::Info
        };
        let value = if war { war_text(state, val(x, "war_left_s")) } else { owner };
        let tone = if war { Some(BAD) } else { mine.then_some(ACCENT_FG) };
        out.push(Row { head: head.take(), icon: "flag", sub: joined(&sub), value_tone: tone, ..row(name, value, kind) });
    }
    if lead && !at_war {
        let how = tf("rp.crime.war.how", &[&grouped(c.num("war_fee").unwrap_or(0)), &c.key("war_min")]);
        out.push(Row { dim: true, rule_above: true, ..info(how, "") });
    }
    out
}

fn market(c: &RpCrime) -> Vec<Row> {
    let name = c.key("market");
    if name.is_empty() {
        // Not at the dealer's yet: the tip, which the server takes its price for.
        let tip = act("rp_market_tip", Vec::new(), true, t("rp.crime.market.tipped").to_owned());
        // Its price, where the server says it (`market_tip_price`, in the first page's part).
        let price = c.num("market_tip_price").filter(|p| *p > 0).map(money).unwrap_or_default();
        return vec![nothing("rp.crime.market.closed"), Row { icon: "pin", sub: t("rp.crime.market.tip.sub").to_owned(), ..row(t("rp.crime.market.tip"), price, tip) }];
    }
    let mut out = vec![Row { head: Some(name.to_owned()), icon: "clock", ..info(t("rp.crime.market.moves"), seconds(c.key("market_moves_s")).unwrap_or_default()) }];
    let dirty = c.num("dirty").unwrap_or(0);
    let own = if c.flag("market_own") { t("rp.crime.market.own").to_owned() } else { String::new() };
    out.push(Row { icon: "wallet", sub: own, ..info(t("rp.crime.dirty"), money(dirty)) });
    if dirty > 0 {
        // The dealer's own rate (more on one's gang's territory), else the usual one.
        let pct = Some(c.key("market_launder_pct")).filter(|p| !p.is_empty()).unwrap_or_else(|| c.key("launder_pct"));
        let value = if pct.is_empty() { String::new() } else { format!("{pct} %") };
        out.push(Row { icon: "repeat", sub: t("rp.crime.launder.sub").to_owned(), ..row(t("rp.crime.launder"), value, act("rp_launder", Vec::new(), false, t("rp.crime.laundered").to_owned())) });
    }
    let mut head = Some(t("rp.crime.market.buy").to_owned());
    for i in c.section("rp_market_item").filter(|i| int(i, "price") > 0) {
        let (title, price, have, carry) = (val(i, "title"), int(i, "price"), int(i, "have"), int(i, "carry"));
        // `stock = -1`: the dealer has no end of it.
        let stock = val(i, "stock").parse::<i64>().unwrap_or(-1);
        let why = if stock == 0 {
            Some("rp.crime.market.out")
        } else if carry > 0 && have >= carry {
            Some("rp.crime.market.full")
        } else {
            None
        };
        let mut sub = Vec::new();
        if carry > 0 {
            sub.push(tf("rp.crime.market.have", &[&have, &carry]));
        }
        if stock > 0 {
            sub.push(tf("rp.crime.market.stock", &[&stock]));
        }
        let kind = if why.is_some() { Kind::Info } else { ask(Ask::Count { what: Count::Buy, item: val(i, "id").to_owned(), title: title.to_owned(), num: price }) };
        out.push(Row { head: head.take(), dim: why.is_some(), reason: why.map(|key| t(key).to_owned()), sub: joined(&sub), ..row(title, money(price), kind) });
    }
    let mut head = Some(t("rp.crime.market.sell").to_owned());
    for i in c.section("rp_market_item").filter(|i| int(i, "sells") > 0 && int(i, "have") > 0) {
        let (title, have) = (val(i, "title"), int(i, "have"));
        let sell = act("rp_market_sell", vec![("item", val(i, "id").to_owned()), ("n", have.to_string())], false, tf("rp.crime.market.sold", &[&title]));
        let value = tf("rp.crime.market.sell_value", &[&have, &grouped(int(i, "sells"))]);
        out.push(Row { head: head.take(), sub: t("rp.crime.market.sell.sub").to_owned(), ..row(title, value, sell) });
    }
    out
}

fn heist(c: &RpCrime) -> Vec<Row> {
    let name = c.key("heist");
    if name.is_empty() {
        return vec![nothing("rp.crime.heist.none")];
    }
    let crew = c.key("heist_side") == "crew";
    let alarm = c.flag("heist_alarm");
    let hostages = c.num("heist_hostages").unwrap_or(0);
    let yes_no = |on: bool| t(if on { "rp.crime.yes" } else { "rp.crime.no" });
    let mut out = vec![Row { head: Some(name.to_owned()), icon: "clock", ..info(c.key("heist_stage_title"), seconds(c.key("heist_left_s")).unwrap_or_default()) }];
    out.push(Row { icon: "alert", value_tone: alarm.then_some(BAD), ..info(t("rp.crime.heist.alarm"), yes_no(alarm)) });
    if alarm {
        out.push(info(t("rp.crime.heist.hostages"), hostages.to_string()));
        let storm = c.num("heist_storm_left_s").unwrap_or(0);
        let value = if storm > 0 { left_text(storm) } else { t("rp.crime.heist.storm_now").to_owned() };
        out.push(Row { value_tone: (storm <= 0).then_some(BAD), ..info(t("rp.crime.heist.storm"), value) });
    }
    out.push(Row { icon: "users", ..info(t("rp.crime.heist.crew"), c.key("heist_crew")) });
    if crew {
        out.push(Row { icon: "wallet", ..info(t("rp.crime.heist.loot"), money(c.num("heist_loot").unwrap_or(0))) });
        if c.num("heist_ticks_max").is_some_and(|m| m > 0) {
            out.push(info(t("rp.crime.heist.ticks"), format!("{} / {}", c.key("heist_ticks"), c.key("heist_ticks_max"))));
        }
    }
    // The talks: the crew and the police on duty near the bank, once the alarm rings.
    let mut head = Some(t("rp.crime.heist.talk").to_owned());
    for l in c.section("rp_heist_talk") {
        out.push(Row { head: head.take(), icon: "chat", sub: val(l, "text").to_owned(), ..info(val(l, "who"), "") });
    }
    if alarm {
        out.push(Row { head: head.take(), icon: "chat", ..row(t("rp.crime.heist.say"), "", ask(Ask::Talk)) });
    }
    if crew {
        if hostages > 0 {
            let release = act("rp_heist_release", Vec::new(), false, t("rp.crime.heist.released").to_owned());
            out.push(Row { icon: "door", rule_above: true, sub: t("rp.crime.heist.release.sub").to_owned(), ..row(t("rp.crime.heist.release"), "", release) });
        }
        out.push(Row { rule_above: hostages <= 0, ..surrender() });
    }
    out
}

fn incidents(rp: &Rp) -> Vec<Row> {
    let c = &rp.crime;
    if !on_duty(c) {
        return vec![nothing("rp.crime.police.off")];
    }
    let mut out = vec![Row { icon: "repeat", ..row(t("rp.crime.police.refresh"), "", act("rp_crimes", Vec::new(), false, t("rp.crime.police.asked").to_owned())) }];
    if !c.key("frisk_name").is_empty() {
        out.push(Row { icon: "search", ..row(tf("rp.crime.frisk.last", &[&c.key("frisk_name")]), "", view(View::Frisk)) });
    }
    let mut head = Some(t("rp.crime.police.list").to_owned());
    for i in c.section("rp_incident") {
        let state = val(i, "state");
        let people = tf("rp.crime.incident.people", &[&val(i, "suspects"), &val(i, "known")]);
        let ago = seconds(val(i, "ago_s")).map_or_else(String::new, |s| tf("rp.crime.ago", &[&s]));
        let sub = joined(&[val(i, "place").to_owned(), ago, people, far(i).unwrap_or_default()]);
        let value = joined(&[stars(int(i, "stars")), state_text(state)]);
        let kind = val(i, "id").parse::<u32>().map_or(Kind::Info, |id| view(View::Incident(id)));
        out.push(Row { head: head.take(), icon: "alert", sub, value_tone: (state == "open").then_some(BAD), ..row(val(i, "title"), value, kind) });
    }
    if let Some(head) = head {
        out.push(Row { head: Some(head), ..nothing("rp.crime.police.none") });
    }
    // Wanted by evidence: the notice is lifted by rank 4 and 5.
    let senior = rp.faction.rank >= 4;
    let mut head = Some(t("rp.crime.wanted.list").to_owned());
    let mut clears = Vec::new();
    for w in c.section("rp_crime_wanted") {
        let (name, passport) = (val(w, "name"), val(w, "passport"));
        let online = if yes(w, "online") { t("rp.crime.online").to_owned() } else { String::new() };
        let sub = joined(&[val(w, "reason").to_owned(), seconds(val(w, "left_s")).unwrap_or_default()]);
        out.push(Row { head: head.take(), icon: "user", sub, value_tone: Some(BAD), ..info(who(name, passport), joined(&[stars(int(w, "stars")), online])) });
        if senior && !passport.is_empty() {
            let clear = act("rp_wanted_clear", vec![("passport", passport.to_owned())], true, tf("rp.crime.wanted.cleared", &[&name]));
            clears.push(Row { icon: "x", rule_above: clears.is_empty(), ..row(tf("rp.crime.wanted.clear", &[&name]), "", clear) });
        }
    }
    out.extend(clears);
    out
}

fn incident(c: &RpCrime, id: u32) -> Vec<Row> {
    let open = act("rp_incident", vec![("id", id.to_string())], false, t("rp.crime.incident.asked").to_owned());
    if c.key("incident").parse::<u32>().ok() != Some(id) {
        // Asked for when the page opened: until it comes, the row asks again (and says why not).
        return vec![nothing("rp.list.loading"), Row { icon: "repeat", ..row(t("rp.crime.incident.again"), "", open) }];
    }
    let state = c.key("incident_state");
    let mut out = vec![Row { head: Some(c.key("incident_title").to_owned()), icon: "pin", ..info(t("rp.crime.incident.place"), c.key("incident_place")) }];
    if let Ok(at) = c.key("incident_at").parse::<u64>() {
        out.push(Row { icon: "clock", ..info(t("rp.crime.incident.at"), when(at)) });
    }
    out.push(Row { value_tone: Some(BAD), ..info(t("rp.crime.wanted"), stars(c.num("incident_stars").unwrap_or(0))) });
    out.push(info(t("rp.crime.incident.state"), state_text(state)));
    if let Some(left) = c.num("incident_scene_left_s").filter(|s| *s > 0 && state == "open") {
        out.push(Row { sub: t("rp.crime.incident.scene.sub").to_owned(), ..info(t("rp.crime.incident.scene"), left_text(left)) });
    }
    let mut head = Some(t("rp.crime.incident.evidence").to_owned());
    for e in c.section("rp_evidence") {
        let kind = val(e, "kind");
        let label = if matches!(kind, "camera" | "print" | "frisk" | "none") { t(&format!("rp.crime.evidence.{kind}")).to_owned() } else { kind.to_owned() };
        out.push(Row { head: head.take(), sub: val(e, "text").to_owned(), ..info(label, "") });
    }
    let mut head = Some(t("rp.crime.incident.suspects").to_owned());
    for s in c.section("rp_incident_suspect") {
        let booked = if yes(s, "booked") { t("rp.crime.incident.booked") } else { "" };
        out.push(Row { head: head.take(), icon: "user", dim: !yes(s, "known"), ..info(who(val(s, "name"), val(s, "passport")), booked) });
    }
    out.push(Row { icon: "repeat", rule_above: true, ..row(t("rp.crime.police.refresh"), "", open) });
    out
}

fn frisk(rp: &Rp) -> Vec<Row> {
    let c = &rp.crime;
    let name = c.key("frisk_name");
    if name.is_empty() {
        return vec![nothing("rp.crime.frisk.none")];
    }
    // A charge's code in words, where the server sent the charges to book on.
    let charge = |code: &str| rp.charge_kinds.iter().find(|k| k.code == code).map_or_else(|| code.to_owned(), |k| k.title.clone());
    let mut out = vec![Row { head: Some(name.to_owned()), icon: "card", ..info(t("rp.apply.passport"), super::super::rp::passport_text(c.key("frisk_passport"))) }];
    if c.flag("frisk_unmasked") {
        out.push(Row { dim: true, ..info(t("rp.crime.frisk.unmasked"), "") });
    }
    let mut head = Some(t("rp.crime.frisk.found").to_owned());
    for i in c.section("rp_frisk_item") {
        let sub = if val(i, "charge").is_empty() { String::new() } else { charge(val(i, "charge")) };
        out.push(Row { head: head.take(), sub, value_tone: Some(BAD), ..info(val(i, "title"), amount(i)) });
    }
    if let Some(head) = head {
        out.push(Row { head: Some(head), ..nothing("rp.crime.frisk.empty") });
    }
    let codes = c.key("frisk_charges");
    if !codes.is_empty() {
        let titles: Vec<String> = codes.split(',').map(|code| charge(code.trim())).collect();
        out.push(Row { rule_above: true, sub: titles.join(", "), ..info(t("rp.case.charges"), "") });
        if !c.key("frisk_uid").is_empty() {
            let book = act("rp_case_book", vec![("uid", c.key("frisk_uid").to_owned()), ("charges", codes.to_owned())], false, tf("rp.case.booked", &[&name]));
            out.push(Row { icon: "check", ..row(t("rp.case.book"), "", book) });
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::*;

    // Each test holds `test_globals`: the tests that switch the process's language hold it too,
    // so a text read here is in the language its row was made in.

    fn world(keys: &[(&str, &str)], rows: &[(&str, &[(&str, &str)])]) -> Rp {
        let own = |kv: &[(&str, &str)]| kv.iter().map(|(k, v)| (k.to_string(), v.to_string())).collect::<Vec<_>>();
        Rp { crime: RpCrime { keys: own(keys), rows: rows.iter().map(|(n, kv)| (n.to_string(), own(kv))).collect() }, ..Default::default() }
    }

    /// The orders of the rows: the command, its keys, whether it is pressed twice.
    fn acts(list: &[Row]) -> Vec<(&'static str, Vec<(&'static str, String)>, bool)> {
        list.iter().filter_map(|r| if let Kind::RpAct { cmd, keys, cost, .. } = &r.kind { Some((*cmd, keys.clone(), *cost)) } else { None }).collect()
    }

    fn asks(list: &[Row]) -> Vec<Ask> {
        list.iter().filter_map(|r| if let Kind::WriteTo(Write::Crime(a)) = &r.kind { Some(a.clone()) } else { None }).collect()
    }

    fn goes(list: &[Row]) -> Vec<View> {
        list.iter().filter_map(|r| if let Kind::Go(Page::Crime(v)) = &r.kind { Some(*v) } else { None }).collect()
    }

    fn keys(pairs: &[(&'static str, &str)]) -> Vec<(&'static str, String)> {
        pairs.iter().map(|(k, v)| (*k, v.to_string())).collect()
    }

    fn many(what: Count, item: &str, title: &str, num: i64) -> Ask {
        Ask::Count { what, item: item.into(), title: title.into(), num }
    }

    #[test]
    fn every_text_the_page_names_is_in_the_catalogue() {
        let _g = crate::settings::test_globals();
        // The keys written whole in this file; the ones put together are named below.
        let mut names: Vec<String> = include_str!("crime.rs")
            .split('"')
            .filter(|s| (*s == "rp.crime" || s.starts_with("rp.crime.") || s.starts_with("rp.write.crime.")) && !s.contains(['{', ' ']) && !s.ends_with('.'))
            .map(str::to_owned)
            .collect();
        for state in ["open", "collected", "closed", "stale"] {
            names.push(format!("rp.crime.incident.state.{state}"));
        }
        for kind in ["camera", "print", "frisk", "none"] {
            names.push(format!("rp.crime.evidence.{kind}"));
        }
        assert!(names.len() > 150, "{}", names.len());
        for name in names {
            assert_ne!(t(&name), name, "no text");
        }
    }

    #[test]
    fn home_has_the_row_on_a_server_with_the_part_and_says_what_is_under_way() {
        let _g = crate::settings::test_globals();
        assert_eq!(main_row(&Rp::default()), None);
        assert_eq!(rows(View::Home, &Rp::default()).len(), 1);
        let calm = world(&[("crime", "1"), ("gang", "Vagos"), ("gang_tag", "VGS")], &[]);
        assert_eq!(main_row(&calm).unwrap().value, "Vagos [VGS]");
        assert_eq!(main_row(&calm).unwrap().kind, view(View::Home));
        let wanted = world(&[("crime", "1"), ("crime_stars", "3"), ("gang", "Vagos"), ("gang_invite", "")], &[]);
        assert_eq!(main_row(&wanted).unwrap().value, "★★★");
        let robbing = world(&[("crime", "1"), ("crime_stars", "3"), ("crime_busy", "store"), ("crime_busy_title", "Магазин 24/7"), ("crime_busy_left_s", "60")], &[]);
        assert_eq!(main_row(&robbing).unwrap().value, "Магазин 24/7");
        // At a till: what one is busy with, and the way out of it, pressed twice.
        let list = rows(View::Home, &robbing);
        assert_eq!(list[0].label, "Магазин 24/7");
        assert_eq!(acts(&list), vec![("rp_heist_surrender", Vec::new(), true)]);
        // A bank: its page; the part of the bank is not said twice.
        let bank = world(&[("crime", "1"), ("heist", "Pacific Standard"), ("heist_stage_title", "Вскрытие ячеек"), ("crime_busy", "heist"), ("crime_busy_title", "Pacific Standard: Вскрытие ячеек")], &[]);
        let list = rows(View::Home, &bank);
        assert_eq!(goes(&list)[0], View::Heist);
        assert!(!list.iter().any(|r| r.label == "Pacific Standard: Вскрытие ячеек"));
        assert_eq!(main_row(&bank).unwrap().value, "Вскрытие ячеек");
    }

    #[test]
    fn the_first_page_has_the_stars_the_mask_the_bag_and_the_alarms() {
        let _g = crate::settings::test_globals();
        let rp = world(
            &[("crime", "1"), ("crime_stars", "2"), ("crime_wanted_reason", "Ограбление магазина"), ("crime_wanted_left_s", "300"), ("dirty", "2500"), ("launder_pct", "75"), ("mask", "0")],
            &[
                ("rp_crime_item", &[("id", "mask"), ("title", "Маска"), ("n", "1"), ("illegal", "0"), ("group", "wear")]),
                ("rp_crime_item", &[("id", "lockpick"), ("title", "Отмычка"), ("n", "2"), ("illegal", "1"), ("group", "tool")]),
                ("rp_crime_item", &[("id", "gloves"), ("title", "Перчатки"), ("n", "0")]),
                ("rp_home_alarm", &[("property", "bert_house"), ("name", "Дом на Пич-Палм"), ("alarm", "0"), ("price", "5000")]),
                ("rp_home_alarm", &[("property", "flat1"), ("name", "Квартира"), ("alarm", "1"), ("price", "5000")]),
            ],
        );
        let list = rows(View::Home, &rp);
        let star = list.iter().find(|r| r.label == t("rp.crime.wanted")).unwrap();
        assert!(star.value.starts_with("★★ ") && star.sub == "Ограбление магазина" && star.value_tone == Some(BAD));
        assert_eq!(list.iter().find(|r| r.label == t("rp.crime.dirty")).unwrap().value, format!("$ {}", grouped(2500)));
        // The mask is put on with the one in the bag; the alarm of a home without one is bought, pressed twice.
        assert_eq!(acts(&list), vec![("rp_mask", keys(&[("on", "1")]), false), ("rp_alarm_buy", keys(&[("property", "bert_house")]), true)]);
        assert_eq!(list.iter().find(|r| r.label == t("rp.crime.mask")).unwrap().toggle, Some(false));
        // What the bag holds is dropped, so many of it; nothing of what there is none of.
        let drop = many(Count::Drop, "lockpick", "Отмычка", 2);
        assert_eq!(asks(&list), vec![many(Count::Drop, "mask", "Маска", 1), drop.clone()]);
        assert_eq!(drop.order("2".into()).unwrap().0, "rp_item_drop");
        assert_eq!(drop.order("2".into()).unwrap().1, keys(&[("item", "lockpick"), ("n", "2")]));
        assert!(drop.order("3".into()).is_err(), "more than there is");
        assert_eq!(drop.home(), Page::Crime(View::Home));
        // No gang's part, no territories, not the police: the market's page only.
        assert_eq!(goes(&list), vec![View::Market]);
        // Worn: taken off, the mask in the bag or not. Neither: no row.
        let worn = rows(View::Home, &world(&[("crime", "1"), ("mask", "1")], &[]));
        assert_eq!(acts(&worn), vec![("rp_mask", keys(&[("on", "0")]), false)]);
        let bare = rows(View::Home, &world(&[("crime", "1"), ("mask", "0")], &[]));
        assert!(acts(&bare).is_empty() && bare.iter().any(|r| r.label == t("rp.crime.bag.none")));
    }

    #[test]
    fn without_a_gang_an_invitation_is_answered_and_a_gang_is_made() {
        let _g = crate::settings::test_globals();
        let rp = world(&[("crime", "1"), ("gang", ""), ("gang_invite", "Vagos [VGS]"), ("gang_price", "50000"), ("mafia_price", "150000")], &[]);
        let home = rows(View::Home, &rp);
        assert!(home.iter().any(|r| r.kind == view(View::Gang) && r.value == t("rp.crime.gang.invited")));
        let list = rows(View::Gang, &rp);
        assert_eq!(acts(&list), vec![("rp_gang_accept", Vec::new(), false), ("rp_gang_decline", Vec::new(), false)]);
        let gang = Ask::Create { kind: "gang", price: 50_000 };
        let mafia = Ask::Create { kind: "mafia", price: 150_000 };
        assert_eq!(asks(&list), vec![gang.clone(), mafia.clone()]);
        assert!(gang.prompt().contains(&grouped(50_000)) && mafia.prompt().contains(&grouped(150_000)));
        // The name, the tag in capitals, the kind.
        assert_eq!(gang.order("Vagos, vgs".into()).unwrap().0, "rp_gang_create");
        assert_eq!(gang.order("Vagos, vgs".into()).unwrap().1, keys(&[("name", "Vagos"), ("tag", "VGS"), ("kind", "gang")]));
        assert_eq!(mafia.order("Los santos families lsf".into()).unwrap().1, keys(&[("name", "Los santos families"), ("tag", "LSF"), ("kind", "mafia")]));
        assert!(gang.order("Vagos".into()).is_err() && gang.order("Vagos,".into()).is_err() && gang.order(", vgs".into()).is_err());
        assert_eq!(gang.home(), Page::Crime(View::Gang));
        // No invitation: one line, then the two to make.
        let alone = rows(View::Gang, &world(&[("crime", "1"), ("gang", ""), ("gang_invite", ""), ("gang_price", "50000"), ("mafia_price", "150000")], &[]));
        assert!(acts(&alone).is_empty() && alone[0].label == t("rp.crime.gang.none") && asks(&alone).len() == 2);
    }

    fn vagos(rank: &str, lead: &str, base: &str) -> Rp {
        world(
            &[
                ("crime", "1"),
                ("gang", "Vagos"),
                ("gang_tag", "VGS"),
                ("gang_rank", rank),
                ("gang_lead", lead),
                ("gang_bank", "120000"),
                ("gang_base", base),
                ("gang_base_name", "Склад в порту"),
                ("gang_members", "3"),
                ("gang_online", "2"),
            ],
            &[
                ("rp_gang_member", &[("passport", "111111"), ("name", "Иван Петров"), ("rank", "5"), ("rank_title", "Лидер"), ("online", "1")]),
                ("rp_gang_member", &[("passport", "222222"), ("name", "Анна Смирнова"), ("rank", "4"), ("rank_title", "Заместитель"), ("online", "1")]),
                ("rp_gang_member", &[("passport", "333333"), ("name", "Олег Орлов"), ("rank", "2"), ("rank_title", "Боец"), ("online", "0")]),
                ("rp_gang_stash", &[("id", "thermite"), ("title", "Термит"), ("n", "4")]),
                ("rp_gang_base", &[("id", "base_port"), ("name", "Склад в порту"), ("price", "100000"), ("taken", "0"), ("dist_m", "40")]),
                ("rp_gang_base", &[("id", "base_hill"), ("name", "Дом на холме"), ("price", "220000"), ("taken", "1")]),
                ("rp_crime_item", &[("id", "goods"), ("title", "Товар"), ("n", "6"), ("illegal", "1"), ("group", "goods")]),
                ("rp_gang_log", &[("at", "1797350400"), ("text", "Анна Смирнова внесла $ 5 000")]),
            ],
        )
    }

    #[test]
    fn the_fund_takes_cash_from_anyone_and_gives_it_to_a_lead() {
        let _g = crate::settings::test_globals();
        let soldier = rows(View::Gang, &vagos("2", "0", "base_port"));
        assert_eq!(asks(&soldier), vec![Ask::Deposit]);
        assert_eq!(acts(&soldier), vec![("rp_gang_leave", Vec::new(), true)]);
        assert_eq!(soldier[0].head.as_deref(), Some("Vagos [VGS]"));
        let deputy = rows(View::Gang, &vagos("4", "1", "base_port"));
        assert_eq!(asks(&deputy), vec![Ask::Deposit, Ask::Withdraw]);
        assert_eq!(acts(&deputy), vec![("rp_gang_leave", Vec::new(), true)]);
        // The leader cannot leave: the gang is handed over or disbanded.
        let leader = rows(View::Gang, &vagos("5", "1", "base_port"));
        assert_eq!(acts(&leader), vec![("rp_gang_disband", Vec::new(), true)]);
        // The amount typed, spaces and all; nothing but a number above zero.
        assert_eq!(Ask::Deposit.order("5 000".into()).unwrap().0, "rp_gang_deposit");
        assert_eq!(Ask::Deposit.order("5 000".into()).unwrap().1, keys(&[("amount", "5000")]));
        assert_eq!(Ask::Withdraw.order("300".into()).unwrap().0, "rp_gang_withdraw");
        assert_eq!(Ask::Withdraw.order("300".into()).unwrap().1, keys(&[("amount", "300")]));
        for bad in ["0", "-5", "5k", "+5", "99999999999999999999"] {
            assert!(Ask::Deposit.order(bad.into()).is_err(), "{bad}");
        }
        assert_eq!(Ask::Withdraw.home(), Page::Crime(View::Gang));
    }

    #[test]
    fn a_lead_ranks_puts_out_and_invites_and_the_leader_hands_the_gang_over() {
        let _g = crate::settings::test_globals();
        // A soldier reads the list; a lead opens those below.
        let soldier = vagos("2", "0", "base_port");
        assert!(goes(&rows(View::Members, &soldier)).is_empty());
        assert!(acts(&rows(View::Member(333_333), &soldier)).is_empty());
        let deputy = vagos("4", "1", "base_port");
        assert_eq!(goes(&rows(View::Members, &deputy)), vec![View::Invite, View::Member(333_333)]);
        let to = |rank: &str| keys(&[("passport", "333333"), ("rank", rank)]);
        assert_eq!(
            acts(&rows(View::Member(333_333), &deputy)),
            vec![("rp_gang_rank", to("3"), false), ("rp_gang_rank", to("1"), false), ("rp_gang_kick", keys(&[("passport", "333333")]), true)]
        );
        // The leader: the deputy has no rank to go up to but the leader's own, pressed twice.
        let leader = vagos("5", "1", "base_port");
        assert_eq!(goes(&rows(View::Members, &leader)), vec![View::Invite, View::Member(222_222), View::Member(333_333)]);
        let of = |rank: &str| keys(&[("passport", "222222"), ("rank", rank)]);
        assert_eq!(
            acts(&rows(View::Member(222_222), &leader)),
            vec![("rp_gang_rank", of("3"), false), ("rp_gang_rank", of("5"), true), ("rp_gang_kick", keys(&[("passport", "222222")]), true)]
        );
        // No one is ranked from their own page, nor one who left.
        assert!(acts(&rows(View::Member(111_111), &leader)).is_empty());
        assert_eq!(rows(View::Member(444_444), &leader).len(), 1);
        // The one invited stands near (the mod's list of who is near).
        let mut near = leader.clone();
        near.near = vec![
            linkomods::RpNear { uid: "u7".into(), name: "Пётр".into(), dist: Some(4.0), down: None },
            linkomods::RpNear { uid: "u8".into(), name: "Глеб".into(), dist: Some(25.0), down: None },
        ];
        let list = rows(View::Invite, &near);
        assert_eq!(acts(&list), vec![("rp_gang_invite", keys(&[("uid", "u7")]), false)]);
        assert!(list[1].dim && list[1].reason.is_some());
        assert_eq!(rows(View::Invite, &leader)[0].label, t("rp.crime.gang.nobody"));
        assert_eq!((confirm("rp_gang_kick"), confirm("rp_gang_rank"), confirm("rp_alarm_buy")), ("rp.confirm_kick", "rp.crime.confirm.handover", "rp.confirm"));
    }

    #[test]
    fn the_stash_is_the_base_s_and_a_base_is_the_leader_s_to_buy() {
        let _g = crate::settings::test_globals();
        // No base: no stash; the bases for sale, bought by the leader, pressed twice.
        let homeless = vagos("5", "1", "");
        assert_eq!(rows(View::Stash, &homeless).len(), 1);
        assert!(goes(&rows(View::Gang, &homeless)).contains(&View::Bases) && !goes(&rows(View::Gang, &homeless)).contains(&View::Stash));
        let list = rows(View::Bases, &homeless);
        assert_eq!(acts(&list), vec![("rp_gang_base_buy", keys(&[("id", "base_port")]), true)]);
        assert!(list[1].dim && list[1].value == t("rp.crime.base.taken"));
        assert!(acts(&rows(View::Bases, &vagos("4", "1", ""))).is_empty(), "a deputy reads the prices");
        // A base: what the stash holds is taken, what the bag holds is put in.
        let housed = vagos("2", "0", "base_port");
        assert!(goes(&rows(View::Gang, &housed)).contains(&View::Stash) && !goes(&rows(View::Gang, &housed)).contains(&View::Bases));
        let take = many(Count::Take, "thermite", "Термит", 4);
        let put = many(Count::Put, "goods", "Товар", 6);
        assert_eq!(asks(&rows(View::Stash, &housed)), vec![take.clone(), put.clone()]);
        assert_eq!(take.order("2".into()).unwrap().0, "rp_gang_stash_take");
        assert_eq!(take.order("2".into()).unwrap().1, keys(&[("item", "thermite"), ("n", "2")]));
        assert_eq!(put.order("6".into()).unwrap().0, "rp_gang_stash_put");
        assert_eq!(put.order("6".into()).unwrap().1, keys(&[("item", "goods"), ("n", "6")]));
        assert!(take.order("5".into()).is_err() && put.order("7".into()).is_err());
        assert_eq!((take.home(), put.home()), (Page::Crime(View::Stash), Page::Crime(View::Stash)));
        // The log's line with its time.
        let log = rows(View::Log, &housed);
        assert!(log.len() == 1 && log[0].label == "Анна Смирнова внесла $ 5 000" && !log[0].value.is_empty());
        assert_eq!(rows(View::Log, &world(&[("crime", "1"), ("gang", "Vagos")], &[])).len(), 1);
    }

    fn city(extra: &[(&'static str, &'static str)]) -> Rp {
        let mut keys = vec![("crime", "1"), ("gang", "Vagos"), ("war_fee", "5000"), ("war_min", "3")];
        keys.extend_from_slice(extra);
        world(
            &keys,
            &[
                ("rp_turf", &[("id", "grove"), ("name", "Гроув-стрит"), ("owner_tag", "VGS"), ("mine", "1"), ("state", "held"), ("rest_s", "0")]),
                ("rp_turf", &[("id", "docks"), ("name", "Доки"), ("owner_tag", "BAL"), ("mine", "0"), ("state", "held"), ("rest_s", "0"), ("dist_m", "350")]),
                ("rp_turf", &[("id", "hill"), ("name", "Вайнвуд"), ("owner_tag", ""), ("mine", "0"), ("state", "free"), ("rest_s", "0")]),
                ("rp_turf", &[("id", "beach"), ("name", "Пляж"), ("owner_tag", "BAL"), ("mine", "0"), ("state", "held"), ("rest_s", "7200")]),
                ("rp_turf", &[("id", "east"), ("name", "Восток"), ("owner_tag", "BAL"), ("mine", "0"), ("state", "fight"), ("war_by", "MAR"), ("war_left_s", "300"), ("score_a", "40"), ("score_d", "55")]),
            ],
        )
    }

    #[test]
    fn a_lead_declares_a_war_for_a_territory_that_may_be_fought_for() {
        let _g = crate::settings::test_globals();
        // Another gang's and no one's, rested; not one's own, not one resting, not one at war.
        let lead = rows(View::Turfs, &city(&[("gang_lead", "1"), ("war", "0")]));
        assert_eq!(acts(&lead), vec![("rp_war_declare", keys(&[("turf", "docks")]), true), ("rp_war_declare", keys(&[("turf", "hill")]), true)]);
        assert_eq!(confirm("rp_war_declare"), "rp.crime.confirm.war");
        let by_name = |list: &[Row], name: &str| list.iter().find(|r| r.label == name).cloned().unwrap();
        assert_eq!(by_name(&lead, "Гроув-стрит").value, t("rp.crime.turf.mine"));
        assert_eq!(by_name(&lead, "Доки").value, "[BAL]");
        assert!(by_name(&lead, "Доки").sub.contains("350"));
        assert_eq!(by_name(&lead, "Вайнвуд").value, t("rp.crime.turf.free"));
        let fought = by_name(&lead, "Восток");
        assert!(fought.value.starts_with(t("rp.crime.turf.fight")) && fought.sub.contains("MAR") && fought.sub.contains("40") && fought.sub.contains("55"));
        // What a war takes is said to the one who may declare it.
        assert!(lead.last().unwrap().label.contains(&grouped(5000)));
        // The others read; a gang at war declares no other, and its war is first.
        assert!(acts(&rows(View::Turfs, &city(&[("gang_lead", "0"), ("war", "0")]))).is_empty());
        let war = city(&[("gang_lead", "1"), ("war", "1"), ("war_turf", "Восток"), ("war_state", "fight"), ("war_left_s", "300"), ("war_side", "attack"), ("war_score_a", "40"), ("war_score_d", "55")]);
        let list = rows(View::Turfs, &war);
        assert!(acts(&list).is_empty());
        assert!(list[0].label == "Восток" && list[0].sub.starts_with(t("rp.crime.war.attack")) && list[0].head.as_deref() == Some(t("rp.crime.war")));
        assert_eq!(main_row(&war).unwrap().value_tone, Some(BAD));
        // Not in a gang: the part is empty, one line; the first page has no row for it.
        let none = world(&[("crime", "1")], &[]);
        assert_eq!(rows(View::Turfs, &none).len(), 1);
        assert!(!goes(&rows(View::Home, &none)).contains(&View::Turfs));
        assert!(goes(&rows(View::Home, &city(&[]))).contains(&View::Turfs));
    }

    #[test]
    fn the_market_sells_buys_and_launders_once_the_player_was_at_the_dealer_s() {
        let _g = crate::settings::test_globals();
        // Before that: where the dealer is, for the server's price, pressed twice.
        let closed = rows(View::Market, &world(&[("crime", "1")], &[]));
        assert_eq!(acts(&closed), vec![("rp_market_tip", Vec::new(), true)]);
        assert!(asks(&closed).is_empty());
        // The tip's price, where the server says it.
        assert_eq!(closed[1].value, "");
        let priced = rows(View::Market, &world(&[("crime", "1"), ("market_tip_price", "500")], &[]));
        assert_eq!(priced[1].value, format!("$ {}", grouped(500)));
        let rp = world(
            &[("crime", "1"), ("market", "Причал Эль-Бурро"), ("market_moves_s", "1200"), ("dirty", "4000"), ("launder_pct", "75")],
            &[
                ("rp_market_item", &[("id", "lockpick"), ("title", "Отмычка"), ("price", "400"), ("sells", "0"), ("have", "1"), ("carry", "5"), ("stock", "-1")]),
                ("rp_market_item", &[("id", "drill"), ("title", "Дрель"), ("price", "8000"), ("sells", "0"), ("have", "0"), ("carry", "1"), ("stock", "0")]),
                ("rp_market_item", &[("id", "mask"), ("title", "Маска"), ("price", "1200"), ("sells", "0"), ("have", "1"), ("carry", "1"), ("stock", "-1")]),
                ("rp_market_item", &[("id", "valuables"), ("title", "Ценности"), ("price", "0"), ("sells", "900"), ("have", "3"), ("carry", "20"), ("stock", "-1")]),
                ("rp_market_item", &[("id", "goods"), ("title", "Товар"), ("price", "0"), ("sells", "330"), ("have", "0"), ("carry", "30"), ("stock", "-1")]),
            ],
        );
        let list = rows(View::Market, &rp);
        assert_eq!(list[0].head.as_deref(), Some("Причал Эль-Бурро"));
        // All the dirty money laundered at once; what one has of what the dealer buys, sold.
        assert_eq!(acts(&list), vec![("rp_launder", Vec::new(), false), ("rp_market_sell", keys(&[("item", "valuables"), ("n", "3")]), false)]);
        // Bought so many: not what the dealer is out of, nor what one cannot carry more of.
        let buy = many(Count::Buy, "lockpick", "Отмычка", 400);
        assert_eq!(asks(&list), vec![buy.clone()]);
        let by_name = |name: &str| list.iter().find(|r| r.label == name).unwrap();
        assert_eq!(by_name("Дрель").reason.as_deref(), Some(t("rp.crime.market.out")));
        assert_eq!(by_name("Маска").reason.as_deref(), Some(t("rp.crime.market.full")));
        assert_eq!(by_name("Отмычка").value, format!("$ {}", grouped(400)));
        assert_eq!(buy.order("3".into()).unwrap().0, "rp_market_buy");
        assert_eq!(buy.order("3".into()).unwrap().1, keys(&[("item", "lockpick"), ("n", "3")]));
        assert_eq!(buy.order("500".into()).unwrap().1[1].1, "500", "the price is not how many there are");
        assert_eq!(buy.home(), Page::Crime(View::Market));
        // The dealer's own rate (one's gang's territory) is the one shown, else the usual one.
        let rate = |keys: &[(&str, &str)]| {
            let mut all = vec![("crime", "1"), ("market", "Причал"), ("dirty", "4000"), ("launder_pct", "75")];
            all.extend_from_slice(keys);
            rows(View::Market, &world(&all, &[])).iter().find(|r| r.label == t("rp.crime.launder")).unwrap().value.clone()
        };
        assert_eq!((rate(&[]), rate(&[("market_launder_pct", "85")])), ("75 %".to_owned(), "85 %".to_owned()));
        // Nothing dirty: nothing to launder.
        let clean = world(&[("crime", "1"), ("market", "Причал"), ("dirty", "0")], &[]);
        assert!(acts(&rows(View::Market, &clean)).is_empty());
    }

    #[test]
    fn a_bank_s_crew_talks_lets_a_hostage_go_and_surrenders() {
        let _g = crate::settings::test_globals();
        assert_eq!(rows(View::Heist, &world(&[("crime", "1"), ("heist", "")], &[])).len(), 1);
        let bank = |side: &'static str, alarm: &'static str, hostages: &'static str| {
            world(
                &[
                    ("crime", "1"),
                    ("heist", "Pacific Standard"),
                    ("heist_side", side),
                    ("heist_stage", "drill"),
                    ("heist_stage_title", "Вскрытие ячеек"),
                    ("heist_left_s", "90"),
                    ("heist_alarm", alarm),
                    ("heist_hostages", hostages),
                    ("heist_storm_left_s", "120"),
                    ("heist_crew", "4"),
                    ("heist_loot", "40000"),
                    ("heist_ticks", "2"),
                    ("heist_ticks_max", "8"),
                ],
                &[("rp_heist_talk", &[("who", "Полиция"), ("text", "Отпустите людей")])],
            )
        };
        let crew = rows(View::Heist, &bank("crew", "1", "3"));
        assert_eq!(crew[0].head.as_deref(), Some("Pacific Standard"));
        assert_eq!(asks(&crew), vec![Ask::Talk]);
        assert_eq!(acts(&crew), vec![("rp_heist_release", Vec::new(), false), ("rp_heist_surrender", Vec::new(), true)]);
        assert!(crew.iter().any(|r| r.label == "Полиция" && r.sub == "Отпустите людей"));
        assert!(crew.iter().any(|r| r.label == t("rp.crime.heist.loot") && r.value == format!("$ {}", grouped(40_000))));
        assert!(crew.iter().any(|r| r.label == t("rp.crime.heist.ticks") && r.value == "2 / 8"));
        assert_eq!(Ask::Talk.order("Нам нужен вертолёт".into()).unwrap(), ("rp_heist_talk", keys(&[("text", "Нам нужен вертолёт")]), t("rp.crime.heist.said").to_owned()));
        assert_eq!(Ask::Talk.home(), Page::Crime(View::Heist));
        // No hostage left: none to let go. No alarm yet: no one to talk to.
        assert_eq!(acts(&rows(View::Heist, &bank("crew", "1", "0"))), vec![("rp_heist_surrender", Vec::new(), true)]);
        let quiet = rows(View::Heist, &bank("crew", "0", "0"));
        assert!(asks(&quiet).is_empty() && !quiet.iter().any(|r| r.label == t("rp.crime.heist.hostages")));
        // The police on duty talk; the loot is the crew's to know.
        let police = rows(View::Heist, &bank("police", "1", "3"));
        assert!(acts(&police).is_empty() && asks(&police) == vec![Ask::Talk]);
        assert!(!police.iter().any(|r| r.label == t("rp.crime.heist.loot")));
    }

    #[test]
    fn the_police_on_duty_read_the_incidents_and_a_senior_lifts_a_notice() {
        let _g = crate::settings::test_globals();
        // Not on duty: no row on the first page, one line on the page.
        let thief = world(&[("crime", "1")], &[]);
        assert!(!goes(&rows(View::Home, &thief)).contains(&View::Police));
        assert_eq!(rows(View::Police, &thief).len(), 1);
        let mut officer = world(
            &[("crime", "1"), ("crimes", "1"), ("frisk_name", "Пётр Иванов"), ("frisk_passport", "123456"), ("frisk_uid", "u7"), ("frisk_charges", "smuggling,burglary"), ("frisk_unmasked", "1")],
            &[
                ("rp_incident", &[("id", "7"), ("title", "Ограбление магазина"), ("place", "Магазин 24/7"), ("ago_s", "120"), ("stars", "2"), ("state", "open"), ("suspects", "2"), ("known", "1"), ("dist_m", "800")]),
                ("rp_incident", &[("id", "6"), ("title", "Кража со взломом"), ("place", "Дом"), ("ago_s", "4000"), ("stars", "2"), ("state", "stale"), ("suspects", "1"), ("known", "0")]),
                ("rp_crime_wanted", &[("name", "Пётр Иванов"), ("passport", "123456"), ("stars", "3"), ("reason", "Ограбление магазина"), ("left_s", "5000"), ("online", "1")]),
                ("rp_frisk_item", &[("id", "contraband"), ("title", "Контрабанда"), ("n", "2"), ("charge", "smuggling")]),
            ],
        );
        assert!(goes(&rows(View::Home, &officer)).contains(&View::Police));
        let list = rows(View::Police, &officer);
        assert_eq!(goes(&list), vec![View::Frisk, View::Incident(7), View::Incident(6)]);
        assert_eq!(acts(&list), vec![("rp_crimes", Vec::new(), false)], "an officer below rank 4 lifts no notice");
        let first = list.iter().find(|r| r.label == "Ограбление магазина").unwrap();
        assert!(first.value.starts_with("★★") && first.value.ends_with(t("rp.crime.incident.state.open")) && first.sub.starts_with("Магазин 24/7") && first.sub.contains("800"));
        officer.faction.rank = 4;
        assert_eq!(acts(&rows(View::Police, &officer)), vec![("rp_crimes", Vec::new(), false), ("rp_wanted_clear", keys(&[("passport", "123456")]), true)]);
        assert_eq!(confirm("rp_wanted_clear"), "rp.crime.confirm.clear");
        // The last frisk: what was taken, and the charges it gives, to book on.
        officer.charge_kinds = vec![linkomods::RpCharge { code: "smuggling".into(), title: "Контрабанда (статья)".into(), term_s: None, fine: None, ..Default::default() }];
        let found = rows(View::Frisk, &officer);
        assert!(found.iter().any(|r| r.label == "Контрабанда" && r.sub == "Контрабанда (статья)"));
        assert!(found.iter().any(|r| r.sub == "Контрабанда (статья), burglary"));
        assert_eq!(acts(&found), vec![("rp_case_book", keys(&[("uid", "u7"), ("charges", "smuggling,burglary")]), false)]);
        assert_eq!(rows(View::Frisk, &thief).len(), 1);
    }

    #[test]
    fn an_incident_is_asked_for_when_opened_and_shown_when_it_comes() {
        let _g = crate::settings::test_globals();
        // What the pages ask the server for as they open.
        assert_eq!(View::Home.asks(), Some(("rp_crime", Vec::new())));
        assert_eq!(View::Police.asks(), Some(("rp_crimes", Vec::new())));
        assert_eq!(View::Incident(7).asks(), Some(("rp_incident", keys(&[("id", "7")]))));
        assert_eq!((View::Gang.asks(), View::Market.asks(), View::Frisk.asks()), (None, None, None));
        // Until it comes (another is there still): asked again from the row.
        let rp = world(
            &[("crime", "1"), ("crimes", "1"), ("incident", "7"), ("incident_title", "Ограбление магазина"), ("incident_place", "Магазин 24/7"), ("incident_stars", "2"), ("incident_state", "open"), ("incident_scene_left_s", "900")],
            &[
                ("rp_evidence", &[("kind", "camera"), ("text", "Камера сняла Петра Иванова")]),
                ("rp_incident_suspect", &[("name", "Пётр Иванов"), ("passport", "123456"), ("known", "1"), ("booked", "0")]),
                ("rp_incident_suspect", &[("name", "Неизвестный в маске"), ("passport", ""), ("known", "0"), ("booked", "0")]),
            ],
        );
        let other = rows(View::Incident(6), &rp);
        assert_eq!(acts(&other), vec![("rp_incident", keys(&[("id", "6")]), false)]);
        assert!(!other.iter().any(|r| r.label.starts_with("Пётр Иванов")));
        let list = rows(View::Incident(7), &rp);
        assert_eq!(list[0].head.as_deref(), Some("Ограбление магазина"));
        assert!(list.iter().any(|r| r.label == t("rp.crime.evidence.camera") && r.sub == "Камера сняла Петра Иванова"));
        assert!(list.iter().any(|r| r.label.starts_with("Пётр Иванов · ") && !r.dim) && list.iter().any(|r| r.label == "Неизвестный в маске" && r.dim));
        assert!(list.iter().any(|r| r.label == t("rp.crime.incident.scene")));
    }

    #[test]
    fn a_place_s_menu_opens_its_page_and_back_goes_up() {
        let _g = crate::settings::test_globals();
        let place = |kind: &str, dist: i64| linkomods::RpPlace { id: kind.into(), kind: kind.into(), kind_title: String::new(), name: String::new(), dist_m: Some(dist) };
        // The dealer's and the stash's answer is the one word: the nearer place's page.
        let mut both = world(&[("crime", "1"), ("market", "Причал"), ("gang", "Vagos"), ("gang_base", "base_port")], &[]);
        assert_eq!(View::opened("crime", &both), View::Home, "neither place is known to be near");
        both.places = vec![place("black_market", 3), place("gang_base", 900), place("bank", 1)];
        assert_eq!(View::opened("crime", &both), View::Market);
        both.places = vec![place("black_market", 700), place("gang_base", 4)];
        assert_eq!(View::opened("crime", &both), View::Stash);
        assert_eq!(View::opened("crime", &world(&[("crime", "1"), ("market", "Причал")], &[])), View::Market);
        assert_eq!(View::opened("crime", &world(&[("crime", "1"), ("gang", "Vagos"), ("gang_base", "base_port")], &[])), View::Stash);
        assert_eq!(View::opened("crime", &world(&[("crime", "1")], &[])), View::Home);
        // A page named.
        assert_eq!((View::opened("crime_market", &both), View::opened("crime_stash", &both), View::opened("crime_gang", &both)), (View::Market, View::Stash, View::Gang));
        // Back: the first page from its pages, the gang from the gang's, Home from the first.
        assert_eq!(View::Home.back(), Page::Main);
        for v in [View::Gang, View::Turfs, View::Market, View::Heist, View::Police] {
            assert_eq!(v.back(), Page::Crime(View::Home), "{v:?}");
        }
        for v in [View::Members, View::Invite, View::Stash, View::Bases, View::Log] {
            assert_eq!(v.back(), Page::Crime(View::Gang), "{v:?}");
        }
        assert_eq!(View::Member(1).back(), Page::Crime(View::Members));
        assert_eq!((View::Incident(7).back(), View::Frisk.back()), (Page::Crime(View::Police), Page::Crime(View::Police)));
    }
}
