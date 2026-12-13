//! The mods' own log (`mods\ViceHook.log`: ViceHook, Kerosene and the online mod write there) in
//! a player's report, the players' names in it replaced. A report of the game's log said nothing
//! of the online mod: why a lobby dropped, how long its passes took, which version a player ran.

use std::collections::{BTreeMap, BTreeSet};
use std::time::{Duration, SystemTime};

/// The most of a report the mods' log may take.
pub(crate) const MOD_LOG_MAX: usize = 8 * 1024;

/// The mods' log is taken only when it was written this recently (by the game just ended).
const FRESH: Duration = Duration::from_secs(30 * 60);

/// The longest line kept whole.
const LINE_MAX: usize = 400;

fn log_file() -> std::path::PathBuf {
    super::linko::package_dir()
        .join("mods")
        .join("ViceHook.log")
}

/// The part of a report for the mods' log, or empty when there is none fresh.
pub(crate) fn part() -> String {
    let file = log_file();
    let fresh = std::fs::metadata(&file)
        .and_then(|m| m.modified())
        .ok()
        .and_then(|at| SystemTime::now().duration_since(at).ok())
        .is_some_and(|age| age < FRESH);
    if !fresh {
        return String::new();
    }
    let Ok(bytes) = std::fs::read(&file) else {
        return String::new();
    };
    let text = String::from_utf8_lossy(&bytes);
    let own = super::mods::multi_name();
    summary(&text, own.as_deref(), MOD_LOG_MAX)
}

/// The names of the players a line of the online mod names, as it writes them.
fn names_in(line: &str, names: &mut BTreeSet<String>) {
    let body = line.split_once("] ").map_or(line, |(_, rest)| rest);
    let mut add = |name: &str| {
        let name = name.trim();
        if !name.is_empty() && name.len() <= 64 && !name.contains(' ') {
            names.insert(name.to_owned());
        }
    };
    if let Some(rest) = body.strip_prefix("multi: ") {
        for end in [" joined", " left"] {
            if let Some(name) = rest.strip_suffix(end) {
                // "multi: player left" says no name.
                if name != "player" {
                    add(name);
                }
            }
        }
        if let Some(rest) = rest.strip_prefix("renaming to ") {
            add(rest.split(';').next().unwrap_or(""));
        }
    }
    if let Some(rest) = body.strip_prefix("remote ped for ") {
        add(rest.split(' ').next().unwrap_or(""));
    }
    if let Some(rest) = body.strip_prefix("double ") {
        add(rest.split(' ').next().unwrap_or(""));
    }
    for end in [" is in a car", " is on foot"] {
        if let Some(name) = body.strip_suffix(end) {
            add(name);
        }
    }
    if let Some((name, _)) = body.split_once(" carries ") {
        add(name);
    }
    if let Some((before, _)) = body.split_once("'s copy") {
        add(before.rsplit(' ').next().unwrap_or(""));
    }
    if let Some((before, _)) = body.split_once("'s items") {
        add(before.rsplit(' ').next().unwrap_or(""));
    }
}

/// `text` with every name in `names` (longest first) put as "player N", where it stands as a
/// word of its own (a short name is not taken out of the middle of another word).
fn without_names(text: &str, names: &[(String, String)]) -> String {
    let mut out = text.to_owned();
    for (name, instead) in names {
        out = replace_word(&out, name, instead);
    }
    out
}

fn replace_word(text: &str, word: &str, instead: &str) -> String {
    let wordy = |c: Option<char>| c.is_some_and(|c| c.is_alphanumeric() || c == '_' || c == '-');
    let mut out = String::with_capacity(text.len());
    let mut rest = text;
    while let Some(at) = rest.find(word) {
        let before = rest[..at].chars().next_back();
        let after = rest[at + word.len()..].chars().next();
        out.push_str(&rest[..at]);
        if wordy(before) || wordy(after) {
            out.push_str(word);
        } else {
            out.push_str(instead);
        }
        rest = &rest[at + word.len()..];
    }
    out.push_str(rest);
    out
}

/// A line's kind: its text without its time and with its numbers taken out.
fn kind(line: &str) -> String {
    let body = line.split_once("] ").map_or(line, |(_, rest)| rest);
    let mut out = String::new();
    let mut in_number = false;
    for c in body.chars() {
        if c.is_ascii_digit() {
            if !in_number {
                out.push('#');
            }
            in_number = true;
        } else {
            in_number = false;
            out.push(c);
        }
    }
    out
}

fn short(line: &str) -> String {
    if line.len() <= LINE_MAX {
        return line.to_owned();
    }
    let mut cut = LINE_MAX;
    while !line.is_char_boundary(cut) {
        cut -= 1;
    }
    format!("{} …", &line[..cut])
}

