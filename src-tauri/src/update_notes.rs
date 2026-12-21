//! Read-only, lazy GitHub comparisons. No git fetch, build, or install writes.
use serde::{Deserialize, Serialize};
use std::{
    collections::HashMap,
    io::Read,
    sync::{Mutex, OnceLock},
    time::{Duration, Instant},
};

pub(crate) type Key = (String, Option<String>, String, String);
#[derive(Clone, Serialize)]
pub(crate) struct Notes {
    base: String,
    head: String,
    url: String,
    total: usize,
    files: usize,
    partial: bool,
    category: &'static str,
    commits: Vec<Commit>,
    /// LinkoArts build: its releases' own texts between the installed and the new one, newest
    /// first, in place of commits (its versions are tags of releases, not commits).
    #[serde(skip_serializing_if = "Option::is_none")]
    releases: Option<Vec<ReleaseNote>>,
}
#[derive(Clone, Debug, PartialEq, Serialize)]
struct ReleaseNote {
    /// "0.48.16".
    version: String,
    /// The release's text, Markdown as RELEASE.md has it; none when only its number is known.
    text: Option<String>,
}
#[derive(Clone, Serialize)]
struct Commit {
    sha: String,
    title: String,
    parent_count: usize,
}
#[derive(Deserialize)]
struct Compare {
    status: String,
    total_commits: usize,
    commits: Vec<ApiCommit>,
    files: Vec<File>,
    base_commit: Sha,
    merge_base_commit: Sha,
}
#[derive(Deserialize)]
struct Sha {
    sha: String,
}
#[derive(Deserialize)]
struct ApiCommit {
    sha: String,
    parents: Vec<Sha>,
    commit: Message,
}
#[derive(Deserialize)]
struct Message {
    message: String,
}
#[derive(Deserialize)]
struct File {
    filename: String,
    previous_filename: Option<String>,
}
type Cached = (Instant, Result<Notes, String>);
static CACHE: OnceLock<Mutex<HashMap<Key, Cached>>> = OnceLock::new();

fn sha(s: &str) -> bool {
    s.len() == 40 && s.bytes().all(|b| b.is_ascii_hexdigit())
}
fn repository(s: &str) -> Option<&str> {
    let s = s
        .strip_prefix("https://github.com/")
        .unwrap_or(s)
        .trim_end_matches(".git");
    let parts: Vec<_> = s.split('/').collect();
    (parts.len() == 2
        && parts.iter().all(|p| {
            !p.is_empty()
                && *p != "."
                && *p != ".."
                && p.bytes()
                    .all(|b| b.is_ascii_alphanumeric() || b"-_.".contains(&b))
        }))
    .then_some(s)
}

pub(crate) fn get(key: Key) -> Result<Notes, String> {
    // Serialize requests on a blocking worker: simultaneous opens share one request.
    // Bound both cache and traffic; failures are cached too (including rate limits).
    let mut cache = CACHE.get_or_init(Default::default).lock().unwrap();
    cached(&mut cache, key, fetch)
}

fn cached(
    cache: &mut HashMap<Key, Cached>,
    key: Key,
    fetch: impl FnOnce(&Key) -> Result<Notes, String>,
) -> Result<Notes, String> {
    let ttl = Duration::from_secs(15 * 60);
    cache.retain(|_, (at, _)| at.elapsed() < ttl);
    if let Some((_, result)) = cache.get(&key) {
        return result.clone();
    }
    if cache.len() >= 32 {
        return Err("rateLimit".into());
    }
    let result = fetch(&key);
    cache.insert(key, (Instant::now(), result.clone()));
    result
}

fn fetch(key: &Key) -> Result<Notes, String> {
    let (repo, _, base, head) = key;
    if crate::launcher::linko::is(repo) {
        let russian = crate::i18n::current() == crate::i18n::Locale::Ru;
        return linko_notes(base, head, russian);
    }
    let repo = crate::launcher::linko::on_github(repository(repo).ok_or("unavailable")?);
    if !sha(base) || !sha(head) {
        return Err("missingBase".into());
    }
    let endpoint =
        format!("https://api.github.com/repos/{repo}/compare/{base}...{head}?per_page=100");
    let response = ureq::AgentBuilder::new()
        .timeout(Duration::from_secs(15))
        .redirects(0)
        .build()
        .get(&endpoint)
        .set("User-Agent", crate::brand::USER_AGENT)
        .set("Accept", "application/vnd.github+json")
        .call()
        .map_err(|e| {
            match e {
                ureq::Error::Status(403 | 429, _) => "rateLimit",
                ureq::Error::Status(404 | 422, _) => "missingBase",
                _ => "error",
            }
            .to_string()
        })?;
    let mut bytes = Vec::new();
    response
        .into_reader()
        .take(2_000_001)
        .read_to_end(&mut bytes)
        .map_err(|_| "error")?;
    if bytes.len() > 2_000_000 {
        return Err("unavailable".into());
    }
    let data: Compare = serde_json::from_slice(&bytes).map_err(|_| "error")?;
    summarize(repo, base, head, data)
}

