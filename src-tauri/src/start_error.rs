//! What the player sees when the window cannot start.
//!
//! The launcher is a window program: when Tauri cannot make the window (no WebView2 on the PC, a
//! broken WebView2 profile, a panic before the page loads) it used to end without a word, and
//! players said only "it does not start". [`guard`] catches a panic until the page has asked for
//! its first snapshot ([`window_up`]): it writes the error to `launcher-start.log` in the
//! launcher's folder and shows it in a Windows message box, in the player's language, with what
//! to do. When WebView2 is missing it says so and offers Microsoft's download page.

use std::sync::atomic::{AtomicBool, Ordering};

/// Whether the page has asked for its first snapshot: from then on the window runs, and a panic
/// is not a failed start.
static UP: AtomicBool = AtomicBool::new(false);

/// The page runs: later panics are left to the usual handling.
pub fn window_up() {
    UP.store(true, Ordering::Relaxed);
}

/// Microsoft's page with the WebView2 runtime's download.
const WEBVIEW2_PAGE: &str = "https://developer.microsoft.com/microsoft-edge/webview2/";

/// Catches a failed start of the window: see the module notes. Call before the window is made.
pub fn guard() {
    let previous = std::panic::take_hook();
    std::panic::set_hook(Box::new(move |info| {
        if !UP.load(Ordering::Relaxed) {
            let detail = match (
                info.payload().downcast_ref::<&str>(),
                info.payload().downcast_ref::<String>(),
            ) {
                (Some(text), _) => (*text).to_owned(),
                (_, Some(text)) => text.clone(),
                _ => "an error without a message".to_owned(),
            };
            let place = info
                .location()
                .map(|l| format!(" ({}:{})", l.file(), l.line()))
                .unwrap_or_default();
            report(&format!("{detail}{place}"));
        }
        previous(info);
    }));
}

/// Writes `detail` to the start log and shows the player what happened and what to do.
fn report(detail: &str) {
    let webview = webview2_installed();
    let log = crate::brand::local_base()
        .join(crate::brand::FOLDER)
        .join("logs")
        .join("launcher-start.log");
    let written = log
        .parent()
        .map(|folder| std::fs::create_dir_all(folder).is_ok())
        .unwrap_or(false)
        && std::fs::write(
            &log,
            format!(
                "LinkoArts Launcher {} could not start its window.\r\nWebView2 runtime found: {}\r\nError: {detail}\r\n",
                env!("CARGO_PKG_VERSION"),
                match webview {
                    Some(true) => "yes",
                    Some(false) => "no",
                    None => "unknown",
                }
            ),
        )
        .is_ok();
    let log_text = if written {
        log.display().to_string()
    } else {
        String::new()
    };
    // Tauri names it itself when it finds no runtime, even where the registry lists one (a
    // broken install).
    let missing = webview == Some(false) || webview_not_found(detail);
    // A message box in the failing process closed at once, on its own thread too (0.5.1's first
    // two builds: the process ended within 2-5 s, the log written). The launcher shows it as a
    // fresh process of its own instead, and waits for the player to close it.
    let shown = std::env::current_exe().ok().and_then(|exe| {
        let mut command = std::process::Command::new(exe);
        command.args([
            START_ERROR_ARG,
            if missing { "1" } else { "0" },
            &log_text,
            detail,
        ]);
        command.status().ok()
    });
    if shown.is_none() {
        tell(missing, &log_text, detail);
    }
}

/// The argument that makes the launcher show a failed start's message and nothing else:
/// `--start-error <1: no WebView2, 2: WebView2 fails on every runtime, 0: another error>
/// <log file or empty> <the error>`.
pub const START_ERROR_ARG: &str = "--start-error";

