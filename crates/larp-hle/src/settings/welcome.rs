//! LinkoArts: the welcome page of a LinkoArts server, F10's «Сервер» tab, in the new look.
//!
//! The online mod (Kerosene Multi, LinkoArts' release) writes what the server said at the end of
//! `mods\Multi\status.ini` (`menu::linkomods::Account`): its name, the message of the day, the
//! rules, who this player is signed in as, the Mur-token balance and what the character editor
//! costs. It is a tab while the game is on such a server; the greeting itself opens in a window
//! of its own (`look::greet`) once the player is in the world:
//!
//! * the greeting and the rules;
//! * the sign-in and the Mur-token balance;
//! * «Редактор персонажа»: a preview of the new look starts (`editor_open`) and Modmee's editor
//!   opens (its key pressed for the player). While the preview lasts the player stands still and
//!   the others keep seeing the saved look; the section offers, once the player is back here:
//!   - «Сохранить персонажа» (the first look, or one already paid for: free), or «Купить смену
//!     внешности — N токенов» (`buy` with `save=1`: bought, then saved; nothing is taken before);
//!   - «Готово» when nothing can be saved (not signed in): the look stays in this game;
//!   - «Отмена» (`editor_cancel`): the saved look goes back on;
//! * «Играть»: the greeting answered, the page shut.
//!
//! Every button is an order for the mod in `mods\Multi\command.ini` (`menu::linkomods::multi_command`):
//! `login`, `editor_open`, `editor_cancel`, `editor_close`, `buy` with `item` and `save`,
//! `character_save`, `welcome_done`. What the server answered comes back in the status file
//! (`shop_answer`, `command`) and is shown at the foot.

use std::time::{Duration, Instant};

use super::State;
use super::look::Item;
use super::menu::linkomods::{self, Account, Lobby};

/// The shop item a repeat change of look is.
const CHARACTER_EDIT: &str = "character_edit";

/// How often the status file is looked at while the game runs.
const EVERY: Duration = Duration::from_secs(1);

/// What a look at the status file calls for.
#[derive(Debug, Clone, Copy, PartialEq, Eq)]
pub(super) enum Poll {
    Nothing,
    /// The menu is open and what it shows changed.
    Repaint,
    /// The welcome window is to open by itself (`look::greet`).
    Open,
    /// The server refused this game for files it does not allow (`auth_error = forbidden_mods`):
    /// the welcome window opens on what they are and what to do.
    Forbidden,
    /// A place's menu (world-sync's `open`): the player menu opens at this page.
    Page(super::look::player::Page),
    /// The welcome window's greeting is up while the mod no longer waits for it (`welcome = 0`:
    /// answered by the mod's own order or its time running out): the window shuts.
    Close,
}

/// The server's refusal for mods it does not allow (world-sync 1220c36).
pub(super) const FORBIDDEN_MODS: &str = "forbidden_mods";

