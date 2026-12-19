//! The settings file: an ini of `key = value` lines under `[section]`
//! headers, with `;` or `#` comments. Kept as its lines, so that a value
//! changed from the menu replaces its one line and every comment stays.

use larp_game::settings::{Page, Setting, When};

pub(super) struct File {
    bom: bool,
    newline: &'static str,
    lines: Vec<String>,
}

/// One `key = value` line: its number (from 1), the key and the value,
/// trimmed, without an inline comment.
pub(super) struct Entry<'a> {
    pub(super) line: usize,
    pub(super) key: &'a str,
    pub(super) value: &'a str,
}

/// A `key = value` line's value (the text after `=`) split into the value
/// and where its inline comment starts, if it has one.
///
/// As before, a `;` or `#` anywhere in a plain value starts a comment
/// (`x;note`, `x ; note`). A value in double quotes is read up to its
/// closing quote, so it can hold either: `"D:\My #1 games\cache" ; mine` is
/// the folder and a comment. The closing quote is the first quote followed
/// by spaces and then a comment, or, with none, the last quote followed only
/// by spaces; so a value may hold quotes itself (`""a" b"` is `"a" b`), and
/// a comment that holds or ends in a quote stays a comment (`"b" ; x"` is
/// `b`). A value with no such quote (`"a"junk`, `"no end`) is read the plain
/// way, whole up to its comment. The menu's save writes quotes itself when a
/// value needs them ([`written`]), and what it writes reads back, except a
/// value holding a quote then spaces and a `;` or `#`, which no line can
/// tell from a value and a comment (a Windows path holds no quote).
fn split_value(value: &str) -> (&str, Option<usize>) {
    let start = value.len() - value.trim_start().len();
    if let Some(rest) = value[start..].strip_prefix('"') {
        let mut quotes = rest.match_indices('"').map(|(at, _)| at);
        let end = quotes.clone().find(|&at| rest[at + 1..].trim_start().starts_with([';', '#'])).or_else(|| quotes.next_back().filter(|&at| rest[at + 1..].trim().is_empty()));
        if let Some(end) = end {
            let after = start + 1 + end + 1;
            let comment = value[after..].find([';', '#']).map(|at| after + at);
            return (&rest[..end], comment);
        }
    }
    let comment = value.find([';', '#']);
    (value[..comment.unwrap_or(value.len())].trim(), comment)
}

/// `value` as the menu's save writes it: in double quotes when, written
/// plain, it would not read back as itself (a `;` or `#` in it, spaces at
/// either end, or a leading quote).
fn written(value: &str) -> std::borrow::Cow<'_, str> {
    if value.contains([';', '#']) || value.trim() != value || value.starts_with('"') {
        format!("\"{value}\"").into()
    } else {
        value.into()
    }
}

/// A line's key and value, if it is a `key = value` line.
fn entry(line: &str) -> Option<(&str, &str)> {
    let t = line.trim();
    if t.is_empty() || t.starts_with([';', '#', '[']) {
        return None;
    }
    let (key, value) = t.split_once('=')?;
    Some((key.trim(), split_value(value).0))
}

/// A `key = value` line's inline comment, from its `;` or `#` on (what
/// [`entry`] leaves out of the value), trailing spaces left out.
fn inline_comment(line: &str) -> Option<&str> {
    let (_, value) = line.split_once('=')?;
    let at = split_value(value).1?;
    Some(value[at..].trim_end())
}

/// The section a page's options are in.
pub(super) fn section(page: Page) -> &'static str {
    match page {
        Page::Picture => "picture",
        Page::Untested => "untested",
    }
}

impl File {
    pub(super) fn parse(text: &str) -> File {
        let bom = text.starts_with('\u{feff}');
        let text = text.strip_prefix('\u{feff}').unwrap_or(text);
        File {
            bom,
            newline: if text.contains("\r\n") { "\r\n" } else { "\n" },
            lines: text
                .lines()
                .map(|l| match entry(l).and_then(|(k, _)| larp_game::settings::renamed_key(k).map(|new| (k, new))) {
                    // An option's old key is read, and saved again, as its current one.
                    Some((old, new)) => l.replacen(old, new, 1),
                    None => l.to_owned(),
                })
                .collect(),
        }
    }

