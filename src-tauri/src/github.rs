//! The list of the repository's releases on GitHub, asked for sparingly.
//!
//! GitHub answers 60 requests an hour from one network address to anyone who is not signed in,
//! and the launcher never is. Both things that read the list (the build's newest release,
//! `launcher/linko.rs`, and the launcher's own, `updater.rs`) take it from here: one request
//! serves both, an answer is kept for a few minutes in memory and on disk (so starting the
//! launcher again costs nothing), and when GitHub refuses or cannot be reached the last answer
//! is used. Only with no answer kept at all is the refusal the player's to read, and then it
//! says what it is and when it ends.
//!
//! A list asked for again carries the ETag of the one kept (`If-None-Match`): GitHub answers
//! "not modified" (304) when nothing changed, and does not count that answer against the 60.
//!
//! What is kept is GitHub's own JSON, in `github-releases.json` in the launcher's data folder.
//! A download is still checked against the SHA-256 the list names, so a list kept too long can
//! at worst name a release that is no longer the newest.

use std::path::PathBuf;
use std::sync::Mutex;
use std::time::{Duration, SystemTime, UNIX_EPOCH};

const FILE: &str = "github-releases.json";

/// The last answer: when it came (seconds since 1970) and its text.
static KEPT: Mutex<Option<(u64, String)>> = Mutex::new(None);
/// The last answer's ETag, for a request that GitHub can answer with "not modified".
static ETAG: Mutex<Option<String>> = Mutex::new(None);

fn now() -> u64 {
    SystemTime::now()
        .duration_since(UNIX_EPOCH)
        .map_or(0, |since| since.as_secs())
}

fn file() -> PathBuf {
    crate::default_workspace().join(FILE)
}

/// The answer kept: this run's, else the one an earlier run left on disk.
fn kept() -> Option<(u64, String)> {
    let mut memory = KEPT.lock().unwrap_or_else(|e| e.into_inner());
    if memory.is_none() {
        let text = std::fs::read_to_string(file()).unwrap_or_default();
        *memory = from_file(&text);
        if memory.is_some() {
            *ETAG.lock().unwrap_or_else(|e| e.into_inner()) = etag_from_file(&text);
        }
    }
    memory.clone()
}

/// The file's two fields. A list is an answer; anything else in its place is not.
fn from_file(text: &str) -> Option<(u64, String)> {
    let saved: serde_json::Value = serde_json::from_str(text).ok()?;
    let at = saved["at"].as_u64()?;
    let body = saved["body"].as_str()?;
    serde_json::from_str::<serde_json::Value>(body)
        .ok()?
        .is_array()
        .then(|| (at, body.to_owned()))
}

/// The ETag kept with the list, if any.
fn etag_from_file(text: &str) -> Option<String> {
    let saved: serde_json::Value = serde_json::from_str(text).ok()?;
    saved["etag"]
        .as_str()
        .filter(|tag| !tag.is_empty() && tag.len() <= 200)
        .map(str::to_owned)
}

fn keep(at: u64, body: &str, etag: Option<&str>) {
    *KEPT.lock().unwrap_or_else(|e| e.into_inner()) = Some((at, body.to_owned()));
    *ETAG.lock().unwrap_or_else(|e| e.into_inner()) = etag.map(str::to_owned);
    let folder = crate::default_workspace();
    let _ = std::fs::create_dir_all(&folder);
    let text =
        serde_json::json!({ "at": at, "body": body, "etag": etag.unwrap_or_default() }).to_string();
    let temporary = file().with_extension("json.tmp");
    if std::fs::write(&temporary, text).is_ok() {
        let _ = std::fs::rename(&temporary, file());
    }
}

/// Whether an answer of `at` is still new enough at `now` for a caller that takes `max_age`.
/// (An answer from the future, after the clock was set back, is not.)
fn fresh(at: u64, now: u64, max_age: Duration) -> bool {
    at <= now && now - at <= max_age.as_secs()
}

