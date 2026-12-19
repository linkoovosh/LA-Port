//! Panels of text the layer draws over the frame it presents: the settings
//! menu (`larp_hle::settings`) in the middle, the performance panel
//! ([`perf`]) in the top left corner, the pipelines' progress
//! (`crate::pipeline`) in the middle of the top, and the performance
//! advisor's alert or limiter bar ([`advisor`]) under it, each shown and
//! hidden on its own.
//! Drawn on the host side, at the output size, after the title's frame is
//! copied into the swap chain's buffer.
//!
//! A panel is opaque. It is drawn into pixels on the processor once per
//! change of its content, into an upload buffer of its own, and each
//! present while it shows copies that buffer into the back buffer
//! (`CopyTextureRegion`), on either path a picture reaches the swap chain
//! by (`Host::present`, and frame generation's own presents). With none
//! shown, the present reads one flag and nothing else is done; nothing runs
//! on the recording threads. The performance panel is rasterized and
//! uploaded by its own worker, so a present only records the copy.
//!
//! LinkoArts: a place can show, in place of a panel of text, a picture its
//! owner paints ([`Painter`], [`show_painted`]): the menu's new look and
//! what a LinkoArts server draws over the play (`larp_hle::settings`), in
//! places of their own beside the ones above. A painted picture is not
//! opaque: each of its pixels has an alpha, and each present while it shows
//! blends it over the back buffer with a pass of its own (`blend`), on both
//! paths, where a panel is copied.
//!
//! LinkoArts: the panels of text have its build's own colours unless a
//! theme is asked for (`LARP_OVERLAY_THEME`, which VODKA's launcher sets),
//! and the performance panel at its small size is a painted picture
//! ([`painted`]) in the corner the settings choose ([`panels`]).

pub mod advisor;
mod font;
mod painted;
pub mod panels;
pub mod perf;
#[cfg(test)]
pub(crate) mod pictures;

use std::sync::{Mutex, OnceLock};
use std::sync::atomic::{AtomicBool, AtomicU32, AtomicU64, Ordering};

/// The colour of a span of text.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub enum Tone {
    Heading,
    Text,
    Dim,
    /// A value as it stands.
    Value,
    /// A value fixed elsewhere (by the environment).
    Fixed,
    /// "Takes effect at once".
    Now,
    /// "Takes effect at the next start".
    Later,
    /// A colour of its own (the performance panel's memory pools).
    Rgb([u8; 3]),
}

/// What a row is, which sets its height and its background.
#[derive(Debug, Clone, PartialEq, Eq)]
pub enum Band {
    Plain,
    /// The panel's title row.
    Title,
    /// The row the cursor is on.
    Selected,
    /// A menu row with an inline track between two grid columns. The mark
    /// is in 65,535ths of the track.
    Slider { selected: bool, start: u16, end: u16, mark: u16 },
    /// A thin row with a line across.
    Rule,
    /// A bar graph across the row, oldest bar first, the newest against
    /// the right margin: each bar's height (255 the row's) and colour.
    /// Its spans are not drawn.
    Bars(Vec<(u8, Tone)>),
    /// A row of two lines' height whose first span is drawn at twice the
    /// size (each of its characters takes two columns); the other spans
    /// stand on its baseline.
    Head,
    /// A thin bar across the row, `thick` pixels high before scaling, a
    /// pixel below the row's top: a dim track, the parts laid on it from
    /// the left (each's length in 65,535ths of the track, and its colour),
    /// and a light mark across the row's height at `mark` (the same
    /// scale). The row is three pixels higher than the bar. Its spans are
    /// not drawn.
    Meter { parts: Vec<(u16, [u8; 3])>, mark: Option<u16>, thick: u8 },
}

/// Text at a column of the panel's grid.
#[derive(Debug, Clone, PartialEq)]
pub struct Span {
    pub column: u16,
    pub text: String,
    pub tone: Tone,
}

#[derive(Debug, Clone, PartialEq)]
pub struct Row {
    pub band: Band,
    pub spans: Vec<Span>,
}

/// A panel: rows of spans on a grid `columns` characters wide (what is
/// past the edge is cut).
#[derive(Debug, Clone, PartialEq)]
pub struct Panel {
    pub columns: u16,
    pub rows: Vec<Row>,
}

/// The columns kept clear between a row's left text and a value held
/// against its right edge, by [`Panel::fit`].
const FIT_GAP: u16 = 2;

impl Panel {
    /// Widens the panel to what its rows need, at least `least` columns, and
    /// moves every span held against the right edge (its last column the
    /// edge's) out with it. A row needs a span that ends past the edge, and
    /// a value at the edge [`FIT_GAP`] columns clear of the text before it.
    /// The panels lay their values against a width their English labels fit
    /// in; translated labels run longer ("não nomeada por nenhum pool" is 27
    /// columns of a 30-column panel), and a fixed width drew them under their
    /// values. A head row's first span takes two columns a character.
    pub fn fit(mut self, least: u16) -> Self {
        let edge = self.columns;
        let width = |row: &Row, i: usize| {
            let big = if row.band == Band::Head && i == 0 { 2 } else { 1 };
            larp_core::i18n::display_width(&row.spans[i].text) as u16 * big
        };
        let mut wanted = edge.max(least);
        for row in &self.rows {
            if matches!(row.band, Band::Bars(_) | Band::Meter { .. } | Band::Rule) {
                continue;
            }
            let mut spans: Vec<(u16, u16)> =
                (0..row.spans.len()).map(|i| (row.spans[i].column, row.spans[i].column + width(row, i))).collect();
            spans.sort_unstable();
            let mut reach = 0u16;
            for (start, end) in spans {
                if end == edge && start > 0 && reach > 0 {
                    // Moved out by what it lacks, it ends that far past the edge.
                    wanted = wanted.max(edge + (reach + FIT_GAP).saturating_sub(start));
                } else {
                    wanted = wanted.max(end);
                }
                reach = reach.max(end);
            }
        }
        let moved = wanted - edge;
        if moved > 0 {
            for row in &mut self.rows {
                for i in 0..row.spans.len() {
                    if row.spans[i].column + width(row, i) == edge && row.spans[i].column > 0 {
                        row.spans[i].column += moved;
                    }
                }
            }
        }
        self.columns = wanted;
        self
    }
}

/// A place a panel is drawn at, each with a panel of its own: the middle
/// of the output (the menu's, [`show`]), its top left corner
/// ([`show_in_corner`]), the middle of its top ([`show_at_top`]) and,
/// under that, the advisor's ([`show_alert`]): never over the F9 panel,
/// made smaller to fit, and not drawn while the settings menu shows.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Place {
    Middle = 0,
    Corner = 1,
    Top = 2,
    /// In the middle of the top too, below the panel at [`Place::Top`]
    /// while that one shows (the startup progress bar is never covered).
    Alert = 3,
    /// LinkoArts: the bottom left corner (a hint such as «Home — меню», `larp_hle::settings`).
    BottomLeft = 4,
    /// LinkoArts: the top right corner, 40 reference pixels in (a LinkoArts server's
    /// notifications, the token balance).
    TopRight = 5,
    /// LinkoArts: the left side, 40 in and 340 down (a LinkoArts server's chat).
    Left = 6,
    /// LinkoArts: the middle of the top, 40 down (an RP server's jail band).
    TopMiddle = 7,
}

/// In the order they are drawn: what a LinkoArts server shows over the
/// play first, the menu over it, then the layer's own panels as they were
/// (the advisor's after those it avoids), and the hint in the bottom left
/// corner last.
const PLACES: [Place; 8] = [
    Place::TopRight,
    Place::Left,
    Place::TopMiddle,
    Place::Middle,
    Place::Corner,
    Place::Top,
    Place::Alert,
    Place::BottomLeft,
];

/// Paints a picture for an output `width` x `height`: its size and its
/// pixels (RGBA in display values, rows top to bottom; the alpha is how
/// solid each pixel is over the frame), or none if it does not fit.
pub type Painter = std::sync::Arc<dyn Fn(u32, u32) -> Option<(u32, u32, Vec<[u8; 4]>)> + Send + Sync>;

/// What a place shows: a panel of text, or a picture painted by its owner.
#[derive(Clone)]
enum Content {
    Panel(Panel),
    Painted(Painter),
}

/// A place's content: whether it shows, and the panel or the painter with
/// its number (one more at each show, over all places).
struct Slot {
    shown: AtomicBool,
    /// Whether `panel` holds a painter (set with it, under its lock): what
    /// tells a present which way the place is drawn without that lock.
    painted: AtomicBool,
    panel: Mutex<Option<(u64, Content)>>,
}

static SLOTS: [Slot; 8] =
    [const { Slot { shown: AtomicBool::new(false), painted: AtomicBool::new(false), panel: Mutex::new(None) } }; 8];
/// Whether any panel shows: the one thing the present reads while none does.
static SHOWN: AtomicBool = AtomicBool::new(false);
/// Held while a place's flag and [`SHOWN`] change together, so that one
/// place hiding does not clear [`SHOWN`] while the other is being shown.
static CHANGING: Mutex<()> = Mutex::new(());
static NUMBER: AtomicU64 = AtomicU64::new(0);

fn put(place: Place, panel: Panel) {
    put_content(place, Content::Panel(panel));
}

fn put_content(place: Place, content: Content) {
    let slot = &SLOTS[place as usize];
    let number = NUMBER.fetch_add(1, Ordering::Relaxed) + 1;
    let before = {
        let mut held = slot.panel.lock().unwrap_or_else(|e| e.into_inner());
        slot.painted.store(matches!(content, Content::Painted(_)), Ordering::Release);
        held.replace((number, content))
    };
    // (What a painter held goes outside the lock a present takes.)
    drop(before);
    mark_shown(place);
}

fn mark_shown(place: Place) {
    let slot = &SLOTS[place as usize];
    let _changing = CHANGING.lock().unwrap_or_else(|e| e.into_inner());
    slot.shown.store(true, Ordering::Release);
    SHOWN.store(true, Ordering::Release);
}

fn take_away(place: Place) {
    let _changing = CHANGING.lock().unwrap_or_else(|e| e.into_inner());
    SLOTS[place as usize].shown.store(false, Ordering::Release);
    SHOWN.store(SLOTS.iter().any(|s| s.shown.load(Ordering::Acquire)), Ordering::Release);
}

/// Shows `panel` in the middle from the next present on, in place of the
/// one shown there.
pub fn show(panel: Panel) {
    put(Place::Middle, panel);
}

/// Shows in the middle, from the next present on, the picture `painter`
/// paints for the output (called again on each show and output change).
pub fn show_painted(painter: Painter) {
    put_content(Place::Middle, Content::Painted(painter));
}

/// Shows no panel in the middle from the next present on.
pub fn hide() {
    take_away(Place::Middle);
}

/// Shows in the corner, from the next present on, the picture `painter`
/// paints, where the panels' corner is set ([`panels::set`]). The corner
/// is the performance panel's: a picture set here (its small size,
/// [`painted`]) is drawn in place of the panel of text until a panel is
/// shown here or the corner is hidden.
pub fn show_painted_in_corner(painter: Painter) {
    put_content(Place::Corner, Content::Painted(painter));
}

/// Shows `panel` in the top left corner from the next present on, in place
/// of the one shown there.
pub(crate) fn show_in_corner(panel: Panel) {
    put(Place::Corner, panel);
}

/// Shows no panel in the corner from the next present on. A painted
/// picture there is let go of too: its owner shows it anew, and the
/// performance panel's worker, which shows without a panel here
/// (`perf::off_present`), must not bring an old picture back.
pub(crate) fn hide_corner() {
    take_away(Place::Corner);
    let slot = &SLOTS[Place::Corner as usize];
    if slot.painted.load(Ordering::Acquire) {
        let before = {
            let mut held = slot.panel.lock().unwrap_or_else(|e| e.into_inner());
            match *held {
                Some((_, Content::Painted(_))) => {
                    slot.painted.store(false, Ordering::Release);
                    held.take()
                }
                _ => None,
            }
        };
        drop(before);
    }
}

/// LinkoArts: shows in the bottom left corner, from the next present on, the picture `painter`
/// paints (a small one: a hint).
pub fn show_painted_bottom_left(painter: Painter) {
    put_content(Place::BottomLeft, Content::Painted(painter));
}

/// Shows nothing in the bottom left corner from the next present on.
pub fn hide_bottom_left() {
    take_away(Place::BottomLeft);
}

/// LinkoArts: shows in the top right corner, from the next present on, the picture `painter`
/// paints (a LinkoArts server's notifications and token balance).
pub fn show_painted_top_right(painter: Painter) {
    put_content(Place::TopRight, Content::Painted(painter));
}

/// Shows nothing in the top right corner from the next present on.
pub fn hide_top_right() {
    take_away(Place::TopRight);
}

/// LinkoArts: shows on the left, from the next present on, the picture `painter` paints (a
/// LinkoArts server's chat).
pub fn show_painted_left(painter: Painter) {
    put_content(Place::Left, Content::Painted(painter));
}

/// Shows nothing on the left from the next present on.
pub fn hide_left() {
    take_away(Place::Left);
}

/// LinkoArts: shows in the middle of the top, from the next present on, the picture `painter`
/// paints (an RP server's jail band).
pub fn show_painted_top_middle(painter: Painter) {
    put_content(Place::TopMiddle, Content::Painted(painter));
}

/// Shows nothing in the middle of the top from the next present on.
pub fn hide_top_middle() {
    take_away(Place::TopMiddle);
}

/// F9 size relative to the monitor's text scale. At 96 DPI, 50% of the
/// normal 0.75 scale would be below the renderer's 0.5 glyph scale floor.
static PANEL_PERCENT: AtomicU32 = AtomicU32::new(100);

/// Resize the F9 panel on its next drawing, within 75% to 200%.
pub fn ask_panel_scale(percent: u32) {
    PANEL_PERCENT.store(percent.clamp(75, 200), Ordering::Relaxed);
}

/// The requested F9 size before fitting the panel to the output.
pub fn panel_scale() -> u32 {
    PANEL_PERCENT.load(Ordering::Relaxed)
}

/// Shows `panel` in the middle of the top from the next present on, in
/// place of the one shown there.
pub(crate) fn show_at_top(panel: Panel) {
    put(Place::Top, panel);
}

