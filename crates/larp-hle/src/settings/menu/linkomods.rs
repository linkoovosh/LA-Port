//! LinkoArts: the Linkomods page of the classic F10 panel.
//!
//! LinkoArts Launcher writes `mods\linkomods.ini` at every Play: the mods switched on for this
//! start, in the launcher's order, each with its keys and the settings this page may change
//! (the mod's own ini file, a key, its choices, and whether the mod takes a change at once or
//! at the next start). The page lists exactly those mods: with only the multiplayer on, only
//! its settings are here. A change is written into the mod's file at once; a mod that rereads
//! its file (Kerosene Multi does, once a second) takes it while playing.
//!
//! The file, one section per mod and per setting, a setting belonging to the mod before it:
//!
//! ```ini
//! [mod]
//! id = kerosene-multi
//! name = Kerosene Multi
//! keys.ru = 1 - меню лобби
//! keys.en = 1: the lobby menu
//! [setting]
//! file = C:\...\mods\Multi\settings.ini
//! key = enabled
//! label.ru = Онлайн
//! label.en = Online
//! about.ru = ...
//! about.en = ...
//! when = now
//! default = 0
//! choices = 0:выкл:off|1:вкл:on
//! ```

use std::path::{Path, PathBuf};

use super::*;

/// The page's place among the tabs.
pub(super) const TAB_MODS: usize = 3;

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Choice {
    pub(in crate::settings) value: String,
    ru: String,
    en: String,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Setting {
    file: PathBuf,
    key: String,
    pub(in crate::settings) label: [String; 2],
    pub(in crate::settings) about: [String; 2],
    /// Taken while playing (`now`) or at the next start.
    pub(in crate::settings) now: bool,
    default: String,
    pub(in crate::settings) choices: Vec<Choice>,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Mod {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) keys: [String; 2],
    pub(in crate::settings) settings: Vec<Setting>,
}

/// One line of the page.
#[derive(Debug, Clone, Copy, PartialEq)]
enum Line {
    /// No manifest, or no mod on.
    Nothing,
    Mod(usize),
    Setting(usize, usize),
}

/// The text in the menu's language: `[ru, en]`, English when the Russian is missing.
pub(in crate::settings) fn pick_text(texts: &[String; 2]) -> &str {
    if russian() && !texts[0].is_empty() {
        &texts[0]
    } else {
        &texts[1]
    }
}

/// LinkoArts: the MP platform's folder beside its module (`mods\LinkoArts`, beside `LinkoArts.asi`):
/// its screens for the build to draw (`ui.json`) and the player's actions back (`ui-in`).
pub(in crate::settings) fn platform_dir() -> Option<PathBuf> {
    Some(manifest_path()?.with_file_name("LinkoArts"))
}

/// Where the launcher writes the manifest, in the folder the mods are read from: the one whose
/// files (the online mod's `Multi` among them) are this menu's. The manifest may not be there:
/// a start without the launcher has none, and the online mod's status is read all the same.
fn manifest_path() -> Option<PathBuf> {
    let exe = std::env::current_exe().ok()?;
    let given = std::env::var_os("LARP_MODS_DIR").filter(|v| !v.is_empty()).map(PathBuf::from);
    mods_dir_of(given, &exe, |p| p.is_file(), |p| p.is_dir()).map(|dir| dir.join("linkomods.ini"))
}

/// The folder of mods, of those the runner reads them from in its order (`apps/larp/src/mods.rs`:
/// `LARP_MODS_DIR`, then `mods` beside the runner's own folder, then `mods` in it): the first with
/// the launcher's manifest, else the first with the online mod's folder (`Multi`).
fn mods_dir_of(
    given: Option<PathBuf>,
    exe: &Path,
    is_file: impl Fn(&Path) -> bool,
    is_dir: impl Fn(&Path) -> bool,
) -> Option<PathBuf> {
    let bin = exe.parent()?;
    let dirs: Vec<PathBuf> = given
        .into_iter()
        .chain([bin.parent().map(|root| root.join("mods")), Some(bin.join("mods"))].into_iter().flatten())
        .collect();
    dirs.iter()
        .find(|d| is_file(&d.join("linkomods.ini")))
        .or_else(|| dirs.iter().find(|d| is_dir(&d.join("Multi"))))
        .cloned()
}

/// The manifest's mods, in its order.
fn parse(text: &str) -> Vec<Mod> {
    let mut mods: Vec<Mod> = Vec::new();
    let mut in_setting = false;
    for raw in text.trim_start_matches('\u{feff}').lines() {
        let line = raw.trim();
        if line.is_empty() || line.starts_with('#') || line.starts_with(';') {
            continue;
        }
        match line {
            "[mod]" => {
                mods.push(Mod::default());
                in_setting = false;
                continue;
            }
            "[setting]" => {
                if let Some(m) = mods.last_mut() {
                    m.settings.push(Setting::default());
                    in_setting = true;
                }
                continue;
            }
            _ => {}
        }
        let Some((key, value)) = line.split_once('=') else {
            continue;
        };
        let (key, value) = (key.trim(), value.trim().to_owned());
        let Some(m) = mods.last_mut() else { continue };
        if in_setting {
            let Some(s) = m.settings.last_mut() else {
                continue;
            };
            match key {
                "file" => s.file = PathBuf::from(value),
                "key" => s.key = value,
                "label.ru" => s.label[0] = value,
                "label.en" => s.label[1] = value,
                "about.ru" => s.about[0] = value,
                "about.en" => s.about[1] = value,
                "when" => s.now = value.eq_ignore_ascii_case("now"),
                "default" => s.default = value,
                "choices" => {
                    s.choices = value
                        .split('|')
                        .filter_map(|c| {
                            let mut parts = c.splitn(3, ':');
                            let value = parts.next()?.trim().to_owned();
                            let ru = parts.next().unwrap_or("").trim().to_owned();
                            let en = parts.next().unwrap_or("").trim().to_owned();
                            (!value.is_empty()).then(|| {
                                let en = if en.is_empty() { value.clone() } else { en };
                                let ru = if ru.is_empty() { en.clone() } else { ru };
                                Choice { value, ru, en }
                            })
                        })
                        .collect()
                }
                _ => {}
            }
        } else {
            match key {
                "id" => m.id = value,
                "name" => m.name = value,
                "keys.ru" => m.keys[0] = value,
                "keys.en" => m.keys[1] = value,
                _ => {}
            }
        }
    }
    for m in &mut mods {
        m.settings.retain(|s| {
            !s.key.is_empty() && !s.choices.is_empty() && !s.file.as_os_str().is_empty()
        });
    }
    mods.retain(|m| !m.name.is_empty());
    mods
}

/// LinkoArts Launcher's MurCHAT friends (`mods\murchat.ini`, rewritten while the launcher is
/// connected to MurCHAT for PC): who can be invited to the game from here.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Friend {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    /// The name MurCHAT gives them in the multiplayer (how the lobby lists them).
    pub(in crate::settings) handle: String,
    /// `online`, `idle`, `dnd`, `offline`.
    pub(in crate::settings) status: String,
    pub(in crate::settings) playing: bool,
    /// What became of the invite: `pending`, `sent`, `joining`, `declined`, `expired`,
    /// `failed:...`, or empty.
    pub(in crate::settings) invite: String,
    /// Their lobby is open to them (they play online with friends).
    pub(in crate::settings) joinable: bool,
    /// Not a friend: from this shared MurCHAT server, playing now.
    pub(in crate::settings) via: String,
    /// Asking to join their lobby: `asking`, `granted`, `denied`, `expired`, `failed:...`.
    pub(in crate::settings) join: String,
}

impl Friend {
    /// Their lobby can be asked to join.
    pub(in crate::settings) fn open(&self) -> bool {
        self.joinable && (self.playing || !self.via.is_empty())
    }
}

/// The friends file's friends and the lobby, `None` without the file (no MurCHAT link).
pub(in crate::settings) fn friends() -> Option<(Vec<Friend>, String)> {
    let path = manifest_path()?.with_file_name("murchat.ini");
    let text = std::fs::read_to_string(path).ok()?;
    Some(parse_friends(&text))
}

fn parse_friends(text: &str) -> (Vec<Friend>, String) {
    let mut out: Vec<Friend> = Vec::new();
    let mut lobby = String::new();
    for raw in text.trim_start_matches('\u{feff}').lines() {
        let line = raw.trim();
        if line == "[friend]" {
            out.push(Friend::default());
            continue;
        }
        let Some((k, v)) = line.split_once('=') else {
            continue;
        };
        let (k, v) = (k.trim(), v.trim().to_owned());
        match out.last_mut() {
            None if k == "lobby" => lobby = v,
            Some(f) => match k {
                "id" => f.id = v,
                "name" => f.name = v,
                "handle" => f.handle = v,
                "status" => f.status = v,
                "playing" => f.playing = v == "1",
                "invite" => f.invite = v,
                "joinable" => f.joinable = v == "1",
                "via" => f.via = v,
                "join" => f.join = v,
                _ => {}
            },
            None => {}
        }
    }
    out.retain(|f| !f.id.is_empty());
    (out, lobby)
}

/// A player of the lobby, as Kerosene Multi (LinkoArts' version) writes them in its status file:
/// `playing`, `connecting`, `lost` or `left`.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Member {
    pub(in crate::settings) name: String,
    pub(in crate::settings) state: String,
    /// Which player it is, whatever the name (a mod with voice).
    pub(in crate::settings) uid: String,
}

/// The RP server's voice as the mod has it (`[voice]`: its settings and the call, read by name in
/// `look::player::voice`; `[voice_dev]`: the devices).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Voice {
    keys: Vec<(String, String)>,
    pub(in crate::settings) devs: Vec<VoiceDev>,
}

impl Voice {
    /// The key's value, empty when the mod wrote none.
    pub(in crate::settings) fn key(&self, k: &str) -> &str {
        self.keys.iter().rev().find(|(name, _)| name == k).map_or("", |(_, v)| v.as_str())
    }
}

/// A microphone (`in`) or an output (`out`); `default`: the system's own now.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct VoiceDev {
    pub(in crate::settings) kind: String,
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) default: bool,
}

/// What is heard now (`mods\Multi\voice.ini`): the microphone's level, 0 to 100, whether this
/// player is heard, and whom they hear, by uid.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct VoiceLive {
    pub(in crate::settings) level: u8,
    pub(in crate::settings) talking: bool,
    pub(in crate::settings) talkers: Vec<String>,
}

fn parse_voice_live(text: &str) -> VoiceLive {
    let mut out = VoiceLive::default();
    for (k, v) in text.lines().filter_map(|l| l.split_once('=')) {
        match (k.trim(), v.trim()) {
            ("level", v) => out.level = v.parse::<u8>().unwrap_or(0).min(100),
            ("talking", v) => out.talking = v == "1",
            ("talkers", v) => out.talkers = v.split('|').filter(|u| !u.is_empty()).map(str::to_owned).collect(),
            _ => {}
        }
    }
    out
}

/// [`VoiceLive`] as the mod last wrote it; silence when it has not for a second (it writes only
/// while somebody talks or the microphone is tested).
pub(in crate::settings) fn voice_live() -> VoiceLive {
    let read = || {
        let path = manifest_path()?.with_file_name("Multi").join("voice.ini");
        let age = std::fs::metadata(&path).ok()?.modified().ok()?.elapsed().ok()?;
        (age <= std::time::Duration::from_secs(1)).then(|| std::fs::read_to_string(&path).ok()).flatten()
    };
    read().map(|text| parse_voice_live(&text)).unwrap_or_default()
}

/// The multiplayer as it stands now (`mods\Multi\status.ini`, rewritten every second while the
/// mod runs): its state (`connected`, `connecting`, `error`, `off`), the lobby's code, this
/// player's name and the other players. `None` when the mod writes nothing (not running).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Lobby {
    pub(in crate::settings) state: String,
    pub(in crate::settings) code: String,
    pub(in crate::settings) me: String,
    pub(in crate::settings) players: u32,
    pub(in crate::settings) members: Vec<Member>,
    /// LinkoArts: the voice (`[voice]`), `None` from a mod without it.
    pub(in crate::settings) voice: Option<Voice>,
    /// What came of F10's last order: `<id>:ok` or `<id>:error:<why>`.
    pub(in crate::settings) command: String,
    /// LinkoArts: what a LinkoArts server said of the account (the `[account]` section the
    /// multiplayer writes from release 7 on); `None` for a server that greets nobody.
    pub(in crate::settings) account: Option<Account>,
    /// LinkoArts: the player is in the world, past the loading screen (`in_world`, release 9 on);
    /// `None` from a mod that does not say.
    pub(in crate::settings) in_world: Option<bool>,
    /// LinkoArts: the lobby's chat (`[chat]`, `[chat_line]`), `None` from a mod without one.
    pub(in crate::settings) chat: Option<Chat>,
    /// LinkoArts: the server's and the mod's notices (`[notice]`), oldest first.
    pub(in crate::settings) notices: Vec<Notice>,
    /// LinkoArts: an admin's panel (`[admin]`, `[admin_player]`, `[admin_report]`), `None` for a
    /// player.
    pub(in crate::settings) admin: Option<Admin>,
    /// LinkoArts: an RP server's character, money, knock-out and jail (`[rp]`, `[rp_log]`,
    /// `[rp_near]`, `[rp_offer]`); `None` on any other server.
    pub(in crate::settings) rp: Option<Rp>,
}

/// LinkoArts: what the online mod writes on an RP server (`LinkoArts-Online-план.md`, «РП-0, окна
/// билда»):
///
/// ```ini
/// [rp]
/// need_char = 1            ; the account has no RP character yet: one is made first
/// first_name = Иван
/// last_name = Петров
/// born = 1990-05-12
/// sex = m                  ; m | f
/// passport = 123456        ; empty while there is no character
/// cash = 1200
/// bank = 45000
/// transfer_left = 200000   ; what may still be sent today, when the server says
/// life = alive             ; alive | downed
/// life_left_s = 120        ; downed: until «В больницу»
/// can_hospital = 0
/// life_carried = 1         ; downed only: 0 lies where they fell | 1 on a stretcher | 2 in a car
/// ui_style = stencil       ; the server's look of the RP windows (`[ui] style`): stencil | state
/// here_id = atm_3          ; the place stood in with something to do (empty: none), its kind as
/// here_kind = bank          ;   the map has it, its name, what is done there, the key
/// here_name = Банкомат
/// here_what = Деньги и счёт
/// here_key = E
/// medic_called = 0
/// medic_price = 300
/// hospital_price = 600
/// life_end = 7:medic:300   ; the last way out of a knock-out: its number, how, what was paid
/// jail_left_s = 750        ; 0: not in jail (time online only)
/// jail_kind = admin        ; admin | police
/// jail_reason = DM
/// answer = 1733850000123:rp_transfer:ok
/// answer_text =
/// [rp_log]                 ; the money's log, up to 20, oldest first
/// at = 1733850000
/// acct = bank              ; cash | bank
/// delta = -500
/// after = 44500
/// reason = transfer
/// other = 654321
/// [rp_near]                ; the players near enough to be handed cash
/// uid = 5
/// name = Анна Смирнова
/// dist = 2.1
/// down = 0                 ; 1: lying unconscious (from their state packets)
/// [rp_offer]               ; an offer to this player, waiting for the answer (30 s)
/// id = 9
/// kind = cash
/// from = Анна Смирнова
/// from_uid = 5
/// amount = 500
/// left_s = 25
/// [rp_reviving]            ; a raising under way: this player raised, or raising another
/// uid = 7                  ; the one raised
/// name = Иван Петров
/// by = 5                   ; the one raising
/// by_name = Анна Смирнова
/// left_s = 7
/// ```
///
/// Before the lobby (the server lets no one without a character in) the mod writes `[rp]` with
/// `need_char = 1` while the lobby's state is not `connected` yet.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Rp {
    pub(in crate::settings) need_char: bool,
    pub(in crate::settings) first_name: String,
    pub(in crate::settings) last_name: String,
    pub(in crate::settings) born: String,
    pub(in crate::settings) sex: String,
    pub(in crate::settings) passport: String,
    /// The share of the title's traffic the mod holds for the server, in percent (`traffic_pct`;
    /// none from a server that says none: the player's own).
    pub(in crate::settings) traffic_pct: Option<u8>,
    pub(in crate::settings) cash: Option<i64>,
    pub(in crate::settings) bank: Option<i64>,
    pub(in crate::settings) transfer_left: Option<i64>,
    pub(in crate::settings) downed: bool,
    pub(in crate::settings) life_left_s: u64,
    pub(in crate::settings) can_hospital: bool,
    /// Knocked out and taken somewhere (`life_carried`): 0 not (or a mod without the key), 1 on a
    /// stretcher, 2 in a car.
    pub(in crate::settings) carried: u8,
    /// The server's look of the RP windows (`ui_style`), empty when it says none.
    pub(in crate::settings) ui_style: String,
    /// The place stood in (`here_*`): id, kind, name, what is done there.
    pub(in crate::settings) here: [String; 4],
    /// The player's start (RP start's `rpstart.rs`): the slots, the editor's steps, the arrival.
    pub(in crate::settings) start: RpStart,
    /// The guide, the hotels and the shacks (RP start's `rpstart.rs`).
    pub(in crate::settings) stay: RpStay,
    pub(in crate::settings) medic_called: bool,
    pub(in crate::settings) medic_price: Option<i64>,
    pub(in crate::settings) hospital_price: Option<i64>,
    pub(in crate::settings) life_end: String,
    pub(in crate::settings) jail_left_s: u64,
    pub(in crate::settings) jail_kind: String,
    pub(in crate::settings) jail_reason: String,
    pub(in crate::settings) answer: String,
    pub(in crate::settings) answer_text: String,
    pub(in crate::settings) log: Vec<RpLog>,
    pub(in crate::settings) near: Vec<RpNear>,
    pub(in crate::settings) offers: Vec<RpOffer>,
    pub(in crate::settings) reviving: Option<RpReviving>,
    /// LinkoArts (server-core's papers and jobs, 15 Dec 2026): the licences the character holds
    /// (`licenses = car,weapon`), what its unpaid fines come to (`fines_due`), the shift
    /// (`job_*`), the jobs and licences the server offers (`[rp_job_kind]`, `[rp_license]`: none,
    /// a server without them), its fines (`[rp_fine]`) and the last passport another player showed
    /// it (`[rp_passport_shown]`).
    pub(in crate::settings) licenses: Vec<String>,
    pub(in crate::settings) fines_due: Option<i64>,
    pub(in crate::settings) job: RpJob,
    pub(in crate::settings) job_kinds: Vec<RpJobKind>,
    pub(in crate::settings) license_kinds: Vec<RpLicense>,
    pub(in crate::settings) fines: Vec<RpFine>,
    pub(in crate::settings) shown: Option<RpShown>,
    /// LinkoArts (server-core's taxi, factions, homes and phone, 15 Dec 2026), each only where
    /// the server has it: the taxi (`taxi = 1`, `taxi_*`, `[rp_taxi_call]`), the faction
    /// (`faction*`, `rank*`, `on_duty`, `cuffed`, `[rp_member]`), the home (`home_*`,
    /// `[rp_home]`), the phone (`phone = 1`, `[rp_contact]`, `[rp_sms]`, `[rp_dispatch]`).
    pub(in crate::settings) taxi: RpTaxi,
    pub(in crate::settings) taxi_calls: Vec<RpTaxiCall>,
    pub(in crate::settings) faction: RpFaction,
    pub(in crate::settings) members: Vec<RpMember>,
    pub(in crate::settings) home: RpHomeNow,
    pub(in crate::settings) homes: Vec<RpHome>,
    pub(in crate::settings) phone: bool,
    pub(in crate::settings) contacts: Vec<RpContact>,
    pub(in crate::settings) sms: Vec<RpSms>,
    pub(in crate::settings) dispatch: Vec<RpDispatch>,
    /// LinkoArts (property, garage and places, 15 Dec 2026), each only where the server has it:
    /// property for sale and owned (`property = 1`, `[rp_property]`, `[rp_owned]`,
    /// `property_tax_days_max`), the garage (`garage = 1`, `[rp_vehicle]`), the places of the RP
    /// map (`[rp_place]`) and the mod's keys for «Как играть на РП» (`[rp_key]`).
    pub(in crate::settings) property: bool,
    pub(in crate::settings) property_tax_days_max: Option<i64>,
    pub(in crate::settings) properties: Vec<RpProperty>,
    pub(in crate::settings) owned: Vec<RpOwned>,
    pub(in crate::settings) garage: bool,
    pub(in crate::settings) vehicles: Vec<RpVehicle>,
    pub(in crate::settings) places: Vec<RpPlace>,
    pub(in crate::settings) keys: Vec<RpKey>,
    /// LinkoArts (elections, licence tests, applications, arrests, 15 Dec 2026), each only where
    /// the server has it: the mayor's election and panel (`election*`, `mayor*`, `tax*`,
    /// `police_chief`, `[rp_candidate]`), the licence test at its point (`exam*`,
    /// `[rp_exam_answer]`), applying to a faction and the applications to it (`apply_at`,
    /// `apply_title`, `applied`, `[rp_application]`), held by the police (`arrest*`, `bail`,
    /// `lawyer_state`, `lawyer_name`, `silent`, `[rp_charge]`), a lawyer's calls (`lawyer = 1`,
    /// `[rp_lawyer_call]`), a policeman's suspects and the charges to book them on
    /// (`[rp_suspect]`, `[rp_charge_kind]`).
    pub(in crate::settings) election: RpElection,
    pub(in crate::settings) candidates: Vec<RpCandidate>,
    pub(in crate::settings) exam: RpExam,
    pub(in crate::settings) exam_answers: Vec<RpExamAnswer>,
    pub(in crate::settings) apply_at: String,
    pub(in crate::settings) apply_title: String,
    pub(in crate::settings) applied: String,
    pub(in crate::settings) applications: Vec<RpApplication>,
    pub(in crate::settings) arrest: RpArrest,
    pub(in crate::settings) charges: Vec<RpCharge>,
    pub(in crate::settings) lawyer: bool,
    pub(in crate::settings) lawyer_calls: Vec<RpLawyerCall>,
    pub(in crate::settings) suspects: Vec<RpSuspect>,
    pub(in crate::settings) charge_kinds: Vec<RpCharge>,
    /// LinkoArts (the fire service, the police's units, the park's rangers, 15 Dec 2026), each
    /// only where the server has it: the unit on duty (`unit`, `unit_title`, `[rp_unit]`), the
    /// 911 calls kept for this player's service (`[rp_service_call]`), the cars and boats of the station
    /// the player stands at (`[rp_fleet]`), the fire near (`fire_id`, `fire_name`, `fire_hp`,
    /// `fire_dist_m`).
    pub(in crate::settings) service: RpDuty,
    /// LinkoArts (world-sync's places, 15 Dec 2026): a place's menu the player held E at
    /// (`open`: bank, licenses, car_shop; `open_seq` grows with each), the garage's places
    /// (`garage_slots`, `garage_used`) and the dealer's cars (`[rp_car]`, from `car_shop`).
    pub(in crate::settings) open: String,
    pub(in crate::settings) open_seq: u64,
    /// The id of the place that page was opened at (a property's, a business's).
    pub(in crate::settings) open_id: String,
    /// One's own property's page (server `house.rs`).
    pub(in crate::settings) house: RpHouse,
    /// The employer's window, and the job one is hired at (none: `job_hired` empty).
    pub(in crate::settings) employer: RpEmployer,
    pub(in crate::settings) job_hired: String,
    pub(in crate::settings) job_hired_title: String,
    /// LinkoArts (the police's tools, 15 Dec 2026): the tablet of the police on duty.
    pub(in crate::settings) tablet: RpTablet,
    /// LinkoArts (the police's departments, 15 Dec 2026): the parts `zone` and `department`.
    pub(in crate::settings) dept: RpDept,
    pub(in crate::settings) garage_slots: Option<i64>,
    pub(in crate::settings) garage_used: Option<i64>,
    pub(in crate::settings) cars: Vec<RpCar>,
    /// LinkoArts (civil jobs, 15 Dec 2026), each only where the mod writes it: the experience at
    /// every job (`[rp_work]`, from `work`), the orders, contracts and routes of the job under way
    /// (`[rp_job_order]`, `[rp_job_contract]`, `[rp_job_route]`, from `job_orders`), the open
    /// calls to a mechanic on shift (`[rp_mech_call]`) and the last mechanic's call of this
    /// player's, as client or mechanic (`[rp_mech]`).
    pub(in crate::settings) work: Vec<RpWork>,
    pub(in crate::settings) job_orders: Vec<RpJobOrder>,
    pub(in crate::settings) job_contracts: Vec<RpJobContract>,
    pub(in crate::settings) job_routes: Vec<RpJobRoute>,
    pub(in crate::settings) mech_calls: Vec<RpMechCall>,
    pub(in crate::settings) mech: Option<RpMech>,
    /// LinkoArts (RP businesses, 15 Dec 2026), on a server that has them (`business = 1`): the
    /// businesses (`[rp_biz]`), the card of one and its goods (`[rp_biz_card]`, `[rp_biz_good]`),
    /// the one managed (`[rp_biz_manage]` with `[rp_biz_upgrade]`, `[rp_biz_stock]`,
    /// `[rp_biz_staff]`, `[rp_biz_order]`, `[rp_biz_log]`), where this player works (`biz_job*`,
    /// `biz_shift`), a robbery under way (`biz_rob`: the business's id, `biz_rob_left_s`), the
    /// inventory (`[rp_item]`, `inventory_max`) and the supplies a trucker may haul (`[rp_supply]`,
    /// `supply_mine`: the one taken).
    pub(in crate::settings) business: bool,
    pub(in crate::settings) biz: Vec<RpBiz>,
    pub(in crate::settings) biz_card: Option<RpBizCard>,
    pub(in crate::settings) biz_goods: Vec<RpBizGood>,
    pub(in crate::settings) biz_manage: Option<RpBizManage>,
    pub(in crate::settings) biz_upgrades: Vec<RpBizUpgrade>,
    pub(in crate::settings) biz_stock: Vec<RpBizStock>,
    pub(in crate::settings) biz_staff: Vec<RpBizStaff>,
    pub(in crate::settings) biz_orders: Vec<RpBizOrder>,
    pub(in crate::settings) biz_log: Vec<RpBizLog>,
    pub(in crate::settings) biz_job: RpBizJob,
    pub(in crate::settings) biz_rob: String,
    pub(in crate::settings) biz_rob_left_s: Option<i64>,
    pub(in crate::settings) items: Vec<RpItem>,
    pub(in crate::settings) inventory_max: Option<i64>,
    pub(in crate::settings) supply: Vec<RpSupply>,
    pub(in crate::settings) supply_mine: String,
    /// LinkoArts (a newcomer's «Кем быть», the catalog of services and the application with an
    /// interview, 15 Dec 2026): the paths (`[rp_career]`), the services (`[rp_service]`), this
    /// player's own application and the last decision on it (`applied_*`, `interview_*`,
    /// `apply_result*`).
    pub(in crate::settings) careers: Vec<RpCareer>,
    pub(in crate::settings) services: Vec<RpService>,
    pub(in crate::settings) my_apply: RpMyApply,
    /// LinkoArts (server-core's city's life, rp-city-life, 15 Dec 2026): the news, the bank's
    /// loans and savings, the city's events, calls to one's service, the navigator, as the
    /// server's `rp_panel` parts give them (`news_*`, `bank_*`, `loan*`, `savings_*`, `event*`,
    /// `work_*`, `my_call*`, `nav`; [`RpCity::SECTIONS`]).
    pub(in crate::settings) city: RpCity,
    /// LinkoArts (complaints about faction employees and internal affairs, the server's
    /// `complaints.rs`, 15 Dec 2026): the keys `complaint_*` and `preview_*` and the sections
    /// `[rp_complaint*]` as they come, read by the menu's complaints pages.
    pub(in crate::settings) complaint_keys: Vec<(String, String)>,
    pub(in crate::settings) complaint_sections: Vec<(String, Vec<(String, String)>)>,
    /// LinkoArts (the RP criminal world, 15 Dec 2026): «Криминал».
    pub(in crate::settings) crime: RpCrime,
    /// LinkoArts (EMS deeper, 15 Dec 2026): a medic's calls, patients, kit; one's own wounds.
    pub(in crate::settings) ems: super::rpems::RpEms,
    /// LinkoArts (the RP state: the city, the court, the documents; the server's `gov/`, 15 Dec
    /// 2026): the state's keys of `[rp]` ([`gov_key`]) that no other page reads, and its sections
    /// ([`GOV_SECTIONS`]), as they come; read by the menu's pages «Город», «Суд», «Документы».
    pub(in crate::settings) gov_keys: Vec<(String, String)>,
    pub(in crate::settings) gov_sections: Vec<(String, Vec<(String, String)>)>,
}

/// A job's experience (`[rp_work]`): the level, the experience and the next level's (`None` at
/// the last), the pay's bonus (%), orders done, the rating (stars, `None` before any) and of how
/// many, the most a hour pays, the licence and the profession's test it needs (`has_licence`:
/// held), the vehicle at this level and the next one with its level, the kinds of order (`kind
/// = <id>|<level>|<open 1/0>|<title>`, one line each).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpWork {
    pub(in crate::settings) job: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) level: i64,
    pub(in crate::settings) xp: i64,
    pub(in crate::settings) next_xp: Option<i64>,
    pub(in crate::settings) bonus_pct: i64,
    pub(in crate::settings) orders: i64,
    pub(in crate::settings) rating: Option<f32>,
    pub(in crate::settings) rating_n: i64,
    pub(in crate::settings) hour_max: Option<i64>,
    pub(in crate::settings) licence: String,
    pub(in crate::settings) profession: String,
    pub(in crate::settings) has_licence: Option<bool>,
    pub(in crate::settings) vehicle: String,
    pub(in crate::settings) next_vehicle: String,
    pub(in crate::settings) next_vehicle_level: Option<i64>,
    pub(in crate::settings) kinds: Vec<RpWorkKind>,
}

/// A kind of order of a job (`[rp_work] kind`): from which level, open to this player now.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpWorkKind {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) level: i64,
    pub(in crate::settings) open: bool,
}

/// An order of the job under way to take instead (`[rp_job_order]`): its pay (% of the usual),
/// experience, fragile, urgent, the speed not to pass, and the level and rating it needs.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpJobOrder {
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) level: i64,
    pub(in crate::settings) mult_pct: Option<i64>,
    pub(in crate::settings) xp: Option<i64>,
    pub(in crate::settings) fragile: bool,
    pub(in crate::settings) urgent: bool,
    pub(in crate::settings) limit_kmh: Option<i64>,
    pub(in crate::settings) rating: Option<f32>,
    pub(in crate::settings) open: bool,
}

