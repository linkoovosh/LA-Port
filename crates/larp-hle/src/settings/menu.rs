//! The settings menu over the game: toggled with F10, driven by a pad's
//! d-pad or left stick, A and B and the shoulders, or by the keyboard's
//! arrows, Enter, Escape, Tab and the page keys (`crate::modules::gameinput`
//! gives the buttons held at each of its polls). While it is open, and
//! until everything is let go after it closes, the title is given no pad
//! or keyboard input. Drawn by `larp_gpu::overlay`.

use std::sync::atomic::{AtomicBool, Ordering};
use std::time::{Duration, Instant};

use larp_game::settings::{Page, Target, When};
use larp_gpu::overlay::{self, Band, Panel, Row, Span, Tone};

use crate::modules::gameinput::mouse;

use super::{Pick, QUEUED, State, file, save_choice, share, state, write_text};

/// The menu's actions, as bits of what is held.
pub const UP: u32 = 1;
pub const DOWN: u32 = 2;
pub const LEFT: u32 = 4;
pub const RIGHT: u32 = 8;
pub const CONFIRM: u32 = 0x10;
pub const BACK: u32 = 0x20;
pub const PREV_PAGE: u32 = 0x40;
pub const NEXT_PAGE: u32 = 0x80;
pub const TOGGLE: u32 = 0x100;
/// Not the menu's: F7 switches the `first_person` option, menu open or not.
pub const FIRST_PERSON: u32 = 0x200;
/// The row picked back to its default (X on a pad, Space).
pub const RESET: u32 = 0x400;
/// Every option of the tab back to its default, asked first (Y on a pad, F).
pub const RESET_ALL: u32 = 0x800;
/// VODKA's pad side (`gameinput`) names each source of Back apart, so that a press that closed
/// the menu is kept from the title until that same button comes up: Escape is [`BACK`], a pad's
/// B is `PAD_BACK << slot` (the host's slots, then the pad read over HID), a script's B is
/// [`SCRIPT_BACK`]. To the menu they are one Back ([`input_with_pad_ids`]).
pub(crate) const PAD_BACK: u32 = 0x1_0000;
pub(crate) const BACK_PADS: usize = 5;
pub(crate) const SCRIPT_BACK: u32 = PAD_BACK << BACK_PADS;
const BACK_SOURCES: u32 = BACK | SCRIPT_BACK | (((1 << BACK_PADS) - 1) * PAD_BACK);

/// The pads' Back presses of a poll and the connection each slot's pad is.
#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub(crate) struct BackPads {
    pub held: u32,
    pub ids: [u64; BACK_PADS],
}

static OPEN_REQUESTED: AtomicBool = AtomicBool::new(false);

/// LinkoArts: the key of the player menu on a LinkoArts server (Home).
const HOME_VK: u8 = 0x24;
/// LinkoArts RP: «Взаимодействие» with the player near (Y).
const NEAR_VK: u8 = 0x59;

/// LinkoArts: the key of a LinkoArts server's chat (T: free in the game's and Kerosene's keys).
const CHAT_VK: u8 = 0x54;

/// Schedules an open on the input poll so the activating press is consumed.
pub(super) fn request_open() {
    OPEN_REQUESTED.store(true, Ordering::Release);
}

/// Whether the last press came from a pad (the new look shows its buttons).
pub fn from_pad(pad: bool) {
    if let Some(s) = state().as_mut() {
        s.menu.look.pad = pad;
    }
}

const DIRECTIONS: u32 = UP | DOWN | LEFT | RIGHT;
/// A direction held repeats after this, then this often.
const REPEAT_AFTER: Duration = Duration::from_millis(350);
const REPEAT_EVERY: Duration = Duration::from_millis(90);
/// Upper bound on post-close / post-rebind input swallowing: long enough for
/// a slow controller close chord (e.g. holding View+Menu for ~1 s so View does
/// not leak into the title and open the map), yet short enough that a genuinely
/// stuck key or button cannot permanently lock out input devices (#1254).
pub(crate) const SWALLOW_MAX: Duration = Duration::from_secs(2);

/// Tracks every digital input held when closing the F10 menu (or finishing a
/// key rebind) so held keys/buttons are swallowed until released or
/// [`SWALLOW_MAX`] elapses. Analog stick/trigger drift or unrelated inputs
/// pressed after close cannot hold input blocked (#1254).
#[derive(Clone, Debug)]
pub(crate) struct Swallow {
    actions: u32,
    pad_buttons: u32,
    vks: Vec<u8>,
    deadline: Instant,
}

impl Swallow {
    pub(crate) fn start(actions: u32, pad_buttons: u32, raw_vks: &[u8], now: Instant) -> Self {
        Self {
            actions,
            pad_buttons,
            vks: raw_vks.to_vec(),
            deadline: now + SWALLOW_MAX,
        }
    }

    fn any_held(&self, held: u32, pad_buttons: u32, raw_vks: &[u8]) -> bool {
        // Directions also come from the analog stick. Physical D-pad buttons
        // and arrow keys are already tracked by their own bits and key codes.
        (held & self.actions & !DIRECTIONS) != 0
            || (pad_buttons & self.pad_buttons) != 0
            || self.vks.iter().any(|vk| raw_vks.contains(vk))
    }

    pub(crate) fn active(&self, held: u32, pad_buttons: u32, raw_vks: &[u8], now: Instant) -> bool {
        if now >= self.deadline {
            return false;
        }
        self.any_held(held, pad_buttons, raw_vks)
    }
}

const COLUMNS: u16 = 76;
/// Options shown at once; the list scrolls past them.
const VISIBLE: usize = 14;
const LABEL_AT: u16 = 2;
const VALUE_AT: u16 = 34;
const WHEN_AT: u16 = 60;
/// Rows of the selected option's description.
const ABOUT_ROWS: usize = 2;
/// Rows of when its change takes effect.
const EFFECT_ROWS: usize = 2;

const PAGE_COUNT: usize = 4;
const TAB_PICTURE: usize = 0;
const TAB_CONTROLS: usize = 1;
const TAB_UNTESTED: usize = 2;
// LinkoArts: the mods the launcher switched on, their keys and settings.
pub(super) mod linkomods;
// LinkoArts: EMS deeper: the server's parts `ems` and `health`.
pub(super) mod rpems;
use linkomods::TAB_MODS;

/// Look sensitivity multiplier presets offered in `F10 -> Controls`.
const SENS_STEPS: &[f32] = &[
    0.20, 0.35, 0.50, 0.75, 1.00, 1.25, 1.50, 2.00, 2.50, 3.00, 4.00, 5.00,
];

/// Rows of the `Controls` tab: MnK options, rebindable actions, and Reset.
#[derive(Clone, Copy, Debug)]
enum ControlRow {
    Profile,
    Enabled,
    Sensitivity,
    InvertY,
    WheelInvert,
    VehicleAutoCenter,
    KeyboardDriving,
    Bind(usize),
    ResetDefaults,
}

fn control_rows() -> Vec<ControlRow> {
    let mut rows = vec![
        ControlRow::Profile,
        ControlRow::Enabled,
        ControlRow::Sensitivity,
        ControlRow::InvertY,
        ControlRow::WheelInvert,
        ControlRow::VehicleAutoCenter,
        ControlRow::KeyboardDriving,
    ];
    for i in 0..mouse::CONTROLS.len() {
        rows.push(ControlRow::Bind(i));
    }
    rows.push(ControlRow::ResetDefaults);
    rows
}

#[derive(Clone, Copy, Debug)]
struct Rebind {
    control_idx: usize,
    /// Wait for the Enter/A press that started rebinding to be released first.
    wait_release: bool,
}

#[derive(Default)]
pub(super) struct Menu {
    open: bool,
    playtime: Option<crate::playtime::Minutes>,
    page: usize,
    /// Per page: the option the cursor is on and the first one shown.
    cursor: [usize; PAGE_COUNT],
    top: [usize; PAGE_COUNT],
    /// While a value is being chosen: its index in the option's picks
    /// (0 the default on settings pages).
    edit: Option<usize>,
    /// While waiting for the user to press a key to rebind.
    rebind: Option<Rebind>,
    /// Ignore navigation keys until the bound key is released after a rebind finishes.
    rebind_swallow: Option<Swallow>,
    /// After the import's file dialog closed: `(started, until)` — the menu and
    /// title get no input until every key has been up for `DIALOG_RELEASE`,
    /// bounded by `started + SWALLOW_MAX` so a stuck key cannot wedge input.
    dialog_release: Option<(Instant, Instant)>,
    /// What was held at the last poll.
    held: u32,
    /// Digital gamepad button bitmask from the current poll (for targeted close swallow).
    last_pad_buttons: u32,
    /// Raw keyboard virtual keys from the current poll (for targeted close swallow).
    last_vks: Vec<u8>,
    /// The direction repeating and when it repeats next.
    repeat: Option<(u32, Instant)>,
    /// Closed, and the title ignores everything held at close until released (bounded by `SWALLOW_MAX`).
    swallow: Option<Swallow>,
    /// The presses that closed the menu and are still held since (F10, Escape, each pad's B, a
    /// script's B, as `gameinput` names them): it keeps just those from the title past the
    /// swallow's bound ([`input_with_pad_ids`]).
    closing: u32,
    /// The connection in each of the pads' slots at the last poll.
    back_ids: [u64; BACK_PADS],
    /// A line for the next panel (a confirmation or refused change).
    pub(super) note: Option<String>,
    /// The menu's own file (style, console, see-through and the start
    /// options), as key and value; `None` until read.
    values: Option<std::collections::BTreeMap<String, String>>,
    /// Where the cursor is in the new look.
    pub(super) look: super::look::Place,
    /// The recommended settings for this PC, asked about (`super::recommend`):
    /// while it is there the menu shows it and it takes every press.
    pub(super) review: Option<super::recommend::Review>,
    /// The first start's question waits for the title's first poll of its input.
    pub(super) prompt_due: bool,
    /// LinkoArts: `settings.ini`, `menu_style.ini` and `controls.ini` as last seen (when written,
    /// how long), and when they were looked at ([`watch`]).
    files: [Option<(std::time::SystemTime, u64)>; 3],
    files_at: Option<Instant>,
}

/// The menu's own file as it stands: read once, then as changed.
fn values(s: &State) -> std::collections::BTreeMap<String, String> {
    s.menu.values.clone().unwrap_or_else(|| super::menu_values(&s.path))
}

/// A value of the menu's own file.
pub(super) fn value(s: &State, key: &str) -> Option<String> {
    match &s.menu.values {
        Some(v) => v.get(key).cloned(),
        None => super::menu_values(&s.path).remove(key),
    }
}

/// A value of the menu's own file set (`None`: taken out) and the file written.
pub(super) fn set_value(s: &mut State, key: &str, to: Option<&str>) {
    let mut v = values(s);
    match to {
        Some(to) => v.insert(key.to_owned(), to.to_owned()),
        None => v.remove(key),
    };
    let text: String = v.iter().map(|(k, x)| format!("{k} = {x}\n")).collect();
    s.menu.values = Some(v);
    if let Err(e) = write_text(&super::menu_path(&s.path), &text) {
        println!("settings       menu: menu file not written ({e})");
    }
}

/// Whether the classic panel is shown: it is unless the menu file asks for the new look.
pub(super) fn classic(s: &State) -> bool {
    // LinkoArts: the new look (in LinkoArts Launcher's colours, with the mouse) is the default.
    value(s, "style").as_deref() == Some("classic")
}

/// The console chosen for the next start (true: Series S).
pub(super) fn series_s(s: &State) -> bool {
    match value(s, "console").as_deref() {
        Some("series-s") => true,
        Some("series-x") => false,
        _ => crate::console::current() == crate::console::Console::SeriesS,
    }
}

/// Whether the command line fixed the console.
pub(super) fn console_fixed() -> bool {
    super::CONSOLE_FROM_COMMAND_LINE.load(std::sync::atomic::Ordering::Relaxed)
}

/// The see-through choices of the new look's background, in percent.
pub(super) const SEES: [u8; 9] = [0, 10, 20, 30, 40, 50, 60, 70, 80];
/// Darner's: a fifth of the game shows through.
pub(super) const SEE_DEFAULT: u8 = 20;

/// How much of the game shows through the new look, in percent.
pub(super) fn see(s: &State) -> u8 {
    value(s, "see").and_then(|v| v.parse().ok()).filter(|v| SEES.contains(v)).unwrap_or(SEE_DEFAULT)
}

/// The see-through set to `to` and kept in the menu's file.
pub(super) fn set_see(s: &mut State, to: u8) {
    set_value(s, "see", Some(&to.to_string()));
}

/// The other console for the next start.
pub(super) fn switch_console(s: &mut State) {
    let to = !series_s(s);
    set_value(s, "console", Some(if to { "series-s" } else { "series-x" }));
    println!("settings       menu: console at the next start -> {}", if to { "Series S" } else { "Series X" });
    // LinkoArts: Series X chosen again is tried again (`super::CONSOLE_MARK`).
    if !to {
        let mark = crate::runtime::title().settings_file().with_file_name(super::CONSOLE_MARK);
        let _ = std::fs::remove_file(mark);
    }
}

/// The other style, kept in its file.
pub(super) fn switch_style(s: &mut State) {
    let to = !classic(s);
    set_value(s, "style", Some(if to { "classic" } else { "new" }));
}

/// The options of a settings page (`TAB_PICTURE` or `TAB_UNTESTED`), by index.
fn on_page(s: &State, page: usize) -> Vec<usize> {
    let target = match page {
        TAB_PICTURE => Page::Picture,
        TAB_UNTESTED => Page::Untested,
        _ => return Vec::new(),
    };
    // (An option given at the launch, the output size, is no row: nothing here can change it.)
    let mut list: Vec<usize> = (0..s.opts.len())
        .filter(|&i| s.opts[i].def.page == target && !s.opts[i].def.at_launch())
        .filter(|&i| larp_game::settings::in_menu(s.opts[i].def.key))
        .collect();
    // The first page ends with the menu's style (the way to the new look) and
    // the export and import of the settings.
    if page == TAB_PICTURE {
        list.extend([STYLE_ROW, EXPORT_ROW, IMPORT_ROW, RECOMMEND_ROW]);
    }
    list
}