fn maintenance(path: &str) -> bool {
    path.starts_with(".github/")
        || path.starts_with("docs/")
        || matches!(
            path,
            "README.md" | "LICENSE" | "LICENSE.md" | ".gitignore" | "CONTRIBUTING.md" | "AGENTS.md"
        )
}
fn summarize(repo: &str, base: &str, head: &str, data: Compare) -> Result<Notes, String> {
    // A three-dot comparison is only the installed-to-new delta for a fast forward.
    if data.status != "ahead" || data.base_commit.sha != base || data.merge_base_commit.sha != base
    {
        return Err("diverged".into());
    }
    let partial = data.files.len() >= 300 || data.total_commits > data.commits.len();
    let category = if !partial
        && !data.files.is_empty()
        && data.files.iter().all(|f| {
            maintenance(&f.filename) && f.previous_filename.as_deref().is_none_or(maintenance)
        }) {
        "maintenance"
    } else {
        "other"
    };
    Ok(Notes {
        base: base.into(),
        head: head.into(),
        url: format!("https://github.com/{repo}/compare/{base}...{head}"),
        total: data.total_commits,
        files: data.files.len(),
        partial,
        category,
        commits: data
            .commits
            .into_iter()
            .take(100)
            .map(|c| Commit {
                sha: c.sha,
                parent_count: c.parents.len(),
                title: c.commit.message.lines().next().unwrap_or("").to_owned(),
            })
            .collect(),
        releases: None,
    })
}

/// A release of LinkoArts build as GitHub lists it: its tag and its text (the build's
/// `linkoarts/RELEASE.md`, every version's part of it, English then `## Русский`).
#[derive(Deserialize)]
struct BuildRelease {
    tag_name: String,
    #[serde(default)]
    draft: bool,
    #[serde(default)]
    body: Option<String>,
}

/// What is new from the installed release `base` to `head` ("v0.48.11" → "v0.48.16"): the
/// releases' texts from GitHub's list (or the one kept from an earlier look, when GitHub does
/// not answer), else at least the new version's number from the MurCHAT mirror.
fn linko_notes(base: &str, head: &str, russian: bool) -> Result<Notes, String> {
    let max_age = Duration::from_secs(300);
    let releases = crate::github::releases(max_age)
        .ok()
        .and_then(|list| serde_json::from_str::<Vec<BuildRelease>>(&list).ok());
    let notes = match releases {
        Some(releases) => between(&releases, base, head, russian),
        // Neither GitHub nor a list kept from it: the mirror names the newest build, no texts.
        None => match crate::mirror::item("build") {
            Ok(item) if item.tag.eq_ignore_ascii_case(head) => vec![ReleaseNote {
                version: version_of(head).to_owned(),
                text: None,
            }],
            _ => return Err("offline".into()),
        },
    };
    Ok(Notes {
        base: base.into(),
        head: head.into(),
        url: format!(
            "https://github.com/{}/releases",
            crate::launcher::linko::GITHUB
        ),
        total: notes.len(),
        files: 0,
        partial: notes.iter().any(|note| note.text.is_none()),
        category: "other",
        commits: Vec::new(),
        releases: Some(notes),
    })
}

/// "v0.48.16" → "0.48.16".
fn version_of(tag: &str) -> &str {
    tag.strip_prefix(['v', 'V']).unwrap_or(tag)
}

/// A version's numbers ("0.48" and "0.48.0" are the same); none for what is no version.
fn numbers(version: &str) -> Option<Vec<u64>> {
    let mut parts: Vec<u64> = version
        .split('.')
        .map(|part| part.parse().ok())
        .collect::<Option<_>>()?;
    while parts.len() > 1 && parts.last() == Some(&0) {
        parts.pop();
    }
    Some(parts)
}