/// A business's contract, for a trucker (`[rp_job_contract]`): from which depot to where, what,
/// what it pays and how long it stands.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpJobContract {
    pub(in crate::settings) id: String,
    pub(in crate::settings) business: String,
    pub(in crate::settings) from: String,
    pub(in crate::settings) from_name: String,
    pub(in crate::settings) to: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) level: i64,
    pub(in crate::settings) pay: Option<i64>,
    pub(in crate::settings) left_s: Option<i64>,
    pub(in crate::settings) open: bool,
}

/// A bus route (`[rp_job_route]`): its stops, the level it needs.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpJobRoute {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) level: i64,
    pub(in crate::settings) stops: Option<i64>,
    pub(in crate::settings) open: bool,
}

/// An open call to the mechanics (`[rp_mech_call]`): `repair` or `tow`, who (`npc`: the city's),
/// how far, how long ago, what it pays, what they wrote, the car.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpMechCall {
    pub(in crate::settings) id: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) dist_m: Option<i64>,
    pub(in crate::settings) age_s: Option<i64>,
    pub(in crate::settings) npc: bool,
    pub(in crate::settings) fee: Option<i64>,
    pub(in crate::settings) text: String,
    pub(in crate::settings) vehicle: String,
}

/// The last mechanic's call of this player's (`[rp_mech]`): `state` waiting, accepted, towing,
/// done or cancelled; `role` client or mechanic (empty from a mod that does not say); the client's
/// and the mechanic's names, the car, the fee, whether it may be rated now (`rate = 1`), and the
/// server's words.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpMech {
    pub(in crate::settings) state: String,
    pub(in crate::settings) id: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) role: String,
    pub(in crate::settings) client: String,
    pub(in crate::settings) mechanic: String,
    pub(in crate::settings) vehicle: String,
    pub(in crate::settings) fee: Option<i64>,
    pub(in crate::settings) rate: bool,
    pub(in crate::settings) message: String,
}

/// A business of the server's list (`[rp_biz]`): its type (`btype`: shop, fuel, workshop, dealer,
/// bar, gunshop, taxi, logistics; `type_title`: the server's word for it), whether a player owns
/// it (`owned`, `owner`; else the city sells there), open or shut, and this player's part in it
/// (`mine`: owner, manager, worker; empty: none).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBiz {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) btype: String,
    pub(in crate::settings) type_title: String,
    pub(in crate::settings) area: String,
    pub(in crate::settings) price: i64,
    pub(in crate::settings) tax_day: Option<i64>,
    pub(in crate::settings) owned: bool,
    pub(in crate::settings) owner: String,
    pub(in crate::settings) open: bool,
    pub(in crate::settings) mine: String,
    pub(in crate::settings) dist_m: Option<i64>,
}

/// The business whose card the server sent last (`[rp_biz_card]`): as [`RpBiz`], with whether one
/// of its own stands the shift (`staffed`) and how long until it may be robbed again
/// (`rob_ready_s`; 0: now).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizCard {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) btype: String,
    pub(in crate::settings) type_title: String,
    pub(in crate::settings) owner: String,
    pub(in crate::settings) owned: bool,
    pub(in crate::settings) open: bool,
    pub(in crate::settings) staffed: bool,
    pub(in crate::settings) price: Option<i64>,
    pub(in crate::settings) mine: String,
    pub(in crate::settings) rob_ready_s: Option<i64>,
}

/// A good of the card (`[rp_biz_good]`). `stock`: what the owner's store holds (`None`: the city
/// sells). `city`: sold at the city's price (no owner, or the store ran out and it is to order).
/// `effect`: item (into the inventory), or done at once (repair, refuel, weapon, ammo, armor,
/// nitro, car). `needs`: vehicle (one of the player's, out of the garage), weapon_license,
/// in_vehicle, or empty.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizGood {
    pub(in crate::settings) good: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) price: i64,
    pub(in crate::settings) base: Option<i64>,
    pub(in crate::settings) stock: Option<i64>,
    pub(in crate::settings) city: bool,
    pub(in crate::settings) effect: String,
    pub(in crate::settings) needs: String,
}

/// The business managed (`[rp_biz_manage]`, from the server's last `biz_manage`): this player's
/// `role` (owner, manager), the till (in the business, can be robbed) and the account (in the
/// bank), the loan and the most the bank lends, the tax a day, what is owed and how long it is
/// paid for, the upgrades' levels, the store's room for each good (`cap`), the wages for 15
/// minutes of a shift, and what was sold, earned and spent today and this week.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizManage {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) btype: String,
    pub(in crate::settings) role: String,
    pub(in crate::settings) open: bool,
    pub(in crate::settings) price: Option<i64>,
    pub(in crate::settings) sell_price: Option<i64>,
    pub(in crate::settings) till: Option<i64>,
    pub(in crate::settings) account: Option<i64>,
    pub(in crate::settings) loan: Option<i64>,
    pub(in crate::settings) loan_max: Option<i64>,
    pub(in crate::settings) tax_day: Option<i64>,
    pub(in crate::settings) tax_due: Option<i64>,
    pub(in crate::settings) tax_left_s: Option<i64>,
    pub(in crate::settings) security: Option<i64>,
    pub(in crate::settings) storage: Option<i64>,
    pub(in crate::settings) cap: Option<i64>,
    pub(in crate::settings) staffed: bool,
    pub(in crate::settings) wage_manager: Option<i64>,
    pub(in crate::settings) wage_worker: Option<i64>,
    pub(in crate::settings) day: RpBizStats,
    pub(in crate::settings) week: RpBizStats,
}

/// What a business sold (how many sales), earned and spent over a day or a week.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizStats {
    pub(in crate::settings) sales: Option<i64>,
    pub(in crate::settings) revenue: Option<i64>,
    pub(in crate::settings) spent: Option<i64>,
}

/// An upgrade of the business managed (`[rp_biz_upgrade]`): `what` (security, storage), its level
/// of `max`, what the next one costs.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizUpgrade {
    pub(in crate::settings) what: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) level: i64,
    pub(in crate::settings) max: i64,
    pub(in crate::settings) cost: Option<i64>,
}

/// A good of the store managed (`[rp_biz_stock]`): what a unit costs at the supplier, the base
/// price, the bounds the owner's price stays in, the price now, what the store holds and what is
/// on its way.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizStock {
    pub(in crate::settings) good: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) cost: Option<i64>,
    pub(in crate::settings) base: Option<i64>,
    pub(in crate::settings) min: Option<i64>,
    pub(in crate::settings) max: Option<i64>,
    pub(in crate::settings) price: i64,
    pub(in crate::settings) stock: i64,
    pub(in crate::settings) incoming: i64,
}

/// One of the staff (`[rp_biz_staff]`): `role` manager or worker, the wage for 15 minutes.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizStaff {
    pub(in crate::settings) passport: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) role: String,
    pub(in crate::settings) wage: Option<i64>,
    pub(in crate::settings) on_shift: bool,
    pub(in crate::settings) online: bool,
}

/// An order to the supplier not yet delivered (`[rp_biz_order]`): `state` open (waits for a
/// trucker), taken (by `by`) or express; `text`: what was ordered, in the mod's words.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizOrder {
    pub(in crate::settings) id: String,
    pub(in crate::settings) state: String,
    pub(in crate::settings) text: String,
    pub(in crate::settings) cost: Option<i64>,
    pub(in crate::settings) fee: Option<i64>,
    pub(in crate::settings) age_s: Option<i64>,
    pub(in crate::settings) by: String,
}

/// A line of the business's journal (`[rp_biz_log]`): when (unix seconds), who, what, how much.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizLog {
    pub(in crate::settings) at: u64,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) who: String,
    pub(in crate::settings) text: String,
    pub(in crate::settings) amount: Option<i64>,
}

/// Where this player works (`biz_job`: the business's id; empty: nowhere), as what and for what
/// wage, and whether a shift is on (`biz_shift`; an owner may stand one too, with no `biz_job`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpBizJob {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) role: String,
    pub(in crate::settings) wage: Option<i64>,
    pub(in crate::settings) shift: bool,
}

/// A thing of the inventory (`[rp_item]`): how many, and what using one does (`effect`: heal,
/// armor, repair, refuel, drunk; `amount`: how much of it).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpItem {
    pub(in crate::settings) item: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) n: i64,
    pub(in crate::settings) effect: String,
    pub(in crate::settings) amount: Option<i64>,
}

/// A supply a trucker may haul to a business (`[rp_supply]`): the order's id, the business (its
/// id, name, type), how many units, what the haul pays.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpSupply {
    pub(in crate::settings) id: String,
    pub(in crate::settings) biz: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) btype: String,
    pub(in crate::settings) units: Option<i64>,
    pub(in crate::settings) fee: Option<i64>,
    pub(in crate::settings) dist_m: Option<i64>,
    pub(in crate::settings) age_s: Option<i64>,
}

/// A path of «Кем быть» (`[rp_career]`): what one does, pays and needs, the first step and the
/// place to mark for it (`place_kind`: the nearest of that kind; else `place`), the step once the
/// licence `exam` is held (`then*`), its service of the catalog, whether one may join yet.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpCareer {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) what: String,
    pub(in crate::settings) pay: String,
    pub(in crate::settings) needs: String,
    pub(in crate::settings) first: String,
    pub(in crate::settings) place_kind: String,
    pub(in crate::settings) place: String,
    pub(in crate::settings) then: String,
    pub(in crate::settings) then_kind: String,
    pub(in crate::settings) then_place: String,
    pub(in crate::settings) exam: String,
    pub(in crate::settings) service: String,
    pub(in crate::settings) open: bool,
}

/// A service of the catalog (`[rp_service]`): its faction, its station (a place's id and name;
/// none: `place` empty), what it needs, the rank one enters at, who is on duty and online.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpService {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) faction: String,
    /// The police's department it is (its id; empty: not one), named in the application.
    pub(in crate::settings) dept: String,
    pub(in crate::settings) place: String,
    pub(in crate::settings) station: String,
    pub(in crate::settings) area: String,
    pub(in crate::settings) about: String,
    pub(in crate::settings) exam: String,
    pub(in crate::settings) needs: String,
    pub(in crate::settings) rank: String,
    pub(in crate::settings) on_duty: Option<i64>,
    pub(in crate::settings) members: Option<i64>,
    pub(in crate::settings) open: bool,
    pub(in crate::settings) dist_m: Option<i64>,
}

/// This player's open application (`applied` in [`Rp`] is its faction): its title, `state` open or
/// interview, the interview (unix s, the place's id and name, who set it); and, for a day, the last
/// decision (`result` accepted or rejected, its faction's title, the reason, when).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpMyApply {
    pub(in crate::settings) title: String,
    pub(in crate::settings) state: String,
    pub(in crate::settings) interview_at: Option<u64>,
    pub(in crate::settings) interview_place: String,
    pub(in crate::settings) interview_place_name: String,
    pub(in crate::settings) interview_by: String,
    pub(in crate::settings) result: String,
    pub(in crate::settings) result_title: String,
    pub(in crate::settings) result_reason: String,
    pub(in crate::settings) result_at: Option<u64>,
}

/// One entry of a section of the city's life, its keys as the mod wrote them.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct CityRow {
    pub(in crate::settings) section: &'static str,
    pub(in crate::settings) kv: Vec<(String, String)>,
}

impl CityRow {
    pub(in crate::settings) fn get(&self, k: &str) -> &str {
        self.kv.iter().find(|(x, _)| x == k).map_or("", |(_, v)| v.as_str())
    }

    pub(in crate::settings) fn num(&self, k: &str) -> Option<i64> {
        self.get(k).parse().ok()
    }

    pub(in crate::settings) fn flag(&self, k: &str) -> bool {
        self.get(k) == "1"
    }
}

/// The city's life: its keys of `[rp]` and its sections' entries, in the file's order.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpCity {
    pub(in crate::settings) keys: Vec<(String, String)>,
    pub(in crate::settings) rows: Vec<CityRow>,
}

impl RpCity {
    pub(in crate::settings) const SECTIONS: [&'static str; 13] = [
        "rp_news",
        "rp_ad_review",
        "rp_news_review",
        "rp_loan_term",
        "rp_pledge",
        "rp_loan_pay",
        "rp_savings_term",
        "rp_savings",
        "rp_credit",
        "rp_event",
        "rp_work_call",
        "rp_nav",
        "rp_nav_more",
    ];

    /// The section of a `[rp_…]` line, when it is one of the city's.
    pub(in crate::settings) fn section(line: &str) -> Option<&'static str> {
        let name = line.strip_prefix('[')?.strip_suffix(']')?;
        Self::SECTIONS.iter().copied().find(|s| *s == name)
    }

    /// Whether a key of `[rp]` is the city's.
    pub(in crate::settings) fn is_key(k: &str) -> bool {
        ["news_", "bank_", "loan", "savings_", "event", "work_", "my_call", "nav"].iter().any(|p| k.starts_with(p))
    }

    pub(in crate::settings) fn get(&self, k: &str) -> &str {
        self.keys.iter().find(|(x, _)| x == k).map_or("", |(_, v)| v.as_str())
    }

    pub(in crate::settings) fn num(&self, k: &str) -> Option<i64> {
        self.get(k).parse().ok()
    }

    pub(in crate::settings) fn flag(&self, k: &str) -> bool {
        self.get(k) == "1"
    }

    pub(in crate::settings) fn rows<'a>(&'a self, section: &'a str) -> impl Iterator<Item = &'a CityRow> + 'a {
        self.rows.iter().filter(move |r| r.section == section)
    }
}

/// The sections of the RP state (the parts `city`, `budget`, `docs`, `court`, `court_case` of the
/// server's `rp_panel`), by their exact names: `[rp_charge]`, `[rp_charge_kind]` and the like are
/// other pages'.
const GOV_SECTIONS: [&str; 14] = [
    "rp_official",
    "rp_law",
    "rp_bill",
    "rp_budget_line",
    "rp_business_reg",
    "rp_permit",
    "rp_doc_kind",
    "rp_permit_request",
    "rp_gun_request",
    "rp_court_case",
    "rp_warrant_request",
    "rp_case_charge",
    "rp_case_evidence",
    "rp_case_line",
];

/// Whether `[rp]`'s key `k` is the RP state's. Asked only of a key no other page reads (the
/// mayor's `tax`, `tax_min`, `tax_max`, the arrest's `bail`, `lawyer` and the rest keep theirs).
fn gov_key(k: &str) -> bool {
    matches!(
        k,
        "city" | "tax_property" | "benefit" | "office" | "office_title" | "council" | "judge" | "prosecutor" | "bonus_max" | "spend_left"
            | "budget" | "docs" | "gun" | "biz_fee" | "biz_max" | "court" | "appeal_fee" | "claim_max" | "bail_min" | "bail_max"
    ) || ["city_", "tax_income", "tax_business", "salary_", "benefit_", "budget_", "doc_", "gun_", "court_", "case_"].iter().any(|p| k.starts_with(p))
}

/// A car the dealer sells (`[rp_car]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpCar {
    pub(in crate::settings) model: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) group: String,
    pub(in crate::settings) price: i64,
}

/// The criminal world of an RP server (gangs, territories, robberies, the black market, and for
/// the police on duty the incidents), as the server sends it and the online mod writes it: the
/// keys of `[rp]` that are its own ([`RpCrime::is_key`]) and its sections in the file's order
/// ([`RpCrime::SECTIONS`]), each a row of keys. Read by name (`look::player::crime`): a key the
/// server adds needs nothing here.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpCrime {
    pub(in crate::settings) keys: Vec<(String, String)>,
    pub(in crate::settings) rows: Vec<(String, Vec<(String, String)>)>,
}

impl RpCrime {
    pub(in crate::settings) const SECTIONS: [&'static str; 14] = [
        "rp_crime_item",
        "rp_home_alarm",
        "rp_gang_member",
        "rp_gang_stash",
        "rp_gang_log",
        "rp_gang_base",
        "rp_turf",
        "rp_market_item",
        "rp_heist_talk",
        "rp_incident",
        "rp_crime_wanted",
        "rp_evidence",
        "rp_incident_suspect",
        "rp_frisk_item",
    ];

    /// Whether `[rp]`'s key `k` is the criminal world's.
    pub(in crate::settings) fn is_key(k: &str) -> bool {
        const EXACT: [&str; 13] = ["crime", "crimes", "dirty", "mask", "launder_pct", "gang", "mafia_price", "war", "market", "heist", "incident", "run_to", "run_left_s"];
        const STARTS: [&str; 7] = ["crime_", "gang_", "war_", "market_", "heist_", "incident_", "frisk_"];
        EXACT.contains(&k) || STARTS.iter().any(|p| k.starts_with(p))
    }

    /// Whether the server sent the key at all (`gang =` is a player without a gang).
    pub(in crate::settings) fn has(&self, k: &str) -> bool {
        self.keys.iter().any(|(name, _)| name == k)
    }

    /// The key's value, empty when the server sent none. Two parts may carry one key (`dirty` is
    /// the bag's and the market's): the mod writes the part that came last after the others.
    pub(in crate::settings) fn key(&self, k: &str) -> &str {
        self.keys.iter().rev().find(|(name, _)| name == k).map_or("", |(_, v)| v.as_str())
    }

    /// A yes: the mod writes a boolean as `1`.
    pub(in crate::settings) fn flag(&self, k: &str) -> bool {
        matches!(self.key(k), "1" | "true")
    }

    pub(in crate::settings) fn num(&self, k: &str) -> Option<i64> {
        self.key(k).parse().ok()
    }

    /// The rows of the section `name` (`rp_turf`), in the file's order.
    pub(in crate::settings) fn section<'a>(&'a self, name: &'a str) -> impl Iterator<Item = &'a [(String, String)]> + 'a {
        self.rows.iter().filter(move |(n, _)| n == name).map(|(_, row)| row.as_slice())
    }
}

/// The mayor's election (`stage`: nominate, vote, done; empty: none) and the mayor's panel.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpElection {
    pub(in crate::settings) stage: String,
    pub(in crate::settings) left_s: Option<i64>,
    pub(in crate::settings) fee: Option<i64>,
    /// `candidate` or `voted`, and for whom.
    pub(in crate::settings) me: String,
    pub(in crate::settings) vote: String,
    pub(in crate::settings) winner: String,
    pub(in crate::settings) mayor_name: String,
    /// This player is the mayor: the tax and its bounds (%), the chief of police.
    pub(in crate::settings) mayor: bool,
    pub(in crate::settings) tax: Option<i64>,
    pub(in crate::settings) tax_min: Option<i64>,
    pub(in crate::settings) tax_max: Option<i64>,
    pub(in crate::settings) police_chief: String,
}

/// A candidate (`[rp_candidate]`): `votes` once it is done.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpCandidate {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) program: String,
    pub(in crate::settings) votes: Option<i64>,
    pub(in crate::settings) me: bool,
}

/// The licence test at its point (`kind` empty: none; `state` ready, asking, passed, failed).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpExam {
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) price: Option<i64>,
    pub(in crate::settings) state: String,
    pub(in crate::settings) q: i64,
    pub(in crate::settings) total: i64,
    pub(in crate::settings) right: i64,
    pub(in crate::settings) need: i64,
    pub(in crate::settings) question: String,
}

/// An answer to the test's question (`[rp_exam_answer]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpExamAnswer {
    pub(in crate::settings) id: String,
    pub(in crate::settings) text: String,
}

/// The services' part of `[rp]` (the fire service, the police's units, the rangers).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpDuty {
    pub(in crate::settings) unit: String,
    pub(in crate::settings) unit_title: String,
    /// The point of the round walked now (`beat_name`), and how many were.
    pub(in crate::settings) beat: String,
    pub(in crate::settings) beat_n: i64,
    pub(in crate::settings) units: Vec<RpUnit>,
    pub(in crate::settings) calls: Vec<RpCall>,
    pub(in crate::settings) fleet: Vec<RpFleet>,
    pub(in crate::settings) fire_id: String,
    pub(in crate::settings) fire_name: String,
    /// What is left of the fire near, 1–100.
    pub(in crate::settings) fire_hp: Option<i64>,
    pub(in crate::settings) fire_dist_m: Option<i64>,
}

/// A unit of this player's service (`[rp_unit]`): `open` to their rank, `on` the one they are in.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpUnit {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) open: bool,
    pub(in crate::settings) on: bool,
}

/// A 911 call kept for this player's service (`[rp_service_call]`): `taken` by someone, `mine` by this
/// player, `by` who took it.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpCall {
    pub(in crate::settings) id: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) text: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) dist_m: Option<i64>,
    pub(in crate::settings) age_min: Option<i64>,
    pub(in crate::settings) taken: bool,
    pub(in crate::settings) mine: bool,
    pub(in crate::settings) by: String,
}

/// A car or a boat of the station the player stands at (`[rp_fleet]`): `open` to their rank and unit.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpFleet {
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) model: String,
    pub(in crate::settings) open: bool,
}

/// An application to this leader's faction (`[rp_application]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpApplication {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) passport: String,
    pub(in crate::settings) text: String,
    pub(in crate::settings) at: u64,
    /// The form's experience and time online, where it was filed (`place`, `catalog`), `state` open
    /// or interview, and the interview set (unix s, the place's id and name, by whom).
    pub(in crate::settings) exp: String,
    pub(in crate::settings) hours: String,
    pub(in crate::settings) via: String,
    pub(in crate::settings) state: String,
    pub(in crate::settings) interview_at: Option<u64>,
    pub(in crate::settings) interview_place: String,
    pub(in crate::settings) interview_place_name: String,
    pub(in crate::settings) interview_by: String,
}

/// Held by the police (`state` held or jailed; empty: free): by whom, the time, the bail, the
/// lawyer asked for, silence.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpArrest {
    pub(in crate::settings) state: String,
    pub(in crate::settings) by: String,
    pub(in crate::settings) left_s: Option<i64>,
    pub(in crate::settings) term_s: Option<i64>,
    pub(in crate::settings) bail: Option<i64>,
    pub(in crate::settings) lawyer_state: String,
    pub(in crate::settings) lawyer_name: String,
    pub(in crate::settings) silent: bool,
}

/// A charge (`[rp_charge]` of the one held, `[rp_charge_kind]` to book on).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpCharge {
    pub(in crate::settings) code: String,
    /// `crime` or `admin` (a fine on the spot); empty from a server that does not say.
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) term_s: Option<i64>,
    pub(in crate::settings) fine: Option<i64>,
}

/// A call to the lawyers (`[rp_lawyer_call]`): `mine`, taken by this one.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpLawyerCall {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) passport: String,
    pub(in crate::settings) charges: String,
    pub(in crate::settings) term_s: Option<i64>,
    pub(in crate::settings) bail: Option<i64>,
    pub(in crate::settings) dist_m: Option<i64>,
    pub(in crate::settings) mine: bool,
}

/// The tablet of the police on duty, as the RP server sends it and the online mod writes it: the
/// keys of `[rp]` that are the tablet's ([`RpTablet::is_key`]: `tablet`, `police_rank`,
/// `police_lead`, `anpr*`, `calls_open`, `raid*`, `plate*`, `person_*`, `bodycam*`, `kit*`, `radio`,
/// `siren`, `spot`) and its sections in the file's order ([`RpTablet::SECTIONS`]), each a row of
/// keys. Read by name (`look::player::police`): a key the server adds needs nothing here.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpTablet {
    pub(in crate::settings) keys: Vec<(String, String)>,
    pub(in crate::settings) rows: Vec<(String, Vec<(String, String)>)>,
}

impl RpTablet {
    pub(in crate::settings) const SECTIONS: [&'static str; 11] = ["rp_wanted", "rp_call", "rp_warrant", "rp_stolen", "rp_intruder", "rp_raid_found", "rp_bodycam", "rp_person_case", "rp_person_fine", "rp_person_vehicle", "rp_person_property"];

    /// Whether `[rp]`'s key `k` is the tablet's.
    pub(in crate::settings) fn is_key(k: &str) -> bool {
        const EXACT: [&str; 10] = ["tablet", "police_rank", "police_lead", "calls_open", "radio", "siren", "spot", "police_fine_max", "police_fine_m", "law_ticket_m"];
        const STARTS: [&str; 7] = ["anpr", "raid", "plate", "person_", "bodycam", "kit", "cuff"];
        EXACT.contains(&k) || STARTS.iter().any(|p| k.starts_with(p))
    }

    /// The key's value, empty when the server sent none.
    pub(in crate::settings) fn key(&self, k: &str) -> &str {
        self.keys.iter().rev().find(|(name, _)| name == k).map_or("", |(_, v)| v.as_str())
    }

    pub(in crate::settings) fn flag(&self, k: &str) -> bool {
        self.key(k) == "1"
    }

    pub(in crate::settings) fn num(&self, k: &str) -> Option<i64> {
        self.key(k).parse().ok()
    }

    /// The rows of the section `name` (`rp_call`), in the file's order.
    pub(in crate::settings) fn section<'a>(&'a self, name: &'a str) -> impl Iterator<Item = &'a [(String, String)]> + 'a {
        self.rows.iter().filter(move |(n, _)| n == name).map(|(_, row)| row.as_slice())
    }
}

/// The police's department and the zone the player stands in, as the RP server sends them (the
/// parts `zone` and `department` of `rp_panel`) and the online mod writes them: the keys of `[rp]`
/// that are theirs ([`RpDept::is_key`]: `dept*`, `division*`, `zone*`, `in_zone`, `car*`) and the
/// sections [`RpDept::SECTIONS`] in the file's order, each a row of keys. Read by name
/// (`look::player::dept`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpDept {
    pub(in crate::settings) keys: Vec<(String, String)>,
    pub(in crate::settings) rows: Vec<(String, Vec<(String, String)>)>,
}

impl RpDept {
    pub(in crate::settings) const SECTIONS: [&'static str; 5] = ["rp_dept_member", "rp_division", "rp_fleet_car", "rp_dept_call", "rp_dept"];

    /// Whether `[rp]`'s key `k` is the department's or the zone's.
    pub(in crate::settings) fn is_key(k: &str) -> bool {
        const EXACT: [&str; 12] = ["dept", "division", "division_title", "divisions", "zone", "zone_title", "zone_short", "zone_kind", "in_zone", "car", "car_title", "car_model"];
        EXACT.contains(&k) || k == "car_plate" || k.starts_with("dept_")
    }

    /// The key's value, empty when the server sent none.
    pub(in crate::settings) fn key(&self, k: &str) -> &str {
        self.keys.iter().rev().find(|(name, _)| name == k).map_or("", |(_, v)| v.as_str())
    }

    pub(in crate::settings) fn flag(&self, k: &str) -> bool {
        self.key(k) == "1"
    }

    /// The rows of the section `name` (`rp_fleet_car`), in the file's order.
    pub(in crate::settings) fn section<'a>(&'a self, name: &'a str) -> impl Iterator<Item = &'a [(String, String)]> + 'a {
        self.rows.iter().filter(move |(n, _)| n == name).map(|(_, row)| row.as_slice())
    }
}

/// The employer's window (`[rp_employer]`, a job; `[rp_employer_need]`, `[rp_employer_button]`):
/// its sections in the file's order, each a row of keys, read by name (`look::player::employer`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpEmployer {
    pub(in crate::settings) rows: Vec<(String, Vec<(String, String)>)>,
}

impl RpEmployer {
    pub(in crate::settings) const SECTIONS: [&'static str; 3] = ["rp_employer", "rp_employer_need", "rp_employer_button"];

    /// The rows of the section `name` (`rp_employer_need`), in the file's order.
    pub(in crate::settings) fn section<'a>(&'a self, name: &'a str) -> impl Iterator<Item = &'a [(String, String)]> + 'a {
        self.rows.iter().filter(move |(n, _)| n == name).map(|(_, row)| row.as_slice())
    }
}

/// One's own property's page (the part `property` of the server's `rp_panel`, `house.rs`): the keys
/// of `[rp]` that are its (`property`, its id, and `property_*`) and the sections
/// [`RpHouse::SECTIONS`] in the file's order, each a row of keys. Read by name
/// (`look::player::house`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpHouse {
    pub(in crate::settings) keys: Vec<(String, String)>,
    pub(in crate::settings) rows: Vec<(String, Vec<(String, String)>)>,
}

impl RpHouse {
    pub(in crate::settings) const SECTIONS: [&'static str; 3] = ["rp_property_action", "rp_property_key", "rp_property_stash"];

    /// The key's value, empty when the server sent none.
    pub(in crate::settings) fn key(&self, k: &str) -> &str {
        self.keys.iter().rev().find(|(name, _)| name == k).map_or("", |(_, v)| v.as_str())
    }

    pub(in crate::settings) fn num(&self, k: &str) -> i64 {
        self.key(k).parse().unwrap_or(0)
    }

    /// The property the page is of, empty for none.
    pub(in crate::settings) fn id(&self) -> &str {
        self.key("property")
    }

    /// The rows of the section `name` (`rp_property_key`), in the file's order.
    pub(in crate::settings) fn section<'a>(&'a self, name: &'a str) -> impl Iterator<Item = &'a [(String, String)]> + 'a {
        self.rows.iter().filter(move |(n, _)| n == name).map(|(_, row)| row.as_slice())
    }
}

/// A suspect, for the police on duty (`[rp_suspect]`): wanted stars and why, held already.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpSuspect {
    pub(in crate::settings) uid: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) passport: String,
    pub(in crate::settings) stars: u8,
    pub(in crate::settings) reason: String,
    pub(in crate::settings) dist_m: Option<i64>,
    pub(in crate::settings) held: bool,
    /// Led by this policeman, seated in his car (when the mod says).
    pub(in crate::settings) escort: bool,
    pub(in crate::settings) seated: bool,
    /// Who put the cuffs on; whether this policeman takes them off freely (`free`) or says why
    /// (`reason`), and why so. Empty from a server that does not say: freely.
    pub(in crate::settings) held_by: String,
    pub(in crate::settings) uncuff: String,
    pub(in crate::settings) uncuff_why: String,
    /// Where they are (`zone_title`) and the department leading the case (`lead`, its title and
    /// short name).
    pub(in crate::settings) zone_title: String,
    pub(in crate::settings) lead: String,
    pub(in crate::settings) lead_title: String,
    pub(in crate::settings) lead_short: String,
}

/// Property for sale (`[rp_property]`): `sold`, someone else's already.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpProperty {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) price: i64,
    pub(in crate::settings) tax_day: Option<i64>,
    pub(in crate::settings) area: String,
    pub(in crate::settings) dist_m: Option<i64>,
    pub(in crate::settings) sold: bool,
}

/// Property owned (`[rp_owned]`): the tax paid ahead (`tax_left_s`; 0 or less: owed), what is
/// owed, and what selling it gives.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpOwned {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) tax_day: Option<i64>,
    pub(in crate::settings) tax_left_s: Option<i64>,
    pub(in crate::settings) tax_due: Option<i64>,
    pub(in crate::settings) sell_price: Option<i64>,
}