/// The menu's style as a row of the classic panel (not one of the options).
const STYLE_ROW: usize = usize::MAX;
/// The settings export and import, rows of the classic panel after the style.
const EXPORT_ROW: usize = usize::MAX - 1;
const IMPORT_ROW: usize = usize::MAX - 2;
/// The recommended settings for this PC, reviewed before anything changes.
const RECOMMEND_ROW: usize = usize::MAX - 3;

/// Whether a row of a page is one of these and no option.
fn special(o: usize) -> bool {
    o >= RECOMMEND_ROW
}

/// Where `pick` stands in an option's picks: the default first.
pub(super) fn index(pick: Pick) -> usize {
    pick.map_or(0, |i| i + 1)
}

pub(super) fn pick(index: usize) -> Pick {
    index.checked_sub(1)
}

/// VODKA's: the upscaler's Native is left out where the console, the output or the upscaler in
/// use cannot take it (`larp_gpu::dlss::native_available`). Asked again when a pick is
/// confirmed: what is in use may have changed while the list was open.
pub(super) fn hidden(def: &larp_game::settings::Setting, index: usize) -> bool {
    hidden_when(def, index, larp_gpu::dlss::native_available(), &larp_gpu::monitor::offers)
}

/// [`hidden`], with whether Native can be used given, and whether the display the game is shown
/// on has a size (a Resolution not among its modes is left out).
fn hidden_when(def: &larp_game::settings::Setting, index: usize, native: bool, has: &dyn Fn(u32, u32) -> bool) -> bool {
    let Some(i) = pick(index) else { return false };
    match def.target {
        Target::UpscalerScale => def.choices[i].value == 1.0 && !native,
        Target::OutputSize { .. } => {
            let (w, h) = larp_game::settings::size_of(def.choices[i].value);
            !has(w, h)
        }
        _ => false,
    }
}

/// The next choice from `from` by `step` (1 or `n - 1`) of `n`, past those the menu leaves out
/// ([`hidden`]).
pub(super) fn step_choice(def: &larp_game::settings::Setting, from: usize, step: usize, n: usize) -> usize {
    step_choice_when(def, from, step, n, larp_gpu::dlss::native_available(), &larp_gpu::monitor::offers)
}

fn step_choice_when(
    def: &larp_game::settings::Setting,
    from: usize,
    step: usize,
    n: usize,
    native: bool,
    has: &dyn Fn(u32, u32) -> bool,
) -> usize {
    let mut at = from;
    for _ in 0..n {
        at = (at + step) % n;
        if !hidden_when(def, at, native, has) {
            break;
        }
    }
    at
}

/// Whether the menu is shown (the map's mouse stays out of the way while it is).
pub fn is_open() -> bool {
    super::menu_open()
}

fn nearest_sens_idx(sens: f32) -> usize {
    SENS_STEPS
        .iter()
        .enumerate()
        .min_by(|(_, a), (_, b)| {
            ((*a - sens).abs())
                .partial_cmp(&((*b - sens).abs()))
                .unwrap_or(std::cmp::Ordering::Equal)
        })
        .map_or(4, |(i, _)| i)
}

/// How long every key must be up after the import's file dialog closed.
const DIALOG_RELEASE: Duration = Duration::from_millis(300);

/// One poll while the menu waits for the keys to come up after the file
/// dialog: the deadline to keep waiting for, or `None` when it is over. A key
/// down (the dialog's Enter, Esc, a click) puts the deadline off again.
fn release_step(until: Instant, now: Instant, anything: bool) -> Option<Instant> {
    if anything {
        Some(now + DIALOG_RELEASE)
    } else if now >= until {
        None
    } else {
        Some(until)
    }
}

/// Bounded variant of [`release_step`]: caps the post-dialog wait at
/// `started + SWALLOW_MAX` so a stuck key cannot wedge input indefinitely.
fn release_step_bounded(started: Instant, until: Instant, now: Instant, anything: bool) -> Option<Instant> {
    let cap = started + SWALLOW_MAX;
    if now >= cap {
        return None;
    }
    release_step(until.min(cap), now, anything).map(|next| next.min(cap))
}

/// Advances the post-close swallow state when the menu is closed.
/// Returns `(block_title, expired_while_held)` and clears `swallow` once
/// released or past [`SWALLOW_MAX`].
fn post_close_step(
    swallow: &mut Option<Swallow>,
    held: u32,
    pad_buttons: u32,
    raw_vks: &[u8],
    now: Instant,
) -> (bool, bool) {
    let Some(sw) = swallow.as_ref() else {
        return (false, false);
    };
    if sw.active(held, pad_buttons, raw_vks, now) {
        return (true, false);
    }
    let expired_while_held = sw.any_held(held, pad_buttons, raw_vks);
    *swallow = None;
    (false, expired_while_held)
}

/// The menu's share of a poll of the input: `held` menu actions, `pad_buttons`
/// (OR of digital button bitmasks across connected pads, excluding analog
/// stick/trigger drift), and `raw_vks` (currently held keyboard virtual keys).
/// Returns true if the title is to get no input from this poll.
pub fn input_with_state(held: u32, pad_buttons: u32, raw_vks: &[u8]) -> bool {
    let mut guard = state();
    let Some(s) = guard.as_mut() else {
        return false;
    };
    poll(s, held, pad_buttons, raw_vks)
}

/// [`input_with_state`] with no pad's buttons and no keys named: for a caller that has only the
/// actions (the tests of `gameinput`).
pub fn input(held: u32) -> bool {
    input_with_state(held, 0, &[])
}

/// [`input_with_state`] for VODKA's pad side: `held` names each source of Back apart
/// ([`PAD_BACK`], [`SCRIPT_BACK`]) and `ids` the connection in each pad's slot. To the menu the
/// sources are one Back, held while any of them is. Returned with whether the title is to get
/// no input from this poll: the presses that closed the menu and have been held ever since,
/// which the caller keeps from the title until they come up, however long that takes (the
/// menu's own swallow of everything held at the close ends after [`SWALLOW_MAX`]). A pad
/// replaced in its slot is another pad: its B is no longer one of them.
pub(crate) fn input_with_pad_ids(held: u32, pad_buttons: u32, raw_vks: &[u8], ids: [u64; BACK_PADS]) -> (bool, u32) {
    let mut guard = state();
    let Some(s) = guard.as_mut() else {
        return (false, 0);
    };
    let was_open = s.menu.open;
    let one_back = if held & BACK_SOURCES != 0 { BACK } else { 0 };
    let taken = poll(s, held & !BACK_SOURCES | one_back, pad_buttons, raw_vks);
    let closing = closing_step(s.menu.closing, was_open, s.menu.open, held, s.menu.back_ids, ids);
    s.menu.closing = closing;
    s.menu.back_ids = ids;
    (taken, closing)
}

/// The closing presses after a poll: none while the menu is open; at the poll that closed it,
/// what of F10 and the Back sources is held; after it, those of them still held and still the
/// same connection.
fn closing_step(closing: u32, was_open: bool, open: bool, held: u32, before: [u64; BACK_PADS], ids: [u64; BACK_PADS]) -> u32 {
    if open {
        return 0;
    }
    if was_open {
        return held & (TOGGLE | BACK_SOURCES);
    }
    let mut closing = closing & held;
    for (slot, (old, new)) in before.iter().zip(&ids).enumerate() {
        if old != new {
            closing &= !(PAD_BACK << slot);
        }
    }
    closing
}

