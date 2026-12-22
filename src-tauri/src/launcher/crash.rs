//! What LinkoArts build's crash was, read from the runner's exit code and the last lines of its
//! output, so the window can say at once what to do (the advice texts are the window's,
//! `crash.<kind>` in its messages; they follow the build's own list of error codes). Nothing is
//! changed or repaired here.

use serde::Serialize;

/// A start of the game that ended badly, as the window shows it.
#[derive(Clone, Debug, PartialEq, Eq, Serialize)]
pub(crate) struct Crash {
    /// The exit code as the runner's status names it ("0x887a0005", "1", "78"); none when the
    /// program could not be started at all.
    pub code: Option<String>,
    /// What it was: a fixed word the window has the advice for (see [`read`]).
    pub kind: &'static str,
    /// What the log names of it: the runner's `Error:` line, or the address the game stopped at.
    pub detail: Option<String>,
    /// The NVIDIA driver's shader heap at its 512 MiB, as the build said at the start.
    pub small_heap: bool,
    /// The GPU was reset by Windows' short timeout (`TdrDelay`, 2 s by default), as the build
    /// said after the removal: a frame or a pipeline build slower than that.
    pub short_tdr: bool,
    /// The GPU was lost before the game showed a frame (no frame-rate line in the whole start).
    pub before_first_frame: bool,
    /// The mods the build loaded at the start, by its names (`ViceMon`, `Kerosene`), but the
    /// plugin host (ViceHook) that loads the others.
    pub mods: Vec<String>,
    /// The launcher turned ViceMon off for the next start (vicemon_guard.rs).
    pub vicemon_off: bool,
    /// ViceMon was off by the launcher and the GPU was lost as early again: not ViceMon's.
    pub vicemon_not_cause: bool,
}

/// Places in the game's image (`+0x…` in the runner's crash lines) the list of error codes names.
const FILE_PLACES: &[&str] = &["3e42541", "2237178", "2237320", "1ce6e13", "29defb1"];
const WATCHDOG_PLACES: &[&str] = &["2215c35", "23cf683"];
const RESOLUTION_PLACES: &[&str] = &["247af2d"];
const DLAA_PLACES: &[&str] = &["2219650"];
/// The title's own stop when its streamed memory is full (`0x80000003`): a pool the build held
/// to its budget refused the title, near a busy street, a clothes shop, the map or the menu
/// (MurCHAT reports of 10 Dec on 8 GB cards; lavskki's 11 Dec).
const STREAM_PLACES: &[&str] = &["2279daa"];

/// The last lines a refused hand-out of streamed memory counts in, for a `0x80000003` without a
/// known place.
const STREAM_LOOK_LINES: usize = 60;

/// Reads that failed for a gone disk before a crash: more than a stray one.
const DAMAGED_READS: usize = 5;

/// Reads of the game's packed files rejected as damaged (zlib: invalid data) before a crash.
/// A player's two crashes of 12 Dec each had exactly 4 such reads and were shown as unknown.
const CORRUPT_READS: usize = 3;

/// The last `keep` lines of a start's log, for reading a crash and for its report, with each
/// run of lines that differ only in their time folded into one, marked with how many there were.
/// After a GPU loss the build says the same warning a hundred times in a few milliseconds
/// ("no upload buffer"), which pushed everything before the loss out of the last 400 lines (the
/// reports of 11 Dec 2026 had nothing from before it).
pub(crate) fn tail(log: &[String], keep: usize) -> Vec<String> {
    let mut kept: Vec<(String, &String, usize)> = Vec::new();
    for line in log.iter().rev() {
        // The build colours its lines: the time is found after the colour codes are taken out
        // (with them, a report of 11 Dec still held 197 lines of one warning).
        let key = without_time(&crate::report::plain(line)).to_owned();
        match kept.last_mut() {
            Some((last, _, count)) if *last == key => *count += 1,
            _ => {
                if kept.len() == keep {
                    break;
                }
                kept.push((key, line, 1));
            }
        }
    }
    kept.into_iter()
        .rev()
        .map(|(_, line, count)| {
            if count > 1 {
                format!("{line} [x{count}]")
            } else {
                line.clone()
            }
        })
        .collect()
}

/// A log line without the time it starts with (`2026-12-11T00:10:41.802443Z  WARN …` → `WARN …`).
fn without_time(line: &str) -> &str {
    let trimmed = line.trim_start();
    match trimmed.split_once(' ') {
        Some((first, rest))
            if first.len() >= 20 && first.starts_with("20") && first.ends_with('Z') =>
        {
            rest.trim_start()
        }
        _ => trimmed,
    }
}

/// The exit code in a failed start's message (`"…" ended with exit code: 0x887a0005`).
fn exit_code(error: &str) -> Option<String> {
    let rest = &error[error.find("exit code: ")? + "exit code: ".len()..];
    let code: String = rest
        .chars()
        .take_while(|c| c.is_ascii_alphanumeric() || *c == '-')
        .collect();
    (!code.is_empty()).then(|| code.to_ascii_lowercase())
}

/// What Windows said when it did not start the build's program at all (the launcher's `could not
/// start "C:\\…\\LinkoArts-VI.exe": Access is denied. (os error 5)`), with the program's file name
/// and not its folder (`LinkoArts-VI.exe: Access is denied. (os error 5)`); any other failed start
/// without an exit code as it is. Cut to a readable length.
fn no_start_reason(error: &str) -> String {
    let text = match error
        .strip_prefix("could not start ")
        .and_then(|rest| rest.rsplit_once("\": "))
    {
        Some((program, reason)) => {
            let file = program
                .trim_start_matches('"')
                .rsplit(['\\', '/'])
                .next()
                .unwrap_or_default();
            format!("{file}: {}", reason.trim())
        }
        None => error.trim().to_owned(),
    };
    let mut out: String = text.chars().take(400).collect();
    if text.chars().count() > 400 {
        out.push('…');
    }
    out
}

