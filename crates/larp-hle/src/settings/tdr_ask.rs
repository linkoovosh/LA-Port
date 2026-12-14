//! LinkoArts: Windows' GPU timeout (`TdrDelay`) asked to be raised in the game, in the shader
//! heap's window (`look::heap`, its timeout face), when the run before lost the GPU with the
//! timeout short (`larp_gpu::lastrun`).
//!
//! Players' reports of 14 Dec 2026: of three device-removed crashes on 0.48.16 two had Windows'
//! default of 2 s, and the build said so in the log only. The launcher's crash window has the
//! button since 0.7.11, but an old launcher, or that window shut, never asks. So the build asks:
//! once a run, after a run that lost the GPU with the timeout under 10 s, while it is still under;
//! «Не сейчас» and it is not asked again until another such crash (the crash's run is kept in the
//! menu's own file). «Поднять»: Windows asks for administrator rights and `tdr --delay 10` sets it,
//! from the next start of Windows. `LARP_NO_ADVISOR=1` silences it with the start's other advice.

use std::sync::Mutex;

use larp_gpu::lastrun::Outcome;

use super::extra::{self, Raised};
use super::heap_ask::Ask;
use super::{State, menu};

/// The menu file's key: the start (unix seconds) of the crashed run whose question was refused.
pub(super) const DECLINED_KEY: &str = "tdr_ask_declined";

/// The timeout asked for, seconds.
pub(super) const ROOMY: u32 = larp_gpu::tdr::ROOMY_DELAY;

/// Whether to ask, and what: `previous` the run before as its file says, `delay` the timeout now
/// (`None`: Windows' 2 s), `declined` the crashed run whose question was refused.
pub(super) fn due(previous: Option<Outcome>, delay: Option<u32>, declined: Option<u64>) -> Option<Ask> {
    let p = previous.filter(Outcome::lost_with_short_tdr)?;
    let now = delay.unwrap_or(2);
    (now < ROOMY && declined != Some(p.started)).then_some(Ask { now, want: ROOMY })
}

fn declined(s: &State) -> Option<u64> {
    menu::value(s, DECLINED_KEY).and_then(|v| v.trim().parse().ok())
}

/// «Не сейчас» (or Esc): not asked again until another crash with the timeout short.
pub(super) fn note_refused(s: &mut State) {
    let Some(p) = larp_gpu::lastrun::previous() else { return };
    menu::set_value(s, DECLINED_KEY, Some(&p.started.to_string()));
    println!("settings       GPU timeout: not now (asked again after the next such crash)");
}

/// What the window is to ask now, once a run (later calls answer none).
pub(super) fn check(s: &mut State) -> Option<Ask> {
    if std::mem::replace(&mut s.menu.look.heap.tdr_checked, true) {
        return None;
    }
    if crate::on_wine() || std::env::var("LARP_NO_ADVISOR").is_ok_and(|v| v.trim() == "1") {
        return None;
    }
    let ask = due(larp_gpu::lastrun::previous(), larp_gpu::tdr::read_values()[1], declined(s));
    if let Some(a) = ask {
        println!(
            "settings       GPU timeout (TdrDelay): {} s and the last run lost the GPU with it: asked in the game to raise it to {} s",
            a.now, a.want
        );
    }
    ask
}

/// How the raise asked from the window went, once it is known.
static RESULT: Mutex<Option<Raised>> = Mutex::new(None);

/// Asks Windows for the raise off the game's threads (the prompt waits for the player).
pub(super) fn start_raise(seconds: u32) {
    *RESULT.lock().unwrap_or_else(|e| e.into_inner()) = None;
    std::thread::spawn(move || {
        let raised = extra::raise_tdr(seconds);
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

    fn lost(short_tdr: bool, started: u64) -> Option<Outcome> {
        Some(Outcome { started, in_world: true, removed: true, building: false, short_tdr })
    }

    #[test]
    fn asked_after_a_crash_with_the_timeout_short_until_refused_for_that_crash() {
        // Windows' default (2 s), the run before lost the GPU with it: asked.
        assert_eq!(due(lost(true, 100), None, None), Some(Ask { now: 2, want: ROOMY }));
        assert_eq!(due(lost(true, 100), Some(5), None), Some(Ask { now: 5, want: ROOMY }));
        // Raised already (by the launcher's button, or this window and a restart): not.
        assert_eq!(due(lost(true, 100), Some(10), None), None);
        // A crash with the timeout roomy, a clean run, no file: not.
        assert_eq!(due(lost(false, 100), None, None), None);
        assert_eq!(due(Some(Outcome { removed: false, short_tdr: true, ..Outcome::default() }), None, None), None);
        assert_eq!(due(None, None, None), None);
        // «Не сейчас» for this crash: not again; the next such crash: asked again.
        assert_eq!(due(lost(true, 100), None, Some(100)), None);
        assert_eq!(due(lost(true, 200), None, Some(100)), Some(Ask { now: 2, want: ROOMY }));
    }
}
