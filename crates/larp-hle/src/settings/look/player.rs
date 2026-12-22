//! LinkoArts: the player menu of a LinkoArts server, on Home (`LinkoArts-Online-дизайн.md`, 2.2).
//!
//! While the game is on a LinkoArts server that keeps accounts (the online mod's `[account]` in
//! `mods\Multi\status.ini`, `accounts` not `off`), Home opens a panel on the left, drawn like the
//! new F10 (the same canvas and fonts, LinkoArts Launcher's colours): at the top the player's
//! initials, name, the server with how many play, and the chips «◆ N токенов» and «$ N»; then the
//! sections, the most used first:
//!
//! 1. «Транспорт»: a car, motorbike or boat (5 ◆) or a helicopter or plane (10 ◆), from the
//!    server's list (`mods\Multi\perks.ini`), by kind and group, with a search;
//! 2. «Телепорт»: the map's mark (15 ◆) or a place of the list (5 ◆);
//! 3. «Персонаж»: the character editor with its preview and purchase (`super::super::welcome`);
//! 4. «Баланс»: the tokens, where to top them up, what was bought in this game;
//! 5. «Игроки онлайн», 6. «Правила сервера», 7. «Пожаловаться», 8. «Настройки» (F10's own menu),
//! 9. «Режим админа» (an admin's only: F5's locks lifted for them), «Выйти с сервера».
//!
//! On an RP server (the online mod's `[rp]`) two sections come first: «Деньги» (cash and the bank,
//! the money's log, «Передать наличные» to a player near by and «Перевод по номеру счёта», each
//! typed, confirmed with the balance after it and answered by the server) and «Документы» (the
//! passport); the top shows the character's name. Where the server has businesses (`[rp] business`)
//! there are «Бизнесы» (the list; a business's card with its goods and the robbery; the management
//! of one's own: its money, store and orders, upgrades, staff and journal) and «Инвентарь», and
//! «Работа» leads to the supplies a trucker hauls to them.
//!
//! Every price is on its row before it is chosen; a purchase is confirmed in a window with the
//! balance after it, waits for the server, and says plainly why it was refused (tokens not
//! taken). The order is the online mod's: check here, `buy` with `item` and `arg`, and only the
//! server's `ok` with a `grant` makes the car or the trip (`crate::shop` of the mod, world-sync).
//!
//! Mouse and keyboard; Esc goes back a page (and clears the search first), Home shuts it, 1–9
//! open a section, letters type into the search. In solo play and on a host's own server (no
//! accounts) Home is left alone. A small «Home — меню» sits in the bottom left corner while the
//! game is on such a server ([`hint`]); it also says what came of a purchase once the menu is shut.

mod crime;

use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use super::super::menu::linkomods::{self, Account, Lobby, Perk, Perks, Rp};
use super::super::welcome;
use super::brand::{self, pal};
use super::greet::tokens_text;
use super::*;

/// «Кем быть», «Службы», the application and a leader's applications.
#[path = "newcomer.rs"]
mod newcomer;

/// The phone's apps of the city's life (rp-city-life).
mod citylife;

mod police;
mod dept;

/// LinkoArts: one's own property's page: in and out, the storage, the keys.
mod cuffs;
mod fine;
mod house;

/// LinkoArts: the RP server's voice and its calls.
pub(in crate::settings) mod voice;

/// LinkoArts: an employer's window, and where one is hired.
mod employer;

/// LinkoArts: complaints about faction employees and internal affairs (15 Dec 2026).
mod complaints;

// LinkoArts: EMS deeper's pages.
#[path = "player_ems.rs"]
mod ems;

/// LinkoArts: the RP state on Home: the city, the court, the documents (15 Dec 2026).
mod gov;

/// The shop's items for things done in the world (the online mod's `crate::shop`).
const SPAWN_CAR: &str = "spawn_car";
const SPAWN_AIR: &str = "spawn_air";
const TELEPORT_PLACE: &str = "teleport_place";
const TELEPORT_WAYPOINT: &str = "teleport_waypoint";

/// Game money bought with tokens (`welcome.shop`): the item and how much it gives. The server adds
/// it and sends the profile; nothing is done in the world.
const MONEY: [(&str, i64); 3] = [("money_s", 10_000), ("money_m", 60_000), ("money_l", 130_000)];

/// The one that is the best buy.
const MONEY_BEST: &str = "money_m";

/// `60000` as `60 000`.
pub(in crate::settings) fn grouped(n: i64) -> String {
    let digits = n.abs().to_string();
    let mut out = String::new();
    for (i, c) in digits.chars().enumerate() {
        if i > 0 && (digits.len() - i).is_multiple_of(3) {
            out.push('\u{a0}');
        }
        out.push(c);
    }
    if n < 0 { format!("−{out}") } else { out }
}

/// The money under the balance: «На счёте: $ 120 000 · В игре: $ 20 000», or only the first part
/// while the game does not follow the server (the mod's `money_game` is empty).
fn money_line(money: Option<i64>, in_game: Option<i64>) -> Option<String> {
    let money = grouped(money?);
    Some(match in_game {
        Some(g) => larp_core::i18n::format("player.money.split", &[&money, &grouped(g)]),
        None => larp_core::i18n::format("player.money.account", &[&money]),
    })
}

/// The most a purchase may cost to be bought without asking, when the player said so.
const NO_ASK_UP_TO: i64 = 5;

/// How long the server is waited for, and how long «Готово» stays before the menu shuts.
const ANSWER_WAIT: Duration = Duration::from_secs(10);
/// How long an empty list of the server's (property, garage, car dealer) is said as loading
/// after it was asked for: the mod writes the answer within a second or two.
const LIST_WAIT: Duration = Duration::from_secs(8);
/// How long the server's `open` of one's own property is taken for the answer to our asking.
const HOUSE_WAIT: Duration = Duration::from_secs(5);
const DONE_FOR: Duration = Duration::from_millis(600);

/// The pages of the menu.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(in crate::settings) enum Page {
    #[default]
    Main,
    Transport,
    Teleport,
    Character,
    Balance,
    Players,
    Rules,
    ReportWho,
    ReportWhy,
    /// An admin's panel: the players, the reports, and one of each.
    Admin,
    AdminPlayers,
    AdminPlayer,
    AdminReports,
    AdminReport,
    /// An RP server's: the money, whom to hand cash to, the papers, whom to raise.
    Money,
    GiveWho,
    Documents,
    ReviveWho,
    /// LinkoArts (server-core's RP, 15 Dec 2026): the shift; whom to show the passport to.
    Job,
    ShowWho,
    /// LinkoArts (server-core's taxi, factions, homes and phone): the taxi; the faction, one of
    /// its members, whom to take in; the homes, how many days; the phone, a contact; what is typed.
    Taxi,
    Faction,
    Member,
    InviteWho,
    Homes,
    HomeDays,
    Phone,
    Contact,
    Write,
    /// LinkoArts (property, garage, places, 15 Dec 2026): property owned and for sale, one for
    /// sale, one owned; the garage, one vehicle; the places of the RP map; how to play on RP.
    Property,
    PropertyOne,
    Owned,
    Garage,
    Vehicle,
    Places,
    HowTo,
    /// LinkoArts (elections, tests, applications, arrests, 15 Dec 2026): the election, the
    /// mayor's panel; the licence test; the applications to this leader's faction; held by the
    /// police; a lawyer's calls, one call; a policeman's suspects, one case.
    Election,
    Mayor,
    Exam,
    Applications,
    Arrest,
    Lawyer,
    LawyerCall,
    Suspects,
    Case,
    /// The police's fine: whom, and which (`player/fine.rs`).
    FineWho,
    Fine,
    /// LinkoArts (the RP criminal world, 15 Dec 2026): «Криминал», its pages.
    Crime(crime::View),
    /// LinkoArts: «Голос», its pages and the call.
    Voice(voice::View),
    /// LinkoArts (the fire service, the police's units, the rangers, 15 Dec 2026): the 911 calls
    /// kept for this player's service.
    Calls,
    /// LinkoArts (world-sync's places, 15 Dec 2026): the dealer's cars, opened at the dealer.
    CarShop,
    /// LinkoArts (civil jobs, 15 Dec 2026): the experience at every job; the orders, contracts
    /// and routes of the job under way; the mechanic (calling one, or a mechanic's calls); rating
    /// a ride or a mechanic's work.
    Progress,
    Orders,
    Mechanic,
    Rate,
    /// LinkoArts (RP businesses, 15 Dec 2026): the businesses, one's card with its goods, one
    /// good; the management of one's own, the amounts of a money move, one good of its store,
    /// its staff, its journal; the inventory; the supplies a trucker may haul.
    Businesses,
    Business,
    Good,
    BizManage,
    BizAmount,
    BizGood,
    BizStaff,
    BizLog,
    Inventory,
    Supply,
    /// LinkoArts (a newcomer's paths, the catalog of services, the application with an
    /// interview, `newcomer`): «Кем быть» and a path, «Службы» and a service, «Моё заявление», a
    /// leader's application and its interview's time and place.
    Careers,
    Career,
    Services,
    Service,
    MyApply,
    Application,
    InterviewWhen,
    InterviewWhere,
    /// LinkoArts (the city's life, rp-city-life, 15 Dec 2026): the news and an item, an ad's
    /// category, the news desk and one ad or draft on it; the bank, a loan, savings; one's
    /// service's calls and one call; the navigator ([`citylife`]).
    News,
    NewsItem,
    AdCat,
    NewsDesk,
    AdOne,
    Bank,
    Loan,
    Savings,
    Work,
    WorkCall,
    Nav,
    /// LinkoArts (the police's tools, 15 Dec 2026): the tablet of the police on duty, its pages.
    Police(police::View),
    /// The police's department (`player/dept.rs`).
    Dept(dept::View),
    /// One's own property (`player/house.rs`).
    House(house::View),
    /// An employer's window (`player/employer.rs`).
    Employer,
    /// LinkoArts (complaints, 15 Dec 2026): the complaints, one complaint, a new one, the
    /// departments' numbers (`complaints`).
    Complaints,
    Complaint,
    ComplaintNew,
    ComplaintStats,
    /// LinkoArts (EMS deeper, 15 Dec 2026, `player_ems.rs`): a medic's page, its status, one call,
    /// one patient, the reports; one's own health.
    Ems,
    EmsStatus,
    EmsCall,
    EmsPatient,
    EmsReports,
    Health,
    /// LinkoArts (the RP state, 15 Dec 2026; `gov`): the city, its treasury's log, the laws and
    /// bills, one article being changed, the mayor's and deputies' panel; the court, one case, the
    /// judge's decision, a claim / a charge / a warrant being written; the city hall's papers.
    City,
    CityBudget,
    CityLaws,
    CityLaw,
    CityRule,
    Court,
    CourtCase,
    CourtVerdict,
    CourtForm,
    Papers,
}

/// What is typed on [`Page::Write`] (into the line `search` keeps) is for.
#[derive(Debug, Clone, PartialEq)]
enum Write {
    /// An SMS to a number (a passport's), with the contact's name.
    Sms { to: String, name: String },
    /// A call to a service: `police`, `ems`, `taxi`.
    Call { service: &'static str },
    /// A new contact: «123456 Имя».
    Contact,
    /// The number to call.
    Dial,
    /// «Криминал»: a new gang's name and tag, an amount, how many of a thing, a line of the talks.
    Crime(crime::Ask),
    /// The program to stand for mayor with; the mayor's announcement; the chief of police's
    /// number; an application to a faction.
    Program,
    Announce,
    Chief,
    /// The application's form, a line at a time: why (`step` 0), experience (1, may be empty), time
    /// online (2); what was typed before kept. `dept`: the police's department applied to from the
    /// catalog (empty: the faction's, or the desk's where it was filed).
    Apply { faction: String, dept: String, title: String, step: u8, why: String, exp: String },
    /// A leader's refusal of an application, with its reason.
    Reject { id: String, name: String },
    /// A call to the mechanics (`repair` or `tow`; the car to tow, by its id, and its name), the
    /// text optional.
    Mech { kind: &'static str, vehicle: String, title: String },
    /// A fine's amount (`max` at most) and reason, for the player `uid`.
    Fine { uid: String, name: String, max: i64 },
    /// Why the cuffs come off the player `uid` (`cmd`: taken off, or let go), when the server asks.
    Uncuff { cmd: &'static str, uid: String, name: String, why: String, done: String },
    /// The passport's number of the one given a key to the property `id`.
    HouseKey { id: String },
    /// The passport's number of the one hired into the business `id` as `role` (manager, worker).
    Hire { id: String, role: &'static str },
    /// The city's life: an ad, a news item, a loan's or savings' amount ([`citylife`]).
    City(citylife::CityWrite),
    /// The police's tablet: a plate, a passport, a notice's or a warrant's reason, the radio.
    Police(police::Ask),
    /// A complaint's passport, text, evidence, appeal or reason (`complaints`).
    Complaint(complaints::Field),
    /// What is typed for the city, the court and the papers (`gov`).
    Gov(gov::Field),
}

impl Write {
    /// The page the typing was opened from, and goes back to.
    fn home(&self) -> Page {
        match self {
            Write::Sms { .. } | Write::Call { .. } | Write::Contact | Write::Dial => Page::Phone,
            Write::Crime(a) => a.home(),
            Write::Program => Page::Election,
            Write::Announce | Write::Chief => Page::Mayor,
            Write::Apply { .. } => Page::Main,
            Write::Mech { .. } => Page::Mechanic,
            Write::Hire { .. } => Page::BizStaff,
            Write::Fine { .. } => Page::Fine,
            Write::Uncuff { .. } => Page::Case,
            Write::HouseKey { .. } => Page::House(house::View::Keys),
            Write::Reject { .. } => Page::Applications,
            Write::City(c) => c.home(),
            Write::Police(a) => a.home(),
            Write::Complaint(f) => complaints::home(f),
            Write::Gov(f) => gov::home(f),
        }
    }
}

/// A purchase being confirmed, then waited for.
#[derive(Debug, Clone, PartialEq)]
struct Buy {
    item: &'static str,
    arg: String,
    title: String,
    /// The group and what will happen («Спортивные · появится перед вами»).
    detail: String,
    price: i64,
    state: BuyState,
}

#[derive(Debug, Clone, PartialEq)]
enum BuyState {
    Ask,
    Waiting { id: u64, since: Instant },
    Done { at: Instant },
    /// Why not, and whether it was for want of tokens («Пополнить» beside «Понятно»).
    Refused { why: String, short: bool },
}

/// A window over the panel.
#[derive(Debug, Clone, PartialEq)]
enum Dialog {
    Buy(Buy),
    Leave,
    Admin,
    /// An admin's order that cannot be taken back (kick, ban), asked first.
    AdminDo(AdminDo),
    /// An RP server's money: cash handed to a player near by, or sent to an account by its number.
    Money(MoneyAsk),
}

/// Cash handed over or money sent: typed, confirmed, then waited for.
#[derive(Debug, Clone, PartialEq)]
struct MoneyAsk {
    /// What is done with the money.
    kind: Move,
    /// The account's number typed (a transfer), and the amount.
    to: String,
    amount: String,
    /// Which is typed into: 0 the account's number, 1 the amount.
    field: usize,
    state: MoneyState,
    /// What there was to send from when it was sent: the confirmation keeps saying «1 000 → 500»
    /// while the answer comes and after (the status already holds what is left).
    before: Option<i64>,
}

/// What is done with money on an RP server.
#[derive(Debug, Clone, PartialEq)]
enum Move {
    /// Cash handed to a player near by (uid, name): they confirm.
    Give(String, String),
    /// From the bank to an account by its number.
    Transfer,
    /// Cash into the bank, and back.
    Deposit,
    Withdraw,
}

impl Move {
    /// The mod's order.
    fn cmd(&self) -> &'static str {
        match self {
            Move::Give(..) => "rp_give_cash",
            Move::Transfer => "rp_transfer",
            Move::Deposit => "rp_deposit",
            Move::Withdraw => "rp_withdraw",
        }
    }

    /// Whether the money comes out of the pocket (else the bank).
    fn out_of_cash(&self) -> bool {
        matches!(self, Move::Give(..) | Move::Deposit)
    }

    /// The text key of its title (the row's too).
    fn title(&self) -> &'static str {
        match self {
            Move::Give(..) => "rp.give",
            Move::Transfer => "rp.transfer",
            Move::Deposit => "rp.deposit",
            Move::Withdraw => "rp.withdraw",
        }
    }
}

/// Money moved by the one who manages a business.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum BizMove {
    /// The till into the business's account.
    Collect,
    /// The owner's bank into the account, and back.
    Deposit,
    Withdraw,
    /// The bank's loan onto the account, and its return from there.
    Loan,
    Repay,
}

impl BizMove {
    /// The mod's order.
    fn cmd(self) -> &'static str {
        match self {
            BizMove::Collect => "rp_biz_collect",
            BizMove::Deposit => "rp_biz_deposit",
            BizMove::Withdraw => "rp_biz_withdraw",
            BizMove::Loan => "rp_biz_loan",
            BizMove::Repay => "rp_biz_repay",
        }
    }

    /// The text key of its title; `.about` after it names what there is to move, `.done` says
    /// it was moved.
    fn title(self) -> &'static str {
        match self {
            BizMove::Collect => "rp.biz.collect",
            BizMove::Deposit => "rp.biz.deposit",
            BizMove::Withdraw => "rp.biz.withdraw",
            BizMove::Loan => "rp.biz.loan",
            BizMove::Repay => "rp.biz.repay",
        }
    }

    /// Pressed twice: a loan, and money taken off the account.
    fn twice(self) -> bool {
        matches!(self, BizMove::Withdraw | BizMove::Loan)
    }

    /// The most that can be moved now: the till; the owner's bank; the account; what the bank
    /// still lends; the loan, as far as the account pays it.
    fn most(self, g: &linkomods::RpBizManage, bank: Option<i64>) -> i64 {
        let (account, loan) = (g.account.unwrap_or(0), g.loan.unwrap_or(0));
        match self {
            BizMove::Collect => g.till.unwrap_or(0),
            BizMove::Deposit => bank.unwrap_or(0),
            BizMove::Withdraw => account,
            BizMove::Loan => g.loan_max.unwrap_or(0).saturating_sub(loan),
            BizMove::Repay => loan.min(account),
        }
        .max(0)
    }
}

#[derive(Debug, Clone, PartialEq)]
enum MoneyState {
    Typing { fault: Option<String> },
    Ask,
    Waiting { id: u64, since: Instant },
    Done { at: Instant },
    Refused { why: String },
}

/// A transfer: at least this, and at most this a day when the server does not say.
const TRANSFER_LEAST: i64 = 1;
/// The one handed cash must stand this near, in metres (the server's rule; the mod lists players
/// up to 10 m away).
const GIVE_NEAR: f32 = 3.0;
/// How long cash handed to a player is waited for: as «Взаимодействие» waits.
const GIVE_WAIT: Duration = super::rp::OFFER_WAIT;

/// An admin's order of the panel: `admin_do cmd= uid= arg= text=`.
#[derive(Debug, Clone, PartialEq)]
struct AdminDo {
    cmd: &'static str,
    uid: String,
    arg: &'static str,
    text: String,
    /// What it is, in the player's words («Выгнать Оля»).
    title: String,
}

/// One purchase of this game, for the balance page and «Повторить».
#[derive(Debug, Clone, PartialEq)]
struct Bought {
    item: &'static str,
    arg: String,
    title: String,
    price: i64,
    at: String,
}

/// What the menu keeps while it is open (and some of it for the whole game).
#[derive(Debug, Default)]
pub(in crate::settings) struct Menu {
    pub(in crate::settings) open: bool,
    pub(in crate::settings) page: Page,
    row: usize,
    /// The first row shown (a long list scrolls).
    top: usize,
    /// Who is being reported.
    who: Option<String>,
    /// What is typed into the search of «Транспорт» or «Телепорт».
    search: String,
    /// «Транспорт»: the air (helicopters and planes) instead of the ground.
    air: bool,
    /// «Транспорт», «Телепорт»: the group shown, by its place among the groups.
    group: usize,
    dialog: Option<Dialog>,
    /// The button of the dialog the keyboard is on (the last is the main one).
    focus: usize,
    /// «Не спрашивать до конца игры (до 5 ◆)».
    no_ask: bool,
    /// What was bought in this game, the newest last.
    bought: Vec<Bought>,
    /// The server's list, read when the menu opens.
    perks: Perks,
    /// The hint shown (nothing said: none), and when «Home — меню» is.
    hint: Hint,
    hint_times: HintTimes,
    /// The order back to the spawn point, waiting for the mod's answer.
    spawn_asked: Option<u64>,
    /// «Сменить персонажа» (Jason <-> Lucia), waiting for the mod's answer.
    lead_asked: Option<u64>,
    /// «Мои облики»: a saved look being put on, waiting for the mod's answer.
    look_asked: Option<u64>,
    /// An RP order of the jobs' and papers' rows waiting for the server: its id, command, what to
    /// say when it is done, since when.
    rp_asked: Option<(u64, &'static str, String, Instant)>,
    /// When the server's list of the page opened (property, garage, car dealer) was last asked
    /// for: until it comes, or for [`LIST_WAIT`], an empty list is said as loading.
    list_asked: Option<Instant>,
    /// The order that asked for it: its answer says the list came, empty or not.
    list_id: Option<u64>,
    /// Our own `rp_property_open` waiting for the server: its id, the property, since when. Its
    /// answer opens the property's page like E does, and is not taken for E ([`asked_page`]).
    house_asked: Option<(u64, String, Instant)>,
    /// What [`show`] last painted, for [`changed`].
    painted: Option<Painting>,
    /// A row that costs money pressed once: pressed again within [`PAY_AGAIN`] it is sent.
    rp_confirm: Option<(Kind, Instant)>,
    /// The admin's panel: the player and the report looked at, when the lists were last asked
    /// for, the order waiting for the server.
    admin_player: Option<(String, String)>,
    report: Option<String>,
    admin_asked: Option<Instant>,
    admin_order: Option<u64>,
    /// The last grant seen in the status (`<id>:<state>`), to say once when one fails.
    grant_seen: String,
    /// An RP server's raising of another player, waiting for the server.
    revive_asked: Option<(u64, Instant)>,
    /// «Показать на карте»: the mod puts the mark itself (nothing goes to the server), so it is
    /// said at once and only a refusal is said after.
    mark_asked: Option<(u64, Instant)>,
    /// The last passport shown to this player that was said (`[rp_passport_shown] seq`); `None`
    /// before the status was first read (the one there then was shown before this game).
    shown_seq: Option<u64>,
    /// What the faction's member page, a home's days, the contact's page and the typing are of.
    member: Option<linkomods::RpMember>,
    home_pick: Option<linkomods::RpHome>,
    contact: Option<linkomods::RpContact>,
    write: Option<Write>,
    /// What the property's, the owned property's and the vehicle's pages are of.
    property_pick: Option<linkomods::RpProperty>,
    owned_pick: Option<linkomods::RpOwned>,
    vehicle: Option<linkomods::RpVehicle>,
    /// What the lawyer's call and the case are of, and the charges picked for it.
    lawyer_call: Option<linkomods::RpLawyerCall>,
    suspect: Option<linkomods::RpSuspect>,
    /// The one being fined: uid, name.
    fined: Option<(String, String)>,
    charges_picked: Vec<String>,
    /// The EMS's call and patient pages are of (`player_ems.rs`).
    ems_call: Option<String>,
    ems_patient: Option<String>,
    /// What the department's officer, departments' or division's page is of (`player/dept.rs`).
    dept_pick: Option<dept::Pick>,
    /// The property looked at (its id), and the thing of its storage.
    house_id: String,
    house_thing: String,
    /// The last `open_seq` seen (a place's menu the player held E at); `None` before the status
    /// was first read.
    open_seen: Option<u64>,
    /// What is being rated (`taxi` or `mechanic`, the ride's or the call's id, whom), the tip
    /// picked for it, the one sent and waiting for the server, and those rated in this game (each
    /// `<job>:<id>`: the status says `rate = 1` until the next ride).
    rate: Option<(&'static str, String, String)>,
    tip: i64,
    rate_sent: Option<String>,
    rated: Vec<String>,
    /// The businesses' pages: the business the card and the management are of (its id; empty: the
    /// one whose sign the player stands at), the good a page under them is of, and the money moved
    /// on the amounts' page.
    biz_id: String,
    biz_item: String,
    biz_move: Option<BizMove>,
    /// What the path's, the service's and a leader's application's pages are of, and the minutes
    /// ahead the interview being set is.
    career: Option<linkomods::RpCareer>,
    service: Option<linkomods::RpService>,
    application: Option<linkomods::RpApplication>,
    interview_min: i64,
    /// What the city's life's item, ad and call pages are of.
    city_pick: Option<linkomods::CityRow>,
    /// The complaint looked at and the one being written (`complaints`).
    complaint: complaints::Draft,
    /// What the city's, the court's and the papers' pages keep (`gov`).
    gov: gov::Draft,
    voice: voice::Draft,
}

/// What a row does.
#[derive(Debug, Clone, PartialEq)]
enum Kind {
    Go(Page),
    /// A thing of the server's list to buy (or the same again: «Повторить»).
    Perk { item: &'static str, arg: String, title: String, group: String },
    /// A trip to the map's mark.
    Waypoint,
    /// Back to the server's spawn point, free (`spawn_point`: the server moves the player).
    SpawnPoint,
    /// Jason <-> Lucia where the player stands (`switch_lead`: the mod asks Kerosene).
    SwitchLead,
    /// LinkoArts: a saved look of the account's, put on again for free (`look_use`, its id).
    WearLook(String),
    /// A row of the welcome page's character section.
    Welcome(Item),
    Player(String),
    Reason(&'static str),
    Refill,
    Settings,
    Admin,
    /// A player of the admin's list, a report, an order of the panel.
    AdminPick(String, String),
    ReportPick(String),
    AdminOrder(AdminDo, bool),
    /// An RP server's: cash to this player (uid, name), a transfer by number, cash into the bank
    /// and out, raising a player who lies near by (uid, name).
    GiveTo(String, String),
    Transfer,
    Deposit,
    Withdraw,
    Revive(String, String),
    /// LinkoArts: an RP order of the jobs and papers (`cmd` with its `keys`); `cost`: pressed
    /// twice when it spends money; `done`: said when the server took it.
    RpAct { cmd: &'static str, keys: Vec<(&'static str, String)>, cost: bool, done: String },
    /// A member of the faction, a home, a contact: their page.
    Member(linkomods::RpMember),
    HomePick(linkomods::RpHome),
    ContactPick(linkomods::RpContact),
    /// Property for sale, property owned, a vehicle of the garage: their page.
    PropertyPick(linkomods::RpProperty),
    OwnedPick(linkomods::RpOwned),
    /// A thing of one's own property's storage, by its id.
    HouseThing(String),
    /// An order of «Голос» or of a call.
    Voice(voice::Order),
    /// An employer's button: what it does, the job, what is asked first (empty: nothing).
    Employer { what: String, job: String, ask: String },
    VehiclePick(linkomods::RpVehicle),
    /// A lawyer's call, a suspect: their page; a charge of the case picked or not.
    LawyerPick(linkomods::RpLawyerCall),
    SuspectPick(linkomods::RpSuspect),
    FinePick(String, String),
    ChargeToggle(String),
    /// LinkoArts (civil jobs): a list of the server's asked for again (`rp_work`, `rp_job_orders`:
    /// the answer is the list, no `ok`); rating a ride or a mechanic (job, id, whom); the tip
    /// changed.
    Ask(&'static str),
    Rate(&'static str, String, String),
    Tip,
    /// A page of the businesses with what it is of: a business's id ([`Page::Business`],
    /// [`Page::BizManage`]) or a good ([`Page::Good`], [`Page::BizGood`]).
    BizGo(Page, String),
    /// The amounts of a money move of the business managed.
    BizMoney(BizMove),
    /// A path of «Кем быть», a service, a leader's application: their page; the interview's time
    /// picked (minutes ahead).
    CareerPick(linkomods::RpCareer),
    ServicePick(linkomods::RpService),
    ApplicationPick(linkomods::RpApplication),
    InterviewWhen(i64),
    /// An entry of the city's life (a news item, an ad to review, a call): its page.
    CityPick(Page, linkomods::CityRow),
    /// A row of the complaints' pages (`complaints`).
    Complaint(complaints::Do),
    /// An EMS call (its id), a patient (its uid): their page.
    EmsCall(String),
    EmsPatient(String),
    /// An officer, a call or a case on the department's pages.
    DeptPick(dept::Pick),
    /// A row of the city's, the court's and the papers' pages (`gov`).
    Gov(gov::Do),
    /// Typing on [`Page::Write`], and sending what was typed.
    WriteTo(Write),
    WriteSend,
    Leave,
    /// Text only.
    Info,
}

#[derive(Debug, Clone, PartialEq)]
struct Row {
    label: String,
    value: String,
    kind: Kind,
    dim: bool,
    pending: bool,
    /// The price on its chip.
    price: Option<i64>,
    /// Why it cannot be had now, under the label (red).
    reason: Option<String>,
    /// A line above the row (the main page's second group).
    rule_above: bool,
    /// «Режим админа»: on or off.
    toggle: Option<bool>,
    /// Its icon (`super::icons`), empty for none.
    icon: &'static str,
    /// The line under the label (what the section has, the group of a car).
    sub: String,
    /// A group's heading above the row («ПОКУПКИ», «СЕРВЕР»).
    head: Option<String>,
    /// The value's own colour (money in, money out).
    value_tone: Option<Rgb>,
    /// A bar under the label, filled this much (0–1): the experience to the next level.
    bar: Option<f32>,
}

fn row(label: impl Into<String>, value: impl Into<String>, kind: Kind) -> Row {
    Row {
        label: label.into(),
        value: value.into(),
        kind,
        dim: false,
        pending: false,
        price: None,
        reason: None,
        rule_above: false,
        toggle: None,
        icon: "",
        sub: String::new(),
        head: None,
        value_tone: None,
        bar: None,
    }
}

/// The icon of a thing for sale, by its kind and group.
fn perk_icon(item: &str, group: &str) -> &'static str {
    let g = folded(group);
    match item {
        SPAWN_AIR if g.contains("самол") || g.contains("plane") => "plane",
        SPAWN_AIR => "heli",
        SPAWN_CAR if g.contains("лод") || g.contains("boat") || g.contains("кат") => "boat",
        SPAWN_CAR => "car",
        TELEPORT_WAYPOINT => "map",
        TELEPORT_PLACE => "pin",
        _ => "wallet",
    }
}

/// A thing for sale as a row: its icon, its group under its name.
fn perk_row(label: String, item: &'static str, arg: String, title: String, group: String, sub: String, a: &Account) -> Row {
    let icon = perk_icon(item, &group);
    let r = row(label, "", Kind::Perk { item, arg, title, group });
    priced(Row { icon, sub, ..r }, a, item)
}

/// The reasons a player is reported for: their text key, and what the server is told.
const REASONS: [(&str, &str); 4] = [
    ("player.report.cheats", "cheats"),
    ("player.report.insults", "insults"),
    ("player.report.dm", "dm"),
    ("player.report.other", "other"),
];

/// Whether the game is on a LinkoArts server the menu is for: one that keeps accounts.
pub(in crate::settings) fn available(lobby: Option<&Lobby>) -> bool {
    lobby
        .filter(|l| l.state == "connected")
        .and_then(|l| l.account.as_ref())
        .is_some_and(|a| !a.accounts.is_empty() && a.accounts != "off")
}

/// A text as the search compares it: lower case, «ё» as «е».
fn folded(text: &str) -> String {
    text.to_lowercase().replace('ё', "е")
}

/// The groups of `list`, in the file's order.
fn groups(list: &[Perk]) -> Vec<String> {
    let mut out: Vec<String> = Vec::new();
    for p in list {
        if !p.category.is_empty() && !out.contains(&p.category) {
            out.push(p.category.clone());
        }
    }
    out
}

/// The list of «Транспорт» (by its kind) or «Телепорт», as the search and the group pick it.
fn shown<'a>(list: &'a [Perk], search: &str, group: Option<&str>) -> Vec<&'a Perk> {
    let want = folded(search.trim());
    list.iter()
        .filter(|p| {
            if want.is_empty() {
                group.is_none_or(|g| p.category == g)
            } else {
                folded(&p.title).contains(&want) || folded(&p.category).contains(&want) || p.id.contains(&want)
            }
        })
        .collect()
}

/// The price chip's row for `item`, and why it cannot be had (tokens short, not sold).
fn priced(mut r: Row, a: &Account, item: &str) -> Row {
    match a.price(item) {
        Some(p) => {
            r.price = Some(p);
            if let Some(have) = a.mur_tokens
                && have < p
            {
                r.dim = true;
                r.reason = Some(larp_core::i18n::format("player.short", &[&(p - have)]));
            }
        }
        None => {
            r.dim = true;
            r.reason = Some(t("player.not_sold").to_owned());
        }
    }
    r
}

/// The rows of the menu as it stands.
fn rows(m: &Menu, lobby: &Lobby, a: &Account) -> Vec<Row> {
    let others: Vec<&linkomods::Member> = lobby.members.iter().filter(|m| m.name != lobby.me).collect();
    let from = |items: &[&str]| items.iter().filter_map(|i| a.price(i)).min();
    let from_text = |items: &[&str]| from(items).map_or_else(|| t("player.not_sold").to_owned(), |p| larp_core::i18n::format("player.from", &[&p]));
    match m.page {
        Page::Main => {
            let sub = |key: &str| t(key).to_owned();
            let mut out = Vec::new();
            if let Some(rp) = lobby.rp.as_ref().filter(|r| r.has_char()) {
                // First what needs the player now: held by the police, a test at its point.
                let start = out.len();
                out.extend(voice::call_row(lobby));
                if !rp.arrest.state.is_empty() {
                    let value = rp.arrest.left_s.map_or_else(String::new, left_text);
                    out.push(Row { icon: "alert", value_tone: Some(BAD), sub: sub("rp.arrest.sub"), ..row(t("rp.arrest"), value, Kind::Go(Page::Arrest)) });
                }
                if !rp.exam.kind.is_empty() {
                    let title = if rp.exam.title.is_empty() { t("rp.exam").to_owned() } else { tf("rp.exam.of", &[&rp.exam.title]) };
                    out.push(Row { icon: "card", value_tone: Some(ACCENT_FG), sub: sub("rp.exam.sub"), ..row(title, exam_state_text(&rp.exam), Kind::Go(Page::Exam)) });
                }
                if !rp.apply_at.is_empty() {
                    let title = if rp.apply_title.is_empty() { rp.apply_at.clone() } else { rp.apply_title.clone() };
                    let sent = rp.applied == rp.apply_at;
                    let kind = if sent { Kind::Info } else { Kind::WriteTo(Write::Apply { faction: rp.apply_at.clone(), dept: String::new(), title: title.clone(), step: 0, why: String::new(), exp: String::new() }) };
                    out.push(Row { icon: "shield", value_tone: Some(ACCENT_FG), dim: sent, ..row(tf("rp.apply.to", &[&title]), if sent { t("rp.apply.sent_state") } else { "" }, kind) });
                }
                out.push(Row {
                    icon: "wallet",
                    sub: sub("rp.money.sub"),
                    ..row(t("rp.money"), rp.cash.map_or_else(String::new, |c| format!("$ {}", grouped(c))), Kind::Go(Page::Money))
                });
                out[start].head = Some(t("rp.group").to_owned());
                out.push(Row {
                    icon: "card",
                    sub: sub("rp.documents.sub"),
                    ..row(t("rp.documents"), tf("rp.passport.number", &[&super::rp::passport_text(&rp.passport)]), Kind::Go(Page::Documents))
                });
                // A newcomer's paths and the application under way, right after the papers; the
                // paths of one who has a place in the city lower, beside «Как играть».
                let (careers, services, mine) = newcomer::main_rows(rp);
                let (careers_now, careers_later) = if newcomer::newcomer(rp) { (careers, None) } else { (None, careers) };
                out.extend(mine);
                out.extend(careers_now);
                out.push(Row { icon: "cross", sub: sub("rp.revive.sub"), ..row(t("rp.revive"), "", Kind::Go(Page::ReviveWho)) });
                // Jobs, on a server that offers them (or a shift under way).
                if !rp.job_kinds.is_empty() || rp.job.active {
                    let value = if rp.job.active {
                        tf("rp.job.on_shift", &[&grouped(rp.job.earned.unwrap_or(0))])
                    } else {
                        String::new()
                    };
                    out.push(Row { icon: "building", sub: sub("rp.job.sub"), ..row(t("rp.job"), value, Kind::Go(Page::Job)) });
                }
                if rp.taxi.offered {
                    let value = taxi_state_text(&rp.taxi);
                    out.push(Row { icon: "car", sub: sub("rp.taxi.sub"), ..row(t("rp.taxi"), value, Kind::Go(Page::Taxi)) });
                }
                if has_mechanic(rp) {
                    out.push(Row { icon: "wrench", sub: sub("rp.mech.sub"), ..row(t("rp.mech"), mech_state_text(rp), Kind::Go(Page::Mechanic)) });
                }
                if !rp.faction.id.is_empty() {
                    let value = if rp.faction.on_duty { t("rp.faction.on_duty").to_owned() } else { rp.faction.rank_title.clone() };
                    let title = if rp.faction.title.is_empty() { t("rp.faction").to_owned() } else { rp.faction.title.clone() };
                    out.push(Row { icon: "shield", sub: sub("rp.faction.sub"), ..row(title, value, Kind::Go(Page::Faction)) });
                }
                if !rp.homes.is_empty() || !rp.home.id.is_empty() {
                    out.push(Row { icon: "door", sub: sub("rp.homes.sub"), ..row(t("rp.homes"), rp.home.name.clone(), Kind::Go(Page::Homes)) });
                }
                if rp.phone {
                    let value = if rp.sms.is_empty() { String::new() } else { tf("rp.phone.sms_count", &[&rp.sms.len()]) };
                    out.push(Row { icon: "chat", sub: sub("rp.phone.sub"), ..row(t("rp.phone"), value, Kind::Go(Page::Phone)) });
                }
                out.extend(voice::main_row(m, lobby));
                if rp.property || !rp.properties.is_empty() || !rp.owned.is_empty() {
                    let owed = rp.owned.iter().any(|o| o.tax_due.is_some_and(|d| d > 0));
                    let value = if owed { t("rp.property.owed").to_owned() } else if rp.owned.is_empty() { String::new() } else { tf("rp.property.count", &[&rp.owned.len()]) };
                    out.push(Row { icon: "building", sub: sub("rp.property.sub"), value_tone: owed.then_some(BAD), ..row(t("rp.property"), value, Kind::Go(Page::Property)) });
                }
                if rp.garage || !rp.vehicles.is_empty() {
                    let value = if rp.vehicles.is_empty() { String::new() } else { tf("rp.garage.count", &[&rp.vehicles.len()]) };
                    out.push(Row { icon: "car", sub: sub("rp.garage.sub"), ..row(t("rp.garage"), value, Kind::Go(Page::Garage)) });
                }
                if rp.business {
                    let value = if rp.biz_job.shift { t("rp.biz.on_shift").to_owned() } else { rp.biz_job.name.clone() };
                    out.push(Row { icon: "building", sub: sub("rp.biz.sub"), ..row(t("rp.biz"), value, Kind::Go(Page::Businesses)) });
                }
                if rp.business || !rp.items.is_empty() {
                    let n = rp.items.iter().fold(0i64, |sum, i| sum.saturating_add(i.n.max(0)));
                    let value = if n > 0 { tf("rp.inv.count", &[&n]) } else { String::new() };
                    out.push(Row { icon: "wallet", sub: sub("rp.inv.sub"), ..row(t("rp.inv"), value, Kind::Go(Page::Inventory)) });
                }
                if !rp.places.is_empty() {
                    out.push(Row { icon: "map", sub: sub("rp.places.sub"), ..row(t("rp.places"), "", Kind::Go(Page::Places)) });
                }
                if !rp.election.stage.is_empty() || rp.election.mayor {
                    let value = match rp.election.stage.as_str() {
                        "" => String::new(),
                        stage => {
                            let what = t(&format!("rp.elect.stage.{stage}")).to_owned();
                            rp.election.left_s.filter(|_| stage != "done").map_or(what.clone(), |s| format!("{what} · {}", left_text(s)))
                        }
                    };
                    out.push(Row { icon: "flag", sub: sub("rp.elect.sub"), ..row(t("rp.elect"), value, Kind::Go(Page::Election)) });
                }
                if rp.lawyer {
                    let open = rp.lawyer_calls.len();
                    out.push(Row { icon: "book", sub: sub("rp.lawyer.sub"), ..row(t("rp.lawyer"), if open > 0 { tf("rp.lawyer.calls_count", &[&open]) } else { String::new() }, Kind::Go(Page::Lawyer)) });
                }
                out.extend(crime::main_row(rp));
                if !rp.suspects.is_empty() {
                    out.push(Row { icon: "shield", sub: sub("rp.case.sub"), ..row(t("rp.case.list"), tf("rp.case.count", &[&rp.suspects.len()]), Kind::Go(Page::Suspects)) });
                }
                out.extend(fine::main_row(rp));
                out.extend(services);
                out.extend(careers_later);
                if rp.tablet.flag("tablet") {
                    out.push(Row { icon: "shield", sub: sub("rp.tablet.sub"), ..row(t("rp.tablet"), police::main_value(&rp.tablet), Kind::Go(Page::Police(police::View::Home))) });
                }
                out.extend(complaints::main_row(rp));
                // EMS deeper: a medic's page, one's own health (`player_ems.rs`).
                ems::main_rows(&rp, &mut out);
                out.extend(gov::main_rows(rp));
                out.push(Row { icon: "info", sub: sub("rp.howto.sub"), ..row(t("rp.howto"), "", Kind::Go(Page::HowTo)) });
            }
            out.extend([
                Row {
                    dim: from(&[SPAWN_CAR, SPAWN_AIR]).is_none(),
                    icon: "car",
                    sub: sub("player.transport.sub"),
                    head: Some(t("player.group.buy").to_owned()),
                    ..row(t("player.transport"), from_text(&[SPAWN_CAR, SPAWN_AIR]), Kind::Go(Page::Transport))
                },
                Row {
                    dim: from(&[TELEPORT_PLACE, TELEPORT_WAYPOINT]).is_none(),
                    icon: "pin",
                    sub: sub("player.teleport.sub"),
                    ..row(t("player.teleport"), from_text(&[TELEPORT_PLACE, TELEPORT_WAYPOINT]), Kind::Go(Page::Teleport))
                },
                Row { icon: "shirt", sub: sub("player.character.sub"), ..row(t("player.character"), "", Kind::Go(Page::Character)) },
                Row {
                    icon: "wallet",
                    sub: sub("player.balance.sub"),
                    ..row(t("player.balance"), a.mur_tokens.map_or_else(|| "—".to_owned(), |n| format!("{n} ◆")), Kind::Go(Page::Balance))
                },
                Row {
                    icon: "users",
                    head: Some(t("player.group.server").to_owned()),
                    ..row(t("player.players"), lobby.online().to_string(), Kind::Go(Page::Players))
                },
                Row { icon: "book", ..row(t("player.rules"), "", Kind::Go(Page::Rules)) },
                Row { icon: "flag", ..row(t("player.report"), "", Kind::Go(Page::ReportWho)) },
                Row { icon: "sliders", ..row(t("player.settings"), "F10", Kind::Settings) },
            ]);
            if a.admin() {
                let open = lobby.admin.as_ref().map_or(0, |p| p.reports_open);
                let value = if open > 0 { larp_core::i18n::format("admin.reports.open", &[&open]) } else { String::new() };
                out.push(Row { icon: "users", ..row(t("admin.panel"), value, Kind::Go(Page::Admin)) });
                out.push(Row { icon: "shield", toggle: Some(a.admin_mode), ..row(t("player.admin"), "", Kind::Admin) });
            }
            out.push(Row { icon: "logout", rule_above: true, ..row(t("player.leave"), "", Kind::Leave) });
            out
        }
        Page::Transport => {
            let (list, item) = if m.air { (&m.perks.air, SPAWN_AIR) } else { (&m.perks.car, SPAWN_CAR) };
            let mut out = Vec::new();
            if let Some(b) = m.bought.iter().rev().find(|b| b.item == item) {
                let label = larp_core::i18n::format("player.again", &[&b.title]).trim_start_matches("↻ ").to_owned();
                let sub = larp_core::i18n::format("player.again.at", &[&b.at]);
                out.push(Row { icon: "repeat", ..perk_row(label, item, b.arg.clone(), b.title.clone(), String::new(), sub, a) });
            }
            let group = picked_group(m, list);
            for p in shown(list, &m.search, group.as_deref()) {
                out.push(perk_row(p.title.clone(), item, p.id.clone(), p.title.clone(), p.category.clone(), p.category.clone(), a));
            }
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t(if m.search.is_empty() { "player.list.empty" } else { "player.list.nothing" }), "", Kind::Info) });
            }
            out
        }
        Page::Teleport => {
            // Back to the spawn point first: free, for a bad place to be in.
            let mut out = vec![Row {
                icon: "door",
                sub: t("player.spawn.sub").to_owned(),
                ..row(t("player.spawn"), t("player.spawn.value"), Kind::SpawnPoint)
            }];
            let mut mark = priced(Row { icon: "map", sub: t("player.waypoint.sub").to_owned(), ..row(t("player.waypoint"), "", Kind::Waypoint) }, a, TELEPORT_WAYPOINT);
            if mark.reason.is_none() && !a.waypoint {
                mark.dim = true;
                mark.reason = Some(t("player.refused.no_waypoint").to_owned());
            }
            out.push(mark);
            if let Some(b) = m.bought.iter().rev().find(|b| b.item == TELEPORT_PLACE) {
                let label = larp_core::i18n::format("player.again", &[&b.title]).trim_start_matches("↻ ").to_owned();
                let sub = larp_core::i18n::format("player.again.at", &[&b.at]);
                out.push(Row { icon: "repeat", ..perk_row(label, TELEPORT_PLACE, b.arg.clone(), b.title.clone(), String::new(), sub, a) });
            }
            let group = picked_group(m, &m.perks.place);
            for p in shown(&m.perks.place, &m.search, group.as_deref()) {
                out.push(perk_row(p.title.clone(), TELEPORT_PLACE, p.id.clone(), p.title.clone(), p.category.clone(), p.category.clone(), a));
            }
            if !m.search.is_empty() && out.len() == 2 {
                out.push(Row { dim: true, ..row(t("player.list.nothing"), "", Kind::Info) });
            }
            out
        }
        Page::Character => {
            let items = if a.preview { [Item::Editor, Item::Keep, Item::Cancel].to_vec() } else { [Item::Editor, Item::SaveCharacter].to_vec() };
            let mut out: Vec<Row> = items
                .into_iter()
                .filter_map(|item| welcome::row(item, a, &welcome::Page::default()).map(|(label, value, dim, pending)| Row { dim, pending, ..row(label, value, Kind::Welcome(item)) }))
                .collect();
            // Jason <-> Lucia, after the look's rows.
            out.push(Row { rule_above: true, ..lead_row(a) });
            // The looks this account saved, worn again for free, on a server that keeps them.
            out.extend(look_rows(a));
            out
        }
        Page::Balance => {
            let mut out = Vec::new();
            // What may still be spent today (MurCHAT's daily limit), when the server says.
            if let Some(n) = a.daily_left {
                out.push(Row { icon: "clock", ..row(larp_core::i18n::format("player.daily_left", &[&n]), "", Kind::Info) });
            }
            // «Купить $»: what the server's shop sells of it.
            let mut head = Some(t("player.money.head").to_owned());
            for (item, amount) in MONEY {
                if a.price(item).is_none() {
                    continue;
                }
                let title = format!("$ {}", grouped(amount));
                let sub = if item == MONEY_BEST { t("player.money.best").to_owned() } else { t("player.money.sub").to_owned() };
                out.push(Row { head: head.take(), ..perk_row(title.clone(), item, String::new(), title, String::new(), sub, a) });
            }
            out.push(Row { icon: "wallet", rule_above: head.is_none(), ..row(t("player.refill"), t("player.refill.value"), Kind::Refill) });
            let mut first = true;
            for b in m.bought.iter().rev().take(10) {
                out.push(Row { rule_above: first, ..row(format!("{} · {} ◆", b.title, b.price), b.at.clone(), Kind::Info) });
                first = false;
            }
            if m.bought.is_empty() {
                out.push(Row { dim: true, rule_above: true, ..row(t("player.bought.none"), "", Kind::Info) });
            }
            out
        }
        Page::Players => {
            let mut out = Vec::new();
            let me = if lobby.me.is_empty() { a.signed_in.clone() } else { lobby.me.clone() };
            out.push(row(me, t("player.players.you"), Kind::Info));
            for m in &others {
                out.push(Row {
                    pending: m.state == "connecting" || m.state == "lost",
                    dim: m.state == "left",
                    ..row(m.name.clone(), linkomods::member_state(&m.state), Kind::Player(m.name.clone()))
                });
            }
            out
        }
        Page::Rules => {
            let mut out = Vec::new();
            if !a.motd.is_empty() {
                out.push(row(a.motd.clone(), "", Kind::Info));
            }
            // An RP server's rules come with its pack: each title, then what it means (the
            // server's own then are only their titles, see `linkomods::rp_pack_rules`).
            let pack = if lobby.rp.is_some() { linkomods::rp_rules() } else { Vec::new() };
            for (i, (title, text)) in pack.iter().enumerate() {
                let line = if text.is_empty() { format!("{}. {title}", i + 1) } else { format!("{}. {title} — {text}", i + 1) };
                out.push(row(line, "", Kind::Info));
            }
            if pack.is_empty() {
                for (i, r) in a.rules.iter().enumerate() {
                    out.push(row(format!("{}. {r}", i + 1), "", Kind::Info));
                }
            }
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("player.rules.none"), "", Kind::Info) });
            }
            out
        }
        Page::ReportWho => {
            let mut out: Vec<Row> = others
                .iter()
                .filter(|m| m.state != "left")
                .map(|m| row(m.name.clone(), t("player.report.pick"), Kind::Player(m.name.clone())))
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("player.report.nobody"), "", Kind::Info) });
            }
            out
        }
        Page::ReportWhy => REASONS.iter().map(|(key, _)| row(t(key), m.who.clone().unwrap_or_default(), Kind::Reason(key))).collect(),
        Page::Admin | Page::AdminPlayers | Page::AdminPlayer | Page::AdminReports | Page::AdminReport => admin_rows(m, lobby),
        Page::Money | Page::GiveWho | Page::Documents | Page::ReviveWho | Page::Job | Page::ShowWho => {
            rp_rows(m, lobby.rp.as_ref().cloned().unwrap_or_default())
        }
        Page::Taxi | Page::Faction | Page::Member | Page::InviteWho | Page::Homes | Page::HomeDays | Page::Phone | Page::Contact | Page::Write | Page::Calls => {
            life_rows(m, lobby, &lobby.rp.as_ref().cloned().unwrap_or_default())
        }
        Page::Property | Page::PropertyOne | Page::Owned | Page::Garage | Page::Vehicle | Page::Places | Page::HowTo | Page::CarShop => {
            city_rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default())
        }
        Page::Voice(view) => voice::rows(view, m, lobby),
        Page::Crime(view) => crime::rows(view, &lobby.rp.as_ref().cloned().unwrap_or_default()),
        Page::Election | Page::Mayor | Page::Exam | Page::Arrest | Page::Lawyer | Page::LawyerCall | Page::Suspects | Page::Case => {
            law_rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default())
        }
        Page::Progress | Page::Orders | Page::Mechanic | Page::Rate => work_rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default()),
        Page::Businesses | Page::Business | Page::Good | Page::BizManage | Page::BizAmount | Page::BizGood | Page::BizStaff | Page::BizLog | Page::Inventory | Page::Supply => {
            biz_rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default())
        }
        Page::Careers
        | Page::Career
        | Page::Services
        | Page::Service
        | Page::MyApply
        | Page::Applications
        | Page::Application
        | Page::InterviewWhen
        | Page::InterviewWhere => newcomer::rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default()),
        Page::News | Page::NewsItem | Page::AdCat | Page::NewsDesk | Page::AdOne | Page::Bank | Page::Loan | Page::Savings | Page::Work | Page::WorkCall | Page::Nav => {
            citylife::rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default())
        }
        Page::Police(view) => police::rows(view, &lobby.rp.as_ref().cloned().unwrap_or_default()),
        Page::Dept(view) => dept::rows(view, &lobby.rp.as_ref().cloned().unwrap_or_default(), m.dept_pick.as_ref()),
        Page::House(view) => house::rows(view, m, &lobby.rp.as_ref().cloned().unwrap_or_default()),
        Page::FineWho => fine::who_rows(&lobby.rp.as_ref().cloned().unwrap_or_default()),
        Page::Fine => fine::rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default()),
        Page::Employer => employer::rows(&lobby.rp.as_ref().cloned().unwrap_or_default()),
        Page::Complaints | Page::Complaint | Page::ComplaintNew | Page::ComplaintStats => {
            complaints::rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default())
        }
        Page::Ems | Page::EmsStatus | Page::EmsCall | Page::EmsPatient | Page::EmsReports | Page::Health => {
            ems::rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default())
        }
        Page::City | Page::CityBudget | Page::CityLaws | Page::CityLaw | Page::CityRule | Page::Court | Page::CourtCase | Page::CourtVerdict | Page::CourtForm | Page::Papers => {
            gov::rows(m, &lobby.rp.as_ref().cloned().unwrap_or_default())
        }
    }
}

/// `tf` of the menu: a text with its arguments put in.
fn tf(key: &str, args: &[&dyn std::fmt::Display]) -> String {
    larp_core::i18n::format(key, args)
}

/// An entry of the money's log in the player's words: what it was, and its line under.
fn log_words(l: &linkomods::RpLog) -> (String, String) {
    let out = l.delta < 0;
    // The other side: its name when the server gives one, else the account's number as written.
    let number = l.other.chars().count() == 6 && l.other.chars().all(|c| c.is_ascii_digit());
    // The server's own ids (`char:17`, `account:1`) are no words for the player.
    let raw = if l.other.starts_with("char:") || l.other.starts_with("account:") { "" } else { l.other.as_str() };
    let other = match (l.other_name.is_empty(), number) {
        (false, true) => format!("{} ({})", l.other_name, super::rp::passport_text(&l.other)),
        (false, false) => l.other_name.clone(),
        (true, true) => super::rp::passport_text(&l.other),
        (true, false) => raw.to_owned(),
    };
    let other = if other.is_empty() { t("rp.log.someone").to_owned() } else { other };
    let what = match (l.reason.as_str(), out) {
        ("transfer", true) => tf("rp.log.transfer_out", &[&other]),
        ("transfer", false) => tf("rp.log.transfer_in", &[&other]),
        ("give_cash" | "give", true) => tf("rp.log.give_out", &[&other]),
        ("give_cash" | "give", false) => tf("rp.log.give_in", &[&other]),
        ("deposit", _) => t("rp.log.deposit").to_owned(),
        ("withdraw", _) => t("rp.log.withdraw").to_owned(),
        // The server's codes (LinkoArts-Server money.rs): a medic's raising is `revive`.
        ("revive", _) => t("rp.log.medic").to_owned(),
        ("medic" | "hospital" | "shop" | "reward" | "admin" | "start" | "tokens" | "salary" | "fine" | "from_account" | "to_character" | "spent" | "money", _) => {
            t(&format!("rp.log.{}", l.reason)).to_owned()
        }
        (code, _) => log_word(code).map_or_else(|| tf("rp.log.other", &[&code]), |key| t(key).to_owned()),
    };
    let acct = t(if l.acct == "bank" { "rp.money.bank" } else { "rp.money.cash" });
    let mut under = vec![acct.to_owned()];
    if l.at > 0 {
        under.push(when(l.at));
    }
    if let Some(after) = l.after {
        under.push(tf("rp.log.after", &[&grouped(after)]));
    }
    (what, under.join(" · "))
}

/// A unix time as the player's clock says it: `14:32` today, `12.12 14:32` before.
fn when(at: u64) -> String {
    let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_secs());
    let local = |u: u64| u.saturating_add_signed(local_offset());
    let (at_l, now_l) = (local(at), local(now));
    let hm = format!("{:02}:{:02}", at_l % 86_400 / 3600, at_l % 3600 / 60);
    if at_l / 86_400 == now_l / 86_400 {
        return hm;
    }
    // The day and month of a day number (days since 1970-01-01), the civil calendar's way.
    let z = (at_l / 86_400) as i64 + 719_468;
    let era = z.div_euclid(146_097);
    let doe = z - era * 146_097;
    let yoe = (doe - doe / 1460 + doe / 36_524 - doe / 146_096) / 365;
    let doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    let mp = (5 * doy + 2) / 153;
    let d = doy - (153 * mp + 2) / 5 + 1;
    let m = if mp < 10 { mp + 3 } else { mp - 9 };
    format!("{d:02}.{m:02} {hm}")
}

/// How far the player's clock is from UTC, in seconds.
#[cfg(windows)]
fn local_offset() -> i64 {
    use windows_sys::Win32::System::SystemInformation::{GetLocalTime, GetSystemTime};
    // SAFETY: fill the structs, which are ours.
    let (local, utc) = unsafe {
        let mut l = std::mem::zeroed::<windows_sys::Win32::Foundation::SYSTEMTIME>();
        let mut u = std::mem::zeroed::<windows_sys::Win32::Foundation::SYSTEMTIME>();
        GetLocalTime(&mut l);
        GetSystemTime(&mut u);
        (l, u)
    };
    let minutes = |s: &windows_sys::Win32::Foundation::SYSTEMTIME| i64::from(s.wDay) * 1440 + i64::from(s.wHour) * 60 + i64::from(s.wMinute);
    let mut diff = minutes(&local) - minutes(&utc);
    // Across the end of a month: the day numbers jump.
    if diff > 14 * 60 {
        diff -= minutes(&local) / 1440 * 1440 - minutes(&utc) / 1440 * 1440 - 1440;
    } else if diff < -14 * 60 {
        diff += minutes(&utc) / 1440 * 1440 - minutes(&local) / 1440 * 1440 - 1440;
    }
    // Rounded to a quarter of an hour (the seconds between the two calls).
    (diff as f64 / 15.0).round() as i64 * 15 * 60
}

#[cfg(not(windows))]
fn local_offset() -> i64 {
    0
}

/// The rows of an RP server's pages: «Деньги», whom to hand cash to, «Документы».
fn rp_rows(m: &Menu, rp: Rp) -> Vec<Row> {
    match m.page {
        Page::Money => {
            let mut out = vec![
                Row { icon: "users", sub: t("rp.give.sub").to_owned(), ..row(t("rp.give"), "", Kind::Go(Page::GiveWho)) },
                Row {
                    icon: "arrow",
                    sub: rp.transfer_left.map_or_else(|| t("rp.transfer.sub").to_owned(), |n| tf("rp.transfer.sub_left", &[&grouped(n)])),
                    ..row(t("rp.transfer"), "", Kind::Transfer)
                },
                Row { icon: "building", sub: t("rp.deposit.sub").to_owned(), ..row(t("rp.deposit"), "", Kind::Deposit) },
                Row { icon: "wallet", sub: t("rp.withdraw.sub").to_owned(), ..row(t("rp.withdraw"), "", Kind::Withdraw) },
            ];
            out.extend(citylife::money_rows(&rp));
            let mut head = Some(t("rp.log.head").to_owned());
            for l in rp.log.iter().rev() {
                let (what, under) = log_words(l);
                let value = if l.delta < 0 { format!("− $ {}", grouped(-l.delta)) } else { format!("+ $ {}", grouped(l.delta)) };
                out.push(Row { sub: under, head: head.take(), value_tone: Some(if l.delta < 0 { BAD } else { OK }), ..row(what, value, Kind::Info) });
            }
            if let Some(head) = head {
                out.push(Row { dim: true, head: Some(head), ..row(t("rp.log.none"), "", Kind::Info) });
            }
            out
        }
        Page::GiveWho => {
            // Those farther than 3 m are listed, dim, with why they cannot be handed cash.
            let mut out: Vec<Row> = rp
                .near
                .iter()
                .map(|n| {
                    let far = n.dist.is_some_and(|d| d > GIVE_NEAR);
                    let dist = n.dist.map_or_else(String::new, |d| tf("rp.give.dist", &[&format!("{d:.0}")]));
                    let kind = if far { Kind::Info } else { Kind::GiveTo(n.uid.clone(), n.name.clone()) };
                    Row { icon: "user", dim: far, reason: far.then(|| t("rp.give.far").to_owned()), ..row(n.name.clone(), dist, kind) }
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.give.nobody"), "", Kind::Info) });
            }
            out
        }
        Page::ReviveWho => {
            // Those lying unconscious (all of them from a mod that does not say); within 3 m they
            // may be raised.
            let mut out: Vec<Row> = rp
                .near
                .iter()
                .filter(|n| n.down != Some(false))
                .map(|n| {
                    let far = n.dist.is_some_and(|d| d > GIVE_NEAR);
                    let dist = n.dist.map_or_else(String::new, |d| tf("rp.give.dist", &[&format!("{d:.0}")]));
                    let kind = if far { Kind::Info } else { Kind::Revive(n.uid.clone(), n.name.clone()) };
                    Row { icon: "cross", dim: far, reason: far.then(|| t("rp.give.far").to_owned()), ..row(n.name.clone(), dist, kind) }
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.revive.nobody"), "", Kind::Info) });
            }
            if rp.downed {
                out.insert(0, Row { dim: true, ..row(t("rp.refused.not_alive"), "", Kind::Info) });
            }
            out.push(Row { dim: true, rule_above: true, ..row(t("rp.revive.about"), "", Kind::Info) });
            out
        }
        Page::Documents => {
            // The passport itself is the card above the rows.
            let mut out = vec![
                row(t("rp.created.text"), "", Kind::Info),
                Row { icon: "users", sub: t("rp.show.sub").to_owned(), ..row(t("rp.show"), "", Kind::Go(Page::ShowWho)) },
            ];
            out.extend(paper_rows(&rp));
            out
        }
        Page::ShowWho => {
            let mut out: Vec<Row> = rp
                .near
                .iter()
                .map(|n| {
                    let far = n.dist.is_some_and(|d| d > SHOW_NEAR);
                    let dist = n.dist.map_or_else(String::new, |d| tf("rp.give.dist", &[&format!("{d:.0}")]));
                    let kind = if far {
                        Kind::Info
                    } else {
                        Kind::RpAct {
                            cmd: "rp_show_passport",
                            keys: vec![("uid", n.uid.clone())],
                            cost: false,
                            done: tf("rp.show.done", &[&n.name]),
                        }
                    };
                    Row { icon: "user", dim: far, reason: far.then(|| t("rp.give.far").to_owned()), ..row(n.name.clone(), dist, kind) }
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.give.nobody"), "", Kind::Info) });
            }
            out
        }
        Page::Job => job_rows(&rp),
        _ => Vec::new(),
    }
}

/// The most characters of an SMS or a call (the server takes 300).
const WRITE_MOST: usize = 300;

/// How near another player must be to be shown the passport (the server's `reach_m` is 5).
const SHOW_NEAR: f32 = 5.0;

/// How long a row that costs money waits for its second press.
const PAY_AGAIN: Duration = Duration::from_secs(5);

/// «Работа»: on a shift, where to go, the order (fragile, urgent, the speed), what is gathered,
/// the route, what it pays, what it earned and the hour's room, the level, the orders to take
/// instead, the work vehicle, a mechanic's calls, and «Закончить смену»; off it, the jobs the
/// server offers with the level at each, and the experience.
fn job_rows(rp: &Rp) -> Vec<Row> {
    let j = &rp.job;
    let mut out = Vec::new();
    if j.active {
        let title = if j.title.is_empty() { j.id.clone() } else { j.title.clone() };
        let dist = j.dist_m.map_or_else(String::new, |d| tf("rp.give.dist", &[&d]));
        out.push(Row { head: Some(title), icon: "info", value_tone: Some(ACCENT_FG), ..row(job_hint(j), dist, Kind::Info) });
        out.push(Row { icon: "pin", ..row(t("rp.job.point"), j.point.clone(), Kind::Info) });
        // The order under way (rp-civil-jobs): fragile and its knocks, the speed not to pass, the
        // time left of an urgent one.
        if !j.order_title.is_empty() {
            let mut sub = Vec::new();
            match (j.fragile, j.crashes.filter(|c| *c > 0)) {
                (true, Some(c)) => sub.push(tf("rp.job.fragile_crashes", &[&c])),
                (true, None) => sub.push(t("rp.job.fragile").to_owned()),
                (false, Some(c)) => sub.push(tf("rp.job.crashes", &[&c])),
                (false, None) => {}
            }
            if let Some(l) = j.limit_kmh {
                sub.push(tf("rp.job.limit", &[&l]));
            }
            let (value, tone) = match j.urgent_left_s {
                Some(s) => (tf("rp.job.urgent_left", &[&left_text(s)]), Some(if s <= 60 { BAD } else { WARN })),
                None => (String::new(), None),
            };
            out.push(Row { icon: "flag", sub: sub.join(" · "), value_tone: tone, ..row(tf("rp.job.order", &[&j.order_title]), value, Kind::Info) });
        }
        if let Some(batch) = j.batch {
            out.push(Row { icon: "check", ..row(t("rp.job.carried"), tf("rp.job.of", &[&j.carried.unwrap_or(0), &batch]), Kind::Info) });
        }
        if let Some(p) = j.pending.filter(|p| *p > 0) {
            out.push(row(t("rp.job.pending"), format!("$ {}", grouped(p)), Kind::Info));
        }
        if !j.route_title.is_empty() {
            let stop = match (j.route_stop, j.route_stops) {
                (Some(n), Some(of)) => tf("rp.job.stop_of", &[&n, &of]),
                _ => String::new(),
            };
            out.push(Row { icon: "map", ..row(tf("rp.job.route", &[&j.route_title]), stop, Kind::Info) });
        }
        if let Some(pay) = j.pay {
            out.push(row(t("rp.job.pay"), format!("$ {}", grouped(pay)), Kind::Info));
        }
        out.push(row(
            t("rp.job.earned"),
            tf("rp.job.earned_value", &[&grouped(j.earned.unwrap_or(0)), &j.deliveries.unwrap_or(0)]),
            Kind::Info,
        ));
        if let Some(left) = j.hour_left {
            out.push(Row { dim: left <= 0, ..row(t("rp.job.hour_left"), format!("$ {}", grouped(left.max(0))), Kind::Info) });
        }
        // The level and what to take instead: only from a mod that writes the new keys.
        if let Some(level) = j.level {
            let rating = j.rating.map(|r| (r, 0));
            out.push(Row { icon: "sliders", rule_above: true, ..level_row(level, j.xp.unwrap_or(0), j.next_xp, j.bonus_pct.unwrap_or(0), rating, Vec::new(), Kind::Go(Page::Progress)) });
            out.push(Row { icon: "book", sub: t("rp.orders.sub").to_owned(), ..row(t("rp.orders"), "", Kind::Go(Page::Orders)) });
        }
        if !j.vehicle.is_empty() {
            out.push(Row { icon: "car", sub: t("rp.job.vehicle.sub").to_owned(), ..row(t("rp.job.vehicle"), j.vehicle_name.clone(), act("rp_job_vehicle", Vec::new(), true, t("rp.job.vehicle.done").to_owned())) });
        }
        if j.id == "mechanic" {
            let calls = if rp.mech_calls.is_empty() { String::new() } else { tf("rp.mech.calls_count", &[&rp.mech_calls.len()]) };
            out.push(Row { icon: "wrench", ..row(t("rp.mech.calls"), calls, Kind::Go(Page::Mechanic)) });
        }
        out.extend(supply_row(rp));
        out.extend(employer::skip_row(rp));
        out.push(Row {
            icon: "logout",
            rule_above: true,
            ..row(t("rp.job.stop"), "", Kind::RpAct { cmd: "rp_job_stop", keys: Vec::new(), cost: false, done: t("rp.job.stopped").to_owned() })
        });
        out.extend(employer::hired_rows(rp));
        return out;
    }
    let mut head = Some(t("rp.job.head").to_owned());
    for k in &rp.job_kinds {
        let title = if k.title.is_empty() { k.id.clone() } else { k.title.clone() };
        // The level at it, when the mod wrote the experience; the licence it needs and is not held.
        let w = rp.work.iter().find(|w| w.job == k.id);
        let sub = w.map_or_else(
            || t("rp.job.start.sub").to_owned(),
            |w| {
                let mut parts = vec![tf("rp.work.level", &[&w.level])];
                if w.bonus_pct > 0 {
                    parts.push(tf("rp.work.bonus", &[&w.bonus_pct]));
                }
                if let Some(r) = w.rating {
                    parts.push(rating_text(r, 0));
                }
                parts.join(" · ")
            },
        );
        let reason = w.filter(|w| w.has_licence == Some(false)).map(|w| tf("rp.work.need", &[&licence_names(rp, w)]));
        out.push(Row {
            icon: job_icon(&k.id),
            head: head.take(),
            sub,
            reason,
            ..row(
                title.clone(),
                t("rp.job.start"),
                Kind::RpAct { cmd: "rp_job_start", keys: vec![("job", k.id.clone())], cost: false, done: tf("rp.job.started", &[&title]) },
            )
        });
    }
    // The taxi's line, when the jobs do not list the taxi (starting it is going on the line).
    if rp.taxi.offered && !rp.job_kinds.iter().any(|k| k.id == "taxi") {
        out.push(Row {
            icon: "car",
            head: head.take(),
            sub: t("rp.taxi.driver.sub").to_owned(),
            toggle: Some(rp.taxi.duty),
            ..row(t("rp.taxi.driver"), "", Kind::Go(Page::Taxi))
        });
    }
    if out.is_empty() {
        out.push(Row { dim: true, ..row(t("rp.job.none"), "", Kind::Info) });
    }
    if !rp.work.is_empty() {
        out.push(Row { icon: "sliders", rule_above: true, sub: t("rp.work.sub").to_owned(), ..row(t("rp.work"), "", Kind::Go(Page::Progress)) });
    }
    out.extend(supply_row(rp));
    out.extend(employer::hired_rows(rp));
    if let Some(ended) = j.earned.filter(|_| !j.active) {
        out.push(Row { dim: true, rule_above: true, ..row(t("rp.job.last"), format!("$ {}", grouped(ended)), Kind::Info) });
    }
    out
}

/// «Поставки для бизнесов» on «Работа», on a server with businesses: a trucker's hauls to them.
fn supply_row(rp: &Rp) -> Option<Row> {
    let value = if rp.supply_mine.is_empty() { String::new() } else { t("rp.supply.hauling").to_owned() };
    rp.business.then(|| Row { icon: "building", sub: t("rp.supply.sub").to_owned(), value_tone: Some(ACCENT_FG), ..row(t("rp.supply"), value, Kind::Go(Page::Supply)) })
}

/// What to do next on the shift: the mod's words, or F10's by `job_step` (to the mark, the key to
/// hold in the circle, back for another, wait).
fn job_hint(j: &linkomods::RpJob) -> String {
    if !j.hint.is_empty() {
        return j.hint.clone();
    }
    let key = if j.key.is_empty() { "E" } else { j.key.as_str() };
    match j.step.as_str() {
        "go" if !j.point.is_empty() => tf("rp.job.hint.go_to", &[&j.point]),
        "go" => t("rp.job.hint.go").to_owned(),
        "hold" => tf("rp.job.hint.hold", &[&key]),
        "stop" => t("rp.job.hint.stop").to_owned(),
        "back" => t("rp.job.hint.back").to_owned(),
        "wait" => t("rp.job.hint.wait").to_owned(),
        _ => tf("rp.job.hint.any", &[&key]),
    }
}

/// The taxi's tariffs (rp-civil-jobs): the fare ×1, ×1.5, ×2.2.
const TARIFFS: [&str; 3] = ["economy", "comfort", "business"];

/// The tips one may leave with a rating, pressed in turn (the server takes up to $ 1 000).
const TIPS: [i64; 6] = [0, 20, 50, 100, 200, 500];

/// Whether «Механик» is on the first page: the server has the job, or a call is under way.
fn has_mechanic(rp: &Rp) -> bool {
    rp.job_kinds.iter().any(|k| k.id == "mechanic") || rp.mech.is_some() || !rp.mech_calls.is_empty()
}

/// On a mechanic's shift.
fn mechanic_on(rp: &Rp) -> bool {
    rp.job.active && rp.job.id == "mechanic"
}

/// A call to a mechanic under way: waiting, accepted, towing.
fn mech_live(rp: &Rp) -> Option<&linkomods::RpMech> {
    rp.mech.as_ref().filter(|x| matches!(x.state.as_str(), "waiting" | "accepted" | "towing"))
}

/// This player is the call's mechanic: as the mod says, else a mechanic on shift is.
fn mech_mine(rp: &Rp, x: &linkomods::RpMech) -> bool {
    if x.role.is_empty() { mechanic_on(rp) } else { x.role == "mechanic" }
}

/// The mechanic's row on the first page: the call under way, or a mechanic's open calls.
fn mech_state_text(rp: &Rp) -> String {
    if let Some(x) = mech_live(rp) {
        return t(&format!("rp.mech.state.{}", x.state)).to_owned();
    }
    if mechanic_on(rp) && !rp.mech_calls.is_empty() {
        return tf("rp.mech.calls_count", &[&rp.mech_calls.len()]);
    }
    String::new()
}

/// A mechanic's call by its kind: repair or tow.
fn mech_kind_text(kind: &str) -> String {
    t(if kind == "tow" { "rp.mech.tow" } else { "rp.mech.repair" }).to_owned()
}

/// A job's icon on its row.
fn job_icon(job: &str) -> &'static str {
    match job {
        "pilot" => "plane",
        "fisher" => "anchor",
        "mechanic" => "wrench",
        "courier" | "trucker" | "bus" | "garbage" | "collector" | "taxi" => "car",
        _ => "building",
    }
}

/// A rating in stars, with how many rated when it is said: «★ 4.6 (12)».
fn rating_text(r: f32, n: i64) -> String {
    if n > 0 { format!("★ {r:.1} ({n})") } else { format!("★ {r:.1}") }
}

/// How far into the level the experience is (0–1): levels come every `next_xp / level`; `None` at
/// the last level.
fn xp_share(level: i64, xp: i64, next: Option<i64>) -> Option<f32> {
    let level = level.max(1);
    let per = next? / level;
    if per <= 0 {
        return None;
    }
    Some(((xp - per * (level - 1)) as f32 / per as f32).clamp(0.0, 1.0))
}

/// A job's level as a row: «Уровень 2», the experience to the next with its bar, and under it the
/// pay's bonus, the rating and what else is said.
fn level_row(level: i64, xp: i64, next: Option<i64>, bonus: i64, rating: Option<(f32, i64)>, extra: Vec<String>, kind: Kind) -> Row {
    let mut sub = Vec::new();
    if bonus > 0 {
        sub.push(tf("rp.work.bonus", &[&bonus]));
    }
    if let Some((r, n)) = rating {
        sub.push(rating_text(r, n));
    }
    sub.extend(extra);
    let value = match next {
        Some(n) => tf("rp.work.xp", &[&xp, &n]),
        None => t("rp.work.max").to_owned(),
    };
    Row { bar: Some(xp_share(level, xp, next).unwrap_or(1.0)), sub: sub.join(" · "), ..row(tf("rp.work.level", &[&level]), value, kind) }
}

/// The licence and the profession's test a job needs, in words.
fn licence_names(rp: &Rp, w: &linkomods::RpWork) -> String {
    let mut out = Vec::new();
    for kind in [&w.licence, &w.profession].into_iter().filter(|k| !k.is_empty()) {
        let sold = rp.license_kinds.iter().find(|l| l.kind == *kind && !l.title.is_empty()).map(|l| l.title.clone());
        let name = sold.unwrap_or_else(|| {
            if ["car", "air", "weapon"].contains(&kind.as_str()) {
                t(&format!("rp.license.{kind}")).to_owned()
            } else {
                let job = rp.job_kinds.iter().find(|k| k.id == *kind && !k.title.is_empty()).map_or_else(|| kind.clone(), |k| k.title.clone());
                tf("rp.work.test", &[&job])
            }
        });
        out.push(name);
    }
    out.join(", ")
}

/// The rows of the experience, the orders, the mechanic and the rating (rp-civil-jobs).
fn work_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    // The lists come when asked for (each time the page opens): until then an empty one is not yet
    // the server's word.
    let empty = |none: &str| {
        let loading = m.list_asked.is_some_and(|at| at.elapsed() < LIST_WAIT);
        Row { dim: true, ..row(t(if loading { "rp.list.loading" } else { none }), "", Kind::Info) }
    };
    match m.page {
        Page::Progress => {
            let mut out = Vec::new();
            // The job under way first.
            let mut list: Vec<&linkomods::RpWork> = rp.work.iter().collect();
            list.sort_by_key(|w| !(rp.job.active && w.job == rp.job.id));
            for w in list {
                let title = if !w.title.is_empty() {
                    w.title.clone()
                } else {
                    rp.job_kinds.iter().find(|k| k.id == w.job && !k.title.is_empty()).map_or_else(|| w.job.clone(), |k| k.title.clone())
                };
                let head = if rp.job.active && w.job == rp.job.id { tf("rp.work.on_shift", &[&title]) } else { title };
                let mut extra = Vec::new();
                if w.orders > 0 {
                    extra.push(tf("rp.work.orders", &[&w.orders]));
                }
                if let Some(h) = w.hour_max {
                    extra.push(tf("rp.work.hour_max", &[&grouped(h)]));
                }
                let rating = w.rating.map(|r| (r, w.rating_n));
                out.push(Row { icon: job_icon(&w.job), head: Some(head), ..level_row(w.level, w.xp, w.next_xp, w.bonus_pct, rating, extra, Kind::Info) });
                if !w.kinds.is_empty() {
                    let open: Vec<&str> = w.kinds.iter().filter(|k| k.open).map(|k| k.title.as_str()).collect();
                    let shut: Vec<String> = w.kinds.iter().filter(|k| !k.open).map(|k| tf("rp.work.kind_from", &[&k.title, &k.level])).collect();
                    let label = if open.is_empty() { t("rp.work.kinds_none").to_owned() } else { tf("rp.work.kinds", &[&open.join(", ")]) };
                    out.push(Row { icon: "book", sub: shut.join(" · "), ..row(label, "", Kind::Info) });
                }
                if !w.vehicle.is_empty() || !w.next_vehicle.is_empty() {
                    let sub = match (w.next_vehicle.is_empty(), w.next_vehicle_level) {
                        (true, _) => String::new(),
                        (false, Some(l)) => tf("rp.work.next_vehicle_at", &[&l, &w.next_vehicle]),
                        (false, None) => tf("rp.work.next_vehicle", &[&w.next_vehicle]),
                    };
                    let now = if w.vehicle.is_empty() { t("rp.work.vehicle_none").to_owned() } else { w.vehicle.clone() };
                    out.push(Row { icon: "car", sub, ..row(t("rp.work.vehicle"), now, Kind::Info) });
                }
                if let Some(has) = w.has_licence.filter(|_| !w.licence.is_empty() || !w.profession.is_empty()) {
                    let value = t(if has { "rp.license.have" } else { "rp.work.licence_need" });
                    out.push(Row { icon: "card", value_tone: (!has).then_some(BAD), ..row(tf("rp.work.licence", &[&licence_names(rp, w)]), value, Kind::Info) });
                }
            }
            if out.is_empty() {
                out.push(empty("rp.work.none"));
            }
            out
        }
        Page::Orders => {
            let mut out = Vec::new();
            let level = rp.job.level;
            // Why one is shut: the level, or (the level reached) the rating.
            let shut = |need: i64, rating: Option<f32>| match (level, rating) {
                (Some(l), Some(r)) if l >= need => tf("rp.orders.from_rating", &[&format!("{r:.1}")]),
                _ => tf("rp.orders.from_level", &[&need]),
            };
            let mut head = Some(t("rp.orders.kinds").to_owned());
            for o in &rp.job_orders {
                let mut sub = Vec::new();
                if let Some(p) = o.mult_pct.filter(|p| *p != 100) {
                    sub.push(tf("rp.orders.mult", &[&p]));
                }
                if let Some(x) = o.xp {
                    sub.push(tf("rp.orders.xp", &[&x]));
                }
                if o.fragile {
                    sub.push(t("rp.job.fragile").to_owned());
                }
                if o.urgent {
                    sub.push(t("rp.orders.urgent").to_owned());
                }
                if let Some(l) = o.limit_kmh {
                    sub.push(tf("rp.job.limit", &[&l]));
                }
                let now = !o.kind.is_empty() && o.kind == rp.job.order;
                let (value, kind) = if now {
                    (t("rp.orders.current").to_owned(), Kind::Info)
                } else if o.open {
                    (t("rp.orders.take").to_owned(), act("rp_job_take", vec![("kind", o.kind.clone())], false, tf("rp.orders.taken", &[&o.title])))
                } else {
                    (shut(o.level, o.rating), Kind::Info)
                };
                out.push(Row { icon: "flag", head: head.take(), sub: sub.join(" · "), dim: !o.open && !now, value_tone: now.then_some(ACCENT_FG), ..row(o.title.clone(), value, kind) });
            }
            let mut head = Some(t("rp.orders.contracts").to_owned());
            for c in &rp.job_contracts {
                let mut sub = Vec::new();
                if !c.from_name.is_empty() || !c.to.is_empty() {
                    sub.push(tf("rp.orders.from_to", &[&c.from_name, &c.to]));
                }
                if !c.business.is_empty() {
                    sub.push(c.business.clone());
                }
                if let Some(s) = c.left_s {
                    sub.push(tf("rp.orders.left", &[&left_text(s)]));
                }
                let (value, kind) = if c.open {
                    (c.pay.map_or_else(|| t("rp.orders.take").to_owned(), |p| format!("$ {}", grouped(p))), act("rp_job_take", vec![("contract", c.id.clone())], false, tf("rp.orders.taken", &[&c.title])))
                } else {
                    (shut(c.level, None), Kind::Info)
                };
                out.push(Row { icon: "building", head: head.take(), sub: sub.join(" · "), dim: !c.open, ..row(c.title.clone(), value, kind) });
            }
            let mut head = Some(t("rp.orders.routes").to_owned());
            for x in &rp.job_routes {
                let sub = x.stops.map_or_else(String::new, |n| tf("rp.orders.stops", &[&n]));
                let now = !rp.job.route_title.is_empty() && x.title == rp.job.route_title;
                let (value, kind) = if now {
                    (t("rp.orders.current").to_owned(), Kind::Info)
                } else if x.open {
                    (t("rp.orders.take").to_owned(), act("rp_job_take", vec![("route", x.id.clone())], false, tf("rp.orders.taken", &[&x.title])))
                } else {
                    (shut(x.level, None), Kind::Info)
                };
                out.push(Row { icon: "map", head: head.take(), sub, dim: !x.open && !now, value_tone: now.then_some(ACCENT_FG), ..row(x.title.clone(), value, kind) });
            }
            if out.is_empty() {
                out.push(empty("rp.orders.none"));
            }
            // The list again; the work vehicle again (the second time for $).
            out.push(Row { icon: "repeat", rule_above: true, ..row(t("rp.orders.refresh"), "", Kind::Ask("rp_job_orders")) });
            out.push(Row { icon: "car", sub: t("rp.job.vehicle.sub").to_owned(), ..row(t("rp.job.vehicle.again"), rp.job.vehicle_name.clone(), act("rp_job_vehicle", Vec::new(), true, t("rp.job.vehicle.done").to_owned())) });
            out
        }
        Page::Mechanic => {
            let mut out = Vec::new();
            let live = mech_live(rp);
            if mechanic_on(rp) {
                // A mechanic on shift: the call taken, else the open calls to take.
                if let Some(x) = live.filter(|x| mech_mine(rp, x)) {
                    out.push(Row { icon: "wrench", head: Some(t("rp.mech.my_call").to_owned()), sub: x.vehicle.clone(), ..row(mech_kind_text(&x.kind), x.client.clone(), Kind::Info) });
                    if !x.message.is_empty() {
                        out.push(Row { dim: true, ..row(x.message.clone(), "", Kind::Info) });
                    }
                    out.push(Row { icon: "x", rule_above: true, ..row(t("rp.mech.drop"), "", act("rp_mech_cancel", Vec::new(), false, t("rp.mech.dropped").to_owned())) });
                    return out;
                }
                let mut head = Some(t("rp.mech.calls").to_owned());
                for c in &rp.mech_calls {
                    let who = if c.name.is_empty() { t("rp.mech.city").to_owned() } else { c.name.clone() };
                    let mut sub = vec![if c.title.is_empty() { mech_kind_text(&c.kind) } else { c.title.clone() }];
                    if c.npc {
                        sub.push(t("rp.mech.city").to_owned());
                    }
                    if !c.vehicle.is_empty() {
                        sub.push(c.vehicle.clone());
                    }
                    if let Some(f) = c.fee {
                        sub.push(format!("$ {}", grouped(f)));
                    }
                    if !c.text.is_empty() {
                        sub.push(c.text.clone());
                    }
                    let dist = c.dist_m.map_or_else(String::new, |d| tf("rp.give.dist", &[&d]));
                    let icon = if c.kind == "tow" { "car" } else { "wrench" };
                    out.push(Row { icon, head: head.take(), sub: sub.join(" · "), ..row(who.clone(), dist, act("rp_mech_accept", vec![("id", c.id.clone())], false, tf("rp.mech.accepted", &[&who]))) });
                }
                if let Some(head) = head {
                    out.push(Row { dim: true, head: Some(head), ..row(t("rp.mech.no_calls"), "", Kind::Info) });
                }
                return out;
            }
            // A client: the call under way and its cancel.
            if let Some(x) = live {
                let state = t(&format!("rp.mech.state.{}", x.state)).to_owned();
                out.push(Row { icon: "wrench", head: Some(t("rp.mech.my_call").to_owned()), value_tone: Some(ACCENT_FG), ..row(mech_kind_text(&x.kind), state, Kind::Info) });
                if !x.mechanic.is_empty() {
                    out.push(row(t("rp.mech.mechanic"), x.mechanic.clone(), Kind::Info));
                }
                if !x.vehicle.is_empty() {
                    out.push(row(t("rp.mech.vehicle"), x.vehicle.clone(), Kind::Info));
                }
                if let Some(f) = x.fee {
                    out.push(row(t("rp.mech.fee"), format!("$ {}", grouped(f)), Kind::Info));
                }
                if !x.message.is_empty() {
                    out.push(Row { dim: true, ..row(x.message.clone(), "", Kind::Info) });
                }
                out.push(Row { icon: "x", rule_above: true, ..row(t("rp.mech.cancel"), "", act("rp_mech_cancel", Vec::new(), false, t("rp.mech.cancelled").to_owned())) });
                return out;
            }
            // The last call done: rated once; what the server said of it.
            if let Some(x) = rp.mech.as_ref().filter(|x| matches!(x.state.as_str(), "done" | "cancelled")) {
                if x.state == "done" && x.rate && !mech_mine(rp, x) && !m.rated.contains(&format!("mechanic:{}", x.id)) {
                    out.push(Row { icon: "star", value_tone: Some(ACCENT_FG), ..row(t("rp.rate.mech"), x.mechanic.clone(), Kind::Rate("mechanic", x.id.clone(), x.mechanic.clone())) });
                }
                if !x.message.is_empty() {
                    out.push(Row { dim: true, ..row(x.message.clone(), "", Kind::Info) });
                }
            }
            // Call one: a repair where one stands, or a car of one's own towed to the garage.
            let repair = t("rp.mech.repair").to_owned();
            out.push(Row {
                icon: "wrench",
                head: Some(t("rp.mech.call").to_owned()),
                sub: t("rp.mech.repair.sub").to_owned(),
                ..row(repair.clone(), "", Kind::WriteTo(Write::Mech { kind: "repair", vehicle: String::new(), title: repair }))
            });
            let mut cars = 0;
            for v in rp.vehicles.iter().filter(|v| v.state == "out" || v.state == "impound") {
                cars += 1;
                let title = tf("rp.mech.tow_this", &[&v.name]);
                let state = t(if v.state == "impound" { "rp.garage.impound" } else { "rp.garage.out" });
                out.push(Row { icon: "car", sub: t("rp.mech.tow.sub").to_owned(), ..row(title.clone(), state, Kind::WriteTo(Write::Mech { kind: "tow", vehicle: v.id.clone(), title })) });
            }
            if cars == 0 {
                let tow = t("rp.mech.tow").to_owned();
                out.push(Row { icon: "car", sub: t("rp.mech.tow.sub").to_owned(), ..row(tow.clone(), "", Kind::WriteTo(Write::Mech { kind: "tow", vehicle: String::new(), title: tow })) });
            }
            out
        }
        Page::Rate => {
            let Some((job, id, who)) = &m.rate else { return Vec::new() };
            let mut out = vec![Row {
                head: Some(t(if *job == "taxi" { "rp.rate.taxi" } else { "rp.rate.mech" }).to_owned()),
                ..row(t(if *job == "taxi" { "rp.taxi.driver_name" } else { "rp.mech.mechanic" }), who.clone(), Kind::Info)
            }];
            let tip = if m.tip > 0 { format!("$ {}", grouped(m.tip)) } else { t("rp.rate.no_tip").to_owned() };
            out.push(Row { icon: "wallet", sub: t("rp.rate.tip.sub").to_owned(), ..row(t("rp.rate.tip"), tip, Kind::Tip) });
            let mut head = Some(t("rp.rate.stars_head").to_owned());
            for n in (1..=5usize).rev() {
                let keys = vec![("job", (*job).to_owned()), ("id", id.clone()), ("stars", n.to_string()), ("tip", m.tip.to_string())];
                out.push(Row { icon: "star", head: head.take(), ..row("★".repeat(n), tf("rp.rate.stars", &[&n]), act("rp_job_rate", keys, m.tip > 0, tf("rp.rate.done", &[&n]))) });
            }
            out
        }
        _ => Vec::new(),
    }
}

/// «Документы»' licences (held, or bought for $) and fines (paid for $), on a server that has them.
fn paper_rows(rp: &Rp) -> Vec<Row> {
    let mut out = Vec::new();
    let mut head = Some(t("rp.documents.licenses").to_owned());
    for l in &rp.license_kinds {
        let title = if l.title.is_empty() { t(&format!("rp.license.{}", l.kind)).to_owned() } else { l.title.clone() };
        let have = rp.licenses.contains(&l.kind);
        let r = if have {
            Row { icon: "card", dim: true, ..row(title, t("rp.license.have"), Kind::Info) }
        } else {
            let price = l.price.unwrap_or(0);
            // In $, on the value: the price chip (◆) is for tokens only.
            Row {
                icon: "card",
                ..row(
                    title.clone(),
                    format!("$ {}", grouped(price)),
                    Kind::RpAct { cmd: "rp_license_buy", keys: vec![("kind", l.kind.clone())], cost: true, done: tf("rp.license.bought", &[&title]) },
                )
            }
        };
        out.push(Row { head: head.take(), ..r });
    }
    if rp.license_kinds.is_empty() {
        out.push(Row { dim: true, rule_above: true, ..row(t("rp.documents.licenses"), t("rp.documents.licenses_none"), Kind::Info) });
    }
    if rp.fines_due.is_some() || !rp.fines.is_empty() {
        let mut head = Some(rp.fines_due.filter(|d| *d > 0).map_or_else(|| t("rp.fines.head").to_owned(), |d| tf("rp.fines.head_due", &[&grouped(d)])));
        for f in &rp.fines {
            let overdue = f.due_s.is_some_and(|s| s <= 0);
            let sub = if overdue { tf("rp.fines.overdue", &[&f.reason]) } else { f.reason.clone() };
            out.push(Row {
                icon: "flag",
                head: head.take(),
                sub,
                value_tone: Some(BAD),
                ..row(
                    tf("rp.fines.row", &[&grouped(f.amount)]),
                    t("rp.fines.pay"),
                    Kind::RpAct { cmd: "rp_fine_pay", keys: vec![("id", f.id.clone())], cost: true, done: tf("rp.fines.paid", &[&grouped(f.amount)]) },
                )
            });
        }
        if let Some(head) = head {
            out.push(Row { dim: true, head: Some(head), ..row(t("rp.fines.none"), "", Kind::Info) });
        }
    }
    out
}

/// The taxi's state in a few words, for the row on the first page.
fn taxi_state_text(x: &linkomods::RpTaxi) -> String {
    match x.state.as_str() {
        "waiting" => t("rp.taxi.state.waiting").to_owned(),
        "accepted" => t("rp.taxi.state.accepted").to_owned(),
        "riding" => t("rp.taxi.state.riding").to_owned(),
        _ if x.duty => t("rp.taxi.on_duty").to_owned(),
        _ => String::new(),
    }
}

fn act(cmd: &'static str, keys: Vec<(&'static str, String)>, cost: bool, done: String) -> Kind {
    Kind::RpAct { cmd, keys, cost, done }
}

/// The rows of the taxi, the faction, the homes and the phone.
fn life_rows(m: &Menu, lobby: &Lobby, rp: &Rp) -> Vec<Row> {
    let near = |cmd: &'static str, done_key: &'static str| -> Vec<Row> {
        let mut out: Vec<Row> = rp
            .near
            .iter()
            .map(|n| {
                let far = n.dist.is_some_and(|d| d > SHOW_NEAR);
                let dist = n.dist.map_or_else(String::new, |d| tf("rp.give.dist", &[&format!("{d:.0}")]));
                let kind = if far { Kind::Info } else { act(cmd, vec![("uid", n.uid.clone())], false, tf(done_key, &[&n.name])) };
                Row { icon: "user", dim: far, reason: far.then(|| t("rp.give.far").to_owned()), ..row(n.name.clone(), dist, kind) }
            })
            .collect();
        if out.is_empty() {
            out.push(Row { dim: true, ..row(t("rp.give.nobody"), "", Kind::Info) });
        }
        out
    };
    match m.page {
        Page::Taxi => {
            let x = &rp.taxi;
            let mut out = Vec::new();
            let riding = matches!(x.state.as_str(), "waiting" | "accepted" | "riding");
            if riding && x.role == "passenger" {
                out.push(Row { head: Some(t("rp.taxi.ride").to_owned()), ..row(t("rp.taxi.state"), taxi_state_text(x), Kind::Info) });
                if !x.other.is_empty() {
                    out.push(row(t("rp.taxi.driver_name"), x.other.clone(), Kind::Info));
                }
                if !x.tariff_title.is_empty() {
                    out.push(row(t("rp.taxi.tariff"), x.tariff_title.clone(), Kind::Info));
                }
                if let Some(f) = x.fare {
                    out.push(row(t("rp.taxi.fare"), format!("$ {}", grouped(f)), Kind::Info));
                }
                if x.state != "riding" {
                    out.push(Row { icon: "x", rule_above: true, ..row(t("rp.taxi.cancel"), "", act("rp_taxi_cancel", Vec::new(), false, t("rp.taxi.cancelled").to_owned())) });
                }
            } else if riding && x.role == "driver" {
                out.push(Row { head: Some(t("rp.taxi.ride").to_owned()), ..row(t("rp.taxi.passenger"), x.other.clone(), Kind::Info) });
                out.push(row(t("rp.taxi.state"), taxi_state_text(x), Kind::Info));
                if !x.tariff_title.is_empty() {
                    out.push(row(t("rp.taxi.tariff"), x.tariff_title.clone(), Kind::Info));
                }
                if let Some(f) = x.fare {
                    out.push(row(t("rp.taxi.fare"), format!("$ {}", grouped(f)), Kind::Info));
                }
                out.push(Row { icon: "check", rule_above: true, ..row(t("rp.taxi.end"), "", act("rp_taxi_end", Vec::new(), false, t("rp.taxi.ended").to_owned())) });
            } else {
                // A ride just over that the passenger may rate (rp-civil-jobs).
                if x.rate && x.role != "driver" && !x.id.is_empty() && !m.rated.contains(&format!("taxi:{}", x.id)) {
                    let who = x.other.clone();
                    out.push(Row { icon: "star", value_tone: Some(ACCENT_FG), ..row(t("rp.rate.taxi"), who.clone(), Kind::Rate("taxi", x.id.clone(), who)) });
                }
                if rp.job_kinds.iter().any(|k| k.id == "taxi") {
                    // A server with the taxi's tariffs: economy, comfort, business.
                    let mut head = Some(t("rp.taxi.call").to_owned());
                    for id in TARIFFS {
                        let title = t(&format!("rp.taxi.tariff.{id}")).to_owned();
                        out.push(Row {
                            icon: "car",
                            head: head.take(),
                            sub: t(&format!("rp.taxi.tariff.{id}.sub")).to_owned(),
                            ..row(title.clone(), "", act("rp_taxi_call", vec![("tariff", id.to_owned())], false, tf("rp.taxi.called_tariff", &[&title])))
                        });
                    }
                } else {
                    out.push(Row { icon: "car", sub: t("rp.taxi.call.sub").to_owned(), ..row(t("rp.taxi.call"), "", act("rp_taxi_call", Vec::new(), false, t("rp.taxi.called").to_owned())) });
                }
            }
            if !x.message.is_empty() {
                out.push(Row { dim: true, ..row(x.message.clone(), "", Kind::Info) });
            }
            // The driver's side: on duty or not, the car on the line, and the open calls.
            if x.duty && matches!(x.car.as_str(), "rent" | "own") {
                let paid = x.rent.filter(|r| x.car == "rent" && *r > 0).map_or_else(String::new, |r| format!("$ {}", grouped(r)));
                out.push(Row {
                    icon: "car",
                    rule_above: true,
                    sub: x.company.clone(),
                    ..row(t(if x.car == "rent" { "rp.taxi.car.rent" } else { "rp.taxi.car.own" }), paid, Kind::Info)
                });
            }
            out.push(Row {
                icon: "car",
                rule_above: true,
                head: Some(t("rp.taxi.driver").to_owned()),
                toggle: Some(x.duty),
                sub: t("rp.taxi.driver.sub").to_owned(),
                ..row(
                    t("rp.taxi.duty"),
                    "",
                    act("rp_taxi_duty", vec![("on", if x.duty { "0" } else { "1" }.to_owned())], false, t(if x.duty { "rp.taxi.duty_off" } else { "rp.taxi.duty_on" }).to_owned()),
                )
            });
            if x.duty && !(riding && x.role == "driver") {
                for c in &rp.taxi_calls {
                    let dist = c.dist_m.map_or_else(String::new, |d| tf("rp.give.dist", &[&d]));
                    // The tariff; the city's ride marked, where to and its fare.
                    let name = if c.name.is_empty() { t("rp.taxi.npc").to_owned() } else { c.name.clone() };
                    let mut sub = Vec::new();
                    if c.npc {
                        sub.push(t("rp.taxi.npc").to_owned());
                    }
                    if !c.tariff_title.is_empty() {
                        sub.push(c.tariff_title.clone());
                    }
                    if !c.to.is_empty() {
                        sub.push(tf("rp.taxi.to", &[&c.to]));
                    }
                    if let Some(f) = c.fare {
                        sub.push(format!("$ {}", grouped(f)));
                    }
                    out.push(Row { icon: "user", sub: sub.join(" · "), ..row(name.clone(), dist, act("rp_taxi_accept", vec![("id", c.id.clone())], false, tf("rp.taxi.accepted", &[&name]))) });
                }
                if rp.taxi_calls.is_empty() {
                    out.push(Row { dim: true, ..row(t("rp.taxi.no_calls"), "", Kind::Info) });
                }
            }
            out
        }
        Page::Faction => {
            let f = &rp.faction;
            let rank = if f.rank_title.is_empty() { tf("rp.faction.rank", &[&f.rank]) } else { format!("{} · {}", f.rank_title, tf("rp.faction.rank", &[&f.rank])) };
            let mut out = vec![Row { icon: "shield", ..row(t("rp.faction.my_rank"), rank, Kind::Info) }];
            if f.cuffed {
                out.push(Row { dim: true, value_tone: Some(BAD), ..row(t("rp.faction.cuffed"), "", Kind::Info) });
            }
            out.extend(dept::faction_rows(rp));
            out.push(Row {
                icon: "clock",
                toggle: Some(f.on_duty),
                sub: t("rp.faction.duty.sub").to_owned(),
                ..row(t("rp.faction.duty"), "", act("rp_duty", vec![("on", if f.on_duty { "0" } else { "1" }.to_owned())], false, t(if f.on_duty { "rp.faction.duty_off" } else { "rp.faction.duty_on" }).to_owned()))
            });
            // The services (the fire service, the police's units, the rangers): the unit, the calls
            // kept, the cars and boats of the station the player stands at, the fire near.
            let sv = &rp.service;
            if !rp.service.beat.is_empty() {
                out.push(Row { icon: "pin", sub: tf("rp.service.beat.done", &[&rp.service.beat_n]), ..row(t("rp.service.beat"), rp.service.beat.clone(), Kind::Info) });
            }
            let mut unit_head = Some(t("rp.service.unit").to_owned());
            for u in &sv.units {
                let kind = if u.open && !u.on { act("rp_unit_set", vec![("unit", u.id.clone())], false, tf("rp.service.unit_set", &[&u.title])) } else { Kind::Info };
                out.push(Row { icon: "users", head: unit_head.take(), toggle: Some(u.on), dim: !u.open, reason: (!u.open).then(|| t("rp.service.unit_locked").to_owned()), ..row(u.title.clone(), "", kind) });
            }
            if !sv.calls.is_empty() || !sv.units.is_empty() {
                out.push(Row { icon: "alert", value_tone: if sv.calls.is_empty() { None } else { Some(ACCENT_FG) }, ..row(t("rp.service.calls"), sv.calls.len().to_string(), Kind::Go(Page::Calls)) });
            }
            let mut fleet_head = Some(t("rp.service.fleet").to_owned());
            for c in &sv.fleet {
                let kind = if c.open { act("rp_fleet_take", vec![("kind", c.kind.clone())], false, tf("rp.service.fleet.taken", &[&c.title])) } else { Kind::Info };
                out.push(Row { icon: "car", head: fleet_head.take(), dim: !c.open, reason: (!c.open).then(|| t("rp.service.fleet.locked").to_owned()), ..row(c.title.clone(), "", kind) });
            }
            if !sv.fire_id.is_empty() {
                let left = sv.fire_hp.map_or_else(String::new, |hp| format!("{hp} %"));
                out.push(Row {
                    icon: "alert",
                    head: Some(t("rp.service.fire").to_owned()),
                    sub: sv.fire_name.clone(),
                    value_tone: Some(BAD),
                    ..row(t("rp.service.fire.douse"), left, act("rp_fire_douse", vec![("id", sv.fire_id.clone())], false, t("rp.service.fire.doused").to_owned()))
                });
            }
            let leader = f.rank >= 4;
            if leader {
                out.push(Row { icon: "users", ..row(t("rp.faction.invite"), "", Kind::Go(Page::InviteWho)) });
                if !rp.applications.is_empty() {
                    out.push(Row { icon: "book", value_tone: Some(ACCENT_FG), ..row(t("rp.apply.list"), rp.applications.len().to_string(), Kind::Go(Page::Applications)) });
                }
            }
            let mut head = Some(t("rp.faction.online").to_owned());
            for mb in &rp.members {
                let value = format!("{}{}", tf("rp.faction.rank", &[&mb.rank]), if mb.on_duty { format!(" · {}", t("rp.faction.on_duty")) } else { String::new() });
                let kind = if leader && mb.rank < f.rank { Kind::Member(mb.clone()) } else { Kind::Info };
                out.push(Row { icon: "user", head: head.take(), ..row(mb.name.clone(), value, kind) });
            }
            out
        }
        Page::Member => {
            let Some(mb) = &m.member else { return Vec::new() };
            let mine = rp.faction.rank;
            let mut out = vec![row(mb.name.clone(), tf("rp.faction.rank", &[&mb.rank]), Kind::Info)];
            let to = |r: u8| vec![("passport", mb.passport.clone()), ("rank", r.to_string())];
            if mb.rank + 1 < mine {
                out.push(Row { icon: "arrow", ..row(tf("rp.faction.up", &[&(mb.rank + 1)]), "", act("rp_faction_rank", to(mb.rank + 1), false, tf("rp.faction.ranked", &[&mb.name, &(mb.rank + 1)]))) });
            }
            if mb.rank > 1 {
                out.push(Row { icon: "arrow", ..row(tf("rp.faction.down", &[&(mb.rank - 1)]), "", act("rp_faction_rank", to(mb.rank - 1), false, tf("rp.faction.ranked", &[&mb.name, &(mb.rank - 1)]))) });
            }
            out.push(Row { icon: "logout", rule_above: true, ..row(t("rp.faction.kick"), "", act("rp_faction_kick", vec![("passport", mb.passport.clone())], true, tf("rp.faction.kicked", &[&mb.name]))) });
            out
        }
        Page::InviteWho => near("rp_faction_invite", "rp.faction.invited"),
        Page::Calls => {
            let mut out = Vec::new();
            for c in &rp.service.calls {
                let mut value = c.dist_m.map_or_else(String::new, |d| tf("rp.give.dist", &[&d]));
                if let Some(age) = c.age_min {
                    if !value.is_empty() {
                        value.push_str(" · ");
                    }
                    value.push_str(&tf("rp.service.call.age", &[&age]));
                }
                let sub = if c.taken && !c.by.is_empty() { format!("{} · {}", c.text, tf("rp.service.call.by", &[&c.by])) } else { c.text.clone() };
                out.push(Row { icon: "alert", head: Some(c.name.clone()), sub, ..row(c.title.clone(), value, Kind::Info) });
                if !c.mine {
                    out.push(Row { icon: "check", ..row(t("rp.service.call.take"), "", act("rp_call_take", vec![("id", c.id.clone())], false, tf("rp.service.call.taken", &[&c.title]))) });
                }
                out.push(Row { icon: "x", ..row(t("rp.service.call.close"), "", act("rp_call_close", vec![("id", c.id.clone())], false, tf("rp.service.call.closed", &[&c.title]))) });
            }
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.service.calls.none"), "", Kind::Info) });
            }
            out
        }
        Page::Homes => {
            let mut out = Vec::new();
            if !rp.home.id.is_empty() {
                let left = rp.home.left_s.map_or_else(String::new, |s| tf("rp.homes.left", &[&(s / 86_400), &(s % 86_400 / 3600)]));
                out.push(Row { icon: "door", head: Some(t("rp.homes.mine").to_owned()), ..row(rp.home.name.clone(), left, Kind::Info) });
                if let Some(h) = rp.homes.iter().find(|h| h.id == rp.home.id) {
                    out.push(Row { icon: "clock", ..row(t("rp.homes.extend"), "", Kind::HomePick(h.clone())) });
                }
                out.push(Row { icon: "logout", ..row(t("rp.homes.leave"), "", act("rp_rent_end", Vec::new(), true, t("rp.homes.left_it").to_owned())) });
            }
            let mut head = Some(t("rp.homes.list").to_owned());
            for h in rp.homes.iter().filter(|h| h.id != rp.home.id) {
                let dim = !rp.home.id.is_empty();
                out.push(Row {
                    icon: "building",
                    head: head.take(),
                    dim,
                    reason: dim.then(|| t("rp.refused.have_home").to_owned()),
                    ..row(h.name.clone(), tf("rp.homes.per_day", &[&grouped(h.price_day)]), if dim { Kind::Info } else { Kind::HomePick(h.clone()) })
                });
            }
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.homes.none"), "", Kind::Info) });
            }
            out
        }
        Page::HomeDays => {
            let Some(h) = &m.home_pick else { return Vec::new() };
            let most = rp.home.days_max.unwrap_or(14).max(1);
            let mut out = vec![Row { head: Some(h.name.clone()), ..row(t("rp.homes.price"), tf("rp.homes.per_day", &[&grouped(h.price_day)]), Kind::Info) }];
            for days in [1i64, 3, 7, 14].into_iter().filter(|d| *d <= most) {
                let total = h.price_day * days;
                out.push(Row {
                    icon: "clock",
                    ..row(tf("rp.homes.days", &[&days]), format!("$ {}", grouped(total)), act("rp_rent", vec![("id", h.id.clone()), ("days", days.to_string())], true, tf("rp.homes.rented", &[&h.name, &days])))
                });
            }
            out
        }
        Page::Phone => {
            let mut out: Vec<Row> = voice::call_row(lobby).into_iter().collect();
            out.push(Row { icon: "chat", ..row(t("rp.phone.number"), super::rp::passport_text(&rp.passport), Kind::Info) });
            out.extend(voice::dial_row(lobby, ""));
            out.extend(citylife::apps(rp));
            // The fire service's calls say what they are about (`fire_crash`, `fire_water`: the
            // order's `kind`); the rangers answer in the national park.
            let services = [
                ("police", "rp.phone.call_police"),
                ("ems", "rp.phone.call_ems"),
                ("fire", "rp.phone.call_fire"),
                ("fire_crash", "rp.phone.call_fire_crash"),
                ("fire_water", "rp.phone.call_fire_water"),
                ("ranger", "rp.phone.call_ranger"),
                ("taxi", "rp.phone.call_taxi"),
            ];
            for (service, key) in services {
                let head = (service == "police").then(|| t("rp.phone.calls").to_owned());
                out.push(Row { icon: "alert", head, ..row(t(key), "", Kind::WriteTo(Write::Call { service })) });
            }
            out.push(Row { icon: "users", head: Some(t("rp.phone.contacts").to_owned()), ..row(t("rp.phone.add"), "", Kind::WriteTo(Write::Contact)) });
            for c in &rp.contacts {
                let name = if c.note.is_empty() { c.name.clone() } else { c.note.clone() };
                let name = if name.is_empty() { super::rp::passport_text(&c.passport) } else { name };
                out.push(Row { icon: "user", ..row(name, super::rp::passport_text(&c.passport), Kind::ContactPick(c.clone())) });
            }
            let mut head = Some(t("rp.phone.sms").to_owned());
            for s in rp.sms.iter().rev() {
                let who = if s.name.is_empty() { super::rp::passport_text(&s.from) } else { s.name.clone() };
                let reply = Write::Sms { to: s.from.clone(), name: who.clone() };
                out.push(Row { icon: "chat", head: head.take(), sub: s.text.clone(), ..row(who, "", Kind::WriteTo(reply)) });
            }
            let mut head = Some(t("rp.phone.dispatch").to_owned());
            for d in rp.dispatch.iter().rev() {
                out.push(Row { icon: "alert", head: head.take(), sub: d.text.clone(), value_tone: Some(BAD), ..row(d.name.clone(), super::rp::passport_text(&d.passport), Kind::Info) });
            }
            out
        }
        Page::Contact => {
            let Some(c) = &m.contact else { return Vec::new() };
            let name = if c.note.is_empty() { c.name.clone() } else { c.note.clone() };
            let mut out = vec![row(name.clone(), super::rp::passport_text(&c.passport), Kind::Info)];
            out.extend(voice::dial_row(lobby, &c.passport));
            out.extend([
                Row { icon: "chat", ..row(t("rp.phone.write"), "", Kind::WriteTo(Write::Sms { to: c.passport.clone(), name: name.clone() })) },
                Row { icon: "x", rule_above: true, ..row(t("rp.phone.remove"), "", act("rp_contact_remove", vec![("passport", c.passport.clone())], true, tf("rp.phone.removed", &[&name]))) },
            ]);
            out
        }
        Page::Write => {
            let what = match &m.write {
                Some(Write::Sms { to, name }) => tf("rp.write.sms", &[&name, &super::rp::passport_text(to)]),
                Some(Write::Call { service }) => t(&format!("rp.write.call_{service}")).to_owned(),
                Some(Write::Contact) => t("rp.write.contact").to_owned(),
                Some(Write::Dial) => t("rp.write.dial").to_owned(),
                Some(Write::Crime(a)) => a.prompt(),
                Some(Write::Program) => rp.election.fee.map_or_else(|| t("rp.write.program").to_owned(), |f| tf("rp.write.program_fee", &[&grouped(f)])),
                Some(Write::Announce) => t("rp.write.announce").to_owned(),
                Some(Write::Chief) => t("rp.write.chief").to_owned(),
                Some(Write::Apply { title, step: 0, .. }) => tf("rp.apply.q_why", &[title]),
                Some(Write::Apply { step: 1, .. }) => t("rp.apply.q_exp").to_owned(),
                Some(Write::Apply { .. }) => t("rp.apply.q_hours").to_owned(),
                Some(Write::Reject { name, .. }) => tf("rp.apply.reject_why", &[name]),
                Some(Write::Mech { title, .. }) => tf("rp.write.mech", &[title]),
                Some(Write::Hire { role, .. }) => tf("rp.write.hire", &[&biz_role(role)]),
                Some(Write::HouseKey { .. }) => t("rp.write.house_key").to_owned(),
                Some(Write::Uncuff { name, why, .. }) => cuffs::prompt(name, why),
                Some(Write::Fine { name, max, .. }) => tf("rp.write.fine", &[name, &grouped(*max)]),
                Some(Write::City(c)) => c.what(),
                Some(Write::Police(a)) => a.prompt(),
                Some(Write::Complaint(f)) => complaints::write_what(f, m, rp),
                Some(Write::Gov(f)) => gov::write_what(f, rp),
                None => String::new(),
            };
            // The form's first lines go on to the next («Далее»); experience may be left empty, and a
            // mechanic is called with no words too.
            let (send, may_be_empty) = match &m.write {
                Some(Write::Apply { step: 0, .. }) => (t("rp.apply.next"), false),
                Some(Write::Apply { step: 1, .. }) => (t("rp.apply.next"), true),
                Some(Write::Mech { .. }) => (t("rp.write.send"), true),
                _ => (t("rp.write.send"), false),
            };
            vec![
                Row { dim: true, ..row(what, "", Kind::Info) },
                Row { icon: "arrow", dim: !may_be_empty && m.search.trim().is_empty(), ..row(send, "", Kind::WriteSend) },
            ]
        }
        _ => Vec::new(),
    }
}

/// The order the RP map's places are listed in, by kind (the others after, as they come).
const PLACE_KINDS: [&str; 17] =
    ["job", "courier", "trucker", "taxi", "police", "ems", "hospital", "license", "property", "garage", "dealer", "home", "shop", "business", "bank", "jail", "spawn"];

/// A place's kind the text of which another says (`rp.place.*`, the city's, the interaction
/// list's): the server's many jobs, the services' stations and parkings, the start's places.
fn place_word(kind: &str) -> Option<String> {
    Some(match kind {
        k if PLACE_KINDS.contains(&k) => format!("rp.place.{k}"),
        "atm" | "news" | "event" | "court" | "exam" | "apply" => format!("rp.city.place.{kind}"),
        "builder" | "bus" | "collector" | "electrician" | "farmer" | "fisher" | "garbage" | "lumberjack" | "mechanic" | "pilot" => "rp.place.job".to_owned(),
        "police_dock" | "police_parking" | "raid" => "rp.place.police".to_owned(),
        "fire" | "fire_station" | "marina" => "rp.near.kind.fire".to_owned(),
        "ranger_station" => "rp.near.kind.ranger".to_owned(),
        "guide" | "shack" | "pawn" | "hotel" | "call" => format!("rp.near.kind.{kind}"),
        "fleet" => "rp.near.kind.garage".to_owned(),
        "courthouse" => "rp.gov.court".to_owned(),
        _ => return None,
    })
}

/// A place's kind in words: F10's own for those it knows, else the server's `kind_title`, else
/// just a place (never the server's code).
fn place_kind(p: &linkomods::RpPlace) -> String {
    match place_word(&p.kind) {
        Some(key) => t(&key).to_owned(),
        None if !p.kind_title.is_empty() => p.kind_title.clone(),
        None => t("rp.near.kind.place").to_owned(),
    }
}

/// What a money log's reason of the RP server is about, by the text that says it (LinkoArts-Server:
/// every module's own `reason`); none for one it does not have yet.
fn log_word(reason: &str) -> Option<&'static str> {
    Some(match reason {
        "job" | "job_vehicle" | "mechanic" | "call" | "beat" | "fire" | "ems" | "ems_bonus" | "supply" => "rp.log.work",
        "taxi" => "rp.near.kind.taxi",
        "tip" => "rp.log.tip",
        "property" | "property_sell" | "property_seized" | "house_alarm" => "rp.property",
        "property_tax" | "income_tax" | "business_tax" => "rp.property.tax",
        "rent" => "rp.near.kind.rent",
        "vehicle" => "rp.log.vehicle",
        "tow" => "rp.log.tow",
        "license" | "exam" => "rp.log.license",
        "gov_fee" | "election" => "rp.log.gov",
        "gov_refund" | "fine_refund" | "ad_refund" => "rp.log.refund",
        "court_award" | "compensation" => "rp.log.court",
        "lawyer" | "lawyer_reduce" | "bail_pay" => "rp.log.lawyer",
        "loan" | "loan_pay" => "rp.city.loan",
        "savings" | "savings_back" | "savings_interest" => "rp.city.savings",
        "ad" | "ad_cut" | "news_pay" | "news_report" => "rp.log.news",
        "goods" | "goods_city" | "lock" => "rp.log.shop",
        "heal" => "rp.log.hospital",
        "benefit" => "rp.log.benefit",
        "bonus" => "rp.log.bonus",
        "event" => "rp.city.place.event",
        r if r.starts_with("business") => "rp.property.kind.business",
        r if r.starts_with("gang_") => "rp.log.gang",
        "black_market" | "robbery" | "burgled" | "launder" | "market_tip" => "rp.crime",
        _ => return None,
    })
}

/// A property's kind in words (house, flat, business, garage; others as is).
fn property_kind(kind: &str) -> String {
    if ["house", "flat", "business", "garage"].contains(&kind) { t(&format!("rp.property.kind.{kind}")).to_owned() } else { kind.to_owned() }
}

/// «на N дн. N ч» from seconds.
fn days_hours(s: i64) -> String {
    tf("rp.homes.left", &[&(s / 86_400), &(s % 86_400 / 3600)])
}

/// An empty list of the server's, by the text key `none`. The lists come only when asked for
/// (each time the page opens): until then, for [`LIST_WAIT`], an empty one is not yet the
/// server's word and is said as loading.
fn empty_row(m: &Menu, none: &str) -> Row {
    let loading = m.list_asked.is_some_and(|at| at.elapsed() < LIST_WAIT);
    Row { dim: true, ..row(t(if loading { "rp.list.loading" } else { none }), "", Kind::Info) }
}

/// «Показать на карте»: the mod marks the map at `what` (place, property, vehicle, biz) `id`.
fn mark_row(what: &str, id: &str, name: &str) -> Row {
    Row { icon: "pin", ..row(t("rp.mark"), "", act("rp_mark", vec![("what", what.to_owned()), ("id", id.to_owned())], false, tf("rp.mark.set", &[&name]))) }
}

/// The rows of the property, the garage, the RP map and how to play on RP.
fn city_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let empty = |none: &str| empty_row(m, none);
    let mark = mark_row;
    match m.page {
        Page::Property => {
            let mut out = Vec::new();
            let mut head = Some(t("rp.property.mine").to_owned());
            for o in &rp.owned {
                let owed = o.tax_due.filter(|d| *d > 0);
                let value = match (owed, o.tax_left_s) {
                    (Some(d), _) => tf("rp.property.debt", &[&grouped(d)]),
                    (None, Some(s)) if s > 0 => tf("rp.property.paid_for", &[&days_hours(s)]),
                    _ => String::new(),
                };
                out.push(Row {
                    icon: "door",
                    head: head.take(),
                    sub: property_kind(&o.kind),
                    value_tone: owed.map(|_| BAD),
                    ..row(o.name.clone(), value, Kind::OwnedPick(o.clone()))
                });
            }
            let mut head = Some(t("rp.property.sale").to_owned());
            for p in &rp.properties {
                let mut sub = vec![property_kind(&p.kind)];
                if !p.area.is_empty() {
                    sub.push(p.area.clone());
                }
                if let Some(d) = p.dist_m {
                    sub.push(tf("rp.give.dist", &[&d]));
                }
                out.push(Row {
                    icon: "building",
                    head: head.take(),
                    sub: sub.join(" · "),
                    dim: p.sold,
                    reason: p.sold.then(|| t("rp.property.sold").to_owned()),
                    ..row(p.name.clone(), format!("$ {}", grouped(p.price)), if p.sold { Kind::Info } else { Kind::PropertyPick(p.clone()) })
                });
            }
            if out.is_empty() {
                out.push(empty("rp.property.none"));
            }
            out
        }
        Page::PropertyOne => {
            let Some(p) = &m.property_pick else { return Vec::new() };
            let mut out = vec![Row { head: Some(p.name.clone()), ..row(t("rp.property.kind"), property_kind(&p.kind), Kind::Info) }];
            if !p.area.is_empty() {
                out.push(row(t("rp.property.area"), p.area.clone(), Kind::Info));
            }
            if let Some(tax) = p.tax_day {
                out.push(row(t("rp.property.tax_day"), format!("$ {}", grouped(tax)), Kind::Info));
            }
            out.push(Row {
                icon: "wallet",
                rule_above: true,
                ..row(t("rp.property.buy"), format!("$ {}", grouped(p.price)), act("rp_property_buy", vec![("id", p.id.clone())], true, tf("rp.property.bought", &[&p.name])))
            });
            out.push(mark("property", &p.id, &p.name));
            out
        }
        Page::Owned => {
            let Some(o) = &m.owned_pick else { return Vec::new() };
            let mut out = vec![Row { head: Some(o.name.clone()), ..row(t("rp.property.kind"), property_kind(&o.kind), Kind::Info) }];
            if let Some(tax) = o.tax_day {
                out.push(row(t("rp.property.tax_day"), format!("$ {}", grouped(tax)), Kind::Info));
            }
            match (o.tax_due.filter(|d| *d > 0), o.tax_left_s) {
                (Some(d), _) => out.push(Row { value_tone: Some(BAD), ..row(t("rp.property.tax"), tf("rp.property.debt", &[&grouped(d)]), Kind::Info) }),
                (None, Some(s)) if s > 0 => out.push(row(t("rp.property.tax"), tf("rp.property.paid_for", &[&days_hours(s)]), Kind::Info)),
                _ => {}
            }
            if let Some(tax) = o.tax_day.filter(|t| *t > 0) {
                let most = rp.property_tax_days_max.unwrap_or(14).max(1);
                let mut head = Some(t("rp.property.pay_tax").to_owned());
                for days in [1i64, 3, 7, 14].into_iter().filter(|d| *d <= most) {
                    out.push(Row {
                        icon: "clock",
                        head: head.take(),
                        ..row(
                            tf("rp.homes.days", &[&days]),
                            format!("$ {}", grouped(tax * days)),
                            act("rp_property_tax", vec![("id", o.id.clone()), ("days", days.to_string())], true, tf("rp.property.tax_paid", &[&days])),
                        )
                    });
                }
            }
            out.extend(house::extras(m, rp));
            out.push(Row { rule_above: true, ..mark("property", &o.id, &o.name) });
            let price = o.sell_price.map_or_else(String::new, |p| format!("$ {}", grouped(p)));
            // Not with things in its storage (the server's `stash_not_empty`).
            let full = house::has_things(m, rp);
            let sell = if full { Kind::Info } else { act("rp_property_sell", vec![("id", o.id.clone())], true, tf("rp.property.sold_it", &[&o.name])) };
            out.push(Row { icon: "logout", dim: full, reason: full.then(|| t("rp.house.sell_stash").to_owned()), ..row(t("rp.property.sell"), price, sell) });
            out
        }
        Page::Garage => {
            let mut out: Vec<Row> = rp
                .vehicles
                .iter()
                .map(|v| {
                    let (value, tone) = match v.state.as_str() {
                        "garage" => (t("rp.garage.in").to_owned(), None),
                        "out" => (t("rp.garage.out").to_owned(), Some(ACCENT_FG)),
                        "impound" => (v.fee.map_or_else(|| t("rp.garage.impound").to_owned(), |f| tf("rp.garage.impound_fee", &[&grouped(f)])), Some(BAD)),
                        other => (other.to_owned(), None),
                    };
                    Row { icon: "car", sub: v.plate.clone(), value_tone: tone, ..row(v.name.clone(), value, Kind::VehiclePick(v.clone())) }
                })
                .collect();
            if out.is_empty() {
                out.push(empty("rp.garage.none"));
            }
            if let (Some(used), Some(slots)) = (rp.garage_used, rp.garage_slots) {
                out.insert(0, Row { icon: "building", dim: used >= slots, ..row(t("rp.garage.slots"), tf("rp.garage.slots_value", &[&used, &slots]), Kind::Info) });
            }
            if !rp.cars.is_empty() {
                out.push(Row { icon: "wallet", rule_above: true, sub: t("rp.car_shop.sub").to_owned(), ..row(t("rp.car_shop"), "", Kind::Go(Page::CarShop)) });
            }
            out
        }
        Page::CarShop => {
            let mut out = Vec::new();
            let full = matches!((rp.garage_used, rp.garage_slots), (Some(u), Some(s)) if u >= s);
            let mut last: Option<&str> = None;
            for c in &rp.cars {
                let head = (last != Some(c.group.as_str()) && !c.group.is_empty()).then(|| c.group.clone());
                last = Some(c.group.as_str());
                let name = if c.name.is_empty() { c.model.clone() } else { c.name.clone() };
                out.push(Row {
                    icon: "car",
                    head,
                    dim: full,
                    reason: full.then(|| t("rp.refused.no_room").to_owned()),
                    ..row(name.clone(), format!("$ {}", grouped(c.price)), if full { Kind::Info } else { act("rp_vehicle_buy", vec![("model", c.model.clone())], true, tf("rp.car.bought", &[&name])) })
                });
            }
            if out.is_empty() {
                out.push(empty("rp.car.none"));
            }
            let mut head = Some(t("rp.car.sell_head").to_owned());
            for v in rp.vehicles.iter().filter(|v| v.sell_price.is_some()) {
                let price = v.sell_price.unwrap_or(0);
                out.push(Row {
                    icon: "logout",
                    head: head.take(),
                    sub: v.plate.clone(),
                    ..row(v.name.clone(), format!("$ {}", grouped(price)), act("rp_vehicle_sell", vec![("id", v.id.clone())], true, tf("rp.car.sold", &[&v.name])))
                });
            }
            out
        }
        Page::Vehicle => {
            let Some(v) = &m.vehicle else { return Vec::new() };
            let mut out = vec![Row { head: Some(v.name.clone()), ..row(t("rp.garage.plate"), v.plate.clone(), Kind::Info) }];
            let id = vec![("id", v.id.clone())];
            match v.state.as_str() {
                "garage" => out.push(Row { icon: "car", ..row(t("rp.garage.spawn"), "", act("rp_vehicle_spawn", id, false, tf("rp.garage.spawned", &[&v.name]))) }),
                "impound" => out.push(Row {
                    icon: "wallet",
                    ..row(t("rp.garage.take_back"), v.fee.map_or_else(String::new, |f| format!("$ {}", grouped(f))), act("rp_vehicle_spawn", id, true, tf("rp.garage.spawned", &[&v.name])))
                }),
                _ => {
                    out.push(mark("vehicle", &v.id, &v.name));
                    out.push(Row { icon: "door", ..row(t("rp.garage.store"), "", act("rp_vehicle_store", id.clone(), false, tf("rp.garage.stored", &[&v.name]))) });
                    // The police's list of stolen cars (server `police/tablet.rs`): put on it, taken off.
                    let report = |on: &str| id.iter().cloned().chain([("on", on.to_owned())]).collect::<Vec<_>>();
                    out.push(Row { icon: "alert", rule_above: true, ..row(t("rp.garage.stolen"), "", act("rp_vehicle_stolen", report("1"), true, t("rp.garage.stolen.done").to_owned())) });
                    out.push(Row { icon: "check", ..row(t("rp.garage.found"), "", act("rp_vehicle_stolen", report("0"), false, t("rp.garage.found.done").to_owned())) });
                }
            }
            out
        }
        Page::Places => {
            // Under each kind's words (several of the server's kinds may share them).
            let mut list: Vec<(String, &linkomods::RpPlace)> = rp.places.iter().map(|p| (place_kind(p), p)).collect();
            let known: Vec<String> = PLACE_KINDS.iter().map(|k| t(&format!("rp.place.{k}")).to_owned()).collect();
            let order = |word: &str| known.iter().position(|x| *x == word).unwrap_or(known.len());
            let mut words: Vec<String> = Vec::new();
            for (word, _) in &list {
                if !words.contains(word) {
                    words.push(word.clone());
                }
            }
            // Known kinds in F10's order, the others as they first came; in each, the nearest first.
            list.sort_by_key(|(word, p)| (order(word), words.iter().position(|w| w == word), p.dist_m.unwrap_or(i64::MAX)));
            let mut out = Vec::new();
            let mut last = String::new();
            for (word, p) in list {
                let head = (last != word).then(|| word.clone());
                last = word;
                let dist = p.dist_m.map_or_else(String::new, |d| tf("rp.give.dist", &[&d]));
                out.push(Row {
                    icon: "pin",
                    head,
                    ..row(p.name.clone(), dist, act("rp_mark", vec![("what", "place".to_owned()), ("id", p.id.clone())], false, tf("rp.mark.set", &[&p.name])))
                });
            }
            out
        }
        Page::HowTo => {
            let mut out = vec![
                Row { icon: "sliders", head: Some(t("rp.howto.keys").to_owned()), ..row(t("rp.howto.menu"), "Home", Kind::Info) },
                Row { icon: "sliders", ..row(capital(t("greet.key.f10")), "F10", Kind::Info) },
                Row { icon: "chat", ..row(t("rp.howto.chat"), "T", Kind::Info) },
            ];
            if rp.keys.is_empty() {
                out.push(Row { icon: "pin", ..row(t("rp.howto.act"), "E", Kind::Info) });
            }
            for k in &rp.keys {
                out.push(Row { icon: "pin", ..row(k.text.clone(), k.key.clone(), Kind::Info) });
            }
            let mut head = Some(t("rp.howto.tips").to_owned());
            let biz = rp.business.then_some(["rp.howto.tip_biz", "rp.howto.tip_biz_own"]).into_iter().flatten();
            for key in ["rp.howto.tip_money", "rp.howto.tip_map", "rp.howto.tip_papers"].into_iter().chain(biz).chain(["rp.howto.tip_help", "rp.howto.tip_role"]) {
                out.push(Row { icon: "info", head: head.take(), ..row(t(key), "", Kind::Info) });
            }
            out
        }
        _ => Vec::new(),
    }
}

/// The business types F10 names itself (the others: the server's `type_title`, else as is).
const BIZ_TYPES: [&str; 8] = ["shop", "fuel", "workshop", "dealer", "bar", "gunshop", "taxi", "logistics"];

/// The amounts offered for a money move of a business, in $ (and all there is).
const BIZ_AMOUNTS: [i64; 4] = [1_000, 5_000, 20_000, 100_000];

/// How many of a good are bought at once (more than one only of what goes into the inventory, and
/// of ammunition).
const GOODS_QTY: [i64; 3] = [1, 5, 10];

/// A purchase of goods for this much or more is pressed twice.
const GOODS_ASK_FROM: i64 = 5_000;

/// How many units an order to the supplier may be for (and what fills the store).
const ORDER_QTY: [i64; 4] = [10, 25, 50, 100];

/// A wage goes down and up by this much, in $.
const WAGE_STEP: i64 = 50;

/// `$ 1 200`.
fn usd(n: i64) -> String {
    format!("$ {}", grouped(n))
}

/// A business's type in words.
fn biz_type(btype: &str, title: &str) -> String {
    if BIZ_TYPES.contains(&btype) {
        t(&format!("rp.biz.type.{btype}")).to_owned()
    } else if !title.is_empty() {
        title.to_owned()
    } else {
        btype.to_owned()
    }
}

/// A part in a business in words (owner, manager, worker; others as is).
fn biz_role(role: &str) -> String {
    if ["owner", "manager", "worker"].contains(&role) { t(&format!("rp.biz.role.{role}")).to_owned() } else { role.to_owned() }
}

/// A good's price: in $; a dealer's `car` is a percent of the list price.
fn good_price(good: &str, price: i64) -> String {
    if good == "car" { format!("{price} %") } else { usd(price) }
}

/// The amounts to offer of `most`: those of [`BIZ_AMOUNTS`] it covers, then all of it.
fn amounts(most: i64) -> Vec<i64> {
    let mut out: Vec<i64> = BIZ_AMOUNTS.into_iter().filter(|a| *a <= most).collect();
    if most > 0 && !out.contains(&most) {
        out.push(most);
    }
    out
}

/// The units to offer for an order with `room` left in the store (`None`: the store's size is
/// not known): those of [`ORDER_QTY`] that fit, then what fills it.
fn order_qtys(room: Option<i64>) -> Vec<i64> {
    let mut out: Vec<i64> = ORDER_QTY.into_iter().filter(|q| room.is_none_or(|r| *q <= r)).collect();
    if let Some(r) = room.filter(|r| *r > 0 && !out.contains(r)) {
        out.push(r);
    }
    out
}

/// A robbery under way: its countdown.
fn rob_row(rp: &Rp) -> Option<Row> {
    let left = rp.biz_rob_left_s.map_or_else(String::new, left_text);
    (!rp.biz_rob.is_empty()).then(|| Row { icon: "alert", value_tone: Some(BAD), sub: t("rp.biz.rob.going.sub").to_owned(), ..row(t("rp.biz.rob.going"), left, Kind::Info) })
}

/// «Смена» in a business: on and off, at its sign.
fn shift_row(on: bool) -> Row {
    let done = t(if on { "rp.biz.shift_off" } else { "rp.biz.shift_on" }).to_owned();
    Row {
        icon: "clock",
        toggle: Some(on),
        sub: t("rp.biz.shift.sub").to_owned(),
        ..row(t("rp.biz.shift"), "", act("rp_biz_shift", vec![("on", if on { "0" } else { "1" }.to_owned())], false, done))
    }
}

/// A business of the list: its type, district, owner (or the city), open or shut, how far; its
/// price, or this player's part in it.
fn biz_row(b: &linkomods::RpBiz) -> Row {
    let mut sub = vec![biz_type(&b.btype, &b.type_title)];
    if !b.area.is_empty() {
        sub.push(b.area.clone());
    }
    sub.push(if !b.owned {
        t("rp.biz.city").to_owned()
    } else if b.owner.is_empty() {
        t("rp.biz.owned").to_owned()
    } else {
        b.owner.clone()
    });
    if b.owned {
        sub.push(t(if b.open { "rp.biz.open" } else { "rp.biz.closed" }).to_owned());
    }
    if let Some(d) = b.dist_m {
        sub.push(tf("rp.give.dist", &[&d]));
    }
    let value = if b.mine.is_empty() { usd(b.price) } else { biz_role(&b.mine) };
    Row {
        icon: "building",
        sub: sub.join(" · "),
        value_tone: (!b.mine.is_empty()).then_some(ACCENT_FG),
        ..row(b.name.clone(), value, Kind::BizGo(Page::Business, b.id.clone()))
    }
}

/// A good of a business's card: its price; what the store holds (to order from the city once it
/// ran out; nothing of it where the city sells) and what buying it needs.
fn good_row(g: &linkomods::RpBizGood, owned: bool) -> Row {
    let mut sub = Vec::new();
    if owned && g.city {
        sub.push(t("rp.biz.good.to_order").to_owned());
    } else if let Some(n) = g.stock.filter(|_| owned) {
        sub.push(tf("rp.biz.good.stock", &[&n]));
    }
    if ["vehicle", "weapon_license", "in_vehicle"].contains(&g.needs.as_str()) {
        sub.push(t(&format!("rp.biz.good.needs.{}", g.needs)).to_owned());
    }
    let title = if g.title.is_empty() { g.good.clone() } else { g.title.clone() };
    // A dealer's cars are bought on its own page.
    let kind = if g.effect == "car" { Kind::Go(Page::CarShop) } else { Kind::BizGo(Page::Good, g.good.clone()) };
    Row { icon: "wallet", sub: sub.join(" · "), ..row(title, good_price(&g.good, g.price), kind) }
}

/// The rows of the businesses: the list, a card and its goods, the management of one's own, the
/// inventory and a trucker's supplies.
fn biz_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    // The status holds the last card and the last business managed the server sent: another's
    // than the page is of is not shown.
    let card = rp.biz_card.as_ref().filter(|c| m.biz_id.is_empty() || c.id == m.biz_id);
    let managed = rp.biz_manage.as_ref().filter(|g| g.id == m.biz_id);
    let of = |g: &linkomods::RpBizManage| ("id", g.id.clone());
    match m.page {
        Page::Businesses => {
            let mut out: Vec<Row> = rob_row(rp).into_iter().collect();
            let j = &rp.biz_job;
            if !j.id.is_empty() {
                let name = if j.name.is_empty() { j.id.clone() } else { j.name.clone() };
                let wage = j.wage.map_or_else(String::new, |w| tf("rp.biz.wage_value", &[&grouped(w)]));
                out.push(Row { icon: "building", head: Some(t("rp.biz.job").to_owned()), sub: wage, ..row(name.clone(), biz_role(&j.role), Kind::BizGo(Page::Business, j.id.clone())) });
                out.push(shift_row(j.shift));
                out.push(Row { icon: "logout", ..row(t("rp.biz.quit"), "", act("rp_biz_quit", Vec::new(), true, tf("rp.biz.quit_done", &[&name]))) });
            }
            for (key, mine) in [("rp.biz.mine", true), ("rp.biz.all", false)] {
                let mut head = Some(t(key).to_owned());
                for b in rp.biz.iter().filter(|b| b.mine.is_empty() != mine) {
                    out.push(Row { head: head.take(), ..biz_row(b) });
                }
            }
            if rp.biz.is_empty() {
                out.push(empty_row(m, "rp.biz.none"));
            }
            out
        }
        Page::Business => {
            // Until the card comes, what the list says of the business.
            let listed = rp.biz.iter().find(|b| b.id == m.biz_id);
            let from_list = |b: &linkomods::RpBiz| linkomods::RpBizCard {
                id: b.id.clone(),
                name: b.name.clone(),
                btype: b.btype.clone(),
                type_title: b.type_title.clone(),
                owner: b.owner.clone(),
                owned: b.owned,
                open: b.open,
                price: Some(b.price),
                mine: b.mine.clone(),
                ..Default::default()
            };
            let Some(c) = card.cloned().or_else(|| listed.map(from_list)) else { return vec![empty_row(m, "rp.biz.card.none")] };
            let mut out = vec![Row { icon: "building", head: Some(c.name.clone()), ..row(t("rp.property.kind"), biz_type(&c.btype, &c.type_title), Kind::Info) }];
            let owner = if !c.owned {
                t("rp.biz.city").to_owned()
            } else if c.owner.is_empty() {
                t("rp.biz.owned").to_owned()
            } else {
                c.owner.clone()
            };
            out.push(row(t("rp.biz.owner"), owner, Kind::Info));
            if c.owned {
                out.push(Row { value_tone: (!c.open).then_some(BAD), ..row(t("rp.biz.state"), t(if c.open { "rp.biz.open" } else { "rp.biz.closed" }), Kind::Info) });
            }
            if !c.mine.is_empty() {
                out.push(Row { value_tone: Some(ACCENT_FG), ..row(t("rp.biz.you"), biz_role(&c.mine), Kind::Info) });
            }
            out.push(mark_row("biz", &c.id, &c.name));
            if let Some(price) = c.price.filter(|_| !c.owned) {
                let sub = listed.and_then(|b| b.tax_day).map_or_else(String::new, |x| tf("rp.biz.buy.sub", &[&grouped(x)]));
                out.push(Row { icon: "wallet", sub, ..row(t("rp.biz.buy"), usd(price), act("rp_biz_buy", vec![("id", c.id.clone())], true, tf("rp.property.bought", &[&c.name]))) });
            }
            if matches!(c.mine.as_str(), "owner" | "manager") {
                out.push(Row { icon: "sliders", value_tone: Some(ACCENT_FG), ..row(t("rp.biz.manage"), "", Kind::BizGo(Page::BizManage, c.id.clone())) });
            }
            // The goods are the card's: none of them until it comes.
            let mut head = Some(t("rp.biz.goods").to_owned());
            for g in rp.biz_goods.iter().filter(|_| card.is_some()) {
                out.push(Row { head: head.take(), ..good_row(g, c.owned) });
            }
            if head.is_some() {
                let none = if matches!(c.btype.as_str(), "taxi" | "logistics") { "rp.biz.goods.share" } else { "rp.biz.goods.none" };
                let r = if card.is_some() { Row { dim: true, ..row(t(none), "", Kind::Info) } } else { empty_row(m, none) };
                out.push(Row { head, ..r });
            }
            // Robbing it: not one's own nor where one works.
            if let Some(r) = rob_row(rp) {
                out.push(Row { rule_above: true, ..r });
            } else if card.is_some() && c.mine.is_empty() {
                out.push(match c.rob_ready_s.filter(|s| *s > 0) {
                    Some(s) => Row { icon: "alert", dim: true, rule_above: true, ..row(t("rp.biz.rob"), tf("rp.biz.rob.in", &[&left_text(s)]), Kind::Info) },
                    None => Row {
                        icon: "alert",
                        rule_above: true,
                        sub: t("rp.biz.rob.sub").to_owned(),
                        ..row(t("rp.biz.rob"), "", act("rp_biz_rob", vec![("id", c.id.clone())], true, t("rp.biz.rob.started").to_owned()))
                    },
                });
            }
            out
        }
        Page::Good => {
            let Some(c) = card else { return vec![empty_row(m, "rp.biz.card.none")] };
            let Some(g) = rp.biz_goods.iter().find(|g| g.good == m.biz_item) else { return vec![empty_row(m, "rp.biz.goods.none")] };
            let title = if g.title.is_empty() { g.good.clone() } else { g.title.clone() };
            let mut out = vec![Row { head: Some(title.clone()), ..row(t("rp.biz.price"), usd(g.price), Kind::Info) }];
            // What the owner's store holds; where the city sells there is no store.
            let stock = if c.owned && !g.city { g.stock } else { None };
            if c.owned && g.city {
                out.push(Row { dim: true, ..row(t("rp.biz.good.to_order.about"), "", Kind::Info) });
            } else if let Some(n) = stock {
                out.push(row(t("rp.biz.good.in_stock"), n.to_string(), Kind::Info));
            }
            let buy = |qty: i64, vehicle: Option<&linkomods::RpVehicle>| {
                let mut keys = vec![("id", c.id.clone()), ("good", g.good.clone()), ("qty", qty.to_string())];
                keys.extend(vehicle.map(|v| ("vehicle", v.id.clone())));
                act("rp_goods_buy", keys, g.price.saturating_mul(qty) >= GOODS_ASK_FROM, tf("rp.biz.good.bought", &[&title, &qty]))
            };
            match g.needs.as_str() {
                "vehicle" => {
                    // One of the player's vehicles, out of the garage.
                    let mut head = Some(t("rp.biz.good.pick_vehicle").to_owned());
                    for v in rp.vehicles.iter().filter(|v| v.state == "out") {
                        out.push(Row { icon: "car", head: head.take(), sub: v.plate.clone(), ..row(v.name.clone(), usd(g.price), buy(1, Some(v))) });
                    }
                    if head.is_some() {
                        out.push(Row { dim: true, head, ..row(t("rp.biz.good.no_vehicle"), "", Kind::Info) });
                    }
                    out.push(Row { icon: "repeat", ..row(t("rp.biz.good.vehicles_again"), "", act("rp_vehicles", Vec::new(), false, t("rp.biz.good.vehicles_done").to_owned())) });
                }
                "weapon_license" if !rp.licenses.iter().any(|l| l == "weapon") => out.push(Row {
                    icon: "wallet",
                    dim: true,
                    rule_above: true,
                    reason: Some(t("rp.biz.good.no_license").to_owned()),
                    ..row(tf("rp.biz.good.buy", &[&1]), usd(g.price), Kind::Info)
                }),
                needs => {
                    if needs == "in_vehicle" {
                        out.push(Row { dim: true, ..row(t("rp.biz.good.in_vehicle"), "", Kind::Info) });
                    }
                    let many = matches!(g.effect.as_str(), "item" | "ammo");
                    let mut first = true;
                    for qty in GOODS_QTY.into_iter().filter(|q| (*q == 1 || many) && stock.is_none_or(|n| *q <= n)) {
                        out.push(Row { icon: "wallet", rule_above: first, ..row(tf("rp.biz.good.buy", &[&qty]), usd(g.price.saturating_mul(qty)), buy(qty, None)) });
                        first = false;
                    }
                    if first {
                        out.push(Row { dim: true, rule_above: true, ..row(t("rp.biz.good.out"), "", Kind::Info) });
                    }
                }
            }
            out
        }
        Page::BizManage => {
            let Some(g) = managed else { return vec![empty_row(m, "rp.biz.manage.none")] };
            let owner = g.role == "owner";
            let money = |n: Option<i64>| n.map_or_else(String::new, usd);
            let mut out = vec![Row { icon: "user", head: Some(g.name.clone()), ..row(t("rp.biz.you"), biz_role(&g.role), Kind::Info) }];
            let said = t(if g.open { "rp.biz.closed_now" } else { "rp.biz.opened_now" }).to_owned();
            out.push(Row {
                icon: "door",
                toggle: Some(g.open),
                sub: t("rp.biz.open_toggle.sub").to_owned(),
                ..row(t("rp.biz.open_toggle"), "", act("rp_biz_open", vec![of(g), ("open", if g.open { "0" } else { "1" }.to_owned())], false, said))
            });
            // A taxi company's and a logistics firm's shift is the taxi's line and the trucker's haul.
            if !matches!(g.btype.as_str(), "taxi" | "logistics") {
                out.push(shift_row(rp.biz_job.shift));
                if g.open && !g.staffed {
                    out.push(Row { dim: true, ..row(t("rp.biz.unstaffed"), "", Kind::Info) });
                }
            }
            // The money: the till, the account, the loan, the tax.
            out.push(Row { icon: "wallet", head: Some(t("rp.biz.money").to_owned()), sub: t("rp.biz.till.sub").to_owned(), ..row(t("rp.biz.till"), money(g.till), Kind::Info) });
            out.push(Row { icon: "arrow", ..row(t("rp.biz.collect"), "", Kind::BizMoney(BizMove::Collect)) });
            out.push(Row { icon: "building", sub: t("rp.biz.account.sub").to_owned(), ..row(t("rp.biz.account"), money(g.account), Kind::Info) });
            let owed = g.tax_due.filter(|d| *d > 0);
            if owner {
                out.push(Row { icon: "arrow", ..row(t("rp.biz.deposit"), "", Kind::BizMoney(BizMove::Deposit)) });
                out.push(Row {
                    icon: "arrow",
                    dim: owed.is_some(),
                    reason: owed.map(|_| t("rp.refused.tax_due").to_owned()),
                    ..row(t("rp.biz.withdraw"), "", if owed.is_some() { Kind::Info } else { Kind::BizMoney(BizMove::Withdraw) })
                });
            }
            if g.loan.is_some() || g.loan_max.is_some() {
                let of_most = g.loan_max.map_or_else(String::new, |x| tf("rp.biz.loan.most", &[&grouped(x)]));
                out.push(Row { icon: "card", sub: of_most, ..row(t("rp.biz.loan.now"), usd(g.loan.unwrap_or(0)), Kind::Info) });
                if owner {
                    out.push(Row { icon: "arrow", ..row(t("rp.biz.loan"), "", Kind::BizMoney(BizMove::Loan)) });
                    if g.loan.is_some_and(|l| l > 0) {
                        out.push(Row { icon: "arrow", ..row(t("rp.biz.repay"), "", Kind::BizMoney(BizMove::Repay)) });
                    }
                }
            }
            if let Some(tax) = g.tax_day {
                let paid = match (owed, g.tax_left_s) {
                    (Some(d), _) => tf("rp.property.debt", &[&grouped(d)]),
                    (None, Some(s)) if s > 0 => tf("rp.property.paid_for", &[&days_hours(s)]),
                    _ => String::new(),
                };
                out.push(Row { icon: "flag", sub: paid, value_tone: owed.map(|_| BAD), ..row(t("rp.property.tax_day"), usd(tax), Kind::Info) });
            }
            // The store: each good with its price, to its page.
            let mut head = Some(g.cap.map_or_else(|| t("rp.biz.stock").to_owned(), |c| tf("rp.biz.stock.cap", &[&c])));
            for s in &rp.biz_stock {
                let mut sub = vec![tf("rp.biz.good.stock", &[&s.stock])];
                if s.incoming > 0 {
                    sub.push(tf("rp.biz.stock.incoming", &[&s.incoming]));
                }
                let title = if s.title.is_empty() { s.good.clone() } else { s.title.clone() };
                out.push(Row { icon: "wallet", head: head.take(), sub: sub.join(" · "), ..row(title, good_price(&s.good, s.price), Kind::BizGo(Page::BizGood, s.good.clone())) });
            }
            let mut head = Some(t("rp.biz.orders").to_owned());
            for o in &rp.biz_orders {
                let mut sub = vec![match o.state.as_str() {
                    "open" => t("rp.biz.order.open").to_owned(),
                    "taken" if !o.by.is_empty() => tf("rp.biz.order.taken_by", &[&o.by]),
                    "taken" => t("rp.biz.order.taken").to_owned(),
                    "express" => t("rp.biz.order.express").to_owned(),
                    other => other.to_owned(),
                }];
                sub.extend(o.cost.map(|c| tf("rp.biz.order.goods", &[&grouped(c)])));
                sub.extend(o.fee.map(|f| tf("rp.biz.order.fee", &[&grouped(f)])));
                sub.extend(o.age_s.map(|a| tf("rp.biz.order.age", &[&left_text(a)])));
                out.push(Row { icon: "clock", head: head.take(), sub: sub.join(" · "), ..row(o.text.clone(), "", Kind::Info) });
            }
            let mut head = Some(t("rp.biz.upgrades").to_owned());
            for u in &rp.biz_upgrades {
                let title = if u.title.is_empty() { u.what.clone() } else { u.title.clone() };
                let full = u.level >= u.max;
                let value = if full { t("rp.biz.upgrade.max").to_owned() } else { money(u.cost) };
                let kind = if full || !owner { Kind::Info } else { act("rp_biz_upgrade", vec![of(g), ("what", u.what.clone())], true, tf("rp.biz.upgrade.done", &[&title])) };
                out.push(Row { icon: "shield", head: head.take(), dim: full, sub: tf("rp.biz.upgrade.level", &[&u.level, &u.max]), ..row(title, value, kind) });
            }
            out.push(Row { icon: "users", rule_above: true, sub: t("rp.biz.staff.sub").to_owned(), ..row(t("rp.biz.staff"), rp.biz_staff.len().to_string(), Kind::Go(Page::BizStaff)) });
            let mut head = Some(t("rp.biz.stats").to_owned());
            for (key, x) in [("rp.biz.stats.day", &g.day), ("rp.biz.stats.week", &g.week)] {
                if *x == linkomods::RpBizStats::default() {
                    continue;
                }
                let sub = tf("rp.biz.stats.sub", &[&x.sales.unwrap_or(0), &grouped(x.spent.unwrap_or(0))]);
                out.push(Row { head: head.take(), sub, value_tone: Some(OK), ..row(t(key), usd(x.revenue.unwrap_or(0)), Kind::Info) });
            }
            out.push(Row { icon: "book", rule_above: true, ..row(t("rp.biz.log"), "", Kind::Go(Page::BizLog)) });
            if owner {
                out.push(Row {
                    icon: "logout",
                    sub: t("rp.biz.sell.sub").to_owned(),
                    ..row(t("rp.biz.sell"), money(g.sell_price), act("rp_biz_sell", vec![of(g)], true, tf("rp.property.sold_it", &[&g.name])))
                });
            }
            out
        }
        Page::BizAmount => {
            let (Some(g), Some(mv)) = (managed, m.biz_move) else { return Vec::new() };
            let most = mv.most(g, rp.bank);
            let mut out = vec![Row { head: Some(t(mv.title()).to_owned()), ..row(t(&format!("{}.about", mv.title())), usd(most), Kind::Info) }];
            for a in amounts(most) {
                let label = if a == most { tf("rp.biz.amount.all", &[&grouped(a)]) } else { usd(a) };
                let done = tf(&format!("{}.done", mv.title()), &[&grouped(a)]);
                out.push(Row { icon: "wallet", ..row(label, "", act(mv.cmd(), vec![of(g), ("amount", a.to_string())], mv.twice(), done)) });
            }
            if most <= 0 {
                out.push(Row { dim: true, ..row(t("rp.biz.amount.none"), "", Kind::Info) });
            }
            out
        }
        Page::BizGood => {
            let Some(g) = managed else { return vec![empty_row(m, "rp.biz.manage.none")] };
            let Some(s) = rp.biz_stock.iter().find(|s| s.good == m.biz_item) else { return vec![empty_row(m, "rp.biz.goods.none")] };
            let title = if s.title.is_empty() { s.good.clone() } else { s.title.clone() };
            let price = |p: i64| good_price(&s.good, p);
            let bounds = match (s.min, s.max) {
                (Some(lo), Some(hi)) => tf("rp.biz.price.bounds", &[&price(lo), &price(hi)]),
                _ => String::new(),
            };
            let mut out = vec![Row { icon: "wallet", head: Some(title.clone()), sub: bounds, ..row(t("rp.biz.price"), price(s.price), Kind::Info) }];
            // Down and up by a twentieth of the base price, inside the bounds; and back to the base.
            let step = (s.base.unwrap_or(s.price) / 20).max(1);
            let inside = |p: i64| p.max(s.min.unwrap_or(1)).min(s.max.unwrap_or(i64::MAX));
            let set = |key: &str, to: i64| Row {
                icon: "arrow",
                ..row(tf(key, &[&price(to)]), "", act("rp_biz_price", vec![of(g), ("good", s.good.clone()), ("price", to.to_string())], false, tf("rp.biz.price.set", &[&title, &price(to)])))
            };
            let (down, up) = (inside(s.price.saturating_sub(step)), inside(s.price.saturating_add(step)));
            if down < s.price {
                out.push(set("rp.biz.price.down", down));
            }
            if up > s.price {
                out.push(set("rp.biz.price.up", up));
            }
            if let Some(base) = s.base.filter(|b| *b != s.price && inside(*b) == *b) {
                out.push(set("rp.biz.price.base", base));
            }
            // The store, and orders to the supplier for what room it has.
            let holds = g.cap.map_or_else(|| s.stock.to_string(), |c| tf("rp.garage.slots_value", &[&s.stock, &c]));
            let coming = if s.incoming > 0 { tf("rp.biz.stock.incoming", &[&s.incoming]) } else { String::new() };
            out.push(Row { icon: "building", head: Some(t("rp.biz.stock").to_owned()), sub: coming, ..row(t("rp.biz.good.in_stock"), holds, Kind::Info) });
            if let Some(c) = s.cost {
                out.push(row(t("rp.biz.stock.cost"), usd(c), Kind::Info));
            }
            let qtys = order_qtys(g.cap.map(|c| c.saturating_sub(s.stock).saturating_sub(s.incoming)));
            for (express, key, done) in [(false, "rp.biz.order.head", "rp.biz.order.done"), (true, "rp.biz.order.express_head", "rp.biz.order.done_express")] {
                let mut head = Some(t(key).to_owned());
                for q in &qtys {
                    // An express order's goods cost more, by the server's own percent: not said here.
                    let value = s.cost.filter(|_| !express).map_or_else(String::new, |c| tf("rp.biz.order.goods", &[&grouped(c.saturating_mul(*q))]));
                    let keys = vec![of(g), ("good", s.good.clone()), ("qty", q.to_string()), ("express", if express { "1" } else { "0" }.to_owned())];
                    out.push(Row { icon: if express { "clock" } else { "car" }, head: head.take(), ..row(tf("rp.supply.units", &[q]), value, act("rp_biz_order", keys, false, tf(done, &[&title, q]))) });
                }
            }
            if qtys.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.biz.order.full"), "", Kind::Info) });
            }
            out
        }
        Page::BizStaff => {
            let Some(g) = managed else { return vec![empty_row(m, "rp.biz.manage.none")] };
            let owner = g.role == "owner";
            let wage_text = |w: i64| tf("rp.biz.wage_value", &[&grouped(w)]);
            // A manager hires and fires workers only.
            let mut out = Vec::new();
            for p in &rp.biz_staff {
                let mut sub = vec![biz_role(&p.role)];
                sub.extend(p.wage.map(wage_text));
                sub.push(t(if p.on_shift { "rp.biz.on_shift" } else if p.online { "rp.biz.staff.online" } else { "rp.biz.staff.offline" }).to_owned());
                let may = owner || p.role == "worker";
                let kind = if may { act("rp_biz_fire", vec![of(g), ("passport", p.passport.clone())], true, tf("rp.biz.fired", &[&p.name])) } else { Kind::Info };
                out.push(Row { icon: "user", sub: sub.join(" · "), ..row(p.name.clone(), if may { t("rp.biz.fire") } else { "" }, kind) });
            }
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.biz.staff.none"), "", Kind::Info) });
            }
            let hire = |role: &'static str| Kind::WriteTo(Write::Hire { id: g.id.clone(), role });
            out.push(Row { icon: "users", head: Some(t("rp.biz.hire").to_owned()), sub: t("rp.biz.hire.sub").to_owned(), ..row(t("rp.biz.hire.worker"), "", hire("worker")) });
            if owner {
                out.push(Row { icon: "users", ..row(t("rp.biz.hire.manager"), "", hire("manager")) });
                let mut head = Some(t("rp.biz.wages").to_owned());
                for (role, wage) in [("manager", g.wage_manager), ("worker", g.wage_worker)] {
                    let Some(w) = wage else { continue };
                    out.push(Row { head: head.take(), ..row(biz_role(role), wage_text(w), Kind::Info) });
                    for (key, to) in [("rp.biz.price.down", w.saturating_sub(WAGE_STEP)), ("rp.biz.price.up", w.saturating_add(WAGE_STEP))] {
                        if to >= 0 {
                            let keys = vec![of(g), ("role", role.to_owned()), ("wage", to.to_string())];
                            out.push(Row { icon: "arrow", ..row(tf(key, &[&usd(to)]), "", act("rp_biz_wage", keys, false, tf("rp.biz.wage.set", &[&biz_role(role), &grouped(to)]))) });
                        }
                    }
                }
            }
            out
        }
        Page::BizLog => {
            if managed.is_none() {
                return vec![empty_row(m, "rp.biz.manage.none")];
            }
            // The newest first, whichever way the mod wrote them.
            let mut list: Vec<&linkomods::RpBizLog> = rp.biz_log.iter().collect();
            list.sort_by_key(|l| std::cmp::Reverse(l.at));
            let mut out: Vec<Row> = list
                .into_iter()
                .map(|l| {
                    let mut sub = Vec::new();
                    if l.at > 0 {
                        sub.push(when(l.at));
                    }
                    if !l.who.is_empty() {
                        sub.push(l.who.clone());
                    }
                    let (value, tone) = match l.amount {
                        Some(a) if a < 0 => (format!("− $ {}", grouped(a.saturating_abs())), Some(BAD)),
                        Some(a) if a > 0 => (format!("+ $ {}", grouped(a)), Some(OK)),
                        _ => (String::new(), None),
                    };
                    Row { sub: sub.join(" · "), value_tone: tone, ..row(if l.text.is_empty() { l.kind.clone() } else { l.text.clone() }, value, Kind::Info) }
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.biz.log.none"), "", Kind::Info) });
            }
            out.push(Row { icon: "repeat", rule_above: true, ..row(t("rp.biz.log.more"), "", act("rp_biz_log", vec![("id", m.biz_id.clone())], false, t("rp.biz.log.loaded").to_owned())) });
            out
        }
        Page::Inventory => {
            let mut out: Vec<Row> = rp
                .items
                .iter()
                .filter(|i| i.n > 0)
                .map(|i| {
                    let title = if i.title.is_empty() { i.item.clone() } else { i.title.clone() };
                    // What using one does, where F10 has the words and the server the number.
                    let effect = match (i.effect.as_str(), i.amount) {
                        ("heal" | "armor" | "drunk", Some(a)) => tf(&format!("rp.inv.effect.{}", i.effect), &[&a]),
                        ("repair" | "refuel", _) => t(&format!("rp.inv.effect.{}", i.effect)).to_owned(),
                        _ => String::new(),
                    };
                    Row { icon: "wallet", sub: effect, ..row(title.clone(), tf("rp.inv.count", &[&i.n]), act("rp_item_use", vec![("item", i.item.clone())], false, tf("rp.inv.used", &[&title]))) }
                })
                .collect();
            if out.is_empty() {
                out.push(empty_row(m, "rp.inv.none"));
            }
            if let Some(max) = rp.inventory_max {
                out.insert(0, Row { icon: "building", ..row(t("rp.inv.max"), max.to_string(), Kind::Info) });
            }
            out
        }
        Page::Supply => {
            let mut out = Vec::new();
            // The one taken: the server lists it apart from the open ones.
            let busy = !rp.supply_mine.is_empty();
            if busy {
                let mine = rp.supply.iter().find(|o| o.id == rp.supply_mine);
                let name = mine.map(|o| o.name.clone()).or_else(|| (!rp.job.point.is_empty()).then(|| rp.job.point.clone())).unwrap_or_else(|| tf("rp.supply.number", &[&rp.supply_mine]));
                let fee = mine.and_then(|o| o.fee).or(rp.job.pay).map_or_else(String::new, usd);
                out.push(Row { icon: "car", head: Some(t("rp.supply.mine").to_owned()), sub: t("rp.supply.mine.sub").to_owned(), value_tone: Some(ACCENT_FG), ..row(name, fee, Kind::Info) });
                out.push(Row { icon: "x", ..row(t("rp.supply.drop"), "", act("rp_supply_drop", Vec::new(), false, t("rp.supply.dropped").to_owned())) });
            }
            let mut head = Some(t("rp.supply.open").to_owned());
            for o in rp.supply.iter().filter(|o| o.id != rp.supply_mine) {
                let mut sub = Vec::new();
                if !o.btype.is_empty() {
                    sub.push(biz_type(&o.btype, ""));
                }
                sub.extend(o.units.map(|u| tf("rp.supply.units", &[&u])));
                sub.extend(o.dist_m.map(|d| tf("rp.give.dist", &[&d])));
                sub.extend(o.age_s.map(|a| tf("rp.supply.age", &[&left_text(a)])));
                let kind = if busy { Kind::Info } else { act("rp_supply_take", vec![("id", o.id.clone())], false, tf("rp.supply.taken", &[&o.name])) };
                out.push(Row {
                    icon: "building",
                    head: head.take(),
                    sub: sub.join(" · "),
                    dim: busy,
                    reason: busy.then(|| t("rp.supply.busy").to_owned()),
                    ..row(o.name.clone(), o.fee.map_or_else(String::new, usd), kind)
                });
            }
            if head.is_some() && !busy {
                out.push(Row { head, ..empty_row(m, "rp.supply.none") });
            }
            out.push(Row { dim: true, rule_above: true, ..row(t("rp.supply.about"), "", Kind::Info) });
            out
        }
        _ => Vec::new(),
    }
}

/// Time left in words: «1 ч 5 мин», «4 мин 30 с».
fn left_text(s: i64) -> String {
    let s = s.max(0);
    if s >= 3600 { tf("rp.time.hm", &[&(s / 3600), &(s % 3600 / 60)]) } else { tf("rp.time.ms", &[&(s / 60), &(s % 60)]) }
}

/// A long text as rows of whole sentences, each some three lines on the panel (the painter breaks
/// a row's lines itself, and the list scrolls by rows); a sentence without end is broken at a space.
fn paragraphs(text: &str) -> Vec<String> {
    const FULL: usize = 110;
    const MOST: usize = 240;
    let mut out: Vec<String> = Vec::new();
    for word in text.split_whitespace() {
        match out.last_mut() {
            Some(row) if !(row.chars().count() >= FULL && row.ends_with(['.', '!', '?', '…'])) && row.chars().count() + 1 + word.chars().count() <= MOST => {
                row.push(' ');
                row.push_str(word);
            }
            _ => out.push(word.to_owned()),
        }
    }
    out
}

/// The licence test's state in a few words.
fn exam_state_text(e: &linkomods::RpExam) -> String {
    match e.state.as_str() {
        "asking" => tf("rp.exam.progress", &[&e.q, &e.total]),
        "passed" => t("rp.exam.passed").to_owned(),
        "failed" => t("rp.exam.failed").to_owned(),
        _ => t("rp.exam.ready").to_owned(),
    }
}

/// The rows of the election and the mayor's panel, the licence test, the applications, the arrest,
/// the lawyer's calls and the police's cases.
fn law_rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    match m.page {
        Page::Election => {
            let e = &rp.election;
            let mut out = Vec::new();
            if !e.mayor_name.is_empty() {
                out.push(Row { icon: "user", ..row(t("rp.elect.mayor_now"), e.mayor_name.clone(), Kind::Info) });
            }
            if e.mayor {
                out.push(Row { icon: "sliders", value_tone: Some(ACCENT_FG), ..row(t("rp.mayor"), "", Kind::Go(Page::Mayor)) });
            }
            let stage = e.stage.as_str();
            if stage.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.elect.none"), "", Kind::Info) });
                return out;
            }
            let left = e.left_s.filter(|_| stage != "done").map_or_else(String::new, left_text);
            out.push(Row { icon: "clock", head: Some(t(&format!("rp.elect.stage.{stage}")).to_owned()), ..row(t("rp.elect.left"), left, Kind::Info) });
            if stage == "done" && !e.winner.is_empty() {
                out.push(Row { icon: "check", value_tone: Some(ACCENT_FG), ..row(t("rp.elect.winner"), e.winner.clone(), Kind::Info) });
            }
            if stage == "nominate" && e.me != "candidate" {
                let fee = e.fee.map_or_else(String::new, |f| format!("$ {}", grouped(f)));
                out.push(Row { icon: "flag", sub: t("rp.elect.nominate.sub").to_owned(), ..row(t("rp.elect.nominate"), fee, Kind::WriteTo(Write::Program)) });
            }
            let mut head = Some(t("rp.elect.candidates").to_owned());
            for c in &rp.candidates {
                let name = if c.me { tf("rp.elect.you", &[&c.name]) } else { c.name.clone() };
                let (value, kind, tone) = if stage == "done" {
                    (c.votes.map_or_else(String::new, |v| tf("rp.elect.votes", &[&v])), Kind::Info, None)
                } else if e.me == "voted" && e.vote == c.id {
                    (t("rp.elect.your_vote").to_owned(), Kind::Info, Some(ACCENT_FG))
                } else if stage == "vote" && e.me != "voted" && !c.me {
                    (t("rp.elect.vote").to_owned(), act("rp_elect_vote", vec![("id", c.id.clone())], true, tf("rp.elect.voted", &[&c.name])), None)
                } else {
                    (String::new(), Kind::Info, None)
                };
                out.push(Row { icon: "user", head: head.take(), sub: c.program.clone(), value_tone: tone, ..row(name, value, kind) });
            }
            if head.is_some() {
                out.push(Row { dim: true, head, ..row(t("rp.elect.no_candidates"), "", Kind::Info) });
            }
            out
        }
        Page::Mayor => {
            let e = &rp.election;
            let mut out = Vec::new();
            if let Some(tax) = e.tax {
                let bounds = match (e.tax_min, e.tax_max) {
                    (Some(lo), Some(hi)) => tf("rp.mayor.bounds", &[&lo, &hi]),
                    _ => String::new(),
                };
                out.push(Row { icon: "wallet", head: Some(t("rp.mayor.tax").to_owned()), sub: bounds, ..row(t("rp.mayor.tax_now"), format!("{tax} %"), Kind::Info) });
                for (key, to) in [("rp.mayor.tax_down", tax - 1), ("rp.mayor.tax_up", tax + 1)] {
                    let inside = e.tax_min.is_none_or(|lo| to >= lo) && e.tax_max.is_none_or(|hi| to <= hi);
                    if inside && to >= 0 {
                        out.push(Row { icon: "arrow", ..row(tf(key, &[&to]), "", act("rp_mayor_tax", vec![("tax", to.to_string())], false, tf("rp.mayor.tax_set", &[&to]))) });
                    }
                }
            }
            out.push(Row { icon: "chat", rule_above: !out.is_empty(), ..row(t("rp.mayor.announce"), "", Kind::WriteTo(Write::Announce)) });
            let chief = if e.police_chief.is_empty() { t("rp.mayor.no_chief").to_owned() } else { e.police_chief.clone() };
            out.push(Row { icon: "shield", ..row(t("rp.mayor.chief"), chief, Kind::WriteTo(Write::Chief)) });
            out
        }
        Page::Exam => {
            let e = &rp.exam;
            if e.kind.is_empty() {
                return vec![Row { dim: true, ..row(t("rp.exam.not_here"), "", Kind::Info) }];
            }
            let title = if e.title.is_empty() { t("rp.exam").to_owned() } else { e.title.clone() };
            let mut out = Vec::new();
            match e.state.as_str() {
                "asking" => {
                    out.push(Row { head: Some(tf("rp.exam.progress", &[&e.q, &e.total])), dim: true, ..row(tf("rp.exam.right", &[&e.right, &e.need]), "", Kind::Info) });
                    for line in paragraphs(&e.question) {
                        out.push(row(line, "", Kind::Info));
                    }
                    let mut head = Some(t("rp.exam.answers").to_owned());
                    for (i, a) in rp.exam_answers.iter().enumerate() {
                        let letter = char::from(b'A' + (i as u8 % 26)).to_string();
                        out.push(Row { icon: "arrow", head: head.take(), ..row(a.text.clone(), letter, act("rp_exam_answer", vec![("q", e.q.to_string()), ("id", a.id.clone())], false, t("rp.exam.answered").to_owned())) });
                    }
                    out.push(Row { icon: "logout", rule_above: true, ..row(t("rp.exam.leave"), "", act("rp_exam_leave", Vec::new(), false, t("rp.exam.left").to_owned())) });
                }
                "passed" | "failed" => {
                    let passed = e.state == "passed";
                    out.push(Row {
                        icon: if passed { "check" } else { "x" },
                        head: Some(title),
                        value_tone: Some(if passed { ACCENT_FG } else { BAD }),
                        ..row(t(if passed { "rp.exam.passed" } else { "rp.exam.failed" }), tf("rp.exam.score", &[&e.right, &e.total]), Kind::Info)
                    });
                    if !passed {
                        out.push(Row { dim: true, ..row(tf("rp.exam.need", &[&e.need]), "", Kind::Info) });
                        out.push(exam_start(e));
                    }
                }
                _ => {
                    out.push(Row { head: Some(title), ..row(t("rp.exam.questions"), e.total.to_string(), Kind::Info) });
                    if e.need > 0 {
                        out.push(row(t("rp.exam.need_right"), e.need.to_string(), Kind::Info));
                    }
                    out.push(exam_start(e));
                }
            }
            out
        }
        Page::Arrest => {
            let x = &rp.arrest;
            if x.state.is_empty() {
                return vec![Row { dim: true, ..row(t("rp.arrest.free"), "", Kind::Info) }];
            }
            let mut out = vec![Row { icon: "alert", head: Some(t(&format!("rp.arrest.state.{}", if x.state == "jailed" { "jailed" } else { "held" })).to_owned()), ..row(t("rp.arrest.by"), x.by.clone(), Kind::Info) }];
            if let Some(left) = x.left_s {
                let term = x.term_s.map_or_else(String::new, |s| tf("rp.arrest.of", &[&left_text(s)]));
                out.push(Row { value_tone: Some(BAD), sub: term, ..row(t("rp.arrest.left"), left_text(left), Kind::Info) });
            }
            let mut head = Some(t("rp.arrest.charges").to_owned());
            for c in &rp.charges {
                let mut what = Vec::new();
                if let Some(s) = c.term_s.filter(|s| *s > 0) {
                    what.push(left_text(s));
                }
                if let Some(f) = c.fine {
                    what.push(format!("$ {}", grouped(f)));
                }
                out.push(Row { icon: "flag", head: head.take(), ..row(c.title.clone(), what.join(" · "), Kind::Info) });
            }
            let lawyer = match x.lawyer_state.as_str() {
                "" => Row { icon: "book", rule_above: true, ..row(t("rp.arrest.ask_lawyer"), "", act("rp_lawyer_ask", Vec::new(), false, t("rp.arrest.lawyer_asked").to_owned())) },
                state => {
                    let what = t(&format!("rp.arrest.lawyer.{}", if ["coming", "here"].contains(&state) { state } else { "asked" })).to_owned();
                    let value = if x.lawyer_name.is_empty() { what } else { format!("{what} · {}", x.lawyer_name) };
                    Row { icon: "book", rule_above: true, value_tone: Some(ACCENT_FG), ..row(t("rp.lawyer"), value, Kind::Info) }
                }
            };
            out.push(lawyer);
            out.push(Row {
                icon: "chat",
                toggle: Some(x.silent),
                sub: t("rp.arrest.silent.sub").to_owned(),
                ..row(t("rp.arrest.silent"), "", act("rp_silent", vec![("on", if x.silent { "0" } else { "1" }.to_owned())], false, t(if x.silent { "rp.arrest.silent_off" } else { "rp.arrest.silent_on" }).to_owned()))
            });
            if let Some(bail) = x.bail.filter(|b| *b > 0) {
                out.push(Row { icon: "wallet", ..row(t("rp.arrest.bail"), format!("$ {}", grouped(bail)), act("rp_bail_pay", Vec::new(), true, t("rp.arrest.bailed").to_owned())) });
            }
            out
        }
        Page::Lawyer => {
            let mut out: Vec<Row> = rp
                .lawyer_calls
                .iter()
                .map(|c| {
                    let value = c.term_s.map_or_else(String::new, left_text);
                    Row { icon: "user", sub: c.charges.clone(), value_tone: c.mine.then_some(ACCENT_FG), ..row(c.name.clone(), value, Kind::LawyerPick(c.clone())) }
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.lawyer.none"), "", Kind::Info) });
            }
            out
        }
        Page::LawyerCall => {
            let Some(c) = &m.lawyer_call else { return Vec::new() };
            // The call as the status has it now (taken since it was opened, say).
            let c = rp.lawyer_calls.iter().find(|x| x.id == c.id).unwrap_or(c);
            let mut out = vec![Row { head: Some(c.name.clone()), ..row(t("rp.apply.passport"), super::rp::passport_text(&c.passport), Kind::Info) }];
            for line in paragraphs(&c.charges) {
                out.push(Row { dim: true, ..row(line, "", Kind::Info) });
            }
            if let Some(s) = c.term_s {
                out.push(row(t("rp.arrest.left"), left_text(s), Kind::Info));
            }
            if let Some(d) = c.dist_m {
                out.push(row(t("rp.lawyer.dist"), tf("rp.give.dist", &[&d]), Kind::Info));
            }
            let id = vec![("id", c.id.clone())];
            if c.mine {
                let bail = c.bail.map_or_else(String::new, |b| format!("$ {}", grouped(b)));
                out.push(Row { icon: "wallet", rule_above: true, ..row(t("rp.lawyer.bail"), bail, act("rp_lawyer_bail", id.clone(), false, tf("rp.lawyer.bail_asked", &[&c.name]))) });
                out.push(Row { icon: "clock", ..row(t("rp.lawyer.reduce"), "", act("rp_lawyer_reduce", id, false, tf("rp.lawyer.reduce_asked", &[&c.name]))) });
            } else {
                out.push(Row { icon: "check", rule_above: true, ..row(t("rp.lawyer.accept"), "", act("rp_lawyer_accept", id, false, tf("rp.lawyer.accepted", &[&c.name]))) });
            }
            out
        }
        Page::Suspects => {
            let mut out: Vec<Row> = rp
                .suspects
                .iter()
                .map(|x| {
                    let stars = "★".repeat(x.stars.min(5) as usize);
                    let mut sub = if x.reason.is_empty() { stars } else { format!("{stars} {}", x.reason) };
                    // The department leading the case, where it is not one's own.
                    if !x.lead_short.is_empty() && x.lead != rp.dept.key("dept") {
                        sub = format!("{sub} · {}", x.lead_short);
                    }
                    let value = if x.held { t("rp.case.held").to_owned() } else { x.dist_m.map_or_else(String::new, |d| tf("rp.give.dist", &[&d])) };
                    Row { icon: "user", sub, value_tone: x.held.then_some(ACCENT_FG), ..row(x.name.clone(), value, Kind::SuspectPick(x.clone())) }
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.case.none"), "", Kind::Info) });
            }
            out
        }
        Page::Case => {
            let Some(x) = &m.suspect else { return Vec::new() };
            let x = rp.suspects.iter().find(|s| s.uid == x.uid).unwrap_or(x);
            let mut out = vec![Row { head: Some(x.name.clone()), ..row(t("rp.apply.passport"), super::rp::passport_text(&x.passport), Kind::Info) }];
            out.push(Row { value_tone: Some(BAD), ..row(t("rp.case.stars"), "★".repeat(x.stars.min(5) as usize), Kind::Info) });
            if !x.reason.is_empty() {
                out.push(row(t("rp.case.reason"), x.reason.clone(), Kind::Info));
            }
            // The department leading the case, where they are, and passing it to another.
            if !x.lead.is_empty() {
                let lead = if x.lead_title.is_empty() { x.lead_short.clone() } else { x.lead_title.clone() };
                out.push(Row { sub: if x.zone_title == lead { String::new() } else { x.zone_title.clone() }, ..row(t("rp.dept.case.lead"), lead, Kind::Info) });
            }
            if dept::has(rp) && (x.lead.is_empty() || x.lead == rp.dept.key("dept")) {
                out.push(Row { icon: "arrow", ..row(t("rp.dept.case.pass"), "", Kind::DeptPick(dept::Pick::Case { uid: x.uid.clone(), name: x.name.clone() })) });
            }
            let mut head = Some(t("rp.case.charges").to_owned());
            for c in &rp.charge_kinds {
                let mut what = Vec::new();
                if let Some(s) = c.term_s.filter(|s| *s > 0) {
                    what.push(left_text(s));
                }
                if let Some(f) = c.fine {
                    what.push(format!("$ {}", grouped(f)));
                }
                let on = m.charges_picked.contains(&c.code);
                out.push(Row { head: head.take(), toggle: Some(on), sub: what.join(" · "), ..row(c.title.clone(), "", Kind::ChargeToggle(c.code.clone())) });
            }
            let picked: Vec<String> = rp.charge_kinds.iter().filter(|c| m.charges_picked.contains(&c.code)).map(|c| c.code.clone()).collect();
            let none = picked.is_empty() && !rp.charge_kinds.is_empty();
            out.push(Row {
                icon: "check",
                rule_above: true,
                dim: none,
                reason: none.then(|| t("rp.case.pick").to_owned()),
                ..row(t("rp.case.book"), "", if none { Kind::Info } else { act("rp_case_book", vec![("uid", x.uid.clone()), ("charges", picked.join(","))], false, tf("rp.case.booked", &[&x.name])) })
            });
            out.extend(cuffs::rows(m, rp, x));
            out.extend(fine::frisk_rows(rp, x));
            // The convoy: lead them, seat them in the car, take them out.
            let uid = || vec![("uid", x.uid.clone())];
            out.push(Row {
                icon: "users",
                rule_above: true,
                toggle: Some(x.escort),
                ..row(
                    t("rp.case.escort"),
                    "",
                    act("rp_escort", vec![("uid", x.uid.clone()), ("on", if x.escort { "0" } else { "1" }.to_owned())], false, tf(if x.escort { "rp.case.escort_off" } else { "rp.case.escort_on" }, &[&x.name])),
                )
            });
            if x.seated {
                out.push(Row { icon: "door", ..row(t("rp.case.unseat"), "", act("rp_unseat", uid(), false, tf("rp.case.unseated", &[&x.name]))) });
            } else {
                out.push(Row { icon: "car", ..row(t("rp.case.seat"), "", act("rp_seat", uid(), false, tf("rp.case.seated", &[&x.name]))) });
            }
            out
        }
        _ => Vec::new(),
    }
}

/// «Начать тест» (for $, pressed twice).
fn exam_start(e: &linkomods::RpExam) -> Row {
    let price = e.price.filter(|p| *p > 0);
    Row {
        icon: "arrow",
        rule_above: true,
        ..row(t("rp.exam.start"), price.map_or_else(String::new, |p| format!("$ {}", grouped(p))), act("rp_exam_start", vec![("kind", e.kind.clone())], price.is_some(), t("rp.exam.started").to_owned()))
    }
}

/// A passport's number as typed (spaces and all): six digits, or why not.
fn passport_number(text: &str) -> Result<String, String> {
    let number: String = text.chars().filter(|c| !c.is_whitespace()).collect();
    if number.len() == 6 && number.bytes().all(|b| b.is_ascii_digit()) { Ok(number) } else { Err(t("rp.write.bad_passport").to_owned()) }
}

/// What [`Kind::WriteSend`] sends: the order and its keys, and what to say when done; or why not.
fn write_order(w: &Write, typed: &str) -> Result<(&'static str, Vec<(&'static str, String)>, String), String> {
    let text = capital(typed);
    // A mechanic is called with no words too.
    if text.is_empty() && !matches!(w, Write::Mech { .. }) {
        return Err(t("rp.write.empty").to_owned());
    }
    Ok(match w {
        Write::Mech { kind, vehicle, .. } => {
            let mut keys = vec![("kind", (*kind).to_owned())];
            if !vehicle.is_empty() {
                keys.push(("vehicle", vehicle.clone()));
            }
            if !text.is_empty() {
                keys.push(("text", text));
            }
            ("rp_mech_call", keys, t("rp.mech.called").to_owned())
        }
        Write::Sms { to, name } => ("rp_sms", vec![("to", to.clone()), ("text", text)], tf("rp.write.sent", &[name])),
        Write::Call { service } => {
            // `fire_crash`, `fire_water`: the fire service, with what the call is about.
            let mut keys = match service.split_once('_') {
                Some((to, kind)) => vec![("service", to.to_owned()), ("kind", kind.to_owned())],
                None => vec![("service", (*service).to_owned())],
            };
            keys.push(("text", text));
            ("rp_call", keys, t("rp.write.called").to_owned())
        }
        Write::Contact => {
            let (number, note) = text.split_once(' ').unwrap_or((&text, ""));
            let number: String = number.chars().filter(|c| !c.is_whitespace()).collect();
            if number.len() != 6 || !number.bytes().all(|b| b.is_ascii_digit()) {
                return Err(t("rp.write.bad_number").to_owned());
            }
            let note = note.trim().to_owned();
            ("rp_contact_add", vec![("passport", number), ("note", note.clone())], tf("rp.phone.added", &[&note]))
        }
        Write::Crime(a) => return a.order(text),
        Write::Program => ("rp_elect_nominate", vec![("program", text)], t("rp.elect.nominated").to_owned()),
        Write::Announce => ("rp_mayor_announce", vec![("text", text)], t("rp.mayor.announced").to_owned()),
        Write::Chief => {
            let number: String = text.chars().filter(|c| !c.is_whitespace()).collect();
            if number.len() != 6 || !number.bytes().all(|b| b.is_ascii_digit()) {
                return Err(t("rp.write.bad_number").to_owned());
            }
            ("rp_mayor_chief", vec![("passport", number)], t("rp.mayor.chief_set").to_owned())
        }
        Write::Apply { faction, dept, title, why, exp, .. } => {
            let mut keys = vec![("faction", faction.clone()), ("text", why.clone()), ("exp", exp.clone()), ("hours", text)];
            if !dept.is_empty() {
                keys.push(("dept", dept.clone()));
            }
            ("rp_faction_apply", keys, tf("rp.apply.sent", &[title]))
        }
        Write::Reject { id, name } => ("rp_application_reject", vec![("id", id.clone()), ("reason", text)], tf("rp.apply.rejected", &[name])),
        Write::Uncuff { cmd, uid, done, .. } => {
            (*cmd, vec![("uid", uid.clone()), ("reason", text.chars().take(120).collect())], done.clone())
        }
        Write::Fine { uid, name, max } => {
            let (amount, reason) = fine::typed(&text, *max)?;
            ("rp_police_fine", vec![("uid", uid.clone()), ("amount", amount.to_string()), ("reason", reason)], tf("rp.police.fine.done", &[name]))
        }
        Write::HouseKey { id } => {
            let number = passport_number(&text)?;
            ("rp_property_key_give", vec![("id", id.clone()), ("passport", number)], t("admin.done").to_owned())
        }
        Write::Hire { id, role } => {
            let number = passport_number(&text)?;
            let done = tf("rp.biz.hired", &[&super::rp::passport_text(&number)]);
            ("rp_biz_hire", vec![("id", id.clone()), ("passport", number), ("role", (*role).to_owned())], done)
        }
        Write::City(c) => return citylife::write_order(c, &text),
        Write::Police(a) => return a.order(text),
        // Kept in the draft or sent by `complaints::typed`.
        Write::Dial | Write::Complaint(_) => return Err(String::new()),
        // Kept in the draft or sent by `gov::typed`.
        Write::Gov(_) => return Err(String::new()),
    })
}

/// What was typed, trimmed, its first letter a capital (the keyboard writes small letters only).
fn capital(typed: &str) -> String {
    let mut chars = typed.trim().chars();
    chars.next().map(|c| c.to_uppercase().chain(chars).collect::<String>()).unwrap_or_default()
}

/// The page's title.
fn title(page: Page) -> &'static str {
    t(match page {
        Page::Main => "player.title",
        Page::Transport => "player.transport",
        Page::Teleport => "player.teleport",
        Page::Character => "player.character",
        Page::Balance => "player.balance",
        Page::Players => "player.players",
        Page::Rules => "player.rules",
        Page::ReportWho | Page::ReportWhy => "player.report",
        Page::Admin => "admin.panel",
        Page::AdminPlayers | Page::AdminPlayer => "admin.players",
        Page::AdminReports | Page::AdminReport => "admin.reports",
        Page::Money => "rp.money",
        Page::GiveWho => "rp.give",
        Page::Documents => "rp.documents",
        Page::ReviveWho => "rp.revive",
        Page::Job => "rp.job",
        Page::ShowWho => "rp.show",
        Page::Taxi => "rp.taxi",
        Page::Faction | Page::Member => "rp.faction",
        Page::InviteWho => "rp.faction.invite",
        Page::Homes | Page::HomeDays => "rp.homes",
        Page::Phone | Page::Contact => "rp.phone",
        Page::Write => "rp.write",
        Page::Property | Page::PropertyOne | Page::Owned => "rp.property",
        Page::Garage | Page::Vehicle => "rp.garage",
        Page::Places => "rp.places",
        Page::HowTo => "rp.howto",
        Page::Election => "rp.elect",
        Page::Mayor => "rp.mayor",
        Page::Exam => "rp.exam",
        Page::Applications => "rp.apply.list",
        Page::Calls => "rp.service.calls",
        Page::Arrest => "rp.arrest",
        Page::Voice(view) => view.title(),
        Page::Crime(view) => view.title(),
        Page::Lawyer | Page::LawyerCall => "rp.lawyer",
        Page::Suspects | Page::Case => "rp.case.list",
        Page::Police(_) => "rp.tablet",
        Page::Dept(view) => view.title(),
        Page::House(view) => view.title(),
        Page::FineWho | Page::Fine => "rp.police.fine",
        Page::Employer => "rp.employer",
        Page::CarShop => "rp.car_shop",
        Page::Progress => "rp.work",
        Page::Orders => "rp.orders",
        Page::Mechanic => "rp.mech",
        Page::Rate => "rp.rate",
        Page::Businesses => "rp.biz",
        Page::Business | Page::Good => "rp.biz.one",
        Page::BizManage | Page::BizAmount | Page::BizGood | Page::BizLog => "rp.biz.manage",
        Page::BizStaff => "rp.biz.staff",
        Page::Inventory => "rp.inv",
        Page::Supply => "rp.supply",
        Page::Careers | Page::Career => "rp.careers",
        Page::Services | Page::Service => "rp.services",
        Page::MyApply => "rp.myapply",
        Page::Application | Page::InterviewWhen | Page::InterviewWhere => "rp.apply.list",
        Page::News | Page::NewsItem | Page::AdCat => "rp.city.news",
        Page::NewsDesk | Page::AdOne => "rp.city.desk",
        Page::Bank | Page::Loan | Page::Savings => "rp.city.bank",
        Page::Work | Page::WorkCall => "rp.city.work",
        Page::Nav => "rp.city.nav",
        Page::Complaints | Page::Complaint | Page::ComplaintNew => "rp.complaint",
        Page::ComplaintStats => "rp.complaint.stats",
        Page::Ems | Page::EmsStatus | Page::EmsCall | Page::EmsPatient | Page::EmsReports => "rp.ems",
        Page::Health => "rp.health",
        Page::City | Page::CityBudget | Page::CityLaws | Page::CityLaw | Page::CityRule | Page::Court | Page::CourtCase | Page::CourtVerdict | Page::CourtForm | Page::Papers => gov::title(page),
    })
}

/// The keys at the foot of the page.
fn foot(m: &Menu) -> &'static str {
    t(match (&m.dialog, m.page) {
        (Some(Dialog::Buy(b)), _) if b.state == BuyState::Ask => "player.foot.buy",
        (Some(Dialog::Money(d)), _) if matches!(d.state, MoneyState::Typing { .. }) => "rp.foot.typing",
        (Some(_), _) => "player.foot.ask",
        (None, Page::Main) => "player.foot.main",
        (None, Page::Transport) => "player.foot.transport",
        (None, Page::Teleport) => "player.foot.places",
        (None, _) => "player.foot",
    })
}

/// Opens the menu at its first page (what was bought in this game is kept).
pub(in crate::settings) fn open(s: &mut State) {
    let old = std::mem::take(&mut s.menu.look.player);
    s.menu.look.player = Menu {
        open: true,
        perks: linkomods::perks(),
        hint: old.hint,
        hint_times: old.hint_times,
        bought: old.bought,
        no_ask: old.no_ask,
        air: old.air,
        grant_seen: old.grant_seen,
        open_seen: old.open_seen,
        rated: old.rated,
        // The place's page is picked before the menu opens at it ([`asked_page`], [`open_at`]).
        house_id: old.house_id,
        owned_pick: old.owned_pick,
        house_asked: old.house_asked,
        ..Menu::default()
    };
}

/// The page a place's menu asks for (world-sync: `open` at a bank, the licences, a dealer; `biz` at
/// a business's sign, whose card the mod asked the server for), once each time `open_seq` grows;
/// not the one already in the file when the game began.
pub(in crate::settings) fn asked_page(s: &mut State, lobby: Option<&Lobby>) -> Option<Page> {
    let rp = lobby.and_then(|l| l.rp.as_ref())?;
    let m = &mut s.menu.look.player;
    let before = m.open_seen.replace(rp.open_seq);
    let fresh = before.is_some_and(|b| b != rp.open_seq) && rp.open_seq != 0;
    // The server says `open` to every `property_open`, the page's own asking too: taken for E, the
    // page would open, ask and open again without end.
    let ours = m.house_asked.as_ref().is_some_and(|(_, house, _)| fresh && rp.open == "property" && rp.open_id == *house);
    if m.house_asked.as_ref().is_some_and(|(id, _, at)| ours || at.elapsed() >= HOUSE_WAIT || rp.answer.starts_with(&format!("{id}:"))) {
        m.house_asked = None;
    }
    if !fresh || ours {
        return None;
    }
    match rp.open.as_str() {
        "bank" => Some(Page::Money),
        what if what.starts_with("crime") => Some(Page::Crime(crime::View::opened(what, rp))),
        "licenses" => Some(Page::Documents),
        "car_shop" => Some(Page::CarShop),
        "biz" => Some(Page::Business),
        "police" => Some(Page::Police(police::View::Home)),
        // At one's own property (the online mod's `open_id`: which).
        "property" => Some(house::opened(&mut s.menu.look.player, rp)),
        "court" => Some(Page::Court),
        "employer" => Some(Page::Employer),
        _ => None,
    }
}

/// After the greeting on an RP server: a newcomer with the server's paths is shown «Кем быть»
/// (the greeting's window shut, Home open at it). Whether it was.
pub(in crate::settings) fn careers_after_greeting(s: &mut State) -> bool {
    let rp = linkomods::lobby().and_then(|l| l.rp);
    if !rp.is_some_and(|r| r.has_char() && !r.careers.is_empty() && newcomer::newcomer(&r)) {
        return false;
    }
    s.menu.look.greet.open = false;
    open_at(s, Page::Careers);
    true
}

/// Opens the menu (or keeps it open) at `page`, as if it were chosen.
pub(in crate::settings) fn open_at(s: &mut State, page: Page) {
    if !s.menu.look.player.open {
        open(s);
    }
    choose(s, Kind::Go(page), &Account::default());
}

fn go(m: &mut Menu, page: Page) {
    m.page = page;
    m.row = 0;
    m.top = 0;
    m.search.clear();
    m.group = 0;
}

/// One step back: the search cleared, the page before, or the menu shut from the first.
fn back(s: &mut State) {
    let m = &mut s.menu.look.player;
    if !m.search.is_empty() {
        m.search.clear();
        m.row = 0;
        m.top = 0;
        return;
    }
    match m.page {
        Page::Main => super::super::menu::close(s),
        Page::ReportWhy => {
            m.page = Page::ReportWho;
            m.row = 0;
        }
        Page::AdminPlayers | Page::AdminReports => go(m, Page::Admin),
        Page::AdminPlayer => go(m, Page::AdminPlayers),
        Page::AdminReport => go(m, Page::AdminReports),
        Page::GiveWho => go(m, Page::Money),
        Page::ShowWho => go(m, Page::Documents),
        Page::Member | Page::InviteWho => go(m, Page::Faction),
        Page::HomeDays => go(m, Page::Homes),
        Page::Contact => go(m, Page::Phone),
        Page::Write => {
            let home = m.write.as_ref().map_or(Page::Phone, Write::home);
            go(m, home);
        }
        Page::Mayor => go(m, Page::Election),
        Page::Applications => go(m, Page::Faction),
        Page::Calls => go(m, Page::Faction),
        Page::LawyerCall => go(m, Page::Lawyer),
        Page::Case => go(m, Page::Suspects),
        Page::Fine => go(m, Page::FineWho),
        Page::Voice(view) => go(m, view.back()),
        Page::Crime(view) => go(m, view.back()),
        Page::EmsStatus | Page::EmsCall | Page::EmsPatient | Page::EmsReports => go(m, Page::Ems),
        Page::PropertyOne | Page::Owned => go(m, Page::Property),
        Page::Vehicle => go(m, Page::Garage),
        Page::Progress | Page::Orders => go(m, Page::Job),
        Page::Rate => {
            let home = if m.rate.as_ref().is_some_and(|r| r.0 == "taxi") { Page::Taxi } else { Page::Mechanic };
            go(m, home);
        }
        // A card opened at the sign came from no list.
        Page::Business if !m.biz_id.is_empty() => go(m, Page::Businesses),
        Page::Good | Page::BizManage => go(m, Page::Business),
        Page::BizAmount | Page::BizGood | Page::BizStaff | Page::BizLog => go(m, Page::BizManage),
        Page::Supply => go(m, Page::Job),
        Page::Career => go(m, Page::Careers),
        Page::Service => go(m, Page::Services),
        Page::Application => go(m, Page::Applications),
        Page::InterviewWhen => go(m, Page::Application),
        Page::InterviewWhere => go(m, Page::InterviewWhen),
        Page::News | Page::Bank | Page::Work | Page::Nav => go(m, Page::Phone),
        Page::NewsItem | Page::AdCat | Page::NewsDesk => go(m, Page::News),
        Page::AdOne => go(m, Page::NewsDesk),
        Page::Loan | Page::Savings => go(m, Page::Bank),
        Page::WorkCall => go(m, Page::Work),
        Page::Police(view) => go(m, view.back()),
        Page::Dept(view) => {
            let page = view.back(m.dept_pick.as_ref());
            go(m, page);
        }
        Page::House(view) => {
            let page = view.back(m);
            go(m, page);
        }
        Page::Complaint | Page::ComplaintNew | Page::ComplaintStats => go(m, Page::Complaints),
        Page::CityBudget | Page::CityLaws | Page::CityLaw | Page::CityRule | Page::CourtCase | Page::CourtVerdict | Page::CourtForm => gov::back(m),
        _ => go(m, Page::Main),
    }
}

/// The menu's share of a press.
pub(in crate::settings) fn act_on(s: &mut State, act: u32) {
    let lobby = linkomods::lobby().unwrap_or_default();
    let a = lobby.account.clone().unwrap_or_default();
    act_with(s, act, &lobby, &a);
}

fn act_with(s: &mut State, act: u32, lobby: &Lobby, a: &Account) {
    if s.menu.look.player.dialog.is_some() {
        dialog_act(s, act, a);
        return;
    }
    if voice::was_taken(&mut s.menu.look.player) {
        return;
    }
    let m = &s.menu.look.player;
    let list = rows(m, lobby, a);
    let n = list.len().max(1);
    let at = m.row.min(n - 1);
    let has_groups = matches!(m.page, Page::Transport | Page::Teleport) && m.search.is_empty() && group_count(m) > 2;
    s.menu.note = None;
    if act & UP != 0 {
        s.menu.look.player.row = (at + n - 1) % n;
    } else if act & DOWN != 0 {
        s.menu.look.player.row = (at + 1) % n;
    } else if act & (LEFT | RIGHT) != 0 && has_groups {
        let m = &mut s.menu.look.player;
        let g = group_count(m);
        m.group = if act & LEFT != 0 { (m.group + g - 1) % g } else { (m.group + 1) % g };
        m.row = 0;
        m.top = 0;
    } else if act & (BACK | LEFT) != 0 {
        back(s);
    } else if act & (CONFIRM | RIGHT) != 0
        && let Some(r) = list.get(at)
    {
        choose(s, r.kind.clone(), a);
    }
}

/// The chips of «Транспорт» or «Телепорт»: «Все» first, then the groups (none when the list
/// has no groups).
fn group_count(m: &Menu) -> usize {
    let n = match m.page {
        Page::Transport => groups(if m.air { &m.perks.air } else { &m.perks.car }).len(),
        Page::Teleport => groups(&m.perks.place).len(),
        _ => 0,
    };
    if n == 0 { 0 } else { n + 1 }
}

/// The group picked: `None` for «Все» (and while searching).
fn picked_group(m: &Menu, list: &[Perk]) -> Option<String> {
    if !m.search.is_empty() || m.group == 0 {
        return None;
    }
    groups(list).get(m.group - 1).cloned()
}

/// The chips with how many each has (what the search found, while searching).
fn chips(m: &Menu, list: &[Perk]) -> Vec<(String, usize)> {
    let groups = groups(list);
    if groups.is_empty() {
        return Vec::new();
    }
    let found = shown(list, &m.search, None);
    let mut out = vec![(t("player.group.all").to_owned(), found.len())];
    for g in groups {
        let n = found.iter().filter(|p| p.category == g).count();
        out.push((g, n));
    }
    out
}

/// What a page asks the server for as it opens: the order and its keys. The mod keeps the
/// server's lists only until it greets the server again, so each is asked for every time: the
/// money as it is now, the dealer's cars, one's cars and property, the businesses, the card of the
/// one picked (at a sign the mod asked already), the one managed, the inventory, the supplies.
fn page_ask(m: &Menu, page: Page) -> Option<(&'static str, Vec<(&'static str, String)>)> {
    let of = || vec![("id", m.biz_id.clone())];
    Some(match page {
        Page::Money => ("rp_refresh", Vec::new()),
        Page::CarShop => ("rp_car_shop", Vec::new()),
        Page::Garage => ("rp_vehicles", Vec::new()),
        Page::Property => ("rp_properties", Vec::new()),
        // The server's page of it: in and out, the storage, the keys.
        Page::Owned | Page::House(house::View::Home) => ("rp_property_open", vec![("id", m.house_id.clone())]),
        // The experience at each job (its level on the job's row), the orders of the one under
        // way, and one's cars to have towed.
        Page::Job | Page::Progress => ("rp_work", Vec::new()),
        Page::Orders => ("rp_job_orders", Vec::new()),
        Page::Mechanic => ("rp_vehicles", Vec::new()),
        // The paths and the catalog with who is on duty now (the server answers with both).
        Page::Careers | Page::Services => ("rp_services", Vec::new()),
        Page::Businesses => ("rp_biz_list", Vec::new()),
        Page::Business if !m.biz_id.is_empty() => ("rp_biz", of()),
        Page::BizManage => ("rp_biz_manage", of()),
        Page::Inventory => ("rp_inventory", Vec::new()),
        Page::Supply => ("rp_supply_orders", Vec::new()),
        Page::Police(police::View::Journal) => ("rp_bodycam_log", Vec::new()),
        // The part `department` again: the divisions, the fleet, the calls as they are now.
        Page::Dept(_) => ("rp_department", Vec::new()),
        _ => match [citylife::asks(page), complaints::ask(page), gov::ask(page)].into_iter().find(|a| !a.is_empty()) {
            Some(ask) => (ask, Vec::new()),
            None => return None,
        },
    })
}

/// Hands the mod what [`page_ask`] says for `page`; from then an empty list there is loading.
fn ask_page(m: &mut Menu, page: Page) {
    let Some((cmd, keys)) = page_ask(m, page) else { return };
    let pairs: Vec<(&str, &str)> = keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
    if let Ok(id) = linkomods::multi_command(cmd, &pairs) {
        list_sent(m, id, cmd);
    }
}

/// A list asked for: loading from now, and one's own property's answer known as ours.
fn list_sent(m: &mut Menu, id: u64, cmd: &str) {
    let now = Instant::now();
    (m.list_asked, m.list_id) = (Some(now), Some(id));
    if cmd == "rp_property_open" {
        m.house_asked = Some((id, m.house_id.clone(), now));
    }
}

/// What is asked for once the server took the business's order `cmd`, so the page shows what came
/// of it (the server sends the managed business again by itself, not these): the card after a
/// purchase there, the list once a business is sold or left, the supplies after one is taken or
/// dropped.
fn follow_up(m: &Menu, cmd: &str) -> Option<(&'static str, Vec<(&'static str, String)>)> {
    Some(match cmd {
        "rp_biz_buy" | "rp_goods_buy" => ("rp_biz", if m.biz_id.is_empty() { Vec::new() } else { vec![("id", m.biz_id.clone())] }),
        "rp_biz_sell" | "rp_biz_quit" => ("rp_biz_list", Vec::new()),
        "rp_supply_take" | "rp_supply_drop" => ("rp_supply_orders", Vec::new()),
        "rp_property_stash_put" | "rp_property_stash_take" => ("rp_property_open", vec![("id", m.house_id.clone())]),
        _ => return None,
    })
}

/// An RP order handed to the mod: what to say now, and what to wait for.
fn rp_sent(m: &mut Menu, id: u64, cmd: &'static str, done: String) -> String {
    if cmd == "rp_mark" {
        // The mod marks the map itself, at once: no server to wait for.
        m.mark_asked = Some((id, Instant::now()));
        done
    } else {
        m.rp_asked = Some((id, cmd, done, Instant::now()));
        t("rp.going").to_owned()
    }
}

/// Enter on a row.
fn choose(s: &mut State, kind: Kind, a: &Account) {
    let m = &mut s.menu.look.player;
    match kind {
        Kind::Go(page) => {
            // The card with no business picked is of the one whose sign the player stands at.
            if page == Page::Business {
                m.biz_id.clear();
            }
            go(m, page);
            if let Page::Crime(view) = page {
                crime::entered(view);
            }
            ask_page(m, page);
        }
        Kind::BizGo(page, of) => {
            match page {
                Page::Business | Page::BizManage => m.biz_id = of,
                _ => m.biz_item = of,
            }
            go(m, page);
            ask_page(m, page);
        }
        Kind::BizMoney(mv) => {
            m.biz_move = Some(mv);
            go(m, Page::BizAmount);
        }
        Kind::GiveTo(uid, name) => {
            m.dialog = Some(Dialog::Money(MoneyAsk { kind: Move::Give(uid, name), to: String::new(), amount: String::new(), field: 1, state: MoneyState::Typing { fault: None }, before: None }));
            m.focus = 1;
        }
        Kind::Transfer | Kind::Deposit | Kind::Withdraw => {
            let (kind, field) = match kind {
                Kind::Transfer => (Move::Transfer, 0),
                Kind::Deposit => (Move::Deposit, 1),
                _ => (Move::Withdraw, 1),
            };
            m.dialog = Some(Dialog::Money(MoneyAsk { kind, to: String::new(), amount: String::new(), field, state: MoneyState::Typing { fault: None }, before: None }));
            m.focus = 1;
        }
        Kind::Revive(uid, name) => {
            // Ten seconds beside them: the band at the top counts it (`[rp_reviving]`).
            s.menu.note = Some(match linkomods::multi_command("rp_revive", &[("uid", &uid)]) {
                Ok(id) => {
                    m.revive_asked = Some((id, Instant::now()));
                    tf("rp.revive.going", &[&name])
                }
                Err(e) => e,
            });
        }
        Kind::RpAct { cmd, keys, cost, done } => {
            let again = cost && m.rp_confirm.as_ref().is_some_and(|(k, at)| at.elapsed() < PAY_AGAIN && *k == Kind::RpAct { cmd, keys: keys.clone(), cost, done: done.clone() });
            if cost && !again {
                m.rp_confirm = Some((Kind::RpAct { cmd, keys, cost, done }, Instant::now()));
                s.menu.note = Some(
                    t(match cmd {
                        "rp_faction_kick" => "rp.confirm_kick",
                        "rp_rent_end" => "rp.confirm_leave",
                        "rp_contact_remove" => "rp.confirm_remove",
                        "rp_rent" => "rp.confirm_rent",
                        "rp_property_buy" => "rp.confirm_buy",
                        "rp_property_sell" => "rp.confirm_sell",
                        "rp_elect_vote" => "rp.confirm_vote",
                        "rp_vehicle_buy" => "rp.confirm_buy",
                        "rp_vehicle_sell" => "rp.confirm_sell",
                        "rp_biz_buy" | "rp_goods_buy" => "rp.confirm_buy",
                        "rp_biz_sell" => "rp.confirm_sell",
                        "rp_biz_withdraw" => "rp.confirm_withdraw",
                        "rp_biz_loan" => "rp.confirm_loan",
                        "rp_biz_fire" => "rp.confirm_fire",
                        "rp_biz_quit" => "rp.confirm_quit",
                        "rp_biz_rob" => "rp.confirm_rob",
                        "rp_gang_kick" | "rp_gang_rank" | "rp_gang_leave" | "rp_gang_disband" | "rp_war_declare" | "rp_heist_surrender" | "rp_wanted_clear" => crime::confirm(cmd),
                        "rp_exam_start" | "rp_bail_pay" => "rp.confirm",
                        "rp_job_quit" => "rp.confirm_quit",
                        "rp_law_ticket" => "rp.police.fine.confirm",
                        // Nothing is paid for these.
                        "rp_property_key_take" | "rp_vehicle_stolen" => "rp.gov.confirm",
                        _ => gov::confirm(cmd).unwrap_or("rp.confirm"),
                    })
                    .to_owned(),
                );
                return;
            }
            m.rp_confirm = None;
            let pairs: Vec<(&str, &str)> = keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
            s.menu.note = Some(match linkomods::multi_command(cmd, &pairs) {
                Ok(id) => {
                    if cmd == "rp_job_rate" {
                        m.rate_sent = m.rate.as_ref().map(|(job, id, _)| format!("{job}:{id}"));
                    }
                    // The interview set: back to its application.
                    if cmd == "rp_application_interview" {
                        go(m, Page::Application);
                    }
                    rp_sent(m, id, cmd, done)
                }
                Err(e) => e,
            });
        }
        Kind::Ask(cmd) => {
            s.menu.note = Some(match linkomods::multi_command(cmd, &[]) {
                Ok(id) => {
                    list_sent(m, id, cmd);
                    t("rp.list.asked").to_owned()
                }
                Err(e) => e,
            });
        }
        Kind::Rate(job, id, who) => {
            m.rate = Some((job, id, who));
            m.tip = 0;
            go(m, Page::Rate);
            // On «★★★★★»: whom, the tip, then the stars.
            m.row = 2;
        }
        Kind::Tip => {
            let at = TIPS.iter().position(|x| *x == m.tip).unwrap_or(0);
            m.tip = TIPS[(at + 1) % TIPS.len()];
        }
        Kind::Member(mb) => {
            m.member = Some(mb);
            go(m, Page::Member);
        }
        Kind::HomePick(h) => {
            m.home_pick = Some(h);
            go(m, Page::HomeDays);
        }
        Kind::ContactPick(c) => {
            m.contact = Some(c);
            go(m, Page::Contact);
        }
        Kind::PropertyPick(p) => {
            m.property_pick = Some(p);
            go(m, Page::PropertyOne);
        }
        Kind::Employer { what, job, ask } => {
            let again = m.rp_confirm.as_ref().is_some_and(|(k, at)| at.elapsed() < PAY_AGAIN && *k == Kind::Employer { what: what.clone(), job: job.clone(), ask: ask.clone() });
            if !ask.is_empty() && !again {
                s.menu.note = Some(ask.clone());
                m.rp_confirm = Some((Kind::Employer { what, job, ask }, Instant::now()));
                return;
            }
            m.rp_confirm = None;
            s.menu.note = Some(match linkomods::multi_command("rp_employer_do", &[("do", &what), ("job", &job)]) {
                Ok(id) => rp_sent(m, id, "rp_employer_do", t("admin.done").to_owned()),
                Err(e) => e,
            });
        }
        Kind::HouseThing(id) => {
            m.house_thing = id;
            go(m, Page::House(house::View::Thing));
        }
        Kind::OwnedPick(o) => {
            m.house_id = o.id.clone();
            m.owned_pick = Some(o);
            go(m, Page::Owned);
        }
        Kind::VehiclePick(v) => {
            m.vehicle = Some(v);
            go(m, Page::Vehicle);
        }
        Kind::LawyerPick(c) => {
            m.lawyer_call = Some(c);
            go(m, Page::LawyerCall);
        }
        Kind::FinePick(uid, name) => {
            m.fined = Some((uid, name));
            go(m, Page::Fine);
        }
        Kind::SuspectPick(x) => {
            m.suspect = Some(x);
            m.charges_picked.clear();
            go(m, Page::Case);
        }
        Kind::CareerPick(c) => {
            m.career = Some(c);
            go(m, Page::Career);
        }
        Kind::ServicePick(x) => {
            m.service = Some(x);
            go(m, Page::Service);
        }
        Kind::ApplicationPick(a) => {
            m.application = Some(a);
            go(m, Page::Application);
        }
        Kind::InterviewWhen(min) => {
            m.interview_min = min;
            go(m, Page::InterviewWhere);
        }
        Kind::EmsCall(id) => {
            m.ems_call = Some(id);
            go(m, Page::EmsCall);
        }
        Kind::DeptPick(pick) => {
            let page = dept::View::of(&pick);
            m.dept_pick = Some(pick);
            go(m, page);
        }
        Kind::EmsPatient(uid) => {
            m.ems_patient = Some(uid);
            go(m, Page::EmsPatient);
        }
        Kind::ChargeToggle(code) => {
            if let Some(at) = m.charges_picked.iter().position(|c| *c == code) {
                m.charges_picked.remove(at);
            } else {
                m.charges_picked.push(code);
            }
        }
        Kind::CityPick(page, r) => {
            m.city_pick = Some(r);
            go(m, page);
        }
        Kind::WriteTo(w) => {
            m.write = Some(w);
            go(m, Page::Write);
        }
        Kind::Voice(o) => voice::send(s, o),
        Kind::Complaint(d) => complaints::choose(s, d),
        Kind::Gov(d) => gov::choose(s, d),
        Kind::WriteSend => {
            // The form's first two lines: kept, and the next asked for.
            if let Some(Write::Apply { step, why, exp, .. }) = m.write.as_mut()
                && *step < 2
            {
                let typed = capital(&m.search);
                if *step == 0 && typed.is_empty() {
                    s.menu.note = Some(t("rp.write.empty").to_owned());
                    return;
                }
                if *step == 0 { *why = typed } else { *exp = typed }
                *step += 1;
                m.search.clear();
                m.row = 0;
                return;
            }
            let Some(w) = m.write.clone() else { return };
            if w == Write::Dial {
                return voice::typed(s);
            }
            if let Write::Complaint(f) = w {
                return complaints::typed(s, f);
            }
            if let Write::Gov(f) = w {
                return gov::typed(s, f);
            }
            match write_order(&w, &m.search) {
                Err(why) => s.menu.note = Some(why),
                Ok((cmd, keys, done)) => {
                    let pairs: Vec<(&str, &str)> = keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
                    s.menu.note = Some(match linkomods::multi_command(cmd, &pairs) {
                        Ok(id) => {
                            m.rp_asked = Some((id, cmd, done, Instant::now()));
                            go(m, w.home());
                            t("rp.going").to_owned()
                        }
                        Err(e) => e,
                    });
                }
            }
        }
        Kind::Welcome(item) => {
            welcome::act(s, item);
        }
        Kind::Perk { item, arg, title, group } => {
            let effect = t(match item {
                SPAWN_CAR => "player.effect.car",
                SPAWN_AIR => "player.effect.air",
                TELEPORT_PLACE => "player.effect.place",
                _ => "player.effect.money",
            });
            let detail = if group.is_empty() { effect.to_owned() } else { format!("{group} · {effect}") };
            ask_buy(s, item, arg, title, detail, a);
        }
        Kind::Waypoint => {
            if !a.waypoint {
                s.menu.note = Some(t("player.refused.no_waypoint").to_owned());
                return;
            }
            ask_buy(s, TELEPORT_WAYPOINT, String::new(), t("player.waypoint").to_owned(), t("player.effect.waypoint").to_owned(), a);
        }
        Kind::SwitchLead => {
            if !a.lead_can {
                s.menu.note = Some(t("player.lead.old_kerosene").to_owned());
                return;
            }
            s.menu.note = Some(match linkomods::multi_command("switch_lead", &[]) {
                Ok(id) => {
                    m.lead_asked = Some(id);
                    t("player.lead.going").to_owned()
                }
                Err(e) => e,
            });
        }
        Kind::WearLook(id) => {
            if a.looks.iter().any(|l| l.id == id && l.worn) {
                s.menu.note = Some(t("player.looks.already").to_owned());
                return;
            }
            s.menu.note = Some(match linkomods::multi_command("look_use", &[("look", &id)]) {
                Ok(asked) => {
                    m.look_asked = Some(asked);
                    t("player.looks.going").to_owned()
                }
                Err(e) => e,
            });
        }
        Kind::SpawnPoint => {
            s.menu.note = Some(match linkomods::multi_command("spawn_point", &[]) {
                Ok(id) => {
                    m.spawn_asked = Some(id);
                    t("player.spawn.going").to_owned()
                }
                Err(e) => e,
            });
        }
        Kind::Player(name) => {
            m.who = Some(name);
            m.page = Page::ReportWhy;
            m.row = 0;
        }
        Kind::Reason(key) => {
            let reason = REASONS.iter().find(|(k, _)| *k == key).map_or("other", |(_, r)| r);
            let who = m.who.clone().unwrap_or_default();
            s.menu.note = Some(match linkomods::multi_command("report", &[("player", &who), ("text", reason)]) {
                Ok(_) => larp_core::i18n::format("player.report.sent", &[&who]),
                Err(e) => e,
            });
            let m = &mut s.menu.look.player;
            go(m, Page::Main);
            m.who = None;
        }
        Kind::Refill => s.menu.note = Some(t("player.refill.about").to_owned()),
        Kind::AdminPick(uid, name) => {
            m.admin_player = Some((uid, name));
            m.page = Page::AdminPlayer;
            m.row = 0;
        }
        Kind::ReportPick(id) => {
            m.report = Some(id);
            m.page = Page::AdminReport;
            m.row = 0;
        }
        Kind::AdminOrder(order, ask) => {
            if ask {
                m.dialog = Some(Dialog::AdminDo(order));
                m.focus = 0;
            } else {
                admin_send(s, &order);
            }
        }
        Kind::Settings => {
            // F10's own menu, in place of this one.
            m.open = false;
            m.page = Page::Main;
        }
        Kind::Admin => {
            if a.admin_mode {
                s.menu.note = Some(match linkomods::multi_command("admin_mode", &[("value", "off")]) {
                    Ok(_) => t("player.admin.off").to_owned(),
                    Err(e) => e,
                });
            } else {
                m.dialog = Some(Dialog::Admin);
                m.focus = 1;
            }
        }
        Kind::Leave => {
            m.dialog = Some(Dialog::Leave);
            m.focus = 0;
        }
        Kind::Info => {}
    }
}

/// A purchase chosen: checked here first (signed in, sold, tokens enough), then confirmed, or
/// bought at once when the player said not to ask for one this cheap.
fn ask_buy(s: &mut State, item: &'static str, arg: String, title: String, detail: String, a: &Account) {
    if a.signed_in.is_empty() {
        s.menu.note = Some(refusal("not_signed_in", 0, None));
        return;
    }
    let Some(price) = a.price(item) else {
        s.menu.note = Some(refusal("not_sold", 0, None));
        return;
    };
    if let Some(have) = a.mur_tokens
        && have < price
    {
        // Short: the balance page says where to top up.
        let m = &mut s.menu.look.player;
        go(m, Page::Balance);
        s.menu.note = Some(refusal("insufficient_tokens", price, Some(have)));
        return;
    }
    let buy = Buy { item, arg, title, detail, price, state: BuyState::Ask };
    let m = &mut s.menu.look.player;
    m.dialog = Some(Dialog::Buy(buy));
    m.focus = 1;
    if m.no_ask && price <= NO_ASK_UP_TO {
        send_buy(s);
    }
}

/// The purchase of the dialog sent to the mod (`buy` with `item` and `arg`).
fn send_buy(s: &mut State) {
    let Some(Dialog::Buy(buy)) = s.menu.look.player.dialog.as_mut() else { return };
    let mut keys: Vec<(&str, &str)> = vec![("item", buy.item)];
    if !buy.arg.is_empty() {
        keys.push(("arg", &buy.arg));
    }
    buy.state = match linkomods::multi_command("buy", &keys) {
        Ok(id) => BuyState::Waiting { id, since: Instant::now() },
        Err(e) => BuyState::Refused { why: e, short: false },
    };
}

/// The buttons of the dialog, left to right; the last is the main one.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum DButton {
    Cancel,
    Buy,
    Refill,
    Understood,
    No,
    Yes,
    /// The money's: on to the confirmation, back to the typing, send it.
    Next,
    Again,
    Send,
}

fn dialog_buttons(d: &Dialog) -> Vec<DButton> {
    match d {
        Dialog::Buy(b) => match &b.state {
            BuyState::Ask | BuyState::Waiting { .. } | BuyState::Done { .. } => vec![DButton::Cancel, DButton::Buy],
            BuyState::Refused { short: true, .. } => vec![DButton::Refill, DButton::Understood],
            BuyState::Refused { .. } => vec![DButton::Understood],
        },
        Dialog::Leave | Dialog::Admin | Dialog::AdminDo(_) => vec![DButton::No, DButton::Yes],
        Dialog::Money(d) => match d.state {
            MoneyState::Typing { .. } => vec![DButton::Cancel, DButton::Next],
            MoneyState::Ask | MoneyState::Waiting { .. } | MoneyState::Done { .. } => vec![DButton::Again, DButton::Send],
            MoneyState::Refused { .. } => vec![DButton::Again, DButton::Understood],
        },
    }
}

/// What may be sent from where: cash handed over comes out of the pocket, a transfer out of the
/// bank (and no more than is left today).
fn money_room(d: &MoneyAsk, rp: &Rp) -> (Option<i64>, Option<i64>) {
    match d.kind {
        Move::Give(..) | Move::Deposit => (rp.cash, None),
        Move::Transfer => (rp.bank, rp.transfer_left),
        Move::Withdraw => (rp.bank, None),
    }
}

/// The money typed checked here, the way the server will: `Err` says what is wrong.
fn money_check(d: &MoneyAsk, rp: &Rp) -> Result<i64, String> {
    if d.kind == Move::Transfer {
        if d.to.len() != 6 {
            return Err(t("rp.transfer.fault.number").to_owned());
        }
        if d.to == rp.passport {
            return Err(t("rp.refused.self").to_owned());
        }
    }
    let amount = d.amount.parse::<i64>().unwrap_or(0);
    if amount < TRANSFER_LEAST {
        return Err(t("rp.transfer.fault.amount").to_owned());
    }
    let (have, left) = money_room(d, rp);
    if let Some(have) = have
        && amount > have
    {
        return Err(tf(if d.kind.out_of_cash() { "rp.fault.cash" } else { "rp.fault.bank" }, &[&grouped(have)]));
    }
    if let Some(left) = left
        && amount > left
    {
        return Err(tf("rp.fault.daily", &[&grouped(left)]));
    }
    Ok(amount)
}

/// The money of the dialog sent (`rp_give_cash`, `rp_transfer`, `rp_deposit`, `rp_withdraw`).
fn money_send(s: &mut State) {
    let rp = linkomods::lobby().and_then(|l| l.rp).unwrap_or_default();
    let Some(Dialog::Money(d)) = s.menu.look.player.dialog.as_mut() else { return };
    d.before = money_room(d, &rp).0;
    let sent = match &d.kind {
        Move::Give(uid, _) => linkomods::multi_command(d.kind.cmd(), &[("to", uid), ("amount", &d.amount)]),
        Move::Transfer => linkomods::multi_command(d.kind.cmd(), &[("to_passport", &d.to), ("amount", &d.amount)]),
        Move::Deposit | Move::Withdraw => linkomods::multi_command(d.kind.cmd(), &[("amount", &d.amount)]),
    };
    d.state = match sent {
        Ok(id) => MoneyState::Waiting { id, since: Instant::now() },
        Err(e) => MoneyState::Refused { why: e },
    };
}

fn dialog_act(s: &mut State, act: u32, a: &Account) {
    let m = &mut s.menu.look.player;
    let Some(d) = m.dialog.clone() else { return };
    // Waiting for the server: nothing more is sent, nothing is shut.
    if matches!(d, Dialog::Buy(Buy { state: BuyState::Waiting { .. } | BuyState::Done { .. }, .. }))
        || matches!(d, Dialog::Money(MoneyAsk { state: MoneyState::Waiting { .. } | MoneyState::Done { .. }, .. }))
    {
        return;
    }
    let list = dialog_buttons(&d);
    let n = list.len();
    let at = m.focus.min(n - 1);
    // Typing money: ↑↓ go between the fields (the keys' own), not the buttons.
    if matches!(&d, Dialog::Money(MoneyAsk { state: MoneyState::Typing { .. }, .. })) && act & (UP | DOWN) != 0 {
        return;
    }
    if act & (LEFT | UP) != 0 {
        m.focus = (at + n - 1) % n;
    } else if act & (RIGHT | DOWN) != 0 {
        m.focus = (at + 1) % n;
    } else if act & BACK != 0 {
        m.dialog = None;
    } else if act & CONFIRM != 0 {
        press(s, list[at], a);
    }
}

fn press(s: &mut State, b: DButton, a: &Account) {
    let m = &mut s.menu.look.player;
    match b {
        DButton::Cancel | DButton::No | DButton::Understood => m.dialog = None,
        DButton::Refill => {
            m.dialog = None;
            go(m, Page::Balance);
            s.menu.note = Some(t("player.refill.about").to_owned());
        }
        DButton::Buy => send_buy(s),
        DButton::Next => {
            let rp = linkomods::lobby().and_then(|l| l.rp).unwrap_or_default();
            let Some(Dialog::Money(d)) = m.dialog.as_mut() else { return };
            d.state = match money_check(d, &rp) {
                Ok(_) => MoneyState::Ask,
                Err(why) => MoneyState::Typing { fault: Some(why) },
            };
            m.focus = 1;
        }
        DButton::Again => {
            let Some(Dialog::Money(d)) = m.dialog.as_mut() else { return };
            d.state = MoneyState::Typing { fault: None };
            m.focus = 1;
        }
        DButton::Send => money_send(s),
        DButton::Yes => {
            let d = m.dialog.take();
            match d {
                Some(Dialog::Leave) => {
                    let note = linkomods::multi_command("leave", &[]).err();
                    super::super::menu::close(s);
                    s.menu.note = note;
                }
                Some(Dialog::AdminDo(order)) => admin_send(s, &order),
                Some(Dialog::Admin) if a.admin() => {
                    s.menu.note = Some(match linkomods::multi_command("admin_mode", &[("value", "on")]) {
                        Ok(_) => t("player.admin.on").to_owned(),
                        Err(e) => e,
                    });
                }
                _ => {}
            }
        }
    }
}

/// How often an open admin panel asks for its lists again.
const ADMIN_EVERY: Duration = Duration::from_secs(5);

/// How long a player has played, short («1 ч 20 мин»).
fn played(seconds: u64) -> String {
    let (h, m) = (seconds / 3600, seconds % 3600 / 60);
    if h > 0 { larp_core::i18n::format("admin.played.hours", &[&h, &m]) } else { larp_core::i18n::format("admin.played.minutes", &[&m]) }
}

/// An order of the panel for player `uid` (`name` for its title).
fn order(cmd: &'static str, uid: &str, arg: &'static str, text: &str, title: String) -> AdminDo {
    AdminDo { cmd, uid: uid.to_owned(), arg, text: text.to_owned(), title }
}

/// «Поднять» for a player, on an RP server (the order is its characters': up at once from a
/// knock-out, healed, no hospital and no bill).
fn revive_row(uid: &str, name: &str) -> Row {
    let title = larp_core::i18n::format("admin.do.revive", &[&name]);
    Row { icon: "cross", ..row(title.clone(), "", Kind::AdminOrder(order("revive", uid, "", "", title), false)) }
}

/// The actions on a player: to them, raising them (`rp`: on an RP server), a warning, muting (or
/// unmuting), kicking, banning.
fn actions(uid: &str, name: &str, muted: bool, rp: bool) -> Vec<Row> {
    let f = |key: &str| larp_core::i18n::format(key, &[&name]);
    let warn_text = t("admin.warn.text");
    let mut out = vec![Row { icon: "pin", ..row(f("admin.do.goto"), "", Kind::AdminOrder(order("goto", uid, "", "", f("admin.do.goto")), false)) }];
    if rp {
        out.push(revive_row(uid, name));
    }
    out.push(Row { icon: "alert", ..row(f("admin.do.warn"), "", Kind::AdminOrder(order("warn", uid, "", warn_text, f("admin.do.warn")), false)) });
    if muted {
        out.push(Row { icon: "chat", ..row(f("admin.do.unmute"), "", Kind::AdminOrder(order("unmute", uid, "", "", f("admin.do.unmute")), false)) });
    } else {
        for (arg, key) in [("30m", "admin.for.30m"), ("2h", "admin.for.2h"), ("perm", "admin.for.perm")] {
            let title = format!("{} · {}", f("admin.do.mute"), t(key));
            out.push(Row { icon: "chat", ..row(title.clone(), "", Kind::AdminOrder(order("mute", uid, arg, "", title), false)) });
        }
    }
    out.push(Row { icon: "logout", ..row(f("admin.do.kick"), "", Kind::AdminOrder(order("kick", uid, "", "", f("admin.do.kick")), true)) });
    for (arg, key) in [("2h", "admin.for.2h"), ("7d", "admin.for.7d"), ("perm", "admin.for.perm")] {
        let title = format!("{} · {}", f("admin.do.ban"), t(key));
        out.push(Row { icon: "shield", ..row(title.clone(), "", Kind::AdminOrder(order("ban", uid, arg, "", title), true)) });
    }
    out
}

/// The rows of the admin's pages.
fn admin_rows(m: &Menu, lobby: &Lobby) -> Vec<Row> {
    let empty = linkomods::Admin::default();
    let p = lobby.admin.as_ref().unwrap_or(&empty);
    let loading = || vec![Row { dim: true, ..row(t("admin.loading"), "", Kind::Info) }];
    match m.page {
        Page::Admin => vec![
            Row { icon: "users", ..row(t("admin.players"), p.players.len().to_string(), Kind::Go(Page::AdminPlayers)) },
            Row {
                icon: "flag",
                ..row(t("admin.reports"), if p.reports_open > 0 { larp_core::i18n::format("admin.reports.open", &[&p.reports_open]) } else { String::new() }, Kind::Go(Page::AdminReports))
            },
        ],
        Page::AdminPlayers => {
            if p.players_at.is_none() {
                return loading();
            }
            p.players
                .iter()
                .map(|pl| {
                    let mut sub = vec![if pl.lobby.is_empty() { t("admin.no_lobby").to_owned() } else { pl.lobby.clone() }];
                    sub.push(pl.ping_ms.map_or_else(|| t("admin.no_ping").to_owned(), |ms| larp_core::i18n::format("admin.ping", &[&ms])));
                    sub.push(played(pl.playtime_s));
                    if pl.account.is_none() {
                        sub.push(t("admin.guest").to_owned());
                    }
                    if pl.muted {
                        sub.push(t("admin.muted").to_owned());
                    }
                    let name = if pl.admin { format!("{} · {}", pl.name, t("chat.tag.admin")) } else { pl.name.clone() };
                    Row { icon: "user", sub: sub.join(" · "), dim: pl.uid.is_empty(), ..row(name, "", Kind::AdminPick(pl.uid.clone(), pl.name.clone())) }
                })
                .collect()
        }
        Page::AdminPlayer => {
            let Some((uid, name)) = &m.admin_player else { return loading() };
            let pl = p.players.iter().find(|pl| &pl.uid == uid);
            let mut out = vec![Row { icon: "user", sub: pl.map_or_else(String::new, |pl| played(pl.playtime_s)), ..row(name.clone(), "", Kind::Info) }];
            if uid.is_empty() {
                out.push(Row { dim: true, ..row(t("admin.not_in_lobby"), "", Kind::Info) });
                return out;
            }
            out.extend(actions(uid, name, pl.is_some_and(|pl| pl.muted), lobby.rp.is_some()));
            out
        }
        Page::AdminReports => {
            if p.players_at.is_none() && p.reports.is_empty() {
                return loading();
            }
            let mut out: Vec<Row> = p
                .reports
                .iter()
                .map(|r| Row {
                    icon: "flag",
                    sub: r.text.clone(),
                    dim: r.resolved,
                    ..row(format!("{} → {}", r.from, r.about), if r.resolved { t("admin.resolved").to_owned() } else { String::new() }, Kind::ReportPick(r.id.clone()))
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("admin.reports.none"), "", Kind::Info) });
            }
            out
        }
        Page::AdminReport => {
            let Some(r) = m.report.as_ref().and_then(|id| p.reports.iter().find(|r| &r.id == id)) else { return loading() };
            let mut out = vec![row(format!("{} → {}: {}", r.from, r.about, r.text), "", Kind::Info)];
            for (_, ch, text) in &r.chat {
                let tag = if ch == "near" { format!("{} · ", t("chat.tag.near")) } else { String::new() };
                out.push(Row { dim: true, ..row(format!("{tag}{}: {text}", r.about), "", Kind::Info) });
            }
            if !r.about_uid.is_empty() {
                let f = |key: &str| larp_core::i18n::format(key, &[&r.about]);
                out.push(Row { icon: "pin", ..row(f("admin.do.goto"), "", Kind::AdminOrder(order("goto", &r.about_uid, "", "", f("admin.do.goto")), false)) });
                if lobby.rp.is_some() {
                    out.push(revive_row(&r.about_uid, &r.about));
                }
                let mute = format!("{} · {}", f("admin.do.mute"), t("admin.for.30m"));
                out.push(Row { icon: "chat", ..row(mute.clone(), "", Kind::AdminOrder(order("mute", &r.about_uid, "30m", "", mute), false)) });
                out.push(Row { icon: "logout", ..row(f("admin.do.kick"), "", Kind::AdminOrder(order("kick", &r.about_uid, "", "", f("admin.do.kick")), true)) });
            }
            if !r.resolved {
                out.push(Row { icon: "check", ..row(t("admin.do.resolve"), "", Kind::AdminOrder(order("resolve", &r.id, "", "", t("admin.do.resolve").to_owned()), false)) });
            }
            out
        }
        _ => Vec::new(),
    }
}

/// An order of the panel sent to the mod (`admin_do`), its answer awaited.
fn admin_send(s: &mut State, o: &AdminDo) {
    let mut keys: Vec<(&str, &str)> = vec![("cmd", o.cmd), ("uid", &o.uid)];
    if !o.arg.is_empty() {
        keys.push(("arg", o.arg));
    }
    if !o.text.is_empty() {
        keys.push(("text", &o.text));
    }
    s.menu.note = Some(match linkomods::multi_command("admin_do", &keys) {
        Ok(id) => {
            s.menu.look.player.admin_order = Some(id);
            t("admin.sending").to_owned()
        }
        Err(e) => e,
    });
}

/// The admin's panel, looked at with the status file: the lists asked for again every five
/// seconds while a page of it is open (not while an order waits: one order at a time), and the
/// answer to an order.
fn admin_poll(s: &mut State, lobby: Option<&Lobby>, now: Instant) {
    let m = &mut s.menu.look.player;
    if let (Some(id), Some(p)) = (m.admin_order, lobby.and_then(|l| l.admin.as_ref())) {
        let prefix = format!("{id}:");
        let refused = lobby.and_then(|l| l.command.strip_prefix(&prefix)).and_then(|r| r.strip_prefix("error:"));
        let answer = p.answer.strip_prefix(&prefix);
        if refused.is_some() || answer.is_some() {
            m.admin_order = None;
            m.admin_asked = None;
            let text = match (refused, answer) {
                (Some(why), _) => larp_core::i18n::format("admin.refused", &[&why]),
                (None, Some(a)) if a.contains(":error:") => {
                    if p.answer_text.is_empty() { larp_core::i18n::format("admin.refused", &[&a.rsplit(':').next().unwrap_or(a)]) } else { p.answer_text.clone() }
                }
                _ => if p.answer_text.is_empty() { t("admin.done").to_owned() } else { p.answer_text.clone() },
            };
            if m.open {
                s.menu.note = Some(text);
            }
        }
    }
    let m = &mut s.menu.look.player;
    let on_panel = m.open && matches!(m.page, Page::Admin | Page::AdminPlayers | Page::AdminPlayer | Page::AdminReports | Page::AdminReport);
    if on_panel && m.admin_order.is_none() && m.admin_asked.is_none_or(|at| now.saturating_duration_since(at) >= ADMIN_EVERY) {
        m.admin_asked = Some(now);
        let _ = linkomods::multi_command("admin_refresh", &[]);
    }
}

/// Why a purchase was refused, in the player's words (`LinkoArts-Online-дизайн.md`, 2.3): the
/// server's code, or the mod's own.
/// Main's «Сменить персонажа»: to the other of Jason and Lucia; dim, saying why, when this Kerosene
/// cannot swap or the player is neither.
fn lead_row(a: &Account) -> Row {
    let to = match a.lead.as_str() {
        "jason" => t("player.lead.to_lucia"),
        "lucia" => t("player.lead.to_jason"),
        _ => "",
    };
    let reason = if !a.lead_can {
        Some(t("player.lead.old_kerosene").to_owned())
    } else if to.is_empty() {
        Some(t("player.lead.not_lead").to_owned())
    } else {
        None
    };
    Row { icon: "users", sub: t("player.lead.sub").to_owned(), dim: reason.is_some(), reason, ..row(t("player.lead"), to, Kind::SwitchLead) }
}

/// «Мои облики»: the account's saved looks (paid for, or its first), each put on again for free;
/// the one on now dim. None on a server that keeps no list (`looks_most` unsaid).
fn look_rows(a: &Account) -> Vec<Row> {
    let Some(most) = a.looks_most else { return Vec::new() };
    let head = larp_core::i18n::format("player.looks.head", &[&a.looks.len(), &most]);
    if a.looks.is_empty() {
        return vec![Row { head: Some(head), dim: true, ..row(t("player.looks.none"), "", Kind::Info) }];
    }
    a.looks
        .iter()
        .enumerate()
        .map(|(i, look)| {
            let whose = match look.lead.as_str() {
                "jason" => t("player.looks.jason"),
                "lucia" => t("player.looks.lucia"),
                _ => "",
            };
            let name = if look.name.is_empty() { larp_core::i18n::format("player.looks.unnamed", &[&(i + 1)]) } else { look.name.clone() };
            Row {
                icon: "user",
                head: (i == 0).then(|| head.clone()),
                sub: whose.to_owned(),
                dim: look.worn,
                ..row(name, if look.worn { t("player.looks.worn") } else { "" }, Kind::WearLook(look.id.clone()))
            }
        })
        .collect()
}

/// Why a saved look could not be put on: the mod's or the server's codes, else their words.
fn look_refusal(why: &str) -> String {
    match why {
        "downed" => t("player.lead.downed").to_owned(),
        "jailed" => t("player.lead.jailed").to_owned(),
        "in_vehicle" => t("player.lead.in_vehicle").to_owned(),
        "no_modmee" => t("player.looks.no_modmee").to_owned(),
        "unknown_look" => t("player.looks.gone").to_owned(),
        "busy" => t("player.refused.busy").to_owned(),
        "not_in_world" => t("player.refused.not_in_world").to_owned(),
        other => larp_core::i18n::format("player.looks.failed", &[&other]),
    }
}

/// Why the swap could not be: the mod's codes, or Kerosene's own words.
fn lead_refusal(why: &str) -> String {
    match why {
        "downed" => t("player.lead.downed").to_owned(),
        "jailed" => t("player.lead.jailed").to_owned(),
        "in_vehicle" => t("player.lead.in_vehicle").to_owned(),
        "not_lead" => t("player.lead.not_lead").to_owned(),
        "old_kerosene" => t("player.lead.old_kerosene").to_owned(),
        "busy" => t("player.refused.busy").to_owned(),
        "not_in_world" => t("player.refused.not_in_world").to_owned(),
        other => larp_core::i18n::format("player.lead.failed", &[&other]),
    }
}

fn refusal(code: &str, price: i64, have: Option<i64>) -> String {
    let key = match code {
        "insufficient_tokens" => {
            return match have {
                Some(have) if price > 0 => larp_core::i18n::format("player.refused.short", &[&price, &have]),
                _ => t("player.refused.insufficient_tokens").to_owned(),
            };
        }
        "daily_limit" | "limit" => "player.refused.daily_limit",
        "rate_limited" => "player.refused.rate_limited",
        "murchat_unavailable" => "player.refused.murchat_unavailable",
        "not_signed_in" | "auth_required" => "player.refused.not_signed_in",
        "bad_arg" | "unknown_item" | "not_sold" | "bad arg" | "bad item" => "player.refused.not_sold",
        "accounts_off" => "player.refused.accounts_off",
        "no_waypoint" => "player.refused.no_waypoint",
        "no_room" | "blocked" | "no_ground" => "player.refused.no_room",
        "busy" => "player.refused.busy",
        "previewing" => "player.refused.previewing",
        "not_in_world" => "player.refused.not_in_world",
        "downed" => "player.refused.downed",
        "jailed" => "player.refused.jailed",
        "perks_off" => "player.refused.perks_off",
        "not_connected" => "player.refused.not_connected",
        "timeout" => "player.refused.timeout",
        "no_license" => "player.refused.no_license",
        "unpaid_fines" => "player.refused.unpaid_fines",
        other => return larp_core::i18n::format("player.refused.other", &[&other]),
    };
    t(key).to_owned()
}

/// Why a paid purchase could not be carried out (world-sync's `grant_reason`), the end of a
/// sentence.
fn grant_why(code: &str) -> String {
    match code {
        "no_waypoint" | "no_model" | "no_place" | "no_ground" | "not_in_world" | "timeout" => t(&format!("player.grant.why.{code}")).to_owned(),
        "no_vehicle" => t("player.grant.why.no_model").to_owned(),
        other => larp_core::i18n::format("player.grant.why.other", &[&other]),
    }
}

/// The menu's own keys, newly down: 1–9 on the first page, Tab (the kind of transport), Page Up
/// and Down, Space (the dialog's box), letters and digits into the search, Backspace. Whether the
/// picture changed.
pub(in crate::settings) fn keys(s: &mut State, fresh: &[u8]) -> bool {
    let lobby = linkomods::lobby().unwrap_or_default();
    let a = lobby.account.clone().unwrap_or_default();
    keys_with(s, fresh, &lobby, &a, typed)
}

fn keys_with(s: &mut State, fresh: &[u8], lobby: &Lobby, a: &Account, typed: fn(u8) -> Option<char>) -> bool {
    if let Page::Voice(voice::View::Key(which)) = s.menu.look.player.page {
        return voice::captured(s, which, fresh);
    }
    let mut changed = false;
    for &vk in fresh {
        let m = &mut s.menu.look.player;
        if let Some(Dialog::Money(d)) = m.dialog.as_mut()
            && let MoneyState::Typing { fault } = &mut d.state
        {
            let digit = match vk {
                0x30..=0x39 => Some(vk - 0x30),
                0x60..=0x69 => Some(vk - 0x60),
                _ => None,
            };
            let transfer = d.kind == Move::Transfer;
            match (vk, digit) {
                (0x09, _) if transfer => d.field = 1 - d.field,
                (0x26, _) if transfer => d.field = 0,
                (0x28, _) if transfer => d.field = 1,
                (0x08, _) => {
                    if d.field == 0 { d.to.pop() } else { d.amount.pop() };
                }
                (_, Some(n)) => {
                    let field = if d.field == 0 && transfer { &mut d.to } else { &mut d.amount };
                    let most = if d.field == 0 && transfer { 6 } else { 9 };
                    // No leading zero in an amount.
                    if field.len() < most && !(n == 0 && field.is_empty() && !(d.field == 0 && transfer)) {
                        field.push((b'0' + n) as char);
                    }
                    if d.field == 0 && transfer && d.to.len() == 6 {
                        d.field = 1;
                    }
                }
                _ => continue,
            }
            *fault = None;
            changed = true;
            continue;
        }
        if let Some(d) = &m.dialog {
            // Space ticks «Не спрашивать» on a cheap purchase.
            if vk == 0x20
                && let Dialog::Buy(b) = d
                && b.state == BuyState::Ask
                && b.price <= NO_ASK_UP_TO
            {
                m.no_ask = !m.no_ask;
                changed = true;
            }
            continue;
        }
        let searching = matches!(m.page, Page::Transport | Page::Teleport | Page::Write);
        let most = if m.page == Page::Write { WRITE_MOST } else { 30 };
        match vk {
            0x09 if m.page == Page::Transport => {
                m.air = !m.air;
                m.group = 0;
                m.row = 0;
                m.top = 0;
                changed = true;
            }
            0x21 | 0x22 => {
                let n = rows(m, lobby, a).len().max(1);
                m.row = if vk == 0x21 { m.row.saturating_sub(8) } else { (m.row + 8).min(n - 1) };
                changed = true;
            }
            0x08 => {
                if searching && !m.search.is_empty() {
                    m.search.pop();
                    m.row = 0;
                    m.top = 0;
                } else {
                    back(s);
                }
                changed = true;
            }
            0x31..=0x39 | 0x61..=0x69 if m.page == Page::Main => {
                let n = usize::from(if vk >= 0x61 { vk - 0x60 } else { vk - 0x30 });
                let list = rows(m, lobby, a);
                // The numbered rows: all but «Выйти с сервера».
                if let Some(r) = list.get(n - 1).filter(|r| r.kind != Kind::Leave) {
                    m.row = n - 1;
                    choose(s, r.kind.clone(), a);
                    changed = true;
                }
            }
            _ if searching => {
                if let Some(c) = typed(vk)
                    && m.search.chars().count() < most
                {
                    // Space only between words.
                    if c != ' ' || !m.search.is_empty() {
                        m.search.push(c);
                        m.row = 0;
                        m.top = 0;
                        changed = true;
                    }
                }
            }
            _ => {}
        }
    }
    changed
}

/// The character a key puts down on the game window's keyboard layout (Cyrillic on a Russian
/// one), lower case; `None` for a key that writes nothing.
#[cfg(windows)]
fn typed(vk: u8) -> Option<char> {
    use windows_sys::Win32::UI::Input::KeyboardAndMouse::{GetKeyboardLayout, MAPVK_VK_TO_VSC, MapVirtualKeyExW, ToUnicodeEx};
    use windows_sys::Win32::UI::WindowsAndMessaging::{GetForegroundWindow, GetWindowThreadProcessId};
    if !matches!(vk, 0x20 | 0x30..=0x39 | 0x41..=0x5A | 0x60..=0x69 | 0xBA..=0xC0 | 0xDB..=0xDF) {
        return None;
    }
    // SAFETY: plain queries; the state and the buffer are ours. Flag 4 leaves the keyboard's
    // dead-key state alone.
    let c = unsafe {
        let layout = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), std::ptr::null_mut()));
        let scan = MapVirtualKeyExW(u32::from(vk), MAPVK_VK_TO_VSC, layout);
        let state = [0u8; 256];
        let mut out = [0u16; 4];
        let n = ToUnicodeEx(u32::from(vk), scan, state.as_ptr(), out.as_mut_ptr(), out.len() as i32, 4, layout);
        (n == 1).then(|| char::from_u32(u32::from(out[0]))).flatten()
    };
    c.or_else(|| ascii_typed(vk)).filter(|c| !c.is_control()).map(|c| c.to_lowercase().next().unwrap_or(c))
}

#[cfg(not(windows))]
fn typed(vk: u8) -> Option<char> {
    ascii_typed(vk)
}

fn ascii_typed(vk: u8) -> Option<char> {
    match vk {
        0x20 => Some(' '),
        0x30..=0x39 => Some(vk as char),
        0x41..=0x5A => Some((vk as char).to_ascii_lowercase()),
        0x60..=0x69 => Some((b'0' + vk - 0x60) as char),
        _ => None,
    }
}

/// The time of day now, `21:14`.
#[cfg(windows)]
fn clock() -> String {
    use windows_sys::Win32::System::SystemInformation::GetLocalTime;
    // SAFETY: fills the struct, which is ours.
    let now = unsafe {
        let mut now = std::mem::zeroed::<windows_sys::Win32::Foundation::SYSTEMTIME>();
        GetLocalTime(&mut now);
        now
    };
    format!("{:02}:{:02}", now.wHour, now.wMinute)
}

#[cfg(not(windows))]
fn clock() -> String {
    String::new()
}

/// What the server answered to the purchase waiting, looked at with the status file (about once a
/// second), and what came of the last purchase done in the world.
pub(in crate::settings) fn poll(s: &mut State, lobby: Option<&Lobby>, now: Instant) {
    admin_poll(s, lobby, now);
    voice::poll(s, lobby, now);
    let a = lobby.and_then(|l| l.account.as_ref());
    // A grant that could not be done (no mark any more, no room): said in the corner.
    if let Some(a) = a
        && !a.grant.is_empty()
    {
        let seen = format!("{}:{}", a.grant, a.grant_state);
        let m = &mut s.menu.look.player;
        if seen != m.grant_seen {
            let failed = a.grant_state == "failed" && !m.grant_seen.is_empty();
            m.grant_seen = seen;
            if failed {
                let why = grant_why(&a.grant_reason);
                super::hud::push(s, super::hud::Kind::Bad, t("hud.failed").to_owned(), larp_core::i18n::format("player.grant.failed", &[&why]), now);
            }
        }
    }
    // The trip back to the spawn point: only a refusal is said (the move is the answer).
    if let Some(id) = s.menu.look.player.spawn_asked
        && let Some(rest) = lobby.and_then(|l| l.command.strip_prefix(&format!("{id}:")))
    {
        s.menu.look.player.spawn_asked = None;
        if let Some(why) = rest.strip_prefix("error:") {
            let why = match why {
                "rate_limited" => t("player.spawn.too_soon").to_owned(),
                "no_spawn" => t("player.spawn.none").to_owned(),
                other => refusal(other, 0, None),
            };
            if s.menu.look.player.open {
                s.menu.note = Some(why);
            } else {
                super::hud::push(s, super::hud::Kind::Bad, t("hud.failed").to_owned(), why, now);
            }
        }
    }
    // «Сменить персонажа»: refused by the mod at once, or what Kerosene answered.
    if let Some(id) = s.menu.look.player.lead_asked {
        let prefix = format!("{id}:");
        let at_once = lobby.and_then(|l| l.command.strip_prefix(&prefix)).and_then(|r| r.strip_prefix("error:")).map(str::to_owned);
        let answer = a.and_then(|a| a.lead_answer.strip_prefix(&prefix)).map(str::to_owned);
        let said = match (at_once, answer.as_deref()) {
            (Some(why), _) => Some((false, lead_refusal(&why))),
            (None, Some("ok")) => Some((true, t("player.lead.done").to_owned())),
            (None, Some(r)) if r.starts_with("error:") => Some((false, lead_refusal(&r["error:".len()..]))),
            _ => None,
        };
        if let Some((ok, text)) = said {
            s.menu.look.player.lead_asked = None;
            if s.menu.look.player.open {
                s.menu.note = Some(text);
            } else if ok {
                super::hud::push(s, super::hud::Kind::Ok, t("player.lead").to_owned(), text, now);
            } else {
                super::hud::push(s, super::hud::Kind::Bad, t("hud.failed").to_owned(), text, now);
            }
        }
    }
    // «Мои облики»: refused by the mod at once, or the answer once the look is on.
    if let Some(id) = s.menu.look.player.look_asked {
        let prefix = format!("{id}:");
        let at_once = lobby.and_then(|l| l.command.strip_prefix(&prefix)).and_then(|r| r.strip_prefix("error:")).map(str::to_owned);
        let answer = a.and_then(|a| a.look_answer.strip_prefix(&prefix)).map(str::to_owned);
        let said = match (at_once, answer.as_deref()) {
            (Some(why), _) => Some((false, look_refusal(&why))),
            (None, Some("ok")) => Some((true, t("player.looks.done").to_owned())),
            (None, Some(r)) if r.starts_with("error:") => Some((false, look_refusal(&r["error:".len()..]))),
            _ => None,
        };
        if let Some((ok, text)) = said {
            s.menu.look.player.look_asked = None;
            if s.menu.look.player.open {
                s.menu.note = Some(text);
            } else if ok {
                super::hud::push(s, super::hud::Kind::Ok, t("player.looks.title").to_owned(), text, now);
            } else {
                super::hud::push(s, super::hud::Kind::Bad, t("hud.failed").to_owned(), text, now);
            }
        }
    }
    // On the line without saying whose car: the server opens the window with the choice and names
    // the order's refusal `choose_car`. The window is the answer: nothing is said.
    if let Some((id, "rp_taxi_duty", ..)) = s.menu.look.player.rp_asked
        && lobby.and_then(|l| l.rp.as_ref()).is_some_and(|r| r.answer == format!("{id}:rp_taxi_duty:error:choose_car"))
    {
        s.menu.look.player.rp_asked = None;
        s.menu.note = None;
    }
    // An RP order of the jobs and papers: what the server answered.
    if let Some((id, cmd, done, since)) = s.menu.look.player.rp_asked.clone() {
        let got = lobby
            .and_then(|l| super::rp::answer_of(l, id, cmd))
            .or_else(|| (now.saturating_duration_since(since) >= ANSWER_WAIT).then(|| Err(super::rp::refusal("timeout"))));
        if let Some(got) = got {
            s.menu.look.player.rp_asked = None;
            // A rating taken: not offered again for that ride or call; back from its page.
            if cmd == "rp_job_rate" {
                let m = &mut s.menu.look.player;
                let sent = m.rate_sent.take();
                if let (true, Some(key)) = (got.is_ok(), sent) {
                    m.rated.push(key);
                    if m.page == Page::Rate {
                        back(s);
                    }
                }
            }
            let (ok, text) = match got {
                Ok(()) => (true, done),
                Err(why) => (false, why),
            };
            if ok {
                let m = &mut s.menu.look.player;
                // A business sold is managed no more: its pages give way to the list.
                if cmd == "rp_biz_sell" && matches!(m.page, Page::BizManage | Page::BizAmount | Page::BizGood | Page::BizStaff | Page::BizLog) {
                    go(m, Page::Businesses);
                }
                if let Some((next, keys)) = follow_up(m, cmd) {
                    let pairs: Vec<(&str, &str)> = keys.iter().map(|(k, v)| (*k, v.as_str())).collect();
                    if let Ok(id) = linkomods::multi_command(next, &pairs) {
                        list_sent(m, id, next);
                    }
                }
            }
            if s.menu.look.player.open {
                s.menu.note = Some(text);
            } else if ok {
                super::hud::push(s, super::hud::Kind::Ok, t("rp.done").to_owned(), text, now);
            } else {
                super::hud::push(s, super::hud::Kind::Bad, t("hud.failed").to_owned(), text, now);
            }
        }
    }
    // Another player showed their passport: said once each (`seq` grows).
    if let Some(rp) = lobby.and_then(|l| l.rp.as_ref()) {
        let seq = rp.shown.as_ref().map_or(0, |p| p.seq);
        let before = s.menu.look.player.shown_seq.replace(seq);
        if let Some(p) = rp.shown.as_ref().filter(|_| before.is_some_and(|b| b != seq) && seq != 0) {
            let age = p.age.map_or_else(String::new, |a| tf("rp.passport.age", &[&a]));
            let body = tf("rp.passport.shown_body", &[&super::rp::passport_text(&p.passport), &super::rp::born_text(&p.born), &age]);
            super::hud::push(s, super::hud::Kind::Ok, tf("rp.passport.shown", &[&p.name]), body, now);
        }
    }
    // Raising another player: only a refusal is said (the band at the top counts the raising).
    if let Some((id, since)) = s.menu.look.player.revive_asked {
        let got = lobby
            .and_then(|l| super::rp::answer_of(l, id, "rp_revive"))
            .or_else(|| (now.saturating_duration_since(since) >= ANSWER_WAIT).then(|| Err(super::rp::refusal("timeout"))));
        if got.is_some() {
            s.menu.look.player.revive_asked = None;
        }
        if let Some(Err(why)) = got {
            if s.menu.look.player.open {
                s.menu.note = Some(why);
            } else {
                super::hud::push(s, super::hud::Kind::Bad, t("hud.failed").to_owned(), why, now);
            }
        }
    }
    // A mark on the map: said when pressed; only the mod's refusal (`no_place`) is said after.
    if let Some((id, since)) = s.menu.look.player.mark_asked {
        let got = lobby.and_then(|l| super::rp::answer_of(l, id, "rp_mark"));
        if got.is_some() || now.saturating_duration_since(since) >= ANSWER_WAIT {
            s.menu.look.player.mark_asked = None;
        }
        if let Some(Err(why)) = got {
            if s.menu.look.player.open {
                s.menu.note = Some(why);
            } else {
                super::hud::push(s, super::hud::Kind::Bad, t("hud.failed").to_owned(), why, now);
            }
        }
    }
    let m = &mut s.menu.look.player;
    // Cash handed over or money sent: the server's answer (the one handed cash answers first).
    if let Some(Dialog::Money(d)) = m.dialog.as_mut()
        && let MoneyState::Waiting { id, since } = d.state
    {
        let cmd = d.kind.cmd();
        let wait = if matches!(d.kind, Move::Give(..)) { GIVE_WAIT } else { ANSWER_WAIT };
        match lobby.and_then(|l| super::rp::answer_of(l, id, cmd)) {
            Some(Ok(())) => {
                d.state = MoneyState::Done { at: now };
                // The log with this move in it (the server sends it when asked).
                let _ = linkomods::multi_command("rp_refresh", &[]);
            }
            Some(Err(why)) => d.state = MoneyState::Refused { why },
            None if now.saturating_duration_since(since) >= wait => d.state = MoneyState::Refused { why: super::rp::refusal("timeout") },
            None => {}
        }
        return;
    }
    let Some(Dialog::Buy(buy)) = m.dialog.as_mut() else { return };
    let BuyState::Waiting { id, since } = buy.state else { return };
    let prefix = format!("{id}:");
    let have = a.and_then(|a| a.mur_tokens);
    // Refused by the mod at once (`command=<id>:error:<why>`): no mark, a busy shop…
    if let Some(why) = lobby.and_then(|l| l.command.strip_prefix(&prefix)).and_then(|r| r.strip_prefix("error:")) {
        buy.state = BuyState::Refused { why: refusal(why, buy.price, have), short: why == "insufficient_tokens" };
    } else if let Some(rest) = a.and_then(|a| a.shop_answer.strip_prefix(&prefix)) {
        match rest.strip_prefix("buy:") {
            Some("ok") => {
                buy.state = BuyState::Done { at: now };
                let bought = Bought { item: buy.item, arg: buy.arg.clone(), title: buy.title.clone(), price: buy.price, at: clock() };
                let (title, text) = (larp_core::i18n::format("hud.bought.title", &[&bought.title]), super::hud::bought_text(bought.price, have));
                m.bought.push(bought);
                if m.bought.len() > 50 {
                    m.bought.remove(0);
                }
                super::hud::push(s, super::hud::Kind::Ok, title, text, now);
            }
            Some(outcome) => {
                let code = outcome.strip_prefix("error:").unwrap_or(outcome);
                buy.state = BuyState::Refused { why: refusal(code, buy.price, have), short: code == "insufficient_tokens" };
            }
            None => {}
        }
    } else if now.saturating_duration_since(since) >= ANSWER_WAIT {
        buy.state = BuyState::Refused { why: refusal("timeout", 0, None), short: false };
    }
}

/// Between two looks at the status file: «Готово» shown long enough shuts the menu. Whether it
/// did.
pub(in crate::settings) fn tick(s: &mut State, now: Instant) -> bool {
    let m = &s.menu.look.player;
    if let Some(Dialog::Money(d)) = &m.dialog
        && let MoneyState::Done { at } = d.state
        && now.saturating_duration_since(at) >= DONE_FOR * 2
    {
        let amount = grouped(d.amount.parse().unwrap_or(0));
        let note = match &d.kind {
            Move::Give(_, name) => tf("rp.give.done", &[&amount, name]),
            Move::Transfer => tf("rp.transfer.done", &[&amount, &super::rp::passport_text(&d.to)]),
            Move::Deposit => tf("rp.deposit.done", &[&amount]),
            Move::Withdraw => tf("rp.withdraw.done", &[&amount]),
        };
        let m = &mut s.menu.look.player;
        m.dialog = None;
        s.menu.note = Some(note);
        return true;
    }
    if let Some(Dialog::Buy(Buy { state: BuyState::Done { at }, .. })) = &m.dialog
        && now.saturating_duration_since(*at) >= DONE_FOR
    {
        s.menu.look.player.dialog = None;
        super::super::menu::close(s);
        return true;
    }
    false
}

/// Where a thing of the last picture is, for the mouse.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Spot {
    Row(usize),
    Back,
    Kind(bool),
    /// A group's chip, by its place («Все» first).
    Chip(usize),
    Button(usize),
    NoAsk,
}

static HITS: Mutex<Vec<([f32; 4], Spot)>> = Mutex::new(Vec::new());

/// The mouse over the menu. Whether the picture changed.
pub(in crate::settings) fn mouse(s: &mut State, ev: MouseEvent) -> bool {
    let at = |x: f32, y: f32| HITS.lock().ok().and_then(|h| h.iter().rev().find(|(r, _)| x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]).map(|(_, i)| *i));
    match ev {
        MouseEvent::Back => {
            act_on(s, BACK);
            true
        }
        MouseEvent::Wheel(d) if d != 0 => {
            if s.menu.look.player.dialog.is_none() {
                act_on(s, if d > 0 { UP } else { DOWN });
            }
            true
        }
        MouseEvent::Wheel(_) => false,
        MouseEvent::Move { x, y } => match at(x, y) {
            Some(Spot::Row(i)) if i != s.menu.look.player.row && s.menu.look.player.dialog.is_none() => {
                s.menu.look.player.row = i;
                true
            }
            Some(Spot::Button(i)) if i != s.menu.look.player.focus => {
                s.menu.look.player.focus = i;
                true
            }
            _ => false,
        },
        MouseEvent::Click { x, y } => {
            let m = &mut s.menu.look.player;
            match at(x, y) {
                Some(Spot::Row(i)) => {
                    m.row = i;
                    act_on(s, CONFIRM);
                }
                Some(Spot::Button(i)) => {
                    m.focus = i;
                    act_on(s, CONFIRM);
                }
                Some(Spot::Back) => act_on(s, BACK),
                Some(Spot::Kind(air)) => {
                    m.air = air;
                    m.group = 0;
                    m.row = 0;
                    m.top = 0;
                }
                Some(Spot::Chip(i)) => {
                    m.search.clear();
                    m.group = i;
                    m.row = 0;
                    m.top = 0;
                }
                Some(Spot::NoAsk) => m.no_ask = !m.no_ask,
                // A click beside the panel shuts it (not while a purchase waits).
                None if x > PANEL_W / 1920.0 && m.dialog.is_none() => super::super::menu::close(s),
                None => return false,
            }
            true
        }
    }
}

/// What the picture shows.
#[derive(Clone)]
struct PView {
    /// LinkoArts RP's look of the server (`None`: not an RP server, the menu stays violet).
    style: Option<brand::Style>,
    name: String,
    server: String,
    players: u32,
    tokens: Option<i64>,
    money: Option<i64>,
    money_game: Option<i64>,
    page: Page,
    page_title: String,
    rows: Vec<Row>,
    picked: usize,
    top: usize,
    search: String,
    air: bool,
    /// The chips of the groups with their counts («Все 5», «Спортивные 3»), and the one picked.
    chips: Vec<(String, usize)>,
    chip: usize,
    prices: (Option<i64>, Option<i64>),
    dialog: Option<Dialog>,
    focus: usize,
    no_ask: bool,
    note: Option<String>,
    page_note: Option<String>,
    foot: String,
    admin_on: bool,
    /// An RP server's character and money (`None` elsewhere).
    rp: Option<Rp>,
    text: f32,
}

fn view(s: &State, lobby: &Lobby, a: &Account) -> PView {
    let m = &s.menu.look.player;
    let list = rows(m, lobby, a);
    // On an RP server the character's name.
    let rp_name = lobby.rp.as_ref().filter(|r| r.has_char()).map(Rp::name);
    let name = rp_name.unwrap_or_else(|| if !a.signed_in.is_empty() { a.signed_in.clone() } else { lobby.me.clone() });
    let list_of = match m.page {
        Page::Transport => Some(if m.air { &m.perks.air } else { &m.perks.car }),
        Page::Teleport => Some(&m.perks.place),
        _ => None,
    };
    let chips = list_of.map(|l| chips(m, l)).unwrap_or_default();
    let chip = if m.search.is_empty() { m.group.min(chips.len().saturating_sub(1)) } else { 0 };
    let page_note = match m.page {
        Page::Transport => Some(t(if m.air { "player.note.air" } else { "player.note.car" }).to_owned()),
        Page::Teleport => Some(t("player.note.teleport").to_owned()),
        _ => None,
    };
    PView {
        style: lobby.rp.as_ref().map(|r| brand::style(Some(&r.ui_style))),
        name,
        server: if a.server.is_empty() { t("welcome.server.unnamed").to_owned() } else { a.server.clone() },
        players: lobby.online(),
        tokens: a.mur_tokens,
        // On an RP server the «$» is the cash in hand.
        money: lobby.rp.as_ref().filter(|r| r.has_char()).and_then(|r| r.cash).or(a.money),
        money_game: a.money_game,
        page: m.page,
        page_title: title(m.page).to_owned(),
        picked: m.row.min(list.len().saturating_sub(1)),
        rows: list,
        top: m.top,
        search: m.search.clone(),
        air: m.air,
        chips,
        chip,
        prices: (a.price(SPAWN_CAR), a.price(SPAWN_AIR)),
        dialog: m.dialog.clone(),
        focus: m.focus,
        no_ask: m.no_ask,
        note: s.menu.note.clone(),
        page_note,
        foot: foot(m).to_owned(),
        admin_on: a.admin_mode,
        rp: lobby.rp.clone(),
        text: text_size(s).2,
    }
}

/// What of the picture the server's data makes: the page, its rows, the head's name, players,
/// tokens and cash.
#[derive(Debug, Clone, PartialEq)]
struct Painting {
    page: Page,
    rows: Vec<Row>,
    head: (String, u32, Option<i64>, Option<i64>),
}

impl Painting {
    fn of(v: &PView) -> Self {
        Self { page: v.page, rows: v.rows.clone(), head: (v.name.clone(), v.players, v.tokens, v.money) }
    }
}

/// The server answered the list asked for: what the file has now is the whole of it, and an empty
/// one is no longer said as loading.
fn list_came(m: &mut Menu, lobby: Option<&Lobby>) {
    let Some(rp) = lobby.and_then(|l| l.rp.as_ref()) else { return };
    if m.list_id.is_some_and(|id| rp.answer.starts_with(&format!("{id}:"))) {
        (m.list_asked, m.list_id) = (None, None);
    }
}

/// Whether the open menu shows what the status file no longer says (a list came, the player raised
/// got up), looked at with the file. The row picked stays picked where the new list has it.
pub(in crate::settings) fn changed(s: &mut State, lobby: Option<&Lobby>) -> bool {
    if !s.menu.look.player.open {
        return false;
    }
    list_came(&mut s.menu.look.player, lobby);
    let (Some(lobby), Some(old)) = (lobby, s.menu.look.player.painted.clone()) else { return false };
    let now = Painting::of(&view(s, lobby, &lobby.account.clone().unwrap_or_default()));
    if now == old {
        return false;
    }
    let m = &mut s.menu.look.player;
    if now.page == old.page
        && let Some(was) = old.rows.get(m.row)
        && let Some(at) = now.rows.iter().position(|r| r.kind == was.kind && r.label == was.label).or_else(|| now.rows.iter().position(|r| r.kind == was.kind && r.kind != Kind::Info))
    {
        m.row = at;
    }
    true
}

/// Shows the menu as it stands.
pub(in crate::settings) fn show(s: &mut State) -> bool {
    let lobby = linkomods::lobby().unwrap_or_default();
    let a = lobby.account.clone().unwrap_or_default();
    let v = view(s, &lobby, &a);
    let Some((_, top)) = paint_with_hits(&v, 320, 180) else { return false };
    // The list scrolled so the row picked is shown (the painter says which rows fitted).
    s.menu.look.player.top = top;
    s.menu.look.player.painted = Some(Painting::of(&v));
    let v = PView { top, ..v };
    larp_gpu::overlay::show_painted(Arc::new(move |w, h| paint(&v, w, h)));
    true
}

/// The two letters of a name the avatar shows.
pub(super) fn initials(name: &str) -> String {
    let words: Vec<&str> = name.split(|c: char| c.is_whitespace() || c == '_' || c == '.' || c == '-').filter(|w| !w.is_empty()).collect();
    let first = |w: &str| w.chars().next().map(|c| c.to_uppercase().collect::<String>()).unwrap_or_default();
    match words.as_slice() {
        [] => "?".to_owned(),
        [one] => one.chars().take(2).flat_map(char::to_uppercase).collect(),
        [a, b, ..] => format!("{}{}", first(a), first(b)),
    }
}

/// The panel's width in the 1920 × 1080 reference.
const PANEL_W: f32 = 600.0;

/// The price chip's ground beside the text, picked or not.
const SOFT: Rgb = (0x2C, 0x26, 0x48);

fn paint(v: &PView, w: u32, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let ((w, h, px), hits) = paint_with_hits(v, w, h)?.0;
    if let Ok(mut kept) = HITS.lock() {
        *kept = hits;
    }
    Some((w, h, px))
}

type Painted = ((u32, u32, Vec<[u8; 4]>), Vec<([f32; 4], Spot)>);

/// The picture, where its things are, and the first row it shows.
fn paint_with_hits(v: &PView, w: u32, h: u32) -> Option<(Painted, usize)> {
    if w < 64 || h < 36 {
        return None;
    }
    // On an RP server in its own look (`brand`); violet elsewhere.
    brand::set_pal(v.style);
    let mut c = Canvas::new(w, h, false)?;
    let k = h as f32 / 1080.0;
    let geo = Geo { k, ox: 0.0, oy: 0.0, text: v.text };
    let panel_x1 = geo.x(PANEL_W).min(w as f32);
    // The panel: dark violet at the top to near black, nearly solid; a violet line on its right.
    {
        let (fh, x1) = ((h.max(2) - 1) as f32, panel_x1.ceil() as usize);
        let px = c.px();
        let (top, mid, low) = (pal().panel_top, pal().panel_mid, pal().ground);
        for y in 0..h as usize {
            let t = y as f32 / fh;
            let col = if t < 0.5 { mix_rgb(top, mid, t * 2.0) } else { mix_rgb(mid, low, (t - 0.5) * 2.0) };
            for x in 0..x1.min(w as usize) {
                let i = (y * w as usize + x) * 4;
                px[i..i + 4].copy_from_slice(&[col.2, col.1, col.0, 247]);
            }
        }
    }
    c.gradient(panel_x1 - geo.s(2.0), 0.0, panel_x1, h as f32, pal().accent_hover, pal().accent_hover);
    let left = geo.x(40.0);
    let right = panel_x1 - geo.s(40.0);
    let mut hits: Vec<([f32; 4], Spot)> = Vec::new();
    // The player: initials in a ringed disc, the name, the server with a green dot.
    let (ax, ay, ar) = (left + geo.s(44.0), geo.y(84.0), geo.s(44.0));
    c.ring(ax, ay, ar + geo.s(3.0), geo.s(2.0), pal().ring);
    c.disc(ax, ay, ar, pal().accent);
    c.gradient(ax - ar * 0.7, ay - ar * 0.7, ax + ar * 0.7, ay + ar * 0.7, pal().accent_hover, pal().accent);
    c.disc(ax, ay, ar * 0.72, pal().accent_hover);
    c.disc(ax, ay, ar, pal().accent);
    let ini = initials(&v.name);
    let ini_font = (HEAD_FACE, geo.px(32.0), 600);
    let iw = c.width(&ini, ini_font);
    c.text(ax - iw / 2.0, ay, &ini, ini_font, pal().on_accent);
    let name_x = ax + ar + geo.s(20.0);
    let name_font = (pal().title_face, geo.px(32.0), 600);
    let shown_name = c.fitted(&v.name, name_font, right - name_x);
    c.text(name_x, geo.y(70.0), &shown_name, name_font, pal().fg);
    let sub_font = (BODY_FACE, geo.px(18.0), 400);
    c.disc(name_x + geo.s(4.5), geo.y(104.0), geo.s(4.5), OK);
    let sub = larp_core::i18n::format("player.server_line", &[&v.server, &v.players]);
    let sub = c.fitted(&sub, sub_font, right - name_x - geo.s(16.0));
    c.text(name_x + geo.s(16.0), geo.y(104.0), &sub, sub_font, pal().dim);
    // The chips: Mur tokens and money, and the admin mode while it is on.
    let chip_font = (HEAD_FACE, geo.px(19.0), 600);
    let mut x = left;
    let mut tops = vec![(
        match v.tokens {
            Some(n) => tokens_text(n),
            None => larp_core::i18n::format("player.chip.tokens", &[&"—"]),
        },
        pal().accent,
        true,
    )];
    if let Some(money) = v.money {
        tops.push((larp_core::i18n::format("player.chip.money", &[&grouped(money)]), pal().fill3, false));
    }
    if v.admin_on {
        tops.push((t("player.chip.admin").to_owned(), WARN, false));
    }
    let (cy0, ch) = (geo.y(152.0), geo.s(40.0));
    for (chip, ground, gem) in &tops {
        let cw = c.width(chip, chip_font) + geo.s(if *gem { 58.0 } else { 34.0 });
        if x + cw > right + geo.s(30.0) {
            break;
        }
        c.capsule(x, cy0, cw, ch, *ground);
        let mut tx = x + geo.s(17.0);
        if *gem {
            super::icons::draw(&mut c, "gem", tx + geo.s(8.0), cy0 + ch / 2.0, geo.s(17.0), pal().on_accent);
            tx += geo.s(24.0);
        }
        let ink = if *ground == WARN { pal().ground } else if *ground == pal().accent { pal().on_accent } else { WHITE };
        c.text(tx, cy0 + ch / 2.0, chip, chip_font, ink);
        x += cw + geo.s(10.0);
    }
    let body = (BODY_FACE, geo.px(22.0), 400);
    // The page's title, with «‹» back, on any page but the first (which has its groups instead).
    let mut y = geo.y(222.0);
    if v.page != Page::Main {
        let head_font = (pal().title_face, geo.px(30.0), 600);
        c.chevron(left + geo.s(6.0), geo.y(241.0), geo.s(20.0), false, pal().dim);
        c.text(left + geo.s(26.0), geo.y(241.0), &v.page_title, head_font, pal().fg);
        hits.push(([left - geo.s(12.0), geo.y(215.0), left + geo.s(300.0), geo.y(267.0)], Spot::Back));
        y = geo.y(272.0);
    }
    // The search, the kinds and the groups (transport and teleport).
    if matches!(v.page, Page::Transport | Page::Teleport | Page::Write) {
        let (sy0, sy1) = (y, y + geo.s(52.0));
        c.round_rect(left, sy0, right, sy1, geo.s(10.0), WHITE, 0.07);
        c.round_outline(left, sy0, right, sy1, geo.s(10.0), geo.s(2.0), pal().focus, if v.search.is_empty() { 0.3 } else { 0.75 });
        let mid = (sy0 + sy1) / 2.0;
        super::icons::draw(&mut c, "search", left + geo.s(26.0), mid, geo.s(18.0), pal().dim);
        let hint = if v.page == Page::Write { t("rp.write.hint") } else { t("player.search") };
        // A long text shows its end, where the typing is.
        let tail: String = {
            let n = v.search.chars().count();
            v.search.chars().skip(n.saturating_sub(80)).collect()
        };
        let (shown, tone) = if v.search.is_empty() { (hint.to_owned(), pal().dim) } else { (format!("{tail}▏"), pal().fg) };
        let room = right - left - geo.s(if v.search.is_empty() { 60.0 } else { 170.0 });
        let shown = c.fitted(&shown, body, room);
        c.text(left + geo.s(46.0), mid, &shown, body, tone);
        if !v.search.is_empty() {
            let key_font = (HEAD_FACE, geo.px(14.0), 600);
            let clear = t("player.search.clear");
            let cw = c.width(clear, (BODY_FACE, geo.px(16.0), 400));
            c.text(right - geo.s(14.0) - cw, mid, clear, (BODY_FACE, geo.px(16.0), 400), pal().fg4);
            let kx = right - geo.s(24.0) - cw - geo.s(34.0);
            c.round_rect(kx, mid - geo.s(11.0), kx + geo.s(34.0), mid + geo.s(11.0), geo.s(5.0), pal().fill3, 1.0);
            c.text(kx + geo.s(6.0), mid, "Esc", key_font, pal().fg);
        }
        y = sy1 + geo.s(14.0);
        if v.page == Page::Transport {
            let (gy0, gy1) = (y, y + geo.s(48.0));
            c.round_rect(left, gy0, right, gy1, geo.s(12.0), WHITE, 0.05);
            let half = (right - left) / 2.0;
            for (i, (air, key, price, icon)) in [(false, "player.kind.ground", v.prices.0, "car"), (true, "player.kind.air", v.prices.1, "heli")].into_iter().enumerate() {
                let (x0, x1) = (left + half * i as f32 + geo.s(4.0), left + half * (i + 1) as f32 - geo.s(4.0));
                let on = v.air == air;
                if on {
                    c.round_rect(x0, gy0 + geo.s(4.0), x1, gy1 - geo.s(4.0), geo.s(9.0), pal().glass, 1.0);
                    c.round_outline(x0, gy0 + geo.s(4.0), x1, gy1 - geo.s(4.0), geo.s(9.0), geo.s(1.0), WHITE, 0.13);
                }
                let label = t(key);
                let lf = (BODY_FACE, geo.px(19.0), 400);
                let pf = (HEAD_FACE, geo.px(15.0), 600);
                let ptext = price.map(|p| p.to_string());
                let pw = ptext.as_ref().map_or(0.0, |p| c.width(p, pf) + geo.s(34.0));
                let lw = c.width(label, lf);
                let total = geo.s(26.0) + lw + if pw > 0.0 { geo.s(10.0) + pw } else { 0.0 };
                let mut cx = (x0 + x1 - total) / 2.0;
                let midg = (gy0 + gy1) / 2.0;
                let tone = if on { pal().fg } else { pal().dim };
                super::icons::draw(&mut c, icon, cx + geo.s(9.0), midg, geo.s(18.0), tone);
                cx += geo.s(26.0);
                c.text(cx, midg, label, lf, tone);
                cx += lw + geo.s(10.0);
                if let Some(p) = ptext {
                    c.capsule(cx, midg - geo.s(12.0), pw, geo.s(24.0), pal().soft);
                    super::icons::draw(&mut c, "gem", cx + geo.s(12.0), midg, geo.s(12.0), pal().accent_fg);
                    c.text(cx + geo.s(22.0), midg, &p, pf, pal().accent_fg);
                }
                hits.push(([x0, gy0, x1, gy1], Spot::Kind(air)));
            }
            y = gy1 + geo.s(14.0);
        }
        // The groups as chips with their counts, sliding so the one picked shows.
        if !v.chips.is_empty() {
            let cf = (BODY_FACE, geo.px(17.0), 400);
            let chh = geo.s(34.0);
            let widths: Vec<f32> = v.chips.iter().map(|(g, n)| c.width(&format!("{g} {n}"), cf) + geo.s(26.0)).collect();
            let start_of = |i: usize| widths[..i].iter().map(|w| w + geo.s(8.0)).sum::<f32>();
            let room = right - left;
            let shift = (start_of(v.chip) + widths[v.chip] - room).max(0.0);
            for (i, (g, n)) in v.chips.iter().enumerate() {
                let x0 = left + start_of(i) - shift;
                let x1 = x0 + widths[i];
                // Only whole chips; the row slides to show the one picked.
                if x0 < left - geo.s(1.0) || x1 > right + geo.s(1.0) {
                    continue;
                }
                let on = i == v.chip;
                let empty = *n == 0 && i > 0;
                c.capsule(x0, y, widths[i], chh, if on { pal().soft } else { pal().chip });
                if on {
                    c.round_outline(x0, y, x1, y + chh, chh / 2.0, geo.s(1.5), pal().accent, 0.9);
                }
                let label = format!("{g} ");
                let lw = c.width(&label, cf);
                c.text(x0 + geo.s(13.0), y + chh / 2.0, &label, cf, if on { pal().accent_fg } else if empty { pal().fg4 } else { pal().fg });
                c.text(x0 + geo.s(13.0) + lw, y + chh / 2.0, &n.to_string(), cf, if on { pal().accent_fg } else { pal().fg4 });
                hits.push(([x0.max(left), y, x1.min(right), y + chh], Spot::Chip(i)));
            }
            y += chh + geo.s(14.0);
        }
    }
    // An RP server's money: the cash and the bank, large.
    if v.page == Page::Money
        && let Some(rp) = &v.rp
    {
        let half = (right - left) / 2.0;
        let label = (HEAD_FACE, geo.px(15.0), 700);
        let big = (TITLE_FACE, geo.px(44.0), 600);
        for (i, (key, n)) in [("rp.money.cash", rp.cash), ("rp.money.bank", rp.bank)].into_iter().enumerate() {
            let x = left + half * i as f32;
            c.text(x, y + geo.s(14.0), &t(key).to_uppercase(), label, pal().fg4);
            let text = n.map_or_else(|| "—".to_owned(), |n| format!("$ {}", grouped(n)));
            let text = c.fitted(&text, big, half - geo.s(16.0));
            c.text(x, y + geo.s(58.0), &text, big, pal().fg);
        }
        if !rp.passport.is_empty() {
            let line = tf("rp.money.account", &[&super::rp::passport_text(&rp.passport)]);
            c.text(left, y + geo.s(104.0), &line, (BODY_FACE, geo.px(18.0), 400), pal().dim);
        }
        y += geo.s(132.0);
    }
    // An RP server's papers: the passport as a card.
    if v.page == Page::Documents
        && let Some(rp) = &v.rp
    {
        let female = match rp.sex.as_str() {
            "f" => Some(true),
            "m" => Some(false),
            _ => None,
        };
        y = super::rp::paint_passport(&mut c, geo, left, y, right, &rp.name(), &rp.passport, &rp.born, female) + geo.s(18.0);
    }
    // The balance, large.
    if v.page == Page::Balance {
        let big = (TITLE_FACE, geo.px(56.0), 600);
        c.text(left, y + geo.s(40.0), &v.tokens.map_or_else(|| "— ◆".to_owned(), |n| format!("{n} ◆")), big, pal().fg);
        if let Some(money) = money_line(v.money, v.money_game) {
            let font = (BODY_FACE, geo.px(30.0), 400);
            let money = c.fitted(&money, font, right - left);
            c.text(left, y + geo.s(98.0), &money, font, pal().dim);
        }
        y += geo.s(132.0);
    }
    // The rows: from `top`, moved on so the row picked is shown.
    let label_font = (BODY_FACE, geo.px(22.0), 400);
    let server_font = (BODY_FACE, geo.px(21.0), 400);
    let value_font = (BODY_FACE, geo.px(18.0), 400);
    let sub_font = (BODY_FACE, geo.px(15.0), 400);
    let head_font = (HEAD_FACE, geo.px(15.0), 700);
    let price_font = (HEAD_FACE, geo.px(17.0), 600);
    let bottom = geo.y(940.0);
    // A row's height, its label's lines and those of the words under it.
    let tall_of = |c: &mut Canvas, r: &Row| -> (f32, Vec<String>, Vec<String>) {
        let go = matches!(r.kind, Kind::Go(_) | Kind::Player(_) | Kind::GiveTo(..) | Kind::Transfer | Kind::Deposit | Kind::Withdraw);
        let alone = r.sub.is_empty() && r.reason.is_none() && r.bar.is_none() && r.price.is_none() && r.toggle.is_none();
        // The room beside the icon, the value and the chevron.
        let mut room = right - left - geo.s(4.0);
        if !r.icon.is_empty() {
            room -= geo.s(50.0);
        }
        if go {
            room -= geo.s(26.0);
        }
        if !r.value.is_empty() {
            let value = c.fitted(&r.value, value_font, (right - left) * 0.4);
            room -= c.width(&value, value_font) + geo.s(24.0);
        }
        let lines = if r.kind == Kind::Info && r.value.is_empty() && alone {
            c.wrap(&r.label, body, right - left - geo.s(32.0))
        } else if v.page != Page::Main && alone && !matches!(r.kind, Kind::Welcome(_) | Kind::Settings | Kind::Leave) {
            // A name too long for its line (an article, a place): on two, beside the value.
            let two = c.wrap(&r.label, if r.kind == Kind::Info { body } else { label_font }, room);
            if two.len() == 2 { two } else { vec![r.label.clone()] }
        } else {
            vec![r.label.clone()]
        };
        // The words under the label (a job's pay, why not): as many lines as they take, up to three.
        let said = r.reason.as_ref().unwrap_or(&r.sub);
        let mut under = Vec::new();
        if v.page != Page::Main && !said.is_empty() && r.bar.is_none() && r.price.is_none() && r.toggle.is_none() && !matches!(r.kind, Kind::Welcome(_)) {
            under = c.wrap(said, sub_font, room);
            if under.len() > 3 {
                let rest = under.split_off(2).join(" ");
                under.push(c.fitted(&rest, sub_font, room));
            }
        }
        let two = (matches!(r.kind, Kind::Welcome(_)) && !r.value.is_empty()) || r.reason.is_some() || !r.sub.is_empty() || r.bar.is_some();
        let tall = if under.len() > 1 {
            geo.s(64.0) + geo.s(20.0) * (under.len() - 1) as f32
        } else if lines.len() > 1 {
            geo.s(18.0) + geo.s(30.0) * lines.len() as f32
        } else if matches!(r.kind, Kind::Perk { .. } | Kind::Waypoint | Kind::SpawnPoint) {
            geo.s(58.0)
        } else if two {
            geo.s(64.0)
        } else if v.page == Page::Main {
            geo.s(52.0)
        } else {
            geo.s(56.0)
        };
        let extra = if r.head.is_some() { geo.s(36.0) } else if r.rule_above { geo.s(22.0) } else { 0.0 };
        (tall + extra, lines, under)
    };
    let heights: Vec<f32> = v.rows.iter().map(|r| tall_of(&mut c, r).0 + geo.s(4.0)).collect();
    let fits = |from: usize| {
        let mut room = bottom - y;
        let mut last = from;
        for (i, hgt) in heights.iter().enumerate().skip(from) {
            if *hgt > room {
                break;
            }
            room -= hgt;
            last = i;
        }
        last
    };
    let mut top = v.top.min(v.picked);
    while top < v.picked && fits(top) < v.picked {
        top += 1;
    }
    for (i, r) in v.rows.iter().enumerate().skip(top) {
        let (tall, lines, more) = tall_of(&mut c, r);
        if y + tall > bottom {
            break;
        }
        let mut ry = y;
        if let Some(head) = &r.head {
            c.text(left, ry + geo.s(18.0), head, head_font, pal().fg4);
            ry += geo.s(36.0);
        } else if r.rule_above {
            c.rect(left, ry + geo.s(10.0), right, ry + geo.s(10.0) + geo.s(1.5).max(1.0), WHITE, 0.08, true);
            ry += geo.s(22.0);
        }
        let rh = tall - (ry - y);
        let mid = ry + rh / 2.0;
        let picked = i == v.picked && v.dialog.is_none();
        if picked {
            c.round_rect(left - geo.s(12.0), ry + geo.s(3.0), right + geo.s(12.0), ry + rh + geo.s(5.0), geo.s(14.0), pal().pick_row, 0.6);
            c.round_rect(left - geo.s(12.0), ry, right + geo.s(12.0), ry + rh, geo.s(14.0), pal().accent, 1.0);
            c.gradient(left - geo.s(4.0), ry + geo.s(3.0), left + geo.s(200.0), ry + rh - geo.s(3.0), pal().accent_hover, pal().accent);
        }
        let leave = r.kind == Kind::Leave;
        let tone = if picked {
            pal().on_accent
        } else if leave {
            BAD
        } else if r.dim {
            pal().fg4
        } else {
            pal().fg
        };
        let second = if picked { pal().pick_text } else { pal().dim };
        // The number (the first page), then the tile with the icon.
        let mut lx = left + geo.s(4.0);
        if v.page == Page::Main && !leave {
            c.text(left + geo.s(4.0), mid, &(i + 1).to_string(), (BODY_FACE, geo.px(15.0), 400), if picked { pal().pick_num } else { pal().fg4 });
            lx = left + geo.s(32.0);
        } else if leave {
            lx = left + geo.s(32.0);
        }
        if !r.icon.is_empty() {
            let big = !r.sub.is_empty() || matches!(r.kind, Kind::Perk { .. } | Kind::Waypoint | Kind::SpawnPoint);
            let ts = geo.s(if big && v.page == Page::Main { 40.0 } else if big { 36.0 } else { 34.0 });
            let (tile, ink) = if picked {
                (mix_rgb(pal().accent, WHITE, 0.2), pal().on_accent)
            } else if leave {
                ((0x4A, 0x22, 0x2A), BAD)
            } else if big {
                (pal().soft, pal().accent_fg)
            } else {
                ((0x26, 0x24, 0x2E), (0xC3, 0xC2, 0xC6))
            };
            c.round_rect(lx, mid - ts / 2.0, lx + ts, mid + ts / 2.0, geo.s(10.0), tile, 1.0);
            super::icons::draw(&mut c, r.icon, lx + ts / 2.0, mid, ts * 0.55, ink);
            lx += ts + geo.s(14.0);
        }
        // At the right: the price, the switch, a key, or the value and a chevron.
        let mut rx = right + geo.s(2.0);
        if let Some(p) = r.price {
            let text = p.to_string();
            let cw = c.width(&text, price_font) + geo.s(42.0);
            let short = r.reason.is_some();
            let (ground, fg) = if short {
                ((0x4A, 0x22, 0x2A), BAD)
            } else if picked {
                (mix_rgb(pal().accent, WHITE, 0.2), pal().on_accent)
            } else {
                (pal().soft, pal().accent_fg)
            };
            c.capsule(rx - cw, mid - geo.s(15.0), cw, geo.s(30.0), ground);
            super::icons::draw(&mut c, "gem", rx - cw + geo.s(15.0), mid, geo.s(13.0), fg);
            c.text(rx - cw + geo.s(27.0), mid, &text, price_font, fg);
            rx -= cw + geo.s(12.0);
        }
        if let Some(on) = r.toggle {
            let (sw, sh) = (geo.s(52.0), geo.s(30.0));
            c.capsule(rx - sw, mid - sh / 2.0, sw, sh, if on { WARN } else { (0x3A, 0x38, 0x44) });
            let knob = if on { rx - sh / 2.0 } else { rx - sw + sh / 2.0 };
            c.disc(knob, mid, sh / 2.0 - geo.s(4.0), WHITE);
            rx -= sw + geo.s(14.0);
            let word = t(if on { "player.toggle.on" } else { "player.toggle.off" });
            c.text_right(rx, mid, word, value_font, if on { WARN } else { second });
            rx -= c.width(word, value_font) + geo.s(12.0);
        }
        if r.kind == Kind::Settings {
            let kf = (HEAD_FACE, geo.px(14.0), 600);
            let kw = c.width(&r.value, kf) + geo.s(14.0);
            c.round_rect(rx - kw, mid - geo.s(12.0), rx, mid + geo.s(12.0), geo.s(5.0), pal().fill3, 1.0);
            c.text(rx - kw + geo.s(7.0), mid, &r.value, kf, pal().fg);
            rx -= kw + geo.s(12.0);
        }
        let go = matches!(r.kind, Kind::Go(_) | Kind::Player(_) | Kind::GiveTo(..) | Kind::Transfer | Kind::Deposit | Kind::Withdraw);
        if go {
            c.chevron(rx - geo.s(6.0), mid, geo.s(16.0), true, if picked { pal().on_accent } else { pal().fg4 });
            rx -= geo.s(26.0);
        }
        if !r.value.is_empty() && r.kind != Kind::Settings && !(matches!(r.kind, Kind::Welcome(_))) {
            let value = c.fitted(&r.value, value_font, (right - left) * 0.4);
            let gem = value.ends_with(" ◆");
            let shown = value.trim_end_matches(" ◆").to_owned();
            if gem {
                super::icons::draw(&mut c, "gem", rx - geo.s(7.0), mid, geo.s(14.0), if picked { pal().on_accent } else { pal().accent_fg });
                rx -= geo.s(20.0);
            }
            c.text_right(rx, mid, &shown, value_font, if picked { second } else { r.value_tone.unwrap_or(second) });
            rx -= c.width(&shown, value_font) + geo.s(12.0);
        }
        let room = rx - lx;
        let font = if r.kind == Kind::Info { body } else if v.page == Page::Main && r.sub.is_empty() { server_font } else { label_font };
        let under = match (&r.reason, matches!(r.kind, Kind::Welcome(_)) && !r.value.is_empty()) {
            (Some(why), _) => Some((why.clone(), if picked { pal().on_accent } else { BAD })),
            (None, true) => Some((r.value.clone(), second)),
            (None, false) if !r.sub.is_empty() => Some((r.sub.clone(), second)),
            _ => None,
        };
        if let (Some(share), None) = (r.bar, &r.reason) {
            // The label, then the bar (the experience to the next level) with the line beside it.
            let label = c.fitted(&r.label, font, room);
            c.text(lx, mid - geo.s(10.0), &label, font, tone);
            let bw = (room * 0.45).min(geo.s(200.0));
            let by = mid + geo.s(14.0);
            c.round_rect(lx, by - geo.s(3.0), lx + bw, by + geo.s(3.0), geo.s(3.0), WHITE, if picked { 0.3 } else { 0.1 });
            let fw = bw * share.clamp(0.0, 1.0);
            if fw > geo.s(1.0) {
                c.round_rect(lx, by - geo.s(3.0), lx + fw, by + geo.s(3.0), geo.s(3.0), if picked { pal().on_accent } else { pal().accent_fg }, 1.0);
            }
            if !r.sub.is_empty() {
                let text = c.fitted(&r.sub, sub_font, room - bw - geo.s(12.0));
                c.text(lx + bw + geo.s(12.0), by, &text, sub_font, second);
            }
        } else if let Some((text, col)) = under {
            let label = c.fitted(&r.label, font, room);
            let up = geo.s(10.0) * more.len().saturating_sub(1) as f32;
            c.text(lx, mid - geo.s(10.0) - up, &label, font, tone);
            if more.len() > 1 {
                for (j, line) in more.iter().enumerate() {
                    c.text(lx, mid + geo.s(14.0) - up + geo.s(20.0) * j as f32, line, sub_font, col);
                }
            } else {
                let text = c.fitted(&text, sub_font, room);
                c.text(lx, mid + geo.s(14.0), &text, sub_font, col);
            }
        } else if lines.len() > 1 {
            for (j, line) in lines.iter().enumerate() {
                c.text(lx, ry + geo.s(24.0) + geo.s(30.0) * j as f32, line, font, tone);
            }
        } else {
            let label = c.fitted(&r.label, font, room);
            c.text(lx, mid, &label, font, tone);
        }
        if r.pending {
            c.disc(right + geo.s(4.0), mid, geo.s(4.0), pal().accent_fg);
        }
        if r.kind != Kind::Info {
            hits.push(([left - geo.s(12.0), ry, right + geo.s(12.0), ry + rh], Spot::Row(i)));
        }
        y += tall + geo.s(4.0);
    }
    // What came of the last step, else what this page's purchases do; and the keys.
    let note_font = (BODY_FACE, geo.px(18.0), 400);
    let (note, tone) = match (&v.note, &v.page_note) {
        (Some(note), _) => (Some(note.clone()), pal().accent_fg),
        (None, Some(note)) => (Some(note.clone()), pal().accent_fg),
        (None, None) if v.page == Page::Main => (Some(t("player.note.digits").to_owned()), pal().fg4),
        _ => (None, pal().dim),
    };
    if let Some(note) = note {
        super::icons::draw(&mut c, "info", left + geo.s(9.0), geo.y(980.0), geo.s(18.0), tone);
        for (j, line) in c.wrap(&note, note_font, right - left - geo.s(30.0)).into_iter().take(2).enumerate() {
            c.text(left + geo.s(30.0), geo.y(980.0) + geo.s(24.0) * j as f32, &line, note_font, tone);
        }
    }
    paint_keys(&mut c, geo, &v.foot, left, geo.y(1034.0), panel_x1 - geo.s(20.0));
    // A dialog over the panel.
    if let Some(d) = &v.dialog {
        c.rect(0.0, 0.0, panel_x1 - geo.s(2.0), h as f32, pal().ground, 0.6, true);
        paint_dialog(&mut c, geo, d, v, left, right, &mut hits);
    }
    // Beside the panel: nothing (the game shows through).
    let x1 = panel_x1.ceil() as usize;
    let pixels: Vec<[u8; 4]> = c
        .px()
        .chunks_exact(4)
        .enumerate()
        .map(|(i, p)| {
            if i % w as usize >= x1 {
                [0, 0, 0, 0]
            } else {
                [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]
            }
        })
        .collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some((((w, h, pixels), hits), top))
}

/// The keys at the foot: «↑↓ выбор · Enter открыть» as key caps and their words. A part's first
/// word is the key (several keys joined by a space before a word that is not a key are one cap
/// each).
fn paint_keys(c: &mut Canvas, geo: Geo, foot: &str, x0: f32, mid: f32, room_right: f32) {
    let cap_font = (HEAD_FACE, geo.px(14.0), 600);
    let word_font = (BODY_FACE, geo.px(16.0), 400);
    let mut x = x0;
    for part in foot.split(" · ") {
        let (keys, words) = part.split_once(' ').unwrap_or((part, ""));
        let cw = c.width(keys, cap_font) + geo.s(16.0);
        let ww = c.width(words, word_font);
        if x + cw + geo.s(8.0) + ww > room_right {
            break;
        }
        c.round_rect(x, mid - geo.s(14.0), x + cw, mid + geo.s(14.0), geo.s(6.0), pal().key_box, 1.0);
        c.round_outline(x, mid - geo.s(14.0), x + cw, mid + geo.s(14.0), geo.s(6.0), geo.s(1.0), WHITE, 0.13);
        c.text(x + geo.s(8.0), mid, keys, cap_font, pal().fg);
        x += cw + geo.s(8.0);
        c.text(x, mid, words, word_font, pal().dim);
        x += ww + geo.s(20.0);
    }
}

fn dialog_label(b: DButton, d: &Dialog) -> String {
    match (b, d) {
        (DButton::Cancel, _) => t("player.dialog.cancel").to_owned(),
        (DButton::Buy, Dialog::Buy(buy)) => match buy.state {
            BuyState::Waiting { .. } => t("player.dialog.buying").to_owned(),
            BuyState::Done { .. } => t("player.dialog.done").to_owned(),
            _ => larp_core::i18n::format("player.dialog.buy", &[&buy.price]),
        },
        (DButton::Refill, _) => t("player.dialog.refill").to_owned(),
        (DButton::Understood, _) => t("player.dialog.understood").to_owned(),
        (DButton::No, _) => t("player.dialog.no").to_owned(),
        (DButton::Yes, Dialog::Leave) => t("player.dialog.leave").to_owned(),
        (DButton::Next, _) => t("rp.dialog.next").to_owned(),
        (DButton::Again, _) => t("rp.dialog.again").to_owned(),
        (DButton::Send, Dialog::Money(m)) => match m.state {
            MoneyState::Waiting { .. } if matches!(m.kind, Move::Give(..)) => t("rp.dialog.waiting_give").to_owned(),
            MoneyState::Waiting { .. } => t("rp.dialog.sending").to_owned(),
            MoneyState::Done { .. } => t("player.dialog.done").to_owned(),
            _ => tf(
                match m.kind {
                    Move::Give(..) => "rp.dialog.give",
                    Move::Transfer => "rp.dialog.send",
                    Move::Deposit => "rp.dialog.deposit",
                    Move::Withdraw => "rp.dialog.withdraw",
                },
                &[&grouped(m.amount.parse().unwrap_or(0))],
            ),
        },
        _ => t("player.dialog.yes").to_owned(),
    }
}

fn paint_dialog(c: &mut Canvas, geo: Geo, d: &Dialog, v: &PView, left: f32, right: f32, hits: &mut Vec<([f32; 4], Spot)>) {
    if let Dialog::Money(m) = d {
        paint_money(c, geo, d, m, v, left, right, hits);
        return;
    }
    let title_font = (HEAD_FACE, geo.px(30.0), 600);
    let body = (BODY_FACE, geo.px(22.0), 400);
    let lead = (BODY_FACE, geo.px(26.0), 400);
    let (x0, x1) = (left, right);
    let inner = (x0 + geo.s(32.0), x1 - geo.s(32.0));
    let (title, lines): (String, Vec<(String, Rgb)>) = match d {
        Dialog::Buy(b) => (t("player.dialog.confirm").to_owned(), vec![(b.title.clone(), pal().fg), (b.detail.clone(), pal().dim)]),
        Dialog::Leave => (t("player.dialog.leave_title").to_owned(), vec![(t("player.dialog.leave_text").to_owned(), pal().dim)]),
        Dialog::Admin => (t("player.dialog.admin_title").to_owned(), vec![(t("player.dialog.admin_text").to_owned(), pal().dim)]),
        Dialog::AdminDo(o) => (format!("{}?", o.title), vec![(t("admin.ask.text").to_owned(), pal().dim)]),
        Dialog::Money(_) => (String::new(), Vec::new()),
    };
    // The text broken into lines first, so the window is as tall as it needs.
    let mut wrapped: Vec<(String, Rgb, Font)> = Vec::new();
    for (j, (text, tone)) in lines.iter().enumerate() {
        let font = if j == 0 && matches!(d, Dialog::Buy(_)) { lead } else { body };
        for line in c.wrap(text, font, inner.1 - inner.0).into_iter().take(3) {
            wrapped.push((line, *tone, font));
        }
    }
    let buy = match d {
        Dialog::Buy(b) => Some(b),
        _ => None,
    };
    let refused = buy.and_then(|b| match &b.state {
        BuyState::Refused { why, .. } => Some(why.clone()),
        _ => None,
    });
    let refused_lines = refused.as_ref().map(|why| c.wrap(why, body, inner.1 - inner.0)).unwrap_or_default();
    let table = buy.is_some() && refused.is_none();
    let check = buy.is_some_and(|b| b.price <= NO_ASK_UP_TO && b.state == BuyState::Ask);
    // As tall as what is drawn below: the title, the lines, the table, the refusal, the box,
    // then the buttons.
    let height = geo.s(92.0)
        + geo.s(32.0) * wrapped.len() as f32
        + if table { geo.s(118.0) } else { geo.s(8.0) }
        + geo.s(30.0) * refused_lines.len() as f32
        + if check { geo.s(56.0) } else { 0.0 }
        + geo.s(24.0 + 56.0 + 32.0);
    let y0 = (geo.y(540.0) - height / 2.0).max(geo.y(240.0));
    let y1 = y0 + height;
    c.round_rect(x0, y0, x1, y1, geo.s(24.0), pal().dialog, 1.0);
    c.round_outline(x0, y0, x1, y1, geo.s(24.0), geo.s(1.5).max(1.0), WHITE, 0.13);
    c.text(inner.0, y0 + geo.s(48.0), &title, title_font, pal().fg);
    let mut y = y0 + geo.s(92.0);
    for (line, tone, font) in &wrapped {
        c.text(inner.0, y, line, *font, *tone);
        y += geo.s(32.0);
    }
    if let Some(b) = buy
        && table
    {
        c.rect(inner.0, y, inner.1, y + geo.s(1.5).max(1.0), WHITE, 0.08, true);
        y += geo.s(32.0);
        c.text(inner.0, y, t("player.dialog.price"), lead, pal().dim);
        c.text_right(inner.1, y, &format!("{} ◆", b.price), (HEAD_FACE, geo.px(26.0), 600), pal().fg);
        y += geo.s(38.0);
        c.text(inner.0, y, t("player.dialog.after"), lead, pal().dim);
        let after = match v.tokens {
            Some(n) => format!("{n} → {} ◆", n - b.price),
            None => "—".to_owned(),
        };
        c.text_right(inner.1, y, &after, lead, pal().fg);
        y += geo.s(30.0);
        c.rect(inner.0, y, inner.1, y + geo.s(1.5).max(1.0), WHITE, 0.08, true);
        y += geo.s(18.0);
    }
    for line in &refused_lines {
        y += geo.s(30.0);
        c.text(inner.0, y - geo.s(12.0), line, body, BAD);
    }
    if check {
        let mid = y + geo.s(30.0);
        let (bx0, by0) = (inner.0, mid - geo.s(12.0));
        c.round_outline(bx0, by0, bx0 + geo.s(24.0), by0 + geo.s(24.0), geo.s(6.0), geo.s(2.0), if v.no_ask { pal().accent_fg } else { pal().dim }, 1.0);
        if v.no_ask {
            c.round_rect(bx0 + geo.s(5.0), by0 + geo.s(5.0), bx0 + geo.s(19.0), by0 + geo.s(19.0), geo.s(3.0), pal().accent_fg, 1.0);
        }
        let text = larp_core::i18n::format("player.dialog.no_ask", &[&NO_ASK_UP_TO]);
        let text = c.fitted(&text, body, inner.1 - inner.0 - geo.s(40.0));
        c.text(bx0 + geo.s(36.0), mid, &text, body, pal().fg);
        hits.push(([bx0, by0 - geo.s(6.0), inner.1, by0 + geo.s(30.0)], Spot::NoAsk));
    }
    // The buttons, the main one last at the right.
    let list = dialog_buttons(d);
    let (bh, by) = (geo.s(56.0), y1 - geo.s(32.0) - geo.s(56.0));
    let font = (HEAD_FACE, geo.px(24.0), 600);
    let n = list.len();
    let gap = geo.s(16.0);
    let side = if n == 2 { geo.s(150.0) } else { 0.0 };
    let waiting = buy.is_some_and(|b| matches!(b.state, BuyState::Waiting { .. }));
    let done = buy.is_some_and(|b| matches!(b.state, BuyState::Done { .. }));
    for (i, b) in list.iter().enumerate() {
        let main = i + 1 == n;
        let (bx0, bx1) = if n == 1 {
            (inner.0, inner.1)
        } else if main {
            (inner.0 + side + gap, inner.1)
        } else {
            (inner.0, inner.0 + side)
        };
        let focused = i == v.focus.min(n - 1);
        let (ground, a) = if main && done {
            ((0x24, 0x5E, 0x4A), 1.0)
        } else if main && *b == DButton::Yes && matches!(d, Dialog::Leave) {
            (BAD, 1.0)
        } else if main {
            (if focused { pal().accent_hover } else { pal().accent }, if waiting { 0.5 } else { 1.0 })
        } else {
            (pal().fill3, 1.0)
        };
        c.round_rect(bx0, by, bx1, by + bh, geo.s(12.0), ground, a);
        if focused && !waiting && !done {
            c.round_outline(bx0 - geo.s(1.0), by - geo.s(1.0), bx1 + geo.s(1.0), by + bh + geo.s(1.0), geo.s(13.0), geo.s(2.0), pal().focus, 0.75);
        }
        let label = dialog_label(*b, d);
        let label = c.fitted(&label, font, bx1 - bx0 - geo.s(16.0));
        let lw = c.width(&label, font);
        let ink = if main && done { OK } else if ground == pal().accent || ground == pal().accent_hover { pal().on_accent } else { WHITE };
        c.text((bx0 + bx1 - lw) / 2.0, by + bh / 2.0, &label, font, ink);
        hits.push(([bx0, by, bx1, by + bh], Spot::Button(i)));
    }
}

/// The money's dialog: typed (the account's number and the amount), then confirmed with what is
/// left after it, then waited for.
#[allow(clippy::too_many_arguments)]
fn paint_money(c: &mut Canvas, geo: Geo, d: &Dialog, m: &MoneyAsk, v: &PView, left: f32, right: f32, hits: &mut Vec<([f32; 4], Spot)>) {
    let title_font = (HEAD_FACE, geo.px(30.0), 600);
    let body = (BODY_FACE, geo.px(22.0), 400);
    let lead = (BODY_FACE, geo.px(24.0), 400);
    let label_font = (HEAD_FACE, geo.px(14.0), 700);
    let field_font = (HEAD_FACE, geo.px(28.0), 600);
    let inner = (left + geo.s(32.0), right - geo.s(32.0));
    let rp = v.rp.clone().unwrap_or_default();
    let typing = matches!(m.state, MoneyState::Typing { .. });
    let (have, left_today) = money_room(m, &rp);
    let title = t(m.kind.title());
    let amount = m.amount.parse::<i64>().unwrap_or(0);
    let fault = match &m.state {
        MoneyState::Typing { fault } => fault.clone(),
        MoneyState::Refused { why } => Some(why.clone()),
        _ => None,
    };
    let fault_lines = fault.as_ref().map(|f| c.wrap(f, body, inner.1 - inner.0)).unwrap_or_default();
    let fields = if typing { if m.kind == Move::Transfer { 2 } else { 1 } } else { 0 };
    let height = geo.s(92.0)
        + geo.s(36.0)
        + geo.s(96.0) * fields as f32
        + if typing { geo.s(30.0) } else { geo.s(130.0) }
        + geo.s(30.0) * fault_lines.len() as f32
        + geo.s(24.0 + 56.0 + 32.0);
    let y0 = (geo.y(540.0) - height / 2.0).max(geo.y(240.0));
    let y1 = y0 + height;
    c.round_rect(left, y0, right, y1, geo.s(24.0), pal().dialog, 1.0);
    c.round_outline(left, y0, right, y1, geo.s(24.0), geo.s(1.5).max(1.0), WHITE, 0.13);
    c.text(inner.0, y0 + geo.s(48.0), title, title_font, pal().fg);
    let mut y = y0 + geo.s(92.0);
    // To whom.
    let to = match &m.kind {
        Move::Give(_, name) => tf("rp.dialog.to", &[name]),
        Move::Transfer if m.to.len() == 6 => tf("rp.dialog.to_account", &[&super::rp::passport_text(&m.to)]),
        Move::Transfer => t("rp.transfer.text").to_owned(),
        Move::Deposit => t("rp.deposit.text").to_owned(),
        Move::Withdraw => t("rp.withdraw.text").to_owned(),
    };
    let to = c.fitted(&to, lead, inner.1 - inner.0);
    c.text(inner.0, y, &to, lead, pal().dim);
    y += geo.s(36.0);
    if typing {
        let field = |c: &mut Canvas, y: &mut f32, on: bool, label: &str, shown: String, empty: bool| {
            c.text(inner.0, *y + geo.s(4.0), &label.to_uppercase(), label_font, pal().dim);
            let (fy0, fy1) = (*y + geo.s(20.0), *y + geo.s(80.0));
            c.round_rect(inner.0, fy0, inner.1, fy1, geo.s(12.0), pal().deep, 1.0);
            c.round_outline(inner.0, fy0, inner.1, fy1, geo.s(12.0), geo.s(if on { 2.0 } else { 1.0 }), if on { pal().focus } else { WHITE }, if on { 0.9 } else { 0.12 });
            let mid = (fy0 + fy1) / 2.0;
            c.text(inner.0 + geo.s(18.0), mid, &shown, field_font, if empty { pal().fg4 } else { pal().fg });
            if on {
                let cx = inner.0 + geo.s(18.0) + if empty { 0.0 } else { c.width(&shown, field_font) } + geo.s(3.0);
                c.rect(cx, mid - geo.s(16.0), cx + geo.s(2.0), mid + geo.s(16.0), pal().focus, 1.0, true);
            }
            *y += geo.s(96.0);
        };
        if m.kind == Move::Transfer {
            let shown = if m.to.is_empty() { t("rp.transfer.number_hint").to_owned() } else { super::rp::passport_text(&m.to) };
            field(c, &mut y, m.field == 0, t("rp.transfer.number"), shown, m.to.is_empty());
        }
        let shown = if m.amount.is_empty() { "$ 0".to_owned() } else { format!("$ {}", grouped(amount)) };
        field(c, &mut y, m.field == 1 || m.kind != Move::Transfer, t("rp.dialog.amount"), shown, m.amount.is_empty());
        // What there is to send from.
        let room = match (have, left_today) {
            (Some(h), Some(l)) => tf("rp.dialog.room_daily", &[&grouped(h), &grouped(l)]),
            (Some(h), None) => tf(if m.kind.out_of_cash() { "rp.dialog.room_cash" } else { "rp.dialog.room_bank" }, &[&grouped(h)]),
            _ => String::new(),
        };
        let room = c.fitted(&room, (BODY_FACE, geo.px(18.0), 400), inner.1 - inner.0);
        c.text(inner.0, y + geo.s(2.0), &room, (BODY_FACE, geo.px(18.0), 400), pal().fg4);
        y += geo.s(30.0);
    } else {
        // The sum, and what is left after it.
        c.rect(inner.0, y, inner.1, y + geo.s(1.5).max(1.0), WHITE, 0.08, true);
        y += geo.s(32.0);
        c.text(inner.0, y, t("rp.dialog.amount"), lead, pal().dim);
        c.text_right(inner.1, y, &format!("$ {}", grouped(amount)), (HEAD_FACE, geo.px(26.0), 600), pal().fg);
        y += geo.s(40.0);
        c.text(inner.0, y, t(if m.kind.out_of_cash() { "rp.money.cash" } else { "rp.money.bank" }), lead, pal().dim);
        // Once sent, what there was then (the status already says what is left).
        let had = if matches!(m.state, MoneyState::Ask) { have } else { m.before.or(have) };
        let after = had.map_or_else(|| "—".to_owned(), |h| format!("{} → {}", grouped(h), grouped(h - amount)));
        c.text_right(inner.1, y, &after, lead, pal().fg);
        y += geo.s(30.0);
        c.rect(inner.0, y, inner.1, y + geo.s(1.5).max(1.0), WHITE, 0.08, true);
        y += geo.s(28.0);
    }
    for line in &fault_lines {
        y += geo.s(30.0);
        c.text(inner.0, y - geo.s(12.0), line, body, BAD);
    }
    // The buttons, the main one at the right.
    let list = dialog_buttons(d);
    let (bh, by) = (geo.s(56.0), y1 - geo.s(32.0) - geo.s(56.0));
    let font = (HEAD_FACE, geo.px(24.0), 600);
    let n = list.len();
    let side = geo.s(150.0);
    let waiting = matches!(m.state, MoneyState::Waiting { .. });
    let done = matches!(m.state, MoneyState::Done { .. });
    for (i, b) in list.iter().enumerate() {
        let main = i + 1 == n;
        let (bx0, bx1) = if main { (inner.0 + side + geo.s(16.0), inner.1) } else { (inner.0, inner.0 + side) };
        let focused = i == v.focus.min(n - 1);
        let (ground, a) = if main && done {
            ((0x24, 0x5E, 0x4A), 1.0)
        } else if main {
            (if focused { pal().accent_hover } else { pal().accent }, if waiting { 0.5 } else { 1.0 })
        } else {
            (pal().fill3, if waiting || done { 0.5 } else { 1.0 })
        };
        c.round_rect(bx0, by, bx1, by + bh, geo.s(12.0), ground, a);
        if focused && !waiting && !done {
            c.round_outline(bx0 - geo.s(1.0), by - geo.s(1.0), bx1 + geo.s(1.0), by + bh + geo.s(1.0), geo.s(13.0), geo.s(2.0), pal().focus, 0.75);
        }
        let label = dialog_label(*b, d);
        let label = c.fitted(&label, font, bx1 - bx0 - geo.s(16.0));
        let lw = c.width(&label, font);
        let ink = if main && done { OK } else if ground == pal().accent || ground == pal().accent_hover { pal().on_accent } else { WHITE };
        c.text((bx0 + bx1 - lw) / 2.0, by + bh / 2.0, &label, font, ink);
        hits.push(([bx0, by, bx1, by + bh], Spot::Button(i)));
    }
}

/// How long «Home — меню» stays once the world is there, and how long it then takes to go.
const HINT_STAYS: Duration = Duration::from_secs(30);
const HINT_GOES: Duration = Duration::from_millis(1200);
/// Whoever has not opened Home by then is told once more.
const HINT_AGAIN: Duration = Duration::from_secs(5 * 60);
/// Off the server for this long, the next connection is a new entry (less: the line dropped).
const HINT_LEFT: Duration = Duration::from_secs(5);
/// The steps the hint goes in; this many: whole.
const HINT_WHOLE: u8 = 24;

/// When «Home — меню» is said: once at each entry to a server, and once more to whoever never
/// opened Home. `in_world` falls and rises again within an entry (a death, a teleport, another
/// character), so an entry ends only with the connection.
#[derive(Default, Debug)]
struct HintTimes {
    server: String,
    /// Since when the server is left.
    left: Option<Instant>,
    /// Since when it is said in this entry, and said again.
    first: Option<Instant>,
    again: Option<Instant>,
    /// Home was opened by its key in this run of the game.
    home: bool,
}

impl HintTimes {
    /// The entry it is now, by the status file (`None`: not read this time, nothing is known).
    fn entry(&mut self, lobby: Option<&Lobby>, now: Instant) {
        let Some(l) = lobby else { return };
        let mut new = false;
        if l.state == "connected" {
            self.left = None;
            if let Some(a) = l.account.as_ref().filter(|a| a.server != self.server) {
                new = !self.server.is_empty();
                self.server = a.server.clone();
            }
        } else {
            new = now >= *self.left.get_or_insert(now) + HINT_LEFT;
        }
        if new {
            (self.first, self.again) = (None, None);
        }
    }

    /// The corner is free and the world is there: said from now on, if it is time.
    fn free(&mut self, now: Instant) {
        match self.first {
            None => self.first = Some(now),
            Some(first) if !self.home && self.again.is_none() && now >= first + HINT_AGAIN => self.again = Some(now),
            Some(_) => {}
        }
    }

    /// How much of it is left to see, in [`HINT_WHOLE`]ths.
    fn level(&self, now: Instant) -> u8 {
        let Some(since) = self.again.or(self.first) else { return 0 };
        let going = now.saturating_duration_since(since).saturating_sub(HINT_STAYS).as_secs_f32() / HINT_GOES.as_secs_f32();
        ((1.0 - going.min(1.0)) * f32::from(HINT_WHOLE)).ceil() as u8
    }
}

/// What the corner says, how much of it is seen, and whether it goes by itself.
#[derive(Clone, Default, PartialEq, Debug)]
struct Hint {
    text: String,
    level: u8,
    goes: bool,
}

/// Home was opened by its key: the player knows it.
pub(in crate::settings) fn home_known(s: &mut State) {
    s.menu.look.player.hint_times.home = true;
}

/// What the corner says at `now`; `covered`: a menu or the game's map is over it.
fn hint_said(times: &mut HintTimes, lobby: Option<&Lobby>, covered: bool, now: Instant) -> Hint {
    times.entry(lobby, now);
    // Not on the loading screen before the world (the F10 session's runs, 19.12).
    let loading = lobby.and_then(|l| l.in_world) == Some(false);
    if !available(lobby) || loading || covered {
        return Hint::default();
    }
    let a = lobby.and_then(|l| l.account.as_ref());
    let admin = a.is_some_and(|a| a.admin_mode).then(|| t("player.chip.admin"));
    let with_admin = |base: &str| admin.map_or_else(|| base.to_owned(), |chip| format!("{chip} · {base}"));
    // The preview's keys and «АДМИН» stay for as long as they are true.
    if a.is_some_and(|a| a.preview) {
        return Hint { text: with_admin(&tf("player.hint.preview", &[&linkomods::editor_key()])), level: HINT_WHOLE, goes: false };
    }
    times.free(now);
    let level = times.level(now);
    match (level, admin) {
        (0, None) => Hint::default(),
        (0, Some(chip)) => Hint { text: chip.to_owned(), level: HINT_WHOLE, goes: false },
        (_, None) => Hint { text: t("player.hint").to_owned(), level, goes: true },
        (_, Some(_)) => Hint { text: with_admin(t("player.hint")), level: HINT_WHOLE, goes: false },
    }
}

/// The small word in the bottom left corner while the game is on a LinkoArts server and no menu is
/// open: the preview's keys while a new look is being seen, «АДМИН» while the admin mode is on,
/// «Home — меню» at the times of [`HintTimes`]. Called with the status file's lobby about once a
/// second.
pub(in crate::settings) fn hint(s: &mut State, lobby: Option<&Lobby>, now: Instant) {
    let covered = crate::settings::menu_open() || crate::mapmouse::is_map_active();
    let m = &mut s.menu.look.player;
    let want = hint_said(&mut m.hint_times, lobby, covered, now);
    show_hint(m, want);
}

/// Every frame: «Home — меню» on its way out is painted a step paler.
pub(in crate::settings) fn hint_goes(s: &mut State, now: Instant) {
    let m = &mut s.menu.look.player;
    if m.hint.goes {
        let level = m.hint_times.level(now);
        if level != m.hint.level {
            let want = if level == 0 { Hint::default() } else { Hint { level, ..m.hint.clone() } };
            show_hint(m, want);
        }
    }
}

fn show_hint(m: &mut Menu, want: Hint) {
    if want == m.hint {
        return;
    }
    m.hint = want.clone();
    if want.text.is_empty() {
        larp_gpu::overlay::hide_bottom_left();
    } else {
        larp_gpu::overlay::show_painted_bottom_left(Arc::new(move |_w, h| paint_hint(&want.text, want.level, h)));
    }
}

/// The hint's small picture for an output `h` high, `level` of [`HINT_WHOLE`] to be seen.
fn paint_hint(text: &str, level: u8, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let k = h as f32 / 1080.0;
    let font = (HEAD_FACE, ((22.0 * k).round() as u32).max(10), 400);
    // Measured on a scratch canvas, then drawn on one its size.
    let tw = Canvas::new(8, 8, false)?.width(text, font);
    let (pw, ph) = ((tw + 36.0 * k).ceil() as u32, ((44.0 * k).ceil() as u32).max(14));
    let mut c = Canvas::new(pw, ph, false)?;
    c.capsule(0.0, 0.0, pw as f32, ph as f32, pal().hint);
    c.text(18.0 * k, ph as f32 / 2.0, text, font, WHITE);
    let seen = f32::from(level.min(HINT_WHOLE)) / f32::from(HINT_WHOLE);
    let alpha = |p: &[u8]| if p[3] == 0 && (p[0] | p[1] | p[2]) == 0 { 0.0 } else if p[3] == 0 { 255.0 } else { f32::from(p[3]) * 0.85 };
    let px = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], (alpha(p) * seen) as u8]).collect();
    Some((pw, ph, px))
}

#[cfg(test)]
mod tests {
    use super::*;
    use super::super::super::menu::linkomods::{Member, ShopItem, parse_perks};

    const PERKS: &str = "[car]\nbanshee = Banshee | Спортивные\ncomet = Comet | Спортивные\nmanana = Manana (1977) | Классика\n[air]\nbuzzard = Buzzard | Вертолёты\n[place]\nairport = Аэропорт | 1, 2, 3, 0\nbeach = Пляж Оушен | 4, 5, 6, 0\n";

    fn lobby(accounts: &str) -> Lobby {
        let item = |id: &str, price: i64| ShopItem { id: id.into(), title: id.into(), price };
        Lobby {
            state: "connected".into(),
            me: "Linko".into(),
            players: 3,
            members: vec![Member { name: "Ann".into(), state: "playing".into(), ..Member::default() }, Member { name: "Bob".into(), state: "left".into(), ..Member::default() }],
            account: Some(Account {
                server: "LinkoArts Online".into(),
                accounts: accounts.into(),
                signed_in: "Linko".into(),
                mur_tokens: Some(12),
                money: Some(300),
                edit: "paid".into(),
                edit_price: Some(50),
                rules: vec!["Без читов".into()],
                shop: vec![item("character_edit", 50), item(SPAWN_CAR, 5), item(SPAWN_AIR, 10), item(TELEPORT_PLACE, 5), item(TELEPORT_WAYPOINT, 15)],
                ..Account::default()
            }),
            ..Lobby::default()
        }
    }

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

    fn opened() -> State {
        let mut s = state();
        s.menu.look.player = Menu { open: true, perks: parse_perks(PERKS), ..Menu::default() };
        s
    }

    fn tf(key: &str, args: &[&dyn std::fmt::Display]) -> String {
        larp_core::i18n::format(key, args)
    }

    fn waiting(item: &'static str, arg: &str, price: i64, id: u64, since: Instant) -> Option<Dialog> {
        Some(Dialog::Buy(Buy { item, arg: arg.into(), title: arg.into(), detail: String::new(), price, state: BuyState::Waiting { id, since } }))
    }

    #[test]
    fn the_lead_row_says_who_comes_and_why_not() {
        let l = lobby("required");
        let mut a = l.account.clone().unwrap();
        let on_character = Menu { page: Page::Character, ..Menu::default() };
        let find = |a: &Account| rows(&on_character, &l, a).into_iter().find(|r| r.kind == Kind::SwitchLead).unwrap();
        assert!(!rows(&Menu::default(), &l, &a).iter().any(|r| r.kind == Kind::SwitchLead), "on the Character page, not the first");
        // An old Kerosene: dim, says so.
        let r = find(&a);
        assert!(r.dim && r.reason.as_deref() == Some(t("player.lead.old_kerosene")));
        a.lead_can = true;
        a.lead = "jason".into();
        let r = find(&a);
        assert!(!r.dim && r.value == t("player.lead.to_lucia"));
        a.lead = "lucia".into();
        assert_eq!(find(&a).value, t("player.lead.to_jason"));
        a.lead.clear();
        assert_eq!(find(&a).reason.as_deref(), Some(t("player.lead.not_lead")), "a model: neither");
        assert_eq!(lead_refusal("downed"), t("player.lead.downed"));
        assert_eq!(lead_refusal("in_vehicle"), t("player.lead.in_vehicle"));
        assert_eq!(lead_refusal("Сначала выйдите из машины"), tf("player.lead.failed", &[&"Сначала выйдите из машины"]));
    }

    /// «Мои облики»: none on a server that keeps no list; the list with the worn one dim and
    /// whose body each is; the answer said once.
    #[test]
    fn saved_looks_are_listed_and_worn_again() {
        let _g = crate::settings::test_globals();
        let mut a = Account::default();
        assert!(look_rows(&a).is_empty(), "no list kept");
        a.looks_most = Some(5);
        let none = look_rows(&a);
        assert_eq!(none.len(), 1);
        assert!(none[0].dim && none[0].label == t("player.looks.none"));
        assert_eq!(none[0].head.as_deref(), Some(tf("player.looks.head", &[&0, &5]).as_str()));
        a.looks = vec![
            linkomods::Look { id: "3".into(), name: "Character 1".into(), lead: "lucia".into(), worn: true },
            linkomods::Look { id: "4".into(), name: String::new(), lead: "jason".into(), worn: false },
        ];
        let rows = look_rows(&a);
        assert_eq!(rows.len(), 2);
        assert!(rows[0].dim && rows[0].value == t("player.looks.worn") && rows[0].sub == t("player.looks.lucia"));
        assert_eq!(rows[0].head.as_deref(), Some(tf("player.looks.head", &[&2, &5]).as_str()));
        assert!(!rows[1].dim && rows[1].head.is_none());
        assert_eq!(rows[1].label, tf("player.looks.unnamed", &[&2]));
        assert_eq!(rows[1].kind, Kind::WearLook("4".into()));
        assert_eq!(look_refusal("unknown_look"), t("player.looks.gone"));
        assert_eq!(look_refusal("x"), tf("player.looks.failed", &[&"x"]));

        let mut l = lobby("required");
        let mut s = opened();
        let now = Instant::now();
        s.menu.look.player.look_asked = Some(51);
        l.account.as_mut().unwrap().look_answer = "51:going".into();
        poll(&mut s, Some(&l), now);
        assert_eq!(s.menu.look.player.look_asked, Some(51), "still going");
        l.account.as_mut().unwrap().look_answer = "51:ok".into();
        poll(&mut s, Some(&l), now);
        assert_eq!(s.menu.look.player.look_asked, None);
        assert_eq!(s.menu.note.as_deref(), Some(t("player.looks.done")));
        s.menu.look.player.look_asked = Some(52);
        l.command = "52:error:no_modmee".into();
        poll(&mut s, Some(&l), now);
        assert_eq!(s.menu.note.as_deref(), Some(t("player.looks.no_modmee")));
    }

    #[test]
    fn the_lead_answer_is_said_once() {
        let _g = crate::settings::test_globals();
        let mut l = lobby("required");
        let mut s = opened();
        s.menu.look.player.lead_asked = Some(42);
        let now = Instant::now();
        l.account.as_mut().unwrap().lead_answer = "42:going".into();
        poll(&mut s, Some(&l), now);
        assert_eq!(s.menu.look.player.lead_asked, Some(42), "still going");
        l.account.as_mut().unwrap().lead_answer = "42:error:Сначала выйдите из машины".into();
        poll(&mut s, Some(&l), now);
        assert_eq!(s.menu.look.player.lead_asked, None);
        assert_eq!(s.menu.note.as_deref(), Some(tf("player.lead.failed", &[&"Сначала выйдите из машины"]).as_str()));
        // Refused by the mod at once.
        s.menu.look.player.lead_asked = Some(43);
        l.command = "43:error:jailed".into();
        poll(&mut s, Some(&l), now);
        assert_eq!(s.menu.note.as_deref(), Some(t("player.lead.jailed")));
        s.menu.look.player.lead_asked = Some(44);
        l.command.clear();
        l.account.as_mut().unwrap().lead_answer = "44:ok".into();
        poll(&mut s, Some(&l), now);
        assert_eq!((s.menu.look.player.lead_asked, s.menu.note.as_deref()), (None, Some(t("player.lead.done"))));
    }

    #[test]
    fn the_menu_is_for_a_server_that_keeps_accounts() {
        assert!(available(Some(&lobby("required"))));
        assert!(available(Some(&lobby("optional"))));
        assert!(!available(Some(&lobby("off"))), "a host's own server");
        assert!(!available(None), "solo play");
        assert!(!available(Some(&Lobby { state: "connected".into(), ..Lobby::default() })), "a server that greets nobody");
        let mut out = lobby("required");
        out.state = "error".into();
        assert!(!available(Some(&out)));
    }

    #[test]
    fn the_first_page_puts_buying_first_and_prices_on_the_rows() {
        let _g = crate::settings::test_globals();
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let s = opened();
        let main = rows(&s.menu.look.player, &l, &a);
        assert_eq!(
            main.iter().map(|r| r.kind.clone()).collect::<Vec<_>>()[..4],
            [Kind::Go(Page::Transport), Kind::Go(Page::Teleport), Kind::Go(Page::Character), Kind::Go(Page::Balance)]
        );
        assert!(main[0].value.contains('5'), "from 5: {}", main[0].value);
        assert!(main[0].head.is_some() && main[4].head.is_some(), "two groups: buying, the server");
        assert!(main.last().unwrap().rule_above, "leaving apart from the rest");
        assert_eq!(main.last().unwrap().kind, Kind::Leave);
        assert!(!main.iter().any(|r| r.kind == Kind::Admin), "a player is not an admin");
        let admin = Account { role: "admin".into(), ..a.clone() };
        assert!(rows(&s.menu.look.player, &l, &admin).iter().any(|r| r.kind == Kind::Admin));
    }

    #[test]
    fn transport_is_by_kind_and_group_and_the_search_finds_across_groups() {
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let mut s = opened();
        s.menu.look.player.page = Page::Transport;
        let names = |s: &State| rows(&s.menu.look.player, &l, &a).into_iter().map(|r| r.label).collect::<Vec<_>>();
        assert_eq!(names(&s), ["Banshee", "Comet", "Manana (1977)"], "«Все» first");
        act_with(&mut s, RIGHT, &l, &a);
        assert_eq!(names(&s), ["Banshee", "Comet"], "the first group");
        act_with(&mut s, RIGHT, &l, &a);
        assert_eq!(names(&s), ["Manana (1977)"]);
        assert_eq!(chips(&s.menu.look.player, &s.menu.look.player.perks.car), [("Все".to_owned(), 3), ("Спортивные".to_owned(), 2), ("Классика".to_owned(), 1)].map(|(g, n)| (if g == "Все" { t("player.group.all").to_owned() } else { g }, n)));
        assert!(keys_with(&mut s, &[0x09], &l, &a, ascii_typed), "Tab: the air");
        assert_eq!(names(&s), ["Buzzard"]);
        let air = rows(&s.menu.look.player, &l, &a);
        assert_eq!(air[0].price, Some(10));
        assert!(air[0].reason.is_none(), "12 tokens buy a helicopter");
        s.menu.look.player.air = false;
        // Typing searches every group of the kind, «е» as «ё».
        keys_with(&mut s, &[0x4D, 0x41], &l, &a, ascii_typed);
        assert_eq!(s.menu.look.player.search, "ma");
        assert_eq!(names(&s), ["Manana (1977)"]);
        assert_eq!(folded("Вертолёты"), "вертолеты");
        // Esc clears the search first, then goes back.
        act_with(&mut s, BACK, &l, &a);
        assert!(s.menu.look.player.search.is_empty());
        assert_eq!(s.menu.look.player.page, Page::Transport);
        act_with(&mut s, BACK, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::Main);
    }

    #[test]
    fn a_purchase_is_checked_confirmed_waited_for_and_said() {
        let _g = crate::settings::test_globals();
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let mut s = opened();
        s.menu.look.player.page = Page::Teleport;
        // The mark: 15 is more than 12 tokens; with tokens enough and no mark, said so.
        let list = rows(&s.menu.look.player, &l, &a);
        assert_eq!(list[0].kind, Kind::SpawnPoint, "free, first");
        assert_eq!(list[1].kind, Kind::Waypoint);
        assert!(list[1].reason.is_some());
        s.menu.look.player.row = 1;
        act_with(&mut s, CONFIRM, &l, &a);
        assert!(s.menu.look.player.dialog.is_none(), "nothing bought without a mark");
        let rich = Account { mur_tokens: Some(40), ..a.clone() };
        assert_eq!(rows(&s.menu.look.player, &l, &rich)[1].reason.as_deref(), Some(t("player.refused.no_waypoint")));
        // A place: the dialog asks, «Купить» first.
        s.menu.look.player.row = 2;
        act_with(&mut s, CONFIRM, &l, &a);
        let Some(Dialog::Buy(b)) = &s.menu.look.player.dialog else { panic!("asked") };
        assert_eq!((b.item, b.arg.as_str(), b.price), (TELEPORT_PLACE, "airport", 5));
        assert_eq!(dialog_buttons(s.menu.look.player.dialog.as_ref().unwrap()), [DButton::Cancel, DButton::Buy]);
        assert_eq!(s.menu.look.player.focus, 1);
        // Space ticks «не спрашивать»; Esc cancels.
        keys_with(&mut s, &[0x20], &l, &a, ascii_typed);
        assert!(s.menu.look.player.no_ask);
        act_with(&mut s, BACK, &l, &a);
        assert!(s.menu.look.player.dialog.is_none());
        // Waiting: not shut; the server's answer, then «Готово» and the menu shut.
        let now = Instant::now();
        s.menu.look.player.dialog = waiting(TELEPORT_PLACE, "airport", 5, 7, now);
        act_with(&mut s, BACK, &l, &a);
        assert!(s.menu.look.player.dialog.is_some(), "not shut while the server is asked");
        let answered = |answer: &str| Lobby { account: Some(Account { shop_answer: answer.into(), ..a.clone() }), ..l.clone() };
        poll(&mut s, Some(&answered("6:buy:ok")), now);
        assert!(matches!(&s.menu.look.player.dialog, Some(Dialog::Buy(Buy { state: BuyState::Waiting { .. }, .. }))), "an older answer");
        poll(&mut s, Some(&answered("7:buy:ok")), now);
        assert!(matches!(&s.menu.look.player.dialog, Some(Dialog::Buy(Buy { state: BuyState::Done { .. }, .. }))));
        assert_eq!(s.menu.look.player.bought.len(), 1);
        assert!(s.menu.look.hud.toasts_for_test().iter().any(|t| t.contains("Аэропорт") || t.contains("airport")), "a notice once the menu is shut");
        // «Повторить» comes after the mark now.
        let list = rows(&s.menu.look.player, &l, &a);
        assert!(matches!(&list[2].kind, Kind::Perk { arg, .. } if arg == "airport"));
        assert!(!tick(&mut s, now));
        assert!(tick(&mut s, now + DONE_FOR));
        assert!(s.menu.look.player.dialog.is_none());
        // Refused for want of tokens: why, and «Пополнить».
        s.menu.look.player.dialog = waiting(SPAWN_CAR, "banshee", 5, 8, now);
        poll(&mut s, Some(&answered("8:buy:error:insufficient_tokens")), now);
        let d = s.menu.look.player.dialog.clone().unwrap();
        assert_eq!(dialog_buttons(&d), [DButton::Refill, DButton::Understood]);
        let Dialog::Buy(Buy { state: BuyState::Refused { why, .. }, .. }) = d else { panic!() };
        assert_eq!(why, tf("player.refused.short", &[&5, &12]));
        // No answer in ten seconds.
        s.menu.look.player.dialog = waiting(SPAWN_CAR, "banshee", 5, 9, now);
        poll(&mut s, Some(&answered("")), now + ANSWER_WAIT);
        assert!(matches!(&s.menu.look.player.dialog, Some(Dialog::Buy(Buy { state: BuyState::Refused { .. }, .. }))));
        // Refused by the mod at once.
        s.menu.look.player.dialog = waiting(TELEPORT_WAYPOINT, "", 15, 10, now);
        poll(&mut s, Some(&Lobby { command: "10:error:no_waypoint".into(), ..l.clone() }), now);
        let Some(Dialog::Buy(Buy { state: BuyState::Refused { why, .. }, .. })) = &s.menu.look.player.dialog else { panic!() };
        assert_eq!(why, t("player.refused.no_waypoint"));
    }

    #[test]
    fn a_grant_that_failed_is_said_once() {
        let _g = crate::settings::test_globals();
        let mut s = opened();
        let with = |state: &str| Lobby {
            account: Some(Account { grant: "g1".into(), grant_state: state.into(), grant_reason: "no_ground".into(), ..lobby("required").account.unwrap() }),
            ..lobby("required")
        };
        let now = Instant::now();
        poll(&mut s, Some(&with("pending")), now);
        assert!(s.menu.look.hud.toasts_for_test().is_empty());
        poll(&mut s, Some(&with("failed")), now);
        assert!(s.menu.look.hud.toasts_for_test().iter().any(|e| e.contains(t("player.grant.why.no_ground"))));
        assert_eq!(grant_why("no_ground"), t("player.grant.why.no_ground"));
        assert_eq!(refusal("not_in_world", 0, None), t("player.refused.not_in_world"));
    }

    #[test]
    fn digits_open_sections_and_leaving_is_asked_first() {
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let mut s = opened();
        keys_with(&mut s, &[0x32], &l, &a, ascii_typed);
        assert_eq!(s.menu.look.player.page, Page::Teleport);
        act_with(&mut s, BACK, &l, &a);
        // The last row: «Выйти с сервера», asked.
        let n = rows(&s.menu.look.player, &l, &a).len();
        s.menu.look.player.row = n - 1;
        act_with(&mut s, CONFIRM, &l, &a);
        assert_eq!(s.menu.look.player.dialog, Some(Dialog::Leave));
        assert_eq!(s.menu.look.player.focus, 0, "«Нет» first");
        act_with(&mut s, CONFIRM, &l, &a);
        assert!(s.menu.look.player.dialog.is_none());
    }

    #[test]
    fn a_player_is_reported_then_the_menu_goes_back_to_its_first_page() {
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let mut s = opened();
        // The seventh row: «Пожаловаться».
        keys_with(&mut s, &[0x37], &l, &a, ascii_typed);
        assert_eq!(s.menu.look.player.page, Page::ReportWho);
        act_with(&mut s, CONFIRM, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::ReportWhy);
        assert_eq!(s.menu.look.player.who.as_deref(), Some("Ann"));
        act_with(&mut s, BACK, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::ReportWho);
        act_with(&mut s, BACK, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::Main);
        // «Настройки»: F10's menu takes over.
        keys_with(&mut s, &[0x38], &l, &a, ascii_typed);
        assert!(!s.menu.look.player.open);
    }

    #[test]
    fn an_admin_sees_players_and_reports_and_kicking_is_asked_first() {
        let _g = crate::settings::test_globals();
        use super::super::super::menu::linkomods::{Admin, AdminPlayer, AdminReport};
        let mut l = lobby("required");
        l.account.as_mut().unwrap().role = "admin".into();
        l.admin = Some(Admin {
            players_at: Some(1),
            reports_open: 1,
            players: vec![AdminPlayer { uid: "u1".into(), name: "Оля".into(), account: Some(17), ping_ms: Some(42), lobby: "ABC123".into(), playtime_s: 4800, ..AdminPlayer::default() }],
            reports: vec![AdminReport { id: "5".into(), from: "Миша".into(), about: "Оля".into(), about_uid: "u1".into(), text: "оскорбляет".into(), chat: vec![(1, "all".into(), "уходи".into())], ..AdminReport::default() }],
            ..Admin::default()
        });
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let main = rows(&s.menu.look.player, &l, &a);
        let panel = main.iter().position(|r| r.kind == Kind::Go(Page::Admin)).expect("the panel for an admin");
        assert_eq!(main[panel].value, tf("admin.reports.open", &[&1]));
        assert!(!rows(&s.menu.look.player, &lobby("required"), &lobby("required").account.unwrap()).iter().any(|r| r.kind == Kind::Go(Page::Admin)), "not for a player");
        s.menu.look.player.page = Page::Admin;
        act_with(&mut s, CONFIRM, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::AdminPlayers);
        let players = rows(&s.menu.look.player, &l, &a);
        assert!(players[0].sub.contains("ABC123") && players[0].sub.contains(&played(4800)), "{}", players[0].sub);
        act_with(&mut s, CONFIRM, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::AdminPlayer);
        let acts = rows(&s.menu.look.player, &l, &a);
        let kick = acts.iter().position(|r| matches!(&r.kind, Kind::AdminOrder(o, true) if o.cmd == "kick" && o.uid == "u1")).expect("kick");
        s.menu.look.player.row = kick;
        act_with(&mut s, CONFIRM, &l, &a);
        assert!(matches!(&s.menu.look.player.dialog, Some(Dialog::AdminDo(o)) if o.cmd == "kick"), "asked first");
        act_with(&mut s, CONFIRM, &l, &a);
        assert!(s.menu.look.player.dialog.is_none(), "«Нет» first");
        // Back: the list, then the panel; the reports with their chat and «разобрано».
        act_with(&mut s, BACK, &l, &a);
        act_with(&mut s, BACK, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::Admin);
        s.menu.look.player.row = 1;
        act_with(&mut s, CONFIRM, &l, &a);
        act_with(&mut s, CONFIRM, &l, &a);
        assert_eq!(s.menu.look.player.page, Page::AdminReport);
        let report = rows(&s.menu.look.player, &l, &a);
        assert!(report.iter().any(|r| r.label.contains("уходи")), "the last chat lines");
        assert!(report.iter().any(|r| matches!(&r.kind, Kind::AdminOrder(o, false) if o.cmd == "resolve" && o.uid == "5")));
        assert_eq!(played(4800), tf("admin.played.hours", &[&1, &20]));
    }

    #[test]
    fn the_balance_says_the_money_on_the_account_and_in_the_game() {
        assert_eq!(money_line(None, Some(5)), None, "no account: nothing");
        let both = money_line(Some(120_000), Some(20_000)).unwrap();
        assert_eq!(both, larp_core::i18n::format("player.money.split", &[&"120\u{a0}000", &"20\u{a0}000"]));
        assert!(both.contains("120\u{a0}000") && both.contains("20\u{a0}000"), "{both}");
        let alone = money_line(Some(300), None).unwrap();
        assert_eq!(alone, larp_core::i18n::format("player.money.account", &[&"300"]));
        assert!(alone.contains("300") && alone != both, "{alone}");
    }

    #[test]
    fn money_is_bought_with_tokens_from_what_the_shop_sells() {
        let _g = crate::settings::test_globals();
        let mut l = lobby("required");
        let mut s = opened();
        s.menu.look.player.page = Page::Balance;
        let a = l.account.clone().unwrap();
        assert!(!rows(&s.menu.look.player, &l, &a).iter().any(|r| matches!(&r.kind, Kind::Perk { item, .. } if item.starts_with("money"))), "not in the catalog: not shown");
        l.account.as_mut().unwrap().shop.push(ShopItem { id: "money_m".into(), title: "$".into(), price: 50 });
        l.account.as_mut().unwrap().mur_tokens = Some(80);
        let a = l.account.clone().unwrap();
        let list = rows(&s.menu.look.player, &l, &a);
        let at = list.iter().position(|r| matches!(&r.kind, Kind::Perk { item: "money_m", .. })).expect("money_m");
        assert_eq!(list[at].label, format!("$ {}", grouped(60_000)));
        assert_eq!(list[at].price, Some(50));
        assert_eq!(list[at].sub, t("player.money.best"));
        assert!(list[at].head.is_some(), "under «Купить $»");
        s.menu.look.player.row = at;
        act_with(&mut s, CONFIRM, &l, &a);
        assert!(matches!(&s.menu.look.player.dialog, Some(Dialog::Buy(b)) if b.item == "money_m" && b.arg.is_empty() && b.price == 50));
        assert_eq!(grouped(130_000), "130\u{a0}000");
        assert_eq!(grouped(-5_000), "−5\u{a0}000");
    }

    #[test]
    fn initials_of_a_name() {
        assert_eq!(initials("Linko"), "LI");
        assert_eq!(initials("Кира Смирнова"), "КС");
        assert_eq!(initials("big_bob"), "BB");
        assert_eq!(initials(""), "?");
    }

    fn picture(s: &State, l: &Lobby, a: &Account) -> PView {
        PView { text: 1.0, ..view(s, l, a) }
    }

    #[test]
    fn the_menu_and_the_hint_paint() {
        let _g = crate::settings::test_globals();
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let v = picture(&s, &l, &a);
        let (((w, h, px), hits), _) = paint_with_hits(&v, 1920, 1080).expect("painted");
        assert_eq!(px.len(), (w * h) as usize);
        assert_eq!(hits.iter().filter(|(_, h)| matches!(h, Spot::Row(_))).count(), v.rows.len(), "every row can be clicked");
        assert_eq!(px[(500 * w + 1800) as usize][3], 0, "the game shows beside the panel");
        assert!(px[(500 * w + 100) as usize][3] > 200, "the panel is solid");
        // A long list scrolls so the row picked is shown.
        s.menu.look.player.perks.car = (0..40).map(|i| Perk { id: format!("car{i}"), title: format!("Car {i}"), category: "A".into() }).collect();
        s.menu.look.player.page = Page::Transport;
        s.menu.look.player.row = 35;
        let v = picture(&s, &l, &a);
        let ((_, hits), top) = paint_with_hits(&v, 1920, 1080).unwrap();
        assert!(top > 0);
        assert!(hits.iter().any(|(_, h)| *h == Spot::Row(35)));
        // Every dialog paints with its buttons.
        for d in [waiting(SPAWN_CAR, "banshee", 5, 1, Instant::now()).unwrap(), Dialog::Leave, Dialog::Admin] {
            let v = PView { dialog: Some(d.clone()), ..picture(&s, &l, &a) };
            let ((_, hits), _) = paint_with_hits(&v, 1920, 1080).unwrap();
            assert_eq!(hits.iter().filter(|(_, h)| matches!(h, Spot::Button(_))).count(), dialog_buttons(&d).len());
        }
        let (hw, hh, hpx) = paint_hint("Home — меню", HINT_WHOLE, 1080).expect("hint");
        assert_eq!(hpx.len(), (hw * hh) as usize);
    }

    fn rp_lobby() -> Lobby {
        let mut l = lobby("required");
        l.rp = Some(Rp {
            first_name: "Иван".into(),
            last_name: "Петров".into(),
            born: "1990-05-12".into(),
            sex: "m".into(),
            passport: "123456".into(),
            cash: Some(1200),
            bank: Some(45_000),
            transfer_left: Some(20_000),
            log: vec![
                linkomods::RpLog { at: 0, acct: "cash".into(), delta: 1000, after: Some(1000), reason: "start".into(), other: String::new(), other_name: String::new() },
                linkomods::RpLog { at: 0, acct: "bank".into(), delta: -500, after: Some(45_000), reason: "transfer".into(), other: "654321".into(), other_name: "Ольга Белова".into() },
            ],
            near: vec![
                linkomods::RpNear { uid: "5".into(), name: "Анна Смирнова".into(), dist: Some(2.1), down: Some(false) },
                linkomods::RpNear { uid: "7".into(), name: "Пётр Иванов".into(), dist: Some(1.4), down: Some(true) },
            ],
            ..Rp::default()
        });
        l
    }

    #[test]
    fn an_rp_server_has_money_and_documents_first_and_the_characters_name_on_top() {
        let _g = crate::settings::test_globals();
        let l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = rows(&s.menu.look.player, &l, &a);
        assert_eq!(list[0].kind, Kind::Go(Page::Money));
        assert_eq!(list[0].value, format!("$ {}", grouped(1200)));
        assert_eq!(list[1].kind, Kind::Go(Page::Documents));
        assert_eq!(view(&s, &l, &a).name, "Иван Петров");
        // Not on any other server, nor before the character is made.
        assert_ne!(rows(&s.menu.look.player, &lobby("required"), &a)[0].kind, Kind::Go(Page::Money));
        let mut fresh = rp_lobby();
        fresh.rp.as_mut().unwrap().need_char = true;
        assert_ne!(rows(&s.menu.look.player, &fresh, &a)[0].kind, Kind::Go(Page::Money));
        // «Деньги»: the two ways to send, then the log, the newest first, out in red.
        go(&mut s.menu.look.player, Page::Money);
        let list = rows(&s.menu.look.player, &l, &a);
        assert_eq!((list[0].kind.clone(), list[1].kind.clone()), (Kind::Go(Page::GiveWho), Kind::Transfer));
        assert_eq!(list[4].label, tf("rp.log.transfer_out", &[&"Ольга Белова (654\u{a0}321)"]));
        assert_eq!((list[4].value.as_str(), list[4].value_tone), ("− $ 500", Some(BAD)));
        assert_eq!(list[5].label, t("rp.log.start"));
        assert_eq!((list[2].kind.clone(), list[3].kind.clone()), (Kind::Deposit, Kind::Withdraw));
        // «Помочь лежащему»: only the one lying down.
        go(&mut s.menu.look.player, Page::ReviveWho);
        let list = rows(&s.menu.look.player, &l, &a);
        assert_eq!(list[0].kind, Kind::Revive("7".into(), "Пётр Иванов".into()));
        assert!(!list.iter().any(|r| r.label == "Анна Смирнова"));
        // «Документы»: the passport.
        go(&mut s.menu.look.player, Page::Documents);
        let list = rows(&s.menu.look.player, &l, &a);
        assert_eq!(list[0].label, t("rp.created.text"));
        assert_eq!(list[1].kind, Kind::Go(Page::ShowWho));
        assert_eq!(list[2].label, t("rp.documents.licenses"), "a server without licences: none");
        assert!(!list.iter().any(|r| r.head.as_deref() == Some(t("rp.fines.head"))), "nor fines");
        assert_eq!(view(&s, &l, &a).money, Some(1200), "the «$» is the cash in hand");
        let v = picture(&s, &l, &a);
        assert!(paint_with_hits(&v, 1920, 1080).is_some());
    }

    /// server-core's jobs and papers (15 Dec 2026): «Работа» only where the server offers jobs; a
    /// shift's rows and its end; licences held or bought (twice to pay), fines paid; the passport
    /// shown to one near; another's passport said once.
    #[test]
    fn rp_jobs_papers_and_a_shown_passport() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let main = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        assert!(!main(&s, &l).iter().any(|r| r.kind == Kind::Go(Page::Job)), "no jobs offered: no row");
        {
            let rp = l.rp.as_mut().unwrap();
            rp.job_kinds = vec![linkomods::RpJobKind { id: "courier".into(), title: "Курьер".into() }];
            rp.license_kinds = vec![
                linkomods::RpLicense { kind: "car".into(), title: String::new(), price: Some(400) },
                linkomods::RpLicense { kind: "air".into(), title: "Пилот".into(), price: Some(4000) },
            ];
            rp.licenses = vec!["car".into()];
            rp.fines_due = Some(250);
            rp.fines = vec![linkomods::RpFine { id: "9".into(), amount: 250, reason: "Парковка".into(), by: "adm".into(), at: 1, due_s: Some(-5) }];
        }
        assert!(main(&s, &l).iter().any(|r| r.kind == Kind::Go(Page::Job)));
        // Off a shift: the jobs to start.
        go(&mut s.menu.look.player, Page::Job);
        let list = main(&s, &l);
        assert_eq!(list[0].label, "Курьер");
        assert!(matches!(&list[0].kind, Kind::RpAct { cmd: "rp_job_start", keys, cost: false, .. } if keys == &vec![("job", "courier".to_owned())]));
        // On a shift: where, what, the hour's room, the end.
        {
            let j = &mut l.rp.as_mut().unwrap().job;
            *j = linkomods::RpJob { id: "courier".into(), title: "Курьер".into(), active: true, point: "Причал".into(), pay: Some(170), earned: Some(340), deliveries: Some(2), hour_left: Some(4660), ..Default::default() };
        }
        let list = main(&s, &l);
        // First what to do now: with no step from the mod, to the mark and E in the circle.
        assert_eq!(list[0].label, tf("rp.job.hint.any", &[&"E"]));
        assert_eq!((list[1].label.as_str(), list[1].value.as_str()), (t("rp.job.point"), "Причал"));
        for (step, hint, want) in [
            ("go", "", tf("rp.job.hint.go_to", &[&"Причал"])),
            ("hold", "", tf("rp.job.hint.hold", &[&"E"])),
            ("back", "", t("rp.job.hint.back").to_owned()),
            ("hold", "Зажмите E у двери", "Зажмите E у двери".to_owned()),
        ] {
            let j = &mut l.rp.as_mut().unwrap().job;
            (j.step, j.hint, j.dist_m) = (step.into(), hint.into(), Some(40));
            let list = main(&s, &l);
            assert_eq!((list[0].label.as_str(), list[0].value.as_str()), (want.as_str(), tf("rp.give.dist", &[&40]).as_str()), "{step}");
        }
        assert!(list.iter().any(|r| r.value == tf("rp.job.earned_value", &[&grouped(340), &2])));
        assert!(matches!(list.last().unwrap().kind, Kind::RpAct { cmd: "rp_job_stop", .. }));
        // «Документы»: the car licence held, the pilot's for $4 000, the overdue fine to pay.
        go(&mut s.menu.look.player, Page::Documents);
        let list = main(&s, &l);
        let car = list.iter().find(|r| r.label == t("rp.license.car")).unwrap();
        assert!(car.dim && car.value == t("rp.license.have"));
        let air = list.iter().find(|r| r.label == "Пилот").unwrap();
        assert_eq!((air.price, air.value.as_str()), (None, format!("$ {}", grouped(4000)).as_str()), "in $, no token chip");
        let fine = list.iter().find(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_fine_pay", .. })).unwrap();
        assert_eq!(fine.head.as_deref(), Some(tf("rp.fines.head_due", &[&grouped(250)]).as_str()));
        assert_eq!(fine.sub, tf("rp.fines.overdue", &[&"Парковка"]));
        // A row that costs money: the first press only asks to press again.
        let at = list.iter().position(|r| r.label == "Пилот").unwrap();
        s.menu.look.player.row = at;
        s.menu.look.player.rp_confirm = None;
        act_with(&mut s, CONFIRM, &l, &a);
        assert_eq!(s.menu.note.as_deref(), Some(t("rp.confirm")));
        assert!(matches!(s.menu.look.player.rp_confirm, Some((Kind::RpAct { cmd: "rp_license_buy", .. }, _))));
        // Whom to show the passport: the near, farther than 5 m dim.
        go(&mut s.menu.look.player, Page::ShowWho);
        let list = main(&s, &l);
        assert!(list.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_show_passport", .. })) || list[0].dim);
        // The server's answer to an order: said once.
        s.menu.look.player.rp_asked = Some((61, "rp_license_buy", "куплено".into(), Instant::now()));
        l.rp.as_mut().unwrap().answer = "61:rp_license_buy:ok".into();
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!(s.menu.look.player.rp_asked, None);
        assert_eq!(s.menu.note.as_deref(), Some("куплено"));
        // Another's passport: the one in the status at the start is not said, a new one is.
        let shown = |seq| linkomods::RpShown { seq, from: "5".into(), name: "Анна Смирнова".into(), passport: "123456".into(), born: "2000-01-02".into(), age: Some(26), sex: "f".into() };
        s.menu.look.player.shown_seq = None;
        l.rp.as_mut().unwrap().shown = Some(shown(3));
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!(s.menu.look.player.shown_seq, Some(3));
        l.rp.as_mut().unwrap().shown = Some(shown(4));
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!(s.menu.look.player.shown_seq, Some(4));
    }

    /// server-core's taxi, factions, homes and phone (15 Dec 2026): each row only where the
    /// server has it; the passenger's call and the driver's duty and calls; a leader's members;
    /// the homes and their days; the phone's calls, contacts and SMS; what is typed sent right.
    #[test]
    fn rp_taxi_faction_homes_and_phone() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let pages = |s: &State, l: &Lobby| list(s, l).iter().filter_map(|r| if let Kind::Go(p) = r.kind { Some(p) } else { None }).collect::<Vec<_>>();
        for p in [Page::Taxi, Page::Faction, Page::Homes, Page::Phone] {
            assert!(!pages(&s, &l).contains(&p), "{p:?} hidden on a server without it");
        }
        {
            let rp = l.rp.as_mut().unwrap();
            rp.taxi.offered = true;
            rp.faction = linkomods::RpFaction { id: "police".into(), title: "Полиция".into(), rank: 4, rank_title: "Лейтенант".into(), on_duty: false, cuffed: false };
            rp.members = vec![
                linkomods::RpMember { uid: "5".into(), name: "Ия".into(), passport: "222222".into(), rank: 2, on_duty: true },
                linkomods::RpMember { uid: "6".into(), name: "Шеф".into(), passport: "111111".into(), rank: 5, on_duty: false },
            ];
            rp.homes = vec![linkomods::RpHome { id: "m2".into(), name: "Мотель".into(), price_day: 150 }];
            rp.home.days_max = Some(7);
            rp.phone = true;
            rp.contacts = vec![linkomods::RpContact { passport: "333333".into(), name: "Олег".into(), note: String::new() }];
            rp.sms = vec![linkomods::RpSms { from: "333333".into(), name: "Олег".into(), text: "Привет".into(), at: 1 }];
        }
        for p in [Page::Taxi, Page::Faction, Page::Homes, Page::Phone] {
            assert!(pages(&s, &l).contains(&p), "{p:?} shown");
        }
        // Taxi: a passenger calls; the driver's duty row toggles.
        go(&mut s.menu.look.player, Page::Taxi);
        let rows_now = list(&s, &l);
        assert!(matches!(rows_now[0].kind, Kind::RpAct { cmd: "rp_taxi_call", .. }));
        let duty = rows_now.iter().find(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_taxi_duty", .. })).unwrap();
        assert_eq!(duty.toggle, Some(false));
        assert!(matches!(&duty.kind, Kind::RpAct { keys, .. } if keys == &vec![("on", "1".to_owned())]));
        // On duty: the open calls to accept.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.taxi.duty = true;
            rp.taxi_calls = vec![linkomods::RpTaxiCall { id: "8".into(), name: "Пётр".into(), dist_m: Some(420), age_s: Some(3), ..Default::default() }];
        }
        assert!(list(&s, &l).iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_taxi_accept", keys, .. } if keys == &vec![("id", "8".to_owned())])));
        // Driving a passenger: only its end.
        {
            let x = &mut l.rp.as_mut().unwrap().taxi;
            x.state = "riding".into();
            x.role = "driver".into();
            x.other = "Пётр".into();
        }
        let now = list(&s, &l);
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_taxi_end", .. })));
        assert!(!now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_taxi_accept", .. })));
        // Faction: duty, invite (rank 4), a lower member's page; the chief's not.
        go(&mut s.menu.look.player, Page::Faction);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_duty", .. })));
        assert!(now.iter().any(|r| r.kind == Kind::Go(Page::InviteWho)));
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::Member(m) if m.name == "Ия")));
        assert!(now.iter().any(|r| r.label == "Шеф" && r.kind == Kind::Info));
        s.menu.look.player.member = Some(l.rp.as_ref().unwrap().members[0].clone());
        go(&mut s.menu.look.player, Page::Member);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_faction_rank", keys, .. } if keys == &vec![("passport", "222222".to_owned()), ("rank", "3".to_owned())])));
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_faction_kick", cost: true, .. })));
        // Homes: the list, then the days (up to days_max) with their totals.
        go(&mut s.menu.look.player, Page::Homes);
        let now = list(&s, &l);
        assert!(matches!(&now[0].kind, Kind::HomePick(h) if h.id == "m2"));
        s.menu.look.player.home_pick = Some(l.rp.as_ref().unwrap().homes[0].clone());
        go(&mut s.menu.look.player, Page::HomeDays);
        let days: Vec<(Option<i64>, String)> = list(&s, &l).iter().skip(1).map(|r| (r.price, r.value.clone())).collect();
        let dollars = |n: i64| (None, format!("$ {}", grouped(n)));
        assert_eq!(days, vec![dollars(150), dollars(450), dollars(1050)], "1, 3, 7 days in $, no token chip; not 14 past days_max");
        // Phone: the calls, the contact, the SMS to answer.
        go(&mut s.menu.look.player, Page::Phone);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| r.kind == Kind::WriteTo(Write::Call { service: "ems" })));
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::ContactPick(c) if c.passport == "333333")));
        assert!(now.iter().any(|r| r.kind == Kind::WriteTo(Write::Sms { to: "333333".into(), name: "Олег".into() }) && r.sub == "Привет"));
        // What is typed.
        assert_eq!(write_order(&Write::Call { service: "police" }, "  "), Err(t("rp.write.empty").to_owned()));
        let (cmd, keys, _) = write_order(&Write::Sms { to: "333333".into(), name: "Олег".into() }, "привет, где ты").unwrap();
        assert_eq!((cmd, keys), ("rp_sms", vec![("to", "333333".to_owned()), ("text", "Привет, где ты".to_owned())]));
        let (cmd, keys, _) = write_order(&Write::Contact, "123456 олег сосед").unwrap();
        assert_eq!((cmd, keys), ("rp_contact_add", vec![("passport", "123456".to_owned()), ("note", "олег сосед".to_owned())]));
        assert_eq!(write_order(&Write::Contact, "12345 олег"), Err(t("rp.write.bad_number").to_owned()));
        // Typing on the page goes into its line; Backspace on an empty line goes back.
        s.menu.look.player.write = Some(Write::Call { service: "ems" });
        go(&mut s.menu.look.player, Page::Write);
        keys_with(&mut s, b"HI", &l, &a, ascii_typed);
        assert_eq!(s.menu.look.player.search, "hi");
        keys_with(&mut s, &[0x08, 0x08, 0x08], &l, &a, ascii_typed);
        assert_eq!(s.menu.look.player.page, Page::Phone);
        // Every new page paints (the typing line too).
        s.menu.look.player.contact = Some(l.rp.as_ref().unwrap().contacts[0].clone());
        for page in [Page::Taxi, Page::Faction, Page::Member, Page::InviteWho, Page::Homes, Page::HomeDays, Page::Phone, Page::Contact, Page::Write] {
            go(&mut s.menu.look.player, page);
            s.menu.look.player.search = if page == Page::Write { "a".repeat(120) } else { String::new() };
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{page:?}");
        }
    }

    #[test]
    fn rp_lists_loading_and_the_mark_said_at_once() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        {
            let rp = l.rp.as_mut().unwrap();
            (rp.property, rp.garage) = (true, true);
        }
        let first = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a).into_iter().next().unwrap();
        // The lists come only when asked for (the mod forgets them when it greets the server
        // again): asked a moment ago and not here yet, an empty list is loading, not «nothing».
        for (page, none) in [(Page::Property, "rp.property.none"), (Page::Garage, "rp.garage.none"), (Page::CarShop, "rp.car.none")] {
            go(&mut s.menu.look.player, page);
            s.menu.look.player.list_asked = Some(Instant::now());
            let r = first(&s, &l);
            assert_eq!((r.label.as_str(), r.dim, r.kind.clone()), (t("rp.list.loading"), true, Kind::Info), "{page:?}");
            s.menu.look.player.list_asked = Instant::now().checked_sub(LIST_WAIT + Duration::from_secs(1));
            assert_eq!(first(&s, &l).label, t(none), "{page:?}: no answer for long, the server has none");
            s.menu.look.player.list_asked = None;
            assert_eq!(first(&s, &l).label, t(none), "{page:?}: never asked");
        }
        // Asked, and here: the list.
        go(&mut s.menu.look.player, Page::Property);
        s.menu.look.player.list_asked = Some(Instant::now());
        l.rp.as_mut().unwrap().properties = vec![linkomods::RpProperty { id: "h1".into(), name: "Дом".into(), kind: "house".into(), price: 1, ..Default::default() }];
        assert!(matches!(first(&s, &l).kind, Kind::PropertyPick(p) if p.id == "h1"));
        // «Показать на карте»: the mod's own, said at once; nothing waits for the server.
        let said = rp_sent(&mut s.menu.look.player, 71, "rp_mark", "Метка на карте: Дом.".into());
        assert_eq!(said, "Метка на карте: Дом.");
        assert_eq!(s.menu.look.player.rp_asked, None);
        assert!(matches!(s.menu.look.player.mark_asked, Some((71, _))));
        // The mod's ok: nothing more said.
        s.menu.note = Some(said);
        l.rp.as_mut().unwrap().answer = "71:rp_mark:ok".into();
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!((s.menu.look.player.mark_asked, s.menu.note.as_deref()), (None, Some("Метка на карте: Дом.")));
        // Its refusal: said.
        let _ = rp_sent(&mut s.menu.look.player, 72, "rp_mark", "Метка на карте: Дом.".into());
        l.rp.as_mut().unwrap().answer = "72:rp_mark:error:no_place".into();
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!(s.menu.look.player.mark_asked, None);
        assert_eq!(s.menu.note, Some(super::super::rp::refusal("no_place")));
        // A server's order still waits for the server.
        assert_eq!(rp_sent(&mut s.menu.look.player, 73, "rp_property_buy", "куплено".into()), t("rp.going"));
        assert!(matches!(s.menu.look.player.rp_asked, Some((73, "rp_property_buy", _, _))));
    }

    /// Civil jobs (rp-civil-jobs, 15 Dec 2026): the 13 jobs with their levels; a shift's order,
    /// batch, route, level and vehicle; the experience; the orders to take; the mechanic called and
    /// a mechanic's calls; the taxi's tariffs and the city's rides; rating with a tip; each hidden
    /// until the mod writes it.
    #[test]
    fn rp_civil_jobs_progress_orders_mechanic_tariffs_and_rating() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let pages = |s: &State, l: &Lobby| list(s, l).iter().filter_map(|r| if let Kind::Go(p) = r.kind { Some(p) } else { None }).collect::<Vec<_>>();
        let kind = |id: &str, title: &str| linkomods::RpJobKind { id: id.into(), title: title.into() };
        {
            let rp = l.rp.as_mut().unwrap();
            rp.job_kinds = vec![kind("courier", "Курьер"), kind("bus", "Водитель автобуса"), kind("pilot", "Пилот")];
            rp.taxi.offered = true;
        }
        // An old server's jobs: no mechanic, no tariffs, no experience.
        assert!(!pages(&s, &l).contains(&Page::Mechanic));
        go(&mut s.menu.look.player, Page::Job);
        assert!(!pages(&s, &l).contains(&Page::Progress), "no [rp_work]: no experience row");
        go(&mut s.menu.look.player, Page::Taxi);
        assert!(matches!(&list(&s, &l)[0].kind, Kind::RpAct { cmd: "rp_taxi_call", keys, .. } if keys.is_empty()));
        // The server's 13 jobs (the mechanic and the taxi among them) and the experience at each.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.job_kinds.extend([kind("mechanic", "Механик"), kind("taxi", "Таксист")]);
            rp.work = vec![
                linkomods::RpWork {
                    job: "bus".into(),
                    title: "Водитель автобуса".into(),
                    level: 2,
                    xp: 310,
                    next_xp: Some(500),
                    bonus_pct: 10,
                    orders: 31,
                    rating: Some(4.6),
                    rating_n: 5,
                    hour_max: Some(9900),
                    licence: "car".into(),
                    has_licence: Some(true),
                    vehicle: "Bus".into(),
                    next_vehicle: "Airbus".into(),
                    next_vehicle_level: Some(3),
                    kinds: vec![
                        linkomods::RpWorkKind { id: "passengers".into(), title: "Пассажиры".into(), level: 1, open: true },
                        linkomods::RpWorkKind { id: "express".into(), title: "Экспресс".into(), level: 3, open: false },
                    ],
                    ..Default::default()
                },
                linkomods::RpWork { job: "pilot".into(), level: 1, xp: 0, next_xp: Some(250), licence: "air".into(), has_licence: Some(false), ..Default::default() },
            ];
        }
        go(&mut s.menu.look.player, Page::Main);
        assert!(pages(&s, &l).contains(&Page::Mechanic), "the server has the mechanic");
        go(&mut s.menu.look.player, Page::Job);
        let now = list(&s, &l);
        let bus = now.iter().find(|r| r.label == "Водитель автобуса").unwrap();
        assert_eq!(bus.sub, format!("{} · {} · ★ 4.6", tf("rp.work.level", &[&2]), tf("rp.work.bonus", &[&10])));
        let pilot = now.iter().find(|r| r.label == "Пилот").unwrap();
        assert_eq!(pilot.reason.as_deref(), Some(tf("rp.work.need", &[&t("rp.license.air")]).as_str()), "the licence it needs");
        assert!(!now.iter().any(|r| r.label == t("rp.taxi.driver")), "the taxi is one of the jobs: no second row");
        assert!(now.iter().any(|r| r.kind == Kind::Go(Page::Progress)));
        // «Опыт и уровни»: the level with its bar, the kinds open and shut, the vehicles, the licence.
        go(&mut s.menu.look.player, Page::Progress);
        let now = list(&s, &l);
        assert_eq!((now[0].head.as_deref(), now[0].label.as_str()), (Some("Водитель автобуса"), tf("rp.work.level", &[&2]).as_str()));
        assert_eq!(now[0].value, tf("rp.work.xp", &[&310, &500]));
        assert!((now[0].bar.unwrap() - 0.24).abs() < 1e-3, "310 of 250…500: {:?}", now[0].bar);
        assert!(now.iter().any(|r| r.label == tf("rp.work.kinds", &[&"Пассажиры"]) && r.sub == tf("rp.work.kind_from", &[&"Экспресс", &3])));
        assert!(now.iter().any(|r| r.value == "Bus" && r.sub == tf("rp.work.next_vehicle_at", &[&3, &"Airbus"])));
        let need = now.iter().find(|r| r.label == tf("rp.work.licence", &[&t("rp.license.air")])).unwrap();
        assert_eq!((need.value.as_str(), need.value_tone), (t("rp.work.licence_need"), Some(BAD)));
        assert_eq!(xp_share(1, 0, Some(250)), Some(0.0));
        assert_eq!(xp_share(5, 1300, None), None);
        // On a bus shift: the order, the route and its stop, the level, the orders, the vehicle.
        {
            let j = &mut l.rp.as_mut().unwrap().job;
            *j = linkomods::RpJob {
                id: "bus".into(),
                title: "Водитель автобуса".into(),
                active: true,
                point: "Остановка".into(),
                step: "stop".into(),
                level: Some(2),
                xp: Some(310),
                next_xp: Some(500),
                bonus_pct: Some(10),
                order: "passengers".into(),
                order_title: "Пассажиры".into(),
                fragile: true,
                crashes: Some(1),
                urgent_left_s: Some(95),
                limit_kmh: Some(60),
                batch: Some(6),
                carried: Some(3),
                pending: Some(270),
                route_title: "№ 1".into(),
                route_stop: Some(2),
                route_stops: Some(9),
                vehicle: "bus2".into(),
                vehicle_name: "Городской автобус".into(),
                ..Default::default()
            };
        }
        go(&mut s.menu.look.player, Page::Job);
        let now = list(&s, &l);
        assert_eq!(now[0].label, t("rp.job.hint.stop"), "a stop counted by itself");
        let order = now.iter().find(|r| r.label == tf("rp.job.order", &[&"Пассажиры"])).unwrap();
        assert_eq!(order.sub, format!("{} · {}", tf("rp.job.fragile_crashes", &[&1]), tf("rp.job.limit", &[&60])));
        assert_eq!(order.value, tf("rp.job.urgent_left", &[&left_text(95)]));
        assert!(now.iter().any(|r| r.value == tf("rp.job.of", &[&3, &6])));
        assert!(now.iter().any(|r| r.label == tf("rp.job.route", &[&"№ 1"]) && r.value == tf("rp.job.stop_of", &[&2, &9])));
        assert!(now.iter().any(|r| r.kind == Kind::Go(Page::Progress) && r.bar.is_some()));
        assert!(now.iter().any(|r| r.kind == Kind::Go(Page::Orders)));
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_job_vehicle", cost: true, .. }) && r.value == "Городской автобус"));
        assert!(matches!(now.last().unwrap().kind, Kind::RpAct { cmd: "rp_job_stop", .. }));
        // «Заказы»: the kinds (the one under way, one open, one shut by the rating), contracts,
        // routes; the list again.
        go(&mut s.menu.look.player, Page::Orders);
        assert_eq!(list(&s, &l)[0].label, t("rp.orders.none"));
        {
            let rp = l.rp.as_mut().unwrap();
            let order = |kind: &str, level, open, rating| linkomods::RpJobOrder { kind: kind.into(), title: kind.into(), level, open, rating, ..Default::default() };
            rp.job_orders = vec![order("passengers", 1, true, None), order("night", 1, true, None), order("vip", 2, false, Some(4.8))];
            rp.job_contracts = vec![linkomods::RpJobContract { id: "c7".into(), title: "Топливо".into(), from_name: "Порт".into(), to: "Ферма".into(), pay: Some(2400), left_s: Some(600), open: true, ..Default::default() }];
            rp.job_routes = vec![linkomods::RpJobRoute { id: "city".into(), title: "№ 1".into(), level: 1, stops: Some(9), open: true }, linkomods::RpJobRoute { id: "far".into(), title: "№ 7".into(), level: 3, stops: Some(14), open: false }];
        }
        let now = list(&s, &l);
        assert_eq!((now[0].value.as_str(), now[0].kind.clone()), (t("rp.orders.current"), Kind::Info));
        assert!(matches!(&now[1].kind, Kind::RpAct { cmd: "rp_job_take", keys, .. } if keys == &vec![("kind", "night".to_owned())]));
        assert_eq!((now[2].value.as_str(), now[2].dim), (tf("rp.orders.from_rating", &[&"4.8"]).as_str(), true));
        let c = now.iter().find(|r| r.label == "Топливо").unwrap();
        assert!(matches!(&c.kind, Kind::RpAct { cmd: "rp_job_take", keys, .. } if keys == &vec![("contract", "c7".to_owned())]));
        assert_eq!(c.value, format!("$ {}", grouped(2400)));
        assert!(now.iter().any(|r| r.label == "№ 7" && r.value == tf("rp.orders.from_level", &[&3])));
        assert!(now.iter().any(|r| r.label == "№ 1" && r.value == t("rp.orders.current")));
        assert!(now.iter().any(|r| r.kind == Kind::Ask("rp_job_orders")));
        // A mechanic on shift: the open calls to accept, then the one taken and giving it up.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.job = linkomods::RpJob { id: "mechanic".into(), active: true, level: Some(1), ..Default::default() };
            rp.mech_calls = vec![
                linkomods::RpMechCall { id: "4".into(), kind: "tow".into(), title: "Эвакуация".into(), name: "Анна".into(), dist_m: Some(310), fee: Some(250), vehicle: "Седан".into(), ..Default::default() },
                linkomods::RpMechCall { id: "5".into(), kind: "repair".into(), npc: true, ..Default::default() },
            ];
        }
        go(&mut s.menu.look.player, Page::Job);
        assert!(list(&s, &l).iter().any(|r| r.kind == Kind::Go(Page::Mechanic) && r.value == tf("rp.mech.calls_count", &[&2])));
        go(&mut s.menu.look.player, Page::Main);
        assert!(list(&s, &l).iter().any(|r| r.kind == Kind::Go(Page::Mechanic) && r.value == tf("rp.mech.calls_count", &[&2])), "on the first page too");
        go(&mut s.menu.look.player, Page::Mechanic);
        let now = list(&s, &l);
        assert!(matches!(&now[0].kind, Kind::RpAct { cmd: "rp_mech_accept", keys, .. } if keys == &vec![("id", "4".to_owned())]));
        assert_eq!(now[0].sub, format!("Эвакуация · Седан · $ {}", grouped(250)));
        assert_eq!((now[1].label.as_str(), now[1].sub.as_str()), (t("rp.mech.city"), format!("{} · {}", t("rp.mech.repair"), t("rp.mech.city")).as_str()));
        l.rp.as_mut().unwrap().mech = Some(linkomods::RpMech { state: "accepted".into(), id: "4".into(), kind: "tow".into(), role: "mechanic".into(), client: "Анна".into(), ..Default::default() });
        let now = list(&s, &l);
        assert_eq!((now[0].label.as_str(), now[0].value.as_str()), (t("rp.mech.tow"), "Анна"));
        assert!(matches!(now.last().unwrap().kind, Kind::RpAct { cmd: "rp_mech_cancel", .. }));
        // A client: a repair, or one's car out towed; the call under way; then rated with a tip.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.job = linkomods::RpJob::default();
            rp.mech = None;
            rp.vehicles = vec![linkomods::RpVehicle { id: "7".into(), name: "Седан".into(), state: "out".into(), ..Default::default() }];
        }
        let now = list(&s, &l);
        assert!(matches!(&now[0].kind, Kind::WriteTo(Write::Mech { kind: "repair", .. })));
        assert!(matches!(&now[1].kind, Kind::WriteTo(Write::Mech { kind: "tow", vehicle, .. }) if vehicle == "7"));
        let w = Write::Mech { kind: "tow", vehicle: "7".into(), title: "Седан".into() };
        assert_eq!(write_order(&w, ""), Ok(("rp_mech_call", vec![("kind", "tow".to_owned()), ("vehicle", "7".to_owned())], t("rp.mech.called").to_owned())), "no words needed");
        assert_eq!(write_order(&w, "заглохла").unwrap().1[2], ("text", "Заглохла".to_owned()));
        assert_eq!(w.home(), Page::Mechanic);
        l.rp.as_mut().unwrap().mech = Some(linkomods::RpMech { state: "waiting".into(), id: "9".into(), kind: "repair".into(), role: "client".into(), fee: Some(300), ..Default::default() });
        let now = list(&s, &l);
        assert_eq!(now[0].value, t("rp.mech.state.waiting"));
        assert!(matches!(now.last().unwrap().kind, Kind::RpAct { cmd: "rp_mech_cancel", .. }));
        l.rp.as_mut().unwrap().mech = Some(linkomods::RpMech { state: "done".into(), id: "9".into(), role: "client".into(), mechanic: "Олег".into(), rate: true, ..Default::default() });
        let now = list(&s, &l);
        assert_eq!(now[0].kind, Kind::Rate("mechanic", "9".into(), "Олег".into()));
        choose(&mut s, now[0].kind.clone(), &a);
        assert_eq!((s.menu.look.player.page, s.menu.look.player.row), (Page::Rate, 2), "on five stars");
        let stars = |s: &State, l: &Lobby| list(s, l).into_iter().filter(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_job_rate", .. })).collect::<Vec<_>>();
        let five = &stars(&s, &l)[0];
        assert!(matches!(&five.kind, Kind::RpAct { keys, cost: false, .. } if keys == &vec![("job", "mechanic".to_owned()), ("id", "9".to_owned()), ("stars", "5".to_owned()), ("tip", "0".to_owned())]));
        choose(&mut s, Kind::Tip, &a);
        choose(&mut s, Kind::Tip, &a);
        assert_eq!(s.menu.look.player.tip, 50);
        assert!(matches!(&stars(&s, &l)[4].kind, Kind::RpAct { keys, cost: true, .. } if keys[2] == ("stars", "1".to_owned()) && keys[3] == ("tip", "50".to_owned())), "a tip costs: pressed twice");
        // Taken by the server: not offered again, back to the mechanic's page.
        s.menu.look.player.rate_sent = Some("mechanic:9".into());
        s.menu.look.player.rp_asked = Some((81, "rp_job_rate", "спасибо".into(), Instant::now()));
        l.rp.as_mut().unwrap().answer = "81:rp_job_rate:ok".into();
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!((s.menu.look.player.page, s.menu.note.as_deref()), (Page::Mechanic, Some("спасибо")));
        assert!(!list(&s, &l).iter().any(|r| matches!(r.kind, Kind::Rate(..))));
        // The taxi: the tariffs; the city's ride marked in the driver's list; a ride to rate.
        go(&mut s.menu.look.player, Page::Taxi);
        let now = list(&s, &l);
        let tariffs: Vec<String> = now.iter().filter_map(|r| if let Kind::RpAct { cmd: "rp_taxi_call", keys, .. } = &r.kind { Some(keys[0].1.clone()) } else { None }).collect();
        assert_eq!(tariffs, ["economy", "comfort", "business"]);
        {
            let rp = l.rp.as_mut().unwrap();
            rp.taxi.duty = true;
            rp.taxi_calls = vec![linkomods::RpTaxiCall { id: "31".into(), name: "Пассажир у «Пирса»".into(), tariff_title: "Бизнес".into(), npc: true, to: "Мэрия".into(), fare: Some(900), ..Default::default() }];
        }
        let call = list(&s, &l).into_iter().find(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_taxi_accept", .. })).unwrap();
        assert_eq!(call.sub, format!("{} · Бизнес · {} · $ 900", t("rp.taxi.npc"), tf("rp.taxi.to", &[&"Мэрия"])));
        {
            let x = &mut l.rp.as_mut().unwrap().taxi;
            (x.state, x.id, x.role, x.other, x.rate) = ("done".into(), "12".into(), "passenger".into(), "Пётр".into(), true);
        }
        assert!(list(&s, &l).iter().any(|r| r.kind == Kind::Rate("taxi", "12".into(), "Пётр".into())));
        s.menu.look.player.rated.push("taxi:12".into());
        assert!(!list(&s, &l).iter().any(|r| matches!(r.kind, Kind::Rate(..))), "rated once");
        // The codes the mechanic's orders share with the taxi's, in their own words.
        assert_eq!(super::super::rp::refusal_of("rp_mech_call", "called"), t("rp.refused.mech_called"));
        assert_eq!(super::super::rp::refusal_of("rp_taxi_call", "called"), t("rp.refused.called"));
        assert_eq!(super::super::rp::refusal_of("rp_job_take", "low_level"), t("rp.refused.low_level"));
        // Every new page paints.
        s.menu.look.player.rate = Some(("taxi", "12".into(), "Пётр".into()));
        s.menu.look.player.write = Some(w);
        for page in [Page::Job, Page::Progress, Page::Orders, Page::Mechanic, Page::Rate, Page::Taxi, Page::Write] {
            go(&mut s.menu.look.player, page);
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{page:?}");
        }
    }

    #[test]
    fn rp_property_garage_places_and_how_to_play() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let pages = |s: &State, l: &Lobby| list(s, l).iter().filter_map(|r| if let Kind::Go(p) = r.kind { Some(p) } else { None }).collect::<Vec<_>>();
        // Without the server's: only «Как играть на РП».
        for p in [Page::Property, Page::Garage, Page::Places] {
            assert!(!pages(&s, &l).contains(&p), "{p:?} hidden on a server without it");
        }
        assert!(pages(&s, &l).contains(&Page::HowTo));
        {
            let rp = l.rp.as_mut().unwrap();
            rp.property = true;
            rp.property_tax_days_max = Some(3);
            rp.properties = vec![
                linkomods::RpProperty { id: "h1".into(), name: "Дом у моря".into(), kind: "house".into(), price: 250_000, tax_day: Some(500), area: "Пляж".into(), dist_m: Some(900), sold: false },
                linkomods::RpProperty { id: "h2".into(), name: "Вилла".into(), kind: "house".into(), price: 900_000, sold: true, ..Default::default() },
            ];
            rp.owned = vec![linkomods::RpOwned { id: "f2".into(), name: "Квартира".into(), kind: "flat".into(), tax_day: Some(200), tax_left_s: Some(-60), tax_due: Some(200), sell_price: Some(60_000) }];
            rp.garage = true;
            rp.vehicles = vec![
                linkomods::RpVehicle { id: "7".into(), name: "Седан".into(), plate: "LA 1".into(), state: "garage".into(), fee: None , ..Default::default() },
                linkomods::RpVehicle { id: "8".into(), name: "Пикап".into(), plate: "LA 2".into(), state: "impound".into(), fee: Some(300) , ..Default::default() },
                linkomods::RpVehicle { id: "9".into(), name: "Купе".into(), plate: "LA 3".into(), state: "out".into(), fee: None , ..Default::default() },
            ];
            rp.places = vec![
                linkomods::RpPlace { id: "p3".into(), kind: "pier".into(), kind_title: "Причалы".into(), name: "Пирс".into(), dist_m: None },
                linkomods::RpPlace { id: "p2".into(), kind: "hospital".into(), kind_title: String::new(), name: "Больница юг".into(), dist_m: Some(2000) },
                linkomods::RpPlace { id: "p1".into(), kind: "hospital".into(), kind_title: String::new(), name: "Больница центр".into(), dist_m: Some(300) },
                linkomods::RpPlace { id: "p0".into(), kind: "courier".into(), kind_title: String::new(), name: "Склад".into(), dist_m: Some(5000) },
            ];
        }
        for p in [Page::Property, Page::Garage, Page::Places, Page::HowTo] {
            assert!(pages(&s, &l).contains(&p), "{p:?} shown");
        }
        let main_row = list(&s, &l).into_iter().find(|r| r.kind == Kind::Go(Page::Property)).unwrap();
        assert_eq!((main_row.value.as_str(), main_row.value_tone), (t("rp.property.owed"), Some(BAD)), "tax owed said on the first page");
        // Property: mine (owed), then for sale; the sold one grey and not pressable.
        go(&mut s.menu.look.player, Page::Property);
        let now = list(&s, &l);
        assert!(matches!(&now[0].kind, Kind::OwnedPick(o) if o.id == "f2"));
        assert_eq!(now[0].value, tf("rp.property.debt", &[&grouped(200)]));
        assert!(matches!(&now[1].kind, Kind::PropertyPick(p) if p.id == "h1"));
        assert_eq!((now[1].value.clone(), now[1].price), (format!("$ {}", grouped(250_000)), None), "in $, no token chip");
        assert!(now[2].dim && now[2].kind == Kind::Info);
        // One for sale: buy (pressed twice) and show on the map.
        s.menu.look.player.property_pick = Some(l.rp.as_ref().unwrap().properties[0].clone());
        go(&mut s.menu.look.player, Page::PropertyOne);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_property_buy", cost: true, keys, .. } if keys == &vec![("id", "h1".to_owned())])));
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_mark", keys, .. } if keys == &vec![("what", "property".to_owned()), ("id", "h1".to_owned())])));
        // Owned: the tax for 1 and 3 days (not past the most), sell.
        s.menu.look.player.owned_pick = Some(l.rp.as_ref().unwrap().owned[0].clone());
        go(&mut s.menu.look.player, Page::Owned);
        let now = list(&s, &l);
        let tax: Vec<String> = now.iter().filter(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_property_tax", .. })).map(|r| r.value.clone()).collect();
        assert_eq!(tax, vec![format!("$ {}", grouped(200)), format!("$ {}", grouped(600))]);
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_property_sell", cost: true, .. })));
        // Garage: in the garage → call; impounded → paid, pressed twice; out → mark and put away.
        for (at, want) in [(0, "rp_vehicle_spawn"), (1, "rp_vehicle_spawn"), (2, "rp_vehicle_store")] {
            s.menu.look.player.vehicle = Some(l.rp.as_ref().unwrap().vehicles[at].clone());
            go(&mut s.menu.look.player, Page::Vehicle);
            let now = list(&s, &l);
            let r = now.iter().find(|r| matches!(&r.kind, Kind::RpAct { cmd, .. } if *cmd == want)).unwrap();
            assert_eq!(matches!(r.kind, Kind::RpAct { cost: true, .. }), at == 1, "{at}");
        }
        assert!(list(&s, &l).iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_mark", keys, .. } if keys[0].1 == "vehicle")));
        // The one out may be said stolen, and found again.
        let said: Vec<String> = list(&s, &l).iter().filter_map(|r| if let Kind::RpAct { cmd: "rp_vehicle_stolen", keys, .. } = &r.kind { Some(keys[1].1.clone()) } else { None }).collect();
        assert_eq!(said, ["1", "0"]);
        assert_eq!(back_page(&mut s), Page::Garage);
        // The RP map: known kinds first in F10's order, the nearest first; others by their title.
        go(&mut s.menu.look.player, Page::Places);
        let now = list(&s, &l);
        let names: Vec<&str> = now.iter().map(|r| r.label.as_str()).collect();
        assert_eq!(names, vec!["Склад", "Больница центр", "Больница юг", "Пирс"]);
        assert_eq!(now[1].head.as_deref(), Some(t("rp.place.hospital")));
        assert_eq!(now[2].head, None);
        assert_eq!(now[3].head.as_deref(), Some("Причалы"));
        // server-core's own kinds: the dealer and the jail in F10's words, before the homes and after.
        let kind = |k: &str| place_kind(&linkomods::RpPlace { kind: k.into(), ..Default::default() });
        assert_eq!((kind("dealer"), kind("jail")), (t("rp.place.dealer").to_owned(), t("rp.place.jail").to_owned()));
        assert!(matches!(&now[1].kind, Kind::RpAct { cmd: "rp_mark", keys, .. } if keys == &vec![("what", "place".to_owned()), ("id", "p1".to_owned())]));
        // How to play: F10's keys, E unless the mod names its own, the tips.
        go(&mut s.menu.look.player, Page::HowTo);
        assert!(list(&s, &l).iter().any(|r| r.value == "E" && r.label == t("rp.howto.act")));
        for (label, key) in [(t("rp.howto.menu").to_owned(), "Home"), (capital(t("greet.key.f10")), "F10")] {
            assert!(list(&s, &l).iter().any(|r| r.value == key && r.label == label), "{key} opens what is said beside it");
        }
        l.rp.as_mut().unwrap().keys = vec![linkomods::RpKey { key: "G".into(), text: "Поднять".into() }];
        let now = list(&s, &l);
        assert!(!now.iter().any(|r| r.label == t("rp.howto.act")));
        assert!(now.iter().any(|r| r.value == "G" && r.label == "Поднять"));
        // Every new page paints.
        for page in [Page::Property, Page::PropertyOne, Page::Owned, Page::Garage, Page::Vehicle, Page::Places, Page::HowTo] {
            go(&mut s.menu.look.player, page);
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{page:?}");
        }
    }

    /// The server's page of one's own property (`house.rs`, the part `property`), as the online mod
    /// writes it after its own `property=1`: the property still counts as sold here, and the page
    /// has what the server offers, its storage and its keys.
    #[test]
    fn ones_own_property_has_its_page_its_storage_and_its_keys() {
        let _g = crate::settings::test_globals();
        let status = |owner: &str, actions: &str| {
            linkomods::tests_parse(&format!(
                "state=connected\n[account]\nserver=RP\n[rp]\npassport=123456\nopen=property\nopen_seq=2\nopen_id=house_d\nproperty=1\ngarage=1\nproperty_tax_days_max=14\n\
                 property=house_d\nproperty_name=Дом = у моря\nproperty_ptype=house\nproperty_owner={owner}\nproperty_owner_name=Иван Петров\nproperty_keys=1\nproperty_keys_max=5\nproperty_stash=2\n\
                 {actions}[rp_property_key]\nname=Ольга Сидорова\npassport=222222\n\
                 [rp_property_stash]\ncarry=10\nhave=8\nid=lockpick\nn=5\ntitle=Отмычка\n"
            ))
        };
        let action = |id: &str, on: &str| format!("[rp_property_action]\nid={id}\non={on}\nop=x\ntitle=Своё\n");
        let all: String = [("enter", "0"), ("home", "0"), ("stash", "1"), ("garage", "1"), ("keys", "1"), ("tax", "1"), ("sell", "0"), ("sauna", "1")].iter().map(|(i, on)| action(i, on)).collect();
        let mut l = status("1", &all);
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let sent = |rows: &[Row], what: &str| rows.iter().find_map(|r| match &r.kind { Kind::RpAct { cmd, keys, cost, .. } if *cmd == what => Some((keys.clone(), *cost)), _ => None });
        {
            let rp = l.rp.as_mut().unwrap();
            assert!(rp.property, "the id under the same key is not «no property here»");
            assert_eq!((rp.house.id(), rp.house.key("property_name"), rp.property_tax_days_max), ("house_d", "Дом = у моря", Some(14)));
            rp.owned = vec![linkomods::RpOwned { id: "house_d".into(), name: "Дом".into(), kind: "house".into(), tax_day: Some(200), tax_left_s: Some(90_000), tax_due: Some(0), sell_price: Some(9_000) }];
        }
        // E at it: its own page, asked for from the server.
        s.menu.look.player.open_seen = Some(1);
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Owned));
        go(&mut s.menu.look.player, Page::Owned);
        assert_eq!(page_ask(&s.menu.look.player, Page::Owned), Some(("rp_property_open", vec![("id", "house_d".to_owned())])));
        let now = list(&s, &l);
        assert_eq!(sent(&now, "rp_property_enter"), Some((vec![("id", "house_d".to_owned())], false)));
        assert_eq!(sent(&now, "rp_property_home"), Some((vec![("id", "house_d".to_owned())], false)));
        assert!(now.iter().any(|r| r.kind == Kind::Go(Page::House(house::View::Stash)) && r.value == "2"));
        assert!(now.iter().any(|r| r.kind == Kind::Go(Page::House(house::View::Keys)) && r.value == tf("rp.garage.slots_value", &[&1, &5])));
        assert!(now.iter().any(|r| r.label == "Своё" && r.kind == Kind::Info), "a newer server's action is said");
        // Things in the storage: not sold, and why.
        let sell = now.iter().find(|r| r.label == t("rp.property.sell")).unwrap();
        assert!(sell.dim && sell.kind == Kind::Info && sell.reason.as_deref() == Some(t("rp.house.sell_stash")));
        // The storage: one or all that one has; out, no more than one can carry (10, 8 on one).
        go(&mut s.menu.look.player, Page::House(house::View::Stash));
        assert!(matches!(&list(&s, &l)[0], r if r.label == "Отмычка" && r.value == "5" && r.kind == Kind::HouseThing("lockpick".into())));
        s.menu.look.player.house_thing = "lockpick".into();
        go(&mut s.menu.look.player, Page::House(house::View::Thing));
        let moved: Vec<(&str, String)> = list(&s, &l).iter().filter_map(|r| match &r.kind { Kind::RpAct { cmd, keys, .. } => Some((*cmd, keys.iter().find(|k| k.0 == "n").unwrap().1.clone())), _ => None }).collect();
        assert_eq!(moved, vec![("rp_property_stash_put", "1".into()), ("rp_property_stash_put", "8".into()), ("rp_property_stash_take", "1".into()), ("rp_property_stash_take", "2".into())]);
        assert_eq!(back_page(&mut s), Page::House(house::View::Stash));
        assert_eq!(back_page(&mut s), Page::Owned);
        // The keys: taken back (pressed twice), given by the passport's number.
        go(&mut s.menu.look.player, Page::House(house::View::Keys));
        let now = list(&s, &l);
        assert_eq!(sent(&now, "rp_property_key_take"), Some((vec![("id", "house_d".to_owned()), ("passport", "222222".to_owned())], true)));
        let give = Write::HouseKey { id: "house_d".into() };
        assert!(now.iter().any(|r| r.kind == Kind::WriteTo(give.clone())));
        let (cmd, keys, _) = write_order(&give, "333 333").unwrap();
        assert_eq!((cmd, keys), ("rp_property_key_give", vec![("id", "house_d".to_owned()), ("passport", "333333".to_owned())]));
        assert_eq!(write_order(&give, "3333").unwrap_err(), t("rp.write.bad_passport"));
        // The menu shut, E held: it opens at that property's page, not at nobody's. The page asks the
        // server for itself; the `open` its answer carries is not E again, the next one is.
        s.menu.look.player.open = false;
        s.menu.look.player.house_id.clear();
        s.menu.look.player.owned_pick = None;
        l.rp.as_mut().unwrap().open_seq = 3;
        let page = asked_page(&mut s, Some(&l)).unwrap();
        open_at(&mut s, page);
        assert_eq!((s.menu.look.player.page, s.menu.look.player.house_id.as_str()), (Page::Owned, "house_d"));
        assert!(sent(&list(&s, &l), "rp_property_enter").is_some(), "the page of the property E was held at");
        list_sent(&mut s.menu.look.player, 77, "rp_property_open");
        l.rp.as_mut().unwrap().open_seq = 4;
        assert_eq!(asked_page(&mut s, Some(&l)), None, "the answer to the page's own asking");
        l.rp.as_mut().unwrap().open_seq = 5;
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Owned), "E again");
        // A mod that opens nothing for the asking: once answered, E is E.
        list_sent(&mut s.menu.look.player, 78, "rp_property_open");
        l.rp.as_mut().unwrap().answer = "78:rp_property_open:ok".into();
        assert_eq!(asked_page(&mut s, Some(&l)), None);
        list_came(&mut s.menu.look.player, Some(&l));
        l.rp.as_mut().unwrap().open_seq = 6;
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Owned));
        // With only a key: a page of its own, the key given back, no tax and no sale.
        l = status("0", &[action("home", "1"), action("key_back", "1")].concat());
        s.menu.look.player.open_seen = Some(1);
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::House(house::View::Home)));
        go(&mut s.menu.look.player, Page::House(house::View::Home));
        let now = list(&s, &l);
        assert!(now.iter().any(|r| r.label == t("rp.house.owner") && r.value == "Иван Петров"));
        assert!(now.iter().any(|r| r.label == t("rp.house.home_here") && r.kind == Kind::Info));
        assert_eq!(sent(&now, "rp_property_key_take"), Some((vec![("id", "house_d".to_owned())], true)));
        assert!(sent(&now, "rp_property_sell").is_none() && sent(&now, "rp_property_tax").is_none());
        for v in [house::View::Home, house::View::Stash, house::View::Thing, house::View::Keys] {
            go(&mut s.menu.look.player, Page::House(v));
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{v:?}");
        }
        // Another property's page is not this one's.
        s.menu.look.player.house_id = "flat_7".into();
        assert_eq!(list(&s, &l)[0].label, t("rp.house.none"));
    }

    /// A treatment under way as the medics' contract writes it (only while it goes on): stopped by
    /// the one treating, only told to the patient; the help offered goes to the one near.
    #[test]
    fn a_treatment_under_way_is_shown_and_stopped_by_the_one_treating() {
        let _g = crate::settings::test_globals();
        let status = |more: &str| linkomods::tests_parse(&format!("state=connected\n[account]\nserver=RP\n[rp]\npassport=123456\ninj_blood=80\n{more}"));
        let on = |l: &Lobby, page: Page| {
            let mut s = opened();
            go(&mut s.menu.look.player, page);
            rows(&s.menu.look.player, l, &l.account.clone().unwrap())
        };
        let has = |l: &Lobby, page: Page, what: &str| on(l, page).into_iter().find_map(|r| match r.kind { Kind::RpAct { cmd, keys, .. } if cmd == what => Some(keys), _ => None });
        let work = |mine: &str| format!("ems_treating=Жгут\nems_treating_s=4\nems_treating_all_s=6\nems_treating_item=tourniquet\nems_treating_mine={mine}\nems_treating_name=Анна Смирнова\n");
        let (treats, treated) = (status(&work("1")), status(&work("0")));
        for page in [Page::Main, Page::Health] {
            let list = on(&treats, page);
            let r = list.iter().find(|r| r.label == "Жгут").unwrap_or_else(|| panic!("{page:?}"));
            assert_eq!((r.sub.clone(), r.value.clone()), (tf("rp.ems.treating.whom", &[&"Анна Смирнова"]), left_text(4)));
            assert_eq!(has(&treats, page, "rp_ems_cancel"), Some(Vec::new()));
            assert!(on(&treated, page).iter().any(|r| r.sub == tf("rp.ems.treating.by", &[&"Анна Смирнова"])));
            assert_eq!(has(&treated, page, "rp_ems_cancel"), None, "not the patient's to stop");
        }
        let idle = status("aid_to=u7\naid_text=Поднять: Анна Смирнова\naid_act=1\naid_key=H\n");
        assert!(!on(&idle, Page::Main).iter().any(|r| r.label == "Жгут") && has(&idle, Page::Main, "rp_ems_cancel").is_none());
        assert_eq!(has(&idle, Page::Main, "rp_aid"), Some(vec![("uid", "u7".to_owned())]));
        assert_eq!(has(&status("aid_to=\naid_text=Нужен медик\naid_act=0\n"), Page::Main, "rp_aid"), None, "nothing the key would do");
    }

    /// The taxi park's window: its two buttons as the server names them, and on the line whose car.
    #[test]
    fn a_taxi_is_rented_or_one_s_own_as_the_server_says() {
        let _g = crate::settings::test_globals();
        let base = "state=connected\n[account]\nserver=RP\n[rp]\npassport=123456\n";
        let window = linkomods::tests_parse(&format!(
            "{base}[rp_employer]\nid=taxi_park\njob=taxi\ntitle=Такси\n\
             [rp_employer_button]\ndo=rent\ntitle=Арендовать такси: $150 за смену\non=1\nconfirm=С вас $150.\n\
             [rp_employer_button]\ndo=own\ntitle=На своей машине\non=0\nwhy=Своей машины нет.\n"
        ));
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &l.account.clone().unwrap());
        go(&mut s.menu.look.player, Page::Employer);
        let now = list(&s, &window);
        assert!(now.iter().any(|r| r.kind == Kind::Employer { what: "rent".into(), job: "taxi".into(), ask: "С вас $150.".into() }));
        assert!(now.iter().any(|r| r.label == "На своей машине" && r.dim && r.reason.as_deref() == Some("Своей машины нет.")));

        go(&mut s.menu.look.player, Page::Taxi);
        let line = |keys: &str| linkomods::tests_parse(&format!("{base}taxi_duty=1\n{keys}"));
        let rented = list(&s, &line("taxi_car=rent\ntaxi_rent=150\ntaxi_company=Леонида Кэб\n"));
        assert!(rented.iter().any(|r| r.label == t("rp.taxi.car.rent") && r.value == "$ 150" && r.sub == "Леонида Кэб"));
        assert!(list(&s, &line("taxi_car=own\n")).iter().any(|r| r.label == t("rp.taxi.car.own") && r.value.is_empty()));
        assert!(!list(&s, &line("")).iter().any(|r| r.label == t("rp.taxi.car.own") || r.label == t("rp.taxi.car.rent")), "an older server");

        // Asked for the line without a car: the window with the choice is the answer, no refusal.
        let now = Instant::now();
        s.menu.look.player.rp_asked = Some((61, "rp_taxi_duty", "на линии".into(), now));
        s.menu.note = Some(t("rp.going").to_owned());
        poll(&mut s, Some(&linkomods::tests_parse(&format!("{base}answer=61:rp_taxi_duty:error:choose_car\nanswer_text=Выберите машину.\n"))), now);
        assert_eq!((s.menu.note.clone(), s.menu.look.player.rp_asked.is_none()), (None, true));
        s.menu.look.player.rp_asked = Some((62, "rp_taxi_duty", "на линии".into(), now));
        poll(&mut s, Some(&linkomods::tests_parse(&format!("{base}answer=62:rp_taxi_duty:error:no_own_car\nanswer_text=Своей машины нет.\n"))), now);
        assert_eq!(s.menu.note.as_deref(), Some("Своей машины нет."), "a real refusal is said");
    }

    /// «Home — меню» is said for 30 s from the world's appearing (not from the game's start nor
    /// under the greeting), goes by steps, and not again for a death, a teleport or a menu; again at
    /// a new entry, and once more after 5 minutes to whoever never opened Home.
    #[test]
    fn the_home_hint_goes_after_half_a_minute_and_comes_back_only_when_due() {
        let _g = crate::settings::test_globals();
        let start = Instant::now();
        let at = |secs: f32| start + Duration::from_secs_f32(secs);
        let on = |world: bool| Lobby { in_world: Some(world), ..lobby("optional") };
        let off = Lobby { state: "connecting".into(), ..lobby("optional") };
        let home = t("player.hint");
        let mut h = HintTimes::default();
        let said = |h: &mut HintTimes, l: Option<&Lobby>, covered: bool, secs: f32| hint_said(h, l, covered, at(secs));

        // A long loading, then the greeting over it: the time has not begun.
        assert_eq!(said(&mut h, Some(&on(false)), false, 0.0), Hint::default());
        assert_eq!(said(&mut h, Some(&on(true)), true, 400.0), Hint::default());
        let world = 440.0;
        for secs in [0.0, 15.0, 29.9] {
            let got = said(&mut h, Some(&on(true)), false, world + secs);
            assert_eq!((got.text.as_str(), got.level, got.goes), (home, HINT_WHOLE, true), "{secs}");
        }
        // Paler and paler, then gone.
        let steps: Vec<u8> = [30.3, 30.6, 30.9].iter().map(|s| h.level(at(world + s))).collect();
        assert!(steps[0] < HINT_WHOLE && steps[0] > steps[1] && steps[1] > steps[2] && steps[2] > 0, "{steps:?}");
        assert_eq!(said(&mut h, Some(&on(true)), false, world + 31.3), Hint::default());
        // A death or a teleport (out of the world and back), a menu, the file not read, the line
        // dropped for a moment: not said again.
        for (l, covered, secs) in [(Some(on(false)), false, 60.0), (Some(on(true)), false, 66.0), (Some(on(true)), true, 70.0), (None, false, 75.0), (Some(on(true)), false, 90.0), (Some(off.clone()), false, 100.0), (Some(on(true)), false, 102.0)] {
            assert_eq!(said(&mut h, l.as_ref(), covered, world + secs), Hint::default(), "{secs}");
        }
        // Home never opened: once more after 5 minutes, when nothing is over it, and only once.
        assert_eq!(said(&mut h, Some(&on(true)), false, world + 299.0), Hint::default());
        assert_eq!(said(&mut h, Some(&on(true)), true, world + 301.0), Hint::default());
        assert_eq!(said(&mut h, Some(&on(true)), false, world + 310.0).text, home);
        assert_eq!(said(&mut h, Some(&on(true)), false, world + 339.0).text, home);
        for secs in [342.0, 700.0, 5000.0] {
            assert_eq!(said(&mut h, Some(&on(true)), false, world + secs), Hint::default(), "{secs}");
        }
        // Left and entered again: said; Home opened: not after 5 minutes.
        said(&mut h, Some(&off), false, 6000.0);
        said(&mut h, Some(&off), false, 6006.0);
        assert_eq!(said(&mut h, Some(&on(true)), false, 6020.0).text, home);
        h.home = true;
        assert_eq!(said(&mut h, Some(&on(true)), false, 6400.0), Hint::default());
        // Another server at once.
        let mut other = on(true);
        other.account.as_mut().unwrap().server = "LinkoArts RP".into();
        assert_eq!(said(&mut h, Some(&other), false, 6401.0).text, home);
    }

    /// «АДМИН» and the preview's keys stay in the corner when «Home — меню» is gone.
    #[test]
    fn the_admin_mark_and_the_previews_keys_do_not_go_with_the_hint() {
        let _g = crate::settings::test_globals();
        let start = Instant::now();
        let mut l = Lobby { in_world: Some(true), ..lobby("optional") };
        l.account.as_mut().unwrap().admin_mode = true;
        let mut h = HintTimes::default();
        assert_eq!(hint_said(&mut h, Some(&l), false, start).text, format!("{} · {}", t("player.chip.admin"), t("player.hint")));
        for secs in [31, 32, 3000] {
            let got = hint_said(&mut h, Some(&l), false, start + Duration::from_secs(secs));
            assert!(got.text.starts_with(t("player.chip.admin")) && got.level == HINT_WHOLE && !got.goes, "{secs}: {got:?}");
        }
        h.home = true;
        h.again = None;
        assert_eq!(hint_said(&mut h, Some(&l), false, start + Duration::from_secs(3100)).text, t("player.chip.admin"));
        let a = l.account.as_mut().unwrap();
        (a.admin_mode, a.preview) = (false, true);
        let got = hint_said(&mut h, Some(&l), false, start + Duration::from_secs(4000));
        assert!(got.text == tf("player.hint.preview", &[&linkomods::editor_key()]) && got.level == HINT_WHOLE && !got.goes);
        // Half gone is half as opaque.
        let top = |level: u8| paint_hint(t("player.hint"), level, 1080).unwrap().2.iter().map(|p| p[3]).max().unwrap();
        assert!(top(HINT_WHOLE / 2).abs_diff(top(HINT_WHOLE) / 2) <= 1 && top(0) == 0);
    }

    /// The cuffs come off freely or with a reason, as the server says for this policeman; while the
    /// work goes on neither button can be pressed; an older server: at once, as before.
    #[test]
    fn the_cuffs_come_off_with_a_reason_when_the_server_asks_and_not_twice() {
        let _g = crate::settings::test_globals();
        let status = |keys: &str, row: &str| {
            linkomods::tests_parse(&format!(
                "state=connected\n[account]\nserver=RP\n[rp]\npassport=123456\n{keys}[rp_suspect]\nuid=u7\nname=Анна Смирнова\npassport=444444\nheld=1\n{row}"
            ))
        };
        let mut s = opened();
        let case = |s: &mut State, l: &Lobby| {
            s.menu.look.player.suspect = Some(l.rp.as_ref().unwrap().suspects[0].clone());
            go(&mut s.menu.look.player, Page::Case);
            rows(&s.menu.look.player, l, &l.account.clone().unwrap())
        };
        let at = |list: &[Row], label: &str| list.iter().find(|r| r.label == t(label)).unwrap_or_else(|| panic!("{label}")).kind.clone();
        let both = [("rp.near.uncuff", "rp_uncuff"), ("rp.case.release", "rp_case_release")];

        for l in [status("", "held_by=Иван Петров\nuncuff=free\n"), status("", "")] {
            let list = case(&mut s, &l);
            for (label, order) in both {
                assert!(matches!(at(&list, label), Kind::RpAct { cmd, keys, .. } if cmd == order && keys == vec![("uid", "u7".to_owned())]), "{label}");
            }
        }
        let asked = status("", "held_by=Иван Петров\nuncuff=reason\nuncuff_why=наручники надел Иван Петров\n");
        let list = case(&mut s, &asked);
        assert!(list.iter().any(|r| r.label == t("rp.cuffs.by") && r.value == "Иван Петров"));
        for (label, order) in both {
            let Kind::WriteTo(w) = at(&list, label) else { panic!("{label}: the reason is asked for first") };
            let (cmd, keys, _) = write_order(&w, "по ошибке").unwrap();
            assert_eq!((cmd, keys), (order, vec![("uid", "u7".to_owned()), ("reason", "По ошибке".to_owned())]));
            assert!(write_order(&w, "  ").is_err(), "no reason, no order");
            assert_eq!(write_order(&w, &"я".repeat(200)).unwrap().1[1].1.chars().count(), 120);
            assert_eq!(w.home(), Page::Case);
        }
        // The work under way, and the order not answered yet.
        let list = case(&mut s, &status("cuffing=off\ncuffing_name=Анна Смирнова\ncuffing_pct=40\n", "uncuff=free\n"));
        assert!(list.iter().any(|r| r.label == tf("rp.cuffs.taking", &[&"Анна Смирнова"]) && r.value == "40 %"));
        assert!(both.iter().all(|(label, _)| at(&list, label) == Kind::Info));
        s.menu.look.player.rp_asked = Some((61, "rp_uncuff", String::new(), Instant::now()));
        let list = case(&mut s, &status("", "uncuff=free\n"));
        assert!(both.iter().all(|(label, _)| at(&list, label) == Kind::Info));
    }

    /// The police's fine as the server's part `suspects` allows it: the administrative articles
    /// with a fine only, an amount within the limit; the frisk of the one held; nothing of it
    /// without the limits (another service, an older server).
    #[test]
    fn a_policeman_fines_those_near_and_frisks_the_one_held() {
        let _g = crate::settings::test_globals();
        let base = "state=connected\n[account]\nserver=RP\n[rp]\npassport=123456\n";
        let rest = "[rp_near]\nuid=u7\nname=Анна Смирнова\ndist=4\n[rp_near]\nuid=u8\nname=Олег\ndist=25\n\
            [rp_suspect]\nuid=u7\nname=Анна Смирнова\npassport=444444\nheld=1\n[rp_suspect]\nuid=u9\nname=Пётр\nstars=2\nheld=0\n\
            [rp_charge_kind]\ncode=theft\nkind=crime\ntitle=Кража\nfine=800\n[rp_charge_kind]\ncode=parking\nkind=admin\ntitle=Парковка\nfine=150\n\
            [rp_charge_kind]\ncode=noise\nkind=admin\ntitle=Шум\nfine=0\n";
        let limits = "police_fine_max=5000\npolice_fine_m=10\nlaw_ticket_m=10\nfrisk_m=5\ncuff_m=3\nfrisk_name=Анна Смирнова\nfrisk_uid=u7\n";
        let l = linkomods::tests_parse(&format!("{base}{limits}{rest}"));
        let old = linkomods::tests_parse(&format!("{base}{rest}"));
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &l.account.clone().unwrap());
        assert!(list(&s, &l).iter().any(|r| r.kind == Kind::Go(Page::FineWho)));
        assert!(!list(&s, &old).iter().any(|r| r.kind == Kind::Go(Page::FineWho)));
        go(&mut s.menu.look.player, Page::FineWho);
        let who = list(&s, &l);
        assert_eq!(who[0].kind, Kind::FinePick("u7".into(), "Анна Смирнова".into()));
        assert!(who[1].dim && who[1].kind == Kind::Info, "25 m is too far for a fine within 10");

        s.menu.look.player.fined = Some(("u7".into(), "Анна Смирнова".into()));
        go(&mut s.menu.look.player, Page::Fine);
        let now = list(&s, &l);
        let tickets: Vec<_> = now.iter().filter_map(|r| match &r.kind { Kind::RpAct { cmd: "rp_law_ticket", keys, cost, .. } => Some((keys.clone(), *cost)), _ => None }).collect();
        assert_eq!(tickets, vec![(vec![("uid", "u7".to_owned()), ("code", "parking".to_owned())], true)], "a crime and an article without a fine are no ticket; pressed twice");
        let own = Write::Fine { uid: "u7".into(), name: "Анна Смирнова".into(), max: 5000 };
        assert!(now.iter().any(|r| r.kind == Kind::WriteTo(own.clone())));
        let (cmd, keys, _) = write_order(&own, "500 парковка на тротуаре").unwrap();
        assert_eq!((cmd, keys), ("rp_police_fine", vec![("uid", "u7".to_owned()), ("amount", "500".to_owned()), ("reason", "Парковка на тротуаре".to_owned())]));
        for bad in ["500", "0 шум", "5001 шум", "шум 500", "500   "] {
            assert_eq!(write_order(&own, bad), Err(tf("rp.police.fine.bad", &[&grouped(5000)])), "{bad}");
        }
        assert_eq!(back_page(&mut s), Page::FineWho);

        // The frisk: of the one in cuffs, with what it found.
        let case = |s: &mut State, l: &Lobby, i: usize| {
            s.menu.look.player.suspect = Some(l.rp.as_ref().unwrap().suspects[i].clone());
            go(&mut s.menu.look.player, Page::Case);
            list(s, l)
        };
        let frisks = |r: &[Row]| r.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_frisk", keys, .. } if *keys == vec![("uid", "u7".to_owned())]));
        let held = case(&mut s, &l, 0);
        assert!(frisks(&held) && held.iter().any(|r| r.kind == Kind::Go(Page::Crime(crime::View::Frisk))));
        assert!(!case(&mut s, &l, 1).iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_frisk", .. })), "not in cuffs");
        assert!(!frisks(&case(&mut s, &old, 0)));
    }

    /// An employer's window as the contract's keys give it: the buttons the server's, what cannot be
    /// pressed with the server's reason, a question asked first in its words; where one is hired on
    /// «Работа», only with a server that has employers.
    #[test]
    fn an_employers_window_is_drawn_from_the_servers_buttons() {
        let _g = crate::settings::test_globals();
        let mut l = linkomods::tests_parse(
            "state=connected\n[account]\nserver=RP\n[rp]\npassport=123456\nopen=employer\nopen_seq=5\nopen_id=bus_salton\njob_hired=courier\njob_hired_title=Курьер\n\
             [rp_employer]\nid=bus_salton\nplace=Автобусный парк, Салтон\njob=bus\ntitle=Водитель автобуса\nboss=Диспетчер автопарка\nabout=Везёте людей по маршруту.\npay=$45 за остановку = больше ночью\n\
             hour_max=6000\nlevel=2\nbonus_pct=10\nvehicle=Автобус\nhired=0\nother_title=Курьер\non_shift=0\n\
             [rp_employer_need]\nid=licence\ntitle=Права на машину\nok=0\nhint=Мэрия Вайс-Бич\n[rp_employer_need]\nid=age\ntitle=18 лет\nok=1\n\
             [rp_employer_button]\ndo=hire\ntitle=Устроиться\non=0\nwhy=Сначала увольтесь с работы «Курьер».\n[rp_employer_button]\ndo=quit\ntitle=Уволиться\non=1\nconfirm=Уволиться с работы «Курьер»?\n",
        );
        let a = l.account.clone().unwrap();
        let mut s = opened();
        s.menu.look.player.open_seen = Some(4);
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Employer));
        go(&mut s.menu.look.player, Page::Employer);
        let now = rows(&s.menu.look.player, &l, &a);
        let by = |label: &str| now.iter().find(|r| r.label == label).unwrap_or_else(|| panic!("{label}"));
        let pay = by(t("rp.employer.pay"));
        assert_eq!((pay.sub.as_str(), pay.value.clone()), ("$45 за остановку = больше ночью", tf("rp.employer.hour", &[&grouped(6000)])), "the pay's words have the row's width");
        assert_eq!(by(t("rp.job.hired")).value, "Курьер");
        assert_eq!((by("Права на машину").sub.as_str(), by("Права на машину").value_tone), ("Мэрия Вайс-Бич", Some(BAD)));
        assert_eq!(by("18 лет").value_tone, Some(OK));
        let hire = by("Устроиться");
        assert!(hire.dim && hire.kind == Kind::Info && hire.reason.as_deref() == Some("Сначала увольтесь с работы «Курьер»."));
        let quit = by("Уволиться").kind.clone();
        assert_eq!(quit, Kind::Employer { what: "quit".into(), job: "bus".into(), ask: "Уволиться с работы «Курьер»?".into() });
        choose(&mut s, quit.clone(), &a);
        assert_eq!(s.menu.note.as_deref(), Some("Уволиться с работы «Курьер»?"), "asked first, in the server's words");
        assert!(matches!(&s.menu.look.player.rp_confirm, Some((k, _)) if *k == quit));
        assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some());
        // «Работа»: hired, «Уволиться», on a shift «Другая точка».
        let has = |s: &State, l: &Lobby, what: &str| rows(&s.menu.look.player, l, &a).iter().any(|r| matches!(r.kind, Kind::RpAct { cmd, .. } if cmd == what));
        go(&mut s.menu.look.player, Page::Job);
        assert!(has(&s, &l, "rp_job_quit") && !has(&s, &l, "rp_job_skip"));
        l.rp.as_mut().unwrap().job.active = true;
        assert!(has(&s, &l, "rp_job_quit") && has(&s, &l, "rp_job_skip"));
        l.rp.as_mut().unwrap().job_hired.clear();
        assert!(!has(&s, &l, "rp_job_quit") && !has(&s, &l, "rp_job_skip"), "a server without employers");
    }

    /// The longest words the server has for an employer's pay fit the window whole.
    #[test]
    #[ignore = "writes pictures for a person to look at"]
    fn rp_pictures_employers() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        for (job, title, boss, about, pay, vehicle) in [
            ("bus", "Водитель автобуса", "Диспетчер автопарка", "Едете по маршруту и стоите на каждой остановке 3 секунды. За весь маршрут — премия.", "$40 и $55 за км до остановки, премия за маршрут $250", "Междугородний автобус"),
            ("taxi", "Такси", "Диспетчер таксопарка", "Возите пассажиров по вызову. Нет вызовов от игроков — через полминуты придёт заказ от города.", "$60–$420 за поездку и чаевые. На своей машине всё ваше, аренда такси $150 за смену", "Такси"),
            ("mechanic", "Автомеханик", "Хозяин автосервиса", "Принимаете вызовы игроков и города: чините на месте, со 2-го уровня эвакуируете.", "Ремонт $300, эвакуация $500: вам 70 %. Вызовы города — от $120", "Yankee"),
        ] {
            let l = linkomods::tests_parse(&format!(
                "state=connected\n[account]\nserver=RP\n[rp]\npassport=123456\n[rp_employer]\nid=x\nplace=Автобусная станция у вокзала, Капри\njob={job}\ntitle={title}\nboss={boss}\nabout={about}\npay={pay}\nhour_max=6000\nlevel=1\nbonus_pct=0\nvehicle={vehicle}\nhired=0\non_shift=0\n\
                 [rp_employer_need]\nid=car\ntitle=Права на машину\nok=0\nhint=Сдать у таблички «Тест», $500.\n\
                 [rp_employer_button]\ndo=hire\ntitle=Устроиться\non=0\nwhy=Вы работаете: инкассатор. Сначала увольтесь.\n"
            ));
            let a = l.account.clone().unwrap();
            let mut s = opened();
            go(&mut s.menu.look.player, Page::Employer);
            let (((w, h, px), _), _) = paint_with_hits(&picture(&s, &l, &a), 1920, 1080).unwrap();
            std::fs::write(std::path::Path::new(&dir).join(format!("rp-employer-{job}.bmp")), crate::settings::look::tests::bmp(w, h, &px)).unwrap();
        }
    }

    /// The open menu is painted again when the status file changes what it shows, and only then;
    /// the row picked stays the same thing when the rows above it go.
    #[test]
    fn an_open_page_follows_the_status_file() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let near = |uid: &str, name: &str| linkomods::RpNear { uid: uid.into(), name: name.into(), dist: Some(2.0), ..Default::default() };
        l.rp.as_mut().unwrap().near = vec![near("1", "Анна"), near("2", "Пётр")];
        let mut s = opened();
        go(&mut s.menu.look.player, Page::GiveWho);
        assert!(!changed(&mut s, Some(&l)), "nothing painted yet");
        // The court's list asked for: loading until the server's answer to it, even an empty one.
        go(&mut s.menu.look.player, Page::Court);
        list_sent(&mut s.menu.look.player, 41, "rp_court");
        let says = |s: &State, l: &Lobby, k: &str| rows(&s.menu.look.player, l, &a).iter().any(|r| r.label == t(k));
        l.rp.as_mut().unwrap().answer = "40:rp_mark:ok".into();
        changed(&mut s, Some(&l));
        assert!(says(&s, &l, "rp.list.loading") && !says(&s, &l, "rp.gov.cases.none"));
        l.rp.as_mut().unwrap().answer = "41:rp_court:ok".into();
        changed(&mut s, Some(&l));
        assert!(!says(&s, &l, "rp.list.loading") && says(&s, &l, "rp.gov.cases.none"));
        go(&mut s.menu.look.player, Page::GiveWho);
        s.menu.look.player.painted = Some(Painting::of(&picture(&s, &l, &a)));
        assert!(!changed(&mut s, Some(&l)));
        let of = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a)[s.menu.look.player.row].kind.clone();
        s.menu.look.player.row = rows(&s.menu.look.player, &l, &a).iter().position(|r| r.kind == Kind::GiveTo("2".into(), "Пётр".into())).unwrap();
        l.rp.as_mut().unwrap().near.remove(0);
        assert!(changed(&mut s, Some(&l)));
        assert_eq!(of(&s, &l), Kind::GiveTo("2".into(), "Пётр".into()));
        s.menu.look.player.painted = Some(Painting::of(&picture(&s, &l, &a)));
        l.rp.as_mut().unwrap().cash = Some(7);
        assert!(changed(&mut s, Some(&l)), "the cash at the top");
        s.menu.look.player.open = false;
        assert!(!changed(&mut s, Some(&l)));
    }

    /// A row's label too long for one line is on two, whole: the row is taller, those that fit are not.
    #[test]
    fn a_long_name_takes_two_lines() {
        let _g = crate::settings::test_globals();
        let l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        go(&mut s.menu.look.player, Page::Fine);
        let tall = |label: &str| {
            let mut v = picture(&s, &l, &a);
            v.rows = vec![Row { icon: "book", ..row(label, "$ 500", act("rp_law_ticket", Vec::new(), true, String::new())) }];
            let ((_, hits), _) = paint_with_hits(&v, 1920, 1080).unwrap();
            hits.iter().find(|(_, spot)| matches!(spot, Spot::Row(0))).map(|(r, _)| r[3] - r[1]).unwrap()
        };
        assert!(tall("Проникновение на закрытую территорию") > tall("Езда без прав") + 0.01);
    }

    /// The RP server's own words (the kinds of its `places`, the reasons of its `money_log`, as its
    /// tests send them) are said in the player's, never as they are.
    #[test]
    fn the_servers_place_kinds_and_money_reasons_are_said_in_words() {
        let _g = crate::settings::test_globals();
        for kind in "apply atm bank builder bus business call collector courier court courthouse dealer electrician event exam exit farmer fire fire_station fisher fleet garbage guide home hospital jail \
                     license lumberjack marina mechanic news pawn pilot police police_dock police_parking property raid ranger_station shack spawn taxi trucker".split_whitespace() {
            assert_ne!(place_kind(&linkomods::RpPlace { kind: kind.into(), ..Default::default() }), kind);
        }
        let titled = linkomods::RpPlace { kind: "smuggle".into(), kind_title: "Контрабандисты".into(), ..Default::default() };
        assert_eq!(place_kind(&titled), "Контрабандисты", "the server's title for a kind F10 does not know");
        for reason in "ad ad_cut ad_refund bail_pay beat benefit black_market bonus burgled business business_deposit business_seized business_sell business_wage business_withdraw call compensation court_award \
                       deposit election ems ems_bonus event exam fine fine_refund fire gang_create gang_deposit gang_fund gang_withdraw give goods goods_city gov_fee gov_refund heal hospital house_alarm \
                       income_tax job lawyer lawyer_reduce launder license loan loan_pay lock market_tip mechanic news_pay property property_sell property_seized property_tax rent revive reward robbery \
                       salary savings savings_back savings_interest spent start supply taxi tip tow transfer vehicle withdraw".split_whitespace() {
            let (what, _) = log_words(&linkomods::RpLog { reason: reason.into(), delta: -5, ..Default::default() });
            assert_ne!(what, tf("rp.log.other", &[&reason]), "{reason}");
        }
    }

    /// «Поднять» is the RP server's order (its characters'): on a player's page and a report's
    /// there, not on a server without characters.
    #[test]
    fn the_admin_raises_a_player_on_an_rp_server_only() {
        let _g = crate::settings::test_globals();
        let status = |rp: &str| {
            linkomods::tests_parse(&format!(
                "state=connected\n[account]\naccount_role=admin\n[admin]\nplayers_at=1797000000\nreports_open=1\n[admin_player]\nuid=u7\nname=Иван\n[admin_report]\nid=4\nfrom=Пётр\nabout=Анна\nabout_uid=u8\ntext=лежит\n{rp}"
            ))
        };
        let raised = |l: &Lobby, page: Page| {
            let mut s = opened();
            let m = &mut s.menu.look.player;
            m.admin_player = Some(("u7".into(), "Иван".into()));
            m.report = Some("4".into());
            go(m, page);
            rows(m, l, &l.account.clone().unwrap()).into_iter().find_map(|r| match r.kind {
                Kind::AdminOrder(o, confirm) if o.cmd == "revive" => Some((o.uid, o.arg, o.text, confirm)),
                _ => None,
            })
        };
        let (rp, free) = (status("[rp]\npassport=123456\n"), status(""));
        assert_eq!(raised(&rp, Page::AdminPlayer), Some(("u7".into(), "", String::new(), false)));
        assert_eq!(raised(&rp, Page::AdminReport), Some(("u8".into(), "", String::new(), false)));
        assert_eq!((raised(&free, Page::AdminPlayer), raised(&free, Page::AdminReport)), (None, None));
    }

    #[test]
    fn rp_elections_tests_applications_and_arrests() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let pages = |s: &State, l: &Lobby| list(s, l).iter().filter_map(|r| if let Kind::Go(p) = r.kind { Some(p) } else { None }).collect::<Vec<_>>();
        for p in [Page::Election, Page::Exam, Page::Arrest, Page::Lawyer, Page::Suspects] {
            assert!(!pages(&s, &l).contains(&p), "{p:?} hidden on a server without it");
        }
        let money_head = list(&s, &l).into_iter().find(|r| r.kind == Kind::Go(Page::Money)).unwrap().head;
        assert_eq!(money_head.as_deref(), Some(t("rp.group")));
        // Held, at a test, at a faction's point: first in the RP group, under its heading.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.arrest = linkomods::RpArrest { state: "held".into(), by: "Офицер".into(), left_s: Some(300), term_s: Some(900), bail: Some(2000), ..Default::default() };
            rp.charges = vec![linkomods::RpCharge { code: "11".into(), title: "Угон".into(), term_s: Some(600), fine: Some(500), ..Default::default() }];
            rp.exam = linkomods::RpExam { kind: "car".into(), title: "Права".into(), price: Some(100), state: "ready".into(), total: 10, need: 8, ..Default::default() };
            rp.apply_at = "police".into();
            rp.apply_title = "Полиция".into();
        }
        let now = list(&s, &l);
        assert_eq!(now[0].kind, Kind::Go(Page::Arrest));
        assert_eq!(now[0].head.as_deref(), Some(t("rp.group")));
        assert_eq!(now[0].value, left_text(300));
        assert_eq!(now[1].kind, Kind::Go(Page::Exam));
        assert!(matches!(&now[2].kind, Kind::WriteTo(Write::Apply { faction, .. }) if faction == "police"));
        assert_eq!(now.iter().find(|r| r.kind == Kind::Go(Page::Money)).unwrap().head, None);
        l.rp.as_mut().unwrap().applied = "police".into();
        assert!(list(&s, &l)[2].dim && list(&s, &l)[2].kind == Kind::Info, "applied: said, not again");
        // The arrest: the lawyer asked for, silence, the bail for $ pressed twice.
        go(&mut s.menu.look.player, Page::Arrest);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| r.label == "Угон"));
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_lawyer_ask", .. })));
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_silent", keys, .. } if keys == &vec![("on", "1".to_owned())]) && r.toggle == Some(false)));
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_bail_pay", cost: true, .. })));
        l.rp.as_mut().unwrap().arrest.lawyer_state = "coming".into();
        assert!(!list(&s, &l).iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_lawyer_ask", .. })));
        // The test: ready → start for $ (twice); asking → the question in lines, the answers.
        go(&mut s.menu.look.player, Page::Exam);
        assert!(list(&s, &l).iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_exam_start", cost: true, keys, .. } if keys == &vec![("kind", "car".to_owned())])));
        {
            let rp = l.rp.as_mut().unwrap();
            rp.exam.state = "asking".into();
            rp.exam.q = 2;
            rp.exam.question = "Что делать на красный свет светофора, если впереди нет ни одной машины и пешеходов тоже нет?".into();
            rp.exam_answers = vec![linkomods::RpExamAnswer { id: "a".into(), text: "Стоять".into() }, linkomods::RpExamAnswer { id: "b".into(), text: "Ехать".into() }];
        }
        let now = list(&s, &l);
        assert_eq!(now[0].head, Some(tf("rp.exam.progress", &[&2, &10])));
        assert!(now.iter().any(|r| r.kind == Kind::Info && r.label.starts_with("Что") && r.label.ends_with("нет?")), "the question whole: the painter breaks its lines");
        let answers: Vec<(String, String)> = now
            .iter()
            .filter_map(|r| if let Kind::RpAct { cmd: "rp_exam_answer", keys, .. } = &r.kind { Some((r.value.clone(), keys[1].1.clone())) } else { None })
            .collect();
        assert_eq!(answers, vec![("A".to_owned(), "a".to_owned()), ("B".to_owned(), "b".to_owned())]);
        // Elections: vote (twice), not for oneself; the mayor's panel within the bounds.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.election = linkomods::RpElection { stage: "vote".into(), left_s: Some(4000), fee: Some(5000), mayor: true, tax: Some(15), tax_min: Some(0), tax_max: Some(15), ..Default::default() };
            rp.candidates = vec![
                linkomods::RpCandidate { id: "c1".into(), name: "Ия".into(), program: "Дороги".into(), votes: None, me: false },
                linkomods::RpCandidate { id: "c2".into(), name: "Я".into(), program: "Парки".into(), votes: None, me: true },
            ];
        }
        go(&mut s.menu.look.player, Page::Main);
        let row_e = list(&s, &l).into_iter().find(|r| r.kind == Kind::Go(Page::Election)).unwrap();
        assert_eq!(row_e.value, format!("{} · {}", t("rp.elect.stage.vote"), left_text(4000)));
        go(&mut s.menu.look.player, Page::Election);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| r.kind == Kind::Go(Page::Mayor)));
        let votes: Vec<&str> = now.iter().filter_map(|r| if let Kind::RpAct { cmd: "rp_elect_vote", keys, cost: true, .. } = &r.kind { Some(keys[0].1.as_str()) } else { None }).collect();
        assert_eq!(votes, vec!["c1"]);
        {
            let e = &mut l.rp.as_mut().unwrap().election;
            e.me = "voted".into();
            e.vote = "c1".into();
        }
        let now = list(&s, &l);
        assert!(!now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_elect_vote", .. })));
        assert!(now.iter().any(|r| r.label == "Ия" && r.value == t("rp.elect.your_vote")));
        l.rp.as_mut().unwrap().election.stage = "nominate".into();
        assert!(list(&s, &l).iter().any(|r| r.kind == Kind::WriteTo(Write::Program) && r.value == format!("$ {}", grouped(5000))));
        go(&mut s.menu.look.player, Page::Mayor);
        let taxes: Vec<String> = list(&s, &l).iter().filter_map(|r| if let Kind::RpAct { cmd: "rp_mayor_tax", keys, .. } = &r.kind { Some(keys[0].1.clone()) } else { None }).collect();
        assert_eq!(taxes, vec!["14"], "not past tax_max");
        assert_eq!(write_order(&Write::Chief, "12 34 56").unwrap().1, vec![("passport", "123456".to_owned())]);
        assert!(write_order(&Write::Chief, "1234").is_err());
        assert_eq!(write_order(&Write::Program, "чистые улицы").unwrap(), ("rp_elect_nominate", vec![("program", "Чистые улицы".to_owned())], t("rp.elect.nominated").to_owned()));
        // The form's last line sends the three.
        let apply = Write::Apply { faction: "police".into(), dept: String::new(), title: "Полиция".into(), step: 2, why: "Хочу служить".into(), exp: String::new() };
        let keys = vec![("faction", "police".to_owned()), ("text", "Хочу служить".to_owned()), ("exp", String::new()), ("hours", "3 часа".to_owned())];
        assert_eq!(write_order(&apply, "3 часа").unwrap().1, keys);
        // Typing goes back where it came from.
        s.menu.look.player.write = Some(Write::Announce);
        go(&mut s.menu.look.player, Page::Write);
        assert_eq!(back_page(&mut s), Page::Mayor);
        // Applications for a leader: accept, reject.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.faction = linkomods::RpFaction { id: "police".into(), title: "Полиция".into(), rank: 4, ..Default::default() };
            rp.applications = vec![linkomods::RpApplication { id: "9".into(), name: "Пётр".into(), passport: "444444".into(), text: "Хочу служить".into(), at: 5, ..Default::default() }];
        }
        go(&mut s.menu.look.player, Page::Faction);
        assert!(list(&s, &l).iter().any(|r| r.kind == Kind::Go(Page::Applications)));
        go(&mut s.menu.look.player, Page::Applications);
        let pick = list(&s, &l)[0].kind.clone();
        assert!(matches!(&pick, Kind::ApplicationPick(x) if x.id == "9"));
        choose(&mut s, pick, &a);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_application_accept", keys, .. } if keys == &vec![("id", "9".to_owned())])));
        assert!(now.iter().any(|r| r.kind == Kind::WriteTo(Write::Reject { id: "9".into(), name: "Пётр".into() })));
        // The lawyer: an open call to take; one taken: bail and a shorter term.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.lawyer = true;
            rp.lawyer_calls = vec![linkomods::RpLawyerCall { id: "3".into(), name: "Пётр".into(), passport: "444444".into(), charges: "Угон".into(), term_s: Some(600), bail: Some(2000), dist_m: Some(80), mine: false }];
        }
        s.menu.look.player.lawyer_call = Some(l.rp.as_ref().unwrap().lawyer_calls[0].clone());
        go(&mut s.menu.look.player, Page::LawyerCall);
        assert!(list(&s, &l).iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_lawyer_accept", .. })));
        l.rp.as_mut().unwrap().lawyer_calls[0].mine = true;
        let now = list(&s, &l);
        assert!(!now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_lawyer_accept", .. })), "taken since: the status's word");
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_lawyer_bail", .. })));
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_lawyer_reduce", .. })));
        // The police: a suspect's case; book only with a charge picked.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.suspects = vec![linkomods::RpSuspect { uid: "12".into(), name: "Пётр".into(), passport: "444444".into(), stars: 3, reason: "Угон".into(), dist_m: Some(4), held: true, ..Default::default() }];
            rp.charge_kinds = vec![
                linkomods::RpCharge { code: "11".into(), title: "Угон".into(), term_s: Some(600), fine: None, ..Default::default() },
                linkomods::RpCharge { code: "12".into(), title: "Побег".into(), term_s: Some(300), fine: None, ..Default::default() },
            ];
        }
        go(&mut s.menu.look.player, Page::Main);
        let case_row = list(&s, &l).into_iter().find(|r| r.kind == Kind::Go(Page::Suspects)).unwrap();
        choose(&mut s, case_row.kind, &a);
        let x = list(&s, &l)[0].kind.clone();
        assert!(matches!(&x, Kind::SuspectPick(x) if x.uid == "12"));
        choose(&mut s, x, &a);
        assert_eq!(s.menu.look.player.page, Page::Case);
        let book = |s: &State| list(s, &l).into_iter().find(|r| r.label == t("rp.case.book")).unwrap();
        assert!(book(&s).dim && book(&s).kind == Kind::Info);
        choose(&mut s, Kind::ChargeToggle("12".into()), &a);
        choose(&mut s, Kind::ChargeToggle("11".into()), &a);
        assert!(matches!(&book(&s).kind, Kind::RpAct { cmd: "rp_case_book", keys, .. } if keys == &vec![("uid", "12".to_owned()), ("charges", "11,12".to_owned())]));
        choose(&mut s, Kind::ChargeToggle("12".into()), &a);
        assert!(matches!(&book(&s).kind, Kind::RpAct { keys, .. } if keys[1].1 == "11"));
        assert!(list(&s, &l).iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_case_release", .. })));
        // Every new page paints.
        for page in [Page::Election, Page::Mayor, Page::Exam, Page::Applications, Page::Application, Page::Arrest, Page::Lawyer, Page::LawyerCall, Page::Suspects, Page::Case] {
            go(&mut s.menu.look.player, page);
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{page:?}");
        }
        assert_eq!((left_text(3700), left_text(-5)), (tf("rp.time.hm", &[&1, &1]), tf("rp.time.ms", &[&0, &0])));
        assert_eq!(paragraphs("Одно. Два слова."), vec!["Одно. Два слова."], "the painter breaks the lines");
        let long = "Предложение ровно в сорок пять знаков длиной. ".repeat(6);
        assert_eq!(paragraphs(&long).len(), 2, "a long text scrolls by whole sentences");
        assert!(paragraphs(&long)[0].ends_with("длиной."));
        assert!(paragraphs(&"слово ".repeat(100)).iter().all(|p| p.chars().count() <= 240));
    }

    #[test]
    fn rp_careers_services_and_the_application_with_an_interview() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let place = |id: &str, kind: &str, d: i64| linkomods::RpPlace { id: id.into(), kind: kind.into(), name: format!("Место {id}"), dist_m: Some(d), ..Default::default() };
        let service = |id: &str, faction: &str, place: &str, open: bool, duty: i64| linkomods::RpService {
            id: id.into(),
            dept: if faction == "police" { id.into() } else { String::new() },
            title: format!("Служба {id}"),
            faction: faction.into(),
            place: place.into(),
            station: if place.is_empty() { String::new() } else { format!("Место {place}") },
            area: "Вайс-Сити".into(),
            about: "О службе".into(),
            needs: "Лицензия; заявление и собеседование".into(),
            rank: if open { "Кадет".into() } else { String::new() },
            on_duty: open.then_some(duty),
            members: open.then_some(duty + 1),
            open,
            ..Default::default()
        };
        // Nothing of it from the server: no rows.
        let main = list(&s, &l);
        assert!(!main.iter().any(|r| matches!(r.kind, Kind::Go(Page::Careers | Page::Services | Page::MyApply))));
        {
            let rp = l.rp.as_mut().unwrap();
            rp.careers = vec![
                linkomods::RpCareer { id: "courier".into(), title: "Курьер".into(), what: "Возите заказы".into(), pay: "$100 за заказ".into(), needs: "Ничего".into(), first: "Возьмите смену".into(), place_kind: "courier".into(), place: "courier_far".into(), open: true, ..Default::default() },
                linkomods::RpCareer {
                    id: "police".into(),
                    title: "Полиция".into(),
                    what: "Патрули".into(),
                    pay: "$500 за 15 мин".into(),
                    needs: "Тест".into(),
                    first: "Сдайте тест".into(),
                    place: "exam_police".into(),
                    then: "Подайте заявление".into(),
                    then_place: "apply_police".into(),
                    exam: "police".into(),
                    service: "vcpd".into(),
                    open: true,
                    ..Default::default()
                },
            ];
            // The police's departments share a faction: its on duty counted once.
            rp.services = vec![service("vcpd", "police", "vcpd_tequesta", true, 2), service("vbpd", "police", "vbpd_ocean", true, 2), service("fire", "fire", "", false, 0)];
            rp.places = vec![place("courier_far", "courier", 900), place("courier_near", "courier", 50), place("exam_police", "exam", 20), place("apply_police", "apply", 20), place("vcpd_tequesta", "police", 30)];
        }
        // A newcomer: «Кем быть» right after the papers, «Службы» with who is on duty.
        let main = list(&s, &l);
        let at = main.iter().position(|r| r.kind == Kind::Go(Page::Documents)).unwrap();
        assert_eq!(main[at + 1].kind, Kind::Go(Page::Careers));
        assert_eq!(main[at + 1].value_tone, Some(ACCENT_FG));
        let services_row = main.iter().find(|r| r.kind == Kind::Go(Page::Services)).unwrap();
        assert_eq!(services_row.value, tf("rp.services.on_duty", &[&2]));
        // One with a home: «Кем быть» lower, beside «Как играть».
        l.rp.as_mut().unwrap().home.id = "motel".into();
        let main = list(&s, &l);
        let at = main.iter().position(|r| r.kind == Kind::Go(Page::Careers)).unwrap();
        assert_eq!(main[at + 1].kind, Kind::Go(Page::HowTo));
        l.rp.as_mut().unwrap().home.id.clear();

        // A path without a test: its first step marked at the nearest place of its kind.
        choose(&mut s, Kind::Go(Page::Careers), &a);
        let courier = list(&s, &l)[0].kind.clone();
        choose(&mut s, courier, &a);
        assert_eq!(s.menu.look.player.page, Page::Career);
        let marks = |s: &State, l: &Lobby| {
            list(s, l).iter().filter_map(|r| if let Kind::RpAct { cmd: "rp_mark", keys, .. } = &r.kind { Some(keys.clone()) } else { None }).collect::<Vec<_>>()
        };
        assert_eq!(marks(&s, &l), vec![vec![("what", "place".to_owned()), ("id", "courier_near".to_owned())]]);
        assert_eq!(back_page(&mut s), Page::Careers);
        // The police: the test first; with the licence, the application and its place.
        let police = list(&s, &l)[1].kind.clone();
        choose(&mut s, police, &a);
        assert_eq!(marks(&s, &l), vec![vec![("what", "place".to_owned()), ("id", "exam_police".to_owned())]]);
        let applies = |s: &State, l: &Lobby| list(s, l).iter().filter(|r| matches!(&r.kind, Kind::WriteTo(Write::Apply { faction, step: 0, .. }) if faction == "police")).count();
        assert_eq!(applies(&s, &l), 0);
        assert!(list(&s, &l).iter().any(|r| matches!(&r.kind, Kind::ServicePick(x) if x.id == "vcpd")));
        l.rp.as_mut().unwrap().licenses = vec!["police".into()];
        assert_eq!(marks(&s, &l), vec![vec![("what", "place".to_owned()), ("id", "apply_police".to_owned())]]);
        assert_eq!(applies(&s, &l), 1);

        // The catalog: a closed service says so; an open one marks its station and takes an application.
        go(&mut s.menu.look.player, Page::Services);
        let all = list(&s, &l);
        assert_eq!(all.len(), 3);
        assert!(all[2].dim && all[2].value == t("rp.careers.soon"));
        choose(&mut s, all[2].kind.clone(), &a);
        assert!(list(&s, &l).iter().any(|r| r.label == t("rp.service.closed")));
        assert!(marks(&s, &l).is_empty() && applies(&s, &l) == 0);
        go(&mut s.menu.look.player, Page::Services);
        choose(&mut s, all[0].kind.clone(), &a);
        assert_eq!(marks(&s, &l), vec![vec![("what", "place".to_owned()), ("id", "vcpd_tequesta".to_owned())]]);
        assert_eq!(applies(&s, &l), 1);

        // The form: why (not empty), experience (may be), time online; then sent as one.
        let form = list(&s, &l).into_iter().find(|r| matches!(r.kind, Kind::WriteTo(Write::Apply { .. }))).unwrap().kind;
        choose(&mut s, form, &a);
        assert_eq!(s.menu.look.player.page, Page::Write);
        choose(&mut s, Kind::WriteSend, &a);
        assert_eq!(s.menu.note.as_deref(), Some(t("rp.write.empty")));
        s.menu.look.player.search = "хочу служить".into();
        choose(&mut s, Kind::WriteSend, &a);
        assert!(matches!(&s.menu.look.player.write, Some(Write::Apply { step: 1, why, .. }) if why == "Хочу служить"));
        assert!(s.menu.look.player.search.is_empty());
        assert_eq!(list(&s, &l)[0].label, t("rp.apply.q_exp"));
        assert!(!list(&s, &l)[1].dim, "experience may be left empty");
        choose(&mut s, Kind::WriteSend, &a);
        let w = s.menu.look.player.write.clone().unwrap();
        assert!(matches!(&w, Write::Apply { step: 2, exp, .. } if exp.is_empty()));
        let (cmd, keys, _) = write_order(&w, "4 часа").unwrap();
        assert_eq!((cmd, keys[3].clone()), ("rp_faction_apply", ("hours", "4 часа".to_owned())));
        // From a department of the catalog: the department named.
        assert_eq!(keys.get(4), Some(&("dept", "vcpd".to_owned())));

        // Applied: «Моё заявление» with the interview by the player's clock, its place marked, taken back.
        let now = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).unwrap().as_secs();
        {
            let rp = l.rp.as_mut().unwrap();
            rp.applied = "police".into();
            rp.my_apply = linkomods::RpMyApply { title: "Полиция".into(), state: "interview".into(), interview_at: Some(now + 1800), interview_place: "apply_police".into(), interview_place_name: "Приём в полицию".into(), interview_by: "Шеф".into(), ..Default::default() };
        }
        go(&mut s.menu.look.player, Page::Main);
        let mine = list(&s, &l).into_iter().find(|r| r.kind == Kind::Go(Page::MyApply)).unwrap();
        assert_eq!(mine.value, tf("rp.myapply.interview", &[&when(now + 1800)]));
        go(&mut s.menu.look.player, Page::Service);
        assert!(list(&s, &l).iter().any(|r| r.label == t("rp.service.apply") && r.dim && r.reason.as_deref() == Some(t("rp.refused.applied"))));
        go(&mut s.menu.look.player, Page::MyApply);
        assert_eq!(marks(&s, &l), vec![vec![("what", "place".to_owned()), ("id", "apply_police".to_owned())]]);
        assert!(list(&s, &l).iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_application_withdraw", cost: true, .. })));
        // Refused: the reason, for a day.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.applied.clear();
            rp.my_apply = linkomods::RpMyApply { result: "rejected".into(), result_title: "Полиция".into(), result_reason: "Не пришли".into(), result_at: Some(now), ..Default::default() };
        }
        assert!(list(&s, &l).iter().any(|r| r.label == "Не пришли" && r.head.as_deref() == Some(t("rp.myapply.reason"))));

        // A leader sets the interview: when, then where (the office by default, or the station).
        {
            let rp = l.rp.as_mut().unwrap();
            rp.faction = linkomods::RpFaction { id: "police".into(), title: "Полиция".into(), rank: 4, ..Default::default() };
            let app = linkomods::RpApplication { id: "9".into(), name: "Пётр".into(), passport: "444444".into(), text: "Хочу служить".into(), exp: "Год на другом сервере".into(), hours: "3".into(), via: "catalog".into(), state: "open".into(), at: now, ..Default::default() };
            rp.applications = vec![app];
        }
        go(&mut s.menu.look.player, Page::Applications);
        let pick = list(&s, &l)[0].kind.clone();
        choose(&mut s, pick, &a);
        let page = list(&s, &l);
        assert!(page.iter().any(|r| r.sub == t("rp.apply.via_catalog")));
        assert!(page.iter().any(|r| r.label == "Год на другом сервере"));
        choose(&mut s, Kind::Go(Page::InterviewWhen), &a);
        assert_eq!(list(&s, &l).len(), 5);
        choose(&mut s, Kind::InterviewWhen(30), &a);
        let sends: Vec<Vec<(&str, String)>> = list(&s, &l).iter().filter_map(|r| if let Kind::RpAct { cmd: "rp_application_interview", keys, .. } = &r.kind { Some(keys.clone()) } else { None }).collect();
        assert_eq!(sends, vec![
            vec![("id", "9".to_owned()), ("in_min", "30".to_owned())],
            vec![("id", "9".to_owned()), ("in_min", "30".to_owned()), ("place", "vcpd_tequesta".to_owned())],
        ]);
        assert_eq!(back_page(&mut s), Page::InterviewWhen);
        // Refused with a reason typed.
        assert_eq!(write_order(&Write::Reject { id: "9".into(), name: "Пётр".into() }, "мало опыта").unwrap().1, vec![("id", "9".to_owned()), ("reason", "Мало опыта".to_owned())]);
        // Every new page paints.
        for page in [Page::Careers, Page::Career, Page::Services, Page::Service, Page::MyApply, Page::Application, Page::InterviewWhen, Page::InterviewWhere] {
            go(&mut s.menu.look.player, page);
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{page:?}");
        }
    }

    #[test]
    fn a_places_menu_opens_its_page_and_the_dealer_and_the_convoy() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        s.menu.look.player.open = false;
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        // The one in the file when the game began opens nothing; each new one opens its page.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.open = "bank".into();
            rp.open_seq = 3;
        }
        assert_eq!(asked_page(&mut s, Some(&l)), None);
        assert_eq!(asked_page(&mut s, Some(&l)), None, "the same: nothing");
        {
            let rp = l.rp.as_mut().unwrap();
            rp.open = "car_shop".into();
            rp.open_seq = 4;
        }
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::CarShop));
        l.rp.as_mut().unwrap().open_seq = 5;
        l.rp.as_mut().unwrap().open = "licenses".into();
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Documents));
        l.rp.as_mut().unwrap().open_seq = 6;
        l.rp.as_mut().unwrap().open = "bank".into();
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Money));
        l.rp.as_mut().unwrap().open_seq = 60;
        l.rp.as_mut().unwrap().open = "police".into();
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Police(police::View::Home)), "the tablet's key in the mod");
        l.rp.as_mut().unwrap().open_seq = 61;
        l.rp.as_mut().unwrap().open = "court".into();
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Court));
        l.rp.as_mut().unwrap().open_seq = 7;
        l.rp.as_mut().unwrap().open = "casino".into();
        assert_eq!(asked_page(&mut s, Some(&l)), None, "a menu F10 does not have");
        // Opened at the dealer: the menu and its page; what was seen kept.
        open_at(&mut s, Page::CarShop);
        assert!(s.menu.look.player.open);
        assert_eq!((s.menu.look.player.page, s.menu.look.player.open_seen), (Page::CarShop, Some(7)));
        // The dealer: cars by group, bought for $ (twice); one's cars sold; a full garage buys none.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.cars = vec![
                linkomods::RpCar { model: "sedan".into(), name: "Седан".into(), group: "Седаны".into(), price: 18_000 },
                linkomods::RpCar { model: "suv".into(), name: "Внедорожник".into(), group: "Внедорожники".into(), price: 30_000 },
            ];
            rp.vehicles = vec![linkomods::RpVehicle { id: "7".into(), name: "Пикап".into(), plate: "LA 2".into(), state: "garage".into(), sell_price: Some(9000), ..Default::default() }];
            rp.garage_slots = Some(3);
            rp.garage_used = Some(1);
        }
        let now = list(&s, &l);
        assert_eq!(now[0].head.as_deref(), Some("Седаны"));
        assert!(matches!(&now[0].kind, Kind::RpAct { cmd: "rp_vehicle_buy", cost: true, keys, .. } if keys == &vec![("model", "sedan".to_owned())]));
        assert_eq!(now[0].value, format!("$ {}", grouped(18_000)));
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_vehicle_sell", cost: true, keys, .. } if keys == &vec![("id", "7".to_owned())])));
        l.rp.as_mut().unwrap().garage_used = Some(3);
        assert!(list(&s, &l)[0].dim && list(&s, &l)[0].kind == Kind::Info, "no room");
        // The garage says its places and leads to the dealer.
        go(&mut s.menu.look.player, Page::Garage);
        let now = list(&s, &l);
        assert_eq!(now[0].value, tf("rp.garage.slots_value", &[&3, &3]));
        assert_eq!(now.last().unwrap().kind, Kind::Go(Page::CarShop));
        // The convoy on a suspect's case: lead (a toggle), seat, then take out.
        l.rp.as_mut().unwrap().suspects = vec![linkomods::RpSuspect { uid: "12".into(), name: "Пётр".into(), stars: 2, ..Default::default() }];
        s.menu.look.player.suspect = Some(l.rp.as_ref().unwrap().suspects[0].clone());
        go(&mut s.menu.look.player, Page::Case);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_escort", keys, .. } if keys == &vec![("uid", "12".to_owned()), ("on", "1".to_owned())]) && r.toggle == Some(false)));
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_seat", .. })));
        {
            let x = &mut l.rp.as_mut().unwrap().suspects[0];
            x.escort = true;
            x.seated = true;
        }
        let now = list(&s, &l);
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_escort", keys, .. } if keys[1].1 == "0")));
        assert!(now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_unseat", .. })));
        assert!(!now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_seat", .. })));
        for page in [Page::CarShop, Page::Garage, Page::Case] {
            go(&mut s.menu.look.player, page);
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{page:?}");
        }
    }

    /// A server with businesses: one the city sells, one of another's, one of this player's.
    fn biz_lobby() -> Lobby {
        let mut l = rp_lobby();
        let rp = l.rp.as_mut().unwrap();
        rp.business = true;
        rp.biz = vec![
            linkomods::RpBiz { id: "b1".into(), name: "24/7 у пляжа".into(), btype: "shop".into(), area: "Пляж".into(), price: 500_000, tax_day: Some(1500), open: true, dist_m: Some(300), ..Default::default() },
            linkomods::RpBiz { id: "b2".into(), name: "Бар «Якорь»".into(), btype: "bar".into(), price: 300_000, owned: true, owner: "Ольга Белова".into(), open: false, ..Default::default() },
            linkomods::RpBiz { id: "b3".into(), name: "Мастерская".into(), btype: "workshop".into(), price: 400_000, owned: true, owner: "Иван Петров".into(), open: true, mine: "owner".into(), ..Default::default() },
        ];
        l
    }

    /// The row's order to the mod: its name, its keys, and whether it is pressed twice.
    fn order(r: &Row) -> Option<(&'static str, Vec<(&'static str, String)>, bool)> {
        if let Kind::RpAct { cmd, keys, cost, .. } = &r.kind { Some((*cmd, keys.clone(), *cost)) } else { None }
    }

    /// The rows' orders named `cmd`.
    fn orders(list: &[Row], cmd: &str) -> Vec<(Vec<(&'static str, String)>, bool)> {
        list.iter().filter_map(order).filter(|o| o.0 == cmd).map(|o| (o.1, o.2)).collect()
    }

    fn keys(pairs: &[(&'static str, &str)]) -> Vec<(&'static str, String)> {
        pairs.iter().map(|(k, v)| (*k, (*v).to_owned())).collect()
    }

    #[test]
    fn rp_businesses_show_only_where_the_server_has_them_and_each_page_asks_for_its_list() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let pages = |s: &State, l: &Lobby| list(s, l).iter().filter_map(|r| if let Kind::Go(p) = r.kind { Some(p) } else { None }).collect::<Vec<_>>();
        let tips = |s: &mut State, l: &Lobby| {
            go(&mut s.menu.look.player, Page::HowTo);
            let labels: Vec<String> = list(s, l).into_iter().map(|r| r.label).collect();
            go(&mut s.menu.look.player, Page::Main);
            labels
        };
        // A server without businesses: no page of theirs, no supplies on «Работа», no tip.
        assert!(!pages(&s, &l).contains(&Page::Businesses) && !pages(&s, &l).contains(&Page::Inventory));
        assert!(pages(&s, &l).contains(&Page::HowTo), "the control: the others are there");
        go(&mut s.menu.look.player, Page::Job);
        assert!(!pages(&s, &l).contains(&Page::Supply));
        assert!(!tips(&mut s, &l).contains(&t("rp.howto.tip_biz").to_owned()));
        // Something carried on such a server is still shown; the businesses are not.
        l.rp.as_mut().unwrap().items = vec![linkomods::RpItem { item: "water".into(), title: "Вода".into(), n: 2, ..Default::default() }];
        assert!(pages(&s, &l).contains(&Page::Inventory) && !pages(&s, &l).contains(&Page::Businesses));
        // `business = 1`: all of them.
        l.rp.as_mut().unwrap().business = true;
        assert!(pages(&s, &l).contains(&Page::Businesses) && pages(&s, &l).contains(&Page::Inventory));
        let inv = list(&s, &l).into_iter().find(|r| r.kind == Kind::Go(Page::Inventory)).unwrap();
        assert_eq!(inv.value, tf("rp.inv.count", &[&2]));
        go(&mut s.menu.look.player, Page::Job);
        assert!(pages(&s, &l).contains(&Page::Supply));
        let labels = tips(&mut s, &l);
        assert!(labels.contains(&t("rp.howto.tip_biz").to_owned()) && labels.contains(&t("rp.howto.tip_biz_own").to_owned()));
        // What each page asks the server for as it opens.
        let m = &mut s.menu.look.player;
        m.biz_id = "b1".into();
        let id = keys(&[("id", "b1")]);
        for (page, want) in [
            (Page::Businesses, Some(("rp_biz_list", Vec::new()))),
            (Page::Business, Some(("rp_biz", id.clone()))),
            (Page::BizManage, Some(("rp_biz_manage", id.clone()))),
            (Page::Inventory, Some(("rp_inventory", Vec::new()))),
            (Page::Supply, Some(("rp_supply_orders", Vec::new()))),
            (Page::Property, Some(("rp_properties", Vec::new()))),
            (Page::Garage, Some(("rp_vehicles", Vec::new()))),
            (Page::CarShop, Some(("rp_car_shop", Vec::new()))),
            (Page::Money, Some(("rp_refresh", Vec::new()))),
            (Page::Main, None),
            (Page::Good, None),
            (Page::BizStaff, None),
        ] {
            assert_eq!(page_ask(m, page), want, "{page:?}");
        }
        // At a sign the mod asked for the card already: F10 asks for none.
        m.biz_id.clear();
        assert_eq!(page_ask(m, Page::Business), None);
        // An empty list asked for a moment ago is loading; then it is the server's «nothing».
        for (page, none) in [
            (Page::Businesses, "rp.biz.none"),
            (Page::Business, "rp.biz.card.none"),
            (Page::BizManage, "rp.biz.manage.none"),
            (Page::Inventory, "rp.inv.none"),
            (Page::Supply, "rp.supply.none"),
        ] {
            l.rp.as_mut().unwrap().items.clear();
            go(&mut s.menu.look.player, page);
            s.menu.look.player.list_asked = Some(Instant::now());
            let r = list(&s, &l).into_iter().next().unwrap();
            assert_eq!((r.label.as_str(), r.dim, r.kind.clone()), (t("rp.list.loading"), true, Kind::Info), "{page:?}");
            s.menu.look.player.list_asked = None;
            assert_eq!(list(&s, &l)[0].label, t(none), "{page:?}");
        }
        // The card a sign opens (`open = biz`), and the kind of place on the RP map.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.open = "biz".into();
            rp.open_seq = 1;
        }
        assert_eq!(asked_page(&mut s, Some(&l)), None, "the one in the file when the game began");
        l.rp.as_mut().unwrap().open_seq = 2;
        assert_eq!(asked_page(&mut s, Some(&l)), Some(Page::Business));
        let kind = |k: &str| place_kind(&linkomods::RpPlace { kind: k.into(), ..Default::default() });
        assert_eq!(kind("business"), t("rp.place.business"));
        assert_eq!(PLACE_KINDS.iter().position(|k| *k == "business"), PLACE_KINDS.iter().position(|k| *k == "shop").map(|at| at + 1));
    }

    #[test]
    fn rp_businesses_list_the_card_its_goods_and_the_robbery() {
        let _g = crate::settings::test_globals();
        let mut l = biz_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        // The list: mine first, then the city's; the price, or my part in it.
        go(&mut s.menu.look.player, Page::Businesses);
        let now = list(&s, &l);
        let picks: Vec<&str> = now.iter().filter_map(|r| if let Kind::BizGo(Page::Business, id) = &r.kind { Some(id.as_str()) } else { None }).collect();
        assert_eq!(picks, vec!["b3", "b1", "b2"]);
        assert_eq!((now[0].head.as_deref(), now[0].value.as_str()), (Some(t("rp.biz.mine")), t("rp.biz.role.owner")));
        assert_eq!((now[1].head.as_deref(), now[1].value.clone()), (Some(t("rp.biz.all")), format!("$ {}", grouped(500_000))));
        let said = [t("rp.biz.type.shop").to_owned(), "Пляж".to_owned(), t("rp.biz.city").to_owned(), tf("rp.give.dist", &[&300])].join(" · ");
        assert_eq!(now[1].sub, said, "the city's: no «open», it always sells");
        assert_eq!(now[2].sub, [t("rp.biz.type.bar"), "Ольга Белова", t("rp.biz.closed")].join(" · "));
        assert!(orders(&now, "rp_biz_shift").is_empty() && orders(&now, "rp_biz_quit").is_empty(), "no job in a business: no block of it");
        // «Работа в бизнесе»: where, the shift's switch, quitting (twice).
        l.rp.as_mut().unwrap().biz_job = linkomods::RpBizJob { id: "b2".into(), name: "Бар «Якорь»".into(), role: "worker".into(), wage: Some(300), shift: false };
        let now = list(&s, &l);
        assert_eq!((now[0].head.as_deref(), now[0].value.as_str(), now[0].sub.clone()), (Some(t("rp.biz.job")), t("rp.biz.role.worker"), tf("rp.biz.wage_value", &[&grouped(300)])));
        assert_eq!(orders(&now, "rp_biz_shift"), vec![(keys(&[("on", "1")]), false)]);
        assert_eq!(orders(&now, "rp_biz_quit"), vec![(Vec::new(), true)]);
        l.rp.as_mut().unwrap().biz_job.shift = true;
        let now = list(&s, &l);
        assert_eq!(orders(&now, "rp_biz_shift"), vec![(keys(&[("on", "0")]), false)]);
        assert!(now.iter().any(|r| r.toggle == Some(true)));
        l.rp.as_mut().unwrap().biz_job = Default::default();
        // Picked: its page, of that business. Until the card comes, what the list says of it.
        choose(&mut s, Kind::BizGo(Page::Business, "b1".into()), &a);
        assert_eq!((s.menu.look.player.page, s.menu.look.player.biz_id.as_str()), (Page::Business, "b1"));
        let now = list(&s, &l);
        assert_eq!(now[0].head.as_deref(), Some("24/7 у пляжа"));
        assert_eq!(orders(&now, "rp_mark"), vec![(keys(&[("what", "biz"), ("id", "b1")]), false)]);
        assert_eq!(orders(&now, "rp_biz_buy"), vec![(keys(&[("id", "b1")]), true)]);
        assert!(orders(&now, "rp_biz_rob").is_empty(), "not before the card says when it can be robbed");
        // Another business's card is not this one's.
        let goods = vec![
            linkomods::RpBizGood { good: "water".into(), title: "Вода".into(), price: 50, base: Some(50), stock: None, city: true, effect: "item".into(), needs: String::new() },
            linkomods::RpBizGood { good: "nitro1".into(), title: "Нитро".into(), price: 8000, effect: "nitro".into(), needs: "vehicle".into(), ..Default::default() },
            linkomods::RpBizGood { good: "pistol".into(), title: "Пистолет".into(), price: 2000, stock: Some(7), effect: "weapon".into(), needs: "weapon_license".into(), ..Default::default() },
            linkomods::RpBizGood { good: "ammo".into(), title: "Патроны".into(), price: 2000, stock: Some(7), effect: "ammo".into(), ..Default::default() },
            linkomods::RpBizGood { good: "car".into(), title: "Машины".into(), price: 110, effect: "car".into(), ..Default::default() },
        ];
        {
            let rp = l.rp.as_mut().unwrap();
            rp.biz_card = Some(linkomods::RpBizCard { id: "b2".into(), name: "Бар «Якорь»".into(), owned: true, ..Default::default() });
            rp.biz_goods = goods.clone();
        }
        assert!(!list(&s, &l).iter().any(|r| matches!(r.kind, Kind::BizGo(Page::Good, _))), "its goods are not shown under b1");
        // This one's: the goods; the city's shop says nothing of a store.
        l.rp.as_mut().unwrap().biz_card = Some(linkomods::RpBizCard { id: "b1".into(), name: "24/7 у пляжа".into(), btype: "shop".into(), price: Some(500_000), open: true, ..Default::default() });
        let now = list(&s, &l);
        let water = now.iter().find(|r| r.kind == Kind::BizGo(Page::Good, "water".into())).unwrap();
        assert_eq!((water.value.clone(), water.sub.as_str()), (format!("$ {}", grouped(50)), ""));
        let cars = now.iter().find(|r| r.label == "Машины").unwrap();
        assert_eq!((cars.kind.clone(), cars.value.as_str()), (Kind::Go(Page::CarShop), "110 %"), "a dealer's cars: its own page, the price in percent");
        assert_eq!(orders(&now, "rp_biz_buy"), vec![(keys(&[("id", "b1")]), true)]);
        assert!(!now.iter().any(|r| matches!(r.kind, Kind::BizGo(Page::BizManage, _))));
        // The robbery at the bottom, pressed twice; not yet: when; under way: the countdown.
        assert_eq!(order(now.last().unwrap()), Some(("rp_biz_rob", keys(&[("id", "b1")]), true)));
        l.rp.as_mut().unwrap().biz_card.as_mut().unwrap().rob_ready_s = Some(120);
        let now = list(&s, &l);
        let last = now.last().unwrap();
        assert_eq!((last.kind.clone(), last.dim, last.value.clone()), (Kind::Info, true, tf("rp.biz.rob.in", &[&left_text(120)])));
        {
            let rp = l.rp.as_mut().unwrap();
            rp.biz_card.as_mut().unwrap().rob_ready_s = None;
            rp.biz_rob = "b1".into();
            rp.biz_rob_left_s = Some(40);
        }
        let now = list(&s, &l);
        let last = now.last().unwrap();
        assert_eq!((last.label.as_str(), last.value.clone(), last.kind.clone()), (t("rp.biz.rob.going"), left_text(40), Kind::Info));
        assert!(orders(&now, "rp_biz_rob").is_empty());
        go(&mut s.menu.look.player, Page::Businesses);
        assert_eq!(list(&s, &l)[0].label, t("rp.biz.rob.going"), "and on top of the list");
        {
            let rp = l.rp.as_mut().unwrap();
            rp.biz_rob.clear();
            rp.biz_rob_left_s = None;
        }
        // An owner's business: what the store holds, «под заказ у города» once it ran out.
        {
            let rp = l.rp.as_mut().unwrap();
            rp.biz_card = Some(linkomods::RpBizCard { id: "b2".into(), name: "Бар «Якорь»".into(), btype: "bar".into(), owned: true, owner: "Ольга Белова".into(), open: true, ..Default::default() });
        }
        choose(&mut s, Kind::BizGo(Page::Business, "b2".into()), &a);
        let now = list(&s, &l);
        assert!(orders(&now, "rp_biz_buy").is_empty(), "it has an owner");
        assert_eq!(now.iter().find(|r| r.label == "Вода").unwrap().sub, t("rp.biz.good.to_order"));
        assert_eq!(now.iter().find(|r| r.label == "Патроны").unwrap().sub, tf("rp.biz.good.stock", &[&7]));
        // A good that is carried or shot: 1, 5, 10 of what the store holds; a dear purchase twice.
        choose(&mut s, Kind::BizGo(Page::Good, "ammo".into()), &a);
        assert_eq!((s.menu.look.player.page, s.menu.look.player.biz_item.as_str(), s.menu.look.player.biz_id.as_str()), (Page::Good, "ammo", "b2"));
        let buy = |qty: &str| keys(&[("id", "b2"), ("good", "ammo"), ("qty", qty)]);
        assert_eq!(orders(&list(&s, &l), "rp_goods_buy"), vec![(buy("1"), false), (buy("5"), true)], "7 in the store: not 10; $ 10 000 asks again");
        l.rp.as_mut().unwrap().biz_goods[3].stock = Some(0);
        assert!(orders(&list(&s, &l), "rp_goods_buy").is_empty(), "none left");
        // To order from the city: no store to run out of.
        choose(&mut s, Kind::BizGo(Page::Good, "water".into()), &a);
        assert_eq!(orders(&list(&s, &l), "rp_goods_buy").len(), 3);
        // For a vehicle: one of mine that is out of the garage.
        choose(&mut s, Kind::BizGo(Page::Good, "nitro1".into()), &a);
        let now = list(&s, &l);
        assert!(orders(&now, "rp_goods_buy").is_empty());
        assert_eq!(orders(&now, "rp_vehicles"), vec![(Vec::new(), false)]);
        assert!(now.iter().any(|r| r.label == t("rp.biz.good.no_vehicle")));
        l.rp.as_mut().unwrap().vehicles = vec![
            linkomods::RpVehicle { id: "7".into(), name: "Седан".into(), state: "garage".into(), ..Default::default() },
            linkomods::RpVehicle { id: "9".into(), name: "Купе".into(), plate: "LA 3".into(), state: "out".into(), ..Default::default() },
        ];
        let now = list(&s, &l);
        assert_eq!(orders(&now, "rp_goods_buy"), vec![(keys(&[("id", "b2"), ("good", "nitro1"), ("qty", "1"), ("vehicle", "9")]), true)]);
        // With a weapon licence only.
        choose(&mut s, Kind::BizGo(Page::Good, "pistol".into()), &a);
        let now = list(&s, &l);
        assert!(orders(&now, "rp_goods_buy").is_empty());
        assert!(now.iter().any(|r| r.dim && r.reason.as_deref() == Some(t("rp.biz.good.no_license"))));
        l.rp.as_mut().unwrap().licenses = vec!["car".into(), "weapon".into()];
        assert_eq!(orders(&list(&s, &l), "rp_goods_buy"), vec![(keys(&[("id", "b2"), ("good", "pistol"), ("qty", "1")]), false)], "a weapon: one, no vehicle named");
        // Where I own or manage: «Управление», and no robbing my own.
        assert_eq!(back_page(&mut s), Page::Business);
        assert_eq!(back_page(&mut s), Page::Businesses);
        l.rp.as_mut().unwrap().biz_card = Some(linkomods::RpBizCard { id: "b3".into(), name: "Мастерская".into(), btype: "workshop".into(), owned: true, open: true, mine: "owner".into(), ..Default::default() });
        choose(&mut s, Kind::BizGo(Page::Business, "b3".into()), &a);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| r.kind == Kind::BizGo(Page::BizManage, "b3".into())));
        assert!(orders(&now, "rp_biz_rob").is_empty() && orders(&now, "rp_biz_buy").is_empty());
        l.rp.as_mut().unwrap().biz_card.as_mut().unwrap().mine = "worker".into();
        let now = list(&s, &l);
        assert!(!now.iter().any(|r| matches!(r.kind, Kind::BizGo(Page::BizManage, _))), "a worker manages nothing");
        assert!(orders(&now, "rp_biz_rob").is_empty(), "nor robs where they work");
        // The card a sign opened is of no list: back to the first page.
        choose(&mut s, Kind::Go(Page::Business), &a);
        assert_eq!(s.menu.look.player.biz_id, "");
        assert_eq!(list(&s, &l)[0].head.as_deref(), Some("Мастерская"), "whatever card the server sent");
        assert_eq!(back_page(&mut s), Page::Main);
        for page in [Page::Businesses, Page::Business, Page::Good] {
            go(&mut s.menu.look.player, page);
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{page:?}");
        }
    }

    #[test]
    fn rp_a_business_is_managed_its_money_store_staff_and_journal() {
        let _g = crate::settings::test_globals();
        let mut l = biz_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let moves = |list: &[Row]| list.iter().filter_map(|r| if let Kind::BizMoney(mv) = r.kind { Some(mv) } else { None }).collect::<Vec<_>>();
        {
            let rp = l.rp.as_mut().unwrap();
            rp.biz_manage = Some(linkomods::RpBizManage {
                id: "b3".into(),
                name: "Мастерская".into(),
                btype: "workshop".into(),
                role: "owner".into(),
                open: true,
                sell_price: Some(260_000),
                till: Some(3000),
                account: Some(12_000),
                loan: Some(5000),
                loan_max: Some(50_000),
                tax_day: Some(1200),
                tax_left_s: Some(2 * 86_400),
                cap: Some(100),
                wage_manager: Some(450),
                wage_worker: Some(0),
                day: linkomods::RpBizStats { sales: Some(4), revenue: Some(900), spent: Some(300) },
                ..Default::default()
            });
            rp.biz_stock = vec![linkomods::RpBizStock { good: "repair".into(), title: "Ремонт".into(), cost: Some(50), base: Some(100), min: Some(70), max: Some(150), price: 100, stock: 40, incoming: 10 }];
            rp.biz_upgrades = vec![
                linkomods::RpBizUpgrade { what: "security".into(), title: "Охрана".into(), level: 0, max: 2, cost: Some(15_000) },
                linkomods::RpBizUpgrade { what: "storage".into(), title: "Склад".into(), level: 2, max: 2, cost: None },
            ];
            rp.biz_staff = vec![
                linkomods::RpBizStaff { passport: "222222".into(), name: "Анна Смирнова".into(), role: "manager".into(), wage: Some(450), on_shift: true, online: true },
                linkomods::RpBizStaff { passport: "333333".into(), name: "Пётр Иванов".into(), role: "worker".into(), wage: Some(0), on_shift: false, online: false },
            ];
            rp.biz_orders = vec![linkomods::RpBizOrder { id: "o1".into(), state: "taken".into(), text: "Ремонт × 10".into(), cost: Some(500), fee: Some(230), age_s: Some(90), by: "Олег".into() }];
            rp.biz_log = vec![
                linkomods::RpBizLog { at: 100, kind: "sale".into(), who: "Олег".into(), text: "Продажа: Ремонт".into(), amount: Some(100) },
                linkomods::RpBizLog { at: 300, kind: "tax".into(), who: String::new(), text: "Налог".into(), amount: Some(-1200) },
            ];
        }
        // Another business than the one managed: nothing of it.
        choose(&mut s, Kind::BizGo(Page::BizManage, "b1".into()), &a);
        let now = list(&s, &l);
        assert_eq!((now.len(), now[0].label.as_str()), (1, t("rp.biz.manage.none")));
        // The owner's: shut and open, the money and its moves, the store, upgrades, selling.
        choose(&mut s, Kind::BizGo(Page::BizManage, "b3".into()), &a);
        let now = list(&s, &l);
        assert_eq!(orders(&now, "rp_biz_open"), vec![(keys(&[("id", "b3"), ("open", "0")]), false)]);
        assert_eq!(moves(&now), vec![BizMove::Collect, BizMove::Deposit, BizMove::Withdraw, BizMove::Loan, BizMove::Repay]);
        let value = |label: &str| now.iter().find(|r| r.label == label).map(|r| r.value.clone());
        assert_eq!(value(t("rp.biz.till")), Some(format!("$ {}", grouped(3000))));
        assert_eq!(value(t("rp.biz.account")), Some(format!("$ {}", grouped(12_000))));
        assert_eq!(value(t("rp.biz.loan.now")), Some(format!("$ {}", grouped(5000))));
        let tax = now.iter().find(|r| r.label == t("rp.property.tax_day")).unwrap();
        assert_eq!((tax.value.clone(), tax.sub.clone()), (format!("$ {}", grouped(1200)), tf("rp.property.paid_for", &[&days_hours(2 * 86_400)])));
        assert!(now.iter().any(|r| r.label == t("rp.biz.unstaffed")), "open with nobody on shift");
        let good = now.iter().find(|r| r.kind == Kind::BizGo(Page::BizGood, "repair".into())).unwrap();
        assert_eq!(good.sub, [tf("rp.biz.good.stock", &[&40]), tf("rp.biz.stock.incoming", &[&10])].join(" · "));
        assert!(now.iter().any(|r| r.label == "Ремонт × 10" && r.sub.starts_with(&tf("rp.biz.order.taken_by", &[&"Олег"]))));
        assert_eq!(orders(&now, "rp_biz_upgrade"), vec![(keys(&[("id", "b3"), ("what", "security")]), true)], "the full one is not bought");
        let day = now.iter().find(|r| r.label == t("rp.biz.stats.day")).unwrap();
        assert_eq!((day.value.clone(), day.sub.clone()), (format!("$ {}", grouped(900)), tf("rp.biz.stats.sub", &[&4, &grouped(300)])));
        assert!(!now.iter().any(|r| r.label == t("rp.biz.stats.week")), "the week the server did not send");
        assert_eq!(orders(&now, "rp_biz_sell"), vec![(keys(&[("id", "b3")]), true)]);
        assert_eq!(now.iter().find(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_biz_sell", .. })).unwrap().value, format!("$ {}", grouped(260_000)));
        // Tax owed: nothing is taken off the account.
        l.rp.as_mut().unwrap().biz_manage.as_mut().unwrap().tax_due = Some(500);
        let now = list(&s, &l);
        assert!(!moves(&now).contains(&BizMove::Withdraw) && moves(&now).contains(&BizMove::Deposit));
        assert!(now.iter().any(|r| r.label == t("rp.biz.withdraw") && r.dim && r.reason.as_deref() == Some(t("rp.refused.tax_due"))));
        assert_eq!(now.iter().find(|r| r.label == t("rp.property.tax_day")).unwrap().sub, tf("rp.property.debt", &[&grouped(500)]));
        l.rp.as_mut().unwrap().biz_manage.as_mut().unwrap().tax_due = None;
        // The amounts of each move: the presets it covers and all of it; a loan and a
        // withdrawal are pressed twice.
        let amounts_of = |s: &mut State, l: &Lobby, mv: BizMove| {
            choose(s, Kind::BizMoney(mv), &a);
            assert_eq!(s.menu.look.player.page, Page::BizAmount);
            let now = list(s, l);
            let out: Vec<(String, bool)> = orders(&now, mv.cmd()).into_iter().map(|(k, twice)| (format!("{}={} {}={}", k[0].0, k[0].1, k[1].0, k[1].1), twice)).collect();
            assert_eq!(now.iter().filter(|r| matches!(r.kind, Kind::RpAct { .. })).count(), out.len(), "{mv:?}: no other order on the page");
            assert_eq!(back_page(s), Page::BizManage);
            out
        };
        let want = |sums: &[i64], twice: bool| sums.iter().map(|x| (format!("id=b3 amount={x}"), twice)).collect::<Vec<_>>();
        assert_eq!(BizMove::Collect.cmd(), "rp_biz_collect");
        assert_eq!(amounts_of(&mut s, &l, BizMove::Collect), want(&[1000, 3000], false), "the till's 3 000");
        assert_eq!((BizMove::Deposit.cmd(), amounts_of(&mut s, &l, BizMove::Deposit)), ("rp_biz_deposit", want(&[1000, 5000, 20_000, 45_000], false)), "my bank's 45 000");
        assert_eq!((BizMove::Withdraw.cmd(), amounts_of(&mut s, &l, BizMove::Withdraw)), ("rp_biz_withdraw", want(&[1000, 5000, 12_000], true)), "the account's 12 000");
        assert_eq!((BizMove::Loan.cmd(), amounts_of(&mut s, &l, BizMove::Loan)), ("rp_biz_loan", want(&[1000, 5000, 20_000, 45_000], true)), "50 000 less the 5 000 owed");
        assert_eq!((BizMove::Repay.cmd(), amounts_of(&mut s, &l, BizMove::Repay)), ("rp_biz_repay", want(&[1000, 5000], false)), "the loan, the account covers it");
        l.rp.as_mut().unwrap().biz_manage.as_mut().unwrap().till = Some(0);
        assert!(amounts_of(&mut s, &l, BizMove::Collect).is_empty(), "an empty till");
        // A good of the store: the price a twentieth of the base down and up inside the bounds,
        // orders for what room the store has, by a trucker and express.
        choose(&mut s, Kind::BizGo(Page::BizGood, "repair".into()), &a);
        let price = |p: &str| keys(&[("id", "b3"), ("good", "repair"), ("price", p)]);
        assert_eq!(orders(&list(&s, &l), "rp_biz_price"), vec![(price("95"), false), (price("105"), false)]);
        let order_of = |qty: &str, express: &str| (keys(&[("id", "b3"), ("good", "repair"), ("qty", qty), ("express", express)]), false);
        let want: Vec<_> = [("10", "0"), ("25", "0"), ("50", "0"), ("10", "1"), ("25", "1"), ("50", "1")].into_iter().map(|(q, e)| order_of(q, e)).collect();
        assert_eq!(orders(&list(&s, &l), "rp_biz_order"), want, "room for 100 − 40 − 10");
        {
            let st = &mut l.rp.as_mut().unwrap().biz_stock[0];
            st.price = 70;
            st.stock = 83;
        }
        assert_eq!(orders(&list(&s, &l), "rp_biz_price"), vec![(price("75"), false), (price("100"), false)], "at the least: up, and back to the base");
        assert_eq!(orders(&list(&s, &l), "rp_biz_order"), vec![order_of("7", "0"), order_of("7", "1")], "what fills the store");
        l.rp.as_mut().unwrap().biz_stock[0].stock = 90;
        let now = list(&s, &l);
        assert!(orders(&now, "rp_biz_order").is_empty() && now.iter().any(|r| r.label == t("rp.biz.order.full")));
        assert_eq!(back_page(&mut s), Page::BizManage);
        // The staff: dismissed (twice), hired by the passport's number, the wages by 50.
        choose(&mut s, Kind::Go(Page::BizStaff), &a);
        let now = list(&s, &l);
        let fire = |passport: &str| (keys(&[("id", "b3"), ("passport", passport)]), true);
        assert_eq!(orders(&now, "rp_biz_fire"), vec![fire("222222"), fire("333333")]);
        let hires: Vec<&Write> = now.iter().filter_map(|r| if let Kind::WriteTo(w) = &r.kind { Some(w) } else { None }).collect();
        assert_eq!(hires, vec![&Write::Hire { id: "b3".into(), role: "worker" }, &Write::Hire { id: "b3".into(), role: "manager" }]);
        let wage = |role: &str, to: &str| (keys(&[("id", "b3"), ("role", role), ("wage", to)]), false);
        assert_eq!(orders(&now, "rp_biz_wage"), vec![wage("manager", "400"), wage("manager", "500"), wage("worker", "50")], "no wage under 0");
        let (cmd, sent, _) = write_order(&Write::Hire { id: "b3".into(), role: "worker" }, "44 44 44").unwrap();
        assert_eq!((cmd, sent), ("rp_biz_hire", keys(&[("id", "b3"), ("passport", "444444"), ("role", "worker")])));
        assert_eq!(write_order(&Write::Hire { id: "b3".into(), role: "worker" }, "4444"), Err(t("rp.write.bad_passport").to_owned()));
        assert_eq!(Write::Hire { id: "b3".into(), role: "worker" }.home(), Page::BizStaff);
        assert_eq!(back_page(&mut s), Page::BizManage);
        // The journal: the newest first, and the server asked for more of it.
        choose(&mut s, Kind::Go(Page::BizLog), &a);
        let now = list(&s, &l);
        assert_eq!((now[0].label.as_str(), now[0].value.clone(), now[0].value_tone), ("Налог", format!("− $ {}", grouped(1200)), Some(BAD)));
        assert_eq!((now[1].label.as_str(), now[1].value.clone(), now[1].value_tone), ("Продажа: Ремонт", format!("+ $ {}", grouped(100)), Some(OK)));
        assert_eq!(orders(&now, "rp_biz_log"), vec![(keys(&[("id", "b3")]), false)]);
        for page in [Page::BizManage, Page::BizGood, Page::BizStaff, Page::BizLog] {
            go(&mut s.menu.look.player, page);
            assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some(), "{page:?}");
        }
        choose(&mut s, Kind::BizMoney(BizMove::Loan), &a);
        assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some());
        // A manager: the till to the account, prices and orders, workers; not the owner's money,
        // upgrades, wages, a manager's place, the sale.
        l.rp.as_mut().unwrap().biz_manage.as_mut().unwrap().role = "manager".into();
        go(&mut s.menu.look.player, Page::BizManage);
        let now = list(&s, &l);
        assert_eq!(moves(&now), vec![BizMove::Collect]);
        assert!(orders(&now, "rp_biz_sell").is_empty() && orders(&now, "rp_biz_upgrade").is_empty());
        assert_eq!(orders(&now, "rp_biz_open").len(), 1);
        go(&mut s.menu.look.player, Page::BizStaff);
        let now = list(&s, &l);
        assert_eq!(orders(&now, "rp_biz_fire"), vec![fire("333333")], "workers only");
        assert!(orders(&now, "rp_biz_wage").is_empty());
        assert_eq!(now.iter().filter(|r| matches!(r.kind, Kind::WriteTo(_))).count(), 1);
        // What is asked for once the server took an order; a business sold leaves its pages.
        let m = &mut s.menu.look.player;
        assert_eq!(follow_up(m, "rp_biz_buy"), Some(("rp_biz", keys(&[("id", "b3")]))));
        assert_eq!(follow_up(m, "rp_goods_buy"), Some(("rp_biz", keys(&[("id", "b3")]))));
        assert_eq!(follow_up(m, "rp_biz_sell"), Some(("rp_biz_list", Vec::new())));
        assert_eq!(follow_up(m, "rp_biz_quit"), Some(("rp_biz_list", Vec::new())));
        assert_eq!(follow_up(m, "rp_supply_take"), Some(("rp_supply_orders", Vec::new())));
        assert_eq!(follow_up(m, "rp_supply_drop"), Some(("rp_supply_orders", Vec::new())));
        assert_eq!(follow_up(m, "rp_biz_price"), None, "the server sends the managed business again by itself");
        assert_eq!(follow_up(m, "rp_property_buy"), None);
        let _ = rp_sent(m, 81, "rp_biz_price", "цена".into());
        l.rp.as_mut().unwrap().answer = "81:rp_biz_price:ok".into();
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!(s.menu.look.player.page, Page::BizStaff, "another order's ok leaves the page");
        let _ = rp_sent(&mut s.menu.look.player, 82, "rp_biz_sell", "продано".into());
        l.rp.as_mut().unwrap().answer = "82:rp_biz_sell:error:orders_open".into();
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!((s.menu.look.player.page, s.menu.note.clone()), (Page::BizStaff, Some(super::super::rp::refusal("orders_open"))), "refused: still here");
        let _ = rp_sent(&mut s.menu.look.player, 83, "rp_biz_sell", "продано".into());
        l.rp.as_mut().unwrap().answer = "83:rp_biz_sell:ok".into();
        poll(&mut s, Some(&l), Instant::now());
        assert_eq!((s.menu.look.player.page, s.menu.note.as_deref()), (Page::Businesses, Some("продано")));
    }

    #[test]
    fn rp_the_inventory_is_used_and_a_trucker_takes_supplies() {
        let _g = crate::settings::test_globals();
        let mut l = biz_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        {
            let rp = l.rp.as_mut().unwrap();
            rp.inventory_max = Some(20);
            rp.items = vec![
                linkomods::RpItem { item: "medkit".into(), title: "Аптечка".into(), n: 2, effect: "heal".into(), amount: Some(50) },
                linkomods::RpItem { item: "gone".into(), title: "Кончилось".into(), n: 0, ..Default::default() },
                linkomods::RpItem { item: "kit".into(), title: String::new(), n: 1, effect: "repair".into(), amount: None },
            ];
            rp.supply = vec![
                linkomods::RpSupply { id: "s1".into(), biz: "b1".into(), name: "24/7 у пляжа".into(), btype: "shop".into(), units: Some(25), fee: Some(410), dist_m: Some(1800), age_s: Some(120) },
                linkomods::RpSupply { id: "s2".into(), biz: "b2".into(), name: "Бар «Якорь»".into(), fee: Some(300), ..Default::default() },
            ];
        }
        // The inventory: how much it holds, then each thing with what using it does.
        go(&mut s.menu.look.player, Page::Inventory);
        let now = list(&s, &l);
        assert_eq!((now[0].label.as_str(), now[0].value.as_str()), (t("rp.inv.max"), "20"));
        assert_eq!((now[1].label.as_str(), now[1].value.clone(), now[1].sub.clone()), ("Аптечка", tf("rp.inv.count", &[&2]), tf("rp.inv.effect.heal", &[&50])));
        assert_eq!((now[2].label.as_str(), now[2].sub.as_str()), ("kit", t("rp.inv.effect.repair")));
        assert_eq!(orders(&now, "rp_item_use"), vec![(keys(&[("item", "medkit")]), false), (keys(&[("item", "kit")]), false)], "none of what ran out");
        assert_eq!(back_page(&mut s), Page::Main);
        // Supplies: «Работа» leads there; each open one is taken.
        go(&mut s.menu.look.player, Page::Job);
        let to = list(&s, &l).into_iter().find(|r| r.kind == Kind::Go(Page::Supply)).unwrap();
        assert_eq!(to.value, "");
        go(&mut s.menu.look.player, Page::Supply);
        let now = list(&s, &l);
        assert_eq!(orders(&now, "rp_supply_take"), vec![(keys(&[("id", "s1")]), false), (keys(&[("id", "s2")]), false)]);
        assert!(orders(&now, "rp_supply_drop").is_empty());
        let said = [t("rp.biz.type.shop").to_owned(), tf("rp.supply.units", &[&25]), tf("rp.give.dist", &[&1800]), tf("rp.supply.age", &[&left_text(120)])].join(" · ");
        assert_eq!((now[0].value.clone(), now[0].sub.clone()), (format!("$ {}", grouped(410)), said));
        // One taken: it is given up here; no other is taken meanwhile.
        l.rp.as_mut().unwrap().supply_mine = "s2".into();
        let now = list(&s, &l);
        assert_eq!((now[0].head.as_deref(), now[0].label.as_str(), now[0].value.clone()), (Some(t("rp.supply.mine")), "Бар «Якорь»", format!("$ {}", grouped(300))));
        assert_eq!(orders(&now, "rp_supply_drop"), vec![(Vec::new(), false)]);
        assert!(orders(&now, "rp_supply_take").is_empty());
        let other = now.iter().find(|r| r.label == "24/7 у пляжа").unwrap();
        assert_eq!((other.kind.clone(), other.dim, other.reason.as_deref()), (Kind::Info, true, Some(t("rp.supply.busy"))));
        // The server lists the open ones only: mine is still said, by its number.
        l.rp.as_mut().unwrap().supply.clear();
        let now = list(&s, &l);
        assert_eq!(now[0].label, tf("rp.supply.number", &[&"s2"]));
        assert_eq!(orders(&now, "rp_supply_drop").len(), 1);
        assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some());
        assert_eq!(back_page(&mut s), Page::Job);
        let to = list(&s, &l).into_iter().find(|r| r.kind == Kind::Go(Page::Supply)).unwrap();
        assert_eq!(to.value, t("rp.supply.hauling"));
        go(&mut s.menu.look.player, Page::Inventory);
        assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some());
    }

    /// Backspace's page: [`back`], and where it went.
    fn back_page(s: &mut State) -> Page {
        back(s);
        s.menu.look.player.page
    }

    #[test]
    fn the_logs_codes_are_said_in_words_and_the_sent_dialog_keeps_what_there_was() {
        let _g = crate::settings::test_globals();
        let l = |reason: &str, delta: i64, other: &str, name: &str| linkomods::RpLog { at: 0, acct: "cash".into(), delta, after: Some(1000), reason: reason.into(), other: other.into(), other_name: name.into() };
        assert_eq!(log_words(&l("from_account", 1000, "account:1", "")).0, t("rp.log.from_account"));
        assert_eq!(log_words(&l("deposit", -500, "", "")).0, t("rp.log.deposit"));
        assert_eq!(log_words(&l("revive", -300, "", "")).0, t("rp.log.medic"));
        assert_eq!(log_words(&l("give", 200, "char:7", "Анна Смирнова")).0, tf("rp.log.give_in", &[&"Анна Смирнова"]));
        assert_eq!(log_words(&l("give", -200, "char:7", "")).0, tf("rp.log.give_out", &[&t("rp.log.someone")]), "no server id shown");
        assert_eq!(log_words(&l("new_code", 1, "", "")).0, tf("rp.log.other", &[&"new_code"]));
        // Sent: the dialog keeps what there was then, not what the status says after.
        let mut s = opened();
        let rp_before = Rp { cash: Some(1000), bank: Some(0), passport: "549537".into(), ..Rp::default() };
        let d = MoneyAsk { kind: Move::Deposit, to: String::new(), amount: "500".into(), field: 1, state: MoneyState::Ask, before: None };
        assert_eq!(money_room(&d, &rp_before).0, Some(1000), "what money_send keeps as `before`");
        // Done, the status already at 500: the dialog still paints from the 1 000 it kept.
        let done = MoneyAsk { state: MoneyState::Done { at: Instant::now() }, before: Some(1000), ..d };
        s.menu.look.player.dialog = Some(Dialog::Money(done));
        let l = lobby("required");
        let a = l.account.clone().unwrap();
        assert!(paint_with_hits(&picture(&s, &l, &a), 1920, 1080).is_some());
    }

    #[test]
    fn money_is_typed_checked_here_confirmed_and_the_servers_answer_closes_it() {
        let _g = crate::settings::test_globals();
        let l = rp_lobby();
        let a = l.account.clone().unwrap();
        let rp = l.rp.clone().unwrap();
        let mut s = opened();
        go(&mut s.menu.look.player, Page::Money);
        choose(&mut s, Kind::Transfer, &a);
        // The account's number (the focus goes on to the amount by itself), then the amount.
        keys_with(&mut s, &[0x36, 0x35, 0x34, 0x33, 0x32, 0x31, 0x30, 0x35, 0x30, 0x30], &l, &a, typed);
        let Some(Dialog::Money(d)) = s.menu.look.player.dialog.clone() else { panic!("the dialog") };
        let d = &d;
        assert_eq!((d.to.as_str(), d.amount.as_str(), d.field), ("654321", "500", 1));
        assert_eq!(money_check(d, &rp), Ok(500));
        // Too much for today, to oneself, more cash than there is.
        let more = MoneyAsk { amount: "25000".into(), ..d.clone() };
        assert_eq!(money_check(&more, &rp), Err(tf("rp.fault.daily", &[&grouped(20_000)])));
        let mine = MoneyAsk { to: "123456".into(), ..d.clone() };
        assert_eq!(money_check(&mine, &rp), Err(t("rp.refused.self").to_owned()));
        let give = MoneyAsk { kind: Move::Give("5".into(), "Анна".into()), amount: "1500".into(), ..d.clone() };
        let out = MoneyAsk { kind: Move::Withdraw, amount: "46000".into(), ..d.clone() };
        assert_eq!(money_check(&out, &rp), Err(tf("rp.fault.bank", &[&grouped(45_000)])));
        let put = MoneyAsk { kind: Move::Deposit, to: String::new(), amount: "1200".into(), ..d.clone() };
        assert_eq!(money_check(&put, &rp), Ok(1200), "all the cash may go in");
        assert_eq!(money_check(&give, &rp), Err(tf("rp.fault.cash", &[&grouped(1200)])));
        assert_eq!(money_check(&MoneyAsk { amount: String::new(), ..d.clone() }, &rp), Err(t("rp.transfer.fault.amount").to_owned()));
        // Waiting: the server's answer.
        let now = Instant::now();
        s.menu.look.player.dialog = Some(Dialog::Money(MoneyAsk { state: MoneyState::Waiting { id: 5, since: now }, ..d.clone() }));
        let mut refused = l.clone();
        refused.rp.as_mut().unwrap().answer = "5:rp_transfer:error:no_passport".into();
        poll(&mut s, Some(&refused), now);
        assert!(matches!(&s.menu.look.player.dialog, Some(Dialog::Money(MoneyAsk { state: MoneyState::Refused { why }, .. })) if why == t("rp.refused.no_passport")));
        s.menu.look.player.dialog = Some(Dialog::Money(MoneyAsk { state: MoneyState::Waiting { id: 6, since: now }, ..d.clone() }));
        let mut done = l.clone();
        done.rp.as_mut().unwrap().answer = "6:rp_transfer:ok".into();
        poll(&mut s, Some(&done), now);
        assert!(matches!(&s.menu.look.player.dialog, Some(Dialog::Money(MoneyAsk { state: MoneyState::Done { .. }, .. }))));
        let v = picture(&s, &l, &a);
        assert!(paint_with_hits(&v, 1920, 1080).is_some());
        assert!(tick(&mut s, now + DONE_FOR * 2));
        assert!(s.menu.look.player.dialog.is_none());
        assert_eq!(s.menu.note, Some(tf("rp.transfer.done", &[&"500", &"654\u{a0}321"])));
        assert!(s.menu.look.player.open, "the menu stays");
    }

    /// The menu as the game would show it, into `LARP_MENU_SHOT` (a folder); `LARP_PERKS` names
    /// a `perks.ini` to show.
    #[test]
    #[ignore = "writes pictures; run with LARP_MENU_SHOT"]
    fn player_menu_pictures() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let dir = std::path::PathBuf::from(dir);
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        let l = lobby("required");
        let a = Account { mur_tokens: Some(42), role: "admin".into(), waypoint: true, ..l.account.clone().unwrap() };
        let mut s = opened();
        if let Some(path) = std::env::var_os("LARP_PERKS") {
            s.menu.look.player.perks = parse_perks(&std::fs::read_to_string(path).unwrap());
        }
        s.menu.look.player.bought.push(Bought { item: SPAWN_CAR, arg: "banshee".into(), title: "Banshee".into(), price: 5, at: "21:14".into() });
        let ask = Buy { item: SPAWN_CAR, arg: "banshee".into(), title: "Banshee".into(), detail: "Спортивные · появится перед вами".into(), price: 5, state: BuyState::Ask };
        let refused = Buy { state: BuyState::Refused { why: tf("player.refused.short", &[&10, &7]), short: true }, ..ask.clone() };
        for (name, page, row, search, dialog) in [
            ("home-main", Page::Main, 0, "", None),
            ("home-transport", Page::Transport, 2, "", None),
            ("home-transport-search", Page::Transport, 0, "co", None),
            ("home-teleport", Page::Teleport, 0, "", None),
            ("home-balance", Page::Balance, 0, "", None),
            ("home-character", Page::Character, 0, "", None),
            ("home-buy", Page::Transport, 1, "", Some(Dialog::Buy(ask.clone()))),
            ("home-refused", Page::Transport, 1, "", Some(Dialog::Buy(refused.clone()))),
            ("home-leave", Page::Main, 9, "", Some(Dialog::Leave)),
        ] {
            let m = &mut s.menu.look.player;
            m.page = page;
            m.row = row;
            m.top = 0;
            m.search = search.into();
            m.dialog = dialog;
            m.focus = 1;
            let v = picture(&s, &l, &a);
            let (((w, h, px), _), _) = paint_with_hits(&v, 1920, 1080).expect("painted");
            // Over a grey "game", so the see-through part shows.
            let shown: Vec<[u8; 4]> = px
                .iter()
                .map(|&[r, g, b, a]| {
                    let m = |c: u8| ((u32::from(c) * u32::from(a) + 70 * (255 - u32::from(a))) / 255) as u8;
                    [m(r), m(g), m(b), 255]
                })
                .collect();
            std::fs::write(dir.join(format!("{name}.bmp")), super::super::tests::bmp(w, h, &shown)).unwrap();
        }
        let (w, h, px) = paint_hint(t("player.hint"), HINT_WHOLE, 1080).unwrap();
        std::fs::write(dir.join("home-hint.bmp"), super::super::tests::bmp(w, h, &px)).unwrap();
        // An RP server's pages.
        let l = rp_lobby();
        let a = l.account.clone().unwrap();
        let typing = MoneyAsk { kind: Move::Transfer, to: "654321".into(), amount: "500".into(), field: 1, state: MoneyState::Typing { fault: None }, before: None };
        let ask = MoneyAsk { state: MoneyState::Ask, ..typing.clone() };
        let give = MoneyAsk { kind: Move::Give("5".into(), "Анна Смирнова".into()), to: String::new(), amount: "2000".into(), field: 1, state: MoneyState::Typing { fault: Some(tf("rp.fault.cash", &[&grouped(1200)])) }, before: None };
        for (name, page, dialog) in [
            ("home-rp-main", Page::Main, None),
            ("home-rp-money", Page::Money, None),
            ("home-rp-give-who", Page::GiveWho, None),
            ("home-rp-transfer", Page::Money, Some(Dialog::Money(typing))),
            ("home-rp-transfer-ask", Page::Money, Some(Dialog::Money(ask))),
            ("home-rp-give", Page::GiveWho, Some(Dialog::Money(give))),
            ("home-rp-documents", Page::Documents, None),
        ] {
            let m = &mut s.menu.look.player;
            m.page = page;
            m.row = 0;
            m.top = 0;
            m.search.clear();
            m.dialog = dialog;
            m.focus = 1;
            let v = picture(&s, &l, &a);
            let (((w, h, px), _), _) = paint_with_hits(&v, 1920, 1080).expect("painted");
            let shown: Vec<[u8; 4]> = px
                .iter()
                .map(|&[r, g, b, a]| {
                    let m = |c: u8| ((u32::from(c) * u32::from(a) + 70 * (255 - u32::from(a))) / 255) as u8;
                    [m(r), m(g), m(b), 255]
                })
                .collect();
            std::fs::write(dir.join(format!("{name}.bmp")), super::super::tests::bmp(w, h, &shown)).unwrap();
        }
        larp_core::i18n::set_language(None);
    }

    /// The phone's apps of the city's life (rp-city-life): shown where the server has them, their
    /// rows send the right orders.
    #[test]
    fn the_phones_news_bank_work_and_navigator() {
        use linkomods::CityRow;
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        let row_of = |r: &[(&str, &str)], section: &'static str| CityRow { section, kv: r.iter().map(|(k, v)| (k.to_string(), v.to_string())).collect() };
        {
            let rp = l.rp.as_mut().unwrap();
            rp.phone = true;
            let c = &mut rp.city;
            for (k, v) in [("news_seq", "3"), ("news_ad_price", "250"), ("news_ad_wait_min", "15"), ("bank_app", "1"), ("bank_score", "500"), ("bank_grade", "C"), ("bank_max", "7500"), ("nav", "2"), ("work_service", "police"), ("work_calls", "1"), ("event", "1")] {
                c.keys.push((k.into(), v.into()));
            }
            c.rows = vec![
                row_of(&[("id", "news3"), ("n", "3"), ("kind", "ad"), ("cat", "sale"), ("text", "Продам седан"), ("author", "Анна"), ("passport", "222222"), ("at", "1")], "rp_news"),
                row_of(&[("id", "ev7"), ("title", "Раздача"), ("place", "Площадь"), ("left_s", "300"), ("reward", "1500"), ("dist_m", "800")], "rp_event"),
                row_of(&[("days", "7"), ("rate", "12"), ("rate_secured", "6")], "rp_loan_term"),
                row_of(&[("id", "property:flat_1"), ("name", "Квартира"), ("max", "30000")], "rp_pledge"),
                row_of(&[("days", "7"), ("rate_bp", "400")], "rp_savings_term"),
                row_of(&[("id", "call4"), ("n", "4"), ("service", "police"), ("name", "Пётр"), ("text", "Ограбление"), ("dist_m", "300")], "rp_work_call"),
                row_of(&[("id", "atm_downtown"), ("kind", "atm"), ("name", "Банкомат"), ("dist_m", "2500")], "rp_nav"),
                row_of(&[("id", "bank_downtown"), ("kind", "bank"), ("name", "Банк"), ("dist_m", "90")], "rp_nav"),
            ];
        }
        go(&mut s.menu.look.player, Page::Phone);
        let pages: Vec<Page> = list(&s, &l).iter().filter_map(|r| if let Kind::Go(p) = r.kind { Some(p) } else { None }).collect();
        for p in [Page::News, Page::Bank, Page::Work, Page::Nav] {
            assert!(pages.contains(&p), "{p:?} on the phone");
        }
        // News: an ad's category, the event marked, an ad answered by SMS.
        go(&mut s.menu.look.player, Page::News);
        let r = list(&s, &l);
        assert!(r.iter().any(|x| matches!(&x.kind, Kind::RpAct { cmd: "rp_mark", keys, .. } if keys.contains(&("id", "ev7".to_owned())))));
        let item = r.iter().find_map(|x| if let Kind::CityPick(Page::NewsItem, row) = &x.kind { Some(row.clone()) } else { None }).unwrap();
        s.menu.look.player.city_pick = Some(item);
        go(&mut s.menu.look.player, Page::NewsItem);
        assert!(list(&s, &l).iter().any(|x| matches!(&x.kind, Kind::WriteTo(Write::Sms { to, .. }) if to == "222222")));
        // An ad typed goes as `rp_ad_submit` with its category.
        let w = Write::City(citylife::CityWrite::Ad { cat: "sale".into() });
        let (cmd, keys, _) = write_order(&w, "продам седан").unwrap();
        assert_eq!((cmd, keys), ("rp_ad_submit", vec![("cat", "sale".to_owned()), ("text", "Продам седан".to_owned())]));
        let (cmd, keys, _) = write_order(&Write::City(citylife::CityWrite::News { here: true }), "пожар: горит склад").unwrap();
        assert_eq!((cmd, keys[0].1.as_str(), keys[1].1.as_str(), keys[2].1.as_str()), ("rp_news_post", "Пожар", "Горит склад", "1"));
        // The bank: a loan of 7 days without a pledge and against the flat; over the limit refused.
        go(&mut s.menu.look.player, Page::Loan);
        let loans: Vec<_> = list(&s, &l).into_iter().filter_map(|x| if let Kind::WriteTo(Write::City(w)) = x.kind { Some(w) } else { None }).collect();
        assert_eq!(loans.len(), 2);
        let (cmd, keys, _) = write_order(&Write::City(loans[1].clone()), "20 000").unwrap();
        assert_eq!((cmd, keys.len()), ("rp_loan_take", 3));
        assert!(write_order(&Write::City(loans[0].clone()), "9000").is_err());
        // Work: the call taken; the navigator nearest first, a mark on the place.
        go(&mut s.menu.look.player, Page::Work);
        let call = list(&s, &l).iter().find_map(|x| if let Kind::CityPick(Page::WorkCall, row) = &x.kind { Some(row.clone()) } else { None }).unwrap();
        s.menu.look.player.city_pick = Some(call);
        go(&mut s.menu.look.player, Page::WorkCall);
        assert!(list(&s, &l).iter().any(|x| matches!(&x.kind, Kind::RpAct { cmd: "rp_call_accept", keys, .. } if keys == &vec![("id", "4".to_owned())])));
        go(&mut s.menu.look.player, Page::Nav);
        let nav = list(&s, &l);
        assert_eq!(nav[0].label, "Банк");
        assert!(matches!(&nav[0].kind, Kind::RpAct { cmd: "rp_mark", keys, .. } if keys == &vec![("what", "place".to_owned()), ("id", "bank_downtown".to_owned())]));
        // Back: the app's page, then the phone.
        back(&mut s);
        assert_eq!(s.menu.look.player.page, Page::Phone);
    }

    /// The services (the fire service, the police's units, the rangers): the unit, the 911 calls
    /// kept, the station's cars and boats, the fire near; the phone's calls to them.
    #[test]
    fn rp_services_unit_calls_fleet_and_the_fire() {
        let _g = crate::settings::test_globals();
        let mut l = rp_lobby();
        let a = l.account.clone().unwrap();
        let mut s = opened();
        let list = |s: &State, l: &Lobby| rows(&s.menu.look.player, l, &a);
        {
            let rp = l.rp.as_mut().unwrap();
            rp.faction = linkomods::RpFaction { id: "fire".into(), title: "Пожарная служба".into(), rank: 2, on_duty: true, ..Default::default() };
        }
        // A server without the services: the faction's page as it was.
        go(&mut s.menu.look.player, Page::Faction);
        let now = list(&s, &l);
        assert!(!now.iter().any(|r| r.kind == Kind::Go(Page::Calls)));
        assert!(!now.iter().any(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_unit_set" | "rp_fleet_take" | "rp_fire_douse", .. })));
        {
            let sv = &mut l.rp.as_mut().unwrap().service;
            sv.units = vec![
                linkomods::RpUnit { id: "engine".into(), title: "Расчёт".into(), open: true, on: true },
                linkomods::RpUnit { id: "rescue".into(), title: "Спасатели".into(), open: true, on: false },
                linkomods::RpUnit { id: "chief".into(), title: "Штаб".into(), open: false, on: false },
            ];
            sv.fleet = vec![
                linkomods::RpFleet { kind: "engine".into(), title: "Пожарная машина".into(), model: "firetruk2".into(), open: true },
                linkomods::RpFleet { kind: "fire_boat".into(), title: "Катер".into(), model: "dinghy".into(), open: false },
            ];
            sv.fire_id = "fire_3".into();
            sv.fire_name = "АЗС Xero, Салтон".into();
            sv.fire_hp = Some(60);
            sv.calls = vec![
                linkomods::RpCall { id: "c12".into(), kind: "crash".into(), title: "ДТП".into(), text: "Две машины".into(), name: "Анна".into(), dist_m: Some(350), age_min: Some(2), ..Default::default() },
                linkomods::RpCall { id: "c13".into(), kind: "water".into(), title: "Спасение на воде".into(), text: "Тону".into(), name: "Пётр".into(), taken: true, mine: true, by: "Иван Петров".into(), ..Default::default() },
            ];
        }
        let now = list(&s, &l);
        // The unit: the one on is not an order, another open one is, a closed one says why not.
        assert!(now.iter().any(|r| r.label == "Расчёт" && r.toggle == Some(true) && r.kind == Kind::Info));
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_unit_set", keys, .. } if keys == &vec![("unit", "rescue".to_owned())])));
        assert!(now.iter().any(|r| r.label == "Штаб" && r.dim && r.reason.as_deref() == Some(t("rp.service.unit_locked")) && r.kind == Kind::Info));
        // The station's cars: the open one is taken, the closed one says why not.
        assert!(now.iter().any(|r| matches!(&r.kind, Kind::RpAct { cmd: "rp_fleet_take", keys, .. } if keys == &vec![("kind", "engine".to_owned())])));
        assert!(now.iter().any(|r| r.label == "Катер" && r.dim && r.kind == Kind::Info));
        // The fire near: what is left of it, and water on it.
        assert!(now.iter().any(|r| r.value == "60 %" && r.sub == "АЗС Xero, Салтон" && matches!(&r.kind, Kind::RpAct { cmd: "rp_fire_douse", keys, .. } if keys == &vec![("id", "fire_3".to_owned())])));
        // The calls: one to take or to close, one of this player's own only to close.
        assert!(now.iter().any(|r| r.kind == Kind::Go(Page::Calls) && r.value == "2"));
        go(&mut s.menu.look.player, Page::Calls);
        let now = list(&s, &l);
        assert!(now.iter().any(|r| r.label == "ДТП" && r.head.as_deref() == Some("Анна") && r.sub == "Две машины"));
        assert!(now.iter().any(|r| r.label == "Спасение на воде" && r.sub.contains("Иван Петров")));
        let takes: Vec<_> = now.iter().filter_map(|r| if let Kind::RpAct { cmd: "rp_call_take", keys, .. } = &r.kind { Some(keys.clone()) } else { None }).collect();
        assert_eq!(takes, vec![vec![("id", "c12".to_owned())]]);
        assert_eq!(now.iter().filter(|r| matches!(r.kind, Kind::RpAct { cmd: "rp_call_close", .. })).count(), 2);
        assert_eq!(back_page(&mut s), Page::Faction);
        l.rp.as_mut().unwrap().service.calls.clear();
        go(&mut s.menu.look.player, Page::Calls);
        assert_eq!(list(&s, &l)[0].label, t("rp.service.calls.none"));
        // The phone: the fire service by what the call is about, the rangers.
        let (cmd, keys, _) = write_order(&Write::Call { service: "fire_crash" }, "две машины у моста").unwrap();
        assert_eq!((cmd, keys), ("rp_call", vec![("service", "fire".to_owned()), ("kind", "crash".to_owned()), ("text", "Две машины у моста".to_owned())]));
        let (_, keys, _) = write_order(&Write::Call { service: "ranger" }, "заблудился").unwrap();
        assert_eq!(keys, vec![("service", "ranger".to_owned()), ("text", "Заблудился".to_owned())]);
        for service in ["fire", "fire_crash", "fire_water", "ranger"] {
            assert_ne!(t(&format!("rp.phone.call_{service}")), format!("rp.phone.call_{service}"), "{service}: named");
            assert_ne!(t(&format!("rp.write.call_{service}")), format!("rp.write.call_{service}"), "{service}: its line");
        }
    }
}
