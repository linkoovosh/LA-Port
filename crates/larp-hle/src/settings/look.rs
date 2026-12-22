//! The settings menu's new look, as Darner's F1 menu lays it out, in a
//! window in the middle of the output (the game seen around it, as VODKA's
//! F10 window) in the brand's colours: a dark ground with chains, the logo's
//! yellow for the title, the tab shown and the row picked. The tabs run
//! along the top, the rows of the tab on the left and what the row picked
//! does on the right. The rows, their values and what changing them does
//! are the menu's (`super::menu`); this file says which tab and section a
//! row is in and how it all looks.
//!
//! Painted on the processor with GDI (Bahnschrift and Verdana) into a
//! picture the size of the output only when something changes, and blended
//! over the game by each pixel's alpha (`larp_gpu::overlay`): the window's
//! ground 20% see-through, the text and the controls solid, nothing outside
//! the window. The layout is that of a 1920 x 1080 reference, scaled to the
//! window ([`WINDOW`] of the output) in the middle. M switches to the
//! classic panel; if the picture cannot be painted the classic panel is
//! shown instead.

use std::collections::HashMap;
use std::ffi::c_void;
use std::sync::{Arc, Mutex};

use larp_game::settings::{Page, When};

use crate::modules::gameinput::mouse;

use super::State;
use super::menu::{self, BACK, CONFIRM, DOWN, LEFT, NEXT_PAGE, PREV_PAGE, RESET, RESET_ALL, RIGHT, UP};

/// LinkoArts: the player menu of a LinkoArts server, on Home.
pub(super) mod player;

/// LinkoArts: a LinkoArts server's welcome window, and the window that keeps a new look.
pub(super) mod greet;

/// LinkoArts: a LinkoArts server's notices, token balance and chat over the game.
pub(super) mod hud;

/// LinkoArts: the window that asks to raise NVIDIA's shader heap.
pub(super) mod heap;

/// LinkoArts Online's line icons.
mod icons;

/// LinkoArts RP's own look: the banner's orange and black, its stencil icons, two styles.
pub(super) mod brand;

/// LinkoArts: an RP server's windows (the new character, knocked out, cash offered) and its jail band.
pub(super) mod rp;

/// LinkoArts: the screens the MP platform's scripts describe.
pub(super) mod platform;

/// Where the cursor is in the new look.
#[derive(Default)]
pub(super) struct Place {
    tab: usize,
    /// Per tab: the row picked (an index into the tab's rows).
    row: Vec<usize>,
    /// Per tab, the list's vertical offset in the 1920 × 1080 reference layout.
    scroll: Vec<f32>,
    /// Asking whether to reset the tab's options to their defaults.
    ask_reset: bool,
    /// Choosing a value of the row from its list (Enter opened it): the
    /// value the cursor is on.
    pub(super) choosing: Option<usize>,
    /// The last input came from a pad: its buttons are shown at the foot.
    pub(super) pad: bool,
    /// LinkoArts: a lobby code being typed (F10 → Linkomods → Join by code).
    pub(super) typing: Option<String>,
    /// LinkoArts: what is being looked for (`/` or Ctrl+F opened it): the tabs are then one, of
    /// the rows whose names have it ([`search_tab`]).
    pub(super) search: Option<String>,
    /// The tab shown before the search, and each tab's row and scroll then, to go back to.
    pub(super) search_from: usize,
    search_kept: (Vec<usize>, Vec<f32>),
    /// LinkoArts: whose open lobby "Join a friend" points at, among those open now.
    pub(super) join_pick: usize,
    /// LinkoArts: "New lobby": private (0) or public (1).
    pub(super) new_pick: usize,
    /// LinkoArts: the LinkoArts server's welcome page (`super::welcome`).
    pub(super) welcome: super::welcome::Page,
    /// LinkoArts: the player menu on Home ([`player`]).
    pub(super) player: player::Menu,
    /// LinkoArts: the welcome window ([`greet`]).
    pub(super) greet: greet::Greet,
    /// LinkoArts: the notices, the balance and the chat ([`hud`]).
    pub(super) hud: hud::Hud,
    /// LinkoArts: the shader heap's window ([`heap`]).
    pub(super) heap: heap::Heap,
    /// LinkoArts: an RP server's windows ([`rp`]).
    pub(super) rp: rp::Win,
    /// LinkoArts: the MP platform's screens ([`platform`]).
    pub(super) platform: platform::Ui,
}

/// A row of a tab: an option (an index into the state's) or the menu's style.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub(super) enum Item {
    Opt(usize),
    Style,
    Console,
    See,
    /// The size of the new look's text.
    Text,
    /// NVIDIA's shader heap.
    Heap,
    /// One of `super::extra::STARTS`.
    Start(usize),
    /// Writes every F10 setting to a shareable `.ini` (`super::share`).
    Export,
    /// Reads such a file, chosen in a dialog, and applies it.
    Import,
    /// The recommended settings for this PC, reviewed before anything changes
    /// (`super::recommend`).
    Recommend,
    /// Starts the game again (two presses).
    Restart,
    /// Keyboard driving.
    KeyboardDriving,
    /// LinkoArts: a mod LinkoArts Launcher switched on (`menu::linkomods`): its keys
    /// (`usize::MAX`: none is on).
    Mod(usize),
    /// One of that mod's settings, kept in the mod's own file: mod, setting.
    ModSetting(usize, usize),
    /// A MurCHAT friend of LinkoArts Launcher's, to invite to the game.
    Friend(usize),
    /// The party: the lobby (its code and the connection), a player of it, inviting every friend
    /// online, and a mod F10 can ask the launcher to get and switch on (`menu::linkomods`).
    Lobby,
    /// Invite through MurCHAT: MurCHAT shows its own picker over the game.
    InvitePick,
    /// Join a private lobby by its code, typed here.
    JoinCode,
    /// Ask a friend (or someone from a shared MurCHAT server) playing now to let us in.
    JoinFriend,
    /// A new lobby of our own, private or public (the multiplayer's `command.ini`).
    NewLobby,
    /// Leave the lobby we are in.
    LeaveLobby,
    /// The public lobby list: asks the multiplayer for it again.
    PublicRefresh,
    /// A public lobby of that list, to join.
    Public(usize),
    /// LinkoArts: a LinkoArts server of the player's list (`menu::linkomods::servers`).
    Server(usize),
    Member(usize),
    InviteAll,
    Offer(usize),
    /// The key layout: its profile, a control's key (an index into `mouse::CONTROLS`), and
    /// back to the profile's keys.
    KeyProfile,
    KeyBind(usize),
    KeyReset,
    /// LinkoArts: the welcome page of a LinkoArts server (`super::welcome`): its message of the
    /// day, a rule, the sign-in, the Mur-token balance, the character editor, saving the
    /// character, «Играть»; and on the online tab, the page itself.
    Motd,
    Rule(usize),
    SignIn,
    Tokens,
    Editor,
    SaveCharacter,
    /// While a new look is previewed: keep it (buy and save, save, or done) and «Отмена».
    Keep,
    Cancel,
    Play,
    ServerPage,
    /// LinkoArts: whether the RP server's own game files are on this run (`super::welcome::rp_files`).
    RpFiles,
}

struct Section {
    /// The heading as shown (translated, or a mod's name).
    title: String,
    items: Vec<Item>,
}

struct Tab {
    name: &'static str,
    sections: Vec<Section>,
}

/// The tested options' places: tab, then its sections and their keys. A
/// key that is not an option is passed over; `*style` is the menu's style.
const LAYOUT: &[(&str, &[(&str, &[&str])])] = &[
    (
        "look.tab.display",
        &[
            ("look.section.output", &["*console", "resolution", "display_mode", "frame_rate", "sync_interval"]),
            ("look.section.image", &["gamma"]),
            ("look.section.hdr", &["hdr", "hdr_paper_white", "hdr_peak_brightness", "hdr_brightness", "hdr_black_level"]),
            ("look.section.effects", &["vignette", "aim_vignette", "dark_edges", "depth_of_field", "heat_haze"]),
            ("look.section.fov", &["first_person_fov"]),
            ("look.section.language", &["language"]),
            ("look.section.weather", &["rain_fix"]),
            ("look.section.output", &["+vsync"]),
            ("look.section.menu", &["*style", "*see", "*text", "*export", "*import", "*recommend", "*restart"]),
        ],
    ),
    (
        "look.tab.controls",
        &[
            ("look.section.mouse", &["+sensitivity", "+invert_y", "+wheel_invert"]),
            ("look.section.camera", &["first_person", "+vehicle_auto_center"]),
            ("look.section.vehicle", &["*keyboard_driving", "+flight_mouse"]),
            (
                "look.section.pad",
                &[
                    "+controls",
                    "+prompts",
                    "left_stick_sensitivity",
                    "left_stick_curve",
                    "right_stick_sensitivity",
                    "right_stick_curve",
                    "+ds_triggers",
                    "+ds_trigger_strength",
                    "+ds_lightbar",
                    "+ds_haptics",
                    "+haptics_gain",
                ],
            ),
        ],
    ),
    (
        "look.tab.hud",
        &[
            ("look.section.indicators", &["perf_alerts"]),
            (
                "look.section.panels",
                &["+panel_shown", "+perf_overlay", "+panel_corner", "panel_scale", "+panel_opacity", "+panel_color"],
            ),
            ("look.section.panel_small", &["+panel_small_detail"]),
        ],
    ),
    (
        "look.tab.memory",
        &[("look.section.memory", &["+stream_budget", "+card_budget"])],
    ),
    (
        "look.tab.upscaling",
        &[
            (
                "look.section.upscaler",
                &[
                    "upscaler",
                    "scaling_mode",
                    "upscaler_mode",
                    "upscaler_sharpening",
                    "upscaler_sharpener",
                    "ray_reconstruction",
                    "neural_rendering",
                    "neural_rendering_scale",
                ],
            ),
            ("look.section.detail", &["taa", "texture_detail", "draw_scale", "crowd_density", "traffic_density", "+graphics_preset"]),
        ],
    ),
    (
        "look.tab.frames",
        &[
            ("look.section.generation", &["frame_generation", "frame_generator", "+defer_lists"]),
            ("look.section.latency", &["reflex", "frame_pacing", "frame_warp", "frame_warp_reach"]),
            ("look.section.blur", &["motion_blur", "motion_blur_limit", "motion_blur_scale"]),
        ],
    ),
];

/// LinkoArts: Linkomods' one row on a server that locks the menus.
const MODS_LOCKED: usize = usize::MAX - 1;

/// The untested options' tabs, by their keys.
const UNTESTED_TABS: [&str; 4] = ["look.tab.quality", "look.tab.shadows", "look.tab.textures", "look.tab.water"];

fn untested_tab(key: &str) -> usize {
    if key.contains("shadow") || key.starts_with("rt_") {
        1
    } else if key.starts_with("water") || key.starts_with("volumetrics") {
        3
    } else if key.starts_with("tex_")
        || key.contains("lod")
        || key.contains("texture")
        || key.contains("mip")
        || key.contains("cull")
        || key.contains("decoration")
        || key == "object_detail_distance"
    {
        2
    } else {
        0
    }
}

/// The tabs with the options there are, every option in one of them.
fn tabs(s: &State) -> Vec<Tab> {
    let find = |key: &str| s.opts.iter().position(|o| o.def.key == key);
    let mut placed = vec![false; s.opts.len()];
    let mut tabs: Vec<Tab> = LAYOUT
        .iter()
        .map(|(name, sections)| Tab {
            name,
            sections: sections
                .iter()
                .map(|(title, keys)| Section {
                    title: t(title).to_owned(),
                    items: keys
                        .iter()
                        .filter_map(|&k| {
                            if k == "*style" {
                                return Some(Item::Style);
                            }
                            if k == "*see" {
                                return Some(Item::See);
                            }
                            if k == "*text" {
                                return Some(Item::Text);
                            }
                            if k == "*heap" {
                                return Some(Item::Heap);
                            }
                            if k == "*recommend" {
                                return Some(Item::Recommend);
                            }
                            if k == "*restart" {
                                return Some(Item::Restart);
                            }
                            if k == "*export" {
                                return Some(Item::Export);
                            }
                            if k == "*import" {
                                return Some(Item::Import);
                            }
                            if k == "*keyboard_driving" {
                                return Some(Item::KeyboardDriving);
                            }
                            if let Some(key) = k.strip_prefix('+') {
                                return super::extra::start(key).map(Item::Start);
                            }
                            if k == "*console" {
                                return Some(Item::Console);
                            }
                            let o = find(k).filter(|&o| s.opts[o].def.page == Page::Picture)?;
                            placed[o] = true;
                            Some(Item::Opt(o))
                        })
                        .collect(),
                })
                .collect(),
        })
        .collect();
    // Tested options this layout does not name: under "Other" in the first tab. (An option
    // given at the launch, the output size, is no row: nothing here can change it.)
    let other: Vec<Item> = (0..s.opts.len())
        .filter(|&o| !placed[o] && s.opts[o].def.page == Page::Picture && !s.opts[o].def.at_launch())
        .filter(|&o| larp_game::settings::in_menu(s.opts[o].def.key))
        .map(Item::Opt)
        .collect();
    tabs[0].sections.push(Section { title: t("look.section.other").to_owned(), items: other });
    // LinkoArts: the mods LinkoArts Launcher switched on, each with its keys and settings, as
    // the second tab (`menu::linkomods`).
    let mods = menu::linkomods::mods();
    let mut mod_sections: Vec<Section> = mods
        .iter()
        .enumerate()
        .map(|(i, m)| Section {
            title: m.name.clone(),
            items: std::iter::once(Item::Mod(i)).chain((0..m.settings.len()).map(|j| Item::ModSetting(i, j))).collect(),
        })
        .collect();
    if mod_sections.is_empty() {
        mod_sections.push(Section { title: "Linkomods".to_owned(), items: vec![Item::Mod(usize::MAX)] });
    }
    // A server that locks the menus: the mods are not switched or set from the game, one grey row
    // says so (the owner's decision of 14.12).
    if menu::linkomods::menu_locked() {
        mod_sections = vec![Section { title: "Linkomods".to_owned(), items: vec![Item::Mod(MODS_LOCKED)] }];
    }
    // LinkoArts: online has a tab of its own, in plain sections: what is happening now, the
    // lobby (a new one, a code, invites), who is in it, open lobbies, and MurCHAT's friends.
    // The multiplayer to switch on comes first when it is not on.
    let ru = larp_core::i18n::language() == "ru";
    let title = |r: &str, e: &str| (if ru { r } else { e }).to_owned();
    let mut online: Vec<Section> = Vec::new();
    let offers = menu::linkomods::offers();
    let deployed = |id: &str| mods.iter().any(|m| m.id == id);
    let mut setup: Vec<Item> = Vec::new();
    let mut restart = false;
    for (k, o) in offers.iter().enumerate() {
        if o.state != "on" || !deployed(&o.id) {
            setup.push(Item::Offer(k));
            restart |= o.state == "on" && !deployed(&o.id);
        }
    }
    if restart {
        setup.push(Item::Restart);
    }
    if !setup.is_empty() {
        online.push(Section { title: title("Включить онлайн", "Turn online on"), items: setup });
    }
    let multi_on = mods.iter().any(|m| m.id == "kerosene-multi");
    // LinkoArts: a LinkoArts server's welcome page, the first tab while the game is on one.
    let account = if multi_on { super::welcome::account() } else { None };
    if multi_on {
        let lobby = menu::linkomods::lobby();
        let mut now = vec![Item::Lobby];
        // Who this player is on a LinkoArts server and their Mur-token balance.
        if let Some(a) = &account {
            now.push(Item::ServerPage);
            now.push(Item::SignIn);
            if !a.signed_in.is_empty() {
                now.push(Item::Tokens);
            }
        }
        if super::welcome::rp_files().is_some() {
            now.push(Item::RpFiles);
        }
        if lobby.as_ref().is_some_and(|l| l.state == "connected" || l.state == "connecting") {
            now.push(Item::LeaveLobby);
        }
        online.push(Section { title: title("Сейчас", "Now"), items: now });
        let mut join = vec![Item::JoinCode, Item::NewLobby, Item::InvitePick];
        if menu::linkomods::friends().is_some() {
            join.push(Item::JoinFriend);
        }
        online.push(Section { title: title("Лобби", "Lobby"), items: join });
        let servers = menu::linkomods::servers().len();
        if servers > 0 {
            online.push(Section { title: title("Серверы LinkoArts", "LinkoArts servers"), items: (0..servers).map(Item::Server).collect() });
        }
        let members = lobby.map(|l| l.members.len()).unwrap_or(0);
        if members > 0 {
            online.push(Section { title: title("Игроки", "Players"), items: (0..members).map(Item::Member).collect() });
        }
        let public = menu::linkomods::public_lobbies().lobbies.len();
        online.push(Section {
            title: title("Открытые лобби", "Open lobbies"),
            items: std::iter::once(Item::PublicRefresh).chain((0..public).map(Item::Public)).collect(),
        });
    }
    if let Some((friends, _)) = menu::linkomods::friends()
        && !friends.is_empty()
    {
        online.push(Section {
            title: title("Друзья MurCHAT", "MurCHAT friends"),
            items: std::iter::once(Item::InviteAll).chain((0..friends.len()).map(Item::Friend)).collect(),
        });
    }
    if !online.is_empty() {
        tabs.insert(1.min(tabs.len()), Tab { name: "look.tab.online", sections: online });
    }
    if let Some(a) = &account {
        let sections = super::welcome::sections(a).into_iter().map(|(title, items)| Section { title, items }).collect();
        tabs.insert(0, Tab { name: "look.tab.server", sections });
    }
    let at = if tabs.get(1).is_some_and(|t| t.name == "look.tab.online") { 2 } else { 1 };
    tabs.insert(at.min(tabs.len()), Tab { name: "Linkomods", sections: mod_sections });
    // LinkoArts: the keys, in the Controls tab (they were only on the classic panel).
    if let Some(controls) = tabs.iter_mut().find(|t| t.name == "look.tab.controls") {
        let ru = larp_core::i18n::language() == "ru";
        let items = std::iter::once(Item::KeyProfile)
            .chain((0..mouse::CONTROLS.len()).map(Item::KeyBind))
            .chain(std::iter::once(Item::KeyReset))
            .collect();
        controls.sections.push(Section { title: (if ru { "Клавиши (клавиатура и мышь)" } else { "Keys (keyboard and mouse)" }).to_owned(), items });
    }
    let mut untested: Vec<Vec<Item>> = vec![Vec::new(); UNTESTED_TABS.len()];
    for (o, opt) in s.opts.iter().enumerate() {
        if opt.def.page == Page::Untested {
            untested[untested_tab(opt.def.key)].push(Item::Opt(o));
        }
    }
    for (name, items) in UNTESTED_TABS.iter().zip(untested) {
        tabs.push(Tab { name, sections: vec![Section { title: t("look.section.untested").to_owned(), items }] });
    }
    for t in &mut tabs {
        t.sections.retain(|s| !s.items.is_empty());
    }
    tabs.retain(|t| !t.sections.is_empty());
    match s.menu.look.search.as_deref() {
        Some(q) => vec![search_tab(s, &tabs, q)],
        None => tabs,
    }
}

/// LinkoArts: the name a row is looked for by, for the rows that are settings (not the party,
/// the friends or the server's pages).
fn search_label(s: &State, item: Item) -> Option<String> {
    let key = match item {
        Item::Opt(o) => return Some(menu::setting_label(s.opts[o].def).to_owned()),
        Item::KeyBind(i) => return mouse::CONTROLS.get(i).map(|c| key_label(c.key).to_owned()),
        Item::Style => "look.menu_style.label",
        Item::Text => "look.text.label",
        Item::Heap => "look.heap.label",
        Item::See => "look.see.label",
        Item::Console => "look.console.label",
        Item::Export => "look.share.export.label",
        Item::Import => "look.share.import.label",
        Item::Recommend => "recommend.row.label",
        Item::Restart => "look.restart.label",
        Item::KeyboardDriving => "controls.keyboard_driving.label",
        _ => return None,
    };
    Some(t(key).to_owned())
}

/// LinkoArts: the search's one tab: for each tab, the rows whose name has `q` (letters' case
/// aside), under the tab's name. With nothing typed yet, or nothing found, one empty section says
/// so.
fn search_tab(s: &State, tabs: &[Tab], q: &str) -> Tab {
    let q = q.trim().to_lowercase();
    let mut sections = Vec::new();
    if !q.is_empty() {
        for tab in tabs {
            let items: Vec<Item> = tab
                .sections
                .iter()
                .flat_map(|section| section.items.iter().copied())
                .filter(|&item| search_label(s, item).is_some_and(|l| l.to_lowercase().contains(&q)))
                .collect();
            if !items.is_empty() {
                sections.push(Section { title: t(tab.name).to_owned(), items });
            }
        }
    }
    if sections.is_empty() {
        let key = if q.is_empty() { "look.search.empty" } else { "look.search.none" };
        sections.push(Section { title: t(key).to_owned(), items: Vec::new() });
    }
    Tab { name: "look.search.tab", sections }
}

/// LinkoArts: `/` or Ctrl+F on the menu's tabs starts a search; while one is open the letters
/// typed (in the player's keyboard layout) go into it, Backspace takes one back, and Esc (or a
/// pad's B) ends it, back on the tab it began from. The arrows and Enter still move and pick.
/// Whether the keys were taken (then the menu does nothing else with them).
pub(super) fn search_keys(s: &mut State, fresh: &[u8], ctrl: bool, shift: bool, back: bool) -> bool {
    let Some(mut q) = s.menu.look.search.take() else {
        let start = fresh.contains(&0xBF) || fresh.contains(&0x6F) || (ctrl && fresh.contains(&0x46));
        if start {
            let look = &mut s.menu.look;
            look.search_from = look.tab;
            look.search_kept = (std::mem::take(&mut look.row), std::mem::take(&mut look.scroll));
            look.search = Some(String::new());
            look.tab = 0;
            look.choosing = None;
        }
        return start;
    };
    if back || fresh.contains(&0x1B) {
        let look = &mut s.menu.look;
        look.tab = look.search_from;
        (look.row, look.scroll) = std::mem::take(&mut look.search_kept);
        look.choosing = None;
        return true;
    }
    let mut took = false;
    for &vk in fresh {
        match vk {
            0x08 => {
                q.pop();
                took = true;
            }
            // Moving and picking stay the menu's.
            0x0D | 0x25..=0x28 | 0x09 => {}
            _ if ctrl => {}
            _ => {
                if let Some(c) = hud::typed_char(vk, shift).filter(|c| !c.is_control())
                    && q.chars().count() < 30
                {
                    q.push(c);
                    took = true;
                }
            }
        }
    }
    if took {
        // A new search: from its first row.
        s.menu.look.row = vec![0];
        s.menu.look.scroll = vec![0.0];
    }
    s.menu.look.search = Some(q);
    took
}

/// LinkoArts: option `o` given the value `to` as it is picked: written and given to the game at
/// once, or, for one that takes effect only at the next start, said so in the panel.
pub(super) fn set_opt(s: &mut State, o: usize, to: super::Pick) {
    if s.opts[o].wanted == to {
        return;
    }
    menu::change(s, o, to);
    if matches!(s.opts[o].when(s.live), When::Start(_)) {
        s.menu.note = Some(larp_core::i18n::format("look.later", &[&menu::setting_label(s.opts[o].def)]));
    }
}

fn rows(tab: &Tab) -> Vec<Item> {
    tab.sections.iter().flat_map(|s| s.items.iter().copied()).collect()
}

fn t(key: &str) -> &str {
    larp_core::i18n::text(key)
}

/// The new look's share of a press: `act`, the actions pressed or repeating.
/// How many values a row has and the index of the one it has, in the order
/// the help lists them; none for a row whose value is not chosen here.
fn values_of(s: &State, item: &Item) -> Option<(usize, usize)> {
    match *item {
        Item::Opt(o) if s.opts[o].env.is_none() && super::server_holds(s.opts[o].def).is_none() => Some((s.opts[o].def.choices.len() + 1, menu::index(s.opts[o].wanted))),
        Item::Style => Some((2, usize::from(menu::classic(s)))),
        Item::Text => Some((TEXTS.len(), TEXTS.iter().position(|t| t.0 == text_size(s).0).unwrap_or(0))),
        Item::Heap => {
            let now = super::extra::asked().or(super::extra::heap().flatten());
            Some((super::extra::HEAPS.len(), super::extra::HEAPS.iter().position(|&mb| Some(mb) == now).unwrap_or(0)))
        }
        Item::Start(i) if !super::extra::fixed(i) => Some((super::extra::STARTS[i].values.len(), super::extra::current(s, i))),
        Item::See => Some((menu::SEES.len(), menu::SEES.iter().position(|&v| v == menu::see(s)).unwrap_or(0))),
        // LinkoArts: changeable even when --console fixed this start: LinkoArts Launcher (0.7.10 and
        // newer) starts the next one with the menu's choice.
        Item::Console => Some((2, usize::from(menu::series_s(s)))),
        Item::KeyboardDriving => Some((2, usize::from(mouse::keyboard_driving_wanted()))),
        Item::KeyProfile => Some((
            mouse::Profile::ALL.len(),
            mouse::Profile::ALL.iter().position(|&p| p == mouse::profile()).unwrap_or(0),
        )),
        Item::ModSetting(i, j) => {
            let mods = menu::linkomods::mods();
            let st = mods.get(i)?.settings.get(j)?;
            Some((st.choices.len(), menu::linkomods::current(st)))
        }
        Item::JoinFriend => {
            let n = open_friends().len();
            (n > 0).then(|| (n, s.menu.look.join_pick.min(n - 1)))
        }
        Item::NewLobby => Some((2, s.menu.look.new_pick.min(1))),
        _ => None,
    }
}

