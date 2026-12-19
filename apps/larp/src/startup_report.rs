//! `vodka startup-report`: reads one launcher log and reports startup
//! milestones without running the title.
//!
//! From LinkoArts 0.48.35 (`apps/larp/src/startup_report.rs`), on the lines
//! this base prints. What differs from that report:
//!
//! - This base does not hold the menu's input while the startup pipelines
//!   are made, so it has no line for the input's release. The moment its
//!   startup queue is empty (`pipelines: startup queue drained`) is the row
//!   in its place, and the counters come from that line and from the cache's
//!   own line just before it (`pipelines: startup cache reuse`). The title
//!   may reach its render phases before or after that moment, so the rows
//!   are in the order of their times.
//! - The run's header has no lines for the system, the processor or the
//!   memory here, so the report has no such rows. The build and the card are
//!   read from the lines the log does have (`vodka build`, `host device:
//!   selected hardware adapter`).
//! - The frame-rate line does not say how busy the card is, so the first 3D
//!   sample does not either.

use std::borrow::Cow;
use std::fmt::Write as _;
use std::fs::{self, File};
use std::io::Read;
use std::path::{Path, PathBuf};
use std::time::UNIX_EPOCH;

use anyhow::{Context, Result, bail, ensure};

const MAX_LOG_BYTES: u64 = 64 * 1024 * 1024;
/// The startup's moments, each by the start of its line (target and
/// message): `larp-gpu` `host.rs` and `pipeline/make.rs`.
const MARKERS: [(&str, &str); 4] = [
    (
        "D3D12 device ready",
        "larp_gpu::host: host device: D3D12 device made",
    ),
    (
        "Earlier pipelines queued",
        "larp_gpu::pipeline::make: pipelines: those of the title's creations in earlier runs are queued",
    ),
    (
        "Startup pipeline queue drained",
        "larp_gpu::pipeline::make: pipelines: startup queue drained, switching to steady workers",
    ),
    (
        "Title render phases ready",
        "larp_gpu::pipeline::make: pipelines: the title's render phases are built",
    ),
];
const QUEUED: usize = 1;
const DRAINED: usize = 2;
const RENDER: usize = 3;
/// The cache's counts when the startup queue is empty, said just before
/// [`MARKERS`]' line for it (`larp-gpu` `pipeline/blobs.rs`).
const CACHE_REUSE: &str = "larp_gpu::pipeline::blobs: pipelines: startup cache reuse";
/// The log files a launch leaves in a `logs` folder: the launcher's, and
/// the one the package's own start script has the layer mirror
/// (`LARP_LOG_FILE`).
const LOG_NAMES: [&str; 2] = ["play.log", "game.log"];

pub(crate) fn run(log: Option<PathBuf>) -> Result<()> {
    let path = match log {
        Some(path) => path,
        None => {
            let cwd = std::env::current_dir().context("locating the current folder")?;
            let exe = std::env::current_exe().context("locating this program")?;
            find_log(&cwd, exe.parent().unwrap_or(&cwd)).context(
                "No logs/play.log or logs/game.log found in the current folder, beside the executable or at the package root. Use --log FILE for a custom location.",
            )?
        }
    };
    eprintln!("Reading {}", path.display());
    let mut bytes = Vec::new();
    File::open(&path)
        .context("opening startup log")?
        .take(MAX_LOG_BYTES + 1)
        .read_to_end(&mut bytes)
        .context("reading startup log")?;
    ensure!(
        bytes.len() as u64 <= MAX_LOG_BYTES,
        "startup log is larger than 64 MiB"
    );
    print!("{}", summarize(&crate::ziplogs::decode_text(&bytes))?);
    Ok(())
}

/// The newest of [`LOG_NAMES`] in the `logs` folder of the package (the
/// folder above the program's, where that one is `bin` or `runner`), of the
/// program's folder and of the current one.
fn find_log(cwd: &Path, bin: &Path) -> Option<PathBuf> {
    let root = bin
        .file_name()
        .is_some_and(|name| name.eq_ignore_ascii_case("bin") || name.eq_ignore_ascii_case("runner"))
        .then(|| bin.parent())
        .flatten();
    [root, Some(bin), Some(cwd)]
        .into_iter()
        .flatten()
        .flat_map(|dir| LOG_NAMES.map(|name| dir.join("logs").join(name)))
        .filter_map(|path| {
            let meta = fs::metadata(&path).ok()?;
            meta.is_file()
                .then(|| (meta.modified().unwrap_or(UNIX_EPOCH), path))
        })
        // The first of equally new ones, as the places are listed.
        .reduce(|best, next| if next.0 > best.0 { next } else { best })
        .map(|(_, path)| path)
}