/// A vehicle of the character's (`[rp_vehicle]`): `state` garage, out or impound (`fee` to get it
/// back).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpVehicle {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) plate: String,
    pub(in crate::settings) state: String,
    pub(in crate::settings) fee: Option<i64>,
    pub(in crate::settings) model: String,
    pub(in crate::settings) sell_price: Option<i64>,
}

/// A place of the RP map (`[rp_place]`): its kind (`kind_title` for one F10 does not know).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpPlace {
    pub(in crate::settings) id: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) kind_title: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) dist_m: Option<i64>,
}

/// A key of the mod's, for «Как играть на РП» (`[rp_key]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpKey {
    pub(in crate::settings) key: String,
    pub(in crate::settings) text: String,
}

/// The taxi: whether the server has it, whether this player drives one on duty, and the ride
/// under way (`state`: waiting, accepted, riding, done, cancelled; `role`: passenger, driver).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpTaxi {
    pub(in crate::settings) offered: bool,
    pub(in crate::settings) duty: bool,
    pub(in crate::settings) state: String,
    pub(in crate::settings) id: String,
    pub(in crate::settings) role: String,
    pub(in crate::settings) other: String,
    pub(in crate::settings) fare: Option<i64>,
    pub(in crate::settings) message: String,
    /// LinkoArts (civil jobs): the ride's tariff (`taxi_tariff_title`), and whether the passenger
    /// may rate the ride now (`taxi_rate = 1`, after `taxi {state: done, rate: true}`).
    pub(in crate::settings) tariff_title: String,
    pub(in crate::settings) rate: bool,
    /// The driver's car on the line (`taxi_car`: `rent`, or `own`), what the rent was, whose taxi.
    pub(in crate::settings) car: String,
    pub(in crate::settings) rent: Option<i64>,
    pub(in crate::settings) company: String,
}

/// An open call, for a driver on duty (`[rp_taxi_call]`): its tariff, and for the city's ride
/// (`npc = 1`) where to and the fare.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpTaxiCall {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) dist_m: Option<i64>,
    pub(in crate::settings) age_s: Option<i64>,
    pub(in crate::settings) tariff_title: String,
    pub(in crate::settings) npc: bool,
    pub(in crate::settings) to: String,
    pub(in crate::settings) fare: Option<i64>,
}

/// The character's faction (`police`, `ems`; empty: none), rank 1–5, on duty, in cuffs.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpFaction {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) rank: u8,
    pub(in crate::settings) rank_title: String,
    pub(in crate::settings) on_duty: bool,
    pub(in crate::settings) cuffed: bool,
}

/// A member of the faction online (`[rp_member]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpMember {
    pub(in crate::settings) uid: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) passport: String,
    pub(in crate::settings) rank: u8,
    pub(in crate::settings) on_duty: bool,
}

/// The home rented now (`home_id` empty: none) and the most days one may rent ahead.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpHomeNow {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) left_s: Option<i64>,
    pub(in crate::settings) days_max: Option<i64>,
}

/// A place to rent (`[rp_home]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpHome {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) price_day: i64,
}

/// A contact (`[rp_contact]`): the number (a passport's) and its name or note.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpContact {
    pub(in crate::settings) passport: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) note: String,
}

/// An SMS received (`[rp_sms]`, the newest last).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpSms {
    pub(in crate::settings) from: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) text: String,
    pub(in crate::settings) at: u64,
}

/// A call to the service this player is on duty for (`[rp_dispatch]`, the newest last).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpDispatch {
    pub(in crate::settings) service: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) passport: String,
    pub(in crate::settings) text: String,
    pub(in crate::settings) at: u64,
}

/// The shift (`[rp]`'s `job_*`): which job, whether on it, the point to reach and what it pays,
/// what this shift earned, deliveries made, and what may still be earned this hour.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpJob {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) active: bool,
    pub(in crate::settings) point: String,
    pub(in crate::settings) pay: Option<i64>,
    pub(in crate::settings) earned: Option<i64>,
    pub(in crate::settings) deliveries: Option<i64>,
    pub(in crate::settings) hour_left: Option<i64>,
    /// What to do now (`job_step`: go, hold, back, wait), the key to hold (`job_key`), how far the
    /// mark is (`job_dist_m`), and the mod's own words for it (`job_hint`), shown as they are.
    pub(in crate::settings) step: String,
    pub(in crate::settings) key: String,
    pub(in crate::settings) dist_m: Option<i64>,
    pub(in crate::settings) hint: String,
    /// LinkoArts (civil jobs, 15 Dec 2026): the job's level, experience and the next level's,
    /// the pay's bonus (%), the rating (stars, `None` before any); the order under way (`job_order`
    /// its kind, `job_order_title`, `job_fragile`, `job_crashes`, `job_urgent_left_s`,
    /// `job_limit_kmh`); what is gathered of a batch and its pay waiting to be handed in
    /// (`job_carried`, `job_batch`, `job_pending`); the bus's route and stop (`job_route_title`,
    /// `job_route_stop`, `job_route_stops`); the work vehicle (`job_vehicle`, its
    /// model's code, and `job_vehicle_name`, the server's name of it; empty from an older server).
    pub(in crate::settings) level: Option<i64>,
    pub(in crate::settings) xp: Option<i64>,
    pub(in crate::settings) next_xp: Option<i64>,
    pub(in crate::settings) bonus_pct: Option<i64>,
    pub(in crate::settings) rating: Option<f32>,
    pub(in crate::settings) order: String,
    pub(in crate::settings) order_title: String,
    pub(in crate::settings) fragile: bool,
    pub(in crate::settings) crashes: Option<i64>,
    pub(in crate::settings) urgent_left_s: Option<i64>,
    pub(in crate::settings) limit_kmh: Option<i64>,
    pub(in crate::settings) carried: Option<i64>,
    pub(in crate::settings) batch: Option<i64>,
    pub(in crate::settings) pending: Option<i64>,
    pub(in crate::settings) route_title: String,
    pub(in crate::settings) route_stop: Option<i64>,
    pub(in crate::settings) route_stops: Option<i64>,
    pub(in crate::settings) vehicle: String,
    pub(in crate::settings) vehicle_name: String,
}

/// A job the server offers (`[rp_job_kind]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpJobKind {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
}

/// A licence the server sells (`[rp_license]`): `car`, `air`, `weapon`.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpLicense {
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) price: Option<i64>,
}

/// A fine (`[rp_fine]`): its id, amount, reason, who wrote it, when (unix seconds), and how long
/// until it blocks buying cars (`due_s`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpFine {
    pub(in crate::settings) id: String,
    pub(in crate::settings) amount: i64,
    pub(in crate::settings) reason: String,
    pub(in crate::settings) by: String,
    pub(in crate::settings) at: u64,
    pub(in crate::settings) due_s: Option<i64>,
}

/// A passport another player showed (`[rp_passport_shown]`; `seq` grows with each one shown).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpShown {
    pub(in crate::settings) seq: u64,
    pub(in crate::settings) from: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) passport: String,
    pub(in crate::settings) born: String,
    pub(in crate::settings) age: Option<i64>,
    pub(in crate::settings) sex: String,
}

/// A raising under way (`[rp_reviving]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpReviving {
    pub(in crate::settings) uid: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) by: String,
    pub(in crate::settings) by_name: String,
    pub(in crate::settings) left_s: u64,
}

impl Lobby {
    /// How many are on the server: the mod's `players` counts the others only, so this player and
    /// those named, when they are more.
    pub(in crate::settings) fn online(&self) -> u32 {
        let here = self.members.iter().filter(|m| m.state != "left").count();
        self.players.max(1 + u32::try_from(here).unwrap_or(0))
    }
}

impl Rp {
    /// The character's name, «Иван Петров».
    pub(in crate::settings) fn name(&self) -> String {
        format!("{} {}", self.first_name, self.last_name).trim().to_owned()
    }

    /// Whether the character is made (its passport given).
    pub(in crate::settings) fn has_char(&self) -> bool {
        !self.passport.is_empty() && !self.need_char
    }
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpLog {
    pub(in crate::settings) at: u64,
    pub(in crate::settings) acct: String,
    pub(in crate::settings) delta: i64,
    pub(in crate::settings) after: Option<i64>,
    pub(in crate::settings) reason: String,
    pub(in crate::settings) other: String,
    /// The other side's name, when the server says it.
    pub(in crate::settings) other_name: String,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpStart {
    /// The account has two characters and none is picked (`slot_need`); the slots (`[rp_slots]`:
    /// slot, name, role, used).
    pub(in crate::settings) slot_need: bool,
    pub(in crate::settings) slots: Vec<(String, String, String, bool)>,
    pub(in crate::settings) char_slot: String,
    pub(in crate::settings) char_role: String,
    /// The editor's step (`sex`, `base`, `tattoo`, `clothes`, `save`; empty: not in the editor) and
    /// what is picked at each; the mod's refusal in plain words.
    pub(in crate::settings) step: String,
    pub(in crate::settings) sex: String,
    pub(in crate::settings) base: String,
    pub(in crate::settings) tattoo: Vec<String>,
    pub(in crate::settings) clothes: Vec<(String, String)>,
    pub(in crate::settings) refused: String,
    /// The base's model put on (`char_model`): `going`, `ok`, `error:<why>`.
    pub(in crate::settings) model: String,
    /// The arrival is to be picked (`spawn_need`), the one picked (`backstory`), and the choices
    /// (`[rp_spawn]`: id, title, where, the story, icon).
    pub(in crate::settings) spawn_need: bool,
    pub(in crate::settings) backstory: String,
    pub(in crate::settings) spawns: Vec<[String; 5]>,
    /// The bases (`[rp_base]`: id, name, sex, a preset), the wardrobe (`[rp_wardrobe]`: id, name,
    /// slot), the tattoos (`[rp_tattoo]`: id, name, zone).
    pub(in crate::settings) bases: Vec<(String, String, String, bool)>,
    pub(in crate::settings) wardrobe: Vec<[String; 3]>,
    pub(in crate::settings) tattoos: Vec<[String; 3]>,
}

/// Where a newcomer sleeps (RP start's `rpstart.rs`): the guide's word and its hotels, the shack at
/// hand, one's own shack, and the alarm while another breaks its lock.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpStay {
    pub(in crate::settings) guide: Option<RpGuide>,
    pub(in crate::settings) shack: Option<RpShack>,
    /// The things of one put out of a shack (`[rp_frozen]`): the shack, the item, its name, how many.
    pub(in crate::settings) frozen: Vec<(String, String, String, i64)>,
    /// One's own shack (`[rp] shack`) and the locks one has (`locks`).
    pub(in crate::settings) own: String,
    pub(in crate::settings) locks: String,
    /// The shack whose lock is being broken (`shack_alarm`) and the seconds left of it.
    pub(in crate::settings) alarm: String,
    pub(in crate::settings) alarm_left_s: Option<u64>,
    /// How many times the server sent the guide and a shack's page (`guide_seq`, `shack_seq`), from
    /// a mod that counts them.
    pub(in crate::settings) guide_seq: Option<u64>,
    pub(in crate::settings) shack_seq: Option<u64>,
}

/// `[rp_guide]` (title, hello, the hotel marked), `[rp_guide_step]` (id, title, text) and the
/// hotels near with rooms free (`[rp_hotel]`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpGuide {
    pub(in crate::settings) title: String,
    pub(in crate::settings) hello: String,
    pub(in crate::settings) mark: String,
    pub(in crate::settings) steps: Vec<[String; 3]>,
    pub(in crate::settings) hotels: Vec<RpHotel>,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpHotel {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) stars: u8,
    pub(in crate::settings) day: Option<i64>,
    pub(in crate::settings) week: Option<i64>,
    pub(in crate::settings) free: Option<i64>,
    /// Metres from the player when the guide spoke.
    pub(in crate::settings) dist: Option<f32>,
}

/// `[rp_shack]`: the trailer or the abandoned house at hand.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpShack {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    /// `trailer` or `house`.
    pub(in crate::settings) kind: String,
    /// `free`, `taken`.
    pub(in crate::settings) state: String,
    pub(in crate::settings) owner: String,
    /// Its owner is away: «спит» on the bed.
    pub(in crate::settings) asleep: bool,
    /// A break-in under way: the seconds left of it.
    pub(in crate::settings) break_left_s: Option<u64>,
    /// The owner called the police: it cannot be claimed now.
    pub(in crate::settings) blocked: bool,
    pub(in crate::settings) locks: String,
    /// What the server lets this player do there (`take`, `break`, `claim`, `leave`, …).
    pub(in crate::settings) can: Vec<String>,
}

/// `a|b|c|key=value`: the parts in order, and a part `key=` by its key.
fn parts(v: &str) -> (Vec<&str>, impl Fn(&str) -> String + '_) {
    let list: Vec<&str> = v.split('|').collect();
    let by_key = move |k: &str| v.split('|').find_map(|p| p.strip_prefix(k).and_then(|r| r.strip_prefix('='))).unwrap_or_default().to_owned();
    (list, by_key)
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpNear {
    pub(in crate::settings) uid: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) dist: Option<f32>,
    /// Lying unconscious; `None` from a mod that does not say.
    pub(in crate::settings) down: Option<bool>,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct RpOffer {
    pub(in crate::settings) id: String,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) from: String,
    pub(in crate::settings) from_uid: String,
    pub(in crate::settings) amount: i64,
    /// How long it still stands, in seconds.
    pub(in crate::settings) left_s: Option<u64>,
}

/// LinkoArts: what the server told an admin (`admin_players`, `admin_reports`) and the answer to
/// the last of their orders (`answer = <id>:<cmd>:ok` or `…:error:<code>`, `answer_text`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Admin {
    pub(in crate::settings) players_at: Option<u64>,
    pub(in crate::settings) reports_open: u32,
    pub(in crate::settings) answer: String,
    pub(in crate::settings) answer_text: String,
    pub(in crate::settings) players: Vec<AdminPlayer>,
    pub(in crate::settings) reports: Vec<AdminReport>,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct AdminPlayer {
    pub(in crate::settings) uid: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) account: Option<i64>,
    pub(in crate::settings) admin: bool,
    pub(in crate::settings) ping_ms: Option<u32>,
    pub(in crate::settings) lobby: String,
    pub(in crate::settings) muted: bool,
    pub(in crate::settings) muted_until: Option<u64>,
    pub(in crate::settings) playtime_s: u64,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct AdminReport {
    pub(in crate::settings) id: String,
    pub(in crate::settings) at: u64,
    pub(in crate::settings) from: String,
    pub(in crate::settings) about: String,
    pub(in crate::settings) about_uid: String,
    pub(in crate::settings) text: String,
    pub(in crate::settings) resolved: bool,
    pub(in crate::settings) resolved_by: String,
    /// The reported player's last chat lines: `(at, channel, text)`.
    pub(in crate::settings) chat: Vec<(u64, String, String)>,
}

/// LinkoArts: the lobby's chat as the online mod writes it (`[chat]` then a `[chat_line]` per
/// line, up to 30, oldest first): `seq` grows with each new line; a refusal of the server's is
/// `error_code`, `error_text` and `retry_ms`; `muted_until` is a unix time, `perm`, or empty.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Chat {
    pub(in crate::settings) seq: u64,
    pub(in crate::settings) muted_until: String,
    pub(in crate::settings) error: String,
    pub(in crate::settings) error_code: String,
    pub(in crate::settings) error_text: String,
    pub(in crate::settings) retry_ms: Option<u64>,
    pub(in crate::settings) lines: Vec<ChatLine>,
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct ChatLine {
    pub(in crate::settings) n: u64,
    /// Unix seconds.
    pub(in crate::settings) at: u64,
    /// `all` or `near`; on an RP server also `say`, `shout`, `whisper`, `me`, `do`, `try`, `ooc`.
    pub(in crate::settings) ch: String,
    /// `/try`: whether it came off (the server decides); `None` for any other line.
    pub(in crate::settings) ok: Option<bool>,
    /// An RP line as the server words it (`line=`, world-sync 22740a8): shown as it is, so it reads
    /// the same for everyone; empty from a mod that does not give it.
    pub(in crate::settings) line: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) admin: bool,
    pub(in crate::settings) mine: bool,
    pub(in crate::settings) text: String,
}

/// LinkoArts: a notice to show at the top right (`[notice]`): `kind` is info, ok, warn or bad.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Notice {
    pub(in crate::settings) n: u64,
    pub(in crate::settings) kind: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) text: String,
}

/// LinkoArts: a LinkoArts server's greeting, the sign-in, the Mur-token balance and the
/// character, as the multiplayer writes them at the end of its status file:
///
/// ```ini
/// [account]
/// server = LinkoArts
/// motd = Добро пожаловать
/// accounts = required          ; off, optional, required
/// welcome = 1                  ; 1: the welcome page is to open
/// signed_in = Linko            ; empty: not signed in
/// account_role = player
/// money = 300
/// money_game = 20000          ; what the game holds of it; empty: the game does not follow the server yet
/// mur_tokens = 120             ; empty: no MurCHAT
/// need_login = 0
/// auth_error =                 ; bad_login, banned, no_token…
/// auth_message =
/// character = 1                ; 1: a character is saved on the server
/// edit = paid                  ; local, free, paid, bought
/// edit_price = 50
/// preview = 0                  ; 1: a new look is being seen before it is kept
/// shop_answer = 1733850000123:buy:ok
/// kicked =
/// [rule]
/// text = Без читов
/// [shop]
/// id = character_edit
/// title = Смена внешности
/// price = 50
/// [look]                       ; LinkoArts: a saved look, worn again for free (with looks_most =
/// id = 3                       ; 5 and look_answer = <id>:ok in [account])
/// name = Character 1
/// lead = lucia
/// worn = 1
/// ```
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Account {
    pub(in crate::settings) server: String,
    pub(in crate::settings) motd: String,
    pub(in crate::settings) accounts: String,
    pub(in crate::settings) welcome: bool,
    pub(in crate::settings) signed_in: String,
    pub(in crate::settings) role: String,
    pub(in crate::settings) money: Option<i64>,
    /// What the game holds of the money (the pocket, and BuckMe when the save has one); the rest
    /// stays on the server and tops the pocket up. `None` while the game does not follow the server.
    pub(in crate::settings) money_game: Option<i64>,
    pub(in crate::settings) mur_tokens: Option<i64>,
    pub(in crate::settings) need_login: bool,
    pub(in crate::settings) auth_error: String,
    pub(in crate::settings) auth_message: String,
    pub(in crate::settings) character: bool,
    pub(in crate::settings) edit: String,
    pub(in crate::settings) edit_price: Option<i64>,
    pub(in crate::settings) shop_answer: String,
    /// What the server said with its last refusal (MurCHAT's reason).
    pub(in crate::settings) shop_message: String,
    pub(in crate::settings) kicked: String,
    /// A new look is being seen before it is kept (`preview = 1`).
    pub(in crate::settings) preview: bool,
    /// The parts of Kerosene's F5 the server turns off (`locks = god,teleport`).
    pub(in crate::settings) locks: Vec<String>,
    /// An admin asked for «режим админа» (`admin_mode = 1`).
    pub(in crate::settings) admin_mode: bool,
    /// A mark stands on the map (`waypoint = 1`).
    pub(in crate::settings) waypoint: bool,
    /// What may still be spent today (`daily_left`, from the server's answer to a purchase).
    pub(in crate::settings) daily_left: Option<i64>,
    /// The last purchase done in the world: its grant id, item, choice, state (`pending`,
    /// `done`, `failed`) and why it failed.
    pub(in crate::settings) grant: String,
    pub(in crate::settings) grant_item: String,
    pub(in crate::settings) grant_arg: String,
    pub(in crate::settings) grant_state: String,
    pub(in crate::settings) grant_reason: String,
    /// Jason or Lucia (`lead`: `jason`, `lucia`, empty), whether this Kerosene can swap
    /// (`lead_can`) and the answer to Home's «Сменить персонажа» (`lead_answer`: `<id>:going`,
    /// `<id>:ok`, `<id>:error:<why>`).
    pub(in crate::settings) lead: String,
    pub(in crate::settings) lead_can: bool,
    pub(in crate::settings) lead_answer: String,
    pub(in crate::settings) rules: Vec<String>,
    pub(in crate::settings) shop: Vec<ShopItem>,
    /// LinkoArts: the looks this account saved (paid for, or its first), worn again for free
    /// (`[look]` sections); how many it may keep (`looks_most`; none: the server keeps no list)
    /// and the answer to Home's wearing one (`look_answer`: `<id>:going`, `<id>:ok`,
    /// `<id>:error:<why>`).
    pub(in crate::settings) looks: Vec<Look>,
    pub(in crate::settings) looks_most: Option<i64>,
    pub(in crate::settings) look_answer: String,
}

/// LinkoArts: a look of the account's list (`[look]`): the server's id, its name (the Modmee
/// character's), whose body it is (`jason`, `lucia`) and whether it is the one on now.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Look {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) lead: String,
    pub(in crate::settings) worn: bool,
}

impl Account {
    /// What the server's shop asks for `item`, if it sells it.
    pub(in crate::settings) fn price(&self, item: &str) -> Option<i64> {
        self.shop.iter().find(|i| i.id == item).map(|i| i.price)
    }

    pub(in crate::settings) fn admin(&self) -> bool {
        self.role == "admin"
    }
}

#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct ShopItem {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) price: i64,
}

/// LinkoArts: the RP pack's rules (`mods\Multi\rp\rp.toml`, its `[[rule]]` tables: `title`
/// and `text`): the RP server sends none in its greeting, the pack holds them. Empty without a pack.
pub(in crate::settings) fn rp_rules() -> Vec<(String, String)> {
    manifest_path()
        .map(|p| p.with_file_name("Multi").join("rp").join("rp.toml"))
        .and_then(|f| std::fs::read_to_string(f).ok())
        .map(|t| parse_rp_rules(&t))
        .unwrap_or_default()
}

/// The `[[rule]]` tables of a TOML text: each one's `title` and `text` (basic strings), in order.
pub(in crate::settings) fn parse_rp_rules(text: &str) -> Vec<(String, String)> {
    let mut out: Vec<(String, String)> = Vec::new();
    let mut in_rule = false;
    for line in text.lines() {
        let line = line.trim();
        if line.starts_with('[') {
            in_rule = line == "[[rule]]";
            if in_rule {
                out.push((String::new(), String::new()));
            }
            continue;
        }
        let Some((k, v)) = line.split_once('=').filter(|_| in_rule) else { continue };
        let Some(value) = toml_string(v.trim()) else { continue };
        let Some(rule) = out.last_mut() else { continue };
        match k.trim() {
            "title" => rule.0 = value,
            "text" => rule.1 = value,
            _ => {}
        }
    }
    out.retain(|r| !r.0.is_empty());
    out
}

/// A TOML basic string's value (`"…"`, with `\"`, `\\`, `\n`, `\t`); `None` for anything else.
fn toml_string(v: &str) -> Option<String> {
    let inner = v.strip_prefix('"')?;
    let mut out = String::new();
    let mut chars = inner.chars();
    while let Some(c) = chars.next() {
        match c {
            '"' => return Some(out),
            '\\' => match chars.next()? {
                'n' => out.push('\n'),
                't' => out.push('\t'),
                other => out.push(other),
            },
            c => out.push(c),
        }
    }
    None
}

/// LinkoArts: the server locks the menus (`locks` has `menu`: the owner's decision of 14.12, no
/// cheat menus on LinkoArts' servers). F10 keeps the picture, the controls, the FPS and the camera;
/// the mods are not switched or set from the game (Linkomods says so instead).
pub(in crate::settings) fn menu_locked() -> bool {
    lobby().and_then(|l| l.account).is_some_and(|a| locks_menu(&a))
}

/// Whether an account's locks hold `menu`.
pub(in crate::settings) fn locks_menu(a: &Account) -> bool {
    a.locks.iter().any(|l| l == "menu")
}

/// What Linkomods says on a server that locks the menus.
pub(in crate::settings) fn locked_text() -> &'static str {
    if russian() {
        "Моды на этом сервере не меняются из игры: отключено на сервере. Какие моды включены, решает лаунчер."
    } else {
        "Mods are not changed from the game on this server: disabled on the server. The launcher decides which are on."
    }
}

pub(in crate::settings) fn lobby() -> Option<Lobby> {
    let path = manifest_path()?.with_file_name("Multi").join("status.ini");
    let age = std::fs::metadata(&path).ok()?.modified().ok()?.elapsed().ok()?;
    if age > std::time::Duration::from_secs(5) {
        return None;
    }
    let mut lobby = parse_lobby(&std::fs::read_to_string(path).ok()?);
    if lobby.rp.is_some() {
        rp_pack_rules(&mut lobby, &rp_rules());
    }
    Some(lobby)
}

/// On an RP server the pack's rules (`rp.toml`) are its rules: their titles take the place of
/// what the server's greeting sent, for the greeting, the welcome page and the menu (each reads
/// the account's). Without a pack, the server's as they are.
pub(in crate::settings) fn rp_pack_rules(lobby: &mut Lobby, pack: &[(String, String)]) {
    if lobby.rp.is_none() || pack.is_empty() {
        return;
    }
    if let Some(a) = lobby.account.as_mut() {
        a.rules = pack.iter().map(|(title, _)| title.clone()).filter(|t| !t.is_empty()).collect();
    }
}

/// A whole number as the mod writes it from the server's JSON: `420`, or `420.0` for a distance
/// the server rounded as a float.
fn int(v: &str) -> Option<i64> {
    v.parse::<i64>().ok().or_else(|| v.parse::<f64>().ok().filter(|f| f.is_finite()).map(|f| f.round() as i64))
}

/// A rating in stars (`4.6`); empty or `null` before any.
fn stars(v: &str) -> Option<f32> {
    v.parse::<f32>().ok().filter(|f| f.is_finite() && *f > 0.0)
}

/// `status.ini`'s lobby read, for other pages' tests.
#[cfg(test)]
pub(in crate::settings) fn tests_parse(text: &str) -> Lobby {
    parse_lobby(text)
}

