//! The new look's rows for what the layer reads at its start from
//! elsewhere than the settings file: the start options kept in the menu's
//! own file (read by `larp run` before the title starts, the environment
//! and the command line going first), the mouse and camera lines of
//! `controls.ini` (read by `crate::modules::gameinput`), and NVIDIA's
//! shader heap (read at the start, set by `larp nv-profile` as
//! Administrator).

use std::sync::Mutex;

use crate::modules::gameinput::mouse;

use super::State;
use super::menu;

/// Where a row gets and sets its value.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub(super) enum Store {
    /// The menu's own file, by its key.
    Menu,
    /// Live controls, shared with key rebinds and mouse hotkeys.
    Sensitivity,
    InvertY,
    WheelInvert,
    VehicleAutoCenter,
    /// LinkoArts: "Fly with the mouse", live and kept in `controls.ini`.
    FlightMouse,
}

/// A row backed by the menu file or the live controls store.
pub(super) struct Start {
    pub(super) key: &'static str,
    pub(super) store: Store,
    /// Its values as kept and the message key of each one's name (or the
    /// name itself when it has no key); the first is the default.
    pub(super) values: &'static [(&'static str, &'static str)],
    /// The variable or option of the command line that goes first.
    pub(super) first: Option<&'static str>,
}

const OFF_ON: &[(&str, &str)] = &[("0", "menu.choice.off"), ("1", "menu.choice.on")];
const ON_OFF: &[(&str, &str)] = &[("1", "menu.choice.on"), ("0", "menu.choice.off")];

/// Every start option, by its key in `LAYOUT` (`+key`).
pub(super) const STARTS: &[Start] = &[
    Start {
        key: "vehicle_auto_center",
        store: Store::VehicleAutoCenter,
        values: &[("1", "menu.choice.on"), ("auto", "menu.choice.auto"), ("0", "menu.choice.off")],
        first: None,
    },
    Start {
        key: "sensitivity",
        store: Store::Sensitivity,
        values: &[("1", "1"), ("0.25", "0.25"), ("0.5", "0.5"), ("0.75", "0.75"), ("1.25", "1.25"), ("1.5", "1.5"), ("2", "2"), ("3", "3")],
        first: None,
    },
    Start { key: "invert_y", store: Store::InvertY, values: OFF_ON, first: None },
    Start { key: "wheel_invert", store: Store::WheelInvert, values: OFF_ON, first: None },
    // LinkoArts: the mouse pitches and rolls an aircraft from the pilot's seat (Classic PC keys).
    Start { key: "flight_mouse", store: Store::FlightMouse, values: ON_OFF, first: Some("LARP_FLIGHT_MOUSE") },
    Start {
        key: "controls",
        store: Store::Menu,
        values: &[("auto", "menu.choice.auto"), ("mnk", "look.controls.mnk"), ("pad", "look.controls.pad")],
        first: Some("LARP_CONTROLS"),
    },
    Start {
        key: "prompts",
        store: Store::Menu,
        values: &[
            ("auto", "menu.choice.auto"),
            ("xbox", "Xbox"),
            ("playstation", "PlayStation"),
            ("keys", "look.prompts.keys"),
            ("live", "look.prompts.live"),
        ],
        first: Some("LARP_PROMPTS"),
    },
    Start {
        key: "ds_triggers",
        store: Store::Menu,
        values: &[("auto", "menu.choice.auto"), ("1", "menu.choice.on"), ("0", "menu.choice.off")],
        first: Some("LARP_DS_TRIGGERS"),
    },
    Start {
        key: "ds_trigger_strength",
        store: Store::Menu,
        values: &[
            ("strong", "look.intensity.strong"),
            ("medium", "look.intensity.medium"),
            ("weak", "look.intensity.weak"),
            ("off", "menu.choice.off"),
        ],
        first: Some("LARP_DS_TRIGGER_STRENGTH"),
    },
    Start {
        key: "ds_lightbar",
        store: Store::Menu,
        values: &[
            ("dynamic", "look.lightbar.dynamic"),
            ("off", "menu.choice.off"),
            ("blue", "look.lightbar.blue"),
            ("red", "look.lightbar.red"),
            ("amber", "look.lightbar.amber"),
            ("magenta", "look.lightbar.magenta"),
            ("white", "look.lightbar.white"),
        ],
        first: Some("LARP_DS_LIGHTBAR"),
    },
    Start {
        key: "ds_haptics",
        store: Store::Menu,
        values: &[("auto", "menu.choice.auto"), ("1", "menu.choice.on"), ("0", "menu.choice.off")],
        first: Some("LARP_DS_HAPTICS"),
    },
    Start {
        key: "haptics_gain",
        store: Store::Menu,
        values: &[
            ("8", "+8 dB"),
            ("0", "0 dB"),
            ("4", "+4 dB"),
            ("6", "+6 dB"),
            ("10", "+10 dB"),
            ("12", "+12 dB"),
            ("14", "+14 dB"),
        ],
        first: Some("LARP_HAPTICS_GAIN_DB"),
    },
    Start {
        key: "perf_overlay",
        store: Store::Menu,
        values: &[("0", "menu.choice.off"), ("mini", "look.perf.small"), ("1", "look.perf.medium")],
        first: Some("LARP_PERF_OVERLAY"),
    },
    Start {
        key: "panel_shown",
        store: Store::Menu,
        values: &[("0", "menu.choice.off"), ("mini", "look.perf.small"), ("1", "look.perf.medium")],
        first: None,
    },
    Start {
        key: "panel_corner",
        store: Store::Menu,
        values: &[
            ("top-left", "look.corner.top_left"),
            ("top-right", "look.corner.top_right"),
            ("bottom-left", "look.corner.bottom_left"),
            ("bottom-right", "look.corner.bottom_right"),
            ("below-status-bars", "look.corner.below_status_bars"),
        ],
        first: Some("LARP_PANEL_CORNER"),
    },
    // LinkoArts: the painted small panel's own (`larp_gpu::overlay::panels`): how solid the
    // shade behind it is, the shade's colour, and whether the frame time and the 1 % low show
    // after the rate. (The panels' size is the table's `panel_scale`.)
    Start {
        key: "panel_opacity",
        store: Store::Menu,
        values: &[("50", "50%"), ("0", "0%"), ("25", "25%"), ("75", "75%"), ("100", "100%")],
        first: Some("LARP_PANEL_OPACITY"),
    },
    Start {
        key: "panel_color",
        store: Store::Menu,
        values: &[
            ("black", "look.color.black"),
            ("plum", "look.color.plum"),
            ("graphite", "look.color.graphite"),
            ("navy", "look.color.navy"),
            ("petrol", "look.color.petrol"),
            ("forest", "look.color.forest"),
            ("wine", "look.color.wine"),
            ("violet", "look.color.violet"),
            ("brown", "look.color.brown"),
            ("midnight", "look.color.midnight"),
        ],
        first: Some("LARP_PANEL_COLOR"),
    },
    Start { key: "panel_small_detail", store: Store::Menu, values: ON_OFF, first: Some("LARP_PANEL_SMALL_DETAIL") },
    // LinkoArts: every picture waits for the screen's refresh (`LARP_NO_TEARING=1`): no tearing on a
    // screen without G-SYNC or FreeSync, most seen with frame generation's several pictures a frame.
    Start { key: "vsync", store: Store::Menu, values: OFF_ON, first: Some("LARP_NO_TEARING") },
    // LinkoArts (0.48.21): VODKA's deferred lists; Авто = on while frame generation is off.
    Start {
        key: "defer_lists",
        store: Store::Menu,
        values: &[("auto", "menu.choice.auto"), ("1", "menu.choice.on"), ("0", "menu.choice.off")],
        first: Some("LARP_DEFER_LISTS"),
    },
    Start {
        key: "stream_budget",
        store: Store::Menu,
        values: &[("", "menu.value.default"), ("2000", "2000 MB"), ("3000", "3000 MB"), ("4000", "4000 MB"), ("5000", "5000 MB"), ("6000", "6000 MB")],
        first: Some("--stream-budget"),
    },
    Start {
        key: "card_budget",
        store: Store::Menu,
        values: &[("", "menu.value.default"), ("4096", "4096 MB"), ("6144", "6144 MB"), ("8192", "8192 MB"), ("10240", "10240 MB"), ("12288", "12288 MB")],
        first: Some("--card-budget"),
    },
    Start {
        key: "graphics_preset",
        store: Store::Menu,
        values: &[
            ("performance", "menu.choice.performance"),
            ("restore", "look.preset.performance.restore"),
        ],
        first: None,
    },
];

