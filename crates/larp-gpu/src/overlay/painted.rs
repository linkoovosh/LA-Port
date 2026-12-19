//! LinkoArts: the small performance panel, painted: one translucent line (the frame rate, the
//! frame time and the 1 % low) drawn with Windows' own fonts (GDI) into a picture the overlay
//! blends over the output. The drawing is the author's own, ported from his panels for VIctory
//! and Darner (`painted/*`).
//!
//! What it shows is measured by the performance panel's sampler (`super::perf`), which gives the
//! figures at each of its refreshes ([`Snapshot`]); its worker paints them here ([`small`]) and
//! shows the picture in the corner in place of the panel of text.

mod canvas;
mod paint;
mod small;

use std::sync::atomic::{AtomicU64, Ordering};
use std::sync::{Arc, Mutex};

pub(super) use paint::Snapshot;

/// The output's size the panel was last asked for, as `width << 32 | height` (0: not yet).
static OUTPUT: AtomicU64 = AtomicU64::new(0);

fn output() -> (u32, u32) {
    match OUTPUT.load(Ordering::Relaxed) {
        0 => (1920, 1080),
        v => ((v >> 32) as u32, v as u32),
    }
}

/// A painted picture: its size and straight-alpha pixels.
type Strip = Arc<(u32, u32, Vec<[u8; 4]>)>;

/// The small panel painted, and the output it was painted for.
pub(super) struct Small {
    painted_for: (u32, u32),
    strip: Strip,
}

/// The picture the corner was last given, and the showing of the panel it was given in (the
/// count of F9's presses then).
static SHOWN: Mutex<Option<(u32, Small)>> = Mutex::new(None);

/// The small panel of `s`, painted for the output the corner's picture was last asked for.
pub(super) fn small(s: &Snapshot) -> Small {
    let painted_for = output();
    Small { painted_for, strip: Arc::new(picture(s, painted_for.1)) }
}

impl Small {
    /// Shows it in the corner from the next present on. A picture the same as the one given
    /// last in this showing of the panel (`session`) is not given again: the one there stays,
    /// with no upload of another. The caller holds the lock a change of the panel's size takes
    /// (`super::perf`), so that a picture painted as the panel is hidden or changes its size is
    /// not shown after.
    pub(super) fn show(self, session: u32) {
        let mut shown = SHOWN.lock().unwrap_or_else(|e| e.into_inner());
        if shown.as_ref().is_some_and(|(of, last)| {
            *of == session && last.painted_for == self.painted_for && last.strip == self.strip
        }) {
            return;
        }
        super::show_painted_in_corner(self.painter());
        *shown = Some((session, self));
    }

    /// A painter that gives the picture while the output is the one it was painted for (asked
    /// for another, it gives none and notes the size for the next painting).
    fn painter(&self) -> super::Painter {
        let (painted_for, strip) = (self.painted_for, self.strip.clone());
        Arc::new(move |width, height| {
            OUTPUT.store((u64::from(width) << 32) | u64::from(height), Ordering::Relaxed);
            ((width, height) == painted_for && strip.1 > 0).then(|| (strip.0, strip.1, strip.2.clone()))
        })
    }
}

/// The small panel of `s` for a screen `height` high, as the overlay takes a picture: its size
/// and straight-alpha pixels, the shade behind it as the settings have it.
fn picture(s: &Snapshot, height: u32) -> (u32, u32, Vec<[u8; 4]>) {
    let mut canvas = small::paint(s, height, super::panel_scale() as f32 / 100.0);
    shade(&mut canvas.px, canvas.w, |_| 0.9 * super::panels::opacity());
    (canvas.w, canvas.h, straight(&canvas.px))
}

/// The background's colour gradient under a premultiplied picture `w` wide, `strength(row)` (0 to
/// 1) at each row.
fn shade(px: &mut [u8], w: u32, strength: impl Fn(usize) -> f32) {
    // The colour chosen in the menu, at the picture's corners (top left, top right, bottom left,
    // bottom right).
    let colour = super::panels::background();
    let rows = px.len() / (w as usize * 4).max(1);
    for (y, row) in px.chunks_exact_mut((w * 4) as usize).enumerate() {
        let s = strength(y).clamp(0.0, 1.0);
        if s <= 0.0 {
            continue;
        }
        let fy = y as f32 / rows.max(2).saturating_sub(1) as f32;
        for (x, p) in row.chunks_exact_mut(4).enumerate() {
            let fx = x as f32 / w.max(2).saturating_sub(1) as f32;
            let a = f32::from(p[3]) / 255.0;
            let under = s * (1.0 - a);
            for i in 0..3 {
                let top = colour[0][i] + (colour[1][i] - colour[0][i]) * fx;
                let bottom = colour[2][i] + (colour[3][i] - colour[2][i]) * fx;
                let at = top + (bottom - top) * fy;
                p[i] = (f32::from(p[i]) + under * at).round().min(255.0) as u8;
            }
            p[3] = ((a + under) * 255.0).round() as u8;
        }
    }
}