/// Shows no panel at the top from the next present on.
pub(crate) fn hide_top() {
    take_away(Place::Top);
}

/// Shows the advisor's `panel` under the top's from the next present on.
pub(crate) fn show_alert(panel: Panel) {
    put(Place::Alert, panel);
}

/// Shows no advisor panel from the next present on.
pub(crate) fn hide_alert() {
    take_away(Place::Alert);
}

/// Whether the settings menu shows (its panel, or its painted picture, in
/// the middle).
pub(crate) fn menu_shown() -> bool {
    SLOTS[Place::Middle as usize].shown.load(Ordering::Acquire)
}

/// Whether a panel is to be drawn.
pub(crate) fn shown() -> bool {
    SHOWN.load(Ordering::Acquire)
}

/// A cell of the grid before scaling: the smoothed glyph (10 x 18) and a
/// pixel of space on either side and below it.
const CELL_W: u32 = 12;
const GLYPH_H: u32 = 18;
/// Rows' heights before scaling, and the panel's margin.
const ROW_H: u32 = 26;
const TITLE_H: u32 = 34;
const RULE_H: u32 = 12;
const MARGIN: u32 = 20;

/// How a panel is drawn: the scale of its pixels, and its spacing before
/// scaling.
#[derive(Debug, Clone, Copy, PartialEq)]
struct Look {
    /// Pixels of the picture for one before scaling; need not be whole.
    scale: f32,
    /// Around the rows, and between the panel's sides and its text.
    margin: u32,
    /// A plain row's height.
    row: u32,
    /// A line around the panel.
    border: bool,
}

impl Look {
    /// The settings menu's, at a whole scale.
    fn menu(scale: u32) -> Look {
        Look { scale: scale as f32, margin: MARGIN, row: ROW_H, border: true }
    }

    /// The corner and top banner panels: closer set, with a crisp launcher card border
    /// (LinkoArts: with no line around them in its own look, as its build drew them).
    fn corner(scale: f32) -> Look {
        Look { scale, margin: 12, row: 22, border: !own_look() }
    }

    /// A length before scaling, in the picture's pixels.
    fn px(&self, v: u32) -> u32 {
        (v as f32 * self.scale).round() as u32
    }
}

/// Theme palette for all in-game overlays (F9 performance HUD, F10 settings
/// menu, and pipeline compilation banner). Mirrors the VODKA launcher's CSS
/// design tokens (`launcher/src/theme.css`) where `LARP_OVERLAY_THEME` asks
/// for one of its themes (a variable that names no preset starts from
/// **Ember**, dark volcanic charcoal & orange). LinkoArts: without the
/// variable the panels have its build's own colours
/// ([`OverlayPalette::LINKOARTS`]).
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
struct OverlayPalette {
    bg: [u8; 3],
    bg_elevated: [u8; 3],
    surface: [u8; 3],
    surface_hover: [u8; 3],
    border: [u8; 3],
    border_strong: [u8; 3],
    fg: [u8; 3],
    fg_muted: [u8; 3],
    fg_subtle: [u8; 3],
    accent: [u8; 3],
    ok: [u8; 3],
    warn: [u8; 3],
    danger: [u8; 3],
}

fn blend(a: [u8; 3], b: [u8; 3], t: f32) -> [u8; 3] {
    std::array::from_fn(|i| (f32::from(a[i]) + (f32::from(b[i]) - f32::from(a[i])) * t).round().clamp(0.0, 255.0) as u8)
}

fn parse_hex_rgb(value: &str) -> Option<[u8; 3]> {
    let hex = value.trim().strip_prefix('#').unwrap_or(value.trim());
    if hex.len() != 6 {
        return None;
    }
    let r = u8::from_str_radix(&hex[0..2], 16).ok()?;
    let g = u8::from_str_radix(&hex[2..4], 16).ok()?;
    let b = u8::from_str_radix(&hex[4..6], 16).ok()?;
    Some([r, g, b])
}

impl OverlayPalette {
    /// LinkoArts: the colours its build's panels of text had (dark slate, white
    /// headings, grey labels, light blue values, no orange), by the fields
    /// those panels are drawn from: the ground, the title's band, the track
    /// of a meter, the remainder of the card's memory, the rules, the line
    /// around the menu, the heading and a meter's mark, the labels, the
    /// smaller pools, the values, what takes effect at once, what is fixed
    /// elsewhere, and (it had none) a problem's red, its ray tracing pool's.
    const LINKOARTS: Self = Self {
        bg: [16, 18, 24],
        bg_elevated: [26, 32, 46],
        surface: [46, 54, 70],
        surface_hover: [84, 92, 110],
        border: [46, 54, 70],
        border_strong: [58, 74, 102],
        fg: [238, 241, 246],
        fg_muted: [128, 138, 152],
        fg_subtle: [136, 140, 150],
        accent: [146, 210, 255],
        ok: [132, 204, 148],
        warn: [228, 182, 100],
        danger: [255, 98, 124],
    };

    const EMBER: Self = Self {
        bg: [0x0c, 0x0b, 0x0a],
        bg_elevated: [0x14, 0x12, 0x10],
        surface: [0x1c, 0x19, 0x17],
        surface_hover: [0x26, 0x22, 0x1f],
        border: [0x2a, 0x25, 0x22],
        border_strong: [0x43, 0x3b, 0x35],
        fg: [0xf5, 0xf2, 0xee],
        fg_muted: [0xa8, 0x9f, 0x96],
        fg_subtle: [0x73, 0x6a, 0x62],
        accent: [0xf9, 0x73, 0x16],
        ok: [0x4a, 0xde, 0x80],
        warn: [0xfb, 0xbf, 0x24],
        danger: [0xf8, 0x71, 0x71],
    };

    const OBSIDIAN: Self = Self {
        bg: [0x0c, 0x0c, 0x0c],
        bg_elevated: [0x12, 0x12, 0x12],
        surface: [0x18, 0x18, 0x18],
        surface_hover: [0x22, 0x22, 0x22],
        border: [0x26, 0x26, 0x26],
        border_strong: [0x3e, 0x3e, 0x3e],
        fg: [0xf2, 0xf2, 0xf2],
        fg_muted: [0xa3, 0xa3, 0xa3],
        fg_subtle: [0x6e, 0x6e, 0x6e],
        accent: [0xf5, 0xf5, 0xf5],
        ok: [0x7f, 0xa6, 0x8a],
        warn: [0xbf, 0xa0, 0x6c],
        danger: [0xbf, 0x75, 0x75],
    };

    const PAPER: Self = Self {
        bg: [0xf7, 0xf6, 0xf3],
        bg_elevated: [0xfd, 0xfd, 0xfc],
        surface: [0xef, 0xed, 0xe8],
        surface_hover: [0xe5, 0xe2, 0xdb],
        border: [0xde, 0xdb, 0xd4],
        border_strong: [0xb5, 0xb0, 0xa6],
        fg: [0x14, 0x14, 0x13],
        fg_muted: [0x52, 0x50, 0x4c],
        fg_subtle: [0x82, 0x7f, 0x78],
        accent: [0x14, 0x14, 0x13],
        ok: [0x3f, 0x6b, 0x4b],
        warn: [0x8f, 0x6c, 0x2e],
        danger: [0x94, 0x3d, 0x3d],
    };

    const ZINC: Self = Self {
        bg: [0x18, 0x18, 0x1b],
        bg_elevated: [0x1f, 0x1f, 0x23],
        surface: [0x27, 0x27, 0x2c],
        surface_hover: [0x31, 0x31, 0x38],
        border: [0x32, 0x32, 0x3a],
        border_strong: [0x4d, 0x4d, 0x59],
        fg: [0xf4, 0xf4, 0xf6],
        fg_muted: [0xa1, 0xa1, 0xaa],
        fg_subtle: [0x71, 0x71, 0x7a],
        accent: [0xf4, 0xf4, 0xf6],
        ok: [0x7e, 0xa6, 0x8d],
        warn: [0xc2, 0xa4, 0x6e],
        danger: [0xc2, 0x78, 0x7c],
    };

    const CHALK: Self = Self {
        bg: [0xe6, 0xe6, 0xe4],
        bg_elevated: [0xf0, 0xf0, 0xee],
        surface: [0xdc, 0xdc, 0xd9],
        surface_hover: [0xd0, 0xd0, 0xcc],
        border: [0xc4, 0xc4, 0xc0],
        border_strong: [0x92, 0x92, 0x8d],
        fg: [0x17, 0x17, 0x17],
        fg_muted: [0x4a, 0x4a, 0x48],
        fg_subtle: [0x72, 0x72, 0x6f],
        accent: [0x1a, 0x1a, 0x1a],
        ok: [0x38, 0x61, 0x44],
        warn: [0x87, 0x64, 0x28],
        danger: [0x8c, 0x38, 0x38],
    };

    const INK: Self = Self {
        bg: [0x00, 0x00, 0x00],
        bg_elevated: [0x08, 0x08, 0x08],
        surface: [0x11, 0x11, 0x11],
        surface_hover: [0x1d, 0x1d, 0x1d],
        border: [0x2c, 0x2c, 0x2c],
        border_strong: [0x68, 0x68, 0x68],
        fg: [0xff, 0xff, 0xff],
        fg_muted: [0xc2, 0xc2, 0xc2],
        fg_subtle: [0x80, 0x80, 0x80],
        accent: [0xff, 0xff, 0xff],
        ok: [0xff, 0xff, 0xff],
        warn: [0xb8, 0xb8, 0xb8],
        danger: [0xff, 0xff, 0xff],
    };

    fn from_preset(name: &str) -> Option<Self> {
        match name.trim().to_ascii_lowercase().as_str() {
            "linkoarts" => Some(Self::LINKOARTS),
            "ember" => Some(Self::EMBER),
            "obsidian" => Some(Self::OBSIDIAN),
            "paper" => Some(Self::PAPER),
            "zinc" => Some(Self::ZINC),
            "chalk" => Some(Self::CHALK),
            "ink" => Some(Self::INK),
            _ => None,
        }
    }

    fn parse(spec: &str) -> Self {
        let mut p = Self::EMBER;
        for part in spec.split(';').map(str::trim).filter(|s| !s.is_empty()) {
            if let Some((key, val)) = part.split_once('=') {
                if key.eq_ignore_ascii_case("preset") {
                    if let Some(preset) = Self::from_preset(val) {
                        p = preset;
                    }
                    continue;
                }
                let Some(rgb) = parse_hex_rgb(val) else { continue };
                match key.trim().to_ascii_lowercase().as_str() {
                    "bg" => p.bg = rgb,
                    "bg-elevated" => p.bg_elevated = rgb,
                    "surface" => p.surface = rgb,
                    "surface-hover" => p.surface_hover = rgb,
                    "border" => p.border = rgb,
                    "border-strong" => p.border_strong = rgb,
                    "fg" => p.fg = rgb,
                    "fg-muted" => p.fg_muted = rgb,
                    "fg-subtle" => p.fg_subtle = rgb,
                    "accent" => p.accent = rgb,
                    "ok" => p.ok = rgb,
                    "warn" => p.warn = rgb,
                    "danger" => p.danger = rgb,
                    _ => {}
                }
            } else if let Some(preset) = Self::from_preset(part) {
                p = preset;
            }
        }
        p
    }

    /// Whether this is LinkoArts' own look, whole: its build's panels had a
    /// few colours a theme derives from others (below), and no line or
    /// stripe around a corner's panel.
    fn own(&self) -> bool {
        *self == Self::LINKOARTS
    }

    fn selected_band(&self) -> [u8; 3] {
        if self.own() { [36, 54, 86] } else { blend(self.surface, self.accent, 0.20) }
    }

    fn text(&self) -> [u8; 3] {
        if self.own() { [214, 220, 230] } else { blend(self.fg, self.fg_muted, 0.12) }
    }

    /// "Takes effect at the next start".
    fn later(&self) -> [u8; 3] {
        if self.own() { [212, 170, 112] } else { self.warn }
    }

    /// The free space of the layer's heaps, in the performance panel.
    fn free(&self) -> [u8; 3] {
        if self.own() { [112, 132, 162] } else { self.border_strong }
    }
}

fn palette() -> &'static OverlayPalette {
    static PALETTE: OnceLock<OverlayPalette> = OnceLock::new();
    PALETTE.get_or_init(|| {
        std::env::var("LARP_OVERLAY_THEME")
            .ok()
            .filter(|s| !s.trim().is_empty())
            .map(|s| OverlayPalette::parse(&s))
            .unwrap_or(OverlayPalette::LINKOARTS)
    })
}

/// LinkoArts: whether the panels have its build's own look (no theme asked
/// for, or its own by name), which is more than the palette's colours: no
/// line around a corner's panel, and the memory pools' own colours.
pub(crate) fn own_look() -> bool {
    palette().own()
}

/// The bar of the pipelines' progress (`crate::pipeline`): the theme's accent;
/// in LinkoArts' own look, the blue its build's bar had.
pub(crate) fn progress_rgb() -> [u8; 3] {
    let p = palette();
    if p.own() { [120, 170, 255] } else { p.accent }
}

pub(crate) fn ok_rgb() -> [u8; 3] {
    palette().ok
}

pub(crate) fn warn_rgb() -> [u8; 3] {
    palette().warn
}

pub(crate) fn danger_rgb() -> [u8; 3] {
    palette().danger
}

pub(crate) fn free_rgb() -> [u8; 3] {
    palette().free()
}

pub(crate) fn other_rgb() -> [u8; 3] {
    palette().fg_subtle
}

pub(crate) fn unnamed_rgb() -> [u8; 3] {
    palette().surface_hover
}

fn tone(t: Tone) -> [u8; 3] {
    let p = palette();
    match t {
        Tone::Heading => p.fg,
        Tone::Text => p.text(),
        Tone::Dim => p.fg_muted,
        Tone::Value => p.accent,
        Tone::Fixed => p.warn,
        Tone::Now => p.ok,
        Tone::Later => p.later(),
        Tone::Rgb(colour) => colour,
    }
}