/// The default tracing timestamp is UTC. Convert it to milliseconds on a common day axis.
fn timestamp(s: &str) -> Option<u64> {
    let (date, time) = s.strip_suffix('Z')?.split_once('T')?;
    let (year, rest) = date.split_once('-')?;
    let (month, day) = rest.split_once('-')?;
    let (hour, rest) = time.split_once(':')?;
    let (minute, seconds) = rest.split_once(':')?;
    let (second, fraction) = seconds.split_once('.').unwrap_or((seconds, ""));
    let number = |part: &str, width| {
        (part.len() == width && part.bytes().all(|b| b.is_ascii_digit()))
            .then(|| part.parse::<u64>().ok())
            .flatten()
    };
    let year = number(year, 4)?;
    let month = number(month, 2)?;
    let day = number(day, 2)?;
    let hour = number(hour, 2)?;
    let minute = number(minute, 2)?;
    let second = number(second, 2)?;
    let leap = year.is_multiple_of(4) && (!year.is_multiple_of(100) || year.is_multiple_of(400));
    let months = [
        31,
        28 + u64::from(leap),
        31,
        30,
        31,
        30,
        31,
        31,
        30,
        31,
        30,
        31,
    ];
    let month = usize::try_from(month.checked_sub(1)?).ok()?;
    if !(1..=*months.get(month)?).contains(&day) || hour > 23 || minute > 59 || second > 59 {
        return None;
    }
    let y = year.checked_sub(1)?;
    let days = y * 365 + y / 4 - y / 100 + y / 400 + months[..month].iter().sum::<u64>() + day - 1;
    if !fraction.bytes().all(|b| b.is_ascii_digit()) {
        return None;
    }
    let ms = fraction
        .bytes()
        .chain([b'0'; 3])
        .take(3)
        .fold(0, |n, b| n * 10 + u64::from(b - b'0'));
    Some(((days * 24 + hour) * 3600 + minute * 60 + second) * 1000 + ms)
}

fn uncolor(line: &str) -> Cow<'_, str> {
    if !line.contains("\x1b[") {
        return Cow::Borrowed(line);
    }
    let mut pieces = line.split("\x1b[");
    let mut clean = pieces.next().unwrap_or_default().to_owned();
    for piece in pieces {
        let len = piece
            .bytes()
            .take_while(|b| b.is_ascii_digit() || *b == b';')
            .count();
        if let Some(after) = piece[len..].strip_prefix('m') {
            clean.push_str(after);
        } else {
            clean.push_str("\x1b[");
            clean.push_str(piece);
        }
    }
    Cow::Owned(clean)
}

fn count(message: &str, key: &str) -> Option<u64> {
    message.split_ascii_whitespace().find_map(|field| {
        let (name, value) = field.split_once('=')?;
        (name == key).then(|| value.parse().ok()).flatten()
    })
}

/// The text of the field `key` of a log line where it is in quotes
/// (`version="0.7.7"`).
fn quoted<'a>(message: &'a str, key: &str) -> Option<&'a str> {
    message.split_ascii_whitespace().find_map(|field| {
        let (name, value) = field.split_once('=')?;
        (name == key).then(|| value.strip_prefix('"')?.strip_suffix('"')).flatten()
    })
}

/// Whether a word of `text` holds an `@` (an address such as `name@host`).
/// A lone `@` is not one: Intel brand strings say `CPU @ 2.20GHz`.
fn has_address(text: &str) -> bool {
    text.split_whitespace()
        .any(|word| word != "@" && word.contains('@'))
}

/// Whether a line of the run's description may be repeated in the report:
/// no path, no address and nothing that is not text.
fn shareable(text: &str) -> bool {
    !text.is_empty()
        && !text.contains(['/', '\\'])
        && !has_address(text)
        && !text.chars().any(char::is_control)
}

/// The report's rows about the run, in its order.
const SYSTEM_LABELS: [&str; 3] = ["Build", "Profile", "GPU"];
const BUILD: usize = 0;
const PROFILE: usize = 1;
const GPU: usize = 2;
/// The line `larp run` prints (not logs) for the console the title sees.
const CONSOLE_LINE: &str = "console        ";
/// The build's own line at the start (`main.rs`): `version="0.7.7"
/// build="VODKA-BUILD-ID:<id>;"`.
const BUILD_LINE: &str = "vodka: vodka build ";
/// The card the device is made on (`larp-gpu` `host.rs`): `name=<the card's
/// name, spaces and all> luid=... vram_mib=<its own memory>`.
const ADAPTER_LINE: &str = "larp_gpu::host: host device: selected hardware adapter name=";