/// A start Windows' application control refused: Smart App Control of Windows 11 blocks a
/// program without a signature ("An Application Control policy has blocked this file", os error
/// 4551), and a policy of the PC does so too ("This program is blocked by group policy", 1260).
pub(crate) const APP_CONTROL: &str = "app_control";

fn app_control(error: &str) -> bool {
    error.contains("(os error 4551)") || error.contains("(os error 1260)")
}

/// Whether a crash of this kind is reported to the developer at all: a start Windows'
/// application control refused is the PC's setting, and a report would say nothing new.
pub(crate) fn reportable(kind: &str) -> bool {
    kind != APP_CONTROL
}

/// The line a crash report's log gets from the launcher when the game wrote none (a start Windows
/// refused): two players' reports of 14 Dec 2026 came with an empty log and no reason at all.
pub(crate) fn launcher_line(crash: &Crash) -> String {
    format!(
        "launcher: the game's program wrote nothing; {}: {}",
        crash.kind,
        crash.detail.as_deref().unwrap_or("no reason given")
    )
}

/// The place in the game's image an unhandled exception names (`…dll+0x4da6315` → `4da6315`).
fn crash_place(lines: &[String]) -> Option<String> {
    let line = lines
        .iter()
        .rev()
        .find(|line| line.contains("unhandled exception 0x"))?;
    let rest = &line[line.find(".dll+0x")? + ".dll+0x".len()..];
    let place: String = rest.chars().take_while(char::is_ascii_hexdigit).collect();
    (!place.is_empty()).then(|| place.to_ascii_lowercase())
}

/// Modules a crash in is no outside program's: Windows', the graphics drivers', the build's own.
const OWN_MODULES: &[&str] = &[
    "larp",
    "ntdll",
    "kernelbase",
    "kernel32",
    "ucrtbase",
    "msvcp",
    "vcruntime",
    "combase",
    "user32",
    "win32u",
    "gdi32",
    "d3d12",
    "dxgi",
    "dxcore",
    "d3dcompiler",
    "dxcompiler",
    "nvwgf2um",
    "nvngx",
    "nvapi",
    "sl.",
    "amdxc",
    "amdxx",
    "amdenc",
    "igd",
    "igx",
    "intelxe",
    "dstorage",
    "xinput",
    "sdl3",
    "winmm",
    "opengl32",
    "vulkan",
];

/// The program the unhandled exception names when it is an outside one, hooked into the game
/// (`… at ReShade64.dll+0x1311db` → `ReShade64.dll`): a player's report of 11 Dec ended in ReShade.
fn foreign_module(lines: &[String]) -> Option<String> {
    let line = lines
        .iter()
        .rev()
        .find(|line| line.contains("unhandled exception 0x"))?;
    let at = line.find(" at ")? + " at ".len();
    let end = line[at..].find(".dll+0x")? + at + ".dll".len();
    let module = &line[at..end];
    let lower = module.to_ascii_lowercase();
    (!module.contains(' ') && !OWN_MODULES.iter().any(|own| lower.starts_with(own)))
        .then(|| module.to_owned())
}

/// Modules a stack frame is passed over in when the frame that tells where a crash came from is
/// looked for: Windows' heap and C runtime, and Direct3D's own layer. A heap corruption
/// (`0xc0000374`) is always raised inside ntdll, at a place that moves with the Windows version
/// (`+0x112f75`, `+0x118095` in players' reports of Dec 2026), so that place says nothing.
const SYSTEM_FRAMES: &[&str] = &[
    "ntdll.dll",
    "ucrtbase.dll",
    "kernel32.dll",
    "kernelbase.dll",
    "d3d12.dll",
    "d3d12core.dll",
];

/// The first frame of the crash's stack (`  #3  LinkoArts-VI.exe+0x6b58e7`) that is in none of
/// [`SYSTEM_FRAMES`], as `module+0x…`; the frames are those after the last unhandled exception.
/// None when every frame is a system one or names no module.
fn first_own_frame(lines: &[String]) -> Option<String> {
    let from = lines
        .iter()
        .rposition(|line| line.contains("unhandled exception 0x"))
        .map_or(0, |at| at + 1);
    lines[from..].iter().find_map(|line| {
        let frame = line.trim_start().strip_prefix('#')?;
        let frame = frame
            .trim_start_matches(|c: char| c.is_ascii_digit())
            .trim();
        let (module, offset) = frame.split_once("+0x")?;
        let offset: String = offset.chars().take_while(char::is_ascii_hexdigit).collect();
        if module.is_empty() || module.contains(' ') || offset.is_empty() {
            return None;
        }
        let lower = module.to_ascii_lowercase();
        (!SYSTEM_FRAMES.contains(&lower.as_str())).then(|| format!("{module}+0x{offset}"))
    })
}

/// The module and place the unhandled exception names (`… at ntdll.dll+0x112f75` →
/// `ntdll.dll+0x112f75`), for when no frame of the stack is a better one.
fn exception_place(lines: &[String]) -> Option<String> {
    let line = lines
        .iter()
        .rev()
        .find(|line| line.contains("unhandled exception 0x"))?;
    let rest = &line[line.find(" at ")? + " at ".len()..];
    let place = rest.split_whitespace().next()?;
    place.contains("+0x").then(|| place.to_owned())
}

/// Windows' own stop for a damaged heap (`STATUS_HEAP_CORRUPTION`): as the exit code, in the
/// runner's crash line, or in its words.
fn heap_corruption(code: Option<&str>, lines: &[String]) -> bool {
    code == Some("0xc0000374")
        || lines.iter().any(|line| {
            let lower = line.to_ascii_lowercase();
            lower.contains("exception 0xc0000374") || lower.contains("heap corruption")
        })
}