/// The launcher started with [`START_ERROR_ARG`]: shows the message for the arguments after it.
pub fn show_from_args(args: &[String]) {
    let missing = args.first().is_some_and(|flag| flag == "1");
    let log = args.get(1).map(String::as_str).unwrap_or_default();
    let detail = args.get(2).map(String::as_str).unwrap_or_default();
    if args.first().is_some_and(|flag| flag == "2") {
        let log = (!log.is_empty()).then_some(log);
        if show(&broken_message(russian(), detail, log), true) {
            open_page(WEBVIEW2_PAGE);
        }
        return;
    }
    tell(missing, log, detail);
}

/// WebView2's processes failed on every runtime installed (`webview_guard`): the player is told,
/// in a process of its own (a message box in the failing one closed at once), and waited for.
pub fn tell_webview_broken(detail: &str) {
    let log = crate::brand::local_base()
        .join(crate::brand::FOLDER)
        .join("logs")
        .join("webview.log");
    let log_text = log.display().to_string();
    let shown = std::env::current_exe().ok().and_then(|exe| {
        std::process::Command::new(exe)
            .args([START_ERROR_ARG, "2", &log_text, detail])
            .status()
            .ok()
    });
    if shown.is_none() && show(&broken_message(russian(), detail, Some(&log_text)), true) {
        open_page(WEBVIEW2_PAGE);
    }
}

/// The message when WebView2 is there but fails on every runtime: what was seen on the owner's PC
/// on 16 Dec 2026 (its code in memory unlike the file on disk) is cleared by a restart; else the
/// runtime is installed again; and memory that changes code is worth a check.
fn broken_message(russian: bool, detail: &str, log: Option<&str>) -> String {
    let mut text = if russian {
        format!(
            "Окно LinkoArts Launcher не открывается: компонент Microsoft WebView2, на котором оно работает, \
             повреждён или падает при каждом запуске (пробовали все установленные версии).\n\n\
             Что сделать:\n\
             1. Перезагрузите компьютер: Windows заново прочтёт файлы WebView2 с диска.\n\
             2. Если не помогло — переустановите Microsoft Edge WebView2 Runtime: {WEBVIEW2_PAGE}\n\
             3. Если окно и после этого серое, а игры тоже вылетают — проверьте оперативную память \
             («Средство проверки памяти Windows») и выключите её разгон (EXPO/XMP) в BIOS.\n\n\
             Ошибка: {detail}"
        )
    } else {
        format!(
            "LinkoArts Launcher's window does not open: Microsoft WebView2, which it runs on, is damaged \
             or fails at every start (every runtime installed was tried).\n\n\
             What to do:\n\
             1. Restart the PC: Windows reads WebView2's files from the disk again.\n\
             2. If that does not help, install the Microsoft Edge WebView2 Runtime again: {WEBVIEW2_PAGE}\n\
             3. If the window is still grey and games crash too, check the memory (Windows Memory \
             Diagnostic) and turn its overclock (EXPO/XMP) off in the BIOS.\n\n\
             Error: {detail}"
        )
    };
    if let Some(log) = log {
        text.push_str(&if russian {
            format!("\n\nПодробности записаны в файл:\n{log}")
        } else {
            format!("\n\nThe details are in:\n{log}")
        });
    }
    text.push_str(if russian {
        "\n\nОткрыть страницу загрузки WebView2?"
    } else {
        "\n\nOpen the WebView2 download page?"
    });
    text
}

/// Shows the message in the player's language; with no WebView2, opens its page on Yes.
fn tell(missing: bool, log: &str, detail: &str) {
    let log = (!log.is_empty()).then_some(log);
    let text = message(russian(), missing, detail, log);
    if show(&text, missing) && missing {
        open_page(WEBVIEW2_PAGE);
    }
}

/// Whether Tauri's error says it found no WebView2 runtime.
fn webview_not_found(detail: &str) -> bool {
    let detail = detail.to_ascii_lowercase();
    detail.contains("webview runtime") || detail.contains("webview2")
}