/// "0.7.7 (dev)" of [`BUILD_LINE`]'s fields.
fn build_of(fields: &str) -> Option<String> {
    let version = quoted(fields, "version")?;
    let id = quoted(fields, "build")
        .and_then(|id| id.strip_prefix("VODKA-BUILD-ID:"))
        .map(|id| id.trim_end_matches(';'))
        .filter(|id| !id.is_empty());
    Some(match id {
        Some(id) => format!("{version} ({id})"),
        None => version.to_owned(),
    })
}

/// "NVIDIA GeForce RTX 4060, 7956 MiB" of what follows [`ADAPTER_LINE`].
fn adapter_of(rest: &str) -> Option<String> {
    let (name, fields) = rest.split_once(" luid=")?;
    let name = name.trim().trim_matches('"');
    Some(match count(fields, "vram_mib") {
        Some(mib) => format!("{name}, {mib} MiB"),
        None => name.to_owned(),
    })
}

/// The title's exit code where the log says it (`larp-hle` `kernel.rs`):
/// the CRT's `exit` logs it signed, `TerminateProcess` unsigned.
fn logged_exit(message: &str) -> Option<i32> {
    let fields = ["title: exits ", "title: terminates the process "]
        .into_iter()
        .find_map(|said| message.strip_prefix("larp_hle::modules::kernel: ")?.strip_prefix(said))?;
    fields.split_ascii_whitespace().find_map(|field| exit_code(field.strip_prefix("code=")?))
}

/// An exit code as printed: `u32` (`run`, `TerminateProcess`) or signed.
fn exit_code(code: &str) -> Option<i32> {
    code.parse::<u32>()
        .map(|code| code as i32)
        .or_else(|_| code.parse::<i32>())
        .ok()
}

const CACHE_LABELS: [&str; 4] = [
    "Blobs loaded",
    "Pipelines skipped (blob already on disk)",
    "Pipelines made without a blob",
    "Shader cache misses",
];
// Like the capture tool's world-frame heuristic, not evidence that pixels were visible.
const SCENE_DRAWS: u64 = 500;

struct SceneSample {
    fps: f64,
    draws: u64,
}

/// The frame-rate line (`larp-gpu` `host.rs`: `<n> fps, <n> ms/frame (...),
/// <n> draws/frame; ...`) where it has a scene's draws.
fn scene_sample(message: &str) -> Option<SceneSample> {
    let message = message.strip_prefix("larp_gpu::host: ")?;
    let (fps, rest) = message.split_once(" fps, ")?;
    let (before_draws, _) = rest.split_once(" draws/frame;")?;
    let draws = before_draws
        .split_ascii_whitespace()
        .next_back()?
        .parse()
        .ok()?;
    let fps: f64 = fps.parse().ok()?;
    if draws < SCENE_DRAWS || !fps.is_finite() || fps <= 0.0 {
        return None;
    }
    Some(SceneSample { fps, draws })
}

