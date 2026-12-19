//! The title's saves in the log, one line each: a container written or
//! deleted (its name, the bytes written, the result and how long it took,
//! with the containers the title opened for it and whether it asked how
//! much room is left), and an attempt the title gave up (containers opened
//! and the room asked for, then nothing written). The title saves about once
//! a minute, so this stays a line a minute; opening a container is not a
//! line of its own (an autosave opens four).

use std::sync::Mutex;
use std::time::{Duration, Instant};

use super::HRESULT;

/// Activity this far apart is another attempt.
const APART: Duration = Duration::from_secs(5);

#[derive(Default)]
pub(super) struct Journal {
    /// The containers opened in this attempt, each once, in order.
    opened: Vec<String>,
    /// When the title asked how much room is left in this attempt.
    room_asked: Option<Instant>,
    /// The attempt's last activity.
    last: Option<Instant>,
}

impl Journal {
    /// A line for an attempt that ended without a write, when `now` starts a
    /// new one; the attempt is then forgotten.
    fn close_stale(&mut self, now: Instant) -> Option<String> {
        let stale = self
            .last
            .is_some_and(|at| now.saturating_duration_since(at) >= APART);
        if !stale {
            return None;
        }
        let line = self.room_asked.map(|asked| {
            format!(
                "game saves: the title asked how much room is left {:.1} s ago and wrote nothing (opened {})",
                now.saturating_duration_since(asked).as_secs_f32(),
                self.opened_list()
            )
        });
        *self = Self::default();
        line
    }

    fn opened_list(&self) -> String {
        if self.opened.is_empty() {
            "none".to_owned()
        } else {
            self.opened.join(", ")
        }
    }

    /// The title opened a container.
    pub(super) fn opened(&mut self, name: &str, now: Instant) -> Option<String> {
        let line = self.close_stale(now);
        if !self.opened.iter().any(|n| n == name) {
            self.opened.push(name.to_owned());
        }
        self.last = Some(now);
        line
    }

    /// The title asked how much room is left.
    pub(super) fn room_asked(&mut self, now: Instant) -> Option<String> {
        let line = self.close_stale(now);
        self.room_asked = Some(now);
        self.last = Some(now);
        line
    }

    /// An update of `name` came back with `hr` after `took`, `bytes` written.
    pub(super) fn written(
        &mut self,
        name: &str,
        bytes: usize,
        hr: HRESULT,
        took: Duration,
        now: Instant,
    ) -> Vec<String> {
        let mut lines: Vec<String> = self.close_stale(now).into_iter().collect();
        lines.push(format!(
            "game saves: {name} written, {bytes} bytes in {} ms: hr=0x{:08X} (opened {}; room asked: {})",
            took.as_millis(),
            hr as u32,
            self.opened_list(),
            if self.room_asked.is_some() { "yes" } else { "no" }
        ));
        *self = Self::default();
        lines
    }

    /// The title deleted a container, with `hr`.
    pub(super) fn deleted(&mut self, name: &str, hr: HRESULT, now: Instant) -> Vec<String> {
        let mut lines: Vec<String> = self.close_stale(now).into_iter().collect();
        lines.push(format!(
            "game saves: {name} deleted: hr=0x{:08X}",
            hr as u32
        ));
        self.last = Some(now);
        lines
    }
}

static JOURNAL: Mutex<Option<Journal>> = Mutex::new(None);

/// Runs `f` on the process's journal and logs the lines it returns.
pub(super) fn note<L: IntoIterator<Item = String>>(f: impl FnOnce(&mut Journal, Instant) -> L) {
    let lines: Vec<String> = {
        let mut guard = JOURNAL.lock().unwrap_or_else(|e| e.into_inner());
        f(guard.get_or_insert_with(Journal::default), Instant::now())
            .into_iter()
            .collect()
    };
    for line in lines {
        tracing::info!("{line}");
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn an_autosave_is_one_line_with_what_was_opened_and_asked() {
        let t0 = Instant::now();
        let mut j = Journal::default();
        for (i, name) in ["Player", "SARC0015", "SettingsProfileSettings"]
            .iter()
            .enumerate()
        {
            assert_eq!(j.opened(name, t0 + Duration::from_millis(i as u64)), None);
        }
        assert_eq!(j.room_asked(t0 + Duration::from_millis(100)), None);
        // The container the update goes to is opened once more just before it.
        assert_eq!(j.opened("SARC0015", t0 + Duration::from_millis(500)), None);
        let lines = j.written(
            "SARC0015",
            643_040,
            0,
            Duration::from_millis(32),
            t0 + Duration::from_millis(540),
        );
        assert_eq!(
            lines,
            [
                "game saves: SARC0015 written, 643040 bytes in 32 ms: hr=0x00000000 \
              (opened Player, SARC0015, SettingsProfileSettings; room asked: yes)"
            ]
        );
        // The next attempt starts from nothing.
        assert!(j.opened.is_empty() && j.room_asked.is_none());
    }

    #[test]
    fn a_failed_write_says_its_result() {
        let t0 = Instant::now();
        let mut j = Journal::default();
        let lines = j.written(
            "SARC0015",
            10,
            0x8083_0006_u32 as i32,
            Duration::from_millis(3),
            t0,
        );
        assert_eq!(
            lines,
            [
                "game saves: SARC0015 written, 10 bytes in 3 ms: hr=0x80830006 (opened none; room asked: no)"
            ]
        );
    }

    #[test]
    fn an_attempt_that_asked_for_room_and_wrote_nothing_is_said_when_the_next_one_starts() {
        let t0 = Instant::now();
        let mut j = Journal::default();
        assert_eq!(j.opened("Player", t0), None);
        assert_eq!(j.opened("SARC0015", t0), None);
        assert_eq!(j.room_asked(t0 + Duration::from_millis(80)), None);
        // Nothing written; the next attempt opens a container 60 s later.
        let next = t0 + Duration::from_secs(60) + Duration::from_millis(80);
        assert_eq!(
            j.opened("Player", next),
            Some("game saves: the title asked how much room is left 60.0 s ago and wrote nothing (opened Player, SARC0015)".to_owned())
        );
        assert_eq!(j.opened, ["Player"]);
    }

    #[test]
    fn containers_opened_only_to_read_are_no_line() {
        let t0 = Instant::now();
        let mut j = Journal::default();
        assert_eq!(j.opened("Player", t0), None);
        assert_eq!(j.opened("SARC0015", t0), None);
        // A minute later the autosave starts: the reads asked for no room, so nothing is said.
        assert_eq!(j.opened("Player", t0 + Duration::from_secs(60)), None);
        assert_eq!(j.opened, ["Player"]);
    }

    #[test]
    fn a_delete_is_one_line() {
        let mut j = Journal::default();
        assert_eq!(
            j.deleted("SARC0001", 0, Instant::now()),
            ["game saves: SARC0001 deleted: hr=0x00000000"]
        );
    }
}
