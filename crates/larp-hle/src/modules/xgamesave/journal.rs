//! The title's saves in the log: a line when an attempt begins (the first
//! container opened, or the room asked for, after a quiet of [`APART`]), so
//! that an attempt the title shows its failure in without going further is
//! still seen; a line for a container written or deleted (its name, the
//! bytes written, the result and how long it took, with the containers the
//! title opened for it and whether it asked how much room is left); and a
//! line for an attempt that wrote nothing (what it opened and whether it
//! asked for room), said when the next one begins. The title saves about once
//! a minute, so this stays two lines a minute; each further container opened
//! is not a line of its own (an autosave opens four).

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
        let line = match self.room_asked {
            Some(asked) => Some(format!(
                "game saves: the title asked how much room is left {:.1} s ago and wrote nothing (opened {})",
                now.saturating_duration_since(asked).as_secs_f32(),
                self.opened_list()
            )),
            // Opened and given up before asking for room: a read, or an attempt the title
            // failed before it reached the platform's room and writes.
            None if !self.opened.is_empty() => Some(format!(
                "game saves: the title opened {} and wrote nothing (no room asked)",
                self.opened_list()
            )),
            None => None,
        };
        *self = Self::default();
        line
    }

    /// The line an attempt begins with, when `what` is its first step.
    fn begun(&self, what: &str) -> Option<String> {
        self.last
            .is_none()
            .then(|| format!("game saves: an attempt begins: {what}"))
    }

    fn opened_list(&self) -> String {
        if self.opened.is_empty() {
            "none".to_owned()
        } else {
            self.opened.join(", ")
        }
    }

    /// The title opened a container.
    pub(super) fn opened(&mut self, name: &str, now: Instant) -> Vec<String> {
        let mut lines: Vec<String> = self.close_stale(now).into_iter().collect();
        lines.extend(self.begun(&format!("opened {name}")));
        if !self.opened.iter().any(|n| n == name) {
            self.opened.push(name.to_owned());
        }
        self.last = Some(now);
        lines
    }

    /// The title asked how much room is left.
    pub(super) fn room_asked(&mut self, now: Instant) -> Vec<String> {
        let mut lines: Vec<String> = self.close_stale(now).into_iter().collect();
        lines.extend(self.begun("asked how much room is left"));
        self.room_asked = Some(now);
        self.last = Some(now);
        lines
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
        // The attempt's first step is a line; the others are not.
        assert_eq!(
            j.opened("Player", t0),
            ["game saves: an attempt begins: opened Player"]
        );
        for (i, name) in ["SARC0015", "SettingsProfileSettings"].iter().enumerate() {
            assert!(
                j.opened(name, t0 + Duration::from_millis(1 + i as u64))
                    .is_empty()
            );
        }
        assert!(j.room_asked(t0 + Duration::from_millis(100)).is_empty());
        // The container the update goes to is opened once more just before it.
        assert!(
            j.opened("SARC0015", t0 + Duration::from_millis(500))
                .is_empty()
        );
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
        assert_eq!(j.opened("Player", t0).len(), 1);
        assert!(j.opened("SARC0015", t0).is_empty());
        assert!(j.room_asked(t0 + Duration::from_millis(80)).is_empty());
        // Nothing written; the next attempt opens a container 60 s later.
        let next = t0 + Duration::from_secs(60) + Duration::from_millis(80);
        assert_eq!(
            j.opened("Player", next),
            [
                "game saves: the title asked how much room is left 60.0 s ago and wrote nothing (opened Player, SARC0015)",
                "game saves: an attempt begins: opened Player",
            ]
        );
        assert_eq!(j.opened, ["Player"]);
    }

    /// An attempt the title gives up before asking for room (it shows its failure without
    /// going further, or only read): what it opened is said when the next one begins, and its
    /// beginning was said at once, so a game paused on the failure still shows it.
    #[test]
    fn an_attempt_given_up_before_asking_for_room_is_said_too() {
        let t0 = Instant::now();
        let mut j = Journal::default();
        assert_eq!(
            j.opened("Player", t0),
            ["game saves: an attempt begins: opened Player"]
        );
        assert!(j.opened("SARC0015", t0).is_empty());
        assert_eq!(
            j.opened("Player", t0 + Duration::from_secs(60)),
            [
                "game saves: the title opened Player, SARC0015 and wrote nothing (no room asked)",
                "game saves: an attempt begins: opened Player",
            ]
        );
        assert_eq!(j.opened, ["Player"]);
        // Within the same attempt (under 5 s apart): no line.
        assert!(
            j.opened("SARC0015", t0 + Duration::from_secs(62))
                .is_empty()
        );
        // An attempt that begins with the room asked says so.
        let later = t0 + Duration::from_secs(120);
        assert_eq!(
            j.room_asked(later),
            [
                "game saves: the title opened Player, SARC0015 and wrote nothing (no room asked)",
                "game saves: an attempt begins: asked how much room is left",
            ]
        );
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
