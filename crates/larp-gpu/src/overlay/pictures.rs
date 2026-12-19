//! LinkoArts: the panels' look checked without the game. The tests named `pictures` draw their
//! panels with sample figures over a picture of the game's kind and over the start's dark
//! screen, and write PNG files where `LARP_PANEL_PICTURES` says (nothing is written without it).

use std::path::PathBuf;

use super::{Look, Panel, Picture, raster};

/// Where the pictures go; none unless asked for.
pub(crate) fn dir() -> Option<PathBuf> {
    let dir = PathBuf::from(std::env::var_os("LARP_PANEL_PICTURES")?);
    std::fs::create_dir_all(&dir).expect("the pictures' folder");
    Some(dir)
}

/// The screens' sizes the pictures are made for; 1920x1080 is the one the look is judged at.
pub(crate) const SCREENS: [(u32, u32); 3] = [(1280, 720), (1920, 1080), (2560, 1440)];

/// A screen, `w` x `h`.
pub(crate) struct Screen {
    pub(crate) w: u32,
    pub(crate) h: u32,
    px: Vec<[u8; 3]>,
}

impl Screen {
    fn new(w: u32, h: u32, colour: impl Fn(u32, u32) -> [u8; 3]) -> Screen {
        let px = (0..h).flat_map(|y| (0..w).map(move |x| (x, y))).map(|(x, y)| colour(x, y)).collect();
        Screen { w, h, px }
    }

    /// A picture of the game's kind: a bright sky going darker downwards, in two shades.
    pub(crate) fn game(w: u32, h: u32) -> Screen {
        Screen::new(w, h, |x, y| {
            let t = y as f32 / h as f32;
            let sky = [150.0 - 60.0 * t, 190.0 - 70.0 * t, 205.0 - 60.0 * t];
            let shade = if (x / 37 + y / 23) % 2 == 0 { 1.0 } else { 0.86 };
            sky.map(|c| (c * shade) as u8)
        })
    }

    /// The start's dark screen.
    pub(crate) fn start(w: u32, h: u32) -> Screen {
        Screen::new(w, h, |_, _| [33, 33, 44])
    }

    /// A painted picture blended over it at `at`, as the overlay's pass does.
    pub(crate) fn blend(&mut self, (w, h, shown): &(u32, u32, Vec<[u8; 4]>), (x0, y0): (u32, u32)) {
        for y in 0..(*h).min(self.h.saturating_sub(y0)) {
            for x in 0..(*w).min(self.w.saturating_sub(x0)) {
                let [r, g, b, a] = shown[(y * w + x) as usize].map(u32::from);
                let d = &mut self.px[((y0 + y) * self.w + x0 + x) as usize];
                let mix = |under: u8, over: u32| ((over * a + u32::from(under) * (255 - a)) / 255) as u8;
                *d = [mix(d[0], r), mix(d[1], g), mix(d[2], b)];
            }
        }
    }

    /// A panel of text copied over it at `at`, as the overlay copies one.
    pub(crate) fn copy(&mut self, picture: &Picture, (x0, y0): (u32, u32)) {
        for y in 0..picture.height.min(self.h.saturating_sub(y0)) {
            for x in 0..picture.width.min(self.w.saturating_sub(x0)) {
                self.px[((y0 + y) * self.w + x0 + x) as usize] = picture.pixels[(y * picture.width + x) as usize];
            }
        }
    }

    /// `panel` in the corner the settings have, as the overlay draws the performance panel on
    /// a screen at 96 DPI.
    pub(crate) fn corner(&mut self, panel: &Panel) {
        let (picture, inset) = text(panel, self.h);
        let at = super::panels::place((picture.width, picture.height), (self.w, self.h), inset);
        self.copy(&picture, at);
    }

    /// `panel` in the middle of the top, as the overlay draws the pipelines' progress; where
    /// it ends, for a panel under it.
    pub(crate) fn top(&mut self, panel: &Panel, y: Option<u32>) -> u32 {
        let (picture, inset) = text(panel, self.h);
        let y = y.unwrap_or(inset);
        self.copy(&picture, ((self.w - picture.width) / 2, y));
        y + picture.height + inset / 2
    }

    pub(crate) fn write(&self, dir: &std::path::Path, name: &str) {
        std::fs::write(dir.join(name), png(self.w, self.h, &self.px)).expect("the picture written");
    }
}

