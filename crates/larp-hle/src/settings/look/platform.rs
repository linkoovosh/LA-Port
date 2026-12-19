//! LinkoArts: the screens the MP platform's scripts describe, drawn by the build in LinkoArts RP's own
//! look ([`super::brand`], style A or C as the server says). The platform's module writes
//! `mods\LinkoArts\ui.json`, whole at each change:
//!
//! ```text
//! {"v": 1, "seq": 7, "screens": [{"res": "...", "id": "...", "title": "...", "text": "...",
//!   "items": [{"kind": "label|button|input|toggle|choice", "id": "...", "text": "...",
//!              "value": ..., "options": [...], "max": 40}]}]}
//! ```
//!
//! (`seq` 0 with no screens: its start, or the connection lost.) The last screen of the list is the
//! one drawn. What the player does goes back as one file an action in `mods\LinkoArts\ui-in`,
//! `{"res", "screen", "item", "value"}`: a button `null`, a field its text, a switch `true` or
//! `false`, a choice one of its options; written under another name and renamed, as the platform
//! reads the folder ten times a second.
//!
//! Only the script shuts a screen (it describes its own «close» button). Esc hides the one shown
//! until the script changes what it shows, so a script's mistake does not hold the player.

use std::path::PathBuf;
use std::sync::{Arc, Mutex, OnceLock};
use std::time::{Duration, Instant, SystemTime};

use super::super::menu::linkomods;
use super::*;
use crate::achievements::{Json, parse_json};

/// The platform's own limits (`platform-client/src/ui.rs`), kept here too: a file is read as far
/// as they go.
const MOST_ITEMS: usize = 40;
const MOST_OPTIONS: usize = 30;
const MOST_TEXT: usize = 2000;
const MOST_LABEL: usize = 200;
const MOST_INPUT: usize = 200;
/// How often the file is looked at.
const LOOK_EVERY: Duration = Duration::from_millis(250);
/// The rows shown at once; the list scrolls with the cursor.
const ROWS: usize = 8;
/// The lines of the screen's text shown.
const TEXT_LINES: usize = 6;

/// An element of a screen.
#[derive(Debug, Clone, PartialEq)]
enum Item {
    Label { text: String },
    Button { id: String, text: String },
    Input { id: String, text: String, value: String, max: usize },
    Toggle { id: String, text: String, on: bool },
    Choice { id: String, text: String, value: String, options: Vec<String> },
}

impl Item {
    /// Whether the cursor stops on it.
    fn takes(&self) -> bool {
        !matches!(self, Item::Label { .. })
    }
}

/// A screen of a resource's script.
#[derive(Debug, Clone, PartialEq, Default)]
struct Screen {
    res: String,
    id: String,
    title: String,
    text: String,
    items: Vec<Item>,
}

/// What the player did, for the script: the value as JSON.
#[derive(Debug, Clone, PartialEq)]
struct Action {
    res: String,
    screen: String,
    item: String,
    value: String,
}

/// The platform's screens as the build has them.
#[derive(Default)]
pub(in crate::settings) struct Ui {
    pub(in crate::settings) open: bool,
    /// A screen came: the window opens at the next poll of the input.
    pub(in crate::settings) due: bool,
    /// The script shut its last screen: the menu the window was in shuts too.
    pub(in crate::settings) shut_self: bool,
    screens: Vec<Screen>,
    /// The element the cursor is on, in the screen drawn.
    focus: usize,
    /// The screen (resource, id) Esc hid, until the script changes its screens.
    hidden: Option<(String, String)>,
    looked: Option<Instant>,
    stamp: Option<(SystemTime, u64)>,
    /// Actions written in this run: a part of their files' names.
    sent: u64,
    note: Option<String>,
}

fn clip(s: &str, most: usize) -> String {
    s.chars().take(most).collect()
}

fn text_of(v: Option<&Json>, most: usize) -> String {
    match v {
        Some(Json::Str(s)) => clip(s, most),
        _ => String::new(),
    }
}

/// `ui.json` as its sequence number and screens; none for a text that is not the file (another
/// version, not JSON). A screen or an element that is not as the format says is left out.
fn parse(text: &str) -> Option<(u64, Vec<Screen>)> {
    let root = parse_json(text)?;
    if !matches!(root.get("v"), Some(Json::Num(v, true)) if *v == 1.0) {
        return None;
    }
    let seq = match root.get("seq") {
        Some(Json::Num(n, true)) if *n >= 0.0 => *n as u64,
        _ => return None,
    };
    let Some(Json::Arr(list)) = root.get("screens") else { return None };
    let screens = list
        .iter()
        .filter_map(|s| {
            let (res, id) = (text_of(s.get("res"), MOST_LABEL), text_of(s.get("id"), MOST_LABEL));
            if res.is_empty() || id.is_empty() {
                return None;
            }
            let items = match s.get("items") {
                Some(Json::Arr(items)) => items.iter().filter_map(item).take(MOST_ITEMS).collect(),
                _ => Vec::new(),
            };
            Some(Screen { res, id, title: text_of(s.get("title"), MOST_LABEL), text: text_of(s.get("text"), MOST_TEXT), items })
        })
        .collect();
    Some((seq, screens))
}