/// The row given its value `to`, an index as [`values_of`] counts.
fn set_to(s: &mut State, item: Item, to: usize) {
    match item {
        Item::Opt(o) if menu::hidden(s.opts[o].def, to) || super::server_holds(s.opts[o].def).is_some() => {}
        Item::Opt(o) => set_opt(s, o, menu::pick(to)),
        Item::Style => {
            if (to == 1) != menu::classic(s) {
                menu::switch_style(s);
            }
        }
        Item::Text => menu::set_value(s, "text", (to != 0).then_some(TEXTS[to].0)),
        Item::Heap => {
            let mb = super::extra::HEAPS[to];
            let now = super::extra::asked().or(super::extra::heap().flatten());
            if Some(mb) != now && !super::extra::set_heap(mb) {
                s.menu.note = Some(t("look.heap.refused").to_owned());
            }
        }
        Item::Start(i) => {
            if !super::extra::selection(s, i).selected(to) {
                super::extra::set(s, i, to);
            }
        }
        Item::See => menu::set_see(s, menu::SEES[to]),
        Item::Console => {
            if (to == 1) != menu::series_s(s) {
                menu::switch_console(s);
            }
        }
        Item::KeyboardDriving => menu::set_keyboard_driving(s, to != 0),
        Item::ModSetting(i, j) => {
            let mods = menu::linkomods::mods();
            if let Some(st) = mods.get(i).and_then(|m| m.settings.get(j))
                && let Some(c) = st.choices.get(to)
            {
                s.menu.note = Some(match menu::linkomods::write(st, to) {
                    Ok(()) => format!(
                        "{}: {}",
                        menu::linkomods::pick_text(&st.label),
                        menu::linkomods::choice_text(c)
                    ),
                    Err(e) => e,
                });
            }
        }
        Item::KeyProfile => {
            if let Some(&p) = mouse::Profile::ALL.get(to) {
                s.menu.note = Some(match mouse::set_profile(p) {
                    Ok(_) => format!("{}: {}", if larp_core::i18n::language() == "ru" { "Раскладка" } else { "Layout" }, p.label()),
                    Err(e) => e,
                });
            }
        }
        Item::KeyBind(_) | Item::KeyReset => {}
        Item::JoinFriend => {
            s.menu.look.join_pick = to;
            join_friend(s);
        }
        Item::NewLobby => {
            s.menu.look.new_pick = to.min(1);
            new_lobby(s);
        }
        Item::Restart
        | Item::Export
        | Item::Import
        | Item::Mod(_)
        | Item::Friend(_)
        | Item::Lobby
        | Item::InvitePick
        | Item::JoinCode
        | Item::LeaveLobby
        | Item::PublicRefresh
        | Item::Public(_)
        | Item::Server(_)
        | Item::Member(_)
        | Item::InviteAll
        | Item::Offer(_)
        | Item::Recommend
        | Item::Motd
        | Item::Rule(_)
        | Item::SignIn
        | Item::Tokens
        | Item::Editor
        | Item::SaveCharacter
        | Item::Keep
        | Item::Cancel
        | Item::Play
        | Item::RpFiles
        | Item::ServerPage => {}
    }
}

/// The new look's share of a press: `act`, the actions pressed or repeating.
pub(super) fn act_on(s: &mut State, act: u32) {
    let tabs = tabs(s);
    let n = tabs.len();
    s.menu.look.row.resize(n, 0);
    s.menu.look.tab = s.menu.look.tab.min(n - 1);
    let tab = s.menu.look.tab;
    let list = rows(&tabs[tab]);
    let at = s.menu.look.row[tab].min(list.len().saturating_sub(1));
    let armed = s.menu.note.as_deref() == Some(t("look.restart.again"));
    let armed_keys = s.menu.note.as_deref().is_some_and(|n| n.starts_with("Ещё раз: все клавиши") || n.starts_with("Once more: every key"));
    s.menu.note = None;
    // Reset the tab? Yes or no, nothing else.
    if s.menu.look.ask_reset {
        if act & CONFIRM != 0 {
            for item in &list {
                if let Item::Opt(o) = *item
                    && s.opts[o].env.is_none()
                    && super::server_holds(s.opts[o].def).is_none()
                {
                    set_opt(s, o, None);
                }
            }
            s.menu.look.ask_reset = false;
        } else if act & BACK != 0 {
            s.menu.look.ask_reset = false;
        }
        return;
    }
    // Choosing from the row's list: up and down move, Enter takes, back leaves.
    if let Some(k) = s.menu.look.choosing {
        let Some((n, _)) = list.get(at).and_then(|i| values_of(s, i)) else {
            s.menu.look.choosing = None;
            return;
        };
        // (In the order listed, past what cannot be used here: `menu::hidden`.)
        let step = |by: usize| match list[at] {
            Item::Opt(o) => step_listed(&listed(s.opts[o].def), k, by == 1),
            _ => (k + by) % n,
        };
        if act & UP != 0 {
            s.menu.look.choosing = Some(step(n - 1));
        } else if act & DOWN != 0 {
            s.menu.look.choosing = Some(step(1));
        } else if act & CONFIRM != 0 {
            s.menu.look.choosing = None;
            set_to(s, list[at], k);
        } else if act & BACK != 0 {
            s.menu.look.choosing = None;
        }
        return;
    }
    // A search that found nothing has no rows to move over.
    if act & (UP | DOWN) != 0 && list.is_empty() {
        return;
    }
    if act & UP != 0 {
        s.menu.look.row[tab] = (at + list.len() - 1) % list.len();
    } else if act & DOWN != 0 {
        s.menu.look.row[tab] = (at + 1) % list.len();
    } else if act & PREV_PAGE != 0 {
        s.menu.look.tab = (tab + n - 1) % n;
    } else if act & NEXT_PAGE != 0 {
        s.menu.look.tab = (tab + 1) % n;
    } else if act & RESET_ALL != 0 {
        s.menu.look.ask_reset = true;
    } else if act & CONFIRM != 0
        && let Some((n, now)) = list.get(at).and_then(|i| values_of(s, i))
        && n > 2
    {
        s.menu.look.choosing = Some(now);
    } else if act & (LEFT | RIGHT | CONFIRM | RESET) != 0 {
        let back = act & LEFT != 0;
        match list.get(at) {
            Some(Item::Export) => {
                if act & CONFIRM != 0 {
                    s.menu.note = Some(super::share::export(s));
                }
            }
            Some(Item::Import) => {
                if act & CONFIRM != 0 {
                    s.menu.note = Some(super::share::start_import(s));
                }
            }
            Some(Item::Recommend) => {
                if act & CONFIRM != 0 {
                    super::recommend::open(s, false);
                }
            }
            Some(Item::Restart) => {
                if act & CONFIRM != 0 {
                    if !armed {
                        s.menu.note = Some(t("look.restart.again").to_owned());
                    } else if !super::extra::restart() {
                        s.menu.note = Some(t("look.restart.failed").to_owned());
                    }
                }
            }
            Some(Item::Style) => {
                if act & RESET == 0 || menu::classic(s) {
                    menu::switch_style(s);
                }
            }
            Some(Item::Text) => {
                let now = TEXTS.iter().position(|t| t.0 == text_size(s).0).unwrap_or(0);
                let n = TEXTS.len();
                let to = if act & RESET != 0 { 0 } else if back { (now + n - 1) % n } else { (now + 1) % n };
                menu::set_value(s, "text", (to != 0).then_some(TEXTS[to].0));
            }
            Some(Item::Heap) => {
                if act & RESET == 0 {
                    let now = super::extra::asked().or(super::extra::heap().flatten());
                    let to = match now {
                        Some(1024) if !back => 2048,
                        Some(2048) if back => 1024,
                        Some(mb @ (1024 | 2048)) => mb,
                        _ => if back { 2048 } else { 1024 },
                    };
                    if Some(to) != now && !super::extra::set_heap(to) {
                        s.menu.note = Some(t("look.heap.refused").to_owned());
                    }
                }
            }
            Some(&Item::Start(i)) if super::extra::STARTS[i].key == "graphics_preset" => {
                if act & CONFIRM != 0 {
                    super::extra::toggle_performance_preset(s);
                } else if act & RIGHT != 0 {
                    super::extra::apply_performance_preset(s);
                } else if act & (RESET | LEFT) != 0 {
                    super::extra::restore_performance_preset(s);
                }
            }
            Some(&Item::Start(i)) if super::extra::fixed(i) => {
                s.menu.note = Some(t("look.start.fixed").to_owned());
            }
            Some(&Item::Start(i)) => {
                let n = super::extra::STARTS[i].values.len();
                let now = super::extra::current(s, i);
                let to = if act & RESET != 0 { 0 } else if back { (now + n - 1) % n } else { (now + 1) % n };
                super::extra::set(s, i, to);
            }
            Some(Item::See) => {
                let now = menu::SEES.iter().position(|&v| v == menu::see(s)).unwrap_or(2);
                let count = menu::SEES.len();
                let to = if act & RESET != 0 {
                    menu::SEE_DEFAULT
                } else {
                    menu::SEES[if back { (now + count - 1) % count } else { (now + 1) % count }]
                };
                menu::set_see(s, to);
            }
            Some(Item::Console) => {
                if act & RESET == 0 || menu::series_s(s) {
                    menu::switch_console(s);
                }
                if menu::console_fixed() {
                    s.menu.note = Some(t("look.console.cli").to_owned());
                }
            }
            Some(Item::KeyboardDriving) => {
                let now = usize::from(mouse::keyboard_driving_wanted());
                let to = if act & RESET != 0 { 0 } else { 1 - now };
                if to != now {
                    menu::set_keyboard_driving(s, to != 0);
                }
            }
            Some(&Item::ModSetting(i, j)) => {
                if let Some((n, now)) = values_of(s, &Item::ModSetting(i, j)) {
                    let mods = menu::linkomods::mods();
                    let first = mods.get(i).and_then(|m| m.settings.get(j)).map_or(0, menu::linkomods::default_index);
                    let to = if act & RESET != 0 { first } else if back { (now + n - 1) % n } else { (now + 1) % n };
                    set_to(s, Item::ModSetting(i, j), to);
                }
            }
            Some(Item::Mod(_)) => {}
            Some(Item::Lobby | Item::Member(_)) => {}
            Some(Item::JoinFriend) => {
                let n = open_friends().len();
                if n == 0 {
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(
                        (if ru {
                            "Сейчас никто из друзей и людей с ваших серверов MurCHAT не играет с открытым лобби."
                        } else {
                            "Nobody among friends and your MurCHAT servers plays with an open lobby now."
                        })
                        .to_owned(),
                    );
                } else if act & CONFIRM != 0 {
                    join_friend(s);
                } else {
                    let now = s.menu.look.join_pick.min(n - 1);
                    s.menu.look.join_pick = if back { (now + n - 1) % n } else { (now + 1) % n };
                }
            }
            Some(Item::NewLobby) => {
                if act & CONFIRM != 0 {
                    new_lobby(s);
                } else {
                    s.menu.look.new_pick = usize::from(s.menu.look.new_pick == 0);
                }
            }
            Some(Item::LeaveLobby) => {
                if act & (CONFIRM | RIGHT) != 0 {
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(match menu::linkomods::multi_command("leave", &[]) {
                        Ok(_) => (if ru { "Выходим из лобби…" } else { "Leaving the lobby…" }).to_owned(),
                        Err(e) => e,
                    });
                }
            }
            Some(Item::PublicRefresh) => {
                if act & (CONFIRM | RIGHT) != 0 {
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(match menu::linkomods::multi_command("refresh", &[]) {
                        Ok(_) => (if ru { "Спрашиваем список открытых лобби…" } else { "Asking for the public lobby list…" }).to_owned(),
                        Err(e) => e,
                    });
                }
            }
            Some(&Item::Server(k)) => {
                if act & (CONFIRM | RIGHT) != 0
                    && let Some(srv) = menu::linkomods::servers().get(k).cloned()
                {
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(
                        match menu::linkomods::multi_command("join_server", &[("server", &srv.address), ("code", &srv.code)]) {
                            Ok(_) => format!("{}: {}", if ru { "Подключаемся к серверу" } else { "Joining the server" }, srv.name),
                            Err(e) => e,
                        },
                    );
                }
            }
            Some(&Item::Public(k)) => {
                if act & (CONFIRM | RIGHT) != 0
                    && let Some(l) = menu::linkomods::public_lobbies().lobbies.get(k).cloned()
                {
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(if !l.open {
                        (if ru { "Это лобби заполнено или закрыто." } else { "This lobby is full or closed." }).to_owned()
                    } else {
                        match menu::linkomods::multi_command("join_room", &[("room", &l.room), ("node", &l.node)]) {
                            Ok(_) => format!("{}: {}", if ru { "Заходим в лобби" } else { "Joining" }, public_label(&l)),
                            Err(e) => e,
                        }
                    });
                }
            }
            Some(Item::JoinCode) => {
                if act & (CONFIRM | RIGHT) != 0 {
                    s.menu.look.typing = Some(String::new());
                    s.menu.note = Some(typing_note(""));
                }
            }
            Some(Item::InvitePick) => {
                if act & (CONFIRM | RIGHT) != 0 {
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(if menu::linkomods::friends().is_none() {
                        (if ru {
                            "Сначала подключите MurCHAT в лаунчере: Моды → MurCHAT."
                        } else {
                            "Connect MurCHAT in the launcher first: Mods → MurCHAT."
                        })
                        .to_owned()
                    } else {
                        match menu::linkomods::invite_pick() {
                            Ok(()) => (if ru {
                                "MurCHAT открывает выбор друзей…"
                            } else {
                                "MurCHAT opens its friend picker…"
                            })
                            .to_owned(),
                            Err(e) => e,
                        }
                    });
                }
            }
            Some(&Item::KeyBind(i)) => {
                if act & (CONFIRM | RIGHT) != 0 {
                    menu::start_rebind(s, i);
                }
            }
            Some(Item::KeyProfile) => {
                let n = mouse::Profile::ALL.len();
                let now = mouse::Profile::ALL.iter().position(|&p| p == mouse::profile()).unwrap_or(0);
                let to = if act & RESET != 0 { 0 } else if back { (now + n - 1) % n } else { (now + 1) % n };
                set_to(s, Item::KeyProfile, to);
            }
            Some(Item::KeyReset) => {
                let ru = larp_core::i18n::language() == "ru";
                let again = if ru { "Ещё раз: все клавиши вернутся к раскладке Classic PC." } else { "Once more: every key goes back to Classic PC." };
                if act & CONFIRM != 0 {
                    if armed_keys {
                        s.menu.note = Some(match mouse::reset_defaults() {
                            Ok(_) => (if ru { "Клавиши сброшены к Classic PC." } else { "Keys back to Classic PC." }).to_owned(),
                            Err(e) => e,
                        });
                    } else {
                        s.menu.note = Some(again.to_owned());
                    }
                }
            }
            Some(&Item::Offer(k)) => {
                let offers = menu::linkomods::offers();
                if act & (CONFIRM | RIGHT) != 0
                    && let Some(o) = offers.get(k)
                    && matches!(o.state.split(':').next(), Some("missing" | "off" | "failed"))
                {
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(match menu::linkomods::ask_enable(&o.id) {
                        Ok(()) => format!(
                            "{}: {}",
                            o.name,
                            if ru { "лаунчер скачивает и включает" } else { "the launcher gets it and switches it on" }
                        ),
                        Err(e) => e,
                    });
                }
            }
            Some(Item::InviteAll) => {
                if act & (CONFIRM | RIGHT) != 0
                    && let Some((friends, _)) = menu::linkomods::friends()
                {
                    let in_lobby: Vec<String> =
                        menu::linkomods::lobby().map(|l| l.members.into_iter().map(|m| m.name).collect()).unwrap_or_default();
                    let mut n = 0;
                    for f in friends.iter().filter(|f| {
                        f.status != "offline"
                            && !matches!(f.invite.as_str(), "pending" | "sent" | "joining")
                            && !in_lobby.contains(&f.handle)
                    }) {
                        if menu::linkomods::invite(&f.id).is_ok() {
                            n += 1;
                        }
                    }
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(if ru { format!("Зовём друзей: {n}") } else { format!("Inviting friends: {n}") });
                }
            }
            Some(&Item::Friend(k)) => {
                if act & (CONFIRM | RIGHT) != 0
                    && let Some((friends, _)) = menu::linkomods::friends()
                    && let Some(f) = friends.get(k)
                {
                    let ru = larp_core::i18n::language() == "ru";
                    s.menu.note = Some(if f.open() && act & CONFIRM != 0 {
                        match menu::linkomods::ask_join(&f.id) {
                            Ok(()) => format!("{}: {}", if ru { "Просимся в лобби" } else { "Asking to join" }, f.name),
                            Err(e) => e,
                        }
                    } else {
                        match menu::linkomods::invite(&f.id) {
                            Ok(()) => format!("{}: {}", if ru { "Зовём" } else { "Inviting" }, f.name),
                            Err(e) => e,
                        }
                    });
                }
            }
            Some(&item @ (Item::Motd | Item::Rule(_) | Item::SignIn | Item::Tokens | Item::Editor | Item::SaveCharacter | Item::Keep | Item::Cancel | Item::Play | Item::RpFiles | Item::ServerPage)) => {
                if act & (CONFIRM | RIGHT) != 0 {
                    super::welcome::act(s, item);
                }
            }
            Some(&Item::Opt(o)) if super::server_holds(s.opts[o].def).is_some() => s.menu.note = Some(t("look.server_holds").to_owned()),
            Some(&Item::Opt(o)) => match s.opts[o].def.env.filter(|_| s.opts[o].env.is_some()) {
                Some(var) => s.menu.note = Some(larp_core::i18n::format("menu.note.fixed_by_env", &[&var])),
                None if act & RESET != 0 => set_opt(s, o, None),
                None => {
                    let now = menu::index(s.opts[o].wanted);
                    // (In the order listed, past what cannot be used here: `menu::hidden`.)
                    let next = step_listed(&listed(s.opts[o].def), now, !back);
                    set_opt(s, o, menu::pick(next));
                }
            },
            None => {}
        }
    } else if act & BACK != 0 {
        menu::close(s);
    }
}

/// A row's control at the right of the list.
#[derive(Clone, Copy, PartialEq, Debug)]
enum Control {
    /// Off or on, as a switch.
    Switch(bool),
    /// One of a list: the value, its place ("2 / 5") and both arrows.
    Choice,
}

/// A line of the list as it is laid out.
#[derive(Clone)]
enum Line {
    Heading(String),
    Row { label: String, value: String, values: Vec<String>, control: Control, dim: bool, pending: bool },
}

const LIST_TOP: f32 = 171.0;
const LIST_BOTTOM: f32 = 850.0;

#[derive(Clone)]
struct ListLayout {
    bounds: Vec<(f32, f32)>,
    scroll: f32,
}

impl ListLayout {
    fn new(lines: &[Line], picked: usize, previous: f32) -> Self {
        let mut y = LIST_TOP;
        let mut bounds = Vec::with_capacity(lines.len());
        for (i, line) in lines.iter().enumerate() {
            if i > 0 && matches!(line, Line::Heading(_)) {
                y += 30.0;
            }
            bounds.push((y, y + 68.0));
            y += 68.0;
        }
        let mut scroll = previous.clamp(0.0, (y - LIST_BOTTOM).max(0.0));
        if let Some(&(start, end)) = bounds.get(picked) {
            // Keep a section heading with its first row when scrolling back up.
            let start = if picked > 0 && matches!(lines[picked - 1], Line::Heading(_)) {
                bounds[picked - 1].0
            } else {
                start
            };
            scroll = scroll.clamp(end - LIST_BOTTOM, start - LIST_TOP);
        }
        Self { bounds, scroll }
    }
}

/// What the picture shows, read from the state under its lock, so that the
/// painting (at the present) needs nothing of it.
#[derive(Clone)]
struct View {
    chinese: bool,
    title: String,
    playtime: Option<String>,
    tabs: Vec<String>,
    tab: usize,
    lines: Vec<Line>,
    layout: ListLayout,
    picked: usize,
    help_title: String,
    help_text: String,
    /// The values listed: each one's index as [`values_of`] counts, its text, and whether it is
    /// the current one (those the menu leaves out, [`menu::hidden`], are not listed).
    options: Vec<(usize, String, bool)>,
    /// The option the cursor is on while a value is chosen from the list.
    pub(super) choosing: Option<usize>,
    notes: Vec<String>,
    foot_note: Option<String>,
    pad: bool,
    ask_reset: bool,
    see: u8,
    /// The text's own scale (letters and button prompts, not the layout).
    text: f32,
    words: Words,
}

/// The look's own words in the language shown.
#[derive(Clone)]
struct Words {
    options: String,
    buttons: [(String, char); 5],
    reset_title: String,
    reset_text: String,
    yes: String,
    no: String,
}

/// LinkoArts: words as written, as LinkoArts Launcher shows them (Darner's look was capitals).
fn upper(text: &str, chinese: bool) -> String {
    let _ = chinese;
    text.to_owned()
}

/// The sizes of the new look's text: kept value, message key, scale (as Darner's).
const TEXTS: [(&str, &str, f32); 4] =
    [("small", "look.text.small", 1.0), ("medium", "look.text.medium", 1.12), ("large", "look.text.large", 1.25), ("xlarge", "look.text.xlarge", 1.4)];

fn text_size(s: &State) -> (&'static str, &'static str, f32) {
    let kept = menu::value(s, "text");
    TEXTS.iter().copied().find(|t| Some(t.0) == kept.as_deref()).unwrap_or(TEXTS[0])
}

/// The text size kept in the menu's file, by its name (`small` when none).
pub(super) fn text_name(s: &State) -> &'static str {
    text_size(s).0
}

/// The names of the text sizes, the default first.
pub(super) fn text_names() -> Vec<&'static str> {
    TEXTS.iter().map(|t| t.0).collect()
}

fn heap_name(mb: Option<u32>) -> String {
    match mb {
        Some(mb) => format!("{mb} MiB"),
        None => format!("512 MiB ({})", t("look.heap.driver_default")),
    }
}

fn console_name(series_s: bool) -> &'static str {
    if series_s { "Xbox Series S" } else { "Xbox Series X" }
}

