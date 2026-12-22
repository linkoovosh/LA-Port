//! LinkoArts: the police's fine and frisk (server `arrest.rs`, `gov`, `crime`): the players near, an
//! administrative article's fine (its amount is the article's) or an amount and a reason typed; on
//! a held one's case, «Обыскать». The limits are the part `suspects`' keys (`police_fine_max`,
//! `police_fine_m`, `law_ticket_m`, `frisk_m`), sent to the police on duty; without them (another
//! service, an older server) none of this is shown.

use super::*;

fn metres(rp: &Rp, key: &str) -> Option<i64> {
    rp.tablet.num(key).filter(|m| *m > 0)
}

/// The most a typed fine may be; `None` when this one may write none.
fn most(rp: &Rp) -> Option<i64> {
    rp.tablet.num("police_fine_max").filter(|m| *m > 0)
}

pub(super) fn main_row(rp: &Rp) -> Option<Row> {
    most(rp).map(|_| Row { icon: "book", sub: t("rp.police.fine.sub").to_owned(), ..row(t("rp.police.fine"), "", Kind::Go(Page::FineWho)) })
}

/// Whom to fine: the players near, those too far for either fine dim.
pub(super) fn who_rows(rp: &Rp) -> Vec<Row> {
    let reach = metres(rp, "police_fine_m").max(metres(rp, "law_ticket_m")).unwrap_or(10);
    let mut out: Vec<Row> = rp
        .near
        .iter()
        .map(|n| {
            let far = n.dist.is_some_and(|d| d > reach as f32);
            let dist = n.dist.map_or_else(String::new, |d| tf("rp.give.dist", &[&format!("{d:.0}")]));
            let kind = if far { Kind::Info } else { Kind::FinePick(n.uid.clone(), n.name.clone()) };
            Row { icon: "user", dim: far, reason: far.then(|| tf("rp.police.far", &[&reach])), ..row(n.name.clone(), dist, kind) }
        })
        .collect();
    if out.is_empty() {
        out.push(Row { dim: true, ..row(tf("rp.police.nobody", &[&reach]), "", Kind::Info) });
    }
    out
}

/// One player's fine: the administrative articles with their fines, or an amount of one's own.
pub(super) fn rows(m: &Menu, rp: &Rp) -> Vec<Row> {
    let Some((uid, name)) = &m.fined else { return Vec::new() };
    let mut out = Vec::new();
    let mut head = Some(tf("rp.police.fine.laws", &[name]));
    for c in rp.charge_kinds.iter().filter(|c| c.kind == "admin") {
        let Some(fine) = c.fine.filter(|f| *f > 0) else { continue };
        let keys = vec![("uid", uid.clone()), ("code", c.code.clone())];
        out.push(Row { head: head.take(), icon: "book", ..row(c.title.clone(), format!("$ {}", grouped(fine)), act("rp_law_ticket", keys, true, tf("rp.police.fine.done", &[name]))) });
    }
    if let Some(head) = head {
        out.push(Row { head: Some(head), dim: true, ..row(t("rp.police.fine.laws_none"), "", Kind::Info) });
    }
    if let Some(max) = most(rp) {
        let to = Write::Fine { uid: uid.clone(), name: name.clone(), max };
        out.push(Row { icon: "chat", rule_above: true, ..row(t("rp.police.fine.other"), tf("rp.police.fine.most", &[&grouped(max)]), Kind::WriteTo(to)) });
    }
    out
}

/// What was typed for a fine: «500 парковка»: the amount, then the reason.
pub(super) fn typed(text: &str, max: i64) -> Result<(i64, String), String> {
    let bad = || tf("rp.police.fine.bad", &[&grouped(max)]);
    let (amount, reason) = text.trim().trim_start_matches('$').trim_start().split_once(char::is_whitespace).ok_or_else(bad)?;
    let amount = amount.parse::<i64>().ok().filter(|a| (1..=max).contains(a)).ok_or_else(bad)?;
    let reason: String = capital(reason).chars().take(120).collect();
    if reason.is_empty() { Err(bad()) } else { Ok((amount, reason)) }
}

/// On a case: the frisk of the one held, and what the last one of them found.
pub(super) fn frisk_rows(rp: &Rp, x: &linkomods::RpSuspect) -> Vec<Row> {
    let mut out = Vec::new();
    // The key goes to the criminal world's (`frisk_*`).
    if let Some(m) = rp.crime.key("frisk_m").parse::<i64>().ok().filter(|m| x.held && *m > 0) {
        out.push(Row {
            icon: "search",
            rule_above: true,
            sub: tf("rp.case.frisk.sub", &[&m]),
            ..row(t("rp.case.frisk"), "", act("rp_frisk", vec![("uid", x.uid.clone())], false, tf("rp.case.frisked", &[&x.name])))
        });
    }
    if !x.uid.is_empty() && rp.crime.key("frisk_uid") == x.uid {
        out.push(Row { icon: "book", ..row(tf("rp.crime.frisk.last", &[&x.name]), "", Kind::Go(Page::Crime(crime::View::Frisk))) });
    }
    out
}
