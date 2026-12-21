//! The settings table's texts in the catalogs (`locales/*.json`, built into
//! `larp_core::i18n`): an option's label is `setting.{key}.label`, what it
//! does `setting.{key}.about`, a worded choice or default the message
//! `larp_game::settings::choice_key` names, and a language its catalog's
//! own name.
//!
//! Kept out of `src/settings.rs`, which the launcher compiles on its own
//! (`launcher/src-tauri/src/settings.rs`) without `larp_core`.
//!
//! No test here switches the display language, so `lookup` reads the
//! default (English) catalog. A menu falls back to English for a message
//! another catalog lacks, so `lookup` cannot tell that one is missing
//! there: the catalogs' files are read for that.

use larp_core::i18n;
use larp_game::settings::{SETTINGS, Setting, Target, choice_key, in_menu, message_keys};

/// Every catalog's tag and text.
fn catalogs() -> Vec<(String, String)> {
    let dir = concat!(env!("CARGO_MANIFEST_DIR"), "/../../locales");
    let mut out = Vec::new();
    for entry in std::fs::read_dir(dir).unwrap_or_else(|e| panic!("{dir}: {e}")) {
        let path = entry.unwrap().path();
        if path.extension().is_some_and(|x| x == "json") {
            let tag = path.file_stem().unwrap().to_string_lossy().into_owned();
            let text = std::fs::read_to_string(&path).unwrap_or_else(|e| panic!("{}: {e}", path.display()));
            out.push((tag, text));
        }
    }
    out.sort();
    assert_eq!(out.len(), i18n::languages().count(), "a catalog file for each built-in language");
    for (tag, _) in &out {
        assert!(i18n::languages().any(|(t, _)| t == tag), "{tag} is not built in");
    }
    out
}

/// Whether a catalog's text has a message of this key.
fn has(catalog: &str, key: &str) -> bool {
    catalog.contains(&format!("\"{key}\": \""))
}

/// The message keys of an option's worded choices and default.
fn choice_keys(s: &Setting) -> impl Iterator<Item = (&'static str, &'static str)> {
    s.choices
        .iter()
        .map(|c| c.text)
        .chain(s.target.layer_default())
        .filter_map(|text| choice_key(text).map(|key| (text, key)))
}

#[test]
fn every_option_has_label_and_about_messages_in_the_catalogues() {
    // The menu reads `setting.{key}.label` / `.about` from the catalogues
    // and falls back to the definition's English strings when a key is
    // absent, so a missing key shows English in every locale instead of
    // failing anywhere.
    let catalogs = catalogs();
    // (Rows LinkoArts' F10 does not show, `NOT_IN_MENU`, have no words in its catalogues.)
    for s in SETTINGS.iter().filter(|s| in_menu(s.key)) {
        let (label, about) = message_keys(s.key);
        for key in [label, about] {
            assert!(i18n::lookup(&key).is_some(), "{key} is missing from the English catalogue");
            for (tag, text) in &catalogs {
                assert!(has(text, &key), "{key} is missing from locales/{tag}.json");
            }
        }
    }
}

#[test]
fn the_english_catalogue_says_what_the_table_says() {
    // One English text for an option: the settings file's comments are
    // written from the table, the menu from the catalogue.
    for s in SETTINGS.iter().filter(|s| in_menu(s.key)) {
        let (label, about) = message_keys(s.key);
        assert_eq!(i18n::lookup(&label), Some(s.label), "{label}");
        assert_eq!(i18n::lookup(&about), Some(s.about), "{about}");
    }
}

#[test]
fn every_worded_choice_and_default_has_its_message_in_the_catalogues() {
    let catalogs = catalogs();
    for s in SETTINGS {
        for (text, key) in choice_keys(s) {
            // The file's word is the English one.
            assert_eq!(i18n::lookup(key), Some(text), "{}: {key}", s.key);
            for (tag, catalog) in &catalogs {
                assert!(has(catalog, key), "{}: {key} is missing from locales/{tag}.json", s.key);
            }
        }
    }
}

#[test]
fn the_language_option_offers_the_catalogues_by_their_tags() {
    let def = SETTINGS.iter().find(|s| s.target == Target::Language).expect("the language option");
    assert_eq!(def.env, Some(i18n::LANGUAGE));
    let mut offered: Vec<&str> = def.choices.iter().map(|c| c.text).collect();
    let mut built_in: Vec<&str> = i18n::languages().map(|(tag, _)| tag).collect();
    offered.sort_unstable();
    built_in.sort_unstable();
    assert_eq!(offered, built_in);
    for c in def.choices {
        // Shown by the catalog's own name; the tag written is the catalog's, to the letter.
        assert!(i18n::language_name(c.text).is_some_and(|name| !name.is_empty()), "{}", c.text);
        assert_eq!(i18n::language_tag(c.text), Some(c.text));
    }
}