/// The releases after `base` up to `head`, newest first, each with its text in the player's
/// language: from `head`'s own text, which carries every version's part, else from the
/// release's own. A version only listed (a release whose text was not read) keeps its number.
fn between(releases: &[BuildRelease], base: &str, head: &str, russian: bool) -> Vec<ReleaseNote> {
    let (Some(from), Some(to)) = (numbers(version_of(base)), numbers(version_of(head))) else {
        return Vec::new();
    };
    let wanted = |version: &str| numbers(version).is_some_and(|v| v > from && v <= to);
    let mut found: Vec<(Vec<u64>, ReleaseNote)> = Vec::new();
    let mut add = |version: &str, text: Option<String>| {
        let Some(key) = numbers(version).filter(|_| wanted(version)) else {
            return;
        };
        match found.iter_mut().find(|(k, _)| *k == key) {
            Some((_, note)) if note.text.is_none() => note.text = text,
            Some(_) => {}
            None => found.push((
                key,
                ReleaseNote {
                    version: version.to_owned(),
                    text,
                },
            )),
        }
    };
    let releases: Vec<&BuildRelease> = releases
        .iter()
        .filter(|r| !r.draft && version_of(&r.tag_name).starts_with(|c: char| c.is_ascii_digit()))
        .collect();
    let newest = releases
        .iter()
        .find(|r| r.tag_name.eq_ignore_ascii_case(head))
        .copied();
    for release in newest.into_iter().chain(releases.iter().copied()) {
        for (version, text) in parts(release.body.as_deref().unwrap_or(""), russian) {
            add(&version, Some(text));
        }
    }
    for release in &releases {
        add(version_of(&release.tag_name), None);
    }
    // The new release itself, even when the list read is older than it.
    add(version_of(head), None);
    found.sort_by(|a, b| b.0.cmp(&a.0));
    found.into_iter().map(|(_, note)| note).collect()
}

/// RELEASE.md's part for each version, in the player's language: the English part comes first
/// and the Russian one after `## Русский`. A part starts at a quoted line in bold that begins with
/// the version (`> **0.48.16: …**`) and ends at the next one, a heading or a rule.
fn parts(body: &str, russian: bool) -> Vec<(String, String)> {
    let lines: Vec<&str> = body.lines().collect();
    let russian_at = lines
        .iter()
        .position(|line| line.trim_end() == "## Русский");
    let section = match (russian, russian_at) {
        (true, Some(at)) => &lines[at + 1..],
        (_, Some(at)) => &lines[..at],
        (_, None) => &lines[..],
    };
    let mut out: Vec<(String, Vec<String>)> = Vec::new();
    let mut open = false;
    for line in section {
        if let Some(version) = part_start(line) {
            out.push((version, Vec::new()));
            open = true;
        } else if line.starts_with('#') || line.trim() == "---" {
            open = false;
            continue;
        }
        if !open {
            continue;
        }
        let text = line
            .trim_start_matches('>')
            .strip_prefix(' ')
            .unwrap_or(line.trim_start_matches('>'));
        if let Some((_, lines)) = out.last_mut() {
            lines.push(text.trim_end().to_owned());
        }
    }
    out.into_iter()
        .map(|(version, lines)| (version, lines.join("\n").trim().to_owned()))
        .filter(|(_, text)| !text.is_empty())
        .collect()
}

/// `> **0.48.16: …` or `> **0.41 fixes …` → "0.48.16"; a version that is only mentioned in bold
/// (`> **0.7.5**: …`, the launcher's) starts no part.
fn part_start(line: &str) -> Option<String> {
    let rest = line.strip_prefix('>')?.trim_start().strip_prefix("**")?;
    let end = rest
        .find(|c: char| !(c.is_ascii_digit() || c == '.'))
        .unwrap_or(rest.len());
    let version = rest[..end].trim_end_matches('.');
    let after = rest[end..].chars().next();
    (numbers(version).is_some() && version.contains('.') && matches!(after, Some(':' | ' ')))
        .then(|| version.to_owned())
}

#[cfg(test)]
mod tests {
    use super::*;

    /// RELEASE.md as the build's releases carry it, from 0.48.11 to 0.48.16.
    fn body(newest: u32) -> String {
        let mut text = String::from("**English** · [Русский ниже](#русский)\n\n");
        for n in (11..=newest).rev() {
            text += &format!("> **0.48.{n}: fix {n}.** Details of {n},\n> on two lines.\n\n");
        }
        text += "> **0.44: keys.** Old.\n> **0.7.5**: the launcher's, in 0.44's part.\n\n### Earlier, in 0.38\n\nNot a part.\n\n## Русский\n\n";
        for n in (11..=newest).rev() {
            text += &format!("> **0.48.{n}: правка {n}.** Подробно о {n}.\n\n");
        }
        text + "---\n\nLinkoArts-build.zip  SHA-256 `abc`\n"
    }

