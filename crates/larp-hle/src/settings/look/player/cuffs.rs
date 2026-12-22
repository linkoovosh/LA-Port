//! LinkoArts: the handcuffs on a held one's case (server `police/cuffs.rs`, mod `cuffs.rs`): who put
//! them on, taking them off (`rp_uncuff`) and letting go (`rp_case_release`), with a reason asked
//! for where the server wants one (`uncuff = reason`), and the work under way (`cuffing*`), during
//! which neither can be pressed. The answer comes when the work is over, 2-3 s later.

use super::*;

const ORDERS: [&str; 2] = ["rp_uncuff", "rp_case_release"];

/// The cuffs are being put on or taken off by or on this player, or such an order is not answered.
fn busy(m: &Menu, rp: &Rp) -> bool {
    !rp.tablet.key("cuffing").is_empty() || m.rp_asked.as_ref().is_some_and(|(_, cmd, ..)| ORDERS.contains(cmd))
}

/// The work under way: whose cuffs and how far.
fn progress(rp: &Rp) -> Option<Row> {
    let key = match rp.tablet.key("cuffing") {
        "on" => "rp.cuffs.putting",
        "off" => "rp.cuffs.taking",
        _ => return None,
    };
    let pct = rp.tablet.num("cuffing_pct").map_or_else(String::new, |p| format!("{} %", p.clamp(0, 100)));
    Some(Row { icon: "clock", value_tone: Some(ACCENT_FG), ..row(tf(key, &[&rp.tablet.key("cuffing_name")]), pct, Kind::Info) })
}

/// The rows of the case of `x`: «Снять наручники» for one held, «Отпустить».
pub(super) fn rows(m: &Menu, rp: &Rp, x: &linkomods::RpSuspect) -> Vec<Row> {
    let mut out: Vec<Row> = progress(rp).into_iter().collect();
    if x.held && !x.held_by.is_empty() {
        out.push(row(t("rp.cuffs.by"), x.held_by.clone(), Kind::Info));
    }
    let busy = busy(m, rp);
    let mut button = |icon: &'static str, label: &str, cmd: &'static str, done: String| {
        let kind = if busy {
            Kind::Info
        } else if x.uncuff == "reason" {
            Kind::WriteTo(Write::Uncuff { cmd, uid: x.uid.clone(), name: x.name.clone(), why: x.uncuff_why.clone(), done })
        } else {
            act(cmd, vec![("uid", x.uid.clone())], false, done)
        };
        let sub = if x.uncuff == "reason" { t("rp.cuffs.reason").to_owned() } else { String::new() };
        out.push(Row { icon, sub, dim: busy, reason: busy.then(|| t("rp.cuffs.busy").to_owned()), ..row(label, "", kind) });
    };
    if x.held {
        button("x", t("rp.near.uncuff"), ORDERS[0], tf("rp.cuffs.off", &[&x.name]));
    }
    button("logout", t("rp.case.release"), ORDERS[1], tf("rp.case.released", &[&x.name]));
    out
}

/// What is asked for before the cuffs come off.
pub(super) fn prompt(name: &str, why: &str) -> String {
    let ask = tf("rp.write.uncuff", &[&name]);
    if why.is_empty() { ask } else { format!("{ask} ({why})") }
}
