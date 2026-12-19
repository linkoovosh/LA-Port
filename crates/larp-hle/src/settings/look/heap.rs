//! LinkoArts: the window that asks to raise NVIDIA's shader heap (`super::super::heap_ask` says
//! when), a window of its own over the game in the menu's look, as the welcome window is.
//!
//! * «Поднять»: Windows asks for administrator rights and `nv-profile --mb <want>` sets it; the
//!   window waits, then says how it went (from the next start, or why not).
//! * «Не сейчас» (or Esc): shut, not asked again in this run; the second time, never again.
//!
//! The same window asks to raise Windows' GPU timeout (`super::super::tdr_ask` says when): its
//! timeout face, `tdr --delay 10` as Administrator, «Не сейчас» until the next such crash. Its
//! driver face says to update an RTX 50's old NVIDIA driver after a hang, with «Понятно» alone.

use std::sync::{Arc, Mutex};

use super::super::extra::Raised;
use super::super::heap_ask::{self, Ask};
use super::*;

/// Which face of the window.
#[derive(Debug, Clone, Default, PartialEq, Eq)]
enum Phase {
    #[default]
    Ask,
    /// Windows' prompt is up, or `nv-profile` runs.
    Busy,
    Done(Raised),
}

/// What the window keeps.
#[derive(Debug, Default)]
pub(in crate::settings) struct Heap {
    pub(in crate::settings) open: bool,
    /// Whether this run was looked at for the window already (`heap_ask::check`).
    pub(in crate::settings) checked: bool,
    /// The same for Windows' GPU timeout (`tdr_ask::check`).
    pub(in crate::settings) tdr_checked: bool,
    /// What the window asks about: the shader heap, or the GPU timeout.
    topic: Topic,
    ask: Option<Ask>,
    phase: Phase,
    /// The button the keyboard is on.
    focus: usize,
}

/// What the window asks about.
#[derive(Debug, Clone, Copy, Default, PartialEq, Eq)]
enum Topic {
    #[default]
    Heap,
    Tdr,
    /// Update the NVIDIA driver (`ask.now`: its version, `61742` for 617.42).
    Driver,
}

/// A button of the window.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
enum Button {
    Later,
    Raise,
    Close,
}

/// The buttons of `phase`, left to right; the last is the main one.
fn buttons(topic: Topic, phase: &Phase) -> Vec<Button> {
    match phase {
        Phase::Ask if topic == Topic::Driver => vec![Button::Close],
        Phase::Ask => vec![Button::Later, Button::Raise],
        Phase::Busy => Vec::new(),
        Phase::Done(_) => vec![Button::Close],
    }
}

/// Opens the window asking `ask` (the menu's own state is the caller's).
pub(in crate::settings) fn open(s: &mut State, ask: Ask) {
    open_on(s, ask, Topic::Heap);
}

/// Opens the window asking to raise Windows' GPU timeout (`ask`: seconds now and wanted).
pub(in crate::settings) fn open_tdr(s: &mut State, ask: Ask) {
    open_on(s, ask, Topic::Tdr);
}

/// Opens the window saying to update the NVIDIA driver, now `version`.
pub(in crate::settings) fn open_driver(s: &mut State, version: u32) {
    open_on(s, Ask { now: version, want: 0 }, Topic::Driver);
}

fn open_on(s: &mut State, ask: Ask, topic: Topic) {
    s.menu.note = None;
    let h = &mut s.menu.look.heap;
    h.open = true;
    h.topic = topic;
    h.ask = Some(ask);
    h.phase = Phase::Ask;
    h.focus = buttons(topic, &Phase::Ask).len().saturating_sub(1);
}

/// How the raise went, once known: whether the picture changed.
pub(in crate::settings) fn poll(s: &mut State) -> bool {
    if s.menu.look.heap.phase != Phase::Busy {
        return false;
    }
    let taken = match s.menu.look.heap.topic {
        Topic::Heap => heap_ask::take_result(),
        Topic::Tdr => super::super::tdr_ask::take_result(),
        Topic::Driver => None,
    };
    match taken {
        Some(raised) => {
            s.menu.look.heap.phase = Phase::Done(raised);
            s.menu.look.heap.focus = 0;
            true
        }
        None => false,
    }
}