fn row_height(band: &Band, look: &Look) -> u32 {
    match band {
        Band::Title => TITLE_H,
        Band::Rule => RULE_H,
        Band::Bars(_) | Band::Head => 2 * look.row,
        Band::Meter { thick, .. } => u32::from(*thick) + 3,
        Band::Plain | Band::Selected | Band::Slider { .. } => look.row,
    }
}

/// Where the first row starts before scaling: a title row against the
/// border, any other a margin below it.
fn top(panel: &Panel, look: &Look) -> u32 {
    if panel.rows.first().is_some_and(|r| r.band == Band::Title) { 1 } else { look.margin }
}

/// The panel's size in pixels before scaling.
fn size(panel: &Panel, look: &Look) -> (u32, u32) {
    let width = 2 * look.margin + u32::from(panel.columns) * CELL_W;
    let height = top(panel, look) + look.margin + panel.rows.iter().map(|r| row_height(&r.band, look)).sum::<u32>();
    (width, height)
}

/// The largest whole scale at which the menu's panel fits the output, from
/// one for each 1080 rows of it; 0 if it does not fit at 1.
fn scale(panel: &Panel, width: u32, height: u32) -> u32 {
    let (w, h) = size(panel, &Look::menu(1));
    let mut s = (height / 1080).max(1);
    while s > 0 && (w * s > width || h * s > height) {
        s -= 1;
    }
    s
}

/// The pointer's fractional column on the settings slider row. During a
/// drag keep tracking horizontally even if the pointer leaves the row.
/// The cursor is normalized to the client area, which may stretch the output.
pub fn menu_slider_column(output: (u32, u32), cursor: [f32; 2], dragging: bool) -> Option<f32> {
    let slot = &SLOTS[Place::Middle as usize];
    if !slot.shown.load(Ordering::Acquire) {
        return None;
    }
    let guard = slot.panel.lock().unwrap_or_else(|e| e.into_inner());
    // (A painted picture has no grid: its owner knows where its own sliders are.)
    let Content::Panel(panel) = &guard.as_ref()?.1 else { return None };
    slider_column(panel, output, cursor, dragging)
}

fn slider_column(panel: &Panel, (width, height): (u32, u32), [x, y]: [f32; 2], dragging: bool) -> Option<f32> {
    let s = scale(panel, width, height);
    if s == 0 {
        return None;
    }
    let look = Look::menu(s);
    let (w, h) = size(panel, &look);
    let local = |v: f32, output, extent| (v * output as f32 - ((output - extent * s) / 2) as f32) / s as f32;
    let y = local(y, height, h);
    let mut at = top(panel, &look);
    for row in &panel.rows {
        let bottom = at + row_height(&row.band, &look);
        if matches!(row.band, Band::Slider { .. }) && (dragging || (at as f32..bottom as f32).contains(&y)) {
            return Some((local(x, width, w) - look.margin as f32) / CELL_W as f32);
        }
        at = bottom;
    }
    None
}

/// A panel drawn: `width` x `height` pixels, RGB, rows top to bottom.
pub(crate) struct Picture {
    pub(crate) width: u32,
    pub(crate) height: u32,
    pub(crate) pixels: Vec<[u8; 3]>,
}

/// Draws `panel` as `look` has it. An edge is its place before scaling
/// times the look's scale, rounded to a pixel. A glyph's pixels are laid
/// over the picture by how much of each of the picture's they cover, so
/// text keeps its shape at a scale that is not whole; at a whole scale
/// every pixel is covered wholly or not at all.
fn raster(panel: &Panel, look: Look) -> Picture {
    let p = palette();
    let (w, h) = size(panel, &look);
    let px = |v: u32| look.px(v);
    let (width, height) = (px(w).max(1), px(h).max(1));
    let one = px(1).max(1);
    let mut pixels = vec![p.bg; (width * height) as usize];
    let mut fill = |x0: u32, y0: u32, x1: u32, y1: u32, colour: [u8; 3]| {
        let (x0, x1) = (x0.min(width), x1.min(width));
        for y in y0..y1.min(height) {
            let row = (y * width) as usize;
            if x0 < x1 {
                pixels[row + x0 as usize..row + x1 as usize].fill(colour);
            }
        }
    };
    if look.border {
        fill(0, 0, width, one, p.border_strong);
        fill(0, height - one, width, height, p.border_strong);
        fill(0, 0, one, height, p.border_strong);
        fill(width - one, 0, width, height, p.border_strong);
    }
    let mut y = top(panel, &look);
    // Text, drawn once the bands are down: column, top before scaling, the
    // glyphs' size (1, or 2 for a head row's first span), text, colour.
    let mut texts: Vec<(u32, u32, u32, &str, [u8; 3])> = Vec::new();
    for row in &panel.rows {
        let rh = row_height(&row.band, &look);
        let (y0, y1) = (px(y), px(y + rh));
        match &row.band {
            Band::Title => {
                fill(one, y0, width - one, y1, p.bg_elevated);
                fill(one, y1.saturating_sub(one), width - one, y1, p.border);
            }
            Band::Selected | Band::Slider { selected: true, .. } => {
                let left = px(look.margin / 2);
                let right = width.saturating_sub(left);
                fill(left, y0, right, y1, p.selected_band());
                fill(left, y0, left + px(3).max(1), y1, p.accent);
            }
            Band::Rule => {
                let line = px(y + rh / 2);
                fill(px(look.margin), line, width - px(look.margin), line + one, p.border);
            }
            Band::Bars(bars) => {
                // A baseline, and the bars standing on it in slots of three
                // (two of bar, one of gap) before scaling.
                let (left, right) = (look.margin, w - look.margin);
                let base = y + rh - 1;
                fill(px(left), px(base), px(right), y1, p.border);
                let shown = bars.len().min(((right - left) / 3) as usize);
                let mut x = right - shown as u32 * 3;
                for &(tall, tone_of) in &bars[bars.len() - shown..] {
                    let bar = (u32::from(tall) * (rh - 2) / 255).max(u32::from(tall > 0));
                    fill(px(x), px(base - bar), px(x + 2), px(base), tone(tone_of));
                    x += 3;
                }
                y += rh;
                continue;
            }
            Band::Meter { parts, mark, thick } => {
                let (left, right) = (px(look.margin), px(w - look.margin));
                let (top, bottom) = (px(y + 1), px(y + 1 + u32::from(*thick)));
                let bottom = bottom.max(top + 1);
                fill(left, top, right, bottom, p.surface);
                let along = |at: u64| left + (at * u64::from(right - left) / u64::from(u16::MAX)) as u32;
                let mut at = 0u64;
                for &(len, colour) in parts {
                    let next = (at + u64::from(len)).min(u64::from(u16::MAX));
                    fill(along(at), top, along(next), bottom, colour);
                    at = next;
                }
                if let Some(mark) = mark {
                    let x = along(u64::from(*mark)).min(right - one);
                    fill(x, y0, x + one, y1, p.fg);
                }
                y += rh;
                continue;
            }
            Band::Plain | Band::Head | Band::Slider { selected: false, .. } => {}
        }
        if let Band::Slider { start, end, mark, .. } = row.band {
            let edge = |col| px(look.margin + u32::from(col) * CELL_W);
            let (left, right) = (edge(start), edge(end));
            let mid = y + rh / 2;
            fill(left, px(mid - 2), right, px(mid + 2), p.border_strong);
            let x = left + (u64::from(right.saturating_sub(left)) * u64::from(mark) / u64::from(u16::MAX)) as u32;
            fill(left, px(mid - 2), x, px(mid + 2), p.accent);
            fill(x.saturating_sub(px(3)), px(mid - 8), x + px(3), px(mid + 8), p.fg);
        }
        // Glyphs sit in the middle of their row. In a head row the first
        // span's are twice the size and the others stand on its baseline (a
        // glyph's is 14 of its 18 rows down).
        let head = row.band == Band::Head;
        let first = y + rh.saturating_sub(GLYPH_H * if head { 2 } else { 1 }) / 2;
        for (n, span) in row.spans.iter().enumerate() {
            let (big, at) = match (head, n) {
                (true, 0) => (2, first),
                (true, _) => (1, first + 14),
                (false, _) => (1, first),
            };
            texts.push((u32::from(span.column), at, big, span.text.as_str(), tone(span.tone)));
        }
        y += rh;
    }
    // (The theme's stripe along the top; LinkoArts' own look has none.)
    if look.border && !p.own() {
        let stripe = px(2).max(1);
        fill(one, one, width.saturating_sub(one), (one + stripe).min(height), p.accent);
    }
    let is_zh_tw = larp_core::i18n::language() == "zh-TW";
    for (column, top, big, text, colour) in texts {
        // A character takes one column of the grid, or two (Chinese): `at`
        // is where the next one goes.
        let mut at = column;
        for c in text.chars() {
            let cw = larp_core::i18n::char_width(c) as u32 * big;
            let column = at;
            if column + cw > u32::from(panel.columns) {
                break;
            }
            at += cw;
            if c == ' ' {
                continue;
            }
            // What is not ASCII is drawn by Windows into the cell it takes,
            // already at the picture's scale: laid over by its coverage.
            if !c.is_ascii() {
                let (x0, y0) = (px(look.margin + column * CELL_W), px(top));
                let (cell_w, cell_h) = (px(cw * CELL_W).max(1), px(GLYPH_H * big).max(1));
                if let Some(mask) = font::rasterize_unicode(c, cell_w, cell_h, is_zh_tw) {
                    for y in y0..(y0 + cell_h).min(height) {
                        for x in x0..(x0 + cell_w).min(width) {
                            let alpha = mask[((y - y0) * cell_w + (x - x0)) as usize];
                            if alpha > 0 {
                                let cover = f32::from(alpha) / 255.0;
                                let at = (y * width + x) as usize;
                                let under = pixels[at];
                                pixels[at] = std::array::from_fn(|n| {
                                    (f32::from(under[n]) + (f32::from(colour[n]) - f32::from(under[n])) * cover).round() as u8
                                });
                            }
                        }
                    }
                    continue;
                }
                // (Where Windows draws none, the font's box, as before.)
            }
            let glyph = font::glyph(c);
            let left = look.margin + column * CELL_W + big;
            // The picture's pixels for one of the glyph's.
            let k = look.scale * big as f32;
            let (x0, y0) = (px(left), px(top));
            // Sampling below uses the rounded origin. Rounding the far
            // edge separately can lose the final partial column or row.
            let x1 = (x0 + (glyph[0].len() as f32 * k).ceil() as u32).min(width);
            let y1 = (y0 + (GLYPH_H as f32 * k).ceil() as u32).min(height);
            for y in y0..y1 {
                let (v0, v1) = ((y - y0) as f32 / k, (y + 1 - y0) as f32 / k);
                for x in x0..x1 {
                    let (u0, u1) = ((x - x0) as f32 / k, (x + 1 - x0) as f32 / k);
                    let mut cover = 0.0f32;
                    for gy in (v0 as usize)..glyph.len().min(v1.ceil() as usize) {
                        let tall = v1.min(gy as f32 + 1.0) - v0.max(gy as f32);
                        for gx in (u0 as usize)..glyph[gy].len().min(u1.ceil() as usize) {
                            if glyph[gy][gx] {
                                cover += tall * (u1.min(gx as f32 + 1.0) - u0.max(gx as f32));
                            }
                        }
                    }
                    let cover = (cover / ((u1 - u0) * (v1 - v0))).clamp(0.0, 1.0);
                    if cover > 0.0 {
                        let at = (y * width + x) as usize;
                        let under = pixels[at];
                        pixels[at] = std::array::from_fn(|n| {
                            (f32::from(under[n]) + (f32::from(colour[n]) - f32::from(under[n])) * cover).round() as u8
                        });
                    }
                }
            }
        }
    }
    Picture {
        width,
        height,
        pixels,
    }
}

/// How a back buffer's texel is laid out.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(crate) enum Texel {
    Rgba8,
    Bgra8,
    Rgb10a2,
    /// Four half floats; the colours are made linear.
    Rgba16f,
}

impl Texel {
    pub(crate) fn bytes(self) -> usize {
        if self == Texel::Rgba16f { 8 } else { 4 }
    }
}

/// An f32 in [0, 1] as an IEEE half (normal values and zero only).
fn half(v: f32) -> u16 {
    if v <= 0.0 {
        return 0;
    }
    let bits = v.to_bits();
    let exp = ((bits >> 23) & 0xFF) as i32 - 127 + 15;
    if exp <= 0 {
        return 0;
    }
    ((exp as u16) << 10) | ((bits >> 13) & 0x3FF) as u16
}

/// Writes `picture` into `to`, rows `pitch` bytes apart, as `texel`s.
/// The colours are display values: stored as they are in the eight- and
/// ten-bit formats (which the title's frame fills with display values),
/// made linear for the float one. HDR10 uploads use the paper white bits
/// captured with the output, including when a worker draws the panel later.
///
/// # Safety
/// `to` must be writable for `pitch * picture.height` bytes, and `pitch`
/// at least `picture.width * texel.bytes()`.
pub(crate) unsafe fn encode_with_white(picture: &Picture, texel: Texel, to: *mut u8, pitch: usize, pq_white: Option<u32>) {
    let pq = pq_white.map(f32::from_bits);
    let mut pq_cache: std::collections::HashMap<[u8; 3], u32> = std::collections::HashMap::new();
    let linear = |v: u8| {
        let c = f32::from(v) / 255.0;
        if c <= 0.04045 {
            c / 12.92
        } else {
            ((c + 0.055) / 1.055).powf(2.4)
        }
    };
    for y in 0..picture.height as usize {
        let row = &picture.pixels[y * picture.width as usize..(y + 1) * picture.width as usize];
        // SAFETY: inside the caller's rows.
        let out = unsafe { to.add(y * pitch) };
        for (x, &[r, g, b]) in row.iter().enumerate() {
            // SAFETY: as above; `x` is below the width.
            unsafe {
                match texel {
                    Texel::Rgba8 => out
                        .add(4 * x)
                        .cast::<[u8; 4]>()
                        .write_unaligned([r, g, b, 255]),
                    Texel::Bgra8 => out
                        .add(4 * x)
                        .cast::<[u8; 4]>()
                        .write_unaligned([b, g, r, 255]),
                    Texel::Rgb10a2 => {
                        let ten = |v: u8| u32::from(v) * 1023 / 255;
                        let v = match pq {
                            Some(white) => *pq_cache
                                .entry([r, g, b])
                                .or_insert_with(|| crate::hdr::pq_word([r, g, b], white)),
                            None => ten(r) | ten(g) << 10 | ten(b) << 20 | 3 << 30,
                        };
                        out.add(4 * x).cast::<u32>().write_unaligned(v);
                    }
                    Texel::Rgba16f => {
                        let v = [half(linear(r)), half(linear(g)), half(linear(b)), half(1.0)];
                        out.add(8 * x).cast::<[u16; 4]>().write_unaligned(v);
                    }
                }
            }
        }
    }
}