/// What this page keeps between polls.
#[derive(Debug, Default)]
pub(super) struct Page {
    at: Option<Instant>,
    /// Since when the greeting has waited (`welcome = 1`), for a mod that does not say when the
    /// player is in the world.
    since: Option<Instant>,
    /// When «Далее» was pressed: the mod's status says so a second later, the window is not
    /// opened again meanwhile.
    pub(super) answered: Option<Instant>,
    /// The account as last seen, to repaint when it changes.
    seen: Option<Account>,
    /// An order waiting for the server's answer: its id and what it was (`buy_save`: bought, then
    /// saved; `character_save`).
    asked: Option<(u64, &'static str)>,
    /// The forbidden files' refusal shown already (its message), so it opens once for it.
    forbidden_seen: Option<String>,
}

fn t(key: &str) -> &str {
    larp_core::i18n::text(key)
}

fn tf(key: &str, args: &[&dyn std::fmt::Display]) -> String {
    larp_core::i18n::format(key, args)
}

impl Page {
    /// An order is waiting for the server's answer.
    pub(super) fn waiting(&self) -> bool {
        self.asked.is_some()
    }
}

/// Opens the character editor with its preview: the preview first (`editor_open`: the player
/// held still, out of a car, the others seeing the saved look), then Modmee's key pressed once
/// the menu is shut.  Every way it can fail is said: Modmee not switched on (LinkoArts Launcher
/// is asked to switch it on), its key not one that can be pressed, the mod not answering; the
/// preview is ended again when the key cannot be pressed.
pub(super) fn start_editor() -> Result<(), String> {
    if !linkomods::editor_on() {
        // LinkoArts Launcher gets it and switches it on; the game takes it at its next start.
        let _ = linkomods::ask_enable("modmee");
        return Err(t("welcome.editor.enabling").to_owned());
    }
    linkomods::multi_command("editor_open", &[])?;
    if let Err(e) = linkomods::open_editor() {
        let _ = linkomods::multi_command("editor_close", &[]);
        return Err(e);
    }
    Ok(())
}

/// The account the status file has now.
pub(super) fn account() -> Option<Account> {
    linkomods::lobby().and_then(|l| l.account)
}

/// Looks at the status file at most once a second: the answer to an order, a change to show,
/// or the page to open. `open`: whether the menu is shown now.
pub(super) fn poll(s: &mut State, now: Instant, open: bool) -> Poll {
    // Every frame: the multiplayer mod hides its own drawings under larp's windows and the map.
    crate::cover::set(open, crate::mapmouse::is_map_active(), open && super::look::rp::says_aid(s));
    super::look::player::hint_goes(s, now);
    if open && super::look::player::voice::live(s, now) {
        return Poll::Repaint;
    }
    if s.menu.look.welcome.at.is_some_and(|at| now < at + EVERY) {
        return Poll::Nothing;
    }
    s.menu.look.welcome.at = Some(now);
    let lobby = linkomods::lobby();
    hold_traffic(lobby.as_ref());
    // The player menu's purchase waiting for the server, and the «Home — меню» hint.
    super::look::player::poll(s, lobby.as_ref(), now);
    if let Some(page) = super::look::player::asked_page(s, lobby.as_ref()) {
        return Poll::Page(page);
    }
    super::look::player::hint(s, lobby.as_ref(), now);
    super::look::hud::poll(s, lobby.as_ref(), now);
    super::look::rp::poll(s, lobby.as_ref(), now);
    match poll_with(s, lobby.as_ref(), open) {
        Poll::Nothing if open && super::look::player::changed(s, lobby.as_ref()) => Poll::Repaint,
        said => said,
    }
}

/// The classic menu has none of the windows [`poll`] is for, only what the server holds.
pub(super) fn poll_classic(s: &mut State, now: Instant) {
    if s.menu.look.welcome.at.is_none_or(|at| now >= at + EVERY) {
        s.menu.look.welcome.at = Some(now);
        hold_traffic(linkomods::lobby().as_ref());
    }
}

/// The street's traffic is the RP server's while the mod holds the server's share of it.
pub(super) fn hold_traffic(lobby: Option<&Lobby>) {
    crate::population::set_server_traffic(lobby.filter(|l| l.state == "connected").and_then(|l| l.rp.as_ref()).and_then(|r| r.traffic_pct));
}

fn poll_with(s: &mut State, lobby: Option<&Lobby>, open: bool) -> Poll {
    poll_at(s, lobby, open, Instant::now())
}

fn poll_at(s: &mut State, lobby: Option<&Lobby>, open: bool, now: Instant) -> Poll {
    let page = &mut s.menu.look.welcome;
    let account = lobby.and_then(|l| l.account.clone());
    // Refused for files the server does not allow: said at once, whatever the lobby's state (the
    // server lets the game in nowhere), once for each refusal.
    if let Some(a) = account.as_ref().filter(|a| a.auth_error == FORBIDDEN_MODS)
        && page.forbidden_seen.as_deref() != Some(a.auth_message.as_str())
        && !open
    {
        page.forbidden_seen = Some(a.auth_message.clone());
        page.seen = account.clone();
        return Poll::Forbidden;
    }
    let mut changed = account != page.seen;
    if let Some(note) = answer(lobby, &mut page.asked) {
        s.menu.note = Some(note);
        changed = true;
    }
    let waits = account.as_ref().is_some_and(|a| a.welcome);
    // The greeting's own face is up but the mod no longer waits for it: it is not kept on the
    // screen (nor the mod's drawings under it). Its next faces, which the player asked for, stay.
    let greeting_up = s.menu.look.greet.open && s.menu.look.greet.step == super::look::greet::Step::Hello;
    if greeting_up && account.as_ref().is_some_and(|a| !a.welcome) {
        let page = &mut s.menu.look.welcome;
        page.since = None;
        page.seen = account;
        return Poll::Close;
    }
    let page = &mut s.menu.look.welcome;
    page.since = if waits { Some(page.since.unwrap_or(now)) } else { None };
    let waited = page.since.map_or(Duration::ZERO, |since| now.saturating_duration_since(since));
    page.seen = account;
    // Shut by F10 or by leaving the server while it was up: open again when it is due.
    let answered = page.answered.is_some_and(|at| now.saturating_duration_since(at) < Duration::from_secs(10));
    if !answered && super::look::greet::due(lobby, open, waited) {
        return Poll::Open;
    }
    if changed && open { Poll::Repaint } else { Poll::Nothing }
}

/// What the server answered to the order waiting, in the player's words; the order is then
/// no longer waiting.
fn answer(lobby: Option<&Lobby>, asked: &mut Option<(u64, &'static str)>) -> Option<String> {
    let (id, what) = (*asked)?;
    let lobby = lobby?;
    let prefix = format!("{id}:");
    let a = lobby.account.as_ref();
    // Refused by the mod at once (`command=<id>:error:<why>`).
    if let Some(why) = lobby.command.strip_prefix(&prefix).and_then(|r| r.strip_prefix("error:")) {
        *asked = None;
        return Some(refusal(why, a));
    }
    let rest = a?.shop_answer.strip_prefix(&prefix)?;
    let (op, outcome) = rest.split_once(':').unwrap_or((rest, ""));
    // Bought to be saved: the save comes next, under the same id.
    if (what, op, outcome) == ("buy_save", "buy", "ok") {
        *asked = Some((id, "character_save"));
        return Some(t("welcome.answer.bought").to_owned());
    }
    if op == "buy" && what == "character_save" {
        return None; // the purchase's answer, seen already
    }
    *asked = None;
    Some(match (op, outcome) {
        ("buy", "ok") => t("welcome.answer.bought").to_owned(),
        ("character_save", "ok") => t("welcome.answer.saved").to_owned(),
        (_, outcome) => refusal(outcome.strip_prefix("error:").unwrap_or(outcome), a),
    })
}

/// Why an order was refused, in the player's words (with the price and the balance when tokens
/// were short).
fn refusal(why: &str, a: Option<&Account>) -> String {
    match why {
        "insufficient_tokens" => match a.and_then(|a| a.mur_tokens.map(|have| (price(a), have))) {
            Some((cost, have)) if cost > 0 => tf("welcome.refused.short", &[&cost, &have]),
            _ => t("welcome.refused.insufficient_tokens").to_owned(),
        },
        "limit" => t("welcome.refused.limit").to_owned(),
        // MurCHAT's reason, as the server gave it (a session to start again from the launcher…).
        "murchat_unavailable" => match a.map(|a| a.shop_message.trim()).filter(|m| !m.is_empty()) {
            Some(why) => format!("{} ({why})", t("welcome.refused.murchat_unavailable")),
            None => t("welcome.refused.murchat_unavailable").to_owned(),
        },
        "not_connected" => t("welcome.refused.not_connected").to_owned(),
        "not_signed_in" => t("welcome.refused.not_signed_in").to_owned(),
        "pay_first" => t("welcome.refused.pay_first").to_owned(),
        "busy" => t("welcome.refused.busy").to_owned(),
        "not_read" => t("welcome.refused.not_read").to_owned(),
        // An RP server keeps no story hero's look: no base chosen, or an online mod too old to
        // send the base worn (the launcher brings the new one).
        "story_look" => t("welcome.refused.story_look").to_owned(),
        other => tf("welcome.refused.other", &[&other]),
    }
}

/// The page's rows: the greeting and the rules, the account, the character, «Играть».
pub(super) fn sections(a: &Account) -> Vec<(String, Vec<Item>)> {
    let mut out = Vec::new();
    let title = if a.server.is_empty() { t("welcome.server.unnamed").to_owned() } else { a.server.clone() };
    out.push((title, vec![Item::Motd]));
    if !a.rules.is_empty() {
        out.push((t("welcome.section.rules").to_owned(), (0..a.rules.len()).map(Item::Rule).collect()));
    }
    let mut account = vec![Item::SignIn];
    if !a.signed_in.is_empty() {
        account.push(Item::Tokens);
    }
    out.push((t("welcome.section.account").to_owned(), account));
    if a.preview {
        out.push((t("welcome.section.preview").to_owned(), vec![Item::Editor, Item::Keep, Item::Cancel]));
    } else {
        out.push((t("welcome.section.character").to_owned(), vec![Item::Editor, Item::SaveCharacter]));
    }
    out.push((t("welcome.section.play").to_owned(), vec![Item::Play]));
    out
}

/// The tokens a balance is, or that there is none.
fn balance(a: &Account) -> String {
    match a.mur_tokens {
        Some(n) => tf("welcome.tokens.value", &[&n]),
        None => t("welcome.tokens.none").to_owned(),
    }
}

/// Who this player is signed in as, or why not.
pub(super) fn signed_text(a: &Account) -> String {
    if !a.kicked.is_empty() {
        return tf("welcome.kicked", &[&a.kicked]);
    }
    if !a.signed_in.is_empty() {
        return a.signed_in.clone();
    }
    if a.accounts == "off" || a.accounts.is_empty() {
        return t("welcome.signin.off").to_owned();
    }
    match a.auth_error.as_str() {
        "banned" => tf("welcome.auth.banned", &[&a.auth_message]),
        "bad_login" => t("welcome.auth.bad_login").to_owned(),
        "murchat_unavailable" => t("welcome.auth.murchat_unavailable").to_owned(),
        FORBIDDEN_MODS => tf("welcome.auth.forbidden_mods", &[&a.auth_message]),
        "no_token" | "" => t("welcome.auth.no_token").to_owned(),
        other => tf("welcome.auth.failed", &[&other]),
    }
}

/// The RP server's own game files this run: the short word and the whole of it, none without them.
/// `applied` grows as the title reads the blocks, so none applied yet is still on; one refused is
/// of another version of the title's file and left as it was.
fn rp_files_keys(applied: usize, refused: usize) -> (&'static str, &'static str) {
    match (applied, refused) {
        (_, 0) => ("rp_files.on", "rp_files.on_about"),
        (0, _) => ("rp_files.none", "rp_files.none_about"),
        _ => ("rp_files.part", "rp_files.part_about"),
    }
}

/// [`rp_files_keys`] as they are said now.
pub(super) fn rp_files() -> Option<(&'static str, &'static str)> {
    crate::modules::dstorage::rp_files_status().map(|f| rp_files_keys(f.applied, f.refused))
}

/// The price of a change of look, from the shop when it says.
fn price(a: &Account) -> i64 {
    a.edit_price.or_else(|| a.shop.iter().find(|i| i.id == CHARACTER_EDIT).map(|i| i.price)).unwrap_or(0)
}

/// A row of the page: label, value, whether it is dimmed, whether it waits on something.
pub(super) fn row(item: Item, a: &Account, page: &Page) -> Option<(String, String, bool, bool)> {
    let waiting = |op: &str| page.asked.is_some_and(|(_, o)| o == op);
    Some(match item {
        Item::Motd => (t("welcome.motd.label").to_owned(), a.motd.clone(), false, false),
        Item::Rule(i) => (format!("{}. {}", i + 1, a.rules.get(i)?), String::new(), false, false),
        Item::SignIn => (t("welcome.signin.label").to_owned(), signed_text(a), a.signed_in.is_empty(), false),
        Item::Tokens => (t("welcome.tokens.label").to_owned(), balance(a), a.mur_tokens.is_none(), false),
        Item::Editor if a.preview => (t("welcome.editor.label").to_owned(), t("welcome.editor.again").to_owned(), false, false),
        Item::Editor => match a.edit.as_str() {
            "paid" => (t("welcome.editor.change").to_owned(), tf("welcome.editor.change_value", &[&price(a)]), false, false),
            "bought" => (t("welcome.editor.label").to_owned(), t("welcome.editor.bought").to_owned(), false, false),
            "free" => (t("welcome.editor.label").to_owned(), t("welcome.editor.free").to_owned(), false, false),
            _ => (t("welcome.editor.label").to_owned(), t("welcome.editor.local").to_owned(), false, false),
        },
        Item::SaveCharacter => {
            let value = match a.edit.as_str() {
                "paid" if a.character => t("welcome.save.saved"),
                "paid" => t("welcome.save.pay_first"),
                "free" | "bought" => t("welcome.save.ready"),
                _ => t("welcome.save.local"),
            };
            (t("welcome.save.label").to_owned(), value.to_owned(), matches!(a.edit.as_str(), "paid" | "local" | ""), waiting("character_save"))
        }
        Item::Keep => match a.edit.as_str() {
            "paid" => (tf("welcome.editor.buy", &[&price(a)]), balance(a), false, waiting("buy_save") || waiting("character_save")),
            "free" | "bought" => (t("welcome.save.label").to_owned(), t("welcome.save.ready").to_owned(), false, waiting("character_save")),
            _ => (t("welcome.keep.done").to_owned(), t("welcome.keep.done_value").to_owned(), false, false),
        },
        Item::Cancel => (t("welcome.cancel.label").to_owned(), t("welcome.cancel.value").to_owned(), false, false),
        Item::Play => (t("welcome.play.label").to_owned(), t("welcome.play.value").to_owned(), false, false),
        Item::RpFiles => {
            let (word, _) = rp_files()?;
            (t("rp_files.label").to_owned(), t(word).to_owned(), false, false)
        }
        Item::ServerPage => (
            t("welcome.page.label").to_owned(),
            if a.server.is_empty() { t("welcome.server.unnamed").to_owned() } else { a.server.clone() },
            false,
            a.welcome,
        ),
        _ => return None,
    })
}

/// The right-hand panel for a row of the page: title, text, notes.
pub(super) fn help(item: Item, a: &Account) -> Option<(String, String, Vec<String>)> {
    Some(match item {
        Item::Motd => (
            if a.server.is_empty() { t("welcome.server.unnamed").to_owned() } else { a.server.clone() },
            if a.motd.is_empty() { t("welcome.motd.none").to_owned() } else { a.motd.clone() },
            a.rules.iter().enumerate().map(|(i, r)| format!("\t{}. {r}", i + 1)).collect(),
        ),
        Item::Rule(i) => (t("welcome.section.rules").to_owned(), a.rules.get(i)?.clone(), vec![format!("\t{}", t("welcome.rules.about"))]),
        Item::SignIn => (t("welcome.signin.label").to_owned(), t("welcome.signin.about").to_owned(), vec![format!("\t{}", signed_text(a))]),
        Item::Tokens => (t("welcome.tokens.label").to_owned(), t("welcome.tokens.about").to_owned(), vec![format!("\t{}", balance(a))]),
        Item::Editor => {
            let key = linkomods::editor_key();
            let mut notes = Vec::new();
            if !linkomods::editor_on() {
                notes.push(format!("\t{}", t("welcome.editor.no_modmee")));
            }
            if a.preview {
                return Some((t("welcome.section.preview").to_owned(), tf("welcome.preview.about", &[&key]), notes));
            }
            if a.edit == "paid" {
                return Some((t("welcome.editor.change").to_owned(), tf("welcome.editor.change_about", &[&price(a), &key]), notes));
            }
            (t("welcome.editor.label").to_owned(), tf("welcome.editor.about", &[&key]), notes)
        }
        Item::Keep => match a.edit.as_str() {
            "paid" => (tf("welcome.editor.buy", &[&price(a)]), tf("welcome.editor.buy_about", &[&price(a), &balance(a)]), Vec::new()),
            "free" | "bought" => (t("welcome.save.label").to_owned(), t("welcome.save.about").to_owned(), Vec::new()),
            _ => (t("welcome.keep.done").to_owned(), t("welcome.keep.done_about").to_owned(), Vec::new()),
        },
        Item::Cancel => (t("welcome.cancel.label").to_owned(), t("welcome.cancel.about").to_owned(), Vec::new()),
        Item::SaveCharacter => (t("welcome.save.label").to_owned(), t("welcome.save.about").to_owned(), Vec::new()),
        Item::Play => (t("welcome.play.label").to_owned(), t("welcome.play.about").to_owned(), Vec::new()),
        Item::RpFiles => (t("rp_files.label").to_owned(), t(rp_files()?.1).to_owned(), Vec::new()),
        Item::ServerPage => (t("welcome.page.label").to_owned(), t("welcome.page.about").to_owned(), Vec::new()),
        _ => return None,
    })
}

/// Enter (or a click, or Right) on a row of the page. `true` when the row is one of the page's.
pub(super) fn act(s: &mut State, item: Item) -> bool {
    let Some(a) = account() else {
        return matches!(
            item,
            Item::Motd | Item::Rule(_) | Item::SignIn | Item::Tokens | Item::Editor | Item::SaveCharacter | Item::Keep | Item::Cancel | Item::Play | Item::RpFiles | Item::ServerPage
        );
    };
    match item {
        Item::Motd | Item::Rule(_) | Item::Tokens | Item::RpFiles => {}
        Item::SignIn => {
            if a.signed_in.is_empty() && a.accounts != "off" {
                s.menu.note = Some(match linkomods::multi_command("login", &[]) {
                    Ok(_) => t("welcome.signin.again").to_owned(),
                    Err(e) => e,
                });
            }
        }
        // The editor, free to open whatever the look costs: nothing is paid before it is seen.
        Item::Editor => match start_editor() {
            Ok(()) => super::menu::close(s),
            Err(e) => s.menu.note = Some(e),
        },
        Item::Keep => {
            if s.menu.look.welcome.asked.is_some() {
                s.menu.note = Some(t("welcome.refused.busy").to_owned());
                return true;
            }
            let (command, keys, what, note): (&str, &[(&str, &str)], &'static str, &str) = match a.edit.as_str() {
                "paid" => ("buy", &[("item", CHARACTER_EDIT), ("save", "1")], "buy_save", "welcome.editor.buying"),
                "free" | "bought" => ("character_save", &[], "character_save", "welcome.save.saving"),
                _ => ("editor_close", &[], "", "welcome.keep.closed"),
            };
            s.menu.note = Some(match linkomods::multi_command(command, keys) {
                Ok(id) => {
                    if !what.is_empty() {
                        s.menu.look.welcome.asked = Some((id, what));
                    }
                    t(note).to_owned()
                }
                Err(e) => e,
            });
        }
        Item::Cancel => {
            s.menu.note = Some(match linkomods::multi_command("editor_cancel", &[]) {
                Ok(_) => t("welcome.cancel.done").to_owned(),
                Err(e) => e,
            });
        }
        Item::SaveCharacter => {
            s.menu.note = Some(match a.edit.as_str() {
                "paid" => t("welcome.refused.pay_first").to_owned(),
                "free" | "bought" if s.menu.look.welcome.asked.is_some() => t("welcome.refused.busy").to_owned(),
                "free" | "bought" => match linkomods::multi_command("character_save", &[]) {
                    Ok(id) => {
                        s.menu.look.welcome.asked = Some((id, "character_save"));
                        t("welcome.save.saving").to_owned()
                    }
                    Err(e) => e,
                },
                _ => t("welcome.refused.not_signed_in").to_owned(),
            });
        }
        Item::Play => {
            match linkomods::multi_command("welcome_done", &[]) {
                Ok(_) => super::menu::close(s),
                Err(e) => s.menu.note = Some(e),
            }
        }
        Item::ServerPage => super::look::to_server_tab(s),
        _ => return false,
    }
    true
}

#[cfg(test)]
mod tests {
    use super::*;
    use super::linkomods::ShopItem;

    fn account(edit: &str) -> Account {
        Account {
            server: "LinkoArts".into(),
            motd: "Привет".into(),
            accounts: "required".into(),
            welcome: true,
            signed_in: "Linko".into(),
            mur_tokens: Some(120),
            character: edit == "paid",
            edit: edit.into(),
            edit_price: Some(50),
            rules: vec!["Без читов".into(), "Уважайте других".into()],
            shop: vec![ShopItem { id: CHARACTER_EDIT.into(), title: "Смена внешности".into(), price: 50 }],
            ..Account::default()
        }
    }

    /// Not read yet is on; refused, all or some, is said.
    #[test]
    fn the_rp_files_are_said_by_what_came_of_them() {
        for (applied, refused, word) in [(0, 0, "on"), (1, 0, "on"), (2, 0, "on"), (1, 1, "part"), (0, 2, "none"), (0, 1, "none")] {
            let (short, whole) = rp_files_keys(applied, refused);
            assert_eq!((short.to_owned(), whole.to_owned()), (format!("rp_files.{word}"), format!("rp_files.{word}_about")), "{applied} {refused}");
            assert!(t(short) != short && t(whole) != whole, "{word}");
        }
    }

    #[test]
    fn the_page_has_the_greeting_the_rules_the_character_and_play() {
        let a = account("free");
        let sections = sections(&a);
        let items: Vec<Item> = sections.iter().flat_map(|(_, i)| i.iter().copied()).collect();
        assert_eq!(
            items,
            [Item::Motd, Item::Rule(0), Item::Rule(1), Item::SignIn, Item::Tokens, Item::Editor, Item::SaveCharacter, Item::Play]
        );
        assert_eq!(sections[0].0, "LinkoArts");
        // Not signed in: no balance row.
        let none = Account { signed_in: String::new(), ..account("local") };
        assert!(!sections_items(&none).contains(&Item::Tokens));
        for item in items {
            assert!(row(item, &a, &Page::default()).is_some(), "{item:?}");
            assert!(help(item, &a).is_some(), "{item:?}");
        }
    }

    fn sections_items(a: &Account) -> Vec<Item> {
        sections(a).into_iter().flat_map(|(_, i)| i).collect()
    }

    #[test]
    fn a_change_of_look_is_seen_first_then_bought_with_its_price_on_the_button() {
        let _g = crate::settings::test_globals();
        let free = row(Item::Editor, &account("free"), &Page::default()).unwrap();
        let paid = row(Item::Editor, &account("paid"), &Page::default()).unwrap();
        assert_ne!(free.0, paid.0);
        assert!(paid.1.contains("50"), "the price, paid after the preview: {}", paid.1);
        // In the preview: keep it (buy, with the price and the balance beside it) or cancel.
        let seeing = |edit: &str| Account { preview: true, ..account(edit) };
        assert_eq!(
            sections_items(&seeing("paid")),
            [Item::Motd, Item::Rule(0), Item::Rule(1), Item::SignIn, Item::Tokens, Item::Editor, Item::Keep, Item::Cancel, Item::Play]
        );
        let buy = row(Item::Keep, &seeing("paid"), &Page::default()).unwrap();
        assert!(buy.0.contains("50"), "{}", buy.0);
        assert!(buy.1.contains("120"), "the balance beside it: {}", buy.1);
        assert_eq!(row(Item::Keep, &seeing("free"), &Page::default()).unwrap().0, t("welcome.save.label"));
        assert_eq!(row(Item::Keep, &seeing("local"), &Page::default()).unwrap().0, t("welcome.keep.done"));
        for item in [Item::Editor, Item::Keep, Item::Cancel] {
            assert!(help(item, &seeing("paid")).is_some(), "{item:?}");
        }
        // Saving: open while free or bought, shut while a change is to be paid for.
        assert!(!row(Item::SaveCharacter, &account("free"), &Page::default()).unwrap().2);
        assert!(row(Item::SaveCharacter, &account("paid"), &Page::default()).unwrap().2);
        assert_eq!(row(Item::Tokens, &account("free"), &Page::default()).unwrap().1, tf("welcome.tokens.value", &[&120]));
    }

    #[test]
    fn the_servers_answer_to_an_order_is_taken_once() {
        let lobby = |command: &str, answer: &str| Lobby {
            command: command.into(),
            account: Some(Account { shop_answer: answer.into(), ..account("paid") }),
            ..Lobby::default()
        };
        let mut asked = Some((7, "buy_save"));
        assert_eq!(answer(Some(&lobby("7:ok", "6:buy:ok")), &mut asked), None, "an older answer");
        assert!(asked.is_some());
        // Not enough tokens: the price and the balance are said.
        let short = Lobby {
            command: "7:ok".into(),
            account: Some(Account { shop_answer: "7:buy:error:insufficient_tokens".into(), mur_tokens: Some(20), ..account("paid") }),
            ..Lobby::default()
        };
        assert_eq!(answer(Some(&short), &mut asked), Some(tf("welcome.refused.short", &[&50, &20])));
        assert!(asked.is_none());
        let mut asked = Some((5, "buy_save"));
        assert_eq!(answer(Some(&lobby("5:ok", "5:buy:error:limit")), &mut asked).as_deref(), Some(t("welcome.refused.limit")));
        // Bought, then saved under the same id: both are said, once each.
        let mut asked = Some((6, "buy_save"));
        assert_eq!(answer(Some(&lobby("6:ok", "6:buy:ok")), &mut asked).as_deref(), Some(t("welcome.answer.bought")));
        assert_eq!(asked, Some((6, "character_save")));
        assert_eq!(answer(Some(&lobby("6:ok", "6:buy:ok")), &mut asked), None);
        assert_eq!(answer(Some(&lobby("6:ok", "6:character_save:ok")), &mut asked).as_deref(), Some(t("welcome.answer.saved")));
        assert!(asked.is_none());
        let mut asked = Some((8, "character_save"));
        assert_eq!(answer(Some(&lobby("8:error:pay_first", "")), &mut asked).as_deref(), Some(t("welcome.refused.pay_first")));
        // A story hero's look on an RP server: what to do, not the code.
        let mut asked = Some((9, "character_save"));
        assert_eq!(answer(Some(&lobby("9:ok", "9:character_save:error:story_look")), &mut asked).as_deref(), Some(t("welcome.refused.story_look")));
        let mut asked = Some((9, "character_save"));
        assert_eq!(answer(Some(&lobby("9:ok", "9:character_save:ok")), &mut asked).as_deref(), Some(t("welcome.answer.saved")));
    }

    fn state() -> State {
        State {
            path: Default::default(),
            file: crate::settings::file::File::parse(""),
            opts: Vec::new(),
            menu: Default::default(),
            manager: None,
            live: false,
            applied: false,
        }
    }

    #[test]
    fn refused_for_forbidden_files_the_window_says_which_once_in_any_state() {
        let mut s = state();
        let now = Instant::now();
        let refused = |message: &str| Lobby {
            state: "error".into(),
            account: Some(Account { auth_error: FORBIDDEN_MODS.into(), auth_message: message.into(), signed_in: String::new(), ..account("free") }),
            ..Lobby::default()
        };
        let first = refused("Отключите на нашем сервере: cptntrainer.dll");
        assert_eq!(poll_at(&mut s, Some(&first), false, now), Poll::Forbidden, "not connected: said all the same");
        assert_eq!(poll_at(&mut s, Some(&first), false, now), Poll::Nothing, "once for this refusal");
        assert_eq!(poll_at(&mut s, Some(&refused("Отключите: other.asi")), true, now), Poll::Repaint, "not over a menu open");
        assert_eq!(poll_at(&mut s, Some(&refused("Отключите: other.asi")), false, now), Poll::Forbidden, "another refusal: again");
        // The window's face: the server's words and the advice.
        super::super::look::greet::open(&mut s, super::super::look::greet::Step::Forbidden);
        assert!(super::super::look::greet::paints(&s, &first));
    }

    #[test]
    fn the_window_opens_in_the_world_until_next_and_the_page_repaints_on_a_change() {
        let mut s = state();
        let lobby = |a: Account, in_world: bool| Lobby { state: "connected".into(), in_world: Some(in_world), account: Some(a), ..Lobby::default() };
        let now = Instant::now();
        // On the loading screen: not yet; in the world: open.
        assert_eq!(poll_at(&mut s, Some(&lobby(account("free"), false)), false, now), Poll::Nothing);
        assert_eq!(poll_at(&mut s, Some(&lobby(account("free"), true)), false, now), Poll::Open);
        // Shut without «Далее» (F10, the server left): open again.
        assert_eq!(poll_at(&mut s, Some(&lobby(account("free"), true)), false, now), Poll::Open);
        // «Далее»: not again while the mod has not said so yet, nor once it has.
        s.menu.look.welcome.answered = Some(now);
        assert_eq!(poll_at(&mut s, Some(&lobby(account("free"), true)), false, now), Poll::Nothing);
        let answered = Account { welcome: false, ..account("free") };
        assert_eq!(poll_at(&mut s, Some(&lobby(answered, true)), false, now + Duration::from_secs(20)), Poll::Nothing);
        // Open, and the balance changes: shown again.
        let richer = lobby(Account { welcome: false, mur_tokens: Some(70), ..account("free") }, true);
        assert_eq!(poll_at(&mut s, Some(&richer), true, now), Poll::Repaint);
        assert_eq!(poll_at(&mut s, Some(&richer), true, now), Poll::Nothing);
        let lobby = |a: Account| lobby(Account { welcome: false, ..a }, true);
        // An answer to an order is put at the foot.
        s.menu.look.welcome.asked = Some((5, "character_save"));
        let saved = lobby(Account { shop_answer: "5:character_save:ok".into(), ..account("free") });
        assert_eq!(poll_with(&mut s, Some(&saved), true), Poll::Repaint);
        assert_eq!(s.menu.note.as_deref(), Some(t("welcome.answer.saved")));
        // No server, or an old one: nothing.
        assert_eq!(poll_with(&mut state(), None, false), Poll::Nothing);
    }

    /// The greeting is not kept up once the mod stops waiting for it (`welcome = 0`, its own
    /// order or time out): the window shuts at the next look, while «Изменить внешность?», asked
    /// for by «Далее», stays; a greeting still waited for stays too.
    #[test]
    fn the_greeting_shuts_when_the_mod_no_longer_waits_for_it() {
        use super::super::look::greet::{Step, open};
        let lobby = |welcome: bool| Lobby {
            state: "connected".into(),
            in_world: Some(true),
            account: Some(Account { welcome, ..account("free") }),
            ..Lobby::default()
        };
        let now = Instant::now();
        let mut s = state();
        open(&mut s, Step::Hello);
        assert_ne!(poll_at(&mut s, Some(&lobby(true)), true, now), Poll::Close, "still waited for");
        assert_eq!(poll_at(&mut s, Some(&lobby(false)), true, now), Poll::Close);
        // The next face, after «Далее»: stays.
        s.menu.look.greet.step = Step::Look;
        assert_ne!(poll_at(&mut s, Some(&lobby(false)), true, now), Poll::Close);
        // The window shut: nothing to shut.
        s.menu.look.greet.open = false;
        s.menu.look.greet.step = Step::Hello;
        assert_ne!(poll_at(&mut s, Some(&lobby(false)), false, now), Poll::Close);
        // No status read (the mod's file old or gone): the greeting is not taken away for that.
        open(&mut s, Step::Hello);
        assert_ne!(poll_at(&mut s, None, true, now), Poll::Close);
    }

    #[test]
    fn why_a_sign_in_failed_is_said() {
        let _g = crate::settings::test_globals();
        let mut a = Account { signed_in: String::new(), auth_error: "banned".into(), auth_message: "до 20.12".into(), ..account("local") };
        assert!(signed_text(&a).contains("до 20.12"));
        a.auth_error = FORBIDDEN_MODS.into();
        a.auth_message = "Отключите на нашем сервере: cptntrainer.dll".into();
        assert_eq!(signed_text(&a), tf("welcome.auth.forbidden_mods", &[&a.auth_message]));
        a.auth_error = "no_token".into();
        assert_eq!(signed_text(&a), t("welcome.auth.no_token"));
        a.accounts = "off".into();
        assert_eq!(signed_text(&a), t("welcome.signin.off"));
        a.kicked = "AFK".into();
        assert!(signed_text(&a).contains("AFK"));
    }
}