fn poll(s: &mut State, held: u32, pad_buttons: u32, raw_vks: &[u8]) -> bool {
    let now = Instant::now();
    watch(s, now);
    s.menu.last_pad_buttons = pad_buttons;
    let before = s.menu.last_vks.clone();
    s.menu.last_vks.clear();
    s.menu.last_vks.extend_from_slice(raw_vks);
    // The settings import's file dialog ran on a thread of its own: take its
    // result, and give the title and the menu nothing while it is open.
    if let Some(result) = share::take_picked() {
        let note = share::finish_pick(s, result);
        s.menu.note = Some(note);
        s.menu.held = held;
        s.menu.dialog_release = Some((now, now + DIALOG_RELEASE));
        if s.menu.open {
            show(s);
        }
        return true;
    }
    if share::picking() {
        s.menu.held = held;
        return true;
    }
    if let Some((started, until)) = s.menu.dialog_release {
        let dialog_held = held != 0 || pad_buttons != 0 || !raw_vks.is_empty();
        s.menu.dialog_release = release_step_bounded(started, until, now, dialog_held).map(|next| (started, next));
        // The wait can end by the cap with a key still down: remember it as
        // held, so the next poll does not take it for a fresh press.
        s.menu.held = held;
        return true;
    }
    // While listening for a keybind press, capture the next keyboard key.
    if s.menu.open
        && let Some(mut rb) = s.menu.rebind
    {
        if rb.wait_release {
            let _ = mouse::take_rebind_mouse_vk();
            if (held & CONFIRM) == 0 && raw_vks.is_empty() {
                rb.wait_release = false;
                s.menu.rebind = Some(rb);
            }
            s.menu.held = held;
            return true;
        }
        // Prefer a side/middle mouse button click or non-modifier keyboard key
        // if multiple keys are held at once, while still allowing standalone
        // Shift / Ctrl / Alt bindings.
        let is_modifier = |vk: u8| matches!(vk, 0x10..=0x12 | 0xA0..=0xA5);
        let key_vk = mouse::take_rebind_mouse_vk()
            .or_else(|| {
                raw_vks
                    .iter()
                    .copied()
                    .find(|&vk| vk != 0x79 && !is_modifier(vk))
            })
            .or_else(|| raw_vks.iter().copied().find(|&vk| vk != 0x79));
        if let Some(vk) = key_vk {
            s.menu.rebind = None;
            mouse::set_capturing_rebind(false);
            s.menu.rebind_swallow = Some(Swallow::start(held, pad_buttons, raw_vks, now));
            s.menu.held = held;
            let meta = mouse::CONTROLS[rb.control_idx];
            let ru = russian();
            if vk == 0x1B {
                s.menu.note = Some((if ru { "Переназначение отменено." } else { "Rebind cancelled." }).to_owned());
            } else if vk == 0x2E {
                match mouse::clear_control(meta.key) {
                    Ok(path) => {
                        s.menu.note = Some(if ru {
                            format!("Клавиша убрана: {} (сохранено в {}).", super::look::key_label(meta.key), path.file_name().unwrap_or_default().to_string_lossy())
                        } else {
                            format!("Cleared {} (saved to {}).", meta.label, path.file_name().unwrap_or_default().to_string_lossy())
                        });
                    }
                    Err(e) => {
                        s.menu.note = Some(format!("Cleared {} (save failed: {e}).", meta.label));
                    }
                }
            } else {
                match mouse::rebind_control(meta.key, vk) {
                    Ok((name, path)) => {
                        println!(
                            "controls       rebound {} -> {} (written to {})",
                            meta.key,
                            name,
                            path.display()
                        );
                        s.menu.note = Some(if ru {
                            format!("{}: {} (сохранено в {}).", super::look::key_label(meta.key), mouse::shown_key(&name), path.file_name().unwrap_or_default().to_string_lossy())
                        } else {
                            format!("Bound {} -> {} (saved to {}).", meta.label, mouse::shown_key(&name), path.file_name().unwrap_or_default().to_string_lossy())
                        });
                    }
                    Err(e) => {
                        s.menu.note = Some(format!(
                            "Bound {} live, but could not save controls.ini ({e}).",
                            meta.label
                        ));
                    }
                }
            }
            show(s);
        }
        return true;
    }

    if s.menu.open
        && let Some(ref sw) = s.menu.rebind_swallow
    {
        if !sw.active(held, pad_buttons, raw_vks, now) {
            s.menu.rebind_swallow = None;
            s.menu.held = held;
        } else {
            s.menu.held = held;
            return true;
        }
    }

    // The first start's question (`super::recommend::offer`): shown once the
    // title polls its input, what is held now not taken as a press.
    if s.menu.prompt_due && !s.menu.open {
        s.menu.prompt_due = false;
        if super::recommend::open(s, true) {
            s.menu.open = true;
            super::set_menu_open(true);
            s.menu.swallow = None;
            s.menu.held = held;
            show(s);
            return true;
        }
    }

    // LinkoArts: a LinkoArts server's welcome window: opened by itself once the player is in the
    // world while its greeting waits, and shown again when what the server said changes
    // (`super::welcome`, `super::look::greet`).
    if !classic(s) {
        let open = s.menu.open;
        match super::welcome::poll(s, now, open) {
            super::welcome::Poll::Open => {
                super::look::greet::open(s, super::look::greet::Step::Hello);
                open_ours(s, held);
                return true;
            }
            super::welcome::Poll::Forbidden => {
                super::look::greet::open(s, super::look::greet::Step::Forbidden);
                open_ours(s, held);
                return true;
            }
            // A place's menu (a bank, the licences, a dealer): the player menu at its page, unless
            // another window of F10's is open; «Взаимодействие», when the page is its own place's
            // act answered, makes way for it.
            super::welcome::Poll::Page(page) => {
                let made_way = super::look::rp::made_way(s);
                if !open || made_way || s.menu.look.player.open {
                    super::look::player::open_at(s, page);
                    if open {
                        show(s);
                    } else {
                        open_ours(s, held);
                    }
                    return true;
                }
            }
            super::welcome::Poll::Close => {
                close(s);
                return true;
            }
            super::welcome::Poll::Repaint => show(s),
            super::welcome::Poll::Nothing => {}
        }
    } else {
        super::welcome::poll_classic(s, now);
    }

    // LinkoArts: NVIDIA's shader heap below what the card wants: asked in a window of its own,
    // once a run, after the first start's question (`super::heap_ask`, `super::look::heap`).
    if !s.menu.open
        && !s.menu.prompt_due
        && s.menu.review.is_none()
        && !s.menu.look.heap.checked
        && let Some(ask) = super::heap_ask::check(s)
    {
        super::look::heap::open(s, ask);
        open_ours(s, held);
        return true;
    }
    // LinkoArts: the run before lost the GPU with Windows' GPU timeout short: asked to raise it, in
    // the same window, once a run (`super::tdr_ask`).
    if !s.menu.open
        && !s.menu.prompt_due
        && s.menu.review.is_none()
        && !s.menu.look.heap.tdr_checked
        && let Some(asked) = super::tdr_ask::check(s)
    {
        match asked {
            super::tdr_ask::Asked::Tdr(ask) => super::look::heap::open_tdr(s, ask),
            super::tdr_ask::Asked::Driver(version) => super::look::heap::open_driver(s, version),
        }
        open_ours(s, held);
        return true;
    }
    // How the raise went, once Windows' prompt is answered and `nv-profile` ended.
    if s.menu.look.heap.open && super::look::heap::poll(s) {
        show(s);
    }
    // LinkoArts: an RP server's window (the new character, knocked out, cash offered) opens by
    // itself and takes every key while open; knocked out, T opens the chat from it and it comes
    // back once the chat shuts (`super::look::rp`).
    if !classic(s) {
        if super::look::rp::tick(s, now) && s.menu.open {
            show(s);
        }
        // Shut by itself: the menu it was shuts too (unless another of ours took its place).
        if std::mem::take(&mut s.menu.look.rp.shut_self) && s.menu.open && !s.menu.look.player.open && !s.menu.look.greet.open && !s.menu.look.hud.chat_open {
            close(s);
        }
        if s.menu.look.rp.due && !s.menu.look.hud.chat_open {
            s.menu.look.player.open = false;
            s.menu.look.greet.open = false;
            s.menu.look.typing = None;
            super::look::rp::open(s);
            open_ours(s, held);
            return true;
        }
        if s.menu.look.rp.open && !s.menu.look.hud.chat_open {
            let fresh: Vec<u8> = raw_vks.iter().copied().filter(|vk| !before.contains(vk)).collect();
            let shift = raw_vks.iter().any(|vk| matches!(vk, 0x10 | 0xA0 | 0xA1));
            s.menu.held = held;
            if fresh.contains(&CHAT_VK) && s.menu.look.rp.face == super::look::rp::Face::Downed {
                s.menu.look.rp.open = false;
                s.menu.look.rp.due = true;
                if super::look::hud::open_chat(s) {
                    overlay::hide();
                    return true;
                }
                s.menu.look.rp.open = true;
                s.menu.look.rp.due = false;
            }
            let mut changed = !fresh.is_empty() && super::look::rp::keys(s, &fresh, shift);
            for ev in super::look::take_mouse() {
                changed |= super::look::rp::mouse(s, ev);
                if !s.menu.look.rp.open {
                    break;
                }
            }
            if !s.menu.look.rp.open {
                close(s);
            } else if changed {
                show(s);
            }
            return true;
        }
    }

    // LinkoArts: a screen of the MP platform's scripts (`super::look::platform`) opens by itself
    // when the script opens it, under the RP server's own windows, and takes every key while open.
    if !classic(s) {
        if super::look::platform::tick(s, now) && s.menu.open && s.menu.look.platform.open {
            show(s);
        }
        // The script shut it: the menu it was shuts too.
        if std::mem::take(&mut s.menu.look.platform.shut_self) && s.menu.open && !s.menu.look.player.open && !s.menu.look.greet.open && !s.menu.look.hud.chat_open {
            close(s);
        }
        if s.menu.look.platform.due && !s.menu.look.hud.chat_open && !s.menu.look.heap.open && !s.menu.look.greet.open {
            s.menu.look.player.open = false;
            s.menu.look.typing = None;
            super::look::platform::open(s);
            open_ours(s, held);
            return true;
        }
        if s.menu.look.platform.open && !s.menu.look.hud.chat_open {
            let fresh: Vec<u8> = raw_vks.iter().copied().filter(|vk| !before.contains(vk)).collect();
            let shift = raw_vks.iter().any(|vk| matches!(vk, 0x10 | 0xA0 | 0xA1));
            s.menu.held = held;
            let mut changed = !fresh.is_empty() && super::look::platform::keys(s, &fresh, shift);
            for ev in super::look::take_mouse() {
                changed |= super::look::platform::mouse(s, ev);
                if !s.menu.look.platform.open {
                    break;
                }
            }
            if !s.menu.look.platform.open {
                close(s);
            } else if changed {
                show(s);
            }
            return true;
        }
    }

    // LinkoArts: the chat's field takes every key while it is open; T opens it.
    super::look::hud::tick(s, now);
    if s.menu.look.hud.chat_open {
        let fresh: Vec<u8> = raw_vks.iter().copied().filter(|vk| !before.contains(vk)).collect();
        let shift = raw_vks.iter().any(|vk| matches!(vk, 0x10 | 0xA0 | 0xA1));
        if !fresh.is_empty() && !super::look::hud::chat_keys(s, &fresh, shift) {
            close(s);
        }
        s.menu.held = held;
        return true;
    }
    if raw_vks.contains(&CHAT_VK) && !before.contains(&CHAT_VK) && !s.menu.open && !classic(s) && super::look::hud::open_chat(s) {
        s.menu.open = true;
        super::set_menu_open(true);
        s.menu.swallow = None;
        s.menu.held = held;
        // The T that opened it is not typed into it.
        return true;
    }

    // LinkoArts RP: Y near another player opens «Взаимодействие» (`super::look::rp`, its own face of
    // the RP window, which takes the keys from then on).
    if raw_vks.contains(&NEAR_VK) && !before.contains(&NEAR_VK) && !s.menu.open && !classic(s) && super::look::rp::open_near(s, now) {
        open_ours(s, held);
        return true;
    }

    // LinkoArts: Home opens the player menu on a LinkoArts server (and shuts it); F10's own
    // menu is left alone. In solo play and on a host's own server Home is not ours. While a new
    // look is being seen Home opens the window that keeps it.
    if raw_vks.contains(&HOME_VK) && !before.contains(&HOME_VK) && !linkomods::editor_key_just_sent() {
        if s.menu.look.greet.open {
            // The greeting is answered only with «Далее».
            if s.menu.look.greet.step != super::look::greet::Step::Hello {
                close(s);
            }
            s.menu.held = held;
            return true;
        }
        if s.menu.look.player.open {
            close(s);
            s.menu.held = held;
            return true;
        }
        let lobby = linkomods::lobby();
        if !s.menu.open && !classic(s) && super::look::player::available(lobby.as_ref()) {
            if lobby.as_ref().and_then(|l| l.account.as_ref()).is_some_and(|a| a.preview) {
                super::look::greet::open(s, super::look::greet::Step::Keep);
            } else {
                super::look::player::open(s);
                super::look::player::home_known(s);
            }
            open_ours(s, held);
            return true;
        }
    }

    // LinkoArts: the player menu's own keys (its search, Tab, Page Up and Down, Backspace), and
    // «Готово» after a purchase shutting it.
    if s.menu.look.player.open && super::look::player::tick(s, now) {
        s.menu.held = held;
        return true;
    }
    if s.menu.look.player.open && !classic(s) {
        let fresh: Vec<u8> = raw_vks.iter().copied().filter(|vk| !before.contains(vk)).collect();
        if !fresh.is_empty() && super::look::player::keys(s, &fresh) {
            show(s);
        }
    }

    // LinkoArts: typing a lobby code in the new look takes the keyboard (the keys newly down);
    // a pad's B leaves it.
    if s.menu.open && !classic(s) && s.menu.look.typing.is_some() {
        let fresh: Vec<u8> = raw_vks.iter().copied().filter(|vk| !before.contains(vk)).collect();
        let back = held & !s.menu.held & BACK != 0;
        s.menu.held = held;
        if super::look::type_keys(s, &fresh, back) {
            show(s);
        }
        return true;
    }
    // LinkoArts: the search among the settings (`/` or Ctrl+F) takes the letters typed while it is
    // open, and Esc or a pad's B ends it; on the settings' own page only.
    if s.menu.open
        && !classic(s)
        && s.menu.rebind.is_none()
        && !s.menu.look.player.open
        && !s.menu.look.greet.open
        && !s.menu.look.heap.open
        && !s.menu.look.rp.open
        && !s.menu.look.platform.open
        && !s.menu.look.hud.chat_open
    {
        let fresh: Vec<u8> = raw_vks.iter().copied().filter(|vk| !before.contains(vk)).collect();
        let ctrl = raw_vks.iter().any(|vk| matches!(vk, 0x11 | 0xA2 | 0xA3));
        let shift = raw_vks.iter().any(|vk| matches!(vk, 0x10 | 0xA0 | 0xA1));
        let back = s.menu.look.search.is_some() && held & !s.menu.held & BACK != 0;
        if (!fresh.is_empty() || back) && super::look::search_keys(s, &fresh, ctrl, shift, back) {
            // What the keys would also do in the menu (Esc's closing, a letter's tab) is not done.
            s.menu.held = held;
            show(s);
            return true;
        }
    }
    let pressed = held & !s.menu.held;
    s.menu.held = held;
    if pressed & FIRST_PERSON != 0
        && let Some(o) = s.opts.iter().position(|o| o.def.target == Target::FirstPerson)
    {
        // Its choices are off, on.
        change(s, o, Some(usize::from(!crate::firstperson::on())));
        if s.menu.open {
            show(s);
        }
    }
    let open_requested = OPEN_REQUESTED.swap(false, Ordering::AcqRel);
    if open_requested || pressed & TOGGLE != 0 {
        if !s.menu.open {
            s.menu.open = true;
            super::set_menu_open(true);
            #[cfg(windows)]
            mouse::on_settings_opened();
            s.menu.swallow = None;
            show(s);
        } else if !open_requested {
            close(s);
        }
        return true;
    }
    if !s.menu.open {
        let snapshot = s.menu.swallow.as_ref().map(|sw| (sw.actions, sw.pad_buttons));
        let (block, expired_while_held) = post_close_step(&mut s.menu.swallow, held, pad_buttons, raw_vks, now);
        if expired_while_held && let Some((actions, sw_pad)) = snapshot {
            tracing::warn!(
                actions = held & actions,
                pad_buttons = pad_buttons & sw_pad,
                "settings menu: post-close input swallow expired after {} ms with closing input still held",
                SWALLOW_MAX.as_millis()
            );
        }
        return block;
    }
    let mut act = pressed;
    match s.menu.repeat {
        _ if pressed & DIRECTIONS != 0 => {
            let d = pressed & DIRECTIONS;
            s.menu.repeat = Some((d & d.wrapping_neg(), now + REPEAT_AFTER));
        }
        Some((d, _)) if held & d == 0 => s.menu.repeat = None,
        Some((d, at)) if now >= at => {
            act |= d;
            s.menu.repeat = Some((d, now + REPEAT_EVERY));
        }
        _ => {}
    }
    // LinkoArts: what the mouse did over the menu since the last poll (the new look's).
    let clicks = super::look::take_mouse();
    if s.menu.open && !classic(s) && !clicks.is_empty() {
        let mut changed = false;
        for ev in clicks {
            changed |= super::look::mouse(s, ev);
            if !s.menu.open {
                break;
            }
        }
        if changed && s.menu.open {
            show(s);
        }
    }
    if act != 0 {
        act_on(s, act);
    }
    if s.menu.open && (act != 0 || s.menu.playtime != crate::playtime::minutes(now)) {
        show(s);
    }
    true
}

/// LinkoArts: the menu opened as one of ours (the welcome window, the player menu), the press
/// that opened it not taken for one in it.
fn open_ours(s: &mut State, held: u32) {
    s.menu.open = true;
    super::set_menu_open(true);
    #[cfg(windows)]
    mouse::on_settings_opened();
    s.menu.swallow = None;
    s.menu.held = held;
    show(s);
}

pub(super) fn close(s: &mut State) {
    s.menu.open = false;
    s.menu.look.player.open = false;
    s.menu.look.greet.open = false;
    s.menu.look.heap.open = false;
    s.menu.look.rp.open = false;
    s.menu.look.platform.open = false;
    if s.menu.look.hud.chat_open {
        super::look::hud::close_chat(s);
    }
    s.menu.review = None;
    s.menu.look.choosing = None;
    super::set_menu_open(false);
    s.menu.edit = None;
    s.menu.rebind = None;
    s.menu.rebind_swallow = None;
    s.menu.dialog_release = None;
    mouse::set_capturing_rebind(false);
    s.menu.repeat = None;
    s.menu.note = None;
    s.menu.swallow = Some(Swallow::start(
        s.menu.held,
        s.menu.last_pad_buttons,
        &s.menu.last_vks,
        Instant::now(),
    ));
    overlay::hide();
}

fn keep_cursor_in_view(s: &mut State) {
    let page = s.menu.page;
    let at = s.menu.cursor[page];
    let top = &mut s.menu.top[page];
    if at < *top {
        *top = at;
    } else if at >= *top + VISIBLE {
        *top = at + 1 - VISIBLE;
    }
}