/// Steam's overlay and VISE both hook the frame's output (Present, ExecuteCommandLists), each
/// calling the other as its original: the stack runs out in the first frames (`0xc00000fd`),
/// wherever the deepest call is (the NVIDIA driver in the player's five starts of 14 Dec 2026,
/// the build 0.48.14 started through Steam with VISE on). Both programs in the stack, and a stack
/// overflow.
fn overlay_loop(code: Option<&str>, lines: &[String]) -> bool {
    let lower: Vec<String> = lines.iter().map(|line| line.to_ascii_lowercase()).collect();
    let has = |text: &str| lower.iter().any(|line| line.contains(text));
    let overflow =
        code == Some("0xc00000fd") || has("exception 0xc00000fd") || has("overflowed its stack");
    overflow && has("gameoverlayrenderer64.dll") && has("vise_core.dll")
}

/// The places of the title's breakpoints before the one that ended it (`first-chance exception
/// 0x80000003 at …dll+0x…`): after its own fatal stop the title's crash handler stops again
/// elsewhere (`+0x22106e0`, a player's report of 11 Dec), and the place that ended the run is
/// then that second one, not the cause.
fn breakpoint_places(lines: &[String]) -> Vec<String> {
    lines
        .iter()
        .filter(|line| line.contains("first-chance exception 0x80000003 at"))
        .filter_map(|line| {
            let rest = &line[line.find(".dll+0x")? + ".dll+0x".len()..];
            let place: String = rest.chars().take_while(char::is_ascii_hexdigit).collect();
            (!place.is_empty()).then(|| place.to_ascii_lowercase())
        })
        .collect()
}

/// The runner's own reason for stopping (`Error: …`, the last one), cut to a readable length.
fn runner_error(lines: &[String]) -> Option<String> {
    let line = lines.iter().rev().find_map(|line| {
        let line = line.trim();
        line.strip_prefix("Error: ").map(str::trim)
    })?;
    let mut text: String = line.chars().take(400).collect();
    if line.chars().count() > 400 {
        text.push('…');
    }
    Some(text)
}

/// What the crash was. `error` is the failed start's message (its exit code), `lines` the last
/// lines of the output, oldest first.
pub(crate) fn read(error: &str, lines: &[String]) -> Crash {
    let code = exit_code(error);
    let code_is = |codes: &[&str]| code.as_deref().is_some_and(|c| codes.contains(&c));
    let has = |needles: &[&str]| {
        lines
            .iter()
            .any(|line| needles.iter().any(|needle| line.contains(needle)))
    };
    let place = crash_place(lines);
    // A stop for streamed memory the title's own crash handler followed with one of its own.
    let stream_place = breakpoint_places(lines)
        .into_iter()
        .find(|p| STREAM_PLACES.contains(&p.as_str()));
    let at = |places: &[&str]| place.as_deref().is_some_and(|p| places.contains(&p));
    let damaged_reads = lines
        .iter()
        .filter(|line| {
            line.contains("dstorage: request failed")
                && (line.contains("corrupt") || line.contains("0x8007000d"))
        })
        .count();
    // Reads that failed because the disk was gone (ERROR_DEVICE_NOT_CONNECTED): a player's
    // report of 11 Dec, 52 of them in a second before a crash, the game on a drive that dropped.
    let disk_gone = lines
        .iter()
        .filter(|line| line.contains("dstorage: request failed") && line.contains("0x800701b1"))
        .count();
    let small_heap = has(&["shader heap: 512 MiB", "Shader heap NVIDIA стоит на 512"]);
    let short_tdr = has(&["with a short GPU timeout (TdrDelay)"]);
    let error_line = runner_error(lines);
    let (kind, detail) = if code.is_none() && app_control(error) {
        // Windows 11's Smart App Control (or an application control policy) refused the build's
        // unsigned program: a setting of the PC, not the game's fault.
        (APP_CONTROL, Some(no_start_reason(error)))
    } else if code.is_none() {
        // No exit code: the program did not run (Windows refused to start it: an antivirus, Smart
        // App Control, no rights), and the game wrote nothing.
        ("no_start", Some(no_start_reason(error)))
    } else if code_is(&["78"]) || has(&["unsupported GPU"]) {
        ("no_rt", None)
    } else if overlay_loop(code.as_deref(), lines) {
        (
            "overlay_loop",
            Some("gameoverlayrenderer64.dll <-> vise_core.dll".to_owned()),
        )
    } else if has(&["this processor lacks "]) {
        // The build's own refusal (0.45 on): the processor has not the console's instructions.
        ("old_cpu", error_line)
    } else if (has(&["bytes at 0x"]) && has(&["expected"])) || has(&["not a call to"]) {
        ("game_version", error_line)
    } else if has(&["malformed image", "Could not read file magic"]) {
        // The game's own program file is empty or damaged (a player of 14 Dec 2026, beca46):
        // OneDrive's "online only" file, or an antivirus, as a rule.
        ("game_exe", error_line)
    } else if has(&["do not start as RPF"]) {
        ("game_files", error_line)
    } else if disk_gone >= DAMAGED_READS {
        ("disk_lost", None)
    } else if at(FILE_PLACES) || damaged_reads >= CORRUPT_READS {
        ("game_files", place.as_ref().map(|p| format!("+0x{p}")))
    } else if heap_corruption(code.as_deref(), lines) {
        // Windows stopped the game for a damaged heap. Where it was found (ntdll) says nothing;
        // the first frame outside Windows' heap and Direct3D says who wrote past a block. In the
        // NVIDIA shader compiler (nvgpucomp64.dll) it is the driver's (players' reports of Dec 2026).
        let frame = first_own_frame(lines).or_else(|| exception_place(lines));
        let driver = frame
            .as_deref()
            .is_some_and(|f| f.to_ascii_lowercase().starts_with("nvgpucomp64.dll+"));
        let kind = if driver {
            "heap_corruption_driver"
        } else {
            "heap_corruption"
        };
        (kind, frame)
    } else if code_is(&["0x887a0005", "0x887a0006", "0x887a0007"])
        || has(&["device removed", "host GPU failure", "DXGI_ERROR_DEVICE"])
    {
        ("device_lost", None)
    } else if let Some(p) = stream_place
        .as_ref()
        .filter(|_| code_is(&["0x80000003"]))
        .or_else(|| place.as_ref().filter(|_| at(STREAM_PLACES)))
    {
        ("stream_memory", Some(format!("+0x{p}")))
    } else if code_is(&["0x80000003"])
        && lines.iter().rev().take(STREAM_LOOK_LINES).any(|line| {
            line.contains("streamed memory: ")
                && (line.contains("for the title's budget") || line.contains("its pool is full at"))
        })
    {
        ("stream_memory", place.as_ref().map(|p| format!("+0x{p}")))
    } else if at(WATCHDOG_PLACES) {
        // At the start, before the game's window and its first frame: a stall there is not the
        // shaders' (players' logs of 11 Dec: 30 s with mods hooked in, or MFG Unlocker on an RTX 30).
        if has(&[" fps, "]) || has(&["Raw Input registered"]) {
            ("watchdog", None)
        } else {
            ("watchdog_start", None)
        }
    } else if at(RESOLUTION_PLACES) {
        ("resolution", None)
    } else if at(DLAA_PLACES) {
        ("dlaa", None)
    } else if code_is(&["0xc0000409"]) && has(&["WaterTarget"]) {
        ("water", None)
    } else if has(&["amdxc64"]) {
        ("amd_shaders", None)
    } else if has(&["out of memory", "0x8007000e"]) {
        ("memory", None)
    } else if code_is(&["1"]) {
        ("runner", error_line)
    } else if let Some(module) = foreign_module(lines) {
        ("foreign", Some(module))
    } else {
        ("unknown", place.as_ref().map(|p| format!("+0x{p}")))
    };
    Crash {
        code,
        kind,
        detail,
        small_heap,
        short_tdr,
        before_first_frame: false,
        mods: Vec::new(),
        vicemon_off: false,
        vicemon_not_cause: false,
    }
}