/// The repository's releases, as GitHub's JSON list, newest first. An answer no older than
/// `max_age` is used as it is; else GitHub is asked, and if it does not answer, the last answer
/// kept is used however old.
/// The list of releases as it was last kept, however old, without asking GitHub: for what the
/// window shows while no answer is waited for.
pub(crate) fn kept_releases() -> Option<String> {
    kept().map(|(_, body)| body)
}

pub(crate) fn releases(max_age: Duration) -> Result<String, String> {
    let last = kept();
    if let Some((at, body)) = &last {
        if fresh(*at, now(), max_age) {
            return Ok(body.clone());
        }
    }
    // A refusal stands until GitHub said it ends: asking again sooner only earns another one.
    let refused = *REFUSED.lock().unwrap_or_else(|e| e.into_inner());
    if let Some(refusal) = refused {
        if now() < refusal.until {
            return last
                .map(|(_, body)| body)
                .ok_or_else(|| refusal.message(now()));
        }
    }
    let etag = last
        .as_ref()
        .and_then(|_| ETAG.lock().unwrap_or_else(|e| e.into_inner()).clone());
    match ask(etag.as_deref()) {
        Ok(Answer::List(body, etag)) => {
            keep(now(), &body, etag.as_deref());
            Ok(body)
        }
        // Nothing changed since the list kept: it is new again.
        Ok(Answer::Same) => match last {
            Some((_, body)) => {
                keep(now(), &body, etag.as_deref());
                Ok(body)
            }
            None => Err(msg!(
                "GitHub sent something unreadable: {error}.",
                error = "not modified, with no list kept"
            )),
        },
        // The repository is gone or private (404): no list kept stands for it; the caller takes
        // the MurCHAT mirror's (the move to L/A Port of 21 Dec 2026: an old repository made
        // private must not leave a launcher on its last list for good).
        Err(error) if error == GONE => Err(msg!(
            "GitHub has no repository {repo} (404): it moved or is closed.",
            repo = crate::brand::REPOSITORY
        )),
        Err(error) => last.map(|(_, body)| body).ok_or(error),
    }
}

/// `ask`'s word for a 404 on the repository's releases: the repository is not there (or not
/// public). Said to the player in their language by `releases`.
const GONE: &str = "404";

/// GitHub's answer: a list with its ETag, or "not modified" (304) for the ETag sent.
enum Answer {
    List(String, Option<String>),
    Same,
}

fn ask(etag: Option<&str>) -> Result<Answer, String> {
    let url = format!(
        // 100, GitHub's most for a page: every release of the build (72 on L/A Port after the
        // old ones were copied over on 21 Dec 2026) and the launcher's.
        "https://api.github.com/repos/{}/releases?per_page=100",
        crate::brand::REPOSITORY
    );
    let agent = ureq::AgentBuilder::new()
        .timeout_connect(Duration::from_secs(20))
        .timeout_read(Duration::from_secs(40))
        .user_agent(crate::brand::USER_AGENT)
        .build();
    let mut request = agent.get(&url).set("Accept", "application/vnd.github+json");
    if let Some(etag) = etag {
        request = request.set("If-None-Match", etag);
    }
    match request.call() {
        Ok(response) if response.status() == 304 => Ok(Answer::Same),
        Ok(response) => {
            let etag = response
                .header("ETag")
                .filter(|tag| !tag.is_empty() && tag.len() <= 200)
                .map(str::to_owned);
            let body = response
                .into_string()
                .map_err(|error| msg!("GitHub sent something unreadable: {error}."))?;
            // Only a list is kept: an error page in its place must not stand for the releases.
            match serde_json::from_str::<serde_json::Value>(&body) {
                Ok(list) if list.is_array() => Ok(Answer::List(body, etag)),
                _ => Err(msg!(
                    "GitHub sent something unreadable: {error}.",
                    error = "not a list of releases"
                )),
            }
        }
        // No repository there (moved, made private): a failure, so that the mirror is asked.
        Err(ureq::Error::Status(404, _)) => Err(GONE.to_owned()),
        Err(ureq::Error::Status(code @ (403 | 429), response)) => {
            let at = now();
            let used_up = response.header("x-ratelimit-remaining") == Some("0");
            let free_at = response
                .header("x-ratelimit-reset")
                .and_then(|at| at.parse::<u64>().ok())
                .filter(|_| used_up);
            let refusal = Refusal::new(code, free_at, at);
            *REFUSED.lock().unwrap_or_else(|e| e.into_inner()) = Some(refusal);
            Err(refusal.message(at))
        }
        Err(error) => Err(msg!("GitHub could not be reached: {error}.")),
    }
}