    /// Lines that are not entries, comments, blank or a section header.
    pub(super) fn strays(&self) -> impl Iterator<Item = usize> + '_ {
        self.lines.iter().enumerate().filter_map(|(i, l)| {
            let t = l.trim();
            let plain = t.is_empty()
                || t.starts_with([';', '#'])
                || (t.starts_with('[') && t.ends_with(']'));
            (!plain && entry(l).is_none()).then_some(i + 1)
        })
    }

    pub(super) fn entries(&self) -> impl Iterator<Item = Entry<'_>> {
        self.lines.iter().enumerate().filter_map(|(i, l)| {
            entry(l).map(|(key, value)| Entry {
                line: i + 1,
                key,
                value,
            })
        })
    }

    /// `key = value` in place of the key's last line; a key the file does
    /// not have goes at the end of its section, a section it does not have
    /// at the end of the file. The replaced line's inline comment stays
    /// after the new value.
    pub(super) fn set(&mut self, key: &str, value: &str, page: Page) {
        let line = format!("{key} = {}", written(value));
        if let Some(i) = self
            .lines
            .iter()
            .rposition(|l| entry(l).is_some_and(|(k, _)| k == key))
        {
            self.lines[i] = match inline_comment(&self.lines[i]) {
                Some(comment) => format!("{line} {comment}"),
                None => line,
            };
            return;
        }
        let header = format!("[{}]", section(page));
        match self.lines.iter().position(|l| l.trim() == header) {
            Some(start) => {
                // After the section's last entry, or its header.
                let end = self.lines[start + 1..]
                    .iter()
                    .position(|l| l.trim().starts_with('['))
                    .map_or(self.lines.len(), |n| start + 1 + n);
                let after = (start + 1..end)
                    .rev()
                    .find(|&i| entry(&self.lines[i]).is_some())
                    .unwrap_or(start);
                self.lines.insert(after + 1, line);
            }
            None => {
                self.lines.push(String::new());
                self.lines.push(header);
                self.lines.push(line);
            }
        }
    }

    pub(super) fn text(&self) -> String {
        let mut text = String::from(if self.bom { "\u{feff}" } else { "" });
        text.push_str(&self.lines.join(self.newline));
        text.push_str(self.newline);
        text
    }
}

/// The values an option takes, for its comment and for a warning.
pub(super) fn values(setting: &Setting) -> String {
    let numbers: Vec<Option<i64>> = setting
        .choices
        .iter()
        .map(|c| c.text.parse::<i64>().ok().filter(|&n| n as f64 == c.value))
        .collect();
    let consecutive = numbers.len() > 4
        && numbers.iter().all(Option::is_some)
        && numbers
            .windows(2)
            .all(|w| w[1].unwrap() == w[0].unwrap() + 1);
    if consecutive {
        return format!(
            "default, {} to {}",
            setting.choices[0].text,
            setting.choices[setting.choices.len() - 1].text
        );
    }
    let mut out = String::from("default");
    for c in setting.choices {
        out.push_str(", ");
        out.push_str(c.text);
    }
    out
}

/// When a change takes effect, as the file's comments say it (always English).
pub(super) fn when(when: When) -> String {
    match when {
        When::Now => "Takes effect at once.".into(),
        When::Reset => "Takes effect at once: the title makes its renderer's resources again.".into(),
        When::Start(why) => format!("Takes effect at the next start ({why})."),
    }
}

/// Localised version of [`when`] for the F10 overlay menu.
pub(super) fn when_localized(when: When) -> String {
    match when {
        When::Now => larp_core::i18n::text("menu.effect.now").to_owned(),
        When::Reset => larp_core::i18n::text("menu.effect.reset").to_owned(),
        When::Start(why) => larp_core::i18n::format("menu.effect.start", &[&localize_start_reason(why)]),
    }
}

/// The catalog's sentence for a reason a change waits for the next start. A reason of VODKA's
/// table the catalogs have no sentence for yet is shown as written, in English.
fn start_reason_key(why: &str) -> Option<&'static str> {
    let key = match why {
        "the title makes its window and back buffers at this size once, at start" => "setting.start_reason.resolution",
        "no hook of the condition of the settings manager's update" => "setting.start_reason.no_update_hook",
        "none of DLSS, FSR and XeSS is there, or no hook of the title's frame reset" => {
            "setting.start_reason.no_upscaler_or_reset"
        }
        "untested, given with others" => "setting.start_reason.untested_batch",
        why if why == super::RESET_AT_START => "setting.start_reason.reset_in_play",
        _ => return None,
    };
    Some(key)
}

fn localize_start_reason(why: &str) -> &str {
    match start_reason_key(why) {
        Some(key) => larp_core::i18n::text(key),
        None => why,
    }
}