fn summarize(log: &str) -> Result<String> {
    let mut system: [Option<String>; SYSTEM_LABELS.len()] = Default::default();
    let mut scene = None;
    let mut exit = None;
    let mut device_lost = false;
    let mut first = None;
    let mut events = [None; MARKERS.len()];
    // In [`CACHE_LABELS`]' order.
    let mut fields = [None; CACHE_LABELS.len()];
    let mut render_wait = None;
    let mut keep = |row: usize, text: Option<String>| {
        if let Some(text) = text.filter(|text| shareable(text)) {
            system[row].get_or_insert(text);
        }
    };
    for raw in log.lines() {
        let line = uncolor(raw);
        let Some((at, rest)) = line
            .split_once(' ')
            .and_then(|(utc, rest)| Some((timestamp(utc)?, rest)))
        else {
            // What `larp run` prints beside the log, where the launcher keeps both in one file.
            if let Some(text) = line.strip_prefix(CONSOLE_LINE) {
                keep(PROFILE, Some(text.trim().to_owned()));
            }
            // `run` prints the `u32` code; older logs may hold it signed.
            if let Some(code) = line.strip_prefix("title exited with ").and_then(|code| exit_code(code.trim())) {
                exit = Some(code);
            }
            continue;
        };
        first.get_or_insert(at);
        if rest.trim_start().starts_with("ERROR larp_gpu::host: ")
            && (rest.contains("host GPU device removed") || rest.contains("; device removed: "))
        {
            device_lost = true;
        }
        let Some(message) = rest.trim_start().strip_prefix("INFO ") else {
            continue;
        };
        if let Some(fields) = message.strip_prefix(BUILD_LINE) {
            keep(BUILD, build_of(fields));
        } else if let Some(rest) = message.strip_prefix(ADAPTER_LINE) {
            keep(GPU, adapter_of(rest));
        } else if let Some(code) = logged_exit(message) {
            // The printed line, when the file has it too, comes after and says the same.
            exit = Some(code);
        } else if message.starts_with(CACHE_REUSE) && events[DRAINED].is_none() {
            fields[0] = count(message, "loaded_with_blob");
            fields[2] = count(message, "made_without");
            fields[3] = count(message, "shader_misses");
        }
        if scene.is_none() && events[RENDER].is_some_and(|render| at >= render) {
            scene = scene_sample(message).map(|sample| (at, sample));
        }
        let Some(index) = MARKERS
            .iter()
            .position(|(_, prefix)| message.starts_with(prefix))
        else {
            continue;
        };
        if events[index].is_some() {
            ensure!(
                index == RENDER,
                "repeated startup marker; use a log from one launch"
            );
            continue;
        }
        events[index] = Some(at);
        if index == DRAINED {
            fields[1] = count(message, "skipped_with_blob");
        } else if index == RENDER {
            render_wait = count(message, "ms");
        }
    }
    // The cache's counts belong to the drained queue's row: without it they are not shown.
    if events[DRAINED].is_none() {
        fields = [None; CACHE_LABELS.len()];
    }
    // The moments in the order of their times (equal ones as [`MARKERS`] lists them): the
    // startup queue may drain before or after the title reaches its render phases.
    let mut rows: Vec<(u64, &str)> = MARKERS
        .into_iter()
        .zip(events)
        .filter_map(|((label, _), at)| Some((at?, label)))
        .collect();
    rows.sort_by_key(|(at, _)| *at);
    let Some(&(_, last)) = rows.last() else {
        bail!("no timestamped LARP startup markers found (use a launcher log with INFO messages)");
    };
    let first = first.context("no timestamped lines")?;
    ensure!(
        rows.iter().all(|(at, _)| *at >= first) && scene.as_ref().is_none_or(|(at, _)| *at >= first),
        "startup timestamps are out of order"
    );
    let secs = |end: u64, start: u64| (end - start) as f64 / 1000.0;
    let mut lines = String::from("LARP Startup Report\n");
    if system.iter().any(Option::is_some) {
        lines.push_str("\nSystem\n");
        for (label, value) in SYSTEM_LABELS.into_iter().zip(system) {
            if let Some(value) = value {
                let _ = writeln!(lines, "  {label:8} {value}");
            }
        }
    }
    lines.push_str("\nStartup\n");
    for (at, label) in &rows {
        let _ = writeln!(lines, "  {label:35} +{:.2} s", secs(*at, first));
    }
    if let Some((at, _)) = &scene {
        let _ = writeln!(
            lines,
            "  {:35} +{:.2} s",
            "First 3D activity observed",
            secs(*at, first)
        );
    }
    if events[DRAINED].is_some() || render_wait.is_some() {
        lines.push_str("\nPipeline cache\n");
        if let (Some(queued), Some(drained)) = (events[QUEUED], events[DRAINED])
            && drained >= queued
        {
            let _ = writeln!(
                lines,
                "  Earlier pipelines queued to startup queue drained: {:.2} s",
                secs(drained, queued)
            );
        }
        for (label, value) in CACHE_LABELS.into_iter().zip(fields) {
            if let Some(value) = value {
                let _ = writeln!(lines, "  {label}: {value}");
            }
        }
        if let Some(ms) = render_wait {
            let _ = writeln!(lines, "  Pipeline wait during render setup: {ms} ms");
        }
    }
    if let Some((_, sample)) = &scene {
        let _ = writeln!(
            lines,
            "\nFirst 3D sample\n  {:.1} FPS | {} draws/frame",
            sample.fps, sample.draws
        );
    }
    lines.push_str("\nSummary\n");
    if scene.is_some() {
        lines.push_str("  3D rendering activity was observed.\n");
    } else {
        let _ = writeln!(lines, "  Last startup marker observed: {last}.");
        lines.push_str(if events[RENDER].is_none() {
            "  Render phases were not observed; first 3D activity not determined.\n"
        } else {
            "  No qualifying 3D sample after render setup.\n"
        });
    }
    if fields[2] == Some(0) && fields[3] == Some(0) {
        lines.push_str("  No pipelines were made without a blob and no shader cache misses were reported before the startup queue drained.\n");
    }
    if render_wait == Some(0) {
        lines.push_str("  No pipeline wait was recorded during render setup.\n");
    }
    if device_lost {
        lines.push_str("  GPU device removal was recorded.\n");
    }
    if let Some(exit) = exit {
        let _ = writeln!(lines, "  Title exit code: {exit}.");
    }
    lines.push_str("\nTimes are relative to the first timestamped log line.\nThe first 3D sample (500+ draws/frame after render setup) is not the exact first visible world frame.\n");
    Ok(lines)
}