/// Snapshot the new panel under the same lock as its generation. Fitting,
/// rasterizing and uploading all happen after releasing the lock.
fn changed_panel(place: Place, drawn: u64) -> Option<(u64, Panel)> {
    let panel = SLOTS[place as usize].panel.lock().unwrap_or_else(|e| e.into_inner());
    let (number, Content::Panel(panel)) = panel.as_ref()? else { return None };
    (*number != drawn).then(|| (*number, panel.clone()))
}

/// [`changed_panel`] for a painted picture: the new painter, called after
/// the lock is released.
fn changed_painter(place: Place, drawn: u64) -> Option<(u64, Painter)> {
    let panel = SLOTS[place as usize].panel.lock().unwrap_or_else(|e| e.into_inner());
    let (number, Content::Painted(painter)) = panel.as_ref()? else { return None };
    (*number != drawn).then(|| (*number, painter.clone()))
}

pub(crate) use copy::record;
use copy::{Output as CornerOutput, Prepared, prepare_corner};

/// A painted picture blended over the back buffer by each pixel's alpha:
/// one triangle whose pixel shader reads the picture from an upload
/// buffer.
mod blend {
    use std::sync::{Mutex, OnceLock};

    use windows::Win32::Foundation::RECT;
    use windows::Win32::Graphics::Direct3D12::*;
    use windows::Win32::Graphics::Dxgi::Common::*;
    use windows::core::s;

    use crate::host::{Host, transition};

    const SOURCE: &str = r#"
#define RS "RootConstants(num32BitConstants=8, b0), SRV(t0)"
cbuffer Set : register(b0) { uint left; uint top; uint pitch; uint linear_light; uint wide; uint high; uint pq; float paper_white; };
ByteAddressBuffer picture : register(t0);
static const float PQ_M1 = 0.1593017578125, PQ_M2 = 78.84375;
static const float PQ_C1 = 0.8359375, PQ_C2 = 18.8515625, PQ_C3 = 18.6875;
static const float3x3 BT709_TO_BT2020 = {
    0.6274039, 0.3292830, 0.0433131,
    0.0690973, 0.9195404, 0.0113623,
    0.0163914, 0.0880133, 0.8955953,
};
[RootSignature(RS)]
float4 corner(uint i : SV_VertexID) : SV_Position {
    return float4(float(i & 1) * 4.0 - 1.0, float(i >> 1) * 4.0 - 1.0, 0.0, 1.0);
}
[RootSignature(RS)]
float4 shade(float4 at : SV_Position) : SV_Target {
    // Kept inside the picture: helper lanes past its edge must not read
    // outside the buffer (a root view has no bounds check).
    uint2 p = uint2(clamp(int2(at.xy) - int2(left, top), int2(0, 0), int2(wide, high) - 1));
    uint word = picture.Load(p.y * pitch + p.x * 4);
    float4 c = float4(word & 255, (word >> 8) & 255, (word >> 16) & 255, word >> 24) / 255.0;
    if (linear_light != 0) {
        float3 lo = c.rgb / 12.92;
        float3 hi = pow((c.rgb + 0.055) / 1.055, 2.4);
        c.rgb = lerp(hi, lo, step(c.rgb, 0.04045));
    }
    if (pq != 0) {
        c.rgb = mul(BT709_TO_BT2020, pow(c.rgb, 2.2)) * (paper_white / 10000.0);
        float3 q = pow(saturate(c.rgb), PQ_M1);
        c.rgb = pow((PQ_C1 + PQ_C2 * q) / (1 + PQ_C3 * q), PQ_M2);
    }
    return c;
}
"#;

    struct Pass {
        root: ID3D12RootSignature,
        vs: Vec<u8>,
        ps: Vec<u8>,
        made: Mutex<Vec<(i32, Option<ID3D12PipelineState>)>>,
    }
    // SAFETY: D3D12 objects are free-threaded.
    unsafe impl Send for Pass {}
    // SAFETY: as above.
    unsafe impl Sync for Pass {}

    fn pass(host: &Host) -> Option<&'static Pass> {
        static PASS: OnceLock<Option<Pass>> = OnceLock::new();
        PASS.get_or_init(|| {
            let made = || -> windows::core::Result<Pass> {
                let vs = crate::host::compile(SOURCE, s!("corner"), s!("vs_5_1"))?;
                let ps = crate::host::compile(SOURCE, s!("shade"), s!("ps_5_1"))?;
                // SAFETY: the root signature is inside the pixel shader.
                let root: ID3D12RootSignature = unsafe { host.device.CreateRootSignature(0, &ps[..])? };
                Ok(Pass { root, vs, ps, made: Mutex::default() })
            };
            made().inspect_err(|e| tracing::warn!(error = %e, "overlay: no blend pass, the menu is drawn solid")).ok()
        })
        .as_ref()
    }

    fn pipeline(host: &Host, pass: &Pass, format: DXGI_FORMAT) -> Option<ID3D12PipelineState> {
        let mut made = pass.made.lock().unwrap_or_else(|e| e.into_inner());
        if let Some((_, p)) = made.iter().find(|m| m.0 == format.0) {
            return p.clone();
        }
        let code = |bytes: &[u8]| D3D12_SHADER_BYTECODE { pShaderBytecode: bytes.as_ptr().cast(), BytecodeLength: bytes.len() };
        let mut blend = D3D12_BLEND_DESC::default();
        blend.RenderTarget[0] = D3D12_RENDER_TARGET_BLEND_DESC {
            BlendEnable: true.into(),
            SrcBlend: D3D12_BLEND_SRC_ALPHA,
            DestBlend: D3D12_BLEND_INV_SRC_ALPHA,
            BlendOp: D3D12_BLEND_OP_ADD,
            SrcBlendAlpha: D3D12_BLEND_ZERO,
            DestBlendAlpha: D3D12_BLEND_ONE,
            BlendOpAlpha: D3D12_BLEND_OP_ADD,
            RenderTargetWriteMask: 0x7,
            ..Default::default()
        };
        let mut formats = [DXGI_FORMAT(0); 8];
        formats[0] = format;
        // SAFETY: the description points at live data and never releases its pointer.
        let p = unsafe {
            let desc = D3D12_GRAPHICS_PIPELINE_STATE_DESC {
                pRootSignature: std::mem::transmute_copy(&pass.root),
                VS: code(&pass.vs[..]),
                PS: code(&pass.ps[..]),
                BlendState: blend,
                SampleMask: u32::MAX,
                RasterizerState: D3D12_RASTERIZER_DESC {
                    FillMode: D3D12_FILL_MODE_SOLID,
                    CullMode: D3D12_CULL_MODE_NONE,
                    DepthClipEnable: true.into(),
                    ..Default::default()
                },
                PrimitiveTopologyType: D3D12_PRIMITIVE_TOPOLOGY_TYPE_TRIANGLE,
                NumRenderTargets: 1,
                RTVFormats: formats,
                SampleDesc: DXGI_SAMPLE_DESC { Count: 1, Quality: 0 },
                ..Default::default()
            };
            host.device.CreateGraphicsPipelineState::<ID3D12PipelineState>(&desc)
        }
        .inspect_err(|e| tracing::warn!(error = %e, format = format.0, "overlay: no blend pipeline for this format"))
        .ok();
        made.push((format.0, p.clone()));
        p
    }

    fn takes(format: DXGI_FORMAT) -> bool {
        [DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_R10G10B10A2_UNORM, DXGI_FORMAT_R16G16B16A16_FLOAT]
            .contains(&format)
    }

    /// Whether a picture can be blended over a back buffer of `format`.
    pub(super) fn ready(host: &Host, format: DXGI_FORMAT) -> bool {
        takes(format) && pass(host).is_some_and(|p| pipeline(host, p, format).is_some())
    }

    /// The pass's words for a picture at `at`, `size` pixels in rows `pitch`
    /// bytes apart, over a back buffer of `format`: made linear for the
    /// float format, and on an HDR10 output (`pq_white`, the paper white's
    /// bits captured with the output, as a panel's upload has it) BT.2020
    /// in PQ with its white there.
    pub(super) fn words(format: DXGI_FORMAT, pq_white: Option<u32>, pitch: u32, at: (u32, u32), size: (u32, u32)) -> [u32; 8] {
        let linear = u32::from(format == DXGI_FORMAT_R16G16B16A16_FLOAT);
        let pq = pq_white.filter(|_| format == DXGI_FORMAT_R10G10B10A2_UNORM);
        [at.0, at.1, pitch, linear, size.0.max(1), size.1.max(1), u32::from(pq.is_some()), pq.unwrap_or(0)]
    }

    /// Records `picture` (RGBA rows `pitch` bytes apart, `size` pixels)
    /// blended over `back` (a copy destination, left so) at `at`.
    #[allow(clippy::too_many_arguments)]
    pub(super) fn draw(
        host: &Host,
        list: &ID3D12GraphicsCommandList,
        back: &ID3D12Resource,
        format: DXGI_FORMAT,
        (width, height): (u32, u32),
        pq_white: Option<u32>,
        picture: &ID3D12Resource,
        pitch: u32,
        at: (u32, u32),
        size: (u32, u32),
    ) -> bool {
        if !takes(format) || at.0 >= width || at.1 >= height {
            return false;
        }
        let Some(pass) = pass(host) else { return false };
        let Some(pipeline) = pipeline(host, pass, format) else { return false };
        let rtv = host.rtv(0, Some(back), None);
        let words = words(format, pq_white, pitch, at, size);
        let rect = RECT {
            left: at.0 as i32,
            top: at.1 as i32,
            right: (at.0 + size.0).min(width) as i32,
            bottom: (at.1 + size.1).min(height) as i32,
        };
        // SAFETY: an open list; live resources; the pass lives as long as the process.
        unsafe {
            list.ResourceBarrier(&[transition(back, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET)]);
            list.SetGraphicsRootSignature(&pass.root);
            list.SetPipelineState(&pipeline);
            list.SetGraphicsRoot32BitConstants(0, words.len() as u32, words.as_ptr().cast(), 0);
            list.SetGraphicsRootShaderResourceView(1, picture.GetGPUVirtualAddress());
            list.OMSetRenderTargets(1, Some(&rtv), false, None);
            list.RSSetViewports(&[D3D12_VIEWPORT {
                TopLeftX: 0.0,
                TopLeftY: 0.0,
                Width: width as f32,
                Height: height as f32,
                MinDepth: 0.0,
                MaxDepth: 1.0,
            }]);
            list.RSSetScissorRects(&[rect]);
            list.IASetPrimitiveTopology(windows::Win32::Graphics::Direct3D::D3D_PRIMITIVE_TOPOLOGY(4));
            list.DrawInstanced(3, 1, 0, 0);
            list.ResourceBarrier(&[transition(back, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_DEST)]);
        }
        true
    }
}

/// The copy of the drawn panel into the back buffer (D3D12).
mod copy {
    use std::sync::Mutex;

    use windows::Win32::Graphics::Direct3D12::*;
    use windows::Win32::Graphics::Dxgi::Common::*;

    use super::{
        Look, PLACES, Panel, Picture, Place, SLOTS, Texel, changed_painter, changed_panel, encode_with_white, perf, raster, scale,
        size,
    };

    /// A place's drawn panel: an upload buffer laid out as a texture of the
    /// back buffer's format, for one output, and the number of the panel in
    /// it. A changed panel is drawn into a new buffer; the one before lives
    /// on with the lists that copy from it.
    struct Drawn {
        output: Output,
        panel: Option<Prepared>,
        number: u64,
        /// The panel of `number`, kept to fit it again when the room
        /// around it changes (the advisor's, [`Place::Alert`]).
        source: Panel,
        /// The room `look` was fitted to; [`Room::default`] but for the
        /// advisor's.
        room: Room,
        /// The look `panel` is drawn at; `None` when `source` fits nowhere.
        /// Kept, so a panel that fits nowhere costs nothing at each present
        /// until it, the output or its room changes.
        look: Option<Look>,
    }

    /// What the advisor's panel keeps clear of, in the output's pixels,
    /// from the panels recorded before it in the same present: the F9
    /// panel's right and bottom edges, and the bottom of the top's panel
    /// (0 for a panel not drawn). LinkoArts: the F9 panel's left and top
    /// edges too, since the settings can put it in another corner
    /// ([`super::panels`]); 0 where it is in the top left one.
    #[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
    struct Room {
        reserve_alert: bool,
        corner_left: u32,
        corner_top: u32,
        corner_right: u32,
        corner_bottom: u32,
        top_bottom: u32,
    }

    /// Both drawing paths key their uploads by the same snapshot. A size or
    /// HDR paper white change also prevents publishing a stale F9 upload.
    #[derive(Clone, Copy, Debug, PartialEq, Eq)]
    pub(super) struct Output {
        width: u32,
        height: u32,
        format: DXGI_FORMAT,
        panel_percent: Option<u32>,
        pq_white: Option<u32>,
    }

    impl Output {
        /// An existing HDR upload can stay visible while F9 redraws at a new
        /// brightness. A resize, scale change or SDR transition must discard it.
        pub(super) fn only_white_changed(self, next: Self) -> bool {
            self.pq_white.is_some() && next.pq_white.is_some()
                && self != next && Self { pq_white: next.pq_white, ..self } == next
        }

        fn new(place: Place, width: u32, height: u32, format: DXGI_FORMAT, hdr_white: Option<f32>) -> Self {
            let panel_percent = (place == Place::Corner).then(super::panel_scale);
            let pq_white = if format == DXGI_FORMAT_R10G10B10A2_UNORM { hdr_white.map(f32::to_bits) } else { None };
            Self { width, height, format, panel_percent, pq_white }
        }
    }