/// The file as it is written when there is none: every option at its
/// default, which leaves the title's own values.
pub(super) fn default_text() -> String {
    let mut out = String::from(
        "; The compatibility layer's settings for this title: the title's graphics settings, which the
; console build has no menu for, and the layer's own options.
;
; `default` leaves the title's own value (the layer's, for one of the layer's options): with every key at
; default this file changes nothing. The menu over the game (F10) shows the same options and writes
; each change here at once, keeping these comments. An environment variable that sets the same thing
; (each option's comment names it) wins over this file. Unknown keys and values not listed are
; reported in the log and ignored.
",
    );
    for page in [Page::Picture, Page::Untested] {
        out.push('\n');
        match page {
            Page::Picture => out.push_str("; Settings whose effect was read in the title's code.\n"),
            Page::Untested => out.push_str(
                "; Untested: settings the title reads whose effect on this host is not known. Quality levels:\n\
                 ; low, medium, high, ultra.\n",
            ),
        }
        out.push_str(&format!("[{}]\n", section(page)));
        for s in super::definitions().filter(|s| s.page == page && !s.at_launch() && !s.ini_only()) {
            out.push('\n');
            out.push_str(&format!("; {}. {}\n", s.label, s.about));
            let mut tail = format!("Values: {}. {}", values(s), when(s.when));
            if let Some(var) = s.env {
                tail.push_str(&format!(" {var} wins over it."));
            }
            out.push_str(&format!("; {tail}\n"));
            out.push_str(&format!("{} = default\n", s.key));
        }
    }
    // The layer's own keys (`super::LAYER_KEYS`), not in the menu.
    out.push_str(
        "\n; Layer settings read at startup.\n\
         [layer]\n\
         \n\
         ; Keep warmed graphics pipelines resident in system RAM. Enable only on PCs with 64 GB\n\
         ; or more of installed system RAM and sufficient commit headroom.\n\
         ; Values: default (off), off, on. Takes effect at the next start. LARP_KEEP_GRAPHICS_PIPELINES wins.\n\
         keep_graphics_pipelines = default\n\
         \n\
         ; Worker threads for background shader/pipeline compilation (the build at the menu,\n\
         ; above all after an update). `low` compiles more slowly on fewer threads, for a cooler,\n\
         ; quieter machine; a number sets the count.\n\
         ; Values: default (by processors and memory), low, medium, high, max, or a number\n\
         ; (1 to 32). Takes effect at the next start. LARP_PRELOAD_THREADS wins over it\n\
         ; (LARP_PRELOAD_CPU when that is unset).\n\
         preload_threads = default\n",
    );
    out
}

#[cfg(test)]
mod tests {
    use super::*;
    use larp_game::settings::SETTINGS;

    #[test]
    fn an_old_key_is_read_and_saved_as_the_current_one() {
        // A settings.ini larp 0.48 wrote, read by this table.
        let old = "; mine\r\n[untested]\r\ntexture_distance_buildings = 0.75 ; near\r\n  object_detail_distance=2\r\n\r\n[picture]\r\nhdr_peak_nits = 1000\r\nreflex = boost\r\n";
        let mut file = File::parse(old);
        let entries: Vec<(&str, &str)> = file.entries().map(|e| (e.key, e.value)).collect();
        assert_eq!(
            entries,
            [
                ("tex_lod_scale_buildings", "0.75"),
                ("lod_scale", "2"),
                ("hdr_peak_brightness", "1000"),
                ("reflex", "boost"),
            ]
        );
        assert_eq!(file.strays().count(), 0);
        // Saved, every such line has its current key and nothing else of it changed.
        assert_eq!(
            file.text(),
            "; mine\r\n[untested]\r\ntex_lod_scale_buildings = 0.75 ; near\r\n  lod_scale=2\r\n\r\n[picture]\r\nhdr_peak_brightness = 1000\r\nreflex = boost\r\n"
        );
        // A change from the menu replaces that line: no second one for the key.
        file.set("tex_lod_scale_buildings", "1", Page::Untested);
        file.set("hdr_peak_brightness", "default", Page::Picture);
        let entries: Vec<(&str, &str)> = file.entries().map(|e| (e.key, e.value)).collect();
        assert_eq!(
            entries,
            [
                ("tex_lod_scale_buildings", "1"),
                ("lod_scale", "2"),
                ("hdr_peak_brightness", "default"),
                ("reflex", "boost"),
            ]
        );
    }

    #[test]
    fn a_current_key_and_a_comment_naming_an_old_one_stay_as_written() {
        let text = "[untested]\n; object_detail_distance = 2 was mine\nlod_scale = 1.5\nmanual_mip_bias = -1\n";
        assert_eq!(File::parse(text).text(), text);
    }

    #[test]
    fn every_renamed_key_is_read_as_its_option() {
        for &(old, new) in larp_game::settings::RENAMED_KEYS {
            let file = File::parse(&format!("{old} = default\n"));
            let keys: Vec<&str> = file.entries().map(|e| e.key).collect();
            assert_eq!(keys, [new], "{old}");
            assert!(SETTINGS.iter().any(|s| s.key == new && !s.at_launch()), "{new} is not read from the file");
        }
    }

    #[test]
    fn a_byte_order_mark_does_not_hide_the_first_line() {
        // Notepad's "UTF-8 with BOM" and PowerShell 5's `-Encoding UTF8`
        // start the file with U+FEFF.
        let file = File::parse("\u{FEFF}upscaler = fsr ; comment\n[picture]\nreflex = on\n");
        let entries: Vec<(&str, &str)> = file.entries().map(|e| (e.key, e.value)).collect();
        assert_eq!(entries, [("upscaler", "fsr"), ("reflex", "on")]);
        assert_eq!(file.strays().count(), 0);

        let commented = File::parse("\u{FEFF}; The settings\n[picture]\n");
        assert_eq!(commented.strays().count(), 0);
    }

    #[test]
    fn a_plain_value_ends_at_its_first_semicolon_or_hash_as_before() {
        let file = File::parse("[picture]\na = x;note\nb = x#note\nc = x ; note\nd = ; nothing\ne = D:\\C# games\n");
        let entries: Vec<(&str, &str)> = file.entries().map(|e| (e.key, e.value)).collect();
        assert_eq!(entries, [("a", "x"), ("b", "x"), ("c", "x"), ("d", ""), ("e", "D:\\C")]);
    }

    #[test]
    fn a_quoted_value_keeps_its_semicolons_and_hashes() {
        let file = File::parse(concat!(
            "[untested]\n",
            "a = \"D:\\My #1 games\\cache\" ; mine\n",
            "b = \"E:\\a ; b\"#note\n",
            "c = \"D:\\C# games\"\n",
            "d = \" padded \"\n",
            "e = \"no end ; cut\n",
            "f = \"\"a\" b\" ; q\n",
            "g = \"a\"junk ; j\n",
            "h = a\"b\n",
            "i = \"b\" ; x\"\n",
            "j = \"b\" ; x\"y\n",
            "k = \"D:\\games\" ; \"old\"\n",
        ));
        let entries: Vec<(&str, &str)> = file.entries().map(|e| (e.key, e.value)).collect();
        assert_eq!(
            entries,
            [
                ("a", "D:\\My #1 games\\cache"),
                ("b", "E:\\a ; b"),
                ("c", "D:\\C# games"),
                ("d", " padded "),
                ("e", "\"no end"),
                ("f", "\"a\" b"),
                ("g", "\"a\"junk"),
                ("h", "a\"b"),
                ("i", "b"),
                ("j", "b"),
                ("k", "D:\\games"),
            ]
        );
        let comments: Vec<Option<&str>> = file.lines.iter().skip(1).map(|l| inline_comment(l)).collect();
        assert_eq!(
            comments,
            [
                Some("; mine"),
                Some("#note"),
                None,
                None,
                Some("; cut"),
                Some("; q"),
                Some("; j"),
                None,
                Some("; x\""),
                Some("; x\"y"),
                Some("; \"old\""),
            ]
        );
    }

    #[test]
    fn a_folder_saved_from_the_menu_reads_back_whole() {
        for folder in ["D:\\My #1 games\\cache", "D:\\My ; archive\\cache", "D:\\C# games", "E:\\a;b", "\"foo", "\"a\" b\"", " x\" "] {
            let mut file = File::parse("[untested]\npipeline_cache_dir = D:\\old ; moved\n");
            file.set("pipeline_cache_dir", folder, Page::Untested);
            assert_eq!(file.text(), format!("[untested]\npipeline_cache_dir = \"{folder}\" ; moved\n"));
            let entries: Vec<(&str, &str)> = file.entries().map(|e| (e.key, e.value)).collect();
            assert_eq!(entries, [("pipeline_cache_dir", folder)], "{folder}");
            // Saved again, the comment is still found after the quotes.
            file.set("pipeline_cache_dir", folder, Page::Untested);
            assert_eq!(file.text(), format!("[untested]\npipeline_cache_dir = \"{folder}\" ; moved\n"));
        }
        // A value that needs no quotes is written plain, as before.
        let mut file = File::parse("[untested]\npipeline_cache_dir = \"D:\\x #1\"\n");
        file.set("pipeline_cache_dir", "D:\\larp cache", Page::Untested);
        assert_eq!(file.text(), "[untested]\npipeline_cache_dir = D:\\larp cache\n");
    }

    #[test]
    fn a_value_changed_from_the_menu_keeps_its_lines_comment() {
        let mut file = File::parse("[picture]\nupscaler = fsr ; best on my card\nreflex = on # boost stutters\nsharpening = 0.5\n");
        file.set("upscaler", "dlss", Page::Picture);
        file.set("reflex", "off", Page::Picture);
        file.set("sharpening", "0.2", Page::Picture);
        assert_eq!(
            file.text(),
            "[picture]\nupscaler = dlss ; best on my card\nreflex = off # boost stutters\nsharpening = 0.2\n"
        );
        let entries: Vec<(&str, &str)> = file.entries().map(|e| (e.key, e.value)).collect();
        assert_eq!(entries, [("upscaler", "dlss"), ("reflex", "off"), ("sharpening", "0.2")]);
    }

    /// The reasons mapped to a locale key keep their localised text.
    #[test]
    fn mapped_start_reasons_keep_their_localised_text() {
        let mapped = [
            ("the title makes its window and back buffers at this size once, at start", "setting.start_reason.resolution"),
            ("no hook of the condition of the settings manager's update", "setting.start_reason.no_update_hook"),
            (
                "none of DLSS, FSR and XeSS is there, or no hook of the title's frame reset",
                "setting.start_reason.no_upscaler_or_reset",
            ),
            ("untested, given with others", "setting.start_reason.untested_batch"),
        ];
        for (why, key) in mapped {
            assert!(larp_core::i18n::lookup(key).is_some(), "{key} is missing from every locale catalog");
            let expected = larp_core::i18n::format("menu.effect.start", &[&larp_core::i18n::text(key)]);
            assert_eq!(when_localized(When::Start(why)), expected);
        }
    }

    /// Every start reason in the settings table either maps to a catalogue key that exists, the
    /// overlay using that translated sentence, or is one of VODKA's reasons the catalogs have no
    /// sentence for yet, shown as written. A new `When::Start` row fails here until it is in one
    /// of the two.
    #[test]
    fn every_start_reason_in_the_table_is_localised_or_known_to_be_english() {
        const ENGLISH_ONLY: &[&str] = &[
            "a crash was reported after changing reflections during play",
            "the title queries HDR capability once at startup",
            "the title's code is patched for it once, before it runs",
            "the title's shaders are translated with it once, at start",
        ];
        for setting in SETTINGS {
            let When::Start(why) = setting.when else {
                continue;
            };
            let Some(key) = start_reason_key(why) else {
                assert!(ENGLISH_ONLY.contains(&why), "no locale key for start reason: {why}");
                let expected = larp_core::i18n::format("menu.effect.start", &[&why]);
                assert_eq!(when_localized(When::Start(why)), expected, "{why}");
                continue;
            };
            assert!(
                larp_core::i18n::lookup(key).is_some(),
                "locale key {key} for start reason {why} is missing from the catalogues"
            );
            let expected = larp_core::i18n::format("menu.effect.start", &[&larp_core::i18n::text(key)]);
            assert_eq!(when_localized(When::Start(why)), expected, "{why}");
        }
    }

    /// The two reasons no row of the table carries (an option's `when` gives them: a title
    /// setting applied by a frame reset, an untested one given with others) are said in the
    /// player's language too, not as the code's English.
    #[test]
    fn the_reasons_an_option_adds_have_a_localised_sentence() {
        for why in [super::super::RESET_AT_START, super::super::UNTESTED_IN_BATCH] {
            let key = start_reason_key(why).unwrap_or_else(|| panic!("no locale key for start reason: {why}"));
            assert!(larp_core::i18n::lookup(key).is_some(), "locale key {key} is missing from the catalogues");
            let expected = larp_core::i18n::format("menu.effect.start", &[&larp_core::i18n::text(key)]);
            assert_eq!(when_localized(When::Start(why)), expected, "{why}");
        }
    }
}
