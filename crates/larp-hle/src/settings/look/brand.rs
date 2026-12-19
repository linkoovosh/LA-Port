//! LinkoArts RP's own look (session 5, «UI/UX RP»): the server banner's orange and black, and its
//! stencil icons, for the RP windows. Two styles:
//!
//! The server says which one its players see: `[ui] style` of its settings, sent in its welcome
//! and written by the mod as `ui_style` in `[rp]`.
//!
//! * A «Трафарет» (the default): black plates under an orange band, a cut corner, square buttons,
//!   the main one solid orange.
//! * C «Штат»: an orange plate for a head, rounded corners, rounded rows and buttons.
//!
//! The icons are LinkoArts' own, 24 × 24 like `icons.rs`, but filled: a shape in the icon's
//! colour, then its cuts (the stencil's holes and bridges) in the colour under it.

use super::{Canvas, Rgb};

/// The banner's orange, and its lighter edge for a focused control.
pub(super) const ORANGE: Rgb = (0xFF, 0x7A, 0x00);
pub(super) const ORANGE_HI: Rgb = (0xFF, 0x9A, 0x3A);
/// The plates' black, a row under the cursor, a line between rows.
pub(super) const BLACK: Rgb = (0x0B, 0x0B, 0x0C);
pub(super) const PLATE: Rgb = (0x15, 0x15, 0x17);
pub(super) const PICKED: Rgb = (0x2A, 0x1A, 0x08);
pub(super) const RULE: Rgb = (0x2A, 0x2A, 0x2C);
/// Text: bright, dim.
pub(super) const PAPER: Rgb = (0xF5, 0xF2, 0xEC);
pub(super) const ASH: Rgb = (0x9C, 0x96, 0x8C);

/// The RP windows' style.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
pub(in crate::settings) enum Style {
    /// A «Трафарет».
    #[default]
    Stencil,
    /// C «Штат».
    State,
}

impl Style {
    /// The style of the server's word for it (`stencil`, `state`); A for any other.
    fn of(said: Option<&str>) -> Style {
        match said.map(str::trim) {
            Some("state") => Style::State,
            _ => Style::Stencil,
        }
    }
}

/// The style the server says (`server`, the mod's `ui_style`), A when it says none.
pub(in crate::settings) fn style(server: Option<&str>) -> Style {
    Style::of(server)
}

/// The colours of Home's menu (`player.rs`), each named as the constant it stands for there:
/// LinkoArts' violet off an RP server, the banner's orange and black on one.
#[derive(Debug, Clone, Copy, PartialEq)]
pub(super) struct Pal {
    pub(super) accent: Rgb,
    pub(super) accent_hover: Rgb,
    pub(super) accent_fg: Rgb,
    /// Text on `accent` (white on violet, black on orange).
    pub(super) on_accent: Rgb,
    pub(super) focus: Rgb,
    pub(super) glass: Rgb,
    pub(super) ground: Rgb,
    pub(super) fg: Rgb,
    pub(super) dim: Rgb,
    pub(super) fill3: Rgb,
    pub(super) fg4: Rgb,
    pub(super) dialog: Rgb,
    pub(super) soft: Rgb,
    /// The panel's gradient, top and middle (its foot is `ground`), and the ring of the initials.
    pub(super) panel_top: Rgb,
    pub(super) panel_mid: Rgb,
    pub(super) ring: Rgb,
    /// The row picked: its ground, its second line, its number.
    pub(super) pick_row: Rgb,
    pub(super) pick_text: Rgb,
    pub(super) pick_num: Rgb,
    /// A chip not picked, a key's box, the money dialog's field, the hint's capsule.
    pub(super) chip: Rgb,
    pub(super) key_box: Rgb,
    pub(super) deep: Rgb,
    pub(super) hint: Rgb,
    /// The passport card: its ground, its head's band, the photo's place; a typing field's ground.
    pub(super) card: Rgb,
    pub(super) card_head: Rgb,
    pub(super) photo: Rgb,
    pub(super) field: Rgb,
    /// The face of the names and the pages' titles.
    pub(super) title_face: &'static str,
}