pub(super) fn start(key: &str) -> Option<usize> {
    STARTS.iter().position(|s| s.key == key)
}

/// A value's name as shown.
pub(super) fn name(text: &'static str) -> &'static str {
    larp_core::i18n::lookup(text).unwrap_or(text)
}

/// The restart hint for a vehicle edit depends on whether its hook was installed.
pub(super) fn live_now(o: &Start) -> bool {
    match o.store {
        Store::VehicleAutoCenter => crate::vehicle::auto_center_hook_active(),
        Store::Sensitivity | Store::InvertY | Store::WheelInvert | Store::FlightMouse => true,
        Store::Menu => matches!(
            o.key,
            "graphics_preset" | "ds_trigger_strength" | "ds_lightbar" | "haptics_gain"
        ) || o.key.starts_with("panel_")
            || (o.key == "ds_haptics" && crate::modules::gameinput::dualsense_haptics_live()),
    }
}

pub(super) struct Selection {
    /// Where to open the chooser, even when the live value falls between presets.
    pub(super) index: usize,
    pub(super) custom: Option<f32>,
}

impl Selection {
    pub(super) fn selected(&self, index: usize) -> bool {
        self.custom.is_none() && self.index == index
    }
}

/// Read the active value once for both the label and the chooser.
pub(super) fn selection(s: &State, i: usize) -> Selection {
    let o = &STARTS[i];
    if fixed(i)
        && let Some(raw) = o.first.and_then(first_raw)
        && let Some(index) = match_first_value(o, &raw)
    {
        return Selection { index, custom: None };
    }
    let index = match o.store {
        Store::Sensitivity => {
            let sens = mouse::look_sensitivity();
            let (index, distance) = o.values.iter().enumerate()
                .map(|(i, (value, _))| (i, (value.parse::<f32>().expect("numeric sensitivity choice") - sens).abs()))
                .min_by(|a, b| a.1.total_cmp(&b.1))
                .expect("sensitivity presets");
            return Selection { index, custom: (distance != 0.0).then_some(sens) };
        }
        Store::InvertY => usize::from(mouse::look_invert_y()),
        Store::WheelInvert => usize::from(mouse::wheel_invert()),
        // (What is in force now: the start's variable is only the default.)
        Store::FlightMouse => {
            let now = if mouse::flight_mouse() { "1" } else { "0" };
            o.values.iter().position(|(v, _)| *v == now).unwrap_or(0)
        }
        Store::VehicleAutoCenter => {
            let value = mouse::vehicle_auto_center_mode().ini_value();
            o.values.iter().position(|&(v, _)| v == value).unwrap_or(0)
        }
        Store::Menu if o.key == "graphics_preset" => usize::from(performance_backup_available(s)),
        Store::Menu if o.key == "panel_shown" => larp_gpu::overlay::perf::size() as usize,
        Store::Menu => menu::value(s, o.key)
            .and_then(|k| o.values.iter().position(|(v, _)| *v == k))
            .unwrap_or_else(|| default_of(o)),
    };
    Selection { index, custom: None }
}

/// The preset index used by menu navigation and settings import/export.
pub(super) fn current(s: &State, i: usize) -> usize {
    selection(s, i).index
}

/// The raw value supplied by the command line or environment for `first`, if any.
fn first_raw(first: &str) -> Option<String> {
    if first.starts_with("--") {
        cli_arg_value(std::env::args(), first)
    } else {
        std::env::var(first).ok().filter(|v| !v.trim().is_empty())
    }
}

/// Extracts the value of `--flag=VALUE` or `--flag VALUE` from an argument list.
fn cli_arg_value<I: IntoIterator<Item = String>>(args: I, flag: &str) -> Option<String> {
    let prefix = format!("{flag}=");
    let mut it = args.into_iter();
    while let Some(arg) = it.next() {
        if let Some(rest) = arg.strip_prefix(&prefix) {
            return Some(rest.to_owned());
        }
        if arg == flag {
            return it.next();
        }
    }
    None
}

/// Maps a raw environment-variable or command-line value for `o` onto its index
/// in `o.values`, handling the aliases accepted by the option's runtime reader.
fn match_first_value(o: &Start, raw: &str) -> Option<usize> {
    let trimmed = raw.trim();
    if trimmed.is_empty() {
        return None;
    }
    let lower = trimmed.to_ascii_lowercase();
    let find = |needle: &str| o.values.iter().position(|(v, _)| v.eq_ignore_ascii_case(needle));

    if let Some(idx) = find(&lower) {
        return Some(idx);
    }

    match o.key {
        "perf_overlay" => match lower.as_str() {
            "medium" | "on" | "true" | "yes" => find("1"),
            "small" => find("mini"),
            "off" | "false" | "no" => find("0"),
            _ => None,
        },
        "controls" => match lower.as_str() {
            "kbm" | "mouse" | "keyboard" => find("mnk"),
            "gamepad" | "controller" => find("pad"),
            _ => None,
        },
        "prompts" => match lower.as_str() {
            "ps" | "ps5" | "dualsense" => find("playstation"),
            "mnk" | "kbm" | "keyboard" => find("keys"),
            _ => None,
        },
        "panel_opacity" => find(lower.trim_end_matches('%').trim()),
        "panel_corner" => find(&lower.replace('_', "-")),
        "sensitivity" => {
            let parsed = lower.parse::<f32>().ok()?;
            o.values
                .iter()
                .position(|(v, _)| v.parse::<f32>().ok().is_some_and(|cand| (cand - parsed).abs() < 1e-4))
        }
        _ => match lower.as_str() {
            "true" | "on" | "yes" => find("1"),
            "false" | "off" | "no" => find("0"),
            _ => None,
        },
    }
}

/// The value an option has when the file has none: the first.
fn default_of(_: &Start) -> usize {
    0
}

/// Whether what goes first (the environment, the command line) fixes the option.
pub(super) fn fixed(i: usize) -> bool {
    // LinkoArts: the car camera's alignment is never fixed. Its variable is only the start's
    // default (`controls.ini`'s value goes over it, see `gameinput::mouse`), and F8 changes it
    // while playing anyway; a launcher's or Играть.cmd's LARP_VEHICLE_AUTO_CENTER=0 had locked
    // the row ("Set by LARP_VEHICLE_AUTO_CENTER").
    if matches!(STARTS[i].key, "vehicle_auto_center" | "flight_mouse") {
        return false;
    }
    match STARTS[i].first {
        Some(first) if first.starts_with("--") => std::env::args().any(|a| a == first || a.starts_with(&format!("{first}="))),
        Some(var) => env_chooses(std::env::var_os(var).as_deref()) && !SET_BY_MENU.lock().unwrap_or_else(|e| e.into_inner()).contains(&var),
        None => false,
    }
}

/// Whether a start option's variable, of the value `value`, chooses for it:
/// set and not blank. Every reader of these variables takes a blank value
/// (cmd keeps the space of `set LARP_CONTROLS= && ...`) as unset, so it
/// neither fixes the option here nor keeps `larp run` from taking the
/// menu's choice. A value that is not text (`to_str` fails: invalid UTF-8,
/// or on Windows unpaired surrogates) chooses nothing either, as the
/// `env::var` readers take it as unset -- lossily decoding it would fix the
/// row from junk (e.g. `LARP_FG_BACKEND=\xFF`) the runtime never reads.
pub fn env_chooses(value: Option<&std::ffi::OsStr>) -> bool {
    value.and_then(|v| v.to_str()).is_some_and(|v| !v.trim().is_empty())
}

/// The variables `larp run` set from the menu's file (not fixed by the user).
static SET_BY_MENU: Mutex<Vec<&'static str>> = Mutex::new(Vec::new());

/// Notes that `var` was set from the menu's file at the start.
pub fn set_by_menu(var: &'static str) {
    SET_BY_MENU.lock().unwrap_or_else(|e| e.into_inner()).push(var);
}

/// A start option set to its value `to` and kept.
pub(super) fn set(s: &mut State, i: usize, to: usize) {
    let o = &STARTS[i];
    let value = o.values[to].0;
    if o.key == "panel_shown" {
        // At once and not kept: the panel at the start is `perf_overlay`'s.
        larp_gpu::overlay::perf::set_size(larp_gpu::overlay::perf::Size::of(to as u32));
        println!("settings       menu: panel_shown -> {}", name(o.values[to].1));
        return;
    }
    let saved = match o.store {
        Store::Sensitivity => Some(mouse::set_sensitivity(value.parse().expect("numeric sensitivity choice"))),
        Store::InvertY => Some(mouse::set_invert_y(value == "1")),
        Store::WheelInvert => Some(mouse::set_wheel_invert(value == "1")),
        Store::FlightMouse => Some(mouse::set_flight_mouse(value == "1")),
        Store::VehicleAutoCenter => Some(mouse::set_vehicle_auto_center_mode(
            mouse::AutoCenterMode::parse(value).expect("vehicle auto-center choice"),
        )),
        Store::Menu => None,
    };
    if let Some(result) = saved {
        match result {
            Ok(_) => println!(
                "settings       menu: {} -> {}{}", o.key, name(o.values[to].1),
                if live_now(o) { "" } else { " at the next start" }
            ),
            Err(e) => {
                let note = format!("Could not save controls.ini ({e}).");
                println!("settings       menu: {note}");
                s.menu.note = Some(note);
            }
        }
        return;
    }
    menu::set_value(s, o.key, (to != default_of(o) && !value.is_empty()).then_some(value));
    if o.key.starts_with("panel_") {
        // At once: the panels read it at their next painting.
        larp_gpu::overlay::panels::set(o.key, value);
        println!("settings       menu: {} -> {}", o.key, name(o.values[to].1));
        return;
    }
    if o.key == "ds_trigger_strength" {
        crate::modules::gameinput::set_dualsense_trigger_intensity(value);
        println!("settings       menu: ds_trigger_strength -> {}", name(o.values[to].1));
        return;
    }
    if o.key == "ds_lightbar" {
        crate::modules::gameinput::set_dualsense_lightbar((value != "dynamic").then_some(value));
        println!("settings       menu: ds_lightbar -> {}", name(o.values[to].1));
        return;
    }
    if o.key == "ds_haptics" {
        let now = crate::modules::gameinput::set_dualsense_haptics(value);
        println!(
            "settings       menu: ds_haptics -> {}{}",
            name(o.values[to].1),
            if now { "" } else { " at the next start" }
        );
        return;
    }
    if o.key == "haptics_gain" {
        if let Ok(db) = value.parse::<f32>() {
            crate::modules::gameinput::set_dualsense_haptics_gain_db(db);
        }
        println!("settings       menu: haptics_gain -> {}", name(o.values[to].1));
        return;
    }
    println!("settings       menu: {} at the next start -> {}", o.key, name(o.values[to].1));
}

/// Alt+Enter switched the window (`larp_gpu::on_alt_enter`): the display mode is kept in the
/// settings file, as the menu's `display_mode` row keeps it, so the row shows what is on the
/// screen and the next start opens in it. The window is not told again: it has switched.
/// Nothing is kept while the environment fixes the option, as it goes first at the next start
/// anyway.
pub(super) fn alt_enter_switched(s: &mut State, mode: larp_gpu::DisplayMode) {
    let Some(o) = s.opts.iter().position(|o| o.def.target == larp_game::settings::Target::DisplayMode) else {
        return;
    };
    let opt = &s.opts[o];
    if opt.env.is_some() {
        return;
    }
    let def = opt.def;
    let wanted = match mode {
        larp_gpu::DisplayMode::Windowed => "windowed",
        larp_gpu::DisplayMode::Borderless => "borderless",
        larp_gpu::DisplayMode::Fullscreen => "fullscreen",
    };
    let now = opt.running.map(|i| def.choices[i].text).or(def.target.layer_default());
    if now == Some(wanted) {
        return;
    }
    let Some(to) = def.choices.iter().position(|c| c.text == wanted) else {
        return;
    };
    let saved = match super::save_choice(&s.path, &mut s.file, def, wanted) {
        Ok(()) => "kept for the next start".to_owned(),
        Err(e) => {
            s.file.set(def.key, wanted, def.page);
            format!("not written to {} ({e})", s.path.display())
        }
    };
    s.opts[o].wanted = Some(to);
    s.opts[o].running = Some(to);
    println!("settings       Alt+Enter: display_mode -> {wanted} ({saved})");
}

const PERFORMANCE_SETTINGS: &[(&str, &str)] = &[
    ("upscaler_mode", "ultra performance"),
    ("texture_detail", "2 levels down"),
];
const PERFORMANCE_BACKUP_MARKER: &str = "performance_preset_backup";

fn performance_backup_key(key: &str) -> String {
    format!("{PERFORMANCE_BACKUP_MARKER}_{key}")
}

pub(super) fn performance_backup_available(s: &State) -> bool {
    menu::value(s, PERFORMANCE_BACKUP_MARKER).as_deref() == Some("1")
}

/// Apply only the two graphics options with a documented, direct performance
/// trade-off. Save their previous values in menu_style.ini for later restore.
pub(super) fn apply_performance_preset(s: &mut State) {
    let had_backup = performance_backup_available(s);
    let targets: Vec<(usize, &str, super::Pick)> = PERFORMANCE_SETTINGS
        .iter()
        .filter_map(|&(key, value)| {
            let index = s.opts.iter().position(|o| o.def.key == key)?;
            let opt = &s.opts[index];
            if opt.env.is_some() {
                return None;
            }
            Some((index, key, super::parse(opt.def, value)?))
        })
        .collect();

    if targets.is_empty() {
        s.menu.note = Some(larp_core::i18n::text("look.preset.performance.fixed").to_owned());
        return;
    }

    if !had_backup {
        for &(index, key, _) in &targets {
            let opt = &s.opts[index];
            let previous = opt.wanted.map_or_else(
                || "default".to_owned(),
                |i| opt.def.choices[i].text.to_owned(),
            );
            menu::set_value(s, &performance_backup_key(key), Some(&previous));
        }
        menu::set_value(s, PERFORMANCE_BACKUP_MARKER, Some("1"));
    }

    for (index, _, value) in targets {
        menu::change_batch(s, index, value);
    }
    s.menu.note = Some(larp_core::i18n::text("look.preset.performance.applied").to_owned());
}

/// Restore the exact values captured before the first preset application.
pub(super) fn restore_performance_preset(s: &mut State) {
    if !performance_backup_available(s) {
        s.menu.note = Some(larp_core::i18n::text("look.preset.performance.no_backup").to_owned());
        return;
    }

    let previous: Vec<(usize, super::Pick)> = PERFORMANCE_SETTINGS
        .iter()
        .filter_map(|&(key, _)| {
            let value = menu::value(s, &performance_backup_key(key))?;
            let index = s.opts.iter().position(|o| o.def.key == key)?;
            Some((index, super::parse(s.opts[index].def, &value)?))
        })
        .collect();

    for (index, value) in previous {
        menu::change_batch(s, index, value);
    }
    for &(key, _) in PERFORMANCE_SETTINGS {
        menu::set_value(s, &performance_backup_key(key), None);
    }
    menu::set_value(s, PERFORMANCE_BACKUP_MARKER, None);
    s.menu.note = Some(larp_core::i18n::text("look.preset.performance.restored").to_owned());
}

pub(super) fn toggle_performance_preset(s: &mut State) {
    if performance_backup_available(s) {
        restore_performance_preset(s);
    } else {
        apply_performance_preset(s);
    }
}

// ---------------------------------------------------------------- restart

/// Starts larp again with the same command line and ends this run. The
/// variables `larp run` set from the menu's file are left out, so the new
/// run reads that file again. False if the new run could not be started.
pub(super) fn restart() -> bool {
    // LinkoArts: started by LinkoArts Launcher (VICTORY_MENU_RESTART_FILE, read as LARP_), the
    // launcher starts the game again itself, with the settings it gives every start: the word
    // `play` goes to its file and this run ends.
    if let Some(file) = std::env::var_os("LARP_MENU_RESTART_FILE").filter(|f| !f.is_empty()) {
        match std::fs::write(&file, "play") {
            Ok(()) => {
                println!("settings       menu: restarting through the launcher");
                std::process::exit(0);
            }
            Err(e) => println!("settings       menu: the launcher's restart file not written ({e})"),
        }
    }
    let Ok(exe) = std::env::current_exe() else { return false };
    let mut cmd = std::process::Command::new(exe);
    cmd.args(std::env::args_os().skip(1));
    for var in SET_BY_MENU.lock().unwrap_or_else(|e| e.into_inner()).iter() {
        cmd.env_remove(var);
    }
    match cmd.spawn() {
        Ok(_) => {
            println!("settings       menu: restarting");
            crate::playtime::checkpoint();
            crate::modules::gameinput::shutdown();
            std::process::exit(0);
        }
        Err(e) => {
            println!("settings       menu: restart not started ({e})");
            false
        }
    }
}

// ------------------------------------------------------------ shader heap

/// NVIDIA's shader heap for larp.exe as read at the start: none if it
/// could not be read (no NVIDIA driver), else the profile's size in MiB
/// (none: the driver's default, 512).
static HEAP: Mutex<Option<Option<u32>>> = Mutex::new(None);

/// The shader heap as `larp run` read it at the start; said in the log, as
/// device-removed reports need it (the driver's 512 MiB default is a known
/// cause of 0x887A0005, #2925).
pub fn shader_heap_is(read: Option<Option<u32>>) {
    if let Some(line) = heap_line(read) {
        println!("nvidia         {line}");
    }
    *HEAP.lock().unwrap_or_else(|e| e.into_inner()) = read;
}

/// The log's line for the heap read at the start (`None`: no NVIDIA driver,
/// nothing to say).
fn heap_line(read: Option<Option<u32>>) -> Option<String> {
    Some(match read? {
        None => "shader heap: 512 MiB, the driver's default".to_owned(),
        Some(mb) => format!("shader heap: {mb} MiB, from the driver profile"),
    })
}

pub(super) fn heap() -> Option<Option<u32>> {
    *HEAP.lock().unwrap_or_else(|e| e.into_inner())
}

/// The sizes `larp nv-profile` sets.
pub(super) const HEAPS: [u32; 2] = [1024, 2048];

/// The heap's size asked of `larp nv-profile` in this run, if any.
static ASKED: Mutex<Option<u32>> = Mutex::new(None);

pub(super) fn asked() -> Option<u32> {
    *ASKED.lock().unwrap_or_else(|e| e.into_inner())
}

#[link(name = "shell32")]
unsafe extern "system" {
    fn ShellExecuteW(
        hwnd: *mut std::ffi::c_void,
        verb: *const u16,
        file: *const u16,
        params: *const u16,
        dir: *const u16,
        show: i32,
    ) -> isize;
}

/// This program (larp.exe; LinkoArts-VI.exe in LinkoArts' build) as found at the start, before
/// `LARP_HOST_NAME` gives the process the title's name: `current_exe` names the title after.
static OWN_EXE: Mutex<Option<std::path::PathBuf>> = Mutex::new(None);

/// Keeps this program's own path for [`set_heap`] and [`raise_heap`]; `apps/larp` says it at the
/// start, where it reads the heap.
pub fn own_exe_is(path: Option<std::path::PathBuf>) {
    *OWN_EXE.lock().unwrap_or_else(|e| e.into_inner()) = path;
}

fn own_exe() -> Option<std::path::PathBuf> {
    OWN_EXE.lock().unwrap_or_else(|e| e.into_inner()).clone().or_else(|| std::env::current_exe().ok())
}

/// `nv-profile --mb <mb>` for this program and the title's executable (`larp run <title exe>
/// ...`: by its name).
fn heap_params(mb: u32) -> String {
    let mut params = format!("nv-profile --mb {mb}");
    if let Some(title) = std::env::args().nth(2).as_deref().and_then(|a| std::path::Path::new(a).file_name().map(|n| n.to_string_lossy().into_owned()))
        && title.to_ascii_lowercase().ends_with(".exe")
    {
        params.push_str(&format!(" --exe \"{title}\""));
    }
    params
}

/// Runs `larp nv-profile --mb <mb>` as Administrator (Windows asks first)
/// for larp.exe and the title's executable. True if it was started.
pub(super) fn set_heap(mb: u32) -> bool {
    let Some(exe) = own_exe() else { return false };
    let params = heap_params(mb);
    let wide = |t: &str| t.encode_utf16().chain([0]).collect::<Vec<u16>>();
    let (verb, file, params) = (wide("runas"), wide(&exe.to_string_lossy()), wide(&params));
    // SAFETY: zero-ended strings that live through the call; no window.
    let r = unsafe { ShellExecuteW(std::ptr::null_mut(), verb.as_ptr(), file.as_ptr(), params.as_ptr(), std::ptr::null(), 0) };
    let started = r > 32;
    if started {
        *ASKED.lock().unwrap_or_else(|e| e.into_inner()) = Some(mb);
    }
    println!("settings       menu: shader heap {mb} MiB {}", if started { "asked as Administrator" } else { "not asked (refused)" });
    started
}

/// How [`raise_heap`] went.
#[derive(Debug, Clone, PartialEq, Eq)]
pub(super) enum Raised {
    /// `nv-profile` set it: from the next start.
    Done,
    /// No administrator rights given (Windows' prompt answered No).
    Cancelled,
    /// Why not: Windows' error, or `nv-profile`'s exit code.
    Failed(String),
}

/// `SHELLEXECUTEINFOW` (shellapi.h).
#[repr(C)]
struct ShellExecuteInfo {
    size: u32,
    mask: u32,
    hwnd: *mut std::ffi::c_void,
    verb: *const u16,
    file: *const u16,
    params: *const u16,
    dir: *const u16,
    show: i32,
    inst_app: *mut std::ffi::c_void,
    id_list: *mut std::ffi::c_void,
    class: *const u16,
    hkey_class: *mut std::ffi::c_void,
    hot_key: u32,
    icon_or_monitor: *mut std::ffi::c_void,
    process: *mut std::ffi::c_void,
}

/// `SEE_MASK_NOCLOSEPROCESS`: the started process's handle is handed back.
const SEE_MASK_NOCLOSEPROCESS: u32 = 0x40;
/// `SEE_MASK_FLAG_NO_UI`: Windows shows no error box of its own.
const SEE_MASK_FLAG_NO_UI: u32 = 0x400;
/// `ERROR_CANCELLED`: the administrator prompt answered No.
const ERROR_CANCELLED: i32 = 1223;

#[link(name = "shell32")]
unsafe extern "system" {
    fn ShellExecuteExW(info: *mut ShellExecuteInfo) -> i32;
}

/// LinkoArts: [`set_heap`] waited for: `nv-profile --mb <mb>` as Administrator, and how it went.
/// Blocks until Windows' prompt is answered and `nv-profile` ends (a second or two after); run it
/// off the game's threads.
pub(super) fn raise_heap(mb: u32) -> Raised {
    let raised = run_elevated(&heap_params(mb), "nv-profile");
    if raised == Raised::Done {
        *ASKED.lock().unwrap_or_else(|e| e.into_inner()) = Some(mb);
    }
    println!("settings       {}", raised_line(mb, &raised));
    raised
}

/// LinkoArts: Windows' GPU timeout raised to `seconds` (`tdr --delay <seconds>` as Administrator,
/// from the next start of Windows), waited for as [`raise_heap`] is.
pub(super) fn raise_tdr(seconds: u32) -> Raised {
    let raised = run_elevated(&format!("tdr --delay {seconds}"), "tdr");
    println!(
        "settings       tdr: {}",
        match &raised {
            Raised::Done => format!("ok {seconds} s (after a restart of Windows)"),
            Raised::Cancelled => "cancelled (UAC)".to_owned(),
            Raised::Failed(why) => format!("failed ({why})"),
        }
    );
    raised
}

/// This program run with `params` as Administrator (Windows asks the player), waited for; `what`
/// names it in a failure.
fn run_elevated(params: &str, what: &str) -> Raised {
    let Some(exe) = own_exe() else { return Raised::Failed("no path of this program".into()) };
    let wide = |t: &str| t.encode_utf16().chain([0]).collect::<Vec<u16>>();
    let (verb, file, params) = (wide("runas"), wide(&exe.to_string_lossy()), wide(params));
    let mut info = ShellExecuteInfo {
        size: std::mem::size_of::<ShellExecuteInfo>() as u32,
        mask: SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI,
        hwnd: std::ptr::null_mut(),
        verb: verb.as_ptr(),
        file: file.as_ptr(),
        params: params.as_ptr(),
        dir: std::ptr::null(),
        show: 0,
        inst_app: std::ptr::null_mut(),
        id_list: std::ptr::null_mut(),
        class: std::ptr::null(),
        hkey_class: std::ptr::null_mut(),
        hot_key: 0,
        icon_or_monitor: std::ptr::null_mut(),
        process: std::ptr::null_mut(),
    };
    // SAFETY: `info` is a whole SHELLEXECUTEINFOW with its size; its strings are zero-ended and
    // live through the call.
    let ok = unsafe { ShellExecuteExW(&mut info) } != 0;
    if !ok {
        let error = std::io::Error::last_os_error();
        if error.raw_os_error() == Some(ERROR_CANCELLED) { Raised::Cancelled } else { Raised::Failed(error.to_string()) }
    } else if info.process.is_null() {
        Raised::Failed("Windows gave no process to wait for".into())
    } else {
        use windows_sys::Win32::Foundation::CloseHandle;
        use windows_sys::Win32::System::Threading::{GetExitCodeProcess, INFINITE, WaitForSingleObject};
        let mut code = 0u32;
        // SAFETY: the process handle ShellExecuteExW handed back (SEE_MASK_NOCLOSEPROCESS), waited
        // for, read and closed once here.
        let read = unsafe {
            WaitForSingleObject(info.process, INFINITE);
            let read = GetExitCodeProcess(info.process, &mut code) != 0;
            CloseHandle(info.process);
            read
        };
        raised_by_exit(read.then_some(code), what)
    }
}

/// The log's line for how `nv-profile` went: "nv-profile: ok 2048", "nv-profile: cancelled (UAC)",
/// "nv-profile: failed (<why>)".
pub(super) fn raised_line(mb: u32, raised: &Raised) -> String {
    match raised {
        Raised::Done => format!("nv-profile: ok {mb}"),
        Raised::Cancelled => "nv-profile: cancelled (UAC)".to_owned(),
        Raised::Failed(why) => format!("nv-profile: failed ({why})"),
    }
}

/// What `nv-profile`'s exit code says (`None`: not read).
fn raised_by_exit(code: Option<u32>, what: &str) -> Raised {
    match code {
        Some(0) => Raised::Done,
        Some(code) => Raised::Failed(format!("{what} ended with {code}")),
        None => Raised::Failed(format!("{what}'s end not read")),
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    #[test]
    fn how_nv_profile_went_is_said_in_the_log() {
        assert_eq!(raised_line(2048, &Raised::Done), "nv-profile: ok 2048");
        assert_eq!(raised_line(1024, &Raised::Cancelled), "nv-profile: cancelled (UAC)");
        assert_eq!(raised_line(2048, &raised_by_exit(Some(5), "nv-profile")), "nv-profile: failed (nv-profile ended with 5)");
    }

    /// An empty or blank variable chooses nothing, as its readers take it:
    /// the menu's choice is used at the start and the row is not shown as
    /// fixed by the environment.
    #[test]
    fn a_blank_variable_leaves_the_choice_to_the_menu() {
        use std::ffi::OsStr;
        for value in [None, Some(""), Some(" "), Some("\t"), Some(" \r")] {
            assert!(!env_chooses(value.map(OsStr::new)), "{value:?}");
        }
        for value in ["pad", " mnk ", "0"] {
            assert!(env_chooses(Some(OsStr::new(value))), "{value:?}");
        }
    }

    /// Non-text garbage chooses nothing, as the `env::var` readers take it
    /// as unset (and `switch::on` reads it as off): lossily decoding
    /// `b"\xFF"` would otherwise fix the row from junk no reader sees.
    #[cfg(unix)]
    #[test]
    fn a_variable_that_is_not_utf8_leaves_the_choice_to_the_menu() {
        use std::os::unix::ffi::OsStrExt;
        for bytes in [&b"\xFF"[..], b"0\xFF", b"pad\xFF", b" \xFF"] {
            let value = OsStr::from_bytes(bytes);
            assert!(value.to_str().is_none(), "{bytes:?} is not text");
            assert!(!env_chooses(Some(value)), "{bytes:?}");
        }
    }

    #[cfg(windows)]
    #[test]
    fn a_variable_that_is_not_utf16_text_leaves_the_choice_to_the_menu() {
        use std::os::windows::ffi::OsStringExt;
        // `0` with a lone surrogate in it, a lone surrogate alone, and
        // `pad` with a lone surrogate.
        for wide in [&[0x30, 0xD800][..], &[0xD800][..], &[0x70, 0x61, 0x64, 0xD800][..]] {
            let value = std::ffi::OsString::from_wide(wide);
            assert!(value.to_str().is_none(), "{wide:?} is not text");
            assert!(!env_chooses(Some(&value)), "{wide:?}");
        }
    }

    /// The heap's size reaches the log at the start (#2925), and nothing is
    /// said without an NVIDIA driver.
    #[test]
    fn heap_line_says_the_size_and_nothing_without_an_nvidia_driver() {
        assert_eq!(heap_line(None), None);
        assert_eq!(
            heap_line(Some(None)).as_deref(),
            Some("shader heap: 512 MiB, the driver's default")
        );
        assert_eq!(heap_line(Some(Some(2048))).as_deref(), Some("shader heap: 2048 MiB, from the driver profile"));
    }

    #[test]
    fn performance_preset_only_uses_known_picture_settings() {
        for &(key, value) in PERFORMANCE_SETTINGS {
            let setting = larp_game::settings::SETTINGS
                .iter()
                .find(|setting| setting.key == key)
                .unwrap();
            assert_eq!(
                setting.page,
                larp_game::settings::Page::Picture,
                "{key} must remain a tested picture setting"
            );
            assert!(super::super::parse(setting, value).is_some(), "{key} must offer {value}");
        }
    }

    /// Alt+Enter keeps the mode it switched to in the settings file, as the menu's
    /// `display_mode` row does (the row is the table's here, not a start option of the menu's
    /// own file): windowed written, then borderless, then fullscreen, and a switch to what is
    /// already kept writes nothing.
    #[test]
    fn alt_enter_keeps_the_display_mode_for_the_next_start() {
        let def = larp_game::settings::SETTINGS
            .iter()
            .find(|d| d.target == larp_game::settings::Target::DisplayMode)
            .expect("display_mode");
        let dir = std::env::temp_dir().join(format!("larp-extra-alt-enter-{}", std::process::id()));
        std::fs::create_dir_all(&dir).expect("a scratch folder");
        let path = dir.join("settings.ini");
        std::fs::write(&path, "[picture]\ngamma = default\n").expect("written");
        let text = std::fs::read_to_string(&path).expect("read");
        let mut s = State {
            path: path.clone(),
            file: super::super::file::File::parse(&text),
            opts: vec![super::super::Opt { def, wanted: None, running: None, queued: None, title: None, env: None }],
            menu: super::super::menu::Menu::default(),
            manager: None,
            live: false,
            applied: false,
        };
        use larp_gpu::DisplayMode::{Borderless, Fullscreen, Windowed};
        let pick = |text: &str| def.choices.iter().position(|c| c.text == text);
        let file = || std::fs::read_to_string(&path).unwrap_or_default();
        // Left at its default the window is borderless: a switch to it keeps nothing.
        alt_enter_switched(&mut s, Borderless);
        let (after_same, file_same) = (s.opts[0].wanted, file());
        alt_enter_switched(&mut s, Windowed);
        let (after_off, file_off) = (s.opts[0].wanted, file());
        std::fs::write(&path, file_off.replace("gamma = default", "gamma = default ; seen")).expect("written");
        alt_enter_switched(&mut s, Windowed);
        let (after_again, file_again) = (s.opts[0].wanted, file());
        alt_enter_switched(&mut s, Borderless);
        let (after_on, file_on) = (s.opts[0].wanted, file());
        alt_enter_switched(&mut s, Fullscreen);
        let (after_full, file_full) = (s.opts[0].wanted, file());
        alt_enter_switched(&mut s, Borderless);
        let file_back = file();
        // Fixed by the environment, nothing is kept.
        s.opts[0].env = Some(("borderless".to_owned(), 1.0));
        alt_enter_switched(&mut s, Windowed);
        let (after_fixed, file_fixed) = (s.opts[0].wanted, file());
        let _ = std::fs::remove_dir_all(&dir);
        assert_eq!(after_same, None);
        assert_eq!(file_same, text);
        assert_eq!(after_off, pick("windowed"));
        assert!(file_off.contains("display_mode = windowed"), "{file_off:?}");
        assert_eq!(after_again, pick("windowed"));
        assert!(file_again.contains("; seen"), "a switch to the mode kept wrote the file again: {file_again:?}");
        assert_eq!(after_on, pick("borderless"));
        assert!(file_on.contains("display_mode = borderless") && file_on.contains("; seen"), "{file_on:?}");
        assert_eq!(after_full, pick("fullscreen"));
        assert!(file_full.contains("display_mode = fullscreen"), "{file_full:?}");
        assert_eq!(after_fixed, pick("borderless"));
        assert!(file_back.contains("display_mode = borderless"), "{file_back:?}");
        assert_eq!(file_fixed, file_back);
    }

    #[test]
    fn every_start_option_has_a_default_first_and_distinct_values() {
        for o in STARTS {
            let mut seen: Vec<&str> = Vec::new();
            for (v, _) in o.values {
                assert!(!seen.contains(v), "{}: {v} twice", o.key);
                seen.push(v);
            }
        }
    }

    #[test]
    fn env_and_cli_values_map_to_start_option_choices() {
        let by_key = |k: &str| &STARTS[start(k).unwrap_or_else(|| panic!("missing start {k}"))];
        let val = |k: &str, raw: &str| {
            let o = by_key(k);
            match_first_value(o, raw).map(|idx| o.values[idx].0)
        };

        // (Nintendo labels are not among this base's prompt styles: no such choice.)
        for raw in ["nintendo", "switch", "switch-pro"] {
            assert_eq!(val("prompts", raw), None, "{raw}");
        }
        assert_eq!(val("prompts", "auto"), Some("auto"));
        assert_eq!(val("prompts", "xbox"), Some("xbox"));
        assert_eq!(val("prompts", "ps5"), Some("playstation"));
        assert_eq!(val("prompts", "keyboard"), Some("keys"));

        // LARP_NO_TEARING=1 is the vertical sync row on, as host.rs reads it (1, on, true).
        assert_eq!(by_key("vsync").values[0].0, "0", "off by default");
        assert_eq!(val("vsync", "1"), Some("1"));
        assert_eq!(val("vsync", "on"), Some("1"));
        assert_eq!(val("vsync", "0"), Some("0"));

        // LARP_DEFER_LISTS: auto (the default, frame generation decides), 1 / on, 0 / off.
        assert_eq!(by_key("defer_lists").values[0].0, "auto", "auto by default");
        assert_eq!(val("defer_lists", "auto"), Some("auto"));
        assert_eq!(val("defer_lists", "1"), Some("1"));
        assert_eq!(val("defer_lists", "on"), Some("1"));
        assert_eq!(val("defer_lists", "0"), Some("0"));
        assert_eq!(val("defer_lists", "off"), Some("0"));

        assert_eq!(val("perf_overlay", "medium"), Some("1"));
        assert_eq!(val("perf_overlay", "small"), Some("mini"));
        assert_eq!(val("panel_corner", "top_right"), Some("top-right"));
        assert_eq!(val("panel_opacity", "75%"), Some("75"));
        assert_eq!(val("panel_color", "Plum"), Some("plum"));
        assert_eq!(val("panel_small_detail", "off"), Some("0"));
        assert_eq!(val("sensitivity", "1.0"), Some("1"));
        assert_eq!(val("stream_budget", "4000"), Some("4000"));

        let args = |s: &[&str]| s.iter().map(|v| (*v).to_owned()).collect::<Vec<_>>();
        assert_eq!(
            cli_arg_value(args(&["larp", "run", "--stream-budget=4000"]), "--stream-budget").as_deref(),
            Some("4000")
        );
        assert_eq!(
            cli_arg_value(args(&["larp", "run", "--card-budget", "8192"]), "--card-budget").as_deref(),
            Some("8192")
        );
    }

    /// (On the vertical sync row here: `fg_backend`, which LinkoArts' test used, is no row of
    /// this base.)
    #[test]
    fn current_shows_env_override_when_fixed_by_environment() {
        let idx = start("vsync").expect("vsync");
        let dir = std::env::temp_dir().join(format!("larp-extra-env-{}", std::process::id()));
        std::fs::create_dir_all(&dir).expect("a scratch folder");
        let s = State {
            path: dir.join("settings.ini"),
            file: super::super::file::File::parse(""),
            opts: Vec::new(),
            menu: super::super::menu::Menu::default(),
            manager: None,
            live: false,
            applied: false,
        };

        let prev = std::env::var_os("LARP_NO_TEARING");
        // SAFETY: isolated single-var test, restored before returning.
        unsafe { std::env::set_var("LARP_NO_TEARING", "1") };
        let shown = STARTS[idx].values[current(&s, idx)].0;
        let is_fixed = fixed(idx);
        match prev {
            Some(v) => unsafe { std::env::set_var("LARP_NO_TEARING", v) },
            None => unsafe { std::env::remove_var("LARP_NO_TEARING") },
        }
        let _ = std::fs::remove_dir_all(&dir);

        assert!(is_fixed);
        assert_eq!(shown, "1");
    }
}