fn parse_lobby(text: &str) -> Lobby {
    let mut lobby = Lobby::default();
    // The section a line is in: the lobby's keys first, then players, the account, its rules
    // and its shop.
    let mut section = "";
    for raw in text.lines() {
        let line = raw.trim();
        match line {
            "[player]" => {
                lobby.members.push(Member::default());
                section = "player";
                continue;
            }
            "[voice]" => {
                lobby.voice.get_or_insert_with(Voice::default);
                section = "voice";
                continue;
            }
            "[voice_dev]" => {
                lobby.voice.get_or_insert_with(Voice::default).devs.push(VoiceDev::default());
                section = "voice_dev";
                continue;
            }
            "[account]" => {
                lobby.account.get_or_insert_with(Account::default);
                section = "account";
                continue;
            }
            "[rule]" => {
                if let Some(a) = lobby.account.as_mut() {
                    a.rules.push(String::new());
                }
                section = "rule";
                continue;
            }
            "[shop]" => {
                if let Some(a) = lobby.account.as_mut() {
                    a.shop.push(ShopItem::default());
                }
                section = "shop";
                continue;
            }
            "[look]" => {
                if let Some(a) = lobby.account.as_mut() {
                    a.looks.push(Look::default());
                }
                section = "look";
                continue;
            }
            "[chat]" => {
                lobby.chat.get_or_insert_with(Chat::default);
                section = "chat";
                continue;
            }
            "[chat_line]" => {
                lobby.chat.get_or_insert_with(Chat::default).lines.push(ChatLine::default());
                section = "chat_line";
                continue;
            }
            "[notice]" => {
                lobby.notices.push(Notice::default());
                section = "notice";
                continue;
            }
            "[admin]" => {
                lobby.admin.get_or_insert_with(Admin::default);
                section = "admin";
                continue;
            }
            "[admin_player]" => {
                lobby.admin.get_or_insert_with(Admin::default).players.push(AdminPlayer::default());
                section = "admin_player";
                continue;
            }
            "[admin_report]" => {
                lobby.admin.get_or_insert_with(Admin::default).reports.push(AdminReport::default());
                section = "admin_report";
                continue;
            }
            "[rp]" => {
                lobby.rp.get_or_insert_with(Rp::default);
                section = "rp";
                continue;
            }
            "[rp_log]" => {
                lobby.rp.get_or_insert_with(Rp::default).log.push(RpLog::default());
                section = "rp_log";
                continue;
            }
            "[rp_spawn]" | "[rp_slots]" | "[rp_base]" | "[rp_wardrobe]" | "[rp_tattoo]" => {
                lobby.rp.get_or_insert_with(Rp::default);
                section = match line {
                    "[rp_spawn]" => "rp_spawn",
                    "[rp_slots]" => "rp_slots",
                    "[rp_base]" => "rp_base",
                    "[rp_wardrobe]" => "rp_wardrobe",
                    _ => "rp_tattoo",
                };
                continue;
            }
            "[rp_guide]" | "[rp_guide_step]" | "[rp_hotel]" => {
                lobby.rp.get_or_insert_with(Rp::default).stay.guide.get_or_insert_with(RpGuide::default);
                section = match line {
                    "[rp_guide]" => "rp_guide",
                    "[rp_guide_step]" => "rp_guide_step",
                    _ => "rp_hotel",
                };
                continue;
            }
            "[rp_shack]" => {
                lobby.rp.get_or_insert_with(Rp::default).stay.shack = Some(RpShack::default());
                section = "rp_shack";
                continue;
            }
            "[rp_frozen]" => {
                lobby.rp.get_or_insert_with(Rp::default);
                section = "rp_frozen";
                continue;
            }
            "[rp_near]" => {
                lobby.rp.get_or_insert_with(Rp::default).near.push(RpNear::default());
                section = "rp_near";
                continue;
            }
            "[rp_offer]" => {
                lobby.rp.get_or_insert_with(Rp::default).offers.push(RpOffer::default());
                section = "rp_offer";
                continue;
            }
            "[rp_reviving]" => {
                lobby.rp.get_or_insert_with(Rp::default).reviving = Some(RpReviving::default());
                section = "rp_reviving";
                continue;
            }
            "[rp_job_kind]" => {
                lobby.rp.get_or_insert_with(Rp::default).job_kinds.push(RpJobKind::default());
                section = "rp_job_kind";
                continue;
            }
            "[rp_license]" => {
                lobby.rp.get_or_insert_with(Rp::default).license_kinds.push(RpLicense::default());
                section = "rp_license";
                continue;
            }
            "[rp_fine]" => {
                lobby.rp.get_or_insert_with(Rp::default).fines.push(RpFine::default());
                section = "rp_fine";
                continue;
            }
            "[rp_passport_shown]" => {
                lobby.rp.get_or_insert_with(Rp::default).shown = Some(RpShown::default());
                section = "rp_passport_shown";
                continue;
            }
            "[rp_taxi_call]" => {
                lobby.rp.get_or_insert_with(Rp::default).taxi_calls.push(RpTaxiCall::default());
                section = "rp_taxi_call";
                continue;
            }
            "[rp_member]" => {
                lobby.rp.get_or_insert_with(Rp::default).members.push(RpMember::default());
                section = "rp_member";
                continue;
            }
            "[rp_home]" => {
                lobby.rp.get_or_insert_with(Rp::default).homes.push(RpHome::default());
                section = "rp_home";
                continue;
            }
            "[rp_contact]" => {
                lobby.rp.get_or_insert_with(Rp::default).contacts.push(RpContact::default());
                section = "rp_contact";
                continue;
            }
            "[rp_sms]" => {
                lobby.rp.get_or_insert_with(Rp::default).sms.push(RpSms::default());
                section = "rp_sms";
                continue;
            }
            "[rp_dispatch]" => {
                lobby.rp.get_or_insert_with(Rp::default).dispatch.push(RpDispatch::default());
                section = "rp_dispatch";
                continue;
            }
            "[rp_property]" => {
                lobby.rp.get_or_insert_with(Rp::default).properties.push(RpProperty::default());
                section = "rp_property";
                continue;
            }
            "[rp_owned]" => {
                lobby.rp.get_or_insert_with(Rp::default).owned.push(RpOwned::default());
                section = "rp_owned";
                continue;
            }
            "[rp_vehicle]" => {
                lobby.rp.get_or_insert_with(Rp::default).vehicles.push(RpVehicle::default());
                section = "rp_vehicle";
                continue;
            }
            "[rp_place]" => {
                lobby.rp.get_or_insert_with(Rp::default).places.push(RpPlace::default());
                section = "rp_place";
                continue;
            }
            "[rp_key]" => {
                lobby.rp.get_or_insert_with(Rp::default).keys.push(RpKey::default());
                section = "rp_key";
                continue;
            }
            "[rp_candidate]" => {
                lobby.rp.get_or_insert_with(Rp::default).candidates.push(RpCandidate::default());
                section = "rp_candidate";
                continue;
            }
            "[rp_exam_answer]" => {
                lobby.rp.get_or_insert_with(Rp::default).exam_answers.push(RpExamAnswer::default());
                section = "rp_exam_answer";
                continue;
            }
            "[rp_application]" => {
                lobby.rp.get_or_insert_with(Rp::default).applications.push(RpApplication::default());
                section = "rp_application";
                continue;
            }
            "[rp_unit]" => {
                lobby.rp.get_or_insert_with(Rp::default).service.units.push(RpUnit::default());
                section = "rp_unit";
                continue;
            }
            "[rp_service_call]" => {
                lobby.rp.get_or_insert_with(Rp::default).service.calls.push(RpCall::default());
                section = "rp_service_call";
                continue;
            }
            "[rp_fleet]" => {
                lobby.rp.get_or_insert_with(Rp::default).service.fleet.push(RpFleet::default());
                section = "rp_fleet";
                continue;
            }
            "[rp_charge]" => {
                lobby.rp.get_or_insert_with(Rp::default).charges.push(RpCharge::default());
                section = "rp_charge";
                continue;
            }
            "[rp_lawyer_call]" => {
                lobby.rp.get_or_insert_with(Rp::default).lawyer_calls.push(RpLawyerCall::default());
                section = "rp_lawyer_call";
                continue;
            }
            "[rp_suspect]" => {
                lobby.rp.get_or_insert_with(Rp::default).suspects.push(RpSuspect::default());
                section = "rp_suspect";
                continue;
            }
            "[rp_charge_kind]" => {
                lobby.rp.get_or_insert_with(Rp::default).charge_kinds.push(RpCharge::default());
                section = "rp_charge_kind";
                continue;
            }
            _ if line.strip_prefix('[').and_then(|l| l.strip_suffix(']')).is_some_and(|name| RpCrime::SECTIONS.contains(&name)) => {
                let name = line[1..line.len() - 1].to_owned();
                lobby.rp.get_or_insert_with(Rp::default).crime.rows.push((name, Vec::new()));
                section = "rp_crime";
                continue;
            }
            "[rp_car]" => {
                lobby.rp.get_or_insert_with(Rp::default).cars.push(RpCar::default());
                section = "rp_car";
                continue;
            }
            "[rp_work]" => {
                lobby.rp.get_or_insert_with(Rp::default).work.push(RpWork::default());
                section = "rp_work";
                continue;
            }
            "[rp_job_order]" => {
                lobby.rp.get_or_insert_with(Rp::default).job_orders.push(RpJobOrder::default());
                section = "rp_job_order";
                continue;
            }
            "[rp_job_contract]" => {
                lobby.rp.get_or_insert_with(Rp::default).job_contracts.push(RpJobContract::default());
                section = "rp_job_contract";
                continue;
            }
            "[rp_job_route]" => {
                lobby.rp.get_or_insert_with(Rp::default).job_routes.push(RpJobRoute::default());
                section = "rp_job_route";
                continue;
            }
            "[rp_mech_call]" => {
                lobby.rp.get_or_insert_with(Rp::default).mech_calls.push(RpMechCall::default());
                section = "rp_mech_call";
                continue;
            }
            "[rp_mech]" => {
                lobby.rp.get_or_insert_with(Rp::default).mech = Some(RpMech::default());
                section = "rp_mech";
                continue;
            }
            "[rp_biz]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz.push(RpBiz::default());
                section = "rp_biz";
                continue;
            }
            "[rp_biz_card]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz_card = Some(RpBizCard::default());
                section = "rp_biz_card";
                continue;
            }
            "[rp_biz_good]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz_goods.push(RpBizGood::default());
                section = "rp_biz_good";
                continue;
            }
            "[rp_biz_manage]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz_manage = Some(RpBizManage::default());
                section = "rp_biz_manage";
                continue;
            }
            "[rp_biz_upgrade]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz_upgrades.push(RpBizUpgrade::default());
                section = "rp_biz_upgrade";
                continue;
            }
            "[rp_biz_stock]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz_stock.push(RpBizStock::default());
                section = "rp_biz_stock";
                continue;
            }
            "[rp_biz_staff]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz_staff.push(RpBizStaff::default());
                section = "rp_biz_staff";
                continue;
            }
            "[rp_biz_order]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz_orders.push(RpBizOrder::default());
                section = "rp_biz_order";
                continue;
            }
            "[rp_biz_log]" => {
                lobby.rp.get_or_insert_with(Rp::default).biz_log.push(RpBizLog::default());
                section = "rp_biz_log";
                continue;
            }
            "[rp_item]" => {
                lobby.rp.get_or_insert_with(Rp::default).items.push(RpItem::default());
                section = "rp_item";
                continue;
            }
            "[rp_supply]" => {
                lobby.rp.get_or_insert_with(Rp::default).supply.push(RpSupply::default());
                section = "rp_supply";
                continue;
            }
            "[rp_career]" => {
                lobby.rp.get_or_insert_with(Rp::default).careers.push(RpCareer::default());
                section = "rp_career";
                continue;
            }
            "[rp_service]" => {
                lobby.rp.get_or_insert_with(Rp::default).services.push(RpService::default());
                section = "rp_service";
                continue;
            }
            _ if RpCity::section(line).is_some() => {
                let name = RpCity::section(line).unwrap_or_default();
                lobby.rp.get_or_insert_with(Rp::default).city.rows.push(CityRow { section: name, kv: Vec::new() });
                section = "rp_city";
                continue;
            }
            _ if line.strip_prefix('[').and_then(|l| l.strip_suffix(']')).is_some_and(|name| RpDept::SECTIONS.contains(&name)) => {
                let name = line[1..line.len() - 1].to_owned();
                lobby.rp.get_or_insert_with(Rp::default).dept.rows.push((name, Vec::new()));
                section = "rp_dept_part";
                continue;
            }
            _ if line.strip_prefix('[').and_then(|l| l.strip_suffix(']')).is_some_and(|name| RpTablet::SECTIONS.contains(&name)) => {
                let name = line[1..line.len() - 1].to_owned();
                lobby.rp.get_or_insert_with(Rp::default).tablet.rows.push((name, Vec::new()));
                section = "rp_tablet";
                continue;
            }
            _ if line.strip_prefix('[').and_then(|l| l.strip_suffix(']')).is_some_and(|name| RpEmployer::SECTIONS.contains(&name)) => {
                let name = line[1..line.len() - 1].to_owned();
                lobby.rp.get_or_insert_with(Rp::default).employer.rows.push((name, Vec::new()));
                section = "rp_employers";
                continue;
            }
            _ if line.strip_prefix('[').and_then(|l| l.strip_suffix(']')).is_some_and(|name| RpHouse::SECTIONS.contains(&name)) => {
                let name = line[1..line.len() - 1].to_owned();
                lobby.rp.get_or_insert_with(Rp::default).house.rows.push((name, Vec::new()));
                section = "rp_house";
                continue;
            }
            _ if line.starts_with("[rp_complaint") && line.ends_with(']') => {
                let name = line[1..line.len() - 1].to_owned();
                lobby.rp.get_or_insert_with(Rp::default).complaint_sections.push((name, Vec::new()));
                section = "rp_complaint";
                continue;
            }
            _ if super::rpems::SECTIONS.contains(&line) => {
                lobby.rp.get_or_insert_with(Rp::default).ems.begin(line);
                section = "rp_ems";
                continue;
            }
            _ if line.starts_with('[') && line.ends_with(']') && GOV_SECTIONS.contains(&&line[1..line.len() - 1]) => {
                let name = line[1..line.len() - 1].to_owned();
                lobby.rp.get_or_insert_with(Rp::default).gov_sections.push((name, Vec::new()));
                section = "rp_gov";
                continue;
            }
            _ if line.starts_with('[') => {
                section = "other";
                continue;
            }
            _ => {}
        }
        let Some((k, v)) = line.split_once('=') else { continue };
        let (k, v) = (k.trim(), v.trim().to_owned());
        let number = |v: &str| v.parse::<i64>().ok();
        // A word the server may leave out (a role, a need): its `null` is none too.
        let part = |v: &str| if v == "null" { String::new() } else { v.to_owned() };
        match (section, k) {
            ("player", "name") => {
                if let Some(m) = lobby.members.last_mut() {
                    m.name = v;
                }
            }
            ("player", "state") => {
                if let Some(m) = lobby.members.last_mut() {
                    m.state = v;
                }
            }
            ("player", "uid") => {
                if let Some(m) = lobby.members.last_mut() {
                    m.uid = v;
                }
            }
            ("voice", _) => {
                if let Some(voice) = lobby.voice.as_mut() {
                    voice.keys.push((k.to_owned(), v));
                }
            }
            ("voice_dev", _) => {
                if let Some(d) = lobby.voice.as_mut().and_then(|voice| voice.devs.last_mut()) {
                    match k {
                        "kind" => d.kind = v,
                        "id" => d.id = v,
                        "name" => d.name = v,
                        "default" => d.default = v == "1",
                        _ => {}
                    }
                }
            }
            ("", "state") => lobby.state = v,
            ("", "code") => lobby.code = v,
            ("", "me") => lobby.me = v,
            ("", "players") => lobby.players = v.parse().unwrap_or(0),
            ("", "command") => lobby.command = v,
            ("", "in_world") => lobby.in_world = Some(v == "1"),
            ("account", _) => {
                let Some(a) = lobby.account.as_mut() else { continue };
                match k {
                    "server" => a.server = v,
                    "motd" => a.motd = v,
                    "accounts" => a.accounts = v,
                    "welcome" => a.welcome = v == "1",
                    "signed_in" => a.signed_in = v,
                    "account_role" => a.role = v,
                    "money" => a.money = number(&v),
                    "money_game" => a.money_game = number(&v),
                    "mur_tokens" => a.mur_tokens = number(&v),
                    "need_login" => a.need_login = v == "1",
                    "auth_error" => a.auth_error = v,
                    "auth_message" => a.auth_message = v,
                    "character" => a.character = v == "1",
                    "edit" => a.edit = v,
                    "edit_price" => a.edit_price = number(&v),
                    "shop_answer" => a.shop_answer = v,
                    "shop_message" => a.shop_message = v,
                    "kicked" => a.kicked = v,
                    "preview" => a.preview = v == "1",
                    "locks" => a.locks = v.split(',').map(str::trim).filter(|l| !l.is_empty()).map(str::to_owned).collect(),
                    "admin_mode" => a.admin_mode = v == "1",
                    "waypoint" => a.waypoint = v == "1",
                    "daily_left" => a.daily_left = number(&v),
                    "grant" => a.grant = v,
                    "grant_item" => a.grant_item = v,
                    "grant_arg" => a.grant_arg = v,
                    "grant_state" => a.grant_state = v,
                    "grant_reason" => a.grant_reason = v,
                    "lead" => a.lead = v,
                    "lead_can" => a.lead_can = v == "1",
                    "lead_answer" => a.lead_answer = v,
                    "looks_most" => a.looks_most = number(&v),
                    "look_answer" => a.look_answer = v,
                    _ => {}
                }
            }
            ("chat", _) => {
                let Some(c) = lobby.chat.as_mut() else { continue };
                match k {
                    "seq" => c.seq = v.parse().unwrap_or(0),
                    "muted_until" => c.muted_until = v,
                    "error" => c.error = v,
                    "error_code" => c.error_code = v,
                    "error_text" => c.error_text = v,
                    "retry_ms" => c.retry_ms = v.parse().ok(),
                    _ => {}
                }
            }
            ("chat_line", _) => {
                let Some(l) = lobby.chat.as_mut().and_then(|c| c.lines.last_mut()) else { continue };
                match k {
                    "n" => l.n = v.parse().unwrap_or(0),
                    "at" => l.at = v.parse().unwrap_or(0),
                    "ch" => l.ch = v,
                    "name" => l.name = v,
                    "admin" => l.admin = v == "1",
                    "mine" => l.mine = v == "1",
                    "line" => l.line = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned()),
                    "ok" => l.ok = match v.as_str() {
                        "1" => Some(true),
                        "0" => Some(false),
                        _ => None,
                    },
                    // The text as it is: what follows `text=` is the message, `=` and all.
                    "text" => l.text = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned()),
                    _ => {}
                }
            }
            ("admin", _) => {
                let Some(a) = lobby.admin.as_mut() else { continue };
                match k {
                    "players_at" => a.players_at = v.parse().ok(),
                    "reports_open" => a.reports_open = v.parse().unwrap_or(0),
                    "answer" => a.answer = v,
                    "answer_text" => a.answer_text = v,
                    _ => {}
                }
            }
            ("admin_player", _) => {
                let Some(p) = lobby.admin.as_mut().and_then(|a| a.players.last_mut()) else { continue };
                match k {
                    "uid" => p.uid = v,
                    "name" => p.name = v,
                    "account" => p.account = number(&v),
                    "admin" => p.admin = v == "1",
                    "ping_ms" => p.ping_ms = v.parse().ok(),
                    "lobby" => p.lobby = v,
                    "muted" => p.muted = v == "1",
                    "muted_until" => p.muted_until = v.parse().ok(),
                    "playtime_s" => p.playtime_s = v.parse().unwrap_or(0),
                    _ => {}
                }
            }
            ("admin_report", _) => {
                let Some(r) = lobby.admin.as_mut().and_then(|a| a.reports.last_mut()) else { continue };
                let whole = || raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                match k {
                    "id" => r.id = v,
                    "at" => r.at = v.parse().unwrap_or(0),
                    "from" => r.from = v,
                    "about" => r.about = v,
                    "about_uid" => r.about_uid = v,
                    "text" => r.text = whole(),
                    "resolved" => r.resolved = v == "1",
                    "resolved_by" => r.resolved_by = v,
                    "chat" => {
                        let line = whole();
                        let mut parts = line.splitn(3, '|');
                        let (at, ch, text) = (parts.next().unwrap_or_default(), parts.next().unwrap_or_default(), parts.next().unwrap_or_default());
                        r.chat.push((at.parse().unwrap_or(0), ch.to_owned(), text.to_owned()));
                    }
                    _ => {}
                }
            }
            ("notice", _) => {
                let Some(n) = lobby.notices.last_mut() else { continue };
                match k {
                    "n" => n.n = v.parse().unwrap_or(0),
                    "kind" => n.kind = v,
                    "title" => n.title = v,
                    "text" => n.text = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned()),
                    _ => {}
                }
            }
            ("rp", _) if k.starts_with("complaint_") || k.starts_with("preview_") => {
                let Some(r) = lobby.rp.as_mut() else { continue };
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                r.complaint_keys.push((k.to_owned(), whole));
            }
            ("rp_complaint", _) => {
                let Some(list) = lobby.rp.as_mut().and_then(|r| r.complaint_sections.last_mut()) else { continue };
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                list.1.push((k.to_owned(), whole));
            }
            ("rp", _) => {
                let Some(r) = lobby.rp.as_mut() else { continue };
                let whole = || raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                match k {
                    "need_char" => r.need_char = v == "1",
                    "ui_style" => r.ui_style = v,
                    "traffic_pct" => r.traffic_pct = v.parse().ok().filter(|p| *p <= 100),
                    "here_id" => r.here[0] = v,
                    "here_kind" => r.here[1] = v,
                    "here_name" => r.here[2] = v,
                    "here_what" => r.here[3] = v,
                    "slot_need" => r.start.slot_need = v == "1",
                    "char_slot" => r.start.char_slot = v,
                    "char_role" => r.start.char_role = v,
                    "char_step" => r.start.step = v,
                    "char_sex" => r.start.sex = v,
                    "char_base" => r.start.base = v,
                    "char_tattoo" => r.start.tattoo = v.split(',').map(str::trim).filter(|t| !t.is_empty()).map(str::to_owned).collect(),
                    "char_clothes" => {
                        r.start.clothes = v.split(',').filter_map(|p| p.split_once(':')).map(|(a, b)| (a.trim().to_owned(), b.trim().to_owned())).collect();
                    }
                    "char_refused" => r.start.refused = v,
                    "char_model" => r.start.model = v,
                    "spawn_need" => r.start.spawn_need = v == "1",
                    "backstory" => r.start.backstory = v,
                    "shack" => r.stay.own = v,
                    "locks" => r.stay.locks = v,
                    "shack_alarm" => r.stay.alarm = v,
                    "shack_alarm_left_s" => r.stay.alarm_left_s = v.parse().ok(),
                    "guide_seq" => r.stay.guide_seq = v.parse().ok(),
                    "shack_seq" => r.stay.shack_seq = v.parse().ok(),
                    "first_name" => r.first_name = v,
                    "last_name" => r.last_name = v,
                    "born" => r.born = v,
                    "sex" => r.sex = v,
                    "passport" => r.passport = v,
                    "cash" => r.cash = number(&v),
                    "bank" => r.bank = number(&v),
                    "transfer_left" => r.transfer_left = number(&v),
                    "life" => r.downed = v == "downed",
                    "life_left_s" => r.life_left_s = v.parse().unwrap_or(0),
                    "can_hospital" => r.can_hospital = v == "1",
                    "life_carried" => r.carried = v.parse().unwrap_or(0),
                    "medic_called" => r.medic_called = v == "1",
                    "medic_price" => r.medic_price = number(&v),
                    "hospital_price" => r.hospital_price = number(&v),
                    "life_end" => r.life_end = v,
                    "jail_left_s" => r.jail_left_s = v.parse().unwrap_or(0),
                    "jail_kind" => r.jail_kind = v,
                    "jail_reason" => r.jail_reason = whole(),
                    "answer" => r.answer = v,
                    "answer_text" => r.answer_text = whole(),
                    "licenses" => r.licenses = v.split(',').map(str::trim).filter(|l| !l.is_empty()).map(str::to_owned).collect(),
                    "fines_due" => r.fines_due = number(&v),
                    "job" => r.job.id = v,
                    "job_title" => r.job.title = whole(),
                    "job_active" => r.job.active = v == "1",
                    "job_point" => r.job.point = whole(),
                    "job_pay" => r.job.pay = number(&v),
                    "job_earned" => r.job.earned = number(&v),
                    "job_deliveries" => r.job.deliveries = number(&v),
                    "job_hour_left" => r.job.hour_left = number(&v),
                    "taxi" => r.taxi.offered = v == "1",
                    "taxi_duty" => r.taxi.duty = v == "1",
                    "taxi_state" => r.taxi.state = v,
                    "taxi_id" => r.taxi.id = v,
                    "taxi_role" => r.taxi.role = v,
                    "taxi_other" => r.taxi.other = whole(),
                    "taxi_fare" => r.taxi.fare = number(&v),
                    "taxi_message" => r.taxi.message = whole(),
                    "taxi_tariff_title" => r.taxi.tariff_title = whole(),
                    "taxi_rate" => r.taxi.rate = v == "1",
                    "taxi_car" => r.taxi.car = v,
                    "taxi_rent" => r.taxi.rent = number(&v),
                    "taxi_company" => r.taxi.company = whole(),
                    "faction" => r.faction.id = v,
                    "faction_title" => r.faction.title = whole(),
                    "rank" => r.faction.rank = v.parse().unwrap_or(0),
                    "rank_title" => r.faction.rank_title = whole(),
                    "on_duty" => r.faction.on_duty = v == "1",
                    "cuffed" => r.faction.cuffed = v == "1",
                    "unit" => r.service.unit = v,
                    "unit_title" => r.service.unit_title = whole(),
                    "beat_name" => r.service.beat = whole(),
                    "beat_n" => r.service.beat_n = number(&v).unwrap_or(0),
                    "fire_id" => r.service.fire_id = v,
                    "fire_name" => r.service.fire_name = whole(),
                    "fire_hp" => r.service.fire_hp = number(&v),
                    "fire_dist_m" => r.service.fire_dist_m = number(&v),
                    "home_id" => r.home.id = v,
                    "home_name" => r.home.name = whole(),
                    "home_left_s" => r.home.left_s = number(&v),
                    "homes_days_max" => r.home.days_max = number(&v),
                    "phone" => r.phone = v == "1",
                    "job_step" => r.job.step = v,
                    "job_key" => r.job.key = v,
                    "job_dist_m" => r.job.dist_m = number(&v),
                    "job_hint" => r.job.hint = whole(),
                    "job_level" => r.job.level = int(&v),
                    "job_xp" => r.job.xp = int(&v),
                    "job_next_xp" => r.job.next_xp = int(&v),
                    "job_bonus_pct" => r.job.bonus_pct = int(&v),
                    "job_rating" => r.job.rating = stars(&v),
                    "job_order" => r.job.order = v,
                    "job_order_title" => r.job.order_title = whole(),
                    "job_fragile" => r.job.fragile = v == "1",
                    "job_crashes" => r.job.crashes = int(&v),
                    "job_urgent_left_s" => r.job.urgent_left_s = int(&v),
                    "job_limit_kmh" => r.job.limit_kmh = int(&v),
                    "job_carried" => r.job.carried = int(&v),
                    "job_batch" => r.job.batch = int(&v),
                    "job_pending" => r.job.pending = int(&v),
                    "job_route_title" => r.job.route_title = whole(),
                    "job_route_stop" => r.job.route_stop = int(&v),
                    "job_route_stops" => r.job.route_stops = int(&v),
                    "job_vehicle" => r.job.vehicle = whole(),
                    "job_vehicle_name" => r.job.vehicle_name = whole(),
                    "job_hired" => r.job_hired = v,
                    "job_hired_title" => r.job_hired_title = whole(),
                    // `1`: the server sells property (the mod's own key); then, once one's own is
                    // opened, the server's part `property` with its id under the same name.
                    "property" => match v.as_str() {
                        "" | "0" => r.property = false,
                        "1" => r.property = true,
                        _ => {
                            r.property = true;
                            r.house.keys.push((k.to_owned(), v));
                        }
                    },
                    "property_tax_days_max" => r.property_tax_days_max = number(&v),
                    _ if k.starts_with("property_") => r.house.keys.push((k.to_owned(), whole())),
                    "garage" => r.garage = v == "1",
                    "election" => r.election.stage = v,
                    "election_left_s" => r.election.left_s = number(&v),
                    "election_fee" => r.election.fee = number(&v),
                    "election_me" => r.election.me = v,
                    "election_vote" => r.election.vote = v,
                    "election_winner" => r.election.winner = whole(),
                    "mayor_name" => r.election.mayor_name = whole(),
                    "mayor" => r.election.mayor = v == "1",
                    "tax" => r.election.tax = number(&v),
                    "tax_min" => r.election.tax_min = number(&v),
                    "tax_max" => r.election.tax_max = number(&v),
                    "police_chief" => r.election.police_chief = whole(),
                    "exam" => r.exam.kind = v,
                    "exam_title" => r.exam.title = whole(),
                    "exam_price" => r.exam.price = number(&v),
                    "exam_state" => r.exam.state = v,
                    "exam_q" => r.exam.q = number(&v).unwrap_or(0),
                    "exam_total" => r.exam.total = number(&v).unwrap_or(0),
                    "exam_right" => r.exam.right = number(&v).unwrap_or(0),
                    "exam_need" => r.exam.need = number(&v).unwrap_or(0),
                    "exam_question" => r.exam.question = whole(),
                    "apply_at" => r.apply_at = v,
                    "apply_title" => r.apply_title = whole(),
                    "applied" => r.applied = v,
                    "applied_title" => r.my_apply.title = whole(),
                    "applied_state" => r.my_apply.state = v,
                    "interview_at" => r.my_apply.interview_at = v.parse().ok(),
                    "interview_place" => r.my_apply.interview_place = v,
                    "interview_place_name" => r.my_apply.interview_place_name = whole(),
                    "interview_by" => r.my_apply.interview_by = whole(),
                    "apply_result" => r.my_apply.result = v,
                    "apply_result_title" => r.my_apply.result_title = whole(),
                    "apply_result_reason" => r.my_apply.result_reason = whole(),
                    "apply_result_at" => r.my_apply.result_at = v.parse().ok(),
                    "arrest" => r.arrest.state = v,
                    "arrest_by" => r.arrest.by = whole(),
                    "arrest_left_s" => r.arrest.left_s = number(&v),
                    "arrest_term_s" => r.arrest.term_s = number(&v),
                    "bail" => r.arrest.bail = number(&v),
                    "lawyer_state" => r.arrest.lawyer_state = v,
                    "lawyer_name" => r.arrest.lawyer_name = whole(),
                    "silent" => r.arrest.silent = v == "1",
                    "lawyer" => r.lawyer = v == "1",
                    "open" => r.open = v,
                    "open_seq" => r.open_seq = v.parse().unwrap_or(0),
                    "open_id" => r.open_id = v,
                    _ if RpCrime::is_key(k) => r.crime.keys.push((k.to_owned(), v)),
                    "garage_slots" => r.garage_slots = number(&v),
                    "garage_used" => r.garage_used = number(&v),
                    "business" => r.business = v == "1",
                    "biz_job" => r.biz_job.id = v,
                    "biz_job_name" => r.biz_job.name = whole(),
                    "biz_job_role" => r.biz_job.role = v,
                    "biz_job_wage" => r.biz_job.wage = number(&v),
                    "biz_shift" => r.biz_job.shift = v == "1",
                    "biz_rob" => r.biz_rob = v,
                    "biz_rob_left_s" => r.biz_rob_left_s = number(&v),
                    "inventory_max" => r.inventory_max = number(&v),
                    "supply_mine" => r.supply_mine = v,
                    _ if RpCity::is_key(k) => r.city.keys.push((k.to_owned(), whole())),
                    _ if RpDept::is_key(k) => r.dept.keys.push((k.to_owned(), whole())),
                    _ if RpTablet::is_key(k) => r.tablet.keys.push((k.to_owned(), v)),
                    // The RP state's, as they come: only what no page above reads.
                    _ if gov_key(k) => r.gov_keys.push((k.to_owned(), v)),
                    _ => {
                        r.ems.rp_key(k, whole());
                    }
                }
            }
            ("rp_city", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                if let Some(row) = lobby.rp.as_mut().and_then(|r| r.city.rows.last_mut()) {
                    row.kv.push((k.to_owned(), whole));
                }
            }
            ("rp_dept_part", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                if let Some((_, row)) = lobby.rp.as_mut().and_then(|r| r.dept.rows.last_mut()) {
                    row.push((k.to_owned(), whole));
                }
            }
            ("rp_employers", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                if let Some((_, row)) = lobby.rp.as_mut().and_then(|r| r.employer.rows.last_mut()) {
                    row.push((k.to_owned(), whole));
                }
            }
            ("rp_house", _) => {
                if let Some((_, row)) = lobby.rp.as_mut().and_then(|r| r.house.rows.last_mut()) {
                    row.push((k.to_owned(), v));
                }
            }
            ("rp_tablet", _) => {
                if let Some((_, row)) = lobby.rp.as_mut().and_then(|r| r.tablet.rows.last_mut()) {
                    row.push((k.to_owned(), v));
                }
            }
            ("rp_gov", _) => {
                let Some(list) = lobby.rp.as_mut().and_then(|r| r.gov_sections.last_mut()) else { continue };
                list.1.push((k.to_owned(), v));
            }
            ("rp_job_kind", _) => {
                let Some(j) = lobby.rp.as_mut().and_then(|r| r.job_kinds.last_mut()) else { continue };
                match k {
                    "id" => j.id = v,
                    "title" => j.title = v,
                    _ => {}
                }
            }
            ("rp_license", _) => {
                let Some(l) = lobby.rp.as_mut().and_then(|r| r.license_kinds.last_mut()) else { continue };
                match k {
                    "kind" => l.kind = v,
                    "title" => l.title = v,
                    "price" => l.price = number(&v),
                    _ => {}
                }
            }
            ("rp_fine", _) => {
                let whole = || raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(f) = lobby.rp.as_mut().and_then(|r| r.fines.last_mut()) else { continue };
                match k {
                    "id" => f.id = v,
                    "amount" => f.amount = number(&v).unwrap_or(0),
                    "reason" => f.reason = whole(),
                    "by" => f.by = v,
                    "at" => f.at = v.parse().unwrap_or(0),
                    "due_s" => f.due_s = number(&v),
                    _ => {}
                }
            }
            ("rp_ems", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                if let Some(r) = lobby.rp.as_mut() {
                    r.ems.field(k, whole);
                }
            }
            ("rp_taxi_call" | "rp_member" | "rp_home" | "rp_contact" | "rp_sms" | "rp_dispatch", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(r) = lobby.rp.as_mut() else { continue };
                match section {
                    "rp_taxi_call" => {
                        let Some(c) = r.taxi_calls.last_mut() else { continue };
                        match k {
                            "id" => c.id = v,
                            "name" => c.name = v,
                            "dist_m" => c.dist_m = int(&v),
                            "age_s" => c.age_s = int(&v),
                            "tariff_title" => c.tariff_title = whole,
                            "npc" => c.npc = v == "1",
                            "to" => c.to = whole,
                            "fare" => c.fare = int(&v),
                            _ => {}
                        }
                    }
                    "rp_member" => {
                        let Some(m) = r.members.last_mut() else { continue };
                        match k {
                            "uid" => m.uid = v,
                            "name" => m.name = v,
                            "passport" => m.passport = v,
                            "rank" => m.rank = v.parse().unwrap_or(0),
                            "on_duty" => m.on_duty = v == "1",
                            _ => {}
                        }
                    }
                    "rp_home" => {
                        let Some(h) = r.homes.last_mut() else { continue };
                        match k {
                            "id" => h.id = v,
                            "name" => h.name = whole,
                            "price_day" => h.price_day = number(&v).unwrap_or(0),
                            _ => {}
                        }
                    }
                    "rp_contact" => {
                        let Some(c) = r.contacts.last_mut() else { continue };
                        match k {
                            "passport" => c.passport = v,
                            "name" => c.name = v,
                            "note" => c.note = whole,
                            _ => {}
                        }
                    }
                    "rp_sms" => {
                        let Some(m) = r.sms.last_mut() else { continue };
                        match k {
                            "from" => m.from = v,
                            "name" => m.name = v,
                            "text" => m.text = whole,
                            "at" => m.at = v.parse().unwrap_or(0),
                            _ => {}
                        }
                    }
                    _ => {
                        let Some(d) = r.dispatch.last_mut() else { continue };
                        match k {
                            "service" => d.service = v,
                            "name" => d.name = v,
                            "passport" => d.passport = v,
                            "text" => d.text = whole,
                            "at" => d.at = v.parse().unwrap_or(0),
                            _ => {}
                        }
                    }
                }
            }
            ("rp_property" | "rp_owned" | "rp_vehicle" | "rp_place" | "rp_key", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(r) = lobby.rp.as_mut() else { continue };
                match section {
                    "rp_property" => {
                        let Some(p) = r.properties.last_mut() else { continue };
                        match k {
                            "id" => p.id = v,
                            "name" => p.name = whole,
                            "kind" => p.kind = v,
                            "price" => p.price = number(&v).unwrap_or(0),
                            "tax_day" => p.tax_day = number(&v),
                            "area" => p.area = whole,
                            "dist_m" => p.dist_m = number(&v),
                            "sold" => p.sold = v == "1",
                            _ => {}
                        }
                    }
                    "rp_owned" => {
                        let Some(o) = r.owned.last_mut() else { continue };
                        match k {
                            "id" => o.id = v,
                            "name" => o.name = whole,
                            "kind" => o.kind = v,
                            "tax_day" => o.tax_day = number(&v),
                            "tax_left_s" => o.tax_left_s = number(&v),
                            "tax_due" => o.tax_due = number(&v),
                            "sell_price" => o.sell_price = number(&v),
                            _ => {}
                        }
                    }
                    "rp_vehicle" => {
                        let Some(c) = r.vehicles.last_mut() else { continue };
                        match k {
                            "id" => c.id = v,
                            "name" => c.name = whole,
                            "plate" => c.plate = v,
                            "state" => c.state = v,
                            "fee" => c.fee = number(&v),
                            "model" => c.model = v,
                            "sell_price" => c.sell_price = number(&v),
                            _ => {}
                        }
                    }
                    "rp_place" => {
                        let Some(p) = r.places.last_mut() else { continue };
                        match k {
                            "id" => p.id = v,
                            "kind" => p.kind = v,
                            "kind_title" => p.kind_title = whole,
                            "name" => p.name = whole,
                            "dist_m" => p.dist_m = number(&v),
                            _ => {}
                        }
                    }
                    _ => {
                        let Some(key) = r.keys.last_mut() else { continue };
                        match k {
                            "key" => key.key = v,
                            "text" => key.text = whole,
                            _ => {}
                        }
                    }
                }
            }
            ("rp_candidate" | "rp_exam_answer" | "rp_application" | "rp_charge" | "rp_lawyer_call" | "rp_suspect" | "rp_charge_kind", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(r) = lobby.rp.as_mut() else { continue };
                match section {
                    "rp_candidate" => {
                        let Some(c) = r.candidates.last_mut() else { continue };
                        match k {
                            "id" => c.id = v,
                            "name" => c.name = whole,
                            "program" => c.program = whole,
                            "votes" => c.votes = number(&v),
                            "me" => c.me = v == "1",
                            _ => {}
                        }
                    }
                    "rp_exam_answer" => {
                        let Some(a) = r.exam_answers.last_mut() else { continue };
                        match k {
                            "id" => a.id = v,
                            "text" => a.text = whole,
                            _ => {}
                        }
                    }
                    "rp_application" => {
                        let Some(a) = r.applications.last_mut() else { continue };
                        match k {
                            "id" => a.id = v,
                            "name" => a.name = whole,
                            "passport" => a.passport = v,
                            "text" => a.text = whole,
                            "at" => a.at = v.parse().unwrap_or(0),
                            "exp" => a.exp = whole,
                            "hours" => a.hours = whole,
                            "via" => a.via = v,
                            "state" => a.state = v,
                            "interview_at" => a.interview_at = v.parse().ok(),
                            "interview_place" => a.interview_place = v,
                            "interview_place_name" => a.interview_place_name = whole,
                            "interview_by" => a.interview_by = whole,
                            _ => {}
                        }
                    }
                    "rp_charge" | "rp_charge_kind" => {
                        let list = if section == "rp_charge" { &mut r.charges } else { &mut r.charge_kinds };
                        let Some(c) = list.last_mut() else { continue };
                        match k {
                            "code" => c.code = v,
                            "kind" => c.kind = v,
                            "title" => c.title = whole,
                            "term_s" => c.term_s = number(&v),
                            "fine" => c.fine = number(&v),
                            _ => {}
                        }
                    }
                    "rp_lawyer_call" => {
                        let Some(c) = r.lawyer_calls.last_mut() else { continue };
                        match k {
                            "id" => c.id = v,
                            "name" => c.name = whole,
                            "passport" => c.passport = v,
                            "charges" => c.charges = whole,
                            "term_s" => c.term_s = number(&v),
                            "bail" => c.bail = number(&v),
                            "dist_m" => c.dist_m = number(&v),
                            "mine" => c.mine = v == "1",
                            _ => {}
                        }
                    }
                    _ => {
                        let Some(x) = r.suspects.last_mut() else { continue };
                        match k {
                            "uid" => x.uid = v,
                            "name" => x.name = whole,
                            "passport" => x.passport = v,
                            "stars" => x.stars = v.parse().unwrap_or(0),
                            "reason" => x.reason = whole,
                            "dist_m" => x.dist_m = number(&v),
                            "held" => x.held = v == "1",
                            "escort" => x.escort = v == "1",
                            "seated" => x.seated = v == "1",
                            "held_by" => x.held_by = whole,
                            "uncuff" => x.uncuff = v,
                            "uncuff_why" => x.uncuff_why = whole,
                            "zone_title" => x.zone_title = whole,
                            "lead" => x.lead = v,
                            "lead_title" => x.lead_title = whole,
                            "lead_short" => x.lead_short = whole,
                            _ => {}
                        }
                    }
                }
            }
            ("rp_crime", _) => {
                if let Some((_, row)) = lobby.rp.as_mut().and_then(|r| r.crime.rows.last_mut()) {
                    row.push((k.to_owned(), v));
                }
            }
            ("rp_unit" | "rp_service_call" | "rp_fleet", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(sv) = lobby.rp.as_mut().map(|r| &mut r.service) else { continue };
                match section {
                    "rp_unit" => {
                        let Some(u) = sv.units.last_mut() else { continue };
                        match k {
                            "id" => u.id = v,
                            "title" => u.title = whole,
                            "open" => u.open = v == "1",
                            "on" => u.on = v == "1",
                            _ => {}
                        }
                    }
                    "rp_service_call" => {
                        let Some(c) = sv.calls.last_mut() else { continue };
                        match k {
                            "id" => c.id = v,
                            "kind" => c.kind = v,
                            "title" => c.title = whole,
                            "text" => c.text = whole,
                            "name" => c.name = whole,
                            "dist_m" => c.dist_m = number(&v),
                            "age_min" => c.age_min = number(&v),
                            "taken" => c.taken = v == "1",
                            "mine" => c.mine = v == "1",
                            "by" => c.by = whole,
                            _ => {}
                        }
                    }
                    _ => {
                        let Some(c) = sv.fleet.last_mut() else { continue };
                        match k {
                            "kind" => c.kind = v,
                            "title" => c.title = whole,
                            "model" => c.model = v,
                            "open" => c.open = v == "1",
                            _ => {}
                        }
                    }
                }
            }
            ("rp_car", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(c) = lobby.rp.as_mut().and_then(|r| r.cars.last_mut()) else { continue };
                match k {
                    "model" => c.model = v,
                    "name" => c.name = whole,
                    "group" => c.group = whole,
                    "price" => c.price = number(&v).unwrap_or(0),
                    _ => {}
                }
            }
            ("rp_work" | "rp_job_order" | "rp_job_contract" | "rp_job_route" | "rp_mech_call" | "rp_mech", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let yes = v == "1" || v == "true";
                let Some(r) = lobby.rp.as_mut() else { continue };
                match section {
                    "rp_work" => {
                        let Some(w) = r.work.last_mut() else { continue };
                        match k {
                            "job" => w.job = v,
                            "title" => w.title = whole,
                            "level" => w.level = int(&v).unwrap_or(0),
                            "xp" => w.xp = int(&v).unwrap_or(0),
                            "next_xp" => w.next_xp = int(&v),
                            "bonus_pct" => w.bonus_pct = int(&v).unwrap_or(0),
                            "orders" => w.orders = int(&v).unwrap_or(0),
                            "rating" => w.rating = stars(&v),
                            "rating_n" => w.rating_n = int(&v).unwrap_or(0),
                            "hour_max" => w.hour_max = int(&v),
                            "licence" => w.licence = v,
                            "profession" => w.profession = v,
                            "has_licence" => w.has_licence = (!v.is_empty()).then_some(yes),
                            "vehicle" => w.vehicle = whole,
                            "next_vehicle" => w.next_vehicle = whole,
                            "next_vehicle_level" => w.next_vehicle_level = int(&v),
                            // `kind = <id>|<level>|<open>|<title>`: the title last, `|` and all.
                            "kind" => {
                                let mut parts = whole.splitn(4, '|');
                                let (id, level, open, title) = (parts.next().unwrap_or_default(), parts.next().unwrap_or_default(), parts.next().unwrap_or_default(), parts.next().unwrap_or_default());
                                if !id.trim().is_empty() {
                                    w.kinds.push(RpWorkKind { id: id.trim().to_owned(), title: title.trim().to_owned(), level: int(level.trim()).unwrap_or(1), open: open.trim() == "1" });
                                }
                            }
                            _ => {}
                        }
                    }
                    "rp_job_order" => {
                        let Some(o) = r.job_orders.last_mut() else { continue };
                        match k {
                            "kind" => o.kind = v,
                            "title" => o.title = whole,
                            "level" => o.level = int(&v).unwrap_or(1),
                            "mult_pct" => o.mult_pct = int(&v),
                            "xp" => o.xp = int(&v),
                            "fragile" => o.fragile = yes,
                            "urgent" => o.urgent = yes,
                            "limit_kmh" => o.limit_kmh = int(&v),
                            "rating" => o.rating = stars(&v),
                            "open" => o.open = yes,
                            _ => {}
                        }
                    }
                    "rp_job_contract" => {
                        let Some(c) = r.job_contracts.last_mut() else { continue };
                        match k {
                            "id" => c.id = v,
                            "business" => c.business = whole,
                            "from" => c.from = v,
                            "from_name" => c.from_name = whole,
                            "to" => c.to = whole,
                            "kind" => c.kind = v,
                            "title" => c.title = whole,
                            "level" => c.level = int(&v).unwrap_or(1),
                            "pay" => c.pay = int(&v),
                            "left_s" => c.left_s = int(&v),
                            "open" => c.open = yes,
                            _ => {}
                        }
                    }
                    "rp_job_route" => {
                        let Some(x) = r.job_routes.last_mut() else { continue };
                        match k {
                            "id" => x.id = v,
                            "title" => x.title = whole,
                            "level" => x.level = int(&v).unwrap_or(1),
                            "stops" => x.stops = int(&v),
                            "open" => x.open = yes,
                            _ => {}
                        }
                    }
                    "rp_mech_call" => {
                        let Some(c) = r.mech_calls.last_mut() else { continue };
                        match k {
                            "id" => c.id = v,
                            "kind" => c.kind = v,
                            "title" => c.title = whole,
                            "name" => c.name = whole,
                            "dist_m" => c.dist_m = int(&v),
                            "age_s" => c.age_s = int(&v),
                            "npc" => c.npc = yes,
                            "fee" => c.fee = int(&v),
                            "text" => c.text = whole,
                            "vehicle" => c.vehicle = whole,
                            _ => {}
                        }
                    }
                    _ => {
                        let Some(x) = r.mech.as_mut() else { continue };
                        match k {
                            "state" => x.state = v,
                            "id" => x.id = v,
                            "kind" => x.kind = v,
                            "role" => x.role = v,
                            "client" => x.client = whole,
                            "mechanic" => x.mechanic = whole,
                            "vehicle" => x.vehicle = whole,
                            "fee" => x.fee = int(&v),
                            "rate" => x.rate = yes,
                            "message" => x.message = whole,
                            _ => {}
                        }
                    }
                }
            }
            ("rp_biz" | "rp_biz_card" | "rp_biz_good" | "rp_item" | "rp_supply", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(r) = lobby.rp.as_mut() else { continue };
                match section {
                    "rp_biz" => {
                        let Some(b) = r.biz.last_mut() else { continue };
                        match k {
                            "id" => b.id = v,
                            "name" => b.name = whole,
                            "btype" => b.btype = v,
                            "type_title" => b.type_title = whole,
                            "area" => b.area = whole,
                            "price" => b.price = number(&v).unwrap_or(0),
                            "tax_day" => b.tax_day = number(&v),
                            "owned" => b.owned = v == "1",
                            "owner" => b.owner = whole,
                            "open" => b.open = v == "1",
                            "mine" => b.mine = part(&v),
                            "dist_m" => b.dist_m = number(&v),
                            _ => {}
                        }
                    }
                    "rp_biz_card" => {
                        let Some(c) = r.biz_card.as_mut() else { continue };
                        match k {
                            "id" => c.id = v,
                            "name" => c.name = whole,
                            "btype" => c.btype = v,
                            "type_title" => c.type_title = whole,
                            "owner" => c.owner = whole,
                            "owned" => c.owned = v == "1",
                            "open" => c.open = v == "1",
                            "staffed" => c.staffed = v == "1",
                            "price" => c.price = number(&v),
                            "mine" => c.mine = part(&v),
                            "rob_ready_s" => c.rob_ready_s = number(&v),
                            _ => {}
                        }
                    }
                    "rp_biz_good" => {
                        let Some(g) = r.biz_goods.last_mut() else { continue };
                        match k {
                            "good" => g.good = v,
                            "title" => g.title = whole,
                            "price" => g.price = number(&v).unwrap_or(0),
                            "base" => g.base = number(&v),
                            "stock" => g.stock = number(&v),
                            "city" => g.city = v == "1",
                            "effect" => g.effect = v,
                            "needs" => g.needs = part(&v),
                            _ => {}
                        }
                    }
                    "rp_item" => {
                        let Some(i) = r.items.last_mut() else { continue };
                        match k {
                            "item" => i.item = v,
                            "title" => i.title = whole,
                            "n" => i.n = number(&v).unwrap_or(0),
                            "effect" => i.effect = v,
                            "amount" => i.amount = number(&v),
                            _ => {}
                        }
                    }
                    _ => {
                        let Some(o) = r.supply.last_mut() else { continue };
                        match k {
                            "id" => o.id = v,
                            "biz" => o.biz = v,
                            "name" => o.name = whole,
                            "btype" => o.btype = v,
                            "units" => o.units = number(&v),
                            "fee" => o.fee = number(&v),
                            "dist_m" => o.dist_m = number(&v),
                            "age_s" => o.age_s = number(&v),
                            _ => {}
                        }
                    }
                }
            }
            ("rp_biz_manage" | "rp_biz_upgrade" | "rp_biz_stock" | "rp_biz_staff" | "rp_biz_order" | "rp_biz_log", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(r) = lobby.rp.as_mut() else { continue };
                match section {
                    "rp_biz_manage" => {
                        let Some(g) = r.biz_manage.as_mut() else { continue };
                        match k {
                            "id" => g.id = v,
                            "name" => g.name = whole,
                            "btype" => g.btype = v,
                            "role" => g.role = v,
                            "open" => g.open = v == "1",
                            "price" => g.price = number(&v),
                            "sell_price" => g.sell_price = number(&v),
                            "till" => g.till = number(&v),
                            "account" => g.account = number(&v),
                            "loan" => g.loan = number(&v),
                            "loan_max" => g.loan_max = number(&v),
                            "tax_day" => g.tax_day = number(&v),
                            "tax_due" => g.tax_due = number(&v),
                            "tax_left_s" => g.tax_left_s = number(&v),
                            "security" => g.security = number(&v),
                            "storage" => g.storage = number(&v),
                            "cap" => g.cap = number(&v),
                            "staffed" => g.staffed = v == "1",
                            "wage_manager" => g.wage_manager = number(&v),
                            "wage_worker" => g.wage_worker = number(&v),
                            "day_sales" => g.day.sales = number(&v),
                            "day_revenue" => g.day.revenue = number(&v),
                            "day_spent" => g.day.spent = number(&v),
                            "week_sales" => g.week.sales = number(&v),
                            "week_revenue" => g.week.revenue = number(&v),
                            "week_spent" => g.week.spent = number(&v),
                            _ => {}
                        }
                    }
                    "rp_biz_upgrade" => {
                        let Some(u) = r.biz_upgrades.last_mut() else { continue };
                        match k {
                            "what" => u.what = v,
                            "title" => u.title = whole,
                            "level" => u.level = number(&v).unwrap_or(0),
                            "max" => u.max = number(&v).unwrap_or(0),
                            "cost" => u.cost = number(&v),
                            _ => {}
                        }
                    }
                    "rp_biz_stock" => {
                        let Some(g) = r.biz_stock.last_mut() else { continue };
                        match k {
                            "good" => g.good = v,
                            "title" => g.title = whole,
                            "cost" => g.cost = number(&v),
                            "base" => g.base = number(&v),
                            "min" => g.min = number(&v),
                            "max" => g.max = number(&v),
                            "price" => g.price = number(&v).unwrap_or(0),
                            "stock" => g.stock = number(&v).unwrap_or(0),
                            "incoming" => g.incoming = number(&v).unwrap_or(0),
                            _ => {}
                        }
                    }
                    "rp_biz_staff" => {
                        let Some(p) = r.biz_staff.last_mut() else { continue };
                        match k {
                            "passport" => p.passport = v,
                            "name" => p.name = whole,
                            "role" => p.role = v,
                            "wage" => p.wage = number(&v),
                            "on_shift" => p.on_shift = v == "1",
                            "online" => p.online = v == "1",
                            _ => {}
                        }
                    }
                    "rp_biz_order" => {
                        let Some(o) = r.biz_orders.last_mut() else { continue };
                        match k {
                            "id" => o.id = v,
                            "state" => o.state = v,
                            "text" => o.text = whole,
                            "cost" => o.cost = number(&v),
                            "fee" => o.fee = number(&v),
                            "age_s" => o.age_s = number(&v),
                            "by" => o.by = whole,
                            _ => {}
                        }
                    }
                    _ => {
                        let Some(l) = r.biz_log.last_mut() else { continue };
                        match k {
                            "at" => l.at = v.parse().unwrap_or(0),
                            "kind" => l.kind = v,
                            "who" => l.who = whole,
                            "text" => l.text = whole,
                            "amount" => l.amount = number(&v),
                            _ => {}
                        }
                    }
                }
            }
            ("rp_career" | "rp_service", _) => {
                let whole = raw.trim_start().split_once('=').map_or(String::new(), |(_, t)| t.trim().to_owned());
                let Some(r) = lobby.rp.as_mut() else { continue };
                if section == "rp_career" {
                    let Some(c) = r.careers.last_mut() else { continue };
                    match k {
                        "id" => c.id = v,
                        "title" => c.title = whole,
                        "what" => c.what = whole,
                        "pay" => c.pay = whole,
                        "needs" => c.needs = whole,
                        "first" => c.first = whole,
                        "place_kind" => c.place_kind = v,
                        "place" => c.place = v,
                        "then" => c.then = whole,
                        "then_kind" => c.then_kind = v,
                        "then_place" => c.then_place = v,
                        "exam" => c.exam = v,
                        "service" => c.service = v,
                        "open" => c.open = v == "1",
                        _ => {}
                    }
                } else {
                    let Some(x) = r.services.last_mut() else { continue };
                    match k {
                        "id" => x.id = v,
                        "title" => x.title = whole,
                        "kind" => x.kind = v,
                        "faction" => x.faction = v,
                        "dept" => x.dept = v,
                        "place" => x.place = v,
                        "station" => x.station = whole,
                        "area" => x.area = whole,
                        "about" => x.about = whole,
                        "exam" => x.exam = v,
                        "needs" => x.needs = whole,
                        "rank" => x.rank = whole,
                        "on_duty" => x.on_duty = number(&v),
                        "members" => x.members = number(&v),
                        "open" => x.open = v == "1",
                        "dist_m" => x.dist_m = number(&v),
                        _ => {}
                    }
                }
            }
            ("rp_passport_shown", _) => {
                let Some(p) = lobby.rp.as_mut().and_then(|r| r.shown.as_mut()) else { continue };
                match k {
                    "seq" => p.seq = v.parse().unwrap_or(0),
                    "from" => p.from = v,
                    "name" => p.name = v,
                    "passport" => p.passport = v,
                    "born" => p.born = v,
                    "age" => p.age = number(&v),
                    "sex" => p.sex = v,
                    _ => {}
                }
            }
            ("rp_log", _) => {
                let Some(l) = lobby.rp.as_mut().and_then(|r| r.log.last_mut()) else { continue };
                match k {
                    "at" => l.at = v.parse().unwrap_or(0),
                    "acct" => l.acct = v,
                    "delta" => l.delta = number(&v).unwrap_or(0),
                    "after" => l.after = number(&v),
                    "reason" => l.reason = v,
                    "other" => l.other = v,
                    "other_name" => l.other_name = v,
                    _ => {}
                }
            }
            ("rp_spawn" | "rp_slots" | "rp_base" | "rp_wardrobe" | "rp_tattoo", _) => {
                let Some(r) = lobby.rp.as_mut() else { continue };
                let (list, by) = parts(&v);
                let at = |i: usize| list.get(i).copied().unwrap_or_default().to_owned();
                let st = &mut r.start;
                match section {
                    "rp_spawn" => st.spawns.push([k.to_owned(), at(0), at(1), at(2), by("icon")]),
                    "rp_slots" => st.slots.push((k.to_owned(), at(0), at(1), at(2) == "used")),
                    "rp_base" => st.bases.push((k.to_owned(), at(0), by("sex"), by("preset") == "1")),
                    "rp_wardrobe" => st.wardrobe.push([k.to_owned(), at(0), by("slot")]),
                    _ => st.tattoos.push([k.to_owned(), at(0), at(1)]),
                }
            }
            ("rp_guide" | "rp_guide_step" | "rp_hotel", _) => {
                let Some(g) = lobby.rp.as_mut().and_then(|r| r.stay.guide.as_mut()) else { continue };
                let (list, by) = parts(&v);
                let at = |i: usize| list.get(i).copied().unwrap_or_default().to_owned();
                match (section, k) {
                    ("rp_guide", "title") => g.title = v.clone(),
                    ("rp_guide", "hello") => g.hello = v.clone(),
                    ("rp_guide", "mark") => g.mark = v.clone(),
                    ("rp_guide", _) => {}
                    ("rp_guide_step", _) => g.steps.push([k.to_owned(), at(0), at(1)]),
                    _ => g.hotels.push(RpHotel {
                        id: k.to_owned(),
                        name: at(0),
                        stars: by("stars").parse().unwrap_or(0),
                        day: number(&by("day")),
                        week: number(&by("week")),
                        free: number(&by("free")),
                        dist: by("dist").parse().ok(),
                    }),
                }
            }
            ("rp_shack", _) => {
                let Some(h) = lobby.rp.as_mut().and_then(|r| r.stay.shack.as_mut()) else { continue };
                match k {
                    "id" => h.id = v,
                    "name" => h.name = v,
                    "kind" => h.kind = v,
                    "state" => h.state = v,
                    "owner" => h.owner = v,
                    "asleep" => h.asleep = v == "1" || v == "true",
                    "break_left_s" => h.break_left_s = v.parse().ok(),
                    "blocked" => h.blocked = v == "1" || v == "true",
                    "locks" => h.locks = v,
                    "can" => h.can = v.split(',').map(str::trim).filter(|c| !c.is_empty()).map(str::to_owned).collect(),
                    _ => {}
                }
            }
            ("rp_frozen", _) => {
                let Some(r) = lobby.rp.as_mut() else { continue };
                let (list, _) = parts(&v);
                let Some((shack, item)) = k.split_once(':') else { continue };
                let n = list.get(1).and_then(|n| n.trim().parse().ok()).unwrap_or(1);
                r.stay.frozen.push((shack.to_owned(), item.to_owned(), list.first().copied().unwrap_or_default().to_owned(), n));
            }
            ("rp_near", _) => {
                let Some(n) = lobby.rp.as_mut().and_then(|r| r.near.last_mut()) else { continue };
                match k {
                    "uid" => n.uid = v,
                    "name" => n.name = v,
                    "dist" => n.dist = v.parse().ok(),
                    "down" => n.down = Some(v == "1"),
                    _ => {}
                }
            }
            ("rp_offer", _) => {
                let Some(o) = lobby.rp.as_mut().and_then(|r| r.offers.last_mut()) else { continue };
                match k {
                    "id" => o.id = v,
                    "kind" => o.kind = v,
                    "from" => o.from = v,
                    "from_uid" => o.from_uid = v,
                    "amount" => o.amount = number(&v).unwrap_or(0),
                    "left_s" => o.left_s = v.parse().ok(),
                    _ => {}
                }
            }
            ("rp_reviving", _) => {
                let Some(r) = lobby.rp.as_mut().and_then(|r| r.reviving.as_mut()) else { continue };
                match k {
                    "uid" => r.uid = v,
                    "name" => r.name = v,
                    "by" => r.by = v,
                    "by_name" => r.by_name = v,
                    "left_s" => r.left_s = v.parse().unwrap_or(0),
                    _ => {}
                }
            }
            ("rule", "text") => {
                if let Some(r) = lobby.account.as_mut().and_then(|a| a.rules.last_mut()) {
                    *r = v;
                }
            }
            ("look", _) => {
                let Some(look) = lobby.account.as_mut().and_then(|a| a.looks.last_mut()) else { continue };
                match k {
                    "id" => look.id = v,
                    "name" => look.name = v,
                    "lead" => look.lead = v,
                    "worn" => look.worn = v == "1",
                    _ => {}
                }
            }
            ("shop", _) => {
                let Some(item) = lobby.account.as_mut().and_then(|a| a.shop.last_mut()) else { continue };
                match k {
                    "id" => item.id = v,
                    "title" => item.title = v,
                    "price" => item.price = number(&v).unwrap_or(0),
                    _ => {}
                }
            }
            _ => {}
        }
    }
    lobby.members.retain(|m| !m.name.is_empty());
    if let Some(r) = lobby.rp.as_mut() {
        r.near.retain(|n| !n.uid.is_empty());
        r.offers.retain(|o| !o.id.is_empty());
    }
    if let Some(a) = lobby.account.as_mut() {
        a.rules.retain(|r| !r.is_empty());
        a.shop.retain(|i| !i.id.is_empty());
    }
    lobby
}