fn item(v: &Json) -> Option<Item> {
    let Some(Json::Str(kind)) = v.get("kind") else { return None };
    let text = text_of(v.get("text"), MOST_LABEL);
    let id = text_of(v.get("id"), MOST_LABEL);
    if kind != "label" && id.is_empty() {
        return None;
    }
    Some(match kind.as_str() {
        "label" => Item::Label { text },
        "button" => Item::Button { id, text },
        "input" => {
            let max = match v.get("max") {
                Some(Json::Num(n, true)) if *n >= 1.0 => (*n as usize).min(MOST_INPUT),
                _ => MOST_INPUT,
            };
            Item::Input { id, text, value: text_of(v.get("value"), max), max }
        }
        "toggle" => Item::Toggle { id, text, on: matches!(v.get("value"), Some(Json::Bool(true))) },
        "choice" => {
            let options: Vec<String> = match v.get("options") {
                Some(Json::Arr(o)) => o.iter().filter_map(|x| if let Json::Str(s) = x { Some(clip(s, MOST_LABEL)) } else { None }).take(MOST_OPTIONS).collect(),
                _ => Vec::new(),
            };
            let value = text_of(v.get("value"), MOST_LABEL);
            // A value that is none of the options: the first of them.
            let value = if options.contains(&value) { value } else { options.first().cloned()? };
            Item::Choice { id, text, value, options }
        }
        _ => return None,
    })
}

/// A string as JSON.
fn quoted(s: &str) -> String {
    let mut out = String::with_capacity(s.len() + 2);
    out.push('"');
    for c in s.chars() {
        match c {
            '"' => out.push_str("\\\""),
            '\\' => out.push_str("\\\\"),
            '\n' => out.push_str("\\n"),
            '\r' => out.push_str("\\r"),
            '\t' => out.push_str("\\t"),
            c if (c as u32) < 0x20 => out.push_str(&format!("\\u{:04x}", c as u32)),
            c => out.push(c),
        }
    }
    out.push('"');
    out
}

impl Action {
    /// The file's text.
    fn json(&self) -> String {
        format!("{{\"res\": {}, \"screen\": {}, \"item\": {}, \"value\": {}}}", quoted(&self.res), quoted(&self.screen), quoted(&self.item), self.value)
    }
}

impl Ui {
    /// The screen drawn: the last of the script's, unless Esc hid it.
    fn top(&self) -> Option<&Screen> {
        let top = self.screens.last()?;
        (self.hidden.as_ref() != Some(&(top.res.clone(), top.id.clone()))).then_some(top)
    }

    /// The file's new contents taken: the screens, the cursor kept on its element where it is
    /// still there. Whether a screen is to be shown now.
    fn take(&mut self, screens: Vec<Screen>) -> bool {
        let was = self.screens.last().map(|s| (s.res.clone(), s.id.clone()));
        let now = screens.last().map(|s| (s.res.clone(), s.id.clone()));
        // Another screen on top, or none: what Esc hid is forgotten.
        if was != now {
            self.hidden = None;
            self.focus = 0;
            self.note = None;
        }
        self.screens = screens;
        self.settle();
        self.top().is_some()
    }

    /// The cursor on an element that takes it.
    fn settle(&mut self) {
        let Some(top) = self.screens.last() else { return };
        if !top.items.get(self.focus).is_some_and(Item::takes) {
            self.focus = top.items.iter().position(Item::takes).unwrap_or(0);
        }
    }

    fn step(&mut self, back: bool) {
        let Some(top) = self.screens.last() else { return };
        let n = top.items.len();
        let mut at = self.focus;
        for _ in 0..n {
            at = if back { (at + n - 1) % n } else { (at + 1) % n };
            if top.items[at].takes() {
                self.focus = at;
                return;
            }
        }
    }