    fn release(tag: &str, body: Option<String>) -> BuildRelease {
        BuildRelease {
            tag_name: tag.into(),
            draft: false,
            body,
        }
    }

    #[test]
    fn linkoarts_build_says_what_is_new_from_its_releases_texts() {
        let list: Vec<BuildRelease> = (11..=16)
            .rev()
            .map(|n| release(&format!("v0.48.{n}"), Some(body(n))))
            .chain([release(
                "launcher-v0.8.8",
                Some("> **0.8.8: the launcher.**".into()),
            )])
            .collect();
        let ru = between(&list, "v0.48.11", "v0.48.16", true);
        let versions: Vec<&str> = ru.iter().map(|n| n.version.as_str()).collect();
        assert_eq!(
            versions,
            ["0.48.16", "0.48.15", "0.48.14", "0.48.13", "0.48.12"]
        );
        assert_eq!(
            ru[0].text.as_deref(),
            Some("**0.48.16: правка 16.** Подробно о 16.")
        );
        let en = between(&list, "v0.48.11", "v0.48.16", false);
        assert_eq!(
            en[4].text.as_deref(),
            Some("**0.48.12: fix 12.** Details of 12,\non two lines.")
        );
        // One step, and nothing when the installed one is the newest or newer.
        assert_eq!(between(&list, "v0.48.15", "v0.48.16", false).len(), 1);
        assert!(between(&list, "v0.48.16", "v0.48.16", false).is_empty());
        // The launcher's own version in bold is no part, and the file list after the rule none.
        let old = parts(&body(16), false);
        assert_eq!(
            old.last().unwrap(),
            &(
                "0.44".to_owned(),
                "**0.44: keys.** Old.\n**0.7.5**: the launcher's, in 0.44's part.".to_owned()
            )
        );
        assert!(parts(&body(16), true)
            .iter()
            .all(|(_, text)| !text.contains("SHA-256")));
        // A text that does not say "## Русский": its English part for everyone.
        assert_eq!(
            parts("> **0.48.12: only English.**", true),
            [(
                "0.48.12".to_owned(),
                "**0.48.12: only English.**".to_owned()
            )]
        );
    }

    #[test]
    fn linkoarts_build_versions_without_a_text_keep_their_numbers() {
        // The list kept from an earlier look knows 0.48.14 at most; the mirror says 0.48.16.
        let kept = vec![
            release("v0.48.14", Some(body(14))),
            release("v0.48.13", None),
            release("v0.48.12", Some(String::new())),
        ];
        let notes = between(&kept, "v0.48.11", "v0.48.16", true);
        let got: Vec<(&str, bool)> = notes
            .iter()
            .map(|n| (n.version.as_str(), n.text.is_some()))
            .collect();
        assert_eq!(
            got,
            [
                ("0.48.16", false),
                ("0.48.14", true),
                ("0.48.13", true),
                ("0.48.12", true)
            ]
        );
        // A text is found in another release's body when the release's own has none.
        assert_eq!(
            notes[2].text.as_deref(),
            Some("**0.48.13: правка 13.** Подробно о 13.")
        );
        // Versions compare by number, not by letters: 0.48.9 is before 0.48.10.
        let list = vec![
            release("v0.48.10", None),
            release("v0.48.9", None),
            release("v0.48", None),
        ];
        let got: Vec<String> = between(&list, "v0.48", "v0.48.10", false)
            .into_iter()
            .map(|n| n.version)
            .collect();
        assert_eq!(got, ["0.48.10", "0.48.9"]);
        assert!(between(&list, "zip", "v0.48.10", false).is_empty());
    }
    fn comparison(status: &str, paths: &[(&str, Option<&str>)]) -> Compare {
        Compare {
            status: status.into(),
            total_commits: 2,
            base_commit: Sha {
                sha: "a".repeat(40),
            },
            merge_base_commit: Sha {
                sha: "a".repeat(40),
            },
            commits: (0..2)
                .map(|_| ApiCommit {
                    sha: "b".repeat(40),
                    parents: vec![Sha {
                        sha: "a".repeat(40),
                    }],
                    commit: Message {
                        message: "Title\nBody".into(),
                    },
                })
                .collect(),
            files: paths
                .iter()
                .map(|(p, old)| File {
                    filename: (*p).into(),
                    previous_filename: old.map(str::to_owned),
                })
                .collect(),
        }
    }
    #[test]
    fn workflows_are_maintenance_without_runtime_claims() {
        let n = summarize(
            "owner/repo",
            &"a".repeat(40),
            &"b".repeat(40),
            comparison("ahead", &[(".github/workflows/game-requests.yml", None)]),
        )
        .unwrap();
        assert_eq!(n.category, "maintenance");
        assert_eq!(n.files, 1);
        assert_eq!(n.total, 2);
        assert_eq!(n.commits[0].title, "Title");
        assert!(n
            .url
            .ends_with(&format!("{}...{}", "a".repeat(40), "b".repeat(40))));
    }