/// Home's colours as they were before LinkoArts RP's look (`look.rs`' and `player.rs`' constants).
pub(super) const VIOLET: Pal = Pal {
    accent: (0x6F, 0x4F, 0xF0),
    accent_hover: (0x7F, 0x61, 0xF7),
    accent_fg: (0xB8, 0xA8, 0xFF),
    on_accent: (0xFF, 0xFF, 0xFF),
    focus: (0xA5, 0x91, 0xFF),
    glass: (0x1C, 0x1A, 0x22),
    ground: (0x0C, 0x0B, 0x10),
    fg: (0xF4, 0xF3, 0xF6),
    dim: (0x9A, 0x96, 0xAE),
    fill3: (0x37, 0x35, 0x3D),
    fg4: (0x5E, 0x5C, 0x66),
    dialog: (0x14, 0x11, 0x1E),
    soft: (0x2C, 0x26, 0x48),
    panel_top: (0x1F, 0x1B, 0x2C),
    panel_mid: (0x12, 0x10, 0x1A),
    ring: (0x6B, 0x5A, 0xB8),
    pick_row: (0x2A, 0x1E, 0x66),
    pick_text: (0xE6, 0xE1, 0xFF),
    pick_num: (0xD6, 0xCF, 0xFF),
    chip: (0x22, 0x20, 0x2A),
    key_box: (0x2C, 0x2A, 0x34),
    deep: (0x0F, 0x0E, 0x14),
    hint: (0x17, 0x14, 0x24),
    card: (0x22, 0x1E, 0x34),
    card_head: (0x3A, 0x2C, 0x7A),
    photo: (0x2E, 0x28, 0x48),
    field: (0x14, 0x13, 0x1A),
    title_face: "Segoe UI Semibold",
};

/// The banner's: orange on black; style A titles in the stencil's narrow capitals' face.
const fn banner(title_face: &'static str, panel_top: Rgb) -> Pal {
    Pal {
        accent: ORANGE,
        accent_hover: ORANGE_HI,
        accent_fg: (0xFF, 0xA8, 0x55),
        on_accent: BLACK,
        focus: ORANGE_HI,
        glass: (0x1A, 0x1A, 0x1C),
        ground: BLACK,
        fg: PAPER,
        dim: ASH,
        fill3: (0x33, 0x32, 0x30),
        fg4: (0x66, 0x62, 0x5C),
        dialog: (0x12, 0x12, 0x13),
        soft: (0x3A, 0x22, 0x08),
        panel_top,
        panel_mid: (0x0F, 0x0F, 0x10),
        ring: ORANGE,
        pick_row: (0x3A, 0x22, 0x08),
        // On the orange of the row picked: dark.
        pick_text: (0x42, 0x22, 0x02),
        pick_num: (0x5A, 0x30, 0x05),
        chip: (0x22, 0x22, 0x24),
        key_box: (0x2C, 0x2C, 0x2E),
        deep: (0x0E, 0x0E, 0x0F),
        hint: (0x14, 0x14, 0x15),
        card: (0x1C, 0x1B, 0x1A),
        card_head: (0x4A, 0x2A, 0x06),
        photo: (0x2A, 0x29, 0x27),
        field: (0x12, 0x12, 0x13),
        title_face,
    }
}

impl Style {
    /// Home's colours in this style.
    pub(super) fn pal(self) -> Pal {
        match self {
            Style::Stencil => banner("Impact", (0x17, 0x17, 0x18)),
            Style::State => banner("Segoe UI Semibold", (0x22, 0x17, 0x0C)),
        }
    }
}

thread_local! {
    static PAL: std::cell::Cell<Pal> = const { std::cell::Cell::new(VIOLET) };
}

/// The colours the picture being painted on this thread uses (`None`: off an RP server, violet).
pub(super) fn set_pal(style: Option<Style>) {
    PAL.with(|p| p.set(style.map_or(VIOLET, Style::pal)));
}

/// The colours set by [`set_pal`] for the picture being painted.
pub(super) fn pal() -> Pal {
    PAL.with(std::cell::Cell::get)
}