    /// A key on the screen drawn: what it does to the element under the cursor, and the action
    /// to send, if it makes one. `typed`: the character the key writes.
    fn key(&mut self, vk: u8, typed: Option<char>) -> Option<Action> {
        let focus = self.focus;
        let top = self.screens.last_mut()?;
        let (res, screen) = (top.res.clone(), top.id.clone());
        let act = |item: &str, value: String| Some(Action { res: res.clone(), screen: screen.clone(), item: item.to_owned(), value });
        let on_input = matches!(top.items.get(focus), Some(Item::Input { .. }));
        match vk {
            0x26 => self.step(true),
            0x28 | 0x09 => self.step(false),
            _ => match top.items.get_mut(focus)? {
                Item::Label { .. } => {}
                Item::Button { id, .. } => {
                    if matches!(vk, 0x0D | 0x20) {
                        return act(id, "null".to_owned());
                    }
                }
                Item::Toggle { id, on, .. } => {
                    if matches!(vk, 0x0D | 0x20 | 0x25 | 0x27) {
                        *on = !*on;
                        return act(id, on.to_string());
                    }
                }
                Item::Choice { id, value, options, .. } => {
                    if matches!(vk, 0x0D | 0x20 | 0x25 | 0x27) && !options.is_empty() {
                        let n = options.len();
                        let at = options.iter().position(|o| o == value).unwrap_or(0);
                        *value = options[if vk == 0x25 { (at + n - 1) % n } else { (at + 1) % n }].clone();
                        return act(id, quoted(value));
                    }
                }
                Item::Input { id, value, max, .. } => match vk {
                    0x0D => return act(id, quoted(value)),
                    0x08 => {
                        value.pop();
                    }
                    _ => {
                        if let Some(c) = typed.filter(|_| on_input && value.chars().count() < *max) {
                            value.push(c);
                        }
                    }
                },
            },
        }
        None
    }
}

/// When this run began: a `ui.json` written before it is another run's, left behind.
fn began() -> SystemTime {
    static BEGAN: OnceLock<SystemTime> = OnceLock::new();
    *BEGAN.get_or_init(SystemTime::now)
}

fn file() -> Option<PathBuf> {
    Some(linkomods::platform_dir()?.join("ui.json"))
}

/// Looks at the platform's file (about four times a second). Whether what is shown changed.
pub(in crate::settings) fn tick(s: &mut State, now: Instant) -> bool {
    let began = began();
    let u = &mut s.menu.look.platform;
    if u.looked.is_some_and(|at| now.saturating_duration_since(at) < LOOK_EVERY) {
        return false;
    }
    u.looked = Some(now);
    let path = file();
    let stamp = path.as_deref().and_then(|p| std::fs::metadata(p).ok()).and_then(|m| Some((m.modified().ok()?, m.len())));
    if stamp == u.stamp {
        return false;
    }
    u.stamp = stamp;
    let screens = match (path, stamp) {
        (Some(path), Some((written, _))) if written >= began => match std::fs::read_to_string(path).ok().and_then(|t| parse(&t)) {
            Some((_, screens)) => screens,
            // Caught while it is being written, or not the file: what is shown stays, and it is
            // read again at the next look.
            None => {
                u.stamp = None;
                return false;
            }
        },
        // No file, or another run's: no screens.
        _ => Vec::new(),
    };
    let shows = u.take(screens);
    if shows && !u.open {
        u.due = true;
    } else if !shows && u.open {
        u.open = false;
        u.due = false;
        u.shut_self = true;
    } else if !shows {
        u.due = false;
    }
    true
}

/// The window opened (the menu's own state is the caller's).
pub(in crate::settings) fn open(s: &mut State) {
    let u = &mut s.menu.look.platform;
    u.open = true;
    u.due = false;
    u.settle();
}

/// The action written for the platform: under another name, then renamed.
fn send(dir: &std::path::Path, n: u64, a: &Action) -> std::io::Result<()> {
    let dir = dir.join("ui-in");
    std::fs::create_dir_all(&dir)?;
    let ms = SystemTime::now().duration_since(SystemTime::UNIX_EPOCH).map_or(0, |d| d.as_millis());
    let name = format!("{ms:014}-{n:06}.json");
    let new = dir.join(format!("{name}.new"));
    std::fs::write(&new, a.json())?;
    std::fs::rename(&new, dir.join(name))
}

fn act(s: &mut State, a: Action) {
    let u = &mut s.menu.look.platform;
    u.sent += 1;
    let n = u.sent;
    let sent = linkomods::platform_dir().ok_or_else(|| std::io::Error::other("no mods folder")).and_then(|dir| send(&dir, n, &a));
    s.menu.look.platform.note = sent.err().map(|e| larp_core::i18n::format("platform.not_sent", &[&e]));
}