    #[derive(Clone)]
    pub(super) struct Prepared {
        buffer: ID3D12Resource,
        footprint: D3D12_PLACED_SUBRESOURCE_FOOTPRINT,
        inset: u32,
    }

    /// Between the corner's panel and the output's edges, before scaling.
    const CORNER_INSET: u32 = 16;

    /// Account for monitor DPI and stretching the back buffer into the
    /// window. Keep the original eighths at 100%. Sixteenths give exact
    /// 75% and 125% steps at 96 DPI.
    fn scale_for(dpi: u32, client_height: u32, back_height: u32, percent: u32) -> f32 {
        const AT_96_DPI: f32 = 0.75;
        let stretch = if client_height > 0 { back_height as f32 / client_height as f32 } else { 1.0 };
        let asked = percent as f32 / 100.0;
        let steps = if percent == 100 { 8.0 } else { 16.0 };
        ((dpi as f32 / 96.0 * AT_96_DPI * stretch * asked * steps).round() / steps).clamp(0.5, 4.0)
    }

    static DRAWN: [Mutex<Option<Drawn>>; 8] = [const { Mutex::new(None) }; 8];

    /// A place's painted picture as it was last uploaded, for one output: an
    /// upload buffer of its RGBA rows, blended over the back buffer at each
    /// present, or (where no blend pass can be made) of the back buffer's
    /// own texels, copied as a panel is. A picture painted anew goes into a
    /// new buffer; the one before lives on with the lists that read it.
    struct Painted {
        /// The output's size and format; with a picture copied, the paper
        /// white its texels were made for too.
        made_for: (u32, u32, DXGI_FORMAT, Option<u32>),
        /// The number of the painter whose picture `buffer` holds (0: none).
        number: u64,
        buffer: Option<(ID3D12Resource, D3D12_PLACED_SUBRESOURCE_FOOTPRINT)>,
        /// The buffer holds RGBA blended over the frame, not texels copied.
        blend: bool,
    }

    static PAINTED: [Mutex<Option<Painted>>; 8] = [const { Mutex::new(None) }; 8];

    fn texel(format: DXGI_FORMAT) -> Option<Texel> {
        Some(match format {
            DXGI_FORMAT_R8G8B8A8_UNORM => Texel::Rgba8,
            DXGI_FORMAT_B8G8R8A8_UNORM => Texel::Bgra8,
            DXGI_FORMAT_R10G10B10A2_UNORM => Texel::Rgb10a2,
            DXGI_FORMAT_R16G16B16A16_FLOAT => Texel::Rgba16f,
            _ => return None,
        })
    }

    fn corner_look(panel: &Panel, output: Output) -> Option<Look> {
        let (dpi, client_height) = crate::host::shown_dpi().unwrap_or((96, output.height));
        fit_corner(panel, output, dpi, client_height)
    }

    fn fit_corner(panel: &Panel, output: Output, dpi: u32, client_height: u32) -> Option<Look> {
        let Output { width, height, panel_percent, .. } = output;
        let at = |percent| scale_for(dpi, client_height, height, percent);
        let mut look = Look::corner(at(panel_percent.unwrap_or(100)));
        let (w, h) = size(panel, &look);
        let fits = |look: Look| {
            look.px(w + 2 * CORNER_INSET) <= width && look.px(h + 2 * CORNER_INSET) <= height
        };
        if fits(look) {
            return Some(look);
        }

        // Only F9 can shrink. Try smaller presets first, then take smaller
        // steps for tall panels on small outputs at high desktop DPI.
        let requested = panel_percent?;
        for percent in [150, 125, 100, 75] {
            if percent < requested {
                look = Look::corner(at(percent));
                if fits(look) {
                    return Some(look);
                }
            }
        }
        while look.scale > 0.5 {
            look.scale -= 1.0 / 16.0;
            if fits(look) {
                return Some(look);
            }
        }
        None
    }

    /// Where the advisor's panel goes, in the order tried.
    #[derive(Clone, Copy, Debug, PartialEq, Eq)]
    enum Spot {
        /// In the middle under the top's panel, moved right of the F9 panel
        /// it would cover.
        Beside,
        /// Below the F9 panel.
        Under,
    }

    const SPOTS: [Spot; 2] = [Spot::Beside, Spot::Under];

    /// If even the smallest three-line alert cannot fit beside F9, borrow
    /// just enough of F9's top inset to fit it underneath. Keep F9's text
    /// size and upload unchanged, including on the off-present worker path.
    fn corner_y(width: u32, height: u32, w: u32, h: u32, inset: u32, reserve_alert: bool) -> u32 {
        if !reserve_alert {
            return inset;
        }
        let small = Look::corner(0.5);
        let pad = small.px(CORNER_INSET);
        let alert_w = small.px(2 * small.margin + u32::from(super::advisor::ALERT_COLUMNS) * super::CELL_W);
        if inset + w + alert_w + 2 * pad <= width {
            return inset;
        }
        let alert_h = small.px(2 * small.margin + 3 * small.row);
        inset.min(height.saturating_sub(h + alert_h + pad))
    }

    /// The advisor's look: the top's own size (100% of the desktop's text
    /// scale), else smaller down to the glyph floor, at the first of
    /// [`SPOTS`] it fits at some size. `None` if it fits nowhere.
    fn fit_alert(panel: &Panel, output: Output, room: Room, dpi: u32, client_height: u32) -> Option<Look> {
        let start = Look::corner(scale_for(dpi, client_height, output.height, 100));
        let (w, h) = size(panel, &start);
        for spot in SPOTS {
            let mut look = start;
            loop {
                let (pw, ph, pad) = (look.px(w), look.px(h), look.px(CORNER_INSET));
                if place_alert(output.width, output.height, room, spot, pw, ph, pad).is_some() {
                    return Some(look);
                }
                if look.scale <= 0.5 {
                    break;
                }
                look.scale = (look.scale - 1.0 / 16.0).max(0.5);
            }
        }
        None
    }

    /// Where the advisor's panel of `w` x `h` pixels goes in a `width` x
    /// `height` output at `spot`, `pad` from its edges; `None` if it does
    /// not fit there.
    ///
    /// LinkoArts: the F9 panel is where the settings put it. One that begins
    /// below the advisor's panel (in a bottom corner, or under the game's
    /// status bars) is not in its way; one in the right half of the output
    /// has the advisor's panel to its left.
    fn place_alert(width: u32, height: u32, room: Room, spot: Spot, w: u32, h: u32, pad: u32) -> Option<(u32, u32)> {
        let mut y = if room.top_bottom > 0 { room.top_bottom + pad / 2 } else { pad };
        let mut left = pad;
        let mut right = width.checked_sub(pad)?;
        if room.corner_bottom > y && room.corner_top < y + h + pad / 2 {
            match spot {
                Spot::Beside if room.corner_left + room.corner_right <= width => left = room.corner_right + pad,
                Spot::Beside => right = room.corner_left.checked_sub(pad)?,
                Spot::Under => y = room.corner_bottom + pad / 2,
            }
        }
        if left + w > right || y + h + pad / 2 > height {
            return None;
        }
        Some((((width - w) / 2).clamp(left, right - w), y))
    }

    /// The first of [`SPOTS`] where the advisor's panel fits, and its place.
    fn alert_at(width: u32, height: u32, room: Room, w: u32, h: u32, pad: u32) -> Option<(Spot, u32, u32)> {
        SPOTS.into_iter().find_map(|spot| place_alert(width, height, room, spot, w, h, pad).map(|(x, y)| (spot, x, y)))
    }

    fn prepare(
        host: &crate::host::Host,
        picture: &Picture,
        output: Output,
        texel: Texel,
        inset: u32,
    ) -> Option<Prepared> {
        let pitch = (u64::from(picture.width) * texel.bytes() as u64)
            .next_multiple_of(u64::from(D3D12_TEXTURE_DATA_PITCH_ALIGNMENT));
        let (buffer, data) = host.upload_buffer(crate::hostmem::Pool::Upload, pitch * u64::from(picture.height))?;
        let footprint = D3D12_PLACED_SUBRESOURCE_FOOTPRINT {
            Offset: 0,
            Footprint: D3D12_SUBRESOURCE_FOOTPRINT {
                Format: output.format,
                Width: picture.width,
                Height: picture.height,
                Depth: 1,
                RowPitch: pitch as u32,
            },
        };
        // SAFETY: the new mapped buffer holds pitch bytes for each row.
        unsafe { encode_with_white(picture, texel, data, pitch as usize, output.pq_white) };
        Some(Prepared { buffer, footprint, inset })
    }

    pub(super) fn prepare_corner(panel: &Panel, output: Output) -> Option<Prepared> {
        let host = crate::host::host()?;
        let format = output.format;
        let look = corner_look(panel, output)?;
        let picture = raster(panel, look);
        prepare(host, &picture, output, texel(format)?, look.px(CORNER_INSET))
    }

    /// Records into `list` the copies of the panels shown into `back` (in
    /// the copy-destination state, `width` x `height` of `format`), drawing
    /// a panel first if it changed. Returns the buffers copied from, which
    /// the caller keeps until the list has run; `None` if nothing was
    /// recorded.
    pub(crate) fn record(
        host: &crate::host::Host,
        list: &ID3D12GraphicsCommandList,
        back: &ID3D12Resource,
        format: DXGI_FORMAT,
        width: u32,
        height: u32,
    ) -> Option<Vec<ID3D12Resource>> {
        let texel = texel(format)?;
        let shown = |place: Place| SLOTS[place as usize].shown.load(std::sync::atomic::Ordering::Acquire);
        // The settings menu has the advisor's `Limiter:` row itself: no
        // alert or bar over the game while it shows.
        let menu = shown(Place::Middle);
        let mut room = Room { reserve_alert: !menu && shown(Place::Alert), ..Room::default() };
        let mut buffers = Vec::new();
        // All visible panels share one snapshot, even during a live adjustment.
        let hdr_white = crate::hdr::hdr_active().then(crate::hdr::paper_white);
        // In `PLACES`' order: the advisor's panel after those it avoids.
        for place in PLACES {
            let visible = match place {
                Place::Middle => menu,
                Place::Alert => room.reserve_alert,
                _ => shown(place),
            };
            if !visible {
                continue;
            }
            let output = Output::new(place, width, height, format, hdr_white);
            let Some((buffer, [x, y, w, h])) = record_one(host, list, back, output, texel, place, room) else {
                continue;
            };
            match place {
                Place::Corner => {
                    (room.corner_left, room.corner_top) = (x, y);
                    (room.corner_right, room.corner_bottom) = (x + w, y + h);
                }
                Place::Top => room.top_bottom = y + h,
                Place::Middle | Place::Alert | Place::BottomLeft | Place::TopRight | Place::Left | Place::TopMiddle => {}
            }
            buffers.push(buffer);
        }
        (!buffers.is_empty()).then_some(buffers)
    }

    /// [`record`] for the panel at `place`.
    fn record_one(
        host: &crate::host::Host,
        list: &ID3D12GraphicsCommandList,
        back: &ID3D12Resource,
        output: Output,
        texel: Texel,
        place: Place,
        room: Room,
    ) -> Option<(ID3D12Resource, [u32; 4])> {
        let Output { width, height, .. } = output;
        if SLOTS[place as usize].painted.load(std::sync::atomic::Ordering::Acquire) {
            return record_painted(host, list, back, output, texel, place);
        }
        if place == Place::Corner && perf::off_present() {
            let ready = perf::drawn(output)?;
            return record_prepared(list, back, width, height, place, room, &ready);
        }
        let mut drawn = DRAWN[place as usize].lock().unwrap_or_else(|e| e.into_inner());
        let d = fit_panel(&mut drawn, place, output, room, |number| changed_panel(place, number))?;
        if d.panel.is_none() {
            // A panel that fits nowhere returns here until it, the output
            // or its room changes. A failed upload is tried again at the
            // next present.
            let look = d.look?;
            let picture = raster(&d.source, look);
            let inset = if place == Place::Middle { 0 } else { look.px(CORNER_INSET) };
            d.panel = Some(prepare(host, &picture, output, texel, inset)?);
        }
        record_prepared(list, back, width, height, place, room, d.panel.as_ref()?)
    }

    /// Cache the generation even when it cannot fit. Changing output or
    /// available space refits the retained source without cloning it again.
    fn fit_panel(
        drawn: &mut Option<Drawn>,
        place: Place,
        output: Output,
        room: Room,
        changed: impl FnOnce(u64) -> Option<(u64, Panel)>,
    ) -> Option<&mut Drawn> {
        let room = if place == Place::Alert { room } else { Room::default() };
        let number = drawn.as_ref().map_or(0, |d| d.number);
        if let Some((number, source)) = changed(number) {
            // Even an unrenderable replacement invalidates the old upload.
            *drawn = Some(Drawn { output, panel: None, number, source, room, look: None });
        } else if drawn.as_ref().is_some_and(|d| d.output == output && d.room == room) {
            return drawn.as_mut();
        }
        let d = drawn.as_mut()?;
        let look = match place {
            Place::Middle => {
                let s = scale(&d.source, output.width, output.height);
                (s > 0).then(|| Look::menu(s))
            }
            Place::Corner | Place::Top | Place::BottomLeft | Place::TopRight | Place::Left | Place::TopMiddle => {
                corner_look(&d.source, output)
            }
            Place::Alert => {
                let (dpi, client_height) = crate::host::shown_dpi().unwrap_or((96, output.height));
                fit_alert(&d.source, output, room, dpi, client_height)
            }
        };
        // Moving an unchanged picture does not require another upload.
        if d.output != output || d.look != look {
            d.panel = None;
        }
        d.output = output;
        d.room = room;
        d.look = look;
        Some(d)
    }