#[cfg(test)]
mod tests {
    use super::*;

    // The lines as this base writes them (a first run's log, its paths and numbers changed); the
    // queued line coloured, as a console's log has every line.
    const LOG: &str = concat!(
        "2026-12-08T11:46:21.180225Z  INFO vodka::mods: C:\\Users\\private\\winmm.dll\r\n",
        "2026-12-08T11:46:22.100225Z  INFO larp_gpu::host: host device: D3D12 device made\r\n",
        "\x1b[2m2026-12-08T11:46:23.317866Z\x1b[0m \x1b[32m INFO\x1b[0m \x1b[2mlarp_gpu::pipeline::make\x1b[0m\x1b[2m:\x1b[0m pipelines: those of the title's creations in earlier runs are queued \x1b[3mlisted\x1b[0m\x1b[2m=\x1b[0m88599 \x1b[3mqueued\x1b[0m\x1b[2m=\x1b[0m88599 \x1b[3mms\x1b[0m\x1b[2m=\x1b[0m1335\r\n",
        "2026-12-08T12:04:57.590100Z  INFO larp_gpu::pipeline::blobs: pipelines: startup cache reuse checkpoint=\"startup\" shader_hits=19031 shader_misses=0 shader_store_failures=0 loaded_with_blob=1884 made_without=90274 no_entry=90274 damaged=0\r\n",
        "2026-12-08T12:04:57.590264Z  INFO larp_gpu::pipeline::make: pipelines: startup queue drained, switching to steady workers made=90274 skipped_with_blob=6976 manifest_skipped=0 kept_compute=2682\r\n",
        "2026-12-08T12:05:20.548600Z  INFO larp_gpu::pipeline::blobs: pipelines: render phases cache reuse checkpoint=\"render phases\" shader_hits=1 shader_misses=7 loaded_with_blob=2 made_without=3\r\n",
        "2026-12-08T12:05:20.548661Z  INFO larp_gpu::pipeline::make: pipelines: the title's render phases are built, it was held until every queued pipeline was made queued_at_its_start=0 ms=0 skipped_with_blob=1\r\n",
    );

    fn row(report: &str, label: &str) -> Option<String> {
        report
            .lines()
            .find_map(|line| line.trim_start().strip_prefix(label).map(|rest| rest.trim().to_owned()))
    }

    #[test]
    fn reports_intervals_and_counters_without_copying_log_text() {
        let report = summarize(LOG).unwrap();
        assert_eq!(row(&report, "D3D12 device ready").as_deref(), Some("+0.92 s"));
        assert_eq!(row(&report, "Startup pipeline queue drained").as_deref(), Some("+1116.41 s"));
        assert!(report.contains("Earlier pipelines queued to startup queue drained: 1114.27 s"));
        assert!(report.contains("Blobs loaded: 1884"));
        assert!(report.contains("Pipelines skipped (blob already on disk): 6976"));
        assert!(report.contains("Pipelines made without a blob: 90274"));
        assert!(report.contains("Shader cache misses: 0"));
        assert!(report.contains("Pipeline wait during render setup: 0 ms"));
        assert!(report.contains("No pipeline wait was recorded during render setup."));
        assert!(!report.contains("private"));
        // The old base's rows this one has no line for.
        for gone in ["Menu input released", "input release", "GPU busy", "Runtime", "Memory"] {
            assert!(!report.contains(gone), "{gone}: {report}");
        }
    }