/// LinkoArts: the key Modmee's character editor opens on (`editor_key` in the runner's
/// `plugins\modmee.ini`; LinkoArts Launcher sets Home while Kerosene, which online needs, is on).
pub(in crate::settings) fn editor_key() -> String {
    let file = std::env::current_exe().ok().and_then(|exe| exe.parent().map(|bin| bin.join("plugins").join("modmee.ini")));
    let text = file.and_then(|f| std::fs::read_to_string(f).ok()).unwrap_or_default();
    ini_get(&text, "editor_key").filter(|k| !k.is_empty()).unwrap_or_else(|| "HOME".to_owned())
}

/// Whether Modmee's character editor is one of the mods LinkoArts Launcher switched on.
pub(in crate::settings) fn editor_on() -> bool {
    mods().iter().any(|m| m.id == "modmee")
}

/// The virtual key of a key's name as Modmee's ini names it (`HOME`, `F5`, `INSERT`…).
pub(in crate::settings) fn key_vk(name: &str) -> Option<u16> {
    let name = name.trim().to_ascii_uppercase();
    let named = match name.as_str() {
        "HOME" => 0x24,
        "END" => 0x23,
        "INSERT" | "INS" => 0x2D,
        "DELETE" | "DEL" => 0x2E,
        "PAGEUP" | "PGUP" | "PRIOR" => 0x21,
        "PAGEDOWN" | "PGDN" | "NEXT" => 0x22,
        "PAUSE" => 0x13,
        "SCROLL" | "SCROLLLOCK" => 0x91,
        _ => 0,
    };
    if named != 0 {
        return Some(named);
    }
    if let Some(n) = name.strip_prefix('F').and_then(|n| n.parse::<u16>().ok())
        && (1..=24).contains(&n)
    {
        return Some(0x70 + n - 1);
    }
    if let Some(hex) = name.strip_prefix("0X") {
        return u16::from_str_radix(hex, 16).ok().filter(|&vk| vk > 0 && vk < 0xFF);
    }
    let mut chars = name.chars();
    match (chars.next(), chars.next()) {
        (Some(c), None) if c.is_ascii_alphanumeric() => Some(c as u16),
        _ => None,
    }
}

/// When the editor's key was last pressed for the player (milliseconds since 1970; 0: never): a
/// Home pressed for Modmee (an older install keeps it on Home) is not the player menu's Home.
static EDITOR_PRESSED: std::sync::atomic::AtomicU64 = std::sync::atomic::AtomicU64::new(0);

fn now_ms() -> u64 {
    std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map_or(0, |d| d.as_millis() as u64)
}

/// Whether the editor's key was pressed for the player in the last second and a half.
pub(in crate::settings) fn editor_key_just_sent() -> bool {
    now_ms().saturating_sub(EDITOR_PRESSED.load(std::sync::atomic::Ordering::Relaxed)) < 1500
}

