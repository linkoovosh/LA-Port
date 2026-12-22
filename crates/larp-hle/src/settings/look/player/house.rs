//! LinkoArts: what is done at one's own property (server `house.rs`): going in and out, appearing
//! there, its storage and its keys. The RP server sends the page as the part `property` of
//! `rp_panel` (asked for with `rp_property_open`), the online mod writes it into `[rp]` and its
//! sections as they are, and these pages read it by name ([`linkomods::RpHouse`]).
//!
//! * «Недвижимость» → one's own: the rows here come after the tax's ([`extras`]).
//! * One with only a key to it has a page of its own ([`View::Home`]): no tax, no sale, the key
//!   given back.
//! * «Хранилище» ([`View::Stash`], [`View::Thing`]) and «Ключи» ([`View::Keys`]).

use super::*;

#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(in crate::settings) enum View {
    /// The page of a property one has only a key to.
    Home,
    Stash,
    /// A thing of the storage: put in, taken out.
    Thing,
    Keys,
}

/// The page of `house_id` itself: an owner's, or of one with a key.
fn page_of(m: &Menu) -> Page {
    if m.owned_pick.as_ref().is_some_and(|o| o.id == m.house_id) { Page::Owned } else { Page::House(View::Home) }
}

impl View {
    /// Where «Назад» goes from `self`.
    pub(super) fn back(self, m: &Menu) -> Page {
        match self {
            View::Home => Page::Property,
            View::Stash | View::Keys => page_of(m),
            View::Thing => Page::House(View::Stash),
        }
    }

    pub(super) fn title(self) -> &'static str {
        match self {
            View::Home => "rp.property",
            View::Stash | View::Thing => "rp.house.stash",
            View::Keys => "rp.house.keys",
        }
    }
}

fn val<'a>(row: &'a [(String, String)], k: &str) -> &'a str {
    row.iter().find(|(x, _)| x == k).map_or("", |(_, v)| v.as_str())
}

fn num(row: &[(String, String)], k: &str) -> i64 {
    val(row, k).parse().unwrap_or(0)
}

fn ids(m: &Menu) -> Vec<(&'static str, String)> {
    vec![("id", m.house_id.clone())]
}

fn done() -> String {
    t("admin.done").to_owned()
}

/// Whether the server's page is that of the property looked at (it may still be another's).
fn here<'a>(m: &Menu, rp: &'a Rp) -> Option<&'a linkomods::RpHouse> {
    (!m.house_id.is_empty() && rp.house.id() == m.house_id).then_some(&rp.house)
}

/// Things in the storage: the city does not take the property with them.
pub(super) fn has_things(m: &Menu, rp: &Rp) -> bool {
    here(m, rp).is_some_and(|h| h.num("property_stash") > 0)
}

/// What the server offers at the property, but for the tax and the sale (the page has its own rows
/// of them); nothing until its page came.
pub(super) fn extras(m: &Menu, rp: &Rp) -> Vec<Row> {
    let Some(h) = here(m, rp) else { return Vec::new() };
    let mut out = Vec::new();
    for a in h.section("rp_property_action") {
        let r = match val(a, "id") {
            "enter" => Row { icon: "door", ..row(t("rp.house.enter"), "", act("rp_property_enter", ids(m), false, done())) },
            "exit" => Row { icon: "logout", ..row(t("rp.house.exit"), "", act("rp_property_exit", Vec::new(), false, done())) },
            "home" if val(a, "on") == "1" => Row { icon: "check", ..row(t("rp.house.home_here"), "", Kind::Info) },
            "home" => Row { icon: "user", ..row(t("rp.house.home"), "", act("rp_property_home", ids(m), false, t("rp.house.home_here").to_owned())) },
            "stash" => Row { icon: "building", ..row(t("rp.house.stash"), h.key("property_stash"), Kind::Go(Page::House(View::Stash))) },
            "garage" => Row { icon: "car", ..row(t("rp.garage"), "", Kind::Go(Page::Garage)) },
            "keys" => Row {
                icon: "users",
                ..row(t("rp.house.keys"), tf("rp.garage.slots_value", &[&h.num("property_keys"), &h.num("property_keys_max")]), Kind::Go(Page::House(View::Keys)))
            },
            "key_back" => Row { icon: "logout", rule_above: true, ..row(t("rp.house.keys.back"), "", act("rp_property_key_take", ids(m), true, done())) },
            "tax" | "sell" => continue,
            // An action of a newer server: said, with its own words.
            _ => row(val(a, "title"), "", Kind::Info),
        };
        out.push(r);
    }
    if let Some(first) = out.first_mut() {
        first.rule_above = true;
    }
    out
}