    /// A first run stands at its render phases while the startup queue is still being made (the
    /// wait's `ms`), or reaches them before the queue is empty: the rows follow the times.
    #[test]
    fn the_queue_may_drain_after_the_render_phases() {
        let lines: Vec<&str> = LOG.lines().collect();
        let late = [lines[0], lines[1], lines[2], lines[5], lines[6], lines[3], lines[4]]
            .join("\n")
            .replace("2026-12-08T12:04:57.590", "2026-12-08T12:06:00.000")
            .replace("ms=0 skipped_with_blob=1", "ms=973826 skipped_with_blob=1");
        let report = summarize(&late).unwrap();
        let at = |label: &str| report.lines().position(|line| line.trim_start().starts_with(label)).expect(label);
        assert!(at("Title render phases ready") < at("Startup pipeline queue drained"), "{report}");
        assert!(at("Earlier pipelines queued") < at("Title render phases ready"), "{report}");
        assert_eq!(row(&report, "Startup pipeline queue drained").as_deref(), Some("+1178.82 s"));
        assert!(report.contains("Pipeline wait during render setup: 973826 ms"));
        assert!(report.contains("Last startup marker observed: Startup pipeline queue drained."));
        assert!(!report.contains("No pipeline wait was recorded"));
        // The counts are the startup's, not the later line's of the render phases.
        assert!(report.contains("Blobs loaded: 1884"));
        assert!(report.contains("Pipelines skipped (blob already on disk): 6976"));
    }

    #[test]
    fn incomplete_or_unusable_logs_do_not_invent_milestones() {
        let partial = LOG.lines().take(3).collect::<Vec<_>>().join("\n");
        let report = summarize(&partial).unwrap();
        assert!(report.contains("Last startup marker observed: Earlier pipelines queued"));
        assert!(!report.contains("Startup pipeline queue drained"));
        assert!(!report.contains("Title exit code"));
        assert!(!report.contains("Shader cache misses"));
        assert!(!report.contains("Pipeline cache"));
        assert!(summarize("").is_err());
        assert!(summarize(&LOG.repeat(2)).is_err());
        // The cache's line alone, cut off before the queue's: its counts stand for no row.
        let cut = LOG.lines().take(4).collect::<Vec<_>>().join("\n");
        assert!(!summarize(&cut).unwrap().contains("Blobs loaded"));
        let without_drain = LOG
            .lines()
            .filter(|line| !line.contains("startup queue drained"))
            .collect::<Vec<_>>()
            .join("\n");
        let report = summarize(&without_drain).unwrap();
        assert!(report.contains("Title render phases ready"));
        assert!(report.contains("Pipeline wait during render setup: 0 ms"));
        assert!(!report.contains("Blobs loaded"));
        assert!(!report.contains("No pipelines were made without a blob"));
        // An old base's log has the device's and the queue's lines, and no more is made of it.
        let old = concat!(
            "2026-12-08T11:46:22.100225Z INFO larp_gpu::host: host device: D3D12 device made\n",
            "2026-12-08T12:04:57.590264Z INFO larp_gpu::pipeline::make: pipelines: every queued one is made, the title gets its input created_without_blob=90274 shader_cache_misses=0\n",
        );
        let report = summarize(old).unwrap();
        assert!(report.contains("Last startup marker observed: D3D12 device ready."));
        assert!(!report.contains("90274"));
    }

    #[test]
    fn a_warm_start_says_that_nothing_was_made_again() {
        let warm = LOG.replace("made_without=90274", "made_without=0");
        assert!(summarize(&warm).unwrap().contains(
            "No pipelines were made without a blob and no shader cache misses were reported before the startup queue drained."
        ));
        assert!(!summarize(LOG).unwrap().contains("No pipelines were made without a blob"));
    }

    #[test]
    fn reads_the_unsigned_exit_code_run_prints() {
        // `run` prints the title's `u32` exit code, so crash and DXGI codes
        // are above `i32::MAX` in the log.
        for (printed, shown) in [
            ("2289696773", "-2005270523"),
            ("3221225477", "-1073741819"),
            ("0", "0"),
            ("-2005270523", "-2005270523"),
        ] {
            let report = summarize(&format!("{LOG}title exited with {printed}\n")).unwrap();
            assert!(
                report.contains(&format!("Title exit code: {shown}.")),
                "{printed}: {report}"
            );
        }
    }