/// One part of a stencil icon, in the 24 × 24 box.
enum Part {
    /// A closed path, filled in the icon's colour.
    Fill(&'static str),
    /// A closed path cut out (painted in the colour under the icon).
    Cut(&'static str),
    /// A disc, `(cx, cy, r)`.
    Dot(f32, f32, f32),
    /// A disc cut out.
    Hole(f32, f32, f32),
}
use Part::{Cut, Dot, Fill, Hole};

/// The stencil icons: the banner's (crest, skull, cash, balaclava, bag, knuckles, bear) and those
/// of the RP windows.
fn source(name: &str) -> &'static [Part] {
    match name {
        // The state: a shield, a star cut in it, a bridge at the top.
        "crest" => &[
            Fill("M12 1.5l9 3.2v6.6c0 5.6-3.8 9.6-9 11.2-5.2-1.6-9-5.6-9-11.2V4.7z"),
            Cut("M12 6l1.4 3.1 3.3.3-2.5 2.2.8 3.3L12 13.2l-3 1.7.8-3.3-2.5-2.2 3.3-.3z"),
            Cut("M11.3 1.5h1.4v3.2h-1.4z"),
        ],
        // A gang, its ground.
        "skull" => &[
            Fill("M12 2C6.8 2 3 5.6 3 10.4c0 2.8 1.3 4.8 3.2 6V20a1 1 0 0 0 1 1h9.6a1 1 0 0 0 1-1v-3.6c1.9-1.2 3.2-3.2 3.2-6C21 5.6 17.2 2 12 2z"),
            Hole(8.4, 11.0, 2.4),
            Hole(15.6, 11.0, 2.4),
            Cut("M12 13.4l1.4 2.6h-2.8z"),
            Cut("M9.4 17.6h1.2v3.6H9.4zM13.4 17.6h1.2v3.6h-1.2z"),
        ],
        // A bank, an exchange, an ATM.
        "cash" => &[Fill("M1.5 6h21v12h-21z"), Hole(12.0, 12.0, 3.6), Fill("M11.3 9.6h1.4v4.8h-1.4z"), Cut("M5.6 6h1.2v12H5.6zM17.2 6h1.2v12h-1.2z")],
        // A robbery.
        "mask" => &[
            Fill("M12 1.8c-5 0-8.4 3.8-8.4 9.4 0 5.7 3.6 11 8.4 11s8.4-5.3 8.4-11c0-5.6-3.4-9.4-8.4-9.4z"),
            Cut("M5.6 9.2h5.2v3.4H5.6zM13.2 9.2h5.2v3.4h-5.2z"),
            Cut("M9.2 16h5.6v2.4H9.2z"),
            Cut("M11.4 1.8h1.2v5h-1.2z"),
        ],
        // Goods under the counter.
        "bag" => &[
            Fill("M7 3h10l-1.6 3.2c3.7 1.8 6.1 5.6 6.1 9.6 0 3.4-2.6 5.7-9.5 5.7S2.5 19.2 2.5 15.8c0-4 2.4-7.8 6.1-9.6z"),
            Cut("M6.6 5.9h10.8v1.4H6.6z"),
            Cut("M10.6 10.4h3.4l-.4 1.5h-1.7c-.6 0-.6.9 0 .9h1.2c1.6 0 1.6 2.8 0 2.8H10l.4-1.5h1.8c.6 0 .6-.9 0-.9h-1.1c-1.6 0-1.6-2.8-.5-2.8z"),
        ],
        // Fights in a basement.
        "knux" => &[
            Fill("M2 5.5a3 3 0 0 1 3-3h14a3 3 0 0 1 3 3v3.2a3 3 0 0 1-1.4 2.5L17 14v5.5a2 2 0 0 1-2 2H9a2 2 0 0 1-2-2V14l-3.6-2.8A3 3 0 0 1 2 8.7z"),
            Hole(5.6, 6.4, 1.8),
            Hole(10.0, 6.4, 1.8),
            Hole(14.4, 6.4, 1.8),
            Hole(18.8, 6.4, 1.8),
            Cut("M9.4 14h5.2v5.4H9.4z"),
        ],
        // Hunting, the woods, the rangers.
        "bear" => &[
            Dot(5.4, 5.6, 3.4),
            Dot(18.6, 5.6, 3.4),
            Fill("M12 4c5 0 9 3.7 9 8.8C21 18 17 22 12 22s-9-4-9-9.2C3 7.7 7 4 12 4z"),
            Hole(5.4, 5.6, 1.3),
            Hole(18.6, 5.6, 1.3),
            Hole(8.6, 11.4, 1.3),
            Hole(15.4, 11.4, 1.3),
            Cut("M12 13.6c2.6 0 4.2 1.6 4.2 3.4S14.4 20 12 20s-4.2-1.2-4.2-3 1.6-3.4 4.2-3.4z"),
            Fill("M10.6 15.4h2.8L12 17z"),
        ],
        // A medic: a cross, its middle cut.
        "medic" => &[Fill("M8.6 2h6.8v6.6H22v6.8h-6.6V22H8.6v-6.6H2V8.6h6.6z"), Cut("M10.6 10.6h2.8v2.8h-2.8z")],
        // A hospital.
        "hosp" => &[Fill("M3 22V7l9-5 9 5v15z"), Cut("M10.6 8h2.8v3.2h3.2V14h-3.2v3.2h-2.8V14H7.4v-2.8h3.2z"), Cut("M9.6 19h4.8v3H9.6z")],
        // A handshake: dealing with someone.
        "hand" => &[
            Fill("M2 12.6l4.2-4.2c1-1 2.6-1 3.6 0L11.4 10l3.2-3.2c1-1 2.6-1 3.6 0L22 10.6l-7.8 7.8c-1.6 1.6-4 1.6-5.6 0z"),
            Cut("M7.7 12.9l.9-.9 2.8 2.8-.9.9zM10.1 11.3l.9-.9 3 3-.9.9zM12.5 9.9l.9-.9 3 3-.9.9z"),
        ],
        // To talk; the chat.
        "talk" => &[Fill("M2 4h20v12.4H10.4L5 21v-4.6H2z"), Cut("M6 8.4h12V10H6zM6 11.4h7.4V13H6z")],
        // Documents.
        "id" => &[Fill("M1.5 5h21v14h-21z"), Hole(7.6, 10.4, 2.2), Cut("M4.2 16c.4-1.8 1.8-2.8 3.4-2.8s3 1 3.4 2.8z"), Cut("M13 9h6.4v1.6H13zM13 12.4h4.4V14H13z")],
        // Cuffs: the police's search and arrest.
        "cuff" => &[Dot(6.5, 15.0, 5.0), Dot(17.5, 15.0, 5.0), Hole(6.5, 15.0, 2.6), Hole(17.5, 15.0, 2.6), Fill("M9 6.5h6v2.4H9z"), Dot(8.0, 7.7, 1.8), Dot(16.0, 7.7, 1.8)],
        "car" => &[Fill("M2 12.5l2.4-6A2 2 0 0 1 6.3 5h11.4a2 2 0 0 1 1.9 1.5l2.4 6V19h-3.2v-2H5.2v2H2z"), Cut("M5.4 11l1.4-3.6h10.4l1.4 3.6z"), Hole(6.4, 14.0, 1.4), Hole(17.6, 14.0, 1.4)],
        "house" => &[Fill("M12 2l10 8.4V22H2V10.4z"), Cut("M9.4 14h5.2v8H9.4z"), Cut("M11.4 2h1.2v5.6h-1.2z")],
        "wrench" => &[Fill("M14.6 2.2a6.4 6.4 0 0 1 7.2 7.2l-3.8-1-2 2-1-3.8zM13.4 7.6l3 3-11 11a2.1 2.1 0 0 1-3-3z")],
        _ => &[],
    }
}

/// Whether there is a stencil icon of this name.
#[cfg(test)]
fn has(name: &str) -> bool {
    !source(name).is_empty()
}

/// The closed outlines of a path (each polyline closed back to where it began).
fn rings(d: &str) -> Vec<Vec<(f32, f32)>> {
    super::icons::polylines(d).into_iter().filter(|l| l.len() > 2).collect()
}

/// Fills the even-odd inside of `rings` (in pixels), edges smoothed by their distance.
fn fill(c: &mut Canvas, rings: &[Vec<(f32, f32)>], rgb: Rgb) {
    let edges: Vec<((f32, f32), (f32, f32))> =
        rings.iter().flat_map(|r| r.iter().copied().zip(r.iter().copied().cycle().skip(1)).take(r.len())).filter(|(a, b)| a != b).collect();
    if edges.is_empty() {
        return;
    }
    let (mut x0, mut y0, mut x1, mut y1) = (f32::MAX, f32::MAX, f32::MIN, f32::MIN);
    for &((ax, ay), _) in &edges {
        (x0, y0, x1, y1) = (x0.min(ax), y0.min(ay), x1.max(ax), y1.max(ay));
    }
    c.shape((x0, y0, x1, y1), rgb, 1.0, true, |px, py| {
        let mut inside = false;
        let mut near = f32::MAX;
        for &((ax, ay), (bx, by)) in &edges {
            if (ay > py) != (by > py) && px < ax + (py - ay) * (bx - ax) / (by - ay) {
                inside = !inside;
            }
            let (dx, dy) = (bx - ax, by - ay);
            let t = (((px - ax) * dx + (py - ay) * dy) / (dx * dx + dy * dy).max(1e-6)).clamp(0.0, 1.0);
            near = near.min(((px - ax - t * dx).powi(2) + (py - ay - t * dy).powi(2)).sqrt());
        }
        if inside { -near } else { near }
    });
}

/// Draws stencil icon `name` in a box `size` wide, its middle at `(x, y)`: the shape in `rgb`, its
/// cuts in `under`. Nothing for a name it does not know.
pub(super) fn icon(c: &mut Canvas, name: &str, x: f32, y: f32, size: f32, rgb: Rgb, under: Rgb) {
    let k = size / 24.0;
    let at = |(px, py): (f32, f32)| (x + (px - 12.0) * k, y + (py - 12.0) * k);
    for part in source(name) {
        match *part {
            Fill(d) | Cut(d) => {
                let tone = if matches!(part, Fill(_)) { rgb } else { under };
                let rings: Vec<Vec<(f32, f32)>> = rings(d).into_iter().map(|r| r.into_iter().map(at).collect()).collect();
                fill(c, &rings, tone);
            }
            Dot(cx, cy, r) | Hole(cx, cy, r) => {
                let tone = if matches!(part, Dot(..)) { rgb } else { under };
                let (cx, cy) = at((cx, cy));
                c.disc(cx, cy, r * k, tone);
            }
        }
    }
}

/// A plate with its bottom right corner cut (style A), `cut` long.
#[allow(clippy::too_many_arguments)]
pub(super) fn cut_plate(c: &mut Canvas, x0: f32, y0: f32, x1: f32, y1: f32, cut: f32, rgb: Rgb) {
    let ring = vec![(x0, y0), (x1, y0), (x1, y1 - cut), (x1 - cut, y1), (x0, y1)];
    fill(c, &[ring], rgb);
}

#[cfg(test)]
mod tests {
    use super::*;