/// Premultiplied RGBA bytes as straight-alpha pixels.
fn straight(px: &[u8]) -> Vec<[u8; 4]> {
    px.chunks_exact(4)
        .map(|p| {
            let a = p[3];
            if a == 0 {
                [0, 0, 0, 0]
            } else {
                let un =
                    |c: u8| ((u32::from(c) * 255 + u32::from(a) / 2) / u32::from(a)).min(255) as u8;
                [un(p[0]), un(p[1]), un(p[2]), a]
            }
        })
        .collect()
}

#[cfg(test)]
mod tests {
    use super::*;

    fn sample() -> Snapshot {
        Snapshot { fps: 34.2, frame_ms: 29.6, low1_fps: Some(8.4), shown_fps: None }
    }

    /// The picture is the overlay's to take: as many pixels as its size says, a shade behind
    /// every one of them and letters over it.
    #[test]
    fn the_small_panel_is_a_shaded_line_with_letters() {
        let (w, h, pixels) = picture(&sample(), 1080);
        assert_eq!(pixels.len(), (w * h) as usize);
        // One line: (16 + 18) reference units of a 941-row screen, at the settings' size.
        let size = super::super::panel_scale() as f32 / 100.0;
        assert_eq!(h, (34.0 * (1080.0 / 941.0) * size).ceil() as u32);
        assert!(w > 4 * h, "{w} x {h}");
        // (No GDI, no letters: the shade alone, which the settings can take away too.)
        if pixels.iter().any(|p| p[3] == 255) {
            assert!(pixels.iter().any(|p| p[..3] == [255, 255, 255]), "no white figure");
        }
        // With frame generation the rate shown comes after the title's: a wider line.
        let generated = Snapshot { shown_fps: Some(68.0), ..sample() };
        assert!(picture(&generated, 1080).0 > w);
        // Before the 1 % low is counted it is not shown: a narrower one.
        assert!(picture(&Snapshot { low1_fps: None, ..sample() }, 1080).0 < w);
    }

    /// A picture painted for one output is not given for another, which is noted for the next.
    /// (The output asked for is one for all of the process: the test that shows the corner's
    /// picture paints for it too, so the two take turns.)
    #[test]
    fn a_picture_is_given_for_the_output_it_was_painted_for() {
        let _corner = super::super::perf::CORNER_TESTS.lock().unwrap_or_else(|e| e.into_inner());
        let painted_for = output();
        let painter = small(&sample()).painter();
        let other = (painted_for.0 + 640, painted_for.1 + 360);
        assert!(painter(other.0, other.1).is_none());
        assert_eq!(output(), other);
        let (w, h, pixels) = small(&sample()).painter()(other.0, other.1).expect("painted for it now");
        assert_eq!(pixels.len(), (w * h) as usize);
        assert!(painter(painted_for.0, painted_for.1).is_some());
        assert_eq!(output(), painted_for);
    }

    /// The corner is given a picture when it differs from the one given last in the same
    /// showing of the panel, and always in a new showing.
    #[test]
    fn the_same_picture_is_not_shown_twice_in_one_showing() {
        let _corner = super::super::perf::CORNER_TESTS.lock().unwrap_or_else(|e| e.into_inner());
        let number = || super::super::changed_painter(super::super::Place::Corner, 0).map(|(n, _)| n);
        // (A showing no press of F9 reaches in a test.)
        let session = 3_000_001;
        small(&sample()).show(session);
        let first = number().expect("shown");
        small(&sample()).show(session);
        assert_eq!(number(), Some(first));
        small(&Snapshot { fps: 35.4, ..sample() }).show(session);
        let second = number().expect("shown");
        assert!(second > first);
        small(&Snapshot { fps: 35.4, ..sample() }).show(session + 3);
        assert!(number().expect("shown") > second);
        super::super::hide_corner();
        *SHOWN.lock().unwrap() = None;
    }

    #[test]
    fn premultiplied_pixels_are_made_straight() {
        assert_eq!(straight(&[0, 0, 0, 0, 64, 32, 0, 128, 255, 255, 255, 255]), [
            [0, 0, 0, 0],
            [128, 64, 0, 128],
            [255, 255, 255, 255]
        ]);
    }

    /// The small panel over a picture of the game's kind and over the start's dark screen,
    /// where the settings place it (`super::super::pictures`).
    #[test]
    fn pictures() {
        use super::super::pictures::{SCREENS, Screen, dir};
        let Some(dir) = dir() else {
            return;
        };
        let at_30 = Snapshot { fps: 34.0, frame_ms: 29.6, low1_fps: Some(8.0), shown_fps: None };
        let at_60 = Snapshot { fps: 60.0, frame_ms: 16.7, low1_fps: Some(58.0), shown_fps: None };
        let generated = Snapshot { shown_fps: Some(120.0), ..at_60 };
        for (w, h) in SCREENS {
            for (name, s, mut screen) in [
                ("game", at_30, Screen::game(w, h)),
                ("start", at_60, Screen::start(w, h)),
                ("generated", generated, Screen::game(w, h)),
            ] {
                let shown = picture(&s, h);
                let at = super::super::panels::place((shown.0, shown.1), (w, h), (14 * h).div_ceil(941));
                screen.blend(&shown, at);
                screen.write(&dir, &format!("small-{name}-{w}x{h}.png"));
            }
        }
    }
}