/// Whether a start that ended with an error code was ended from outside the game, and not by a
/// crash: its exit code when so. `0xcfffffff` is Windows' end of a program that stopped
/// responding (the build's own list of error codes; also what PowerShell's `Stop-Process` gave
/// in a test of 15 Dec 2026), `0xffffffff` a program's `TerminateProcess(-1)`, and `1` Task
/// Manager's End task or `taskkill /F`. A `1` with the runner's own `Error:` line is the
/// runner's stop, and any of them with a known cause in the log is that cause: both stay crashes.
pub(crate) fn closed_from_outside(error: &str, lines: &[String]) -> Option<String> {
    let crash = read(error, lines);
    let code = crash.code?;
    let outside = match code.as_str() {
        "0xcfffffff" | "0xffffffff" => crash.kind == "unknown" && crash.detail.is_none(),
        "1" => crash.kind == "runner" && crash.detail.is_none(),
        _ => false,
    };
    outside.then_some(code)
}

/// What the end from outside was, for the log and the session report.
pub(crate) fn outside_end(code: &str) -> String {
    let how = match code {
        "0xcfffffff" => "Windows ended the game after it stopped responding, or a program ended it",
        "1" => "Task Manager's End task, taskkill /F or another program",
        _ => "another program ended it",
    };
    format!("the game was closed from outside (exit code {code}: {how}); not a crash")
}

/// The mods the build loaded at the start, from its `larp::mods` lines in the start's first
/// lines (`mod loaded mod_name=ViceHook …`, `mod left to its plugin host mod_name=ViceMon …`), in
/// that order and each once; the plugin host itself (ViceHook) is left out.
pub(crate) fn mods_loaded(head: &[String]) -> Vec<String> {
    let mut mods: Vec<String> = Vec::new();
    for line in head {
        if !line.contains("larp::mods") {
            continue;
        }
        let Some(at) = line.find("mod_name=") else {
            continue;
        };
        let name: String = line[at + "mod_name=".len()..]
            .chars()
            .take_while(|c| c.is_ascii_alphanumeric() || "_-.".contains(*c))
            .take(60)
            .collect();
        if !name.is_empty() && !name.eq_ignore_ascii_case("ViceHook") && !mods.contains(&name) {
            mods.push(name);
        }
    }
    mods
}

/// Whether a start ended before the game showed a frame: the build says the frame rate every
/// two minutes or so from the first frames on (`49.6 fps, 20.2 ms/frame …`, 8 s after the device
/// in a player's start of 14 Dec 2026), and a start that lost the GPU at its first present has
/// none (that player's seven starts of 14 Dec, each lost 3 s after the device, with mods on).
pub(crate) fn before_first_frame(run: &[String]) -> bool {
    !run.iter()
        .any(|line| line.contains(" fps, ") && line.contains("ms/frame"))
}

#[cfg(test)]
mod tests {
    #[test]
    fn coloured_lines_that_differ_only_in_time_are_folded_too() {
        let line = |t: u32| {
            format!(
                "\u{1b}[2m2026-12-11T14:15:16.{t:06}Z\u{1b}[0m \u{1b}[33m WARN\u{1b}[0m larp_gpu::host: host buffers: no upload buffer"
            )
        };
        let log: Vec<String> = (0..197).map(line).collect();
        let tail = tail(&log, 400);
        assert_eq!(tail.len(), 1, "{tail:?}");
        assert!(tail[0].ends_with("[x197]"));
    }