/// The keys just pressed, while the window is open. Whether the picture changed.
pub(in crate::settings) fn keys(s: &mut State, fresh: &[u8], shift: bool) -> bool {
    let mut changed = false;
    for &vk in fresh {
        if vk == 0x1B {
            hide(s);
            return true;
        }
        // Shift + Tab goes back.
        let vk = if vk == 0x09 && shift { 0x26 } else { vk };
        let typed = super::hud::typed_char(vk, shift);
        if let Some(a) = s.menu.look.platform.key(vk, typed) {
            act(s, a);
        }
        changed = true;
    }
    changed
}

/// Esc: the screen drawn is hidden until the script changes its screens.
fn hide(s: &mut State) {
    let u = &mut s.menu.look.platform;
    u.hidden = u.screens.last().map(|t| (t.res.clone(), t.id.clone()));
    u.open = false;
    u.due = false;
}

static HITS: Mutex<Vec<([f32; 4], usize)>> = Mutex::new(Vec::new());

/// The mouse over the window. Whether the picture changed.
pub(in crate::settings) fn mouse(s: &mut State, ev: MouseEvent) -> bool {
    let at = |x: f32, y: f32| HITS.lock().ok().and_then(|h| h.iter().rev().find(|(r, _)| x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]).map(|(_, i)| *i));
    match ev {
        MouseEvent::Back => {
            hide(s);
            true
        }
        MouseEvent::Wheel(d) if d != 0 => {
            s.menu.look.platform.step(d > 0);
            true
        }
        MouseEvent::Wheel(_) => false,
        MouseEvent::Move { x, y } => match at(x, y) {
            Some(i) if i != s.menu.look.platform.focus => {
                s.menu.look.platform.focus = i;
                true
            }
            _ => false,
        },
        MouseEvent::Click { x, y } => match at(x, y) {
            Some(i) => {
                let u = &mut s.menu.look.platform;
                u.focus = i;
                // A click presses a button, flips a switch, takes the next choice; a field is typed into.
                let on_input = matches!(u.screens.last().and_then(|t| t.items.get(i)), Some(Item::Input { .. }));
                if !on_input && let Some(a) = u.key(0x0D, None) {
                    act(s, a);
                }
                true
            }
            None => false,
        },
    }
}

/// A row as it is drawn: what it is, its words, its value.
#[derive(Clone, PartialEq)]
enum Row {
    Label(String),
    Button(String),
    Input(String, String),
    Toggle(String, bool),
    Choice(String, String),
}

/// What the window shows.
#[derive(Clone, PartialEq)]
struct View {
    title: String,
    text: String,
    /// Each with its place in the screen's elements.
    rows: Vec<(usize, Row)>,
    focus: usize,
    note: Option<String>,
    style: super::brand::Style,
    text_scale: f32,
}

fn view(s: &State) -> Option<View> {
    let u = &s.menu.look.platform;
    let top = u.top()?;
    let rows = top
        .items
        .iter()
        .enumerate()
        .map(|(i, it)| {
            (
                i,
                match it {
                    Item::Label { text } => Row::Label(text.clone()),
                    Item::Button { text, .. } => Row::Button(text.clone()),
                    Item::Input { text, value, .. } => Row::Input(text.clone(), value.clone()),
                    Item::Toggle { text, on, .. } => Row::Toggle(text.clone(), *on),
                    Item::Choice { text, value, .. } => Row::Choice(text.clone(), value.clone()),
                },
            )
        })
        .collect();
    let lobby = linkomods::lobby();
    let style = super::brand::style(lobby.as_ref().and_then(|l| l.rp.as_ref()).map(|r| r.ui_style.as_str()));
    Some(View { title: top.title.clone(), text: top.text.clone(), rows, focus: u.focus, note: u.note.clone(), style, text_scale: text_size(s).2 })
}

/// Draws the window. `false` when there is nothing to draw or it cannot be painted.
pub(in crate::settings) fn show(s: &mut State) -> bool {
    let Some(v) = view(s) else { return false };
    if paint(&v, 320, 180).is_none() {
        return false;
    }
    larp_gpu::overlay::show_painted(Arc::new(move |w, h| paint(&v, w, h)));
    true
}

/// The rows shown of `n`, the cursor on `focus`: the first of them.
fn first_shown(n: usize, focus: usize) -> usize {
    if n <= ROWS { 0 } else { focus.saturating_sub(ROWS / 2).min(n - ROWS) }
}