/// What of the mods' log goes in a report, at most `max` bytes: its start (versions, settings,
/// the lobby), the online mod's own lines (`multi:`, the passes' timing, the street), the
/// problems, how often each kind of line came, and its last lines. The players' names (and
/// `own`, this player's) are "player N" throughout.
pub(crate) fn summary(text: &str, own: Option<&str>, max: usize) -> String {
    let lines: Vec<&str> = text.lines().filter(|l| !l.trim().is_empty()).collect();
    if lines.is_empty() {
        return String::new();
    }
    let mut found = BTreeSet::new();
    for line in &lines {
        names_in(line, &mut found);
    }
    if let Some(own) = own.map(str::trim).filter(|n| !n.is_empty()) {
        found.insert(own.to_owned());
    }
    let mut names: Vec<String> = found.into_iter().collect();
    // Longer names first, so one that holds another is replaced whole.
    names.sort_by_key(|n| std::cmp::Reverse(n.len()));
    let names: Vec<(String, String)> = names
        .into_iter()
        .enumerate()
        .map(|(i, n)| {
            let instead = if own.is_some_and(|o| o.trim() == n) {
                "<this player>".to_owned()
            } else {
                format!("<player {}>", i + 1)
            };
            (n, instead)
        })
        .collect();
    let lines: Vec<String> = lines
        .iter()
        .map(|l| short(&without_names(l, &names)))
        .collect();
    let mut taken = BTreeSet::new();
    let mut parts: Vec<(&str, Vec<String>)> = Vec::new();
    let take = |list: Vec<String>, taken: &mut BTreeSet<String>| -> Vec<String> {
        list.into_iter()
            .filter(|l| taken.insert(l.clone()))
            .collect()
    };
    let start: Vec<String> = lines.iter().take(25).cloned().collect();
    parts.push(("Start", take(start, &mut taken)));
    let own_lines: Vec<String> = lines
        .iter()
        .filter(|l| {
            let b = l.split_once("] ").map_or(l.as_str(), |(_, r)| r);
            b.starts_with("multi: ") || b.starts_with("load: ") || b.starts_with("entities: ")
        })
        .cloned()
        .collect();
    let skip = own_lines.len().saturating_sub(45);
    parts.push(("Online", take(own_lines[skip..].to_vec(), &mut taken)));
    let problem = |l: &String| {
        let low = l.to_ascii_lowercase();
        [
            "error",
            "fail",
            "panic",
            "refused",
            "missing",
            "could not",
            "not loaded",
            "timed out",
            "warn",
        ]
        .iter()
        .any(|w| low.contains(w))
    };
    let mut seen_kinds = BTreeSet::new();
    let problems: Vec<String> = lines
        .iter()
        .filter(|l| problem(l))
        .filter(|l| seen_kinds.insert(kind(l)))
        .cloned()
        .collect();
    let skip = problems.len().saturating_sub(25);
    parts.push((
        "Problems (each kind once)",
        take(problems[skip..].to_vec(), &mut taken),
    ));
    let mut counts: BTreeMap<String, usize> = BTreeMap::new();
    for line in &lines {
        *counts.entry(kind(line)).or_default() += 1;
    }
    let mut counts: Vec<(String, usize)> = counts.into_iter().filter(|(_, n)| *n >= 20).collect();
    counts.sort_by_key(|(_, n)| std::cmp::Reverse(*n));
    let often: Vec<String> = counts
        .into_iter()
        .take(12)
        .map(|(k, n)| format!("{n}x {}", short(&k)))
        .collect();
    parts.push(("Most frequent lines", often));
    let skip = lines.len().saturating_sub(25);
    parts.push(("Last lines", take(lines[skip..].to_vec(), &mut taken)));
    let mut out = String::from("== Mods' log (mods\\ViceHook.log, players' names replaced)\n");
    for (title, list) in parts {
        if list.is_empty() {
            continue;
        }
        let head = format!("-- {title}\n");
        if out.len() + head.len() > max {
            break;
        }
        out.push_str(&head);
        for line in list {
            if out.len() + line.len() + 1 > max {
                break;
            }
            out.push_str(&line);
            out.push('\n');
        }
    }
    out
}

#[cfg(test)]
mod tests {
    use super::summary;

    #[test]
    fn the_players_names_are_left_out_and_the_online_lines_kept() {
        let log = "[20:46:58.588] ViceHook 0.3.2\n\
                   [20:47:00.266] Kerosene Multi 1.1.1 on america\n\
                   [20:47:01.619] multi: host of lobby SDAMSU (1 players)\n\
                   [20:48:18.039] remote ped for Vasya (0x6B13B6B43F959856)\n\
                   [20:48:19.000] multi: Vasya joined\n\
                   [20:48:20.000] Vasya is in a car\n\
                   [20:48:21.000] outfit: Vasya's copy dressed (3 of 4 items)\n\
                   [20:48:22.000] load: 30 passes a second, 2.13 ms each, the longest 40.0 ms\n\
                   [20:48:23.000] multi: node error 500: server failed\n\
                   [20:48:24.000] multi: renaming to Me; rejoining the lobby\n\
                   [20:48:25.000] multi: Petya left\n";
        let out = summary(log, Some("Me"), 8 * 1024);
        for name in ["Vasya", "Petya", "Me;"] {
            assert!(!out.contains(name), "{name} in {out}");
        }
        assert!(out.contains("<this player>"), "{out}");
        assert!(out.contains("load: 30 passes a second"), "{out}");
        assert!(out.contains("multi: node error 500"), "{out}");
        assert!(out.contains("Kerosene Multi 1.1.1"), "{out}");
        assert!(summary(&log.repeat(400), None, 2048).len() <= 2048);
        // A short name stays inside other words.
        assert!(
            summary("[1] multi: Me joined\n[2] Menu opened\n", None, 1024).contains("Menu opened")
        );
        assert_eq!(summary("", None, 100), "");
    }
}