    #[test]
    fn parent_counts_and_complete_titles_survive_the_comparison() {
        let mut c = comparison("ahead", &[("src/game.cpp", None)]);
        let long_title = format!("Merge is only a word here: {}", "long title ".repeat(50));
        c.commits[0].commit.message = format!("{long_title}\n\nBody is not a title");
        c.commits[1].commit.message = "Integrate changes without a merge prefix".into();
        c.commits[1].parents.push(Sha {
            sha: "c".repeat(40),
        });
        let n = summarize("o/r", &"a".repeat(40), &"b".repeat(40), c).unwrap();
        assert_eq!(n.total, 2);
        assert_eq!(n.commits[0].parent_count, 1);
        assert_eq!(n.commits[0].title, long_title);
        assert_eq!(n.commits[1].parent_count, 2);
        let json = serde_json::to_value(&n).unwrap();
        assert_eq!(json["commits"][1]["parent_count"], 2);
    }

    #[test]
    fn github_parents_are_required_instead_of_guessing_from_titles() {
        let c: ApiCommit = serde_json::from_str(r#"{"sha":"abc","parents":[{"sha":"one"},{"sha":"two"},{"sha":"three"}],"commit":{"message":"Integrate"}}"#).unwrap();
        assert_eq!(c.parents.len(), 3);
        assert!(serde_json::from_str::<ApiCommit>(
            r#"{"sha":"abc","commit":{"message":"Merge branch"}}"#
        )
        .is_err());
    }
    #[test]
    fn unknown_and_renamed_source_are_not_maintenance() {
        for paths in [
            vec![("src/game.cpp", None)],
            vec![("docs/old.cpp", Some("src/game.cpp"))],
        ] {
            assert_eq!(
                summarize(
                    "o/r",
                    &"a".repeat(40),
                    &"b".repeat(40),
                    comparison("ahead", &paths)
                )
                .unwrap()
                .category,
                "other"
            );
        }
    }
    #[test]
    fn incomplete_and_diverged_are_conservative() {
        let mut c = comparison("ahead", &[("docs/a.md", None)]);
        c.total_commits = 101;
        let n = summarize("o/r", &"a".repeat(40), &"b".repeat(40), c).unwrap();
        assert!(n.partial);
        assert_eq!(n.category, "other");
        for status in ["diverged", "behind", "identical"] {
            assert!(summarize(
                "o/r",
                &"a".repeat(40),
                &"b".repeat(40),
                comparison(status, &[])
            )
            .is_err());
        }
    }
    #[test]
    fn hosts_and_refs_are_restricted() {
        for bad in [
            "https://gitlab.com/o/r",
            "https://github.com/o/r?x",
            "../r",
            "o/r/extra",
        ] {
            assert!(repository(bad).is_none());
        }
        assert_eq!(repository("https://github.com/o/r.git"), Some("o/r"));
        assert!(!sha("main"));
        assert!(sha(&"a".repeat(40)));
    }

    #[test]
    fn failures_are_cached_and_endpoints_and_branch_are_part_of_key() {
        let mut cache = HashMap::new();
        let key = ("o/r".into(), None, "a".repeat(40), "b".repeat(40));
        assert!(cached(&mut cache, key.clone(), |_| Err("rateLimit".into())).is_err());
        assert_eq!(
            cached(&mut cache, key.clone(), |_| panic!(
                "must reuse cached failure"
            ))
            .err()
            .as_deref(),
            Some("rateLimit")
        );
        for changed in [
            ("other/r".into(), None, key.2.clone(), key.3.clone()),
            (
                key.0.clone(),
                Some("dev".into()),
                key.2.clone(),
                key.3.clone(),
            ),
            (key.0.clone(), None, "c".repeat(40), key.3.clone()),
            (key.0.clone(), None, key.2.clone(), "c".repeat(40)),
        ] {
            let mut called = false;
            let _ = cached(&mut cache, changed, |_| {
                called = true;
                Err("error".into())
            });
            assert!(called);
        }
        cache.get_mut(&key).unwrap().0 = Instant::now() - Duration::from_secs(901);
        let mut called = false;
        let _ = cached(&mut cache, key, |_| {
            called = true;
            Err("error".into())
        });
        assert!(called);
    }
}