/// A panel of text as the overlay draws one in a corner or at the top of a screen `height` high
/// at 96 DPI, and its distance from the screen's edges.
fn text(panel: &Panel, height: u32) -> (Picture, u32) {
    let look = Look::corner(0.75 * height as f32 / 1080.0);
    (raster(panel, look), look.px(16))
}

/// The sum a PNG file's chunks end with (CRC-32).
fn crc(bytes: &[u8]) -> u32 {
    let mut c = u32::MAX;
    for &b in bytes {
        c ^= u32::from(b);
        for _ in 0..8 {
            c = if c & 1 != 0 { 0xEDB8_8320 ^ (c >> 1) } else { c >> 1 };
        }
    }
    !c
}

/// An RGB picture as a PNG file (stored, not compressed: no encoder is among the crate's
/// dependencies).
fn png(w: u32, h: u32, rgb: &[[u8; 3]]) -> Vec<u8> {
    fn chunk(out: &mut Vec<u8>, kind: &[u8; 4], data: &[u8]) {
        out.extend((data.len() as u32).to_be_bytes());
        let from = out.len();
        out.extend(kind);
        out.extend(data);
        let sum = crc(&out[from..]);
        out.extend(sum.to_be_bytes());
    }
    let mut raw = Vec::with_capacity((w as usize * 3 + 1) * h as usize);
    for row in rgb.chunks_exact(w as usize) {
        raw.push(0);
        raw.extend(row.iter().flatten());
    }
    let (mut a, mut b) = (1u32, 0u32);
    for &v in &raw {
        a = (a + u32::from(v)) % 65521;
        b = (b + a) % 65521;
    }
    let mut data = vec![0x78, 0x01];
    let mut blocks = raw.chunks(65535).peekable();
    while let Some(block) = blocks.next() {
        data.push(u8::from(blocks.peek().is_none()));
        data.extend((block.len() as u16).to_le_bytes());
        data.extend((!(block.len() as u16)).to_le_bytes());
        data.extend(block);
    }
    data.extend(((b << 16) | a).to_be_bytes());
    let mut out = b"\x89PNG\r\n\x1a\n".to_vec();
    let mut head = Vec::new();
    head.extend(w.to_be_bytes());
    head.extend(h.to_be_bytes());
    head.extend([8, 2, 0, 0, 0]);
    chunk(&mut out, b"IHDR", &head);
    chunk(&mut out, b"IDAT", &data);
    chunk(&mut out, b"IEND", &[]);
    out
}

/// The file made is one a PNG reader takes: its signature, its header, its sums and its data
/// as one stored block.
#[test]
fn a_picture_is_written_as_a_png_file() {
    assert_eq!(crc(b"123456789"), 0xCBF4_3926);
    let file = png(2, 1, &[[1, 2, 3], [4, 5, 6]]);
    assert_eq!(file[..8], *b"\x89PNG\r\n\x1a\n");
    assert_eq!(file[8..16], [0, 0, 0, 13, b'I', b'H', b'D', b'R']);
    assert_eq!(file[16..29], [0, 0, 0, 2, 0, 0, 0, 1, 8, 2, 0, 0, 0]);
    assert_eq!(file[29..33], crc(&file[12..29]).to_be_bytes());
    // The data: one stored block of the row's seven bytes (its filter and two pixels), and
    // their Adler-32 sum.
    assert_eq!(file[33..41], [0, 0, 0, 18, b'I', b'D', b'A', b'T']);
    assert_eq!(file[41..48], [0x78, 0x01, 1, 7, 0, 0xF8, 0xFF]);
    assert_eq!(file[48..55], [0, 1, 2, 3, 4, 5, 6]);
    assert_eq!(file[55..59], [0, 0x3F, 0, 0x16]);
    assert_eq!(file[file.len() - 12..file.len() - 4], [0, 0, 0, 0, b'I', b'E', b'N', b'D']);
}

/// The advisor's alert under the top of the screen, and its limiter bar: panels of text like
/// the others, in the look's colours.
#[test]
fn pictures() {
    use super::advisor::{Cause, Usage, VramFix, alert_panel};
    let Some(dir) = dir() else {
        return;
    };
    let full = Cause::Vram { usage: Some(Usage { used: 7900 << 20, budget: 7400 << 20 }), fix: VramFix::TextureDetail };
    for (w, h) in SCREENS {
        let mut screen = Screen::game(w, h);
        let under = screen.top(&alert_panel(Cause::Shaders { left: 1234 }), None);
        screen.top(&alert_panel(full), Some(under));
        screen.write(&dir, &format!("advisor-alerts-{w}x{h}.png"));
    }
}
