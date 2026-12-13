//! LinkoArts: the welcome page of a LinkoArts server, F10's «Сервер» tab, in the new look.
//!
//! The online mod (Kerosene Multi, LinkoArts' release) writes what the server said at the end of
//! `mods\Multi\status.ini` (`menu::linkomods::Account`): its name, the message of the day, the
//! rules, who this player is signed in as, the Mur-token balance and what the character editor
//! costs. The page opens by itself the first time a server's greeting is waiting (once per
//! server in a game), and is a tab while the game is on such a server:
//!
//! * the greeting and the rules;
//! * the sign-in and the Mur-token balance;
//! * «Редактор персонажа»: opens Modmee's editor (its key pressed for the player); the first
//!   look is free, a change after it is bought first: «Купить смену внешности — N токенов»;
//! * «Сохранить персонажа»: the look the mod sends to the lobby, kept on the server;
//! * «Играть»: the greeting answered, the page shut.
//!
//! Every button is an order for the mod in `mods\Multi\command.ini` (`menu::linkomods::multi_command`):
//! `login`, `buy` with `item`, `character_save`, `welcome_done`. What the server answered comes
//! back in the status file (`shop_answer`, `command`) and is shown at the foot.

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
    /// The welcome page is to open by itself.
    Open,
}

/// What this page keeps between polls.
#[derive(Debug, Default)]
pub(super) struct Page {
    at: Option<Instant>,
    /// The server the page opened by itself for, in this game.
    opened: String,
    /// The account as last seen, to repaint when it changes.
    seen: Option<Account>,
    /// An order waiting for the server's answer: its id and what it was (`buy`, `character_save`).
    asked: Option<(u64, &'static str)>,
}

fn t(key: &str) -> &str {
    larp_core::i18n::text(key)
}

fn tf(key: &str, args: &[&dyn std::fmt::Display]) -> String {
    larp_core::i18n::format(key, args)
}

/// The account the status file has now.
pub(super) fn account() -> Option<Account> {
    linkomods::lobby().and_then(|l| l.account)
}

/// Looks at the status file at most once a second: the answer to an order, a change to show,
/// or the page to open. `open`: whether the menu is shown now.
pub(super) fn poll(s: &mut State, now: Instant, open: bool) -> Poll {
    if s.menu.look.welcome.at.is_some_and(|at| now < at + EVERY) {
        return Poll::Nothing;
    }
    s.menu.look.welcome.at = Some(now);
    let lobby = linkomods::lobby();
    poll_with(s, lobby.as_ref(), open)
}

fn poll_with(s: &mut State, lobby: Option<&Lobby>, open: bool) -> Poll {
    let page = &mut s.menu.look.welcome;
    let account = lobby.and_then(|l| l.account.clone());
    let mut changed = account != page.seen;
    if let Some(note) = answer(lobby, &mut page.asked) {
        s.menu.note = Some(note);
        changed = true;
    }
    let page = &mut s.menu.look.welcome;
    page.seen = account;
    if !open
        && let Some(server) = linkomods::welcome_due(lobby, &page.opened)
    {
        page.opened = server;
        return Poll::Open;
    }
    if changed && open { Poll::Repaint } else { Poll::Nothing }
}

/// What the server answered to the order waiting, in the player's words; the order is then
/// no longer waiting.
fn answer(lobby: Option<&Lobby>, asked: &mut Option<(u64, &'static str)>) -> Option<String> {
    let (id, _) = (*asked)?;
    let lobby = lobby?;
    let prefix = format!("{id}:");
    // Refused by the mod at once (`command=<id>:error:<why>`).
    if let Some(why) = lobby.command.strip_prefix(&prefix).and_then(|r| r.strip_prefix("error:")) {
        *asked = None;
        return Some(refusal(why));
    }
    let a = lobby.account.as_ref()?;
    let rest = a.shop_answer.strip_prefix(&prefix)?;
    *asked = None;
    let (op, outcome) = rest.split_once(':').unwrap_or((rest, ""));
    Some(match (op, outcome) {
        ("buy", "ok") => t("welcome.answer.bought").to_owned(),
        ("character_save", "ok") => t("welcome.answer.saved").to_owned(),
        (_, outcome) => refusal(outcome.strip_prefix("error:").unwrap_or(outcome)),
    })
}

/// Why an order was refused, in the player's words.
fn refusal(why: &str) -> String {
    match why {
        "insufficient_tokens" => t("welcome.refused.insufficient_tokens").to_owned(),
        "murchat_unavailable" => t("welcome.refused.murchat_unavailable").to_owned(),
        "not_connected" => t("welcome.refused.not_connected").to_owned(),
        "not_signed_in" => t("welcome.refused.not_signed_in").to_owned(),
        "pay_first" => t("welcome.refused.pay_first").to_owned(),
        "busy" => t("welcome.refused.busy").to_owned(),
        "not_read" => t("welcome.refused.not_read").to_owned(),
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
    out.push((t("welcome.section.character").to_owned(), vec![Item::Editor, Item::SaveCharacter]));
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
        "no_token" | "" => t("welcome.auth.no_token").to_owned(),
        other => tf("welcome.auth.failed", &[&other]),
    }
}

/// The online tab's line about the account: the name and the balance.
pub(super) fn summary(a: &Account) -> String {
    if a.signed_in.is_empty() {
        return signed_text(a);
    }
    match a.mur_tokens {
        Some(_) => format!("{} · {}", a.signed_in, balance(a)),
        None => a.signed_in.clone(),
    }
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
        Item::Editor => match a.edit.as_str() {
            "paid" => (tf("welcome.editor.buy", &[&price(a)]), balance(a), false, waiting("buy")),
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
        Item::Play => (t("welcome.play.label").to_owned(), t("welcome.play.value").to_owned(), false, false),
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
            if a.edit == "paid" {
                return Some((tf("welcome.editor.buy", &[&price(a)]), tf("welcome.editor.buy_about", &[&price(a), &balance(a)]), notes));
            }
            (t("welcome.editor.label").to_owned(), tf("welcome.editor.about", &[&key]), notes)
        }
        Item::SaveCharacter => (t("welcome.save.label").to_owned(), t("welcome.save.about").to_owned(), Vec::new()),
        Item::Play => (t("welcome.play.label").to_owned(), t("welcome.play.about").to_owned(), Vec::new()),
        Item::ServerPage => (t("welcome.page.label").to_owned(), t("welcome.page.about").to_owned(), Vec::new()),
        _ => return None,
    })
}