/// The rows of the pages here.
pub(super) fn rows(view: View, m: &Menu, rp: &Rp) -> Vec<Row> {
    let Some(h) = here(m, rp) else { return vec![empty_row(m, "rp.house.none")] };
    match view {
        View::Home => {
            let mut out = vec![Row { head: Some(h.key("property_name").to_owned()), ..row(t("rp.property.kind"), property_kind(h.key("property_ptype")), Kind::Info) }];
            if !h.key("property_owner_name").is_empty() {
                out.push(Row { icon: "user", ..row(t("rp.house.owner"), h.key("property_owner_name"), Kind::Info) });
            }
            out.extend(extras(m, rp));
            out.push(mark_row("property", &m.house_id, h.key("property_name")));
            out
        }
        View::Stash => {
            let mut out: Vec<Row> = h
                .section("rp_property_stash")
                .map(|i| Row {
                    icon: "building",
                    sub: tf("rp.house.stash.have", &[&num(i, "have")]),
                    ..row(val(i, "title"), num(i, "n").to_string(), Kind::HouseThing(val(i, "id").to_owned()))
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.house.stash.none"), "", Kind::Info) });
            }
            out
        }
        View::Thing => {
            let Some(i) = h.section("rp_property_stash").find(|i| val(i, "id") == m.house_thing) else {
                return vec![Row { dim: true, ..row(t("rp.house.stash.none"), "", Kind::Info) }];
            };
            let (kept, have) = (num(i, "n"), num(i, "have"));
            let mut out = vec![Row {
                head: Some(val(i, "title").to_owned()),
                sub: tf("rp.house.stash.have", &[&have]),
                ..row(t("rp.house.stash"), kept.to_string(), Kind::Info)
            }];
            // One, or all that can be moved: what one carries of a thing has a bound (`carry`).
            let mut offer = |cmd: &'static str, key: &str, icon: &'static str, most: i64| {
                for n in [1, most].into_iter().take(if most > 1 { 2 } else { usize::from(most == 1) }) {
                    let mut keys = ids(m);
                    keys.push(("item", m.house_thing.clone()));
                    keys.push(("n", n.to_string()));
                    out.push(Row { icon, rule_above: n == 1, ..row(tf(key, &[&n]), "", act(cmd, keys, false, done())) });
                }
            };
            offer("rp_property_stash_put", "rp.house.put", "arrow", have);
            offer("rp_property_stash_take", "rp.house.take", "logout", kept.min(num(i, "carry") - have));
            out
        }
        View::Keys => {
            let mut out: Vec<Row> = h
                .section("rp_property_key")
                .map(|k| {
                    let mut keys = ids(m);
                    keys.push(("passport", val(k, "passport").to_owned()));
                    Row {
                        icon: "x",
                        sub: super::super::rp::passport_text(val(k, "passport")),
                        ..row(tf("rp.house.keys.take", &[&val(k, "name")]), "", act("rp_property_key_take", keys, true, done()))
                    }
                })
                .collect();
            if out.is_empty() {
                out.push(Row { dim: true, ..row(t("rp.house.keys.none"), "", Kind::Info) });
            }
            if h.num("property_keys") < h.num("property_keys_max") {
                out.push(Row { icon: "users", rule_above: true, ..row(t("rp.house.keys.give"), "", Kind::WriteTo(Write::HouseKey { id: m.house_id.clone() })) });
            }
            out
        }
    }
}

/// `[rp] open=property`, `open_id`: the property E was held at. One's own opens in «Недвижимость»,
/// one with a key its own page; with no id, the list.
pub(super) fn opened(m: &mut Menu, rp: &Rp) -> Page {
    if rp.open_id.is_empty() {
        return Page::Property;
    }
    m.house_id = rp.open_id.clone();
    m.owned_pick = rp.owned.iter().find(|o| o.id == rp.open_id).cloned();
    page_of(m)
}
