//! LinkoArts: how much of the PC the D3D12 runtime's "D3D Background Thread"s take: the driver
//! compiling the shaders of made pipelines again, in the background. A profile of 0.49.1's first
//! start in the world (cpu-unhobble, 20.12) found them at 47.5% of all the time on the processor,
//! about five of six cores, for minutes after the pipelines were made; a warm start's around one.
//! A line every 30 s while they take a tenth of a core or more, so a player's log says when the
//! frames are slow because of them and when they stop.

use std::sync::Mutex;
use std::time::{Duration, Instant};

/// The start of their description: the runtime numbers them ("D3D Background Thread 4").
const NAME: &str = "D3D Background Thread";

/// Whether a thread's description is one of theirs.
fn is_theirs(description: &str) -> bool {
    description.starts_with(NAME)
}

/// How often their time is read and, when it is worth it, said.
const EVERY: Duration = Duration::from_secs(30);

/// Under this share of one core over [`EVERY`], nothing is said.
const QUIET: f64 = 0.10;

struct State {
    at: Instant,
    /// Each thread's id and its time on the processor (100 ns units) at the last reading.
    seen: Vec<(u32, u64)>,
    said_any: bool,
}

static STATE: Mutex<Option<State>> = Mutex::new(None);

/// Called once a second from the host; reads the threads every [`EVERY`].
pub(crate) fn second() {
    let mut state = STATE.lock().unwrap_or_else(|e| e.into_inner());
    let now = Instant::now();
    let Some(last) = state.as_mut() else {
        *state = Some(State { at: now, seen: read(), said_any: false });
        return;
    };
    let span = now.duration_since(last.at);
    if span < EVERY {
        return;
    }
    let seen = read();
    let (threads, busy) = busy_since(&last.seen, &seen);
    let cores = busy as f64 / (span.as_nanos() as f64 / 100.0);
    if cores >= QUIET {
        let logical = std::thread::available_parallelism().map_or(1, |n| n.get());
        tracing::info!(
            threads,
            cores = format_args!("{cores:.2}"),
            of_the_pc = format_args!("{:.0}%", 100.0 * cores / logical as f64),
            seconds = span.as_secs(),
            "D3D Background Thread: the driver compiling shaders again in the background took {cores:.2} cores \
             ({:.0}% of the PC) over the last {} s",
            100.0 * cores / logical as f64,
            span.as_secs()
        );
        last.said_any = true;
    } else if last.said_any {
        tracing::info!("D3D Background Thread: quiet again (under a tenth of a core over the last {} s)", span.as_secs());
        last.said_any = false;
    }
    last.at = now;
    last.seen = seen;
}

/// The threads seen in both readings, and their time on the processor between them; a thread
/// new in the second reading counts from 0 (it began after the first).
fn busy_since(before: &[(u32, u64)], after: &[(u32, u64)]) -> (usize, u64) {
    let busy = after
        .iter()
        .map(|&(id, total)| {
            let was = before.iter().find(|&&(b, _)| b == id).map_or(0, |&(_, t)| t);
            total.saturating_sub(was)
        })
        .sum();
    (after.len(), busy)
}

/// This process's threads named [`NAME`], each with its kernel and user time (100 ns units).
#[cfg(windows)]
fn read() -> Vec<(u32, u64)> {
    use windows_sys::Win32::Foundation::{CloseHandle, FILETIME, INVALID_HANDLE_VALUE, LocalFree};
    use windows_sys::Win32::System::Diagnostics::ToolHelp::{
        CreateToolhelp32Snapshot, TH32CS_SNAPTHREAD, THREADENTRY32, Thread32First, Thread32Next,
    };
    use windows_sys::Win32::System::Threading::{
        GetCurrentProcessId, GetThreadDescription, GetThreadTimes, OpenThread, THREAD_QUERY_LIMITED_INFORMATION,
    };
    let filetime = |t: FILETIME| (u64::from(t.dwHighDateTime) << 32) | u64::from(t.dwLowDateTime);
    let mut found = Vec::new();
    // SAFETY: plain queries of this process's own threads; every handle is closed, the
    // description's buffer is the system's and freed with LocalFree as its documentation says.
    unsafe {
        let me = GetCurrentProcessId();
        let snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
        if snapshot == INVALID_HANDLE_VALUE {
            return found;
        }
        let mut entry: THREADENTRY32 = std::mem::zeroed();
        entry.dwSize = std::mem::size_of::<THREADENTRY32>() as u32;
        let mut more = Thread32First(snapshot, &mut entry) != 0;
        while more {
            if entry.th32OwnerProcessID == me {
                let thread = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, 0, entry.th32ThreadID);
                if !thread.is_null() {
                    let mut text: *mut u16 = std::ptr::null_mut();
                    if GetThreadDescription(thread, &mut text) >= 0 && !text.is_null() {
                        let len = (0..).take_while(|&i| *text.add(i) != 0).count();
                        let name = String::from_utf16_lossy(std::slice::from_raw_parts(text, len));
                        LocalFree(text.cast());
                        if is_theirs(&name) {
                            let zero = FILETIME { dwLowDateTime: 0, dwHighDateTime: 0 };
                            let (mut made, mut ended, mut kernel, mut user) = (zero, zero, zero, zero);
                            if GetThreadTimes(thread, &mut made, &mut ended, &mut kernel, &mut user) != 0 {
                                found.push((entry.th32ThreadID, filetime(kernel) + filetime(user)));
                            }
                        }
                    }
                    CloseHandle(thread);
                }
            }
            more = Thread32Next(snapshot, &mut entry) != 0;
        }
        CloseHandle(snapshot);
    }
    found
}

#[cfg(not(windows))]
fn read() -> Vec<(u32, u64)> {
    Vec::new()
}

#[cfg(test)]
mod tests {
    use super::busy_since;

    #[test]
    fn the_time_counted_is_each_threads_growth_and_a_new_thread_counts_from_nothing() {
        let before = [(1, 1_000), (2, 5_000)];
        let after = [(1, 4_000), (2, 5_000), (3, 700)];
        assert_eq!(busy_since(&before, &after), (3, 3_000 + 0 + 700));
        // A thread gone since: not counted; none at all: nothing.
        assert_eq!(busy_since(&before, &[(2, 6_000)]), (1, 1_000));
        assert_eq!(busy_since(&[], &[]), (0, 0));
    }

    #[test]
    fn the_runtimes_numbered_threads_are_theirs() {
        assert!(super::is_theirs("D3D Background Thread 4"));
        assert!(super::is_theirs("D3D Background Thread"));
        assert!(!super::is_theirs("larp-list-0"));
        assert!(!super::is_theirs(""));
    }

    #[test]
    fn this_process_threads_are_read_without_failing() {
        // The test process has no D3D threads: an empty list, and no panic on the way.
        assert!(super::read().iter().all(|&(_, t)| t < u64::MAX));
    }
}