/// Enter (or a click, or Right) on a row of the page. `true` when the row is one of the page's.
pub(super) fn act(s: &mut State, item: Item) -> bool {
    let Some(a) = account() else {
        return matches!(item, Item::Motd | Item::Rule(_) | Item::SignIn | Item::Tokens | Item::Editor | Item::SaveCharacter | Item::Play | Item::ServerPage);
    };
    match item {
        Item::Motd | Item::Rule(_) | Item::Tokens => {}
        Item::SignIn => {
            if a.signed_in.is_empty() && a.accounts != "off" {
                s.menu.note = Some(match linkomods::multi_command("login", &[]) {
                    Ok(_) => t("welcome.signin.again").to_owned(),
                    Err(e) => e,
                });
            }
        }
        Item::Editor => {
            if a.edit == "paid" {
                if s.menu.look.welcome.asked.is_some() {
                    s.menu.note = Some(t("welcome.refused.busy").to_owned());
                    return true;
                }
                s.menu.note = Some(match linkomods::multi_command("buy", &[("item", CHARACTER_EDIT)]) {
                    Ok(id) => {
                        s.menu.look.welcome.asked = Some((id, "buy"));
                        t("welcome.editor.buying").to_owned()
                    }
                    Err(e) => e,
                });
            } else if !linkomods::editor_on() {
                s.menu.note = Some(t("welcome.editor.no_modmee").to_owned());
            } else {
                match linkomods::open_editor() {
                    Ok(()) => super::menu::close(s),
                    Err(e) => s.menu.note = Some(e),
                }
            }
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
    fn a_change_of_look_is_bought_and_its_price_is_on_the_button() {
        let _g = crate::settings::test_globals();
        let free = row(Item::Editor, &account("free"), &Page::default()).unwrap();
        let paid = row(Item::Editor, &account("paid"), &Page::default()).unwrap();
        assert_ne!(free.0, paid.0);
        assert!(paid.0.contains("50"), "{}", paid.0);
        assert!(paid.1.contains("120"), "the balance beside it: {}", paid.1);
        // Saving: open while free or bought, shut while a change is to be paid for.
        assert!(!row(Item::SaveCharacter, &account("free"), &Page::default()).unwrap().2);
        assert!(row(Item::SaveCharacter, &account("paid"), &Page::default()).unwrap().2);
        assert_eq!(summary(&account("free")), format!("Linko · {}", tf("welcome.tokens.value", &[&120])));
    }

    #[test]
    fn the_servers_answer_to_an_order_is_taken_once() {
        let lobby = |command: &str, answer: &str| Lobby {
            command: command.into(),
            account: Some(Account { shop_answer: answer.into(), ..account("paid") }),
            ..Lobby::default()
        };
        let mut asked = Some((7, "buy"));
        assert_eq!(answer(Some(&lobby("7:ok", "6:buy:ok")), &mut asked), None, "an older answer");
        assert!(asked.is_some());
        let got = answer(Some(&lobby("7:ok", "7:buy:error:insufficient_tokens")), &mut asked);
        assert_eq!(got.as_deref(), Some(t("welcome.refused.insufficient_tokens")));
        assert!(asked.is_none());
        let mut asked = Some((8, "character_save"));
        assert_eq!(answer(Some(&lobby("8:error:pay_first", "")), &mut asked).as_deref(), Some(t("welcome.refused.pay_first")));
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
    fn the_page_opens_by_itself_once_per_server_and_repaints_on_a_change() {
        let mut s = state();
        let lobby = |a: Account| Lobby { account: Some(a), ..Lobby::default() };
        let greeted = lobby(account("free"));
        assert_eq!(poll_with(&mut s, Some(&greeted), false), Poll::Open);
        // Shut by the player without «Играть»: not opened again for this server.
        assert_eq!(poll_with(&mut s, Some(&greeted), false), Poll::Nothing);
        // Open, and the balance changes: shown again.
        let richer = lobby(Account { mur_tokens: Some(70), ..account("free") });
        assert_eq!(poll_with(&mut s, Some(&richer), true), Poll::Repaint);
        assert_eq!(poll_with(&mut s, Some(&richer), true), Poll::Nothing);
        // Another server greets: its page opens.
        let other = lobby(Account { server: "Другой".into(), ..account("free") });
        assert_eq!(poll_with(&mut s, Some(&other), false), Poll::Open);
        // An answer to an order is put at the foot.
        s.menu.look.welcome.asked = Some((5, "character_save"));
        let saved = lobby(Account { shop_answer: "5:character_save:ok".into(), ..account("free") });
        assert_eq!(poll_with(&mut s, Some(&saved), true), Poll::Repaint);
        assert_eq!(s.menu.note.as_deref(), Some(t("welcome.answer.saved")));
        // No server, or an old one: nothing.
        assert_eq!(poll_with(&mut state(), None, false), Poll::Nothing);
    }

    #[test]
    fn why_a_sign_in_failed_is_said() {
        let _g = crate::settings::test_globals();
        let mut a = Account { signed_in: String::new(), auth_error: "banned".into(), auth_message: "до 20.12".into(), ..account("local") };
        assert!(signed_text(&a).contains("до 20.12"));
        a.auth_error = "no_token".into();
        assert_eq!(signed_text(&a), t("welcome.auth.no_token"));
        a.accounts = "off".into();
        assert_eq!(signed_text(&a), t("welcome.signin.off"));
        a.kicked = "AFK".into();
        assert!(signed_text(&a).contains("AFK"));
    }
}