/// How long after the menu shuts the editor's key is pressed at the soonest: the online mod
/// reads its orders about four times a second and takes the player out of a car first.
const EDITOR_AFTER: std::time::Duration = std::time::Duration::from_millis(700);

/// Opens Modmee's editor: its key pressed a moment from now, once F10 is shut (a thread of its
/// own, so the menu's poll is not held up).  `Err` with a reason in the player's words when it
/// cannot be: Modmee not switched on, or its key not one that can be pressed.
///
/// Made so it is not lost: the press waits until the keys and buttons that shut the menu are let
/// go (a press while Enter is still down is swallowed with it), and it goes as the key's scan code
/// with its virtual key, as a keyboard sends it, so a mod that reads raw input sees it too.
#[cfg(windows)]
pub(in crate::settings) fn open_editor() -> Result<(), String> {
    use windows_sys::Win32::UI::Input::KeyboardAndMouse::{
        GetAsyncKeyState, INPUT, INPUT_0, INPUT_KEYBOARD, KEYBDINPUT, KEYEVENTF_EXTENDEDKEY, KEYEVENTF_KEYUP, KEYEVENTF_SCANCODE, MAPVK_VK_TO_VSC, MapVirtualKeyW,
        SendInput,
    };
    if !editor_on() {
        return Err(larp_core::i18n::text("welcome.editor.no_modmee").to_owned());
    }
    let key = editor_key();
    let vk = key_vk(&key).ok_or_else(|| larp_core::i18n::format("welcome.editor.bad_key", &[&key]))?;
    // The navigation keys are extended keys: without the flag Home arrives as the keypad's 7.
    let extended = matches!(vk, 0x21..=0x28 | 0x2D | 0x2E);
    // SAFETY: a plain query.
    let scan = unsafe { MapVirtualKeyW(u32::from(vk), MAPVK_VK_TO_VSC) } as u16;
    EDITOR_PRESSED.store(now_ms() + EDITOR_AFTER.as_millis() as u64, std::sync::atomic::Ordering::Relaxed);
    std::thread::spawn(move || {
        std::thread::sleep(EDITOR_AFTER);
        // Enter, Space, the mouse's buttons, Home: let go first (two seconds at most).
        let down = |k: i32| (unsafe { GetAsyncKeyState(k) } as u16) & 0x8000 != 0;
        for _ in 0..40 {
            if ![0x0D, 0x20, 0x01, 0x02, 0x24, i32::from(vk)].into_iter().any(down) {
                break;
            }
            std::thread::sleep(std::time::Duration::from_millis(50));
        }
        EDITOR_PRESSED.store(now_ms(), std::sync::atomic::Ordering::Relaxed);
        let input = |up: bool| INPUT {
            r#type: INPUT_KEYBOARD,
            Anonymous: INPUT_0 {
                ki: KEYBDINPUT {
                    wVk: if scan != 0 { 0 } else { vk },
                    wScan: scan,
                    dwFlags: (if up { KEYEVENTF_KEYUP } else { 0 })
                        | (if extended { KEYEVENTF_EXTENDEDKEY } else { 0 })
                        | (if scan != 0 { KEYEVENTF_SCANCODE } else { 0 }),
                    time: 0,
                    dwExtraInfo: 0,
                },
            },
        };
        let size = std::mem::size_of::<INPUT>() as i32;
        // SAFETY: one input, of its own size.
        unsafe { SendInput(1, &input(false), size) };
        std::thread::sleep(std::time::Duration::from_millis(80));
        // SAFETY: as above.
        unsafe { SendInput(1, &input(true), size) };
    });
    Ok(())
}

#[cfg(not(windows))]
pub(in crate::settings) fn open_editor() -> Result<(), String> {
    Err("Windows only".into())
}

/// A lobby player's state in the menu's words.
pub(in crate::settings) fn member_state(state: &str) -> &'static str {
    match (state, russian()) {
        ("playing", true) => "в игре",
        ("playing", false) => "in the game",
        ("connecting", true) => "подключается, загрузка",
        ("connecting", false) => "joining, loading",
        ("lost", true) => "нет связи",
        ("lost", false) => "connection lost",
        ("left", true) => "вышел",
        ("left", false) => "left",
        (_, true) => "в лобби",
        (_, false) => "in the lobby",
    }
}

/// LinkoArts: what a LinkoArts server sells in the Home menu (`mods\Multi\perks.ini`, written by
/// the online mod's makers; the server checks every purchase against the same file):
///
/// ```ini
/// [car]          ; cars, motorbikes, boats: spawn_car
/// banshee = Banshee | Спортивные
/// [air]          ; helicopters and planes: spawn_air
/// buzzard = Buzzard | Вертолёты
/// [place]        ; teleport_place
/// airport = Аэропорт | x, y, z, heading
/// ```
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Perks {
    pub(in crate::settings) car: Vec<Perk>,
    pub(in crate::settings) air: Vec<Perk>,
    pub(in crate::settings) place: Vec<Perk>,
}

/// One thing of [`Perks`]: its id (the model, the place), its name, its group (none for a place
/// unless the file gives a third part).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Perk {
    pub(in crate::settings) id: String,
    pub(in crate::settings) title: String,
    pub(in crate::settings) category: String,
}

pub(in crate::settings) fn perks() -> Perks {
    let path = manifest_path().map(|p| p.with_file_name("Multi").join("perks.ini"));
    parse_perks(&path.and_then(|p| std::fs::read_to_string(p).ok()).unwrap_or_default())
}

pub(in crate::settings) fn parse_perks(text: &str) -> Perks {
    let mut perks = Perks::default();
    let mut section = "";
    for raw in text.lines() {
        let line = raw.trim().trim_start_matches('\u{feff}');
        if line.is_empty() || line.starts_with(';') || line.starts_with('#') {
            continue;
        }
        if line.starts_with('[') {
            section = match line.split(']').next().unwrap_or_default().trim_start_matches('[').trim() {
                "car" => "car",
                "air" => "air",
                "place" => "place",
                _ => "",
            };
            continue;
        }
        let Some((id, rest)) = line.split_once('=') else { continue };
        let id = id.trim();
        if id.is_empty() || !id.bytes().all(|b| b.is_ascii_alphanumeric() || b"_-.".contains(&b)) {
            continue;
        }
        let parts: Vec<&str> = rest.split('|').map(str::trim).collect();
        let title = parts.first().copied().filter(|t| !t.is_empty()).unwrap_or(id).to_owned();
        // A place's second part is where it is; its group, if any, comes third.
        let category = if section == "place" { parts.get(2) } else { parts.get(1) }.copied().unwrap_or_default().to_owned();
        let perk = Perk { id: id.to_owned(), title, category };
        match section {
            "car" => perks.car.push(perk),
            "air" => perks.air.push(perk),
            "place" => perks.place.push(perk),
            _ => {}
        }
    }
    perks
}

/// A mod F10 can ask LinkoArts Launcher to get and switch on (`mods\linkomods-offer.ini`):
/// `state` is `on`, `busy`, `failed:<why>`, `off` or `missing`.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Offer {
    pub(in crate::settings) id: String,
    pub(in crate::settings) name: String,
    pub(in crate::settings) state: String,
}

pub(in crate::settings) fn offers() -> Vec<Offer> {
    let Some(path) = manifest_path().map(|p| p.with_file_name("linkomods-offer.ini")) else {
        return Vec::new();
    };
    let text = std::fs::read_to_string(path).unwrap_or_default();
    let mut out: Vec<Offer> = Vec::new();
    for raw in text.lines() {
        let line = raw.trim();
        if line == "[offer]" {
            out.push(Offer::default());
            continue;
        }
        let (Some(o), Some((k, v))) = (out.last_mut(), line.split_once('=')) else { continue };
        match k.trim() {
            "id" => o.id = v.trim().to_owned(),
            "name" => o.name = v.trim().to_owned(),
            "state" => o.state = v.trim().to_owned(),
            _ => {}
        }
    }
    out.retain(|o| !o.id.is_empty());
    out
}

/// Asks the launcher to get and switch on mod `id` (`mods\linkomods-request.ini`).
pub(in crate::settings) fn ask_enable(id: &str) -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("linkomods-request.ini");
    std::fs::write(path, format!("enable = {id}\r\n")).map_err(|e| e.to_string())
}

/// Joins the private lobby `code` (6 letters and digits): it goes into the multiplayer's own
/// settings, which it reads again every second (a public lobby chosen before is let go).
pub(in crate::settings) fn join_code(code: &str) -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("Multi")
        .join("settings.ini");
    let mut text = std::fs::read_to_string(&path).map_err(|e| e.to_string())?;
    for (key, value) in [("lobby_public", "0"), ("lobby_room", ""), ("lobby_node", "")] {
        if ini_get(&text, key).is_some() {
            text = ini_set(&text, key, value);
        }
    }
    text = ini_set(&text, "lobby_code", code);
    text = ini_set(&text, "enabled", "1");
    std::fs::write(path, text).map_err(|e| e.to_string())
}

/// A public lobby of the multiplayer's list (`mods\Multi\lobbies.ini`, written by the mod when
/// asked with [`multi_command`] `refresh`).
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct PublicLobby {
    /// The full id to join with (`public::...`).
    pub(in crate::settings) room: String,
    pub(in crate::settings) node: String,
    pub(in crate::settings) players: u32,
    pub(in crate::settings) max: u32,
    pub(in crate::settings) open: bool,
    pub(in crate::settings) name: String,
    /// The lobby's class and region, as the nodes list them.
    pub(in crate::settings) class: String,
    pub(in crate::settings) region: String,
}

/// The public lobby list: its state (`ok`, `loading`, `error:<why>`, empty: never asked), when
/// it was made (Unix seconds) and the lobbies.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct PublicList {
    pub(in crate::settings) state: String,
    pub(in crate::settings) updated: u64,
    pub(in crate::settings) lobbies: Vec<PublicLobby>,
}

pub(in crate::settings) fn public_lobbies() -> PublicList {
    manifest_path()
        .map(|p| p.with_file_name("Multi").join("lobbies.ini"))
        .and_then(|p| std::fs::read_to_string(p).ok())
        .map(|t| parse_public(&t))
        .unwrap_or_default()
}

fn parse_public(text: &str) -> PublicList {
    let mut list = PublicList::default();
    let mut in_lobby = false;
    for raw in text.lines() {
        let line = raw.split(';').next().unwrap_or("").trim();
        match line {
            "[list]" => {
                in_lobby = false;
                continue;
            }
            "[lobby]" => {
                list.lobbies.push(PublicLobby::default());
                in_lobby = true;
                continue;
            }
            _ => {}
        }
        let Some((k, v)) = line.split_once('=') else { continue };
        let (k, v) = (k.trim(), v.trim());
        if !in_lobby {
            match k {
                "state" => list.state = v.to_owned(),
                "updated" => list.updated = v.parse().unwrap_or(0),
                _ => {}
            }
            continue;
        }
        let Some(l) = list.lobbies.last_mut() else { continue };
        match k {
            "room" => l.room = v.to_owned(),
            "node" => l.node = v.to_owned(),
            "players" => l.players = v.parse().unwrap_or(0),
            "max" => l.max = v.parse().unwrap_or(0),
            "open" => l.open = v == "1",
            "name" => l.name = v.to_owned(),
            "class" => l.class = v.to_owned(),
            "region" => l.region = v.to_owned(),
            _ => {}
        }
    }
    list.lobbies.retain(|l| !l.room.is_empty() && !l.node.is_empty());
    list
}

/// LinkoArts: a server of the player's list (`mods\Multi\servers.ini`, written by LinkoArts
/// Launcher from Where to play?): its name, `host:port` and lobby code.
#[derive(Debug, Clone, Default, PartialEq)]
pub(in crate::settings) struct Server {
    pub(in crate::settings) name: String,
    pub(in crate::settings) address: String,
    pub(in crate::settings) code: String,
}

pub(in crate::settings) fn servers() -> Vec<Server> {
    manifest_path()
        .map(|p| p.with_file_name("Multi").join("servers.ini"))
        .and_then(|p| std::fs::read_to_string(p).ok())
        .map(|t| parse_servers(&t))
        .unwrap_or_default()
}

fn parse_servers(text: &str) -> Vec<Server> {
    let mut list: Vec<Server> = Vec::new();
    for raw in text.lines() {
        let line = raw.trim();
        if line == "[server]" {
            list.push(Server::default());
            continue;
        }
        let Some((k, v)) = line.split_once('=') else { continue };
        let Some(s) = list.last_mut() else { continue };
        let v = v.trim().to_owned();
        match k.trim() {
            "name" => s.name = v,
            "address" => s.address = v,
            "code" => s.code = v,
            _ => {}
        }
    }
    list.retain(|s| !s.address.is_empty() && s.code.chars().count() == 6);
    list
}

/// Tells the multiplayer to do `command` (`create_private`, `create_public`, `join_code`,
/// `join_room`, `leave`, `refresh`) with its `keys` (`mods\Multi\command.ini`, which the mod
/// reads within half a second, does once per id and deletes; the Lobby row shows what came
/// of it). The id it was given.
pub(in crate::settings) fn multi_command(command: &str, keys: &[(&str, &str)]) -> Result<u64, String> {
    let dir = manifest_path().ok_or("LinkoArts Launcher is not here")?.with_file_name("Multi");
    let id = std::time::SystemTime::now()
        .duration_since(std::time::UNIX_EPOCH)
        .map_or(0, |d| d.as_millis() as u64);
    let mut text = format!("id = {id}\r\ncommand = {command}\r\n");
    for (k, v) in keys {
        text.push_str(&format!("{k} = {v}\r\n"));
    }
    // Whole or not at all: the mod may read at any moment.
    let tmp = dir.join("command.ini.tmp");
    std::fs::write(&tmp, text).map_err(|e| e.to_string())?;
    std::fs::rename(&tmp, dir.join("command.ini")).map_err(|e| e.to_string())?;
    Ok(id)
}

/// Asks the launcher to open MurCHAT's own picker of friends to invite (`pick = 1`).
pub(in crate::settings) fn invite_pick() -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("murchat-invite.ini");
    let mut text = std::fs::read_to_string(&path).unwrap_or_default();
    text.push_str("pick = 1\r\n");
    std::fs::write(path, text).map_err(|e| e.to_string())
}

/// Asks the launcher to invite friend `id` (`mods\murchat-invite.ini`, taken within two seconds).
pub(in crate::settings) fn invite(id: &str) -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("murchat-invite.ini");
    let mut text = std::fs::read_to_string(&path).unwrap_or_default();
    text.push_str(&format!("invite = {id}\r\n"));
    std::fs::write(path, text).map_err(|e| e.to_string())
}

/// Asks the launcher to ask `id` (a friend, or someone from a shared MurCHAT server) to let this
/// player into their open lobby; on yes the game moves there by itself.
pub(in crate::settings) fn ask_join(id: &str) -> Result<(), String> {
    let path = manifest_path()
        .ok_or("LinkoArts Launcher is not here")?
        .with_file_name("murchat-invite.ini");
    let mut text = std::fs::read_to_string(&path).unwrap_or_default();
    text.push_str(&format!("join = {id}\r\n"));
    std::fs::write(path, text).map_err(|e| e.to_string())
}

/// What became of asking to join, in the menu's language (empty: not asked).
pub(in crate::settings) fn join_state(f: &Friend) -> String {
    let ru = russian();
    let (state, why) = f.join.split_once(':').unwrap_or((f.join.as_str(), ""));
    match (state, why, ru) {
        ("", _, _) => String::new(),
        ("asking", _, true) => "просимся…".into(),
        ("asking", _, false) => "asking…".into(),
        ("granted", _, true) => "пустил - заходим".into(),
        ("granted", _, false) => "let in - joining".into(),
        ("denied", _, true) => "не пустил: лобби закрыто".into(),
        ("denied", _, false) => "said no: lobby closed".into(),
        ("expired", _, true) => "не ответил".into(),
        ("expired", _, false) => "no answer".into(),
        ("failed", "not_joinable", true) => "лобби закрыто".into(),
        ("failed", "not_joinable", false) => "lobby closed".into(),
        ("failed", "not_allowed", true) => "нельзя: не друзья и нет общего сервера".into(),
        ("failed", "not_allowed", false) => "not allowed".into(),
        ("failed", "rate_limited", true) => "слишком часто, подождите".into(),
        ("failed", "rate_limited", false) => "too often, wait".into(),
        (_, why, true) => format!("не вышло: {why}"),
        (_, why, false) => format!("did not work: {why}"),
    }
}

/// A friend's line in F10: what they are doing, or what became of the invite.
pub(in crate::settings) fn friend_state(f: &Friend) -> String {
    let joining = join_state(f);
    if !joining.is_empty() {
        return joining;
    }
    let ru = russian();
    let invite = f.invite.split(':').next().unwrap_or("");
    let text = match (invite, ru) {
        ("pending", true) => "позовём, когда будет лобби",
        ("pending", false) => "invited once the lobby is up",
        ("sent", true) => "приглашение отправлено",
        ("sent", false) => "invite sent",
        ("joining", true) => "подключается",
        ("joining", false) => "joining",
        ("declined", true) => "отказался",
        ("declined", false) => "said no",
        ("expired", true) => "приглашение истекло",
        ("expired", false) => "invite expired",
        ("failed", true) => "не отправлено",
        ("failed", false) => "not sent",
        _ if !f.via.is_empty() => {
            return if ru {
                format!("с сервера {} - в игре", f.via)
            } else {
                format!("from {} - playing", f.via)
            };
        }
        _ if f.open() => {
            return (if ru { "в игре, лобби открыто" } else { "playing, lobby open" }).to_owned();
        }
        _ => match (f.playing, f.status.as_str(), ru) {
            (true, _, true) => "играет в LinkoArts",
            (true, _, false) => "playing LinkoArts",
            (_, "online", true) => "в сети - позвать",
            (_, "online", false) => "online - invite",
            (_, "idle", true) => "отошёл - позвать",
            (_, "idle", false) => "away - invite",
            (_, "dnd", true) => "не беспокоить",
            (_, "dnd", false) => "do not disturb",
            (_, _, true) => "не в сети",
            (_, _, false) => "offline",
        },
    };
    text.to_owned()
}

pub(in crate::settings) fn mods() -> Vec<Mod> {
    manifest_path()
        .and_then(|p| std::fs::read_to_string(p).ok())
        .map(|text| parse(&text))
        .unwrap_or_default()
}

fn lines(mods: &[Mod]) -> Vec<Line> {
    let mut out = Vec::new();
    for (i, m) in mods.iter().enumerate() {
        out.push(Line::Mod(i));
        for j in 0..m.settings.len() {
            out.push(Line::Setting(i, j));
        }
    }
    if out.is_empty() {
        out.push(Line::Nothing);
    }
    out
}

/// `key`'s value in an ini text (`key=value`, spaces around either allowed; comments skipped).
fn ini_get(text: &str, key: &str) -> Option<String> {
    text.lines().find_map(|line| {
        let line = line.trim();
        if line.starts_with(['#', ';', '[']) {
            return None;
        }
        let (k, v) = line.split_once('=')?;
        (k.trim() == key).then(|| v.trim().to_owned())
    })
}

/// `text` with `key` set to `value`: its line changed in place, or one added at the end.
fn ini_set(text: &str, key: &str, value: &str) -> String {
    let mut done = false;
    let newline = if text.contains("\r\n") { "\r\n" } else { "\n" };
    let mut out: Vec<String> = text
        .lines()
        .map(|line| {
            let t = line.trim();
            let named = !t.starts_with(['#', ';', '['])
                && t.split_once('=').is_some_and(|(k, _)| k.trim() == key);
            if named && !done {
                done = true;
                format!("{key}={value}")
            } else {
                line.to_owned()
            }
        })
        .collect();
    if !done {
        out.push(format!("{key}={value}"));
    }
    let mut text = out.join(newline);
    text.push_str(newline);
    text
}

/// The index among its choices of what the setting's file says now.
pub(in crate::settings) fn current(s: &Setting) -> usize {
    let now = std::fs::read_to_string(&s.file)
        .ok()
        .and_then(|text| ini_get(&text, &s.key))
        .unwrap_or_else(|| s.default.clone());
    s.choices
        .iter()
        .position(|c| c.value.eq_ignore_ascii_case(&now))
        .or_else(|| {
            s.choices
                .iter()
                .position(|c| c.value.eq_ignore_ascii_case(&s.default))
        })
        .unwrap_or(0)
}

pub(in crate::settings) fn choice_text(c: &Choice) -> &str {
    if russian() { &c.ru } else { &c.en }
}

/// The index of the setting's default among its choices.
pub(in crate::settings) fn default_index(s: &Setting) -> usize {
    s.choices
        .iter()
        .position(|c| c.value.eq_ignore_ascii_case(&s.default))
        .unwrap_or(0)
}

pub(in crate::settings) fn write(s: &Setting, idx: usize) -> Result<(), String> {
    let Some(c) = s.choices.get(idx) else {
        return Err("no such choice".into());
    };
    let text = std::fs::read_to_string(&s.file).unwrap_or_default();
    if let Some(folder) = s.file.parent() {
        std::fs::create_dir_all(folder).map_err(|e| e.to_string())?;
    }
    std::fs::write(&s.file, ini_set(&text, &s.key, &c.value)).map_err(|e| e.to_string())
}

fn file_name(p: &Path) -> String {
    p.file_name()
        .unwrap_or_default()
        .to_string_lossy()
        .into_owned()
}

pub(super) fn act_on(s: &mut State, act: u32) {
    // A server that locks the menus: nothing to set here.
    let mods = if menu_locked() { Vec::new() } else { mods() };
    let list = lines(&mods);
    let at = s.menu.cursor[TAB_MODS].min(list.len() - 1);
    let cur = list[at];
    s.menu.note = None;
    if let Some(e) = s.menu.edit {
        let Line::Setting(i, j) = cur else {
            s.menu.edit = None;
            return;
        };
        let setting = &mods[i].settings[j];
        let n = setting.choices.len().max(1);
        if act & (UP | LEFT) != 0 {
            s.menu.edit = Some((e + n - 1) % n);
        } else if act & (DOWN | RIGHT) != 0 {
            s.menu.edit = Some((e + 1) % n);
        } else if act & CONFIRM != 0 {
            s.menu.edit = None;
            let ru = russian();
            s.menu.note = Some(match write(setting, e) {
                Ok(()) => format!(
                    "{} -> {} ({}, {})",
                    pick_text(&setting.label),
                    choice_text(&setting.choices[e]),
                    file_name(&setting.file),
                    match (setting.now, ru) {
                        (true, true) => "сразу",
                        (true, false) => "at once",
                        (false, true) => "после перезапуска",
                        (false, false) => "at the next start",
                    }
                ),
                Err(error) => format!("{}: {error}", file_name(&setting.file)),
            });
        } else if act & BACK != 0 {
            s.menu.edit = None;
        }
        return;
    }
    if act & UP != 0 {
        s.menu.cursor[TAB_MODS] = (at + list.len() - 1) % list.len();
    } else if act & DOWN != 0 {
        s.menu.cursor[TAB_MODS] = (at + 1) % list.len();
    } else if act & (LEFT | PREV_PAGE) != 0 {
        s.menu.page = (TAB_MODS + PAGE_COUNT - 1) % PAGE_COUNT;
    } else if act & (RIGHT | NEXT_PAGE) != 0 {
        s.menu.page = (TAB_MODS + 1) % PAGE_COUNT;
    } else if act & CONFIRM != 0 {
        if let Line::Setting(i, j) = cur {
            s.menu.edit = Some(current(&mods[i].settings[j]));
        }
    } else if act & BACK != 0 {
        close(s);
        return;
    }
    keep_cursor_in_view(s);
}

pub(super) fn show(s: &State) {
    let locked = menu_locked();
    let mods = if locked { Vec::new() } else { mods() };
    let list = lines(&mods);
    let at = s.menu.cursor[TAB_MODS].min(list.len() - 1);
    let top = s.menu.top[TAB_MODS];
    let ru = russian();
    let mut rows = Vec::new();
    rows.push(title_row(TAB_MODS));
    rows.push(row(
        Band::Plain,
        vec![span(
            1,
            if ru {
                "Моды, включённые в LinkoArts Launcher, по порядку: их клавиши и настройки."
            } else {
                "The mods switched on in LinkoArts Launcher, in order: their keys and settings."
            },
            Tone::Dim,
        )],
    ));
    rows.push(rule());
    for slot in 0..VISIBLE {
        let Some(&line) = list.get(top + slot) else {
            rows.push(row(Band::Plain, Vec::new()));
            continue;
        };
        let selected = top + slot == at;
        let mut spans = Vec::new();
        match line {
            Line::Nothing if locked => spans.push(span(LABEL_AT, locked_text(), Tone::Dim)),
            Line::Nothing => spans.push(span(
                LABEL_AT,
                if ru {
                    "Нет модов: включите их во вкладке «Моды» лаунчера."
                } else {
                    "No mods: switch them on on the launcher's Mods page."
                },
                Tone::Dim,
            )),
            Line::Mod(i) => {
                spans.push(span(LABEL_AT, mods[i].name.clone(), Tone::Heading));
                spans.push(span(
                    VALUE_AT,
                    if ru { "включён" } else { "on" },
                    Tone::Value,
                ));
            }
            Line::Setting(i, j) => {
                let setting = &mods[i].settings[j];
                spans.push(span(
                    LABEL_AT + 2,
                    pick_text(&setting.label).to_owned(),
                    if selected { Tone::Heading } else { Tone::Text },
                ));
                let value = match s.menu.edit.filter(|_| selected) {
                    Some(e) => format!(
                        "< {} >",
                        setting.choices.get(e).map(choice_text).unwrap_or("")
                    ),
                    None => setting
                        .choices
                        .get(current(setting))
                        .map(choice_text)
                        .unwrap_or("")
                        .to_owned(),
                };
                spans.push(span(VALUE_AT, value, Tone::Value));
                let (when, tone) = match (setting.now, ru) {
                    (true, true) => ("сразу", Tone::Now),
                    (true, false) => ("now", Tone::Now),
                    (false, true) => ("перезапуск", Tone::Later),
                    (false, false) => ("restart", Tone::Later),
                };
                spans.push(span(WHEN_AT, when, tone));
            }
        }
        rows.push(row(
            if selected {
                Band::Selected
            } else {
                Band::Plain
            },
            spans,
        ));
    }
    rows.push(rule());
    let about = match list[at] {
        Line::Mod(i) => pick_text(&mods[i].keys).to_owned(),
        Line::Setting(i, j) => pick_text(&mods[i].settings[j].about).to_owned(),
        Line::Nothing => String::new(),
    };
    let mut about = wrap(&about, (COLUMNS - 2) as usize);
    about.resize(ABOUT_ROWS + EFFECT_ROWS, String::new());
    for line in about.into_iter().take(ABOUT_ROWS + EFFECT_ROWS) {
        rows.push(row(Band::Plain, vec![span(1, line, Tone::Text)]));
    }
    // The RP server's own files have no line of the list: said here while no note is.
    let files = || crate::settings::welcome::rp_files().map(|(_, whole)| larp_core::i18n::text(whole).to_owned());
    let status = s.menu.note.clone().or_else(files).unwrap_or_default();
    rows.push(row(Band::Plain, vec![span(1, status, Tone::Later)]));
    rows.push(rule());
    let hints = match (s.menu.edit.is_some(), ru) {
        (true, true) => "Влево/Вправо выбор   A/Enter задать   B/Esc отмена",
        (true, false) => "Left/Right choose   A/Enter set   B/Esc cancel",
        (false, true) => "Вверх/Вниз   Влево/Вправо вкладка   Enter изменить   Esc закрыть",
        (false, false) => "Up/Down move  Left/Right tab  Enter edit  Esc close  F10 hide",
    };
    rows.push(row(Band::Plain, vec![span(1, hints, Tone::Dim)]));
    overlay::show(Panel {
        columns: COLUMNS,
        rows,
    });
}

#[cfg(test)]
mod tests {
    /// The online mod's status is found where the runner loads the mods from, with or without
    /// the launcher's manifest: a start without the launcher (no `linkomods.ini`) still has its
    /// greeting and its server page. The manifest's folder goes first, then the mods' order.
    #[test]
    fn the_online_mods_folder_is_found_without_the_launchers_manifest() {
        use std::path::{Path, PathBuf};
        let exe = Path::new(r"C:\pkg\runner\LinkoArts-VI.exe");
        let package = PathBuf::from(r"C:\pkg\mods");
        let beside = PathBuf::from(r"C:\pkg\runner\mods");
        let given = PathBuf::from(r"D:\mods");
        let found = |given: Option<PathBuf>, files: &[PathBuf], dirs: &[PathBuf]| {
            super::mods_dir_of(given, exe, |p| files.iter().any(|f| f == p), |p| dirs.iter().any(|d| d == p))
        };
        // No manifest anywhere: the folder with `Multi`.
        assert_eq!(found(None, &[], &[package.join("Multi")]), Some(package.clone()));
        assert_eq!(found(None, &[], &[beside.join("Multi")]), Some(beside.clone()));
        assert_eq!(found(Some(given.clone()), &[], &[given.join("Multi"), package.join("Multi")]), Some(given.clone()));
        // The manifest's folder first, wherever `Multi` also is.
        assert_eq!(found(None, &[beside.join("linkomods.ini")], &[package.join("Multi")]), Some(beside.clone()));
        assert_eq!(found(None, &[package.join("linkomods.ini")], &[package.join("Multi")]), Some(package.clone()));
        // Neither: no folder.
        assert_eq!(found(None, &[], &[]), None);
    }


    #[test]
    fn the_launchers_server_list_reads_and_drops_entries_without_an_address_or_code() {
        let text = "[server]\nname = Home\naddress = 95.12.34.56:7790\ncode = LINKO1\n[server]\nname = bad\naddress = 1.2.3.4:7790\ncode = X\n[server]\nname = none\n";
        let list = parse_servers(text);
        assert_eq!(list.len(), 1);
        assert_eq!(list[0].name, "Home");
        assert_eq!(list[0].address, "95.12.34.56:7790");
    }


    #[test]
    fn the_public_list_is_read_with_its_lobbies() {
        let l = parse_public(
            "[list]\nstate = ok\nupdated = 1733850000\n[lobby]\nroom = public::abc ; full id\nnode = rs-eu-fr-one\nplayers = 3\nmax = 8\nopen = 1\nname = Vice City\nclass = crack\nregion = eu-fr\n[lobby]\nroom = public::x\n",
        );
        assert_eq!(l.state, "ok");
        assert_eq!(l.updated, 1_733_850_000);
        assert_eq!(l.lobbies.len(), 1, "a lobby with no node is left out");
        let a = &l.lobbies[0];
        assert_eq!((a.room.as_str(), a.node.as_str(), a.players, a.max, a.open, a.name.as_str()), ("public::abc", "rs-eu-fr-one", 3, 8, true, "Vice City"));
        assert_eq!(parse_public(""), PublicList::default());
    }