fn view(s: &mut State) -> View {
    let chinese = larp_core::i18n::language().starts_with("zh");
    let tabs = tabs(s);
    let tab = s.menu.look.tab.min(tabs.len() - 1);
    let list = rows(&tabs[tab]);
    let at = s.menu.look.row.get(tab).copied().unwrap_or(0).min(list.len().saturating_sub(1));
    let style_words = [t("look.menu_style.new").to_owned(), t("look.menu_style.classic").to_owned()];
    let console_words = [console_name(false).to_owned(), console_name(true).to_owned()];
    let mods = menu::linkomods::mods();
    let (friends, lobby) = menu::linkomods::friends().unwrap_or_default();
    let party = menu::linkomods::lobby();
    let account = party.as_ref().and_then(|p| p.account.clone()).unwrap_or_default();
    let offers = menu::linkomods::offers();
    // A friend already in the lobby: where they are there.
    let friend_text = |f: &menu::linkomods::Friend| -> String {
        match party.as_ref().and_then(|p| p.members.iter().find(|m| !f.handle.is_empty() && m.name == f.handle)) {
            Some(m) => format!(
                "{}: {}",
                if larp_core::i18n::language() == "ru" { "в лобби" } else { "in the lobby" },
                menu::linkomods::member_state(&m.state)
            ),
            None => menu::linkomods::friend_state(f),
        }
    };
    let ru = larp_core::i18n::language() == "ru";
    let mut lines = Vec::new();
    let mut picked = 0;
    let mut n = 0;
    let mut pending_any = false;
    for section in &tabs[tab].sections {
        lines.push(Line::Heading(upper(&section.title, chinese)));
        for item in &section.items {
            if n == at {
                picked = lines.len();
            }
            n += 1;
            lines.push(match *item {
                Item::Style => Line::Row {
                    label: t("look.menu_style.label").to_owned(),
                    value: style_words[usize::from(menu::classic(s))].clone(),
                    values: style_words.to_vec(),
                    control: Control::Choice,
                    dim: false,
                    pending: false,
                },
                Item::Export => Line::Row {
                    label: t("look.share.export.label").to_owned(),
                    value: t("look.share.export.value").to_owned(),
                    values: vec![t("look.share.export.value").to_owned()],
                    control: Control::Choice,
                    dim: false,
                    pending: false,
                },
                Item::Import => Line::Row {
                    label: t("look.share.import.label").to_owned(),
                    value: t("look.share.import.value").to_owned(),
                    values: vec![t("look.share.import.value").to_owned()],
                    control: Control::Choice,
                    dim: false,
                    pending: false,
                },
                Item::Recommend => Line::Row {
                    label: t("recommend.row.label").to_owned(),
                    value: t("recommend.row.value").to_owned(),
                    values: vec![t("recommend.row.value").to_owned()],
                    control: Control::Choice,
                    dim: false,
                    pending: false,
                },
                Item::Restart => Line::Row {
                    label: t("look.restart.label").to_owned(),
                    value: t("look.restart.value").to_owned(),
                    values: vec![t("look.restart.value").to_owned()],
                    control: Control::Choice,
                    dim: false,
                    pending: false,
                },
                Item::KeyboardDriving => {
                    let on = mouse::keyboard_driving_wanted();
                    // (Never pending a restart: it applies at once, or this build does not have it.)
                    Line::Row {
                        label: t("controls.keyboard_driving.label").to_owned(),
                        value: t(if on { "menu.choice.on" } else { "menu.choice.off" }).to_owned(),
                        values: vec![t("menu.choice.off").to_owned(), t("menu.choice.on").to_owned()],
                        control: Control::Switch(on),
                        dim: false,
                        pending: false,
                    }
                }
                Item::Mod(MODS_LOCKED) => {
                    let value = (if ru { "отключено на сервере" } else { "disabled on the server" }).to_owned();
                    Line::Row {
                        label: (if ru { "Моды" } else { "Mods" }).to_owned(),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: true,
                        pending: false,
                    }
                }
                Item::Mod(i) => {
                    let keys = mods.get(i).map_or_else(
                        || (if ru { "включите моды в лаунчере" } else { "switch mods on in the launcher" }).to_owned(),
                        |m| menu::linkomods::pick_text(&m.keys).to_owned(),
                    );
                    Line::Row {
                        label: (if mods.get(i).is_some() {
                            if ru { "Клавиши" } else { "Keys" }
                        } else if ru {
                            "Нет модов"
                        } else {
                            "No mods"
                        })
                        .to_owned(),
                        value: keys.clone(),
                        values: vec![keys],
                        control: Control::Choice,
                        dim: true,
                        pending: false,
                    }
                }
                Item::ModSetting(i, j) => {
                    let st = &mods[i].settings[j];
                    let now = menu::linkomods::current(st);
                    let values: Vec<String> = st.choices.iter().map(|c| menu::linkomods::choice_text(c).to_owned()).collect();
                    let off_on = st.choices.len() == 2 && st.choices.iter().all(|c| c.value == "0" || c.value == "1");
                    Line::Row {
                        label: menu::linkomods::pick_text(&st.label).to_owned(),
                        value: values.get(now).cloned().unwrap_or_default(),
                        control: if off_on { Control::Switch(st.choices.get(now).is_some_and(|c| c.value == "1")) } else { Control::Choice },
                        values,
                        dim: false,
                        pending: false,
                    }
                }
                Item::KeyProfile => {
                    let values: Vec<String> = mouse::Profile::ALL.iter().map(|p| p.label().to_owned()).collect();
                    Line::Row {
                        label: (if ru { "Раскладка" } else { "Layout" }).to_owned(),
                        value: mouse::profile().label().to_owned(),
                        values,
                        control: Control::Choice,
                        dim: false,
                        pending: false,
                    }
                }
                Item::KeyBind(i) => {
                    let m = &mouse::CONTROLS[i];
                    let listening = menu::rebinding(s) == Some(i);
                    let value = if listening {
                        (if ru { "[ нажмите клавишу… ]" } else { "[ press a key… ]" }).to_owned()
                    } else {
                        mouse::format_binding(m.key)
                    };
                    Line::Row {
                        label: key_label(m.key).to_owned(),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: false,
                        pending: listening,
                    }
                }
                Item::KeyReset => Line::Row {
                    label: (if ru { "Сбросить все клавиши" } else { "Reset every key" }).to_owned(),
                    value: "Classic PC".to_owned(),
                    values: vec!["Classic PC".to_owned()],
                    control: Control::Choice,
                    dim: false,
                    pending: false,
                },
                Item::Lobby => {
                    let value = match &party {
                        None => (if ru { "мультиплеер не запущен" } else { "multiplayer not running" }).to_owned(),
                        Some(p) => {
                            let state = match (p.state.as_str(), ru) {
                                ("connected", true) => "в сети",
                                ("connected", false) => "online",
                                ("connecting", true) => "подключение…",
                                ("connecting", false) => "connecting…",
                                ("error", true) => "ошибка связи",
                                ("error", false) => "connection error",
                                (_, true) => "выключен",
                                (_, false) => "off",
                            };
                            let code = if p.code.is_empty() { (if ru { "без кода" } else { "no code" }).to_owned() } else { p.code.clone() };
                            format!("{code} · {state} · {}", p.players.max(1))
                        }
                    };
                    Line::Row {
                        label: (if ru { "Лобби" } else { "Lobby" }).to_owned(),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: party.is_none(),
                        pending: false,
                    }
                }
                Item::NewLobby => {
                    let values: Vec<String> = if ru {
                        vec!["закрытое (по коду)".to_owned(), "открытое (в списке)".to_owned()]
                    } else {
                        vec!["private (by code)".to_owned(), "public (listed)".to_owned()]
                    };
                    Line::Row {
                        label: (if ru { "Создать лобби" } else { "Make a lobby" }).to_owned(),
                        value: values[s.menu.look.new_pick.min(1)].clone(),
                        values,
                        control: Control::Choice,
                        dim: false,
                        pending: false,
                    }
                }
                Item::LeaveLobby => {
                    let value = (if ru { "Enter - выйти" } else { "Enter to leave" }).to_owned();
                    Line::Row {
                        label: (if ru { "Выйти из лобби" } else { "Leave the lobby" }).to_owned(),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: false,
                        pending: false,
                    }
                }
                Item::PublicRefresh => {
                    let list = menu::linkomods::public_lobbies();
                    let value = public_state(&list, ru);
                    Line::Row {
                        label: (if ru { "Открытые лобби" } else { "Public lobbies" }).to_owned(),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: false,
                        pending: list.state == "loading",
                    }
                }
                Item::Server(k) => {
                    let list = menu::linkomods::servers();
                    let srv = list.get(k);
                    let value = srv.map_or_else(String::new, |s| format!("{} · {}", s.address, s.code));
                    Line::Row {
                        label: srv.map_or_else(String::new, |s| s.name.clone()),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: false,
                        pending: false,
                    }
                }
                Item::Public(k) => {
                    let list = menu::linkomods::public_lobbies();
                    let l = list.lobbies.get(k);
                    let value = l.map_or_else(String::new, |l| {
                        let full = if l.open { if ru { "можно зайти" } else { "open" } } else if ru { "закрыто" } else { "closed" };
                        if l.max > 0 { format!("{}/{} · {full}", l.players, l.max) } else { format!("{} · {full}", l.players) }
                    });
                    Line::Row {
                        label: l.map_or_else(String::new, public_label),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: l.is_some_and(|l| !l.open),
                        pending: false,
                    }
                }
                Item::JoinCode => {
                    let value = match &s.menu.look.typing {
                        Some(code) => format!("[ {code}{} ]", "_".repeat(6 - code.chars().count().min(6))),
                        None => (if ru { "ввести код" } else { "type the code" }).to_owned(),
                    };
                    Line::Row {
                        label: (if ru { "Присоединиться по коду…" } else { "Join by code…" }).to_owned(),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: false,
                        pending: s.menu.look.typing.is_some(),
                    }
                }
                Item::JoinFriend => {
                    let open = open_friends();
                    let (value, values) = if open.is_empty() {
                        let none = (if ru { "сейчас никто не играет" } else { "nobody plays now" }).to_owned();
                        (none.clone(), vec![none])
                    } else {
                        let names: Vec<String> = open.iter().map(open_label).collect();
                        (names[s.menu.look.join_pick.min(names.len() - 1)].clone(), names)
                    };
                    Line::Row {
                        label: (if ru { "Присоединиться к другу…" } else { "Join a friend…" }).to_owned(),
                        value,
                        values,
                        control: Control::Choice,
                        dim: open.is_empty(),
                        pending: open.iter().any(|f| f.join == "asking"),
                    }
                }
                Item::InvitePick => {
                    let linked = !friends.is_empty() || menu::linkomods::friends().is_some();
                    let value = (if !linked {
                        if ru { "подключите MurCHAT в лаунчере" } else { "connect MurCHAT in the launcher" }
                    } else if ru {
                        "выбрать в MurCHAT"
                    } else {
                        "pick in MurCHAT"
                    })
                    .to_owned();
                    Line::Row {
                        label: (if ru { "Позвать через MurCHAT…" } else { "Invite through MurCHAT…" }).to_owned(),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: !linked,
                        pending: false,
                    }
                }
                Item::Member(k) => {
                    let m = party.as_ref().and_then(|p| p.members.get(k));
                    let state = m.map_or("", |m| menu::linkomods::member_state(&m.state)).to_owned();
                    Line::Row {
                        label: m.map_or_else(String::new, |m| m.name.clone()),
                        value: state.clone(),
                        values: vec![state],
                        control: Control::Choice,
                        dim: m.is_some_and(|m| m.state == "left"),
                        pending: m.is_some_and(|m| m.state == "connecting" || m.state == "lost"),
                    }
                }
                Item::InviteAll => {
                    let online = friends.iter().filter(|f| f.status != "offline").count();
                    let value = if ru { format!("в сети: {online}") } else { format!("online: {online}") };
                    Line::Row {
                        label: (if ru { "Позвать всех друзей в сети" } else { "Invite every friend online" }).to_owned(),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: online == 0,
                        pending: false,
                    }
                }
                Item::Offer(k) => {
                    let o = offers.get(k);
                    let state = o.map_or("", |o| o.state.split(':').next().unwrap_or(""));
                    let value = match (state, ru) {
                        ("missing", true) => "не скачан · скачать и включить",
                        ("missing", false) => "not downloaded · get and switch on",
                        ("off", true) => "выключен · включить",
                        ("off", false) => "off · switch on",
                        ("busy", true) => "лаунчер скачивает…",
                        ("busy", false) => "the launcher downloads it…",
                        ("failed", true) => "не скачался · ещё раз",
                        ("failed", false) => "failed · try again",
                        (_, true) => "включён · перезапустите игру",
                        (_, false) => "on · restart the game",
                    }
                    .to_owned();
                    Line::Row {
                        label: o.map_or_else(String::new, |o| o.name.clone()),
                        value: value.clone(),
                        values: vec![value],
                        control: Control::Choice,
                        dim: false,
                        pending: state == "busy" || state == "on",
                    }
                }
                Item::Friend(k) => match friends.get(k) {
                    Some(f) => {
                        let state = friend_text(f);
                        Line::Row {
                            label: f.name.clone(),
                            value: state.clone(),
                            values: vec![state],
                            control: Control::Choice,
                            dim: f.status == "offline" && f.invite.is_empty(),
                            pending: f.invite == "pending",
                        }
                    }
                    None => {
                        let code = lobby.strip_prefix("code:").unwrap_or(&lobby).to_owned();
                        let shown = if code.is_empty() { (if ru { "ещё нет" } else { "not yet" }).to_owned() } else { code };
                        Line::Row {
                            label: (if ru { "Код лобби" } else { "Lobby code" }).to_owned(),
                            value: shown.clone(),
                            values: vec![shown],
                            control: Control::Choice,
                            dim: true,
                            pending: false,
                        }
                    }
                },
                item @ (Item::Motd | Item::Rule(_) | Item::SignIn | Item::Tokens | Item::Editor | Item::SaveCharacter | Item::Keep | Item::Cancel | Item::Play | Item::RpFiles | Item::ServerPage) => {
                    let (label, value, dim, pending) = super::welcome::row(item, &account, &s.menu.look.welcome).unwrap_or_default();
                    Line::Row { label, value: value.clone(), values: vec![value], control: Control::Choice, dim, pending }
                }
                Item::Text => Line::Row {
                    label: t("look.text.label").to_owned(),
                    value: t(text_size(s).1).to_owned(),
                    values: TEXTS.iter().map(|x| t(x.1).to_owned()).collect(),
                    control: Control::Choice,
                    dim: false,
                    pending: false,
                },
                Item::Heap => {
                    let read = super::extra::heap();
                    let pending = super::extra::asked().is_some_and(|a| Some(Some(a)) != read);
                    pending_any |= pending;
                    let shown = super::extra::asked().map(Some).or(read);
                    Line::Row {
                        label: t("look.heap.label").to_owned(),
                        value: shown.map_or_else(|| t("look.heap.unknown").to_owned(), heap_name),
                        values: super::extra::HEAPS.iter().map(|&mb| heap_name(Some(mb))).collect(),
                        control: Control::Choice,
                        dim: read.is_none(),
                        pending,
                    }
                }
                Item::Start(i) => {
                    let o = &super::extra::STARTS[i];
                    let at = super::extra::selection(s, i);
                    let fixed = super::extra::fixed(i);
                    let values: Vec<String> = o.values.iter().map(|v| super::extra::name(v.1).to_owned()).collect();
                    let off_on = o.values.len() == 2 && o.values.iter().all(|v| v.1.starts_with("menu.choice.o"));
                    Line::Row {
                        label: t(&format!("look.start.{}.label", o.key)).to_owned(),
                        value: at.custom.map_or_else(|| values[at.index].clone(), |sens| sens.to_string()),
                        control: if off_on { Control::Switch(o.values[at.index].0 == "1") } else { Control::Choice },
                        values,
                        dim: fixed,
                        pending: false,
                    }
                }
                Item::See => Line::Row {
                    label: t("look.see.label").to_owned(),
                    value: format!("{} %", menu::see(s)),
                    values: menu::SEES.iter().map(|v| format!("{v} %")).collect(),
                    control: Control::Choice,
                    dim: false,
                    pending: false,
                },
                Item::Console => {
                    let chosen = menu::series_s(s);
                    let running = crate::console::current() == crate::console::Console::SeriesS;
                    let pending = chosen != running;
                    pending_any |= pending;
                    Line::Row {
                        label: t("look.console.label").to_owned(),
                        value: console_words[usize::from(chosen)].clone(),
                        values: console_words.to_vec(),
                        control: Control::Choice,
                        dim: false,
                        pending,
                    }
                }
                Item::Opt(o) => {
                    let opt = &s.opts[o];
                    let label = menu::setting_label(opt.def).to_owned();
                    match super::server_holds(opt.def).as_ref().or(opt.env.as_ref().map(|(text, _)| text)) {
                        Some(text) => Line::Row {
                            label,
                            value: text.clone(),
                            values: vec![text.clone()],
                            control: Control::Choice,
                            dim: true,
                            pending: false,
                        },
                        None => {
                            let values: Vec<String> = std::iter::once(opt.display_text(None))
                                .chain((0..opt.def.choices.len()).map(|i| opt.display_text(Some(i))))
                                .collect();
                            let texts: Vec<&str> = opt.def.choices.iter().map(|c| c.text).collect();
                            let control = match opt.wanted {
                                Some(i) if texts == ["off", "on"] => Control::Switch(i == 1),
                                _ => Control::Choice,
                            };
                            // Taken, not given to this run yet and not waiting for the title's update: at the next start.
                            let restart = opt.wanted != opt.running && opt.queued.is_none();
                            pending_any |= restart;
                            let values: Vec<String> = values.into_iter().enumerate().map(|(j, v)| with_size(s, opt, j.checked_sub(1), v)).collect();
                            let value = with_size(s, opt, opt.wanted, opt.display_text(opt.wanted));
                            Line::Row { label, value, values, control, dim: unused(s, opt), pending: restart }
                        }
                    }
                }
            });
        }
    }
    let (help_title, help_text, options, mut notes) = match list.get(at) {
        Some(&item @ (Item::Motd | Item::Rule(_) | Item::SignIn | Item::Tokens | Item::Editor | Item::SaveCharacter | Item::Keep | Item::Cancel | Item::Play | Item::RpFiles | Item::ServerPage)) => {
            let (title, text, notes) = super::welcome::help(item, &account).unwrap_or_default();
            (title, text, Vec::new(), notes)
        }
        Some(Item::Style) => (
            t("look.menu_style.label").to_owned(),
            t("look.menu_style.about").to_owned(),
            vec![(style_words[0].clone(), !menu::classic(s)), (style_words[1].clone(), menu::classic(s))],
            Vec::new(),
        ),
        Some(Item::Export) => (
            t("look.share.export.label").to_owned(),
            larp_core::i18n::format("look.share.export.about", &[&super::share::FILE_NAME]),
            Vec::new(),
            vec![t("look.share.effect").to_owned()],
        ),
        Some(Item::Import) => (
            t("look.share.import.label").to_owned(),
            t("look.share.import.about").to_owned(),
            Vec::new(),
            vec![t("look.share.effect").to_owned()],
        ),
        Some(Item::Recommend) => (
            t("recommend.row.label").to_owned(),
            t("recommend.row.about").to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(Item::Restart) => (
            t("look.restart.label").to_owned(),
            t("look.restart.about").to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(Item::KeyboardDriving) => (
            t("controls.keyboard_driving.label").to_owned(),
            t("controls.about.keyboard_driving").to_owned(),
            vec![
                (t("menu.choice.off").to_owned(), !mouse::keyboard_driving_wanted()),
                (t("menu.choice.on").to_owned(), mouse::keyboard_driving_wanted()),
            ],
            Vec::new(),
        ),
        Some(Item::Text) => (
            t("look.text.label").to_owned(),
            t("look.text.about").to_owned(),
            TEXTS.iter().map(|x| (t(x.1).to_owned(), x.0 == text_size(s).0)).collect(),
            Vec::new(),
        ),
        Some(Item::Heap) => {
            let read = super::extra::heap();
            let mut notes = vec![t("look.heap.admin").to_owned()];
            if read.is_none() {
                notes.push(t("look.heap.unknown").to_owned());
            }
            if let Some(a) = super::extra::asked() {
                notes.push(format!("\t{}", larp_core::i18n::format("look.heap.asked", &[&heap_name(Some(a))])));
            }
            (
                t("look.heap.label").to_owned(),
                t("look.heap.about").to_owned(),
                super::extra::HEAPS.iter().map(|&mb| (heap_name(Some(mb)), read == Some(Some(mb)))).collect(),
                notes,
            )
        }
        Some(&Item::Start(i)) => {
            let o = &super::extra::STARTS[i];
            let at = super::extra::selection(s, i);
            let mut notes = if super::extra::live_now(o) {
                Vec::new()
            } else {
                vec![t("look.console.next").to_owned()]
            };
            if super::extra::fixed(i) {
                notes.push(larp_core::i18n::format("look.start.fixed_by", &[&o.first.unwrap_or("")]));
            }
            (
                t(&format!("look.start.{}.label", o.key)).to_owned(),
                t(&format!("look.start.{}.about", o.key)).to_owned(),
                o.values.iter().enumerate().map(|(j, v)| (super::extra::name(v.1).to_owned(), at.selected(j))).collect(),
                notes,
            )
        }
        Some(Item::See) => (
            t("look.see.label").to_owned(),
            t("look.see.about").to_owned(),
            menu::SEES.iter().map(|&v| (format!("{v} %"), v == menu::see(s))).collect(),
            Vec::new(),
        ),
        Some(Item::Console) => {
            let chosen = menu::series_s(s);
            let running = crate::console::current() == crate::console::Console::SeriesS;
            let mut notes = vec![t("look.console.next").to_owned()];
            if menu::console_fixed() {
                notes.push(t("look.console.cli").to_owned());
            }
            notes.push(format!("\t{}", larp_core::i18n::format("menu.status.this_run", &[&console_name(running)])));
            (
                t("look.console.label").to_owned(),
                t("look.console.about").to_owned(),
                vec![(console_words[0].clone(), !chosen), (console_words[1].clone(), chosen)],
                notes,
            )
        }
        Some(&Item::Opt(o)) => {
            let opt = &s.opts[o];
            // The default named for whose it is: the game's or the layer's.
            let layer = opt.def.target.layer_default().is_some();
            let short = larp_core::i18n::text(if layer { "menu.value.default" } else { "menu.value.title" });
            let shown = opt.display_text(None);
            let whose = t(if layer { "look.default.layer_name" } else { "look.default.title_name" });
            // "Default (Larp): DLSS ...", the value known after a colon.
            let detail = shown.strip_prefix(short).map(str::trim).and_then(|d| d.strip_prefix('(')).and_then(|d| d.strip_suffix(')'));
            let default_text = match detail {
                Some(d) if !d.is_empty() => format!("{whose}: {d}"),
                _ => whose.to_owned(),
            };
            let picked = opt.wanted;
            let mut options = vec![(with_size(s, opt, None, default_text), picked.is_none())];
            options.extend(
                listed(opt.def)
                    .into_iter()
                    .filter_map(menu::pick)
                    .map(|i| (with_size(s, opt, Some(i), opt.display_text(Some(i))), picked == Some(i))),
            );
            let mut notes = Vec::new();
            if matches!(opt.def.key, "scaling_mode" | "upscaler_mode") {
                let (w, h) = output_size(s);
                notes.push(larp_core::i18n::format("look.res.output", &[&format!("{w} × {h}")]));
                if unused(s, opt) {
                    notes.push(t(if opt.def.key == "scaling_mode" { "look.res.unused_upscaler" } else { "look.res.needs_upscaler" }).to_owned());
                }
            }
            let held = super::server_holds(opt.def).is_some();
            if held {
                options.clear();
            }
            match (&opt.env, opt.def.env) {
                _ if held => notes.push(t("look.server_holds").to_owned()),
                (Some((text, _)), Some(var)) => notes.push(larp_core::i18n::format("menu.effect.env", &[&var, text])),
                _ => {
                    let when = opt.when(s.live);
                    let soon = matches!(when, When::Now | When::Reset);
                    let running = if opt.wanted != opt.running && !soon {
                        larp_core::i18n::format("menu.status.this_run", &[&opt.display_text(opt.running)])
                    } else {
                        super::ours_status(opt.def)
                    };
                    // A line after a tab: plain help under the pink note, in white.
                    notes.push(format!("{}\t{running}", super::file::when_localized(when)));
                }
            }
            if opt.env.is_none() && !held {
                // What the first value, the default, is.
                let key = if opt.def.target.layer_default().is_some() { "look.default.layer" } else { "look.default.title" };
                notes.push(format!("	{}", t(key)));
            }
            if s.manager.is_none() && opt.def.target.in_block() {
                notes.push(t("menu.status.no_hooks").to_owned());
            }
            (menu::setting_label(opt.def).to_owned(), menu::setting_about(opt.def).to_owned(), options, notes)
        }
        Some(&Item::Mod(MODS_LOCKED)) => ("Linkomods".to_owned(), menu::linkomods::locked_text().to_owned(), Vec::new(), Vec::new()),
        Some(&Item::Mod(i)) => match mods.get(i) {
            Some(m) => (
                m.name.clone(),
                menu::linkomods::pick_text(&m.keys).to_owned(),
                Vec::new(),
                vec![format!(
                    "\t{}",
                    if ru {
                        "Включён в LinkoArts Launcher. Настройки ниже пишутся в файл мода."
                    } else {
                        "Switched on in LinkoArts Launcher. The settings below go into the mod's own file."
                    }
                )],
            ),
            None => (
                "Linkomods".to_owned(),
                (if ru {
                    "Здесь моды, включённые в LinkoArts Launcher (0.6.5 и новее), по порядку: их клавиши и настройки. Сейчас ни один не включён или игра запущена не из лаунчера."
                } else {
                    "The mods switched on in LinkoArts Launcher (0.6.5 or newer), in order: their keys and settings. None is on, or the game was not started from the launcher."
                })
                .to_owned(),
                Vec::new(),
                Vec::new(),
            ),
        },
        Some(Item::KeyProfile) => (
            (if ru { "Раскладка" } else { "Layout" }).to_owned(),
            (if ru {
                "Готовая раскладка клавиш. Выбор заменяет все клавиши ниже; потом любую можно переназначить. Всё хранится в controls.ini, который лаунчер держит вне папки билда: обновление его не сбрасывает."
            } else {
                "A ready key layout. Choosing one replaces every key below; any can then be rebound. All of it is kept in controls.ini, which the launcher keeps outside the build's folder: an update does not reset it."
            })
            .to_owned(),
            mouse::Profile::ALL.iter().map(|p| (p.label().to_owned(), *p == mouse::profile())).collect(),
            Vec::new(),
        ),
        Some(&Item::KeyBind(i)) => {
            let m = &mouse::CONTROLS[i];
            (
                key_label(m.key).to_owned(),
                (if ru {
                    "Enter или клик, затем нажмите новую клавишу или кнопку мыши (средняя, 4, 5). Esc - отмена, Delete - убрать клавишу. Меняется сразу и сохраняется в controls.ini."
                } else {
                    "Enter or a click, then press the new key or mouse button (middle, 4, 5). Esc cancels, Delete clears it. Changes at once and is kept in controls.ini."
                })
                .to_owned(),
                Vec::new(),
                vec![format!("\t{}: {}", if ru { "По умолчанию" } else { "Default" }, m.default_text)],
            )
        }
        Some(Item::KeyReset) => (
            (if ru { "Сбросить все клавиши" } else { "Reset every key" }).to_owned(),
            (if ru {
                "Два нажатия Enter: все клавиши и настройки мыши вернутся к раскладке Classic PC."
            } else {
                "Enter twice: every key and the mouse settings go back to the Classic PC layout."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(Item::Lobby) => (
            (if ru { "Лобби" } else { "Lobby" }).to_owned(),
            (if ru {
                "Ваше лобби: код, связь и сколько игроков. Код можно продиктовать другу: он вводит его здесь («Присоединиться по коду») или в лаунчере (Моды → LinkoArts Online). С MurCHAT код не нужен: позовите друзей строками ниже."
            } else {
                "Your lobby: its code, the connection and how many play. A friend types the code here (Join by code) or in the launcher (Mods → LinkoArts Online). With MurCHAT no code is needed: invite friends from the rows below."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(Item::NewLobby) => (
            (if ru { "Создать лобби" } else { "Make a lobby" }).to_owned(),
            (if ru {
                "Влево/вправо - закрытое или открытое, Enter - создать. Закрытое: зайти можно по коду или по приглашению MurCHAT. Открытое: оно видно всем в списке «Открытые лобби». Игра выходит из текущего лобби и через пару секунд в новом."
            } else {
                "Left/right: private or public, Enter makes it. Private: joined by its code or a MurCHAT invite. Public: everyone sees it under Public lobbies. The game leaves the lobby it is in and is in the new one within seconds."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(Item::LeaveLobby) => (
            (if ru { "Выйти из лобби" } else { "Leave the lobby" }).to_owned(),
            (if ru {
                "Enter: игра выходит из лобби и остаётся одна, пока вы не создадите лобби или не зайдёте в другое."
            } else {
                "Enter: the game leaves the lobby and plays alone until you make a lobby or join another."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(Item::PublicRefresh) => (
            (if ru { "Открытые лобби" } else { "Public lobbies" }).to_owned(),
            (if ru {
                "Enter - спросить список открытых лобби у серверов ROCKNITE (пара секунд). Ниже - лобби: Enter - зайти. Список сам не обновляется, пока вы играете."
            } else {
                "Enter asks ROCKNITE's nodes for the public lobbies (a few seconds). Below them: Enter joins one. The list is not refreshed by itself while you play."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(&Item::Server(k)) => (
            menu::linkomods::servers().get(k).map_or_else(String::new, |s| s.name.clone()),
            (if ru {
                "Сервер LinkoArts из вашего списка (лаунчер → «Где играть?»): до 30 игроков. Enter - подключиться: игра выйдет из текущего лобби и через пару секунд будет на этом сервере."
            } else {
                "A LinkoArts server of your list (launcher → Where to play?): up to 30 players. Enter joins: the game leaves its lobby and is on this server within seconds."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(&Item::Public(k)) => {
            let list = menu::linkomods::public_lobbies();
            let l = list.lobbies.get(k);
            (
                l.map_or_else(String::new, public_label),
                (if ru {
                    "Открытое лобби. Enter - зайти: игра выйдет из текущего лобби и через пару секунд будет в этом."
                } else {
                    "A public lobby. Enter joins it: the game leaves its lobby and is in this one within seconds."
                })
                .to_owned(),
                Vec::new(),
                Vec::new(),
            )
        }
        Some(Item::JoinCode) => (
            (if ru { "Присоединиться по коду" } else { "Join by code" }).to_owned(),
            (if ru {
                "Enter или клик, затем наберите код закрытого лобби (6 букв и цифр, как его показывает хост). Enter - войти, Backspace - стереть, Esc - отмена. Игра перейдёт в это лобби за секунду. С геймпада код удобнее ввести в лаунчере (Моды → LinkoArts Online)."
            } else {
                "Enter or a click, then type the private lobby's code (6 letters and digits, as its host sees it). Enter joins, Backspace deletes, Esc cancels. The game moves to that lobby within a second. With a pad, the launcher is easier (Mods → LinkoArts Online)."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(Item::JoinFriend) => (
            (if ru { "Присоединиться к другу" } else { "Join a friend" }).to_owned(),
            (if ru {
                "Здесь те, кто сейчас играет с открытым лобби: друзья из MurCHAT и люди с ваших общих серверов MurCHAT (если они разрешают писать им). Влево/вправо - выбрать, Enter - попроситься. Лаунчер друга сразу пустит, и игра сама перейдёт в его лобби; если лобби закрыто или друг не ответил за 30 секунд - здесь будет написано."
            } else {
                "Those playing now with an open lobby: MurCHAT friends and people from your shared MurCHAT servers (if they allow messages). Left/right picks, Enter asks. The friend's launcher lets you in and the game moves to their lobby by itself; a closed lobby or no answer in 30 seconds shows here."
            })
            .to_owned(),
            Vec::new(),
            open_friends().iter().map(|f| format!("{}\t{}", f.name, menu::linkomods::friend_state(f))).collect(),
        ),
        Some(Item::InvitePick) => (
            (if ru { "Позвать через MurCHAT" } else { "Invite through MurCHAT" }).to_owned(),
            (if ru {
                "Enter или клик: поверх игры откроется MurCHAT с выбором друзей. Кого выберете, тем придёт приглашение с кнопкой «Присоединиться»; их лаунчер спросит, присоединиться ли, поставит недостающее и запустит игру в ваше лобби."
            } else {
                "Enter or a click: MurCHAT opens over the game with your friends to pick. Whoever you pick gets an invite with a Join button; their launcher asks whether to join, gets what is missing and starts the game into your lobby."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(&Item::Member(k)) => {
            let m = party.as_ref().and_then(|p| p.members.get(k));
            (
                m.map_or_else(String::new, |m| m.name.clone()),
                (if ru {
                    "Игрок лобби. В игре - его пакеты идут; подключается - он в лобби, игра ещё грузится; нет связи - пакетов нет больше 3 секунд; вышел - покинул лобби меньше минуты назад."
                } else {
                    "A player of the lobby. In the game: their packets come; joining: in the lobby, still loading; connection lost: no packet for 3 seconds; left: left the lobby less than a minute ago."
                })
                .to_owned(),
                Vec::new(),
                vec![format!("\t{}", m.map_or("", |m| menu::linkomods::member_state(&m.state)))],
            )
        }
        Some(Item::InviteAll) => (
            (if ru { "Позвать всех друзей в сети" } else { "Invite every friend online" }).to_owned(),
            (if ru {
                "Enter или клик: приглашение в MurCHAT всем друзьям в сети, кроме уже приглашённых и тех, кто уже в лобби."
            } else {
                "Enter or a click: a MurCHAT invite to every friend online, but those already invited or in the lobby."
            })
            .to_owned(),
            Vec::new(),
            Vec::new(),
        ),
        Some(&Item::Offer(k)) => {
            let o = offers.get(k);
            (
                o.map_or_else(String::new, |o| o.name.clone()),
                (if ru {
                    "Мультиплеер не скачан или выключен. Enter или клик: LinkoArts Launcher (он работает рядом с игрой) скачает мод вместе с нужным ему и включит его. Мод загружается при старте игры: когда станет «включён», перезапустите игру строкой ниже."
                } else {
                    "The multiplayer is not downloaded or off. Enter or a click: LinkoArts Launcher (running beside the game) gets the mod with what it needs and switches it on. Mods load when the game starts: once it says on, restart the game from the row below."
                })
                .to_owned(),
                Vec::new(),
                o.and_then(|o| o.state.strip_prefix("failed:")).map(|e| vec![e.to_owned()]).unwrap_or_default(),
            )
        }
        Some(&Item::Friend(k)) => match friends.get(k) {
            Some(f) => (
                f.name.clone(),
                (if ru {
                    "Enter, клик или вправо: позвать в игру через MurCHAT. У друга в MurCHAT появится приглашение с кнопкой «Присоединиться»; его лаунчер сам подключит игру к вашему лобби."
                } else {
                    "Enter, a click or right: invite to the game through MurCHAT. Your friend gets an invite with a Join button in MurCHAT; their launcher joins your lobby."
                })
                .to_owned(),
                Vec::new(),
                vec![format!("\t{}", friend_text(f))],
            ),
            None => (
                (if ru { "Код лобби" } else { "Lobby code" }).to_owned(),
                (if ru {
                    "Код вашего лобби: его можно продиктовать другу, он вводит его в лаунчере (Моды → Мультиплеер) или в игре на клавише 1. С MurCHAT код не нужен: позовите друга строкой ниже."
                } else {
                    "Your lobby's code: a friend can type it in the launcher (Mods → Multiplayer) or in the game on key 1. With MurCHAT no code is needed: invite them from a row below."
                })
                .to_owned(),
                Vec::new(),
                Vec::new(),
            ),
        },
        Some(&Item::ModSetting(i, j)) => {
            let st = &mods[i].settings[j];
            let now = menu::linkomods::current(st);
            let when = match (st.now, ru) {
                (true, true) => "Применяется сразу.",
                (true, false) => "Takes effect at once.",
                (false, true) => "Применяется со следующего запуска игры.",
                (false, false) => "Takes effect at the next start.",
            };
            (
                menu::linkomods::pick_text(&st.label).to_owned(),
                menu::linkomods::pick_text(&st.about).to_owned(),
                st.choices.iter().enumerate().map(|(k, c)| (menu::linkomods::choice_text(c).to_owned(), k == now)).collect(),
                vec![format!("{when}\t")],
            )
        }
        None => (String::new(), String::new(), Vec::new(), Vec::new()),
    };
    if tabs[tab].sections.iter().any(|s| s.title == t("look.section.untested")) {
        notes.push(format!("\t{}", t("menu.page_about.untested")));
    }
    let foot_note = match (&s.menu.look.search, &s.menu.note) {
        // LinkoArts: while searching, what is typed, and how it ends.
        (Some(q), _) => Some(larp_core::i18n::format("look.search.typing", &[&q.as_str()])),
        (None, Some(note)) => Some(note.clone()),
        (None, None) if pending_any => Some(t("look.pending_restart").to_owned()),
        (None, None) => None,
    };
    // Each listed value's index as `values_of` counts: a row of the table lists those the menu
    // does not leave out ([`menu::hidden`]).
    let option_at: Vec<usize> = match list.get(at) {
        Some(&Item::Opt(o)) => listed(s.opts[o].def),
        _ => (0..options.len()).collect(),
    };
    s.menu.look.scroll.resize(tabs.len(), 0.0);
    let layout = ListLayout::new(&lines, picked, s.menu.look.scroll[tab]);
    s.menu.look.scroll[tab] = layout.scroll;
    View {
        chinese,
        title: t("look.title").to_owned(),
        playtime: menu::playtime_line(s),
        tabs: tabs.iter().map(|t_| upper(t(t_.name), chinese)).collect(),
        tab,
        lines,
        layout,
        picked,
        help_title: upper(&help_title, chinese),
        help_text,
        options: options.into_iter().zip(option_at).map(|((text, current), n)| (n, text, current)).collect(),
        choosing: s.menu.look.choosing,
        notes,
        foot_note,
        pad: s.menu.look.pad,
        ask_reset: s.menu.look.ask_reset,
        see: menu::see(s),
        text: text_size(s).2,
        words: Words {
            options: t("look.options").to_owned(),
            buttons: [
                (upper(t("look.foot.reset_all"), chinese), 'Y'),
                (upper(t("look.foot.reset_default"), chinese), 'X'),
                (upper(t("look.foot.switch_tab"), chinese), 'T'),
                (upper(t("look.foot.select"), chinese), 'A'),
                (upper(t("look.foot.back"), chinese), 'B'),
            ],
            reset_title: upper(t("look.reset.title"), chinese),
            reset_text: t("look.reset.text").to_owned(),
            yes: upper(t("look.reset.yes"), chinese),
            no: upper(t("look.reset.no"), chinese),
        },
    }
}

fn opt_of<'a>(s: &'a State, key: &str) -> Option<&'a super::Opt> {
    s.opts.iter().find(|o| o.def.key == key)
}

/// The value an option has in the file (the environment's first), if any.
fn value_of(opt: &super::Opt) -> Option<f64> {
    match &opt.env {
        Some((_, v)) => Some(*v),
        None => opt.wanted.map(|i| opt.def.choices[i].value),
    }
}

/// The output size chosen (at the next start), else the console's default.
fn output_size(s: &State) -> (u32, u32) {
    match opt_of(s, "resolution").and_then(value_of) {
        Some(v) => larp_game::settings::size_of(v),
        None if crate::console::current() == crate::console::Console::SeriesS => (1920, 1080),
        None => (3840, 2160),
    }
}

/// Whether DLSS or FSR upscales (the default is the layer's DLSS or FSR).
fn upscaler_on(s: &State) -> bool {
    opt_of(s, "upscaler").and_then(value_of).is_none_or(|v| v != 0.0)
}

/// Whether the option does nothing as the others stand.
fn unused(s: &State, opt: &super::Opt) -> bool {
    match opt.def.key {
        "scaling_mode" => upscaler_on(s),
        "upscaler_mode" => !upscaler_on(s),
        _ => false,
    }
}

/// The render size of a value of the render scale or of the upscaler's mode,
/// after its name: "2/3 · 1280 × 720".
/// The value (as [`values_of`] counts) of the desktop's size among the Resolution option's
/// choices, if it has it.
fn desktop_choice(def: &larp_game::settings::Setting) -> Option<usize> {
    if def.key != "resolution" {
        return None;
    }
    let size = super::desktop_output()?;
    def.choices.iter().position(|c| larp_game::settings::size_of(c.value) == size).map(|i| i + 1)
}

/// An option's values in the order the menu lists them, as [`values_of`] counts them: the
/// default, then the desktop's size for the resolution, then the rest in the table's order;
/// those the menu leaves out ([`menu::hidden`]) are not listed.
fn listed(def: &larp_game::settings::Setting) -> Vec<usize> {
    listed_order(def.choices.len() + 1, desktop_choice(def), |i| menu::hidden(def, i))
}

/// [`listed`] of `n` values, `first` put after the default.
fn listed_order(n: usize, first: Option<usize>, hidden: impl Fn(usize) -> bool) -> Vec<usize> {
    let first = first.filter(|&f| f > 0 && f < n && !hidden(f));
    std::iter::once(0).chain(first).chain((1..n).filter(|&i| Some(i) != first && !hidden(i))).collect()
}

/// The value after `from` in `list` (before it, `forward` false), round; the first one if
/// `from` is not listed.
fn step_listed(list: &[usize], from: usize, forward: bool) -> usize {
    let Some(at) = list.iter().position(|&v| v == from) else {
        return list.first().copied().unwrap_or(0);
    };
    let n = list.len();
    list[if forward { (at + 1) % n } else { (at + n - 1) % n }]
}

fn with_size(s: &State, opt: &super::Opt, pick: Option<usize>, text: String) -> String {
    // The desktop's size among the resolutions: marked.
    if pick.is_some() && pick == desktop_choice(opt.def).and_then(menu::pick) {
        return format!("{text} · {}", t("look.res.desktop"));
    }
    let (w, h) = output_size(s);
    let size = match opt.def.key {
        "scaling_mode" => {
            let i = match pick {
                Some(i) => Some(i),
                None => opt.title.map(|v| v as usize),
            };
            i.and_then(|i| opt.def.choices.get(i)).and_then(|c| {
                let (a, b) = c.text.split_once('/')?;
                let (a, b): (f64, f64) = (a.parse().ok()?, b.parse().ok()?);
                Some(((w as f64 * a / b).round() as u32, (h as f64 * a / b).round() as u32))
            })
        }
        "upscaler_mode" => {
            let r = match &opt.env {
                Some((_, v)) => *v,
                None => pick.map_or(0.5, |i| opt.def.choices[i].value),
            };
            let side = |x: u32| (((x as f64 * r) / 16.0).round() as u32 * 16).max(16);
            Some((side(w), side(h)))
        }
        _ => None,
    };
    match size {
        Some((a, b)) => format!("{text} · {a} × {b}"),
        None => text,
    }
}

/// Shows the menu as it stands in the new look, from the next present on.
/// False if it cannot be (the caller shows the classic panel).
pub(super) fn show(s: &mut State) -> bool {
    if s.opts.is_empty() {
        return false;
    }
    let v = view(s);
    // A first painting here, small, tells whether GDI paints at all.
    if paint(&v, 320, 180).is_none() {
        return false;
    }
    larp_gpu::overlay::show_painted(Arc::new(move |w, h| paint(&v, w, h)));
    true
}

/// LinkoArts: the LinkoArts server's welcome page, at its top.
pub(super) fn to_server_tab(s: &mut State) {
    let tabs = tabs(s);
    if let Some(i) = tabs.iter().position(|t| t.name == "look.tab.server") {
        s.menu.look.tab = i;
        s.menu.look.row.resize(tabs.len(), 0);
        s.menu.look.row[i] = 0;
        s.menu.look.choosing = None;
    }
}

/// Friends and server people playing now with an open lobby, friends first.
fn open_friends() -> Vec<menu::linkomods::Friend> {
    let mut list: Vec<menu::linkomods::Friend> = menu::linkomods::friends()
        .map(|(f, _)| f)
        .unwrap_or_default()
        .into_iter()
        .filter(|f| f.open())
        .collect();
    list.sort_by_key(|f| !f.via.is_empty());
    list
}

/// One of [`open_friends`] in the "Join a friend" row: the name, where from, what became of it.
fn open_label(f: &menu::linkomods::Friend) -> String {
    let ru = larp_core::i18n::language() == "ru";
    let mut text = f.name.clone();
    if !f.via.is_empty() {
        text.push_str(&if ru { format!(" (с {})", f.via) } else { format!(" (from {})", f.via) });
    }
    let state = menu::linkomods::join_state(f);
    if !state.is_empty() {
        text.push_str(" - ");
        text.push_str(&state);
    }
    text
}

/// Asks to join the picked one of [`open_friends`].
/// "Make a lobby": private or public as picked.
fn new_lobby(s: &mut State) {
    let ru = larp_core::i18n::language() == "ru";
    let public = s.menu.look.new_pick == 1;
    s.menu.note = Some(match menu::linkomods::multi_command(if public { "create_public" } else { "create_private" }, &[]) {
        Ok(_) => (match (public, ru) {
            (true, true) => "Создаём открытое лобби…",
            (true, false) => "Making a public lobby…",
            (false, true) => "Создаём закрытое лобби…",
            (false, false) => "Making a private lobby…",
        })
        .to_owned(),
        Err(e) => e,
    });
}

/// A public lobby's name in the list: the start of its id, its class and region (the players
/// and whether it is open are the row's value).
fn public_label(l: &menu::linkomods::PublicLobby) -> String {
    let id: String = l.room.trim_start_matches("public::").chars().take(8).collect();
    [id.as_str(), l.class.as_str(), l.region.as_str()].iter().filter(|p| !p.is_empty()).copied().collect::<Vec<_>>().join(" · ")
}

/// The public list's row value: how many, and how fresh.
fn public_state(list: &menu::linkomods::PublicList, ru: bool) -> String {
    let (state, why) = list.state.split_once(':').unwrap_or((list.state.as_str(), ""));
    match (state, ru) {
        ("", true) => "Enter - показать".to_owned(),
        ("", false) => "Enter to show".to_owned(),
        ("loading", true) => "загрузка…".to_owned(),
        ("loading", false) => "loading…".to_owned(),
        ("error", true) => format!("ошибка: {why}"),
        ("error", false) => format!("error: {why}"),
        (_, _) => {
            let age = std::time::SystemTime::now()
                .duration_since(std::time::UNIX_EPOCH)
                .map_or(0, |d| d.as_secs())
                .saturating_sub(list.updated)
                / 60;
            let n = list.lobbies.len();
            if ru { format!("{n} · {age} мин назад · Enter - обновить") } else { format!("{n} · {age} min ago · Enter to refresh") }
        }
    }
}

fn join_friend(s: &mut State) {
    let ru = larp_core::i18n::language() == "ru";
    let open = open_friends();
    let Some(f) = open.get(s.menu.look.join_pick.min(open.len().saturating_sub(1))) else {
        return;
    };
    s.menu.note = Some(match menu::linkomods::ask_join(&f.id) {
        Ok(()) => {
            if ru {
                format!("Просимся в лобби: {}. Ответ придёт за пару секунд.", f.name)
            } else {
                format!("Asking to join {}. The answer comes in a few seconds.", f.name)
            }
        }
        Err(e) => e,
    });
}

/// The foot line while a code is typed.
fn typing_note(code: &str) -> String {
    let shown = format!("{code}{}", "_".repeat(6 - code.chars().count().min(6)));
    if larp_core::i18n::language() == "ru" {
        format!("Код лобби: {shown}  ·  Enter - войти, Backspace - стереть, Esc - отмена")
    } else {
        format!("Lobby code: {shown}  ·  Enter joins, Backspace deletes, Esc cancels")
    }
}

/// The keys newly down while a lobby code is typed (`menu::input_with_state`): letters and
/// digits (the number pad's too) up to six, Backspace, Enter to join, Esc (or a pad's B) to
/// leave. Whether the picture changed.
pub(super) fn type_keys(s: &mut State, fresh: &[u8], back: bool) -> bool {
    let ru = larp_core::i18n::language() == "ru";
    let Some(mut code) = s.menu.look.typing.take() else { return false };
    if back {
        s.menu.note = Some((if ru { "Ввод кода отменён." } else { "Code entry cancelled." }).to_owned());
        return true;
    }
    let mut changed = false;
    for &vk in fresh {
        match vk {
            0x30..=0x39 | 0x41..=0x5A if code.len() < 6 => {
                code.push(vk as char);
                changed = true;
            }
            0x60..=0x69 if code.len() < 6 => {
                code.push((b'0' + (vk - 0x60)) as char);
                changed = true;
            }
            0x08 => {
                code.pop();
                changed = true;
            }
            0x1B => {
                s.menu.note = Some((if ru { "Ввод кода отменён." } else { "Code entry cancelled." }).to_owned());
                return true;
            }
            0x0D => {
                if code.len() == 6 {
                    s.menu.note = Some(match menu::linkomods::join_code(&code) {
                        Ok(()) => {
                            if ru {
                                format!("Переходим в лобби {code}…")
                            } else {
                                format!("Moving to lobby {code}…")
                            }
                        }
                        Err(e) => e,
                    });
                    return true;
                }
                s.menu.note = Some((if ru { "Код - 6 букв и цифр." } else { "A code is 6 letters and digits." }).to_owned());
                changed = true;
            }
            _ => {}
        }
    }
    if changed && !s.menu.note.as_deref().is_some_and(|n| n.starts_with("Код - 6") || n.starts_with("A code is 6")) {
        s.menu.note = Some(typing_note(&code));
    }
    s.menu.look.typing = Some(code);
    changed
}

/// A control's name in the menu's language (`mouse::CONTROLS`' labels are English).
pub(super) fn key_label(key: &str) -> &'static str {
    let ru = larp_core::i18n::language() == "ru";
    let pair = match key {
        "move_up" => ("Вперёд / газ", "Move forward / Gas"),
        "move_down" => ("Назад / тормоз", "Move backward / Brake"),
        "move_left" => ("Влево / руль влево", "Move left / Steer left"),
        "move_right" => ("Вправо / руль вправо", "Move right / Steer right"),
        "sprint" => ("Прыжок / подтвердить (A)", "Jump / Confirm (A)"),
        "jump" => ("Ближний бой (X)", "Melee (X)"),
        "reload" => ("Присесть / назад (B)", "Crouch / Back (B)"),
        "enter_vehicle" => ("Сесть / угнать (Y)", "Enter / Hijack (Y)"),
        "interact" => ("Действие (крестовина вправо)", "Interact (D-pad Right)"),
        "weapon_wheel" => ("Колесо оружия (LB)", "Weapon wheel (LB)"),
        "cover" => ("Укрытие / след. предмет (RB)", "Cover / Next inventory (RB)"),
        "crouch" => ("Бег / гудок (LS)", "Sprint / Horn (LS)"),
        "look_behind" => ("Посмотреть назад (RS)", "Look behind (RS)"),
        "focus" => ("Фокус / особое (LS+RS)", "Focus / Special (LS+RS)"),
        "menu" => ("Пауза / меню (Start)", "Pause / Menu (Start)"),
        "view" => ("Камера / вид (Back)", "Camera / View (Back)"),
        "dpad_up" => ("Крестовина вверх (телефон)", "D-pad Up (Phone)"),
        "dpad_down" => ("Крестовина вниз", "D-pad Down"),
        "dpad_left" => ("Крестовина влево / левый поворотник", "D-pad Left / left indicator"),
        "dpad_right" => ("Крестовина вправо / правый поворотник", "D-pad Right / right indicator"),
        "shoot_key" => ("Выстрел, запасная (RT)", "Shoot fallback (RT)"),
        "aim_key" => ("Прицел, запасная (LT)", "Aim fallback (LT)"),
        "handbrake" => ("Ручной тормоз (A)", "Driving handbrake (A)"),
        "right_stick_mouse" => ("Мышь -> правый стик", "Mouse -> Right stick"),
        "walk" => ("Шагом (держать)", "Walk (hold)"),
        "horn" => ("Гудок (в машине)", "Horn (in vehicle)"),
        "radio_wheel" => ("Левый поворотник / радио (за рулём)", "Left indicator / radio (at the wheel)"),
        "headlights" => ("Фары (в машине)", "Headlights (in vehicle)"),
        "vehicle_melee" => ("Ближний бой в авто", "Vehicle melee (in vehicle)"),
        "nitrous" => ("Нитро (в машине, с газом)", "Nitrous (in vehicle, with the throttle)"),
        "left_stick_drag" => ("Головоломки: левый стик (держать)", "Puzzle drag: left stick (hold)"),
        "right_stick_drag" => ("Головоломки: правый стик", "Puzzle drag: right stick (R icon)"),
        "flight_throttle_up" => ("Полёт: газ / набор высоты", "Aircraft: throttle up / climb"),
        "flight_throttle_down" => ("Полёт: сброс газа / снижение", "Aircraft: throttle down / descend"),
        "flight_yaw_left" => ("Полёт: рыскание влево (X)", "Aircraft: yaw left (X)"),
        "flight_yaw_right" => ("Полёт: рыскание вправо (B)", "Aircraft: yaw right (B)"),
        "flight_pitch_down" => ("Полёт: вперёд (нос вниз)", "Aircraft: pitch forward (nose down)"),
        "flight_pitch_up" => ("Полёт: назад (нос вверх)", "Aircraft: pitch back (nose up)"),
        "flight_roll_left" => ("Полёт: крен влево", "Aircraft: roll left"),
        "flight_roll_right" => ("Полёт: крен вправо", "Aircraft: roll right"),
        "flight_fire" => ("Полёт: огонь (RB)", "Aircraft: fire (RB)"),
        "flight_gear" => ("Полёт: шасси (L3)", "Aircraft: landing gear (L3)"),
        _ => {
            return mouse::CONTROLS.iter().find(|c| c.key == key).map_or("", |c| c.label);
        }
    };
    if ru { pair.0 } else { pair.1 }
}

// ---------------------------------------------------------------- the mouse
//
// LinkoArts: the menu is used with the mouse as LinkoArts Launcher is. The painting leaves
// where each tab, row, arrow, value and button of the last picture is (`HITS`, as parts of the
// picture's width and height); the window's mouse messages come in as `MouseEvent`s
// (`gameinput::mouse`) and are taken at the next poll of the menu (`menu::input_with_state`).

/// What the mouse did over the window while the menu is open; positions as parts of the
/// client area's width and height.
#[derive(Clone, Copy, Debug, PartialEq)]
pub enum MouseEvent {
    Move { x: f32, y: f32 },
    Click { x: f32, y: f32 },
    /// The right (or a side) button: back, as Esc.
    Back,
    /// The wheel, in its own units (120 a notch, up positive).
    Wheel(i32),
}

/// A place of the picture the mouse can mean.
#[derive(Clone, Copy, Debug, PartialEq)]
enum Spot {
    Tab(usize),
    /// A row of the tab, by its place among the tab's rows.
    Row(usize),
    /// The arrows of a row's value.
    Left(usize),
    Right(usize),
    /// A value in the list on the right.
    Value(usize),
    /// A button of the foot, by its key (`A`, `B`, `X`, `Y`, `T`), or the tab keys (`Q`, `E`).
    Button(char),
}

static HITS: Mutex<Hits> = Mutex::new(Vec::new());
static MOUSE: Mutex<Vec<MouseEvent>> = Mutex::new(Vec::new());
/// Where the last move put the pointer (the bits of its `x` and `y`).
static POINTER: Mutex<Option<(u32, u32)>> = Mutex::new(None);

/// Queues what the mouse did for the menu's next poll.
pub fn push_mouse(ev: MouseEvent) {
    // Windows sends a move for a mouse at rest too, when a window under it is shown or changes:
    // only a move to another place is one, so a resting mouse does not take the cursor back from
    // the keys.
    if let MouseEvent::Move { x, y } = ev
        && let Ok(mut pointer) = POINTER.lock()
        && pointer.replace((x.to_bits(), y.to_bits())) == Some((x.to_bits(), y.to_bits()))
    {
        return;
    }
    if let Ok(mut q) = MOUSE.lock() {
        // Moves only matter where they end.
        if matches!(ev, MouseEvent::Move { .. })
            && let Some(last @ MouseEvent::Move { .. }) = q.last_mut()
        {
            *last = ev;
            return;
        }
        if q.len() < 64 {
            q.push(ev);
        }
    }
}

pub(super) fn take_mouse() -> Vec<MouseEvent> {
    MOUSE.lock().map(|mut q| std::mem::take(&mut *q)).unwrap_or_default()
}

/// What is at `x`, `y` of the last picture: the last thing painted there.
fn spot_at(x: f32, y: f32) -> Option<Spot> {
    let hits = HITS.lock().ok()?;
    spot_in(&hits, x, y)
}

fn spot_in(hits: &Hits, x: f32, y: f32) -> Option<Spot> {
    hits.iter().rev().find(|(r, _)| x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]).map(|(_, s)| *s)
}

/// The row of the tab shown becomes `r`. Whether it changed.
fn pick_row(s: &mut State, r: usize) -> bool {
    let tab = s.menu.look.tab;
    if s.menu.look.row.len() <= tab {
        s.menu.look.row.resize(tab + 1, 0);
    }
    let changed = s.menu.look.row[tab] != r;
    s.menu.look.row[tab] = r;
    changed
}

/// Takes `ev` in the new look. Whether the picture changed.
pub(super) fn mouse(s: &mut State, ev: MouseEvent) -> bool {
    // The chat's field is open: the mouse does nothing in a menu that is not shown.
    if s.menu.look.hud.chat_open {
        return false;
    }
    if s.menu.look.heap.open {
        return heap::mouse(s, ev);
    }
    if s.menu.look.rp.open {
        return rp::mouse(s, ev);
    }
    if s.menu.look.platform.open {
        return platform::mouse(s, ev);
    }
    if s.menu.look.greet.open {
        return greet::mouse(s, ev);
    }
    if s.menu.look.player.open {
        return player::mouse(s, ev);
    }
    let busy = s.menu.look.ask_reset;
    match ev {
        MouseEvent::Back => {
            act_on(s, BACK);
            true
        }
        MouseEvent::Wheel(d) if d != 0 => {
            act_on(s, if d > 0 { UP } else { DOWN });
            true
        }
        MouseEvent::Wheel(_) => false,
        MouseEvent::Move { x, y } => match spot_at(x, y) {
            Some(Spot::Row(r) | Spot::Left(r) | Spot::Right(r)) if !busy && s.menu.look.choosing.is_none() => pick_row(s, r),
            Some(Spot::Value(n)) if !busy && s.menu.look.choosing.is_some() => {
                let changed = s.menu.look.choosing != Some(n);
                s.menu.look.choosing = Some(n);
                changed
            }
            _ => false,
        },
        MouseEvent::Click { x, y } => {
            s.menu.look.pad = false;
            let Some(spot) = spot_at(x, y) else { return false };
            if busy {
                // The reset question: its two buttons only.
                match spot {
                    Spot::Button('A') => act_on(s, CONFIRM),
                    Spot::Button('B') => act_on(s, BACK),
                    _ => return false,
                }
                return true;
            }
            match spot {
                Spot::Tab(i) => {
                    s.menu.look.tab = i;
                    s.menu.look.choosing = None;
                }
                Spot::Row(r) => {
                    pick_row(s, r);
                    s.menu.look.choosing = None;
                    act_on(s, CONFIRM);
                }
                Spot::Left(r) | Spot::Right(r) => {
                    pick_row(s, r);
                    s.menu.look.choosing = None;
                    act_on(s, if matches!(spot, Spot::Left(_)) { LEFT } else { RIGHT });
                }
                Spot::Value(n) => {
                    let tabs = tabs(s);
                    let tab = s.menu.look.tab.min(tabs.len() - 1);
                    let list = rows(&tabs[tab]);
                    let at = s.menu.look.row.get(tab).copied().unwrap_or(0);
                    if let Some(&item) = list.get(at)
                        && values_of(s, &item).is_some_and(|(count, _)| n < count)
                    {
                        set_to(s, item, n);
                    }
                    s.menu.look.choosing = None;
                }
                Spot::Button(k) => {
                    let act = match k {
                        'A' => CONFIRM,
                        'B' => BACK,
                        'X' => RESET,
                        'Y' => RESET_ALL,
                        'T' | 'E' => NEXT_PAGE,
                        'Q' => PREV_PAGE,
                        _ => 0,
                    };
                    if act != 0 {
                        act_on(s, act);
                    }
                }
            }
            true
        }
    }
}

// ---------------------------------------------------------------- painting

type Rgb = (u8, u8, u8);

// LinkoArts: the brand's colours (the logo and the chains banner): a near-black ground, the
// logo's yellow as the accent (the names are Darner's: PINK is the accent, IVORY to LILAC the
// picked row, INK the picked row's letters on it).
const PLUM_TL: Rgb = (0x1B, 0x1B, 0x1B);
const PLUM_BL: Rgb = (0x0E, 0x0E, 0x0E);
const PLUM_TR: Rgb = (0x21, 0x1F, 0x19);
const PLUM_BR: Rgb = (0x0B, 0x0B, 0x0B);
const WHITE: Rgb = (0xFF, 0xFF, 0xFF);
const IVORY: Rgb = (0xFF, 0xD9, 0x3C);
const LILAC: Rgb = (0xE3, 0xB4, 0x1C);
const INK: Rgb = (0x12, 0x12, 0x12);
const PINK: Rgb = (0xFF, 0xD9, 0x3C);
const DIM: Rgb = (0x9C, 0x9A, 0x96);
/// The ground of a dialog over the menu.
const DIALOG: Rgb = (0x12, 0x12, 0x12);
/// The chains drawn on the window's ground, a little lighter than it.
const CHAIN: Rgb = (0x40, 0x40, 0x40);
/// How much of the output the window takes, in each direction.
const WINDOW: f32 = 0.72;
/// The brand's square logo (`бренд-LinkoArts-20.12\логотип-квадрат.png`), 128 x 128, its RGBA
/// pixels row by row: drawn left of the menu's title.
const LOGO: &[u8; 128 * 128 * 4] = include_bytes!("look/logo-128.rgba");
const LOGO_SIZE: usize = 128;

// LinkoArts Online (stage 2): LinkoArts Launcher's own tokens (`LinkoArts-Online-дизайн.md`,
// 2.0): one violet accent for the main action, the pick and the focus; green, amber and red
// only for states.
const GROUND: Rgb = (0x0C, 0x0B, 0x10);
const GLASS: Rgb = (0x1C, 0x1A, 0x22);
const FG: Rgb = (0xF4, 0xF3, 0xF6);
const ACCENT: Rgb = (0x6F, 0x4F, 0xF0);
const ACCENT_HOVER: Rgb = (0x7F, 0x61, 0xF7);
const ACCENT_FG: Rgb = (0xB8, 0xA8, 0xFF);
const FOCUS: Rgb = (0xA5, 0x91, 0xFF);
const OK: Rgb = (0x3C, 0xCF, 0x8E);
const WARN: Rgb = (0xF4, 0xB1, 0x3E);
const BAD: Rgb = (0xFF, 0x63, 0x69);
/// `fg` at 36 %: what cannot be chosen.
const FG4: Rgb = (0x5E, 0x5C, 0x66);
/// White at 11 % on the glass: a secondary button, a chip.
const FILL3: Rgb = (0x37, 0x35, 0x3D);

const TITLE_FACE: &str = "Segoe UI Semibold";
const HEAD_FACE: &str = "Segoe UI Semibold";
const BODY_FACE: &str = "Segoe UI";
/// LinkoArts: Segoe UI in italic (an RP chat's actions); the canvas makes it from [`BODY_FACE`].
const ITALIC_FACE: &str = "Segoe UI Italic";
const CHINESE_FACE: &str = "Microsoft YaHei UI";

#[repr(C)]
struct BitmapInfoHeader {
    size: u32,
    width: i32,
    height: i32,
    planes: u16,
    bit_count: u16,
    compression: u32,
    size_image: u32,
    x_pels_per_meter: i32,
    y_pels_per_meter: i32,
    clr_used: u32,
    clr_important: u32,
}

#[repr(C)]
struct BitmapInfo {
    header: BitmapInfoHeader,
    colors: [u32; 1],
}

#[repr(C)]
struct GdiSize {
    cx: i32,
    cy: i32,
}

#[link(name = "gdi32")]
unsafe extern "system" {
    fn CreateCompatibleDC(hdc: *mut c_void) -> *mut c_void;
    fn DeleteDC(hdc: *mut c_void) -> i32;
    fn CreateDIBSection(
        hdc: *mut c_void,
        info: *const BitmapInfo,
        usage: u32,
        bits: *mut *mut c_void,
        section: *mut c_void,
        offset: u32,
    ) -> *mut c_void;
    fn SelectObject(hdc: *mut c_void, object: *mut c_void) -> *mut c_void;
    fn DeleteObject(object: *mut c_void) -> i32;
    #[allow(clippy::too_many_arguments)]
    fn CreateFontW(
        height: i32,
        width: i32,
        escapement: i32,
        orientation: i32,
        weight: i32,
        italic: u32,
        underline: u32,
        strikeout: u32,
        charset: u32,
        out_precision: u32,
        clip_precision: u32,
        quality: u32,
        pitch_and_family: u32,
        face: *const u16,
    ) -> *mut c_void;
    fn SetBkMode(hdc: *mut c_void, mode: i32) -> i32;
    fn SetTextColor(hdc: *mut c_void, color: u32) -> u32;
    fn TextOutW(hdc: *mut c_void, x: i32, y: i32, text: *const u16, count: i32) -> i32;
    fn GetTextExtentPoint32W(hdc: *mut c_void, text: *const u16, count: i32, size: *mut GdiSize) -> i32;
    fn GdiFlush() -> i32;
}

const TRANSPARENT: i32 = 1;
const ANTIALIASED_QUALITY: u32 = 4;
const DEFAULT_CHARSET: u32 = 1;

type Font = (&'static str, u32, i32);

/// A DIB section to paint on: shapes into its pixels, text with GDI as it
/// comes (GDI leaves the alpha byte of the pixels it touched at 0, which
/// [`Canvas::finish`] makes solid).
struct Canvas {
    dc: *mut c_void,
    bitmap: *mut c_void,
    old: *mut c_void,
    bits: *mut u8,
    w: i32,
    h: i32,
    fonts: HashMap<Font, *mut c_void>,
    chinese: bool,
}

impl Canvas {
    fn new(w: u32, h: u32, chinese: bool) -> Option<Canvas> {
        let info = BitmapInfo {
            header: BitmapInfoHeader {
                size: size_of::<BitmapInfoHeader>() as u32,
                width: w as i32,
                height: -(h as i32),
                planes: 1,
                bit_count: 32,
                compression: 0,
                size_image: 0,
                x_pels_per_meter: 0,
                y_pels_per_meter: 0,
                clr_used: 0,
                clr_important: 0,
            },
            colors: [0],
        };
        // SAFETY: a DC and a DIB section of our own, released in `drop`.
        unsafe {
            let dc = CreateCompatibleDC(std::ptr::null_mut());
            if dc.is_null() {
                return None;
            }
            let mut bits: *mut c_void = std::ptr::null_mut();
            let bitmap = CreateDIBSection(dc, &info, 0, &mut bits, std::ptr::null_mut(), 0);
            if bitmap.is_null() || bits.is_null() {
                DeleteDC(dc);
                return None;
            }
            let old = SelectObject(dc, bitmap);
            SetBkMode(dc, TRANSPARENT);
            Some(Canvas { dc, bitmap, old, bits: bits.cast(), w: w as i32, h: h as i32, fonts: HashMap::new(), chinese })
        }
    }

    fn px(&mut self) -> &mut [u8] {
        // SAFETY: the DIB section's pixels, 4 bytes each, ours while the canvas lives; GDI's
        // drawing so far is finished first.
        unsafe {
            GdiFlush();
            std::slice::from_raw_parts_mut(self.bits, (self.w * self.h * 4) as usize)
        }
    }

    fn font(&mut self, (face, px, weight): Font) -> *mut c_void {
        let face = if self.chinese { CHINESE_FACE } else { face };
        *self.fonts.entry((face, px, weight)).or_insert_with(|| {
            let (real, italic) = if face == ITALIC_FACE { (BODY_FACE, 1) } else { (face, 0) };
            let name: Vec<u16> = real.encode_utf16().chain([0]).collect();
            // SAFETY: a font of our own, deleted in `drop`.
            unsafe { CreateFontW(-(px as i32), 0, 0, 0, weight, italic, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, name.as_ptr()) }
        })
    }

    fn width(&mut self, text: &str, font: Font) -> f32 {
        let f = self.font(font);
        let wide: Vec<u16> = text.encode_utf16().collect();
        let mut size = GdiSize { cx: 0, cy: 0 };
        // SAFETY: our DC and font; the text and size are ours.
        unsafe {
            SelectObject(self.dc, f);
            GetTextExtentPoint32W(self.dc, wide.as_ptr(), wide.len() as i32, &mut size);
        }
        size.cx as f32
    }

    /// Text at `x` with its middle at `mid`.
    fn text(&mut self, x: f32, mid: f32, text: &str, font: Font, (r, g, b): Rgb) {
        let f = self.font(font);
        let wide: Vec<u16> = text.encode_utf16().collect();
        let top = mid - font.1 as f32 * if font.0 == BODY_FACE || font.0 == ITALIC_FACE { 0.70 } else { 0.62 };
        // SAFETY: our DC and font; the text is ours.
        unsafe {
            SelectObject(self.dc, f);
            SetTextColor(self.dc, u32::from(r) | u32::from(g) << 8 | u32::from(b) << 16);
            TextOutW(self.dc, x.round() as i32, top.round() as i32, wide.as_ptr(), wide.len() as i32);
        }
    }

    fn text_right(&mut self, right: f32, mid: f32, text: &str, font: Font, rgb: Rgb) {
        let w = self.width(text, font);
        self.text(right - w, mid, text, font, rgb);
    }

    /// `text` cut with "…" to fit `room`.
    fn fitted(&mut self, text: &str, font: Font, room: f32) -> String {
        if self.width(text, font) <= room {
            return text.to_owned();
        }
        let chars: Vec<char> = text.chars().collect();
        for n in (0..chars.len()).rev() {
            let cut = chars[..n].iter().collect::<String>().trim_end().to_owned() + "…";
            if self.width(&cut, font) <= room {
                return cut;
            }
        }
        String::new()
    }

    /// `text` broken into lines no wider than `room`.
    fn wrap(&mut self, text: &str, font: Font, room: f32) -> Vec<String> {
        let mut lines = Vec::new();
        let mut line = String::new();
        let cjk = text.chars().any(|c| larp_core::i18n::char_width(c) > 1);
        let pieces: Vec<String> =
            if cjk { text.chars().map(String::from).collect() } else { text.split_whitespace().map(|w| format!("{w} ")).collect() };
        for p in pieces {
            let next = format!("{line}{p}");
            if !line.is_empty() && self.width(next.trim_end(), font) > room {
                lines.push(line.trim_end().to_owned());
                line = p;
            } else {
                line = next;
            }
        }
        if !line.trim().is_empty() {
            lines.push(line.trim_end().to_owned());
        }
        lines
    }

    /// `rgb` over pixel `(x, y)` by `a`; `solid`: the pixel becomes as solid as that much of it.
    fn put(px: &mut [u8], w: i32, h: i32, x: i32, y: i32, (r, g, b): Rgb, a: f32, solid: bool) {
        if x < 0 || y < 0 || x >= w || y >= h || a <= 0.0 {
            return;
        }
        let a = a.min(1.0);
        let i = (y * w + x) as usize * 4;
        let p = &mut px[i..i + 4];
        p[0] = mix(p[0], b, a);
        p[1] = mix(p[1], g, a);
        p[2] = mix(p[2], r, a);
        if solid {
            let old = if p[3] == 0 { 255.0 } else { f32::from(p[3]) };
            p[3] = (old + (255.0 - old) * a).round().clamp(1.0, 255.0) as u8;
        }
    }

    fn rect(&mut self, x0: f32, y0: f32, x1: f32, y1: f32, rgb: Rgb, a: f32, solid: bool) {
        let (w, h) = (self.w, self.h);
        let px = self.px();
        for y in (y0.floor() as i32).max(0)..(y1.ceil() as i32).min(h) {
            let cy = (y1.min(y as f32 + 1.0) - y0.max(y as f32)).clamp(0.0, 1.0);
            for x in (x0.floor() as i32).max(0)..(x1.ceil() as i32).min(w) {
                let cx = (x1.min(x as f32 + 1.0) - x0.max(x as f32)).clamp(0.0, 1.0);
                Self::put(px, w, h, x, y, rgb, a * cx * cy, solid);
            }
        }
    }

    fn gradient(&mut self, x0: f32, y0: f32, x1: f32, y1: f32, left: Rgb, right: Rgb) {
        let (w, h) = (self.w, self.h);
        let px = self.px();
        let span = (x1 - x0).max(1.0);
        for x in (x0.floor() as i32).max(0)..(x1.ceil() as i32).min(w) {
            let t = ((x as f32 + 0.5 - x0) / span).clamp(0.0, 1.0);
            let cx = (x1.min(x as f32 + 1.0) - x0.max(x as f32)).clamp(0.0, 1.0);
            let c = mix_rgb(left, right, t);
            for y in (y0.floor() as i32).max(0)..(y1.ceil() as i32).min(h) {
                let cy = (y1.min(y as f32 + 1.0) - y0.max(y as f32)).clamp(0.0, 1.0);
                Self::put(px, w, h, x, y, c, cx * cy, true);
            }
        }
    }

    fn outline(&mut self, x0: f32, y0: f32, x1: f32, y1: f32, t: f32, rgb: Rgb, a: f32) {
        self.rect(x0, y0, x1, y0 + t, rgb, a, true);
        self.rect(x0, y1 - t, x1, y1, rgb, a, true);
        self.rect(x0, y0 + t, x0 + t, y1 - t, rgb, a, true);
        self.rect(x1 - t, y0 + t, x1, y1 - t, rgb, a, true);
    }

    /// A shape by its signed distance (negative inside) over its box, smoothed at the edge.
    fn shape(&mut self, (x0, y0, x1, y1): (f32, f32, f32, f32), rgb: Rgb, a: f32, solid: bool, d: impl Fn(f32, f32) -> f32) {
        let (w, h) = (self.w, self.h);
        let px = self.px();
        for y in (y0.floor() as i32 - 1).max(0)..(y1.ceil() as i32 + 1).min(h) {
            for x in (x0.floor() as i32 - 1).max(0)..(x1.ceil() as i32 + 1).min(w) {
                let cover = (0.5 - d(x as f32 + 0.5, y as f32 + 0.5)).clamp(0.0, 1.0);
                if cover > 0.0 {
                    Self::put(px, w, h, x, y, rgb, a * cover, solid);
                }
            }
        }
    }

    /// A box with rounded corners, `a` of `rgb`.
    #[allow(clippy::too_many_arguments)]
    fn round_rect(&mut self, x0: f32, y0: f32, x1: f32, y1: f32, r: f32, rgb: Rgb, a: f32) {
        let (cx, cy) = ((x0 + x1) / 2.0, (y0 + y1) / 2.0);
        let (hx, hy) = ((x1 - x0) / 2.0, (y1 - y0) / 2.0);
        let r = r.min(hx).min(hy);
        self.shape((x0, y0, x1, y1), rgb, a, true, |px, py| {
            let qx = (px - cx).abs() - (hx - r);
            let qy = (py - cy).abs() - (hy - r);
            (qx.max(0.0).powi(2) + qy.max(0.0).powi(2)).sqrt() + qx.max(qy).min(0.0) - r
        });
    }

    /// The outline of [`Canvas::round_rect`], `t` thick.
    #[allow(clippy::too_many_arguments)]
    fn round_outline(&mut self, x0: f32, y0: f32, x1: f32, y1: f32, r: f32, t: f32, rgb: Rgb, a: f32) {
        let (cx, cy) = ((x0 + x1) / 2.0, (y0 + y1) / 2.0);
        let (hx, hy) = ((x1 - x0) / 2.0, (y1 - y0) / 2.0);
        let r = r.min(hx).min(hy);
        self.shape((x0, y0, x1, y1), rgb, a, true, |px, py| {
            let qx = (px - cx).abs() - (hx - r);
            let qy = (py - cy).abs() - (hy - r);
            let d = (qx.max(0.0).powi(2) + qy.max(0.0).powi(2)).sqrt() + qx.max(qy).min(0.0) - r;
            d.abs() - t / 2.0
        });
    }

    /// `src` (`side` x `side` RGBA pixels, row by row) drawn into the square from `(x0, y0)`,
    /// `size` across, sampled between its pixels, with corners of radius `r`; solid.
    fn picture(&mut self, x0: f32, y0: f32, size: f32, src: &[u8], side: usize, r: f32) {
        let (w, h) = (self.w, self.h);
        let px = self.px();
        let (cx, cy, half) = (x0 + size / 2.0, y0 + size / 2.0, size / 2.0);
        let at = |sx: usize, sy: usize, c: usize| f32::from(src[(sy * side + sx) * 4 + c]);
        for y in (y0.floor() as i32).max(0)..((y0 + size).ceil() as i32).min(h) {
            for x in (x0.floor() as i32).max(0)..((x0 + size).ceil() as i32).min(w) {
                let (fx, fy) = (x as f32 + 0.5, y as f32 + 0.5);
                let qx = (fx - cx).abs() - (half - r);
                let qy = (fy - cy).abs() - (half - r);
                let d = (qx.max(0.0).powi(2) + qy.max(0.0).powi(2)).sqrt() + qx.max(qy).min(0.0) - r;
                let cover = (0.5 - d).clamp(0.0, 1.0);
                if cover <= 0.0 {
                    continue;
                }
                // Where the pixel's middle falls in the source, between its pixels' middles.
                let u = ((fx - x0) / size * side as f32 - 0.5).clamp(0.0, side as f32 - 1.0);
                let v = ((fy - y0) / size * side as f32 - 0.5).clamp(0.0, side as f32 - 1.0);
                let (ux, vy) = (u.floor() as usize, v.floor() as usize);
                let (ux1, vy1) = ((ux + 1).min(side - 1), (vy + 1).min(side - 1));
                let (fu, fv) = (u - ux as f32, v - vy as f32);
                let sample = |c: usize| {
                    let top = at(ux, vy, c) * (1.0 - fu) + at(ux1, vy, c) * fu;
                    let bottom = at(ux, vy1, c) * (1.0 - fu) + at(ux1, vy1, c) * fu;
                    top * (1.0 - fv) + bottom * fv
                };
                let a = sample(3) / 255.0 * cover;
                let rgb = (sample(0).round() as u8, sample(1).round() as u8, sample(2).round() as u8);
                Self::put(px, w, h, x, y, rgb, a, true);
            }
        }
    }

    fn capsule(&mut self, x: f32, y: f32, w: f32, h: f32, rgb: Rgb) {
        let r = h / 2.0;
        let (ax, bx, cy) = (x + r, x + w - r, y + r);
        self.shape((x, y, x + w, y + h), rgb, 1.0, true, |px, py| {
            let qx = px.clamp(ax, bx);
            ((px - qx).powi(2) + (py - cy).powi(2)).sqrt() - r
        });
    }

    fn disc(&mut self, cx: f32, cy: f32, r: f32, rgb: Rgb) {
        self.shape((cx - r, cy - r, cx + r, cy + r), rgb, 1.0, true, |px, py| ((px - cx).powi(2) + (py - cy).powi(2)).sqrt() - r);
    }

    fn ring(&mut self, cx: f32, cy: f32, r: f32, t: f32, rgb: Rgb) {
        self.shape((cx - r - t, cy - r - t, cx + r + t, cy + r + t), rgb, 1.0, true, |px, py| {
            (((px - cx).powi(2) + (py - cy).powi(2)).sqrt() - r).abs() - t / 2.0
        });
    }

    fn line(&mut self, (ax, ay): (f32, f32), (bx, by): (f32, f32), t: f32, rgb: Rgb) {
        let (dx, dy) = (bx - ax, by - ay);
        let len2 = (dx * dx + dy * dy).max(1e-6);
        let r = t / 2.0;
        let b = (ax.min(bx) - r, ay.min(by) - r, ax.max(bx) + r, ay.max(by) + r);
        self.shape(b, rgb, 1.0, true, |px, py| {
            let s = (((px - ax) * dx + (py - ay) * dy) / len2).clamp(0.0, 1.0);
            ((px - ax - s * dx).powi(2) + (py - ay - s * dy).powi(2)).sqrt() - r
        });
    }

    /// A chevron pointing left or right, its middle at `(x, y)`, `h` high.
    fn chevron(&mut self, x: f32, y: f32, h: f32, right: bool, rgb: Rgb) {
        let w = h * 0.45 * if right { 1.0 } else { -1.0 };
        let t = (h * 0.13).max(1.4);
        self.line((x - w / 2.0, y - h / 2.0), (x + w / 2.0, y), t, rgb);
        self.line((x + w / 2.0, y), (x - w / 2.0, y + h / 2.0), t, rgb);
    }

    /// The picture as RGBA: GDI's letters (alpha left at 0) made solid.
    fn finish(mut self) -> Vec<[u8; 4]> {
        self.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]).collect()
    }
}

impl Drop for Canvas {
    fn drop(&mut self) {
        // SAFETY: objects created by `new` and `font`, deselected before deletion.
        unsafe {
            SelectObject(self.dc, self.old);
            for &f in self.fonts.values() {
                DeleteObject(f);
            }
            DeleteObject(self.bitmap);
            DeleteDC(self.dc);
        }
    }
}

fn mix(a: u8, b: u8, t: f32) -> u8 {
    (f32::from(a) + (f32::from(b) - f32::from(a)) * t).round().clamp(0.0, 255.0) as u8
}

fn mix_rgb(a: Rgb, b: Rgb, t: f32) -> Rgb {
    (mix(a.0, b.0, t), mix(a.1, b.1, t), mix(a.2, b.2, t))
}

/// The reference's measures scaled into the picture: `k` reference pixels to one, and the
/// 16:9 area's corner.
#[derive(Clone, Copy)]
struct Geo {
    k: f32,
    ox: f32,
    oy: f32,
    /// The text's own scale ([`TEXTS`]).
    text: f32,
}

impl Geo {
    fn x(&self, v: f32) -> f32 {
        self.ox + v * self.k
    }
    fn y(&self, v: f32) -> f32 {
        self.oy + v * self.k
    }
    fn s(&self, v: f32) -> f32 {
        v * self.k
    }
    fn px(&self, v: f32) -> u32 {
        (v * self.k * self.text).round().max(8.0) as u32
    }
}

/// A row's control at the right of the list, its middle at `mid`.
#[allow(clippy::too_many_arguments)]
fn draw_control(
    c: &mut Canvas,
    geo: Geo,
    control: Control,
    value: &str,
    values: &[String],
    mid: f32,
    arrow_right: f32,
    picked: bool,
    dim: bool,
    font: Font,
    label_end: f32,
    yes_no: (&str, &str),
) {
    let ink = if picked { INK } else if dim { DIM } else { WHITE };
    let chevron_h = geo.s(17.0);
    match control {
        Control::Switch(on) => {
            // The word, then the switch at the right.
            let (x, wd, ht) = (geo.x(875.0), geo.s(61.0), geo.s(28.0));
            let track = if on { if picked { INK } else { PINK } } else if picked { (0xB8, 0x92, 0x14) } else { (0x3A, 0x3A, 0x3A) };
            c.capsule(x, mid - ht / 2.0, wd, ht, track);
            let r = ht / 2.0 - geo.s(3.0);
            let cx = if on { x + wd - ht / 2.0 } else { x + ht / 2.0 };
            c.disc(cx, mid, r, if on && picked { IVORY } else if on { INK } else { WHITE });
            c.text_right(geo.x(855.0), mid, if on { yes_no.0 } else { yes_no.1 }, font, ink);
        }
        Control::Choice => {
            // As Darner's: the value, its place in the list ("1 / 4"), then both arrows at the right.
            let left = geo.x(arrow_right - 36.0);
            let right = geo.x(arrow_right);
            let at = values.iter().position(|v| v == value);
            let mut end = geo.x(855.0);
            if let (Some(i), true) = (at, values.len() > 1) {
                let count = format!("{}  /  {}", i + 1, values.len());
                c.text_right(end, mid, &count, font, ink);
                end -= c.width(&count, font) + geo.s(26.0);
            }
            let room = (end - label_end - geo.s(40.0)).max(geo.s(200.0));
            let shown = c.fitted(value, font, room);
            c.text_right(end, mid, &shown, font, ink);
            if values.len() > 1 {
                c.chevron(left, mid, chevron_h, false, ink);
                c.chevron(right, mid, chevron_h, true, ink);
            }
        }
    }
}

/// A button's word and its key at the foot, ending at `right`. Where it begins.
#[allow(clippy::too_many_arguments)]
fn foot_button(c: &mut Canvas, geo: Geo, right: f32, mid: f32, word: &str, key: char, pad: bool, px: u32) -> f32 {
    let r = geo.s(17.0) * geo.text;
    let gap = geo.s(14.0) * geo.text;
    let key_font = (HEAD_FACE, geo.px(19.0), 400);
    let boxed = |c: &mut Canvas, k: &str| {
        let kw = c.width(k, key_font);
        let key_w = kw + geo.s(22.0);
        c.outline(right - key_w, mid - r, right, mid + r, geo.s(2.0).max(1.0), WHITE, 1.0);
        c.text(right - key_w + geo.s(11.0), mid, k, key_font, WHITE);
        key_w
    };
    let key_w = if key == 'T' {
        boxed(c, if pad { "LB / RB" } else { "Q / E" })
    } else if pad {
        let cx = right - r;
        c.ring(cx, mid, r - geo.s(1.0), geo.s(2.2), WHITE);
        let k = key.to_string();
        let kf = (HEAD_FACE, geo.px(22.0), 400);
        let kw = c.width(&k, kf);
        c.text(cx - kw / 2.0, mid, &k, kf, WHITE);
        2.0 * r
    } else {
        boxed(
            c,
            match key {
                'A' => "ENTER",
                'X' => "SPACE",
                'Y' => "F",
                _ => "ESC",
            },
        )
    };
    let font = (HEAD_FACE, px, 400);
    let ww = c.width(word, font);
    let x = right - key_w - gap - ww;
    c.text(x, mid, word, font, WHITE);
    x
}

/// LinkoArts: the chains of the brand's banner on the window's ground, faint, under everything
/// and never past the window: links along three arcs of the 1920 x 1080 reference, each link a
/// ring drawn flat or edge on in turn, as a chain lies.
fn chains(c: &mut Canvas, geo: Geo) {
    // Each arc: its centre, its radius and the angles it runs between (degrees, 0 to the right,
    // clockwise as the screen's y grows).
    const ARCS: [((f32, f32), f32, f32, f32); 3] =
        [((-80.0, 1180.0), 430.0, 275.0, 345.0), ((2010.0, 1230.0), 560.0, 192.0, 262.0), ((1840.0, -140.0), 330.0, 65.0, 160.0)];
    // The window, as its ground is cut (rounded corners).
    let (x0, y0, x1, y1) = (geo.x(0.0), geo.y(0.0), geo.x(1920.0), geo.y(1080.0));
    let (wcx, wcy, whx, why, wr) = ((x0 + x1) / 2.0, (y0 + y1) / 2.0, (x1 - x0) / 2.0, (y1 - y0) / 2.0, geo.s(22.0));
    let inside = move |x: f32, y: f32| {
        let qx = (x - wcx).abs() - (whx - wr);
        let qy = (y - wcy).abs() - (why - wr);
        (qx.max(0.0).powi(2) + qy.max(0.0).powi(2)).sqrt() + qx.max(qy).min(0.0) - wr + geo.s(3.0)
    };
    let (len, wide, thick) = (geo.s(64.0), geo.s(30.0), geo.s(7.0));
    for ((cx, cy), radius, from, to) in ARCS {
        let (cx, cy, radius) = (geo.x(cx), geo.y(cy), geo.s(radius));
        // Links follow each other a little less than a link's length apart.
        let step = (len * 0.78) / radius;
        let (a0, a1) = (from.to_radians(), to.to_radians());
        let mut a = a0;
        let mut flat = true;
        while a <= a1 {
            let (px, py) = (cx + radius * a.cos(), cy + radius * a.sin());
            // Along the arc: the tangent.
            let (ux, uy) = (-a.sin(), a.cos());
            let half_w = if flat { wide / 2.0 } else { wide * 0.16 };
            let half_l = len / 2.0;
            let reach = half_l + thick;
            c.shape((px - reach, py - reach, px + reach, py + reach), CHAIN, 0.55, false, |x, y| {
                let (dx, dy) = (x - px, y - py);
                let (u, v) = (dx * ux + dy * uy, -dx * uy + dy * ux);
                let seg = (half_l - half_w).max(0.0);
                let q = (u.abs() - seg).max(0.0);
                let d = (q * q + v * v).sqrt() - half_w;
                let link = if flat { d.abs() - thick / 2.0 } else { d };
                link.max(inside(x, y))
            });
            flat = !flat;
            a += step;
        }
    }
}

/// The picture of `v` for an output `w` x `h`; what the mouse can mean in it is kept for the
/// next click (`HITS`).
fn paint(v: &View, w: u32, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let (picture, hits) = paint_with_hits(v, w, h)?;
    if let Ok(mut kept) = HITS.lock() {
        *kept = hits;
    }
    Some(picture)
}

/// Hits: where on the picture (parts of its width and height) each spot is.
type Hits = Vec<([f32; 4], Spot)>;

/// [`paint`]'s picture and its hits.
fn paint_with_hits(v: &View, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Hits)> {
    if w < 64 || h < 36 {
        return None;
    }
    let mut c = Canvas::new(w, h, v.chinese)?;
    // LinkoArts: the menu is a window in the middle of the output, the game seen around it: the
    // 1920 x 1080 reference laid out at [`WINDOW`] of the output's size.
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0) * WINDOW;
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: (h as f32 - 1080.0 * k) / 2.0, text: v.text };
    let window = (geo.x(0.0), geo.y(0.0), geo.x(1920.0), geo.y(1080.0));
    // Where each part the mouse can mean is painted, in pixels (made parts at the end).
    let mut hits: Vec<([f32; 4], Spot)> = Vec::new();
    // The window's ground: the dark gradient (darkest bottom left, lightest top right), see-through,
    // with rounded corners; nothing is painted outside it.
    {
        let alpha = 255.0 * (1.0 - f32::from(v.see) / 100.0);
        let (x0, y0, x1, y1) = window;
        let (fw, fh) = ((x1 - x0).max(1.0), (y1 - y0).max(1.0));
        let r = geo.s(22.0);
        let (cx, cy, hx, hy) = ((x0 + x1) / 2.0, (y0 + y1) / 2.0, (x1 - x0) / 2.0, (y1 - y0) / 2.0);
        let px = c.px();
        for y in 0..h as usize {
            let fy = y as f32 + 0.5;
            let t = ((fy - y0) / fh).clamp(0.0, 1.0);
            let (l, rr) = (mix_rgb(PLUM_TL, PLUM_BL, t), mix_rgb(PLUM_TR, PLUM_BR, t));
            for x in 0..w as usize {
                let fx = x as f32 + 0.5;
                let qx = (fx - cx).abs() - (hx - r);
                let qy = (fy - cy).abs() - (hy - r);
                let d = (qx.max(0.0).powi(2) + qy.max(0.0).powi(2)).sqrt() + qx.max(qy).min(0.0) - r;
                let cover = (0.5 - d).clamp(0.0, 1.0);
                let i = (y * w as usize + x) * 4;
                if cover <= 0.0 {
                    px[i..i + 4].copy_from_slice(&[0, 0, 0, 0]);
                    continue;
                }
                let col = mix_rgb(l, rr, ((fx - x0) / fw).clamp(0.0, 1.0));
                px[i..i + 4].copy_from_slice(&[col.2, col.1, col.0, (alpha * cover).round() as u8]);
            }
        }
    }
    chains(&mut c, geo);
    {
        let (x0, y0, x1, y1) = window;
        c.round_outline(x0 + 1.0, y0 + 1.0, x1 - 1.0, y1 - 1.0, geo.s(22.0), geo.s(2.0).max(1.0), PINK, 0.85);
    }
    let line_t = geo.s(1.5).max(1.0);
    let tab_font = (TITLE_FACE, geo.px(27.0), 400);
    let heading_font = (HEAD_FACE, geo.px(35.0), 400);
    let label_font = (BODY_FACE, geo.px(24.0), 400);
    let help_font = (BODY_FACE, geo.px(25.0), 400);
    let help_strong = (BODY_FACE, geo.px(25.0), 600);

    // The title and the tabs.
    // LinkoArts: the logo, then the title in its yellow.
    c.picture(geo.x(28.0), geo.y(13.0), geo.s(62.0), LOGO, LOGO_SIZE, geo.s(10.0));
    c.text(geo.x(104.0), geo.y(45.0), &v.title, (TITLE_FACE, geo.px(37.0), 400), PINK);
    if let Some(line) = &v.playtime {
        let font = (BODY_FACE, geo.px(24.0), 400);
        let x = geo.x(1884.0) - c.width(line, font);
        c.text(x, geo.y(45.0), line, font, WHITE);
    }
    // As Darner's tab bar: a narrow strip over the list's width, each tab a light see-through
    // block as wide as its name, slanted at both sides, the tab shown white with dark letters.
    // What does not fit is hidden, faded out where it begins; the strip slides so the tab shown
    // is in sight. The keys that turn the tabs at both ends.
    let (ty0, ty1) = (geo.y(77.0), geo.y(112.0));
    let tmid = (ty0 + ty1) / 2.0;
    let (key_l, key_r) = if v.pad { ("LB", "RB") } else { ("Q", "E") };
    let (room0, room1) = (geo.x(76.0), geo.x(985.0));
    let (pad_x, gap, slant, fade) = (geo.s(15.0), geo.s(6.0), geo.s(6.0), geo.s(56.0));
    let widths: Vec<f32> = v.tabs.iter().map(|n| c.width(n, tab_font) + 2.0 * pad_x).collect();
    let mut starts = Vec::with_capacity(widths.len());
    let mut x = 0.0;
    for wd in &widths {
        starts.push(x);
        x += wd + gap;
    }
    let row_len = x - gap;
    let room = room1 - room0;
    let shown_end = starts[v.tab] + widths[v.tab] + if v.tab + 1 < widths.len() { fade } else { 0.0 };
    let shift = (shown_end - room).max(0.0).min((row_len - room).max(0.0));
    // The strip's ground before the tabs: what hidden parts and the fade go back to.
    let (sx0, sx1) = (0u32, ((room1 + slant * 2.0 + geo.s(400.0)) as u32).min(w));
    let (sy0, sy1) = ((ty0.floor() as u32).saturating_sub(1), (ty1.ceil() as u32 + 1).min(h));
    let ground: Vec<[u8; 4]> = {
        let bits = c.px();
        (sy0..sy1)
            .flat_map(|y| (sx0..sx1).map(move |x| (x, y)))
            .map(|(x, y)| {
                let i = ((y * w + x) * 4) as usize;
                [bits[i], bits[i + 1], bits[i + 2], bits[i + 3]]
            })
            .collect()
    };
    for (i, name) in v.tabs.iter().enumerate() {
        let x0 = room0 + starts[i] - shift;
        let x1 = x0 + widths[i];
        if x1 <= room0 - slant || x0 >= room1 + slant {
            continue;
        }
        let active = i == v.tab;
        let (hh, s) = (ty1 - ty0, slant);
        // Both sides lean as "/": the bottom further left than the top.
        c.shape((x0 - s, ty0, x1 + s, ty1), if active { PINK } else { WHITE }, if active { 1.0 } else { 0.16 }, true, |px, py| {
            let off = s * ((py - ty0) / hh - 0.5);
            (x0 - off - px).max(px - (x1 - off)).max(ty0 - py).max(py - ty1)
        });
        let tw = c.width(name, tab_font);
        c.text(x0 + (widths[i] - tw) / 2.0, tmid, name, tab_font, if active { INK } else { DIM });
        hits.push(([x0.max(room0), ty0, x1.min(room1), ty1], Spot::Tab(i)));
    }
    // Past the ends: the ground again; just inside an end with more hidden past it, a fade to it.
    let (hidden_l, hidden_r) = (shift > 0.5, row_len - shift > room + 0.5);
    {
        let out = c.px();
        for y in sy0..sy1 {
            for x in sx0..sx1 {
                let fx = x as f32 + 0.5;
                let back = if fx < room0 || fx > room1 {
                    1.0
                } else if hidden_r && fx > room1 - fade {
                    (fx - (room1 - fade)) / fade
                } else if hidden_l && fx < room0 + fade {
                    ((room0 + fade) - fx) / fade
                } else {
                    0.0
                };
                if back > 0.0 {
                    let g = ground[((y - sy0) * (sx1 - sx0) + (x - sx0)) as usize];
                    let (i, k) = (((y * w + x) * 4) as usize, back.min(1.0));
                    for b in 0..3 {
                        out[i + b] = (f32::from(out[i + b]) * (1.0 - k) + f32::from(g[b]) * k).round() as u8;
                    }
                    // GDI's letters leave the alpha at 0: the ground's is kept.
                    out[i + 3] = g[3].max(out[i + 3]);
                }
            }
        }
    }
    let right_key = (room0 + row_len.min(room) + geo.s(35.0)).min(room1 + geo.s(35.0));
    for (kname, kx) in [(key_l, geo.x(48.0)), (key_r, right_key)] {
        let kf = (HEAD_FACE, geo.px(19.0), 700);
        let kw = c.width(kname, kf);
        let (bw, bh) = ((kw + geo.s(12.0)).max(geo.s(30.0)), geo.s(22.0));
        c.rect(kx - bw / 2.0, tmid - bh / 2.0, kx + bw / 2.0, tmid + bh / 2.0, WHITE, 0.14, true);
        c.text(kx - kw / 2.0, tmid, kname, kf, WHITE);
        let key = if kx < room0 { 'Q' } else { 'E' };
        hits.push(([kx - bw, tmid - bh, kx + bw, tmid + bh], Spot::Button(key)));
    }

    let (top, bottom) = (LIST_TOP, LIST_BOTTOM);
    let ys = &v.layout.bounds;
    let scroll = v.layout.scroll;
    let content_end = ys.last().map_or(top, |&(_, end)| end);
    let (lx0, lx1): (f32, f32) = (33.0, 970.0);
    let arrow_right = 925.0;
    let yes_no = (t("menu.choice.on"), t("menu.choice.off"));
    let mut counter = (0, 0);
    for (i, (l, &(y0, y1))) in v.lines.iter().zip(ys).enumerate() {
        if matches!(l, Line::Row { .. }) {
            counter.1 += 1;
            if i == v.picked {
                counter.0 = counter.1;
            }
        }
        let (y0, y1) = (y0 - scroll, y1 - scroll);
        if y0 < top - 0.5 || y1 > bottom + 0.5 {
            continue;
        }
        // A heading is not left at the foot without its first row.
        if matches!(l, Line::Heading(_)) && ys.get(i + 1).is_some_and(|&(_, next)| next - scroll > bottom + 0.5) {
            continue;
        }
        let mid = geo.y((y0 + y1) / 2.0);
        match l {
            Line::Heading(title) => c.text(geo.x(lx0), geo.y(y0 + 35.0), title, heading_font, WHITE),
            Line::Row { label, value, values, control, dim, pending } => {
                let picked = i == v.picked;
                let ink = if picked { INK } else if *dim { DIM } else { WHITE };
                if picked {
                    c.gradient(geo.x(lx0), geo.y(y0 + 2.0), geo.x(lx1), geo.y(y1 - 2.0), IVORY, LILAC);
                } else {
                    c.rect(geo.x(lx0), geo.y(y1) - line_t, geo.x(950.0), geo.y(y1), WHITE, 0.18, false);
                }
                if *pending {
                    c.disc(geo.x(lx0 + 7.0), mid, geo.s(3.5), PINK);
                }
                let label = c.fitted(label, label_font, geo.s(520.0));
                c.text(geo.x(lx0 + 16.0), mid, &label, label_font, ink);
                let label_end = geo.x(lx0 + 16.0) + c.width(&label, label_font);
                draw_control(&mut c, geo, *control, value, values, mid, arrow_right, picked, *dim, label_font, label_end, yes_no);
                let row = counter.1 - 1;
                hits.push(([geo.x(lx0), geo.y(y0), geo.x(lx1), geo.y(y1)], Spot::Row(row)));
                if matches!(control, Control::Choice) && values.len() > 1 {
                    let (half, tall) = (geo.s(22.0), geo.s(30.0));
                    let (left, right) = (geo.x(arrow_right - 36.0), geo.x(arrow_right));
                    hits.push(([left - half, mid - tall, left + half * 0.6, mid + tall], Spot::Left(row)));
                    hits.push(([right - half * 0.6, mid - tall, right + half, mid + tall], Spot::Right(row)));
                }
            }
        }
    }
    // Where the row picked is in the list, under it at the left: "17 / 24".
    if counter.0 > 0 {
        let (cf, cy) = ((BODY_FACE, geo.px(23.0), 400), geo.y(879.0));
        let here = counter.0.to_string();
        let rest = format!("  /  {}", counter.1);
        c.text(geo.x(lx0), cy, &here, cf, WHITE);
        let hw = c.width(&here, cf);
        c.text(geo.x(lx0) + hw, cy, &rest, cf, DIM);
    }
    // More above or below: a thin light bar at the list's right, as long as the part shown.
    let total = content_end - top;
    if total > bottom - top + 0.5 {
        let (bx0, bx1) = (geo.x(978.0), geo.x(985.0));
        let shown = (bottom - top) / total;
        let t0 = top + (bottom - top) * (scroll / total);
        let t1 = (t0 + (bottom - top) * shown).min(bottom);
        c.rect(bx0, geo.y(t0), bx1, geo.y(t1), WHITE, 0.3, true);
    }

    // The help on the right: the title level with the first heading, a pink line under it,
    // then the text 39 a line.
    let (hx0, hx1): (f32, f32) = (1182.0, 1869.0);
    let mut hy = top;
    c.text(geo.x(hx0), geo.y(hy + 35.0), &v.help_title, heading_font, WHITE);
    c.rect(geo.x(hx0), geo.y(hy + 63.0), geo.x(hx1), geo.y(hy + 63.0) + line_t, PINK, 0.9, true);
    hy += 109.0;
    let step = 39.0;
    for l in c.wrap(&v.help_text, help_font, geo.s(hx1 - hx0)) {
        c.text(geo.x(hx0), geo.y(hy), &l, help_font, WHITE);
        hy += step;
    }
    if v.options.len() > 1 {
        hy += 18.0;
        c.text(geo.x(hx0), geo.y(hy), &v.words.options, help_strong, WHITE);
        hy += 40.0;
        for &(n, ref o, current) in &v.options {
            if hy > 960.0 {
                break;
            }
            if v.choosing == Some(n) {
                c.rect(geo.x(hx0), geo.y(hy - 19.0), geo.x(hx1), geo.y(hy + 19.0), WHITE, 0.25, true);
                c.rect(geo.x(hx0), geo.y(hy - 19.0), geo.x(hx0 + 6.0), geo.y(hy + 19.0), PINK, 0.9, true);
            }
            c.text(geo.x(hx0 + 26.0), geo.y(hy), o, if current { help_strong } else { help_font }, if current { IVORY } else { WHITE });
            hits.push(([geo.x(hx0), geo.y(hy - 19.0), geo.x(hx1), geo.y(hy + 19.0)], Spot::Value(n)));
            hy += 38.0;
        }
    }
    if !v.notes.is_empty() {
        hy += 18.0;
        for note in &v.notes {
            // A line after a tab: plain help under the pink warning, in white.
            let (warn, plain) = note.split_once('\t').unwrap_or((note.as_str(), ""));
            for (part, ink, f) in [(warn, PINK, (BODY_FACE, geo.px(23.0), 400)), (plain, WHITE, help_font)] {
                for l in c.wrap(part, f, geo.s(hx1 - hx0)) {
                    if hy > 990.0 {
                        break;
                    }
                    c.text(geo.x(hx0), geo.y(hy), &l, f, ink);
                    hy += step;
                }
            }
        }
    }

    // The foot: what the menu says, and the buttons.
    let foot_mid = geo.y(1036.0);
    let foot_px = geo.px(30.0);
    let mut right = geo.x(1884.0);
    for (word, key) in v.words.buttons.iter().rev() {
        let end = right;
        right = foot_button(&mut c, geo, right, foot_mid, word, *key, v.pad, foot_px);
        hits.push(([right - geo.s(8.0), foot_mid - geo.s(26.0), end + geo.s(8.0), foot_mid + geo.s(26.0)], Spot::Button(*key)));
        right -= geo.s(36.0);
    }
    if let Some(note) = &v.foot_note {
        let f = (BODY_FACE, geo.px(24.0), 400);
        let beside = right - geo.x(33.0);
        let (mid, room) = if c.width(note, f) <= beside { (foot_mid, beside) } else { (geo.y(990.0), geo.s(1851.0)) };
        let note = c.fitted(note, f, room);
        c.text(geo.x(33.0), mid, &note, f, PINK);
    }

    // Reset the tab? Over all of it.
    if v.ask_reset {
        c.round_rect(window.0, window.1, window.2, window.3, geo.s(22.0), DIALOG, 1.0);
        let big = (HEAD_FACE, geo.px(80.0), 400);
        let mut yy = 448.0;
        for l in c.wrap(&v.words.reset_title, big, geo.s(900.0)) {
            c.text(geo.x(480.0), geo.y(yy), &l, big, WHITE);
            yy += 86.0;
        }
        let ly = yy - 86.0 + 53.0;
        c.gradient(geo.x(480.0), geo.y(ly), geo.x(1130.0), geo.y(ly) + geo.s(2.0).max(1.0), PINK, mix_rgb(PINK, DIALOG, 0.8));
        let mut ty = ly + 45.0;
        for l in c.wrap(&v.words.reset_text, help_font, geo.s(620.0)) {
            c.text(geo.x(480.0), geo.y(ty), &l, help_font, WHITE);
            ty += 39.0;
        }
        hits.clear();
        let mut right = geo.x(1884.0);
        let end = right;
        right = foot_button(&mut c, geo, right, foot_mid, &v.words.no, 'B', v.pad, foot_px);
        hits.push(([right - geo.s(8.0), foot_mid - geo.s(26.0), end + geo.s(8.0), foot_mid + geo.s(26.0)], Spot::Button('B')));
        right -= geo.s(36.0);
        let end = right;
        let start = foot_button(&mut c, geo, right, foot_mid, &v.words.yes, 'A', v.pad, foot_px);
        hits.push(([start - geo.s(8.0), foot_mid - geo.s(26.0), end + geo.s(8.0), foot_mid + geo.s(26.0)], Spot::Button('A')));
    }
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, s)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], s)).collect();
    // The canvas takes a pixel GDI left at alpha 0 for a letter and makes it solid: outside the
    // window everything is cleared again, and the corners are cut.
    let mut px = c.finish();
    cut_to_window(&mut px, w, h, window, geo.s(22.0));
    Some(((w, h, px), hits))
}

/// Clears what lies outside the window `(x0, y0, x1, y1)` with corners of radius `r`, and fades
/// its edge.
fn cut_to_window(px: &mut [[u8; 4]], w: u32, h: u32, (x0, y0, x1, y1): (f32, f32, f32, f32), r: f32) {
    let (cx, cy, hx, hy) = ((x0 + x1) / 2.0, (y0 + y1) / 2.0, (x1 - x0) / 2.0, (y1 - y0) / 2.0);
    for y in 0..h as usize {
        let fy = y as f32 + 0.5;
        for x in 0..w as usize {
            let fx = x as f32 + 0.5;
            let qx = (fx - cx).abs() - (hx - r);
            let qy = (fy - cy).abs() - (hy - r);
            let d = (qx.max(0.0).powi(2) + qy.max(0.0).powi(2)).sqrt() + qx.max(qy).min(0.0) - r;
            let cover = (0.5 - d).clamp(0.0, 1.0);
            let p = &mut px[y * w as usize + x];
            if cover <= 0.0 {
                *p = [0, 0, 0, 0];
            } else if cover < 1.0 {
                p[3] = (f32::from(p[3]) * cover).round() as u8;
            }
        }
    }
}

#[cfg(test)]
pub(super) mod tests {
    use super::*;

    #[test]
    fn untested_tabs() {
        assert_eq!(untested_tab("shadow_soft_shadows"), 1);
        assert_eq!(untested_tab("rt_local_shadows"), 1);
        assert_eq!(untested_tab("water_quality"), 3);
        assert_eq!(untested_tab("texture_distance_hd_models"), 2);
        assert_eq!(untested_tab("object_detail_distance"), 2);
        assert_eq!(untested_tab("lighting_quality"), 0);
    }

    /// The entry, the leaving, another server, the line dropped: «Плотность трафика» is the RP
    /// server's while the mod holds its share, shown and not to be changed, and the player's own
    /// again after, as it was in the file (0 % and 150 % too).
    #[test]
    fn the_traffic_row_is_the_rp_servers_while_it_holds_the_share() {
        let _g = super::super::test_globals();
        let dir = std::env::temp_dir().join(format!("larp-traffic-row-{}", std::process::id()));
        std::fs::create_dir_all(&dir).unwrap();
        let mut s = State {
            path: dir.join("settings.ini"),
            file: super::super::file::File::parse(""),
            opts: larp_game::settings::SETTINGS.iter().map(|def| super::super::Opt { def, wanted: None, running: None, queued: None, title: None, env: None }).collect(),
            menu: menu::Menu::default(),
            manager: None,
            live: false,
            applied: false,
        };
        let o = s.opts.iter().position(|o| o.def.key == "traffic_density").unwrap();
        let item = Item::Opt(o);
        let choices = s.opts[o].def.choices;
        let (tab, at) = tabs(&s).iter().enumerate().find_map(|(t, x)| rows(x).iter().position(|i| *i == item).map(|r| (t, r))).unwrap();
        s.menu.look.row = vec![0; tabs(&s).len()];
        (s.menu.look.tab, s.menu.look.row[tab]) = (tab, at);
        let row = |s: &mut State| {
            let label = menu::setting_label(s.opts[o].def).to_owned();
            let v = view(s);
            let shown = v.lines.iter().find_map(|l| match l {
                Line::Row { label: l, value, dim, .. } if *l == label => Some((value.clone(), *dim)),
                _ => None,
            });
            (shown.unwrap(), v.notes.iter().any(|n| n == t("look.server_holds")), v.options.len())
        };
        let status = |state: &str, keys: &str| menu::linkomods::tests_parse(&format!("state={state}\n[account]\nserver=RP\n[rp]\npassport=123456\n{keys}"));
        let ten = status("connected", "traffic_pct=10\n");
        for own in ["0%", "150%"] {
            let pick = choices.iter().position(|c| c.text == own);
            s.opts[o].wanted = pick;
            // What holds: a server that says a share. Then: an older server, another that says
            // none, the line dropped, no status at all, solo.
            for (after, l) in [("older", Some(status("connected", ""))), ("nonsense", Some(status("connected", "traffic_pct=400\n"))), ("dropped", Some(status("connecting", "traffic_pct=10\n"))), ("none", None), ("solo", Some(menu::linkomods::tests_parse("state=off\n")))] {
                super::super::welcome::hold_traffic(Some(&ten));
                assert_eq!(crate::population::server_traffic(), Some(10));
                assert_eq!(row(&mut s), (("10%".to_owned(), true), true, 0), "{own}");
                assert_eq!(values_of(&s, &item), None, "no list of values opens");
                for act in [RIGHT, LEFT, CONFIRM, RESET] {
                    s.menu.note = None;
                    act_on(&mut s, act);
                    assert_eq!((s.opts[o].wanted, s.menu.note.as_deref()), (pick, Some(t("look.server_holds"))), "{act}");
                }
                set_to(&mut s, item, 3);
                assert_eq!(s.opts[o].wanted, pick, "nor by the mouse");
                super::super::welcome::hold_traffic(l.as_ref());
                assert_eq!(crate::population::server_traffic(), None, "{after}");
                let ((value, dim), note, options) = row(&mut s);
                assert!(value == own && !dim && !note && options == choices.len() + 1, "{after}: {value}");
                assert_eq!(values_of(&s, &item), Some((choices.len() + 1, menu::index(pick))));
            }
        }
        // From one RP server to another with a share of its own.
        super::super::welcome::hold_traffic(Some(&ten));
        super::super::welcome::hold_traffic(Some(&status("connected", "traffic_pct=0\n")));
        assert_eq!(row(&mut s).0, ("0%".to_owned(), true));
        super::super::welcome::hold_traffic(None);
        assert!(!s.path.exists(), "settings.ini was never written");
        let _ = std::fs::remove_dir_all(&dir);
    }

    // The input store initializes once per process. Run the named test again
    // with its own controls file and known environment defaults.
    pub(in crate::settings) fn with_controls(ini: &[u8], check: impl FnOnce(&mut State, &std::path::Path)) {
        const CHILD: &str = "LARP_TEST_F10_CONTROLS_CHILD";
        let thread = std::thread::current();
        let test = thread.name().expect("named test");
        let name = test.rsplit("::").next().unwrap();
        let scratch = |pid| std::env::temp_dir().join(format!("larp-{name}-{pid}"));
        if std::env::var_os(CHILD).is_none() {
            let dir = scratch(std::process::id());
            std::fs::create_dir_all(&dir).unwrap();
            let path = dir.join("controls.ini");
            std::fs::write(&path, ini).unwrap();
            let result = std::process::Command::new(std::env::current_exe().unwrap())
                .args(["--exact", test, "--nocapture"])
                .env(CHILD, std::process::id().to_string())
                .env("LARP_CONTROLS_INI", &path)
                .env("LARP_MOUSE_SENS", "0.75")
                .env("LARP_MOUSE_INVERT_Y", "1")
                .env("LARP_WHEEL_SCROLL_INVERT", "1")
                .env("LARP_VEHICLE_AUTO_CENTER", "0")
                .output().unwrap();
            let _ = std::fs::remove_dir_all(dir);
            assert!(result.status.success(), "{}", String::from_utf8_lossy(&result.stderr));
            assert!(String::from_utf8_lossy(&result.stdout).contains("1 passed"));
            return;
        }
        let parent: u32 = std::env::var(CHILD).unwrap().parse().unwrap();
        let path = scratch(parent).join("controls.ini");
        assert_eq!(mouse::controls_path(), path);
        let mut s = State {
            path: path.with_extension("settings.ini"),
            file: super::super::file::File::parse(""),
            opts: Vec::new(), menu: menu::Menu::default(), manager: None, live: false, applied: false,
        };
        check(&mut s, &path);
    }

    #[test]
    fn f10_controls_survive_a_key_rebind() {
        use super::super::extra::{STARTS, selection, start};
        let untouched = "; Caméra\r\nfocus = F\r\n";
        let ini = format!("{untouched}profile = custom\r\njump = E\r\nsensitivity = 1.48\r\ninvert_y = off\r\nwheel_invert = off\r\nvehicle_auto_center = on\r\n");
        let mut bytes = vec![0xff, 0xfe];
        bytes.extend(ini.encode_utf16().flat_map(u16::to_le_bytes));
        with_controls(&bytes, |s, path| {
            let sens = start("sensitivity").unwrap();
            let before = selection(s, sens);
            assert_eq!(before.custom, Some(1.48));
            assert_eq!(STARTS[sens].values[before.index].0, "1.5");
            assert!(!before.selected(before.index));
            set_to(s, Item::Start(sens), before.index);
            assert_eq!(mouse::look_sensitivity(), 1.5);
            assert!(selection(s, sens).selected(before.index));
            let one = STARTS[sens].values.iter().position(|&(v, _)| v == "1").unwrap();
            set_to(s, Item::Start(sens), one);
            assert_eq!(mouse::look_sensitivity(), 1.0);
            assert!(selection(s, sens).selected(one));
            // The first F10 save converts the UTF-16 fixture to UTF-8.
            assert!(std::fs::read_to_string(path).unwrap().starts_with(untouched));
            for key in ["invert_y", "wheel_invert", "vehicle_auto_center"] {
                assert!(selection(s, start(key).unwrap()).selected(0), "{key} from controls.ini");
            }
            for (key, value) in [("sensitivity", "2"), ("invert_y", "1"), ("wheel_invert", "1"), ("vehicle_auto_center", "auto")] {
                let i = start(key).unwrap();
                let choice = STARTS[i].values.iter().position(|&(v, _)| v == value).unwrap();
                set_to(s, Item::Start(i), choice);
                assert!(selection(s, i).selected(choice), "{key}");
            }
            mouse::rebind_control("jump", b'Q').unwrap();
            let after = std::fs::read_to_string(path).unwrap();
            assert!(after.starts_with(untouched));
            for line in ["jump = Q", "sensitivity = 2.00", "invert_y = 1", "wheel_invert = 1", "vehicle_auto_center = auto"] {
                assert!(after.lines().any(|l| l == line), "{line} missing from {after}");
            }
        });
    }

    #[test]
    fn f10_reads_effective_values_and_updates_the_first_key_after_a_bom() {
        use super::super::extra::{STARTS, selection, start};
        let ini = "\u{FEFF}sensitivity = 2\r\nprofile = custom\r\ninvert_y = 1\r\nINVERT_Y = 0\r\nwheel_invert = 0\r\nwheel_invert =\r\n";
        with_controls(ini.as_bytes(), |s, path| {
            for (key, value) in [("sensitivity", "2"), ("invert_y", "0"), ("wheel_invert", "0"), ("vehicle_auto_center", "0")] {
                let i = start(key).unwrap();
                let choice = STARTS[i].values.iter().position(|&(v, _)| v == value).unwrap();
                assert!(selection(s, i).selected(choice), "{key}");
            }
            let i = start("sensitivity").unwrap();
            let choice = STARTS[i].values.iter().position(|&(v, _)| v == "3").unwrap();
            set_to(s, Item::Start(i), choice);
            let saved = std::fs::read_to_string(path).unwrap();
            assert_eq!(saved.lines().next(), Some("\u{FEFF}sensitivity = 3.00"));
            assert_eq!(saved.matches("sensitivity =").count(), 1);
        });
    }

    #[test]
    fn f10_can_override_all_four_environment_defaults() {
        use super::super::extra::{STARTS, selection, start};
        with_controls(b"profile = custom\r\njump = E\r\n", |s, path| {
            for (key, initial, edit, saved) in [
                ("sensitivity", "0.75", "2", "2.00"),
                ("invert_y", "1", "0", "0"),
                ("wheel_invert", "1", "0", "0"),
                ("vehicle_auto_center", "0", "auto", "auto"),
            ] {
                let i = start(key).unwrap();
                let values = STARTS[i].values;
                let index = |value: &str| values.iter().position(|&(v, _)| v == value).unwrap();
                assert_eq!(values_of(s, &Item::Start(i)), Some((values.len(), index(initial))), "{key}");
                set_to(s, Item::Start(i), index(edit));
                assert!(selection(s, i).selected(index(edit)), "{key}");
                let text = std::fs::read_to_string(path).unwrap();
                let line = format!("{key} = {saved}");
                assert!(text.lines().any(|l| l == line), "{line} missing from {text}");
            }
        });
    }

    /// Every option of the table is a row of the new look, in one tab and once, but the one
    /// given at the launch alone (the output size): the rows this table has and LinkoArts' had
    /// not are reachable like any other.
    #[test]
    fn every_option_read_from_the_file_is_in_one_tab_once() {
        use larp_game::settings::SETTINGS;
        let s = State {
            path: std::path::PathBuf::new(),
            file: super::super::file::File::parse(""),
            opts: SETTINGS
                .iter()
                .map(|def| super::super::Opt { def, wanted: None, running: None, queued: None, title: None, env: None })
                .collect(),
            menu: menu::Menu::default(),
            manager: None,
            live: false,
            applied: false,
        };
        let mut seen = vec![0usize; s.opts.len()];
        for tab in tabs(&s) {
            for item in tab.sections.iter().flat_map(|section| section.items.iter()) {
                if let Item::Opt(o) = item {
                    seen[*o] += 1;
                }
            }
        }
        for (o, opt) in s.opts.iter().enumerate() {
            let shown = !opt.def.at_launch() && larp_game::settings::in_menu(opt.def.key);
            assert_eq!(seen[o], usize::from(shown), "{}", opt.def.key);
        }
    }

    /// Every key the layout names is a row there is: an option of the table, shown on the
    /// tested page and not given at the launch alone, or a start option (`+`), or one of the
    /// menu's own rows (`*`). A key of neither would be passed over without a word.
    #[test]
    fn every_key_of_the_layout_is_a_row_there_is() {
        use larp_game::settings::SETTINGS;
        for key in LAYOUT.iter().flat_map(|(_, sections)| sections.iter()).flat_map(|(_, keys)| keys.iter()) {
            if key.starts_with('*') {
                continue;
            }
            if let Some(start) = key.strip_prefix('+') {
                assert!(super::super::extra::start(start).is_some(), "{key} is no start option");
                continue;
            }
            let def = SETTINGS.iter().find(|s| s.key == *key).unwrap_or_else(|| panic!("{key} is no option"));
            assert!(def.page == Page::Picture && !def.at_launch(), "{key} is no row of the tested page");
        }
    }

    #[test]
    fn the_display_tab_has_the_hdr_and_screen_effect_rows_and_each_is_an_option() {
        let display = LAYOUT.iter().find(|(tab, _)| *tab == "look.tab.display").expect("display tab");
        let section = |title: &str| display.1.iter().find(|(t, _)| *t == title).map(|(_, keys)| *keys);
        // (The table's keys here: the peak, brightness and black level rows of its HDR, and
        // its screen effects.)
        assert_eq!(
            section("look.section.hdr"),
            Some(&["hdr", "hdr_paper_white", "hdr_peak_brightness", "hdr_brightness", "hdr_black_level"][..])
        );
        assert_eq!(
            section("look.section.effects"),
            Some(&["vignette", "aim_vignette", "dark_edges", "depth_of_field", "heat_haze"][..])
        );
        for key in [
            "hdr",
            "hdr_paper_white",
            "hdr_peak_brightness",
            "hdr_brightness",
            "hdr_black_level",
            "vignette",
            "aim_vignette",
            "dark_edges",
            "depth_of_field",
            "heat_haze",
            "motion_blur",
        ] {
            assert!(larp_game::settings::SETTINGS.iter().any(|s| s.key == key), "{key} is no option");
            assert!(
                LAYOUT.iter().flat_map(|(_, sections)| sections.iter()).any(|(_, keys)| keys.contains(&key)),
                "{key} has no row"
            );
        }
    }

    #[test]
    fn the_display_tab_has_the_rain_fix_row_and_it_is_an_option() {
        let display = LAYOUT.iter().find(|(tab, _)| *tab == "look.tab.display").expect("display tab");
        let section = display.1.iter().find(|(title, _)| *title == "look.section.weather").map(|(_, keys)| *keys);
        assert_eq!(section, Some(&["rain_fix"][..]));
        assert!(larp_game::settings::SETTINGS.iter().any(|s| s.key == "rain_fix"), "rain_fix is no option");
        // Its strings are in the catalog (every locale has every English key: `larp_core::i18n`).
        for key in ["look.section.weather", "setting.rain_fix.label", "setting.rain_fix.about"] {
            assert_ne!(larp_core::i18n::text(key), key, "{key} has no text");
        }
    }

    #[test]
    fn controls_tab_includes_keyboard_driving_toggle() {
        let controls = LAYOUT
            .iter()
            .find(|(tab, _)| *tab == "look.tab.controls")
            .expect("controls tab");
        assert!(
            controls
                .1
                .iter()
                .any(|(_, items)| items.contains(&"*keyboard_driving"))
        );
    }

    fn row(label: &str, control: Control) -> Line {
        Line::Row {
            label: label.into(),
            value: "b".into(),
            values: vec!["a".into(), "b".into()],
            control,
            dim: false,
            pending: true,
        }
    }

    fn sample(ask_reset: bool) -> View {
        let lines = vec![Line::Heading("H".into()), row("one", Control::Choice), row("two", Control::Switch(true))];
        View {
            layout: ListLayout::new(&lines, 1, 0.0),
            chinese: false,
            title: "LARP SETTINGS".into(),
            playtime: Some("Session 0:15   Total 2:30".into()),
            tabs: (0..7).map(|i| format!("TAB NUMBER {i}")).collect(),
            tab: 5,
            lines,
            picked: 1,
            help_title: "T".into(),
            help_text: "some help text that wraps".into(),
            options: vec![(0, "a".into(), true), (1, "b".into(), false)],
            choosing: None,
            notes: vec!["note\tplain".into()],
            foot_note: Some("pending".into()),
            pad: false,
            ask_reset,
            see: 20,
            text: 1.0,
            words: Words {
                options: "Options".into(),
                buttons: [('Y', "RESET ALL"), ('X', "RESET"), ('T', "TAB"), ('A', "SELECT"), ('B', "BACK")].map(|(k, w)| (w.to_owned(), k)),
                reset_title: "RESET?".into(),
                reset_text: "text".into(),
                yes: "YES".into(),
                no: "NO".into(),
            },
        }
    }

    #[test]
    fn moving_up_from_the_bottom_moves_the_highlight_inside_the_list() {
        use crate::settings::{Opt, SETTINGS, file};
        let mut state = State {
            path: Default::default(),
            file: file::File::parse(""),
            opts: SETTINGS.iter().map(|def| Opt {
                def, wanted: None, running: None, queued: None, title: None, env: None,
            }).collect(),
            menu: Default::default(),
            manager: None,
            live: false,
            applied: false,
        };
        // Up on the first Display option wraps to the last one.
        act_on(&mut state, UP);
        let last = view(&mut state);
        assert_eq!(last.layout.bounds[last.picked].1 - last.layout.scroll, LIST_BOTTOM);
        act_on(&mut state, UP);
        let up = view(&mut state);
        assert!(up.picked < last.picked);
        assert_eq!(up.layout.scroll, last.layout.scroll);
        assert!(up.layout.bounds[up.picked].1 - up.layout.scroll < LIST_BOTTOM);

        act_on(&mut state, NEXT_PAGE);
        assert_eq!(view(&mut state).layout.scroll, 0.0);
        act_on(&mut state, PREV_PAGE);
        let back = view(&mut state);
        assert_eq!((back.picked, back.layout.scroll), (up.picked, up.layout.scroll));
    }

    fn bare_state() -> State {
        use crate::settings::{Opt, SETTINGS, file};
        State {
            path: Default::default(),
            file: file::File::parse(""),
            opts: SETTINGS.iter().map(|def| Opt { def, wanted: None, running: None, queued: None, title: None, env: None }).collect(),
            menu: Default::default(),
            manager: None,
            live: false,
            applied: false,
        }
    }

    #[test]
    fn the_search_shows_the_settings_whose_names_have_the_text_from_every_tab() {
        let mut state = bare_state();
        // Somewhere past the first tab, to come back to.
        act_on(&mut state, NEXT_PAGE);
        act_on(&mut state, DOWN);
        let (tab, row) = (state.menu.look.tab, state.menu.look.row.clone());
        // `/` opens it: one tab, saying to type.
        assert!(search_keys(&mut state, &[0xBF], false, false, false));
        let found = tabs(&state);
        assert_eq!(found.len(), 1);
        assert_eq!(found[0].name, "look.search.tab");
        assert!(rows(&found[0]).is_empty());
        // A setting's name, part of it and in other letters' case, finds that setting.
        let o = state.opts.len() - 1;
        let label = menu::setting_label(state.opts[o].def).to_owned();
        let part: String = label.chars().take(5).collect::<String>().to_uppercase();
        state.menu.look.search = Some(part.clone());
        let found = tabs(&state);
        assert!(rows(&found[0]).contains(&Item::Opt(o)), "{part}");
        // Every row found has the text in its name, under the name of the tab it is on.
        for item in rows(&found[0]) {
            assert!(search_label(&state, item).unwrap().to_lowercase().contains(&part.to_lowercase()));
        }
        // Nothing found: the menu still moves, picks and draws.
        state.menu.look.search = Some("qqqqzzzz".into());
        for act in [UP, DOWN, LEFT, RIGHT, CONFIRM, NEXT_PAGE] {
            act_on(&mut state, act);
        }
        let v = view(&mut state);
        assert!(v.foot_note.as_deref().is_some_and(|n| n.contains("qqqqzzzz")));
        // Backspace takes a letter back.
        assert!(search_keys(&mut state, &[0x08], false, false, false));
        assert_eq!(state.menu.look.search.as_deref(), Some("qqqqzzz"));
        // Esc ends it, back on the tab and the row it began from.
        assert!(search_keys(&mut state, &[0x1B], false, false, false));
        assert_eq!(state.menu.look.search, None);
        assert_eq!((state.menu.look.tab, state.menu.look.row.clone()), (tab, row));
        // Ctrl+F opens it too; F alone is the menu's (reset the tab).
        assert!(!search_keys(&mut state, &[0x46], false, false, false));
        assert!(search_keys(&mut state, &[0x46], true, false, false));
        assert!(state.menu.look.search.is_some());
    }

    #[test]
    fn scrolling_up_keeps_the_heading_with_its_first_row() {
        let mut lines = vec![row("option", Control::Choice); 24];
        lines[9] = Line::Heading("section".into());
        let bottom = ListLayout::new(&lines, 23, 0.0);
        let up = ListLayout::new(&lines, 10, bottom.scroll);
        assert_eq!(up.bounds[9].0 - up.scroll, LIST_TOP);
        let short = ListLayout::new(&lines[..3], 2, up.scroll);
        assert_eq!(short.scroll, 0.0);
    }

    #[test]
    fn paints() {
        for ask in [false, true] {
            let (w, h, px) = paint(&sample(ask), 1280, 720).expect("painted");
            assert_eq!(px.len(), (w * h) as usize);
            assert!(px.iter().any(|p| p[3] == 255));
        }
        // The background is see-through.
        let (_, _, px) = paint(&sample(false), 1280, 720).unwrap();
        assert!(px.iter().any(|p| p[3] == 204));
    }

    /// `px` (BGRA, as painted) as a 32-bit .bmp file.
    pub(in crate::settings) fn bmp(w: u32, h: u32, px: &[[u8; 4]]) -> Vec<u8> {
        let size = 54 + w * h * 4;
        let mut out = Vec::with_capacity(size as usize);
        out.extend_from_slice(b"BM");
        out.extend_from_slice(&size.to_le_bytes());
        out.extend_from_slice(&[0; 4]);
        out.extend_from_slice(&54u32.to_le_bytes());
        out.extend_from_slice(&40u32.to_le_bytes());
        out.extend_from_slice(&(w as i32).to_le_bytes());
        out.extend_from_slice(&(-(h as i32)).to_le_bytes());
        out.extend_from_slice(&1u16.to_le_bytes());
        out.extend_from_slice(&32u16.to_le_bytes());
        out.extend_from_slice(&[0; 24]);
        for p in px {
            // Over a dark game-like ground, as the overlay blends it.
            let a = f32::from(p[3]) / 255.0;
            let under = [0x30u8, 0x3A, 0x2E];
            // The painting is R, G, B, A; a .bmp is B, G, R.
            for b in [2, 1, 0] {
                out.push((f32::from(p[b]) * a + f32::from(under[2 - b]) * (1.0 - a)).round() as u8);
            }
            out.push(255);
        }
        out
    }

    /// LinkoArts: the menu as the build paints it, with Russian words, into `LARP_MENU_SHOT`
    /// (a folder): the Linkomods tab and the camera row, and the hit map is filled.
    #[test]
    #[ignore = "writes pictures; run with LARP_MENU_SHOT"]
    fn linkoarts_menu_pictures() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let dir = std::path::PathBuf::from(dir);
        let row = |label: &str, value: &str, values: &[&str], control| Line::Row {
            label: label.into(),
            value: value.into(),
            values: values.iter().map(|v| (*v).to_owned()).collect(),
            control,
            dim: false,
            pending: false,
        };
        let words = Words {
            options: "Варианты".into(),
            buttons: [('Y', "Сбросить вкладку"), ('X', "По умолчанию"), ('T', "Вкладка"), ('A', "Выбрать"), ('B', "Назад")]
                .map(|(k, w)| (w.to_owned(), k)),
            reset_title: "Сбросить вкладку?".into(),
            reset_text: "Все настройки вкладки вернутся к значениям по умолчанию.".into(),
            yes: "Да".into(),
            no: "Нет".into(),
        };
        let tabs: Vec<String> =
            ["Экран", "Linkomods", "Управление", "Интерфейс", "Память", "Апскейлинг", "Кадры", "Качество"].map(String::from).to_vec();
        let mods_lines = vec![
                Line::Heading("Kerosene".into()),
                Line::Row {
                    label: "Клавиши".into(),
                    value: "F5 - меню (геймпад: RB + влево), Page Up - призрак, F11 - noclip".into(),
                    values: vec![],
                    control: Control::Choice,
                    dim: true,
                    pending: false,
                },
                Line::Heading("Kerosene Multi".into()),
                Line::Row {
                    label: "Клавиши".into(),
                    value: "1 - страница мультиплеера, F3 - строка статуса".into(),
                    values: vec![],
                    control: Control::Choice,
                    dim: true,
                    pending: false,
                },
                row("Онлайн", "вкл", &["выкл", "вкл"], Control::Switch(true)),
                row("Частота позиций", "10", &["10", "20", "30"], Control::Choice),
                row("Улица хоста", "вкл", &["вкл", "выкл"], Control::Switch(true)),
                row("Радиус улицы", "80 м", &["80 м", "150 м", "300 м"], Control::Choice),
                row("Свой город у гостя", "выкл", &["выкл", "вкл"], Control::Switch(false)),
                row("Люди ходят сами", "вкл", &["вкл", "выкл"], Control::Switch(true)),
                row("Водители в машинах", "вкл", &["вкл", "выкл"], Control::Switch(true)),
            ];
        let mods = View {
            layout: ListLayout::new(&mods_lines, 4, 0.0),
            chinese: false,
            title: "НАСТРОЙКИ LINKOARTS".into(),
            tabs: tabs.clone(),
            tab: 1,
            lines: mods_lines,
            picked: 4,
            help_title: "Онлайн".into(),
            help_text: "Выкл: ничего не отправляется и других игроков не видно. Лобби и имя - на странице мода (клавиша 1).".into(),
            options: vec![(0, "выкл".into(), false), (1, "вкл".into(), true)],
            choosing: None,
            notes: vec!["Применяется сразу.\t".into()],
            foot_note: Some("Онлайн: вкл".into()),
            pad: false,
            ask_reset: false,
            see: 20,
            text: 1.0,
            words: words.clone(),
            playtime: None,
        };
        let camera_lines = vec![
                Line::Heading("Мышь".into()),
                row("Чувствительность мыши", "1", &["1", "0.25", "0.5", "0.75", "1.25", "1.5", "2", "3"], Control::Choice),
                row("Инвертировать мышь по Y", "выкл", &["выкл", "вкл"], Control::Switch(false)),
                row("Инвертировать колесо", "выкл", &["выкл", "вкл"], Control::Switch(false)),
                Line::Heading("Камера".into()),
                row("Вид от первого лица", "выкл", &["выкл", "вкл"], Control::Switch(false)),
                row("Выравнивание камеры в машине", "выкл", &["вкл", "авто", "выкл"], Control::Choice),
                Line::Heading("Машина".into()),
                row("Вождение с клавиатуры", "выкл", &["выкл", "вкл"], Control::Switch(false)),
            ];
        let camera = View {
            layout: ListLayout::new(&camera_lines, 6, 0.0),
            tab: 2,
            lines: camera_lines,
            picked: 6,
            help_title: "Выравнивание камеры в машине".into(),
            help_text: "Возвращает ли камера сама за машину: вкл - как в игре, авто - через 1,5 с после мыши, выкл - камера остаётся там, куда вы её повернули.".into(),
            options: vec![(0, "вкл".into(), false), (1, "авто".into(), false), (2, "выкл".into(), true)],
            choosing: Some(2),
            notes: vec!["Применяется сразу.\t".into()],
            foot_note: None,
            ..mods.clone()
        };
        let info = |label: &str, value: &str, dim: bool, pending: bool| Line::Row {
            label: label.into(),
            value: value.into(),
            values: vec![value.into()],
            control: Control::Choice,
            dim,
            pending,
        };
        let party = View {
            tab: 1,
            lines: vec![
                Line::Heading("Пати".into()),
                info("Лобби", "K7Q2ZP · в сети · 4", false, false),
                info("M1lkTooth", "в игре", false, false),
                info("Kira", "подключается, загрузка", false, true),
                info("Zhenya", "нет связи", false, true),
                info("Vasya", "вышел", true, false),
                info("Позвать всех друзей в сети", "в сети: 2", false, false),
                info("Кира", "в лобби: подключается, загрузка", false, false),
                info("Ёжик 99", "в сети - позвать", false, false),
                info("Женя", "не в сети", true, false),
                Line::Heading("Kerosene Multi".into()),
                row("Онлайн", "вкл", &["выкл", "вкл"], Control::Switch(true)),
            ],
            picked: 8,
            help_title: "Ёжик 99".into(),
            help_text: "Enter, клик или вправо: позвать в игру через MurCHAT. У друга в MurCHAT появится приглашение с кнопкой «Присоединиться»; его лаунчер сам подключит игру к вашему лобби.".into(),
            options: vec![],
            choosing: None,
            notes: vec!["	в сети - позвать".into()],
            foot_note: Some("Зовём: Kira".into()),
            ..mods.clone()
        };
        let keys = View {
            tab: 2,
            lines: vec![
                Line::Heading("Клавиши (клавиатура и мышь)".into()),
                row("Раскладка", "Classic PC", &["Classic PC", "Modern PC", "Custom"], Control::Choice),
                info("Вперёд / газ", "W", false, false),
                info("Назад / тормоз", "S", false, false),
                info("Влево / руль влево", "A", false, false),
                info("Вправо / руль вправо", "D", false, false),
                info("Прыжок / подтвердить (A)", "[ нажмите клавишу… ]", false, true),
                info("Ближний бой (X)", "F", false, false),
                info("Присесть / назад (B)", "C", false, false),
                info("Сесть / угнать (Y)", "E", false, false),
            ],
            picked: 6,
            help_title: "Прыжок / подтвердить (A)".into(),
            help_text: "Enter или клик, затем нажмите новую клавишу или кнопку мыши (средняя, 4, 5). Esc - отмена, Delete - убрать клавишу. Меняется сразу и сохраняется в controls.ini.".into(),
            options: vec![],
            choosing: None,
            notes: vec!["	По умолчанию: Space".into()],
            foot_note: Some("Нажмите новую клавишу или кнопку мыши (средняя, 4, 5). Esc - отмена, Delete - убрать.".into()),
            ..mods.clone()
        };
        for (name, v) in [("f10-linkomods", &mods), ("f10-kamera", &camera), ("f10-pati", &party), ("f10-klavishi", &keys)] {
            let ((w, h, px), hits) = paint_with_hits(v, 1920, 1080).expect("painted");
            std::fs::write(dir.join(format!("{name}.bmp")), bmp(w, h, &px)).unwrap();
            assert!(hits.iter().any(|(_, s)| *s == Spot::Tab(1)));
            assert!(hits.iter().any(|(_, s)| matches!(s, Spot::Row(_))));
            assert!(hits.iter().any(|(_, s)| *s == Spot::Button('B')));
        }
    }

    /// LinkoArts: the welcome page of a LinkoArts server, as F10 draws it: a new player (the first
    /// look free) and one with a character saved (a change bought first). Into `LARP_MENU_SHOT`.
    #[test]
    #[ignore = "writes pictures; run with LARP_MENU_SHOT"]
    fn welcome_page_pictures() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let dir = std::path::PathBuf::from(dir);
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        let account = |edit: &str| menu::linkomods::Account {
            server: "LinkoArts Online".into(),
            motd: "Добро пожаловать на официальный сервер LinkoArts! Вайс-Сити ждёт: работа, машины и друзья. Вопросы — в канале #помощь в MurCHAT.".into(),
            accounts: "required".into(),
            welcome: true,
            signed_in: "Linko".into(),
            role: "player".into(),
            mur_tokens: Some(120),
            character: edit == "paid",
            edit: edit.into(),
            edit_price: Some(50),
            rules: vec![
                "Без читов и модов, которые дают преимущество".into(),
                "Уважайте других игроков: без оскорблений".into(),
                "Не убивайте без причины (DM)".into(),
            ],
            ..Default::default()
        };
        let page = super::super::welcome::Page::default();
        let words = Words {
            options: "Варианты".into(),
            buttons: [('Y', "Сбросить вкладку"), ('X', "По умолчанию"), ('T', "Вкладка"), ('A', "Выбрать"), ('B', "Назад")]
                .map(|(k, w)| (w.to_owned(), k)),
            reset_title: String::new(),
            reset_text: String::new(),
            yes: String::new(),
            no: String::new(),
        };
        for (name, edit, picked_item, preview) in [
            ("f10-server-novyi", "free", Item::Editor, false),
            ("f10-server-smena", "paid", Item::Editor, false),
            ("f10-server-pravila", "free", Item::Motd, false),
            ("f10-server-prosmotr", "paid", Item::Keep, true),
        ] {
            let a = menu::linkomods::Account { preview, ..account(edit) };
            let mut lines = Vec::new();
            let mut picked = 0;
            for (title, items) in super::super::welcome::sections(&a) {
                lines.push(Line::Heading(title));
                for item in items {
                    if item == picked_item {
                        picked = lines.len();
                    }
                    let (label, value, dim, pending) = super::super::welcome::row(item, &a, &page).unwrap();
                    lines.push(Line::Row { label, value: value.clone(), values: vec![value], control: Control::Choice, dim, pending });
                }
            }
            let (help_title, help_text, notes) = super::super::welcome::help(picked_item, &a).unwrap();
            let v = View {
                layout: ListLayout::new(&lines, picked, 0.0),
                chinese: false,
                title: "НАСТРОЙКИ LINKOARTS".into(),
                tabs: ["Сервер", "Онлайн", "Linkomods", "Экран", "Управление", "Интерфейс"].map(String::from).to_vec(),
                tab: 0,
                lines,
                picked,
                help_title,
                help_text,
                options: Vec::new(),
                choosing: None,
                notes,
                foot_note: None,
                pad: false,
                ask_reset: false,
                see: 20,
                text: 1.0,
                words: words.clone(),
                playtime: None,
            };
            let ((w, h, px), _) = paint_with_hits(&v, 1920, 1080).expect("painted");
            std::fs::write(dir.join(format!("{name}.bmp")), bmp(w, h, &px)).unwrap();
        }
        larp_core::i18n::set_language(None);
    }

    #[test]
    fn a_click_finds_what_was_painted_there() {
        let (_, hits) = paint_with_hits(&sample(false), 1280, 720).unwrap();
        for (r, s) in &hits {
            assert!(r[0] >= 0.0 && r[2] <= 1.01 && r[1] >= 0.0 && r[3] <= 1.01 && r[0] < r[2] && r[1] < r[3], "{s:?} {r:?}");
        }
        let (r, _) = hits.iter().find(|(_, s)| *s == Spot::Row(0)).expect("a row");
        // The middle of the first row, away from its arrows, is that row.
        let x = r[0] + (r[2] - r[0]) * 0.2;
        assert_eq!(spot_in(&hits, x, (r[1] + r[3]) / 2.0), Some(Spot::Row(0)));
        assert!(hits.iter().any(|(_, s)| *s == Spot::Right(0)));
        assert!(hits.iter().any(|(_, s)| *s == Spot::Value(1)));
        // The tab keys at both ends of the strip.
        assert!(hits.iter().any(|(_, s)| *s == Spot::Button('Q')));
        assert!(hits.iter().any(|(_, s)| *s == Spot::Button('E')));
        // Moves are folded: only where the pointer ended counts.
        take_mouse();
        push_mouse(MouseEvent::Move { x: 0.1, y: 0.1 });
        push_mouse(MouseEvent::Move { x: 0.2, y: 0.2 });
        push_mouse(MouseEvent::Click { x: 0.2, y: 0.2 });
        assert_eq!(take_mouse(), [MouseEvent::Move { x: 0.2, y: 0.2 }, MouseEvent::Click { x: 0.2, y: 0.2 }]);
        // A move to where the pointer already is (Windows sends one when a window under a mouse
        // at rest changes) is none; a click there is still a click.
        push_mouse(MouseEvent::Move { x: 0.2, y: 0.2 });
        push_mouse(MouseEvent::Click { x: 0.2, y: 0.2 });
        push_mouse(MouseEvent::Move { x: 0.2, y: 0.3 });
        assert_eq!(take_mouse(), [MouseEvent::Click { x: 0.2, y: 0.2 }, MouseEvent::Move { x: 0.2, y: 0.3 }]);
    }

    #[test]
    fn the_tab_shown_is_solid_on_a_see_through_background() {
        let mut v = sample(false);
        (v.tab, v.see) = (0, 80);
        let (w, h, px) = paint(&v, 1920, 1080).expect("painted");
        // Inside the first tab, left of its name (the reference's 90, 84, in the window).
        let k = WINDOW;
        let (ox, oy) = ((w as f32 - 1920.0 * k) / 2.0, (h as f32 - 1080.0 * k) / 2.0);
        let (x, y) = ((ox + 90.0 * k) as u32, (oy + 84.0 * k) as u32);
        // LinkoArts: the chosen tab is the logo's yellow, solid.
        assert_eq!(px[(y * w + x) as usize], [PINK.0, PINK.1, PINK.2, 255]);
    }

    #[test]
    fn the_menu_is_a_window_with_the_game_seen_around_it() {
        let v = sample(false);
        let (w, h, px) = paint(&v, 1920, 1080).expect("painted");
        let k = WINDOW;
        let (ox, oy) = ((w as f32 - 1920.0 * k) / 2.0, (h as f32 - 1080.0 * k) / 2.0);
        // Around the window: nothing painted, the game shows through.
        for (x, y) in [(5, 5), (w - 5, h - 5), ((ox - 4.0) as u32, h / 2), (w / 2, (oy - 4.0) as u32)] {
            assert_eq!(px[(y * w + x) as usize][3], 0, "({x}, {y})");
        }
        // Inside it: the ground, 80 % solid (20 % see-through), unless something is drawn there.
        let (x, y) = ((ox + 960.0 * k) as u32, (oy + 990.0 * k) as u32);
        assert_eq!(px[(y * w + x) as usize][3], 204);
        // A small output gets the same window, as large a part of it.
        let (w2, h2, px2) = paint(&v, 1280, 720).expect("painted");
        assert_eq!(px2[(5 * w2 + 5) as usize][3], 0);
        assert!(px2[((h2 / 2) * w2 + w2 / 2) as usize][3] > 0);
    }

    /// A picture of the look in `LARP_MENU_SHOT` (a .ppm file), to compare with Darner's.
    #[test]
    #[ignore = "writes a picture; run with LARP_MENU_SHOT"]
    fn look_picture() {
        let Some(path) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let (w, h, px) = paint(&sample(false), 1920, 1080).unwrap();
        let mut ppm = format!("P6\n{w} {h}\n255\n").into_bytes();
        for p in px {
            ppm.extend_from_slice(&p[..3]);
        }
        std::fs::write(path, ppm).unwrap();
    }
}

#[cfg(test)]
mod listed_tests {
    use super::{listed_order, step_listed};

    /// The desktop's size comes right after the default, the rest keep the table's order, and
    /// what the menu leaves out is not listed; the keys go round in that order.
    #[test]
    fn the_desktops_size_is_listed_first_after_the_default() {
        let hidden = |i: usize| i == 2 || i == 5;
        assert_eq!(listed_order(7, Some(4), hidden), [0, 4, 1, 3, 6]);
        assert_eq!(listed_order(7, None, hidden), [0, 1, 3, 4, 6]);
        // A desktop size the menu leaves out, or none of the option's, changes nothing.
        assert_eq!(listed_order(7, Some(5), hidden), [0, 1, 3, 4, 6]);
        assert_eq!(listed_order(7, Some(9), hidden), [0, 1, 3, 4, 6]);
        let list = listed_order(7, Some(4), hidden);
        assert_eq!(step_listed(&list, 0, true), 4);
        assert_eq!(step_listed(&list, 4, true), 1);
        assert_eq!(step_listed(&list, 6, true), 0);
        assert_eq!(step_listed(&list, 0, false), 6);
        assert_eq!(step_listed(&list, 1, false), 4);
        assert_eq!(step_listed(&list, 2, true), 0, "a value not listed goes to the first");
    }
}