    /// Records the copy of `panel` at `place`; the buffer copied from, and
    /// where it went: x, y, width and height.
    fn record_prepared(
        list: &ID3D12GraphicsCommandList,
        back: &ID3D12Resource,
        width: u32,
        height: u32,
        place: Place,
        room: Room,
        panel: &Prepared,
    ) -> Option<(ID3D12Resource, [u32; 4])> {
        let Prepared { buffer, footprint, inset } = panel;
        let inset = *inset;
        let f = footprint.Footprint;
        if f.Width + inset > width || f.Height + inset > height {
            return None;
        }
        let (x, y) = match place {
            Place::Middle => ((width - f.Width) / 2, (height - f.Height) / 2),
            // LinkoArts: in the corner the settings choose, as its painted
            // small size is (`painted_at`); in the top left one, moved up
            // for the advisor's panel as before.
            Place::Corner => match super::panels::place((f.Width, f.Height), (width, height), inset) {
                (x, y) if (x, y) == (inset, inset) => {
                    (x, corner_y(width, height, f.Width, f.Height, inset, room.reserve_alert))
                }
                at => at,
            },
            Place::Top => ((width - f.Width) / 2, inset),
            Place::Alert => alert_at(width, height, room, f.Width, f.Height, inset).map(|(_, x, y)| (x, y))?,
            // (No panel of text is shown at LinkoArts' places yet; where one
            // would go, as in LinkoArts' build.)
            Place::BottomLeft => (inset, height - f.Height - inset),
            Place::TopRight => (width - f.Width - inset, inset),
            Place::Left => (inset, (340 * height / 1080).min(height - f.Height)),
            Place::TopMiddle => ((width - f.Width) / 2, (40 * height / 1080).min(height - f.Height)),
        };
        // SAFETY: an open list; the back buffer is a copy destination and
        // holds the footprint at (x, y); the caller keeps the buffer until
        // the list has run.
        unsafe { copy_region(list, back, buffer, footprint, x, y) };
        Some((buffer.clone(), [x, y, f.Width, f.Height]))
    }

    /// Records the copy of `buffer`'s `footprint` into `back` at (x, y).
    ///
    /// # Safety
    /// `list` is open, `back` is in the copy-destination state and holds
    /// the footprint at (x, y), and `buffer` lives until the list has run.
    unsafe fn copy_region(
        list: &ID3D12GraphicsCommandList,
        back: &ID3D12Resource,
        buffer: &ID3D12Resource,
        footprint: &D3D12_PLACED_SUBRESOURCE_FOOTPRINT,
        x: u32,
        y: u32,
    ) {
        let from = D3D12_TEXTURE_COPY_LOCATION {
            // SAFETY: a borrowed pointer the location never releases.
            pResource: unsafe { std::mem::transmute_copy(buffer) },
            Type: D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT,
            Anonymous: D3D12_TEXTURE_COPY_LOCATION_0 { PlacedFootprint: *footprint },
        };
        let to = D3D12_TEXTURE_COPY_LOCATION {
            // SAFETY: as above.
            pResource: unsafe { std::mem::transmute_copy(back) },
            Type: D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX,
            Anonymous: D3D12_TEXTURE_COPY_LOCATION_0 { SubresourceIndex: 0 },
        };
        // SAFETY: the caller's.
        unsafe { list.CopyTextureRegion(&to, x, y, 0, &from, None) };
    }

    /// Where the painted picture of `w` x `h` pixels at `place` goes in a
    /// `width` x `height` output it is no larger than: the menu's in the
    /// middle, the corner's where the panels' corner is set, the others in
    /// from the edges by lengths of a 1080-row (the hint: a 941-row)
    /// reference, kept inside the output.
    pub(super) fn painted_at(place: Place, (w, h): (u32, u32), (width, height): (u32, u32)) -> (u32, u32) {
        match place {
            Place::Corner => super::panels::place((w, h), (width, height), (14 * height).div_ceil(941)),
            Place::BottomLeft => {
                let margin = (14 * height).div_ceil(941);
                (margin.min(width - w), (height - h).saturating_sub(margin))
            }
            Place::TopRight => {
                let margin = 40 * height / 1080;
                ((width - w).saturating_sub(margin), margin.min(height - h))
            }
            Place::Left => ((40 * height / 1080).min(width - w), (340 * height / 1080).min(height - h)),
            Place::TopMiddle => ((width - w) / 2, (40 * height / 1080).min(height - h)),
            Place::Middle | Place::Top | Place::Alert => ((width - w) / 2, (height - h) / 2),
        }
    }

    /// A painter's picture as the overlay takes it: none if it is empty or
    /// its pixels are not `width * height`.
    pub(super) fn painted(painter: &super::Painter, width: u32, height: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
        let (w, h, pixels) = painter(width, height)?;
        (w > 0 && h > 0 && pixels.len() as u64 == u64::from(w) * u64::from(h)).then_some((w, h, pixels))
    }

    /// [`record`] for the painted picture at `place`: painted and uploaded
    /// first if its painter or the output changed, then blended over
    /// `back` by its alpha. A painter that gives no picture leaves the one
    /// before showing and is asked again at the next present.
    fn record_painted(
        host: &crate::host::Host,
        list: &ID3D12GraphicsCommandList,
        back: &ID3D12Resource,
        output: Output,
        texel: Texel,
        place: Place,
    ) -> Option<(ID3D12Resource, [u32; 4])> {
        let Output { width, height, format, pq_white, .. } = output;
        let can_blend = super::blend::ready(host, format);
        let made_for = (width, height, format, if can_blend { None } else { pq_white });
        let mut held = PAINTED[place as usize].lock().unwrap_or_else(|e| e.into_inner());
        if held.as_ref().is_some_and(|p| p.made_for != made_for) {
            *held = None;
        }
        let p = held.get_or_insert_with(|| Painted { made_for, number: 0, buffer: None, blend: false });
        if let Some((number, painter)) = changed_painter(place, p.number)
            && let Some((w, h, pixels)) = painted(&painter, width, height)
        {
            let (buffer, footprint) = if can_blend {
                // The picture's own RGBA, read by the blend pass: rows
                // without padding.
                let pitch = u64::from(w) * 4;
                let (buffer, data) = host.upload_buffer(crate::hostmem::Pool::Upload, pitch * u64::from(h))?;
                // SAFETY: the new mapped buffer holds four bytes for each pixel.
                unsafe { std::ptr::copy_nonoverlapping(pixels.as_ptr().cast::<u8>(), data, pixels.len() * 4) };
                let footprint = D3D12_PLACED_SUBRESOURCE_FOOTPRINT {
                    Offset: 0,
                    Footprint: D3D12_SUBRESOURCE_FOOTPRINT {
                        Format: DXGI_FORMAT_R8G8B8A8_UNORM,
                        Width: w,
                        Height: h,
                        Depth: 1,
                        RowPitch: pitch as u32,
                    },
                };
                (buffer, footprint)
            } else {
                // No blend pass: the picture solid, copied as a panel is.
                let pixels = pixels.iter().map(|&[r, g, b, _]| [r, g, b]).collect();
                let Prepared { buffer, footprint, .. } =
                    prepare(host, &Picture { width: w, height: h, pixels }, output, texel, 0)?;
                (buffer, footprint)
            };
            p.buffer = Some((buffer, footprint));
            p.number = number;
            p.blend = can_blend;
        }
        let (buffer, footprint) = p.buffer.as_ref()?;
        let f = footprint.Footprint;
        if f.Width > width || f.Height > height {
            return None;
        }
        let (x, y) = painted_at(place, (f.Width, f.Height), (width, height));
        if p.blend {
            let drawn = super::blend::draw(
                host,
                list,
                back,
                format,
                (width, height),
                pq_white,
                buffer,
                f.RowPitch,
                (x, y),
                (f.Width, f.Height),
            );
            if !drawn {
                return None;
            }
        } else {
            // SAFETY: an open list; the back buffer is a copy destination
            // and holds the footprint at (x, y), inside it; the caller
            // keeps the buffer until the list has run.
            unsafe { copy_region(list, back, buffer, footprint, x, y) };
        }
        Some((buffer.clone(), [x, y, f.Width, f.Height]))
    }

    #[cfg(test)]
    mod panel_scale_tests {
        use super::super::{Band, Row, Span, Tone, ask_panel_scale, panel_scale};
        use super::*;

        #[test]
        fn panel_scale_preserves_default_rounding_and_accounts_for_desktop_scale() {
            for (percent, expected) in [(75, 0.5625), (100, 0.75), (125, 0.9375), (150, 1.125), (200, 1.5)] {
                assert_eq!(scale_for(96, 1080, 1080, percent), expected);
            }
            assert_eq!(scale_for(120, 1080, 1080, 100), 1.0);
            assert_eq!(scale_for(144, 2160, 2160, 200), 2.25);
            assert_eq!(scale_for(144, 2160, 1080, 200), 1.125);
            assert_eq!(scale_for(96, 2160, 720, 75), 0.5);
            assert_eq!(scale_for(96, 0, 720, 100), 0.75);
        }

        #[test]
        fn only_f9_uploads_are_invalidated_by_a_panel_scale_change() {
            let output = |place| Output::new(place, 1920, 1080, DXGI_FORMAT_R8G8B8A8_UNORM, None);
            let original = PLACES.map(output);
            assert_eq!(panel_scale(), 100);
            for (asked, kept) in [(50, 75), (75, 75), (125, 125), (200, 200), (900, 200), (100, 100)] {
                ask_panel_scale(asked);
                // (Every place but the corner's: LinkoArts' with the menu's,
                // the banner's and the alert's.)
                for (place, before) in PLACES.into_iter().zip(original) {
                    let now = output(place);
                    if place == Place::Corner {
                        assert_eq!(now.panel_percent, Some(kept));
                        assert_eq!(now == before, kept == 100);
                    } else {
                        assert_eq!(now, before, "{place:?}");
                    }
                }
            }
        }

        #[test]
        fn sdr_ten_bit_overlay_uses_display_values_without_a_pq_snapshot() {
            let picture = Picture { width: 1, height: 1, pixels: vec![[255, 128, 0]] };
            let mut word = 0u32;
            // SAFETY: one writable R10G10B10A2 texel.
            unsafe { encode_with_white(&picture, Texel::Rgb10a2, std::ptr::from_mut(&mut word).cast(), 4, None) };
            assert_eq!(word, 1023 | (513 << 10) | (3 << 30));
        }

        #[test]
        fn paper_white_rekeys_all_hdr10_panels_only() {
            for place in PLACES {
                let output = |format, white| Output::new(place, 1920, 1080, format, white);
                let hdr = |white| output(DXGI_FORMAT_R10G10B10A2_UNORM, white);
                let old = hdr(Some(150.0));
                let new = hdr(Some(203.0));
                assert_ne!(old, new);
                assert_eq!(old.pq_white, Some(150.0f32.to_bits()));
                assert_eq!(new.pq_white, Some(203.0f32.to_bits()));
                assert_eq!(hdr(None).pq_white, None);
                for format in [DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM, DXGI_FORMAT_R16G16B16A16_FLOAT] {
                    assert_eq!(output(format, Some(203.0)).pq_white, None);
                }
            }
        }

        #[test]
        fn delayed_corner_upload_uses_the_captured_white() {
            let picture = Picture { width: 1, height: 1, pixels: vec![[255; 3]] };
            let snapshot = |white| Output::new(Place::Corner, 1920, 1080, DXGI_FORMAT_R10G10B10A2_UNORM, white);
            let old = snapshot(Some(150.0));
            // The panel-scale test can change the global scale concurrently.
            let new = Output { panel_percent: old.panel_percent, ..snapshot(Some(203.0)) };
            assert!(old.only_white_changed(new));
            assert!(!old.only_white_changed(snapshot(None)));
            assert!(!old.only_white_changed(Output { width: 1280, ..new }));
            assert!(!old.only_white_changed(Output { panel_percent: None, ..new }));
            let pixel = |output: Output| {
                let mut word = 0u32;
                // SAFETY: the single pixel occupies the entire four-byte destination.
                unsafe { encode_with_white(&picture, Texel::Rgb10a2, std::ptr::from_mut(&mut word).cast(), 4, output.pq_white) };
                word
            };
            assert_eq!(pixel(new), crate::hdr::pq_word([255; 3], 203.0));
            assert_eq!(pixel(old), crate::hdr::pq_word([255; 3], 150.0));
            assert_eq!(pixel(snapshot(None)), u32::MAX);
        }

        #[test]
        fn large_panels_fit_both_axes_down_to_the_glyph_floor() {
            let row = Row { spans: vec![Span { column: 0, text: "x".repeat(30), tone: Tone::Text }], band: Band::Plain };
            let panel = Panel { columns: 30, rows: vec![row; 40] };
            let fit = |width, height, dpi, panel_percent| {
                let output = Output { width, height, format: DXGI_FORMAT_R8G8B8A8_UNORM, panel_percent, pq_white: None };
                fit_corner(&panel, output, dpi, height)
            };
            for scale in [0.5, 0.5625, 0.75, 0.9375, 1.125, 1.5] {
                let look = Look::corner(scale);
                let (w, h) = size(&panel, &look);
                let width = look.px(w + 2 * CORNER_INSET);
                let height = look.px(h + 2 * CORNER_INSET);
                assert_eq!(fit(width, 2160, 96, Some(200)), Some(look));
                assert_eq!(fit(3840, height, 96, Some(200)), Some(look));
            }
            // Even 75% at 200% desktop DPI would exceed a 720p output.
            for percent in [75, 100, 200] {
                let look = fit(1280, 720, 192, Some(percent)).unwrap();
                let picture = raster(&panel, look);
                assert_eq!(look.scale, 0.75);
                assert!(picture.width + 2 * look.px(CORNER_INSET) <= 1280);
                assert!(picture.height + 2 * look.px(CORNER_INSET) <= 720);
            }
            assert!(fit(1280, 720, 192, None).is_none());
            assert!(fit(640, 360, 96, Some(200)).is_none());
        }

        /// Where the advisor's panel goes beside the F9 panel (at `f9`'s
        /// size, `None` hidden) and the top's (`top`): its look and its
        /// place, and the rectangles of F9 and of the top.
        struct Laid {
            look: Look,
            spot: Spot,
            rect: [u32; 4],
            f9: Option<[u32; 4]>,
            top: Option<[u32; 4]>,
        }