fn act_on(s: &mut State, act: u32) {
    // LinkoArts: the shader heap's window, the welcome window, then the player menu (Home), take
    // the press while open.
    if s.menu.look.heap.open {
        super::look::heap::act_on(s, act);
        return;
    }
    if s.menu.look.greet.open {
        super::look::greet::act_on(s, act);
        return;
    }
    if s.menu.look.player.open {
        super::look::player::act_on(s, act);
        return;
    }
    if s.menu.review.is_some() {
        super::recommend::act_on(s, act);
        return;
    }
    if !classic(s) {
        super::look::act_on(s, act);
        return;
    }
    let page = s.menu.page;
    if page == TAB_CONTROLS {
        act_on_controls(s, act);
        return;
    }
    if page == TAB_MODS {
        linkomods::act_on(s, act);
        return;
    }
    let list = on_page(s, page);
    let at = s.menu.cursor[page].min(list.len().saturating_sub(1));
    let Some(&o) = list.get(at) else { return };
    s.menu.note = None;
    if o == STYLE_ROW && act & CONFIRM != 0 {
        switch_style(s);
        return;
    }
    if o == EXPORT_ROW && act & CONFIRM != 0 {
        s.menu.note = Some(share::export(s));
        return;
    }
    if o == IMPORT_ROW && act & CONFIRM != 0 {
        s.menu.note = Some(share::start_import(s));
        return;
    }
    if o == RECOMMEND_ROW && act & CONFIRM != 0 {
        super::recommend::open(s, false);
        return;
    }
    if let Some(e) = s.menu.edit.filter(|_| !special(o)) {
        let def = s.opts[o].def;
        let n = def.choices.len() + 1;
        if act & (UP | LEFT) != 0 {
            s.menu.edit = Some(step_choice(def, e, n - 1, n));
        } else if act & (DOWN | RIGHT) != 0 {
            s.menu.edit = Some(step_choice(def, e, 1, n));
        } else if act & CONFIRM != 0 {
            s.menu.edit = None;
            if !hidden(def, e) {
                change(s, o, pick(e));
            }
        } else if act & BACK != 0 {
            s.menu.edit = None;
        }
        return;
    }
    if act & UP != 0 {
        s.menu.cursor[page] = (at + list.len() - 1) % list.len();
    } else if act & DOWN != 0 {
        s.menu.cursor[page] = (at + 1) % list.len();
    } else if act & (LEFT | PREV_PAGE) != 0 {
        s.menu.page = (page + PAGE_COUNT - 1) % PAGE_COUNT;
    } else if act & (RIGHT | NEXT_PAGE) != 0 {
        s.menu.page = (page + 1) % PAGE_COUNT;
    } else if act & CONFIRM != 0 && !special(o) && super::server_holds(s.opts[o].def).is_some() {
        s.menu.note = Some(larp_core::i18n::text("look.server_holds").to_owned());
    } else if act & CONFIRM != 0 && !special(o) {
        match s.opts[o].def.env.filter(|_| s.opts[o].env.is_some()) {
            Some(var) => {
                s.menu.note = Some(larp_core::i18n::format("menu.note.fixed_by_env", &[&var]));
            }
            None => {
                let opt = &s.opts[o];
                let current = index(opt.wanted);
                // VODKA's: a Native kept may be another console's or another upscaler's. The
                // list opens on what is in effect, and the file stays as it is.
                s.menu.edit = Some(if hidden(opt.def, current) {
                    index(opt.def.choices.iter().position(|c| c.text == "quality"))
                } else {
                    current
                });
            }
        }
    } else if act & BACK != 0 {
        close(s);
        return;
    }
    keep_cursor_in_view(s);
}

fn control_choice_count(row: ControlRow) -> usize {
    match row {
        ControlRow::Enabled
        | ControlRow::InvertY
        | ControlRow::WheelInvert
        | ControlRow::KeyboardDriving
        | ControlRow::ResetDefaults => 2,
        ControlRow::VehicleAutoCenter | ControlRow::Profile => 3,
        ControlRow::Sensitivity => SENS_STEPS.len(),
        ControlRow::Bind(_) => 0,
    }
}

fn control_current_edit_idx(row: ControlRow) -> usize {
    match row {
        ControlRow::Profile => mouse::Profile::ALL
            .iter()
            .position(|&p| p == mouse::profile())
            .unwrap_or(0),
        ControlRow::Enabled => usize::from(mouse::live_enabled()),
        ControlRow::Sensitivity => nearest_sens_idx(mouse::look_sensitivity()),
        ControlRow::InvertY => usize::from(mouse::look_invert_y()),
        ControlRow::WheelInvert => usize::from(mouse::wheel_invert()),
        ControlRow::VehicleAutoCenter => match mouse::vehicle_auto_center_mode() {
            mouse::AutoCenterMode::Off => 0,
            mouse::AutoCenterMode::Auto => 1,
            mouse::AutoCenterMode::On => 2,
        },
        ControlRow::KeyboardDriving => usize::from(mouse::keyboard_driving_wanted()),
        ControlRow::ResetDefaults => 0,
        ControlRow::Bind(_) => 0,
    }
}

fn control_edit_choice_text(row: ControlRow, idx: usize) -> String {
    match row {
        ControlRow::Profile => mouse::Profile::ALL[idx.min(mouse::Profile::ALL.len() - 1)]
            .label()
            .to_owned(),
        ControlRow::Enabled
        | ControlRow::InvertY
        | ControlRow::WheelInvert => {
            if idx == 0 {
                "off".to_owned()
            } else {
                "on".to_owned()
            }
        }
        ControlRow::KeyboardDriving => larp_core::i18n::text(if idx == 0 {
            "menu.choice.off"
        } else {
            "menu.choice.on"
        })
        .to_owned(),
        ControlRow::VehicleAutoCenter => auto_center_text(idx),
        ControlRow::Sensitivity => format!("{:.2}", SENS_STEPS[idx.min(SENS_STEPS.len() - 1)]),
        ControlRow::ResetDefaults => match idx {
            1 => "Classic PC".to_owned(),
            _ => "cancel".to_owned(),
        },
        ControlRow::Bind(_) => String::new(),
    }
}

fn apply_control_edit(s: &mut State, row: ControlRow, idx: usize) {
    let res = match row {
        ControlRow::Profile => {
            let p = mouse::Profile::ALL[idx.min(mouse::Profile::ALL.len() - 1)];
            if p == mouse::profile() {
                return;
            }
            mouse::set_profile(p).map(|path| {
                format!(
                    "Controls profile -> {} ({}){}",
                    p.label(),
                    path.file_name().unwrap_or_default().to_string_lossy(),
                    if p == mouse::Profile::Custom {
                        ": bindings kept."
                    } else {
                        ": all bindings replaced."
                    }
                )
            })
        }
        ControlRow::Enabled => {
            let on = idx != 0;
            mouse::set_live_enabled(on).map(|p| {
                format!(
                    "Mouse & keyboard -> {} ({})",
                    if on { "on" } else { "off" },
                    p.file_name().unwrap_or_default().to_string_lossy()
                )
            })
        }
        ControlRow::Sensitivity => {
            let sens = SENS_STEPS[idx.min(SENS_STEPS.len() - 1)];
            mouse::set_sensitivity(sens).map(|p| {
                format!(
                    "Mouse sensitivity -> {sens:.2} ({})",
                    p.file_name().unwrap_or_default().to_string_lossy()
                )
            })
        }
        ControlRow::InvertY => {
            let on = idx != 0;
            mouse::set_invert_y(on).map(|p| {
                format!(
                    "Invert mouse Y -> {} ({})",
                    if on { "on" } else { "off" },
                    p.file_name().unwrap_or_default().to_string_lossy()
                )
            })
        }
        ControlRow::WheelInvert => {
            let on = idx != 0;
            mouse::set_wheel_invert(on).map(|p| {
                format!(
                    "Invert wheel scroll -> {} ({})",
                    if on { "on" } else { "off" },
                    p.file_name().unwrap_or_default().to_string_lossy()
                )
            })
        }
        ControlRow::VehicleAutoCenter => {
            let mode = match idx {
                0 => mouse::AutoCenterMode::Off,
                1 => mouse::AutoCenterMode::Auto,
                _ => mouse::AutoCenterMode::On,
            };
            mouse::set_vehicle_auto_center_mode(mode).map(|p| {
                format!(
                    "Vehicle auto-center -> {} ({})",
                    mode.as_str(),
                    p.file_name().unwrap_or_default().to_string_lossy()
                )
            })
        }
        ControlRow::KeyboardDriving => {
            let on = idx != 0;
            mouse::set_keyboard_driving(on).map(|p| {
                let value = larp_core::i18n::text(if on { "menu.choice.on" } else { "menu.choice.off" });
                let file = p.file_name().unwrap_or_default().to_string_lossy();
                larp_core::i18n::format(
                    "controls.saved.keyboard_driving",
                    &[&value, &file],
                )
            })
        }
        ControlRow::ResetDefaults => match idx {
            1 => mouse::reset_defaults().map(|p| {
                format!(
                    "Reset all controls to Classic PC defaults ({}).",
                    p.file_name().unwrap_or_default().to_string_lossy()
                )
            }),
            _ => return,
        },
        ControlRow::Bind(_) => return,
    };
    match res {
        Ok(msg) => {
            println!("controls       menu: {msg}");
            s.menu.note = Some(msg);
        }
        Err(e) => {
            s.menu.note = Some(format!(
                "Applied live, but failed to save controls.ini ({e})."
            ));
        }
    }
}

/// LinkoArts: the new look starts listening for control `idx`'s new key, as the Controls
/// page's rows do.
pub(super) fn start_rebind(s: &mut State, idx: usize) {
    mouse::set_capturing_rebind(true);
    s.menu.rebind = Some(Rebind { control_idx: idx, wait_release: true });
    s.menu.note = Some(if russian() {
        "Нажмите новую клавишу или кнопку мыши (средняя, 4, 5). Esc - отмена, Delete - убрать.".to_owned()
    } else {
        "Press any keyboard key or Mouse3/4/5 (Esc cancels, Del clears).".to_owned()
    });
}

/// The control whose new key is being listened for, if one is.
pub(super) fn rebinding(s: &State) -> Option<usize> {
    s.menu.rebind.map(|r| r.control_idx)
}

/// Changes keyboard driving from either menu style. It applies at once.
pub(super) fn set_keyboard_driving(s: &mut State, on: bool) {
    apply_control_edit(s, ControlRow::KeyboardDriving, usize::from(on));
}

fn act_on_controls(s: &mut State, act: u32) {
    let rows = control_rows();
    let at = s.menu.cursor[TAB_CONTROLS].min(rows.len().saturating_sub(1));
    let Some(&cur) = rows.get(at) else { return };
    s.menu.note = None;

    if let Some(e) = s.menu.edit {
        let n = control_choice_count(cur);
        if act & (UP | LEFT) != 0 {
            s.menu.edit = Some((e + n - 1) % n);
        } else if act & (DOWN | RIGHT) != 0 {
            s.menu.edit = Some((e + 1) % n);
        } else if act & CONFIRM != 0 {
            s.menu.edit = None;
            apply_control_edit(s, cur, e);
        } else if act & BACK != 0 {
            s.menu.edit = None;
        }
        return;
    }

    if act & UP != 0 {
        s.menu.cursor[TAB_CONTROLS] = (at + rows.len() - 1) % rows.len();
    } else if act & DOWN != 0 {
        s.menu.cursor[TAB_CONTROLS] = (at + 1) % rows.len();
    } else if act & (LEFT | PREV_PAGE) != 0 {
        s.menu.page = (TAB_CONTROLS + PAGE_COUNT - 1) % PAGE_COUNT;
    } else if act & (RIGHT | NEXT_PAGE) != 0 {
        s.menu.page = (TAB_CONTROLS + 1) % PAGE_COUNT;
    } else if act & CONFIRM != 0 {
        match cur {
            ControlRow::Enabled if mouse::controls_mode() == mouse::ControlsMode::Pad => {
                s.menu.note = Some(
                    "Fixed by LARP_CONTROLS=pad in the environment: not changed here.".to_owned(),
                );
            }
            ControlRow::Bind(control_idx) => {
                mouse::set_capturing_rebind(true);
                s.menu.rebind = Some(Rebind {
                    control_idx,
                    wait_release: true,
                });
                s.menu.note = Some(
                    "Press any keyboard key or Mouse3/4/5 (Esc cancels, Del clears).".to_owned(),
                );
            }
            _ => {
                s.menu.edit = Some(control_current_edit_idx(cur));
            }
        }
    } else if act & BACK != 0 {
        close(s);
        return;
    }
    keep_cursor_in_view(s);
}

/// The file's value of option `o` becomes `to`: written to the file at
/// once, and given to the title at once or at the next start.
pub(super) fn change(s: &mut State, o: usize, to: Pick) {
    change_in(s, o, to, false);
}

/// [`change`] of one option of several given at once (an import, a preset, the recommended
/// settings, «Применить изменения» with more than one pick): an untested option waits for the next
/// start (`Opt::when_in_batch`).
pub(super) fn change_batch(s: &mut State, o: usize, to: Pick) {
    change_in(s, o, to, true);
}

fn change_in(s: &mut State, o: usize, to: Pick, batch: bool) {
    let opt = &mut s.opts[o];
    if opt.wanted == to {
        return;
    }
    let (was, def) = (opt.text(opt.wanted), opt.def);
    opt.wanted = to;
    let text = to.map_or("default", |i| def.choices[i].text);
    // Written into the file as it is on the disk now (a launcher's edit since the start stays),
    // and only if it did not change meanwhile (`save_choice`). Not written, the choice is still
    // kept for this run and given to the title, and the menu says so.
    let saved = match save_choice(&s.path, &mut s.file, def, text) {
        Ok(()) => format!("written to {}", s.path.display()),
        Err(e) => {
            s.file.set(def.key, text, def.page);
            s.menu.note = Some("Could not save settings.ini. Check file access and try again.".into());
            tracing::warn!(path = %s.path.display(), %e, "settings: menu choice not saved");
            format!("not written to {} ({e})", s.path.display())
        }
    };
    let when = give(s, o, to, batch);
    println!(
        "settings       menu: {} {} -> {}, {when}; {saved}",
        def.key,
        was,
        s.opts[o].text(to)
    );
}