/// The message box's text. `missing`: no WebView2 on the PC; `log`: where the error was written.
fn message(russian: bool, missing: bool, detail: &str, log: Option<&str>) -> String {
    let mut text = String::new();
    if russian {
        text.push_str("LinkoArts Launcher не смог открыть окно.\n\n");
        if missing {
            text.push_str(
                "На этом ПК нет Microsoft Edge WebView2 Runtime: без него окно лаунчера не открывается \
                 (так бывает на урезанных сборках Windows). Установите его с сайта Microsoft и запустите \
                 лаунчер снова.\n\nОткрыть страницу загрузки WebView2?",
            );
        } else {
            text.push_str("Что можно сделать:\n");
            text.push_str(
                "• Диспетчер задач (Ctrl+Shift+Esc): снимите все «LinkoArts Launcher» и «Microsoft Edge WebView2», запустите снова.\n",
            );
            text.push_str(
                "• «Безопасность Windows» → «Журнал защиты»: если там лаунчер, скачайте его заново со страницы релизов.\n",
            );
            text.push_str(
                "• Установите или обновите Microsoft Edge WebView2 Runtime с сайта Microsoft.\n",
            );
            text.push_str(&format!("\nОшибка: {detail}"));
        }
        if let Some(log) = log {
            text.push_str(&format!("\n\nПодробности записаны в файл:\n{log}"));
        }
    } else {
        text.push_str("LinkoArts Launcher could not open its window.\n\n");
        if missing {
            text.push_str(
                "This PC has no Microsoft Edge WebView2 Runtime, and the launcher's window needs it \
                 (some stripped-down Windows builds leave it out). Install it from Microsoft's site and \
                 start the launcher again.\n\nOpen the WebView2 download page?",
            );
        } else {
            text.push_str("What you can do:\n");
            text.push_str(
                "• Task Manager (Ctrl+Shift+Esc): end every \"LinkoArts Launcher\" and \"Microsoft Edge WebView2\", then start it again.\n",
            );
            text.push_str(
                "• Windows Security → Protection history: if the launcher is there, download it again from the releases page.\n",
            );
            text.push_str(
                "• Install or update the Microsoft Edge WebView2 Runtime from Microsoft's site.\n",
            );
            text.push_str(&format!("\nError: {detail}"));
        }
        if let Some(log) = log {
            text.push_str(&format!("\n\nThe details are in:\n{log}"));
        }
    }
    text
}

/// Whether the player reads Russian: their choice in the launcher's settings, else Windows'
/// own language.
fn russian() -> bool {
    if let Some(choice) = crate::settings_store::load().language {
        return crate::i18n::Locale::matching(&choice) == Some(crate::i18n::Locale::Ru);
    }
    windows_language_is_russian()
}

#[cfg(windows)]
fn windows_language_is_russian() -> bool {
    // SAFETY: a plain query without arguments.
    let lang = unsafe { windows_sys::Win32::Globalization::GetUserDefaultUILanguage() };
    // The primary language is the low ten bits; 0x19 is Russian.
    lang & 0x3ff == 0x19
}

#[cfg(not(windows))]
fn windows_language_is_russian() -> bool {
    false
}

/// The WebView2 runtime's id in EdgeUpdate's keys, as Microsoft's guide to detecting it gives it.
#[cfg(windows)]
const WEBVIEW2_CLIENT: &str = "{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}";

/// Whether the WebView2 runtime is installed: its version under EdgeUpdate's keys (per machine,
/// 64- and 32-bit views, or per user). `None` when the registry could not be asked.
#[cfg(windows)]
fn webview2_installed() -> Option<bool> {
    let keys = [
        format!(r"HKLM\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{WEBVIEW2_CLIENT}"),
        format!(r"HKLM\SOFTWARE\Microsoft\EdgeUpdate\Clients\{WEBVIEW2_CLIENT}"),
        format!(r"HKCU\Software\Microsoft\EdgeUpdate\Clients\{WEBVIEW2_CLIENT}"),
    ];
    let mut asked = false;
    for key in keys {
        let mut command = std::process::Command::new("reg");
        command.args(["query", &key, "/v", "pv"]);
        crate::hide_window(&mut command);
        let Ok(output) = command.output() else {
            continue;
        };
        asked = true;
        if output.status.success() && has_version(&String::from_utf8_lossy(&output.stdout)) {
            return Some(true);
        }
    }
    asked.then_some(false)
}