/// GitHub's last refusal, kept for this run so that it is not asked again before it would answer.
static REFUSED: Mutex<Option<Refusal>> = Mutex::new(None);

#[derive(Clone, Copy)]
struct Refusal {
    code: u16,
    /// When the hourly limit is free again, if the refusal was the limit and said so.
    free_at: Option<u64>,
    /// Not asked again before this.
    until: u64,
}

impl Refusal {
    /// The limit is waited out, an hour at most (a clock set wrong must not silence the launcher
    /// for longer); any other refusal for a minute.
    fn new(code: u16, free_at: Option<u64>, now: u64) -> Self {
        let wait = free_at.map_or(60, |at| at.saturating_sub(now).clamp(60, 3600));
        Self {
            code,
            free_at,
            until: now + wait,
        }
    }

    /// What it says to the player at `now`.
    fn message(&self, now: u64) -> String {
        match self.free_at {
            Some(at) => {
                let minutes = at.saturating_sub(now).div_ceil(60).clamp(1, 60);
                msg!(
                    "GitHub's hourly limit of requests from this network is used up. It is free again in about {minutes} min: try then."
                )
            }
            None => {
                let code = self.code;
                msg!("GitHub refused the request ({code}). Try again in a few minutes.")
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn an_answer_is_used_while_it_is_new_enough() {
        let five = Duration::from_secs(300);
        assert!(fresh(1000, 1000, five));
        assert!(fresh(1000, 1300, five));
        assert!(!fresh(1000, 1301, five));
        // The clock was set back: the answer is from "later" and is asked for again.
        assert!(!fresh(2000, 1000, five));
    }

    #[test]
    fn only_a_list_of_releases_is_kept_from_the_file() {
        let saved =
            serde_json::json!({ "at": 5, "body": "[{\"tag_name\":\"v0.10\"}]" }).to_string();
        assert_eq!(
            from_file(&saved),
            Some((5, "[{\"tag_name\":\"v0.10\"}]".to_owned()))
        );
        for broken in [
            "",
            "{}",
            "{\"at\":5}",
            "{\"at\":5,\"body\":\"{\\\"message\\\":\\\"API rate limit exceeded\\\"}\"}",
            "{\"at\":\"soon\",\"body\":\"[]\"}",
        ] {
            assert_eq!(from_file(broken), None, "{broken}");
        }
    }

    #[test]
    fn the_etag_is_kept_with_the_list() {
        let saved = serde_json::json!({ "at": 5, "body": "[]", "etag": "W/\"abc\"" }).to_string();
        assert_eq!(etag_from_file(&saved).as_deref(), Some("W/\"abc\""));
        // A file of an older launcher has none; an empty one is none.
        assert_eq!(etag_from_file(r#"{"at":5,"body":"[]"}"#), None);
        assert_eq!(etag_from_file(r#"{"at":5,"body":"[]","etag":""}"#), None);
    }

    #[test]
    fn a_refusal_says_what_it_is_and_when_it_ends() {
        // The limit, free again in 6.5 minutes: said so, and not asked again until then.
        let limit = Refusal::new(403, Some(1390), 1000);
        assert_eq!(limit.until, 1390);
        assert!(limit.message(1000).contains("about 7 min"));
        assert!(limit.message(1300).contains("about 2 min"));
        // A reset far off (a wrong clock) does not silence the launcher for more than an hour.
        assert_eq!(Refusal::new(403, Some(90_000), 1000).until, 4600);
        // Any other refusal: its number, and a minute's pause.
        let other = Refusal::new(429, None, 1000);
        assert_eq!(other.until, 1060);
        assert!(other.message(1000).contains("refused the request (429)"));
    }
}