        fn lay_out_alert(
            alert: &Panel,
            (width, height, dpi): (u32, u32, u32),
            f9: Option<(&Panel, u32)>,
            top: Option<&Panel>,
        ) -> Laid {
            let format = DXGI_FORMAT_R8G8B8A8_UNORM;
            let mut room = Room::default();
            let f9 = f9.map(|(panel, percent)| {
                let output = Output { width, height, format, panel_percent: Some(percent), pq_white: None };
                let look = fit_corner(panel, output, dpi, height).expect("F9 fits");
                let (w, h) = size(panel, &look);
                let inset = look.px(CORNER_INSET);
                let y = corner_y(width, height, look.px(w), look.px(h), inset, true);
                let rect = [inset, y, look.px(w), look.px(h)];
                (room.corner_right, room.corner_bottom) = (rect[0] + rect[2], rect[1] + rect[3]);
                rect
            });
            let top = top.map(|panel| {
                let output = Output { width, height, format, panel_percent: None, pq_white: None };
                let look = fit_corner(panel, output, dpi, height).expect("the top fits");
                let (w, h) = size(panel, &look);
                let rect = [(width - look.px(w)) / 2, look.px(CORNER_INSET), look.px(w), look.px(h)];
                room.top_bottom = rect[1] + rect[3];
                rect
            });
            let output = Output { width, height, format, panel_percent: None, pq_white: None };
            let look = fit_alert(alert, output, room, dpi, height)
                .unwrap_or_else(|| panic!("the alert fits {width}x{height} {dpi} DPI {room:?}"));
            let (w, h) = size(alert, &look);
            let (w, h, pad) = (look.px(w), look.px(h), look.px(CORNER_INSET));
            let (spot, x, y) = alert_at(width, height, room, w, h, pad).expect("the fitted look has a place");
            Laid { look, spot, rect: [x, y, w, h], f9, top }
        }

        #[test]
        fn the_advisor_panel_shrinks_to_fit_and_never_covers_f9_or_the_top() {
            use super::super::advisor::{Cause, alert_panel};
            let alert = alert_panel(Cause::Shaders { left: 999_999 });
            let row = Row { spans: vec![Span { column: 0, text: "x".repeat(30), tone: Tone::Text }], band: Band::Plain };
            let simple = Panel { columns: 30, rows: vec![row.clone(); 4] };
            let medium = Panel { columns: 30, rows: vec![row.clone(); 12] };
            let full = Panel { columns: 30, rows: vec![row; 40] };
            let progress = Panel { columns: 40, rows: vec![Row { band: Band::Plain, spans: Vec::new() }; 3] };
            let apart = |a: [u32; 4], b: [u32; 4]| {
                a[0] + a[2] <= b[0] || b[0] + b[2] <= a[0] || a[1] + a[3] <= b[1] || b[1] + b[3] <= a[1]
            };
            for (width, height) in [(1280, 720), (1920, 1080), (2560, 1440), (3840, 2160)] {
                for dpi in [96, 168, 192] {
                    for f9 in [None, Some(&simple), Some(&medium), Some(&full)] {
                        for percent in 100..=200 {
                            for top in [None, Some(&progress)] {
                                let at = (width, height, dpi);
                                let laid = lay_out_alert(&alert, at, f9.map(|p| (p, percent)), top);
                                let Laid { look, spot, rect, .. } = laid;
                                let case = format!("{width}x{height} {dpi} DPI F9 {percent}% {spot:?} {look:?} {rect:?}");
                                assert!(look.scale >= 0.5, "{case}");
                                assert!(rect[0] + rect[2] <= width && rect[1] + rect[3] <= height, "{case}");
                                // The startup progress bar is never covered.
                                assert!(laid.top.is_none_or(|t| apart(rect, t)), "{case} covers the top");
                                assert!(laid.f9.is_none_or(|f| apart(rect, f)), "{case} covers F9");
                            }
                        }
                    }
                }
            }
            // 1080p at 96 DPI alone: the top's own size, in the middle.
            let laid = lay_out_alert(&alert, (1920, 1080, 96), None, None);
            assert_eq!((laid.look.scale, laid.spot), (0.75, Spot::Beside));
            assert_eq!(laid.rect[0], (1920 - laid.rect[2]) / 2);
            // At 720p the middle would cover F9: the same size, moved right.
            let laid = lay_out_alert(&alert, (1280, 720, 96), Some((&full, 100)), None);
            let f9 = laid.f9.unwrap();
            assert_eq!((laid.look.scale, laid.spot), (0.75, Spot::Beside));
            assert!(laid.rect[0] > (1280 - laid.rect[2]) / 2 && laid.rect[0] >= f9[0] + f9[2]);
            // At 200% desktop DPI and a 200% F9 it gets smaller beside it.
            let laid = lay_out_alert(&alert, (1920, 1080, 192), Some((&full, 200)), None);
            assert!(laid.look.scale < scale_for(192, 1080, 1080, 100), "{:?}", laid.look);
            assert_eq!(laid.spot, Spot::Beside);
        }

        #[test]
        fn failed_geometry_keeps_the_generation_until_it_can_fit() {
            use super::super::advisor::{Cause, alert_panel};
            let tiny = Output { width: 320, height: 200, format: DXGI_FORMAT_R8G8B8A8_UNORM, panel_percent: None, pq_white: None };
            let normal = Output { width: 1280, height: 720, ..tiny };
            let mut drawn = None;
            let mut snapshots = 0;
            let mut fit = |generation, output, room| {
                let d = fit_panel(&mut drawn, Place::Alert, output, room, |seen| {
                    (seen != generation).then(|| {
                        snapshots += 1;
                        (generation, alert_panel(Cause::Shaders { left: 20 }))
                    })
                });
                d.unwrap().look
            };
            for _ in 0..100 {
                assert_eq!(fit(1, tiny, Room::default()), None);
            }
            assert!(fit(1, normal, Room::default()).is_some());
            let blocked = Room { corner_right: 1200, corner_bottom: 720, ..Room::default() };
            assert_eq!(fit(1, normal, blocked), None);
            assert!(fit(1, normal, Room::default()).is_some());
            assert!(fit(2, normal, Room::default()).is_some());
            assert_eq!(snapshots, 2);
        }

        #[test]
        fn the_advisor_panel_goes_under_f9_only_when_it_fits_nowhere_beside() {
            let alert = Panel { columns: 84, rows: vec![Row { band: Band::Plain, spans: Vec::new() }; 3] };
            let room = Room { corner_right: 900, corner_bottom: 300, ..Room::default() };
            let output = Output { width: 1280, height: 720, format: DXGI_FORMAT_R8G8B8A8_UNORM, panel_percent: None, pq_white: None };
            let look = fit_alert(&alert, output, room, 96, 720).unwrap();
            // Under F9 it keeps the top's own size.
            assert_eq!(look.scale, 0.75);
            let (w, h) = size(&alert, &look);
            let (w, h, pad) = (look.px(w), look.px(h), look.px(CORNER_INSET));
            assert_eq!(place_alert(1280, 720, room, Spot::Beside, w, h, pad), None);
            let (spot, _, y) = alert_at(1280, 720, room, w, h, pad).unwrap();
            assert_eq!(spot, Spot::Under);
            assert!(y >= room.corner_bottom);
            // When neither direction fits, never paint over another panel.
            let room = Room { corner_bottom: 700, ..room };
            assert_eq!(fit_alert(&alert, output, room, 96, 720), None);
            // The same F9 upload leaves enough space by moving up 17 px.
            assert_eq!(corner_y(1280, 720, 864, 648, 36, false), 36);
            assert_eq!(corner_y(1280, 720, 864, 648, 36, true), 19);
            // Too small an output fits it nowhere.
            let tiny = Output { width: 320, height: 200, ..output };
            assert_eq!(fit_alert(&alert, tiny, Room::default(), 96, 200), None);
        }
    }
}

#[cfg(test)]
mod theme_tests {
    use super::*;

    /// LinkoArts' own look has the colours its build's panels had: those the palette holds,
    /// and those a theme derives from others.
    #[test]
    fn linkoarts_own_look_has_its_builds_colours() {
        let p = OverlayPalette::LINKOARTS;
        // The ground, the title's band, the rules and a meter's track, the menu's border.
        assert_eq!((p.bg, p.bg_elevated, p.border, p.surface, p.border_strong), ([16, 18, 24], [26, 32, 46], [46, 54, 70], [46, 54, 70], [58, 74, 102]));
        // Heading, text, dim, value, fixed, now, later.
        assert_eq!(
            [p.fg, p.text(), p.fg_muted, p.accent, p.warn, p.ok, p.later()],
            [[238, 241, 246], [214, 220, 230], [128, 138, 152], [146, 210, 255], [228, 182, 100], [132, 204, 148], [212, 170, 112]]
        );
        assert_eq!(p.selected_band(), [36, 54, 86]);
        // The free space of the heaps, the smaller pools together, the memory no pool names.
        assert_eq!([p.free(), p.fg_subtle, p.surface_hover], [[112, 132, 162], [136, 140, 150], [84, 92, 110]]);
        // A theme keeps what it derives.
        let e = OverlayPalette::EMBER;
        assert_eq!((e.later(), e.free()), (e.warn, e.border_strong));
        assert_eq!(e.text(), blend(e.fg, e.fg_muted, 0.12));
    }

    /// In its own look a corner's panel has no line around it and no stripe along its top:
    /// its first row of pixels is the ground's. (The look is the process's: the test goes by
    /// what it is.)
    #[test]
    fn a_corners_panel_has_a_line_and_a_stripe_only_in_a_theme() {
        let look = Look::corner(0.75);
        assert_eq!(look.border, !own_look());
        let panel = Panel { columns: 10, rows: vec![Row { band: Band::Plain, spans: vec![] }] };
        let picture = raster(&panel, look);
        let p = palette();
        let first = picture.pixels[(picture.width / 2) as usize];
        let second = picture.pixels[(picture.width + picture.width / 2) as usize];
        if own_look() {
            assert_eq!((first, second), (p.bg, p.bg));
        } else {
            assert_eq!((first, second), (p.border_strong, p.accent));
        }
    }

    #[test]
    fn small_f9_glyphs_keep_the_last_partial_column() {
        let look = Look::corner(0.5625); // 75% at 96 DPI.
        let mut panel = Panel { columns: 5, rows: vec![Row { band: Band::Plain, spans: vec![] }] };
        let blank = raster(&panel, look);
        panel.rows[0].spans.push(Span { column: 2, text: "H".into(), tone: Tone::Text });
        let image = raster(&panel, look);
        let x = look.px(look.margin + 2 * CELL_W + 1) + 5;
        assert!((0..image.height).any(|y| {
            let i = (y * image.width + x) as usize;
            image.pixels[i] != blank.pixels[i]
        }));
    }

    #[test]
    fn slider_hit_testing_follows_the_rendered_grid() {
        let panel = Panel {
            columns: 76,
            rows: vec![
                Row { band: Band::Title, spans: vec![] },
                Row { band: Band::Rule, spans: vec![] },
                Row {
                    band: Band::Slider { selected: true, start: 34, end: 57, mark: u16::MAX },
                    spans: vec![],
                },
            ],
        };
        for (width, height) in [(1280, 720), (1920, 1080), (3840, 2160), (3440, 1440)] {
            let output = (width, height);
            let s = scale(&panel, width, height);
            let image = raster(&panel, Look::menu(s));
            let x = (MARGIN + 57 * CELL_W) * s;
            let y = (1 + TITLE_H + RULE_H + ROW_H / 2) * s;
            assert_eq!(image.pixels[(y * image.width + x) as usize], palette().fg);
            let u = ((width - image.width) / 2 + x) as f32 / width as f32;
            let v = ((height - image.height) / 2 + y) as f32 / height as f32;
            let column = slider_column(&panel, output, [u, v], false).unwrap();
            assert!((column - 57.0).abs() < 0.001);
            assert_eq!(slider_column(&panel, output, [u, 0.0], false), None);
            assert_eq!(slider_column(&panel, output, [u, 0.0], true), Some(column));
        }
        assert_eq!(slider_column(&panel, (800, 600), [0.5; 2], true), None);
    }

    #[test]
    fn overlay_palette_parses_presets_and_token_overrides() {
        assert_eq!(OverlayPalette::parse("ember"), OverlayPalette::EMBER);
        assert_eq!(OverlayPalette::parse("paper"), OverlayPalette::PAPER);
        assert_eq!(OverlayPalette::parse("ink"), OverlayPalette::INK);
        assert_eq!(OverlayPalette::parse("unknown"), OverlayPalette::EMBER);
        // LinkoArts' own look is asked for by name too; changed, it is a theme like the others.
        assert_eq!(OverlayPalette::parse("linkoarts"), OverlayPalette::LINKOARTS);
        assert!(OverlayPalette::parse("linkoarts").own());
        assert!(!OverlayPalette::parse("linkoarts;accent=#ff5500").own());
        assert!(!OverlayPalette::EMBER.own());

        let custom = OverlayPalette::parse("obsidian;accent=#ff5500;bg=#101010;ok=#00ff88");
        assert_eq!(custom.bg, [0x10, 0x10, 0x10]);
        assert_eq!(custom.accent, [0xff, 0x55, 0x00]);
        assert_eq!(custom.ok, [0x00, 0xff, 0x88]);
        assert_eq!(custom.fg, OverlayPalette::OBSIDIAN.fg);
    }
}

/// LinkoArts: what its build's overlay has that the layer's had not (a
/// panel fitted to translated text, text that is not ASCII, and painted
/// pictures in places of their own). The tests of `Panel::fit` are its
/// build's own.
#[cfg(test)]
mod linkoarts_tests {
    use std::sync::Arc;
    use std::sync::atomic::Ordering;

    use windows::Win32::Graphics::Dxgi::Common::*;

    use super::copy::{painted, painted_at};
    use super::*;

    fn row(spans: &[(u16, &str)]) -> Row {
        Row {
            band: Band::Plain,
            spans: spans.iter().map(|&(column, text)| Span { column, text: text.into(), tone: Tone::Text }).collect(),
        }
    }

    fn columns(row: &Row) -> Vec<u16> {
        row.spans.iter().map(|s| s.column).collect()
    }

    #[test]
    fn a_panel_whose_labels_fit_keeps_its_width() {
        let panel = Panel { columns: 30, rows: vec![row(&[(0, "named by no pool"), (24, "504 MB")])] }.fit(0);
        assert_eq!(panel.columns, 30);
        assert_eq!(columns(&panel.rows[0]), [0, 24]);
    }