#[cfg(not(windows))]
fn webview2_installed() -> Option<bool> {
    None
}

/// Whether `reg query ... /v pv` printed a version: a `pv` line whose value is not empty and not
/// `0.0.0.0` (what an uninstall leaves behind).
fn has_version(reg_output: &str) -> bool {
    reg_output.lines().any(|line| {
        let mut parts = line.split_whitespace();
        parts
            .next()
            .is_some_and(|name| name.eq_ignore_ascii_case("pv"))
            && parts
                .nth(1)
                .is_some_and(|value| !value.is_empty() && value != "0.0.0.0")
    })
}

/// Shows `text` in a message box; with `ask`, Yes and No buttons. True when Yes was pressed.
#[cfg(windows)]
fn show(text: &str, ask: bool) -> bool {
    use windows_sys::Win32::UI::WindowsAndMessaging::{
        MessageBoxW, IDYES, MB_ICONERROR, MB_OK, MB_SETFOREGROUND, MB_YESNO,
    };
    let wide = |s: &str| s.encode_utf16().chain(Some(0)).collect::<Vec<u16>>();
    let (text, title) = (wide(text), wide(crate::brand::NAME));
    let buttons = if ask { MB_YESNO } else { MB_OK };
    // SAFETY: both strings end in a NUL and live through the call; no owner window.
    let pressed = unsafe {
        MessageBoxW(
            std::ptr::null_mut(),
            text.as_ptr(),
            title.as_ptr(),
            buttons | MB_ICONERROR | MB_SETFOREGROUND,
        )
    };
    pressed == IDYES
}

#[cfg(not(windows))]
fn show(text: &str, _ask: bool) -> bool {
    eprintln!("{text}");
    false
}

/// Opens `url` in the default browser.
fn open_page(url: &str) {
    #[cfg(windows)]
    {
        let _ = std::process::Command::new("explorer.exe").arg(url).spawn();
    }
    #[cfg(not(windows))]
    {
        let _ = url;
    }
}

#[cfg(test)]
mod tests {
    use super::{has_version, message, webview_not_found};

    #[test]
    fn tauris_own_words_for_a_missing_runtime_are_known() {
        assert!(webview_not_found(
            "Failed to setup app: runtime error: Could not find the webview runtime, make sure it is installed"
        ));
        assert!(!webview_not_found("the settings could not be read"));
    }

    #[test]
    fn a_version_line_means_webview2_is_there() {
        let found = "\r\nHKEY_LOCAL_MACHINE\\SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}\r\n    pv    REG_SZ    131.0.2903.70\r\n\r\n";
        assert!(has_version(found));
        assert!(!has_version("    pv    REG_SZ    0.0.0.0\r\n"));
        assert!(!has_version("    pv    REG_SZ\r\n"));
        assert!(!has_version(
            "ERROR: The system was unable to find the specified registry key or value.\r\n"
        ));
    }

    #[test]
    fn the_message_names_webview2_or_the_error_and_the_log() {
        let missing = message(true, true, "x", Some(r"C:\logs\launcher-start.log"));
        assert!(missing.contains("WebView2 Runtime"));
        assert!(missing.contains("Открыть страницу"));
        assert!(missing.contains(r"C:\logs\launcher-start.log"));
        let other = message(false, false, "could not create the webview", None);
        assert!(other.contains("Error: could not create the webview"));
        assert!(other.contains("Task Manager"));
        assert!(!other.contains("The details are in"));
    }
}