/// The screen in LinkoArts RP's look: a plate in the middle, the title in its head (style A: an
/// orange band cut at a corner, stencil capitals; style C: an orange plate, rounded), the script's
/// text, its elements as rows, and how they are used at the foot. Around it the game is seen.
fn paint(v: &View, w: u32, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    use super::brand::{self, ASH, BLACK, ORANGE, ORANGE_HI, PAPER, PICKED, PLATE, RULE, Style};
    if w < 64 || h < 36 {
        return None;
    }
    let mut c = Canvas::new(w, h, false)?;
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0);
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: (h as f32 - 1080.0 * k) / 2.0, text: v.text_scale };
    let state = v.style == Style::State;
    let (pw, head_h, row_h, foot_h, line_h) = (860.0, 92.0, 58.0, 70.0, 30.0);
    let pad = geo.s(28.0);
    let body = (BODY_FACE, geo.px(19.0), 400);
    let row_font = (BODY_FACE, geo.px(21.0), 600);
    let small = (BODY_FACE, geo.px(17.0), 400);
    let inner = geo.s(pw) - pad * 2.0;
    let mut lines: Vec<String> = v.text.lines().flat_map(|l| c.wrap(l, body, inner)).collect();
    if lines.len() > TEXT_LINES {
        lines.truncate(TEXT_LINES);
        if let Some(last) = lines.last_mut() {
            last.push('…');
        }
    }
    let text_h = if lines.is_empty() { 0.0 } else { line_h * lines.len() as f32 + 28.0 };
    let from = first_shown(v.rows.len(), v.rows.iter().position(|(i, _)| *i == v.focus).unwrap_or(0));
    let shown = &v.rows[from..(from + ROWS).min(v.rows.len())];
    let ph = head_h + text_h + row_h * shown.len() as f32 + foot_h;
    let (x0, y0) = (geo.x((1920.0 - pw) / 2.0), geo.y((1080.0 - ph) / 2.0));
    let (x1, y1) = (x0 + geo.s(pw), y0 + geo.s(ph));
    let hy1 = y0 + geo.s(head_h);
    let under = if state { (0x0D, 0x0D, 0x0E) } else { BLACK };
    if state {
        let r = geo.s(16.0);
        c.round_rect(x0, y0, x1, y1, r, under, 0.96);
        c.round_rect(x0, y0, x1, hy1, r, ORANGE, 1.0);
        c.rect(x0, hy1 - r, x1, hy1, ORANGE, 1.0, true);
    } else {
        c.rect(x0, y0, x1, y1, BLACK, 0.96, true);
        brand::cut_plate(&mut c, x0, y0, x1, hy1, geo.s(18.0), ORANGE);
    }
    let title_font = if state { (TITLE_FACE, geo.px(28.0), 800) } else { (super::rp::STENCIL_FACE, geo.px(32.0), 400) };
    let title = if state { v.title.clone() } else { v.title.to_uppercase() };
    let title = c.fitted(&title, title_font, inner);
    c.text(x0 + pad, (y0 + hy1) / 2.0, &title, title_font, BLACK);
    let mut y = hy1;
    if !lines.is_empty() {
        y += geo.s(14.0);
        for l in &lines {
            c.text(x0 + pad, y + geo.s(line_h) / 2.0, l, body, PAPER);
            y += geo.s(line_h);
        }
        y += geo.s(14.0);
        if !state {
            c.rect(x0, y - geo.s(1.0), x1, y, RULE, 1.0, true);
        }
    }
    let mut hits: Vec<([f32; 4], usize)> = Vec::new();
    for (i, row) in shown {
        let (ry0, ry1) = (y, y + geo.s(row_h));
        let mid = (ry0 + ry1) / 2.0;
        let on = *i == v.focus && !matches!(row, Row::Label(_));
        if on {
            if state {
                c.round_rect(x0 + geo.s(10.0), ry0 + geo.s(4.0), x1 - geo.s(10.0), ry1 - geo.s(4.0), geo.s(10.0), PICKED, 1.0);
            } else {
                c.rect(x0, ry0, x1, ry1, PICKED, 1.0, true);
                c.rect(x0, ry0, x0 + geo.s(6.0), ry1, ORANGE, 1.0, true);
            }
        }
        if !state {
            c.rect(x0, ry1 - geo.s(1.0), x1, ry1, RULE, 1.0, true);
        }
        let ink = if on { ORANGE_HI } else { PAPER };
        let half = inner * 0.5;
        match row {
            Row::Label(text) => {
                let text = c.fitted(text, small, inner);
                c.text(x0 + pad, mid, &text, small, ASH);
            }
            Row::Button(text) => {
                // A plate of its own: solid orange under the cursor.
                let (bx0, bx1, bh) = (x0 + pad, x1 - pad, geo.s(40.0));
                let (fill, word) = if on { (ORANGE, BLACK) } else { (PLATE, PAPER) };
                if state {
                    c.round_rect(bx0, mid - bh / 2.0, bx1, mid + bh / 2.0, geo.s(10.0), fill, 1.0);
                } else {
                    c.rect(bx0, mid - bh / 2.0, bx1, mid + bh / 2.0, fill, 1.0, true);
                    if !on {
                        c.outline(bx0, mid - bh / 2.0, bx1, mid + bh / 2.0, geo.s(2.0), RULE, 1.0);
                    }
                }
                let text = c.fitted(text, row_font, inner - geo.s(24.0));
                let tw = c.width(&text, row_font);
                c.text((bx0 + bx1 - tw) / 2.0, mid, &text, row_font, word);
            }
            Row::Input(text, value) => {
                let text = c.fitted(text, row_font, half - geo.s(16.0));
                c.text(x0 + pad, mid, &text, row_font, ink);
                let (fx0, fx1, fh) = (x0 + pad + half, x1 - pad, geo.s(38.0));
                c.rect(fx0, mid - fh / 2.0, fx1, mid + fh / 2.0, PLATE, 1.0, true);
                c.outline(fx0, mid - fh / 2.0, fx1, mid + fh / 2.0, geo.s(2.0), if on { ORANGE } else { RULE }, 1.0);
                // The end of a long value is what is seen: it is where the typing goes.
                let mut seen: String = value.clone();
                let room = fx1 - fx0 - geo.s(24.0);
                while c.width(&seen, body) > room && !seen.is_empty() {
                    seen.remove(0);
                }
                c.text(fx0 + geo.s(10.0), mid, &seen, body, PAPER);
                if on {
                    let cx = fx0 + geo.s(12.0) + c.width(&seen, body);
                    c.rect(cx, mid - geo.s(12.0), cx + geo.s(2.0), mid + geo.s(12.0), ORANGE_HI, 1.0, true);
                }
            }
            Row::Toggle(text, value) => {
                let text = c.fitted(text, row_font, inner - geo.s(110.0));
                c.text(x0 + pad, mid, &text, row_font, ink);
                let word = t(if *value { "menu.choice.on" } else { "menu.choice.off" });
                let (tw, th) = (geo.s(84.0), geo.s(32.0));
                let (tx1, fill, word_ink) = (x1 - pad, if *value { ORANGE } else { PLATE }, if *value { BLACK } else { ASH });
                c.round_rect(tx1 - tw, mid - th / 2.0, tx1, mid + th / 2.0, if state { th / 2.0 } else { geo.s(2.0) }, fill, 1.0);
                let ww = c.width(word, small);
                c.text(tx1 - tw + (tw - ww) / 2.0, mid, word, small, word_ink);
            }
            Row::Choice(text, value) => {
                let text = c.fitted(text, row_font, half - geo.s(16.0));
                c.text(x0 + pad, mid, &text, row_font, ink);
                let value = c.fitted(value, row_font, half - geo.s(60.0));
                let shown = format!("‹  {value}  ›");
                c.text_right(x1 - pad, mid, &shown, row_font, if on { ORANGE_HI } else { ASH });
            }
        }
        if !matches!(row, Row::Label(_)) {
            hits.push(([x0, ry0, x1, ry1], *i));
        }
        y = ry1;
    }
    // How it is used, or why an action was not sent; how many rows there are when not all show.
    let fy = y1 - geo.s(foot_h) / 2.0;
    let (line, tone) = match &v.note {
        Some(note) => (note.clone(), ORANGE_HI),
        None => (t("platform.hint").to_owned(), ASH),
    };
    let more = if v.rows.len() > ROWS { format!("{}–{} / {}", from + 1, from + shown.len(), v.rows.len()) } else { String::new() };
    let mw = c.width(&more, small);
    c.text_right(x1 - pad, fy, &more, small, ASH);
    let line = c.fitted(&line, small, inner - mw - geo.s(16.0));
    c.text(x0 + pad, fy, &line, small, tone);
    let (fw, fh) = (w as f32, h as f32);
    if let Ok(mut kept) = HITS.lock() {
        *kept = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    }
    // Around the plate the game is seen: nothing painted there is let through.
    let pixels: Vec<[u8; 4]> =
        c.px().chunks_exact(4).map(|p| if p[3] == 0 && (p[0] | p[1] | p[2]) == 0 { [0, 0, 0, 0] } else { [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }] }).collect();
    Some((w, h, pixels))
}