    #[test]
    fn a_tail_folds_lines_that_differ_only_in_time_and_keeps_what_came_before() {
        let mut log: Vec<String> = (0..10)
            .map(|i| format!("2026-12-11T00:10:3{i}.000000Z  INFO frame line {i}"))
            .collect();
        for i in 0..300 {
            log.push(format!("2026-12-11T00:10:41.{i:06}Z  WARN larp_gpu::host: host buffers: no upload buffer size=262144"));
        }
        log.push("larp: host GPU failure: device removed".into());
        let tail = super::tail(&log, 8);
        assert_eq!(tail.len(), 8);
        assert!(
            tail[6].ends_with("no upload buffer size=262144 [x300]"),
            "{tail:?}"
        );
        assert_eq!(tail[7], "larp: host GPU failure: device removed");
        assert!(tail[0].ends_with("frame line 4"));
        // Lines that differ in more than their time stay apart.
        let plain = super::tail(&["a 1".to_string(), "a 2".to_string()], 5);
        assert_eq!(plain, ["a 1", "a 2"]);
    }

    use super::*;

    #[test]
    fn reads_failing_for_a_gone_disk_are_a_lost_disk_not_damaged_files() {
        let mut log: Vec<String> = (0..52)
            .map(|i| format!("2026-12-11T18:55:29.{i:06}Z  WARN larp_hle::modules::dstorage: dstorage: request failed: reading the source options=0x1 offset={i} hr=0x800701b1 hint=None"))
            .collect();
        log.push("larp: unhandled exception 0xc0000005 at larp-image-b99f.dll+0x104078 (read 0x0: nothing mapped there)".into());
        assert_eq!(
            read("ended with exit code: 0xc0000005", &log).kind,
            "disk_lost"
        );
        // A stray one is no lost disk.
        assert_eq!(
            read("ended with exit code: 0xc0000005", &log[50..]).kind,
            "unknown"
        );
    }

    #[test]
    fn a_crash_in_an_outside_program_names_it_and_the_drivers_are_not_one() {
        let log = |module: &str| {
            vec![
                "larp: first-chance exception 0xc0000005 at live_13865000.dll+0xd687d".to_owned(),
                format!("larp: unhandled exception 0xc0000005 at {module}+0x1311db (read 0x1000022: reserved, never committed)"),
            ]
        };
        let crash = read("ended with exit code: 0xc0000005", &log("ReShade64.dll"));
        assert_eq!(crash.kind, "foreign");
        assert_eq!(crash.detail.as_deref(), Some("ReShade64.dll"));
        for own in [
            "larp-image-b99f.dll",
            "nvwgf2umx.dll",
            "ntdll.dll",
            "d3d12core.dll",
            "sl.dlss_g.dll",
        ] {
            assert_eq!(
                read("ended with exit code: 0xc0000005", &log(own)).kind,
                "unknown",
                "{own}"
            );
        }
    }

    fn lines(text: &str) -> Vec<String> {
        text.lines().map(str::to_owned).collect()
    }

    const ENDED: &str = r#""C:\runner\LinkoArts-VI.exe" ended with exit code: "#;

    fn read_with(code: &str, log: &str) -> Crash {
        read(&format!("{ENDED}{code}"), &lines(log))
    }

    #[test]
    fn a_game_closed_from_outside_is_no_crash() {
        let quiet = "INFO larp_gpu::host: 45.0 fps, 22.2 ms/frame";
        for code in ["0xCFFFFFFF", "0xffffffff", "1"] {
            assert_eq!(
                closed_from_outside(&format!("{ENDED}{code}"), &lines(quiet)).as_deref(),
                Some(code.to_ascii_lowercase().as_str()),
                "{code}"
            );
        }
        // The runner's own stop with its reason, and a crash with its own code: crashes.
        let error = "Error: the game's folder has no default.xex";
        assert_eq!(
            closed_from_outside(&format!("{ENDED}1"), &lines(error)),
            None
        );
        for code in ["0xc0000005", "0x887a0005", "0x80000003", "78"] {
            assert_eq!(
                closed_from_outside(&format!("{ENDED}{code}"), &lines(quiet)),
                None
            );
        }
        // A known cause in the log stays that cause, whatever ended the program.
        let lost = "ERROR larp_gpu::host: device removed: DXGI_ERROR_DEVICE_HUNG";
        assert_eq!(
            closed_from_outside(&format!("{ENDED}0xcfffffff"), &lines(lost)),
            None
        );
        // A program Windows did not start has no exit code.
        assert_eq!(
            closed_from_outside("could not start \"x\": not found", &[]),
            None
        );
        assert!(outside_end("0xcfffffff").contains("stopped responding"));
    }

    #[test]
    fn the_exit_code_is_read_from_the_message() {
        assert_eq!(
            exit_code(&format!("{ENDED}0x887A0005")).as_deref(),
            Some("0x887a0005")
        );
        assert_eq!(exit_code(&format!("{ENDED}1")).as_deref(), Some("1"));
        assert_eq!(exit_code("could not start \"x\": not found"), None);
    }

    #[test]
    fn a_gpu_lost_before_the_first_frame_names_the_mods_loaded() {
        // A player's starts of 14 Dec 2026 on 0.48.11 (RTX 5070): lost 3 s after the device, with
        // three mods; the same PC without mods played 1 h 14 min.
        let head = lines(
            "2026-12-14T03:00:52.286106Z  INFO larp::mods: winmm.dll path=C:\\Windows\\SYSTEM32\\WINMM.dll kind=\"Windows' own\"\n\
             2026-12-14T03:00:52.288581Z  INFO larp::mods: mod loaded mod_name=ViceHook path=<private>\\mods\\ViceHook.dll\n\
             Mod ViceHook loaded (<private>\\mods\\ViceHook.dll).\n\
             2026-12-14T03:00:52.288645Z  INFO larp::mods: mod left to its plugin host mod_name=Kerosene path=<private>\\mods\\Kerosene.asi host=<private>\\mods\\ViceHook.dll\n\
             2026-12-14T03:00:52.288657Z  INFO larp::mods: mod left to its plugin host mod_name=ViceMon path=<private>\\mods\\ViceMon.asi host=<private>\\mods\\ViceHook.dll\n\
             2026-12-14T03:00:52.288660Z  INFO larp::mods: mod left to its plugin host mod_name=ViceMon path=again",
        );
        assert_eq!(mods_loaded(&head), ["Kerosene", "ViceMon"]);
        assert!(mods_loaded(&lines("Mod ViceMon loaded (x).")).is_empty());

        let mut run = head.clone();
        run.push(
            "2026-12-14T03:00:54.156993Z  INFO larp_gpu::host: host device: D3D12 device made"
                .into(),
        );
        run.push("2026-12-14T03:00:57.120855Z ERROR larp_gpu::host: device removal: the submitting thread was preparing a submission".into());
        assert!(before_first_frame(&run));
        run.insert(
            7,
            "2026-12-14T04:12:19.017614Z  INFO larp_gpu::host: 49.6 fps, 20.2 ms/frame (0.2 ms preparing)".into(),
        );
        assert!(!before_first_frame(&run));
    }

