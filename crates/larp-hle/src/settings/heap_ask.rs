//! LinkoArts: NVIDIA's shader heap asked for in the game, in a window of its own
//! (`look::heap`), when it is below what the card wants.
//!
//! The driver's 512 MiB is the device-removed crashes' size: in the players' reports since 0.48.8
//! 21 of them on 512 MiB in 10 sessions, against 21 in 130 on 1024 and 10 in 173 on 2048, and 20
//! of the 21 with a launcher before 0.8.1, which does not ask for the heap again (its own update
//! does not reach every player; the build's does). So the build asks too: once a run, while the
//! heap is below 2048 MiB (1024 on a card under 12 GB, as the launcher has it), on NVIDIA; «Не
//! сейчас» twice and it is not asked again (the count is kept in the menu's own file beside
//! `settings.ini`). A heap the launcher raised before the start is read raised, so the window does
//! not follow the launcher's own question. `LARP_NO_ADVISOR=1` silences it with the start's other
//! advice.

use std::sync::Mutex;

use larp_gpu::hwinfo::Vendor;

use super::extra::{self, Raised};
use super::{State, menu};

/// The menu file's count of «Не сейчас».
pub(super) const REFUSED_KEY: &str = "heap_ask_refused";

/// After this many «Не сейчас» the heap is not asked for again.
const MAX_REFUSALS: u32 = 2;

/// The heap a card wants: 2048 MiB from 12 GB of video memory (11.5 as Windows counts), 1024 below,
/// as the launcher asks for it (`src/lib/nv-heap.ts` `heapFor`).
pub(super) fn want_for(vram_mb: u64) -> u32 {
    if vram_mb as f64 / 1024.0 >= 11.5 { 2048 } else { 1024 }
}

/// What the window asks: the heap now and the one to raise it to.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(super) struct Ask {
    pub(super) now: u32,
    pub(super) want: u32,
}

/// Whether to ask, and what. `heap` is the heap read at the start (`None`: not read, no NVIDIA
/// driver; `Some(None)`: the driver's default, 512), `raised_now` a raise asked in this run (the
/// menu's row or this window), `refused` the «Не сейчас» kept.
pub(super) fn due(nvidia: bool, heap: Option<Option<u32>>, raised_now: Option<u32>, vram_mb: u64, refused: u32) -> Option<Ask> {
    if !nvidia || refused >= MAX_REFUSALS || raised_now.is_some() {
        return None;
    }
    let now = heap?.unwrap_or(512);
    let want = want_for(vram_mb);
    (now < want).then_some(Ask { now, want })
}

/// The «Не сейчас» kept.
pub(super) fn refused(s: &State) -> u32 {
    menu::value(s, REFUSED_KEY).and_then(|v| v.trim().parse().ok()).unwrap_or(0)
}

/// One more «Не сейчас», kept.
pub(super) fn note_refused(s: &mut State) {
    let n = refused(s).saturating_add(1);
    menu::set_value(s, REFUSED_KEY, Some(&n.to_string()));
    println!("settings       shader heap: not now ({n} of {MAX_REFUSALS})");
}

/// What the player answered the window. Players' reports of 14 Dec 2026 had the question in the
/// log and nothing after it: the answer goes in the log too.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(super) enum Answer {
    Raise,
    NotNow,
    /// Esc, the pad's B or the mouse's back.
    Esc,
}

/// The log's line for an answer.
pub(super) fn answer_line(a: Answer) -> &'static str {
    match a {
        Answer::Raise => "heap ask: raise",
        Answer::NotNow => "heap ask: not now",
        Answer::Esc => "heap ask: esc",
    }
}

/// The answer, in the log.
pub(super) fn note_answer(a: Answer) {
    println!("settings       {}", answer_line(a));
}

/// What the window is to ask now, once a run (later calls answer none).
pub(super) fn check(s: &mut State) -> Option<Ask> {
    if std::mem::replace(&mut s.menu.look.heap.checked, true) {
        return None;
    }
    if crate::on_wine() || std::env::var("LARP_NO_ADVISOR").is_ok_and(|v| v.trim() == "1") {
        return None;
    }
    let hw = super::recommend::hardware();
    let ask = due(hw.vendor == Vendor::Nvidia, extra::heap(), extra::asked(), hw.vram_mb, refused(s));
    if let Some(a) = ask {
        println!("settings       shader heap: {} MiB, below the {} MiB this card wants: asked in the game", a.now, a.want);
    }
    ask
}

/// How the raise asked from the window went, once it is known.
static RESULT: Mutex<Option<Raised>> = Mutex::new(None);

/// Asks Windows for the raise off the game's threads (the prompt waits for the player).
pub(super) fn start_raise(mb: u32) {
    *RESULT.lock().unwrap_or_else(|e| e.into_inner()) = None;
    std::thread::spawn(move || {
        let raised = extra::raise_heap(mb);
        *RESULT.lock().unwrap_or_else(|e| e.into_inner()) = Some(raised);
    });
}

/// How the raise went, if it is known now (taken once).
pub(super) fn take_result() -> Option<Raised> {
    RESULT.lock().unwrap_or_else(|e| e.into_inner()).take()
}

#[cfg(test)]
mod tests {
    use super::*;

    const GB8: u64 = 8188;
    const GB12: u64 = 12282;
    const GB16: u64 = 16376;

    #[test]
    fn the_heap_a_card_wants_is_the_launchers() {
        assert_eq!(want_for(GB8), 1024);
        assert_eq!(want_for(11_264), 1024, "11 GB is under 11.5 as the launcher counts");
        assert_eq!(want_for(11_776), 2048);
        assert_eq!(want_for(GB12), 2048);
        assert_eq!(want_for(GB16), 2048);
    }

    #[test]
    fn a_heap_below_the_cards_is_asked_for_on_nvidia() {
        // The driver's default 512, on any card.
        assert_eq!(due(true, Some(None), None, GB8, 0), Some(Ask { now: 512, want: 1024 }));
        assert_eq!(due(true, Some(None), None, GB12, 0), Some(Ask { now: 512, want: 2048 }));
        assert_eq!(due(true, Some(Some(512)), None, GB12, 1), Some(Ask { now: 512, want: 2048 }));
        // 1024 on a 12 GB card is still below its 2048; on an 8 GB card it is what it wants.
        assert_eq!(due(true, Some(Some(1024)), None, GB12, 0), Some(Ask { now: 1024, want: 2048 }));
        assert_eq!(due(true, Some(Some(1024)), None, GB8, 0), None);
        assert_eq!(due(true, Some(Some(2048)), None, GB16, 0), None);
    }

    #[test]
    fn the_answer_is_said_in_the_log() {
        assert_eq!(answer_line(Answer::Raise), "heap ask: raise");
        assert_eq!(answer_line(Answer::NotNow), "heap ask: not now");
        assert_eq!(answer_line(Answer::Esc), "heap ask: esc");
    }

    #[test]
    fn it_is_not_asked_after_two_refusals_a_raise_or_off_nvidia() {
        assert_eq!(due(true, Some(None), None, GB12, 2), None);
        assert_eq!(due(true, Some(None), None, GB12, 7), None);
        // Raised in this run already (the menu's row, or this window): from the next start.
        assert_eq!(due(true, Some(None), Some(2048), GB12, 0), None);
        // No NVIDIA card, or no driver to read the heap from.
        assert_eq!(due(false, Some(None), None, GB12, 0), None);
        assert_eq!(due(true, None, None, GB12, 0), None);
    }
}