/// Option `o`, whose file value is `to` now, given to the title: at once, at its frame reset or
/// at the next start, as the option takes effect; what says which.
fn give(s: &mut State, o: usize, to: Pick, batch: bool) -> String {
    let def = s.opts[o].def;
    let opt = &mut s.opts[o];
    match if batch { opt.when_in_batch(s.live) } else { opt.when(s.live) } {
        w @ (When::Now | When::Reset) if !def.target.in_block() => {
            opt.running = to;
            super::ours(def, to.map(|i| def.choices[i].value));
            // VODKA 0.9.0: the upscaler bypasses the title's settings manager; an explicit TAA
            // Off is given again when it is switched either way (camera jitter kept).
            if def.target == Target::Upscaler && s.live && super::queue_taa_for_switch(&mut s.opts) {
                QUEUED.store(true, std::sync::atomic::Ordering::Release);
            }
            if w == When::Now {
                "at once, by the layer"
            } else {
                "at the title's frame reset, which the layer asks for"
            }
            .to_owned()
        }
        w @ (When::Now | When::Reset) => {
            opt.queued = Some(to);
            QUEUED.store(true, std::sync::atomic::Ordering::Release);
            if w == When::Now {
                "at once"
            } else {
                "at once, by the title's frame reset"
            }
            .to_owned()
        }
        When::Start(why) => format!("at the next start ({why})"),
    }
}

/// LinkoArts: how often the settings files are looked at for another program's write.
const WATCH_EVERY: Duration = Duration::from_millis(1500);

/// A file's time of writing and length, if it is there.
fn stamp(path: &std::path::Path) -> Option<(std::time::SystemTime, u64)> {
    let m = std::fs::metadata(path).ok()?;
    Some((m.modified().ok()?, m.len()))
}

/// LinkoArts: about every [`WATCH_EVERY`], `settings.ini`, `menu_style.ini` and `controls.ini`
/// looked at; one written since (by LinkoArts Launcher while the game runs, or by the menu
/// itself, which reads back as it was) is read again: the options take effect as they do when
/// picked (or at the next start, as the menu says), the menu's style at once, the keys at once.
/// Nothing is written in answer, so the launcher and the game never write over each other in turn.
pub(super) fn watch(s: &mut State, now: Instant) {
    if s.menu.files_at.is_some_and(|at| now.saturating_duration_since(at) < WATCH_EVERY) {
        return;
    }
    s.menu.files_at = Some(now);
    // The controls' store is locked after the settings' state (as every key edit from the menu does).
    let paths = [s.path.clone(), super::menu_path(&s.path), mouse::controls_path()];
    for (i, path) in paths.iter().enumerate() {
        let seen = stamp(path);
        let before = std::mem::replace(&mut s.menu.files[i], seen);
        // The first look only notes them: the start read them already.
        if before.is_none() || before == seen || seen.is_none() {
            continue;
        }
        match i {
            0 => reload_settings(s),
            1 => s.menu.values = None,
            _ => {
                if mouse::reload_controls() {
                    println!("settings       controls.ini changed by another program, its keys taken");
                }
            }
        }
        if s.menu.open {
            show(s);
        }
    }
}

/// LinkoArts: `settings.ini` read again ([`watch`]): each option whose value it changed takes
/// effect as when picked ([`give`]); a pick not applied yet that the file now has is dropped.
fn reload_settings(s: &mut State) {
    let Ok(Some(text)) = super::read_settings(&s.path) else { return };
    let file = file::File::parse(&text);
    let mut now: Vec<Pick> = vec![None; s.opts.len()];
    for e in file.entries() {
        if super::LAYER_KEYS.contains(&e.key) {
            continue;
        }
        // (An option given at the launch is not read from the file.)
        if let Some(o) = s.opts.iter().position(|o| o.def.key == e.key && !o.def.at_launch()) {
            now[o] = super::parse(s.opts[o].def, e.value).unwrap_or(s.opts[o].wanted);
        }
    }
    s.file = file;
    let batch = now.iter().enumerate().filter(|(o, to)| **to != s.opts[*o].wanted).count() > 1;
    for (o, to) in now.into_iter().enumerate() {
        if to == s.opts[o].wanted {
            continue;
        }
        let was = s.opts[o].text(s.opts[o].wanted);
        s.opts[o].wanted = to;
        let when = give(s, o, to, batch);
        println!("settings       {}: {} {} -> {}, by another program, {when}", s.path.display(), s.opts[o].def.key, was, s.opts[o].text(to));
    }
}

/// Words / characters of `text` in lines of at most `width` display columns.
pub(super) fn wrap(text: &str, width: usize) -> Vec<String> {
    let mut lines = vec![String::new()];
    let mut col = 0usize;
    let mut is_first_word = true;
    for word in text.split_whitespace() {
        let word_w = larp_core::i18n::display_width(word);
        let need_space = usize::from(!is_first_word && col > 0);
        if col > 0 && col + need_space + word_w <= width {
            let line = lines.last_mut().expect("one line at least");
            if need_space > 0 {
                line.push(' ');
                col += 1;
            }
            line.push_str(word);
            col += word_w;
        } else if word_w <= width {
            if col > 0 {
                lines.push(String::new());
            }
            let line = lines.last_mut().expect("one line at least");
            line.push_str(word);
            col = word_w;
        } else {
            // Long CJK run or unspaced token: break on char boundaries by display width.
            if col > 0 && need_space > 0 {
                let first_cw = word.chars().next().map_or(1, larp_core::i18n::char_width);
                if col + 1 + first_cw <= width {
                    lines.last_mut().expect("one line at least").push(' ');
                    col += 1;
                } else {
                    lines.push(String::new());
                    col = 0;
                }
            }
            for ch in word.chars() {
                let cw = larp_core::i18n::char_width(ch);
                if col > 0 && col + cw > width {
                    lines.push(String::new());
                    col = 0;
                }
                lines.last_mut().expect("one line at least").push(ch);
                col += cw;
            }
        }
        is_first_word = false;
    }
    lines
}

fn span(column: u16, text: impl Into<String>, tone: Tone) -> Span {
    Span {
        column,
        text: text.into(),
        tone,
    }
}

fn row(band: Band, spans: Vec<Span>) -> Row {
    Row { band, spans }
}

fn rule() -> Row {
    row(Band::Rule, Vec::new())
}

fn when_text(when: When) -> (&'static str, Tone) {
    match when {
        When::Now => (larp_core::i18n::text("menu.when.now"), Tone::Now),
        When::Reset => (larp_core::i18n::text("menu.when.reset"), Tone::Now),
        When::Start(_) => (larp_core::i18n::text("menu.when.start"), Tone::Later),
    }
}

pub(super) fn setting_label(def: &larp_game::settings::Setting) -> &str {
    let (key, _) = larp_game::settings::message_keys(def.key);
    larp_core::i18n::lookup(&key).unwrap_or(def.label)
}

pub(super) fn setting_about(def: &larp_game::settings::Setting) -> &str {
    let (_, key) = larp_game::settings::message_keys(def.key);
    larp_core::i18n::lookup(&key).unwrap_or(def.about)
}

/// The tabs' names, as message keys. The Controls tab shares its name with
/// the new look's (`look.tab.controls`), which every locale translates.
const PAGE_NAMES: [&str; 3] = [
    "menu.page.picture",
    "look.tab.controls",
    "menu.page.untested",
];

fn title_row(page: usize) -> Row {
    let mut title = vec![span(1, larp_core::i18n::text("menu.title"), Tone::Heading)];
    let translated = PAGE_NAMES.map(larp_core::i18n::text);
    let page_names = [translated[0], translated[1], translated[2], "Linkomods"];
    let tabs_width: u16 = page_names
        .iter()
        .map(|name| larp_core::i18n::display_width(name) as u16 + 4)
        .sum();
    let mut column = (COLUMNS - 2).saturating_sub(tabs_width);
    for (i, name) in page_names.iter().enumerate() {
        let tone = if i == page { Tone::Value } else { Tone::Dim };
        let text = if i == page {
            format!("[{name}]")
        } else {
            format!(" {name} ")
        };
        let width = larp_core::i18n::display_width(&text) as u16 + 2;
        title.push(span(column, text, tone));
        column += width;
    }
    row(Band::Title, title)
}

/// LinkoArts: the menu speaks Russian (the Controls page's rows have no catalog keys).
fn russian() -> bool {
    larp_core::i18n::language() == "ru"
}

/// The vehicle camera's auto-center choice `idx` (0 off, 1 auto, 2 on), as the menu shows it.
fn auto_center_text(idx: usize) -> String {
    let ru = russian();
    let text = match idx {
        0 => ["off", "выкл"],
        1 => ["auto (1.5s)", "авто (1.5 с)"],
        _ => ["on", "вкл (как в игре)"],
    };
    text[usize::from(ru)].to_owned()
}

fn control_row_info(item: ControlRow) -> (&'static str, String, &'static str, &'static str) {
    let on_off = |v: bool| if v { "on".to_owned() } else { "off".to_owned() };
    match item {
        ControlRow::Profile => (
            "Controls profile",
            mouse::profile().label().to_owned(),
            "preset",
            "Classic PC is the default. Shift runs, Ctrl crouches, and middle click switches panels while Tab is held. Picking a preset replaces every binding.",
        ),
        ControlRow::Enabled => (
            "Mouse & keyboard",
            on_off(mouse::live_enabled()),
            if mouse::controls_mode() == mouse::ControlsMode::Pad {
                "env"
            } else {
                "now"
            },
            "Enable PC mouse & keyboard input (controllers still work; LARP_CONTROLS=pad locks off).",
        ),
        ControlRow::Sensitivity => (
            "Mouse sensitivity",
            format!("{:.2}", mouse::look_sensitivity()),
            "now",
            "Mouse look speed multiplier (works for both stick and direct camera; [ and ] adjust live).",
        ),
        ControlRow::InvertY => (
            "Invert mouse Y",
            on_off(mouse::look_invert_y()),
            "now",
            "Invert vertical mouse camera look.",
        ),
        ControlRow::WheelInvert => (
            "Invert wheel scroll",
            on_off(mouse::wheel_invert()),
            "now",
            "Reverse scroll wheel direction for weapon/radio cycling.",
        ),
        ControlRow::VehicleAutoCenter => (
            if russian() {
                "Выравнивание камеры"
            } else {
                "Vehicle auto-center"
            },
            auto_center_text(match mouse::vehicle_auto_center_mode() {
                mouse::AutoCenterMode::Off => 0,
                mouse::AutoCenterMode::Auto => 1,
                mouse::AutoCenterMode::On => 2,
            }),
            if crate::vehicle::auto_center_hook_active() {
                "now"
            } else {
                "restart"
            },
            if russian() {
                "Камера за машиной: вкл - как в игре; авто - встаёт за машину через 1.5 с после мыши; выкл - остаётся, куда повернули. Сразу; F8 - по кругу."
            } else {
                "Vehicle camera auto-center: on (stock), auto (1.5s mouse hold), or off. Changes at once; F8 cycles it."
            },
        ),
        ControlRow::KeyboardDriving => (
            larp_core::i18n::text("controls.keyboard_driving.label"),
            larp_core::i18n::text(if mouse::keyboard_driving_wanted() { "menu.choice.on" } else { "menu.choice.off" }).to_owned(),
            // (Never "restart": it applies at once, or this build of the title does not have it.)
            "now",
            larp_core::i18n::text("controls.about.keyboard_driving"),
        ),
        ControlRow::Bind(i) => {
            let m = mouse::CONTROLS[i];
            (m.label, mouse::format_binding(m.key), "rebind", m.about)
        }
        ControlRow::ResetDefaults => (
            "Reset / Preset",
            "choose...".to_owned(),
            "action",
            "Reset to the Classic PC layout and default mouse settings.",
        ),
    }
}