    #[test]
    fn a_lost_device_says_when_the_heap_is_small() {
        let crash = read_with(
            "0x887a0005",
            "nvidia         shader heap: 512 MiB, the driver's default (`larp nv-profile` raises it)\n\
             ERROR larp_gpu::host: host GPU device removed after 1 submissions",
        );
        assert_eq!(crash.kind, "device_lost");
        assert!(crash.small_heap);
        let crash = read_with(
            "0x887a0006",
            "nvidia         shader heap: 2048 MiB, from the driver profile",
        );
        assert_eq!(crash.kind, "device_lost");
        assert!(!crash.small_heap);
        assert!(!crash.short_tdr);
    }

    #[test]
    fn a_lost_device_says_when_windows_timeout_was_short() {
        // A player's 0.48.1 report of 12 Dec (RTX 5070): reset in a cutscene after 1.5 s.
        let crash = read_with(
            "0x887a0005",
            "ERROR larp_gpu::host: device removal: the submitting thread was between submissions\n\
             ERROR larp_gpu::tdr: device removal with a short GPU timeout (TdrDelay): a frame slower than that is reset by Windows",
        );
        assert_eq!(crash.kind, "device_lost");
        assert!(crash.short_tdr);
    }

    #[test]
    fn damaged_reads_before_a_breakpoint_are_the_game_files() {
        let read_failed = "WARN larp_hle::modules::dstorage: dstorage: request failed: zlib options=0x1 offset=250481152 hr=0x8007000d\n";
        let log = format!(
            "{}larp: unhandled exception 0x80000003 at larp-image-b99f876b74d4a77f.dll+0x4da6315\n",
            read_failed.repeat(6)
        );
        let crash = read_with("0x80000003", &log);
        assert_eq!(crash.kind, "game_files");
        assert_eq!(crash.detail.as_deref(), Some("+0x4da6315"));
        // Four, as a player's two crashes of 12 Dec had, are enough too.
        let log = format!(
            "{}larp: unhandled exception 0xc0000005 at larp-image-b99f876b74d4a77f.dll+0x4f28e0f\n",
            read_failed.repeat(4)
        );
        assert_eq!(read_with("0xc0000005", &log).kind, "game_files");
        // One stray failed read is not enough.
        let log = format!(
            "{read_failed}larp: unhandled exception 0x80000003 at larp-image-b99f876b74d4a77f.dll+0x4da6315\n"
        );
        assert_eq!(read_with("0x80000003", &log).kind, "unknown");
    }

    #[test]
    fn a_damaged_archive_is_named_from_the_runners_error() {
        let crash = read_with(
            "1",
            "Error: 1 of the game's archives do not start as RPF9 archives, so they are damaged: pack\\story000\\story000_script.rpf.",
        );
        assert_eq!(crash.kind, "game_files");
        assert!(crash.detail.unwrap().contains("story000_script.rpf"));
    }

    #[test]
    fn an_empty_or_damaged_game_program_is_told_apart() {
        // A player of 14 Dec 2026 (beca46): the game's own program empty (OneDrive, antivirus).
        let crash = read_with(
            "1",
            "Error: malformed image: Could not read file magic: D:\\Games\\game_scarlett_master.exe",
        );
        assert_eq!(crash.kind, "game_exe");
        assert!(crash.detail.unwrap().contains("file magic"));
        assert_eq!(
            read_with("1", "Error: Could not read file magic").kind,
            "game_exe"
        );
    }

    #[test]
    fn the_places_of_the_list_of_error_codes_are_known() {
        let at = |place: &str| {
            read_with(
                "0x80000003",
                &format!("larp: unhandled exception 0x80000003 at larp-image-b99f.dll+0x{place}"),
            )
            .kind
        };
        assert_eq!(at("3e42541"), "game_files");
        // The game reading an .rpf shorter than it should be, or of zeros (14 Dec 2026).
        assert_eq!(at("29defb1"), "game_files");
        assert_eq!(at("1ce6e13"), "game_files");
        // (No frame in this log: the start's watchdog; one in play is told by its fps lines.)
        assert_eq!(at("2215c35"), "watchdog_start");
        assert_eq!(at("247af2d"), "resolution");
        assert_eq!(at("2219650"), "dlaa");
        assert_eq!(at("2279daa"), "stream_memory");
        assert_eq!(at("1234567"), "unknown");
    }

    #[test]
    fn a_stop_after_refusals_of_streamed_memory_is_told_apart() {
        let log = "2026-12-10T05:02:23Z  INFO larp_gpu::pager: streamed memory: 12377 refusals of 1614.8 MB in all for the title's budget\n\
                   larp: unhandled exception 0x80000003 at larp-image-b99f.dll+0x1111111\n";
        assert_eq!(read_with("0x80000003", log).kind, "stream_memory");
        // The same refusals before another code are not this.
        assert_eq!(read_with("0xc0000005", log).kind, "unknown");
    }

