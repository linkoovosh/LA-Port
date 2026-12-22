//! LinkoArts: an employer's window («РП-работодатели-договор-22.12.md»): E held at the one who
//! hires, the RP server sends the job there, what it needs and the buttons, the online mod writes
//! them into `[rp_employer]`, `[rp_employer_need]`, `[rp_employer_button]` and opens the page
//! (`[rp] open=employer`). The buttons are drawn as they come: their words, whether they can be
//! pressed and why not are the server's; pressed, they are `rp_employer_do do= job=`. After each
//! the server sends the window again.
//!
//! «Работа» has where one is hired (`job_hired`), «Уволиться» and «Другая точка» ([`hired_rows`],
//! [`skip_row`]); a server without employers sends no `job_hired` and has neither.

use super::*;

fn val<'a>(row: &'a [(String, String)], k: &str) -> &'a str {
    row.iter().find(|(x, _)| x == k).map_or("", |(_, v)| v.as_str())
}

fn num(row: &[(String, String)], k: &str) -> Option<i64> {
    val(row, k).parse().ok()
}

/// A button's own picture, by what it does; the words are the server's.
fn icon(what: &str) -> &'static str {
    match what {
        "hire" => "check",
        "start" => "clock",
        "unload" | "rent" => "wallet",
        "vehicle" | "own" => "car",
        "stop" | "quit" => "logout",
        _ => "arrow",
    }
}

/// The window's rows.
pub(super) fn rows(rp: &Rp) -> Vec<Row> {
    let e = &rp.employer;
    let Some(job) = e.section("rp_employer").next() else {
        return vec![Row { dim: true, ..row(t("rp.employer.none"), "", Kind::Info) }];
    };
    let mut out = vec![Row { head: Some(val(job, "title").to_owned()), icon: "user", sub: val(job, "place").to_owned(), ..row(val(job, "boss"), "", Kind::Info) }];
    out.extend(paragraphs(val(job, "about")).into_iter().map(|line| row(line, "", Kind::Info)));
    if !val(job, "pay").is_empty() {
        let most = num(job, "hour_max").filter(|m| *m > 0).map_or_else(String::new, |m| tf("rp.employer.hour", &[&grouped(m)]));
        out.push(Row { icon: "wallet", sub: val(job, "pay").to_owned(), ..row(t("rp.employer.pay"), most, Kind::Info) });
    }
    if let Some(level) = num(job, "level") {
        let bonus = num(job, "bonus_pct").filter(|b| *b > 0).map_or_else(String::new, |b| tf("rp.work.bonus", &[&b]));
        out.push(Row { icon: "sliders", ..row(tf("rp.work.level", &[&level]), bonus, Kind::Info) });
    }
    if !val(job, "vehicle").is_empty() {
        out.push(Row { icon: "car", ..row(t("rp.job.vehicle"), val(job, "vehicle"), Kind::Info) });
    }
    if val(job, "hired") == "1" {
        out.push(Row { icon: "check", value_tone: Some(OK), ..row(t("rp.employer.hired"), "", Kind::Info) });
    } else if !val(job, "other_title").is_empty() {
        out.push(Row { icon: "info", ..row(t("rp.job.hired"), val(job, "other_title"), Kind::Info) });
    }
    if val(job, "on_shift") == "1" {
        let earned = tf("rp.job.earned_value", &[&grouped(num(job, "earned").unwrap_or(0)), &num(job, "deliveries").unwrap_or(0)]);
        out.push(Row { icon: "clock", ..row(t("rp.job.earned"), earned, Kind::Info) });
        if let Some(n) = num(job, "carried").filter(|n| *n > 0) {
            out.push(Row { icon: "wallet", ..row(tf("rp.employer.carried", &[&n]), format!("$ {}", grouped(num(job, "pending").unwrap_or(0))), Kind::Info) });
        }
    }
    let mut head = Some(t("rp.employer.needs").to_owned());
    for n in e.section("rp_employer_need") {
        let ok = val(n, "ok") == "1";
        out.push(Row {
            icon: if ok { "check" } else { "x" },
            head: head.take(),
            sub: if ok { String::new() } else { val(n, "hint").to_owned() },
            value_tone: Some(if ok { OK } else { BAD }),
            ..row(val(n, "title"), t(if ok { "rp.employer.need.ok" } else { "rp.employer.need.no" }), Kind::Info)
        });
    }
    let mut first = true;
    for b in e.section("rp_employer_button") {
        let on = val(b, "on") == "1";
        let kind = Kind::Employer { what: val(b, "do").to_owned(), job: val(job, "job").to_owned(), ask: val(b, "confirm").to_owned() };
        out.push(Row {
            icon: icon(val(b, "do")),
            rule_above: std::mem::take(&mut first),
            dim: !on,
            reason: (!on && !val(b, "why").is_empty()).then(|| val(b, "why").to_owned()),
            ..row(val(b, "title"), "", if on { kind } else { Kind::Info })
        });
    }
    out
}

/// «Работа»: where one is hired and «Уволиться», when the server has employers.
pub(super) fn hired_rows(rp: &Rp) -> Vec<Row> {
    if rp.job_hired.is_empty() {
        return Vec::new();
    }
    let title = if rp.job_hired_title.is_empty() { rp.job_hired.clone() } else { rp.job_hired_title.clone() };
    vec![
        Row { icon: job_icon(&rp.job_hired), rule_above: true, ..row(t("rp.job.hired"), title, Kind::Info) },
        Row { icon: "logout", sub: t("rp.job.quit.sub").to_owned(), ..row(t("rp.job.quit"), "", act("rp_job_quit", Vec::new(), true, t("rp.job.quit.done").to_owned())) },
    ]
}

/// «Другая точка», on a shift: for a point that cannot be reached.
pub(super) fn skip_row(rp: &Rp) -> Option<Row> {
    (!rp.job_hired.is_empty()).then(|| Row {
        icon: "repeat",
        sub: t("rp.job.skip.sub").to_owned(),
        ..row(t("rp.job.skip"), "", act("rp_job_skip", Vec::new(), false, t("rp.job.skip.done").to_owned()))
    })
}