    #[test]
    fn a_long_label_widens_the_panel_and_moves_its_value_out() {
        let panel = Panel {
            columns: 30,
            rows: vec![row(&[(0, "não nomeada por nenhum pool"), (24, "504 MB")]), row(&[(0, "RAM"), (24, "6.3 GB")])],
        }
        .fit(0);
        // 27 columns of label, two clear, six of value.
        assert_eq!(panel.columns, 35);
        assert_eq!(columns(&panel.rows[0]), [0, 29]);
        assert_eq!(columns(&panel.rows[1]), [0, 29]);
    }

    #[test]
    fn a_title_past_the_edge_widens_the_panel() {
        let panel = Panel { columns: 40, rows: vec![row(&[(0, "Carregando cache de pipelines"), (27, "46016 / 84251")])] }
            .fit(0);
        assert_eq!(panel.columns, 44);
        assert_eq!(columns(&panel.rows[0]), [0, 31]);
    }

    #[test]
    fn the_width_does_not_fall_under_the_least_asked() {
        let panel = Panel { columns: 30, rows: vec![row(&[(0, "RAM"), (24, "6.3 GB")])] }.fit(33);
        assert_eq!(panel.columns, 33);
        assert_eq!(columns(&panel.rows[0]), [0, 27]);
    }

    #[test]
    fn a_head_rows_large_figure_counts_twice() {
        let head = Row {
            band: Band::Head,
            spans: vec![
                Span { column: 0, text: "144".into(), tone: Tone::Heading },
                Span { column: 7, text: "(288)".into(), tone: Tone::Text },
                Span { column: 13, text: "fps".into(), tone: Tone::Dim },
                Span { column: 23, text: "6.9 ms".into(), tone: Tone::Value },
            ],
        };
        let panel = Panel { columns: 29, rows: vec![head] }.fit(0);
        assert_eq!(panel.columns, 29);
    }

    /// A wide (Chinese) label counts two columns a character.
    #[test]
    fn a_wide_label_widens_the_panel_by_its_columns() {
        let panel = Panel { columns: 12, rows: vec![row(&[(0, "顯示卡記憶體"), (8, "8 GB")])] }.fit(0);
        // Twelve columns of label, two clear, four of value.
        assert_eq!(panel.columns, 18);
        assert_eq!(columns(&panel.rows[0]), [0, 14]);
    }

    /// One row of `text` from column 0, at the menu's look, and the pixels
    /// of the grid's columns `from..to` in it.
    fn drawn(text: &str, columns: u16, scale: u32) -> Picture {
        raster(&Panel { columns, rows: vec![row(&[(0, text)])] }, Look::menu(scale))
    }

    fn cells(picture: &Picture, from: u32, to: u32, scale: u32) -> Vec<[u8; 3]> {
        let (x0, x1) = ((MARGIN + from * CELL_W) * scale, (MARGIN + to * CELL_W) * scale);
        (0..picture.height).flat_map(|y| (x0..x1).map(move |x| (y, x))).map(|(y, x)| picture.pixels[(y * picture.width + x) as usize]).collect()
    }

    /// A character that is not ASCII takes the columns its width says, and
    /// the ASCII after it is drawn as it is alone at that column: a wide one
    /// moves it two columns on, any other one.
    #[test]
    fn ascii_keeps_its_glyphs_and_its_grid_beside_other_text() {
        for scale in [1, 2] {
            for (text, at) in [("ЖA", 1), ("éA", 1), ("ğA", 1), ("中A", 2), ("中文A", 4), ("—A", 1)] {
                let mixed = drawn(text, 8, scale);
                let alone = drawn(&format!("{}A", " ".repeat(at as usize)), 8, scale);
                assert_eq!((mixed.width, mixed.height), (alone.width, alone.height));
                assert!(cells(&mixed, at, 8, scale) == cells(&alone, at, 8, scale), "{text} at scale {scale}");
                // (And the letter is there, not cut.)
                assert!(cells(&alone, at, at + 1, scale) != cells(&drawn("", 8, scale), at, at + 1, scale));
            }
        }
    }

    /// What is past the panel's edge is cut by columns, a wide character
    /// whole: half of one is not drawn.
    #[test]
    fn a_wide_character_that_does_not_fit_is_cut_whole() {
        let blank = drawn("", 3, 1);
        // "A" at column 0, "中" would take columns 2 and 3 of three.
        let cut = drawn("AB中", 3, 1);
        assert!(cells(&cut, 2, 3, 1) == cells(&blank, 2, 3, 1));
        assert!(cells(&cut, 0, 2, 1) == cells(&drawn("AB", 3, 1), 0, 2, 1));
    }

    /// The letters of the layer's languages are drawn where Windows draws
    /// text: as glyphs of ink in their cell, not as the font's box.
    #[test]
    fn letters_that_are_not_ascii_are_drawn_by_windows() {
        let blank = drawn("", 4, 2);
        for c in ['Ж', 'я', 'ß', 'é', 'ñ', 'ł', 'ç', 'ğ', 'İ', '中', '體'] {
            let wide = larp_core::i18n::char_width(c) as u32;
            let (w, h) = (wide * CELL_W * 2, GLYPH_H * 2);
            let Some(mask) = font::rasterize_unicode(c, w, h, c == '體') else {
                // (No GDI: the box, as the layer drew it.)
                continue;
            };
            assert_eq!(mask.len(), (w * h) as usize, "{c}");
            assert!(mask.iter().any(|&a| a > 128), "{c} has no ink");
            let picture = drawn(&c.to_string(), 4, 2);
            assert!(cells(&picture, 0, wide, 2) != cells(&blank, 0, wide, 2), "{c} is not drawn");
            assert!(cells(&picture, wide, 4, 2) == cells(&blank, wide, 4, 2), "{c} leaves its cell");
        }
    }

    /// Every character the catalogs of the layer's languages hold can be
    /// asked of the font, at the sizes the panels use.
    #[test]
    fn every_character_of_the_catalogs_has_a_cell() {
        let locales = std::path::Path::new(env!("CARGO_MANIFEST_DIR")).join("../../locales");
        let mut seen = std::collections::BTreeSet::new();
        let mut files = 0;
        for entry in std::fs::read_dir(&locales).expect("the catalogs") {
            let path = entry.expect("an entry").path();
            if path.extension().is_some_and(|e| e == "json") {
                files += 1;
                seen.extend(std::fs::read_to_string(&path).expect("a catalog").chars().filter(|c| !c.is_ascii()));
            }
        }
        assert!(files >= 11, "{files} catalogs");
        assert!(seen.contains(&'я') && seen.contains(&'ł') && seen.contains(&'ğ') && seen.contains(&'的'));
        for &c in &seen {
            let wide = larp_core::i18n::char_width(c) as u32;
            for scale in [0.75f32, 1.0, 2.0] {
                let (w, h) = ((wide as f32 * CELL_W as f32 * scale).round() as u32, (GLYPH_H as f32 * scale).round() as u32);
                if let Some(mask) = font::rasterize_unicode(c, w, h, false) {
                    assert_eq!(mask.len(), (w * h) as usize, "{c:?}");
                    assert!(!c.is_alphabetic() || mask.iter().any(|&a| a > 64), "{c:?} has no ink at {scale}");
                }
            }
        }
    }

    #[test]
    fn painted_pictures_sit_at_their_places_inside_the_output() {
        let at = |place, picture, output| painted_at(place, picture, output);
        // On a 1080-row output: the lengths of the reference.
        let (picture, output) = ((300, 100), (1920, 1080));
        assert_eq!(at(Place::Middle, picture, output), (810, 490));
        assert_eq!(at(Place::TopRight, picture, output), (1580, 40));
        assert_eq!(at(Place::Left, picture, output), (40, 340));
        assert_eq!(at(Place::TopMiddle, picture, output), (810, 40));
        assert_eq!(at(Place::BottomLeft, picture, output), (17, 963));
        // Twice the rows, twice the lengths.
        let output = (3840, 2160);
        assert_eq!(at(Place::TopRight, picture, output), (3460, 80));
        assert_eq!(at(Place::Left, picture, output), (80, 680));
        assert_eq!(at(Place::BottomLeft, picture, output), (33, 2027));
        // A picture as large as the output, and one nearly so, stay in it.
        for place in PLACES {
            for picture in [(640, 360), (630, 350), (1, 1), (640, 1), (1, 360)] {
                let (x, y) = at(place, picture, (640, 360));
                assert!(x + picture.0 <= 640 && y + picture.1 <= 360, "{place:?} {picture:?} at {x}, {y}");
            }
        }
    }

    #[test]
    fn a_painters_picture_is_taken_only_whole() {
        let gives = |w: u32, h: u32, pixels: usize| -> Painter { Arc::new(move |_, _| Some((w, h, vec![[1, 2, 3, 4]; pixels]))) };
        assert_eq!(painted(&gives(2, 3, 6), 1920, 1080), Some((2, 3, vec![[1, 2, 3, 4]; 6])));
        assert_eq!(painted(&gives(2, 3, 5), 1920, 1080), None);
        assert_eq!(painted(&gives(0, 3, 0), 1920, 1080), None);
        assert_eq!(painted(&gives(3, 0, 0), 1920, 1080), None);
        let none: Painter = Arc::new(|_, _| None);
        assert_eq!(painted(&none, 1920, 1080), None);
        // It is asked for the output it is drawn on.
        let asked: Painter = Arc::new(|w, h| Some((w / 2, h / 2, vec![[0; 4]; (w / 2 * (h / 2)) as usize])));
        assert_eq!(painted(&asked, 1280, 720).map(|p| (p.0, p.1)), Some((640, 360)));
    }

    /// A place shows a panel or a painted picture, the last shown; a present
    /// takes each anew once, by its number, and a hidden one keeps its
    /// content for the next show.
    #[test]
    fn a_place_holds_a_panel_or_a_painted_picture() {
        // (The left side's place: no other test shows or hides there.)
        let place = Place::Left;
        let slot = &SLOTS[place as usize];
        let painter: Painter = Arc::new(|_, _| Some((1, 1, vec![[9, 8, 7, 128]])));
        show_painted_left(painter.clone());
        assert!(slot.shown.load(Ordering::Acquire) && slot.painted.load(Ordering::Acquire));
        assert!(changed_panel(place, 0).is_none());
        let (number, got) = changed_painter(place, 0).expect("the picture's painter");
        assert!(Arc::ptr_eq(&got, &painter));
        assert!(changed_painter(place, number).is_none());
        // Shown again, it is painted again.
        show_painted_left(painter.clone());
        let (again, _) = changed_painter(place, number).expect("a new number");
        assert!(again > number);
        // A panel in its place: the picture is no longer the place's.
        put(place, Panel { columns: 4, rows: vec![row(&[(0, "chat")])] });
        assert!(!slot.painted.load(Ordering::Acquire));
        assert!(changed_painter(place, again).is_none());
        let (third, panel) = changed_panel(place, again).expect("the panel");
        assert!(third > again && panel.columns == 4);
        show_painted_left(painter);
        hide_left();
        assert!(!slot.shown.load(Ordering::Acquire) && slot.painted.load(Ordering::Acquire));
        assert!(changed_painter(place, third).is_some());
    }

    /// The menu in the middle may be painted: the menu shows, and the
    /// panel's slider grid is not looked for in a picture.
    #[test]
    fn a_painted_menu_is_the_menu_and_has_no_grid() {
        // (The middle's place: no other test shows or hides there.)
        let slider = Row { band: Band::Slider { selected: true, start: 2, end: 8, mark: 0 }, spans: vec![] };
        show(Panel { columns: 10, rows: vec![slider] });
        assert!(menu_shown());
        assert!(menu_slider_column((1920, 1080), [0.5, 0.5], true).is_some());
        show_painted(Arc::new(|_, _| None));
        assert!(menu_shown());
        assert_eq!(menu_slider_column((1920, 1080), [0.5, 0.5], true), None);
        hide();
        assert!(!menu_shown());
    }

    /// The corner is the performance panel's: hiding it lets go of a
    /// painted picture, so that the panel's own worker does not show it
    /// again; a panel of text stays for the next show.
    #[test]
    fn hiding_the_corner_lets_go_of_a_painted_picture() {
        let _corner = perf::CORNER_TESTS.lock().unwrap_or_else(|e| e.into_inner());
        let slot = &SLOTS[Place::Corner as usize];
        show_painted_in_corner(Arc::new(|_, _| None));
        assert!(slot.painted.load(Ordering::Acquire) && changed_painter(Place::Corner, 0).is_some());
        hide_corner();
        assert!(!slot.shown.load(Ordering::Acquire) && !slot.painted.load(Ordering::Acquire));
        assert!(slot.panel.lock().unwrap().is_none());
        show_in_corner(Panel { columns: 4, rows: vec![] });
        hide_corner();
        assert!(changed_panel(Place::Corner, 0).is_some());
        *slot.panel.lock().unwrap() = None;
    }

    /// The blend pass's words: where the picture is and how its colours go
    /// into the back buffer, as a panel's upload has them (display values
    /// in the eight- and ten-bit formats, linear in the float one, PQ at
    /// the captured paper white on an HDR10 output).
    #[test]
    fn the_blend_pass_is_told_the_back_buffers_colours() {
        let words = |format, white| blend::words(format, white, 400, (7, 9), (100, 50));
        let white = 203.0f32.to_bits();
        for format in [DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_B8G8R8A8_UNORM] {
            assert_eq!(words(format, None), [7, 9, 400, 0, 100, 50, 0, 0]);
            // (A white captured for another format's output is not this one's.)
            assert_eq!(words(format, Some(white)), [7, 9, 400, 0, 100, 50, 0, 0]);
        }
        assert_eq!(words(DXGI_FORMAT_R16G16B16A16_FLOAT, None), [7, 9, 400, 1, 100, 50, 0, 0]);
        assert_eq!(words(DXGI_FORMAT_R10G10B10A2_UNORM, None), [7, 9, 400, 0, 100, 50, 0, 0]);
        assert_eq!(words(DXGI_FORMAT_R10G10B10A2_UNORM, Some(white)), [7, 9, 400, 0, 100, 50, 1, white]);
        // An empty size never reaches the shader's clamp as zero.
        assert_eq!(blend::words(DXGI_FORMAT_R8G8B8A8_UNORM, None, 0, (0, 0), (0, 0))[4..6], [1, 1]);
    }
}