    use super::*;

    const MANIFEST: &str = "# LinkoArts Launcher\r\n[mod]\r\nid = kerosene\r\nname = Kerosene\r\nkeys.ru = F5 - меню\r\nkeys.en = F5: the menu\r\n[mod]\r\nname = Kerosene Multi\r\n[setting]\r\nfile = C:\\g\\mods\\Multi\\settings.ini\r\nkey = enabled\r\nlabel.ru = Онлайн\r\nlabel.en = Online\r\nwhen = now\r\ndefault = 0\r\nchoices = 0:выкл:off|1:вкл:on\r\n[setting]\r\nkey = broken\r\n";

    #[test]
    fn the_manifest_lists_the_mods_in_order_with_their_settings() {
        let mods = parse(MANIFEST);
        assert_eq!(mods.len(), 2);
        assert_eq!(mods[0].name, "Kerosene");
        assert_eq!(mods[0].keys[1], "F5: the menu");
        assert!(mods[0].settings.is_empty());
        // The second setting has no file or choices: left out.
        assert_eq!(mods[1].settings.len(), 1);
        let s = &mods[1].settings[0];
        assert_eq!(s.key, "enabled");
        assert!(s.now);
        assert_eq!(
            s.choices[1],
            Choice {
                value: "1".into(),
                ru: "вкл".into(),
                en: "on".into()
            }
        );
        assert_eq!(
            lines(&mods),
            [Line::Mod(0), Line::Mod(1), Line::Setting(1, 0)]
        );
        assert_eq!(lines(&[]), [Line::Nothing]);
    }

    #[test]
    fn the_lobby_and_its_players_are_read() {
        let lobby = parse_lobby(
            "state=connected\nrole=host\ncode=ABC123\nplayers=3\nme=Linko\n[player]\nname=Ann\nstate=playing\n[player]\nname=Bob\nstate=lost\n",
        );
        assert_eq!(lobby.state, "connected");
        assert_eq!(lobby.code, "ABC123");
        assert_eq!(lobby.me, "Linko");
        assert_eq!(lobby.members.len(), 2);
        assert_eq!(lobby.members[1].state, "lost");
        let live = parse_voice_live("[voice]\nlevel=140\ntalking=1\ntalkers=p_1|p_2\n");
        assert_eq!((live.level, live.talking, live.talkers), (100, true, vec!["p_1".to_owned(), "p_2".to_owned()]));
        assert_eq!(parse_voice_live("level=0\ntalking=0\ntalkers=\n"), VoiceLive::default());
        // The mod's `players` leaves this player out; who left is not here.
        let two = parse_lobby("state=connected\nplayers=1\nme=Linko\n[player]\nname=Ann\nstate=playing\n[player]\nname=Bob\nstate=left\n");
        assert_eq!((two.online(), parse_lobby("state=connected\nplayers=1\n").online()), (2, 1));
    }

    #[test]
    fn the_rp_packs_rules_are_read_from_its_toml() {
        let text = "[spawn]\ntitle = \"не правило\"\n\n[[rule]]\ncode = \"rp\"\ntitle = \"Играйте роль\"\ntext = \"Говорите \\\"как он\\\".\"\n\n[[rule]]\ntitle = \"DM\"\ntext = \"Без причины нельзя\"\n[jail]\ntitle = \"x\"\n";
        assert_eq!(
            parse_rp_rules(text),
            vec![("Играйте роль".to_owned(), "Говорите \"как он\".".to_owned()), ("DM".to_owned(), "Без причины нельзя".to_owned())]
        );
        assert!(parse_rp_rules("").is_empty());
    }

    #[test]
    fn a_server_that_locks_the_menus_says_menu_in_its_locks() {
        let a = parse_lobby("state=connected\n[account]\naccounts=required\nlocks=god,menu,teleport\n").account.unwrap();
        assert!(locks_menu(&a));
        let b = parse_lobby("state=connected\n[account]\naccounts=required\nlocks=god,teleport\n").account.unwrap();
        assert!(!locks_menu(&b), "the old locks alone: Linkomods as before");
        assert!(!locks_menu(&Account::default()), "solo play, a host's own server");
        // The classic panel on such a server: no mod, no setting, only the line that says why.
        assert_eq!(lines(&[]), [Line::Nothing]);
    }

    #[test]
    fn the_start_of_rp_start_is_read_its_slots_steps_and_lists() {
        let text = "[rp]\nslot_need=1\nchar_slot=2\nchar_role=state\nchar_step=clothes\nchar_sex=f\nchar_base=mandy\n\
            char_model=error:нужен новый Kerosene\nchar_tattoo=arm_anchor,neck_star\nchar_clothes=top:top_tee,legs:legs_jeans\nchar_refused=Не по порядку\n\
            spawn_need=1\nbackstory=\n\
            [rp_spawn]\nvisa=Рабочая виза|Аэропорт Вайс-Сити|Госслужащий в командировке|icon=crest\n\
            [rp_slots]\n1=Иван Петров|crime|used\n2=|state|free\n\
            [rp_base]\nmandy=Мэнди|sex=f|preset=1\nkate=Кейт|sex=f\n\
            [rp_wardrobe]\ntop_tee=Футболка|slot=top\n\
            [rp_tattoo]\narm_anchor=Якорь|arm\n";
        let st = parse_lobby(text).rp.expect("an RP server").start;
        assert!(st.slot_need && st.spawn_need);
        assert_eq!((st.char_slot.as_str(), st.char_role.as_str(), st.step.as_str(), st.sex.as_str(), st.base.as_str()), ("2", "state", "clothes", "f", "mandy"));
        assert_eq!(st.tattoo, vec!["arm_anchor".to_owned(), "neck_star".to_owned()]);
        assert_eq!(st.clothes, vec![("top".to_owned(), "top_tee".to_owned()), ("legs".to_owned(), "legs_jeans".to_owned())]);
        assert_eq!(st.refused, "Не по порядку");
        assert_eq!(st.model, "error:нужен новый Kerosene");
        assert_eq!(st.spawns, vec![["visa", "Рабочая виза", "Аэропорт Вайс-Сити", "Госслужащий в командировке", "crest"].map(str::to_owned)]);
        assert_eq!(st.slots, vec![("1".into(), "Иван Петров".into(), "crime".into(), true), ("2".into(), String::new(), "state".into(), false)]);
        assert_eq!(st.bases, vec![("mandy".into(), "Мэнди".into(), "f".into(), true), ("kate".into(), "Кейт".into(), "f".into(), false)]);
        assert_eq!(st.wardrobe, vec![["top_tee", "Футболка", "top"].map(str::to_owned)]);
        assert_eq!(st.tattoos, vec![["arm_anchor", "Якорь", "arm"].map(str::to_owned)]);
    }

    #[test]
    fn the_guide_its_hotels_a_shack_and_the_alarm_of_rp_start_are_read() {
        let text = "[rp]\nshack=pg_trailer_2\nlocks=1\nshack_alarm=pg_trailer_2\nshack_alarm_left_s=64\n\
            [rp_guide]\ntitle=Гид штата Леонида\nhello=Добро пожаловать = рады\nmark=marbelle\n\
            [rp_guide_step]\nsleep=Где переночевать|Ближайшие отели — ниже.\n\
            [rp_hotel]\nmarbelle=Отель «Марбелл»|stars=3|day=179|week=1253|free=24|dist=850\nnone=Без цен|stars=|day=|week=|free=|dist=\n\
            [rp_shack]\nid=pg_trailer_1\nname=Трейлер №1\nkind=trailer\nstate=taken\nowner=Анна Ли\nasleep=1\nbreak_left_s=\nblocked=0\nlocks=1\ncan=break, claim\n\
            [rp_shacks]\npg_trailer_1=Трейлер №1|trailer|taken|Анна Ли|asleep=1\n\
            [rp_frozen]\npg_trailer_3:lockpick=Отмычка|2\n";
        let st = parse_lobby(text).rp.expect("an RP server").stay;
        assert_eq!((st.own.as_str(), st.locks.as_str(), st.alarm.as_str(), st.alarm_left_s), ("pg_trailer_2", "1", "pg_trailer_2", Some(64)));
        let g = st.guide.expect("the guide");
        assert_eq!((g.title.as_str(), g.hello.as_str(), g.mark.as_str()), ("Гид штата Леонида", "Добро пожаловать = рады", "marbelle"));
        assert_eq!(g.steps, vec![["sleep", "Где переночевать", "Ближайшие отели — ниже."].map(str::to_owned)]);
        assert_eq!(
            g.hotels[0],
            RpHotel { id: "marbelle".into(), name: "Отель «Марбелл»".into(), stars: 3, day: Some(179), week: Some(1253), free: Some(24), dist: Some(850.0) }
        );
        assert_eq!(g.hotels[1], RpHotel { id: "none".into(), name: "Без цен".into(), ..RpHotel::default() });
        let h = st.shack.expect("the shack");
        assert_eq!((h.id.as_str(), h.kind.as_str(), h.state.as_str(), h.owner.as_str(), h.asleep, h.blocked), ("pg_trailer_1", "trailer", "taken", "Анна Ли", true, false));
        assert_eq!((h.break_left_s, h.can.clone()), (None, vec!["break".to_owned(), "claim".to_owned()]));
        assert_eq!(st.frozen, vec![("pg_trailer_3".into(), "lockpick".into(), "Отмычка".into(), 2)]);
        assert_eq!((st.guide_seq, st.shack_seq), (None, None));
    }