    #[test]
    fn a_stop_for_streamed_memory_is_found_under_the_crash_handlers_own() {
        // A player's report of 11 Dec: the pause's loan capped by the card's room, the title's
        // stop at +0x2279daa, then its crash handler's at +0x22106e0 ends the run.
        let log = "2026-12-11T10:32:54Z  INFO larp_gpu::pager: streamed memory: the title holds the game for the streaming around a point and its pool is full at 2377 MB\n\
                   larp: first-chance exception 0x80000003 at larp-image-b99f.dll+0x2279daa\n\
                   title said: BacktraceBreakpad: Added file 'upload_file_minidump'\n\
                   larp: first-chance exception 0x80000003 at larp-image-b99f.dll+0x22106e0\n\
                   larp: unhandled exception 0x80000003 at larp-image-b99f.dll+0x22106e0\n";
        let crash = read_with("0x80000003", log);
        assert_eq!(crash.kind, "stream_memory");
        assert_eq!(crash.detail.as_deref(), Some("+0x2279daa"));
    }

    /// The end of a player's start of 14 Dec 2026 (0.48.14, through Steam, VISE on), as sent.
    const OVERLAY_LOOP: &str = "\
2026-12-14T09:48:31.129528Z  INFO larp_gpu::pipeline::make: title's watchdog: fed while pipelines are being made

thread '<unknown>' (1600) has overflowed its stack
larp: first-chance exception 0xc00000fd at nvwgf2umx.dll+0x9cdecc
  rax 0xc55c640caa68 rbx 0x2b rcx 0xc5f7a78c95c8 rdx 0x7ffb69ad38d0 rsi 0x0 rdi 0x25cceab9980 rsp 0xabc3803fa0 rbp 0xabc38040a0
  #0  nvwgf2umx.dll+0x9cdecc
  #1  nvwgf2umx.dll+0x9d195f
  #6  nvwgf2umx.dll+0x6de04d
  #7  D3D12Core.dll+0x3203c7
  #8  vise_core.dll+0xf8615
  #9  vise_core.dll+0xf6f0a
  #10 vise_core.dll+0xf14e0
  #11 gameoverlayrenderer64.dll+0x9c24f
  #12 vise_core.dll+0xf1543
  #13 gameoverlayrenderer64.dll+0x9c24f
  #14 vise_core.dll+0xf1543
  #15 gameoverlayrenderer64.dll+0x9c24f
larp: unhandled exception 0xc00000fd at nvwgf2umx.dll+0x9cdecc
  #0  nvwgf2umx.dll+0x9cdecc
  #8  vise_core.dll+0xf8615
  #11 gameoverlayrenderer64.dll+0x9c24f
  #12 vise_core.dll+0xf1543
";

    #[test]
    fn steams_overlay_and_vise_calling_each_other_until_the_stack_runs_out_are_named() {
        let crash = read_with("0xc00000fd", OVERLAY_LOOP);
        assert_eq!(crash.kind, "overlay_loop");
        assert_eq!(
            crash.detail.as_deref(),
            Some("gameoverlayrenderer64.dll <-> vise_core.dll")
        );
        // Read from the log alone too (an exit code in another form), and with the names in
        // another case.
        assert_eq!(
            read_with("-1073741571", &OVERLAY_LOOP.to_uppercase()).kind,
            "overlay_loop"
        );
        // Without Steam's overlay, without VISE, or not a stack overflow: not this.
        let without = |module: &str| {
            OVERLAY_LOOP
                .lines()
                .filter(|line| !line.contains(module))
                .collect::<Vec<_>>()
                .join("\n")
        };
        assert_eq!(
            read_with("0xc00000fd", &without("gameoverlayrenderer64")).kind,
            "unknown"
        );
        assert_eq!(
            read_with("0xc00000fd", &without("vise_core")).kind,
            "unknown"
        );
        let access = OVERLAY_LOOP
            .replace("0xc00000fd", "0xc0000005")
            .replace("has overflowed its stack", "panicked");
        assert_ne!(read_with("0xc0000005", &access).kind, "overlay_loop");
    }

    #[test]
    fn a_start_windows_refused_says_why_without_the_folder() {
        let error = r#"could not start "C:\\Users\\Player Name\\AppData\\Local\\LinkoArts-Launcher\\repos\\linkoovosh_LinkoArts-build\\runner\\LinkoArts-VI.exe": Access is denied. (os error 5)"#;
        let crash = read(error, &[]);
        assert_eq!(crash.kind, "no_start");
        assert!(reportable(crash.kind));
        assert_eq!(crash.code, None);
        assert_eq!(
            crash.detail.as_deref(),
            Some("LinkoArts-VI.exe: Access is denied. (os error 5)")
        );
        assert!(!launcher_line(&crash).contains("Player Name"));
        assert_eq!(
            launcher_line(&crash),
            "launcher: the game's program wrote nothing; no_start: LinkoArts-VI.exe: Access is denied. (os error 5)"
        );
        // Another failure without an exit code is given as it is.
        assert_eq!(
            read("the wait for the game failed", &[]).detail.as_deref(),
            Some("the wait for the game failed")
        );
        // With an exit code it is a crash as before.
        assert_eq!(read_with("0xc0000005", "").kind, "unknown");
    }

    #[test]
    fn smart_app_control_is_its_own_window_and_no_report() {
        for error in [
            r#"could not start "C:\\Users\\Player Name\\runner\\larp.exe": An Application Control policy has blocked this file. (os error 4551)"#,
            r#"could not start "C:\\Users\\Player Name\\runner\\larp.exe": This program is blocked by group policy. For more information, contact your system administrator. (os error 1260)"#,
        ] {
            let crash = read(error, &[]);
            assert_eq!(crash.kind, APP_CONTROL);
            assert!(!reportable(crash.kind));
            assert!(crash.detail.as_deref().unwrap().starts_with("larp.exe: "));
            assert!(!crash.detail.as_deref().unwrap().contains("Player Name"));
        }
        // An exit code of the same number is the game's own, not Windows' refusal.
        assert_ne!(read_with("4551", "").kind, APP_CONTROL);
    }