/// The window's share of a press.
pub(in crate::settings) fn act_on(s: &mut State, act: u32) {
    let list = buttons(s.menu.look.heap.topic, &s.menu.look.heap.phase);
    let n = list.len();
    if n == 0 {
        // Waiting for Windows: nothing to press.
        return;
    }
    let at = s.menu.look.heap.focus.min(n - 1);
    if act & (LEFT | UP | PREV_PAGE) != 0 {
        s.menu.look.heap.focus = (at + n - 1) % n;
    } else if act & (RIGHT | DOWN | NEXT_PAGE) != 0 {
        s.menu.look.heap.focus = (at + 1) % n;
    } else if act & CONFIRM != 0 {
        press(s, list[at], false);
    } else if act & BACK != 0 {
        let ask = s.menu.look.heap.phase == Phase::Ask && s.menu.look.heap.topic != Topic::Driver;
        press(s, if ask { Button::Later } else { Button::Close }, true);
    }
}

/// `b` pressed, `back`: by Esc (the pad's B, the mouse's back) rather than the button itself.
fn press(s: &mut State, b: Button, back: bool) {
    match b {
        Button::Later => {
            match s.menu.look.heap.topic {
                Topic::Heap => {
                    heap_ask::note_answer(if back { heap_ask::Answer::Esc } else { heap_ask::Answer::NotNow });
                    heap_ask::note_refused(s);
                }
                Topic::Tdr => super::super::tdr_ask::note_refused(s),
                Topic::Driver => {}
            }
            shut(s);
        }
        Button::Raise => {
            let Some(ask) = s.menu.look.heap.ask else { return };
            s.menu.look.heap.phase = Phase::Busy;
            match s.menu.look.heap.topic {
                Topic::Heap => {
                    heap_ask::note_answer(heap_ask::Answer::Raise);
                    heap_ask::start_raise(ask.want);
                }
                Topic::Tdr => {
                    println!("settings       GPU timeout: raise");
                    super::super::tdr_ask::start_raise(ask.want);
                }
                Topic::Driver => {}
            }
        }
        Button::Close => {
            if s.menu.look.heap.topic == Topic::Driver && s.menu.look.heap.phase == Phase::Ask {
                super::super::tdr_ask::note_driver_seen(s);
            }
            shut(s);
        }
    }
}

fn shut(s: &mut State) {
    s.menu.look.heap.open = false;
    super::super::menu::close(s);
}

/// Where a button of the last picture is, for the mouse.
static HITS: Mutex<Vec<([f32; 4], usize)>> = Mutex::new(Vec::new());

/// The mouse over the window. Whether the picture changed.
pub(in crate::settings) fn mouse(s: &mut State, ev: MouseEvent) -> bool {
    let at = |x: f32, y: f32| HITS.lock().ok().and_then(|h| h.iter().rev().find(|(r, _)| x >= r[0] && x <= r[2] && y >= r[1] && y <= r[3]).map(|(_, i)| *i));
    match ev {
        MouseEvent::Back => {
            act_on(s, BACK);
            true
        }
        MouseEvent::Wheel(_) => false,
        MouseEvent::Move { x, y } => match at(x, y) {
            Some(i) if i != s.menu.look.heap.focus => {
                s.menu.look.heap.focus = i;
                true
            }
            _ => false,
        },
        MouseEvent::Click { x, y } => match at(x, y) {
            Some(i) => {
                s.menu.look.heap.focus = i;
                act_on(s, CONFIRM);
                true
            }
            None => false,
        },
    }
}

/// What the picture shows.
#[derive(Clone)]
struct HView {
    caption: String,
    title: String,
    lines: Vec<(String, Rgb)>,
    buttons: Vec<(Button, String)>,
    focus: usize,
    text: f32,
}

/// The window's words for its face.
#[cfg(test)]
fn words(phase: &Phase, ask: Ask) -> (String, Vec<(String, Rgb)>) {
    words_on(Topic::Heap, phase, ask)
}

/// The words of `topic`'s face: the heap's keys `heap.*`, the timeout's `tdr.*`.
fn words_on(topic: Topic, phase: &Phase, ask: Ask) -> (String, Vec<(String, Rgb)>) {
    let f = larp_core::i18n::format;
    if topic == Topic::Driver {
        let version = super::super::tdr_ask::version_text(ask.now);
        return (f("driver.title", &[&version]), vec![(t("driver.text").to_owned(), (0xC3, 0xC2, 0xC6))]);
    }
    let k = |key: &str| format!("{}.{key}", if topic == Topic::Tdr { "tdr" } else { "heap" });
    let title = f(&k("title"), &[&ask.now]);
    let lines = match phase {
        // The heap's text names the size wanted; the timeout's the seconds now, then wanted.
        Phase::Ask if topic == Topic::Tdr => vec![(f("tdr.text", &[&ask.now, &ask.want]), (0xC3, 0xC2, 0xC6))],
        Phase::Ask => vec![(f("heap.text", &[&ask.want]), (0xC3, 0xC2, 0xC6))],
        Phase::Busy => vec![(t("heap.busy").to_owned(), DIM)],
        Phase::Done(Raised::Done) => vec![(f(&k("done"), &[&ask.want]), OK)],
        Phase::Done(Raised::Cancelled) => vec![(f(&k("cancelled"), &[&ask.now]), WARN)],
        Phase::Done(Raised::Failed(why)) => vec![(f(&k("failed"), &[why]), WARN)],
    };
    (title, lines)
}