fn show_controls(s: &State) {
    let list = control_rows();
    let at = s.menu.cursor[TAB_CONTROLS].min(list.len().saturating_sub(1));
    let top = s.menu.top[TAB_CONTROLS];
    let mut rows = Vec::new();
    rows.push(title_row(TAB_CONTROLS));
    rows.push(row(
        Band::Plain,
        vec![
            span(
                1,
                "Live Mouse & Keyboard settings (saved to controls.ini).",
                Tone::Dim,
            ),
            span(WHEN_AT + 6, format!("{}/{}", at + 1, list.len()), Tone::Dim),
        ],
    ));
    rows.push(rule());

    for slot in 0..VISIBLE {
        let Some(&item) = list.get(top + slot) else {
            rows.push(row(Band::Plain, Vec::new()));
            continue;
        };
        let selected = top + slot == at;
        let (label, value, tag, _) = control_row_info(item);
        let label_tone = if selected { Tone::Heading } else { Tone::Text };
        let mut spans = vec![span(LABEL_AT, label, label_tone)];
        let tag_tone = match tag {
            "env" => Tone::Fixed,
            "restart" => Tone::Later,
            _ => Tone::Now,
        };
        if selected && s.menu.rebind.is_some() {
            spans.push(span(VALUE_AT, "[ Press key... ]", Tone::Later));
            spans.push(span(WHEN_AT, "listening", Tone::Later));
        } else if selected && let Some(e) = s.menu.edit {
            spans.push(span(
                VALUE_AT,
                format!("< {} >", control_edit_choice_text(item, e)),
                Tone::Value,
            ));
            spans.push(span(WHEN_AT, tag, tag_tone));
        } else {
            spans.push(span(VALUE_AT, value, Tone::Value));
            spans.push(span(WHEN_AT, tag, tag_tone));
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
    let selected_about = list
        .get(at)
        .map(|&item| control_row_info(item).3)
        .unwrap_or("");
    let mut about = wrap(selected_about, (COLUMNS - 2) as usize);
    about.resize(ABOUT_ROWS, String::new());
    for line in about.into_iter().take(ABOUT_ROWS) {
        rows.push(row(Band::Plain, vec![span(1, line, Tone::Text)]));
    }

    let effect_text = if s.menu.rebind.is_some() {
        "Press any keyboard key or Mouse3/4/5 to bind. Esc cancels; Delete clears the binding.".to_owned()
    } else if let Some(ControlRow::Bind(i)) = list.get(at).copied() {
        format!(
            "Default: {}. Applies immediately and updates controls.ini (keycap prompts update on restart).",
            mouse::default_hint_text(mouse::profile(), mouse::CONTROLS[i].key)
                .unwrap_or_else(|| mouse::CONTROLS[i].default_text.to_owned())
        )
    } else {
        "Applies immediately and updates controls.ini. Hotkeys while captured: [ / ] adjust sensitivity."
            .to_owned()
    };
    let mut effect = wrap(&effect_text, (COLUMNS - 2) as usize);
    effect.resize(EFFECT_ROWS, String::new());
    for line in effect.into_iter().take(EFFECT_ROWS) {
        rows.push(row(
            Band::Plain,
            vec![span(
                1,
                line,
                if s.menu.rebind.is_some() {
                    Tone::Later
                } else {
                    Tone::Now
                },
            )],
        ));
    }

    let max_status = (COLUMNS - 2) as usize;
    let mut status = s
        .menu
        .note
        .clone()
        .unwrap_or_else(|| format!("File: {}", mouse::controls_path().display()));
    if status.len() > max_status {
        let keep = max_status.saturating_sub(3);
        let tail: String = status
            .chars()
            .rev()
            .take(keep)
            .collect::<Vec<_>>()
            .into_iter()
            .rev()
            .collect();
        status = format!("...{tail}");
    }
    rows.push(row(Band::Plain, vec![span(1, status, Tone::Later)]));
    rows.push(rule());
    let hints = if s.menu.rebind.is_some() {
        "Press new key/Mouse3-5   Esc cancel   Delete clear"
    } else if s.menu.edit.is_some() {
        "Left/Right choose   A/Enter set   B/Esc cancel"
    } else {
        "Up/Down move  Left/Right tab  Enter edit/rebind  Esc close  F10 hide"
    };
    rows.push(row(Band::Plain, vec![span(1, hints, Tone::Dim)]));
    show_rows(rows, s);
}

pub(super) fn playtime_line(s: &State) -> Option<String> {
    let minutes = s.menu.playtime?;
    let time = |minutes: u64| format!("{}:{:02}", minutes / 60, minutes % 60);
    let total = minutes.total.map_or_else(|| "?".to_owned(), time);
    Some(larp_core::i18n::format("menu.playtime", &[&time(minutes.session), &total]))
}

fn show_rows(mut rows: Vec<Row>, s: &State) {
    if let Some(line) = playtime_line(s) {
        rows.push(row(Band::Plain, vec![span(1, line, Tone::Dim)]));
    }
    overlay::show(Panel { columns: COLUMNS, rows });
}

/// The menu as it stands, shown from the next present: the new look, or
/// the classic panel if it is chosen or the new look cannot be painted.
fn show(s: &mut State) {
    s.menu.playtime = crate::playtime::minutes(Instant::now());
    if s.menu.review.is_some() {
        super::recommend::show(s);
        return;
    }
    if s.menu.look.hud.chat_open {
        // The chat draws itself on the left; nothing in the middle.
        overlay::hide();
        return;
    }
    if s.menu.look.heap.open && super::look::heap::show(s) {
        return;
    }
    if s.menu.look.rp.open && super::look::rp::show(s) {
        return;
    }
    if s.menu.look.platform.open && super::look::platform::show(s) {
        return;
    }
    if s.menu.look.greet.open && super::look::greet::show(s) {
        return;
    }
    if s.menu.look.player.open && super::look::player::show(s) {
        return;
    }
    if !classic(s) && super::look::show(s) {
        return;
    }
    show_classic(s);
}

/// The classic panel for the menu as it stands.
fn show_classic(s: &State) {
    let page = s.menu.page;
    if page == TAB_CONTROLS {
        show_controls(s);
        return;
    }
    if page == TAB_MODS {
        linkomods::show(s);
        return;
    }
    let list = on_page(s, page);
    let at = s.menu.cursor[page].min(list.len().saturating_sub(1));
    let top = s.menu.top[page];
    let mut rows = Vec::new();
    rows.push(title_row(page));
    let about_page = match page {
        TAB_PICTURE => larp_core::i18n::text("menu.page_about.picture"),
        _ => larp_core::i18n::text("menu.page_about.untested"),
    };
    rows.push(row(
        Band::Plain,
        vec![
            span(1, about_page, Tone::Dim),
            span(WHEN_AT + 6, format!("{}/{}", at + 1, list.len()), Tone::Dim),
        ],
    ));
    rows.push(rule());
    for slot in 0..VISIBLE {
        let Some(&o) = list.get(top + slot) else {
            rows.push(row(Band::Plain, Vec::new()));
            continue;
        };
        let selected = top + slot == at;
        if special(o) {
            let tone = if selected { Tone::Heading } else { Tone::Text };
            let (label, value, when) = match o {
                STYLE_ROW => ("look.menu_style.label", "look.menu_style.classic", "menu.when.now"),
                EXPORT_ROW => ("look.share.export.label", "look.share.export.value", "menu.when.now"),
                RECOMMEND_ROW => ("recommend.row.label", "recommend.row.value", "menu.when.now"),
                _ => ("look.share.import.label", "look.share.import.value", "menu.when.now"),
            };
            rows.push(row(
                if selected { Band::Selected } else { Band::Plain },
                vec![
                    span(LABEL_AT, larp_core::i18n::text(label), tone),
                    span(VALUE_AT, larp_core::i18n::text(value), Tone::Value),
                    span(WHEN_AT, larp_core::i18n::text(when), Tone::Now),
                ],
            ));
            continue;
        }
        let opt = &s.opts[o];
        let label_tone = if selected { Tone::Heading } else { Tone::Text };
        let mut spans = vec![span(LABEL_AT, setting_label(opt.def), label_tone)];
        let held = super::server_holds(opt.def);
        match (&opt.env, s.menu.edit.filter(|_| selected)) {
            _ if held.is_some() => spans.push(span(VALUE_AT, held.unwrap_or_default(), Tone::Fixed)),
            (Some((text, _)), _) => {
                spans.push(span(VALUE_AT, text.clone(), Tone::Fixed));
                spans.push(span(
                    WHEN_AT,
                    larp_core::i18n::text("menu.when.env"),
                    Tone::Fixed,
                ));
            }
            (None, Some(e)) => {
                spans.push(span(
                    VALUE_AT,
                    format!("< {} >", opt.display_text(pick(e))),
                    Tone::Value,
                ));
                let (w, t) = when_text(opt.when(s.live));
                spans.push(span(WHEN_AT, w, t));
            }
            (None, None) => {
                spans.push(span(VALUE_AT, opt.display_text(opt.wanted), Tone::Value));
                let (w, t) = when_text(opt.when(s.live));
                spans.push(span(WHEN_AT, w, t));
            }
        }
        // A value longer than its column: the when-column gives way to it.
        if spans.iter().any(|sp| sp.column == VALUE_AT && larp_core::i18n::display_width(&sp.text) as u16 >= WHEN_AT - VALUE_AT) {
            spans.retain(|sp| sp.column != WHEN_AT);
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
    let special_row = list.get(at).copied().filter(|&o| special(o));
    let selected = list.get(at).filter(|&&o| !special(o)).map(|&o| &s.opts[o]);
    let mut about = match (selected, special_row) {
        (Some(o), _) => wrap(setting_about(o.def), (COLUMNS - 2) as usize),
        (None, Some(STYLE_ROW)) => wrap(larp_core::i18n::text("look.menu_style.about"), (COLUMNS - 2) as usize),
        (None, Some(EXPORT_ROW)) => wrap(&larp_core::i18n::format("look.share.export.about", &[&share::FILE_NAME]), (COLUMNS - 2) as usize),
        (None, Some(RECOMMEND_ROW)) => wrap(larp_core::i18n::text("recommend.row.about"), (COLUMNS - 2) as usize),
        (None, Some(_)) => wrap(larp_core::i18n::text("look.share.import.about"), (COLUMNS - 2) as usize),
        (None, None) => Vec::new(),
    };
    about.resize(ABOUT_ROWS, String::new());
    for line in about.into_iter().take(ABOUT_ROWS) {
        rows.push(row(Band::Plain, vec![span(1, line, Tone::Text)]));
    }
    let (effect, effect_tone, state_line) = match selected {
        Some(o) => match (&o.env, o.def.env) {
            _ if super::server_holds(o.def).is_some() => (larp_core::i18n::text("look.server_holds").to_owned(), Tone::Fixed, String::new()),
            (Some((text, _)), Some(var)) => (
                larp_core::i18n::format("menu.effect.env", &[&var, text]),
                Tone::Fixed,
                String::new(),
            ),
            _ => {
                let when = o.when(s.live);
                let tone = if matches!(when, When::Now | When::Reset) {
                    Tone::Now
                } else {
                    Tone::Later
                };
                let running = if o.wanted != o.running && !matches!(when, When::Now | When::Reset) {
                    larp_core::i18n::format("menu.status.this_run", &[&o.display_text(o.running)])
                } else {
                    super::ours_status(o.def)
                };
                (file::when_localized(when), tone, running)
            }
        },
        None => (String::new(), Tone::Dim, String::new()),
    };
    let mut effect = wrap(&effect, (COLUMNS - 2) as usize);
    effect.resize(EFFECT_ROWS, String::new());
    for line in effect.into_iter().take(EFFECT_ROWS) {
        rows.push(row(Band::Plain, vec![span(1, line, effect_tone)]));
    }
    let line = s.menu.note.clone().unwrap_or(state_line);
    rows.push(row(Band::Plain, vec![span(1, line, Tone::Later)]));
    if s.manager.is_none() && selected.is_some_and(|o| o.def.target.in_block()) {
        let last = rows.len() - 1;
        rows[last] = row(
            Band::Plain,
            vec![span(
                1,
                larp_core::i18n::text("menu.status.no_hooks"),
                Tone::Fixed,
            )],
        );
    }
    rows.push(rule());
    let hints = if s.menu.edit.is_some() {
        larp_core::i18n::text("menu.hints.edit")
    } else {
        larp_core::i18n::text("menu.hints.browse")
    };
    rows.push(row(Band::Plain, vec![span(1, hints, Tone::Dim)]));
    show_rows(rows, s);
}

#[cfg(test)]
mod page_name_tests {
    use super::PAGE_NAMES;

    #[test]
    fn every_tab_name_is_a_message_the_locales_have() {
        for key in PAGE_NAMES {
            assert!(
                larp_core::i18n::lookup(key).is_some(),
                "{key} is in no locale"
            );
        }
    }
}

#[cfg(test)]
mod release_tests {
    use super::*;

    /// VODKA's test of its menu's hold after a close, on the step that keeps it here
    /// ([`closing_step`]): the closing presses outlast the close only while the same
    /// connection keeps the same source of Back down.
    #[test]
    fn closing_back_follows_only_continuous_visible_connections() {
        use crate::modules::gameinput::back_sample;
        let sample = |reports: &[(u64, bool)]| back_sample(true, Some((1, true)), true, reports);
        let hid = sample(&[(8, true)]);
        let replaced = sample(&[(7, true), (8, false)]);
        let disconnected = sample(&[(7, true)]);
        let overlap = back_sample(false, Some((1, true)), false, &[(8, true)]);
        let host = back_sample(false, Some((1, true)), false, &[]);
        let script = back_sample(false, None, true, &[]);
        let script_on_idle_pad = back_sample(false, Some((1, false)), true, &[]);
        assert_eq!(script_on_idle_pad.held, SCRIPT_BACK);
        let both = back_sample(false, Some((1, true)), true, &[]);
        assert_eq!(hid.held, PAD_BACK << 4);
        assert_eq!(sample(&[(7, false), (8, true)]).held, 0);
        assert_eq!(both.held, PAD_BACK | SCRIPT_BACK);
        assert_eq!(overlap.held, PAD_BACK | (PAD_BACK << 4));
        for (first, next, last, kept) in [
            (hid, hid, hid, true),
            (hid, replaced, replaced, false),
            (hid, replaced, hid, false),
            (hid, disconnected, disconnected, false),
            (overlap, host, host, true),
            (overlap, hid, hid, true),
            (host, both, script, false),
            (script, both, host, false),
            (script_on_idle_pad, both, host, false),
            (both, script, script, true),
            (host, host, back_sample(false, Some((2, true)), false, &[]), false),
            (both, hid, hid, false),
        ] {
            // The poll that closed the menu, then two after it.
            let closing = closing_step(0, true, false, first.held, first.ids, first.ids);
            assert_eq!(closing, first.held);
            let closing = closing_step(closing, false, false, next.held, first.ids, next.ids);
            let closing = closing_step(closing, false, false, last.held, next.ids, last.ids);
            assert_eq!(closing != 0, kept, "{first:?} -> {next:?} -> {last:?}");
        }
    }

    #[test]
    fn the_closing_presses_are_f10_and_the_backs_and_end_with_the_menu_open_again() {
        let ids = [0; BACK_PADS];
        // F10 closed it with Up held: only F10 is a closing press.
        let closing = closing_step(0, true, false, TOGGLE | UP, ids, ids);
        assert_eq!(closing, TOGGLE);
        // Let go and pressed again, it is a new press.
        assert_eq!(closing_step(closing, false, false, 0, ids, ids), 0);
        assert_eq!(closing_step(0, false, false, TOGGLE, ids, ids), 0);
        // Escape and a pad's B together: each waits for its own release.
        let closing = closing_step(0, true, false, BACK | PAD_BACK, ids, ids);
        assert_eq!(closing_step(closing, false, false, PAD_BACK, ids, ids), PAD_BACK);
        // Open again, nothing is held back from the title afterwards.
        assert_eq!(closing_step(closing, false, true, BACK | PAD_BACK, ids, ids), 0);
    }

    #[test]
    fn keys_still_down_after_the_dialog_keep_the_menu_waiting() {
        let t0 = Instant::now();
        let until = t0 + DIALOG_RELEASE;
        // Enter still down: the wait starts over from now.
        let later = t0 + DIALOG_RELEASE * 2;
        assert_eq!(release_step(until, later, true), Some(later + DIALOG_RELEASE));
        // Nothing down but the time is not up (focus may not be back yet).
        assert_eq!(release_step(until, t0 + Duration::from_millis(10), false), Some(until));
        // Up for the whole time: over.
        assert_eq!(release_step(until, until, false), None);
        // Bounded variant stops extending once SWALLOW_MAX elapses even if a key stays stuck.
        assert_eq!(
            release_step_bounded(t0, until, t0 + SWALLOW_MAX - Duration::from_millis(50), true),
            Some(t0 + SWALLOW_MAX)
        );
        assert_eq!(release_step_bounded(t0, until, t0 + SWALLOW_MAX, true), None);
    }
}

#[cfg(test)]
mod swallow_tests {
    use super::*;

    #[test]
    fn post_close_step_clears_swallow_on_release_and_reports_expiry_when_stuck() {
        let t0 = Instant::now();
        let mut sw = Some(Swallow::start(TOGGLE, 0x3, &[0x79], t0));
        // Held immediately after close: blocks title and keeps swallow armed.
        assert_eq!(post_close_step(&mut sw, TOGGLE, 0x3, &[0x79], t0 + Duration::from_millis(50)), (true, false));
        assert!(sw.is_some());
        // Released cleanly: unblocks title, clears swallow, no expiry warning.
        assert_eq!(post_close_step(&mut sw, 0, 0, &[], t0 + Duration::from_millis(80)), (false, false));
        assert!(sw.is_none());
        // Subsequent polls with no swallow stay unblocked.
        assert_eq!(post_close_step(&mut sw, 0, 0, &[b'W'], t0 + Duration::from_millis(100)), (false, false));

        // Stuck key hitting SWALLOW_MAX: unblocks title, clears swallow, signals expiry.
        let mut stuck = Some(Swallow::start(TOGGLE, 0, &[0x79], t0));
        assert_eq!(post_close_step(&mut stuck, TOGGLE, 0, &[0x79], t0 + SWALLOW_MAX), (false, true));
        assert!(stuck.is_none());
    }

    #[test]
    fn closing_swallow_ignores_unrelated_keys_and_analog_drift() {
        let t0 = Instant::now();
        let t1 = t0 + Duration::from_millis(20);
        // Closed via Esc (0x1B) or gamepad B (bit 0x8):
        let sw = Swallow::start(BACK, 0x8, &[0x1B], t0);
        assert!(sw.active(BACK, 0x8, &[0x1B], t1));
        assert!(sw.active(0, 0x8, &[], t1));
        assert!(sw.active(0, 0, &[0x1B], t1));
        // Once closing inputs are released, unrelated movement keys, other
        // buttons, or analog stick drift (which does not set pad_buttons)
        // must not keep input blocked (#1254).
        assert!(!sw.active(0, 0, &[b'W'], t1));
        assert!(!sw.active(0, 0x4, &[], t1));
        assert!(!sw.active(0, 0, &[], t1));
    }

    #[test]
    fn closing_swallow_holds_controller_chord_until_both_buttons_release() {
        const VIEW: u32 = 0x2;
        const MENU: u32 = 0x1;
        let t0 = Instant::now();
        let t1 = t0 + Duration::from_millis(20);
        let sw = Swallow::start(TOGGLE, VIEW | MENU, &[], t0);
        // Releasing View while Menu is still held keeps swallowing Menu so Pause does not leak.
        assert!(sw.active(0, MENU, &[], t1));
        // Once both buttons release, input resumes immediately.
        assert!(!sw.active(0, 0, &[], t1));
    }

    #[test]
    fn closing_swallow_keeps_slow_one_second_chord_swallowed_until_release_or_cap() {
        const VIEW: u32 = 0x2;
        const MENU: u32 = 0x1;
        let t0 = Instant::now();
        let sw = Swallow::start(TOGGLE, VIEW | MENU, &[], t0);
        let at_1s = t0 + Duration::from_secs(1);
        // Holding View+Menu for ~1 s (or releasing Menu first while View is
        // still held) must remain swallowed so View does not leak and open the
        // world map right after closing F10.
        assert!(sw.active(TOGGLE, VIEW | MENU, &[], at_1s));
        assert!(sw.active(0, VIEW, &[], at_1s));
        // Releasing the chord resumes title input immediately.
        assert!(!sw.active(0, 0, &[], at_1s + Duration::from_millis(50)));
        // If the chord stays held through the 2 s safety cap, input resumes at the cap.
        assert!(!sw.active(TOGGLE, VIEW | MENU, &[], t0 + SWALLOW_MAX));
    }

    #[test]
    fn closing_swallow_expires_at_deadline_even_if_key_stays_stuck() {
        let t0 = Instant::now();
        let sw = Swallow::start(TOGGLE, 0, &[0x79], t0);
        assert!(sw.active(TOGGLE, 0, &[0x79], t0 + Duration::from_secs(1)));
        assert!(!sw.active(TOGGLE, 0, &[0x79], t0 + SWALLOW_MAX));
    }
}

#[cfg(test)]
mod dialog_cap_tests {
    use super::*;

    fn install(menu: Menu) {
        *super::super::state() = Some(super::super::State {
            path: std::path::PathBuf::new(),
            file: super::super::file::File::parse(""),
            opts: vec![],
            menu,
            manager: None,
            live: false,
            applied: false,
        });
    }

    fn take_state() -> super::super::State {
        let s = super::super::state().take().expect("the installed state");
        super::super::set_menu_open(false);
        s
    }

    /// The wait after the dialog ends at its cap while a key is still down:
    /// that key was never released, so the polls after it must not read it as
    /// a new press.
    #[test]
    fn a_key_still_held_when_the_dialog_wait_hits_its_cap_does_not_fire() {
        let _held = super::super::test_globals();
        for (action, vks) in [(TOGGLE, &[0x79u8][..]), (CONFIRM, &[0x0Du8][..])] {
            let mut menu = Menu::default();
            let now = Instant::now();
            let started = now - SWALLOW_MAX - Duration::from_millis(1);
            menu.dialog_release = Some((started, now));
            menu.held = action;
            install(menu);
            // Past the cap on the first poll, the key down through both.
            input_with_state(action, 0, vks);
            input_with_state(action, 0, vks);
            let s = take_state();
            assert_eq!(s.menu.held, action, "a held key was forgotten");
            assert!(!s.menu.open, "a held key opened the menu: {action:#x}");
            assert!(s.menu.dialog_release.is_none());
        }
    }
}

#[cfg(test)]
mod apply_tests {
    use super::super::{Opt, State};
    use super::*;
    use larp_game::settings::SETTINGS;

    /// A state whose settings file is in a scratch folder of its own.
    fn scratch(name: &str) -> (State, std::path::PathBuf) {
        let dir = std::env::temp_dir().join(format!("larp-apply-{name}-{}", std::process::id()));
        std::fs::create_dir_all(&dir).expect("a scratch folder");
        let s = State {
            path: dir.join("settings.ini"),
            file: file::File::parse(&file::default_text()),
            opts: SETTINGS.iter().map(|def| Opt { def, wanted: None, running: None, queued: None, title: None, env: None }).collect(),
            menu: Menu::default(),
            manager: None,
            live: false,
            applied: false,
        };
        (s, dir)
    }

    fn gamma() -> usize {
        SETTINGS.iter().position(|d| d.key == "gamma").expect("the gamma option")
    }

    /// A value picked in the new look is the file's and the game's at once: no «Применить».
    #[test]
    fn a_pick_in_the_new_look_is_written_and_given_at_once() {
        let _g = super::super::test_globals();
        let (mut s, dir) = scratch("now");
        s.live = true;
        let g = gamma();
        let choice = SETTINGS[g].choices[0].text;
        super::super::look::set_opt(&mut s, g, Some(0));
        QUEUED.store(false, std::sync::atomic::Ordering::Release);
        let saved = std::fs::read_to_string(&s.path).unwrap_or_default();
        let _ = std::fs::remove_dir_all(&dir);
        assert_eq!((s.opts[g].wanted, s.opts[g].queued), (Some(0), Some(Some(0))), "the file's value, waiting only for the title's update");
        assert!(saved.contains(&format!("gamma = {choice}")), "{saved}");
        assert_eq!(s.menu.note, None, "nothing to say: it is taken");
    }

    /// One that takes effect only at the next start (the upscaler's mode: its frame reset crashed
    /// the title) is written, not given to this run, and the panel says so by its name.
    #[test]
    fn a_pick_that_waits_for_the_next_start_is_written_and_says_so() {
        let _g = super::super::test_globals();
        let (mut s, dir) = scratch("later");
        s.live = true;
        let o = SETTINGS.iter().position(|d| d.key == "upscaler_mode").expect("the option");
        super::super::look::set_opt(&mut s, o, Some(0));
        let written = s.path.exists();
        let _ = std::fs::remove_dir_all(&dir);
        assert_eq!((s.opts[o].wanted, s.opts[o].queued, s.opts[o].running), (Some(0), None, None), "written, not given to this run");
        assert!(written);
        let note = s.menu.note.clone().unwrap_or_default();
        assert!(note.contains(setting_label(s.opts[o].def)), "{note}");
    }

    #[test]
    fn another_programs_write_of_the_settings_file_is_taken() {
        let _g = super::super::test_globals();
        let (mut s, dir) = scratch("reload");
        let g = gamma();
        let choice = SETTINGS[g].choices[0].text;
        std::fs::write(&s.path, format!("[settings]\ngamma = {choice}\n")).expect("written");
        reload_settings(&mut s);
        let _ = std::fs::remove_dir_all(&dir);
        assert_eq!(s.opts[g].wanted, Some(0), "the launcher's value is the file's now");
    }
}

/// VODKA's tests of its rows through its menu, on this menu's own way of giving a pick to the
/// file and the title ([`change`]): what the rows do is unchanged, so are the tests but for the
/// keys pressed (the classic panel's cursor and the columns its texts had to fit are not here).
#[cfg(test)]
mod hidden_choice_tests {
    use super::*;
    use larp_game::settings::SETTINGS;

    /// Every size: the primary display has them all.
    fn all(_: u32, _: u32) -> bool {
        true
    }

    /// VODKA's rule kept: where Native cannot be used the upscaler mode's list steps past it
    /// both ways and no other row loses a choice; where it can, nothing is left out.
    #[test]
    fn native_is_stepped_past_only_where_it_cannot_be_used() {
        let mode = SETTINGS.iter().find(|d| d.target == Target::UpscalerScale).expect("the upscaler mode's row");
        let native = index(mode.choices.iter().position(|c| c.value == 1.0));
        assert_ne!(native, 0, "Native is a choice of the row");
        let n = mode.choices.len() + 1;
        let (before, after) = ((native + n - 1) % n, (native + 1) % n);
        assert!(hidden_when(mode, native, false, &all) && !hidden_when(mode, native, true, &all));
        assert!(!hidden_when(mode, 0, false, &all), "the default stays");
        assert_eq!(step_choice_when(mode, before, 1, n, false, &all), after);
        assert_eq!(step_choice_when(mode, after, n - 1, n, false, &all), before);
        assert_eq!(step_choice_when(mode, before, 1, n, true, &all), native);
        for def in SETTINGS.iter().filter(|d| d.target != Target::UpscalerScale) {
            let n = def.choices.len() + 1;
            for at in 0..n {
                assert!(!hidden_when(def, at, false, &all), "{}", def.key);
                assert_eq!(step_choice_when(def, at, 1, n, false, &all), (at + 1) % n, "{}", def.key);
            }
        }
    }

    /// The Resolution row offers the sizes the primary display has, and its default, in both
    /// directions; no other row loses a choice for the display.
    #[test]
    fn a_resolution_the_monitor_lacks_is_stepped_past() {
        let res = SETTINGS.iter().find(|d| d.key == "resolution").expect("the resolution row");
        let at = |text: &str| index(res.choices.iter().position(|c| c.text == text));
        let has = |w: u32, h: u32| matches!((w, h), (2560, 1440) | (1920, 1080) | (1280, 720));
        let n = res.choices.len() + 1;
        assert!(!hidden_when(res, 0, true, &has), "the default stays");
        assert!(hidden_when(res, at("3840x2160"), true, &has));
        assert!(!hidden_when(res, at("1920x1080"), true, &has));
        assert_eq!(step_choice_when(res, 0, 1, n, true, &has), at("2560x1440"));
        assert_eq!(step_choice_when(res, at("2560x1440"), 1, n, true, &has), at("1920x1080"));
        assert_eq!(step_choice_when(res, at("1920x1080"), 1, n, true, &has), at("1280x720"));
        assert_eq!(step_choice_when(res, at("1280x720"), 1, n, true, &has), 0);
        assert_eq!(step_choice_when(res, 0, n - 1, n, true, &has), at("1280x720"));
        for def in SETTINGS.iter().filter(|d| d.key != "resolution") {
            for i in 0..=def.choices.len() {
                assert!(!hidden_when(def, i, true, &|_, _| false), "{}", def.key);
            }
        }
    }
}

#[cfg(test)]
mod table_row_tests {
    use super::super::{State, file, options};
    use super::*;

    fn menu_at(name: &str, contents: &str) -> State {
        let path = std::env::temp_dir().join(format!("larp-{name}-{}.ini", std::process::id()));
        std::fs::write(&path, contents).unwrap();
        let file = file::File::parse(contents);
        let opts = options(&path, &file);
        State { path, file, opts, menu: Menu::default(), manager: None, live: false, applied: false }
    }

    /// Whether the option is a row the menu shows on one of its pages.
    fn is_a_row(s: &State, o: usize) -> bool {
        (0..PAGE_COUNT).any(|page| on_page(s, page).contains(&o))
    }

    #[test]
    fn reflection_quality_waits_for_restart_in_both_directions() {
        use crate::settings::{applying, load};
        use larp_game::settings::BLOCK_SIZE;
        use std::sync::atomic::Ordering;

        // load and applying touch process-wide settings shared with other tests.
        const CHILD: &str = "LARP_TEST_REFLECTION_RESTART";
        if std::env::var_os(CHILD).is_none() {
            let output = std::process::Command::new(std::env::current_exe().unwrap())
                .args(["--exact", std::thread::current().name().unwrap(), "--nocapture"])
                .env(CHILD, "1")
                .env_remove("LARP_LIVE_FRAME_RESET")
                .output()
                .unwrap();
            let stdout = String::from_utf8_lossy(&output.stdout);
            assert!(
                output.status.success() && stdout.contains("1 passed;"),
                "{stdout}{}",
                String::from_utf8_lossy(&output.stderr)
            );
            return;
        }

        let root = std::env::temp_dir().join(format!("larp-reflections-{}", std::process::id()));
        std::fs::create_dir(&root).unwrap();
        let path = root.join("settings.ini");
        std::fs::write(&path, "[untested]\nreflection_quality = default\n").unwrap();
        let apply = |title: i32| {
            let mut block = [0u8; BLOCK_SIZE];
            block[0x4c4..0x4c8].copy_from_slice(&title.to_le_bytes());
            // SAFETY: this test owns a complete, writable settings block.
            unsafe { applying(block.as_mut_ptr()) };
            i32::from_le_bytes(block[0x4c4..0x4c8].try_into().unwrap())
        };
        load(path.clone());
        assert_eq!(apply(0), 0);
        for (saved, title, current, next) in [("ultra", 0, 0, 3), ("low", 1, 3, 0), ("default", 1, 0, 1)] {
            {
                let mut guard = state();
                let s = guard.as_mut().unwrap();
                s.live = true;
                let o = s.opts.iter().position(|o| o.def.key == "reflection_quality").unwrap();
                assert!(is_a_row(s, o));
                let to = super::super::parse(s.opts[o].def, saved).unwrap();
                change(s, o, to);
                let opt = &s.opts[o];
                assert!(matches!(opt.when(s.live), When::Start(_)));
                assert_ne!(opt.wanted, opt.running);
                assert_eq!(opt.queued, None);
                assert!(!QUEUED.load(Ordering::Acquire));
            }
            assert_eq!(apply(title), current);
            assert_eq!(
                std::fs::read_to_string(&path).unwrap(),
                format!("[untested]\nreflection_quality = {saved}\n")
            );
            load(path.clone());
            assert_eq!(apply(1), next);
        }

        let mut guard = state();
        let s = guard.as_mut().unwrap();
        s.live = true;
        // A field the title takes at once is queued for its next apply. One it takes at its
        // frame reset waits for the next start here (LinkoArts: the reset while the game runs
        // is asked for only with LARP_LIVE_FRAME_RESET; VODKA queued it too).
        let i = s.opts.iter().position(|o| o.def.key == "particle_quality").unwrap();
        assert_eq!(s.opts[i].when(s.live), When::Now);
        change(s, i, Some(1));
        assert_eq!(s.opts[i].queued, Some(Some(1)));
        assert!(QUEUED.swap(false, Ordering::AcqRel));
        let i = s.opts.iter().position(|o| o.def.key == "mirror_quality").unwrap();
        assert_eq!(s.opts[i].def.when, When::Reset);
        assert_eq!(s.opts[i].when(s.live), When::Start(crate::settings::RESET_AT_START));
        change(s, i, Some(1));
        assert_eq!(s.opts[i].queued, None);
        assert!(!QUEUED.load(Ordering::Acquire));
        std::fs::remove_file(path).unwrap();
        std::fs::remove_dir(root).unwrap();
    }

    #[test]
    fn upscaler_mode_default_resets_without_baking_in_the_profile() {
        use crate::console::{self, Console};
        // The profile and frame-reset hooks are process-wide.
        const CHILD: &str = "LARP_TEST_F10_UPSCALER";
        if std::env::var_os(CHILD).is_none() {
            let output = std::process::Command::new(std::env::current_exe().unwrap())
                .args(["--exact", std::thread::current().name().unwrap(), "--nocapture"])
                .env(CHILD, "1")
                .output()
                .unwrap();
            let stdout = String::from_utf8_lossy(&output.stdout);
            assert!(output.status.success() && stdout.contains("1 passed;"), "{stdout}{}", String::from_utf8_lossy(&output.stderr));
            return;
        }
        let mut s = menu_at("upscaler-menu", "[picture]\nupscaler = off\nupscaler_mode = performance\n");
        let i = s.opts.iter().position(|o| o.def.target == Target::UpscalerScale).unwrap();
        s.opts[i].env = None;
        assert!(is_a_row(&s, i));
        for (profile, label) in [
            (Console::SeriesX, "default (performance)"),
            (Console::SeriesS, "default (quality)"),
            (Console::SeriesX, "default (performance)"),
        ] {
            console::set(profile);
            assert_eq!(s.opts[i].text(None), label);
            assert_eq!(s.opts[i].text(s.opts[i].wanted), "performance");
        }
        console::set(Console::SeriesS);
        let mut request = 0_u8;
        larp_gpu::dlss::reset_hooked(&raw mut request as usize);
        larp_gpu::dlss::render_thread_hooked();
        assert_eq!(s.opts[i].when(s.live), When::Reset);
        let performance = s.opts[i].wanted;
        for choice in [None, performance, None] {
            change(&mut s, i, choice);
            assert_eq!(s.opts[i].running, choice);
            assert_eq!(s.opts[i].text(choice), if choice.is_some() { "performance" } else { "default (quality)" });
            let saved = std::fs::read_to_string(&s.path).unwrap();
            assert!(saved.contains("upscaler = off"));
            assert_eq!(options(&s.path, &file::File::parse(&saved))[i].running, choice);
        }
        std::fs::remove_file(s.path).unwrap();
    }

    #[test]
    fn rain_fix_changes_live_and_reset_restores_the_launcher_default() {
        let mut s = menu_at("rain-menu", "[picture]\nrain_fix = default\n; keep\n");
        let i = s.opts.iter().position(|o| o.def.target == Target::RainFix).unwrap();
        assert!(is_a_row(&s, i));
        assert_eq!(s.opts[i].when(false), When::Now);
        assert_eq!(s.opts[i].written(), None);
        for (pick, expected) in [(Some(1), Some(true)), (Some(0), Some(false)), (None, None)] {
            change(&mut s, i, pick);
            assert_eq!(crate::settings::rain_fix(), expected);
            let saved = std::fs::read_to_string(&s.path).unwrap();
            assert!(saved.contains("; keep"));
            let reread = options(&s.path, &file::File::parse(&saved));
            assert_eq!(reread[i].running, pick);
        }
        std::fs::remove_file(s.path).unwrap();
    }

    /// It switches `larp_core::i18n` and puts English back when it ends.
    #[test]
    fn a_language_chosen_in_the_menu_is_shown_at_once_and_saved() {
        struct RestoreEnglish;
        impl Drop for RestoreEnglish {
            fn drop(&mut self) {
                larp_core::i18n::set_language(Some("en"));
            }
        }
        let _globals = super::super::test_globals();
        let _guard = RestoreEnglish;

        let contents = "[picture]\nlanguage = default\n; keep\n";
        let mut s = menu_at("language-menu", contents);
        let i = s.opts.iter().position(|o| o.def.target == Target::Language).unwrap();
        // Were LARP_LANGUAGE set where the tests run, it would fix the option.
        s.opts[i].env = None;
        assert!(is_a_row(&s, i));
        assert_eq!(s.opts[i].when(false), When::Now);
        assert_eq!(s.opts[i].text(None), "default (auto)");
        let def = s.opts[i].def;
        let pick = |tag: &str| -> Pick { Some(def.choices.iter().position(|c| c.text == tag).unwrap()) };
        // (The languages this base has a catalog of.)
        for tag in ["ru", "de", "en", "pt-BR"] {
            let to = pick(tag);
            change(&mut s, i, to);
            assert_eq!(larp_core::i18n::language(), tag);
            assert_eq!((s.opts[i].wanted, s.opts[i].running, s.opts[i].queued), (to, to, None));
            let saved = std::fs::read_to_string(&s.path).unwrap();
            assert_eq!(saved, format!("[picture]\nlanguage = {tag}\n; keep\n"));
            let mut reread = options(&s.path, &file::File::parse(&saved));
            reread[i].env = None;
            assert_eq!(reread[i].written(), s.opts[i].written());
            assert_eq!(larp_game::settings::language_tag(reread[i].written().unwrap()), Some(tag));
        }
        // What the start gives the layer from the saved file is that language.
        larp_core::i18n::set_language(Some("en"));
        crate::settings::ours(s.opts[i].def, s.opts[i].written());
        assert_eq!(larp_core::i18n::language(), "pt-BR");
        // The environment's `auto` is a number that is no choice's: no tag.
        assert_eq!(larp_game::settings::language_tag(-1.0), None);
        // Back to default: saved as such; the file then names no language.
        change(&mut s, i, None);
        assert_eq!(std::fs::read_to_string(&s.path).unwrap(), contents);
        assert_eq!(s.opts[i].written(), None);
        std::fs::remove_file(&s.path).unwrap();
    }

    #[test]
    fn neural_rendering_round_trips_launcher_and_f10_choices() {
        use larp_gpu::dlss::nr;

        let mut s = menu_at("nr-menu", "[picture]\nneural_rendering = off\nneural_rendering_scale = 75%\n; keep\n");
        let find = |target| s.opts.iter().position(|o| o.def.target == target).unwrap();
        let on = find(Target::NeuralRendering);
        let scale = find(Target::NeuralRenderingScale);
        for index in [on, scale] {
            let opt = &s.opts[index];
            assert!(is_a_row(&s, index));
            assert_eq!(opt.when(false), When::Now);
            crate::settings::ours(opt.def, opt.written());
        }
        assert!(!nr::asked());
        assert_eq!(nr::scale(), 0.75);
        change(&mut s, on, Some(1));
        change(&mut s, scale, Some(2));
        assert!(nr::asked());
        assert_eq!(nr::scale(), 0.5);
        let saved = std::fs::read_to_string(&s.path).unwrap();
        assert!(saved.contains("; keep"));
        let reread = options(&s.path, &file::File::parse(&saved));
        assert_eq!(reread[on].written(), Some(1.0));
        assert_eq!(reread[scale].written(), Some(0.5));
        change(&mut s, on, None);
        change(&mut s, scale, None);
        assert!(!nr::asked());
        assert_eq!(nr::scale(), 1.0);
        std::fs::remove_file(s.path).unwrap();
    }

    /// Every option of the table but the one given at the launch alone is a row of the menu,
    /// whichever page it is on: the rows this table has and LinkoArts' did not (the first-person
    /// field of view, the sticks' response, the panels' size, the performance alerts) among them.
    #[test]
    fn every_option_read_from_the_file_is_a_row() {
        let s = menu_at("rows-menu", "[picture]\n");
        for (o, opt) in s.opts.iter().enumerate() {
            let shown = !opt.def.at_launch() && larp_game::settings::in_menu(opt.def.key);
            assert_eq!(is_a_row(&s, o), shown, "{}", opt.def.key);
        }
        for key in ["first_person_fov", "left_stick_sensitivity", "right_stick_curve", "panel_scale", "perf_alerts", "display_mode"] {
            assert!(s.opts.iter().any(|o| o.def.key == key), "{key} is no option");
        }
        std::fs::remove_file(s.path).unwrap();
    }
}

#[cfg(test)]
mod batch_tests {
    use super::super::{Opt, State};
    use super::*;
    use larp_game::settings::{Page, SETTINGS};

    fn opt(key: &str) -> Opt {
        let def = SETTINGS.iter().find(|d| d.key == key).expect("the option");
        Opt { def, wanted: None, running: None, queued: None, title: None, env: None }
    }

    /// An untested option given with others (an import, the launcher's file, «Применить» of
    /// several) waits for the next start: an import given at once crashed the game. Alone it goes
    /// as before, and a tested option goes at once either way.
    #[test]
    fn an_untested_option_given_with_others_waits_for_the_next_start() {
        let _g = super::super::test_globals();
        let untested = opt("decal_quality");
        assert_eq!((untested.def.page, untested.def.when), (Page::Untested, When::Now), "the control: an untested option taken at once");
        assert_eq!(untested.when(true), When::Now, "alone: at once");
        assert!(matches!(untested.when_in_batch(true), When::Start(_)), "with others: at the next start");
        let tested = opt("gamma");
        assert_eq!(tested.def.page, Page::Picture);
        assert_eq!(tested.when_in_batch(true), tested.when(true), "a tested option goes the same way in a batch");
    }

    /// Two options given together (an import, a preset): the tested one is given at once, the
    /// untested one is written and left for the next start.
    #[test]
    fn a_batch_gives_the_tested_one_and_leaves_the_untested_one_for_the_next_start() {
        let _g = super::super::test_globals();
        let dir = std::env::temp_dir().join(format!("larp-batch-{}", std::process::id()));
        std::fs::create_dir_all(&dir).expect("a scratch folder");
        let mut s = State {
            path: dir.join("settings.ini"),
            file: file::File::parse(&file::default_text()),
            opts: SETTINGS.iter().map(|def| Opt { def, wanted: None, running: None, queued: None, title: None, env: None }).collect(),
            menu: Menu::default(),
            manager: None,
            live: true,
            applied: false,
        };
        let decal = s.opts.iter().position(|o| o.def.key == "decal_quality").unwrap();
        let gamma = s.opts.iter().position(|o| o.def.key == "gamma").unwrap();
        change_batch(&mut s, decal, Some(0));
        change_batch(&mut s, gamma, Some(0));
        QUEUED.store(false, std::sync::atomic::Ordering::Release);
        let _ = std::fs::remove_dir_all(&dir);
        assert_eq!((s.opts[decal].wanted, s.opts[decal].queued, s.opts[decal].running), (Some(0), None, None), "written, not given to this run");
        assert_eq!(s.opts[gamma].queued, Some(Some(0)), "the tested one waits for the title's update, at once");
    }
}