    /// The mirrored log (`LARP_LOG_FILE`) has no printed line: the code is the one the title's
    /// exit logs.
    #[test]
    fn reads_the_exit_code_the_log_itself_has() {
        for (line, shown) in [
            ("larp_hle::modules::kernel: title: exits code=0 from=title+0x10", "0"),
            ("larp_hle::modules::kernel: title: exits code=-1073741819 from=title+0x10", "-1073741819"),
            ("larp_hle::modules::kernel: title: terminates the process code=2289696773 from=title+0x10", "-2005270523"),
        ] {
            let report = summarize(&format!("{LOG}2026-12-08T12:06:00.5Z  INFO {line}\n")).unwrap();
            assert!(report.contains(&format!("Title exit code: {shown}.")), "{line}: {report}");
        }
        for other in [
            "larp_hle::modules::kernel: title: aborts code=5",
            "larp_hle::modules::lifecycle: title: ending (did not finish suspending in time)",
            "vodka::mods: title: exits code=5",
        ] {
            let report = summarize(&format!("{LOG}2026-12-08T12:06:00.5Z  INFO {other}\n")).unwrap();
            assert!(!report.contains("Title exit code"), "{other}: {report}");
        }
    }

    #[test]
    fn takes_a_3d_sample_after_render_setup_and_shows_observed_outcome() {
        let fps = |at: &str, fps: &str, draws: u32| {
            format!(
                "{at} INFO larp_gpu::host: {fps} fps, 33.3 ms/frame (5.4 ms preparing: copies 0.7 ms 1.9 MB; 0.0 ms on the GPU; 0.0 ms copying back 0.0 MB), {draws} draws/frame; dropped per frame: 0 without a host pipeline (12 being made), 3 indirect executions\n"
            )
        };
        let log = format!(
            "cpu            Intel Core i9-14900K\nconsole        Xbox Series S\nmemory         /home/private\nlaunch         --execute; LARP_CACHE_DIR=/tmp/secret\n{LOG}{}{}{}{}",
            fps("2026-12-08T12:05:21Z", "30.0", 10),
            fps("\x1b[2m2026-12-08T12:05:29Z\x1b[0m", "26.4", 6934),
            fps("2026-12-08T12:05:34Z", "30.0", 10391),
            concat!(
                "2026-12-08T12:05:35Z ERROR larp_gpu::host: host GPU device removed after a submission of 3 lists\n",
                "title exited with -2005270523\n",
            )
        );
        let early = fps("2026-12-08T12:05:19Z", "60.0", 700);
        let log = log.replace(
            "2026-12-08T12:05:20.548661Z",
            &format!("{early}2026-12-08T12:05:20.548661Z"),
        );
        let report = summarize(&log).unwrap();
        assert!(report.contains("Profile  Xbox Series S"));
        // No line of this base's says the processor: an old log's is not a row.
        assert!(!report.contains("i9-14900K"));
        assert!(!report.contains("private"));
        assert!(!report.contains("LARP_CACHE_DIR"));
        assert!(!report.contains("secret"));
        assert!(!report.contains("700 draws/frame"));
        assert_eq!(row(&report, "First 3D activity observed").as_deref(), Some("+1147.82 s"));
        assert!(report.contains("\nFirst 3D sample\n  26.4 FPS | 6934 draws/frame\n"));
        assert!(report.contains("3D rendering activity was observed."));
        assert!(report.contains("GPU device removal was recorded"));
        assert!(report.contains("Title exit code: -2005270523"));
        let copy_failure = log.replace(
            "host GPU device removed after a submission of 3 lists",
            "copy queue: submission failed; device removed: DXGI_ERROR_DEVICE_REMOVED",
        );
        assert!(
            summarize(&copy_failure)
                .unwrap()
                .contains("GPU device removal was recorded")
        );
        let no_render = log
            .lines()
            .filter(|line| !line.contains("render phases are built"))
            .collect::<Vec<_>>()
            .join("\n");
        let partial = summarize(&no_render).unwrap();
        assert!(partial.contains("first 3D activity not determined"));
        assert!(!partial.contains("First 3D sample"));
    }