fn view(s: &State) -> Option<HView> {
    let h = &s.menu.look.heap;
    let ask = h.ask?;
    let (title, lines) = words_on(h.topic, &h.phase, ask);
    let list = buttons(h.topic, &h.phase);
    Some(HView {
        caption: t(match h.topic {
            Topic::Heap => "heap.caption",
            Topic::Tdr => "tdr.caption",
            Topic::Driver => "driver.caption",
        })
        .to_owned(),
        title,
        lines,
        focus: h.focus.min(list.len().saturating_sub(1)),
        buttons: list
            .into_iter()
            .map(|b| {
                let label = match b {
                    Button::Later => t("heap.later"),
                    Button::Raise => t("heap.raise"),
                    Button::Close if h.topic == Topic::Driver => t("driver.ok"),
                    Button::Close => t("heap.close"),
                };
                (b, label.to_owned())
            })
            .collect(),
        text: text_size(s).2,
    })
}

/// Shows the window as it stands.
pub(in crate::settings) fn show(s: &mut State) -> bool {
    let Some(v) = view(s) else { return false };
    if paint(&v, 320, 180).is_none() {
        return false;
    }
    larp_gpu::overlay::show_painted(Arc::new(move |w, h| paint(&v, w, h)));
    true
}

fn paint(v: &HView, w: u32, h: u32) -> Option<(u32, u32, Vec<[u8; 4]>)> {
    let ((w, h, px), hits) = paint_with_hits(v, w, h)?;
    if let Ok(mut kept) = HITS.lock() {
        *kept = hits;
    }
    Some((w, h, px))
}

fn paint_with_hits(v: &HView, w: u32, h: u32) -> Option<((u32, u32, Vec<[u8; 4]>), Vec<([f32; 4], usize)>)> {
    if w < 64 || h < 36 {
        return None;
    }
    let mut c = Canvas::new(w, h, false)?;
    // The 16:9 area in the middle, as the menu keeps it.
    let k = (w as f32 / 1920.0).min(h as f32 / 1080.0);
    let geo = Geo { k, ox: (w as f32 - 1920.0 * k) / 2.0, oy: (h as f32 - 1080.0 * k) / 2.0, text: v.text };
    // The game under the window, darkened.
    for p in c.px().chunks_exact_mut(4) {
        p.copy_from_slice(&[GROUND.2, GROUND.1, GROUND.0, 148]);
    }
    let (ww, wh) = (760.0, 420.0);
    let (x0, y0) = (geo.x((1920.0 - ww) / 2.0), geo.y((1080.0 - wh) / 2.0));
    let (x1, y1) = (x0 + geo.s(ww), y0 + geo.s(wh));
    c.round_rect(x0, y0, x1, y1, geo.s(24.0), GLASS, 1.0);
    c.round_outline(x0, y0, x1, y1, geo.s(24.0), geo.s(1.5).max(1.0), (0x3A, 0x38, 0x42), 1.0);
    let pad = geo.s(56.0);
    let (left, right) = (x0 + pad, x1 - pad);
    c.text(left, y0 + geo.s(56.0), &v.caption, (BODY_FACE, geo.px(20.0), 400), DIM);
    let title_font = (TITLE_FACE, geo.px(34.0), 600);
    let title = c.fitted(&v.title, title_font, right - left);
    c.text(left, y0 + geo.s(110.0), &title, title_font, FG);
    let small = (BODY_FACE, geo.px(22.0), 400);
    let mut y = y0 + geo.s(160.0);
    for (text, tone) in &v.lines {
        for line in c.wrap(text, small, right - left).into_iter().take(5) {
            c.text(left, y, &line, small, *tone);
            y += geo.s(30.0);
        }
    }
    // The buttons along the foot, the main one last at the right.
    let mut hits = Vec::new();
    let (bh, by) = (geo.s(56.0), y1 - geo.s(40.0) - geo.s(56.0));
    let font = (HEAD_FACE, geo.px(24.0), 600);
    let mut bx = right;
    for (i, (_, label)) in v.buttons.iter().enumerate().rev() {
        let main = i + 1 == v.buttons.len();
        let focused = i == v.focus;
        let bw = (c.width(label, font) + geo.s(56.0)).max(geo.s(if main { 180.0 } else { 140.0 }));
        let x = bx - bw;
        let fill = if main { if focused { ACCENT_HOVER } else { ACCENT } } else if focused { (0x45, 0x43, 0x4C) } else { FILL3 };
        c.round_rect(x, by, x + bw, by + bh, geo.s(12.0), fill, 1.0);
        if focused {
            c.round_outline(x - geo.s(1.0), by - geo.s(1.0), x + bw + geo.s(1.0), by + bh + geo.s(1.0), geo.s(13.0), geo.s(2.0), FOCUS, 0.75);
        }
        let lw = c.width(label, font);
        c.text(x + (bw - lw) / 2.0, by + bh / 2.0, label, font, WHITE);
        hits.push(([x, by, x + bw, by + bh], i));
        bx = x - geo.s(16.0);
    }
    let pixels: Vec<[u8; 4]> = c.px().chunks_exact(4).map(|p| [p[2], p[1], p[0], if p[3] == 0 { 255 } else { p[3] }]).collect();
    let (fw, fh) = (w as f32, h as f32);
    let hits = hits.into_iter().map(|(r, i)| ([r[0] / fw, r[1] / fh, r[2] / fw, r[3] / fh], i)).collect();
    Some(((w, h, pixels), hits))
}