    #[test]
    fn an_old_processor_refused_by_the_build_is_named() {
        let crash = read_with(
            "1",
            "cpu            missing instructions of the console's processor: AVX2, FMA, BMI1, BMI2, LZCNT\n\
             Error: this processor lacks AVX2, FMA, BMI1, BMI2, LZCNT, which the game's code uses\n",
        );
        assert_eq!(crash.kind, "old_cpu");
        assert!(crash.detail.unwrap().contains("AVX2"));
    }

    #[test]
    fn a_watchdog_before_the_first_frame_is_told_from_one_in_play() {
        let start = "host pads: from XInput\nlarp: unhandled exception 0xc0000005 at larp-image-b99f.dll+0x2215c35 (write 0x0)\n";
        assert_eq!(read_with("0xc0000005", start).kind, "watchdog_start");
        let play = "INFO larp_gpu::host: 30.0 fps, 33.3 ms/frame\nlarp: unhandled exception 0xc0000005 at larp-image-b99f.dll+0x2215c35 (write 0x0)\n";
        assert_eq!(read_with("0xc0000005", play).kind, "watchdog");
    }

    /// A heap corruption as the runner writes it: raised in ntdll (its place moves with the Windows
    /// version), the stack through ntdll and the C runtime to the frame that wrote past a block.
    fn heap_log(ntdll: &str, own: &str) -> String {
        format!(
            "2026-12-22T13:40:02.112000Z  INFO larp_gpu::host: 41.2 fps, 24.3 ms/frame\n\
             larp: unhandled exception 0xc0000374 at ntdll.dll+0x{ntdll}\n  \
             rax 0x0 rbx 0x1 rcx 0x2 rdx 0x3 rsi 0x4 rdi 0x5 rsp 0x6 rbp 0x7\n  \
             r8 0x0 r9 0x0 r10 0x0 r11 0x0 r12 0x0 r13 0x0 r14 0x0 r15 0x0\n  \
             #0  ntdll.dll+0x{ntdll}\n  \
             #1  ntdll.dll+0x11303a\n  \
             #2  ntdll.dll+0x9f6c1\n  \
             #3  ucrtbase.dll+0x14cb7\n  \
             #4  KERNEL32.DLL+0x1259d\n  \
             #5  {own}\n  \
             #6  LinkoArts-VI.exe+0x10a3c2\n"
        )
    }

    #[test]
    fn a_heap_corruption_names_the_first_frame_outside_windows() {
        for ntdll in ["112f75", "118095"] {
            let crash = read_with("0xc0000374", &heap_log(ntdll, "LinkoArts-VI.exe+0x6b58e7"));
            assert_eq!(crash.kind, "heap_corruption");
            assert_eq!(crash.detail.as_deref(), Some("LinkoArts-VI.exe+0x6b58e7"));
            assert!(reportable(crash.kind));
        }
    }

    #[test]
    fn a_heap_corruption_in_the_nvidia_shader_compiler_is_the_drivers() {
        for ntdll in ["112f75", "118095"] {
            let crash = read_with("0xc0000374", &heap_log(ntdll, "nvgpucomp64.dll+0x636d3c"));
            assert_eq!(crash.kind, "heap_corruption_driver");
            assert_eq!(crash.detail.as_deref(), Some("nvgpucomp64.dll+0x636d3c"));
        }
    }

    #[test]
    fn a_heap_corruption_is_known_by_its_words_and_by_its_line_too() {
        // Another exit code, but the runner's crash line or its words say it.
        let log = heap_log("112f75", "LinkoArts-VI.exe+0x6b58e7");
        assert_eq!(read_with("0xc0000409", &log).kind, "heap_corruption");
        let words = "ERROR larp: heap corruption detected while freeing a block\n";
        let crash = read_with("0x80000003", words);
        assert_eq!(crash.kind, "heap_corruption");
        assert_eq!(crash.detail, None);
        // With no stack, the place the exception names stays in full, module and all.
        let bare = "larp: unhandled exception 0xc0000374 at ntdll.dll+0x118095\n";
        assert_eq!(
            read_with("0xc0000374", bare).detail.as_deref(),
            Some("ntdll.dll+0x118095")
        );
        // Frames before the crash line are not its stack; D3D12Core is passed over like d3d12.
        let core = "  #0  OtherThread.dll+0x10\nlarp: unhandled exception 0xc0000374 at ntdll.dll+0x112f75\n  #0  ntdll.dll+0x112f75\n  #1  D3D12Core.dll+0x5a3b1\n  #2  d3d12.dll+0x1c2a\n  #3  nvgpucomp64.dll+0x636d3c\n";
        assert_eq!(read_with("0xc0000374", core).kind, "heap_corruption_driver");
        // An access violation is not one.
        assert_ne!(
            read_with(
                "0xc0000005",
                "larp: unhandled exception 0xc0000005 at ntdll.dll+0x112f75\n"
            )
            .kind,
            "heap_corruption"
        );
    }

    #[test]
    fn the_runners_own_stops_are_told_apart() {
        assert_eq!(read_with("78", "").kind, "no_rt");
        let crash = read_with(
            "1",
            "Error: loader: bytes at 0x1400 are 00 11, expected 48 89",
        );
        assert_eq!(crash.kind, "game_version");
        let crash = read_with(
            "1",
            "Error: the game folder has no game_scarlett_master.exe",
        );
        assert_eq!(crash.kind, "runner");
        assert_eq!(
            crash.detail.as_deref(),
            Some("the game folder has no game_scarlett_master.exe")
        );
        assert_eq!(
            read_with(
                "0xc0000409",
                "WARN WaterTarget: no host copy of the texture"
            )
            .kind,
            "water"
        );
        assert_eq!(
            read_with("0xc0000005", "#0 amdxc64.dll+0x1234").kind,
            "amd_shaders"
        );
        assert_eq!(read_with("0xc0000005", "").kind, "unknown");
    }
}