    /// The banner's seven and the windows' own, every one of them drawn.
    const ALL: [&str; 16] = ["crest", "skull", "cash", "mask", "bag", "knux", "bear", "medic", "hosp", "hand", "talk", "id", "cuff", "car", "house", "wrench"];

    #[test]
    fn every_stencil_icon_draws_inside_its_box() {
        for name in ALL {
            assert!(has(name), "{name}");
            let mut c = Canvas::new(48, 48, false).unwrap();
            icon(&mut c, name, 24.0, 24.0, 24.0, (255, 255, 255), (0, 0, 0));
            let px = c.px();
            let lit = px.chunks_exact(4).filter(|p| p[0] > 200).count();
            assert!(lit > 24, "{name}: {lit} pixels");
            // Nothing past the 24 × 24 box around the middle (12 px of margin each side).
            for (i, p) in px.chunks_exact(4).enumerate() {
                let (x, y) = (i % 48, i / 48);
                if p[0] > 0 {
                    assert!((10..=38).contains(&x) && (10..=38).contains(&y), "{name} at {x},{y}");
                }
            }
        }
        assert!(!has("nothing"));
    }

    #[test]
    fn a_cut_leaves_the_colour_under_it() {
        // The skull's eye: a hole at (8.4, 11) in the box, drawn 48 wide from 0 — at (16.8, 22).
        let mut c = Canvas::new(48, 48, false).unwrap();
        icon(&mut c, "skull", 24.0, 24.0, 48.0, (255, 255, 255), (0, 0, 0));
        let px = c.px();
        let at = |x: usize, y: usize| px[(y * 48 + x) * 4];
        assert_eq!(at(17, 22), 0, "the eye is cut");
        assert_eq!(at(24, 10), 255, "the brow is filled");
    }

    #[test]
    fn the_servers_word_picks_the_style_and_stencil_is_the_default() {
        assert_eq!(Style::of(None), Style::Stencil);
        assert_eq!(Style::of(Some("state")), Style::State);
        assert_eq!(Style::of(Some("whatever")), Style::Stencil);
    }
}