    #[test]
    fn an_rp_servers_character_money_knock_out_and_jail_are_read() {
        let text = "state=connected\n[account]\naccounts=required\n[chat]\nseq=2\n[chat_line]\nn=1\nch=try\nname=Иван Петров\nok=1\ntext=открыть дверь\n\
            [rp]\nneed_char=0\nfirst_name=Иван\nlast_name=Петров\nborn=1990-05-12\nsex=m\npassport=123456\ncash=1200\nbank=45000\n\
            transfer_left=200000\nlife=downed\nlife_left_s=120\ncan_hospital=0\nlife_carried=2\naid_text=Вас везёт Анна Смирнова.\nmedic_called=1\nmedic_price=300\nhospital_price=600\n\
            life_end=7:medic:300\njail_left_s=750\njail_kind=admin\njail_reason=DM = убийство без причины\nanswer=5:rp_transfer:ok\n\
            [rp_log]\nat=1733850000\nacct=bank\ndelta=-500\nafter=44500\nreason=transfer\nother=654321\n\
            [rp_near]\nuid=5\nname=Анна Смирнова\ndist=2.1\ndown=1\n[rp_near]\nname=без uid\n\
            [rp_offer]\nid=9\nkind=cash\nfrom=Анна Смирнова\nfrom_uid=5\namount=500\nleft_s=25\n\
            [rp_reviving]\nuid=7\nname=Иван Петров\nby=5\nby_name=Анна Смирнова\nleft_s=7\n";
        let lobby = parse_lobby(text);
        let rp = lobby.rp.expect("an RP server");
        assert_eq!((rp.name(), rp.passport.as_str(), rp.has_char()), ("Иван Петров".to_owned(), "123456", true));
        assert_eq!((rp.cash, rp.bank, rp.transfer_left), (Some(1200), Some(45000), Some(200_000)));
        assert!(rp.downed && rp.medic_called && !rp.can_hospital);
        assert_eq!((rp.carried, rp.ems.key("aid_text")), (2, "Вас везёт Анна Смирнова."));
        assert_eq!(parse_lobby("[rp]\nlife=downed\n").rp.map(|r| r.carried), Some(0), "a mod without the key");
        assert_eq!((rp.life_left_s, rp.medic_price, rp.hospital_price, rp.life_end.as_str()), (120, Some(300), Some(600), "7:medic:300"));
        assert_eq!((rp.jail_left_s, rp.jail_kind.as_str(), rp.jail_reason.as_str()), (750, "admin", "DM = убийство без причины"));
        assert_eq!(rp.answer, "5:rp_transfer:ok");
        assert_eq!(rp.log, vec![RpLog { at: 1_733_850_000, acct: "bank".into(), delta: -500, after: Some(44500), reason: "transfer".into(), other: "654321".into(), other_name: String::new() }]);
        assert_eq!(rp.reviving, Some(RpReviving { uid: "7".into(), name: "Иван Петров".into(), by: "5".into(), by_name: "Анна Смирнова".into(), left_s: 7 }));
        assert_eq!(rp.near, vec![RpNear { uid: "5".into(), name: "Анна Смирнова".into(), dist: Some(2.1), down: Some(true) }], "one without a uid is dropped");
        assert_eq!(rp.offers, vec![RpOffer { id: "9".into(), kind: "cash".into(), from: "Анна Смирнова".into(), from_uid: "5".into(), amount: 500, left_s: Some(25) }]);
        assert_eq!(lobby.chat.unwrap().lines[0].ok, Some(true));
        // Jobs and papers (server-core, 15 Dec 2026).
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=123456\nlicenses=car, weapon\nfines_due=250\njob=courier\njob_title=Курьер\njob_active=1\n\
             job_point=Причал = север\njob_pay=170\njob_earned=340\njob_deliveries=2\njob_hour_left=4660\n\
             [rp_job_kind]\nid=courier\ntitle=Курьер\n[rp_license]\nkind=car\ntitle=Права\nprice=400\n\
             [rp_fine]\nid=9\namount=250\nreason=Парковка = 2 ч\nby=adm\nat=7\ndue_s=-5\n\
             [rp_passport_shown]\nseq=3\nfrom=5\nname=Анна Смирнова\npassport=654321\nborn=2000-01-02\nage=26\nsex=f\n",
        )
        .rp
        .unwrap();
        assert_eq!(rp.licenses, vec!["car".to_owned(), "weapon".to_owned()]);
        assert_eq!(rp.fines_due, Some(250));
        assert_eq!(
            rp.job,
            RpJob { id: "courier".into(), title: "Курьер".into(), active: true, point: "Причал = север".into(), pay: Some(170), earned: Some(340), deliveries: Some(2), hour_left: Some(4660), ..RpJob::default() }
        );
        assert_eq!(rp.job_kinds, vec![RpJobKind { id: "courier".into(), title: "Курьер".into() }]);
        assert_eq!(rp.license_kinds, vec![RpLicense { kind: "car".into(), title: "Права".into(), price: Some(400) }]);
        assert_eq!(rp.fines, vec![RpFine { id: "9".into(), amount: 250, reason: "Парковка = 2 ч".into(), by: "adm".into(), at: 7, due_s: Some(-5) }]);
        assert_eq!(rp.shown.as_ref().map(|p| (p.seq, p.name.as_str(), p.age)), Some((3, "Анна Смирнова", Some(26))));
        // Taxi, faction, home, phone (server-core, 15 Dec 2026).
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\ntaxi=1\ntaxi_duty=1\ntaxi_state=riding\ntaxi_id=4\ntaxi_role=driver\ntaxi_other=Анна С\ntaxi_fare=170\n\
             faction=police\nfaction_title=Полиция\nrank=4\nrank_title=Лейтенант\non_duty=1\ncuffed=0\nhome_id=m2\nhome_name=Мотель = юг\nhome_left_s=3600\n\
             homes_days_max=14\nphone=1\n[rp_taxi_call]\nid=8\nname=Пётр\ndist_m=420\nage_s=12\n[rp_member]\nuid=5\nname=Ия\npassport=222222\nrank=2\non_duty=1\n\
             [rp_home]\nid=m2\nname=Мотель = юг\nprice_day=150\n[rp_contact]\npassport=333333\nname=Олег\nnote=брат = младший\n\
             [rp_sms]\nfrom=333333\nname=Олег\ntext=Привет = как ты?\nat=9\n[rp_dispatch]\nservice=police\nname=Ия\npassport=222222\ntext=Помогите\nat=10\n",
        )
        .rp
        .unwrap();
        assert_eq!(
            rp.taxi,
            RpTaxi { offered: true, duty: true, state: "riding".into(), id: "4".into(), role: "driver".into(), other: "Анна С".into(), fare: Some(170), message: String::new(), ..RpTaxi::default() }
        );
        assert_eq!(rp.taxi_calls, vec![RpTaxiCall { id: "8".into(), name: "Пётр".into(), dist_m: Some(420), age_s: Some(12), ..RpTaxiCall::default() }]);
        assert_eq!(
            rp.faction,
            RpFaction { id: "police".into(), title: "Полиция".into(), rank: 4, rank_title: "Лейтенант".into(), on_duty: true, cuffed: false }
        );
        assert_eq!(rp.members, vec![RpMember { uid: "5".into(), name: "Ия".into(), passport: "222222".into(), rank: 2, on_duty: true }]);
        assert_eq!(rp.home, RpHomeNow { id: "m2".into(), name: "Мотель = юг".into(), left_s: Some(3600), days_max: Some(14) });
        assert_eq!(rp.homes, vec![RpHome { id: "m2".into(), name: "Мотель = юг".into(), price_day: 150 }]);
        assert!(rp.phone);
        assert_eq!(rp.contacts, vec![RpContact { passport: "333333".into(), name: "Олег".into(), note: "брат = младший".into() }]);
        assert_eq!(rp.sms, vec![RpSms { from: "333333".into(), name: "Олег".into(), text: "Привет = как ты?".into(), at: 9 }]);
        assert_eq!(rp.dispatch[0].text, "Помогите");
        // Property, garage, places, the job's next step (15 Dec 2026).
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\nproperty=1\nproperty_tax_days_max=7\ngarage=1\njob=courier\njob_active=1\njob_step=hold\njob_key=E\njob_dist_m=3\n\
             job_hint=Зажмите E = в круге\n[rp_property]\nid=h1\nname=Дом = у моря\nkind=house\nprice=250000\ntax_day=500\narea=Вайс-Сити\ndist_m=900\nsold=0\n\
             [rp_owned]\nid=f2\nname=Квартира\nkind=flat\ntax_day=200\ntax_left_s=-60\ntax_due=200\nsell_price=60000\n\
             [rp_vehicle]\nid=7\nname=Седан\nplate=LA 123\nstate=impound\nfee=300\n[rp_place]\nid=p1\nkind=hospital\nname=Больница\ndist_m=1200\n\
             [rp_place]\nid=p2\nkind=pier\nkind_title=Причал\nname=Пирс\n[rp_key]\nkey=E\ntext=Действие = в круге\n",
        )
        .rp
        .unwrap();
        assert!(rp.property && rp.garage);
        assert_eq!(rp.property_tax_days_max, Some(7));
        assert_eq!((rp.job.step.as_str(), rp.job.key.as_str(), rp.job.dist_m, rp.job.hint.as_str()), ("hold", "E", Some(3), "Зажмите E = в круге"));
        assert_eq!(
            rp.properties,
            vec![RpProperty {
                id: "h1".into(),
                name: "Дом = у моря".into(),
                kind: "house".into(),
                price: 250_000,
                tax_day: Some(500),
                area: "Вайс-Сити".into(),
                dist_m: Some(900),
                sold: false
            }]
        );
        assert_eq!(
            rp.owned,
            vec![RpOwned {
                id: "f2".into(),
                name: "Квартира".into(),
                kind: "flat".into(),
                tax_day: Some(200),
                tax_left_s: Some(-60),
                tax_due: Some(200),
                sell_price: Some(60_000)
            }]
        );
        assert_eq!(
            rp.vehicles,
            vec![RpVehicle { id: "7".into(), name: "Седан".into(), plate: "LA 123".into(), state: "impound".into(), fee: Some(300), ..RpVehicle::default() }]
        );
        assert_eq!(rp.places.len(), 2);
        assert_eq!((rp.places[1].kind_title.as_str(), rp.places[1].dist_m), ("Причал", None));
        assert_eq!(rp.keys, vec![RpKey { key: "E".into(), text: "Действие = в круге".into() }]);
        // Elections, the test, applications, arrests (15 Dec 2026).
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\nelection=vote\nelection_left_s=600\nelection_fee=5000\nelection_me=voted\nelection_vote=c2\nmayor_name=Ия К\n\
             mayor=1\ntax=5\ntax_min=0\ntax_max=15\npolice_chief=Олег\nexam=car\nexam_title=Права\nexam_price=100\nexam_state=asking\nexam_q=2\nexam_total=10\n\
             exam_right=1\nexam_need=8\nexam_question=Красный = стоп?\napply_at=police\napply_title=Полиция\napplied=ems\narrest=held\narrest_by=Офицер\n\
             arrest_left_s=300\narrest_term_s=900\nbail=2000\nlawyer_state=coming\nlawyer_name=Адвокат\nsilent=1\nlawyer=1\n\
             [rp_candidate]\nid=c2\nname=Ия К\nprogram=Дороги = чище\nme=0\n[rp_exam_answer]\nid=a\ntext=Да = стоп\n\
             [rp_application]\nid=9\nname=Пётр\npassport=444444\ntext=Хочу служить\nat=5\n[rp_charge]\ncode=11\ntitle=Угон\nterm_s=600\nfine=500\n\
             [rp_lawyer_call]\nid=3\nname=Пётр\npassport=444444\ncharges=Угон\nterm_s=600\nbail=2000\ndist_m=80\nmine=1\n\
             [rp_suspect]\nuid=12\nname=Пётр\npassport=444444\nstars=3\nreason=Угон\ndist_m=4\nheld=1\n[rp_charge_kind]\ncode=11\ntitle=Угон\nterm_s=600\n",
        )
        .rp
        .unwrap();
        assert_eq!(
            rp.election,
            RpElection {
                stage: "vote".into(),
                left_s: Some(600),
                fee: Some(5000),
                me: "voted".into(),
                vote: "c2".into(),
                winner: String::new(),
                mayor_name: "Ия К".into(),
                mayor: true,
                tax: Some(5),
                tax_min: Some(0),
                tax_max: Some(15),
                police_chief: "Олег".into()
            }
        );
        assert_eq!(rp.candidates, vec![RpCandidate { id: "c2".into(), name: "Ия К".into(), program: "Дороги = чище".into(), votes: None, me: false }]);
        assert_eq!((rp.exam.kind.as_str(), rp.exam.state.as_str(), rp.exam.q, rp.exam.total, rp.exam.need), ("car", "asking", 2, 10, 8));
        assert_eq!((rp.exam.question.as_str(), rp.exam_answers[0].text.as_str()), ("Красный = стоп?", "Да = стоп"));
        assert_eq!((rp.apply_at.as_str(), rp.apply_title.as_str(), rp.applied.as_str()), ("police", "Полиция", "ems"));
        assert_eq!(rp.applications[0].text, "Хочу служить");
        assert_eq!(
            rp.arrest,
            RpArrest {
                state: "held".into(),
                by: "Офицер".into(),
                left_s: Some(300),
                term_s: Some(900),
                bail: Some(2000),
                lawyer_state: "coming".into(),
                lawyer_name: "Адвокат".into(),
                silent: true
            }
        );
        assert_eq!(rp.charges, vec![RpCharge { code: "11".into(), title: "Угон".into(), term_s: Some(600), fine: Some(500), ..Default::default() }]);
        assert!(rp.lawyer && rp.lawyer_calls[0].mine && rp.lawyer_calls[0].bail == Some(2000));
        assert_eq!((rp.suspects[0].stars, rp.suspects[0].held, rp.suspects[0].dist_m), (3, true, Some(4)));
        assert_eq!(rp.charge_kinds, vec![RpCharge { code: "11".into(), title: "Угон".into(), term_s: Some(600), ..Default::default() }]);
        // A place's menu, the garage's room, the dealer's cars, the convoy (world-sync, 15 Dec 2026).
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\nopen=car_shop\nopen_seq=4\ngarage_slots=3\ngarage_used=1\n[rp_vehicle]\nid=7\nmodel=sedan\nsell_price=9000\n\
             [rp_car]\nmodel=sedan\nname=Седан = люкс\ngroup=Седаны\nprice=18000\n[rp_suspect]\nuid=12\nescort=1\nseated=0\n",
        )
        .rp
        .unwrap();
        assert_eq!((rp.open.as_str(), rp.open_seq, rp.garage_slots, rp.garage_used), ("car_shop", 4, Some(3), Some(1)));
        assert_eq!((rp.vehicles[0].model.as_str(), rp.vehicles[0].sell_price), ("sedan", Some(9000)));
        assert_eq!(rp.cars, vec![RpCar { model: "sedan".into(), name: "Седан = люкс".into(), group: "Седаны".into(), price: 18_000 }]);
        assert!(rp.suspects[0].escort && !rp.suspects[0].seated);
        // Civil jobs: the shift's new keys, the experience, the orders, the mechanic (15 Dec 2026).
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\njob=bus\njob_active=1\njob_level=2\njob_xp=310\njob_next_xp=500\njob_bonus_pct=10\njob_rating=4.6\n\
             job_order=passengers\njob_order_title=Пассажиры\njob_fragile=1\njob_crashes=1\njob_urgent_left_s=95\njob_limit_kmh=60\n\
             job_carried=3\njob_batch=6\njob_pending=270\njob_route_title=№ 1 «Вайс-Сити»\njob_route_stop=2\njob_route_stops=9\njob_vehicle=bus2\njob_vehicle_name=Городской автобус\n\
             taxi_tariff_title=Комфорт\ntaxi_rate=1\n\
             [rp_taxi_call]\nid=31\nname=Пассажир у «Пирса»\ndist_m=420.0\ntariff_title=Бизнес\nnpc=1\nto=Мэрия\nfare=900\n\
             [rp_work]\njob=bus\ntitle=Водитель автобуса\nlevel=2\nxp=310\nnext_xp=500\nbonus_pct=10\norders=31\nrating=4.6\nrating_n=5\n\
             hour_max=9900\nlicence=car\nhas_licence=1\nvehicle=Bus\nnext_vehicle=Airbus\nnext_vehicle_level=3\n\
             kind=passengers|1|1|Пассажиры\nkind=express|3|0|Экспресс | ночной\n[rp_work]\njob=pilot\nlevel=1\nnext_xp=\nrating=\nhas_licence=0\n\
             [rp_job_order]\nkind=fragile\ntitle=Хрупкое\nlevel=2\nmult_pct=130\nxp=14\nfragile=1\nurgent=0\nlimit_kmh=\nrating=4.5\nopen=0\n\
             [rp_job_contract]\nid=c7\nbusiness=Склад = Лео\nfrom=depot_1\nfrom_name=Порт\nto=Ферма\nkind=fuel\ntitle=Топливо\nlevel=3\npay=2400\nleft_s=600\nopen=1\n\
             [rp_job_route]\nid=city\ntitle=№ 1\nlevel=1\nstops=9\nopen=1\n\
             [rp_mech_call]\nid=4\nkind=tow\ntitle=Эвакуация\nname=Анна\ndist_m=310.4\nage_s=20\nnpc=0\nfee=250\ntext=Заглохла = у моста\nvehicle=Седан\n\
             [rp_mech]\nstate=done\nid=4\nkind=repair\nrole=client\nclient=Иван\nmechanic=Олег\nfee=300\nrate=1\nmessage=Готово\n",
        )
        .rp
        .unwrap();
        let j = &rp.job;
        assert_eq!((j.level, j.xp, j.next_xp, j.bonus_pct, j.rating), (Some(2), Some(310), Some(500), Some(10), Some(4.6)));
        assert_eq!((j.order.as_str(), j.order_title.as_str(), j.fragile, j.crashes, j.urgent_left_s, j.limit_kmh), ("passengers", "Пассажиры", true, Some(1), Some(95), Some(60)));
        assert_eq!((j.carried, j.batch, j.pending), (Some(3), Some(6), Some(270)));
        assert_eq!((j.route_title.as_str(), j.route_stop, j.route_stops, j.vehicle.as_str()), ("№ 1 «Вайс-Сити»", Some(2), Some(9), "bus2"));
        assert_eq!(j.vehicle_name, "Городской автобус");
        assert_eq!((rp.taxi.tariff_title.as_str(), rp.taxi.rate), ("Комфорт", true));
        assert_eq!(
            rp.taxi_calls,
            vec![RpTaxiCall { id: "31".into(), name: "Пассажир у «Пирса»".into(), dist_m: Some(420), age_s: None, tariff_title: "Бизнес".into(), npc: true, to: "Мэрия".into(), fare: Some(900) }]
        );
        assert_eq!(rp.work.len(), 2);
        let w = &rp.work[0];
        assert_eq!((w.level, w.xp, w.next_xp, w.bonus_pct, w.orders, w.rating, w.rating_n, w.hour_max), (2, 310, Some(500), 10, 31, Some(4.6), 5, Some(9900)));
        assert_eq!((w.licence.as_str(), w.has_licence, w.vehicle.as_str(), w.next_vehicle.as_str(), w.next_vehicle_level), ("car", Some(true), "Bus", "Airbus", Some(3)));
        assert_eq!(
            w.kinds,
            vec![
                RpWorkKind { id: "passengers".into(), title: "Пассажиры".into(), level: 1, open: true },
                RpWorkKind { id: "express".into(), title: "Экспресс | ночной".into(), level: 3, open: false },
            ]
        );
        assert_eq!((rp.work[1].next_xp, rp.work[1].rating, rp.work[1].has_licence), (None, None, Some(false)), "the last level, no rating yet");
        assert_eq!(
            rp.job_orders,
            vec![RpJobOrder { kind: "fragile".into(), title: "Хрупкое".into(), level: 2, mult_pct: Some(130), xp: Some(14), fragile: true, urgent: false, limit_kmh: None, rating: Some(4.5), open: false }]
        );
        assert_eq!((rp.job_contracts[0].business.as_str(), rp.job_contracts[0].pay, rp.job_contracts[0].left_s, rp.job_contracts[0].open), ("Склад = Лео", Some(2400), Some(600), true));
        assert_eq!(rp.job_routes, vec![RpJobRoute { id: "city".into(), title: "№ 1".into(), level: 1, stops: Some(9), open: true }]);
        assert_eq!((rp.mech_calls[0].dist_m, rp.mech_calls[0].fee, rp.mech_calls[0].text.as_str(), rp.mech_calls[0].npc), (Some(310), Some(250), "Заглохла = у моста", false));
        let m = rp.mech.unwrap();
        assert_eq!((m.state.as_str(), m.role.as_str(), m.mechanic.as_str(), m.fee, m.rate), ("done", "client", "Олег", Some(300), true));
        // The police's tablet (15 Dec 2026): its keys and sections by name; the other keys as they were.
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\ntablet=1\npolice_lead=0\ncalls_open=2\nplate=LE00007\nperson_name=Пётр = Иванов\npolice_chief=Олег\nbail=5\n\
             [rp_call]\nid=3\ntext=Ограбление = банк\nmine=1\n[rp_suspect]\nuid=12\n[rp_call]\nid=4\n[rp_person_property]\nid=bert_house\n",
        )
        .rp
        .unwrap();
        let tb = &rp.tablet;
        assert!(tb.flag("tablet") && !tb.flag("police_lead") && tb.num("calls_open") == Some(2));
        assert_eq!((tb.key("plate"), tb.key("person_name"), tb.key("police_chief"), tb.key("bail")), ("LE00007", "Пётр = Иванов", "", ""));
        let calls: Vec<&[(String, String)]> = tb.section("rp_call").collect();
        assert_eq!(calls.len(), 2);
        assert!(rp.service.calls.is_empty(), "the police's [rp_call] are not the services' [rp_service_call]");
        assert_eq!(calls[0], [("id".to_owned(), "3".to_owned()), ("text".to_owned(), "Ограбление = банк".to_owned()), ("mine".to_owned(), "1".to_owned())]);
        assert_eq!((tb.section("rp_person_property").count(), rp.suspects.len(), rp.election.police_chief.as_str()), (1, 1, "Олег"));
        // Any other server: none.
        assert_eq!(parse_lobby("state=connected\n[account]\naccounts=required\n").rp, None);
        assert!(!Rp { need_char: true, passport: "1".into(), ..Rp::default() }.has_char());
    }

    /// The RP businesses' sections as the contract of 15 Dec 2026 writes them: one section an
    /// entry; a name keeps its `=`; an empty `stock` is the city's; `null` is no role and no need.
    #[test]
    fn an_rp_servers_businesses_inventory_and_supplies_are_read() {
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\nbusiness=1\nbiz_job=shop_3\nbiz_job_name=Магазин = у моря\nbiz_job_role=worker\nbiz_job_wage=300\nbiz_shift=1\n\
             biz_rob=bar_1\nbiz_rob_left_s=42\ninventory_max=20\nsupply_mine=17\n\
             [rp_biz]\nid=shop_3\nname=Магазин = у моря\nbtype=shop\ntype_title=Магазин 24/7\narea=Пляж\nprice=180000\ntax_day=540\nowned=1\nowner=Ия К\nopen=1\nmine=worker\ndist_m=120\n\
             [rp_biz]\nid=bar_1\nname=Бар\nbtype=bar\nprice=250000\nowned=0\nowner=\nopen=1\nmine=null\n\
             [rp_biz_card]\nid=shop_3\nname=Магазин = у моря\nbtype=shop\ntype_title=Магазин 24/7\nowner=Ия К\nowned=1\nopen=1\nstaffed=1\nprice=180000\nmine=worker\nrob_ready_s=600\n\
             [rp_biz_good]\ngood=water\ntitle=Вода = 0,5 л\nprice=12\nbase=10\nstock=40\ncity=0\neffect=item\nneeds=\n\
             [rp_biz_good]\ngood=nitro1\ntitle=Нитро 1\nprice=12000\nbase=8000\nstock=\ncity=1\neffect=nitro\nneeds=vehicle\n\
             [rp_biz_manage]\nid=shop_3\nname=Магазин = у моря\nbtype=shop\nrole=owner\nopen=1\nprice=180000\nsell_price=108000\ntill=2400\naccount=15000\nloan=5000\nloan_max=54000\n\
             tax_day=540\ntax_due=0\ntax_left_s=7200\nsecurity=1\nstorage=0\ncap=100\nstaffed=0\nwage_manager=450\nwage_worker=300\n\
             day_sales=12\nday_revenue=900\nday_spent=400\nweek_sales=80\nweek_revenue=6100\nweek_spent=2500\n\
             [rp_biz_upgrade]\nwhat=security\ntitle=Охрана\nlevel=1\nmax=2\ncost=40000\n\
             [rp_biz_stock]\ngood=water\ntitle=Вода = 0,5 л\ncost=5\nbase=10\nmin=7\nmax=15\nprice=12\nstock=40\nincoming=50\n\
             [rp_biz_staff]\npassport=222222\nname=Олег = брат\nrole=manager\nwage=450\non_shift=1\nonline=1\n\
             [rp_biz_order]\nid=17\nstate=taken\ntext=Вода ×50, Обед ×20\ncost=450\nfee=310\nage_s=95\nby=Пётр\n\
             [rp_biz_log]\nat=1797000000\nkind=sale\nwho=Анна\ntext=Вода ×2 = продажа\namount=24\n\
             [rp_item]\nitem=water\ntitle=Вода = 0,5 л\nn=3\neffect=heal\namount=10\n\
             [rp_supply]\nid=17\nbiz=shop_3\nname=Магазин = у моря\nbtype=shop\nunits=70\nfee=310\ndist_m=2400\nage_s=95\n",
        )
        .rp
        .unwrap();
        assert!(rp.business);
        assert_eq!(rp.biz_job, RpBizJob { id: "shop_3".into(), name: "Магазин = у моря".into(), role: "worker".into(), wage: Some(300), shift: true });
        assert_eq!((rp.biz_rob.as_str(), rp.biz_rob_left_s, rp.inventory_max, rp.supply_mine.as_str()), ("bar_1", Some(42), Some(20), "17"));
        assert_eq!(
            rp.biz[0],
            RpBiz {
                id: "shop_3".into(),
                name: "Магазин = у моря".into(),
                btype: "shop".into(),
                type_title: "Магазин 24/7".into(),
                area: "Пляж".into(),
                price: 180_000,
                tax_day: Some(540),
                owned: true,
                owner: "Ия К".into(),
                open: true,
                mine: "worker".into(),
                dist_m: Some(120),
            }
        );
        assert_eq!((rp.biz.len(), rp.biz[1].owned, rp.biz[1].mine.as_str(), rp.biz[1].dist_m), (2, false, "", None), "the city's: no owner, `null` is no role");
        let card = rp.biz_card.as_ref().unwrap();
        assert_eq!((card.id.as_str(), card.owned, card.staffed, card.price, card.mine.as_str(), card.rob_ready_s), ("shop_3", true, true, Some(180_000), "worker", Some(600)));
        assert_eq!(
            rp.biz_goods,
            vec![
                RpBizGood { good: "water".into(), title: "Вода = 0,5 л".into(), price: 12, base: Some(10), stock: Some(40), city: false, effect: "item".into(), needs: String::new() },
                RpBizGood { good: "nitro1".into(), title: "Нитро 1".into(), price: 12_000, base: Some(8000), stock: None, city: true, effect: "nitro".into(), needs: "vehicle".into() },
            ]
        );
        let g = rp.biz_manage.as_ref().unwrap();
        assert_eq!((g.id.as_str(), g.role.as_str(), g.open, g.staffed), ("shop_3", "owner", true, false));
        assert_eq!((g.price, g.sell_price, g.till, g.account, g.loan, g.loan_max), (Some(180_000), Some(108_000), Some(2400), Some(15_000), Some(5000), Some(54_000)));
        assert_eq!((g.tax_day, g.tax_due, g.tax_left_s, g.security, g.storage, g.cap), (Some(540), Some(0), Some(7200), Some(1), Some(0), Some(100)));
        assert_eq!((g.wage_manager, g.wage_worker), (Some(450), Some(300)));
        assert_eq!(g.day, RpBizStats { sales: Some(12), revenue: Some(900), spent: Some(400) });
        assert_eq!(g.week, RpBizStats { sales: Some(80), revenue: Some(6100), spent: Some(2500) });
        assert_eq!(rp.biz_upgrades, vec![RpBizUpgrade { what: "security".into(), title: "Охрана".into(), level: 1, max: 2, cost: Some(40_000) }]);
        assert_eq!(
            rp.biz_stock,
            vec![RpBizStock { good: "water".into(), title: "Вода = 0,5 л".into(), cost: Some(5), base: Some(10), min: Some(7), max: Some(15), price: 12, stock: 40, incoming: 50 }]
        );
        assert_eq!(rp.biz_staff, vec![RpBizStaff { passport: "222222".into(), name: "Олег = брат".into(), role: "manager".into(), wage: Some(450), on_shift: true, online: true }]);
        assert_eq!(
            rp.biz_orders,
            vec![RpBizOrder { id: "17".into(), state: "taken".into(), text: "Вода ×50, Обед ×20".into(), cost: Some(450), fee: Some(310), age_s: Some(95), by: "Пётр".into() }]
        );
        assert_eq!(rp.biz_log, vec![RpBizLog { at: 1_797_000_000, kind: "sale".into(), who: "Анна".into(), text: "Вода ×2 = продажа".into(), amount: Some(24) }]);
        assert_eq!(rp.items, vec![RpItem { item: "water".into(), title: "Вода = 0,5 л".into(), n: 3, effect: "heal".into(), amount: Some(10) }]);
        assert_eq!(
            rp.supply,
            vec![RpSupply { id: "17".into(), biz: "shop_3".into(), name: "Магазин = у моря".into(), btype: "shop".into(), units: Some(70), fee: Some(310), dist_m: Some(2400), age_s: Some(95) }]
        );
        // A server without businesses: none of it, and another section's keys of the same names
        // (a property's `price`, a vehicle's `id`) are not a business's.
        let none = parse_lobby("state=connected\n[rp]\npassport=1\nproperty=1\n[rp_property]\nid=h1\nprice=5\n[rp_vehicle]\nid=7\n").rp.unwrap();
        assert!(!none.business && none.biz.is_empty() && none.biz_card.is_none() && none.biz_manage.is_none());
        assert!(none.biz_goods.is_empty() && none.items.is_empty() && none.supply.is_empty() && none.biz_job == RpBizJob::default());
        assert_eq!((none.biz_rob.as_str(), none.supply_mine.as_str(), none.inventory_max), ("", "", None));
    }

    /// The criminal world's parts (15 Dec 2026) as the online mod writes them: keys of `[rp]`
    /// between the others, a boolean as `1`, a section a row, `dist_m` where the row has a place.
    #[test]
    fn the_criminal_world_s_keys_and_sections_are_read_by_name() {
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\ncrime=1\ncrime_stars=3\ncrime_wanted_reason=Ограбление = магазин\ndirty=2500\nmask=1\n\
             gang=Vagos\ngang_lead=0\ngarage_slots=2\nbail=5\nopen=crime\nopen_seq=4\nwar=0\ndirty=900\ngang_invite=\n\
             [rp_turf]\nid=grove\nname=Гроув = стрит\nmine=1\ndist_m=120\n[rp_suspect]\nuid=12\n[rp_turf]\nid=docks\n[rp_gang_log]\nat=1797350400\n",
        )
        .rp
        .unwrap();
        let c = &rp.crime;
        assert!(c.flag("crime") && c.flag("mask") && !c.flag("gang_lead") && !c.flag("war"));
        assert_eq!((c.num("crime_stars"), c.key("crime_wanted_reason"), c.key("gang")), (Some(3), "Ограбление = магазин", "Vagos"));
        // The later part's value is the one read; a key sent empty is there, one not sent is not.
        assert_eq!((c.num("dirty"), c.has("gang_invite"), c.has("gang_price"), c.key("gang_price")), (Some(900), true, false, ""));
        let turfs: Vec<&[(String, String)]> = c.section("rp_turf").collect();
        assert_eq!(turfs.len(), 2);
        let pair = |k: &str, v: &str| (k.to_owned(), v.to_owned());
        assert_eq!(turfs[0], [pair("id", "grove"), pair("name", "Гроув = стрит"), pair("mine", "1"), pair("dist_m", "120")]);
        assert_eq!(c.section("rp_gang_log").count(), 1);
        // The other keys and sections as they were.
        assert_eq!((rp.garage_slots, rp.arrest.bail, rp.open.as_str(), rp.open_seq, rp.suspects.len()), (Some(2), Some(5), "crime", 4, 1));
        assert!(!c.has("bail") && !c.has("garage_slots") && !c.has("open"));
        assert_eq!(parse_lobby("state=connected\n[rp]\npassport=1\n").rp.unwrap().crime, RpCrime::default());
    }

    #[test]
    fn a_linkoarts_servers_account_is_read_after_the_players() {
        let text = "state=connected\nrole=client\ncode=ONLINE\nplayers=2\nme=Linko\n[player]\nname=Ann\nstate=playing\n\
            [account]\nserver=LinkoArts\nmotd=Привет\naccounts=required\nwelcome=1\nsigned_in=Linko\naccount_role=player\n\
            money=300\nmoney_game=200\nmur_tokens=120\nneed_login=0\nauth_error=\nauth_message=\ncharacter=1\nedit=paid\nedit_price=50\n\
            shop_answer=7:buy:ok\nkicked=\n[rule]\ntext=Без читов\n[rule]\ntext=\n[shop]\nid=character_edit\ntitle=Смена внешности\nprice=50\n";
        let lobby = parse_lobby(text);
        assert_eq!(lobby.members.len(), 1, "the account's keys are not a player's");
        assert_eq!(lobby.members[0].state, "playing");
        let a = lobby.account.clone().expect("an account");
        assert_eq!((a.server.as_str(), a.welcome, a.signed_in.as_str()), ("LinkoArts", true, "Linko"));
        assert_eq!((a.money, a.mur_tokens, a.edit_price), (Some(300), Some(120), Some(50)));
        assert_eq!(a.money_game, Some(200), "what the game holds of it");
        assert_eq!(parse_lobby("state=connected\n[account]\nmoney=300\nmoney_game=\n").account.unwrap().money_game, None, "the game not following yet");
        assert_eq!(a.edit, "paid");
        assert!(a.character);
        assert_eq!(a.rules, vec!["Без читов".to_owned()]);
        assert_eq!(a.shop, vec![ShopItem { id: "character_edit".into(), title: "Смена внешности".into(), price: 50 }]);
        assert_eq!(a.shop_answer, "7:buy:ok");
        assert_eq!((a.looks.clone(), a.looks_most), (Vec::new(), None), "a server that keeps no list of looks");
        let looks = parse_lobby(
            "state=connected\n[account]\nlooks_most=5\nlook_answer=9:ok\n[look]\nid=3\nname=Character 1\nlead=lucia\nworn=1\n[look]\nid=4\nname=Ночь\nlead=jason\n",
        )
        .account
        .unwrap();
        assert_eq!((looks.looks_most, looks.look_answer.as_str()), (Some(5), "9:ok"));
        assert_eq!(
            looks.looks,
            vec![
                Look { id: "3".into(), name: "Character 1".into(), lead: "lucia".into(), worn: true },
                Look { id: "4".into(), name: "Ночь".into(), lead: "jason".into(), worn: false },
            ]
        );
        assert_eq!(lobby.in_world, None, "a mod that does not say");
        // An old multiplayer, or a server that greets nobody: no account.
        let old = parse_lobby("state=connected\ncode=ABC123\n");
        assert_eq!(old.account, None);
        // Stage 2: the player in the world, the locks, the admin mode, the map's mark, the grant.
        let two = parse_lobby(
            "state=connected\nin_world=1\n[account]\naccount_role=admin\nlocks=god, teleport\nadmin_mode=1\nwaypoint=1\n\
             grant=g7\ngrant_item=spawn_car\ngrant_arg=banshee\ngrant_state=failed\ngrant_reason=no_room\n",
        );
        assert_eq!(two.in_world, Some(true));
        let a = two.account.unwrap();
        assert!(a.admin() && a.admin_mode && a.waypoint);
        assert_eq!(a.locks, ["god", "teleport"]);
        assert_eq!((a.grant.as_str(), a.grant_item.as_str(), a.grant_arg.as_str()), ("g7", "spawn_car", "banshee"));
        assert_eq!((a.grant_state.as_str(), a.grant_reason.as_str()), ("failed", "no_room"));
        // The chat and the notices (world-sync's sections, after the account).
        let chat = parse_lobby(
            "state=connected\n[account]\nserver=S\n[chat]\nseq=12\nmuted_until=\nerror=rate_limited:Слишком часто: подождите:11\n\
             error_code=rate_limited\nerror_text=Слишком часто: подождите\nretry_ms=1500\n\
             [chat_line]\nn=11\nat=1797000000\nch=near\nname=Оля\nadmin=0\nmine=0\ntext=a=b ;)\n\
             [chat_line]\nn=12\nat=1797000001\nch=all\nname=Linko\nadmin=1\nmine=1\ntext=привет\n\
             [notice]\nn=4\nkind=ok\ntitle=Оля зашла на сервер\ntext=Сейчас онлайн: 18\n",
        );
        let c = chat.chat.unwrap();
        assert_eq!((c.seq, c.retry_ms, c.error_code.as_str()), (12, Some(1500), "rate_limited"));
        assert_eq!(c.lines.len(), 2);
        assert_eq!((c.lines[0].ch.as_str(), c.lines[0].text.as_str()), ("near", "a=b ;)"));
        assert!(c.lines[1].admin && c.lines[1].mine);
        assert_eq!(chat.notices[0].title, "Оля зашла на сервер");
        assert_eq!(chat.account.unwrap().server, "S", "the account read before them");
        // An admin's panel.
        let admin = parse_lobby(
            "state=connected\n[account]\naccount_role=admin\n[admin]\nplayers_at=1797000000\nreports_open=2\nanswer=7:kick:ok\nanswer_text=Выгнан\n\
             [admin_player]\nuid=u1\nname=Оля\naccount=17\nadmin=0\nping_ms=42\nlobby=ABC123\nmuted=1\nmuted_until=\nplaytime_s=3600\n\
             [admin_player]\nuid=u2\nname=Гость\naccount=\nping_ms=\n\
             [admin_report]\nid=5\nat=1797000000\nfrom=Миша\nabout=Оля\nabout_uid=u1\ntext=оскорбляет | в чате\nresolved=0\n\
             chat=1796999990|all|ты кто=такой\nchat=1796999995|near|уходи\n",
        );
        let a = admin.admin.unwrap();
        assert_eq!((a.players_at, a.reports_open, a.answer.as_str()), (Some(1797000000), 2, "7:kick:ok"));
        assert_eq!(a.players.len(), 2);
        assert_eq!((a.players[0].account, a.players[0].ping_ms, a.players[0].muted, a.players[0].muted_until), (Some(17), Some(42), true, None));
        assert_eq!((a.players[1].account, a.players[1].ping_ms), (None, None), "a guest, no ping yet");
        assert_eq!(a.reports[0].text, "оскорбляет | в чате");
        assert_eq!(a.reports[0].chat, [(1796999990, "all".to_owned(), "ты кто=такой".to_owned()), (1796999995, "near".to_owned(), "уходи".to_owned())]);
        // No MurCHAT: no balance.
        let none = parse_lobby("[account]\nserver=Home\nmur_tokens=\nwelcome=0\n");
        assert_eq!(none.account.unwrap().mur_tokens, None);
    }

    #[test]
    fn the_servers_list_of_things_for_sale_is_read() {
        let p = parse_perks(
            "; header\n[car]          ; cars\nbanshee = Banshee | Спортивные\n; comet = Comet | Спортивные\nbad id = X | Y\n\
             [air]\nbuzzard = Buzzard | Вертолёты\n[place]\nairport = Аэропорт | 1.0, 2.0, 0.0, 90\nbeach = Пляж | 1, 2, 3, 0 | Пляжи\n[other]\nx = y\n",
        );
        assert_eq!(p.car, [Perk { id: "banshee".into(), title: "Banshee".into(), category: "Спортивные".into() }]);
        assert_eq!(p.air.len(), 1);
        assert_eq!(p.place[0], Perk { id: "airport".into(), title: "Аэропорт".into(), category: String::new() }, "the place's second part is where it is");
        assert_eq!(p.place[1].category, "Пляжи");
    }

    #[test]
    fn modmees_key_names_become_virtual_keys() {
        assert_eq!(key_vk("HOME"), Some(0x24));
        assert_eq!(key_vk("home"), Some(0x24));
        assert_eq!(key_vk("F5"), Some(0x74));
        assert_eq!(key_vk("Insert"), Some(0x2D));
        assert_eq!(key_vk("0x24"), Some(0x24));
        assert_eq!(key_vk("K"), Some(0x4B));
        assert_eq!(key_vk("nonsense"), None);
    }

    #[test]
    fn the_launchers_friends_file_is_read() {
        let (friends, lobby) = parse_friends(
            "# LinkoArts Launcher\r\nme = Linko\r\nlobby = code:ABC123\r\n[friend]\r\nid = 7\r\nname = Кира\r\nstatus = online\r\nplaying = 1\r\ninvite = sent\r\n[friend]\r\nname = no id\r\n",
        );
        assert_eq!(lobby, "code:ABC123");
        assert_eq!(friends.len(), 1);
        assert_eq!(friends[0].name, "Кира");
        assert!(friends[0].playing);
        assert_eq!(friends[0].invite, "sent");
        assert!(!friends[0].open());
        // Someone from a shared server, playing with an open lobby, asked to let us in.
        let (friends, _) = parse_friends(
            "[friend]\r\nid = 9\r\nname = Bob\r\nstatus = online\r\nplaying = 0\r\njoinable = 1\r\nvia = Cats\r\ninvite = \r\njoin = failed:not_joinable\r\n",
        );
        assert!(friends[0].open());
        assert_eq!(friends[0].via, "Cats");
        assert_eq!(friends[0].join, "failed:not_joinable");
        assert!(!join_state(&friends[0]).is_empty());
        assert_eq!(friend_state(&friends[0]), join_state(&friends[0]));
    }

    #[test]
    fn a_setting_is_changed_in_its_line_or_added() {
        let text = "# Kerosene Multi\r\nenabled=0\r\nname = Ann\r\n";
        assert_eq!(ini_get(text, "name").as_deref(), Some("Ann"));
        let changed = ini_set(text, "enabled", "1");
        assert_eq!(changed, "# Kerosene Multi\r\nenabled=1\r\nname = Ann\r\n");
        let added = ini_set("a=1\n", "hud_key", "f3");
        assert_eq!(added, "a=1\nhud_key=f3\n");
    }

    /// The city's life (server-core rp-city-life, 15 Dec 2026): its keys of `[rp]` and its
    /// sections, whatever else is around them.
    #[test]
    fn the_city_lifes_keys_and_sections_are_kept_as_written() {
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\nbank=4500\nbank_app=1\nbank_score=510\nbank_grade=C\nloan=3\nloan_left=7840\nnews_seq=12\nevent=1\nnav=40\n\
             [rp_news]\nid=news12\nkind=ad\ntext=Продам = седан\npassport=222222\n[rp_nav]\nid=bank_downtown\nkind=bank\nname=Банк\ndist_m=120\n\
             [rp_member]\nuid=5\nname=Ия\n[rp_loan_pay]\nn=1\namount=1120\npaid=0\nlate=1\n",
        )
        .rp
        .unwrap();
        assert_eq!(rp.bank, Some(4500));
        let c = &rp.city;
        assert_eq!((c.flag("bank_app"), c.num("bank_score"), c.get("bank_grade"), c.num("loan_left")), (true, Some(510), "C", Some(7840)));
        assert_eq!((c.num("news_seq"), c.num("event"), c.num("nav")), (Some(12), Some(1), Some(40)));
        let news: Vec<_> = c.rows("rp_news").collect();
        assert_eq!((news.len(), news[0].get("text"), news[0].get("passport")), (1, "Продам = седан", "222222"));
        assert_eq!(c.rows("rp_nav").next().unwrap().num("dist_m"), Some(120));
        assert!(c.rows("rp_loan_pay").next().unwrap().flag("late"));
        assert_eq!(rp.members.len(), 1);
    }

    #[test]
    fn complaints_keys_and_sections_are_kept_as_they_come() {
        let l = parse_lobby(
            "state=connected\n[rp]\npassport=123456\ncomplaint_days=3\npreview_name=Иван = Петров\nanswer=1:x:ok\n\
             [rp_complaint]\nid=7\ntext=Надел наручники = без причины\ncan=take,decide\n[rp_complaint_event]\ncomplaint=7\ntitle=надел наручники\n\
             [rp_complaint]\nid=8\n[rp_car]\nmodel=x\n",
        );
        let rp = l.rp.unwrap();
        assert_eq!(rp.complaint_keys, vec![("complaint_days".into(), "3".into()), ("preview_name".into(), "Иван = Петров".into())]);
        let names: Vec<&str> = rp.complaint_sections.iter().map(|s| s.0.as_str()).collect();
        assert_eq!(names, vec!["rp_complaint", "rp_complaint_event", "rp_complaint"]);
        assert_eq!(rp.complaint_sections[0].1[1], ("text".to_owned(), "Надел наручники = без причины".to_owned()));
        assert_eq!(rp.complaint_sections[2].1, vec![("id".to_owned(), "8".to_owned())]);
        assert_eq!(rp.cars.len(), 1);
        assert_eq!(rp.answer, "1:x:ok");
    }

    /// The services' part of status.ini (the fire service, the police's units, the rangers).
    #[test]
    fn the_services_unit_calls_fleet_and_the_fire_near() {
        let rp = parse_lobby(
            "state=connected\n[rp]\npassport=1\nfaction=fire\non_duty=1\nunit=rescue\nunit_title=Спасатели = вода\nfires=1\nfire_id=fire_3\nfire_name=АЗС Xero, Салтон\n\
             fire_hp=60\nfire_dist_m=42\n[rp_unit]\nid=engine\ntitle=Расчёт\nopen=1\non=0\n[rp_unit]\nid=rescue\ntitle=Спасатели\nopen=1\non=1\n\
             [rp_service_call]\nid=c12\nkind=crash\ntitle=ДТП\ntext=Две машины = в лоб\nname=Анна Смирнова\nage_min=2\ntaken=1\nmine=0\nby=Иван Петров\ndist_m=350\n\
             [rp_fleet]\nkind=engine\ntitle=Пожарная машина\nmodel=firetruk2\nopen=1\n[rp_fleet]\nkind=fire_boat\ntitle=Катер\nmodel=dinghy\nopen=0\n",
        )
        .rp
        .expect("an RP server");
        let sv = &rp.service;
        assert_eq!((sv.unit.as_str(), sv.unit_title.as_str()), ("rescue", "Спасатели = вода"));
        assert_eq!((sv.fire_id.as_str(), sv.fire_name.as_str(), sv.fire_hp, sv.fire_dist_m), ("fire_3", "АЗС Xero, Салтон", Some(60), Some(42)));
        assert_eq!(sv.units, vec![RpUnit { id: "engine".into(), title: "Расчёт".into(), open: true, on: false }, RpUnit { id: "rescue".into(), title: "Спасатели".into(), open: true, on: true }]);
        assert_eq!(
            sv.calls,
            vec![RpCall {
                id: "c12".into(),
                kind: "crash".into(),
                title: "ДТП".into(),
                text: "Две машины = в лоб".into(),
                name: "Анна Смирнова".into(),
                dist_m: Some(350),
                age_min: Some(2),
                taken: true,
                mine: false,
                by: "Иван Петров".into()
            }]
        );
        assert_eq!(sv.fleet.len(), 2);
        assert_eq!(rp.tablet.section("rp_call").count(), 0, "the services' calls are not the tablet's");
        assert_eq!((sv.fleet[1].kind.as_str(), sv.fleet[1].model.as_str(), sv.fleet[1].open), ("fire_boat", "dinghy", false));
        // A server without the services: nothing of them.
        let rp = parse_lobby("state=connected\n[rp]\npassport=1\n").rp.expect("an RP server");
        assert_eq!(rp.service, RpDuty::default());
    }

    #[test]
    fn the_states_keys_and_sections_are_kept_as_they_come() {
        let l = parse_lobby(
            "state=connected\n[rp]\npassport=123456\ncity=1\ncity_budget=50000\ntax=20\ntax_min=10\ntax_max=40\ntax_income=5\ntax_income_max=15\n\
             tax_property=20\nsalary_pct=100\nbenefit=500\nbenefit_why=\noffice=judge\noffice_title=Судья = города\nbail=700\nbail_min=500\n\
             bail_max=50000\nlawyer=1\njudge=1\ncourt=1\ncourt_role=judge\ncase_id=7\ncase_text=Иск = о долге\ndocs=1\ndoc_here=0\ngun=pending\n\
             biz_fee=2500\nbusiness=1\nbudget=1\nbudget_in_day=300\nanswer=1:x:ok\n\
             [rp_law]\ncode=theft\nkind=crime\ntitle=Кража\n[rp_charge_kind]\nid=theft\ntitle=Кража\n[rp_court_case]\nid=7\nstate=filed\n\
             [rp_case_line]\nwho=Иван\ntext=Слово = в протокол\n[rp_charge]\nid=theft\n[rp_business]\nid=1\n[rp_business_reg]\nid=3\nname=Кафе\n\
             [rp_car]\nmodel=x\n[rp_law]\ncode=murder\n",
        );
        let rp = l.rp.unwrap();
        let key = |k: &str| rp.gov_keys.iter().find(|(n, _)| n == k).map(|(_, v)| v.as_str());
        assert_eq!((key("city"), key("city_budget"), key("tax_income"), key("tax_income_max"), key("tax_property")), (Some("1"), Some("50000"), Some("5"), Some("15"), Some("20")));
        assert_eq!((key("office_title"), key("case_text"), key("benefit_why")), (Some("Судья = города"), Some("Иск = о долге"), Some("")));
        assert_eq!((key("bail_min"), key("bail_max"), key("court_role"), key("gun"), key("biz_fee"), key("budget_in_day")), (Some("500"), Some("50000"), Some("judge"), Some("pending"), Some("2500"), Some("300")));
        // The mayor's tax, the arrest's bail and the lawyer's flag stay the other pages'.
        assert_eq!((key("tax"), key("tax_min"), key("tax_max"), key("bail"), key("lawyer"), key("business"), key("passport")), (None, None, None, None, None, None, None));
        assert_eq!((rp.election.tax, rp.election.tax_min, rp.election.tax_max, rp.arrest.bail, rp.lawyer), (Some(20), Some(10), Some(40), Some(700), true));
        let names: Vec<&str> = rp.gov_sections.iter().map(|s| s.0.as_str()).collect();
        assert_eq!(names, vec!["rp_law", "rp_court_case", "rp_case_line", "rp_business_reg", "rp_law"]);
        assert_eq!(rp.gov_sections[0].1, vec![("code".to_owned(), "theft".to_owned()), ("kind".to_owned(), "crime".to_owned()), ("title".to_owned(), "Кража".to_owned())]);
        assert_eq!(rp.gov_sections[2].1[1], ("text".to_owned(), "Слово = в протокол".to_owned()));
        assert_eq!(rp.gov_sections[4].1, vec![("code".to_owned(), "murder".to_owned())]);
        // The other pages' sections are theirs still.
        assert_eq!((rp.charge_kinds.len(), rp.charges.len(), rp.cars.len()), (1, 1, 1));
        assert_eq!(rp.charge_kinds[0].title, "Кража");
        assert_eq!(rp.answer, "1:x:ok");
    }
}