#[cfg(test)]
mod tests {
    use super::*;

    const FILE: &str = r#"{"v": 1, "seq": 7, "screens": [
        {"res": "shop", "id": "buy", "title": "Магазин", "text": "Что берём?\nВторой ряд.", "extra": 1, "items": [
            {"kind": "label", "text": "Товары"},
            {"kind": "input", "id": "name", "text": "Имя", "value": "Аня", "max": 5},
            {"kind": "toggle", "id": "gift", "text": "В подарок", "value": true},
            {"kind": "choice", "id": "size", "text": "Размер", "value": "M", "options": ["S", "M", "L"]},
            {"kind": "button", "id": "ok", "text": "Купить"},
            {"kind": "slider", "id": "x", "text": "?"},
            {"kind": "button", "text": "no id"}
        ]}]}"#;

    fn ui() -> Ui {
        let (seq, screens) = parse(FILE).expect("the file");
        assert_eq!(seq, 7);
        let mut u = Ui::default();
        assert!(u.take(screens), "a screen to show");
        u
    }

    #[test]
    fn the_file_is_read_as_the_format_says() {
        let u = ui();
        let top = u.top().expect("the screen");
        assert_eq!((top.res.as_str(), top.id.as_str(), top.title.as_str()), ("shop", "buy", "Магазин"));
        assert_eq!(top.text, "Что берём?\nВторой ряд.");
        // A kind the format has not, and an element with no id, are left out.
        assert_eq!(
            top.items,
            vec![
                Item::Label { text: "Товары".into() },
                Item::Input { id: "name".into(), text: "Имя".into(), value: "Аня".into(), max: 5 },
                Item::Toggle { id: "gift".into(), text: "В подарок".into(), on: true },
                Item::Choice { id: "size".into(), text: "Размер".into(), value: "M".into(), options: vec!["S".into(), "M".into(), "L".into()] },
                Item::Button { id: "ok".into(), text: "Купить".into() },
            ]
        );
        assert_eq!(u.focus, 1, "the cursor is on the first element that takes it, not the label");
        // Another version, a text that is not JSON: not the file.
        assert_eq!(parse(r#"{"v": 2, "seq": 1, "screens": []}"#), None);
        assert_eq!(parse("ui"), None);
        // The platform's start and a lost connection: no screens.
        assert_eq!(parse(r#"{"v": 1, "seq": 0, "screens": []}"#), Some((0, Vec::new())));
    }

    #[test]
    fn each_element_sends_its_value_as_the_contract_says() {
        let mut u = ui();
        let sent = |a: Option<Action>| a.map(|a| a.json());
        // The field: typed within its length, Backspace, and Enter sends the text.
        assert_eq!(u.key(b'B', Some('б')), None);
        assert_eq!(u.key(b'C', Some('"')), None);
        assert_eq!(u.key(b'D', Some('д')), None, "five characters at most");
        assert_eq!(sent(u.key(0x0D, None)).as_deref(), Some(r#"{"res": "shop", "screen": "buy", "item": "name", "value": "Аняб\""}"#));
        assert_eq!(u.key(0x08, None), None);
        assert_eq!(sent(u.key(0x0D, None)).as_deref(), Some(r#"{"res": "shop", "screen": "buy", "item": "name", "value": "Аняб"}"#));
        // The switch: true or false.
        assert_eq!(u.key(0x28, None), None);
        assert_eq!(sent(u.key(0x0D, None)).as_deref(), Some(r#"{"res": "shop", "screen": "buy", "item": "gift", "value": false}"#));
        // The choice: one of its options, around the list both ways.
        assert_eq!(u.key(0x28, None), None);
        assert_eq!(sent(u.key(0x27, None)).as_deref(), Some(r#"{"res": "shop", "screen": "buy", "item": "size", "value": "L"}"#));
        assert_eq!(sent(u.key(0x27, None)).as_deref(), Some(r#"{"res": "shop", "screen": "buy", "item": "size", "value": "S"}"#));
        assert_eq!(sent(u.key(0x25, None)).as_deref(), Some(r#"{"res": "shop", "screen": "buy", "item": "size", "value": "L"}"#));
        // The button: null. A letter on it does nothing.
        assert_eq!(u.key(0x28, None), None);
        assert_eq!(u.key(b'A', Some('a')), None);
        assert_eq!(sent(u.key(0x0D, None)).as_deref(), Some(r#"{"res": "shop", "screen": "buy", "item": "ok", "value": null}"#));
        // Down from the last goes to the first that takes the cursor, past the label.
        assert_eq!(u.key(0x28, None), None);
        assert_eq!(u.focus, 1);
    }

    #[test]
    fn a_hidden_screen_stays_hidden_until_the_script_changes_its_screens() {
        let mut u = ui();
        u.hidden = Some(("shop".into(), "buy".into()));
        assert!(u.top().is_none());
        // The same screen written again (a value changed by the script): still hidden.
        let (_, same) = parse(FILE).unwrap();
        assert!(!u.take(same));
        // Another screen on top: shown.
        let (_, other) = parse(r#"{"v": 1, "seq": 9, "screens": [{"res": "shop", "id": "done", "title": "Готово", "items": []}]}"#).unwrap();
        assert!(u.take(other));
        assert_eq!(u.top().map(|t| t.id.as_str()), Some("done"));
        // No screens: nothing to show.
        assert!(!u.take(Vec::new()));
    }

    #[test]
    fn an_action_is_a_file_of_the_folder_under_a_json_name() {
        let dir = std::env::temp_dir().join(format!("larp-platform-ui-{}", std::process::id()));
        let _ = std::fs::remove_dir_all(&dir);
        let a = Action { res: "shop".into(), screen: "buy".into(), item: "ok".into(), value: "null".into() };
        send(&dir, 1, &a).expect("written");
        send(&dir, 2, &a).expect("written");
        let mut names: Vec<String> = std::fs::read_dir(dir.join("ui-in")).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().into_owned()).collect();
        names.sort();
        let text = std::fs::read_to_string(dir.join("ui-in").join(&names[0])).unwrap();
        let _ = std::fs::remove_dir_all(&dir);
        assert_eq!(names.len(), 2, "one file an action, none left under the other name: {names:?}");
        assert!(names.iter().all(|n| n.ends_with(".json")), "{names:?}");
        assert!(names[0] < names[1], "in the order they were made");
        assert_eq!(text, a.json());
    }

    fn view_of(u: &Ui, style: super::super::brand::Style) -> View {
        let top = u.top().expect("a screen");
        let rows = top
            .items
            .iter()
            .enumerate()
            .map(|(i, it)| {
                (
                    i,
                    match it {
                        Item::Label { text } => Row::Label(text.clone()),
                        Item::Button { text, .. } => Row::Button(text.clone()),
                        Item::Input { text, value, .. } => Row::Input(text.clone(), value.clone()),
                        Item::Toggle { text, on, .. } => Row::Toggle(text.clone(), *on),
                        Item::Choice { text, value, .. } => Row::Choice(text.clone(), value.clone()),
                    },
                )
            })
            .collect();
        View { title: top.title.clone(), text: top.text.clone(), rows, focus: u.focus, note: None, style, text_scale: 1.0 }
    }

    /// The screen is painted in both styles, each element that takes the cursor a place the mouse
    /// can mean, and around the plate the game is let through.
    #[test]
    fn the_screen_is_painted_in_both_styles_with_a_place_for_each_element() {
        let _g = crate::settings::test_globals();
        let u = ui();
        for style in [super::super::brand::Style::Stencil, super::super::brand::Style::State] {
            let Some((w, h, px)) = paint(&view_of(&u, style), 1280, 720) else { return };
            assert_eq!((w, h, px.len()), (1280, 720, 1280 * 720));
            assert_eq!(px[0], [0, 0, 0, 0], "the corner is the game's");
            assert!(px.iter().any(|p| p[3] != 0), "the plate is painted");
            let hits = HITS.lock().unwrap().clone();
            assert_eq!(hits.iter().map(|(_, i)| *i).collect::<Vec<_>>(), vec![1, 2, 3, 4], "not the label");
        }
    }

    /// The screen as the game would show it, into `LARP_MENU_SHOT` (a folder).
    #[test]
    #[ignore = "writes pictures; run with LARP_MENU_SHOT"]
    fn platform_pictures() {
        let Some(dir) = std::env::var_os("LARP_MENU_SHOT") else { return };
        let dir = std::path::PathBuf::from(dir);
        let _g = crate::settings::test_globals();
        larp_core::i18n::set_language(Some("ru"));
        let mut u = ui();
        u.focus = 4;
        for (name, style) in [("platform-a", super::super::brand::Style::Stencil), ("platform-c", super::super::brand::Style::State)] {
            let (w, h, px) = paint(&view_of(&u, style), 1920, 1080).expect("painted");
            let shown: Vec<[u8; 4]> = px
                .iter()
                .map(|&[r, g, b, a]| {
                    let m = |c: u8| ((u32::from(c) * u32::from(a) + 70 * (255 - u32::from(a))) / 255) as u8;
                    [m(r), m(g), m(b), 255]
                })
                .collect();
            std::fs::write(dir.join(format!("{name}.bmp")), super::super::tests::bmp(w, h, &shown)).unwrap();
        }
    }

    #[test]
    fn the_list_scrolls_with_the_cursor() {
        assert_eq!(first_shown(5, 4), 0, "all fit");
        assert_eq!(first_shown(20, 0), 0);
        assert_eq!(first_shown(20, 10), 6);
        assert_eq!(first_shown(20, 19), 12, "the last rows");
    }
}