    /// The build and the card are the log's own lines; a value with a path or an address in it
    /// is left out.
    #[test]
    fn names_the_build_and_the_card_and_drops_a_path_or_an_address() {
        let build = "\x1b[2m2026-12-08T11:46:20Z\x1b[0m \x1b[32m INFO\x1b[0m \x1b[2mvodka\x1b[0m\x1b[2m:\x1b[0m vodka build \x1b[3mversion\x1b[0m\x1b[2m=\x1b[0m\"0.7.7\" \x1b[3mbuild\x1b[0m\x1b[2m=\x1b[0m\"VODKA-BUILD-ID:linkoarts-0.48.36;\"\n";
        let card = "2026-12-08T11:46:21Z  INFO larp_gpu::host: host device: selected hardware adapter name=NVIDIA GeForce RTX 4060 luid=00000000:0000f2da usage=Gameplay driver_umd=32.0.16.2147 nvidia=\"621.47\" vendor=0x10de device=0x2882 vram_mib=7956 rdna2=false\n";
        let report = summarize(&format!("{build}{card}{LOG}")).unwrap();
        assert!(report.contains("\nSystem\n  Build    0.7.7 (linkoarts-0.48.36)\n  GPU      NVIDIA GeForce RTX 4060, 7956 MiB\n"), "{report}");
        // Times count from the first line, which is now the build's.
        assert_eq!(row(&report, "D3D12 device ready").as_deref(), Some("+2.10 s"));
        let odd = card.replace("NVIDIA GeForce RTX 4060", "name@example.com");
        let report = summarize(&format!("{build}{odd}{LOG}")).unwrap();
        assert!(report.contains("Build    0.7.7"));
        assert!(!report.contains("example.com"));
        assert!(!report.contains("GPU "));
        let report = summarize(&format!("console        C:\\Users\\private\n{LOG}")).unwrap();
        assert!(!report.contains("System"));
        assert_eq!(build_of("version=\"0.7.7\" build=\"VODKA-BUILD-ID:;\"").as_deref(), Some("0.7.7"));
        assert_eq!(build_of("build=\"VODKA-BUILD-ID:dev;\""), None);
        assert_eq!(adapter_of("AMD Radeon RX 7800 XT luid=1:2 vram_mib=16200").as_deref(), Some("AMD Radeon RX 7800 XT, 16200 MiB"));
        assert_eq!(adapter_of("Some Card luid=1:2").as_deref(), Some("Some Card"));
        assert_eq!(adapter_of("Some Card"), None);
    }

    #[test]
    fn keeps_a_lone_at_sign_and_drops_an_address() {
        assert!(shareable("Intel(R) Core(TM) i7-8750H CPU @ 2.20GHz, 12 logical processors"));
        assert!(!shareable("name@example.com"));
        assert!(!shareable("C:\\Games"));
        assert!(!shareable("a/b"));
        assert!(!shareable("tab\there"));
        assert!(!shareable(""));
    }

    #[test]
    fn timestamp_crosses_midnight_and_leap_day() {
        let before = timestamp("2024-02-29T23:59:59.899999999Z").unwrap();
        let after = timestamp("2024-03-01T00:00:00.1Z").unwrap();
        assert_eq!(after - before, 201);
        assert!(timestamp("2100-02-29T00:00:00Z").is_none());
    }

    #[test]
    fn finds_newest_log_in_current_folder_or_package() {
        let root = std::env::temp_dir().join(format!("larp-startup-report-{}", std::process::id()));
        let _ = fs::remove_dir_all(&root);
        let bin = root.join("package/bin");
        let cwd = root.join("current");
        let package_log = root.join("package/logs/play.log");
        let cwd_log = cwd.join("logs/play.log");
        for path in [&package_log, &cwd_log] {
            fs::create_dir_all(path.parent().unwrap()).unwrap();
            fs::write(path, "").unwrap();
        }
        let set = |path: &Path, seconds| {
            let file = File::options().write(true).open(path).unwrap();
            file.set_modified(UNIX_EPOCH + std::time::Duration::from_secs(seconds))
                .unwrap();
        };
        set(&cwd_log, 10);
        set(&package_log, 20);
        assert_eq!(find_log(&cwd, &bin), Some(package_log.clone()));
        // LinkoArts' package: the program in `runner`, the mirrored log beside the launcher's.
        let runner = root.join("package/runner");
        let game_log = root.join("package/logs/game.log");
        fs::write(&game_log, "").unwrap();
        set(&game_log, 30);
        assert_eq!(find_log(&cwd, &runner), Some(game_log.clone()));
        assert_eq!(find_log(&cwd, &bin), Some(game_log.clone()));
        // A folder of another name is not a package's: only its own `logs` and the current one's.
        assert_eq!(find_log(&cwd, &root.join("package/tools")), Some(cwd_log.clone()));
        fs::remove_file(game_log).unwrap();
        fs::remove_file(package_log).unwrap();
        assert_eq!(find_log(&cwd, &bin), Some(cwd_log));
        fs::remove_dir_all(root).unwrap();
    }
}