#[cfg(test)]
mod tests {
    use super::*;

    const ASK: Ask = Ask { now: 512, want: 2048 };

    #[test]
    fn the_window_asks_then_waits_then_says_how_it_went() {
        assert_eq!(buttons(Topic::Heap, &Phase::Ask), [Button::Later, Button::Raise]);
        assert!(buttons(Topic::Heap, &Phase::Busy).is_empty());
        assert_eq!(buttons(Topic::Heap, &Phase::Done(Raised::Done)), [Button::Close]);
        let (title, lines) = words(&Phase::Ask, ASK);
        assert!(title.contains("512"), "{title}");
        assert!(lines[0].0.contains("2048"), "{}", lines[0].0);
        assert!(words(&Phase::Done(Raised::Done), ASK).1[0].0.contains("2048"));
        assert_eq!(words(&Phase::Done(Raised::Done), ASK).1[0].1, OK);
        assert_eq!(words(&Phase::Done(Raised::Cancelled), ASK).1[0].1, WARN);
        let failed = words(&Phase::Done(Raised::Failed("nv-profile ended with 1".into())), ASK);
        assert!(failed.1[0].0.contains("nv-profile ended with 1"));
    }

    #[test]
    fn the_timeout_face_has_its_own_words() {
        let ask = Ask { now: 2, want: 10 };
        let (title, lines) = words_on(Topic::Tdr, &Phase::Ask, ask);
        assert_eq!(title, larp_core::i18n::format("tdr.title", &[&2]));
        assert_eq!(lines[0].0, larp_core::i18n::format("tdr.text", &[&2, &10]));
        assert_eq!(words_on(Topic::Tdr, &Phase::Done(Raised::Done), ask).1[0].0, larp_core::i18n::format("tdr.done", &[&10]));
        let v = HView { caption: t("tdr.caption").to_owned(), title, lines, buttons: vec![(Button::Later, "x".into()), (Button::Raise, "y".into())], focus: 1, text: 1.0 };
        assert!(paint_with_hits(&v, 1920, 1080).is_some());
    }

    #[test]
    fn the_driver_face_says_to_update_with_one_button() {
        assert_eq!(buttons(Topic::Driver, &Phase::Ask), [Button::Close]);
        let (title, lines) = words_on(Topic::Driver, &Phase::Ask, Ask { now: 61742, want: 0 });
        assert_eq!(title, larp_core::i18n::format("driver.title", &[&"617.42"]));
        assert_eq!(lines[0].0, t("driver.text"));
        let v = HView { caption: t("driver.caption").to_owned(), title, lines, buttons: vec![(Button::Close, t("driver.ok").to_owned())], focus: 0, text: 1.0 };
        assert!(paint_with_hits(&v, 1920, 1080).is_some());
    }
}
